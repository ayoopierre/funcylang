#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToStd.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/Linalg/IR/Linalg.h>
#include <mlir/Dialect/SCF/IR/SCF.h>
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
template <class SrcOp, typename IntOp, typename FloatOp>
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
   * needs declaration of this specializaton? */
  using ::mlir::OpConversionPattern<funcyd::funcyNegOp>::OpConversionPattern;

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

struct NotLowering : ::mlir::OpConversionPattern<funcyd::funcyNotOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyNotOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyNotOp op, funcyd::funcyNotOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Esieast way is to translate into ~v = (v ^ 1) */
    ::mlir::Value one = ::mlir::arith::ConstantOp::create(
        rewriter, op->getLoc(),
        rewriter.getOneAttr(adaptor.getArg().getType()));
    rewriter.replaceOpWithNewOp<::mlir::arith::XOrIOp>(op, adaptor.getArg(),
                                                       one);
    return ::mlir::success();
  }
};

struct CastLowering : ::mlir::OpConversionPattern<funcyd::funcyCastOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyCastOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyCastOp op, funcyd::funcyCastOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Casts are sourced from ::mlir::arith dialect and so they remain as
     * elementwise mappable. */
    ::mlir::Value arg = adaptor.getArg();
    ::mlir::Type argType = ::mlir::getElementTypeOrSelf(arg.getType());
    ::mlir::Type outType = op.getType();
    ::mlir::Type targetType = ::mlir::getElementTypeOrSelf(outType);

    if (argType == targetType) {
      rewriter.replaceOp(op, arg);
      return ::mlir::success();
    }
    /* We need to handle float-int, int-float casts as well as int-int and
     * float-float casts between diffrent bit-widths */
    unsigned int argWidth = argType.getIntOrFloatBitWidth(),
                 targetWidth = targetType.getIntOrFloatBitWidth();

    /*  float-to-float */
    if (::llvm::isa<::mlir::FloatType>(argType) &&
        ::llvm::isa<::mlir::FloatType>(targetType)) {
      if (argWidth < targetWidth) {
        rewriter.replaceOpWithNewOp<::mlir::arith::ExtFOp>(op, outType, arg);
      } else {
        rewriter.replaceOpWithNewOp<::mlir::arith::TruncFOp>(op, outType, arg);
      }
      return ::mlir::success();
    }

    /* int-to-float */
    if (::llvm::isa<::mlir::IntegerType>(argType) &&
        ::llvm::isa<::mlir::FloatType>(targetType)) {
      if (argType.getIntOrFloatBitWidth() == 1) {
        rewriter.replaceOpWithNewOp<::mlir::arith::UIToFPOp>(op, outType, arg);
      } else {
        rewriter.replaceOpWithNewOp<::mlir::arith::SIToFPOp>(op, outType, arg);
      }
      return ::mlir::success();
    }

    /* float-to-int */
    if (::llvm::isa<::mlir::FloatType>(argType) &&
        ::llvm::isa<::mlir::IntegerType>(targetType)) {
      rewriter.replaceOpWithNewOp<::mlir::arith::FPToSIOp>(op, outType, arg);
      return ::mlir::success();
    }

    /* int-to-int */
    if (::llvm::isa<::mlir::IntegerType>(argType) &&
        ::llvm::isa<::mlir::IntegerType>(targetType)) {
      if (argWidth > targetWidth) {
        rewriter.replaceOpWithNewOp<::mlir::arith::TruncIOp>(op, outType, arg);
      } else if (argWidth == 1) {
        rewriter.replaceOpWithNewOp<::mlir::arith::ExtUIOp>(op, outType, arg);
      } else {
        rewriter.replaceOpWithNewOp<::mlir::arith::ExtSIOp>(op, outType, arg);
      }
      return ::mlir::success();
    }

    return rewriter.notifyMatchFailure(op,
                                       "Cast applied to unknown builtin type");
  }
};

struct MatmulLowering : ::mlir::OpConversionPattern<funcyd::funcyMatMulOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyMatMulOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyMatMulOp op,
                  funcyd::funcyMatMulOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* We handle rank-1 tensor as dot-prod, rank-2 as matmul and generic as
     * manual impl with affine loops. For now we dont support arbitral rank
     * tensors. */
    ::mlir::Location loc = op->getLoc();
    ::mlir::Value lhs = adaptor.getLhs(), rhs = adaptor.getRhs();
    ::mlir::RankedTensorType lhsType =
        ::llvm::cast<::mlir::RankedTensorType>(lhs.getType());
    ::mlir::RankedTensorType rhsType =
        ::llvm::cast<::mlir::RankedTensorType>(rhs.getType());
    /* We know that matmul result is a tensor */
    ::mlir::RankedTensorType resultType =
        ::llvm::cast<::mlir::RankedTensorType>(op.getType());
    int64_t lhsRank = lhsType.getRank();
    int64_t rhsRank = rhsType.getRank();

    ::mlir::Value zero = ::mlir::arith::ConstantOp::create(
        rewriter, loc, rewriter.getZeroAttr(resultType.getElementType()));
    ::mlir::Value init = ::mlir::linalg::FillOp::create(
                             rewriter, loc, ::mlir::ValueRange{zero},
                             ::mlir::ValueRange{::mlir::tensor::EmptyOp::create(
                                 rewriter, loc, resultType.getShape(),
                                 resultType.getElementType())})
                             ->getResult(0);
    if (lhsRank == 2 && rhsRank == 2) {
      /* Simple matmul */
      rewriter.replaceOpWithNewOp<::mlir::linalg::MatmulOp>(
          op, ::mlir::TypeRange{resultType}, ::mlir::ValueRange{lhs, rhs},
          ::mlir::ValueRange{init});

      return ::mlir::success();
    }

    if (lhsRank == 1 && rhsRank == 1) {
      rewriter.replaceOpWithNewOp<::mlir::linalg::DotOp>(
          op, ::mlir::TypeRange{resultType}, ::mlir::ValueRange{lhs, rhs},
          ::mlir::ValueRange{init});

      return ::mlir::success();
    }

    if (lhsRank == 2 && rhsRank == 1) {
      rewriter.replaceOpWithNewOp<::mlir::linalg::MatvecOp>(
          op, ::mlir::TypeRange{resultType}, ::mlir::ValueRange{lhs, rhs},
          ::mlir::ValueRange{init});

      return ::mlir::success();
    }

    if (lhsRank == 1 && rhsRank == 2) {
      rewriter.replaceOpWithNewOp<::mlir::linalg::VecmatOp>(
          op, ::mlir::TypeRange{resultType}, ::mlir::ValueRange{lhs, rhs},
          ::mlir::ValueRange{init});
      return ::mlir::success();
    }

    /* Generic op would require a compile time passed array of dimensions to
     * contract. For this is not passed so we limit maximal tensor rank to at
     * most 2. Normally this may be implemneted as bunch of affine loops which
     * polly should optimize into efficent vectorized, block ops. Similar
     * argument is to be made on permutation for generic tranpose op. */
    return rewriter.notifyMatchFailure(
        op, "Matched high-rank tensor in matmul - not supported");
  }
};

struct TransposeLowering
    : ::mlir::OpConversionPattern<funcyd::funcyTransposeOp> {
  using ::mlir::OpConversionPattern<
      funcyd::funcyTransposeOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyTransposeOp op,
                  funcyd::funcyTransposeOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Replace with tensor transpose */
    ::mlir::RankedTensorType resultType =
        ::llvm::cast<::mlir::RankedTensorType>(op.getType());
    ::mlir::Value init = ::mlir::tensor::EmptyOp::create(
        rewriter, op->getLoc(), resultType.getShape(),
        resultType.getElementType());
    ::mlir::linalg::TransposeOp transposeOp =
        ::mlir::linalg::TransposeOp::create(rewriter, op->getLoc(),
                                            adaptor.getArg(), init,
                                            ::llvm::ArrayRef<int64_t>{1, 0});
    rewriter.replaceOp(op, transposeOp);
    return ::mlir::success();
  }
};

struct ReshapeLowering : ::mlir::OpConversionPattern<funcyd::funcyReshapeOp> {
  using ::mlir::OpConversionPattern<
      funcyd::funcyReshapeOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyReshapeOp op,
                  funcyd::funcyReshapeOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* We essentially have to wither collapse or expand each dimension. For if
     * we have a mappign from <2x2x2> -> <4x2> we see that for two first dims we
     * collapse and last is left unchanged. Essentially the rule is that we
     * iterate over source and target dims, and if current dim is larger than
     * current target one we split, and it otherwise we keep expanding shape by
     * merging dims. This data is already provided via MLIR helper */
    ::mlir::Value arg = adaptor.getArg();
    ::mlir::RankedTensorType argType =
        ::llvm::cast<::mlir::RankedTensorType>(arg.getType());
    ::mlir::RankedTensorType resultType =
        ::llvm::cast<::mlir::RankedTensorType>(op.getType());

    if (argType == resultType) {
      rewriter.replaceOp(op, arg);
      return ::mlir::success();
    }

    if (auto idxs =
            ::mlir::getReassociationIndicesForReshape(argType, resultType)) {
      if (argType.getRank() > resultType.getRank()) {
        rewriter.replaceOpWithNewOp<::mlir::tensor::CollapseShapeOp>(
            op, resultType, arg, *idxs);
      } else {
        rewriter.replaceOpWithNewOp<::mlir::tensor::ExpandShapeOp>(
            op, resultType, arg, *idxs);
      }

      return ::mlir::success();
    }

    /* Non exapandable and non collapsable is a normal reshape to static shape
     */
    auto shapeType = ::mlir::RankedTensorType::get({resultType.getRank()},
                                                   rewriter.getI64Type());
    ::mlir::Value shape = ::mlir::arith::ConstantOp::create(
        rewriter, op.getLoc(),
        ::mlir::DenseIntElementsAttr::get(shapeType, resultType.getShape()));
    rewriter.replaceOpWithNewOp<::mlir::tensor::ReshapeOp>(op, resultType, arg,
                                                           shape);
    return ::mlir::success();
  }
};

struct SliceLowering : ::mlir::OpConversionPattern<funcyd::funcySliceOp> {
  using ::mlir::OpConversionPattern<funcyd::funcySliceOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcySliceOp op,
                  funcyd::funcySliceOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Current slice version in runtime will produce a static shape and runtime
     * valued offsets are provided to select which part of the tensor we use.
     * For instance in ex6 in hir we do %0 = funcy.slice %arg0[%arg1, %arg2] :
     * (tensor<4x4xf32>, i32, i32) -> tensor<2x2xf32>. Since we know that out
     * shape is <2x2xf32> we know that we take 2x2 tensor at offset %arg1x%arg2.
     * This is not that expressive. In the future we should have a option to
     * provide static templetized version compiled into op attributes during HIR
     * import and runtime dispatch one, here we would have two paths currnt one
     * and other parametrized statically. Additionally current implementation is
     * really inefficient since we do per dimension asserion and in many cases
     * type-checker may already handle bunch of checks which further motivates
     * the statically parametrized slice...*/
    ::mlir::Location loc = op->getLoc();
    ::mlir::RankedTensorType argType =
        ::llvm::cast<::mlir::RankedTensorType>(adaptor.getSource().getType());
    ::mlir::RankedTensorType resultType =
        ::llvm::cast<::mlir::RankedTensorType>(op.getType());

    ::llvm::SmallVector<::mlir::OpFoldResult> offsets, sizes, strides;
    for (auto [dim, offset] : ::llvm::enumerate(adaptor.getOffsets())) {
      ::mlir::Value idx = ::mlir::arith::IndexCastOp::create(
          rewriter, loc, rewriter.getIndexType(), offset);
      int64_t maxOff = argType.getDimSize(dim) - resultType.getDimSize(dim);
      ::mlir::Value low =
          ::mlir::arith::ConstantIndexOp::create(rewriter, loc, 0);
      ::mlir::Value high =
          ::mlir::arith::ConstantIndexOp::create(rewriter, loc, maxOff);

      ::mlir::Value belowLow = ::mlir::arith::CmpIOp::create(
          rewriter, loc, ::mlir::arith::CmpIPredicate::slt, idx, low);
      ::mlir::Value aboveHigh = ::mlir::arith::CmpIOp::create(
          rewriter, loc, ::mlir::arith::CmpIPredicate::sgt, idx, high);
      ::mlir::Value notOk =
          ::mlir::arith::OrIOp::create(rewriter, loc, belowLow, aboveHigh);
      ::mlir::scf::IfOp::create(
          rewriter, loc, notOk,
          [&](::mlir::OpBuilder &builder, ::mlir::Location loc) {
            funcyd::funcyErrorOp::create(
                builder, loc,
                ::mlir::IntegerType::get(builder.getContext(), 8));
            ::mlir::scf::YieldOp::create(builder, loc, {});
          });

      offsets.push_back(idx);
      sizes.push_back(rewriter.getIndexAttr(resultType.getDimSize(dim)));
      strides.push_back(rewriter.getIndexAttr(1));
    }

    rewriter.replaceOpWithNewOp<::mlir::tensor::ExtractSliceOp>(
        op, resultType, adaptor.getSource(), offsets, sizes, strides);
    return ::mlir::success();
  }
};

struct MapLowering : ::mlir::OpConversionPattern<funcyd::funcyMapOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyMapOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyMapOp op, funcyd::funcyMapOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    /* Here we have a very simple affine map of [i] -> [i]. Can be easilt
     * vectorized or chunked. */
    ::mlir::Location loc = op->getLoc();
    ::mlir::MLIRContext *ctx = rewriter.getContext();
    ::mlir::RankedTensorType resultType =
        ::mlir::cast<::mlir::RankedTensorType>(op.getType());
    int64_t rank = resultType.getRank();
    ::mlir::Value fn = adaptor.getFn();

    /* This essentially creates AFFINE identiy map ([i] -> [i]) */
    ::llvm::SmallVector<::mlir::AffineMap> maps(
        2, ::mlir::AffineMap::getMultiDimIdentityMap(rank, ctx));
    ::llvm::SmallVector<::mlir::utils::IteratorType> iters(
        rank, ::mlir::utils::IteratorType::parallel);

    auto init = ::mlir::tensor::EmptyOp::create(
        rewriter, loc, resultType.getShape(), resultType.getElementType());

    ::mlir::linalg::GenericOp generic = ::mlir::linalg::GenericOp::create(
        rewriter, loc, ::mlir::TypeRange{resultType},
        ::mlir::ValueRange{adaptor.getSource()}, ::mlir::ValueRange{init}, maps,
        iters,
        [&](::mlir::OpBuilder &b, ::mlir::Location l, ::mlir::ValueRange a) {
          ::mlir::Value y = funcyd::funcyClosureAppOp::create(
              b, l, resultType.getElementType(), fn, ::mlir::ValueRange{a[0]});
          ::mlir::linalg::YieldOp::create(b, l, y);
        });
    rewriter.replaceOp(op, generic->getResults());
    return ::mlir::success();
  }
};

struct FoldLowering : ::mlir::OpConversionPattern<funcyd::funcyFoldOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyFoldOp>::OpConversionPattern;
  /* Again we should provde a static op attribute with dimensions to reduce
   * against */
  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyFoldOp op, funcyd::funcyFoldOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Location loc = op->getLoc();
    ::mlir::RankedTensorType argType =
        ::llvm::cast<::mlir::RankedTensorType>(adaptor.getSource().getType());
    ::mlir::Type elem = argType.getElementType();
    ::mlir::Value fn = adaptor.getFn();

    ::mlir::Value acc0 = ::mlir::tensor::FromElementsOp::create(
        rewriter, loc, ::mlir::RankedTensorType::get({}, elem),
        ::mlir::ValueRange{adaptor.getInit()});

    /* Here we specify to reduce over all axies, however we should select dims
     * from static attribute - templated */
    ::llvm::SmallVector<int64_t> dims(argType.getRank());
    for (int64_t i{0}; i < argType.getRank(); ++i)
      dims[i] = i;

    ::mlir::linalg::ReduceOp reduce = ::mlir::linalg::ReduceOp::create(
        rewriter, loc, ::mlir::ValueRange{adaptor.getSource()},
        ::mlir::ValueRange{acc0}, dims,
        [&](::mlir::OpBuilder &b, ::mlir::Location l, ::mlir::ValueRange a) {
          ::mlir::Value acc = funcyd::funcyClosureAppOp::create(
              b, l, elem, fn, ::mlir::ValueRange{a[0], a[1]});
          ::mlir::linalg::YieldOp::create(b, l, acc);
        });

    ::mlir::Value res = ::mlir::tensor::ExtractOp::create(
        rewriter, loc, reduce->getResult(0), ::mlir::ValueRange{});

    rewriter.replaceOp(op, res);
    return ::mlir::success();
  }
};

struct FillLowering : ::mlir::OpConversionPattern<funcyd::funcyFillOp> {
  using ::mlir::OpConversionPattern<funcyd::funcyFillOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyFillOp op, funcyd::funcyFillOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    (void)adaptor;
    ::mlir::RankedTensorType resultType =
        ::llvm::cast<::mlir::RankedTensorType>(op.getResult().getType());
    ::mlir::Value emptyTensor =
        ::mlir::tensor::EmptyOp::create(rewriter, op->getLoc(), resultType, {});

    ::llvm::SmallVector<::mlir::AffineMap> affineMap =
        ::llvm::SmallVector<::mlir::AffineMap>(
            2, ::mlir::AffineMap::getMultiDimIdentityMap(
                   resultType.getRank(), rewriter.getContext()));
    ::mlir::SmallVector<::mlir::utils::IteratorType> iterTypes =
        ::llvm::SmallVector<::mlir::utils::IteratorType>(
            resultType.getRank(), ::mlir::utils::IteratorType::parallel);

    ::mlir::linalg::GenericOp fillOp = ::mlir::linalg::GenericOp::create(
        rewriter, op->getLoc(), {resultType}, {}, emptyTensor, affineMap,
        iterTypes,
        [&](::mlir::OpBuilder &builder, ::mlir::Location loc,
            ::mlir::ValueRange operands) {
          ::mlir::linalg::YieldOp::create(builder, loc, operands);
        });

    rewriter.replaceOp(op, fillOp);
    return ::mlir::success();
  }
};

struct ZipWithLowering : ::mlir::OpConversionPattern<funcyd::funcyZipWithOp> {
  using ::mlir::OpConversionPattern<
      funcyd::funcyZipWithOp>::OpConversionPattern;

  ::mlir::LogicalResult
  matchAndRewrite(funcyd::funcyZipWithOp op,
                  funcyd::funcyZipWithOp::Adaptor adaptor,
                  ::mlir::ConversionPatternRewriter &rewriter) const override {
    ::mlir::Location loc = op->getLoc();
    ::mlir::MLIRContext *ctx = rewriter.getContext();
    ::mlir::RankedTensorType resultType =
        ::mlir::cast<::mlir::RankedTensorType>(op.getType());
    int64_t rank = resultType.getRank();
    ::mlir::Value fn = adaptor.getFn();

    /* This essentially creates AFFINE identiy map ([i] -> [i]) */
    ::llvm::SmallVector<::mlir::AffineMap> maps(
        op.getTensors().size() + 1 /* we need map per tensor and output */,
        ::mlir::AffineMap::getMultiDimIdentityMap(rank, ctx));
    ::llvm::SmallVector<::mlir::utils::IteratorType> iters(
        rank, ::mlir::utils::IteratorType::parallel);

    auto init = ::mlir::tensor::EmptyOp::create(
        rewriter, loc, resultType.getShape(), resultType.getElementType());

    ::mlir::linalg::GenericOp generic = ::mlir::linalg::GenericOp::create(
        rewriter, loc, ::mlir::TypeRange{resultType},
        ::mlir::ValueRange{op.getTensors()}, ::mlir::ValueRange{init}, maps,
        iters,
        [&](::mlir::OpBuilder &b, ::mlir::Location l,
            ::mlir::ValueRange valueRange) {
          ::mlir::Value y = funcyd::funcyClosureAppOp::create(
              b, l, resultType.getElementType(), fn, valueRange.drop_back());
          ::mlir::linalg::YieldOp::create(b, l, y);
        });
    rewriter.replaceOp(op, generic->getResults());
    return ::mlir::success();
  }
};

struct FuncyToStdPass : impl::FuncyToStdBase<FuncyToStdPass> {
  void runOnOperation() override {
    ::mlir::MLIRContext &ctx = getContext();

    ::mlir::ConversionTarget target(ctx);
    target.addLegalDialect<::mlir::arith::ArithDialect, ::mlir::scf::SCFDialect,
                           ::mlir::linalg::LinalgDialect,
                           ::mlir::tensor::TensorDialect>();

    /*
      Part of the funcy dialect will remain in source code. This is
      due to the fact that io, world, error, CAFs, closures, match/pack
      handling is done in later funcy-to-runtime pass. In this pass we
      perform simple cast-less substitution of funcy builtin ops to
      MLIR upstream ops. This is why we initially add funcyDialect
      as a legal one, after that we mark Ops we convert as illegal.
    */
    target.addLegalDialect<funcyd::funcyDialect>();
    // clang-format off
    target.addIllegalOp<
      /* Elementwise op */
      funcyd::funcyAddOp,
      funcyd::funcySubOp,
      funcyd::funcyMulOp,
      funcyd::funcyDivOp,
      funcyd::funcyRemOp,
      funcyd::funcyMinOp,
      funcyd::funcyMaxOp,
      funcyd::funcyAndOp,
      funcyd::funcyOrOp,
      funcyd::funcyHadamardProdOp,
      /* Comparison op */
      funcyd::funcyEqOp,
      funcyd::funcyNeOp,
      funcyd::funcyLtOp,
      funcyd::funcyLeOp,
      funcyd::funcyGtOp,
      funcyd::funcyGeOp,
      /* Negation op */
      funcyd::funcyNegOp,
      /* Not op */
      funcyd::funcyNotOp,
      /* Cast op */
      funcyd::funcyCastOp,
      /* Matmul op */
      funcyd::funcyMatMulOp,
      /* Transpose op */
      funcyd::funcyTransposeOp,
      /* Reshape op */
      funcyd::funcyReshapeOp,
      /* Slice op*/
      funcyd::funcySliceOp,
      /* Map op */
      funcyd::funcyMapOp,
      /* Fold op */
      funcyd::funcyFoldOp,
      /* Fill op */
      funcyd::funcyFillOp,
      /* Zip with op */
      funcyd::funcyZipWithOp
      >();
    // clang-format on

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
      // clang-format off
      /* Elementwise ops */
      ElementwiseLowering<funcyd::funcyAddOp, ::mlir::arith::AddIOp, ::mlir:: arith::AddFOp>,
      ElementwiseLowering<funcyd::funcySubOp, ::mlir::arith::SubIOp, ::mlir:: arith::SubFOp>,
      ElementwiseLowering<funcyd::funcyMulOp, ::mlir::arith::MulIOp, ::mlir:: arith::MulFOp>,
      ElementwiseLowering<funcyd::funcyDivOp, ::mlir::arith::DivSIOp, ::mlir::arith::DivFOp>,
      ElementwiseLowering<funcyd::funcyRemOp, ::mlir::arith::RemSIOp, void>,
      ElementwiseLowering<funcyd::funcyMinOp, ::mlir::arith::MinSIOp, ::mlir::arith::MinimumFOp>,
      ElementwiseLowering<funcyd::funcyMaxOp, ::mlir::arith::MaxSIOp, ::mlir::arith::MaximumFOp>,
      ElementwiseLowering<funcyd::funcyAndOp, ::mlir::arith::AndIOp, void>,
      ElementwiseLowering<funcyd::funcyOrOp, ::mlir:: arith::OrIOp, void>,
      /* Arith already hadles op well */
      ElementwiseLowering<funcyd::funcyHadamardProdOp, ::mlir::arith::MulIOp, ::mlir::arith::MulFOp>,
      /* Comparator ops */
      ComparatorLowering<funcyd::funcyEqOp, ::mlir::arith::CmpIPredicate::eq,  ::mlir::arith::CmpFPredicate::OEQ>,
      ComparatorLowering<funcyd::funcyNeOp, ::mlir::arith::CmpIPredicate::ne,  ::mlir::arith::CmpFPredicate::UNE>,
      ComparatorLowering<funcyd::funcyLtOp, ::mlir::arith::CmpIPredicate::slt, ::mlir::arith::CmpFPredicate::OLT>,
      ComparatorLowering<funcyd::funcyLeOp, ::mlir::arith::CmpIPredicate::sle, ::mlir::arith::CmpFPredicate::OLE>,
      ComparatorLowering<funcyd::funcyGtOp, ::mlir::arith::CmpIPredicate::sgt, ::mlir::arith::CmpFPredicate::OGT>,
      ComparatorLowering<funcyd::funcyGeOp, ::mlir::arith::CmpIPredicate::sge, ::mlir::arith::CmpFPredicate::OGE>,
      /* Negation ops */
      NegLowering,
      /* Not ops */
      NotLowering,
      /* Cast op */
      CastLowering,
      /* Matmul op*/
      MatmulLowering,
      /* Transpose op */
      TransposeLowering,
      /* Rehsape op */
      ReshapeLowering,
      /* Slice op */
      SliceLowering,
      /* Map op */
      MapLowering,
      /* Fold op */
      FoldLowering,
      /*  */
      FillLowering,
      /* */
      ZipWithLowering
      // clang-format on
      >(patterns.getContext());
}
} // namespace funcy