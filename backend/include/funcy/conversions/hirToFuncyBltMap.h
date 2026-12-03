/*
  X-macro table of HIR builtins. One row per builtin name the frontend emits.

    HIR_BLT_UNARY (hirName, OpClass)  -> HirImporter::emitUnary<funcyd::OpClass>
    HIR_BLT_BINARY(hirName, OpClass)  -> HirImporter::emitBinary<funcyd::OpClass>
    HIR_BLT_CUSTOM(hirName, Handler)  -> HirImporter::hirBlt_##Handler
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

/* Scalar arithmetic and comparison */
HIR_BLT_BINARY(intadd, funcyAddOp)
HIR_BLT_BINARY(intdiv, funcyDivOp)
HIR_BLT_BINARY(inteq, funcyEqOp)
HIR_BLT_BINARY(chareq, funcyEqOp)

/* IO - sequenced with !funcy.world */
HIR_BLT_CUSTOM(putchar, PutChar)

HIR_BLT_UNARY(transpose, funcyTransposeOp)
HIR_BLT_BINARY(hadamard, funcyHadamardProdOp)
HIR_BLT_CUSTOM(reshape, Reshape)

#undef HIR_BLT_UNARY
#undef HIR_BLT_BINARY
#undef HIR_BLT_CUSTOM
