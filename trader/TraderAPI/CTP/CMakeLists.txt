# CTP trade gateway plugin (shared library). Legacy module; requires the
# vendored CTP SDK under api/CTP and only builds on Linux.

set(_api "${CMAKE_SOURCE_DIR}/api")

add_library(CTPTrader SHARED
    CTPTradeGateWay.cpp
    ${CMAKE_SOURCE_DIR}/utils/Logger.cpp)

target_compile_features(CTPTrader PRIVATE cxx_std_20)
set_target_properties(CTPTrader PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_compile_definitions(CTPTrader PRIVATE API_VERSION="CTP 6.5.1")

target_include_directories(CTPTrader PRIVATE
    ${CMAKE_SOURCE_DIR}/utils
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/..
    ${_api}/ConcurrentQueue/1.0.3
    ${_api}/SPDLog/1.8.5/include
    ${_api}/YAML-CPP/0.6.3/include
    ${_api}/CTP/6.5.1/include)

target_link_directories(CTPTrader PRIVATE
    ${_api}/SPDLog/1.8.5/lib
    ${_api}/YAML-CPP/0.6.3/lib
    ${_api}/CTP/6.5.1/lib)

target_link_libraries(CTPTrader PRIVATE spdlog yaml-cpp thosttraderapi_se)
