# Legacy XServer (message middleware). Built only with QUANT_BUILD_LEGACY.
# Business logic is unchanged from the baseline; this file was modernized
# to C++20 + target_* commands and corrected include paths (../Utils ->
# utils, ../XAPI -> api).

include(LegacyModule)

set(QUANT_LEGACY_API_VERSION "" )

add_executable(XServer
    main.cpp
    ServerEngine.cpp
    HPPackServer.cpp
    ${CMAKE_SOURCE_DIR}/utils/Logger.cpp)

quant_legacy_configure(XServer)

target_link_libraries(XServer PRIVATE
    spdlog pthread hpsocket4c yaml-cpp sqlite3)
