idf_component_register(SRCS "app_main.c" "wifi.c" "ota_server.c" "health.c" "led.c"
                       INCLUDE_DIRS "."
                       REQUIRES app_update esp_app_format esp_wifi esp_netif esp_event nvs_flash
                                esp_http_server esp_timer ota_rules)
