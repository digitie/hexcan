idf_component_register(SRCS "base.c" "can_console.c" "gateway_console.c" "../module/gateway_profile.c" "stm_console.c" "../platform/esp32c6/slot_uart.c"
    "../platform/esp32c6/slot_update_uart.c" "../module/stm_rom.c" "../module/stm_program.c"
    "../platform/esp32c6/slot_recovery.c" "../module/slot_guard.c" INCLUDE_DIRS "../interface"
    PRIV_INCLUDE_DIRS "../module"
    PRIV_REQUIRES hexcan_watchdog hexcan_ota hexcan_pair tpms_bench hexcan_slot hexcan_gateway esp_driver_uart esp_driver_gpio
                  esp_hw_support esp_timer nvs_flash app_update mbedtls)
