idf_component_register(
    SRCS "src/bsp_display.c" "src/bsp_button.c" "src/bsp_i2c.c" "src/bsp_audio.c" "src/bsp_es8311_sleep_check.c" "src/bsp_battery.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_gpio esp_driver_spi esp_driver_ledc esp_driver_i2c esp_driver_i2s esp_lcd esp_adc button esp_codec_dev
    PRIV_REQUIRES esp_timer
)
