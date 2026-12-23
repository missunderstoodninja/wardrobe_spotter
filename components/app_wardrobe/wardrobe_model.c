// SPDX-License-Identifier: Apache-2.0
#include "wardrobe_model.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"

/* Wire names, in enum order; also listed in the schema below. */
static const char *const WIRE[WARDROBE_CATEGORY_COUNT] = {
    "jacket", "t-shirt", "trousers", "underwear", "shoes", "hat", "other",
};
static const char *const NAMES[WARDROBE_CATEGORY_COUNT] = {
    "Jacket", "T-shirt", "Trousers", "Underwear", "Shoes", "Hat", "Other",
};

#define PROMPT \
    "List only the clothing items visible in this photo. For each give its " \
    "category and main colour (one or two plain English words). Do not describe " \
    "or identify people, faces, the room or any non-clothing object. If no " \
    "clothing is visible, return an empty list."

const char *wardrobe_category_name(wardrobe_category_t category)
{
    return (unsigned)category < WARDROBE_CATEGORY_COUNT ? NAMES[category] : "Other";
}

size_t wardrobe_session_add(wardrobe_session_t *session, const wardrobe_scan_t *scan)
{
    size_t added = 0;
    while (added < scan->count && session->count < WARDROBE_SESSION_MAX) {
        session->items[session->count++] = scan->items[added++];
    }
    return added;
}

void wardrobe_session_clear(wardrobe_session_t *session)
{
    memset(session, 0, sizeof(*session));
}

void wardrobe_session_counts(const wardrobe_session_t *session,
                             size_t counts[WARDROBE_CATEGORY_COUNT])
{
    memset(counts, 0, sizeof(counts[0]) * WARDROBE_CATEGORY_COUNT);
    for (size_t i = 0; i < session->count; ++i) {
        ++counts[session->items[i].category];
    }
}

size_t wardrobe_request_prefix(char *out, size_t size, const char *model)
{
    if (!model[0] || strpbrk(model, "\"\\\n\r")) {
        return 0;
    }
    const int n = snprintf(out, size,
        "{\"model\":\"%s\",\"max_tokens\":1500,"
        "\"provider\":{\"require_parameters\":true,\"data_collection\":\"deny\"},"
        "\"messages\":[{\"role\":\"user\",\"content\":["
        "{\"type\":\"text\",\"text\":\"" PROMPT "\"},"
        "{\"type\":\"image_url\",\"image_url\":{\"url\":\"data:image/jpeg;base64,", model);
    return n > 0 && (size_t)n < size ? (size_t)n : 0;
}

size_t wardrobe_request_suffix(char *out, size_t size)
{
    const int n = snprintf(out, size, "%s",
        "\"}}]}],\"response_format\":{\"type\":\"json_schema\",\"json_schema\":{"
        "\"name\":\"clothing\",\"strict\":true,\"schema\":{\"type\":\"object\","
        "\"additionalProperties\":false,\"required\":[\"items\"],\"properties\":{"
        "\"items\":{\"type\":\"array\",\"items\":{\"type\":\"object\","
        "\"additionalProperties\":false,\"required\":[\"category\",\"colour\"],"
        "\"properties\":{\"category\":{\"type\":\"string\",\"enum\":[\"jacket\","
        "\"t-shirt\",\"trousers\",\"underwear\",\"shoes\",\"hat\",\"other\"]},"
        "\"colour\":{\"type\":\"string\"}}}}}}}}}");
    return n > 0 && (size_t)n < size ? (size_t)n : 0;
}

static wardrobe_error_t status_error(int status)
{
    switch (status) {
    case 200: return WARDROBE_OK;
    case 401:
    case 403: return WARDROBE_ERR_AUTH;
    case 402: return WARDROBE_ERR_CREDIT;
    case 429: return WARDROBE_ERR_RATE;
    default: return WARDROBE_ERR_API;
    }
}

static void copy_colour(char *out, const char *in)
{
    size_t n = 0;
    for (; *in && n < WARDROBE_COLOUR_SIZE - 1; ++in) {
        if (*in >= 0x20 && *in <= 0x7e) {
            out[n++] = *in;
        }
    }
    out[n] = '\0';
    if (!n) {
        strcpy(out, "unknown");
    }
}

/* The content should be bare JSON; tolerate a code fence around it. */
static bool parse_items(const char *content, wardrobe_scan_t *out)
{
    const char *start = strchr(content, '{');
    cJSON *root = start ? cJSON_Parse(start) : NULL;
    const cJSON *items = cJSON_GetObjectItemCaseSensitive(root, "items");
    const bool valid = cJSON_IsArray(items);
    const cJSON *item = NULL;
    cJSON_ArrayForEach(item, items) { /* no-op for a non-array */
        const cJSON *category = cJSON_GetObjectItemCaseSensitive(item, "category");
        const cJSON *colour = cJSON_GetObjectItemCaseSensitive(item, "colour");
        if (!valid || out->count == WARDROBE_SCAN_MAX || !cJSON_IsString(category)) {
            continue;
        }
        wardrobe_item_t *dst = &out->items[out->count++];
        dst->category = WARDROBE_OTHER;
        for (int i = 0; i < WARDROBE_CATEGORY_COUNT; ++i) {
            if (strcmp(category->valuestring, WIRE[i]) == 0) {
                dst->category = (wardrobe_category_t)i;
            }
        }
        copy_colour(dst->colour, cJSON_IsString(colour) ? colour->valuestring : "");
    }
    cJSON_Delete(root);
    return valid;
}

void wardrobe_parse_reply(int http_status, const char *body, wardrobe_scan_t *out)
{
    memset(out, 0, sizeof(*out));
    out->error = status_error(http_status);
    if (out->error != WARDROBE_OK) {
        return;
    }
    cJSON *root = cJSON_Parse(body ? body : "");
    const cJSON *choices = cJSON_GetObjectItemCaseSensitive(root, "choices");
    const cJSON *message = cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(choices, 0), "message");
    const cJSON *content = cJSON_GetObjectItemCaseSensitive(message, "content");
    if (cJSON_GetObjectItemCaseSensitive(root, "error")) {
        out->error = WARDROBE_ERR_API;
    } else if (!cJSON_IsString(content) || !parse_items(content->valuestring, out)) {
        out->error = WARDROBE_ERR_REPLY;
    }
    cJSON_Delete(root);
}
