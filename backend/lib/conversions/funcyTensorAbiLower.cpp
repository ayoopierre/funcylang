#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToStd.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>
#include <funcy/dialects/funcy/funcyTypes.h>

#include <mlir/Transforms/DialectConversion.h>
#include <mlir/Dialect/MemRef/IR/MemRef.h>

namespace funcy {
#define GEN_PASS_DEF_FUNCYTENSORABILOWER
#include <funcy/conversions/Passes.h.inc>

namespace {
struct FuncyTensorAbiLowerPass
    : impl::FuncyTensorAbiLowerBase<FuncyTensorAbiLowerPass> {
  using FuncyTensorAbiLowerBase::FuncyTensorAbiLowerBase;

  void runOnOperation() override {}
};
} // namespace
} // namespace funcy
