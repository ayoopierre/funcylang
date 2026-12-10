#include <funcy/conversions/Passes.h>
#include <funcy/conversions/runtime/runtimeAbi.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/LLVMIR/LLVMDialect.h>
#include <mlir/IR/BuiltinOps.h>
#include <mlir/IR/SymbolTable.h>
#include <mlir/Transforms/DialectConversion.h>

#include <llvm/ADT/StringSet.h>

namespace funcy {

#define GEN_PASS_DEF_FUNCYRUNTIMEFINALIZE
#include <funcy/conversions/Passes.h.inc>

namespace {
/* The only symbol the runtime's main.c calls (funcy_rt.h). */
constexpr ::llvm::StringLiteral kEntryName = "_lang_start";
constexpr ::llvm::StringLiteral kFuncyAttrPrefix = "funcy.";

bool isFuncyType(::mlir::Type type) {
  bool found = false;
  type.walk([&](::mlir::Type t) {
    if (::llvm::isa<funcyd::funcyDialect>(t.getDialect()))
      found = true;
  });
  return found;
}

bool isFuncyAttr(::mlir::Attribute attr) {
  bool found = false;
  attr.walk(
      [&](::mlir::Attribute a) {
        if (::llvm::isa<funcyd::funcyDialect>(a.getDialect()))
          found = true;
      },
      [&](::mlir::Type t) {
        if (::llvm::isa<funcyd::funcyDialect>(t.getDialect()))
          found = true;
      });
  return found;
}

bool involvesFuncyType(::mlir::UnrealizedConversionCastOp cast) {
  return ::llvm::any_of(cast.getOperandTypes(), isFuncyType) ||
         ::llvm::any_of(cast.getResultTypes(), isFuncyType);
}

/* Removes every `funcy.*` attribute from a dictionary-style attribute list. */
template <typename Range, typename RemoveFn>
void stripFuncyNames(Range &&attrs, RemoveFn remove) {
  ::llvm::SmallVector<::mlir::StringAttr> names;
  for (const ::mlir::NamedAttribute &attr : attrs)
    if (attr.getName().getValue().starts_with(kFuncyAttrPrefix))
      names.push_back(attr.getName());
  for (::mlir::StringAttr name : names)
    remove(name);
}

struct FuncyRuntimeFinalizePass
    : impl::FuncyRuntimeFinalizeBase<FuncyRuntimeFinalizePass> {
  using FuncyRuntimeFinalizeBase::FuncyRuntimeFinalizeBase;

  void runOnOperation() override {
    ::mlir::ModuleOp module = getOperation();
    if (::mlir::failed(reconcileFuncyCasts(module)))
      return signalPassFailure();
    stripFuncyAttributes(module);
    pruneRuntimeDeclarations(module);
    applyLinkage(module);
    if (::mlir::failed(verifyNoFuncy(module)))
      return signalPassFailure();
  }

  /* Doc 06 §6.1: prepare's casts between funcy and LLVM types form round
     trips after funcy-to-rt (ptr -> !funcy.closure -> ptr). Casts without
     funcy types (func.constant -> !llvm.ptr) stay for
     reconcile-unrealized-casts after convert-to-llvm. */
  ::mlir::LogicalResult reconcileFuncyCasts(::mlir::ModuleOp module) {
    ::llvm::SmallVector<::mlir::UnrealizedConversionCastOp> casts;
    module.walk([&](::mlir::UnrealizedConversionCastOp cast) {
      if (involvesFuncyType(cast))
        casts.push_back(cast);
    });
    ::llvm::SmallVector<::mlir::UnrealizedConversionCastOp> remaining;
    ::mlir::reconcileUnrealizedCasts(casts, &remaining);
    for (::mlir::UnrealizedConversionCastOp cast : remaining)
      cast.emitError("internal: funcy type survived funcy-to-rt");
    return ::mlir::success(remaining.empty());
  }

  /* funcy.usage (on arguments and binds), leftover funcy.rt_msg, ... */
  void stripFuncyAttributes(::mlir::ModuleOp module) {
    module.walk([&](::mlir::Operation *op) {
      stripFuncyNames(op->getDiscardableAttrs(), [&](::mlir::StringAttr name) {
        op->removeDiscardableAttr(name);
      });
      auto func = ::llvm::dyn_cast<::mlir::func::FuncOp>(op);
      if (!func)
        return;
      for (unsigned i = 0, e = func.getNumArguments(); i < e; ++i)
        if (::mlir::DictionaryAttr attrs = func.getArgAttrDict(i))
          stripFuncyNames(attrs.getValue(), [&](::mlir::StringAttr name) {
            func.removeArgAttr(i, name);
          });
      for (unsigned i = 0, e = func.getNumResults(); i < e; ++i)
        if (::mlir::DictionaryAttr attrs = func.getResultAttrDict(i))
          stripFuncyNames(attrs.getValue(), [&](::mlir::StringAttr name) {
            func.removeResultAttr(i, name);
          });
    });
  }

  /* Prepare declares every runtime function; drop the unused ones. */
  void pruneRuntimeDeclarations(::mlir::ModuleOp module) {
    for (unsigned i = 0; i < static_cast<unsigned>(RuntimeFn::Count); ++i) {
      const RuntimeFnInfo &info = RuntimeAbi::info(static_cast<RuntimeFn>(i));
      auto decl = ::llvm::dyn_cast_or_null<::mlir::LLVM::LLVMFuncOp>(
          ::mlir::SymbolTable::lookupSymbolIn(module, info.name));
      if (decl && decl.isExternal() &&
          ::mlir::SymbolTable::symbolKnownUseEmpty(decl, module))
        decl.erase();
    }
  }

  /* Doc 05 §5.9: everything the module defines is internal, except the entry
     point and the export set. Otherwise a user `write` would interpose libc. */
  void applyLinkage(::mlir::ModuleOp module) {
    if (exportAll)
      return;
    ::llvm::StringSet<> exported;
    exported.insert(kEntryName);
    for (const std::string &name : exports)
      exported.insert(name);

    auto internal = ::mlir::LLVM::LinkageAttr::get(
        &getContext(), ::mlir::LLVM::Linkage::Internal);
    for (::mlir::func::FuncOp func : module.getOps<::mlir::func::FuncOp>()) {
      if (func.isExternal() || exported.contains(func.getSymName()))
        continue;
      func.setPrivate();
      func->setAttr("llvm.linkage", internal);
    }
  }

  /* After this pass no op, type or attribute of the funcy dialect remains. */
  ::mlir::LogicalResult verifyNoFuncy(::mlir::ModuleOp module) {
    bool ok = true;
    module.walk([&](::mlir::Operation *op) {
      auto fail = [&](::llvm::StringRef what) {
        op->emitError("internal: funcy ") << what << " survived lowering";
        ok = false;
      };
      if (::llvm::isa<funcyd::funcyDialect>(op->getDialect()))
        return fail("op");
      if (::llvm::any_of(op->getOperandTypes(), isFuncyType) ||
          ::llvm::any_of(op->getResultTypes(), isFuncyType))
        return fail("type");
      for (::mlir::Region &region : op->getRegions())
        for (::mlir::Block &block : region)
          if (::llvm::any_of(block.getArgumentTypes(), isFuncyType))
            return fail("block argument type");
      for (const ::mlir::NamedAttribute &attr : op->getAttrs())
        if (attr.getName().getValue().starts_with(kFuncyAttrPrefix) ||
            isFuncyAttr(attr.getValue()))
          return fail("attribute");
    });
    return ::mlir::success(ok);
  }
};
} // namespace

} // namespace funcy
