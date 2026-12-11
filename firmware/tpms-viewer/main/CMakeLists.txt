idf_component_register(
    SRCS "../app/viewer.c" "../bsp/display.c" "../platform/esp32c6/mock_input.c" "../module/tpms.c" "../ui/tpms_screen.c"
    INCLUDE_DIRS "../interface" "../module" "../ui"
    PRIV_REQUIRES hexcan_ota hexcan_watchdog log tpms_bench esp_timer canview_espnow canview_ota
)
