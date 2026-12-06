include_directories(${MLIR_INCLUDE_DIRS})

set(LLVM_TARGET_DEFINITIONS Passes.td)
mlir_tablegen(Passes.h.inc --gen-pass-decls -name FuncyConversion)
add_public_tablegen_target(FuncyConversionPassIncGen)