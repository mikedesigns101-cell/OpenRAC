/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando's hit taken standing for a mod (port/game/rac2/host/hero_guard.c, interface
 * 1.147): every copy of the hero's contact routine runs as the game's without the guard, and with
 * it sees g_hero_state+0x1500 set (the game's own "take the hit standing") and has the word back
 * as it was after, whatever it held; the routine's result is the game's. */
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

#include "../game/rac2/host/hero_guard.c"

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = 0x02000000u;

/* What the game's copies saw: the word at +0x1500 during the call, the argument, and the calls. */
static int32_t seen_word;
static long long seen_apply;
static int calls;

/* Each copy of the game's routine: notes what it sees and answers its argument plus 10. */
#define GAME_COPY(name, type)                                                                      \
    int name##__game(type apply) {                                                                 \
        seen_word = GREF(int32_t, HERO_HIT_STANDING);                                              \
        seen_apply = apply;                                                                        \
        ++calls;                                                                                   \
        return (int)apply + 10;                                                                    \
    }

GAME_COPY(func_L00_002B2CC8, int)
GAME_COPY(func_L01_002B3788, int)
GAME_COPY(func_L03_002B8708, int)
GAME_COPY(func_L04_002D91B8, int)
GAME_COPY(func_L11_002CB130, long long)
GAME_COPY(func_L12_002B85E0, int)
GAME_COPY(func_L16_002B3250, int)
GAME_COPY(func_L18_002D01B0, int)
GAME_COPY(func_L19_002B5BF0, int)
GAME_COPY(func_L20_002C5D00, int)
GAME_COPY(func_L22_002B7550, int)
GAME_COPY(func_L23_002BBC50, int)

/* Every copy of the routine, as the port calls it. */
static int (*const copies[])(int) = {
    func_L00_002B2CC8, func_L01_002B3788, func_L03_002B8708, func_L04_002D91B8,
    func_L12_002B85E0, func_L16_002B3250, func_L18_002D01B0, func_L19_002B5BF0,
    func_L20_002C5D00, func_L22_002B7550, func_L23_002BBC50,
};
#define COPIES (sizeof copies / sizeof copies[0])

/* Runs copy `i` (the last index: level 11's) with `apply`, and returns its result. */
static int run(size_t i, int apply) {
    return i < COPIES ? copies[i](apply) : func_L11_002CB130(apply);
}

/* The guard off and on, over every copy, with the word 0 and with a value of the game's. */
static void stagger_guard_checked(void) {
    CHECK(!rac2_hero_stagger_guarded());

    for (size_t i = 0; i <= COPIES; ++i) {
        /* Off: the game's routine sees the word as it is and gives its result. */
        GREF(int32_t, HERO_HIT_STANDING) = 0;
        calls = 0;
        CHECK(run(i, 1) == 11);
        CHECK(calls == 1 && seen_word == 0 && seen_apply == 1);
        CHECK(GREF(int32_t, HERO_HIT_STANDING) == 0);

        /* On: the word set while it runs, back to 0 after; the result the game's. */
        CHECK(rac2_hero_stagger_guard(5) == 1 && rac2_hero_stagger_guarded() == 1);
        CHECK(run(i, 0) == 10);
        CHECK(calls == 2 && seen_word == 1 && seen_apply == 0);
        CHECK(GREF(int32_t, HERO_HIT_STANDING) == 0);

        /* A value the game had there is kept. */
        GREF(int32_t, HERO_HIT_STANDING) = 7;
        CHECK(run(i, 1) == 11);
        CHECK(seen_word == 1 && GREF(int32_t, HERO_HIT_STANDING) == 7);

        /* Off again: the game's word, untouched. */
        CHECK(rac2_hero_stagger_guard(0) == 1 && rac2_hero_stagger_guarded() == 0);
        CHECK(run(i, 1) == 11);
        CHECK(seen_word == 7 && GREF(int32_t, HERO_HIT_STANDING) == 7);
    }
}

int main(void) {
    openrac_guest_base = calloc(1, openrac_guest_ram_size);
    CHECK(openrac_guest_base != NULL);
    stagger_guard_checked();
    puts("RAC2 hero guard: OK");
    free(openrac_guest_base);
    return 0;
}
