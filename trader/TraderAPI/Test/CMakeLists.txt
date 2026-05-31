# Test trade gateway plugin (shared library). Pure-software gateway with
# no external SDK; useful for exercising the trader without a broker.

set(_api "${CMAKE_SOURCE_DIR}/api")

add_library(TestTrader SHARED
    TestTradeGateWay.cpp
    ${CMAKE_SOURCE_DIR}/utils/Logger.cpp)

target_compile_features(TestTrader PRIVATE cxx_std_20)
set_target_properties(TestTrader PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(TestTrader PRIVATE API_VERSION="Test 1.0.0")

target_include_directories(TestTrader PRIVATE
    ${CMAKE_SOURCE_DIR}/utils
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${_api}/SPDLog/1.8.5/include)

target_link_directories(TestTrader PRIVATE
    ${_api}/SPDLog/1.8.5/lib)

target_link_libraries(TestTrader PRIVATE spdlog)
