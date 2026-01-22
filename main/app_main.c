// app_main.c
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "control.h"
#include "fault_injector.h"

static inline void log_task_line(const char *phase,
                                 uint32_t k, uint32_t dt_ms,
                                 float cmd, int miss) {
    const char *tname = pcTaskGetName(NULL);
    UBaseType_t prio  = uxTaskPriorityGet(NULL);
    int core          = xPortGetCoreID();
    ESP_LOGI("TASK", "[%s p%u c%d] %s k=%u t=%ums cmd=%.3f miss=%d",
             tname, (unsigned)prio, core, phase, k, dt_ms, cmd, miss);
}

static const char *TAG = "ETCS";

// Task periods
#define T_HIGH_PERIOD_MS 20
#define T_MED_PERIOD_MS  50
#define T_LOW_PERIOD_MS  50

// Priorities (8 > 5 > 3)
#define T_HIGH_PRIO 8
#define T_MED_PRIO  5
#define T_LOW_PRIO  3

control_state_t *g_ctrl = NULL;


static SemaphoreHandle_t g_lock;

#define LOCK_IF_NEEDED()   do { if (!injector_race_active() && g_lock) xSemaphoreTake(g_lock, portMAX_DELAY); } while(0)
#define UNLOCK_IF_NEEDED() do { if (!injector_race_active() && g_lock) xSemaphoreGive(g_lock); } while(0)

static inline uint32_t ticks_ms(void){
    return (uint32_t)(esp_timer_get_time()/1000);
}

// -------- High Priority: reads/writes throttle_cmd --------
static void t_hi_control(void *arg)
{
    TickType_t last = xTaskGetTickCount();
    uint32_t k = 0;
    static float prev_cmd = 0.f;

    for(;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(T_HIGH_PERIOD_MS));
        const uint32_t t_rel = ticks_ms();

        // Block here if LOW is holding the lock during PI window
        /*xSemaphoreTake(g_lock_bin, portMAX_DELAY);
        control_step(g_ctrl);  // critical section using shared state
        xSemaphoreGive(g_lock_bin);*/
        LOCK_IF_NEEDED();
        control_step(g_ctrl);
        UNLOCK_IF_NEEDED();

        const uint32_t t_fin = ticks_ms();
        const int miss = (t_fin - t_rel) > T_HIGH_PERIOD_MS;
        float cmd_now = g_ctrl->throttle_cmd;

         if (injector_race_active()) {
            float d = fabsf(cmd_now - prev_cmd);
             uint32_t raw = *(uint32_t *)&cmd_now;

    if (isnan(cmd_now) || cmd_now < -0.1f || cmd_now > 1.2f || d > 0.02f) {
        ESP_LOGW("RACE",
                 "Anomaly: cmd=%.6f raw=0x%08X Δ=%.6f (prev=%.6f)",
                 cmd_now, raw, d, prev_cmd);
            }
        }
        prev_cmd = cmd_now;

        log_task_line("High", k++, (t_fin - t_rel), cmd_now, miss);

        injector_maybe_flip(g_ctrl);
    }
}

// -------- Medium Priority: telemetry / CPU bursts (no lock) --------
static void t_med_burst(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    uint32_t k = 0;

    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(T_MED_PERIOD_MS));
        const uint32_t t_rel = ticks_ms();

        // During PI window, burn extra CPU so LOW (which holds the lock) can't run,
        // keeping HIGH blocked -> visible miss on HIGH.
         if (injector_burst_active()) {
            volatile uint32_t s = 0;
            for (int i = 0; i < 120000; ++i) s += i;
        }

        const uint32_t t_fin = ticks_ms();
        const int miss = (int)((t_fin - t_rel) > T_MED_PERIOD_MS);
        log_task_line("Med", k++, (t_fin - t_rel), g_ctrl ? g_ctrl->throttle_cmd : 0.0f, miss);
    }
}

// -------- Low Priority: background; holds lock during PI window --------
static void t_low_bg(void *arg)
{
    (void)arg;
    TickType_t last = xTaskGetTickCount();
    uint32_t k = 0;

    for (;;) {
        vTaskDelayUntil(&last, pdMS_TO_TICKS(T_LOW_PERIOD_MS));
        const uint32_t t_rel = ticks_ms();

        injector_touch_background_buffer();

        if (injector_race_active() && g_ctrl) {
          uint32_t *raw = (uint32_t *)&g_ctrl->throttle_cmd;
volatile uint16_t *p16 = (volatile uint16_t *)raw;

// A = 0.4f  (0x3ECCCCCD), B = quiet NaN (0x7FC00000)
const uint32_t A = 0x3ECCCCCD;
const uint32_t B = 0x7FC00000;

// First low half from A
p16[0] = (uint16_t)(A & 0xFFFF);
portYIELD();                     // let HIGH run right here

// Then high half from B (will often produce a NaN-ish raw)
p16[1] = (uint16_t)(B >> 16); 
         const uint32_t t_fin = ticks_ms();
        const int miss = (int)((t_fin - t_rel) > T_LOW_PERIOD_MS);
        log_task_line("Low", k++, (t_fin - t_rel), g_ctrl ? g_ctrl->throttle_cmd : 0.0f, miss);}

        // Enter critical section *and hold it* during PI window
        /*if (injector_pi_active()) {
            if (xSemaphoreTake(g_lock_bin, portMAX_DELAY) == pdTRUE) {
                uint32_t hold = injector_pi_hold_ms();
                ESP_LOGW("PI", "LOW took lock, holding for %ums", (unsigned)hold);
                vTaskDelay(pdMS_TO_TICKS(hold));         // keep the resource
                xSemaphoreGive(g_lock_bin);
                ESP_LOGW("PI", "LOW released lock");
            }
        }*/
       
        /*Task Death
        if (injector_stack_kill_active()) {

            UBaseType_t hw_words = uxTaskGetStackHighWaterMark(NULL);
            size_t approx_bytes_left = ((size_t)hw_words) * sizeof(StackType_t);

            if (approx_bytes_left < 256) { 
                ESP_LOGW("STACK", "EVENT: LOW task soft-overflow threshold hit "
                                   "(~%uB left at %ums). Deleting LOW task.",
                                   (unsigned)approx_bytes_left, (unsigned)ticks_ms());
                vTaskDelete(NULL); 
            }
        }*/
        
        // injector_maybe_stack_overflow();
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "ETCS-i starter");

    g_ctrl = (control_state_t*) calloc(1, sizeof(control_state_t));
    control_init(g_ctrl);

    injector_init(g_ctrl);

    g_lock = xSemaphoreCreateMutex();
    /*configASSERT(g_lock_bin != NULL);
    xSemaphoreGive(g_lock_bin);
    injector_set_mode(INJECT_STACK_SOFT_KILL);

    ESP_LOGI("EVENT", "MODE=%d, trigger_at=%ums",
    (int)INJECT_STACK_SOFT_KILL, (unsigned)injector_flip_at_ms());*/

    xTaskCreate(t_hi_control,  "t_hi_ctl",    3072, NULL, T_HIGH_PRIO, NULL);
    xTaskCreate(t_med_burst,   "t_med_telem", 3072, NULL, T_MED_PRIO,  NULL);
    xTaskCreate(t_low_bg,      "t_bg_lo",     2048, NULL, T_LOW_PRIO,  NULL);
}
