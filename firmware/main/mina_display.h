#pragma once

#include <stdbool.h>
#include <stdint.h>

// Frame 0 contains the room controls, frame 1 is the clean still,
// and the remaining frames are silent animation samples.
bool mina_display_init(void);
bool mina_display_frame(unsigned room, unsigned frame);
void mina_display_greeting(unsigned greeting);
void mina_display_message(const uint8_t bitmap[600], bool weather);
void mina_display_battery(int percent);
// The bitmap is a packed, MSB-first 112 x 24 greeting.
void mina_display_name_bitmap(const uint8_t *bitmap);
void mina_display_setup(bool active, bool ready);
