#ifndef FUNCY_DIALECT_TD
#define FUNCY_DIALECT_TD

include "mlir/IR/OpBase.td"
include "mlir/IR/AttrTypeBase.td"

def funcyDialect : Dialect
{
    let name = "funcy";
    let cppNamespace = "::funcy::funcyd";
    let summary = "Intermediate dialect for funcylang";
    let description = [{
        Abtractions allowin import of HIR into MLIR ecosystem.
    }];

    // let cppClassName = "FuncyDialect";

    // Enable once FuncyTypes.td and FuncyAttrs.td exist and included
    // let useDefaultTypePrinterParser = 1;
    // let useDefaultAttributePrinterParser = 1;

    let dependentDialects = [
        "::mlir::arith::ArithDialect",
        "::mlir::func::FuncDialect",
        "::mlir::linalg::LinalgDialect",
        "::mlir::memref::MemrefDialect"
    ];

    // Once folds are implemented provide constant materialization
    // let hasConstantMaterializer = 1;

    // Once we have canonicalization pass
    // let hasCanonicalizer = 1;
}

class funcyOp<string mnemonic, list<Trait> traits = []> : Op<funcyDialect, mnemonic, traits>;

#endif // !!! NO NEW LINE GIVES ERROR - mlir-tablegen BUG
