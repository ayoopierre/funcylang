#pragma once

#include "funcy/backend/TreeIR.h"

#include "llvm/Support/Error.h"
#include "llvm/ADT/StringRef.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/OwningOpRef.h"

#include <memory>
#include <string>

namespace funcy::backend {

enum class Target { Auto, CPU, GPU };

struct CompileOptions {
  Target target = Target::Auto;
  int optimizationLevel = 2;
};

llvm::Expected<tree::Program> parseTreeIRJson(llvm::StringRef source);
llvm::Expected<mlir::OwningOpRef<mlir::ModuleOp>> lowerToMLIR(
    const tree::Program &program, mlir::MLIRContext &context);
llvm::Error runLoweringPipeline(mlir::ModuleOp module, Target target,
                                int optimizationLevel);
const char *toString(Target target);

} // namespace funcy::backend
