// Port of the existing LofiPlayer in MinaRoomMuseSpace client/src/App.tsx.
#include "mina_music.h"
#include "bsp_audio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <math.h>
#include <stdint.h>

#define RATE 16000
#define BLOCK 256
#define PERIOD (RATE * 36 / 10)
#define TABLE 1024
static const char *TAG = "mina_music";
static TaskHandle_t task;
static const float chords[4][4] = {
    {220.0f, 261.63f, 329.63f, 392.0f},
    {174.61f, 220.0f, 261.63f, 329.63f},
    {196.0f, 246.94f, 293.66f, 349.23f},
    {164.81f, 196.0f, 246.94f, 293.66f}
};
static int16_t sine_table[TABLE];
static uint32_t phase[5];
static uint32_t phase_increment[4][5];

static int32_t envelope(unsigned t, unsigned attack, unsigned end, int32_t level) {
    if (t >= end) return 0;
    if (t < attack) return level * (int32_t)t / (int32_t)attack;
    return level * (int32_t)(end - t) / (int32_t)(end - attack);
}

static void playback(void *unused) {
    (void)unused;
    for (unsigned i=0; i<TABLE; ++i) sine_table[i]=(int16_t)(sinf((float)i * 6.28318530718f / TABLE)*32767.0f);
    for (unsigned s=0; s<4; ++s) {
        for (unsigned i=0; i<4; ++i) {
            float frequency=chords[s][i] * (1.0f + ((float)i-1.5f)*0.001733f);
            phase_increment[s][i]=(uint32_t)(frequency * (4294967296.0 / RATE));
        }
        phase_increment[s][4]=(uint32_t)(chords[s][2]*2.0f*(4294967296.0/RATE));
    }
    bool enabled=false, ready=false;
    unsigned step=0, sample=0;
    int32_t filtered=0;
    int16_t pcm[BLOCK];
    for (;;) {
        uint32_t toggles=0;
        if (!enabled) {
            xTaskNotifyWait(0, UINT32_MAX, &toggles, portMAX_DELAY);
        } else {
            xTaskNotifyWait(0, UINT32_MAX, &toggles, 0);
        }
        if (toggles & 1) {
            if (enabled) {
                enabled=false;
                bsp_audio_set_volume(0);
                ESP_LOGI(TAG, "Music off");
            } else {
                if (!ready) {
                    esp_err_t err=bsp_audio_init();
                    if (err==ESP_OK) err=bsp_audio_set_format(RATE,16,1);
                    if (err!=ESP_OK) { ESP_LOGE(TAG,"Audio setup failed: %s",esp_err_to_name(err)); continue; }
                    ready=true;
                }
                sample=0; step=0; filtered=0;
                for (unsigned i=0; i<5; ++i) phase[i]=0;
                bsp_audio_set_volume(80);
                enabled=true;
                ESP_LOGI(TAG, "Music on");
            }
        }
        if (!enabled) continue;
        for (unsigned n=0; n<BLOCK; ++n) {
            int32_t chord=0;
            for (unsigned i=0; i<4; ++i) {
                unsigned delay=(RATE*6/100)*i;
                if (sample<delay) continue;
                phase[i]+=phase_increment[step][i];
                unsigned p=phase[i]>>(32-10);
                int32_t wave=i==0 ? sine_table[p] : (p<512 ? ((int32_t)p*128-32768) : (98304-(int32_t)p*128));
                chord+=wave;
            }
            int32_t gain=envelope(sample,RATE*4/10,PERIOD,1802);
            int32_t chord_level=(chord*gain)>>15;
            filtered += ((chord_level-filtered)*11633)>>15;
            int32_t tone=0;
            if (sample>=RATE*12/10 && sample<RATE*34/10) {
                unsigned t=sample-RATE*12/10;
                phase[4]+=phase_increment[step][4];
                tone=(sine_table[phase[4]>>(32-10)]*envelope(t,RATE/4,RATE*2,655))>>15;
            }
            int32_t result=(filtered+tone)*3;
            if (result>32767) result=32767;
            if (result< -32768) result= -32768;
            pcm[n]=(int16_t)result;
            if (++sample>=PERIOD) { sample=0; step=(step+1)%4; }
        }
        esp_err_t err=bsp_audio_write(pcm,sizeof(pcm));
        if (err!=ESP_OK) { ESP_LOGE(TAG,"Audio write failed: %s",esp_err_to_name(err)); enabled=false; ready=false; }
    }
}

bool mina_music_start_task(void) { return xTaskCreate(playback,"mina_music",4096,NULL,4,&task)==pdPASS; }
void mina_music_toggle(void) { if (task) xTaskNotify(task,1,eIncrement); }
