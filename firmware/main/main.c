#include "mina_display.h"
#include "mina_music.h"
#include "mina_records.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_battery.h"
#include "bsp_i2c.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <stdbool.h>
#include <stdint.h>

static const char *TAG = "mina";
static QueueHandle_t s_keys;

typedef struct { bsp_btn_t key; bsp_btn_ev_t event; } key_event_t;
enum { BATTERY_EVENT = 3 };

static void battery_task(void *arg)
{
    (void)arg;
    int previous = -2;
    for (;;) {
        int value = -1;
        if (bsp_battery_init() == ESP_OK) value = bsp_battery_soc();
        if (value != previous) {
            key_event_t event = { (bsp_btn_t)BATTERY_EVENT, (bsp_btn_ev_t)(value + 1) };
            if (xQueueSend(s_keys, &event, 0) == pdTRUE) previous = value;
            ESP_LOGI(TAG, "Battery %d%%", value);
        }
        vTaskDelay(pdMS_TO_TICKS(30000));
    }
}

static void on_key(bsp_btn_t key, bsp_btn_ev_t event, void *user)
{
    (void)user;
    if (event != BSP_BTN_CLICK && event != BSP_BTN_DOUBLE) return;
    key_event_t e = {key, event};
    xQueueSend(s_keys, &e, 0);
}

void app_main(void)
{
    unsigned room = esp_random() % MINA_ROOMS;
    if (!mina_display_init()) {
        ESP_LOGE(TAG, "Display initialization failed");
        return;
    }
    s_keys = xQueueCreate(12, sizeof(key_event_t));
    if (!s_keys || bsp_button_init(on_key, NULL) != ESP_OK) {
        ESP_LOGE(TAG, "Button initialization failed");
        return;
    }
    // Keep the backlight off until the first frame has been transferred.
    mina_display_greeting(esp_random());
    if (!mina_display_frame(room, 0)) return;
    bsp_display_backlight(85);
    if (bsp_i2c_init() == ESP_OK && xTaskCreate(battery_task, "battery", 4096, NULL, 3, NULL) != pdPASS)
        ESP_LOGW(TAG, "Battery task creation failed");
    if (!mina_music_start_task()) ESP_LOGE(TAG, "Music task creation failed");
    ESP_LOGI(TAG, "Mina Room ready, room %u/%u", room + 1, (unsigned)MINA_ROOMS);
    int64_t now = esp_timer_get_time();
    int64_t next = now + 3000000;
    int frame = 0;
    bool playing = false;
    int64_t animation_started = 0;
    while (true) {
        key_event_t e;
        if (xQueueReceive(s_keys, &e, pdMS_TO_TICKS(20)) == pdTRUE) {
            if ((int)e.key == BATTERY_EVENT) {
                mina_display_battery((int)e.event - 1);
                if (!playing) mina_display_frame(room, frame);
            } else if (e.key == BSP_BTN_DOWN) {
                room = (room + 1 + esp_random() % (MINA_ROOMS - 1)) % MINA_ROOMS;
                playing = true;
                mina_display_greeting(esp_random());
                frame = 2;
                animation_started = esp_timer_get_time();
                next = esp_timer_get_time() + 200000;
                mina_display_frame(room, frame);
            } else if (e.key == BSP_BTN_UP) {
                mina_music_toggle();
            }
        }
        now = esp_timer_get_time();
        if (playing && now >= next) {
            if (frame < mina_frame_counts[room] + 1) {
                ++frame;
                mina_display_frame(room, frame);
                next += 200000;
            } else {
                playing = false; // Hold the final frame until the next input.
                ESP_LOGI(TAG, "Animation %u frames in %lld ms", (unsigned)mina_frame_counts[room], (esp_timer_get_time() - animation_started) / 1000);
            }
        } else if (!playing && frame == 0 && now >= next) {
            frame = 1;
            mina_display_frame(room, 1);
        }
    }
}
