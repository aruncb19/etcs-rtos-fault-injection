// fault_injector.c
#include "fault_injector.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <stdlib.h>
#include <string.h>

static const char *TAGI = "INJECT";

static inject_mode_t g_mode = INJECT_RACE;   // unchanged
static uint32_t g_flip_at_ms = 5000;
static uint32_t g_burst_start = 3000;
static uint32_t g_burst_end   = 9000;

/* --- Priority inversion knobs (can reuse burst window) ---
static uint32_t g_pi_start_ms = 6000;   // start inversion a bit after flip so you can see both
static uint32_t g_pi_end_ms   = 9000;   // stop window
static uint32_t g_pi_hold_ms  = 40;     // LOW will hold the lock this long (> T_HIGH=20ms)*/

static uint32_t g_race_start = 3000;
static uint32_t g_race_end = 8000;

#define BG_BUF_SIZE 256
static uint8_t *g_bg = NULL;
static control_state_t *g_ctrl = NULL;

static inline uint32_t uptime_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

void injector_init(control_state_t *ctrl) {
    g_ctrl = ctrl;
    g_bg = (uint8_t*)malloc(BG_BUF_SIZE);
    if(g_bg) memset(g_bg, 0xA5, BG_BUF_SIZE);

    ESP_LOGI(TAGI, "mode=%d, flip_at=%ums, burst [%u..%u]ms, race [%u..%u]ms",
             (int)g_mode, g_flip_at_ms, g_burst_start, g_burst_end,
             g_race_start, g_race_end);
    ESP_LOGW(TAGI, "RACE window [%u..%u] ms (mode=%d)", g_race_start, g_race_end, (int)g_mode);
}

bool injector_burst_active(void) {
    const uint32_t t = uptime_ms();
    return (t >= g_burst_start && t <= g_burst_end);
}

/* --- New: PI window helpers ---
bool injector_pi_active(void) {
    const uint32_t t = uptime_ms();
    return (t >= g_pi_start_ms && t <= g_pi_end_ms);
}
uint32_t injector_pi_hold_ms(void) {
    return g_pi_hold_ms;
}*/

void injector_touch_background_buffer(void) {
    if(!g_bg) return;
    for (int i = 0; i < BG_BUF_SIZE; i += 16) {
        g_bg[i] = (uint8_t)(uptime_ms() & 0xFF);
    }
}

/*Task Death 
void injector_set_mode(inject_mode_t m) { g_mode = m; }

bool injector_stack_kill_active(void) {
    return g_mode == INJECT_STACK_SOFT_KILL && uptime_ms() >= g_flip_at_ms;
}

uint32_t injector_flip_at_ms(void){ return g_flip_at_ms; }*/

//Bit Flip
void injector_maybe_flip(control_state_t *ctrl) {
    if (g_mode != INJECT_BIT_FLIP) return;

    const uint32_t t = uptime_ms();
    if (t == 0 || t < g_flip_at_ms) return;

    static bool flipped = false;
    if (flipped) return;
    flipped = true;

    uint32_t *raw = (uint32_t*)&ctrl->throttle_cmd;
    const uint32_t mask = 0x00800000u;
    *raw ^= mask;

    ESP_LOGE(TAGI, "Bit Flip at %ums! throttle_cmd raw ^= 0x%08X", t, mask);
}

//Race Condition
bool injector_race_active(void) {
    if (g_mode != INJECT_RACE) return false;
    uint32_t t = uptime_ms();
     static bool announced_start=false, announced_end=false;
    if (!announced_start && t >= g_race_start) { ESP_LOGW(TAGI, "RACE start @ %ums", t); announced_start=true; }
    if (!announced_end   && t >  g_race_end)   { ESP_LOGW(TAGI, "RACE end   @ %ums", t); announced_end=true; }
    return (t >= g_race_start && t <= g_race_end);
}
uint32_t injector_race_start_ms(void) { return g_race_start; }
uint32_t injector_race_end_ms(void)   { return g_race_end; }