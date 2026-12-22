# Inotia 3: Children of Carnia — Full Cleanroom C++17 Rewrite Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rewrite the entire Inotia 3 game engine and gameplay logic into a standalone, cleanroom C++17 native engine (`engine_core/`) with clearly separated target folders (`targets/rgds_plus/` and `targets/android_phone/`), reusing **100% of the original Inotia 3 sprites, portraits, UI sheets, and audio** from user-supplied `game_res/`, maximizing the RG DS Plus 1024×768 2nd screen, and cleaning up all unused legacy folders/files.

**Architecture:** Reorganize the workspace into 3 crystal-clear top-level pillars:
1. `engine_core/` — shared pure C++17 engine & full RPG logic (zero SDL/DRM/JNI dependencies).
2. `targets/rgds_plus/` — dedicated **Anbernic RG DS Plus (BananaOS / PortMaster)** dual-screen frontend (`512×384` integer 2× top screen + maximized `1024×768` touch/stylus 2nd screen + DRM/KMS NEON + `Dockerfile.aarch64`).
3. `targets/android_phone/` — dedicated **Android Single-Screen Phone (`arm64-v8a`)** frontend (GLES 2.0 widescreen 60 FPS + Carnia virtual gamepad/HUD + runtime APK/ZIP importer + `Dockerfile.android`).

The existing HLE runtime is kept temporarily inside `engine_core/legacy_hle/` only as a reference oracle until Milestone 6 cutover, then removed along with all obsolete web/Capacitor/Electron/Node prototype files.

**Tech Stack:** C++17, CMake, zlib, OpenGL ES 2.0 (Android), Linux DRM/KMS + ARM64 NEON + SDL2/SDL2_mixer (RG DS Plus), Kotlin + Android NDK 26.3 (`arm64-v8a`), Docker (`inotia3-aarch64`, `inotia3-android`).

**Spec:** Derived from reverse-engineered docs (`re_rgds/docs/BANANAOS_ARCHITECTURE.md`, `re_rgds/docs/GAMEDATA_SCHEMA.md`, `re_rgds/docs/SYMBOLS_AND_SUBSYSTEMS.md`, `DESIGN.md`, `PORTING_NOTES.md`).

## Global Constraints
- **Zero copyrighted assets in repo or APK:** Only cleanroom code and loaders; users supply original APK assets (`game_res/`).
- **100% Authentic Original Visual Assets:** Never replace gameplay sprites, tiles, characters, monsters, boss art, skill/item icons, portraits, or world map with placeholder shapes—decode and render directly from original `game_res/` (`i_tile.dat`, `i_mapfeature.dat`, `i_pack.dat`, `UI3.png`, `skillicon.png`, `Item1.png`, `Item2.png`, `worldmap.png`, `worldmap_focus.pngi`, `portrait*.png`, `i_imgfont.dat`, `font.fnt`, `*.ogg.jpg`).
- **RG DS Plus 2nd Screen Maximization:** Keep top screen (`1024×768`) 100% pure gameplay (`512×384` integer 2×); push ALL interactive RPG decks—Party Cards, 3×2 Skill/Item Grid, full Inventory Bag Grid, 8-Slot Equipment + Stat Compare, Skill Tree & Quick-Assign, Shop & Mixture Crafting, Quest Journal, Interactive Local + World Map (`worldmap.png`), and Save/System—onto the `1024×768` touch/stylus bottom screen using authentic game icons & portraits.
- **Minimal File-Reading Discipline:** Executors MUST ONLY read the exact files listed under each task's `Files:` section (plus specific `GAMEDATA_SCHEMA.md` table offsets or single-symbol disassembly when verifying a formula). Never scan unused directories.
- **Lean Verification Discipline (No Excessive Tests):** Do NOT write unit tests for trivial getters, data structs, or individual helper functions. Each milestone has **exactly one** focused build + smoke/integration check.
- **Cross-Save Compatibility:** Native save format (`I3NS`) MUST be endian-safe, versioned, atomic (`.tmp -> rename`), and identical between `targets/android_phone/` and `targets/rgds_plus/`.

## Review Focus
1. **Event/Cutscene Softlocks (`EVTSYSTEM`):** Unknown or unimplemented event opcodes in `EVTCMDBASE` must log and safely advance/no-op rather than freezing input.
2. **Portal/Collision Spawn Traps:** Warping into a blocked tile (`0x8000`) must snap to the nearest walkable neighbor tile.
3. **Authentic Sprite/Palette Alignment:** Costume palettes (`CHARACTERCOSTUMEPALETTEBASE`), monster frames (`MONSTERCOSTUMEBASE`), and map color sets (`MAPCOLORBASE`) must match original `i_pack.dat`/`i_tile.dat` indices without color shifts or clipping.
4. **Quest `completeType` (0..7) & Boss Triggers:** All quest types (including Hunt `type=4` + `QUESTDROPBASE`) and boss death triggers must advance story progression reliably.
5. **Safe Workspace Cleanup:** Deleting legacy files must NEVER remove user-supplied `game_res/` backups or break either Docker build (`inotia3-aarch64` / `inotia3-android`).

---

## Target Workspace Structure (Jelas & Terpisah)

```text
d:\Inotia 3\
├── engine_core/                    # SHARED C++17 ENGINE (dipakai bersama RG DS Plus & Android)
│   ├── CMakeLists.txt
│   └── src/
│       ├── shared_assets/          # Dipindah dari re_rgds: lzma_com2us, asset_formats, game_database, png_decoder, bitmap_font_data
│       ├── core/                   # engine_types.hpp, platform_ifaces.hpp, game_app.hpp/.cpp (60 FPS loop)
│       ├── assets/                 # sprite_pack.hpp/.cpp (i_tile, i_mapfeature, i_pack, UI3, pngi, imgfont), font_loader.hpp/.cpp
│       ├── world/                  # world_map.hpp/.cpp (9 layers + MAPCOLORBASE), collision.hpp/.cpp
│       ├── combat/                 # stats_formula, entity, skill_system, ai_controller
│       ├── rpg/                    # inventory, shop_mixture, native_save (I3NS)
│       ├── story/                  # quest_manager, event_vm, boss_ai
│       └── ui/                     # native_menus.hpp/.cpp, hud_bridge.hpp/.cpp
│
├── targets/
│   ├── rgds_plus/                  # KHUSUS ANBERNIC RG DS PLUS (BananaOS / PortMaster)
│   │   ├── CMakeLists.txt
│   │   ├── Dockerfile.aarch64
│   │   ├── cmake/toolchain-aarch64.cmake
│   │   ├── portmaster/             # Inotia3.sh, port.json, gamelist.xml, cover/icon
│   │   ├── dist_bananaos/          # Output siap copy ke SD card BananaOS
│   │   └── src/                    # main_rgds.cpp, dual_screen.cpp (NEON DRM 512x384 2x),
│   │                               # rgds_bottom_deck.cpp (maximized 1024x768 2nd screen), audio_sdl.cpp, input_rgds.cpp
│   │
│   └── android_phone/              # KHUSUS ANDROID HP SINGLE-SCREEN (arm64-v8a APK)
│       ├── Dockerfile.android
│       ├── settings.gradle.kts, build.gradle.kts, gradle.properties
│       └── app/
│           └── src/main/
│               ├── cpp/            # CMakeLists.txt, gpu_2d_renderer, gpu_ui_assets, android_hud, android_engine, jni_bridge
│               └── java/com/inotia3/engine/  # MainActivity, GameGLSurfaceView, AssetImporter, AndroidAudioEngine, NativeEngine
│
├── docs/                           # Dokumentasi arsitektur, schema game.dat, & plans
├── PORTING_NOTES.md
├── DESIGN.md
└── .gitignore
```

**Folder & File Lama yang Akan Dihapus (di Task 1 & Final Cleanup):**
- Prototype Web/Electron/Capacitor & Node TS yang sudah tidak terpakai: `apps/web-client/`, `apps/pc-electron/`, `apps/android-capacitor/`, `packages/`, `package.json`, `package-lock.json`, `tsconfig.json`, `tsconfig.base.json`, `vitest.config.ts`, `README.txt`.
- Folder build/dump lama yang tergantikan: `extracted/`, `re_rgds/build_x86/`, `re_rgds/build_aarch64/`, dan `re_rgds/` + `apps/` kosong setelah migrasi penuh ke `engine_core/` + `targets/rgds_plus/` + `targets/android_phone/`.
- *(Aman: folder lokal user `apktool/`, `resources/`, `sources/` tidak disentuh kecuali user mengonfirmasi secara eksplisit).*

---

### Task 1: Workspace Reorganization, Legacy Cleanup & Authentic Asset/Sprite Pipeline (Milestone 1)

**Files:**
- Create: `engine_core/CMakeLists.txt`
- Move/Create: `engine_core/src/shared_assets/` (`lzma_com2us`, `asset_formats`, `game_database`, `png_decoder`, `bitmap_font_data` from `re_rgds/engine/src/`)
- Create: `engine_core/src/core/engine_types.hpp`, `platform_ifaces.hpp`
- Create: `engine_core/src/assets/sprite_pack.hpp`, `sprite_pack.cpp`
- Create: `engine_core/src/assets/font_loader.hpp`, `font_loader.cpp`
- Move: `re_rgds/` platform files → `targets/rgds_plus/`; `apps/android-native/` → `targets/android_phone/`
- Delete (unused legacy prototype): `apps/web-client/`, `apps/pc-electron/`, `apps/android-capacitor/`, `packages/`, `package.json`, `package-lock.json`, `tsconfig.json`, `tsconfig.base.json`, `vitest.config.ts`, `extracted/`
- Modify: `.gitignore` (update build ignore paths for `targets/rgds_plus/build_*` and `targets/android_phone/`)

**Interfaces:**
- Consumes: `loadAssetFile()` (`asset_formats.hpp`), `GameDatabase` (`game_database.hpp`), `decodePngRgba()` (`png_decoder.hpp`).
- Produces: `IRender2D`, `IAudioSink`, `SpritePack` (decodes original `i_tile.dat`, `i_mapfeature.dat`, `i_pack.dat` + costume/monster palettes, `UI3.png`, `skillicon.png`, `Item1.png`, `Item2.png`, `worldmap.png`, `worldmap_focus.pngi`, `i_imgfont.dat`), `FontLoader`.

- [ ] **Step 1:** Reorganize directory tree into `engine_core/`, `targets/rgds_plus/`, and `targets/android_phone/`; delete unused legacy Node/Web/Electron/Capacitor/extracted directories; update `CMakeLists.txt` and `.gitignore`.
- [ ] **Step 2:** Define `engine_types.hpp` and `platform_ifaces.hpp` (pure C++17, zero SDL/GL/JNI) with `ViewportConfig` (`512×384` for RG DS Plus, widescreen for Android).
- [ ] **Step 3:** Implement `SpritePack` (`sprite_pack.hpp/.cpp`) decoding authentic Inotia 3 tiles (`i_tile.dat` + `MAPCOLORBASE`), map features (`i_mapfeature.dat`), character/monster/effect animations (`i_pack.dat` + `CHARACTERCOSTUME*` / `MONSTERCOSTUME*` / `ANIMATION*`), UI/icon/portrait/worldmap PNGs, and bitmap damage numbers (`i_imgfont.dat`).
- [ ] **Step 4:** Implement `FontLoader` (`font_loader.hpp/.cpp`) for `font.fnt` + `memorytext_*.dat.jpg` (EN/FR/JP/ZH + optional external UTF-8 Indonesian file).
- [ ] **Step 5 (Single Milestone Check):** Build & run `inotia3_native_check --check-assets <game_res>` in `inotia3-aarch64` Docker confirming `game.dat` (88 tables), `i_tile.dat`, `i_mapfeature.dat`, `i_pack.dat`, `UI3.png`, `skillicon.png`, `worldmap.png`, and `m10.dat` decode cleanly.

---

### Task 2: World Map Renderer, Smooth Widescreen/4:3 Camera, Collision & Portals (Milestone 2)

**Files:**
- Create: `engine_core/src/world/collision.hpp`, `collision.cpp`
- Create: `engine_core/src/world/world_map.hpp`, `world_map.cpp`

**Interfaces:**
- Consumes: `MapData`, `GameDatabase::mapInfo()` / `mapColorSet()`, `SpritePack`, `IRender2D`, `IAudioSink`.
- Produces: `CollisionGrid` (`isWalkable`, `moveWithSlide`, `findNearestWalkable`), `WorldMap` (`loadMap`, `updateCamera`, `renderGroundLayers`, `renderOverlayLayers`, `checkPortal`).

- [ ] **Step 1:** Implement `CollisionGrid` (`collision.hpp/.cpp`): 16×16 tile blocking (`0x8000`), wall sliding, and spiral `findNearestWalkable()` for safe portal spawning.
- [ ] **Step 2:** Implement `WorldMap` (`world_map.hpp/.cpp`): authentic 9-layer tile/feature rendering with `MAPCOLORBASE` palettes, Y-sorted feature overlay, smooth 60 FPS interpolated camera for both `512×384` (RG DS Plus) and widescreen (Android), portal triggers, and automatic map BGM/ambience switching.
- [ ] **Step 3 (Single Milestone Check):** Run `inotia3_native_check --check-world <game_res>` verifying `m10` walk/wall-slide + portal warp to walkable destination tile.

---

### Task 3: Entities, 6-Class Stats, Combat, Skills, Buffs & AI (Milestone 3)

**Files:**
- Create: `engine_core/src/combat/stats_formula.hpp`, `stats_formula.cpp`
- Create: `engine_core/src/combat/entity.hpp`, `entity.cpp`
- Create: `engine_core/src/combat/skill_system.hpp`, `skill_system.cpp`
- Create: `engine_core/src/combat/ai_controller.hpp`, `ai_controller.cpp`

**Interfaces:**
- Consumes: `GameDatabase` (`CHARCLASSBASE`, `STATUSDICEBASE`, `ATTRINITBASE`, `ACT*`, `BUFF*`, `CHARACTERSTATEBASE`, `MONDATABASE`, `MONSKILLBASE`, `MONSTERDROPBASE`, `MAXLEVELBASE`), `CollisionGrid`, `SpritePack`.
- Produces: `CombatWorld` (`spawnParty`, `spawnMapMonsters`, `tick`, `triggerAttack`, `castSkill`, `switchLeader`, `renderEntities`), `Entity`, `ComputedStats`, `LootDropEvent`.

- [ ] **Step 1:** Implement `stats_formula.hpp/.cpp` (level-up growth, `STR/DEX/VIT/INT/MEN` → `HP/MP/DMG/M.DMG/DEF/M.DEF/CRT/EVD`, physical/magical/crit/evade damage).
- [ ] **Step 2:** Implement `entity.hpp/.cpp` using original `i_pack.dat` sprite animation frames, costume palettes, floating damage numbers (`i_imgfont.dat`), and timed buffs list.
- [ ] **Step 3:** Implement `skill_system.hpp/.cpp` (MP cost, cooldowns, melee/AoE/projectile hitboxes + original skill effect sprites from `EFFECTINFOBASE`/`ACT*`, buff/debuff timers, passives).
- [ ] **Step 4:** Implement `ai_controller.hpp/.cpp` (Party follow/assist/heal/unstuck teleport + Monster patrol/aggro/skills/leash).
- [ ] **Step 5 (Single Milestone Check):** Run `inotia3_native_check --check-combat <game_res>` verifying basic attack + `Raging Charge` (`actId=14`), MP deduction, cooldown, damage > 0, monster death, EXP gain, and loot drop.

---

### Task 4: Inventory, Equipment, Shops, Mixture & Cross-Save `I3NS` (Milestone 4)

**Files:**
- Create: `engine_core/src/rpg/inventory.hpp`, `inventory.cpp`
- Create: `engine_core/src/rpg/shop_mixture.hpp`, `shop_mixture.cpp`
- Create: `engine_core/src/rpg/native_save.hpp`, `native_save.cpp`

**Interfaces:**
- Consumes: `GameDatabase` (`ITEM*`, `DEALINFOBASE`, `MIXTUREBASE`), `Entity`, `ComputedStats`.
- Produces: `Inventory`, `ShopSystem`, `MixtureSystem`, `NativeSave` (`saveAtomic`, `load`).

- [ ] **Step 1:** Implement `inventory.hpp/.cpp` (bags, stackable items, 8 equip slots/char with item stat bonuses, 12-slot shortcut bar `Page A`/`Page B`).
- [ ] **Step 2:** Implement `shop_mixture.hpp/.cpp` (NPC vendor buy/sell, Fusion/Mixture crafting, Mercenary roster).
- [ ] **Step 3:** Implement `native_save.hpp/.cpp` (versioned `I3NS` binary format + CRC32 + atomic `.tmp -> rename`, cross-compatible between `targets/rgds_plus/` and `targets/android_phone/`).
- [ ] **Step 4 (Single Milestone Check):** Run `inotia3_native_check --check-rpg <game_res>` verifying equip stat delta, mixture craft, and save/load round-trip.

---

### Task 5: NPCs, Quests, Story Event/Cutscene VM & Boss AI (Milestone 5)

**Files:**
- Create: `engine_core/src/story/quest_manager.hpp`, `quest_manager.cpp`
- Create: `engine_core/src/story/event_vm.hpp`, `event_vm.cpp`
- Create: `engine_core/src/story/boss_ai.hpp`, `boss_ai.cpp`

**Interfaces:**
- Consumes: `GameDatabase` (`NPC*`, `QUEST*`, `EVT*`, `CHOICEBASE`), `WorldMap`, `CombatWorld`, `Inventory`.
- Produces: `QuestManager`, `EventVm`, `BossAi`.

- [ ] **Step 1:** Implement `quest_manager.hpp/.cpp` covering all `completeType` 0..7 (`QUESTDROPBASE`, prerequisites, rewards, authentic `!`/`?` NPC indicators).
- [ ] **Step 2:** Implement `event_vm.hpp/.cpp` (`EVTCONDBASE` + `EVTCMDBASE` cutscene VM: authentic portrait dialog boxes, camera pan, actor move/emote, fade, warp, boss spawn, `CHOICEBASE` choices, unskippable guard, safe skip on unknown opcodes).
- [ ] **Step 3:** Implement `boss_ai.hpp/.cpp` (multi-phase boss skills, AoE telegraphs, adds, death event triggers).
- [ ] **Step 4 (Single Milestone Check):** Run `inotia3_native_check --check-story <game_res>` verifying `m10` prologue cutscene advance/skip + 1 talk quest + 1 hunt quest + flag persistence.

---

### Task 6: Authentic Native UI, Maximized RG DS 2nd Screen & Android Widescreen Cutover (Milestone 6)

**Files:**
- Create: `engine_core/src/core/game_app.hpp`, `game_app.cpp`
- Create: `engine_core/src/ui/native_menus.hpp`, `native_menus.cpp`
- Create: `engine_core/src/ui/hud_bridge.hpp`, `hud_bridge.cpp`
- Modify/Create: `targets/rgds_plus/src/main_rgds.cpp`, `targets/rgds_plus/src/rgds_bottom_deck.hpp/.cpp`
- Modify: `targets/android_phone/app/src/main/cpp/android_engine.hpp/.cpp`, `android_hud.hpp/.cpp`
- Modify: `targets/android_phone/app/src/main/java/com/inotia3/engine/AssetImporter.kt` (no longer requires `libgame.so`; imports only `game_res/` + `res/xml/`)

**Interfaces:**
- Consumes: All `engine_core` modules + `SpritePack` original UI/icon/portrait/worldmap textures.
- Produces: `GameApp` (60 FPS interpolated loop), maximized RG DS Plus dual-screen binary (`targets/rgds_plus/`), native widescreen Android APK (`targets/android_phone/`).

- [ ] **Step 1:** Implement `native_menus.hpp/.cpp` and `hud_bridge.hpp/.cpp` using original `UI3.png`, `worldmap.png`, `worldmap_focus.pngi`, `skillicon.png`, `Item1.png`/`Item2.png`, and character portraits.
- [ ] **Step 2:** Maximize **RG DS Plus 2nd Screen (`targets/rgds_plus/src/rgds_bottom_deck.cpp`)**:
  - Top screen (`1024×768`): 100% pure gameplay rendered at `512×384` integer 2× (plus `480×320` classic option) via ARM64 NEON DRM/KMS.
  - Bottom screen (`1024×768`, touch + stylus): full interactive **Command Deck** (authentic portrait Party Cards, 3×2 Skill/Item slots with real icons, Active Buffs, live Minimap) + full dedicated touch tabs for **Inventory Bag Grid (tap to use/equip)**, **Equipment + Live Stat Comparison**, **Skill Tree (tap to level up & assign directly to Page A/B)**, **Shop & Mixture Crafting**, **Quest Journal**, **Interactive Local & World Map (`worldmap.png`)**, and **Save/Display/Language/Controls**.
- [ ] **Step 3:** Wire `GameApp` into **Android Single-Screen (`targets/android_phone/`)**: full native widescreen GLES 2.0 rendering at 60 FPS, authentic game sprites & icons in Carnia virtual gamepad/HUD, physical controller support, and `AssetImporter.kt` accepting `game_res/` directly without requiring `libgame.so`.
- [ ] **Step 4:** Remove temporary `legacy_hle` files once both native targets pass verification (confirming zero `libgame.so` dependency).
- [ ] **Step 5 (Final Dual-Platform Verification):**
  - RG DS Plus: build & run `inotia3_native_check --all` + cross-compile `targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` in `inotia3-aarch64` Docker.
  - Android: build & test `targets/android_phone/app/build/outputs/apk/debug/app-debug.apk` (`:app:testDebugUnitTest :app:assembleDebug`) in `inotia3-android` Docker.
  - Confirm both boot cleanly with **`libgame.so` removed** and zero copyrighted files inside the repo/APK.
