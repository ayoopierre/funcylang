add_library(funcy_dialect
  funcyDialect.cpp
  funcyOps.cpp
  # Possibly some attr/type code.
)
add_library(funcy::dialect ALIAS funcy_dialect)

# Generated headers must exist before any .cpp here is compiled.
add_dependencies(funcy_dialect FuncyIncGen)

funcy_target_defaults(funcy_dialect)
target_link_libraries(funcy_dialect
  PUBLIC
    MLIRIR
    MLIRSupport
    MLIRBytecodeOpInterface     # generated ops implement it (properties)
    MLIRCallInterfaces
    MLIRControlFlowInterfaces   # ReturnLike
    MLIRFunctionInterfaces      # FunctionOpInterface for funcy.func
    MLIRSideEffectInterfaces    # Pure
    # dependentDialects in funcyDialect.td
    MLIRFuncDialect
    MLIRSCFDialect
    MLIRArithDialect
    MLIRLinalgDialect
    MLIRLLVMDialect
)