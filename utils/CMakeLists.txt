# ============================================================================
# quant_core - the modern foundation library.
#
# Header-only INTERFACE target exposing utility primitives (queues, ring
# buffers, shm helpers, async logger, cpu/time utils). Source-bearing
# components add their .cpp files via target_sources below.
# ============================================================================

add_library(quant_core)
add_library(quant::core ALIAS quant_core)

target_include_directories(quant_core
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>)

target_compile_features(quant_core PUBLIC cxx_std_20)

target_link_libraries(quant_core
    PUBLIC
        quant::warnings
        quant::sanitizers
    PRIVATE
        Threads::Threads)

# Threads is required everywhere for std::thread / std::jthread.
find_package(Threads REQUIRED)

# AsyncLogger writes to disk; on Linux we may want to link rt for
# clock_gettime on very old toolchains. On modern glibc/libc++ this is a
# no-op (function is in libc) but we keep it for portability.
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(quant_core PRIVATE rt)
endif()

# Sources are appended by individual feature commits via target_sources().
# A placeholder TU avoids "no source files" errors when no .cpp has been
# added yet.
target_sources(quant_core PRIVATE
    Stub.cpp
    async_logger.cpp
    cpu_affinity.cpp
    time_util.cpp)

if(QUANT_ENABLE_HUGEPAGE)
    target_compile_definitions(quant_core PUBLIC QUANT_ENABLE_HUGEPAGE=1)
endif()
