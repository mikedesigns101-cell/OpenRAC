/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * The class Going Commando answers for a moby's address (port/game/rac2/host/moby_class.h): a live
 * slot of the level's table and a moby of the open vendor's preview have one; any other address has
 * none (-1), and so have the preview's once the vendor is shut. */
#include <stdio.h>
#include <stdlib.h>

#include "../game/rac2/host/moby_class.h"

/* Stops the test with the failed line and condition when `c` is false. */
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "%d: %s\n", __LINE__, #c);                                             \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)

uint8_t* openrac_guest_base;
uint32_t openrac_guest_ram_size = 0x02000000u;
gaddr openrac_relocate_low = 0, openrac_relocate_high = 0;

/* Returns the data address `a` unmoved: nothing is relocated here. */
gaddr openrac_relocate_data(gaddr a) {
    return a;
}

/* A moby's target record: none here, no case reads one. */
gaddr func_002AB1F0(gaddr moby) {
    (void)moby;
    return 0;
}

#define PREVIEW 0x00400000u
#define UI OPENRAC_DATA(RAC2_g_vendorUi)
#define STATE GREF(int32_t, OPENRAC_DATA(RAC2_g_nGameState))

static void record(gaddr moby, int16_t oclass, uint8_t state) {
    GREF(int16_t, moby + 0xAAu) = oclass;
    GREF(uint8_t, moby + 0x20u) = state;
}

static void list(gaddr first, int32_t n) {
    GREF(gaddr, UI + RAC2_VENDOR_OBJECTS) = first;
    GREF(int32_t, UI + RAC2_VENDOR_OBJECT_COUNT) = n;
}

/* A slot of the level's table has its class, whatever the vendor is doing. */
static void table_slot_checked(void) {
    const gaddr moby = 0x00500000u;
    record(moby, 11, 0);
    STATE = 0;
    CHECK(rac2_moby_class(moby, 1) == 11);
    record(moby, 11, 0x80u); /* dead or free */
    CHECK(rac2_moby_class(moby, 1) == -1);
    record(moby, -1, 0);
    CHECK(rac2_moby_class(moby, 1) == -1);
}

/* An address of neither the table nor the preview, with a class written in it all the same. */
static void stray_address_checked(void) {
    STATE = RAC2_STATE_VENDOR;
    list(PREVIEW, 3);
    for (int i = -1; i <= 3; ++i) {
        record(PREVIEW + (uint32_t)i * 0x100u, 100, 0);
    }
    record(PREVIEW + 0x10u, 100, 0);
    CHECK(rac2_moby_class(PREVIEW - 0x100u, 0) == -1); /* before the list */
    CHECK(rac2_moby_class(PREVIEW + 0x300u, 0) == -1); /* past its count */
    CHECK(rac2_moby_class(PREVIEW + 0x10u, 0) == -1);  /* between two records */
    CHECK(rac2_moby_class(0, 0) == -1);
    CHECK(rac2_moby_class(0x00700000u, 0) == -1);
    CHECK(rac2_moby_class(0xFFFFFFF0u, 0) == -1); /* off the memory: not read */
}

/* The preview's records: a class with the vendor up, none with it shut. */
static void preview_checked(void) {
    list(PREVIEW, 3);
    for (uint32_t i = 0; i < 3; ++i) {
        record(PREVIEW + i * 0x100u, (int16_t)(100 + i), 0);
    }
    STATE = RAC2_STATE_VENDOR;
    for (uint32_t i = 0; i < 3; ++i) {
        CHECK(rac2_moby_class(PREVIEW + i * 0x100u, 0) == (int32_t)(100 + i));
    }
    record(PREVIEW + 0x100u, 101, 0x80u);
    CHECK(rac2_moby_class(PREVIEW + 0x100u, 0) == -1);
    record(PREVIEW + 0x100u, 101, 0);

    /* Shut: play, a scene, a program's load. The list's words stay as they were. */
    const int32_t shut[] = {0, 1, 2, 3, 4, 6};
    for (size_t s = 0; s < sizeof shut / sizeof shut[0]; ++s) {
        STATE = shut[s];
        for (uint32_t i = 0; i < 3; ++i) {
            CHECK(rac2_moby_class(PREVIEW + i * 0x100u, 0) == -1);
        }
    }

    /* Up, with words that are no list. */
    STATE = RAC2_STATE_VENDOR;
    list(0, 3);
    CHECK(rac2_moby_class(PREVIEW, 0) == -1);
    list(PREVIEW, 0);
    CHECK(rac2_moby_class(PREVIEW, 0) == -1);
    list(PREVIEW, -1);
    CHECK(rac2_moby_class(PREVIEW, 0) == -1);
    list(PREVIEW, RAC2_VENDOR_OBJECTS_MAX + 1);
    CHECK(rac2_moby_class(PREVIEW, 0) == -1);
    list(openrac_guest_ram_size - 0x100u, 2); /* runs off the memory */
    CHECK(rac2_moby_class(openrac_guest_ram_size - 0x100u, 0) == -1);
}

int main(void) {
    openrac_guest_base = calloc(1, openrac_guest_ram_size);
    CHECK(openrac_guest_base != NULL);
    table_slot_checked();
    stray_address_checked();
    preview_checked();
    puts("RAC2 moby class: OK");
    free(openrac_guest_base);
    return 0;
}
