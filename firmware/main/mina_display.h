#pragma once

#include <stdbool.h>

// Frames 0 and 1 are stills; later frames are animation samples.
// The greeting overlays are added when each frame is rendered.
bool mina_display_init(void);
bool mina_display_frame(unsigned room, unsigned frame);
void mina_display_greeting(unsigned greeting);
