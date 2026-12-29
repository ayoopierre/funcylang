#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToStd.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/Transforms/DialectConversion.h>
/* NOTE: Found cool lazy concat range however it is not consistent with normal
 * ::llvm::Range type and cannot be used in MLIR API... */
// #include <llvm/ADT/STLExtras.h>

namespace funcy {
#define GEN_PASS_DEF_FUNCYTENSORABI
#include <funcy/conversions/Passes.h.inc>

namespace {

class FuncyTensorAbiTypeConverter : public ::mlir::TypeConverter {
public:
  FuncyTensorAbiTypeConverter(::mlir::MLIRContext *ctx) {
    /* Allow for any type */
    addConversion([](::mlir::Type t) { return t; });
    /* Limit tensor usage - latest conversion is used... */
    addConversion([](::mlir::RankedTensorType t) {
      (void)t;
      return ::mlir::LLVM::LLVMPointerType::get(t.getContext());
    });

    addSourceMaterialization(
        [](::mlir::OpBuilder &builder, ::mlir::Type resultType,
           ::mlir::ValueRange inputs, ::mlir::Location loc) -> ::mlir::Value {
          if (inputs.size() != 1)
            return ::mlir::Value();

          if (!::llvm::isa<::mlir::LLVM::LLVMPointerType>(inputs[0].getType()))
            return ::mlir::Value();

          auto tensorViewOp = funcyd::funcyTensorViewOp::create(
              builder, loc, resultType, inputs[0]);
          return tensorViewOp->getResults()[0];
        });

    addTargetMaterialization(
        [](::mlir::OpBuilder &builder, ::mlir::Type targetType,
           ::mlir::ValueRange inputs, ::mlir::Location loc) -> ::mlir::Value {
          if (inputs.size() != 1)
            return ::mlir::Value();

          if (!::llvm::isa<::mlir::TensorType>(inputs[0].getType()))
            return ::mlir::Value();

          auto tensorPublishOp = funcyd::funcyTensorPublishOp::create(
              builder, loc, targetType, inputs[0]);

          return tensorPublishOp->getResults()[0];
        });
  }
};

struct FuncOpRewritePattern
    : ::mlir::OpConversionPattern<::mlir::func::FuncOp> {
  using ::mlir::OpConversionPattern<::mlir::func::FuncOp>::OpConversionPattern;

public:
  FuncOpRewritePattern(::mlir::MLIRContext *ctx,
                       const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<::mlir::func::FuncOp>(typeConverter, ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(::mlir::func::FuncOp op,
                  ::mlir::func::FuncOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* FuncOps signature and body block are held as seperate entities in MLIR.
     * In such case we need to first change signature (basically change every
     * tensor->llvm ptr for args and return type) and after that change the body
     * (insert source materialization from arguments. Since up to the block
     * return-like termination op the type should be already properly
     * materialized we still need to handle rewrites for return-like ops present
     * at this point to package and transfer possible returned tensors as
     * pointers. */
    (void)adaptor;
    const ::mlir::TypeConverter *typeConverter = getTypeConverter();
    ::mlir::TypeConverter::SignatureConversion signatureConversion(
        op.getNumArguments());
    for (auto [idx, type] : ::llvm::enumerate(op.getArgumentTypes())) {
      if (::mlir::failed(typeConverter->convertSignatureArg(
              idx, type, signatureConversion)))
        return ::mlir::failure();
    }

    ::llvm::SmallVector<::mlir::Type> newResultTypes;
    if (::mlir::failed(typeConverter->convertTypes(
            op.getFunctionType().getResults(), newResultTypes)))
      return ::mlir::failure();

    if (!op.isExternal())
      rewriter.applySignatureConversion(&op.front(), signatureConversion,
                                        typeConverter);

    auto newFuncType = ::mlir::FunctionType::get(
        op->getContext(), signatureConversion.getConvertedTypes(),
        newResultTypes);
    rewriter.modifyOpInPlace(op, [&] { op.setType(newFuncType); });

    return ::mlir::success();
  }
};

struct RetOpRewritePattern
    : ::mlir::OpConversionPattern<::mlir::func::ReturnOp> {
  using ::mlir::OpConversionPattern<
      ::mlir::func::ReturnOp>::OpConversionPattern;

public:
  RetOpRewritePattern(::mlir::MLIRContext *ctx,
                      const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<::mlir::func::ReturnOp>(typeConverter,
                                                            ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(::mlir::func::ReturnOp op,
                  ::mlir::func::ReturnOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Adaptor should hold appropriate converted type... BTW return op has no
     * results, operands only. */
    rewriter.replaceOpWithNewOp<::mlir::func::ReturnOp>(op,
                                                        adaptor.getOperands());
    return ::mlir::success();
  }
};

struct CallOpRewritePattern
    : ::mlir::OpConversionPattern<::mlir::func::CallOp> {
  using ::mlir::OpConversionPattern<::mlir::func::CallOp>::OpConversionPattern;

public:
  CallOpRewritePattern(::mlir::MLIRContext *ctx,
                       const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<::mlir::func::CallOp>(typeConverter, ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(::mlir::func::CallOp op,
                  ::mlir::func::CallOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* We essentially need to pack tensor arguments with publish and unpack
     * results with view... */
    ::llvm::SmallVector<::mlir::Type> resultTypes;
    if (::mlir::failed(getTypeConverter()->convertTypes(op->getResultTypes(),
                                                        resultTypes)))
      return ::mlir::failure();

    rewriter.replaceOpWithNewOp<::mlir::func::CallOp>(
        op, op.getCalleeAttr(), resultTypes, adaptor.getOperands());
    return ::mlir::success();
  }
};

struct FuncyTensorAbiPass : impl::FuncyTensorAbiBase<FuncyTensorAbiPass> {
  using FuncyTensorAbiBase::FuncyTensorAbiBase;

  /* Rough idea is that on straight-line tensor code boundary we basically
   * package tensor as a raw pointer. On publish we do tensor->ptr and on view
   * we to ptr->tensor. This acts kind off like pack/unpack respecitvely for
   * tensor type. This pack/unpack pattern has to be done on every boundary,
   * which in this case is function definition, function call, closure create,
   * closure call, caf refrence (one which returns tensor type), pack/match as
   * well as some control flow primitives. We only apply type conversion only
   * for selected ops (straight-line tensor code boundary), hence dynamically
   * legal rewrite patterns are used.
   *    As for the implementation this may be confusing since MLIR changed API a
   * bit. Essentially previously we had argument materialization hook next to
   * target and source materializations. In recent MLIR version API changed and
   * such hook no longer exists. So now we havde dynamically legal op with
   * preadicate to check if op is to be rewritten, rewrite pattern which checks
   * which types are to be rewritten and core materialization logic which
   * changes the type and provides either a view or publish op...
   */
  void runOnOperation() override {
    ::mlir::MLIRContext *ctx = &getContext();

    FuncyTensorAbiTypeConverter typeConverter(ctx);
    ::mlir::ConversionTarget target(*ctx);
    ::mlir::RewritePatternSet patterns(ctx);

    // clang-format off
    patterns.add<
        FuncOpRewritePattern,
        RetOpRewritePattern,
        CallOpRewritePattern
    >(ctx, typeConverter);
    //clang-format on

    /* If either any operand or any return type is a tensor op is illegal and is
     * rewriten. This concerns only the signature. Since we inspect returns ops
     * as well they should be corrected in function body whenever found - it is
     * easier then traversing function body and replacing any return statement
     * as single block may be terminated with diffrent return-like ops. */
    target.addDynamicallyLegalOp<::mlir::func::FuncOp>(
        [&](::mlir::func::FuncOp funcOp) {
            return typeConverter.isSignatureLegal(funcOp.getFunctionType());
        });

    target.addDynamicallyLegalOp<::mlir::func::ReturnOp>([&](::mlir::func::ReturnOp retOp) {
        return typeConverter.isLegal(retOp.getOperands());
    });

    target.addDynamicallyLegalOp<::mlir::func::CallOp>([&](::mlir::func::CallOp callOp) {
        return typeConverter.isLegal(callOp);
    });

    /* TODO: funcy.pack, funcy.match, funcy.yield, funcy.closure_create, funcy.closure_app, funcy.caf, funcy.caf_ref, print, scf.if, scf.yield */

    if (::mlir::failed(::mlir::applyPartialConversion(getOperation(), target,
                                                      std::move(patterns)))) {
      signalPassFailure();
    }
  }
};
} // namespace

} // namespace funcy