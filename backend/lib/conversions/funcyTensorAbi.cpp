#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToStd.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>
#include <funcy/dialects/funcy/funcyTypes.h>

#include <mlir/Transforms/DialectConversion.h>
/* NOTE: Found cool lazy concat range however it is not consistent with normal
 * ::llvm::Range type and cannot be used in MLIR API... */
// #include <llvm/ADT/STLExtras.h>

#include <mlir/Dialect/SCF/IR/SCF.h>

namespace funcy {
#define GEN_PASS_DEF_FUNCYTENSORABI
#include <funcy/conversions/Passes.h.inc>

namespace {

/* Convert every input and result type. Returns null if any of them fails. */
static ::mlir::FunctionType
convertFunctionType(const ::mlir::TypeConverter &typeConverter,
                    ::mlir::FunctionType type) {
  ::llvm::SmallVector<::mlir::Type> inputs, results;
  if (::mlir::failed(typeConverter.convertTypes(type.getInputs(), inputs)) ||
      ::mlir::failed(typeConverter.convertTypes(type.getResults(), results)))
    return {};
  return ::mlir::FunctionType::get(type.getContext(), inputs, results);
}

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
    /* A closure type holds a signature: convert the types inside it. Recursive,
     * since convertTypes comes back here for a closure inside a closure. */
    addConversion([this](funcyd::ClosureType t) -> ::mlir::Type {
      auto signature = convertFunctionType(*this, t.getSignature());
      if (!signature)
        return {};
      return funcyd::ClosureType::get(t.getContext(), signature);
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

struct ClosureCreateRewritePattern
    : ::mlir::OpConversionPattern<funcyd::funcyClosureCreateOp> {
  using ::mlir::OpConversionPattern<
      funcyd::funcyClosureCreateOp>::OpConversionPattern;

public:
  ClosureCreateRewritePattern(::mlir::MLIRContext *ctx,
                              const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyClosureCreateOp>(typeConverter,
                                                                  ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyClosureCreateOp op,
                  funcyd::funcyClosureCreateOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Since calle of the closure will be rewritten to match tensor ABI
     * requirements, only thing we need to ensure is that we store result of
     * tensor publish rather then tensor itself. The calle will be rewritten to
     * accept pointer and unpack tensor via view. Additionally since we know
     * that calle will be rewritten the resulting closure has to change
     * signature. */

    auto closureType =
        getTypeConverter()->convertType(op.getResult().getType());

    if (!closureType)
      return ::mlir::failure();

    rewriter.replaceOpWithNewOp<funcyd::funcyClosureCreateOp>(
        op, closureType, op.getCallableAttr(), adaptor.getCaptures());
    return ::mlir::success();
  }
};

struct ClosureAppRewritePattern
    : ::mlir::OpConversionPattern<funcyd::funcyClosureAppOp> {
  using ::mlir::OpConversionPattern<
      funcyd::funcyClosureAppOp>::OpConversionPattern;

public:
  ClosureAppRewritePattern(::mlir::MLIRContext *ctx,
                           const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyClosureAppOp>(typeConverter,
                                                               ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyClosureAppOp op,
                  funcyd::funcyClosureAppOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Similarlly to closure creation we need to first publish tensors that are
     * operands of this op and legalize returned object */
    ::mlir::Type t;
    if (!(t = getTypeConverter()->convertType(op.getResult())))
      return ::mlir::failure();

    rewriter.replaceOpWithNewOp<funcyd::funcyClosureAppOp>(
        op, t, adaptor.getOperands());
    return ::mlir::success();
  }
};

struct PackRewritePattern : ::mlir::OpConversionPattern<funcyd::funcyPackOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyPackOp>::OpConversionPattern;

public:
  PackRewritePattern(::mlir::MLIRContext *ctx,
                     const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyPackOp>(typeConverter, ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyPackOp op, funcyd::funcyPackOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Here we essentially pack pointer and in subsequent body rewrites we
     * unpack pointer to tensor. Since pack is completly opaque due to type
     * checker doing heavy lifiting we just replace op. */
    rewriter.replaceOpWithNewOp<funcyd::funcyPackOp>(
        op, op.getTagAttr().getInt(), adaptor.getOperands());
    return ::mlir::success();
  }
};

struct MatchRewritePattern : ::mlir::OpConversionPattern<funcyd::funcyMatchOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyMatchOp>::OpConversionPattern;

public:
  MatchRewritePattern(::mlir::MLIRContext *ctx,
                      const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyMatchOp>(typeConverter, ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyMatchOp op,
                  funcyd::funcyMatchOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Essentially we need to iterate over each body of match expressions and
     * change body operands. Using type converter materializations are already
     * inserted at top of rewritten body. We change body signature as well as
     * returned type. Separate pass rewrites block funcy.yield terminators. */
    ::mlir::Type resultType = getTypeConverter()->convertType(op.getResult());
    if (!resultType)
      return ::mlir::failure();

    funcyd::funcyMatchOp newMatchOp = funcyd::funcyMatchOp::create(
        rewriter, op->getLoc(), resultType, adaptor.getScrutinee(),
        op.getTagsAttr(), op.getAlts().size());

    for (auto [oldAlt, newAlt] :
         ::llvm::zip_equal(op.getAlts(), newMatchOp.getAlts())) {
      /* Essentially copy region of old match op to corresponding region of new
       * match op and apply converion of region operand types - this should
       * insert materializations as well. */
      rewriter.inlineRegionBefore(oldAlt, newAlt, newAlt.end());
      if (::mlir::failed(
              rewriter.convertRegionTypes(&newAlt, *getTypeConverter())))
        return ::mlir::failure();
    }

    rewriter.replaceOp(op, newMatchOp.getResult());
    return ::mlir::success();
  }
};

struct YieldRewritePattern : ::mlir::OpConversionPattern<funcyd::funcyYieldOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyYieldOp>::OpConversionPattern;

public:
  YieldRewritePattern(::mlir::MLIRContext *ctx,
                      const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyYieldOp>(typeConverter, ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyYieldOp op,
                  funcyd::funcyYieldOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    rewriter.replaceOpWithNewOp<funcyd::funcyYieldOp>(op, adaptor.getValue());
    return ::mlir::success();
  }
};

struct CafRewritePattern : ::mlir::OpConversionPattern<funcyd::funcyCafOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyCafOp>::OpConversionPattern;

public:
  CafRewritePattern(::mlir::MLIRContext *ctx,
                    const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyCafOp>(typeConverter, ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyCafOp op, funcyd::funcyCafOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* We need to change signature only. Body has no operands and yield has
     * separate pattern rewriter. */
    (void)adaptor;

    ::mlir::Type resultType = getTypeConverter()->convertType(op.getType());
    if (!resultType)
      return ::mlir::failure();

    funcyd::funcyCafOp newOp = funcyd::funcyCafOp::create(
        rewriter, op->getLoc(), op.getSymNameAttr(), resultType);
    rewriter.inlineRegionBefore(op.getBody(), newOp.getBody(),
                                newOp.getBody().end());

    if (::mlir::failed(
            rewriter.convertRegionTypes(&newOp.getBody(), *getTypeConverter())))
      return ::mlir::failure();

    rewriter.eraseOp(op);
    return ::mlir::success();
  }
};

struct CafRefRewritePattern
    : ::mlir::OpConversionPattern<funcyd::funcyCafRefOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyCafRefOp>::OpConversionPattern;

public:
  CafRefRewritePattern(::mlir::MLIRContext *ctx,
                       const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyCafRefOp>(typeConverter, ctx) {
  }

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyCafRefOp op,
                  funcyd::funcyCafRefOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* We just need consistent result type with rewritten CAF */
    (void)adaptor;

    ::mlir::Type resultType = getTypeConverter()->convertType(op.getResult());
    if (!resultType)
      return ::mlir::failure();

    rewriter.replaceOpWithNewOp<funcyd::funcyCafRefOp>(op, resultType,
                                                       op.getCaf());
    return ::mlir::success();
  }
};

struct ScfYieldRewritePattern
    : ::mlir::OpConversionPattern<::mlir::scf::YieldOp> {
  using ::mlir::OpConversionPattern<::mlir::scf::YieldOp>::OpConversionPattern;

public:
  ScfYieldRewritePattern(::mlir::MLIRContext *ctx,
                         const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<::mlir::scf::YieldOp>(typeConverter, ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(::mlir::scf::YieldOp op,
                  ::mlir::scf::YieldOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Same as funcy.yield op */
    rewriter.replaceOpWithNewOp<::mlir::scf::YieldOp>(op,
                                                      adaptor.getOperands());
    return ::mlir::success();
  }
};

struct ScfIfRewritePattern : ::mlir::OpConversionPattern<::mlir::scf::IfOp> {
  using ::mlir::OpConversionPattern<::mlir::scf::IfOp>::OpConversionPattern;

public:
  ScfIfRewritePattern(::mlir::MLIRContext *ctx,
                      const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<::mlir::scf::IfOp>(typeConverter, ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(::mlir::scf::IfOp op, ::mlir::scf::IfOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* We essentially need to generate new op with changed signature and
     * rewritten regions (the signature change has to be consistent with
     * scf.yield region terminator pattern) */
    ::llvm::SmallVector<::mlir::Type> resultTypes;
    if (::mlir::failed(
            getTypeConverter()->convertTypes(op->getResults(), resultTypes)))
      return ::mlir::failure();

    ::mlir::scf::IfOp newOp = ::mlir::scf::IfOp::create(
        rewriter, op->getLoc(), resultTypes, adaptor.getCondition());
    /* Since SCF IfOp regions accept no arguments we can inline original
     * versions */
    rewriter.inlineRegionBefore(op.getThenRegion(), newOp.getThenRegion(),
                                newOp.getThenRegion().end());

    rewriter.inlineRegionBefore(op.getElseRegion(), newOp.getElseRegion(),
                                newOp.getElseRegion().end());

    rewriter.replaceOp(op, newOp);
    return ::mlir::success();
  }
};

/* Error op can be used in any expression and therefore is typed in funcylang.
 * While result type in practise cannot be used since evaluation of this op will
 * terminate the program we need to return to make this expression be allowed to
 * be evaluated in any context. Since it does produce values it has to be
 * consistently converted. */
struct ErrorRewritePattern : ::mlir::OpConversionPattern<funcyd::funcyErrorOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyErrorOp>::OpConversionPattern;

public:
  ErrorRewritePattern(::mlir::MLIRContext *ctx,
                      const FuncyTensorAbiTypeConverter &typeConverter)
      : ::mlir::OpConversionPattern<funcyd::funcyErrorOp>(typeConverter, ctx) {}

private:
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyErrorOp op,
                  funcyd::funcyErrorOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Type resultType = getTypeConverter()->convertType(op.getResult());
    if (!resultType)
      return ::mlir::failure();

    rewriter.replaceOpWithNewOp<funcyd::funcyErrorOp>(op, resultType);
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
        CallOpRewritePattern,
        ClosureCreateRewritePattern,
        ClosureAppRewritePattern,
        PackRewritePattern,
        MatchRewritePattern,
        YieldRewritePattern,
        CafRewritePattern,
        CafRefRewritePattern,
        ScfYieldRewritePattern,
        ScfIfRewritePattern,
        ErrorRewritePattern
    >(ctx, typeConverter);
    // clang-format on

    /* If either any operand or any return type is a tensor op is illegal and is
     * rewriten. This concerns only the signature. Since we inspect returns ops
     * as well they should be corrected in function body whenever found - it is
     * easier then traversing function body and replacing any return statement
     * as single block may be terminated with diffrent return-like ops. */
    target.addDynamicallyLegalOp<::mlir::func::FuncOp>(
        [&](::mlir::func::FuncOp funcOp) {
          return typeConverter.isSignatureLegal(funcOp.getFunctionType());
        });

    target.addDynamicallyLegalOp<::mlir::func::ReturnOp>(
        [&](::mlir::func::ReturnOp retOp) {
          return typeConverter.isLegal(retOp.getOperands());
        });

    target.addDynamicallyLegalOp<::mlir::func::CallOp>(
        [&](::mlir::func::CallOp callOp) {
          return typeConverter.isLegal(callOp);
        });

    target.addDynamicallyLegalOp<funcyd::funcyClosureCreateOp>(
        [&](funcyd::funcyClosureCreateOp closureCreate) {
          return typeConverter.isLegal(closureCreate.getOperation());
        });

    target.addDynamicallyLegalOp<funcyd::funcyClosureAppOp>(
        [&](funcyd::funcyClosureAppOp closureApp) {
          return typeConverter.isLegal(closureApp.getOperation());
        });

    target.addDynamicallyLegalOp<funcyd::funcyPackOp>(
        [&](funcyd::funcyPackOp packOp) {
          /* We need to change if any arg is illegal (tensor/closure with
           * tensors) */
          return typeConverter.isLegal(packOp->getOperandTypes());
        });

    target.addDynamicallyLegalOp<funcyd::funcyMatchOp>(
        [&](funcyd::funcyMatchOp matchOp) {
          /* Rewrite if either result type is illegal or any region has a tensor
           * dependant operands (closure taking tensor counts as well) */
          return typeConverter.isLegal(matchOp.getOperation()) &&
                 ::llvm::all_of(matchOp.getAlts(), [&](::mlir::Region &alt) {
                   return typeConverter.isLegal(&alt);
                 });
        });

    target.addDynamicallyLegalOp<funcyd::funcyYieldOp>(
        [&](funcyd::funcyYieldOp yieldOp) {
          return typeConverter.isLegal(yieldOp->getOperandTypes());
        });

    target.addDynamicallyLegalOp<funcyd::funcyCafOp>(
        [&](funcyd::funcyCafOp cafOp) {
          return typeConverter.isLegal(cafOp.getType());
        });

    target.addDynamicallyLegalOp<funcyd::funcyCafRefOp>(
        [&](funcyd::funcyCafRefOp cafRefOp) {
          return typeConverter.isLegal(cafRefOp.getResult());
        });

    target.addDynamicallyLegalOp<::mlir::scf::YieldOp>(
        [&](::mlir::scf::YieldOp yieldOp) {
          /* Only in context of SCF IfOp SCF YieldOp is a boundary... */
          return !::llvm::isa<::mlir::scf::IfOp>(yieldOp->getParentOp()) ||
                 typeConverter.isLegal(yieldOp->getOperandTypes());
        });

    target.addDynamicallyLegalOp<::mlir::scf::IfOp>(
        [&](::mlir::scf::IfOp ifOp) {
          /* SCF IfOp has no region operands... */
          return typeConverter.isLegal(ifOp->getResultTypes());
        });

    target.addDynamicallyLegalOp<funcyd::funcyErrorOp>(
        [&](funcyd::funcyErrorOp errorOp) {
          return typeConverter.isLegal(errorOp->getResultTypes());
        });

    /* TODO: print */

    if (::mlir::failed(::mlir::applyPartialConversion(getOperation(), target,
                                                      std::move(patterns)))) {
      signalPassFailure();
    }
  }
};
} // namespace

} // namespace funcy