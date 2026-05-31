# Legacy XRiskJudge (risk control engine). Built only with
# QUANT_BUILD_LEGACY. Business logic unchanged from the baseline.

include(LegacyModule)

set(QUANT_LEGACY_API_VERSION "")

add_executable(XRiskJudge
    main.cpp
    RiskEngine.cpp
    HPPackServer.cpp
    HPPackClient.cpp
    ${CMAKE_SOURCE_DIR}/utils/Logger.cpp)

quant_legacy_configure(XRiskJudge)

target_link_libraries(XRiskJudge PRIVATE
    spdlog pthread hpsocket4c yaml-cpp sqlite3)
