#include "mina_display.h"
#include "mina_music.h"
#include "mina_records.h"
#include "mina_settings.h"
#include "mina_standby.h"
#include "mina_power_policy.h"
#include "mina_info.h"
#include "key_guard.h"
#include "bsp_button.h"
#include "bsp_pins.h"
#include "bsp_display.h"
#include "bsp_battery.h"
#include "bsp_i2c.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "esp_random.h"
#include "esp_sleep.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include <stdbool.h>
#include <stdint.h>
#include <time.h>

static const char *TAG = "mina";
static QueueHandle_t s_keys;
static unsigned s_message_mode;
static uint8_t s_message[600];

static bool update_information(void)
{
    if (s_message_mode == 1 && mina_settings_time_ready()) {
        time_t now = time(NULL);
        struct tm local;
        if (localtime_r(&now, &local)) {
            mina_info_time(s_message, local.tm_hour, local.tm_min);
            mina_display_message(s_message, false);
            return true;
        }
    } else if (s_message_mode == 2) {
        mina_forecast_t f;
        if (mina_settings_forecast(&f) && mina_info_weather(s_message, &f)) {
            mina_display_message(s_message, true);
            return true;
        }
    }
    return false;
}
static void choose_message(void)
{
    unsigned choice = esp_random() % 4;
    s_message_mode = choice == 0 ? 1 : choice == 1 ? 2 : 0;
    if (!update_information()) {
        s_message_mode = 0;
        mina_display_greeting(esp_random());
    }
}
static key_guard_t s_key_guard;
static volatile bool s_input_ready;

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
    // A wake-up press must be released before it can trigger an action.
    if (key_guard_consume(&s_key_guard, event == BSP_BTN_RELEASE, esp_timer_get_time())) return;
    if (!s_input_ready || !s_keys) return;
    if (event != BSP_BTN_PRESS && event != BSP_BTN_CLICK && event != BSP_BTN_DOUBLE &&
        event != BSP_BTN_LONG) return;
    key_event_t e = {key, event};
    xQueueSend(s_keys, &e, 0);
}

void app_main(void)
{
    if (esp_sleep_get_wakeup_causes() & (1u << ESP_SLEEP_WAKEUP_GPIO))
        key_guard_arm(&s_key_guard, esp_timer_get_time(), 10000000);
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
    if (s_key_guard.armed)
        key_guard_sync_released(&s_key_guard, bsp_button_read_mv() >= BSP_BTN_MV_RELEASED_MIN);
    // Keep the backlight off until the first frame has been transferred.
    uint8_t bitmap[336];
    bool has_name = false;
    mina_settings_init(bitmap, &has_name);
    if (has_name) mina_display_name_bitmap(bitmap);
    choose_message();
    if (!mina_display_frame(room, 0)) return;
    bsp_display_backlight(68);
    if (bsp_i2c_init() == ESP_OK && xTaskCreate(battery_task, "battery", 4096, NULL, 3, NULL) != pdPASS)
        ESP_LOGW(TAG, "Battery task creation failed");
    if (!mina_music_start_task()) ESP_LOGE(TAG, "Music task creation failed");
    s_input_ready = true;
    ESP_LOGI(TAG, "Mina Room ready, room %u/%u", room + 1, (unsigned)MINA_ROOMS);
    int64_t now = esp_timer_get_time();
    int64_t last_activity = now;
    int64_t next = now + 3000000;
    int64_t next_message = now + 20000000;
    int64_t next_info_check = now;
    time_t last_minute = 0;
    int frame = 0;
    bool playing = false;
    bool setup = false, setup_failed = false;
    bool standby_pending = false;
    int64_t saved_at = 0, failed_at = 0;
    int64_t animation_started = 0;
    while (true) {
        key_event_t e;
        if (xQueueReceive(s_keys, &e, pdMS_TO_TICKS(20)) == pdTRUE) {
            if ((int)e.key == BATTERY_EVENT) {
                mina_display_battery((int)e.event - 1);
                if (!playing) mina_display_frame(room, frame);
            } else if (e.event == BSP_BTN_PRESS) {
                last_activity = esp_timer_get_time();
                standby_pending = false;
            } else if (e.key == BSP_BTN_OK && e.event == BSP_BTN_CLICK) {
                last_activity = esp_timer_get_time();
                if (setup) {
                    if (!setup_failed) mina_settings_stop();
                    if (!setup_failed && mina_settings_saved()) {
                        mina_settings_get_bitmap(bitmap);
                        mina_display_name_bitmap(bitmap);
                    }
                    setup = setup_failed = false;
                    saved_at = 0;
                    mina_display_setup(false, false);
                    mina_display_frame(room, frame);
                } else {
                    standby_pending = true;
                }
            } else if (e.key == BSP_BTN_OK && e.event == BSP_BTN_LONG) {
                last_activity = esp_timer_get_time();
                if (!setup) {
                    playing = false;
                    setup = true;
                    setup_failed = !mina_settings_start();
                    if (setup_failed) failed_at = esp_timer_get_time();
                    mina_display_setup(true, !setup_failed);
                    mina_display_frame(room, frame);
                }
            } else if (!setup && e.key == BSP_BTN_DOWN && e.event == BSP_BTN_CLICK) {
                last_activity = esp_timer_get_time();
                room = (room + 1 + esp_random() % (MINA_ROOMS - 1)) % MINA_ROOMS;
                playing = true;
                choose_message();
                next_message = esp_timer_get_time() + 20000000;
                frame = 2;
                animation_started = esp_timer_get_time();
                next = esp_timer_get_time() + 200000;
                mina_display_frame(room, frame);
            } else if (!setup && e.key == BSP_BTN_UP && e.event == BSP_BTN_CLICK) {
                last_activity = esp_timer_get_time();
                mina_music_toggle();
            }
        }
        now = esp_timer_get_time();
        if (setup && !setup_failed && mina_settings_saved()) {
            if (!saved_at) saved_at = now;
            if (now - saved_at >= 800000) {
                mina_settings_stop();
                mina_settings_get_bitmap(bitmap);
                mina_display_name_bitmap(bitmap);
                mina_display_setup(false, false);
                setup = false;
                saved_at = 0;
                last_activity = now;
                mina_display_frame(room, frame);
            }
        }
        if (setup_failed && now - failed_at >= 3000000) {
            setup = setup_failed = false;
            mina_display_setup(false, false);
            mina_display_frame(room, frame);
            last_activity = now;
        }
        mina_settings_poll();
        if (setup) continue;
        if (mina_idle_expired(now, last_activity)) standby_pending = true;
        if (standby_pending && mina_settings_suspend()) {
            standby_pending = false;
            if (mina_music_suspend()) {
                playing = false;
                s_input_ready = false;
                xQueueReset(s_keys);
                bsp_display_backlight(MINA_STANDBY_BACKLIGHT);
                esp_err_t backlight = bsp_display_backlight_keep_alive();
                bool woke = false;
                if (backlight == ESP_OK) {
                    woke = mina_standby_wait(on_key, NULL);
                } else {
                    ESP_LOGW(TAG, "Standby backlight setup failed: %s", esp_err_to_name(backlight));
                }
                bsp_display_backlight(68);
                mina_music_resume();
                s_input_ready = true;
                ESP_LOGI(TAG, "Standby %s", woke ? "resumed" : "unavailable");
            } else {
                ESP_LOGW(TAG, "Standby audio preparation failed");
            }
            mina_settings_resume();
            now = esp_timer_get_time();
            last_activity = now;
            next_message = now + 20000000;
            next_info_check = now;
            continue;
        }
        if (s_message_mode && now >= next_info_check) {
            next_info_check = now + 1000000;
            time_t minute = time(NULL) / 60;
            bool changed = s_message_mode == 1 && minute != last_minute;
            last_minute = minute;
            if (!update_information()) {
                s_message_mode = 0;
                mina_display_greeting(esp_random());
                changed = true;
            }
            if (changed && !playing) mina_display_frame(room, frame);
        }
        if (!playing && now >= next_message) {
            choose_message();
            next_message = now + 20000000;
            mina_display_frame(room, frame);
        }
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
