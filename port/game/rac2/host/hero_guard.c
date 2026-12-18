/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: a hit that does not knock the hero about (OpenRAC Commando, interface 1.147:
 * openrac_api.hero_stagger_guard).
 *
 * A hit the hero takes on foot goes through his contact routine (hero_handle_contact_hit,
 * func_L11_002CB130, and its copy in each level: func_L00_002B2CC8 for thirteen levels, and the
 * eleven below). With the hit's record in his contact table, the routine picks his state: 0x16 (the
 * knock-back that throws him to the ground), 0x72 or 0x73 (the same in his two other stances), or
 * 0x8C (a shock, for a record with its flag 8); the state's entry takes the health, sets the blink
 * (+0x1DC, 77 ticks) and the routine pushes him along the hit. But while he stands in state 1 or
 * 0x1D, or with his word at +0x1500 set, the routine takes another way the game has: the health
 * (AdjustPlayerHealth, the record's damage), the blink (+0x1DC = 77), the hurt sound (20) and its
 * delay (+0x21C), and no state and no push, unless the health is then 0 (state 0x16, as always).
 *
 * The guard takes that way for every hit: each copy of the routine runs with +0x1500 set (and put
 * back after). The shock (flag 8) and a hit while he rides something (+0x22B4 1: state 0x42) keep
 * the game's way. v1.01 (NTSC-U) alone: the routines' places are its (RAC2_PRIMARY). */
#include <stdint.h>

#include "openrac/guest.h"
#include "rac2.h"

#if defined(RAC2_PRIMARY)

/* g_hero_state's word the contact routine reads as "take the hit standing" (any value but 0). */
#define HERO_HIT_STANDING (RAC2_ADDR(0x00189E20u) + 0x1500u)

static int s_guard;

int rac2_hero_stagger_guard(int on) {
    s_guard = on != 0;
    return 1;
}

int rac2_hero_stagger_guarded(void) {
    return s_guard;
}

/* Runs a copy of the contact routine: with the guard, with +0x1500 set while it runs. */
#define GUARDED(call)                                                                              \
    do {                                                                                           \
        /* Without the guard the routine runs as the game's. */                                    \
        if (!s_guard) {                                                                            \
            return call;                                                                           \
        }                                                                                          \
        const int32_t kept = GREF(int32_t, HERO_HIT_STANDING);                                     \
        GREF(int32_t, HERO_HIT_STANDING) = 1;                                                      \
        const int result = call;                                                                   \
        GREF(int32_t, HERO_HIT_STANDING) = kept;                                                   \
        return result;                                                                             \
    } while (0)

int func_L00_002B2CC8__game(int apply);
int func_L01_002B3788__game(int apply);
int func_L03_002B8708__game(int apply);
int func_L04_002D91B8__game(int apply);
int func_L11_002CB130__game(long long apply);
int func_L12_002B85E0__game(int apply);
int func_L16_002B3250__game(int apply);
int func_L18_002D01B0__game(int apply);
int func_L19_002B5BF0__game(int apply);
int func_L20_002C5D00__game(int apply);
int func_L22_002B7550__game(int apply);
int func_L23_002BBC50__game(int apply);

/* Levels 0, 2, 5, 6, 10, 13, 14, 15, 17, 24, 25, 26 and 30. */
int func_L00_002B2CC8(int apply) {
    GUARDED(func_L00_002B2CC8__game(apply));
}

/* Levels 1 and 7. */
int func_L01_002B3788(int apply) {
    GUARDED(func_L01_002B3788__game(apply));
}

/* Level 3. */
int func_L03_002B8708(int apply) {
    GUARDED(func_L03_002B8708__game(apply));
}

/* Levels 4, 8 and 9. */
int func_L04_002D91B8(int apply) {
    GUARDED(func_L04_002D91B8__game(apply));
}

/* Level 11. */
int func_L11_002CB130(long long apply) {
    GUARDED(func_L11_002CB130__game(apply));
}

/* Level 12. */
int func_L12_002B85E0(int apply) {
    GUARDED(func_L12_002B85E0__game(apply));
}

/* Level 16. */
int func_L16_002B3250(int apply) {
    GUARDED(func_L16_002B3250__game(apply));
}

/* Level 18. */
int func_L18_002D01B0(int apply) {
    GUARDED(func_L18_002D01B0__game(apply));
}

/* Level 19. */
int func_L19_002B5BF0(int apply) {
    GUARDED(func_L19_002B5BF0__game(apply));
}

/* Level 20. */
int func_L20_002C5D00(int apply) {
    GUARDED(func_L20_002C5D00__game(apply));
}

/* Level 22. */
int func_L22_002B7550(int apply) {
    GUARDED(func_L22_002B7550__game(apply));
}

/* Level 23. */
int func_L23_002BBC50(int apply) {
    GUARDED(func_L23_002BBC50__game(apply));
}

#else /* another release: not written for it yet */

int rac2_hero_stagger_guard(int on) {
    (void)on;
    return 0;
}

int rac2_hero_stagger_guarded(void) {
    return 0;
}

#endif
