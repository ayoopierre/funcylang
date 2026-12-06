#pragma once

#include <mlir/Pass/Pass.h>

namespace funcy {

#define GEN_PASS_DECL
#include <funcy/conversions/Passes.h.inc>

#define GEN_PASS_REGISTRATION
#include <funcy/conversions/Passes.h.inc>
} // namespace funcy