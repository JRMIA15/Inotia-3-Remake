# Android gameplay and controls after Beta 0.1

## Intent and constraints

Restore player control during combat and movement, keep items recoverable on the current map, and make status changes deliberate. Preserve story triggers, authored collision, safe checkpoints, 4x/5x scaling, frame pacing and handheld controls. No release, save migration, data wipe or push is part of this change. Keep the launcher asset local to personal builds under the existing asset policy.

## Approaches

The player chose nearest reachable enemy in any direction within weapon range. Facing-only targeting would miss enemies behind the character. Tap-only targeting would require an extra gesture per enemy. Manual basic attacks must never initiate a chase. Auto-battle retains pursuit.

The remaining choices below are proposals. Use bounded obstacle routing only when direct travel fails to keep the normal movement path cheap. Use a gameplay clock so players see daylight regardless of their local time. Keep existing authored weather and lighting in story scenes.

## Player behavior and acceptance checks

1. Party movement. Test the follower near the 34 px stop threshold at 60 and 120 FPS. Use distinct stop and resume distances, limit the last step and keep walk animation continuous through tiny pauses. Check turns, leader swaps and idle settling. Confirm the jitter cause with a movement trace.
2. Dialogue. Hide ambient monsters, their labels, shadows, lock rings, indicators and attached effects while story dialogue is visible. Preserve scripted actors, including enemy speakers and bosses participating in the scene. Restore presentation on exit, skip or transition without killing, respawning or changing rewards.
3. Time and weather. Offer a switch in Settings. Start in daylight. Propose a 20-minute active-play day with dawn, day, dusk and readable night. Pause the clock in menus and story scenes. Carry phase across map changes in-session. Use rain, clear weather and light mist only on verified outdoor maps. Keep unknown maps, interiors, HUD and text free of new effects. Avoid duplicate atmospheric layers. No combat or drop modifiers.
4. Combat. With Auto-battle off, each tap or held attack may hit the nearest valid enemy within the actual melee or ranged reach and clear line of sight. No sticky pursuit or autonomous attacks after release. Keep NPC interaction priority and intentional attacks on passive enemies in range. Avoid incidental pulls by companions and through obstacles. Holding may continue attacking the current passive enemy. Require a new press to engage another unprovoked passive enemy. Keep boss and event targeting rules intact.
5. Navigation. Route allies, ordinary mobs and auto-chasing heroes around terrain and solid NPCs. Use collision-checked waypoints with bounded replanning, retain leashes and abandon unreachable targets. Never walk through walls or play a walk loop while blocked. Test tree and cliff corners, enclosed targets and returns home.
6. Drop. Confirming a bag drop must place the exact selected stack or quantity on walkable ground before inventory removal commits. Retain item identity, grade, enchantment and options through pickup. Keep quest restrictions. Prevent immediate pickup until the player moves out and returns. Reject safely if no space exists. Protect manual drops from expiry and automatic eviction while on the same map. Ground items are temporary and excluded from saves. Warn before dropping that leaving the map or reloading clears them. Check monster drops separately, including pickup with a full bag.
7. Item use. Trace Dice (811), Dice of Chaos (812), Sealed Dice (813), mercenary books including 839 and 974-979, awakening items, weapon and armor fortification (23 and 24) and related consumables through original data and existing equipment services. Offer valid character or equipment targets, show prerequisites and confirm irreversible changes. Preserve items on rejection or cancellation. Confirm effects before enabling each variant. Report unresolved items explicitly. Test valid and invalid targets and persistence after reload using disposable saves.
8. Audio. Add an in-game mute button in SYS synchronized with the existing Settings audio switch. Remember the choice, silence music, effects and ambience, and restore current map sounds on unmute without altering system volume.
9. Stats. Enlarge touch controls and show a per-member allocation preview. Use minus and plus, remaining points, Apply and Cancel. Only Apply spends points. Back or member change cancels. Prevent overspending and double application.
10. Launcher. Display Inotia 3 with the supplied local game emblem. Keep the application ID and update identity. Do not bundle the original APK or commit imported artwork.

## Validation

Use isolated fixtures and regression tests before device checks. Verify movement and rendering on both scales and frame targets, menu hit regions, scene transitions and item recovery. Record limitations and any unverified original behavior in PORTING_NOTES.md. ADB reconnected during inspection. The Infinix still has the development build with version code 1. Protect the current phone session and saves during any later installation.
