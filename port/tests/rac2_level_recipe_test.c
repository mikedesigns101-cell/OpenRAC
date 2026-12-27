/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando's level recipes (port/game/rac2/host/level_recipe.c) on a gameplay file of the
 * test's own with one thing of each kind: a recipe puts each elsewhere and touches nothing else,
 * one line that does not fit leaves all as it was, and no recipe for the playthrough changes
 * nothing. */
#include <stdlib.h>

/* Stops the program with the line and the condition when the condition is false. */
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "%d: %s\n", __LINE__, #c);                                             \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

#include "../game/rac2/host/level_recipe.c"

#define FILE_AT 0x00200000u
#define FILE_BYTES 0x1000u

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = 0x00400000u;

/* The recipes are in the folder the test runs in. */
const char* openrac_env_string(const char* name) {
    return strcmp(name, "OPENRAC_LEVEL_RECIPES") == 0 ? "." : NULL;
}

/* Puts x y z at `at` of the file. */
static void put(uint32_t at, float x, float y, float z) {
    GREF(float, FILE_AT + at) = x;
    GREF(float, FILE_AT + at + 4u) = y;
    GREF(float, FILE_AT + at + 8u) = z;
}

/* Whether x y z are at `at` of the file. */
static int has(uint32_t at, float x, float y, float z) {
    return GREF(float, FILE_AT + at) == x && GREF(float, FILE_AT + at + 4u) == y
           && GREF(float, FILE_AT + at + 8u) == z;
}

/* Writes the recipe of level 6 for a playthrough. */
static void recipe(const char* name, const char* text) {
    FILE* out = fopen(name, "w");

    CHECK(out != NULL);
    fputs(text, out);
    fclose(out);
}

int main(void) {
    static uint8_t before[FILE_BYTES];

    openrac_guest_base = calloc(1, openrac_guest_ram_size);
    CHECK(openrac_guest_base != NULL);

    /* The header, then a section of each kind with two things, the second the one moved. */
    GREF(int32_t, FILE_AT + 0x00u) = 0x0A0;
    GREF(int32_t, FILE_AT + 0x4Cu) = 0x200;
    GREF(int32_t, FILE_AT + 0x68u) = 0x400;
    GREF(int32_t, FILE_AT + 0x78u) = 0x600;
    GREF(int32_t, FILE_AT + 0x98u) = 0x800;
    put(0x0DC, 1.0f, 2.0f, 3.0f);
    GREF(int32_t, FILE_AT + 0x200u) = 2;
    GREF(int32_t, FILE_AT + 0x298u + 0x28u) = 500;
    GREF(int32_t, FILE_AT + 0x298u + 0x10u) = 77;
    put(0x298 + 0x40, 4.0f, 5.0f, 6.0f);
    GREF(int32_t, FILE_AT + 0x400u) = 2;
    put(0x490 + 0x30, 7.0f, 8.0f, 9.0f);
    GREF(int32_t, FILE_AT + 0x600u) = 2;
    GREF(int32_t, FILE_AT + 0x604u) = 0x20;
    GREF(int32_t, FILE_AT + 0x614u) = 0x40;
    GREF(int32_t, FILE_AT + 0x660u) = 3;
    put(0x660 + 0x10 + 2 * 0x10, 10.0f, 11.0f, 12.0f);
    GREF(int32_t, FILE_AT + 0x804u) = 2;
    put(0x804 + 0x20 + 0x30, 13.0f, 14.0f, 15.0f);
    memcpy(before, G(FILE_AT), FILE_BYTES);
    GREF(int32_t, MAP_INDEX) = 6;

    recipe(
        "06-0.txt",
        "# all of it\n\n"
        "moby 1 500 77  40 50 60 1.5\n"
        "ship 1 2 3  10 20 30 0.5\n"
        "cuboid 1 7 8 9  70 80 90\n"
        "path 1 2 10 11 12  100 110 120\n"
        "area 1 13 14 15  130 140 150\n"
    );
    recipe("06-1.txt", "moby 1 500 77  40 50 60 1.5\ncuboid 1 7 8 9.5  70 80 90\n");
    remove("06-2.txt");

    /* NG+'s does not fit in its second line, and NG++ has none: the file stays as it was. */
    for (int16_t count = 1; count <= 2; ++count) {
        GREF(int16_t, CHALLENGE_COUNT) = count;
        rac2_level_recipe_apply(FILE_AT);
        CHECK(memcmp(before, G(FILE_AT), FILE_BYTES) == 0);
    }

    GREF(int16_t, CHALLENGE_COUNT) = 0;
    rac2_level_recipe_apply(FILE_AT);
    CHECK(has(0x298 + 0x40, 40.0f, 50.0f, 60.0f));
    CHECK(GREF(float, FILE_AT + 0x298u + 0x54u) == 1.5f);
    CHECK(GREF(int32_t, FILE_AT + 0x298u + 0x6Cu) == 1);
    CHECK(has(0x0DC, 10.0f, 20.0f, 30.0f) && GREF(float, FILE_AT + 0x0E8u) == 0.5f);
    CHECK(has(0x490 + 0x30, 70.0f, 80.0f, 90.0f));
    CHECK(has(0x660 + 0x30, 100.0f, 110.0f, 120.0f));
    CHECK(has(0x804 + 0x50, 130.0f, 140.0f, 150.0f));

    /* Nothing else changed: put back, it is the file it was. */
    put(0x298 + 0x40, 4.0f, 5.0f, 6.0f);
    GREF(float, FILE_AT + 0x298u + 0x54u) = 0.0f;
    GREF(int32_t, FILE_AT + 0x298u + 0x6Cu) = 0;
    put(0x0DC, 1.0f, 2.0f, 3.0f);
    GREF(float, FILE_AT + 0x0E8u) = 0.0f;
    put(0x490 + 0x30, 7.0f, 8.0f, 9.0f);
    put(0x660 + 0x30, 10.0f, 11.0f, 12.0f);
    put(0x804 + 0x50, 13.0f, 14.0f, 15.0f);
    CHECK(memcmp(before, G(FILE_AT), FILE_BYTES) == 0);

    remove("06-0.txt");
    remove("06-1.txt");
    free(openrac_guest_base);
    puts("ok");
    return 0;
}
