/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando: a level's gameplay file changed in memory by a recipe of numbers, as the level
 * loads (level_recipe.c says what a recipe holds). */
#ifndef OPENRAC_RAC2_LEVEL_RECIPE_H
#define OPENRAC_RAC2_LEVEL_RECIPE_H

#include "openrac/guest.h"

/* Applies the recipe of the level being loaded, if there is one, to its gameplay file at `file`,
 * just decompressed and not read yet. All of the recipe or none of it. */
void rac2_level_recipe_apply(gaddr file);

#endif /* OPENRAC_RAC2_LEVEL_RECIPE_H */
