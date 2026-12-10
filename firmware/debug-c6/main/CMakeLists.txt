idf_component_register(SRCS "debug.c" "../bsp/xiao_radio.c" INCLUDE_DIRS "../bsp"
                       PRIV_REQUIRES hexcan_ota hexcan_pair hexcan_watchdog esp_driver_gpio)
