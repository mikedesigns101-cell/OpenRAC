/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: the Glider's lift and speed tuned by a mod (OpenRAC Commando, interface 1.147:
 * openrac_api.glider_tuning).
 *
 * The Glider's update (func_L08_003CDF98, class 2309 in Tabora, Dobbo and Grelbin; glider.c's copy
 * on a mod's pad) reads its tuning from level 8's program: the speeds (0x1AFFF8 the top speed,
 * 0x1AFFFC its acceleration, 0x1B0010 a climb's slow speed, 0x1B0018 the cruise) and what pulls it
 * down (0x1B0088 a stall's fall, 0x1B010C the take-off's). The speed multiplies the first four, the
 * lift divides the other two, and in the launch's glide and the glide (states 5 and 6), whose
 * velocity it makes again each tick from its speed and pitch, the part of a fall the lift takes off
 * is given back to its height after the tick. The game's own update runs with those words scaled
 * and has them back after; glider.c reads the multipliers. 1 and 1 change nothing. v1.01 (NTSC-U)
 * alone (RAC2_PRIMARY). */
#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "openrac/guest.h"
#include "rac2.h"

float rac2_glider_lift = 1.0f;
float rac2_glider_speed = 1.0f;

#if defined(RAC2_PRIMARY)

#define MOBY_STATE 0x20u
#define MOBY_PVARS 0x68u
#define MOBY_OCLASS 0xAAu
#define CLASS_GLIDER 2309
#define FROM_LEVEL 8

/* A multiplier kept within 0.25 to 4. */
static float clamp_tuning(float v) {
    return v < 0.25f ? 0.25f : v > 4.0f ? 4.0f : v;
}

int rac2_glider_tuning(float lift, float speed) {
    /* A value that is not a number is refused. */
    if (!isfinite(lift) || !isfinite(speed)) {
        return 0;
    }

    rac2_glider_lift = clamp_tuning(lift);
    rac2_glider_speed = clamp_tuning(speed);
    return 1;
}

void rac2_glider_lift_tick(gaddr d, unsigned before) {
    /* The game's lift, another state or no pvars: nothing. */
    if (rac2_glider_lift == 1.0f || (before != 5 && before != 6) || d == 0) {
        return;
    }

    const float fall = GREF(float, d + 0x28u);

    /* Only a fall is eased (or, under 1, made steeper). */
    if (fall < 0.0f) {
        GREF(float, d + 8u) -= fall * (1.0f - 1.0f / rac2_glider_lift);
    }
}

/* The words the tuning scales: 1 times the speed, 0 over the lift. */
static const struct {
    gaddr at;
    int speed;
} k_words[] = {
    {0x001AFFF8u, 1}, {0x001AFFFCu, 1}, {0x001B0010u, 1}, {0x001B0018u, 1},
    {0x001B0088u, 0}, {0x001B010Cu, 0},
};
#define WORDS (sizeof k_words / sizeof k_words[0])

void func_L08_003CDF98__game(gaddr obj);

/* The game's Glider: its update with the words scaled (each level's copy at its own place,
 * OPENRAC_LDATA), then the words as the level has them, and a glide's sink eased. */
void func_L08_003CDF98(gaddr obj) {
    /* The game's tuning, or another class than the glider: the game's update alone. */
    if ((rac2_glider_lift == 1.0f && rac2_glider_speed == 1.0f)
        || GREF(int16_t, obj + MOBY_OCLASS) != CLASS_GLIDER) {
        func_L08_003CDF98__game(obj);
        return;
    }

    uint32_t kept[WORDS];
    const unsigned before = GREF(uint8_t, obj + MOBY_STATE);

    /* Each word scaled, its bits kept to be put back as they were. */
    for (size_t i = 0; i < WORDS; ++i) {
        const gaddr at = OPENRAC_LDATA(FROM_LEVEL, k_words[i].at);
        const float v = GREF(float, at);

        kept[i] = GREF(uint32_t, at);
        GREF(float, at) = k_words[i].speed ? v * rac2_glider_speed : v / rac2_glider_lift;
    }

    func_L08_003CDF98__game(obj);

    /* The words back, bit for bit. */
    for (size_t i = 0; i < WORDS; ++i) {
        GREF(uint32_t, OPENRAC_LDATA(FROM_LEVEL, k_words[i].at)) = kept[i];
    }

    /* Back on its pad (state 1): no glide to ease. */
    if (GREF(uint8_t, obj + MOBY_STATE) != 1) {
        rac2_glider_lift_tick(GREF(gaddr, obj + MOBY_PVARS), before);
    }
}

#else /* another release: not written for it yet */

int rac2_glider_tuning(float lift, float speed) {
    (void)lift;
    (void)speed;
    return 0;
}

void rac2_glider_lift_tick(gaddr d, unsigned before) {
    (void)d;
    (void)before;
}

#endif
