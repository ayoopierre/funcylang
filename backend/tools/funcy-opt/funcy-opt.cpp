#include <funcy/dialects/funcy/funcyDialect.h>

#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/Linalg/IR/Linalg.h>
#include <mlir/Dialect/SCF/IR/SCF.h>
#include <mlir/Dialect/Tensor/IR/Tensor.h>
#include <mlir/IR/DialectRegistry.h>
#include <mlir/Tools/mlir-opt/MlirOptMain.h>
#include <mlir/Transforms/Passes.h>

/*
  funcy-opt: mlir-opt for the funcy pipeline. Registers the funcy dialect
  and the upstream dialects it is lowered through. Passes are registered
  here as they are added (funcy-to-std, closure conversion, ...).
*/
int main(int argc, char **argv) {
  ::mlir::registerTransformsPasses(); // canonicalize, cse, inline, ...

  ::mlir::DialectRegistry registry;
  registry.insert<::funcy::funcyd::funcyDialect, ::mlir::func::FuncDialect,
                  ::mlir::arith::ArithDialect, ::mlir::scf::SCFDialect,
                  ::mlir::tensor::TensorDialect,
                  ::mlir::linalg::LinalgDialect>();

  return ::mlir::asMainReturnCode(
      ::mlir::MlirOptMain(argc, argv, "funcy optimizer driver\n", registry));
}
