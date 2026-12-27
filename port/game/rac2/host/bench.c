/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: what OpenRAC Commando's interfaces 1.130 to 1.134 need of the game, for a level
 * editor's recipes (CommandoBench): solid props, mobys of a loaded class made anywhere, the level's
 * own mobys turned, scaled, hidden, and any moby's own animations asked for and played.
 *
 * Solids (1.130, openrac_api.prop_solid). A moby's collision is its class's blob (class +0x10,
 * the moby's +0x98): primitives, then 8-byte vertices (three s16 in 1/1024 of a unit, in the moby's
 * rows times its scale), then 4-byte faces (three u8 vertex indices and the type byte the level's
 * own faces carry), as docs/engine/formats/MOBY.md section 8 reads it and collision_triangles.c
 * walks it. The game's queries (the hero's capsule passes, his ground probe, shots, the camera)
 * test the faces of every live moby with a blob in the moby cells near them (MobyUpdateCell,
 * func_002A0F48), the same as a crate's or a ship's. So a solid is a moby made for it: a slot of the
 * hero's class (loaded in every level), with no update (+0x64 0), never drawn (alpha 0, draw distance
 * 0), its animation and matrix left alone (flags 0x40 and 0x4), identity rows and scale 1, and a
 * blob of the port's own, with no primitives, in memory of the port's (openrac_guest_static). The mod
 * gives the faces in the world's axes around an origin; each vertex within SOLID_REACH units of it
 * on every axis (the s16's range). Its bounding sphere (+0x00, 1/1024 units) holds every vertex, so
 * the cells and the distance tests find it; the game computes it (func_002A0F48) from the bound it
 * keeps at +0x80 while +0x61 names the seq in play, else from the hero's class (5.8 units), so the
 * solid's own is kept there. To a mod's queries (collision_triangles, collision_line) its faces are
 * the level's, not a moby's (rac2_added_ground). A level load frees it with the table; the mods'
 * layer makes it again (rac2_solid_alive).
 *
 * Mobys made anywhere (1.131, moby_create): a copy of a placed moby of the class (enemy_copies.c's,
 * which moves its pointers, pvars and parts), at the template's own place, then moved where the mod
 * asks with moby_relocate's path (moby_relocate.c: sphere, homes, cells, the floor). A class with no
 * placed moby to copy is made bare (CreateMoby, its 0x80 bytes of pvars zeroed) only when the mod
 * asks: a class whose update reads its level data then has nothing to read.
 *
 * The level's own mobys (1.132, moby_edit; the mods' layer finds them by uid and applies the edit
 * at each load): turned (+0xF0, the game rebuilds the rows), scaled (+0x2C, the sphere's radius with
 * it), or hidden: flag 0x1 (drawing), no collision (+0x98 0) and no update (+0x64 0), the slot kept.
 *
 * Animations (1.134, moby_anim_info and moby_play_anim): a class's seqs (+0x0C count, +0x48 table, a
 * seq's frame count at +0x10), started as the game's mobys start theirs (func_002A7470 blended,
 * func_002A7398 at once). The hero's class keeps its frames packed (play.c seq_plain): his own
 * update unpacks them, so his seqs are hero_play_anim's. A kept one is started again each tick
 * (rac2_bench_tick) while the moby's own update asks for another. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "enemy_copies.h"
#include "game_protos.h"
/* hostgen names a release's function in the .c files only (moby_checks.h). */
#define RAC2_MOBY_TARGET_RECORD func_002AB1F0
#include "moby_checks.h"
#include "openrac/game_host.h"
#include "openrac/guest.h"
#include "rac2.h"

#define MOBY_SIZE 0x100u
#define MOBY_SPHERE 0x00u
#define MOBY_POS 0x10u
#define MOBY_STATE 0x20u
#define MOBY_ALPHA 0x23u
#define MOBY_CLASS 0x24u
#define MOBY_SCALE 0x2Cu
#define MOBY_UPDATE_DIST 0x30u
#define MOBY_DRAWN 0x31u
#define MOBY_DRAW_DIST 0x32u
#define MOBY_FLAGS 0x34u
#define MOBY_FRAME 0x40u
#define MOBY_SEQ 0x42u
#define MOBY_TARGET_SEQ 0x43u
#define MOBY_ANIM_SPEED 0x48u
#define MOBY_FRAME_NOW 0x58u
#define MOBY_FRAME_NEXT 0x5Cu
#define MOBY_UPDATE 0x64u
#define MOBY_PVARS 0x68u
#define MOBY_COLLISION 0x98u
#define MOBY_OCLASS 0xAAu
#define MOBY_ROWS 0xC0u
#define MOBY_ROT 0xF0u
/* The bound the sphere comes from (x, y, z, radius: 1/1024 of the moby's rows) and the seq it is of. */
#define MOBY_BOUND 0x80u
#define MOBY_BOUND_SEQ 0x61u

#define FLAG_HIDDEN_BY_MOD 0x1u
#define FLAG_KEEP_MATRIX 0x4u
#define FLAG_NO_ANIMATION 0x40u

#define CLASS_COLLISION 0x10u
#define CLASS_SEQ_COUNT 0x0Cu
#define CLASS_SEQS 0x48u
#define SEQ_FRAMES 0x10u
#define SEQ_FRAME_TABLE 0x1Cu

/* moby_relocate's flags (openrac_mod.h OPENRAC_RELOCATE_*). */
#define RELOCATE_HOMES 0x1u
#define RELOCATE_ANYWHERE 0x8u

#define TABLE_BASE OPENRAC_DATA(RAC2_g_mobyTableBase)
#define TABLE_DYNAMIC OPENRAC_DATA(RAC2_g_mobyTableBase + 4u)
#define TABLE_END OPENRAC_DATA(RAC2_g_mobyTableEnd)

static int bench_table(rac2_moby_table* t) {
    t->base = GREF(gaddr, TABLE_BASE);
    t->dynamic = GREF(gaddr, TABLE_DYNAMIC);
    t->end = GREF(gaddr, TABLE_END);
    return t->base != 0 && t->end > t->base && (t->end - t->base) % MOBY_SIZE == 0
           && t->dynamic >= t->base && t->dynamic <= t->end;
}

static gaddr bench_hero(void) {
    return openrac_game_play_host != NULL && openrac_game_play_host->hero_moby != NULL
               ? openrac_game_play_host->hero_moby()
               : 0;
}

/* The live moby in `slot`, 0 for none (or no level). */
static gaddr live_slot(int32_t slot) {
    rac2_moby_table t;
    if (slot < 0 || bench_hero() == 0 || !bench_table(&t)) {
        return 0;
    }
    const gaddr m = t.base + (gaddr)slot * MOBY_SIZE;
    return m < t.end && GREF(uint8_t, m + MOBY_STATE) < 0x80u ? m : 0;
}

static int32_t slot_of(gaddr m) {
    rac2_moby_table t;
    if (m == 0 || !bench_table(&t) || m < t.base || m >= t.end) {
        return -1;
    }
    return (int32_t)((m - t.base) / MOBY_SIZE);
}

/* ---- Solids (1.130) ---- */

#define SOLIDS_MAX 64
#define SOLID_VERTICES 256
#define SOLID_FACES 1024
#define SOLID_BLOB (0x10u + 8u * SOLID_VERTICES + 4u * SOLID_FACES)
#define SOLID_REACH 31.99f
#define SOLID_MARK 0x4F50534Cu /* "OPSL" in the carrier's pvars */

typedef struct {
    int used;
    uint32_t loads;
    gaddr moby;
} Solid;

static Solid s_solids[SOLIDS_MAX];
static gaddr s_solid_room;

static gaddr solid_blob(int id) {
    if (s_solid_room == 0) {
        s_solid_room = openrac_guest_static(SOLID_BLOB * SOLIDS_MAX);
    }
    return s_solid_room != 0 ? s_solid_room + SOLID_BLOB * (gaddr)id : 0;
}

int rac2_solid_alive(int id) {
    if (id < 0 || id >= SOLIDS_MAX || !s_solids[id].used) {
        return 0;
    }
    const Solid* s = &s_solids[id];
    const gaddr m = s->moby;
    /* With a menu open the table is the menu's (rac2_level_mobys_on) and the carrier still in the
     * level's: taken for gone, the solid was made again among the menu's mobys, and once more in the
     * level as the menu closed, a slot of the level's lost each time. */
    if (s->loads != rac2_program_loads() || !rac2_ram_at(m, MOBY_SIZE)
        || (rac2_level_mobys_on() && slot_of(m) < 0) || GREF(uint8_t, m + MOBY_STATE) >= 0x80u
        || GREF(gaddr, m + MOBY_COLLISION) != solid_blob(id)) {
        return 0;
    }
    const gaddr pvars = GREF(gaddr, m + MOBY_PVARS);
    return rac2_memory_at(pvars, 4u) && GREF(uint32_t, pvars) == SOLID_MARK;
}

/* A slot of the hero's class made into a solid's carrier, 0 for none free. */
static gaddr solid_carrier(void) {
    const gaddr hero = bench_hero();
    /* A menu open: the slot would be one of its own mobys (asked again, it is made once it closes). */
    if (hero == 0 || !rac2_level_mobys_on()) {
        return 0;
    }
    const gaddr m = rac2_port_create(GREF(int16_t, hero + MOBY_OCLASS));
    if (m == 0) {
        return 0;
    }
    if (GREF(gaddr, m + MOBY_CLASS) == 0) {
        func_0029F338(m);
        return 0;
    }
    GREF(gaddr, m + MOBY_UPDATE) = 0;
    GREF(gaddr, m + MOBY_COLLISION) = 0;
    GREF(uint16_t, m + MOBY_FLAGS) =
        (uint16_t)(GREF(uint16_t, m + MOBY_FLAGS) | FLAG_KEEP_MATRIX | FLAG_NO_ANIMATION);
    /* Never drawn; its frames the hero's (unpacked), never advanced. */
    GREF(uint8_t, m + MOBY_ALPHA) = 0;
    GREF(uint8_t, m + MOBY_DRAWN) = 0;
    GREF(int16_t, m + MOBY_DRAW_DIST) = 0;
    GREF(uint8_t, m + MOBY_UPDATE_DIST) = 0xFFu;
    GREF(gaddr, m + MOBY_FRAME_NOW) = GREF(gaddr, hero + MOBY_FRAME_NOW);
    GREF(gaddr, m + MOBY_FRAME_NEXT) = GREF(gaddr, hero + MOBY_FRAME_NEXT);
    GREF(float, m + MOBY_SCALE) = 1.0f;
    for (unsigned r = 0; r < 3; ++r) {
        for (unsigned c = 0; c < 4; ++c) {
            GREF(float, m + MOBY_ROWS + 0x10u * r + 4u * c) = r == c ? 1.0f : 0.0f;
        }
        GREF(float, m + MOBY_ROT + 4u * r) = 0.0f;
    }
    const gaddr pvars = GREF(gaddr, m + MOBY_PVARS);
    if (pvars != 0) {
        GREF(uint32_t, pvars) = SOLID_MARK;
    }
    return m;
}

int rac2_solid_remove(int id) {
    if (id < 0 || id >= SOLIDS_MAX || !s_solids[id].used) {
        return -1;
    }
    if (rac2_solid_alive(id)) {
        const gaddr m = s_solids[id].moby;
        GREF(gaddr, m + MOBY_COLLISION) = 0;
        GREF(uint32_t, GREF(gaddr, m + MOBY_PVARS)) = 0;
        func_0029F338(m);
    }
    memset(&s_solids[id], 0, sizeof s_solids[id]);
    return 0;
}

/* The game's face (v0, v1, v2) faces (v2 - v0) x (v1 - v0) (MOBY.md section 8); the mod's triangle
 * (a, b, c) faces (b - a) x (c - a), glTF's way: written as (a, c, b). */
int rac2_solid_set(
    int id,
    const float origin[3],
    const float* vertices,
    int vertex_count,
    const uint16_t* triangles,
    int triangle_count,
    int surface
) {
    if (bench_hero() == 0 || origin == NULL || vertices == NULL || triangles == NULL
        || vertex_count < 3 || vertex_count > SOLID_VERTICES || triangle_count < 1
        || triangle_count > SOLID_FACES || surface < 0 || surface > 0xFF) {
        return -1;
    }
    float radius = 0.0f;
    for (int i = 0; i < vertex_count * 3; ++i) {
        if (!isfinite(vertices[i]) || fabsf(vertices[i]) > SOLID_REACH) {
            return -1;
        }
    }
    for (int k = 0; k < 3; ++k) {
        if (!isfinite(origin[k])) {
            return -1;
        }
    }
    for (int i = 0; i < triangle_count * 3; ++i) {
        if (triangles[i] >= vertex_count) {
            return -1;
        }
    }
    for (int i = 0; i < vertex_count; ++i) {
        const float* v = vertices + 3 * i;
        const float d = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
        radius = d > radius ? d : radius;
    }
    if (id < 0) {
        for (int i = 0; i < SOLIDS_MAX && id < 0; ++i) {
            if (!s_solids[i].used || s_solids[i].loads != rac2_program_loads()) {
                id = i;
            }
        }
        if (id < 0) {
            return -1;
        }
        memset(&s_solids[id], 0, sizeof s_solids[id]);
    } else if (id >= SOLIDS_MAX) {
        return -1;
    }
    const gaddr blob = solid_blob(id);
    if (blob == 0) {
        return -1;
    }
    Solid* s = &s_solids[id];
    if (!rac2_solid_alive(id)) {
        s->moby = solid_carrier();
        if (s->moby == 0) {
            memset(s, 0, sizeof *s);
            return -1;
        }
        s->used = 1;
        s->loads = rac2_program_loads();
    }
    const gaddr m = s->moby;
    /* Out of the cells while its blob changes; back in at its new place below. */
    GREF(gaddr, m + MOBY_COLLISION) = 0;
    GREF(uint16_t, blob) = 0;
    GREF(uint16_t, blob + 2u) = 0;
    GREF(int32_t, blob + 4u) = 0;
    GREF(int32_t, blob + 8u) = 4 * triangle_count;
    GREF(int32_t, blob + 0xCu) = 8 * vertex_count;
    const gaddr verts = blob + 0x10u;
    for (int i = 0; i < vertex_count; ++i) {
        for (int k = 0; k < 3; ++k) {
            GREF(int16_t, verts + 8u * (gaddr)i + 2u * (gaddr)k) =
                (int16_t)lrintf(vertices[3 * i + k] * 1024.0f);
        }
        GREF(int16_t, verts + 8u * (gaddr)i + 6u) = 0;
    }
    const gaddr faces = verts + 8u * (gaddr)vertex_count;
    for (int i = 0; i < triangle_count; ++i) {
        GREF(uint8_t, faces + 4u * (gaddr)i) = (uint8_t)triangles[3 * i];
        GREF(uint8_t, faces + 4u * (gaddr)i + 1u) = (uint8_t)triangles[3 * i + 2];
        GREF(uint8_t, faces + 4u * (gaddr)i + 2u) = (uint8_t)triangles[3 * i + 1];
        GREF(uint8_t, faces + 4u * (gaddr)i + 3u) = (uint8_t)surface;
    }
    for (unsigned k = 0; k < 3; ++k) {
        GREF(float, m + MOBY_POS + 4u * k) = origin[k];
        GREF(float, m + MOBY_BOUND + 4u * k) = 0.0f;
    }
    GREF(float, m + MOBY_POS + 12u) = 1.0f;
    /* func_002A0F48 writes the sphere from this bound, here and whenever the game asks again. */
    GREF(float, m + MOBY_BOUND + 12u) = (radius + 0.5f) * 1024.0f;
    GREF(uint8_t, m + MOBY_TARGET_SEQ) = GREF(uint8_t, m + MOBY_SEQ);
    GREF(uint8_t, m + MOBY_BOUND_SEQ) = GREF(uint8_t, m + MOBY_SEQ);
    GREF(gaddr, m + MOBY_COLLISION) = blob;
    func_002A0F48(m);
    return id;
}

/* ---- Mobys made anywhere (1.131) ---- */

/* rac2_moby_create's answers past a slot: OPENRAC_CREATE_* of openrac_mod.h. */
#define CREATE_NO_CLASS (-30)
#define CREATE_NO_TEMPLATE (-31)
#define CREATE_NOT_COPYABLE (-32)
#define CREATE_NO_ROOM (-33)
#define CREATE_NO_FLOOR (-20)
/* Its flags (OPENRAC_CREATE_*). */
#define CREATE_BARE 0x1u
#define CREATE_ON_FLOOR 0x2u
#define CREATE_FREE 0x4u
#define CREATE_WAKE 0x8u
/* 1.137: a scripted or listed placed moby, or a live spawned one (`like`), as the template of a
 * detached copy (enemy_copies.h RAC2_COPY_ALLOW_*). */
#define CREATE_SCRIPTED 0x10u
#define CREATE_LISTED 0x20u
#define CREATE_LIVE 0x40u

/* The first placed live moby of `oclass` the copies may take (any kind), 0 for none; *why the
 * first refusal seen. */
static uint32_t allow_of(uint32_t flags) {
    return ((flags & CREATE_SCRIPTED) != 0 ? RAC2_COPY_ALLOW_SCRIPTED : 0u)
           | ((flags & CREATE_LISTED) != 0 ? RAC2_COPY_ALLOW_LISTED : 0u)
           | ((flags & CREATE_LIVE) != 0 ? RAC2_COPY_ALLOW_LIVE : 0u);
}

/* Whether a placed moby's verdict lets it be a template with `allow` (1.137). */
static int may_template(int verdict, uint32_t allow) {
    return verdict == RAC2_COPY_OK
           || (verdict == RAC2_COPY_SCRIPTED && (allow & RAC2_COPY_ALLOW_SCRIPTED) != 0)
           || (verdict == RAC2_COPY_NOT_PLACED && (allow & RAC2_COPY_ALLOW_SCRIPTED) != 0)
           || (verdict == RAC2_COPY_LISTED && (allow & RAC2_COPY_ALLOW_LISTED) != 0);
}

static gaddr template_of(const rac2_moby_table* t, int32_t oclass, int* why, uint32_t allow) {
    *why = CREATE_NO_TEMPLATE;
    /* A copyable one first; then, with `allow`, a scripted or listed one; then a live spawned one. */
    for (int pass = 0; pass < (allow != 0 ? 2 : 1); ++pass) {
        for (gaddr m = t->base; m < t->dynamic; m += MOBY_SIZE) {
            if (GREF(uint8_t, m + MOBY_STATE) >= 0x80u || GREF(int16_t, m + MOBY_OCLASS) != oclass) {
                continue;
            }
            const int verdict = rac2_copy_check_any(t, m);
            if (pass == 0 ? verdict == RAC2_COPY_OK : may_template(verdict, allow)) {
                return m;
            }
            *why = CREATE_NOT_COPYABLE;
        }
    }
    if ((allow & RAC2_COPY_ALLOW_LIVE) != 0) {
        for (gaddr m = t->dynamic; m < t->end && GREF(uint8_t, m + MOBY_STATE) != 0xFFu; m += MOBY_SIZE) {
            if (GREF(uint8_t, m + MOBY_STATE) < 0x80u && GREF(int16_t, m + MOBY_OCLASS) == oclass
                && !rac2_copy_is(m)) {
                return m;
            }
        }
    }
    return 0;
}

int32_t rac2_moby_create(
    int32_t oclass,
    int32_t like,
    const float position[3],
    const float rotation[3],
    float scale,
    uint32_t flags
) {
    rac2_moby_table t;
    if (bench_hero() == 0 || !bench_table(&t) || oclass < 0 || position == NULL
        || !isfinite(position[0]) || !isfinite(position[1]) || !isfinite(position[2])) {
        return -1;
    }
    gaddr m = 0;
    int why = CREATE_NO_TEMPLATE;
    gaddr tmpl = 0;
    const uint32_t allow = allow_of(flags);
    if (like >= 0) {
        tmpl = live_slot(like);
        if (tmpl == 0 || GREF(int16_t, tmpl + MOBY_OCLASS) != oclass
            || (tmpl >= t.dynamic && (allow & RAC2_COPY_ALLOW_LIVE) == 0)) {
            return CREATE_NO_TEMPLATE;
        }
        if (tmpl < t.dynamic && !may_template(rac2_copy_check_any(&t, tmpl), allow)) {
            return CREATE_NOT_COPYABLE;
        }
    } else {
        tmpl = template_of(&t, oclass, &why, allow);
    }
    if (tmpl != 0) {
        m = allow != 0 ? rac2_copy_make_forced(&t, tmpl, allow) : rac2_copy_make_at(&t, tmpl);
        if (m == 0) {
            return CREATE_NO_ROOM;
        }
    } else if ((flags & CREATE_BARE) != 0) {
        m = rac2_port_create(oclass);
        if (m == 0) {
            return CREATE_NO_ROOM;
        }
        if (GREF(gaddr, m + MOBY_CLASS) == 0) {
            func_0029F338(m);
            return CREATE_NO_CLASS;
        }
        if (GREF(uint8_t, m + MOBY_UPDATE_DIST) == 0) {
            GREF(uint8_t, m + MOBY_UPDATE_DIST) = 0xFFu;
        }
        if (GREF(int16_t, m + MOBY_DRAW_DIST) == 0) {
            GREF(int16_t, m + MOBY_DRAW_DIST) = 0x1FF;
        }
        GREF(uint8_t, m + MOBY_DRAWN) = 1;
        memcpy(G(m + MOBY_POS), G(bench_hero() + MOBY_POS), 16);
    } else {
        return why;
    }
    const int32_t slot = slot_of(m);
    /* The scene chunks show and hide the placed mobys by where they are (+0x34's 0x80,
     * func_L00_00303418), never a spawned one: a copy keeps its template's bit, which says where
     * the template is. Made to be seen where the mod puts it. */
    const uint16_t was_flags = GREF(uint16_t, m + MOBY_FLAGS);
    GREF(uint16_t, m + MOBY_FLAGS) = (uint16_t)(was_flags & ~0x80u);
    fprintf(stderr, "[info] moby_create: class %d in slot %d, %s slot %d (its flags 0x%X, the new one's 0x%X)\n",
            (int)oclass, (int)slot, tmpl != 0 ? "a copy of" : "bare, no template:",
            tmpl != 0 ? (int)slot_of(tmpl) : -1, tmpl != 0 ? GREF(uint16_t, tmpl + MOBY_FLAGS) : 0u,
            (unsigned)was_flags);
    float to[3] = {position[0], position[1], position[2]};
    uint32_t relocate = RELOCATE_HOMES | ((flags & CREATE_ON_FLOOR) != 0 ? 0u : RELOCATE_ANYWHERE)
                        | ((flags & CREATE_FREE) != 0 ? 0x2u : 0u)
                        | ((flags & CREATE_WAKE) != 0 ? 0x4u : 0u);
    const int moved = rac2_moby_relocate(slot, to, relocate);
    if (moved != 0) {
        func_0029F338(m);
        rac2_copy_gone(m);
        return moved == -2 ? CREATE_NO_FLOOR : -1;
    }
    if (rotation != NULL && isfinite(rotation[0]) && isfinite(rotation[1]) && isfinite(rotation[2])) {
        for (unsigned k = 0; k < 3; ++k) {
            GREF(float, m + MOBY_ROT + 4u * k) = rotation[k];
        }
    }
    if (scale > 0.0f && isfinite(scale)) {
        const float was = GREF(float, m + MOBY_SCALE);
        GREF(float, m + MOBY_SCALE) = scale;
        if (was > 0.0f && GREF(float, m + MOBY_SPHERE + 12u) > 0.0f) {
            GREF(float, m + MOBY_SPHERE + 12u) *= scale / was;
        }
        func_002A0F48(m);
    }
    return slot;
}

/* ---- The level's own mobys (1.132) ---- */

/* rac2_moby_transform's flags. */
#define TRANSFORM_HIDE 0x1u
#define TRANSFORM_TURN 0x2u
#define TRANSFORM_SCALE 0x4u

int rac2_moby_transform(int32_t slot, uint32_t flags, const float rotation[3], float scale) {
    const gaddr m = live_slot(slot);
    if (m == 0 || m == bench_hero()) {
        return -1;
    }
    if ((flags & TRANSFORM_TURN) != 0 && rotation != NULL) {
        for (unsigned k = 0; k < 3; ++k) {
            if (isfinite(rotation[k])) {
                GREF(float, m + MOBY_ROT + 4u * k) = rotation[k];
            }
        }
    }
    if ((flags & TRANSFORM_SCALE) != 0 && scale > 0.0f && isfinite(scale)) {
        const float was = GREF(float, m + MOBY_SCALE);
        GREF(float, m + MOBY_SCALE) = scale;
        if (was > 0.0f && GREF(float, m + MOBY_SPHERE + 12u) > 0.0f) {
            GREF(float, m + MOBY_SPHERE + 12u) *= scale / was;
        }
    }
    if ((flags & TRANSFORM_HIDE) != 0) {
        GREF(uint16_t, m + MOBY_FLAGS) = (uint16_t)(GREF(uint16_t, m + MOBY_FLAGS) | FLAG_HIDDEN_BY_MOD);
        GREF(gaddr, m + MOBY_COLLISION) = 0;
        GREF(gaddr, m + MOBY_UPDATE) = 0;
    }
    func_002A0F48(m);
    return 0;
}

/* ---- Animations (1.134) ---- */

static int seq_count(gaddr m) {
    const gaddr cls = GREF(gaddr, m + MOBY_CLASS);
    return cls != 0 && rac2_ram_at(cls, CLASS_SEQS) ? GREF(uint8_t, cls + CLASS_SEQ_COUNT) : 0;
}

static gaddr seq_at(gaddr m, int seq) {
    const gaddr cls = GREF(gaddr, m + MOBY_CLASS);
    if (seq < 0 || seq >= seq_count(m)) {
        return 0;
    }
    const gaddr entry = GREF(gaddr, cls + CLASS_SEQS + 4u * (gaddr)seq);
    return entry != 0 && rac2_ram_at(entry, SEQ_FRAME_TABLE + 4u) ? entry : 0;
}

/* out: [0] the class's seq slots, [1] seq's frames (0: none here), [2] 1 when its frames are plain
 * (moby_play_anim plays it), [3] the seq the moby shows, [4] its frame. */
int rac2_moby_anim_info(int32_t slot, int seq, int32_t out[5], float* speed) {
    const gaddr m = live_slot(slot);
    if (m == 0 || out == NULL || speed == NULL) {
        return -1;
    }
    *speed = GREF(float, m + MOBY_ANIM_SPEED);
    const gaddr entry = seq_at(m, seq);
    out[0] = seq_count(m);
    out[1] = entry != 0 ? GREF(uint8_t, entry + SEQ_FRAMES) : 0;
    out[2] = entry != 0 && out[1] > 0 && (GREF(uint32_t, entry + SEQ_FRAME_TABLE) >> 28) == 0;
    out[3] = GREF(uint8_t, m + MOBY_TARGET_SEQ);
    out[4] = GREF(uint8_t, m + MOBY_FRAME);
    return 0;
}

#define KEPT_MAX 32
typedef struct {
    gaddr moby;
    int16_t oclass;
    uint8_t seq;
    float speed;
    uint32_t loads;
} Kept;
static Kept s_kept[KEPT_MAX];

/* moby_play_anim's flags (OPENRAC_MOBY_ANIM_*). */
#define ANIM_KEEP 0x1u
#define ANIM_STOP_KEEP 0x2u

int rac2_moby_play_anim(int32_t slot, int seq, int frame, float blend, float speed, uint32_t flags) {
    const gaddr m = live_slot(slot);
    if (m == 0) {
        return -1;
    }
    for (int i = 0; i < KEPT_MAX; ++i) {
        if (s_kept[i].moby == m) {
            s_kept[i].moby = 0;
        }
    }
    if ((flags & ANIM_STOP_KEEP) != 0) {
        return 0;
    }
    const gaddr entry = seq_at(m, seq);
    const int frames = entry != 0 ? GREF(uint8_t, entry + SEQ_FRAMES) : 0;
    if (frames <= 0 || !(speed >= 0.0f) || !isfinite(speed) || !(blend >= 0.0f)) {
        return -1;
    }
    if ((GREF(uint32_t, entry + SEQ_FRAME_TABLE) >> 28) != 0) {
        return -2; /* packed frames: the hero's (hero_play_anim) */
    }
    if (frame < 0) {
        frame = 0;
    } else if (frame >= frames) {
        frame = frames - 1;
    }
    GREF(uint16_t, m + MOBY_FLAGS) = (uint16_t)(GREF(uint16_t, m + MOBY_FLAGS) & ~FLAG_NO_ANIMATION);
    if (blend > 0.0f) {
        func_002A7470(m, seq, frame, (int)(blend + 0.5f));
    } else {
        func_002A7398(m, seq, frame);
    }
    GREF(float, m + MOBY_ANIM_SPEED) = speed;
    if ((flags & ANIM_KEEP) != 0) {
        for (int i = 0; i < KEPT_MAX; ++i) {
            if (s_kept[i].moby == 0 || s_kept[i].loads != rac2_program_loads()) {
                s_kept[i].moby = m;
                s_kept[i].oclass = GREF(int16_t, m + MOBY_OCLASS);
                s_kept[i].seq = (uint8_t)seq;
                s_kept[i].speed = speed;
                s_kept[i].loads = rac2_program_loads();
                break;
            }
        }
    }
    return 0;
}

/* Once a tick (rac2_play_frame): a kept seq the moby's own update replaced is started again. */
void rac2_bench_tick(void) {
    /* With a menu open no moby of the level's is a slot of the table: the seqs kept wait. */
    if (!rac2_level_mobys_on()) {
        return;
    }
    for (int i = 0; i < KEPT_MAX; ++i) {
        Kept* k = &s_kept[i];
        if (k->moby == 0) {
            continue;
        }
        if (k->loads != rac2_program_loads() || slot_of(k->moby) < 0
            || GREF(uint8_t, k->moby + MOBY_STATE) >= 0x80u
            || GREF(int16_t, k->moby + MOBY_OCLASS) != k->oclass) {
            k->moby = 0;
            continue;
        }
        if (GREF(uint8_t, k->moby + MOBY_TARGET_SEQ) != k->seq) {
            func_002A7470(k->moby, k->seq, 0, 4);
            GREF(float, k->moby + MOBY_ANIM_SPEED) = k->speed;
        } else if (GREF(uint8_t, k->moby + MOBY_SEQ) == k->seq) {
            GREF(float, k->moby + MOBY_ANIM_SPEED) = k->speed;
        }
    }
}
