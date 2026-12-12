idf_component_register(SRCS "base.c" "can_console.c" "gateway_console.c" "../module/gateway_profile.c" "../module/donor_ingress.c" "stm_console.c" "../platform/esp32c6/slot_uart.c"
    "../../bsp/hexcan_base/slot_boot.c" "../platform/esp32c6/slot_board.c"
    "../../hexcan-base/platform/esp32c6/base_startup.c" "../../hexcan-base/platform/esp32c6/boot_i2c.c"
    "../platform/esp32c6/slot_update_spi.c" "../platform/esp32c6/slot_spi_bus.c" "../module/stm_rom.c" "../module/stm_program.c"
    "../platform/esp32c6/slot_recovery.c" "../platform/esp32c6/park_power.c" "../module/slot_guard.c" INCLUDE_DIRS "../interface"
    PRIV_INCLUDE_DIRS "../module" "../platform/esp32c6" "../../bsp/hexcan_base" "../../hexcan-base/platform/esp32c6" "../../hexcan-base/interface"
    PRIV_REQUIRES hexcan_watchdog hexcan_ota hexcan_pair tpms_bench hexcan_slot hexcan_gateway esp_driver_spi esp_driver_gpio log esp_hal_gpspi esp_rom
                  esp_hw_support esp_timer nvs_flash app_update mbedtls)
