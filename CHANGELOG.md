# Android 0.1.1 — Bug fixes

**ARM64 · Android 7.0+ · OpenGL ES 2.0**

Download **Inotia3-Android-0.1.1-arm64-v8a.apk** and the matching **.sha256** file. New players need their own original game APK or resource ZIP. Choose **IMPORT APK / ZIP** on first launch.

## What changed

- **Quests** — Completed quests stay visible when you reopen the journal. The header matches the list. Tap **Track** to turn on directions and **Untrack** to hide them.
- **Menus** — Headers, tabs and footer buttons fit inside the pause frame. Updated colors distinguish buttons from labels. Quest details block taps on the menu behind them.
- **Combat** — The sword attacks nearby enemies. Use **ACT** to interact with people and objects. Targeted skills check for a valid enemy before casting. Review skill changes before spending SP.
- **Party and story** — Companions look for free space after loading or traveling. Defeated allies stop acting. Ambient enemies and persistent buff effects stay hidden during cutscenes.
- **Inventory** — Item details show buff effects and durations. Choose eligible equipment for fortification from the bag.
- **Maps** — Widescreen edges now include cliff and snow detail. Fixed the duplicate house at the west edge of Frost Wind Village at 4×.

## Updating from 0.1.0-beta

Save manually in **SYS** first. This release uses the same package (`com.inotia3.engine`) and project testing certificate, with version code **3**. Install over the existing app. If Android reports a signature conflict, keep the existing installation and its data while you check the [upgrade guide](https://github.com/JRMIA15/Inotia-3-Remake/blob/android-v0.1.1/targets/android_phone/README.md#updating-and-saving). Uninstalling or clearing app storage can erase your saves.

## Known limits

- Native tests checked ground rendering and camera bounds on 221 maps at 4× and 5×. Device checks used a development build on an Infinix X6873. Other maps may still show repeated scenery in extended margins.
- Some scripted quests lack a known destination. The [skill audit](https://github.com/JRMIA15/Inotia-3-Remake/blob/android-v0.1.1/docs/android-skill-audit.md) lists remaining gaps in passive effects.

**APK SHA-256** `ddc92350844575d0b19349e5e4db073efed252d7f581a511eb53e69eb84e689f`

---

# Android Beta 0.1

**0.1.0-beta** · `android-v0.1.0-beta` · ARM64 · Android 7.0+ · OpenGL ES 2.0

First Android prerelease of the native engine. Download **Inotia3-Android-0.1.0-beta-arm64-v8a.apk** and its **.sha256** file. On first launch, select **IMPORT APK / ZIP** and supply your own original game data.

**APK SHA-256** `87106d6622242e0b783f6d006f0b12da3c54b35b3bc4fddfa7136208561ff456`

## Highlights

- The brown pixel-art HUD pairs a floating thumbstick with attack and skill buttons. Compact party indicators show HP and MP.
- MENU pauses play. Inspect items, equipment and skills for different party members. SYS groups save management, control options and Settings.
- The minimap opens a local map with exits, NPCs, quest markers and a pin you can clear by tapping it again.
- Choose 4× or 5× integer world scaling while keeping the HUD at its own size. The default is 5×. Display options include 60 and 120 FPS targets.
- Small maps extend into shaded stone or forest terrain. Defeated enemies briefly break into fading pixels.
- Continue and load handle affected older Ameli checkpoints. Quest and boss checkpoints write to the active manual slot once gameplay is safe.

## Before updating

Save manually and keep a backup if available. Package `com.inotia3.engine` uses version code **2**, following development builds marked `0.2.0-native` with code 1. This private beta uses the project testing certificate. Install in place only over builds signed with the same key. If Android reports a signature conflict, preserve the existing installation and saves.

## Known limits

- Hardware checks used development builds on one Infinix X6873 at 2720 × 1224. The packaged release build has separate build, unit and signature checks.
- Frame rate depends on the display, device load and thermal conditions. Added map margins are scenery. Some edges may repeat or show seams.
- The mob effect was checked locally with Deep Forest Wolf. Device combat, all boss effects and every quest route remain unverified.
- Automatic checkpoints can overwrite the bound slot. Save manually before leaving the app.

[Android guide](https://github.com/JRMIA15/Inotia-3-Remake/blob/android-v0.1.0-beta/targets/android_phone/README.md) · [Porting notes](https://github.com/JRMIA15/Inotia-3-Remake/blob/android-v0.1.0-beta/PORTING_NOTES.md)
