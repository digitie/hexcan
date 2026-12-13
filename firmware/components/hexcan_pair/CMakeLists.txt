idf_component_register(SRCS "pair_radio.c" "stream_wire.c" "can_stream.c" "binding.c" INCLUDE_DIRS "include" REQUIRES canview_espnow hexcan_gateway
    PRIV_REQUIRES hexcan_watchdog esp_wifi esp_event esp_netif esp_timer nvs_flash mbedtls esp_hw_support esp_security freertos)
