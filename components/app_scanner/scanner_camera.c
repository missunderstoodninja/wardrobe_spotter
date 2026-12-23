// SPDX-License-Identifier: Apache-2.0
/* Live preview: UYVY frames, centre-cropped and converted by the PPA.
 * Orientation follows the BSP camera_photo_app example. */
#include <stdatomic.h>

#include "driver/ppa.h"
#include "esp_cache.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "mosaico_module_camera.h"
#include "scanner_priv.h"

#define FRAME_BUFFERS 3
#define PPA_SCALE_STEPS 16
#define RETRY_MS 2000
#define FAILURES_BEFORE_REPORT 3

static const char *TAG = "wardrobe_cam";
static atomic_bool failed;

typedef struct {
    void *pixels;
    atomic_bool lent; /* Cleared by the render task when it is done. */
} preview_buffer_t;

bool scanner_camera_failed(void)
{
    return atomic_load(&failed);
}

static void released(void *ctx)
{
    atomic_store(&((preview_buffer_t *)ctx)->lent, false);
}

static esp_err_t convert(ppa_client_handle_t ppa, const mosaico_camera_frame_t *frame, void *out)
{
    ESP_RETURN_ON_FALSE(frame->pixel_format == V4L2_PIX_FMT_UYVY, ESP_ERR_NOT_SUPPORTED, TAG,
                        "unsupported camera format");
    const uint32_t side = frame->width < frame->height ? frame->width : frame->height;
    /* The PPA scales in 1/16 steps: pick the largest crop giving exactly 480. */
    const uint32_t target = WARDROBE_PREVIEW_SIZE * PPA_SCALE_STEPS;
    uint32_t steps = (target + side - 1) / side;
    while (steps < target && target % steps) {
        ++steps;
    }
    const uint32_t crop = target / steps;
    const uint32_t stride = frame->bytes_per_line ? frame->bytes_per_line : frame->width * 2;
    ESP_RETURN_ON_ERROR(esp_cache_msync((void *)frame->data, frame->size,
                        ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_INVALIDATE),
                        TAG, "frame cache sync");
    const ppa_srm_oper_config_t operation = {
        .in = {
            .buffer = frame->data, .pic_w = stride / 2, .pic_h = frame->height,
            .block_w = crop, .block_h = crop,
            .block_offset_x = ((frame->width - crop) / 2) & ~1U,
            .block_offset_y = ((frame->height - crop) / 2) & ~1U,
            .srm_cm = PPA_SRM_COLOR_MODE_YUV422_UYVY,
            .yuv_range = PPA_COLOR_RANGE_LIMIT, .yuv_std = PPA_COLOR_CONV_STD_RGB_YUV_BT601,
        },
        .out = {
            .buffer = out, .buffer_size = SCANNER_FRAME_BYTES,
            .pic_w = WARDROBE_PREVIEW_SIZE, .pic_h = WARDROBE_PREVIEW_SIZE,
            .srm_cm = PPA_SRM_COLOR_MODE_RGB565,
        },
        .rotation_angle = PPA_SRM_ROTATION_ANGLE_270,
        .scale_x = (float)steps / PPA_SCALE_STEPS, .scale_y = (float)steps / PPA_SCALE_STEPS,
        .mirror_y = true,
        .mode = PPA_TRANS_MODE_BLOCKING,
    };
    ESP_RETURN_ON_ERROR(ppa_do_scale_rotate_mirror(ppa, &operation), TAG, "PPA convert");
    return esp_cache_msync(out, SCANNER_FRAME_BYTES,
                           ESP_CACHE_MSYNC_FLAG_DIR_M2C | ESP_CACHE_MSYNC_FLAG_INVALIDATE);
}

/* Retries until a camera streams; reports failure to the UI meanwhile. */
static mosaico_camera_handle_t open_camera(void)
{
    const mosaico_camera_config_t config = MOSAICO_CAMERA_DEFAULT_CONFIG();
    for (unsigned attempt = 1;; ++attempt) {
        mosaico_camera_handle_t camera = NULL;
        esp_err_t err = mosaico_camera_new(&config, &camera);
        if (err == ESP_OK) {
            err = mosaico_camera_open(camera);
        }
        if (err == ESP_OK) {
            err = mosaico_camera_start_stream(camera);
        }
        if (err == ESP_OK) {
            atomic_store(&failed, false);
            return camera;
        }
        ESP_LOGW(TAG, "camera in left slot not ready: %s", esp_err_to_name(err));
        if (camera) {
            mosaico_camera_del(camera);
        }
        if (attempt >= FAILURES_BEFORE_REPORT) {
            atomic_store(&failed, true);
        }
        vTaskDelay(pdMS_TO_TICKS(RETRY_MS));
    }
}

void scanner_camera_task(void *ui)
{
    static preview_buffer_t buffers[FRAME_BUFFERS];
    ppa_client_handle_t ppa = NULL;
    const ppa_client_config_t ppa_config = {.oper_type = PPA_OPERATION_SRM};
    bool ready = ppa_register_client(&ppa_config, &ppa) == ESP_OK;
    for (int i = 0; i < FRAME_BUFFERS; ++i) {
        buffers[i].pixels = heap_caps_aligned_calloc(SCANNER_ALIGN, 1, SCANNER_FRAME_BYTES,
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_DMA | MALLOC_CAP_8BIT);
        ready = ready && buffers[i].pixels;
    }
    if (!ready) {
        ESP_LOGE(TAG, "preview resources unavailable");
        atomic_store(&failed, true);
        vTaskDelete(NULL);
    }
    mosaico_camera_handle_t camera = open_camera();
    while (true) {
        mosaico_camera_frame_t frame = {0};
        const esp_err_t err = mosaico_camera_get_frame(camera, &frame);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "capture failed: %s; restarting", esp_err_to_name(err));
            if (mosaico_camera_restart(camera) != ESP_OK) {
                mosaico_camera_del(camera);
                camera = open_camera();
            }
            continue;
        }
        preview_buffer_t *buffer = NULL;
        for (int i = 0; i < FRAME_BUFFERS && !buffer; ++i) {
            if (!atomic_load(&buffers[i].lent)) {
                buffer = &buffers[i];
            }
        }
        const bool converted = buffer && convert(ppa, &frame, buffer->pixels) == ESP_OK;
        mosaico_camera_return_frame(camera, &frame);
        if (converted) {
            scanner_offer_frame(buffer->pixels);
            atomic_store(&buffer->lent, true);
            if (app_wardrobe_push_frame(ui, buffer->pixels, released, buffer) != ESP_GSP_OK) {
                atomic_store(&buffer->lent, false);
            }
        }
        vTaskDelay(1);
    }
}
