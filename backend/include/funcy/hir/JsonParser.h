#pragma once

#include <llvm/ADT/StringRef.h>
#include <llvm/Support/Error.h>
#include <llvm/Support/JSON.h>

#include "funcy/hir/Program.h"
#include "funcy/hir/AST.h"

namespace funcy::hir {

llvm::Expected<Program> parseProgram(llvm::StringRef json,
                                     llvm::StringRef fileName);

bool fromJSON(const llvm::json::Value &v, Usage &u, llvm::json::Path p);
bool fromJSON(const llvm::json::Value &v, Binding &u, llvm::json::Path p);
}