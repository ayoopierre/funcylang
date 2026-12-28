#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToStd.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

namespace funcy {
#define GEN_PASS_DEF_FUNCYTENSORABI
#include <funcy/conversions/Passes.h.inc>

namespace {

struct FuncyTensorAbiPass : impl::FuncyTensorAbiBase<FuncyTensorAbiPass> {
  using FuncyTensorAbiBase::FuncyTensorAbiBase;

  void runOnOperation() override {}
};
} // namespace

} // namespace funcy