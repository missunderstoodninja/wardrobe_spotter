// SPDX-License-Identifier: Apache-2.0
#pragma once
#include <stddef.h>
#include <stdint.h>
#include "app_wardrobe.h"
#include "esp_err.h"

#define SCANNER_FRAME_BYTES (WARDROBE_PREVIEW_SIZE * WARDROBE_PREVIEW_SIZE * 2)
#define SCANNER_ALIGN 128

/* Camera task entry; argument is the UI handle. */
void scanner_camera_task(void *ui);
bool scanner_camera_failed(void);
/* Camera task: hands over one preview frame if a scan is waiting for it. */
void scanner_offer_frame(const void *rgb565);

/* Network task only. Sends one RGB565 picture and fills the result. */
void scanner_vision_request(const void *rgb565, wardrobe_scan_t *out);
