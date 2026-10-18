cmake_minimum_required(VERSION 3.20)

# Point MLIR_DIR at <llvm-build>/lib/cmake/mlir when configuring.  LLVM_DIR is
# normally inferred from it, but can also be set explicitly for unusual builds.
find_package(MLIR REQUIRED CONFIG)
find_package(LLVM REQUIRED CONFIG)

message(STATUS "Using MLIR ${MLIR_PACKAGE_VERSION}")
message(STATUS "Using MLIRConfig.cmake from ${MLIR_DIR}")

list(APPEND CMAKE_MODULE_PATH "${MLIR_CMAKE_DIR}")
include(AddLLVM)
include(TableGen)
include(AddMLIR)
include(HandleLLVMOptions)

set(FUNCY_BACKEND_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/include")

# Add sources of the funcylang backend library
file(GLOB_RECURSE HIR_SRCS
    CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/lib/hir/*.cpp"
)

add_library(funcy_backend
  ${HIR_SRCS}
)
add_library(funcy::backend ALIAS funcy_backend)

target_include_directories(funcy_backend
  SYSTEM PUBLIC
    # MLIR_INCLUDE_DIRS includes both the MLIR source headers and generated
    # headers from the LLVM build directory (for example, dialect .inc files).
    ${MLIR_INCLUDE_DIRS}
    ${LLVM_INCLUDE_DIRS}
  PUBLIC
    $<BUILD_INTERFACE:${FUNCY_BACKEND_INCLUDE_DIR}>
    $<INSTALL_INTERFACE:include>
)
target_compile_definitions(funcy_backend PRIVATE ${LLVM_DEFINITIONS})
target_compile_features(funcy_backend PUBLIC cxx_std_17)
target_compile_options(funcy_backend PRIVATE -Wall -Wextra -Wpedantic)
# LLVM's public C++ headers must be compiled with the same RTTI mode as LLVM.
# Most distribution and source LLVM builds disable RTTI by default.
if(NOT LLVM_ENABLE_RTTI)
  target_compile_options(funcy_backend PUBLIC -fno-rtti)
endif()
target_link_libraries(funcy_backend
  PUBLIC
    MLIRIR
    MLIRFuncDialect
    MLIRArithDialect
    MLIRPass
    MLIRSupport
    LLVMSupport
)


# Example binary
add_executable(simple_test tools/parse_hir.cpp)
target_link_libraries(simple_test PRIVATE funcy_backend LLVMOption)

install(TARGETS funcy_backend simple_test
  EXPORT funcy-backend-targets
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin
)
install(DIRECTORY include/ DESTINATION include)