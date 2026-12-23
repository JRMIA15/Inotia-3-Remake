# Build & Deploy Guide — Anbernic RG DS Plus (BananaOS 0.8.1 / PortMaster)

The **`inotia3_rgds.aarch64`** binary is a cleanroom C++17 native build (zero runtime dependency on `libgame.so`), cross-compiled via Docker (`debian:bookworm-slim` + `g++-aarch64-linux-gnu`) with `-mcpu=cortex-a55 -flto=auto` tuned for the RK3566 SoC.

---

## 1. Build `inotia3_rgds.aarch64` via Docker

From the repository root (`d:\Inotia 3`):

```powershell
docker build -f "targets/rgds_plus/Dockerfile.aarch64" -t inotia3-aarch64 "targets/rgds_plus"
docker run --rm -v "d:/Inotia 3:/work" inotia3-aarch64 bash -c "cmake -S /work/engine_core -B /work/targets/rgds_plus/build_x86 -DCMAKE_BUILD_TYPE=Release -DBUILD_NATIVE_CHECK=ON && cmake --build /work/targets/rgds_plus/build_x86 -j4 --target inotia3_native_check && /work/targets/rgds_plus/build_x86/inotia3_native_check /work/targets/rgds_plus/dist_bananaos/ports/inotia3/game_res && cmake -S /work/targets/rgds_plus -B /work/targets/rgds_plus/build_aarch64 -DCMAKE_TOOLCHAIN_FILE=/work/targets/rgds_plus/cmake/toolchain-aarch64.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build /work/targets/rgds_plus/build_aarch64 -j4 --target inotia3_rgds && cp -f /work/targets/rgds_plus/build_aarch64/inotia3_rgds /work/targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64"
```

Compiled binary output:
`targets/rgds_plus/build_aarch64/inotia3_rgds` (copied to `targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64`).

*(Depends only on `libSDL2-2.0.so.0`, `libSDL2_mixer-2.0.so.0`, and `libc.so.6` — `libstdc++`, `libgcc`, and `libz` are statically linked.)*

---

## 2. Deploy to BananaOS SD Card (PortMaster)

Copy the launcher, compiled binary, and your **own legally obtained** *Inotia 3* Android APK resource files into the PortMaster `ports/` directory (`/roms/ports/` or `/userdata/roms/ports/`):

```text
ports/
├── Inotia3.sh                      <-- Unix LF (\n)
└── inotia3/
    ├── port.json
    ├── inotia3_rgds.aarch64        <-- Compiled AArch64 ELF binary
    └── game_res/                   <-- User-supplied unpacked APK resource files
```

Make sure the launcher and binary are executable if copied over SSH/SFTP:
```sh
chmod +x /roms/ports/Inotia3.sh /roms/ports/inotia3/inotia3_rgds.aarch64
```

---

## 3. RG DS Plus Controls

### Exploration / Field
- **D-Pad / Left Analog:** Move character
- **A:** Basic attack / interact
- **B:** Back / cancel non-story NPC chat / dismiss popup
- **X / Y / R2:** Cast bound Shortcut Slots (`Slot 1–6`)
- **R1:** Toggle Shortcut Page (`Page A` ↔ `Page B`)
- **L2:** Cycle active party member
- **SELECT:** Toggle Auto-Battle
- **START:** Open Pause Menu
- **START + SELECT:** Exit to PortMaster

### Menus, Popups & Cutscenes (Top Screen Hover Cursor)
- **D-Pad / Left Analog:** Move 1st-screen hover cursor (`getTopCursorOverlay`) across buttons, tabs, slots, and choices
- **A:** Confirm / click hovered button / advance dialog (never auto-locks onto `SKIP`)
- **B:** Back / cancel non-story NPC chat (ignored during main-story cutscenes)
- **L1 / R1 (in Pause Menu):** Switch Pause tabs (`Status` – `System`)

### Bottom Touchscreen (`1024×768`)
- **Command Deck:** Clean minimap (no tap-to-move) + `Zoom` Map Panel, Party Cards (`Lv`, HP/MP/EXP, tap to switch leader), Active Buffs with timers only, 3×2 Skill/Item slots with live item counts & cooldowns, `Page A/B`, `Bind Keys`, `Quests`, `Save State`, and `Upscale` (Display pixel scaling).
- **Pause Deck:** Two-way synced 6 tabs (`Status`, `Equip`, `Skill` with party switcher, `Party`, `Quest`, `System` with Display scaling, Speed, Language EN/FR, Swap Screens, Help Guide, and 4 Quick Save slots).
- **Cutscene Deck:** `Next Dialog`, `Skip Cutscene`, `Speed`, and `Save State`.
