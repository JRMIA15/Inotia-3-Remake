# Android gameplay implementation plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox syntax for tracking.

**Goal:** Deliver the ten approved Android changes while protecting player items and movement control.

**Architecture:** Keep simulation and transactions in the shared engine. Keep phone rendering, preferences and touch layout in the phone and Android adapters.

**Tech Stack:** C++17, Kotlin, GLES 2, Android NDK, native_check.

**Spec:** [Approved gameplay design](../specs/2026-12-27-android-gameplay-design.md)

## Global constraints
No save migration, push, reinstall or publishing. Protect existing sessions. Keep 4x/5x, 60/120 targets and event scripts. Use isolated saves.

## Tasks
- [x] Reproduce deletion, immediate pickup and metadata loss in engine_core/tests/native_check.cpp. Implement protected ItemStack ground drops in rpg/ground_loot and GameApp::confirmDrop. Verify re-entry, full bag and pool rejection.
- [x] Trace follow distances at 60/120 and lock pursuit in native_check. Separate manual range and Auto-battle in GameApp::triggerAttack and tick. Test passive hold, occlusion, threshold chatter, obstacles, blocked destinations and home return with world/collision and Entity route state.
- [x] Check dialogue render passes and weather in GameApp and WorldMap. Filter ambient actors only. Test scripted speakers, outdoor-only 1200s phase and pause.
- [x] Check item definitions against game data, implement targeted actions in GameApp and phone_pause, verify valid targets, cancellation, full bag and reload. Avoid guessed effects.
- [x] Test stat staging and cancellation on member switch. Enlarge status controls, add Apply/Cancel. Wire SYS mute to Settings and persist preferences in the Android adapter.
- [x] Set Android launcher name and local artwork. Check APK metadata, run Gradle tests and native regression suite. Update PORTING_NOTES.md.

## Review focus
Verify no silent deletion or rerolls, no pursuit after release, no target through solids, no hidden speaker, no stat changes before Apply.

## Execution record
- Native regression passed with isolated saves. A 3 s straight leader path at 60 Hz / 4x and 120 Hz / 5x gave 7 and 15 stopped frames when replayed with the old threshold, zero with the new rule. A synthetic wall exercised detour and enclosed-target rejection.
- Checked manual range, passive hold, item confirmation, companion awakening, wrong class, save/load, dialogue visibility, drop pool, audio state and climate toggle. The tests sample these paths. They do not measure device frame pacing, audio output or every map.
- Local Gradle unit tests and ARM64 APK build passed. Verified label, icon densities, signature and unchanged package. No deployment.
- Deviations and remaining checks are recorded in PORTING_NOTES.md.

## Review and fixes
- Reproduced attacks through solid NPCs, a full manual pool blocking automatic loot and visibility errors with identical monster templates. Added regression checks and fixed all three.
- Preserve displaced story gear in storage, record scene participation per instance, and defer unreachable companion targets. Keep the original handheld sidestep.
- The UI preview exposed an inconsistent remaining-points counter and an ambiguous bag location. Both now reflect the active preview and visible bag grid.
