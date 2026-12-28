# Inotia 3 Native for Android

[Android 0.1.1 downloads](https://github.com/JRMIA15/Inotia-3-Remake/releases/tag/android-v0.1.1) · [Changes and limits](../../CHANGELOG.md) · [Engine notes](../../PORTING_NOTES.md)

| Requirement | Value |
| --- | --- |
| CPU and graphics | ARM64 Android userspace (`arm64-v8a`), OpenGL ES 2.0 |
| OS | Android 7.0 (API 24) or later |
| App | `com.inotia3.engine`, landscape, version `0.1.1` (3) |
| Game data | Your own original Inotia 3 APK or resource ZIP |

## Verify the download

Download the APK and its matching `.sha256` file into one folder. On Linux, run the following from that folder.

```sh
sha256sum -c Inotia3-Android-0.1.1-arm64-v8a.apk.sha256
```

On Windows, compare the hash printed by PowerShell with the first field of the checksum file.

```powershell
Get-FileHash -Algorithm SHA256 .\Inotia3-Android-0.1.1-arm64-v8a.apk
Get-Content .\Inotia3-Android-0.1.1-arm64-v8a.apk.sha256
```

The signing certificate SHA-256 fingerprint is `1c101f254fe38aafc7f735f50c36253a3b677b83aa171f90c1c48a79b4de3d1d`. This identifies the signing certificate across updates. The file checksum changes with each APK.

## First launch

Install the downloaded engine APK and open **Inotia 3**. Tap **IMPORT APK / ZIP** and select your own game archive. The engine installer itself has no game resources.

The importer accepts files under `assets/common/game_res/`, `assets/game_res/` or `game_res/`. Include the full directory, including `game.dat.jpg`. The original native library is optional. If the importer reports a missing file, check the archive layout and use **RETRY IMPORT**. **SYS → Reload assets** opens the import flow again.

## Updating and saving

- Save from **SYS** before updating. An in-place installation requires the same package and matching certificate. Do not uninstall or clear storage to resolve a signature error if you need your progress.
- A fresh game needs its first manual save. Loading S1, S2 or S3 binds future checkpoints to that slot. Browsing other slots or saving a copy in another slot keeps the current binding. Load the copy to continue there.
- Quest rewards and boss victories queue a checkpoint. The game waits for a safe return to gameplay. Watch for the **Auto-saved** message. Ordinary kills do not trigger a save.
- Saves and imported assets live in private app storage. Android backup is disabled. This release uses the existing development signing identity to preserve update compatibility with the matching test build. The release APK disables debugging, so tools that rely on `adb run-as` may no longer have access after upgrading.

## Touch controls

Drag the floating stick to move. Use the sword to attack and **ACT** to talk, use an object or revive a fallen companion at a grave. On a controller use **A** to attack and **B** to interact in the field. Overlapping controls dim when a character moves behind them.

Skill shortcuts automatically select a visible enemy in range when required. Check the skill page for targeting rules and review stat changes before spending SP. Tap the bonus line in a gear inspection to cycle through options.

Tap the minimap to pin a point or open the world map. Open **MENU** to pause and inspect party members, gear, skills and quests. Open **SYS → Settings** for game speed, frame target, language, sound and pixel scale.

Open an active quest in the journal and tap **Track** to show a mint arrow to the objective or next exit for this session. **Untrack** turns directions off. The green strip marks your choice. Some scripted objectives have no known destination.

In Gear, **Roll** spends one die immediately. Compare the five base stats and their changes before choosing **Apply** or **Cancel**. Cancel keeps your previous stats and the die stays spent.

Open **SYS → Sound** from the title screen or during play. Tap or drag the **Music (BGM)** and **Sound effects (SFX)** sliders independently. SFX includes ambient sounds. Set either slider to 0% to silence it. With a controller, use up/down to select a slider, left/right to adjust it in 5% steps and B to go back. Music continues across areas that share the same track.

The world defaults to 5×. Switch to 4× to see more terrain without resizing the touch controls. Try 60 FPS if the phone cannot sustain the 120 FPS target.

## Build from source

From the repository root with Docker and a POSIX shell, build the provided JDK 17, Gradle 8.7, SDK 34 and NDK 26.3.11579264 environment.

```sh
docker build -f targets/android_phone/Dockerfile.android -t inotia3-android targets/android_phone
docker run --rm -v "$PWD:/work" -v inotia3-gradle-cache:/root/.gradle \
  -w /work/targets/android_phone inotia3-android \
  gradle :app:testReleaseUnitTest :app:assembleRelease --no-daemon
```

With a matching local SDK and Gradle, run the same Gradle tasks in `targets/android_phone`. The output is `app/build/outputs/apk/release/app-release-unsigned.apk`. Use `:app:assembleDebug` for a local development APK. A newly generated debug key will differ from the project certificate.

For distribution, align the unsigned APK with Android Build Tools, sign it using an external keystore and verify the signed result. Keep the signing key and its credentials outside the repository.

```sh
zipalign -f -p 4 app-release-unsigned.apk aligned.apk
apksigner sign --ks "$KEYSTORE" --ks-key-alias "$ALIAS" --out signed.apk aligned.apk
apksigner verify --verbose --print-certs signed.apk
sha256sum signed.apk > signed.apk.sha256
```

Report issues with the device model, Android version, map, steps to reproduce, pixel scale and frame target. Avoid attaching original game archives, keys or personal saves.
