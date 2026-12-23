// SPDX-License-Identifier: Apache-2.0
/* UI controller. See README.md for ownership and threading. */
#pragma once
#include "esp_gsp.h"
#include "wardrobe_model.h"

#define WARDROBE_PREVIEW_SIZE 480

typedef struct {
    void *ctx;
    /* All three run on the UI thread and must not block. */
    bool (*start_scan)(void *ctx);
    bool (*poll_scan)(void *ctx, wardrobe_scan_t *out); /* true once per scan */
    wardrobe_error_t (*camera_state)(void *ctx);        /* OK or ERR_CAMERA */
} wardrobe_platform_t;

typedef struct app_wardrobe *app_wardrobe_handle_t;

esp_gsp_err_t app_wardrobe_create(esp_gsp_handle_t ui, const wardrobe_platform_t *platform,
                                  app_wardrobe_handle_t *out_handle);
esp_gsp_err_t app_wardrobe_destroy(app_wardrobe_handle_t *handle);

/* Any task. Lends one 480x480 RGB565 frame until on_release is called; on
 * failure the caller keeps it and no callback follows. */
esp_gsp_err_t app_wardrobe_push_frame(esp_gsp_handle_t ui, const void *pixels,
                                      esp_gsp_canvas_release_cb_t on_release, void *release_ctx);
