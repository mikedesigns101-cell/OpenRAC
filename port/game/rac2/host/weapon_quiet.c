/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: the Blitz Gun's shot without the game's screen-wide flash, for a mod that draws a
 * shot of its own (interface 1.135, openrac_api.weapon_flash_hide; game_host.h's openrac_game_play
 * member of the same name).
 *
 * The gun moby is its own shot. Its update (blitz_gun_update, func_L00_003A53E8, class 1489; the
 * Blitz Cannon's, V5 and the mods' forms on it, UpdateSpreadWeapon, func_L00_003D1D28, class 2801)
 * goes from state 1 (ready) to 2 (starting) when fire is pressed and sets the blast's timers (pvars
 * +8 and +0xA, and +0x28 and +0x44 on the Cannon; +0x40 on the 1489); from 2 to 3 the blast. In every
 * update with pvars +6 (the ticks to the blast) at 0, while any of those timers runs, it registers
 * RenderRadialRingAndQuad (the ring and the white quad over the whole screen) and its lightning. A mod
 * that takes the shot in state 2 puts the gun in state 6 with pvars +6 at 0 and the timers still set:
 * the next update drew the ring and the quad, one frame of the screen gone white (measured: the frame's
 * mean brightness 74 -> 192 the frame after each shot of the Blitz Mega).
 *
 * While a mod hides it, the update is wrapped: in state 6 (the shot already taken or blasted) those
 * timers are put to 0 before the game's update, so the ring and the quad are not registered. The hero's
 * animation, the ammunition, the pad and the states are the game's.
 *
 * OPENRAC_BLITZ_LOG=1 logs `[blitz]` lines: each state change of the gun and each flash taken out.
 * OPENRAC_BLITZ_QUIET=1 hides it without a mod (tests). v1.01 (NTSC-U) alone.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "game_protos.h"
#include "openrac/guest.h"
#include "openrac/host_env.h"
#include "rac2.h"

#if defined(RAC2_PRIMARY)

#define BLITZ_ITEM 26
#define MOBY_STATE 0x20u
#define MOBY_PVARS 0x68u
#define STATE_AFTER 6

static int s_hidden;   /* a mod hides the Blitz Gun's flash */
static int s_env = -1; /* OPENRAC_BLITZ_QUIET */
static int s_log = -1; /* OPENRAC_BLITZ_LOG */

static int env_flag(int* cache, const char* name) {
    if (*cache < 0) {
        const char* v = openrac_env_string(name);
        *cache = v != NULL && v[0] != '\0' && strcmp(v, "0") != 0;
    }
    return *cache;
}

int rac2_weapon_flash_hide(int item, int hide) {
    if (item != BLITZ_ITEM) {
        return -1;
    }
    s_hidden = hide != 0;
    return 0;
}

static int in_ram(gaddr a) {
    a &= 0x1FFFFFFFu;
    return a >= 0x00100000u && a < openrac_guest_ram_size;
}

/* Before the game's update: in state 6, the blast's timers to 0 (`cannon`: the Blitz Cannon's layout). */
static void before(gaddr moby, int cannon, int* state) {
    *state = moby != 0 ? GREF(uint8_t, moby + MOBY_STATE) : -1;
    if (*state != STATE_AFTER || !(s_hidden || env_flag(&s_env, "OPENRAC_BLITZ_QUIET"))) {
        return;
    }
    const gaddr pv = GREF(gaddr, moby + MOBY_PVARS);
    if (pv == 0 || !in_ram(pv)) {
        return;
    }
    const int running = GREF(int16_t, pv + 8u) != 0 || GREF(int16_t, pv + 0xAu) != 0
                        || (cannon ? GREF(int32_t, pv + 0x28u) != 0 || GREF(int32_t, pv + 0x44u) != 0
                                   : GREF(int32_t, pv + 0x40u) != 0);
    if (!running) {
        return;
    }
    GREF(int16_t, pv + 8u) = 0;
    GREF(int16_t, pv + 0xAu) = 0;
    if (cannon) {
        GREF(int32_t, pv + 0x28u) = 0;
        GREF(int32_t, pv + 0x44u) = 0;
    } else {
        GREF(int32_t, pv + 0x40u) = 0;
    }
    if (env_flag(&s_log, "OPENRAC_BLITZ_LOG")) {
        fprintf(stderr, "[blitz] gun %08x class %d: the blast's ring and screen flash taken out (flash hidden)\n",
                (unsigned)moby, (int)GREF(int16_t, moby + 0xAAu));
    }
}

static void after(gaddr moby, int state) {
    if (env_flag(&s_log, "OPENRAC_BLITZ_LOG") && moby != 0) {
        const int now = GREF(uint8_t, moby + MOBY_STATE);
        if (now != state) {
            fprintf(stderr, "[blitz] gun %08x class %d state %d -> %d%s\n", (unsigned)moby, (int)GREF(int16_t, moby + 0xAAu),
                    state, now, s_hidden ? " (flash hidden)" : "");
        }
    }
}

void func_L00_003A53E8__game(gaddr moby); /* blitz_gun_update */
void func_L00_003A53E8(gaddr moby) {
    int state;
    before(moby, 0, &state);
    func_L00_003A53E8__game(moby);
    after(moby, state);
}

void func_L00_003D1D28__game(gaddr moby); /* UpdateSpreadWeapon (the Blitz Cannon) */
void func_L00_003D1D28(gaddr moby) {
    int state;
    before(moby, 1, &state);
    func_L00_003D1D28__game(moby);
    after(moby, state);
}

#else /* another release: not written for it yet */

int rac2_weapon_flash_hide(int item, int hide) {
    (void)item;
    (void)hide;
    return -1;
}

#endif
