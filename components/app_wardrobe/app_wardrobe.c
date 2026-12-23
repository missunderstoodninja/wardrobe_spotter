// SPDX-License-Identifier: Apache-2.0
#include "app_wardrobe.h"

#include <stdio.h>
#include <stdlib.h>

#define GSP_BUNDLE_ENABLE_RAW_IDS /* the canvas push API takes a bind id */
#include "bundle_gsp.h"

#define POLL_MS 100
#define ROW_TEXT_SIZE 48

typedef enum { VIEW_HOME, VIEW_BUSY, VIEW_RESULTS, VIEW_LIST, VIEW_ERROR } view_t;

struct app_wardrobe {
    esp_gsp_handle_t ui;
    wardrobe_platform_t platform;
    void *timer;
    view_t view;
    bool camera_reported;
    esp_gsp_list_t results_list;
    esp_gsp_list_t session_list;
    wardrobe_scan_t scan; /* Last result; backs the results list. */
    wardrobe_session_t session;
};

static const struct {
    const char *title, *line1, *line2;
} ERRORS[WARDROBE_ERROR_COUNT] = {
    [WARDROBE_ERR_CAMERA] = {"Camera not ready", "Check the camera is in the left", "slot, then restart the board."},
    [WARDROBE_ERR_NO_KEY] = {"No API key", "Add it to local_config.h", "and reinstall the app."},
    [WARDROBE_ERR_NO_WIFI_CONFIG] = {"No Wi-Fi", "Set up Wi-Fi in Vibe Mode,", "then try again."},
    [WARDROBE_ERR_WIFI] = {"Wi-Fi failed", "Could not join your network.", "Check signal and password."},
    [WARDROBE_ERR_NETWORK] = {"No connection", "Could not reach the service.", "Check your internet."},
    [WARDROBE_ERR_AUTH] = {"API key rejected", "Check the OpenRouter key", "in local_config.h."},
    [WARDROBE_ERR_CREDIT] = {"Out of credit", "Add credit or raise the", "limit on OpenRouter."},
    [WARDROBE_ERR_RATE] = {"Too many requests", "Wait a moment,", "then try again."},
    [WARDROBE_ERR_API] = {"Service error", "The vision API failed.", "Try again."},
    [WARDROBE_ERR_REPLY] = {"Unreadable reply", "The model's answer", "was not usable. Try again."},
    [WARDROBE_ERR_INTERNAL] = {"Scan failed", "Something went wrong.", "Try again."},
};

static void show(struct app_wardrobe *app, view_t view)
{
    app->view = view;
    gsp_wardrobe_home_set_visible(app->ui, view == VIEW_HOME);
    gsp_wardrobe_busy_set_visible(app->ui, view == VIEW_BUSY);
    gsp_wardrobe_results_set_visible(app->ui, view == VIEW_RESULTS);
    gsp_wardrobe_session_set_visible(app->ui, view == VIEW_LIST);
    gsp_wardrobe_error_set_visible(app->ui, view == VIEW_ERROR);
}

static void show_error(struct app_wardrobe *app, wardrobe_error_t error)
{
    if (error <= WARDROBE_OK || error >= WARDROBE_ERROR_COUNT) {
        error = WARDROBE_ERR_INTERNAL;
    }
    gsp_wardrobe_error_title_set_text(app->ui, ERRORS[error].title);
    gsp_wardrobe_error_line1_set_text(app->ui, ERRORS[error].line1);
    gsp_wardrobe_error_line2_set_text(app->ui, ERRORS[error].line2);
    show(app, VIEW_ERROR);
}

static gsp_err_t bind_row(esp_gsp_handle_t ui, esp_gsp_row_t row,
                          const wardrobe_item_t *item)
{
    char text[ROW_TEXT_SIZE];
    snprintf(text, sizeof(text), "  %s  -  %s",
             wardrobe_category_name(item->category), item->colour);
    return esp_gsp_row_text(ui, row, text) == ESP_GSP_OK ? GSP_OK : GSP_ERR_INVALID_ARG;
}

static gsp_err_t result_row(esp_gsp_handle_t ui, esp_gsp_row_t row, uint32_t index, void *ctx)
{
    struct app_wardrobe *app = ctx;
    return index < app->scan.count ? bind_row(ui, row, &app->scan.items[index])
                                   : GSP_ERR_INVALID_ARG;
}

static gsp_err_t session_row(esp_gsp_handle_t ui, esp_gsp_row_t row, uint32_t index, void *ctx)
{
    struct app_wardrobe *app = ctx;
    return index < app->session.count ? bind_row(ui, row, &app->session.items[index])
                                      : GSP_ERR_INVALID_ARG;
}

static void refresh_list(struct app_wardrobe *app, esp_gsp_list_t list, size_t total)
{
    esp_gsp_list_set_total(app->ui, list, (uint32_t)total);
    esp_gsp_list_refresh(app->ui, list);
}

static void show_session(struct app_wardrobe *app)
{
    size_t counts[WARDROBE_CATEGORY_COUNT];
    wardrobe_session_counts(&app->session, counts);
    char title[32];
    snprintf(title, sizeof(title), "Session list: %u", (unsigned)app->session.count);
    gsp_wardrobe_session_title_set_text(app->ui, title);
    /* Categories 0-3 on the first line, 4-6 on the second. */
    char lines[2][96] = {"", ""};
    size_t used[2] = {0, 0};
    for (int i = 0; i < WARDROBE_CATEGORY_COUNT; ++i) {
        const int line = i < 4 ? 0 : 1;
        if (counts[i] && used[line] < sizeof(lines[line])) {
            used[line] += (size_t)snprintf(lines[line] + used[line], sizeof(lines[line]) - used[line],
                                           "%s%s %u", used[line] ? "   " : "",
                                           wardrobe_category_name((wardrobe_category_t)i),
                                           (unsigned)counts[i]);
        }
    }
    gsp_wardrobe_counts1_set_text(app->ui, app->session.count ? lines[0] : "Nothing scanned yet");
    gsp_wardrobe_counts2_set_text(app->ui, lines[1]);
    refresh_list(app, app->session_list, app->session.count);
    show(app, VIEW_LIST);
}

static void finish_scan(struct app_wardrobe *app)
{
    if (app->scan.error != WARDROBE_OK) {
        show_error(app, app->scan.error);
        return;
    }
    const size_t added = wardrobe_session_add(&app->session, &app->scan);
    char title[32];
    snprintf(title, sizeof(title), "Found %u item%s", (unsigned)app->scan.count,
             app->scan.count == 1 ? "" : "s");
    gsp_wardrobe_results_title_set_text(app->ui, app->scan.count ? title : "No clothing found");
    gsp_wardrobe_results_note_set_text(app->ui,
        !app->scan.count ? "Nothing was added" :
        added < app->scan.count ? "List is full - clear it" : "Added to your list");
    refresh_list(app, app->results_list, app->scan.count);
    show(app, VIEW_RESULTS);
}

static void poll_tick(esp_gsp_handle_t ui, void *ctx)
{
    (void)ui;
    struct app_wardrobe *app = ctx;
    if (app->view == VIEW_BUSY) {
        if (app->platform.poll_scan(app->platform.ctx, &app->scan)) {
            finish_scan(app);
        }
    } else if (app->view == VIEW_HOME && !app->camera_reported &&
               app->platform.camera_state(app->platform.ctx) != WARDROBE_OK) {
        app->camera_reported = true;
        show_error(app, WARDROBE_ERR_CAMERA);
    }
}

static void on_event(esp_gsp_handle_t ui, const esp_gsp_event_t *event, void *ctx)
{
    (void)ui;
    struct app_wardrobe *app = ctx;
    if (app->view == VIEW_HOME && gsp_wardrobe_event_is_scan(event)) {
        if (app->platform.camera_state(app->platform.ctx) != WARDROBE_OK) {
            show_error(app, WARDROBE_ERR_CAMERA);
        } else if (app->platform.start_scan(app->platform.ctx)) {
            show(app, VIEW_BUSY);
        } else {
            show_error(app, WARDROBE_ERR_INTERNAL);
        }
    } else if ((app->view == VIEW_HOME && gsp_wardrobe_event_is_list_home(event)) ||
               (app->view == VIEW_RESULTS && gsp_wardrobe_event_is_list_results(event))) {
        show_session(app);
    } else if (app->view == VIEW_LIST && gsp_wardrobe_event_is_clear(event)) {
        wardrobe_session_clear(&app->session);
        show_session(app);
    } else if ((app->view == VIEW_RESULTS && gsp_wardrobe_event_is_done(event)) ||
               (app->view == VIEW_LIST && gsp_wardrobe_event_is_back(event)) ||
               (app->view == VIEW_ERROR && gsp_wardrobe_event_is_dismiss(event))) {
        show(app, VIEW_HOME);
    }
}

esp_gsp_err_t app_wardrobe_push_frame(esp_gsp_handle_t ui, const void *pixels,
                                      esp_gsp_canvas_release_cb_t on_release, void *release_ctx)
{
    return esp_gsp_canvas_try_push(ui, GSP_WARDROBE_BIND_PREVIEW, pixels, WARDROBE_PREVIEW_SIZE * 2,
                                   on_release, release_ctx);
}

esp_gsp_err_t app_wardrobe_create(esp_gsp_handle_t ui, const wardrobe_platform_t *platform,
                                  app_wardrobe_handle_t *out_handle)
{
    if (!ui || !platform || !out_handle || !platform->start_scan ||
            !platform->poll_scan || !platform->camera_state) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    *out_handle = NULL;
    struct app_wardrobe *app = calloc(1, sizeof(*app));
    if (!app) {
        return ESP_GSP_ERR_NO_MEM;
    }
    app->ui = ui;
    app->platform = *platform;
    app->results_list = esp_gsp_list_bind_component(ui, GSP_WARDROBE_OBJ_KEY_RESULT_ROWS, result_row, app);
    app->session_list = esp_gsp_list_bind_component(ui, GSP_WARDROBE_OBJ_KEY_SESSION_ROWS, session_row, app);
    if (app->results_list == ESP_GSP_LIST_NONE || app->session_list == ESP_GSP_LIST_NONE) {
        free(app);
        return ESP_GSP_FAIL;
    }
    refresh_list(app, app->results_list, 0);
    refresh_list(app, app->session_list, 0);
    show(app, VIEW_HOME);
    esp_gsp_err_t err = esp_gsp_on_event(ui, on_event, app);
    if (err == ESP_GSP_OK) {
        app->timer = esp_gsp_timer_create(ui, POLL_MS, poll_tick, app);
        err = app->timer ? ESP_GSP_OK : ESP_GSP_ERR_NO_MEM;
    }
    if (err != ESP_GSP_OK) {
        esp_gsp_on_event(ui, NULL, NULL);
        free(app);
        return err;
    }
    *out_handle = app;
    return ESP_GSP_OK;
}

esp_gsp_err_t app_wardrobe_destroy(app_wardrobe_handle_t *handle)
{
    if (!handle) {
        return ESP_GSP_ERR_INVALID_ARG;
    }
    struct app_wardrobe *app = *handle;
    if (app) {
        esp_gsp_on_event(app->ui, NULL, NULL);
        esp_gsp_timer_delete(app->ui, app->timer);
        free(app);
        *handle = NULL;
    }
    return ESP_GSP_OK;
}
