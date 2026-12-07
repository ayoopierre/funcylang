#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToStd.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/ControlFlow/IR/ControlFlowOps.h> // cf.assert (ControlFlow.h has only the dialect)
#include <mlir/Dialect/Linalg/IR/Linalg.h>
#include <mlir/Dialect/Tensor/IR/Tensor.h>
#include <mlir/Dialect/Utils/ReshapeOpsUtils.h> // getReassociationIndicesForReshape
#include <mlir/IR/TypeUtilities.h>              // getElementTypeOrSelf
#include <mlir/Transforms/DialectConversion.h>

#include <type_traits>

namespace funcy {

#define GEN_PASS_DEF_FUNCYTOSTD
#include <funcy/conversions/Passes.h.inc>

namespace {
/* Similarly to the hirToFuncy we implemet in anonymous namespace */

/*
  In arith dialect all ops related to addition, substraction,
  multiplication and division already have "Elementwise"
  attribute. This means that when used with tensors will
  already handle element by element application.
*/
template <class SrcOp, class IntOp, class FloatOp>
struct ElementwiseLowering : ::mlir::OpConversionPattern<SrcOp> {
  using ::mlir::OpConversionPattern<SrcOp>::OpConversionPattern;
  /*
    We get the Adaptor member of SrcOp - since this is a type
    we specify that OpAdaptor is a type.
  */
  using OpAdaptor = typename SrcOp::Adaptor;

  /*
    When providing void as IntOp/FloatOp we signal
    no mapping. Essentially constexpt will remove the
    branch.
  */
  ::mlir::LogicalResult
  matchAndRewrite(SrcOp op, OpAdaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Type elem = ::mlir::getElementTypeOrSelf(op.getResult());

    if constexpr (!std::is_void_v<IntOp>) {
      if (::llvm::isa<::mlir::IntegerType>(elem)) {
        rewriter.replaceOpWithNewOp<IntOp>(op, adaptor.getLhs(),
                                           adaptor.getRhs());
        return ::mlir::success();
      }
    }

    if constexpr (!std::is_void_v<FloatOp>) {
      if (::llvm::isa<::mlir::FloatType>(elem)) {
        rewriter.replaceOpWithNewOp<FloatOp>(op, adaptor.getLhs(),
                                             adaptor.getRhs());
        return ::mlir::success();
      }
    }
    return rewriter.notifyMatchFailure(op, "unsuported element type");
  }
};

template <class SrcOp, ::mlir::arith::CmpIPredicate intPred,
          ::mlir::arith::CmpFPredicate floatPred>
struct ComparatorLowering : ::mlir::OpConversionPattern<SrcOp> {
  using ::mlir::OpConversionPattern<SrcOp>::OpConversionPattern;
  using OpAdaptor = typename SrcOp::Adaptor;

  ::mlir::LogicalResult
  matchAndRewrite(SrcOp op, OpAdaptor adaptor,
                 ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Type elem = ::mlir::getElementTypeOrSelf(op.getLhs());

    if (::llvm::isa<::mlir::IntegerType>(elem)) {
      rewriter.replaceOpWithNewOp<::mlir::arith::CmpIOp>(
          op, intPred, adaptor.getLhs(), adaptor.getRhs());
      return ::mlir::success();
    }

    if (::llvm::isa<::mlir::FloatType>(elem)) {
      rewriter.replaceOpWithNewOp<::mlir::arith::CmpFOp>(
          op, floatPred, adaptor.getLhs(), op.getRhs());
      return ::mlir::success();
    }

    return rewriter.notifyMatchFailure(op, "unsuported element type");
  }
};

struct NegLowering : ::mlir::OpConversionPattern<funcyd::funcyNegOp> {
  /* This using is important smh, idk why but it does not compile. I guess it
   * needs declaration of this specializaton?
   */
  using mlir::OpConversionPattern<funcyd::funcyNegOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyNegOp op, funcyd::funcyNegOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Type elem = ::mlir::getElementTypeOrSelf(op.getType());

    if (::llvm::isa<::mlir::FloatType>(elem)) {
      rewriter.replaceOpWithNewOp<::mlir::arith::NegFOp>(op, adaptor.getArg());
      return ::mlir::success();
    }

    ::mlir::Value zero = ::mlir::arith::ConstantOp::create(
        rewriter, op->getLoc(), rewriter.getZeroAttr(elem));
    rewriter.replaceOpWithNewOp<::mlir::arith::SubIOp>(op, zero,
                                                       adaptor.getArg());
    return ::mlir::success();
  }
};

// struct CastLowering : ::mlir::OpConversionPattern<funcyd::funcyCastOp> {

// }

struct FuncyToStdPass : impl::FuncyToStdBase<FuncyToStdPass> {
  void runOnOperation() override {
    ::mlir::MLIRContext &ctx = getContext();

    ::mlir::ConversionTarget target(ctx);
    target.addLegalDialect<
        ::mlir::arith::ArithDialect, ::mlir::cf::ControlFlowDialect,
        ::mlir::linalg::LinalgDialect, ::mlir::tensor::TensorDialect>();

    /*
      Part of the funcy dialect will remain in source code. This is
      due to the fact that io, world, error, CAFs, closures, match/pack
      handling is done in later funcy-to-runtime pass. In this pass we
      perform simple cast-less substitution of funcy builtin ops to
      MLIR upstream ops. This is why we initially add funcyDialect
      as a legal one, after that we mark Ops we convert as illegal.
    */
    target.addLegalDialect<funcyd::funcyDialect>();
    // target.addIllegalOp<
    //     funcyd::funcyAddOp, funcyd::funcySubOp, funcyd::funcyMulOp,
    //     funcyd::funcyDivOp, funcyd::funcyRemOp, funcyd::funcyMinOp,
    //     funcyd::funcyMaxOp, funcyd::funcyAndOp, funcyd::funcyOrOp,
    //     funcyd::funcyHadamardProdOp, funcyd::funcyEqOp, funcyd::funcyNeOp,
    //     funcyd::funcyLtOp, funcyd::funcyLeOp, funcyd::funcyGtOp,
    //     funcyd::funcyGeOp, funcyd::funcyNegOp, funcyd::funcyNotOp,
    //     funcyd::funcyCastOp, funcyd::funcyMatMulOp, funcyd::funcyTransposeOp,
    //     funcyd::funcyReshapeOp, funcyd::funcySliceOp, funcyd::funcyMapOp,
    //     funcyd::funcyFoldOp>();
    target.addIllegalOp<funcyd::funcyAddOp, funcyd::funcyEqOp,
                        funcyd::funcyNegOp>();

    ::mlir::RewritePatternSet patterns(&ctx);
    populateFuncyToStdPatterns(patterns);

    if (::mlir::failed(::mlir::applyPartialConversion(getOperation(), target,
                                                      std::move(patterns))))
      signalPassFailure();
  }
};
} // namespace

void populateFuncyToStdPatterns(::mlir::RewritePatternSet &patterns) {
  patterns.add<
      ElementwiseLowering<funcyd::funcyAddOp, ::mlir::arith::AddIOp,
                          ::mlir::arith::AddFOp>,
      ComparatorLowering<funcyd::funcyEqOp, ::mlir::arith::CmpIPredicate::eq,
                         ::mlir::arith::CmpFPredicate::OEQ>,
      NegLowering>(patterns.getContext());
}
} // namespace funcy