idf_component_register(SRCS "tpms_bench.c" "tpms_fixture.c" "donor_sample.c"
    INCLUDE_DIRS "include"
    REQUIRES canview_espnow
    PRIV_REQUIRES hexcan_pair hexcan_watchdog esp_wifi esp_event esp_netif esp_timer nvs_flash mbedtls esp_hw_support esp_security freertos)
