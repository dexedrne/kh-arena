#pragma once
#include <math.h>
#include <string.h>

/* Controller directions are given in camera space. KH2's vertical axis points down. */
struct flight_pad { int buttons, left_trigger, right_trigger, x, y; };

static inline int flight_speed(const char *setting) {
    if (setting && !strcmp(setting, "off")) return 0;
    if (setting && !strcmp(setting, "slow")) return 8;
    if (setting && !strcmp(setting, "fast")) return 24;
    return 16;
}

/* Return a motion slot, or zero to use the engine's movement and animation. */
static inline int flight_move(unsigned place, int speed, struct flight_pad pad,
                             float dx, float dz, float dt, float move[3]) {
    if ((place & 255) != 10 || (place >> 8) > 5 || !speed ||
        (pad.buttons & 0xc0) != 0x40 || !(dt > 0 && dt <= 4)) return 0;
    float length = hypotf(dx, dz);
    if (!isfinite(length) || length < 0.001f) { dx = 0; dz = 1; }
    else { dx /= length; dz /= length; }
    float x = pad.x / 32768.f, y = pad.y / 32768.f;
    float stick = hypotf(x, y);
    if (stick < 0.15f) x = y = 0;
    else if (stick > 1) { x /= stick; y /= stick; }
    float v = (pad.left_trigger - pad.right_trigger) / 255.f;
    if (fabsf(v) < 0.1f) v = 0;
    float distance = speed * dt / fmaxf(1, sqrtf(x*x + y*y + v*v));
    move[0] = distance * (dz*x + dx*y);
    move[1] = distance * v;
    move[2] = distance * (dz*y - dx*x);
    return x || y ? 21 : v < 0 ? 22 : v > 0 ? 23 : 20;
}
