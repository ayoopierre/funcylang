#pragma once

#include "mlir/IR/BuiltinOps.h"
#include "mlir/IR/MLIRContext.h"
#include "mlir/IR/OwningOpRef.h"
#include "llvm/ADT/StringRef.h"

#include "funcy/hir/Program.h"

namespace funcy {


::mlir::OwningOpRef<::mlir::ModuleOp> importHir(const hir::Program &program,
                                                ::mlir::MLIRContext &ctx,
                                                ::llvm::StringRef name);

}