#include "mina_config_validation.h"
#include <stddef.h>
#include <string.h>

bool mina_valid_name(const char *name) {
    if (!name) return false;
    const unsigned char *p = (const unsigned char *)name;
    unsigned count = 0;
    while (*p) {
        unsigned value, n, minimum;
        if (*p < 0x80) { value = *p++; n = 0; minimum = 0; }
        else if ((*p & 0xe0) == 0xc0) { value = *p++ & 0x1f; n = 1; minimum = 0x80; }
        else if ((*p & 0xf0) == 0xe0) { value = *p++ & 0x0f; n = 2; minimum = 0x800; }
        else if ((*p & 0xf8) == 0xf0) { value = *p++ & 7; n = 3; minimum = 0x10000; }
        else return false;
        while (n--) {
            if ((*p & 0xc0) != 0x80) return false;
            value = (value << 6) | (*p++ & 0x3f);
        }
        if (value < minimum || value > 0x10ffff || (value >= 0xd800 && value <= 0xdfff) ||
            value < 0x20 || value == 0x7f || ++count > 6) return false;
    }
    return count > 0;
}

bool mina_valid_wifi(const char *ssid, const char *password) {
    if (!ssid || !password) return false;
    size_t s = strlen(ssid), p = strlen(password);
    return s <= 32 && p <= 63 && (s ? (p == 0 || p >= 8) : p == 0);
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}
bool mina_decode_bitmap(const char *hex, uint8_t bitmap[336]) {
    if (!hex || !bitmap || strlen(hex) != 672) return false;
    bool ink = false;
    for (unsigned i = 0; i < 336; ++i) {
        int hi = hex_value(hex[i * 2]), lo = hex_value(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        bitmap[i] = (hi << 4) | lo;
        ink |= bitmap[i] != 0;
    }
    return ink;
}
