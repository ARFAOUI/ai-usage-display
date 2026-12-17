idf_component_register(
    SRCS "main.c" "net.c" "plans.c" "usage.c" "link.c" "ui.c" "ui_settings.c" "icons.c" "lv_port.c"
         "fonts/font_name.c" "fonts/font_percent.c" "fonts/font_reset.c" "fonts/font_footer.c" "fonts/font_text.c"
    INCLUDE_DIRS "." ".."
    REQUIRES bsp lvgl json nvs_flash esp_wifi esp_netif esp_event esp_http_client esp-tls mbedtls esp_timer driver lwip)
set_source_files_properties(lv_port.c PROPERTIES COMPILE_OPTIONS "-w")
