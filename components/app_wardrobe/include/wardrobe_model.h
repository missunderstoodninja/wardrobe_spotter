// SPDX-License-Identifier: Apache-2.0
/* Scan results, session list and the vision API's wire format. Portable C. */
#pragma once
#include <stdbool.h>
#include <stddef.h>

#define WARDROBE_COLOUR_SIZE 24
#define WARDROBE_SCAN_MAX 16
#define WARDROBE_SESSION_MAX 200

typedef enum {
    WARDROBE_JACKET, WARDROBE_TSHIRT, WARDROBE_TROUSERS, WARDROBE_UNDERWEAR,
    WARDROBE_SHOES, WARDROBE_HAT, WARDROBE_OTHER, WARDROBE_CATEGORY_COUNT
} wardrobe_category_t;

typedef struct {
    wardrobe_category_t category;
    char colour[WARDROBE_COLOUR_SIZE]; /* Printable ASCII, NUL terminated. */
} wardrobe_item_t;

typedef enum {
    WARDROBE_OK, WARDROBE_ERR_CAMERA, WARDROBE_ERR_NO_KEY, WARDROBE_ERR_NO_WIFI_CONFIG,
    WARDROBE_ERR_WIFI, WARDROBE_ERR_NETWORK, WARDROBE_ERR_AUTH, WARDROBE_ERR_CREDIT,
    WARDROBE_ERR_RATE, WARDROBE_ERR_API, WARDROBE_ERR_REPLY, WARDROBE_ERR_INTERNAL,
    WARDROBE_ERROR_COUNT
} wardrobe_error_t;

typedef struct {
    wardrobe_error_t error;
    size_t count;
    wardrobe_item_t items[WARDROBE_SCAN_MAX];
} wardrobe_scan_t;

typedef struct {
    size_t count;
    wardrobe_item_t items[WARDROBE_SESSION_MAX];
} wardrobe_session_t;

const char *wardrobe_category_name(wardrobe_category_t category);

/* Appends what fits and returns how many items were added. */
size_t wardrobe_session_add(wardrobe_session_t *session, const wardrobe_scan_t *scan);
void wardrobe_session_clear(wardrobe_session_t *session);
void wardrobe_session_counts(const wardrobe_session_t *session,
                             size_t counts[WARDROBE_CATEGORY_COUNT]);

/* The JSON request is prefix + base64(JPEG) + suffix. Both return the length
 * written, or 0 if it does not fit or the model name is unsafe to embed. */
size_t wardrobe_request_prefix(char *out, size_t size, const char *model);
size_t wardrobe_request_suffix(char *out, size_t size);

/* Turns an HTTP status and NUL-terminated body into items or an error. */
void wardrobe_parse_reply(int http_status, const char *body, wardrobe_scan_t *out);
