#include "mina_info.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void) {
    uint8_t a[600], b[600];
    mina_info_time(a, 14, 32);
    mina_info_time(b, 14, 33);
    assert(memcmp(a, b, sizeof(a)) != 0);
    mina_forecast_t f = { .date = "2026-12-25", .code = 61, .low = 12, .high = 20 };
    assert(mina_info_weather(a, &f));
    f.code = 0;
    assert(mina_info_weather(b, &f) && memcmp(a, b, sizeof(a)) != 0);
    f.low = 30;
    assert(!mina_info_weather(a, &f));
    f.low = -51;
    assert(!mina_info_weather(a, &f));
    assert(!mina_info_weather(a, NULL));
    puts("Mina information rendering tests passed");
    return 0;
}
