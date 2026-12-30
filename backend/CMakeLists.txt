cmake_minimum_required(VERSION 3.20)

# Point MLIR_DIR at <llvm-build>/lib/cmake/mlir when configuring.
find_package(MLIR REQUIRED CONFIG)
find_package(LLVM REQUIRED CONFIG)

message(STATUS "Using MLIR ${MLIR_PACKAGE_VERSION}")
message(STATUS "Using MLIRConfig.cmake from ${MLIR_DIR}")

list(APPEND CMAKE_MODULE_PATH "${MLIR_CMAKE_DIR}")
include(AddLLVM)
include(TableGen)        # tablegen(), add_public_tablegen_target()
include(AddMLIR)         # mlir_tablegen()
include(HandleLLVMOptions)

add_definitions(${LLVM_DEFINITIONS})

# All executables go to build/bin (lit finds them there).
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

# Set two include paths for TableGen files and normal headers
set(FUNCY_BACKEND_INCLUDE_DIR           "${CMAKE_CURRENT_SOURCE_DIR}/include")
set(FUNCY_BACKEND_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/include")

# In this function we provide given target with all required implementation
# and header files to work with funcy dialect (funcy implementation provides
# all the passes and op, type, attr)
function(funcy_target_defaults target)
  target_include_directories(${target}
    SYSTEM PUBLIC
      ${MLIR_INCLUDE_DIRS}
      ${LLVM_INCLUDE_DIRS}
      $<BUILD_INTERFACE:${FUNCY_BACKEND_GENERATED_INCLUDE_DIR}>
    PUBLIC
      $<BUILD_INTERFACE:${FUNCY_BACKEND_INCLUDE_DIR}>
      $<INSTALL_INTERFACE:include>
  )
  target_compile_features(${target} PUBLIC cxx_std_17)
  target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)

  if(NOT LLVM_ENABLE_RTTI)
    target_compile_options(${target} PUBLIC -fno-rtti)
  endif()
endfunction()

# Include cmake file with custom MLIR TableGen targets
# This isolates "implementation" of declarative dialect
# definitition to a single place.
add_subdirectory(include/funcy/dialects/funcy) # Only TableGen target

# Include cmake file with custom MLIR TableGen target for conversions.
add_subdirectory(include/funcy/conversions)

# Add backend compilation library. Contains HIR parser and
# non-MLIR helpers. Since we need HIR to funcy translation layer
# as a helper, this layer also needs headers of funcy dialect.
file(GLOB_RECURSE HIR_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/lib/hir/*.cpp")
add_library(funcy_backend ${HIR_SRCS})
# Provide backend target with TableGen dependent implementation (headers only)
funcy_target_defaults(funcy_backend)
target_link_libraries(funcy_backend PUBLIC LLVMSupport)

# Compilation of funcy dialect implementation.
add_subdirectory(lib/dialects/funcy) # Provides funcy_dialect library

# Conversions itself are on the non-MLIR and MLIR boundary therefore
# handled separatly as a library. Since use both backend and dialect
# we note dependency on both those targets.
add_library(funcy_conversions lib/conversions/hirToFuncy.cpp )
add_library(funcy::conversions ALIAS funcy_conversions)
funcy_target_defaults(funcy_conversions)
target_link_libraries(funcy_conversions PUBLIC funcy_backend funcy_dialect)

# Lowering may already need runtime ABI
add_subdirectory(runtime/)
# We need just funcyrt (only actual funcylang binaries may link agains funcytr-main)
add_library(funcy::runtime ALIAS funcyrt)

# We seperate the hir to mlir conversion library from lowering library
file(GLOB_RECURSE FUNCY_LOWER_SRCS
    "lib/conversions/*.cpp"
    "lib/conversions/runtime/*.cpp"
)

add_library(funcy_lowering 
  ${FUNCY_LOWER_SRCS}
  # IDK why this wasnt visible to cmake for some time...
  # Keep if fails during build again idk... 
  # "lib/conversions/funcyTensorAbi.cpp"
  "lib/conversions/funcyTensorAbiLower.cpp"
)
add_library(funcy::lowering ALIAS funcy_lowering)
add_dependencies(funcy_lowering FuncyConversionPassIncGen)
funcy_target_defaults(funcy_lowering)
target_link_libraries(funcy_lowering PUBLIC
  funcy_dialect
  funcyrt
  MLIRArithDialect
  MLIRControlFlowDialect
  MLIRFuncDialect
  MLIRFuncTransforms
  MLIRLLVMDialect
  MLIRLinalgDialect
  MLIRSCFDialect
  MLIRSCFTransforms
  MLIRTensorDialect
  MLIRUBDialect
  MLIRTransforms
  MLIRPass
  MLIRBufferizationDialect
  MLIRMemRefDialect
  MLIRLLVMCommonConversion
)

# Main HIR to MLIR ecosystem importer. Parse HIR and implement
# AST walk translating into funcy dialect. Artifacts from this
# layer are further processed and compiled into binary by funcy_opt.
add_executable(funcy-import tools/parse_hir.cpp)
funcy_target_defaults(funcy-import)
target_link_libraries(funcy-import PRIVATE funcy_conversions)

# Here core MLIR processing happens and actual code is compiled.
# Since command line tool may grow into more interactive tool kept
# as a additionally directory.
add_executable(funcy-opt tools/funcy-opt/funcy-opt.cpp)
funcy_target_defaults(funcy-opt)
target_link_libraries(funcy-opt PRIVATE
  funcy_dialect
  funcy_lowering
  MLIROptLib
  MLIRRegisterAllDialects
  MLIRRegisterAllExtensions
  MLIRRegisterAllPasses
)

# TESTs - run lit tests on TableGen
add_custom_target(check-funcy
  COMMAND ${LLVM_TOOLS_BINARY_DIR}/llvm-lit -sv ${CMAKE_CURRENT_SOURCE_DIR}/tests
          --param funcy_bin=${CMAKE_BINARY_DIR}/bin
          --param llvm_bin=${LLVM_TOOLS_BINARY_DIR}
  DEPENDS funcy-opt funcy-import
  USES_TERMINAL)

install(TARGETS funcy_backend funcy-import funcy-opt
  EXPORT funcy-backend-targets
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION bin)
install(DIRECTORY include/ DESTINATION include)