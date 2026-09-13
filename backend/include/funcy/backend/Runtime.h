#pragma once

#include "funcy/backend/Compiler.h"

#include <string>

namespace funcy::backend {

struct DeviceInfo {
  Target kind = Target::CPU;
  std::string name;
};

// The initial runtime policy is deliberately conservative. A future runtime
// can replace this with CUDA/HIP/Vulkan probing without changing Tree IR.
DeviceInfo chooseDevice(Target requested);

} // namespace funcy::backend
