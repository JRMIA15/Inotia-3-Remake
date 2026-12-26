---
name: inotia3-rgds-porting
description: 100% parity verification, prompt engineering, execution, pre-compile review workflow, and `/inotia3-rgds-porting` slash command for rebuilding Inotia 3 faithfully against original game assets and libgame.so on a modernized C++ engine (Anbernic RG DS Plus / BananaOS 0.8.1 & Android-ready).
---

# Inotia 3 — 100% Original Parity & Modern C++ Rebuild Skill (`/inotia3-rgds-porting`)

When invoked via `/inotia3-rgds-porting` or activated automatically, enforce **100% accuracy and behavioral parity** against the original **Inotia 3** game—matching both the **original game assets** and the **original engine library (`libgame.so`)**—to achieve a complete, faithful rebuild powered by an updated, modern C++ engine and libraries.

- **Target Hardware & OS:** Anbernic RG DS Plus (ARM Linux, Dual Screen, 1 GB RAM, BananaOS 0.8.1, Mesa GLES / SDL2), with a dynamic viewport ready for Android.
- **2nd-Screen QoL UI Reference (Legacy Port):** `https://github.com/JRMIA15/Inotia-3-RG-DS-Plus-Port-Master`

## 1. The 100% Parity Mandate (Original Assets + Original Engine)

Every rebuild task must strictly separate **what must be 100% identical** from **what is modernized**:

1. **100% Original Asset Parity:**
   * All in-game visuals, 1st-screen UI (Title Screen, 6-Role Selection, 6-Tab Pause Menu, Unified Bubble Dialogs), maps (`m*.dat`), sprites (`SNAANI`/`SNAFRAME`), palettes (`CHARACTERCOSTUMEPALETTEBASE`), fonts, and audio (BGM/SFX) must be loaded directly from the **original Inotia 3 resource packs**.
   * **Zero Homemade Replacements:** Never substitute original 1st-screen UI, backgrounds, buttons, or sprites with generic/homemade shapes, placeholders, or approximations.
2. **100% Original Engine Library (`libgame.so`) Parity:**
   * All gameplay logic, state machines, `EVTSYSTEM_Process` opcodes, world map layers/anchors/y-sorting, NPC coordinates/visibility flags, interior warps, story blockers, combat formulas/damage multipliers, AI (`PARTY_*`, `CHARBOSS_*`), and binary save formats (`save%d.dat`) must match `libgame.so` disassembly/decompilation 1:1.
   * **Zero Guessing Policy:** Never guess binary offsets, struct layouts, animation indices, or formulas. Anything not 100% confirmed from `libgame.so` or original binary assets must be explicitly flagged as `UNVERIFIED`.
3. **Modernized C++ Engine & Platform Layer (Where Modernization Happens):**
   * Modernize only the underlying runtime, memory management, and hardware-accelerated rendering (clean C++, SDL2/GLES batching & state caching, fixed-size object pools, non-blocking audio/haptics, dynamic viewport, and the event-driven 2nd-screen QoL companion HUD).

## 2. Non-Negotiable Operational Guardrails

1. **Strict File Reading:** Always read `README.md` and `PORTING_NOTES.md` first. Then read **ONLY** the files, headers, disassembly notes, and assets directly relevant to the current task. Never scan unrelated files.
2. **No Unnecessary Testing:** Do not write or run extraneous unit tests, simulation scripts, or benchmarks.
3. **No Auto-Compile (Verification Required First):** NEVER run build/compile commands automatically. After modifying code, **STOP BEFORE COMPILING**, present the Pre-Compile Parity Report, and wait for explicit user approval before running any build command.
4. **Protect Stable Features:** Never regress already-verified systems (working character movement, footbox collision, dialog A/B controls, or `save%d.dat` compatibility).
5. **Context Handoff (`PORTING_NOTES.md`):** Update `PORTING_NOTES.md` after every session with parity status, verified `libgame.so` findings, modified files, and remaining `UNVERIFIED` items.

## 3. 100% Parity Verification Matrix

Use this matrix to verify every subsystem against `libgame.so` and original assets:

| Subsystem | Original Assets & `libgame.so` Reference | 100% Parity Checklist |
| :--- | :--- | :--- |
| **World Map & NPC** | `m*.dat`, `MAP_LoadBase`, `MAP_LoadLayer`, 6-pass `WorldMap` | Byte-exact `m*.dat` parsing, exact tree/building anchors (`refX`/`refY`), overhead layers, `footY` y-sorting, exact NPC spawn/visibility flags, interior warps/doors (no warp loops), story blockers, zero black bars. |
| **Character & Sprites** | `SNAANI_Create`, `SNAFRAME_Create`, `ANIMATIONTYPEBASE`, `CHARACTERCOSTUMEPALETTEBASE` | Exact class/costume palettes, rotation/flip/alpha, full state machine (`IDLE`, `WALK`, `ATTACK`, `SKILL_CAST`, `HITSTUN`, etc.), Lasiel prologue state & clean transition to Lucio. |
| **Story & Dialog** | `EVTSYSTEM_Process` (~70 opcodes), original bubble assets | Exact cutscene/opcode execution order, 100% Unified Bubble Dialog using original 9-slice bubble assets, speaker anchor + viewport clamping, crisp `1.0x` text, `A` = next (never auto-locks `SKIP`), `B` = cancel non-story NPC chat. |
| **Combat, Skill & AI** | `PARTY_*`, `CHARBOSS_*`, original skill/VFX/stat tables | Exact damage multipliers per `skillId`/`skillLevel`, hitboxes/multi-hit, non-dropping VFX pools, 1:1 party auto-battle & enemy/boss AI, non-blocking screen shake/SFX. |
| **Native 1st-Screen UI** | Original Title Screen, 6-Role Selection, 6-Tab Pause Menu assets | 100% original sprites/layouts/icons for `Status`, `Equip`, `Skill`, `Party`, `Quest`, `System`; Single Source of Truth for RG DS+ hover coordinates; zero dead mobile controls. |
| **Save System** | `save%d.dat` | 100% binary compatibility (struct size, endianness, checksum/encryption). |
| **RG DS+ Hardware & 2nd Screen** | BananaOS 0.8.1 (Mesa GLES/SDL2, 1 GB RAM), Legacy Port UI | Stable 60 FPS, zero busy-waits, zero hot-path allocations, event-driven 2nd-screen redraw (`computeBottomHudHash()`), pixel-only Display scaling, RPG-themed 2nd screen synced two-way with 1st screen. |

## 4. Step-by-Step Execution Workflow

Follow these four steps whenever this skill or `/inotia3-rgds-porting` is invoked:

### Step 1: Identify Mode & Load Context
1. Select the mode based on the user's request (see Section 5):
   * **Mode A — Prompt Engineering:** Craft phased prompts centered on 100% original asset + `libgame.so` parity, guardrails, and report templates.
   * **Mode B — Code Execution (Default):** Implement 1:1 fixes/rebuilds in modern C++ verified against original assets and `libgame.so`.
   * **Mode C — Review & Audit (Pre-Compile 100% Parity Verification):** Audit diffs/reports for 100% asset parity, `libgame.so` logic parity, bugs, and RG DS+ performance, then issue a **Proceed to Compile** or **Revise First** verdict.
2. Read `README.md` and `PORTING_NOTES.md` first to load current parity status and key file paths.

### Step 2: Enforce Modern Engine & RG DS Plus Standards
While keeping game assets and logic 100% original, ensure the modernized C++ runtime adheres to:
* **Performance:** Stable 60 FPS, RAM safely under 1 GB, zero busy-wait/perma-loops, zero hot-path `malloc`/`new` or texture re-uploads in the render/combat loop, non-blocking haptics/audio.
* **Dual-Screen & Controls:** Event-driven 2nd-screen redraw (`computeBottomHudHash()`), crisp `1.0x` pixel-snapped text (Display menu = pixel scaling only), RPG-themed 2nd screen synced two-way with 1st screen, Unified Bubble Dialogs, and Single Source of Truth for RG DS+ hover coordinates.

### Step 3: Execute, Clean Up & Update Handoff
1. Follow the active mode's rules in Section 5.
2. Verify root causes against `libgame.so` and original assets before editing (no hardcoded offset band-aids).
3. Apply clean, modular C++ changes and remove any dead code or temporary/homemade UI remnants.
4. Update `PORTING_NOTES.md` with parity status, verified `libgame.so` findings, modified files, and any remaining `UNVERIFIED` items.

### Step 4: Stop & Deliver Pre-Compile Parity Report
**STOP BEFORE COMPILING** and output the concise 6-item Pre-Compile Parity Report in Section 6, then wait for explicit user approval to compile.

## 5. Three Operational Modes

### Mode A: Prompt Engineering
Use when crafting prompts for a coding agent:
1. Isolate tasks into focused phases so the agent never runs out of context or guesses logic.
2. Mandate **100% original asset + `libgame.so` parity verification** as the acceptance criteria for every item.
3. Include: **Role & Objective**, **Guardrails** (`PORTING_NOTES.md`, Strict File Reading, Zero Guessing, No Auto-Compile), **Itemized 1:1 Parity Requirements**, **Regression Protection**, and the **Pre-Compile Parity Report Template**.

### Mode B: Code Execution (Default)
Use when directly modifying the codebase (or when no mode is explicitly specified):
1. Read `README.md` and `PORTING_NOTES.md` -> locate only the relevant source/disassembly files.
2. Verify original asset indices and `libgame.so` behavior before writing code (no hardcoded offset band-aids).
3. Implement clean, modern, modular C++ code that matches the original 1:1 while staying lightweight for 1 GB RAM ARM Linux.
4. Remove all dead code and temporary/homemade UI remnants.
5. Update `PORTING_NOTES.md`, then **stop before compiling** and output the Pre-Compile Parity Report.

### Mode C: Review & Audit (Pre-Compile 100% Parity Verification)
Use when auditing a diff or agent report before compiling:
1. **Asset Parity Audit:** Confirm 100% original game assets are used (no homemade UI, wrong palettes, or guessed sprite IDs).
2. **Engine Parity Audit:** Confirm all formulas, opcodes, coordinates, and state transitions match `libgame.so`, and all uncertainties are honestly tagged `UNVERIFIED`.
3. **Bug, Memory & Performance Audit:** Check for null pointers, out-of-bounds accesses, memory leaks, busy-wait loops, hot-path allocations, GLES state thrashing, or 1st/2nd screen desyncs.
4. **Regression Audit:** Confirm stable systems (movement, footbox collision, dialog A/B, `save%d.dat`) remain untouched.
5. Issue a clear verdict: **Proceed to Compile** or **Revise First** (listing exact files and parity gaps).

## 6. Mandatory Pre-Compile Parity Report Template

Every execution turn must stop before compiling and output:
1. **Files Read & Modified:** Brief list of touched files.
2. **100% Asset & `libgame.so` Parity Verification:** Exact original assets and `libgame.so` functions/tables matched per task item.
3. **`UNVERIFIED` Items (If Any):** Any field, opcode, or constant not yet 100% confirmed.
4. **Bug, Dead Code & Performance Audit:** Regressions prevented, dead code removed, and RG DS+ (BananaOS 0.8.1) smoothness checks.
5. **`PORTING_NOTES.md` Status:** Confirmation that handoff notes are updated.
6. **Verification Request:** Confirm compilation has not been run yet and ask for approval to proceed.
