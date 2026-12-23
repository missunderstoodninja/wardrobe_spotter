# app_wardrobe

The Wardrobe Spotter screens, session list and vision API format, shared by the
device and the simulator. Depends on ESP-GSP and cJSON; no board or FreeRTOS code.

Call `app_wardrobe_create()` with a `wardrobe_platform_t` after the UI starts.
The controller is single-owner: its state is touched only by UI event and timer
callbacks. Platform callbacks run there and must return immediately; a scan is
started, then polled every 100 ms. `app_wardrobe_push_frame()` is safe from any
task. The session list lives in RAM and is lost on restart. The UI must be
quiesced before `app_wardrobe_destroy()`.

Tests: `test/run.sh` (host) and `host/check.sh` (simulator).
