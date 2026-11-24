#include <funcy/dialects/funcy/funcyDialect.h>
#include <funcy/dialects/funcy/funcyTypes.h>
#include <funcy/dialects/funcy/funcyAttrs.h>
#include <funcy/dialects/funcy/funcyOps.h>

#include <mlir/IR/Builders.h>
#include <mlir/IR/DialectImplementation.h> // default type/attr printer & parser
#include <llvm/ADT/TypeSwitch.h>           // used by generated printers

// Required by `dependentDialects` in funcyDialect.td.
#include <mlir/Dialect/Func/IR/FuncOps.h>
#include <mlir/Dialect/SCF/IR/SCF.h>
#include <mlir/Dialect/Arith/IR/Arith.h>
#include <mlir/Dialect/Linalg/IR/Linalg.h>

#include <funcy/dialects/funcy/FuncyDialect.cpp.inc>
#include <funcy/dialects/funcy/FuncyEnums.cpp.inc>

#define GET_TYPEDEF_CLASSES
#include <funcy/dialects/funcy/FuncyTypes.cpp.inc>

#define GET_ATTRDEF_CLASSES
#include <funcy/dialects/funcy/FuncyAttrs.cpp.inc>

void ::funcy::funcyd::funcyDialect::initialize() {
  addTypes<
#define GET_TYPEDEF_LIST
#include <funcy/dialects/funcy/FuncyTypes.cpp.inc>
      >();

  addAttributes<
#define GET_ATTRDEF_LIST
#include <funcy/dialects/funcy/FuncyAttrs.cpp.inc>
      >();

  addOperations<
#define GET_OP_LIST
#include <funcy/dialects/funcy/FuncyOps.cpp.inc>
      >();
}
