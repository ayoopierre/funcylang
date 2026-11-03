#pragma once

#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>

#include "funcy/hir/Program.h"

namespace funcy::hir {

llvm::Expected<Program> parseProgram2(llvm::StringRef json,
                                      llvm::StringRef fileName);

} // namespace funcy::hir
