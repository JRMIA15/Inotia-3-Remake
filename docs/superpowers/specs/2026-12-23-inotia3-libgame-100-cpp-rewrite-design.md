# Inotia 3: Children of Carnia — `libgame.so` 100% C++17 Rewrite Master Design & RE Benchmark

> **Status:** Master Reference Specification (Active Benchmark)  
> **Date:** 2026-12-23  
> **Purpose:** Single source of truth for completing the 100% cleanroom C++17 rewrite of `libgame.so` with zero runtime dependency on the legacy ARMv5 binary.

---

## 1. Document Metadata & Provenance

| Field | Value |
| :--- | :--- |
| **Target Binary (Copy A)** | `apktool/lib/armeabi/libgame.so` |
| **Target Binary (Copy B)** | `targets/rgds_plus_port_old_libary/inotia3/hle/libgame.so` |
| **SHA-256 (Both Identical)** | `ef0683a28c61c18e6c6a857a024ab915f321022926b56c0604b980e444ea19c5` |
| **File Size** | `1,359,908` bytes |
| **Architecture / Format** | ELF32, `EM_ARM = 40`, ARMv5/Thumb soft-float EABI (`armeabi`), **unstripped** |
| **`.dynsym` Inventory** | `7,896` total (`182` imports, `5,962` exported functions, `1,751` exported objects) |
| **Evidence Method** | **Local static disassembly** via Android NDK 26 `llvm-objdump --triple=thumbv5te-none-linux-androideabi` + Python ELF32 `.dynsym`/phdr parser *(REA MCP server, `rea` CLI, Node/npx, and Ghidra are not installed in this environment, so findings are local static disassembly evidence rather than REA MCP Evidence IDs).* |

---

## 2. 100% Parity Separation Contract

Every change against this specification must strictly separate **what stays 100% original** from **what is modernized or discarded**:

### 2.1 Must Be 100% Identical to Original
- **Original Game Assets (`game_res/`):** All sprites (`i_character`, `i_npc`, `i_monster0..4`, `i_effect`, `i_ui`), tiles (`i_tile`, `i_mapfeature`), palettes (`CHARACTERCOSTUMEPALETTEBASE`, `MAPCOLORBASE`), UI sheets (`MainMenu`, `Title`, `UI`, `UI1`, `UI2`, `UI3`, `Quest`, `Item1`, `Item2`, `skillicon`, `portrait0..8`), fonts, and audio (`*.ogg.jpg`). Zero homemade/placeholder replacements.
- **Original Engine Logic (`libgame.so`):** State machines, `EVTSYSTEM_Process` opcodes, map parsing/layering/anchors/y-sorting, Layer-0 prop collision, NPC visibility/quest badges, combat formulas, boss AI (`CHARBOSS_*`), party AI (`PARTY_*`), ground loot (`MAPITEMSYSTEM_*`), weather (`WEATHERSYSTEM_*`), shop/fusion/mercenary systems, and binary `save%d.dat` compatibility.
- **Zero Guessing Policy:** Any constant, struct offset, or formula not verified from `libgame.so` disassembly or original binary tables must be explicitly tagged `UNVERIFIED`.

### 2.2 Modernized or Discarded Legacy Layers
- **Replaced by Modern C++17 Runtime:** `CS_*`, `CSOGL_*`, `GRP_*`/`GRPX_*` low-level software rasterizer, `MEM_*`, `FILE_*`, `C++:ResourceManager`, `C++:File`, `C++:SecureVariable`, `SOUNDSYSTEM_*` -> replaced by `engine_core/` + SDL2/DRM/KMS NEON (`targets/rgds_plus/`) and OpenGL ES 2.0 (`targets/android_phone/`).
- **Discarded Legacy Mobile/Online Dependencies:** `png_*` (replaced by `png_decoder.cpp`/zlib), `json_*`, `Flurry_*`, `AUTH_*`, `NET_*`, `NW_*`, `NM_*`, `SystemMenuAdventureShop_*`, `jVibrate`/`CS_mdaVibrator` JNI bounce, and dead mobile touch overlays.

---

## 3. Full Subsystem Parity Matrix

| Phase | Subsystem (`libgame.so`) | Symbol Count / Range | Current Status in `engine_core/` |
| :--- | :--- | :--- | :--- |
| **Done (~85–100%)** | `LZMA_*`, `EXCELDATA_*`, `MAP_*` (6-pass + portals), `SNASYS_*` (`SNAANI`/`SNAFRAME` + 1/2/4/8-BPP + palettes + additive), `EVTSYSTEM_*` (`flags & 0x04` repeatable blockers), `QUESTSYSTEM_*` (`QUESTLINKBASE` + repeatable), core `CHAR_*` / `STATUSBASE` / `MONDATABASE` / `ACTDATABASE`, Title / 6-Role Select / 6-Tab Pause Menu, Unified Bubble Dialog, `I3NS` v2 + encrypted `save%d.dat` | ~1,400+ core funcs | Implemented & verified (`inotia3_native_check` **5/5 PASS**, RG DS+ `inotia3_rgds.aarch64` **2.6M** built) |
| **Phase RE-1** | `CHAR_IsBlockedFromMapFeature`, `UTIL_IsBlockedAsBlock`, `UI_GetInfoStateSpriteID`, `GRP_MakeFilter`, `GRP_FilterAlpha25/50`, `DrawWipeOutPopup*`, `WIPEOUT_GoToTheWipeOut` | 6+ core funcs (**already disassembled**) | Still placeholder / `UNVERIFIED` in `collision.cpp`, `world_map.cpp`, `game_app.cpp` |
| **Phase RE-2** | `MAPITEMSYSTEM_*` (ground loot, pickup messages, dead mercenary tombstones), `WEATHERSYSTEM_*` (rain/snow/fog particles) | 26 funcs (`0x093808..0x09413c`) | Pending disassembly & C++ rewrite |
| **Phase RE-3** | `GAMESTATE_*Store` (NPC shop), `MIXSYSTEM_*` (fusion/recipe book), `MERCENARYSYSTEM_*` (hire/wait room/souls), `ITEMSYSTEM_*` (rarity/enchant/gem/chaos/ether), `SAVE_SaveItem`/`SAVE_LoadItem` | 133+ funcs (`0x0653d0..0x065eec`, `0x08d482..0x08faa0`, `0x0945dc..0x095db0`, `0x09d190..0x09d430`) | Pending disassembly & C++ rewrite |
| **Phase RE-4** | `CHARBOSS_*` (multi-part `CHARBOSS_DrawEx`, `CHARBOSS_ProcessAIOnCombat`, 23 named boss AI scripts), special skill trajectories (`MultiShot`, `ArrowRain`, `CrazyRush`), `CHAR_GetAttr(0x25)` | 87+ funcs (`0x074190..0x0787e2`, `0x07a758..0x07edac`, `0x08007c..0x083534`) | Pending disassembly & C++ rewrite |

---

## 4. Verified Disassembled Specifications (Observed — Ready for C++ Porting)

All entries below were observed directly from `llvm-objdump` disassembly of `libgame.so` (SHA-256 `ef0683a2...`).

### 4.1 Layer-0 `MapFeature` Solid Collision
- **Symbols:**
  - `CHAR_IsBlockedFromMapFeature @ 0x075118` (86 B)
  - `UTIL_IsBlockedAsBlock @ 0x0b1efa` (368 B)
- **Observed Behavior:**
  - Does **NOT** read a bounding box table from `MAPFEATUREINFOBASE`.
  - Reads entity start/target coordinates as `int16_t` at `[r0 + 2]` (`x`) and `[r0 + 4]` (`y`).
  - Iterates **only Layer 0**: `MAPFEATURESYSTEM_GetBeginMapfeature(0)` to `MAPFEATURESYSTEM_GetEndMapfeature(0)` with **12-byte stride** (`0x0c`), reading `fx = int16_t[entry + 0]` and `fy = int16_t[entry + 2]`.
  - Calls `UTIL_IsBlockedAsBlock(sx, sy, tx, ty, fx, fy, 16)` (`r3 = 0x10` radius). Returns `1` (blocked) when moving closer to `(fx, fy)` while `MATH_GetDistance < 16`.
  - Note: must guard against spawning entities inside a prop radius to prevent entrapment.

### 4.2 Overhead NPC Quest Indicator Sprites
- **Symbols:**
  - `UI_GetInfoStateSpriteID @ 0x0a76c8` (24 B)
  - Lookup table in `.rodata @ 0x11fd20` (4 signed bytes)
- **Observed Behavior:**
  - `infoState - 2` compared unsigned against `3` (`infoState` in `{2, 3, 4, 5}`):
    - `infoState == 2` -> sprite ID **`72`** (`0x48`)
    - `infoState == 3` -> sprite ID **`70`** (`0x46`)
    - `infoState == 4` -> sprite ID **`73`** (`0x49`)
    - `infoState == 5` -> sprite ID **`71`** (`0x47`)
    - Any other value -> returns **`-1`**.
  - Replaces the temporary `drawRect` + ASCII `!`/`?` badge in `GameApp::render()`.

### 4.3 Exact Shadow / Filter LUT Blending
- **Symbols:**
  - `GRP_MakeFilter @ 0x06bf04` (252 B)
  - `GRP_FilterAlpha25 @ 0x06bce2` (14 B)
  - `GRP_FilterAlpha50 @ 0x06bcf0` (8 B)
- **Observed Behavior:**
  - Chains filters across a `32×32` (`1,024 B`) 5-bit channel lookup table (`dst << 3` index).
  - Exact formulas:
    - `GRP_FilterAlpha25(dst, src) = ((dst * 256 - dst * 64) + src * 64) >> 8 = (dst * 192 + src * 64) >> 8`
    - `GRP_FilterAlpha50(dst, src) = ((dst + src) * 128) >> 8 = (dst + src) >> 1`

### 4.4 Party Wipe / Game Over / Resurrection Popup
- **Symbols:**
  - `DrawWipeOutPopupGameOver @ 0x0663b0` (208 B)
  - `DrawWipeOutPopupResurrection @ 0x066480` (316 B)
  - `DrawWipeOutPopup @ 0x0665bc` (116 B)
  - `DrawWipeOutPopupFrame @ 0x0662e0`, `Tag @ 0x066304`, `Title @ 0x066328`
  - `TakePositionWipeOutPopup* @ 0x0661cc..0x066260`
  - `WIPEOUT_GoToTheWipeOut @ 0x066ac8` (24 B)
- **Observed Behavior:**
  - On party wipe, the original game displays a localized popup (`MEMORYTEXT_GetText`) with revival item icon (`ITEM_DrawWithIcon`) and focused action string (`DrawStringFocus`) — **NOT** an automatic 50% HP revive.
  - Current `GameApp::tick()` auto-revive placeholder must be replaced with real `CharState::Dead` + WipeOut popup / resurrection item consumption / return-to-town or Title flow.

---

## 5. Unverified / Pending Disassembly Ledger (Phases RE-2 to RE-4)

Every symbol group below is `UNVERIFIED` until individually disassembled before C++ implementation:

### 5.1 Phase RE-2 — World Loot & Weather (26 funcs)
- **`MAPITEMSYSTEM_*` (`0x093a38..0x09413c`, 19 funcs):** `Create`, `Initialize`, `Unload`, `Destroy`, `AllocateSlot`, `GetOldestSlot`, `CopySlot`, `RemoveSlot`, `DestroySlot`, `Add`, `CreateItem`, `RemoveItem`, `Draw`, `MakeMsg`, `ProcessMsg`, `DrawMsg`, `AddDeadMercenary`, `FindDeadMercenary`, `RemoveDeadMercenary`.
- **`WEATHERSYSTEM_*` (`0x093808..0x093978`, 7 funcs):** `Create`, `Initialize`, `Destroy`, `Add`, `AddEx`, `Process`, `Draw`.

### 5.2 Phase RE-3 — Shop, Fusion, Mercenary & Item Rolls (133+ funcs)
- **`GAMESTATE_*Store` (`0x0653d0..0x065eec`, 9 funcs):** `EnterStore`, `ExitStore`, `DrawStore`, `EffectStore`, `EffectStoreLeft`, `EffectStoreRight`, `SelectButtonStore`, `SetTouchDataStore`, `PressKeyStore`.
- **`MIXSYSTEM_*` (`0x095008..0x095db0`, 27 funcs):** `Create`, `Initialize`, `Destroy`, `AddRecipe`, `MakeRecipeList`, `GetRecipeCount`, `GetFirstRecipeID`, `GetRecipeBookSize`, `OpenBook`, `CloseBook`, `DrawBook`, `DrawRecipe`, `Cursor`, `Cursor_Mixture`, `SelectButton`, `SetTouchData`, `Touch`, `PressKeyBook`, `GetStuffItem`, `GetStuffCount`, `GetResultItemCount`, `MakeStuffSlot`, `UseStuff`, `MakeItem`, `IsSpecialRecipe`, `MakeSepcialItem`, `Close`.
- **`MERCENARYSYSTEM_*` (`0x0945dc..0x094f50`, 22 funcs):** `Create`, `Initialize`, `Destroy`, `Allocate`, `Set`, `SetLocation`, `GetMercenaryNPCCount`, `IsWaitRoomFull`, `AddCharacter`, `GetNextManagerSlotID`, `GetNextManagerSlotIDEx`, `GetPrevManagerSlotID`, `Release`, `JoinNewbie`, `MakeNewbie`, `LoadNewbie`, `SetEventBlockOn`, `SetEventBlockOff`, `IsInMercenaryManager`, `IsBlessed`, `ProduceCharacter`, `UseItem`.
- **`ITEMSYSTEM_*` (key funcs):** `CreateItem @ 0x08f234`, `CreatePerfectItem @ 0x08fa60`, `CreateRecipeItemID @ 0x08d768`, `MakeEquip @ 0x08fa20`, `MakeEquipDetail @ 0x08f7a4`, `MakeFixedItem @ 0x08f620`, `MakeUnique @ 0x08f6a4`, `MakeEther @ 0x08d8f0`, `MakeMisc @ 0x08faa0`, `MakeMoney @ 0x08fa4e`, `MakeRecipe @ 0x08d8cc`, `MakeOption @ 0x08dd98`, `MakeOptionEx @ 0x08dc14`, `EnchantItem @ 0x08e3dc`, `MakeChaos @ 0x08e578`, `MakeSkillBook @ 0x08eb68`, `MakeSkillSealOption @ 0x08eb38`.
- **Legacy Item Serialization:** `SAVE_SaveItem @ 0x09d190` (98 B), `SAVE_LoadItem @ 0x09d380` (176 B).

### 5.3 Phase RE-4 — Boss AI, Multi-Part Boss Draw & Skill Trajectories (87+ funcs)
- **Boss Render & Core AI:** `CHARBOSS_DrawInternalDarkness @ 0x08007c` (288 B), `CHARBOSS_DrawAnimationEx @ 0x080c78` (32 B), `CHARBOSS_DrawEx @ 0x080c98` (898 B), `CHARBOSS_ProcessAIOnCombat @ 0x08116c` (1,264 B).
- **All 23 Named Boss AI Scripts:**
  - `CHARBOSS_ProcessAIForAdelaSnake @ 0x08165c` (100 B)
  - `CHARBOSS_ProcessAIForBrugal @ 0x081788` (128 B)
  - `CHARBOSS_ProcessAIForCeres1 @ 0x081808` (184 B)
  - `CHARBOSS_ProcessAIForCeres2 @ 0x0818c0` (272 B)
  - `CHARBOSS_ProcessAIForDakon @ 0x081aa8` (88 B)
  - `CHARBOSS_ProcessAIForDarkDevil @ 0x081c74` (468 B)
  - `CHARBOSS_ProcessAIForDrolenKing @ 0x081e48` (156 B)
  - `CHARBOSS_ProcessAIForEvilSpirit @ 0x081fc8` (220 B)
  - `CHARBOSS_ProcessAIForJudar @ 0x0820a4` (156 B)
  - `CHARBOSS_ProcessAIForJudehka @ 0x082140` (156 B)
  - `CHARBOSS_ProcessAIForKain_1 @ 0x082314` (244 B)
  - `CHARBOSS_ProcessAIForKain_2 @ 0x082408` (244 B)
  - `CHARBOSS_ProcessAIForKenzin @ 0x0825a8` (88 B)
  - `CHARBOSS_ProcessAIForKhadis @ 0x082600` (156 B)
  - `CHARBOSS_ProcessAIForKilghern @ 0x08269c` (128 B)
  - `CHARBOSS_ProcessAIForKrull @ 0x08271c` (192 B)
  - `CHARBOSS_ProcessAIForLachriel @ 0x08281c` (88 B)
  - `CHARBOSS_ProcessAIForMedusa @ 0x082a50` (188 B)
  - `CHARBOSS_ProcessAIForMilline @ 0x082b0c` (192 B)
  - `CHARBOSS_ProcessAIForNecromencer @ 0x082d1c` (316 B)
  - `CHARBOSS_ProcessAIForPhrysia @ 0x082e58` (156 B)
  - `CHARBOSS_ProcessAIForSatan @ 0x082fe0` (216 B)
  - `CHARBOSS_ProcessAIForSilverDragon @ 0x083230` (772 B)
- **Special Skill Trajectories & Speed Attr:** `CHAR_ProcessMultiShot @ 0x07a758` (252 B), `CHAR_ProcessArrowRain @ 0x07ec1c` (208 B), `CHAR_ProcessCrazyRush @ 0x07edac` (272 B), `CHAR_GetAttr @ 0x078030` (292 B, including attr `0x25` movement speed modifier).

---

## 6. Target C++17 Module Boundaries & Hardware Constraints

- **Anbernic RG DS Plus (`targets/rgds_plus/`):** RK3566 Cortex-A55, Dual 1024×768 panels, **1 GB RAM**, BananaOS 0.8.1 (DRM/KMS + NEON + SDL2/SDL2_mixer).
  - Requirements: Stable 60 FPS, fixed-size pools (zero hot-path `malloc`/`new`), event-driven 2nd-screen redraw via `computeBottomHudHash()`, pixel-only Display scaling (`1.0x` crisp text), two-way 1st/2nd screen sync.
- **Android (`targets/android_phone/`):** `arm64-v8a` GLES 2.0 single-screen with dynamic viewport (`IRender2D::drawTexture(..., bool additive = false)`).
- **Shared Core (`engine_core/`):** Pure C++17 with zero SDL/DRM/JNI dependencies; all gameplay logic, pooling, and serialization live here.
- **Save Compatibility:** `I3NS` v2 (lossless) + encrypted `save%d.dat` (original binary format).
- **Implementation Roadmap:** See [2026-12-23-inotia3-libgame-100-cpp-rewrite.md](../plans/2026-12-23-inotia3-libgame-100-cpp-rewrite.md).
