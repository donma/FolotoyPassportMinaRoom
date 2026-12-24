#pragma once
#include <stdbool.h>
#include <stdint.h>

#define MINA_IDLE_SLEEP_US (180LL * 1000000LL)
#define MINA_STANDBY_BACKLIGHT 1

static inline bool mina_idle_expired(int64_t now, int64_t last_activity) {
    return now >= last_activity && now - last_activity >= MINA_IDLE_SLEEP_US;
}

static inline bool mina_accept_wake(bool is_ok, int64_t held_us, int64_t long_us) {
    return is_ok && held_us >= 0 && held_us < long_us;
}
