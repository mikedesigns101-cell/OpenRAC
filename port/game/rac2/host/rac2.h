/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright (c) 2026 the OpenRAC contributors
 *
 * Going Commando's host C, one copy for every disc (USA v1.01, PAL, USA v2.00; port/game/rac2/README.md).
 *
 * The files here are compiled into each release's program (hostgen.json, "host_shared") with that
 * release's translation and its tables (port/game/rac2-<release>/host). They are written with v1.01's
 * names for the game's functions (func_0027F538, func_L05_0041DF58, func_0027F640__game), which another
 * release's build writes as its own before compiling (rac2_names.tsv, tools/hostgen/release_host.py),
 * and its addresses and constants inside RAC2_ADDR(), RAC2_LADDR() and RAC2_K(), which rac2_version.h
 * turns into the release's: a fix written here holds for every disc.
 */
#ifndef OPENRAC_RAC2_H
#define OPENRAC_RAC2_H

/* A release's addresses, constants and layout. */
#include "rac2_version.h"

#if !defined(RAC2_ADDR) || !defined(RAC2_LADDR) || !defined(RAC2_K) || !defined(RAC2_LEVEL_BASE)
#error "rac2_version.h must define RAC2_ADDR, RAC2_LADDR and the release's layout"
#endif

/* A function's name in this release, as a string (for logs and tables that name functions). */
#define RAC2_NAME_(f) #f
#define RAC2_NAME(f) RAC2_NAME_(f)

#include <stdint.h>

/* The display list's write pointer (g_dma_packet_cursor; the loaded program's copy): where the game's
 * next packet goes, and so the frame recorder's place for what host C hands the window next
 * (openrac/frame.h, openrac_frame_anchor_at). Nothing is written into the list. */
#define RAC2_LIST_CURSOR OPENRAC_DATA(RAC2_ADDR(0x001B22A8u))
/* Marks the list's place for what host C hands the window next. */
#define rac2_anchor() openrac_frame_anchor_at(RAC2_LIST_CURSOR)

/* The levels, by the game's own numbers (tools.c's names; NULL for a number with no program). */
#define RAC2_LEVELS 31
extern const char* const rac2_level_names[RAC2_LEVELS];
/* A level started as the developer tools start one (tools.c): from the title a new game's save
 * first when `new_game`, the level held as the destination until its program is in; from a level,
 * RequestLevelExit to it. */
void rac2_start_level(int level, int new_game);
/* The programs loaded since the start: each level's and the title's (level.c, ParseBin). */
uint32_t rac2_program_loads(void);
/* Once a frame, before the mods' tick (tools.c's on_frame): what the play calls follow over time
 * (play.c). */
void rac2_play_frame(void);
/* Once a frame from rac2_play_frame: the checks of the classes of other levels (foreign_class.c). */
void rac2_foreign_tick(void);
/* After the moby loop (weapon_shots.c): the foreign classes' updates it noted (foreign_class.c). */
void rac2_foreign_flush(void);
/* The port's own classes of other levels (foreign_class.c): class `oclass` of level `level`
 * registered at each load of level `in` (-1 every level), its index or -1; its copy this load (0
 * none); a moby of it at `to` with the port's pvars (0 none made). */
int rac2_foreign_want(int level, int oclass, int in);
uint32_t rac2_foreign_class_at(int k);
uint32_t rac2_foreign_spawn(int k, const float to[3], uint32_t pvars);
/* The hero's seqs of other levels (hero_seqs.c, interface 1.127): asked for (0 or -1), whether a
 * seq here is a copy, forgotten (the mods' unload), and their frame (rac2_play_frame). */
int rac2_hero_seq_import(int level, int seq);
int rac2_hero_seq_imported(int seq);
void rac2_hero_seqs_reset(void);
void rac2_hero_seqs_tick(void);
/* The game's Glider in any level (glider.c, interface 1.127): openrac_game_play's calls, the frame
 * (rac2_play_frame) and the mods' unload. */
struct openrac_game_glider_pad;
struct openrac_game_glider_event;
int rac2_glider_pad_add(const struct openrac_game_glider_pad* pad);
int rac2_glider_pad_remove(int id);
int rac2_glider_events(struct openrac_game_glider_event* out, int max);
void rac2_glider_tick(void);
void rac2_glider_reset(void);
/* A mod's tuning of the Glider's lift and speed (glider_tuning.c, interface 1.147): each multiplier
 * kept within 0.25 to 4 (1 and 1 the game's); 1, or 0 for a value that is not a number or another
 * release. The multipliers in force (glider.c reads them), and after a tick of a glider whose pvars
 * are `d` and that started it in state `before`, a glide's sink eased by the lift. */
int rac2_glider_tuning(float lift, float speed);
extern float rac2_glider_lift;
extern float rac2_glider_speed;
void rac2_glider_lift_tick(uint32_t d, unsigned before);
/* A hit taken standing for a mod (hero_guard.c, interface 1.147): on (1) or off (0); 1, or 0 on
 * another release. Whether it is on. */
int rac2_hero_stagger_guard(int on);
int rac2_hero_stagger_guarded(void);
/* The mods' gadgets (mod_gadgets.c): their records written once a level's program is in (level.c),
 * their frame (rac2_play_frame), openrac_game_play's calls, and their texts for Text_ById (a game
 * address, 0 for an id that is not theirs). */
void rac2_gadgets_program_loaded(void);
void rac2_gadgets_frame(void);
struct openrac_game_gadget;
struct openrac_game_gadget_event;
int rac2_gadget_define(int slot, const struct openrac_game_gadget* g);
int rac2_gadget_owned(int slot, int owned);
int rac2_gadget_held(void);
int32_t rac2_gadget_item(int slot);
int32_t rac2_gadget_hand_moby(void);
int rac2_gadget_equip(int slot);
int rac2_gadget_events(struct openrac_game_gadget_event* out, int max);
uint32_t rac2_gadget_text(int id);
#define RAC2_GADGETS 6
/* The play calls' table installed (play.c, from rac2_install_tools). */
void rac2_install_play(void);
/* The mods' pages in the title's main menu (mod_pages.c): the table installed (from
 * rac2_install_tools); the label of a text id of theirs, or 0; whether one of them is drawn by the
 * 16:9 page's object now (its update then only moves the panel), and its draw, the page's title put
 * in `title` (options.c's wraps). */
void rac2_install_mod_pages(void);
/* Returns the label of a mods' page text id `id`, or 0 when the id is not theirs. */
uint32_t rac2_mod_pages_text(int id);
/* Runs the page object's update while a mods' page is drawn: 1 when one is (only the panel
 * moves). */
int rac2_mod_pages_tick(void);

/* Cutscenes in 16:9 (cutscene_wide.c), each frame (tools.c's on_frame): tells the frame whether to
 * zoom the game's view to the picture's width, from the game's bar flag. */
void rac2_cutscene_widescreen_frame(void);
/* Draws the mods' page shown, its title put in `title` (`title_bytes` long): 1 when one is
 * drawn. */
int rac2_mod_pages_draw(char* title, unsigned title_bytes);
/* The two hint lines (0: Cross's, 1: Triangle's) a mod's page shows in the panel's hint box. */
uint32_t rac2_mod_pages_hint(int which);
/* The pause menu's (options.c's Options list, after Video): the mods' items shown (at most
 * OPENRAC_UI_PAUSE_ITEMS_COMMANDO_MAX), item `index`'s label's and description's text ids, its page (a copy
 * of the Camera page's description) made known, and the text a pause page's title is drawn from. */
int rac2_mod_pause_items(void);
/* Returns the text id of mod item `index`'s label. */
int rac2_mod_pause_label_text(int index);
/* Returns the text id of mod item `index`'s description. */
int rac2_mod_pause_help_text(int index);
/* Makes `page`, a copy of the Camera page's description, known as mod item `index`'s page. */
void rac2_mod_pause_page(int index, uint32_t page);
/* Returns the text a pause page's title is drawn from. */
uint32_t rac2_mod_pause_title(void);
/* One of the game's own particle effects for a mod (openrac_api.particle_spawn_ex; particles.c): 1
 * made, 0 the pool full, -1 refused. */
struct openrac_game_particle_spawn;
int rac2_particle_spawn_ex(const struct openrac_game_particle_spawn* spawn);

/* The game's effects recoloured (effects.c; openrac_api.effect_tint): the mods' tints, all of
 * them each time; and a tint active for the game's particle spawns until popped (the named
 * effects', particles.c). */
struct openrac_game_effect_tint;
void rac2_effect_tints(const struct openrac_game_effect_tint* tints, int count);
void rac2_tint_push(const float rgb[3], float saturation);
void rac2_tint_pop(void);

/* The mods' motors (pad_state.c; openrac_api.pad_rumble, game_motors_mute). */
int rac2_pad_rumble(int port, int small_motor, int large_motor, int ticks);
void rac2_motors_mute(const int32_t* items, int count);

/* A mod's camera (camera_override.c; openrac_api.camera_set, camera_view): 1 done, 0 outside a
 * level; and whether the world is drawn from it now. */
int rac2_camera_set(const float eye[3], const float rows[9]);
int rac2_camera_view(float eye[3], float rows[9]);
int rac2_camera_overridden(void);
/* The level camera's shake on channel 0 or 1 (camera_override.c; openrac_api.camera_shake). */
int rac2_camera_shake(int channel, float amplitude, int frames);

/* A box of flat colour in the game's screen (512 by 416, fractions kept), ABGR with 0x80 opaque
 * (ui2d.c). */
void rac2_ui_box(float left, float top, float right, float bottom, uint32_t colour);
/* Whether the pause menu's mod item `index` is the built-in keyboard and mouse's (its list row
 * shows a keyboard; mod_pages.c). */
int rac2_mod_pause_is_keyboard(int index);

/* The medium font centred on x, drawn smaller when wider than `max_width` (font.c). */
void rac2_print_fit(int x, int y, uint32_t colour, uint32_t text, int max_width);

/* The port's pages in the game's option panels (page_rows.c): rows drawn as the Camera page draws
 * its own, its colours, and at most RAC2_PAGE_SHOWN at a time. */
#define RAC2_PAGE_SHOWN 7
#define RAC2_PAGE_ROW_CHOSEN 0x80D0D0D0ull /* the cursor's row (func_0033C738's) */
#define RAC2_PAGE_ROW_OTHER 0x70808080ull  /* the other rows */
#define RAC2_PAGE_ROW_DIM 0x40505050ull    /* a row that cannot be chosen (assumed) */
#define RAC2_PAGE_ROW_TEXT 0x70B0B0A0ull   /* the rows' text */
/* How many of `rows` show now, the first shown in `*top`, moved so that the cursor's row shows. */
int rac2_page_rows_window(int rows, int cursor, int* top);
/* Row `slot` of the `shown` rows. */
void rac2_page_row_draw(int slot, int shown, unsigned long long colour, const char* text);
/* The marks that say rows are hidden above or below the window. */
void rac2_page_marks_draw(int top, int shown, int rows);
/* A text in place of the rows (a question), broken into lines that fit the panel. */
void rac2_page_text_draw(const char* text, unsigned long long colour);

/* The level's collision triangles in a box (collision_triangles.c, openrac_api.collision_triangles). */
int rac2_collision_triangles(const float lo[3], const float hi[3], void* out, int max);

/* A mod's interface with the game's own 2D (game_ui.c, interface 1.129): openrac_game_play's calls,
 * the help boxes' tick (rac2_play_frame), and the probe's lines (OPENRAC_GAME_UI_LOG=sprites) from
 * GuiSpriteElementDraw (ui2d.c), GetIconFrame (mod_gadgets.c) and the HUD's sprites (ui2d.c). */
struct openrac_game_help_box;
int rac2_help_box_show(const struct openrac_game_help_box* box);
int rac2_help_box_close(int id);
int rac2_help_box_state(int id);
float rac2_ui_text_width(const char* text, uint32_t flags, float scale);
int rac2_game_sound_play(int bank, int index, float volume);
void rac2_game_ui_tick(void);
/* OpenRAC Commando's 1.135: the screen the mods' elements last went on (game_ui.c), a moby's and the
 * hero's own sounds (game_ui.c), the Blitz Gun's flash hidden (weapon_quiet.c). */
int rac2_gui_screen(void);
int rac2_moby_sound_play(uint32_t moby, int sound, int loop);
void rac2_moby_sound_stop(uint32_t moby, int voice);
int rac2_hero_sound_play(int sound, int loop);
void rac2_hero_sound_stop(int voice);
int rac2_weapon_flash_hide(int item, int hide);
/* OpenRAC Commando's 1.140 (hero_aim.c): the hero's weapons aimed by a mod, the point his Lancer's
 * shots with no target fly at (for weapon_shots.c: 0 while no mod aims), and the game's line query
 * for the mods (openrac_game_play.collision_line). */
int rac2_hero_aim_set(int on, const float point[3], int32_t target_slot);
int rac2_hero_aim_point(float out[3]);
/* The mod's target while it aims (a live moby), else 0. */
uint32_t rac2_hero_aim_target(void);
/* 1.143: around the update of each moby the loop runs (weapon_shots.c): the gun in the hero's hand,
 * while a mod aims, reads an aim at the mod's point and target (put back after it). */
void rac2_hero_aim_gun_begin(uint32_t object);
void rac2_hero_aim_gun_end(uint32_t object);
int rac2_collision_line(const float from[3], const float to[3], int level, int mobys, uint32_t ignore,
                        float point[3], float normal[3], int32_t* surface, uint32_t* moby);
/* OpenRAC Commando's 1.130 to 1.134 (bench.c): solids, mobys made anywhere, the level's mobys turned,
 * scaled and hidden, any moby's own animations; openrac_game_play's calls of the same names, and
 * the kept animations' tick (rac2_play_frame). */
int rac2_solid_set(int id, const float origin[3], const float* vertices, int vertex_count,
                   const uint16_t* triangles, int triangle_count, int surface);
int rac2_solid_alive(int id);
int rac2_solid_remove(int id);
int32_t rac2_moby_create(int32_t oclass, int32_t like, const float position[3],
                         const float rotation[3], float scale, uint32_t flags);
int rac2_moby_transform(int32_t slot, uint32_t flags, const float rotation[3], float scale);
int rac2_moby_anim_info(int32_t slot, int seq, int32_t out[5], float* speed);
int rac2_moby_play_anim(int32_t slot, int seq, int frame, float blend, float speed, uint32_t flags);
void rac2_bench_tick(void);
/* OpenRAC Commando's 1.136 and 1.138 (moby_born.c): the arenas' reserves watched once a frame, and an
 * enemy's health. */
void rac2_born_frame(void);
int rac2_moby_health(int32_t slot, float set, float out[2]);
void rac2_game_ui_probe_sprite(uint32_t element);
void rac2_game_ui_probe_icon(int key, int index, int tex);
void rac2_game_ui_probe_hud(int tex, int x, int y, int w, int h);

#endif /* OPENRAC_RAC2_H */
