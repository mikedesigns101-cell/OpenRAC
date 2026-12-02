/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: the hero's weapons aimed by a mod (openrac_api.hero_aim_set, OpenRAC Commando's
 * interface 1.140), for a shooter's reticle; and the game's own line query for the mods
 * (openrac_api.collision_line, which Going Commando answers from 1.140).
 *
 * The aim. The weapons that lock on by themselves ask moby_get_or_find_target (func_L00_00324D18,
 * src/levels/shared/L00_00324D18.c) from the hero: the hero's own target (his record +0x1450) if it
 * lives, else the best in a cone around the hero's aim (SelectBestTargetInCone). lancer_update
 * (func_L00_003A6C30) asks it from a point 0.75 over the hero's feet along his up, with his aim's
 * angles (+0x778 yaw, +0x774 pitch) and its 45 and 35 degree arcs, and locks what it answers twice
 * in a row after its own delay; a drone (the Synthenoid's) asks it from where it flies. While a mod
 * holds the aim, an ask from within 1.2 units of the hero answers the mod's target (a live moby of
 * the table) or none: the hero's weapons lock on what the reticle chose and on nothing else. The
 * lock's delay, range check and marker are the game's.
 * A Lancer's (or Heavy Lancer's) bullet made with no target flies along the hero's aim vector (+0x760,
 * CreateTargetedMovingEffect), and the gun keeps a lock it took while the moby stays drawn, also when
 * it went round behind the hero (a bullet flew backwards in Maktar): weapon_shots.c turns a bullet of
 * the hero's made on any target but the mod's at the mod's point, from where it starts, at its own
 * speed, homing on the mod's target or on nothing (rac2_hero_aim_point, rac2_hero_aim_target). The
 * other weapons keep the game's aim: the hero's facing, which a mod turns itself.
 *
 * Written for v1.01 alone (the mod that asks is too); the other releases answer 0.
 */
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "game_protos.h"
#include "openrac/ee.h"
#include "openrac/ee_ops.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "rac2.h"
#define RAC2_MOBY_TARGET_RECORD func_002AB1F0
#include "moby_checks.h"

#if defined(RAC2_PRIMARY)

#define HERO_POS OPENRAC_DATA(RAC2_g_heroPos)
#define MOBY_BASE OPENRAC_DATA(RAC2_g_mobyTableBase)
#define MOBY_SIZE 0x100u
/* How near the hero an ask of moby_get_or_find_target is his own (the Lancer's: 0.75). */
#define HERO_REACH 1.2f

static struct {
    int on;
    uint32_t loads;
    float point[3];
    int32_t slot;
} aim;

int rac2_hero_aim_set(int on, const float point[3], int32_t target_slot) {
    if (!on) {
        aim.on = 0;
        return 1;
    }
    if (openrac_game_loaded_overlay() < 0 || point == NULL) {
        return 0;
    }
    memcpy(aim.point, point, sizeof aim.point);
    aim.slot = target_slot;
    aim.loads = rac2_program_loads();
    aim.on = 1;
    return 1;
}

/* The mod's aim holds now: set for this load of the level, in play. */
static int aiming(void) {
    if (aim.on && aim.loads != rac2_program_loads()) {
        aim.on = 0;
    }
    return aim.on && rac2_in_play();
}

int rac2_hero_aim_point(float out[3]) {
    if (!aiming()) {
        return 0;
    }
    memcpy(out, aim.point, sizeof aim.point);
    return 1;
}

/* The mod's target: a live moby of the table, or 0. */
static gaddr aim_target(void) {
    if (aim.slot < 0) {
        return 0;
    }
    const gaddr m = GREF(gaddr, MOBY_BASE) + (gaddr)aim.slot * MOBY_SIZE;
    return rac2_moby_live(m) ? m : 0;
}

gaddr rac2_hero_aim_target(void) {
    return aiming() ? aim_target() : 0;
}

/* moby_get_or_find_target: from the hero, the mod's target while it holds the aim. */
gaddr func_L00_00324D18(gaddr origin, gaddr direction, float a, float b, float c, float d, float e,
                        gaddr flag) {
    if (aiming() && origin != 0) {
        const float* hero = (const float*)G(HERO_POS);
        const float* o = (const float*)G(origin);
        const float dx = o[0] - hero[0], dy = o[1] - hero[1], dz = o[2] - hero[2];
        if (dx * dx + dy * dy + dz * dz < HERO_REACH * HERO_REACH) {
            return aim_target();
        }
    }
    return func_L00_00324D18__game(origin, direction, a, b, c, d, e, flag);
}

/* hud_add_moby_marker (func_00273318): the markers the hero's gun puts on its lock and on itself
 * (lancer_update: a green ring on the target it locked; the Seeker's, the Minirocket's...) are left out
 * while a mod aims his weapons: the mod draws its own reticle and lock marker (Deadlocked's, in the
 * mod's aim), and the game's green ring went on top of them. Every other marker is the game's. */
void func_00273318(gaddr moby, float alpha, unsigned int rgba, gaddr at, int kind, float a5, int a6, float a7,
                   int a8) {
    /* the moby in his hand: his item slot 0's, +0x1220 of his record (weapon_culling.c's HAND_MOBY) */
    if (moby != 0 && aiming() && moby == GREF(gaddr, RAC2_g_heroPos - 0x80u + 0x1220u)) {
        return;
    }
    func_00273318__game(moby, alpha, rgba, at, kind, a5, a6, a7, a8);
}

/* The game's own line query for a mod: CollLine (func_002761F8) as the game's shots and sights call
 * it (mode 0: the level and the mobys), its result (g_collision_hit, D_001BAF80: +0x18 the moby hit, 0
 * for the level; +0x20 the point; +0x40 the face's normal) read and then put back as it was, and
 * VU0's registers too (CollLine is hand-written on them), so the game sees nothing of it. Without
 * `mobys`, a moby on the line is passed over (up to 8, each from a little past it); without `level`,
 * a hit of the level ends the query with none. 1 for a hit, 0 for none or outside a level. */
#define COLL_RESULT OPENRAC_DATA(RAC2_ADDR(0x001BAF80u))
#define COLL_RESULT_BYTES 0x50u
#define COLL_HIT_MOBY 0x18u
#define COLL_HIT_POINT 0x20u
#define COLL_HIT_NORMAL 0x40u
#define LINE_PAST_MOBYS 8
#define LINE_NUDGE 0.05f

int rac2_collision_line(const float from[3], const float to[3], int level, int mobys, uint32_t ignore,
                        float point[3], float normal[3], int32_t* surface, uint32_t* moby) {
    if (openrac_game_loaded_overlay() < 0 || (!level && !mobys)) {
        return 0;
    }
    uint8_t kept[COLL_RESULT_BYTES];
    memcpy(kept, G(COLL_RESULT), sizeof kept);
    openrac_vu0_state vu;
    memcpy(&vu, OPENRAC_VU0, sizeof vu);
    GFRAME(line, 32);
    for (unsigned c = 0; c < 3; ++c) {
        GREF(float, line + 4u * c) = from[c];
        GREF(float, line + 16u + 4u * c) = to[c];
    }
    GREF(float, line + 12u) = 0.0f;
    GREF(float, line + 28u) = 0.0f;
    float d[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    const float length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    gaddr skip = ignore;
    int found = 0;
    /* `level` 2 (OPENRAC_LINE_CAMERA): the mask the game's follow camera tests its line with
     * (g_cam_collision_line_mask, D_L00_001B184C, cam_follow's CollLine in L00_004224D0.c), what
     * blocks its eye; else 0, as the game's shots and sights. */
    const int mode = level == 2 ? GREF(int32_t, OPENRAC_LDATA(0, RAC2_LADDR(00, 0x001B184Cu))) : 0;
    for (int tries = 0; tries <= LINE_PAST_MOBYS; ++tries) {
        if (func_002761F8(line, line + 16u, mode, skip, 0) == 0) {
            break;
        }
        const gaddr hit = GREF(gaddr, COLL_RESULT + COLL_HIT_MOBY);
        if ((hit == 0 && level) || (hit != 0 && mobys)) {
            for (unsigned c = 0; c < 3; ++c) {
                point[c] = GREF(float, COLL_RESULT + COLL_HIT_POINT + 4u * c);
                normal[c] = GREF(float, COLL_RESULT + COLL_HIT_NORMAL + 4u * c);
            }
            *surface = hit == 0 ? func_00278E78() : -1;
            *moby = hit;
            found = 1;
            break;
        }
        if (hit == 0) {
            break; /* the level, not asked for: nothing past it is seen */
        }
        skip = hit;
        for (unsigned c = 0; c < 3; ++c) {
            const float on = length > 0.0f ? d[c] / length * LINE_NUDGE : 0.0f;
            GREF(float, line + 4u * c) = GREF(float, COLL_RESULT + COLL_HIT_POINT + 4u * c) + on;
        }
    }
    memcpy(G(COLL_RESULT), kept, sizeof kept);
    memcpy(OPENRAC_VU0, &vu, sizeof vu);
    return found;
}

#else /* another release: not written for it yet */

int rac2_hero_aim_set(int on, const float point[3], int32_t target_slot) {
    (void)on;
    (void)point;
    (void)target_slot;
    return 0;
}

int rac2_hero_aim_point(float out[3]) {
    (void)out;
    return 0;
}

gaddr rac2_hero_aim_target(void) {
    return 0;
}

int rac2_collision_line(const float from[3], const float to[3], int level, int mobys, uint32_t ignore,
                        float point[3], float normal[3], int32_t* surface, uint32_t* moby) {
    (void)from, (void)to, (void)level, (void)mobys, (void)ignore, (void)point, (void)normal;
    (void)surface, (void)moby;
    return 0;
}

#endif
