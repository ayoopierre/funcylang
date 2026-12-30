#include <funcy/conversions/Passes.h>
#include <funcy/dialects/funcy/funcyDialect.h>

#include <mlir/IR/DialectRegistry.h>
#include <mlir/InitAllDialects.h>
#include <mlir/InitAllExtensions.h>
#include <mlir/InitAllPasses.h>
#include <mlir/Tools/mlir-opt/MlirOptMain.h>

/*
  funcy-opt: mlir-opt for the funcy pipeline. Registers the funcy dialect
  and the upstream dialects it is lowered through. Passes are registered
  here as they are added (funcy-to-std, closure conversion, ...).
*/
int main(int argc, char **argv) {
  ::mlir::registerAllPasses();
  ::funcy::registerFuncyToStd(); // --funcy-to-std
  ::funcy::registerFuncyTensorAbiPass();
  ::funcy::registerFuncyTensorAbiLowerPass();
  ::funcy::registerFuncyRuntimePreparePass(); // --funcy-rt-prepare
  ::funcy::registerFuncyToRuntimePass(); // --funcy-to-rt
  ::funcy::registerFuncyRuntimeFinalizePass(); // --funcy-rt-finalize

  ::mlir::DialectRegistry registry;
  ::mlir::registerAllDialects(registry);
  ::mlir::registerAllExtensions(registry); // bufferization models, ...
  registry.insert<::funcy::funcyd::funcyDialect>();

  return ::mlir::asMainReturnCode(
      ::mlir::MlirOptMain(argc, argv, "funcy optimizer driver\n", registry));
}