#include "control.h"

static inline float clamp01(float x) {
    return x < 0 ? 0 : (x > 1 ? 1 : x);
}

void control_init(control_state_t *s) {
    s->desired_speed = 0.4f; //40% throttle 
    s->measured_speed  = 0.0f;
    s->throttle_cmd = 0.0f;
}

void control_step(control_state_t *s){
    s->measured_speed += 0.1f * (s->throttle_cmd - s->measured_speed);

    float e = s->desired_speed - s->measured_speed;
    s->throttle_cmd = clamp01(s->throttle_cmd + 0.5f * e);
}
