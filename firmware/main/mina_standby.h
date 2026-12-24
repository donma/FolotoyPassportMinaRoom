#pragma once
#include <stdbool.h>
#include "bsp_button.h"

// Blocks in light sleep until a short OK press. Returns false on a hardware
// configuration error, with the button driver restored when possible.
bool mina_standby_wait(bsp_btn_cb_t callback, void *user);
