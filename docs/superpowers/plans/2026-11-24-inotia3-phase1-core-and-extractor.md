# Inotia 3 Phase 1 Implementation Plan

> **For agentic workers:** Follow checkbox (`- [ ]`) tracking. Maintain `antislop-code` hygiene (no em-dashes, no decorative comment banners, concise single-line why-comments).

**Goal:** Build and verify the reverse-engineering binary parsers, 464-asset extractor CLI, dual-mode (`classic` + `qol`) headless RPG engine, and non-UI PC Electron + Android Capacitor shell configurations.

**Architecture:** An npm workspaces TypeScript monorepo separating binary format decoding (`packages/formats`), offline asset extraction (`packages/re-cli`), headless game simulation (`packages/engine`), and platform adapters (`apps/pc-electron`, `apps/android-capacitor`).

**Tech Stack:** TypeScript 5+, Node.js v25, Vitest, tsx, pngjs, Electron (config/FS save adapter), Capacitor (config/touch mapper).

**Spec:** `docs/superpowers/specs/2026-11-24-inotia3-pc-android-qol-design.md`

## Global Constraints
- Read `resources/assets/common/game_res` and `resources/lib/armeabi/libgame.so` as strictly read-only inputs.
- Never modify `apktool/`, `resources/`, or `sources/`.
- Do not build any HTML/CSS UI in Phase 1 (deferred until user resolves `antislop` Two Usage Modes).
- Zero em-dash (`\u2014`) characters in any created files.

## Review Focus
- C2S-LZMA header bytes 11..14 contain uninitialized C stack garbage and must be zeroed when constructing the 64-bit size field.
- SNASYS `i_*.dat` nested compressed records use a 14-byte header (no `0x01` prefix byte) and bit 23 (`0x800000`) masking on `uint24` offsets.
- SNASYS sprite pixels are row-byte-aligned and MSB-first packed (not bit-contiguous across rows).
- `m*.dat` base tiles are big-endian `uint16` while map metadata counts are little-endian `uint16`.
- `SaveStorageAdapter` roundtrips must reject corrupted saves via CRC32 checksum validation without throwing unhandled errors.

---

### Task 1: Design Spec & Plan Documents
- [x] Create `task.md`, Master Design Spec, and Phase 1 Implementation Plan.

### Task 2: Monorepo Initialization
- [ ] Create `.gitignore`, root `package.json`, `tsconfig.base.json`, and `vitest.config.ts`.
- [ ] Install devDependencies (`typescript`, `vitest`, `@types/node`, `tsx`, `pngjs`, `@types/pngjs`).

### Task 3: `@inotia3/formats` Binary Parsers (TDD)
- [ ] Implement pure synchronous TS LZMA1 decoder + `decodeC2sContainer` in `packages/formats/src/c2sContainer.ts`.
- [ ] Implement `pngi.ts`, `memoryText.ts`, `excelData.ts`, `snasys.ts`, `map.ts`, and `index.ts`.
- [ ] Write `formats.test.ts` and `corpus.test.ts` verifying all 464 `game_res` files, 88 tables, 13 SNASYS packs, 7 text packs, and 213 maps.

### Task 4: `@inotia3/re-cli` Asset Extractor
- [ ] Implement `packages/re-cli/src/index.ts` exporting OGG audio, PNG textures, PNGI JSON, UTF-8 text packs, 88 `game.dat` tables, 213 maps, SNASYS metadata + decoded sample PNG sheets, and `extracted/manifest.json`.
- [ ] Run `npm run extract` and verify 464 files processed with 0 errors.

### Task 5: `@inotia3/engine` Dual-Mode RPG Core (TDD)
- [ ] Implement `config.ts`, `classes.ts`, `world.ts`, `combat.ts`, `inventory.ts`, `scripting.ts`, `save.ts`, and `index.ts`.
- [ ] Write and run `packages/engine/test/engine.test.ts` against real extracted `m1.json` and `en.json`.

### Task 6: Non-UI Platform Shell Configs
- [ ] Implement `apps/pc-electron` (`mainConfig.ts`, `fsSaveAdapter.ts`, `pcShell.test.ts`).
- [ ] Implement `apps/android-capacitor` (`capacitor.config.ts`, `touchInputMapper.ts`, `androidShell.test.ts`).

### Task 7: Full Workspace Verification & Audit
- [ ] Run `npm run typecheck && npm test` and verify 0 errors.
- [ ] Verify `extracted/manifest.json` and run em-dash / `antislop-code` audit across `docs/`, `packages/`, `apps/`.
