#include "funcy/backend/Runtime.h"

funcy::backend::DeviceInfo funcy::backend::chooseDevice(Target requested) {
  // GPU discovery belongs behind this API once CUDA/HIP/Vulkan is selected.
  if (requested == Target::GPU) return {Target::GPU, "GPU requested (runtime not linked yet)"};
  return {Target::CPU, "host CPU"};
}
