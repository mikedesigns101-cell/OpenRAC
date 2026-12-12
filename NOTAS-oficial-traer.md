# Traer arreglos del OpenRAC oficial (12-12)

Rama commando/oficial-traer (sale de commando/arreglos-oficial). Nada compilado ni probado. Sin push.

| Commit oficial | Resultado |
|---|---|
| f2e8c0de5 #1078 copia de tarjeta | TRAIDO limpio (0bc18aae8, cherry-pick -x). mc.c + test mc_backup nuevo. |
| 84ab0f412 #1077 armadura en vuelos | YA ESTABA en la rama (8f7a4d64b); nada que hacer. Formato rac2 = 22 ya presente. |
| 0375cf141 #1087 | NO TRAIDO: necesita rebase. Retoca cutscene_wide.c, que en nuestra rama no existe (nos falta #1039 "Cutscenes in 16:9", 62775098d; el fichero se creo ahi y luego #1237 lo movio). |
| bc2ff5e3c #1098 | NO TRAIDO: igual que #1087 (depende de #1039). |
| bc243a0a1 #1167 | NO TRAIDO: reemplaza el enfoque de #1039 y toca 25 ficheros (frame.cpp, geometry, state.h, game_host.h, tsv). Necesita #1039 + rebase. |
| 5fc2feb0d #1036 | YA ESTABA (84f7a6fec). |
| f816aee68 #1148 | YA ESTABA (45f0ac150). |
| a6917e826 #1144 | NO TRAIDO: necesita rebase. Aplica sin conflicto en frame.cpp/level.h/level_instances/level_renderer.h, pero level_renderer.cpp da 2 bloques de conflicto grandes (~140 lineas que en nuestra rama no existen en esa zona: codigo movido/refactorizado). No se fuerza. |
| 43b0b19dc #1201 | YA ESTABA (1cad40d35); la parte de guardado de mods ademas coincide con nuestro 0a982ac67 (play.c). No duplicado. |
| 3e4fde773 #1044 botines | YA ESTABA (2d54e2794); decomp-patches 0001 identico byte a byte al oficial. |

## Para medir (balance)
- #1044 (ya en la rama desde antes): los botines pequenos pagan segun el limite del nivel cargado. Medir tornillos por planeta/oleada vs. economia sin farmeo (docs/diseno/04-economia-sin-farmeo.md).

## Compilar y probar tras traer
- #1078 (unico cambio nuevo): compilar con el test `mc_backup` y `mc_filter`; en juego: guardado normal, y provocar "crear nueva partida" en la pagina de tarjeta de Going Commando -> debe aparecer carpeta `.backup_<seg>_before_the_game_cleared_a_save` en la tarjeta con la copia.
- Ya presentes pero aun sin probar en esta rama: armadura en vuelos (cabina/Behind the Hero con armadura puesta; requiere re-extraer niveles formato 22), vendedor (vista previa), niebla de Gorn, halos de lamparas de Maktar, guardado de mods.
- Cinematicas 16:9: no hay nada que probar; requiere traer antes #1039 + #1087/#1098/#1167 con rebase.
