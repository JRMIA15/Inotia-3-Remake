# PORTING_NOTES.md — Inotia 3: Children of Carnia (Cleanroom C++17 Rebuild)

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
