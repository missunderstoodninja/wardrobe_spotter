// SPDX-License-Identifier: Apache-2.0
/* Scan hand-off between the UI, camera and network tasks. */
#include "app_scanner.h"

#include <stdatomic.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "scanner_priv.h"

#define SNAPSHOT_TIMEOUT_MS 5000
#define CAMERA_STACK 6144
#define NETWORK_STACK 12288

/* Whoever moves the state owns the buffers for that phase. */
typedef enum { SCAN_IDLE, SCAN_WANTED, SCAN_COPYING, SCAN_RUNNING, SCAN_DONE } scan_state_t;

static struct {
    _Atomic scan_state_t state;
    SemaphoreHandle_t snapped;
    TaskHandle_t network;
    uint8_t *snapshot;
    wardrobe_scan_t result;
} scanner;

void scanner_offer_frame(const void *rgb565)
{
    scan_state_t expected = SCAN_WANTED;
    if (atomic_compare_exchange_strong(&scanner.state, &expected, SCAN_COPYING)) {
        memcpy(scanner.snapshot, rgb565, SCANNER_FRAME_BYTES);
        atomic_store(&scanner.state, SCAN_RUNNING);
        xSemaphoreGive(scanner.snapped);
    }
}

static void network_task(void *arg)
{
    (void)arg;
    while (true) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        bool have_frame = xSemaphoreTake(scanner.snapped, pdMS_TO_TICKS(SNAPSHOT_TIMEOUT_MS));
        if (!have_frame) {
            scan_state_t expected = SCAN_WANTED;
            if (!atomic_compare_exchange_strong(&scanner.state, &expected, SCAN_RUNNING)) {
                /* The camera claimed the request just now; wait for the copy. */
                have_frame = xSemaphoreTake(scanner.snapped, portMAX_DELAY);
            }
        }
        if (have_frame) {
            scanner_vision_request(scanner.snapshot, &scanner.result);
        } else {
            scanner.result = (wardrobe_scan_t) {.error = WARDROBE_ERR_CAMERA};
        }
        memset(scanner.snapshot, 0, SCANNER_FRAME_BYTES); /* Keep no photo. */
        atomic_store(&scanner.state, SCAN_DONE);
    }
}

static bool start_scan(void *ctx)
{
    (void)ctx;
    scan_state_t expected = SCAN_IDLE;
    if (!scanner.network ||
            !atomic_compare_exchange_strong(&scanner.state, &expected, SCAN_WANTED)) {
        return false;
    }
    xTaskNotifyGive(scanner.network);
    return true;
}

static bool poll_scan(void *ctx, wardrobe_scan_t *out)
{
    (void)ctx;
    if (atomic_load(&scanner.state) != SCAN_DONE) {
        return false;
    }
    *out = scanner.result;
    atomic_store(&scanner.state, SCAN_IDLE);
    return true;
}

static wardrobe_error_t camera_state(void *ctx)
{
    (void)ctx;
    return scanner_camera_failed() ? WARDROBE_ERR_CAMERA : WARDROBE_OK;
}

esp_err_t app_scanner_init(wardrobe_platform_t *out_platform)
{
    scanner.snapped = xSemaphoreCreateBinary();
    scanner.snapshot = heap_caps_aligned_alloc(SCANNER_ALIGN, SCANNER_FRAME_BYTES,
                                               MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!scanner.snapped || !scanner.snapshot) {
        return ESP_ERR_NO_MEM;
    }
    *out_platform = (wardrobe_platform_t) {
        .start_scan = start_scan, .poll_scan = poll_scan, .camera_state = camera_state,
    };
    return ESP_OK;
}

esp_err_t app_scanner_start(esp_gsp_handle_t ui)
{
    if (xTaskCreate(network_task, "wardrobe_net", NETWORK_STACK, NULL, 4, &scanner.network) != pdPASS ||
            xTaskCreate(scanner_camera_task, "wardrobe_cam", CAMERA_STACK, ui, 5, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}
