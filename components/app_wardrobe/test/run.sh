#!/bin/sh
# Host unit checks. Needs cJSON fetched by idf.py reconfigure.
set -e
cd "$(dirname "$0")/.."
CJSON=../../managed_components/espressif__cjson/cJSON
mkdir -p ../../build-sim
cc -std=c11 -Wall -Wextra -Werror -Wno-deprecated-declarations -fsanitize=address,undefined -Iinclude -I"$CJSON" \
    test/test_model.c wardrobe_model.c "$CJSON/cJSON.c" -o ../../build-sim/test_model
../../build-sim/test_model
