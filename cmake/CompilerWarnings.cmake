# Define a quant_warnings INTERFACE library so every target can link to it
# and pick up consistent compile flags.

if(TARGET quant_warnings)
    return()
endif()

add_library(quant_warnings INTERFACE)
add_library(quant::warnings ALIAS quant_warnings)

set(_quant_clang_gcc_warnings
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wnon-virtual-dtor
    -Wold-style-cast
    -Wcast-align
    -Wunused
    -Woverloaded-virtual
    -Wnull-dereference
    -Wdouble-promotion
    -Wformat=2
    -Wimplicit-fallthrough
)

set(_quant_gcc_only_warnings
    -Wmisleading-indentation
    -Wduplicated-cond
    -Wduplicated-branches
    -Wlogical-op
    -Wuseless-cast
)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(quant_warnings INTERFACE ${_quant_clang_gcc_warnings})
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(quant_warnings INTERFACE
        ${_quant_clang_gcc_warnings}
        ${_quant_gcc_only_warnings})
endif()

if(QUANT_WERROR)
    target_compile_options(quant_warnings INTERFACE -Werror)
endif()
