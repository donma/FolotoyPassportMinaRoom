#pragma once

#include <stdbool.h>

// Frame 0 contains the room controls, frame 1 is the clean still,
// and the remaining frames are silent animation samples.
bool mina_display_init(void);
bool mina_display_frame(unsigned room, unsigned frame);
void mina_display_greeting(unsigned greeting);
void mina_display_battery(int percent);
