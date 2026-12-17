cmake_minimum_required(VERSION 3.16)
set(SEEED ${CMAKE_CURRENT_LIST_DIR}/third_party/SenseCAP_Indicator_ESP32)
if(NOT EXISTS ${SEEED}/components/bsp)
    message(FATAL_ERROR "Seeed board support is missing. Run `make setup` first.")
endif()
if(NOT EXISTS ${CMAKE_CURRENT_LIST_DIR}/config.h)
    message(FATAL_ERROR "firmware/config.h is missing. Copy config.example.h to config.h and fill it in.")
endif()
set(EXTRA_COMPONENT_DIRS ${SEEED}/components)
set(EXCLUDE_COMPONENTS LoRaWAN liblorahub radio_drivers smtc_ral)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ai_usage_display)

# LVGL allocates from PSRAM so WiFi and TLS keep the internal memory.
idf_component_get_property(lvgl_lib lvgl COMPONENT_LIB)
target_compile_definitions(${lvgl_lib} PRIVATE
    LV_MEM_CUSTOM_ALLOC=lv_psram_malloc LV_MEM_CUSTOM_FREE=lv_psram_free LV_MEM_CUSTOM_REALLOC=lv_psram_realloc)
target_include_directories(${lvgl_lib} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/main)
target_sources(${lvgl_lib} PRIVATE ${CMAKE_CURRENT_LIST_DIR}/main/lv_mem_psram.c)

# Seeed's code is written for builds with warnings off.
foreach(name bsp bus i2c_devices iot_button lvgl lora)
    idf_component_get_property(lib ${name} COMPONENT_LIB)
    if(lib)
        target_compile_options(${lib} PRIVATE -w)
    endif()
endforeach()
