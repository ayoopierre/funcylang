#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/IR/Builders.h>
#include <mlir/IR/OpImplementation.h>

#define GET_OP_CLASSES
#include <funcy/dialects/funcy/FuncyOps.cpp.inc>

// TODO: definitions for the custom `builders` declared in funcyOps.td and
// funcyClosureCreateOp::verifySymbolUses go here.
