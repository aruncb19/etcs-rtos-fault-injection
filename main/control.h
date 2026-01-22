#pragma once
#include <stdint.h>

typedef struct {
    float desired_speed;
    float measured_speed;
    float throttle_cmd;
} control_state_t;

void control_init(control_state_t *s);
void control_step(control_state_t *s);
