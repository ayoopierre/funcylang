#pragma once

#include <llvm/ADT/StringMap.h>
#include <vector>

#include "funcy/hir/AST.h"

namespace funcy::hir {
struct Program {
  std::vector<Ptr<FuncDef>> funcs;
  llvm::StringMap<const FuncDef *> funcByName;

  std::vector<Ptr<CafDef>> cafs;
  llvm::StringMap<const CafDef *> cafByName;
};
} // namespace funcy::hir