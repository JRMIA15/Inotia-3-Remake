# Inotia 3 Remake (Cleanroom C++17 Rewrite)

A cleanroom C++17 native rewrite of *Inotia 3: Children of Carnia* with zero runtime dependency on `libgame.so`. The primary target is the Anbernic RG DS Plus (BananaOS 0.8.1, RK3566, dual 1024x768 displays), using a dynamic viewport architecture ready for Android.

## Architecture & Repository Layout

- `engine_core/`: Platform-independent C++17 game engine:
  - `assets/`: Font loader and sprite/tile pack decoders (`i_character`, `i_npc`, `i_monster0..4`, `i_tile`, `i_mapfeature`, `i_effect`, `i_ui`, `portrait0..portrait8`, `UI3.pngi`).
  - `combat/`: Entity state, combat math, damage/evasion/crit formulas (`STATUSBASE`, `EXPRESSBASE`).
  - `core/`: Main `GameApp` loop, platform interfaces, viewport and rendering abstractions.
  - `rpg/`: Inventory, equipment bonuses, and native save serialization.
  - `shared_assets/`: Com2uS LZMA container decoder, `game.dat` table loader, `memorytext` parser, PNG decoder.
  - `story/`: Event VM (`EVTSYSTEM_Process`), quest manager, and dialog/choice state.
  - `world/`: Collision grid, `m*.dat` map loader, 6-pass world map renderer, and Y-sorting.
  - `tests/`: Host native check target (`native_check.cpp`).
- `targets/rgds_plus/`: Anbernic RG DS Plus SDL2/OpenGL dual-screen shell (`hud_bottom`, `native_hud_adapter`) and Docker `aarch64` cross-build setup.
- `targets/android_phone/`: Android NDK / Kotlin shell and OpenGL ES renderer scaffold.
- `docs/` & `PORTING_NOTES.md`: Reverse-engineering schema notes and milestone handoff log (Phases 1 to 4).

## Current Rewrite Status

- **Asset Pipeline:** Com2uS LZMA decompression, `game.dat` (88 tables), `memorytext`, sprite/tile packs, `portrait0..portrait8`, and `UI3.pngi`.
- **World Map:** 6-pass rendering with verified tile `anchorX`/`anchorY` offsets, Y-sorted props/entities, exact NPC spawn positions, and dynamic viewport without black bars.
- **Story & Dialog:** Event VM (`EVTSYSTEM_Process`), original `UI3`/`Quest` portrait dialog panel with expression layers, and dynamic speaker-anchored speech bubbles (`UI1` 9-slice + tail) with viewport clamping.
- **Characters & Animation:** Unified costume/palette resolution across ClassSelect, Prologue, Hero, Party allies, and Pause Menu preview; `SPR_DrawFlip` anchor fix; original shadow sprite (`i_ui.dat.jpg` chunk 154); pixel-snapped positions and anti-flicker stop/wall transitions.
- **UI & Combat:** 6-tab Pause Menu (`Status`, `Equip`, `Skill`, `Party`, `Quest`, `System`), dual-screen HUD synchronization, active skills, buff/debuff timers, knockback, stun, and party AI.

See [PORTING_NOTES.md](PORTING_NOTES.md) for detailed reverse-engineering findings, milestone status, and remaining `UNVERIFIED` items.

## Asset Requirement (Legal / Cleanroom Notice)

This repository contains **zero** copyrighted Com2uS assets or binaries (`game_res/`, `apktool/`, `.so`, `.apk`, `.jpg`, `.ogg`, `.dat`, save files, and build outputs are excluded via `.gitignore`). To run the engine, you must legally supply your own *Inotia 3* APK assets inside `game_res/` locally at runtime.

## Building

### Host Native Check (`engine_core`)

```bash
cmake -S engine_core -B build_host
cmake --build build_host
```

### Anbernic RG DS Plus (`aarch64` via Docker)

Use the cross-compilation toolchain in `targets/rgds_plus/`:

- `targets/rgds_plus/Dockerfile.aarch64`
- `targets/rgds_plus/cmake/toolchain-aarch64.cmake`
