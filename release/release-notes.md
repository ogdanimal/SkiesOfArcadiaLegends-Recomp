A stability round on top of 0.94: steadier sound on a Steam Deck, menu text that no longer glitches, and shortcuts you can turn off. Coming from 0.83? Everything the new engine brings is listed below too, from [New since 0.83](#new-since-083).

> [!IMPORTANT]
> **You need your own Skies of Arcadia Legends disc** (GameCube: USA `GEAE8P`, European `GEAP8P` or Japanese `GEAJ8P`) as RVZ, ISO, GCM, GCZ, WIA or CISO.
> Nothing here contains game data: the launcher imports your disc and patches it.

> [!WARNING]
> **Coming from 0.83, back up your saves first** (Settings → Saves → Back up saves). Your saves carry over, but save states made by the new engine don't load in 0.83.

## Since 0.94

- **Steam Deck** ([#43](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/43))
  - Shorter waits and far fewer sound gaps going into and out of battles, with the USA disc. It's on by itself on a Steam Deck.
  - The crackles going into a battle and out of it are almost gone, and so is the short pause just before the transition.
  - When the Deck can't keep up, 60 fps drops to 30 for a while to keep the sound going. To turn this off: in-game menu, **Sound → Steam Deck tuning**, then start the game again.
  - Smoother fights: the game needs about a sixth less of the processor, and far fewer of the 60 fps pictures come late (measured in a boss fight).
  - Some short stutters and crackles are still there. We're still working on them.
  - In Gaming Mode, **Match screen** now fills the Deck's 16:10 screen. It stayed 16:9 before.
- **Linux, USA disc:** on processors with AVX2 (Intel since about 2013, AMD since about 2015, the Steam Deck) the game uses a faster version of its code by itself. Older processors get the usual one.
- **Battle speed**
  - At 2x to 4x, a device that can't keep up now slows down for a moment instead of letting the sound break up, and speeds up again when it can.
  - Battles at 3x and 4x lose less sound on the Steam Deck. Short gaps can still happen, mostly at 4x.
- **Menu text:** the first item's description, HP and MP no longer flicker or show wrong letters ([#44](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/44), [#49](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/49)).
- **Shortcuts:** the Invincible button can be cleared in the button mapping, and **Speed shortcuts** (Controls) turns the battle and field speed buttons off ([#40](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/40)).
- **Battle light** (Controls): pick the colour a DualSense or DualShock 4 shows in battle ([#39](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/39)).
- **Starting up:** if a graphics API crashes while it starts, the next start tries another one and leaves your Renderer setting alone ([#41](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/41)).
- **60 fps:** one slow moment, like the start of a battle, no longer leaves the game at 30 fps until you restart it. It's back after a second or two.
- **60 fps on slower graphics chips:** when the chip can't keep up, the game shows fewer pictures for a moment instead of slowing down with broken sound (seen on a Retroid Pocket 5 in heavy rooms).
- **Android, Resolution:** if you never set it, the game now draws at native 480p, as the launcher always showed. Until now it used the full window size, too much for 60 fps in some rooms on a Retroid Pocket 5. If the picture looks softer after the update, choose a higher **Resolution** in Settings, Graphics. **Match window**, the old look, is there now too.
- **Starting up:** A, B or Start skips the SEGA and Overworks logos. The screen stays black for a few seconds while the game loads. Start skips the intro after them, as before.
- **Steam Deck:** no skip a second after a tap on the screen (Gaming Mode).
- **Launcher:** A works on the highlighted button as soon as the launcher opens, without moving the stick first. Only one button is highlighted at a time; on the Steam Deck a tap on the screen could leave a second one lit.
- **Full screen:** Alt+Enter or F11 switches it while you play, and the in-game menu has it too (**Graphics → Screen**). The game remembers it.
- **Windows:** the game's window opens in the middle of the screen. Its title bar was above the top edge, so it couldn't be moved.
- **Windows, Direct3D 12:** fixed a rare crash, seen just after loading a save state.
- **Invincible:** a battle no longer freezes when a hit would have knocked someone out.
- **Ship battles in widescreen:** the flash of Recumen's Red Ray covers the whole picture ([#48](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/48)).
- **Importing a disc:** the message for an unsupported disc says which one it found and which ones work ([#27](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/27)).
- **RecompLauncher:** install the game, import your disc and play from [RecompLauncher](https://recomplauncher.com), with backups of your saves. Thanks to Xarishark ([#45](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/pull/45)).

## Since 0.93

- **60 fps and Display refresh**
  - Flashes, fades and the Red Alarm's pulsing light change smoothly between frames instead of a frame early.
  - The Red Alarm's screen shatter is drawn whole in the pictures between frames.
  - At Maramba, the reef no longer warps when you switch to the first-person view ([#24](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/24)).
  - At a camera cut, the new shot shows straight away instead of a mix of the two shots.
  - The scenery behind the world map's menu no longer flickers.
  - Display refresh: parts that turn quickly no longer change size between pictures, and on PC each picture takes about a quarter less time to blend than in 0.93.
- **Dreamcast music** no longer gets stuck at full volume and distorts in some songs, and songs no longer start or stop with a thump ([#26](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/26)).
- **Ship battles with Invincible on:** your ship's HP bar stays full when it's hit, with a red 0 for the damage ([#36](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/36)).

## New since 0.83

- **A new engine**
  - The recompiled game runs on its own GameCube graphics, sound and disc layer, drawing through Direct3D 12, Vulkan, Direct3D 11, Metal or OpenGL ES. Everything from 0.83 is here: all three discs, Continue, card saves, save states, widescreen, 60 fps, HD textures, the Dreamcast features and every setting.
  - Faster everywhere we measured, for example 1.46x instead of 0.88x on one low-power PC core, and 1.77x instead of 1.38x on a Retroid Pocket 5 (1.00x is full speed). The [first test build's notes](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/releases/tag/v0.90.0-standalone.6) have the full table.
- **Cutscene bars setting** (Settings → Graphics, widescreen only): hide the black letterbox bars in cutscenes such as the intro that plays at the title screen ([#34](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/34)).
- **Renderer setting** (Settings → Graphics → Renderer): the game picks a graphics API by itself; choose another if it crashes or draws things wrong.
- **Frame rate: Display refresh** ([#20](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/20))
  - A picture for every refresh of your screen (120 Hz, 144 Hz, 240 Hz and up), with or without V-Sync or VRR.
  - The game still runs at its own speed; the pictures between its frames come a frame later than at 60 fps.
- **Shaders are prepared when the game starts** ([#34](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/34))
  - Nothing comes in late the first time you see a scene.
  - A "Preparing shaders" bar shows the first time (about 20 seconds on an AYN Thor, 10 on a desktop graphics card), a second or so after that. Any button, key or tap skips it.
- **Mouse camera** (PC and Mac; Settings → Gameplay): click the picture and the mouse turns, tilts and zooms the camera. Off unless you turn it on.
- **Controller light** (Settings → Controls): a DualSense, DualShock 4 or Switch Pro controller glows sky blue in the field and red in battle.
- **Android: touch controls of the game's own** (Settings → Controls → Touch controls), with opacity and size.
- **Cheat codes** ([#5](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/5)): Action Replay and Gecko codes that write memory, from `Cheats/<disc ID>.ini` in your data folder, with a **Cheats** switch in the in-game menu.
- **Ship battle HUD setting** (Settings → Graphics: Spread out, Bar + grid centred or Centred) ([#25](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/25)): the Item list no longer runs off the screen in widescreen, and attack names sit at the edges.
- **Tap or click the in-game menu**, and **F1 saves a state** on desktop ([#19](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/19)).
- **Drop files on the launcher** (PC and Mac): a disc image, a save, a texture pack or a Dreamcast disc goes where its Select button would take it.
- **Laptops with two graphics chips use the faster one** ([#32](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/32)).
- **Crash reports and a log on every platform**
  - The log is `Logs/skies-standalone.log` in your data folder; if the game crashes, it says where, and on Windows a `crash-….dmp` file is saved beside it.
  - Nothing is sent anywhere: attach them to an issue.

## Fixed since 0.83

- **Smoother 60 fps and Display refresh:** torch flames, sprites, small objects and the pier at Maramba no longer jump ahead of everything else, and two similar objects side by side no longer get mixed up ([#18](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/18), [#24](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/24)). The FPS counter shows the frames that actually reach your screen.
- **Menu text** no longer garbles at 60 fps, and the clouds behind the menu no longer turn blocky after the ship's start menu ([#37](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/37)).
- **Ship battles with Invincible on:** your ship can no longer be sunk, a ship already left at 0 HP is refilled, and the ship's name and HP panel shows when it's hit ([#36](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/36)).
- **Battle, widescreen:** the enemy's name and HP box sits beside the party's portraits, at the edge of the screen or of the HUD area you picked ([#38](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/38)).
- **Ship battle HUD:** the banners sit slightly in from the screen's edges, so big damage numbers next to the enemy's banner are no longer cut off ([#25](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/25)).
- **Android:** the walls of the Valuan throne room no longer flicker ([#34](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/34)).
- **Grand Fortress gate:** the turrets' shadows no longer make the wall see-through ([#23](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/23)).
- **Battle damage numbers showed "0"** on Apple M4 Macs and some newer Android phones ([#16](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/16)).
- **60 fps: faces no longer jump between expressions** ([#18](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/18)), and **characters no longer get squashed** for a frame when they turn quickly ([#35](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/35)).
- **Dreamcast music is level with the GameCube music**, with more headroom ([#19](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/19)).
- **Widescreen: the effect behind Drachma's victory pose** turns with the camera shake without shearing, at the picture's width ([#22](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/22)).
- **Widescreen: Sailors' Island's bridge keeps the floating rocks and the tower in the sky** ([#21](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/21)).
- **See-through textures no longer look blocky** at higher resolutions ([#35](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/35)).
- **Sharper textures on widescreen screens**: Resolution "window" now fills the window instead of stretching a 4:3 picture ([#35](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/35)).
- **No more thin lines in the sky** with anti-aliasing (MSAA) ([#35](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/35)).
- **Security: a crafted save state can no longer make the memory card write a file outside its folder.** Damaged or crafted save states, disc files and texture-pack images are refused instead of crashing.
- **Stick dead zone and rumble set in the launcher** now apply in the game.

## Not in this release

- **Android 7 and 8:** the new engine needs Android 9 or later; on 7 and 8 the app keeps using the Dolphin engine.
- **Dolphin's video backend settings** (the Renderer setting replaces them) and **netplay**.

## Installing and updating

Your data folder (moved or portable too), settings, memory card saves and save states carry over from every earlier version; 0.83's save states are converted when they load.

The game's patch changed, so your disc is needed once more: choose **Select Disc** in the launcher and pick the same disc image (it takes a few seconds). On Android the app does this by itself.

- **Windows / Linux / macOS:** unpack the new version and run it. macOS: allow it in System Settings → Privacy & Security the first time (not notarized).
- **Android:** install the APK over the version you have, as an update.
- **Going back to 0.83:** load a memory card save (0.83's Continue may pick the new engine's newest save state and refuse it). On Android, going back means uninstalling first, which deletes the app's data unless you moved the data folder: back up your saves.

## Thanks

To everyone who tried 0.93, 0.92, 0.91 and the test builds and reported what they found, especially [Cawl87](https://github.com/Cawl87), [GLEclipseGaming](https://github.com/GLEclipseGaming), [doc-haz](https://github.com/doc-haz), [ghettowario](https://github.com/ghettowario), [workmax67-create](https://github.com/workmax67-create), [chrisbrasington](https://github.com/chrisbrasington) and [shoopkid](https://github.com/shoopkid). Several features come from [Dusklight](https://github.com/TwilitRealm/dusklight), the Twilight Princess port on the same [Aurora](https://github.com/encounter/aurora) renderer: thank you to both projects.

---

Controls, settings and the rest are in the [README](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp#readme). Please [report problems](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/new/choose) with your platform, device and the log (`Logs/skies-standalone.log` in your data folder).
