#pragma once

#include <llvm/ADT/StringMap.h>
#include <vector>

#include "funcy/hir/AST.h"

namespace funcy::hir {
struct Program {
  std::vector<Ptr<FuncDefExpr>> funcs;
  llvm::StringMap<const FuncDefExpr *> funcByName;

  std::vector<Ptr<CafDefExpr>> cafs;
  llvm::StringMap<const CafDefExpr *> cafByName;
};
} // namespace funcy::hir