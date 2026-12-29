#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToStd.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/Transforms/DialectConversion.h>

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
           ::mlir::ValueRange inputs, ::mlir::Location loc) {
          /* TODO: It would be wise to do some assertions here... Expected
           * result type should be RankedTensorType with static shape and input
           * range should be a sinlg LLVm style pointer. */
          return funcyd::funcyTensorViewOp::create(builder, loc, resultType,
                                                   inputs);
        });

    addTargetMaterialization(
        [](::mlir::OpBuilder &builder, ::mlir::Type targetType,
           ::mlir::ValueRange inputs, ::mlir::Location loc) {
          /* Again would be wise to assert... The expecter target type is LLVM
           * ptr type and input range should be a single RankedTensorType */
          return funcyd::funcyTensorPublishOp::create(builder, loc, targetType,
                                                      inputs);
        });
  }
};

struct FuncOpRewritePattern
    : ::mlir::OpConversionPattern<::mlir::func::FuncOp> {
  using ::mlir::OpConversionPattern<::mlir::func::FuncOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(::mlir::func::FuncOp op,
                  ::mlir::func::FuncOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    (void)op;
    (void)adaptor;
    (void)rewriter;
    return ::mlir::failure();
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
   * legal rewrite patterns are used. */
  void runOnOperation() override {
    ::mlir::MLIRContext *ctx = &getContext();

    FuncyTensorAbiTypeConverter typeConverter(ctx);
    ::mlir::ConversionTarget target(*ctx);
    ::mlir::RewritePatternSet patterns(ctx);

    target.addDynamicallyLegalOp<::mlir::func::FuncOp>(
        [&](::mlir::func::FuncOp funcOp) {
          return typeConverter.isLegal({funcOp.getFunctionType().getInputs()});
        });
    /* TODO: func.return, funcy.pack, funcy.match, funcy.yield,
     * funcy.closure_create, funcy.closure_app, funcy.caf, funcy.caf_ref, print,
     * scf.if, scf.yield */

    if (::mlir::failed(::mlir::applyPartialConversion(getOperation(), target,
                                                      std::move(patterns)))) {
      signalPassFailure();
    }
  }
};
} // namespace

} // namespace funcy