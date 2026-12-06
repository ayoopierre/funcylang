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
      MLIR upstream ops.
    */
    target.addLegalDialect<funcyd::funcyDialect>();
    target.addIllegalOp<
        funcyd::funcyAddOp, funcyd::funcySubOp, funcyd::funcyMulOp,
        funcyd::funcyDivOp, funcyd::funcyRemOp, funcyd::funcyMinOp,
        funcyd::funcyMaxOp, funcyd::funcyAndOp, funcyd::funcyOrOp,
        funcyd::funcyHadamardProdOp, funcyd::funcyEqOp, funcyd::funcyNeOp,
        funcyd::funcyLtOp, funcyd::funcyLeOp, funcyd::funcyGtOp,
        funcyd::funcyGeOp, funcyd::funcyNegOp, funcyd::funcyNotOp,
        funcyd::funcyCastOp, funcyd::funcyMatMulOp, funcyd::funcyTransposeOp,
        funcyd::funcyReshapeOp, funcyd::funcySliceOp, funcyd::funcyMapOp,
        funcyd::funcyFoldOp>();

    ::mlir::RewritePatternSet patterns(&ctx);
    populateFuncyToStdPatterns(patterns);

    if (::mlir::failed(::mlir::applyPartialConversion(getOperation(), target,
                                                      std::move(patterns))))
      signalPassFailure();
  }
};
} // namespace

void populateFuncyToStdPatterns(::mlir::RewritePatternSet &patterns) {
  (void)patterns;
  return;
}
} // namespace funcy