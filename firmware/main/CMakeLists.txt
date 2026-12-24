idf_component_register(
    SRCS "main.c" "mina_display.c" "mina_music.c" "mina_jpeg/tjpgd.c"
    INCLUDE_DIRS "." "mina_jpeg"
    REQUIRES bsp esp_lcd esp_timer nvs_flash
    EMBED_FILES "mina.pack"
)
