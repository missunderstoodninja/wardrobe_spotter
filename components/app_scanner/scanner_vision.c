// SPDX-License-Identifier: Apache-2.0
/* Wi-Fi, JPEG encoding and the HTTPS request. Runs on the network task only.
 * Never logs the key, the picture or the Wi-Fi credentials. */
#include <stdio.h>
#include <string.h>

#include "app_config.h"
#include "esp_crt_bundle.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_jpeg_enc.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "mbedtls/base64.h"
#include "mbedtls/platform_util.h"
#include "scanner_priv.h"

#if __has_include("local_config.h")
#include "local_config.h"
#endif
#ifndef WARDROBE_API_KEY
#define WARDROBE_API_KEY ""
#endif
#ifndef WARDROBE_MODEL
#define WARDROBE_MODEL "anthropic/claude-haiku-5.5"
#endif

#define API_URL "https://openrouter.ai/api/v1/chat/completions"
#define JPEG_QUALITY 80
#define JPEG_MAX (128 * 1024)
#define REQUEST_MAX (JPEG_MAX * 4 / 3 + 4096)
#define REPLY_MAX (16 * 1024)
#define HTTP_TIMEOUT_MS 30000
#define WIFI_TIMEOUT_MS 15000
#define GOT_IP BIT0
#define LOST BIT1

static const char *TAG = "wardrobe_net";
static EventGroupHandle_t wifi_events;

static void on_wifi(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    (void)data;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        xEventGroupClearBits(wifi_events, LOST);
        xEventGroupSetBits(wifi_events, GOT_IP);
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, GOT_IP);
        xEventGroupSetBits(wifi_events, LOST);
    }
}

static esp_err_t wifi_setup(void)
{
    static bool ready;
    if (ready) {
        return ESP_OK;
    }
    if (!wifi_events && !(wifi_events = xEventGroupCreate())) {
        return ESP_ERR_NO_MEM;
    }
    esp_err_t err = esp_netif_init();
    if (err == ESP_OK) {
        err = esp_event_loop_create_default();
        err = err == ESP_ERR_INVALID_STATE ? ESP_OK : err;
    }
    if (err == ESP_OK && !esp_netif_create_default_wifi_sta()) {
        err = ESP_FAIL;
    }
    const wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if (err == ESP_OK) {
        err = esp_wifi_init(&init);
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_storage(WIFI_STORAGE_RAM);
    }
    if (err == ESP_OK) {
        err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi, NULL);
    }
    if (err == ESP_OK) {
        err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi, NULL);
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_mode(WIFI_MODE_STA);
    }
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    ready = err == ESP_OK;
    return err;
}

static wardrobe_error_t wifi_connect(void)
{
    app_config_wifi_t saved;
    if (app_config_load_wifi(&saved) != ESP_OK) {
        return WARDROBE_ERR_NO_WIFI_CONFIG;
    }
    wardrobe_error_t result = WARDROBE_ERR_WIFI;
    if (wifi_setup() == ESP_OK) {
        if (xEventGroupGetBits(wifi_events) & GOT_IP) {
            result = WARDROBE_OK;
        } else {
            wifi_config_t config = {0};
            memcpy(config.sta.ssid, saved.ssid, strnlen(saved.ssid, sizeof(config.sta.ssid)));
            memcpy(config.sta.password, saved.password,
                   strnlen(saved.password, sizeof(config.sta.password)));
            xEventGroupClearBits(wifi_events, LOST);
            if (esp_wifi_set_config(WIFI_IF_STA, &config) == ESP_OK && esp_wifi_connect() == ESP_OK) {
                const EventBits_t bits = xEventGroupWaitBits(wifi_events, GOT_IP | LOST, pdFALSE,
                                         pdFALSE, pdMS_TO_TICKS(WIFI_TIMEOUT_MS));
                if (bits & GOT_IP) {
                    result = WARDROBE_OK;
                } else {
                    esp_wifi_disconnect();
                }
            }
            mbedtls_platform_zeroize(&config, sizeof(config));
        }
    }
    mbedtls_platform_zeroize(&saved, sizeof(saved));
    return result;
}

/* Returns the request length, or 0 on failure. */
static size_t build_request(const void *rgb565, char *request)
{
    jpeg_enc_config_t config = DEFAULT_JPEG_ENC_CONFIG();
    config.width = WARDROBE_PREVIEW_SIZE;
    config.height = WARDROBE_PREVIEW_SIZE;
    config.src_type = JPEG_PIXEL_FORMAT_RGB565_LE;
    config.subsampling = JPEG_SUBSAMPLE_420;
    config.quality = JPEG_QUALITY;
    jpeg_enc_handle_t encoder = NULL;
    uint8_t *jpeg = heap_caps_malloc(JPEG_MAX, MALLOC_CAP_SPIRAM);
    int jpeg_size = 0;
    size_t length = 0;
    if (jpeg && jpeg_enc_open(&config, &encoder) == JPEG_ERR_OK &&
            jpeg_enc_process(encoder, rgb565, SCANNER_FRAME_BYTES, jpeg, JPEG_MAX,
                             &jpeg_size) == JPEG_ERR_OK) {
        size_t n = wardrobe_request_prefix(request, REQUEST_MAX, WARDROBE_MODEL);
        size_t encoded = 0;
        if (n && mbedtls_base64_encode((unsigned char *)request + n, REQUEST_MAX - n, &encoded,
                                       jpeg, (size_t)jpeg_size) == 0) {
            n += encoded;
            const size_t tail = wardrobe_request_suffix(request + n, REQUEST_MAX - n);
            length = tail ? n + tail : 0;
        }
    }
    if (encoder) {
        jpeg_enc_close(encoder);
    }
    if (jpeg) {
        mbedtls_platform_zeroize(jpeg, JPEG_MAX);
        heap_caps_free(jpeg);
    }
    return length;
}

static void post(const char *request, size_t length, char *reply, wardrobe_scan_t *out)
{
    const esp_http_client_config_t config = {
        .url = API_URL, .method = HTTP_METHOD_POST, .timeout_ms = HTTP_TIMEOUT_MS,
        .crt_bundle_attach = esp_crt_bundle_attach, .buffer_size_tx = 1024,
    };
    out->error = WARDROBE_ERR_NETWORK;
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (!client) {
        out->error = WARDROBE_ERR_INTERNAL;
        return;
    }
    esp_http_client_set_header(client, "Authorization", "Bearer " WARDROBE_API_KEY);
    esp_http_client_set_header(client, "Content-Type", "application/json");
    bool sent = esp_http_client_open(client, (int)length) == ESP_OK;
    for (size_t done = 0; sent && done < length;) {
        const int n = esp_http_client_write(client, request + done, (int)(length - done));
        sent = n > 0;
        done += sent ? (size_t)n : 0;
    }
    if (sent && esp_http_client_fetch_headers(client) >= 0) {
        const int status = esp_http_client_get_status_code(client);
        const int n = esp_http_client_read_response(client, reply, REPLY_MAX - 1);
        if (n >= 0) {
            reply[n] = '\0';
            wardrobe_parse_reply(status, reply, out);
        }
        ESP_LOGI(TAG, "API status %d, %u items", status, (unsigned)out->count);
    }
    esp_http_client_cleanup(client);
}

void scanner_vision_request(const void *rgb565, wardrobe_scan_t *out)
{
    memset(out, 0, sizeof(*out));
    if (!WARDROBE_API_KEY[0]) {
        out->error = WARDROBE_ERR_NO_KEY;
        return;
    }
    out->error = wifi_connect();
    if (out->error != WARDROBE_OK) {
        return;
    }
    char *request = heap_caps_malloc(REQUEST_MAX, MALLOC_CAP_SPIRAM);
    char *reply = heap_caps_malloc(REPLY_MAX, MALLOC_CAP_SPIRAM);
    const size_t length = request && reply ? build_request(rgb565, request) : 0;
    if (length) {
        post(request, length, reply, out);
    } else {
        out->error = WARDROBE_ERR_INTERNAL;
    }
    if (request) {
        mbedtls_platform_zeroize(request, REQUEST_MAX);
        heap_caps_free(request);
    }
    heap_caps_free(reply);
}
