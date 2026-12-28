# Inotia 3 design system

## Android 0.1.1

The Android client draws the world and menus in native code. The original palette reference below also covers earlier web prototypes. Android uses bitmap labels, sprite atlases and touch hit regions.

- Keep the minimap, MENU and SYS together at the top left. Keep party portraits and HP/MP bars compact at the top right. Dialogue bubbles stay anchored to their speakers.
- Draw the stick, attack button and skill sockets with pixel edges, bronze highlights and a dark brown fill. Retain the floating movement area independently of the visible knob.
- Use MENU for paused character and adventure pages. Show the selected member on gear and skill pages. Dim the page behind details, and keep Close clear of text and borders.
- Use SYS for save slots, control settings and navigation. Keep destructive actions labelled and visually distinct. Browsing a save card must not change the checkpoint destination.
- Snap world sprites to physical pixels at 4× or 5×. Keep touch targets independent of world zoom. Decorative margins must not change playable terrain, exits or collision.
- Check compact screens, cutouts and both zoom levels. Verify touch actions against the drawn bounds after scaling.

See [Android setup](targets/android_phone/README.md) and [porting notes](PORTING_NOTES.md) for release behavior and test coverage.

### Android touch menu measurements

On the 1360 × 612 reference, the old 320-unit header and footer span ran from about y=77 to y=536, beyond the y=80 to y=532 panel. Keep the centered 0.75 transform and add a 10-unit rim around the content. Shared Status, Party and Quest use 480 units of content width. Inventory and Skills use the adaptive width. Draw the frame outside those bounds so the hit targets and text do not shrink.

Use slate #111722 for the translucent frame and #0D161F for read-only fields. Teal #183941 with #64D3C1 edges means actionable. A gold edge with stepped corners marks selection. Reserve red controls for destructive actions. Retain bitmap labels and bronze corners. Quest arrows use a dark outline and a light mint face for contrast against snow.

## Historical prototype reference

### Design Read
Reading this as: Zero-chrome edge-to-edge native PC/Android Action JRPG application with customizable MOBA/Dota click-to-move controls and a Carnia forged-iron/parchment System Menu + RE archive, dial ENERGY 2 / RHYTHM 2 / MOTION 2.

## Three Dials
- **ENERGY 2 (Balanced)**: Unobstructed native 100vw x 100dvh gameplay viewport without outer web chrome, paired with a structured double-beveled Carnia System Menu dialog.
- **RHYTHM 2 (Consistent with purposeful breaks)**: Gameplay owns 100% of the screen behind one discreet corner trigger; the System Menu uses a two-column command layout (stacking on mobile); the RE Inspector keeps a two-column archive grid.
- **MOTION 2 (Functional transitions)**: Ground click-to-move ripple feedback, toast ribbon auto-dismiss, and crisp button press states with full `prefers-reduced-motion` support.

## Verified Color System (WCAG AA/AAA Checked)

### Dark Theme (`[data-theme="dark"]` - Forged Iron, default)
- `--bg: #14110F` (deep forge charcoal, 16.00:1 contrast with `--text`)
- `--hud-bg: #1A1512` (floating corner pill & menu header surface, 15.41:1 contrast with `--text`, 8.99:1 with `--muted`)
- `--surface: #211C18` (weathered iron panel, 14.37:1 contrast with `--text`)
- `--elevated: #2D2620` (raised interactive tray, 7.40:1 contrast with `--muted`)
- `--btn-hover-bg: #3A3028` (interactive hover state, 10.94:1 contrast with `--text`)
- `--text: #F5ECD8` (warm parchment ink)
- `--muted: #C4B59B` (secondary label text, 8.38:1 on `--surface`)
- `--accent: #E5A93C` (tarnished Carnia gold, 9.02:1 on `--bg`, 8.68:1 on `--hud-bg`, 8.10:1 on `--surface`)
- `--on-accent: #14110F` (dark ink on gold CTA, 9.02:1)
- `--border: #94836B` (brass-iron frame edge, 4.93:1 on `--hud-bg`, 4.60:1 on `--surface`)
- `--danger: #FF8A7A` (warning/damage text paired with text label)

### Light Theme (`[data-theme="light"]` - Carnia Parchment)
- `--bg: #F4EAD5` (aged Carnia parchment, 14.68:1 contrast with `--text`)
- `--hud-bg: #F8F0DF` (floating corner pill & HUD parchment, 15.46:1 contrast with `--text`, 9.48:1 with `--muted`)
- `--surface: #FFF9EC` (bright scroll paper, 16.71:1 contrast with `--text`)
- `--elevated: #EADBC0` (inset stone tray, 7.88:1 contrast with `--muted`)
- `--btn-hover-bg: #DECBA8` (interactive hover parchment, 11.03:1 contrast with `--text`)
- `--text: #1F1812` (charcoal iron ink)
- `--muted: #4A3B2C` (sepia secondary label, > 7.88:1 across surfaces)
- `--accent: #854406` (burnished bronze CTA, 7.08:1 on `--surface`, 6.55:1 on `--hud-bg`)
- `--on-accent: #FFF9EC` (parchment ink on bronze CTA, 7.08:1)
- `--border: #7A6852` (parchment ink rule, 5.09:1 on `--surface`, 4.71:1 on `--hud-bg`)
- `--danger: #9E1C14` (crimson ink paired with text label)

## Typography & Radii
- **Display Font**: `'Cinzel', 'Palatino Linotype', Georgia, serif` (R-06 reason: classical fantasy RPG gravitas matching Inotia 3 lore without generic sans defaults).
- **UI Body Font**: `system-ui, -apple-system, 'Segoe UI', Roboto, sans-serif` scaled with `clamp()` for 200% zoom legibility.
- **Technical Monospace**: `ui-monospace, 'Cascadia Mono', Consolas, monospace` reserved strictly for telemetry pills, VFS file sizes, keycodes, and RE Inspector hex/CSV views.
- **Radii**: `2px` inventory/bevel slots, `4px` controls/buttons, `6px` JRPG menu dialogs (R-11 reason: angular forged-RPG geometry avoids generic rounded pills).

## Identity Motif & Purpose Decisions (R-31)
- **Single Focal Point**: Pure `#000000` edge-to-edge native game viewport (`Fit 3:2` or `Fill` screen) without webpage header bars or borders; only a single discreet top-right `Menu` trigger stays accessible on demand.
- **Native Custom Controls**: Desktop defaults to MOBA/Dota click-to-move (`Klik Kanan`) with `Q/W/E/R/D/F` skill slots, `A` attack, `S` stop, and interactive custom key rebinding inside `#sys-pane-controls`.
- **Icons**: Custom inline SVG icons (`stroke-width="2"`) paired with explicit Indonesian labels; zero emojis anywhere in the UI.
