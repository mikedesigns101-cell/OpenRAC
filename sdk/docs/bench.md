# A level editor's recipes in the game (OpenRAC Commando 1.130 to 1.138)

Native mods, Going Commando (NTSC-U v1.01) only. These calls give a level editor's recipe (CommandoBench's
maps and animations) a real effect in the game: props that are floor and wall, mobys of the level's classes
placed anywhere, the level's own mobys and ties changed at each of its loads, and any moby's animations
played or posed. Each has its guard in `mod.hpp` (`has_prop_solid`, `has_moby_create`, `has_moby_edit`,
`has_tie_edit`, `has_moby_anim`): ask it before the call, never in a try/catch.

## Solid props (`prop_solid`, 1.130)

```cpp
const int id = mod.api()->prop_create(mod.handle(), "platform.glb");
// ... prop_pose it, then:
const float lo[3] = {-2, -2, 0}, hi[3] = {2, 2, 0.5f};
mod.prop_solid_box(id, lo, hi);          // or prop_solid(id, &solid) with triangles
```

- The faces go to the game as a moby's collision: the hero stands on them and runs into them (his capsule
  passes and ground probe), and the game's other queries (shots, the camera, other mobys) meet them as they
  meet a crate's. A box, or up to `OPENRAC_SOLID_VERTICES_MAX` (256) vertices and
  `OPENRAC_SOLID_TRIANGLES_MAX` (1024) triangles, counter-clockwise seen from outside (glTF), one-sided
  unless `OPENRAC_SOLID_TWO_SIDED` (which counts each triangle twice).
- In the prop's mesh coordinates: the pose's matrix, its scale included, takes them to the world. Once
  posed every vertex must lie within `OPENRAC_SOLID_REACH` (31 units) of the prop's place on each axis (the
  game keeps a moby's collision vertices as s16 in 1/1024 of a unit): split a larger floor into several
  props. The log says once when a solid reaches past it.
- It follows `prop_pose` each tick the pose changes, and stays while the prop is hidden (an invisible wall:
  a hidden prop with a solid). Not a joint `prop_attach` fixes it to. A moving solid does not carry the hero
  (the game's riders use their own records).
- `surface`: the faces' type byte, as the level's own faces carry it (bits 0-4 the surface id, 5-6 the
  footstep class); -1 for `OPENRAC_SOLID_SURFACE`. Type 0 is water to the game: the hero falls through it.
- At most `OPENRAC_SOLIDS_MAX` (64) for all mods. Each takes a spare moby slot of the level's pool
  (`moby_pool_raise` adds slots); none free: the log says so and the call is tried again each tick.

## Mobys anywhere (`moby_create`, 1.131)

```cpp
const float at[3] = {506, 319, 117};
int slot = mod.moby_create(2501, at, 3.14f, OPENRAC_CREATE_ON_FLOOR | OPENRAC_CREATE_WAKE);
```

- A copy of a placed moby of the class (`like`: its slot, or -1 for the first one that may be copied), with
  its data and its parts, as `moby_copy` makes one, of any kind (enemies, crates, objects), then moved to the
  place (`moby_relocate`'s path: its sphere, cells and own places) and turned and scaled. The template's
  scene-chunk bit (+0x34's 0x80) is cleared on the copy (the chunks show and hide only placed mobys).
- `OPENRAC_CREATE_BARE`: when the level places none of the class, a bare moby of a loaded class (pvars
  zeroed): a class whose update reads its level data may stand still or misbehave.
- Answers: the slot, or `OPENRAC_CREATE_NO_CLASS` (not loaded), `_NO_TEMPLATE` (none placed),
  `_NOT_COPYABLE` (the placed ones are scripted: a group's member, named by the level's data, or listed:
  bosses, turrets, spawners), `_NO_ROOM` (no spare slot, or the copies' room for pvars past 0x80 bytes, 1.5
  MiB, or 1024 copies a load), `OPENRAC_RELOCATE_NO_FLOOR` with `OPENRAC_CREATE_ON_FLOOR`.
- Spare slots come from the level's pool; a copy keeps the death record of its template (its kill does not
  mark the original's in the save).

## The level's own mobys and ties at each load (`moby_edit` 1.132, `tie_edit` 1.133)

```cpp
openrac_level_edit e{};
e.size = sizeof e;
e.level = 2;                      // Maktar
e.index = key;                    // moby_edit: the placed moby's key (openrac_moby.key = moby_uid)
e.flags = OPENRAC_EDIT_MOVE | OPENRAC_EDIT_TURN;
e.position[0] = 509.3f; /* ... */ e.rotation[2] = 1.0f;
mod.moby_edit(e);
```

- An edit is kept until the mod unloads (or the same moby or tie is edited with flags 0) and is made at each
  load of its level, after a death too. Mobys: 2 ticks into the load (once their own starts ran) and again at
  30; a hidden one each tick.
- `OPENRAC_EDIT_HIDE`: a moby is not drawn, has no collision and its update stops (its slot stays: the
  level's scripts that name it still find it); `_REMOVE` frees it (not a death); `_MOVE` (with its own
  places, anywhere), `_TURN` (the game's turn, radians), `_SCALE` (its collision and sphere follow).
- Ties: `index` is the tie's place in the level's list (the extraction's placements.json `ties`, the order
  `tie_hide` uses). `_HIDE`, or `_MOVE`, `_TURN` and `_SCALE` together: the tie drawn at the matrix they make
  (turns about x, then y, then z). Picture only: a tie's collision is baked into the level's collision mesh
  and stays where the tie was; give the new place a `prop_solid`.

## Animations of any moby (`moby_anim_info`, `moby_play_anim`, 1.134; `moby_set_pose`)

- `moby_anim_info(slot, seq, out)`: the class's seq slots, seq `seq`'s frames (0: not in this level), whether
  `moby_play_anim` plays it, and the seq, frame and step the moby shows.
- `moby_play_anim(slot, seq, frame, blend_ticks, speed, flags)`: starts one of the moby's own seqs as the
  game does (blended or at once). The moby's own update may start another; `OPENRAC_MOBY_ANIM_KEEP` starts
  it again whenever that happens, until `OPENRAC_MOBY_ANIM_RELEASE`, the moby goes or the level loads. The
  hero's seqs are packed (only his own update unpacks them): `OPENRAC_HOOK_REFUSED`; use `hero_play_anim`.
- A pose of the mod's own, any moby (enemies, the weapon in the hero's hand, the hero): `mod.moby_set_pose`
  (1.35's `moby_set_joint_poses`) each tick it changes. Each joint's turn from its parent as the game stores
  it (glTF's quaternion with x, y and z negated) and its place in the parent in model units (the class's rest
  place of the joint: class +0x18, 16 bytes a joint, / 1024). Drawing only; at most
  `OPENRAC_JOINT_OFFSETS_MAX` (128) joints for all mods at once (the hero has 111: send 110, the root is the
  game's). The weapon in the hand is a moby of its own: its slot is the live moby of `hero_held`'s class
  nearest the hero (`hero_held`'s `slot` is the hand's, not the table's).
- The extractor writes the hero's seqs too (its packed frames unpacked as the game's decoder does,
  `extractor/moby_anim.py` `unpack_frame`): `moby_0.glb` of an extracted level carries them as glTF
  animations (`ratchet_seq_NNN`), beside the enemies' and the weapons' (`seq_NN_loop`). Derived from the
  disc: kept on the player's computer, never shipped.

## Checked (Maktar, `build/commando-port/bench/testmod`, hidden and silent)

- Solid: Ratchet dropped from 6 units lands on a 4 x 4 x 0.5 platform 3 units up (z +3.500; without the
  solid, the floor: +0.000); walking east into a 0.5-wide wall he stops at +2.273 (its face at +2.75) and
  slides along it (without: on to +8.4); the platform posed 6 units north, he lands on its new place.
- `moby_create`: a Brute copied 6 units east on the floor walks (state 2, then 5, 2 units moved in 3 s); a
  crate (class 511) copied, live at its place, not hidden, but its drawn flag (+0x31) stays 0 and the
  pictures do not show it clearly: not confirmed drawn; class 9999: `_NO_TEMPLATE`, bare: `_NO_CLASS`.
- `moby_edit` on four crates (hide, move 4 + turn, scale 2, remove): all made, and made again after the level
  loaded again.
- `tie_edit` on tie 329 (Maktar's block by the tower): hidden, and drawn 7 units away turned.
- `moby_play_anim` of a Brute's seq 2 kept for 3 s; the hero's seq refused; `moby_set_pose` of every joint of
  a Brute, the Lancer in the hand and the hero, each seen in the pictures.

## A moby's joints where they are drawn (1.135)

`moby_joint_position(slot, joint, out)` and `moby_joint_frame(slot, joint, out)` answer on Going Commando since
OpenRAC Commando's 1.135 (before, they answered `OPENRAC_HOOK_UNKNOWN` there): from the poses the frame draws the moby
with (its animation, the mods' joint offsets and poses), its place `+0x10`, its scale `+0x2C` and its turn's rows
`+0xC0`, as the game's own `moby_transform_joint_to_world` makes a joint's place. Any moby, the hero too (111
joints). Checked in Maktar (`OPENRAC_JOINT_CHECK=1`, rac2/host/game_ui.c): the Lancer in the hero's hand (class
1490, a moby the game puts at his hand) was 0.0000 units from the hero's joint 56, the palm, in every reading.

## Every enemy as a Commando (1.136 to 1.138)

Three calls let a mod turn any enemy of the game into one of its own, the ones the game makes while the level
runs too. Guards: `has_on_moby_born`, `has_moby_health`; the new `moby_create` flags need `api_minor >= 137`.

### Enemies the game brings into play (`on_moby_born`, 1.136)

```cpp
static void born(void*, const openrac_moby_born* b) {
    if (b->reason == OPENRAC_BORN_WAVE)     { /* its look: moby_model_slot, prop_attach, layers */ }
    if (b->reason == OPENRAC_BORN_RELEASED) { mod.moby_health(b->slot, 7.0f); }
    if (b->reason == OPENRAC_BORN_MADE)     { /* a spawner's or a script's: look and health at once */ }
}
// in openrac_mod_load:
if (mod.has_on_moby_born()) mod.on_moby_born(born);
```

- `OPENRAC_BORN_MADE`: an enemy (a class of the bestiary's kind) the game made with CreateMoby while the level
  plays: a spawner's wave, reinforcements, a part an enemy makes. Told right after its first update (the
  maker has filled its data and the class has started it), before the frame draws it; `creator` is the slot
  of the moby whose update made it, -1 for a script. The port's own mobys and a mod's (`moby_create`,
  `moby_copy`, `moby_spawn`) are not told. A slot override (`moby_model_slot`) left from the slot's last
  moby is dropped first.
- `OPENRAC_BORN_WAVE`: an arena's member leaving its reserve for the pod that carries it in. Maktar's arena
  (controller 2905, the classes 2850, 2506, 3131, 3134 and the mods' copies of them) and Joba's (controller
  3466, the classes 3575, 3535, 3572, 3480, 3577, 3383; watched, not copied). Set its look here.
- `OPENRAC_BORN_RELEASED`: the pod lets it go into the fight. The class's own setup has just run
  (Maktar's gladiators: `armed_enemy_setup` gives back their health): set its health here, not before.
- `times`: a beaten member goes back to the reserve and comes out again in a later wave; it is told
  again each time (`times` 2, 3...) and is a new moby to the game, so the mod converts it again.
- Leave its class (+0xAA), its state (+0x20), its owner (+0xB8) as they are: the arena claims members by
  class and state and its wave ends by their health.
- Without a mod listening the game notes nothing (the identity check against 9c64e78e8 holds).

### Copies of what the copies refused (`moby_create` flags, 1.137)

- `OPENRAC_CREATE_SCRIPTED`: a placed moby of a set piece (a group of several classes, one the level's data
  names, one with a script slot), or one the level placed with no reward (its copy drops nothing either),
  may be the template. Pvars up to 0x2000 bytes (other copies: 0x800).
- `OPENRAC_CREATE_LISTED`: a class of the port's list (bosses, turrets, the crystal fields' creatures, the
  Y.E.T.I.s, Siberius's cart riders) may be the template.
- `OPENRAC_CREATE_LIVE`: a live moby the game made (a spawner's) may be the template (`like` its slot, or -1
  for the first one of the class): its slot's 0x80 bytes of pvars are copied.
- Such a copy is detached: its group byte (+0x21) is none and it is on no group's list, so no squad, wave or
  door counts it. It keeps what its template's data names (the level's other mobys), its save id (its
  death's marks are put back) and its parts. Whether the class then runs, fights and dies is the class's:
  the classes checked are below.

### An enemy's health (`moby_health`, 1.138)

`moby_health(slot, set, out)`: out[0] the health the hits take away from, out[1] the float after it (the
health it started from where the class keeps one: the Brute's; 0 for Maktar's gladiators); `set` above 0
sets the health, and the second float with it only where it was at least the health. The block is the one
the enemy's pvars start by naming, checked to lie in its own pvars. The challenge mode's multiplier is in
the values read.

### Converting an enemy already in the level

A placed enemy is converted in place with the calls the mods already have: its look with
`moby_model_slot` (a whole model, skinned with `OPENRAC_MODEL_GAME_POSE` to keep the class's animations) or
`prop_attach` to its joints (`moby_joint_position`, 1.135, says where they are drawn), its health with
`moby_health`, its scale with `moby_edit` (`OPENRAC_EDIT_SCALE`, at each load) and its behaviour with
`on_moby_update` (its update skipped or followed), `moby_play_anim` (its own seqs) and the class's own
state function (`moby_set_state`, `func_002A7750`, through `function`). Nothing more of the port is needed;
what a mod must not do is change the class number: the level's scripts, squads and the arenas find their
mobys by it.

### Checked

- Maktar, hidden and silent, the test mod `born-test` (build/commando-port/enemigos2/testmod): challenge 0
  entered through the controller's state 2; 46 wave births, 46 releases; one gladiator converted at each of
  its three births (the bench box model on its slot, health 2.00 to 7.00 at release, read 7.00 in the
  fight); the challenge won as without the conversion (controller states 11, 5, 6; wave 6).
- Joba: the controller (3466) sent into state 2; 35 wave births and 35 releases of its six fighter classes.
  `moby_health` answers `OPENRAC_HOOK_UNKNOWN` for its fighter 3577 (no health block in its own pvars).
- Copies with the 1.137 flags, one test per planet on foot, each made 6 units from Ratchet at the level's
  start and hit (`moby_hit`, 50 a hit) from 500 frames on. Moved, changed state and died, the level going
  on: 4092 (Endako), 2502, 4095, 3098 (Tabora), 3260 (Dobbo, Yeedil), 3318 (Joba), 3747 (Boldan,
  Snivelak), 4304 (Grelbin), 2648 (Barlow), 3776 (Damosel). Died too, but with a catch: 4098, 2410
  (Tabora) and 3927 (Grelbin) drop the crystals and moonstones that mark their original's save id; 4785
  (Todano's boss) is a boss without its script; 3369 and 3370 (Siberius) stand still without the cart.
  Made but idle (no state change, health unchanged) with Ratchet that far: the bosses and most of the set
  pieces' members (they wait for their scripts). Not usable: 3679 (its copy flies off), 3104 (rises 11
  units and stays), 3809 (flies off, or vanishes), 2345 (pvars past 0x2000 bytes).
- Without mods, against 9c64e78e8 in Maktar and Oozla: the same mobys (408 and 246 lines), the same save
  (99264 bytes) and the same picture at frame 900 (0 pixels apart).
