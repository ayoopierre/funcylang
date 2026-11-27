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

def funcyConstI64Op : funcyConstOp<"const_i64">{
    let summary = "i64 literal";

    let arguments = (ins I64Attr:$value);
    let results = (outs I64:$result);

    let assemblyFormat = [{
        $value attr-dict `:` type($result)
    }];
    let builders = [
        OpBuilder<(ins "int64_t":$value)>
        // WARNING: Adding custom builder will make mlir-tablegen
        // generate declaration but no definition. It is up to programmer
        // to provide definition. It should produce signature like:
        // void ::funcy::funcyd::funcyConstI64Op::build(::mlir::OpBuilder &opBuilder, ::mlir::OperationState &odsState, int64_t value);
    ];
}

def funcyConstI32Op : funcyConstOp<"const_i32">{
    let summary = "i32 literal";

    let arguments = (ins I32Attr:$value);
    let results = (outs I32:$result);

    let assemblyFormat = [{
        $value attr-dict `:` type($result)
    }];
    let builders = [
        OpBuilder<(ins "int32_t":$value)>
    ];
}


def funcyConstI8Op : funcyConstOp<"const_i8">{
    let summary = "i8 literal";

    let arguments = (ins I8Attr:$value);
    let results = (outs I8:$result);

    let assemblyFormat = [{
        $value attr-dict `:` type($result)
    }];
    let builders = [
        OpBuilder<(ins "int8_t":$value)>
    ];
}

def funcyConstF64Op : funcyConstOp<"const_f64">{
    let summary = "f64 literal";

    let arguments = (ins F64Attr:$value);
    let results = (outs F64:$result);

    let assemblyFormat = [{
        $value attr-dict `:` type($result)
    }];
    let builders = [
        OpBuilder<(ins "double":$value)>
    ];
}

def funcyConstF32Op : funcyConstOp<"const_f32">{
    let summary = "f32 literal";

    let arguments = (ins F32Attr:$value);
    let results = (outs F32:$result);

    let assemblyFormat = [{
        $value attr-dict `:` type($result)
    }];
    let builders = [
        OpBuilder<(ins "float":$value)>
    ];
}

// We operate on bool in MLIR/LLVM this is i1
def funcyConstBoolOp : funcyConstOp<"const_bool">{
    let summary = "bool literal";

    let arguments = (ins I1Attr:$value);
    let results = (outs I1:$result);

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

def funcyTransposeOp : funcyUnaryOp<"transpose">{
    let summary = "Rank-2 tensor transposition";
    let description = "Perform transposition of a rank-2 tensor";
}

def funcyPermuteOp : funcyUnaryOp<"permute">{
    let summary = "Tensor dimension permutation";
    let description = "Permutes the dimensions of a tensor according to a compile-time permutation.";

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

def funcyReshapeOp : funcyUnaryOp<"reshape">{
    let summary = "Tensor reshape";
    let description = "Reshapes a tensor to a compile-time static shape with the same element count.";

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

def funcyCastOp : funcyUnaryOp<"cast">{
    let summary = "Type conversion";
    let description = "Converts the operand to the given target type.";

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
        OpBuilder<
            (ins "::mlir::Type":$retType, "::mlir::Value":$lhs, "::mlir::Value":$rhs),
            [{
                // When passing variables to tbl-gened builders do not use "$"
                // Here we use normal builder overload
                // build : builder, state, type, opereands..., attributes
                build($_builder, $_state, retType, lhs, rhs);
            }]
        >,
    ];
}

// Basic arithmetic
def funcyAddOp : funcyBinOp<"add", [SameOperandsAndResultType, Commutative]> {
    let summary = "Binary addition operation";
    let description = "Takes two any type operands and performs addition."
        "Lowers based on operand types.";
}

def funcySubOp : funcyBinOp<"sub", [SameOperandsAndResultType]>{
    let summary = "Binary subtraction operation";
    let description = "Takes two any type operands and performs subtraction."
        "Lowers based on operand types.";
}

def funcyMulOp : funcyBinOp<"mul">{
    let summary = "Binary multiplication operation";
    let description = "Takes two any type operands and performs multiplication."
        "Lowers based on operand types.";
}

def funcyDivOp : funcyBinOp<"div">{
    let summary = "Binary division operation";
    let description = "Takes two any type operands and performs division."
        "Lowers based on operand types.";
}

def funcyAndOp : funcyBinOp<"and", [Commutative]>{
    let summary = "Binary and operation";
    let description = "Takes two any type operands and performs logical/bitwise and."
        "Lowers based on operand types.";
}

def funcyOrOp : funcyBinOp<"or", [Commutative]>{
    let summary = "Binary or operation";
    let description = "Takes two any type operands and performs logical/bitwise or."
        "Lowers based on operand types.";
}

// Max, min, eq ...
def funcyMaxOp : funcyBinOp<"max", [Commutative]>{
    let summary = "Binary maximum operation";
    let description = "Takes two any type operands and performs max."
        "Lowers based on operand types.";
}

def funcyMinOp : funcyBinOp<"min", [Commutative]>{
    let summary = "Binary minimum operation";
    let description = "Takes two any type operands and performs min."
        "Lowers based on operand types.";
}

def funcyEqOp : funcyBinOp<"eq", [Commutative]>{
    let summary = "Check for equality";
    let description = "Takes two any type operands and checks for equality.";
}

// Advanced algebra
def funcyHadamardProdOp : funcyBinOp<"hadamard_prod">{
    let summary = "Hadamard product";
    let description = "Takes two operands of any type and performs the Hadamard product. "
        "For scalars may lower to scalar multiplication; for tensors "
        "works elementwise with broadcasting.";
}

// Ops capturing functional semantics
def funcyClosureCreateOp : funcyOp<
    "closure_create",
    [Pure, DeclareOpInterfaceMethods<SymbolUserOpInterface>]
>{
    let summary = "Create a closure";
    let description = "Partially applies the referenced global callable to the captured values.";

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
            "::mlir::func::FuncOp":$callable,
            "::llvm::ArrayRef<mlir::Value>":$captures
        )>
    ];
}

// Not pure as callable may error
// Can be formed with generic builder
def funcyClosureAppOp : funcyOp<"closure_app">{
    let summary = "Apply a closure";
    let description = "Calls a closure with the remaining arguments.";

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

def funcyPackOp : funcyOp<"pack">{
    let summary = "";
    let description = "";

    let arguments = (ins
        StrAttr:$tag,
        Variadic<AnyType>:$args
    );

    let results = (outs
        Variadic<AnyType>:$result
    );

    let assemblyFormat = [{
        $tag `(` $args `)` attr-dict `,` type($args) `->` type($result)
    }];

    let builders = [
        OpBuilder<(ins
            "::llvm::StringRef":$tag,
            "::llvm::ArrayRef<::mlir::Value>":$args
        )>,
    ];
}
#endif
