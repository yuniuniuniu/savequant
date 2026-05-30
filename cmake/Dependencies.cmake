# Resolve external dependencies. Each block first attempts find_package and
# falls back to FetchContent when QUANT_FETCH_DEPS is ON. This keeps offline
# Linux builds (using the vendored api/ libs) cheap, while letting CI and
# new contributors get the libs straight from upstream.

include(FetchContent)
set(FETCHCONTENT_QUIET FALSE)

# ----------------------------------------------------------------------------
# spdlog - structured logging used by legacy modules and a baseline target
# in our async logger benchmarks.
# ----------------------------------------------------------------------------
find_package(spdlog QUIET CONFIG)
if(NOT spdlog_FOUND AND QUANT_FETCH_DEPS)
    message(STATUS "spdlog not found locally - fetching upstream")
    set(SPDLOG_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(SPDLOG_INSTALL      OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(spdlog
        GIT_REPOSITORY https://github.com/gabime/spdlog.git
        GIT_TAG        v1.13.0
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(spdlog)
endif()

# ----------------------------------------------------------------------------
# yaml-cpp - configuration parsing
# ----------------------------------------------------------------------------
find_package(yaml-cpp QUIET CONFIG)
if(NOT yaml-cpp_FOUND AND QUANT_FETCH_DEPS)
    message(STATUS "yaml-cpp not found locally - fetching upstream")
    set(YAML_CPP_BUILD_TESTS    OFF CACHE BOOL "" FORCE)
    set(YAML_CPP_BUILD_TOOLS    OFF CACHE BOOL "" FORCE)
    set(YAML_CPP_INSTALL        OFF CACHE BOOL "" FORCE)
    set(YAML_BUILD_SHARED_LIBS  OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(yaml-cpp
        GIT_REPOSITORY https://github.com/jbeder/yaml-cpp.git
        GIT_TAG        0.8.0
        GIT_SHALLOW    TRUE)
    FetchContent_MakeAvailable(yaml-cpp)
endif()

# ----------------------------------------------------------------------------
# GoogleTest (only when tests are on)
# ----------------------------------------------------------------------------
if(QUANT_BUILD_TESTS)
    find_package(GTest QUIET CONFIG)
    if(NOT GTest_FOUND AND QUANT_FETCH_DEPS)
        message(STATUS "GoogleTest not found locally - fetching upstream")
        set(BUILD_GMOCK   ON  CACHE BOOL "" FORCE)
        set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(googletest
            GIT_REPOSITORY https://github.com/google/googletest.git
            GIT_TAG        v1.14.0
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(googletest)
    endif()
endif()

# ----------------------------------------------------------------------------
# Google Benchmark (only when bench is on)
# ----------------------------------------------------------------------------
if(QUANT_BUILD_BENCH)
    find_package(benchmark QUIET CONFIG)
    if(NOT benchmark_FOUND AND QUANT_FETCH_DEPS)
        message(STATUS "Google Benchmark not found locally - fetching upstream")
        set(BENCHMARK_ENABLE_TESTING       OFF CACHE BOOL "" FORCE)
        set(BENCHMARK_ENABLE_GTEST_TESTS   OFF CACHE BOOL "" FORCE)
        set(BENCHMARK_ENABLE_INSTALL       OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(benchmark
            GIT_REPOSITORY https://github.com/google/benchmark.git
            GIT_TAG        v1.8.3
            GIT_SHALLOW    TRUE)
        FetchContent_MakeAvailable(benchmark)
    endif()
endif()
