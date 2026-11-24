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

// Most of those operations have 1-1 mappings with some MLIR builtin dialect op.
// Constant operations - one per HIR literal
class funcyConstOp<string mnemonic, list<Trait> extraTraits = []> : funcyOp<
    mnemonic,
    !listconcat([Pure], extraTraits)
>{
    let results = (outs AnyType:$result);
}

def funcyI64Op : funcyConstOp<"i64">{
    let summary = "i64 literal";

    let arguments = (ins I64Attr:$value);
    let results = (outs AnySignlessInteger:$result);

    let assemblyFormat = [{
        $value attr-dict `:` type($result)
    }];
    let builders = [
        OpBuilder<(ins "int64_t":$value)>
        // WARNING: Adding custom builder will make mlir-tablegen
        // genreate declaration but no definition. It is up to programmer
        // to provide definition. It should produce signature like:
        // void ::funcy::funcyd::funcyI64Op::build(::mlir::OpBuilder &opBuilder, ::mlir::OperationState &odsState, int64_t value);
    ];
}


def funcyI32Op : funcyConstOp<"i32">{
    let summary = "i32 literal";

    let arguments = (ins I32Attr:$value);
    let results = (outs AnySignlessInteger:$result);

    let assemblyFormat = [{
        $value attr-dict `:` type($result)
    }];
    let builders = [
        OpBuilder<(ins "int32_t":$value)>
    ];
}


def funcyI8Op : funcyConstOp<"i8">{
    let summary = "i8 literal";

    let arguments = (ins I8Attr:$value);
    let results = (outs AnySignlessInteger:$result);

    let assemblyFormat = [{
        $value attr-dict `:` type($result)
    }];
    let builders = [
        OpBuilder<(ins "int8_t":$value)>
    ];
}

// We operate on bool in MLIR/LLVM this is i1
def funcyBoolOp : funcyConstOp<"bool">{
    let summary = "bool literal";

    let arguments = (ins I1Attr:$value);
    let results = (outs AnySignlessInteger:$result);

    let assemblyFormat = [{
        $value attr-dict `:` type($result)
    }];
    let builders = [
        OpBuilder<(ins "bool":$value)>
    ];
}


// Constant operations for custom types
def funcyUnitOp : funcyConstOp<"unit"> {
    let results = (outs funcyUnitType:$result);
    let assemblyFormat = [{ attr-dict }];
}


def funcyWorldOp : funcyConstOp<"world"> {
    let results = (outs funcyWorldType:$result);
    let assemblyFormat = [{ attr-dict }];
}

// Should not be pure - cannot be eliminated, hoisted or 
// reordered in any way. Evaluation should end program.
// This is why it is not a ordinary const op.
def funcyErrorOp : funcyOp<"error"> {
    let summary = "aborts the program; a value of any type";
    let results = (outs AnyType:$result);
    let assemblyFormat = [{
        attr-dict `:` type($result)
    }];
}

// Unary operations
class funcyUnaryOp<string mnemonic, list<Trait> extraTraits = []> : funcyOp<
    mnemonic,
    !listconcat([Pure], extraTraits)
>{
    let arguments = (ins AnyType:$arg);
    let results = (outs AnyType:$result);

    let builders = [
        OpBuilder<(ins "::mlir::Value":$arg)>,
    ];
}

def funcyTransposeOp : funcyUnaryOp<"transposeOp">{
    let summary = "Rank-2 tensor transposition";
    let description = "Perform transposition of a rank-2 tensor";
}

def funcyPermuteOp : funcyUnaryOp<"permuteOp">{
    let summary = "";

    let arguments = (ins
        AnyType:$arg,
        DenseI64ArrayAttr:$permutation // Not SSA argument - compile time attribute
    );

    // Here MLIR does not like ambiguity on return type.
    let assemblyFormat = [{
        $arg `,` $permutation attr-dict `:` functional-type($arg, $result)
    }];

    // We require front to provide this as additional builtin specialization info
    let builders = [
        OpBuilder<(ins
            "::mlir::Value":$arg,
            "::llvm::ArrayRef<int64_t>":$permutation
        )>,
    ];
}

def funcyReshapeOp : funcyUnaryOp<"reshapeOp">{
    let summary = "";
    let description = "";

    let arguments = (ins
        AnyType:$arg,
        DenseI64ArrayAttr:$shape
    );

    let assemblyFormat = [{
        $arg `,` $shape attr-dict `:` functional-type($arg, $result)
    }];

    let builders = [
        OpBuilder<(ins
            "::mlir::Value":$arg,
            "::llvm::ArrayRef<int64_t>":$shape
        )>,
    ];
}

def funcyCastOp : funcyUnaryOp<"castOp">{
    let summary = "";
    let description = "";

    let arguments = (ins
        AnyType:$arg,
        TypeAttr:$targetType
    );

    let assemblyFormat = [{
        $arg `,` $targetType attr-dict `:` functional-type($arg, $result)
    }];

    let builders = [
        OpBuilder<(ins
            "::mlir::Value":$arg,
            "::mlir::Type":$targetType
        )>,
    ];
}

// Binary operations
class funcyBinOp<string mnemonic, list<Trait> extraTraits = []> : funcyOp<
    mnemonic,
    !listconcat([Pure], extraTraits)
>{
    let arguments = (ins AnyType:$lhs, AnyType:$rhs);
    let results = (outs AnyType:$result);

    let builders = [
        OpBuilder<(ins "::mlir::Value":$lhs, "::mlir::Value":$rhs)>,
    ];
}

// Basic arithmetic
def funcyAddOp : funcyBinOp<"addOp", [SameOperandsAndResultType]> {
    let summary = "Binary addition operation";
    let description = "Takes two any type operands and performs addition."
        "Lowers based on operand types.";
}

def funcySubOp : funcyBinOp<"subOp", [SameOperandsAndResultType]>{
    let summary = "Binary substraction operation";
    let description = "Takes two any type operands and performs substraction."
        "Lowers based on operand types.";
}

def funcyMulOp : funcyBinOp<"mulOp">{
    let summary = "Binary multiplication operation";
    let description = "Takes two any type operands and performs multiplication."
        "Lowers based on operand types.";
}

def funcyDivOp : funcyBinOp<"divOp">{
    let summary = "Binary division operation";
    let description = "Takes two any type operands and performs division."
        "Lowers based on operand types.";
}

def funcyAndOp : funcyBinOp<"andOp">{
    let summary = "Binary and operation";
    let description = "Takes two any type operands and performs division."
        "Lowers based on operand types.";
}

def funcyOrOp : funcyBinOp<"orOp">{
    let summary = "Binary and operation";
    let description = "Takes two any type operands and performs division."
        "Lowers based on operand types.";
}

// Max, min, eq ...
def funcyMaxOp : funcyBinOp<"maxOp">{
    let summary = "Binary maximum operation";
    let description = "Takes two any type operands and performs max."
        "Lowers based on operand types.";
}

def funcyMinOp : funcyBinOp<"minOp">{
    let summary = "Binary minimum operation";
    let description = "Takes two any type operands and performs min."
        "Lowers based on operand types.";
}

def funcyEqOp : funcyBinOp<"eqOp">{
    let summary = "Check for equality";
    let description = "Takes two any type operands and checks for equality.";
}

// Advanced algerba
def funcyHadamardProdOp : funcyBinOp<"hadamardProdOp">{
    let summary = "Hadamard product";
    let description = "Takes any two type argument and perform Hadamard product."
        "In case of scalars may lower to scalar multiplication but for tensots"
        "works similar to broadcast";
}

// Ops capturing funcitonal semantics
def funcyClosureCreateOp : funcyOp<
    "closureCreateOp",
    [Pure, DeclareOpInterfaceMethods<SymbolUserOpInterface>]
>{
    let summary = "";
    let description = "";

    let arguments = (ins
        FlatSymbolRefAttr:$callable,
        Variadic<AnyType>:$captures
    );

    let results = (outs
        funcyClosureType:$result
    );

    let assemblyFormat = [{
        $callable `(` $captures `)` attr-dict `:` functional-type($captures, $result) 
    }];

    let builders = [
        OpBuilder<(ins
            "::llvm::StringRef":$callable,
            "::llvm::ArrayRef<::mlir::Value>":$captures
        )>
    ];
}

// Not pure as callable may error
def funcyClosureAppOp : funcyOp<"closureAppOp">{
    let summary = "";
    let description = "";

    let arguments = (ins
        funcyClosureType:$closure,
        Variadic<AnyType>:$args
    );

    let results = (outs
        AnyType:$result
    );

    let assemblyFormat = [{
        $closure `(` $args `)` attr-dict `:` type($closure) `,` functional-type($args, $result)
    }];
}

#endif
