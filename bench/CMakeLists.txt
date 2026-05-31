# ============================================================================
# Microbenchmarks for the low-latency primitives in quant_core.
#
# Each benchmark is a standalone executable so different runs can be
# compared independently with `benchmark_compare.py`.
# ============================================================================

function(quant_add_bench target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target}
        PRIVATE
            quant::core
            quant::warnings
            benchmark::benchmark
            benchmark::benchmark_main)
    target_compile_features(${target} PRIVATE cxx_std_20)
    set_target_properties(${target} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bench")
endfunction()

quant_add_bench(spsc_queue_bench   spsc_queue_bench.cpp)
quant_add_bench(mpmc_queue_bench   mpmc_queue_bench.cpp)
quant_add_bench(async_logger_bench async_logger_bench.cpp)
quant_add_bench(false_sharing_bench false_sharing_bench.cpp)

add_custom_target(quant_run_benches
    COMMAND $<TARGET_FILE:spsc_queue_bench>    --benchmark_out_format=console
    COMMAND $<TARGET_FILE:mpmc_queue_bench>    --benchmark_out_format=console
    COMMAND $<TARGET_FILE:async_logger_bench>  --benchmark_out_format=console
    COMMAND $<TARGET_FILE:false_sharing_bench> --benchmark_out_format=console
    COMMENT "Running all quant microbenchmarks")
