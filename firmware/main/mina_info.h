#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char date[11];
    int code, low, high;
} mina_forecast_t;

void mina_info_time(uint8_t bitmap[600], int hour, int minute);
bool mina_info_weather(uint8_t bitmap[600], const mina_forecast_t *forecast);
