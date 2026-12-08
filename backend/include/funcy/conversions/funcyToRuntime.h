#pragma once

#include <mlir/IR/PatternMatch.h>

namespace funcy {
    void populateFuncyToRuntimePatterns(::mlir::RewritePatternSet &patterns);
}