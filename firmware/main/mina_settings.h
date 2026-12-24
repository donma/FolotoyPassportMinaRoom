#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "mina_info.h"

// Called from the application task. Network work never runs in button callbacks.
void mina_settings_init(uint8_t greeting_bitmap[336], bool *has_greeting);
bool mina_settings_start(void);
void mina_settings_stop(void);
bool mina_settings_saved(void);
void mina_settings_get_bitmap(uint8_t bitmap[336]);
void mina_settings_poll(void);
bool mina_settings_suspend(void);
void mina_settings_resume(void);
bool mina_settings_time_ready(void);
bool mina_settings_forecast(mina_forecast_t *forecast);
