# Skies of Arcadia Legends (GEAE8P / GEAP8P / GEAJ8P): static recomp notes

This repo is [ModernGekko-Template](https://github.com/ExpansionPak/ModernGekko-Template) applied to
Skies of Arcadia Legends (USA; the European disc since 2026-10-17, *The European release*). Releases:
[handoffs/HANDOFF-release.md](handoffs/HANDOFF-release.md) (current: v0.10.0-beta). DolRecomp translates `main.dol` to C; ModernGekko (Dolphin-derived,
GPL-3) provides video, audio, disc and input. The matching decomp lives separately in
`../SkiesOfArcadiaLegends-Decomp` and supplies symbol names.

## Running

The disc isn't copied: `extracted/SkiesOfArcadiaLegends` is a symlink to the already extracted
disc in `../GameCube-Research/targets/SkiesOfArcadiaLegends/disc` (same `sys/` + `files/` layout
`make extract` produces). Recreate it on a new machine with:

```sh
mkdir -p extracted
ln -s /path/to/extracted/disc extracted/SkiesOfArcadiaLegends
```

Then:

```sh
make run GAME=SkiesOfArcadiaLegends
```

or run the built module directly with a project-local user directory:

```sh
lib/ModernGekko/build/moderngekko-run --game extracted/SkiesOfArcadiaLegends \
  --module "$(cat build/modules-llvm-pgo-gp/GEAE8P/active-module.txt)" --user-dir build/user
```

That is the WSL module for the **unpatched** DOL (LLVM + PGO, see *Platforms*) and `tools/play.sh`'s
default. A module linked before the gather-pipe patches (late 2026-10-06), including `make run`'s
`build/modules`, is refused at load with "native module was rejected: CPU state size mismatch" until it is
rebuilt.

The game with the recomp's features (widescreen, camera, options; *The player build*) runs from the
patched DOL with a module built from that same DOL. Released: game patch **ws32**, in **v0.82.0-beta**
(2026-10-22; `patches/game/README.md` has the history): ws31 (Drachma's victory pose, issue #9, *Battle
screen plane*) and ws32 (two more cutscene shots, issue #10, *Cutscene shots framed for widescreen*) on
top of 0.81's ws30; `build/game/GEAE8P-ws32` / `GEAP8P-ws32` / `GEAJ8P-ws32` in the `pal60` worktree,
WSL static module `build/ws32`. Older notes for this paragraph: on `dev` since 2026-10-18 **ws24** (*HUD placement*, on top of ws23's Continue fix, *Memory card
auto-load*; `build/game/GEAE8P-ws24` / `GEAP8P-ws24`, WSL modules `../skies-aspect/build/us-genhud/module-linux`
and `build/eu-gen24/module-linux`, no PGO); ws23 was built for Android (`build/game/GEAE8P-ws23` /
`GEAP8P-ws23`, `build/android/apk/skies-ws23-2026-10-17.apk` on the debug test app); the desktop trees
below are still ws22. On Windows `build\game\GEAE8P-ws22` with `build\modules-llvm-pgo-ws22b\gGEAE8P_recomp.dll`
(European: `build\modules-llvm-eu-ws22b`, no PGO; dev runner `lib\ModernGekko\build\moderngekko-run.exe`)
or the branded release (`Skies of Arcadia Legends.exe`, *Launcher and release*); on WSL
`build/game/GEAE8P-ws22` / `GEAP8P-ws22` with `build/us-gen22/module-linux` / `build/eu-gen22/module-linux`
(no PGO) and the EGL-enabled runtime `lib/ModernGekko/build-egl/moderngekko-run` (through
`tools/play.sh`: it caps memory; see *Known issues* on the 10-11 whole-VM OOM), or a release build
configured with `REGIONS="us eu"` (`lib/ModernGekko/build-release-linux`). A release build refuses any
DOL but its pinned ws22 output. On Android the branded app imports the player's disc: the Retroid runs
the **0.9.1 release app** (`com.skiesofarcadia.recomp`, the user's data; 0.10.0-beta installs over it,
ask first) and the debug test app (`org.dolphinemu.dolphinemu.debug`) for dev APKs (now ws23, both
games: `build/android/apk/skies-ws23-2026-10-17.apk`; ws22 `skies-ws22-2026-10-17.apk` and with the
European module `skies-ws22eu-2026-10-17.apk`); handoffs/HANDOFF-android.md.

### Controller and keyboard (2026-10-17)

No profile needs copying any more. In Skies (GEAE8P / GEAP8P) the runtime gives controller 1 a
keyboard layout beside the controller's on the first start (`Core/SkiesInput.cpp`), so a fresh user
directory plays from the keyboard; the launcher does the same when it creates or upgrades the profile
(`tools/launcher_controls.cpp`). Default keys (README *Controls*): W A S D stick, Space / Left Shift =
A / B, F / R = X / Y, Tab = Z, Q / E = L / R, Enter = Start, I J K L = C-stick, arrows = D-pad,
**Esc = the settings menu**. Any button or key changes in the launcher's **Settings → Controls** or
in game under **Controls → Button mapping**.

- What the player gets, the profile format, "Always Connected", controller 1 following the pad in
  use, the hotkeys and the A / B rule: *Keyboard and button mapping* (under *The player build*).
- The old Dolphin keyboard profiles in `config/` (`GCPadNew.keyboard.ini` X11, `GCPadNew.keyboard.windows.ini`
  DirectInput; X / Z / C / S face buttons, arrows on the stick) still work: on the first start their
  bare keys are qualified with the keyboard and the controller layout is added.
- WSL has no `/dev/input`, so a USB pad isn't visible to the Linux build; the keyboard comes through
  X11 / XInput2 (an X11 session or XWayland on real Linux).

On the Retroid the app maps its built-in controller (`Android/1/Retroid Pocket Controller`): L1 (or
R1 on a fresh profile) is Z, L2 / R2 are L / R, the right stick is the C-stick, Select opens the menu.
Android's input backend names a gamepad's axes by their MotionEvent id (`Axis 0` / `1` left stick,
`11` / `14` right stick, `15` / `16` D-pad hat, `22` / `23` triggers) and its buttons `Button A`,
`Button L2`, `Start`, `Select`; SDL-style names (`Left Y+`, `Pad N`, `Trigger L`) don't exist there. The
branded app writes the Android names itself when the profile lacks them (*Known issues*, "Only the
face buttons worked in Skies Recomp"); Button mapping shows them as "Left stick up", "L2" and so on.

L3 / R3 (Invincible) aren't GameCube buttons: they're the `Invincible` hotkey in `[SkiesHotkeys]`
(`` `Thumb L` | `Thumb R` `` on SDL, `` `Button L3` | `Button R3` `` on Android), so Button mapping can
move it or give it a key. The other added controls (*Controls the recomp adds*) use GameCube buttons
and follow the profile.

**Testing input by hand** (details in `docs/handoffs/HANDOFF-input.md`): automation (`drive.py`) feeds
the GameCube pad directly and bypasses the bindings, so test bindings with real events. WSLg: `xdotool
keydown/keyup` (XTEST) reach the focused window only (`--window` events are ignored by SDL), and other
sessions' game windows take focus, so check `xdotool getwindowfocus` before each key. Windows:
`SendInput` with scan codes while the game window is in the foreground (`C:\dev\SkiesInput\build\input-test22.ps1`).
Retroid: `adb shell sendevent /dev/input/event8 ...` (the built-in controller, writable by the shell's
`input` group; BTN_SOUTH 304, EAST 305, NORTH 307, WEST 308, TR2 313, SELECT 314, START 315, THUMBL 317,
`ABS_X` 0, `ABS_HAT0Y` 17); adb's `input keyevent` comes from the "Virtual" device, which the game
doesn't treat as a controller or keyboard.

### Scripted runs (automation)

`tools/play.sh [LOG] [--load-state FILE]` runs the module memory-capped (`systemd-run`
`MemoryMax=8G`, so a runaway run dies alone instead of taking the WSL VM with it) with
`--automation-dir build/auto`. `tools/drive.py` then feeds it pad input, screenshots and savestates:

```sh
tools/play.sh &
tools/drive.py wait:30 shot:/tmp/title.png tap:a wait:3 hold:main_x=1:20 save:/tmp/s.sav status
```

Automation input goes through Dolphin's input overrider, so it reaches the game whatever
`GCPadNew.ini` says; it can't press the real controller's L3 / R3 (only GameCube pad fields).
`press:k=v` holds fields until `release` while other commands run (camera checks); `config:SYS.SECTION.KEY=V`
sets a setting live; `peek` / `poke` read and write guest memory (over adb too). `speed:30` averages the reported speed over 30 s and prints the slowest and fastest
second (`SPEED_TRACE=1` prints each second, with a `wall=` timestamp for lining it up with profiles). With `ADB_AUTO` set, the same script drives the Android build over adb (see *Android*). Screenshots are full-resolution PNGs written asynchronously; `drive.py` waits
for the file to stop growing.

### Standard test state

**All testing and measurement starts from `build/savestates/01-opening-cutscene.sav`** (the
opening cutscene on the Valuan ship, made 2026-10-05), so numbers stay comparable across sessions:

```sh
tools/play.sh build/bench.log --load-state build/savestates/01-opening-cutscene.sav --mute &
```

Loading takes ~16 s before the game runs (`frame_count` jumps to ~3,850); attach profilers or start
sampling after that. The states are tied to the **extracted** disc layout (`extracted/` →
`sys/` + `files/`): a run that boots the disc image instead reads the wrong data at the next
scene transition. Windows and Android boot the same folder, and Android runs the four states with
`tools/bench-android.sh`. Later states sit beside it (`02-first-battle`, `03-valuan-ship-field`,
`04-valuan-ship-later`; `05-save-point` and `06-save-menu` are for memory-card tests, see *Known issues*;
the full list is under *Test tools and savestates*). Savestates hold game RAM: they stay in gitignored `build/` and are never
committed. They hold guest state, so they should survive module rebuilds of the same DOL; remake
them if the DOL changes.

**Run `moderngekko-run` from `lib/ModernGekko/build/`.** It finds Dolphin's `Sys/` (fonts, and the
`GameSettings/GEA.ini` that forces single-core for Skies) next to its own executable. A copy
elsewhere logs "Trying to access Windows-1252 fonts but they are not loaded", runs dual-core and
hangs on a gray screen, while still reporting a plausible speed. To A/B two runtime builds, put
both binaries in that directory.

To dump every frame instead: put `[Movie] DumpFrames = True` in `build/user/Config/Dolphin.ini` and
`[Settings] DumpFramesAsImages = True` in `build/user/Config/GFX.ini`; frames land in
`build/user/Dump/Frames/`. Remove them afterwards (it's slow).

## The player build (settings, menu, save states, save import, camera, options, release; 2026-10-10 / 12)

What a player gets on top of the game, and where each piece lives (save states: *Save states and auto-save* below; bringing saves in: *Importing saves*; keyboard and remapping: *Keyboard and button mapping*; the European disc and the Dreamcast music: *The European release* and *Dreamcast music*; HD texture packs: *HD textures*; the Japanese Dreamcast art: *Uncensored*). The game side is the DOL
patch **ws22** (`build/game/GEAE8P-ws22`, SHA-1 `ac40e5cf`; European `GEAP8P-ws22`, `55ab3d55`; history in `patches/game/README.md`), shipped in v0.10.0-beta;
the frontend side is `recompcore-skies-settings.patch` (`VideoCommon/SkiesMenu.cpp`,
`Core/SkiesSettings.cpp`) and `moderngekko-local.patch` (launcher, runner). Plans and session logs:
[handoffs/HANDOFF-settings.md](handoffs/HANDOFF-settings.md). Research: the decomp's `docs/widescreen.md`,
`docs/camera.md`, `docs/qol_cheats.md`.

### Android: a second controller (2026-10-22)

The Android profile names one device (`ensurePadProfile`: the first gamepad with a stick, the built-in
one on a handheld), and desktop's controller-follow (`SkiesInput::Follow`) took only SDL devices, so on
Android a Bluetooth pad connected later did nothing (Reddit: an Odin 2 docked to a TV). `Follow` now
takes Android gamepads too (`Axis 0+` and `Button A`, the names the profile's bindings use, which every
standard Android gamepad reports), and switches to one by its buttons only, since some pads' axes rest
away from 0. Checked on the Retroid Pocket 5 with a DualSense Edge: both ways. The D-pad is bound to the
hat axes (`Axis 15` / `16`); a pad that reports its D-pad as keys (`Up`, `Down`, ...) would need those added.

### Controls the recomp adds

| Input | Where | What it does |
|---|---|---|
| Esc, or the controller's Back / View (Android: Select) | anywhere | the settings menu (the `Menu` hotkey, since 0.10) |
| Hold Z, press Start | anywhere (also in battle, however long Z is held first) | the settings menu (L / R or Up to the tab bar: tabs; D-pad / stick choose, Left/Right or A change, B / Start close); its Saves tab saves and loads states |
| Hold Z + C-stick up/down | towns, dungeons, world map | tilt the camera |
| Hold Z + R / L (analog) | towns, dungeons, world map | zoom out / in |
| Hold Z + C-stick left/right | world map | turn the camera around the ship (eases back behind when let go); in towns it's the game's own turn |
| F1 | the menu shut, a keyboard, the key not bound to something else | quick save to the menu's slot |
| F2 | the same | asks "Press F2 again to load slot N" with the save's date; a second press within 3 seconds loads it |
| Tap Z | battle | battle speed Normal -> 2x -> 3x -> 4x -> Normal (message on screen, saved) |
| Hold Z, press X | field (game mode 6 outside a ship battle: cutscenes, towns, dungeons, world map) | field speed Normal -> 1.5x -> 2x -> 3x -> Normal (message on screen, saved); neither button reaches the game until both are let go |
| Tap Z | elsewhere | the game's own Z (minimap on foot, Map / To Bridge / Save on the world map), sent on release |
| Y | the world map's map view, the cursor on a known place | fast travel (*World map minimap and fast travel*); Y reaches the game otherwise |
| L3 or R3 | anywhere | Invincible on / off (message on screen, saved); the `[SkiesHotkeys] Invincible` hotkey, not a GameCube button, so Button mapping can move it or give it a key |

Z is held back from the game until it's clear what it's for (released alone: a late tap; with Start:
the menu; with the C-stick or triggers: the camera); where the camera can't move and outside battle
it's passed on after 150 ms. The game's own controls per mode (C-stick and triggers turn the camera on
foot, climb / descend on the world map, X status, Y first person or map, Start skips battle scenes) are
in the decomp's `docs/camera.md`. B + X + Start held for half a second is the game's soft reset.

### Settings

`[Skies]` in the user directory's `Config/Dolphin.ini` (`Core/Config/SkiesSettings.cpp`), applied live:

| Key | Values (default) | Applied by |
|---|---|---|
| `Widescreen` | 1 = 16:9, 2 = Match screen (the window's shape, 4:3 to 32:9), 0 = original 4:3 (not set: 1, or 0 full screen on a 4:3 screen, menu.cpp `PictureChoice`) | `Core/SkiesSettings.cpp` -> `ws_config.display_aspect` (0x80002A08) and Dolphin's aspect |
| `Hud` | 2 = at the picture's edges, 3 = in a centred 21:9 area, 1 = in a 16:9 area (a narrower picture keeps its own edges), 0 = the original 4:3 layout (2) | `Core/SkiesSettings.cpp` -> `ws_hud_aspect` (0x80002E9C: 0, 64:27, 16:9, -1) |
| `FrameMode` | 0 = 30 fps, 1 = 60 fps interpolated (first boot: the old switches); 2 = Display refresh, an in-between picture for every refresh (the new engine only; the Dolphin engine treats it as 1) | `FrameInterpolator::RequestEnabled`; new engine: `interp60.cpp`, `video.cpp` *FrameMode 2* |
| `Smooth30` | new engine, Windows and Linux: 1 with `FrameMode` 0 = "30 fps, smooth" (0) | `video.cpp` `VideoSetSmooth30` (*Smooth 30 on Windows*, at the end) |
| `MaxFrameRate` | new engine, FrameMode 2: at most this many pictures a second (0 = the display's rate; no menu row) | `video.cpp` `DisplayPeriod` |
| `CameraControl` | 1 = hold Z to move the camera, 0 = the game's only (1) | `SkiesMenu.cpp` -> `cam_input` (0x80002EC0) |
| `MouseCamera` | new engine, desktop: 1 = a click takes the mouse for the camera, 0 = off (0) | `menu.cpp` (namespaces `mouse`, `camera::ApplyMouse`) |
| `ControllerLight` | new engine: 0 = left alone, 1 = a colour light follows the game (field / world map / battle), 2 = fixed (`FieldLight` everywhere) (1) | `menu.cpp` `ControllerLight` -> Aurora's `PADSetColor` |
| `LightBrightness` | new engine: controller RGB LED brightness in percent: 25, 50, 75, 100 (100) | `menu.cpp` `ControllerLight` |
| `MenuLight` | new engine: controller RGB LED while the in-game menu is open: 0 = keep, 1 = dim (25%), 2 = off (0) | `menu.cpp` `ControllerLight` |
| `LowHpLight` | new engine: 1 = pulse red in battles on foot when a party member is at 25% HP or lower, 0 = off (0) | `menu.cpp` `ControllerLight` |
| `FieldLight` | new engine: field (and Fixed) RGB colour: 0 = Original, 1 = Sky, 2 = Red, 3 = Amber, 4 = Green, 5 = Purple, 6 = Silver (0) | `menu.cpp` `ControllerLight` |
| `WorldMapLight` | new engine: world map RGB colour: 0 = Original, 1 = Blue, 2 = Red, 3 = Amber, 4 = Green, 5 = Purple, 6 = Silver (0) | `menu.cpp` `ControllerLight` |
| `BattleLight` | new engine: RGB colour in battles, on foot and in ships: 0 = Original, 1 = Red, 2 = Amber, 3 = Green (0) | `menu.cpp` `ControllerLight` |
| `Encounters` | percent of the encounter chance: 0, 25, 50, 100, 200, 400 (100) | `SkiesMenu.cpp` -> `qol_input` (0x80002EA0) |
| `Exp`, `Gold`, `MagicExp` | percent of what battles give: 0, 50, 100, 200, 300, 400 (100) | same |
| `ItemDrops` | percent of the chance that a beaten enemy leaves an item: 100, 500 = more often, 10000 = always (100); the new engine only | `menu.cpp` `qol::WriteDrops` (*Item drops*, at the end) |
| `WorldView` | 1 = the world map is drawn from almost twice as far, 0 = the game's (0); the new engine only | `menu.cpp` `qol::WriteWorldView` (*Draw distance*, at the end) |
| `BattleSpeed` | 1-4 (1) | same |
| `FieldSpeed` | percent: 100, 150, 200, 300 (100) | same (ws26: `QOL_SPEED_FIELD` and the speed in quarters in the speed word) |
| `Invincible` | 0 / 1 (0) | same |
| `AutoSave` | minutes between auto-saves: 0 (off), 5, 10, 15, 30 (10) | `SkiesMenu.cpp` (namespace `autosave`) |
| `Language` | European disc only: 0 English, 1 German, 2 French, 3 Spanish (0); at the next boot | `SConfig::GetLanguageAdjustedForRegion` (*The European release*) |
| `TextFont` | the letters' font: 0 the game's, 1 Clean, 2 Book, 3 Round (0); the new engine only | `sharp_text.cpp` (*Text font*, at the end) |
| `DreamcastMusic` | 1 = the Dreamcast music, 0 = GameCube (0); needs the import | `Core/SkiesMusic.cpp` (*Dreamcast music*) |
| `DeckTuning` | 1 = the Steam Deck tuning where it applies, 0 = off (1); at the next start | `standalone/src/deck_profile.cpp` (*Steam Deck tuning*) |
| `MuteInBackground` | new engine, desktop: 1 = mute audio while the game window is unfocused, 0 = off (0) | `menu.cpp` `MenuVolume` |
| `Uncensored` | 1 = the Japanese Dreamcast models and textures, 0 = the GameCube's (0); needs the Eternal Arcadia import; per file from its next load | `DiscIO/SkiesUncensor.cpp` (*Uncensored*) |

The bindings and the `Menu` / `Invincible` hotkeys are in `Config/GCPadNew.ini` (`[GCPad1]`,
`[SkiesHotkeys]`; *Keyboard and button mapping*).

The menu also changes Dolphin's own `GFX.ini` `InternalResolution` and `MSAA`, `VSync`, `ShowFPS`,
`HiresTextures` (HD textures, once a pack is imported), and `Dolphin.ini` `Volume`. On desktop the runner sets the resolution from the frontend's `config.ini` at
every boot, so a change in game is written back there too. Any key can be set from a script:
`tools/drive.py config:Dolphin.Skies.Encounters=0` (the first part is Dolphin's system name: `Dolphin`,
`Graphics` for `GFX.ini`, `GCPad`, ...; `GFX` is refused).

### The in-game menu

`VideoCommon/SkiesMenu.cpp`, drawn with ImGui in the on-screen UI and fed by `Pad::GetStatus`
(controller 1). Since 2026-10-11 (late night, user request) it looks like the launchers' Settings
windows: a rounded navy window over the dimmed game, **tabs** Saves (Save state, Load state, Auto-save),
Graphics (Picture, HUD, Frame rate, Resolution 1 / 2 / 3 / 4 / 6x, Anti-aliasing = the backend's MSAA modes,
Texture filtering, Anisotropic filtering, Scaling (since 2026-10-21, *Texture filtering, anisotropic
filtering, scaling*), HD textures (since 2026-10-17; Off with a hint until a pack is imported), V-Sync, Show FPS), Gameplay (Camera, Battle speed, Field speed, Encounters, Hold B, EXP, Gold, Magic EXP, Item drops, Draw distance, Invincible),
Language (since 2026-10-18; the European disc's four, a second A restarts the game in a new one), Sound (Volume, Mute in background on desktop), Dreamcast (since 2026-10-20: Music once a Dreamcast disc is imported, Uncensored once the game has converted files), Controls
(Stick dead zone, Rumble, Button mapping since 0.10, Controller light and, with a colour light connected, its colours and brightness, Speed shortcuts); each row a label, a value box (the selected one gold-edged
with arrows) and the launchers' one-line description; a hint line for the selected row. **L / R** (digital,
or the analog triggers most of the way) switch tabs from anywhere; **Up** from the first setting (or Down
from the last) puts the focus on the tab bar, like the launchers: the current tab gets the gold edge,
Left / Right switch tabs, Down or A go back into the settings. Up / Down choose, Left / Right or A
change, B or Start close (no Close row any more); Esc or a controller's Back / Select (the `Menu`
hotkey) open and close it too. **Button mapping** (2026-10-17) is a page of its own: a row per GameCube
input with controller and keyboard columns, A waits for the new button or key (Dolphin's
`InputDetector`, 6 s), X clears (not the controller's A / B), then Reset controller buttons / Reset
keyboard keys; B goes back. While the keyboard is the one in use the hints name its keys. Typeface: Segoe UI / Roboto (`/system/fonts`) / DejaVu Sans (since v0.95.5 also built in, for systems with none of them), added by
`SkiesMenu::LoadFonts()` from `OnScreenUI::Initialize` after the OSD font (which stays the default for
Dolphin's messages). Text size: the launchers' `[Skies] LauncherTextSize`. Layout: every length is a
constant in picture units (480 lines = 1), scaled to the picture and the text size and shrunk to fit,
with the window as tall as the tallest tab; nothing is measured from the previous frame, so the old
pulsing (a font size flipping 35 <-> 34 px on the Retroid, fixed 2026-10-11 by a cap) can't happen. The
game keeps running and sees a released pad while it's open; changes are staged and applied and saved
when it closes. Same code on Windows, Linux and Android. Checked on Windows (tabs, the tab bar from Up,
change + close + save, window captures) and on the Retroid (by automation: D-pad and R; by the user
after the controller profile fix: "it mostly works", the Up-to-tabs build installed 20:44 for their
look; "it works great now"; 10-11: "perfect"). On the Retroid the D-pad, stick and triggers first did nothing in the menu: not the menu, the
app's controller profile (*Known issues*).

### Keyboard and button mapping (2026-10-17, v0.10.0-beta)

Details, checks and what's untested: [handoffs/HANDOFF-input.md](handoffs/HANDOFF-input.md);
`patches/recompcore-input.patch` (`Core/SkiesBindings.cpp`, `Core/SkiesInput.cpp`, menu, the Win32 /
X11 window keys) and `moderngekko-local.patch` (`tools/launcher_controls.cpp`).

- **Keyboard** on Windows and Linux, with a controller or alone: W A S D stick, Space / Left Shift =
  A / B, F / R = X / Y, Tab = Z, Q / E = L / R, Enter = Start, I J K L = C-stick, arrows = D-pad, Esc =
  the settings menu. Each GameCube input's binding is `<controller terms> | <keyboard terms>`: the
  controller terms are unqualified, so they follow controller 1's device; the keyboard terms name the
  keyboard device.
- **Button mapping:** launcher Settings → Controls (a table: GameCube input, controller button,
  keyboard key) and the in-game Controls → Button mapping (Dolphin's `InputDetector`, so on Android
  too). The controller's A and B can be changed but not cleared.
- **Controller 1 follows the pad in use** (desktop): it moves to an SDL gamepad when its own device
  isn't connected, or when another gamepad is pressed while it has been idle 750 ms. Controller 1 is
  "Always Connected" (without it Dolphin drops the keyboard too while the profile's pad is unplugged).
  The launcher no longer needs a controller to start.
- **Hotkeys** `[SkiesHotkeys] Menu` (controller Back / Android Select, Esc) and `Invincible` (L3 / R3);
  `Version = 1` marks a profile that has had the keyboard layout added (a 0.9.x profile gets it once).
  A key the player unbinds stays unbound. Dolphin's own keyboard profile (the keyboard as `Device`,
  bare keys) keeps its keys, now qualified with the keyboard, and gets the controller layout.
- Shared code: `Core/SkiesBindings.{h,cpp}` (the inputs, defaults, each key's SDL / DirectInput / X11 /
  Android name, expression handling) is used by the runtime, the menu and the launcher.
- Steam Input on SteamOS (the report this was for) is still untried; a Steam Controller on Windows,
  started directly and through Steam, works in the launcher and the game (after 0.10.0-beta, below).
- The game window's developer keys (Space fast-forward, F-key states, Esc quit) are off in Skies;
  F11 and Alt+Enter switch fullscreen (in the new engine only since 2026-12-23, *The window* below).
- **After 0.10.0-beta (2026-10-17, `0e3a0cf`, `recompcore-controller-names.patch` + launcher):**
  - The launcher opens each gamepad for its name, as the game's SDL backend does. An opened Steam
    virtual gamepad is named from Steam's `SteamVirtualGamepadInfo` file (on SteamOS an untranslated
    key, `#SettingsController_SteamController`), an unopened one after its mapping; the mismatch made
    the launcher call the pad the game uses "(not connected)". `SkiesBindings::DeviceLabel` shows such
    keys as words; a saved device whose label matches a connected pad counts as that pad.
  - The launcher's home menu items need `ImGuiButtonFlags_EnableNav` (Dear ImGui 1.92 leaves
    `InvisibleButton`s out of pad navigation).
  - A profile without any controller binding gets the controller's layout (game `ControllerLayoutIfNone`,
    launcher `Upgrade`), and the launcher fills an empty `GCPadNew.ini` before a launch
    (`PrepareProfile`); before, a keyboard-only profile left the pad with nothing bound once controller
    1 moved to it. Details: [handoffs/HANDOFF-input.md](handoffs/HANDOFF-input.md) *Steam Controller*.

### Save states and auto-save (2026-10-11)

In the menu's first three rows, on every platform (Android had no player-usable states before):

- **Save state**: Left/Right picks slot 1-5 (the row shows when it was saved), A saves there and
  closes the menu.
- **Load state**: Left/Right picks the newest auto-save or slot 1-5; A asks "Press A again to load",
  a second A loads. Up/Down or a slot change cancels the question.
- **Auto-save** (`[Skies] AutoSave`, default every 10 min): when it's due, the next quiet moment
  saves: game mode 6 (towns, dungeons, world map), not during a ship battle (mode 6 on a map from
  500 to 599; the ship battle data pointer `0x8034727C` stays set after the first one, so it's no test),
  and the memory card untouched for 10 s (`CEXIMemoryCard::SecondsSinceLastAccess`, new; a state
  doesn't hold a card transfer in progress). Never in a ground battle, a battle that was due waits
  for the field. The newest three are kept.

Files, in the user directory's `StateSaves` (a romhack's in `StateSaves/romhack-<tag>`, *Romhacks*) with ModernGekko's names (`Core/SavestateLayout.h`):
`state-skies-slot1.sav` .. `slot5`, `recovery-skies-<date>-<time>.sav` (pruned with
`PruneAutomatic`), and imported ones `state-skies-import-<date>-<time>.sav` (*Importing saves*). The launcher lists the same directory (Dolphin's `lastState.sav` undo backup is
now left out) and has a **Continue** button that boots the newest state, whatever wrote it, or, since
2026-10-11, the newest memory card save when it is newer (*Memory card auto-load*). Saves and
loads run as host jobs (`Core::QueueHostJob`): the host thread pauses the emulation at a safe point,
where a load from inside the game's pad read would not be safe. Dolphin leaves the memory card's
contents out of states (unless a movie is recorded), so loading a state never rolls back a
memory-card save. A state from one build usually loads in the next (`recompcore-restore-boot-dol.patch`),
but not always (states from before late 2026-10-07 don't), so memory-card saves stay the real saves.

Checked (2026-10-11): Windows (`tools/states-test-win.sh`, dev runner, ws13): menu save in a battle, load
from the world map brings the battle back, no auto-save during 80 s of battle, auto-save every minute
on the world map with three kept, one A doesn't load and two do, 1.000x throughout; the release
runner boots a recovery file with `--load-state` (what Continue passes). WSL (ws10 module): menu save
and load. Retroid (`skies-ws13c-states-2026-10-11.apk`): save in battle, load, the 18-row menu fits,
auto-save costs one second at 0.94-0.99x (a hitch of a few frames, caught up the next second).
- **Saved in the dark (2026-12-30):** the game darkens its picture after 9,000 pictures without input. A state made then (auto-saves go on
  in the open pause menu) came back dark until the first input. After a load whose count stands at 9,000, `LightenIdlePicture` (`state.cpp`) sets it to 0
  and the game lightens the picture itself. Nothing else is changed, the file neither. `SKIES_STATE_LIGHTEN=0`: off.
  **[run]**, Pocket 5 (USA, Europe), Thor (Japan) and Linux (all three): with 0 the picture stays dark after the load, without it it's light again. On Linux a save
  made in the light loads as before. **[not run]:** Windows, macOS.
- **The size limit (2026-12-24):** a state holds the EFB copies at the internal resolution, so it grows with it: 57 MB without them,
  99 MB at 6x with the four shadow masks, 142 MB at 6x when the game also keeps one full-colour copy of the screen. That copy is there
  from about 1.5 s before a world map battle to its first moment, and again at its end (EU disc), not in the middle of one (6x, USA:
  69 MB); a player's old state held one too. v0.95 allowed 256 MiB for a state's buffers on every device, so a save above 128 MB was
  refused ("Couldn't save the state"), and so were big older states (a player's of 268 MB). Checked at 6x, 1.5 s before a world map
  battle: refused with 256 MiB, saved (142 MB) with 1 GiB. The limit is now an eighth
  of the memory, 256 MiB to 1 GiB (`StateBudget`); `SKIES_STATE_BUDGET_MIB` sets it.

### Camera control (DOL ws11, 2026-10-11)

`patches/game/camera.c` wraps the camera manager's call to the shake function (`0x8022D910`): in the
manager's mode 2, while it follows the field camera object (`0x80302F18`, shared by towns, dungeons and
the world map), the eye is turned around the object's look-at point (Vyse, or the ship) by the offsets
the frontend writes to `cam_input`. The game's camera object is never written, so its logic and
camera-relative movement don't change. Limits: on foot the camera stays between the game's camera and
Vyse (no higher than the game's eye, no further than its distance, pitch -40 to -1 degrees), because
rooms have low ceilings and the game has no camera collision (a looser first version went through the
Valuan ship cabin's ceiling); on the world map pitch -35 to +25 degrees, zoom 0.6-2x. First-person look
and battles are untouched. Checked on Windows and the Retroid: `tools/camera-test-win.sh`, 60 fps at
1.00x.

**European and Japanese discs (ws33, 2026-10-22, review D1).** Until ws33 the patch's tilt, zoom and
world-map orbit did nothing on those discs: `FIELD_CAMERA_EYE` was written `0x80302F94u`, and the suffix
kept `gamepatch.py`'s address pattern from translating it, so `cam_view` compared the manager's eye
source against the USA address (Europe `0x80306614`, Japan `0x80302A14`). The hook was installed, so the
frontend's check passed. Turning with the C-stick still worked there: that is the game's own camera.
`gamepatch.py`'s pattern now takes a suffix (and an untranslated address stops the build, so only the
tables' identity entries pass through). Checked on WSL (JIT, European disc, a cold boot into a card
save in P. Isle Underground, Z + C-stick up + L for 1.2 s): `cam_input.applied` 0 on ws32, 51 on ws33.
The USA DOL is byte-identical to ws32; the Japanese one differs in the same halfword, by its table
(not run: no Japanese module on WSL).

**Japanese Continue's card work (ws34, 2026-10-22, review D9).** The Japanese `fn_801A4070` (at
`0x801A4204`) stores the `EA_LEGEND_EXTRA #00`-`#02` probe's bit mask at work +0x270, and the Japanese
load and save screens allocate 0x274 bytes of work (`li r4, 0x274` at `0x801A23BC` / `0x801A24D8`;
USA and Europe 0x270). `autoload.c` allocated 0x270 on every disc, so a Japanese Continue wrote one
word past its heap block (the earlier tests passed, likely on the allocator's rounding). The size is
now 0x274 under `GAME_GEAJ8P`; `gamepatch.py` passes `-DGAME_<ID>` to every source. The USA and
European DOLs are byte-identical to ws33; the Japanese one differs in two bytes. Checked on WSL (JIT,
cold boot, `build/game/GEAJ8P-ws34`, the converted Japanese card files 2 and 3 in `build/user10`):
Continue done in about 6 s both times, no invalid reads.

### QOL options and Invincible (DOL ws12, 2026-10-11)

`patches/game/qol.c` / `qol.S`, all whole-call hooks (decomp `docs/qol_cheats.md`):

- Encounters: the encounter roll (`0x800C207C`) is remapped so the chance is scaled exactly; Off also
  clears the frames-since-battle counter.
- EXP / Gold / Magic EXP: the battle data is scaled once per battle right before the results read it
  (ground: `0x8006F5B8`; ship: `0x8015C6B4`), so the results screen shows what's awarded.
- Battle speed: the end-of-frame retrace waits (`0x801DC498`, `0x801DC4D8`) are skipped in battle
  (game mode 7). Music should keep its tempo (MusyX runs off the audio interrupt, not the frame loop;
  not listened to yet). The runtime turns frame
  interpolation off while a battle runs fast, and steps a battle down (to 2x at the lowest) when the
  emulation stays under 95% for 1.5 s.
- Spells and special attacks at normal speed (ws27, 2026-10-21, issue #7 and Reddit): a spell's or an
  S-move's sound is one pre-mixed stereo stream (`SOUND/KO00NN_L/R.dsp`, NN = the skill id, voice and
  effects together; an enemy special plays a voice stream, `B702NNNN`), and the action waits for it to
  end, so at speed the animation was over seconds before the sound (Cutlass Fury: animation 10.1 s at
  1x, 5.0 s at 2x, 2.5 s at 4x, the stream 11.6 s; at 4x the battle sat ~8.6 s). Speeding the sound up
  would mean the whole recording (pitch or a time-stretch): there are no separate effects to time.
  So `qol_fast` is false in a ground or deck battle while any unit's action task (`lbl_80309700[unit]`,
  the task's first word is its function) runs the party's spell / S-move action `fn_80085064` (the
  party dispatcher `fn_80086C68` puts it there for command types 1 and 2 in `lbl_80309174[unit]`,
  0x20 each: +0 type, +6 skill id) or the enemies' spell / special action `fn_80087074` (their
  dispatcher `fn_8008B9E0`, types 1 and 0xC; their AI `fn_8008A424` makes rule codes 500+ type 1 with
  id - 500, other codes type 0xC). Every enemy action then switches to `fn_80087054` (wait, then end);
  the party's S-move holds its step 13 until the stream ends. Always on (the user's choice), spells
  included; ship battles followed in ws28 (next entry). The frontend didn't know until ws28: its
  interpolation stayed held (30 fps at speed) and its overclock on. Measured on Windows (ws27 module,
  release runner): Cutlass Fury's animation 10.1 / 10.1 / 10.4 s at 1x / 2x / 4x, the stream ending 1.7
  s after it at each; Antonio's special (`19-retroid-antonio-start.sav`, unit 4, type 0xC, id 5) 7.3 s
  at 1x and at 4x; plain attacks keep the speed (enemy attacks 1.0 s at 4x, 4.2-6.3 s at 1x). Retroid
  Pocket 5 (test app, the Japanese game, `jp-03-worldmap-battle-start.sav`): Cutlass Fury's action
  ran about 12 s at 1x and 13 s at 4x (polled every 2-4 s), the rest of the 4x battle at 60 game
  frames a second, and the battle went on. Before,
  the earlier research (2026-10-21) found nothing by diffing memory because the test states needed
  Aika's command too before the round started. Tools: the game state read through automation `peek`
  (the task list from `*0x803475A8`, linked by +4; the command records; the stream channels), audio
  dumps (`[DSP] DumpAudio`).
- Ship battles' spells and special attacks at normal speed, at 60 fps (ws28, 2026-10-21): ship battles
  play no streams (**wrong, 2026-12-29:** they have 26 of their own, `F71000NN`, for magic, the repair kits and the waxes; every caller of the `KO` / `B702` battle streams is ground battle code), so their
  spells and specials are sound effects on a frame timeline that nothing waits for; at speed the
  effects ran behind the picture. A turn plays its phases on that timeline (`lbl_803472E0`, a float
  frame, 500 per phase; `lbl_803472DC` 1.0 while it plays), each phase's record (`lbl_803472A4`, 0x58)
  holding its windows: set-up from +0x8, the side acting first from +0xC to +0x14, the turn-around, the
  second side from +0x18 (the patch counts it from +0x14) to the end. `lbl_80306E38` holds the two
  sides' actions **in acting order** (0x90 each; 0x10 per action: +0 kind, +1 side, +5 weapon slot, +8
  id), so window k reads record k: a first version read them by side and slowed the enemy's Focus
  instead of Aika's Sacri whenever the enemy acted first (which side does changes from turn to turn).
  `qol_fast` is false while the acting side has magic (kind 5), a crew member's special (7), an enemy's
  special attack (8, ids 3-7: Hull Ram, Red Ray, Fist of Grendel, Boulder Throw, Stomp) or the party
  fires an S-Cannon (kind 4 from the slot holding the Harpoon Cannon 0x1AE or MoonStone Cannon 0x1AF;
  the party's weapons are at `0x803063F0 + 0x298`, 0x22 each, item id +0x12). Kinds and ids from the
  banner function `fn_80159D48`; decomp `docs/qol_cheats.md` *Ship battles*. The patch also sets
  `qol_normal_speed` (`0x80002BDC`, a `.late_bss_ws28` section after `.late_bss` in `cave.ld`, so the
  variables ws27 had keep their addresses) while a battle at speed plays one of these, ground or ship,
  and the frontend keeps frame interpolation on then (`recompcore-battle-specials.patch`); the
  overclock stays as the speed set it. While the speed holds interpolation off, the frontend now asks
  for off every poll: `SkiesSettings.cpp` asks for the Frame rate setting on every state load and
  option change, which had turned interpolation on in a fast battle (seen while testing). It comes
  back on only if it was on when the hold began or the setting changed meanwhile, so a device whose
  second EFB doesn't fit doesn't try again at every spell. Measured on Windows (release runner, ws28
  module) from a random encounter: from the Baltor state, the map changed to `me550a` (the Black
  Pirates; maps 550+ are the sky's random battles, no tutorial: the Baltor state's command menu is
  locked by Drachma's tutorial), saved as `ship550-magic.sav` with Aika's Magic picked
  (`C:\dev\SkiesUncensor\app\User`). Aika's Sacri, its window: 29.8-30.1 game frames a second at
  2x and 4x, whichever side acted first (both orders seen in four 2x runs); the enemy's Focus in the
  same phase 60 at 2x, 121 at 4x; the rest of the turn at speed; 1x unchanged (the flag never set).
  Interpolation (Frame rate 60): off at the fast battle, on for Sacri, off after it, staying off at
  the next command input. Ground battles unchanged: Cutlass Fury at 4x held normal speed for its whole
  action (14.8 s by 0.3 s polling), interpolation on for it. Not seen live: the S-Cannon (offered only
  on a phase marked C!, which came at random and not in the time tested), crew specials and the
  enemies' special attacks (the code path is the same comparison as magic). macOS (the Mac session,
  Apple Silicon, worktree from these commits, local codegen us/eu/jp: patched DOLs matching the
  dolpatches' outputs; USA run, Invincible, Frame rate 60, the same two states): Sacri's window 29-31
  game frames a second at 2x and at 4x, outside 57-66 (2x) and 116-122 (4x); interpolation off at the
  fast battle, on as the flag rose, off as it fell; Cutlass Fury at 4x the flag up ~14.3 s with
  interpolation on for it; 1x never set; fallback 0, smc_failed 0. Retroid Pocket 5 (the test app,
  ws28 test APK, the USA disc imported into it from `Download/skies.rvz` beside its Japanese one; the
  import's DOL `7af78727`; the same two states over adb): Sacri's window 31 game frames a second at 2x
  and 30 at 4x, the enemy's Focus after it 63 (2x) and 60 at "4x" (the device's limit, the frontend
  steps it down); interpolation on for 8.4 s / 8.1 s across the window; Cutlass Fury at 4x with
  interpolation on 14.5 s. The party acted first in both device runs.
- Field speed (ws26, 2026-10-20): the same waits skipped in the field (game mode 6: cutscenes, towns,
  dungeons, the world map; a ship battle counts as battle), when the frontend sets `QOL_SPEED_FIELD`
  (0x100) in `qol_input`'s speed word, which it does only outside battle (an earlier DOL takes the word
  for the battle speed and never sees the flag in a battle). With the flag the low byte is the speed in
  quarters (6 = 1.5x), and `qol_frame` gives each frame 2, 1 or 0 retraces from a budget (8 a frame,
  less the quarters for each retrace taken), so it averages 2 / speed: 1.25x is 1,2,1,2,2, 1.5x is
  1,1,2, 3x is 0,1,1 (the battle's whole steps come out as before: 2x 1,1; 3x 0,1,1; 4x 0,1).
  Normal / 1.5x / 2x / 3x (`[Skies] FieldSpeed` 100-300), Z+X cycles it (a Z tap in the field is the
  game's: minimap, world map menu). The step-down in the field works on the emulation speed smoothed
  over about half a second (Android's reading jitters by a few percent, and a mean of 0.97 never
  stayed under a line for 1.5 s): under 0.98 for 1.5 s it goes straight to the quarter that speed
  allows (quarters x speed, at least one less, normal at the lowest). It isn't judged for 3 s after
  a new map (loading stalls the emulation, 0.6x on the Retroid), starts over on every new map
  (`MAP_ID`), and after 30 s without a dip under 0.98 tries a quarter higher (quietly; a try that
  fails doubles the wait, up to 10 minutes), so a passing dip doesn't hold a whole map down (the
  world map is one map). Battles keep the old rule (0.95, a whole step, no retry). The emulated CPU
  is overclocked in the field from 1.5x: 1.25x, or speed - 1 above 2x (3x = 2.0: a world map frame
  takes about a retrace like a ship battle's; 1.5x stayed at 60 frames a second; at 1.5x without it
  the European world map's frames given one retrace spilled into a second, 37-43 game frames a second
  at full speed, 45.6 with it). Not at 1.25x, where the Retroid settles on the world map: there the
  clock cost it (its polling runs longer).
  Measured with `tools/qol-test-win.sh ... field` on Windows (release runner, ws26 PGO module, 1x):
  1.5x / 2x = 46 / 60 game frames a second at 1.00x on the world map (10) and the Valuan ship (03),
  2x also in the opening cutscene (01) and 07; 3x ~86 frames at 0.96x on the world map, ~84 on the
  ship (stepped to 2.5x): a desktop PC can't quite hold 3x in the field, hence no 4x. Battle speed
  2x / 3x / 4x unchanged (60 / 92 / 118). The CI package of `1e7e586` (Windows) the same, and with the
  European game 1.5x / 2x = 45 / 60 on the world map (eu-10) and in eu-07. A 3x start on the world
  map that dipped to 2.25x climbed back a quarter every 30 s to 3x. Retroid Pocket 5 (test app,
  `[Skies] FieldSpeed` 200, the Dreamcast music on): plain 2x ran 0.85x / 0.72x / 0.71x emulation
  (ship / world map / cutscene; the CPU thread at 90%, the video thread at 80%); with the final
  rules it settles at 1.5x on the ship and 1.25x in the cutscene within 4 s of the load, on the world
  map at normal and 1.25x 30 s later, all at 1.00x, and its tries at 1.75x on the ship came back
  after 3 s, the next one 60 s later. A 3x field speed into a 1x battle
  drops the overclock at the battle's start (the battle runs at 30 game frames a second). Thirteen
  Z+X presses during the opening cutscene's dialogue left it running, and A went on through it.
- Invincible: party HP, MP and Spirit refilled every battle frame (magic and S-moves cost nothing),
  damage to the party zeroed in the damage function `fn_8002DC14` (13 calls and a handler table entry);
  turning it off leaves the stats as they are. Members already knocked out (HP 0) aren't revived. Turned
  on while commands are chosen, the Spirit gauge fills at once but the party status box keeps the HP / MP
  it showed at the start of the turn until the round plays out (memory is full at once; the box isn't
  redrawn from the battle HUD panel during command input; decomp `docs/qol_cheats.md`).

Checked on Windows (`tools/qol-test-win.sh`): first battle EXP / gold / magic EXP 3 / 10 / 2+4 at Normal
and 12 / 40 / 8+16 at 4x; first battle from the world-map state after 29 / 20 / 8 s at 1/4 / Normal / 4x,
none in 60 s Off; deck battle 30 / 61 / 92 / 122 game frames per second at 1x-4x at 1.00x; Invincible
keeps Vyse at full HP where the run without it is knocked out. On the Retroid: 2x at full speed, 3x / 4x
reach only ~2.6x / 2.5x (0.85x / 0.65x emulation) so the cap settles at 2x; Invincible holds HP.
**Ship-versus-ship battles** (ws14, 2026-10-11) run inside field mode 6 on maps 500-599; qol.c and the
frontend count them as battle (`InShipBattle` in `SkiesMenu.cpp`, `qol_ship_battle` in qol.c).
Invincible zeroes the enemy's damage to the ship (`qol_ship_phase` around `fn_8014419C`) and refills
the ship's HP, the Spirit gauge and the crew's MP every frame; Spirit and MP show from the next turn,
since the command input works from what the turn began with. Battle speed skips the same waits, and
at 3x / 4x the frontend also overclocks the emulated CPU by speed / 2 (CurrentRun layer, removed when
the battle ends or slows down): a ship battle frame costs about a retrace of emulated CPU time, so
without it 3x and 4x stay at 2x. Checked on Windows from the Baltor savestate
(`17b-ship-battle-baltor-commands`, made with `tools/shipbattle-state-win.sh`): 30 / 59 / 92 / 116 game
frames per second at 1x-4x at 1.00x; Invincible keeps the Little Jack at 10000 HP (8140 after the same
turn without it); won the normal way, the battle goes on to Nasr with 410 EXP / 300 gold at 100% and
twice that at 200%. Ground battles unchanged (30 / 61 / 92, Invincible). Decomp `docs/qol_cheats.md`
*Ship battles*.

### Frame interpolation in 0.96.0-beta (issue 60)

The three changes in `interp60.cpp` affect how the host pairs recorded draws for extra frames.
The game patch and regional modules remain at ws69.

- Rixis. Check the moving camera in shot 9036F376 at offset +177. Compare the generated
  frame at 0.312 with both originals. A texture change alone cannot identify a matching wall.
- Grendel. Inspect AE916B93 at +29 and +30. Check the arm motion as well as the waist.
  Holding the pose together without blending the arms left two visible steps.
- Battle entry. Check party and enemy fades separately. A fighter can render in multiple
  passes, and a reused task can carry an earlier part number. Compare matched camera routes
  because the starting formation can change between launches.

### Sailing and local maps and fast travel (standalone host)

The Gameplay menu stores three settings under `[Skies]`. An absent `Minimap` selects 2 on the AYN Thor
and 1 for the corner elsewhere. Explicit choices take priority. A value of 0 keeps only the compass while
sailing. `MinimapPlaces` defaults to 1. `FastTravel` defaults to 0. No game patch or launcher changes.

- **Lower screen.** On an AYN Thor, `Minimap=2` requests the built-in Screen-2 presentation. The branded
  activity checks the display name, size, state and flags. It requires exactly one match and the game on
  the primary display. The window cannot take focus or touches. Only the game thread reads game memory.
  `ThorChart` receives the artwork on revision changes, then reads the ship, heading, cover and known pins
  at about 30 Hz. It draws simple dots and a solid grid. After 250 ms without an acknowledgement the
  corner returns. The window closes when the activity pauses, the chart hides or data is over 500 ms old.
- **On foot.** With Lower screen selected, the Thor also enlarges the local map in towns and dungeons
  where the game shows one. Start controls visibility. The active room
  supplies two 128×128 layers and the projection for the arrow. Static layers may be CMPR. An RGB5A3
  foreground must match the live exploration buffer. Missing, hidden or unrecognized maps clear the
  presentation. Compare both layers by content because a room or state load can reuse the same addresses.
  Negative revisions contain two consecutive square images, positive revisions contain the sailing chart.
  Zero closes the presentation. Only sailing uses the 14×12 cover grid, place markers and travel controls.
- **Upper display fallback.** The lower view acknowledges the drawn revision. Without a recent acknowledgement
  for this map, the original stays visible. On Thor, the CPU loop uses the game's hidden-map path for
  one dispatch at a time, including continuations during fog updates. The host restores the original
  visibility word before the next dispatch, input, interrupt or state request. It never hides the player's
  map by changing a saved preference. A change of task, room or placement requires a new acknowledgement.
- **Sailing artwork.** The host assembles a 448×384 chart from the player's corresponding `field/sekai2NN.mld`.
  The game thread resolves the filename before the worker starts. A state load can replace the file table.
  The worker owns the path and reads the full file independently. The chapter selects artwork and the
  saved chart byte at story offset `0x30` selects the projection. Debug chapter jumps can leave them out of sync.
- **The ship**: `fn_800EDF04`'s projection per stage (whole world: x = 232 - x / 37, y = 256 - z / 37, z wrapped from
  (-7200, -4800)). **Places**: the points at `0x802E2AC8` (29 per stage), known when event flag 1280 + i is set, with
  `fn_800EF634`'s exceptions (places 3, 4, 5, 26). Pins are the map view's (`ts004003`); Crescent Isle (20) is the emblem
  of `release/skies-logo.png` (`minimap_logo.inc`).
- **Cover**: the map view covers the squares not sailed to yet. 14 x 12 squares of 32 px, event flags 0x520 + k
  (k = 0 the bottom right square, then leftwards and up: k = (11 - row) * 14 + (13 - column)), which `fn_800EEBA0`
  copies to the table at `0x802E3038` as the world map loads. The minimap reads the flags live and draws the map view's
  parchment (`ts004000`, 32x32 RGB5A3) on each covered square, with the grid's lines (not its soft-edge pieces).
  Checked against the game's table and pieces (data + 0x74) with a pattern poked into the flags.
- **Shown** while the compass's task is in state 1, the compass isn't hidden (the byte at + 1 of what the task's +
  0x24 points to is 0, as the compass's draw checks, `fn_8016C36C` at `0x8016C8CC`: scenes set it), and the camera
  manager follows the field camera, so not in battles, cutscenes, the Z menu or the map view. It sits at the HUD's
  right edge (`ws_hud_aspect`).
- **Fast travel.** Y normally closes the game map. With travel enabled the host consumes it only on
  a known pin in the active cursor phase of a matching chart and chapter. The ship slot is resolved
  independently of the overlay, using the exact address for the disc. One press updates only horizontal
  position and heading. The target is 700 units short of the pin, facing it. Altitude is unchanged.
  This estimate does not check terrain or guarantee a safe arrival at every location.
- **The other discs**: the save data at `0x80310A1C` (USA) and `0x8031049C` (Japan), `0x8031409C` in Europe (each DOL's
  most built address; the first version had USA and Japan 0x10 too low, so no map showed there). The small-data
  pointers are r13 - 0x7670 (compass), r13 - 0x72D0 (ship) and r13 - 0x790C (world map data) in the USA and Japanese
  games, matched by the code around each European use; still checked by what they hold.
- Original contributor tests on the European disc (Linux, Vulkan on the CPU), from a late-game state warped to `me099a`: all 17 maps load;
  the ship and pins match the map view; fast travel to Maramba and Crescent Isle; 16:9, 4:3, 21:9 with the HUD in the
  16:9 area; 60 fps with the FPS counter; each setting; the headless build. After the review (2027-01-02): USA (a save
  brought over from the European game, warped to the world map) and Japan (a new game, warped there: all covered
  but the start) show the map; the cover matches the game's on the European disc; the compass hidden by hand hides the
  minimap too.

### Launcher and release (bring your own disc)

`tools\build-release-win.bat configure|build|package MODULE` builds the branded Windows release in
`lib\ModernGekko\build-release`: `Skies of Arcadia Legends.exe` (ModernGekko's launcher; `SkiesRecomp.exe`
before 2026-10-11) and `skies-run.exe`, user directory `%LOCALAPPDATA%\Skies of Arcadia Legends` (was
`SkiesRecomp`; the user's folder was copied over, the old one kept as a backup). `package MODULE
[VERSION]` makes the players' zip `build\SkiesOfArcadiaLegends-<version>-windows.zip` (+ `.sha256`; one
folder: exes, module, `Sys`, `patches\skies-widescreen.dolpatch`, art, app-local Visual C++ runtime,
README, COPYING, notices). Linux: `tools/build-release-linux.sh` does the same in
`lib/ModernGekko/build-release-linux` (launcher `SkiesOfArcadiaLegends`, user directory
`~/.local/share/Skies of Arcadia Legends`, a `.tar.gz`; checked on WSLg 2026-10-11). Those are the
defaults: since 2026-10-17 the player can move the folder or keep it beside the programs (*Data
folder* below). The launcher takes the player's disc image (RVZ, ISO, GCM, GCZ, WIA or CISO; see below),
extracts it, patches its `main.dol` with `release/skies-widescreen.dolpatch` (whole-file format
`moderngekko-dol-file-patch 1`, made by `tools/mkdolpatch.py`: it carries only the bytes that change),
checks the disc ID (GEAE8P, or GEAP8P with the European patch `release/skies-widescreen-eu.dolpatch`;
*The European release*) and the patched DOL's SHA-256 (pinned per region at configure), and boots;
`Skies of Arcadia Legends.exe --extract IMAGE` does the same without the window.

The launcher's look (2026-10-11 late night, the user's design calls, modelled on the N64 recomps'
RmlUi launchers): with `launcher-background.png` beside the exe (`release/launcher-background.png`,
copied by the bat's `build` step; the user's picture with its black right-hand strip cropped off) the
window opens at 1280x760, the art fills it (fitted to cover, cropped from the left so the characters on
the right stay in view) under a scrim that fades out to the right; at the top left "Skies of Arcadia
Legends: Recompiled" (gold) over the title; at the bottom left a menu: **Continue** (newest save state or
memory card save, when there is one) / **Start Game**, or **Select Disc** with its hint as the item's second line (picking a
disc imports it and starts the game), then **Settings** and **Exit**; the item under the mouse or the
keyboard / pad focus gets a gold bullet and fade. Start Game carries "Ready: <game> [<disc ID>]" as
its second line, like Select Disc's hint. **Continue** (2026-10-11, user request) is the newer of the
newest save state and the game's newest memory card save (`GC/<region>/Card A|B/*GEAE*.gci`, by file
time: Dolphin rewrites a `.gci` only when that save changed): a state is loaded at boot; a card save
is loaded by the game itself, so Continue writes `[Skies] AutoLoadCard = <file>` (one shot; the file
number from the `.gci` name, `...SA_LEGENDS.000.gci` = file 1, card A only, files 1-99) and the game
patch loads it at boot (*Memory card auto-load* below; when the newest card save can't be auto-loaded,
e.g. card B, Continue offers the newest state instead). Its second line says which, e.g. "Save
state: Slot 2  Oct 11 18:00" or "Memory card save: file 1  Oct 11 17:30". Start Game clears the key. Same rule in the Android app. Checked on Windows with dummy files both ways; import progress and errors sit under the menu. Segoe UI from `%windir%\Fonts` (DejaVu Sans on Linux, ImGui's font otherwise; note
SDL's own environment is case-sensitive, Windows spells it `windir`). **Settings** opens a rounded modal
window over the dimmed home screen, tabs **Graphics** (Picture, Frame rate, Anti-aliasing, V-Sync; since 2026-10-21 also Texture
filtering, Anisotropic filtering, Scaling),
**Display** (Screen windowed / fullscreen, Resolution, Show FPS, FPS in title bar, Graphics backend),
**Gameplay** (Camera, Battle speed, Field speed, Encounters, Hold B, EXP, Gold, Magic EXP, Item drops, Draw distance, Invincible), **Language** (since
2026-10-18: English / Deutsch / Français / Español with the European disc, else a line saying the USA disc
is English only), **Sound** (Volume), **Dreamcast** (since 2026-10-20: Music, Import a Dreamcast disc..., Remove, Intro music, Uncensored with its conversion state: *Dreamcast music*, *Uncensored*),
**Controls** (Controller: picking one moves controller 1 to it and keeps the bindings; a table of
every GameCube input with its controller button and keyboard key, click then press to change,
right-click / Delete / pad X to unbind, two resets; Stick dead zone, Rumble), **Saves** (Auto-save, the "Start from
savestate" list), **Disc**: each a label, a dropdown with the in-game menu's choices and a one-line
description, written to the same keys the in-game menu uses (`[Skies]` in `Dolphin.ini`, `GFX.ini`,
`[DSP] Volume`, `GCPadNew.ini [GCPad1]`; booleans Dolphin wrote as True / False read back as 1 / 0), so
either side shows the other's changes. **A- / A+** beside Close set the text size (80-160 %, default
120 %, `[Skies] LauncherTextSize`); the layout widths follow it. Netplay is left out of the branded
window. Esc or pad B closes Settings; pad navigation is on. Without the picture (any other ModernGekko
build) the launcher keeps its original single panel. Checked from window captures at 100 / 120 / 140 %;
clicks in the window (A- / A+, a setting written by the launcher) not yet tried by hand. The runner finds `gGEAE8P_recomp.dll` beside
itself or in `<user>\StaticRecompModules`. Tested end to end from the USA RVZ (ws10) and from the
original DOL (ws11, ws12, ws13: the release runner patched it and the game ran with the new features at
1.00x). The patch applies to the original DOL or leaves its own output alone, and since 2026-10-18
also to a romhack that keeps the original's code (*Romhacks*); any other DOL is refused. An
existing game root from an earlier release (its DOL patched by that release) is updated when the
player picks the disc again (2026-10-11: before that, picking the disc failed with "existing
extraction patching failed"; the user hit it with their 10-10 ws10 import). Until 2026-10-18 only
`sys/` was taken again and an import with the same disc ID was otherwise kept ("Using existing
extraction"); now the disc picked is always extracted in full, since a romhack and its original share
the disc ID. Since `61ac70e` (0.10.0-beta) the launcher also says so: with an earlier
release's import, Select Disc's line reads "This update needs your disc once more. Your saves and
settings are kept.", and the runner started on its own shows a message box ("The game needs updating")
and exits with code 2 instead of failing silently (checked: the Linux launcher, the Windows runner;
the refresh kept 0.9.1 card saves and states, which load on ws22). Android keeps `main.dol.orig` and
repatches by itself. **Disc formats (checked 2026-10-11):** the release launcher's import (`--extract`, the same code as
Select Disc) with the user's RVZ converted by `dolphin-tool` (built with
`-DMODERNGEKKO_ENABLE_DISC_TOOL=ON` in `lib/ModernGekko/build`) to ISO, GCZ and WIA, a renamed ISO as
GCM, and `tools/mkciso.py` for CISO: all six gave the same 5,552 files and the patched DOL
`7b4c416c` (RVZ 6 s, ISO / GCM / CISO 3-4 s, GCZ 7 s, WIA 47 s). WBFS (a Wii backup format) is no
longer offered in the GameCube build. The picker, the home hint and the Disc tab list the six; the Disc
tab shows the imported game and a Change Disc button. Android reads discs with the same DiscIO code
(its picker takes any file); only RVZ was tried on the device.
The launcher no longer hashes all game files (`InspectGame(root, false)` unless
the build pins `MODERNGEKKO_REQUIRED_ASSETS_SHA256`): that held the window frozen for seconds at
startup and made the re-import check take 39 s (now 0.2 s).
Android: the branded app imports the disc itself (`recompcore-skies-android-app.patch`,
handoffs/HANDOFF-android.md) and has the same home screen (art, title, Continue / Start Game / Change Disc /
Settings) and a Settings window built like the desktop one (`SkiesSettingsPanel.kt`; tabs Graphics,
Gameplay, Language, Sound, Dreamcast, Controls, Saves, Disc, About; no Display tab: Resolution and Show FPS sit under
Graphics, with Renderer (Vulkan / OpenGL ES) and, on devices that can load one, GPU driver; About has
the device info and the licences; *Slower devices and GPU drivers*). Name "Skies of Arcadia Legends",
app ID `com.skiesofarcadia.recomp` (2026-10-11; before: "Skies Recomp" under an ID with a personal
domain). Dolphin's own screens are unreachable: its game list, TV UI and deep link aren't exported and
the Back menu has only Pause, Overlay Controls and Exit. It runs full
screen (immersive, like the game), has its own icon (Reckoner's logo, `release/android-icon/`) and its
own banner (`android:banner`: the app drawer of launchers like the Retroid's Radikal shows it instead of
the icon; `release/android-icon/drawable-xhdpi/skies_banner.png` from the launcher art and the logo), its
own version: `versionCode` = minutes since 2026-01-01 at build time, `versionName` "dev build N" (a
release: the tag's, `-PskiesVersionName`) (Dolphin's commit-count version was the same for every build, so launchers such as the Retroid's
Radikal kept the cached icon). On every start it makes sure controller 1's profile uses Android's input
names (`SkiesNative.ensurePadProfile`). The game screen turns with the device between both
landscapes (`SCREEN_ORIENTATION_USER_LANDSCAPE`, so the system's rotation lock still holds it;
`recompcore-android-orientation.patch`, issue #12, 2026-10-22): it took Dolphin's own setting before,
plain landscape, which no Skies screen can change. A 180-degree turn keeps the configuration, so the
Activity isn't recreated. On the Retroid Pocket Nova (ws31 test APK) the game Activity requests
`SCREEN_ORIENTATION_USER_LANDSCAPE` (`dumpsys activity`), but the display stays at the normal landscape
whatever the rotation lock says: the Retroid firmware keeps a 1x1 invisible overlay (`com.rp.settings`,
`ty=MAGNIFICATION_OVERLAY`) that requests landscape and decides the orientation, so Retroids can't show
it either way. Phones (the request came from a Pixel) have no such window.

### A missing game module (2026-10-17 night)

Without `g<ID>_recomp.dll` beside the runner (or in the user folder's `StaticRecompModules`) the
runtime failed with "no native module was supplied; use allow_interpreter explicitly" and the
launcher said only "The game process exited with code 1" (seen with a dev build folder; for players:
a partly extracted zip or antivirus). The runner now shows "Game files missing" naming the file and
the folder, and exits with 20 (`RUNNER_EXIT_EXPLAINED`), which the earlier-release DOL message uses
too; the launcher shows nothing more for 20. `--headless` prints the line without a box (WSLg shows
no SDL message box, and the box would block a script). Checked on Windows (box captured, exit 20) and
Linux headless (exit 20).

### Slower devices and GPU drivers (2026-10-11)

- **60 fps below full speed:** `slowprompt` in `SkiesMenu.cpp` (all platforms): with Frame rate at
  60 fps, not in a fast battle (interpolation held) and after the first minute, 20 s in a row under
  90% emulation speed open the in-game menu once on Graphics / Frame rate with a gold note; nothing
  switches by itself; `[Skies] SlowFrameRateNoted = True` stops it for good. Checked on WSL (slow at
  60 fps there: the menu opened at ~80 s, the key was saved). **Automation and benchmark user
  directories that run 60 fps on WSL should carry `SlowFrameRateNoted = True`**, or the menu takes
  the pad mid-run.
- **Android GPU driver and device info:** Settings, Graphics, GPU driver (Adreno devices where
  Dolphin's loader works: a driver package .zip, e.g. Mesa Turnip) with the Goemon / Hybrid Heaven
  crash safeguard (`SkiesDriverGuard.kt`), and an About tab with Copy device info for bug reports
  (patches/README.md, `recompcore-skies-android-app.patch`). Built (debug, Gradle only); not yet
  tried on the device or with a real driver package.
- **OpenGL ES as the fallback renderer** (Android Settings, Graphics, Renderer: Vulkan default /
  OpenGL ES; the desktop launcher already had a backend choice). Checked on the Retroid (dev app,
  2026-10-11, config backed up and restored): OpenGL ES runs the opening, the Valuan ship field, the
  first battle, the world map and a deck battle at 1.00x / 59.9 fps with 60 fps interpolation, and
  side by side with Vulkan the pictures match (widescreen HUD at the edges included; opening frames
  PSNR 33-39 dB, timing only). Adreno's GLES driver can't link Dolphin's geometry-shader programs
  (line / point expansion; no reason given in the driver's log): the shader cache precompiles 53 of
  them at start, none were needed in those scenes, and `PreferVSForLinePointExpansion` doesn't help
  (Dolphin doesn't offer the vertex-shader expansion on GLES). Each failure was a toast with a file
  path: now a log line (`recompcore-skies-branding.patch`, ProgramShaderCache.cpp).

### The window, and 60 fps after a slow moment (2026-12-23, v0.95)

- **The window's place (Windows).** Aurora creates the window at 0,0 (`AuroraConfig::windowPosX` / `Y`, which
  the backend config doesn't have), and on Windows that is the picture's corner: the title bar was above the
  screen and the window couldn't be moved (v0.94 too). `PlaceWindow` (video.cpp) puts it in the middle of the
  screen's free area and makes it smaller when it doesn't fit. Windows only: elsewhere the window manager
  places it. Not with `SKIES_WIDTH` / `SKIES_HEIGHT`.
- **Full screen.** Alt+Enter and F11 were the Dolphin window's and didn't come along to the new engine.
  `MenuKeyWatch` only notes the key (the window can't change inside its own event), `MenuFilterPad` switches,
  in the menu too; F11 not when it's bound to a button or hotkey or is being bound. Enter reaches the game
  again once it's let go (`InputAltEnterButtons`). Graphics has a **Screen** row. All of them write
  `config.ini`'s `fullscreen`, the launcher's Screen setting. SDL's full screen is a borderless window.
- **60 fps slowed the game down on a slow GPU** (v0.94 too). `ReplayFits` counts the video thread's own work, not its
  waits in Aurora's present calls, so a GPU limit never stopped the in-betweens: the Pocket 5 in the Red Alarm room
  (Resolution unset = the window's 1440x1080) drew 1,197 of 1,200, 200 ms behind the clock, at 0.67-0.89x with 7-10 s
  of sound missing in 45 s. Now 8 frames in a row more than 40 ms behind the clock without catching up stop them, for
  a second, then twice as long each time (up to 30 s; 3 frames within ten seconds of a return).
  `SKIES_INTERP_LATE_MS=0`: off. Pocket 5: 1.00x, 0.14 s missing (first seconds after the state load), about 30
  pictures a second there; at Resolution 1x the room holds 60. A Deck with the GPU overloaded (`SKIES_EFB_SCALE=8`,
  MSAA 8x, tuning off): 0.40x -> 1.00x. Normal play on the Deck never triggers it.
- **Less GPU work per picture with 60 fps** (`recompcore-aurora-efb-passes.patch`; after v0.95, 2026-12-24). Interpolation
  cuts a frame into more EFB passes, and a tile-based GPU reads and writes the whole EFB for each, every sample with MSAA.
  Per presented picture on the Pocket 5 (Shrine Island walkway, standing still, save copy, scaled to 670 MHz): Resolution
  2x + MSAA 18.2 -> 17.35 ms, 2x 13.35 -> 12.35 ms.
  1. A pass that loads everything and draws nothing isn't rendered; its copy still runs. `AURORA_KEEP_EMPTY_PASSES=1`: as before.
  2. The display copy's clear is the load op of any EFB pass without a draw yet, not only the frame's first.
     `AURORA_CLEAR_AT_PASS_START=0`: as before.
  3. The pass before a display copy that clears all of the EFB doesn't store its depth, nor its samples with MSAA (the
     resolved picture still is). `AURORA_DISCARD_BEFORE_CLEAR=0`: as before.
  The pictures are the same with these on and off (Vulkan on the CPU, 1x and 4x MSAA, three discs; Metal, 194 frames).
  Off by default: `AURORA_SUBMIT_BEFORE_ACQUIRE=1` sends a late frame's passes to the GPU before the wait for a surface
  texture. No proven gain: at 2x 5 of 9 runs held 60 fps without a drop with it, 2 of 9 without (runs with other settings
  among them).
  The walkway at 2x + MSAA needs under 16.7 ms and stays at 30 fps. At 2x it fits at the GPU's top clock, but some runs
  stayed at 30 fps with the clock at 305 MHz: the next entry. Tried and dropped: a second's grace for the late guard
  (0.8-1.9 s of sound missing in 45 s at 2x + MSAA, against 0.1), four frame slots, more swapchain images.
  To measure: `AURORA_GPU_PROF_PASSES=1` with `AURORA_GPU_PROF=N` lists every pass; `AURORA_WAIT_STATS=N` prints where a
  frame waited.
- **A late picture no longer holds up the next frame on Android** (`recompcore-aurora-held-present.patch`; after v0.95,
  2026-12-24). A present on the Pocket 5 waits for the work submitted before the present ahead of it. With 60 fps on, the
  pair's second present waited for the pair's scenes, and the render worker encoded the next frame only then, with the GPU
  idle: 3.5 ms a picture. That lost 60 fps and kept the GPU's clock low.
  - Dawn's `Present()` runs as before; only the driver's `vkQueuePresentKHR` waits, until the next frame's passes are
    submitted, or 25 ms, or anything else that touches the swapchain (acquire, create, destroy, wait for idle, synchronize).
    `video.cpp` marks which present may wait: the real picture after its own in-between, not at 30 fps, not for dumps.
  - `webgpu/present_hold.hpp` sits between Dawn and the driver through the shim of the custom GPU drivers (`main.cpp`
    `LoadCustomGpuDriver`), now also with the device's own driver, and when a custom one doesn't load. One mutex guards every use of the queue.
  - Pressing Home makes a held present fail with VK_ERROR_SURFACE_LOST_KHR. That error must not reach the new swapchain:
    Dawn would end the device. `tools/sa-present-hold-test.cpp` checks it with a made-up driver. On the Pocket 5 it
    happened four times in two runs (Home, screen off), each logged as "[present hold] error ... dropped", and the game
    came back every time. Resolution, MSAA and V-Sync changes, a state load and quitting while late are fine too.
  - Pocket 5, USA disc, Shrine Island walkway, 2x, late guard on, 35-40 s, in turns: 14 of 14 runs without a drop to 30 fps
    with it, 3 of 14 without (the first five pairs with an earlier version of this). The first battle is the same with and without; one pair in the Valuan red alarm room gained too.
    2x + MSAA with the guard off: 0.80x -> 0.94x. The European disc in the pirate hideout, made late with 3x + MSAA: 0.80x -> 0.89x (one run each); the
    Japanese one runs the same there with it. Turnip v26: works, but no gain (2x, guard on: 5 drops in 30 s with and
    without). Not tested: 60 fps on the European and Japanese walkway, other devices.
  - `AURORA_LATE_PRESENT_MS=0`: off; N: at most N ms.
  - Same patch, every platform: a draw sets bind groups, blend constant and index buffer only when they change
    (`AURORA_REBIND_EVERY_DRAW=1`: every draw). Encoding a picture on a PC: 0.21 -> 0.13 ms. Same pictures (three discs).
- **The shadows without copying the screen** (`recompcore-aurora-shadow-alpha.patch`; after v0.95, 2026-12-24; on everywhere). The game
  (`fn_802AB608` to `fn_802ABB9C` of the USA disc) saves the picture's red, counts the shadow bodies in red (front faces minus, back
  faces plus), copies that, puts red back and darkens where the count isn't even. Each copy ends an EFB pass, which a tile-based
  GPU writes out and reads back, every sample with MSAA.
  - The console's EFB has no alpha in this mode and ours does. So the count goes to alpha, and red, green and blue stay as they are: no
    copy, no pass split, no snapshot for the logic ops.
  - Every step of the game's sequence is checked (state, constants, textures, full-screen corners). At anything else the steps so far are
    made up for the way the game asked for them, and it is drawn as before. The log's end counts both: `[shadow] composites in alpha N, undone at step 1-5`
    (printed in `gx::shutdown`: Android runs no destructors).
  - Pocket 5, walkway, 2x + MSAA: 18-23 -> 14-15 ms a picture; 3-5 drops to 30 fps in 20 s -> none. RTX 5080, D3D12, 2x: 22-39% less GPU time,
    7-8 passes -> 3. Steam Deck, 2x + 4x MSAA: 9 passes -> 4, the GPU time about the same (9.5 ms; its clock follows the load).
  - Pictures: byte for byte the same without MSAA (Linux, three discs: 28 pairs of runs from the card and save states at 30 and 60 fps, a boss battle,
    and 24 pairs in eight places of the story, `[warp]` checked in each log; D3D12, 18 pictures; AYN Thor, 44). Metal: the walkway and
    the red alarm the same (171), in the village 7 of 109 pictures differ in 1 to 5 pixels of the save point's glow; that is Metal's own difference between one
    render pass and three: with a pass break forced where the two copies were, all 63 of a series are the same as the old way. With MSAA each sample now keeps its own colour and count,
    where the old way used the resolved picture: on D3D12 0.1-0.34% of the pixels differ at 2x and 0.65-1.4% at 4x, nearly all by
    a few levels along thin edges.
  - `AURORA_SHADOW_ALPHA=0`: as before.
- **Android drew at the window's size while its launcher said 480p** (since the standalone, 2026-10-25). An unset
  `InternalResolution` was 1 in the Settings panel and 0 (the window's) in `menu.cpp`: 1440x1080 on the Pocket 5, five
  times the pixels, and the 60 fps slowdown above. Unset is 480p in the game too now, and the panel offers Match window
  (`recompcore-android-match-window.patch`). Desktop: the first start writes 1920x1080 (3x) to config.ini and the
  launcher shows it. Open there: Match window chosen in the game lasts until the next start (config.ini can't hold it).
- **60 fps stayed off after a slow moment** (v0.94 too). `ReplayFits` (interp60.cpp) stops the in-between
  pictures when a frame's work plus their cost doesn't fit, and only making one measures that cost: after one
  slow moment the old cost stood and they never came back. While off, a single one is now made after 1, 2, 4 ..
  30 s, with the frames before it recorded, and its cost replaces the old one; ten seconds on resets the wait.
  A scene that is always too heavy stays at 30 fps. `SKIES_INTERP_STALL=FROM-TO:MS` makes the replays of those
  frames that much slower. Measured with 15 slow frames: Windows (RTX 5080, 4K) 1,136 of 1,200 in-betweens;
  Steam Deck, boss fight, first 600 frames: 298 before (then none), 536 after, the same guest cycles.

### Memory card auto-load (2026-10-11; direct since ws20, 2026-10-12)

A card save is loaded by the game, not by a state, so the launchers hand the runtime the file number
(`AutoLoadCard`) and the game patch loads it at boot without the logos, intro, title or load screen
(`patches/game/autoload.c`, user request "isn't number 2 the point of a decomp?"). The runtime
(`SkiesMenu.cpp` namespace `autoload`) waits until the DOL is in memory (the title's call at
`0x801DC350` is a `bl`; the unpatched `bl fn_80228A20`, `0x4804C6D1`, means a DOL without the patch: an
OSD message and nothing else), then on the first frame drawn writes `load_request` at `0x80002EF0`
(`'LOAD'`, file, status 0, error 0). Controller polls start too late for this: by the first one the
title has left state 1. The patch's `dl_title` holds title state 1 (black screen) while it pumps
`FontUpdate` until `FontIsReady` (the logos otherwise wait out the font), then runs the load screen's
own card functions on a stand-in task (`fn_801A4070` read, `fn_801A3A10` poll, XOR and
`"EA_LEGEND v1.01"` check, `fn_801A4354` apply) and starts the field as the title's Continue does
(title state `0x12`, `fn_801DBE6C(6)`). Status 2 = done, 3 = failed (error 1 no file / no card, 2 read
error, 3 bad data): the runtime shows a message and the title goes on to the intro as usual. The runtime
also withdraws a request the title has already passed (title state > 1, or game mode 6) and gives up
after 30 s. Research: decomp `docs/ui.md` *Loading a save without the load screen*.

Checks (2026-10-12): Windows, file 5 -> Shrine Island landing (map `0x67`) ~6 s from launch, file 1 ->
map `0x65`; RAM after the direct load identical to a load through the title and load screen except the
uptime counter `lbl_803474A4`; a missing file 7 -> status 3 error 1, intro and title. Retroid (ws20
APK): Continue from file 5 into the field, user-confirmed.

**The first battle after it crashed (ws20-ws22, fixed in ws23, 2026-10-17).** The second logo (title
state 4) also loads 16 resident files into ARAM and lists them in a checksummed table (`fn_8022A854`,
table `lbl_803165C8`; decomp `docs/ui.md` *The logos also load the resident files*); the battle's
loading looks entries 0 and 3 up and reads `+4` from them unchecked. Without the logos the table
stayed empty, so the first battle after a Continue from a card save stopped on "Invalid read from
0x00000004" (USA PC `0x801D67F0`, European `0x801D7F20`) with a black screen, both games, every
platform; save states made in such a session (auto-saves too) carried the empty table. The 10-12 RAM
comparison above didn't show it. ws23: `dl_title` steps the loader until it's done before reading the
card, as it waits for the font; `qol_frame` (`qol_resident`) steps it once a frame in the field
whenever its state isn't 5 or the table's sum is wrong (only the loader writes the table), and
`qol_encounter_rand` holds random encounters back until then, which repairs those states in about a
second. A loop instead of a step a frame never ends (the reads complete on another thread). Checked on
the Retroid (ws23 debug test app, both games): Continue from the world map save (card file 2) and fly
into a random battle; the ws22-made `eu-10-worldmap.sav`, repaired in ~1 s, then a battle; a missing
file 9 falls back to the intro with the loader done; a normal boot loads it once at the logo and the
repair never runs.

**Skipping the logos (2026-12-23).** A, B or Start during title states 3 and 4 (`menu.cpp` namespace
`logos`, no game patch): the runtime ends the logo's hold (`fn_8022A728`'s frame count, `0x80347824`) and
starts the second logo already faded out (its step, `0x80347820`). The game still leaves each state only when
the font and the resident files are loaded, so the table above is complete: compared at the title with a
normal start, no word differs on the three discs. The intro starts at 8 s instead of 15 (skipped at 3.5 s; Windows). The Japanese health
warning stays.

Before ws20 (2026-10-11 to 10-12) the runtime pressed the buttons: Start through the logos, Continue,
slot A, the file, Yes, telling the screens apart by the game's task objects in the heap (task function
`0x801D8DBC` New Game / Continue, `SaveLoadTask` `0x8019E248` steps 4 / 9 / 15 / 19). That took 30-40 s
and, until ws19b, steered by the file list's on-screen row (work `+5`) instead of its absolute cursor
(work `+7`; `+6` = the window's top row), so it stopped on files past the first screen. The task layout
is in the decomp's `docs/ui.md` *Save and load*.

### Importing saves (2026-10-12)

User request: an Import button that behaves like the N64 recomps' (Goemon 64 / Hybrid Heaven
`src/ui/ui_saves.cpp`), for card saves **and** save states, in the launchers' Settings, **Saves** on all
three platforms. One implementation, `lib/ModernGekko/tools/save_import.cpp` (`moderngekko-local.patch`),
used by the desktop launcher and, through `SkiesNative.importSave` / `describeSaves` in
`jni/SkiesImport.cpp`, by the Android app (`recompcore-skies-android-app.patch`), so both accept and
refuse exactly the same files with the same words.

Behaviour, as in the N64 recomps:

- **A prompt before the picker** says what will happen (a card save replaces the file with the same
  number, kept as `.pre-import.bak`; "nothing will be replaced" when the card is empty; a state is
  added), and **Cancel has the focus** (desktop: ImGui modal over Settings, Escape / B cancel it without
  closing Settings; Android: `AlertDialog`, pad A on the focused button).
- **Not while the game runs:** the game holds the card in memory and writes it back. The desktop
  launcher is closed while the game runs; Android checks `NativeLibrary.IsRunning()` before the prompt
  and again after the picker.
- **Checked as strictly as the code that loads it, no more:** the kind is told from the contents (an
  Android content URI has no name, and `.sav` is both MaxDrive and Dolphin). A Dolphin state has its
  version cookie at offset 24 (`COOKIE_BASE + STATE_VERSION`) and `lzo_size` 0; then game ID
  `GEAE8P`, the exact `STATE_VERSION` and extended header version 1 are required, like
  `StateFile.cpp` `ValidateHeaders` / `LoadFileStateData`. One card save: size modulo 8 KiB is the
  header size (0x40 GCI, 0x150 GCS, 0xC0 SAV), read with Dolphin's `Memcard::ReadSavefile` (block
  count checked against the size); its game code + maker must be `GEAE` + `8P`. A card image: a
  multiple of 8 KiB from 512 KiB, `GCMemcard::Open` (checksums, sizes), its `GEAE8P` files exported,
  others ignored. Other regions' saves (`GEAP` / `GEAJ`) and other games are refused with a reason.
- **Nothing half written, nothing lost:** card saves go to card A's GCI folder (`GC/USA/Card A`) under
  Dolphin's own name (`Memcard::GenerateFilename`, e.g. `8P-GEAE-SA_LEGENDS.001.gci` = file 2). Every
  `.gci` there with the **same identity** (game code, maker, file name: what Dolphin's GCI folder goes
  by; it refuses a second file with the same identity) is copied to `<name>.pre-import.bak` first
  (`<name>.pre-import.2.bak` and up when an earlier import's copy is there, so importing twice keeps
  the original too), then the new file is written to `<name>.importtemp` and renamed; a same-identity file under another
  name is removed after its backup. A plain file where the folder should be is reported. States are
  added as `StateSaves/state-skies-import-<date>-<time>.sav` (a romhack's in its own folder, *Romhacks*) (a new name each time; shown as
  "Imported" by the launchers).
- **Continue picks it up:** everything is dated now. A card image's saves are written in the order of
  the card's own last-written times, a second apart, so Continue auto-loads the one saved last.

The tab also shows what is there ("Memory card: files 1 and 3", "Save states: 4"; desktop: card A's
folder path) and the result line (gold, or red for a refusal). `--import-save FILE` on the branded
desktop launcher does the import without the window (tests).

Checked (2026-10-12): `tools/save-import-test.py` on WSL (16 cases, 0 failures; imported files
byte-identical to the originals), the same files through the Windows release exe (scratch
`LOCALAPPDATA`), ImGui screenshots of the tab / prompt / result on WSLg (through a temporary build: SDL
doesn't get xdotool clicks there). Retroid (`skies-recomp-ws16-saveimport-2026-10-12.apk`): a European
save refused; a card image imported files 2 and 3, and Continue booted into the imported file 2 by
itself (59.9 fps); an imported state started from Continue; pad A on the prompt cancels. Android's
Downloads view lists files from the media index, which doesn't see files pushed with adb: browse from
the device's root ("Retroid Pocket 5" -> Download) instead.

### Data folder (2026-10-17)

User request: the data folder somewhere other than `%LOCALAPPDATA%`, on every platform if possible.
User decisions: on desktop a **Settings row that moves the data** plus a **portable mode**; on Android
an **opt-in move with All files access**.

One implementation, `lib/ModernGekko/tools/user_directory.{hpp,cpp}` (`moderngekko-local.patch`,
standard library only, unit test `tests/user_directory_test.cpp`), used by the launcher, the runner and,
through `jni/SkiesImport.cpp` (`recompcore-data-folder.patch`), the Android app:

- **Portable, the shader caches (2026-12-30):** `pipeline_cache.db` and `dawn_cache.db` are in `<exe dir>/User/Cache/Aurora` too (`FrontendPortable`). Before,
  a portable game wrote them to the per-user folder. Those stay as they are, neither moved nor deleted, so the first start prepares all shaders once more. A moved
  data folder keeps them in the per-user folder. **[run]**, a Windows laptop: both files in the new place, started from the launcher and alone, and the per-user
  ones unchanged. Linux, the `.tar.gz`: the same, and without `portable.txt` the per-user folder as before; the second start takes 9.2 s against 9.4 there (medians of 4 a side, in turns).
  **[not run]:** the AppImage.
- **Folders with accents on Windows (2026-12-30):** `skies-run.exe` has the launcher's manifest now (`utf8.manifest`: UTF-8 as the process code page). Without it a
  program folder like `Skies é ü` stopped the game before its window (`Utf8Path` threw, 0xC0000409); a data folder too **[read]**. **[run]**, v0.95.6 on a Windows laptop: no window in 3 of 3
  starts, 3 of 3 play from a plain folder, and 3 of 3 with only the disc image in such a folder. **[run]**, the same laptop with the manifest: it plays from such a program
  folder (portable), started by the launcher and alone, and with such a data folder (named in `data-folder.txt`); the crash note lies in it too. A plain folder of v0.95.6 goes on with nothing lost.
  Linux: the disc unpacked, the first start by the launcher and one alone in such a portable folder play too. **[not run]**, on Windows: the game started again for a new language and a
  texture pack in such a folder; the launcher's own button for the data folder. Windows reads the entry from Windows 10 version 1903 on; before that such folders don't work, as until now.
- **Which folder:** `portable.txt` beside the programs → `<exe dir>/User`; else `data-folder.txt` in
  the default folder (one UTF-8 line, an absolute path) → that folder; else the default
  (`%LOCALAPPDATA%` through `_wgetenv`, `$XDG_DATA_HOME` if absolute, `~/.local/share`). A pointer whose
  folder is gone (a drive not connected) is reported, not used: the launcher asks (Try Again / Use
  Default / Quit; short lines, as Windows' message box doesn't wrap) before anything reads the folder, the runner started by itself says so and
  stops (it would otherwise create an empty folder there). The launcher still passes `--user-dir`.
- **Moving** (`MoveUserDirectory`): into `<picked>/Skies of Arcadia Legends` (or the picked folder if
  it has that name). Refused into itself, its own parent chain or a folder that holds data; such a
  folder can be **used as it is** instead (`PointUserDirectory`: reinstalling, another PC's copy). Same
  drive: one rename. Otherwise a copy into `<target>.moving` with file times kept (Continue picks the
  newest card save / state by time), renamed into place, then the pointer, then the old files are
  removed (the pointer file itself stays when the old folder is the default). A failed or cancelled
  copy removes `.moving` and changes nothing. `default-game.txt` holds an absolute path into the folder:
  rewritten into the new one, and `ResolveDefaultGame` falls back to `games/<name>` in the data folder
  when the stored path is gone (a folder copied by hand, a USB drive with a new letter).
- **Desktop launcher:** Settings → Disc → Data folder (path, Change..., Move Back to the Default when
  moved, Open). Change opens `SDL_ShowOpenFolderDialog` (Documents, or beside a moved folder), then an
  ImGui modal says from where to where (Cancel focused); the move runs on a thread with a byte progress
  bar and Cancel; when it's done the launcher **starts again in-process** (`main` loops over
  `RunLauncher`; the launcher keeps no Dolphin globals: every reader takes `user_directory`). Disabled
  while a disc or Dreamcast-music import runs. `--move-data-folder DIR` does the same without the window
  (tests). Portable shows the folder with Change disabled.
- **Portable mode, [issue #6](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/6)
  (2026-10-20):** "portable.txt still puts 1.5 GB in AppData". Not reproduced on v0.60.0 (command-line
  and GUI extract, two minutes of play, Latin/Japanese folder names, another working directory: all in
  `User\`, AppData only had Windows' own files); it fails silently only with `portable.txt.txt` (Explorer
  hiding extensions), `portable.txt` in the zip's outer folder, a pre-0.50 release, or data left from
  before the file was added. So: `portable.txt.txt` counts (`PORTABLE_MARKER_TXT_TXT`); not portable
  with one in the folder above (`MisplacedPortableMarker`) → a red line under Data folder; portable with
  data in the moved or default folder (`EarlierUserDirectory`) → the line names it, with **Move It
  Here** while the portable folder holds only its first start's `config.ini` (`HoldsOnlyFirstStartFiles`),
  and at the portable folder's very first start Settings opens on the Disc tab with the prompt.
  `MoveUserDirectoryIntoPortable`: the first start's `config.ini` set aside (put back if the move
  fails), `MoveUserDirectory`, then its pointer and the emptied default folder removed, so nothing stays
  outside. `--move-earlier-data` does it without the window (tests). A folder the launcher can't write
  (`CheckUserDirectoryWritable`: a portable copy in Program Files) gets a "Data folder" box saying so
  and what to do, instead of "Invalid ... config.ini". Tested: unit test; Linux release build (CLI move,
  the prompt opening by itself, Move Here → restart, the XDG folder gone); Windows release build in
  copies of the v0.60.0 zip with `LOCALAPPDATA` redirected (`C:\dev\SkiesIssue6`): `portable.txt.txt`,
  the outer-folder line, the unwritable box, a real install moved in by the prompt (rename, 1.4 GB),
  Start Game from it, the note once a game is there. One unrelated Windows extraction failed once
  with "can't move the new game folder into place: Access is denied" and worked on the retry (likely
  a scanner holding the new files; the rename has no retry: `docs/backlog.md`). On `dev` as `3f4c4ec`,
  validate 39474645790 green.
- **Android:** the pointer lives in app storage (`getExternalFilesDir`), the desktop format;
  `DirectoryInitialization` takes `SkiesDataFolder.userDirectory`: the moved folder when it can be used
  (All files access granted and the folder there), app storage when nothing was moved, and for a moved
  folder that can't be reached a throwaway `cache/data-folder-unreachable` (falling back to app storage
  filled it with Dolphin's default configs and `Wii/`, which then made app storage "hold data" and
  refused the move back). `SkiesLauncherActivity` asks before showing the home screen (Allow Access /
  Try Again, Use App Storage, Quit); each answer starts the process again on the right folder. Change asks for All files access first (`ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION`, back
  in `onResume`), then lists internal storage and each mounted SD card / USB volume
  (`StorageManager.storageVolumes`) plus app storage when moved and "Another folder..."
  (`OpenDocumentTree`, a tree URI turned into a path: `primary:` → `/storage/emulated/0`, else
  `/storage/<volume>`); the folder in use isn't listed. A folder in shared storage gets an empty
  `.nomedia` (else the gallery indexes screenshots and HD texture PNGs). The move is the native one on a thread (`moveDataFolder`, progress from
  `dataMoveProgress`, Cancel), then `Intent.makeRestartActivityTask` + `exitProcess(0)` so Dolphin takes
  the new user directory from the start. **Android 11 or later only:** the branded app drops the old
  storage permission (`src/skies/AndroidManifest.xml`) and Android 10's scoped storage allows it no raw
  paths; older Android says so. `MANAGE_EXTERNAL_STORAGE` is declared in `src/main` (fine for a
  sideloaded APK; Google Play would restrict it).
- **Copy speed:** on Linux / Android files are copied with `read` / `write` in 4 MiB pieces (progress
  per piece, Cancel within a piece); `std::filesystem::copy_file` managed ~4.5 MB/s from app storage to
  shared storage on the Retroid (1.36 GB, 5,573 files: ~7.5 min). With the buffered copy, shared storage
  back to app storage took 72 s including deleting the old files and the restart. Windows keeps
  `copy_file` (`CopyFileW`): C: → D: 1.36 GB in a few seconds.
- **Tested 2026-10-17:** unit test (control: a copy without the file times fails it). Linux release
  build: `--move-data-folder` tmpfs → disk (copy), disk → disk (rename), into itself (refused), back to
  the default, a folder with data (used), runner with a moved and a missing folder; Settings rows by
  screenshot. Windows release build (scratch `LOCALAPPDATA`, scripts in `C:\dev\SkiesDataDir\build`):
  picker → `D:\...` → prompt → copy with progress → in-process restart → Start Game ran from D:
  (29.7 fps, logs there); Open; Cancel mid-copy (nothing moved); Move Back (6 s); missing folder box
  (Use Default, Escape = Quit); portable. Retroid (`com.skiesofarcadia.recomp.test`, uninstalled
  after): disc import, All files access screen and back, Internal storage move, game boots from
  `/storage/emulated/0/Skies of Arcadia Legends`, access revoked → prompt → Allow Access → restart,
  move back to app storage, missing folder → app storage untouched → Use App Storage. Card save times
  kept on all three. No SD card was in the Retroid: SD card folders are untested.
- **Test build beside the release app:** `tools/android-ws-build.sh BRAND=1 TEST_ID=1` (gradle
  `-PskiesAppIdSuffix=.test`) builds `com.skiesofarcadia.recomp.test`, "Skies of Arcadia Legends
  (test)", so a device's release app and its data are never touched (the branded debug build is
  otherwise `com.skiesofarcadia.recomp`, the release app's ID, with another signature).

### The European release (GEAP8P; 2026-10-17)

Requested by a player: the European disc, for its languages (English, German, French, Spanish). It
is its own build of the game: a `main.dol` 15 KB larger (SHA-1 `295a9fc9`), the text in
`english.sot` / `german.sot` / `french.sot` / `spanish.sot` (tables the USA build keeps in the DOL),
multi-language scripts (`field/*.sct` about twice the size) and language-suffixed `.mld` / `.mll`
files (`g`, `f`, `s`; English has none). So it gets its own patched DOL and module; USA code can't run
European data.

- **Game patch:** the same sources, addresses translated (`patches/game/README.md`, *The European
  release*; `tools/dolmatch.py`, `patches/game/GEAP8P.addresses.json`). `build/game/GEAP8P-ws20` to
  `GEAP8P-ws22` build; the cave layout is identical to the USA one. The functions the patches use that
  differ in Europe were read side by side (2026-10-17): the title state table has the same 19 states
  (Europe rewrote the logo and Press Start handlers, slots 2 and 10-13, and added a flag the title's
  cancel path sets), so autoload's state 1 / 0x12 hold; the save payload (`EA_LEGEND v1.01`, XOR over
  0x31FC bytes at +0x1440) is the same, so a USA card save loads in the European game with its GCI's
  game code changed to GEAP (`build/user-eu` has the user's saves that way); `fn_8014419C`'s ship-sunk
  branch stores both reward words in Europe too (dolmatch's "one word" was its aligner pairing reordered
  instructions; the enemy rows are 104 bytes instead of 120), so the ship battle EXP / gold scaling is
  right; the other differences are address shifts and a European video / language init block in the
  mode dispatcher's mode 0.
- **Language:** the game calls `OSGetLanguage` once at boot (EU `0x801DE38C`): 0 English, 1 German,
  2 French, 3 Spanish (Italian / Dutch become English); no menu, not in the save. New setting
  `[Skies] Language` (`Config::SKIES_LANGUAGE`); `SConfig::GetLanguageAdjustedForRegion` returns it
  for GEAP8P. The in-game menu's Gameplay tab has a Language row (European disc only, "Changes when
  the game next starts").
- **Language tab and restart (2026-10-18, user request):** Language has its own tab in the in-game
  menu, the desktop launcher's Settings and the Android Settings (European disc only; with the USA disc
  a line says it is English only). In the in-game menu a language other than the running one makes A
  ask "Press A again to restart"; the second A applies and saves the menu's values and stops the
  emulation (`Host_Message(WMUserStop)`), and the frontend starts the game again at its title screen:
  the desktop runner restarts itself with the same arguments less `--load-state`, Android's launcher
  activity relaunches once the session has closed (`SkiesNative.takeRestartRequest`). Not in netplay.
  Closing the menu instead keeps the old behaviour (the next start). Up / Down, a tab switch or a new
  value cancel the question. A save state still holds the language it was made in (the text pack is in
  guest RAM), so loading one made in another language brings that language back until the next start.
  Checked on WSL: English to German and French to Spanish restarts (opening text), one A then B saves
  without a restart, the launcher's tab reads and writes `[Skies] Language`. Windows (MSVC release
  exes in the CI package of `db0f23a`): English to German and English to Spanish, the first runner
  waiting on the second, both gone after a stop; the prompt and footer name the key in use (X with the
  keyboard, A with a controller). Retroid (branded test app): the Settings tab (Français saved, the
  game booted in French), then Deutsch to Español in game. The first Android try came back to a black,
  paused game: the launcher activity resumes while the finished game screen is still being torn down,
  and that screen's fragment then pauses the emulation (`onPause`) and releases the surface, hitting
  the session just started; the relaunch now waits until it has detached
  (`NativeLibrary.getEmulationActivity()` back to null, at most 10 s). A live switch without a
  restart was researched the same day (*Live language switch* below).
- **60 Hz:** the game picks its render mode from the TV format (`VIGetTvFormat`): PAL gives 50 Hz
  (5/6 speed; what the European disc does about it: "The European disc walks faster" below), EuRGB60 panics ("Invalid TV Format."). So
  `SConfig::SetPathsAndGameMetadata` sets the region to NTSC-U for GEAP8P (VI preset NTSC, `0xCC` =
  0). Memory card saves are `8P-GEAP-SA_LEGENDS.*` in the USA card folder (Import a save put them in
  `GC/EUR` until 2026-10-20, where the game never looked: `save_import.cpp`'s `RegionFolder` now
  says `USA` for GEAP8P).
- **Frontend addresses:** `VideoCommon/SkiesMenu.cpp` has `RegionAddress{usa, europe}` (converts to
  the running disc's) for its game addresses; two hook-check words differ (qol `0x4819EFD5`,
  autoload `0x4804DC89`). `IsSkies()` accepts both IDs.
- **Checked (WSL, 2026-10-17):** booted to the French opening text, the French title ("Nouveau Jeu /
  Continuer"), new game, into the opening cutscene; widescreen on; 27-29 fps at 0.89-0.99x (so the
  60 Hz mode). Later the same day, in English: a new game through the opening and its first battle
  (widescreen HUD at the edges), the launcher-style auto-load of a card save, the title's Continue and
  load screen (after the DolRecomp fix below), loading a save, the camp menu, the red alert room's
  screen-copy pulse in widescreen (after the `fullwidth.S` fix), the Dreamcast music. The user's USA card
  saves work in the European game with the GCI's game code changed to GEAP (`build/user-eu`). Then
  (all WSL, after the DolRecomp fix): saving from a save point (a new file 4, loaded back by
  auto-load), a savestate round trip, and Baltor's ship battle at 1.00x through
  `tools/shipbattle-state-win.sh`'s method with European addresses (`SHIP_REQUEST` `0x8031DFE4`,
  weapons `0x803103F4`, map name `0x80309370`; state `build/savestates/eu-17-ship-battle-baltor.sav`;
  HANDOFF-dcmusic-eu.md). The menu's Language row itself wasn't seen (the menu is an ImGui overlay that
  automation screenshots don't show); its effect, the boot language, was. Not measured: European speed
  on the Retroid (the module has no PGO).
- **Module:** `build/eu-gen22/module-linux/gGEAP8P_recomp.so` (DolRecomp 3 min with `-j8`, no PGO:
  the profiles are keyed by fixed address chunks such as `func_8023B000`, which don't line up with
  the shifted European code, so Europe needs its own profiles). `tools/module-linux.sh` takes
  `GAME_ID=GEAP8P`.
- **The text packs and a DolRecomp bug (2026-10-17):** the European game loads its language's text
  pack at boot (`ENGLISH.SOT` etc., 104 entries; loader EU `0x801CE570`) and builds a directory of it
  with `sthbrx` (EU `0x801DD504`). DolRecomp's IR / LLVM path swapped all four bytes for `lhbrx` /
  `sthbrx` and then stored the low two, so the count `0x0068` was stored as 0, every lookup (EU
  `0x801DD238`, about 90 callers) got the fallback "SOT ERROR", and the strings the save / load
  screens take from the pack (11 pointers at EU `0x80349ED0`, split at boot from the entry
  "WmemTbl") were garbage: the title's Continue and the save point menu then flooded the log with
  invalid reads in `FontExpandRle` (no range check on the glyph code) and stalled, with any save.
  `patches/dolrecomp-halfword-byterev.patch` (the C emitter's `bswap16` was right). The USA game has
  two `sthbrx` in `fn_80298798`, so USA LLVM modules change too.
- **Releases (desktop):** the release pins are per region: `MODERNGEKKO_REQUIRED_DISC_ID`,
  `MODERNGEKKO_REQUIRED_DOL_SHA256`, `MODERNGEKKO_DOL_PATCH_MANIFEST` and
  `MODERNGEKKO_GAME_SETTINGS_OVERRIDE` are lists in the same order, CMake writes `release_games.inc`
  and `tools/release_games.hpp` looks a game up by disc ID (the runner reads it from `sys/boot.bin`
  before patching). The runner loads `g<disc ID>_recomp`, so a release carries both modules.
  `release/GEAP8P.ini` has the European idle PC (`0x8023B02C`, `SelectThread` at `0x8023AEE0` + the
  same offset) and `release/skies-widescreen-eu.dolpatch` the European patch. `build-release-linux.sh`
  / `.bat`: `REGIONS="us eu"` at configure, `package USA EUROPE [VERSION]`; without them, USA only as
  before. Continue's card saves go by the game's own code (`GEAP` files), Import a save by the game.
- **Releases (Android):** `jni/SkiesImport.cpp` picks the region from the disc ID, imports into
  `Games/<disc ID>` with that region's patch (its `output-sha256` is the build check) and removes the
  other region's folder (one game at a time); `installedGameId` / `patchName` for the Kotlin side,
  saves by the installed game. The APK carries `libgGEAP8P_recomp.so` and the European assets when
  `tools/android-ws-build.sh` gets a European DOL or `PREGEN_EU`; `skies_dol_sha256_eu` from the brand
  dir's `dol-sha256-eu.txt`. Save states aren't per region: a state from the other disc's game won't
  load. A European APK (`skies-ws22eu-2026-10-17.apk`) was built but not run on the device; the release
  APK carries both modules.
- **CI:** `tools/ci-codegen.sh` does both regions when the secrets repo has `main-eu.dol` (else the
  USA alone; `REGIONS` sets it), into `windows-eu/` etc., without PGO until there are European
  profiles (`pgo/*-eu.profdata`; on Android 60 fps likely needs one, trained on the device). The
  secrets repo has `main-eu.dol` since 2026-10-17 and `validate.yml` sets `REGIONS: us eu`, so every
  package carries both modules (`2436886`); the publish check knows both DOL hashes. Since 2026-10-19
  CI runs it once per target and region (`TARGETS` / `REGIONS`), each its own job and cache key,
  with the region's DOL patch only (BUILDING *CI and releases*).
- **Shipped** in v0.10.0-beta (2026-10-17, `61ac70e`).

### The Japanese release (GEAJ8P; 2026-10-20, branch `japan`)

Requested by the user: the Japanese disc, *Eternal Arcadia Legends* (`GEAJ8P`, an ISO; SHA-1
`bb06f5ba...`, the Redump entry's: `../GameCube-Research/targets/SkiesOfArcadiaLegends/README.md`). Extracted with `dolphin-tool extract` to
`../GameCube-Research/targets/SkiesOfArcadiaLegends/jp/disc` (the ISO beside it). Its own build: a
`main.dol` 1.5 KB *smaller* than the USA one (SHA-1 `74d8ff5d`, SHA-256 `4aa0f3dc`), far closer to the
USA code than the European build (the text is in the DOL as in the USA, no `.sot` packs); the files
are the USA ones but for `FontData.jp`, Japanese voices (`sound/cr*`, `e*`, `stv*` and others differ),
four extra `beff/f2911?f3.mlk`, and no `field/mb*.std`, `list2.txt`, `shop_hrse.mll`. The music banks
(`m0231`-`m0465`, `m01`-`m04` streams) have the same names as the USA's.

- **Game patch:** ws26 on the Japanese DOL through `patches/game/GEAJ8P.addresses.json` (209 addresses,
  `tools/dolmatch.py --target GEAJ8P`, which now writes the table itself; on the European DOL it gives
  the existing table exactly). 663 call sites as in the USA. Differences found: `patches/game/README.md`
  (*The Japanese release*); the only one the patches feel is the direct card load skipping the
  Japanese load screen's three bonus-file event flags (`EA_LEGEND_EXTRA`), harmless. Release patch
  `release/skies-widescreen-jp.dolpatch` (output `d4867b46`); `release/GEAJ8P.ini` (idle PC
  `0x8023772C`, dual core).
- **Region:** left as Dolphin sets it, NTSC-J: 60 Hz, the Japanese IPL settings, the font encoding
  Japanese, card saves in `GC/JAP/Card A` (the launcher, Android and Import a save already look there
  by the disc ID's region letter). The card file is `EA_LEGEND.nnn`, so Import a save's name check
  (`SaveGame` / `SkiesSaves`) takes `EA_LEGEND.` for GEAJ8P. Language: Japanese only (the menu's and
  the launchers' Language tabs say so).
- **Frontend:** `recompcore-japan.patch` (last in the series): `SkiesMenu.cpp` `RegionAddress{usa,
  europe, japan}` (game mode `0x80347048`, map `0x80311544`, camera manager `0x803113F0`, field
  camera `0x80302A14` / `0x80302A20`, title state `0x80311560`; hook sites camera `0x8022D494`
  (`0x4BFFF8E9`), QOL `0x800C2064` (`0x4819C711`), autoload `0x801DC170` (`0x4804C625`); all
  high-confidence matches, the same method gives the European column), `SkiesMusic.cpp` `JAPAN`
  (box `0x8031A310` ...), `SkiesInput.cpp`, Android import (third region). `moderngekko-local.patch`:
  the launcher's `IsSkies`, Language tab text, `EA_LEGEND.`.
- **Release plumbing:** `REGIONS` takes `jp` everywhere `eu` was: `tools/build-release-{linux,macos}.sh`
  and `build-release-win.bat` (package takes the modules by name), `tools/ci-codegen.sh` (`main-jp.dol`,
  `-jp` outputs and profiles), `tools/android-ws-build.sh` (`DOL_JP` / `PREGEN_JP`, assets,
  `dol-sha256-jp.txt`), validate.yml (matrix region `jp`, `DOL_SHA256_JP`, `REGIONS: us eu jp`, the
  modules in every package) and release.yml (the publish check knows the Japanese DOLs and wants the
  `gGEAJ8P_recomp` module in every package). CI reads `main-jp.dol` (the original Japanese DOL)
  from the secrets repo (added 2026-10-20, RecompSecrets `83fe499`).
- **Checked (WSL, 2026-10-20):** dev runner (`build-egl`, Linux module `build/jp-gen26/module-linux`,
  no PGO): boots to the Japanese opening text, title, new game, rumble prompt, the opening on
  Alfonso's ship, the first battle won and its results screen, 1.00x (llvmpipe dips while loading),
  widescreen, no invalid reads; state `build/savestates/jp-01-first-battle-results.sav`. Release
  build (`REGIONS="us eu jp"`, portable copy `build/rt-jp`): `--extract` of the ISO imports
  `games/GEAJ8P` with exactly the pinned DOL; the runner boots it; the QOL hook live (`QOLC`), camera
  control (`CAMC`, Z + C-stick turns the camera); Continue: the user's USA card file 3 converted (game
  code `GEAJ`, name `EA_LEGEND.002`) auto-loads into Pirate Isle's underground (`load_request` done);
  save states made in either runner load; the Dreamcast music (European test import) takes the field
  song (`dcm_box` live, the GameCube song muted); Continue from file 2 (world map), a random battle
  with Z cycling the battle speed 1 / 2 / 3 (`qol_input.battle_speed`), won with Invincible at 2x:
  results, back on the map (without Invincible Vyse alone lost: a game over, the title). **Windows**
  (2026-10-20, `C:\dev\SkiesRomhack`: release build `REGIONS=us eu jp`, module
  `build\modules-llvm-jp26` from `tools/module-llvm-win.sh` without PGO, package `vjp-test` with the
  USA ws26 module and the Japanese one, portable copy `build\rt-jp-win`): the launcher's `--extract`
  of the ISO over `\\wsl.localhost` (pinned DOL), Continue to the world map, 1.000x flying (n=20),
  a battle at 2x at 0.999x (59.8 game frames a second), Japanese text and the widescreen HUD.
- **Android (2026-10-20, Retroid Pocket 5 and Retroid Nova, test app):** the app's own picker import
  of an RVZ of the disc (`Games/GEAJ8P`, the pinned DOL `27a4261c`, `main.dol.orig` kept; the USA
  game's folder removed, one game at a time), Start Game to the Japanese opening text (Nova, fresh
  install), Continue from the converted card save (file 1: the Valuan ship's red alert, game mode 6).
  **Speed without a Japanese PGO profile is full:** Continue into each state, 16 s, `speed:30`, 60 fps
  mode, two rounds per device (`build/android/bench/jp26b-r{1,2}`, `jp26b-nova-r{1,2}`, script
  `build/android/bench/jp-bench.sh`): Retroid Pocket 5 1.000-1.007 (59.8-59.9 fps) in
  `jp-04-red-alarm` (new, saved there), `jp-03-worldmap-battle-start`, `jp-02-pirate-isle-save-point`,
  `jp-01-first-battle-results`; Retroid Nova (Snapdragon 8 Gen 2, Adreno 740, stock driver) 1.000-1.005 (59.8-59.9 fps) in the same four. Europe needed its own profile (0.93); the Japanese
  module apparently doesn't, but there is no Japanese ship-battle state to try the heaviest scene.
  The first-run text said "USA or Europe": now names Japan too.
- **Save states per version (found here, fixed 2026-10-20):** with the Japanese game imported on the
  Retroid, Continue still offered the USA game's newest auto-save: every version shared `StateSaves`,
  and nothing checks a state's game ID before loading it (`State.cpp` doesn't; only Import a save
  does). It booted the USA state on the Japanese module: "Invalid write to 0x00008032, PC =
  0x80237bb0" at once. The European game has had the same problem since 0.10.0-beta (desktop keeps
  both games, so a USA state newer than the European ones was always Continue's pick there). Now the
  release's first game (USA) keeps `StateSaves`, the others use `StateSaves/<disc ID>`
  (`dol_patch.cpp` `StateDirectory`'s `disc_folder`; `release_games.hpp` `StateFolderFor` on desktop,
  the app's first region in `SkiesImport.cpp`), for Continue, the launcher's list, Import a save and
  the in-game menu and auto-save (the runner sets `RuntimeConfig::state_directory`). States an
  earlier release left in `StateSaves` move to their game's folder by the game ID at the start of
  the header (`MoveDiscStates`; only `state-skies-*` / `recovery-skies-*`, a name already there is
  left). Romhacks keep `StateSaves/romhack-<tag>`. Checked: WSL (release copy `build/rt-jp`, all
  three games: a USA, a European and a Japanese state in `StateSaves`; the Japanese one moved, the
  launcher's Continue skips the newer USA one and boots the Japanese one; the auto-save goes to
  `StateSaves/GEAJ8P`; the European one moved when that game was picked and Continue booted it on the
  world map; the USA game still offers its auto-save from `StateSaves`), Windows (`build\rt-jp-win`:
  the move, Continue, the auto-save in `StateSaves\GEAJ8P`), Retroid Pocket 5 (Continue hidden with
  only USA states, then the Japanese states and auto-save in `StateSaves/GEAJ8P`). `--headless`
  release runs stop on an ImGui assert (`GetIO`, no context) in any build, unrelated.
- **Not done:** saving from the Japanese game itself (early in the story only at save points; the
  scripted walk didn't open the save menu there; the format is the USA one, statically); the in-game
  menu's Language row on desktop and Android (automation input doesn't open the menu; by hand).
- **macOS (2026-10-20, the Mac session, M4, `japan` at `8d3c50a`):** the patches apply; the Japanese
  arm64 module without PGO (codegen 2.5 min, DOL `d4867b46` / `27a4261c`) beside the 0.60 CI zip's USA
  and European modules, release build `REGIONS="us eu jp"`. `--extract` of the RVZ (pinned DOL, 2.6
  s), the Japanese opening text and title, New Game through the opening at 1.00x to the first battle
  (1.00x; Z to 2x at 1.00x, 59.9 fps), the in-game menu's Language tab ("Japanese: the Japanese disc
  is in Japanese only"), a menu save state in `StateSaves/GEAJ8P` that boots, the state folders (a
  newer USA state in `StateSaves` not offered for the Japanese game; a European state there moved to
  `StateSaves/GEAP8P` and offered), the USA and European games still boot in the same build. Then,
  with the converted Japanese card files sent over: Import a save puts them in `GC/JAP/Card A`
  (a USA card save is refused for the Japanese game, as designed; so is a USA save state, and a
  Japanese state imports into `StateSaves/GEAJ8P`); Continue from file 2 reaches the world map and
  file 3 Pirate Isle's underground at 1.00x; flying the world map 1.00x at 30 fps, field speed 2x and
  3x (encounters off) 1.000x at 59.9 fps with no step-down; field speed in the opening 2x. The user
  once saw the window turn green (Metal, windowed, probably at the end of the field-speed run); a
  rerun with a capture every 10 s didn't show it. Not reproduced.

### Linux on older distributions (2026-10-20)

The AppImage catalog (AppImageHub) has a bot that finds GitHub projects publishing AppImages; it
opened a pull request to list v0.60.0-beta and its test failed: the test runs the AppImage on the
oldest Ubuntu LTS in standard support (22.04, glibc 2.35), and the release, built on 24.04, needed
`GLIBC_2.38` / `GLIBCXX_3.4.32` (the binaries and the libraries linuxdeploy bundles from the builder).
The `linux` job now runs in an `ubuntu:22.04` container with GCC 12 (22.04's newest, Dolphin's
minimum; CMake 3.22 is enough). Two things didn't build there: `std::ranges::contains` (GCC 13) in
upstream ModernGekko, now `std::ranges::find`; and Dolphin's `PlatformWayland.cpp` listeners, which
name events 22.04's Wayland headers don't have (`recompcore-wayland-old-headers.patch`, with the bind
versions capped to match). Measured on the container build: everything in the AppImage needs glibc
2.34 and `GLIBCXX_3.4.30` at most, the module glibc 2.4. A stock `ubuntu:22.04` with Xvfb, the usual
desktop libraries (ALSA, X11, GTK, Mesa) and no network (`unshare -n`) shows the launcher's home
screen; `--extract` of the Japanese RVZ gives the pinned DOL and the runner boots to the title
(software GL; a container needs `--shm-size`: the default 64 MB `/dev/shm` gives a bus error, as
Dolphin's memory arena lives there). The newer build machines are unaffected (both builds compile; WSL
`--wayland` still runs). The AppImage's name drops `-linux-` (the catalog's naming rule; `release.yml`
matches `-x86_64.AppImage`). Not yet in a release; after one, `/retest` on the catalog's PR.

### Romhacks (2026-10-18, branch `romhack`)

User request: play romhacks of the game, the first being **Maeson's rebalance** ("Skies of Arcadia:
Legends Maeson" 1.51, romhacking.net 2859: enemies, equipment, magic, ship parts, EXP curves; an
xdelta against the USA ISO, MD5 `3e7fa503...`, plus an optional 98-byte IPS, cleartonic's "hold B for no
random encounters", romhacking.net 5314). Research and the first tests: `docs/handoffs/HANDOFF-romhacks.md`.

**What a romhack can change, and what the module runs.** Files in `files/` are read from the
extracted folder, and nothing pins them (`MODERNGEKKO_REQUIRED_ASSETS_SHA256` is empty), so a romhack's
data files just work. `main.dol`'s data sections are read from RAM by the compiled code, so changed
tables work too. Changed **code** doesn't: the module runs the code it was compiled from, and the
runtime's SMC check only catches a changed chunk where it enters it through the dispatcher. Maeson's
disc has the hold-B code built in (a one-word branch at `0x800C1FC8` in the encounter function and a
cave made by rewriting the unrolled zero-fill at `0x800C88E4` as a loop): with the shipped ws22 module
the runtime flagged the cave's chunk (`smc_failed=1`) but the branch's chunk is reached by native calls,
so the old code ran and holding B changed nothing; a module compiled from the romhacked DOL ran it
(no battle in 60 s with B held, twice; one after 15 s without; `smc_failed=0`).

**What the release takes** (the user's choice, "options 1 + 2" of the handoff): a romhack whose
`main.dol` has the original's code (header and text sections) and any data, patched with the release's
own `.dolpatch`, on the release's module; and a few known romhack code changes, undone on import and
replaced by an option of the release's own (Hold B). Anything else that changes code is refused at
import with a message.

- `tools/mkdolpatch.py` writes `input-size`, `input-code-sha256` and `output-code-sha256` (SHA-256 of
  the 0x100-byte header and every text section in order: a change of layout changes it too),
  `data-original` lines for the original game data the patch changes (ws25: three bytes, the battle
  action table's first entry at `0x802DBB10`, `redirect_pointers`; Europe the same table) and the
  `known-change` lines of `patches/game/GEAE8P.known` (checked against the original). An older
  frontend never sees the new keys: the patch ships with its programs.
- `tools/dol_patch.cpp`: a DOL that is neither the original nor the output is checked by its code
  hash after undoing every known change whose bytes are all there (by name); the original's code
  means the patch applies (after cutting the file back to the original's size, so the new sections
  start clean), and the result must have the output's code hash; a romhack that changed a
  `data-original` byte is refused (it would lose that change or break the patch); the output's code
  hash with every run in place means already patched. `DolMatchesPin` is the release check: the
  pinned whole-file SHA-256, or the patch that makes that build (its `output-sha256` is the pin) and
  the same code with its runs in place. The pins (`MODERNGEKKO_REQUIRED_DOL_SHA256`, Android's
  `skies_dol_sha256`) and every build script stay as they were.
- Desktop: the runner and the launcher check through `DolMatchesPin`, the runner's log says
  "main.dol: modified game data (a romhack)", and the launcher shows "Ready: Skies of Arcadia Legends
  [GEAE8P, modified]". The launcher used to keep an existing import with the same disc ID ("Using
  existing extraction", or with an earlier release's import, only `sys/` taken again): a romhack and its
  original share the disc ID and can share the file table and the DOL too, so the disc picked is now
  always extracted (3-7 s).
- Android: `PatchDol` and the launcher's check at every resume (`SkiesNative.dolMatches`, which
  replaced the activity's own SHA-256 of `main.dol`) go through the same code; a romhack that changes
  code gets "This disc's game code is modified...".
- **Hold B** (ws25, Settings → Gameplay, the in-game menu, Android Settings; `[Skies] HoldB`): no
  random battle while controller 1's B is held, on foot or sailing, as cleartonic's patch; it reads the
  game's own `PADStatus` buffer, so remapped controls count (`patches/game/README.md`, ws25).

Checked 2026-10-18 on WSL (Linux release, USA and European games), Windows (release, LLVM + PGO
module) and the Retroid (the debug test app): a Maeson import plays at 1.00x on the release's module,
Hold B stops encounters only while B is held, a disc with changed code is refused; details in the
handoff.

**Save states per disc** (2026-10-18, after the merge): a state holds the DOL's data, so one made with
the original game brought the original's item and magic tables into the romhack (and the other way
round; `RestoreBootDolCode` brings back code only), and a romhack keeps the disc ID, so the game-ID
check doesn't stop it. `RomhackTag(game_root, patch)` (`tools/dol_patch.cpp`): "" for the original
disc, else 8 hex digits of SHA-256(data sections + `sys/fst.bin`), the data sections only those inside
the original's size (the patch adds its own past the end) with the patch's `data-original` bytes put
back, compared with the patch's `input-data-sha256` / `input-fst-sha256` (`mkdolpatch.py --fst`). A
romhack's states live in `StateSaves/romhack-<tag>`: the runner passes it to the runtime
(`RuntimeConfig::state_directory`, `File::SetUserPath(D_STATESAVES_IDX)`, so the in-game menu and
auto-save use it), the launcher's Continue, state list and Import a save use it
(`GameStateDirectory`, `SaveImportGame::state_directory`), and on Android the launcher activity calls
`SkiesNative.useStateFolder` at every refresh (the process's state folder, and Continue's); Back up
saves takes the romhack folders too. Memory card saves stay shared, as the romhack's author meant.
Checked: Maeson's tag `4d5febec` on WSL, Windows and the Retroid (auto-save there, Continue offers it),
the USA and European originals "" (states in `StateSaves`). Android's Start Game then got the
desktop's second line, "Ready: Skies of Arcadia Legends [GEAE8P, modified]" (when the state folder is
a `romhack-` one), and its no-disc hint names both discs; the picker import (a code-modified disc
refused with its message, Maeson imported) was checked on the Retroid too (HANDOFF-romhacks).

Not covered: romhacks of the European disc are taken the same way, but there's no known-change
table for it (none found yet).

### Live language switch (research, 2026-10-18)

Static analysis of the European DOL (EU addresses; V = read in the disassembly, I = inference), for
switching the language without a restart. Not built.

- **Boot only (V):** the game-mode dispatcher `0x801DDE9C` (mode at `r13-28916`) runs mode 0 once:
  clamp `g_langIndex` (`r13-28744`), store gameLangId (`r13-32448`, getter `0x801DD188`), load the
  `.SOT` (`0x801CE570`), build its directory (`0x801DD504`), then `0x801DD3EC`, which calls 63
  initialisers that fill fixed string-pointer tables (items, magic, ship parts, shops, pause menu,
  WmemTbl's 11 pointers via `0x801A5E54`, ...). Each of the three has one caller; nothing re-enters
  mode 0. The initialisers allocate nothing and can be re-run. The text font byte `0x803140F3` is
  rewritten from `g_langIndex` every frame (`0x801DE980`).
- **Memory (V):** the `.SOT` and its 4992-byte directory come from a text heap of 0x22500 bytes
  (created at `0x801DE4CC`, handle `r13-28708`), read synchronously, never freed. Sizes: English
  132111, French 134921, German 135308, Spanish 134145 (104 entries, same names). A second stock load
  can't fit: a switch must reread into the boot buffer in place, so the boot allocation has to be
  German's size whatever the language.
- **Follows a change:** the string tables after re-running `0x801DD3EC`, the font byte, the disc
  error screens and per-frame draw offsets at once; language-named files (`.mll` suffix via
  `0x8012B208`, battle command windows, shop / bounty graphics) at their next load; field scripts carry
  all four languages (labels `MA` / `MFA` / `MGA` / `MSA`, the VM has no language branch of its own, so
  probably a script test on the font byte, I) from the next event. A window open at the switch keeps
  pointers it copied (I).
- **Design, if built:** a game patch with a boot hook (allocate 135308 bytes) and a cave routine run
  from the top of the main loop on a request word from the menu: set the language words, reread the
  file into the same buffer, rebuild the directory without allocating, call `0x801DD3EC`, ack. Only
  where no text window is alive (the title before its menu, field free-roam); the flag for that is not
  known yet. Save states would need the language re-applied after a load.

### Dreamcast music (2026-10-17)

Requested by a player: the Dreamcast version's music as an option. The Dreamcast music is
sequenced, played by Sega's Manatee-family driver (`BONITO.DRV`, "bonito ver.2.00.00.00 alpha3",
DigitalMedia 2000) on the AICA's ARM7 from MLT banks, so the port runs that driver: the player
imports the files from their own Dreamcast disc, and an emulated AICA plays them while the game
patch mutes the GameCube music (`patches/game/dcmusic.c`, see `patches/game/README.md`; game patch
ws22).

- **The data:** the GameCube banks were converted from the Dreamcast ones and keep their names:
  `sound/m0231.samp` + `.info` is `SOUND/M0231.MLT`; `tone`, `s1000000`, `b7000000` are banks 0, 1
  and 7 of `ARESNEW.MLT`. The game asks for music as Dreamcast (bank, data number) pairs and the bank
  slot is the Dreamcast bank number (M02xx bank 2, M03xx 3, M04xx 4, M5xxxxxx 5); sequence counts
  match for every M02/M03/M04 bank. GameCube-only music: `m0383`, `m0384` (and `s1000000` data
  34-38); those keep the GameCube music, as does any bank without an imported MLT (allow bit 0).
  Disc 1 has 116 `M*.MLT`, disc 2 adds `M0282`. The European disc 2's event banks (`M5*`) are slowed
  6/5 for 50 Hz (tempo 600 vs 500 ms per beat), so the import keeps an NTSC disc's copy over a PAL one.
  Research: the decomp's `docs/sound.md`.
- **The streamed songs (2026-10-18):** `m01`-`m04` aren't sequences but DSP ADPCM streams
  (`sound/m0n_L.dsp` / `_R.dsp`, 22050 Hz; decomp `docs/sound.md` *Streams*): `m01` the intro
  (`field/me299a.sct`, from the text screen on; the intro has no sequence at all), `m02` the title and
  the staff roll, `m03` a story scene (`me298a.sct`), `m04` the ending. The Dreamcast's
  (`SOUND/M0nS.P16`: 16-bit PCM, `.P04`: the AICA's 4-bit ADPCM, low nibble first; 44100 Hz, stereo
  in 0x2000-byte blocks, left and right in turn; no header; `M02S.P04` decodes to `M02S.P16`, envelope
  r = 0.999) compare to the GameCube's (lengths GameCube / Dreamcast 128.25 / 122.60, 93.42 / 93.44,
  121.12 / 124.46, 340.02 / 340.03 s):
  - `m02` and `m04` are **the same recordings** (sample-aligned, same level; converted, they
    correlate 0.999 with the GameCube files), so they stay the GameCube's and aren't imported.
  - `m03`: the same recording (correlation 0.98-0.999 in 20 s windows, 0.80 at 20-40 s) with
    another volume balance (the GameCube's quieter at 40-60 s, louder from 80 s), 3.3 s more at the
    end, mastered hotter.
  - `m01`: a different cut, 5.6 s shorter (about 0.9 s behind by 15 s, apart after 45 s), mastered
    about 2.5x hotter.
  Disc 1 has `M01S.P04` (and `M02S.P16`), disc 2 `M03S.P04` (and `M02S.P04`, `M04S.P16`); the
  European disc 2's are the USA's. (Until 2026-10-18 these notes said the GameCube `m04` was 234 s
  and that the recordings differed in length, the reason the streams stayed GameCube: wrong.)
  How `m01` and `m03` play: `DiscIO/SkiesStreams.cpp` (`recompcore-dcmusic-streams.patch`) converts
  each, once, into a file laid out exactly as the GameCube one (its header, size and coefficient
  pairs; the recording resampled to its rate, windowed sinc, and matched to its RMS over their common
  length: gain 0.23 / 0.25 for `m01`, 0.75 for `m03`; a longer one faded out over 1.5 s at the
  GameCube's end; each 14-sample frame encoded with the pair and scale that reproduce it best;
  against the Dreamcast recording the result is 31-37 dB down), cached as
  `DreamcastMusic/STREAMS/m0n_l-<key>.dsp` (the key hashes both GameCube headers and sizes, the
  source's size and a version), and `DirectoryBlob` reads it in place of the GameCube file while the
  track is enabled (`SetEnabled` from `SkiesMusic::Poll`: `m03` with the Dreamcast music, `m01` too
  with `[Skies] DreamcastIntro`, default on; the launcher's and Android's **Intro music** row under
  the import). The game streams it as before, so its starts, fades, stops and savestates are
  untouched; with the same coefficients a switch mid-stream changes the data from the next read (a
  click at worst; checked: Music off and on during the intro, the stream plays on, no burst in the
  DSP dump). Until a track's file is made (a background thread started by the first poll that
  enables it; both tracks in about 3.5 s on WSL), the GameCube one plays. The import copies
  `M01S` / `M03S` (16 MB limit); music imported before that says "import again for the streamed
  songs". Checked on WSL 2026-10-18 (Linux release build, USA disc 1 + European disc 2 CHDs): the
  intro served from the converted files 16 s after boot; with Intro music GameCube only `m03` is
  enabled and the intro reads the GameCube files. Windows (release build of the branch, CHDs imported
  over `\\wsl.localhost`): the same converted files byte for byte; the intro recorded with the A/V
  rig differs from a GameCube recording through the whole song and runs at 1.00x. `m03`'s scene
  itself not reached in game. Android (Retroid, branded debug test app `skies-recomp-dcs` around the
  ws25 module, a ws25 USA game and the music pushed by adb, the cache removed first): the Sound tab
  shows **Intro music** under the import ("both streamed songs"); the device converted both tracks in
  5.3 s, byte for byte the desktop files (MD5), before the intro reached its song; the intro played
  stream `m01` at 1.003x. The Android import itself (picker, CHD) not tried.
- **Driver protocol:** as dc-manatee's `host_protocol.md` (Manatee 1.1) with Bonito's work table at
  image +0xC0: port status `0x12600`, flag byte `0x12400`, bank table `0x14000`, host commands
  `0x12200`; SMSB version 2. Commands used: 0x01 play, 0x02 stop, 0x81 master volume (0xF0 = 15, the
  maximum), 0x86 MIDI message (the towns' channel volume), 0x80 stop all. A Bonito sequence doesn't
  end by itself: at its end the port status word at +0x18 becomes 1 and the port holds (still
  "playing"); the Dreamcast game advanced its lists on that. Here the GameCube sequences stay the
  timing master (their end starts the next pair), and the segment lengths match: `M0460` segments 9,
  0-3 are 3.733 / 19.870 / 13.253 / 13.264 / 13.259 s on the Dreamcast against 3.72 / 19.92 / 13.28 /
  13.18 / 13.28 s start to start in the game (frame resolution), so lists stay in step.
- **Reverb (2026-10-21, issue #8):** the driver plays through the AICA's DSP only once the game
  selects an effects program (`sdSndSetFxPrg(prg, out)`: host command 0x84 with the program in
  byte 2, then 0x82 with the output set; dc-manatee's `host_protocol.md` and `docs/notes/fx_format.md`).
  The port never sent it, so every voice's effect send went into a DSP with no program and silent
  outputs (EFSDL 0), and the music played dry, as the reporter heard against the DSF rips in
  Highly Theoretical. Skies has one program and one output set, both in `ARESNEW.MLT` (SFPB
  `ares2_1st.FPD`, ring buffer code 2 = 64 KB, SFPW 0x10040 bytes at 0x18000; SFOB version 2, EFREG
  0-7 at level 15 panned left / right in turn); no song MLT carries FX data, so each player sends
  `sdSndSetFxPrg(0, 0)` once after `ARESNEW.MLT` (`recompcore-dcmusic-fx.patch`). Our `sdSndStopAll`
  (bytes 6 and 7 zero) keeps it. Checked offline with a render tool around the same Highly
  Theoretical calls (`GameCube-Research/.../dcfx/render.cpp`): the program loads (86 COEF, 346 MPRO
  words), the outputs open (EFSDL 15), no driver error; the town theme `M0231` comes out 0.8 dB
  louder and wider (side signal +56%, left/right correlation 0.84 to 0.66). Cost: Highly
  Theoretical runs its DSP dynarec only on 32-bit x86, so 64-bit builds interpret it: a chip renders
  at 17x real time instead of 28x on the WSL PC, 9.9x instead of 15.5x on the Retroid Pocket 5; the
  game's speed on the Retroid was unchanged (Pirate Isle, 0.994 without, 0.999 / 0.995 with). The
  user compared both on Windows (Pirate Isle village) and preferred the reverb ("sounds right").
- **Engine:** `AudioCommon/DCMusic.cpp`. Two players, each its own emulated AICA with the driver
  (`DCMusic::PLAYERS`): a paused song (`MusicPause`: the field or world music during a battle) keeps
  its chip, frozen (not rendered at all), while the battle music and the fanfare play on the other,
  and resumes exactly on its continue. A player with nothing to play isn't rendered (2 s of release
  tail after a stop), so the second chip costs CPU only while both are heard. Each loads the driver
  image at sound RAM 0, downloads `ARESNEW.MLT` and each song's MLT as `sdMultiUnitDownload` does (bank
  table entry, then the data), and runs Highly Theoretical's `dcsound` (GPL-3, `lib/HighlyTheoretical`,
  pinned `2998a4b`) inside `Mixer::Mix`: real time whatever the emulation speed, silent while paused,
  not in savestates. Its own Hermite resampler (44.1 kHz to the output rate; Dolphin's `MixerFifo`
  would rescale the pitch with the emulation speed). Fades and the stop / freeze after them are applied
  per player to its output in AICA samples (`DCMusic::Fade`; the driver's own downward fades jump to
  the target). Level: the driver at full master volume is about 1.4x (3 dB) quieter than the
  GameCube's music (battle theme `m0459` from its start, RMS 2355 against 3412; peaks 19839), so it is
  mixed at 1.4x (`DEFAULT_GAIN` 358/256). The player's volume applies after `Mixer::Mix` (the output
  stream's), so it covers this too. About 28x real time per chip on the desktop.
- **Frontend:** `Core/SkiesMusic.cpp` (polled from `SkiesMenu::FilterPad`, and after a state load):
  starts / stops the engine with `[Skies] DreamcastMusic`, writes the patch's allow bits per bank slot
  from the imported files' SMSB counts, tracks the current and the paused song (sequence, player,
  the bank's default volume at slot +0x38 as the Dreamcast sequence's level 1), and turns the ring's
  events into requests to the player that holds the sequence. The magic goes into the patch's block
  whatever the option, so the patch follows the music while the GameCube's plays and switching the
  option on mid-song takes it over (`dcm_frame` mutes it and posts its start). A block without the
  magic (a savestate from before ws22, or the first poll) is initialised with no song (zeros would say
  sequence 0, a valid MusyX id). After a state load, or a song the patch didn't see start (an old
  savestate), `Restart` reads what plays from the game (`bgm_seq` and its music list; `SndInit`'s flag
  `0x803474E0` first, as before the sound layer starts everything is zeros) and the song starts again
  on the Dreamcast from its beginning; a paused one starts again at its continue. The towns' adaptive
  music sets controller 7 of channels 10-14 every frame (and 17, beside 14: no Dreamcast channel, left
  out): a per-channel table in the block (ws22), sent on change and every 30 polls, not events (6 a
  frame would overrun the 12-entry ring). The in-game menu's Dreamcast tab (Sound until 2026-10-20) has
  Music (GameCube / Dreamcast; without the import it says to import the disc in the launcher).
- **Import:** `AudioCommon/DCMusicImport.cpp` reads a GDI (track files beside it) or a CHD (libchdr,
  BSD-3, `lib/libchdr` pinned `607694c`; MAME stores tracks padded to 4 frames, so disc 1's track 3
  starts at CHD frame 45004), checks IP.BIN ("SEGA SEGAKATANA", title with "ARCADIA"; the disc number
  is at +0x2B in "GD-ROMn/m"), and copies `BONITO.DRV`, `ARESNEW.MLT` and `SOUND/M*.MLT` into
  `<user>/DreamcastMusic/` with `sources.txt` (file and region) and `discs.txt`. Desktop: the
  launcher's Settings, Dreamcast (Sound until 2026-10-20; Music row once imported, "Import a
  Dreamcast disc..." with a GDI / CHD picker, Remove) and `--import-dc-music IMAGE`; Android:
  Settings, Dreamcast (CHD only: a GDI's track files can't be opened beside a document the picker
  hands over), `SkiesNative.importDreamcastMusic`. Since 2026-10-20 the import also takes extra files
  (`DCMusicImport::ExtraFile`: disc, path, SHA-1, destination) for *Uncensored*, and Remove deletes
  those too.
- **Checked in game (WSL, ws22 USA module, `SKIES_DCMUSIC_DUMP` debug dumps on game time against
  Dolphin's DSP dump):** the music muted and played on the Dreamcast; battle start (fade to pause,
  battle music on the other player), victory (fade-stop, fanfare from `ARESNEW` bank 1, the world
  music continuing on its frozen player), game over (fade-stop, `M0367`), the camp menu (`SndMasterVol`
  to 37/100 and back), the option switched off and on mid-song both ways, old savestates (song taken
  over from the music list), patch-made savestates, a 5-pair list (`M0460`, poked) and the world map's
  channel volumes. Not listened to on WSL (no audio there); the GameCube mix has a slowly varying DC
  offset in silence, also without the option. The user's sign-off before it shipped in v0.10.0-beta:
  "We've verified everything pretty much works right" (2026-10-17). Import: both of the user's CHDs and the disc 1 GDI
  (116 + 1 banks).
- **Builds:** `AudioCommon/CMakeLists.txt` enables it when `lib/HighlyTheoretical/Core/dcsound.c`
  exists (`HAVE_DCMUSIC`, `SKIES_HT_DIR`) and CHD reading when `lib/libchdr` does
  (`HAVE_LIBCHDR`, `SKIES_LIBCHDR_DIR`); without them the port builds as before. HT's `yam.c` defines
  `__fastcall` as x86's `regparm(3)` on every non-Windows target, so arm64 builds pass
  `-Dregparm(x)=` (a compile option: CMake drops function-style macros from compile definitions).
  Licences in `release/THIRD-PARTY.md`; packages carry `licenses/libchdr-LICENSE.txt`.

### Uncensored (2026-10-20)

User request: a setting for the art the Western releases changed. Research (GameCube-Research,
`targets/SkiesOfArcadiaLegends`, *Uncensor*): only the Japanese Dreamcast release, Eternal Arcadia
(v1.009, Redump track 1 MD5s `2d53dfff…` / `b83bd0f8…`), has the originals. The Japanese GameCube
disc was censored too (CERO 12+, 2002) and its Pirate Isle and Sailors' Island art matches the USA's.
The Dreamcast and GameCube share the formats (MLD archives of Ninja chunk models, NJCM / NJTL / POF0 /
NMDM); the GameCube is big-endian, AKLZ-compressed and has GVR textures instead of PVR.

- **What converts** (`tools/uncensor/`, README there): for each Dreamcast file that differs between
  the Japanese and US discs, a model is replaced when the US Dreamcast block converts byte for byte
  into the GameCube one (so Legends didn't remake it) and it names a character texture (`tc…`) or
  uses a texture the US release added (the tavern sign's `tt04a500/501`); character textures are
  re-encoded in the GameCube original's format (CMPR, C4 / C8 with their palette, RGB5A3; header,
  mips and size kept); a Japanese-only texture is added (CMPR, GCIX index = the Dreamcast GBIX index)
  only when a swapped-in model uses it; US-added textures nothing uses any more are blanked. 70 files
  on each of GEAE8P, GEAP8P and GEAJ8P: 56 model swaps, 108 texture re-encodes, 3 additions, 2
  blanks (Dyne `tc0023`, Gilder `tc9015` + his cigar texture, Don `tc0713`, Bellena `tc0406`, the
  tavern houses, drunk faces / drinks `tc0100`, `tc0113`, `tc0206`, `tc0628-0630`, `tc9034` wine,
  crew `CR012` / `CR018` in battle).
- **Same size:** the result is recompressed to exactly the original file's byte count. The game's
  AKLZ reader (`fn_801C6F1C`, USA) streams the file in 128 KiB pieces through a 4 KiB ring from
  `0xFEE` and stops when the **input** runs out, and a savestate keeps the disc's file table in RAM:
  a file of another size, after loading a state, is read at its old place and the game overwrites
  its own code. The compressor parses optimally (literal 9 bits, reference 17, every candidate in
  the window; it beats Sega's by up to 4 %), then grows the stream to the exact size by turning a
  reference into a literal plus a shorter reference (+1 byte) or splitting one (+2).
- **Pitfalls found:** MLD entry lists also hold global texture IDs (`0x80000000 | n`): a splice must
  shift only values inside the file (else the village sky went black); battle character archives
  (`bchara`) don't align their first texture to 32 bytes; identical NPC entries share one GameCube
  block and the GameCube orders entries differently (pair by table ID and name, duplicates by
  content).
- **The manifest** `Data/Sys/Skies/uncensor-manifest.json` (`tools/uncensor/make_manifest.py`, 135 KB
  compact): per game ID and file, the Dreamcast source (disc, path, SHA-1), the edits in order (`model`
  with entry / slot and both blocks' SHA-1s, `tex`, `tex_add`, `tex_blank`), the GameCube file's SHA-1
  and the result's (`dec_sha1` of the decompressed result, `size`). No game data, and the US Dreamcast
  disc is only needed to make it: players import only Eternal Arcadia.
- **The converter** `DiscIO/SkiesUncensorConvert.{h,cpp}` (C++20, no Dolphin headers, no exceptions):
  applies one entry and checks every SHA-1; `tools/uncensor/convert_test.cpp` runs all 210 against the
  Python reference outputs (all byte-identical decompressed, exact size; 12 s on WSL, 0.3 s worst).
  CMPR endpoint selection is double-precision power iteration: `fp-contract` is off in that file so
  ARM builds give the same bytes.
- **Import and runtime** `DiscIO/SkiesUncensor.{h,cpp}`: the Dreamcast import (`DCMusicImport`, now
  also walking `FIELD/`, `BCHARA/`, `BATTLE/`) copies the manifest's files from a matching disc into
  `<user>/DreamcastUncensor/dc/disc1|disc2/`; `Prepare(game_root)` converts the game's files into
  `<user>/DreamcastUncensor/<disc ID>/<files path>` with a `.src` stamp (the source's size and time),
  which the launchers run after an import and the runner on a thread at boot when files are missing
  (a game extracted again). `DirectoryBlob` registers each file and asks `Redirect(path, offset)` on
  every read: the converted file while `[Skies] Uncensored` is on, decided when a file is read from
  offset 0 so a load in progress never mixes the two. Same size, so states made either way load.
- **Settings:** launcher Settings, **Dreamcast** tab (the Dreamcast disc import with Music and Intro
  music moved from Sound, then Uncensored: a dropdown once files are converted, else Off with what to
  import, and a line like "70 of 70 files converted"); the in-game menu's Dreamcast tab (Music,
  Uncensored, Off with a hint until `SkiesUncensor::Available()`); Android's Dreamcast tab
  (`SkiesNative.describeUncensor`, the import converting right away). `--import-dc-music IMAGE` also
  copies and converts.
- **Checked** (WSL, Linux release build of branch `uncensor`, Japanese game GEAJ8P, portable test
  folder): `--import-dc-music` of the two Eternal Arcadia GDIs copied 66 + 4 files and converted 70
  in about 5 s; the runner from a savestate made with the original files, warped to Pirate Isle `e`
  (`me002e.sct` into `0x80305770` (JP), field state 0xF): RAM holds the Japanese Dyne block with
  `Uncensored = 1` and the GameCube one with 0. Earlier the same files (Python outputs, identical when
  decompressed) were seen in game on Windows: Dyne smoking in his cabin, the village sky, eight towns
  warped into. Windows release build of the branch (2026-10-20, `C:\dev\SkiesRomhack`, portable test
  app `C:\dev\SkiesUncensor\app`): `--import-dc-music` of both GDIs converted 70 of 70 for each of
  GEAE8P, GEAP8P and GEAJ8P, all 210 byte-identical to the Python reference. Not yet: the GUI picker
  import, macOS / Android builds.
- **Gilder's victory pose (2026-10-20):** not an
  effect format after all. `beff/pcwin.mlk` (identical on all three GameCube discs) is an archive of
  (id, offset, size, type) whose entries are small whole MLDs; the type is only the padding Sega
  added (the loader `fn_8006E244` reads id, offset and size). The Japanese pose needs entries
  1800100 (`e1800100`: one quad and six ARGB4444 VQ smoke frames, `e0200502-507`; the US holds Willy,
  `mc9015`) and 6700526 (`ob9001`, the pistol: same model, a different motion), plus the end of
  Gilder's battle script `bchara/ma0050.std`. That script is a table of typed records (u16 type, 3,
  0, size, offset; each type a fixed size, `fn_8003617C`; records 8-aligned); a record's first u16 is
  its **action**, and actions 26, 27 and 28 are the three victory variants the game picks from. Only
  variant 26 differs: Willy in the US, the smoke in Japan (twelve spawns of effect 1800100, type 3
  records). The other two (pistol spin, hand to the mouth) are the same in both, which is what tests
  kept showing until a test build swapped the labels of 26 and 27; then the puffs drew. Converter:
  `tools/uncensor/victory.py` (first written in the research folder's `uncensor/victory/`): `mld_to_gc` converts a whole
  Dreamcast MLD (header, entries, lists, texlists, NJCM via `block2gc`, NMDM = all 32-bit words but
  the type/interpolation pair, PVR to GVR: ARGB4444 to RGB5A3, plain RGB565 stays RGB565, the rest
  CMPR) and matches the 37 unchanged entries byte for byte up to the texture pixels; `std_plan`
  keeps the GameCube's records up to 978 and converts the Japanese ones with a per-type word layout
  (16-bit pair, 32-bit word or kept bytes) learned from the US Dreamcast and GameCube files (968 US
  records reproduce exactly). Sega's tools: entry names are 16 bytes and the words after them get
  swapped anyway; a texture name's terminator can overwrite the `P` of the next `POF0`. In the
  manifest as three ops: `mlk_entry` (entry id, GCIX index), `std_records` (runs of GameCube or
  Japanese records, and the word layouts of the record types it converts: structure, not game data)
  and `pad`; the C++ port (`MldToGc`, `MlkReplace`, `StdRebuild`) matches the Python for all three
  discs (`convert_test`, now 216 files).
- **Decompressed size:** a converted file must not decompress smaller than the original. A
  `pcwin.mlk` of 651,480 bytes (original 761,016) made a later `malloc(0xA0)` for a file handle fail
  at battle load (`fn_801C63EC`, its assert, then writes through NULL); padded with zeros to the
  original size the same data loads.
- **Testing battles by poking the party** (Japanese game: party list `0x8030B59C`, count
  `0x8030B228`, records `0x8030B274` + 0x5C each with current HP at +0x18, join flags
  `0x8031063C` = `0x638C` for Vyse, Aika and Gilder): Gilder alone freezes at victory variant 26
  even with the original files (the same failed allocation), so test with three members (Vyse and
  Aika at 0 HP still act). States in the WSL test folder `~/projects/skies-uncensor-e2e/states`
  (`jp-09` world map with Gilder, `jp-12` the battle), scripts in its `tools/`. Vyse and Aika only
  stand at 0 HP because of the **Invincible** cheat; with it off (`config:Dolphin.Skies.Invincible=0`)
  they don't count for the victory, which is then Gilder's. **A state taken in a battle already holds
  the battle's files:** from `jp-12` (`victory12.sh`) the smoke played four times of four, but the
  log (below) showed nothing loaded during those runs: it was the converted data the state had been
  made with. The real test starts on the world map: `victory11.sh GAME` (from `jp-11`, walk into a
  battle at 4x encounters, Attack until it ends) loads `bchara/ma0050.std` at the battle's start and
  `beff/pcwin.mlk` at the victory, both served converted.
- **The log line:** `SkiesUncensor::Redirect` writes "Uncensored: PATH from CONVERTED" (Disc IO,
  notice level) each time a file is served converted from its start; with `Logger.ini` `[Logs] DIO =
  True`, `[Options] WriteToFile = True` it lands in `Logs/dolphin.log` (desktop and Android). A
  runner saves its config on exit, so edit `Logger.ini` only with the game stopped.
- **Checked in a normal build (2026-10-20, WSL, Linux release build):** the import of disc 1 copied
  `BEFF/PCWIN.MLK` and `BCHARA/MA0050.STD` and converted both (byte-identical to the reference,
  `pcwin.mlk` padded to 761,016 decompressed); the original Japanese game with `Uncensored = 1`
  played Gilder's smoke pose (seen by the user).
- **Vigoro in Aika's cell (2026-10-21):** only `A116AG02` (the Grand Fortress prison scene, event
  `e6g002` of `me116a.sct`, Gilder in the party) differs: the West gave Vigoro a model of his own,
  `tc9014` (a black sleeveless top), where the Japanese scene uses his regular outfit `tc9003` (the
  blue armour). The Japanese model has 79 bones against 50 and Legends remade the GameCube one
  (0x8e80 against 0x6600), so entry 2 is swapped whole (`uncensor.py` `WHOLE_CHARACTERS`): the model, its five motions (op
  `motion`: the NMDM / POF0 chain padded to 32, converted like the victory pose's; the US Dreamcast
  ones convert exactly into the GameCube's) and its textures, which take the Western model's nine
  texture slots (op `tex_swap`: renamed, Japanese pixels as new CMPR with mips). Adding the textures
  and blanking the old ones came out 5,699 bytes too big (zero runs cost 2 bytes per 18 in AKLZ);
  the slots fit the original's 687,375 bytes exactly. Converted on WSL, Windows (all three games)
  and the C++ test (219 of 219).
- **Vigoro checked in game (2026-10-21, WSL, the Japanese game):** no save reaches the scene, so the
  test pokes its start condition. `me116a.sct` (decoded with SALSA, SoAModTools' script tool) calls
  `me116ag02` from `loop` when `IntVar 15` is 2300 (a switch on it; the other cases are the other
  ways in) and `BitVar 301` is clear. `IntVar` / `BitVar` are at USA `0x8030E3E4` / `0x80310B3C`,
  Japanese `0x8030DE64` / `0x803105BC` (European, unchecked: `+0x3680`, like `BitVar` in the address
  map); bit N is byte N / 8, mask `1 << (N % 8)` (SALSA's reading). Poking both and warping into `me116a` plays the scene: the log shows
  `field/a116ag02.mld` served converted, and Vigoro wears his blue armour (with Uncensored off, the
  black top); the whole scene plays to the end with no errors. The test folder's import had to be
  redone first: it predated the Vigoro conversion. Then on **Windows** (the test app, all three
  games: the European addresses above confirmed) and on **Android** (Retroid Pocket 5, test app:
  disc 1 imported again through the picker, 73 files, `a116ag02.mld` identical to the reference; the
  scene from `jp-02` the same way, full speed) and on **macOS** (arm64, the Mac session: disc 1
  imported again, converted in 0.5 s, the Japanese game from a card save's state): the same result
  on each.
- **Before the release (2026-10-21):** the Windows launcher's own import (the user, through the file
  picker, both GDIs, into an empty data folder): 73 files for the selected USA game, identical to
  the reference, the copied disc files and music identical to the command-line import; the USA game
  served the 6 converted area files on the warp tour, and the Japanese game converted its 73 by
  itself at start (identical) and played Vigoro's scene. Android's update path: a test build from
  before Uncensored, then the current one over it: `Sys` extracted again with the manifest, "73 of 73
  files converted" (debug-signed test app; the release-signed update over v0.60.0 needs a CI build).
- **Test APKs packed an old `Sys`:** `jni/CMakeLists.txt` copies `Data/Sys` into the app's assets
  only when CMake configures, which a reused build folder skips, so the first Vigoro test APK had the
  previous manifest, and a fresh local folder got no `Sys` at all on its first build;
  `tools/android-ws-build.sh` now copies `Data/Sys` itself before Gradle (CI's APKs were fine).
- **Checked 2026-10-21:** Windows test app (all three games imported, 216 then 219 files identical to
  the reference; each game warped through Pirate Isle `e`, the tavern, Maramba and three more areas:
  the log shows the 6 converted area files served, no errors); macOS arm64 (the Mac session: build,
  both Eternal Arcadia GDIs imported, 72 converted per game, no mismatch); Android, Retroid Pocket 5
  test app (CHDs made with `chdman createcd`, picker import 68 + 4 files in about 18 s, 72 byte-exact
  pulled back, the Japanese game's warp tour serves the same 6 files at 59.9 fps, a battle loaded
  from disc serves both victory files).
- **Android Sys:** the app extracted `Sys` again only when Dolphin's git revision changed, which our
  releases never do (patches on one revision), so an updated install would have kept a `Sys` without
  `Skies/uncensor-manifest.json` and imported no Uncensored files. `DirectoryInitialization` now adds
  the package's `lastUpdateTime`. (A first APK from a fresh worktree also lacked `assets/Sys`
  entirely: CMake copies `Data/Sys` into the assets during the build, after Gradle packed them; a
  second build has them. CI's APKs have them.)
- **Not covered:** the drunk sailor model Legends remade (`tc0102` in `A004AB05`, 0xc300
  against 0x8520), and everything that needs a script: the drunk sailor's entry (`0xc21` in `A004A`),
  the Hamachou party (disc 2), Ramirez's blood (`ME131I.SCT`), the "loqua" text.

### HD textures (2026-10-17)

Players import an HD texture pack they downloaded; the port never ships one (the pack tested, "Skies
of Arcadia HD v0.06" by Bighead and frozenwings, has no licence to redistribute). Status, test setup and
history: [handoffs/HANDOFF-hdtextures.md](handoffs/HANDOFF-hdtextures.md); the patch:
`recompcore-hd-textures.patch` (+ the launcher in `moderngekko-local.patch`).

- **Loading** is Dolphin's own custom texture loader (`GFX.ini [Settings] HiresTextures`, textures in
  the user directory's `Load/Textures/GEA/`; `GEA` covers both discs). Speed with the pack on: Windows
  3x 1.000, Retroid first battle 1.003 (PNG pack).
- **Import** (`VideoCommon/TexturePackImport.cpp`, shared by the launcher, `--import-texture-pack`
  and the Android app): a `.7z`, a `.zip` or a folder; only `tex1_*.png/.dds` inside the pack's
  `GEA` / `GEAE8P` / `GEAP8P` folder are copied (the pack's `Optional/` extras, French text and the
  other flight meter, are left out), or every `tex1_` file when the pack has no such folder (the "HD
  Texture Pack 4x Upscaled DDS v1" by Shoopkid, six archives with `UI/`, `Characters/`... at the top;
  `__MACOSX/` resource forks skipped), CRC-checked, into `Load/Textures/GEA.importing/`, then moved
  into `GEA/`: an import **adds** to the packs imported before (since 2026-10-18; it used to replace
  them), a texture of the same file name (Dolphin's key) is the new pack's; duplicate names inside a
  pack dropped. `skies-texture-pack.txt` there records the packs' names (one `name=` line each) and
  the counts of everything in `GEA/`, recounted after an import that adds. Remove deletes `GEA/`.
  A pack with no textures of its own but `.7z` / `.zip` files in it (a pack's archives put into one
  folder or archive by the player, 2026-10-19) imports each of them in name order as if picked one
  after another (`recompcore-hd-textures-nested.patch`): unpacked into `GEA.unpacking/` first, one at
  a time, and deleted after; one level only; archives without textures skipped. The Android picker
  takes several files at once (imported in a row, "Archive N of M"). The six 4x archives zipped
  into one 7.3 GB `.zip`: 274 s on Linux, the same 15497 textures.
  The six 4x archives one after another on Linux (2026-10-18, `--import-texture-pack`): 15497
  textures, all BC7, 8.7 GB; 2-5 s each for 01-05, 263 s for `06_SoAL_HD_Unsorted_Assets` (6.5 GB,
  one 7.5 GB solid LZMA2 block, 64 MB dictionary), under 100 MB of memory. Only 23 names are in both
  06 and the others. Its `02_SoAL_HD_Characters.7z` is a .zip (the import goes by the first bytes).
  `.7z`: the LZMA SDK 23.01 (`lib/lzma-sdk`); LZMA / LZMA2 / stored folders are decoded as a stream
  with a window no larger than the folder (the packs are one solid 256 MB-dictionary block: 732 MB out,
  a few hundred MB of memory); other methods through the SDK in memory (refused above 1 GiB). Times:
  Linux DDS .7z 4.2 s, PNG .7z 3.8 s, PNG .zip 0.7 s; Windows DDS .7z 6.4 s; Retroid DDS .7z 6 s
  (441 MB peak), PNG .7z 5 s.
- **Switching**: launcher Settings, Graphics, HD textures (a new import turns it on); in game the
  menu's Graphics row, which the texture cache picks up at its next frame.
- **mGBA's LZMA SDK (Android).** The Android app builds Dolphin's mGBA (desktop: `USE_MGBA OFF` in
  ModernGekko), which links an older copy of the SDK with the same function names; the import called
  mGBA's `SzArEx_Open` with our struct layout, read a garbage file count and built a 6 GB vector
  (the app killed for memory, nothing written). Our copy is compiled with
  `VideoCommon/Skies7zPrefix.h` forced in (`Skies7z_` names, the 95 the library defines on x86-64 and
  arm64); a new SDK file needs its names added there. Found with simpleperf page-fault samples
  (`simpleperf record --app ... -e page-faults -g`, no root for a debuggable app).
- **BC7 on Adreno.** The stock Qualcomm driver (Adreno 650, V@0746.0) reports `textureCompressionBC`
  but samples BC7 as coloured noise; `DriverDetails::BUG_BROKEN_BPTC` (Vulkan, Qualcomm, Android)
  turns `bSupportsBPTCTextures` off, so Dolphin skips BC7 DDS files and the game's own textures stay.
  The pack's DDS download is 535 BC7 + 210 uncompressed; its PNG download has everything. The Android
  settings warn when an imported pack has BC7 textures. Mesa Turnip (v26 R8) draws BC7 correctly
  (2026-10-19): Dolphin sees it as `VENDOR_MESA` / `DRIVER_FREEDRENO`, so the bug isn't set; BC1 /
  BC3 DDS work on the stock driver too.
- **EFB copies**: the pack's old note that a UI texture needs EFB copies to texture only doesn't
  apply: this game needs copies to RAM (Dolphin's `GEA.ini`), so that element shows what the game draws.
- **Flight meter**: the pack's `GEA` has the 4:3 meter, which is right in every picture: the port's
  widescreen keeps the meter's shape. The pack's `Optional` widescreen meter (squeezed art for cheat
  codes that stretch the HUD) would come out too narrow. (A widescreen stretch reported 2026-10-17
  turned out to be a Picture change made while the world map's menu was open, *Known issues*.)

### Test tools and savestates

| Tool | What it does |
|---|---|
| `tools/drive.py` | automation: pad (`tap`, `hold`, `press` / `release`), `shot`, `save` / `load`, `peek` / `poke`, `config`, `speed`; over adb with `ADB_AUTO` (peek included) |
| `tools/dump-ab-win.sh` | frame-exact A/B of two builds from a state (`run`, `cmp`) |
| `tools/button-probe-win.sh` | what each input does in a state (screenshots per input; sticks held) |
| `tools/camera-test-win.sh` | camera tilt / zoom / orbit / Z tap sequence with screenshots and `cam_input` |
| `tools/qol-test-win.sh` | `rewards`, `encounters`, `speed`, `invincible` checks with the options set |
| `tools/capture-window-win.ps1` | screenshot of one window (DPI-aware `PrintWindow`, no other windows); used for the launcher. Posted key messages don't reach SDL's keyboard state, so to see the Settings window a temporary build opened it on start |
| `tools/save-import-test.py` | Settings, Saves' Import through the launcher's `--import-save` (formats, refusals, backups), 16 cases |
| `tools/states-test-win.sh` | menu save / load and auto-save (battle skip, rotation, speed, load confirmation), ~7 min |
| `tools/shipbattle-state-win.sh` | makes the ship battle states with the debug DOL (`shipdebug.json`): gives the Little Jack, equips cannons, changes the map to Baltor's battle (European addresses: *The European release*) |
| `tools/statecheck.py` | whether a savestate is caught in game-patch code (*Known issues*) |
| `tools/dolmatch.py` | matches the USA DOL to the European one: functions, data, the patch and frontend addresses |
| `tools/bench-android.sh` | the standard Android speed measurement (fresh boot per state, `speed:30`, screenshot) |
| `tools/build-release-win.bat` | branded release (see above) |

Savestates (gitignored `build/savestates/`, also in `C:\dev\SkiesRecomp\build\savestates`): `01`-`07`
(opening cutscene, first battle, Valuan ship field in first person, later, save point, save menu, red
alarm room), `03b-valuan-ship-thirdperson`, `12-streaks`, `13-pre-battle(-early)`, `14-cliff-cracks`,
`15-ladder`, `16-deck-battle-ws10` (a random battle on the world map), and the world map
(`android-worldmap-2026-10-08` on WSL, `10-worldmap-android` on Windows and, since 2026-10-11, on WSL
too). States made with older DOLs
load in newer builds (`recompcore-restore-boot-dol.patch` puts this build's code back).

## Platforms

Same generated C, the same patches and the same `GEAE8P.ini` (idle skip) everywhere, no mods. Update
this table with every change.

Speeds are with the frame limiter off (`EmulationSpeed = 0`), so they show headroom: anything at or
above 1.00× plays at a locked 60 VI/s with the limiter on. **Skies renders 30 fps on real hardware**
(a new frame every second VI), so 1.00× is a solid 30 fps, which the user confirmed by playing on
Windows (2026-10-06). More headroom doesn't raise the frame rate; 60 fps comes from frame interpolation
(see *60 fps* below, shipped on every platform since 2026-10-08), which these numbers don't include. "worst s" is
the slowest single second of the 30 s window. Desktop: 2026-10-06, see *Desktop headroom*; the bold desktop
rows were re-measured late 2026-10-06 with the gather-pipe patches.

| Platform | Module | 01 cutscene | 03 field | Worst second, states 01–04 | Picture |
|---|---|---|---|---|---|
| Linux/WSL, 1× (llvmpipe) | **LLVM + state-in-memory + PGO + `mtmsr` fix + gather-pipe stores** | **1.22×** | **1.75×** (scene varies, see below) | **1.13×** | correct |
| Linux/WSL, 1× (llvmpipe) | LLVM + state-in-memory + PGO, before the `mtmsr`/gather-pipe patches (stale) | 1.23× | 1.46× | 1.15× | correct |
| Linux/WSL, 1× | LLVM + state-in-memory | 1.08× | 1.29× | — | correct |
| Linux/WSL, 1× | C backend, clang 20 `-O2` ThinLTO | 0.89× | 1.00× | — | correct |
| Linux/WSL, 1× | C backend, gcc 15 `-O2` | 0.85× | 0.94× | — | correct |
| Windows, 1× and 3× | **LLVM + state-in-memory + PGO (WSL profile) + `mtmsr` fix + gather-pipe stores + Win64 sjlj fix (cross-generated)** | **2.08× (1×), 2.07× (3×)** | **2.53× (1×), 2.54× (3×)** | **2.04× (1× and 3×)** | correct; all 16 runs exited cleanly (2026-10-07) |
| Windows, 1× and 3× | **C backend, clang 20.1.8 + PGO + gather-pipe stores (GXRuntime inline `mem_write*`)** | **1.35× (1×), 1.39× (3×)**; 1.51× / 1.49× re-measured 2026-10-07 | **1.56× (1×), 1.51× (3×)**; 1.66× / 1.65× | **1.27× (1×), 1.29× (3×)**; 1.48× / 1.48× | correct; all 16 runs exited cleanly |
| Windows, 1× and 3× | C backend, clang 20.1.8 + PGO, before the gather-pipe patches (stale) | 1.33× | 1.44× | 1.15× (1×), 1.20× (3×) | correct; user approved 3× |
| Windows, 1× | C backend, clang 20.1.8 | 1.13× | 1.26× | — | correct |
| Windows, 1× and 3× | LLVM + state-in-memory (cross-generated), before the Win64 sjlj fix (stale) | 1.58× | 1.87× | 1.38× | correct; crashed on every exit in states 01/02 (fixed, see *Known issues*) |
| Windows | C backend, MSVC | 0.505× (limiter on, don't use) | — | — | correct |
| Android (Retroid Pocket 5), 1× | **LLVM + state-in-memory + gather-pipe stores + device PGO + `cortex-a77`** | **1.05×** | **1.20×** | **1.020** (04; ≥1.03 in 01, ≥1.52 in 02, ≥1.17 in 03): **stable 30 fps in all four** | correct, text readable; played by hand to the world map at 29–30 fps (2026-10-07) |
| Android (Retroid Pocket 5), 1× | LLVM + state-in-memory + device PGO + `mtmsr` fix, before the gather-pipe work | 0.90× | 1.07× | 0.888 (01), 0.897 (04) | correct |
| Android (Retroid Pocket 5), 1× | C backend, NDK 29 clang | 0.53× (limiter on) | 0.53× | — | correct |
| macOS (Apple M4 Mac mini), 1× | LLVM + state-in-memory + gather-pipe stores, no PGO, `apple-m1`, Metal (2026-10-19; with the Sys and SDL fixes, see *macOS*) | **2.90×** | **3.90×** | **2.85×** (01); 2.81× at 4× + 2× MSAA, 2.63× at 4× + 60 fps | correct; v0.50 macOS build, fullscreen |

All desktop rows run the speed-patched runtime (`recompcore-staticrecomp-speed.patch`). Every platform must
boot the extracted disc folder to use the shared savestates (see *Android*). The bold rows (WSL LLVM, Windows
clang, Android LLVM) have every patch in `patches/`; the others were measured before the `mtmsr` and
gather-pipe patches. `dolrecomp-mtmsr-entry.patch` only affects LLVM-backend modules.

**Only the bold desktop modules match the current runtimes.** The gather-pipe patches grow `CPUState`
(3536 → 3560 bytes), and `moderngekko-run` refuses a module whose `cpu_state_size` differs ("native module
was rejected: CPU state size mismatch", then exit 1). Every other desktop module, including the old
launcher defaults (`build/modules`, `build\modules-clang`) and the old Windows LLVM module (`build\modules-llvm-sim`),
needs re-linking (LLVM: regenerating) before it runs. The desktop runtime checks against ModernGekko's own copy of the struct,
`include/moderngekko/cpu_state.h`, which `moderngekko-local.patch` now updates too (it was missed at first).

### Desktop headroom (2026-10-06)

Protocol: `tools/bench-wsl.sh` / `tools/bench-win.sh` with `USER_DIR=build/user-bench` (1×,
limiter off; `build\user-bench3` on Windows is the same at 3×): load the state, 16 s, then 30
one-second samples. One discarded warmup per module, then three interleaved rounds of states 01 and 03
(medians above, spread within ±0.03 except WSL LLVM 03 at 1.28–1.45), then two rounds of all four
states for the best modules (worst-second column). WSL and Windows never ran at the same time.

- **Full speed with no dips on both desktops.** Mean / worst second per state:

  | Module | 01 | 02 battle | 03 | 04 |
  |---|---|---|---|---|
  | WSL LLVM + PGO, 1× | 1.19 / 1.15 | 2.11 / 2.04 | 1.43 / 1.40 | 1.18 / 1.15 |
  | Windows clang + PGO, 1× | 1.31 / 1.15 | 1.58 / 1.40 | 1.42 / 1.28 | 1.32 / 1.25 |
  | Windows clang + PGO, 3× | 1.30 / 1.20 | 1.59 / 1.50 | 1.40 / 1.29 | 1.30 / 1.21 |
  | Windows LLVM, 1× | 1.54 / 1.38 | 2.60 / 2.49 | 1.87 / 1.83 | 1.57 / 1.44 |
  | Windows LLVM, 3× | 1.53 / 1.38 | 2.64 / 2.30 | 1.86 / 1.67 | 1.56 / 1.40 |

  Android's 1–2 s dips mostly didn't show on desktop, though they had the same cause in LLVM modules
  (fixed 2026-10-06, see *Android → Dips*; an old-module WSL battle run did show one 0.65 second).
  Resolution doesn't matter on Windows (RTX 5080).
- **Speed patch on desktop:** +4% / +6% on WSL LLVM (01 / 03), +4% / +2% on Windows clang. Smaller
  than on Android (+4–14%); plausibly the ICache search it removes costs less on desktop caches.
- **PGO:** +14% on WSL LLVM, +18% / +14% on the Windows clang C module. Trained on the four
  benchmark states (same overlap caveat as Android).
- **LLVM vs C on Windows:** +39% / +49% over clang C, the largest lever. Its exit crash is fixed and the
  LLVM + PGO module is measured (2026-10-07, below).
- WSL is limited by llvmpipe as well as the game thread; compare WSL modules with each other, not
  with Windows.

**With the gather-pipe patches (2026-10-06, late).** Rebuilt and retrained with every patch:
`build/modules-llvm-pgo-gp` (WSL, also has the `mtmsr` fix) and `build\modules-clang-pgo\use-build` (Windows;
the previous one is `build\modules-clang-pgo-pre-gp`, which the current runtime rejects). Same protocol, two
rounds of all four states, WSL and Windows interleaved but never concurrent. Raw: `build/bench-states-gp.txt`.
The old runtimes were overwritten, so this compares with the table above across sessions, not in one A/B.

| Module | 01 | 02 battle | 03 | 04 |
|---|---|---|---|---|
| WSL LLVM + PGO, 1× | 1.22 / 1.16 | 2.10 / 1.87 | 1.75 / 1.61 | 1.25 / 1.13 |
| Windows clang + PGO, 1× | 1.35 / 1.27 | 1.64 / 1.54 | 1.56 / 1.52 | 1.46 / 1.39 |
| Windows clang + PGO, 3× | 1.39 / 1.29 | 1.76 / 1.62 | 1.51 / 1.40 | 1.44 / 1.37 |

- **Windows clang: +3–11% at 1×, +6–10% at 3×**, worst seconds up by 0.11–0.24. This is the first run of the
  C backend's gather fast path (GXRuntime's inline `mem_write*`): pictures correct in all four states and
  every run exited with code 0.
- **WSL: 01 +2%, 04 +5%, 02 flat** (llvmpipe-bound). WSL round 1 ran slower than round 2 in 03/04
  (04: 1.19 vs 1.31), and its worst second (1.13, 04 round 1) is slightly below the old 1.15. That is
  still well above 1.00.
- **State 03 isn't a fixed scene:** the camera ends somewhere different from run to run (ceiling, wall or
  Vyse in the screenshots, old and new alike), so its numbers spread more and the +10–22% there is the
  least reliable figure.
- Training ran with the two platforms overlapping, which only affects how many frames each window
  covers. WSL profile: 11,015 functions, no `hash mismatch`; Windows: 0 out-of-date/mismatch warnings.
  The Windows instrumented run exited cleanly this time, so `pgo-run` built its own PGO module too
  (under `build\modules-clang-pgo\GEAE8P\`), alongside `pgo-win.sh`'s `use-build`.

**Windows LLVM + PGO (2026-10-07).** After the exit-crash fixes (*Known issues*): `build\modules-llvm-pgo-fix`,
cross-generated on WSL with every patch and the WSL profile (`tools/module-llvm-win.sh llvm-pgo-fix --profile-use
build/modules-llvm-pgo-gp/GEAE8P/pgo/merged.profdata`, no `hash mismatch`; its DLL differs from the non-PGO
`build\modules-llvm-fix`, so the profile applied). Interleaved with clang + PGO in the same session, two rounds of
all four states at 1× and 3×. Raw: `build/bench-states-fix.txt`. Mean / worst second:

| Module | 01 | 02 battle | 03 | 04 |
|---|---|---|---|---|
| Windows LLVM + PGO, 1× | 2.08 / 2.04 | 3.46 / 3.30 | 2.53 / 2.46 | 2.17 / 2.14 |
| Windows LLVM + PGO, 3× | 2.07 / 2.04 | 3.41 / 3.01 | 2.54 / 2.44 | 2.17 / 2.13 |
| Windows clang + PGO, 1× | 1.51 / 1.49 | 1.84 / 1.69 | 1.66 / 1.63 | 1.53 / 1.51 |
| Windows clang + PGO, 3× | 1.49 / 1.48 | 1.87 / 1.82 | 1.65 / 1.62 | 1.53 / 1.50 |

- **LLVM + PGO is +37–42% over clang + PGO in 01/04, +52–54% in 03 and +82–88% in the battle.** Worst
  second 2.04× (clang 1.48×). Pictures correct (battle HUD text included); all 32 runs exited with code 0.
- clang + PGO measured 10–12% higher than on 2026-10-06 with the same module and an equivalent runtime (only
  `PlatformWin32.cpp` changed). Compare within a session, not across.
- One clang 3× 01 sample read `speed=` as 0.000 (a status file caught mid-write); left out of the worst second.

### Widescreen (2026-10-07)

A game patch (`patches/game/widescreen.c`, built into the DOL by `tools/gamepatch.py`; see
[patches/game/README.md](../patches/game/README.md) and the decomp's `docs/widescreen.md`) widens the 3D
view for a 16:9 picture (Hor+, culling follows), keeps the HUD at its original shape in the centre,
and keeps full-screen 2D (fades, screen copies, backgrounds and overlays that reach both edges) at
full width. Because it's game code in the DOL, the module needs rebuilding from the patched DOL, and
it runs the same on Android. Dolphin has to output an exact 16:9 picture: in the user directory's
`Config/GFX.ini`, `AspectRatio = 5` (custom stretch), `CustomAspectRatioWidth = 16`,
`CustomAspectRatioHeight = 9` (on Windows: `build\user-ws`). Run it with
`GAME=build\game\GEAE8P-ws` and `MODULE=build\modules-llvm-pgo-ws\gGEAE8P_recomp.dll`.

**Android (2026-10-07):** installed on the Retroid: `build/android/apk/skies-ws-2026-10-07.apk`
(module from the patched DOL, PGO + cortex-a77, with `recompcore-restore-boot-dol.patch`), the patched
`main.dol` in `files/Games/SkiesOfArcadiaLegends/sys/` and `AspectRatio = 5` / 16:9 in `Config/GFX.ini`.
The originals are in `files/Backup-2026-10-07/` (`main.dol.orig`, `GFX.ini.orig`); to go back, restore
them and install `skies-dolphin-debug-gp-pgo-a77.apk`. Battle and cutscene correct in 16:9; cutscene
speed 1.009 mean, 0.986 slowest second, limiter on (the margin it had before).
Reinstalled late on 2026-10-07 with the scissor fix and the full-width script fade (DOL SHA-1
`85176f05…`). The clip build it replaced is kept: `main.dol.clip-52e799c7` in the same backup folder and
`build/android/apk/skies-ws-2026-10-07-clip.apk`. Checked on the device: the red alert room (07) full
width, the save menu (06) and the camp menu's party status clipped with nothing at the sides, the forced
script fade over the whole picture, battle labels at their characters; opening cutscene 1.008 mean,
0.986 slowest second over 30 s, limiter on (unchanged).

Checked on Windows (LLVM + PGO, 3x): opening cutscene (the afterimage effect no longer leaves ghost
bands), first battle (HUD, target selection, attack round), ship field, save menu (a centred 4:3 panel
with black sides), cold boot to the text crawl, and battle name labels, HP bars and damage numbers
at their characters (they're placed with `njProjectScreen`; the battle UI's calls get HUD-space x,
found with the 2D tracer `patches/game/trace2d.c`). Squeezed 2D is clipped to the 4:3 area, because menus park
UI just off-screen (party status's next page, the save/continue cursor arm): checked in both menus.
The clip is a scissor that every projection load sets (see below for why every load).
Savestates made before the patch load fine
(`recompcore-restore-boot-dol.patch`).

**The 4:3 clip and display lists (found and fixed 2026-10-07).** The first version of the clip
(f82e437) cut the 3D scene to 4:3 in the Valuan ship's red alert room
(`build/savestates/07-valuan-red-alarm.sav`): the room's solid geometry ended at the 4:3 edges, while
railings and light beams still reached the sides. Reproduced on Windows with the module built from that
DOL, frame interpolation on or off. That version remembered whether the clip was on and only wrote the
scissor when that changed. The game records its scene into display lists and replays them later
(decomp `docs/frame_loop.md`), so the order of the CPU's projection calls isn't the GPU's: a skipped
write could leave the clip from the last frame's HUD in force for the layers replayed first. Now
`ws_set_projection` writes the matching scissor on every projection load: the 4:3 clip for the squeezed
2D projection, the game's own scissor for anything else. The scissor then follows the projection in
GPU order, recorded or not. All five of Ninja's projection loads go through it (nothing else sets
the projection after `GXInit`). Checked on Windows (LLVM + PGO, 3x): states 07 and 05 full width,
the save menu (06) and the camp menu's party status clipped with nothing parked at the sides, the
opening cutscene, and the first battle at speed 1.000 / 59.94 fps with interpolation.

A WSL run of the f82e437 DOL with the older WSL module (built from 92d1c29's DOL) rendered the room
correctly. That run didn't test anything: the module's compiled callers still called `GXSetProjection`
directly, so the clip code most likely never ran (`scissor_clipped` read 0 there, 1 on Windows). Compare
builds only with a module made from the same DOL.

**Script fade:** `ScreenFadeDraw` (0x80210390, the script's 640 x 480 colour fade) draws through Ninja's
own primitive (`fn_8028A0F4`), which `ws_poly` doesn't see, so fades left the side bars unfaded. It's now
wrapped at full width like the screen effects (`ws_full_80210390` in `fullwidth.S`). Checked on Windows
by switching the fade on through memory (`poke:0x8030DAFC:00000001A0000000`: enable flag, then ARGB at
`lbl_8030CEA0 + 0xC5C / 0xC60`): the previous build darkened only the 4:3 area, the new one the whole
picture.

**Battle-entry transitions fixed (2026-10-09, DOL `a4f9ef7c`, `GEAE8P-ws8`):** both are 3D, not the 2D
tiles the earlier notes chased. Found with `trace2d` (the recompiled core is needed: only it restores the
booted DOL's code after a state load, so under the JIT a savestate brings the old code back and the trace
stays empty): the only projection chain new during the transition was `fn_8029C8A0` (perspective load)
<- `fn_80287C14` <- `fn_80288DE4` <- `fn_80287B38`. The tiles are sized to the game's own field of
view, so the widened one squeezed them into the middle 4:3. `ws_unwide_begin/end` (widescreen.c) and the
`UNWIDE` wrappers (fullwidth.S) draw them at the unwidened aspect (`njClipZ` rebuilds the matrix; Ninja
reloads it for every 3D draw): the spinning card (`fn_802297C4`, two `fn_80287B38` sites) and the
falling triangles (`fn_80101828` -> `fn_80097CA4`, only caller). Checked on Windows in both variants
(dumps): full 16:9, the gauge and compass break up where they were. `WS_VERSION` 3. The code cave is
nearly full (0x10E0 of 0x1100 bytes; room made 2026-10-10, see *Widescreen HUD at the edges*). Savestates `build/savestates/13-pre-battle.sav` / `-early.sav`
(an encounter follows within a few seconds of flying forward; which variant is random).
Checked on the Retroid too (`skies-ws8-interp-2026-10-09.apk`, 2026-10-09; `adb shell screenrecord`, decoded
with `-fps_mode passthrough`): both variants full 16:9, every frame continuous, 59.6-59.9 fps. The thin
vertical seams while the picture breaks up belong to the effect (the Windows dumps have them as well).

**Open:**
- (Fixed above.) The battle-entry shatter effect (the screen breaks into tiles that fall away) covered only the 4:3
  area, with black sides, the full 16:9 picture squeezed into it. Seen on the Retroid (state 07 runs
  into a random battle about 2 s after loading there, `build/shots-android/ws-07c.png`) and on Windows
  (walk in state 07; `C:\dev\SkiesRecomp\build\shatter\s01.sav` is just before an encounter, made with
  the f82e437-era build: see *savestates* below). Not the cause: the battle transition task
  `fn_800B0FD0` draws through `fn_800B0278` (kind 0, tiles turned with `njSin` / `njCos`) and
  `fn_800AF780` / `fn_800AF8F8` (kind 1); wrapping the first two full width (in the work-in-progress
  patch) left the shatter unchanged. The tiles fly off in perspective, so it may be a 3D effect sized for
  the original field of view; next step is the projection trace (`trace2d`) over the transition.
- Not checked in the world map, towns or ship battles.
- Three `njProjectScreen` callers are unclassified (decomp `docs/widescreen.md`).

### Widescreen HUD at the edges (2026-10-10, DOL `329c631f`, `GEAE8P-ws9`)

(The world map's flight meter and compass keep their shape too; a "stretch" reported 2026-10-17 was a
Picture change made while the world map's menu was open, *Known issues*. Since 2026-10-18 the edges can
be those of a narrower centred area, *HUD placement*.)

The HUD pieces that sit at the sides of the 4:3 picture now sit at the sides of the 16:9 one, through the
anchor table (`WS_HUD_ANCHORS` in `widescreen.c`, `WS_VERSION` 5). Found with a deeper `trace2d` (ten return
addresses; the four-deep chains all ended in the shared sprite code `fn_80005D98` <- `fn_801D5DD8`), each
checked by anchoring it alone at runtime:

| Scene | Piece | Code (task or call sites) | Move |
|---|---|---|---|
| Battle | party status panels | `fn_80022F74` | left edge |
| Battle | command wheel | `fn_80025624` | left edge |
| Battle | the wheel's lists (S-move, Magic, Item) | `fn_800240EC` | left edge, with the wheel |
| Battle | SP gauge | `fn_80027C04` | 16 px up |
| Battle | status icon columns | `BattleIconColumnDraw`, `fn_80159610` (ship battles) | right edge |
| World map | altitude gauge | `fn_8016B434` | left edge (ws13; ws9-ws12 had side -94, as far in as the compass, until the user saw that 4:3 hugs the edge) |
| World map | compass | `fn_8016C204` | right edge |
| Dungeons | minimap | `fn_800E23B0`'s calls at `0x800E26F8`-`0x800E27C0` | right edge |
| Field | party status | `FieldPartyStatusDraw` | right edge |

Text queued by anchored code moves with its clip rectangle (`TextState` +0x18): the SP gauge's "/ 8" has a
tight one and vanished when only the text moved. The anchor code moved to a second code area over MetroTRK's
message handlers (`.trkcave`, patches/game/README.md), freeing the low-memory gap (now 0xDB4 of 0x1100). Checked
on Windows (interpolation on, dual core): battle idle, S-move list, attack round (target labels, banner),
world map, dungeon minimap, a ws8 state (13-pre-battle) loaded and flown into a battle. On the Retroid (first
ws9 build, gauge at -100): same scenes, 1.00x / 59.8-59.9 fps. Not seen: the field party status and ship
battles (no states). The game dims the whole picture after about a minute without input (both test scenes);
that's the game's own. Tuning without a rebuild: the table is at `0x80002A18`, 12 bytes per entry
(since ws15: `lo`, `size` u16, `side` s8, `kind` u8, `dx` s16, `dy` s16; before: `lo`, `hi`, `side`, pad,
`dy`); `poke:` then `shot:` (reload the state first: the HUD slides).

### Ship battle HUD (2026-10-11 night, DOL `2d7b1f1d`, `GEAE8P-ws15`; spacing ws16)

ws16 (user's spacing): the ring's lists (`fn_8012E640`) dy +50, the crew / ship panels (`fn_801331AC`)
dy -24, midway between the Spirit gauge and the ring.

Found with `trace2d` at command input and in the action phase (states 17 / 17b), each piece moved alone
with a live anchor poke. Layout asked for by the user: the left column at the left edge, the command grid
in the top right corner, the enemy's HP plate below it.

| Piece | Code | Move |
|---|---|---|
| Spirit gauge, its "/17" and the bar | `fn_8012B054` (the max is queued with `TextPrintf`, now wrapped like `TextPrint`) | left edge |
| Command ring and its lists | `fn_8012C744`, `fn_8012E640` | left edge |
| Crew member and ship panels | `fn_801331AC` | left edge |
| Turn bar and command grid | `fn_801303D0`, `fn_80131734` | right edge + 175, 34 up (top right) |
| HP plates and their icons | `fn_8015887C` (plate 0, the party's ship, at x 42; enemies' at x 502, y 74 + 40 each) | by plate: the party's to the left edge, enemies' to the right edge and 88 down |
| Damage popups by the plates | `fn_8021F330`, `fn_8021F0EC` (shared code: only in ship battles) | by x: with the plate they belong to |
| Action name banner | `fn_8012F958` | stays (centred) |

Plates and popups are drawn by shared code, so the anchor can't tell them apart by caller: two stubs
(`ws_ship_plate_draw` / `_icon` at `0x80158994` / `0x8015899C`, `ws_popup_draw` at the popups' sprite
calls) note the object and jump on, and anchor kinds `WS_SHIP_PLATE` / `WS_SHIP_POPUP` pick the side
from it. The anchor entry grew a `dx` (HUD pixels beyond the edge move) for the grid. Checked on Windows:
command input, Focus and attack rounds both ways (plates and their damage numbers together), the battle
won to the results; 4:3 still identical to the unpatched game (state 02, 165 pictures). The results
screen is a centred 4:3 page like the save menu (shared with ground battles), unchanged.

### Ship battle tutorial grid (2026-10-21 night, ws30, issue #11)

Sandbowl (v0.80.0-beta): in the first ship battle the command grid is "stretched in different aspect
ratios", only in the tutorial. The Baltor state (`17-ship-battle-baltor.sav`, one A press) shows it:
while Drachma explains the grid ("At the top of the screen, a 3X3 grid will appear", three more lines),
the grid covers the same share of the screen at 16:9 as at 4:3 (x 385-830 of 1280 in both), 1.33
times too wide; at command input it's the real, anchored grid (top right) and fine. During the
explanation the grid isn't the HUD's grid: `trace2d` (chains only in the explanation, against command
input) gives `fn_800A9D24+0x1274 -> fn_800A1BA4 -> fn_801CCD90 -> fn_8000610C -> fn_80291064`, a
sprite object drawn as one textured quad. `fn_800A1BA4` has three callers, all in `fn_800A9D24`;
the one at `0x800AAF94` runs only on maps 500-599 (ship battles). The tutorial's picture is a quad
across the whole screen, so `ws_tex_poly` took it for a background and drew it full width.

ws30 sends that one call through `ws_squeezed_800A1BA4` (`fullwidth.S`, macro `SQUEEZED`, the reverse
of `FULLWIDTH`): `ws_config.full_m00` holds the squeezed scale for the call, so the picture keeps the
HUD's 4:3 shape, centred where 4:3 has it. 4:3 goes straight to the game's function. The other two
calls (outside ship battles) are unchanged. Code only, in the MetroTRK area: no variable moved
(`ws_config`, `qol_normal_speed`, `cs_shot` at their ws29 addresses in all three DOLs), and the
European and Japanese address tables got `fn_800A9D24`, `fn_800A1BA4` and the call site
(`tools/dolmatch.py`, only additions).

Checked on WSL (static module of the USA ws30 DOL, `build/ws30`): a state made on ws29 at the
explanation loads; the grid at 16:9 has the real grid's proportions (cells square, portraits
round), centred; the three following lines the same; command input after it with the anchored grid
top right as before. A poke to `full_m00` as a test does nothing (`ws_apply` writes it every frame),
and the JIT can't test a new patch from an older state (the state brings its own code back; only
the static module replaces it).

### Issue pass #16-#25 (2026-10-28, branch `issues`, game patch ws35)

- **#25, ship battle Item list off the bottom** with a wide HUD: the ring's lists (`fn_8012E640`)
  moved down 50 HUD pixels with the ring; 20 now, the box fits (`WS_VERSION` 11). The reporter's
  other wish, the game's own layout with the grid under the Spirit bar, is a setting:
  `[Skies] ShipHud` (0 spread out, the default; 1 centred), rows in the launcher, the in-game menu
  and the Android panel (`recompcore-ship-hud.patch`, `moderngekko-ship-hud.patch`). The frontend
  writes it to `ws_ship_hud` (`0x80002EEC`, free in every earlier build); anchors whose kind has
  `WS_SHIP` stay put when it's 1. Checked on WSL and Windows, both values, from a ship battle state.
- **#22, Drachma's pose stretched**: ws31 drew the screen plane through `UNWIDE` (the game's 4:3
  projection), so the copy filled the picture, but the shake's rotation then happened in squeezed
  space and sheared the picture. ws35 keeps the wide projection and widens the plane itself:
  `WIDE_PLANE` wrappers (`fullwidth.S`) call `ws_plane_widen`, `njScale(0, 1 / factor, 1, 1)` on the
  model matrix before the draw. **Not seen in game.** (2026-11-19: setting the copy bit by hand,
  `SKIES_POKE="8030A178|=40000000"` in a battle, crashes in `fn_80226D14` on a null pointer: the copy's buffer
  comes from the script command that sets the bit, so only the game's own pose can show the plane.) Only two battle script commands set the copy
  bit: `SCREENSHOT` (0x30, `fn_8003A264` -> `fn_80056B6C`) and entry 0x42 (`fn_80039280` ->
  `fn_8005B648`, beside `TEXCOPYMODEL`), both behind a motion gate (`fn_8003DCF4`: the actor must
  still be in the script's motion). The debug patch logs both (`COPY_LOG` `0x8031AA10` / `14`) and can
  force the gate (`'CPY' << 8 | 1` at `0x8031AA18`); with Drachma forced as the poser (`'VIC' << 8 | 2`,
  the battle's own number for him; 3 gives no pose), his healthy and low-HP poses, 12 seeds and a whole
  deck battle from `10-worldmap-android.sav`, neither command ran once. The #9 video's pose (a walk
  toward the camera, then a low shot with the arm raised) never came up; `fn_80017430` gives every
  member motion `0x1A + v` (v 1 at or above 0.75 HP, 0 below, 2 with status bit 0x8000 while anyone
  has one of 0xCD80; HP is the half-word at unit `+0x16`, max at `+0x1A`).
- **#19**: F1 saves a state again on Windows while the game owns the keyboard, unless bound
  (`recompcore-f1-state.patch`; Windows built, the key itself not pressed by a test). Dreamcast music
  gain 358 -> 290 (`recompcore-dcmusic-level.patch`): with the reverb on, the whole mix measured 1.35x
  the GameCube's in a deck battle and 1.12x in Pirate Isle. Footsteps cutting each other off: the
  original game's voice limit.
- **#18, 60 fps glitches**: a draw whose texture changed between frames (a face changing
  expression) had a new key and no partner, so it was drawn at the new frame's place while the
  rest of the model moved halfway. A second pass pairs it with the nearest unpaired previous draw of
  the same shape and another texture (`recompcore-interp-pacing.patch`). In the lookout scene
  (`22-lookout-scene-ws32.sav`, A through the dialogue) 41 frames use it; there the faces barely move,
  so the pictures with and without it measure the same (worst-tile error 9.7 / 10.1). The pyramid's
  lights jumping (chrisbrasington's video) and the vignette flicker are not reproduced: no state there.
- **#24, refresh swinging 50-72 Hz** in fullscreen on a variable-refresh display at 60 fps. Windows,
  `LogRenderTimeToFile` (present intervals): v0.83 perftest1 at 60 fps keeps them within about ±1 ms
  (in-between and real alternate 16.2 / 17.2 ms), but 0.6-1.3% come 5-9 ms late and the next one 7-13
  ms after it, which a VRR panel follows (about 40 then 110-140 Hz); at 30 fps its frame doubling
  hides that. The dev runner's stock game ini is single core: there every other present was 4-7 ms late
  (12 / 21 ms), the CPU thread reaching the retrace late during the game's work; the release ini is
  dual core. Changes: the replay doesn't start a slice it expects to still run at the next swap
  (`GetNextSwapEstimatedTime`), and a late present holds the next ones back, returning 0.5 ms a present
  (not past 25 ms, nor while over a quarter of presents are late: holding sleeps the GPU thread, which
  also draws the replay, and single core then got worse). On this PC both measure within noise of
  before; the reporter's case needs a VRR display to judge: `C:\dev\SkiesIssues\play\play-new.bat` /
  `play-old.bat` (fullscreen, 60 fps; old = `RECOMP_PRESENT_PACING=0`, `RECOMP_FRAME_INTERPOLATION_GUARD=0`;
  both log `[present]` counts to `last-*.log`).
- Not reproduced: #17 (Pirate Isle ladder: standalone and Dolphin Vulkan on WSL draw the house), #21
  (Sailors' Island bridge: the rock backdrop isn't there at this point of the story, any aspect; needs
  the reporter's card save), #23 (Valua fortress turrets: nothing wrong at the screenshot's size;
  the reporter saw it in Dolphin too). #16: solved 2026-11-19 (FPCR.AH, fixed in v0.90.0-standalone.7;
  `docs/backlog.md`).

**On aurora-backend (2026-11-18, branch `standalone-issues`).** The nine commits cherry-picked onto
aurora-backend; only the patch lists conflicted, and `recompcore-interp-pacing.patch` was rebased by
hand onto the Aurora patch (both edit `PictureForRetrace`'s two-retrace branch: the Aurora `kind` and the
pacing statistics' `s_last_picture_kind` side by side; `Present.cpp` already had its includes).
`tools/check-patches.sh` passes. The standalone:
- **#25** the Ship battle HUD row in its in-game menu and `ws_ship_hud` written beside `ws_hud_aspect`
  (`menu.cpp`; the launcher and Android rows come from the cherry-picked patches, same `[Skies] ShipHud` key).
  WSL, `17b-ship-battle-baltor-commands.sav`: spread out puts the pieces at the edges, centred keeps the
  grid under the Spirit bar, the Item list box on screen in both.
- **#19** gain 290 in its own `DCMusic.cpp` copy. F1 not ported: in the Dolphin build it's
  `PlatformWin32`'s timestamped state file; the standalone had slot states and no keyboard state keys then. (Since 2026-11-19 F1 saves to the menu's slot, since 2026-12-30 F2 loads it.)
- **#18** the texture-change pairing pass in `interp60.cpp` (`SKIES_INTERP_REPAIR=0` skips it, the
  stats line counts it): first battle at 60 fps, 2.7-5.5 draws a blend paired, blend 0.4-0.8 ms. Pocket 5 (test
  app, Continue into the ship's hold at 60 fps, `env.txt` `SKIES_INTERP=1`; its Field speed 2x set to 1x for the
  run, since 60 fps is held off at speed): blend 3.16 / 3.08 ms with the pass, 3.18 / 3.25 without
  (`SKIES_INTERP_REPAIR=0`), full speed, 0 frames skipped; nothing to pair there (every draw has a partner).
- **#24** nothing to port: the standalone presents each frame at its guest time plus an adaptive delay
  (fork 0036) and doesn't slice the replay around the present.
- **ws35 for Europe and Japan:** `tools/dolmatch.py` against the secrets' DOLs added `0x80002EEC`,
  `njScale` (Europe `0x80294BCC`, Japan `0x80291E90`, same 0x58 bytes, every instruction aligned) and
  the debug patch's words; additions only. All three `release/*.dolpatch` regenerated (the European
  and Japanese ones with the earlier `input-fst-sha256` lines, matching the research discs' `fst.bin`);
  each applied to its retail DOL gives the ws35 build byte for byte, the US one the `issues` branch's
  `484fa202`. ws35 moves MetroTRK-area code by 0x18 from `ws_anchor_find` on (and the ws31 `UNWIDE`
  wrappers by `ws_plane_widen`); no data moved, the cutscene stubs are pinned and `qol_frame` rewrites
  the damage handler, so older states load. Checked on WSL with ws35 Linux modules (`tools/ci-codegen.sh
  TARGETS=linux`): the first battle (an October state) fought to the win with A presses, the user's
  2026-10-23 v0.83 state, Baltor's ship battle on the USA and European discs, the Japanese cabin scene.
  Windows (MSVC runner in `C:\dev\SkiesStandalone`, ws35 module from `ci-codegen.sh TARGETS=windows` linked by
  `module-win.bat` with the prebuilt tables, game `games\GEAE8P-ws35`): the ship battle with ShipHud centred,
  the first battle won with A presses, 60 fps (2.69 draws a blend paired, blend 0.46 ms). Android: the Pocket
  5's test app (ws35 module, `PREGEN` from `ci-codegen.sh TARGETS=android`) re-patched its import to ws35 and
  loaded its ws34 auto-save; the Graphics tab has the Ship battle HUD row.

### Issue #36: ship sunk with Invincible on, and the retry at 0 HP (2026-11-22, ws39 + ws40)

**What happened** (the reporter's fight is Recumen, map 506, Nasr). The turn playback plays each hit with
`fn_80159F28(side)` (calls at `0x8015BE44` / `0x8015C138` in `fn_8015BB58`). On the party's side it takes the hit
off the HP gauge's counter (`lbl_803472B0`'s gauge `+0x8`) from the acting record's damage (`lbl_80306E38` or
`+0x90`, field `+0xC`), and when the gauge empties it writes 0 into the ship's HP at `0x8015A1A8`: the ship sinks
("Would you like to try again?"). Invincible zeroed only the damage `BtlShipApplyPhase` uses (`+0x130`), so the
gauge still counted every hit ("the bar shows damage during actions") and a turn worth more than the bar sank the
ship. The battle hadn't been flagged lost (outcome `+4` stays 0), so the results' write-back (`0x801452E8` ->
`fn_80134900`, the store at `0x80134A00`) put the 0 into the save's ship record (`0x8030CD70`), and "I never give
up!" rebuilt the ship from it at 0 HP; `BtlShipApplyPhase` then lost at the first phase, since it ends the battle
whenever the ship is at 0 after any phase and Invincible's refill skips a ship at 0. Without the cheat the battle
is flagged lost and the retry restores the record's HP. (The cause was found by the release session's watch on the
HP word; my first reading took "I never give up" for a dialogue choice, wrongly.)
**Fixes:** ws40 `qol_ship_hit_ws40` (both playback calls): with Invincible on, a hit on the party plays with no
damage, so the gauge neither moves nor empties. ws39 `qol_ship_phase_ws39` (the phase hook): a ship at 0 is
refilled before a phase, for a save whose record is already at 0. Old code stays in place (`.trkcave_ws39` /
`_ws40`; no older symbol moved, all three regions).
**Checks** (WSL, USA): the release session's `build/i36/rretry.sh` (Recumen from the Baltor state, the record's HP
poked to 1 so the first Red Ray empties the gauge, then A through "I never give up"): ws36 cheat on: HP and record
0, the retry at "Hp 0" (the reporter's screenshot); ws40 cheat on: HP 10000 for the whole 330 s, record untouched,
no loss, the Red Ray's hit still plays; cheat off: ws36 and ws40 identical (sunk, the retry restores the record's
HP). Pocket 5 (ws40 APK, the same repro, cheat on): HP 10000 through 330 s, no loss. ws39 alone (`build/i36/run501.sh`, the ship poked to 0 at a command turn, cheat on): ws36 keeps 0 and sets
outcome 3, ws39 refills it at the next turn's plan; cheat off the Red Ray takes 10000 to 6620 on both. An old
mid-battle state (Baltor `17b`) loads and runs. Test route and battle maps: `build/i36/run501.sh` (the Little
Jack's record poked into `10-worldmap-android.sav`, then the map warp `me5xxa.sct` -> `0x80305CF0`, `0x0F` ->
`0x80311AEC`): 501 Valuan cruiser, 503 Baltor, 506 Recumen, 509/514 Chameleon, 510 Valuan gunboat, 513 Roc, 519
Fortress Gate, 530 Draco; Gigas scripts 506, 531, 535, 547 (`build/i36/tools/aklz.py` decompresses the scripts).
**Merged with ws37 / ws38** (`notes-091`, 2026-11-22 evening; `patches/game/README.md`, ws40 row): the merged DOL
(USA `2b51fa7d`, Europe `5ec79e79`, Japan `66521522`) differs from the release session's checked ws38 DOL only in
ws38's `ws_banner_pull_in` (moved before the stubs), the three ws39 / ws40 call sites and their code; ws37's code is
byte-identical at the same addresses. Checks: WSL USA, the same binary, `rretry.sh` cheat off: ws38 and merged
identical (19 of 19 frames, every peek; the Red Ray sinks the ship at 1 HP, the retry restores it), cheat on: the
ship keeps 10000 through 330 s, no loss. Note: against ws36-based builds the same presses reach the first turn
about 32 s sooner (cheat on or off), from ws37 / ws38 alone (ws38 = merged there), so compare runs only within one
base. Windows D3D12 (`C:\dev\SkiesI37`, `run40m.ps1`): the ship survives the Red Ray at 1 HP with the cheat on,
1.00x; the #37 counter in the status menu (Display refresh, the ring poke) catches 319-638 of 2000 binds, text clean,
from a ws36 state. Pocket 5 (test APK `skies-recomp-i41`, `dev37.sh`): the same #36 result, 1.01x, 0 unmapped; Thor:
the #37 counter catches binds, text clean, 1.00x. Europe and Japan: cold boots to the attract demos in 16:9, 0
unmapped (WSL). Not run: the Cutscene bars setting itself (ws37 unchanged), macOS.

**After v0.93 (ws42, 2026-11-24):** the reporter: the ship no longer sinks, but the bar still drops on a hit and
refills at the next turn. `fn_80159F28` stores the hit as the panel's target and `ShipHudPanelUpdate` animates the
bar down to it; ws42's `qol_ship_hit_ws42` plays the hit with damage 1 against a full counter, then puts the panel
back (target, before and the bar float at max, no delta), so the bar stays full and the number reads 0 (details:
`patches/game/README.md`, ws42). Checked: WSL USA (HP `0x2710` at every peek), Europe one battle, Windows D3D12 and
Pocket 5 (`run501`-style route: v0.93 shows 660 and a short bar, ws42 a red 0 and a full bar). Japan built only.
Windows test folder note: a game folder's `files` link made from WSL isn't followed by Windows (the run crashes at
start); make it with `mklink /J`.

### Issue #37: menu text garbling at 60 fps, and the menu's blocky side clouds (2026-11-22)

**Text.** The game draws every glyph into one of 512 small I4 textures in turn (`glyph_ring` at `0x8034773C`, its
position `glyph_ring_pos` at `0x80347738`; decomp `text.c`, `docs/ui.md` "Text queue") and binds that slot for the
glyph's quad. The 60 fps replay feeds the recorded stream again later, and Aurora hashed the slot's texels from RAM
again: when the game had already refilled the slot for a later frame, the in-between drew another letter ("Vyse"
became "hSic" in the reporter's video). Worse, a replay after the frame's display copy (a new texture-hash frame)
stored that RAM hash as the current frame's, so a real picture could take it too: runs of garbled pictures, real
ones included. The first glyphs drawn garble (the party's names and HP), the later ones (ship, stats) don't: the next
frame's last glyphs land in this frame's first slots once a frame draws more than 256.
Fix (patch `recompcore-gxruntime-replay-texture-frames`, host `interp60.cpp`): the retail-texture hash memo keeps
four frames per texture; `InterpFrameEndVideo` notes each recording's texture frame
(`aurora_backend_texture_frame()`, before its display copy is parsed) and `Replay` hands it over
(`aurora_backend_replay_texture_frame()`); the replay context takes that frame's hashes, which name the texture the
real frame drew with, and stores none. A key from the history that misses the cache is hashed from RAM before the
texture is made, so the cache never keeps new texels under an old hash.
`AURORA_REPLAY_TEXHASH_CHECK=1` prints, every 2000 replay binds, how many took their frame's hashes, how many of those
RAM no longer matches (binds the old code got wrong or stored), and how many found none (about a quarter: the
camp menu's 1024x512 buffer, a padded EFB copy in the real context, which the replay context reads from RAM as
before). Checks (state `build/i1824/state18`, X opens the status menu; `SKIES_POKE="80347738|=00000100"` keeps
consecutive frames on shared slots with the 3-member party, which draws about 220 glyphs):
- WSL 60 fps: 0 mismatches with or without the poke (the replay always runs before the game refills the ring there).
- WSL Display refresh at 144 Hz with the poke: 319 of 2000 binds per block mismatched; Windows RTX Display refresh at
  240 Hz: 129 in one block without the poke, 364,758 over 16 s with it, all drawn with their frame's texture now.
  Windows 60 fps: 0. No garbled picture was caught on screen in either build (PrintWindow shots, frame dumps), so
  the visual check is the reporter's.
- Android (test APK `skies-recomp-i40b`, `build/i37/dev37.sh`, the same state and poke, 16 s): Display refresh at 60 Hz:
  Pocket 5 78,490 and Thor 90,995 binds mismatched, all drawn with their frame's texture; 60 fps mode 0 on both.
  The counter read its switch at static init at first, which Android's `env.txt` comes after (fixed, `9036894`).
  Pocket 5 speed in the status menu at 60 fps: 0.89-0.90x with the fix, 0.85-0.86x with the release session's w24
  build (the same scene runs under full speed before the change too).

**Clouds.** The camp menu's side backdrop is drawn from the 1024x512 RGB5A3 buffer at `0x667540` (texcoords about
0.70, right of column 640): a few texels magnified over each side of a 16:9 picture. The ship's start menu (and the
battle transition) copies the 640x480 screen into the same buffer's top left (the copy's stride is the buffer's),
and from then on Aurora draws the buffer as a padded copy (patch 0053): the memory around the copy decoded and
stretched to the render size, nearest, so each cloud texel became a flat block, until a restart. Fix (patch
`recompcore-gxruntime-padded-base-bilinear`): the stretch is bilinear (texel-centre aligned), skips the copy's area
and keeps its taps off the copy's texels (zero in memory). Checked on WSL and Windows from
`10-worldmap-android.sav` with Start, B, X: the sides match a run without the start menu, and the start menu's own
picture is unchanged; Pocket 5 too (the old build blocky, the fix smooth, one shot each). 1.5x field speed alone (Windows, FPS 45) didn't make the clouds blocky in that state; the
reporter's speed trigger is probably a copy made on the way (not found).

### 60 fps: draws know their game object (2026-11-22, after #18 / #24)

**Why.** The 60 fps blend pairs each draw with the previous frame's by what the GX stream shows (vertex
format, count, texture, first vertices). Skies draws most objects with alike quads and sorts see-through
ones by depth, so two objects' draws could pair with each other (the #18 / #24 class), and the matcher
could only guess. The decompilation (decomp `docs/draw.md`) shows the game knows: every object is a
task, `TaskRunAll` (`0x8022642C`, 0x244 bytes) calls each task's function, which updates and draws it, and
the running task is at `0x80311A7C` (Europe `0x803150FC` / `0x802290DC`, Japan `0x803114FC` /
`0x802261A4`, from dolmatch's map, exact matches). No game patch is needed.

**How (`interp60.cpp` `DrawTask`, `hw_gpu.cpp`, `hw_pi.cpp`).**
- A draw's object is the running task if the guest is inside `TaskRunAll`'s call of it: walking the guest
  stack's back chain (each frame's saved return address at the frame above +4) finds a return address in
  `TaskRunAll` before one in `TaskRunDeferred` (`0x80226984`, which doesn't update the running task: its
  draws, and the 2D layer's, get no object). The recompiled code keeps `r1` and the saved LRs in guest RAM,
  so the walk works; a trace showed the expected chains (`GXBeginDisplayList` <- `DrawDlBegin` <-
  `DrawModelRecord` <- wrapper <- object code <- `TaskRunAll`).
- Most draws go straight into the FIFO (the pyramid: 1,762 of 1,836 per frame; the draw queue is used for
  battles and cutscene models). The GPU runs synchronously, so `hw_gpu.cpp` takes the object at each
  32-byte burst (`InterpDrawTask`, cached while the stack pointer and two innermost return addresses
  stay the same) and gives each top-level command the object of the burst that brought its first byte.
- The draw queue records display lists inside the task's call and replays them sorted at the frame's end:
  the object is taken when `GXBeginDisplayList` points the CPU FIFO at the block (the PI FIFO base write)
  and looked up when the replay's top-level `CALL_DL` reaches that block.
- `BuildPlan`: two different objects' draws are never paired (the alignment's distance, the pairs it
  makes, the texture-change pass). The texture-change pass may now pair two leftover draws of the same
  texture if they are the same small object's: one that draws at most four draws of that key (a particle,
  one task each; the alignment's band misses one that moved far in the draw order). Before, same-texture
  leftovers stayed apart on purpose (a particle that went, another that came), which the object now tells
  apart. Not for big objects: the map is one task drawing hundreds of terrain pieces, and on Sailors'
  Island's lighthouse bridge that pairing joined two grass pieces and cut the slope open (ab10b24). `SKIES_INTERP_TASKS=0` turns it off (to compare). Stats:
  "with their object", "kept apart".

**What didn't work** (each measured, then dropped):
- Pairing by an identity of call chain + task + occurrence number. A particle pool is drawn by two code
  paths and its quads move between them, and a tree sorts its leaves by depth each frame, so the
  occurrence number isn't identity: jumps, and the tree's in-between drawn denser than both frames.
- Inside one object, pairing by nearest whole draw: a tree's swaying leaf triangles are nearer to their
  neighbour than to themselves a frame later. The stream order within an object is meaningful.
- Snapping per object instead of per texture when a draw jumps or turns round: a tree's billboards turn
  together, and snapping only the turning ones tore the tree.

**Checked (WSL, USA unless said, `SKIES_INTERP=1`, 600 frames each, per frame):**
| Scene (state) | Draws | With their object | Blended, objects off -> on | Notes |
|---|---|---|---|---|
| Opening cutscene (`01`) | 4,210 | 4,111 | 4,178.0 -> 4,178.0 | (4,209.8 before the small-object limit: those were big objects' pieces) |
| First battle (`02`) | 1,068 | 984 | 1,067.6 -> 1,067.6 | |
| World map (`10`) | 1,910 | 715 | 1,909.8 -> 1,909.8 | most draws outside `TaskRunAll` |
| Save point (`05`) | 2,326 | 2,297 | 2,325.7 -> 2,325.7 | |
| Antonio (`19`) | 3,560 | 3,324 | 3,560.1 -> 3,560.1 | |
| Pirate Isle (`21`, pal60 states) | 2,074 | 2,055 | 2,021.0 -> 2,022.2 | each smoke particle (one task each) now pairs with itself, not its neighbour |
| Pyramid flames (#18 state) | 1,822 | 1,581 | 1,771.1 -> 1,772.5 | |

No pairing was refused outright ("kept apart" 0): the objects change the alignment's choices (its distance)
and let the texture-change pass pair an object's own leftovers. The gain is small where the matcher was
already right; what changes is that a pair can no longer join two objects.
In-betweens compared (`tools/interp-check.py`, 30 each): Pirate Isle 0 out-of-range tiles with and without
(an earlier identity variant made a whole tile out of range on its tree); the opening the same small
score both ways. Europe (`eu-05-pirate-base-ws23.sav`, ws36 module): 2,324 of 2,349 draws with their
object. Blend cost unchanged (the blend's ms within noise).
**Windows (RTX, 240 Hz display, D3D12):** Display refresh holds 240 pictures a second at 1.00x, and 144 with
`SKIES_DISPLAY_HZ=144`; the game's FPS counter reads 240 / 144 like RTSS. 60 fps frame dumps of the #24 route
below match WSL's within 0.1%.

**Issue #24's place** (the reporter's videos: Sailors' Island's lighthouse bridge, the rock clouds behind):
from the reporter's state, `SKIES_WARP="scene:me004a"`, Vyse poked onto area 901 ("hasi", the bridge:
x -140, y 26.3, z 111 from the map table's entry; `0x80E53FB8` in that state), the camera turned left over the
rock clouds (`build/w24/bridge.sh` in the worktree). 50 in-betweens: v0.91's pairing (`SKIES_INTERP_REPAIR=0
SKIES_INTERP_TASKS=0`), the #18/#24 fix and the objects differ by under 0.4% (interp-check sums 21.94M /
21.86M / 21.91M), with no visible warp in any; WSL and Windows the same. Display refresh on Windows with
`SKIES_DISPLAY_TRACE=1`: every picture a step forward (0.124 of a frame at 240 Hz, 0.208 at 144), none back or
repeated. So the warp is not reproduced there on desktop; the reporter's sky is orange (another story point or
time), which the state's isn't.
**Not checked:** Android, Japan (addresses only), a real 144 Hz screen, the game thread's cost on a weak
device (the walk runs at most once per FIFO burst while the caller changes).

### 60 fps: the Red Alarm screen shatter (2026-11-24, issue #24 follow-up)

**Scene:** `07-valuan-red-alarm.sav`, LEFT every 0.2 s from 0.5 s (strict-all's `sh`): the alarm pulses, then an
encounter shatters the screen (frames 58722-58768). Strict test (T=0) per in-between was 180k-1M for the 45
frames of shards, mean 262,706 (WSL = the Mac's run, to the pixel).
**Causes and fixes:**
- **The replay drew the shards with its own, older screen copy** (`recompcore-gxruntime-replay-live-copies.patch`).
  Frame 58722 copies the screen (`GXCopyTex` to a texture, the EFB cleared) and draws it back in strips; the next 45
  frames draw the shards with that one copy and never copy again. The replay context keeps its own copy textures (a
  replay that copies must not overwrite the game's), so every later in-between drew the copy its replay of 58722
  had made: 58721's picture at T=0, a blend at T=0.5. The game's copy textures (handle and revision) are now noted
  at each display copy; a replay that reads a copy it didn't make itself reads the game's when the game hasn't
  copied that address since the frame before the replayed one (what the replayed frame drew with). A copy the
  replayed frame makes again after reading it (feedback) still reads the replay's own, as before.
  `AURORA_REPLAY_LIVE_COPIES=0` turns it off. 58724-58767: 714k-74k -> 0 each.
- **The alarm's light took the next frame's values** (`interp60.cpp`, `SKIES_INTERP_COLOURS` default 28 -> 31).
  The pulsing ambient (chans' colour registers, bit 2) and the turning beacon (an XF light, bit 1) were not blended:
  58721 380,812 px, the alarm bursts before the shatter up to 596k. Both bits were off because they made the
  shatter (the stale copy above) and the first-person reef worse. The reef: a light's position and direction are in
  view space, and so are the normals of the draws they light (the map and models are transformed on the CPU; normals
  aren't blended), so the previous frame's sun lit the current normals from where the camera was (fp 637 -> 2,755
  per in-between; frames 2527-2529 with every sun load forced to the previous frame's: 88k px, to the current
  one's: 16k). The previous frame's position and direction are now first taken into the current view by the rigid
  motion of the object the light is loaded for (the draw after it; the map's motion is the camera's), or by the
  camera's when that object isn't rigid (`BlendLightVectors`: `R^T (prev - to) + from`), so only the light's own
  motion is blended; without a motion they stay the current frame's. Review (Fable): most battle lights are fixed to
  the camera (first battle 60,985 of 73,050 positions unchanged), and the carry turns them away from what the game
  sent. Leaving unchanged vectors alone was tried: first battle 3,797 vs 3,795 carried, Antonio 1,710 vs 1,664 (T=0.5
  both-frames the same, 8,165 / 8,166): the normals they meet are the current frame's, so the carried light is the one
  that gives the previous frame's shading at T=0. Carrying by the lit object's motion instead of the camera's alone
  (a ship moving against the world carries its own lights): first battle 3,799 -> 3,795, Antonio 1,685 -> 1,664.
- **The strict test blanked 58722** (`ShowsOwnCopy`, test only): the strips are new draws, which the strict test
  collapses, and the copy had cleared the EFB, so the in-between was black (2,184,960 px, every pixel; also on WSL,
  not only Metal). Draws that read a texture the same frame copied earlier are left drawn: they show what the
  frame's earlier (paired, tested) draws made. They are still compared, so an error in them still counts.
**What is left at 58722 (255,735) is the strips' own geometry, not an error of the blend:** the strips have no
partner and are drawn where 58722 puts them, which magnifies the picture about 0.2% from the top-left (the HUD
bracket sits 1-2 px off in both the in-between and the real 58722). Matching 64-px blocks of the in-between to
real 58721 by integer shifts: shifts grow from 0 to 3 px with x and y, and the pixels over 4% drop from 365,011 to
30,979 (the rest is sub-pixel); the control (58721's in-between) is 124 / 124. **58723** has no in-between (the
scene change test: the scene's draws are gone, only the shards are left), and **58768** shows the next frame (the
shards vanish; a replay of the next frame can't draw what it no longer has): both as before.
**Results** (strict-all, mean per in-between, next094 -> now): shatter 262,706 -> 3,534 (58722 255,735, 58720
2,217, the rest 0-2); opening 0 -> 0, first battle 0 -> 0, pyramid 114 -> 114, Maramba pan 200 -> 200, reporter's
state left 106 -> 106, right 238 -> 238, first person 637 -> 637. The wider range (58656-58770, 111 in-betweens,
the alarm bursts included): 227,569 -> 4,117; the bursts (58663-66, 58682-86, 58702-06, up to 596k) -> 0-1,614.
Both-frames measure at T=0.5 (`build/sh/tools/bothr.cpp` in the worktree: the range of both real frames taken over a
window of radius R, so motion of about 2R px isn't counted): shatter R0 283,110 -> 221,633, R8 24,992 -> 21,642;
the first shards (58724-58731) R0 353k-417k ->
1k-44k, R8 ~19k -> 0-2k; the falling shards later move more than 16 px a frame, so they stay "out" at every R
(motion, not the copy). The other seven scenes are unchanged within 15 px.
**The copy patch elsewhere** (A/B with `AURORA_REPLAY_LIVE_COPIES=0`, T=0.5, the in-betweens compared): the
pre-battle field, the Baltor ship battle, a deck battle and the save menu: identical. The world map's start menu
(Start, B, X: the camp menu's screen grab at `0x667540`, issue #37): with it off, every in-between while the menu is
open drew the menu's backdrop from the replay's own first grab, 130k px off the real frames (both-frames 36k px
each); with it on, 0. That is a 60 fps fix in itself (the backdrop jumped between two pictures).
**Review fixes** (`recompcore-gxruntime-replay-live-copies.patch`): the copy snapshot holds the texture handles (a
copy made after a state load's cache clear at a freed address could pass as the old one), the off switch is read at
first use (Android sets the environment in `main`); new `recompcore-gxruntime-texture-frame-drain-guard.patch`: the
#37 texture-frame calls drain only with a frame open (one debug run faulted in `push_verts` on a null
`g_recordingFrame`; not reproduced).
**Not checked:** Windows, Android, the Mac; the battle swirl (#35) and Drachma's pose plane (#9) with 60 fps (no
states); Display refresh (the replays of one frame at several t take the same path).

### 60 fps review round after next094: guesses out, colours per object, snaps, cuts, cost (2026-11-24)

Fable reviews of next094's 60 fps work, each finding fixed or dropped by running (branches `interp-synth`, `interp-cost`,
merged into next094 as `e4f2e24`; then `interp-all` with the shatter work). The release gate for 60 fps is the
**both-frames measure at T=0.5, old host vs new, per frame** (pixels of the in-between outside the range of both real
frames; `build/syn/gate.sh` in the worktree): the strict test (T=0) can't see guessed values, look-alikes paired
crosswise, decisions that depend on t, or cuts. Pictures decide where a count can't (a torn picture can score well).
- **Guessed matrices removed** (`ade3941`'s synthesis, `SKIES_INTERP_NEW_MATRICES`): nothing checked the guess, so things
  fixed to the screen moved with the camera (the first battle's darkening layer over a band in close-ups, 10224
  149,275 -> 117; the ship battles' command-wheel icons gone for a picture, EU 1813 / 1816 / 1883, US 99016-99085), and
  no scene was better with it (reef, pans, walk, world map, pyramid, shatter, battles: 0 frames better). Equal to
  next094 with the switch off, byte for byte.
- **Colours blend all or nothing per object** (task 0 as one): a 2D screen fading in from black (the first battle's
  results, 9906) was a patchwork for a picture, its unpaired tiles at full brightness (219,608 px -> 524). A turning
  draw counts as its object's colour partner only before the middle.
- **Turning snaps** (Collapses, KeepMatrixScale) are decided at t = 0.5 for every t, and a turning draw is held whole
  before the middle (positions, colours, coordinates and array values as at t = 0) and the current frame's after: at
  the display's rate a part turning round stepped new -> shrunken -> new (first battle 9500: 0 / 17 / 65 / 8 / 0 snaps at
  t = 0.08 / 0.2 / 0.5 / 0.83 / 0.95, now 65 at every t). Holding jump snaps the same way was tried and dropped: a
  jump's group includes draws with no partner, and the held ones landed on wrong places (the enemy ship came apart at
  9513, t = 0.1) although the count looked better.
- **Camera cuts** have no in-between (a real picture shows): the fitted camera turned more than 18 degrees in one frame
  right after a pair in which it was found and turned less than 2, and the camera object's draws moved by more than
  15% of their distance (cuts and whirls 25-109%; a still deck the fit read as 27 degrees: 5%). The JP world-map battle
  start blended 72-88 degree cuts into a view halfway between two shots; snapping the draws instead tore the deck. A
  whirl's first frame loses its in-between too (the next frame isn't known yet). `SKIES_INTERP_CUT_ANGLE=<degrees>`
  (0: off).
- **Cost, output unchanged byte for byte** (`interp-cost`; 25,189 pictures in 28 scenes identical, a review's 52,590
  blends at shuffled t identical): alignment shortcuts (unchanged kinds in order; any other order costs two gaps, unless
  the in-order cost reaches the 1e30 cap; gap floors computed once), float-only matrix distances, per-frame sorted
  lists kept by serial, unmoved fast paths, unchanged loads / colours / coordinates left as the copy holds them, inline
  byte compares, and ApplyPlan's t-independent decisions made once per frame pair (display rate). Pocket 5 save point,
  blend per in-between: next094 6.1-6.3 ms -> 4.8-4.9 (v0.93 5.1-5.3); Thor 4.0-4.2 -> 3.2; JP battle start at 240 Hz
  (Windows, RTX 5080): 3.31 (v0.93) / 2.57 ms per frame.

**Light blending on by default (`SKIES_INTERP_COLOURS` 31; owner's decision 2026-11-24).** With the shatter work's lights
and chans' colours blended, the Red Alarm pulse ramps at 60 fps instead of stepping at 30 (each in-between had the next
frame's light), and battle lighting moves by a few levels (hard to see). Measured cost (`interp-all`, 31 vs 28, three
rounds each, 62 s): **no frame rate or in-between lost anywhere**: Pocket 5 first battle 1.00x both, 1,744 of 1,800
interpolated both (30 skipped at the battle's start transition, the same budget event in both); save point 1,797 of
1,800 both, speed its usual 0.84-0.93x in both; Thor first battle 1.00x and 1,744 of 1,800 both. Blend per in-between:
Pocket 5 battle 3.0-3.3 vs 2.6-3.1 ms, save point 5.9 vs 4.9 (+1.0; v0.93 5.2), Thor battle 2.6 vs 2.3; the video
thread per 33.3 ms game frame about 7.0 vs 6.6 ms (Pocket 5 battle), 11.8 vs 10.9 (save point), 5.8 vs 5.5 (Thor). The
cost is the lights' own work (about 2,700 more light and colour loads a frame, a rigid fit for each lit object, the
vectors carried): colour and light loads skip the matrix alignments, their list is kept per frame, and a colour load
unchanged between the frames stays out of the plan (all exact). `SKIES_INTERP_COLOURS=28` turns lights and chans off.

### 60 fps after v0.93: first person over the reef, the strict test, colours (2026-11-24, issues #24 and #18)

**Report** (Cawl87, v0.93, RX 7800 XT, VRR, Vulkan): objects warp as they come on screen while panning (tree
tops, crates, railings), and the reef warps when switching to first person; a save state for the latter
(`build/i24c/state3.sav`, press Y). Their 60 fps clip repeats about every other in-between (a picture, then a
two-step jump); their 144 Hz clip doesn't. The panning warp wasn't reproduced (WSL, Windows): the reply asks for
their 60 fps log (`[interp] N of M frames interpolated (K skipped ...)`).
**The strict test** (`SKIES_INTERP_STRICT=1` with `SKIES_INTERP_T=0`): what had no partner in the previous frame
is hidden (new position/texture matrices zeroed except identities, new draws collapsed to a point), so the
in-between must equal the previous real frame; it is exactly 0 where nothing animates. Every differing pixel is
a pairing or position bug or a change that isn't a position. Scripts (worktree `build/i24c`): `strict.sh RUN`,
`strict-all.sh TAG` (seven scenes: Red Alarm shatter, opening, first battle, pyramid, Maramba pan, the
reporter's state panning left / right, first person), `midcheck.sh RUN` (T=0.5: pixels outside both real frames,
which the strict test can't see).
**Causes and fixes** (`interp60.cpp`, branch `next094`):
- Matrix loads carry their draw's object; two objects' matrices never blend; a gap floor for position matrices
  (`9d88621`); a kind whose objects are unchanged is aligned whole (`f8b7e8d`, the per-object grouping cost the
  Pocket 5 0.3 ms).
- The reef rocks (camera-facing quads of one object in view space) moved further in the fast move into first
  person than the gap between them, so pairing by place took a neighbour's: objects of 4-256 float draws are
  paired again by their own rigid motion or, when it doesn't fit, the camera's (the largest rigid object, the
  map), each piece taking the previous piece 4x nearer than any other (`8b790d6`; objects paired by number are
  left alone, `5edbcb6`; 70% of the fewer pieces, `45c99aa`). `SKIES_INTERP_CAMERA_PAIR=0` off.
- A load's kind includes the next draw's format, count and texture: when that draw changed (the sky backdrop) or
  its texture moved (Vyse's shadow, a render target at another address) the matrices had no partner and took the
  next frame's place. Leftover loads are aligned by object, address and size; object-less ones by the next
  draw's key without its texture (`ade3941`).
- (Removed before v0.94.) A matrix with no partner got the previous value the camera's motion would give it
  (`ade3941`, for the reef haze). Nothing checked the guess: things fixed to the screen were moved with the camera
  (the first battle's darkening layer over a band of the picture in close-ups; the EU ship battle's command-wheel
  icons gone for a picture), and no scene was found where it made a picture better (the reef's first-person
  switch byte-identical without it). Its identity-matrix exception (`45c99aa`) went with it; the strict test still
  leaves identity matrices drawn.
- A paired draw past the jump test whose jump its object's (or the camera's) motion explains keeps its partner
  (fitted motion left outlines).
- Colours and texture coordinates of paired draws (Sonnet worker, `4095e4e`): the torch glows, the save point's
  streaks and the fading rocks read indexed arrays (texture coordinates, colours) that change every frame; they
  are blended in a copy the replay reads, with direct colours and coordinates (`SKIES_INTERP_COLOURS`, mask 28).
  A coordinate that steps a flipbook cell (all vertices shifted by a quarter or more of the part shown) isn't
  blended (`8631659`: at T=0.5 the flames split and the glow vanished; the strict test, at T=0, can't see it).
  Colour and light XF loads pair through the draw after them (bits 1 and 2, still off: they made the Red Alarm
  shatter worse). Only changed elements are blended and only blended ranges copied (`deb01e3`).
**Results**, strict mean per in-between (before -> now): opening 255 -> 0, first battle 223 -> 0, pyramid 51,316
-> 114, Maramba pan 1,699 -> 200, the reporter's state left 2,341 -> 106, right 1,073 -> 238, first person
17,676 -> 637; the first-person switch (both-frames measure) 555k -> 49k on Windows, 388k -> 35k on the Pocket 5.
Windows D3D12 = WSL. Left: one-pixel seams where the game re-clips map pieces (no vertex-for-vertex partner),
objects new in the next frame, stepping animations (fire in the tower's lantern).
**Open (since solved: the Red Alarm screen shatter, above):** the Red Alarm shatter stays at 180k-860k (strict). Not render-to-texture: the replay re-captures from its
own blended draws (both copies, ping-pong `0035d4e0/003a84e0` / `004024e0/0044d4e0`), T=1 equals the real frame,
every prim and matrix equals the previous frame's at T=0, swapping arrays, start registers, texture frame or
per-vertex bytes changes nothing; the ambient (`0x100a`, pulsing ~5% a frame) blended made it worse. A replay of
an older shatter stream comes out black. The T=0.5 pictures look right.
**Cost** (Pocket 5, save point, 60 fps, blend per in-between): v0.93 5.2 ms, now about 6.2 (colours 0.5 of it).
Speed there swings 0.84-0.99x run to run on v0.93 too; compare blend times.
**Note:** test runs share the user's pipeline cache (`~/.local/share/Skies of Arcadia Legends/pipeline_cache.db`;
`video.cpp` passes no cache path). A debug run that blended XF words as floats stored a broken texgen config and
every later run aborted at boot (`unhandled tcg src 21`) until its 4 rows were removed; run risky experiments with
`XDG_DATA_HOME` pointing at a copy.

### 60 fps: Maramba's pier and the pyramid's flames after v0.92 (2026-11-23, issues #18 and #24)

**Places:** #24 is Maramba's port (the reporter's 11-23 state; the Sailors' Island bridge above was the wrong
place), #18 the pyramid's torches (the reporter's 11-22 state). Test: `SKIES_INTERP_T=0`, where an in-between must
equal the previous real frame; per in-between, the pixels differing from both real frames (`build/i24b/art.sh` in
the worktree). The pyramid's torchlight flickers, so there a flame-to-holder tracker on the dumps instead.
**Causes and fixes** (`interp60.cpp`):
- The sky haze sends culled strips as zeros, so Align's gap (4x the median) was 0 and the one visible strip went
  unpaired (a band): a per-item gap floor of 0.1 x |position| (`SKIES_INTERP_GAP_FLOOR=0` off), pairing by mean
  vertex (`SKIES_INTERP_CENTROID=0` off) and the repair pass's distance over every vertex.
- Depth-sorted flames swapping places released a pair, which snapped every flame on screen: a trigger now snaps
  only its own object's draws, or object-less draws near it (`SKIES_INTERP_LOCAL_SNAP=0` off).
- Deferred tasks (flames, glows, haze: `TaskRunDeferred`, r30 = the list slot) now get their object, and an object
  whose draws are alike one for one in both frames pairs them by number (`SKIES_INTERP_ORDINAL=0` off).
- The game clips some pier pieces to another vertex count as the camera turns (no partner), and alike planks
  paired with their neighbours; a released one snapped every wood draw of the map task. Per object, the rigid
  motion of its paired draws is fitted (Horn's quaternion method, up to 512 points, two refits without far points;
  rigid when 70% of the points follow it within 0.5% of their distance): unpaired or jumping draws move back by
  it, and in an object of 32 draws or more a draw that doesn't follow it is paired with the previous frame's piece
  the motion takes it to (`SKIES_INTERP_RIGID=0` off).
**Results:** Maramba 2575 14,409 -> 1,693, 2587 61,230 -> 3,122, 2588 86,956 (the object-tag build) -> 2,263 (v0.92 -> now); pyramid
draws snapped 2,943 -> 201, the tracked flame in line; the battle-entry shatter and the first two cutscenes
byte-identical; WSL, Windows D3D12 (same numbers), Pocket 5 and Thor (same numbers on both; 60 fps at 1.00x,
blend 2.8 / 2.3 ms). About 0.2-0.3 ms more per blend on WSL.

### 60 fps: sprites drawn a frame ahead, and the FPS counter (2026-11-22, issues #18 and #24)

**What the reporter saw (v0.91.0-beta, the new engine):** #18, the pyramid's flames jump at 60 fps and are
fine at 30; #24, objects warp at 60 fps (FrameMode 1) and more at Display refresh (FrameMode 2), whose FPS
counter also read over 144 on a 144 Hz screen.

**Cause** (reporter's state `state-skies-slot2.sav`, USA, the pyramid beside the flames; a temporary pairing
trace in `BuildPlan`): two ways a sprite in an in-between picture was drawn at the next frame's position while
the rest of the picture was blended, so it moved ahead of its holder and back at every picture.
- **Texture flipbooks.** All the flames (~140 quads: two per flame, textures `03fa2d`, `03fce1`, `03ff95` in one
  frame, `03f8d3`, `03fb87`, `03fe3b` in the next) change picture at once. Their key changes, so the aligned
  pass leaves them all unpaired, and the texture-change pass (#18's first fix) looked at only the first 64
  candidates of a shape: half the flames stayed unpaired, drawn as they are.
- **Depth-sorted sprites changing places.** The game sorts see-through sprites back to front; two alike flames
  that swap places between frames were paired each with the other one by the order-keeping alignment, which
  jumps (`VertexJumps`), and a jump snaps the pair **and every draw with its texture**.
Display refresh made it worse: its pictures mostly sit early between two frames (at 144 Hz, t ≈ 0.2 / 0.4 /
0.6 / 0.8), where a sprite drawn at the next frame is furthest off: measured flame offsets against their place
at t were 32 px at t = 0.25, 21 px at 0.5, 8 px at 0.75 (1707x1280 picture).

**Fix (`interp60.cpp` `BuildPlan`):** pairs whose first vertices jump are released before the texture-change pass;
that pass now takes, per shape, the closest pairs of all left-over draws first (every candidate, up to 65,536
pairs per shape, so a scene change still costs little), between another texture or two released draws; a
released draw left without a partner snaps its texture's group as before (the battle-entry shatter).
`SKIES_INTERP_REPAIR=0` skips both passes. **FPS counter:** counted where each picture is presented
(`video.cpp` `CountPicture`: the 30 fps present, the retrace presents, the timeline's), not as a frame plus its
in-betweens, since at the display's rate most frames' real pictures never show.

**Checked (WSL, the reporter's state, camera turning with the C-stick, `SKIES_INTERP=1`, frames dumped; real
frames byte-identical before and after):** flame offsets in the in-betweens from their place at t: t 0.5 before
-4.9 / -8.9 / -20.9 / -11.7 px, after +0.7..+1.8; t 0.25 (`SKIES_INTERP_T`, as Display refresh's early pictures)
before -9.4..-32.1, after +0.5..+1.2; t 0.75 before -1.8..-8.0, after +0.5..+2.3. Trace: the flipbook frame left
~70 quads unpaired before, none after; the swapped pair is paired with its own flame. Opening cutscene and first
battle: no in-between changed (87 / 88). Sailors' Island (warped in with `me004a.sct`, Vyse's position poked at
`0x80E53FB8` / `0x80E53FC0`, the rock clouds of #24 in view): every pair already right, no change. Blend cost
the same (pyramid 0.51 / 0.41 ms per frame, before / after, noise). FPS counter: a throttled FrameMode 2 run
(`SKIES_DISPLAY_HZ=144`, WSL presents ~42 pictures a second) read 43 with 630 pictures traced in 15 s.
**Not checked:** a real 144 Hz screen (Windows), the exact #24 bridge view, Android.

### Battle screen plane: Drachma's victory pose (2026-10-22, ws31, issue #9)

Sandbowl (v0.80.0-beta, with a video): in 16:9, Drachma's victory pose "reverts back to 4:3". The
video at 60 fps: on about half the frames of the pose the picture is the whole 16:9 scene squeezed to
0.75 of its width (landmarks 0.75 times as far apart as on the neighbouring full frames), in a box that
slides left and right with the camera shake, black around it. Vyse's and Aika's poses are fine.

Reproduced on WSL with the ws30 static module. No save had Drachma, so `shipdebug.c` gained a party
request (`'PTY' << 8 | 3` to `0x8031AA20`: the game's own join, `fn_800FF6B4`, stats from his table);
from `10-worldmap-android.sav` with Drachma joined, Encounters at 400 and flying forward, a deck battle
starts; the victory pose is the game's random pick, steered by poking its rand seed (`lbl_803469A8`,
`fn_8025ECC4`) before the last command. The projection trace has no chain only in Drachma's pose, and
logging every 2D polygon that misses an edge showed none during it either. What it does have: the pose
turns on the battle's screen copy (`lbl_8030A10C + 0x6C` bit `0x40000000`, set at `0x80056CA4` and
`0x8005B7B0`); `fn_8002FF70` draws the task list in two passes with the copy in between
(`fn_80226D14`: `GXCopyTex` with clear), and the only task drawn after it (a hook on the copy that
listed the tasks) was `fn_8003484C`. That task draws the copy back on a model in front of the camera
(unit matrix, `njTranslate` to the screen distance, rotate, scale: the shake), through `fn_801CEF30`,
`fn_801CF020` or `fn_801CF0F8` by how the model is animated (the trace: `fn_8003484C+0x158` ->
`fn_801CF0F8` -> `fn_80287B38`). The model is sized to the game's own field of view, so with the
widened one it covered the middle 4:3, the copy squeezed into it, and the clear left black around it.
Its 2D branch (no model, `fn_800333A0`) wasn't seen.

ws31 sends those three calls (`0x8003497C`, `0x80034994`, `0x800349A0`) through `UNWIDE` wrappers
(`fullwidth.S`), as the battle-entry shatters: the plane is drawn at the game's field of view and covers
the whole picture. The wrappers are in a new input section, `.trkcave_late`, which `cave.ld` places
after all other MetroTRK-area code, so no older symbol moved (the script VM's handler table holds
pointers to the cutscene stubs, and a state brings the old table back). Checked on WSL: the same state
and seeds on the ws30 and ws31 static modules, 9 shots each during the deck part of the pose: ws30 boxed
on 4, ws31 on none; the rest of the pose and the results screen as before. Retroid Pocket Nova (local
test APK `skies-recomp-ws31-2026-10-22-test.apk`, PGO from the main checkout's profile): the launcher
re-patched the imported USA disc to ws31 on its own (`7ef9451c`); the same battle state, three seeds,
9 shots across Drachma's pose: all full width. Retroid Pocket 5 (the same APK over the Aurora session's
test build; its USA disc re-patched to ws31 too): three seeds, 12 shots, all full width.

### Match screen: ultrawide and any other shape (2026-10-17 night)

The game patch takes any target aspect in `ws_config.display_aspect` (Hor+ 3D, HUD anchors as a
fraction of the width gained, full-width 2D and screen copies), so ultrawide is a frontend setting:
`[Skies] Widescreen = 2` (`recompcore-match-screen.patch`). `Presenter::OnBackbufferSet` reports the
backbuffer size to `SkiesSettings::OnScreenSize`; with Match screen a new shape queues `ApplyNow`
(always a host job: single core presents on the CPU thread), which writes the window's aspect to the
game and Dolphin's custom ratio as the window's own width and height in the **current** config layer
(this run only; `GFX.ini` keeps 16:9). Clamped to 4:3..32:9: a narrower window letterboxes at 4:3, a
wider one pillarboxes at 32:9. No window yet: 16:9. Launcher, in-game menu (Left / Right steps 16:9,
Match screen, 4:3) and Android Settings offer it.

Checked 2026-10-17 night (USA ws22, no ultrawide monitor here):
- WSL, `ws_config.display_aspect` poked to 16:9 / 21:9 (64:27) / 32:9 in ten states (field, the
  opening cutscene with dialogue, both battles, Baltor ship battle with commands, save menu, red
  alarm, world map, deck battle): 3D widens, every HUD anchor reaches the edges, menus and dialogue
  stay centred, backgrounds full width.
- WSL, Match screen in a 2560x720 (32:9) window: the battle-entry shatter, spell effects (dark and
  bright full-screen overlays), the red alarm pulse, a cold boot (logos, intro text, title, the attract
  flight) all full width. Live switching 2 -> 1 -> 0 -> 2 (`config:Dolphin.Skies.Widescreen`) and a
  state load keep the right aspect.
- Windows (release build, Vulkan, 3x): the window resized to 1920x1080, 2560x1080, 2580x1080,
  3440x1440, 1920x1200, 3200x900 and 1440x1080 (client sizes): the log's `[skies] picture WxH` follows
  each, and the picture fills the window.
- The world map's flight meter and compass keep their shape at every width (the "stretch" first
  reported was a Picture change made in the world map's menu, *Known issues*).
- Edge scenery at 32:9 only: the red alarm room shows a white wedge of level geometry at the far left,
  the world map's cloud wall edge shows, and the attract cutscene's palace has a black void past the
  right of the 21:9 area (at 3440x1440 it starts at the edge). 21:9 was clean elsewhere.
- Sharpness: the 640-wide EFB is stretched across the width; 3440 pixels wide needs about 5x for full
  horizontal detail (3x is soft).
- Android (Retroid, debug test app `skies-ws23ms-2026-10-17.apk`, ws23 modules): Match screen at the
  native 1920x1080 gives 1.778; `adb shell wm size 1080x2400` (a 20:9 phone) gives 2.222 live, the
  picture fills 2400x1080 at full speed (100%, 59.8 fps), minimap at the edge; `wm size reset` back to
  1.778. The in-game menu's Picture row shows "Match screen" and steps to the others. (Automation pad:
  `press:z=1 wait:0.6 press:z=1,start=1` opens the menu; a `tap:start` after `press:z` doesn't.) The
  branded app's Settings row (Kotlin) is compiled in but not looked at.

### Texture filtering, anisotropic filtering, scaling (2026-10-21, branch `gfx`)

Requested on Reddit (r/recomps, v0.60.0-beta thread): texture filtering options, and resolutions
"lower" than 640x528 for an original-resolution look on 16:9 (640x360 or 768x432). The Resolution
setting is Dolphin's integer EFB scale and 1x (640x528) is the GameCube's own picture, whatever the
aspect, so there is nothing lower; what blurs it on a 4K screen is the bilinear scaling to the
window. Three Graphics rows now expose Dolphin's own settings (launcher: `moderngekko-local.patch`;
in-game menu and Android: `recompcore-gfx-options.patch`), stored in `GFX.ini [Enhancements]`:

| Row | Choices | Dolphin |
|---|---|---|
| Texture filtering | Original / Smooth / Sharp | `ForceTextureFiltering` Default / Linear / Nearest (0 / 2 / 1) |
| Anisotropic filtering | Off / 2x / 4x / 8x / 16x | `MaxAnisotropy` Default / Force2x-16x (-1 / 1-4) |
| Scaling | Default / Sharp / Smooth / Bicubic | `OutputResampling` Default / SharpBilinear / AreaSampling / CatmullRom (0 / 5 / 6 / 4) |

All three apply live (Dolphin reads them each frame). Checked on Windows (a test copy at 1x in an
853x480 window, set through the automation's `config:` and screenshotted): Sharp scaling visibly
crisper than Default, Sharp texture filtering pixel-crisp textures. The in-game menu's Graphics tab
has 11 rows now (the menu shrinks to fit its tallest tab), so its three descriptions are one line.

### HUD placement: edges, 21:9, 16:9 or the original layout (2026-10-17 night, branch `hud`)

User request: on an ultrawide the HUD at the screen's edges is far apart, so the player picks where it
goes. `[Skies] Hud` (launcher, in-game menu Graphics, Android Settings): **Screen edges** (default, as
before), **21:9 area**, **16:9 area**, **Original 4:3**. The game patch reads `ws_hud_aspect`, a float
at a fixed address (`0x80002E9C`, `.ws_hud` in `cave.ld`, just below `qol_input`; free in every earlier
build, whose data ends at `0x80002BD8`, so the frontend writes it whatever the DOL): 0 = the anchors
reach the picture's edges, an aspect = they reach the edges of a centred area that wide (never wider
than the picture, so 21:9 on a 16:9 picture is the edges), < 0 = no anchor moves at all (the game's own
HUD in the middle 4:3, clipped there, as before ws9; the SP gauge keeps its own height too). In
`ws_anchor_find` the x move is computed from the HUD area's scale instead of the picture's; the
pieces keep their shape either way (the 2D squeeze is still the picture's). Not in `ws_config`:
growing it would move every later patch variable, which states from earlier builds still have at the
old addresses; `WS_VERSION` stays 10. `recompcore-hud.patch`; the launcher row is in
`moderngekko-local.patch`.

Checked on WSL 2026-10-17 night (test DOL `build/game/GEAE8P-hud`, SHA-1 `0569daa3`, module
`build/us-genhud/module-linux`, worktree `~/projects/skies-aspect`), Match screen in a 2560x720 (32:9)
window, each choice switched live (`config:Dolphin.Skies.Hud=N`): first battle (party panel, command
wheel, SP gauge), the Baltor ship battle with commands (left column, command grid top right, enemy
plate below it: the layout scales to the area, `dx` +175 included) and the world map (altitude gauge,
compass). The 4:3 choice matches the Original 4:3 picture's layout (ship battle compared). The in-game
menu's HUD row steps Screen edges -> 21:9 -> 16:9 -> 4:3, applies on close (log `[skies] HUD 21:9`)
and saves `Hud`. Android: the Settings row compiles (`compileDebugKotlin`), not run on a device;
launcher row built, not looked at. Not checked: Windows, the field party status and dungeon minimap
(right-edge anchors, same code path), the European DOL (same sources, no new game address).

### European intro in sync with its music (2026-10-21, branch `cutscene`, issue #3)

A comment on issue #3 (GLEclipseGaming): with the European disc the intro's picture and music drift
apart. The European game (its 50 Hz walking and credits: "The European disc walks faster" below) runs at 5/6 speed at 50 Hz (the port runs
it at 60 Hz, `eu-boot.md` in the research checkout), but three of its scripts were retimed for 50 Hz:
the scenes set to a streamed song, `me299a` (the intro, `m01`) and `me298a` / `me250a` (`m03`). Their
waits and motion times are `x / 1.2` (expression words `0x04000000 x 0x04000000 0x3F99999A 0x13`,
271-306 instructions each, 1016 in all), where the USA and Japanese scripts have `x`; no other script
of any release has the expression (all 258 scripts of each disc, decompressed, checked). The song files
are byte-identical on every disc, so at 60 Hz the European picture ran 1.2 times as fast as the music.
Besides those, the European scripts differ from the USA ones only in expression lengths and an extra
`Switch` block in the intro.

`patches/game/pal60.c`: the script loader `fn_801F7158` (one caller) copies the decompressed code into
its buffer with one `memcpy` (`0x801F72A8`, `redirect_sites`); `pal_script_copy` makes each 1.2 there
1.0, so the script keeps its size and `x / 1.0` is the USA's `x`. A save state made before the fix
keeps the old script until the next load. Checked on WSL (JIT, cold boot, muted, the game frame of
each camera shot of the intro, `cs_shot`): shots common to both releases come at 0.84 of the USA frame
unpatched (1 / 1.2; the whole intro 3178 frames against 3753) and at the USA frame patched (within
0.6 %, the polling step; 3775). The `m03` scenes use the same mechanism and were not played.
Again with ws29 (after ws28): WSL JIT 0.993-1.005 of the USA ws29 frames; Windows, the European
static module (LLVM, no PGO) with the MSVC runner, within about 1 % (the intro ends at 3763, USA 3752).

### European 50 Hz audio (2026-10-21, branch `pal60`, issue #3)

The rest of the European release's 50 Hz changes are in its sound, found by comparing the
European and USA `sound/` folders (the Dreamcast PAL release had the same: Riggles' 2025 60 Hz
patch re-timed its cutscenes and restored the USA sound effects). The USA and Japanese discs need
none of this.

- **Streams.** 223 of the 310 stream pairs are time-stretched (pitch kept) to 1.2 times the USA
  length: the spells' and S-moves' `KO00NN` (voice and effects pre-mixed; the action waits for
  the stream's end, *Spells and special attacks* in the decomp's `qol_cheats.md`), battle voices
  `B702NNNN`, field voices `f71000NN` and three victory lines. Fitting each European loudness
  envelope to the USA one (time scale and offset) gave 1.20 for most; 13 were re-edited (S-moves
  `KO0036`-`KO0056`, some `f71000NN`, `B7023000`, `B7024700`), longer than 1.2 times, Cutlass Fury
  (`KO0036`) with a ~2.5 s fade-out tail; the rest (25 `B702`, 54 victory lines, 2 field voices,
  the songs `m01`-`m04`) are the USA files. At 60 Hz the European Cutlass Fury stream ran 978 game frames
  (16.3 s; the USA one is 11.6 s).
- **Sound banks.** In all 279 enemy banks (`e6*.info`) and `m5100000.info`, every sequence's
  tempo is 5/6 of the USA one (the MusyX song header's initial tempo at `+0x10`, the tempo table
  at the offset in `+0xC`, `{tick, tempo}` pairs whose `0xFFFFFFFF` terminator holds a tempo too,
  and a few tempo fields elsewhere): 120 → 100, 250 → 208, 60 → 50. The `.samp` data, the field,
  voice (`stv`), crew (`cr`) and common banks and the music banks (4216 tempos) are unchanged.
  Two banks have 4 other changed bytes (`e6k006`, `e6p001`, not tempos), left as they are.
- **The game stops a stream at its header's nibble count**, not at the file's end: `PcmPrepare`
  (`fn_802159E0`) sets the descriptor's end (`+0xC`) to `(nibbles >> 1) & ~0x1F` and the refill
  (`fn_80216744`) zero-fills past it. So a shortened stream can keep its file's size.

`recompcore-pal60.patch` (`DiscIO/SkiesStreams.{h,cpp}`, `DiscIO/SkiesPal60Data.inc`): the
extracted disc registers the files `SkiesPal60Data.inc` names, and the game's first read of a sound
file starts a background pass that makes 60 Hz copies in `Cache/SkiesPal60/`, served in place of
the originals (the banks first, then the `KO` streams, then the rest):

- a stream pair is checked by its header sample counts, decoded, shortened by its factor (WSOLA:
  30 ms Hann frames at half overlap, each placed where it best continues the last within ±7.5 ms,
  picked on the sum of both channels), cut with a 0.25 s fade at the USA length for the re-edits
  (their factor matches the end of their sound to the USA's: Cutlass Fury 1.286, 11.57 s against
  11.58 s), and re-encoded with its own coefficient pairs into a copy of the original file, its
  header's sample and nibble counts (and loop end) shortened;
- a bank is checked by its size and SHA-1, and each listed tempo field (a big-endian `u32`) is
  multiplied by 1.2: 2586 of the 2772 come out as the USA value, the other 186 one off (Europe's
  rounding).

The table holds names, sample counts, factors, SHA-1 prefixes and field positions: no game data.
Same sizes, so the disc layout and save states are unchanged. A stream or bank already loaded
when its copy becomes ready keeps the European timing until the game reads it again (first run
only). The re-encoding is lossless for unchanged audio (120-131 dB against the original decode)
and ~30 dB for the shortened audio, the format's usual level. Offline check: each shortened stream
fits the USA envelope at scale 0.99-1.0 (r up to 0.999).

Checked on Windows by ear (the user, 2026-10-21; a test copy of the European game with the
streams and banks replaced by the prototype's output, `C:\dev\SkiesLang`): "converted is much
better than original eu", and with the banks too "definitely works better"; the app's own output
(this patch, WSL) in the same copy: "that was perfect". In game on WSL (JIT): Cutlass Fury's stream
818-832 frames with the prototype's files, 709-821 with the app's, against 933-1150 original.

Platforms (2026-10-21, a fresh cache each, the European disc booted without a state):

| Platform | Made | Result |
|---|---|---|
| Linux (WSL, dev runtime `build-egl`) | 18 s, speed 1.00 | the reference |
| Windows (MSVC, `tools\build-win.bat` in a copy of the branch's sources) | 53 s | banks and all 446 stream files byte-identical to Linux |
| macOS (arm64, the Mac session; patch applied last on its ws28 tree) | < 10 s, speed 1.00 | banks identical; stream names and header counts identical |
| Android (Retroid Pocket 5, test app built from this branch with the ws28 modules) | 21 s, speed 1.00 | banks identical; 434 streams identical, 12 differ after rounding (same length, loudness envelope r = 1.0000) |

On Android the copies go to the app's external cache (`Android/data/<app>/cache/SkiesPal60`).

**Slow first start on phones (2026-12-24).** The pass runs on a thread the game's thread starts, and a thread inherits its parent's
cores. On Android the game's thread is kept on the fastest core, so both shared it: 0.82x for the first 5 s and about 120 sound gaps on
an AYN Thor, at every start until all 726 files were made. `worker_cores.h` (`LeaveGameCores`) moves such a thread to the process's other
cores: this pass, the Dreamcast streams, the uncensored files, the save states' writer and reader, and the two-file read-ahead.
Desktops don't pin the game's thread, so nothing changes there. `SKIES_WORKER_CORES=0` turns it off. Checked on Linux with the game kept
on one core (`SKIES_PIN_CPU=4`): 0.83x and 92 gaps without, 1.00x and 3 to 5 gaps in the first second with it (2 with nothing pinned).

### Cutscene shots framed for widescreen (2026-10-21, branch `cutscene`, issue #10)

Issue #10 (Renatodep): in the opening "you see the Valuan ship on the side". The cutscenes are
scripted field scenes (`field/meNNNx.sct`) with set pieces built only as wide as the 4:3 camera sees;
Hor+ widening shows what was staged out of frame or never built. Found in the opening (map 201,
`me201a.sct`, 16:9 vs 4:3 shot by shot up to the first battle, 34 shots): Fina's ship by the moon with
the Valuan ship waiting just past the right edge, and the look up at the Valuan bridge whose side decks
end in mid-air short of the edges. Other edge differences there (the pirate flag's end, the pirate
ship's bow) are real objects.

`cutscene.c` / `cutscene.S` (game patch; decomp `docs/widescreen.md` *Cutscene shots*): the script VM's
ten camera commands go through stubs that note the shot, map + FNV-1a of the command's words (the same
in the USA, European and Japanese scripts; all 53 opening keys match); a shot listed in
`cs_shot_aspect` shows no wider than its aspect: the screen distance times picture aspect / listed
aspect, through both ways the camera sets the screen (`njSetScreen`, and `njSetPerspective` from the
lens, `fn_8028BAEC`); `CS_BOTTOM` / `CS_TOP` move the screen's centre so the bottom (top) edge stays
where 4:3 has it. 4:3 never zooms. Listed: `0x90763369` (the bridge, 1.36, bottom), `0xE6946063`
(Fina's ship, 1.38). To list another: play to it, `peek` `cs_shot` (key, map, script offset, opcode),
poke `test_key` / `test_map` / `test_aspect` to try an aspect live, or hash the command's words from a
SPICE dump (`SpiceSCT`, built on Linux with a Windows.h stub, `rawWords` = the command's words).

The MetroTRK code area grows to `0x80257AF8` (`cave.ld`): ws28 + this needed 0x277C of the old 0x278C;
ws29 (with `pal60.c`) uses 0x2810 of 0x3210. The
added functions (`fn_80257074`-`fn_80257A20`) are reached only by `InitMetroTRK` (checked from every
non-MetroTRK function and data pointer; dolmatch: same range and offsets in Europe and Japan).

Checked on WSL (USA, test DOL `build/game/GEAE8P-cs1`): JIT runs from a cold boot and the static recomp
module (`build/us-gencs/module-linux`, PGO profile of `modules-llvm-pgo-gp`) at speed 1.0: both shots
zoom (1.307 / 1.288 at 16:9), the bridge keeps its decks along the bottom, the waiting ship is gone,
the next shots (Alfonso's bridge) are unzoomed from their first frame, 4:3 keeps the game's distance,
and a state from ws24 picks the stubs up (the handler table is rewritten every frame). Not checked
yet: Windows, Android, the European and Japanese games in play (they build), the rest of the game's
cutscenes.

**ws32 (2026-10-22, two more shots from #10's comments).** In the opening, Fina's ship heading for the
horizon (`0xF62BE063`, 1.55): the Valuan ship's side waits at the right edge for about 8 s before it
sweeps in. On the Moon Stone night (map 202, `me202a.sct`), after "Dinner is ready!", Aika and Vyse walk
to the lookout's ladder (`0xA5940371`, 4:3 + `CS_TOP`, so Fina's head stays in frame when she walks in):
the game removes each of them just past the 4:3 right edge, so 16:9 showed them vanish in view. Both
keys, like the first two, are once each in the USA, European and Japanese scripts (FNV-1a over every
word run of the decompressed `me201a` / `me202a`).

A longer `cs_shot_aspect` would move the stubs, and the script VM's handler table in game data points at
them: a state from ws29-ws31 brings that table back, and `cs_frame` rewrites it only at the end of the
frame. So `cs_shot_aspect` is in `.trkcave_late` now, the stubs in `.trkcave_stubs`, pinned by `cave.ld`
where ws29-ws31 had them (0x26F4 into the MetroTRK area, the same offset on every disc), with the code
before them free to shrink (only `cs_note` and `cs_frame` moved, 0x5C down). Shot lists can now grow
without moving anything older.

Checked on WSL (USA, static ws32 module `build/ws32` in the `pal60` worktree, JIT for the first look):
the horizon shot zooms 1.147 at 16:9 with no hull at the edge until the ship arrives; the lookout shot
1.334, Aika and Vyse go out past the right edge, the shots after it unzoomed; a ws31 state at the start
of the opening plays all three opening shots at their zooms (1.147, 1.307, 1.288); ws10-era states (world
map, a deck battle, the Antonio fight) load and run at speed 1.00. States for the lookout:
`build/savestates/20-pirate-isle-fina-meets-mom-ws32.sav` (card save #3 of the Retroid backup, in the
house), `21-pirate-isle-before-lookout-ws32.sav`, `22-lookout-scene-ws32.sav` (the scene's first frame).
Retroid Pocket 5 (local test APK `skies-recomp-ws32-2026-10-22-test.apk` over the Aurora session's
test build; the launcher re-patched the USA disc to ws32 on its own): the lookout shot zooms 1.334 and its
end matches WSL's frame; from the ws31 opening state the horizon shot zooms 1.147, the moon at the right
edge and no hull 40 and 117 frames in (captures timed by the game's frame count, not adb polling, which
lags by seconds). Not run: Windows, Linux, macOS (game code, the same on every platform).

### Widescreen 4:3 setting: identical to the unpatched game (2026-10-10 night, DOL `7cb9de68`, `GEAE8P-ws10`)

The runtime's `[Skies] Widescreen = 0` writes `ws_config.display_aspect = 0` (handoffs/HANDOFF-settings.md). The
first frame-by-frame A/B against the unpatched DOL (Windows, `tools/dump-ab-win.sh`, state 02 first
battle, 1x single core, every real picture dumped; two unpatched runs match byte for byte) found two
things in the ws9 DOL's 4:3 mode:
- **The SP gauge sat 8 pixels high.** Its anchor's `dy` (-16) applied at factor 1 too, where `dx`
  becomes 0. Fixed: `ws_anchor_find` finds nothing in 4:3 (no move, and no unclipped anchored text).
- **Faint differences on most edges of every frame** (at most 25 of 255, ~400 pixels per frame at a 5%
  tolerance; invisible). Bisected with four DOL variants, each without one group of redirects: only
  dropping the text hooks removed them. They were no-ops in 4:3, so the cause was earlier: the DOL's
  patch data started with the 16:9 `factor`, and the hooks read `factor`, which only `ws_apply` at the
  end of a frame recomputes from `display_aspect`. So the first frame after a load (the restore puts
  the DOL's patch data back) ran the widescreen HUD path, and in this battle that left lasting
  differences. A variant whose defaults were 4:3 matched exactly. Fixed: the defaults start at
  `factor` 1 ("nothing widened yet"; `display_aspect` stays 16:9, so `ws_apply` widens at the end of
  the first frame), `WS_VERSION` 6.
- Also: in 4:3 every wrapper in `fullwidth.S` jumps straight to the game's function without a frame
  of its own (`ORIGINAL_IN_43`; the C hooks became `*_wide` behind `GATE`s), except
  `ws_set_projection`, which in 4:3 puts the game's scissor back after every projection load. That's
  what undoes the 16:9 clip after a switch: bypassed too, the HUD stayed cut to the 16:9 HUD area.
  The runtime now applies the setting at once after a state load instead of from a host job.

Result (ws10 DOL + its LLVM+PGO module): 4:3 vs the unpatched game identical on all 165 pictures, and 16:9
identical to the ws9 play build on all 198 pictures (state 02). Live switching at 3x dual core (Windows)
and on WSL: 16:9 HUD at the edges, 4:3 the original layout, nothing clipped. In 4:3 the battle-entry
shatter (state 13, flown into an encounter) covers the whole picture. Not checked frame by frame: a
live 16:9 -> 4:3 switch mid-scene (the first-frame finding says a switch can leave invisible
differences until the scene is rebuilt) and the battle-entry path against the unpatched game (no
unpatched pre-battle state; 07 was saved by a widescreen build, and the unpatched game loads its
widened camera). The low code area now holds `0xFB0` of `0x1100` bytes.
Traps: Windows paths ignore case (dump dirs `ws10B` and `ws10b` are the same directory); a 1% CPU
overclock changes nothing here, so timing can't explain picture differences in this scene.

### Widescreen: work in progress (late 2026-10-07, committed; superseded by the section above)

The source in `patches/game/` is ahead of every built DOL (`build/game/GEAE8P-ws`, the Windows module
`build\modules-llvm-pgo-ws`, the Retroid). Built and booted only as the debug variant
(`build\game\GEAE8P-ws6t` + `build\modules-llvm-pgo-ws6t`, with `trace2d.json`): cold boot, intro, title.
Not yet checked in menus, battle or field.

- **Savestates and moved patch code.** (2026-10-11: also the retrace polling loop, see *Known issues*;
  check a state with `tools/statecheck.py`.) States are taken while the game waits for the retrace inside
  `fn_801DC420`, which the old `ws_frame_end` called, so a state held a return address into patch code.
  When a later build moved that code, loading the state returned into the middle of another function
  (Windows: "Invalid write to 0x0000a855, PC = 0x80001e54", or a hang). `ws_frame_end` is now assembly
  that calls `ws_apply` and *jumps* to `fn_801DC420`, so it returns straight to `main`; states made with
  this build onwards survive patch changes. **States made with any earlier widescreen build (including
  the user's) crash in it**; memory-card saves are unaffected.
- **Patch data in old states.** A loaded state also brings back the old build's patch data section (only
  code sections are restored, `recompcore-restore-boot-dol.patch`). Constants now live in `.text`
  (`cave.ld`), and `ws_check` resets the mutable data when `ws_config.version` isn't this build's
  (`WS_VERSION`, bump it with any layout or default change).
- **Patch-code pointers in game data (ws19, 2026-10-12).** The same goes for game data the patch
  rewrites: `redirect_pointers` puts `qol_damage` into the battle action handler table
  (`lbl_802DBB10[0]`, `0x802DBB10`), and a state brings back the address from the build that made it.
  ws17 / ws18 moved `qol_damage`, so with the user's ws15 / ws16 states (and every auto-save made from
  them) each attack jumped into `qol_ship_results` ("Invalid write to 0x0000001e, PC = 0x80255594" on
  Windows, a freeze on the Retroid). `qol_frame` writes the entry every frame now. Audited: that entry is
  the only patch-code address in game data, the patch's own data holds none, and nothing registers a
  callback. Any new `redirect_pointers` entry needs the same treatment.
- **Layout:** the data section moved to `0x80002A00` (code may run to there; `ws_config` is at the start
  of data, `patches.txt` has the address). Patches are compiled `-Os`. `gamepatch.py` leaves weak
  undefined symbols at 0, so `trace2d.c` hooks in through `trace_projection` only when it's linked.
- **Battle HUD anchors (mechanism only, table empty).** `ws_config.anchors` lists code ranges
  (`lo`, `hi`, `side` in percent of the gained width, `dy` in pixels); 2D drawn with one of them up the
  call stack (`ws_anchor_find`, PowerPC back chain) gets the projection moved and no 4:3 clip. Text is
  queued and drawn by `TextFlush`, so `TextPrint`, `TextPrintN` and `TextPrintNumber` go through
  `ws_text_anchor` (moves the node when queued) and `TextDrawNode` through `ws_text_draw_node` (draws
  moved nodes unclipped). The table can be filled at runtime with `poke:` to find and tune ranges. Still
  to find: the code that draws the battle status panel, command wheel and SP gauge (`BattleHudDraw` only
  does labels and icons). The user wants the left panels moved to the left edge and the top gauge up a
  little.
- **Anchors tested live (2026-10-09, ws8 on Windows; the mechanism is in the installed DOL).** The table is
  at `0x80002A18` (12 entries of `lo`, `hi`, `side` s8, pad, `dy` s16; poke it, e.g. the scratchpad
  `anchor.sh`). One entry over all game code (`0x80003100`-`0x80300000`, side -100) moved the whole battle
  HUD (SP gauge, status panel, command wheel) to the left edge, unclipped and drawn right, except the
  "/ 8" beside the SP number, which vanished (unexplained). In the world map (state 14) it moved the
  altitude gauge and compass, and pulled in a dark quad the game normally keeps out of sight, so anchors
  must be per element. `main` is more than 12 frames above HUD draws, so it never matches. Finding the
  per-element code by bisection (poke a range, screenshot, compare boxes against a fresh unanchored shot)
  works, but Windows screenshots of a background window take ~20 s, so it's hours per scene; found only
  `fn_80005D98` (generic rotated sprite: parts of the panel and wheel) and `fn_8000A118` (part of the
  wheel). Better: a `trace2d` build, which **doesn't fit**: code 0x1287 bytes against 0x1100 below the data
  at `0x80002A00`, and code + data 0x1742 against the gap's 0x1600. More room: the debugger-stack area
  (`0x8035D4C8`-`0x803624C8`) is heap here (OSInit starts the arena at `_stack_addr` when BI2's debug flag
  is < 2, and it's 0); MetroTRK's code (`0x802547C0`-`0x8025A094`, ~22 KB, interleaved with runtime code)
  only runs when `0x800030E8` is 2 or 3 (it's 0), a candidate after a call-graph check; or raise the arena
  start in OSInit (`0x80231D74`/`0x80231D3C`) at a small cost in heap.
- **Tracing:** `trace2d.c` now records every projection load (2D and 3D) with four game return
  addresses, hits and first/last frame; `tools/readtrace.py ADDR [reset]` prints it with names.
  On the title screen it showed the 2D: `main`'s background quad, `fn_80290A60` from `fn_801D129C`, and
  `fn_801D5DD8` (a multi-part sprite: logo, PRESS START) through `fn_80005D98` (a rotated sprite quad
  used by ~20 callers); the clouds come through the 3D path (`fn_80288DE4`).

### 60 fps: frame interpolation (prototype, 2026-10-07)

The game logic is fixed-step at 30 Hz (decomp `docs/frame_loop.md`), so 60 fps means drawing an
in-between picture, not running the game faster. `recompcore-frame-interpolation.patch` does it in the
video code, for any game: it records each frame's GX command stream, replays it with every XF matrix
and every inline vertex position halfway between this frame's and the previous frame's, and presents
that picture on the first retrace of the new frame and the real one on the second. For Skies the
positions are what matter: Ninja transforms vertices on the CPU and sends them in view space, so the XF
matrices barely change (about 2 of 2,400 loads per cutscene frame; ~4,200 draws and 24,000 vertices
per frame carry the motion). Draws are paired by vertex format, count and texture; within a kind, the
two frames' lists are aligned by their first vertices (below).

Turn it on with `frame_interpolation=true` under `[Video]` in the user directory's `config.ini`
(`build\user-ws` has it), or `RECOMP_FRAME_INTERPOLATION=1` in the environment, which wins (`2` adds
statistics every 300 frames).
`RECOMP_FRAME_INTERPOLATION_DUMP=<dir>` saves the real and in-between pictures of frames 300-305
(`_DUMP_FRAME` moves the first, `_DUMP_COUNT` sets how many; the count is XFB copies since boot, so
load a state to land on a scene). `RECOMP_FRAME_INTERPOLATION_TRACE=1` logs each frame end, replay and
retrace (which picture was shown) and the draws the alignment left unpaired.

**Title-screen cloud flicker (fixed late 2026-10-07).** The user saw the title's clouds flicker with
interpolation on (not off, not in 4:3). Presentation order was right every frame (trace); the bad
pictures were single in-between frames, every one to two seconds: the lower cloud layer is ~120 alike
draws, and when one strip scrolled out of the set, pairing the n-th draw with the n-th put every later
strip halfway to its neighbour. Draws of a kind are now aligned with a banded dynamic-programming match
on their first vertex positions (gap cost four times the typical motion), so a draw that appears or goes
is left unpaired and the rest pair correctly. Checked with 240 dumped title frames
(`build\savestates\09-title.sav`, the title in the current `GEAE8P-ws` build): the four bad in-between
pictures (in-between 10-25x farther from both neighbours than they are from each other) are gone, the
worst is now 1.21 like any frame (not yet confirmed by eye). Cost, limiter off, opening cutscene, 1x: 1.468x
before, 1.432x after (slowest second 1.40 both). Only the Windows runtime is rebuilt with it.

Checked on Windows (LLVM + PGO, widescreen game): 59.9 presented fps at speed 1.0 in the cutscene and
the first battle; 299 of 300 frames interpolated; the in-between picture of a slow camera move is as far
from each neighbour (RMSE 0.0059 / 0.0058, neighbours 0.0084 apart) and shows no tearing. Cost, limiter
off, opening cutscene: 2.07x without, 1.65x with. **Open (as of 2026-10-07):** scene cuts and particles (unpaired draws show the new frame); EFB copies the next frame reads
(the afterimage effect) see the replay's; WSL (llvmpipe). Since 2026-10-08 the replay's copies stay out of RAM and the cache
(*60 fps on Android: dual core*), so the game never reads one; the Retroid's own copy and TMEM problems are under
*Green bands at the bottom of the Valuan ladder*.

**Android (2026-10-08):** a test APK has it (`skies-ws-interp-2026-10-08.apk`, handoffs/HANDOFF-android.md), switched
on by an empty `FrameInterpolation.on` in the user directory (the runtime checks for it when the
environment variable isn't set). Retroid, limiter on: first battle full speed at 59.8 fps, opening
cutscene 0.79x (46 fps), so it doesn't fit there yet. (Superseded the same day: dual core, see
*60 fps on Android: dual core* below.)

### 60 fps on Android: dual core (2026-10-08)

**What the user saw** (three screen recordings from the Retroid, `build/android/recordings-2026-10-08/`,
single-core test build `skies-ws-interp-2026-10-08.apk`): slowdowns in the world map (79-91%), deck
battles (73-82%, 46-55% during a ring attack), the red alert room (72%) and the save menu (74%); and, in
two dialogue scenes after the first battle ("You coward!", Fina in the cell), every in-between picture
black from the top down to the bottom of the text box. Savestates of the slow spots, made on the device:
`build/savestates/android-worldmap-2026-10-08.sav`, `android-redalarm-slow-2026-10-08.sav` (Windows copies
`10-worldmap-android.sav`, `11-redalarm-slow-android.sav`). The user's memory card is backed up in
`build/android/user-save-2026-10-08/`.

**Why single core can't hold 60 fps there.** Skies is forced single-core (`GEA.ini`), so the game, its
GPU command processing and the replay share one A77; heavy scenes already use ~95% of the frame without
the replay. Adaptive replay (skip it while it doesn't fit, see *patches/README*) keeps full speed but
shows 30 fps there; it is still what single core does.

**Skies' dual-core desync, explained.** The game's end-of-frame sync, `fn_801D22CC`, sends draw-sync
token `0xB00B` and polls `GXReadDrawSync` until it comes back; if two retraces pass first it treats the
GPU as hung and re-inits the FIFO (`GXInitFifoBase` / `GXSetCPUFifo` / `GXSetGPFifo`). In dual core the GPU
thread can lag that much, and the reset pulls the FIFO from under it ("GFX FIFO: Unknown Opcode"). That
is presumably why Dolphin needed SyncGPU, later single core, for this game. Fix: a PE token read waits
for the GPU thread to work through the FIFO (`WaitForGpuToDrain`), so emulated time stands still while
the game waits and the token is current when read. Cold boots in dual core run cleanly (Windows and
Android, 90 s at 60 fps), and the standard states load, except below.

**Making the replay free in dual core** (each step measured on the Retroid, red alert room):
- First dual-core run (replay right after the XFB copy): 0.96 at 57 fps, but the CPU waited for the
  replay at the next token poll. Deferring the replay until the GPU thread idles made it worse (0.74):
  Dolphin's "sync on skip idle" made every CPU idle wait for the GPU thread's whole queue, replay
  included. With interpolation on, idle skipping now waits for the FIFO only.
- A timeline (`FrameInterpolation.timeline`) showed the rest: Skies submits its frame in the ~10 ms
  after the token, waits for draw-done, then runs ~17 ms of game logic with the GPU idle. A replay
  placed after the token sat in front of the next frame's commands, and the CPU waited for both.
- So the replay now runs on a **second EFB** (`FramebufferManager::SwapEFB`) **in slices** (96 KiB of
  stream each) whenever the GPU thread's FIFO is empty, with its own saved video state. The game's
  commands always go first. Its EFB/XFB copies go to private textures (never RAM or the cache), so a
  replay running during the next frame can't overwrite what that frame wrote. It is presented **one
  retrace later** (previous real, in-between, real), which gives it a retrace more; if it isn't done
  when due or when the next frame ends, the rest runs at once.
- The GPU thread's FIFO loop now reads up to 2 KiB per pass (it read 32 bytes, with a status update
  and atomics each time) and only runs its end-of-work steps (flush, peek cache) after work.

| Retroid, limiter on, interpolation on | speed | fps |
|---|---|---|
| single core, before (user's build) | red alert 0.72, world map 0.82, opening 0.79 | 42 / 49 / 46 |
| single core, adaptive | 0.98 / 1.01 / 1.00 | 29 / 30 / 30 |
| **dual core, sliced replay** (`skies-ws-interp-dualcore-2026-10-08m.apk`) | red alert 1.007, world map 1.005, first battle 1.003, ship field 1.005 | 59.8-59.9 |
| same, ws8 (`skies-ws8-interp-2026-10-09.apk`, 2026-10-09, 20 s each) | red alert 1.005, world map 1.008, first battle 1.003, ship field 1.005 | 59.8-59.9 |

Limiter off with the same build: red alert 1.28 (slowest second 1.235), world map 1.17 (1.137); dual core
without interpolation was 1.20 in the red alert room. Per frame there, the CPU now waits 1.1 ms for the
GPU (10.8 ms before the slices). On Windows (3x, LLVM + PGO, red alert, limiter off): dual core with
interpolation 2.11x, dual core without 2.08x, single core with 1.59x. In-between pictures checked by dump
(halfway between neighbours, same values as before the rework) and the presentation order by trace.

**Installed on the Retroid (2026-10-08):** `skies-ws-interp-dualcore-2026-10-08m.apk` (late 2026-10-08: `-08n.apk`, the same plus the state-load fix below), `CPUThread = True`
added to `files/GameSettings/GEAE8P.ini` (original in `files/Backup-2026-10-08/GEAE8P.ini.orig`, also
`build/android/bench/cfg-2026-10-08/`). `Dolphin.ini` unchanged (limiter on).

**Open:**
- **Fixed (late 2026-10-08): the state-01 load desync in dual core.** Loading `01-opening-cutscene.sav`
  into a running dual-core game hung at its first frame (3835) with "Unknown Opcode": 0xda over the
  title, 0x70 over state 02, so the GPU thread was decoding what was in RAM *before* the load. Cause:
  Dolphin loads states as a CPU-thread job with the GPU thread running again (`RunOnCPUThread` pauses,
  queues the job, unpauses). `VideoCommon_DoState` restores the command processor on the GPU thread,
  but RAM only comes later (`HW::DoState`, CPU thread), so the GPU thread went on reading the FIFO at the
  restored pointers from the old RAM. Only states saved with commands left in the FIFO hit it (01 is one);
  Windows' faster GPU thread mostly missed the window. Fix (`State.cpp`, in the interpolation patch):
  `State::DoState` holds the GPU thread (`Fifo::PauseAndLock`, which lets it finish the FIFO first) for
  the whole save or load in dual core. Checked on the Retroid (`skies-ws-interp-dualcore-2026-10-08n.apk`):
  01 loads over the title and over 02 at 59.9 fps / 1.00x, and 01, 02, 03, 04, world map, red alert, 01
  back to back in one session, pictures right, no alert. Windows: 01 -> 02 -> 01 in one session, fine.
  Dual-core saves had the same race (the GPU thread changing the FIFO registers mid-save) and are covered too.
- **FIFO overflow in dual core (user's play, 2026-10-08 17:35, `-08n` build):** "FIFO is overflowed by
  GatherPipe! CPU thread is too fast!" (`CommandProcessor::GatherPipeBursted`) in a palace/court scene
  after ~40 min of play, at 100% speed / 59.7 fps. The game stops writing at the high watermark (16 KiB
  before full) through the CP overflow interrupt (`GXOverflowHandler` suspends the writer), but the
  recomp takes interrupts only between dispatches, and one dispatch can run a whole function with its
  callees; with the GPU thread behind, the writes ran past the margin and overwrote unread commands.
  Fix (`Fifo::WaitForFifoSpace`, called per burst from `GatherPipeBursted`): when one more burst would
  overflow, the CPU thread waits until the GPU thread is back at the high watermark (2 s limit; not while
  the GPU waits on the CPU). It logs `FIFO full (… bytes): CPU thread waits for the GPU thread` (first 8
  times) to the COMMANDPROCESSOR log, which is off by default (the device's `Logger.ini` is empty), so in
  play the sign is only that the alert stays away. Installed `skies-ws-interp-dualcore-2026-10-08o.apk`; Windows/WSL runtimes rebuilt (previous
  Windows exe `moderngekko-run-1008-prefifospace.exe`). **Not yet confirmed at the spot** (no state there).
- **Black in-between pictures (user's recordings, Windows and Android, 2026-10-08 evening):** single frames
  with a black sky and black blocks while flying, and a black picture with only the HUD after closing the
  main menu. Reproduced on Windows by automation (world-map state 10, X to open the menu, B twice) with
  `RECOMP_FRAME_INTERPOLATION_DUMP`: always the first in-between after the menu, the real pictures fine.
  `RECOMP_FRAME_INTERPOLATION_T=1` (no blending) cured it, and the trace found the cause: a full-screen
  640x480 quad (backdrop/fade) at z = 100 in the first world frame and z = 0.001 in the next; the vertex
  jump test (more than half the value *plus* 50 units) let 99.999 through, and at z = 50 the quad covered
  the scene. Fix: a jump is more than half the value *or* more than 50 units, whichever is larger. A/B
  with the old exe (`moderngekko-run-1008-preefbstart.exe`): black at frame 113 before, none after.
  Also added, for correctness (none was the cause in the repro): the replay starts from the video state
  its frame started with (an EFB snapshot too, removed 10-09: it hung state loads) (the game writes only changed
  registers), and reads the vertex array data its draws read by index, copied when recorded (~1,900 of
  ~1,950 world-map draws index their arrays; ~57 KB per frame); Vulkan's `CopyRectangleFromTexture` now
  copies depth too. The mid-flight black sky (run 1, frame 346, ~20 frames before a menu opened) wasn't
  reproduced on a long flight with either build: probably the same quad, unconfirmed. Evidence pictures:
  `build/interp-black-2026-10-08/`. APK `skies-ws-interp-dualcore-2026-10-08q.apk` built, not installed.
- **Stray bands in in-between pictures while steering (user, Android and Windows, 2026-10-08 night):**
  single 16 ms frames with a translucent band or smear (bottom right over the cloud sea, behind the
  ship), every second or so, worst when steering left and right. Found in the recording only with a
  fine-grid neighbour test (`interp_vs_real`/outlier scripts, 16x9 cells); a 30 fps capture hides them.
  Cause: matrix loads were paired between frames by occurrence within their kind (address, count, next
  draw's key); when the game culls one of many alike objects (cloud strips while turning) every later
  object's matrix was blended with its neighbour's (traced: translations -124.8 vs +111.7, accepted by
  the 200-unit translation slack). Fix: loads of a kind are aligned like draws (`Align`, the dynamic
  programming that pairs draws, now shared) by the L1 distance of their matrices; an unpaired load
  snaps. Savestate at the user's spot: `build/savestates/12-streaks.sav`. A/B there (steer left/right,
  every picture dumped): 17 of 417 in-between pictures with stray content before
  (`moderngekko-run-1008-prealign.exe`), 0 after. APK `skies-ws-interp-dualcore-2026-10-08r.apk`
  installed; the user: "definitely a lot better".
- **Battle transition in-betweens (2026-10-09):** the spinning card came out torn into offset strips in
  the in-between pictures. Three causes, each A/B'd with dumps: vertices snapped or blended one by one
  (some corners of a strip jumped); then whole draws, but strips of one card snapped while others blended;
  then the alignment paired strips with neighbours (motion faster than their spacing). Now: when one draw
  jumps, every draw with the same texture snaps; kinds with equal counts pair in order unless the alignment
  costs less than half as much (scrolling clouds still align). Clean in both transition variants; the
  steering spot still 0 stray, the menu still no black frame.
- **Hang after state loads (found 2026-10-09, fixed):** the EFB start snapshot (added 10-08 night) hung the
  game right after loading `12-streaks.sav` in 2 of 3 loads (state running, 0 fps); bisected with switches
  to the snapshot (start state and vertex arrays innocent). Removed, with its Vulkan depth-copy change; the
  spare EFB starts as the last replay left it, as before. 6 of 6 loads fine. The `-08q`/`-08r` APKs have it. On the Retroid with ws8: 5 of 5 loads fine, no stray
  bands steering there, menu close is a plain fade (no lone black frame).
- **Cracks in the cliff while turning (user's recording, Retroid, 2026-10-09 evening, ws8):** flying along a
  floating island's cliff, a thin sky-blue seam opened along cliff polygon edges in every other picture (the
  in-betweens); recording `build/android/recordings-2026-10-09/`, state saved on the device at the spot
  `build/savestates/14-cliff-cracks.sav`. On Windows (steer left/right from the state, every picture dumped)
  the in-betweens tore whole blocks of rock out of place. Trace: almost every frame snapped some of the
  cliff's texture groups. The jump test looked at each coordinate alone: the cliff runs far off to the side
  of the camera (x = -1790), where its view-space z sits near zero, and turning moved z 99.6 -> 43.4, "more
  than half the value and more than 50 units", although the vertex moved 3% of its distance. One such
  vertex snapped its texture's whole group to the new frame while the cliff's other textures moved halfway.
  Fix (`VertexJumps`): the 50-unit floor grows to a tenth of the vertex's distance from the camera (a turn
  of up to ~6 degrees per frame no longer counts; the menu's z 100 -> 0.001 quad still does). A/B, same
  input: frames with a snapping group 392 -> 13 (the rest are real teleports, 370 units in y); worst
  in-between 23,101 -> 2,283 outlier pixels (texture speckle of normal motion, no seams). Unchanged:
  12-streaks steering (0 stray), menu close after X B B (no black picture), both battle transitions
  (identical stray lists); one battle-start in-between lost a dark smear. The trace now names draws
  without a partner, snapping groups and the first jumping vertex. The recording's other two oddities are
  the game's own: the diagonal white streak and the fog wall with a hard vertical edge (cloud quads) show
  in the original DOL at 4:3 without interpolation. APK `skies-ws8-interp-2026-10-09b.apk` (same module
  and DOL as ws8, runtime only), installed on the Retroid and checked there: no seams at the cliff, single-frame
  outlier pixels per frame median 205 -> 25, none over 1,000 (35 before), 59.7-59.9 fps.
- **Green bands at the bottom of the Valuan ladder (Retroid, 2026-10-10): fixed. The cloud-sea texture
  garbage on the same ladder: NOT fixed (see the end of this entry).** The pictures: single in-between frames where the
  cloud sea turned dark, gold or red, a pale rectangle over the cannons, a cloud billboard drawn white or
  black (`build/android/recordings-2026-10-10/`, state `build/savestates/15-ladder.sav`, hold down), and at
  the balcony three full-width bands of green dots at rows 0, 208 and 416 (sometimes the picture shifted
  instead). Only with interpolation on, only in-betweens, never on Windows at 1x or 3x.
  - The way there (half a day; the dead ends are worth knowing): the bands' rows are the first rows of the
    Adreno's three 208-row tiles of a 640x480 render pass, so a GPU-side race was the first reading. Vulkan
    synchronization and core validation on the device found nothing; a semaphore chain between submissions,
    full memory barriers before or after the replay's copies, a layout barrier at each EFB swap, transfer
    blits instead of copy passes, storage usage (no UBWC), the replay on the game's own EFB, whole-frame
    replays, holding the replay's copies for three frames: no change. Painting the replay's EFB magenta
    before each replay and the grab textures yellow after their copy showed the bands drawn over the paint,
    i.e. the draws making them don't read what the copy wrote. A fence wait before each replay copy
    (`WaitForGPUIdle`) made them vanish at 70-83% speed; a bare submit made them worse. Skipping ranges of
    the replay's draws (`FrameInterpolation.skip`) narrowed it to draws 3011-3012 of the frame: two
    full-screen quads sampling the second screen grab (`003a84e0`, an I8 intensity EFB copy made before
    draw 3009), i.e. the game copies the screen and draws it back two draws later.
  - The cause: the game's copies go to RAM too (`EFBToTextureEnable = False` in the game ini), so each is
    the VRAM copy pass *and* the encode pass (a render pass reading the EFB, then an image-to-buffer
    transfer). The replay's copies went to VRAM only. On this driver, without the encode pass behind it, a
    copy sampled right after shows rows it hadn't finished, barriers or not. Fix: the replay's copies run
    the same encode pass and drop the result (never RAM); `DriverDetails::BUG_EFB_COPY_NEEDS_READBACK`,
    Qualcomm Vulkan. Final build (`skies-ws9-encode-2026-10-10.apk`, sha1 75cac5b8), three 15 s ladder runs: 0, 0, 0
    green (7-44 before), single-frame outliers 1, 0, 2 (1-18 before), speed 99-101% on the overlay.
  - Also in: textures the game preloads into TMEM are recorded and re-bound like the others (the replay
    used to re-read TMEM, which the next frame had refilled by then; right on its own, not the cause), and
    `FramebufferManager::SwapEFB` ends the outgoing EFB's render pass with a layout change (a tiled GPU
    loads the next pass's tiles from memory; also right on its own). Both A/B'd on Windows: ladder and menu
    in-betweens unchanged.
  - Device debug files (user dir): `FrameInterpolation.trace` (trace to logcat, tag FrameInterpolation),
    `FrameInterpolation.dump` holding "first count" (pictures to `InterpDump/`), `FrameInterpolation.slice`
    holding the slice size in bytes, `FrameInterpolation.nodefer`, `FrameInterpolation.skip` holding
    "lo hi" (the replay leaves draws lo..hi-1 out: bisect a wrong picture; 3700 draws a frame here).
    Vulkan validation on the device: push `libVkLayer_khronos_validation.so` (Khronos android-binaries)
    into the app's data dir with `run-as`, `settings put global enable_gpu_debug_layers 1`,
    `gpu_debug_app`, `gpu_debug_layers VK_LAYER_KHRONOS_validation`, `setprop
    debug.vulkan.khronos_validation.validate_sync true`; 0.33x speed, tag VALIDATION in logcat.
  - **Cloud-sea garbage (user's play on the encode build, `build/android/recordings-2026-10-10/user-ladder-play.mp4`):
    fixed late 2026-10-10 (APK `skies-ws9-notmemload-2026-10-10.apk`).** The picture: the cloud sea below
    the ladder keeps its shape but is drawn with a dark olive-and-black texture, the same look every time,
    for one game frame: frames 125-126, 153, 206-207, 314-315, 996-997, 1021-1022, 1237, 1376-1377 of 1397.
    `tools/ladder-check/cloudfind.py` scores it (the cloud-sea region's brightness, 600x200 at 0,880 of
    1080p, frames darker than the video's median by 25) and finds exactly those eight events; over every
    ladder recording of the day it gave 0-5 events per 15 s run with the replay on (encode 0/1/4, tmemstate
    5/3/3, copytrace 2/3), **0/0/0 with `FrameInterpolation.noreplay`**, 0 without interpolation, and 0 on
    Windows even with 2 KiB slices.
    - What it was: a **real** picture is wrong, and the in-between replayed from its recording with it
      (shown by `check-ladder-skip-3500-6000-1.mp4`, where the replay left the HUD out, so in-betweens are
      the frames without the minimap: frame 635, an in-between, and 636, the real one, both have it).
      The replay's recorded stream carries the game's TMEM loads (`BPMEM_LOADTLUT1` palette loads,
      `BPMEM_PRELOAD_MODE` preloads: the cloud textures are preloaded), and a slice replayed them,
      copying what RAM holds *now* over the game's TMEM data (`s_tex_mem`). On the Retroid the replay
      takes ~10 ms of GPU-thread time spread over the FIFO's idle gaps, so slices fall inside the game's
      own frame, between its load and its bind; the bind then hashes the replaced bytes, makes a new
      entry from them, and the draw shows another texture through the clouds' mapping. On Windows the
      whole replay fits the idle gap after the frame, so no slice ever lands there.
    - Fix: TLUT loads and TMEM preloads are skipped while replaying (`BPStructs.cpp`, with the token and
      bounding-box writes). The replay never needs them: it binds the cache entries its frame's draws got
      (`FindRecordedTexture`), preloaded ones included.
    - Also in the tree from the hunt, each right on its own but not the cause: the TMEM unit state goes
      with the replay's saved video state and the cache's bound textures are put back after a slice
      instead of `TMEM::InvalidateAll()` (tested alone: 5/3/3, no change); debug switches
      `FrameInterpolation.copytrace` (the game's 640-wide copies: copy / flush / prune with hashes; showed
      the grabs are never pruned, their pending RAM writes are always tossed by the XFB copy, so the
      "hash mismatch -> RAM decode" theory was wrong), `.paintgrab` (the game's grabs yellow after the
      copy: showed the grab is drawn back over the whole screen, a bloom, not just the sea) and
      `.paintefb` (the replay's EFB magenta after its last slice).
    - Checked on the Retroid: six 15 s ladder runs (three on the test build, three on the final APK),
      0/0/0 and 0/0/0 cloud-sea events, 0 single-frame outliers, 0 green, speed 99-101% on the overlay.
      The user played the ladder on the final APK and called it resolved. Windows regression at 1x (`build\user-bt`): ladder 0 bad in-betweens of 519 at the default and at
      2 KiB slices, menu 0 of 295, 0 dark pictures, no panics (unchanged).
- **Input only with focus (Windows, 2026-10-10, user request):** the user's keys reached background test
  windows (menus opened mid-test). The Win32 window now tracks focus, so Dolphin's input gate works:
  `[Input] BackgroundInput = False` (the user dirs' setting) ignores pads and keyboard while unfocused; `True`
  is the toggle. Automation input still applies (input overrider). Previous exe `moderngekko-run-1010-prefocus.exe`.
- The black dialogue pictures weren't reproduced: state 01's dialogue never showed them (Windows, or the
  Retroid with the old build). Suspected cause: the replay's EFB copies to RAM (Skies sets
  `EFBToTextureEnable = False`), which the rework took out of RAM entirely. Needs a by-eye check at
  "You coward!" or Fina's cell.
- Deck battles with heavy effects (the 46% ring attack) have no savestate yet.
- **Desktop plays dual core too (late 2026-10-08):** `build\user-ws` (what `tools\play-ws.bat` uses) now
  has `GameSettings/GEAE8P.ini` with the idle skip and `CPUThread = True`. Checked limiter off in the red
  alert state with that setup (16:9, 1920x1080): dual core 2.09x / 124 fps, the same with `CPUThread = False`
  1.59x / 94 fps.

### 60 fps (earlier notes, 2026-10-06)

Full speed (1.00×) is the game's own 30 fps; headroom above it is spent idling by the frame limiter, so
speed work never raises the frame rate. Two routes, neither started:
- **Game-side 60 fps patch.** If the game logic is fixed-step, it runs twice as often, which needs ~2.0×
  headroom in every scene. Android has ~1.02–1.05× and the fastest desktop module (Windows LLVM) 1.4–1.6×,
  so CPU work can't get there.
- **Renderer interpolation (RT64-style).** The game stays at 30 fps and the renderer draws in-between
  frames from interpolated GX/Ninja matrices (*Hook points*). It costs GPU time, not emulated-CPU time, so
  it's the realistic route, Android included. Dolphin has nothing like it: substantial new renderer work.

First step if resumed (cheap, no device): find in the decomp whether the frame loop is fixed-step or
delta-time, which decides between the two.

### Aurora renderer (experimental, 2026-10-21/22)

Aurora is GXRuntime's own GX renderer (WebGPU through Dawn), the one Dusklight/Metaforce draw with.
It runs as a Dolphin video backend (`--graphics Aurora` on the desktop, `[Core] GFXBackend = Aurora`
or Settings → Graphics → Renderer → "Aurora (experimental)" in a build that has it): VideoCommon keeps
running as with the Null backend (timing, PE tokens, EFB bookkeeping, savestates), every decoded GP
command is forwarded to Aurora, which draws into its own window (desktop, SDL) or the app's Surface
(Android, a no-SDL build of the fork).

Status (2026-10-22, session 6): the picture matches Dolphin on both Retroids, Windows and WSL
(the red/cyan fringe was the fork taking the XF viewport only from a six-register load, so the
game's origin-only write and savestate re-feeds were ignored, two pixels off; fork commit 0024
decodes it per register). The 60 fps mode works under Aurora: the Frame Interpolator's replay runs
in a second Aurora context (its own GX state on a spare EFB, entered and left per replay slice
through hooks in `FrameInterpolator`), the replayed draws get the interpolator's vertex-array
copies, and the real and in-between pictures are kept and presented on the VI retrace; the
context switches cut the live frame into render passes, which Aurora used to skip when they had no
resolve target (a black or red-less picture once the replay ran, fixed in 0024 and 0025). Speed came from
draw count (indexed vertex attributes dereferenced on the CPU so strips merge: 1960 to 537 draws in
the ship interior) and a once-per-frame texture hash. Both Retroids run the capped 60 fps mode at
full speed with the same on-screen cadence as Dolphin's Vulkan backend (16.66-16.67 ms every frame,
SurfaceFlinger); Windows at full speed. The timing log (`MODERNGEKKO_AURORA_LOG=1`) times only the
drains: a clock read per GP command is a syscall on the Pocket 5's kernel (the game at 0.55x with
the log on, which first read as "the Pocket 5 is slow"). Presentation: the backend gives Aurora's
surface size to VideoCommon's presenter and Aurora presents into the presenter's target rectangle,
so the Picture option applies (Match screen included), and the frame buffer keeps the GX 4:3 shape
(640x480 times the internal resolution) on any screen. Lifecycle on the Pocket 5 with 60 fps on:
Home and back, the in-game menu, repeated state loads and a second state keep full speed. The
backend is `patches/moderngekko-aurora.patch` + `patches/recompcore-aurora.patch` on the local branch
`aurora-backend` (never pushed, rebased or merged).
The in-game menu and the OSD messages (Dear ImGui through `OnScreenUI`) draw over Aurora's picture: the Null gfx reports itself presentable, `OnScreenUI` hands the draw data to the backend, the fork's present pass draws it (fork 0026). Open: HD texture packs (Aurora's own replacement format), coverage (battles, menus, EU/JP),
macOS, a Linux GPU (WSL's llvmpipe tints this scene).
Not built by default: `-DMODERNGEKKO_ENABLE_AURORA=ON` on the desktop, `AURORA=1
tools/android-ws-build.sh` on Android. Runtime knobs (environment, or `aurora.env` in the app's
user folder on Android): `MODERNGEKKO_AURORA_INTERP=0` (replays skipped, the old 30 fps),
`MODERNGEKKO_AURORA_VSYNC=1` (Fifo presents), `MODERNGEKKO_AURORA_EFB_SCALE=N`,
`MODERNGEKKO_AURORA_LOG=1` (per-600-frame timing, kept/shown pictures, present-interval percentiles),
`RECOMP_PRESENT_PACING=1` or a `PresentPacing.on` file (present intervals for any backend),
`AURORA_GPU_PROF=N` (GPU ms per frame by pass every N frames, fork 0031), `AURORA_LOGIC_OP_CONST=0` /
`AURORA_CLEAR_AT_FRAME_START=0` / `AURORA_LOGIC_OP_BINARY=0` / `AURORA_COPY_R8=0` (turn off forks 0032 /
0033 / 0034 / 0035: logic ops with a constant source drawn with a write mask instead of an EFB snapshot, the
display copy's clear as the first pass's load-op clear, OR/AND onto EFB channels known to hold only 0x00/0xFF
drawn with max/min blending, one-value EFB copies rendered in R8 and sampled swizzled; all exact, measured in the standalone build, `HANDOFF-emulator-free.md`). Why
bother: owning the renderer, so widescreen, HD textures and lighting are done in one place.
Everything, with numbers, in [handoffs/HANDOFF-aurora.md](handoffs/HANDOFF-aurora.md) (Android, the
60 fps design, the fringe, the measurements) and the research tree's `~/projects/skies-aurora/HANDOFF.md`
(desktop, the fork, capture and compare tools).

## Status (2026-10-05, Linux/WSL2 + WSLg, GCC 15; C and LLVM 20 backends)

- `make tools`: builds cleanly.
- `make recompile`: ~6 minutes on 12 cores, peak ~650 MB RAM. DolRecomp warns that the DOL may
  patch executable memory and registers 103 self-modifying-code ranges to verify.
- **Plays.** Boot → SEGA / Overworks logos → title (New Game / Continue) → new-game prompts →
  opening cutscene on the Valuan ship → first battle (Attack via A) → Vyse walking around the ship
  under stick control. `fallback=0` (no interpreter fallback) and no SMC failures throughout.
- **Speed:** full speed (1.00×) in the standard test state with the LLVM state-in-memory module,
  idle skipping and 1× internal resolution; 0.565× with the default C module at 3×. See *Performance*.
- **Native Windows build: full speed at 3×** (1.01×, 1920×1580) with a clang-built C module on the RTX
  5080. An MSVC-built module runs at half speed. See *Native Windows build*.
- Not yet checked: audio by ear, memory-card saving. (The keyboard was pressed by hand on WSL and
  Windows on 2026-10-17, *Controller and keyboard*.)

## Rendering on WSL

WSL has no `/dev/dri`, so Mesa falls back to llvmpipe (software) unless told otherwise. Measured
from one savestate in the opening cutscene:

| Renderer | How | Result |
|---|---|---|
| Vulkan / llvmpipe | default | **Correct picture.** ~0.58–0.75 speed, ~11 llvmpipe threads at ~58%, ~4.3 GB RSS. Use this. |
| Vulkan / dzn (Mesa on D3D12, RTX 5080) | `VK_DRIVER_FILES=~/.local/dzn/icd.d/dzn_icd.json` | **Broken picture**: blocky clouds, unreadable text. ~0.66–0.75 speed. Segfaults (exit 139) during teardown, after the runtime's clean shutdown line. Don't use. |
| OpenGL / d3d12 (RTX 5080) | EGL-enabled runtime (`-DMODERNGEKKO_ENABLE_EGL=ON`, built in `lib/ModernGekko/build-egl`) + `--graphics OGL` + `GALLIUM_DRIVER=d3d12 MESA_D3D12_DEFAULT_ADAPTER_NAME=NVIDIA` | **Broken picture, worse than dzn**: most geometry, the background and the dialogue box don't draw. EGL does pick the RTX 5080 (the `DRI3 error` warnings are harmless). Segfaults on shutdown. Don't use. |

dzn's speed gain was small and its picture wrong. When checking a renderer, compare it against
llvmpipe on the same savestate, text included, before trusting any speed figure.

## Performance

`resolution=1920x1080` in `config.ini` renders at 1920×1580 (screenshot size), which is 3× the
640×528 EFB. Earlier notes called it "2×".

**Full speed is reachable** in the standard test state (the opening cutscene): **1.00×** with the
LLVM backend + state-in-memory + idle skipping, at 1× internal resolution. Measured 2026-10-05 from
`01-opening-cutscene.sav`, llvmpipe, speed averaged over 30 s, interleaved runs:

| Setup | 3× res (`1920x1080`, renders 1920×1580) | 1× res (`640x528`) |
|---|---|---|
| C backend, gcc `-O2` (starting point) | 0.565 | — |
| + idle skip, no mod hook | 0.639 | 0.80 |
| LLVM backend | 0.575 | — |
| LLVM + `--state-in-memory` | 0.645 | — |
| LLVM + state-in-memory + idle skip, no mod hook | **0.658** | **1.00** |

At 3×, the limit is llvmpipe. The CPU-GPU thread drops from 99% to ~77% and waits on 8+ llvmpipe
threads at ~65%, sharing 12 vCPUs. That's why the internal resolution matters more than anything else.

### Recipe

1. Build the tools with LLVM 20 (`llvm-20-dev` from apt) and apply the [local patches](../patches/README.md):
   ```sh
   cmake -S lib/ModernGekko -B lib/ModernGekko/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
     -DDOLRECOMP_ENABLE_LLVM=ON -DLLVM_DIR=/usr/lib/llvm-20/lib/cmake/llvm
   cmake --build lib/ModernGekko/build --target moderngekko-port moderngekko-run
   ```
2. Build the module (~8 min, separate output so the C module stays):
   ```sh
   lib/ModernGekko/build/moderngekko-port build extracted/SkiesOfArcadiaLegends \
     --backend llvm --state-in-memory --output build/modules-llvm-sim
   ```
   The port's cache key doesn't cover GXRuntime source edits. After changing GXRuntime, rebuild
   `<artifact>/module-build` with `cmake --build` and copy its `.so` over the artifact's.
3. Idle skipping: `build/user/GameSettings/GEAE8P.ini` holds `[Core] StaticRecompIdlePC = 0x80237BA8`.
   That's the SDK scheduler's spin in `SelectThread` (`lwz r0, RunQueueBits` / `cmplwi` / `beq`),
   which was 7.75% of the thread before.
4. For full speed on WSL set `resolution=640x528` in `build/user/config.ini` (1× EFB; on Windows 3× is
   fine, see *Native Windows build*), then run:
   ```sh
   MODULE=$(ls build/modules-llvm-sim/GEAE8P/*/gGEAE8P_recomp.so) tools/play.sh
   ```
   (2026-10-05 recipe. The current module is LLVM + PGO from `tools/pgo-wsl.sh build/modules-llvm-pgo-gp`:
   `MODULE=$(cat build/modules-llvm-pgo-gp/GEAE8P/active-module.txt)`. `modules-llvm-sim` predates the
   gather-pipe patches and is refused by the current runtime.)

### What didn't help (or barely)

- clang `-O3` + ThinLTO on the C backend: ~+4%. Upstream measured `-O3`/ThinLTO as neutral.
- Early-out in `ModManager::Dispatch` with no mods: ~+2%. Superseded by not installing `host_call`.
- Dual-core (`CPUThread = True`): hung on the first frame after a savestate load.
- GPU renderers under WSL: both break the picture (see *Rendering on WSL*).

### Profile, LLVM + state-in-memory (3×, before idle skip / hook removal)

The hottest guest code was `SelectThread` (idle spin, now skipped), unnamed Ninja functions around
`0x802A2200`/`0x802A4A00`/`0x802A6000`, `PSMTX*` (paired-single matrix math), and `GXSetProjection`/
`GXLoad*MtxImm`. Runtime side: GPU FIFO writes through `HookExternalWrite` → `GPFifo::Write32`
(~3.7%), `OnICacheInvalidate` (~1.9%).

Upstream context: ModernGekko `8f7a642`/`ecd3188` show CPU-limited Mario Kart: Double Dash!! scenes at
0.50–0.61× on a 5900X, and DolRecomp's LLVM work (`8993041`, `18d0add`, `c876e2b`) targets a newer
module ABI than our pin. PGO (`moderngekko-port pgo-run`) is untried; on the LLVM backend it needs
`clang-20` to match.

### CPUs without FMA3 (issue #13, 2026-10-22)

Kaito0 (#13): 5-10 fps on an Ivy Bridge CPU with a GTX 1050 Ti, where Dolphin holds 30. The x86-64
modules are built for the generic target, which has no fused multiply-add instruction, so every guest
`fmadd` / `fmadds` / `ps_madd` family instruction became a call to the C runtime's `fma()` (the
generated code's `llvm.experimental.constrained.fma`, and `ppc_fma` in the CPU runtime): about 13
million calls per game second in the opening, 6 million in the first battle. The C runtime uses the
FMA3 instruction where the CPU has one (Haswell, 2013, and later; AMD Piledriver and later) and a
software routine where it doesn't: UCRT's took 26.5 ns a call against 2.2 ns on the i7-12700K
(`_set_FMA3_enable(0)`), glibc's is similar. Dolphin's JIT avoids it by a separate multiply and add on
such CPUs (`Config::SESSION_USE_FMA`, Jit64 `fmaddXX`), which rounds differently.

Fix (`recompcore-module-fma.patch`, `module-template/host_fma.c`): the module defines `fma()` itself, so
neither the generated code nor the runtime reaches the C runtime's. With FMA3 it is the instruction.
Without, a call whose operands each have at most 26 significant bits (the low 27 stored bits clear),
are finite, and whose product's exponent is well inside the normal range, has an exact product in a
double, so `a * b + c` rounds once like the fused operation: same bits, rounding mode, flags, and
denormals-are-zero / flush-to-zero behaviour. That is 94% of the game's calls (single-precision
values, the 25-bit `ps_madd` multiplier); the rest still go to the C runtime's `fma` (`ucrtbase.dll`'s
by `GetProcAddress`, glibc's by `dlsym(RTLD_DEFAULT)`). A NaN result may name either NaN input, as the
C runtime's may; `ppc_fma` and DolRecomp's `preferPairedFMANaN` replace it with the PowerPC's choice.
No code generation change, so the PGO profiles and the codegen cache stay valid. Empty on arm64
(Android, macOS: the instruction is always there and inlined). `MODERNGEKKO_NO_FMA3=1` takes the
no-FMA3 path on any CPU, for testing.

Checks:

- `tools/fma-exact-test.c`: 80 million cases on the no-FMA3 path and 24 million on the FMA3 one
  against the instruction, all four rounding modes, DAZ/FTZ on and off: no difference in result or
  flags (host_fma.c built with GCC and with clang).
- WSL (ws32 module and game, i7-12700K, the calls that reach the C runtime slowed by 25 ns to stand in
  for a CPU without FMA3): lookout scene 0.837 before, 1.569 after (1.569 with FMA3 before); Pirate
  Isle 0.721 before, 1.322 after (1.323). With FMA3 the Linux module is 7-9% faster than before (no
  call through glibc's `fma` PLT and resolver): 1.677 / 1.438.
- Windows (v0.82 runtime, ws34 USA module relinked from the same objects, both scenes): with FMA3
  2.483 / 2.290 against 2.462 / 2.279; the no-FMA3 path forced, 2.398 / 2.210 (its exactness test and
  the 6% left to the C runtime, which on a real CPU without FMA3 still pays the software routine, 6% of
  the old fma cost). `fallback=0` in every run; the DLL imports `fmaf` (never called) but not `fma`.
- Not run: a real CPU without FMA3. The reporter's speed after the fix depends on the rest of their
  CPU and GPU; the WSL figures say the fma cost is gone, not that an Ivy Bridge reaches full speed.

## Native Windows build

Two separate limits showed up under WSL:

- **Rendering** (WSL only, now confirmed): WSL has no `/dev/dri`, so the only correct renderer is
  llvmpipe on the CPU, which caps 3× at ~0.66×. On Windows, the RTX 5080 holds 3× at full speed
  with the GPU nearly idle.
- **The game thread** (every OS): recompiled code plus Dolphin's GPU command processing run on one
  thread, because Skies is forced single-core. Single-core CPU speed and the module's code quality
  decide this. Heavier scenes (big battles, the world map) are unmeasured.

### The game window: fullscreen and display scaling (2026-10-17, after 0.10.0-beta)

`patches/recompcore-win32-fullscreen.patch` (`DolphinNoGUI/PlatformWin32.cpp`, commit `b9f0157`),
from players at 3840x2160 on 0.10.0-beta:
- **Fullscreen at start.** Upstream's `Init` had a TODO where `[Display] Fullscreen` should apply, so
  the window always opened windowed until Alt+Enter. It now goes fullscreen before the video backend
  makes its swap chain.
- **No border.** The window is made with `WS_EX_CLIENTEDGE`; fullscreen removed only the frame styles,
  so the client edge stayed as a light 3-pixel frame (client 3834x2154). Fullscreen now drops the edge
  styles and restores them when windowed; the class brush is black, not the system window colour.
- **Display scaling.** The runner wasn't DPI aware: at 150% Windows rendered a 3840x2160 monitor as
  2560x1440 and stretched the window, so the picture was soft at any internal resolution. It is now
  per-monitor DPI aware (`SetProcessDpiAwarenessContext` PMv2 in `Init`), scales the configured window
  size (96-DPI units) by the window's DPI, follows `WM_DPICHANGED` while windowed (untested: one
  monitor) and sets `render_surface_scale` to DPI / 96 so on-screen messages keep their size. Checked
  against the 0.10.0 package at 150%: window DPI 144 instead of 96, sharp menu text at the same size,
  the same windowed size on screen.
- **Linux has none of this.** `PlatformX11` already applied Fullscreen at start (upstream did that one),
  and fullscreen is a `_NET_WM_STATE_FULLSCREEN` request (`UICommon/X11Utils.cpp`): the window manager
  sizes the window, and X11 has no client-edge style to leave behind. Seen only on WSLg, not on a Linux
  desktop or a Steam Deck.

### Status (2026-10-05): full speed at 3× with a clang-built C module

Measured with `tools/bench-win.sh` (the standard-state protocol), three interleaved rounds:

| Module (C backend, idle skip, no mod hook) | 1× (`640x528`) | 3× (`1920x1080`) |
|---|---|---|
| MSVC 14.50 (`cl /O2 /fp:strict`) | 0.505 / 0.506 / 0.504 | — |
| clang 20.1.8 (`-O2 -ffp-contract=off`, ThinLTO) | 1.010 / 1.012 / 1.009 | **1.011 / 1.012 / 1.011** |
| *WSL for reference:* gcc 15 `-O2`, llvmpipe | 0.80 | 0.639 |

- **Use clang for the module on Windows.** The MSVC module is exactly half as fast. The template's
  `--toolchain auto` picks `cl` when the tools were built with MSVC, so it has to be overridden.
  The picture is identical. Why MSVC is so much slower isn't settled. A likely candidate is the template's
  `/fp:strict` for MSVC (clang and gcc only get `-ffp-contract=off`), which blocks a lot of
  optimization in float-heavy code. Untested; worth reporting upstream.
- **1.01× is the frame limiter.** Neither number shows how much headroom is left above full speed.
- **The GPU check, done before the clang test:** it renders on the RTX 5080, not the Intel UHD 770
  iGPU. Its 3D-engine work and dedicated memory are on the NVIDIA adapter, at ~1–3% GPU use while one
  thread sat at 97%. E-cores were ruled out too: pinned to the P-cores (CPUs 0–15) the MSVC module
  ran at 0.50×, and on the E-cores (16–19) at 0.24×.
- **Boots from the standard state** made on WSL. The picture is correct at 1× and 3×, dialogue
  text included. The user checked the 3× screenshot and approved it (2026-10-05). Shutdown is clean (`fallback=0`, `smc_failed=0`).
- On Windows the game sees all 20 logical processors (WSL: 12, from `.wslconfig`).

### Building on Windows

The Makefile is Unix-only, so `tools/build-win.bat` runs the same CMake steps and sets up the VS
environment itself. Needs: VS Build Tools 18 with the C++ workload (MSVC 14.50, Windows SDK
10.0.26100.0, bundled CMake + Ninja) for the tools, and LLVM's release tarball for the module.
No admin rights are needed.

1. Get the source onto a Windows path (not `\\wsl$`, which is slow and brittle for builds): clone
   with submodules and apply [`patches/`](../patches/README.md), or copy a patched WSL tree without
   `.git` and the `build/` dirs (Dolphin's CMake doesn't need Git). Copying the tree plus the disc
   over `/mnt/c` takes ~12 min.
2. Put the extracted disc (`sys/` + `files/`) at `extracted\SkiesOfArcadiaLegends`.
3. Unpack `clang+llvm-20.1.8-x86_64-pc-windows-msvc.tar.xz` (LLVM GitHub release, 940 MB, matches
   WSL's LLVM 20) with Windows `tar.exe -xf` into `C:\dev\`, or set `LLVM_ROOT`. It also has
   `lib\cmake\llvm` for a future LLVM-backend build.
4. `tools\build-win.bat configure`, then `build` (~15 min), then `module` (clang, ~10 min with ThinLTO,
   into `build\modules-clang`). `module-msvc` builds the slow MSVC module into `build\modules`. They work
   from WSL too, e.g. `cmd.exe /c "C:\dev\SkiesRecomp\tools\build-win.bat module"`. (vcvars prints
   a harmless "'vswhere.exe' is not recognized".)
5. Make `build\user` from the WSL one: `config.ini`, `GameSettings/GEAE8P.ini` (idle skip),
   `Config/GFX.ini` and `Config/Dolphin.ini` with `[DSP] Backend = Cubeb` instead of `Pulse`. No
   controller profile is needed: the game adds the keyboard layout (DirectInput names:
   `DInput/0/Keyboard Mouse`, `SPACE`, `LSHIFT`, `RETURN`) on the first start (*Controller and
   keyboard*); [`config/GCPadNew.keyboard.windows.ini`](../config/GCPadNew.keyboard.windows.ini) as
   `Config/GCPadNew.ini` still gives Dolphin's old layout.
6. `tools\run-win.bat build\run.log --load-state build\savestates\01-opening-cutscene.sav` runs the
   clang module (set `MODULE` for another) with the automation directory on. From WSL,
   `tools/drive.py` drives it (run it in `/mnt/c/dev/SkiesRecomp` with `AUTO=build/auto`; it
   translates `/mnt/c/...` screenshot and savestate paths to `C:\...`), and
   `tools/bench-win.sh NAME MODULE` runs one measurement.

The `moderngekko-run` placement rule above applies here too: run `lib\ModernGekko\build\moderngekko-run.exe`
in place, next to its `Sys\`. From WSL, set variables for cmd as `set VAR=value&& ...`. A quoted
`set "VAR=..."` reaches cmd as `\"VAR` and silently does nothing.

### Open questions

- ~~Headroom~~: measured 2026-10-06 (*Desktop headroom*): clang + PGO worst second 1.27× (1×) / 1.29× (3×)
  with the gather-pipe patches. Heavier scenes (big battles, world map) are still unmeasured.
- Whether MSVC's gap is `/fp:strict` (try `/fp:precise` in the module template).
- LLVM backend on Windows: done by cross-generating COFF objects on WSL (`tools/module-llvm-win.sh`). The exit
  crash is fixed (`dolrecomp-win64-sjlj-frame.patch`), and `build\modules-llvm-pgo-fix` (LLVM + WSL-trained
  PGO) is the fastest Windows module, worst second 2.04× (*Desktop headroom*). Windows can't train its own
  LLVM profile (its tools are built without LLVM); the WSL profile matches (same DOL and patches).
- Route B, cross-compiling from WSL with `clang-cl` like HybridHeavenRecomp: no longer needed.
- How the GPU was measured, for next time: `Get-Counter "\\GPU Engine(pid_<pid>_*)\\Utilization Percentage"`
  and `"\\GPU Process Memory(pid_<pid>_*)\\Dedicated Usage"` per adapter LUID, per-thread
  `TotalProcessorTime` deltas from `Get-Process`, and `ProcessorAffinity` for pinning.

## Android

### Status (2026-10-05): 0.89–0.98× in gameplay on the Retroid Pocket 5

*Current state (late 2026-10-06): limiter off 1.05 / 1.57 / 1.20 / 1.04, worst second 1.020, a stable 30 fps;
see *Gather-pipe stores* below. This section is the 2026-10-05 history, measured with the limiter on.*

Skies runs natively in Dolphin's own Android app (vendored, plus
[`patches/recompcore-android.patch`](../patches/recompcore-android.patch)) with the arm64 module
inside the APK. Logcat shows `StaticRecomp SC | Vulkan | HLE | Skies of Arcadia: Legends (GEAE8P)`.
The module stays mapped, so it was accepted (a rejected module is unloaded and runs on the
interpreter). Picture correct in all states checked, text included.

Standard protocol (`tools/bench-android.sh`: fresh boot, load, 16 s, mean speed over 30 s), 1×,
limiter on, one run each. Battle `02` swung 0.4–1.1× within a run (the `mtmsr` bug, found and fixed
2026-10-06), so treat ±0.03 as noise. The 01 column includes an A press in at least the last two rows
(the dialogue advanced); untouched, 01 measures 0.87–0.90:

| Build | 01 cutscene | 02 battle | 03 field | 04 field later |
|---|---|---|---|---|
| C backend (NDK clang `-O2`) | 0.529 | 0.607 | 0.533 | 0.478 |
| LLVM backend + state-in-memory (aarch64) | 0.869 | 0.717 | 0.710 | 0.720 |
| + icache early exit | 0.877 | 0.801 | 0.769 | 0.802 |
| + FIFO exception-check skip, inline REL identity | 0.914 | 0.746 | 0.801 | 0.822 |
| **+ PGO trained on the device** | **0.970** | **0.876** | **0.944** | **0.896** |
| + Dolphin built `-mno-outline-atomics` (noise) | 0.976 | 0.900 | 0.939 | 0.891 |

FPS at the last row: 29.0 / 25.8 / 27.8 / 26.3. The PGO profile was trained on these same four
states, so its gain is probably a little optimistic for the rest of the game. The game thread
sits on cpu7 (the 2.84 GHz prime core) at full clock by itself, so pinning wouldn't help.

What the profiles showed (simpleperf, `CPU-GPU thread` ≈ 88% of the process, Adreno driver ~2–4%,
so CPU-bound on one thread):
- C module: 56% game code, 32% runtime. `StaticRecompCore::Run()` alone was 11.5%, with load
  stalls on the 24 MB chunk lookup table (A77 caches are small).
- LLVM module: dispatch overhead drops (Run 2.4%). `OnICacheInvalidate` became 6%, all in its
  binary search over 5,452 chunks for `icbi`s on data buffers. Early exit when the range lies
  outside the code: 0.9%.
- `CompileExceptionCheck` ran on every gather-pipe flush and re-decoded a stale `ppc_state.pc` each
  time. It's now skipped during native bursts.
- Left after PGO (share of the runtime's ~39%): GPU FIFO writes through `HookExternalWrite` →
  `GPFifo::Write32` ~20%, `Run`/`SyncIn`/`GetPPCState` ~14%, texture hashing, icache bookkeeping.

The three runtime fixes are in [`patches/recompcore-staticrecomp-speed.patch`](../patches/recompcore-staticrecomp-speed.patch)
(shared core). Desktop runs them too since 2026-10-06 (+2–6% there, see *Desktop headroom*).

### Dips: interpreter re-entry after `mtmsr`, fixed (2026-10-06)

**Re-baseline, limiter off** (`EmulationSpeed = 0.0`, two rounds, before the fix; mean / slowest second):
01 0.870/0.857 and 0.897/0.894, 02 1.432/1.403 and 1.428/1.403, 03 0.992/**0.506** and
1.058/1.029, 04 0.876/0.859 and 0.908/0.904. cpu7 held 2.84 GHz in every sample, the hottest core stayed
≤56 °C, the GPU was ~12% busy: one thread, CPU-bound, no throttling.

- **The 2026-10-05 0.97 in 01 was not a clean number.** State 01 stops on a dialogue line that waits for A.
  That run ended two lines later, so something pressed A during it, and part of the window measured
  a lighter shot. Untouched, 01 is a flat 0.87–0.90 from boot to boot.
- **Not shaders, not thermal.** No shader-cache file was written all day (the cache is warm), and during a
  dip the Adreno driver was <2% of the game thread while cpu7 stayed at full clock. (Separate fact:
  `am force-stop` never saves `Vulkan-Pipeline-*.cache`; a clean `stop` does.)
- **Cause: the LLVM module's cold-entry path.** simpleperf with `--clockid realtime`, sliced per second
  against drive.py's trace: in a 0.44× second, `HookInstructionFallback` → `Interpreter::SingleStepInner`
  with `SyncIn`/`SyncOut`/`SetPPCStateFromGuestState` around *every* instruction was >45% of the game
  thread. An `mtmsr` that sets MSR[EE] side-exits to the next instruction; that PC was not a region leader,
  so the dispatcher re-entered through the cold path, which interprets one instruction at a time until a
  leader. That is the `rlwinm; blr` tail of every `OSRestoreInterrupts` and `OSEnableInterrupts`: 435k of
  912k fallbacks in a desktop battle run (`STATICRECOMP_FALLBACK_SAMPLES=1`). Interrupt-heavy moments
  (battle effects) call them in bursts, hence 1–2 s dips that only appear on the A77, and differ run to
  run because battle RNG differs.
- **Fix:** [`patches/dolrecomp-mtmsr-entry.patch`](../patches/dolrecomp-mtmsr-entry.patch) makes the
  instruction after `mtmsr` a native entry. Desktop battle: `hook_fb` 912k → 39k. Android, limiter on:
  02 0.999 (min 0.951), 03 1.011 (min 0.986), 01 0.875 (min 0.850), 04 0.840 (min 0.824), no dips. First
  battle passes from load, which dipped to 0.44–0.55 every time before, stayed ≥1.0 while the battle ran.
- **Retrained and A/B'd (interleaved, limiter off, two rounds; runs with screen presses dropped).** The
  first post-fix module ran with a stale profile (14 functions with changed control flow lost it), so the
  device profile was retrained on the fixed module (same four states, walking in 03/04;
  `build/android/pgo/skies-android-mtmsr.profdata`, 0 mismatches). Old best → new, mean (slowest second):
  01 0.881/0.876 → 0.901/0.902 (0.888), 02 1.423/1.448 → 1.472 (1.438), 03 1.059 → 1.076/1.067 (1.050),
  04 0.891/0.894 → 0.904/0.910 (0.897): +1.5–2.6% everywhere, no second more than 0.015 below its mean.
  Limiter on: 01 0.909 (0.884), 04 0.897 (0.878). APK `build/android/apk/skies-dolphin-debug-mtmsr-pgo.apk`.
- **Desktop (WSL LLVM, PGO retrained with the fix, `build/modules-llvm-pgo-v2`; superseded late 2026-10-06 by
  `build/modules-llvm-pgo-gp`, which has this fix and the gather-pipe patches):**
  fallbacks ~10× lower (01 548k → 55k, 03 682k → 54k); speed equal to −2–4% (04), within WSL's llvmpipe
  ceiling and noise (runs overlapped the device A/B). One v2 battle run took a different course (mean 2.3)
  with 1.07M fallbacks: a second fallback source in some battle outcome, not yet sampled.
- What is left are the remaining 39k fallbacks: lazy FPU switching (the first FP instruction after a thread
  switch traps; `rfi` lands mid-block, e.g. `GXSetProjection`, 2.2k×9) plus small groups. Same fix
  pattern (make the FP-check PC an entry) if they ever matter.
- **The user was playing on the device during some runs** (screen taps to advance screens and actions;
  01 and 02 of the second post-fix round, and likely the 2026-10-05 01 runs). `tools/android-sampler.sh` now logs
  input and `bench-android.sh` warns per state; treat a warned state as void, and ask before benchmarking.

### Gather-pipe stores: stable 30 fps (2026-10-06, late)

**Fresh profile of the fixed build** (simpleperf, 01 and 04, limiter off; `build/android/bench/prof-mtmsr-pgo/`):
the game thread is 100% busy; module ~50%, `libmain.so` ~42%, Adreno driver ~5%. Within it, by callchain
(01 / 04): gather-pipe stores through `HookExternalWrite` → `GPFifo::Write32` and out-of-line
`System::GetPPCState()` ~11% (per store) plus ~4% per 32-byte burst (`UpdateGatherPipe`,
`GatherPipeBursted`); GPU emulation on the CPU thread (`RunGpuOnCpu`, inside `CoreTiming::Advance`) 15–17%,
of it `VertexManagerBase::Flush` 7–8%; `OnICacheInvalidate` 3.5% (all from `dcbf`/`dcbst` lines in guest
`0x80232E00`); `Run()` self 2.6%, a fifth of it the load from the 24 MB lookup table.

Three changes, each A/B'd interleaved (two rounds, limiter off, no presses):
1. **Runtime: inline gather-pipe hook** (`recompcore-staticrecomp-speed.patch`): the store, the pointer bump
   and `UpdateGatherPipe` per burst, with the MMU path moved out of line so the hot entry has a small prologue;
   plus `OnICacheInvalidate` without `ResolveNativeAddress` when there are no RELs. Module unchanged.
   01 0.907/0.895 → 0.971/0.976, 04 0.905/0.909 → 0.960/0.960 (+6–8%).
2. **Module: gather-pipe stores in generated code** (`dolrecomp-gather-pipe.patch`,
   `recompcore-gxruntime-gather-pipe.patch`): a store that misses RAM and hits page `0xCC008000` appends to
   GPFifo's buffer through `CPUState::gather_pipe_ptr_ref` and calls `gather_pipe_flush` once per 32 bytes;
   no indirect call, no state flush/reload per store. Changes most functions' CFG, so the device profile was
   retrained (`pgo/skies-android-gp.profdata`, 0 mismatches). Against (1): 01 0.948/0.965 → 1.053/1.041,
   04 0.975/0.962 → 1.031/1.038.
3. **`DOLRECOMP_LLVM_CPU=cortex-a77`** (`dolrecomp-llvm-cpu.patch`): +1–2% in 01/04, −1% in 02/03; it raises
   the worst second (the binding one is 01/04), so it stays.

**Result** (all four states, two rounds; mean, slowest second in parentheses), gather + PGO → + A77:
01 1.040/1.011 (1.001) → 1.053/1.042 (1.033); 02 1.60/1.59 → 1.59/1.56 (1.521); 03 1.22/1.21 → 1.19/1.21
(1.169); 04 1.032/1.040 → 1.040/1.048 (1.020). **Every second ≥1.00 in every state**, so the parity target
is met, but with ~2% to spare in 01/04 against desktop's 13% (WSL) to 27% (Windows clang). Pictures match
the pre-change shots.
Installed: `build/android/apk/skies-dolphin-debug-gp-pgo-a77.apk` (module `jniLibs-gp-pgouse-a77/`).

Run-to-run spread between sessions is ±2–3% in 01 (gpfast 0.948–0.976 on the same build, full clock, cooler
device on the slower run), so compare builds only within one interleaved A/B.

### Automation and savestates on Android

`jni/Automation.cpp` (in the Android patch) is moderngekko-run's automation directory, using
ModernGekko's own `tools/automation_protocol.cpp` parser. It runs when
`files/Automation/` exists. `tools/drive.py` drives it over adb when `ADB_AUTO` is set (pushes
savestates, pulls screenshots). `tools/android-boot.sh` restarts the game and waits for
`state=running`. Pad input goes through Dolphin's InputOverrider, and clearing it hands control
back to the built-in pad. The **desktop savestates load on arm64**, so all three platforms use the
same four states.

### Savestates need the same disc layout (2026-10-05)

The desktop savestates load on arm64 (x86-64 → arm64 works). But Android first booted the RVZ,
and then every scene transition (the end of the first battle, room changes) raised
"Invalid read/write from 0x…, PC = 0x80005b6c / 0x80109dcc", with either module. The cause is
that desktop boots the **extracted** disc (`sys/` + `files/`), which Dolphin serves as a
DirectoryBlob with its own FST layout. The game caches file offsets in RAM, so a state made on
that layout reads wrong data when the disc underneath is the real image. The fix (and the rule):
**every platform boots the extracted folder**. On Android it's pushed to
`files/Games/SkiesOfArcadiaLegends/` (1.4 GB, 5,557 files, checked by total size and the md5 of
`sys/`), with `ISOPath0` pointing at its `sys/`. The RVZ moved to `files/Discs/`, out of the game
list. A state made from the RVZ would need the RVZ everywhere.

Loading one state over another also raised the alert once while still on the RVZ. That's the
same cause, not a separate bug.

### Building and running

The exact commands are in [handoffs/HANDOFF-android.md](handoffs/HANDOFF-android.md) *Status*. In short:
1. `DOLRECOMP_LLVM_CPU=cortex-a77 DOLRECOMP_LLVM_TARGET=aarch64-unknown-linux-android24 dolrecomp
   --backend=llvm --state-in-memory --targets=aarch64 [--profile-use build/android/pgo/skies-android-gp.profdata] …`
   (~4 min), with all of `patches/` applied. Copy `main.dol` into
   `generated/`, then configure `module-template` with the NDK toolchain file
   (`-DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24`) and link. It links as
   `gGEAE8P_recomp.so`; strip it into `jniLibs-*/arm64-v8a/libgGEAE8P_recomp.so`.
2. PGO: the same with `--profile-generate skies-%m.profraw`, linked with `-fprofile-generate`. The
   hook points `LLVM_PROFILE_FILE` at `files/PGO/`, and the counters are written when the game
   stops (drive.py `stop`). Train on the four states (walking in 03/04), pull, then
   `llvm-profdata-20 merge` (LLVM 20 reads the NDK 21 runtime's raw profiles). Retrain whenever DolRecomp
   changes control flow: functions with a changed CFG silently lose their profile (`hash mismatch`
   warnings in the dolrecomp log).
3. `./gradlew :app:assembleDebug -Pandroid.injected.build.abi=arm64-v8a -PrecompJniLibs=DIR
   -PrecompNativeFlags=-mno-outline-atomics`, then `adb install -r -t`.

### Open questions

- **Parity target (2026-10-06): a stable 30 fps**, i.e. the slowest second ≥1.00× in all four states
  with the limiter off. **Met** (late 2026-10-06, *Gather-pipe stores*): worst second 1.020, but ~2% to spare
  in 01/04 where desktop has 13–29%. Levers left, by size: the per-burst path (`UpdateGatherPipe` →
  `GatherPipeBursted`, ~4%), the `dcbf`/`dcbst` invalidation chain (~3%; skip it when the line holds no
  fallback-JIT block, as Dolphin's JIT does with `GetBlockBitSet()`), a compact lookup table for `Run()`
  (chunks are contiguous and 32-byte aligned: 24 MB → ~350 KB), broader PGO training (the profile is trained
  on the four benchmark states, so the margin elsewhere is unmeasured).
  **Expected size (estimate, 2026-10-06):** the percentages are profile shares, not gains; a fix removes
  part of each. Realistically 2–3% (burst path) + 2–3% (`dcbf`/`dcbst`) + ~0.5% (`Run()` table), i.e.
  ~4–7% together: 01/04's worst second from ~1.02–1.03 to ~1.06–1.09. PGO broadening is ±1–2% on these
  states; its point is the untrained scenes. Desktop would gain less (Windows clang 1–3%, WSL
  llvmpipe-bound). None of it raises the frame rate (*60 fps*); it buys margin and, with the limiter on,
  idle time per frame (heat, battery). **Cheaper first:** play a big battle and the world map on the
  device; if nothing drops below full speed, these are polish. **Done 2026-10-07: nothing dropped** (see
  below), so these levers are polish now.
- **Hand check on the Retroid (user, 2026-10-07, installed `skies-dolphin-debug-gp-pgo-a77.apk`, limiter
  on):** played from the opening through many battles up to the world map, then flew around it: a smooth
  29–30 fps the whole time, no hitches. Memory-card save, then reload after
  restarting: works. Built-in pad: works for everything tried. Audio: sounded okay, not yet checked in depth.
- The remaining interpreter fallbacks: lazy-FPU re-entries (~2%) and an unexplained 1.07M in one WSL
  battle run that took a different course (*Dips*).
- **Vulkan pipeline cache and app kills:** Dolphin writes `cache/Shaders/Vulkan-Pipeline-*.cache` only
  on a clean shutdown. Benchmarks force-stop the app, and players often swipe it away, so pipelines
  compiled since the last clean exit are rebuilt by the driver on the next boot. It didn't cause the
  dips; whether it causes first-use hitches for players is untested (none noticed in the 2026-10-07 hand
  check, but that session may not have followed a swipe-away).
- Stock Dolphin's JIT on the same device, for comparison.
- Left from the hand check: audio in depth (the user will test more) and the game after a
  swipe-away (pipeline cache).

## macOS

Apple Silicon, macOS 13+, since 2026-10-18 (HANDOFF-macos). The same generated code paths as Android
(aarch64, LLVM, state in memory), as Mach-O for `arm64-apple-macosx13.0` with `apple-m1` tuning; the
runtime is ModernGekko's upstream macOS support (Cocoa window `DolphinNoGUI/PlatformMacos.mm`, Metal,
Cubeb, SDL gamepads, the Quartz keyboard) plus `moderngekko-macos.patch` / `recompcore-macos.patch`.
The release is an app bundle (`tools/build-release-macos.sh`): programs and modules in
`Contents/MacOS`, `Sys` and the DOL patches in `Contents/Resources`; data in
`~/Library/Application Support/Skies of Arcadia Legends`. Building and the toolchain without admin
rights: BUILDING *macOS*.

- **Speed (headroom, 2026-10-19, M4 Mac mini, `tools/bench-mac.sh`):** standard protocol, limiter off, fullscreen,
  one warmup + two interleaved rounds. Raw: `build/bench-mac-2026-10-19b.txt`. Mean / worst second:

  | Profile | 01 | 02 battle | 03 | 04 |
  |---|---|---|---|---|
  | 1× | 2.90 / 2.85 | 4.41 / 4.29 | 3.90 / 3.49 | 3.88 / 2.95 |
  | 4× (2560×1440) + 2× MSAA | 2.84 / 2.81 | 4.38 / 4.27 | 4.07 / 3.90 | 4.09 / 4.01 |
  | 4× + 2× MSAA + 60 fps | 2.67 / 2.63 | 4.17 / 4.07 | 3.89 / 3.78 | 3.69 / 3.62 |

  Extras at 1×: 07 red alarm 4.13 (4.05), 10 world map 3.13 (3.04). 1× 03 round 1 (3.72) and 04 round 1 (one
  2.95 second) ran below round 2; state 03's camera varies. Measured on a bench copy of the app with the two fixes below added by hand; the fixes are in
  `recompcore-macos.patch` since (the rebuilt app, `v0.50.0-beta-fix`, measured 2.93 / 4.44 / 4.12 / 4.10× at 1×
  with no hint in its config). The published v0.50 macOS app has neither.
- **Fixed bug: Dolphin's `Sys` wasn't found in the app** (`recompcore-macos.patch`, `FileUtil.cpp`). ModernGekko forces `LINUX_LOCAL_DEV` ON, so `SYSDATA_DIR` is
  `Sys` and the `__APPLE__` branch of `CreateSysDirectoryPath` looks in `<app>.app/Sys/`, not
  `Contents/Resources/Sys`. Without it: no `GameSettings/GEAE8P.ini` (idle skip, `CPUThread = True`), no IPL fonts
  ("Windows-1252 fonts" warning), no DSP coefficients. States from other platforms then fail to load silently
  (OSD only: "Could not find the DSP polyphase resampling coefficients used by the savestate"; the runner boots the
  disc instead). Now `Contents/Resources/Sys`, or `Sys` beside a runner outside a bundle.
- **Fixed bug: a Bluetooth pad cut the speed to a fifth** (`recompcore-macos.patch`, `SDL.cpp`). With the DualSense Edge over Bluetooth (Apple's GameController driver),
  SDL3's `SDL_WaitEvent` on Dolphin's SDL hotplug thread re-polls the joysticks about every 1 ms and holds the joystick
  lock ~72% of the time; the CPU-GPU thread blocks on it in `SDL_UpdateGamepads`. `[SDL_Hints]
  SDL_AUTO_UPDATE_JOYSTICKS = 0` in `Dolphin.ini`: 01 at 1× from 0.60× to 2.90× (Sys fixed in both). The game thread's
  own `SDL_UpdateGamepads` still polls and detects pads; a real-pad play check is still open. `--headless` (no input)
  isn't affected.
- A window behind others, or a run started from a shell while the user works, is throttled: bench fullscreen.
- **Page size:** Apple Silicon has 16 KB pages; nothing here assumes 4 KB (guest RAM is plain heap,
  SMC goes through icbi/dcbf hooks, Android already links with 16 KB max pages).
- **Input:** the keyboard is Dolphin's Quartz source, which reads the HID key state, so the window
  drops game key events itself (no beep, no F1–F12 state shortcuts while Skies owns the keyboard).
  With `[Input] BackgroundInput = False` a lost focus (another app, macOS's Game Overlay on the PS
  button) closes the input gate; `PlatformMacos.mm` logs `[macos] game window lost/gained focus`.
- **Keyboard without Input Monitoring (fixed 2026-10-19):** without the permission
  (`CGPreflightListenEventAccess()` false) `CGEventSourceKeyState` reports no real key, but key code 0
  (`A`) as held whenever the app is in front (probe: W and A held by hand never showed; code 0 always
  did, with focus only). `A` is stick-Left in the Skies layout, so the menu's Left never registered
  (stick X 27) and the prompts flipped back to the keyboard (`SkiesInput` counts any pressed key).
  Without the permission the Quartz keys now come from the window's KeyDown / KeyUp / FlagsChanged
  events (`ciface::Quartz::KeyEvent`, released on focus loss); with it, the HID state as before.
- **Quitting** from the Dock goes through `applicationShouldTerminate:` (stop, cancel), not
  `terminate:` → `exit()`.
- **CI (2026-10-19):** validate.yml's `macos` job (`macos-15`, Xcode 26 selected: 16.4's libc++
  has no `std::jthread`) links both modules from the `macos us` / `macos eu` codegen jobs'
  arm64 Mach-O output and packages the app zip; release.yml ships it with the other packages and
  checks it the same way (no game files; both `.dylib` modules by name). The dev build of `6d54f6f`
  (game patch ws25), made the same way on the Mac, loads the standard states and ran 2.93 / 4.42 /
  3.23 / 2.90× (01–04, 1×, no SDL hint in the config): 01/02 match the table above. 04 ran just as low
  for the v0.50-based build in the same session (back to back: 2.92 / 2.94 vs 2.91 / 2.91), so that's
  spread between sessions, not the dev changes; 03's camera varies (see the table's notes).
  The runner image has Homebrew's zstd, lz4, lzo and libusb, which Dolphin's `USE_SYSTEM_LIBS=AUTO`
  linked by path, so the first CI zips (`127b9a1`, `b62186d`) stopped in dyld on a Mac without
  Homebrew; `87ba4f3` builds Dolphin's own (`USE_SYSTEM_*=OFF`) and the package step refuses any
  `/opt/homebrew` or `/usr/local` link. That CI zip ran 3.05 / 4.63× (01 / 02, 1×) on the M4, and the
  v0.60.0-beta candidate's (`1e7e586`) Field speed 2x held 1.00x at 60 fps.

## The emulator-free path (decided 2026-10-22)

The direction for the port: run the recompiled game on GXRuntime, ModernGekko's standalone runtime, with
Aurora drawing, instead of inside Dolphin's core; the Dolphin build ships until the standalone build
reaches parity. Survey, gaps (MusyX audio on the DSP, the 60 fps interpolator, an Android shell, the
port's Dolphin-hosted features) and the phased plan: [handoffs/HANDOFF-emulator-free.md](handoffs/HANDOFF-emulator-free.md). Dropping the Dolphin engine afterwards
(decided 2026-11-19): [handoffs/HANDOFF-dolphin-removal.md](handoffs/HANDOFF-dolphin-removal.md).
All Aurora and emulator-free work lives on the branch `aurora-backend` (local until 2026-11-18, then dev
merged in and pushed; opt-in test prereleases `v0.90.0-standalone.N` are built from it); dev and the normal
releases don't carry it. Status 2026-10-25: the standalone host
(`standalone/`) plays on desktop with no Dolphin core (audio, card saves, menu, save states); the goal is to
run better than the Dolphin build, weak hardware included; the handoff has the numbers (ahead on CPU and
GPU at the save point and in battle; `SKIES_PRESENT_PACING=1` logs frame pacing in the Dolphin build's
format). Android: `tools/android-standalone-build.sh` builds a test app (libmain.so on SDL's Java glue, no
Gradle) that plays on the Retroid Pocket 5 (22-25% faster uncapped than the Dolphin build on the same DOL and
module, and since the pacing fix smoother at full speed at less power: presents scheduled on the throttle's
clock with an adaptive delay (fork 0036), the emulation thread on the prime core; handoff, *Pacing on the
Pocket 5*; at 6x it holds full speed where the Dolphin build can't, 1.24x vs 0.87x GPU-bound, *The Pocket 5 at
higher internal resolutions*). It runs immersive and survives background / foreground; its arguments,
environment and log are files in the app's external files folder (handoff, *The Android shell*). All Pocket 5
numbers are on Retroid's lowest performance setting. Status 2026-10-26: the feature-gap plan's items 0-6 are
done (discs, Continue, graphics options, input, Language, HD textures, 60 fps;
[handoffs/HANDOFF-feature-gaps.md](handoffs/HANDOFF-feature-gaps.md)), and Aurora runs on a video thread
beside the game (handoff, *The video thread*): the game waits for it only at the frame's tokens, and only for
commands that read guest RAM (Skies rebuilds its display lists after them); on phones it polls while the game
has no time to spare, or the governor leaves its cores at half clock. With it 60 fps costs 4-5% of the
uncapped speed (25% before) and the Pocket 5 is ahead of the Dolphin build at 30 and 60 fps. Item 7 (the
Dreamcast features) is done too: the Dolphin build's modules copied as they are (`standalone/src/dreamcast/`)
over shims of the Dolphin headers they include (`standalone/src/dolphin_shim/`), the pattern for the
remaining Dolphin-hosted features; their outputs byte-identical to the Dolphin build's. Profiling on the
device: the test app is `profileable`, so `simpleperf record --app com.skiesofarcadia.standalone` works.

## Aurora renderer (desktop; 2026-10-21, committed as patches 2026-10-22: see *Aurora renderer* under Android for the status)

Can the game draw through Aurora (encounter/aurora, the GX-on-WebGPU layer ModernGekko's own
`vendor/dolphin/GXRuntime` ships, as the Wind Waker HD port does) instead of Dolphin's VideoCommon
backends? Yes: a Dolphin video backend `Aurora` (`--graphics Aurora`, built with
`-DMODERNGEKKO_ENABLE_AURORA=ON`) keeps VideoCommon in charge of timing, PE and savestates (Null
backend classes) and forwards every decoded GP command to Aurora, which draws into its own window and
presents at the XFB copy, into the presenter's target rectangle (the Picture option). The picture
matches Dolphin's (3-5k of 307k pixels off, antialiasing/text, 19 single-frame scenes + 390 battle
frames offline; in-process on Windows and WSL, frame-matched against Dolphin's Vulkan picture). Windows,
NVIDIA via D3D12, uncapped: Aurora reaches ~93% of the Null backend's ceiling in single- and dual-core
(1.67x vs 1.79x; 1.63x vs 1.76x); capped 60 fps at full speed. The code is
`patches/moderngekko-aurora.patch` + `patches/recompcore-aurora.patch` on the local branch
`aurora-backend` (off unless the option is on;
the normal runner is unchanged unless `--graphics Aurora` is passed); the fork's own history is
`~/projects/skies-aurora/GXRuntime` (24 commits, `patches/` there for upstreaming), its desktop tools in
`~/projects/skies-aurora/HANDOFF.md`. Open on the desktop: WSL's llvmpipe tints the ship interior blue with every
build (Dolphin's Vulkan backend on llvmpipe is right).

## Issues #26-#32 (looked at 2026-11-18, aurora-backend)

- **#28** "The game process exited with code -1073740791" (0xC0000409) since 2026-11-01 in British Columbia:
  Dolphin's `Common::Timer::GetLocalTimeSinceJan1970` calls MSVC's `std::chrono::current_zone()`, which throws
  when the system's ICU has no IANA name for Windows' zone; uncaught at boot (the RTC). `recompcore-tz-fallback.patch`
  catches it and uses the C runtime's local time (MSVC /WX compile checked; the zone not reproduced). The standalone
  never had it (its RTC is `std::time()`). Dev needs the patch for a Dolphin-build release.
- **#26** Dreamcast music breaks in some songs (Ramirez / Valua scenes, Vigoro in the cell, the Dark Rift's end):
  the reporter's first video's audio sits at a constant -9830 on both channels (AC ~2) for over a second, then
  drifts back to 0 over seconds: a stuck level, not clipping. A 70 s battle with the music
  (`SKIES_DC_MUSIC_SYNC=1 SKIES_WAV`) peaks at 28668, nothing at full scale. Not a bank in the reverb's memory:
  no MLT puts a bank in SFPW (0x18000-0x28040), and the DSP's writes stay in 0x18000-0x27FFE (RBP 0x18000, RBL 2).
  Suspect: the reverb program's feedback stuck (a saturated value held in its loop) since the reverb (v0.80, #8).
  The standalone has the same code. Next: the reporter's save state at the scene, then the DSP's state there.
  2026-11-19: Highly Theoretical's DSP interpreter left the shifter's SHIFT 2 / 3 output unwrapped (MAME wraps
  it to 24 bits; SHIFT 0 / 1 saturate): `highlytheoretical-dsp-shift-wrap.patch` wraps it. Not shown to be #26:
  the Valuan red alarm's song never runs a SHIFT 2 / 3 step (a probe counted 0 in 30 s) and 15 minutes of two
  songs (red alarm 10 min, the first battle 5 min) have no stuck span; with the patch the red alarm's first 60 s
  are byte-identical. A held last sample isn't it either (a non-looping sample outputs 0 after its end). The
  reported songs (the Ramirez scenes, Vigoro in the cell, the Dark Rift's end, Yafutoma) still need a state.
  2026-11-19 (the standalone, warping into Vigoro's cell: `05-save-point` plus `SKIES_POKE` IntVar 15 = 2300 and
  a map change to `me116a`): the reporter's three clips sit on a hard floor at -9827 (-32768 at their 30% volume)
  with only the music above it getting through, pinned 1-3 s, music for 0.5 s, pinned again, then a 1.5 s drift
  back at a scene change. Not reproduced: the cell scene's song (M0269, 15 minutes), the fight's (M0374), the
  one after it (M0312, 13 minutes), guest-time and real-time (48 kHz stream) mixing, Field 3x / Battle 4x, the
  Windows build, the Dolphin engine's final mix, the SHIFT 2 / 3 fix reverted (the reverb program has no SHIFT
  2 / 3 steps: 0 in 96 s). The US disc 1, European disc 2 and Japanese disc 1 give identical MLTs; the banks
  don't overlap (each MLT carries data for its own bank number only), and the voices play from bank 0 and the
  song's own bank. Found on the way: the game's own audio carries a constant DC (about -1000 in the cell,
  -838 in battle): MusyX's depop (DoDepopFade, 0x8027C814 USA) leaves a remainder under 160 in the AX start
  values for good, and the game's reverb on the AUX buses amplifies it about 8x. The real microcode does the
  same (Dolphin's DSP LLE from a clean boot; an HLE state loaded into LLE leaves the sound system broken, so
  don't compare that way). The console's analog output is AC-coupled, so the standalone now runs the game's
  audio through a 7 Hz DC blocker (`video.cpp`, `SKIES_KEEP_DC=1` for the old behaviour): headroom for the
  Dreamcast music. And the Dreamcast engine logs a line when its output, after the gain, sits at full scale
  for over 30% of a quarter second (`DCMusic.cpp` `WatchForPinnedOutput`): the song, the chip's range, the
  effect outputs and each keyed channel's sample address, format, loop and sends, for the next report.
  2026-11-24 CAUSE FOUND (the reporter's v0.93 log: M0315 bank 3 and M0461 bank 4, chip output pinned at
  -32768, `effect out 800f 800f`): the channels' low-pass filter. Its two state values were whole 16-bit steps,
  truncated downwards every sample; that is a constant -0.5 step bias times the filter's DC feedback, 8192 / f
  steps. M0315's voices at 0x165c3e sweep the filter envelope down to f = 7 (of 8192): each sat about 440 steps
  (-7000 in the 20-bit mix) below zero, the reverb (send 12) integrated the offset to rail to rail (EFREG 0x800f =
  -0x7FF100 in the DSP's 24 bits), and the mix stayed on the floor until the notes ended and the feedback drained.
  Reproduced offline (driver driven directly, no game; 10x real time): M0315 bank 3 pins at 40 s, M0461 bank 4
  at 38 s and 105 s; 5 of the 75 songs pin within 90 s (M0254, M0315, M0323, M0324, M0461). The SHIFT wrap was
  not it (the program has no SHIFT 2 / 3). `highlytheoretical-lpf-precision.patch`: 12 fractional bits in the
  filter state and a rounded output; 0 of 75 songs pin in 90 s, M0315 / M0461 clean for 300 s, other songs -30 dB
  (rms) from before with their DC offsets (-60..-190) gone. Not checked: Windows / Android in the game.
  2026-11-24 review follow-ups (offline harness, 105 sequences x 900 s, one per process, at the 1.13 gain):
  the chip's output still carried a DC offset after the filter fix. Not the filter: the ADPCM voices themselves
  have means of -50..-250 (the decoder matches Flycast) and the reverb multiplies them. Real hardware is
  AC-coupled, so `DCMusic.cpp` now runs each engine's chip output through the same 7 Hz one-pole DC blocker as
  the game's audio (`dc_blocker.h`, shared with `video.cpp`; 44.1 kHz, before the gain and the resampler, kept in
  float; a new engine at every Start; `SKIES_KEEP_DC=1` turns both off). Quarter seconds with |mean| > 2000: 13
  sequences / 11,632 before (M0323 3518 of 3523 at about -5,600, M0256 2799, M0241 2024, M0235 1638, M0307 1000),
  none after; pinned 0 both. M0323 stopped after 60 s: the offset was -6,400 at the Stop, drifted to -1,925 in
  the 2 s tail and then stepped to 0 when the engine went idle (the thump); with the blocker the mean stays
  within 70 and the last sample is 4. Clean songs, sample-aligned, after a 20 Hz high-pass: band levels change
  at most 0.31 dB at 31.5 Hz, 0.02 dB from 125 Hz; the difference signal is the blocker's phase shift, 7 / f:
  -42 dB at 1 kHz, -60 dB at 8 kHz. Clipping at the 1.13 gain: 45 sequences / 284,166 samples before, 43 /
  259,348 after. What's left is the music's own peaks: M0241 (98,820) is at the rail inside the chip already
  (42,583 chip samples at +-32767, 18,806 would clip at gain 1.0), the rest mostly M0462's bank 4 sequences.
  The gain stays (the level match with the GameCube music, #19). `highlytheoretical-lpf-precision.patch` also
  scales by `* 4096` instead of left-shifting a negative value (undefined before C23); same output. The pinned
  log line keeps watching the chip's own output, before the blocker: a chip stuck at a rail is a constant the
  blocker takes back to 0 within 100 ms while the music stays cut in half (the unfixed core over 900 s: 42-454
  pinned quarters in M0254 / M0315 / M0323 / M0324 / M0461 on the chip, 0 after the blocker; the fixed core 0
  on the chip in all 105; in the game, `05-save-point.sav` warped to `me123d`, whose song is M0254:
  `SKIES_POKE="@+3:80305CF0=6d65313233642e7363740000;@+3:80311AEC=0000000F"`, 100 s with
  `SKIES_DC_MUSIC_SYNC=1`: one pinned line for M0254 with the unfixed core, none with the fixed one). The
  blocker stores a state under 1e-15 as 0: a constant input left it at a subnormal (7e-43) after about 2 s,
  18 -> 320-460 ns per output frame (3 of 105 sequences sit there most of the time); the game's audio is
  identical (38.4 M samples against the blocker before).
  2026-11-24, next094 `3ba172d` (v0.94.0-beta): the `me123d` route plays M0254 for 100 s with no pinned line on
  macOS (Metal) and Windows too. For muted checks set `SKIES_DC_MUSIC_SYNC=1`: with `SKIES_MUTE` alone the host never
  opens the Dreamcast music's stream, so nothing is rendered and "0 pinned" proves nothing.
- **#34** (2026-11-19) the AYN Thor closes at Start Game on `.6`, fresh install too (no log yet). The Thor has
  the Nova's Snapdragon 8 Gen 2 but its own firmware and a second, near-square screen (about 1240x1080). A
  simulated second display on the Pocket 5 (`overlay_display_devices 1240x1080/320`, the launcher started there
  with `am start --display`, Start Game tapped with `input -d`) runs the game there fine (Vulkan, 1240x1080),
  so the screen alone doesn't crash it. Likeliest a Vulkan driver crash at start, which killed the process with
  no fallback: `main.cpp` VulkanCrashGuard now leaves a marker in the app's files for a Vulkan start, removed
  after 300 frames (or when main returns); a marker still there switches the Renderer setting to OpenGL ES with
  a log line (since v0.95.2 only after a real crash: *Android: only a real crash changes the renderer*). The launcher also kept a stale copy of `Dolphin.ini` and wrote it back over the game process's
  changes (the in-game menu's too): it reloads the settings once the game has ended
  (`recompcore-android-settings-reload.patch`). Both checked on the Pocket 5 (planted marker; then Vulkan again).
- **#34, 2026-11-20:** the reporter's video shows OpenGL ES closing the same way as Vulkan, so the renderer
  is unlikely to be the cause. `.6` writes no log on Android; `.7` writes `files/Logs/skies-standalone.log`, which we asked for.
- **#35** (2026-11-20, Cawl87, Windows, `.7` against the Dolphin perftest build). Three fixes, local commits
  `a0224ea` and `0194554`:
  - **Blocky textures:** Aurora read TX_SETMODE0's minification codes 2 and 5 swapped, so GX_LIN_MIP_NEAR
    textures (railings, hair, the save point's anchor) were sampled nearest
    (`recompcore-gxruntime-min-filter.patch`).
  - **FPS counter:** it counted only the game's frames, so it showed 30 with 60 fps on. It now adds the
    in-betweens.
  - **Boss battle entry swirl** (Antonio: the boss on black):
    - What the frame does: after the scene, two R8 copies are drawn back with AND/OR logic ops, the boss is
      drawn again, and the screen is grabbed as RGB5A3 at 0x80667540. The swirl draws that grab on a
      paraboloid of 24 strips; the outer ring is behind the camera and clipped on every backend.
    - Cause: the EFB was RGB8_Z24, but Aurora's resolved copy kept the EFB's leftover alpha (its render
      textures never got the alpha-1 swizzle the comment describes), so the grab drew see-through.
    - Fix: such copies go through the RGB565 conversion (`recompcore-gxruntime-copy-no-alpha.patch`).
    - How it was found: `SKIES_GX_TRACE`, then the grab turned into a display copy for one run. That showed a
      full scene in the EFB at grab time.
    - Checks:
      - WSL: matches the Dolphin build's frames (`moderngekko-run --graphics Vulkan`, EmulationSpeed 0.12 +
        `shot:`). A state saved mid-swirl reloads right. No regressions in the first battle, corridor battle,
        world map Start menu or save point beyond WSL's one-frame flicker.
      - Windows: right on D3D12 and D3D11.
  - **Speed: no Direct3D 12 problem reproduced here.**
    - Boss intro, uncapped 2560x1440: D3D12 = D3D11, about 2.3x on the RTX 5080 and 2.0-2.3x on the
      UHD 770 (`AURORA_LOW_POWER_GPU=1`).
    - Character menu (1543 draws a frame, no EFB copies): UHD 770 D3D12 1.31x against D3D11 1.43x; RTX
      equal.
    - The reporter's 2-9 fps on D3D12 needs their GPU. The sky seams and Fina's flashback are open.
- **#34 solved (2026-11-20, on the owner's AYN Thor):**
  - **Effect:** the `.6` and `.7` release APKs aborted at Start Game on every Android 9+ device.
  - **Cause:** R8 shrinks release builds only, and it removed Java methods that only native code uses. The
    `.7` dex lacked 38 of them: SDL's `onNativeSoftReturnKey`, `nativeGetHint`, the controller hot-plug and
    input natives, and the host's `restartGame`. SDL's `JNI_OnLoad` then hit `RegisterNatives`, got
    `NoSuchMethodError`, and the process died with SIGABRT.
  - **Why no device check caught it:** they all used debug test APKs, which R8 doesn't shrink.
  - **Fix:** `recompcore-android-standalone-r8.patch` (proguard keeps `org.libsdl.app.**`,
    `SkiesGameActivity` and `SkiesTouchControls`). Checked with a release-type APK on the Thor: the game
    runs. In `.8`.
  - **Guard:** `tools/check-apk-jni.sh`, run by `validate.yml` after every APK build. It fails `.7`'s APK
    and passes the fixed one (97 methods).
  - **Release rule:** run the signed APK from the draft on a device before publishing.
- **Performance work after the 11-19 review (2026-11-20, local after `.8`).** WSL figures are CPU seconds
  per 60 guest seconds, headless and uncapped.
  - **Frame-wait skip** (`cpu.cpp` `InFrameWait`; addresses per disc in `main.cpp` `DefaultFrameWait`):
    - When: before the dispatch, while the retrace count equals the last handled one and the loader's
      queue is empty.
    - WSL: battle −31%, ship battle −27%, save point −8%, other scenes −2% to −4%; EU −14%, JP −7%.
    - Windows (measured by the Windows session): battle −33%, ship battle −25%, the rest within noise.
    - The idle-PC skip stays after the dispatch: moved before it, the game hung, because the spin never
      checked its run queue.
  - **Save states:** packed and written on a background thread. The game thread holds only the
    serialization, 21–24 ms. Loads and the end of the run wait for the writer.
  - **Fast floating point** (`dolrecomp-fast-fp.patch`, without the perf branch's gather-pipe hunk): an
    experiment, not shipped.
    - With a profile trained in the standalone (`tools/pgo-standalone.sh`, headless, the four standard
      states), plus the wait skip, against today: battle 13.59 → 7.39 s, ship battle −41%, other scenes
      −23% to −28%. On PC the pictures (74 frames byte-identical) and a battle's dispatch and cycle counts
      matched exact.
    - **Review (Fable, 2026-11-20):** "like Dolphin's defaults" was wrong. Dolphin keeps the 25-bit
      multiplier, fuses multiply-add on FMA CPUs, and rounds `fmadds` once. On AArch64 fast mode's
      `AllowFPOpFusion = Fast` makes LLVM fuse multiplies and adds (`fmla`), so Android and macOS would
      differ from x86, untested.
    - **Control run (2026-11-20):** an exact profile trained the same way (`SEMANTICS=exact
      tools/pgo-standalone.sh`, `build/perf1/prof/us-exact.profdata`), six scenes × three interleaved runs,
      all with the wait skip. Medians, today's exact / fresh exact / fast:

      | Scene | Today's exact | Fresh exact | Fast | Fast vs today |
      |---|---|---|---|---|
      | Battle | 9.62 | 9.61 | 8.10 | −16% |
      | Ship battle | 10.55 | 10.08 | 8.70 | −18% |
      | Save point | 17.19 | 17.21 | 14.18 | −18% |
      | Opening cutscene | 20.72 | 21.95 | 17.76 | −14% |
      | Valuan ship | 21.29 | 21.44 | 17.28 | −19% |
      | World map | 21.54 | 21.63 | 17.26 | −20% |

      A fresh exact profile gains nothing: the 14–20% is fast FP's own.
  - **European and Japanese PGO** (2026-11-20; the secrets' `pgo/{windows,android}-{eu,jp}.profdata`, committed
    pushed as `5e0d68d` on 2026-11-20 evening, without the 6 entries per file that named static host helpers by
    the build machine's path; `8c0c0cb` locally before that): neither disc had a profile on any platform.
    - Trained: `SEMANTICS=exact tools/pgo-standalone.sh eu|jp`, EU from four Dolphin states (Pirate Isle base,
      red alarm, world map, ship battle; the main checkout's `build/savestates/eu-*`), JP from six (the Pocket 5
      sweep's four, `win-jp-cabin`, a save-point recovery state); every training run 5490 / 5459 of the chunks.
    - Measured (`build/pgo-exact/measure.sh`): Linux modules from `tools/ci-codegen.sh` with and without the
      profiles, headless, unthrottled, CPU seconds per 60 guest seconds, medians of three interleaved runs:

      | Scene | With | Without | Change |
      |---|---|---|---|
      | EU Pirate Isle base | 12.95 | 15.78 | −18% |
      | EU red alarm | 17.41 | 21.40 | −19% |
      | EU world map | 18.64 | 23.64 | −21% |
      | EU ship battle | 10.66 | 12.75 | −16% |
      | JP save point | 13.56 | 16.78 | −19% |
      | JP first battle (results) | 5.14 | 5.98 | −14% |
      | JP Pirate Isle save point | 13.87 | 16.41 | −15% |
      | JP world map battle | 9.91 | 12.04 | −18% |
      | JP red alarm | 17.30 | 20.95 | −17% |
      | JP cabin | 17.23 | 21.16 | −19% |

      The training scenes, as the US profile was judged. Android uses copies of the desktop profiles (the macOS
      arm64 target already uses the desktop one). The profiles carry a few local source paths (static helpers
      such as `host_fma.c`), as `windows.profdata` already does; they guide codegen only.
    - **Before any shipping:** the control; fusion made deliberate (`FPOpFusion::Standard`, or a real
      `fma` for guest `fmadd`) and checked in an Android disassembly; long exact-vs-fast differential runs
      on x86 and AArch64, EU and JP included; device tests (Pocket 5, an M4 or Exynos 1580 for #16); exact
      kept one switch away.
  - **Smaller items from the review:**
    - Vertex size cached per VAT group: about 4% CPU in the opening cutscene.
    - `ResampleAudio` takes its callback as a template: audio byte-identical.
    - 60 fps mode no longer numbers draws (nobody read that), and its load numbering uses a reused hash map.
    - `SKIES_COPY_LOG` is read once.
    - The headless build compiles again.
    - The "texture unchanged" shortcut the review flagged is by design: raw-register textures use the
      content-hash cache, memoized per frame.
- **#35 after `.8` (2026-11-20, afternoon).** The reporter confirmed the FPS counter and the swirl fixed,
  said textures were still softer than the Dolphin build, and posted logs from a 7800 XT (Vulkan, Resolution
  "window", 2x MSAA).
  - **Character menu on D3D11/D3D12** (found by the Windows session with PIX on the UHD 770):
    - Cause: about 55-100 new GPU textures a frame, each a kernel `MapGpuVirtualAddress`, which was half the
      video thread. Aurora's retail texture cache keyed textures by content and address, and the menu writes
      its 24x24 I4 glyphs into new buffers every frame.
    - Fix: textures up to 4 KB are keyed by content alone (`recompcore-gxruntime-retail-texture-key`).
    - Effect on Windows: the menu is 2.4-2.7x faster, and D3D12 is no longer behind D3D11. In `.9`.
  - **Soft textures** (`recompcore-aurora-window-cover-auto`, next build):
    - Cause: the "window" resolution fitted the 4:3 buffer inside the 16:9 window (1920x1440 on 2560x1440)
      and stretched it sideways. Dolphin's Auto covers the window.
    - Fix: on desktop the buffer now covers the window (2560x1920 there, scaled down at the present).
      Explicit scales are unchanged. Android keeps the fit, since covering costs about 1.8x the pixels.
    - Measured (Windows session, 2026-11-20): the frame dumps are 1920x1440 before and 2560x1920 after; framing
      and proportions unchanged. Cost on the UHD 770 at 2560x1440, uncapped (save-point state): field D3D12
      2.83x -> 1.90x, D3D11 2.69x -> 1.81x; menu D3D12 4.26x -> 3.18x, D3D11 3.74x -> 2.67x. GPU-bound (the
      video thread's ms a frame unchanged); at least 1.8x headroom left at full speed. Mac mini M4: 2560x1920
      at a 2560x1440 window, 1.00x, uncapped limited by the 144 Hz present (4.8x either way).
    - Ruled out on the way: the mip LOD bias (applied as Dolphin applies it) and the arbitrary-mipmap bias
      (0 of 81 textures flagged in a battle).
  - **The slowdown after Fina's flashback** (`recompcore-gxruntime-padded-base-once`, next build):
    - The game copies the screen into the 1024x512 buffer at 0x80667540 every frame and draws it bigger.
      Aurora rebuilt the padded texture's base every frame: the whole buffer decoded on the CPU and uploaded.
    - Windows session: about 10 ms of the video thread a frame, with the game waiting at its per-frame
      draw-done.
    - Fix: the base is rebuilt only when the memory under it changes. WSL: 2.46 -> 1.00 ms a frame.
    - Measured, video thread ms a frame after the flashback (frames 43201-43801), before -> after:
      Windows RTX 5080 D3D12 (both at SKIES_EFB_SCALE=3) 9.66 -> 1.02 (the cabin after it 6.86 -> 1.43; process
      CPU over the run 66.7 -> 49.6 s); Pocket 5 test app 12.22 -> 2.56 (the game's waits 10.92 -> 1.20); Mac mini M4
      (the `.9` release zip as before) 3.15 -> 1.01 (waits 2.54 -> 0.32). The
      frames before the flashback are unchanged; 1.00x throughout on both.
    - The likely cause of the reporter's 14 fps, not yet confirmed.
  - **Not slow on the Windows session's PC:** the boss intro blur and the flashback itself (D3D11, D3D12 and
    Vulkan; UHD and RTX).
  - **Route to Fina's flashback:** `19-retroid-antonio-start.sav`; press A at +2.0/3.2/4.4/5.6/6.8/8.0 s,
    then every second from +26 s; `SKIES_POKE="@1252:80ED3914=00000001"` sets Antonio's HP to 1. The
    flashback is at frames 42600-43300; the heavy stretch is guest 1314-1338 s.
  - **Sky seams at Tenkou Island** (`recompcore-aurora-msaa-centroid`, next build):
    - Finding the spot without a state: Tenkou Island is save point 31 in the DOL's save-point name table
      (`0x802B9428`); the map scripts that open the save menu (SALSA instruction 138, scripts AKLZ-decompressed
      first) narrowed it to `me020a`. Route: `05-save-point.sav`, `SKIES_POKE="@+3:80305CF0=6d65303230612e7363740000;@+3:80311AEC=0000000F"`,
      `SKIES_PRESS` C-stick left ×5 from +6 s, DOWN ×10 from +8 s, UP +10.4, Y +12, LEFT +13.4 / +13.6 (C-stick left to turn, D-pad down the stairs, UP, Y = first-person look,
      two LEFTs: the reporter's angle).
    - Not reproduced without MSAA anywhere: lavapipe (`.7` and current, 1280x960 to 1920x1440), RTX 5080 and UHD
      770 (D3D12 and Vulkan, `.7`, `.9`, current; Windows session), M4 Metal (Mac session).
    - Cause: the reporter's log has "anti-aliasing 2x MSAA". With MSAA an edge pixel is shaded when any sample is
      covered, but Aurora interpolated the varyings at the pixel's center, outside the polygon, so a repeating
      texture brought in its opposite edge: dotted grey lines along a far cloud layer's edges. Dolphin uses
      centroid interpolation with MSAA (`ShaderGenCommon.h`). Reproduced on lavapipe with 4x MSAA.
    - Fix: every varying `@interpolate(perspective, centroid)`. WSL 4x MSAA: the lines gone; without MSAA all
      17 frames of the route byte-identical.
  - **60 fps "warping"** (`interp60.cpp`, next build):
    - Tool: `tools/interp-check.py FRAMES` over `SKIES_INTERP=1` dumps with `SKIES_DUMP_EVERY=1`: per
      16x16 tile, how far the in-between lies outside the range of the real pictures around it; the worst
      tiles, then strips of before / in-between / after by eye.
    - Found: a model turning sharply in one frame squashed in the in-between (Vyse turning back on Tenkou's
      stairs became a sliver; a Valuan soldier's torso and arm folded in `02-first-battle`). Characters are
      skinned on the CPU: their float positions were blended vertex by vertex, and halfway through a 180
      degree turn every vertex sits near the axis. The Dolphin build's blend has the same rule.
    - Fix: a draw whose blended vertices' spread (RMS distance from their mean) falls under 0.7 of the
      frames' snaps as a jump (`Collapses`, with the same-texture grouping); position and normal matrices
      keep their axes' length, or snap under 0.7 (`KeepMatrixScale`). The stats line counts both.
    - Checked (WSL): the squashed in-betweens gone, real pictures byte-identical; snaps per blend: first
      battle 2.66 of ~1340 draws, ship battle 0.74, world map 0.2, save point and pre-battle 0.
  - **The one Windows crash** (1 of 53 launches): an access violation in the stale local Dawn DLL
    (`C:\dev\SkiesStandalone\build\webgpu_dawn.dll`, 2026-10-25). It never shipped: 0 of 60 launches
    crashed with either the new build or `.8`.
- **#34 after `.8`** (GLEclipseGaming, AYN Thor, 2026-11-20): the Start Game crash fixed; new: the Valuan gate
  comes in late in the opening (fine the second time), a glitchy texture and missing balcony / pillars in the
  throne room. **Shader preparation at start** (next build):
  - Cause of the pop-in: Aurora compiles each new pipeline on a worker thread and skips the draw until it's
    ready; a phone compiles slowly. `AURORA_LOG_SKIPPED=1` (patch `recompcore-aurora-pipeline-skip-log`) logs
    each frame's skipped draws. Thor test app, the opening from `01-opening-cutscene.sav`, empty caches:
    25,009 draws skipped over 45 frames.
  - Fix, as Dusklight does: every package carries `release/initial_pipeline_cache.db` (render configurations,
    built by `tools/merge-pipeline-cache.py` from runs on any platform), which Aurora merges into the player's
    cache; `video.cpp` `VideoPrepareShaders` waits before the first frame with a bar (`menu.cpp`
    `MenuShaderProgress`: Preparing shaders, N of M; any button, key, touchscreen finger, Android tap or Back
    skips; shown after 1 s; `SKIES_SHADER_PREP=0` off). Thor: 725 pipelines in 12.6 s, then none skipped; the
    next start 716 in 0.9 s without the bar; a tap at 7 s (372 done) and the opening still skipped none
    (earliest used compile first, the rest in the background).
  - A Fable review found: Android taps never reach SDL (the touch view takes them), cached rows at an MSAA count
    the device lacks (the list had 8x rows) crashed Dawn on the Thor at the first start
    (`recompcore-aurora-cache-sample-count`: a row at another count than 1 or the configured one loads at the
    configured one), a trackpad counted as a touchscreen; all fixed and rechecked on the Thor.
  - The throne room: not looked at yet (likely the same pop-in; the reporter's video at streamable).
- **Play-through sweep** (2026-11-20, the cut-over gate): the Mac session warped into all 255 map scripts
  (`me*.sct`) from `04-valuan-ship-later.sav` on Metal: no crash or hang, 5461 / 5461 everywhere, 2.9x+
  uncapped; 214 normal, 17 bounced (me098 / me099 go to Crescent Isle), 24 black or odd. Every odd one checked
  against the Dolphin build on WSL (`build/sweep-dolphin/warp.sh`): me121e and me561a log the same null-pointer
  writes (0x88 / 0x8c / 0x4c) there, me019a is the same lone building, me032a the same sky, the black ones
  black: the game's own reaction to an out-of-story warp, not the engine.
- **Replies posted 2026-11-20 (evening, the owner's "Post them"):** #34 (the shader preparation, asks for
  throne-room screenshots: the video never finished processing on Streamable), #27 (asks the disc's region and
  SHA-256), #20, #15 (save states instead of more card slots), #17 and #21 (retry `.9`, a zipped save state),
  #29 (HD texture packs for the fonts), #30 (no Switch version), #31 (Uncensored is the Dreamcast art, not text).
  #20 was then edited at the owner's word: an uncapped frame rate is planned (`docs/backlog.md`, *Uncapped frame
  rate*: Dusklight's 30 Hz game with interpolated presentation).
- **#32** 15-17 fps on a Ryzen 5 3550H + GTX 1650 laptop (v0.83): the Dolphin build takes Vulkan adapter 0 (on
  AMD APU + NVIDIA laptops that can be the integrated GPU); Aurora asks Dawn for HighPerformance. A good tester for
  the standalone.
- **#27** "not the pinned patched release" at import: needs the reporter's disc (ID, revision, image hash).
- #29 (high-res fonts), #30 (Switch), #31 (uncensored English text): requests, no code.

## Issues #21-#35 round for v0.91 (2026-11-21, notes-091)

- **#35** blocky alpha-tested textures at high resolutions: Aurora's arbitrary-mipmap detection biased the LOD;
  `recompcore-gxruntime-no-arb-mips.patch` turns it off, as the Dolphin build had it (823db67).
- **#25** Ship battle HUD value 2, "Bar + grid centred" (88f931e): `standalone/src/menu.cpp` rewrites ws_config's
  anchors 5, 9 and 10 every frame (a state load or boot brings the patch's defaults back), no game-patch change.
  The ship battle's attack-name banners (`fn_8012F958` and the two after it, slots 0-3 the party's, 4-7 the
  enemy's) move to the HUD's edges in code (ws36, `ws_anchor_banner`), not as a 19th table entry, which would move
  every variable after `ws_config`.
- **#21** Sailors' Island's bridge: a field map's objects are drawn only in the areas whose list names them
  (`fn_800D2CC4` / `fn_800D29B4` stamp them, `fn_800D2924` hides the rest). The bridge (area 901 of `a004a.mld`,
  the same file on all three discs) leaves out objects 2504-2506 (the rock clouds and the broken tower), which 4:3
  barely shows from there. ws36's `area.c` stamps them too, widescreen only. The developers' own per-map
  exceptions are in `fn_801E5608` (maps 13, 28, 17, 250, 10) if more turn up.
- **#22** the battle screen plane sits at the screen distance, so the game's `njSetAspect(1.1)` draws it 1.1 times
  the picture's width, on the original too; ws36's `ws_plane_widen_exact` draws it at the picture's width. Not
  seen in the pose itself (no run reached it).
- **#23** fortress turrets' black patches: the original art (drop-shadow decals `td16b024` / `td16b011` in the area
  243 cutscene `me243a.sct`), the same in the Dolphin build. No fix.
- **#34** Thor throne-room flicker: the game draws one stretch of wall twice, coplanar (about 0.00025 units apart
  at 220-270, far under one 24-bit z step), outside the 4:3 picture. WSL's float depth always keeps the earlier
  copy; the Adreno 740 alternates per patch and frame (the FIFO is byte-identical to WSL's). A draw-order depth
  bias (`build/fable-34/aurora-order-bias.diff`, `AURORA_ORDER_BIAS`: each later perspective draw a little nearer,
  so the later copy wins as with the GameCube's LEQUAL) fixes it on the Thor at 6e-5 (2e-5 isn't enough), but it
  moves every scene a little (about 1 % of pixels at the wide margins in the save-point room). Kept out of v0.91
  by the owner; next: a sweep, then likely Android only. The reporter was answered (2026-11-21).
- **ws36 gotchas:** growing an old `.trkcave_late` function in place, or adding a new float constant to old
  code, moves older symbols (the #22 change first did both); keep new code in `.trkcave_ws36` and leave the old
  function in place. `gamepatch.py --dol` links `files/` beside the DOL's `sys/`: from a folder with only `sys/`,
  state loads still work but cold boots die in MusyX with null reads. Test a game-patch change with a module
  regenerated from the new DOL: the standalone runs a changed chunk's OLD compiled code, with no interpreter
  fallback.
- **Checked** (ws36): WSL USA / Europe / Japan (cold boots, card Continues, the reporter's bridge state, banners in
  Spread out and Centred), Pocket 5 (USA states, European banner), Windows D3D12 (USA bridge and banners), Mac
  M4 Metal (USA, all four runs; the Mac session). Not on Android: Japan (no Japanese game in the test app).

## Issue #34 follow-up: GameCube depth, the Cutscene bars setting, #25's banners and #23's shadows (2026-11-22, notes-091, unreleased)

- **The throne room flicker, fixed for good** (`recompcore-gxruntime-gc-depth.patch`). The Valuan throne room draws
  stretches of wall twice, from two models, in the same plane, a fraction of one GameCube z step apart, outside
  the 4:3 picture. The GameCube rounds both to the same 24-bit z and its LEQUAL lets the later draw win; Aurora's
  float reversed-Z keeps the difference (about 10 float steps), and the Adreno 740 picked one copy or the other
  from frame to frame. Dusklight's Aurora has exactly the same depth design (Depth32Float, reversed-Z, no
  fragment depth): Twilight Princess just has no such duplicates. The fragment shader now writes its depth
  rounded to a fixed step, so the copies tie and draw order decides, as on the console. At 24 bits the copies
  still straddle a step on some pixels (dotted speckle on the balcony's red band); 22 bits (a step 4 times the
  GameCube's) is clean and is the default. Checked: WSL throne room (panels and band steady on the later copy),
  six other states change by 0-104 pixels (the draw-order bias trial changed about 1 % of the save-point
  room); the AYN Thor: without it the wall changes on every displayed frame, with it only when the game draws a
  new one; GPU cost: the Thor's EFB pass +35-50 % in the intro's heavy scenes (3.3 -> 5.0 ms), the Pocket 5
  stays at 1.00x (worst EFB window 10.5 -> 11.9 ms). `AURORA_GC_DEPTH=0` turns it off,
  `AURORA_GC_DEPTH_BITS=N` sets the step. The order-bias trial (`AURORA_ORDER_BIAS`) is dropped.
  **Android only, by default** (same day, after the Mac check): on the M4 (Metal) the right-hand wall lost its
  framed panels to the plain copy with gold dots that move from frame to frame, which off doesn't have; WSL
  shows the same dots there once you look at that wall (the balcony band was the part checked before).
  Rounding can't make every pixel tie: the copies differ by a little, and wherever they straddle a step the
  earlier one shows through. Rounding the stored depth directly instead of 1 - z (more precise: 1 - z near 1
  keeps only about 4 float steps per 22-bit step) didn't help: more dots, not fewer. So the default is on
  only on Android, where the Adreno alternated whole panels; desktop GPUs and Metal keep the earlier copy (the
  framed panels) steadily without it. `AURORA_GC_DEPTH=1` / `0` overrides on any platform. Checked: WSL's
  default frames are byte-identical to `AURORA_GC_DEPTH=0` (frames 2193-2201); the Android build's shader is the
  one the Thor and the Pocket 5 tested.
- **Cutscene bars** (game patch ws37, `[Skies] CutsceneBars`, the reporter's request). The attract intro (Gilder
  in his chair, after the title screen sits idle, about frame 7500 of a cold boot) draws two black letterbox
  bars, x -32..672, y 0..48 and 432..480, as two `eff_Sprite2D` effects (`fn_800A9D24`) through the effect
  polygon code (`fn_800A1BA4` -> `fn_801CCD90` -> `fn_8000610C` -> `fn_80290ED4`), and draws its glow and
  explosion flashes over them (the original does too). `ws_poly_bars` skips those polygons when `ws_bars`
  (`0x80002EE8`) is 1; widescreen only. Shown is the default. Checked: WSL (frames 7800-9600, both settings;
  five states byte-identical to ws36; seven states identical with the bars hidden), the Thor (the whole intro
  without bars, 5461/5461), the Pocket 5 (boots, 5461/5461, 1.00x), Windows D3D12 (both settings,
  5461/5461). Not checked: macOS; story cutscenes that might use the same bars (the opening has none). The
  settings row is in the in-game menu, the launcher (`moderngekko-cutscene-bars.patch`) and the Android panel
  (`recompcore-cutscene-bars.patch`); not in the Dolphin engine that Android 7/8 keep.
- **Mac (M4, Metal, the Mac session):** Cutscene bars PASS (cold boot, 0 / 1, bars 128 of 1280 rows each / none),
  normal play PASS (5461/5461, 1.00x, damage digits, no user paths), GPU time not measurable there.
- **Ship battle banners in from the edges** (game patch ws38, #25's follow-up: "the bottom right element is
  slightly clipping off the edge of the screen"). The enemy's result box sits past its banner, so with ws36's
  move to exactly the edge a four-digit damage was cut off. ws38 moves both sides' banners 12 HUD pixels less
  (`ws_banner_pull_in`; details in `patches/game/README.md`). Checked on WSL from `17b.sav` with the ship
  presses: the only frames that differ from ws37 are the four banner windows (Main Cannon, Evasive Action,
  Black Cannon twice), the 1820 box now clear of the edge (`build/i1122/s25run/i25-before-after.png`).
- **#23, the turrets' shadows, soft again** (round 3: `patches/recompcore-gxruntime-sorted-decals.patch`, Aurora's
  `gx/gx.cpp`, `gfx/common.cpp`). v0.92 served `a243ac01.mld` with hard-edged decal palettes to stop the see-through
  hole; the reporter then found the shadows "solid black with no fading", and shoopkid pointed out that the same two
  textures (`td16b011`, `td16b024`) are in `a116c.mld` (the field view of the gate; byte-identical texels, checked)
  and look like soft ambient shading on the original console. The cause stays: the decals blend with z update on,
  and the Dreamcast sorts translucent polygons after the opaque ones, the GameCube original does not. Fix: the
  renderer draws them the Dreamcast way. A draw that samples a texture marked `sortLastDecal` (set in
  `resolve_static_palette_texture` for two texel hashes, 128x128 C4: `314df8f182fd5493`, `4cbc6e18ddf8c0da`, the
  same on all three discs; not the palette, not an HD pack's replacement) is not recorded in the pass's command
  list but in `RenderPass::deferred`, with the viewport and scissor of the moment, and `seal_pass` appends it
  after the pass's other commands. Every pass ends there (EFB copy, context swap, offscreen, present), so the decal
  blends over the finished wall, inside the same pass (before the copy), with the original alpha ramp. The host's
  hard-edge file fix (`FixedFile`, the AKLZ recompressor in `disc.cpp`) is gone. `AURORA_DECAL_SORT=0` draws them in
  order again (A/B); `AURORA_DECAL_LOG=1` prints the hashes of C4 128x128 textures as they are made. Cost: a bit
  test per sampled texture per draw and one vector push per decal draw (48 a frame in the gate shot). Nothing in it
  is backend specific (it reorders WebGPU commands before encoding). Evidence: `build/t/img/` of the `i23`
  worktree (original, v0.92, new at 3x, frame 4680 / 4720).
- **#22, Drachma's pose found and measured** (worker, `build/fable-22c/REPORT.md`). The pose with the screen copy is
  Drachma's own healthy victory pose (`bchara/ma0030.std`, motion 27): two type-0x42 (TEXCOPYMODEL) records at
  motion frames 0x19-0x1e (the first slam) and 0x2d-0x37 (the second, tilted and shrinking). Aika's low-HP pose
  (motion 26) has one too; Vyse's 0x30 is in an attack. Earlier forcing missed it because the pose needs Drachma
  healthy in a won battle, not a forced poser alone. Recipe (deterministic): a debug DOL (ws38 + `shipdebug.json`,
  the copy-gate hooks dropped to fit), `07-valuan-red-alarm.sav`, Encounters 10000, `8031AA20=50545903` (Drachma
  joins), D-pad up then A presses (`build/fable-22c/run.sh`); copies at frames 59805-59812 and 59825-59837 (16:9).
  Measured (image registration, `reg-16x9.txt` / `reg-4x3.txt`): at 16:9 the plane's first frame is already at the
  picture's width (x scale 0.998 at copy on, 0.997-1.003 through the first burst); the only scale change is the
  game's own shake zoom (1.5-1.8 % in y, up to 0.9 % in x), the same at 4:3, where the unpatched width step
  (x 1.10 at every copy on / off) shows what ws36 removed. So the reporter's "slight bit of expanding" at the first
  slam is the shake, the original's; no change. The black frame in their 60 fps video isn't reproduced on WSL
  (no dark real or in-between frame at the copy start), nor on Windows D3D12 with 60 fps on (the debug module for
  Windows, the same copy frames; every real and in-between picture from 59798 to 59816 at brightness 41-43).
- **Device and Windows checks of ws38** (test APK `skies-recomp-ws38-2026-11-22-test.apk`, with the 60 fps fix):
  Pocket 5 ship battle from `17b.sav` (banners in, 1.00x, 5461/5461, 0 unmapped), the Thor gate shot (above),
  Windows D3D12 ship battle (banners in, 5461/5461).
- **The "missing pillars"** the reporter sees on the left: their v0.91 video, WSL's v0.91 and our Thor's v0.91
  release app show the same three pillars under the left balcony; not reproduced, reporter to point at it.

## Known issues

- **"The game process could not be monitored:" when closing the game from Steam (fixed 2026-10-22,
  issue #14, a Steam Machine):** Steam's close signals the launcher too; SDL installs its SIGINT /
  SIGTERM handler without `SA_RESTART`, so the launcher's `waitpid` returned `EINTR` and it showed this
  box, with an empty reason because `SDL_DestroyProcess` had cleared SDL's error first. The launcher
  now waits again, passes a quit request on to the game once, and leaves without a message
  (`moderngekko-launcher-signal.patch`).

- **Second code review, section D (2026-10-22):** a cloud review of v0.82's code
  (docs/handoffs/HANDOFF-review.md, section D: 10 Medium, 21 Low; no remote-exploitable issue). Fixed:
  D1 camera control on the European and Japanese discs (ws33, *Camera control*), D6 a use after free in
  the 60 fps replay when its second EFB can't be made, D5 the auto-save deleting a good save before a
  failed write, D7 / D8 the Android launcher's save, backup, driver and Remove actions racing the game,
  D2 texture packs writing outside their folder, D3 / D4 a damaged Dreamcast driver crashing or
  halving the speed (`recompcore-review-d.patch`; D2-D4 on the local branch `review` until pushed),
  D9 the Japanese Continue writing one word past its card work (ws34, *Japanese Continue's card work*).
  Not fixed: D10 (netplay with differing gameplay options; the project doesn't use netplay). The Lows
  D11-D26 and D28-D31 (HANDOFF-review, each item's notes; `recompcore-review-d.patch` for the
  RecompCore ones): Android picker results and the driver guard, the Dreamcast import's names and
  size, bank files read off the audio thread, cheaper and latched 60 Hz copies with a fallback to the
  disc's file, the converters stopped at shutdown, a texture-pack size cap and safe replacement, menu
  clamps and locking, the GPU drain wait (1 s), pinned CI image, signing-script pipefail; D27 a quit
  from the Dock, a logout or a shutdown with the game running is answered "quit" after the runtime has
  shut down (it used to report "refused to quit", aborting a logout; checked on the Mac).

- **macOS: Left didn't register in the in-game settings menu (fixed 2026-10-19):** D-pad and stick
  Left did nothing in the Skies menu while Right / Up / Down worked. Without Input Monitoring macOS
  reports key code 0 (`A`, stick-Left in the Skies layout) as held while the app is in front, so the
  stick read full left and the menu, which acts on new presses only, never saw Left; the same phantom
  key flipped the button prompts to the keyboard. The keys now come from the window's own events then
  (*macOS*, `recompcore-macos.patch`); user-confirmed.

- **Dead controls after closing the in-game menu while holding the stick (fixed 2026-10-18, every
  platform):** the menu's Closing state held back all input until the sticks were centred too, so a
  player walking on as the menu closed got nothing, keyboard included, until letting go. Only the
  menu's buttons wait now (`recompcore-menu-close.patch`).

- **macOS: quitting from the Dock aborted (fixed 2026-10-18):** AppKit's `terminate:` called `exit()`
  with the emulation running and cubeb's logger thread aborted in its destructor;
  `recompcore-macos.patch` stops the platform instead.

- **No usable Vulkan on a PC (found 2026-10-13 in Windows Sandbox, fixed):** Dolphin put up "Failed to
  create Vulkan device", then a white window that never started. Now `Core::VideoBackendFailed()`
  (`recompcore-skies-settings.patch`, set where the EmuThread's video init fails, so closing the
  window during the boot's shader compile doesn't count) makes `Runtime::Run` return
  `RuntimeErrorCode::VideoBackendFailed`; the runner, when the backend came from `config.ini` and was
  Vulkan, saves `backend=OGL` and starts itself again with `--graphics OGL` (Windows: a child it waits
  for, so the launcher still waits for the game; Linux: `exec`). If that fails too, a message box
  says to update the graphics driver. Checked: Windows with `VK_ICD_FILENAMES` pointing at nothing ->
  restart, OpenGL draws the title intro at 30 fps (real GPU); Linux (WSL) the same path; Sandbox has
  neither API, so there it ends at the message box. The branded Windows release is also a GUI program
  now (`WIN32_EXECUTABLE` when `MODERNGEKKO_REQUIRED_DISC_ID` is set): no console window beside the
  launcher or the game; dev builds stay console programs for their scripts.

- **The world map's flight meter and compass keep the old shape after a Picture change made while the
  world map's own menu is open (found 2026-10-17 as "widescreen stretches them", re-diagnosed the same
  night):** in normal play they keep their shape in every picture: at the same picture height the
  meter is ~36 px wide per 480 and the compass ~111x123 in 4:3, 16:9 and 32:9 alike, the same as the
  unpatched game (WSL, `10-worldmap-android.sav`, the unpatched DOL and module beside the `hud` build).
  The Windows shots behind the first report were both taken with the Map / To Bridge / Save menu
  (Start) open: its 16:9 one is right, its 4:3 one has the 16:9 squeeze. Reproduced on WSL: open that
  menu at 16:9, switch Picture to 4:3, and the meter and compass stay squeezed (the other way round:
  stretched) until the menu closes. While it's open those two are replayed from display lists recorded
  before the change (the projection load is baked into the list, *frame_loop.md*), while the 3D and
  the menu panels are recorded again each frame. Transient and cosmetic; a fix would have to rewrite
  the projection in the recorded lists or make the game record them again. The HD textures merge was
  held for the "stretch", which normal play doesn't have.

- **A battle can freeze when the battle speed changes during a round (fixed 2026-10-21, `recompcore-overclock-timebase.patch`):**
  the cause was the emulated-CPU overclock, not the speed change. Every spell and S-move plays one
  pre-mixed stereo stream from the disc, `SOUND/KO00NN_L/R.dsp` (NN = the skill id: 0-35 the spells,
  2.5-13 s; 36-59 the S-moves, 10-33 s; Cutlass Fury is `KO0036`, 11.6 s), and the action's last step
  waits for that stream to end. With the overclock at 1.5 or more (battle speed 3x = 1.5, 4x = 2.0;
  field speed 3x = 2.0) the stream started, went silent within a few seconds and never ended: MusyX's
  `streamInfo` (`0x8032C730`) kept `last` at 0, so the game's refill callback (`fn_802163FC`) was never
  called again, the two channels in `lbl_80314B80` stayed "playing" (state 4) and the battle waited for
  good. The whole DSP mix went quiet with it (audio dumps, `[DSP] DumpAudio`). Measured on the Windows
  test copy with Cutlass Fury (`smove-us.sav`): overclock 1.1 and 1.25 fine, 1.5 and 2.0 froze, also at
  battle speed 1x; battle speed 4x with the overclock off played it; **Dolphin's JIT
  (`MODERNGEKKO_STATICRECOMP=0`) with overclock 2.0 played it**. The static recomp core advanced the
  guest timebase by the module's cycle charges inside a native burst, and those are CPU cycles, which
  run faster than the emulated clock under an overclock: `mftb` ran ahead, then jumped back at the next
  `SyncIn` (which takes Dolphin's `GetFakeTimeBase`). The patch advances it by charge / overclock, as
  Dolphin's `GetTicks()` counts it. With it, 3x and 4x play the whole stream and the battle goes on (and
  1x is unchanged: the animation ends 10.0 s after the stream starts, 10.1 s before). The user's frozen
  state from the Retroid (`18-retroid-battle-softlock.sav`) is this: `KO0036` stuck in both channels,
  Antonio's special (unit 4, type 0xC) waiting. Such a state stays frozen (the stall is in it). Retroid
  Pocket 5 (test app, the Japanese game, `jp-03-worldmap-battle-start.sav`, ws27 APK): with overclock
  2.0 forced at 1x, Cutlass Fury's stream played its ~11 s and the battle went on. Tools:
  `sndrun.py` / `stall.py` style runs (load, commands, `[DSP] DumpAudio` on, game state logged with the
  retrace count).
- **Before (2026-10-11):** the user
  hit it on the Retroid (Antonio fight, several Z taps, the 2x step-down kicking in): the round stops
  with a damage number on screen while the game keeps running at 60 fps. Reproduced on Windows from the
  user's state at the fight's start (`build/savestates/19-retroid-antonio-start.sav`; the frozen one is
  `18-retroid-battle-softlock.sav`): 5 of 12 first rounds froze with 5 Z taps during the round, with
  Invincible on or off; none froze with the speed left alone (single trials at 1x / 2x / 4x). The freeze
  is in the game's state (stays after a reload; still frozen after a minute); every battle task stays on
  its step; no DVD read is pending (`executing` 0, empty queue). Not separated yet: the emulated-CPU
  overclock switched at 3x / 4x (and by the step-down) vs the 60 fps interpolation stood down / back up
  (a batch to split them was cancelled by the user). Advice meanwhile: change speed while choosing
  commands. Tools: `trial.sh` / `trial2.sh` style runs (load, Z taps, two captures 8 s apart: a frozen
  round changes ~2 % of the picture, a live one 17-44 %).

- **"Compiling shaders" at full length on every Android start (fixed 2026-10-11, verified on the
  Retroid: pipeline cache 48 bytes -> 3.1 MB after a minute of play, shorter compile at the next start):** the game waits at boot until every ubershader pipeline is built
  (`WaitForShadersBeforeStarting`). The shader code is cached across runs (`Vulkan-uber-*`,
  `-specialized-*` in the app's external cache dir, `Android/data/<app>/cache/Shaders`), but the
  expensive driver step only skips when `Vulkan-Pipeline-*.cache` has data, and Dolphin wrote that file
  only at a clean emulation shutdown. Leaving an Android app with Home / the recents list kills the
  process without one, and Skies Recomp hides Dolphin's Exit, so its pipeline cache stayed a 48-byte
  header (the Dolphin Debug app had 6.6 MB from one clean exit). `recompcore-vulkan-pipeline-cache-save.patch`
  saves it in the background at most every 30 s while new pipelines appear, via a temp file + rename.
  Windows check: saved 30 s into a run, intact after `taskkill /F`. A new cache set (`2C4DFF40` ->
  `2C4DFF41`) also appears when settings that change the shader host config (e.g. MSAA) change; that
  set compiles once.

- **Only the face buttons worked in Skies Recomp (Android), fixed 2026-10-11:** the user found the
  in-game menu ignoring the D-pad and L / R. A temporary log in `SkiesMenu::FilterOpen` showed the pad
  reaching the menu with buttons only: `stick=128,128`, `trig=0,0` and no D-pad bits whatever was
  pressed (so the game itself had no stick either). The app's `Config/GCPadNew.ini` was Dolphin's
  bundled `Sys/Profiles/GCPad/SDL Gamepad.ini` mapping (Z changed to `Button L1`): `Left Y+`, `Pad N`,
  `Trigger L`, names Android's backend doesn't have; only `Button A` / `Start` style names matched. The
  Dolphin Debug app, mapped by hand in Dolphin's controller screen long ago, uses `Axis 1-` etc. and
  worked. The branded app hides that screen, so a player could never fix it. Fix: `SkiesNative.
  ensurePadProfile()` (`jni/SkiesImport.cpp`, called from `SkiesLauncherActivity.installDefaults` at
  every start) rewrites the stick, C-stick, triggers, D-pad and rumble of `[GCPad1]` to the standard
  Android layout of the first gamepad with an `Axis 0+` input when the main stick isn't on `Axis`
  names; buttons and a player's own Android mapping are left alone; Dolphin reloads the file at every
  boot (`Core.cpp`: `Pad::LoadConfig`). The user's device was repaired by hand first (the debug app's
  mapping copied in; the old file kept as `Config/GCPadNew.ini.sdl-backup`). **Automatic fix verified
  on the Retroid (21:12):** with the SDL profile put back, starting the app logged "mapped the stick,
  D-pad and triggers of Android/1/Retroid Pocket Controller" and wrote the same mapping as the working
  one (buttons, Z on L1 kept); the next start left the file byte-identical and logged nothing. Still
  open: a second Android controller (only the Retroid's axis ids are known to match the standard
  layout).
  Desktop is unaffected (SDL names are right for SDL).

- **The Baltor savestates aren't from the story** (2026-10-11): no save of ours reaches the first ship
  battle, so `tools/shipbattle-state-win.sh` makes them from the world map with the debug build
  (`patches/game/shipdebug.json`): it gives the party the Little Jack and its two cannons and changes the
  map to `me500a`. The battle itself plays and ends normally; the party is Vyse and Aika (the story's
  lead-up isn't played). Other ship battles: untested.
- **WSL "hangs compiling shaders" can be the whole VM out of memory** (2026-10-11): the ws16 smoke test
  died at shader compile three times. The kernel log (`journalctl -k | grep -i oom`) showed a global OOM,
  not the run's `MemoryMax`: the game had ~2.2 GB while idle Gradle / Kotlin daemons (~2.6 GB), a dozen
  Claude sessions and RAM-backed `/tmp` (~2.9 GB) filled the 12 GB VM, and one run started without
  `tools/play.sh`'s cap took WSL down. Same build after a restart: boots in ~5 s, Baltor 1.00x, peak
  ~4.2 GB. Fixes: `tools/android-ws-build.sh` stops the daemons; `.wslconfig` now `memory=16GB`. Always
  start the runtime through `tools/play.sh`.
- **Save states from ws12-ws14 can hang in ws15 and later** (2026-10-11): those builds called patch
  code (`qol_retrace_count`) from the end-of-frame loop that polls the retrace count, where the game
  spends much of each frame, so a state made then holds a PC in patch code that later builds moved
  (Baltor state 17b hung in ws15: PC `0x80255720`). ws15 moves that work to `qol_frame`, run once
  before the loop, so new states don't; `tools/statecheck.py STATE DOL` tells whether a state is caught
  in patch code. Memory-card saves are unaffected. The player's Retroid states (ws13) may be hit.
- **Invincible shows late in the status box** (2026-10-11, user report): turned on while commands are
  chosen, HP / MP are full in memory at once but the party status box keeps the old numbers until the
  round plays out (the Spirit gauge fills at once). What that box is drawn from during command input
  isn't known; writing the battle HUD panel didn't change it. Knocked-out members aren't revived.
- (Cured 2026-12-28: *A game update without the disc on PC and Mac*; from v0.92.0 the disc is still needed.) **A new release build refuses an older patched game root** (2026-10-11): the release runner only
  patches the original `main.dol`; a game root made by an earlier release (the user's
  `%LOCALAPPDATA%\SkiesRecomp\games\GEAE8P`, ws10) fails the SHA-256 check, so the disc has to be
  picked again (Select Disc refreshes `sys/` and keeps saves, states and settings). Since 0.10 the
  launcher and the runner tell the player so (*Launcher and release*). Doing it without the disc would
  need the old patches' outputs as accepted inputs (or a kept original, as on Android).
- **An auto-save costs a hitch of a few frames on the Retroid** (2026-10-11, the Dolphin build): one second at 0.94-0.99x
  when it saves. Every 10 minutes by default. The new engine too copies the state on the game's thread, and packs and writes
  it on another: 15 to 86 ms on a PC and Linux, by the size (57 to 78 MB). **[not measured]** on a phone.
- (Closed: the new engine's messages name the slot, "Saved to slot 1".) **Dolphin's save / load messages show file names**
  ("Saved State to state-skies-slot1.sav").
- **Not checked yet**: the real controller's L3 / R3 press (automation can't press it), MP refill after
  casting magic with Invincible on, music at 2x-4x battle speed by ear, the menu on Windows after the
  2026-10-11 pulse fix (built, not looked at: Dolphin screenshots leave out the OSD), the launcher's
  Continue button clicked by hand (its list and `--load-state` were checked; for a card save, the
  launcher writing `AutoLoadCard` is unclicked, the game-side load was checked with the key set by
  hand), the card auto-load on Android, auto-save in real play.
- **The Retroid tops out near 2.5x battle speed** (2026-10-11): 3x / 4x ran at 0.85x / 0.65x emulation, so
  the runtime steps such a battle down to 2x (message on screen); every battle starts at the setting again.
- **A lone Z tap reaches the game late**: on release where the camera can move, 150 ms after the press
  elsewhere (held back to catch Z+Start and the camera hold). Nothing in the game needs a held Z.
- (Fixed 2026-10-11: the branded app imports the disc itself, *Launcher and release*.) **Android had no disc
  import**: the patched DOL was pushed with adb and had to match the APK's module (handoffs/HANDOFF-android.md). Skies of Arcadia Legends is a single disc (`GEAE8P`, disc number 0, ~1.4 GB of
  files; the Dreamcast original had two), so one disc ID is all the launcher needs.
- (Closed 2026-10-11: the user sees it no more.) **Deck cloud billboard glitch on the Retroid** (user's phone video, 2026-10-10): a cloud billboard over
  the cannons drawn white, black or purple for a frame with interpolation on. Never reproduced or scored.
  Probably the TMEM-load cause fixed late 2026-10-10 (those textures are preloaded too).

- **Picture in the top-left two-thirds of the window** (seen once, 2026-10-07): a test window started
  from WSL with `cmd.exe` (Windows display scaling 150%) drew the game at 1536 x 871 inside a
  2304 x 1306 window, the rest black; the window reports DPI-unaware. The user's earlier window filled
  normally. Cause not looked into (window resize or maximise with a DPI-unaware window, most likely).
  Probably gone since `b9f0157` (*The game window: fullscreen and display scaling*): 1536/2304 and
  871/1306 are both 1/1.5, the 150% scale, and the runner is per-monitor DPI aware now. Not retried with
  the 2026-10-07 setup.

- `--headless` aborts in Dolphin's ImGui OSD ("No current context"): a ModernGekko bug, not the game.
- `--graphics OGL` needs the EGL build and then renders wrong (see *Rendering on WSL*).
- **Windows exit crashes: both fixed (2026-10-07).** Two unrelated bugs, found with a PDB build of the
  runtime (`lib\ModernGekko\build-pdb`, `/Z7` + `/DEBUG`) and `lldb.exe` from the clang tarball (it needs
  `python310.dll`: the Python 3.10 embeddable zip unpacked at `C:\dev\python310-embed`, on `PATH` with
  `PYTHONHOME` set).
  - **LLVM module: `abort()` (`0xc0000409`) before the shutdown line.** Not random: every stop in states
    01/02 crashed (12 of 12), none in 03/04 (0 of 11). The CPU-GPU thread throws from `timing.join()` in
    `CPUManager::Run` (`CPU.cpp:216`, the Play Time Tracker thread): `_Thrd_join` fails, the
    `std::system_error` leaves the thread function, `std::terminate`. MSVC keeps that `std::thread` in
    **xmm6** across the CPU loop, and xmm6 came back as garbage (a heap pointer and a return address). A
    canary trampoline around `m_module->dispatch` (xmm6–15 preset, checked after) showed every native
    entry that escapes through DolRecomp's `eh.sjlj` path returns xmm6–15 shuffled. Cause: the entry
    wrapper stores `llvm.frameaddress(0)` in the jump buffer, `eh.sjlj.longjmp` reloads `rbp` from it, but
    a Win64 frame pointer sits at an offset into the frame (`rbp = rsp + 0x80`), so the epilogue reloaded
    the callee-saved XMM registers 0x80 too low. Fixed in `patches/dolrecomp-win64-sjlj-frame.patch`
    (store `rbp` itself on Windows targets). Linux x86-64 objects are byte-identical; SysV has no
    callee-saved XMM registers, which is why WSL never crashed. After the fix: 40 of 40 clean
    automation stops (20 each in 01 and 02), plus the focused X-button and Alt+F4 runs below.
    `patches/dolrecomp-coff-uwtable.patch` adds `.pdata`/`.xdata` to the module so debuggers and dumps
    can walk module frames; it's not part of the fix (the crash reproduced with it).
  - **Window callback access violation (`0xc0000005` at `moderngekko-run.exe+0x68392`, then
    `0xc000041d`): fixed by
    `recompcore-win32-exit.patch`.** It happens whenever the window has keyboard focus at exit:
    `DestroyWindow` sends `WM_KILLFOCUS`, whose handler wrote Config after the runtime had shut it down.
    Earlier tests never reproduced it because a process launched from WSL can't take the foreground on its
    own; `tools/focus-win.ps1` forces it (`AttachThreadInput` + `SetForegroundWindow`) and checks
    `GetForegroundWindow`. Focused A/B, state 01, `tools/exit-test-win.sh` with `STOP=close|altf4` /
    `FOCUS=1`: the pre-fix runtime (`moderngekko-run-prefocus.exe`) crashed **30 of 30** (X button, Alt+F4
    and automation stop alike, exit `0xc000041d`); the current runtime exited cleanly **45 of 45** with
    the clang + PGO module and **20 of 20** with the fixed LLVM module. Since 2026-10-07 the window
    procedure also hands every message to `DefWindowProc` once the window is detached (the F1/F11/Esc/
    Alt+Enter/`WM_CLOSE` handlers dereferenced the platform unchecked).
  - **Memory-card saves survive an exit on Windows** (2026-10-07). From `build/savestates/06-save-menu.sav`
    (made on WSL from the user's Android save: the save-point menu on the Valuan battleship), the LLVM + PGO
    module saved to file #02 (`A`, `Down`, `A`, `A`): Dolphin wrote `8P-GEAE-SA_LEGENDS.001.gci` at once, the
    run exited with code 0, and a WSL cold boot with a copy of that card listed and loaded file #02. File #01
    stayed byte-identical. `05-save-point.sav` is the same room before stepping onto the save point.
- ~~**Windows cold boot hangs**~~ (2026-10-06; **fixed 2026-10-07**): not a hang and not cold-boot specific.
  Every launch spent ~27 s on Windows (~10 s on WSL) at ~28 MB, one core busy, before the first log line,
  with or without `--load-state`: `InspectGame` read and SHA-256-hashed all of `files/` (1.4 GB), once in
  `moderngekko-run` and again in `Runtime::Create`, for an assets hash only a pinned release build reads.
  The 2026-10-06 run was killed at ~30 s, just before the window would have opened. `moderngekko-local.patch`
  skips the hash there: time to `state=running` ~28 s → ~2 s on Windows, 12.4 s → 2.7 s on WSL; a Windows
  cold boot reaches the opening text crawl at 30 fps, full speed, exit 0. The `build-pdb` debug runtime
  predates the fix. Before rebuilding: `moderngekko-run-1007-prehash(.exe)` in both build dirs.
- `moderngekko-port` doesn't pass a symbol map to DolRecomp, so the build doesn't use the decomp's
  names yet. `tools/export_map.py` writes them in DolRecomp's `--map` format for when it does (or for
  running DolRecomp by hand).

## Hook points

See `../SkiesOfArcadiaLegends-Decomp/docs/ninja.md`, `docs/widescreen.md`, `docs/frame_loop.md`,
`docs/camera.md` and `docs/qol_cheats.md`: projection setup (`njSetAspect`, `njSetScreen`, `njClipZ`) and the
2D layer for widescreen (done, *Widescreen*), the frame loop for 60 fps (done in the video code, *60 fps*; Ninja
transforms vertices on the CPU, so game-side matrix tagging wouldn't catch the motion), the camera manager's
view build for camera control (done, `camera.c`), the encounter roll, battle rewards, end-of-frame waits and
damage function for the options (done, `qol.c`), and MusyX's `hw*` layer for native audio. Game patches go in
`patches/game/` (C built into the DOL by `tools/gamepatch.py`); `patches/game/trace2d.c` records which code draws
2D, for finding the next thing to fix.

## Steam Deck tuning (issue #43, 2026-12-22)

`standalone/src/deck_profile.cpp` sets the switches of the v0.95 RC3 Deck profile at the start, when the machine is
a Steam Deck (DMI vendor `Valve`, product `Jupiter` or `Galileo`). v0.95 had them for the USA disc only; since then all
three (*The Deck tuning on the European and Japanese discs* below). Every other machine keeps the normal timing, but for
what attacks wait for (*Attacks without a freeze on every platform*, at the end).

- **Off:** `[Skies] DeckTuning = 0` (in-game menu, Sound, shown only where the tuning applies) or
  `SKIES_DECK_TUNING=0`. `SKIES_DECK_TUNING=1` turns it on on any x86-64 Linux, for tests.
- A switch already in the environment is kept, so one can be turned off alone: `SKIES_INTERP_AUDIO=0`.
- The log says `[host] Steam Deck tuning: on` or `off`; without that line it doesn't apply.
- `SKIES_AFFINE` is read by the module, not the host: `tools/module-linux.sh` links `standalone/module/affine.*` around
  the matrix routine (USA `0x80238b60`; the script has the others). `tools/sa-affine-test.sh` compares the two. Since
  2026-12-25 on every x86-64 Linux with FMA and on Android (*The matrix routine everywhere*, at the end), since v0.95.3 without FMA too.
- `SKIES_COPY` is the module's too: `standalone/module/copy.cpp` around the game's `memcpy` (`0x80005520`), which
  copies byte by byte and was 15% of the work just after a special attack at 4x, 2.5% later. It does up to 62 bytes of a
  time slice at once with the same registers, flags and cycles, and the slices end where they did (the same test: 200,000
  copies, a million slices). Boss fight at 4x on the Deck, two runs each: 16 and 13 ms of sound missing without it, 12
  and 7 with it, at 2.8x and 2.9x.
- **The cost:** `SKIES_INTERP_AUDIO` stops the in-between pictures while the sound queue runs low, so 60 fps turns
  into 30 for a while. The log says when: `[interp] in-betweens off for the sound at ...` and `on again after ...`. The first gives how much sound was left and how late the game was.
  Without 4 ms a frame to spare it tries again after 30 frames, and after 90 when such a try failed within the
  last ten seconds (v0.95: always 90, so the one hitch of a map loading cost three seconds of 60 fps). `SKIES_INTERP_AUDIO_RETRY=90`
  is the old way; `tools/sa-audio-pressure-test.cpp` tests the rule.
  Deck, Japanese disc, return from a world map battle: off for 3.0 s in seven runs with 90, 1.0-1.1 s in four with
  30 (one of them at 4x with MSAA 4x), and no sound missing after the timed try in those four.
- **Window size:** under Gamescope (`GAMESCOPE_WAYLAND_DISPLAY`, or `XDG_CURRENT_DESKTOP=gamescope`) a window opens
  at the screen's size, on any disc. Gamescope scales a window to fit, so the usual 1707x960 one was 16:9 with bars
  and Match screen followed it. `SKIES_WIDTH` / `SKIES_HEIGHT` still win.

## Less work for the same picture (issue #43, 2026-12-22, branch `local/speed`)

The Deck's stutter in fights had three parts: freezes (the game waits for the emulated drive), stretches at 30 fps
(`SKIES_INTERP_AUDIO` holding the in-betweens while the sound queue is low) and in-betweens shown late. None of it is
solved by a higher clock or by waiting busily; these make the work cheaper. Guest cycles, sound and pictures are the
same as before in every scene compared.

- **Drawing commands** (`hw_gpu.cpp`): a 32-byte burst inside a command that is still arriving is only appended.
- **Generated code**: `dolrecomp-no-reservations.patch` leaves out the reservation clear of every store when the program
  has no `lwarx` / `stwcx.` (this game has none).
- **Single-precision helpers**: `recompcore-gxruntime-single-fast-path.patch`, a short path when the result is a zero or a
  normal single. `tools/sa-single-math-test.sh` compares it with the versions before.
- **The in-between's blend** (`interp60.cpp`): keys are sorted beside their indices, the replay reads the array copies in
  place. A wide shot in the boss fight has 3,400-3,900 draws a frame (2,200 normally) and took 11-12 ms instead of 5-6.
- **The present delay** (`video.cpp`): the first late picture raises it at once. It was counted again only every 30
  pictures, so a heavier scene lost up to half a second of in-betweens. `SKIES_PRESENT_RISE=0`: as before.
- **`SKIES_BATTLE_FILES=1`** (`hw_di.cpp`): attack effects, voices and 96-byte sound headers load without
  the drive's seeks in battles. 60 of the game's 252 scripted battles, 90 s each with it off and on: none froze, about
  the same number of rounds (405 / 409). Ship battles aren't affected (they run in game mode 6, this acts in mode 7).
  In the Deck tuning since 2026-12-23, on every platform since 2026-12-24 (below).
- **`SKIES_LATE_TRACE=1`**: how late each step of a picture ran, what each in-between cost and a fingerprint of its data.

A module built for x86-64-v3 (`DOLRECOMP_LLVM_CPU=x86-64-v3`, C parts with `-march=x86-64-v3 -ffp-contract=off`) saves
a further 2-6% on the game's thread. The Linux packages carry it as a second module per game in `v3/` (v0.95: the USA one only;
`tools/codegen-targets.txt`'s `linux-v3`, `MODULES_V3` in `tools/build-release-linux.sh`), about 38 MB more to download each.
The runner takes it if the processor has x86-64-v3 (`HostRunsV3Modules`, `frontend.cpp`; `SKIES_MODULE_V3=0`: never), and
the usual one if it's missing, cut off or doesn't load. The log's `[cpu] module` line says which. Save states work with both:
`ModuleFingerprint` is made of the game's addresses and code, not the host's. One file with both versions
(`--targets=host,x86-64-v3`) saves nothing, misses the profile and the affine path for its v3 half, and asks CPUID at
every dispatch on Windows.

Deck, boss fight, 16:10, all of it together with that module (3 runs) against the release branch (7 runs): late
in-betweens 3-5 against 33-47, frames held at 30 fps 6-7 against 5-33, freezes over 90 ms 2 against 5, the game's
thread 52-53% against 62-63%.

**The intro hangs with fast loading**, and that is the game's own script: `field/me299a.sct` waits for a 25-frame timer
on an object that a parallel part removes after a 20-frame sleep; only a slow load of `a299a29.mld` between them keeps
the order. The script engine runs only in the field, so a battle can't hang this way. Keep the drive's own speed there.

## Crackles going into a battle and out of it (issue #43, 2026-12-23)

Heard on the Deck by the owner; the earlier tests missed them, as they ran at normal battle speed and mostly on the
world map. `SKIES_SOUND_TRACE=1` (USA; nothing with `--mute`, so set `[DSP] Volume = 0` for a silent run) logs each time the sound ran out, for how long, how much of that the game's
thread worked, the battle's phases, and stretches without a new picture (`[still]`). Deck, through Steam, a random
battle in the Valuan ship from walking to walking again, sound missing before -> now: normal speed 585 -> 0 ms, 3x
978 -> 14 ms.

- **Waiting for the disc was the work.** While a file loads the game asks the drive for its state in a loop, some
  200 cycles a turn, and the Deck needed 22-39 ms for 16 ms of that. `SKIES_LOAD_WAIT=1` (`LoadWait`, cpu.cpp; in the
  Deck tuning): at the loops' heads (`0x801C659C`, `0x801C6EC4`: models; `0x80218D9C`, `0x80219394`, `0x80219538`:
  music and sound banks), a turn that left every register as it was and took as long as the one before is the same
  again until the next event, so whole turns are skipped up to just before it. Not while Start + B + X are held
  (`0x801DBF94` times them). With it on and off: the same cycles, reads, sound and all 24 MB of memory, on the world
  map and in the ship. At 3x and 4x it counts in the emulated processor's own cycles.
- **3x and 4x more than the Deck holds.** They clock the emulated processor up (1.5 and 2), and the step down
  only came after 1.5 s under 95%. `GiveWay` (menu.cpp, every platform): the further the game is behind the clock (8 to
  24 ms, the better of the last two fields, `ThrottleLate`), the slower the battle, down to normal speed; it settles
  where the device just keeps up. A battle's first 0.6 s, black, run at normal speed,
  and on a device that fell behind in the last ten seconds at speed each round works up from 1x to 4x in 0.9 s. World map battle at 3x on the
  Deck: 648 -> 9 ms missing, 2.75x on average. `SKIES_BATTLE_GIVE=0`: as before. A device that keeps up never slows.
- **The picture stood still before the transition**, 0.1 s once or twice: the descriptions of the battle music and the
  voices (`m0458`-`m0465.info`, `stv##.info`), waited for with a jump back of the drive each. `SKIES_ENTRY_INFO=1` (in the
  Deck tuning, on every platform since 2026-12-24) reads them without the seek. The battle starts 0.05-0.1 s sooner, so cycles differ from before.
- **Attacks and victory poses** stopped for 0.17 s for a voice's two 96-byte headers (`152_L.dsp` at an attack, `253_L.dsp`
  at Aika's victory pose), off the world map and in a world map battle loaded from a state. `SKIES_BATTLE_FILES=1` is in
  the Deck tuning now.
- **A skip a second after a tap on the screen** (Gaming Mode): SDL_HideCursor, a second after the pointer stopped, held the
  render worker up for 47-61 ms in `drm_syncobj_array_wait_timeout` (three taps of four, 0.98-1.03 s after the last pointer
  move; nothing else over 26 ms in three minutes). Under Gamescope the cursor now stays hidden but with the menu open.
- **Attacks at 3x and 4x** (video.cpp, every platform): the game waited for its own pictures. At speed a battle draws up to
  120 frames a second; each was presented, held for its time as at normal speed (up to 30 ms), and with three frame slots
  the game stood behind them: sound gaps with the game's thread 70% busy, one of 36 ms with 3 ms of work. Now one picture
  a field is presented, held 8 ms at most, and the others end without a present
  (`recompcore-gxruntime-unseen-frames.patch`). `SKIES_FAST_PRESENTS=1`: as before. Deck at its slow 2.0 GHz, 4x, sound
  missing before -> now with the next item: two scripted boss fights 118 -> 33-36 ms and 92 -> 23 ms, the ship's random
  battle 39-47 -> 0. Left: once a fight, as the first special attack ends and the next files are unpacked.
- **Never 1x during a special attack** (`GiveWay`): the game sets `qol_normal_speed` only at a speed above 1x, so giving
  1x there made it take the special back, which raised the speed again: 60 fps on and off up to 15 times a second, and
  pictures 50-70 ms apart. In boss fights at 4x on the Deck 82-272 switches became 7-9, and 29-35 pictures more than
  50 ms apart in 600 became 1. Count `[interp] frame interpolation` lines and read `[present-pacing]` in a speed test,
  not the sound alone.
- **A battle remembers what the device holds** (`GiveWay`): a quarter less for each second it is behind above 2x, a quarter
  more for each second it keeps up at its most; not below 2x, and not counted before the first command or on the way up
  below 3x. A device that fell behind lately plays the opening shots at 2x, and works up again after a spell or special
  attack too (those play at normal speed). `SKIES_BATTLE_MOST=0`: without it. The Deck's processor saves power while the work
  is light and takes 1-3 s to follow it: after a special attack the game's core went 2.0, 2.8, 3.4 GHz (cycles counted
  with perf). A limit found in the first second and kept for the battle held it at 2x where the round then ran at 2.9x.
- **Left:** 0.5 s of black while a battle off the world map loads its place, and up to 0.3 s without a new picture on
  the way out. The European and Japanese discs had none of the Deck tuning then.

## Six parts of the Deck tuning never acted for a player (2026-12-23)

`SKIES_MUSIC_WAIT`, `SKIES_ENTRY_MUSIC_WAIT`, `SKIES_VOICE_WAIT`, `SKIES_ANTONIO_ENTRY`, `SKIES_MAP_DECODE` and
`SKIES_MODEL_TRIAL` knew their files by their place on the disc. Those places came from save states of the Dolphin build,
which lays an extracted game out anew; after loading one, the files are served there (`DiscAdoptGuestFst`). A normal start
uses the disc's own table, so none of the six ever matched. The tests began with the same states and saw them act.

- They go by file name and the place in the file now, so the layout doesn't matter. From a Dolphin build's state everything
  is as before: the same cycles, reads, memory and pictures.
- The log's last lines have `[tuning] acted: ...`, a count for each part. **Check it in every test of the tuning; a part
  with 0 wasn't tested.**
- `SKIES_DISC_TABLE=1` puts the disc's own offsets into the file table of a Dolphin build's state as it loads, so its scene
  reads files where a player's start does. Use it, or a memory card (`--continue N`), for every measurement.
- The unpacking of the three files (`mapdecode.h`) compared with the game's own code, `SKIES_MAP_DECODE=verify`, with the
  disc's table: 280,358 steps, no difference. (`mapdecode.h` and its switch went out in v0.95.3: the game patch has its own unpacker.)

## The Deck tuning on the European and Japanese discs (2026-12-24)

All 26 switches work on the three discs. What they know of the game (addresses, the call before each wait, offsets off
r13, file sizes) is one row per disc in `standalone/src/tuning_disc.h`, matched with `tools/dolmatch.py`.

- **Same code, other places.** The functions are the same on the three discs, moved. A few files differ in Japan:
  `a099aa.mld`, `mg000.mld`, `stsicon.mld`, `stv00`, `stv01`.
- **The generated code is split every 512 bytes of address**, and a dispatch can end only at such an edge or at the head of a
  loop within a part. The edges fall elsewhere on each disc, inside the unpacker's byte copies too. `mapdecode.h` works them
  out from how far the function moved (`Chunk`, `Checks`) and can begin and end at each. On the USA disc it left an eighth to
  a fifth of the steps to the game's code (an edge inside its 8-byte loop); now it does nearly all of them on every disc.
- **The matrix routine** (`affine.cpp`) has its edge after 40 of its 51 instructions on the USA disc, after 7 on the European,
  and none on the Japanese.
- **Sound headers** (`dsp_wait.h`): some of the streams' names end in `_l.dsp` / `_r.dsp`, on the European disc all 620.
  The wait knew only `_L` and `_R`, so it never acted there, nor for 282 files of the USA disc.
- **Checked** on the PC, each with its counter: unpacker against the game's code, no difference (`SKIES_MAP_DECODE=verify`,
  335,000 steps on the European disc, 329,000 on the Japanese, 336,000 on the USA one); world map battle and return, and the
  first boss, with the waits on and off: same cycles, reads and pictures. Memory is the same but for the game's own time
  stamps in some runs, 1-3 timer ticks apart after the music wait (USA too, v0.95 as well). The USA disc's runs are
  the same as before this change. Matrix routine and `memcpy` per module: 100,000 cases and 200,000 copies.
- **On the Deck** (60 fps, 1x, two runs each; tuning off with the usual module, as v0.95 has these discs, against on with
  the v3 one). First boss: sound missing 108 and 22 ms -> 0 and 0 (Europe), 576 and 482 -> 0 and 0 (Japan); longest still
  picture 3.5 -> 0.35 s and 1.07 -> 0.35 s. World map battle and return: sound missing 464 and 380 -> 0 and 0, 742 and 908 ->
  0 and 1 ms; stills of 100 ms or more add up to 2.4 -> 1.4 s and 2.2 -> 0.9 s; the return comes 5.2 and 5.7 s sooner.
- **To test a battle anywhere:** `SKIES_POKE=@+3:<event>=<stage><battle>000000010000000100000000`, words, event `803473C8`
  (Europe `8034AAE0`, Japan `80346E48`). Battle 2 on stage 3 is the first boss, which loads `mg000.mld`; `ANTONIO_ENTRY` also
  wants map 101.

## Invincible froze a battle at a knock-out hit (2026-12-22, ws44)

With Invincible on, any hit that would have knocked a party member out stopped the battle for good: the picture kept
moving, but no next turn came (battle phase 5, `gBtlPhase` `0x8034733C`). v0.94 does it too. The cause and the fix are in
the ws44 row of `patches/game/README.md`: the game had already decided on a knock-out, waited for a fall that never came,
and kept the unit's bit in `lbl_80347378` set.

- **To reproduce:** start scripted battle 17, 21 or 26 with an early party (`SKIES_POKE=@+2:803473C8=<stage><id>...`, as the
  field script would) and Invincible on. Before: frozen at the first deadly hit. A freeze of this kind shows as a nonzero
  `0x80347378` with nobody acting.
- **Not the same:** the freeze after changing the battle speed in the middle of a round (the save
  `18-retroid-battle-softlock.sav`). There `lbl_80347378` is 0 and another counter, `lbl_80347374`, is stuck at 3.
- **Attacks that kill at once** (Eterni, Eternes, Eternum; Death Strike, Crypt Laser, Death Laser, Moonstone Blast) still knocked a member out: they set HP to 0 without any damage. Before them the game rolls against
  the target's resistance to them, and 0 means never. While Invincible is on, `WriteNoSuddenDeath` (`menu.cpp`) keeps that 0 for members on their feet; the game puts its own number back at each round's end. No new game file.
- Not in story battles 6, 18 and 26: an enemy has 9,999,999 HP and Run is off, so only the party's fall ends them. After 18 and 26 the story goes on. 6 is Galcian standing on the map (`me107d`): a Game Over, with Invincible too, as before.
- No other story battle is meant to be lost: every other enemy has 72,818 HP or less, and no battle has a limit of rounds.
- Log, once a fight: `[invincible] attacks that kill at once: never (4 members)` or `a fight to be lost`. **[not run]**

## Attacks without a freeze on every platform (2026-12-24)

Off the Deck most attacks, spells and special attacks stopped the picture for 0.17-0.34 s, a few times a round: the game
waits, drawing nothing, for the two 96-byte headers of a streamed sound (`b7025300_L.dsp`, `ko0023_r.dsp`), each a jump
of the emulated drive. Two or three stops of about 0.1 s more came just before a fight and at the end of a round
(`m0460.info`, `stv##.info`). `SKIES_BATTLE_FILES` and `SKIES_ENTRY_INFO` already took both away, in the Deck tuning only.

- **On by default now**, for the three discs `tuning_disc.h` knows (Rev 0). `=0`: the drive's own timing. They no longer need
  `SKIES_DI_BATTLE`, which also changes the world map's battles and stays the Deck's (`s_fight_files`, `hw_di.cpp`).
  The list of files is the same as before: scripts and models keep the drive's timing.
- **Turning the Deck tuning off** no longer brings these stops back.
- **The sound starts when it did** (2026-12-26): the two fast header reads now leave the emulated drive at the file, as the slow ones
  do. Without that the sound's first piece, which the picture doesn't wait for, paid for the jump, and an attack's sound started
  about 0.1 s later against the picture. Header to sound for Pirates' Wrath (USA): 92 ms with the drive's timing, 171 without
  this, 96 now.
- **Did they act?** The log's last lines have `[tuning] acted: ... entry info 2, attacks 17`, on every platform and with the
  Deck tuning off too: how many reads each switch made faster (`SKIES_ENTRY_INFO`, `SKIES_BATTLE_FILES`). After a fight
  both are above 0; 0 with `=0`, or on a disc other than Rev 0. On the Deck a world map battle counts under `battle`.
- **To measure:** `SKIES_SOUND_TRACE=1` with `SKIES_DI_TRACE=1`: each `[still]` beside the reads in it. It is game time, so a
  fast PC shows a slow device's stops too. To hold a command: write the party's records every frame, `SKIES_POKE` without
  a time, type and id at `80309174` + 0x20 a member (USA; 1 = spell, 2 = special attack).
- **Left:** entering and leaving a battle, 0.3-0.8 s behind a black picture. On the Deck (60 fps, 1x and 3x, seven fights)
  no stop within an attack was over 72 ms; the longest was Pirates' Wrath, the game's own work (gone with ws45, below).

## Pirates' Wrath stopped the picture for 70 ms (2026-12-24, ws45)

The game's own work, so the console has it too, the same on the three discs. The effect commands `MOVE MODEL` and
`PUTMODEL EX` can break a model into pieces, and the search for each corner's position started at the beginning of the
vertex list every time: 3,492 corners, about 561,000 steps, all in one frame (33 ms of console time). The cause and the
fix are in `patches/game/shatter.c` and the ws45 row of `patches/game/README.md`.

- **To reproduce:** hold special attack `0x26` in Vyse's battle record (`SKIES_POKE`, `80309174=0000000204000026` on the USA
  disc) with `SKIES_SOUND_TRACE=1`: one `[still]` of 69-70 ms about 14 s into the move. With ws45 there is none.
- **Same result, less time:** old and new machine code agree on 4,000 random models a disc. In the game every picture up
  to the end of the move is the same. After it some differ on the USA and European discs, only because the lost time
  is gone: with 30 or 38 ms of idle work put back at that moment, all pictures are the same again (640 and 782).
- **Older save states:** the runner puts the DOL's code back after a load (`CpuRestoreBootDol`), and ws45 moved nothing, so a state
  made with ws44 in the middle of the move gets the fix too (checked on the three discs).

## A state from another version: the first picture, and what the state was in the middle of (2026-12-26)

After a load the runner puts the DOL's code over a state's older code (`CpuRestoreBootDol`), and with it the patch's data below
0x80003100. That put these back to their defaults too, in every version so far:

- **The picture's shape as applied** (0x80002A08-A17; `factor`, 80002A14, is 1.0 in the DOL). The patch writes it at the end of a
  picture, so the first one after the load drew full-screen parts (shadows, fades) and the HUD for 4:3 in a 16:9 scene: one flash
  of red and green in a town.
- **"A ship battle is running"** (80002BA8) and battle speed's counts (80002B9C-BA7): battle speed and the Invincible refill were off
  until the battle's next phase, and an auto-save could be made in it.
- **The running cutscene shot** (80002BE0-C17): its sides and zoom until the next camera command. Read from the code, not seen.

These words now stay the state's own, when the state and the DOL both have a patch of version 0B (every release from v0.91.0; all
three discs have them at the same places). The menu's picture settings go in right after (`MenuApplyPicture`).
Checked with states made by v0.95.0 (USA): town, world map and fight, 16:9: the first picture is right, the compared later ones are
the same as before; ship battle: 80002BA8 stays 1.

## Back to the world map after a fight: 1.5 s of black for the drive (2026-12-24)

From a fight back to the world map the picture is black twice while the game does nothing but wait for the drive: before the
EXP screen (its paper, then the map's script, camera, entry and sky files) and after it (the sound banks the script asks
for). The Deck tuning took little of it away: it knew the files of one story stage (`me099e`), and its window closed before
the music came. `MapReturnRead` (`hw_di.cpp`) loads these files without the drive's jumps, on every platform, by kind of
file, so for every story stage. `SKIES_MAP_RETURN=0` gives the drive's own timing back; `map return N` in the log's
`[tuning] acted` line counts the reads.

- **Stops over 100 ms of one return, stage h, card start, Deck tuning off** (USA / EU / JP): 1,413 / 1,542 / 1,538 ms before,
  328 / 350 / 327 ms with it. Stage h asks for its banks in another order than the rest, so test there first.
- **Stages run with a fight and a return:** c to m and o to q on the USA disc, e, h, j and k on the other two. Not covered: a (the
  forced fight hangs there with the rule off too) and b.
- **After a ship battle** (a map of its own, 500 to 599) the map's pieces are waited for as well: EU 2,421 ms before, 426 ms with it.
  The victory music's stream there now starts without the drive's jump too, as after other fights.
- The map's first pictures are the same with the rule and without.

## The start of a battle: black while the drive jumps (2026-12-24, ws46)

The picture is black while the game loads a battle. On every platform two rules in `hw_di.cpp` now load the entry's own
files without the drive's jumps, by kind of file. The log's `[tuning] acted` line counts both.

- **Ship battles** (`ShipEntryRead`, `ship entry N`, `SKIES_SHIP_ENTRY=0` off): maps 500 to 599, from the read of the map's script
  to the last file of the entry. Part of the wait was the game's own work, a slow search for textures by name: game patch ws46
  (`patches/game/texture_list.S`, the ws46 row of `patches/game/README.md`).
- **Ordinary battles** (`BattleEntryRead`, `battle entry N`, `SKIES_BATTLE_ENTRY=0` off): only the icons (`stsicon.mld`) and the arena
  (`s###.sml`, `s###.sst`). The fighters load behind the camera's opening move and keep the drive's time. The Deck tuning did
  this already.
- **Stops, Deck tuning off** (USA / EU / JP): ship battle `me550a` 1,514 / 1,558 / 1,511 ms before, 1,095 / 1,090 / 1,082 with the game patch,
  366 / 367 / 365 with the rule too. Ordinary battle 553 / 535 / 556 ms before, 178 / 177 / 177 with it.
- **Fights a script starts** first read the story fights' table (`epevent.evp`), a jump of 157 to 159 ms; it is in the ordinary
  rule now. Longest stop at the start of a boss fight: 343 / 356 / 345 -> 187 / 186 / 186 ms.
- **The fighters' files** cost five pictures each however fast they were read: game patch ws47 (`patches/game/battle_load.S`, the
  ws47 row) takes a file and asks for the next in the same picture. World map 53 / 58 / 58 black pictures before, 29 / 32 / 32 with it.
- **The way back from a story or dungeon fight** (`BattleReturnRead`, `battle return N`, `SKIES_BATTLE_RETURN=0` off) had the
  same waits as the way back to the world map (above): the EXP screen's paper, the scene's script, a dungeon's fight tables
  (`a###?.ect`, `.enp`) and the scene's camera; behind the EXP screen, black again, the sound banks the script asks for in
  its first pass. The rule ends with the scene's first picture (`DiPicture`: field state 8), so later music keeps the drive's
  time. After the first story battle 332 + 79 + 80 / 335 + 78 + 87 / 329 + 90 + 80 ms before, one stop of 182 / 202 / 182 with
  it. A random fight in me111b: one stop of 180 / 203 / 180, then 69 for the music, which took 291 / 294 / 275 before.
- It also ends as soon as the game is in neither field nor fight. The game's own reset (B + X + Start) in a fight left the rule on
  until a new game's first scene: that came 0.4 s sooner than with the drive's own time. The USA disc went on, but that intro is known to
  depend on the drive's time. **Every state the host keeps beside the game's memory needs an end for the game's own reset.**
- **Checked:** all module chunks match on the three discs, and a new game (260 s) goes through the first battle and on. All other
  stops stay the same to the millisecond. In 75 s of play with a fight the entry rule touched 9 of 228 reads.

## 60 fps: pieces of the map torn apart in fast camera moves (issue #24, 2026-12-24)

Reported as jumping railings on Tenkou Island. When the camera swings fast (into first person, a quick turn) new pieces of
the map come into the picture. The map's railings, roof tiles and floor edges are alike, so a new piece was paired with
another piece. The motion check found no better partner and let the pairing stand. The blend of the two then shrank, which
counts as a figure turning round (`Collapses`), and that holds the texture's whole group: the previous frame's place in the
first half, the current one's in the second. At 60 fps the group was a whole frame ahead of the floor beside it.

- **Now** a piece without a true partner moves with its object, if the partner is another piece's by the motion, or is
  further off than the piece's size, or if the blend would shrink (`strays`, `moving_past` in `interp60.cpp`).
- **Only truly rigid objects** (`Moved::rigid`: the typical miss of the fitted motion is at most 0.05% of the distance, and
  the turn less than 20 degrees). Two wider rules were tried and dropped: one squashed Vyse flat when he turned round in a
  frame, the other moved his hands and boots with his body while he ran.
- **The fit is sharpened** when it isn't exact: drop the worse half, fit again. In the fastest frame so many pieces had a
  wrong partner that the map didn't count as rigid.
  The sharper fit counts only if it stays within the first one's tolerance at every point. Without that, objects of about
  100 points settled on a motion turned by 180 degrees (a white streak on the ship's bridge, `me035a`; the water of `me019a`).
- `SKIES_INTERP_NEW_PIECES=0` turns it off; `new pieces` in `SKIES_INTERP_STATS=1` counts them.
- **A part that was there before isn't new (issue #60, 2026-12-30).** In the burning forest (`me241a`) the arm of De Loco's ship turns while the ship moves.
  Its strips don't follow the ship, so they were taken for new pieces and moved with it: loose pieces beside the arm.
  - The game patch's numbers don't exist there. The game draws everything a script moves, the player and people without asking whether a model is in the picture, and the patch counts at that question.
  - But before a model's strips the game notes where its corners are, on every disc (`Models` in `interp60.cpp`). Of the ship's 138 models no two share a place.
  - The same strip of the same model keeps its partner, if the object drew that model once in both pictures. All else goes by the rule above; nothing is paired by it.
  - It also keeps its own old place. Before, a strip that doesn't follow the object could take that of an alike one near by: a plate's dark back got its light front's. Seen dark only with `SKIES_INTERP_T=0`: at any later position the front lies nearer (light at 0.5 **[run]**).
  - `SKIES_INTERP_SAME_PIECE=0` turns it off. `SKIES_INTERP_PIECE_LOG=1` logs the game's words and the names (`[piece]`).
  - **[run]**, that shot, on against off, the game's own pictures equal: Pocket 5, USA, `SKIES_INTERP_T=0`: 47 in-betweens differ, all better, no wrong point left at the arm. Thor, Europe: 47 of 47 at 0,
    and 46 of 235 differ at 0.5, all better. Thor, Japan: 55 of 55 at 0. Tenkou Island, Maramba, two fights and two towns: no in-between differs, at 0 and at 0.5.
  - **[run]**, its cost, Pocket 5, three runs a side: planning 2.07, 2.16, 2.03 ms without, 2.01, 2.15, 2.00 with; in a town no slower either. **[not run]:** the cost in a fight; Windows, macOS.
  - **[run]**, Linux, that shot at 0 on three discs, no pictures compared: every draw named (688 in 129 pieces, Japan 690 in 130); 470, 566 and 1,376 draws not taken for new ones (USA, Europe, Japan),
    with `SKIES_INTERP_SAME_PIECE=0` none.
- **To reproduce:** Tenkou Island (`me020a`), camera turned left three times, then Y; the in-between at the default blend
  position. The strict tests (`SKIES_INTERP_T=0` and `=1`) don't show it: both ends are right, only the middle is wrong.

## 60 fps: smoke that flickers (issue #24, 2026-12-24)

Seen over the burning port (Ramirez, the reporter's slot 5): at 60 fps puffs of dark smoke were missing in some in-betweens.

- **Cause:** a puff is a square that turns as it rises, and the puffs of a fire share a middle. Draws of a kind are aligned by
  distance, and since 2026-11-23 that was the distance between their mean vertices. When one puff went and another came, the
  count stayed the same, each middle was near its neighbour's, and every puff was paired with the next one. Halfway between two
  squares turned by different angles the square shrinks to nothing.
- **Now** shapes of up to four vertices are compared by all their corners. Bigger ones keep the mean vertex.
- `SKIES_INTERP_CORNERS=0` gives the old rule back (the number is the most vertices a shape may have for the new one).
- **Measured** on the reporter's state, 173 in-betweens, the brightness of 16x16 blocks outside the range of the two real
  pictures around them: mean 44.2 -> 11.3, worst 558 -> 50. What is left is a flame that ends between two pictures.
- **Checked:** 51 places on three discs, real pictures the same everywhere; one in-between changed visibly, for the better (a
  house's lower floor in `me002a` had been shifted). The pyramid's flames are the same to the pixel. No measurable cost.

## 60 fps: a picture between two camera shots (issue #24, 2026-12-24)

- **Seen:** at many camera cuts in cutscenes one in-between mixed both shots: a view that isn't in the game, with people in
  places where they never stand. In Vyse's house (`me002a`) at both ends of Fina's close-up, in the throne room (`me230a`)
  from the Empress to the whole room.
- **Cause:** a cut was found by the camera's turn, and that was guessed from the largest objects drawn. In a small room the
  guess can take something else for the room and see no move at all. Cuts that hardly turn were missed too.
- **Now** (`interp60.cpp`) the game's own camera decides in towns, dungeons and cutscenes: the eye and the angles of the
  field's camera manager (`tuning_disc.h`, `camera`, per disc), noted with each picture. A cut gets no in-between; the real
  picture stays for that one step.
- **Limits, from a log of every picture** (`SKIES_INTERP_CUT_LOG=1`; the move is a part of the mean distance of what is seen):

  | five scenes | turn in one picture | move |
  |---|---|---|
  | 61 cuts, each from a camera that stood still | 0 to 180 degrees | 1% to many times |
  | the smallest of them | 14.1 degrees with 5%, 5.0 with 20%, 0.5 with 140% | |
  | all other pictures | 1.8 degrees at most | 6% at most |

  Walking through Sailors' Island on the Steam Deck with every camera control (1,188 pictures): 8.6 degrees and 5% at
  most (the swing into first person), no cut found.
  From a still camera more than 5 degrees or 15% is a cut. While the camera moves it takes 18 degrees or 30%, and four times
  the step before.
- Battles have another camera: there the guess stays, now also for a camera that stood still and moved the picture by more
  than 30% without turning (`SKIES_INTERP_CUT_MOVE=<percent>`, 0 = off). It adds no cut in a world map fight.
- `SKIES_INTERP_GAME_CAMERA=0` is the guess everywhere.

## The game's packed files: unpacked with about a third of the work (2026-12-24)

- **What:** 3,633 files on the USA disc are packed: scenes, scripts, battle backgrounds, fighters, attack effects. The
  game unpacks them byte by byte, 29 to 47 instructions for each byte, up to 128 KB in one go. Nothing else runs then.
- **Now** (`patches/game/unpack.c`, ws50) the same work stays in registers. It is part of the game's code, so it helps
  every platform and all three discs.
- **Same result:** all 10,948 packed files of the three discs give the same bytes, the same loader fields after every
  piece and the same reads. So do files cut short at random places and random data.
- **The longest stop at a battle's start**, same program, only the game's code differs (time in the game, USA disc):

  | | before | now |
  |---|---|---|
  | a story battle (background `s074`) | 182 ms, then 56 ms | 109 ms |
  | the largest background (`s086`) | 444 ms | 228 ms |
  | a battle on the world map | 125 ms | 81 ms |

- **During big attacks** (Counterstrike and Epsilon Mirror, 1.2 MB of effects) single late pictures of 40 to 50 ms: four
  before, two now.

- The Deck tuning's `mapdecode` rule looks for the old unpacker, so its counter stays 0 with this build. It isn't
  needed any more. (Gone since v0.95.3.)
- A save state made in the middle of a load doesn't go on right in an older build.

## A battle's start: no wait for copies out of sound memory (2026-12-24)

- **What:** the game keeps 16 battle files in sound memory and fetches some of them at a battle's start. For each one it
  stands still until the copy is done: 38 ms for `jouchu.mlk`, 12 and 19 ms for others. Nothing else happens then.
- **Now** (`hw_dsp.cpp`) such a copy ends 16 times sooner, only while the game waits for it: a copy to main memory with the
  game's "done" flag at 0 (`tuning_disc.h`, `sound_copy_done`, per disc). All other copies keep their time.
- **Stops at the start of the scripted battle** (USA, before the faster unpacker):

  | | stops over 50 ms |
  |---|---|
  | off | 295, 187, 61, 56, 76 ms |
  | on | 295, 182, 56 ms (14 copies) |

- `SKIES_ARAM_FAST=0` turns it off; the `[tuning] acted` line counts the copies ("sound memory").

## Cutscene shots: the zoom came one picture early (2026-12-24)

- **Seen:** at the start of a shot framed for widescreen the last picture of the shot before jumped closer; at its end its
  own last picture jumped back and showed the edge the zoom hides. One picture (1/30 s) each time, in every version with
  framed shots.
- **Cause:** in each frame the game moves the camera first and runs the scene's script after it. The script's camera command
  shows in the next picture; our zoom was set at once.
- **Now** (`cutscene.c`, ws51) the zoom is set at the end of the frame, for the same picture as the camera.
- The scripts' "stop" command ended the zoom too, a picture before the cut. It leaves the camera where it is, so it is
  ignored now.
- When a shop's talk ends the field camera takes over without a camera command, in the same camera mode. The zoom now
  also ends when the camera isn't the scripts' any more. Seen on the Steam Deck leaving the item shop: before, the whole
  town stayed 1.37 times closer.

## 60 fps: uneven pictures on the world map (2026-12-24)

- **Seen** in the presents' real times (`[present-pacing]`): on the world map a picture stood 33 ms instead of 17 about once
  a second. v0.95.0 and later builds alike, never in a village.
- **Two causes, both already solved for the Steam Deck only:**
  1. The console's picture clock (VI) lost time whenever the game's code ran past one of its steps: 59.4 fields a second
     on the map for 59.94. `SKIES_VI_CARRY` makes up for it.
  2. A game picture finished just after a field got three fields and the next one only one. `SKIES_INTERP_RECOVER_FIELD`
     shows the late in-between in the field it missed.
- **Now** both are on everywhere; `=0` turns each off.
- **The first alone, on an AYN Thor** (USA, 60 fps, off / on / on / off):

  | | off | on |
  |---|---|---|
  | world map, 60 s: fields a second | 59.43 | 59.98 |
  | world map: pictures over 25 ms, with loading | 56, 54 | 32, 32 |
  | ship battle, 34 s: pictures over 25 ms, with loading | 37 | 20 |
  | sound gaps | 0 | 0 |

- **The same on a Retroid Pocket 5**, with the time each picture reached the screen (Android's compositor, 52 s on the
  world map):

  | | both off | carry only | both on |
  |---|---|---|---|
  | fields a second | 59.43 | 59.98 | 59.98 |
  | pictures that stood two refreshes, Pocket 5 | 50 | 29 | 14 |
  | the same on the Thor | 48 | 29 | 12 to 14 |

- On a Mac the second setting almost never acts (the present delay is 0 there) and does no harm.
- **The rest of it, and why ws52 made it worse:** a world map frame needs about 15.3 of the 16.7 ms it has (one retrace of
  the emulated processor's time). One that runs over stays for three fields and the next for one. ws52's code adds 0.2 ms
  to a frame there and its wider edge 0.3 ms: 49 such frames in 40 s where ws51 had 20 (Mac and Pocket 5 in 60 s: 70 and
  30, the same on both, as it is the emulated processor's time and not the device's).
- **Now** the emulated processor runs at 1.2x on the world map in the 60 fps mode (`menu.cpp`, `g_overclock`; nowhere
  else, not at the faster field speeds, which have their own). USA, 40 s of steering by clock:

  | clock | 1 (ws51) | 1 (ws52) | 1.05 | 1.1 | 1.2 |
  |---|---|---|---|---|---|
  | frames with three fields, of 1,170 | 20 | 49 | 11 | 6 | 0 |

  Japan, 31 s: 41 -> 0. Europe, 31 s: 10 -> 7, all seven in the first 4 s while the map still loads.

- **The same game:** as many frames, the same pictures (18 of 18 compared), the same amount of recompiled code run.
  Fights roll once a frame, so they come as often, if not always at the same moment (the same in 4 of 5 runs).
- While the game waits for a file or for music the clock goes back to 1 (`g_overclock_yields`), as those waits are only
  folded there. `SKIES_MAP_CLOCK=1` turns it off, another number sets it.
- **To count:** `SKIES_INTERP_TRACE=1` logs `retrace 3 of frame N: held`, and each frame's end in game time.

## 60 fps: characters fell apart in a battle's fast camera swings (2026-12-24)

- **Seen:** when the camera swings in battle (20 to 49 degrees in one picture), the in-between showed arms and legs beside
  the body of a character coming into view, and the deck where it only is a picture later.
- **Why it wasn't seen before:** the guess for camera cuts took these swings for cuts and drew no in-between at all, so
  they ran at 30.
- **Cuts in battle** now come from the battle's own camera (`NoteCamera`, `tuning_disc.h` `battle_camera`): another
  attack's or spell's camera took over with a turn over 5 degrees or a move over 15% of the distance, or a move over 15% that stands out
  from the step before. Measured: swings stay within 10%, cuts move by 16% or more.
- **The camera's motion** between two pictures is now taken from the game's own two view matrices (battle: `battle_camera`
  +0; elsewhere the matrix stack's bottom, `view_pointer`). Before, it was fitted from the biggest object drawn. That was a
  character in the battle's slow opening move, and failed when only a few map pieces were found again.
- **Parts coming into view:** the game leaves out a character's parts one by one at the picture's edge. In a swing most of
  them are new, and alike strips were paired with the wrong ones. Where the camera's motion explains how most of an object
  moved (turns over 3 degrees), such parts now follow that motion.
- **Test:** `SKIES_INTERP_T=0 SKIES_INTERP_STRICT=1` must give the picture before. Of the boss fight's 490 in-betweens the
  big misses are gone (580: half the picture was black). What is left are spells whose colours change at once. The other two discs: 35% (Europe) and 21% (Japan) fewer
  wrong pixels in the same fight. The town (698) is the
  same as before to the pixel. A world map fight (604) has 12% fewer wrong pixels. In the house 3 of 613 differ (54 pixels at
  most), in the throne room 1 of 444 (a name plate goes away).
- `SKIES_INTERP_GAME_CAMERA=0` turns off the cuts and the motion from the game's camera, `SKIES_INTERP_LIMBS=0` the last part.

## Launcher settings page on Android (2026-12-24)

- With a large font or display size the tabs were cut off and boxes stood outside the panel. The tab row scrolls now, long
  rows stay inside, and the buttons at the bottom stack when they don't fit (`recompcore-android-settings-narrow.patch`).
- The launcher's line below the buttons ("This game was imported by an older version ...") ran under the picture: it was as
  wide as its column, so its `maxWidth` didn't count. It wraps now (`recompcore-android-launcher-message-width.patch`).

## 60 fps: the pieces at the picture's edge, and which piece is which (2026-12-24, game patch ws52)

- **Missing pieces at the edge.** The game leaves out every model outside the picture (`fn_80288C68`). An in-between of a
  turning camera shows a strip that is in neither picture's list. While the camera turns (0.1 to 50 degrees a picture)
  the frontend now asks for a wider test: half the last turn on each side, at most 1.6 times as wide (`WidenEdges`). Standing
  still, and at 30 fps, the test is the game's own. What is really shown doesn't change: the real pictures are the same to
  the pixel in every test.
- **Which piece is which.** Two fighters of a kind are one object with the same models and textures. When a part came
  into the picture or left it, the others were paired with the wrong fighter's. The game patch now numbers the models as each
  task tests them (`ws_part`), and pieces are paired by that number first (`Prim::part`). A piece only one picture has never
  pairs with another; it moves with its object.
- **A whole kind of piece unpaired.** Pieces with the same texture were lined up together even when they belonged to
  different objects. When half of them or more belonged to an object the last picture didn't draw, the "usual distance" was
  endless and none of them were paired: a deck's railing stood a picture ahead of the deck. Each object's pieces are lined up
  by themselves now (`SKIES_INTERP_BY_OBJECT=0`: as before).
- **Test** (`SKIES_INTERP_T=0 SKIES_INTERP_STRICT=1`: each in-between must be the picture before; USA, in-betweens that
  differ, and wrong pixels):

  | Scene | Before | Now |
  |---|---|---|
  | turning in first person (Tenkou Island) | 20 of 244, 1,907 px | 1, 24 px |
  | boss fight | 167 of 528, 1,231,547 px | 153, 1,157,525 px |
  | world map fight | 291 of 610, 3,226,690 px | 275, 3,197,750 px |
  | house | 0 of 652 | 0 |

  What is left are spells whose shapes and colours are new in every picture. (Later: mostly the trails below.)
- **Cost on a Steam Deck** (four runs each, processor time): 0.9% more in a fight at 60 fps, 0.7% while turning, nothing at 30.
- `SKIES_INTERP_EDGE=0` and `SKIES_INTERP_PARTS=0` turn the first two off.

**A character that has just faded in (2026-12-26).** While it fades it is drawn from recorded blocks, each strip twice; solid
it is drawn directly.

- One block holds the whole character. Its model's number was asked when the recording began, before any model: always 0.
- In the picture where it turns solid nothing paired by number, and strips went to others of the same character: an enemy
  close to the camera was missing in one in-between (83 of his 179 strips were paired wrongly).
- Now the number and the model are noted at each burst while a block is recorded, and a character that turns solid (or begins
  to fade) finds its models again by the model and by where the camera's motion puts them. `SKIES_INTERP_FADE=0`: as before.

## Widescreen: what goes to the screen and back (2026-12-24, game patch ws52)

- `njProjectScreen` gives a point's place on the screen. Drawn in 2D from there, x must be in HUD units
  (`ws_project_hud`). Turned back into a 3D point (`fn_800A1EB0` -> `fn_801DCDC0`, its exact inverse), it must be left alone.
- All callers were read once. Wrong ones: the boards of `fn_800B522C` and `fn_800B8028` were squeezed though they go back to
  3D (a third too far out); the world map's name plates and the ribbons of light were not, though they are drawn in 2D
  (three quarters of the way).
- **Seen:** the name plate (Crescent Isle) now has the island's distance, as at 4:3. The boards and the ribbons are known
  from the code only: Yeligar's Voltigar and Obispo's Squid Ink are the same to the pixel before and after.
- **Force a ship enemy's attack in a test:** its plan is at the pointer in `80347048`, 0x14 bytes a phase. Poking
  `FFFF0000 0000000S FFFF0000` into the first four before the first commands makes it use weapon S in each phase of turn 1.

## 60 fps: trails (2026-12-25)

- **What a trail is.** The game makes a task per picture that draws the moving model once more, stays where it was made and
  fades (`8004B458`; Europe `8004B6C8`, Japan `8004B4A8`): the fans of blades of Vigoro's Irnagun, weapon swings. The new copy
  is made one step ahead of the model.
- **The fault.** Every older copy paired with itself. The newest had no picture before, so an in-between drew it where it
  stands, ahead of its star, 30 times a second.
- **Now** it comes out of the copy made before it: the nearest one within the model's own size, with the same draws in the
  same order (`SKIES_INTERP_COPIES=0`: as before).
- **Fast stars** (2026-12-25). Irnagun's falling stars go 7 to 14 a picture and are 3 to 5 in size, so the copy before was too
  far away for that, or another star's was nearer: 501 of 889 new copies in a minute of the fight had no partner. Old copies stand still, a
  step apart, so the one before is halfway between the new one and the one before that. 25 or so are left, a trail's first
  two. The game's own pictures are the same.
- **A model that starts or ends a fade** (2026-12-25) is drawn twice, back faces and then front faces, and once at full
  strength: 17 draws become 34. Both halves are the same strips in the same order, so both take the old ones as partners.
- **Test** (`SKIES_INTERP_T=0`: each in-between against the picture before; Irnagun): USA 43 in-betweens closer, 5 a little
  further off (thin slivers of a copy that now lies on another); Europe 49 and 5; Japan 10 and 2 (a shorter run). The real
  pictures are the same, and so is a scene without trails.

## The game's memcpy and heap search (2026-12-25)

- `80005520` (the same on the three discs) copies byte by byte, and a module hands control back every 256 cycles: 64 bytes a
  time. Each recorded display list copies the GX state twice (`0x4F8` bytes each), so a model broken into 1,164 triangles copied
  3 MB a picture.
- `copyloop.h` does whole dispatches of its two loops at once: the same bytes, registers, cycles and number of dispatches,
  and never past the next event. Nothing in the game or the modules changes.
- The heap looks for the best-fitting free block by walking its whole list (`80005BD0`, the same on the three discs), once
  per triangle of a model that breaks apart: 3.7% of the game thread's time in the heavy part of Pirates' Wrath. The same
  way: whole dispatches, but for the one that comes to the list's end. It reads memory only.
- `SKIES_COPY_LOOP=verify` lets the module do each dispatch and compares: Pirates' Wrath on each disc, 4,836,598, 4,565,418 and
  6,807,858 of them (10,732, 381,138 and 380,838 of the search), none different; 9.9 million on an ARM Mac, copies only.
- A PC, Pirates' Wrath: 14 to 21% less of the game thread's time in the second after the model breaks, about 5% less over the
  whole fight (two runs each, on a busy machine).
  `SKIES_COPY_LOOP=0` turns it off. The log's `[copyloop]` line counts.
- Its bookkeeping must stay out of `RunCpu`'s loop: millions of dispatches a second pay for every line there. All its
  addresses are in one page (`copyloop::PAGE`), so any other dispatch pays one compare; what the module does itself at
  one of them goes through `DispatchCopy`. Town, 29 s, five pairs of runs each: the first version cost 1.2% of the
  game's thread, this one takes 2.9% less than it and 1.7% less than before the copy loop. The same dispatches and cycles.

## The matrix routine everywhere (2026-12-25)

- `PSMTXConcat` is the largest single function of the game's thread: 5 to 8% in a town, a fight and on the world map. Its
  faster version (`standalone/module/affine.cpp`) was for the Steam Deck's tuning only. It gives the same bits, flags and
  cycles, so it is on by default now, and `tools/android-ws-build.sh` links it too (NEON). `SKIES_AFFINE=0` turns it off.
- The linkers of Windows and macOS have no `--wrap`. There the function gets the name `__real_...` in the one object that holds
  it (`tools/module-win.bat` with llvm-objcopy, `tools/module-macos.sh` with a few lines of Python), and `affine.S` takes the
  old name. The object's own calls follow the new name, as with `--wrap`. If the function isn't there, the build stops.
- Not on processors without FMA: there it runs the old one (until v0.95.3, *Less work for processors without FMA*). On Windows the check is `cpuid` and `xgetbv`:
  `__builtin_cpu_supports` needs a library that the module doesn't link.
- Windows and macOS, `tools/sa-affine-test.cpp` on the three discs: 100,000 of 100,000 the same. In the game: the same
  dispatches and cycles with it and without.
- Gain (2026-12-26): Windows, no window and no speed limit, USA, four runs each: 9% less time in a town, about 4% in the second
  scene (there the runs overlap). An M4 at normal speed, the game thread a picture: 0.21 ms less in a town (2.8%), 0.13 ms in a
  fight (1.7%).
- NEON: a plain multiply first, then fused steps, in the module's order (`-ffp-contract=off`, so nothing else is fused).
  Flush to zero is on in the game and must be accepted; inputs outside 2^-40 to 2^40 go to the old routine, so no step
  comes near a denormal.
- Two more since ws55: a matrix times a vector (`PSMTXMultVec`) and the copy of a matrix (`PSMTXCopy`), same rules, the
  addresses of all three in `tools/module-routines.sh`. `SKIES_AFFINE=product` turns only these two off.
- `tools/sa-affine-test.sh`: 100,000 cases the same on each disc, half of them with flush to zero. With `NDK=...` it builds
  the test for Android and runs it on the device.
- In a running fight (34 s, each disc): the same cycles, dispatches and pictures with it off and on. (The crystal effect of
  Vigoro's fight differs in 1 to 3 pictures between any two runs, off or on.)
- A PC, Pirates' Wrath: 6 to 12% less of the game thread's time in the heavy second, 4% over the whole fight.
- The time slice's counters are in the generated functions' second argument, behind 5 words on x86-64 and 64 elsewhere
  (`FunctionEmitter::chainType`); `standalone/module/chain.h` has their places. The first ARM version (`f8d1ee2`) used the
  x86 ones; the unit test on a phone stopped at its first case. Run that test on a device after any change here.

## Scalar floats inline (2026-12-25)

- Every `fadds`, `fmuls`, `frsp`, compare and conversion was a call to an exact helper (`cpu_interpreter_float.c`): 5 to 8%
  of the game's thread in the helpers alone, plus the calls. `dolrecomp-usual-floats.patch` puts each one's usual case into
  the generated code: the same host operations in the same order, a result that is a zero or an ordinary number, the class
  bits, FI and FR as the helper leaves them. Anything else (NaN, infinity, tiny results, a tie of a fused single, the first
  inexact result) branches to the helper, which starts from the unchanged state.
- USA module without a speed profile, three pairs of runs each, the game thread's time: town -11.7, -14.2, -9.3%; fight
  -6.3, -7.5, -7.2%. The same cycles, dispatches and pictures (156 and 186).
- `tools/sa-float-test.sh`: 600 random sequences against the longer code (`DOLRECOMP_LLVM_FLOAT=reference`), the whole CPU
  state after each: no difference in millions of runs on x86-64 and x86-64-v3. `NDK=...` runs it on an Android device; on a
  Mac it tests the Mac. It found one trap: with invalid operation exceptions on, a refused operation keeps its old value,
  so its register is not proven to be a single (`provenSingle`). This game never turns them on, on any of the discs.
- `ps_sum0/1` keep whichever of two different NaNs the compiler puts first, as before; the test leaves them out.
- The code cache's key has the float mode in it, so old objects are not used again.
- The functions changed, so the speed profiles (`pgo/*.profdata`) must be recorded again before a release build.

## The model vertices' loop (2026-12-25)

- `fn_802A21C4` turns a model's vertices (position and normal, 24 bytes in and out) by the current matrix: 4.5% (its loop)
  of the game's thread in a town, 3.6% in a fight. The loop is the same 32 instructions on the three discs (USA 802A227C,
  Europe 802A4C4C, Japan 802A1D2C), found by a fingerprint of its code.
- The module leaves it every 256 cycles, after 8 vertices, and the host dispatches its top again. `vertexloop.h` does those
  dispatches: the same registers, memory, FPSCR class and cycles, never past the next event. No linker trick, so it is there
  on every platform and with every module. A dispatch that begins inside a routine ends at its return, so a call's last one
  (the vertices left, the saved registers from the stack, the return) is done whole too. Japan's module has a slice end in
  the routine's end, reached with exactly eight vertices left: that one stays the module's, as does the start of a call.
- The module's order of steps. On ARM the fused steps are NEON's; on x86-64 they are done in doubles with SSE2, so any
  processor will do, and a sum that lies half-way between two singles goes to the module. So does any number outside
  2^-40 to 2^40 but zero. That range has no room: with a wider one a sum could be a denormal.
- `SKIES_VERTEX_LOOP=verify`, Pirates' Wrath: 790,996 dispatches on the USA disc, 690,932 on the European, 987,154 on the
  Japanese, a third of them to the end of a call, none different. Without the ends also on an ARM Mac and on a phone, three
  discs each: none different. USA town and fight: the same dispatches, cycles and pictures with it off and on.
- A PC, a village, before the ends were done: the routine takes 4.45% of the game's thread instead of 6.54%. Snapdragon 865,
  60 fps mode, two pairs: village 16.7 and 16.3 -> 15.7 and 14.8 ms a field, world map no difference. `SKIES_VERTEX_LOOP=0`
  turns it off. The log's `[vertexloop]` line counts.

## 60 fps went off for a second at scene changes (2026-12-25)

- `ReplayFits` (interp60.cpp) held the work, an average of about ten frames, against the length of one frame. In play that is
  33 ms (2,938 of 3,000 frames); where the scene changes two pictures can come 0.5 to 9 ms apart. "1.3 ms of work and 2.8 of
  replay in a 3.6 ms frame": the in-betweens went off, and need 30 frames that fit to come back. On a Snapdragon 8 Gen 2 one
  or two times in two minutes with three or four fights.
- The frame's length is averaged the same way now. With 6 ms added to every in-between (`SKIES_INTERP_STALL=1-99999:6`), 60 s
  with a fight on the world map: USA 2 times off -> none (67 in-betweens left out -> 0), Europe 3 -> 1 (95 -> 31; that one is a
  fight's start with 25 ms of work on the software renderer). With 40 ms for 200 frames it goes off and comes back as before.
- On the phones, 120 s with three or four map fights: Snapdragon 8 Gen 2, three discs, 1, 2 and 2 times off -> none;
  Snapdragon 865, USA, 1 -> none. No sound gaps in the fights before or after.

## Long pictures at 60 fps that are meant to be (2026-12-25)

Snapdragon 8 Gen 2, two minutes with three or four world map fights: 55 to 63 pictures stay up for two refreshes or more. The open
map has 0 or 1 of them. The rest, from the same presses on a PC:

- About 4 s after each return to the map, 90 ms: the map's sound banks (`m5980000`, `k8000002`) after the EXP screen. The
  picture is black from 1 s before to just after it.
- In a fight, two refreshes each: camera cuts, which have no in-between (`SKIES_INTERP_CUT_LOG=1`). Japan 24 in 58 s, turns
  of 22 to 171 degrees, most in the battle's phases 3 and 4.
- At a fight's start and return, up to 100 ms: loading, as before.
- Not explained: one or two pictures of two refreshes 1.1 to 1.5 s before a fight, three or four as the map fades in.

## Processor time since v0.95.0 (2026-12-25)

The game's thread on a PC, older processor imitated (modules without AVX2, no FMA / AVX2 in glibc), 1/100 s, medians of four runs.
v0.95.0 is the released package, today's program a local build with game patch ws53 and new speed profiles (not released yet):

| | First 9 s | Standing in a town, 20 s |
|---|---|---|
| USA | 204 -> 42 (-80%) | 470 -> 369 (-22%) |
| Europe | 235 -> 52 (-78%) | 652 -> 527 (-19%) |
| Japan | 229 -> 48 (-79%) | 642 -> 518 (-19%) |

The first 9 s are the waiting loops below. No fights: v0.95.0 stands still for part of the one these presses start.

On a Snapdragon 865, 60 fps, two runs each, with the old speed profiles and the old number code in both, so without two of
the gains above:

| | v0.95.0 | Now |
|---|---|---|
| First 10 s from the start, game's thread, USA / Europe | 4.36 / 4.48 s | 2.9 / 3.1 s |
| Sound gaps in them, USA / Europe | 34 to 42 / 50 to 52 | 0 to 4 / 2 |
| Village, game's thread, USA / Europe | 75% / 80% of a core | 67% / 74% |
| Village, slowest 5 s, Europe | 0.97x | 1.00x |
| Boss fight (USA), game's thread | 68% | 66% |
| Boss fight, pictures over 25 ms in a minute | 243 and 403 | 43 and 49 |
| Boss fight, times 60 fps went off | 3 and 5 | 1 and 1 |

Sound gaps in the boss fight are no better: 6 and 8 before, 0 and 11 now (51 and 20 ms, 0 and 40 ms).

## Waiting loops at the start and at a load (2026-12-25)

- In play the host dispatches about 1.1 million module pieces a second; in the first 1.5 seconds 22 to 25 million and while a
  save loads 11 million, nearly all of them the game's loops that ask whether the drive is done. So a test added to
  `RunCpu`'s loop costs nothing in play and shows there: with the copy loop's test a Snapdragon 865 lost 0.15 s of sound
  time in the first second.
- `LoadWait` (`SKIES_LOAD_WAIT`, until now only in the Deck tuning) is on for every platform; `=0` turns it off. From
  power-on into the first fight, 34 s, off and on: USA 126.1 -> 85.4 million dispatches, Europe 128.0 -> 76.1 million, Japan
  121.4 -> 74.0 million; the same cycles, wait skips, disc reads, pictures (one of Japan's 184 differs, one that varies
  between two runs of the same program too) and 12 MB of memory at the end.
- Then the places it didn't know: the sound system's start (`0x8021A018`, the whole first second), five more of the sound
  job, a packed file's header, the game patch's own `unpack_wait` (the skip looks at the call before each place, as that one
  moves with the patch), MusyX's full queue (`0x80284BA8`), and the frame-end wait while any packed file's next part comes
  (state 7; the special fold knows three files). Million dispatches a second, USA, to 0.5 / 1.0 / 1.5 / 6 / 9 / 14 s: 21.8 /
  24.7 / 23.1 / 6.5 / 11.2 / 1.1 -> 0.6 / 0.7 / 0.8 / 0.6 / 2.4 / 1.0.
- The overclock counts in whole numbers of 2^-32 cycles now, not in a `double`: many trips at once end at the same cycle as
  one by one. Fights at 2x to 4x still never repeat exactly, with the skip or without: the battle speed follows the wall
  clock (`GiveWay`, `EffectiveQuarters`).
- Off and on, all of it: a dungeon, a ship battle, the world map at 30 and at 60 fps, Pirates' Wrath and the first 34 s, three
  discs each: the same cycles, wait skips, disc reads and 12 MB of memory at the end; the USA's pictures too.
- Snapdragon 865, USA, only the first part of this: first 5 s at 1.00x instead of 0.96x, sound gaps at the card load 9 to
  10 -> 1.
- One place a loop. `unpack_wait` had two at first, after each of its two questions: they took turns, so every visit was "another
  place than the last", nothing was skipped, and each visit copied the 3,560 bytes of `CPUState` twice. 850,000 visits in the
  0.4 s of the card load: on the Snapdragon 865 the fields there took 26 to 42 ms instead of 17 to 21 (sound gaps 30 -> 205
  ms). Not the core's clock: it was at its top in the gaps, and a thread kept awake changed nothing. Now one place, and the state is compared where
  it is and copied only when it changed. First 15 s, USA: 103.9 -> 12.2 million dispatches (16.6 with two places).
  Off and on again: the first 15 s, and 45 s with a fight on the world map, three discs: the same.
  Snapdragon 865: sound gaps at the card load 5 to 6 (20 to 24 ms) without the skip, 0 to 3 (up to 12 ms) with it; before
  the third second 90 (248 ms) and none. Snapdragon 8 Gen 2, three discs: one gap of 1 ms.
- **It went stale and nobody saw it (found 2026-12-26).** `unpack_wait`'s address stood in `tuning_disc.h` as a number. The game
  patch grew in ws56, the loop moved, and the skip there did nothing any more. Pictures and cycles are the same either way, so no
  test failed; only weak devices' sound gaps at the card load came back (Pocket 5: 7). `LoadWaits::PatchedWait` now follows
  the game's own call into the patch at the start, and the log says so if the loop isn't there. **A speed-up needs a count in the log
  that a test looks at** (`[loadwait] N trips`).
- Not taken then: the memory card's eleven loops, "because they read the clock for the reset button, so no two trips are the same". That was wrong: with
  the button up nothing of the clock is left at a trip's end. Three of them are taken since v0.95.5 (*The wait for the memory card*, near the end).

**The controller at a raised field speed (issue 56, 2026-12-25).** "Raise the field speed, move your ship: the camera changes."

- At 1.5x to 3x a frame takes one screen refresh or none, so the game can read the controller twice between two of the
  serial interface's polls. The console gives the data out once; the second `PADRead` fails (`PAD_ERR_TRANSFER`, -3).
  USA at a held 3x: 98 failed reads of one of the two status buffers in 17 s.
- `fn_801D6E58` does nothing for a controller that failed so: the last frame's block stays. By then `fn_801D74FC` has made
  "direction newly pressed" bits from the stick in it, and the copy of the block it hands on (`lbl_80311D1C`) now has
  them as if they came from the D-pad. On the world map `fn_800C5530` takes the D-pad for "another view of the ship"
  (`lbl_802E0F00`, `lbl_802E0F14`). It needs a failed read right after the frame a direction starts in, so it came and went.
- The failed status is empty, so the next good read finds every held button newly pressed: at 3x one press of a button
  counted 4 to 6 times, at 1.5x and 2x once or twice.
- Now the data stays good until the next poll (`DataTaken`, hw_si.cpp; `SKIES_PAD_AGAIN=0` as before): the second read sees
  the same buttons, nothing newly pressed.
- Short pushes of the stick, false D-pad presses without / with it: 3x USA 7 / 0, Europe 8 / 0, Japan 6 / 0; 2x USA 2 / 0; 1.5x
  USA 0 / 0 (63 pushes). Real presses at 1.5x, 2x and 3x: each counted once; at 1x the same as before.

**One wrong picture at a camera cut (ws54, 2026-12-25).** It's the original's: in the opening a dark wall, a black picture,
clouds with no ship, each for one picture right after a cut.

- The scene scripts say "camera, Sleep 1, then the actors, the lens, the fog", as if the camera moved at once. But the
  camera's command shows one picture after it's run, and so do the actors', the lens's and the fog's: those behind the Sleep
  come a picture late. The light (opcodes 0x52, 0x53) does show at once: there the Sleep is right.
- The game patch moves the late commands in front of the Sleep as a script is loaded (`patches/game/cutscene_order.S`): the
  same words, the same length. 18 places in 8 scenes, on all three discs.
- 31 places were tried, old against new, picture by picture. Kept: where the picture before the cut stayed the same and the
  wrong one was gone. 11 showed nothing, or only a motion a picture sooner. One got worse (me107a, `B522384F`): other actors
  are attached to the train car (opcode 0x6A), and those take its new place at once, before the camera is there.
- One camera move after a cut changed a little (me247a, `7F0B49E3`): opcode 0x79 aims the start of its path with the lens it
  finds (320 / tan(lens / 2)), which was still the last shot's. Same ends, same length, same time.

**More cuts, the light and the shadows (ws55, 2026-12-25).**

- 9 more cuts whose late commands stand in front of the camera's, or two of whose commands hold the script for a frame
  (`cutscene_order.S`: `BACK` and marks). Tried the same way, picture by picture; 8 others showed no gain and are left out.
- The light shows at once and the camera a picture later, so where a script gives both in one frame the old shot's last
  picture had the new light: a hall turned blue, or bright, for one picture. No order of the words helps, so the code keeps
  the light back for a frame (`cutscene_light.S`). It acts at every cut with new light, in every scene.
- The shadows on the ground read the light's direction from its record, not from the renderer: they get the old one too in
  that frame. A flickering light is set from other places (script commands 0x83 and 0x84, and their step once a frame):
  a sunset came over the ship's cockpit a picture too early. Those are held too. One drawer of the world map reads the ambient colour the same way; it's left alone, no scene cuts there.
- Any change in the number of the game's instructions changes its random numbers (flames, lightning, how a ship sways): each
  scene seeds them with the clock. Two builds are compared with that in mind.

**The fog (ws56, 2026-12-25).**

- A fog command only sets a blend. The field takes a step of it after everything is drawn, so it shows a picture later,
  like the camera's.
- But many scripts give the fog a frame after the camera. The new shot's first picture had the old shot's fog: a campfire
  nearly black, a dark island, or a scene too bright because its haze wasn't there yet. 56 cuts on the USA disc.
- Now, in the frame after a camera command, the step is made after the scripts and before the drawing (`cs_cut_out`), and
  not a second time after it (`cs_fog_step`), so a slow blend ends when it did.
- Fog in the camera's own frame was right and stays: 24 of 24 pictures of four such cuts are the same.
- Fog given a frame before the camera (five cuts): nothing to cure, the pictures are clean or hidden (2026-12-26).
- 2026-12-26: 113 more cuts in `CUTS`, found by reading every scene script frame by frame and then looked at one by one. In most a
  fire or a light goes off a picture before the cut, in some the people or a ship. `tools/scene-cuts.txt` has the line that
  starts each scene for `tools/scene-viewer.patch`.
- Faults that last two pictures can't be cured by leaving one out: their commands are reordered (`cutscene_order.S`, ws59).

**A model that breaks (2026-12-26, `patches/game/shards.S`, ws60).**

- Pirates' Wrath breaks the big skull into up to 888 shards, and `fn_80047A68` draws each as an object of its own: 63% of the game thread on a Pocket 5 in those pictures. Only the matrix and the corners differ from shard to shard.
- Now the first shard is drawn in full and the others send only those two, straight from the list. 28% of the instructions, 31% of the bytes; the pictures are the same on the three discs.
- Pocket 5, the game thread's cycles a picture, three runs each: 26% less in the flash, 26 and 31% less in the pictures after it, the ordinary fight before it the same.
- **The loop has to give way.** The recompiled code leaves for its scheduler after 256 cycles, but those aren't counted across a return (`blr`), only a limit of 2,048 steps is left. Where nothing else makes it leave, a loop with calls runs on for 40,000 cycles and more. The old loop left through the heap's interrupt switch; the first ws60 no longer did in Europe (where the functions lie in the chunks decides it), 1,320 refreshes came late and 32 ms were lost in the move, so the fight went on differently after it.
- So `ws_shard` switches interrupts off and on once a shard. A patch that takes calls out of a hot loop needs a look at this: `hw_vi.cpp` carries at most 8 half-lines of lateness, more is lost.

**The screen breaks at a fight's start (2026-12-26, `patches/game/pieces.c`).**

- Random fights roll one of ten variants (`80346C80`): three have 1,536 pieces, seven have 768. Fights started by an event
  always have variant 0 (768).
- Each piece was an object of its own: 613 bytes and 8 loads, the same loads for every piece. On a Pocket 5 that made 3 to 5
  late pictures at the start of every fight.
- After the first piece that was really drawn, the others only send their corners. By calculation, 1,536 pieces: 941,646 ->
  210,986 bytes and 12,289 -> about 9 loads a picture, 5.66 -> 2.35 million instructions.
- Checked: every draw the same in 1,692 calculated pictures (three discs), and the pictures in the game on macOS (USA, Japan).
- Pocket 5: replay work 11.9 -> 6.0 ms a picture, loads 12,293 -> 13, but as many late pictures as before (3 or 4 of 10).
- `80002C98`: a piece was drawn in full in this picture; `80002C9C` = 1: the old way; `80002CA0` / `80002CA4`: pieces in full / with
  their corners only.

**A cut whose old shot is gone (2026-12-25).** In a third (`2CE2F718`, a cockpit) the next shot's sky is an effect, which
shows at once. Two cuts give the old shot's file back in the frame of the camera's command:
the opening's hall (`363AFD81`) turned black for a picture, the wedding (`E9CC6063`) lost all its people. Giving the file back
a frame later brought the hall back, but its men had already been turned for the next shot. So the frontend doesn't show that
picture at all: the one before stays for its time (`HeldCut`, video.cpp; it reads the key of the last camera command, `cs_shot`).

The same cure holds for the other cuts with a wrong picture that the pictures proved, every one photographed in the running
game, two pictures before the cut to three after it. `CUTS` lists each camera key with the pictures left out:

- 1: the old shot's last picture. The people or the map are gone already, or stand where the next shot wants them.
- 2: the new shot's first picture. Its light, its fog or its people come a picture later.
- 4: the picture after that one.

A second camera command in the same frame counts alone: the key at the frame's end is the one looked up.

**A fight's camera cut (`HeldBattleCut`).** When the picture in which the fight's camera changes comes right after a frame in
which a fighter leapt (more than 8 units; a step is never longer than 2.7), the fighter stands at the new place under the old
camera: gone, or right in front of it. That picture isn't shown either.

`SKIES_CUT_HOLD=0`: all of it as the game has it. `SKIES_CUT_LEAPS=1` logs the fight's cuts and leaps. In a frame-by-frame dump that number is missing.

**Fast camera turns (2026-12-25).** At 60 fps the points went a straight way in the camera's view. In a turn of 50 degrees the
world came 10% nearer in the middle, and the two layers of the ring under a fighter came apart: two rings. Now a point is
blended in the world and the camera goes its part of the turn (`DecideTurn`, interp60.cpp), from 4 degrees a picture on, for
what the camera's motion explains; gauges and menus stay as they were. When the camera's way leads through somebody's body,
that in-between isn't made. `SKIES_INTERP_TURN=0`: as before.

What only the picture before had at its edge has to be drawn too, or a wall is missing in the in-between. The frontend knew
only how fast the camera had turned until then, and a fight's camera goes from standing still to 40 degrees at once. Since
ws56 the game's side looks itself, right after it has built the view (`turn.c`), and widens each side by what the in-between
needs. Half the way back is enough: with the whole way (`SKIES_INTERP_EDGE=2`) 14 of 17 in-betweens are the same and
the other three differ by 0.001 of 255.

**Fighters without an in-between (ws55, 2026-12-25).** At 60 fps a picture of a fight now and then had no in-between, often
just when a hit landed.

- An in-between needs each draw's partner in the picture before, and a draw is known by its object: the task being run. The
  game's word for that also says where the next new task goes, so it changes when the running task starts another one. A
  fighter starts the hit's effects and then draws itself: all its draws counted as the effect's.
- `ws_task` (`task_call.S`) is the task whose function was called, and the object inside it where one object runs others
  itself (an effect's puffs, the world map's islands).
- In 60 s with a fight: 12 pictures without an in-between before, 7 now, on the USA disc. The game's own pictures are the same.

**The pictures of two refreshes around a map fight at 60 fps (2026-12-25, a Snapdragon 8 Gen 2 phone).** 55 to 57 in a run
with four fights, the same ones in every run:

- 39 or 40: a picture without an in-between because of what it shows (a camera cut, or fewer than half of the draws have a
  partner in the picture before). `SKIES_INTERP_CUT_LOG=1` says which, and whose draws have none. One is 1.5 s before every
  fight: the map makes way for the pieces of the shattering screen, so it has nothing to stand between.
  Since 2026-12-26 also kept: at least half of the picture before has a partner and a sixth of this one (a ship's deck of 792 draws
  that comes into a smooth camera move). `SKIES_INTERP_GROWN=0` is the old rule.
- 12: the game stops for its files at the fight's start and on the way back.
- 3 to 6: a big read right after a frame's end. The read runs on the game's thread for 10 ms and more, and the frame's
  replay for 60 fps is posted with the game's next token or retrace, so it waited for the read. Now `DmaRead` posts it before
  a read of 16 KB or more (`VideoReleaseDeferred`; `SKIES_READ_REPLAY=0`: as before). Every picture and in-between is the
  same on the three discs. On an AYN Thor, 120 s with four fights, at 64 KB: replays later than 16 ms fell from 48 a run to
  20, the latest from 36 to 22 ms, and one long picture after a fight is gone. Two more came behind reads of 20 KB.
- No picture is lost after it's made. `AURORA_LATE_PRESENT_MS=0` changes nothing.
- Only on Adreno (`/dev/kgsl-3d0` exists; `LoadCustomGpuDriver`): it was tested on three Snapdragon handhelds and nowhere else, so other
  chips keep the plain present they had in 0.95.0. The log says so there.
- Tried and taken out again: a faster copy into sound memory while the screen shatters (`SKIES_ARAM_UP`, 773a21a). It acted
  in every fight, and the picture before the fight stayed as it was in 8 of 8.

**A spell's blades with the next blade's reflection (ws57 and ws58, 2026-12-26).**
- In one spell of the test fight four blades turn, each drawn many times. In pictures now and then, often the same ones, the
  front copy of a blade had another reflection. It was there before the 60 fps mode's picture is made, and without it too.
- The game keeps one model for all copies. Before each draw it adds a step to the model's texture coordinates where they lie
  in memory (`fn_8023080C`). The strips hold only indices. Here the video thread reads the values, and it was still at the
  blade before.
- Three more routines write texture coordinates in place: `fn_801E89D0` (moving textures; seen wrong too, in a picture that is
  black), `fn_801E85BC` (the marker over a fighter; not seen wrong) and `fn_8000DB88` (a stage part; not seen wrong).
- The cure is half in the game patch (`patches/game/uv_scroll.S`): before a strip chunk changes, it sends the memory's begin and
  end (BP 0x7E and 0x7F, no registers of the hardware) and a draw sync token. A hook in the host's dispatch loop never ran: the
  calls stay inside the compiled code.
- The other half is `VideoFenceArrays` (`video.cpp`). For every 128 bytes of RAM the host knows the last queue item with a strip
  whose coordinates begin there, and waits for that item only. `SKIES_ARRAY_FENCE=0`: no such wait, and the fault is back (153 of
  520 pictures of Japan's fight). `SKIES_VIDEO_STATS=1` counts them.
- ws57 waited for everything in the queue at such a token, so also for the replay of the in-between picture (5 ms) and the
  present (6 ms). A PC with a software renderer showed no cost. On a Pocket 5 in a town at 60 fps it was 9 ms a picture, and
  1,078 of 3,603 pictures were over 33.4 ms.
- ws58 on the same Pocket 5, against `SKIES_ARRAY_FENCE=0`: town 5 announced changes a picture, none waited for, the game
  thread's own time 22.4 against 22.3 ms (ws57: 31.3), no picture over 33.4 ms. Fight: 0.13 ms a picture, the worst 6.8, all of it
  from one task, a model drawn several times (`0x80041C4C`).
  World map: 219 announced changes a picture, about one waited for, 0.4 to 0.6 ms; the picture time is the same.
- **How to check:** `SKIES_VIDEO_THREAD=0 SKIES_DRAIN=0` parses every command as it comes, so nothing can be read late. Both
  are needed: without `SKIES_DRAIN=0` up to 64 KB wait. Equal runs agreeing with each other prove nothing, most were wrong
  the same way. A fight's vertex data,
  520 pictures (Japan), 530 (USA), 513 (Europe): in two normal runs each, no strip differs from that run.
- Aurora's draw log hides the fault: it waits for the parser at every picture.

**Both joins are on for Android only (2026-12-26).** `AURORA_JOIN=1` turns them on elsewhere (tests).

- Pocket 5, screen break: a pair took 31.9 ms of chip time, now 2.2; late pictures 4, 3, 3 of ten, now 0, 0, 0; in the whole
  run 14, 13, 13, now 10, 11, 10. The Adreno draws the same bytes: 118 pictures (map with the break, a fight, a town).
- Metal (M4): 34 of 171 pictures of a fight differ, by 354 pixels at most and mostly by 1 to 3 steps, not to be seen by eye.
  They come in 2x2 blocks along the strips' edges: the chip shares such blocks between the triangles of one draw, it seems,
  so the mip level's slope is another one. `@invariant` on the position changed nothing.
- The software renderer: one white pixel on Crescent Isle's house, from a triangle of zero area (`fiel55b.mld`, chunk 37).
  Whether such a triangle covers a pixel hangs on the last bit. USA files have 308 in short see-through strips.

**Effect pieces in one draw (the same patch, 2026-12-26).**

- Smoke, sparks and shards: the game sends each as a strip of 3 or 4 corners with a position matrix of its own. Counted: up
  to 337 of 387 draws in a scene full of smoke, 314 of 876 in Pirates' Wrath.
- How: each piece's matrix lies behind its four corners in the vertex data, and the shader takes it from there
  (`ShaderConfig::pieces`; no indices, six vertices a piece). Order, corners and arithmetic stay, so the same pixels come out.
- When: direct colours and coordinates, no lighting, nothing else different (`same_but_positions`, the same pipeline and
  textures). Compared at the draw: between two pieces the game sets and resets depth writes and matrices. From the third
  piece of a row on, once the pipeline is there.
- Animated smoke and sparks have a texture per age, so neighbours of another age still begin a draw.
- 10,695 pictures the same on and off: the smoke scene and Pirates' Wrath on two discs, a map, fights, a town, 30 and 60
  fps, in-betweens; also with Android's depth and with 4x MSAA. Not measured on a device yet.
- `AURORA_NO_PIECE_JOIN=1` is the old way.

**Small strips that cull either side in one draw (the same patch, 2026-12-26).**

- Why: on the Pocket 5 each draw costs the graphics chip about 9.5 us at its lowest clock, however small it is. The screen
  break's 1,538 draws took 14.65 ms a picture, twice per 33 ms, and the clock rose 8 to 10 pictures too late.
- How: the strips keep their corners. Index bit 15 marks those that cull the other side than the draw's first, the pipeline
  culls nothing and the shader drops the hidden side (`front_facing`, `ShaderConfig::sides`). Unlike `AURORA_CULL_JOIN`, no
  corner is swapped, so the same pixels come out.
- When: strips of 16 vertices at most, nothing else changed. A pipeline's first four changes of side show that a second one
  is worth making; once it is made (`pipeline_ready`), the first change joins. Until then all is drawn as before. 32,767
  vertices at most in such a draw.
- A USA map run with a fight: 655,000 strips joined (325,000 when a row needed four changes); Pirates' Wrath: 1,055,000.
- 8,821 pictures the same on and off: maps with the break, fights on three discs, a town, 30 and 60 fps, in-betweens; also
  with Android's depth (`AURORA_GC_DEPTH=1`) and with 4x MSAA. Not measured on a device yet.
- `AURORA_NO_SIDES_JOIN=1` is the old way.

**The other side to cull keeps the textures (the same patch, 2026-12-26).**

- Each draw that isn't merged asked again which textures it uses. For a copied picture that reads 130 words spread over its
  memory (`copy_ram_fingerprint`), and the bind group was built and hashed again.
- Where only the side to cull changed since the last draw, both are the last draw's now, as for a merged draw.
  `AURORA_NO_SIDES_REUSE=1` is the old way.
- Not after a sorted decal (the turrets' shadows, #23): it is recorded at its pass's end, so the last draw command is the
  one before it. Found by reading; 1,148 pictures of the gate (me243a, me116c) were the same with and without the reuse.
- 20 to 53 % of the draws that aren't merged (town 20, fights 38 to 53, world map 51). 3,043 pictures the same on and off: world
  map with the screen in 1,536 pieces at 30 and 60 fps, fights on three discs, a town. Not measured on a device yet.

**The break showed the fight before (`recompcore-aurora-copy-lifetime.patch`, 2026-12-26).**

- A fight's break draws the screen copy (640x480) as a 1024x512 texture; Aurora makes that texture (`padded_copy_texture`) and kept it by the address of the copy's object.
- The next fight's copy is a new object. When it got the address of the last one, with the revision 1 again and the same memory around it, the old texture counted as current: the whole break showed the first fight's screen (no wall of haze, no rocks). Seen on a Mac in 12 of 30 runs with several games at once, at 60 and at 30 fps; it depends on the allocator alone, so any platform can have it.
- Now an entry holds a weak pointer to its copy and goes when the copy is gone, before every lookup. The palette textures of a copy had the same key and got the same cure.
- It also ends a leak: every fight left its texture behind (2 MB at 1x, 8 MB at 2x, twice with in-betweens).
- Lesson: no cache keyed by an address without holding on to the object.

**Blocks of old pictures around battle effects on Intel's Iris Xe (`recompcore-aurora-intel-textures.patch`, 2026-12-27).**

- Seen on a laptop with an Iris Xe (driver 32.0.101.6874), Direct3D 12 only: the sleep effect's clouds had grey, red and white blocks around them, a counter attack's flash a white
  square behind it. Vulkan and Direct3D 11 were right there; so were an RTX 5080 and a UHD Graphics 770 (driver 32.0.101.7088) on Direct3D 12.
- Fits a fault other projects reported for Intel's driver (gfx-rs/wgpu issues 3552 and 10651): in a new texture written by one copy, 4x4 blocks whose texels are all zero keep what the
  memory held before. 35 to 53 % of the sleep effect's blocks are all zero.
- It needs memory that was used and freed: a state loaded right after starting the program looked right; after some minutes of play, or with a state loaded then, it showed. Play from the start to test it.
- Cure: two Dawn switches (textures get memory of their own; that memory is zeroed), as Dawn does for Intel's generation before, for the Xe-LP family on Direct3D 12 only (Dawn's "Gen 12 LP" list).
  On that laptop, played from the start: without the switches faulty, with them right, twice each in turn; the first switch alone was faulty too.
  Those players prepare their shaders once more, because the switches are part of Dawn's cache key.
- Not new in the way textures are made, but freeing the breaks' screen copies (above) gives such memory back at each next fight and may bring it out more often (not measured). Whether 0.95.0 shows it is open.

**Fewer draws (`recompcore-aurora-fewer-draws.patch`, 2026-12-25).**
- The game sends its vertex layout, formats, texture coordinate set-up, matrices and texture places again for every few
  strips, mostly with the values that are there. Aurora took each write for a change, and each change began a new draw.
  Now only a new value does. The 0x66 invalidate, a texture copy and a palette with other bytes begin a new draw themselves:
  before, the repeated writes hid that they didn't.
- GX sends a strip of eight empty vertices after a change of state. Aurora drops it, and ws57 no longer asks for it.
- A picture of the USA fight's opening, where a fighter fades in: 1,615 draws, now 936. Same pictures and in-betweens bit for
  bit: 433 on the USA disc, 229 on the European, 229 on the Japanese.
- `AURORA_EQUAL_WRITES=1` and `AURORA_KEEP_DUMMIES=1`: as before. Like every switch they must be read inside a function: Android
  sets the environment in main, after the library's own constants.
- `AURORA_CULL_JOIN=1` (off): strips that cull opposite sides join too, with two corners of each triangle swapped. 345 draws
  in that picture, but some pixels are one step of 255 off (1 to 6 on a PC, up to 20 on a Pocket 5), and on a Pocket 5 the
  picture time stays the same, so it isn't the default.
- On a Pocket 5 (USA, 60 fps, three runs each, without the empty strips on either side) the default saves the video thread 0.4 ms
  a picture: 8.2 to 7.8 ms in a fight, 10.9 to 10.6 ms in a town. No pixel changes. The time between pictures is the same.

## A full disk, the shader list and the launcher's window (2026-12-26)
- Settings, states and card saves are written to a `.tmp` file that then takes the old one's place. The check came before the last
  buffer was written, so on a full disk an empty settings file replaced the good one (39 bytes became 0). They close the file first now.
  The launcher writes its settings with Dolphin's `IniFile::Save`, which had no check after the writing at all: with one 4 KB block left
  a settings file of 5,040 bytes became 0 and the game started. It returns false now and deletes its unfinished file; the launcher shows
  the error it already had. (A disk that is full when the launcher opens is reported before that: `CheckUserDirectoryWritable`.)
- `release/initial_pipeline_cache.db` was older than the characters' alpha shadow: none of its clear rows had the version the program
  loads, and the shadow's own shaders were missing, so the first pictures with it were drawn without. 22 rows more, 4 old ones less
  (`tools/merge-pipeline-cache.py`). **When a patch raises a `...PipelineConfigVersion` or adds a new kind of draw, make the list again.**
  Test: start with an empty cache folder (`XDG_DATA_HOME`) and compare the first picture after a state.
- The launcher's window was 1280x760 times the system's scale, whatever the screen: on 1920x1080 at 150 % its title bar was above the
  screen. The scale is now at most what fits. SDL centers only the picture area, so a window that just fits still had its title
  bar 21 of 46 lines above the screen: the launcher now centers the window with its frame. **Check a window's place on a real desktop:**
  a hidden X server has no title bars.

**A choice nobody made (2026-12-26).** `Widescreen` isn't stored until the player chooses it, and the game then takes 4:3 on a 4:3 screen
(`PictureChoice`). The Android settings panel took it as 16:9: on a 4:3 device it said Widescreen 16:9 while the game ran 4:3, and choosing
16:9 stored nothing, since a choice equal to the one shown was skipped. The row now follows the game's rule and every choice is stored.
**A default that depends on the device must be worked out the same way everywhere it is shown.** The desktop launcher's row still says
16:9 there, but it stores every choice.

**The stop at a scene change (2026-12-26).** Reported on Windows at 6x: a hitch between scenes, everything else smooth. Two causes, both
only at a scene's first picture, so averages and the share of 60 fps pictures hid them:

- Windows checks a file when it is first opened (Defender): 6 ms for most of the game's files, up to 311 ms for some, 0.1 ms from then on.
  The game's thread opened them as a scene asked for them: 185 and 188 ms at a fight's start. `disc.cpp` `OpenAhead` opens all 5557 once from
  the start on, in Windows' background mode (34 to 38 s), and both stops are gone. `SKIES_OPEN_AHEAD=0`: as before.
  **A second run on the same files shows nothing.** To see it, use game files that this PC hasn't opened since they were written.
- The screen grab at a fight's start is drawn as a 1024x512 texture (`padded_copy_texture`). The memory around it was stretched to the whole
  texture on one core, 75 MB at 6x, for the game's picture and again for the in-between: 50 ms each, and the replay's average then
  switched 60 fps off for about a second. Now only the part beside and below the grab, on four threads, and the in-between copies the
  game's (`recompcore-gxruntime-padded-base-strips.patch`): 5 ms for the in-between at 6x, about 18 for the game's. The same texels in 22
  sizes, and 137 pictures of the break into a fight at 3x are equal. **Test at the resolution players use:** at 1x and 3x it hardly showed.

**Battle speed and 60 fps (2026-12-26).** A battle at speed holds 60 fps off (its own pictures come as fast) and brings it back for the
commands, special attacks and its end. Both switches showed, about 0.1 s each, several times a minute:

- Back on: the picture before wasn't recorded, so the first in-betweens were missing (29, 33 and 33 ms between pictures, 17 is even). The
  pictures at speed are now recorded too (`KeepHistory` in `interp60.cpp`), and the first one after the switch has its in-between.
- Off: it went off when the speed was asked for, but `GiveWay` climbs to 2x over 300 ms, and until then the pictures come slower than the
  screen's. 60 fps now stays until 2x is reached (`menu.cpp` `climbs`).
- Both only while the game's thread sleeps at least 40% of its time (60% at normal speed, before the climb), so a phone or a Steam Deck at its limit does nothing more than before.
  `SKIES_INTERP_SWITCH=0`: as before. The same 18 s of a battle at 2x: 24 pictures over 25 ms without, 4 with it.

**Test at the settings players use:** every pacing test ran at battle speed 1x. (`showngaps.py` in our test tools follows the pictures
really shown, on and off; the older one looked at the refreshes only and saw nothing at 2x.)

## Shorter waits at map changes, menus and sound banks (v0.95.2, 2026-12-27)
Marks: **[run]** = seen in a run. **[not run]** = only read or built, nothing has shown it yet; take the mark out when a run has.

The game often stops its picture and waits for the disc drive. Most of that time is the drive's jumps, not the reading. Reads that a
standing or black picture waits for now come without the jump (`WithoutSeek` in `hw_di.cpp`). They still take the time of their bytes.

| What | Switch (0 = the drive's own timing) | Counter in `[tuning] acted: ... reads:` |
|---|---|---|
| Sound banks a scene's script waits for (command 0x45) | `SKIES_SCRIPT_BANKS` | `script banks` |
| Files of the save menu, the chart, a shop, the discoveries, the bounties | `SKIES_MENU_FILES` | `menu files` |
| The memory card in the save menu, four times as fast; not at the start, in Continue or for writes (v0.95.5, near the end) | `SKIES_CARD_READS` | `quick reads` in the `[card] saves written` line |
| A new map's script and tables | `SKIES_MAP_ENTRY` | `map change` |
| The player's and the map's models | `SKIES_MAP_MODELS` | `map models` |
| The same two for the scenes from 200 up | `SKIES_MAP_SCENES` | the same two |
| The way to the world map | `SKIES_WORLD_ENTRY` | `world map` |

**Measured [run]:** the same route through five maps on the three discs, switches on against off, with the same files and bytes. USA, in the game's
own time, from the first read of the script to the last file (Europe and Japan are within 0.1 s of it):

| To | Before | Now |
|---|---|---|
| `me111b` | 1.54 s | 0.50 s |
| `me101b` | 1.90 s | 0.61 s |
| `me107a` | 1.87 s | 0.70 s |
| `me004a` | 2.67 s | 0.87 s |
| `me099k` (world map) | 5.16 s | 1.10 s |

- New Game, script banks: 10 reads on the USA and European discs, 16 on the Japanese **[run]**. USA: pictures that stood 180 ms or longer went from
  12 to 8, together from 5.1 to 4.3 s.
- Four other arrivals, on a PC, unthrottled, in the game's time **[run]**: `me002b` 2.36 to 0.85 s, `me101b` 1.85 to 0.61, `me004a` 3.36 to 1.52,
  `me099a` (world map) 3.96 to 0.85.
- Menu files: the chart's files are counted (7 reads in one USA run) **[run]**. From the first to the last read, USA, Linux **[run]**:
  save menu 360 to 11 ms, chart 177 to 22 ms, a shop 124 to 1 ms, the discoveries 58 to 0, the bounties 43 to 0.
- The whole intro with `SKIES_MAP_SCENES` on, three discs **[run]**. The pauses over 50 ms between the start of the first scene and the scenes after
  the first fight (without the fight's own two): USA seven, 1.19 s together, to two of 0.11 s; Japan seven, 1.25 s, to three of 0.19 s.
- Sound at a map change, on a Pocket 5 at normal speed **[run]**: the same times as on the PC in each of three runs, and no sound gap at the arrivals.
  (The PC's runs drew on the processor at 0.27 to 0.43 of real speed, where the sound runs out all the time, switches on or off. They say nothing here.)

**What must stay slow, and how it is told apart:**

- A file that a running script asks for keeps the drive's time. The USA intro stalls when a model of `me299a` comes too soon. So the map rules end when
  the field runs (state 8), and 299 and the chapter menu 355 stay out.
- Command 0xF8 asks for some of the same banks as 0x45 and doesn't wait. The name can't tell them apart, but the calls on the stack can:
  `ScriptBankRead` looks for the return into command 0x45 (`script_bank` in `tuning_disc.h`).
- The way back from a fight has rules of its own, so the map rules ask first whether one is on.
- The world map's rule ends one second after the last of its files. Later pieces come in while the ship sails, and nothing waits for them.
- After these reads the drive counts as being at the file (`s_keep_place`). Else the next file, often right behind it, pays for a jump
  that it never paid before.
- Three scripts have capitals on the disc: `ME199F.sct`, `ME355A.sct`, `ME398A.sct`. The way back from a fight missed them. **[not run]**

**All fixed press times move.** With these on, a run is seconds earlier after the first map change. To compare with an older recording,
set all six switches to 0.

## `[places]`: is every address still what the program takes it for? (v0.95.2, 2026-12-27)
- Speed-ups look for places in the game's code. When a new game patch moves one, the speed-up stops acting and nobody is told. One was dead
  for weeks that way.
- At the start `LogPlaces` (`cpu.cpp`) checks each place in `tuning_disc.h` and the three calls the game patch takes over for the menu:
  `[places] 24 of 24 as expected`, on all three discs **[run]**. A wrong one is named with its address.
- At the end: `[places] in use: the edge N by the patch, N by us; cuts held N in scenes, N in battles`. The edge counts were seen acting **[run]**.
  So were the held cuts: 3 in scenes in the USA intro of 265 s, 1 in battles in another run **[run]**.
- `SKIES_PLACES_BREAK=1` makes one check fail, to test the test: 23 of 24, the changed place is named, and the game plays on **[run]**.
- **Lesson:** the first version said 23 of 24, since the check itself looked one instruction too early. A failed place may be the check's fault: look at the code first.

## Saves, settings and states on a full disk (v0.95.2, 2026-12-27)
Before, the game said "Saving completed." although the file never reached the disk. Marks stand at each point.

- **The game's save** (`hw_memcard.cpp`): a write that fails is told ("Your save is NOT on the disk. Is the disk full?") and tried again every
  10 seconds. When it works: "Your save is on the disk now." **[run]**, with the test switch, not with a really full disk
  - The next try is on the wall clock and in no save state. A state that held it would put its old card over a newer save.
  - After a state is loaded, the card is written only once the game writes to it.
  - On closing, a desktop window asks to free some space and tries once more **[not run]**. Not on Android, and not in the Steam Deck's Gaming Mode, until
    a box was closed there with its controls.
  - A save half written by the game counts as neither good nor failed.
- **Settings:** one message, "Settings can't be saved. Is the disk full?", then none until a save works again. On a really full disk the old settings
  file stays whole **[run]**; the message itself was not looked at.
- **States:** a message without file names; the reason is in the log. An automatic one says "Auto-save failed". Both, and the one for the settings, seen on the screen with a full disk **[run]**.
- **Auto-saves:** the oldest goes only when the new one is written. Before, it went first. Full disk, ten failed ones: the three old ones stayed **[run]**. (the full disk run had no older ones; `q212.sh B` now has three)
- **The launcher** (`moderngekko-launcher-disk-full.patch`): the same question. Start writes nothing that didn't change, so a full disk no longer stops
  the game from starting. "Reset" is only said when it was. Settings whole, message clear, no unfinished file, the game starts **[run]**.
- An unfinished `.tmp` is deleted. One case keeps it: the save is whole and only the renaming failed.
- The imported Dreamcast files and the texture pack's text files are closed before the program believes they were written
  (`recompcore-string-file-full-disk.patch`, `texture_pack_file.h`).
- **Nothing half made goes to the disk [run]**, three discs, Linux. The game deletes the old save, makes a new file, fills it and marks it last. Closing the game or
  loading a state in between stored that moment: the old save became `.deleted` or half a file (v0.95.1 too). Now only a whole save is written then
  (`SaveWhole`: the comment's address is set and the words add up to 0). Log: `[card] closed in the middle of a save: the file from before stays`.
- **A save is on the disk 20 ms after the game's last write**, not a second later (`FLUSH_SOON`). **[run]** on a Pocket 5: 8 ms before the game says
  "Saving completed." In v0.95.1, closing the app at that moment lost the new save, 3 times of 3. Android may end an app in the background
  without a word, so nothing may wait for that moment. There is no write in the background event itself: it comes on the picture's thread, and the card
  belongs to the game's.
- **Since v0.95.3 the save is on the disk before the game hears that the card took its last page** (`CmdDone`), so "Saving completed."
  can't come first on any system. 20 ms after the last page was not always enough: on a Mac the picture was 9 ms ahead of the file. The
  write takes no guest time and no longer than before; it now falls into the moment in which the game waits for the card and its picture
  stands still anyway. The log says how long it took: `[card] wrote NAME (3 blocks), 2.1 ms`. **[not run]** Test: `tools/card-order-test.cpp`.
- **Order:** the launcher's part belongs with or after the save's message. Else the game starts on a full disk and a lost save stays silent.

| Test | How |
|---|---|
| `SKIES_CARD_FAIL=1` **[run]** | the first write fails: `written 1, failed 1, tried again 1, still missing 0` |
| `SKIES_CARD_FAIL=99` **[run]**, without the box | all fail: one message a save, `still missing 1`, the box on closing |
| Counter | `[card] saves written N, failed N, tried again N, still missing N` |

## A save that hid behind an older one (v0.95.2, 2026-12-27)
- **The fault, in v0.95.1 too [run]:** load a state from before a slot's first save, then save in that slot. The state's list didn't know the file, so the
  new save got a name with one more 0 (`...LEGENDS.0000.gci`). The next start took the first of the two: the old one.
- Now it goes under the save's own name, as on a card. The old file is kept beside it as `.replaced` (`hw_memcard.cpp`). The next start loads the
  new one **[run]**. Log: `[card] NAME is there from another time: kept as NAME.replaced`.
- **Kept files are numbered** (`.replaced`, `.replaced2`, ...) and never written over or deleted **[run]**, three discs. Before, the second save from the same state
  wrote over the first kept file. A state that knows an older save of the slot keeps the newer file too (`KeepAside`).
  - If the old file can't be kept, it stays, and the new save goes into `...LEGENDS.0000.gci`. The game says so. The next start makes it the save's own
    file and the old one `.older`. Test: `SKIES_CARD_KEEP_FAIL=N`, the first N files can't be kept.
  - The start reads only `.gci`, so kept files are never offered and cost no time.
- Before a state is loaded, what the game saved in the last second goes to the disk first (`CardBeforeStateLoad`). **[run]**
- A write planned before the load is dropped, so an old save can't land on a newer one. **[run]** v0.95.1 fails both.
- **Folders that already hold two files of one save** are put right at the start (`MergeDoubles`). The newer one gets the save's own name, the other is kept
  as `.older`. Nothing is deleted. **[run]**
  - The file's date decides, not the time inside the save: after a state was loaded, the game's clock goes on from the state's time, so the newer save
    can hold the earlier time. Only files dated within 10 seconds of each other go by the time inside.
  - A state from v0.95.1 may still know the longer name. Loading it now turns the name into the save's own. **[run]**

## Game files that go away while playing (v0.95.2, 2026-12-27)

- When a memory card or a drive was pulled out, the program gave the game zeros instead of its file, and the game crashed later somewhere else.
- A read of the disc's own file that comes back short is now tried again with the file opened anew: at once, then every 250 ms for up to 3 seconds
  (`ReadOwnFile` in `disc.cpp`). Meant for a card or a USB drive that answers a moment late.
  - Six failed reads, there again at the seventh, and the game went on **[run]**. A real sleep with a real card: **[not run]**.
- Then it is a read error, and the game shows its own error screen **[run]**.
  - Only the first such read waits. The ones after it try twice, until one is good again.
- A file that is already shorter than on the disc when the game starts is no pulled card: one log line (`is shorter than on the disc`) and zeros for the
  rest, as in v0.95.1, without the wait **[run]**.
- The copies the program serves in place of a file may be shorter than the original. They still get zeros at the end.
- **Held together for half a second**, B, X and Start restart the console on that screen, as on a GameCube. B alone does nothing. The program now starts
  again, three discs **[run]**; before, the game stood in an endless loop. Only a change of
  bit 0 at PI 0x24 counts, bit 2 is the drive's own reset (`hw_pi.cpp`).
- **When the files are back, the game goes on by itself**, three discs **[run]** (`CloseLidWhenReadable` in `hw_di.cpp`).
  - After a read error the game's drive library waits for the lid to open and close. It never asks again by itself, and nobody here has a lid.
  - So the failed read is tried quietly once a second. When it works, the lid "closes": the library looks at the disc and reads anew.
  - All of it is in the drive's registers. A state made on the error screen goes on too **[run]**.
  - Log: `[di] the disc can be read again: the game reads anew`.
- Files missing at the start: a window says so. The exit code 20 keeps the launcher from showing a second message. **[not run]**
- **No automatic save** in the title's films, in the game over scene or on the error screen (`NotPlay` in `menu.cpp`). They run in the field's mode and could push
  out the good ones. **[run]**, USA, one a second: 17 in play, none in the game over scene, the title screen or its film (v0.95.1: 1, 1 and 37).
  Three discs, one every 10 s: 10, 3 and 6, all in play. The error screen: **[run]**.
  - The game over scene leaves by asking for a scene that doesn't exist (`me002z`): for its last frames the map is 2, not 90, and one automatic save came
    through. So the field state must be 8, "a scene runs". That also keeps them out of a scene change. **[run]**: 0, before that change 1.
  - **Lesson:** the "fatal" flag of the drive library stays 0 after a read error. The error screen follows the state in the drive's command block (11 = the disc
    could not be read), so `DriveError` reads that. The first version read only the flag and went on saving the dead screen.
  - One automatic save can still fall in the moment of the error, before the state is 11. Loaded, it goes on by itself, three discs **[run]**.
- Test: `SKIES_DISC_FAIL=+20:6` (late, the game goes on), `+20:40` (error screen, back after about 13 s), `+20` (error screen, then the restart). Log: `[disc] NAME: N of M bytes`,
  `[pi] the game restarts the console: starting again`. A run with `--seconds` or `--headless` only ends there. Normal play must show neither line.

## Automatic saves wait for five seconds of play (v0.95.2, 2026-12-27)
- One that came due in a fight or on the way to another scene fell on the first picture after it, where the game has the most to do. Now play must have
  gone on for 5 seconds first (`PLAY_QUIET` in `menu.cpp`). **[run]**: Linux and Windows, no fault; that the picture is smoother there was not measured.

## Android: only a real crash changes the renderer (v0.95.2, 2026-12-27)
- **The fault, in v0.95.0 and v0.95.1 [run]:** closing the app during "Preparing shaders" or in its first 300 pictures left the marker of
  `VulkanCrashGuard`, and the next start took OpenGL ES for good.
- Now only the crash handler writes "crash" into that marker (`CrashMarkInto`, `crash.cpp`), and only a marker with that word switches (`main.cpp`).
  In the background and while the app closes nothing is written: a crash there says nothing about the driver's start.
- **[run]** on a Pocket 5: closed early, Vulkan stays; a real crash, OpenGL ES. Log: `[host] renderer: the last start ...`.
- **Windows and Linux (2026-12-30):** a start counted against its renderer until its 300th picture, however it ended. Three ended early (Linux two), and the
  game refused every start until the Renderer setting was changed. Now it counts when the crash handler left its mark (`Cache/renderer-start-crashed`), or when it
  ended without a word while no picture came: a driver that hangs with a black window, or takes the program along. Ten pictures handed over prove a renderer, the
  shaders' progress bar for its own time, then the game's. `SKIES_HANG_AT=graphics` or `picture` stands still there (tests). Records of earlier versions don't count.
  **[run]**, a Windows laptop: ended from outside three times, about 7 s in; the fourth start takes Direct3D 12, skips nothing and prepares 1,340 pipelines. v0.95.6 refuses it.
  Android's own rule, Thor: left early by the home button twice, Vulkan stays. Linux, on a hidden screen with the processor drawing: after three early ends, and after three ends while the shaders were being prepared, the next start plays with Vulkan; after a driver that
  stands still (`SKIES_HANG_AT`) it goes on to OpenGL ES; two real crashes still give the message, and another Renderer then plays. **[not run]:** pictures drawn with OpenGL ES there.
- Players whose setting was changed by the old fault keep OpenGL ES until they set it back.
- Test: `SKIES_CRASH_AT=vulkan`, `shaders` or `background` crashes there.

## `SKIES_PICTURE_LOG=1`: who was late with a picture (v0.95.2, 2026-12-27)
- Measuring only. For each picture: when the game copied it, when it was drawn, shown and doubled, with the disc reads, the new shaders and the pack's
  textures beside it. Kept in memory for 6 minutes and written at the end, so that writing disturbs nothing.

## A battle on its way to 2x at 60 fps (v0.95.2, 2026-12-27)
- 60 fps stays on during the climb only with time to spare. That was asked during the climb, which takes that time itself. On a middle device the
  answer flipped.
- Now it is asked once, at normal speed: the game's thread must sleep more than 55% (`InterpClimbSpare`). That answer holds for the climb.
- A climb that falls behind is the last with 60 fps in that fight.
- What began at speed starts recording only after one second there, since the share still holds the slower pictures before it.
- Log with `SKIES_SOUND_TRACE=1`: `[interp] climb with 60 fps` or `without`, `(one fell behind)`. `SKIES_INTERP_SWITCH=0`: as before v0.95.1.
- **[not run]:** no log shows the line yet. Test on a middle device: new, old, old, new.

## Sparks of one object are told apart at 60 fps (v0.95.2, 2026-12-27)
- One object of `eff_sparcAnim` draws several sparks (a scene's beams and splinters), each only while its middle is on the screen. When one went and
  another came in the same picture, the in-between paired the two: a beam stood in front of the ship for one in-between (`me017h`).
- Each spark has a size of its own. The game puts it in the object's work area before it draws the spark, and now it is part of the name
  the draws are paired by (`SparkOf`, `PairName` in `interp60.cpp`).
- **[run]:** the wrong in-between went from 6,332 changed pixels to 72. In eight other places, 0 of 5,104 in-betweens got better or worse.
- `SKIES_INTERP_SPARKS=0` turns it off, to compare.
- Probably an old fault: the pairing is unchanged since v0.95.1. It was not seen there itself.
- Not covered: 62 emitters whose sparks all have the same size. The size can't tell those apart.

## The window opens in the middle on Windows (v0.95.2, 2026-12-27)
- The window was placed after the graphics had started, so it stood in a corner for the first seconds.
- Aurora now calls the program with each new window while it is hidden, before the graphics take its size (`aurora_set_window_created`,
  `recompcore-aurora-window-created.patch`).
- Log: `[video] window WxH at X,Y (free area WxH)`. **[run]** on one PC: `window 1707x960 at 1066,581 (free area
  3840x2088)`, the middle with its frame. At 150% and on a second screen: **[not run]**.

## V-Sync by the screen's rate: a trial, off (v0.95.2, 2026-12-27)
- At 60 fps on a 60 Hz screen without V-Sync, two pictures can fall into one refresh, and one of them is lost.
- One laptop, one town, 60.02 Hz: 12.0% lost without V-Sync, 3 of 34,253 with it, at the same speed **[run]**. The delay to the screen went from 10 to
  17 or 18 ms. That was the V-Sync setting players already have.
- `SKIES_VSYNC_AUTO=1` chooses by itself while the player hasn't (no `VSync` in `GFX.ini`). **[run]** on one Windows PC: on, at 59.990 Hz.
  - On when the screen is faster than the game's fields, but less than 1.5 times. On a Mac, or with Frame rate at Display, also above that.
  - Off on an equal or slower screen: there the queue of pictures would hold the game back.
  - Off while the window is hidden, and never in the Steam Deck's Gaming Mode or on Android.
- It takes plain Fifo (`recompcore-aurora-vsync-fifo.patch`). The setting's own way shows a late picture at once, torn.
- Log: `[video] V-Sync Auto: on (the screen N Hz, the game N)` at each change. `SKIES_DISPLAY_HZ=N` stands in for the screen's rate.
- **`SKIES_VSYNC` only counts by being there:** `SKIES_VSYNC=0` turns V-Sync on.
- Before it can be a default: full screen, a window moved between two screens, a minimised window with music, battle speed 4x, 40 minutes.

## How busy the two threads are (v0.95.2, 2026-12-27)
- Since ws65 a line more when the sound ran out in those 5 seconds: `[sound] ran out 3 times, 41 ms in all, the longest 22 ms` (a player's v0.95.5 log, i7-3770, showed the slow places but not the cutouts).
- Every 5 seconds, beside the speed: `[time] game 71%, waits for pictures 4%, spare 25%; pictures 38%, present 2%`. Linux, Windows and a Pocket 5,
  normal speed **[run]**. The Pocket 5 in a town: `game` 67% at 1x with 60 fps, 77% at 2x; in fights at 4x 84%.
- `game` near 100% with a speed below 1x: the processor, with the game's own work. `pictures` near 100%, or long waits: the processor, with our drawing.
- `present` up, and much slower at 4x than at 1x: the graphics card or its driver.

## The window held with the mouse stopped the game (Windows, 2026-12-29)
- While the title bar or an edge is held, or the window's menu is open, Windows reads the window's messages in a loop of its own, and SDL's call returns only
  when the player lets go. We made that call inside the present, with the input lock held: the game waited for the lock within one field, its sound ran dry
  40 to 90 ms later. In a player's log: 0.58x for 5 s, "present" 49 %, "waits for pictures" 0.
- Giving the lock back is not enough: the game may be only one picture ahead of the video thread and would stop there.
- Now `VideoLoop` reads the messages between two items (`ReadWindowMessages`), and a timer on the window (`window_timer_win.cpp`), which Windows should run in its
  own loop too, does the video thread's work meanwhile (`StepsWhileHeld`). The presents in it leave Windows' messages alone (`SDL_WINDOWS_ENABLE_MESSAGELOOP`).
- `SKIES_WINDOW_HOLD=0`: as before. The log says `Windows held the window's messages for 3.6 s`. Linux has no such loop; macOS perhaps for an edge. **[not run]**

## A click in the open menu with the mouse camera on (2026-12-30)
- Whether the mouse is the camera's, and whether the menu is open, was only noted while the menu was closed. So with Mouse camera on, a click on a row took the
  mouse for the camera and the row wasn't chosen, and in the Steam Deck's Gaming Mode the cursor stayed hidden over the open menu.
- Now both are noted at each read of the controller (`MouseFollowsMenu`). The cursor stays while the menu is open.
- **[run]**, a Windows laptop, Mouse camera on: three rows clicked, 3 of 3 chosen, with v0.95.6 0 of 3. The controller there was a virtual one. macOS, Linux and a Steam Deck in
  Gaming Mode: 3 of 3 too. The pointer stays in the open menu (Linux and Deck: in all looks, v0.95.6 in none) and is gone after closing; the camera still turns (Linux, macOS).

## The build after v0.95.6 as a whole (2026-12-30)
- **[run]**, map and a fight, no crash: Linux on three discs (without the speed limit, 41 of 41 checks each); macOS and Android on three discs, a Windows laptop and a Steam Deck (USA), all at 1.00x.
- **[run]**, Linux, three discs: a save and a quick save of v0.95.6 load; the game file and the saves on the card stay as they were.

## Sound on a computer that is only just fast enough (2026-12-29)
- A player's v0.95.5 log (i7-3770, no FMA; "audio cutouts"): in 44 minutes the pictures came late 32 times by 43 to 196 ms for eight in a row, half of them
  under 64 ms. 40 ms of sound are kept ready (Android 60). The log doesn't show the holes in the sound themselves: a shorter stop is heard and not logged, a
  stop of the pictures alone is logged and not heard.
- Now the amount grows where the sound runs out again and again: 20 ms more after the second time in two minutes, up to 60 more, 20 fewer after five quiet
  minutes (`GXRuntime/backends/aurora/audio_cushion.h`). A lone stop (a loading place on a fast computer) changes nothing: the sound isn't later there.
- **[calculated]** if each of those 32 moments was heard: 11 with this rule. It doesn't help where the game is too slow all the time: the queue never fills there.
- The price: up to 60 ms later sound against the picture, only there. `DOL_AUDIO_CUSHION=0` turns it off; the log says `[sound] 60 ms kept ready, 40 before`.
- The rule's test: `tools/sa-audio-cushion-test.cpp`, passes on Windows **[run]**.
- **[run]**, a laptop held down to about that speed (80 % of the game's thread, me101b and the world map, 325 s, three rounds): from 60 s on 43 to 125 ms of holes a run before, none now. In the first
  minute, before it has filled, about as many as before (10 a run). Held down further it is no clear gain: there the game is too slow for seconds. At normal speed nothing changes.
- `SKIES_INTERP_AUDIO=1` (only the Steam Deck has it by default): the in-betweens give way before the sound runs out. The same three rounds: no hole at all, but a quarter fewer in-betweens, and at normal speed it once took
  some away for nothing. A third value, `2`, was tried and is out again: only while the game's thread has under 25 % to spare (`SKIES_INTERP_AUDIO_SPARE=N`), and each such time counts for the cushion like a hole.
- **[run]**, the same laptop, all three values three times: from 60 s on no hole in any of the nine, so the cushion alone does it. First minute: 6, 7 and 10 gaps with nothing set, 3, 6 and 5 with `2`. At normal speed `2` never acted. On a Deck it kept 13 more in-betweens at 3x, but 19 ms of holes instead of 11 **[run]**. No gain, so its code went out.
- Less than 2 ms left at a packet is a real hole nearly always: 37 of them in 20 Deck runs, in 31 the device had asked in vain **[run]**.
- Where that player's computer is full: the first Valuan ship (`me101b`), 90 to 97% of the game's thread without any in-betweens, by the amount drawn. The missing
  FMA is 4 to 5% of it.

## The same Dawn, the same id: players keep their prepared shaders (v0.95.2, 2026-12-27)
- Dawn puts its own commit id in front of every key in the shader cache (`dawn_cache.db`). `git am` writes the time into a commit, so each build of our
  patched Dawn had a new id. Every update made all shaders new: 35 to 40 s on a Pocket 5.
- `tools/build-dawn-package.sh` and `tools/ci-dawn.sh` now give the commits the patches' own dates (`--committer-date-is-author-date`). The same patches on
  the same Dawn give the same id. Tried with git alone, three times each way: one id now, three before **[run]**.
- **The first version with it prepares everything once more.** It pays from the next one on. An update that keeps them: **[not run]**, it needs two versions.
- What still makes them new: a new graphics driver, another renderer, a changed Dawn or patch, a change to how our shaders are written.
- To check two builds: the line `Dawn commit:` in both logs must be the same for each system.

## Small ones (v0.95.2, 2026-12-27)
**[not run]**, but for the mouse camera.

- **Mouse camera:** a turn that was still going on is dropped at a new map, in a fight or scene, and behind the menu. Before, the camera could turn by
  itself in the next place (`menu.cpp`). **[run]**: 45 turns before a door and none behind it (v0.95.1: 55 left over); 22 before a state was loaded, none after.
- **A state loaded inside a held cutscene shot:** the memory of the shot before starts anew, so no picture is held for a cut that wasn't there (`s_cuts_anew`, `video.cpp`).
- **After a state load** the coordinate count and the marks of a changing model start at 0 (`hw_gpu.cpp`).
- **A run without a window** no longer keeps a list of all vertex arrays (`VideoCommands`, `video.cpp`).
- **60 fps, the camera's own motion:** only parts with three float coordinates are used for it. With two, the code read past them (`interp60.cpp`).

## Less work for processors without FMA: matrices, sine and cosine (v0.95.3, 2026-12-27)
Marks: **[run]** = seen in a run. **[not run]** = only read or built, nothing has shown it yet; take the mark out when a run has.

FMA is an instruction that multiplies and adds in one step. Intel has it since Haswell (2013). Without it each such step of the game is worked out in
several. Two cuts, in the module only. No new game patch, and the game's results, cycles and dispatches are the same.

**1. The matrix routines without FMA** (`affine_routines.h`, `affine.cpp`)
- The faster ways of `PSMTXConcat`, `PSMTXMultVec` and `PSMTXCopy` ran only with FMA. Now every x86-64 processor has them; they need SSE2.
- Without FMA a step is a product and a sum in doubles, then rounded to a single. The product is exact. The result can only be wrong when the sum lies
  exactly halfway between two singles and lost something. Then the loss is worked out, and if there is one, the recompiled routine does the matrix.
- The three routines are in `affine_routines.h` once. `affine.cpp` includes it twice on x86-64, once on ARM.
- `MODERNGEKKO_NO_FMA3=1` forces this way on any processor. `SKIES_AFFINE=0` and `=product` as before.

**2. Sine and cosine from a table** (`sine.cpp`; for every processor)
- The game asks for the same angles again and again. An angle seen before now comes from a table of 2,048 places.
- **Nothing in it is our own:** a new angle runs in the recompiled routine, and what that left is kept (registers, flags, stack, cycles).
- The time slice ends where it did: a kept angle is only taken when its cycles still fit.
- `SKIES_SINE=0` turns it off. `SKIES_SINE=verify` runs the routine at each hit too and compares everything.
- Log at the end: `[sine] mode 1: N calls, N from the table, N kept, N late in a slice, N left; N differ`. The last number must be 0.

**The same as before [run], Linux, three discs:**

| Check | Result |
|---|---|
| `tools/sa-affine-test.sh`, with FMA and without | all the same: 100,000 matrices, about 203,000 sines and cosines a disc |
| Opening (N) and world map with a fight (M), `SKIES_SINE=verify` | 80.6 million calls, 70.6 million from the table, 0 differ |

Share from the table: opening 88% on each disc; world map 89% USA, 79% Europe, 88% Japan.

**Measured [run]:** processor time of the whole program (user time), run M, no pictures drawn, no speed limit, Linux, one PC with a processor of 2021. "Without FMA" is
imitated there: `MODERNGEKKO_NO_FMA3=1`, and FMA and AVX2 off in glibc. Medians.

| | USA, 110 s of the game | Europe, 90 s |
|---|---|---|
| Without FMA, as before | 24.48 s | 18.61 s |
| + matrices | 21.77 s (-11.1%) | 17.02 s (-8.6%) |
| + sine and cosine | 20.91 s (-14.6%) | 16.31 s (-12.4%) |
| With FMA, as before | 20.35 s | 15.94 s |
| + sine and cosine | 19.99 s (-1.8%) | 15.76 s (-1.1%) |

- With FMA the gain is close to the spread of the rounds: don't build on it.
- Four rounds each. Europe without its first: the PC was busy, and all five kinds took 1.7 times as long. With it, the median says -11.6% in place of -12.4%.
- It is processor time, not a picture rate. Nobody has measured one.
- **[not run]:** a real processor without FMA; the times on Windows, on a Mac, on a phone; Japan's times.

**The false alarm on the European disc**
- `verify` said 1,281,562 differences in the opening, and `sa-affine-test.sh` had passed. No sine was wrong.
- **Cause:** a return in the generated code first looks whether the place it goes back to lies in its own part (512 bytes). If so it jumps there and goes
  on. In Europe the sine's return and one of its callers (`0x8026515C`) lie in the same part. So the routine came back only at its caller's end, and `verify`
  compared two different moments. New angles from there weren't kept either.
- **Now** the routine gets an address without code to come back to when it learns or checks an angle for that caller, and the real one is put back
  afterwards (`GoesOnInCaller`, `Real` in `sine.cpp`). Europe's opening went from 53% from the table to 88%.
- **Why the test passed:** it used one made-up return address, the same on every disc. `sa-sine-test.cpp` now takes all 22 places a disc that call the two. It finds
  the old fault at case 193.
- **Lesson:** test a routine that stands beside the generated code from every place that calls it, and in the game on three discs, before it counts as done.

## The old unpacker's native version is gone (v0.95.3, 2026-12-27)
- `mapdecode.h` did the game's old unpacker for three files. The game patch has had its own unpacker for a while, so it was never asked: `attempts=0` in every log.
- Out with it: `SKIES_MAP_DECODE`, `SKIES_MAP_DECODE_TRACE`, `SKIES_MODEL_TRIAL`, `SKIES_MODEL_FOLD`, the `[mapdecode]` lines, and `unpacked:` in the `[tuning]` line.
- No gain anybody can see. A rule that can't act any more can't act wrongly either.
- **[run]**, Linux, three discs, opening and world map, against v0.95.2:
  - Without the Deck tuning: the same dispatches, cycles and load waits.
  - With `SKIES_DECK_TUNING=1`: the opening is the same. On the world map the cycles are the same, with 18 to 24 dispatches more.
  - Why: about 66,000 repeats of a wait are now skipped by `LoadWait` and no longer by the disc wait's rule. `[loadwait]` goes up by as many as `[mapfold]` goes
    down, but for 3 or 4. `LoadWait` lets those run, because it wants to see one more first, and each takes 6 dispatches.
- On a real Steam Deck: **[not run]**.

## V-Sync Auto: no answer before the game has a picture rate (v0.95.3, 2026-12-27)
- Before the game sets up its picture, the picture registers' start values say 119.88 fields a second. `ViFrameCycles` now says 0 there, which means "not known yet" (`hw_vi.cpp`).
- It could only show on a screen of about 120 to 179 Hz: V-Sync on for a second, then off. The trial is still off by default (`SKIES_VSYNC_AUTO=1`). **[not run]**

## Fewer vertices left to the module (v0.95.3, 2026-12-27)
- `vertexloop.h` left a call to the module whenever a sum lay halfway between two singles, or a number was small.
- Now it works out whether the halfway sum lost anything. If not, it rounds as the fused step does. Small numbers are judged by what they are multiplied by.
- One picture of the red alarm's dungeon: 96 of 454 calls went back to the module before, none now. About 0.6% less work there, 0.2% in a town, nothing in
  a fight **[run]** (a saved moment of each, timed by itself).
- `SKIES_VERTEX_LOOP=verify`, three discs, opening, world map and fight, Linux and Windows: 24 million checked, 0 differ **[run]**.
  On a Mac or a phone: **[not run]**.

## 60 fps: cuts in fights that no rule saw (v0.95.3, 2026-12-27)
- Between two pictures of the game, 60 fps draws one more. At a camera cut there must be none, or both views are mixed. Two kinds of cut got through:
  - **A jump while the camera was turning.** A turn counted as a cut only at more than 4 times the step before it. Now a turn over 75 degrees or a move
    over a quarter of the distance is always one in a fight. The largest real swing in 36,438 logged pictures: 64 degrees, 0.196.
  - **The camera flies over a fighter's head.** The game's "up" is fixed, so the picture turns round in one step: 177 degrees, though the camera
    looks only 44 degrees further. Now a whole view turned by more than 120 degrees is a cut, wherever it happens.
- A cut means what it always did: the real picture stays 1/60 s longer. The game itself doesn't change.
- A picture that turned round still counts as movement. Else the field's rule would take the rest of a quick turn for cuts too.
- How rare: 7 different ones in 43,624 logged pairs of fight pictures, and one jump. In 27,654 pairs outside fights: none.
- **[run]**, Linux, against the same build without it:
  - Ordinary fight (P), three discs, and world map with a fight (M), USA: only the pictures that turned round differ. The end numbers are the same.
  - Opening (N), three discs, without a fight: 0 lines differ. With the fights after it, one more cut in Europe: the camera goes over Aika's head
    (looked at). USA and Japan the same as before.
  - P in Europe and M were run before the last of the three commits, which concerns the picture after a flip only.
- `SKIES_INTERP_CUT_FAR=0` turns it off. `SKIES_INTERP_CUT_LOG=1` shows each picture's turn and move.
- `SKIES_INTERP_FLAT=1` is a test switch, off: no in-between that squashes somebody who turns round in one step. `=2` only counts them. **[not run]**

## 60 fps: sparks of one size (v0.95.3, 2026-12-27)
- *Sparks of one object are told apart* (v0.95.2) goes by a spark's size. 62 emitters give all their sparks the same size.
- Those now also carry the spark's number. The game leaves it in the object's work area with the spark's places (`SparkOf`, `interp60.cpp`).
- By calculation, 47 of the 62 move at all, and two scenes can show the fault now and then: `me116c` (about 1 run in 5) and `me240a` (1 in 7), for one
  in-between each.
- **[not run]:** those two scenes, with and without. A clean picture there proves little by itself, as the fault comes only by chance.
- `SKIES_INTERP_SPARKS=0` turns off both.

## Lists wait at normal speed (v0.95.3, 2026-12-27)
- The game counts in pictures how long a direction is held. After 15 pictures the choice box of a talk moves on by itself, after 30 the world map's
  menu, and then by a line in each picture. With **Field speed** at 2x that came after half the time and ran twice as fast.
- While one of the two waits for the player, the field now plays at normal speed, as a battle does while you pick commands (`PickingInField`, `menu.cpp`).
- It looks for the two tasks in the game's list of tasks, from its very beginning: the map's menu hangs before the place where the battles start to look.
- **[run]**, USA, at 2x, down held for 0.45 s and 0.8 s: 13 lines in the choice box and 18 in the map's menu without it, 1 with it, as at normal speed.
  Europe and Japan: **[not run]**.
- `SKIES_LIST_SPEED=0` turns it off. Log with `SKIES_SOUND_TRACE=1`: `[speed] a list in the field: normal speed`, then `over`.

## One rule for a sped-up field and battle (v0.95.3, 2026-12-27; off by default)
- **`SKIES_SPEED_RULE=1` turns it on.** Off, the speed works as in v0.95.2. It stays off until a phone, a Steam Deck and longer runs have been measured.
- What it is for: a device that can't hold the chosen speed. Until now battles gave way late, the field didn't at all but stepped down after a while,
  and at every door it began again.
- `speed_rule.h` is one rule for both. It is asked 60 times a second:
  - **Giving way:** from 8 ms behind the clock on, all the way at 24 ms. The sound in hand is 40 ms (60 on Android).
  - **Settling:** after 0.2 s behind, the most it plays at falls to what the device really gave. One short stop alone doesn't lower it.
  - **Up again:** as far as the game's thread has time to spare. If it shows none, a quarter more is tried after 30 s, then after longer and longer waits.
    A try that fails goes straight back.
  - The world map, other maps, battles and ship battles each keep their own.
  - A new place starts fresh, once a minute at most.
- The message "(the most this device keeps up with)" comes once it has settled, and again only when it is lower or 5 minutes have passed.
- **It can't prevent the first gap in the sound.** It sees the delay only when it is there. It keeps it at one or two.
- `tools/sa-speed-rule-test.cpp` drives it on a small model of a device: heat, a slow graphics chip, single stops, doors, a long heavy fight. **[run]**
- **On a PC that is never late it changes nothing [run]**, Linux, three discs: field at 2x, the same end numbers with and without; fights at 4x, compared in
  real time. Walking through a town at 2x: **[not run]**.
- **On a laptop that gets hot [run]**, field at 2x, two sets of three runs each way: 107 to 193 gaps in the sound without it, 0 to 4 with it. Average speed
  1.54x without, 1.70x with. Runs of one kind differ by up to 0.5x, so that says "not slower", no more. One run changed its speed 12 times.
- **[not run]:** a phone, a Steam Deck, a screen of 40 Hz, runs of 10 minutes.
- Known price: on a device whose clock follows the work, the last quarter of the speed can take 30 s to come back. The old rule jumped up at every door, and
  often had to come down again.
- Log with `SKIES_SOUND_TRACE=1`: `[speed] field: at most 1.75x from here (was 2.00x), 25 ms behind, 3% to spare`.

## Anti-aliasing: the right shaders are prepared (v0.95.3, 2026-12-27)
- The menu set the player's count after Aurora had read the list of shaders. So with anti-aliasing on, "Preparing shaders" made all of them for no
  anti-aliasing, and the game made the right ones during play: pieces came a moment late. This was so in every version that prepares shaders.
- `AuroraBackendConfig::msaa` now gives the count at the start (`recompcore-aurora-msaa-at-start.patch`). Aurora limits it to what the device can do.
- That alone wasn't enough: a row recorded without anti-aliasing was still made without it. Of the list's shaders 1,215 were made that way, for nothing,
  and only 166 for the player's count (counted with the reading code alone, outside the game).
- So now every row is made for the count in use (`recompcore-aurora-one-sample-count.patch`). Only offscreen passes would need the others, and nothing here
  opens one (`GXCreateFrameBuffer`).
- At the end of the preparation, the driver's results that this start didn't use are deleted. Before, those were the right ones, so it came back at every start.
- **[run]**, Linux, 4x, one town, 40 s. Draws left out, added up over all pictures (a piece counts again in each picture that lacks it):

| | Empty store | Second start |
|---|---|---|
| Before | 12,474 | 8,791 |
| Count at the start only | 173 | 0 |
| Both patches | 0 | 0 |

- Without anti-aliasing: 0 with both patches **[run]**. By the code nothing changes there; the program before them wasn't run for it.
- Another place can still miss a few: the list doesn't have every shader of the game.
- Players with anti-aliasing wait for the whole preparation once more after the update. Their kept results are for no anti-aliasing. (By the code.)
- **[not run]:** 2x and 8x (the test computer draws in software, which has only 4x), a phone, the Deck, Windows, a Mac.
- To check: no line "MSAA 1x -> 4x" after "shaders prepared". With `AURORA_LOG_SKIPPED=1` no line "draws skipped".
- A change of anti-aliasing during play still makes shaders as they are needed; the menu says so.

## Display rate: the picture's edge in a fast turn (v0.95.3, 2026-12-27)
- An in-between shows a little of what only the picture before had at its edge. So the game patch draws beyond the edge, towards where the camera looked
  one picture earlier (`turn.c`). The program says how far: as far back as its earliest in-between lies.
- In display rate mode that was 0.85 of the turn, but an in-between can lie at the very beginning. Now it is the whole turn. At 60 fps it stays half,
  which is where that in-between lies.
- What was seen: a torch's flame that the picture before had left out, as it lay between 0.85 and 1. So it had no partner there, and the in-between showed
  it where the next picture has it, 12 degrees off.
- **It doesn't cure everything that comes in.** On the side the camera turns to nothing is drawn beyond the edge. A piece that comes in there has no partner
  in either mode, and stands too far on for one step of the game.
  (Since v0.95.4 it takes the camera's motion, outside fights: *new pieces in a camera turn*.)
- **[run]**, Linux, USA, one town, a turn of about 12 degrees a picture. This was the 60 fps mode with every in-between at 0.02 (`SKIES_INTERP_T`), as that can
  be repeated: the flame is right, 174 of 174 real pictures the same. The game's work grows by 0.1%.
- **[not run]:** the same turn on a fast screen.
- `SKIES_INTERP_EDGE=10` to `99` sets the room in hundredths for a test, `=2` the whole turn, `=0` none.

## Rumble that ends (v0.95.3, 2026-12-27)
- Aurora started a rumble without an end. SDL never stops such a one by itself, so a controller that lost port 1 in a rumble shook on.
- Now it ends after 3 seconds unless it is sent again, and `SiPollDevices` sends one that goes on again every 60 polls. The two belong together.
- Also still: when the app goes to the background (Android), and before the graphics close. A run with a press script doesn't shake the controller at all;
  `SKIES_PRESS_HOST_PADS=1` brings it back.
- SDL ends a rumble only while the window's events are read. So one goes on if the whole program hangs, and may after a crash or a forced end.
- `tools/sa-rumble-test.py` (Linux) follows the game's motor command to SDL's call, on made-up controllers. `--old` is for the code before: it must fail. **[run]**, 27 December: all lines
  good; the code before fails.
- **Android, to the background:** `SkiesGameActivity.onStop` ends the motors, on Android's own thread, and again after 0.1 and 0.5 s, because the game plays
  on for some pictures. Not from SDL's side:
  - In SDL's event watch the call can wait for ever: SDL holds the watches' lock, the rumble wants the controllers' lock, and Android's input thread takes
    the two the other way round when a stick moves.
  - After the poll it never runs: SDL 3.4.10's `Android_PumpEvents` handles the pause and sleeps inside the same call. On a Pocket 5 the motor went on for
    up to 3 seconds, 6 times of 28.
  - **[run]** on a Pocket 5: 26 Home presses, no vibration goes on after `onStop`, the next one comes after coming back. **[not run]**: a controller with
    motors of its own.
- **Android, a pad without a motor:** SDL leaves `SDL_PROP_GAMEPAD_CAP_RUMBLE_BOOLEAN` out, and Aurora took that for yes, so a Pocket 5 never shook. Now the
  device's own motor does it (`recompcore-aurora-device-motor.patch`). **[run]** on a Pocket 5.

## 60 fps: a fast turn of the world map's camera (issue #24, v0.95.4, 2026-12-28)
- With the camera turned far around the ship and then let go, it swings back: 48 degrees in the first step, then 43, 39, 35 and so on. The rule for camera
  cuts took these steps for cuts, up to 23 in a row, and each lost its in-betweens.
- Now a turn under 60 degrees is no cut there when the camera only goes around the ship (`SwingsAround`): on the world map, about as far from the ship as
  before (a tenth), and the ship itself hardly moved (a quarter of that distance).
- **[run]**, Linux: 69 cuts before in the USA and Japan, 49 in Europe. Now 3 each, all at the start of the map. The real pictures are the same.
- With in-betweens at such angles, two more things showed. Both were there before at smaller steps too (v0.95.3 on a Mac: a torn sign at the start
  of a swing at Pirate Isle, Europe), only more rarely:
  - **The cloud wall** (`fldStorm1`) had strips missing. It is the one thing there that the game sends with its real matrix. All else on the map has its
    points in the view already. A matrix without a match stood where the next picture has it. Now it goes along with the turn, if the picture before has one
    of its kind that the turn takes to the right place (`turn_new`). **[run]**, three discs: the wall is whole.
  - **A place's name sign** was torn: "Pirate I" in one place, "sle" in another. The sign hangs on a place of the map but is drawn flat. `VertexJumps` lets
    a coordinate move by half its own value, which on the screen is its way from the left edge. So left letters jumped and right ones went halfway. Now
    what is drawn flat and moves by more than 50 in a step over 5 degrees stands where the new picture has it, all of it. The middle of each draw counts,
    so the compass still turns smoothly. **[run]**, three discs: three pictures changed, all in Europe, and the sign is whole in them.
- All of this is for that swing only. `SKIES_INTERP_CUT_SWING=0` turns it off. `SKIES_INTERP_CUT_LOG=1` shows each step's turn, the new matrices and the
  flat draws that stand.

## 60 fps: new pieces in a camera turn (issue #24, v0.95.4, 2026-12-28)
- A piece that just came into the picture has no match in the picture before. A piece of a large object follows that object. A rock of its own
  stood where the next picture has it, half a step ahead of all else.
- Now it takes the camera's motion, as if it stood still in the world (`MoveNewcomers`). Left out are:
  - what is drawn flat, and what belongs to no object;
  - snow, rain and storms;
  - large sheets, over a quarter of their distance: they may hang on the camera, like a sky;
  - what goes its own way: most of its object, or of its kind, didn't move with the camera.
- Over 20 degrees a step nothing is moved, as that may be a cut that no rule saw. In the world map's swing, which is known to be none, up to 60 degrees
  count, and large sheets too if most of their kind went with the camera.
- **Not in fights.** An effect can have several layers, and only some of them are new pieces. Aika's blade came apart that way.
- **[run]**, Linux, USA, every in-between at the very beginning of its step, where it should look like the picture before:
  - Maramba, first person, turning: 186 in-betweens, 8 clearly better, none worse.
  - A room with a fast turn: 1 of 174 better, a plant, none worse.
  - A fight: 98 in-betweens, all the same as without it.
  - The real pictures are the same everywhere.
- **[run]**, Pocket 5, more time a picture: 0.06 ms in a village. On the world map with a fight at most 0.13 ms, but for one stretch of the log.
- `SKIES_INTERP_NEWCOMERS=0` turns it off, and with it the cloud wall's matrices above.
- `=2` also lists each picture's new pieces in the log, `=3` lists them and moves nothing.

## SDL's search for controllers (v0.95.4, 2026-12-28)
- SDL asks all input devices again (`hid_enumerate`) when the system reports a device that comes or goes. On Windows and Linux it did so for ANY device: a
  printer on the network, a sound output, a disk.
- The search runs in `SDL_PollEvent`, for us on the video thread and under the input lock. The game's thread waits for that lock at its next pad read. So the
  picture stops for the length of the search, and the sound can run out. This part is from reading the code: no such stop was caught in a running game.
- **[run]**, one Windows PC, SDL 3.4.10: 99 to 160 ms after at least 12 seconds without a search, 5 ms right after one. In about two minutes Windows reported
  two groups of six changes, by themselves. The kinds were looked at in one group: no input device among them.
- **[run]**, Steam Deck: 8 to 9 ms a search, no change reported in a minute.
- Now only what `hid_enumerate` can list starts a search: HID devices, and USB devices in a build with libusb (ours has none).
  `recompcore-aurora-device-search.patch`; Aurora's CMake changes SDL's source after the download.
- macOS asks for HID devices only already. On Android the search is a walk through a short list in memory, so nothing is changed there.
- **[run]**, Linux and Windows, made-up notices: before, every one started a search. Now only the HID ones do.
- **[not run]:** a real controller that is plugged in during the game with this build.

## Controllers on a thread of their own on Windows (v0.95.5, 2026-12-28)
- When a controller comes or goes, SDL searches all input devices: at once, and again 0.3 and 2 seconds later. v0.95.4 stopped the searches that other devices
  caused. These are the ones that are left.
- On one Windows PC a search takes 100 to 200 ms. Nearly all of it is two built-in devices that are no controllers and answer slowly after a rest. A PC without such
  devices should have a much shorter stop; how many players have one isn't known.
- The search ran in the window's event loop, and the game waited for it. Now `SDL_UpdateGamepads` has its own thread (`PadThread`, video.cpp), and
  `SDL_HINT_AUTO_UPDATE_JOYSTICKS=0` takes that work out of the event loop.
- A thread alone isn't enough: SDL holds its own lock while it searches, so any question about a button would wait too. Hence `s_pad_mutex`, which the
  game and the pictures only try to take. Where both are needed, `s_input_mutex` comes first.
- During a search:
  - the game goes on with the last buttons it read, so a held button stays held;
  - a change of the rumble goes out at the next field;
  - an open menu keeps its last picture.
- Only on Windows. macOS tells only the thread that set SDL up, Android has a short list in memory, and a Steam Deck needs 8 to 9 ms.
- **[run]**, Windows, SDL's own search message sent to the running game: before, 5 sound gaps of 41 to 124 ms in 6 searches. Now none, with 5 searches of 126 to 199 ms
  beside the game.
- **[run]**, Windows, a real DualSense Edge, plugged in four times and pulled three times: 21 searches of up to 194 ms, no stop from them.
- **[run]**, Windows, the same controller, plugged in four times and pulled three times, with the menu open and in fights while it vibrated: searches of up to
  192 ms, no sound gap near any of them. Before this change a stop of 723 ms was seen once in such a pull.
- A very quick tap that falls wholly into a search can be missed. Before, the whole game stood still then.
- `SKIES_PAD_THREAD=0` is the old way. `=1` turns it on under Linux and in a run with a press script too, which otherwise keeps the old way.
- Log: `[input] controllers on a thread of their own`, and `[input] SDL looked for controllers for N ms (the game goes on)` from 20 ms on.

## The wait for the memory card (v0.95.5, 2026-12-28)
- When the game opens the card, it asks for the result again and again while 40 KB are read. That is about 80 ms with nothing else to do. On a Pocket 5 it was 19 ms
  of work for 16 ms of sound, so the log had 2 to 4 gaps of 3 to 8 ms there. Nobody could hear them: the game is silent at that point.
- `LoadWait` skips three of these loops now: a slot is opened, a slot is looked at, the list of saves. It skips whole trips up to just before the next event, so the
  card, its interrupts and the game's time stay where they were.
- **Trap:** their place is the return from the look at the reset button (`801A2568`, USA), not the one from the card's result (`801A2570`). The first
  try used that one and skipped nothing: the module goes on by itself from one function to the next, and only a function that turned interrupts on leads back through the main loop.
- Skipped only with the reset button up, and not after a reset that chose one of the games on a disc (`800030E3`): there the button counts as pressed for
  a moment at a time.
- A missing card answers at once. A broken or full one ends the loop with an event, as ever.
- **[run]**, Linux, three discs, Continue and play, on and off: the pictures and the guest's cycles are the same. 276,000 to 279,000 trips are
  skipped at the card, 1% fewer dispatches. The numbers of dispatches and trips change, so a test must not compare those with v0.95.4's.
- **[run]**, Steam Deck, starts with Continue: before, 60 fps went off for the sound at 5.9 s in 40 of 44 runs, just as the game begins. With it, in none of 9.
- **[run]**, Pocket 5, one start with Continue and play: no sound gap.
- Log: `[loadwait] N trips, N of them at the memory card`. 0 of them after Continue means that it doesn't act.
- `[places] 27 of 27 as expected` (24 before): the three new places are checked at the start as well.
- `SKIES_CARD_WAIT=0`: these three loops run as they are.

## The save menu reads the card faster (v0.95.5, 2026-12-28)
- The save menu reads the card's directory and then every save, 40 KB each, and the picture stands still meanwhile. There the card now answers four times as fast.
- Only in a field that runs (mode 6, state 8). The start, Continue, the title's list and every write keep the card's own time.
- **[run]**, Linux, three discs, the save menu opened and a save made. The three discs differ by 2 ms at most:

| Saves on the card | `quick reads` | The picture stands still for less |
|---|---|---|
| none | 160 | 0.12 s |
| 1 | 208 | 0.2 s |
| 7 | 496 | 0.69 s |

- The saves of both ways are whole, differ only in the time played, the time of saving and the checksums, and load with Continue. The card's other saves stay
  as they are.
- A full card (2 blocks free): the game says "Not enough free space.", nothing is written, and the old save still loads **[run]**, three discs.
- **Trap for tests:** a loaded state brings its own memory card. A test with several cards needs one state for each.
- `SKIES_CARD_READS=0` turns it off. `quick reads 0` after a visit to the save menu means that it didn't act.

## A full disk: one message a save (v0.95.5, 2026-12-28)
- With an earlier save still not on the disk, the next one could tell "NOT on the disk" up to six times, once for each of its blocks.
- Now only a write that comes more than a second after the last one counts as a new save and allows a new message.
- **[run]**, Linux, USA, two saves in a row that the disk doesn't take (`SKIES_CARD_FAIL=99`): 9 messages with v0.95.3, 2 now. With `=1`, only the first write fails:
  told once that the save is missing and once that it is there, and all saves are whole on the disk.
- A test with one save proves nothing here: it had one message before, too.

## Map files' reading speed: a trial, off (v0.95.5, 2026-12-28)
- Files that a dark or standing picture waits for come at 16 MB/s, as since v0.95.2. `SKIES_MAP_RATE=32` lets them come at 32 (8 to 128 are allowed).
- About 0.1 to 0.25 s less at a door: calculated, **[not run]**.
- It isn't on because the same files are then unpacked in a shorter time, on the game's thread. A phone has to show first that it keeps up.

## The menu's own letters (v0.95.5, 2026-12-28)
- The launcher and the in-game menu knew only the font folders of Windows, Android and Debian. On macOS and the Steam Deck they fell back to ImGui's pixel font.
- Now DejaVu Sans, regular and bold, is built into both programs and used where none of the known fonts is there. Windows and Android look as before.
- Cut down to Latin, Greek and Cyrillic letters, without hinting: 54 and 39 KB. Bold has Latin only. Japanese isn't in it, so such a folder name shows `?`.
- `tools/make-ui-font.py` makes it. All 584 and 351 letters were compared with the original's by FreeType: the same outlines and widths.
- `moderngekko-launcher-font.patch` must be in ModernGekko before the program is built, not only for the launcher.
- **[run]:** pictures of the menu with the built-in letters on a Steam Deck and on Linux with the system's fonts hidden, nothing cut off. On macOS the log says that
  they are used. A Linux PC with DejaVu installed never uses them, so a test there shows the system's.
- Log: `[menu] no system font known here: the program's own`.

## The menu explains the selected row only (v0.95.5, 2026-12-28)
- The settings pages never scroll. The whole menu shrinks until its longest page fits, and every row carried its description. So on a Steam Deck a description was
  9 pixels high, whatever the text size was set to.
- Now only the selected row's description is shown, in a place of two lines above the footer. The place stays when no row is selected, so the menu doesn't jump.
- Calculated for our letters: 14 instead of 9 pixels on a Deck, 19 instead of 11 in a Mac's window.
- Twelve texts are shorter. **A new description must fit into two lines:** nothing makes room for a third.
- **[run]**, pictures: Linux at 1280x800, a Steam Deck, a Mac (every page, also 640x480 and 1400x560), a Pocket 5 (all 40 rows): nothing cut off.
  **[not run]:** pictures on Windows.

## Touch controls over the open menu (v0.95.5, 2026-12-28)
- Android's touch controls lie over the menu, and the description's new place is under the D-pad, START and C. While the menu is open they are drawn at 20 %
  (`TouchFade`, video.cpp; `TouchMode()` tells the view, which asks twice a second).
- They work as before. The button mapping page takes no taps, so the B on the screen is its way back.
- On the rows for the touch controls' opacity and size they show as they are set, or nobody could see what a change does.
- **[run]**, Pocket 5: every word can be read through them, all of them can still be found, and they are back after closing the menu, after Home and
  after a restart with the menu open.
- A control takes touches a little beyond its drawn edge, over the menu too. A tap on a label right beside the stick counts as the stick.

## The launcher's tabs at large text sizes (v0.95.5, 2026-12-28)
- The built-in letters are wider than ImGui's pixel font. At 160 % four of the nine tab names in the settings were cut ("Graph...").
- When the names don't fit, the tabs lose padding first. Their letters get smaller only where that isn't enough.
  Never below half their size: the first try had no limit, and a window under 380 pixels wide ended the launcher (ImGui stops at a font size below 0).
- **[run]**, Linux with the built-in letters: all nine names whole at 80, 120, 150 and 160 %, and at 160 % in a window of 900x700. At 80, 100 and 160 % it lives in windows down to 250x150.

## The game update after v0.95.5: what is in it (2026-12-28)
- The first new game patch since v0.95.1: **ws61**, on three discs. 171 words differ from ws60. Rows with the SHA-1s: `patches/game/README.md`.
- Every part has a section below. **[not run]** = nobody has seen it in a running game yet.
- A new game patch means new modules (they are made for one DOL) and a new `.dolpatch` for each disc.
- **[run]**, the state of 28 December, replays of the opening, a fight, a ship battle, and a fight with the world map after it, no fault: Linux, three discs (just before the last change of the black floor's cure); macOS, USA, with the fights on Europe and Japan too;
  Pocket 5, USA. The Pocket 5 has 10 to 14 short sound gaps in the opening when the logos and the film are skipped, v0.95.5 just as many.
- **[run]**, speed of that state against v0.95.5, both built on the same machine, a fight with the world map after it at 60 fps, the game's thread for each picture: 3.1 % fewer instructions on the Thor, 3.2 % on the Pocket 5.
  Cycles: 3.7 % fewer on the Thor, the same on the Pocket 5. So no promise about speed or battery.

## Six more story shots without a black strip (ws61, 2026-12-28)
- Six shots in three scenes showed the end of the scenery at the side in widescreen: the throne hall (me230a, four shots), the ship's bridge (me017e) and the
  falling throne hall (me250a). They get a frame of their own now, like the others in `cutscene_shots.c`.
- **Since ws64 five of them are wide again:** the four of me230a and the one of me017e get a piece of their set drawn once more ("A set that ends beside the picture" below). me250a stays framed.
- The list there is full. The new lines stand in `shots.S`, in the fifth code area, and are asked first.
- **[run]**, Linux, USA, the values put into the running game by hand: all six look right.
- **[run]**, Linux, the new game files: the strip is gone in all three scenes (USA), and in me230a on Europe and Japan too.

## The black floor in the Temple of Pyrynn (ws61, issue 19, 2026-12-28)
- In one shot of me109a a large part of the floor is black. The Moon Crystal's glow is a flat sheet just above the floor. The game places a sheet among the late draws by the
  depth of its middle, and here the middle is behind the camera. So the sheet is drawn before the map, writes depth, and the floor behind it is thrown away.
- By code and data the original does the same. Nobody has looked at it on a console or in Dolphin.
- `behind.S`: this one sheet (object 16013 on map 109, the only one with that number there) counts as just as far in front, and is drawn late as in every other shot.
- **Why only this one:** the first cure took every sheet that writes depth and lies behind the camera. Old and new game files side by side, every picture of five scenes, showed two
  that lost something: a bright burst in me028c (`40E9340E`, half a second) and a glow in me250a (`1F16A063`, one picture). The scenes were made with the game's own order,
  so it stays everywhere else.
- **[run]** Linux, USA, every picture against v0.95.5: the floor is there from the third picture after `7A1287F6` on, and `40E9340E`, `1F16A063` and me017h are the same as before.
- **[run]** Linux, Europe and Japan, with the first, wider cure: the floor is there. **[not run]:** those two with this one.

## Less work for the game in ship battles (ws61, 2026-12-28)
- `search.c`: the game looks for one joint of a model (where a beam starts, where a hand is) by building every joint on the way. Now a branch that can't hold the joint is
  counted and passed over. Same joint, same counter, same place in the motion.
  - Calculated with moments of a ship battle's close-up: 20 to 27 % fewer cycles a picture on three discs.
- `late_tasks.S`: the place of a late draw in the sorted list is found by halving, not from the start. 11,650 places on three discs, 0 differ. Ship battle about 2 % fewer
  cycles, world map 0.5 %.
- `cutscene_light.S`: in the very first picture of a scene with a camera cut, an actor's shadow took a light direction of 0, 0, 0. It takes the record's now.
- **[run]** Linux, two ship battles with attacks, old and new game files: 274 of 274 pictures the same (me522a and me550a USA, me550a Europe). me522a Europe: 269 the same, in 5 the command wheel stood one picture apart.
- Cycles aren't time. The speed of a ship battle on a phone is **[not run]**.

## A game update without the disc on PC and Mac (2026-12-28)
- Until now a new game patch asked for the disc again on Windows, Linux and macOS (Android keeps the original).
- `KeepOriginalDol`: an import keeps the disc's own `main.dol` as `sys/main.dol.orig`, with its SHA-256 beside it. A damaged one isn't used.
- `FromEarlierRelease`: for imports made before that. The new patch's runs are laid over the old release's `main.dol`. `earlier-call` lines in the `.dolpatch` turn calls that only
  an old release had changed back. `output-sha256` decides: if one byte is wrong, the launcher asks for the disc.
- `tools/mkdolpatch.py --earlier` checks each old release while the patch is made: without the disc from 0.10.0 to 0.95.5, but **not from 0.92.0**, which had changed 11 places that are no calls.
- **[run]:** `dol_patch_test` and that check, three discs.
- **[run]**, the launcher on Linux: imports of 0.95.5 and 0.95.0, three discs, saves and settings the same, old save states load. Every release's game file from 0.93.0 to 0.95.5 too. 0.92.0 and a file with changed bytes ask for the disc and stay as they were.
- **[run]**, from 0.95.5: the launcher on a Mac, the app on a Pocket 5. **[not run]:** Windows.
- If the disk is full, the launcher says so and keeps the old file.

## A release takes only its own game module (2026-12-28)
- The program compares the module with the game in memory, piece by piece. It let 2 % be different, for tests. But two releases differ in only 80 to 90 of 5,460 pieces, so
  an old module beside a new program passed, and wrong code ran in those places.
- A release's own game file now needs every piece (`VerifyModule(exact)`). A wrong copy in `v3/` is swapped for the one beside the program. If that is wrong too, a message says to extract
  the download again.
- `--module`, `--dol` and local builds keep the 2 %.
- All 18 module files of the releases fit their own game file by 100 %. **[not run]:** the message.

## The vertex loop inside the module (2026-12-28)
- Three of the game's routines turn a model's points; the program has faster ones of its own (`vertexloop.h`). Until now they were used only when a slice of the game's
  time began at the loop's top.
- Now also anywhere inside the three routines (the program alone), and from their first step (`standalone/module/vertices.cpp`, linked into the module like the sine).
- Slices end where they did, so the game's time doesn't change.
- **In a test program only**, a PC with FMA: 2 to 5 % less work a picture (town, map, fight, dungeon). How much it saves alone in the game: **[not run]**.
- Checked: all 13 places that call them, three discs, 0 differ. ARM: 300,000 calls each on two handhelds, three discs, 0 differ.
- **[run]**, `SKIES_VERTEX_LOOP=verify` in the game, 0 differ: Linux, USA 9.9 million loops and 5.5 million calls, Europe and Japan as well; macOS, three discs; Windows and Android, USA. With `SKIES_VERTEX_LOOP=0` the four replays end with the same numbers.
- `SKIES_VERTEX_LOOP=verify` runs both ways and counts differences: the first run with new modules. `SKIES_VERTEX_LOOP=0`: the game's own code, the older small loop too.
- **When a speed profile is recorded:** `SKIES_AFFINE=0 SKIES_SINE=0 SKIES_VERTEX_LOOP=0 SKIES_COPY_LOOP=0`, or the game's own routines are missing from it.
- **`recompcore-module-sine-counters.patch` changed:** in a working tree take the old one out before the new one goes in (`module-template/module.exports`).

## The status lines have a thread of their own (2026-12-28)
- On a Steam Deck writing the log's three lines every 5 seconds could stop the game for a moment, when the disk was busy.
- `LogLater` puts them in a queue and another thread writes them. After a crash the crash handler writes the waiting ones first, so a line can stand there twice; none is lost.
- A status line can stand a little later in the log than a line written after it.
- **[run]**, a test program with a disk that takes 80 ms: held up 0 ms. **[not run]:** a crash, the Deck.
- `SKIES_LOG_THREAD=0`: as before.

## 60 fps comes back sooner after a single stop (2026-12-28)
- After a sound gap the in-between pictures stay off for 12 pictures. If the last stop is more than 10 seconds ago, it is 4 now. About 0.2 s less at 30 fps for each.
- In 60 logs from Decks 78 stops had none before them; the next one after such a stop came after 0.27 s at the earliest. So none would have fallen into the shorter time.
- A second stop gets the full 12. `SKIES_INTERP_LONE_HOLD=12`: as before.
- **[run]**: `sa-audio-pressure-test`. **[not run]:** the Deck.

## A line for each stop of the game (2026-12-28)
- `[wait] 112 ms at 24.036 s: disc, 16384 bytes of e9901000.mld`: from 50 ms on, at most 60 a run (`SKIES_WAIT_LOG=20`: from 20 ms on, at most 600; `=0`: none). It names what the game's thread waited for: the disc, the graphics
  thread, a line to the log, the system (woken late; not on Windows), or none of these.
- `SKIES_WAIT_LOG=0`: none.

## A fight's files are read ahead (2026-12-28)
- A Pocket 5 stood still for 112 ms on the way into a fight: one 16 KB read of `e9901000.mld`, on the game's own thread. Its neighbours took 0.04 to 2.5 ms.
  The file wasn't in the phone's memory.
- Now another thread reads the fight's files first, into a buffer it throws away. After that the system has them in memory. **The game still reads everything itself, the same bytes at the same time of the
  game** (hw_di.cpp `FightAhead`, disc.cpp `ReadAhead`).
- How it knows them:
  - the fight's music (`m0458` to `m0461.samp`) is the first file. The arena's number is in memory by then;
  - the 417 to 420 small files every fight may use are 4.1 MB. They are listed at the start and read each time;
  - `m?###0.std` names its large `m?###.mld`, at least 1.3 s before the game wants it;
  - Cupil has 16 shapes: all of them before the first fight, then the last one seen.
- At most 12.5 MB for a fight, on each disc; 6.5 MB in a usual one. If the files are in memory already, nothing is read from the storage.
- Not reached: the music itself, the voices, the files of an attack later in the fight, and files of our own (Uncensored, Dreamcast).
- **[run]**, this code outside the game with 46 fights and a made-up slow disk: 1,325 of 2,281 reads weren't in memory, with it 107. **[not run]:** on a phone whose memory doesn't hold the files yet, the case it was made for.
- Log: `[ahead] 112 ms for e9901000.mld` from 20 ms on, at most 40 lines: what the game was spared. A `[wait]` line with `disc` in the same place means that it didn't help.
- `SKIES_FIGHT_AHEAD=0`: off.

## Anti-aliasing changed while playing (2026-12-28)
- It always worked without a new start. But a shader program is made for one number of samples, and the ones prepared at the start fit only the old setting. So for a while parts were
  missing at every new place.
- Now the list is prepared again in the background after a change (`pipeline_cache_new_sample_count`), what is on the screen first.
- After each one the thread rests as long as it took, so it needs at most half a core: 40 to 80 s on a phone, about 7 s on a Deck (calculated).
- **[run]:** the threads' test, 12 orders of changes, the thread checker without a warning. In the game: below.
- `AURORA_MSAA_PREPARE=0`: off.
- **The change itself waits** (`pipeline_cache_prepare_samples`). Taken at once, a Pocket Nova showed about 0.6 s of pictures with missing parts. Taken when only the last pictures' programs
  were there, a Pocket 5 still missed parts in every new scene of the first minute.
  - Now the old setting stays until the whole list is made for the new one, what the pictures use first. Then 30 pictures in a row must miss nothing, then it changes.
  - 20 s without any progress: it changes anyway. The log says so, with the number still missing.
  - Choosing another setting meanwhile starts anew; choosing the old one ends it and drops what still waits.
  - Draws are joined (`join_sides`, `join_piece`) while the list is made, only not in the last look: there every draw has to ask for its own program.
  - The menu takes over its values when it closes. So the player gets a message at the begin and at the end, and the row shows the percent when the menu is opened again.
  - While the menu is open the thread rests only a quarter as long (`aurora_set_msaa_hurry`).
  - A game closed before that starts with the new setting: the menu has saved it.
  - **[run]:** the real file with stand-ins for the graphics, the list we ship, the thread checker without a warning.
  - **[run]**, Off to 4x while playing: Pocket 5, three runs with a fight about 5 s after the change: 1,233 of 1,233 made beforehand in about 75 s, 1.00x, no sound gap, no picture with missing parts by the change.
    Pocket Nova: 1,232 of 1,232 in 59 s. Linux: 1,215 of 1,215, no draw left out.
  - It costs memory: about 75 MB (Pocket 5, against a run without a change at the same second), as the old setting's programs stay until the next start.
  - **[not run]:** Windows; macOS with this last form (an earlier one, that waited for the pictures' programs only, passed there).
  - Log: `MSAA 4x: 1295 pipelines of 1295 made beforehand, 0 missing, after 235 pictures, ... ms`. `AURORA_MSAA_WAIT=0`: at once. `AURORA_MSAA_WAIT=2`: only what the pictures use, at the latest
    after 300 pictures, the list after the change.
- **The first start with another setting takes longer once** ("Preparing shaders"): the list we ship fits every setting, but each device's driver has to make its own programs from it. After
  each start `cache_prune` throws away what the driver made for other settings, so going back costs the same time again.

## Item drops (issue 5, 2026-12-28)
- Menu, launcher and Android settings, **Gameplay**, row **Item drops**: Normal, More often (5 times), Always. `[Skies] ItemDrops` = 100, 500, 10000. A number in between works as typed (300 = 3 times) and
  shows as More often; above 10000 is Always, below 100 is Normal.
- No game patch. When an enemy falls, `8002BA8C` (USA; EU `8002BCDC`, JP `8002BA8C`) goes through the four entries of its record (+0x72: chance in percent, count, item) and
  takes the first whose roll succeeds. `qol::WriteDrops` (menu.cpp) changes these chances in memory while the fight runs.
- **Trap:** 100 % for the first entry would take the rare second one away. So each entry keeps its share: 3 % and 1 % become 76 % and 24 %.
- The game uses only the chance's low byte. The high one keeps the game's own number, so Normal puts everything back, also in a save state. An older version that loads a state from
  the middle of such a fight keeps the raised chances until the area's files are loaded anew.
- The results screen has room for three different items; a fourth is lost, as in the game.
- The game's four entries were read from three discs: 664 records, the same on each. `ScaleDrops` was tried with all of them: no item gets rarer.
- **[run]**, Linux, USA, 60 enemies each: Normal 2 items (4.2 expected), More often 21 (20.9), Always 60. On a Mac the items stand on the results screen of a won fight. The row is there in Android's settings. A save state from the middle of a fight, USA and Europe: Normal's state loaded with Always drops, and the other way round it doesn't.
- Log, once a fight while it isn't Normal: `[drops] Always: unit 4: item 240 3% > 76%, item 258 1% > 100%`. The second number counts only when the first roll fails, so 100 % there means 24 %.
  Enemies of one kind share a record and stand there once.
- **Ship battles (2026-12-29):** a ship has up to three items, each rolled for itself by one of eight rules (list at USA `802E5D50`, EU `802E4A10`, JP `802E5870`): always, 1, 10, 20 or 50 %, our own ship's
  state, or a crew member on duty. `qol::WriteShipDrops` puts the rule nearest to the setting into the four chance places while a ship battle runs, and the game's own list back outside. 45 ships: 50 items are
  sure, 15 need Kalifa or Osman on duty, 13 go by chance. More often and Always differ for one of them.
  - A save state from the middle of a ship battle holds the changed list. An older version that loads it keeps those 13 items frequent until the game is started anew.
  - Log: `[drops] ship battle, Always: 1% > 100% 10% > 100% 20% > 100% 50% > 100%`. The list was read from three discs. Compiles for Android and Windows. **[run]**, Pocket 5, the Black Pirates once with Normal and once with Always: the log line above, both of the ship's chance items on the page of rewards with Always, none with Normal, the game's own list again after the battle.
- Android 7 and 8 use the older engine and have no such row.

## A speed profile that doesn't fit stops the build (2026-12-28)
- A profile holds a number for each function's flow. When a game patch or the generator changes that flow, LLVM throws the function's counts away, with a warning only (`hash mismatch`). Such a function works, but is slower.
- Nobody saw it: the warning went into a log that CI neither shows nor keeps, and a piece from the generator's cache wasn't mentioned again. A function that isn't in the profile at all never got a word.
- Now the generator stops with `--profile-use` and names each (`patches/dolrecomp-profile-guard.patch`), on every platform, as all modules come from it. Such a piece never goes into the cache.
- `DOLRECOMP_LOST_PROFILES=allow` lets it pass on purpose; the names still come. CI ignores the switch (its own cache would hand the slower code on). `NO_PGO=1`: no profile at all.
- `generated.c` says what it got: `// speed profile: every function`, `N functions without` or `none`. `tools/ci-codegen.sh` stops when that line is missing, so an unpatched generator doesn't pass either.
- In CI's public log only the number stands, no names.
- **[run]:** `tools/sa-profile-guard-test.sh`. The whole generator with fitting profiles, three discs, Linux, macOS and Android: no function without its profile. The whole generator with an old profile (ws61c's for ws67, USA), Windows and macOS: both name the same 25 pieces. **[not run]:** CI.

## Mixed letters when a text changes (issue 59, 2026-12-29)
- Report: above 30 fps, moving the cursor in a shop shows "Nasr eanLaim" for a moment instead of "Nasrean Mail", and wrong numbers and help texts.
- The game fills one of 512 small pictures (24 x 24, I4) for each letter, binds it to texture unit 7 and draws one quad. The in-betweens looked at unit 0, which holds
  whatever was drawn before the text, so all letters had one key and were paired in their order.
- When the text changed, letter 5 of the new one stood between its own place and that of the old letter 5. With "Display refresh" it also took the old one's
  texture coordinates before the middle: a picture holds two letters (D and E, 0 and 1), so the neighbour showed.
- Now a letter is known by its picture and its half (`NoteLetter`, `interp60.cpp`), and text is paired by the line (`PairText`): the same letters at the same distances, in the same
  place, or moved by a little, or as the line beside it or a flat draw (its window) did. Any other line stands where the new picture has it.
- Letters that took the place of others don't count against the in-between (at least half of a picture's draws need a partner). Text that is new altogether does.
- A piece of a window that jumps holds all draws near it with its texture. By unit 0's leftover texture that took single letters of a row along ("Hp11/17 1117" in a sliding menu). Letters are out of it.
- When no word of the whole page changed, its lines are paired in their order: a menu's windows slide by more than their rows are apart, and "5/ 5" holds the same line twice.
- While the world map's camera swings, lines vouch for each other up to 50 units a step only: a name sign that jumps stands.
- `SKIES_INTERP_TEXT_LOG=1` (a test): each line and each flat draw that moved, and how far.
- The camp menu's windows (14 to 23 quads each) stood at their new place while the text was halfway, before too: a step is 57 units, a tile 32 or 64 wide, so tiles were paired
  with their neighbours. `FindSlides`: a flat object with as many draws as before, of which three quarters went the same way when taken in order, glides as one piece (up to 120 units a step).
  `SKIES_INTERP_SLIDES=0`: off.
- An older fault in the same menu: at a tab change of the Items page one in-between showed an empty list. The game swaps the depths of the hidden and the open list, and halfway both
  lay behind the blank window. A flat draw now takes the new picture's depth at once. `SKIES_INTERP_FLAT_DEPTH=1`: blended, as before.
- `SKIES_INTERP_LETTERS=0`: as before. `SKIES_INTERP_CUT_LOG=1`: lines, how many glide and stand.
- Open: a text that grows with its window stands (its distances change). Digits drawn as sprites (`UiDrawNumber`) are paired as before.
- **[run, Android, USA]** Pocket 5 at 60 fps, Thor at 120 pictures a second; each against the same run with the switches off:
  - 13 cursor moves on the Items page: 8 mixed in-betweens at 60 and 38 at 120 before, none since. A shop (list, amounts, help text, 27 changes): 20 wrong before, none since.
  - Camp menu windows, portrait, icons and text halfway together. The tab change shows the new list. The first step of a page stands (nothing has a partner yet).
  - The place-name sign on the world map, a fight with its results: no difference.
  - Cost with the status page open: 0.5 % more instructions on the video thread.
- The page of results after a fight tore for about 0.13 s when it closed: a strip of one row in another, a gap in a panel. The game's main loop calls that page, no task does, so its
  draws have no object and `FindSlides` never saw them. It moves and draws the members' rows twice a step, so two copies stand 53 units apart (the game's own look, all three discs), and all
  its pieces share one texture. By place they took the partner of a neighbour or of the other copy. `FindResults`: while the page is open its pieces are paired in the order they are drawn, each
  that moved as a whole glides. `SKIES_INTERP_RESULTS=0`: off. **[run]**, Android, all three discs: the game's own pictures are the same, a few in-betweens differ. **[calculated]** the same fault when the rows come in.
- Left: the two arrows beside the tabs stand halfway for one in-between at a tab change (they have no object).
  - The target mark in a fight, moved by hand: right.
- **[run, Windows, USA]** a shop: at 60 fps the help box stood between old and new in 17 of 189 in-betweens before and in 5 now, all of one window sliding out; at 120 in 31 of 300 before, in 1 of 190 now.
- Europe and Japan: seen on Android **[run]**, without a run with it off. **[not run]**: Linux, macOS; a text box that opens.

## Sky beside Maramba's gate, a rock that jumps (issue 24, 2026-12-29)
- Report (v0.95.5, 144 fps): while the camera turns, sky shows beside the town's gate for one picture; at 60 fps not. A rock in the sky jumps.
- Seen on a handheld with a log of each draw: the gate's second leaf (5 pieces) comes into the picture one step after the first and gets the first leaf's partners. One piece then seems to turn
  round, which holds all ten pieces at the old place before the middle. A second rock got the first one's partner: that counted as a jump, and both stood at the new place.
- Cause: the rule for a fade. The game draws each node of a fading model twice, so an object with twice (or half) the draws of the picture before is paired half by half. Two alike pieces fit that too.
- Now both halves must also stand at the same places, as they do in a fade. A new piece is new again and moves with the camera (`MoveNewcomers`).
- `SKIES_INTERP_HALVES=0`: as before. `SKIES_INTERP_COPIES=0` leaves the whole rule out.
- **[run, Android, USA]** Pocket 5 at 60 fps, Thor at 120 pictures a second, same presses with and without:
  - Gate: 4 steps with shared partners before, none since; nothing held, no jumps, no strip of sky. Rock: 5 such steps before, none since; it moves with the mountain beside it.
  - A fight with two enemies fading away: 164 pictures the same.
  - The falling stars (Irnagun), which the rule was made for: 197 pictures the same. In the log of their draws the rule never acted there; what they share comes from the trails.
  - Cost while turning in the town: less than equal runs differ among themselves.
- A new piece larger than a quarter of its distance still stands at its new place (`MoveNewcomers`): seen only behind the camera.
- **[run, Windows, USA]** at 60 fps: 441 pictures of the gate and 525 of the rock, 0 differ from a run without the whole rule; `SKIES_INTERP_HALVES=0` brings both faults back. Display refresh at 120: right by eye at five places.
- **[not run]** Europe, Japan, Linux, macOS; a fade in a cutscene.

## Less work in our own program (2026-12-29)
- On a phone in a fight our own library takes about a quarter of the game's thread (Thor, 24.7 %), the main loop 8.6 % and the sound 4.9 % of it.
- Android: `libskies.so` is linked with `-Bsymbolic`. A shared library calls its own functions through a table otherwise; the other systems have a normal program.
- `LoadWaits::At` (cpu.cpp) has a second quick filter. 16 places in one filter of 64 bits let about one return in four through to a search in the list, for nothing.
- **The cache loop (`cacheloop.h`):** once a picture the game throws its drawing buffer of 1.5 MB out of the data cache: 47,088 turns, 368 dispatches, 1.25 % of the game's thread in that fight. No cache is
  modelled here, so whole dispatches are done at once, as in `copyloop.h`: same registers, cycles and number of dispatches. Places USA `80232E54`, EU `802360F4`, JP `802329D8`, their words are checked first.
  `SKIES_CACHE_LOOP=0`: off; `=verify`: each dispatch compared with the module's own.
- All of them give the same results by design.
- **[run]**, the cache loop with `=verify`, 0 differ: Pocket 5, USA 1,065,609 and Europe 836,173 dispatches; Thor, Japan 835,550; Windows 1,044,385.
- **[run]**, a fight on the Thor, four runs with these parts, the order camera and the ship battles' drops against four without: 4.2 % fewer instructions on the game's thread. The cycles spread too much for a number.

## 60 fps in fights: the camera says itself whether it glides (2026-12-29)
- Between two fighters who stand far apart (a fight on the world map) the order camera's glide begins with a step of up to a quarter of the distance. By the numbers that was a cut, and the step after it
  counted as from rest too: 5 and 6 pictures in a row without an in-between (old log `cm-wm`). Its jumps can be smaller than any swing (6 to 27 degrees) and were blended.
- `NextOrderStep` (interp60.cpp) reads the camera's own notes: `battle_camera` + 0x44 is its view, a pointer at +0x6C there leads to them: +0x00 what it is busy with (1 = orders), +0x02 the fighter, +0x08 the
  angle, +0x2C the steps left of a glide, +0x30 the stage. The steps count only in stages 2 and 3 of orders. The same on three discs. What stands there at a picture's end belongs to the next picture.
- A glide step is a cut only over 75 degrees; a jump is one from 2 degrees or 3 % of the distance on. `SKIES_INTERP_ORDER_CAMERA=0`: as before. `SKIES_INTERP_CUT_LOG=1` ends its lines with `order` 0, 1 (glide) or 2 (jump).
- **[run]** on Android as part of the program in fights, no fault. **[not run]:** whether the pictures without an in-between are gone.

## Smooth edges on leaves and fences with anti-aliasing: tried twice, left out (2026-12-29)
- Leaves, fences and ropes are flat pictures with holes; anti-aliasing smooths a polygon's own edges only. Most of the jungle's slim leaves are soft pictures (alpha over 0, blended, depth written).
- Try 1: the sample mask from the alpha, for a limit of 0x40 or more. Hardly a leaf changed.
- Try 2: such draws run their shader for every sample (`@interpolate(perspective, sample)`). Pocket 5, jungle, 2x resolution: 8.5 % of the points change at 2x anti-aliasing and 10.9 % at 4x, no fault, but it is
  seen only when magnified. Left out: not worth the graphics chip's time.

## The sound driver's reverb in the program (`reverb.h`, `reverbloop.h`, 2026-12-29)
- The loop over one channel's samples (USA 80286124, Europe 80288910, Japan 80285BD4) takes 3.7 % of the game's thread on the Thor. It is found by a hash of its 102 words, the same on the three discs.
- As in `vertexloop.h`: whole goes from the loop's top to its top are done at once, 7 samples and two time slices (USA, Europe) or 4 samples and one (Japan), with the same registers, memory, cycles and number of
  dispatches. No go passes an event, and none is done when an event lies between its two slices.
- A number that is neither zero nor between 2^-40 and 2^40, or a sum that x86 might round differently, takes the whole go back; the module does it.
- `SKIES_REVERB_LOOP=0`: off; `=verify`: each go against the module's own. Log at the end: `[reverbloop]`.
- **[run]**, `=verify`, 0 differ: Pocket 5, USA 1,431,083 and Europe 1,151,870 goes; Thor, Japan 2,105,649; Windows 975,536. A test program with made-up sounds (ARM): 576,972 goes, no fault.
- For the speed see "One look instead of thirty".

## Texture packs: files read before they are drawn (`hd_textures.cpp`, `recompcore-aurora-textures-ahead.patch`, 2026-12-29)
- Before, a pack's file was read when the game drew its texture the first time. The game's own texture showed until then, and all that were ready went to the GPU in the same picture.
- The game has a list of the textures in memory, 1,024 places of 0x48 bytes: number (-1 = free) at 0, format at 4, width 0x10, height 0x14, size 0x18, flags 0x1C, address 0x20. Its length and address are at
  0x80347EC8 (USA), 0x8034B5A8 (Europe), 0x80347948 (Japan). `HdTexturesAhead` looks through it every field, also while the game loads and finishes no picture (up to 2.3 s before the world map), and hands new ones to Aurora's loader threads: these hash the texture and decode the pack's file.
- Flag 0x40000000: the palette is in front of the picture. Flag 0x8000 (two of 112,170 textures on the USA disc): the palette comes from elsewhere, so the file isn't known yet; such a texture waits until it is drawn, as before.
- No file found: another look after 2, 10 and 40 fields, as a texture may be in the list before all of it is read.
- What is drawn goes first. Decoded files that wait: at most 128 MB on Android, 384 MB elsewhere (a town 101 MB, a fight 47, the largest place 232 with the 4x pack; a fight 119 MB with its PNGs), then the oldest goes (it is read again when it is drawn).
- At most 16 MB go to the GPU in one picture, at least one file; the rest in the next ones (`AURORA_HD_FRAME_MB`, 0 = no limit).
- `SKIES_HD_AHEAD=0`: as before. The log: `ahead`, `drawn`, `dropped`, `waiting` in the `[textures]` line; `AURORA_TRACE_REPLACEMENTS=1` marks each `[hd-decode]` line with `ahead`.
- **[run]**, Thor and Pocket 5, a pack as PNG: pictures with the game's own textures before the pack's: town to world map 14 (Thor) and 5 (Pocket 5), a fight's start 16; now none. 11 MB more memory, nothing dropped, late pictures as before. **[not run]:** Windows, Linux, macOS.

## Texture packs: files without the palette's hash (`recompcore-aurora-short-names.patch`, issue 50, 2026-12-29)
- 5,082 files of the HD Texture Pack 4x Upscaled v0.3.1 are for textures with a palette, but their names have one hash instead of two. By Dolphin's rules no texture asks for them, so the game's own were drawn.
- For 5,078 of them the hash was taken as many bytes too early as the palette is long (32, C8: 512): over the palette, then the picture without its last 32 bytes. The palette lies right before the picture on the disc.
- `short_name_key` (`texture_replacement.cpp`) works that hash out when nothing is found under the right name, and only while files with such names are there. A file with the right name wins.
- Left out: pictures of 8x8 points (22 files). Their hash is the palette's alone, the same for every picture with those colors.
- The log's `[textures]` line: `N by a short name`. **[run]**, Pocket 5, 66 files of a free pack given their short names: 8 of them used in each of two routes, none failed, the pictures as with the right names. **[not run]:** the HD Texture Pack 4x Upscaled itself; Windows, Linux, macOS. To test without that pack: give files of another pack their short names (66 of the free pack's textures are among them).
- The pack's 40 black shadows are its own fault; its v0.3.2 (26 December) has them out.

## Text font: sharp letters without a texture pack (`sharp_text.cpp`, `letter_font.cpp`, issue 29, 2026-12-29)
- Menu, launcher and Android settings, **Language**, row **Text font**: Original, Clean (BIZ UDGothic), Book (BIZ UDMincho), Round (M PLUS 1 Code). `[Skies] TextFont` = 0 to 3, at once. 0 is the
  default and registers nothing.
- The game writes its text with pictures of 24x24 points from `FontData`, two narrow letters in each. The same letters are drawn from the chosen font for the picture's height (2 to 10 times the size) and handed to
  Aurora's texture replacement, before a texture pack's: a chosen font shows with a pack too, with Original the pack's letters do.
- Each letter stands where the game's stands in its box of 12x24, so widths and line breaks stay. What hangs below the line is made shorter where the box ends. g, j, p, q and y stand on row 19 instead of 21, as the game's own do: it cuts some lines right below 21 (Hp and Mp in the name box). Only the narrow letters; only the three discs'
  own `FontData` (by hash), as a translation's may hold other signs.
- Not reached: painted texts (the command wheel, the big damage digits), kana and kanji. In the camp menu the headings, commands, names and descriptions are letters and change; painted there are the plates of the
  values (MAXHP to MagDef, At to Qu), Gold, Time, PartySpirit, "? ? ?", L and R. **[run]**, Thor, USA, Original against Clean. Not looked at: Hit% and Dodge%, the crew's and the ship's pages, Europe, Japan.
- The fonts are made for boxes twice as high as wide and have all 213 signs; all are under the Open Font License. `letter_font.cpp` is made by `tools/make-ui-font.py -l`. The first try squeezed the menu's DejaVu Sans:
  letters nearly touched, the m got thin legs next to thick letters, and the capital I had no bars.
- **[run]** with that first font, Pocket 5, 3x, 60 fps: USA 94 letters in 3 to 4 ms, Europe 205 in 8 ms. The search for replacements costs 0.1 % of the game's thread. The log: `[letters]`.
- **[run]** with these fonts and the setting: Pocket 5 (USA, Europe) and Thor (Japan), switched during play; back on Original the pictures are byte for byte as before.
- A fourth font, Yomogi ("Handwritten"), was taken out again: its lines are too thin for these small letters.
- **[run]**, Windows at 2x: Clean, Book and Round, 94 letters each, in 48 of 48 pictures; switched while playing, the letters change as the menu closes. **[not run]:** with a texture pack; Linux, macOS.

## A full store says so (`recompcore-aurora-store-sizes.patch`, 2026-12-29)
- Each picture has fixed stores for vertices (12 MB), uniforms (24), indices (8) and storage (8). One that runs over ends the program; the log had only `[crash] abort()`. Now it says how much was needed.
- From more than half on, the log names the store and its size, once for each further eighth.
- **[run]**, Thor, the film before the fight with the red Gigas, its second half at 1x and 6x: no such line, so no store got half full there. **[not run]:** a store that does.

## "Who wants this part's place?" in the program (`partsearch.h`, 2026-12-29)
- In a fight the game asks for every body part whether an effect or a weapon wants its place (USA 8007629C, Europe 800765B0, Japan 800762E4), through a pointer, so each question is a dispatch of its own. It walks a
  list and nearly always finds nobody: 1.35 % of the game's thread on the Thor.
- The program answers "nobody" itself, with the same registers, stack words and cycles, one dispatch for one. Somebody found, or anything out of the ordinary: the module does it. Found by a hash, the same on the three discs.
- `SKIES_PART_SEARCH=0`: off; `=verify`: each one against the module's. The log: `[partsearch]`, with the longest list.
- Recording the compiler's speed profiles: `SKIES_CACHE_LOOP=0`, `SKIES_REVERB_LOOP=0` and `SKIES_PART_SEARCH=0` as well as the older switches, or the modules' own routines count as never used.
- **[run]**, `=verify`, 0 differ: Pocket 5, USA 287,110 and Europe 824,972 questions; Thor, Japan 256,992; Windows 1,336,356. The longest list had 35 entries.

## One look instead of thirty in the main loop (`SpecialPlaces`, `cpu.cpp`, 2026-12-29)
- `RunCpu` compared every dispatch's address with some forty places (waits, the loops the program does itself). It takes 5.7 % of the game's thread on the Thor, `LoadWaits::At` 1.7 %.
- Now one bit says whether an address can be one of them; the others, nearly all, go straight to the module. An address that shares a bit takes the old way, so nothing changes but the work.
- **A new place that `RunCpu` looks for must be added in `AddPlaces`, or it is never found.**
- `SKIES_PLACES_FILTER=0`: as before. Proof: the same run with and without ends with the same dispatches and cycles, and the same counts in every line of the log's end.
- **[run]**, Pocket 5, USA and Europe, on and off: the same dispatches, cycles and counts. Thor, Japan: the same dispatches (91,494,390) and cycles as the program before it.
- **[run]**, the speed of this, the reverb, the part search and the sounds together, a fight on the Thor, two pairs: 14.9 % fewer instructions and 9.5 % fewer cycles on the game's thread, 13.6 and 7.4 % on all threads.
- **[not run]:** on and off on Windows (its runs don't repeat exactly), Linux, macOS.

## Sounds decoded in pieces (`sound_blocks.h`, 2026-12-29)
- All sounds of the game are 4-bit ones, 14 samples to a block. Each sample was a call of `ReadSample` with two more inside: 2.1 % of the game's thread on the Thor, so that is the most this can save.
- `GetInputSamples` now works out how many samples the voice needs for its millisecond and reads exactly those ahead. `Accelerator::ReadSamples` does them in pieces, up to the sample before a block's last or the
  sound's last; that one goes through `ReadSample` as before, with the next block's scale, the loop and the end.
- Other formats, more than 16 samples read for one heard, and places outside the sound memory: the old way.
- `SKIES_SOUND_BLOCKS=0`: off; `=verify`: each voice's millisecond both ways, the samples, the voice and the decoder's state compared. The log: `[soundblocks]`.
- `tools/sa-sound-blocks-test.cpp`: made-up voices both ways, without the game.
- **[run]**, `=verify`, 0 differ: Pocket 5, USA 2,954,941 and Europe 2,365,747; Thor, Japan 2,480,844, where 93 % of the samples went the fast way; Windows 1,904,794.
- **[run]**, the test program: 200,000 voices on ARM, and on Windows, no fault.

## Questions that nearly always say no (`SKIES_RARE`, 2026-12-29)
- On the phone `InterpCommand` saved 15 registers and took 736 bytes of stack for each drawing command before it asked whether a frame is recorded, and `Watch` made each dispatch a call to find that no address is watched: 0.66 and 0.58 % of the game's thread on the Thor.
- The rare halves are functions of their own now (`RecordCommand`, `WatchChanged`, `TraceCommand`), and the question stays with the caller.
- `ProcessCommands` looks for the note "who drew this" from where the last command's was, not from the first one each time. The place only grows, so it finds the same.
- The note goes on to `interp60.cpp` only when it is another one than the last command's, and an empty note after an empty one isn't written: with 60 fps off all of them are.
- Nothing to switch off: the same steps in the same order. Proof: the same dispatches, cycles, draw-dones and tokens; with 60 fps on the same in-between counters.
- **[run]**, all but the last point: Pocket 5 at 60 fps, USA and Europe: the same dispatches, cycles and in-between counters. Thor, Japan: the same dispatches and cycles.
- **[not run]:** that comparison for the last point (the note that is handed on only when it changes).

## Settings asked every picture keep their number (`SettingHeld`, `settings.cpp`, 2026-12-29)
- About 30 settings a picture were each looked up in the file's lines by text: 0.14 % of the game's thread on the Thor.
- Now each place keeps the number with the edition of the settings it came from; `Load`, `Set` and `SettingsInit` make a new edition. The place lies in the key itself (`menu.cpp`), so two keys can't share one.
- `SKIES_SETTINGS_HELD=0`: as before, `=verify`: both ways compared, `[settings]` in the log.
- **[run]**, Windows, `=verify`, a fight on the world map: no difference logged, with fewer than 100,000 questions. **[not run]:** Android, Linux, macOS.

## Smooth 30 on Windows: the pictures keep the screen's time (`screen_clock_win.cpp`, `refresh_grid.h`, 2026-12-29, a trial)
- Without V-Sync a picture went up at whatever refresh came next. The game's 29.97 against the screen's 60.025 Hz and our wobble of 0.75 ms gave 27 to 40 pictures a minute that stayed 50 ms (laptop, PresentMon).
- As on Android: the game takes the screen's rate (here within 0.25 %), and each picture gets a fixed place between two refreshes. The clock is a small thread that waits for the refreshes of the window's screen.
- `SKIES_FOLLOW_SCREEN`: 0 or unset off, 1 at 30 fps without V-Sync, 2 also with V-Sync, 60 fps and Display refresh. Off above 130 Hz, at 50 (a 60 Hz game), 75, 100 and 144 Hz, with Vulkan, hidden or minimised. Android's measuring moved to `refresh_grid.h` and is the same.
- Players choose it as **Frame rate: 30 fps, smooth** in the menu and the launcher (Windows and Linux; off at the start). `[Skies] Smooth30` = 1 beside FrameMode 0: a key of its own, because an older version reads FrameMode 3 as Display refresh. It takes effect some seconds after the menu closes, and so does switching it off. `SKIES_FOLLOW_SCREEN` goes before it. **[not run]**
- `1` stops at 60 Hz (61 as the limit); 90 and 120 Hz only with `2`, until somebody has measured them. The game runs at most 0.25 % faster or 0.15 % slower.
- The way back (Linux too): four new places between two refreshes within two minutes that we didn't cause ourselves, 30 of any kind within a minute, or 8 of the last 32 scenes not ready on the graphics chip when their picture was handed over (`recompcore-aurora-scene-ready.patch`; not counted for a second after a hitch). Then the pictures and the game's speed are as without the switch for 5 minutes, the next time for 10, 20 ... Another screen or rate: a new try.
- Our own doing is a load, a pause, the clock let go by us, and our delay (`PresentDelay`), which jumps at a hitch and falls back later. A door cost two or three places so, and the first try gave up at every door and fight (laptop, 2026-12-30: no gain). `SKIES_PRESENT_PACING=1` says for each place whose doing it was. The rule now: **[calculated]** and tried on that day's picture times, **[not run]**.
- **[calculated], [not run]:** without it a scene that is ready right at a refresh gave 400 long pictures a minute instead of 45, and a variable refresh rate in step with us 1 to 20 instead of 0. With it at most as many as without the switch, and under 1.
- Open: macOS has no clock yet, Linux below.
- **[run]**, a Windows laptop, D3D12: locks to its 60.026 Hz, the game 0.1 % faster, no sound lost in a town and a fight. The sound's delay grows from about 40 to 50 ms. Minimised it stops, and starts again afterwards.
- **[run]**, the same laptop at 60 Hz, 3 minutes each (PresentMon): pictures that stay too long, a minute: town at 30 fps 27 before, 0 now; a fight 32 and 0; town at 60 fps 68 and 1. In movement, two runs each: walking 41 and 63 pictures too long in 89 s, then 3 and 1; fights 49 and 41 in 68 s, then 2 and 3. With V-Sync on, 1 doesn't help (26 to 33 stay); 2 there: **[not run]**, nor a door, a screen of 120 Hz or with a variable rate.

## Smooth 30 on Linux: the kernel tells the time of each refresh (`screen_clock_linux.cpp`, 2026-12-29, a trial)
- The same as on Windows, with another clock: a small thread waits with `DRM_IOCTL_WAIT_VBLANK`. The answer holds the refresh's own time, so a late wake does no harm, and Android's measuring (`RefreshGrid::Seen`) fits. X11, Wayland and Gamescope alike.
- `SKIES_FOLLOW_SCREEN` 0, 1, 2 as there. Only with Vulkan and only while the pictures go as Mailbox, so never with V-Sync (2 adds 60 fps and Display refresh).
- The control of the screen is given back right after a card is opened, and that is checked. Else a desktop could stay black after a text console.
- Which screen: with one on, that one. The Deck's own is an upright 800x1280 at the kernel, 1280x800 at the desktop, and the 59.81 Hz there are made up by Xwayland. With more, exactly one must fit by size and rate, and all must be known.
- No answer (NVIDIA's own driver as it comes, no right to open the card): the pictures go as before, with one line in the log.
- `SKIES_PRESENT_PACING=1` counts the refreshes between two hand-overs, with every setting of the switch. It is our own word, not the screen's.
- Display refresh with 2 (Windows as well) makes its pictures at the measured rate, not at the mode's. On a Deck the mode says 59.81 Hz and the screen has 59.998: a picture repeated every 5 seconds, and the place between two refreshes was lost as often, so it gave up within a minute. With 0 and 1 the mode's rate stays.
- **[not run]**, not compiled for Linux yet; the shared parts compile for Windows and Android. Asked on a Deck by a small script: the kernel tells the times, 59.998 Hz.

## The deck's flash at the first fight: a longer shader list (`release/initial_pipeline_cache.db`, 2026-12-29)
- As the first fight began after an install, the ship's deck was missing for a picture or two: draws whose pipeline isn't ready are left out, and two of them weren't on the shipped list.
- 134 pipelines from our own runs added, one row each without anti-aliasing (the program puts the player's own count in). 1,644 -> 1,778 rows, the old ones as they were.
- Pocket 5, empty store, `AURORA_LOG_SKIPPED=1`: old list 2 pictures with draws left out, new list none. The first start takes 36.8 s instead of 35.2 s. That was at 1x; at 4x no draw is left out either.

## Draw distance: the world map from almost twice as far (2026-12-29, off)
- Menu, launcher and Android settings, **Gameplay**, row **Draw distance** (first called World map view): Original, Far. `[Skies] WorldView` = 0, 1. Off is the default.
- Far: land, clouds, birds, scenery and other ships to 2250 instead of 1200, the haze from 420 to 2400 instead of 1280.
- No game patch and no new files to load: the limits are nine numbers among the game's constants (addresses for the three discs in `WORLD_VIEW_NUMBERS`), read by the world map's things only. The game keeps
  all land up to 2400 around the ship in memory anyway. `qol::WriteWorldView` changes them on the world map only and puts them back elsewhere; it does nothing when a number is neither the game's nor ours.
- **Other ships:** the game draws and moves them within the same distance, one number for both. With Far they set out sooner, so one meets them at another place of their path. Fights with them start by the
  distance to the player as before. Discoveries are seen earlier but found as before; places and random fights don't ask these numbers.
- **The clock:** a world map frame needs about 15.3 of its 16.7 ms of the emulated processor, and Far adds about a tenth. The 60 fps mode's 1.2x there has room for it; with Far the 30 fps mode gets the same 1.2x.
  **[not run]:** the fullest places. To count: `SKIES_INTERP_TRACE=1`, `retrace 3 of frame N`; `SKIES_MAP_CLOCK` sets another number.
- A save state made on the world map with Far holds the numbers. This version puts them right when it loads it; an older one keeps the far view until the game is started anew.
- `SKIES_POKE` lines for the same addresses no longer work: the setting puts its own numbers back.
- Log, at each change: `[map] draw distance: far (2250)`.
- **[run]** with pokes instead of this code, on a Windows laptop and a Thor (USA): 1.00x on both. Thor: the game's thread 8.8 % more instructions, the chip 43 -> 48 % busy, no late pictures. Pocket 5, this code: 8.7 % more instructions, 1.5 % more cycles, the chip 71 -> 78 % busy, 1.00x.
- **[run]**, this code: Thor, three discs, the switch in the menu and a saved state, 1.00x; Windows, USA, ten pairs of pictures. **[not run]:** Linux, macOS, other ships between 1200 and 2250.

## Two questions fewer in the generated code: tried, left out (2026-12-29)
- The generator asked "floating point allowed?" less often, and for the pipe before main memory. **[run]**, a Windows laptop: the same end numbers, but no gain (-0.5 to +0.7 %).
- The code: commits `58278a6` and `53c4ba2`. Never measured on a phone.

## Generated functions that keep no register: counted, left out (2026-12-29)
- The parts of the generated code go from one to the next by tail calls. With LLVM's `fastcc` each still saves the registers it uses; with `preserve_none` it doesn't.
- **[counted]** with a profile's 250 busiest parts, instructions a picture: Android -5.2 to -5.5%, Linux -4.7 to -5.1%, macOS -4.8 to -5.2%, Windows -7.5 to -8.1%; objects 1.6 to 5.9% larger. **No module was ever made with it, no time measured.**
- The code: commit `06d51f0` (generator, the four link scripts, `standalone/module/calls.S` and `parts.h`, the tests). The assembly ran alone on Linux and Windows.
- **Trap:** the arguments are then in r12, r13, r14 (x86-64) and x20, x21, x22 (ARM64) with LLVM 20 and 21, but LLVM 19 had another order. So C++ must not call such a function itself.

## Android: the game opened while the last one still ends (2026-12-29)
- **Seen in the code, not on a device:** SDL runs its main once per process and ends a second start there with `System.exit(0)`. After Quit game the process lives on for a moment, until Android destroys its screen.
  The launcher then shows "Game in progress", and pressing Continue put the new start into the old process: the app closed without a word.
- Now `SkiesGameActivity.waitForLastGame` lets the old game end (up to 3 s, if its main still runs), leaves the file `skies-start-again`, and SDL ends the process as before. The launcher finds the file when it comes
  back (younger than 15 s, once only), waits for the process and starts the game anew, at its title screen.
- The system log says `started while the last game is still ending`, `the last game has ended`, `starting the game again`. **[run]**, Thor: the fault couldn't be brought about in three ways; five starts with this code did no harm.

## The store of the game's textures lets the old ones go (2026-12-29)
- Aurora keeps every texture the game has drawn, up to 4,096, and used to throw all of them away when that was full: the textures of the place were then made again in one picture, and the
  60 fps mode found none of its last picture's. The game itself has room for 1,024 loaded textures and gives them back when a place is left, so most of a full store is of places left behind.
- Now, from 3,584 on, the 512 unused for longest go, 8 in a picture, none that was drawn in the last 60 pictures. Emptying at 4,096 stays for the case that nothing is old enough.
- The list of what was hashed in a picture (8,192) was emptied at once too; now only what no in-between can ask for goes.
- `AURORA_TEXCACHE_TRIM=0`: as before. `AURORA_LOG_TEXCACHE=1`: `texture store: 3584 of 4096, 512 leave`, `texture store: emptied`. `AURORA_TEXCACHE_MAX=N` (64 to 4095): a smaller store, so that a
  short run shows it.
- **[run]**, Thor, a store of 400, on and off twice each: the old way emptied it once in every run, the new one let 50 go twice and never emptied it; 440 of 440 pictures the same, the longest pictures too. **[not run]:** a store of 4,096 that gets full after hours.

## Dreamcast music: the songs are in memory before the game asks (2026-12-29)
- The game writes a sound bank's name into its table, asks the disc for the bank's two files and starts the song when both have come. We follow the name: the song's Dreamcast file was read then, on
  the game's thread, and once more as the song started. In a fight that is its first moment (issue #43).
- Now a thread of its own reads all the songs once the music starts (116 files, 9 MB), and each is read once. What the game sees is the same at every step. `SKIES_SONGS_AHEAD=0`: as the game asks, still once.
- At every poll of the controllers we asked the disc three times whether the music's files are there. Now once in 60 polls, about a second; switching the setting on looks at once.
- Log: `Dreamcast music: 116 songs read ahead, ... KB in ... ms`. `SKIES_DREAMCAST_DEBUG=1`: the time of the polls.
- **[run]**, Pocket 5, three pairs: an average poll 0.096 ms before and 0.018 now; the longest of a run 3.8 to 4.7 ms before and 1.7 to 9.6 now. So less work, but no proof that a hitch is gone.

## A texture pack on a full graphics card (2026-12-29)
- A texture the card had no memory for ended the game with `WebGPU error 3` in the log and no word to the player. Now a pack's texture that is refused is left out: the game's own is drawn, and asked
  for again when the game makes it anew.
- After a refusal the pack may take a quarter less than it had then (never under 64 MB), so that there is room for the rest: the limit was 4 GB on every card. At most every two seconds.
- Over the limit the oldest go, but none that was drawn in the last 60 pictures. The store of the game's textures (above) held on to those dropped, so their memory never came back; it lets them go now.
- The buffer a large texture is handed over in can be refused too, without an error: then the texture goes the direct way.
- Log: `no graphics memory for ...; N MB of the pack are loaded, N MB from now on`, and `N refused` in the `[textures]` line. For tests: `AURORA_HD_REFUSE=N` (every Nth counts as refused),
  `AURORA_HD_CACHE_MB=N` (a smaller limit).
- **[run]**, Pocket 5, `AURORA_HD_REFUSE`: 28 textures refused, the game's own drawn there, played to the end at 1.00x. **[not run]:** a card that is really full, the smaller limit (never reached), Windows.
- Still the end of the game: no memory for the game's own pictures, and a card that is lost.

## A log says which build ran, with which switches (2026-12-29)
- Two tests of one day proved nothing. A run of the new build was taken for one of the old. And on Android twelve `AURORA_` switches did nothing, as they were read before `main()`, where `env.txt` sets them.
- The log now begins with `[run] build <commit>` (`+`: changed files; the submodules don't count) and one `[run] switch NAME=VALUE` for each `SKIES_`, `AURORA_` and `DOL_` switch. The home folder is written as `~`, as everywhere in the log.
- After them `[run] setting Section/Key=value` for each setting in `Dolphin.ini` and `GFX.ini` that this program can read (no folder names), and `[run] setting now ...` when one is changed during the run. Without these, two runs with another resolution or draw distance passed as equal (found on the laptop, 2026-12-29).
- The line shows what the program was given, not that it was used: that needs a line only this side can write.
- `tools/check-runs.py` reads the logs of a comparison before anyone looks at its numbers: only the named thing may differ (`build`, a switch, or a setting as `Skies/WorldView`), and the proof has to be there. Logs without the list of settings get a note.
- `tools/check-early-switches.py FOLDER` lists switches read before `main()`. Left: `AURORA_DRAW_LOG`, `AURORA_NO_DEREF`.

## The list of cutscene shots is in the program (ws63, 2026-12-29)
- How wide a shot may be, and who is left out of it, was in the game patch only: each new line needed new game files and new modules. Now the game asks the program through words at `0xCC007000`, where the
  console has no hardware (`left_out.S`; `standalone/src/shots.cpp`, `shots_wide.inc`, `shots_out.inc`). The list in the game is asked when the program's has no line for a shot.
- People left out: somebody who is never in the original's picture in a shot and runs on the spot beside it, or appears there out of nothing. One shot is left (me101c, Vyse and his swords); ten other lines did nothing a player sees and went out again.
- **[run]**, Thor, me101c with and without its lines: without them Vyse stands at the right edge from 7.6 s on, with them he is gone, nothing else differs.
- Tests: `SKIES_SHOT_LIST=0` (no list; the game's own frames come back too), `SKIES_SHOT_WIDE`, `SKIES_SHOT_OUT`, `SKIES_SHOT_LOG=1`.

## A set that ends beside the picture: its own piece once more (2026-12-29)
- 20 cutscene shots show the end of a set in a wide picture: a shop without its last wall, a hall that stops in the black. For 13 of them the set's own piece, moved or mirrored, goes on there (calculated).
- The game draws such a piece through one call in `mdlObjDrawLoopByArea`. After that our program is asked whether it comes once more (`again.S`, 16 instructions). For the copy the program changes the object in the game's memory and puts it back at the next question. So the game itself does the light, the test for "outside the picture" and the part numbers for 60 fps.
- A mirror turns front and back around: the game's two tables for that are swapped while the copy is drawn.
- A copy is drawn only on the shot's own map, and once for each time the game asks for the shot's width. Before, the first picture of the next map could get one (found by reading, 2026-12-29).
- Left alone, with a line in the log: things that are turned, move, fade, face the camera or have a second place.
- No save state is taken or loaded while a copy is being drawn.
- The list (`shots_twins.inc`) has 17 shots, calculated from the disc's files. A new line needs somebody who has looked at the shot: of 12 shots picked by calculation none had a real fault.
- Tests: `SKIES_SHOT_TWINS=0` (no list), `SKIES_SHOT_TWIN=map:shot:object:place:size:parts`, `SKIES_SHOT_LOG=1` (`[twin] ... drawn again: N parts, N points`).
- **[run]**, Thor and Pocket 5, with and without the list: two shops (me004a), the stands (me106b, me253a), the living room (me002a, two shots; some ground still showed at its left edge, its floor is in the copy now: **[not run]**) and more; nothing but the strip at the side differs.
- The bridge's window (me017e, two shots, one of them framed before): its frame drawn twice more, once stretched to a plain wall. **[not run]**
- Beside it: with two copies of the program started together the second found the shader store locked and compiled every shader anew, for the whole run. Now it waits up to 3 s.

## The European disc walks faster (ws65, 2026-12-29)
- Found by reading our older game patches against SoALDecomp. We had written that the European game does nothing about its 50 Hz in code. It does, in two places.
- **Walking:** each of the five playable people has three numbers: the way in a picture with the stick fully pushed, and from which way on they run and jog. All fifteen are 1.2 times the American ones on the European disc; the Japanese are the American ones. So at 50 Hz everybody goes as far in a second as in America. We play that disc at 60 Hz: **20 % too fast** in every town and dungeon. Fifteen words of the DOL, `"game": "GEAP8P"` in `widescreen.json`.
- **A quick save** brings the old words back: `RestoreWalk` (`cpu.cpp`) puts them right after a load, and the player's four copies too. The game copies them at each door, after a fight and when a script changes the person played.
- Followers and scripted walks have numbers of their own and stay as they are. Random fights go by pictures moved: on the same way there are now about as many as in America, a fifth more than before.
- **Credits:** they roll 1.25 a picture there, and each picture stays for 153 pictures, not 197. 215 seconds with us, 258 on a European console, 269 in America. Four words.
- **Two attacks at battle speed:** Blue Rogues and Prophecy have actions of their own, which `qol_special_action` didn't know. Their picture ran at 2x to 4x under a sound at normal speed (Prophecy's is 29 s long). They play at normal speed now, as every special attack.
- Tests: the same way with the stick held for 5 s, Europe against America; Prophecy (and Blue Rogues) at 4x, the order held in Vyse's record by `SKIES_POKE`, with `80002BDC` = 1 all the time. **[run]**, Thor: half a second of walking 30.4 before, 25.3 now, in America 25.3, also with an old quick save; the word is 1 through both attacks and in the ordinary special attacks, 0 else. **[not run]:** the credits.

## Models that would draw nothing (ws66, 2026-12-29)
- Read in SoALDecomp: the game walks most things twice, once for the see-through strips and once for the solid ones. Nine of ten models have one kind only. In the other walk all their corners are moved and
  their textures and materials set, and then every strip is stepped over. The game can mark a whole thing as "nothing see-through", but the switch for that seems never to be set.
- `idle.S` stands in for the picture test of the eight functions that draw a model. It looks through the strip list up to the first strip this walk draws; if there is none, the model is left out. Nothing is
  remembered, so nothing can be stale. The parts are counted as before, so the pictures in between find their partners.
- Always drawn as before: a model without strips (its corners may be for the next one), one with a stored strip list (leaving it out would make the game read from a wrong address), all while strips are made see-through.
- **[calculated]**, the look already taken off: 9 to 11.5 % of the drawing's cycles in dungeons, 6 to 10.5 % in fights, about 3 % in town and on the world map, none in a ship battle. 21 saved moments: every strip, corner and visible
  register the same. All model files of the three discs: no strip needs corners from a model that is left out.
- Tests: `80002E40` 1 = as before, 2 = judge (`80002E4C` has to stay 0). **ws62's two parts are off now** (on a phone 1.9 % on the world map in flight, nothing in a fight); 3 at `80002E60` and `80002E70` turns them on.
- **[run]**, the judge, none wrong: Thor, 19 moments (14 USA, 3 Europe, 2 Japan), 20 to 50 % of the models left out; Windows, 13 moments (USA), 28 to 48 %. **[not run]:** the time it saves.

## Rixis: the rock round the ruins stays (ws67, 2026-12-29)
- Stepping from the floating stone onto the ledge with the flying animals, about a quarter of the picture turned into plain sky: that floor's list leaves out the rock that the stone's and the floor's before it have. The
  original does it too, in 4:3 as well. Same cure as the bridge of Sailors' Island, and as there only in widescreen. `area.S` holds a table now, with room for eight more places.
- Seen on a phone: with the game's lists the rock is missing, without them it is there. **[built, not run]** with this cure.

## Android updates the game without the kept original too (2026-12-29)
- On Windows, Linux and macOS an update makes the new `main.dol` out of the old release's. The Android launcher only took the original kept beside it (`main.dol.orig`) and asked for the disc where that was missing.
- Now it takes the old release's `main.dol` first and the kept original second, as the desktop does. The checksum decides; the old file stays until the new one is complete. The other order could take an original with damaged data for a romhack, and a romhack's quick saves lie in another folder.
- With full storage it says so, as the desktop does; the disc doesn't help there.
- Every import since v0.9.0 keeps the original, so hardly any player was asked.
- **[calculated]** with the real files and the same steps: from every release since v0.93.0 to ws67, three discs. v0.92.0 needs the disc.
- **[run]**, Pocket 5, Europe, v0.95.5 to ws67 with the kept original there, before this change: no question for the disc, the card save and four old quick saves load, and v0.95.5 loads the new ones.
- **[run]**, this change, Pocket 5, Europe: without `main.dol.orig`, with a damaged one and with a good one it starts without a question. With a damaged `main.dol` it says so and leaves the file alone. Found as a European test folder without `main.dol.orig` was asked for the disc.
- **[not run]:** full storage at this step, USA, Japan.

## Android: the helper files count only when all are there (2026-12-29)
- At each update the app deletes its helper files (`Sys`, 2,631 files, 14 MB) and unpacks the new ones. With full storage some were missing, and the version was noted all the same: they stayed away until the next update (a simpler sound filter, no Uncensored list).
- Now the version is noted when every file is there. With under 24 MB free the last version's stay in use, and each start looks once whether there is room. A file is written under another name first, so a kill in the middle leaves no half one.
- Log: `Sys written in N ms`, `NOT complete`, `(what was missing)`, `Sys waits for room`.
- **[run]**, Pocket 5: written in 1.3 s; killed after 0.9 s, the next start added what was missing in 0.8 s, and the one after it wrote nothing. **[not run]:** full storage.

## The keyboard moves beside a connected controller (2026-12-30)
- With a controller connected, W A S D and I J K L did nothing: `PADRead` wrote the controller's sticks and triggers over the keys'. The buttons were joined and worked. All systems.
- Now each axis takes the one pushed further, each trigger the larger one (`recompcore-aurora-keys-beside-pad.patch`). No sum. Without a key held the numbers are the controller's own, -128 included **[calculated, all values]**.
- A key counts as all the way (127). The game cuts 15 off and limits to a circle of 56, so every stick past 71 is the same to it. **[not run]**
