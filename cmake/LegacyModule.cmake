# Shared helpers for the legacy trading modules (trader/server/watcher/
# riskjudge). These modules predate the renovation; they depend on the
# vendored libraries under api/ and on Linux-only SDKs (CTP/REM/XTP), so
# they are only built when QUANT_BUILD_LEGACY=ON (forced OFF on macOS).
#
# This file centralizes:
#   * the git version-stamp definitions every module embedded by hand,
#   * the include/link wiring for the vendored api/ libraries.

include_guard(GLOBAL)

# Populate APP_COMMITID / UTILS_COMMITID / GIT_VERSION / GIT_COMMITED_DATE
# in the parent scope. Safe to call when git is missing (values stay "").
function(quant_legacy_git_stamp)
    set(_app "")
    set(_utils "")
    set(_ver "")
    set(_date "")
    find_package(Git QUIET)
    if(GIT_FOUND)
        execute_process(COMMAND ${GIT_EXECUTABLE} rev-parse --short HEAD
            OUTPUT_VARIABLE _app OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        set(_utils "${_app}")
        execute_process(COMMAND ${GIT_EXECUTABLE} log -1 --format=%cd --date=short
            OUTPUT_VARIABLE _date OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
        execute_process(COMMAND ${GIT_EXECUTABLE} describe --abbrev=0
            OUTPUT_VARIABLE _ver OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET
            WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endif()
    set(APP_COMMITID      "${_app}"   PARENT_SCOPE)
    set(UTILS_COMMITID    "${_utils}" PARENT_SCOPE)
    set(GIT_VERSION       "${_ver}"   PARENT_SCOPE)
    set(GIT_COMMITED_DATE "${_date}"  PARENT_SCOPE)
endfunction()

# Apply the common include dirs, link dirs, version definitions and C++20
# settings to a legacy executable target.
function(quant_legacy_configure target)
    quant_legacy_git_stamp()

    target_compile_features(${target} PRIVATE cxx_std_20)
    set_target_properties(${target} PROPERTIES POSITION_INDEPENDENT_CODE ON)

    target_compile_definitions(${target} PRIVATE
        APP_COMMITID="${APP_COMMITID}"
        UTILS_COMMITID="${UTILS_COMMITID}"
        GIT_VERSION="${GIT_VERSION}"
        GIT_COMMITED_DATE="${GIT_COMMITED_DATE}"
        API_VERSION="${QUANT_LEGACY_API_VERSION}")

    set(_api "${CMAKE_SOURCE_DIR}/api")
    target_include_directories(${target} PRIVATE
        ${CMAKE_SOURCE_DIR}/utils
        ${_api}/HP-Socket/5.8.2/include
        ${_api}/SPDLog/1.8.5/include
        ${_api}/YAML-CPP/0.6.3/include)
    target_link_directories(${target} PRIVATE
        ${_api}/HP-Socket/5.8.2/lib
        ${_api}/SPDLog/1.8.5/lib
        ${_api}/YAML-CPP/0.6.3/lib)
endfunction()
