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

struct FuncyToRuntimePass : impl::FuncyToRuntimeBase<FuncyToRuntimePass> {
  void runOnOperation() override {
    ::mlir::MLIRContext &ctx = getContext();
    ::mlir::ConversionTarget target(ctx);
    target.addLegalDialect<::mlir::LLVM::LLVMDialect>();

    funcy_test();
  }
};
} // namespace

void populateFuncyToRuntimePatterns(::mlir::RewritePatternSet &patterns) {
  (void)patterns;
}

} // namespace funcy