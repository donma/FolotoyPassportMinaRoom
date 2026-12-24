#include "mina_settings.h"
#include "mina_config_validation.h"
#include "mina_weather.h"
#include "esp_event.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cJSON.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>

extern const char setup_html[] asm("_binary_mina_setup_html_start");
static const char *TAG = "mina_settings";
static const char AP_NAME[] = "MINA_ROOM_WIFI";
typedef struct {
    char name[25], ssid[33], password[64];
    uint8_t bitmap[336];
    int32_t offset, city;
    int64_t epoch;
    bool has_bitmap;
} config_t;
static config_t cfg;
static bool storage_ok, network_ready, wifi_initialized, wifi_started;
static bool station, sntp_started;
static volatile bool got_ip, disconnected;
static unsigned retries;
static int64_t station_started, last_poll;
static httpd_handle_t server;
static bool saved;
static bool time_ready, forecast_ready, weather_running;
static bool settings_suspended, resume_station;
static bool weather_done, weather_success;
static mina_forecast_t forecast, weather_result;
static int64_t next_refresh;
#define REFRESH_OK_US (3LL * 60 * 60 * 1000000)
#define REFRESH_FAIL_US (15LL * 60 * 1000000)

static void set_timezone(int32_t minutes) {
    unsigned abs_minutes = minutes < 0 ? -minutes : minutes;
    char tz[24];
    snprintf(tz, sizeof(tz), "UTC%c%02u:%02u", minutes >= 0 ? '-' : '+', abs_minutes / 60, abs_minutes % 60);
    setenv("TZ", tz, 1);
    tzset();
}
static void load_string(nvs_handle_t nvs, const char *key, char *dst, size_t size) {
    size_t len = size;
    if (nvs_get_str(nvs, key, dst, &len) != ESP_OK) dst[0] = 0;
}
static bool store_config(const config_t *c) {
    if (!storage_ok) return false;
    nvs_handle_t nvs;
    if (nvs_open("mina_cfg", NVS_READWRITE, &nvs) != ESP_OK) return false;
    esp_err_t e = nvs_set_str(nvs, "name", c->name);
    if (e == ESP_OK) e = nvs_set_str(nvs, "ssid", c->ssid);
    if (e == ESP_OK) e = nvs_set_str(nvs, "pass", c->password);
    if (e == ESP_OK) e = nvs_set_blob(nvs, "bitmap", c->bitmap, sizeof(c->bitmap));
    if (e == ESP_OK) e = nvs_set_i32(nvs, "offset", c->offset);
    if (e == ESP_OK) e = nvs_set_i32(nvs, "city", c->city);
    if (e == ESP_OK) e = nvs_set_i64(nvs, "epoch", c->epoch);
    if (e == ESP_OK) e = nvs_commit(nvs);
    nvs_close(nvs);
    if (e != ESP_OK) ESP_LOGE(TAG, "Settings write failed: %s", esp_err_to_name(e));
    return e == ESP_OK;
}
static void wifi_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg; (void)data;
    if (!station) return;
    if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        got_ip = true;
        disconnected = false;
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        got_ip = false;
        disconnected = true;
    }
}
static bool init_network(void) {
    if (network_ready) return true;
    esp_err_t e = esp_netif_init();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return false;
    e = esp_event_loop_create_default();
    if (e != ESP_OK && e != ESP_ERR_INVALID_STATE) return false;
    if (!esp_netif_create_default_wifi_ap() || !esp_netif_create_default_wifi_sta()) return false;
    if (esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_event, NULL) != ESP_OK ||
        esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, wifi_event, NULL) != ESP_OK) return false;
    network_ready = true;
    return true;
}
static bool init_wifi(void) {
    if (!init_network()) return false;
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t e = esp_wifi_init(&init);
    if (e != ESP_OK) { ESP_LOGE(TAG, "Wi-Fi init: %s", esp_err_to_name(e)); return false; }
    wifi_initialized = true;
    if (esp_wifi_set_storage(WIFI_STORAGE_RAM) != ESP_OK) return false;
    return true;
}
static void stop_wifi(void) {
    station = false;
    got_ip = disconnected = false;
    if (sntp_started) { esp_sntp_stop(); sntp_started = false; }
    if (wifi_started) { esp_wifi_stop(); wifi_started = false; }
    if (wifi_initialized) { esp_wifi_deinit(); wifi_initialized = false; }
}
static void start_station(void) {
    time_ready = forecast_ready = false;
    if (!cfg.ssid[0]) { next_refresh = 0; return; }
    next_refresh = esp_timer_get_time() + REFRESH_FAIL_US;
    if (!init_wifi()) { stop_wifi(); return; }
    wifi_config_t wc = {0};
    memcpy(wc.sta.ssid, cfg.ssid, strlen(cfg.ssid));
    memcpy(wc.sta.password, cfg.password, strlen(cfg.password));
    wc.sta.threshold.authmode = cfg.password[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    wc.sta.failure_retry_cnt = 0;
    esp_err_t e = esp_wifi_set_mode(WIFI_MODE_STA);
    if (e == ESP_OK) e = esp_wifi_set_config(WIFI_IF_STA, &wc);
    if (e == ESP_OK) e = esp_wifi_start();
    if (e != ESP_OK) { ESP_LOGW(TAG, "Station start: %s", esp_err_to_name(e)); stop_wifi(); return; }
    wifi_started = true;
    station = true;
    retries = 0;
    station_started = esp_timer_get_time();
    if (esp_wifi_connect() != ESP_OK) disconnected = true;
}
static esp_err_t send_error(httpd_req_t *req, const char *status, const char *message) {
    httpd_resp_set_status(req, status);
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    return httpd_resp_sendstr(req, message);
}
static esp_err_t page_get(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_sendstr(req, setup_html);
}
static esp_err_t config_get(httpd_req_t *req) {
    cJSON *obj = cJSON_CreateObject();
    if (!obj) return send_error(req, "500 Internal Server Error", "Memory error");
    cJSON_AddStringToObject(obj, "name", cfg.name);
    cJSON_AddStringToObject(obj, "ssid", cfg.ssid);
    cJSON_AddNumberToObject(obj, "city", cfg.city);
    char *json = cJSON_PrintUnformatted(obj);
    cJSON_Delete(obj);
    if (!json) return send_error(req, "500 Internal Server Error", "Memory error");
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t e = httpd_resp_sendstr(req, json);
    free(json);
    return e;
}
static const char *json_string(cJSON *obj, const char *key) {
    cJSON *v = cJSON_GetObjectItemCaseSensitive(obj, key);
    return cJSON_IsString(v) ? v->valuestring : NULL;
}
static esp_err_t save_post(httpd_req_t *req) {
    char type[64], origin[80];
    if (saved || req->content_len <= 0 || req->content_len > 2048 ||
        httpd_req_get_hdr_value_str(req, "Content-Type", type, sizeof(type)) != ESP_OK ||
        strncmp(type, "application/json", 16) != 0)
        return send_error(req, "400 Bad Request", "Invalid request");
    if (httpd_req_get_hdr_value_len(req, "Origin") &&
        (httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) != ESP_OK ||
         strcmp(origin, "http://192.168.4.1") != 0))
        return send_error(req, "403 Forbidden", "Invalid origin");
    char *body = malloc(req->content_len + 1);
    if (!body) return send_error(req, "500 Internal Server Error", "Memory error");
    int received = 0;
    while (received < req->content_len) {
        int n = httpd_req_recv(req, body + received, req->content_len - received);
        if (n <= 0) { free(body); return send_error(req, "400 Bad Request", "Incomplete request"); }
        received += n;
    }
    body[received] = 0;
    cJSON *obj = cJSON_Parse(body);
    free(body);
    if (!obj) return send_error(req, "400 Bad Request", "Invalid JSON");
    const char *name = json_string(obj, "name"), *ssid = json_string(obj, "ssid");
    const char *password = json_string(obj, "password"), *bitmap = json_string(obj, "bitmap");
    cJSON *epoch = cJSON_GetObjectItemCaseSensitive(obj, "epoch");
    cJSON *offset = cJSON_GetObjectItemCaseSensitive(obj, "offset");
    cJSON *city = cJSON_GetObjectItemCaseSensitive(obj, "city");
    config_t next = {0};
    bool valid = mina_valid_name(name) && ssid && password && mina_decode_bitmap(bitmap, next.bitmap) &&
        cJSON_IsNumber(epoch) && epoch->valuedouble >= 1577836800.0 && epoch->valuedouble <= 4102444800.0 &&
        cJSON_IsNumber(offset) && offset->valuedouble >= -720 && offset->valuedouble <= 840 &&
        offset->valuedouble == offset->valueint && cJSON_IsNumber(city) &&
        city->valuedouble == city->valueint && city->valueint >= 0 && city->valueint < MINA_CITY_COUNT;
    if (valid && !password[0] && strcmp(ssid, cfg.ssid) == 0) password = cfg.password;
    valid = valid && mina_valid_wifi(ssid, password);
    if (!valid) { cJSON_Delete(obj); return send_error(req, "400 Bad Request", "Invalid settings"); }
    memcpy(next.name, name, strlen(name) + 1);
    memcpy(next.ssid, ssid, strlen(ssid) + 1);
    memcpy(next.password, password, strlen(password) + 1);
    next.offset = offset->valueint;
    next.city = city->valueint;
    next.epoch = (int64_t)epoch->valuedouble;
    next.has_bitmap = true;
    cJSON_Delete(obj);
    if (!store_config(&next)) return send_error(req, "500 Internal Server Error", "Storage error");
    cfg = next;
    set_timezone(cfg.offset);
    struct timeval tv = { .tv_sec = (time_t)cfg.epoch, .tv_usec = 0 };
    settimeofday(&tv, NULL);
    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    esp_err_t e = httpd_resp_sendstr(req, "儲存成功");
    __atomic_store_n(&saved, true, __ATOMIC_RELEASE);
    return e;
}
void mina_settings_init(uint8_t greeting_bitmap[336], bool *has_greeting) {
    memset(&cfg, 0, sizeof(cfg));
    cfg.offset = 480;
    esp_err_t e = nvs_flash_init();
    storage_ok = e == ESP_OK;
    if (!storage_ok) ESP_LOGE(TAG, "NVS unavailable: %s", esp_err_to_name(e));
    nvs_handle_t nvs;
    if (storage_ok && nvs_open("mina_cfg", NVS_READONLY, &nvs) == ESP_OK) {
        load_string(nvs, "name", cfg.name, sizeof(cfg.name));
        load_string(nvs, "ssid", cfg.ssid, sizeof(cfg.ssid));
        load_string(nvs, "pass", cfg.password, sizeof(cfg.password));
        size_t size = sizeof(cfg.bitmap);
        cfg.has_bitmap = nvs_get_blob(nvs, "bitmap", cfg.bitmap, &size) == ESP_OK && size == sizeof(cfg.bitmap);
        int32_t offset;
        if (nvs_get_i32(nvs, "offset", &offset) == ESP_OK && offset >= -720 && offset <= 840) cfg.offset = offset;
        int32_t city;
        if (nvs_get_i32(nvs, "city", &city) == ESP_OK && city >= 0 && city < MINA_CITY_COUNT) cfg.city = city;
        nvs_get_i64(nvs, "epoch", &cfg.epoch);
        nvs_close(nvs);
    }
    set_timezone(cfg.offset);
    if (time(NULL) < 1577836800 && cfg.epoch >= 1577836800 && cfg.epoch <= 4102444800LL) {
        struct timeval tv = { .tv_sec = (time_t)cfg.epoch };
        settimeofday(&tv, NULL);
    }
    *has_greeting = cfg.has_bitmap && mina_valid_name(cfg.name);
    if (*has_greeting) memcpy(greeting_bitmap, cfg.bitmap, sizeof(cfg.bitmap));
    start_station();
}
bool mina_settings_start(void) {
    // The worker owns a socket until it finishes. Keep its network alive.
    if (weather_running) return false;
    stop_wifi();
    __atomic_store_n(&saved, false, __ATOMIC_RELEASE);
    if (!storage_ok || !init_wifi()) { stop_wifi(); start_station(); return false; }
    wifi_config_t ap = {0};
    memcpy(ap.ap.ssid, AP_NAME, sizeof(AP_NAME) - 1);
    ap.ap.ssid_len = sizeof(AP_NAME) - 1;
    ap.ap.channel = 1;
    ap.ap.max_connection = 2;
    ap.ap.authmode = WIFI_AUTH_OPEN;
    esp_err_t e = esp_wifi_set_mode(WIFI_MODE_AP);
    if (e == ESP_OK) e = esp_wifi_set_config(WIFI_IF_AP, &ap);
    if (e == ESP_OK) e = esp_wifi_start();
    if (e != ESP_OK) { ESP_LOGE(TAG, "AP start: %s", esp_err_to_name(e)); stop_wifi(); start_station(); return false; }
    wifi_started = true;
    httpd_config_t http = HTTPD_DEFAULT_CONFIG();
    http.stack_size = 6144;
    http.max_open_sockets = 4;
    http.lru_purge_enable = true;
    e = httpd_start(&server, &http);
    if (e == ESP_OK) {
        const httpd_uri_t routes[] = {
            { .uri = "/", .method = HTTP_GET, .handler = page_get },
            { .uri = "/api/config", .method = HTTP_GET, .handler = config_get },
            { .uri = "/api/save", .method = HTTP_POST, .handler = save_post }
        };
        for (unsigned i = 0; i < sizeof(routes) / sizeof(routes[0]); ++i) {
            e = httpd_register_uri_handler(server, &routes[i]);
            if (e != ESP_OK) break;
        }
    }
    if (e != ESP_OK) {
        ESP_LOGE(TAG, "HTTP start: %s", esp_err_to_name(e));
        if (server) { httpd_stop(server); server = NULL; }
        stop_wifi(); start_station(); return false;
    }
    ESP_LOGI(TAG, "Setup AP ready");
    return true;
}
void mina_settings_stop(void) {
    if (server) { httpd_stop(server); server = NULL; }
    stop_wifi();
    start_station();
}
bool mina_settings_suspend(void) {
    // The weather worker owns a socket until it finishes. Let it finish first.
    if (server || weather_running) return false;
    if (settings_suspended) return true;
    resume_station = station;
    stop_wifi();
    settings_suspended = true;
    return true;
}
void mina_settings_resume(void) {
    if (!settings_suspended) return;
    settings_suspended = false;
    if (resume_station) next_refresh = esp_timer_get_time();
    resume_station = false;
}
bool mina_settings_saved(void) { return __atomic_load_n(&saved, __ATOMIC_ACQUIRE); }
void mina_settings_get_bitmap(uint8_t bitmap[336]) { memcpy(bitmap, cfg.bitmap, sizeof(cfg.bitmap)); }
bool mina_settings_time_ready(void) { return time_ready; }
bool mina_settings_forecast(mina_forecast_t *out) {
    if (!out || !forecast_ready || !time_ready) return false;
    time_t tomorrow = time(NULL) + 8 * 3600 + 86400;
    struct tm tm;
    char date[11];
    if (!gmtime_r(&tomorrow, &tm) || strftime(date, sizeof(date), "%Y-%m-%d", &tm) != 10 ||
        strcmp(date, forecast.date) != 0) return false;
    *out = forecast;
    return true;
}
static void weather_task(void *arg) {
    unsigned city = (unsigned)(uintptr_t)arg;
    weather_success = mina_weather_fetch(city, &weather_result);
    __atomic_store_n(&weather_done, true, __ATOMIC_RELEASE);
    vTaskDelete(NULL);
}
void mina_settings_poll(void) {
    if (settings_suspended) return;
    int64_t now = esp_timer_get_time();
    if (now - last_poll < 1000000) return;
    last_poll = now;
    if (weather_running) {
        if (__atomic_load_n(&weather_done, __ATOMIC_ACQUIRE)) {
            weather_running = false;
            forecast_ready = weather_success;
            if (weather_success) forecast = weather_result;
            next_refresh = now + (weather_success ? REFRESH_OK_US : REFRESH_FAIL_US);
            ESP_LOGI(TAG, "Weather update %s", weather_success ? "ready" : "unavailable");
            stop_wifi();
        }
        return;
    }
    if (!station) {
        if (!server && cfg.ssid[0] && next_refresh && now >= next_refresh) start_station();
        return;
    }
    if (now - station_started > 35000000) {
        ESP_LOGW(TAG, "Wi-Fi time sync timed out");
        time_ready = forecast_ready = false;
        next_refresh = now + REFRESH_FAIL_US;
        stop_wifi(); return;
    }
    if (disconnected) {
        disconnected = false;
        if (sntp_started) { esp_sntp_stop(); sntp_started = false; }
        if (++retries <= 3) esp_wifi_connect();
    }
    if (got_ip && !sntp_started) {
        esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
        esp_sntp_setservername(0, "pool.ntp.org");
        esp_sntp_init();
        sntp_started = true;
    }
    if (sntp_started && esp_sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED) {
        cfg.epoch = time(NULL);
        // Only the time checkpoint changes here. Do not rewrite the other settings.
        nvs_handle_t nvs;
        if (storage_ok && nvs_open("mina_cfg", NVS_READWRITE, &nvs) == ESP_OK) {
            if (nvs_set_i64(nvs, "epoch", cfg.epoch) == ESP_OK) nvs_commit(nvs);
            nvs_close(nvs);
        }
        ESP_LOGI(TAG, "Network time synchronized");
        time_ready = true;
        esp_sntp_stop();
        sntp_started = false;
        __atomic_store_n(&weather_done, false, __ATOMIC_RELEASE);
        weather_running = true;
        if (xTaskCreate(weather_task, "weather", 6144, (void *)(uintptr_t)cfg.city, 3, NULL) != pdPASS) {
            weather_running = false;
            forecast_ready = false;
            next_refresh = now + REFRESH_FAIL_US;
            stop_wifi();
        }
    }
}
