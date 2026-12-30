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

def FuncyTensorAbi : Pass<"funcy-tensor-abi", "::mlir::ModuleOp"> {
    let summary = "Introduce tensor views/publications";
    let description = [{
        Any new source of tensors is replaced with !funcy.tensor_publish
        and any new sinks for tensors is replaced with !funcy.tensor_view.
        In any intermediate straight-line tensor code tensors are managed
        by MLIR in "-one-shot-bufferize" pass.
    }];

    let dependentDialects = [
        "::mlir::LLVM::LLVMDialect",
        "funcy::funcyd::funcyDialect"
    ];
}

def FuncyTensorAbiLower : Pass<"funcy-tensor-abi-lower", "::mlir::ModuleOp">{
    let summary = "Lower tensor view/publish into memref ops";

    let dependentDialects = [
        "::mlir::memref::MemRefDialect",
        "::mlir::LLVM::LLVMDialect", // Call tensor allocation function
        "::mlir::bufferization::BufferizationDialect"
    ];
}

def FuncyRuntimePrepare : Pass<"funcy-rt-prepare", "::mlir::ModuleOp"> {
    let summary = "Prepare module op for runtime pass";
    let description = [{
        Perform part of structural changes. Creates
        module level symbols.
    }];

    let dependentDialects = [
        "::mlir::LLVM::LLVMDialect",
        "::mlir::func::FuncDialect",
        "::mlir::scf::SCFDialect",
        "::mlir::arith::ArithDialect"
    ];
}

def FuncyToRuntime : Pass<"funcy-to-rt", "::mlir::ModuleOp"> {
    let summary = "Lower funcy builtin ops to runtime utilities";
    let description = [{
        Non builtin ops like pack/match/closure creation and 
        appliction require runtime help to work properly. This
        is why we provide secondary pass that translates the
        functional semantics to calls to appropriate runtime
        mechanisms.
    }];

    // This is very conservative, may change in the future
    let dependentDialects = [
        "::mlir::cf::ControlFlowDialect",
        "::mlir::scf::SCFDialect",
        "::mlir::func::FuncDialect",
        "::mlir::arith::ArithDialect",
        "::mlir::LLVM::LLVMDialect",
        "::mlir::ub::UBDialect"
    ];
}

def FuncyRuntimeFinalize : Pass<"funcy-rt-finalize", "::mlir::ModuleOp"> {
    let summary = "Clean up and finalize conversions";
    let description = [{
        Finalize casts, attributes, linkage and unused declarations.
        Removes the phase-boundary casts involving funcy types, strips
        funcy.* attributes, erases unused runtime declarations and gives
        every defined function internal linkage, except _lang_start and
        the exported ones. Fails if anything from the funcy dialect remains.
    }];

    let options = [
        Option<"exportAll", "export-all", "bool", "false",
               "Keep every function external">,
        ListOption<"exports", "export", "std::string",
                   "Functions to keep external">
    ];

    let dependentDialects = [
        "::mlir::LLVM::LLVMDialect",
        "::mlir::func::FuncDialect"
    ];
}

#endif
