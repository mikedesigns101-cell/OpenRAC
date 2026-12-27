/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: the class the play calls answer for a moby's address (play.c's moby_class_at,
 * behind moby_model_at, moby_layer_at and moby_textures_at), apart so that its test can run it. A
 * mod names mobys by address, so only two kinds of record have a class: a live slot of the level's
 * table and, while the vendor's menu is up, a moby of its preview. */
#ifndef OPENRAC_RAC2_MOBY_CLASS_H
#define OPENRAC_RAC2_MOBY_CLASS_H

#include <stdint.h>

#include "openrac/guest.h"
#include "rac2.h"
#include "moby_checks.h"

/* g_nGameState while a vendor's menu is up. */
#define RAC2_STATE_VENDOR 5

/* The vendor's state (g_vendorUi): the mobys of its preview (+0x2C, +0x34 of them: the armour
 * vendor's Ratchet, his mask and shoes), which the game makes outside the level's table and keeps
 * only while its menu is up. Its preview fills at most 20 (func_002FB1A0's parts). */
#define RAC2_VENDOR_OBJECTS 0x2Cu
#define RAC2_VENDOR_OBJECT_COUNT 0x34u
#define RAC2_VENDOR_OBJECTS_MAX 20

/* Returns whether `moby` is one of the records of the open vendor's preview: exactly one of them,
 * and none once its menu is shut (the pointer stays in its state after that). */
static inline int rac2_vendor_preview_moby(gaddr moby) {
    if (GREF(int32_t, OPENRAC_DATA(RAC2_g_nGameState)) != RAC2_STATE_VENDOR) {
        return 0;
    }

    const gaddr ui = OPENRAC_DATA(RAC2_g_vendorUi);
    const gaddr first = GREF(gaddr, ui + RAC2_VENDOR_OBJECTS);
    const int32_t n = GREF(int32_t, ui + RAC2_VENDOR_OBJECT_COUNT);

    /* No preview yet, or words that are no list of mobys in memory. */
    if (first == 0 || n <= 0 || n > RAC2_VENDOR_OBJECTS_MAX
        || !rac2_ram_at(first, (uint32_t)n * 0x100u)) {
        return 0;
    }

    return moby >= first && moby - first < (uint32_t)n * 0x100u && (moby - first) % 0x100u == 0;
}

/* The class (+0xAA) of the moby at `moby`, live (+0x20 under 0x80) and either a slot of the level's
 * table (`in_table`, the caller's) or one of the open vendor's preview; -1 for any other address,
 * which is not read. */
static inline int32_t rac2_moby_class(gaddr moby, int in_table) {
    if ((!in_table && !rac2_vendor_preview_moby(moby)) || GREF(uint8_t, moby + 0x20u) >= 0x80u) {
        return -1;
    }

    const int32_t oclass = GREF(int16_t, moby + 0xAAu);

    return oclass >= 0 ? oclass : -1;
}

#endif
