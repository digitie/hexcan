idf_component_register(
    SRCS "../app/startup.c"
         "../platform/esp32c6/base_startup.c"
         "../platform/esp32c6/boot_i2c.c"
         "../../bsp/hexcan_base/slot_boot.c"
    INCLUDE_DIRS "../interface" "../../bsp/hexcan_base"
    PRIV_REQUIRES esp_driver_gpio esp_rom log
)
