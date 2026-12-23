// SPDX-License-Identifier: Apache-2.0
/* Simulator platform: a synthetic picture and canned replies. No camera,
 * network or API. WARDROBE_SIM=ok|empty|no_wifi|auth|camera picks the outcome. */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "app_wardrobe.h"
#include "gsp_sim_bridge.h"

#define SCAN_POLLS 8

static struct {
    app_wardrobe_handle_t controller;
    const char *mode;
    unsigned polls;
    uint16_t frame[WARDROBE_PREVIEW_SIZE * WARDROBE_PREVIEW_SIZE];
} sim;

static const char REPLY[] =
    "{\"choices\":[{\"message\":{\"content\":\"{\\\"items\\\":["
    "{\\\"category\\\":\\\"jacket\\\",\\\"colour\\\":\\\"navy\\\"},"
    "{\\\"category\\\":\\\"t-shirt\\\",\\\"colour\\\":\\\"white\\\"},"
    "{\\\"category\\\":\\\"shoes\\\",\\\"colour\\\":\\\"brown\\\"}]}\"}}]}";
static const char EMPTY[] = "{\"choices\":[{\"message\":{\"content\":\"{\\\"items\\\":[]}\"}}]}";

static bool start_scan(void *ctx)
{
    (void)ctx;
    sim.polls = 0;
    return true;
}

static bool poll_scan(void *ctx, wardrobe_scan_t *out)
{
    (void)ctx;
    if (++sim.polls < SCAN_POLLS) {
        return false;
    }
    if (!strcmp(sim.mode, "no_wifi")) {
        *out = (wardrobe_scan_t) {.error = WARDROBE_ERR_NO_WIFI_CONFIG};
    } else if (!strcmp(sim.mode, "auth")) {
        wardrobe_parse_reply(401, "", out);
    } else {
        wardrobe_parse_reply(200, strcmp(sim.mode, "empty") ? REPLY : EMPTY, out);
    }
    return true;
}

static wardrobe_error_t camera_state(void *ctx)
{
    (void)ctx;
    return strcmp(sim.mode, "camera") ? WARDROBE_OK : WARDROBE_ERR_CAMERA;
}

esp_gsp_err_t gsp_bridge_app_init(esp_gsp_handle_t ui)
{
    const char *mode = getenv("WARDROBE_SIM");
    sim.mode = mode ? mode : "ok";
    const wardrobe_platform_t platform = {
        .start_scan = start_scan, .poll_scan = poll_scan, .camera_state = camera_state,
    };
    esp_gsp_err_t err = app_wardrobe_create(ui, &platform, &sim.controller);
    if (err != ESP_GSP_OK) {
        return err;
    }
    for (unsigned y = 0; y < WARDROBE_PREVIEW_SIZE; ++y) {
        for (unsigned x = 0; x < WARDROBE_PREVIEW_SIZE; ++x) {
            sim.frame[y * WARDROBE_PREVIEW_SIZE + x] =
                (uint16_t)(((x >> 5) << 11) | ((y >> 4) << 5) | 12);
        }
    }
    return app_wardrobe_push_frame(ui, sim.frame, NULL, NULL);
}

void gsp_bridge_app_deinit(esp_gsp_handle_t ui)
{
    (void)ui;
    app_wardrobe_destroy(&sim.controller);
}
