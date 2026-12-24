#include "mina_display.h"
#include "mina_records.h"
#include "mina_greetings.h"
#include "bsp_display.h"
#include "bsp_pins.h"
#include "tjpgd.h"
#include "esp_attr.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

extern const uint8_t mina_pack_start[] asm("_binary_mina_pack_start");
extern const uint8_t mina_pack_end[] asm("_binary_mina_pack_end");
static const char *TAG = "mina_display";

// JPEGs are baseline 4:2:0, so an MCU row is 16 pixels high.
// One DMA buffer is reused only after the panel signals completion.
static DMA_ATTR uint8_t s_band[BSP_LCD_W * 16 * 2] __attribute__((aligned(4)));
static uint8_t s_jpeg_pool[6144] __attribute__((aligned(4)));
static SemaphoreHandle_t s_done;
static unsigned s_greeting;
static int s_battery = -1;
void mina_display_greeting(unsigned greeting) { s_greeting = greeting % MINA_GREETINGS; }
void mina_display_battery(int percent) { s_battery = percent >= 0 && percent <= 100 ? percent : -1; }

// 3x5 bitmap digits, a percent sign, and an unavailable indicator.
static const uint16_t s_digits[] = {
    0x7b6f, 0x2492, 0x73e7, 0x73cf, 0x5bc9,
    0x79cf, 0x79ef, 0x7249, 0x7bef, 0x7bcf,
    0x5295, 0x01c0
};

static bool battery_pixel(unsigned x, unsigned y) {
    if (x >= 179 && x <= 189 && y >= 18 && y <= 26) {
        if (x == 179 || x == 189 || y == 18 || y == 26) return true;
        return s_battery >= 0 && x - 180u < (unsigned)s_battery * 8u / 100u;
    }
    if (x == 190 && y >= 21 && y <= 23) return true;
    if (x < 194 || x >= 226 || y < 17 || y >= 27) return false;
    unsigned column = (x - 194) / 8, dx = ((x - 194) % 8) / 2, dy = (y - 17) / 2;
    if (dx >= 3 || (x - 194) % 8 >= 6) return false;
    unsigned glyph = 11;
    if (s_battery >= 0) {
        if (column == 3) glyph = 10;
        else if (column == 0) { if (s_battery < 100) return false; glyph = 1; }
        else if (column == 1) { if (s_battery < 10) return false; glyph = ((unsigned)s_battery / 10) % 10; }
        else glyph = (unsigned)s_battery % 10;
    } else if (column == 0 || column == 3) return false;
    return (s_digits[glyph] & (1u << (14 - (dy * 3 + dx)))) != 0;
}

typedef struct {
    const uint8_t *data;
    size_t size;
    size_t pos;
} input_t;

static bool transfer_done(esp_lcd_panel_io_handle_t io,
                          esp_lcd_panel_io_event_data_t *event, void *user)
{
    (void)io;
    (void)event;
    (void)user;
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(s_done, &wake);
    return wake == pdTRUE;
}

static size_t read_jpeg(JDEC *jd, uint8_t *buffer, size_t count)
{
    input_t *in = jd->device;
    if (count > in->size - in->pos) count = in->size - in->pos;
    if (buffer && count) memcpy(buffer, in->data + in->pos, count);
    in->pos += count;
    return count;
}

static int draw_mcu(JDEC *jd, void *bitmap, JRECT *rect)
{
    (void)jd;
    const uint8_t *src = bitmap; // TJpgDec R0.03 outputs B, G, R.
    const unsigned width = rect->right - rect->left + 1;
    const unsigned height = rect->bottom - rect->top + 1;
    if (rect->right >= BSP_LCD_W || rect->bottom >= BSP_LCD_H || height > 16) return 0;
    for (unsigned y = 0; y < height; ++y) {
        uint8_t *dst = s_band + (y * BSP_LCD_W + rect->left) * 2;
        for (unsigned x = 0; x < width; ++x, src += 3, dst += 2) {
            uint16_t px = ((src[2] & 0xf8u) << 8) | ((src[1] & 0xfcu) << 3) | (src[0] >> 3);
            dst[0] = (uint8_t)(px >> 8);
            dst[1] = (uint8_t)px;
        }
    }
    if (rect->right == BSP_LCD_W - 1) {
        for (unsigned y = 0; y < height; ++y) {
            unsigned screen_y = rect->top + y;
            if (screen_y >= 12 && screen_y < 32) {
                for (unsigned x = 175; x < 229; ++x) {
                    bool edge = screen_y == 12 || screen_y == 31 || x == 175 || x == 228;
                    uint16_t color = battery_pixel(x, screen_y) ? 0xff3a : edge ? 0x8c51 : 0x18c3;
                    unsigned pos = (y * BSP_LCD_W + x) * 2;
                    s_band[pos] = color >> 8;
                    s_band[pos + 1] = color;
                }
            }
            bool top = screen_y >= 12 && screen_y < 44;
            bool bottom = screen_y >= 264 && screen_y < 304;
            if (!top && !bottom) continue;
            unsigned right = top ? 132 : 228;
            for (unsigned x = 12; x < right; ++x) {
                bool edge = screen_y == (top ? 12 : 264) || screen_y == (top ? 43 : 303) || x == 12 || x == right - 1;
                bool ink = false;
                if (top && screen_y >= 16 && screen_y < 40 && x >= 16 && x < 128) {
                    unsigned pos = (screen_y - 16) * 14 + (x - 16) / 8;
                    ink = (mina_welcome[pos] & (0x80u >> ((x - 16) % 8))) != 0;
                } else if (bottom && screen_y >= 272 && screen_y < 296 && x >= 20 && x < 220) {
                    unsigned pos = (screen_y - 272) * 25 + (x - 20) / 8;
                    ink = (mina_greetings[s_greeting][pos] & (0x80u >> ((x - 20) % 8))) != 0;
                }
                uint16_t color = ink ? 0xff3a : edge ? 0xccad : 0x18c3;
                unsigned pos = (y * BSP_LCD_W + x) * 2;
                s_band[pos] = color >> 8;
                s_band[pos + 1] = color;
            }
        }
        esp_err_t err = esp_lcd_panel_draw_bitmap(bsp_display_panel(), 0, rect->top,
                                                  BSP_LCD_W, rect->bottom + 1, s_band);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Panel transfer failed: %s", esp_err_to_name(err));
            return 0;
        }
        // Reusing this DMA buffer after a timeout could corrupt a live transfer.
        if (xSemaphoreTake(s_done, pdMS_TO_TICKS(2000)) != pdTRUE) {
            ESP_LOGE(TAG, "Panel transfer timed out");
            abort();
        }
    }
    return 1;
}

bool mina_display_init(void)
{
    if (bsp_display_init() != ESP_OK) return false;
    s_done = xSemaphoreCreateBinary();
    if (!s_done) return false;
    const esp_lcd_panel_io_callbacks_t callbacks = { .on_color_trans_done = transfer_done };
    if (esp_lcd_panel_io_register_event_callbacks(bsp_display_io(), &callbacks, NULL) != ESP_OK) {
        vSemaphoreDelete(s_done);
        s_done = NULL;
        return false;
    }
    return true;
}

bool mina_display_frame(unsigned room, unsigned frame)
{
    if (!s_done || room >= MINA_ROOMS || frame >= MINA_FRAMES + 2) return false;
    const mina_record_t r = mina_records[room][frame];
    const size_t pack_size = (size_t)(mina_pack_end - mina_pack_start);
    if (r.offset > pack_size || r.length > pack_size - r.offset) return false;
    input_t input = { .data = mina_pack_start + r.offset, .size = r.length, .pos = 0 };
    JDEC decoder;
    memset(&decoder, 0, sizeof(decoder));
    JRESULT result = jd_prepare(&decoder, read_jpeg, s_jpeg_pool, sizeof(s_jpeg_pool), &input);
    if (result != JDR_OK || decoder.width != BSP_LCD_W || decoder.height != BSP_LCD_H ||
        decoder.msy > 2 || decoder.msx > 2) {
        ESP_LOGE(TAG, "Invalid JPEG room=%u frame=%u result=%d", room, frame, result);
        return false;
    }
    result = jd_decomp(&decoder, draw_mcu, 0);
    if (result != JDR_OK) ESP_LOGE(TAG, "JPEG decode failed: %d", result);
    return result == JDR_OK;
}
