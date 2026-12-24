idf_component_register(
    SRCS "main.c" "mina_display.c" "mina_music.c" "mina_jpeg/tjpgd.c"
         "mina_settings.c" "mina_config_validation.c" "mina_info.c" "mina_weather.c" "mina_standby.c"
    INCLUDE_DIRS "." "mina_jpeg"
    REQUIRES bsp esp_lcd esp_timer esp_hw_support nvs_flash esp_wifi esp_netif esp_event esp_http_server json lwip
    EMBED_FILES "mina.pack"
    EMBED_TXTFILES "mina_setup.html"
)
