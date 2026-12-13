idf_component_register(SRCS "debug.c" "debug_web.c" "../bsp/xiao_radio.c" EMBED_TXTFILES "index.html" INCLUDE_DIRS "../bsp"
                       PRIV_REQUIRES hexcan_ota hexcan_pair hexcan_watchdog esp_driver_gpio esp_timer esp_http_server esp_wifi esp_netif esp_hw_support)
