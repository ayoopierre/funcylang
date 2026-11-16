#ifndef FUNCY_TYPES_TD
#define FUNCY_TYPES_TD

include "funcyDialect.td"
include "mlir/IR/AttrTypeBase.td"
include "mlir/IR/BuiltinTypeInterfaces.td"

class funcyType<string name, string typeMnemonic, list<Trait> traits = []> 
    : TypeDef<funcyDialect, name, traits>
{
    let mnemonic = typeMnemonic;
}

def funcyUnitType : funcyType<"Unit", "unit">{
    let summary = "A unit type";
    let description = [{
        Represent type that holds no information
    }];
}

def funcyWorldType : funcyType<"World", "world">{
    let summary = "World effect token";
    let description = [{
        Token used to represent event sequencing dependency
    }];
}

def funcyErrorType : funcyType<"Error", "error"> {
    let summary = "Error type";
    let description = [{
        Represent error value, on evaluation shall end program
    }];
}

// General HIR functions may not provide type annotations
// however since local bindings for functions, let expr
// and match expr do have those, and builting functions
// have fully saturated calls, we can do type inference
// pass on MLIR side, creating templetized copies of functions.
def funcyAnyType : funcyType<"Any", "any">{
    let summary = "Inferred type";
    let description = [{
        Used for type erasure, allowing backend to provide templated copies
    }];
}

// Represented in MLIR like:
// !funcy.closure<
//      functionType = (i32, i32) -> i32,
//      captureTypes = [i32]
// >
def funcyClosureType : funcyType<"Closure", "closure">{
    let summary = "Closure type";

    let description = [{
        Represent a callable together with its captured enviroment.
    }];

    let parameters = (ins
        "::mlir::FunctionType":$functionType,
        ArrayRefParameter<"::mlir::Type">:$captureTypes
    );

    let assemblyFormat = "`<` struct(params) `>`";
}

#endif
