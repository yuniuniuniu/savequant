cmake_minimum_required(VERSION 3.20)

# ============================================================================
# Project metadata
# ============================================================================
project(quant
    VERSION     0.2.0
    DESCRIPTION "A modern C++20 quant trading system focused on low-latency"
    LANGUAGES   CXX)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")

# ============================================================================
# Build options
# ============================================================================
option(QUANT_BUILD_TESTS    "Build unit tests"                ON)
option(QUANT_BUILD_BENCH    "Build microbenchmarks"           ON)
option(QUANT_BUILD_LEGACY   "Build legacy trading modules"    OFF)
option(QUANT_ENABLE_CTP     "Build the real CTP gateway"      OFF)
option(QUANT_ENABLE_HUGEPAGE "Use MAP_HUGETLB for shm queues"  OFF)
option(QUANT_FETCH_DEPS     "Use FetchContent for missing deps" ON)
option(QUANT_WERROR         "Treat warnings as errors"        OFF)

# Sanitizer flags must be set before compiler/linker target setup.
set(QUANT_SANITIZER "" CACHE STRING "Sanitizer to enable: '', 'address', 'thread', 'undefined'")

# ============================================================================
# Compiler / language defaults
# ============================================================================
set(CMAKE_CXX_STANDARD          20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS        OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS   ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING
        "Build type (Debug Release RelWithDebInfo MinSizeRel)" FORCE)
endif()

include(CompilerWarnings)
include(Sanitizers)

# ============================================================================
# Platform detection
# ============================================================================
if(NOT UNIX)
    message(FATAL_ERROR
        "quant currently targets Linux/macOS only (uses POSIX shm/mmap).")
endif()

if(APPLE AND NOT QUANT_FORCE_LEGACY_PARSE)
    message(STATUS "Building on macOS - legacy CTP modules will be skipped.")
    set(QUANT_BUILD_LEGACY OFF CACHE BOOL "" FORCE)
    set(QUANT_ENABLE_CTP   OFF CACHE BOOL "" FORCE)
endif()

# ============================================================================
# Dependencies
# ============================================================================
include(Dependencies)

# ============================================================================
# Sub-projects
# ============================================================================
add_subdirectory(utils)

if(QUANT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(QUANT_BUILD_BENCH)
    add_subdirectory(bench)
endif()

# Marketcenter is the renovated showcase target. Built unconditionally
# because its default MockMarketGateway has no Linux-only dependencies.
if(EXISTS "${CMAKE_SOURCE_DIR}/marketcenter/CMakeLists.txt")
    add_subdirectory(marketcenter)
endif()

if(QUANT_BUILD_LEGACY)
    foreach(module trader server watcher riskjudge)
        if(EXISTS "${CMAKE_SOURCE_DIR}/${module}/CMakeLists.txt")
            add_subdirectory(${module})
        endif()
    endforeach()
endif()

# ============================================================================
# Summary
# ============================================================================
message(STATUS "")
message(STATUS "===== quant build configuration =====")
message(STATUS "  CMAKE_BUILD_TYPE      = ${CMAKE_BUILD_TYPE}")
message(STATUS "  CXX standard          = ${CMAKE_CXX_STANDARD}")
message(STATUS "  Compiler              = ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "  QUANT_BUILD_TESTS     = ${QUANT_BUILD_TESTS}")
message(STATUS "  QUANT_BUILD_BENCH     = ${QUANT_BUILD_BENCH}")
message(STATUS "  QUANT_BUILD_LEGACY    = ${QUANT_BUILD_LEGACY}")
message(STATUS "  QUANT_ENABLE_CTP      = ${QUANT_ENABLE_CTP}")
message(STATUS "  QUANT_SANITIZER       = ${QUANT_SANITIZER}")
message(STATUS "  QUANT_WERROR          = ${QUANT_WERROR}")
message(STATUS "=====================================")
message(STATUS "")
