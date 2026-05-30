# Provide a quant_sanitizers INTERFACE target controlled by QUANT_SANITIZER.

if(TARGET quant_sanitizers)
    return()
endif()

add_library(quant_sanitizers INTERFACE)
add_library(quant::sanitizers ALIAS quant_sanitizers)

if(NOT QUANT_SANITIZER)
    return()
endif()

set(_supported_sanitizers address thread undefined)
if(NOT QUANT_SANITIZER IN_LIST _supported_sanitizers)
    message(FATAL_ERROR
        "QUANT_SANITIZER='${QUANT_SANITIZER}' is not supported. "
        "Choose one of: ${_supported_sanitizers}.")
endif()

set(_san_flags
    -fsanitize=${QUANT_SANITIZER}
    -fno-omit-frame-pointer
    -fno-optimize-sibling-calls)

target_compile_options(quant_sanitizers INTERFACE ${_san_flags})
target_link_options   (quant_sanitizers INTERFACE ${_san_flags})

message(STATUS "Sanitizer enabled: ${QUANT_SANITIZER}")
