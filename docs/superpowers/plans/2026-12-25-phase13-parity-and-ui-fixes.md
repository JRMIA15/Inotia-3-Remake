# Phase 13: Parity, Gameplay, Audio & UI Fixes Plan

Status: **Implemented (Pre-Compile)**

## Bonus Edge-Cases Found During Scanning
1. Legacy save backfill for already-completed `EV0` (`Crushed Orc Corpse` npc 93 missing `actionPose=4`) and already-spawned duplicate Ameli in `npcs_` when loading an existing save.
2. Stale `cachedNpcQuestBadge_` hash omitting `events_.completedEvents.size()` and `objProgress[0..3]` (caused delayed `!`/`?` refresh until map change).
3. Android `SoundPool` 1 MB PCM limit affects all large ambient OGGs (not only Frostwind Cave `Ambience_Cave.ogg.jpg` = 103 KB); RG DS+ `preloadThread_` vs main-thread `Mix_LoadWAV` race also affected all >96 KB ambient tracks.

## Completed Phases
- [x] **Phase 13A (`#2`, `#14`, `#16`, `#19`):** Persistent `Dead(4)`/`Knee(5)` NPC poses + `op=34 hi` pose forwarding, Ameli party dedupe in event callbacks & `populateMapEntities()`, `CHARSYSTEM_GetCharacterBlock` solid-NPC barrier collision with anti-entrapment (`T38 ANIMATIONAREABASE` / `T39 ANIMATIONTYPEBASE`), Frostwind Village weather type 3 (`GRP_FilterOverlay`) shadow softening.
- [x] **Phase 13B (`#6 core`, `#7`, `#8`, `#9`, `#11`, `#17`, `#18`):** 1:1 `PARTY_AddExperience` / `PARTY_AddExp` monster EXP formula, area monster auto-respawn (`20s`, safe distance `>64px`), `CollisionGrid::hasLineOfSight` + projectile wall stop + `96px` ranged basic attack, `DROPINFOBASE` (T71) drops + ground gold drops, `InputSnapshot::sprint` + party sprint/stuck-steer/catch-up leash warp, `mapHasBossWarning()` helper.
- [x] **Phase 13C (`#10`, `#12`, `#13`, `#15`):** `infoState=4` (`i_ui[73]`) overhead badge for `QUESTOBJECTCHANGEBASE` targets + `completedEvents`/`objProgress` badge hash, wounded capture-mob `msg1` notification + kneeling pose, `(X/Y)` collect quest progress notifications, RG DS+ ambient preload race fix.
- [x] **Phase 13D (`#20` core constants):** Added `kManualSaveSlotCount = 3` / `kAutoSaveSlot = 3` / `canManualSaveSlot()` / `autoSave()` declarations on `GameApp`. (Remaining Pause Skill `8x1` UI overhaul, 4-zone Equip hover nav, 5-point skill-bind decoupling, and `saveSlot(3)` guard are documented as next follow-up patch before full compile.)
- [x] **Phase 13E (`#1`, `#6 Android`):** Fixed `GpuUiAssets` `64x64` atlas cell cap to `96x96` so all 20 `UI3` portrait busts (`88x66`/`63x66`) load cleanly, set Android camera zoom-out `app_.setWorldViewHeight(288.0f)` (18 whole tiles tall), wired physical controller `B` hold-to-sprint (`btnBHeld_`). (Remaining `Gpu2dRenderer` bevel/gradient/cooldown-sweep primitives, Android `RUN` touch pill, and dedicated Android `MediaPlayer` ambient slot are documented as next follow-up patch before Android release build.)
