// SPDX-License-Identifier: Apache-2.0
/* Device implementation of the wardrobe platform. See README.md. */
#pragma once
#include "app_wardrobe.h"
#include "esp_err.h"

/* Call once. Fills the callbacks to hand to app_wardrobe_create(). */
esp_err_t app_scanner_init(wardrobe_platform_t *out_platform);
/* Starts the camera and network tasks; they live until reboot. */
esp_err_t app_scanner_start(esp_gsp_handle_t ui);
