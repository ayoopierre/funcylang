/*
  X-macro table of HIR builtins. One row per builtin name the frontend emits.
  The names and their typing rules are documented in docs/technical/builtins.md

    HIR_BLT_UNARY (hirName, OpClass)  -> HirImporter::emitUnary<funcyd::OpClass>
    HIR_BLT_BINARY(hirName, OpClass)  -> HirImporter::emitBinary<funcyd::OpClass>
    HIR_BLT_CUSTOM(hirName, Handler)  -> HirImporter::hirBlt_##Handler

  The first column must be the exact `blt` name from HIR. Names are
  overloaded: the same name is used for every scalar type and for tensors,
  and the result type of the use (taken from HIR) selects the lowering.

  Define only the categories you need before including; the rest expand to
  nothing. All three macros are undefined at the end of this file.
*/
#ifndef HIR_BLT_UNARY
#define HIR_BLT_UNARY(N, Op)
#endif
#ifndef HIR_BLT_BINARY
#define HIR_BLT_BINARY(N, Op)
#endif
#ifndef HIR_BLT_CUSTOM
#define HIR_BLT_CUSTOM(N, H)
#endif

/* Arithmetic - scalars and element-wise on tensors (mul: scalars only) */
HIR_BLT_BINARY(add, funcyAddOp)
HIR_BLT_BINARY(sub, funcySubOp)
HIR_BLT_BINARY(mul, funcyMulOp)
HIR_BLT_BINARY(div, funcyDivOp)
HIR_BLT_BINARY(rem, funcyRemOp)
HIR_BLT_BINARY(min, funcyMinOp)
HIR_BLT_BINARY(max, funcyMaxOp)
HIR_BLT_UNARY(neg, funcyNegOp)

/* Comparison - result is i1, or a tensor of i1 */
HIR_BLT_BINARY(eq, funcyEqOp)
HIR_BLT_BINARY(ne, funcyNeOp)
HIR_BLT_BINARY(lt, funcyLtOp)
HIR_BLT_BINARY(le, funcyLeOp)
HIR_BLT_BINARY(gt, funcyGtOp)
HIR_BLT_BINARY(ge, funcyGeOp)

/* Logic - i1 or tensor of i1 */
HIR_BLT_BINARY(and, funcyAndOp)
HIR_BLT_BINARY(or, funcyOrOp)
HIR_BLT_UNARY(not, funcyNotOp)

/* Conversion - target is the result type */
HIR_BLT_CUSTOM(cast, Cast)

/* Tensor operations */
HIR_BLT_BINARY(hadamard, funcyHadamardProdOp)
HIR_BLT_BINARY(matmul, funcyMatMulOp)
HIR_BLT_UNARY(transpose, funcyTransposeOp)
HIR_BLT_CUSTOM(reshape, Reshape)
HIR_BLT_CUSTOM(slice, Slice)
HIR_BLT_CUSTOM(map, Map)
HIR_BLT_CUSTOM(fold, Fold)
HIR_BLT_UNARY(fill, funcyFillOp)
HIR_BLT_CUSTOM(zipWith, ZipWith)

/* IO - threaded through !funcy.world */
HIR_BLT_CUSTOM(putchar, PutChar)

#undef HIR_BLT_UNARY
#undef HIR_BLT_BINARY
#undef HIR_BLT_CUSTOM
