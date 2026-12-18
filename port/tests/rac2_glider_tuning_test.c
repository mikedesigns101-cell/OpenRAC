/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando's Glider tuned by a mod (port/game/rac2/host/glider_tuning.c, interface 1.147):
 * values clamped to 0.25..4 and a value that is not a number refused; at 1 and 1 the game's update
 * runs with its words untouched; tuned, it sees its speeds times the speed and its falls over the
 * lift, and has the words back bit for bit after; another class keeps the game's words; and a
 * glide's sink (states 5 and 6) is eased by the lift, a climb or another state left alone. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Stops the test with the failed line and condition when `c` is false. */
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "%d: %s\n", __LINE__, #c);                                             \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

#include "../game/rac2/host/glider_tuning.c"

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = 0x02000000u;

/* Level 8's words stand where they are in this test (another level's copy would be elsewhere). */
gaddr openrac_relocate_level_data(int from, gaddr address) {
    CHECK(from == 8);
    return address;
}

#define OBJ 0x00600000u
#define PVARS 0x00600100u

/* The words as the game's update saw them, its calls, and the state it leaves the glider in. */
static float seen[WORDS];
static int calls;
static uint8_t state_after;

/* The game's update: notes its words, moves the glider down 0.5 a tick, as a glide. */
void func_L08_003CDF98__game(gaddr obj) {
    for (size_t i = 0; i < WORDS; ++i) {
        seen[i] = GREF(float, k_words[i].at);
    }
    ++calls;
    GREF(float, PVARS + 0x28u) = -0.5f;
    GREF(float, PVARS + 8u) -= 0.5f;
    GREF(uint8_t, obj + MOBY_STATE) = state_after;
}

/* The level's own words: 2, 3, 4, ... */
static void level_words(void) {
    for (size_t i = 0; i < WORDS; ++i) {
        GREF(float, k_words[i].at) = 2.0f + (float)i;
    }
}

/* Runs one tick of the glider from state `state`, height 100, and returns its height after. */
static float tick(uint8_t state, uint8_t after) {
    GREF(uint8_t, OBJ + MOBY_STATE) = state;
    GREF(float, PVARS + 8u) = 100.0f;
    state_after = after;
    func_L08_003CDF98(OBJ);
    return GREF(float, PVARS + 8u);
}

static void glider_tuning_checked(void) {
    GREF(int16_t, OBJ + MOBY_OCLASS) = CLASS_GLIDER;
    GREF(gaddr, OBJ + MOBY_PVARS) = PVARS;
    level_words();

    /* Clamped; not a number refused (nothing changes). */
    CHECK(rac2_glider_tuning(10.0f, 0.1f) == 1);
    CHECK(rac2_glider_lift == 4.0f && rac2_glider_speed == 0.25f);
    CHECK(rac2_glider_tuning(NAN, 1.0f) == 0 && rac2_glider_tuning(1.0f, INFINITY) == 0);
    CHECK(rac2_glider_lift == 4.0f && rac2_glider_speed == 0.25f);

    /* 1 and 1: the game's words, its height as it leaves it. */
    CHECK(rac2_glider_tuning(1.0f, 1.0f) == 1);
    calls = 0;
    CHECK(tick(6, 6) == 99.5f);
    CHECK(calls == 1);
    for (size_t i = 0; i < WORDS; ++i) {
        CHECK(seen[i] == 2.0f + (float)i);
    }

    /* Lift 2, speed 1.5: the speeds times 1.5, the falls halved, the words back after, and the
     * glide's fall of 0.5 halved (height 99.75). */
    CHECK(rac2_glider_tuning(2.0f, 1.5f) == 1);
    CHECK(tick(6, 6) == 99.75f);
    for (size_t i = 0; i < WORDS; ++i) {
        const float v = 2.0f + (float)i;

        CHECK(seen[i] == (k_words[i].speed ? v * 1.5f : v / 2.0f));
        CHECK(GREF(float, k_words[i].at) == v);
    }

    /* The launch's glide too; a stall (7) falls by its own words; back on the pad, nothing. */
    CHECK(tick(5, 6) == 99.75f);
    CHECK(tick(7, 7) == 99.5f);
    CHECK(tick(6, 1) == 99.5f);

    /* Lift 0.5 makes a glide's fall steeper. */
    CHECK(rac2_glider_tuning(0.5f, 1.0f) == 1);
    CHECK(tick(6, 6) == 99.0f);

    /* Another class: the game's update with the level's words. */
    GREF(int16_t, OBJ + MOBY_OCLASS) = 100;
    CHECK(tick(6, 6) == 99.5f);
    for (size_t i = 0; i < WORDS; ++i) {
        CHECK(seen[i] == 2.0f + (float)i);
    }

    /* A climb is not touched; nor a glide without pvars. */
    GREF(int16_t, OBJ + MOBY_OCLASS) = CLASS_GLIDER;
    GREF(float, PVARS + 0x28u) = 0.3f;
    GREF(float, PVARS + 8u) = 50.0f;
    rac2_glider_lift_tick(PVARS, 6);
    CHECK(GREF(float, PVARS + 8u) == 50.0f);
    rac2_glider_lift_tick(0, 6);
    CHECK(rac2_glider_tuning(1.0f, 1.0f) == 1);
}

int main(void) {
    openrac_guest_base = calloc(1, openrac_guest_ram_size);
    CHECK(openrac_guest_base != NULL);
    glider_tuning_checked();
    puts("RAC2 glider tuning: OK");
    free(openrac_guest_base);
    return 0;
}
