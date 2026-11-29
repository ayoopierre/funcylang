#include <funcy/conversions/hirToFuncy.h>

#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>
#include <funcy/hir/ExprVisitor.h>

#include <llvm/ADT/DenseMap.h>
#include <llvm/ADT/STLExtras.h>
#include <llvm/ADT/SmallVector.h>
#include <mlir/IR/Builders.h>
#include <mlir/IR/Diagnostics.h>
#include <mlir/IR/Verifier.h>

namespace funcy {
funcyd::Usage toUsage(hir::Usage u) {
  switch (u) {
  case hir::Usage::Unused:
    return funcyd::Usage::Unused;
  case hir::Usage::Maybe:
    return funcyd::Usage::Maybe;
  case hir::Usage::Once:
    return funcyd::Usage::Once;
  case hir::Usage::Strict:
    return funcyd::Usage::Strict;
  case hir::Usage::Lazy:
    return funcyd::Usage::Lazy;
  }

  llvm_unreachable("unknown hir::Usage");
}

class HirImporter
    : public hir::ExprVisitor<HirImporter, ::llvm::FailureOr<::mlir::Value>> {
public:
  HirImporter(::mlir::MLIRContext &ctx, ::llvm::StringRef filename)
      : ctx(ctx), builder(&ctx),
        fileLoc(::mlir::FileLineColLoc::get(&ctx, filename, 0, 0)) {}

  ::mlir::OwningOpRef<::mlir::ModuleOp> run(const hir::Program &program) {
    ::mlir::OwningOpRef<::mlir::ModuleOp> module =
        ::mlir::ModuleOp::create(fileLoc);
    builder.setInsertionPointToEnd(module->getBody());

    for (const std::unique_ptr<hir::FuncDef> &f : program.funcs) {
      if (::mlir::failed(importFunc(*f))) return nullptr;
    }

    return nullptr;
  }

private:
    ::mlir::LogicalResult importFunc(const hir::FuncDef &func){
      ::llvm::SmallVector<::mlir::Type> argTypes(func.getArgs().size());
      return ::llvm::failure();
    }

  ::mlir::MLIRContext &ctx;
  ::mlir::OpBuilder builder;
  ::mlir::Location fileLoc;
  ::mlir::Type valueType; // !funcy.value, created once
  ::llvm::DenseMap<hir::LocId, ::mlir::Value>
      locs; // LocId -> SSA value currently bound to it
};

} // namespace funcy