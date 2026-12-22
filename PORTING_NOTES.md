# PORTING_NOTES.md — Inotia 3: Children of Carnia (Anbernic RG DS Plus / BananaOS)

Dokumen handoff teknis untuk menjaga konteks arsitektur, bug yang sudah diperbaiki, optimasi performa, dan quirks hardware **Anbernic RG DS Plus (RK3566 Cortex-A55, Dual 1024×768 DSI, 1 GB RAM, BananaOS / PortMaster)**.

---

## 1. Arsitektur & File Kunci

Runtime berjalan secara **cleanroom HLE (High-Level Emulation)** C++17 + SDL2 yang mengeksekusi langsung `libgame.so` (ARMv5/Thumb Android asli) di atas guest RAM 64 MB (`GUEST_MEM_SIZE = 0x04000000`) tanpa membutuhkan Android ART/Dalvik:

| File | Fungsi Utama |
| :--- | :--- |
| `re_rgds/engine/src/main.cpp` | Entry point, main loop, adaptive timer pacing, controller/touch routing, `MenuCursorHelper` (hover 1st screen), dan `computeBottomHudHash()` |
| `re_rgds/engine/src/hle_runtime.hpp/.cpp` | Boot JNI, scheduler timer (`tickFrame`, `msUntilNextTimer`), event queue, serta save/load state terkompresi (`saveStateToFile` / `loadStateFromFile` format `I3SS` v4) |
| `re_rgds/engine/src/hle_arm_cpu.hpp/.cpp` | Interpreter ARMv5/Thumb + fast bitmap trap dispatch (`codeTrapIdx_` / `codeHookBits_`) |
| `re_rgds/engine/src/hle_gles1.hpp/.cpp` | Software OpenGL ES 1.1 rasterizer (480×320 RGBA32), MVP/texture caching, 1:1 normal & H-flipped sprite fast path |
| `re_rgds/engine/src/hle_native_accel.cpp` | Native C++ accelerator untuk hot-path `libgame.so` (`SPR_Draw`, `SPR_DrawFlip`, `GRP_DrawVLine`, LZMA, CRC32) |
| `re_rgds/engine/src/hle_game_hooks.hpp/.cpp` | Hook gameplay, `PARTY_nSize` (`uint8_t`), Diablo/D-Pad movement, skill shortcut assign (`Page A/B`), serta universal 1st-screen UI snapshot (`Status–System`, `Portrait Tabs 0x15a128`, `Store/Mixture`, `NPCPopup`, `DrawButton` visual bounds) |
| `re_rgds/engine/src/hle_libc.cpp` | VFS aset dari `game_assets.bin` + atomic `.tmp -> rename` persistence untuk `save*.dat` bawaan game |
| `re_rgds/engine/src/dual_screen.hpp/.cpp` | Native Linux DRM/KMS dual-panel (`DSI-1` + `DSI-2`) page-flipper, 1000×720 RPG bezel, direct DRM cursor overlay (`drawCursorOverlayXrgb`), backlight/DPMS wake recovery |
| `re_rgds/engine/src/hud_bottom.hpp/.cpp` | UI layar bawah 1024×768 (`CommandDeck`, `CutsceneDeck`, `MenuDeck`) tanpa mirroring |
| `re_rgds/engine/src/party_system.hpp/.cpp` | Pembaca state live party, HP/MP (cached `CHAR_GetAttr`), cooldown shortcut, dan sinkronisasi `Learned Skills` karakter menu |
| `re_rgds/engine/src/audio_manager.hpp/.cpp` | `SDL2_mixer` BGM streaming + bounded LRU SFX chunk cache (`kMaxCachedChunks = 48`), driver fallback (`pipewire -> pulseaudio -> alsa`), wake/restart recovery |
| `re_rgds/engine/src/input_rgds.hpp/.cpp` | `SDL_GameController` / raw joystick + Linux evdev touchscreen (`BANANA_TOUCH` / `/dev/input/event*`) |
| `re_rgds/engine/CMakeLists.txt` | Konfigurasi build C++17 (`-mcpu=cortex-a55 -flto=auto` saat cross-compile AArch64, static `libstdc++`/`libgcc`/`libz`) |
| `re_rgds/dist_bananaos/ports/Inotia3.sh` | Launcher PortMaster BananaOS (Unix LF) |

---

## 2. Keputusan Teknis & Perubahan Terbaru

### Stabilitas, Save I/O & Memory Management
1. **Atomic Save State (`hle_runtime.cpp`):** `saveStateToFile()` kini menulis ke `<path>.tmp`, melakukan `ofs.flush()` + cek status stream, lalu `std::filesystem::rename()` ke file tujuan. Menghindari korup/kehilangan save slot jika SD card penuh atau device masuk sleep di tengah proses save.
2. **Bounded Audio Chunk Cache (`audio_manager.hpp/.cpp`):** Menambahkan LRU eviction (`kMaxCachedChunks = 48`) untuk `chunkCache_` (`Mix_Chunk*` hasil decode OGG/WAV ke PCM di RAM), lengkap dengan pengecekan channel aktif (`Mix_Playing`) agar chunk yang sedang berbunyi tidak pernah di-free (mencegah dangling pointer / crackling) sekaligus menjaga RAM tetap aman di bawah 1 GB setelah pindah banyak map.
3. **Eliminasi `topSurf_` pada DRM Dual Mode (`dual_screen.cpp`):** Karena top screen sudah di-blit langsung dari framebuffer 480×320 + `drawCursorOverlayXrgb` ke DRM dumb buffer, alokasi `topSurf_` (1024×768×4 = **~3.14 MB RAM**) dan `topRenderer_` di mode `drmDual_` dihapus.
4. **Zero-Alloc Partial Texture Upload (`hle_gles1.hpp/.cpp`):** `glTexSubImage2D` menggunakan buffer `texSubScratch_` yang persisten alih-alih alokasi `std::vector<uint8_t>` setiap update tekstur UI/teks.
5. **1-Byte `PARTY_nSize` & Portrait Tab `+8` Offset (`party_system.cpp`, `hle_game_hooks.cpp`):** Perbaikan pembacaan `PARTY_nSize` (`readU8`), skill sync berdasarkan `PARTY_pChar[PARTY_nMenuIndex]`, Page B (`>= 6`), serta offset `+8` header pada array rect `0x15a128` (portrait tabs) dan `0x159b28` (menu tabs).

### Performa (CPU, DRM/GLES, Audio, Frame Pacing)
1. **Adaptive Timer Pacing & Catch-up Cap (`main.cpp`, `hle_runtime.cpp`):** Main loop tidur adaptif menuju timer tick game berikutnya (`msUntilNextTimer()`), menghilangkan 250 FPS busy-spin saat idle; `tickFrame()` membatasi catch-up max 2 iterasi agar mode Fast-Forward 2x/3x tidak memicu spiral stutter.
2. **DRM Page-Flip `EBUSY` Retry (`dual_screen.cpp`):** `waitPendingFlips()` (6×8 ms) dan retry 1× saat `DRM_IOCTL_MODE_PAGE_FLIP` mengembalikan `EBUSY` mencegah fallback ke `DRM_IOCTL_MODE_SETCRTC` (yang menyebabkan micro-freeze 30–80 ms di Rockchip VOP2).
3. **Direct DRM Hover Overlay & 32-bit Blit (`dual_screen.cpp`):** Kotak fokus hover digambar langsung ke `db.map` tanpa copy 3.14 MB lewat `topSurf_`, dan konversi RGBA→XRGB memakai 32-bit load/pack.
4. **Bottom HUD Change Hash (`main.cpp`):** `computeBottomHudHash()` melewatkan render software SDL2 + memcpy 3.14 MB ke `botSurf_`/DRM jika status HP/MP/minimap/cooldown/toast tidak berubah.
5. **GLES1 Fast Paths (`hle_gles1.cpp`):** Cache `cachedMvp_` (`mvpDirty_`), cache `boundTexPtr_`, dan fast path scanline 1:1 untuk sprite yang ter-flip horizontal (`duFp == -65536`).
6. **Wake Threshold Fix (`main.cpp`):** Menaikkan deteksi wake dari `250 ms` ke `1500 ms` (dan backlight check tiap `4000 ms`) agar save/load tidak memicu DRM DPMS ioctl + audio reset palsu.
7. **Build & Launcher (`CMakeLists.txt`, `Inotia3.sh`):** Cross-compile AArch64 memakai `-mcpu=cortex-a55 -flto=auto`; launcher menulis log langsung (`exec > "$GAMEDIR/log.txt" 2>&1`) tanpa subshell `tee`.

### UI Dual-Screen, HUD & Visual Polish (Carnia Grimoire)
1. **Top-Screen Level & EXP Bar (`dual_screen.hpp/.cpp`, `main.cpp`):** Menampilkan `LV.<N>`, nama hero, EXP progress bar berbingkai perunggu/emas, dan `EXP <pct>% (<cur>/<next>)` di strip bezel bawah layar atas (`1000x720` mode, `y = 746..764`) tanpa menutupi area pandang combat. Di-hash per dumb buffer (`bufHudHash[2]`) sehingga hanya di-render ulang saat Level/EXP berubah.
2. **2nd-Screen Party Level, EXP Bar & Item Counter (`party_system.hpp/.cpp`, `hud_bottom.cpp`):**
   - Setiap Party Card kini menampilkan badge `Lv.<N>`, bar HP, bar MP, dan bar **EXP** berbingkai dengan persentase (`EXP %` / `EXP MAX`).
   - Quick-Slot item (`kind == 2`) di CommandDeck maupun Pause Skill Bar menampilkan badge kuantitas item real-time (`x12`, `x0` merah saat habis + ikon redup, `999+`) yang tetap terbaca di atas overlay cooldown.
   - Pembacaan Level (`pChar + 0x0c`), EXP (`pChar + 0x218`), Next EXP (`pChar + 0x21c`), dan jumlah item (`PLAYER_ShortcutBar + 8`) dibaca langsung dari memori `libgame.so` tanpa polling berlebih.
3. **Static Chrome Cache (`hud_bottom.hpp/.cpp`):** Backdrop grimoire, grain kulit, bingkai luar berornamen emas, dan bingkai panel statis di-cache ke 1 `SDL_Texture` (`bgCacheTex_`, 3.14 MB) per mode dan dibersihkan saat `shutdown()`.
4. **Perbaikan Bug UI & Stutter (`hud_bottom.cpp`, `main.cpp`, `bitmap_text.cpp`):**
   - Menyamakan koordinat hitbox dan render tombol Save/Load/Del (`deckSaveRect`/`deckLoadRect`/`deckDelRect`).
   - Memperbaiki kebocoran `SDL_BLENDMODE_BLEND` di `drawCooldownOverlay()` dan menghapus alpha-blending per-pixel pada bayangan `BitmapText::drawShadowed()`.
   - Memperbaiki `computeBottomHudHash()` agar mencakup `pressedId`, `deleteConfirmSlot`, `critBlinkOn`, `itemCount`, `level`/`exp`, serta mengkuantisasi `camX`/`camY` ke piksel minimap dan melewati hash party/slot saat berada di CutsceneDeck/ConsoleDeck.
   - Memperbaiki teks Bind Mode yang tumpang tindih ke tombol `X Btn`, overflow nama/HP/MP di Party Card, tap pada slot kosong/skill terkunci, dan memanggil `drawSwappedPill()` di CommandDeck.

### Finishing Touch & Release Polish (BananaOS 0.80.0)
1. **Repository Hygiene:** Menghapus folder build/preview/RE sementara (`re_rgds/build_asan/`, `re_rgds/engine/build-aarch64/`, `re_rgds/preview/`, `re_rgds/build_x86/out/`, `re_rgds/unpacked/` 284 file), object file usang `tactical_wheel.cpp.o/.o.d`, memperbarui URL remote `origin` ke `Inotia-3-RG-DS-Plus-Port-Master.git`, dan memverifikasi `Inotia3.sh` berformat Unix LF (`hasCR=False`).
2. **Dead Code Removal & Include Hygiene:** Menghapus `topSurf_`, `DualScreen::blitTopGameFrame()`, `InputState::prevMapPressed`/`nextMapPressed`, parameter `wheelHoveredSlot` di `HudBottom::render()`, parameter `nowMs` di `MenuCursorHelper::renderFocusBox()`, serta `#include <vector>` / `<cstring>` / `<cmath>` yang tidak terpakai.
3. **Loop, I/O & CPU Hardening:**
   - `drmIoctl()` (`dual_screen.cpp`): dibatasi max 64 retry dengan `usleep(1000)` saat `EAGAIN` agar tidak busy-spin saat sleep/DPMS.
   - `pollEvdevTouch()` (`input_rgds.cpp`): dibatasi max 64 event per frame agar touch flood tidak membuat frame hang.
   - `AudioManager::evictChunkCacheIfNeeded()` (`audio_manager.cpp`): memindai kandidat LRU secara terikat (`attempts = chunkLru_.size()`) agar ambience yang sedang loop tidak memblokir eviksi SFX idle.
   - `main.cpp`: menambahkan lantai `SDL_Delay(1u)` saat `frameMs < 4u`, snap animasi `MenuCursorHelper` agar bebas jitter sub-piksel, reset `SDL_BLENDMODE_NONE` di `renderFocusBox()`, `saveBindings()` atomic (`.tmp -> rename`), dan pembatasan `cfg.onLog` ke max 64 baris pada mode rilis (`INOTIA3_DEBUG_LOG=1` untuk log penuh).

### Re-layout 2nd Screen, Menu Upscale, 1-Tap Map & Universal OK Hover
1. **Ergonomic CommandDeck (`hud_bottom.hpp/.cpp`):**
   - Sisi kanan (`x = 448..1000`) kini menjadi area dominan jempol kanan: Party Cards (`Lv`, HP/MP/EXP) di kanan-atas, tombol `Page A/B` di tengah-kanan, dan grid **3x2 Skill/Item** (`176x158` per kartu) di kanan-bawah.
   - Sisi kiri (`x = 24..432`) menampung Minimap, tombol `Map`/`Menu`/`Spd`/`Bind Keys`/`Upscale`, serta tombol khusus **`Save State`** (`408x114`) yang membuka view `SaveStatePanel` penuh (4 slot 2x2 + `Save`/`Load`/`Delete` + `Back`) tanpa membocorkan input ke gameplay.
2. **Menu Upscale Fokus Pixel (`dual_screen.hpp/.cpp`, `hud_bottom.hpp/.cpp`, `main.cpp`):**
   - Panel `UpscalePanel` kini berfokus pada **Graphics / Pixel Scaling (Top Screen)** dengan tata letak grid 2x2 yang proporsional (`Crisp Fit 1000x720`, `Integer 2x 960x640`, `Smooth Fit 1000x720`, `Full Screen 1024x768`) dan disimpan atomik ke `saves/display.cfg` (`GFX=`). Opsi *Text & Font Scaling* dihapus agar seluruh teks game & HUD terkunci tajam pada ukuran native **1.0x**.
3. **1-Tap Map, Hover Alignment & Pixel Text Polish (`hle_game_hooks.cpp`, `dual_screen.cpp`, `hud_bottom.cpp`, `hle_jni.cpp`, `bitmap_text.cpp`, `main.cpp`):**
   - `triggerFullMap()` mendeteksi saat `VP_TouchObject_Map` hanya membalik state internal minimap tersembunyi (`GAMESTATE_nState == 2`) dan langsung memanggilnya sekali lagi agar 1x tap membuka Map, serta memakai `GAMESTATE_SetState(2)` saat `gs == 37` (WorldMap) agar 1-tap `Map` dan tombol fisik `B` menutup Map dengan bersih.
   - **Perbaikan Hover Popup & Tombol `OK` (`hle_game_hooks.cpp`):** `UI_DrawButtonEx` memakai koordinat pusat `(bx, by)` (bukan top-left) dan ukuran sprite dari `SNASYS_GetSprite(9, textId)`; `DrawButton` dan `pushButtonVisualRect` membaca `dstW`/`dstH` di `locPtr + 16/+20` sebelum fallback `srcW`/`srcH`; dan `NPCPopup` hanya membaca tombol aktif dari `frameDrawnButtons_` atau 2 slot tombol aslinya (`+120u`, `+164u`).
   - **Perbaikan Daftar Party 2nd Screen (`party_system.cpp`, `hle_game_hooks.cpp`, `main.cpp`):** `libgame.so` mengosongkan `PARTY_nSize = 0` sebagai cache invalidation saat anggota party berubah (dan array `PARTY_pChar[0..2]` bisa sparse). Kini seluruh pembacaan party menghitung pointer `PARTY_pChar[0..2]` yang valid secara langsung, `computeBottomHudHash()` menyertakan `m.ptr`, dan aksi ganti party (`L2` atau tap 2nd screen) langsung memanggil `party.syncFromRuntime(hle, db, true)`.
   - **Perapian Teks UI (`hud_bottom.cpp`, `main.cpp`):** Seluruh label tombol, panel `Display`, `Save State`, `Cutscene`, `Menu Controls`, dan toast status dirapikan agar ringkas, natural, dan tanpa kata terpotong tanggung.

### Cutscene Input, Quest Detail Scroll & NPC Chat Cancel (`B`)
1. **Perbaikan Tombol `A` & Hover `SKIP` di Cutscene (`hle_game_hooks.hpp/.cpp`, `main.cpp`):**
   - `readGameUiSnapshot()` kini mendeteksi `inStoryCutscene` (`STATE_nState == 7 && GAMESTATE_nState == 13 && !popupActive`), menandai widget `EVENTSTATE_EventSkip` (`isSkipButton = true`), serta menyaring `SKIP` yang tersembunyi oleh flag unskippable (`EVTSYSTEM_nObjectType & 1` / `EVTINFOBASE + 7`).
   - `MenuCursorHelper` tidak lagi auto-select atau auto-engage `isSkipButton` (`userNavigated_` harus aktif dari D-Pad, dan `findBestDefaultIndex()` memilih fullscreen Next Dialog terlebih dahulu).
   - `triggerConfirm()` pada `inStoryCutscene` selalu memanggil `triggerEventAdvance()` (Next Dialog) secara default, kecuali pemain secara eksplisit mengarahkan hover ke `SKIP` atau menekan tombol `Skip Cutscene` di layar bawah.
2. **Scroll Teks Panjang & Hover `OK` di Menu Pause Quest (`hle_game_hooks.hpp/.cpp`, `main.cpp`):**
   - `readGameUiSnapshot()` membaca `QUESTMENU_nState` (`questDetailOpen`) dan `questTextControl` (`+484/+487/+516/+520`) untuk mendeteksi `questTextScrollable` (berlaku di Pause Quest Detail maupun `GAMESTATE == 15` NPC Quest).
   - Saat `questDetailOpen` aktif, daftar target hover difokuskan ke tombol modal `OK` (`(240, 238, 80, 34)` sesuai `IsInAtDefaultSelectButton`) dan tidak tercampur tombol latar; D-Pad Atas/Bawah langsung memanggil `scrollQuestText(state.moveY * 16)` yang menggeser `questTextControl + 504` ter-clamp ke `[viewH - totalH, 0]`.
3. **Tombol `B` untuk Cancel Chat NPC (`hle_game_hooks.cpp`):**
   - `triggerSafeBack()` kini menutup chat/dialog NPC non-story: `GAMESTATE` `14`/`15`/`48` (`NPCPopup`), Toko (`16` via `GAMESTATE_EffectStore`), Mixture (`31`), Mercenary/Mine (`35`/`39`/`40`/`50`), serta popup `UI_ItemDivide` (`UI_ItemDivide_EffectCancel`).
   - **Pengecualian Story Cutscene:** `GAMESTATE == 13` (story cutscene) dan `GAMESTATE == 38` (story choice) secara eksplisit diabaikan (`SafeBackResult::Ignored`) agar tombol `B` tidak pernah membatalkan alur cerita utama.
4. **CodeRabbit Autofix (`hle_game_hooks.cpp`):**
   - `pushPortraitTabs` dan `assignShortcutSkill` kini memindai slot `PARTY_pChar[0..2]` yang valid secara langsung (tanpa bergantung pada `PARTY_nSize` yang dapat bernilai `0` atau sparse saat anggota party berubah).

### Audit Native/Hardware Acceleration, Stutter & Arsitektur Hover 1st Screen
1. **Status Native & Hardware Acceleration:**
   - **Binary:** 100% native AArch64 (`-O3 -DNDEBUG -fomit-frame-pointer -mcpu=cortex-a55 -flto=auto`, tanpa flag debug).
   - **Rendering Path:** Native Linux **DRM/KMS dual-panel** (`DSI-1` + `DSI-2` dumb buffers + `DRM_IOCTL_MODE_PAGE_FLIP`), **BUKAN** hardware-accelerated Mali-G52/Mesa OpenGL ES. Game merender lewat software GLES1 (`Gles1Hle` 480×320 CPU rasterizer + scanline fast path) lalu di-blit CPU ke DRM dumb buffer, sementara layar bawah memakai `SDL_CreateSoftwareRenderer(botSurf_)`.
   - **Bottleneck Tersisa:** `Mix_LoadWAV`/`Mix_LoadMUS` masih sinkron di main thread pada pemuatan pertama SFX/BGM, dan mode `SmoothFit` melakukan bilinear scaling per-piksel di CPU.
2. **Perbaikan Stutter:**
   - **Decoupled Dual-Screen Flip (`dual_screen.hpp/.cpp`, `main.cpp`):** Memisahkan `presentTop()` dari `canPresentBottom()` / `presentBottom()` agar VSync/flip panel bawah tidak pernah menahan siklus render 1st screen; redraw periodik 2nd screen ditunda (`botRenderPending`) ke frame saat `topDirty == false` atau saat `!flipPending`.
   - **Sub-ms Frame Pacing (`main.cpp`):** Mengganti `SDL_GetTicks()` dengan `SDL_GetPerformanceCounter()` + margin sleep `nextTimerMs - 1.5 ms` untuk mencegah oversleep dan double-wait VSync.
   - **Pause-Menu Skill Sync Spike (`main.cpp`):** Membatasi `forceRefreshSkills` hanya pada `pauseTransition || menuCharChanged || state.btnAPressed` (tidak lagi memindai ~60× `CHAR_FindAction` pada setiap tombol D-Pad).
   - **Single-Pass Row LUT Blit & Anti-Flicker Bezel (`dual_screen.cpp`):** `blitRgbaLutToXrgb()` mengonversi 1 baris sumber (480 px) ke `srcXrgb[]` sekali sebelum di-scatter ke lebar viewport (`CrispFit`/`FullStretch`). `recomputeTopViewport()` dan `setSwapped()` menandai `bezelDirty[0..1]` per back-buffer alih-alih menulis langsung ke front-buffer aktif.
3. **Perbaikan Permanen Arsitektur Hover 1st Screen:**
   - **Single Source of Truth (`GameViewportTransform` di `dual_screen.hpp/.cpp`):** Satu transformasi dipakai bersama oleh `drawCursorOverlayXrgb()`, `renderFocusBox()` (desktop fallback), dan `mapBottomTouchToGame()`. Cursor overlay di-clip ketat ke `[vpX, vpX+vpW] × [vpY, vpY+vpH]` agar tidak pernah merusak bezel/EXP strip, lengkap dengan fallback panah kanan untuk tombol tepi kiri.
   - **Post-Tick Sync & Touch Suppression (`main.cpp`):** `syncMenuCursorFromSnap()` dijalankan **setelah** `tickFrame()` + `readGameUiSnapshot()` agar kotak hover tidak tertinggal 1 frame atau nyangkut saat kembali ke gameplay. `suppressedByTouch_` menjaga hover tidak otomatis muncul kembali setelah sentuhan.
   - **Isolasi Modal & `cursorSubState` Stabil (`hle_game_hooks.hpp/.cpp`):** `modalExclusive` mencegah tombol latar dari `MainProcess` bocor ke popup modal/cutscene; `clearFrameDrawnButtons()` dipanggil saat transisi menu/popup/map/event/load-state; dan `cursorSubState` kini berbasis bit state semantik stabil (tanpa `widgets.size()` / `drawnCntBits` yang fluktuatif).
4. **Penghapusan Tombol `SKIP` 1st Screen (`hle_game_hooks.hpp/.cpp`, `main.cpp`, `hud_bottom.cpp`):**
   - `UICONTROLLIST_Add` dan trap `NOOP:EVENTSTATE_DrawSkip` menyembunyikan tombol `SKIP` di pojok kanan atas 1st screen sekaligus menghapusnya dari daftar widget hover di `readGameUiSnapshot()`.
   - Tombol `Skip Cutscene` di 2nd screen kini memanggil `Inotia3GameHooks::triggerCutsceneSkip()` -> `EVENTSTATE_EventSkip(0, 0x18)` secara langsung (bukan simulasi tap `(449, 17)`), tetap menjaga guard `isCutsceneSkippable()`, dan otomatis diredupkan (`Locked for this scene`) saat cutscene tidak bisa di-skip.

### QoL Update BananaOS 0.8.1: Halaman Quest, Party Switcher Skill, Map Interaktif & Penghapusan EXP Bar 1st Screen
1. **Navigasi 2nd Screen Baru (`hud_bottom.hpp/.cpp`, `main.cpp`):**
   - `CommandDeck` kiri-bawah kini terbagi menjadi tombol **`Quests`** (`BottomOverlayView::QuestLogPanel`, menampilkan jumlah quest aktif) dan **`Save State`** (`BottomOverlayView::SaveStatePanel`).
   - Tab **`Quest`** di Pause Menu 2nd screen (`activeTabIdx == 4`) sekarang memakai `renderQuestBody()` yang sama dengan `QuestLogPanel` (daftar quest aktif di kiri, detail status/NPC/objektif/deskripsi yang bisa di-scroll di kanan).
   - Halaman **`Skill`** di Pause Menu 2nd screen memiliki tombol **party switcher** (`1.<Name>`, `2.<Name>`, `3.<Name>`) yang memanggil `Inotia3GameHooks::setMenuCharIndex()` (hanya mengubah `PARTY_nMenuIndex`, tidak mengubah leader di field).
2. **Penghapusan EXP Bar 1st Screen (`dual_screen.hpp/.cpp`, `main.cpp`):**
   - Menghapus `TopHudOverlay`, `bufHudHash`, `computeTopHudOverlayHash()`, `drawTextXrgb()`, `topHudUsesBezel()`, `paintTopHudBezelXrgb()`, serta blok EXP strip fallback desktop. EXP bar sekarang hanya tampil di kartu party layar bawah (2nd screen).
3. **Peningkatan Map 2nd Screen & Penghapusan Tap-to-Move (`tile_renderer.hpp/.cpp`, `party_system.hpp/.cpp`, `hud_bottom.hpp/.cpp`, `main.cpp`):**
   - Menghapus `minimapMove` / tap-to-move sepenuhnya dari `HudBottom::handleTouch()` dan `main.cpp`.
   - Menambahkan tombol **`Zoom`** di minimap `CommandDeck` yang membuka **`BottomOverlayView::MapPanel`** (canvas peta besar + daftar marker interaktif + tombol **`World Map`** + **`Back`**).
   - Marker peta digambar tajam di atas cache terrain `TileRenderer` (tidak lagi di-bake blur ke tekstur minimap): **Exit/Portal** (cyan, di-cluster per pintu), **Quest Objective** (emas), **Quest NPC `!`** (emas), dan **Quest NPC `?`** (hijau untuk turn-in, parchment untuk in progress).
4. **Sumber Data Memori & Audit Performa (`game_database.hpp/.cpp`, `party_system.hpp/.cpp`):**
   - Quest dibaca dari `QUESTSYSTEM_nCount`, `QUESTSYSTEM_pPool` (stride 24 B), `QUESTSYSTEM_IsComplete`, `INVEN_GetItemCount`, serta tabel `QUESTINFOBASE` (32 B), `QUESTGROUPBASE` (3 B), dan `QUESTCOMPLETEBASE` (6 B) melalui `GameDatabase::questMeta()` dan `cleanGameText()`.
   - Marker portal berasal dari `MapData::portals` + `MAPINFOBASE` (di-cache sekali per `mapId`). Marker quest berasal dari `MAPSYSTEM_nQuestLinkCount`/`MAPSYSTEM_pQuestLink` (stride 6 B, maks 8) dan `CHARSYSTEM_pPool` (80 slot × `0x274`, di-throttle >= 1200 ms) via `CHAR_GetInfoStateFromQuest`.
   - Redraw `QuestLogPanel`, `MapPanel`, `CommandDeck`, dan Pause `Quest` tab dijalankan event-driven lewat `computeBottomHudHash()` (`questStateHash`, `mapMarkersHash`, `selectedQuestIdx`, `questScrollLine`, `selectedMapMarker`).
   - Dead code yang dihapus: `TopHudOverlay` + 4 helper bevel EXP di `dual_screen.cpp`, `cachedPortalCount_` + baking portal di `tile_renderer.cpp`, `kPressIdTxtBase` dan handler `minimapMove` di `hud_bottom.cpp`/`main.cpp`.

### Map Fix, Sinkronisasi 6 Tab Pause, Active Effects & Quest Journal Terstruktur (BananaOS 0.8.1)
1. **Perbaikan Map 2nd Screen (`asset_formats.hpp/.cpp`, `party_system.cpp`, `hud_bottom.cpp`):**
   - Memperbaiki layout biner `MapPortal` (6 B/record): `b2/b3` adalah `destX/destY`, sedangkan `destMapId` adalah 10-bit big-endian `((b4 << 8) | b5) & 0x03FF` dan `flagsOrDir` adalah 6-bit atas.
   - Portal menuju `destMapId` yang sama di-cluster dalam radius `<= 6` tile menjadi satu titik centroid (`EXIT`), sehingga tidak menumpuk.
   - Deteksi posisi quest multi-sumber: NPC quest lewat `CHAR_GetInfoState` (dipakai `MiniMap_Draw`) + `endNpcToQuest`, monster target quest (centroid tunggal per `monId` dari `QUESTINFOBASE` & `QUESTDROPBASE`), highlight emas untuk portal `questLinked`, penggabungan `MAPSYSTEM_pQuestLink` yang berdekatan dengan portal, serta `offMapQuestHint` untuk quest di map lain.
   - Z-order marker ketat + `drawHeroAndAllies()` digambar **setelah** `drawMapMarkers()` (`showPlayer = false` di `renderMinimapBottom`) agar ikon Hero tidak pernah tertimpa. Legenda di `CommandDeck` (`mmInfo`) dan `MapPanel` (`infoBar`) diperbesar ke `scale = 2` (16 px) dengan kontras tinggi.
2. **Sinkronisasi Dua Arah 6 Tab Pause Menu (`party_system.hpp/.cpp`, `hud_bottom.hpp/.cpp`, `main.cpp`):**
   - Satu helper `HudBottom::resolvePauseTabIdx()` menyinkronkan tab 1st screen dan 2nd screen untuk semua 6 tab:
     - **Status:** switcher party, vital HP/MP/EXP, breakdown `STR/DEX/VIT/INT/MEN` (`TOTAL`, `BASE`, `BONUS` via `CHAR_GetStatBase/Main/Bonus/Sub`), grid 2x4 combat stats (`DMG`, `M.DMG`, `DEF`, `M.DEF`, `CRT`, `M.CRT`, `EVD`, `M.EVD`), serta buff/pasif karakter terpilih.
     - **Equip:** 8 slot terpasang (`CHAR_GetEquipItem(0..7)`, `ITEMCLASSBASE` slot label), gold (`INVEN_nMoney`), inspektor item terpilih (`Equip_Select_Item`), dan panel perbandingan stat (`DMG`, `DEF`, `M.DEF`) saat memilih item dari tas.
     - **Skill:** switcher karakter party, daftar 8 skill aktif yang dipelajari, dan quick bar `Page A/B`.
     - **Party:** kartu party aktif (tap untuk set leader & fokus inspeksi) + daftar mercenary dari `MERCENARYSYSTEM_pSlotList`.
     - **Quest:** memakai `renderQuestBody()` terstruktur.
     - **System:** 4 preset Display Scaling, `Game Speed`, `Swap Screens (R2)`, dan 4 slot Quick Save State.
   - Touch routing di `HudBottom::handleTouch()` kini dibatasi ketat per `pauseTabIdx` agar tombol dari tab lain tidak ikut terpicu.
3. **Indikator Skill Pasif & Buff Berdurasi (`game_database.hpp/.cpp`, `party_system.cpp`, `hud_bottom.cpp`):**
   - Membaca linked list timed buff (`pChar + 0x1a4`), state/aura (`pChar + 0x1ec`), dan skill pasif yang sudah dipelajari (`CHAR_FindAction`, di-cache per `pChar`).
   - Ditampilkan di panel `Active Effects` kiri-bawah `CommandDeck` dengan pembeda visual jelas: chip buff/debuff berdurasi menampilkan countdown detik + progress bar tipis 3 px, sedangkan pasif permanen memakai chip perunggu dengan ikon dan level tanpa timer.
   - `activeEffectsHash` dikuantisasi ke detik bulat sehingga redraw hanya terjadi maksimal 1x/detik saat buff aktif dan 0x saat tidak ada buff berdurasi.
4. **Quest Journal Terstruktur (`game_database.hpp/.cpp`, `party_system.cpp`, `hud_bottom.cpp`):**
   - Memperbaiki offset `QUESTINFOBASE` (`+4` `beginNpcId`, `+6` `endNpcId`, `+8` `targetMapId`, `+18` `completeTextId`) serta mengindeks `QUESTDROPBASE` (table 45) untuk menampilkan monster sumber drop item quest.
   - Panel detail kini terbagi 3 bagian: header konteks (`Area` + tag `(Here)` + `NPC`), kotak `Next Step & Objectives` (petunjuk aksi singkat, checkbox status, nama target/monster drop, counter `cur/req`), dan kotak `NOTES` yang bisa di-scroll.

### Perbaikan Buff, Map, Target Quest, Stutter Combat & Menu Usang (BananaOS 0.8.1)
1. **Active Buffs Saja di 2nd Screen (`game_database.hpp/.cpp`, `party_system.hpp/.cpp`, `hud_bottom.hpp/.cpp`):**
   - Menghapus tampilan skill pasif dari HUD utama `CommandDeck` dan tab `Status` Pause Menu.
   - Menghapus dead code: `GameDatabase::passiveSkillsForClass()`, `classPassiveSkills_`, cache pasif di `PartySystem`, serta field `isPassive`/`level`/`iconAtlasIdx` di `LiveActiveEffect`.
   - `renderActiveEffectsBox()` kini langsung `return` (tersembunyi rapi tanpa kotak kosong) saat tidak ada active buff/debuff/aura. Saat ada buff aktif, tinggi kotak menyesuaikan 1 baris (`92 px`) atau 2 baris (`142 px`) untuk maks 6 chip dengan countdown dan progress bar 3 px.
2. **Pembersihan Teks Kode di Map (`hud_bottom.cpp`):**
   - Menghapus counter `%dE %dQ`, prefix `M%d`, koordinat tile `(%d,%d)`, dan teks overlay 1-huruf (`Q`, `E`, `!`, `?`) di atas marker peta maupun swatch daftar marker.
   - Mengganti `markerBadgeText()` ke label natural: `Exit`, `Quest Exit`, `Target`, `New Quest`, `Turn In`, `Quest`.
3. **Target Quest Hunt & Item (`game_database.hpp`, `party_system.cpp`, `hud_bottom.cpp`):**
   - Memperbaiki pemetaan `QUESTINFOBASE.completeType` (`row[12]`) berdasarkan verifikasi `game.dat.jpg`:
     - `0` = Talk to NPC (`NPCINFOBASE`)
     - `1` = Collect Item (`ITEMDATABASE` + `QUESTDROPBASE` monster drop)
     - `2` = Deliver / Use Item (`ITEMDATABASE`)
     - `3` = Interact / Capture / Rescue NPC/Object (`NPCINFOBASE`)
     - `4` = **Hunt Monster** (`MONDATABASE`, 71 quest yang sebelumnya jatuh ke `Step 0/1`)
     - `6` = Story / Travel event, `7` = Special event
   - Memperbaiki bug marker monster quest di `syncQuestsAndMarkers()` dari `completeType == 3u` ke `completeType == 4u`.
   - `renderQuestBody()` kini menghitung tinggi kotak objektif secara dinamis, memotong label berdasarkan lebar piksel, dan menampilkan sumber drop di baris terpisah (`Drop: <monster>`).
4. **Fix Stutter Combat & Cast Skill (`hle_native_accel.cpp`, `hle_gles1.cpp`, `audio_manager.hpp/.cpp`, `party_system.cpp`, `main.cpp`):**
   - **`GRP_MakeFilter`:** Memperbaiki bug `GRP_bFilterChanged` yang tidak pernah di-clear ke `0`, sehingga tabel filter 1 KB dibangun ulang pada setiap sprite/partikel; menambahkan dukungan native untuk `Alpha0/25/50/75/100`, `Darken`, `Lighten`, `LinearDodge`, `LinearBurn`, `Multiply`, `Screen`, `Difference`, `Overlay`, `HardLight`, `ColorDodge`.
   - **Color Tone & Primitif 2D:** Menambahkan akselerator native untuk `GRP_ApplyGray`, `GRP_ApplyGamma`, `GRP_ApplyColorRate`, perluasan `GRP_ApplyOneColorTone` (5 argumen), `GRP_DrawHLine`, dan `GRP_FillRect` (dengan guard batas guest RAM).
   - **Software GLES1:** Menambahkan LUT 65536 entri untuk `RGBA4444` & `RGBA5551`, fast path 1:1 additive blend (`Case B2`) dan H-flip (`Case C`), serta incremental barycentric stepping + integer `div255` blend di `rasterizeTriangle`.
   - **Audio Async Pre-Warming:** Menaikkan `kMaxCachedChunks` dari `48` ke `96` dan menambahkan worker thread `preloadWorker()` untuk `Mix_LoadWAV` di latar belakang saat `onSoundCreate()`, lalu `drainPreloadedChunks()` di main thread pada `onSoundCreate()`/`onSoundPlay()`.
   - **2nd-Screen Pacing:** Memindahkan pembuatan map `endNpcToQuest`/`neededMonToQuest`/`targetMapToQuest` ke dalam blok bersyarat (`needNpcScan` tiap `1500 ms`), mengkuantisasi hash cooldown (`5 Hz` saat `< 3s`, `1 Hz` saat `>= 3s`), melonggarkan `deckIntervalMs` (`180 ms`/`220 ms`), dan memakai flag non-urgent `botSyncRequested` saat cast skill `X/Y/L1`.
5. **Audit Menu Main Screen & Perombakan Pause Menu (`hle_game_hooks.hpp/.cpp`, `hud_bottom.hpp/.cpp`, `main.cpp`):**
   - **Main Screen Settings:** `Graphic` (`Config_*Resolution`, memanggil `CS_knlExit()`), `Language` (`Config_*Language`, tidak didukung font ASCII-only `JniHle` & `game_res` hanya memuat `memorytext_en.dat.jpg`), serta `Cloud Backup/Restore` semuanya dinonaktifkan; tombol `MAINMENU_DrawConfig` disembunyikan. Setting in-game (`Pause -> System -> Setting`) tetap utuh.
   - **Pause Menu `Adventure Shop`:** Baris `idx == 3` difilter di `AddQuestNode` selama `CreateSystemList` (dengan RAII guard) sehingga `Main Menu` naik mengisi celah tanpa error jaringan.
   - **Pause Menu `Help`:** `TouchUIView_SetState(7)` diarahkan ke panel 2nd screen baru `BottomOverlayView::HelpGuidePanel` (**RG DS Plus Guide**) yang juga dapat dibuka dari tombol **`Controls & Guide`** di tab `System` 2nd screen.

### Fix Help Overflow, Customize Control, System Menu, Lag Getaran & Language 2nd Screen (BananaOS 0.8.1)
1. **Fix `HelpGuidePanel` Border Overflow (`hud_bottom.cpp`):**
   - Penyebab: `wrapLines(body, 38, 4)` memakai jumlah karakter tetap (`38 * 12px = 456px` > lebar dalam kartu `420px`) sehingga teks meluber melewati border kanan.
   - Fix: menambahkan `wrapLinesPixel()` berbasis `BitmapText::measureWidth()`, memperpendek wording kontrol & tips agar pas 3 baris, serta memasang `SDL_RenderSetClipRect()` pada setiap baris kontrol dan kartu tips.
2. **Hapus Customize Control di Pause -> System -> Settings (`hle_game_hooks.hpp/.cpp`):**
   - `InitSettingNode` mengosongkan rect node `idx == 0` (Customize Control) dan menggeser ulang Sound (`y=108..136`) & Vibration (`y=152..180`).
   - `SystemMenu_DrawSettingContents` melewati node head (`idx == 0`) sementara dengan RAII guard agar `SystemMenu_ExchangeButtonImg` tidak pernah dereference NULL saat klik ON/OFF.
   - `SystemMenu_DrawContentsTitle` & `SystemMenu_DrawSettingLine` menggambar ulang 2 label dan 3 garis pembatas; `TouchUIView_SetState(9)` & `TouchUIView_InitSystemSettingCustomize` di-stub no-op; `inCustomizeHook_` dan `TouchUIView_TerminateSystemSettingCustomize` dihapus sebagai dead code.
3. **Evaluasi Ukuran Tombol Pause Menu System:**
   - **1st screen (`libgame.so`):** ukuran tombol **tidak diperbesar** karena `GameMenu_DrawQuestListFocusFrame` memakai sprite focus fixed `(6, 35)` dengan offset tetap `y-5`. 4 baris yang tersisa (`Save`, `Help`, `Setting`, `Main Menu`) di-recenter vertikal (`ny = 70 + row * 42`, tinggi native `34 px`).
   - **2nd screen (`hud_bottom.cpp`):** diperbesar dan ditata ulang (4 preset Display `214x94`, `Speed`/`Swap` berdampingan `214x72`, tombol `Language` `440x104`, tombol `RG DS Controls & Guide` `440x104`, dan 4 slot Quick Save `448x104`).
4. **Fix Lag Map Penuh Musuh & Efek Getaran (`hle_game_hooks.cpp`, `party_system.hpp/.cpp`, `hle_native_accel.cpp`, `hle_gles1.cpp`):**
   - Short-circuit `CS_mdaVibrator`, `jVibrate`, dan `jStopVibrate` agar tidak pernah bounce ke JNI saat AoE/skill bergetar.
   - Membekukan pembaruan `camX`/`camY` di `PartySystem` saat `MAP_nShakeType != 0` agar efek screen shake tidak memaksa redraw 2nd screen 1024×768 setiap frame.
   - Meng-inline `runMakeFilter()` di `hle_native_accel.cpp` (menghapus re-entry `c.callFunction(makeFilterAddr)`), menambahkan validasi batas RAM satu kali di `drawSprite2Bpp`, spesialisasi packing RGB565 standar, serta fast path `bpp == 8`.
   - Menambahkan `Case B3` (1:1 color/alpha-modulated alpha & additive blend) dan `alphaTestZeroOnly` di `hle_gles1.cpp` untuk partikel skill/efek fade.
5. **Pengembalian Opsi `Language` di Tab System 2nd Screen (`asset_formats.hpp/.cpp`, `game_database.hpp/.cpp`, `hle_jni.cpp`, `hle_game_hooks.hpp/.cpp`, `hud_bottom.hpp/.cpp`, `main.cpp`):**
   - Sebelumnya `Config_*Language` ikut dimatikan bersama Main Screen Settings. Kini opsi **Language (English / French)** dikembalikan ke tab **System** 2nd screen.
   - `memorytext_fr.dat` tersedia di `game_assets.bin`, `GMAELOADER_SetLanguage(lang)` memuat ulang `MEMORYTEXT` secara live dan menyimpan `langtype.dat`, serta `foldLatin1Utf8ToAscii()` memetakan huruf aksen Prancis ke ASCII agar terbaca rapi di font bitmap 1st & 2nd screen.
   - Bahasa CJK (Korean/Japanese/Chinese) sengaja tidak diaktifkan karena runtime belum memiliki rasterizer font CJK.

### Audit Lanjutan Stutter Combat & Cast Skill (BananaOS 0.8.1)
1. **Audio Mixer Zero-Stall (`audio_manager.hpp/.cpp`):**
   - `kMaxCachedChunks` dinaikkan dari `96` menjadi `192` agar seluruh 164 SFX combat/UI muat di RAM tanpa churn eviksi.
   - `AudioManager::init()` melakukan background pre-warming untuk file SFX kecil (`<= 96 KB`, skip `bgm`/`ambience_`).
   - `touchChunkLru()` diganti ke `O(1)` (`chunkLruIndex_` + `std::list::splice`).
   - `Slot::resolvedPath` di-cache sekali saat `onSoundCreate()`. `onSoundPlay()` memakai fast path zero-lock/zero-alloc untuk chunk yang sudah siap, dan melewati `Mix_LoadWAV` sinkron apabila file tersebut masih `in-flight` di worker thread.
2. **Software GLES1 State Cache & 2D Ortho Fast Path (`hle_gles1.hpp/.cpp`):**
   - `glBindTexture` dan `glBlendFunc` melewati pembaruan bila state tidak berubah.
   - `is2dOrthoMvp_` dan `isIdentityTexMat_` menghapus perkalian matriks 4x4 penuh serta pembagian `1/cw` pada setiap vertex 2D.
3. **Native Accelerator Combat (`hle_native_accel.cpp`):**
   - Menambahkan akselerator native untuk `MATH_Min`, `MATH_Max`, `MATH_Abs`.
   - Menambahkan akselerator native `GRP_ApplyColorTone` (`toneCount == 1`: Gray/Sepia/ColorRate/Gamma) dan memanggilnya inline dari `drawSprite2Bpp`.
   - Menambahkan akselerator native `GRP_CopyPixel_Filter2` dan `GRP_CopyPixel_FilterEx` (dipakai per-pixel oleh `SPR_DrawRotate`, `SPR_DrawFlipRotate`, `SPR_DrawEx` saat efek skill berputar/berskala).
   - Menambahkan fast path direct-pointer untuk sprite indexed `bpp == 4` (tanpa filter).
4. **Decoupling & Headroom Gate 2nd Screen (`party_system.hpp/.cpp`, `main.cpp`):**
   - Memakai ulang map scratch persisten (`scanEndNpcToQuest_`, `scanNeededMonToQuest_`, `scanTargetMapToQuest_`) dan membatasi scan `CHARSYSTEM_pPool` periodik (`>= 3500 ms`) hanya bila ada quest hunt/drop aktif.
   - Mengkuantisasi hash cooldown ke `2 Hz` (`< 3s`) / `1 Hz` (`>= 3s`), melonggarkan `deckIntervalMs` (`250`/`280 ms`), memisahkan `tickVisualState()` dari `hudStateChanged`, dan menahan flush DRM 2nd screen non-urgent sampai `hle.msUntilNextTimer() >= 18.0` (saat `CommandDeck` aktif).

---

## 3. Known Issues / TODO

- **Build Map Fix, 6-Tab Pause Sync & Active Effects (PASS):** `inotia3_hle_test` (`ALL C++ HLE FULL-GAME SMOKE TESTS PASSED!`) dan cross-compile `re_rgds/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` (`3.4M`) sukses tanpa error maupun warning.

- **Build QoL BananaOS 0.8.1 sebelumnya (PASS):** `inotia3_hle_test` (`ALL C++ HLE FULL-GAME SMOKE TESTS PASSED!`) dan cross-compile `re_rgds/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` (`3.3M`) sukses sebelum batch perubahan Map/Pause/Buff/Quest di atas.
- **`evdev` Touch Saat `screensSwapped == true`:** Pada mode DRM dual-panel, koordinat touch `evdev` tetap memetakan panel bawah ke game via `mapBottomTouchToGame()`. Perlu verifikasi langsung di device apabila ada edge-case multi-touch jari ke-2 (`ABS_MT_SLOT != 0`).
- **Software GLES1 Triangle Fallback:** Poligon non-axis-aligned / terotasi tetap memakai `rasterizeTriangle` per-pixel; jalur `tex && uniformColor && fastAlphaBlend` kini menggunakan modulasi integer `div255` + early-out `sA == 0`.
- **Fix Party Portrait "Kuntu" & Mercenary Roster (Pre-Compile):**
  - **Akar masalah:** `PartySystem::syncFromRuntime()` meng-hardcode `cachedPortrait_[si] = i` (berdasarkan index slot 0/1/2), sehingga Kuntu di slot 2 memakai portrait #2 (Lydia) bukannya #5 (Kuntu). Selain itu, `syncPauseTabData()` membaca `MERCENARYSLOT +2` (`charId`) sebagai level, sehingga muncul `Lucio Lv.0`, `Ameli Lv.39`, `Kuntu Lv.76`, dan slot kosong ikut terbaca sebagai `Barbarian #4..#8 Lv.0`.
  - **Perbaikan:** Menambahkan lookup `PORTRAITBASE` (`TableId::PORTRAITBASE = 5`) di `GameDatabase::portraitIconForChar(ctype, charId, fallbackClassId)`, meng-invalidate cache saat `cachedCharKey_` berubah di `PartySystem`, memperbaiki parsing 12-byte `MERCENARYSYSTEM_pSlotList` (filter ketat `flags & 0x01`, baca nama/level dari party aktif atau `CHARSYSTEM_FindAsMercenarySlot` / `NPCINFOBASE`), menampilkan mini-portrait di `Mercenary Roster` 2nd screen (`hud_bottom.cpp`), serta menambahkan `portraitIdx`/`classId`/`name` ke `computeBottomHudHash()` (`main.cpp`).
- **Optimasi Performa Tambahan (Pre-Compile):**
  - `hle_gles1.cpp`: `decodeSubRectToRgba()` menulis langsung per-baris ke `tex.rgba` pada `glTexSubImage2D` (menghilangkan double-copy `texSubScratch_` ~614 KB/frame); fast path inline `GL_FLOAT`/`GL_FIXED` di `softwareDraw()`; fast path modulasi integer `div255` + `kInv255` di `rasterizeTriangle()`.
  - `hle_native_accel.cpp`: akselerator native `GRP_ScrollLCD` (terverifikasi `@ 0x6b000`, 228 B) dengan `std::memmove` dan penanganan overlap-safe.
  - `hle_arm_cpu.cpp`: fast-path fetch/dispatch di `ArmCpu::callFunction()` untuk `pc` di `CODE_HOOK_RANGE` tanpa bit hook aktif (`INOTIA3_LIKELY`).

---

## 4. Catatan Khusus RG DS Plus / BananaOS

- **Display:** Dual panel 1024×768 (`DSI-1` bawah, `DSI-2` atas; override via `BANANA_TOP`). `SDL_VIDEODRIVER=dummy` digunakan di mode DRM agar SDL software renderer `botSurf_` tidak berebut DRM master.
- **Line Ending:** `re_rgds/dist_bananaos/ports/Inotia3.sh` harus selalu berformat **Unix LF (`\n`)**, jika CRLF PortMaster akan gagal mengeksekusi script.
- **Docker Cross-Compile Command (Jalankan di sesi build berikutnya):**
  ```powershell
  docker run --rm -i -v "d:/Inotia 3:/work" inotia3-aarch64 bash -c "cmake --build /work/re_rgds/build_x86 -j4 --target inotia3_hle_test && /work/re_rgds/build_x86/inotia3_hle_test /work/re_rgds/dist_bananaos/ports/inotia3/hle /work/re_rgds/dist_bananaos/ports/inotia3/game_res /work/re_rgds/build_x86/out && cmake --build /work/re_rgds/build_aarch64 -j4 --target inotia3_rgds && cp -f /work/re_rgds/build_aarch64/inotia3_rgds /work/re_rgds/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64"
  ```
- **Copyright Guard:** Jangan pernah menyertakan `libgame.so`, `game_assets.bin`, `game_res/`, `apktool/`, `resources/`, atau `sources/` ke Git publik.

---

## 5. Shared C++17 Engine Rebuild (Opsi 2 -> Opsi 3A) & Android Native (`arm64-v8a`)

1. **Shared Core Zero-SDL (`re_rgds/engine/`):**
   - `src/png_decoder.hpp/.cpp` — decoder PNG murni C++ + `zlib` (`decodePngRgbaFromMemory` / `decodePngRgba`), dipakai bersama oleh `ui_assets.cpp` (RG DS Plus) dan `gpu_ui_assets.cpp` (Android).
   - `src/bitmap_font_data.hpp/.cpp` — data glyph 5x8 ASCII bebas SDL, dipakai bersama oleh `bitmap_text.cpp` (RG DS Plus) dan `gpu_2d_renderer.cpp` (Android font atlas).
   - `src/party_system.cpp` dipindahkan ke `inotia3_hle_core` agar dapat dipakai lintas platform.
   - `NativeLayoutPreset::AndroidModern` diaktifkan di `hle_game_hooks.cpp` untuk menyembunyikan seluruh tombol sentuh asli 480x320.
2. **Hardware OpenGL ES 2.0 Backend (`src/hle_gles1.hpp/.cpp`, `src/hle_gles2_backend.hpp/.cpp`):**
   - Menambahkan antarmuka `IGlesBackend` (`onResize`, `onClear`, `onTextureUpdated`, `onTextureDeleted`, `onCopyTexSubImage2D`, `onDraw`, `onStateDeserialized`).
   - `HardwareGles2Backend` merender game 480x320 ke offscreen RGBA8 FBO dengan shader GLES 2.0 (`uMvp`, `uTexMat`, `GL_REPLACE`/`GL_MODULATE`, 8 mode `alphaTest`), penanganan NPOT (`GL_CLAMP_TO_EDGE`), dan `onContextLost()` untuk pause/resume Android.
   - `GlesTexture::rgba` tetap dipertahankan agar save state `I3SS` v4 kompatibel lintas Android ↔ RG DS Plus.
3. **Android Native Single-Screen APK (`apps/android-native/`):**
   - **C++ NDK (`arm64-v8a`):** `gpu_2d_renderer.cpp`, `gpu_ui_assets.cpp`, `android_hud.cpp` (virtual joystick multi-touch, party cards, minimap, 3x2 skill/item slots, modal System/Quest/Map, direct touch passthrough di menu/shop/cutscene), `android_engine.cpp`, `jni_bridge.cpp`.
   - **Kotlin Shell:** `AssetImporter.kt` (runtime importer `.apk` / `.zip` dengan dukungan XML plist & binary AXML, nol aset berhak cipta di APK), `AndroidAudioEngine.kt` (`MediaPlayer` BGM + `SoundPool` SFX), `GameGLSurfaceView.kt`, `MainActivity.kt`.
   - **Docker Build Command (Android):**
     ```powershell
     docker build -f "d:\Inotia 3\apps\android-native\Dockerfile.android" -t inotia3-android "d:\Inotia 3\apps\android-native"
     docker run --rm -i -v "d:/Inotia 3:/work" -w /work/apps/android-native inotia3-android gradle :app:testDebugUnitTest :app:assembleDebug --no-daemon
     ```

---

## 6. RG DS Plus Opsi 2 Upgrade (Smoke Test Fix, Opsi 3A Accelerators & ARM64 NEON Blit)

1. **`PORTRAITBASE` & Smoke Test (`tests/hle_smoke_test.cpp`):**
   - Membersihkan `outDir/saves` sebelum setiap run agar state lama tidak membuat boot gagal.
   - Memperbarui ekspektasi `portraitIdx` hero prolog **Lasiel** (`ctype=2, charId=283`) menjadi `6` (sesuai `PORTRAITBASE` row 1), serta menambahkan regression check untuk Lucio (`0`), Ameli (`1`), Lydia (`2`), Kuntu (`5`), dan Lasiel (`6`).
2. **Opsi 3A Native Accelerators (`src/hle_native_accel.cpp`):**
   - Menambahkan akselerator native bounds-checked untuk `GRP_CopyPixel_Normal2`, `GRP_CopyPixel_Normal4`, `MATH_GetDistance` (bit-exact Thumb `0x6c462`), `MATH_Sin100`, dan `MATH_Cos100` (berbasis tabel `MATH_nSin100`).
3. **ARM64 NEON DRM Blit (`src/dual_screen.cpp`):**
   - Menambahkan `convertRgbaRowToXrgb()` dengan NEON `vld4q_u8` / `vst4q_u8` (16 piksel/iterasi) untuk `blitRgbaLutToXrgb()` dan `blitRgba2xToXrgb()`, plus pixel doubling `vzip1q_u32` / `vzip2q_u32`.

---

## 7. Full Cleanroom C++17 Rewrite (`engine_core/` + `targets/rgds_plus/` + `targets/android_phone/`)

1. **Workspace 3-Pilar yang Jelas:**
   - `engine_core/` — core engine C++17 bersama (**zero SDL/DRM/JNI, zero `libgame.so`**): `shared_assets/`, `core/` (`GameApp` 60 FPS), `assets/` (`SpritePack`, `FontLoader`), `world/` (`WorldMap`, `CollisionGrid`), `combat/` (`stats_formula`, `entity`), `rpg/` (`Inventory`, `NativeSave` `I3NS`), `story/` (`QuestManager`, `EventVm`).
   - `targets/rgds_plus/` — **Anbernic RG DS Plus** (BananaOS / PortMaster): `inotia3_rgds.aarch64` (**2.2 MB**), `RgdsRender2D`, ARM64 NEON DRM/KMS, 2nd screen 6-tab (`DECK`, `BAG/EQ`, `SKILL`, `QUEST`, `MAP`, `SAVE/SYS`).
   - `targets/android_phone/` — **Android HP Single-Screen (`arm64-v8a`)**: `AndroidRender2D` widescreen 60 FPS GLES 2.0, `AssetImporter.kt` (hanya butuh `game_res/`, tanpa syarat `libgame.so`).
2. **Legacy Cleanup:** Prototype Web/Electron/Capacitor/Node (`apps/`, `packages/`, `extracted/`, `node_modules/`, `re_rgds/`) telah dihapus; backup APK lokal (`apktool/`, `resources/`, `sources/`) tetap aman.
3. **Docker Build Commands Baru:**
   - RG DS Plus:
     ```powershell
     docker run --rm -v "d:/Inotia 3:/work" inotia3-aarch64 bash -c "cmake -S /work/engine_core -B /work/targets/rgds_plus/build_x86 -DCMAKE_BUILD_TYPE=Release -DBUILD_NATIVE_CHECK=ON && cmake --build /work/targets/rgds_plus/build_x86 -j4 --target inotia3_native_check && /work/targets/rgds_plus/build_x86/inotia3_native_check /work/targets/rgds_plus/dist_bananaos/ports/inotia3/game_res && cmake -S /work/targets/rgds_plus -B /work/targets/rgds_plus/build_aarch64 -DCMAKE_TOOLCHAIN_FILE=/work/targets/rgds_plus/cmake/toolchain-aarch64.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build /work/targets/rgds_plus/build_aarch64 -j4 --target inotia3_rgds && cp -f /work/targets/rgds_plus/build_aarch64/inotia3_rgds /work/targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64"
     ```
   - Android:
     ```powershell
     docker run --rm -v "d:/Inotia 3:/work" -v inotia3-gradle-cache:/root/.gradle -w /work/targets/android_phone inotia3-android gradle :app:testDebugUnitTest :app:assembleDebug --no-daemon --max-workers=2
     ```

---

## 8. Fase 1 Audit: Peta Paritas 1:1 (`libgame.so`), Akar Masalah Bug & Status Migrasi UI Port Lama

### 8.1 Module Parity Matrix (7 Subsistem)

| Subsistem | Simbol Utama `libgame.so` | Status | Terverifikasi 1:1 | `UNVERIFIED` / Belum Selesai |
| :--- | :--- | :--- | :--- | :--- |
| **Core Loop, State Machine & Scene Manager** | `GAME_*`, `UI_*`, `STATE_*` | **Partial / Needs RE Verification** | — | Rewrite `GameApp` hanya memiliki `Title -> ClassSelect -> Cutscene -> Gameplay` generik tanpa Main Menu asli (`Continue`/`New Game`/`Option`), tanpa scene transisi/shop/mix/title UI asli, serta bug double-trigger `attack` non-edge dan `B: BACK` belum diimplementasikan. **UNVERIFIED:** state machine lengkap `GAME_*` & flow Prologue vs ClassSelect di `libgame.so`. |
| **Asset/Archive Loader & Decoder** | `LZMA`, `PACK`, `i_tile.dat`, `i_mapfeature.dat`, `i_character/npc/monster*.dat`, `imgfont`, `GD.bin` | **Partial** | LZMA Com2uS container; `game_assets.bin` container; `SpritePack` bitmap format `0x01/0x81/0x03/0x83` (1/2/4/8bpp MSB-first, color-key `0x2484` iff `fmt & 0x80`); `sec[1]` costume-slot indirection (32/32 groups byte-exact); `sec[3]` animation chunk (`entry + 2`); format header/base/layer/portal `m*.dat` (baru terverifikasi via disassembly, **belum diimplementasikan** ke `asset_formats.cpp`). | **UNVERIFIED:** `CHARACTERCOSTUMEPALETTEBASE` (139×2B) recoloring, `CHARACTERCOSTUMEGROUPBASE` (20×6B) part-slot mapping, `ACTIVEANIMATIONBASE`/`ANIMATIONTYPEBASE`, kolom pasti `MONDATABASE`/`NPCINFOBASE`/`CHARCLASSBASE` (masih hasil inferensi hex, belum diverifikasi terhadap `CHARSYSTEM_Produce`/`CHAR_Draw`). |
| **2D Renderer & Layering** | `GRP_*`, `GRPX_*`, `SPR_Draw`, `MAP_DrawBase/Partial/Layer/TopLayer`, `OBJVIEWPOOL` | **Needs RE Verification / Broken Parity** | Urutan 6-pass map render asli (hasil RE Fase 1, belum diimplementasikan): `Base` -> `ShadowTile1` + `MapFeature L1` dengan `GRP_AddFilter(1)` -> `LayerTile` hingga 4 tumpuk/sel -> `MapFeature L2` dengan `GRP_AddFilter(1)` -> `MAPITEMSYSTEM` + Y-sorted `OBJVIEWPOOL` `(y<<8)` untuk `MapFeature L0` + karakter/NPC/monster -> `TopTile` di atas entitas. | **UNVERIFIED:** Implementasi persis filter/blend/alpha/tint `GRP_MakeFilter` & `SPR_Draw` (`@0xa06c0`), `COSTUMEPARTS_Create` (`@0x9fd99`), `CHAR_Draw` (`@0x7bc59`), `CHAR_DrawEx` (`@0x77bc9`), screen shake, cuaca (`WEATHERSYSTEM`). |
| **World, Map, Collision, Warp/Portal & Spawner** | `MAP_Load`, `MAP_LoadBase`, `MAP_LoadLayer`, `MAPFEATURESYSTEM_*`, `GENSYSTEM_*`, `CHARSYSTEM_Produce` | **Partial / Broken Parsing** *(akar bug terverifikasi 100%)* | `MAP_LoadBase` (`@0x9182c`): `tileId12 = ((hi & 0x0F)<<8)\|lo` (clamp `>0x5b2` ke 0), `attr4 = hi>>4`, stride `0x48` (72 kolom) + OR `0x40` untuk tile khusus (`<=0x0e`, `0x10..0x1b`, `0x9c..0x9d`, `0xad..0xb4`). `MAP_LoadLayer` (`@0x91574`): `u16 totalFeatures`, `4×u16` layer counts, lalu **`u8 layerCount`** (bukan `u16`!), sparse layer: `u8 tag` (`layerIdx = tag & 0x0F`, `subMode = tag >> 4`), `u16 count`, `count × (x, y, attr, lo)` dengan `entryType = attr >> 4` (`0`=tile sesuai `subMode 0..3`, `1`=NPC/box `0xA0`/well `0x4A`, `2`=monster spawner `GENSYSTEM_Add`, `3`=skip, `4`=`i_mapfeature` + `flipH=(val12>>11)&1`, `5`=weather `WEATHERSYSTEM_Add`). Portal: `u8 count` (`<=32`) × 6B, `destMapId = packed & 0x3FF`, menandai bit `0x80` di grid. | **UNVERIFIED:** `MAP_MakeMapLinkArea`, `GENSYSTEM` respawn timer/aggro radius, `WEATHERSYSTEM` efek partikel, aturan collision exact per bit `attr` (`0x40`/`0x80`/nibble atas). |
| **Combat Engine, Stat Formula, Skill, Buff & Enemy/Party AI** | `CHAR_*`, `ACT*`, `BUFF*`, `CHARBOSS_*`, `PARTY_*` | **Needs RE Verification** | — | **UNVERIFIED:** Semua formula stat/damage/crit/hit/evade asli di `libgame.so`, eksekusi `ACTDATABASE`/`ACTUNITBASE`/`BUFFDATABASE`/`BUFFUNITBASE`, cooldown & MP cost, 83 fungsi `CHARBOSS_*`, 36 fungsi `PARTY_*` AI, aggro/threat & knockback. `stats_formula.cpp` & `game_app.cpp` saat ini hanya placeholder aproksimasi. |
| **Inventory, Equipment, Shop, Mix, Quest & Dialog/Cutscene Script** | `ITEMSYSTEM_*`, `MIXSYSTEM_*`, `QUESTSYSTEM_*`, `EVTSYSTEM_*` | **Partial / Needs RE Verification** | `EventVm` rewrite baru menangani sebagian kecil opcode (`op 15, 33, 34, 42`, `EVTCONDBASE` types `0..6,8`). | `EVTSYSTEM_Process` (`@0x87b45`, 4.792 byte) memiliki ~70 opcode dan `EVTSYSTEM_CheckAllEvent` (`@0x8731d`) mengatur trigger otomatis. **UNVERIFIED:** sisa opcode `EVTSYSTEM_Process`, timing cutscene, logika penuh `QUESTSYSTEM_*` (42 fungsi), `ITEMSYSTEM_*` (75 fungsi — grade/socket/enchant/drop rate), `MIXSYSTEM_*` (27 fungsi), dan shop/pricing. |
| **Save/Load Binary Format** | `SAVE_Save @0x9e48d`, `SAVE_Load @0x9e859`, `SAVE_UnMerge @0x9eaf9` | **Needs RE Verification** | — | Rewrite saat ini memakai format custom `I3NS` v2 (`native_save.cpp`), **belum kompatibel** dengan `save%d.dat` asli. **UNVERIFIED:** layout struct, endianness, dan checksum/enkripsi `SAVE_*`. |

### 8.2 Akar Masalah Bug Visual, Story, Class Select & UI 2nd Screen

1. **Glitch Kotak Biru/Hitam pada Tile Map:** `asset_formats.cpp` salah membaca `u8 layerCount` + `layer[0].tag` sebagai `u16 totalLayers`, menganggap `layer[0]` sebagai array `features[]`, dan `world_map.cpp` merender `entryType` `1` (NPC), `2` (monster spawner), `4` (`i_mapfeature`), `5` (weather) sebagai tile atau feature yang salah, serta menggambar `ShadowTile1/2` secara opaque tanpa filter bayangan `GRP_AddFilter(1)`.
2. **Tumpukan / Kerusakan Sprite Entitas:** `sprite_pack.cpp` belum menerapkan `CHARACTERCOSTUMEPALETTEBASE` (palette swap) maupun pemetaan part/weapon `CHARACTERCOSTUMEGROUPBASE` (`COSTUMEPARTS_Create`/`CHAR_Draw`), sedangkan `game_app.cpp` memaksa semua NPC/hero ke `animIdx = 0` dengan satu `slotVariant` global.
3. **Story Hilang / Kacau:** `EVTSYSTEM_Process` belum direplikasi penuh (baru subset kecil dari ~70 opcode), dan map NPC/spawner gagal muncul benar akibat salah parse `MAP_LoadLayer`.
4. **Pemilihan Karakter di Awal Rusak (`game_app.cpp`):** Tidak ada Main Menu asli (`Continue`/`New Game`), `input.attack` tidak edge-triggered (berisiko double-trigger `Title -> ClassSelect -> startNewGame`), tombol `B: BACK` tidak punya handler, sprite preview merender `animIdx = 0` dengan 1 `slotVariant` yang tidak terkalibrasi dan keluar dari kotak `120×136`, serta `ci.desc` terpotong paksa per 42 karakter.
5. **UI 2nd Screen Kacau:** `main_rgds.cpp` saat ini menggambar UI generik baru tiap frame (tanpa `hud_bottom.cpp` lama & tanpa `computeBottomHudHash()`), tidak sesuai estetika *Carnia Grimoire* port lama yang terdokumentasi di Bagian 1–3.

### 8.3 Status & Lokasi Port Lama (`targets/rgds_plus_port_old_libary/`)

- Folder aktual di disk: `targets/rgds_plus_port_old_libary/` (bukan `rg_ds_plus_port_old_libary` di root). Isinya adalah **distribusi biner BananaOS port lama** (`inotia3/inotia3_rgds.aarch64`, `inotia3/screenshot.png`, `inotia3/log.txt`, `inotia3/saves/display.cfg`, `controls.cfg`, `hle/libgame.so`, `hle/game_assets.bin`, `Inotia3.sh`) — **tidak berisi source C++ `hud_bottom.cpp` lama**.
- Subsistem C++ reusable dari port lama sudah tersimpan di `targets/rgds_plus/src/`: `dual_screen.hpp/.cpp`, `ui_assets.hpp/.cpp`, `bitmap_text.hpp/.cpp`, `tile_renderer.hpp/.cpp`, `audio_manager.hpp/.cpp`, `input_rgds.hpp/.cpp`.
- Spesifikasi pixel-exact UI 2nd screen port lama (*Carnia Grimoire*, `1024×768`, skill 3×2 kanan dominan, Save State kiri, bar aksi bawah, 6-tab Pause sinkron, Quest Journal scroll, Map bersih anti-tumpuk tanpa tap-to-move, Display pixel-scaling, Help RG DS rapi, `computeBottomHudHash()`) sudah terdokumentasi lengkap di `PORTING_NOTES.md` Bagian 1–3 & `DESIGN.md` + referensi visual `targets/rgds_plus_port_old_libary/inotia3/screenshot.png`.

### 8.4 Audit Bug, Memory & Performa (RG DS Plus RK3566 / RAM 1 GB / BananaOS 0.8.1)

- `targets/rgds_plus/src/main_rgds.cpp:492`: memanggil `screen.present(true, true, ...)` + redraw penuh `1024×768` setiap frame dan `SDL_Delay(16)` tanpa `computeBottomHudHash()` dirty gating.
- `GameApp::spriteTexCache_`: tidak pernah dieviksi saat pindah map (risiko memory growth pada RAM 1 GB).
- `RgdsRender2D::drawTexture()`: pembagian float per piksel pada software loop `480×320` + belum ada caching ground map statis seperti `MAP_DrawBase`/`GRP_ScrollLCD`.

---

## 9. Fase 2–5: Eksekusi Perbaikan 1:1 Engine/Visual & Migrasi UI Port Lama

### 9.1 Perbaikan 1:1 Engine & Visual (Terverifikasi dari `libgame.so`)
- **`MapData::parse` (`engine_core/src/shared_assets/asset_formats.hpp/.cpp`):**
  - 1:1 `MAP_LoadBase` (`@0x9182c`): 12-bit tile ID (`<= 0x05B2`), `attrGrid` (`hi >> 4`), flag terrain khusus `0x40`.
  - 1:1 `MAP_LoadLayer` (`@0x91574`): perbaikan kritis `uint8_t layerCount` (sebelumnya salah dibaca `uint16_t` sehingga `layer[0]` dianggap `features[]`), dispatch 6-way `entryType 0..5` ke `layerTiles`, `shadowTiles1`, `shadowTiles2`, `topTiles`, `mapFeatures[0..3]` (+ `flipH`), `mapNpcs` (`0xA0` box, `0x4A` well, `0x74` skip), `mapMonsterSpawns`, `mapWeathers`.
  - 1:1 Portal (`@0x929a0`): batas `<= 32` dan bit `0x80` di `attrGrid`.
- **`WorldMap` (`engine_core/src/world/world_map.hpp/.cpp`):**
  - Baked static ground texture (Pass 1–4: base + `ShadowTile1`/`MapFeature L1` shadow-filtered + `LayerTile` + `ShadowTile2`/`MapFeature L2` shadow-filtered) -> 1 draw call per frame.
  - Pass 5 (`collectYProps`): `mapFeatures[0]` Y-sorted dengan anchor `flipH`.
  - Pass 6 (`renderOverlayLayers`): `topTiles` di atas semua entitas.
  - Screen shake (`triggerShake`/`renderCamera`) dan penghapusan kotak portal debug kuning.
- **`CollisionGrid` (`engine_core/src/world/collision.cpp`):**
  - 1:1 `MAP_IsBlockingByPixel` (`@0x92528`): footbox `±6px` (4 sudut), clamp `[8, map-8]`, dan perbaikan typo `tryY.x >= 0`.
- **`SpritePack` & `GameDatabase` (`sprite_pack.hpp/.cpp`, `game_database.hpp/.cpp`):**
  - 1:1 `SNAANI_Create` (`@0x9fd26`): `compChunkIdx` pada offset `entry + 1` (sebelumnya `+2`), `frameDx`/`frameDy`, `frameFlags & 0x40`.
  - 1:1 `SNAFRAME_Create` (`@0x9ffe2`) + `FRAMELAYER_DrawEx` (`@0x9ff04`): rotasi `p[1]*10` deg, `alphaPct = (p[9]&0x1F)*10`, negasi `ox`/`frameDx` saat `entityFlipH`, alpha-over compositing.
  - `decodePaletteById()`, `packByName()`, `animTypeInfo()`, `imagePackName()`, `resolveCharacterCostume()` (1:1 `CHAR_CalculateCostumePartsIndex` `@0x76590`).
  - Offset `MONDATABASE` (`+0x17`, `+0x18`, `+0x19`, `+0x1d`) dan `NPCINFOBASE` (`+0x03`, `+0x04`, `+0x05`, `+0x07`).
- **`RgdsRender2D` (`targets/rgds_plus/src/rgds_render2d.cpp`):**
  - Fast Path A (1:1 integer blit) & Fast Path B (16.16 fixed-point, nol float di inner loop), serta `std::fill_n` uint32 untuk `drawRect` opaque.
- **`GameApp` (`engine_core/src/core/game_app.hpp/.cpp`):**
  - Edge-triggered `prevAttack_`/`prevBack_`/`prevMenu_`: `A` selalu next dialog di cutscene, `B` cancel chat NPC di luar story, `Start` toggle Pause Menu.
  - Spawning NPC & monster langsung dari `m*.dat` (`mapNpcs`, `mapMonsterSpawns`).
  - Preview `ClassSelect` terpusat & word-wrap, sinkronisasi Pause Menu 1st screen (tanpa EXP bar di 1st screen), timed `ActiveBuff` tick, screen shake on crit, bounded `spriteTexCache_` (clear saat pindah map + batas 512).

### 9.2 Migrasi UI 2nd Screen dari `Inotia-3-RG-DS-Plus-Port-Master`
- **Referensi repo lama:** `https://github.com/JRMIA15/Inotia-3-RG-DS-Plus-Port-Master` (`engine/src/hud_bottom.hpp`, `hud_bottom.cpp`, `main.cpp` untuk `computeBottomHudHash`).
- **File baru di `targets/rgds_plus/src/`:**
  - `native_hud_types.hpp` — struct UI murni bebas HLE.
  - `native_hud_adapter.hpp/.cpp` — binding langsung ke struct native `GameApp` (HP/MP/LV/EXP bar hanya di 2nd screen, active buff berdurasi saja, counter item real-time, quest journal dengan nama target monster/item & progres spesifik, portal map ter-deduplikasi per `destMapId`, tanpa kode kriptis & tanpa tap-to-move).
  - `hud_bottom.hpp/.cpp` — migrasi desain *Carnia Grimoire* 1024×768 (skill 3×2 kanan dominan, Save State kiri, 6-tab Pause sinkron, party switcher di Skill, Display pixel-scaling, Language EN/FR, Help RG DS).
- **`main_rgds.cpp`:** Menggantikan seluruh UI generik sementara dengan `HudBottom` + `computeBottomHudHash()` dirty redraw (`presentTop()` + `canPresentBottom()`/`presentBottom()`), config `display.cfg` & `controls.cfg`, serta frame pacing non-busy-wait.

### 9.3 Item `UNVERIFIED` (Belum Ditebak, Butuh Disassembly/Testing Lanjutan)
- Format biner `save%d.dat` asli (`SAVE_Save` `@0x9e48d`, `SAVE_Load` `@0x9e859`, `SAVE_UnMerge` `@0x9eaf9`) — saat ini masih memakai `I3NS` v2.
- Sisa ~50+ opcode `EVTSYSTEM_Process` (`@0x87b45`) dan timing cutscene otomatis.
- Formula exact `CHAR_*`/`ACTUNITBASE`/`BUFFUNITBASE` combat, crit, evade, dan skill execution.
- 83 fungsi `CHARBOSS_*` AI dan 36 fungsi `PARTY_*` AI.
- Recoloring runtime `CHARACTERCOSTUMEPALETTEBASE` (139×2B) dan math blend persis `GRP_MakeFilter`.



## 10. Fase 2 100% & Perbaikan 4 Bug Handheld (Pre-Compile Checkpoint)

Status: **Fase 2 selesai 100% pada kode (belum di-compile, menunggu verifikasi user).**

### A. Penyelesaian Sisa Fase 2 (Sprite, Palette & Costume 1:1)
- `engine_core/src/assets/sprite_pack.hpp/.cpp`:
  - Menambahkan `CostumeSelection::slotPalette[20]` (default `-1`).
  - `RawSpritePack::decodeCompositeFrame()` kini memakai `decodePaletteById()` per-slot bila `slotPalette[slotGroup] >= 0`.
- `engine_core/src/shared_assets/game_database.hpp/.cpp`:
  - Memperbaiki bug `animTypeInfo()` yang sebelumnya salah membaca `r[5]`/`u16(r+6)` langsung dari Tabel 39 (`ANIMATIONTYPEBASE`). Kini menggunakan `resolveAnimDef()` yang membaca `startDefIdx`/`defCount` dari Tabel 39 lalu mencari `packId` dan `animBaseChunk` di Tabel 40 (`ANIMATIONDEFINEBASE`).
  - Menambahkan `costumePaletteId()` (1:1 `CHAR_GetCostumePaletteID @0x74794` via `CHARACTERCOSTUMEGROUPBASE` Tabel 33 + `CHARACTERCOSTUMEPALETTEBASE` Tabel 35).
  - Menambahkan `npcEquipmentFromAbility()` (Tabel 50 `NPCABILITYBASE`) dan `weaponAnimMaskForItem()`.
  - Memperbaiki `classStarterInfo()` agar stat `CHARCLASSBASE[4..8]` tidak lagi dibagi 2 (1:1 `SELECTCLASS_DrawStat @0xbc1c0`) dan memakai showcase gear dari `NPCABILITYBASE` NPC `390..395`.

### B. Akar Masalah & Fix 4 Bug Tes Handheld
1. **Black bar sebagian pada map:**
   - `m10` (`384×928`), `m134`/`m7`/`m8` (`320×320`), dan `m9` (`336×320`) lebih sempit dari viewport `480×320`. Lerp kamera tanpa snap awal dan shake yang tidak di-clamp memunculkan tepi hitam.
   - Fix: Menambahkan `WorldMap::snapCamera()` (dipanggil saat `startNewGame` & portal transition), menghapus lerp drift di `updateCamera()` (1:1 `MAP_GetValidFocusX/Y @0x91fb8/@0x91fe0`), meng-clamp `renderCamera_` integer-snapped terhadap shake, dan menggambar border frame hangat bila map lebih kecil dari viewport.
2. **Stutter tidak rapi:**
   - `main_rgds.cpp` memanggil `buildNativeHudState()` 2x/frame, mengalokasikan `LivePartyState` di dalam loop, dan tetap menjalankan `SDL_Delay` meski `isDrmDual()` sudah tersinkron ke vblank. `GameApp::render()` juga mengalokasikan `std::vector<DrawableProp>` tiap frame dan membersihkan seluruh `spriteTexCache_` sekaligus di atas 512 entri.
   - Fix: Satu instance `partyState`/`uiSnap` di luar loop, throttling rebuild HUD 2nd-screen ke 200ms (5 Hz) bila tidak ada mutasi state, skip `SDL_Delay` saat `screen.isDrmDual()`, reuse `renderProps_`, dan LRU-style stale eviction (`lastUsedFrame`) pada `spriteTexCache_`.
3. **Movement karakter masih salah:**
   - Enum arah di rewrite sebelumnya (`0=left,1=right,2=up,3=down`) terbalik dari `libgame.so` (`0=DOWN,1=LEFT,2=UP,3=RIGHT` sesuai `UTIL_GetDirectionFrame @0x11FF1B = [0,1,2,1]`). Gerak diagonal tidak dinormalisasi (+41% terlalu cepat), `CollisionGrid::moveWithSlide` belum memiliki corner-assist (`CHAR_MoveAsBlock`), dan `input.attack` yang ditahan terus memicu dialog NPC.
   - Fix: Menyamakan enum `facing` 1:1 untuk hero/ally/monster, normalisasi vektor diagonal, menambahkan corner-assist nudging di `collision.cpp`, `moveSpeed = 90.0f`, dan memicu `interactNearestNpc()` hanya pada `attackJust`.
4. **Pemilihan role awal masih salah:**
   - Sebelumnya menampilkan 1 karakter di atas background title dengan stat `/2` dan potion awal yang keliru (`itemId=6` di slot 1).
   - Fix: `ClassSelect` kini me-load & merender stage `m134.dat` (`classSelectMap_`), menampilkan keenam kelas dalam satu baris horizontal (`(i+1)*(vpW/7)`) dengan showcase gear `NPCABILITYBASE`, stat mentah `CHARCLASSBASE[4..8]`, dan `startNewGame()` memberi `5x Healing Potion (S)` (`itemId=5`) di slot `5` (1:1 `GAME_StartNewGame @0x8a2ce`).

### C. Item `UNVERIFIED`
- `CHAR_GetAttr(0x25)` (modifikasi kecepatan jalan oleh buff/debuff/status efek).
- Rumus exact RGB565 `GRP_MakeFilter` untuk shadow pass (saat ini masih menggunakan silhouette gelap semi-transparan).
- Seluruh subsistem Fase 3 (`EVTSYSTEM_Process`, combat/skill/buff lanjutan, AI, `QUESTSYSTEM_*`, dan format binary `save%d.dat`).

### D. Rencana Pecahan Step-by-Step Fase 3 (Setelah Compile Fase 2 Disetujui)
- **Fase 3A:** `EVTSYSTEM_Process` (opcode cutscene/dialog, spawn NPC/monster event, transition map).
- **Fase 3B:** Combat, Stat Formula, Skill (`ACTDATABASE`), & Active Buff/Debuff.
- **Fase 3C:** Enemy/Party AI & `QUESTSYSTEM_*` (progress, drop quest, reward, chain link).
- **Fase 3D:** Binary Save/Load (`save%d.dat` kompatibel penuh dengan ukuran struct, endianness, & checksum asli).


## 11. Fase 3A — Paritas 1:1 `EVTSYSTEM_Process` & Story Engine (Pre-Compile Checkpoint)

Status: **Fase 3A selesai pada kode (belum di-compile, menunggu verifikasi user).**

### A. Perbaikan & Fitur yang Diimplementasikan
1. **`QuestManager` 4-State Parity (`QUESTSYSTEM_pState`):**
   - [quest_manager.hpp](file:///d:/Inotia%203/engine_core/src/story/quest_manager.hpp) & [quest_manager.cpp](file:///d:/Inotia%203/engine_core/src/story/quest_manager.cpp):
     Menambahkan `questState(questId)` (`0=none, 1=active, 2=ready-to-turn-in, 3=completed`) dan `setQuestState(questId, newState)`.
2. **`EventVm` 1:1 dengan `libgame.so`:**
   - [event_vm.hpp](file:///d:/Inotia%203/engine_core/src/story/event_vm.hpp) & [event_vm.cpp](file:///d:/Inotia%203/engine_core/src/story/event_vm.cpp):
     - Memperbaiki index `startCmd` di `EVTSYSTEM_LoadEvent @0x86b04`: **0-based direct index** (`cmdCur_ = startCmd`, tanpa `- 1`).
     - Menulis ulang `EVTSYSTEM_CheckCondition @0x87138` untuk seluruh `type 0..8` menggunakan `param32 = u32(cr + 2)`.
     - Menulis ulang `EVTSYSTEM_Process @0x87b44` dengan dukungan opcode lengkap (`0,1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16,17,18,21,24,25,26,27,30,31,32,33,34,35,36,37,40,41,42,43,44,45,46,48,49,52,54,55,56,57,58,61,62,65,66,67,68,69,72,73,76,77`) serta respeksinya terhadap tabel `EVTCMDBASE` (Tabel 57) saat `skipDialogs == true`.
     - Mendukung `triggerEventById(evId)` untuk opening event `0` dan chaining `op 44`.
     - Mendukung dialog pilihan (`op 52` via `CHOICEBASE` Tabel 60) dan narasi tengah layar (`op 45`/`72`).
3. **Integrasi `GameApp` & Fix Render Fase 2:**
   - [game_app.hpp](file:///d:/Inotia%203/engine_core/src/core/game_app.hpp) & [game_app.cpp](file:///d:/Inotia%203/engine_core/src/core/game_app.cpp):
     - Menghubungkan semua callback `EventCallbacks` baru (termasuk `onPrologueBlock`/`onSwapMainPlayer` agar Lucio tersimpan utuh selama prolog Lasiel, `onSetCameraTile`/`onFocusActor`, `onPartyInclude`/`Exclude`, `onGiveItem`/`onRemoveItemOrGold`, `onShowTip`, `onPartyBuff`, `onStopBgm`).
     - Memperbaiki typo kompilasi `Rgba{...}` -> `Color{...}` di `ClassSelect`.
     - Menyambungkan `getAnimSprite()` dengan `UTIL_GetDirectionFrame = [0,1,2,1]` dan `flipH = (facing == 1)` di `render()` untuk party member.
     - Menambahkan UI pilihan (`events_.choices`), narasi tengah (`events_.isCenterNarration`), dan toast tip (`eventTipToast_`).

### B. Item `UNVERIFIED` / Lanjutan Fase 3B–3D
- **Fase 3B:** Combat formula lanjutan, skill `ACTDATABASE`, dan efek buff/debuff terhadap stat.
- **Fase 3C:** Enemy/Party AI lanjutan dan `QUESTSYSTEM_*` (`QUESTDROPBASE`, reward, chain link).
- **Fase 3D:** Binary Save/Load `save%d.dat` yang 100% kompatibel dengan format asli.


## 12. Fase 3B–3D — Formula RPN, Combat/Skill/Buff, AI & Quest, serta Format Binary `save%d.dat` (Pre-Compile Checkpoint)

Status: **Fase 3B, 3C, dan 3D selesai pada kode (belum di-compile, menunggu verifikasi user).**

### A. Fase 3B — Formula RPN, Stats, Skill & Buff (`CAL_Calculate @0x73db0`)
- [stats_formula.hpp](file:///d:/Inotia%203/engine_core/src/combat/stats_formula.hpp) & [stats_formula.cpp](file:///d:/Inotia%203/engine_core/src/combat/stats_formula.cpp):
  - Menambahkan `evalInotiaFormula(rpn, a, b, c)` 1:1 dengan `CAL_Calculate @0x73db0` & `CAL_GetType @0x73d54` (`+`, `-`, `*`, `/`, `%`, `^`, signed literals, division-by-zero guard).
  - `nextExpForLevel()` kini memakai formula `FORMULABASE[0]`: `"a2*40 15a*+aa*20/+10/+15 3a*+*"` (Lv.1 -> 126 EXP, Lv.10 -> 1755 EXP).
  - `computeStats()` memakai kurva dasar `FORMULABASE[17]` (HP) dan `FORMULABASE[22]` (MP) serta modifier buff/debuff (`buffAtkPct`, `buffDefPct`, `buffCritBonus`).
  - `computeDamage()` memakai kurva mitigasi `STATATTRBASE[1]`: `"1000a*a1000+/"` (per-mille, cap `750`).
- [game_database.hpp](file:///d:/Inotia%203/engine_core/src/shared_assets/game_database.hpp) & [game_database.cpp](file:///d:/Inotia%203/engine_core/src/shared_assets/game_database.cpp):
  - Menambahkan `formulaText()`, `monsterDropTable()` (`QUESTDROPBASE` + `MONSTERDROPBASE`), dan `itemBasePower()`.
- [game_app.cpp](file:///d:/Inotia%203/engine_core/src/core/game_app.cpp):
  - `recomputePartyStats()` memperhitungkan `ActiveBuff` (`+15% ATK/DEF, +8% CRIT` atau `-15%` untuk debuff).
  - `castShortcutSlot()` kini menerapkan `sk.buffId`, heal party member dengan HP terendah, auto-face target, screen shake pada AoE, serta membedakan potion HP/MP dan ukuran `(S)/(M)/(L)`.

### B. Fase 3C — AI & `QUESTSYSTEM_*`
- [entity.hpp](file:///d:/Inotia%203/engine_core/src/combat/entity.hpp): Menambahkan `spawnPos`, `wanderTimer`, dan `wanderDir`.
- [quest_manager.hpp](file:///d:/Inotia%203/engine_core/src/story/quest_manager.hpp) & [quest_manager.cpp](file:///d:/Inotia%203/engine_core/src/story/quest_manager.cpp):
  - `onMonsterKilled`, `onItemChanged`, `onTalkNpc`, `onEnterMap` kini mengembalikan `bool` saat quest berubah ke Ready (`complete = 1`).
- [game_app.cpp](file:///d:/Inotia%203/engine_core/src/core/game_app.cpp):
  - `dealDamageToMonster()` memakai `monsterDropTable()` (`QUESTDROPBASE` hanya drop bila ada quest aktif yang membutuhkan item tersebut, `MONSTERDROPBASE` memakai `chancePct`).
  - Notifikasi `"Quest objective complete!"` via `eventTipToast_` saat objektif selesai.
  - Cleanup `flipH` monster (`m.facing == 1`) dan `dirOffset` party (`UTIL_GetDirectionFrame = [0,1,2,1]`).

### C. Fase 3D — Format Binary Asli `save%d.dat` (`ENCRYPT_Process2 @0x069e10`)
- [native_save.hpp](file:///d:/Inotia%203/engine_core/src/rpg/native_save.hpp) & [native_save.cpp](file:///d:/Inotia%203/engine_core/src/rpg/native_save.cpp):
  - Tabel 256-byte `ENCRYPT_GetKey` exact dari `libgame.so @0x11fa91`.
  - `encryptInotia3Buffer()` & `decryptInotia3Buffer()` dengan verifikasi 3-byte trailer `[encSum, seed, plainSum]`.
  - `saveOriginalSaveDat()` & `loadOriginalSaveDat()` dengan 7-block directory (`Information`, `Player`, `CharacterAll`, `Inventory`, `Quest` 2-bit state, `Event` 1-bit `EVTSYSTEM_pEventState` + `CHARLOCSYSTEM`, `ETC`).
- [game_app.cpp](file:///d:/Inotia%203/engine_core/src/core/game_app.cpp):
  - `slotExists()`, `saveSlot()`, `loadSlot()`, dan `deleteSlot()` kini mendukung `.i3ns` (lossless) sekaligus ekspor/impor `save%d.dat` (terenkripsi 1:1).

### D. Item `UNVERIFIED`
- Sub-field opsi enchant/gem acak di dalam `SAVE_SaveItem` legacy `save%d.dat`.
- Slot mercenary cadangan di luar 3 slot party aktif.
- Script AI spesifik boss (`CHARBOSS_ProcessAIOnCombat`).
- Modifikasi kecepatan jalan dari buff/debuff (`CHAR_GetAttr(0x25)`).


## 13. Perbaikan 7 Bug Kritis 1:1 Terhadap `libgame.so` (Build & Native Check PASS)

Status: **PASS** — `inotia3_native_check` (5/5) lulus dan cross-compile `inotia3_rgds.aarch64` (`2.6M`) selesai tanpa error.

Perbaikan tambahan saat verifikasi build/test:
- [dual_screen.cpp](targets/rgds_plus/src/dual_screen.cpp): Melebarkan buffer scratch `srcXrgb` dari `DualScreen::kGameW` (480) ke `1024` (dengan guard `srcW > 0 && srcW <= 1024`) dan `rowBuf` ke `2048` di `blitRgba2xToXrgb()` dan `blitRgbaLutToXrgb()` agar aman untuk viewport `512x384`.
- [native_check.cpp](engine_core/tests/native_check.cpp): Menyesuaikan verifikasi `ev[0]` agar memeriksa 5 narasi tengah pembuka (`op=45`, `speaker == ""`) lebih dulu sebelum memajukan dialog ke `op=2 opHi=2 a=283` (`speaker == "Lasiel"`).
- [game_app.cpp](engine_core/src/core/game_app.cpp): Memanggil `quests_.onMonsterKilled(m.refId, db_)` di `killAllMonstersForTest()` agar progres `Q13` (`qs == 2`) ikut terpenuhi sehingga `ev[1]` terpicu sesuai kondisi `EVTCONDBASE`.

Hasil verifikasi:
- `[1/5] Assets OK: tables=88 tiles=1485 decodedTiles=128 decodedChars=128 monPacks=5/5 heroPx=440 npcPx=438 portrait=221x282`
- `[2/5] World OK: map=Ruined Village size=24x58 portals=3`
- `[3/5] Story OK: ev[0] speaker=Lasiel persistentNpcs=29 ev[1] dialog="Tell me! Where did you take the vill..."`
- `[4/5] Combat & I3NS v2 OK: mp 1142->1132 completedEvents=2 persistentNpcs=29`
- `[5/5] Quests OK: rewardGold=150 rewardExp=300 nextQuest=0`
- Binary AArch64: `targets/rgds_plus/dist_bananaos/ports/inotia3/inotia3_rgds.aarch64` (`2.6M`)

1. **Sprite Karakter, Kostum, Animasi & Monster Fase Awal (`sprite_pack.hpp/.cpp`, `game_database.hpp/.cpp`, `game_app.hpp/.cpp`):**
   - `GameDatabase::resolveCharacterCostume()` ditulis ulang 1:1 dengan `CHAR_CalculateCostumePartsIndex @0x076591` (flag `cr[0]`, arm variant offset `+14`, hat overlay slot 3 vs full helm `headHideMode == 2`, default weapon/offhand).
   - `GameDatabase::classStarterInfo()` memakai `displayInfo = 0` (`CHAR_MakeDisplayInfo @0x07587c`) + gear showcase `NPCABILITYBASE` `390..395`.
   - `GameDatabase::portraitIconForChar()` memperbaiki urutan kelas (`2=Rogue(17)`, `3=Shadow Hunter(16)`, `4=Priest(18)`, `5=Arch Mage(19)`).
   - `GameDatabase::resolveAnimDefForChar()` ditulis ulang 1:1 dengan `CHAR_FindAnimationDefine @0x077234` (`tr[2]` 1-byte count) dan `CHAR_CheckCondition @0x076904` (`CONDITIONBASE` Table 8).
   - `GameDatabase::monsterStats()` memperbaiki `costume.fill(-1)`, mapping `MONSTERCOSTUMEBASE` (`@0x0765d2..0x076614`), `displayType == 4` (Irene `monId=13`), serta lookup `packIdx`/`animIdx` via `IMAGEFILEBASE`.
   - `GameApp::getEntitySprite()` & `getAnimSprite()` memakai `isGlobalChunkIdx = true`, `entityFlipH = (facing == 1)` (`CHAR_DrawEx @0x077cf8`), hash cache penuh (termasuk `slotPalette`), dan canvas monster `72x80`.
2. **Animasi Movement Karakter & Monster (`entity.hpp`, `game_app.cpp`):**
   - Menambahkan `animTimer`, `attackAnimTimer`, `isMoving`, `actorActionOverride`, `actorActionTimer` per entitas; memperbarui `m.prevPos = m.pos` sebelum pergerakan monster agar `isMoving` dan frame jalan `actionKind = 1` aktif.
3. **Black Bar World Map & Viewport Dinamis RG DS Plus / Android (`world_map.hpp/.cpp`, `dual_screen.hpp/.cpp`, `main_rgds.cpp`):**
   - Menambahkan `WorldMap::computeWorldView(vp)` dengan `viewH = 240.0f` dan uniform square-pixel zoom-in saat map lebih kecil dari rasio layar (menghilangkan black bar di 4:3 RG DS Plus maupun 16:9 / 20:9 Android).
   - `DualScreen` mendukung resolusi game dinamis `setGameResolution(512, 384)` dengan output exact `2x` fullscreen `1024x768` (tanpa bezel/black bar).
4. **Kamera Terkunci Setelah Cutscene (`game_app.cpp`):**
   - Menambahkan `GameApp::onCutsceneEnded()` yang selalu melepas `cameraOverrideActive_ = false`, memulihkan `mode_ = AppMode::Gameplay`, `fadeTarget_ = 0.0f`, dan `map_.snapCamera()`.
5. **Story, EventVm & Transisi Prolog ke Lucio (`event_vm.hpp/.cpp`, `quest_manager.cpp`, `native_save.hpp`, `game_app.cpp`):**
   - `EventVm` membaca `evFlags = er[7]` (unskippable bit 0), menambah `forceNew` (`op == 42 || op == 26`), memperbaiki dialog `opHi == 0` (Lucio), dan menangani `op 23/28`, `op 38`, `op 50/51`.
   - `QuestManager` melacak progres multi-objektif `objProgress[4]` sehingga `Q13`, `Q14`, dan `Q15` hanya selesai saat seluruh monster target dikalahkan.
   - `onPrologueBlock` dan `onSwapMainPlayer` memuat/memulihkan data `Lasiel` (`NPCABILITYBASE[283]`) <-> `Lucio` (`savedMainHero_`) secara utuh, dan `onSpawnActor` menangani `actorType == 0` (Lucio).
6. **Pause Menu 1:1 Aset Asli + Logic C++ Native (`sprite_pack.hpp/.cpp`, `inventory.hpp/.cpp`, `game_app.cpp`, `native_hud_adapter.cpp`):**
   - Memuat `UI.png.jpg`, `UI1.png.jpg`, `UI2.png.jpg`, `Quest.png.jpg`, dan `UI3.pngi.jpg` (dengan guard `recSize <= 64` untuk `portrait7.pngi.jpg`).
   - Merender `renderPauseMenu()` memakai rect terverifikasi dari `IMGSYS_GetLoc` (`UI1[0..11]`, `UI1[16..25]`, `UI1[39..40]`, `UI2[1..3]`, `UI2[19..22]`, `Quest[14/15/35]`, `Item1/Item2`, `skillicon.png`, dan mini-portrait `UI3`), lengkap dengan navigasi D-Pad/A/B/L2/R1 dan sinkronisasi 2nd screen melalui `pauseTab_`/`menuCharIdx_`.

### Item `UNVERIFIED`
- `CHARBOSS_DrawEx` (`displayType == 5` multi-part boss rendering).
- `CHAR_GetAttr(0x25)` (modifikasi kecepatan jalan dari buff/debuff).
- Formula blend RGB565 exact `GRP_MakeFilter` untuk shadow pass.
- Timing animasi jalan paralel `op 19/20` (saat ini dieksekusi berurutan).
- Kerning font bitmap vs `font.fnt` asli.
- Penyimpanan slot mercenary cadangan di luar 3 slot party aktif.


## 14. Paritas 1:1 World Map, Pause Menu & Battle/Skill State (Pre-Compile Checkpoint)

Status: **Seluruh perbaikan kode untuk 3 prioritas utama selesai (belum di-compile, menunggu verifikasi user).**

### A. Fokus 1: World Map 1:1 & Akurasi Posisi NPC
- [world_map.hpp](engine_core/src/world/world_map.hpp) & [world_map.cpp](engine_core/src/world/world_map.cpp):
  - Verifikasi `i_tile.dat.jpg` menunjukkan **358/1459 tile** memiliki `anchorX`/`anchorY` negatif (`[-15..0]`) dan **575/1459** berukuran trimmed `< 16x16` (`m10` memakai 299 tile ber-anchor, `m2` memakai 211).
  - Pass 1-4 (`bakeStaticGround`) dan Pass 6 (`renderOverlayLayers` / `topTiles`) kini memakai `SPR_Draw @0x0a06c0` exact: `dstX = tileX * 16 - img->anchorX`, `dstY = tileY * 16 - img->anchorY` dan ukuran aktual `tmeta.w x tmeta.h` (menghilangkan pohon/atap/kanopi melayang atau tergeser).
  - `flipH` pada `mapFeatures[0..2]` diperbaiki 1:1 dengan `SPR_DrawFlip @0x0a0b76`: `ax = w - 1 - anchorX` (sebelumnya `w - anchorX`, bergeser 1 px).
  - Y-sorting `OBJVIEWPOOL` disamakan dengan `MAPFEATURESYSTEM_Add @0x0930fa` & `MAP_DrawLayer @0x0908b0`: `sortKey = (footY << 8) | 1` untuk `MapFeature L0` dan `(lround(pos.y) << 8) | 2` untuk karakter/NPC/monster, diurutkan dengan `std::stable_sort` pada member buffer `drawList_` (tanpa alokasi heap per frame).
- [game_app.cpp](engine_core/src/core/game_app.cpp):
  - `populateMapEntities()` kini me-spawn NPC `m*.dat` di koordinat exact `{sp.x * 16.0f + 8.0f, sp.y * 16.0f + 8.0f}` (`facing = 0`) tanpa pergeseran `findNearestWalkable`, menghormati `hiddenMapActors_`, dan menerapkan override `persistentNpcs_` (1:1 `CHARLOCSYSTEM_Load @0x083704`).

### B. Fokus 2: UI & UX Menu Pause 1:1 (6 Tab + Sinkronisasi 2nd Screen)
- [game_app.hpp](engine_core/src/core/game_app.hpp) & [game_app.cpp](engine_core/src/core/game_app.cpp):
  - Edge-trigger `prevPageToggle_` (R1) dan `prevCycleParty_` (L2) untuk navigasi stabil.
  - **Status:** Perhitungan base+bonus+gear+buff memakai formula `STATUSBASE` (T11) dan `evalBuffEffect()` nyata; tombol `A` mengalokasikan `statPoints`.
  - **Equip:** Navigasi grid 2D (`2x4` equip <-> `4x3` bag), validasi syarat level dan class 1:1 `CHAR_CanEquipItem @0x07b684` (`ITEMDATABASE[+4]` & `ITEMCLASSBASE[+5]`) melalui `useOrEquipBagIndexForChar()`.
  - **Skill:** Navigasi grid 2D `4x2`, status belajar nyata (`entity.skillLevels`), gating level/SP lewat `CHAR_GetNeededLevelForSkill @0x077e54`, menolak bind skill terkunci.
  - **Party:** Switch leader dan refresh stat instan (`recomputePartyStats()`).
  - **Quest:** Scroll deskripsi panjang (`pauseQuestScroll_`) di dalam frame detail.
  - **System:** 6 opsi (`Save Slot 1..4`, `Load Slot 1..4`, `Game Speed`, `Language`, `Audio ON/OFF`, `Return to Title`).
- [native_hud_adapter.cpp](targets/rgds_plus/src/native_hud_adapter.cpp):
  - Sinkronisasi `learnedSkills` dengan `menuChar.skillLevel(actId)` nyata (bukan hardcoded `learned = true`).
  - Menandai shortcut skill terkunci sebagai `disabled`, mengisi `lowMp` dari `evalActManaCost(actId, slv)`.
  - Mengisi `dmg/def/magDef` item terpasang dan `selectedItem`/`compareSlot` saat tab Equip membuka bag, serta menambahkan `statPoints`, `skillPoints`, `pauseCursor`, dan `pauseDetailOpen` ke hash 2nd screen.
- [native_save.cpp](engine_core/src/rpg/native_save.cpp):
  - Menambahkan tail block backward-compatible pada `I3NS` v2 untuk menyimpan `statPoints`, `skillPoints`, `skillLevels`, dan `objProgress[4]` tanpa merusak save lama.

### C. Fokus 3: Mekanisme Battle, Formula & Sinkronisasi Skill State 1:1
- [stats_formula.hpp](engine_core/src/combat/stats_formula.hpp) & [stats_formula.cpp](engine_core/src/combat/stats_formula.cpp):
  - Menambahkan `utilCalculate()` 1:1 `UTIL_Calculate @0x0b1daa`.
  - Memperbarui `computeStats()` ke formula HP/MP/crit/evade `STATUSBASE` (Table 11).
  - Memperbarui `computeDamage()` ke 1:1 `CHAR_SuccessOnDefense @0x0784b4` (`EXPRESSBASE[1] = "100a*ab3+20*+/"`), level delta evasion `CHAR_Act_DD`, dan crit `1.5x` (`CHAR_GetCriticalDamage @0x0785d0`).
- [game_database.hpp](engine_core/src/shared_assets/game_database.hpp) & [game_database.cpp](engine_core/src/shared_assets/game_database.cpp):
  - Menulis ulang `actSkillMeta()` 1:1 dengan `ACTDATABASE` (T25) + `ACTUNITBASE` (T26) + `SKILLTRAINBASE` (T32): cooldown exact detik (`r+14`), jarak (`r[5]*8+16`), mana RPN `ACTDATA_GetMana @0x071840`, `trainId` di `r[22]` (bukan `buffId`), `buffId` nyata dari `ACTUNITBASE` `utype == 2`, dan `stunSec` dari `utype == 3`.
  - Menambahkan `evalBuffEffect()` (`BUFFDATABASE`/`BUFFUNITBASE`), `itemRecoverInfo()` (`ITEMRECOVERBASE` T18), `canEquipItem()`, `itemReqLevel()`, `itemClassMask()`, serta memperbaiki offset level item `r[4]` di `itemBasePower()`.
- [inventory.cpp](engine_core/src/rpg/inventory.cpp): `computeGearBonuses()` kini memakai `db.itemBasePower()` (menghapus placeholder `id % 12`).
- [entity.hpp](engine_core/src/combat/entity.hpp): Menambahkan `skillLevels`, `hitstunTimer`, `invulnTimer`, `stunTimer`, `knockbackVel`, `ActiveBuff::skillLevel`, dan `FloatingNumber::evade`.
- [game_app.cpp](engine_core/src/core/game_app.cpp): Seleksi target terdekat + prioritas arah hadap, `MISS` floating text, knockback & hitstun, invulnerability frame `0.25s`, stun visual, Priest heal AI & ally assist AI, monster leash `260px` & wander idle, serta cap `floatNums_ <= 32` dan `activeEffects_ <= 24`.

### Item `UNVERIFIED`
- `MAPFEATUREINFOBASE` solid-prop collision rect vs dekorasi non-blocking (`CHAR_IsBlockedFromMapFeature`).
- Script AI fase spesifik boss (`CHARBOSS_ProcessAIOnCombat`).
- Roll opsi enchant/gem acak pada `ITEMWEAPONBASE` / `ITEMDEFENSEBASE`.
- Blend RGB565 exact `GRP_MakeFilter` untuk shadow pass.
- Trajektori proyektil khusus (`CHAR_ProcessMultiShot`, `ArrowRain`, `CrazyRush`).

### Backlog (Sesi Berikutnya)
- Visual bubble dialog story yang belum muncul.
- Perbaikan menyeluruh sprite karakter di luar konteks layer/battle.
- Polesan minor tersisa pada sprite animasi jalan.


---

## 15. Fase 4: Visual Bubble Dialog Story 1:1, Sprite/Portrait Karakter 1:1, dan Polesan Animasi Jalan (Pre-Compile Checkpoint)

Status: **UNCOMPILED** (menunggu verifikasi sebelum kompilasi dan uji handheld).

### File yang Dimodifikasi
- `engine_core/src/assets/sprite_pack.hpp` / `engine_core/src/assets/sprite_pack.cpp`
- `engine_core/src/shared_assets/game_database.hpp` / `engine_core/src/shared_assets/game_database.cpp`
- `engine_core/src/story/event_vm.hpp` / `engine_core/src/story/event_vm.cpp`
- `engine_core/src/combat/entity.hpp`
- `engine_core/src/core/game_app.hpp` / `engine_core/src/core/game_app.cpp`

### Rangkuman Verifikasi 1:1 & Perbaikan
1. **Visual Bubble Dialog Story (`EVTSYSTEM_DrawDialog @ 0x086c9c`, `EVTSYSTEM_DrawTellCenter @ 0x086c50`, `DrawSpeechBubble @ 0x0ab69c`):**
   - `EventVm` kini mengekspos `activeSpeakerType`, `activeSpeakerId`, dan `activeDialogEmotion` (dari `op == 2` `param32 & 0x03u`), termasuk saat chat NPC di luar cutscene melalui `interactNearestNpc`.
   - `SpritePack` memuat seluruh `portrait0..portrait8` (termasuk `portrait8.png.jpg` untuk potret kelas) dan menyediakan `getPortraitPiece(sheetIdx, pieceIdx, ...)`.
   - `GameDatabase::portraitSpecForChar()` membaca `PORTRAITBASE` (Table 5, 53x11B) 1:1 dengan `CHARSYSTEM_FindPortrait @ 0x0844a4` & `Portrait_Draw @ 0x0c6060`, termasuk layer ekspresi `+8..+10` dan kasus khusus `row 5, emotion 3`.
   - `drawStoryDialog()` mengganti kotak dialog generik dengan aset asli: `UI3[22]` sebagai frame bawah, `UI3[20]`/`UI3[21]` sebagai tab pembicara, `Quest.png [6][64]` sebagai divider nama, dan `DrawSpeechBubble()` memakai `UI1.png` (`IMGSYS[2][55..60]`: 4 sudut 7x7, strip tepi, ekor `[59]` 10x14) yang terjangkar dinamis di atas pembicara dengan viewport clamping (RG DS Plus & Android-ready).
   - `A` selalu melanjutkan dialog (tidak auto-lock ke skip) dan `B` hanya membatalkan chat NPC di luar cutscene story.

2. **Sprite Karakter, Kostum, dan Pose Cutscene:**
   - `GameApp::getPartySprite()` menyatukan resolusi kostum & palet (`CHARACTERCOSTUMEBASE` + `CHARACTERCOSTUMEPALETTEBASE` + live `inventory_.equipped`) untuk Hero Lucio, Prolog Lasiel (`npc 283`), anggota party cadangan, dan preview Pause Menu.
   - `ClassSelect` kini menggambar bayangan asli (`i_ui.dat.jpg` chunk 154) dan menjangkarkan keenam karakter berdasarkan pivot kaki (`ax`, `ay`).
   - `onActorAction` (`op == 23/28`) mempertahankan `actionKind` asli dengan fallback aman ke `0` jika belum ada frame pose; `onAddEffect` (`op == 21`) menghormati `actorType` (Hero/Lasiel/Monster/NPC/Ally).

3. **Polesan Animasi Jalan:**
   - `RawSpritePack::decodeCompositeFrame()` memperbaiki offset flipH/flipV 1:1 `SPR_DrawFlip @ 0x0a0b76` menjadi `part.width - 1 - part.anchorX` dan `part.height - 1 - part.anchorY` serta tidak lagi menegasi `frameDx` (`CHAR_DrawEx @ 0x077d20`).
   - Bayangan kotak diganti dengan sprite bayangan asli `i_ui.dat.jpg` chunk `154` (16x12, `ax=7, ay=6`, alpha 50%, 1:1 `MAP_DrawLayer @ 0x09090a`).
   - Posisi render karakter, NPC, monster, dan bayangan di-snap dengan `std::round(...)`, tempo jalan disetel ke `8.0f` FPS, dan transisi berhenti / nabrak dinding memakai `stopGraceTimer` (`0.05s`) agar tidak flicker.

### Item `UNVERIFIED`
- Divisor tick-rate animasi jalan eksak di `GAME_Process` (saat ini memakai `8.0f` FPS sebagai pendekatan paling mulus dari 15 FPS / ~2 tick per frame).
- Indireksi `op == 21` (`EFFECTINFOBASE` Table 59) ke indeks animasi `i_effect.dat.jpg` (saat ini memakai `effectId` langsung).
- Pemetaan `actionKind` lanjutan pada `op == 23` selain `0` (stand) dan `2` (attack), yang fallback aman ke `0` bila tidak ada baris cocok di `ANIMATIONDEFINEBASE`.
