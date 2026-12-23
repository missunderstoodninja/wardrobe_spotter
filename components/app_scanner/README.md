# app_scanner

Device side of `app_wardrobe`: live preview from the left-slot camera (SC101IOT
or OV3640), and one scan at a time: snapshot, JPEG, Wi-Fi, OpenRouter request.

Call `app_scanner_init()`, pass its platform to `app_wardrobe_create()`, then
`app_scanner_start()`. A camera task owns the camera and PPA; a network task owns
Wi-Fi and HTTP. An atomic scan state hands the snapshot between them. Tasks and
buffers live until reboot.

No photo is written to storage; the snapshot, JPEG and request are wiped after
each scan. Wi-Fi credentials come from Vibe Mode; the key from `local_config.h`.
Timeouts: snapshot 5 s, Wi-Fi 15 s, HTTP 30 s.
