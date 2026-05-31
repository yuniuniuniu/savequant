# Legacy XWatcher (colo monitor / message forwarder). Built only with
# QUANT_BUILD_LEGACY. Business logic unchanged from the baseline.

include(LegacyModule)

set(QUANT_LEGACY_API_VERSION "")

add_executable(XWatcher
    main.cpp
    HPPackServer.cpp
    HPPackClient.cpp
    WatcherEngine.cpp
    ${CMAKE_SOURCE_DIR}/utils/Logger.cpp)

quant_legacy_configure(XWatcher)

target_link_libraries(XWatcher PRIVATE
    spdlog pthread hpsocket4c yaml-cpp)
