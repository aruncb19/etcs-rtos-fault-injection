#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "control.h"

typedef enum {
    INJECT_NONE = 0,
    INJECT_STACK_SOFT_KILL = 2,
    INJECT_BIT_FLIP = 0,
    INJECT_PI = 2,
    INJECT_RACE = 3,
    INJECT_STACK_OVERFLOW = 1,
}inject_mode_t;

void injector_init(control_state_t *ctrl);
//void injector_maybe_stack_overflow(void);
void injector_touch_background_buffer(void);
void injector_maybe_flip(control_state_t *ctrl);
bool injector_burst_active(void);
bool injector_pi_active(void);       // true only inside the PI window
//uint32_t injector_pi_hold_ms(void);  // how long LOW should hold the lock
void injector_set_mode(inject_mode_t m);
//bool injector_stack_kill_active(void); 
uint32_t injector_flip_at_ms(void);
bool injector_race_active(void);
uint32_t injector_race_start_ms(void);
uint32_t injector_race_end_ms(void);