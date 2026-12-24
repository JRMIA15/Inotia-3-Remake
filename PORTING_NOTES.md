# PORTING_NOTES.md — Inotia 3: Children of Carnia (Cleanroom C++17 Rebuild)

## Phases 1-6 Parity & Fixes Summary (Pre-Compile)

### Phase 1: Stats/HP/MP/EXP (#19), Backpack/Equip (#14), Pause Menu (#4), Out-of-Combat Regen (QoL #1)
- `engine_core/src/shared_assets/game_database.hpp/.cpp`: Added `isItemStackable()`, `isQuestItem()`, `isTwoHandedWeapon()`, `isDualWieldWeapon()`, `maxCharacterLevel()` (`CONSTBASE[0]=110`), `itemComputedStats()`, and sealed/dual-wield checks in `canEquipItem()`.
- `engine_core/src/combat/stats_formula.hpp/.cpp`: Added `effectivePrimary`, `FORMULABASE[0]` curve in `nextExpForLevel()`, `st.itemId == itemId` guards, `STATUSBASE` `r[0] & 0x7Fu` masking, `state 10` speed halve, and `a[15]` magDef folding (`UNVERIFIED`).
- `engine_core/src/rpg/inventory.hpp/.cpp`: Added `kMaxStackSize = 99`, atomic `addItem`/`addItemStack`, summed `itemCount()`, atomic multi-stack `removeItem()`, `removeBagIndex()`, and atomic `equipBagIndex()`.
- `engine_core/src/core/game_app.hpp/.cpp` & `targets/rgds_plus/src/native_hud_adapter.cpp`: Fixed double-stacking/dead-member/immortal bugs, strict consumable dispatch, Lasiel prologue equip save/restore, `grantExpToParty()`, silent out-of-combat HP/MP auto-regen (`>= 10.0s`, `~4.4%/s`), and 6-tab Pause Menu layout/hitboxes/contrast.

### Phase 2: Walk Stutter (#5), 2nd-Screen Delay (#15), L1/L2/R1/R2 (#16), Swap Screen (#17), Display Menu (#22)
- `engine_core/src/world/world_map.hpp/.cpp`: Logical-pixel camera snapping and dynamic `viewHeight_`.
- `targets/rgds_plus/src/rgds_render2d.hpp/.cpp`: Opaque texture scan, fast opaque `memcpy` and scanline-deduped scaled blit.
- `targets/rgds_plus/src/dual_screen.hpp/.cpp`: `ViewportPreset { NativeFull, CloseZoom, Classic32 }`, `ScaleFilter { PixelCrisp, SoftSmooth }`, removed routine `EBUSY -> SETCRTC` stall, safe `setSwapped()` wait on both CRTCs.
- `targets/rgds_plus/src/input_rgds.hpp/.cpp`: Dual evdev touch probing, held-touch tracking, trigger hysteresis, raw-button fallback, and conflict-free L1/L2/R1/R2 mapping.
- `targets/rgds_plus/src/hud_bottom.hpp/.cpp` & `main_rgds.cpp`: High-precision `dt`/FPS, atomic `saves/display.cfg` persistence, `#include <unordered_map>` added, replaced legacy `480x320` presets with `Native 1x` / `Close Zoom` / `Classic 3:2`, `Pixel Crisp` / `Soft Smooth`, `Swap Screens (R2)`, and `FPS HUD` toggle; updated `HelpGuidePanel`.

### Phase 3: Skill VFX (#1), Mob Aggro (#2), Party Auto-Target (#21), Mob HP Bar (#3)
- `engine_core/src/shared_assets/game_database.hpp/.cpp`: Added `MonsterDataInfo::monFlags` (`0x01` passive, `0x02` immobile), separated `actHitSfxId` (`ACTDATABASE[+28..29]`) from visual effect IDs, disabled `UNVERIFIED` `r[25]` (`castEffectId3`), added `faceOffsetForChar()`, and `ambientSfxFilename()`.
- `engine_core/src/assets/sprite_pack.hpp/.cpp`: Implemented `p[2]` opacity (skip 0), `(p[9]&0x1F)*10` scale %, blend modes `0x80` Screen / `0x40` Multiply / `0x20` HardLight, `negateFrameDxOnFlip=true` for effects, and expanded effect canvas to `320x320`.
- `engine_core/src/combat/entity.hpp`: Added `monFlags`, `baseSightHalfTiles`, `returningHome`, `fleeTicks`, `targetLockSec`, `lastSpriteAnchorY`.
- `engine_core/src/core/game_app.cpp`: Fixed `EFFECTINFOBASE` `flags & 0x04` (not additive), removed `castEffectId3` / `sk.effectId` fallback VFX, added `110%` hate switch hysteresis, fixed dead-code leash bug (`returningHome`), enforced passive/immobile flags and Manhattan half-tile sight range, removed raw red overhead HP bars on monsters, and added dynamic Quest `!`/`?` height (hidden in Cutscene).

### Phase 4: Dialog Portrait (#9), Smooth Transition (#10), NPC Move (#11), Quest Icon (#13), Interactables (#20), Audio (#12)
- `engine_core/src/core/platform_ifaces.hpp`: Added default virtual `playAmbient()` / `stopAmbient()` on `IAudioSink`.
- `engine_core/src/shared_assets/game_database.cpp`: Strict `portraitIconForChar()` (returns `-1` on miss for `ctype != 0`, zero wrong-portrait fallback).
- `engine_core/src/story/event_vm.hpp/.cpp`: Default/reset `activePortraitIdx = -1`, removed `getHeroClassId()` fallback for NPC/mob speakers, added `portraitIdx` param on `startCutscene()`, added `waitingForMove` yield on `op 3/27/48` and `resumeAfterMove()`.
- `engine_core/src/world/world_map.cpp`: Calls `stopBgm()` when `bgmId == 255` and triggers `playAmbient()` / `stopAmbient()` from `info.ambientSfxId`.
- `engine_core/src/core/game_app.cpp`: Starts map BGM and ambient in `startNewGame()`.
- `targets/rgds_plus/src/audio_manager.cpp`: Allocated 32 channels, reserved channel 0 for looping ambient, fixed first-play SFX drop on `preloadInFlight_`, added channel-1 steal fallback.

### Phase 5: Class Select (#6), Title Screen (#7), World Map Glare (#8)
- `engine_core/src/shared_assets/game_database.cpp`: Fixed `WORLDMAPBASE` row parse (`r[0]=targetMapId`, `r[1..4]=neighbors`, `u16(r+5)=x`, `u16(r+7)=y`).
- `engine_core/src/world/world_map.cpp`: Fixed weather types 2 & 3 (`i_ui[161]/[162]`) from white additive blobs to `(0,0,0,alpha)` darkening masks with normal alpha blend.
- `engine_core/src/core/game_app.cpp`: Removed overlapping `"START (A)"` text over `UI1[63]` Continue button in Class Select, and replaced yellow glare tint `{255, 240, 190}` on `worldmap_focus.png` with neutral `{255, 255, 255, 175..215}` normal blend.

### Phase 6: Android Single-Screen HUD Overhaul (#18 Critical, `targets/android_phone/` ONLY)
- `NativeEngine.kt`, `GameGLSurfaceView.kt`, `jni_bridge.cpp`: Forwarded display `density`, guarded `0x0` in `updateSafeInsets`, called `nativeOnPause()` synchronously before `super.onPause()`, removed per-move lambda allocations in `onTouchEvent()`.
- `android_hud.hpp/.cpp` & `android_engine.hpp/.cpp`: DPI-aware layout (`>= 48dp` targets), floating Digital Analog Joystick (14% deadzone ramp, lower-left quadrant, zero D-Pad arrows), circular `74dp` ATK button + 2 concentric arcs of `48dp` skill sockets, removed `btnBack_` from Gameplay, auto-hide in non-gameplay modes with only discreet `SYS` (Title) and `SKIP` (skippable Cutscene).

### UNVERIFIED Items
- Exact `a[15]` armor MDEF merge formula into `a[16]` in `libgame.so`.
- `ACTDATABASE[+25]` (`r[25]`) usage in `CHAR_ProcessAction` (disabled for now).
- `MONDATABASE[+27]` bits `0x04..0x40`.
- Remaining special item IDs inside `CHAR_UseItem`.
- Exact `g_nGlobalFrame` tick rate across all scenes.
- Custom mercenary `costumePaletteId` overrides.

---

Single-source-of-truth handoff document for the **100% original parity** cleanroom C++17 rewrite of *Inotia 3: Children of Carnia* against original game assets and `libgame.so` disassembly, targeting **Anbernic RG DS Plus (RK3566 Cortex-A55, Dual 1024×768 DSI, 1 GB RAM, BananaOS 0.8.1)** with a dynamic viewport ready for Android.

> **Archive Note:** The legacy HLE runtime (`re_rgds/`, `apps/android-native/`) has been retired and deleted. `targets/rgds_plus_port_old_libary/` (gitignored) exists locally only as a visual/binary reference for the legacy *Carnia Grimoire* 2nd-screen UI theme (`https://github.com/JRMIA15/Inotia-3-RG-DS-Plus-Port-Master`).

---

## 1. Arsitektur Aktif & File Kunci (Zero `libgame.so` Runtime)

Workspace menggunakan 3 pilar bersih tanpa dependensi runtime ke `libgame.so`:

| Pilar / File | Fungsi Utama |
| :--- | :--- |
| **`engine_core/`** | **Core engine C++17 independen platform (zero SDL/DRM/JNI):** |
| `src/shared_assets/lzma_com2us.*`, `asset_formats.*`, `png_decoder.*`, `bitmap_font_data.*` | Decoder LZMA Com2uS, `m*.dat` (`MAP_LoadBase`/`MAP_LoadLayer`/portal), PNG murni C++ + `zlib`, data glyph 5×8 ASCII |
| `src/shared_assets/game_database.*` | Loader `game.dat` (88 tabel), `memorytext` (EN/FR), `CHARCLASSBASE`, `NPCABILITYBASE`, `PORTRAITBASE`, `MONDATABASE`, `NPCINFOBASE`, `ACTDATABASE`/`ACTUNITBASE`, `BUFFDATABASE`/`BUFFUNITBASE`, `EFFECTINFOBASE`, `QUESTINFOBASE`/`QUESTDROPBASE`/`QUESTLINKBASE`, `FORMULABASE`, `EXPRESSBASE` |
| `src/assets/sprite_pack.*`, `font_loader.*` | Decoder `i_tile`, `i_mapfeature`, `i_character`, `i_npc`, `i_monster0..4`, `i_effect`, `i_ui` (1/2/4/8-BPP MSB-first), `Title.png.jpg`, `MainMenu.png.jpg`, `UI.png.jpg`, `UI1..3.png.jpg`, `UI3.pngi.jpg`, `Quest.png.jpg`, `portrait0..portrait8` |
| `src/world/collision.*`, `world_map.*` | Grid collision `MAP_IsBlockingByPixel` (+ corner-assist), 6-pass map render (baked static ground + shadow + `mapFeatures[0..3]` + `topTiles`), `footY` Y-sorting, `computeWorldView()`, portal guards |
| `src/combat/entity.hpp`, `stats_formula.*` | `Entity`, `CharState`, `ActiveBuff`, `CAL_Calculate` RPN evaluator, `STATUSBASE`/`EXPRESSBASE` stats, damage/crit/evasion |
| `src/rpg/inventory.*`, `native_save.*` | Inventory/equip bonuses (`itemBasePower`), dual save: `I3NS` v2 + encrypted `save%d.dat` (`ENCRYPT_GetKey @0x11fa91`) |
| `src/story/event_vm.*`, `quest_manager.*` | `EVTSYSTEM_Process` VM (~70 opcode) + `EVTCONDBASE` + repeatable/story-blocker flags, `QUESTSYSTEM_*` 4-state & multi-objektif |
| `src/core/game_app.*`, `engine_types.hpp`, `platform_ifaces.hpp` | Main loop 60 FPS, `Title`/`ClassSelect`/`Cutscene`/`Gameplay`/`PauseMenu`, **100% Unified Speech Bubble**, zero-alloc VFX/projectile/float pools, `getTopCursorOverlay()` (Single Source of Truth hover), prolog Lasiel ↔ Lucio |
| `tests/native_check.cpp` | Headless verification tool (`-DBUILD_NATIVE_CHECK=ON`) |
| **`targets/rgds_plus/`** | **Shell Anbernic RG DS Plus (SDL2 + Linux DRM/KMS + software `RgdsRender2D`, zero OpenGL):** |
| `src/main_rgds.cpp` | Entry point, frame pacing, controller/touch routing, `computeBottomHudHash()`, config `display.cfg`/`controls.cfg`, `SdlAudioSink` |
| `src/rgds_render2d.*` | Software framebuffer 2D (`512×384` logical), fast path integer/16.16 fixed-point, additive blending |
| `src/dual_screen.*` | Linux DRM/KMS dual-panel (`DSI-1`/`DSI-2`), ARM64 NEON blit, `setGameResolution()`, cursor overlay clipped ke `GameViewportTransform`, wake/DPMS recovery |
| `src/hud_bottom.*`, `native_hud_adapter.*`, `native_hud_types.hpp` | UI 2nd screen 1024×768 *Carnia Grimoire* (Skill 3×2 kanan, `Quests`/`Save State` kiri, Active Buffs berdurasi saja, Map bersih tanpa tap-to-move, 6-tab Pause sinkron 2 arah, Display pixel-only, Language EN/FR, Help Guide) |
| `src/tile_renderer.*`, `ui_assets.*`, `bitmap_text.*`, `audio_manager.*`, `input_rgds.*` | Cache terrain minimap, aset UI 2nd screen, font bitmap, `SDL2_mixer` (48 kHz + 192-chunk LRU + async pre-warm), joystick + `evdev` touch |
| `portmaster/Inotia3.sh`, `BUILD_BANANAOS.md`, `Dockerfile.aarch64`, `cmake/toolchain-aarch64.cmake` | Launcher PortMaster (Unix LF), panduan deploy, dan cross-build Docker `aarch64` |
| **`targets/android_phone/`** | **Shell Android NDK / Kotlin (`arm64-v8a`, OpenGL ES 2.0):** |
| `app/src/main/cpp/android_engine.*`, `android_render2d.*`, `gpu_2d_renderer.*`, `gpu_ui_assets.*`, `android_hud.*`, `jni_bridge.cpp` | Renderer GLES 2.0 (mendukung `additive` `GL_SRC_ALPHA, GL_ONE`), HUD single-screen widescreen, JNI bridge |
| `Dockerfile.android` | Container build Gradle/NDK Android |

---

## 2. Matriks Paritas 1:1 Terkini (7 Subsistem)

| Subsistem | Referensi `libgame.so` & Aset Asli | Status | Terimplementasi 1:1 | Sisa Gap / `UNVERIFIED` |
| :--- | :--- | :--- | :--- | :--- |
| **World Map & NPC** | `m*.dat`, `MAP_LoadBase`, `MAP_LoadLayer`, `MAP_IsBlockingByPixel`, `GAMEPLAY_CheckMapLinkTile` | **Verified Core** | Parse `u8 layerCount` & 6-way `entryType 0..5`; baked Pass 1–4 + `mapFeatures[0..3]` + `topTiles`; `anchorX`/`anchorY` exact + `SPR_DrawFlip` (`w-1-ax`); `footY` Y-sorting; exact NPC spawn + `persistentNpcs_`; portal story-gate & NPC blocker; viewport dinamis tanpa black bar. | Collision solid prop `MAPFEATUREINFOBASE`; rumus blend RGB565 exact `GRP_MakeFilter` shadow pass. |
| **Character, Sprites & Animation** | `SNAANI_Create`, `SNAFRAME_Create`, `CHAR_CalculateCostumePartsIndex`, `CHAR_FindAnimationDefine`, `CHARACTERCOSTUMEPALETTEBASE` | **Verified Core** | Bitmap 1/2/4/8-BPP MSB-first; `slotPalette` per-slot; `CHAR_CheckCondition`; `UTIL_GetDirectionFrame = [0,1,2,1]`; shadow asli `i_ui[154]`; `CharState` machine; Lasiel ↔ Lucio prologue transition; `moveGraceTimer` anti-flicker; mob humanoid `displayType == 4` & objek `displayType == 0`. | `CHARBOSS_DrawEx` (`displayType == 5`); timing paralel `op 19/20`; divisor tick-rate jalan eksak di `GAME_Process`; kerning `font.fnt`. |
| **Story, Event VM & Dialog** | `EVTSYSTEM_Process @0x87b44`, `EVTSYSTEM_CheckCondition @0x87138`, `EVTSYSTEM_UnloadEvent @0x8743c`, `QUESTSYSTEM_*`, `DrawSpeechBubble @0x0ab69c` | **Verified Core** | 0-based `startCmd`; `EVTCONDBASE` `0..8`; ~58 opcode utama; `activeEventFlags_ & 0x04` (repeatable/story-blocker); `QUESTLINKBASE` & `isQuestReadyToBegin`; **100% Unified Speech Bubble** (`UI1.png` 9-slice + tail + `UI3` mini-portrait); `A` = next (tidak auto-lock `SKIP`), `B` = cancel chat NPC non-story saja (`!isDbEvent()`). | Overhead NPC `!`/`?` badge masih memakai kotak primitif (belum sprite asli `i_ui`/`UI1`). |
| **Combat, Skill, Buff & AI** | `CAL_Calculate @0x73db0`, `STATUSBASE`, `EXPRESSBASE`, `ACTDATABASE`, `ACTUNITBASE`, `EFFECTINFOBASE`, `CHAR_UpdateAttrFromMonster` | **Verified Core** | Formula RPN exact (EXP, HP/MP, mitigasi, `CHAR_SuccessOnDefense`, crit `1.5x`); `evalActManaCost` (mendukung 0-MP); `weaponAttackDelay`; `monsterStats` offset terverifikasi; `EFFECTINFOBASE` + additive blend; zero-alloc `effectPool_`/`projectilePool_`/`floatPool_`; untargeted forward projectiles; auto-battle & ally AI. | Script AI fase spesifik boss (`CHARBOSS_ProcessAI*`); trajektori khusus (`MultiShot`, `ArrowRain`, `CrazyRush`); fallback `castEffectId3` (`40`/`47`); target ring primitif & rect proyektil `6×4`; party `0 HP` auto-revive `maxHp/2`; `CHAR_GetAttr(0x25)` walk speed buff. |
| **Native 1st-Screen UI** | `MainMenu.png`, `Title.png`, `UI1/2/3.png`, `Quest.png`, `IMGSYS_GetLoc` | **Verified Core** | Title Screen cover-crop + glow `additive` + logo 1:1 + save picker; Role Select Map 134 6 kelas + `NPCABILITYBASE[390..395]`; 6-Tab Pause Menu ter-scroll (bag >12, quest >6) + tinta `kInkDark`/`kInkCrimson`; Single Source of Truth `getTopCursorOverlay()`. | — |
| **Save System** | `ENCRYPT_Process2 @0x069e10`, `ENCRYPT_GetKey @0x11fa91` | **Partial-Verified** | `I3NS` v2 (lossless + tail block `statPoints`/`skillPoints`/`skillLevels`/`objProgress[4]`) + ekspor/impor `save%d.dat` terenkripsi 7-block directory & 3-byte checksum trailer. | Sub-field enchant/gem acak `SAVE_SaveItem` legacy; slot mercenary cadangan di luar 3 slot party aktif. |
| **RG DS+ Hardware, 2nd Screen & Android** | BananaOS 0.8.1 (DRM/KMS + `banana_eq` 48 kHz), *Carnia Grimoire* 2nd-screen UI, Android GLES 2.0 | **Verified Core** | Dual 1024×768 DRM/KMS + ARM64 NEON blit (`512×384` exact 2×); audio 48 kHz (`repeat=0` SFX, 192-chunk LRU + async pre-warm); `computeBottomHudHash()` event-driven; Active Buffs saja; Map bersih tanpa tap-to-move; Display pixel-only; Language EN/FR; `HelpGuidePanel`; Android `GL_ONE` additive. | `evdev` multi-touch jari ke-2 (`ABS_MT_SLOT != 0`) saat `screensSwapped == true`. |

---

## 3. Daftar Tunggal Item `UNVERIFIED` & Open Parity Gaps

1. **1st-Screen Original Sprites:**
   - Target ring (`drawBorder` di `game_app.cpp`), overhead NPC `!`/`?` badge boxes, dan fallback `6×4` projectile rect — belum diganti sprite asli `i_ui`/`UI1`.
2. **Combat, Skills & Boss AI:**
   - `CHARBOSS_DrawEx` (`displayType == 5` multi-part boss rendering).
   - Script AI fase spesifik boss (`CHARBOSS_ProcessAIOnCombat` / `CHARBOSS_ProcessAIFor*`).
   - Trajektori proyektil khusus (`CHAR_ProcessMultiShot`, `ArrowRain`, `CrazyRush`).
   - Fallback projectile effect IDs (`40` magic / `47` physical) saat `castEffectId3 < 0`.
   - Placeholder auto-revive party `0 HP` ke `maxHp / 2` di `game_app.cpp` (belum memakai alur asli `CharState::Dead` / game-over).
   - Modifikasi kecepatan jalan oleh buff/debuff (`CHAR_GetAttr(0x25)`).
3. **World, Rendering & Animation:**
   - Bounding box collision solid-prop `MAPFEATUREINFOBASE` di luar tile `attrGrid` (`CHAR_IsBlockedFromMapFeature`).
   - Rumus blend RGB565 exact `GRP_MakeFilter` untuk shadow pass (saat ini silhouette gelap semi-transparan).
   - Timing animasi jalan paralel `op 19/20` (saat ini dieksekusi berurutan).
   - Divisor tick-rate animasi jalan eksak di `GAME_Process` (saat ini `8.0f` FPS).
   - Kerning font bitmap vs `font.fnt` asli.
4. **RPG & Legacy Save:**
   - Roll opsi enchant/gem acak pada `ITEMWEAPONBASE` / `ITEMDEFENSEBASE`.
   - Sub-field opsi enchant/gem acak di dalam `SAVE_SaveItem` legacy `save%d.dat`.
   - Slot mercenary cadangan di luar 3 slot party aktif.
5. **Hardware Edge-Case:**
   - `evdev` multi-touch jari ke-2 (`ABS_MT_SLOT != 0`) saat `screensSwapped == true` di mode DRM dual-panel.

---

## 4. Referensi Reverse Engineering Terverifikasi (`libgame.so` & `game.dat.jpg`)

### A. World Map, Collision & Portal
- `MAP_LoadBase @0x9182c`: `tileId12 = ((hi & 0x0F) << 8) | lo` (clamp `> 0x05B2` ke 0), `attr4 = hi >> 4`, stride `0x48` (72 kolom), flag `0x40` untuk tile khusus (`<=0x0e`, `0x10..0x1b`, `0x9c..0x9d`, `0xad..0xb4`).
- `MAP_LoadLayer @0x91574`: `u16 totalFeatures`, `4×u16` layer counts, lalu **`u8 layerCount`** (bukan `u16`), sparse layer `u8 tag` (`layerIdx = tag & 0x0F`, `subMode = tag >> 4`), `u16 count`, `count × (x, y, attr, lo)`, `entryType = attr >> 4` (`0`=tile, `1`=NPC/box `0xA0`/well `0x4A`/`0x74` skip, `2`=monster spawner, `3`=skip, `4`=`i_mapfeature` + `flipH=(val12>>11)&1`, `5`=weather).
- `Portal @0x929a0`: `u8 count` (`<= 32`) × 6 B (`b2/b3 = destX/destY`, `destMapId = ((b4 << 8) | b5) & 0x03FF`, `entryDir = (flagsOrDir >> 3) & 7`, `destFacing = flagsOrDir & 3`), bit `0x80` di `attrGrid`.
- `GAMEPLAY_CheckMapLink @0x63488` / `CheckMapLinkTile @0x6358c`: blokir warp bila ada NPC di `(portal.srcX, portal.srcY)`, cek story-blocker di `(heroTx, heroTy)` & `(portal.srcX, portal.srcY)` sebelum `loadMap()`.
- `MAP_IsBlockingByPixel @0x92528`: footbox `±6 px` (4 sudut), clamp `[8, map-8]`, corner-assist nudging.
- `i_tile.dat.jpg`: 358/1459 tile memiliki `anchorX`/`anchorY` negatif (`[-15..0]`), 575/1459 trimmed `< 16×16`; `SPR_Draw @0x0a06c0` memakai `dstX = tileX * 16 - anchorX`, `dstY = tileY * 16 - anchorY`.
- `MAPFEATURESYSTEM_Add @0x0930fa` & `MAP_DrawLayer @0x0908b0`: `sortKey = (footY << 8) | 1` (`MapFeature L0`) dan `(lround(pos.y) << 8) | 2` (entitas).

### B. Sprite, Palette, Costume & Animation
- Bitmap `0x01/0x81/0x03/0x83`: 1/2/4/8-BPP MSB-first (`numColors = chunk[7] + 1`), color-key `0x2484` iff `fmt & 0x80`.
- `SNAANI_Create @0x9fd26`, `SNAFRAME_Create @0x9ffe2`, `FRAMELAYER_DrawEx @0x9ff04`: `compChunkIdx` di `entry + 1`, rotasi `p[1]*10` deg, `alphaPct = (p[9]&0x1F)*10`, additive `p[9] & 0x80` (skip `(0,0,0)` halo).
- `SPR_DrawFlip @0x0a0b76`: flipH/flipV offset `part.width - 1 - part.anchorX` / `part.height - 1 - part.anchorY` (tanpa negasi `frameDx` sesuai `CHAR_DrawEx @0x077d20`).
- `CHAR_CalculateCostumePartsIndex @0x076591`, `CHAR_GetCostumePaletteID @0x74794` (T33 `CHARACTERCOSTUMEGROUPBASE` + T35 `CHARACTERCOSTUMEPALETTEBASE`), `CHAR_FindAnimationDefine @0x077234` (T39 `ANIMATIONTYPEBASE` + T40 `ANIMATIONDEFINEBASE`), `CHAR_CheckCondition @0x076904` (T8 `CONDITIONBASE`).
- `UTIL_GetDirectionFrame @0x11FF1B`: `[0, 1, 2, 1]`, `facing`: `0=DOWN, 1=LEFT, 2=UP, 3=RIGHT`, `flipH = (facing == 1)`.
- Shadow asli: `i_ui.dat.jpg` chunk `154` (`16×12`, `ax=7, ay=6`, alpha 50%, `MAP_DrawLayer @0x09090a`).
- `MONSTERCOSTUMEBASE @0x0765d2..0x076614`: `displayType == 0` -> `i_npc.dat` (`packIdx = 7`), `displayType == 4` humanoid `slotPalette`. `monsterStats()` offset: `attackDelay = r[5]`, `moveSpeed = r[6]`, `rawHp = u32(r+7)`, `physDmg = u16(r+11)`, `physDef = u16(r+17)`, `sightTiles = r[22]`, `exp` via `EXPRESSBASE[22]`.
- `PORTRAITBASE` (T5, `53×11B`), `CHARSYSTEM_FindPortrait @0x0844a4`, `Portrait_Draw @0x0c6060`; urutan kelas: `0=Barbarian, 1=Templar, 2=Rogue(17), 3=Shadow Hunter(16), 4=Priest(18), 5=Arch Mage(19)`.

### C. Story, Event VM & Quest
- `EVTSYSTEM_LoadEvent @0x86b04`: 0-based `startCmd = cmdCur_`; `evFlags = er[7]` (bit `0` unskippable, bit `2` / `0x04` repeatable/story-blocker).
- `EVTSYSTEM_CheckCondition @0x87138`: `type 0..8`, `param32 = u32(cr + 2)`.
- `EVTSYSTEM_Process @0x87b44`: ~58 opcode utama terimplementasi (`0..18, 21, 23..28, 30..38, 40..46, 48..52, 54..58, 61, 62, 65..69, 72, 73, 76, 77`).
- `EVTSYSTEM_UnloadEvent @0x8743c`: `markActiveEventCompleteIfOnce()` + `lastRepeatableEvId_` per-tile suppression.
- `QUESTINFOBASE`: `+4 beginNpcId`, `+6 endNpcId`, `+8 targetMapId`, `+12 completeType` (`0=Talk, 1=Collect, 2=Deliver/Use, 3=Interact, 4=Hunt, 6=Story/Travel, 7=Special`), `+18 completeTextId`, `(flags & 0x01)` repeatable. `QUESTSYSTEM_IsReadyToBegin @0x9a7c8` + `T63 QUESTLINKBASE`.

### D. Combat, Formulas & Skills
- `CAL_Calculate @0x73db0` & `CAL_GetType @0x73d54`: `FORMULABASE[0]` EXP, `FORMULABASE[17]` HP, `FORMULABASE[22]` MP, `STATATTRBASE[1]` mitigasi (`cap 750`).
- `STATUSBASE` (T11): `rawAtk = str/2 + gearDmg`, `rawMatk = int/2 + gearDmg`, `rawDef = gearDef`, `rawMdef = int/2 + men/2 + gearMagDef`.
- `CHAR_SuccessOnDefense @0x0784b4` (`EXPRESSBASE[1]`), `CHAR_GetCriticalDamage @0x0785d0` (`1.5x`), `CHAR_GetActDistance @0x78394` (`dist * 16.0f`), `CHAR_CanEquipItem @0x07b684`.
- `ACTDATABASE` (T25) + `ACTUNITBASE` (T26) + `SKILLTRAINBASE` (T32) + `EFFECTINFOBASE` (T59): `isProjectile = (r[7] == 2)`, `r[10] & 8` shake, `r[22]` `trainId`, `r[23..25]` caster VFX, `r[26..27]` SFX, `ur[9]` hit VFX, `utype 2/3/5` (buff/stun/heal); `ACTDATA_GetMana @0x071840` (mendukung `0 MP`).
- `ITEMWEAPONBASE` (T14): `weaponAttackDelay()` dari `r[2]`. `ITEMRECOVERBASE` (T18). `NPCABILITYBASE` (T50): gear showcase `390..395`, Lasiel `283`.
- Prolog Lasiel (`enterLasielPrologue` / `exitLasielPrologue`): gear `{0:515, 1:517, 4:516, 5:518, 6:514}`, skill `{14:13, 16:10, 20:2, 23:13, 25:2}`.

### E. UI, Save & Mode C Audit Fixes (Terkini di Working Tree)
- **Unified Bubble:** `DrawSpeechBubble @0x0ab69c` (`UI1.png` `IMGSYS[2][55..60]` + `UI3` mini-portrait); dialog kotak bawah `UI3[22]`/`Quest.png[6][64]` sudah dihapus.
- **Title & Role Select:** `TITLE_Draw @0xbb154` / `DrawTitleEffectLighten @0xbb0f4` (`MainMenu[0]`, `Title[0]` 1:1, `Title[1]` additive); `STATEMAINMENU_ProcessSelectClass @0xbca7c` (`m134.dat`, `UI1[11]` additive, `MainMenu[16]` lower frame).
- **Pause Menu:** `TouchUIView_DrawStatus @0xc7d18` / `DrawEquip @0xc8f64`, tinta `kInkDark (75,57,45)` / `kInkCrimson (140,28,28)`, scroll window bag (>12) & quest (>6) sinkron dengan `getTopCursorOverlay()`.
- **Save:** `ENCRYPT_GetKey @0x11fa91` (256-byte table) + 3-byte trailer `[encSum, seed, plainSum]`.
- **Mode C Audit Fixes:** `AndroidRender2D::drawTexture(..., additive)` (`GL_ONE`), `EventVm::isDbEvent()` guard untuk tombol `B`, `fallbackDir` pada `spawnProjectile()`, `evalActManaCost` `0 MP`, reset cursor di `setPauseTab()`, bounds-check `Tab 3`, `events_.reset()` di `loadSlot()`, reload `m10` di `startNewGame()`, `audioMuted_` guard, `SdlAudioSink::playBgm(..., false)` (`repeat=0`), cache `monsterInfoCache_` / `cachedNpcQuestBadge_` / `completedQuestScratch_`, eliminasi unconditional `buildNativeHudState()`, dan fast-path `uint32_t` blit di `RgdsRender2D`.

---

## 5. Hardware RG DS Plus (BananaOS 0.8.1), Perintah Build & Status Workspace

### Hardware & Runtime Notes
- **Display:** Dual 1024×768 DSI DRM/KMS (`DSI-1` bawah, `DSI-2` atas; override `BANANA_TOP`). `SDL_VIDEODRIVER=dummy` mencegah rebutan DRM master. Logical top viewport `512×384` (exact 2× fullscreen `1024×768`), ARM64 NEON blit.
- **Audio:** `AudioManager` memprioritaskan `48000` Hz (native `banana_eq` BananaOS 0.8.1) lalu fallback `44100` Hz; `SdlAudioSink::playSfx()` memakai `repeat = 0` (no infinite loop); `kMaxCachedChunks = 192` + worker thread async pre-warm.
- **2nd Screen:** Event-driven `computeBottomHudHash()`, Active Buffs berdurasi saja (tanpa skill pasif), Map bersih tanpa kode `3E/1Q/?` & tanpa tap-to-move, teks terkunci `1.0x` pixel-snapped, Display menu = pixel scaling saja, tanpa EXP bar di layar atas.
- **Launcher:** `targets/rgds_plus/portmaster/Inotia3.sh` wajib **Unix LF (`\n`)**.

### Perintah Build (Jalankan Hanya Setelah Persetujuan User)
- **Host Native Check (`engine_core`):**
  ```powershell
  cmake -S engine_core -B build_host -DBUILD_NATIVE_CHECK=ON
  cmake --build build_host --target inotia3_native_check
  ```
- **RG DS Plus (`aarch64` via Docker):**
  ```powershell
  docker build -f "d:\Inotia 3\targets\rgds_plus\Dockerfile.aarch64" -t inotia3-aarch64 "d:\Inotia 3\targets\rgds_plus"
  docker run --rm -v "d:/Inotia 3:/work" inotia3-aarch64 bash -c "cmake -S /work/engine_core -B /work/targets/rgds_plus/build_x86 -DCMAKE_BUILD_TYPE=Release -DBUILD_NATIVE_CHECK=ON && cmake --build /work/targets/rgds_plus/build_x86 -j4 --target inotia3_native_check && /work/targets/rgds_plus/build_x86/inotia3_native_check /work/targets/rgds_plus/dist_bananaos/ports/inotia3/game_res && cmake -S /work/targets/rgds_plus -B /work/targets/rgds_plus/build_aarch64 -DCMAKE_TOOLCHAIN_FILE=/work/targets/rgds_plus/cmake/toolchain-aarch64.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build /work/targets/rgds_plus/build_aarch64 -j4 --target inotia3_rgds && cp -f /work/targets/rgds_plus/build_aarch64/inotia3_rgds /work/targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64"
  ```
- **Android (`arm64-v8a` via Docker):**
  ```powershell
  docker build -f "d:\Inotia 3\targets\android_phone\Dockerfile.android" -t inotia3-android "d:\Inotia 3\targets\android_phone"
  docker run --rm -v "d:/Inotia 3:/work" -v inotia3-gradle-cache:/root/.gradle -w /work/targets/android_phone inotia3-android gradle :app:testDebugUnitTest :app:assembleDebug --no-daemon --max-workers=2
  ```

### Status Workspace Saat Ini
- **Commit baseline:** `29e94b8` (`feat: initial cleanroom C++17 Inotia 3 rewrite (Phase 1-4)`) — lulus `inotia3_native_check` (5/5).
- **Working tree:** Terdapat modifikasi uncommitted dari batch paritas terbaru (Title/Role/Map/VFX/Battle/Mob 1–4 BPP/Audio/Android/RK3566/Mode C audit).
- **Binary lokal:** `targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` (`2,715,576 B`, gitignored). Sesuai aturan proyek, **jangan auto-compile** tanpa persetujuan eksplisit user.

---

## 19. Sprint 1 — Phase RE-1 (Tasks 1–4, Branch `feat/libgame-100-cpp-rewrite`, Pre-Compile)

1. **Task 1 — Layer-0 `MapFeature` Solid Collision (`collision.hpp/.cpp`, `native_check.cpp`):**
   - Implemented `CollisionGrid::isBlockedByMapFeature()` matching `CHAR_IsBlockedFromMapFeature @ 0x075118` + `UTIL_IsBlockedAsBlock @ 0x0b1efa` (Layer 0 only, radius `16px`, blocks only when moving closer to prop center to prevent entrapment).
   - Added anti-entrapment assertion in `native_check.cpp`.
2. **Task 2 — Original Quest Icons & Target Ring (`sprite_pack.hpp/.cpp`, `game_app.cpp`):**
   - Added `SpritePack::infoStateSpriteId()` (`UI_GetInfoStateSpriteID @ 0x0a76c8`, table `@ 0x11fd20`: `[72, 70, 73, 71]`) and `SpritePack::decodeUiSprite()`.
   - Replaced primitive target ring (`GAMEPLAY_DrawFocus @ 0x063964`: `i_ui` chunk `69`) and overhead `!`/`?` badges (`CHARSYSTEM_GetInfoStateFromQuest @ 0x0849cc` + `UI_GetInfoStateSpriteID`) with original cached `i_ui` sprites (`packKind = 19`).
3. **Task 3 — Exact `GRP_FilterAlpha25/50` Shadow Blending (`sprite_pack.hpp`, `world_map.cpp`):**
   - Added inline `grpFilterAlpha25()` (`@ 0x06bce2`) and `grpFilterAlpha50()` (`@ 0x06bcf0`) and updated `WorldMap::bakeStaticGround()` shadow pass to exact `grpFilterAlpha50`.
4. **Task 4 — Real `CharState::Dead` & Party Wipe Popup (`game_app.hpp/.cpp`, `native_check.cpp`):**
   - Removed the `target->hp = maxHp / 2` auto-revive placeholder; dead heroes enter `CharState::Dead`, switch active leader if another ally lives, and enter `AppMode::GameOver` on party wipe (`WIPEOUT_GoToTheWipeOut @ 0x066ac8`).
   - Added `isPartyWiped()`, `handleWipeOutAction()` (`kResurrectionScrollItemId = 880u` from `DrawWipeOutPopupResurrection @ 0x066480`), `UI1[1]` parchment popup render, and `getTopCursorOverlay()` sync.
   - Added WipeOut anti-softlock assertion in `native_check.cpp`.

#### Remaining `UNVERIFIED` Items
- Fallback projectile effect IDs (`40` magic / `47` physical) when `castEffectId3 < 0`.
- Phases RE-2..RE-4 (`MAPITEMSYSTEM_*`, `WEATHERSYSTEM_*`, `GAMESTATE_*Store`, `MIXSYSTEM_*`, `MERCENARYSYSTEM_*`, `ITEMSYSTEM_*`/`SAVE_SaveItem`, `CHARBOSS_*`, `MultiShot`/`ArrowRain`/`CrazyRush`, `CHAR_GetAttr(0x25)`).

---

## 20. Sprint 2 — Phase RE-2 (Tasks 5–6, Branch `feat/libgame-100-cpp-rewrite`, Pre-Compile)

1. **Task 5 — Ground Loot Drops, Pickup Messages & Dead Mercenary Tombstones (`ground_loot.hpp/.cpp`, `CMakeLists.txt`, `game_app.hpp/.cpp`, `native_check.cpp`):**
   - Cleanroom fixed-size port of `MAPITEMSYSTEM_*`: `kMaxMapDrops = 16` (`MAPITEMSYSTEM_Create @ 0x093fa4`, oldest-slot eviction matching `GetOldestSlot @ 0x093a38`), `kDeadMercenaryItemId = 0x022Fu` (`AddDeadMercenary @ 0x093e88`), `kMaxTombstones = 8`, `kMaxLootMsgs = 6`.
   - `clearMapDrops()` (`MAPITEMSYSTEM_Unload @ 0x093ec8`) clears transient map drops on warp while preserving dead mercenary tombstones per `mapId`.
   - Monster drops spawn visibly on the ground using original `Item1.png` / `Item2.png` icons (`MAPITEMSYSTEM_Draw @ 0x093c40`), auto-pickup within `18px` (returning item to ground if bag is full), and display timed pickup messages.
   - Added focused pool cap (16) and tombstone persistence assertions in `native_check.cpp`.
2. **Task 6 — Weather Particle Renderer (`world_map.hpp/.cpp`, `game_app.cpp`):**
   - Cleanroom fixed-size port of `WEATHERSYSTEM_*` (`kMaxWeatherParticles = 32`, `WEATHERSYSTEM_Create @ 0x093808`, `Add @ 0x0938a8`, `Process @ 0x093978`, `Draw @ 0x0938d8`, `WEATHER_Draw @ 0x09376c`).
   - Uses original `i_ui.dat` chunks `159..162` (`0x9f..0xa2`) lazy-decoded once per weather type with zero per-frame allocations.

#### Remaining `UNVERIFIED` Items
- Primitive tombstone marker rect (`12×12`) until original fallen mercenary sprite `CHAR_DrawEx(..., 0x75)` is wired in Phase RE-3 (`MERCENARYSYSTEM`).
- Phases RE-3..RE-4 (`GAMESTATE_*Store`, `MIXSYSTEM_*`, `MERCENARYSYSTEM_*`, `ITEMSYSTEM_*`/`SAVE_SaveItem`, `CHARBOSS_*`, `MultiShot`/`ArrowRain`/`CrazyRush`, `CHAR_GetAttr(0x25)`).


## 21. Sprint 3 / Phase RE-3 Pre-Compile (Tasks 7–10)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Task 7 (`ShopSession` & Pricing):**
  - New: `engine_core/src/rpg/shop_mixture.hpp/.cpp`
  - Verified static disassembly from `libgame.so` (NDK 26 `llvm-objdump`):
    - `DEALSYSTEM_MakeSaleList @ 0x085d60` (up to `50` / `0x32` sale slots)
    - `DEALSYSTEM_MakeSale @ 0x085a08` (`DEALINFOBASE` Table 23: `u16[+0]` npcId, `u8[+3]` mode `0/1/2`, `u16[+4]/u16[+6]`, skip `ITEMDATABASE[+6] & 0x40`)
    - `ITEM_GetPrice @ 0x08e258`, `ITEM_GetBuyPrice @ 0x08e398` (stall `2.5x`), `ITEM_GetSellPrice @ 0x08e388` (`(base * 4) / 17`)
  - Wired into `GameApp::openShop()`, `tick()`, `render()`, `getTopCursorOverlay()`, and `targets/rgds_plus/src/native_hud_adapter.cpp` (`gameState = 4`) for `computeBottomHudHash()` sync.
- **Task 8 (`MixtureSession`):**
  - Uses `MIXTUREBASE` Table 24 (51 × 29 B) verified offsets: `+0x04` resultItemId, 5 ingredient slots `{0x0a,0x0c}`, `{0x0d,0x0f}`, `{0x10,0x12}`, `{0x13,0x15}`, `{0x16,0x18}` (`i16[+0x16] >= 0` = special recipe).
  - Atomic `canCraft()` check before consuming ingredients or granting result.
  - Wired into `GameApp::openMixture()`, `tick()`, `render()`, `getTopCursorOverlay()`, and `native_hud_adapter.cpp` (`gameState = 5`).
- **Task 9 (`MercenaryManager`):**
  - New: `engine_core/src/rpg/mercenary_manager.hpp/.cpp`
  - Fixed-size 15-slot reserve wait room (`MERCENARYSYSTEM_Create @ 0x09461c`: `0xc0` bytes = 16 × 12 B total = 1 hero + 15 reserve).
  - `recruitFromSoul()`, `swapWithParty()`, `dismiss()`, plus `reviveNearestTombstone()` in `GameApp::interactNearestNpc()` consuming `kResurrectionScrollItemId` (`880u`).
  - Pause Tab 3 renders `Wait Room: X/15`.
- **Task 10 (Item Grade/Options/Enchant & Legacy `SAVE_SaveItem`/`SAVE_LoadItem`):**
  - Extended `ItemStack` in `inventory.hpp/.cpp` with `uid`, `grade`, `enchantLevel`, `optionCount`, `options[4]`, `metaBits`, `packLegacyFlags()`/`unpackLegacyFlags()`, `equippedItems`, `addItemStack()`, `rollItemGrade()`, `rollItemOptions()`, `enchantItem()`.
  - Added `NativeSave::serializeLegacyItem()` & `deserializeLegacyItem()` (`1 + 14 + 3 * optCount` bytes, `0x00` for empty) and wired into `saveOriginalSaveDat`/`loadOriginalSaveDat` Block 3.
- **Tests:** Added Phase RE-3 assertions to `engine_core/tests/native_check.cpp`.

### Unverified / Remaining Items
- `GameDatabase::isMixtureNpc()`: exact `NPCFUNCBASE` enum ID for Fusion Machine is `UNVERIFIED` (uses name heuristic).
- `GameDatabase::isMercenarySoulItem()`: exact `ITEMCLASSBASE` ID for mercenary soul/seal items is `UNVERIFIED` (uses name heuristic).
- `MercenaryManager` reserve slots are cleared on `startNewGame()`/`loadSlot()` and not yet persisted in the `I3NS` v2 tail.


## 22. Sprint 4 / Phase RE-4 Pre-Compile (Tasks 11–13)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Tasks 11 & 12 (`BossAi` & Multi-Part Boss Draw):**
  - New: `engine_core/src/combat/boss_ai.hpp/.cpp`
  - Added `GameDatabase::monsterSkillsFor()` (`MONDATABASE[+0x1c]` -> `MONSKILLTYPEBASE[+0/+2]` -> `MONSKILLBASE[+0]`).
  - Added fixed-size boss runtime state to `Entity` (`bossState`, `bossAiCooldown`, `bossSkillCooldowns[4]`, `bossTetherTargetId`, `isBoss`).
  - `BossAi::classify()` maps all 49 verified monster IDs from `CHARBOSS_ProcessAIOnCombat @ 0x08116c` to 23 dedicated named handlers + `DarkAddPart` (`314`/`317` casting `actId = 0x85`).
  - `GameApp::executeBossSkill()` handles single/AoE boss attacks, stuns, `CharState::Dead` + tombstone + `AppMode::GameOver` cleanly.
  - `GameApp::drawBossInternalDarkness()` implements 1:1 `CHARBOSS_DrawInternalDarkness @ 0x08007c` (3 jittered `RGB(64,64,64)` tether lines) using `IRender2D::drawRect()` segments (zero `IRender2D` signature change).
  - Multi-part `displayType == 5` bosses fall back cleanly to `getEntitySprite(ms.packIdx, ms.animIdx, ...)` instead of red placeholders.
- **Task 13 (Special Skill Trajectories & `CHAR_GetAttr(0x25)` Speed Modifiers):**
  - Added `computeMoveSpeedPct(const Entity&, const GameDatabase&)` in `stats_formula.hpp/.cpp` (`0.5x` on Slow/Freeze debuff per `CHAR_GetAttr(0x25) @ 0x07807c`, `+0.25x` on Haste/Speed buffs).
  - Wired into hero and monster movement in `GameApp::tick()`.
  - Added `MultiShot` (`CHAR_ProcessMultiShot @ 0x07a758`, up to 8 targets cycling volley), `ArrowRain` (`CHAR_ProcessArrowRain @ 0x07ec1c`, 3×3 grid `42 px` spacing + AoE), and `CrazyRush` (`CHAR_ProcessCrazyRush @ 0x07edac`, 48 px / 3-tile collision-safe dash + strike) inside `GameApp::castShortcutSlot()`.
- **Tests:** Added Phase RE-4 assertions to `engine_core/tests/native_check.cpp`.

### Unverified / Remaining Items
- `MONSKILLBASE[+1..+8]` cooldown/chance sub-columns are `UNVERIFIED` (safe defaults `cooldownSec = 4`, `chancePct = 50`).
- Exact `actId` constants for `ArrowRain` / `CrazyRush` are matched by name heuristic (`UNVERIFIED`); `MultiShot` uses verified `actId = 62` (`0x3e`).


## 23. Sprint 5 / Phase RE-5A, RE-5B & RE-5C Pre-Compile
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **RE-5A (Verified Tables & Persistence Prep):**
  - Replaced `isMercenarySoulItem()` heuristic with exact `ITEMSYSTEM_IsMercenarySeal @ 0x08ed10` (`30, 31, 857, 980..985`).
  - Added `isBlessedMercenarySeal @ 0x08fbc4` (`857, 980..985`), `isRecipeBookItem @ 0x08ed38` (`32`), `isSkillBookItem @ 0x08ed70` (`366`).
  - Added `npcFuncIds()` / `npcFuncType()` / `npcFuncLabel()` using `NPCFUNCLINKBASE` (Table 48) + `NPCFUNCBASE` (Table 46) per `NPCSYSTEM_MakeFunctionList @ 0x098ac2`, and wired `isMixtureNpc()`, `isInnNpc()`, `isStorageNpc()`.
  - Updated `MonsterSkillEntry` / `monsterSkillsFor()` to verified `MONSKILLBASE` offsets (`+0` actId, `+2` delayTicks, `+6` shoutTextId, `+8` shoutFlag).
  - Added `Inventory::storage` (`kMaxStorageSlots = 40`), `depositToStorage()`, `withdrawFromStorage()`.
- **RE-5B (Repair, Enchant, Storage, Inn, WorldMap & Remaining `EventVm` Opcodes):**
  - Extended `ShopSession` with 3 tabs (`Buy`, `Sell`, `Repair/Enchant`) and `openStorage()` (`Deposit`/`Withdraw`): `ITEM_GetRepairPrice @ 0x08d342` (`50G` flat), `ITEMSYSTEM_Repair @ 0x08da04` (`34 -> 35`).
  - Added `AppMode::WorldMap` backed by `WORLDMAPBASE` (Table 54, `WORLDMAP_GetNextFocusID @ 0x066b34`) and original `sprites_.worldMap()`.
  - Added `EventVm` handlers for opcodes `19, 22, 47, 53, 63, 64, 70, 71` plus explicit safe handlers for `20, 29, 39, 59, 60, 74, 75`.
  - Updated `targets/rgds_plus/src/native_hud_adapter.cpp` (`gameState = 6` for `WorldMap`, `uiViewState = shop().tabMode() + 1`).
- **RE-5C (Full Save Persistence):**
  - Added backward-compatible `IRE5` (`0x35455249u`) tail to `I3NS` v2 saving extended `ItemStack` options/enchant/grade, `storage`, all 15 `reserveMercenaries`, `recipeBookBits[7]`, and `worldMapVisited[256]`.
  - Implemented Block 6 (`ETC`) 1:1 with `SAVE_SaveETC @ 0x09da10` / `SAVE_LoadETC @ 0x09da88`.
- **Tests:** Added RE-5A/B/C assertions to `engine_core/tests/native_check.cpp`.

### Unverified / Remaining Items
- `WORLDMAPBASE[+5..+8]` exact pixel coordinate scaling is `UNVERIFIED` (clamped to `worldMap()` image bounds on render).

## 24. Live Hardware Bugfix Pass (Bugs 1–8) Pre-Compile
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Bug 1 (Story locking & quest gating):**
  - Removed backwards `QUESTLINKBASE[+2]` `nextQuestId` auto-accept in `GameDatabase::questRewards()` (1:1 `QUESTSYSTEM_IsReadyToBegin @ 0x09a7c8`).
  - Restricted quest turn-in in `GameApp::interactNearestNpc()` to strict `meta.endNpcId == n.refId` (removed `endNpcId < 0` wildcard).
  - Blocked `openWorldMap()` and World Map warps during `prologueBlockActive_` / `eventCombatActive_`, and tracked `worldMapVisited_` on legitimate map loads.
  - Added hero pushback (`hero.pos = hero.prevPos`) when story-gate events trigger at portals, plus `displayType == 0` barrier proximity check (`<= 16 px`).
- **Bug 2 (Light-blue rectangles & World Map UI):**
  - Removed the `{90, 175, 230, 255}` debug rectangle fallback in `GameApp::render()` NPC loop.
  - Matched `CHAR_DrawEx @ 0x077be0`: `displayType < 0` draws nothing (invisible trigger/blocker), `displayType == 0` uses `i_npc.dat` (pack `7`, `isGlobalChunkIdx = true`), and `displayType == 1..4` uses `NpcAbilityData` class/weapon/offhand.
  - Polished `AppMode::WorldMap` with framed header/footer bars, pulsing selection ring, current-map indicator, and clear visited/locked markers.
- **Bug 3 (Monsters in wrong places):**
  - Deleted the synthetic 4-monster fallback loop in `GameApp::populateMapEntities()` so maps without `m*.dat` monster spawners stay empty.
  - Kept exact `m*.dat` spawn tile coordinates when walkable (falling back to `findNearestWalkable` only if blocked).
- **Bug 4 & Bug 5 (Pause Menu, Class Select, & Passive Skills):**
  - Loaded BOTH Active and Passive skills per class in `GameDatabase::rebuildTextCaches()` (1:1 `SKILLUI_MakeInfoEx @ 0x0b0540`, `tr[2]`: `0=active, 1=passive`), added `passiveSkillsForClass()`, `allSkillsForClass()`, and `evalPassiveSkillBonus()`.
  - Wired passive skill bonuses into `GameApp::recomputePartyStats()` and refreshed stats immediately inside `learnOrUpgradeSkill()`.
  - Redesigned Pause Tab 2 (`Skill`) into side-by-side `ACTIVE` and `PASSIVE` 2×4 panes (1:1 `SKILLUI_Draw @ 0xb0208`) with full D-pad cross-pane navigation and synchronized `getTopCursorOverlay()`.
  - Polished `renderPauseMenu()` (`drawRoundRect` warm dark fill inset 12 px, un-squashed bottom 6-tab bar) and `AppMode::ClassSelect` corner inset.
- **Bug 6 (Skill & attack animations):**
  - Added `GameApp::resolvePartyAnimParams()` handling hero, Lasiel (`refId == 283`), and mercenaries with `basicAttackActId` -> `2` -> `0` fallback.
  - Guarded `pe.animTimer = 0.0f` during `isMoving` transitions so moving/stopping never resets active attack/skill animations.
  - Stepped attack/skill animations at `14 fps` and returned cleanly to idle (`actKind = 0, step = 0`) upon completion (1:1 `CHAR_Draw @ 0x7bc8c`).
- **Bug 7 (Smooth cutscene motion, speech bubbles, & character sprites):**
  - Added fixed-size `hasCutsceneMove`, `cutsceneTarget`, `cutsceneMoveSpeed` fields to `Entity` (zero hot-path allocations).
  - Wired `EventVm` `op == 14` (`onWaitFrames` / `waitingForTimer` / `resumeAfterWait`) and `isPrologueActive` (Lasiel portrait when `opHi == 0` during prologue).
  - Converted `cb.onMoveActor` from teleport to smooth interpolated walk, with `snapCutsceneActorsToTargets()` on `A`/skip/cutscene-end.
  - Guarded `drawStoryDialog()` against empty bubbles during timer waits.
  - Polished `drawBubbleFrame()` / `drawSpeechBubble()` with pixel-snapped `UI1` 9-slice corners, non-distorted horizontal bars, 2 px side borders, seamless tail cover, padded text, and framed 24×24 portrait.
- **Bug 8 (Non-talkable NPCs):**
  - Added `GameDatabase::npcGreetingText()` reading `NPCDESCBASE` (Table 49: `u16[+0] npcId`, `u16[+2] textId`).
  - Added `GameApp::hasNpcInteraction()` and removed the hardcoded `"Stay vigilant, traveler..."` fallback in `interactNearestNpc()`.
- **Tests:** Added regression assertions for Bugs 1–8 in `engine_core/tests/native_check.cpp`.
- **CodeRabbit + Mode C Audit Fixes:** Qualified `inotia3::TableId::NPCDESCBASE` in `native_check.cpp`; prevented `npcs_` reference invalidation on `n.facing` in `interactNearestNpc()`; cleared `eventCombatActive_` when all scripted monsters die even without a follow-up event; relocated all present party members and fired `onEnterMap` + `triggerReason = 5` on World Map fast travel; reset `recipeBookBits_` on `startNewGame()` and `pauseSkillPane_` on `setPauseTab()`; added `GroundLootSystem::removeDeadMercenaryAnyMap()` for Inn revives; made `depositToStorage()` / `withdrawFromStorage()` lossless past 999; restricted `repairBagIndex()` 50G fee to broken item `34`; persisted reserve merc `refId` & `skillLevels` and rejected truncated `IRE5` tails atomically; preserved NPC-name fallback (EN/FR) in `isMixtureNpc()`/`isInnNpc()`/`isStorageNpc()`; changed `waitingForTimer` `if (attackJust)` to `else if`; bounds-checked `displayType == 0` `animTypeId` against `sprites_.npcs()`.

### Unverified / Remaining Items
- `WORLDMAPBASE[+5..+8]` exact pixel coordinate scaling vs `GRPI` piece coordinates is `UNVERIFIED` (clamped to image bounds on render).
- Non-buff passive `ACTUNITBASE` opcodes in `GameDatabase::evalPassiveSkillBonus()` are `UNVERIFIED` (left at `0` rather than guessed).

## 25. Phase UI-1 — Shared 1st-Screen Original Parity, Atlas Fix & Unified Touch Core (Pre-Compile)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Atlas Slicing Single Source of Truth (`sprite_pack.hpp/.cpp`, `game_app.cpp`):**
  - Added `SpritePack::skillIconRect()` (`8` cols × `39 px` stride, `38×38 px`, `x = col*39+1`) and `SpritePack::itemIconRect()` (`15×15` grid × `33 px`, `225` icons/sheet).
  - Replaced all wrong `16×16 × 32 px` / `256`-per-sheet icon slices in `GameApp::render()` (ClassSelect, Ground Loot, Shop/Storage, Mixture, Pause Tab 1 & Tab 2) with `drawItemIconScaled()` / `drawSkillIconScaled()`.
- **WorldMap 1:1 Parity (`sprite_pack.hpp/.cpp`, `game_database.cpp`, `game_app.cpp`):**
  - Loaded `worldmap_focus.png.jpg` alongside the 52 rects in `worldmap_focus.pngi.jpg`.
  - Verified `WORLDMAPBASE[+5..+8]` == `(anchorX, anchorY)` on 480×320 `worldmap.png` (removed previous `UNVERIFIED` note).
  - Rendered pulsing `worldmap_focus.png` region highlight slice and centered visited/current/locked markers inside each region rect, plus clickable `A: WARP` / `B: CLOSE` footer buttons.
- **Shop, Storage, Repair/Enchant & Mixture Overhaul (`game_app.cpp`):**
  - Added explicit visual tabs (`BUY` / `SELL` / `REPAIR/ENCH` and `DEPOSIT` / `WITHDRAW` with Bag/Box counts), `UI1` item sockets, grade/`+N` enchant display, empty-state messages, and bottom stat-comparison strip (`UI_DrawValueCompareEx @0x64da9`).
  - Upgraded `AppMode::Mixture` with `UI1` recipe result sockets, `READY`/`NEED` badges, 5-slot ingredient sockets with `have/need` status, empty state, and clickable `A: CRAFT` / `B: CLOSE` buttons.
- **Save Slot Summaries & Pause Menu Polish (`native_save.hpp/.cpp`, `game_app.hpp/.cpp`):**
  - Added `SaveSlotSummary` and `NativeSave::readSlotSummary()` (zero save-format changes; cached on `init()`, `saveSlot()`, `deleteSlot()`).
  - Upgraded Title Save Picker to show Hero Name, Level, Class, Map Name, and Gold per slot.
  - Upgraded Pause Tab 1 inspection with item grade (`Magic`/`Rare`/`Epic`/`Unique`), `+N` enchant level, and rolled option count from `inventory_.equippedItems`.
  - Upgraded Pause Tab 3 (`Party`) with explicit `< AI: ... >` cycling hint and interactive Reserve Mercenary Wait Room picker (`GAMESTATE_DrawMercenaryManager @0x5f875`) with empty state and swap into Party Slot 2/3.
- **Unified Touch Core & Complete `HudSnapshot` (`engine_types.hpp`, `game_app.hpp/.cpp`):**
  - Added `GameApp::handleScreenTouch(float logicalX, float logicalY, int action)` for `Title`, `ClassSelect`, `Cutscene`, `WorldMap`, `Shop`/`Storage`, `Mixture`, `GameOver`, and all 6 `PauseMenu` tabs.
  - Extended `HudBagItemView` (`grade`, `enchantLevel`, `optionCount`), added `HudReserveMercView`, and populated `autoBattle`, `gameSpeed`, `statPoints`, `skillPoints`, `activeBuffs`, `reserveMercs`, `dropSource`, `dmg/def/magDef`, and active mode cursor states inside `GameApp::exportHudSnapshot()`.
  - Aligned `getTopCursorOverlay()` with the updated Shop, Mixture, and Pause Tab 3 layouts.

### Remaining `UNVERIFIED` Items
- Non-buff passive `ACTUNITBASE` opcodes in `GameDatabase::evalPassiveSkillBonus()`.
- Phases UI-2 (`targets/rgds_plus/`) and UI-3 (`targets/android_phone/`).

## 26. Phase UI-2 — Anbernic RG DS Plus 2nd-Screen *Carnia Grimoire* Overhaul (Pre-Compile)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Companion-Sync Helpers (`engine_core/src/core/game_app.hpp/.cpp`):**
  - Added `setWorldMapFocus()`, `triggerWorldMapWarp()`, `setShopTab()`, `triggerShopPrimaryAction(bool enchantAction)`, `selectMixtureRecipe()`, `triggerMixtureCraft()`, and `closeActiveOverlayMode()`.
- **Complete 2nd-Screen Data Adapter (`native_hud_types.hpp`, `native_hud_adapter.cpp`):**
  - Fixed stale Pause data: populated `menuStats.statPoints`, `menuStats.skillPoints`, `menuCharEffects` (timed buffs only), and `reserveMercs` (all occupied reserve slots).
  - Added `passiveSkills[8]`, `saveSlots[4]` (cached `SaveSlotSummary`), `classPreviews[6]`, and mode-scoped `LiveCompanionState` (`Shop`/`Storage`, `Mixture`, `WorldMap`, `GameOver`).
- **6 New *Carnia Grimoire* Companion Decks (`hud_bottom.hpp/.cpp`, `main_rgds.cpp`):**
  - Removed primitive `drawBox()` Title & ClassSelect blocks from `main_rgds.cpp`.
  - Added `TitleDeck`, `ClassSelectDeck`, `ShopDeck` (Buy/Sell/Repair+Enchant or Deposit/Withdraw + stat compare), `MixtureDeck` (result + 5 ingredient sockets), `WorldMapDeck` (visited region list + warp), and `GameOverDeck` (Resurrection Scroll / Title).
- **Bug Fixes & Dead-Control Removal (`hud_bottom.cpp`, `main_rgds.cpp`, `input_rgds.hpp/.cpp`):**
  - Fixed language label bug (`languageId == 1 || languageId == 3` for French).
  - Wired previously dead touch actions: `openFullMap`, `openHelpGuide`, `menuConfirm` (`OK (A)` in Pause dock), `learnSkillActId`, `toggleSkillPane` (`Active`/`Passive` in Tab 2), and `swapReserveSlot` (with `Slot 2/3` target toggle in Tab 3).
  - Extended `computeBottomHudHash()` for `companionHash`, `skillPane`, `worldListScroll`, `mercSwapTargetSlot`, and `saveSlots`.
  - Fixed `evdev` multi-touch active-slot tracking (`evActiveSlot_`) so non-zero `ABS_MT_SLOT` touches are no longer dropped.

### Remaining `UNVERIFIED` Items
- Non-buff passive `ACTUNITBASE` opcodes in `GameDatabase::evalPassiveSkillBonus()`.
- Phase UI-3 (`targets/android_phone/`).

## 27. Phase UI-3 — Android Single-Screen Adaptive Touch & Gamepad Overhaul (Pre-Compile)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Activated Modular `AndroidHud` (`CMakeLists.txt`, `android_render2d.hpp/.cpp`):**
  - Added `android_hud.cpp` to `targets/android_phone/app/src/main/cpp/CMakeLists.txt`.
  - Added `setTransform(ox, oy, sx, sy)` to `AndroidRender2D` supporting both **Dynamic Widescreen Fill** (zero black bars) and **Classic 3:2 Fit**.
- **Cleanroom Native `AndroidHud` (`android_hud.hpp/.cpp`):**
  - Removed deleted legacy HLE includes (`hle_game_hooks.hpp`, `party_system.hpp`); now uses `engine_types.hpp`, `native_save.hpp`, and `asset_formats.hpp`.
  - Responsive height/unit-scaled layout enforcing `>= 48dp` minimum touch targets, `>= 8px` gaps, and full cutout safe-area insets.
  - Field HUD: 3-member interactive Party Strip, timed Active Buff/Debuff chips (hidden when empty), live Minimap, quick cluster (`AUTO`, `1x/2x/3x`, `SYS`, `QUEST`, `MENU` opening real 6-tab `AppMode::PauseMenu`), virtual analog stick, `ATK`/`B`, `PG A/B`, and 3×2 skill/item quick-slots with cooldown countdown & stack badges.
  - Non-gameplay modes (`Title`, `ClassSelect`, `PauseMenu`, `Shop`, `Mixture`, `WorldMap`, `GameOver`, `Cutscene`): hides field chrome, exposes discreet non-overlapping corner triggers, and routes all other touches through `screenToLogical()` directly to `GameApp::handleScreenTouch()`.
  - Modals: System (real `SaveSlotSummary` metadata, 2-tap Delete, Wide Fill / 3:2 Fit toggle, Speed, Language EN/FR, HUD Opacity 60/80/100%, Re-import), Quest Journal (with empty state & drop source), and Map Overview (`WORLD MAP`).
- **Full Gamepad & Touch-Cancel Safety (`android_engine.hpp/.cpp`, `GameGLSurfaceView.kt`):**
  - Replaced prototype inline HUD and 2-button menu in `android_engine.cpp`.
  - Added physical gamepad auto-fade (`35%` opacity when active, restored on touch) and full keycode handling (D-Pad `19..22`, `A`, `B`/`BACK`, `X`, `Y`, `L1`, `R1`, `L2`, `R2`, `START`, `SELECT`).
  - Split `MotionEvent.ACTION_CANCEL` in `GameGLSurfaceView.kt` to send `action = 3` and call `hud_.resetPointers()` so virtual joystick never gets stuck.
- **Asset Importer Polish (`activity_importer.xml`, `MainActivity.kt`):**
  - Wrapped in `ScrollView` with centered forged-iron card (`#211C18` on `#14110F`), cutout safe-area padding, `>= 52dp` CTA, and explicit `RETRY IMPORT` error recovery state.

### Remaining `UNVERIFIED` Items
- Non-buff passive `ACTUNITBASE` opcodes in `GameDatabase::evalPassiveSkillBonus()`.

## 28. Phase UI-4 — Cross-Platform Verification Gate, `antislop` Audit & Mode C Pre-Compile Fixes
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Audit Defects Caught & Fixed
1. **Compile Error — Out-of-scope `drawButton` lambda (`targets/rgds_plus/src/hud_bottom.cpp`):**
   - Promoted button rendering to free helper `drawGrimoireButton()` placed immediately after `drawBevelFrame()`.
   - Updated `HudBottom::render()` lambda to delegate to `drawGrimoireButton()`, and fixed calls in `renderPausePartyTab()` (button `552`) and `renderWorldMapDeck()` (buttons `508`, `509`).
2. **Invalid Android XML Attribute (`targets/android_phone/app/src/main/res/layout/activity_importer.xml`):**
   - Removed invalid `android:maxWidth="480dp"` from `LinearLayout` to prevent AAPT2 errors/warnings.
3. **Unused Dead Helpers/Variables (`main_rgds.cpp`, `game_app.cpp`):**
   - Deleted unused `fillRect()` and `drawBox()` from `targets/rgds_plus/src/main_rgds.cpp`.
   - Deleted unused `tItem1` and `tItem2` from `GameApp::renderPauseMenu()` (kept `tSkill`, still used in Tab 2).
4. **WCAG 2.x AA Contrast Fixes (`game_app.cpp`, `hud_bottom.cpp`):**
   - Title Save Picker empty slot text on parchment: `{130, 116, 102, 220}` -> `{92, 74, 58, 255}` (**6.32:1**).
   - Mixture `READY` on parchment: `{28, 128, 60, 255}` -> `{18, 96, 44, 255}` (**5.76:1**).
   - Mixture empty socket text: `{134, 118, 96, 200}` -> `{162, 146, 124, 255}` (**6.13:1**).
   - `hud_bottom.cpp` `kColDimText`: `{134, 118, 96, 255}` -> `{166, 150, 128, 255}` (**5.53:1** on `kColSurface`, **6.71:1** on `kColSocket`, **4.67:1** on `kColElevated`).
5. **Layout Overlap Fix (`targets/rgds_plus/src/hud_bottom.cpp` Pause Tab 2):**
   - Adjusted `menuSkillSlotRect(i, oy)` from `{..., 144 + row * 244, 122, 232}` to `{..., 144 + row * 228, 122, 218}` (row 2 ends at `y = 590`, leaving a 26px gap above `[Active]/[Passive]` at `y = 616`), and nudged `bindTag` y from `+178` to `+172`.

### Verification Evidence (Read-Only, Pre-Compile)
- **Android HUD 5-Viewport Geometry:** `1280x720`, `2400x1080 (sl=88)`, `2560x1600`, `1600x720 (sl=64)`, `960x540` -> **0 overlaps, 0 out-of-bounds, 0 sub-44px targets**.
- **WCAG AA Contrast:** All 13 text/non-text pairs PASS (`>= 4.5:1` text, `>= 3.0:1` non-text).
- **`antislop` Copy & Cleanroom Scan:** 0 em/en-dashes in UI strings, 0 legacy `hle_`/`party_system` includes.
- **Verdict:** **Proceed to Compile** (awaiting explicit user approval before running builds).


## 29. Phase B-1 — Full 96-Attr Cache, Exact Damage Multipliers, Crit Split, Block/Parry & On-Hit Pipeline (Pre-Compile)
Branch: `main` (uncompiled per Guardrail 3).

### Changes
- **Exact 1:1 Item Power, Armor Defense, Static Options & Monster Attrs (`game_database.hpp/.cpp`):**
  - Added `engineTextString()`, `itemAbilityLevel()` (`ITEMSYSTEM_GetAbilityLevel @0x8db6c`), `itemGradeScale()` (`ITEMSYSTEM_GetGradeValue @0x8ded8`), `itemEnchantScale()` (`ITEMSYSTEM_GetEnchantValue @0x8df20`), `isShieldItem()` (`clsFlags & 0x40`), `itemWeaponDamage()` (`ITEM_GetDamage @0x8e158` / `ITEM_GetMinDamage @0x8cc9c`), `itemArmorDefense()` (`ITEM_GetDefense @0x8e05c` / `ITEMDEFENSEBASE` T15), `itemOptionMeta()` (`ITEMOPTINFOBASE` T20), and zero-alloc `itemStaticOptions()` (`ITEMSTATICOPTBASE` T21).
  - Updated `itemBasePower()` to delegate to `itemWeaponDamage()` / `itemArmorDefense()` while preserving signature compatibility.
  - Extended `MonsterDataInfo` (`atkRating`, `defRating`, `magResPermille`, `critPermille`, `evadePermille`, `bossResist`) from `CHAR_UpdateAttrFromMonster @0x787e4`.
- **Unified 96-Attr Cache & Exact Combat Resolvers (`stats_formula.hpp/.cpp`, `entity.hpp`, `inventory.cpp`):**
  - Added `BaseStats::luk = 10`, extended `ComputedStats` (`minPhysDmg`, `minMagDmg`, `magCritPct`, `weaponBlockPct`, `shieldBlockPct`, `hpRegen`, `mpRegen`, `hitPermille`), and added fixed-size `Entity::attrs[96]` + `getAttr(id)`.
  - Implemented `rebuildCharAttrs()` (`CHAR_UpdateAttr @0x77f18` / `CHAR_GetAttr @0x78030`), `rollAttackBaseDamage()` (`CHAR_GetAttackDamage @0x7848a` / `CHAR_GetMagicAttackDamage @0x78460`), `resolvePhysicalAttack()` (`CHAR_Act_DD @0x7e28c`), and `resolveMagicAttack()` (`CHAR_Act_M_DD @0x7df40`).
  - Separated Physical (`attr 12`, `attr 11`) vs Magic (`attr 18`, `attr 17`) damage multipliers & crits, exact `CHAR_GetCriticalDamage @0x785d0` (`attr 38/39/40`), `CHAR_SuccessOnDefense @0x784b4` (`EXPRESSBASE[1]`), Magic Resistance (`attr 16`), Weapon Block counter-attack (`CHAR_SuccessOnWeaponBlock @0x7dc38`), Shield Block + reflect (`CHAR_SuccessOnShieldBlock @0x7d90c`, `attr 49`), Evasion buff (`CHAR_SuccessOnEvasion @0x7d108`, `attr 53`), crit procs (`attr 52/54/59`), `CHAR_SuccessOnPhysicAttack @0x7d9dc` (`attr 45/46/44/42/47/50/55/56/60`), `CHAR_SuccessOnMagicAttack @0x7ce4c`, defender reactive buffs (`76/77->9`, `79/80->15`, `67/68->30`, `70/71->44`), and direct HP/MP Steal (`attr 82/83`).
  - Updated `Inventory::computeGearBonuses()` to use exact table-driven `itemWeaponDamage()` / `itemArmorDefense()`.
- **GameApp Integration (`game_app.hpp/.cpp`):**
  - Added `regenTimerSec_` periodic 3.0s HP/MP regen (`CHARSYSTEM_Process @0x8435e` + `CHARSYSTEM_ProcessAttributeRegen @0x841ac`).
  - Added `applyBuffToEntity()`, `applyDamageToPartyMember()`, `applyCombatSideEffects()`.
  - Routed `recomputePartyStats()`, `populateMapEntities()`, `dealDamageToMonster()`, monster melee attacks in `tick()`, and `executeBossSkill()` through the new Phase B-1 pipeline.
  - Added `"BLOCK"` floating label support for `CombatOutcome::WeaponBlock`.
- **Parity Assertions (`engine_core/tests/native_check.cpp`):**
  - Added focused Phase B-1 assertions for item scaling, 96-attr cache invariants, critical damage scaling, HP/MP steal, and Magic Resistance.

### Remaining Items (Phases B-2..B-4)
- Full 85-row `utype=4` passive skill engine (`CHAR_UpdateAttrFromSkill @0x77015`), enemy debuffs, `utype=3` `CHARACTERSTATEBASE` states, `utype=10/11` temp attrs, and `BUFFUNITBASE type=2` DoT/HoT (`Phase B-2`).
- `ACTTRANSSYSTEM` (`T27`/`T30`), 8 special skill processors, summons, and `HATESYSTEM` (`Phase B-3`).
- `i_imgfont.dat.jpg` damage numbers, rotated projectiles, status color filters, `EFFECTINFOBASE` layers/flags, and buff aura VFX (`Phase B-4`).


## 30. Phase B-2 — Complete `ACTUNITBASE` 12-Opcode Engine, All 85 Passives, Enemy Debuffs, `CHARACTERSTATEBASE` States & Periodic DoT/HoT (Pre-Compile)
Branch: `main` (uncompiled per Guardrail 3).

### Changes
- **Ordered `ACTUNITBASE` & `BUFFUNITBASE` Accessors (`game_database.hpp/.cpp`):**
  - Added zero-alloc `ActUnitEntry`, `BuffUnitEntry`, `GameDatabase::actUnitsFor()`, and `GameDatabase::buffUnitsFor()`.
  - Verified exact layouts against `libgame.so` (`CHAR_ProcessActUnit @0x7e58d`, `CHAR_UpdateAttrFromSkill @0x77014`, `CHAR_InitializeFromBuff @0x7990c`).
- **`CHARACTERSTATEBASE` Active States, All 85 `utype==4` Passives & DoT/HoT (`entity.hpp`, `stats_formula.hpp/.cpp`):**
  - Added fixed-size `Entity::stateTimers[22]`, `dotTickAccum`, `activeStateMask()`, `hasState()`, `isImmobilized()` (bitmask `0x0008800d`, `CHAR_IsNoMove @0x781ec`), `isSilenced()`, `isStealthed()`, and `clearSleepStates()`.
  - Added `DotTickResult` & `evalEntityDotTick()` (`CHAR_ApplyDot @0x7dc7c` for `BUFFUNITBASE type=2` HP DoT/HoT and `type=3` MP tick).
  - Upgraded `rebuildCharAttrs()` to apply `BUFFUNITBASE type=1` primary stat mods, pass `e.activeStateMask()` into `CONDITIONBASE` (enabling `cond[24]` Hiding & `cond[25]` Sniping), and execute the full 85-row `utype==4` `CHAR_UpdateAttrFromSkill @0x77014` loop directly (replacing the old `evalPassiveSkillBonus` shim).
  - Updated `computeMoveSpeedPct()` to return `0.0f` when Rooted (`state 0`) or Frozen (`state 15`).
- **Multi-Unit Executor, Enemy Debuffs, States & DoT Tick (`game_app.hpp/.cpp`):**
  - Added `handleMonsterKilled()`, `applyCharStateToEntity()` (`CHAR_Act_State @0x79e88` with boss `attr(20)` CC resist), `executeActUnitsOnTarget()` (`CHAR_ProcessActUnit @0x7e58d` handling `utype 0, 1, 2, 3, 5, 10, 11, 12` + `Weapon Specialization` bonus strike + `Group Hiding` + `Concentration` bonus buff + `Benediction of Light` proc), and `tickEntityStatesAndDots()`.
  - Upgraded `applyBuffToEntity()` to apply `BUFFUNITBASE type=4` state links and recompute monster/party stats immediately.
  - Wired `castShortcutSlot()` for all-party heals (`Prayer of Light`, `actId=78`), self-state skills (`Hiding`/`Sniping`/`True Vision`), all-party buffs/states (`Barrier of Light`, `Weakness Exposed`, `Group Hiding`, `Darkness Blade`, `Holy Ground`), silence check, and multi-unit skill impact in `updateProjectiles()`.
  - Wired `rebuildCharAttrs()` on scripted event monster spawns and `ci.luk` in `startNewGame()`.
  - Enforced `isImmobilized()` on hero movement/monster AI and `isStealthed()` on monster targeting.
- **Parity Assertions (`engine_core/tests/native_check.cpp`):**
  - Added Phase B-2 assertions for `actUnitsFor()` (`Assassination`, `Giant Strike`), `utype==4` passive skills, state-gated `cond[24]` (`Hiding`), `isImmobilized()`, Poisoning DoT (`buff[17]`), and Infuse Essence HoT (`buff[32]`).

### Remaining Items (Phases B-3..B-4)
- `ACTTRANSSYSTEM` (`T27`/`T30`), 8 special skill processors, summons (`utype 8/13`), and `HATESYSTEM` (`Phase B-3`).
- `i_imgfont.dat.jpg` damage numbers, rotated projectiles, status color filters, `EFFECTINFOBASE` layers/flags, and buff aura VFX (`Phase B-4`).

---

## 31. Phase B-3 — Special Skill Processors, `ACTTRANSMITBASE` Projectiles, Summon Golem & `HATESYSTEM` Threat (Pre-Compile)

- **Status:** Implemented on disk in `engine_core/` (**UNCOMPILED — waiting for user approval before building**).
- **Verified `libgame.so` & `game.dat.jpg` Findings:**
  - `T27 ACTTRANSMITBASE` (41×8 B) & `T30 ACTTRANSMIT_ADDBASE` (14×13 B) mapped via `ACTDATABASE[+8]`:
    - `actId=6` (`Bow`): `tid=0`, `actId=94` (`Fireball`): `tid=10`, `fx=25`, `add=9`, `spd10=12` (`192 px/s`), `actId=99` (`Missile Storm`): `tid=12`.
  - `CHAR_IsDoubleAttackOn @0x743f4`: only `classId == 0 || classId == 2` with offhand weapon (`clsFlags & 0x02`). Trigger chance now uses `hero.getAttr(41)` per-mille.
  - `CHAR_Act_Summon @0x7cacc` (`actId=95`, Golem tiers `MONDATABASE[321..325]` for `lv 1..4 / 5..8 / 9..12 / 13..15 / >15`), `CHAR_GetAttrFromSummonMonster @0x786da` (`attr[0/1/29/37]`, `attr[2]=(mag*(slv+29))/100+3`, `attr[7]=(lv*80/6+40)` scaled by `Golem Master` `109`, `attr[21]` scaled by `2*(slv+34)%`, `attr[78]*=20`), `Infuse Essence` (`actId=97`, `buffId=32`), and `CHAR_Act_SummonBomb @0x7e1d8` (`actId=101`, `(maxHp*3*lv)/100`, stun `2+lv/5`, self buff `61`, VFX `87`).
  - `HATESYSTEM_Add @0x8b218`, `HATESYSTEM_Process @0x8b31c` (`(h >> 1) - 10` every 3.0s outside `aggroRangePx`), `HATESYSTEM_GetMaxHateSlot @0x8b374` (skips stealthed & Diversion `state 11`, includes summon slot `3`, Taunt `state 13` burst threat).
  - Special skill processors by exact `actId`: `14` (`Raging Charge`), `20` (`Tornado Whirlwind` 3-tick spinning channel), `48` (`Shadow Raid` teleport behind target), `52` (`Lethal Poison` AoE `Poisoning 49` spread within `96px`), `62` (`Multi Shot` using `attr(81)`), `68` (`Arrow Shower` 3×3 VFX + `executeActUnitsOnTarget`), `99` (`Missile Storm` using `attr(81)` + `0/-24/+24` lateral spawn offset).
  - **Bug fix caught during Phase B-3:** `ACTUNITBASE` rows for basic ranged attacks (`actId 6..9`) have `op=2` (`SET`) with empty `f1`; `executeActUnitsOnTarget` now skips `utilCalculate(op, baseRoll, v1)` when `f1.empty()` so basic magic/bow attacks use `baseRoll + v2` instead of overwriting damage to `1000`.
- **Modified Files:**
  - `engine_core/src/shared_assets/game_database.hpp/.cpp`
  - `engine_core/src/combat/entity.hpp`
  - `engine_core/src/combat/stats_formula.hpp/.cpp`
  - `engine_core/src/core/game_app.hpp/.cpp`
  - `engine_core/tests/native_check.cpp`
  - `PORTING_NOTES.md`
- **Remaining `UNVERIFIED` / Deferred to Phase B-4:**
  - Boss-only `ACTTRANSMIT_ADDBASE` multi-wave spiral patterns (`b5 == 3 || 4`) not yet wired in hero projectile pool.
  - `i_imgfont.dat.jpg` damage numbers, rotated projectiles (`SPR_DrawRotate`), status color filters, `EFFECTINFOBASE` layers/flags, and buff aura VFX (`Phase B-4`).

---

## 32. Phase B-4 — `i_imgfont` Damage Numbers, Rotated Projectiles, Status Color Filters, Buff/State Aura VFX, `CHAR_PlayHitSound` & Dual-Target Renderer Sync (Pre-Compile)

- **Status:** Implemented on disk across `engine_core/`, `targets/rgds_plus/`, and `targets/android_phone/` (**UNCOMPILED — waiting for user approval before building**).
- **Verified `libgame.so` & Asset Findings:**
  - `IMGFONT_GetCombatNumberSY/BY/SR` (`@0xaacac/@0xaac98/@0xaacc0`, 24B Sprite stride): Small Yellow normal `104..113`, Big Yellow crit `84..93`, Small Red party hit `94..103`. `EFFECTDAMAGE_Draw @0x8608c` fades alpha in final 30% of lifetime.
  - `CHAR_Draw @0x7bc58` + `.rodata @0x11fc0c`: Exact 3-frame cycling RGB multipliers for Toxic `(84,135,60)/(69,176,19)/(74,121,73)`, Blood `(120,56,53)/(195,10,0)/(129,68,65)`, Destruction/Freeze/Petrify/Stun `(56,68,138)/(2,30,192)/(74,2,192)`, InternalDarkness gamma `(-40,-50,-60,-50)`, and stealth alpha `128`.
  - `T6 CHARACTERSTATEBASE[+0]` & `T28 BUFFDATABASE[+6/+7]` wired into ground/top ongoing aura passes (`drawEntityOngoingAuras`).
  - `ACTTRANSSYSTEM_Draw @0x70ed4`: Rotated `i_ui.dat` projectile sprites via `IRender2D::drawTextureRotated` (CPU inverse-rotation affine blit on `RgdsRender2D`, GLES2 rotated quad on `Gpu2dRenderer`/`AndroidRender2D`), plus `EFFECTINFOBASE` additive flag (`0x04`).
  - `CHAR_PlayHitSound @0x7dda0` + `T13 ITEMCLASSBASE[+8/+10/+12]` + `ACTUNITBASE[+10]` wired into `dealDamageToMonster()` and `executeActUnitsOnTarget()` (Block=`56`, Guard=`57`, Miss=`55`, Magic=`42/43`, Unarmed=`44/45`).
- **Modified Files:**
  - `engine_core/src/core/platform_ifaces.hpp`
  - `targets/rgds_plus/src/rgds_render2d.hpp/.cpp`
  - `targets/android_phone/app/src/main/cpp/gpu_2d_renderer.hpp/.cpp`
  - `targets/android_phone/app/src/main/cpp/android_render2d.hpp/.cpp`
  - `engine_core/src/assets/sprite_pack.hpp/.cpp`
  - `engine_core/src/shared_assets/game_database.hpp/.cpp`
  - `engine_core/src/combat/entity.hpp`
  - `engine_core/src/core/game_app.hpp/.cpp`
  - `engine_core/tests/native_check.cpp`
  - `PORTING_NOTES.md`
- **Remaining `UNVERIFIED` / Follow-Up:**
  - `i_imgfont.dat.jpg` runtime visual alignment & digit kerning should be verified on screen after compiling.
  - Boss-only `ACTTRANSMIT_ADDBASE` multi-wave spiral patterns (`b5 == 3 || 4`) remain deferred.

---

## 33. Build & Verification Pass — Phases B-1..B-4 + `CAL_GetType` RPN Fix

- **Major Bug Caught & Fixed (`CAL_GetType @0x73d54`):**
  - Both `evalInotiaFormula()` (`engine_core/src/combat/stats_formula.cpp`) and `evalRpnLocal()` (`engine_core/src/shared_assets/game_database.cpp`) previously parsed `'-'` followed by a digit as a negative literal prefix.
  - Verified against `libgame.so` (`CAL_GetType @0x73d54`) and all `memorytext_e.dat` formulas (`0` leading-minus literals, `191` `...a1-10*+` / `a-40/` formulas): `'-'` is **ALWAYS** binary subtraction. Fixed in both evaluators.
- **Minor Compile Fixes:**
  - `stats_formula.cpp`: `summon.stats.defense` → `summon.stats.physDef`.
  - `native_check.cpp`: qualified `inotia3::ActUnitEntry` and `inotia3::ActTransmitData`.
- **Verification Results:**
  - `inotia3_native_check`: **PASS** (`ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!` — `mp 2769->2321` after RPN fix).
  - `inotia3_rgds` (`aarch64` cross-build): **PASS** (exit code 0, binary copied to `dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` if present).
  - Android `assembleDebug` (`arm64-v8a` GLES2): **PASS** (`BUILD SUCCESSFUL in 2m 5s`, includes `CAL_GetType` RPN fix).
## 2026-12-24 — Local setup (d564089)

- Verified Docker access to all engine CMake sources and the existing RG DS Plus resource directory (464 files). Mount `engine_core` at `/engine_core` and `targets/rgds_plus/dist_bananaos/ports/inotia3/game_res` at `/game_res` read-only in `inotia3-aarch64:latest`. Use a container-local build directory and temporary saves.
- CMake 3.25.1, host and AArch64 GCC 12, zlib headers and host runtime are available. The local Android image is present.
- Only `PORTING_NOTES.md` changed. No new libgame.so findings. Full asset and behavior parity and device performance remain UNVERIFIED.

## 2026-12-24 — RG DS Plus photo audit against d564089 (static, revise first)

Reference: resources/lib/armeabi/libgame.so and apktool/lib/armeabi/libgame.so have identical SHA-256 EF0683A28C61C18E6C6A857A024AB915F321022926B56C0604B980E444EA19C5. ARM Thumb addresses below come from Android NDK LLVM. REA CLI 7.1.0 reported Ghidra unconfigured. Tables and sprite chunks were read from the local dist_bananaos game_res. The following findings supersede prior parity claims for these paths.

**Build identification.** Photo 7 shows Crisp Fit and Full Screen. Neither string exists in the local aarch64 executable, which contains Native 1x and Pixel Crisp. Photo 2 matches the old ff9f44f Status crop. Current game_app.cpp:6173–6178 draws a rectangle there. Photo 4 shows abbreviated skill names where current lines 6361–6366 draw level badges. Device revision UNVERIFIED. Record the installed binary hash before comparing devices.

**World.** MAP_DrawPartial passes 1 to GRP_AddFilter at 0x90d94 and 0x90f78. GRP_AddFilter stores the index at 0x6be86. GRP_MakeFilter uses index * 4 at 0x6bf32–3e. GRP_CreateFilter stores slot 1 at 0x6bdb0 via GOT 0x1403bc (file 0x13f3bc, Thumb 0x6bbc7). GRP_FilterMultiply 0x6bbc6 computes min(255, dst * src / 255). world_map.cpp:212–217 averages RGB instead. A white source over 60 produces 157 instead of 60, consistent with bright shadow silhouettes. Verify both shadow passes against Carnia trees and roofs. Other placement and sorting issues remain UNVERIFIED.

**NPCs.** MAPINFOBASE[2] and m2 give Portal Stone #492 at tile (12,10) and Spirit Healer #4 at (18,10), matching the pair flanking the central object. NPCSYSTEM_MakeFunctionList 0x98ad6–0x98af4 reads T48 links. T46 starts with little-endian text IDs 2507..2564, followed by a 0/1 byte. game_database.cpp:1946–1956 reads labels at +1. The last byte's exact semantics remain UNVERIFIED. GAMESTATE_PressKeyNPC switch 0x625b4 dispatches function 47 (Teleport) to 0x628e0, state 0x30, and 36 (Resurrect Party Member) to REVIVER_Process at 0x62844. Neither has a matching service in game_app.cpp:2177–2316. No T56 (3,2,id) talk condition for either. Do not infer that the central decoration is usable. Check NPCSYSTEM_CheckFunctionDisplay gates before enabling actions. Also check Pure Spring #74 and Treasure Chest #160 in m0. asset_formats.cpp:200–201 assigns special kinds skipped by game_app.cpp:1099, while cases 33/34 call CHAR_DrinkSpring and CHAR_OpenTreasureBox. Verify used-state persistence separately.

**Skill effects.** T25[14] Raging Charge uses +23 = 16 and +24 = -1, consistent with CHAR_ProcessAction 0x7ea94–0x7eaba. T59[16] selects i_effect chunk 1428, flags 0x13, layer 1. All seven frames 607–613 reference bitmaps 177–179 with opacity 100. CHAR_AddActEffect 0x7c9e8–0x7ca1a uses separate lists for layers 0 and 3, otherwise the target's list at +0x1f0. game_app.cpp:283–308,2356,2531–2553,4959,5314 stores a position before movement and draws every nonzero layer together. The dash may separate from its effect. Total disappearance remains UNVERIFIED. Trace cast acceptance, frame decode, texture upload, placement and draw on the same build. Do not reinterpret T26[9] byte +10 as a visual effect based only on its value 15.

**Pause.** GAMEMENU_DrawBack 0x5ecf0 calls frame and tab routines. Direct atlas inspection confirms game_app.cpp:6432,6473,6555,6587,6618 samples Quest (148,332,310,37) across OK, GAME OVER and COMPLETE. Detail crop at 6508 also crosses labels. Party at 6423–6428 draws ACTIVE over UI2 DELETE FROM LIST. UI1 crops at 6092–6093 combine a dark strip with parchment. Verify source rectangles against original draw calls before replacing. Equip resets top cursor to 0 on tab change (3172), while hud_bottom.hpp defaults to 6 and hud_bottom.cpp:2915 uses independent selection. Check both screens for the same slot after touch and pad navigation.

Scope: only PORTING_NOTES.md modified. No compilation, runtime test, device profiling, changes to saves or engine code.

## 2026-12-24 — Implementation after photo audit (pre-compile)

- engine_core/src/world/world_map.cpp now multiplies RGB for both shadow passes. Existing anchors, collision and layer data are unchanged.
- engine_core/src/core/game_app.cpp/.hpp and engine_core/src/assets/sprite_pack.cpp separate ground (0), Y-sorted actor (1) and top (3) effects. Skill casts follow the party slot, direct impacts use monster IDs, and pure Screen frames no longer apply opacity twice. No entity pointers are retained. The software renderer still approximates Screen with additive blending. Verify Raging Charge during a moving dash in both directions and check impact, overlapping props, offscreen culling and frame time.
- engine_core/src/shared_assets/game_database.cpp reads T46 label at +0 and the trailing byte at +2 (its interpretation remains UNVERIFIED). GameApp dispatches T48 functions 47/36/33/34. Teleport currently uses the existing visited-map UI with story guards. REVIVER_Process 0x648e0, PARTY_GetReviveCost 0x99308 and CHAR_GetReviveCost 0x7c49c support confirmation and 20G per level of fallen members. GAMESTATE_ProcessRevive passes 100 at 0x6487c. Verify cancel, insufficient gold, absence of casualties and tombstone cleanup. Inventory-carried dead mercenary exemption and exact original teleport eligibility remain UNVERIFIED.
- CHAR_DrinkSpring 0x7cf20 reads T75 cumulative weights, changes the NPC to Dried Spring 287 on success. CHAR_OpenTreasureBox 0x7adb0 uses key 348 and CHARSYSTEM_DropItem 0x846b0 selects T71[4]. Test separate objects, reopening dialogs, full bag, no key and map re-entry. Used state lasts for the loaded map only. Exact NPC spawn gates, level selection, RNG sequence, equipment grade/options/broken flags and persistence remain UNVERIFIED. Gold is credited directly. Save serialization was not changed.
- Pause renderer uses UI2 blank border (149,332,309,37), mirrored UI1 strip, centered labels, status plus sign, skill eligibility text, and no embedded Party/Quest button captions. targets/rgds_plus/src/hud_bottom.cpp/.hpp and main_rgds.cpp synchronize equipment slot selection in both directions. Verify all six tabs with touch and controller, including Quest detail and reserve picker. Pixel parity remains UNVERIFIED.
- engine_core/tests/native_check.cpp adds checks for T46/T48 and all seven Raging Charge frames. Checked the local tables and frame dependencies, atlas alpha, delimiter balance and git diff --check. No compile, native test execution, deployment or device profiling yet. No user saves changed.

## RG DS Plus photo fixes — approved compilation

- Clean Docker GCC 12.2 host build and full inotia3_native_check PASS, including seven Raging Charge frames and T46/T48 links. First run exposed a storage test that deposited only the first 99 of 200 potions. Updated engine_core/tests/native_check.cpp to deposit 99, 99, 2 separately and check remaining counts, retaining the 999 + 101 and total 1100 checks. Inventory implementation unchanged.
- Clean aarch64 build PASS. ELF dependencies include SDL2 and SDL2_mixer, no libgame.so. Warnings: redundant unsigned lower bound on destMapId and unused gfxPresetRect.
- Installed and verified dist_bananaos/ports/inotia3/inotia3_rgds.aarch64 (3070944 bytes, SHA-256 04e0ef21cc6c66ca0ffad05150a1da5619e689dcc14e5ce8bd87117c90867f69). Previous binary preserved in targets/rgds_plus/build_aarch64/verified-photo-fixes/inotia3_rgds.previous-e107365a.aarch64.bak. No device deployment or hardware verification. Save files untouched.

## RG DS Plus gameplay, menus and sound - pre-compile review

- engine_core/src/core/game_app.cpp/.hpp, combat/entity.hpp and shared_assets/game_database.cpp/.hpp now use T40 +8 to T37 for action effects. CHAR_Process (0x7f754) reads both chunk/frame pairs. CHAR_ProcessStormSwhirl (0x7ecec) fires at frame % 4 == 2 before count - 3. T50 confirms Lasiel #283 has act 20 level 2. Both T40 variants use i_effect 1418..1420, 4 frames each, yielding 5 or 6 pulses per channel. Test damage balance as well as visibility. Scripted party actions emit visuals only.
- Monster awareness now propagates T44 byte 27. Passive bit set on #0 Reindeer, #2 Epere, #267 Test Golem. Check idle, melee, ally/summon/auto-battle and scripted aggro. HP bars follow visible sprite bounds. Target 69 uses additive blending as an approximation of Screen.
- Shared top screen uses original atlas frames for Pause, a rotating focus ring, aspect-preserving title crop and animated class selection. HUD preserved. targets/rgds_plus/src/hud_bottom.cpp documents held B for manual sprint at 1.5x. Collision substeps protect fast movement. Check menus, sprint, party switching, action interruption, dialog and portal transitions on device.
- targets/rgds_plus/src/audio_manager.cpp/.hpp, input_rgds.cpp/.hpp and main_rgds.cpp handle mixer loss, resume and restoring requested loops. Check wake, mute/unmute and repeated map changes. RG DS 512x384 to 1024x768 is 2x presentation. Android scales via viewport. No higher-resolution source assets or new display mode.
- Local database and raw chunk checks PASS for act 14/16/20 and passive flags. git diff --check and delimiter checks PASS. engine_core/tests/native_check.cpp extended. UNVERIFIED pending build approval: compilation, native_check, device audio/video, input, timing, exact layout, Android and performance. No binary or save changes in this round.

## CodeRabbit follow-up and approved RG DS build

- Both conditional findings checked. EffectInfoData already defaulted to pack 1. game_database.hpp and game_app.cpp now explicitly map T37 tracks to i_effect via actionTrack shared with native_check. EventVm already clears choices on skip and start, so its behavior is unchanged. Added cancellation and next-dialog regression checks.
- Corrected a namespace and duplicated declaration in the new test after the first host compilation. Removed an unsigned lower-bound check and unused HUD function. Clean host rebuild and all five native_check stages passed including four Tornado frames in all four directions, passive flags and dialog cleanup.
- Clean ARM64 build succeeded. Verified local BananaOS package binary (3070360 bytes, SHA-256 8abaeca420ed67a7e1e6491136a42ac70f1f05201e4d43f356162d2681442344). Verified previous binary backup at targets/rgds_plus/build_aarch64/verified-gameplay-review/inotia3_rgds.previous-04e0ef21.aarch64.bak. No device deployment or save changes. Live effects timing, menu rendering, audio wake and sprint still need hardware verification.

## Gameplay, dialogue, pause and save fixes — pre-compile handoff

- Quest rewards aligned with local libgame.so QUESTSYSTEM_CheckReward (0x9aee8) and ApplyReward (0x9b120). T62 +26/+28 selects the T67 range, +10 EXP. T67 +4 is a class bitmask. Previous lookup pulled nine unrelated equipment rewards into Q1. Checked range bounds for 312 rows x six classes, Q1 EXP 75 / gold 11 / item 1 and Q2 class-specific 386 or 388. No retroactive removal.
- Restore hero/ally entity kinds before stat recomputation on load. Optional PRO1 after IRE5 preserves the underlying hero during Lasiel prologue. Old saves missing the backup or already reduced HP cannot be fully reconstructed. No exact VM instruction restore.
- Combat numbers expire across mode switches, capped at 180 ms in cutscenes. Block basic attacks during manual movement, keep interaction, scale ranged basic visuals by half, ground loot with contact shadow (i_ui[154]) and depth ordering.
- NPC-specific talk dispatch, automatic script movement/wait continuation, eased speaker transitions and input guard (180 ms). Two-line notifications use Android HUD bounds and elapsed UI time independent of fast-forward.
- Six pause tabs, 40 free slots in 16/16/8 pages, checked capacity and overflow, learned active skill selection then shortcut on page A/B. Shared cooldown across pages.
- Static checks only. Added native_check coverage. Pending build and device checks on RG DS Plus and Android for saves, cutscenes, controls, visual scale, HUD clearance, FPS and atlas alignment. QoL timings and visual scale are tuning decisions, unverified against original.

- Approved build: Release native_check 5/5 passed (Q1 gold 11, EXP 75), ARM64 inotia3_rgds built. Local BananaOS binary verified (3137632 bytes, SHA256 E8CE7808459F16CA2648F9EBF5D7116DC7B7A8EC7E9CEFC05CBD3FF0A84D24FD). Backup targets/rgds_plus/build_aarch64/inotia3_rgds.previous-8ABAECA4.aarch64.bak. No device testing or Android build.

## Fixed backpack and Tanner Chess — precompile
Inventory keeps raw indices, maps 64 normal and 16 quest cells, filters items 3/641 on bind and acquisition. Old excess quest stacks remain stored beyond the visible 16. QuestManager uses T62 +29/+31 into T66. Quest 3 gives item 34 and 50G. Investigate converts it to 35 and reconciles objectives. Active missing-item saves get recovery when capacity permits. Added native_check cases, not run.
Story travel rules for Frost Wind route inferred from Q11/17/18, require live progression check. Adjusted map labels and original atlas UI for class, pause and mercenary seals. Other map artifacts and device rendering unverified. Scoped git diff --check passed. No build or device tests.

## 2026-12-24 — Verified Full 3-Target Build Pass
- **Compile fix:** Qualified `inotia3::GameDatabase::isBackpackItem` in `engine_core/tests/native_check.cpp:565`.
- **Host `inotia3_native_check`:** **PASS** (5/5 — `ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!`).
- **RG DS Plus (`aarch64`):** **PASS** (`dist_bananaos/ports/inotia3/inotia3_rgds.aarch64`, `3,138,848` bytes, SHA-256 `c41deb2a9c8d4be0bfdefa0ed0c2000ed09172c5afef78bf30aad9f111f87589`, ELF `AArch64`, `NEEDED`: `libSDL2-2.0.so.0`, `libSDL2_mixer-2.0.so.0`, `libm.so.6`, `libc.so.6`, `ld-linux-aarch64.so.1`).
- **Android (`arm64-v8a`):** **PASS** (`gradle :app:testDebugUnitTest :app:assembleDebug` — `BUILD SUCCESSFUL in 47s`).
