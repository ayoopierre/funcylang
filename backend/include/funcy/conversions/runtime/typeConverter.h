#pragma once

#include <funcy/conversions/Passes.h>
#include <funcy/conversions/funcyToRuntime.h>
#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyOps.h>
#include <mlir/Transforms/DialectConversion.h>

#include <mlir/Dialect/LLVMIR/LLVMDialect.h>

namespace funcy {
struct FuncyToRuntimeTypeConverter : ::mlir::TypeConverter {
  FuncyToRuntimeTypeConverter(::mlir::MLIRContext &ctx);

private:
  ::mlir::MLIRContext &ctx;
};
} // namespace funcy