#!/bin/sh
# Simulator tap-through with screenshots, one run per outcome. Needs a prior
# `mosaico.py project sim` run (fetches the simulator) and the IDF Python.
set -e
cd "$(dirname "$0")/../../.."
PY="${PYTHON:-$(ls -d "$HOME"/.espressif/python_env/idf*_env/bin/python | tail -1)}"
OUT="$PWD/build-sim/check"
TOOLS="$HOME/.espressif/esp-gsp-tools"
export GSPC_EXECUTABLE="${GSPC_EXECUTABLE:-$(find "$TOOLS" -type f -path '*/gspc/*/bin/gspc' | sort | tail -1)}"
export GSP_SIM_EXECUTABLE="${GSP_SIM_EXECUTABLE:-$(find "$TOOLS" -type f -path '*/sim/*/bin/sim' | sort | tail -1)}"
mkdir -p "$OUT"
for mode in ok empty no_wifi auth camera; do
    echo "== $mode"
    WARDROBE_SIM=$mode "$PY" managed_components/espressif__esp-gsp/tools/sim_bridge/run.py \
        --project components/app_wardrobe/host --build-dir "$OUT/$mode" \
        --scenario "components/app_wardrobe/host/scenario_$mode.json" > "$OUT/$mode.log" 2>&1 ||
        { tail -20 "$OUT/$mode.log"; exit 1; }
done
echo "simulator checks: OK (screenshots under $OUT)"
