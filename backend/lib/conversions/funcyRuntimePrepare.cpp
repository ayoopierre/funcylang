#include <funcy/conversions/Passes.h>
#include <funcy/conversions/runtime/layout.h>
#include <funcy/conversions/runtime/moduleBuilder.h>
#include <funcy/conversions/runtime/runtimeAbi.h>
#include <funcy/conversions/runtime/typeConverter.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/LLVMIR/LLVMDialect.h>
#include <mlir/Dialect/SCF/IR/SCF.h>

#include <llvm/ADT/StringSet.h>

namespace funcy {

#define GEN_PASS_DEF_FUNCYRUNTIMEPREPARE
#include <funcy/conversions/Passes.h.inc>

namespace {
/* Names of the symbols a CAF `x` becomes (doc 06 §7.2: '$' cannot appear in a
   user identifier). Used for both definitions and references. */
std::string cafValName(::llvm::StringRef caf) { return (caf + "$val").str(); }
std::string cafStateName(::llvm::StringRef caf) {
  return (caf + "$state").str();
}
std::string cafInitName(::llvm::StringRef caf) { return (caf + "$init").str(); }
std::string cafGetterName(::llvm::StringRef caf) {
  return (caf + "$get").str();
}

/* Trampoline for `closure_create @callee(c1..ck)`: callee$clo<k>. */
std::string trampolineName(::llvm::StringRef callee, size_t captures) {
  return (callee + "$clo" + ::llvm::Twine(captures)).str();
}

struct FuncyRuntimePreparePass
    : impl::FuncyRuntimePrepareBase<FuncyRuntimePreparePass> {

  ::mlir::LogicalResult attachMessages(ModuleBuilder &moduleBuilder) {
    ::llvm::SmallVector<::mlir::Operation *> ops;
    moduleBuilder.getModule()->walk([&](::mlir::Operation *op) {
      if (::llvm::isa<funcyd::funcyErrorOp, funcyd::funcyMatchOp>(op))
        ops.push_back(op);
    });
    for (::mlir::Operation *op : ops) {
      /* Right now error op has no message attached - can easily be bassed via
       * attribute for more expressive assertions  */
      ::llvm::StringRef what = ::llvm::isa<funcyd::funcyMatchOp>(op)
                                   ? "non-exhaustive match"
                                   : "op.error";
      op->setAttr(
          "funcy.rt_msg",
          moduleBuilder.internString(formatRuntimeMessage(op->getLoc(), what)));
    }
    return ::mlir::success();
  }

  /* Builds the body of `getter` (contract M: uses only the ModuleBuilder's
     rewriter, under a guard). state: 0 = uninit, 1 = evaluating, 2 = ready.

       if (state != 2) {
         if (state == 1) funcy_rt_error(loopMsg);
         state = 1; val = init(); state = 2;
       }
       return val;
  */
  void buildCafGetter(ModuleBuilder &moduleBuilder, ::mlir::func::FuncOp getter,
                      ::mlir::func::FuncOp init, ::mlir::LLVM::GlobalOp val,
                      ::mlir::LLVM::GlobalOp state,
                      ::mlir::FlatSymbolRefAttr loopMsg) {
    ::mlir::IRRewriter &rewriter = moduleBuilder.getRewriter();
    const RuntimeAbi &abi = moduleBuilder.getAbi();
    ::mlir::Location loc = getter.getLoc();
    ::mlir::Type valueType = getter.getFunctionType().getResult(0); // funcy
    ::mlir::Type storedType = val.getGlobalType();                  // llvm

    ::mlir::OpBuilder::InsertionGuard guard(rewriter);
    rewriter.createBlock(&getter.getBody());

    ::mlir::Value statePtr =
        ::mlir::LLVM::AddressOfOp::create(rewriter, loc, state);
    ::mlir::Value stateVal =
        ::mlir::LLVM::LoadOp::create(rewriter, loc, abi.i8Ty, statePtr);
    ::mlir::Value evaluating = ::mlir::arith::ConstantOp::create(
        rewriter, loc, rewriter.getI8IntegerAttr(1));
    ::mlir::Value ready = ::mlir::arith::ConstantOp::create(
        rewriter, loc, rewriter.getI8IntegerAttr(2));
    ::mlir::Value notReady = ::mlir::arith::CmpIOp::create(
        rewriter, loc, ::mlir::arith::CmpIPredicate::ne, stateVal, ready);

    auto ifNotReady = ::mlir::scf::IfOp::create(rewriter, loc, notReady,
                                                /*withElseRegion=*/false);
    {
      /* Insert before the scf.yield the builder put into the then block. */
      ::mlir::OpBuilder::InsertionGuard thenGuard(rewriter);
      rewriter.setInsertionPoint(ifNotReady.thenBlock()->getTerminator());

      ::mlir::Value busy = ::mlir::arith::CmpIOp::create(
          rewriter, loc, ::mlir::arith::CmpIPredicate::eq, stateVal,
          evaluating);
      auto ifBusy = ::mlir::scf::IfOp::create(rewriter, loc, busy,
                                              /*withElseRegion=*/false);
      {
        ::mlir::OpBuilder::InsertionGuard busyGuard(rewriter);
        rewriter.setInsertionPoint(ifBusy.thenBlock()->getTerminator());
        abi.emitError(rewriter, loc, loopMsg);
      }

      ::mlir::LLVM::StoreOp::create(rewriter, loc, evaluating, statePtr);
      ::mlir::Value value = ::mlir::func::CallOp::create(rewriter, loc, init,
                                                         ::mlir::ValueRange{})
                                .getResult(0);
      ::mlir::Value valPtr =
          ::mlir::LLVM::AddressOfOp::create(rewriter, loc, val);
      ::mlir::LLVM::StoreOp::create(
          rewriter, loc, castIfNeeded(rewriter, loc, value, storedType),
          valPtr);
      ::mlir::LLVM::StoreOp::create(rewriter, loc, ready, statePtr);
    }

    /* Back in the entry block, right after the outer scf.if. */
    ::mlir::Value valPtr =
        ::mlir::LLVM::AddressOfOp::create(rewriter, loc, val);
    ::mlir::Value stored =
        ::mlir::LLVM::LoadOp::create(rewriter, loc, storedType, valPtr);
    ::mlir::func::ReturnOp::create(
        rewriter, loc, castIfNeeded(rewriter, loc, stored, valueType));
  }

  ::mlir::LogicalResult
  lowerCaf(ModuleBuilder &moduleBuilder,
           const FuncyToRuntimeTypeConverter &typeConverter,
           funcyd::funcyCafOp caf) {
    ::mlir::IRRewriter &rewriter = moduleBuilder.getRewriter();
    ::mlir::Location loc = caf->getLoc();
    ::llvm::StringRef name = caf.getSymName();
    ::mlir::Type resultType = caf.getType();
    ::mlir::Type llvmType = typeConverter.convertType(resultType);
    auto fnType =
        ::mlir::FunctionType::get(rewriter.getContext(), ::mlir::TypeRange{},
                                  ::mlir::TypeRange{resultType});

    ::mlir::FailureOr<::mlir::LLVM::GlobalOp> val =
        moduleBuilder.createZeroGlobal(loc, cafValName(name), llvmType);
    ::mlir::FailureOr<::mlir::LLVM::GlobalOp> state =
        moduleBuilder.createZeroGlobal(loc, cafStateName(name),
                                       moduleBuilder.getAbi().i8Ty);
    if (::mlir::failed(val) || ::mlir::failed(state))
      return ::mlir::failure();

    auto loopMsg = moduleBuilder.internString(formatRuntimeMessage(
        loc, ("CAF '" + name + "' depends on itself").str()));

    /* Initialization function of the CAF: the CAF body, funcy-typed. */
    ::mlir::FailureOr<::mlir::func::FuncOp> init =
        moduleBuilder.createFunc(loc, cafInitName(name), fnType, caf);
    if (::mlir::failed(init))
      return ::mlir::failure();
    init->setPrivate();

    rewriter.inlineRegionBefore(caf.getBody(), init->getBody(),
                                init->getBody().end());
    {
      /* The outer yield is the terminator of the (single) entry block; nested
         funcy.match yields stay as they are. */
      ::mlir::OpBuilder::InsertionGuard guard(rewriter);
      auto yieldOp = ::llvm::cast<funcyd::funcyYieldOp>(
          init->getBody().front().getTerminator());
      rewriter.setInsertionPoint(yieldOp);
      rewriter.replaceOpWithNewOp<::mlir::func::ReturnOp>(
          yieldOp, yieldOp->getOperands());
    }

    /* Getter of the CAF value: what every former funcy.caf_ref calls. */
    ::mlir::FailureOr<::mlir::func::FuncOp> getter =
        moduleBuilder.createFunc(loc, cafGetterName(name), fnType, caf);
    if (::mlir::failed(getter))
      return ::mlir::failure();
    buildCafGetter(moduleBuilder, *getter, *init, *val, *state, loopMsg);

    moduleBuilder.eraseSymbol(caf);
    return ::mlir::success();
  }

  ::mlir::LogicalResult
  lowerCafs(ModuleBuilder &moduleBuilder,
            const FuncyToRuntimeTypeConverter &typeConverter) {
    /* */
    ::mlir::ModuleOp module = moduleBuilder.getModule();
    ::mlir::IRRewriter &rewriter = moduleBuilder.getRewriter();

    ::llvm::SmallVector<funcyd::funcyCafRefOp> cafRefs;
    module->walk(
        [&](funcyd::funcyCafRefOp cafRef) { cafRefs.push_back(cafRef); });

    for (funcyd::funcyCafRefOp cafRef : cafRefs) {
      rewriter.setInsertionPoint(cafRef);

      auto getter = cafGetterName(cafRef.getCaf());
      rewriter.replaceOpWithNewOp<::mlir::func::CallOp>(
          cafRef, getter, ::mlir::TypeRange{cafRef.getType()},
          ::mlir::ValueRange{});
    }

    ::llvm::SmallVector<funcyd::funcyCafOp> cafs(
        module.getOps<funcyd::funcyCafOp>());
    for (funcyd::funcyCafOp caf : cafs) {
      if (::mlir::failed(lowerCaf(moduleBuilder, typeConverter, caf)))
        return ::mlir::failure();
    }
    return ::mlir::success();
  }

  ::mlir::LogicalResult
  createTrampolines(ModuleBuilder &moduleBuilder,
                    const FuncyToRuntimeTypeConverter &typeConverter) {
    ::llvm::SmallVector<funcyd::funcyClosureCreateOp> creates;
    moduleBuilder.getModule()->walk([&](funcyd::funcyClosureCreateOp create) {
      creates.push_back(create);
    });

    ::llvm::StringSet<> done;
    for (funcyd::funcyClosureCreateOp create : creates) {
      std::string name =
          trampolineName(create.getCallable(), create.getCaptures().size());
      if (!done.insert(name).second)
        continue;
      if (::mlir::failed(
              createTrampoline(moduleBuilder, typeConverter, create, name)))
        return ::mlir::failure();
    }
    return ::mlir::success();
  }

  /* Creates `name(env, rest...) -> results`, funcy-typed:
       load captures from env {ptr code, c1..ck}; return callee(c1..ck, rest...)
     All types come from the closure_create op; the callee is never looked up,
     so it may also be an extern. */
  ::mlir::LogicalResult
  createTrampoline(ModuleBuilder &moduleBuilder,
                   const FuncyToRuntimeTypeConverter &typeConverter,
                   funcyd::funcyClosureCreateOp create, ::llvm::StringRef name) {
    ::mlir::IRRewriter &rewriter = moduleBuilder.getRewriter();
    const RuntimeAbi &abi = moduleBuilder.getAbi();
    ::mlir::MLIRContext *ctx = rewriter.getContext();
    ::mlir::Location loc = create.getLoc();
    ::mlir::FunctionType remaining =
        ::llvm::cast<funcyd::ClosureType>(create.getType()).getSignature();

    /* Env layout uses the converted (LLVM) capture types. */
    ::mlir::TypeRange captureTypes = create.getCaptures().getTypes();
    ::llvm::SmallVector<::mlir::Type> storedCaptureTypes;
    if (::mlir::failed(
            typeConverter.convertTypes(captureTypes, storedCaptureTypes)) ||
        ::llvm::any_of(storedCaptureTypes, [](::mlir::Type t) {
          return !::mlir::LLVM::isCompatibleType(t);
        }))
      return create.emitError("unsupported closure capture type");

    ::llvm::SmallVector<::mlir::Type> inputs{abi.ptrTy};
    ::llvm::append_range(inputs, remaining.getInputs());
    auto type = ::mlir::FunctionType::get(ctx, inputs, remaining.getResults());

    ::mlir::FailureOr<::mlir::func::FuncOp> trampoline =
        moduleBuilder.createFunc(loc, name, type);
    if (::mlir::failed(trampoline))
      return ::mlir::failure();
    trampoline->setPrivate();

    ::mlir::OpBuilder::InsertionGuard guard(rewriter);
    ::llvm::SmallVector<::mlir::Location> argLocs(inputs.size(), loc);
    ::mlir::Block *entry = rewriter.createBlock(&trampoline->getBody(), {},
                                                inputs, argLocs);
    ::mlir::Value env = entry->getArgument(0);

    auto envTy = envType(ctx, storedCaptureTypes);
    ::llvm::SmallVector<::mlir::Value> callArgs;
    for (auto [i, captureType] : ::llvm::enumerate(captureTypes)) {
      ::mlir::Value stored = emitLoadField(rewriter, loc, envTy, env, i + 1);
      callArgs.push_back(castIfNeeded(rewriter, loc, stored, captureType));
    }
    ::llvm::append_range(callArgs, entry->getArguments().drop_front());

    auto call = ::mlir::func::CallOp::create(
        rewriter, loc, create.getCallable(), remaining.getResults(), callArgs);
    ::mlir::func::ReturnOp::create(rewriter, loc, call.getResults());
    return ::mlir::success();
  }

  void runOnOperation() override {
    ::mlir::ModuleOp module = getOperation();
    RuntimeAbi abi(&getContext());
    FuncyToRuntimeTypeConverter typeConverter(getContext());

    ModuleBuilder moduleBuilder(module, abi);
    if (::mlir::failed(moduleBuilder.declareRuntimeFunctions()) ||
        ::mlir::failed(attachMessages(moduleBuilder)) ||
        ::mlir::failed(lowerCafs(moduleBuilder, typeConverter)) ||
        ::mlir::failed(createTrampolines(moduleBuilder, typeConverter)))
      return signalPassFailure();
  }
};
} // namespace

} // namespace funcy