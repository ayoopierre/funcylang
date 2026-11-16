# This directory only GENERATES code (target FuncyIncGen). It defines no library.

message(NOTICE "Adding funcy dialect target using TableGen")
# -I paths for mlir-tblgen. TableGen reads the *directory* property, so this must be
# include_directories(), not target_include_directories(). It only affects this directory.
include_directories(${MLIR_INCLUDE_DIRS} ${FUNCY_BACKEND_INCLUDE_DIR})

set(LLVM_TARGET_DEFINITIONS funcyDialect.td)
mlir_tablegen(FuncyDialect.h.inc   -gen-dialect-decls -dialect=funcy)
mlir_tablegen(FuncyDialect.cpp.inc -gen-dialect-defs  -dialect=funcy)

set(LLVM_TARGET_DEFINITIONS funcyTypes.td)
mlir_tablegen(FuncyTypes.h.inc   -gen-typedef-decls -typedefs-dialect=funcy)
mlir_tablegen(FuncyTypes.cpp.inc -gen-typedef-defs  -typedefs-dialect=funcy)

set(LLVM_TARGET_DEFINITIONS funcyAttrs.td)
mlir_tablegen(FuncyEnums.h.inc   -gen-enum-decls)
mlir_tablegen(FuncyEnums.cpp.inc -gen-enum-defs)
mlir_tablegen(FuncyAttrs.h.inc   -gen-attrdef-decls -attrdefs-dialect=funcy)
mlir_tablegen(FuncyAttrs.cpp.inc -gen-attrdef-defs  -attrdefs-dialect=funcy)

set(LLVM_TARGET_DEFINITIONS funcyOps.td)
mlir_tablegen(FuncyOps.h.inc   -gen-op-decls)
mlir_tablegen(FuncyOps.cpp.inc -gen-op-defs)

add_public_tablegen_target(FuncyIncGen)