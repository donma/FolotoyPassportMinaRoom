#include "mina_standby.h"
#include "mina_power_policy.h"
#include "bsp_pins.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_sleep.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "mina_standby";
static const unsigned windows[BSP_BTN_COUNT][2] = BSP_BTN_MV_TABLE;

static bool restore_buttons(bsp_btn_cb_t callback, void *user) {
    gpio_num_t pin = (gpio_num_t)BSP_BTN_GPIO;
    gpio_wakeup_disable(pin);
    esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_GPIO);
    gpio_set_pull_mode(pin, GPIO_FLOATING);
    for (unsigned attempt = 0; attempt < 3; ++attempt) {
        if (bsp_button_init(callback, user) == ESP_OK) return true;
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    // A device without working buttons cannot be controlled. Reboot to retry
    // normal initialization, keeping NVS intact.
    ESP_LOGE(TAG, "Button restore failed; restarting");
    esp_restart();
    return false;
}

static bool read_wake_press(int64_t started) {
    int64_t stable_since = 0, last_pressed = started;
    int candidate = -1, confirmed = -1;
    for (;;) {
        int64_t now = esp_timer_get_time();
        int mv = bsp_button_read_mv();
        int key = -1;
        if (mv >= 0) {
            for (unsigned i = 0; i < BSP_BTN_COUNT; ++i) {
                if ((unsigned)mv >= windows[i][0] && (unsigned)mv < windows[i][1]) {
                    key = (int)i;
                    break;
                }
            }
        }
        // -2 is a released key. Invalid ADC samples cannot confirm release.
        if (key < 0 && mv >= BSP_BTN_MV_RELEASED_MIN) key = -2;
        if (key != candidate) { candidate = key; stable_since = now; }
        if (key >= 0) {
            last_pressed = now;
            if (confirmed < 0 && now - stable_since >= BSP_BTN_CONFIRM_MS * 1000LL)
                confirmed = key;
        }
        if (key == -2 && now - stable_since >= BSP_BTN_HOLD_MS * 1000LL) break;
        if (now - started > 10000000LL) return false;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    return mina_accept_wake(confirmed == BSP_BTN_OK, last_pressed - started,
                            BSP_BTN_LONG_PRESS_MS * 1000LL);
}

bool mina_standby_wait(bsp_btn_cb_t callback, void *user) {
    gpio_num_t pin = (gpio_num_t)BSP_BTN_GPIO;
    for (;;) {
        int level = 0;
        esp_err_t err = bsp_button_prepare_light_sleep(&level);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Button handoff failed: %s", esp_err_to_name(err));
            restore_buttons(callback, user);
            return false;
        }
        // A held key would wake the chip immediately. Wait for release first.
        unsigned high_samples = 0;
        for (unsigned i = 0; i < 200 && high_samples < 12; ++i) {
            high_samples = gpio_get_level(pin) ? high_samples + 1 : 0;
            vTaskDelay(pdMS_TO_TICKS(10));
        }
        if (high_samples < 12) { restore_buttons(callback, user); return false; }
        err = gpio_wakeup_enable(pin, GPIO_INTR_LOW_LEVEL);
        if (err == ESP_OK) err = esp_sleep_enable_gpio_wakeup();
        if (err == ESP_OK) err = esp_light_sleep_start();
        int64_t started = esp_timer_get_time();
        bool gpio_wake = err == ESP_OK && esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_GPIO;
        if (!restore_buttons(callback, user)) return false;
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Light sleep failed: %s", esp_err_to_name(err));
            return false;
        }
        // Other keys wake the chip electrically, but do not leave standby.
        if (gpio_wake && read_wake_press(started)) {
            // Let the button component finish its release/click processing while
            // application input is still disabled.
            vTaskDelay(pdMS_TO_TICKS(BSP_BTN_HOLD_MS + BSP_BTN_SHORT_PRESS_MS + 50));
            return true;
        }
    }
}
