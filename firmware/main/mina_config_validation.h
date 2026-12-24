#pragma once
#include <stdbool.h>
#include <stdint.h>

bool mina_valid_name(const char *name);
bool mina_valid_wifi(const char *ssid, const char *password);
bool mina_decode_bitmap(const char *hex, uint8_t bitmap[336]);
