/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: OpenRAC Commando's 1.136 and 1.138. A moby the game brings into play while a level
 * runs told to the mods before it is drawn (openrac_game_moby_born), and an enemy's health read and
 * set (openrac_game_play.moby_health).
 *
 * Born (1.136). Two ways the game brings an enemy in:
 *
 *   - Made: CreateMoby (func_0029EFD0, wrapped in weapon_shots.c) from a moby's update or a level's
 *     script (a spawner's waves, reinforcements, the parts a moby makes as it starts). The maker
 *     fills the new moby's pvars and place after CreateMoby returns and the class's own update
 *     starts it (state 0) at its first run, so the mods are told right after that first update, in
 *     the moby loop (func_L00_0032CF60, weapon_shots.c), before its cells are set and before the
 *     frame draws it: what a mod sets then (its look, its health, its scale) is what the player
 *     first sees. A moby the loop never runs (flag 0x200 of +0x34: a part its owner drives) is told
 *     at the next loop's start. Only mobys of the kind the bestiary counts (class +0x46 is 5): a
 *     shot's blast, debris and bolts are not told. The port's own (copies, solids, a mod's moby_create
 *     or moby_spawn, the figures, foreign classes) go through CreateMoby with rac2_port_creating up
 *     and are not told: the mod that asked knows them.
 *   - Sent into a wave: an arena of rac2_copy_arenas (Maktar's) draws its waves from a reserve of
 *     placed enemies. Its controller claims one (state `dormant` to the pod's `held`) in its own
 *     update, so after each update of a controller or a pod, and at each loop's start, the reserve's
 *     members (and the copies of them the port made) are looked at: one that has left `dormant` for
 *     a live state is told. A beaten member goes back to the reserve and is told again when it comes
 *     out (its count, `times`, grows).
 *
 * Nothing here writes the game's memory: with no mod listening (openrac_game_moby_born NULL) nothing
 * is noted either. What the mods may change on a born moby without breaking what made it: its look
 * (moby_model_slot, prop_attach, layers), its health (moby_health), its scale (moby_edit's path,
 * moby_transform). Not its class, its state, its owner (+0xB8) or its pvars' wave mark (+0x20):
 * the arena's claims go by class and its wave ends by the marks.
 *
 * Health (1.138): an enemy's pvars start with the address of its health block (the float the hits
 * take away from, then the float it started from: enemy_init writes both, scaled by the challenge
 * mode's multiplier). The block is the moby's own when it lies in its pvars (the level's block for a
 * placed one, a copy's own, a spawned one's 0x80 bytes). */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "enemy_copies.h"
#include "game_protos.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "rac2.h"

#define MOBY_SIZE 0x100u
#define MOBY_POS 0x10u
#define MOBY_STATE 0x20u
#define MOBY_CLASS 0x24u
#define MOBY_FLAGS 0x34u
#define MOBY_PVARS 0x68u
#define MOBY_OCLASS 0xAAu
#define FLAG_NOT_RUN 0x200u
#define CLASS_KIND 0x46u
#define KIND_ENEMY 5
#define SLOT_PVARS 0x80u

#define TABLE_BASE OPENRAC_DATA(RAC2_g_mobyTableBase)
#define TABLE_DYNAMIC OPENRAC_DATA(RAC2_g_mobyTableBase + 4u)
#define TABLE_END OPENRAC_DATA(RAC2_g_mobyTableEnd)

/* The slots tracked: the placed ones (4096 at most) and the pool's spare ones with a raise. */
#define BORN_SLOTS 12288
/* The members of the arenas' reserves (and their copies) watched in one load. */
#define BORN_MEMBERS 512

int rac2_port_creating;

gaddr rac2_port_create(int oclass) {
    ++rac2_port_creating;
    const gaddr m = func_0029EFD0(oclass);
    --rac2_port_creating;
    return m;
}

enum { BORN_NONE = 0, BORN_MADE = 1 };

static struct {
    uint32_t loads;
    uint32_t ticks;
    uint8_t pending[BORN_SLOTS];
    uint32_t made_tick[BORN_SLOTS];
    int16_t creator[BORN_SLOTS];
    gaddr address[BORN_SLOTS];
    uint8_t times[BORN_SLOTS];
    int pending_count;
    /* The arenas' members watched: their slot, the state they had, their reserve's state. */
    int members;
    int16_t member_slot[BORN_MEMBERS];
    uint8_t member_was[BORN_MEMBERS];
    uint8_t member_dormant[BORN_MEMBERS];
    uint8_t member_held[BORN_MEMBERS];
    uint8_t members_found;
    uint32_t looks;
    /* The arenas' controllers' and pods' classes this load. */
    int16_t keys[8];
    int key_count;
} born;

/* The level's table; 0 while a menu's is in its place (enemy_copies.h, rac2_level_mobys_on): the slots
 * kept here are the level's, and a menu's mobys are born to no mod. */
static int table(gaddr* base, gaddr* dynamic, gaddr* end) {
    if (!rac2_level_mobys_on()) {
        return 0;
    }
    *base = GREF(gaddr, TABLE_BASE);
    *dynamic = GREF(gaddr, TABLE_DYNAMIC);
    *end = GREF(gaddr, TABLE_END);
    return *base != 0 && *end > *base && (*end - *base) % MOBY_SIZE == 0 && *dynamic >= *base
           && *dynamic <= *end;
}

static int32_t slot_of(gaddr m) {
    gaddr base, dynamic, end;
    if (m == 0 || !table(&base, &dynamic, &end) || m < base || m >= end
        || (m - base) % MOBY_SIZE != 0) {
        return -1;
    }
    const uint32_t s = (m - base) / MOBY_SIZE;
    return s < BORN_SLOTS ? (int32_t)s : -1;
}

static void fresh_load(void) {
    const uint32_t now = rac2_program_loads();
    if (born.loads == now) {
        return;
    }
    memset(&born, 0, sizeof born);
    born.loads = now;
}

static int enemy_kind(gaddr m) {
    const gaddr cls = GREF(gaddr, m + MOBY_CLASS);
    return cls != 0 && cls >= 0x00100000u && cls < openrac_guest_ram_size
           && GREF(int16_t, cls + CLASS_KIND) == KIND_ENEMY;
}

static void tell(int32_t slot, gaddr m, int reason, int32_t creator) {
    if (openrac_game_moby_born == NULL || slot < 0 || slot >= BORN_SLOTS) {
        return;
    }
    if (reason != OPENRAC_GAME_BORN_RELEASED && born.times[slot] < 255) {
        ++born.times[slot];
    }
    openrac_game_moby_born(slot, GREF(int16_t, m + MOBY_OCLASS), reason, creator, born.times[slot]);
}

void rac2_born_created(gaddr m, gaddr creator) {
    if (openrac_game_moby_born == NULL || rac2_port_creating > 0 || m == 0) {
        return;
    }
    fresh_load();
    const int32_t slot = slot_of(m);
    if (slot < 0 || !enemy_kind(m)) {
        return;
    }
    if (!born.pending[slot]) {
        ++born.pending_count;
    }
    born.pending[slot] = BORN_MADE;
    born.made_tick[slot] = born.ticks;
    born.address[slot] = m;
    born.creator[slot] = (int16_t)slot_of(creator);
    /* A new moby in the slot: it has been born no time yet. */
    born.times[slot] = 0;
}

static void deliver_made(int32_t slot) {
    const gaddr m = born.address[slot];
    born.pending[slot] = BORN_NONE;
    --born.pending_count;
    if (GREF(uint8_t, m + MOBY_STATE) >= 0x80u || !enemy_kind(m)) {
        return;
    }
    tell(slot, m, OPENRAC_GAME_BORN_MADE, born.creator[slot]);
}

/* Arenas whose reserves are only watched for births (no copies of their members: enemy_copies.c's
 * rac2_copy_arenas has their pods' layout, these do not). Joba's (src/levels/11_joba): its controller,
 * class 3466 (arena_controller_update, func_L11_0043E1A0), wakes the first member of a class in
 * state 1 on the group its pvars' +0xC0 names (arena_activate_fighter_of_class, func_L11_00440790)
 * and hands it to a squad slot's pod (moby_attach_child_first_free_slot: state 2) or starts it at
 * once (arena_place_and_start_fighter: the class's own init). Its six fighter classes are placed in
 * that group only. */
static const struct {
    int16_t controller;
    uint8_t dormant, held;
    int16_t members[6];
} born_arenas[] = {
    {3466, 1, 2, {3575, 3535, 3572, 3480, 3577, 3383}},
};

/* The row of born_arenas whose member `oclass` is, its controller live in the level; -1 none. */
static int born_arena_row(gaddr base, gaddr dynamic, int16_t oclass) {
    for (unsigned r = 0; r < sizeof born_arenas / sizeof born_arenas[0]; ++r) {
        int member = 0;
        for (unsigned k = 0; k < 6; ++k) {
            member |= born_arenas[r].members[k] == oclass;
        }
        if (!member) {
            continue;
        }
        for (gaddr c = base; c < dynamic; c += MOBY_SIZE) {
            if (GREF(uint8_t, c + MOBY_STATE) < 0x80u
                && GREF(int16_t, c + MOBY_OCLASS) == born_arenas[r].controller) {
                return (int)r;
            }
        }
    }
    return -1;
}

/* The arenas' reserves of this load (their members and copies), found once the scan holds. */
static void find_members(void) {
    if (born.members_found) {
        return;
    }
    gaddr base, dynamic, end;
    if (!table(&base, &dynamic, &end)) {
        return;
    }
    int any = 0;
    for (gaddr m = base; m < end && GREF(uint8_t, m + MOBY_STATE) != 0xFFu; m += MOBY_SIZE) {
        uint8_t dormant = 0, held = 0;
        int16_t keys[2];
        if (GREF(uint8_t, m + MOBY_STATE) >= 0x80u) {
            continue;
        }
        if (rac2_copy_arena_of(m, &dormant, &held, keys) <= 0) {
            const int r = m < dynamic ? born_arena_row(base, dynamic, GREF(int16_t, m + MOBY_OCLASS)) : -1;
            if (r < 0) {
                continue;
            }
            dormant = born_arenas[r].dormant;
            held = born_arenas[r].held;
            keys[0] = keys[1] = born_arenas[r].controller;
        }
        any = 1;
        for (int k = 0; k < 2; ++k) {
            int known = 0;
            for (int j = 0; j < born.key_count; ++j) {
                known |= born.keys[j] == keys[k];
            }
            if (!known && born.key_count < 8) {
                born.keys[born.key_count++] = keys[k];
            }
        }
        if (born.members < BORN_MEMBERS) {
            const int i = born.members++;
            born.member_slot[i] = (int16_t)slot_of(m);
            born.member_was[i] = GREF(uint8_t, m + MOBY_STATE);
            born.member_dormant[i] = dormant;
            born.member_held[i] = held;
        }
    }
    /* None yet (the scan of the level's file not made, or no arena here): looked for again a few
     * times as the level starts, then given up for this load. */
    if (any || ++born.looks > 16) {
        born.members_found = 1;
    }
}

/* A copy of an arena's member the port made since the members were found: watched too. */
void rac2_born_copy_made(gaddr m) {
    if (openrac_game_moby_born == NULL || !born.members_found || born.loads != rac2_program_loads()) {
        return;
    }
    uint8_t dormant = 0, held = 0;
    int16_t keys[2];
    if (rac2_copy_arena_of(m, &dormant, &held, keys) <= 0 || born.members >= BORN_MEMBERS) {
        return;
    }
    const int i = born.members++;
    born.member_slot[i] = (int16_t)slot_of(m);
    born.member_was[i] = GREF(uint8_t, m + MOBY_STATE);
    born.member_dormant[i] = dormant;
    born.member_held[i] = held;
}

static void watch_members(void) {
    gaddr base, dynamic, end;
    if (born.members == 0 || !table(&base, &dynamic, &end)) {
        return;
    }
    for (int i = 0; i < born.members; ++i) {
        const int32_t slot = born.member_slot[i];
        if (slot < 0) {
            continue;
        }
        const gaddr m = base + (gaddr)slot * MOBY_SIZE;
        if (m >= end) {
            continue;
        }
        const uint8_t now = GREF(uint8_t, m + MOBY_STATE);
        const uint8_t was = born.member_was[i];
        born.member_was[i] = now;
        /* Out of the reserve into a live state; a challenge's start puts every member back to 0 a
         * moment (arena_start_enemy_tally) before the reserve's state again: not a birth. */
        if (was == born.member_dormant[i] && now != was && now != 0 && now < 0x80u) {
            tell(slot, m, OPENRAC_GAME_BORN_WAVE, -1);
        }
        /* Let go by its pod into the fight: the class's own setup (armed_enemy_setup, actor_revive...)
         * has just given it its health again. */
        if (was == born.member_held[i] && now != was && now != born.member_dormant[i] && now != 0
            && now < 0x80u) {
            tell(slot, m, OPENRAC_GAME_BORN_RELEASED, -1);
        }
    }
}

void rac2_born_loop_start(void) {
    if (openrac_game_moby_born == NULL) {
        return;
    }
    fresh_load();
    ++born.ticks;
    find_members();
    watch_members();
    if (born.pending_count <= 0) {
        return;
    }
    /* Made before the last loop and not run since (a part its owner drives): told now. */
    for (int32_t s = 0; s < BORN_SLOTS && born.pending_count > 0; ++s) {
        if (born.pending[s] && born.made_tick[s] + 1u < born.ticks) {
            deliver_made(s);
        }
    }
}

/* Once a frame (play.c's rac2_play_frame): the arenas' members looked at again, should the moby
 * loop not have run this frame. */
void rac2_born_frame(void) {
    if (openrac_game_moby_born == NULL) {
        return;
    }
    fresh_load();
    find_members();
    watch_members();
}

void rac2_born_after_update(gaddr object) {
    if (openrac_game_moby_born == NULL || born.loads != rac2_program_loads()) {
        return;
    }
    if (born.pending_count > 0) {
        const int32_t slot = slot_of(object);
        if (slot >= 0 && born.pending[slot] && born.address[slot] == object) {
            deliver_made(slot);
        }
    }
    if (born.members > 0 && born.key_count > 0) {
        const int16_t oclass = GREF(int16_t, object + MOBY_OCLASS);
        for (int j = 0; j < born.key_count; ++j) {
            if (born.keys[j] == oclass) {
                watch_members();
                break;
            }
        }
    }
}

/* ---- Health (1.138) ---- */

int rac2_moby_health(int32_t slot, float set, float out[2]) {
    gaddr base, dynamic, end;
    if (slot < 0 || !table(&base, &dynamic, &end)) {
        return -1;
    }
    const gaddr m = base + (gaddr)slot * MOBY_SIZE;
    if (m >= end || GREF(uint8_t, m + MOBY_STATE) >= 0x80u || !enemy_kind(m)) {
        return -1;
    }
    /* A copy's pvars are the port's (its room is past the game's RAM); any other moby's are in the
     * game's RAM, its own block's bytes as the level's file or CreateMoby gave them. */
    uint32_t bytes = 0;
    gaddr pvars = rac2_copy_pvars(m, &bytes);
    if (pvars == 0) {
        pvars = GREF(gaddr, m + MOBY_PVARS);
        bytes = m < dynamic ? rac2_placed_pvars_bytes(m) : SLOT_PVARS;
        if (pvars < 0x00100000u || bytes < 8u || pvars >= openrac_guest_ram_size
            || bytes > openrac_guest_ram_size - pvars) {
            return -1;
        }
    }
    const gaddr block = GREF(gaddr, pvars);
    if (block <= pvars || block + 8u > pvars + bytes) {
        return -1;
    }
    if (set > 0.0f && isfinite(set)) {
        /* The second float is the health it started from only where the class keeps one (at least
         * the health it has: the Brute's); Maktar's arena gladiators keep 0 there. */
        const float base = GREF(float, block + 4u);
        if (base > 0.0f && base >= GREF(float, block)) {
            GREF(float, block + 4u) = set;
        }
        GREF(float, block) = set;
    }
    if (out != NULL) {
        out[0] = GREF(float, block);
        out[1] = GREF(float, block + 4u);
    }
    return 0;
}
