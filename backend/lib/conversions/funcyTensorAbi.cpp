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
    addConversion([&](::mlir::RankedTensorType t) {
      (void)t;
      return ::mlir::LLVM::LLVMPointerType::get(ctx);
    });

    addSourceMaterialization(
        [&](::mlir::OpBuilder &builder, ::mlir::Type resultType,
            ::mlir::ValueRange inputs, ::mlir::Location loc) {
          /* TODO: It would be wise to do some assertions here... Expected
           * result type should be RankedTensorType with static shape and input
           * range should be a sinlg LLVm style pointer. */
          return funcyd::funcyTensorViewOp::create(builder, loc, resultType,
                                                   inputs);
        });

    addTargetMaterialization(
        [&](::mlir::OpBuilder &builder, ::mlir::Type targetType,
            ::mlir::ValueRange inputs, ::mlir::Location loc) {
          /* Again would be wise to assert... The expecter target type is LLVM
           * ptr type and input range should be a single RankedTensorType */
          return funcyd::funcyTensorPublishOp::create(builder, loc, targetType,
                                                      inputs);
        });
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
   * well as some control flow primitives */
  void runOnOperation() override {
    ::mlir::MLIRContext *ctx = &getContext();

    ::mlir::ConversionTarget target();
  }
};
} // namespace

} // namespace funcy