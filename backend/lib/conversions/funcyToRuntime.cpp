#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToRuntime.h>
#include <funcy/conversions/runtime/layout.h>
#include <funcy/conversions/runtime/typeConverter.h>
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

struct PackLowering : ::mlir::OpConversionPattern<funcyd::funcyPackOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyPackOp>::OpConversionPattern;
  PackLowering(::mlir::MLIRContext &ctx, RuntimeAbi &abi)
      : OpConversionPattern(&ctx), abi(abi) {};

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyPackOp op, funcyd::funcyPackOp::Adaptor adaptor,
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

private:
  const RuntimeAbi &abi;
};

struct FuncyToRuntimePass : impl::FuncyToRuntimeBase<FuncyToRuntimePass> {
  void runOnOperation() override {
    ::mlir::MLIRContext &ctx = getContext();
    ::mlir::ConversionTarget target(ctx);
    RuntimeAbi abi(&ctx);
    FuncyToRuntimeTypeConverter typeConverter(getContext());

    target.addDynamicallyLegalOp<::mlir::func::ConstantOp>(
        [&](::mlir::func::ConstantOp op) {
          ::mlir::FunctionType functionType =
              ::llvm::cast<::mlir::FunctionType>(op.getType());
          return typeConverter.isLegal(functionType.getInputs()) &&
                 typeConverter.isLegal((functionType.getResults()));
        });

    ::mlir::RewritePatternSet patterns(&ctx);
    patterns.add<PackLowering>(ctx, abi);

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