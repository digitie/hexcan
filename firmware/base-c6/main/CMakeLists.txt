idf_component_register(SRCS "base.c" "can_console.c" "../platform/esp32c6/slot_uart.c"
    "../platform/esp32c6/slot_recovery.c" "../module/slot_guard.c" INCLUDE_DIRS "../interface"
    PRIV_INCLUDE_DIRS "../module"
    PRIV_REQUIRES hexcan_watchdog hexcan_ota hexcan_pair tpms_bench hexcan_slot esp_driver_uart esp_driver_gpio
                  esp_hw_support esp_timer nvs_flash app_update)
