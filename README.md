# Inotia 3 Remake

A C++17 engine for *Inotia 3: Children of Carnia* with a landscape Android client and a dual-screen Anbernic RG DS Plus port. You supply the game data from your own copy. The engine runs without the original `libgame.so`.

**[Android Beta 0.1](https://github.com/JRMIA15/Inotia-3-Remake/releases/tag/android-v0.1.0-beta)** · [Setup and controls](targets/android_phone/README.md) · [Changelog](CHANGELOG.md) · [Porting notes](PORTING_NOTES.md)

## Start on Android

1. Use a 64-bit ARM device running Android 7.0 or later with OpenGL ES 2.0.
2. Download `Inotia3-Android-0.1.0-beta-arm64-v8a.apk` and its SHA-256 file from the prerelease. [Verify the download](targets/android_phone/README.md#verify-the-download) and install the APK.
3. Open **Inotia 3 Native**, tap **IMPORT APK / ZIP** and select your original game APK or a ZIP containing the complete `game_res/` directory.
4. Start a game and make a manual save in **SYS**. Completing quests and defeating bosses can then update that slot automatically.

**Updating an existing install?** Save your progress first. Install over the existing app with a matching signing certificate. Uninstalling or clearing app storage can erase local saves and imported files. See the [upgrade guide](targets/android_phone/README.md#updating-and-saving) if Android rejects the installation.

## Playing on a phone

| Control | What you can do |
| --- | --- |
| MENU | Pause, switch party members, compare gear and read skill descriptions. |
| SYS | Manage saves, change HUD opacity, choose an attack icon and open Settings. |
| Minimap | Inspect exits, NPCs and quest markers. Tap a location to pin it. |
| Settings | Choose 4× for a wider view or 5× for larger sprites. Select a 60 or 120 FPS target. |

Testing focused on an Infinix X6873. See [known limits](CHANGELOG.md#known-limits) before relying on a save.

## Build and test

- **Android** — [Build with Docker or Gradle](targets/android_phone/README.md#build-from-source).
- **Anbernic RG DS Plus** — [BananaOS build and deployment](targets/rgds_plus/portmaster/BUILD_BANANAOS.md). The Android prerelease contains no handheld binary.
- **Host checks** — Use a C++17 toolchain, CMake, zlib and a local game resource directory.

```sh
cmake -S engine_core -B build_native_check -DCMAKE_BUILD_TYPE=Release -DBUILD_NATIVE_CHECK=ON
cmake --build build_native_check --target inotia3_native_check
./build_native_check/inotia3_native_check /path/to/game_res
```

## Project guide

| Path | Contents |
| --- | --- |
| [engine_core/src](engine_core/src) | Asset decoding, world rendering, collision, combat, story events, quests and save handling. |
| [engine_core/tests](engine_core/tests) | Native regression checks with local game data. |
| [targets/android_phone](targets/android_phone) | Kotlin importer, lifecycle, audio, JNI, GLES renderer and touch HUD. |
| [targets/rgds_plus](targets/rgds_plus) | SDL2 and Linux display, input and audio support for BananaOS. |
| [DESIGN.md](DESIGN.md) | Android layout and pixel-art conventions. |
| [PORTING_NOTES.md](PORTING_NOTES.md) | Current validation scope, implementation history and unverified behavior. |

Keep extracted game data, original APKs, game libraries, signing keys and player saves out of Git and release uploads. Only import archives you trust and have permission to use.
