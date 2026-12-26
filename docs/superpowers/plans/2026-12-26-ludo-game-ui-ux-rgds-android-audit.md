# RG DS+ & Android UI Scanning and Improvement Plan (Ludo AI + `game-ui-ux`)

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:executing-plans (Native mode chosen by user) to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Scan every UI screen of *Inotia 3: Children of Carnia* across Anbernic RG DS+ (dual `1024×768`) and Android (`2720×1224` widescreen) using **Ludo AI** (`ludo toolbox` offline + optional Cloud after `ludo login`) and the **`game-ui-ux`** skill, remove remaining legacy paper sprites & dead GPU ornament slots, enforce consistent Carnia Forged-Iron styling & typography (EN + FR), and verify live on Android while keeping RG DS+ uncompiled until explicit approval.

**Architecture:** Use Ludo Toolbox offline (`asset manifest`, `image info`, `image palette`, `image contact`) to inventory UI sprites, verify WCAG/design-token palette alignment, and generate contact sheets for read-only subagent visual audits. Then apply targeted fixes to `targets/rgds_plus/` (`Ornament::Paper` removal + Forged-Iron 2nd screen + text clamp) and `targets/android_phone/` (dead atlas cleanup + findings from the 10-screen live audit).

**Tech Stack:** C++17 (`engine_core`, `targets/rgds_plus` SDL2/DRM, `targets/android_phone` OpenGL ES 2.0/NDK), `@ludoai/cli` `0.5.0`, `https://mcp.ludo.ai/mcp`, `game-ui-ux` skill, `antislop-ui` / `antislop-human` / `antislop-layoutmobile`.

**Spec:** User-approved Round 4 plan + [design-tokens.css](../../artifacts/ui-redesign/mockups/design-tokens.css) + [ui-base.css](../../artifacts/ui-redesign/mockups/ui-base.css) + [SKILL.md](../../.agents/skills/game-ui-ux/SKILL.md).

## Global Constraints
- **100% Original Asset Parity (`inotia3-rgds-porting`):** Gameplay sprites, characters, maps, and icons remain 100% original Inotia 3 assets. Ludo Cloud is strictly optional and limited to secondary chrome ornaments/SFX.
- **No Auto-Compile RG DS+:** NEVER compile or deploy `inotia3_rgds.aarch64` without explicit user approval after delivering the 6-item Pre-Compile Parity Report.
- **Rule 3 Image Hygiene:** Never load bulk PNGs into the main conversation context; delegate screenshot/contact-sheet visual audits to a read-only `research` subagent returning text-only findings.
- **Zero Black Bars on Android (Opsi A):** Keep `viewW <= mapW` and `viewH <= mapH` across all maps/interiors.
- **Forged-Iron Material Standard:** All menus/modals across 1st screen, 2nd screen RG DS+, and Android use `#120E0B..#2A221B` Forged-Iron surfaces, `#8D7556` brass borders, `#F2C258` gold accents, `#2DD4BF` focus ring, and `#F5ECD8` / `#CBB99B` / `#6EE7B7` light inks.

## Review Focus
1. Dark text (`ink`/`bronze`) left on dark Forged-Iron panels when converting RG DS+ `folio()`.
2. Lost D-Pad / gamepad focus or focus escape inside modals on RG DS+ and Android + PS/Xbox controller.
3. French (`FR`) string overflow inside fixed-width buttons (`Save`, `Equip`, `Skill`, `Quest Log`, `System`).
4. Android landscape rotation (`ROTATION_90` <-> `ROTATION_270`) camera cutout safe-area inset updates.
5. RG DS+ software renderer performance (event-driven `computeBottomHudHash()`, zero hot-path allocations).

---

### Fase 1: Automated UI & Asset Scanning (`ludo toolbox` Offline + Live Android Capture)
- [x] Run `ludo toolbox asset manifest "artifacts/ui-redesign/sprites"` and `ludo toolbox image info` / `palette` on UI sprites and Android captures.
- [x] Build contact sheets (`rgds_baseline_atas.png`, `rgds_baseline_bawah.png`, `android_contact_sheet.png`, `contact.png`) using `ludo toolbox image contact`.
- [x] Capture live Android screen matrix (`01_title`..`10_pause_system`, FR sweep `11`–`16`, `17_gameplay_rot270.png`) on `143352557S109082` while preserving user saves.

### Fase 2: Systematic 8-Pillar `game-ui-ux` Audit
- [x] Delegate visual inspection of contact sheets & individual screens to read-only `research` subagent `8aede736-d7e0-40b4-a5da-11dda110f941` checking: (1) Scaling & Aspect (`leftDark=0 rightDark=0`), (2) Safe Area & Cutout (`ROTATION_270` ~120px clear margin), (3) Typography & Contrast, (4) Touch Ergonomics, (5) Focus & Controller Flow, (6) Localization (EN/FR — noted UI chrome remains EN while `Language: Francais` badge toggles), (7) Event-Driven HUD, (8) Forged-Iron Material Consistency.

### Fase 3: RG DS+ 2nd-Screen UI Improvements (`targets/rgds_plus/`)
- [x] Remove `Ornament::Paper` from `ui_assets.hpp/.cpp` and convert all 6 `p.folio(...)` call sites in `hud_bottom.cpp` (`L1611`, `L2473`, `L3270`, `L3581`, `L3681`, `L3759`) to Carnia Forged-Iron with high-contrast light inks.
- [x] Remove dead `deck::ink`/`deck::inset` constants, align `AUTO` save slot labels across `SavePanel`, Pause dock (Save dimmed for slot 3), `renderPauseSystemTab`, and `renderTitleDeck`, and verify `computeBottomHudHash()` covers updated visual state.
- [x] Update `artifacts/ui-redesign/mockups/ui-base.css` `.parch-folio` notes to reflect the Forged-Iron standard.

### Fase 4: Android UI Improvements (`targets/android_phone/` & `engine_core/`)
- [x] Remove dead `drawWeaponSilhouette` & `drawTalkBubble` GPU ornament slots from `gpu_ui_assets.hpp/.cpp`.
- [x] Fix visual/typography/focus/layout defects surfaced by the Fase 2 audit (and updated Help line 8 copy to `S1-S3 or AUTO`).
- [ ] (Skipped per user choice — Ludo Cloud / MCP requires paid Pro \$50/mo; free offline `ludo toolbox` CLI used instead and paid-only `"ludo"` MCP entry removed from `mcp_config.json`.)

### Fase 5: Verification & Pre-Compile Report
- [x] Run `git diff --check` and `inotia3_native_check resources/assets/common/game_res` (exit 0, zero new warnings).
- [x] Rebuild Android Debug APK (persistent keystore), `adb install -r`, verify `leftDark=0 rightDark=0` on `ROTATION_270` and FR/EN captures, and run final subagent audit.
- [x] Update `PORTING_NOTES.md` and deliver the 6-item Pre-Compile Parity Report (do NOT compile `inotia3_rgds.aarch64` without explicit approval).
