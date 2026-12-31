cmake_minimum_required(VERSION 3.28)

project(funcylang LANGUAGES C CXX)

option(FUNCY_BUILD_BACKEND "Build the MLIR backend" ON)

if(FUNCY_BUILD_BACKEND)
  add_subdirectory(backend)
endif()