#include <funcy/conversions/Passes.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/Dialect/LLVMIR/LLVMDialect.h>

namespace funcy {

#define GEN_PASS_DEF_FUNCYRUNTIMEFINALIZE
#include <funcy/conversions/Passes.h.inc>

namespace {
struct FuncyRuntimeFinalizePass
    : impl::FuncyRuntimeFinalizeBase<FuncyRuntimeFinalizePass> {
  void runOnOperation() override {}
};
} // namespace

} // namespace funcy