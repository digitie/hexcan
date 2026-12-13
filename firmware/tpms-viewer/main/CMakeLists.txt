idf_component_register(
    SRCS "../app/viewer.c" "../bsp/display.c" "../platform/esp32c6/mock_input.c" "../module/tpms.c" "../ui/tpms_screen.c"
    INCLUDE_DIRS "../interface" "../module" "../ui"
    PRIV_REQUIRES hexcan_pair hexcan_signals hexcan_ota hexcan_watchdog log tpms_bench esp_timer canview_espnow canview_ota
)

if(HEXCAN_SIGNAL_VIEWER)
    set(profile_dir "${CMAKE_CURRENT_SOURCE_DIR}/../profile")
    set(generator "${CMAKE_CURRENT_SOURCE_DIR}/../../tools/dbc_profile.py")
    set(HEXCAN_PROFILE "${profile_dir}/bench" CACHE FILEPATH "Absolute DBC and JSON path without extension")
    add_custom_command(OUTPUT signal_profile.h
        COMMAND "${PYTHON}" "${generator}" "${HEXCAN_PROFILE}.dbc" "${HEXCAN_PROFILE}.json" signal_profile.h
        DEPENDS "${generator}" "${HEXCAN_PROFILE}.dbc" "${HEXCAN_PROFILE}.json" VERBATIM)
    target_sources(${COMPONENT_LIB} PRIVATE signal_profile.h ../app/signal_view.c ../ui/signal_screen.c)
    target_include_directories(${COMPONENT_LIB} PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
    target_compile_definitions(${COMPONENT_LIB} PRIVATE HEXCAN_SIGNAL_VIEWER=1)
endif()
