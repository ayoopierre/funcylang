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

// Constant operations - one per HIR literal
// Most of those operations have 1-1 mappings with some MLIR builtin dialect op.

def funcyI64Op : funcyOp<"i64", [Pure]>{
    let summary = "i64 literal";

    let arguments = (ins I64Attr:$value);
    let results = (outs AnySignlessInteger:$result);

    let assemblyFormat = "$value attr-dict `:` type($result)";
    let builders = [
        OpBuilder<(ins "int64_t":$value)>
        // WARNING: Adding custom builder will make mlir-tablegen
        // genreate declaration but no definition. It is up to programmer
        // to provide definition. It should produce signature like:
        // void ::funcy::funcyd::funcyI64Op::build(::mlir::OpBuilder &opBuilder, ::mlir::OperationState &odsState, int64_t value);
    ];
}


def funcyI32Op : funcyOp<"i32", [Pure]>{
    let summary = "i32 literal";

    let arguments = (ins I32Attr:$value);
    let results = (outs AnySignlessInteger:$result);

    let assemblyFormat = "$value attr-dict `:` type($result)";
    let builders = [
        OpBuilder<(ins "int32_t":$value)>
    ];
}


def funcyI8Op : funcyOp<"i8", [Pure]>{
    let summary = "i8 literal";

    let arguments = (ins I8Attr:$value);
    let results = (outs AnySignlessInteger:$result);

    let assemblyFormat = "$value attr-dict `:` type($result)";
    let builders = [
        OpBuilder<(ins "int8_t":$value)>
    ];
}

// We operate on bool in MLIR/LLVM this is i1
def funcyBoolOp : funcyOp<"bool", [Pure]>{
    let summary = "bool literal";

    let arguments = (ins I1Attr:$value);
    let results = (outs AnySignlessInteger:$result);

    let assemblyFormat = "$value attr-dict `:` type($result)";
    let builders = [
        OpBuilder<(ins "bool":$value)>
    ];
}


// Constant operations for custom types
def funcyUnitOp : funcyOp<"unit", [Pure]> {
  let results = (outs funcyUnitType:$result);
  let assemblyFormat = "attr-dict";
}


def funcyWorldOp : funcyOp<"world", [Pure]> {
  let results = (outs funcyWorldType:$result);
  let assemblyFormat = "attr-dict";
}


// Should not be pure - cannot be eliminated, hoisted or 
// reordered in any way. Evaluation should end program.
def funcyErrorOp : funcyOp<"error"> {
  let summary = "aborts the program; a value of any type";
  let results = (outs AnyType:$result);
  let assemblyFormat = "attr-dict `:` type($result)";
}


// Builtins
// Scalar builtins



#endif
