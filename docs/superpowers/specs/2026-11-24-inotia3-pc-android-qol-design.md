# Inotia 3: Children of Carnia - PC (TypeScript) & Android Clean-Room Port + QoL Remaster Design Spec

## 1. Intent and Scope
This specification defines a clean-room TypeScript engine reimplementation of **Inotia 3: Children of Carnia** (based on Android v1.4.5 binary analysis of `com.com2us.inotia3.normal.freefull.google.global.android.common`) targeting both **PC (Windows/macOS/Linux via Electron)** and **Android (via Capacitor)**.

The project delivers **both experiences in a single runtime** with a live toggleable edition preset:
- **Classic Mode (`classic`)**: Faithful 1:1 gameplay cadence, 480x320 virtual viewport, 4-slot action/skill hotbar, manual loot pickup, manual saves, and 1x combat speed.
- **QoL Remaster Mode (`qol`)**: Widescreen 640x360 virtual viewport, 8-slot hotbar, toggleable auto-loot sweep, sprint multiplier, auto-save on portal transition, 2x combat speed toggle, minimap radar flags, and keyboard/gamepad/modern touch ergonomics.

## 2. Clean-Room and Ethical Boundaries
- Raw decompiled artifacts (`apktool/`, `resources/`, `sources/`) are strictly read-only reverse-engineering references and are excluded from version control.
- Legacy Com2uS subsystems are **intentionally omitted** and never ported:
  - DRM and integrity checks (`WrapperProtection`, `DRMActivity`, `EncryptDataV2`)
  - Legacy In-App Billing (`LBilling`, `InApp`, Google Play / Com2uS Lebi stores)
  - Social/Network/Push/Ad SDKs (`peppermint` Com2uS Hub, `MoPub`, `Tapjoy`, `MillennialMedia`, `Facebook`)
  - Device fingerprinting (`UDID`/IMEI/MAC collection in `WrapperJinterface`)
- All gameplay operates 100% offline using locally extracted or directly decoded `game_res` assets.

## 3. Reverse-Engineered Native Engine Architecture (`libgame.so`)
`libgame.so` (1.36 MB ARM32 ELF, unstripped with 5,962 functions and 1,748 global objects) uses Com2uS Clet/SGL:

| Native Subsystem | Symbol Count | Clean-Room TypeScript Package |
|---|---:|---|
| `CSOGL_*`, `SGL_*`, `GRP_*`, `GRPX_*` | 277 | Phase 2 Renderer (`@inotia3/renderer`) |
| `SPR_*`, `SNASYS_*` | 63 | `@inotia3/formats` (`snasys.ts`) + Phase 2 Palette Shader |
| `EXCELDATA_*`, `DESC_*` | 38 | `@inotia3/formats` (`excelData.ts`, `memoryText.ts`) |
| `MAP_*` | 108 | `@inotia3/formats` (`map.ts`) + `@inotia3/engine` (`world.ts`) |
| `EVTSYSTEM_*`, `QUESTSYSTEM_*` | 99 | `@inotia3/engine` (`scripting.ts`) |
| `CHAR_*`, `CHARBOSS_*`, `CHARSYSTEM_*`, `PARTY_*` | 462 | `@inotia3/engine` (`combat.ts`, `classes.ts`) |
| `ITEMSYSTEM_*`, `ITEM_*`, `INVEN_*`, `MIXSYSTEM_*` | 166 | `@inotia3/engine` (`inventory.ts`) |
| `GAMESTATE_*`, `STATEMAINMENU_*`, `TouchUIView_*`, `VP_*` | 383 | Phase 2 Dual Classic/QoL UI + Shell Input Mappers |
| `SOUNDSYSTEM_*`, `SAVE_*`, `APPINFO_*`, `Config_*` | 169 | `@inotia3/engine` (`save.ts`, `config.ts`) + Phase 2 WebAudio |

## 4. Verified Asset Formats (`game_res/`, 464 Files)
All files carry a dummy `.jpg` suffix (`WrapperData.RES_NAME_APPEND`) to bypass legacy Android `aapt` compression limits:
1. **C2S Container & LZMA1 Wrapper**:
   - Standard `.dat.jpg` / `.pngi.jpg` (244 files): 15-byte header `[0x01, 0x00, 5B LZMA props, u32_le uncompressedSize, 4B uninitialized stack bytes]`, followed by LZMA1 bitstream. Zeroing bytes 11..14 produces a valid 13-byte `LZMA_ALONE` header.
   - `map.dat.jpg`: 8-byte prefix `[u32_le sizePlus9, u32_le 0]` before a standard 15-byte C2S-LZMA stream.
   - Uncompressed C2S wrapper (e.g. `portrait7.pngi.jpg`): `buf[0] === 0x00 && buf[1] !== 0x5d`, raw payload starts at offset 1.
   - Raw files: 180 `.ogg.jpg` (Ogg Vorbis), 36 `.png.jpg` (PNG), `font.fnt.jpg`, `i_imgfont.dat.jpg`.
2. **`.pngi` Sub-Image Atlas**: `u32_le count`, `u16_le stride (12)`, followed by `count` records of `int16_le[6]` `(srcX, srcY, width, height, anchorX, anchorY)`.
3. **`memorytext*.dat` Localization Packs (7 languages)**: `u32_le count` (18,251 in English), `count` absolute `u24_le` byte offsets, and null-terminated string pool.
4. **`game.dat` Relational Database**: `u16_le tableCount` (88), `(tableCount + 1)` relative `u24_le` offsets, where each table starts with `u32_le rowCount` and `u16_le rowStride`.
5. **`i_*.dat` SNASYS Packs (13 packs)**: `u32_le totalRecords`, `u16_le[6]` `[nSprites, nPalettes, nFrames, nAnimations, nCostumes, nExtra]`, `(totalRecords + 1)` `u24_le` offsets where bit 23 (`0x800000`) flags a nested 14-byte C2S-LZMA compressed record. Sprites store RGB565 embedded palettes (or external palette index for types `0x03`/`0x83`), row-aligned MSB-first indexed pixels (1/2/4/8 bpp), and `0x2484` RGB565 transparency colorkey when `type & 0x80`.
6. **`m1..m213.dat` & `map.dat` Tilemaps**: `[b0, b1, width, height]`, `width * height` `u16_be` base tiles (bit 15 marks blocked/unwalkable tiles, bits 0..11 hold tile ID), 14-byte layer header, sparse tile/shadow/top layers, and trailing 6-byte portal/NPC trigger records.

## 5. Phased Delivery Plan
- **Phase 1 (Current)**: Design Spec, Implementation Plan, `@inotia3/formats` binary parsers, `@inotia3/re-cli` 464-asset extractor, `@inotia3/engine` dual-mode (`classic` + `qol`) headless RPG core, and non-UI PC Electron + Android Capacitor shell configs/adapters.
- **Phase 2 (Gated on `antislop` Mode Selection)**: WebGL2/PixiJS renderer with custom RGB565 palette shader, Classic & QoL HUD/Menus, WebAudio BGM/SFX player, PC Keyboard/Gamepad bindings, Android Virtual Pad UI, and RE Asset Inspector.
