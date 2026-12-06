#ifndef FUNCY_CONVERSIONS_PASSES_TD
#define FUNCY_CONVERSIONS_PASSES_TD

include "mlir/Pass/PassBase.td"

// "Template" arguments for pass is <"pass-name", OpName>, where
// OpName is the Op on which conversion is done in parallel. Essentially
// pass is run on all Ops of provided type as well as on their bodies.
// The important note is that those are done in parallel for present Ops.
// We have single ModuleOp so this may influence performance - perhaps we
// could do runs, over functions and CAFs however concurrent updates to 
// signatures may be hard to track (we ignore this for now).
def FuncyToStd : Pass<"funcy-to-std", "::mlir::ModuleOp"> {
    let summary = "Lower funcy builtin ops to arith/tensor/linalg";
    let description = [{
        Replace builtin ops (like funcy.add) by builtin MLIR ones.
        Since source .mlir file from HIR import should already be
        MLIR typed no type changes shall happen. Structural ops like
        CAFs, closures, pack/match and IO are left for funcy-to-runtime
        pass which shall interface the runtime.
    }];

    let dependentDialects = [
        "::mlir::arith::ArithDialect",
        "::mlir::cf::ControlFlowDialect",
        "::mlir::linalg::LinalgDialect",
        "::mlir::tensor::TensorDialect"
    ];
}

#endif
