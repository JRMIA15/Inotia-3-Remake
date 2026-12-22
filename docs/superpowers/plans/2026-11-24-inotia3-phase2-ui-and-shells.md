# Inotia 3 Phase 2 Implementation Plan

> **For agentic workers:** Mode `antislop: during` is active. Apply all R-01 to R-40 rules while authoring UI, CSS, and TypeScript. Zero em-dashes, zero emojis, zero dead controls, explicit Loading/Empty/Error states, and live browser click-through verification.

**Goal:** Deliver the playable 2D Canvas RPG client (Classic 1:1 + QoL Remaster), built-in RE Asset Inspector, WebAudio audio controller, and integrated PC Electron + Android Capacitor builds.

**Architecture:** Fix `SNASYS` frame/animation byte offsets in `@inotia3/formats`, export browser-ready runtime tileset/sprite atlases in `@inotia3/re-cli`, build `@inotia3/web-client` with Vite + Canvas2D + accessible modals, and connect `apps/pc-electron` and `apps/android-capacitor` to `apps/web-client/dist`.

**Tech Stack:** TypeScript 5+, Vite, HTML5 Canvas2D (`imageSmoothingEnabled = false`), WebAudio/HTMLAudio, Electron IPC, Capacitor 6 config, Vitest.

**Spec & Design:** `docs/superpowers/specs/2026-11-24-inotia3-pc-android-qol-design.md`, `DESIGN.md`

---

### Task 1: Design Direction & Plan
- [x] Create `DESIGN.md` and Phase 2 Plan.

### Task 2: `SNASYS` Frame/Anim Offset Fix & Runtime Atlases
- [ ] Update `parseFrameRecord` and `parseAnimationRecord` in `packages/formats/src/snasys.ts` and verify in `formats.test.ts`.
- [ ] Update `packages/re-cli/src/index.ts` to emit 20 `extracted/runtime/tilesets/pal_*.png` sheets and 5 `extracted/runtime/sprites/<pack>.png` + `.json` atlases.
- [ ] Re-run `npm run extract` and `vitest run packages/formats`.

### Task 3: `@inotia3/web-client` Playable Client & RE Asset Inspector
- [ ] Configure `apps/web-client/package.json`, `tsconfig.json`, and `vite.config.ts` (dev middleware for `/extracted/` + build bundle copy).
- [ ] Author `index.html`, `src/styles/tokens.css`, `src/styles/app.css` following `DESIGN.md` and `antislop` rules.
- [ ] Build `src/renderer/canvasRenderer.ts`, `src/audio/soundController.ts`, `src/storage/browserSaveAdapter.ts`.
- [ ] Build `src/ui/gameView.ts` (Classic/QoL live switch, keyboard + mouse + Virtual Pad, Tas & Mixture modal, Quest & Portrait Dialogue modal, Save/Load modal) and `src/ui/inspectorView.ts` (Map Explorer, SNASYS Animation Previewer, 18,251-string & 88-table search).
- [ ] Write `apps/web-client/test/clientLogic.test.ts`.

### Task 4: Electron PC & Capacitor Android Integration
- [ ] Add `apps/pc-electron/src/main.ts` and `preload.ts` wiring `FsSaveStorageAdapter` over IPC.
- [ ] Update `apps/android-capacitor/capacitor.config.ts` `webDir` to `../web-client/dist`.
- [ ] Update root `package.json` and `tsconfig.json`.

### Task 5: Build, Live Browser Verification & Delivery Gate
- [ ] Run `npm run typecheck`, `npm test`, and `npm run build`.
- [ ] Serve `apps/web-client` and execute element-by-element browser click-through across desktop and mobile breakpoints via the `browser` subagent.
- [ ] Run em-dash, emoji, and contrast audit, update `task.md`, and emit the full 4-block Delivery Gate report.
