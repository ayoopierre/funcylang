cmake_minimum_required(VERSION 3.20)

# LLVM's HandleLLVMOptions module probes both C and C++ compiler flags.
# Enable C even though funcylang's own backend sources are C++.
project(funcylang LANGUAGES C CXX)

option(FUNCY_BUILD_BACKEND "Build the MLIR backend" ON)

if(FUNCY_BUILD_BACKEND)
  add_subdirectory(backend)
endif()
