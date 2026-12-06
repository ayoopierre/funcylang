#pragma once

#include <mlir/IR/PatternMatch.h>

namespace funcy {

void populateFuncyToStdPatterns(::mlir::RewritePatternSet &patterns);

}