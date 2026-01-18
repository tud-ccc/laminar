################################################################################
# lf-mlir
#
# MLIR dialect implementing Lingua Franca concepts.
################################################################################

cmake_minimum_required(VERSION 3.22)

project(lf-mlir
    VERSION     0.1.0
    LANGUAGES   C CXX
)

# Add custom modules to the search path.
list(PREPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/cmake)

# Global language standard
set(CMAKE_CXX_STANDARD 17 CACHE STRING "C++ standard to conform to")

# Detect if this is a stand-alone build.
if (${CMAKE_SOURCE_DIR} STREQUAL ${CMAKE_CURRENT_SOURCE_DIR})
    # Shared output directories.
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
    set(LLVM_LIBRARY_OUTPUT_INTDIR ${CMAKE_BINARY_DIR}/lib)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(LLVM_RUNTIME_OUTPUT_INTDIR ${CMAKE_BINARY_DIR}/bin)

    # Documentation output root (used by add_mlir_doc).
    set(MLIR_BINARY_DIR ${CMAKE_BINARY_DIR})
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Fix for MLIR: CMP0116 (depfile path handling)
if(POLICY CMP0116)
    cmake_policy(SET CMP0116 OLD)
endif()

# ---- Find LLVM/MLIR ----
find_package(MLIR REQUIRED CONFIG)
message(STATUS "Using MLIRConfig.cmake in: ${MLIR_DIR}")
message(STATUS "Using LLVMConfig.cmake in: ${LLVM_DIR}")

# Load LLVM and MLIR CMake modules.
list(APPEND CMAKE_MODULE_PATH "${MLIR_CMAKE_DIR}")
list(APPEND CMAKE_MODULE_PATH "${LLVM_CMAKE_DIR}")
include(TableGen)
include(AddLLVM)
include(AddMLIR)
include(HandleLLVMOptions)

# ---- Global include/link options ----
include_directories(SYSTEM ${LLVM_INCLUDE_DIRS})
include_directories(SYSTEM ${MLIR_INCLUDE_DIRS})
link_directories(${LLVM_BUILD_LIBRARY_DIR})
add_definitions(${LLVM_DEFINITIONS})

# Project headers (generated/inc and public)
include_directories(${PROJECT_BINARY_DIR}/include)
include_directories(${PROJECT_SOURCE_DIR}/include)

add_compile_options(
    -Wall
    -Wextra
    -Wno-ambiguous-reversed-operator
    $<$<CXX_COMPILER_ID:Clang>:-fdebug-default-version=4>
)

# ---- Subdirectories ----
# TableGen generation
add_subdirectory(include/Dialect/lf/IR)
add_subdirectory(include/Dialect/lf/Transforms)
add_subdirectory(lib/Dialect/lf/IR)
add_subdirectory(lib/Dialect/lf/Transforms)
add_subdirectory(tools)