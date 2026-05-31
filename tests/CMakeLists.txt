# ============================================================================
# Unit tests for quant_core.
#
# Each component drops a *_test.cpp file here and registers itself via
# the quant_add_test() helper below.
# ============================================================================

include(GoogleTest)

function(quant_add_test target)
    add_executable(${target} ${ARGN})
    target_link_libraries(${target}
        PRIVATE
            quant::core
            quant::warnings
            quant::sanitizers
            GTest::gtest_main
            GTest::gmock)
    target_compile_features(${target} PRIVATE cxx_std_20)
    gtest_discover_tests(${target}
        DISCOVERY_TIMEOUT 30
        PROPERTIES        TIMEOUT 60)
endfunction()

quant_add_test(spsc_queue_test    spsc_queue_test.cpp)
quant_add_test(mpmc_queue_test    mpmc_queue_test.cpp)
quant_add_test(shm_region_test    shm_region_test.cpp)
quant_add_test(async_logger_test  async_logger_test.cpp)
quant_add_test(cpu_affinity_test  cpu_affinity_test.cpp)
quant_add_test(time_util_test     time_util_test.cpp)
quant_add_test(market_center_test market_center_test.cpp
                                  ${CMAKE_SOURCE_DIR}/marketcenter/market_center.cpp
                                  ${CMAKE_SOURCE_DIR}/marketcenter/mock_market_gateway.cpp)
target_include_directories(market_center_test PRIVATE ${CMAKE_SOURCE_DIR})
