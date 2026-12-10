idf_component_register(SRCS "base.c" "can_console.c" "../platform/esp32c6/slot_uart.c" INCLUDE_DIRS "../interface"
    PRIV_REQUIRES hexcan_ota hexcan_pair tpms_bench hexcan_slot esp_driver_uart esp_driver_gpio
                  esp_hw_support esp_timer)
