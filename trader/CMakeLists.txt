# Legacy XTrader (order execution engine + trade gateway plugins). Built
# only with QUANT_BUILD_LEGACY. Business logic unchanged from baseline;
# modernized to C++20 + target_* commands, corrected include paths, and
# made the GitVersion.h generation use the shared helper.

include(LegacyModule)

set(QUANT_LEGACY_API_VERSION "CTP 6.5.1")

add_executable(XTrader
    main.cpp
    HPPackClient.cpp
    HPPackRiskClient.cpp
    TraderEngine.cpp
    ${CMAKE_SOURCE_DIR}/utils/Logger.cpp)

quant_legacy_configure(XTrader)

# The trader additionally embeds a generated GitVersion.h header.
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/GitVersion.h
    "#define APP_COMMITID \"${APP_COMMITID}\"\n"
    "#define UTILS_COMMITID \"${UTILS_COMMITID}\"\n"
    "#define GIT_VERSION \"${GIT_VERSION}\"\n"
    "#define GIT_COMMITED_DATE \"${GIT_COMMITED_DATE}\"\n")
target_include_directories(XTrader PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

target_link_libraries(XTrader PRIVATE
    spdlog pthread hpsocket4c yaml-cpp dl)

# Trade gateway plugin libraries (CTP, etc.).
add_subdirectory(TraderAPI)
