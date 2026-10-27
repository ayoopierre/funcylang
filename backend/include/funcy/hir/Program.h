#pragma once

#include <llvm/ADT/StringMap.h>
#include <vector>

#include "funcy/hir/AST.h"

namespace funcy::hir {
struct Program {
  std::vector<FuncDefExpr> funcs;
  llvm::StringMap<const FuncDefExpr *> funcByName;
};
} // namespace funcy::hir