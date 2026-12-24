#include "mina_weather.h"
#include "cJSON.h"
#include "lwip/sockets.h"
#include "lwip/netdb.h"
#include <fcntl.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>

// Representative coordinates for Taiwan's counties and cities, in settings order.
static const char *const cities[MINA_CITY_COUNT][2] = {
    {"25.0330","121.5654"},{"25.0120","121.4657"},{"24.9937","121.3010"},
    {"24.1477","120.6736"},{"22.9999","120.2269"},{"22.6273","120.3014"},
    {"25.1276","121.7392"},{"24.8138","120.9675"},{"24.8387","121.0177"},
    {"24.5602","120.8214"},{"24.0518","120.5161"},{"23.9157","120.6840"},
    {"23.7092","120.4313"},{"23.4801","120.4491"},{"23.4518","120.2552"},
    {"22.6761","120.4942"},{"24.7021","121.7378"},{"23.9911","121.6112"},
    {"22.7972","121.0713"},{"23.5712","119.5793"},{"24.4321","118.3171"},
    {"26.1605","119.9517"}
};
static bool number_at(const cJSON *obj, const char *key, double *out) {
    const cJSON *v = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(obj, key), 1);
    if (!cJSON_IsNumber(v) || !isfinite(v->valuedouble)) return false;
    *out = v->valuedouble;
    return true;
}
static int rounded(double v) { return (int)(v >= 0 ? v + 0.5 : v - 0.5); }
bool mina_weather_parse(const char *json, mina_forecast_t *out) {
    if (!json || !out) return false;
    cJSON *root = cJSON_Parse(json);
    if (!root) return false;
    const cJSON *daily = cJSON_GetObjectItemCaseSensitive(root, "daily");
    const cJSON *date = cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(daily, "time"), 1);
    double code, low, high;
    bool ok = cJSON_IsString(date) && date->valuestring && strlen(date->valuestring) == 10 &&
        number_at(daily, "weather_code", &code) && number_at(daily, "temperature_2m_min", &low) &&
        number_at(daily, "temperature_2m_max", &high) && code >= 0 && code <= 99 &&
        code == (int)code && low >= -50 && high <= 60 && low <= high;
    if (ok) {
        for (unsigned i = 0; i < 10; ++i) {
            char c = date->valuestring[i];
            if (i == 4 || i == 7 ? c != '-' : c < '0' || c > '9') { ok = false; break; }
        }
    }
    if (ok) {
        memcpy(out->date, date->valuestring, 11);
        out->code = (int)code; out->low = rounded(low); out->high = rounded(high);
    }
    cJSON_Delete(root);
    return ok;
}
static int connect_server(void) {
    struct addrinfo hints = { .ai_family = AF_INET, .ai_socktype = SOCK_STREAM }, *list = NULL;
    if (getaddrinfo("api.open-meteo.com", "80", &hints, &list) != 0) return -1;
    int fd = -1;
    for (struct addrinfo *p = list; p; p = p->ai_next) {
        fd = socket(p->ai_family, p->ai_socktype, p->ai_protocol);
        if (fd < 0) continue;
        int flags = fcntl(fd, F_GETFL, 0);
        if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) { close(fd); fd = -1; continue; }
        int result = connect(fd, p->ai_addr, p->ai_addrlen);
        if (result < 0 && errno == EINPROGRESS) {
            fd_set write_set; FD_ZERO(&write_set); FD_SET(fd, &write_set);
            struct timeval timeout = { .tv_sec = 6 };
            result = select(fd + 1, NULL, &write_set, NULL, &timeout);
            int error = 0; socklen_t n = sizeof(error);
            if (result > 0 && getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &n) == 0 && !error) result = 0;
            else result = -1;
        }
        if (result == 0 && fcntl(fd, F_SETFL, flags) == 0) break;
        close(fd); fd = -1;
    }
    freeaddrinfo(list);
    if (fd >= 0) {
        struct timeval timeout = { .tv_sec = 6 };
        if (setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) != 0 ||
            setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) != 0) {
            close(fd); return -1;
        }
    }
    return fd;
}
bool mina_weather_fetch(unsigned city, mina_forecast_t *out) {
    if (city >= MINA_CITY_COUNT || !out) return false;
    int fd = connect_server();
    if (fd < 0) return false;
    char request[384];
    int len = snprintf(request, sizeof(request),
        "GET /v1/forecast?latitude=%s&longitude=%s&daily=weather_code,temperature_2m_max,temperature_2m_min"
        "&timezone=Asia%%2FTaipei&forecast_days=2 HTTP/1.0\r\nHost: api.open-meteo.com\r\nConnection: close\r\n\r\n",
        cities[city][0], cities[city][1]);
    bool ok = len > 0 && len < sizeof(request);
    for (int sent = 0; ok && sent < len;) {
        int n = send(fd, request + sent, len - sent, 0);
        if (n <= 0) ok = false; else sent += n;
    }
    char *response = ok ? malloc(4096) : NULL;
    size_t used = 0;
    while (response && used < 4095) {
        int n = recv(fd, response + used, 4095 - used, 0);
        if (n < 0) { ok = false; break; }
        if (!n) break;
        used += n;
    }
    close(fd);
    if (!response || used == 4095) ok = false;
    if (ok) {
        response[used] = 0;
        char *body = strstr(response, "\r\n\r\n");
        ok = (strncmp(response, "HTTP/1.0 200 ", 13) == 0 || strncmp(response, "HTTP/1.1 200 ", 13) == 0) &&
             body && mina_weather_parse(body + 4, out);
    }
    free(response);
    return ok;
}
