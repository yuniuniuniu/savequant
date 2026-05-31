# Trade gateway plugins. Only add subdirectories that actually ship in
# this repository (the original list referenced REM/YD/OES which were
# never committed).
foreach(_gw Test CTP REM YD OES)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/${_gw}/CMakeLists.txt")
        add_subdirectory(${_gw})
    endif()
endforeach()
