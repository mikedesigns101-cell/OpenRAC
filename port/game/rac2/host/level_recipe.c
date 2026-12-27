/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: a level's gameplay file changed in memory by a recipe of numbers, as the level
 * loads.
 *
 * LoadLevelData (func_L00_00300618) decompresses the level's gameplay file and lays the level out
 * from it, on arrival and again after a death. Between the two, the things of the file can be put
 * elsewhere, and the game then makes them there: nothing of the disc is written or kept.
 *
 * OPENRAC_LEVEL_RECIPES names a folder with a text file per level and playthrough, LL-C.txt: the
 * level's number and the save's challenge mode count (06-0.txt is Notak the first time, 06-1.txt in
 * New Game+). No variable or no file leaves the level as the disc has it. A line is a thing, what
 * the disc has there (so that a recipe never moves the wrong thing on another release) and where it
 * goes; `#` starts a comment:
 *
 *   moby INDEX CLASS ID  X Y Z ANGLE         a placed moby and the angle it faces
 *   ship X0 Y0 Z0  X Y Z ANGLE               Ratchet's ship at the landing
 *   cuboid INDEX X0 Y0 Z0  X Y Z             a zone's centre (its size and turn stay)
 *   path INDEX POINT X0 Y0 Z0  X Y Z         a point of a path
 *   area INDEX X0 Y0 Z0  X Y Z               the centre of an area's bounding sphere
 *
 * The things keep their numbers, which others name them by. An enemy's area is a group of paths
 * around where it may walk: they go with it. A moved moby is always drawn, as the level's baked
 * visibility knows it only where it was.
 */
#include "level_recipe.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "openrac/host_env.h"
#include "rac2.h"

#define MAP_INDEX RAC2_ADDR(0x001A79F0u)           /* g_current_map_index */
#define CHALLENGE_COUNT (RAC2_g_boltCount + 0x12u) /* the save's challenge mode count, s16 */

/* The file's header: the offsets of its sections. */
#define HEADER_PROPERTIES 0x00u
#define HEADER_MOBYS 0x4Cu
#define HEADER_CUBOIDS 0x68u
#define HEADER_PATHS 0x78u
#define HEADER_AREAS 0x98u

#define SECTION_ITEMS 0x10u /* in a section of items: the count, then the items here */
#define SHIP_AT 0x3Cu       /* in the properties: x, y, z and the angle */

#define MOBY_BYTES 0x88u /* a placed moby's record */
#define MOBY_ID 0x10u
#define MOBY_CLASS 0x28u
#define MOBY_POSITION 0x40u
#define MOBY_ANGLE 0x54u
#define MOBY_ALWAYS_DRAWN 0x6Cu

#define CUBOID_BYTES 0x80u /* its matrix, then the inverse without the position */
#define CUBOID_POSITION 0x30u

#define PATHS_DATA 0x4u /* in the section: where the points start; an offset a path at 0x10 */
#define PATH_POINTS 0x10u
#define PATH_POINT_BYTES 0x10u

#define AREAS_DATA 0x4u /* past the section's size: the count, then the areas at 0x20 */
#define AREAS_ITEMS 0x20u
#define AREA_BYTES 0x30u /* its bounding sphere comes first */

#define EDITS_MAX 4096
#define SAME 0.02f /* how near the disc's place a recipe's is: they are written with 3 decimals */

typedef struct {
    gaddr at;       /* the place, x y z */
    gaddr angle;    /* the angle, 0 for none */
    gaddr drawn;    /* a moby's always drawn flag, 0 for none */
    float value[4]; /* x y z and the angle */
} Edit;

static Edit g_edits[EDITS_MAX];

/* Where item `index` of `bytes` each of the section at `header` is, 0 when it has no such item. */
static gaddr item_of(gaddr file, uint32_t header, int index, uint32_t bytes) {
    const int32_t section = GREF(int32_t, file + header);

    if (section <= 0 || index < 0 || index >= GREF(int32_t, file + (gaddr)section)) {
        return 0;
    }

    return file + (gaddr)section + SECTION_ITEMS + (gaddr)index * bytes;
}

/* Where point `point` of path `index` is, 0 when there is none. */
static gaddr path_point(gaddr file, int index, int point) {
    const gaddr entry = item_of(file, HEADER_PATHS, index, 4u);

    if (entry == 0) {
        return 0;
    }

    const gaddr section = file + GREF(gaddr, file + HEADER_PATHS);
    const gaddr path = section + GREF(gaddr, section + PATHS_DATA) + GREF(gaddr, entry);

    return point < 0 || point >= GREF(int32_t, path)
               ? 0
               : path + PATH_POINTS + (gaddr)point * PATH_POINT_BYTES;
}

/* Where area `index` is, 0 when there is none. */
static gaddr area_of(gaddr file, int index) {
    const gaddr areas = file + GREF(gaddr, file + HEADER_AREAS) + AREAS_DATA;

    return areas == file + AREAS_DATA || index < 0 || index >= GREF(int32_t, areas)
               ? 0
               : areas + AREAS_ITEMS + (gaddr)index * AREA_BYTES;
}

/* Whether the place at `at` is the one the recipe says the disc has. */
static int is_at(gaddr at, const float was[3]) {
    return at != 0 && fabsf(GREF(float, at) - was[0]) < SAME
           && fabsf(GREF(float, at + 4u) - was[1]) < SAME
           && fabsf(GREF(float, at + 8u) - was[2]) < SAME;
}

/* Reads one line of a recipe into `e`. NULL when it fits this file, else what is wrong. */
static const char* read_line(gaddr file, const char* line, Edit* e) {
    int index, second, id;
    float was[3];
    float* v = e->value;

    memset(e, 0, sizeof *e);

    if (sscanf(line, " moby %d %d %d %f %f %f %f", &index, &second, &id, &v[0], &v[1], &v[2], &v[3])
        == 7) {
        const gaddr moby = item_of(file, HEADER_MOBYS, index, MOBY_BYTES);

        e->at = moby + MOBY_POSITION;
        e->angle = moby + MOBY_ANGLE;
        e->drawn = moby + MOBY_ALWAYS_DRAWN;
        return moby != 0 && GREF(int32_t, moby + MOBY_CLASS) == second
                       && GREF(int32_t, moby + MOBY_ID) == id
                   ? NULL
                   : "the level has another moby there";
    }

    if (sscanf(
            line, " ship %f %f %f %f %f %f %f", &was[0], &was[1], &was[2], &v[0], &v[1], &v[2], &v[3]
        )
        == 7) {
        e->at = file + GREF(gaddr, file + HEADER_PROPERTIES) + SHIP_AT;
        e->angle = e->at + 12u;
    } else if (sscanf(
                   line, " path %d %d %f %f %f %f %f %f", &index, &second, &was[0], &was[1],
                   &was[2], &v[0], &v[1], &v[2]
               )
               == 8) {
        e->at = path_point(file, index, second);
    } else if (sscanf(
                   line, " cuboid %d %f %f %f %f %f %f", &index, &was[0], &was[1], &was[2], &v[0],
                   &v[1], &v[2]
               )
               == 7) {
        const gaddr cuboid = item_of(file, HEADER_CUBOIDS, index, CUBOID_BYTES);

        e->at = cuboid != 0 ? cuboid + CUBOID_POSITION : 0;
    } else if (sscanf(
                   line, " area %d %f %f %f %f %f %f", &index, &was[0], &was[1], &was[2], &v[0],
                   &v[1], &v[2]
               )
               == 7) {
        e->at = area_of(file, index);
    } else {
        return "not a line of a recipe";
    }

    return is_at(e->at, was) ? NULL : "the level has that somewhere else";
}

void rac2_level_recipe_apply(gaddr file) {
    const char* folder = openrac_env_string("OPENRAC_LEVEL_RECIPES");

    if (folder == NULL || folder[0] == 0) {
        return;
    }

    char name[1024];

    snprintf(
        name,
        sizeof name,
        "%s/%02d-%d.txt",
        folder,
        (int)GREF(int32_t, MAP_INDEX),
        (int)GREF(int16_t, CHALLENGE_COUNT)
    );

    FILE* in = fopen(name, "r");

    if (in == NULL) {
        fprintf(stderr, "[info] level recipe: no %s, the level is the disc's\n", name);
        return;
    }

    char line[256];
    int count = 0;
    int number = 0;
    const char* wrong = NULL;

    while (wrong == NULL && fgets(line, sizeof line, in) != NULL) {
        const char* text = line + strspn(line, " \t\r\n");

        ++number;

        if (*text != 0 && *text != '#') {
            wrong = count < EDITS_MAX ? read_line(file, text, &g_edits[count++])
                                      : "more changes than a recipe may have";
        }
    }

    fclose(in);

    /* One line that does not fit is another release's level, or a mistake: none of it is applied. */
    if (wrong != NULL) {
        fprintf(
            stderr, "[warning] level recipe: %s line %d: %s; nothing changed\n", name, number, wrong
        );
        return;
    }

    for (int i = 0; i < count; ++i) {
        const Edit* e = &g_edits[i];

        memcpy(G(e->at), e->value, 3 * sizeof(float));

        if (e->angle != 0) {
            GREF(float, e->angle) = e->value[3];
        }

        if (e->drawn != 0) {
            GREF(int32_t, e->drawn) = 1;
        }
    }

    fprintf(stderr, "[info] level recipe: %s, %d changes\n", name, count);
}
