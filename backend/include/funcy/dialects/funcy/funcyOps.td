#ifndef FUNCY_OPS_TD
#define FUNCY_OPS_TD

include "funcyDialect.td"
include "funcyTypes.td"
include "mlir/Interfaces/SideEffectInterfaces.td"   // Pure, MemoryEffects
include "mlir/Interfaces/InferTypeOpInterface.td"   // InferTypeOpInterface
include "mlir/Interfaces/CallInterfaces.td"         // CallOpInterface, CallableOpInterface
include "mlir/Interfaces/FunctionInterfaces.td"     // FunctionOpInterface
include "mlir/Interfaces/ControlFlowInterfaces.td"  // RegionBranchOpInterface, terminators
include "mlir/IR/SymbolInterfaces.td"               // Symbol, SymbolTable
include "mlir/IR/OpAsmInterface.td"
include "mlir/IR/RegionKindInterface.td"

def funcyConstantOp : funcyOp<"constant", [Pure, ConstantLike]> {
    let summary = "integer type";
    let arguments = (ins AnyAttr:$value);
    // let result = (outs funcyAnyType);
    // let assemblyFormat = "$value attr-dict `:` type($result)";
    let hasFolder = 1; // OpFoldResult fold(FoldAdaptor) -> return getValue()
}

#endif
