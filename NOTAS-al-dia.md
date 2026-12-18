# Interfaz 1.146: moby_aim_override (18-12)

Rama `commando/aim-override`, sobre dadc0f45e (1.145). Miembro nuevo al final de `openrac_api`:
`int (*moby_aim_override)(openrac_mod*, int32_t slot, int32_t target_slot, int32_t ticks)`
(mod.hpp: `has_moby_aim_override()` y `moby_aim_override(slot, target, ticks)`), y la macro
`OPENRAC_MOBY_AIM_MAX` (64). Para la habilidad de set del Defensor (un enemigo hipnotizado ataca a
otro).

- Port: se envuelve `weapon_select_aim_target` (func_002B3BA8, fila `wrap` en
  `rac2-ntsc/libraries.tsv`, solo v1.01 como las de la 1.143). Primero corre la del juego; si el
  enemigo tiene un override vivo y el juego está en juego (`rac2_in_play`), se pisa su bloque de
  apuntado (pvars+0xC: punto +0x00, blanco +0x10, found +0x14, kind +0x1C): el blanco con kind 3
  (1 si es Ratchet) y su punto subido su altura de blanco; con -1, found 0 y kind 0 con Ratchet en
  su punto, como cuando el juego no encuentra nada.
- La tabla está en `host/weapon_shots.c` junto a los estados (`moby_status`): pierde un tic por
  vuelta del bucle de mobys, se borra con los tics, si el slot cambia de clase o con el nivel. Un
  blanco que muere o cuyo slot se reutiliza pasa a «sin blanco» hasta que acaben los tics.
- Locks (`gen_api_lock.py`), referencia (`gen_reference.py`) regenerados; `gen_binding.py --check`
  limpio. En este PC gen_api_lock necesita clang de LLVM y un `string.h` de relleno en
  `C_INCLUDE_PATH` (su objetivo x86_64-linux-gnu no trae cabeceras).
- Test: `rac2_weapon_shots_test` (`aim_overrides_checked`).

# Puesta al día hasta #1309 (15-12)

Merge de `origin/develop` (74ba0b196, #1309) sobre c3322f187. Los miembros de la tabla de mods y
`sdk/include` no cambian (sigue la 1.144). Conflictos resueltos:

- `frame_pacing.h`: los includes de los dos.
- `movie.cpp`: el comentario de los dos; `movie_over` espera además los fotogramas en cola
  (`OPENRAC_MOVIE_AUDIO_MS`), porque el #1298 acaba la película según lo oído.
- `enemy_copies.c`: nuestra lógica con el nombre nuevo del oficial (`UID_COUNT`).
- `level_renderer.h`: `XrayDraw` y `SkyShells`.
- `games/rac3/decomp` pasa a cdabd77b (el oficial lo lleva ahora en git.openrac.dev).

Comprobado (15-12): compila openrac-rac2-ntsc (release); pasan mod_loader, mod_manifest,
rac2_enemy_copies, rac2_save, rac2_weapon_shots y frontend_pacing; el mod compila con este `sdk/` y
Oozla llega a jugar sin ventana. Sin probar: plataformas de Barlow (#1297), texturas de efectos y de
packs (#1300, #1305, #1306), película hasta el final (#1298), fotogramas (#1309), Alt+Tab, launcher.
Exe: `build/commando-port/al-dia-b7ee79501/`; SDK: `build/sdk-b7ee79501/sdk`.

# Port al día con el OpenRAC oficial (13-12)

Rama `commando/al-dia` (sale de `commando/oficial-traer`). Merge (no rebase) de `origin/develop`
en 863bb034a (#1261): nuestra historia se conserva entera. `commando/arreglos-oficial` sin tocar.

## Qué entra

Todo lo que el oficial tenía unido en `develop` desde la base común 050d38845 (#958): 270 commits
de primer padre. Entre ellos los que quedaban fuera por necesitar rebase (NOTAS-oficial-traer.md):

- #1039 cinemáticas en 16:9, #1087, #1098, #1167 (su reemplazo), #1144.
- #1242 mundos esféricos en la iluminación mejorada y la cámara libre, #1245, #1247, #1248,
  #1256 (edificios destructibles de Dobbo fuera del horneado de luz).
- La reorganización del oficial a sus convenciones (#1183, #1189, #1224, #1156, #1175, #1261...):
  ficheros partidos en funciones, comentarios por bloque, nombres de miembros `m_*`.
- Interfaz de mods 1.41–1.43 del oficial: imágenes del overlay (1.41, el PR 865 que ya teníamos
  como nuestra 1.103), servicios entre mods (1.42) y `play_card` / `text_table` (1.43).
- La versión del SDK deja de estar en `sdk/VERSION` (sale de las releases, #1003) y la historia
  de cada minor pasa a `sdk/changes/1.N/`.

No entran (aún sin unir en el oficial a 13-12): #1257, #1258, #1262, #1263.

## Interfaz de mods: cambio que hay que saber

- `OPENRAC_MOD_API_SHARED_LAST` pasa de 40 a 43. La tabla `openrac_api` lleva primero los miembros
  del oficial hasta 1.43, en su orden, y después nuestro bloque (1.106 en adelante). Las imágenes
  del overlay (nuestra 1.103) son ahora los miembros 1.41 del oficial, una sola vez.
- Un puerto Commando rechaza mods de 1.44 a 1.99; los del oficial hasta 1.43 cargan.
- OJO: cambian los desplazamientos de nuestros miembros en la tabla. El mod Commando Protocol
  tiene que compilarse con el SDK de esta rama (`sdk/` de este worktree); un mod compilado con el
  SDK anterior no funciona con este exe, ni el mod nuevo con un exe anterior. El manifiesto del mod
  dice "api": "1.40", así que el manifiesto no basta para detectarlo.
- Desde la 1.144 (OPENRAC_MOD_API_COMMANDO_LAYOUT, sin miembros nuevos) se detecta en los dos
  sentidos: el mod dice en `openrac_mod_info.shared_last` el SHARED_LAST de su SDK (lo escriben
  OPENRAC_MOD_DEFINE y OPENRAC_MOD_CPP). El exe rechaza un mod con otro valor («its library was
  built with an OpenRAC Commando SDK that shares OpenRAC's 1.40...»); a un mod que no dice nada (SDK
  anterior u oficial) le da la tabla SIN el bloque Commando (api_minor 43, size hasta effect_tint)
  y avisa en el registro: no lee nada en sitio ajeno, pero corre sin lo propio de Commando. El
  mod nuevo (mod.hpp) se niega a cargar en un exe Commando anterior a la 1.144 con el motivo.
  Prueba: `a_mod_of_another_layout_is_kept_off_the_block` en mod_loader_test.
- Historia 1.100–1.108 movida de la cabecera a `sdk/changes/1.100..1.108/notes.md`; locks
  (`sdk/api/*.lock`), referencia (`sdk/docs/reference/`), `script_binding.c` y `rac2.d.luau`
  regenerados con las herramientas del SDK (`gen_api_lock.py --check`, `gen_reference.py --check`,
  `gen_binding.py --check` pasan).

## Conflictos resueltos (164 ficheros)

- Tocados solo por cherry-picks del oficial o por los commits previos del PR 865: los del oficial.
- Reorganizados por el oficial (frame.cpp, world.cpp, interpolation.cpp, scene_frame.cpp,
  capture.cpp, vsync.cpp, movie.cpp, control.cpp, levels.cpp, level.cpp, level_renderer.*,
  effects*, mod_overlay.cpp, mesh.frag...): la versión del oficial y encima, a mano, nuestros
  cambios: turbo, rayos X (`XrayRenderer`), cámara dibujada (1.128), cola de audio de las
  películas, peek/poke del canal de control, clases de otros niveles (`import_foreign_classes`),
  orden de quads de efectos (`quad_order`), caras de brillo (1.108), iconos de gadgets en el
  overlay, iconos y textos de gadgets, ranuras de pausa Commando, DMA a la RAM ampliada, etc.
- rac2/host: se conservan nuestros ganchos (`__hooked` del HUD, bolts, nanotech, draw_element),
  copias de enemigos de arena, disparos del Lancer, guardado de los datos de mods
  (`save_slot_current` con `rac2_save_capture_seconds`). `hero_sound_play/stop`: el del oficial.
- Tests: los del oficial más los nuestros (manifest Commando con 1.43/1.44, páginas, arena,
  Lancer, push de golpes). Los registros de `pages_all` pasan a 16100/16200 (el oficial usa 151xx
  y 152xx para servicios).

## Comprobado (13-12)

- `openrac-rac2-ntsc` compila con el preset release. Tras el merge hubo que arreglar 4 cosas:
  `own_prop` en dos espacios de nombres, `overlay_wanted_under_hud` repetida, `release_` →
  `m_release` en profile.cpp, y `Value::kString/kNumber` en el peek/poke de control.cpp.
- Tests: mod_loader, mod_manifest, env, rac2_save, rac2_weapon_shots, rac2_enemy_copies,
  rac2_bolt_totals, rac2_bolt_limit, frontend_geometry, frontend_pacing, mc_backup y
  moby_material_pack pasan. En los tests también se quitaron una función repetida
  (`a_mod_keeps_overlay_pictures`) y dos símbolos que faltaban en rac2_enemy_copies_test.
- El mod Commando Protocol (build de pruebas) compila contra `sdk/` de esta rama.
- Juego con el mod, sin sonido y oculto (tools/escenario.py), en Aranos y en Dobbo: llega a
  jugar, el mod carga y se ven su HUD y un Commando en Dobbo. Capturas en
  `build/capturas/al-dia/`.
- `tools/pruebas/balance_reglas.sh` en main: 0 fallos.

## Pendiente

- #1257, #1258, #1262, #1263 cuando el oficial los una.
