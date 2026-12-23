// SPDX-License-Identifier: Apache-2.0
#include "app_display.h"
#include "app_scanner.h"
#include "app_wardrobe.h"
#include "bsp/esp_mosaico.h"
#include "esp_iris.h"
#include "esp_log.h"
#include "iris_ota_support.h"
#include "iris_screen_mirror.h"
#include "nvs_flash.h"
#include "ui_bundle.h"

static const char *TAG = "wardrobe_spotter";

/* The composition root retains owned handles, never controller internals. */
static struct {
    esp_gsp_handle_t ui;
    app_wardrobe_handle_t controller;
} application;

void app_main(void)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_iris_boot_probe());
    ESP_ERROR_CHECK(nvs_flash_init());
    /* Recovery must remain reachable even when the UI bundle cannot be loaded. */
    iris_ota_support_start();

    bsp_board_variant_t variant;
    if (bsp_board_variant_get(&variant) == ESP_OK) {
        ESP_LOGI(TAG, "Board revision: %s", variant == BSP_BOARD_VARIANT_V1_0 ? "v1.0" : "v1.1/v1.2");
    }

    esp_gsp_config_t config;
    const esp_err_t err = ui_bundle_open(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "GSP UI unavailable (0x%x); Recovery RPC remains active", err);
        return;
    }
    esp_gsp_esp_lcd_config_t display;
    const esp_err_t display_err = app_display_init(&display);
    if (display_err != ESP_OK) {
        ESP_LOGE(TAG, "Display unavailable (0x%x); Recovery RPC remains active", display_err);
        return;
    }
    ESP_ERROR_CHECK(iris_screen_mirror_init());
    ESP_ERROR_CHECK(esp_gsp_esp_lcd_start(&config, &display, &application.ui));
    ESP_ERROR_CHECK(iris_screen_mirror_attach(application.ui));
    wardrobe_platform_t platform;
    ESP_ERROR_CHECK(app_scanner_init(&platform));
    ESP_ERROR_CHECK(app_wardrobe_create(application.ui, &platform, &application.controller));
    ESP_ERROR_CHECK(app_scanner_start(application.ui));
    /* The UI, controller and scanner tasks live until reboot. */
    ESP_LOGI(TAG, "Wardrobe Spotter ready");
}
