# PORTING_NOTES.md — Inotia 3: Children of Carnia (Cleanroom C++17 Rebuild)

## Android 0.1.1 release

- Version code 3. Release build, lintVitalRelease, AssetImporterTest, ARM64 package metadata, ZIP integrity, alignment and APK v2/v3 signature checks passed. The package keeps the 0.1.0-beta testing certificate. Device checks below used development builds. The release APK uses the Android system icon and excludes local game data.

## Android journal, arrivals and map edges after device QA

- game_app.cpp/.hpp retain the completed list with its hash, use the same filtered counts for the header and tabs (QUESTSYSTEM_GetUserQuestSize 0x9a768, flag 0x20), and try safe companion positions after loading or traveling. Keep the saved leader position, KO state, event placement and existing save format. A fully obstructed landing keeps the original fallback.
- phone_pause.inl, phone_widgets.inl, quest_guide.inl and android_hud.cpp use the Android palette and spacing recorded in DESIGN.md. The outer menu adds a 10-unit rim without moving the existing touch coordinates. Quest details block underlying navigation. Direction markers use a dark outline, a wider mint face and more headroom.
- engine_core/tests/audit_android_maps.py reads the local loose and packed maps, i_tile and i_mapfeature headers. docs/android-map-scan.csv covers 221 maps, 1513 layers and 87619 tile and feature placements. No missing sparse sprite references or bounds beyond the current culling margins. The four 0xfff base entries on m219 take the existing tile-zero fallback. world_map.cpp samples the sparse decoration and tile shadow passes for reflected terrain, preserving special margins and restoring the base before normal painting. This adapts MAP_LoadBase 0x9182c and MAP_LoadLayer 0x91574 data for widescreen. No original assets changed.
- Added native_check.cpp coverage for party placement, journal reopening, ground texture creation, caching and camera/source bounds at both pixel scales. First build passed all 442 bakes and 15028 draws. Infinix X6873 QA at 4x exposed a duplicated west house on m12. Exclude its modules 826–854 from both sampler passes, extending snow 978, and check the sampled pixels in the native test. Final native run passed 442 bakes and 15,028 draws, including the shade-adjusted m12 pixel comparison. Exact widescreen parity remains UNVERIFIED.
- The arm64 debug APK passed the Gradle test, signature and alignment checks. Installed over the previous build on Infinix X6873. S1 showed separated characters, 14 completed quests on reopen and the correct header. The second 4x capture showed snow instead of a repeated building. SurfaceFlinger samples at 4x and 5x were about 120 Hz for one second each. Only m12 and m16 were visually checked on device in this follow-up. Save and settings hashes unchanged. See artifacts/android-qa-menu/hasil-uji.md.

## Android device QA, 2026-12-28

- Follow-up on the combined debug build below. In-place update verified on Infinix X6873, Android 16 at 2720×1224. APK hash matched. Cold start, S1, Frost Wind Cave Exit, Village and Cave, prologue Skip and tutorial combat ran without observed crash or ANR. The native and legacy save hashes matched the pre-install backups after testing. HUD returned to 80 percent. Local evidence is in artifacts/android-qa-1228-1113/hasil-uji.md.
- Reproduced an empty Completed list on second journal entry even without a map change. The list went from 14 to 0 while the raw header stayed at 18. Check completedQuestScratch_ clearing outside the journal without invalidating completedQuestHash_ and the separate header count. Loading S1 also places Ameli directly on Lucio until movement. Both fixed in the follow-up above. Track and Untrack worked for Q11 and Q299 from m16, but the arrow is hard to distinguish from the green hat and snow.
- Verified HUD slider extremes and SYS recovery, upper-right dimming, ACT vs sword at Chef Muzdreg, item details, Assassination preview and cancellation, rejection without target and acquisition at close range. Night dialogue, original forest cutscenes, every HUD corner, KO, live book fortification and statistical miss rates remain unverified on device.

## Android field controls, skill targeting and inventory detail

- Static review of game.dat T8, T11, T12–14, T18–21, T25–32 and the English and engine MemoryText packs. See docs/android-skill-audit.md for the 96 T32 skills. All T31 action IDs match T32 and all 96 have at least one nonempty formula and label. Of 48 active skills, 29 use an enemy, 17 need no enemy and 2 need an existing golem. No prior manual lock is required by the Android shortcut path. T8 condition 19 is main-hand class mask 0x1800 (bow/crossbow) for acts 62–65 and 68. Acts 82 and 98 have a self origin with hostile area units.
- core/game_app.cpp/.hpp, shared_assets/game_database.cpp/.hpp and core/phone_skill_text.hpp check Android targeting before MP, cooldown, sound or animation. Keep a legal lock or choose the nearest target in range and sight. Check golem and weapon first. Targeted projectile splash uses the impact point. Multi Shot no longer offsets vertical position twice. T25/26 effect scopes and the existing port ranges drive the hints. The T31 per-rank preview includes up to three effects plus MP. T26/29 replace mismatching descriptions for acts 20, 24, 51, 96, 98 and 107. Act 95 previews the current runtime duration. Touch and Android controller wait for confirmation and check eligibility again before spending SP.
- Local ARM Thumb inspection of CHAR_Act_DD at 0x7e28c shows the add of attrs 57/73 at 0x7e324 for 47 and 62/68. T26 grants positive values, contrary to the hit-rate descriptions. Kept that roll, reflected the penalty in the English summary and confirmation. T8[24] gates Deadly Blow on state 6. T11 routes LUK into attrs 25/26/28 at twice LUK and 27 at four times LUK. See combat/stats_formula.cpp and the party drop and chest rolls. SKILLMENU_DrawSkillAbility at 0x64e00 evaluates two ranks, SKILLMENU_DrawConfirmLearn at 0x64eb4 exists. CHAR_GetAnimationFrame near 0x782d0 reads attr 30 and scales delay by thousandths. Port basic attack timing now includes this modifier, retaining the 0.32 second floor. This is an adaptation, exact frame parity UNVERIFIED.
- core/phone_pause.inl and shared_assets/game_database.cpp share ITEMBUFFBASE with item use. Buff items 18–21 and 969 show actual T28/29 effects and duration, including the existing 180 second runtime cap on 969 (asset 1800). Gear options use T20 labels and display flags for fixed and rolled bonuses. Item 949 reveals LUK. Unsupported direct uses have no Use button. core/quest_guide.inl supersedes prior automatic tracking. No path search or arrow without an explicit Track selection. Untrack and quest completion clear the selection.
- core/engine_types.hpp, android_engine.cpp/.hpp, android_hud.cpp/.hpp and targets/android_phone/README.md separate ACT/B from the sword/A. Melee taps and hit resolution use 56 world pixels, ranged 96. Holding attack suppresses phone auto-navigation. Normal collision and solid blockers stay in place. Field controls overlapping a visible NPC or leader dim to one quarter of the HUD setting using a fixed array of up to 48 normalized bounds. Persistent auras render at alpha 85, deduplicated, and are hidden during cutscenes. Ambient monsters remain hidden between speech bubbles. Script actors remain visible.
- Both Android change sets passed the Release build of inotia3_native_check against the local game_res data. Coverage includes quest opt-in, cutscene movement, 56/57 melee boundary, empty casts, T19/T31, cancel/confirm and follower movement at 60 and 120 Hz. Both follower runs reported zero stalls. No save format change or asset replacement.
- Android arm64-v8a assembleDebug succeeded. Forced testDebugUnitTest rerun passed AssetImporterTest (1 test, 0 skipped). The 0.1.0-beta debug APK passed ZIP integrity, zipalign -c -p 4 and apksigner v2 verification with the existing development certificate. APK SHA-256 39eaecfc6dbdb2526283a0c250b24c90fc309fba28fe702815d75cae437275e5. No device installation. Edge HUD coverage, ACT hitboxes, ally timing, actual hit frequency and scripted effects on hardware remain UNVERIFIED. Some passive implementations including golem bonuses disagree with descriptions. See the audit for limitations.

## Android cutscenes, gear, party actions and landscape map audit

- Reviewed the local game.dat tables, Item1 atlas, monster0 pack and ELF symbols. T58 711–713 spawns NPC 45 for one anonymous line. The phone and core now keep the script commands, hide the marker, show ??? and treat that voice as offscreen. T58 782–785 places NPCs 54 and 55. Their T47 display type 3 uses T41 rows 9/10 (ff 00 00). T39 type 13 points to monster0. Its idle and walk side frames use groups 3, 4 and 0. The renderer now supplies the same costume selection as monsters, including variant 5 for group 3. Files include story/event_vm.cpp, shared_assets/game_database.cpp/.hpp and core/game_app.cpp/.hpp.
- T12 item 364 (Magic Parchment) has icon 149, shared with portal tickets. T13 class 30 covers materials. T24 recipes 27 and 28 each use ten parchment and additional ingredients for books 23 and 24. In core/phone_items.inl and phone_pause.inl a tap selects gear as before, dragging books 23/24/971/972 selects a matching bag or worn item for confirmation. Cancel and invalid drops spend nothing. Shop service unchanged.
- T50 gives Ameli (39) class 4 and action 78 rank 1. T32 row 64 and T26 row 130 identify Prayer of Light as a Priest party heal. Companion AI uses the learned rank, MP cost, action effects and cooldown. Hold suppresses automatic casting. Existing 55/70 percent thresholds retained. Death or reserve replacement clears slot attacks. Fallen companions render a grave and KO status. Passive regeneration and potions remain separate.
- Android android_engine.cpp and android_hud.cpp/.hpp, core/phone_widgets.inl, phone_pause.inl and quest_guide.inl use teal controls, gold selection, translucent panels and a 0–100 HUD slider. The optional fifth phone-options.txt field defaults to 80. SYS still accepts taps at zero. No player save layout change.
- world/world_map.cpp replaces the per-row search and repeated forest ground patch with a continuous reflection of base pixels outside the playable area. Existing authored edge completions for m1/2/3/10/68/146, void handling and tree placement remain. Dialogue retains the frozen climate tint. Added outdoor m16 and m18. docs/map-margin-audit-2720x1224.csv covers 214 loose and 7 packed maps, 1513 sparse layers and 1087 portal entries. Padding columns measure source pixels per side. At 4x, 164 maps require horizontal padding, at 5x, 120. Checked source bounds and adjacent indices for each extension width. This is a data audit, not an inspection of rendered images.
- Local ELF symbols checked for MAP_LoadBase 0x9182c, MAP_LoadLayer 0x91574, EVTSYSTEM_Process 0x87b44, CHAR_CalculateCostumePartsIndex 0x76590, CHAR_ProcessActUnit 0x7e58c, CHARSYSTEM_ApplyNPCInfo 0x83a28, ITEMSYSTEM_EnchantItem 0x8e3dc and MIXSYSTEM_MakeItem 0x95c70. Symbol presence does not establish instruction-level parity. Anonymous voice presentation, AI policy, fortification odds and landscape margins are port decisions. The native checks for night dialogue, costumes, party actions, options and gear dragging passed in the combined build above. Reflected scenery across all maps, camera framing, weapon attachment and touch controls on hardware remain UNVERIFIED.


## Sacred Tree Ground, die rolls and phone quest directions

- NPC 51 uses global NPC animation 344. Decoding all six frames at a larger size showed visible pixels from -28 to +30 horizontally and -73 to +7 vertically relative to the anchor. `game_app.cpp` now allocates 64×88 for this animation. The original anchor-to-ground alignment stays fixed. In `world_map.cpp`, the m1 margin completes the cut cliff and the fallen log using the local 127/128 pair also found on m0, m2 and m3. Collision and portal data are unchanged.
- `phone_items.inl` and `phone_pause.inl` spend one 811 or 812 and advance the random seed when a valid roll is revealed. The existing safe checkpoint mechanism runs on return to gameplay. Cancel and Back retain the old attributes. Apply takes the shown base values without accessing the old inventory cell. The redistribution preserves the total and the Chaos variant keeps its existing class weighting. The sealed die (813) is unchanged.
- `quest_guide.inl` picks one visible objective, prioritizing main quests unless pinned via the journal. Track is per session and Untrack returns to auto. T62/T64 objectives, T45 drops, T68 locations, live NPCs, current spawns and walkable map links supply targets. `EventVm::nextQuestArea` reads simple T56 walk conditions without triggering them. The field hint is suppressed during cutscenes and scripted combat. A mint strip identifies the selected quest. Complex conditions, dynamic blockers on distant maps and objectives with no reliable location can lack guidance.
- Native tests cover a shifted inventory slot, cancel/apply, follow-up rolls, Q5 via m0, Q9 gathering, Q1 turn-in, Q3 appraisal, Q82 area progression, and the Q11 gate. An isolated probe used a copy of the Giant Forest save and confirmed Q9 guidance. Checked the decoded tree, m1 ground texture at 5×, and the text and deltas drawn for the five base stats. Full campaign and in-game device visuals remain UNVERIFIED.

## Story combat, old saves and capture progress

- Reproduced a Q13 soft lock after a manual save during Lasiel's first fight. Event 0 was complete on reload, but the enemies needed for event 1 had disappeared. `game_app.cpp` and `rpg/native_save.cpp/.hpp` now append an optional BAT1 record to I3NS v2 for surviving hostile scripted enemies. It retains monster ID, tile and HP. Legacy export stays unchanged. Transient AI states and status timers reset on load.
- On old saves or map re-entry with no live encounter, `story/event_vm.cpp/.hpp` recovers outstanding targets from T58 spawn commands and T64 objective counters. Recovery requires the original completed event, matching map and unfinished quest. It is limited to Q13, Q14, Q15, Q19, Q40, Q83, Q84, Q109, Q110, Q153 and Q156. Missing enemies restart at full HP. No dialogue, reward or warp commands run.
- T65 low-HP conversion now advances matching defeat objectives while keeping the NPC interaction separate. Tested concurrent Q35/Q40 as a synthetic case. Q124 requires 20 captures, with 10 monster 148 placements in m39. Collecting the wounded NPC starts the ordinary 20-second respawn timer. Bosses and scripted enemies stay excluded.
- `engine_core/tests/native_check.cpp` covers the original Q13 failure, retained HP, partial progress and completion guards for all 11 waves, overlapping orc objectives, and Q124 respawn. Native checks passed with generated saves and a copy of the Carnia party fixture. A separate probe loaded a copy of slot 1 from the test device. Full campaign and legacy parity remain UNVERIFIED.

- An isolated m39 probe with accelerated respawn timers showed Q124 active at 10 captures and ready at 20 without leaving the map. Android debug unit tests and arm64-v8a assembly passed. Verified APK v2 signature, in-place install and cold launch on Infinix X6873. Native slot 1 and legacy save0 matched their pre-test hashes.

## Android Sound menu and music continuity

- `game_app.cpp/.hpp`, `phone_pause.inl`, Android `android_engine.cpp/.hpp` and `android_hud.cpp/.hpp` share one Sound panel between SYS and Settings. BGM and SFX are independent percentages. Ambient audio follows SFX. Touch changes apply live and persist on release. D-pad changes use 5-point steps and persist on exit or pause. The RG DS controller menu retains its toggle.
- `phone-options.txt` keeps the mute and climate fields and appends BGM and SFX. The two-field format still loads. At zero music volume the player continues silently so raising volume preserves its position. No player save layout changes.
- AndroidAudioSink retains the same streaming slot across map loads. `AndroidAudioEngine.kt` keeps an active or lifecycle-paused loop, replaces a different track and retries a failed player. Explicit stops, including event opcodes 62 and 77, still end playback. Verified in local MAPINFOBASE and SOUNDBGMBASE that m2, m3, m5 and m7 use BGM1, m0 uses BGM3 and m11 has no music. SOUNDEFFECTBASE 1 is UI_MenuOp, used to preview SFX after a drag.
- Native tests cover Settings, legacy mute, level bounds and saved values. Verified SYS sliders on Infinix X6873 at 30/70 and restored 100/100. A native callback probe observed a single stream creation for m2 → m3 → m5 → m7, a replacement on m0 and a stop on m11. Actual MediaPlayer time across map changes and lifecycle pauses remains UNVERIFIED.

## Android map margins, Islet and shop touch input

- `engine_core/src/world/world_map.cpp` finishes the horizontal margins of Carnia (m2 and identical base layer m146) and West Carnian Forest (m3) from terrain and cliff tiles at bake time. The previous row search could copy roof 278 beside grass 45 at the east edge of m2, row 17. The west house uses the missing outer column from the matching facade in m205. Collision, portals and the authored canvas stay unchanged.
- `engine_core/src/core/game_app.cpp` excludes Islet (m5) from the phone climate list. MAPINFOBASE identifies Islet and m5 contains no type 5 weather placements. Buy rows now select only. A separate touch button shows the price and calls the existing transaction handler. Controller A still confirms. Other tabs keep their two-tap actions.
- Checked local ELF symbol addresses for MAP_LoadBase (0x9182c), MAP_LoadLayer (0x91574), MAP_DrawPartial (0x90cc4), WEATHERSYSTEM_Add (0x938a8) and DEALSYSTEM_MakeSaleList (0x85d60). The phone margins, weather cycle and touch UI are port features. Exact legacy visual parity is UNVERIFIED.
- Native shop regression passed for repeated row taps, the gap before Close, one purchase and closing. Inspected baked terrain for m2 and m3 at 4x and 5x with a 2720×1224 viewport. A rain-period probe drew zero climate rectangles on m5 and 81 on m67 and m68. Full on-device map and shop playthrough remains UNVERIFIED.

## Local Android gameplay changes after Beta 0.1

This work stays on the development branch. No installer was published or installed on the phone. No save format change.

- Phone followers resume at 34 px and settle at 26 px. Local obstacle routing checks terrain, props and solid NPCs, with a 27 x 27 search window and up to 400 expansions. The existing long-distance party recovery at 176 px remains. Scripted boss behavior is separate.
- Manual Basic Attack selects the nearest hostile in any direction with line of sight and a reach of 48 or 96 px. Holding does not authorize another passive target. Auto-battle can chase. Ambient monsters are filtered from story dialogue rendering only.
- Settings controls an in-session 20-minute day with clear, rain and mist intervals on an explicit exterior list. Authored weather takes priority. Climate and sound levels are stored in phone-options.txt under the save directory.
- Gear drops retain original stacks until pickup, map exit or reload. Step away and return to collect. A separate pool holds 16 player drops and rejects further manual drops when full. It does not consume the 16 map loot slots. Scripted equipment swaps move displaced gear to storage if the bag is full, or keep it worn if both are full. Stats stage changes until Apply.
- Touch Gear supports weapon and armor books (23, 24, 971, 972), Awakening Emblems (665, 666, 719), sealed emblems (838), sealed books (839, 974-979), skill points (366, 1075) and Dice (811, 812). Fortification uses the existing enchantment service. Failure above the safe range can reset the level to zero. Choose a companion for an eligible rank-one skill. Class seals require a matching member and yield a regular Skill Book.
- Port-specific rules include skill choice and Dice distribution. Dice preserves the five-stat total and Chaos selects the more class-aligned of two distributions. Original probabilities are unverified. Sealed Dice (813) stays in the bag because its description does not identify what it yields.
- Debug builds use local drawable-{ldpi,mdpi,hdpi,xhdpi}/inotia_icon.png under app/src/debug/res when supplied. Artwork is ignored by Git. The package remains com.inotia3.engine and the launcher label is Inotia 3.
- Native checks cover a synthetic obstacle, nearest target, passive hold, item previews, protected drops and isolated save reload. A three-second leader trace replayed with the old threshold gave 7 stopped follower frames at 60 Hz and 15 at 120 Hz. The new rule gave zero at both rates. Extra regression cases cover a solid NPC barrier, two monsters sharing one speaker template, a scripted walker, storage fallback and a simultaneous full manual pool and story drop. Local software-rendered previews checked Status, Settings and the Gear dialogs. Verify physical frame pacing, audio, scene transitions and outdoor visuals in a later device pass.
- Source changes are in engine_core/src/core/{game_app.*,phone_items.inl,phone_pause.inl,carnia_glyphs.hpp}, combat/entity.hpp, world/collision.*, rpg/ground_loot.*, tests/native_check.cpp and the Android app's HUD, engine, manifest and Gradle settings. No additional original binary behavior was verified in this pass.

## Android Beta 0.1

[Release notes](CHANGELOG.md) | [Install and build](targets/android_phone/README.md) | [Phone UI](DESIGN.md)

The beta uses package `com.inotia3.engine`, version `0.1.0-beta`, code **2** and tag `android-v0.1.0-beta`. Earlier entries below are a chronological development log. Their prototype controls, fixed-height viewport and dedicated Android AUTO slot descriptions are historical.

| Area | Current implementation | Evidence and limits |
| --- | --- | --- |
| Android | ARM64, API 24+, GLES 2.0. User-provided APK or ZIP on first launch. | The importer unit test covers resources without the legacy library. The game runs in `libinotia3_android.so`. |
| Timing and display | `frame_clock.hpp` handles frame deltas. Kotlin persists the requested 60/120 FPS and 4x/5x world scale. HUD and menu coordinates remain independent. | Physical pixel steps sampled at 2720 x 1224 on Infinix X6873. Earlier short 120 FPS measurements are specific to that device and build. |
| Touch UI | Separate MENU and SYS, per-member gear and skills, local map pins, world map and a two-quad pixel thumbstick. | Device checks covered representative panels, S3 reload and HUD. Screen coverage is incomplete. |
| Checkpoints | `queueCheckpoint` defers writes to `processCheckpoint` for the bound manual slot. The active hero must be alive, in gameplay and clear of events and active bosses. | Temporary saves exercised boss and quest callbacks, ordinary kills and deletion. Legacy exports remain separate from the I3NS v2 native save. |
| World | Margin painting uses local terrain, cliff transitions, trees and shaded stone. Rendering preserves authored collision and events. | Sacred Tree Ground and Carnian Inn checked on hardware. Other areas may show seams. |
| Combat | Defeat retires the target immediately. The cached frame dissolves for 420 ms or 620 ms for bosses. Quest substitutions retain their NPC. | Local Deep Forest Wolf render checked at 15 ms intervals. Boss visuals and exact legacy timing remain UNVERIFIED. |

### Release qualification

The Android release build is separate from the debug builds exercised on the Infinix. Use the private beta signing identity for compatible updates. The release contains the engine and UI only. Keep imported files, device backups, signing material and local QA captures outside source control and release assets.

The staged source snapshot passed the native suite, the RG DS Plus ARM64 cross-build, Android release importer test and Gradle release lint and assembly. No RG DS hardware or signed APK installation was part of this release check. The Infinix runs the earlier development build.

The signed APK passed zip alignment and Android signature verification (v2 and v3). Its signing certificate matches the development APK. The manifest identifies version code 2, API 24 minimum, target 34 and a non-debuggable release. The sole native library is the ARM64 engine. The archive check found no original game data, save files or keystores.

## Engineering history

## Batch 1 Fixes (Pre-Compile): Story/Quest Softlocks, `EVTSYSTEM_Process` 1:1 Opcodes, & Map 214–220

- **Map 214–220 Pack Fallback (`map.dat.jpg`):**
  - `engine_core/src/shared_assets/asset_formats.hpp/.cpp`: Added `extractMapFromPack()` parsing `u32 count`, `u8 pad`, `count × u24_le endOffsets`, skipping leading `0x00` chunk prefix.
  - `engine_core/src/world/world_map.hpp/.cpp`: Cached `map.dat.jpg` lazily when `m<id>.dat.jpg` is absent; added `refreshMapName()`.
- **`GameDatabase` Helpers:**
  - `engine_core/src/shared_assets/game_database.hpp/.cpp`: Added `reloadMemoryTextForLanguage()`, `isSpecialNpc()` (`NPCINFOBASE[+2] & 0x04`), `isStoryCompanionNpc()` (`& 0x02`), `portalStoneLanding()` (`T86 PORTALINFOBASE`), `randomBossCandidates()` (`MONDATABASE` `(r[27] & 0x40) && int8(r[32]) >= 0`); fixed `isInnNpc()` to accept `fid == 0` (`"Break Time"`).
- **`QuestManager` & Journal Parity:**
  - `engine_core/src/story/quest_manager.cpp`: Removed `meta.endNpcId < 0` wildcard in `onTalkNpc()`; stopped `onEnterMap()` from prematurely completing `completeType 5/6/7` (`QUESTSYSTEM_IsComplete @0x9a88c`).
  - `engine_core/src/core/game_app.hpp/.cpp` & `targets/rgds_plus/src/native_hud_adapter.cpp`: Added `visibleActiveQuestIndices()` filtering hidden `flags & 0x20` quests (`QUESTSYSTEM_GetUserQuestSize @0x9a768`), fixed `completedJournalIds()` FNV-1a cache key, fixed Gold `?` for `completeType == 0` + `!n.alive` overhead badge skip, added Touch Up/Down list scroll arrows in Pause Tab 4 (`pauseQuestListUp`/`pauseQuestListDown`).
- **`EVTSYSTEM_Process @0x87b44` 1:1 Opcodes & Faction:**
  - `engine_core/src/combat/entity.hpp`: Added `Entity::faction` (`CHAR+0x211`: `0=Friendly, 1=Hostile, 2=Neutral`) and `isHostileTo()`.
  - `engine_core/src/story/event_vm.hpp/.cpp`: Added `hasMatchingNpcEvent()`, fixed `op=2` swapped protagonist speaker + `NAMEHIDESYSTEM` `"???"`, `op=5/6/8/73` zero-distance/tile `(0,0)`, `op=15/16` French localization, `op=19/20/28` true no-ops, `op=22` `CHAR_RemoveEffect`, `op=46` screen flash, `op=47` floor item spawn, `op=53` actor faction, `op=56` negative damage `CHAR_AddLife(target, -param32)`, `op=63/64` `NAMEHIDESYSTEM`, `op=70` `CHARSYSTEM_ProduceRandomBoss`, `op=71` safe no-op (`UNVERIFIED`), `op=75` game-clear flag (`UNVERIFIED` popup).
- **`GameApp` Story, Combat 30% HP, Party Swap, WorldMap Warp, & Save Load:**
  - `engine_core/src/core/game_app.cpp`: Decoupled `op=54/55` (`enterEventPartyBlock`/`exitEventPartyBlock`) from Lasiel; generalized `op=49` (`swapMainPlayer`) for `283/39/177/178/0`; implemented `PARTY_IncludeEvent`/`ExcludeEvent` special-NPC eviction & Wait Room handling; fixed `op=33/34/35/39` for persistent `actorType == 1` monsters & EV395 Lydia `60` removal; fixed `op=25` tile-targeted hate, `op=57/58` `onActorEquip` (`668 -> 940/939`), `op=67` target-scoped `max(1, heroLv - 2)`, `op=9 (newState == 3)` reward turn-in; added `checkMonsterLowHpTrigger()` (`CHAR_AddLife @0x78550` 30% HP capture + `type=6` event); unified all 3 WorldMap warp paths into `triggerWorldMapWarp()` + `canWorldMapWarp()` using `T86 PORTALINFOBASE` / portal stone; fixed `interactNearestNpc` brace-less `if` & full-bag fallthrough; reordered `loadSlot()` to restore `events_` before `restoreDeliveries`; guarded `mode_ = AppMode::Cutscene` with `if (events_.active)`; reset `events_` & `portalCooldownSec_` in `init()`.
- **New `UNVERIFIED` Items (Batch 1):**
  - `op=70` clear-tier difficulty global at `0x84eb4` in `CHARSYSTEM_ProduceRandomBoss`.
  - `op=71` ending portrait overlay objects (`EventObjectSystem_Add @0x88bd2`).
  - `op=75` clear-data `POPUPMSG_CreateYesNO` dialog (`@0x88d52`).
- **Build Status:** **NOT compiled yet** (awaiting explicit user approval per `inotia3-rgds-porting` No Auto-Compile guardrail).

## Phases 1-6 Parity & Fixes Summary (Pre-Compile)

### Phase 1: Stats/HP/MP/EXP (#19), Backpack/Equip (#14), Pause Menu (#4), Out-of-Combat Regen (QoL #1)
- `engine_core/src/shared_assets/game_database.hpp/.cpp`: Added `isItemStackable()`, `isQuestItem()`, `isTwoHandedWeapon()`, `isDualWieldWeapon()`, `maxCharacterLevel()` (`CONSTBASE[0]=110`), `itemComputedStats()`, and sealed/dual-wield checks in `canEquipItem()`.
- `engine_core/src/combat/stats_formula.hpp/.cpp`: Added `effectivePrimary`, `FORMULABASE[0]` curve in `nextExpForLevel()`, `st.itemId == itemId` guards, `STATUSBASE` `r[0] & 0x7Fu` masking, `state 10` speed halve, and `a[15]` magDef folding (`UNVERIFIED`).
- `engine_core/src/rpg/inventory.hpp/.cpp`: Added `kMaxStackSize = 99`, atomic `addItem`/`addItemStack`, summed `itemCount()`, atomic multi-stack `removeItem()`, `removeBagIndex()`, and atomic `equipBagIndex()`.
- `engine_core/src/core/game_app.hpp/.cpp` & `targets/rgds_plus/src/native_hud_adapter.cpp`: Fixed double-stacking/dead-member/immortal bugs, strict consumable dispatch, Lasiel prologue equip save/restore, `grantExpToParty()`, silent out-of-combat HP/MP auto-regen (`>= 10.0s`, `~4.4%/s`), and 6-tab Pause Menu layout/hitboxes/contrast.

### Phase 2: Walk Stutter (#5), 2nd-Screen Delay (#15), L1/L2/R1/R2 (#16), Swap Screen (#17), Display Menu (#22)
- `engine_core/src/world/world_map.hpp/.cpp`: Logical-pixel camera snapping and dynamic `viewHeight_`.
- `targets/rgds_plus/src/rgds_render2d.hpp/.cpp`: Opaque texture scan, fast opaque `memcpy` and scanline-deduped scaled blit.
- `targets/rgds_plus/src/dual_screen.hpp/.cpp`: `ViewportPreset { NativeFull, CloseZoom, Classic32 }`, `ScaleFilter { PixelCrisp, SoftSmooth }`, removed routine `EBUSY -> SETCRTC` stall, safe `setSwapped()` wait on both CRTCs.
- `targets/rgds_plus/src/input_rgds.hpp/.cpp`: Dual evdev touch probing, held-touch tracking, trigger hysteresis, raw-button fallback, and conflict-free L1/L2/R1/R2 mapping.
- `targets/rgds_plus/src/hud_bottom.hpp/.cpp` & `main_rgds.cpp`: High-precision `dt`/FPS, atomic `saves/display.cfg` persistence, `#include <unordered_map>` added, replaced legacy `480x320` presets with `Native 1x` / `Close Zoom` / `Classic 3:2`, `Pixel Crisp` / `Soft Smooth`, `Swap Screens (R2)`, and `FPS HUD` toggle; updated `HelpGuidePanel`.

### Phase 3: Skill VFX (#1), Mob Aggro (#2), Party Auto-Target (#21), Mob HP Bar (#3)
- `engine_core/src/shared_assets/game_database.hpp/.cpp`: Added `MonsterDataInfo::monFlags` (`0x01` passive, `0x02` immobile), separated `actHitSfxId` (`ACTDATABASE[+28..29]`) from visual effect IDs, disabled `UNVERIFIED` `r[25]` (`castEffectId3`), added `faceOffsetForChar()`, and `ambientSfxFilename()`.
- `engine_core/src/assets/sprite_pack.hpp/.cpp`: Implemented `p[2]` opacity (skip 0), `(p[9]&0x1F)*10` scale %, blend modes `0x80` Screen / `0x40` Multiply / `0x20` HardLight, `negateFrameDxOnFlip=true` for effects, and expanded effect canvas to `320x320`.
- `engine_core/src/combat/entity.hpp`: Added `monFlags`, `baseSightHalfTiles`, `returningHome`, `fleeTicks`, `targetLockSec`, `lastSpriteAnchorY`.
- `engine_core/src/core/game_app.cpp`: Fixed `EFFECTINFOBASE` `flags & 0x04` (not additive), removed `castEffectId3` / `sk.effectId` fallback VFX, added `110%` hate switch hysteresis, fixed dead-code leash bug (`returningHome`), enforced passive/immobile flags and Manhattan half-tile sight range, removed raw red overhead HP bars on monsters, and added dynamic Quest `!`/`?` height (hidden in Cutscene).

### Phase 4: Dialog Portrait (#9), Smooth Transition (#10), NPC Move (#11), Quest Icon (#13), Interactables (#20), Audio (#12)
- `engine_core/src/core/platform_ifaces.hpp`: Added default virtual `playAmbient()` / `stopAmbient()` on `IAudioSink`.
- `engine_core/src/shared_assets/game_database.cpp`: Strict `portraitIconForChar()` (returns `-1` on miss for `ctype != 0`, zero wrong-portrait fallback).
- `engine_core/src/story/event_vm.hpp/.cpp`: Default/reset `activePortraitIdx = -1`, removed `getHeroClassId()` fallback for NPC/mob speakers, added `portraitIdx` param on `startCutscene()`, added `waitingForMove` yield on `op 3/27/48` and `resumeAfterMove()`.
- `engine_core/src/world/world_map.cpp`: Calls `stopBgm()` when `bgmId == 255` and triggers `playAmbient()` / `stopAmbient()` from `info.ambientSfxId`.
- `engine_core/src/core/game_app.cpp`: Starts map BGM and ambient in `startNewGame()`.
- `targets/rgds_plus/src/audio_manager.cpp`: Allocated 32 channels, reserved channel 0 for looping ambient, fixed first-play SFX drop on `preloadInFlight_`, added channel-1 steal fallback.

### Phase 5: Class Select (#6), Title Screen (#7), World Map Glare (#8)
- `engine_core/src/shared_assets/game_database.cpp`: Fixed `WORLDMAPBASE` row parse (`r[0]=targetMapId`, `r[1..4]=neighbors`, `u16(r+5)=x`, `u16(r+7)=y`).
- `engine_core/src/world/world_map.cpp`: Fixed weather types 2 & 3 (`i_ui[161]/[162]`) from white additive blobs to `(0,0,0,alpha)` darkening masks with normal alpha blend.
- `engine_core/src/core/game_app.cpp`: Removed overlapping `"START (A)"` text over `UI1[63]` Continue button in Class Select, and replaced yellow glare tint `{255, 240, 190}` on `worldmap_focus.png` with neutral `{255, 255, 255, 175..215}` normal blend.

### Phase 6: Android Single-Screen HUD Overhaul (#18 Critical, `targets/android_phone/` ONLY)
- `NativeEngine.kt`, `GameGLSurfaceView.kt`, `jni_bridge.cpp`: Forwarded display `density`, guarded `0x0` in `updateSafeInsets`, called `nativeOnPause()` synchronously before `super.onPause()`, removed per-move lambda allocations in `onTouchEvent()`.
- `android_hud.hpp/.cpp` & `android_engine.hpp/.cpp`: DPI-aware layout (`>= 48dp` targets), floating Digital Analog Joystick (14% deadzone ramp, lower-left quadrant, zero D-Pad arrows), circular `74dp` ATK button + 2 concentric arcs of `48dp` skill sockets, removed `btnBack_` from Gameplay, auto-hide in non-gameplay modes with only discreet `SYS` (Title) and `SKIP` (skippable Cutscene).

### Round 2 Parity & Android UX Polish (12 Items)
- **Backpack/Recipe Removal (#11):** `engine_core/src/shared_assets/game_database.hpp` `isBackpackItem(id)` updated to `(id >= 1 && id <= 4) || (id >= 639 && id <= 641)` (blocks `Handbag`, `Small Bag`, `Backpack`, `Infinity Bag` + 3 recipes; preserves quest item `553 Peddler's Bag`).
- **Active vs Passive Skill Audit (#9):** `engine_core/src/shared_assets/game_database.cpp` now classifies `sk.isPassive = (trainCategory != 0);` (verified against `SKILLTRAINBASE` T32 — all 6 classes have exact 8 Active + 8 Passive, fixing Arch Mage `Summon Golem` `actId=95` Active / `Golem Master` `actId=109` Passive); removed unused `actType`.
- **Consistent Zoom (#2):** `engine_core/src/world/world_map.cpp` clamps `viewH` consistently across maps/interiors (`android_engine.cpp` sets `248.0f`), centering narrow maps without stretching; removed unused `mapW`/`mapH`.
- **Enterable Area Markers (#3):** `engine_core/src/core/game_app.cpp` adds subtle animated clustered portal/doorway floor pads + bobbing chevrons.
- **Unified Bubble & Quest Typography (#7, #8):** `drawBubbleFrame` adds `tailOnTop`; `drawStoryDialog` uses uniform `size = 1`, `lineStep = 13.0f`, pointing tail toward on-screen speaker; `android_hud.cpp` `renderQuestModal` uses uniform word-wrapped `drawTextScaled`.
- **Touch Mode Controller Hints Hidden (#10):** Added `ViewportConfig::showControllerHints`; `android_engine.cpp` dynamically syncs on touch/key/analog; guarded remaining prompts in Title, Class Select, World Map, Shop/Storage, Mixture, GameOver, Pause Menu, Help, and Map modals.
- **Lively Original Title Screen (#12):** `game_app.cpp` matches `TITLE_Draw @0xbb154` (gentle `MainMenu.png` forest sway, twinkling golden motes/leaves, rotating `Title.png` rune circles, orbiting glow drawn ON TOP of logo).
- **Android HUD Declutter, Swap & Original Sprites (#1, #4, #5, #6):** `gpu_ui_assets.hpp/.cpp` packs original `UI.png` Attack rune, press glow, Talk bubble, and `UI1.png` weapon silhouette; `android_hud.cpp` swaps Minimap (LEFT) ↔ Party/HP (RIGHT), keeps only `MENU`+`SYS` on field (Auto/Speed/Quest in `SYS`), uses circular blended `PG A`/`RUN` medallions with `.roundHit()`, and aligns `renderMapModal` markers via `computeMinimapFitRect()`.
- **Verification:** `inotia3_native_check resources/assets/common/game_res` **PASS (exit 0)**; persistent-keystore Android Debug APK built & verified live via USB Debugging on `143352557S109082` (`Infinix_X6873`, `2720x1224`) with saves preserved (`native_slot1.sav`, `save0.dat`), zero crashes, and subagent visual audit PASS (`01_title.png`, `02_system_modal.png`, `03_gameplay_hud.png`, `08_map_modal.png`).
- **RG DS+ (`inotia3_rgds.aarch64`):** NOT compiled (awaiting explicit user approval).

### Round 3 Forged-Iron CSS Redesign, Zero Black Bars & Touch Polish (9 Items)
- **Permanent Handbag/Backpack Block (#1):** Closed all 5 remaining drop/load paths (`GroundLootSystem::spawnDrop`, `GameDatabase::rollMonsterDrops` T74 `DROPMISCBASE` with 4-try retry, Magic Spring `type == 3`, `openTreasureChest`, ground pickup re-drop guard, and `loadSlot` `pendingQuestItems_` scrub).
- **Opsi A Zero Black Bars on ALL Maps (#2) & Force Widescreen (#8):** `WorldMap::computeWorldView` clamps `viewW <= mapW` and `viewH <= mapH` (0px black bars on every map/interior); `MainActivity.kt` uses `LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS` on API 30+; removed `Classic 3:2 Fit` / `viewportMode` from Android (`android_hud.hpp/.cpp`, `android_engine.hpp/.cpp`) and removed `Wide Fill` / `Classic 3:2 Fit` buttons from `System Modal`.
- **Rune-Only Basic Attack (#3) & Remove TALK/NEXT (#4, #9):** Removed weapon icon/silhouette overlay from `btnAtk_` (keeps original star/rune with press glow via `atkPointerId_`); removed `btnTalk_` / `talkAvailable_` / NPC proximity loop; removed `btnNext_` & `LOCKED` button in cutscene dialogs (tap anywhere to advance; `SKIP` shown only when skippable).
- **Total Carnia Forged-Iron CSS Redesign (#5, #6) & Typography (#7):** Removed legacy `carnia::paper` (`UI1 {2, 153, 385, 240}`) & `Quest.png {67, 11, 280, 304}` sprites from all menus (Title Save Picker, Class Select, Shop/Storage, Mixture, GameOver, Pause Status/Equip/Skill/Party/Quest/System) in favor of `ironPanel`/`ironInset` tokens (`design-tokens.css` / `ui-base.css`); added auto-clamping inside `centerLabel()`; fixed all overflow widths across Skill/Equip/Party/Status; replaced integer scale jumps in Android `System`, `Quest Log`, `Map`, `Help`, and Active Buff chips with crisp float `drawTextScaled`.
- **Skills & Tooling:** Installed `game-ui-ux` (`.agents/skills/game-ui-ux`); verified `@ludoai/cli` `0.5.0` via `npx` (`LUDO_API_KEY` not set yet).
- **Verification:** `inotia3_native_check resources/assets/common/game_res` **PASS (exit 0)**; Android Debug APK **BUILD SUCCESSFUL** with zero new warnings; live `adb install -r` on `143352557S109082` verified `03_gameplay_hud.png: 2720x1224 leftDark=0 rightDark=0` and zero crashes.
- **RG DS+ (`inotia3_rgds.aarch64`):** NOT compiled (awaiting explicit user approval).

### Round 4 Ludo AI + `game-ui-ux` Audit & Forged-Iron 2nd-Screen Cleanup
- **RG DS+ 2nd Screen (`targets/rgds_plus/`):** Removed `Ornament::Paper` from `ui_assets.hpp/.cpp`; converted `deck::Paint::folio()` and all 6 call sites (`renderJournal`, Pause Skill detail, `renderPauseEquipTab`, `renderTitleDeck`, `renderChronicle`, `renderShopDeck`) in `hud_bottom.cpp` to dark **Carnia Forged-Iron** with light inks (`#F5ECD8` / `#F2C258` / `#CBB99B`).
- **Android & Core (`engine_core/`, `targets/android_phone/`):**
  - `android_hud.cpp` (`renderQuestModal`): clean `"..."` ellipsis truncation on long quest titles in left list.
  - `game_app.cpp` (`pauseTab_ == 2` Skill detail): 5-line clipped viewport with smooth `animTime_` auto-scroll (`2.5s` hold at top/bottom) so long skill descriptions never clip mid-sentence.
  - `gpu_ui_assets.hpp/.cpp`: removed dead `drawWeaponSilhouette` & `drawTalkBubble`, compacted ornament atlas from `7×4` to `5×5` (`520×520`).
  - `artifacts/ui-redesign/mockups/ui-base.css`: updated `.parch-folio` note to reflect Forged-Iron runtime standard.
- **Ludo AI Status:** `@ludoai/cli` `0.5.0` installed globally, `ludo` MCP registered in `~/.gemini/config/mcp_config.json`; offline `ludo toolbox` (`asset manifest`, `image info`, `image palette`, `image contact`) used for full 224-sprite & 10-screen audit. Browser device login code `WTMT-NLPD` is pending user approval at `https://app.ludo.ai/cli?code=WTMT-NLPD`.
- **Verification:** `inotia3_native_check resources/assets/common/game_res` **PASS (exit 0)**; Android Debug APK **BUILD SUCCESSFUL** (zero new warnings); live `adb install -r` verified zero crashes.
- **RG DS+ (`inotia3_rgds.aarch64`):** NOT compiled (awaiting explicit user approval).

### UNVERIFIED Items
- Exact `a[15]` armor MDEF merge formula into `a[16]` in `libgame.so`.
- `ACTDATABASE[+25]` (`r[25]`) usage in `CHAR_ProcessAction` (disabled for now).
- `MONDATABASE[+27]` bits `0x04..0x40`.
- Remaining special item IDs inside `CHAR_UseItem`.
- Exact `g_nGlobalFrame` tick rate across all scenes.
- Custom mercenary `costumePaletteId` overrides.

---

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
  docker run --rm -v "d:/Inotia 3:/work" -v inotia3-debug-signing:/root/.android -v inotia3-gradle-cache:/root/.gradle -w /work/targets/android_phone inotia3-android gradle :app:testDebugUnitTest :app:assembleDebug --no-daemon --max-workers=2
  ```

### Status Workspace Saat Ini
- **Commit baseline:** `29e94b8` (`feat: initial cleanroom C++17 Inotia 3 rewrite (Phase 1-4)`) — lulus `inotia3_native_check` (5/5).
- **Working tree:** Terdapat modifikasi uncommitted dari batch paritas terbaru (Title/Role/Map/VFX/Battle/Mob 1–4 BPP/Audio/Android/RK3566/Mode C audit).
- **Binary lokal:** `targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` (`2,715,576 B`, gitignored). Sesuai aturan proyek, **jangan auto-compile** tanpa persetujuan eksplisit user.

---

## 19. Sprint 1 — Phase RE-1 (Tasks 1–4, Branch `feat/libgame-100-cpp-rewrite`, Pre-Compile)

1. **Task 1 — Layer-0 `MapFeature` Solid Collision (`collision.hpp/.cpp`, `native_check.cpp`):**
   - Implemented `CollisionGrid::isBlockedByMapFeature()` matching `CHAR_IsBlockedFromMapFeature @ 0x075118` + `UTIL_IsBlockedAsBlock @ 0x0b1efa` (Layer 0 only, radius `16px`, blocks only when moving closer to prop center to prevent entrapment).
   - Added anti-entrapment assertion in `native_check.cpp`.
2. **Task 2 — Original Quest Icons & Target Ring (`sprite_pack.hpp/.cpp`, `game_app.cpp`):**
   - Added `SpritePack::infoStateSpriteId()` (`UI_GetInfoStateSpriteID @ 0x0a76c8`, table `@ 0x11fd20`: `[72, 70, 73, 71]`) and `SpritePack::decodeUiSprite()`.
   - Replaced primitive target ring (`GAMEPLAY_DrawFocus @ 0x063964`: `i_ui` chunk `69`) and overhead `!`/`?` badges (`CHARSYSTEM_GetInfoStateFromQuest @ 0x0849cc` + `UI_GetInfoStateSpriteID`) with original cached `i_ui` sprites (`packKind = 19`).
3. **Task 3 — Exact `GRP_FilterAlpha25/50` Shadow Blending (`sprite_pack.hpp`, `world_map.cpp`):**
   - Added inline `grpFilterAlpha25()` (`@ 0x06bce2`) and `grpFilterAlpha50()` (`@ 0x06bcf0`) and updated `WorldMap::bakeStaticGround()` shadow pass to exact `grpFilterAlpha50`.
4. **Task 4 — Real `CharState::Dead` & Party Wipe Popup (`game_app.hpp/.cpp`, `native_check.cpp`):**
   - Removed the `target->hp = maxHp / 2` auto-revive placeholder; dead heroes enter `CharState::Dead`, switch active leader if another ally lives, and enter `AppMode::GameOver` on party wipe (`WIPEOUT_GoToTheWipeOut @ 0x066ac8`).
   - Added `isPartyWiped()`, `handleWipeOutAction()` (`kResurrectionScrollItemId = 880u` from `DrawWipeOutPopupResurrection @ 0x066480`), `UI1[1]` parchment popup render, and `getTopCursorOverlay()` sync.
   - Added WipeOut anti-softlock assertion in `native_check.cpp`.

#### Remaining `UNVERIFIED` Items
- Fallback projectile effect IDs (`40` magic / `47` physical) when `castEffectId3 < 0`.
- Phases RE-2..RE-4 (`MAPITEMSYSTEM_*`, `WEATHERSYSTEM_*`, `GAMESTATE_*Store`, `MIXSYSTEM_*`, `MERCENARYSYSTEM_*`, `ITEMSYSTEM_*`/`SAVE_SaveItem`, `CHARBOSS_*`, `MultiShot`/`ArrowRain`/`CrazyRush`, `CHAR_GetAttr(0x25)`).

---

## 20. Sprint 2 — Phase RE-2 (Tasks 5–6, Branch `feat/libgame-100-cpp-rewrite`, Pre-Compile)

1. **Task 5 — Ground Loot Drops, Pickup Messages & Dead Mercenary Tombstones (`ground_loot.hpp/.cpp`, `CMakeLists.txt`, `game_app.hpp/.cpp`, `native_check.cpp`):**
   - Cleanroom fixed-size port of `MAPITEMSYSTEM_*`: `kMaxMapDrops = 16` (`MAPITEMSYSTEM_Create @ 0x093fa4`, oldest-slot eviction matching `GetOldestSlot @ 0x093a38`), `kDeadMercenaryItemId = 0x022Fu` (`AddDeadMercenary @ 0x093e88`), `kMaxTombstones = 8`, `kMaxLootMsgs = 6`.
   - `clearMapDrops()` (`MAPITEMSYSTEM_Unload @ 0x093ec8`) clears transient map drops on warp while preserving dead mercenary tombstones per `mapId`.
   - Monster drops spawn visibly on the ground using original `Item1.png` / `Item2.png` icons (`MAPITEMSYSTEM_Draw @ 0x093c40`), auto-pickup within `18px` (returning item to ground if bag is full), and display timed pickup messages.
   - Added focused pool cap (16) and tombstone persistence assertions in `native_check.cpp`.
2. **Task 6 — Weather Particle Renderer (`world_map.hpp/.cpp`, `game_app.cpp`):**
   - Cleanroom fixed-size port of `WEATHERSYSTEM_*` (`kMaxWeatherParticles = 32`, `WEATHERSYSTEM_Create @ 0x093808`, `Add @ 0x0938a8`, `Process @ 0x093978`, `Draw @ 0x0938d8`, `WEATHER_Draw @ 0x09376c`).
   - Uses original `i_ui.dat` chunks `159..162` (`0x9f..0xa2`) lazy-decoded once per weather type with zero per-frame allocations.

#### Remaining `UNVERIFIED` Items
- Primitive tombstone marker rect (`12×12`) until original fallen mercenary sprite `CHAR_DrawEx(..., 0x75)` is wired in Phase RE-3 (`MERCENARYSYSTEM`).
- Phases RE-3..RE-4 (`GAMESTATE_*Store`, `MIXSYSTEM_*`, `MERCENARYSYSTEM_*`, `ITEMSYSTEM_*`/`SAVE_SaveItem`, `CHARBOSS_*`, `MultiShot`/`ArrowRain`/`CrazyRush`, `CHAR_GetAttr(0x25)`).


## 21. Sprint 3 / Phase RE-3 Pre-Compile (Tasks 7–10)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Task 7 (`ShopSession` & Pricing):**
  - New: `engine_core/src/rpg/shop_mixture.hpp/.cpp`
  - Verified static disassembly from `libgame.so` (NDK 26 `llvm-objdump`):
    - `DEALSYSTEM_MakeSaleList @ 0x085d60` (up to `50` / `0x32` sale slots)
    - `DEALSYSTEM_MakeSale @ 0x085a08` (`DEALINFOBASE` Table 23: `u16[+0]` npcId, `u8[+3]` mode `0/1/2`, `u16[+4]/u16[+6]`, skip `ITEMDATABASE[+6] & 0x40`)
    - `ITEM_GetPrice @ 0x08e258`, `ITEM_GetBuyPrice @ 0x08e398` (stall `2.5x`), `ITEM_GetSellPrice @ 0x08e388` (`(base * 4) / 17`)
  - Wired into `GameApp::openShop()`, `tick()`, `render()`, `getTopCursorOverlay()`, and `targets/rgds_plus/src/native_hud_adapter.cpp` (`gameState = 4`) for `computeBottomHudHash()` sync.

## 22. Phase 13A..13E Pre-Compile Batch
- **Plan Doc:** `docs/superpowers/plans/2026-12-25-phase13-parity-and-ui-fixes.md`
- **Modified Core:** `game_database.{hpp,cpp}`, `event_vm.{hpp,cpp}`, `entity.hpp`, `native_save.hpp`, `collision.{hpp,cpp}`, `world_map.cpp`, `ground_loot.{hpp,cpp}`, `engine_types.hpp`, `game_app.{hpp,cpp}`.
- **Modified Targets:** `targets/rgds_plus/src/audio_manager.cpp`, `targets/android_phone/app/src/main/cpp/{gpu_ui_assets.cpp,android_engine.hpp,android_engine.cpp}`.
- **Verified `libgame.so` parity applied:** `CHARLOCSYSTEM_Add @0x836b0` (`op=34 hi` pose), `CHARSYSTEM_GetCharacterBlock @0x76234` + `CHAR_GetAreaRect @0x75948` (T38/T39 anti-entrapment solid NPC collision), `WEATHER_Draw @0x9378c` (`GRP_FilterOverlay`), `PARTY_AddExperience @0x991ec` / `PARTY_AddExp @0x99140`, `CHARSYSTEM_DropItem @0x84624` (T71 `DROPINFOBASE` + ground gold), `CHAR_UpdateInfoState @0x7ae30` (`infoState=4`), `GAMEPLAY_GoMapLink @0x6350a`.
- **Phase 13-Fix + 13D-UI + 13E-UI (`artifacts/ui-redesign/renders` 1:1):** Fixed `m.eventCombatant` typo, added `POS1` optional save tail + persistent NPC pose hold in `renderEntities`, rendered `carnia::pile` gold drops, added `ambientPlayer: MediaPlayer?` in `AndroidAudioEngine.kt`, decoupled skill binding from modal with clear error/success toasts, added 6 GPU primitives (`drawGradientRectV`, `drawRadialCircle`, `drawDashedRing`, `drawCooldownSweep`, `drawBrassDivider`, `drawRivets`), upgraded Android HUD (dashed compass joystick, radial cooldown sweep, `+` empty orb, `RUN` toggle pill, emerald `.badge-pos` `"Saved"` badge, `AUTO` slot 4 Save guard, compact toast Y fix), and wired `input.sprint = hud_.isRunActive() || btnBHeld_`.

- **Task 8 (`MixtureSession`):**
  - Uses `MIXTUREBASE` Table 24 (51 × 29 B) verified offsets: `+0x04` resultItemId, 5 ingredient slots `{0x0a,0x0c}`, `{0x0d,0x0f}`, `{0x10,0x12}`, `{0x13,0x15}`, `{0x16,0x18}` (`i16[+0x16] >= 0` = special recipe).
  - Atomic `canCraft()` check before consuming ingredients or granting result.
  - Wired into `GameApp::openMixture()`, `tick()`, `render()`, `getTopCursorOverlay()`, and `native_hud_adapter.cpp` (`gameState = 5`).
- **Task 9 (`MercenaryManager`):**
  - New: `engine_core/src/rpg/mercenary_manager.hpp/.cpp`
  - Fixed-size 15-slot reserve wait room (`MERCENARYSYSTEM_Create @ 0x09461c`: `0xc0` bytes = 16 × 12 B total = 1 hero + 15 reserve).
  - `recruitFromSoul()`, `swapWithParty()`, `dismiss()`, plus `reviveNearestTombstone()` in `GameApp::interactNearestNpc()` consuming `kResurrectionScrollItemId` (`880u`).
  - Pause Tab 3 renders `Wait Room: X/15`.
- **Task 10 (Item Grade/Options/Enchant & Legacy `SAVE_SaveItem`/`SAVE_LoadItem`):**
  - Extended `ItemStack` in `inventory.hpp/.cpp` with `uid`, `grade`, `enchantLevel`, `optionCount`, `options[4]`, `metaBits`, `packLegacyFlags()`/`unpackLegacyFlags()`, `equippedItems`, `addItemStack()`, `rollItemGrade()`, `rollItemOptions()`, `enchantItem()`.
  - Added `NativeSave::serializeLegacyItem()` & `deserializeLegacyItem()` (`1 + 14 + 3 * optCount` bytes, `0x00` for empty) and wired into `saveOriginalSaveDat`/`loadOriginalSaveDat` Block 3.
- **Tests:** Added Phase RE-3 assertions to `engine_core/tests/native_check.cpp`.

### Unverified / Remaining Items
- `GameDatabase::isMixtureNpc()`: exact `NPCFUNCBASE` enum ID for Fusion Machine is `UNVERIFIED` (uses name heuristic).
- `GameDatabase::isMercenarySoulItem()`: exact `ITEMCLASSBASE` ID for mercenary soul/seal items is `UNVERIFIED` (uses name heuristic).
- `MercenaryManager` reserve slots are cleared on `startNewGame()`/`loadSlot()` and not yet persisted in the `I3NS` v2 tail.


## 22. Sprint 4 / Phase RE-4 Pre-Compile (Tasks 11–13)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Tasks 11 & 12 (`BossAi` & Multi-Part Boss Draw):**
  - New: `engine_core/src/combat/boss_ai.hpp/.cpp`
  - Added `GameDatabase::monsterSkillsFor()` (`MONDATABASE[+0x1c]` -> `MONSKILLTYPEBASE[+0/+2]` -> `MONSKILLBASE[+0]`).
  - Added fixed-size boss runtime state to `Entity` (`bossState`, `bossAiCooldown`, `bossSkillCooldowns[4]`, `bossTetherTargetId`, `isBoss`).
  - `BossAi::classify()` maps all 49 verified monster IDs from `CHARBOSS_ProcessAIOnCombat @ 0x08116c` to 23 dedicated named handlers + `DarkAddPart` (`314`/`317` casting `actId = 0x85`).
  - `GameApp::executeBossSkill()` handles single/AoE boss attacks, stuns, `CharState::Dead` + tombstone + `AppMode::GameOver` cleanly.
  - `GameApp::drawBossInternalDarkness()` implements 1:1 `CHARBOSS_DrawInternalDarkness @ 0x08007c` (3 jittered `RGB(64,64,64)` tether lines) using `IRender2D::drawRect()` segments (zero `IRender2D` signature change).
  - Multi-part `displayType == 5` bosses fall back cleanly to `getEntitySprite(ms.packIdx, ms.animIdx, ...)` instead of red placeholders.
- **Task 13 (Special Skill Trajectories & `CHAR_GetAttr(0x25)` Speed Modifiers):**
  - Added `computeMoveSpeedPct(const Entity&, const GameDatabase&)` in `stats_formula.hpp/.cpp` (`0.5x` on Slow/Freeze debuff per `CHAR_GetAttr(0x25) @ 0x07807c`, `+0.25x` on Haste/Speed buffs).
  - Wired into hero and monster movement in `GameApp::tick()`.
  - Added `MultiShot` (`CHAR_ProcessMultiShot @ 0x07a758`, up to 8 targets cycling volley), `ArrowRain` (`CHAR_ProcessArrowRain @ 0x07ec1c`, 3×3 grid `42 px` spacing + AoE), and `CrazyRush` (`CHAR_ProcessCrazyRush @ 0x07edac`, 48 px / 3-tile collision-safe dash + strike) inside `GameApp::castShortcutSlot()`.
- **Tests:** Added Phase RE-4 assertions to `engine_core/tests/native_check.cpp`.

### Unverified / Remaining Items
- `MONSKILLBASE[+1..+8]` cooldown/chance sub-columns are `UNVERIFIED` (safe defaults `cooldownSec = 4`, `chancePct = 50`).
- Exact `actId` constants for `ArrowRain` / `CrazyRush` are matched by name heuristic (`UNVERIFIED`); `MultiShot` uses verified `actId = 62` (`0x3e`).


## 23. Sprint 5 / Phase RE-5A, RE-5B & RE-5C Pre-Compile
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **RE-5A (Verified Tables & Persistence Prep):**
  - Replaced `isMercenarySoulItem()` heuristic with exact `ITEMSYSTEM_IsMercenarySeal @ 0x08ed10` (`30, 31, 857, 980..985`).
  - Added `isBlessedMercenarySeal @ 0x08fbc4` (`857, 980..985`), `isRecipeBookItem @ 0x08ed38` (`32`), `isSkillBookItem @ 0x08ed70` (`366`).
  - Added `npcFuncIds()` / `npcFuncType()` / `npcFuncLabel()` using `NPCFUNCLINKBASE` (Table 48) + `NPCFUNCBASE` (Table 46) per `NPCSYSTEM_MakeFunctionList @ 0x098ac2`, and wired `isMixtureNpc()`, `isInnNpc()`, `isStorageNpc()`.
  - Updated `MonsterSkillEntry` / `monsterSkillsFor()` to verified `MONSKILLBASE` offsets (`+0` actId, `+2` delayTicks, `+6` shoutTextId, `+8` shoutFlag).
  - Added `Inventory::storage` (`kMaxStorageSlots = 40`), `depositToStorage()`, `withdrawFromStorage()`.
- **RE-5B (Repair, Enchant, Storage, Inn, WorldMap & Remaining `EventVm` Opcodes):**
  - Extended `ShopSession` with 3 tabs (`Buy`, `Sell`, `Repair/Enchant`) and `openStorage()` (`Deposit`/`Withdraw`): `ITEM_GetRepairPrice @ 0x08d342` (`50G` flat), `ITEMSYSTEM_Repair @ 0x08da04` (`34 -> 35`).
  - Added `AppMode::WorldMap` backed by `WORLDMAPBASE` (Table 54, `WORLDMAP_GetNextFocusID @ 0x066b34`) and original `sprites_.worldMap()`.
  - Added `EventVm` handlers for opcodes `19, 22, 47, 53, 63, 64, 70, 71` plus explicit safe handlers for `20, 29, 39, 59, 60, 74, 75`.
  - Updated `targets/rgds_plus/src/native_hud_adapter.cpp` (`gameState = 6` for `WorldMap`, `uiViewState = shop().tabMode() + 1`).
- **RE-5C (Full Save Persistence):**
  - Added backward-compatible `IRE5` (`0x35455249u`) tail to `I3NS` v2 saving extended `ItemStack` options/enchant/grade, `storage`, all 15 `reserveMercenaries`, `recipeBookBits[7]`, and `worldMapVisited[256]`.
  - Implemented Block 6 (`ETC`) 1:1 with `SAVE_SaveETC @ 0x09da10` / `SAVE_LoadETC @ 0x09da88`.
- **Tests:** Added RE-5A/B/C assertions to `engine_core/tests/native_check.cpp`.

### Unverified / Remaining Items
- `WORLDMAPBASE[+5..+8]` exact pixel coordinate scaling is `UNVERIFIED` (clamped to `worldMap()` image bounds on render).

## 24. Live Hardware Bugfix Pass (Bugs 1–8) Pre-Compile
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Bug 1 (Story locking & quest gating):**
  - Removed backwards `QUESTLINKBASE[+2]` `nextQuestId` auto-accept in `GameDatabase::questRewards()` (1:1 `QUESTSYSTEM_IsReadyToBegin @ 0x09a7c8`).
  - Restricted quest turn-in in `GameApp::interactNearestNpc()` to strict `meta.endNpcId == n.refId` (removed `endNpcId < 0` wildcard).
  - Blocked `openWorldMap()` and World Map warps during `prologueBlockActive_` / `eventCombatActive_`, and tracked `worldMapVisited_` on legitimate map loads.
  - Added hero pushback (`hero.pos = hero.prevPos`) when story-gate events trigger at portals, plus `displayType == 0` barrier proximity check (`<= 16 px`).
- **Bug 2 (Light-blue rectangles & World Map UI):**
  - Removed the `{90, 175, 230, 255}` debug rectangle fallback in `GameApp::render()` NPC loop.
  - Matched `CHAR_DrawEx @ 0x077be0`: `displayType < 0` draws nothing (invisible trigger/blocker), `displayType == 0` uses `i_npc.dat` (pack `7`, `isGlobalChunkIdx = true`), and `displayType == 1..4` uses `NpcAbilityData` class/weapon/offhand.
  - Polished `AppMode::WorldMap` with framed header/footer bars, pulsing selection ring, current-map indicator, and clear visited/locked markers.
- **Bug 3 (Monsters in wrong places):**
  - Deleted the synthetic 4-monster fallback loop in `GameApp::populateMapEntities()` so maps without `m*.dat` monster spawners stay empty.
  - Kept exact `m*.dat` spawn tile coordinates when walkable (falling back to `findNearestWalkable` only if blocked).
- **Bug 4 & Bug 5 (Pause Menu, Class Select, & Passive Skills):**
  - Loaded BOTH Active and Passive skills per class in `GameDatabase::rebuildTextCaches()` (1:1 `SKILLUI_MakeInfoEx @ 0x0b0540`, `tr[2]`: `0=active, 1=passive`), added `passiveSkillsForClass()`, `allSkillsForClass()`, and `evalPassiveSkillBonus()`.
  - Wired passive skill bonuses into `GameApp::recomputePartyStats()` and refreshed stats immediately inside `learnOrUpgradeSkill()`.
  - Redesigned Pause Tab 2 (`Skill`) into side-by-side `ACTIVE` and `PASSIVE` 2×4 panes (1:1 `SKILLUI_Draw @ 0xb0208`) with full D-pad cross-pane navigation and synchronized `getTopCursorOverlay()`.
  - Polished `renderPauseMenu()` (`drawRoundRect` warm dark fill inset 12 px, un-squashed bottom 6-tab bar) and `AppMode::ClassSelect` corner inset.
- **Bug 6 (Skill & attack animations):**
  - Added `GameApp::resolvePartyAnimParams()` handling hero, Lasiel (`refId == 283`), and mercenaries with `basicAttackActId` -> `2` -> `0` fallback.
  - Guarded `pe.animTimer = 0.0f` during `isMoving` transitions so moving/stopping never resets active attack/skill animations.
  - Stepped attack/skill animations at `14 fps` and returned cleanly to idle (`actKind = 0, step = 0`) upon completion (1:1 `CHAR_Draw @ 0x7bc8c`).
- **Bug 7 (Smooth cutscene motion, speech bubbles, & character sprites):**
  - Added fixed-size `hasCutsceneMove`, `cutsceneTarget`, `cutsceneMoveSpeed` fields to `Entity` (zero hot-path allocations).
  - Wired `EventVm` `op == 14` (`onWaitFrames` / `waitingForTimer` / `resumeAfterWait`) and `isPrologueActive` (Lasiel portrait when `opHi == 0` during prologue).
  - Converted `cb.onMoveActor` from teleport to smooth interpolated walk, with `snapCutsceneActorsToTargets()` on `A`/skip/cutscene-end.
  - Guarded `drawStoryDialog()` against empty bubbles during timer waits.
  - Polished `drawBubbleFrame()` / `drawSpeechBubble()` with pixel-snapped `UI1` 9-slice corners, non-distorted horizontal bars, 2 px side borders, seamless tail cover, padded text, and framed 24×24 portrait.
- **Bug 8 (Non-talkable NPCs):**
  - Added `GameDatabase::npcGreetingText()` reading `NPCDESCBASE` (Table 49: `u16[+0] npcId`, `u16[+2] textId`).
  - Added `GameApp::hasNpcInteraction()` and removed the hardcoded `"Stay vigilant, traveler..."` fallback in `interactNearestNpc()`.
- **Tests:** Added regression assertions for Bugs 1–8 in `engine_core/tests/native_check.cpp`.
- **CodeRabbit + Mode C Audit Fixes:** Qualified `inotia3::TableId::NPCDESCBASE` in `native_check.cpp`; prevented `npcs_` reference invalidation on `n.facing` in `interactNearestNpc()`; cleared `eventCombatActive_` when all scripted monsters die even without a follow-up event; relocated all present party members and fired `onEnterMap` + `triggerReason = 5` on World Map fast travel; reset `recipeBookBits_` on `startNewGame()` and `pauseSkillPane_` on `setPauseTab()`; added `GroundLootSystem::removeDeadMercenaryAnyMap()` for Inn revives; made `depositToStorage()` / `withdrawFromStorage()` lossless past 999; restricted `repairBagIndex()` 50G fee to broken item `34`; persisted reserve merc `refId` & `skillLevels` and rejected truncated `IRE5` tails atomically; preserved NPC-name fallback (EN/FR) in `isMixtureNpc()`/`isInnNpc()`/`isStorageNpc()`; changed `waitingForTimer` `if (attackJust)` to `else if`; bounds-checked `displayType == 0` `animTypeId` against `sprites_.npcs()`.

### Unverified / Remaining Items
- `WORLDMAPBASE[+5..+8]` exact pixel coordinate scaling vs `GRPI` piece coordinates is `UNVERIFIED` (clamped to image bounds on render).
- Non-buff passive `ACTUNITBASE` opcodes in `GameDatabase::evalPassiveSkillBonus()` are `UNVERIFIED` (left at `0` rather than guessed).

## 25. Phase UI-1 — Shared 1st-Screen Original Parity, Atlas Fix & Unified Touch Core (Pre-Compile)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Atlas Slicing Single Source of Truth (`sprite_pack.hpp/.cpp`, `game_app.cpp`):**
  - Added `SpritePack::skillIconRect()` (`8` cols × `39 px` stride, `38×38 px`, `x = col*39+1`) and `SpritePack::itemIconRect()` (`15×15` grid × `33 px`, `225` icons/sheet).
  - Replaced all wrong `16×16 × 32 px` / `256`-per-sheet icon slices in `GameApp::render()` (ClassSelect, Ground Loot, Shop/Storage, Mixture, Pause Tab 1 & Tab 2) with `drawItemIconScaled()` / `drawSkillIconScaled()`.
- **WorldMap 1:1 Parity (`sprite_pack.hpp/.cpp`, `game_database.cpp`, `game_app.cpp`):**
  - Loaded `worldmap_focus.png.jpg` alongside the 52 rects in `worldmap_focus.pngi.jpg`.
  - Verified `WORLDMAPBASE[+5..+8]` == `(anchorX, anchorY)` on 480×320 `worldmap.png` (removed previous `UNVERIFIED` note).
  - Rendered pulsing `worldmap_focus.png` region highlight slice and centered visited/current/locked markers inside each region rect, plus clickable `A: WARP` / `B: CLOSE` footer buttons.
- **Shop, Storage, Repair/Enchant & Mixture Overhaul (`game_app.cpp`):**
  - Added explicit visual tabs (`BUY` / `SELL` / `REPAIR/ENCH` and `DEPOSIT` / `WITHDRAW` with Bag/Box counts), `UI1` item sockets, grade/`+N` enchant display, empty-state messages, and bottom stat-comparison strip (`UI_DrawValueCompareEx @0x64da9`).
  - Upgraded `AppMode::Mixture` with `UI1` recipe result sockets, `READY`/`NEED` badges, 5-slot ingredient sockets with `have/need` status, empty state, and clickable `A: CRAFT` / `B: CLOSE` buttons.
- **Save Slot Summaries & Pause Menu Polish (`native_save.hpp/.cpp`, `game_app.hpp/.cpp`):**
  - Added `SaveSlotSummary` and `NativeSave::readSlotSummary()` (zero save-format changes; cached on `init()`, `saveSlot()`, `deleteSlot()`).
  - Upgraded Title Save Picker to show Hero Name, Level, Class, Map Name, and Gold per slot.
  - Upgraded Pause Tab 1 inspection with item grade (`Magic`/`Rare`/`Epic`/`Unique`), `+N` enchant level, and rolled option count from `inventory_.equippedItems`.
  - Upgraded Pause Tab 3 (`Party`) with explicit `< AI: ... >` cycling hint and interactive Reserve Mercenary Wait Room picker (`GAMESTATE_DrawMercenaryManager @0x5f875`) with empty state and swap into Party Slot 2/3.
- **Unified Touch Core & Complete `HudSnapshot` (`engine_types.hpp`, `game_app.hpp/.cpp`):**
  - Added `GameApp::handleScreenTouch(float logicalX, float logicalY, int action)` for `Title`, `ClassSelect`, `Cutscene`, `WorldMap`, `Shop`/`Storage`, `Mixture`, `GameOver`, and all 6 `PauseMenu` tabs.
  - Extended `HudBagItemView` (`grade`, `enchantLevel`, `optionCount`), added `HudReserveMercView`, and populated `autoBattle`, `gameSpeed`, `statPoints`, `skillPoints`, `activeBuffs`, `reserveMercs`, `dropSource`, `dmg/def/magDef`, and active mode cursor states inside `GameApp::exportHudSnapshot()`.
  - Aligned `getTopCursorOverlay()` with the updated Shop, Mixture, and Pause Tab 3 layouts.

### Remaining `UNVERIFIED` Items
- Non-buff passive `ACTUNITBASE` opcodes in `GameDatabase::evalPassiveSkillBonus()`.
- Phases UI-2 (`targets/rgds_plus/`) and UI-3 (`targets/android_phone/`).

## 26. Phase UI-2 — Anbernic RG DS Plus 2nd-Screen *Carnia Grimoire* Overhaul (Pre-Compile)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Companion-Sync Helpers (`engine_core/src/core/game_app.hpp/.cpp`):**
  - Added `setWorldMapFocus()`, `triggerWorldMapWarp()`, `setShopTab()`, `triggerShopPrimaryAction(bool enchantAction)`, `selectMixtureRecipe()`, `triggerMixtureCraft()`, and `closeActiveOverlayMode()`.
- **Complete 2nd-Screen Data Adapter (`native_hud_types.hpp`, `native_hud_adapter.cpp`):**
  - Fixed stale Pause data: populated `menuStats.statPoints`, `menuStats.skillPoints`, `menuCharEffects` (timed buffs only), and `reserveMercs` (all occupied reserve slots).
  - Added `passiveSkills[8]`, `saveSlots[4]` (cached `SaveSlotSummary`), `classPreviews[6]`, and mode-scoped `LiveCompanionState` (`Shop`/`Storage`, `Mixture`, `WorldMap`, `GameOver`).
- **6 New *Carnia Grimoire* Companion Decks (`hud_bottom.hpp/.cpp`, `main_rgds.cpp`):**
  - Removed primitive `drawBox()` Title & ClassSelect blocks from `main_rgds.cpp`.
  - Added `TitleDeck`, `ClassSelectDeck`, `ShopDeck` (Buy/Sell/Repair+Enchant or Deposit/Withdraw + stat compare), `MixtureDeck` (result + 5 ingredient sockets), `WorldMapDeck` (visited region list + warp), and `GameOverDeck` (Resurrection Scroll / Title).
- **Bug Fixes & Dead-Control Removal (`hud_bottom.cpp`, `main_rgds.cpp`, `input_rgds.hpp/.cpp`):**
  - Fixed language label bug (`languageId == 1 || languageId == 3` for French).
  - Wired previously dead touch actions: `openFullMap`, `openHelpGuide`, `menuConfirm` (`OK (A)` in Pause dock), `learnSkillActId`, `toggleSkillPane` (`Active`/`Passive` in Tab 2), and `swapReserveSlot` (with `Slot 2/3` target toggle in Tab 3).
  - Extended `computeBottomHudHash()` for `companionHash`, `skillPane`, `worldListScroll`, `mercSwapTargetSlot`, and `saveSlots`.
  - Fixed `evdev` multi-touch active-slot tracking (`evActiveSlot_`) so non-zero `ABS_MT_SLOT` touches are no longer dropped.

### Remaining `UNVERIFIED` Items
- Non-buff passive `ACTUNITBASE` opcodes in `GameDatabase::evalPassiveSkillBonus()`.
- Phase UI-3 (`targets/android_phone/`).

## 27. Phase UI-3 — Android Single-Screen Adaptive Touch & Gamepad Overhaul (Pre-Compile)
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Changes
- **Activated Modular `AndroidHud` (`CMakeLists.txt`, `android_render2d.hpp/.cpp`):**
  - Added `android_hud.cpp` to `targets/android_phone/app/src/main/cpp/CMakeLists.txt`.
  - Added `setTransform(ox, oy, sx, sy)` to `AndroidRender2D` supporting both **Dynamic Widescreen Fill** (zero black bars) and **Classic 3:2 Fit**.
- **Cleanroom Native `AndroidHud` (`android_hud.hpp/.cpp`):**
  - Removed deleted legacy HLE includes (`hle_game_hooks.hpp`, `party_system.hpp`); now uses `engine_types.hpp`, `native_save.hpp`, and `asset_formats.hpp`.
  - Responsive height/unit-scaled layout enforcing `>= 48dp` minimum touch targets, `>= 8px` gaps, and full cutout safe-area insets.
  - Field HUD: 3-member interactive Party Strip, timed Active Buff/Debuff chips (hidden when empty), live Minimap, quick cluster (`AUTO`, `1x/2x/3x`, `SYS`, `QUEST`, `MENU` opening real 6-tab `AppMode::PauseMenu`), virtual analog stick, `ATK`/`B`, `PG A/B`, and 3×2 skill/item quick-slots with cooldown countdown & stack badges.
  - Non-gameplay modes (`Title`, `ClassSelect`, `PauseMenu`, `Shop`, `Mixture`, `WorldMap`, `GameOver`, `Cutscene`): hides field chrome, exposes discreet non-overlapping corner triggers, and routes all other touches through `screenToLogical()` directly to `GameApp::handleScreenTouch()`.
  - Modals: System (real `SaveSlotSummary` metadata, 2-tap Delete, Wide Fill / 3:2 Fit toggle, Speed, Language EN/FR, HUD Opacity 60/80/100%, Re-import), Quest Journal (with empty state & drop source), and Map Overview (`WORLD MAP`).
- **Full Gamepad & Touch-Cancel Safety (`android_engine.hpp/.cpp`, `GameGLSurfaceView.kt`):**
  - Replaced prototype inline HUD and 2-button menu in `android_engine.cpp`.
  - Added physical gamepad auto-fade (`35%` opacity when active, restored on touch) and full keycode handling (D-Pad `19..22`, `A`, `B`/`BACK`, `X`, `Y`, `L1`, `R1`, `L2`, `R2`, `START`, `SELECT`).
  - Split `MotionEvent.ACTION_CANCEL` in `GameGLSurfaceView.kt` to send `action = 3` and call `hud_.resetPointers()` so virtual joystick never gets stuck.
- **Asset Importer Polish (`activity_importer.xml`, `MainActivity.kt`):**
  - Wrapped in `ScrollView` with centered forged-iron card (`#211C18` on `#14110F`), cutout safe-area padding, `>= 52dp` CTA, and explicit `RETRY IMPORT` error recovery state.

### Remaining `UNVERIFIED` Items
- Non-buff passive `ACTUNITBASE` opcodes in `GameDatabase::evalPassiveSkillBonus()`.

## 28. Phase UI-4 — Cross-Platform Verification Gate, `antislop` Audit & Mode C Pre-Compile Fixes
Branch: `feat/libgame-100-cpp-rewrite` (uncompiled per Guardrail 3).

### Audit Defects Caught & Fixed
1. **Compile Error — Out-of-scope `drawButton` lambda (`targets/rgds_plus/src/hud_bottom.cpp`):**
   - Promoted button rendering to free helper `drawGrimoireButton()` placed immediately after `drawBevelFrame()`.
   - Updated `HudBottom::render()` lambda to delegate to `drawGrimoireButton()`, and fixed calls in `renderPausePartyTab()` (button `552`) and `renderWorldMapDeck()` (buttons `508`, `509`).
2. **Invalid Android XML Attribute (`targets/android_phone/app/src/main/res/layout/activity_importer.xml`):**
   - Removed invalid `android:maxWidth="480dp"` from `LinearLayout` to prevent AAPT2 errors/warnings.
3. **Unused Dead Helpers/Variables (`main_rgds.cpp`, `game_app.cpp`):**
   - Deleted unused `fillRect()` and `drawBox()` from `targets/rgds_plus/src/main_rgds.cpp`.
   - Deleted unused `tItem1` and `tItem2` from `GameApp::renderPauseMenu()` (kept `tSkill`, still used in Tab 2).
4. **WCAG 2.x AA Contrast Fixes (`game_app.cpp`, `hud_bottom.cpp`):**
   - Title Save Picker empty slot text on parchment: `{130, 116, 102, 220}` -> `{92, 74, 58, 255}` (**6.32:1**).
   - Mixture `READY` on parchment: `{28, 128, 60, 255}` -> `{18, 96, 44, 255}` (**5.76:1**).
   - Mixture empty socket text: `{134, 118, 96, 200}` -> `{162, 146, 124, 255}` (**6.13:1**).
   - `hud_bottom.cpp` `kColDimText`: `{134, 118, 96, 255}` -> `{166, 150, 128, 255}` (**5.53:1** on `kColSurface`, **6.71:1** on `kColSocket`, **4.67:1** on `kColElevated`).
5. **Layout Overlap Fix (`targets/rgds_plus/src/hud_bottom.cpp` Pause Tab 2):**
   - Adjusted `menuSkillSlotRect(i, oy)` from `{..., 144 + row * 244, 122, 232}` to `{..., 144 + row * 228, 122, 218}` (row 2 ends at `y = 590`, leaving a 26px gap above `[Active]/[Passive]` at `y = 616`), and nudged `bindTag` y from `+178` to `+172`.

### Verification Evidence (Read-Only, Pre-Compile)
- **Android HUD 5-Viewport Geometry:** `1280x720`, `2400x1080 (sl=88)`, `2560x1600`, `1600x720 (sl=64)`, `960x540` -> **0 overlaps, 0 out-of-bounds, 0 sub-44px targets**.
- **WCAG AA Contrast:** All 13 text/non-text pairs PASS (`>= 4.5:1` text, `>= 3.0:1` non-text).
- **`antislop` Copy & Cleanroom Scan:** 0 em/en-dashes in UI strings, 0 legacy `hle_`/`party_system` includes.
- **Verdict:** **Proceed to Compile** (awaiting explicit user approval before running builds).


## 29. Phase B-1 — Full 96-Attr Cache, Exact Damage Multipliers, Crit Split, Block/Parry & On-Hit Pipeline (Pre-Compile)
Branch: `main` (uncompiled per Guardrail 3).

### Changes
- **Exact 1:1 Item Power, Armor Defense, Static Options & Monster Attrs (`game_database.hpp/.cpp`):**
  - Added `engineTextString()`, `itemAbilityLevel()` (`ITEMSYSTEM_GetAbilityLevel @0x8db6c`), `itemGradeScale()` (`ITEMSYSTEM_GetGradeValue @0x8ded8`), `itemEnchantScale()` (`ITEMSYSTEM_GetEnchantValue @0x8df20`), `isShieldItem()` (`clsFlags & 0x40`), `itemWeaponDamage()` (`ITEM_GetDamage @0x8e158` / `ITEM_GetMinDamage @0x8cc9c`), `itemArmorDefense()` (`ITEM_GetDefense @0x8e05c` / `ITEMDEFENSEBASE` T15), `itemOptionMeta()` (`ITEMOPTINFOBASE` T20), and zero-alloc `itemStaticOptions()` (`ITEMSTATICOPTBASE` T21).
  - Updated `itemBasePower()` to delegate to `itemWeaponDamage()` / `itemArmorDefense()` while preserving signature compatibility.
  - Extended `MonsterDataInfo` (`atkRating`, `defRating`, `magResPermille`, `critPermille`, `evadePermille`, `bossResist`) from `CHAR_UpdateAttrFromMonster @0x787e4`.
- **Unified 96-Attr Cache & Exact Combat Resolvers (`stats_formula.hpp/.cpp`, `entity.hpp`, `inventory.cpp`):**
  - Added `BaseStats::luk = 10`, extended `ComputedStats` (`minPhysDmg`, `minMagDmg`, `magCritPct`, `weaponBlockPct`, `shieldBlockPct`, `hpRegen`, `mpRegen`, `hitPermille`), and added fixed-size `Entity::attrs[96]` + `getAttr(id)`.
  - Implemented `rebuildCharAttrs()` (`CHAR_UpdateAttr @0x77f18` / `CHAR_GetAttr @0x78030`), `rollAttackBaseDamage()` (`CHAR_GetAttackDamage @0x7848a` / `CHAR_GetMagicAttackDamage @0x78460`), `resolvePhysicalAttack()` (`CHAR_Act_DD @0x7e28c`), and `resolveMagicAttack()` (`CHAR_Act_M_DD @0x7df40`).
  - Separated Physical (`attr 12`, `attr 11`) vs Magic (`attr 18`, `attr 17`) damage multipliers & crits, exact `CHAR_GetCriticalDamage @0x785d0` (`attr 38/39/40`), `CHAR_SuccessOnDefense @0x784b4` (`EXPRESSBASE[1]`), Magic Resistance (`attr 16`), Weapon Block counter-attack (`CHAR_SuccessOnWeaponBlock @0x7dc38`), Shield Block + reflect (`CHAR_SuccessOnShieldBlock @0x7d90c`, `attr 49`), Evasion buff (`CHAR_SuccessOnEvasion @0x7d108`, `attr 53`), crit procs (`attr 52/54/59`), `CHAR_SuccessOnPhysicAttack @0x7d9dc` (`attr 45/46/44/42/47/50/55/56/60`), `CHAR_SuccessOnMagicAttack @0x7ce4c`, defender reactive buffs (`76/77->9`, `79/80->15`, `67/68->30`, `70/71->44`), and direct HP/MP Steal (`attr 82/83`).
  - Updated `Inventory::computeGearBonuses()` to use exact table-driven `itemWeaponDamage()` / `itemArmorDefense()`.
- **GameApp Integration (`game_app.hpp/.cpp`):**
  - Added `regenTimerSec_` periodic 3.0s HP/MP regen (`CHARSYSTEM_Process @0x8435e` + `CHARSYSTEM_ProcessAttributeRegen @0x841ac`).
  - Added `applyBuffToEntity()`, `applyDamageToPartyMember()`, `applyCombatSideEffects()`.
  - Routed `recomputePartyStats()`, `populateMapEntities()`, `dealDamageToMonster()`, monster melee attacks in `tick()`, and `executeBossSkill()` through the new Phase B-1 pipeline.
  - Added `"BLOCK"` floating label support for `CombatOutcome::WeaponBlock`.
- **Parity Assertions (`engine_core/tests/native_check.cpp`):**
  - Added focused Phase B-1 assertions for item scaling, 96-attr cache invariants, critical damage scaling, HP/MP steal, and Magic Resistance.

### Remaining Items (Phases B-2..B-4)
- Full 85-row `utype=4` passive skill engine (`CHAR_UpdateAttrFromSkill @0x77015`), enemy debuffs, `utype=3` `CHARACTERSTATEBASE` states, `utype=10/11` temp attrs, and `BUFFUNITBASE type=2` DoT/HoT (`Phase B-2`).
- `ACTTRANSSYSTEM` (`T27`/`T30`), 8 special skill processors, summons, and `HATESYSTEM` (`Phase B-3`).
- `i_imgfont.dat.jpg` damage numbers, rotated projectiles, status color filters, `EFFECTINFOBASE` layers/flags, and buff aura VFX (`Phase B-4`).


## 30. Phase B-2 — Complete `ACTUNITBASE` 12-Opcode Engine, All 85 Passives, Enemy Debuffs, `CHARACTERSTATEBASE` States & Periodic DoT/HoT (Pre-Compile)
Branch: `main` (uncompiled per Guardrail 3).

### Changes
- **Ordered `ACTUNITBASE` & `BUFFUNITBASE` Accessors (`game_database.hpp/.cpp`):**
  - Added zero-alloc `ActUnitEntry`, `BuffUnitEntry`, `GameDatabase::actUnitsFor()`, and `GameDatabase::buffUnitsFor()`.
  - Verified exact layouts against `libgame.so` (`CHAR_ProcessActUnit @0x7e58d`, `CHAR_UpdateAttrFromSkill @0x77014`, `CHAR_InitializeFromBuff @0x7990c`).
- **`CHARACTERSTATEBASE` Active States, All 85 `utype==4` Passives & DoT/HoT (`entity.hpp`, `stats_formula.hpp/.cpp`):**
  - Added fixed-size `Entity::stateTimers[22]`, `dotTickAccum`, `activeStateMask()`, `hasState()`, `isImmobilized()` (bitmask `0x0008800d`, `CHAR_IsNoMove @0x781ec`), `isSilenced()`, `isStealthed()`, and `clearSleepStates()`.
  - Added `DotTickResult` & `evalEntityDotTick()` (`CHAR_ApplyDot @0x7dc7c` for `BUFFUNITBASE type=2` HP DoT/HoT and `type=3` MP tick).
  - Upgraded `rebuildCharAttrs()` to apply `BUFFUNITBASE type=1` primary stat mods, pass `e.activeStateMask()` into `CONDITIONBASE` (enabling `cond[24]` Hiding & `cond[25]` Sniping), and execute the full 85-row `utype==4` `CHAR_UpdateAttrFromSkill @0x77014` loop directly (replacing the old `evalPassiveSkillBonus` shim).
  - Updated `computeMoveSpeedPct()` to return `0.0f` when Rooted (`state 0`) or Frozen (`state 15`).
- **Multi-Unit Executor, Enemy Debuffs, States & DoT Tick (`game_app.hpp/.cpp`):**
  - Added `handleMonsterKilled()`, `applyCharStateToEntity()` (`CHAR_Act_State @0x79e88` with boss `attr(20)` CC resist), `executeActUnitsOnTarget()` (`CHAR_ProcessActUnit @0x7e58d` handling `utype 0, 1, 2, 3, 5, 10, 11, 12` + `Weapon Specialization` bonus strike + `Group Hiding` + `Concentration` bonus buff + `Benediction of Light` proc), and `tickEntityStatesAndDots()`.
  - Upgraded `applyBuffToEntity()` to apply `BUFFUNITBASE type=4` state links and recompute monster/party stats immediately.
  - Wired `castShortcutSlot()` for all-party heals (`Prayer of Light`, `actId=78`), self-state skills (`Hiding`/`Sniping`/`True Vision`), all-party buffs/states (`Barrier of Light`, `Weakness Exposed`, `Group Hiding`, `Darkness Blade`, `Holy Ground`), silence check, and multi-unit skill impact in `updateProjectiles()`.
  - Wired `rebuildCharAttrs()` on scripted event monster spawns and `ci.luk` in `startNewGame()`.
  - Enforced `isImmobilized()` on hero movement/monster AI and `isStealthed()` on monster targeting.
- **Parity Assertions (`engine_core/tests/native_check.cpp`):**
  - Added Phase B-2 assertions for `actUnitsFor()` (`Assassination`, `Giant Strike`), `utype==4` passive skills, state-gated `cond[24]` (`Hiding`), `isImmobilized()`, Poisoning DoT (`buff[17]`), and Infuse Essence HoT (`buff[32]`).

### Remaining Items (Phases B-3..B-4)
- `ACTTRANSSYSTEM` (`T27`/`T30`), 8 special skill processors, summons (`utype 8/13`), and `HATESYSTEM` (`Phase B-3`).
- `i_imgfont.dat.jpg` damage numbers, rotated projectiles, status color filters, `EFFECTINFOBASE` layers/flags, and buff aura VFX (`Phase B-4`).

---

## 31. Phase B-3 — Special Skill Processors, `ACTTRANSMITBASE` Projectiles, Summon Golem & `HATESYSTEM` Threat (Pre-Compile)

- **Status:** Implemented on disk in `engine_core/` (**UNCOMPILED — waiting for user approval before building**).
- **Verified `libgame.so` & `game.dat.jpg` Findings:**
  - `T27 ACTTRANSMITBASE` (41×8 B) & `T30 ACTTRANSMIT_ADDBASE` (14×13 B) mapped via `ACTDATABASE[+8]`:
    - `actId=6` (`Bow`): `tid=0`, `actId=94` (`Fireball`): `tid=10`, `fx=25`, `add=9`, `spd10=12` (`192 px/s`), `actId=99` (`Missile Storm`): `tid=12`.
  - `CHAR_IsDoubleAttackOn @0x743f4`: only `classId == 0 || classId == 2` with offhand weapon (`clsFlags & 0x02`). Trigger chance now uses `hero.getAttr(41)` per-mille.
  - `CHAR_Act_Summon @0x7cacc` (`actId=95`, Golem tiers `MONDATABASE[321..325]` for `lv 1..4 / 5..8 / 9..12 / 13..15 / >15`), `CHAR_GetAttrFromSummonMonster @0x786da` (`attr[0/1/29/37]`, `attr[2]=(mag*(slv+29))/100+3`, `attr[7]=(lv*80/6+40)` scaled by `Golem Master` `109`, `attr[21]` scaled by `2*(slv+34)%`, `attr[78]*=20`), `Infuse Essence` (`actId=97`, `buffId=32`), and `CHAR_Act_SummonBomb @0x7e1d8` (`actId=101`, `(maxHp*3*lv)/100`, stun `2+lv/5`, self buff `61`, VFX `87`).
  - `HATESYSTEM_Add @0x8b218`, `HATESYSTEM_Process @0x8b31c` (`(h >> 1) - 10` every 3.0s outside `aggroRangePx`), `HATESYSTEM_GetMaxHateSlot @0x8b374` (skips stealthed & Diversion `state 11`, includes summon slot `3`, Taunt `state 13` burst threat).
  - Special skill processors by exact `actId`: `14` (`Raging Charge`), `20` (`Tornado Whirlwind` 3-tick spinning channel), `48` (`Shadow Raid` teleport behind target), `52` (`Lethal Poison` AoE `Poisoning 49` spread within `96px`), `62` (`Multi Shot` using `attr(81)`), `68` (`Arrow Shower` 3×3 VFX + `executeActUnitsOnTarget`), `99` (`Missile Storm` using `attr(81)` + `0/-24/+24` lateral spawn offset).
  - **Bug fix caught during Phase B-3:** `ACTUNITBASE` rows for basic ranged attacks (`actId 6..9`) have `op=2` (`SET`) with empty `f1`; `executeActUnitsOnTarget` now skips `utilCalculate(op, baseRoll, v1)` when `f1.empty()` so basic magic/bow attacks use `baseRoll + v2` instead of overwriting damage to `1000`.
- **Modified Files:**
  - `engine_core/src/shared_assets/game_database.hpp/.cpp`
  - `engine_core/src/combat/entity.hpp`
  - `engine_core/src/combat/stats_formula.hpp/.cpp`
  - `engine_core/src/core/game_app.hpp/.cpp`
  - `engine_core/tests/native_check.cpp`
  - `PORTING_NOTES.md`
- **Remaining `UNVERIFIED` / Deferred to Phase B-4:**
  - Boss-only `ACTTRANSMIT_ADDBASE` multi-wave spiral patterns (`b5 == 3 || 4`) not yet wired in hero projectile pool.
  - `i_imgfont.dat.jpg` damage numbers, rotated projectiles (`SPR_DrawRotate`), status color filters, `EFFECTINFOBASE` layers/flags, and buff aura VFX (`Phase B-4`).

---

## 32. Phase B-4 — `i_imgfont` Damage Numbers, Rotated Projectiles, Status Color Filters, Buff/State Aura VFX, `CHAR_PlayHitSound` & Dual-Target Renderer Sync (Pre-Compile)

- **Status:** Implemented on disk across `engine_core/`, `targets/rgds_plus/`, and `targets/android_phone/` (**UNCOMPILED — waiting for user approval before building**).
- **Verified `libgame.so` & Asset Findings:**
  - `IMGFONT_GetCombatNumberSY/BY/SR` (`@0xaacac/@0xaac98/@0xaacc0`, 24B Sprite stride): Small Yellow normal `104..113`, Big Yellow crit `84..93`, Small Red party hit `94..103`. `EFFECTDAMAGE_Draw @0x8608c` fades alpha in final 30% of lifetime.
  - `CHAR_Draw @0x7bc58` + `.rodata @0x11fc0c`: Exact 3-frame cycling RGB multipliers for Toxic `(84,135,60)/(69,176,19)/(74,121,73)`, Blood `(120,56,53)/(195,10,0)/(129,68,65)`, Destruction/Freeze/Petrify/Stun `(56,68,138)/(2,30,192)/(74,2,192)`, InternalDarkness gamma `(-40,-50,-60,-50)`, and stealth alpha `128`.
  - `T6 CHARACTERSTATEBASE[+0]` & `T28 BUFFDATABASE[+6/+7]` wired into ground/top ongoing aura passes (`drawEntityOngoingAuras`).
  - `ACTTRANSSYSTEM_Draw @0x70ed4`: Rotated `i_ui.dat` projectile sprites via `IRender2D::drawTextureRotated` (CPU inverse-rotation affine blit on `RgdsRender2D`, GLES2 rotated quad on `Gpu2dRenderer`/`AndroidRender2D`), plus `EFFECTINFOBASE` additive flag (`0x04`).
  - `CHAR_PlayHitSound @0x7dda0` + `T13 ITEMCLASSBASE[+8/+10/+12]` + `ACTUNITBASE[+10]` wired into `dealDamageToMonster()` and `executeActUnitsOnTarget()` (Block=`56`, Guard=`57`, Miss=`55`, Magic=`42/43`, Unarmed=`44/45`).
- **Modified Files:**
  - `engine_core/src/core/platform_ifaces.hpp`
  - `targets/rgds_plus/src/rgds_render2d.hpp/.cpp`
  - `targets/android_phone/app/src/main/cpp/gpu_2d_renderer.hpp/.cpp`
  - `targets/android_phone/app/src/main/cpp/android_render2d.hpp/.cpp`
  - `engine_core/src/assets/sprite_pack.hpp/.cpp`
  - `engine_core/src/shared_assets/game_database.hpp/.cpp`
  - `engine_core/src/combat/entity.hpp`
  - `engine_core/src/core/game_app.hpp/.cpp`
  - `engine_core/tests/native_check.cpp`
  - `PORTING_NOTES.md`
- **Remaining `UNVERIFIED` / Follow-Up:**
  - `i_imgfont.dat.jpg` runtime visual alignment & digit kerning should be verified on screen after compiling.
  - Boss-only `ACTTRANSMIT_ADDBASE` multi-wave spiral patterns (`b5 == 3 || 4`) remain deferred.

---

## 33. Build & Verification Pass — Phases B-1..B-4 + `CAL_GetType` RPN Fix

- **Major Bug Caught & Fixed (`CAL_GetType @0x73d54`):**
  - Both `evalInotiaFormula()` (`engine_core/src/combat/stats_formula.cpp`) and `evalRpnLocal()` (`engine_core/src/shared_assets/game_database.cpp`) previously parsed `'-'` followed by a digit as a negative literal prefix.
  - Verified against `libgame.so` (`CAL_GetType @0x73d54`) and all `memorytext_e.dat` formulas (`0` leading-minus literals, `191` `...a1-10*+` / `a-40/` formulas): `'-'` is **ALWAYS** binary subtraction. Fixed in both evaluators.
- **Minor Compile Fixes:**
  - `stats_formula.cpp`: `summon.stats.defense` → `summon.stats.physDef`.
  - `native_check.cpp`: qualified `inotia3::ActUnitEntry` and `inotia3::ActTransmitData`.
- **Verification Results:**
  - `inotia3_native_check`: **PASS** (`ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!` — `mp 2769->2321` after RPN fix).
  - `inotia3_rgds` (`aarch64` cross-build): **PASS** (exit code 0, binary copied to `dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` if present).
  - Android `assembleDebug` (`arm64-v8a` GLES2): **PASS** (`BUILD SUCCESSFUL in 2m 5s`, includes `CAL_GetType` RPN fix).
## 2026-12-24 — Local setup (d564089)

- Verified Docker access to all engine CMake sources and the existing RG DS Plus resource directory (464 files). Mount `engine_core` at `/engine_core` and `targets/rgds_plus/dist_bananaos/ports/inotia3/game_res` at `/game_res` read-only in `inotia3-aarch64:latest`. Use a container-local build directory and temporary saves.
- CMake 3.25.1, host and AArch64 GCC 12, zlib headers and host runtime are available. The local Android image is present.
- Only `PORTING_NOTES.md` changed. No new libgame.so findings. Full asset and behavior parity and device performance remain UNVERIFIED.

## 2026-12-24 — RG DS Plus photo audit against d564089 (static, revise first)

Reference: resources/lib/armeabi/libgame.so and apktool/lib/armeabi/libgame.so have identical SHA-256 EF0683A28C61C18E6C6A857A024AB915F321022926B56C0604B980E444EA19C5. ARM Thumb addresses below come from Android NDK LLVM. REA CLI 7.1.0 reported Ghidra unconfigured. Tables and sprite chunks were read from the local dist_bananaos game_res. The following findings supersede prior parity claims for these paths.

**Build identification.** Photo 7 shows Crisp Fit and Full Screen. Neither string exists in the local aarch64 executable, which contains Native 1x and Pixel Crisp. Photo 2 matches the old ff9f44f Status crop. Current game_app.cpp:6173–6178 draws a rectangle there. Photo 4 shows abbreviated skill names where current lines 6361–6366 draw level badges. Device revision UNVERIFIED. Record the installed binary hash before comparing devices.

**World.** MAP_DrawPartial passes 1 to GRP_AddFilter at 0x90d94 and 0x90f78. GRP_AddFilter stores the index at 0x6be86. GRP_MakeFilter uses index * 4 at 0x6bf32–3e. GRP_CreateFilter stores slot 1 at 0x6bdb0 via GOT 0x1403bc (file 0x13f3bc, Thumb 0x6bbc7). GRP_FilterMultiply 0x6bbc6 computes min(255, dst * src / 255). world_map.cpp:212–217 averages RGB instead. A white source over 60 produces 157 instead of 60, consistent with bright shadow silhouettes. Verify both shadow passes against Carnia trees and roofs. Other placement and sorting issues remain UNVERIFIED.

**NPCs.** MAPINFOBASE[2] and m2 give Portal Stone #492 at tile (12,10) and Spirit Healer #4 at (18,10), matching the pair flanking the central object. NPCSYSTEM_MakeFunctionList 0x98ad6–0x98af4 reads T48 links. T46 starts with little-endian text IDs 2507..2564, followed by a 0/1 byte. game_database.cpp:1946–1956 reads labels at +1. The last byte's exact semantics remain UNVERIFIED. GAMESTATE_PressKeyNPC switch 0x625b4 dispatches function 47 (Teleport) to 0x628e0, state 0x30, and 36 (Resurrect Party Member) to REVIVER_Process at 0x62844. Neither has a matching service in game_app.cpp:2177–2316. No T56 (3,2,id) talk condition for either. Do not infer that the central decoration is usable. Check NPCSYSTEM_CheckFunctionDisplay gates before enabling actions. Also check Pure Spring #74 and Treasure Chest #160 in m0. asset_formats.cpp:200–201 assigns special kinds skipped by game_app.cpp:1099, while cases 33/34 call CHAR_DrinkSpring and CHAR_OpenTreasureBox. Verify used-state persistence separately.

**Skill effects.** T25[14] Raging Charge uses +23 = 16 and +24 = -1, consistent with CHAR_ProcessAction 0x7ea94–0x7eaba. T59[16] selects i_effect chunk 1428, flags 0x13, layer 1. All seven frames 607–613 reference bitmaps 177–179 with opacity 100. CHAR_AddActEffect 0x7c9e8–0x7ca1a uses separate lists for layers 0 and 3, otherwise the target's list at +0x1f0. game_app.cpp:283–308,2356,2531–2553,4959,5314 stores a position before movement and draws every nonzero layer together. The dash may separate from its effect. Total disappearance remains UNVERIFIED. Trace cast acceptance, frame decode, texture upload, placement and draw on the same build. Do not reinterpret T26[9] byte +10 as a visual effect based only on its value 15.

**Pause.** GAMEMENU_DrawBack 0x5ecf0 calls frame and tab routines. Direct atlas inspection confirms game_app.cpp:6432,6473,6555,6587,6618 samples Quest (148,332,310,37) across OK, GAME OVER and COMPLETE. Detail crop at 6508 also crosses labels. Party at 6423–6428 draws ACTIVE over UI2 DELETE FROM LIST. UI1 crops at 6092–6093 combine a dark strip with parchment. Verify source rectangles against original draw calls before replacing. Equip resets top cursor to 0 on tab change (3172), while hud_bottom.hpp defaults to 6 and hud_bottom.cpp:2915 uses independent selection. Check both screens for the same slot after touch and pad navigation.

Scope: only PORTING_NOTES.md modified. No compilation, runtime test, device profiling, changes to saves or engine code.

## 2026-12-24 — Implementation after photo audit (pre-compile)

- engine_core/src/world/world_map.cpp now multiplies RGB for both shadow passes. Existing anchors, collision and layer data are unchanged.
- engine_core/src/core/game_app.cpp/.hpp and engine_core/src/assets/sprite_pack.cpp separate ground (0), Y-sorted actor (1) and top (3) effects. Skill casts follow the party slot, direct impacts use monster IDs, and pure Screen frames no longer apply opacity twice. No entity pointers are retained. The software renderer still approximates Screen with additive blending. Verify Raging Charge during a moving dash in both directions and check impact, overlapping props, offscreen culling and frame time.
- engine_core/src/shared_assets/game_database.cpp reads T46 label at +0 and the trailing byte at +2 (its interpretation remains UNVERIFIED). GameApp dispatches T48 functions 47/36/33/34. Teleport currently uses the existing visited-map UI with story guards. REVIVER_Process 0x648e0, PARTY_GetReviveCost 0x99308 and CHAR_GetReviveCost 0x7c49c support confirmation and 20G per level of fallen members. GAMESTATE_ProcessRevive passes 100 at 0x6487c. Verify cancel, insufficient gold, absence of casualties and tombstone cleanup. Inventory-carried dead mercenary exemption and exact original teleport eligibility remain UNVERIFIED.
- CHAR_DrinkSpring 0x7cf20 reads T75 cumulative weights, changes the NPC to Dried Spring 287 on success. CHAR_OpenTreasureBox 0x7adb0 uses key 348 and CHARSYSTEM_DropItem 0x846b0 selects T71[4]. Test separate objects, reopening dialogs, full bag, no key and map re-entry. Used state lasts for the loaded map only. Exact NPC spawn gates, level selection, RNG sequence, equipment grade/options/broken flags and persistence remain UNVERIFIED. Gold is credited directly. Save serialization was not changed.
- Pause renderer uses UI2 blank border (149,332,309,37), mirrored UI1 strip, centered labels, status plus sign, skill eligibility text, and no embedded Party/Quest button captions. targets/rgds_plus/src/hud_bottom.cpp/.hpp and main_rgds.cpp synchronize equipment slot selection in both directions. Verify all six tabs with touch and controller, including Quest detail and reserve picker. Pixel parity remains UNVERIFIED.
- engine_core/tests/native_check.cpp adds checks for T46/T48 and all seven Raging Charge frames. Checked the local tables and frame dependencies, atlas alpha, delimiter balance and git diff --check. No compile, native test execution, deployment or device profiling yet. No user saves changed.

## RG DS Plus photo fixes — approved compilation

- Clean Docker GCC 12.2 host build and full inotia3_native_check PASS, including seven Raging Charge frames and T46/T48 links. First run exposed a storage test that deposited only the first 99 of 200 potions. Updated engine_core/tests/native_check.cpp to deposit 99, 99, 2 separately and check remaining counts, retaining the 999 + 101 and total 1100 checks. Inventory implementation unchanged.
- Clean aarch64 build PASS. ELF dependencies include SDL2 and SDL2_mixer, no libgame.so. Warnings: redundant unsigned lower bound on destMapId and unused gfxPresetRect.
- Installed and verified dist_bananaos/ports/inotia3/inotia3_rgds.aarch64 (3070944 bytes, SHA-256 04e0ef21cc6c66ca0ffad05150a1da5619e689dcc14e5ce8bd87117c90867f69). Previous binary preserved in targets/rgds_plus/build_aarch64/verified-photo-fixes/inotia3_rgds.previous-e107365a.aarch64.bak. No device deployment or hardware verification. Save files untouched.

## RG DS Plus gameplay, menus and sound - pre-compile review

- engine_core/src/core/game_app.cpp/.hpp, combat/entity.hpp and shared_assets/game_database.cpp/.hpp now use T40 +8 to T37 for action effects. CHAR_Process (0x7f754) reads both chunk/frame pairs. CHAR_ProcessStormSwhirl (0x7ecec) fires at frame % 4 == 2 before count - 3. T50 confirms Lasiel #283 has act 20 level 2. Both T40 variants use i_effect 1418..1420, 4 frames each, yielding 5 or 6 pulses per channel. Test damage balance as well as visibility. Scripted party actions emit visuals only.
- Monster awareness now propagates T44 byte 27. Passive bit set on #0 Reindeer, #2 Epere, #267 Test Golem. Check idle, melee, ally/summon/auto-battle and scripted aggro. HP bars follow visible sprite bounds. Target 69 uses additive blending as an approximation of Screen.
- Shared top screen uses original atlas frames for Pause, a rotating focus ring, aspect-preserving title crop and animated class selection. HUD preserved. targets/rgds_plus/src/hud_bottom.cpp documents held B for manual sprint at 1.5x. Collision substeps protect fast movement. Check menus, sprint, party switching, action interruption, dialog and portal transitions on device.
- targets/rgds_plus/src/audio_manager.cpp/.hpp, input_rgds.cpp/.hpp and main_rgds.cpp handle mixer loss, resume and restoring requested loops. Check wake, mute/unmute and repeated map changes. RG DS 512x384 to 1024x768 is 2x presentation. Android scales via viewport. No higher-resolution source assets or new display mode.
- Local database and raw chunk checks PASS for act 14/16/20 and passive flags. git diff --check and delimiter checks PASS. engine_core/tests/native_check.cpp extended. UNVERIFIED pending build approval: compilation, native_check, device audio/video, input, timing, exact layout, Android and performance. No binary or save changes in this round.

## CodeRabbit follow-up and approved RG DS build

- Both conditional findings checked. EffectInfoData already defaulted to pack 1. game_database.hpp and game_app.cpp now explicitly map T37 tracks to i_effect via actionTrack shared with native_check. EventVm already clears choices on skip and start, so its behavior is unchanged. Added cancellation and next-dialog regression checks.
- Corrected a namespace and duplicated declaration in the new test after the first host compilation. Removed an unsigned lower-bound check and unused HUD function. Clean host rebuild and all five native_check stages passed including four Tornado frames in all four directions, passive flags and dialog cleanup.
- Clean ARM64 build succeeded. Verified local BananaOS package binary (3070360 bytes, SHA-256 8abaeca420ed67a7e1e6491136a42ac70f1f05201e4d43f356162d2681442344). Verified previous binary backup at targets/rgds_plus/build_aarch64/verified-gameplay-review/inotia3_rgds.previous-04e0ef21.aarch64.bak. No device deployment or save changes. Live effects timing, menu rendering, audio wake and sprint still need hardware verification.

## Gameplay, dialogue, pause and save fixes — pre-compile handoff

- Quest rewards aligned with local libgame.so QUESTSYSTEM_CheckReward (0x9aee8) and ApplyReward (0x9b120). T62 +26/+28 selects the T67 range, +10 EXP. T67 +4 is a class bitmask. Previous lookup pulled nine unrelated equipment rewards into Q1. Checked range bounds for 312 rows x six classes, Q1 EXP 75 / gold 11 / item 1 and Q2 class-specific 386 or 388. No retroactive removal.
- Restore hero/ally entity kinds before stat recomputation on load. Optional PRO1 after IRE5 preserves the underlying hero during Lasiel prologue. Old saves missing the backup or already reduced HP cannot be fully reconstructed. No exact VM instruction restore.
- Combat numbers expire across mode switches, capped at 180 ms in cutscenes. Block basic attacks during manual movement, keep interaction, scale ranged basic visuals by half, ground loot with contact shadow (i_ui[154]) and depth ordering.
- NPC-specific talk dispatch, automatic script movement/wait continuation, eased speaker transitions and input guard (180 ms). Two-line notifications use Android HUD bounds and elapsed UI time independent of fast-forward.
- Six pause tabs, 40 free slots in 16/16/8 pages, checked capacity and overflow, learned active skill selection then shortcut on page A/B. Shared cooldown across pages.
- Static checks only. Added native_check coverage. Pending build and device checks on RG DS Plus and Android for saves, cutscenes, controls, visual scale, HUD clearance, FPS and atlas alignment. QoL timings and visual scale are tuning decisions, unverified against original.

- Approved build: Release native_check 5/5 passed (Q1 gold 11, EXP 75), ARM64 inotia3_rgds built. Local BananaOS binary verified (3137632 bytes, SHA256 E8CE7808459F16CA2648F9EBF5D7116DC7B7A8EC7E9CEFC05CBD3FF0A84D24FD). Backup targets/rgds_plus/build_aarch64/inotia3_rgds.previous-8ABAECA4.aarch64.bak. No device testing or Android build.

## Fixed backpack and Tanner Chess — precompile
Inventory keeps raw indices, maps 64 normal and 16 quest cells, filters items 3/641 on bind and acquisition. Old excess quest stacks remain stored beyond the visible 16. QuestManager uses T62 +29/+31 into T66. Quest 3 gives item 34 and 50G. Investigate converts it to 35 and reconciles objectives. Active missing-item saves get recovery when capacity permits. Added native_check cases, not run.
Story travel rules for Frost Wind route inferred from Q11/17/18, require live progression check. Adjusted map labels and original atlas UI for class, pause and mercenary seals. Other map artifacts and device rendering unverified. Scoped git diff --check passed. No build or device tests.

## 2026-12-24 — Verified Full 3-Target Build Pass
- **Compile fix:** Qualified `inotia3::GameDatabase::isBackpackItem` in `engine_core/tests/native_check.cpp:565`.
- **Host `inotia3_native_check`:** **PASS** (5/5 — `ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!`).
- **RG DS Plus (`aarch64`):** **PASS** (`dist_bananaos/ports/inotia3/inotia3_rgds.aarch64`, `3,138,848` bytes, SHA-256 `c41deb2a9c8d4be0bfdefa0ed0c2000ed09172c5afef78bf30aad9f111f87589`, ELF `AArch64`, `NEEDED`: `libSDL2-2.0.so.0`, `libSDL2_mixer-2.0.so.0`, `libm.so.6`, `libc.so.6`, `ld-linux-aarch64.so.1`).
- **Android (`arm64-v8a`):** **PASS** (`gradle :app:testDebugUnitTest :app:assembleDebug` — `BUILD SUCCESSFUL in 47s`).

## Quest parity, role selection and pause audit (precompile)
Scoped static review, docs/superpowers/plans/quest-parity.csv records original rows before corrections. 312 rows, 155 T63 links, no dependency cycles. 143 have no start NPC. One invalid T64 range (311) uses guarded fallback to Q310, inferred from matching description and 20x ID1064. Verify associated NPC availability in game.
Local Thumb disassembly QUESTSYSTEM_IsReadyToBegin 0x9a7c8, OnEvent 0x9bccc: remove extra readiness flag filter, check ranges, count type 3 interactions separately from NPC turn-in. T65 maps 18 target rows for 11 quests. Wounded NPC timing after kill and Q12 recruitment are inferred. Verify script coverage and save/resume. Skip preserves choices. Route limits around maps 11-16 remain provisional.
Role UI2 reference 0xbc910..0xbca7c. Pause status/equip/party/quest/skill references 0xc7d18/0xc8f64/0xca0b8/0xc7b7c/0xb0208. Updated touch selection, objective display, action guards, confirmation and repeated sorting. Scoped diff check passed. Tests added, no compilation, runtime or hardware checks. No claim of pixel or story parity.

## Delivery and late story precompile
QUESTSYSTEM_ApplyPrepare 0x9ab88..0x9abe6 issues T64 items for type 2. 29 rows. Added missing-only delivery grants, storage recovery and load/recipient retry. Q17 zero quantity interpreted as one. Q2 item 375, NPC 9 map 5, Carnia (3,12) to Islet (8,19). Fixed portal bounce, NPC movement sync and 16 op39 reveals including event 365. Visibility recovery assumes completed-event ID order. HUD delivery targets and type 3 progress, role text scroll, pause preview and back button updated. Added native checks, scoped git diff --check passed. No compile, device comparison or full playthrough yet.

## Story party and cutscene precompile
T50 + CHARSYSTEM_ApplyNPCInfo 0x83a28 and CHAR_SetLevel 0x78644. Ameli 39 class 4 level 2 SP 1 weapon 165 armor 388 actions 78/87. Kuntu 76 class 0 level 11 SP 10 weapon 105 armor 227 action 14. Lasien 496 lacks T50, fallback retained. Native STY1 preserves departed members. Only identifiable uninvested old placeholders migrated.
EVTSYSTEM_Process 0x8836e distinguishes moving focus 6/8 from snaps. New pan timing and 75ms movement step cap are tuning. Map-load wait lookahead, active leader placement and nearest duplicate speaker selection need device checks. No runtime or compile. Scoped diff check passed.

## Quest spawn and progression audit fixes — precompile
- QUESTSYSTEM_MakeGen 0x9ae14 and LoadGenInfo 0x9c928: consume 46 T68 rows for quests 9/24/33/93/95/104/171/216. Static coordinate bounds passed on eight maps. Last byte treated as search radius, timing/respawn not confirmed. Separate pickups avoid transient drop eviction. No 16-spawn cutoff (Q54 Calyx, Q8 Berserker); idle AI culled beyond 480 px, event combatants tracked separately.
- T64 +4 linked event counters for 20/116/190/213 where completed events persist. Repeatable events such as 313 are not recorded by VM. QIT1 optional native tail defers new event/reward items when bag full. Not in legacy export. Cannot restore historical losses without evidence.
- Frost Wind travel checks include return routes, Q11/17/18 still inferred. No new offers for online-only 284/286/287/297. Existing progress retained.
- Scoped git diff --check passed. Native regression cases added for pendants, offline offers and deferred grants. No compile, gameplay run or FPS measurement yet.


## Pause Phase 1 - precompile
GameApp shares slot selection and revision with RG DS and Android. Empty delete blocked, existing quick saves and loads require repeat tap within 3 seconds. Equip DROP starts at one with quantity and confirmation. Files: game_app.cpp/.hpp, main_rgds.cpp, hud_bottom.cpp/.hpp, android_engine.cpp/.hpp. No save format changes. Original UI parity, device input and persistence UNVERIFIED. No compile or runtime tests.

## Pause Phase 2 - precompile
GameApp checks living leaders, handles failed unequip, and restricts editing shared shortcuts to the current leader. Companion upgrades remain available. RG DS main_rgds, hud_bottom and native_hud_adapter use mapped bag cells and shared speed. Android engine uses shared speed. No save format changes. Leader-only editing is a port decision. Original parity, hardware UI and runtime behavior UNVERIFIED. No build or runtime tests.

## Pause Phase 3 - precompile
GameApp: common skill eligibility, level-based MP, menu notices, consistent submenu reset. RG DS native_hud_adapter, native_hud_types, hud_bottom and main_rgds: effective bonuses, separate PTS/SP, skill requirements, reserve pages 8+7, confirmation input filtering. Original asset and engine parity, notification placement, controls and runtime UNVERIFIED. No compile or runtime tests.

## Pause Phase 4 - precompile
GameApp shares stat selection and spending across inputs. RG DS hud_bottom, main_rgds, native_hud_adapter and native_hud_types expose row focus and + buttons. Empty reserve focuses Close and accepts A/B. Confirmation focus follows the A action. Adjusted preview bounds and long labels. Android HUD and engine provide a dismissible English pause guide and hide the inactive SYS shortcut during pause. No save format or asset changes. Original parity, clipping, focus rendering and device input UNVERIFIED. No build or runtime tests.

## 2026-12-25 - Pause 5D-5G (static review only)

- Baseline audit in artifacts/pause/20261225-134928-3228a57/report.md. Native save is primary. A legacy export warning means the .dat may be stale. Preserve the native file and retry export by saving again after correcting storage errors. Delete removes legacy first and verifies both paths. Load requires map success. Legacy fallback starts fresh and requires player and character blocks.
- RG DS and Android confirmation invalidation and Android independent 3-second deadlines. RG DS refreshes pause selections on input. Check slot 1 -> 2 -> 1, timeout, modal close and interrupted input on device.
- CHAR_GetShortcutID 0x73ff8, CHAR_SetShortcutID 0x7400a and PLAYER_MakeShortcut 0x99cfc support per-character bars. Leader-only editing remains a port policy. Optional native v2 BAR1 records store 12 kind/id pairs for inactive party, reserve and absent members. Active bar stays in prefix. No cooldown persistence. Missing records cannot reconstruct prior layouts. Legacy format unchanged. Older writers can discard the extension.
- INVEN_Initialize 0x8b978 clears 5 x 16 entries. INVEN_GetBagSize 0x8b9c4 reads bag data. Dynamic capacity parity UNVERIFIED. Retain 64 normal and 16 quest.
- Pause toast and swap hint moved, Close Zoom shows world height 192, stat plus hit area matches drawing. Wait Room uses fixed indices and Skills reuses class limits. FPS and visual results UNVERIFIED.
- Before release verify old/new save round trips, invalid maps, partial I/O, leader death, reserve swap and story removal/return with disposable saves. No build, runtime, SSH or hardware checks in 5D-5G.

Phase 7A/B - BananaOS 0.8.1. Phase 6 release SHA256 54DE904402C40441D67DF2B0D14D7B064D8AC6D18D4A2FBFDF5766D1963C7F9E verified. SSH selected offscreen single display 640x960. Separate Inotia3-Pause-Test.sh deployed to SD2 Ports, test saves under /data/inotia3-pause-5g-01/saves. Ten production hashes unchanged after deployment. See artifacts/pause/phase7-5g-01/manifest.md for runtime status.

## Phase 8 - Pause UI review against the older RG DS port

- Reference images in artifacts/pause/old-port-516/comparison (03 through 08, both panels). These represent the old port, not a capture of the original Android release. UI1/UI2 atlas, portrait0..8 metadata, game.dat PORTRAITBASE, game_database.cpp, sprite_pack.cpp and RG DS HUD/input paths reviewed. Modified engine_core/src/core/game_app.cpp and game_app.hpp. Shared renderer affects Android too. Lower HUD kept intact.
- Status uses name (163,40), level/class (163,63), original inks and gauge origins (185,92/112/132) from TouchUIView_DrawStatus 0xc7d18. Portrait_DrawUI 0xc6254, TouchUIView_DrawSkill 0xc9928 and TouchUIView_DrawParty 0xca0b8 support the portrait choice. Reuse cached neutral portrait pieces with aspect fit. 24 type 0/2 rows had in-bounds pieces, 18 have no base piece. Fall back to party sprite when absent. No portrait lookup by unrelated mini icon.
- Equip (0xc8f64) two columns flank the sprite. Five direct bag selectors, existing capacity. Skill keeps two grids and binding/upgrade controls. Party keeps AI, leader selection and Wait Room in a compact list beside the portrait, not the complete original roster subpanels. Quest now shows five rows. System (0xc7b64) root follows the reference Save, Help, Settings, Main Menu. Save contains Save/Load. Settings contains speed, preset, language and sound. B returns one level. Confirmation paths retained.
- Static layout review covered 74 primary rectangles grouped by tab at 480x320. No same-level pair intersections in this sample. Nested controls (stat plus, AI and slot arrows), glyphs, animation extents and final compositing require runtime checks. No build, deployment, SSH or save writes in this pass. Exact parity, hardware performance and Android behavior UNVERIFIED.
- Next check all six tabs with matching character and preset. Compare both panel captures with old-port-516. Check D-pad/portrait synchronization, empty skill pane, all five bag pages, quest row 5/6, Wait Room outside tap, slot-arrow margins, Back and cancel. Use disposable saves only for overwrite/load tests.

## Phase 8B - Story dialogue (pre-compile)

- Supersedes the unified speech-bubble notes for database events. Local NPC chat retains bubbles. No change to Phase 8 pause layouts, save formats or event command indices.
- Original ARM references: EVTSYSTEM_Draw 0x86dc4, DrawDialog 0x86c9c, DrawTellCenter 0x86c50, PressKey 0x87938, Portrait_DrawEvent 0xc6228, Portrait_Draw 0xc6060 and TEXTCTRL2_Draw 0xb0a7c. The resolved UI3 address is gImgUI3 0xd5ba48. UI3.pngi pieces 22/21/20 are 480x131, 241x101 and 236x101. PORTRAITBASE neutral piece +6 and emotion pieces +8..10 share PNGI baseline offsets, flipped together on the right. Table lookups without valid art leave the text panel visible.
- engine_core/src/story/event_vm.{cpp,hpp} and core/game_app.{cpp,hpp}: preserve explicit and overflow pages, highlight state, speaker identity and event 0. Resolve actor 283 through NPCINFOBASE. Hero uses party slot 0. Use FontLoader for French event text, NPC/monster names and choices, with English fallback. Repair two malformed inline tags in EN/FR. Text reveal uses UI time. First advance completes a partial page. Choice layout and hit areas share a cache keyed on labels and viewport.
- targets/rgds_plus/src/{hud_bottom.cpp,hud_bottom.hpp,native_hud_adapter.cpp,native_hud_types.hpp,main_rgds.cpp} and targets/android_phone/app/src/main/cpp/android_hud.cpp: skip availability, choice gating, Next and refresh. RG DS choice mode uses D-pad/A or main panel touch after swap. No quick save/load/delete on that deck during a choice.
- Offline data/layout simulation only (not an engine test): 2163 commands in each language at widths 320/480/512. At 480 and 512, EN 3179 pages including 8 overflow pages, FR 2997 including 18. Event 365 command 11317 text 14823 kept the ending in five narration lines at 480. Choice table 60 measured up to 174 logical px high at 320. Of 808 nonzero emotion rows, 802 mapped directly to in-bounds expression pieces by raw actor key. Three type-0 id-1 cases normalize to hero 0. NPC 59 and monster 13 lack matching original portraits.
- UNVERIFIED: exact bitmap font, text color codes, 45 glyphs/sec, 0.22s narration fade, flip alignment, portrait-less fallback, language quality (ASCII folding), mid-dialog viewport changes, camera transitions and runtime performance. Compare opening event 0, event 1 expressions, actor 283 after event 6, choices 59/284/293, event 365, locked Skip and NPC chat on hardware. No compilation, device run or deployment during Phase 8B.

## Phase 10 - Planning only

- Baseline evidence in artifacts/pause/phase9c/laporan-phase-9c.md. Draft design in docs/superpowers/specs/2026-12-25-phase-10-design.md and checklist in docs/superpowers/plans/2026-12-25-phase-10.md. No gameplay changes, build, tests, deployment or new ARM findings in this planning pass.
- User prefers readable speech bubbles for cutscene conversations and the current rebuild System menu with visual fixes only. Preserve Phase 8B paging, highlights, input and speaker identity. Verify the Parker position and stray 3 independently. Different display modes and party composition limit direct comparisons. All Phase 10 changes remain proposed.

## Phase 10A-C - Precompile

See artifacts/pause/phase10/hasil.md. game_app.cpp/.hpp, event_vm.cpp and hud_bottom.cpp now use UI1 event speech bubbles, retain center narration and emphasize Next. Event 3 offscreen Parker no longer pulls camera before command 174. See the follow-up below for the revised camera and map findings. No new ARM disassembly, build, SSH or device test. System unchanged.

## Phase 10D-F - Precompile

See artifacts/pause/phase10/hasil.md. game_app.cpp/.hpp, hud_bottom.cpp/.hpp and main_rgds.cpp changed for title, class identity, status bonuses, equipment labels, skill focus, reserve grid and quest detail scrolling. System untouched. Static geometry checks only. No new ARM findings, build or deployment. User scope confirmed in 10G. Omit OST & CREDIT and retain GOLD (G) only. Circular skill frames sourced from UI.png.jpg pending hardware review. Check final pixels and input on hardware after build approval.


## Phase 10G - Precompile review

System retains rebuild controls. Updated text positioning in engine_core/src/core/game_app.cpp and resolution, guide and slot text in targets/rgds_plus/src/hud_bottom.cpp. Reviewed shared game_app.hpp, event_vm.cpp, hud_bottom.hpp, main_rgds.cpp, native_hud_types.hpp, bitmap_text.cpp and world_map.hpp contracts across Phase 10. User decisions recorded in Phase 10 plan and design. No new ARM findings. See artifacts/pause/phase10/hasil.md for static geometry results, outstanding hardware cases and Parker evidence. Ready for approved test build only. No compile, deployment or save operations performed.

### Phase 10G follow-up before build approval

- STORY-01. The map 10 Event 3 call from NPC 62 holds the shot and uses a bubble without a tail. The later scripted pan and Event 4 focus remain intact. No actor relocation. Verify on device.
- STORY-02. Feature 20 at tile (8,6) on map 10 matched 140/140 sampled pixels in each Phase 9C doorway frame. Exclude just this placement in world_map.cpp. No damage filter. Removed the temporary Parker logging.
- game_app.cpp/.hpp, android_hud.hpp and android_engine.cpp preserve the cutscene camera center across display changes and adapt bubble bounds to screen controls. hud_bottom.cpp/.hpp and main_rgds.cpp share reserve focus and target with the core. Checked the HUD adapter, mercenary slot order and event page limits. See artifacts/pause/phase10/hasil.md for static checks and outstanding on-device cases. Build, deployment and hardware verification await separate instructions.

### Phase 11 - Review before compilation

The Phase 10 hardware captures in artifacts/pause/phase10/hasil.md are the baseline. No new ARM analysis or claim of exact visual parity. Updated the native C++ renderer and SDL HUD with shared panel styles, gold rims and teal focus. No web runtime or external art required.

- engine_core/src/core/game_app.cpp and .hpp cover pause, Shop and gameplay. Equipment hides DMG and uses proportional pixel-snapped sprite sizing. Upper and lower Status now use the database EXP threshold. Skill selection opens details with the existing learn and shortcut actions. Quest arrows reflect available scrolling. Monster levels use the same entity as the HP bar, with up to three lanes. Labels without space are suppressed. Summons and cutscenes are excluded.
- engine_core/src/shared_assets/game_database.cpp and .hpp cache EN and FR skill text. Descriptions start at 1441, four entries per skill in name order starting at 1258. Do not use atlas order for Sniping and Ice Sniping. N marks variable formula values, not a calculated effect preview.
- targets/rgds_plus/src/hud_bottom.cpp, native_hud_adapter.cpp, native_hud_types.hpp and main_rgds.cpp cover menu styling, save-slot affordances, rewards and Shop controls. The physical Shop enchant button stays X even after battle remapping. No changes to combat calculations, prices, save format or quest state.
- Static checks covered 96 skill mappings in game.dat and 192 localized descriptions, text wrapping, sampled geometry, monster label bounds and source delimiters. Longest simulated description 9 lines at 36 columns, 6 at 54 and 5 at 57. No compilation, execution or deployment. Verify on device after approval, especially sprite sharpness, contrast, locked skill icons, detail and shortcut interaction, Shop tabs, and crowded encounters.

### Phase 11 - Build results

- RG DS+ Release AArch64 built successfully. targets/rgds_plus/build_aarch64/inotia3_rgds (3280064 bytes). SHA-256 d226c104f0fae0f9b403151adce6892bd597d3d1502b985a30d637fb68591e9f
- Android Debug arm64-v8a built successfully. targets/android_phone/app/build/outputs/apk/debug/app-debug.apk (5436278 bytes). SHA-256 ee7ac2cef5482014faefc958de4f8009b9b4070f1c25f42a5424b2317fa5c392
- Verified ELF headers. No deployment or runtime checks during this build.

### Phase 12A - Carnia Grimoire, pre-compile review

- Compared implementation with the five approved PNG references in `artifacts/ui-redesign/renders` and the two CSS specifications. Rendering remains native C++17 through IRender2D and SDL2. No browser runtime, external art, new font or asset repack.
- Core changes in engine_core/src/core/game_app.{cpp,hpp} and engine_core/src/assets/sprite_pack.{cpp,hpp}. The atlas constants use the supplied Title wood/stone plates, MainMenu tree/gear, UI sockets, UI1 parchment/pile, UI2 corners and Quest speech/coin. UI3 mini-busts 0 through 19 use PNGI with source bounds checks. Retained the original logo/light, map 134, costume animation and NPCABILITYBASE 390 through 395. Bar width reaches full at 30 as in reference 02. No change to attribute values.
- 01 and 02 share render, hover and touch geometry, including picker rows. The Continue level uses the first occupied slot with readable metadata. The class header and central action retain Android Back and Start touch access. Labels are prepared at init, viewport or language change, and save revision. Removed the unconditional fallback texture upload.
- 03 to 05 use a shaded narration band and warm UI1 bubbles with a bronze name tab, brass portrait and the original tail when there is space above an on-screen speaker. No rune-circle layer. Retain the off-screen Parker exception, actor 283, story byte offsets, highlights, explicit pages, UI-time reveal, choice layout and non-story B behavior. Core Skip also rejects active choices explicitly.
- RG DS changes in targets/rgds_plus/src/hud_bottom.{cpp,hpp}, ui_assets.{cpp,hpp}, native_hud_types.hpp, native_hud_adapter.cpp and main_rgds.cpp. Cache cropped SDL textures once from the decoded SpritePack after app init, release on shutdown. The save summary exposes a name, so Lasiel selects UI3 6 and the player fallback is Lucio 0. Check other legacy names. The 2-column, 3-row deck uses the existing starter icons and class data.
- Chronicle takes precedence over save overlays. No quick-slot, save, load or delete controls in CutsceneDeck. Next respects partial reveal. Touch Skip requires canSkipDialog and no choice. Existing START routing remains unchanged. SELECT+R1 and the scene speed control retain 1x to 3x simulation while text stays at 1x. The HUD publishes completed words and retains one preceding distinct page per event. Consecutive identical pages with identical speaker, portrait and narration state are indistinguishable. computeBottomHudHash includes the page, speaker, portrait, history, visible word boundary and title focus. The three decks use event updates instead of passive party polling. Field and menu polling remain unchanged.
- Existing ARM references only. TITLE_Draw 0xbb154, DrawTitleEffectLighten 0xbb0f4, STATEMAINMENU_ProcessSelectClass 0xbca7c, EVTSYSTEM_Draw 0x86dc4, DrawDialog 0x86c9c, DrawTellCenter 0x86c50, PressKey 0x87938 and DrawSpeechBubble 0xab69c. No new disassembly. No changes to EVTSYSTEM_Process opcodes, save%d.dat, I3NS v2 or EN/FR resources.
- UNVERIFIED before build. Pixel match, alpha, glyph metrics, compact viewports, portrait selection, touch after swap, Android, 60 FPS, peak RAM and steady-state allocation/upload counts require runtime verification. IRender2D has no font-face selector and FontLoader exposes no glyph accessor. Narration uses scaled native bitmap text, so the reference serif is not reproduced. Top sheet caching is lazy and page/layout caches may grow on content changes. Check opening event 0, short and long Lasiel lines, event 3 Parker, choices, locked Skip, all six classes, four slots and both languages. No compile, unit tests, simulation, runtime, SSH, deployment or save writes during this pass.

## Phase 12B — Carnia Grimoire Pause (pre-compile)

- Shared native six-tab header uses pauseTabHitRect, raised gold selection and UI1 purse / Skill SP. References are renders 06–08 and the two Carnia CSS specifications. No web runtime.
- Status and Equip share the animated party preview, with the sprite anchor on the pedestal axis and symmetric clearance for weapons. Both Status displays use the database EXP threshold and the same ten combat readouts. ATK uses physDmg, DMG spans minPhysDmg to physDmg and M.EVD retains the HUD half-evade display convention. These display mappings still need comparison with the original.
- Equip keeps eight gear positions and five existing bag pages. The 8 by 2 bag uses eight-column navigation. The lower deck follows gear or inventory focus, including enchantment, page and confirmation state. X routes to the existing equipped-slot confirm path. Item use, drop confirmation and inventory capacity remain under game control.
- Skill keeps the two directional panes (two columns by four rows per group instead of horizontal rows in 08). Short grid labels open into localized details. The lower grid separates inspection from learning and retains shortcut bindings and paging. Lower Status and Skill retain the quick controls.
- RG DS Plus caches UI/UI1/UI2 ornament textures and includes Pause focus, item and stat changes in HUD redraw hashes. The skill wrap cache depends on text and width. String formatting and HUD snapshot work remain possible allocation sources.
- Static review only. Pending build approval, check Android touch alignment, swapped screens, EN/FR clipping, weapon anchors, gear and skill transitions, redraws, frame time, uploads and RAM on hardware. No compile, tests or deployment performed for this phase.

## Phase 12C — Carnia Grimoire Party, Quest, System and Shop (pre-compile)

Reviewed the supplied 09–13 mockups. Native C++ and SDL rendering only. This section records source review, with no build, tests, hardware capture or deployment.

- Party uses parchment UI3 wells, a Leader seal, numeric HP/MP vials and the same four AI choices on both screens. Attack, Assist, Heal and Hold retain the existing mode order. Physical Y opens the existing reserve picker. Upper 3 by 5 and lower 8 plus 7 selection still use the existing reserve indices. Empty vault Swap has no action. The lower Party screen keeps the existing quick dock.
- Quest uses one game cursor, one Active/Completed flag and the same sorted completed IDs. The Pause journal reads the selected record, leaving the separate field quest overlay independent. Detail uses Quest (67,11,280,304), UI2 corners and the database rewards for party[0]. Notes scroll only on overflow. The top detail caches wrapped objectives and text while open. Lower Notes cache text and append drop sources. The adapter adds selected completed quest data and hashes tab, cursor, detail and rewards.
- System draws Title wood and stone plates directly. RG DS Plus supplies viewport, filter, FPS and swap state to the settings summary. The lower deck keeps display options, language, speed, guide, four Save Tomes and existing confirmation timers. Empty Load is guarded in the upper action path. Lower Load and Del retain slot checks and are dimmed separately. Save serialization is unchanged.
- Shop uses UI1 paper, UI2 plank and corners, Quest signpost and UI1 sockets. Investigate shows enchant level only for equipment. Items without a verified category can display Item. The lower inspection uses available recovery data, comparison or an empty state, and distinguishes sell value from transaction price. Physical X stays on the dedicated enchant path. Buy and Sell keep their own primary action with Enchant disabled. Storage remains a separate two-action layout.
- Only cached ornaments were added to UiAssets. Party, Quest and Shop input changes feed HUD invalidation. Passive snapshot polling on the affected decks uses a separate 500 ms timestamp so a matching redraw hash cannot trigger continuous rebuilds. Existing string formatting, database lookups and HUD snapshot construction can still allocate.

Pending approval for compilation. Verify 09–13 visually, including small viewports and EN/FR, reserve and AI focus, completed ordering, scroll bounds, reward equality, screen swap, empty/occupied saves and three-second confirmation, item categories, prices and physical X. Confirm frame time, allocations, texture uploads and memory on device. No binary parity or performance claim.

## Phase 12D — Android landscape Carnia Grimoire (pre-compile)

Compared the Android HUD source with approved mockups 14 and 15. Implementation changes are confined to targets/android_phone/app/src/main/cpp. No shared gameplay, RG DS Plus, save format or Android build configuration changes.

- Gameplay uses the active member as Leader, two one-tap party pills, numeric HP/MP vials, EXP, a framed minimap, AUTO / SPD / MENU / SYS and a separate Quest shortcut. A floating compass retains the 14% deadzone. ATK uses a procedural sword, six circular skill targets retain item counts and cooldowns, and PAGE switches the existing shortcut page. SYS is absent in Pause. Cutscene NEXT and SKIP remain gated by dialogue, choices and skippability.
- TALK uses a live NPC proximity hint (36 world units, excluding ref 287). Exact interaction eligibility is private to the core. Taps delegate to interactNearestNpc(), so a nearby noninteractive NPC may show a hint without an action. No event table scans or combat fallback were added.
- Save Tomes and Display & Controls share geometry for drawing and touch. The Pause shortcut is enabled during gameplay. Empty slots disable Load and Delete. Save/load and delete confirmations keep separate three-second deadlines. Slot changes, cancellation, save refresh and unrelated taps disarm deletion. Class and map labels refresh on System entry and language changes. Save summaries have no portrait index, so filled tomes use Lucio (UI3 index 0).
- Safe bounds and device density drive the 44 dp minimum design. Short landscape layouts reflow the controls, including a single utility row and compact modal variants. Very small multi-window sizes below 176 dp safe height cannot fit the four-row variant. Wide Fill and Classic 3:2 retain the game transform. Modal entry releases touch movement. Quest, Map and Help use the same safe frame and close target.
- UI sockets, MainMenu gear and PNGI-indexed mini portraits are packed into one 384 x 256 RGBA atlas at initialization (384 KiB CPU staging plus GPU texture). GL upload occurs on surface creation and context recovery. Minimap refresh is keyed by map ID, layer identity, dimensions and context. Texture creation restores binding and unpack alignment. Circle/ring and text geometry use bounded buffers and a preallocated streaming VBO. Text submits in chunks of 48 glyphs. The existing engine exportHudSnapshot() can allocate. End-to-end zero allocations and GPU timings remain unverified.

Source review only. No Gradle, compilation, tests, device runs or deployment. After approval verify landscape cutouts, high density, both viewport modes, opacity, multi-touch and physical controls, dialogue choices, save confirmation expiry, localization, interaction hints, GL context recovery and frame allocation/upload traces.

## Phase 12 Mode C Audit Fixes & Compile

- **Engine Core:** Keyed out opaque white `(255,255,255)` background inside the 8 `UI1.png.jpg` equipment silhouette tiles (`394/429, 2/37/72/107, 32x32`) in `sprite_pack.cpp` so empty slots render clean transparent silhouettes on both Top & Bottom Equip; fixed `pct()` negative modulo in Pause Status; prevented locked skill level text overflow and hint-bar border collision in Pause Skill, expanded skill detail popup to cover the description folio (`h=226`), swapped inverted Quest `!`/`?` icons to match `game_app.cpp:6282`, and refreshed `tomeLabels_` inside `GameApp::setLanguage()`.
- **RG DS Plus:** Swapped inverted Quest `!`/`?` icons in `renderJournal`; removed orphaned half-width `leftPanel` behind full-width `SkillDeck`; switched `PartyDeck` (active & reserve) and `SystemDeck` Save Tomes to `UI3` alpha-masked busts (`drawBust`) with `Lasiel` (`6`) / `Lucio` (`0`) selection and `drawMiniPortrait` fallback; fixed HP/MP vial 2px sheen blend mode; guarded `completedJournalIds()` OOB read and expanded `menuStatsHash` / `menuPartyHash` coverage; unified idle snapshot polling to `500ms` across all non-static decks to fix the 60Hz `buildNativeHudState()` rebuild regression.
- **Android:** Fixed hard compile error in `renderQuestModal` (`line(..., kMuted)`), clamped `layoutSystem()` and `size_t` substring widths, gated System `Save` on `field`, switched `openHelp()` to call `resetPointers()`, cleared stale joystick/game-touch pointers across mode transitions, applied HUD opacity `ink()` to buff progress bars, updated stale Help slot copy, selected `UI3[6]` when `heroName == "Lasiel"`, stopped Android Back (`keyCode == 4`) from dimming touch HUD to 35%, changed `AndroidEngine::shutdown()` to `uiAssets_.onContextLost()`, and removed the `if (ready_)` guard in `Gpu2dRenderer::shutdown()` so partial init cannot leak `program_`.


## 2026-12-26 — Ranged Cliff/Wall Parity, Pause Menu 1:1 Redesign, Skill-to-Slot Binding Fix & Android USB Debugging Verification
- **Ranged Basic Attack Cliff vs Wall Parity (All Party Members):**
  - `engine_core/src/world/collision.hpp/.cpp`: Added `CollisionGrid::isProjectileBlocked(tx, ty)` (allows ranged shots over cliffs/mountains/rising ground/water/swamps in verified tile ID ranges `<= 0x0BF`, `0x340..0x35F`, `0x3C0..0x3D4`, `0x410..0x43F`; blocks solid walls and out-of-bounds). Updated `hasLineOfSight()` to sample every `4.0f` px with `isProjectileBlocked`.
  - `engine_core/src/core/game_app.hpp/.cpp`: Added `groundOffsetY` on `ActiveProjectile`, enforced LOS/ground-plane wall stop in `updateProjectiles()`, `triggerAttack()`, locked-target engage, and `autoBattleEnabled_`, and updated ranged party allies to spawn real projectiles (`attackerIdx = i`, NOT `activePartyIdx_`) with LOS check.
- **Pause Menu 1:1 Carnia Grimoire Redesign (Legacy Paper Removed):**
  - `engine_core/src/core/game_app.cpp`: Removed legacy parchment backdrop (`UI1 {2, 153, 385, 240}`), right-side vertical paper party tabs (`drawPartyTab`), and left close `X` sprite (`UI2 {325, 153, 42, 40}`). Reclaimed full `480x320` forged-iron layout across all 6 tabs (`STATUS`, `EQUIP` with 4-zone D-Pad nav & `07` column order, `SKILL` with `8x1` Active + `8x1` Passive & Shortcut Bind Bar, `PARTY` with 3 cards + 4 clickable AI pills + 5-col mini stats + centered Reserve modal, `QUEST` + `Quest Detail` scroll, `SYSTEM` with `kAutoSaveSlot = 3` / `AUTO` guard & `autoSave()`).
  - Synced `getTopCursorOverlay()` and `handleScreenTouch()` with all updated `PauseUiRect` coordinates.
- **Skill-to-Slot Binding Fix (RG DS+ & Android):**
  - `engine_core/src/core/engine_types.hpp`, `game_app.hpp/.cpp`: Added `InputSnapshot::pauseActionX`, `openSkillBindMode()`, and `pauseSkillAction()`. Fixed `assignSkillToShortcut()` to look up `actId` directly (cursor-independent) and move/clear duplicates on the same page. `A` on Tab 2 learns/upgrades or enters bind mode; `X` opens/cancels bind mode; `L1`/`R1` toggles Page A/B while in bind mode.
  - `targets/rgds_plus/src/main_rgds.cpp`, `hud_bottom.hpp/.cpp`: Routed `pauseActionX`, added `openSkillBind` action & `08-pause-skill.html` 3-button bottom dock (`Back (B) | Bind to Slot (X) | Learn/Upgrade (A)`), `AUTO` slot pill on slot 3, and toast feedback when tapping empty shortcut sockets.
- **Android UI & Ambient Audio Wiring:**
  - `targets/android_phone/app/src/main/cpp/gpu_2d_renderer.hpp/.cpp`, `android_render2d.cpp`: Added `drawTextScaled()` for exact logical text scaling (fixed left-shifted small bitmap text on `2720x1224`).
  - `gpu_ui_assets.hpp/.cpp`, `android_hud.cpp`: Aspect-fit `drawMiniPortrait` and `drawMinimapTerrain` (`computeMinimapFitRect`), `iron()` gradients & rivets, `HP`/`MP` vial prefixes, minimap dark scrim + `MAP` tag, System modal brass divider + smooth gold gradient + `AUTO   Auto-Save (Empty)` + `activeSlot_ < 3` Save guard.
  - `AndroidAudioEngine.kt`, `NativeEngine.kt`, `jni_bridge.cpp`, `android_engine.hpp/.cpp`: Routed controller `X` to `pauseActionXQueued_` in `PauseMenu` and wired `playAmbient`/`stopAmbient` through JNI with `pauseAll`/`resumeAll`/`release`/`onSoundStreamVolume` handling.
- **Verification:**
  - `git diff --check`: exit 0.
  - `inotia3_native_check`: exit 0, 0 warnings (`ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!`) including new regression tests for cliff vs wall projectile/LOS parity, `canManualSaveSlot(0..3)`, and Skill-to-Slot Binding.
  - `gradle :app:assembleDebug` (`inotia3-android`): `BUILD SUCCESSFUL in 2m 14s`.
  - Installed & verified live on `Infinix_X6873` (`143352557S109082`, `2720x1224`) via USB Debugging (`adb`) with saves preserved.
  - **RG DS+ (`inotia3_rgds.aarch64`):** NOT compiled yet (awaiting explicit user approval).

## 2026-12-26 — Rounds 2–4: Free Ludo Toolbox + `game-ui-ux` Audit, Forged-Iron Redesign & RG DS+ Static Polish (Pre-Compile)
- **Tooling Cleanup:** Removed paid-only `"ludo"` MCP entry from `~/.gemini/config/mcp_config.json` (kept `"rea"` intact). Global `@ludoai/cli` `0.5.0` free offline `ludo toolbox` verified working with zero login.
- **Forged-Iron Standardization & Paper Removal:**
  - Removed `Ornament::Paper` from `targets/rgds_plus/src/ui_assets.hpp/.cpp`, converted `deck::Paint::folio()` to `iron(b, false, true)` across all 6 call sites in `targets/rgds_plus/src/hud_bottom.cpp` with light high-contrast inks.
  - Cleaned up unused `deck::ink` and `deck::inset` constants in `targets/rgds_plus/src/hud_bottom.cpp` and aligned slot 3 (`AUTO` / `Auto-Save` / `Auto Only` dimmed Save) across `SavePanel`, Pause dock, `renderPauseSystemTab`, and `renderTitleDeck`.
  - Updated Android Help line 8 in `targets/android_phone/app/src/main/cpp/android_hud.cpp` to `"System: tap S1-S3 or AUTO for save tomes."`.
- **Live Android Verification (`143352557S109082`, `2720x1224`):**
  - `ROTATION_270` (`17_gameplay_rot270.png`): `w=2720 h=1224 leftDark=0 rightDark=0` — **0px black bars** and ~120px clear cutout margin on right edge (no `MainActivity.kt` workaround needed).
  - FR Localization Sweep (`11_sys_fr.png`..`16_sys_en_restored.png` via `ludo toolbox image contact` + read-only subagent audit): Zero clipping, zero overflow, zero missing glyphs on all tabs; English cleanly restored in `16_sys_en_restored.png`.
  - **Open Parity/i18n Note:** Toggling `French` updates the `Language: Francais` indicator badge, while System Menu & Pause Menu UI chrome strings (`EQUIP`/`SKILL`/`QUEST`/buttons) remain in English (and `Language: Francais` lacks cedilla `ç`).
- **Verification Gate:** `git diff --check` exit 0, `inotia3_native_check.exe resources\assets\common\game_res` exit 0.
- **RG DS+ (`inotia3_rgds.aarch64`):** **NOT compiled yet** (awaiting explicit user approval).


## Batch 2 — Combat, Stats, Boss AI, Economy/Drops, Mercenaries, Inventory, Consumables, Collision, Sprites & Save System (1:1 `libgame.so` Parity)

- **Status:** Code edits applied cleanly, **NOT compiled yet** (awaiting explicit user approval per No Auto-Compile guardrail).
- **Verified `libgame.so` Functions & Addresses Matched:**
  - `CHAR_InitializeFromBuff @0x7990c` (`BUFFUNITBASE` type `1` `UTIL_Calculate` op, type `5` threat modify, type `6` dispel buff)
  - `CHAR_UpdateAttrFromEquip @0x744d8` & `CHAR_Act_M_DD @0x7df40` (`a[16]` Magic Resistance permille vs `a[15]` Magic Defense)
  - `CHAR_UseItem @0x7d41c` (revive scrolls `347` 10%, `647` 100%, `880` 100%; `366`/`1075` SP; `830` `CHAR_InitializeSkill @0x7c514`; `831` `CHAR_InitializeStatus @0x7c5bc`; `878` `CHAR_ProcessFreeWill @0x7ca3c`; `879` `CHAR_ProcessSiegeBomb @0x7d3a0` 160px/16 targets/10000 dmg; `949` `CHAR_ProcessLuckPotion @0x76bd8`; `943..947` `ITEMSYSTEM_IsSuperPotion @0x8ed40`; `1076` `CHAR_UseExitPotion @0x79480`; party-wide `ITEMRECOVERBASE` with `0/0 -> 0xFFFF` full heal; party-wide `ITEMBUFFBASE`)
  - `CHARSYSTEM_DropItem @0x84624` (all 5 `DROPINFOBASE` slots: Money, `MakeEquip`, `MakeMisc` grouped weighted selector, `MakeUnique`, Fixed `MONSTERDROPBASE`)
  - `DEALSYSTEM_MakeSale @0x85a08` (`cat = r[2]` weapon/armor/acc filter for `mode == 1`, plus `mode == 3/4/5` random shop stock)
  - `ITEM_GetPrice @0x8e258` (`clsFlags & 0x01` equip pricing including rings/necklaces, `grade` & `enchantLevel` scaling)
  - `SPR_Create @0xa0564` / `SPR_SetPalette @0xa06ac` (opt-in `overrideEmbeddedPal` when `externalPalId >= 0` or `slotPalId >= 0`)
- **Modified Files:**
  - `engine_core/src/combat/entity.hpp`, `engine_core/src/combat/stats_formula.hpp`, `engine_core/src/combat/stats_formula.cpp`
  - `engine_core/src/shared_assets/game_database.hpp`, `engine_core/src/shared_assets/game_database.cpp`
  - `engine_core/src/rpg/shop_mixture.hpp`, `engine_core/src/rpg/shop_mixture.cpp`
  - `engine_core/src/rpg/inventory.hpp`, `engine_core/src/rpg/inventory.cpp`
  - `engine_core/src/rpg/mercenary_manager.hpp`, `engine_core/src/rpg/mercenary_manager.cpp`
  - `engine_core/src/rpg/native_save.hpp`, `engine_core/src/rpg/native_save.cpp`
  - `engine_core/src/world/collision.cpp`
  - `engine_core/src/assets/sprite_pack.hpp`, `engine_core/src/assets/sprite_pack.cpp`
  - `engine_core/src/core/game_app.cpp`
  - `targets/rgds_plus/src/native_hud_adapter.cpp`
- **Remaining `UNVERIFIED` Items:**
  - `GroundDrop` carries base item ID only; equipment grade & options are rolled on pickup (`addItemStack`) instead of at drop time.
  - `CHAR_UseExitPotion` return-town global offset (currently warps to nearest visited map with `portalStoneLanding`, fallback map `10` Carnia Village).
  - `CHAR_ProcessSuperPotion` soft-cap check against `CONSTBASE[0x12..0x13]`.

## Batch 3 — UI, UX, Render & Platform Shell Fixes (RG DS Plus & Android, Pre-Compile)

- **Status:** Code edits applied cleanly across `engine_core/`, `targets/rgds_plus/`, and `targets/android_phone/`, **NOT compiled yet** (awaiting explicit user approval per No Auto-Compile guardrail).
- **Modified Files:**
  - `engine_core/src/shared_assets/bitmap_font_data.cpp` — Added missing 5×8 ASCII glyphs (`"`, `$`, `;`, `@`, `^`, `~`).
  - `engine_core/src/assets/sprite_pack.cpp` — Fixed rotated off-center `rSpan` calculation (`std::hypot(maxXDist, maxYDist)`).
  - `engine_core/src/core/game_app.hpp`, `engine_core/src/core/game_app.cpp` — Added `isFriendly` summon HP bars, moved `drawBossInternalDarkness` after Y-sorted drawList, `imgFontDigitCache_` leak fix on context loss, `drawEffects(2)`, centered combat callouts & crit digit styles, `Shop`/`Mixture`/`WorldMap`/`GameOver` notifications, `Cutscene` dialog before choice popup, `PauseMenu` layout/touch/scaling/overwrite fixes, and full `exportHudSnapshot()` parity (`lowMp`, real `skillLevel`/`evalActManaCost`, multi-objective quest progress, NPC quest markers).
  - `targets/rgds_plus/src/input_rgds.hpp`, `targets/rgds_plus/src/input_rgds.cpp` — Destructor cleanup, device path dedup, always drain `evTop_`.
  - `targets/rgds_plus/src/audio_manager.cpp` — Main-thread single-SFX-per-frame decode to eliminate `Mix_LoadWAV` race & double-decode.
  - `targets/rgds_plus/src/tile_renderer.hpp`, `targets/rgds_plus/src/tile_renderer.cpp` — `cachedMapId_` ABA pointer reuse fix.
  - `targets/rgds_plus/src/rgds_render2d.cpp`, `targets/rgds_plus/src/dual_screen.cpp` — `du == 32768` alignment guard, `flipH` clamping, cursor outline fix, `flipPending` check.
  - `targets/rgds_plus/src/main_rgds.cpp`, `targets/rgds_plus/src/native_hud_adapter.cpp`, `targets/rgds_plus/src/hud_bottom.cpp` — Auto-save on quit, backlight wake, combo leakage & overlay/reserve-swap fixes, `sCachedMarkers` invalidation, weapon `DMG` display, removed nonexistent `LUK ??`, `Sell value:` label, `GameOverDeck` focus highlight.
  - `targets/android_phone/app/src/main/java/com/inotia3/engine/GameGLSurfaceView.kt`, `MainActivity.kt`, `AndroidAudioEngine.kt`, `AssetImporter.kt` — Thread-safe insets & touch queueing (fixes Reimport deadlock), gamepad axes/triggers, lifecycle cleanup (`OnBackPressedCallback`, `showImporter()`, `onDestroy()`), `synchronized(lock)` audio fixes & `MediaPlayer` leak fix, path traversal & `.import_ok` cleanup.
  - `targets/android_phone/app/src/main/cpp/jni_bridge.cpp`, `android_engine.hpp`, `android_engine.cpp`, `android_hud.hpp`, `android_hud.cpp`, `android_render2d.cpp`, `gpu_2d_renderer.cpp` — `gBridgeMtx` guard, hold-to-attack & stuck joystick reset, Android Back/Y mapping, `loadSlot` reset, DPI-scaled toast & `dialogControlsBottom()`, `recomputeLayout` medallion overlap fix, `handleSystem`/`renderSystemModal` field-gating & Language selection fix, `resetPointers()` on Title SYS/Cutscene SKIP, `SYS` gear icon padding, non-ASCII UTF-8 handling.
- **Note:** All Batch 1–3 edits remain uncompiled pending user approval.

## Batch 4 — Dead Code Removal, RAM/FPS Hot-Path Optimizations & Full 3-Target Verification Build

- **Status:** **COMPILED & VERIFIED** across host x86 `inotia3_native_check`, RG DS Plus `aarch64`, and Android `arm64-v8a` Debug APK.
- **Core (`engine_core/`):**
  - `sprite_pack.hpp/.cpp` — Lazy-loaded `portraits_[0..8]` (~9 MB startup RAM saved), removed unused `optionSheet_` (~1 MB saved), removed 0-caller `decodeFirstValidBitmap`, `packByName`, `decodeEffectFrame`, `decodeImgFontDigit`.
  - `shop_mixture.cpp` — Eliminated 6×/frame `Inventory` deep heap copy in `MixtureSession::canCraft()` with zero-allocation bag slot accounting.
  - `inventory.hpp/.cpp` — Removed unused `computeGearBonuses`; fixed `depositToStorage()` default `stackable = true` when `database_ == nullptr` (matches `addItem()`).
  - `game_database.hpp/.cpp` — Added O(1) `itemStaticOptsByItem_` index cache and `hasCostumePalettes_` short-circuit; removed unused `classAllSkills_`, `allSkillsForClass`, `reloadMemoryText`, `npcEquipmentFromAbility`, `weaponAnimMaskForItem`, `imagePackName`, `monsterDropsFor`, `mapHasBossWarning`.
  - `game_app.hpp/.cpp` — Added `npcInfoCache_`/`npcAbilityCache_` & `monsterLabelScratch_` (cleared on language switch); skipped overhead NPC quest badge hashing/decoding during `Cutscene`; removed unreachable `pauseSkillAction_ >= 0` branches, unused fields (`bossWarn*`, `detail*`, `SystemDisplay::swapped`, `PortalCluster::flags`), `onLightParchment` branch, and `folio()` wrapper; fixed `swapMainPlayer(2, 283)` order so `enterLasielPrologue()` always runs even after `onSpawnActor(2, 283)`; reset `hiddenActorNames_` in `startNewGame()`.
  - `asset_formats.cpp` — Removed unused `readI16LE`.
  - `tests/native_check.cpp` — Updated `[3/5]` prologue assertion to verify 1:1 `NAMEHIDESYSTEM_Add` (`op=63`): `party_[0]` is Lasiel (`refId == 283`) while dialog speaker is masked to `"???"` (`SYMBOLBASE[0x51]`, verified against `CHAR_GetName @0x73f28`).
- **RG DS Plus (`targets/rgds_plus/src/`):**
  - `ui_assets.hpp/.cpp`, `main_rgds.cpp` — Uploaded `botSkill_`/`botItem1_`/`botItem2_` directly from `SpritePack` (eliminated duplicate disk PNG decodes & 7 unused textures: `botWorldMap_`, `Wood`, `Stone`, `TL..BR`); removed unused `lastBotDrawMs`.
  - `audio_manager.hpp/.cpp` — Removed dead preload worker thread/mutex/CV and 5 unused methods (`onSoundPause`, `onSoundResume`, `onSoundVolume`, `onSoundSetVolume`, `onSoundStopAll`).
  - `hud_bottom.cpp` — Removed unreachable `!inPauseMenu` `MenuDeck` path and unused `menuQuickSlotRect`.
  - `native_hud_adapter.cpp` — Fixed `app.quests()` -> `app.questManager()`; removed duplicate `hashMix(ch, inv.gold)`.
  - `rgds_render2d.hpp/.cpp`, `bitmap_text.hpp/.cpp` — Removed unused `hasClip_`, `drawCentered`, `glyphColumns`.
- **Android (`targets/android_phone/`):**
  - `AssetImporter.kt` — Removed ~130 lines of dead XML/AXML parsing (`parseXmlTable`, `parsePlainPlistXml`, `parseAxmlStrings`, `AssetEntry`).
  - `gpu_ui_assets.hpp/.cpp` — Uploaded skill/item sheets directly from `SpritePack` (removed duplicate disk decodes & CPU RGBA copies).
  - `android_hud.hpp/.cpp`, `android_engine.cpp`, `android_render2d.hpp/.cpp` — Removed dead `btnAuto_`/`btnSpeed_`/`btnQuest_`, `backPressed`, `setScale()`; added `<cmath>` for `std::floor`/`std::ceil`.
  - `gpu_2d_renderer.hpp/.cpp` — Removed `drawGameTexture`/`drawSword`; cached program/VBO/attrib setup in `beginFrame()`; added VBO chunking & empty-scissor clipping; batched `drawDashedRing()` (24 -> 1 draw call) and `drawBorder()` (4 -> 1 draw call).
- **Verification Build Results:**
  - **Host x86 `inotia3_native_check`:** `ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!` (`[1/5]` Assets OK incl. lazy `portrait=221x282`, `[2/5]` World OK, `[3/5]` Story OK `ev[0] speaker=???`, `[4/5]` Combat & I3NS v2 OK, `[5/5]` Quests OK).
  - **RG DS Plus `aarch64`:** Built cleanly (0 errors, 0 warnings) -> `targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` (`3.3M`).
  - **Android (`arm64-v8a`):** `gradle :app:testDebugUnitTest :app:assembleDebug` -> `BUILD SUCCESSFUL in 52s` (0 errors, 0 warnings). (Note: run one quick incremental Android build if you want the 2 tiny post-check fixes in `swapMainPlayer`/`depositToStorage` packaged into the APK.)

## Hotfix Post-Batch-4 — Android Lasiel Prologue & RG DS+ Basic Attack / Monster Attack Parity

- **Status:** **COMPILED & VERIFIED** across host x86 `inotia3_native_check`, RG DS Plus `aarch64`, and Android `arm64-v8a` Debug APK.
- **Root Causes & Fixes:**
  1. **Android New Game shows Lucio instead of Lasiel:**
     - `targets/android_phone/app/build/outputs/apk/debug/app-debug.apk` (`18:11:59`) was built 10 seconds before the `swapMainPlayer(2, 283)` ordering fix was saved in `game_app.cpp` (`18:12:09`). Rebuilding Android APK will ship the fix.
     - Hardened `cb.onSpawnActor` (`game_app.cpp`) so `actorType == 2 && actorId == 283 && prologueBlockActive_` only repositions `party_[0]` and never prematurely stamps `hero.refId = 283` before `op=49` calls `enterLasielPrologue()`.
  2. **RG DS+ Lasiel Basic Attack Freezes / 0 Damage & Monster Attack Bugs:**
     - `Entity::faction` defaults to `1` (`Hostile`). Set `faction = 0` (`Ally`) explicitly in `startNewGame()`, `enterLasielPrologue()`, `exitLasielPrologue()`, `initStoryMember()`, `summonGolem()`, and `savedMainHero_` in `loadSlot()`. Set `faction = 2` (`Neutral`) on NPCs in `cb.onSpawnActor`, `cb.onMoveActor`, `populateMapEntities()`, and `handleMonsterKilled()`.
     - Enforced symmetric `CHAR_IsHostile @0x79d98` (`isHostileTo`) in `selectMonsterTarget()`, `updateProjectiles()`, `explodeGolem()`, and all monster target loops inside `castShortcutSlot()` (MultiShot `62`, MissileStorm `99`, ArrowRain `68`, CrazyRush `14`, ShadowAttack `48`, PoisonKill `52` + spread, and generic single/AoE).
     - Fixed monster melee attack animation duration (computed from `animationFrameCount()` at 10 fps instead of fixed `0.30f`), guarded `m.animTimer = 0.0f` during `isMoving` transitions when `m.attackAnimTimer > 0.0f`, and wired `playCombatHitSound(m, -1, 2, res.outcome)` (`CHAR_PlayHitSound @0x7dda0`).
     - Aligned event-spawned monsters in `cb.onSpawnActor` and `cb.onMoveActor` with `spawnPersistentMonster()` (`isBoss`, `kind`, `faction`, `moveSpeedPx`, `atkDelaySec`).
     - Replaced hardcoded `sprites_.characters()` with `sprites_.packById(ai.packId)` in `triggerAttack()`, `castShortcutSlot()`, and `cb.onActorAction`.
     - Added `d > 0.001f` `NaN` guards in `lockedTargetMonsterId_` and `autoBattleEnabled_` auto-approach.
     - Removed duplicate `eventCombatActive_ = false;` in `exitLasielPrologue()`.
- **Modified Files:**
  - `engine_core/src/core/game_app.cpp`
  - `engine_core/tests/native_check.cpp` (added `[3/5]` assertions for Lasiel/Imp Pursuer `faction`/`isHostileTo`, basic attack damage + recovery to `CharState::Idle`, and monster melee attack activity)
  - `PORTING_NOTES.md`
- **Verification Build Results:**
  - **Host x86 `inotia3_native_check`:** `ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!` (`[1/5]`–`[5/5]` incl. Lasiel `faction == 0`, Imp Pursuer `faction == 1`, `isHostileTo`, basic attack damage + `CharState::Idle` recovery, and monster melee attack activity).
  - **RG DS Plus `aarch64`:** Built cleanly (0 errors, 0 warnings) -> `targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` (`3,422,056 B`, `3.3M`).
  - **Android (`arm64-v8a`):** `gradle :app:testDebugUnitTest :app:assembleDebug` -> `BUILD SUCCESSFUL in 49s` (0 errors, 0 warnings) -> `targets/android_phone/app/build/outputs/apk/debug/app-debug.apk` (`5,642,230 B`, now includes both `swapMainPlayer(2, 283)` Lasiel prologue fix and combat hotfixes).

## Hotfix Post-Batch-4B — Lucio Initial Spawn on Map 3 (`EV[6]` / `op=49` `swapMainPlayer`)

- **Status:** **COMPILED & VERIFIED** across host x86 `inotia3_native_check`, RG DS Plus `aarch64`, and Android `arm64-v8a` Debug APK.
- **Device Check (SSH):** `root@192.168.31.185` (`Linux banana 7.2.7-banana aarch64`); confirmed `/roms/ports/inotia3/inotia3_rgds.aarch64` (`3,422,056 B`) running cleanly (`PID 489`) with no crash in `log.txt`.
- **Root Cause (`EV[6]` + `libgame.so` `EVTSYSTEM_Process op=49 @0x87f8a` -> `PLAYER_SetMainPlayer @0x9998c`):**
  - `EV[6]` `[87]` loads Map 3 (Carnia Village, `24×48`), `[90]` `op=41 (0, 0, 16, 37)` places the hero at walkable `(264, 600)`, then `[91]` `op=49 (0, 0)` calls `swapMainPlayer(0, 0)`.
  - Previously `swapMainPlayer(0, 0)` ran `party_[0] = savedMainHero_;` without preserving `party_[0].pos` / `facing`, teleporting Lucio back to Map 10's saved tile `(7, 47)` = `(120, 760)` — which on Map 3 is a **solid wall (`attr=0x8`, blocked)**!
  - Same bug affected `exitLasielPrologue()`, later `op=49 (0, 0)` swaps (Maps 31 & 92), and `op=49 (2, actorId)` swaps to Ameli/Haldeit/Candace (plus duplicate NPC clone in `npcs_`).
- **Fixes Applied:**
  - `engine_core/src/core/game_app.cpp`:
    - `exitLasielPrologue()` and `swapMainPlayer(0, 0)` now preserve `party_[0].pos` / `prevPos` / `cutsceneTarget` / `facing` and snap the camera when `!cameraOverrideActive_`.
    - `swapMainPlayer(2, actorId)` resolves target actor's positioned `pos` / `facing` from `npcs_` / `party_[1..2]` (1:1 `EVTSYSTEM_FindCharacter`) and snaps camera when `!cameraOverrideActive_`.
    - `dedupePartyNpcs()` also removes NPCs matching `party_[0].refId` when `party_[0].refId != 0`.
- **Verification Build Results:**
  - **Host x86 `inotia3_native_check`:** `ALL STRICT CLEANROOM NATIVE CHECKS PASSED (ZERO libgame.so)!` (`[1/5]`–`[5/5]`).
  - **RG DS Plus `aarch64`:** Built cleanly (0 errors, 0 warnings) -> `targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` (`3,422,256 B`, `3.3M`).
  - **Android (`arm64-v8a`):** `gradle :app:testDebugUnitTest :app:assembleDebug` -> `BUILD SUCCESSFUL in 58s` (0 errors, 0 warnings) -> `targets/android_phone/app/build/outputs/apk/debug/app-debug.apk` (`5,643,014 B`).

## Android UI capture — 2026-12-26

- USB ADB on Infinix X6873, com.inotia3.engine 0.2.0-native (1), 2720 x 1224, English, HUD 80%. Local gallery and CSV in `artifacts/android-ui-20261226-1948/galeri/`, with 72 original PNGs across eight categories. The ZIP is alongside the gallery. No build or engine changes.
- Observed Title, ClassSelect, Gameplay, Cutscene, PauseMenu (six tabs), Shop, Mixture and WorldMap. Continue showed S1 Lucio Lv.1, West Carnian Forest, 193 G and S2/S3/AUTO empty before and after. No manual save, delete or transaction.
- Review gallery #33–36 (unresolved skill values), #43 and #45 (quest totals). In `game_app.cpp`, the header counts `quests_.completed` while the tab counts `completedJournalIds()`.
- UNVERIFIED examples include GameOver, Storage, filled reserves, branching choices, destructive confirmations, other screen sizes and original libgame.so parity. This review covers only the installed Android build.

## Android UI prototype — Package A (2026-12-26)

- Local-only design review in `artifacts/carnia-android/review.html` and `index.html`, portable archive `artifacts/Carnia-Paket-A.zip`. HTML/CSS/JS with isolated in-memory fixtures. 72 source captures and 9 additional scenarios, including the Unified Menu and a shortcut cooldown pause simulation.
- Brave headless verified 405 layout samples across five landscape sizes and 31 interaction checks. See `qa/layout.json`, `qa/flows.json`, `qa/coverage.csv`, and `qa/sprites.csv`. Browser results only.
- Native artwork mapping, exact engine behavior, safe insets, input, graphics recovery, performance, save compatibility and RG DS regression remain UNVERIFIED. No game source changes, native builds, deploys, or device saves in Package A. Awaiting design review before native work.

### Package A pixel UI revision

- Replaced ornate controls with the local 5x8-derived font and pixel-style panels. Inspect #33–36 for all six classes' skill views and #26–28 for equipment comparisons. The 96 summaries follow English MemoryText name order, with rank-scaled figures omitted. MP, cooldown, and equipment values remain prototype fixtures.
- Rebuilt and verified the portable ZIP, 81 browser renders, 405 layout checks and 43 browser checks. No native changes or device operations.

### Package A revision — brown theme and separate pause pages

- Review #73, #83 and #84 for the three separate pause tabs. The full party HUD is #82. System > HUD & Controls offers three basic attack styles. Each active member retains individual demo HP and MP when the leader changes.
- Class selection #05–10 displays all of map 134 and independent sprites. The offline helper in qa/stage.cpp read textures via a temporary Linux engine build using read-only mounts for source and game assets. No native source or APK changes.
- Refreshed Carnia-Paket-A.zip and gallery. Brave passed 420 layout checks and 54 browser checks. Physical Android touch targets remain unverified.

### Package A revision — inventory, compact party and dialogue

- #26–32 share one bag route with equipped gear on the left and inventory on the right. #82 keeps leader vitals above two compact ally buttons. #60 and #64–68 restore anchored, tappable dialogue with portraits where appropriate. #76 covers the choice state.
- Verified 420 layout samples, 64 browser checks and the rebuilt archive. Conversation backdrops and anchors are landscape fixtures. No native changes or device operations.

### Package A revision — member selection

- Open #85 for Irene’s armor and #86 for her skills, or load S1 for three demo party members. The gear and training screens share a portrait picker. Party shortcuts open the selected member directly. The leader remains unchanged until Make leader is pressed.
- The bag is shared. Equipment, attributes, HP/MP, skill ranks, SP, pages, bindings and timers belong to individual demo members and persist in session snapshots. Portraits are static and demo classes and equipment rules require native verification.
- Browser checks passed for 430 landscape samples and 77 interaction checks. Portable ZIP rebuilt and verified. No native or device changes.

### Package B - native Android touch UI, pre-compile handoff

- AndroidEngine opts into phone UI. Physical gamepad and RG DS retain the six-tab controls. Android pauses simulation time and keeps menu debounce and messages on UI time.
- phone_pause.inl shares view and touch geometry for Character, Adventure and System. Gear and Skills share the inspected party member. Inspecting a member leaves the leader unchanged. Explicit Set Lead still swaps the active shortcut bar. Assigning a companion skill edits Entity::storedShortcuts. No save layout changes. The attack icon choice is per session.
- Native item comparison uses equippedItems, itemComputedStats, canEquipItem and the same dual-wield target as useOrEquipBagIndexForChar. Skill text, SP rules and costs use the class database. HUD uses actual portrait slices and HP/MP. Class selection fits map 134 separately from world zoom. Dialogue bubbles unchanged.
- Added native_check touch coverage for paused cooldown, companion selection, B1 binding isolation and Back. Pre-compile only. UNVERIFIED on device and against original libgame.so for new UI transitions, skill wording, edge case equipment and gameplay frame time. Android application ID com.inotia3.engine, Infinix X6873 connected. Do not clear or uninstall.

### Package B - Android verification completed

- User approved native and debug builds, device testing, then reinstallation after removing the old app. The prior install used a different temporary debug certificate. Rebuilt with persistent Docker volume inotia3-debug-signing mounted at /root/.android. Keep this volume for future updates. Build command above updated. Subsequent adb install -r succeeded on Infinix X6873.
- Restored the two pre-update save files, checked both byte-for-byte, and restored 464 local game resources. Loaded S1, Lucio, Rogue Lv.1, West Carnian Forest. No slot was manually saved or deleted by the test. Before-update backup and device screenshots are local in artifacts/carnia-android/native-b. The UI ZIP contains screenshots only.
- English phone copy in phone_skill_text.hpp uses the reviewed descriptions for all 96 matching atlas slots and names. Other entries use database text. Updated the Party touch hint. Native checks passed with both gear swaps and B1 isolation on a second member, pause/back and all 96 English skill mappings. Gradle testDebugUnitTest and assembleDebug passed. Fresh launch, role picker, HUD, pause sections, gear, comparison, healing potion, active and passive descriptions and shortcut pages inspected on device.
- Remaining checks: S1 has one party member, so no on-device companion HUD or three-member test. No RG DS hardware run, cutscene replay, frame timing benchmark or full parity claim against libgame.so. Attack icon selection resets on app restart.

### Android follow-up - Ameli and pause scale

- Reproduced the empty-name Lv.1 Barbarian in Carnia. S1 predates recruitment. Made an in-game checkpoint in the verified empty S2 and copied both slots to local ignored artifacts/carnia-android/ameli-check before update.
- game_app.cpp/.hpp now initializes the join destination directly. Previous temporary slot restoration overwrote the same output references. event_vm.cpp/.hpp checks logged joins and departures (18 and 32). Load repair applies only to the pristine first anonymous ally with unambiguous Ameli (39) evidence and no conflicting reserve or absent member. No format change.
- Centered Android pause at 0.75 using platform_ifaces.hpp and android_render2d.hpp. Touch uses the inverse transform. phone_pause.inl leaves the dimmer at full screen. Added native_check tests for recovery and scaled targets. Pre-compile, device appearance and recovery still UNVERIFIED.

### Android follow-up - Ameli verification complete

- Updated Infinix X6873 via adb install -r without uninstalling. First pass restored the actor during load but showed a blank Barbarian in Continue. GameApp::readSlotState now resolves eligible old records in memory before both Continue and loading. NativeSave::summarize reads the resolved state. Disk format and serialization unchanged.
- Native checks passed with the original S2 checkpoint copy and the synthetic regression. Verified that listing does not change files, and that the repaired actor survives a save/load cycle in the isolated test directory. Android debug build and unit test task passed.
- Final device run showed S2 Ameli Lv.2 Priest in Carnia (248 G), correct HUD and sprite, gear, portrait switching with Lucio and Prayer of Light / 1 SP. Centered 75 percent touch menu, navigation and Android Back checked. S1 and S2, both native and legacy saves, were byte-identical to the local backups after verification. Device screenshots under artifacts/carnia-android/ameli-check/*-final.png. Left S2 paused. New-game recruitment cutscene was not replayed on device.

### Android performance audit - before build

- Infinix X6873, 60 Hz Giant Forest, SurfaceFlinger BLAST layer, three short samples per condition. Idle 31.7 fps (22/163 intervals over 40 ms), walking 28.4 fps (33/144 intervals over 40 ms), p95 50 ms for both. Intervals stored in artifacts/carnia-android/perf. No device security settings changed.
- Android ordered vertex submissions in gpu_2d_renderer, preserving blend, scissor and texture lifetime. android_render2d keeps fractional source coordinates. GameGLSurfaceView and android_engine avoid the previous per-pointer full HUD snapshots. GameApp scopes HUD data. Removed Android RUN control, boost and B hold path. Preserved normal speed, skill buffs and RG DS controls.
- Audit found stale queued operations on background, walk animation reset during auto-pursuit, and a missing near-zero divisor guard for locked targets. Fixed in android_engine and game_app. Added scoped HUD checks. No save or asset layout change. git diff --check passed. UNVERIFIED until build and on-device retest. GL profiling via simpleperf unavailable.

### Android performance audit - follow-up review

- First install retained S1 to S3 and reached 60 fps during both short Giant Forest runs. SYS still selected S1 after Continue loaded S3. Synchronize the phone save cursor only after a successful load. No writes on selection or format changes.
- The Android stick had a second, square threshold. Use the existing axial threshold radially on phone, keeping RG DS axial checks. Reject touch, key and analog events delivered while native pause is active. Regression checks cover slow turns, drift and isolated S3 selection on successful vs failed loads. Follow-up build and device verification pending.

### Android performance audit - verification complete

- Native suite passed twice with slow-turn and save target regressions, including one run with a copy of the Carnia S2. Gradle testDebugUnitTest and assembleDebug succeeded. Updated the Infinix X6873 over ADB with install -r and the existing signing key. No uninstall. Continue S3 now selects S3 in SYS without a manual selection. Verified RUN absent, Lucio Lv.3 and Ameli in Giant Forest. Checked gear, skills, pause, map and quest panels during the first pass.
- Final SurfaceFlinger samples at 60 Hz, 3 trials per condition. Idle 60.1 fps, p95 16.8 ms, 0/311 over 40 ms. Walking 60.1 fps, p95 16.8 ms, 0/313 over 40 ms, max 17.1 ms. Combined patch results only, no isolated GPU attribution or long-session benchmark. Raw timings, screenshots and AUDIT.md stored locally in artifacts/carnia-android/perf.
- S3 was empty before the approved in-game checkpoint. After both updates all six native and legacy files matched the pre-install backup byte for byte. Left S3 paused. No RG DS hardware tests. Remaining risks include quick quest journal truncation after 8 visible quests and async startup finishing after Activity pause. Neither was reproduced in S3.

### Android motion and bronze UI - pre-build review

- Traced Android camera snap to logical pixels at 711 x 320 followed by scaling to 2720 x 1224. Updated engine_types, world_map, game_app, android_engine and gpu_2d_renderer to snap to the output raster, stabilize ground extents and request precise UVs if supported. Direct map focus and shake remain intact. No collision, game speed or actor timing changes.
- phone_pause.inl and carnia_glyphs.hpp add original pixel icons and a sunset vignette. android_hud and gpu_ui_assets add baked bronze bezels, inset bars and matching controls. SaveSlotSummary now reports the actual leader portrait to SYS. No changes to disk serialization. Native checks include 60 one-pixel steps at three display sizes. git diff --check clean. No new libgame.so validation or RG DS hardware run. Phone verification pending protection of unsaved progress.

### Android motion - frame timing review

- Initial bronze APK passed native checks twice and installed over the prior app after user opted to discard the unsaved session. S3, 253 G, Giant Forest. HUD, three pause sections, inventory, skills and SYS inspected. Presentation 59.9 fps while walking, p95 16.9 ms and max 33.5 ms. Slow pan reached single physical pixel steps. A short full-stick pan still varied from 6 to 9 pixels per frame.
- frame_clock.hpp and android_engine now smooth short callback interval variation with a bounded phase error. Reset on lifecycle resume and long stalls. No delayed inputs, changed movement speeds or fixed refresh assumption. Darkened selected phone menu cells and shadowed gear labels for legibility. Rebuild and fresh pan verification pending.

- Motion retest at 60.0 fps showed one 11 / 4 px displacement pair despite even presentation. Reviewed frame_clock.hpp. The initial 25 ms cutoff and 3 ms limit could pass through alternating late and early callbacks. Extended timing window to eight intervals with correction bounded to 0.75 mean interval or 12 ms, whichever is smaller. Added a local late-early pair test. No asset, collision or gameplay input changes. Final validation pending.

### Android motion and bronze UI - device validation

- User chose to discard the unsaved 257 G session and continue from the existing S3, Lucio Lv.3, Giant Forest, 253 G. Infinix X6873 updated in place. Final native and legacy files for S1, S2 and S3 matched the pre-install backup byte-for-byte. Left in pause with Ameli previewed.
- Native checks twice, Android unit test task, debug APK and synthetic frame clock checks passed. Three native raster cases (1280 x 720, 2560 x 1080, 2720 x 1224). Phone at 60 Hz only. On final build, three walking samples total 300 intervals, 60.0 fps, median 16.7, p95 16.8, max 17.1 ms. In separate full-stick recordings, estimated horizontal background shifts by matching luminance samples in two regions. Initial bronze rightward pan varied 6-9 px, intermediate 4-11 px, final first step 5 px and next 14 steps 7-8 px. Excludes stationary camera at map bounds and pause overlay. Short uncontrolled samples, no guarantee of jitter-free behavior on other maps or during long play. Previous 9-step/s walking pose cadence preserved.
- Confirmed actual Android rendering of S3 HUD, pause, inventory and equipment, character switch and Ameli skill details. Earlier bronze run also checked Adventure, System and S2 portrait. Evidence stored locally under artifacts/carnia-android/bronze (*-release.png, walk-release.json, pan-release.json). No RG DS device run.

### Android target refresh, map margins and touch controls - pre-build

- Infinix display reports modes 60, 90, 120 and 144 Hz at 1224 x 2720. Request a same-resolution game window and Surface rate, switch between 60 / 120 targets from Settings, remember preference, report measured render callback rate. No device setting changes. Android manifest, GameGLSurfaceView, NativeEngine, jni_bridge, android_engine, GameApp and phone menus.
- WorldMap uses configured view height on Android. Extend static base tile colors into shaded non-playable margins as needed before feature and shadow passes. Render still uses original collision, spawn and portal data. RG DS retains previous fit. Phone widgets in phone_widgets.inl, phone_pause.inl, game_app and android_hud share raised bronze styling, title and confirmation screens. Added native tests for system touch actions and centered narrow camera.
- Current S2 and S3 are both Lucio Lv.3, Giant Forest, 256 G. New backups in ignored artifacts/carnia-android/meridian/saves. git diff --check passed. No new original binary parity claims. Device frame rate, visual checks and build pending.
- Device pre-final pass confirmed SurfaceFlinger at 120 Hz. Preview of map 150 revealed mirrored wall islands outside dark rooms. Added perimeter darkness check during ground baking only. Enlarged labels on large buttons and widened confirmation panel. No change to map files, event logic, slot format or RG DS input. Awaiting revalidation.

### Android refresh, map edges and touch controls - validation on Infinix X6873

- Native checks passed twice on final build. Gradle testDebugUnitTest and assembleDebug successful. Installed via adb install -r, left S3 paused with target 120. Compared native_slot1..3 and save0..2 with fresh pre-install copies after testing, all six identical.
- SurfaceFlinger SurfaceView BLAST present times, S3 Giant Forest at 2720 x 1224, five short samples per condition. Walking input 517 intervals, idle input 503 intervals. Both 120.1 fps average, 8.3 ms median, 8.5 ms p95, 8.9 ms maximum. Counts include input command overhead. Short run only, no long-session thermal or all-map frame guarantee. Tested target toggle 120 to 60 and back on first APK. Final Settings showed 120 rendering.
- Headless camera scan on 711 x 320 logical viewport, IDs 0 through 299, 221 loaded from loose assets and pack, all had view height 248. Horizontal padding required on 121, vertical on zero. Visually compared original fit vs padded render for Ruined Village (10) and indoor map 150. Corrected stray mirrored walls on dark room boundaries. Extensions are visual and can repeat outdoor textures. No RG DS hardware test.
- Phone screenshots and frame samples under artifacts/carnia-android/meridian. Checked title, class selector, Continue, System, Settings, Save / Load, Return to title cancel and confirm, pause, HUD and inventory. Did not exercise every clickable state or write saves.

### SYS, checkpoint saves and terrain continuity - pre-build

- USB evidence from Sacred Tree Ground (map 1) shows repeated dark grass beyond the tree line. Backed up six current files under artifacts/carnia-android/grove/saves. S3 Lucio Lv.4, 262 G. Android viewport remains 248 world pixels high, fractional nearest sampling and physical pixel snapping retained.
- Android HUD and engine, GameApp and phone_pause.inl move touch system navigation to SYS. WorldMap extends the cached terrain from matching base tile sequences and local tree sprites, with extra room for decoration and shadow passes. No collision, map files, or event coordinates changed. Visual approximation outside the map, no binary parity claim.
- Quest reward and boss death hooks schedule a safe gameplay checkpoint on Android, bound to loaded manual slot or first manual save, independent of browsing. Keep original suspend behavior on handheld. Hide empty AUTO, retain recovery access to existing data. Added isolated native checks. Build, raster and device checks pending.
- First tests passed. User approved saving current Lv.4 session to S3. Confirmed Saved Slot 3, backed up after-save separately. Tightened tree spacing rules and used observed tile ranges 507-573 to assemble missing roof columns on maps 10 and 68. Pending final visual check.
- Infinix S3 pass verified forest, SYS return flows, settings and slot browsing. Isolated local copy completed quest 7 via event callback and saved after a simulated boss battle through tick. Final review raises save card height, labels Auto-fight explicitly, removes unreachable SYS quest overlay and avoids dry trees on reconstructed roofs.

### SYS and grove - final device and local checks

- Final Android debug build and unit test task passed, native checks passed twice. Used adb install -r after the second approved manual S3 save. Reloaded Lucio Lv.4, 262 G, Sacred Tree Ground southern path. Verified final SYS card spacing, attack selector and returned to the field with ATK restored. All six save files were byte-identical to the latest pre-update backup under artifacts/carnia-android/grove/latest-s3. Earlier snapshots remain separate.
- On the preceding device pass checked settings, hardware back to SYS, cancel return, help, pause and adventure. Browsing S1 kept S3 as auto-save destination. No real quest or boss was completed on the device. In a disposable copy of Lv.4 S3 only, fired the quest 7 event callback and simulated boss defeat through the game tick, verified delayed writes and S3 reload. No AUTO or S1 created. Ordinary kills, deleting the target and interrupted dialogs covered in native checks.
- Visual checks include USB captures of Sacred Tree Ground and local raster previews of village maps 10 and 68, forest, indoor and cave samples. Not all maps inspected. Additional scenery is non-playable. Infinix scale remains fractional nearest-neighbor with physical pixel snapping. No integer scaling option added.

### Android menu, local map and integer scaling - pre-build

- USB capture shows black bands and a vertical seam outside Carnian Inn. User approved a textured brown stone foundation with wall shadows, fullscreen 5x default plus 4x in Settings, S3 save at safe time and in-place device update. Prior six files backed up under artifacts/carnia-android/brass/saves.
- Phone widgets, pause, GameApp and AndroidHud add padding, pixel glyphs, map labels, exits, NPCs, quest pins and touch actions. Marker data updated at most twice a second in normal gameplay. WorldMap and AndroidRender2D apply integer world scaling independently of menu scaling. Android engine, JNI and Kotlin pass and persist the choice. Exterior flood and chamfer shading run at texture bake. No edits to authored collision, triggers or save formats. Native test coverage for scale switch and physical dimensions. Exact legacy parity of new visuals is not claimed. Pending device and build tests.
- First native audit caught diverging marker sets between Full and Map after adding ordinary NPCs. Unified mobile marker generation, kept original regression check. S3 manually saved at Carnian Inn 305 G with backup in brass/inn-s3.
- Infinix 4x and 5x confirmed via RGB transition sampling at three physical regions in both axes. Map tap, list selection, pin, unpin and World map worked. Final pass adjusts World map footer, dimming behind reserve and quest details, and skill binding typography.
- Final verification passed native checks with and without fixture data, Gradle testDebugUnitTest and assembleDebug. Updated Infinix X6873 in place without uninstall. Reopened S3 at Carnian Inn, confirmed persisted 4x and restored 5x and Sword. Three regions per 2720x1224 capture aligned to 4 and 5 physical pixels on both axes. Tested local pin, World map close, Reserve and quest detail. All six save files remained byte-identical to brass/inn-s3. Device evidence in artifacts/carnia-android/brass/*-final.png. Other devices and maps remain unverified.

### Forest seam, mob defeat and Android thumbstick
- Pre-build review. Infinix USB captures brass/edge-now and grove-check show the sides of Sacred Tree Ground. Inspected m1.dat.jpg (20x36 tiles) and MAP_LoadLayer placement logic. world_map.cpp uses terrain sampled beneath local trees, staggered clearings and contact shadows at bake time with stable world-based seed. Only padded margins receive additional scenery.
- entity.hpp, game_app.hpp and game_app.cpp use the original cached sprite with timed fragment fade, separated from kill rewards and respawn. Skip quest NPC conversion. android_hud.cpp and gpu_ui_assets.cpp/.hpp use two atlas quads for the pixel stick sharing the existing attack bezel and skill socket. No save schema, AI, collision or input changes. UNVERIFIED against legacy libgame.so as the visuals and timing are custom. Whitespace checks clean. Pending build and device checks.
- First build and native checks passed. S3 saved at Sacred Tree Ground, Lucio Lv.4, 310 G, backup in amber/saved-s3. In-place install and load succeeded. All six files match. Isolated local copy with Deep Forest Wolf passed hit, death, hide bars, reward revision and expiry checks. Southern 4x/5x review found a short, straight end to the first cliff strip. Follow-up pre-build review only changes the forest boundary to world-anchored pixel dithering and removes unused kBorder from android_hud.cpp. No gameplay code changed by the follow-up. Legacy effect timing remains UNVERIFIED.
- Final build and testDebugUnitTest passed, native suite passed, isolated render checks included 15ms samples of the wolf defeat and both southern grove zooms. APNG preview in artifacts/carnia-android/amber/wolf-defeat.png. Reinstalled in place and reopened S3 on Infinix. All six save files verified byte-identical to amber/saved-s3. Untested on-device combat and remaining maps, no claims of full visual parity.
