#pragma once

#include "funcyDialect.h"
#include <mlir/IR/BuiltinAttributes.h>

// Enum declarations must precede the attribute classes that wrap them.
#include <funcy/dialects/funcy/FuncyEnums.h.inc>

#define GET_ATTRDEF_CLASSES
#include <funcy/dialects/funcy/FuncyAttrs.h.inc>
