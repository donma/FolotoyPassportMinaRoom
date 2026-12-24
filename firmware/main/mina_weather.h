#pragma once
#include "mina_info.h"

#define MINA_CITY_COUNT 22
// Network call blocks and must run in a worker task.
bool mina_weather_fetch(unsigned city, mina_forecast_t *forecast);
bool mina_weather_parse(const char *json, mina_forecast_t *forecast);
