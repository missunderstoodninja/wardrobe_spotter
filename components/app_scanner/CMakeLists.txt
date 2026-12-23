idf_component_register(SRCS "scanner.c" "scanner_camera.c" "scanner_vision.c"
    INCLUDE_DIRS "include"
    PRIV_INCLUDE_DIRS "." "${PROJECT_DIR}"
    REQUIRES app_wardrobe
    PRIV_REQUIRES app_config mosaico_module_camera esp_driver_ppa esp_mm esp_new_jpeg
        esp_wifi esp_netif esp_event esp_http_client mbedtls esp-tls log)
