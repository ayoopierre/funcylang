#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToRuntime.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/ControlFlow/IR/ControlFlow.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/LLVMIR/LLVMDialect.h>
#include <mlir/Dialect/SCF/IR/SCF.h>
#include <mlir/Transforms/DialectConversion.h>

#include <funcy_rt.h>

#include <type_traits>

namespace funcy {

#define GEN_PASS_DEF_FUNCYTORUNTIME
#include <funcy/conversions/Passes.h.inc>

namespace {
static ::mlir::LLVM::LLVMFuncOp
getOrDeclareRuntimeFunction(::mlir::ConversionPatternRewriter &rewriter,
                            ::mlir::Location loc, ::mlir::ModuleOp module,
                            ::llvm::StringRef name, ::mlir::Type resultType,
                            ::mlir::ValueRange args, bool noReturn = false) {
  ::mlir::OpBuilder::InsertionGuard guard(rewriter);
  rewriter.setInsertionPointToStart(module->getBlock());
  llvm_unreachable("Not implemented");
  //   return ::mlir::LLVM::LLVMFuncOp::create(rewriter, loc, name, );
};

struct FuncyToRuntimeTypeConverter : ::mlir::TypeConverter {
  FuncyToRuntimeTypeConverter(::mlir::MLIRContext &ctx) : ctx(ctx) {
    /* On unknowne type basically noop */
    addConversion([](::mlir::Type t) { return t; });
    addConversion([&](funcyd::PackType) {
      return ::mlir::LLVM::LLVMPointerType::get(&this->ctx);
    });
    addConversion([&](funcyd::ClosureType) {
      return ::mlir::LLVM::LLVMPointerType::get(&this->ctx);
    });
    addConversion([&](funcyd::WorldType) {
      return ::mlir::IntegerType::get(&this->ctx, 8);
    });
    addConversion([&](funcyd::WorldType) {
      return ::mlir::IntegerType::get(&this->ctx, 8);
    });

    /* Those type should never reach this point */
    addConversion([](funcyd::AnyType) { return ::mlir::Type(); });
    addConversion([](funcyd::ErrorType) { return ::mlir::Type(); });

    auto cast = [](::mlir::OpBuilder &builder, ::mlir::Type to,
                   ::mlir::ValueRange args,
                   ::mlir::Location loc) -> ::mlir::Value {
      return ::mlir::UnrealizedConversionCastOp::create(builder, loc, to, args)
          ->getResult(0);
    };

    addSourceMaterialization(cast);
    addTargetMaterialization(cast);
  };

private:
  ::mlir::MLIRContext &ctx;
};

struct FuncyToRuntimePass : impl::FuncyToRuntimeBase<FuncyToRuntimePass> {
  void runOnOperation() override {
    ::mlir::MLIRContext &ctx = getContext();
    ::mlir::ConversionTarget target(ctx);
  }
};
} // namespace

void populateFuncyToRuntimePatterns(::mlir::RewritePatternSet &patterns) {
  (void)patterns;
}

} // namespace funcy