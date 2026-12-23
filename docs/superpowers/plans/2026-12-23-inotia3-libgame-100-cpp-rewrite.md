# Inotia 3 `libgame.so` 100% C++17 Rewrite Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Complete the remaining 100% behavioral-parity C++17 rewrite of `libgame.so` (Phases RE-1 through RE-4) inside `engine_core/`, synchronized with `targets/rgds_plus/` and `targets/android_phone/`.

**Architecture:** Every unported subsystem from `libgame.so` is first verified by targeted Thumb disassembly (`llvm-objdump --triple=thumbv5te-none-linux-androideabi`), implemented cleanly in pure C++17 inside `engine_core/` using fixed-size object pools and original `game_res/` assets, and integrated into RG DS Plus (`HudBottom` + `computeBottomHudHash()`) without breaking Android `IRender2D` parity.

**Tech Stack:** C++17, CMake, zlib, Linux DRM/KMS + NEON + SDL2/SDL2_mixer (`targets/rgds_plus/`), OpenGL ES 2.0 / Android NDK 26 (`targets/android_phone/`), Docker (`inotia3-aarch64`, `inotia3-android`).

**Spec:** `docs/superpowers/specs/2026-12-23-inotia3-libgame-100-cpp-rewrite-design.md`

## Global Constraints
- **100% Original Assets:** Load all UI, icons, sprites, palettes, fonts, and audio directly from `game_res/`. Zero homemade/placeholder replacements.
- **100% `libgame.so` Parity & Zero Guessing:** Disassemble every target symbol before writing code. Tag anything not yet verified as `UNVERIFIED`.
- **Strict File Reading:** Read `README.md`, `PORTING_NOTES.md`, and ONLY the files listed under the active task.
- **No Auto-Compile Gate:** Stop before compiling after every task/batch, present the 6-item Pre-Compile Parity Report (`/inotia3-rgds-porting` Section 6), and wait for explicit user approval to compile.
- **RG DS Plus Hardware Budget:** Stable 60 FPS, RAM safely under 1 GB, zero busy-waits, zero hot-path allocations, event-driven `computeBottomHudHash()` 2nd-screen redraw.
- **Android Compatibility:** Keep `engine_core/` free of SDL/DRM/JNI and keep `IRender2D` implementations (`RgdsRender2D`, `AndroidRender2D`) signature-matched.
- **Context Handoff:** Update `PORTING_NOTES.md` after every task with verified findings, modified files, and remaining `UNVERIFIED` items.

## Review Focus
1. **Layer-0 prop collision entrapment:** Spawning or warping onto/near a Layer-0 `MapFeature` center (`dist < 16`) must still allow moving *away* (only block steps that decrease distance, matching `UTIL_IsBlockedAsBlock`).
2. **Party wipe state lock:** If all active party members hit `0 HP` with no revival items left, `DrawWipeOutPopupGameOver` must cleanly allow returning to Title or loading a save without softlocking input.
3. **Ground loot / tombstone leak on map change:** `MAPITEMSYSTEM` pool must clear dropped loot on map warp while preserving dead mercenary tombstones per `mapId` so mercenaries are revivable.
4. **Shop/Fusion/Item-roll economy corruption & save truncation:** Insufficient gold, full bag, or failed fusion must never deduct gold/items; `SAVE_SaveItem`/`SAVE_LoadItem` must round-trip enchant/option/socket bytes without truncating existing `save%d.dat` blocks.
5. **Boss AI phase-transition softlock:** Multi-phase bosses (`Ceres1/2`, `Kain_1/2`, `SilverDragon`) must cleanly clamp timers/targets and release event locks when defeated.

---

## Target File Map

- **Core / Assets / World:**
  - `engine_core/src/world/collision.hpp/.cpp` — Layer-0 `MapFeature` radius-16 collision check (Task 1)
  - `engine_core/src/world/world_map.hpp/.cpp` — Expose Layer-0 prop positions, weather renderer (Tasks 1, 6)
  - `engine_core/src/assets/sprite_pack.hpp/.cpp` — `GRP_FilterAlpha25/50` LUT helpers, `UI_GetInfoStateSpriteID` slices (Tasks 2, 3)
- **Combat / Boss / Skill:**
  - `engine_core/src/combat/entity.hpp` — `CharState::Dead`, boss phase state, weather/loot hooks (Tasks 4, 11)
  - `engine_core/src/combat/boss_ai.hpp/.cpp` *(new)* — `CHARBOSS_ProcessAIOnCombat` + 23 named boss AI scripts (Tasks 11, 12)
  - `engine_core/src/combat/stats_formula.hpp/.cpp` — `CHAR_GetAttr(0x25)` speed modifier (Task 13)
- **RPG Systems:**
  - `engine_core/src/rpg/ground_loot.hpp/.cpp` *(new)* — Fixed-size `MAPITEMSYSTEM` pool & tombstones (Task 5)
  - `engine_core/src/rpg/shop_mixture.hpp/.cpp` *(new)* — `GAMESTATE_*Store` & `MIXSYSTEM` (Tasks 7, 8)
  - `engine_core/src/rpg/mercenary_manager.hpp/.cpp` *(new)* — `MERCENARYSYSTEM` hire/wait room (Task 9)
  - `engine_core/src/rpg/inventory.hpp/.cpp` & `native_save.cpp` — Item rolls & `SAVE_SaveItem`/`SAVE_LoadItem` (Task 10)
- **Orchestration & Targets:**
  - `engine_core/src/core/game_app.hpp/.cpp` — Integrate all subsystems, WipeOut popup, skill trajectories
  - `targets/rgds_plus/src/main_rgds.cpp`, `native_hud_adapter.cpp`, `hud_bottom.hpp/.cpp` — 2nd-screen sync for Shop/Mix/Mercenary/WipeOut
  - `engine_core/tests/native_check.cpp` — Focused parity check assertions per phase

---

## Phase RE-1 — Quick 1:1 Parity (Already Disassembled)

### Task 1: Layer-0 `MapFeature` Solid Collision (`CHAR_IsBlockedFromMapFeature`)

**Files:**
- Modify: `engine_core/src/world/collision.hpp`, `engine_core/src/world/collision.cpp`
- Modify: `engine_core/src/world/world_map.hpp`, `engine_core/src/world/world_map.cpp`
- Modify: `engine_core/tests/native_check.cpp`

**Interfaces:**
- Consumes: `MapData::mapFeatures[0]` from `world_map.hpp`
- Produces: `bool CollisionGrid::isBlockedByMapFeature(Vec2 from, Vec2 to) const;`

- [ ] **Step 1:** Bind `const std::vector<MapFeaturePlacement>* layer0Features_` in `CollisionGrid::bindMap(const MapData*)`.
- [ ] **Step 2:** Implement `isBlockedByMapFeature(Vec2 from, Vec2 to) const` matching `CHAR_IsBlockedFromMapFeature @ 0x075118` + `UTIL_IsBlockedAsBlock @ 0x0b1efa` (`dist < 16.0f` only when step moves closer to `(fx, fy)`).
- [ ] **Step 3:** Invoke `isBlockedByMapFeature` inside `CollisionGrid::moveWithSlide()` while keeping existing footbox collision intact.
- [ ] **Step 4:** Add a single check in `native_check.cpp` proving moving *toward* a Layer-0 prop within 16 px blocks while moving *away* succeeds.
- [ ] **Step 5:** Update `PORTING_NOTES.md`, present Pre-Compile Parity Report, wait for compile approval.

---

### Task 2: Original Overhead Quest Icons (`UI_GetInfoStateSpriteID`) & Target Ring

**Files:**
- Modify: `engine_core/src/core/game_app.cpp`
- Modify: `engine_core/src/assets/sprite_pack.hpp`, `engine_core/src/assets/sprite_pack.cpp`

**Interfaces:**
- Consumes: `cachedNpcQuestBadge_` in `game_app.hpp`
- Produces: `int SpritePack::infoStateSpriteId(uint8_t infoState)` returning `72, 70, 73, 71` for states `2, 3, 4, 5` (`-1` otherwise)

- [ ] **Step 1:** Add `SpritePack::infoStateSpriteId()` matching `@ 0x0a76c8` / table `@ 0x11fd20` (`[72, 70, 73, 71]`).
- [ ] **Step 2:** Replace the `drawRect` + bitmap `!`/`?` glyph draw in `GameApp::render()` with original `i_ui` sprite chunks `[72, 70, 73, 71]`.
- [ ] **Step 3:** Replace the primitive `drawBorder` target ring under `lockedTargetMonsterId_` with the original `i_ui` focus/target sprite (verify chunk ID from `libgame.so` before editing; otherwise keep tagged `UNVERIFIED`).
- [ ] **Step 4:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report.

---

### Task 3: Exact `GRP_MakeFilter` / `GRP_FilterAlpha25/50` Shadow LUT Blending

**Files:**
- Modify: `engine_core/src/assets/sprite_pack.hpp`, `engine_core/src/assets/sprite_pack.cpp`
- Modify: `engine_core/src/world/world_map.cpp`

**Interfaces:**
- Consumes: `RawSpritePack` decoded RGB565 pixels
- Produces: `uint8_t filterAlpha25(uint8_t dst, uint8_t src);`, `uint8_t filterAlpha50(uint8_t dst, uint8_t src);`

- [ ] **Step 1:** Implement `filterAlpha25` (`(dst * 192 + src * 64) >> 8`) and `filterAlpha50` (`(dst + src) >> 1`) matching `@ 0x06bce2` and `@ 0x06bcf0`.
- [ ] **Step 2:** Apply the exact shadow filter pass to `shadowTiles1`, `shadowTiles2`, and `mapFeatures[1..2]` during `WorldMap::bakeStaticGround()`.
- [ ] **Step 3:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report.

---

### Task 4: Real `CharState::Dead` & Party Wipe / Game Over Popup (`DrawWipeOutPopup*`)

**Files:**
- Modify: `engine_core/src/core/engine_types.hpp`, `engine_core/src/core/game_app.hpp`, `engine_core/src/core/game_app.cpp`
- Modify: `engine_core/tests/native_check.cpp`

**Interfaces:**
- Consumes: `DrawWipeOutPopupGameOver @ 0x0663b0`, `DrawWipeOutPopupResurrection @ 0x066480`, `WIPEOUT_GoToTheWipeOut @ 0x066ac8`
- Produces: `bool GameApp::isPartyWiped() const;`, `void GameApp::handleWipeOutAction(bool useReviveItem);`

- [ ] **Step 1:** Disassemble `DrawWipeOutPopupResurrection @ 0x066480` and `WIPEOUT_GoToTheWipeOut @ 0x066ac8` to confirm exact button layout, revival item ID, and town-respawn map ID.
- [ ] **Step 2:** Replace the `target->hp = maxHp / 2` auto-revive placeholder in `GameApp::tick()` with `target->alive = false; target->state = CharState::Dead;`.
- [ ] **Step 3:** Render the WipeOut / Resurrection popup using original `UI1`/`UI2` frames + `MEMORYTEXT` strings when all active party members are dead; support `useReviveItem` or return to Title cleanly.
- [ ] **Step 4:** Add a wipe-out state transition check to `native_check.cpp` proving no softlock when revival item count is 0.
- [ ] **Step 5:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report.

---

## Phase RE-2 — Ground Loot & Weather

### Task 5: Ground Loot Drops, Pickup Messages & Dead Mercenary Tombstones (`MAPITEMSYSTEM_*`)

**Files:**
- Create: `engine_core/src/rpg/ground_loot.hpp`, `engine_core/src/rpg/ground_loot.cpp`
- Modify: `engine_core/CMakeLists.txt`, `engine_core/src/core/game_app.hpp`, `engine_core/src/core/game_app.cpp`

**Interfaces:**
- Consumes: `MAPITEMSYSTEM_Add @ 0x093b68`, `CreateItem @ 0x093bc8`, `MakeMsg @ 0x093fd0`, `AddDeadMercenary @ 0x093e88`
- Produces: Fixed-size pool `GroundLootSystem` (`spawnDrop`, `tryPickupNearest`, `clearMapDrops`, `addDeadMercenary`, `findDeadMercenary`, `renderDrops`)

- [ ] **Step 1:** Disassemble `MAPITEMSYSTEM_Add`, `MAPITEMSYSTEM_CreateItem`, and `MAPITEMSYSTEM_MakeMsg` for exact pool size, lifetime, and pickup radius.
- [ ] **Step 2:** Implement zero-alloc fixed-size `GroundLootSystem` in `engine_core/src/rpg/ground_loot.hpp/.cpp` and register in `engine_core/CMakeLists.txt`.
- [ ] **Step 3:** Wire monster kills in `GameApp::dealDamageToMonster()` to spawn visible ground drops instead of silent auto-add; clear transient drops on map warp while preserving dead mercenary tombstones per `mapId`.
- [ ] **Step 4:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report.

---

### Task 6: Weather Particle Renderer (`WEATHERSYSTEM_*`)

**Files:**
- Modify: `engine_core/src/world/world_map.hpp`, `engine_core/src/world/world_map.cpp`
- Modify: `engine_core/src/core/game_app.cpp`

**Interfaces:**
- Consumes: `MapData::mapWeathers` (`entryType == 5`), `WEATHERSYSTEM_Add @ 0x0938a8`, `Process @ 0x093978`, `Draw @ 0x0938d8`
- Produces: Fixed-size weather particle pool (`<= 64` particles) updated in `WorldMap::updateWeather(float dt)` and drawn in `WorldMap::renderWeather(IRender2D&, const ViewportConfig&)`

- [ ] **Step 1:** Disassemble `WEATHERSYSTEM_Add`, `Process`, and `Draw` to verify weather type codes and particle velocities.
- [ ] **Step 2:** Implement fixed-size weather particle update/render with zero per-frame allocations.
- [ ] **Step 3:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report.

---

## Phase RE-3 — Shop, Fusion, Mercenary & Item Rolls

### Task 7: NPC Shop UI & Pricing (`GAMESTATE_*Store`)

**Files:**
- Create: `engine_core/src/rpg/shop_mixture.hpp`, `engine_core/src/rpg/shop_mixture.cpp`
- Modify: `engine_core/CMakeLists.txt`, `engine_core/src/core/game_app.hpp`, `engine_core/src/core/game_app.cpp`
- Modify: `targets/rgds_plus/src/hud_bottom.hpp/.cpp` (2nd-screen sync)

**Interfaces:**
- Consumes: `GAMESTATE_EnterStore @ 0x06581c`, `DrawStore @ 0x065bcc`, `EffectStore @ 0x065e18`
- Produces: `ShopSession` (`open`, `close`, `buySelected`, `sellBagIndex`, `isOpen`)

- [ ] **Step 1:** Disassemble `GAMESTATE_EnterStore` and `GAMESTATE_EffectStore` to verify exact buy/sell price formulas and NPC store table mapping.
- [ ] **Step 2:** Implement `ShopSession` rejecting buys on insufficient gold/full bag and sells on unsellable quest items without mutating state.
- [ ] **Step 3:** Render Shop UI using original `UI1`/`UI2`/`Item1`/`Item2` sheets on 1st screen and sync `computeBottomHudHash()`.
- [ ] **Step 4:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report.

---

### Task 8: Fusion Machine & Recipe Book (`MIXSYSTEM_*`)

**Files:**
- Modify: `engine_core/src/rpg/shop_mixture.hpp`, `engine_core/src/rpg/shop_mixture.cpp`
- Modify: `engine_core/src/core/game_app.cpp`

**Interfaces:**
- Consumes: `MIXSYSTEM_MakeRecipeList @ 0x0953c8`, `UseStuff @ 0x095ca8`, `MakeItem @ 0x095c70`, `MakeSepcialItem @ 0x095d7c`
- Produces: `MixtureSession` (`open`, `selectRecipe`, `canCraft`, `craft`)

- [ ] **Step 1:** Disassemble `MIXSYSTEM_MakeItem`, `UseStuff`, and `GetStuffItem` to confirm exact ingredient tables and failure/success behavior.
- [ ] **Step 2:** Implement atomic craft check (verify all ingredients + free bag slot before consuming).
- [ ] **Step 3:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report.

---

### Task 9: Mercenary Souls, Recruitment & Reserve Wait Room (`MERCENARYSYSTEM_*`)

**Files:**
- Create: `engine_core/src/rpg/mercenary_manager.hpp`, `engine_core/src/rpg/mercenary_manager.cpp`
- Modify: `engine_core/CMakeLists.txt`, `engine_core/src/core/game_app.hpp`, `engine_core/src/core/game_app.cpp`

**Interfaces:**
- Consumes: `MERCENARYSYSTEM_MakeNewbie @ 0x094a58`, `JoinNewbie @ 0x09497c`, `ProduceCharacter @ 0x094de4`, `UseItem @ 0x094f50`
- Produces: `MercenaryManager` (`reserveSlots`, `isWaitRoomFull`, `recruitFromSoul`, `swapWithParty`)

- [ ] **Step 1:** Disassemble `MERCENARYSYSTEM_MakeNewbie` and `ProduceCharacter` to confirm 12-byte slot flags and stat/class roll rules.
- [ ] **Step 2:** Implement `MercenaryManager` synced with Pause Menu Tab 3 (`Party`) and 2nd-screen roster.
- [ ] **Step 3:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report.

---

### Task 10: Item Rarity, Enchant/Socket/Chaos/Ether Rolls & Legacy `SAVE_SaveItem`/`SAVE_LoadItem`

**Files:**
- Modify: `engine_core/src/rpg/inventory.hpp`, `engine_core/src/rpg/inventory.cpp`
- Modify: `engine_core/src/rpg/native_save.cpp`
- Modify: `engine_core/tests/native_check.cpp`

**Interfaces:**
- Consumes: `ITEMSYSTEM_CreateItem @ 0x08f234`, `MakeOptionEx @ 0x08dc14`, `EnchantItem @ 0x08e3dc`, `MakeChaos @ 0x08e578`, `SAVE_SaveItem @ 0x09d190`, `SAVE_LoadItem @ 0x09d380`
- Produces: `ItemInstance` roll/enchant/option serialization compatible with `save%d.dat`

- [ ] **Step 1:** Disassemble `SAVE_SaveItem` (98 B) and `SAVE_LoadItem` (176 B) for exact byte layout.
- [ ] **Step 2:** Extend `native_save.cpp` so item options/enchants/sockets round-trip cleanly without truncating existing `save%d.dat` blocks.
- [ ] **Step 3:** Implement `ITEMSYSTEM_MakeOptionEx` and `EnchantItem` rolls in `inventory.cpp`.
- [ ] **Step 4:** Add a single round-trip assertion in `native_check.cpp`, update `PORTING_NOTES.md`, present Pre-Compile Parity Report.

---

## Phase RE-4 — Boss AI, Multi-Part Boss Draw & Skill Trajectories

### Task 11: Multi-Part Boss Renderer & Combat AI Dispatcher

**Files:**
- Create: `engine_core/src/combat/boss_ai.hpp`, `engine_core/src/combat/boss_ai.cpp`
- Modify: `engine_core/CMakeLists.txt`, `engine_core/src/core/game_app.cpp`

**Interfaces:**
- Consumes: `CHARBOSS_DrawEx @ 0x080c98`, `CHARBOSS_DrawInternalDarkness @ 0x08007c`, `CHARBOSS_ProcessAIOnCombat @ 0x08116c`
- Produces: `bool BossAi::tick(Entity& boss, float dt, BossContext& ctx);`

- [ ] **Step 1:** Disassemble `CHARBOSS_ProcessAIOnCombat @ 0x08116c` and `CHARBOSS_DrawEx @ 0x080c98`.
- [ ] **Step 2:** Implement `BossAi::tick` dispatch and multi-part boss rendering (`displayType == 5`) inside `GameApp::render()`.
- [ ] **Step 3:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report.

---

### Task 12: 23 Named Boss AI Scripts (`CHARBOSS_ProcessAIFor*`)

**Files:**
- Modify: `engine_core/src/combat/boss_ai.cpp`

**Interfaces:**
- Consumes: All 23 `CHARBOSS_ProcessAIFor*` addresses listed in Spec Section 5.3
- Produces: Dedicated handler per boss ID (`AdelaSnake`, `Brugal`, `Ceres1/2`, `Dakon`, `DarkDevil`, `DrolenKing`, `EvilSpirit`, `Judar`, `Judehka`, `Kain_1/2`, `Kenzin`, `Khadis`, `Kilghern`, `Krull`, `Lachriel`, `Medusa`, `Milline`, `Necromencer`, `Phrysia`, `Satan`, `SilverDragon`)

- [ ] **Step 1:** Batch-disassemble and implement in 3 manageable groups (Act 1–2 early bosses -> mid-game bosses -> late-game/final bosses including `DarkDevil @ 0x081c74` and `SilverDragon @ 0x083230`).
- [ ] **Step 2:** Ensure phase transitions clamp timers and never strand event flags on death.
- [ ] **Step 3:** Update `PORTING_NOTES.md` and present Pre-Compile Parity Report after each group.

---

### Task 13: Special Skill Trajectories & `CHAR_GetAttr(0x25)` Speed Modifiers

**Files:**
- Modify: `engine_core/src/combat/stats_formula.hpp`, `engine_core/src/combat/stats_formula.cpp`
- Modify: `engine_core/src/core/game_app.cpp`

**Interfaces:**
- Consumes: `CHAR_ProcessMultiShot @ 0x07a758`, `CHAR_ProcessArrowRain @ 0x07ec1c`, `CHAR_ProcessCrazyRush @ 0x07edac`, `CHAR_GetAttr @ 0x078030`
- Produces: `float computeMoveSpeedPct(const Entity& e, const GameDatabase& db);` + native multi-shot, arrow-rain, and crazy-rush behaviors

- [ ] **Step 1:** Disassemble `CHAR_ProcessMultiShot`, `ArrowRain`, `CrazyRush`, and `CHAR_GetAttr` case `0x25`.
- [ ] **Step 2:** Integrate speed modifier into hero/ally/monster movement and wire the 3 special trajectories into the fixed-size `projectilePool_`.
- [ ] **Step 3:** Update `PORTING_NOTES.md` and present final Pre-Compile Parity Report.
