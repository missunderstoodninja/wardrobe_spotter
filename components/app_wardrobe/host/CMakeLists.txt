cmake_minimum_required(VERSION 3.20)
project(wardrobe_backend LANGUAGES C)

set(PROJECT_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../..")
if(NOT ESP_GSP_COMPONENT_DIR)
    set(ESP_GSP_COMPONENT_DIR "${PROJECT_ROOT}/managed_components/espressif__esp-gsp")
endif()
set(CJSON_DIR "${PROJECT_ROOT}/managed_components/espressif__cjson/cJSON")
if(NOT EXISTS "${ESP_GSP_COMPONENT_DIR}/tools/sim_bridge/CMakeLists.txt" OR
   NOT EXISTS "${CJSON_DIR}/cJSON.c")
    message(FATAL_ERROR "Run idf.py reconfigure first to fetch esp-gsp and cjson")
endif()

add_subdirectory("${ESP_GSP_COMPONENT_DIR}/tools/sim_bridge" sim_bridge)
gsp_add_backend(wardrobe_backend
    SOURCES ../app_wardrobe.c ../wardrobe_model.c "${CJSON_DIR}/cJSON.c" platform_pc.c
    INCLUDE_DIRECTORIES ../include "${CJSON_DIR}"
    SCENES ../ui/main.json)
