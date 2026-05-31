# ============================================================================
# marketcenter executable.
#
# Built unconditionally because the default mock gateway is portable.
# The real CTP gateway is gated behind QUANT_ENABLE_CTP and requires
# the vendor library shipped under api/CTP (Linux-only).
# ============================================================================

add_executable(marketcenter
    main.cpp
    market_center.cpp
    mock_market_gateway.cpp)

target_link_libraries(marketcenter
    PRIVATE
        quant::core
        quant::warnings
        quant::sanitizers)

target_include_directories(marketcenter PRIVATE ${CMAKE_SOURCE_DIR})

target_compile_features(marketcenter PRIVATE cxx_std_20)

if(QUANT_ENABLE_CTP)
    target_compile_definitions(marketcenter PRIVATE QUANT_ENABLE_CTP=1)
    target_include_directories(marketcenter PRIVATE
        ${CMAKE_SOURCE_DIR}/api/CTP/6.5.1/include)
    target_link_directories(marketcenter PRIVATE
        ${CMAKE_SOURCE_DIR}/api/CTP/6.5.1/lib)
    target_link_libraries(marketcenter PRIVATE thostmduserapi_se)
endif()
