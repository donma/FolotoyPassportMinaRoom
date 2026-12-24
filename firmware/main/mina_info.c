#include "mina_info.h"
#include "mina_info_labels.h"
#include <stdio.h>
#include <string.h>

// Five-column digits, drawn beside the Chinese labels.
static const uint8_t digits[14][7] = {
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14},{0,0,4,0,4,0,0},{0,0,0,31,0,0,0},
    {0,0,9,22,0,0,0},{14,17,16,16,16,17,14}
};
static int glyph(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c == ':') return 10;
    if (c == '-') return 11;
    if (c == '~') return 12;
    if (c == 'C') return 13;
    return -1;
}
static void add_number(uint8_t bitmap[600], const char *text) {
    unsigned left = 110;
    for (unsigned i = 0; text[i] && left + 10 <= 200; ++i, left += 12) {
        int g = glyph(text[i]);
        if (g < 0) continue;
        for (unsigned y = 0; y < 14; ++y)
            for (unsigned x = 0; x < 10; ++x)
                if (digits[g][y / 2] & (1u << (4 - x / 2))) {
                    unsigned px = left + x, py = 5 + y;
                    bitmap[py * 25 + px / 8] |= 0x80u >> (px % 8);
                }
    }
}
void mina_info_time(uint8_t bitmap[600], int hour, int minute) {
    char text[8];
    memcpy(bitmap, mina_info_labels[0], 600);
    if (hour < 0 || hour > 23 || minute < 0 || minute > 59) return;
    snprintf(text, sizeof(text), "%02d:%02d", hour, minute);
    add_number(bitmap, text);
}
bool mina_info_weather(uint8_t bitmap[600], const mina_forecast_t *f) {
    if (!f || f->code < 0 || f->code > 99 || f->low < -50 || f->high > 60 || f->low > f->high) return false;
    int label = 8, c = f->code;
    if (c <= 1) label = 1;
    else if (c == 2) label = 2;
    else if (c == 3) label = 3;
    else if (c == 45 || c == 48) label = 4;
    else if ((c >= 51 && c <= 67) || (c >= 80 && c <= 82)) label = 5;
    else if ((c >= 71 && c <= 77) || c == 85 || c == 86) label = 6;
    else if (c >= 95) label = 7;
    memcpy(bitmap, mina_info_labels[label], 600);
    char text[20];
    snprintf(text, sizeof(text), "%d~%dC", f->low, f->high);
    add_number(bitmap, text);
    return true;
}
