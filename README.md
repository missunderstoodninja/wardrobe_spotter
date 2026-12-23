# Wardrobe Spotter

Live camera preview with **Scan**: one JPEG goes over Wi-Fi to a vision model
through OpenRouter, and the clothing it lists (category and colour) is added to a
session list. **List items** shows the list with counts; **Clear** empties it.
Photos are never written to storage. The list is lost on restart.

## Setup

This repository does not build on its own. Clone the
[esp-mosaico-vibe](https://github.com/esp-mosaico/esp-mosaico-vibe) workspace,
initialize its submodules, then clone this repository inside it:

```sh
git clone https://github.com/esp-mosaico/esp-mosaico-vibe.git
cd esp-mosaico-vibe
git submodule update --init submodule/esp-mosaico-utils submodule/esp-mosaico-bsp
git clone https://github.com/missunderstoodninja/wardrobe_spotter.git projects/wardrobe_spotter
```

Then, in `projects/wardrobe_spotter`:

1. `cp local_config.example.h local_config.h` and add your OpenRouter key
   (git-ignored). The key is compiled into the firmware: give it a low limit.
2. Save Wi-Fi in Vibe Mode on the board.
3. Camera module (SC101IOT or OV3640) in the left slot.

## Test and install

From the workspace root, with the pinned ESP-IDF:

```sh
projects/wardrobe_spotter/components/app_wardrobe/test/run.sh
projects/wardrobe_spotter/components/app_wardrobe/host/check.sh
python mosaico.py iris system-update --project projects/wardrobe_spotter
```

The simulator uses a synthetic picture and canned replies.

To add an Iris UART link, run from the generated project directory with ESP-IDF
activated:

```sh
idf.py -B build-uart -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.application.defaults;sdkconfig.uart.defaults" build
```

For USB Serial/JTAG, replace `uart` with `usj` in the build directory and overlay
filename. These optional overlays retain the default transports. UART uses the
UART0 console pins at 115200 baud. Separate build directories keep each generated
`sdkconfig` independent; changing defaults does not override an existing config.

Components: `app_wardrobe` (screens, list, API format; device and simulator),
`app_scanner` (camera, Wi-Fi, HTTPS; device only), `app_config` (saved Wi-Fi),
`app_display` (panel and touch). `main` only composes them. See each README.
Conventions are in [`AGENTS.md`](AGENTS.md).
