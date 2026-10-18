#pragma once

#include <llvm/ADT/StringMap.h>
#include <vector>

#include "funcy/hir/AST.h"

namespace funcy::hir {
struct Program {
  std::vector<FuncExpr> funcs;
  llvm::StringMap<const FuncExpr *> funcByName;
};
} // namespace funcy::hir