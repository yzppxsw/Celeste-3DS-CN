# source/ layout

The game is a port of the decompiled Celeste 1.4.0.0 (`/root/celeste_decomp`). Each file names the classes it ports in its first comment.

| folder | what lives there |
|---|---|
| `core/` | the game's spine: time step and helpers (`base`), the texture atlas, map data, live entities (`entity`), input, the Player (`player`, `player_update`, `player_states`), moving solids, level flow (`level`), wind, the per-frame update (`update`), TAS playback, the `game_*` API the platform layers call (`game_api`); also Monocle coroutines/tweens and sprites, SaveData / Session / Settings, checkpoints, mid-chapter resume, Assist Mode, and `hooks.cpp` (cutscene hook registration). |
| `entities/` | map entities, one file per class or family (`objects.cpp` holds the many small ones). The `render_*.cpp` files hold the Render halves added in the 2026-10-30 audit. |
| `cutscenes/` | the cutscene runtime (`runtime.cpp`), the NPC base (`npc.cpp`) and the `CS*` scripts per chapter (`ch0_ch2`, `ch3_ch4`, `ch4_gondola`, `ch5`, `ch6`, `farewell`, `endings`, ...). |
| `ui/` | everything drawn as UI: the Overworld / Oui screens, the 3D mountain, menus, textboxes, the HUD and bottom screen, pause menu, chapter complete, the PICO-8 scene. |
| `render/` | level-wide drawing: the level renderer (`level_render`), the frame (`frame`: draw order of one frame), stylegrounds (backdrops), particles, lighting, bloom / colour grade, distortion, screen wipes, decals, mirrors, animated tiles. |
| `audio/` | the port of `Celeste.Audio` and the generated event-name tables. |
| `platform/` | the platform layer behind `platform.h` (`plat_*`): the 3DS renderer and main loop, the ndsp audio backend and music streaming, the save file layer, shaders. The PC test harness (`host/main_host.cpp`) implements the same interface. |

Every module `foo.cpp` is its own translation unit. What other modules use from it is declared in `foo.h` next to it;
everything else in `foo.cpp` is `static` (file-local). Each `.cpp` starts with `#include "game_internal.h"`, which pulls in
the standard headers, `platform/platform.h` and all module headers in dependency order (`modules.txt` lists the modules in that order).
Includes are written from this folder (`#include "core/map.h"`); both builds pass `-Isource`.

Cutscene starters, room / tick / HUD hooks and events are registered by each module's `register...Hooks()` function, called
in module order from `registerGameHooks()` (`core/hooks.cpp`) at the start of `game_init()`.

Generated files (do not edit by hand): `render/particletypes.cpp` (`tools/gen_particles.py`), `audio/sfx_names.cpp` (`tools/audio/gen_sfx_names.py`),
`audio/portrait_sfx.cpp` (`tools/audio/gen_portrait_sfx.py`).
