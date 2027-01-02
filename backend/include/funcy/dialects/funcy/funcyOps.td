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

include "mlir/Dialect/LLVMIR/LLVMOpBase.td"   // LLVM_AnyPointer

// Most of those operations have 1-1 mappings with some MLIR builtin dialect op.
// Constant operations - one per HIR literal
class funcyConstOp<string mnemonic, list<Trait> extraTraits = []> : funcyOp<
    mnemonic,
    !listconcat([Pure], extraTraits)
>{
    let results = (outs AnyType:$result);
}

// Scalar literals are emitted as arith.constant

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

    let assemblyFormat = [{
        $arg attr-dict `:` functional-type($arg, $result)
    }];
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

    let hasVerifier = 1;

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

}

def funcyFillOp : funcyUnaryOp<"fill">{
    let summary = "Create tensor filled with one value";

    // Ensure argument is of scalar type
    let hasVerifier = 1;
}

// Binary operations
class funcyBinOp<string mnemonic, list<Trait> extraTraits = []> : funcyOp<
    mnemonic,
    !listconcat([Pure], extraTraits)
>{
    let arguments = (ins AnyType:$lhs, AnyType:$rhs);
    let results = (outs AnyType:$result);

    let assemblyFormat = [{
        $lhs `,` $rhs attr-dict `:` functional-type(operands, results)
    }];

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

def funcyMulOp : funcyBinOp<"mul", [SameOperandsAndResultType, Commutative]>{
    let summary = "Scalar multiplication";
    let description = "Multiplies two scalars. Tensors use funcy.hadamard_prod "
        "(element-wise) or funcy.matmul (contraction).";
    let hasVerifier = 1;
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
        "Element-wise over tensors of the same shape (no broadcasting).";
}

def funcyRemOp : funcyBinOp<"rem", [SameOperandsAndResultType]>{
    let summary = "Integer remainder";
    let description = "Remainder of truncating division; the sign follows the dividend.";
}

// Comparisons: result is i1, or a tensor of i1 with the operand shape.
def funcyNeOp : funcyBinOp<"ne", [Commutative]>{
    let summary = "Check for inequality";
}

def funcyLtOp : funcyBinOp<"lt">{
    let summary = "Less than";
}

def funcyLeOp : funcyBinOp<"le">{
    let summary = "Less than or equal";
}

def funcyGtOp : funcyBinOp<"gt">{
    let summary = "Greater than";
}

def funcyGeOp : funcyBinOp<"ge">{
    let summary = "Greater than or equal";
}

def funcyNegOp : funcyUnaryOp<"neg", [SameOperandsAndResultType]>{
    let summary = "Arithmetic negation";
}

def funcyNotOp : funcyUnaryOp<"not", [SameOperandsAndResultType]>{
    let summary = "Logical negation";
}

// Tensor contraction: last axis of lhs with the first axis of rhs.
def funcyMatMulOp : funcyBinOp<"matmul">{
    let summary = "Tensor multiplication";
    let description = [{
        Contracts the last axis of `lhs` with the first axis of `rhs`:
        tensor<A..xK> * tensor<KxB..> -> tensor<A..xB..>. Rank-2 operands
        give matrix multiplication, rank-1 operands the dot product (rank 0).
    }];
    let hasVerifier = 1;
}

def funcySliceOp : funcyOp<"slice", [Pure]>{
    let summary = "Static-size tensor slice";
    let description = [{
        Extracts a sub-tensor starting at the runtime `offsets` (one i32 per
        dimension). The sizes are the result shape, the stride is 1.
    }];

    let arguments = (ins
        AnyRankedTensor:$source,
        Variadic<I32>:$offsets
    );

    let results = (outs AnyRankedTensor:$result);

    let assemblyFormat = [{
        $source `[` $offsets `]` attr-dict `:` functional-type(operands, results)
    }];

    let hasVerifier = 1;
}

def funcyMapOp : funcyOp<"map", [Pure]>{
    let summary = "Apply a function to every tensor element";
    let description = [{
        `fn : (a) -> b` applied to each element of `tensor<S x a>` gives
        `tensor<S x b>`. Applications are independent.
    }];

    let arguments = (ins
        funcyClosureType:$fn,
        AnyRankedTensor:$source
    );

    let results = (outs AnyRankedTensor:$result);

    let assemblyFormat = [{
        $fn `,` $source attr-dict `:` functional-type(operands, results)
    }];

    let hasVerifier = 1;
}

def funcyZipWithOp : funcyOp<"zip_with", [Pure]>{
    let summary = "Zip k tensors together";
    let description = [{
        Generalization of map function. Essentially allows
        to apply a function to every element of k-tensors
        at the same time. `fn : (a, ...) -> b` applied to
        each element of tensors `tensor<S x a> ...` gives
        a `tensor<S x b>`.
    }];

    let arguments = (ins
        funcyClosureType:$fn,
        Variadic<AnyRankedTensor>:$tensors
    );

    let results = (outs
        AnyRankedTensor:$result
    );

    // Ensure all tensors are of same shape
    let hasVerifier = 1;
}

def funcyFoldOp : funcyOp<"fold", [Pure]>{
    let summary = "Reduce all tensor elements";
    let description = [{
        Combines all elements of `source` with the associative `fn : (e, e) -> e`
        whose identity is `init`. Elements may be combined in any order.
    }];

    let arguments = (ins
        funcyClosureType:$fn,
        AnyType:$init,
        AnyRankedTensor:$source
    );

    let results = (outs AnyType:$result);

    let assemblyFormat = [{
        $fn `,` $init `,` $source attr-dict `:` functional-type(operands, results)
    }];

    let hasVerifier = 1;
}

// Ops capturing functional semantics
def funcyClosureCreateOp : funcyOp<
    "closure_create",
    [Pure, DeclareOpInterfaceMethods<SymbolUserOpInterface>]
>{
    let summary = "Create a closure";
    let description = [{
        Partially applies the referenced global function to the captured
        values. The result signature holds the remaining arguments. With no
        captures this is a plain function value.
    }];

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
}

// Not pure as callable may error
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

    let hasVerifier = 1;
}

def funcyPackOp : funcyOp<"pack", [Pure]>{
    let summary = "Construct a tagged value";
    let description = [{
        Packs the operands together with a constructor tag into an opaque
        !funcy.pack value.
    }];

    let arguments = (ins
        I64Attr:$tag,
        Variadic<AnyType>:$fields
    );

    let results = (outs
        funcyPackType:$result
    );

    let assemblyFormat = [{
        $tag `(` $fields `)` attr-dict `:` functional-type($fields, $result)
    }];
}

def funcyMatchOp : funcyOp<"match", [RecursiveMemoryEffects]>{
    let summary = "Destructure a tagged value";
    let description = [{
        Selects the alternative whose tag equals the scrutinee's tag. Region i
        belongs to tags[i]; its entry block arguments are the unpacked fields.
        Each region ends with funcy.yield of the result. A tag without an
        alternative is a runtime error.
    }];

    let arguments = (ins
        funcyPackType:$scrutinee,
        DenseI64ArrayAttr:$tags
    );

    let results = (outs
        AnyType:$result
    );

    let regions = (region VariadicRegion<SizedRegion<1>>:$alts);

    let assemblyFormat = [{
        $scrutinee `tags` $tags attr-dict `:` type($result) $alts
    }];

    let hasVerifier = 1;
}

// Constant applicative forms - top level values evaluated at most once
def funcyCafOp : funcyOp<"caf", [Symbol, IsolatedFromAbove]>{
    let summary = "Constant applicative form";
    let description = [{
        A global value defined by its body. The body is evaluated on first
        use and then shared. Read with funcy.caf_ref.
    }];

    let arguments = (ins
        SymbolNameAttr:$sym_name,
        TypeAttr:$type
    );

    let regions = (region SizedRegion<1>:$body);

    let assemblyFormat = [{
        $sym_name `:` $type attr-dict-with-keyword $body
    }];

    let hasVerifier = 1;
}

def funcyCafRefOp : funcyOp<
    "caf_ref",
    [Pure, DeclareOpInterfaceMethods<SymbolUserOpInterface>]
>{
    let summary = "Read a CAF";

    let arguments = (ins
        FlatSymbolRefAttr:$caf
    );

    let results = (outs
        AnyType:$result
    );

    let assemblyFormat = [{
        $caf attr-dict `:` type($result)
    }];
}

def funcyYieldOp : funcyOp<
    "yield",
    [Pure, Terminator, ReturnLike, ParentOneOf<["funcyCafOp", "funcyMatchOp"]>]
>{
    let summary = "Yield the value of a CAF body or match alternative";

    let arguments = (ins
        AnyType:$value
    );

    let assemblyFormat = [{
        $value attr-dict `:` type($value)
    }];
}

// IO builtins. Effects are ordered by the !funcy.world SSA chain,
// the MemWrite effect keeps them from being removed or reordered.
def funcyPutCharOp : funcyOp<"putchar", [MemoryEffects<[MemWrite]>]>{
    let summary = "Write a character to stdout";

    let arguments = (ins
        funcyWorldType:$world,
        I8:$value
    );

    let results = (outs
        funcyWorldType:$result
    );

    let assemblyFormat = [{
        $world `,` $value attr-dict
    }];
}

// Tensor related functions
def funcyTensorViewOp : funcyOp<"tensor_view", [Pure]>{
    let summary = "Create read-only tensor view from pointer";

    let arguments = (ins
        LLVM_AnyPointer:$buffer
    );

    let results = (outs
        AnyStaticShapeTensor:$result
    );

    let assemblyFormat = [{
        $buffer attr-dict `:` type($buffer) `to` type($result)
    }];

    let hasFolder = 1; // view(publish(t)) -> t
}

def funcyTensorPublishOp : funcyOp<"tensor_publish", [Pure]>{
    let summary = "Create a pointer from a tensor";
    let description = [{
        Create a pointer from a tensor. This is used as a portable
        representation passed around between boundaries of straight-
        line tensor code.
    }];

    let arguments = (ins
        AnyStaticShapeTensor:$tensor
    );

    let results = (outs
        LLVM_AnyPointer:$buffer
    );

    let assemblyFormat = [{
        $tensor attr-dict `:` type($tensor) `to` type($buffer)
    }];

    let hasFolder = 1; // publish(view(p)) -> p
}
#endif
