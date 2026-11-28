# A level editor's recipes in the game (OpenRAC Commando 1.130 to 1.134)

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
