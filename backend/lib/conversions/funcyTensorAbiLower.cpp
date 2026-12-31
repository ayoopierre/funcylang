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

struct PublishRewritePattern
    : ::mlir::OpConversionPattern<funcyd::funcyTensorPublishOp> {
  using ::mlir::OpConversionPattern<
      funcyd::funcyTensorPublishOp>::OpConversionPattern;

public:
  PublishRewritePattern(::mlir::MLIRContext *ctx,
                        const ::mlir::LLVMTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyTensorPublishOp>(ctx),
        typeConverter(typeConverter) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyTensorPublishOp op,
                  funcyd::funcyTensorPublishOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* At start of ops block we insert constant op and abi call to allocate
     * tensor. After that we create memref from resulting pointer size = number
     * of elements x closest element in size (we want byte per i1). After that
     * in ops position we materialize in allocated tensor. After that we replace
     * ops uses with pointer from initial allocation. */
    (void)adaptor;

    ::mlir::Value ptr, memref;

    ::mlir::Block *block = op->getBlock();
    ::mlir::RankedTensorType tensorType = op.getTensor().getType();
    ::llvm::ArrayRef<int64_t> shape = tensorType.getShape();
    ::mlir::Type elementType = tensorType.getElementType();

    {
      ::mlir::OpBuilder::InsertionGuard guard(rewriter);
      rewriter.setInsertionPointToStart(block);

      int64_t elementsNum =
          ::std::reduce(shape.begin(), shape.end(), 1L,
                        [](int64_t a, int64_t b) { return a * b; });

      ::mlir::LLVM::ConstantOp i64Op = ::mlir::LLVM::ConstantOp::create(
          rewriter, (*rewriter.getInsertionPoint()).getLoc(),
          rewriter.getIntegerAttr(
              rewriter.getI64Type(),
              mlir::DataLayout::closest(op).getTypeSize(elementType) *
                  elementsNum));

      rewriter.setInsertionPointAfter(i64Op);

      ::mlir::LLVM::CallOp callOp = ::mlir::LLVM::CallOp::create(
          rewriter, (*rewriter.getInsertionPoint()).getLoc(),
          ::mlir::LLVM::LLVMPointerType::get(rewriter.getContext()),
          "funcy_rt_alloc_tensor", i64Op.getResult());
      ptr = callOp.getResult();

      rewriter.setInsertionPointAfter(callOp);

      memref =
          pointerToMemref(rewriter, (*rewriter.getInsertionPoint()).getLoc(),
                          typeConverter, ptr, tensorType);
    }

    ::mlir::bufferization::MaterializeInDestinationOp::create(
        rewriter, op->getLoc(), ::mlir::Type(), op.getTensor(), memref, true,
        true);

    rewriter.replaceOp(op, ptr);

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
        ViewRewritePattern,
        PublishRewritePattern
    >(ctx, typeConverter);
    // clang-format on

    target.addLegalDialect<::mlir::LLVM::LLVMDialect,
                           ::mlir::bufferization::BufferizationDialect>();
    target.addLegalOp<::mlir::UnrealizedConversionCastOp>();

    target.addIllegalOp<funcyd::funcyTensorViewOp,
                        funcyd::funcyTensorPublishOp>();

    if (::mlir::failed(::mlir::applyPartialConversion(getOperation(), target,
                                                      std::move(patterns)))) {
      signalPassFailure();
    }
  }
};
} // namespace
} // namespace funcy
