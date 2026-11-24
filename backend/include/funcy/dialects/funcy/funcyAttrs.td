#ifndef FUNCY_ATTRS_TD
#define FUNCY_ATTRS_TD

include "funcyDialect.td"
include "mlir/IR/EnumAttr.td"

def funcyUsage : I32EnumAttr<
    "Usage",
    "Information on how often binding is used in given scope",
    [
        I32EnumAttrCase<"Unused", 0, "unused">,
        I32EnumAttrCase<"Maybe", 1, "maybe">,
        I32EnumAttrCase<"Once", 2, "once">,
        I32EnumAttrCase<"Strict", 3, "strict">,
        I32EnumAttrCase<"Lazy", 4, "lazy">,
    ]
>{
    let cppNamespace = "::funcy::funcyd";
    let genSpecializedAttr = 0;
}

def funcyUsageAttr : EnumAttr<funcyDialect, funcyUsage, "usage">{
    let assemblyFormat = "`<` $value `>`";
}

#endif
