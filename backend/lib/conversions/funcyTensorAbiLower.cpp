#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToStd.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>
#include <funcy/dialects/funcy/funcyTypes.h>

#include <mlir/Conversion/LLVMCommon/MemRefBuilder.h>
#include <mlir/Conversion/LLVMCommon/TypeConverter.h>
#include <mlir/Dialect/Bufferization/IR/Bufferization.h>
#include <mlir/Dialect/MemRef/IR/MemRef.h>
#include <mlir/Transforms/DialectConversion.h>

namespace funcy {
#define GEN_PASS_DEF_FUNCYTENSORABILOWER
#include <funcy/conversions/Passes.h.inc>

namespace {

static ::mlir::Value
pointerToMemref(::mlir::OpBuilder &builder, ::mlir::Location loc,
                const ::mlir::LLVMTypeConverter &typeConverter,
                ::mlir::Value ptr, ::mlir::RankedTensorType type) {
  ::mlir::MemRefType memrefType =
      ::mlir::MemRefType::get(type.getShape(), type.getElementType());
  ::mlir::Value descriptor = ::mlir::MemRefDescriptor::fromStaticShape(
      builder, loc, typeConverter, memrefType, ptr);

  return ::mlir::UnrealizedConversionCastOp::create(builder, loc, memrefType,
                                                    descriptor)
      ->getResult(0);
}

struct ViewRewritePattern
    : ::mlir::OpConversionPattern<funcyd::funcyTensorViewOp> {
  using ::mlir::OpConversionPattern<
      funcyd::funcyTensorViewOp>::OpConversionPattern;

public:
  ViewRewritePattern(::mlir::MLIRContext *ctx,
                     const ::mlir::LLVMTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyTensorViewOp>(ctx),
        typeConverter(typeConverter) {};

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyTensorViewOp op,
                  funcyd::funcyTensorViewOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Create memref from pointer, bufferize and replace op */
    ::mlir::Value memref =
        pointerToMemref(rewriter, op->getLoc(), typeConverter,
                        adaptor.getBuffer(), op.getResult().getType());
    ::mlir::bufferization::ToTensorOp toTensorOp =
        ::mlir::bufferization::ToTensorOp::create(
            rewriter, op->getLoc(), op->getResultTypes(), memref, true, false);

    rewriter.replaceOp(op, toTensorOp);
    return ::mlir::success();
  }

  const ::mlir::LLVMTypeConverter &typeConverter;
};

struct FuncyTensorAbiLowerPass
    : impl::FuncyTensorAbiLowerBase<FuncyTensorAbiLowerPass> {
  using FuncyTensorAbiLowerBase::FuncyTensorAbiLowerBase;

  void runOnOperation() override {
    ::mlir::MLIRContext *ctx = &getContext();

    ::mlir::LLVMTypeConverter typeConverter(ctx);
    ::mlir::ConversionTarget target(*ctx);
    ::mlir::RewritePatternSet patterns(ctx);

    // clang-format off
    patterns.add<
        ViewRewritePattern
    >(ctx, typeConverter);
    // clang-format on

    target.addIllegalOp<funcyd::funcyTensorViewOp>();

    if (::mlir::failed(::mlir::applyPartialConversion(getOperation(), target,
                                                   std::move(patterns)))) {
      signalPassFailure();
    }
  }
};
} // namespace
} // namespace funcy
