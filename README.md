# Inotia 3 Remake (Cleanroom C++17 Rewrite)

A cleanroom C++17 native rewrite of *Inotia 3: Children of Carnia* with zero runtime dependency on `libgame.so`. The primary target is the Anbernic RG DS Plus (BananaOS 0.8.1, RK3566, dual 1024x768 displays), using a dynamic viewport architecture ready for Android.

## Architecture & Repository Layout

- `engine_core/`: Platform-independent C++17 game engine:
  - `assets/`: Font loader and original sprite/tile/UI pack decoders (`i_character`, `i_npc`, `i_monster0..4`, `i_tile`, `i_mapfeature`, `i_effect`, `i_ui`, `Title.png.jpg`, `MainMenu.png.jpg`, `UI.png.jpg`, `UI1..3.png.jpg`, `UI3.pngi.jpg`, `Quest.png.jpg`, `portrait0..portrait8`).
  - `combat/`: Entity state machine (`CharState`), RPN combat math (`CAL_Calculate`), damage/evasion/crit formulas (`STATUSBASE`, `EXPRESSBASE`).
  - `core/`: Main `GameApp` loop, platform interfaces, viewport and rendering abstractions, Single Source of Truth hover overlay (`getTopCursorOverlay()`).
  - `rpg/`: Inventory, equipment bonuses (`itemBasePower`), and dual save serialization (`I3NS` v2 + encrypted `save%d.dat`).
  - `shared_assets/`: Com2uS LZMA container decoder, `game.dat` (88 tables) loader, `memorytext` parser (EN/FR), PNG decoder.
  - `story/`: Event VM (`EVTSYSTEM_Process`), quest manager (`QUESTSYSTEM_*` / `QUESTLINKBASE`), and unified dialog/choice state.
  - `world/`: Collision grid (`MAP_IsBlockingByPixel`), `m*.dat` map loader (`MAP_LoadBase` / `MAP_LoadLayer`), 6-pass world map renderer, and `footY` Y-sorting.
  - `tests/`: Host native check target (`native_check.cpp`, built with `-DBUILD_NATIVE_CHECK=ON`).
- `targets/rgds_plus/`: Anbernic RG DS Plus SDL2 + Linux DRM/KMS dual-panel shell with software `RgdsRender2D`, ARM64 NEON blit, `hud_bottom`, `native_hud_adapter`, `portmaster/` (`Inotia3.sh`, `BUILD_BANANAOS.md`), and Docker `aarch64` cross-build setup.
- `targets/android_phone/`: Android NDK / Kotlin shell and OpenGL ES 2.0 renderer (`android_render2d`, `gpu_2d_renderer`, `android_hud`).
- `docs/` & `PORTING_NOTES.md`: Reverse-engineering schema notes, consolidated 1:1 parity matrix, single `UNVERIFIED` tracker, and handoff log.

## Current Rewrite Status

- **Asset Pipeline:** Com2uS LZMA decompression, `game.dat` (88 tables), `memorytext` (EN/FR), 1/2/4/8-BPP sprite/tile packs, `Title`/`MainMenu`/`UI1..3`/`Quest`/`portrait0..8`, and `UI3.pngi`.
- **World Map & NPC:** 6-pass map pipeline (`MAP_LoadBase`, `MAP_LoadLayer`, baked ground + shadow pass + `mapFeatures[0..3]` + `topTiles`), verified `anchorX`/`anchorY` & `SPR_DrawFlip` offsets, `footY` Y-sorting, exact NPC spawn positions, portal guards & story blockers, and dynamic viewport without black bars.
- **Story, Quest & Dialog:** Full `EVTSYSTEM_Process` VM + `EVTCONDBASE` + repeatable/story-blocker handling (`flags & 0x04`), `QUESTSYSTEM_*` / `QUESTLINKBASE`, Lasiel prologue <-> Lucio transition, and **100% Unified Speech Bubble Renderer** (`UI1.png` 9-slice + tail + `UI3` mini-portrait) with viewport clamping (`A` = next, `B` = cancel non-story NPC chat only).
- **Title, Class Select, UI & Save:** Authentic `Title`/`MainMenu` screen, Map 134 6-Class Selection (`NPCABILITYBASE[390..395]`), 6-Tab Pause Menu (`Status`, `Equip`, `Skill`, `Party`, `Quest`, `System`) synced two-way with the 2nd screen via `getTopCursorOverlay()`, and dual save support (`I3NS` v2 + encrypted `save%d.dat` via `ENCRYPT_GetKey`).
- **Combat, Skills & AI:** `CAL_Calculate` RPN & `STATUSBASE`/`EXPRESSBASE` formulas, `ACTDATABASE`/`ACTUNITBASE`/`EFFECTINFOBASE` with additive blending and zero-alloc effect/projectile/floating-number pools, active buff/debuff timers, knockback/stun, and party auto-battle AI.

See [PORTING_NOTES.md](PORTING_NOTES.md) for the consolidated 1:1 parity matrix, verified `libgame.so` references, and remaining `UNVERIFIED` items.

## Asset Requirement (Legal / Cleanroom Notice)

This repository contains **zero** copyrighted Com2uS assets or binaries (`game_res/`, `apktool/`, `resources/`, `sources/`, `targets/rgds_plus/dist_bananaos/`, `targets/rgds_plus_port_old_libary/`, `*.so`, `*.apk`, `*.aab`, `*.jpg`, `*.ogg`, `*.dat`, `*.i3ns`, `*.sav`, and compiled `*.aarch64` binaries are excluded via `.gitignore`). To run the engine, you must legally supply your own *Inotia 3* APK assets inside `game_res/` locally at runtime.

## Building

### Host Native Check (`engine_core`)

```bash
cmake -S engine_core -B build_host -DBUILD_NATIVE_CHECK=ON
cmake --build build_host --target inotia3_native_check
```

### Anbernic RG DS Plus (`aarch64` via Docker)

Use the cross-compilation toolchain in `targets/rgds_plus/` (see [BUILD_BANANAOS.md](targets/rgds_plus/portmaster/BUILD_BANANAOS.md) for deployment & controls):

- `targets/rgds_plus/Dockerfile.aarch64`
- `targets/rgds_plus/cmake/toolchain-aarch64.cmake`

### Android (`arm64-v8a` via Docker)

Use the Android NDK/Gradle container setup in `targets/android_phone/`:

- `targets/android_phone/Dockerfile.android`
