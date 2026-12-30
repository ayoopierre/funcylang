#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToRuntime.h>
#include <funcy/conversions/runtime/layout.h>
#include <funcy/conversions/runtime/typeConverter.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/ControlFlow/IR/ControlFlow.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/Func/Transforms/FuncConversions.h>
#include <mlir/Dialect/LLVMIR/LLVMDialect.h>
#include <mlir/Dialect/SCF/IR/SCF.h>
#include <mlir/Dialect/SCF/Transforms/Patterns.h>
#include <mlir/Dialect/UB/IR/UBOps.h>
#include <mlir/Transforms/DialectConversion.h>

namespace funcy {

#define GEN_PASS_DEF_FUNCYTORUNTIME
#include <funcy/conversions/Passes.h.inc>

namespace {
/* Base for all runtime structural ops (all need context and abi) */
template <typename Op> struct RuntimePattern : ::mlir::OpConversionPattern<Op> {
  RuntimePattern(const ::mlir::TypeConverter &typeConverter,
                 ::mlir::MLIRContext *ctx, const RuntimeAbi &abi)
      : ::mlir::OpConversionPattern<Op>(typeConverter, ctx), abi(abi) {}

protected:
  const RuntimeAbi &abi;
};

/* funcy.pack tag(fields) -> box {i64 tag, fields...} from funcy_rt_alloc. */
struct PackLowering : RuntimePattern<funcyd::funcyPackOp> {
  using RuntimePattern::RuntimePattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyPackOp op, OpAdaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Location loc = op->getLoc();
    auto boxedType =
        boxType(rewriter.getContext(), adaptor.getFields().getTypes());
    ::mlir::Value box = emitAlloc(rewriter, loc, abi, boxedType);
    ::mlir::Value tag = ::mlir::arith::ConstantOp::create(
        rewriter, loc, rewriter.getI64IntegerAttr(op.getTag()));
    emitStoreField(rewriter, loc, boxedType, box, 0, tag);
    for (auto [i, field] : ::llvm::enumerate(adaptor.getFields())) {
      emitStoreField(rewriter, loc, boxedType, box, i + 1, field);
    }
    rewriter.replaceOp(op, box);
    return ::mlir::success();
  }
};

/* funcy.match %box tags [t0..tn] {alt0}, ... ->
     scf.index_switch (index_cast (load i64 %box))
       case ti: load the fields alt i binds, then alt i's body
       default: funcy_rt_error(rt_msg); yield poison */
struct MatchLowering : RuntimePattern<funcyd::funcyMatchOp> {
  using RuntimePattern::RuntimePattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyMatchOp op, OpAdaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Location loc = op.getLoc();
    ::mlir::MLIRContext *ctx = op.getContext();

    auto msg = op->getAttrOfType<::mlir::FlatSymbolRefAttr>(kRtMsgAttr);
    if (!msg)
      return rewriter.notifyMatchFailure(
          op, "missing funcy.rt_msg: run funcy-rt-prepare first");
    ::mlir::Type resultType = getTypeConverter()->convertType(op.getType());
    if (!resultType)
      return rewriter.notifyMatchFailure(op, "unconvertible result type");

    /* Convert every alternative's field types before changing any IR. */
    ::llvm::SmallVector<::llvm::SmallVector<::mlir::Type>> fieldTypes;
    for (::mlir::Region &alt : op.getAlts()) {
      if (::mlir::failed(getTypeConverter()->convertTypes(
              alt.front().getArgumentTypes(), fieldTypes.emplace_back())))
        return rewriter.notifyMatchFailure(op, "unconvertible field type");
    }

    ::mlir::Value box = adaptor.getScrutinee();
    ::mlir::Value tag =
        ::mlir::LLVM::LoadOp::create(rewriter, loc, rewriter.getI64Type(), box);
    ::mlir::Value index = ::mlir::arith::IndexCastOp::create(
        rewriter, loc, rewriter.getIndexType(), tag);
    auto switchOp = ::mlir::scf::IndexSwitchOp::create(
        rewriter, loc, ::mlir::TypeRange{resultType}, index, op.getTags(),
        op.getAlts().size());

    for (auto [i, alt] : ::llvm::enumerate(op.getAlts())) {
      ::mlir::Block &oldEntry = alt.front();

      /* 1. New case block: load only the fields this alternative binds. The
            old body still expects funcy types, so cast back where needed. */
      ::mlir::Block *entry =
          rewriter.createBlock(&switchOp.getCaseRegions()[i]);
      auto boxedType = boxType(ctx, fieldTypes[i]);
      ::llvm::SmallVector<::mlir::Value> fields;
      for (auto [k, arg] : ::llvm::enumerate(oldEntry.getArguments())) {
        ::mlir::Value field =
            emitLoadField(rewriter, loc, boxedType, box, k + 1);
        fields.push_back(castIfNeeded(rewriter, loc, field, arg.getType()));
      }

      /* 2. funcy.yield -> scf.yield (operand converted by the SCF structural
            patterns). */
      auto yieldOp =
          ::llvm::cast<funcyd::funcyYieldOp>(oldEntry.getTerminator());
      rewriter.setInsertionPoint(yieldOp);
      rewriter.replaceOpWithNewOp<::mlir::scf::YieldOp>(yieldOp,
                                                        yieldOp.getValue());

      /* 3. Splice the old body after the loads, binding the block args. */
      rewriter.inlineBlockBefore(&oldEntry, entry, entry->end(), fields);
    }

    /* Default: no alternative for this tag. */
    rewriter.createBlock(&switchOp.getDefaultRegion());
    abi.emitError(rewriter, loc, msg);
    ::mlir::Value poison =
        ::mlir::ub::PoisonOp::create(rewriter, loc, resultType);
    ::mlir::scf::YieldOp::create(rewriter, loc, poison);

    rewriter.replaceOp(op, switchOp.getResults());
    return ::mlir::success();
  }
};

/* funcy.closure_create @f(c1..ck) -> env {ptr code, c1..ck} where code is the
   address of the trampoline @f$clo<k> that funcy-rt-prepare created. */
struct ClosureCreateLowering : RuntimePattern<funcyd::funcyClosureCreateOp> {
  using RuntimePattern::RuntimePattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyClosureCreateOp op, OpAdaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Location loc = op.getLoc();
    ::mlir::MLIRContext *ctx = op.getContext();
    ::mlir::FunctionType remaining =
        ::llvm::cast<funcyd::ClosureType>(op.getType()).getSignature();

    /* Converted trampoline type (ptr, A'...) -> R': must equal what the
       signature conversion makes of the funcy-typed trampoline. */
    ::llvm::SmallVector<::mlir::Type> inputs{abi.ptrTy}, results;
    if (::mlir::failed(
            getTypeConverter()->convertTypes(remaining.getInputs(), inputs)) ||
        ::mlir::failed(
            getTypeConverter()->convertTypes(remaining.getResults(), results)))
      return rewriter.notifyMatchFailure(op, "unconvertible closure signature");
    auto trampolineType = ::mlir::FunctionType::get(ctx, inputs, results);

    std::string name =
        trampolineName(op.getCallable(), op.getCaptures().size());
    ::mlir::Value code = ::mlir::func::ConstantOp::create(
        rewriter, loc, trampolineType,
        ::mlir::FlatSymbolRefAttr::get(ctx, name));
    /* func.constant -> ptr cast lives until convert-to-llvm turns the
       constant into llvm.mlir.addressof; reconcile-unrealized-casts drops it.
     */
    ::mlir::Value codePtr = castIfNeeded(rewriter, loc, code, abi.ptrTy);

    auto env = envType(ctx, adaptor.getCaptures().getTypes());
    ::mlir::Value closure = emitAlloc(rewriter, loc, abi, env);
    emitStoreField(rewriter, loc, env, closure, 0, codePtr);
    for (auto [i, capture] : ::llvm::enumerate(adaptor.getCaptures()))
      emitStoreField(rewriter, loc, env, closure, i + 1, capture);

    rewriter.replaceOp(op, closure);
    return ::mlir::success();
  }
};

/* funcy.closure_app %c(args) -> %code = load %c; llvm.call %code(%c, args) */
struct ClosureAppLowering : RuntimePattern<funcyd::funcyClosureAppOp> {
  using RuntimePattern::RuntimePattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyClosureAppOp op, OpAdaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Location loc = op.getLoc();
    ::mlir::Type resultType = getTypeConverter()->convertType(op.getType());
    auto isLLVM = [](::mlir::Type t) {
      return t && ::mlir::LLVM::isCompatibleType(t);
    };
    if (!isLLVM(resultType) ||
        !::llvm::all_of(adaptor.getArgs().getTypes(), isLLVM))
      return rewriter.notifyMatchFailure(
          op, "indirect call with non-LLVM (e.g. tensor) types");

    ::mlir::Value closure = adaptor.getClosure();
    ::mlir::Value code =
        ::mlir::LLVM::LoadOp::create(rewriter, loc, abi.ptrTy, closure);

    ::llvm::SmallVector<::mlir::Type> argTypes{abi.ptrTy};
    ::llvm::append_range(argTypes, adaptor.getArgs().getTypes());
    auto functionType =
        ::mlir::LLVM::LLVMFunctionType::get(resultType, argTypes);

    /* Indirect call: the callee pointer is the first operand. */
    ::llvm::SmallVector<::mlir::Value> operands{code, closure};
    ::llvm::append_range(operands, adaptor.getArgs());
    auto call =
        ::mlir::LLVM::CallOp::create(rewriter, loc, functionType, operands);
    rewriter.replaceOp(op, call.getResults());
    return ::mlir::success();
  }
};

/* funcy.world / funcy.unit -> arith.constant 0 : i8 (the token carries no
   data; it only orders effects). */
template <typename Op> struct TokenLowering : RuntimePattern<Op> {
  using RuntimePattern<Op>::RuntimePattern;

  ::mlir::LogicalResult
  matchAndRewrite(Op op, typename Op::Adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    rewriter.replaceOpWithNewOp<::mlir::arith::ConstantOp>(
        op, rewriter.getI8IntegerAttr(0));
    return ::mlir::success();
  }
};
using WorldLowering = TokenLowering<funcyd::funcyWorldOp>;
using UnitLowering = TokenLowering<funcyd::funcyUnitOp>;

/* funcy.putchar %w, %c -> funcy_rt_putchar(%c); the result is %w. */
struct PutCharLowering : RuntimePattern<funcyd::funcyPutCharOp> {
  using RuntimePattern::RuntimePattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyPutCharOp op, OpAdaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    abi.call(rewriter, op.getLoc(), RuntimeFn::PutChar, adaptor.getValue());
    rewriter.replaceOp(op, adaptor.getWorld());
    return ::mlir::success();
  }
};

/* funcy.error -> funcy_rt_error(rt_msg); the (never used) value is poison. */
struct ErrorLowering : RuntimePattern<funcyd::funcyErrorOp> {
  using RuntimePattern::RuntimePattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyErrorOp op, OpAdaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    auto msg = op->getAttrOfType<::mlir::FlatSymbolRefAttr>(kRtMsgAttr);
    if (!msg)
      return rewriter.notifyMatchFailure(
          op, "missing funcy.rt_msg: run funcy-rt-prepare first");
    ::mlir::Type resultType = getTypeConverter()->convertType(op.getType());
    if (!resultType)
      return rewriter.notifyMatchFailure(op, "unconvertible result type");
    abi.emitError(rewriter, op.getLoc(), msg);
    rewriter.replaceOpWithNewOp<::mlir::ub::PoisonOp>(op, resultType);
    return ::mlir::success();
  }
};

struct FuncyToRuntimePass : impl::FuncyToRuntimeBase<FuncyToRuntimePass> {
  void runOnOperation() override {
    ::mlir::MLIRContext &ctx = getContext();
    ::mlir::ConversionTarget target(ctx);
    RuntimeAbi abi(&ctx);
    FuncyToRuntimeTypeConverter typeConverter(getContext());

    target
        .addLegalDialect<::mlir::LLVM::LLVMDialect, ::mlir::arith::ArithDialect,
                         ::mlir::ub::UBDialect>();
    /* Patterns create phase-boundary casts (castIfNeeded); finalize and
       reconcile-unrealized-casts remove them. */
    target.addLegalOp<::mlir::UnrealizedConversionCastOp>();
    target.addIllegalDialect<funcyd::funcyDialect>();
    /* Any other op (scf, tensor, linalg, ...) is legal once no funcy type
       remains on it. */
    target.markUnknownOpDynamicallyLegal(
        [&](::mlir::Operation *op) { return typeConverter.isLegal(op); });
    /* Tensor ABI is converted later so allow for those ops to remain... */
    target
        .addLegalOp<funcyd::funcyTensorViewOp, funcyd::funcyTensorPublishOp>();

    target.addDynamicallyLegalOp<::mlir::func::FuncOp>(
        [&](::mlir::func::FuncOp op) {
          return typeConverter.isSignatureLegal(op.getFunctionType()) &&
                 typeConverter.isLegal(&op.getBody());
        });
    target.addDynamicallyLegalOp<::mlir::func::CallOp, ::mlir::func::ReturnOp>(
        [&](::mlir::Operation *op) { return typeConverter.isLegal(op); });
    /* A builtin FunctionType passes the identity conversion even with funcy
       types inside, so check func.constant's signature explicitly. */
    target.addDynamicallyLegalOp<::mlir::func::ConstantOp>(
        [&](::mlir::func::ConstantOp op) {
          ::mlir::FunctionType functionType =
              ::llvm::cast<::mlir::FunctionType>(op.getType());
          return typeConverter.isLegal(functionType.getInputs()) &&
                 typeConverter.isLegal((functionType.getResults()));
        });

    ::mlir::RewritePatternSet patterns(&ctx);
    ::mlir::populateFunctionOpInterfaceTypeConversionPattern<
        ::mlir::func::FuncOp>(patterns, typeConverter);
    ::mlir::populateCallOpTypeConversionPattern(patterns, typeConverter);
    ::mlir::populateReturnOpTypeConversionPattern(patterns, typeConverter);
    ::mlir::scf::populateSCFStructuralTypeConversionsAndLegality(
        typeConverter, patterns, target);
    patterns.add<PackLowering, MatchLowering, ClosureCreateLowering,
                 ClosureAppLowering, WorldLowering, UnitLowering,
                 PutCharLowering, ErrorLowering>(typeConverter, &ctx, abi);

    if (::mlir::failed(::mlir::applyPartialConversion(getOperation(), target,
                                                      std::move(patterns))))
      signalPassFailure();
  }
};
} // namespace

void populateFuncyToRuntimePatterns(::mlir::RewritePatternSet &patterns) {
  (void)patterns;
}

} // namespace funcy
