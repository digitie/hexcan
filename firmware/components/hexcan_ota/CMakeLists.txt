set(adapters "${CMAKE_CURRENT_LIST_DIR}/../../third_party/canview/firmware/platform/esp32s3")
idf_component_register(SRCS "service.c" "upload.c" "metadata.c" "${adapters}/ota_crypto.c" "${adapters}/ota_image.c"
    INCLUDE_DIRS "include" PRIV_INCLUDE_DIRS "." "${adapters}"
    PRIV_REQUIRES app_update bootloader_support esp_http_server esp_wifi esp_netif esp_event
                  esp_timer nvs_flash mbedtls canview_ota esp_app_format spi_flash efuse esp_hw_support)
idf_build_get_property(app_name PROJECT_NAME)
if(app_name STREQUAL "hexcan_tpms")
    set(board "ws-c6-tpms-viewer-v2")
elseif(app_name STREQUAL "hexcan_tpms_mock")
    set(board "ws-c6-tpms-mock-v2")
else()
    message(FATAL_ERROR "Undefined HexCAN OTA identity for ${app_name}")
endif()
target_compile_definitions(${COMPONENT_LIB} PRIVATE HEXCAN_BOARD="${board}")
target_link_libraries(${COMPONENT_LIB} INTERFACE "-u hexcan_ota_metadata")
