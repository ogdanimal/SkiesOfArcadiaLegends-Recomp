Shorter waits around battles, smoother 60 fps, and less work for your device.

> [!IMPORTANT]
> **You need your own Skies of Arcadia Legends disc** (GameCube: USA, European or Japanese) as RVZ, ISO, GCM, GCZ, WIA or CISO.
> Nothing here contains game data.

> [!NOTE]
> **Updating on Windows, Linux or macOS:** open the new version, choose **Select Disc** and pick the same disc image once more. It takes a few seconds.
>
> **Updating on Android:** install the new APK over the old one. The rest happens by itself.
>
> Your saves, save states and settings stay. You don't need to add your Dreamcast discs or texture packs again.

## Battles

- **Shorter waits:** battles start faster, and you get back to the map faster. This works on every system and with all three discs.
- **Attacks and spells** no longer make the picture stop for a moment while their sound loads.
- **Pirates' Wrath** needs less work from your device in its heaviest part, and it no longer stops for a moment near its end.
- **Second battle:** it no longer opens with the screen of the battle before it.

## 60 fps

- **World map:** sailing looks more even.
- **Fast camera turns:** we fixed several faults where railings and pieces of the scenery came apart ([#24](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/24)). If you still see one, please tell us where.
- **Smoke** no longer flickers.
- **Battles:** fast camera swings now run at 60 fps too.
- **Fast battles (2x):** switching between fast and normal speed no longer makes the picture stutter, on devices with power to spare.
- **Cutscenes:** at about 170 camera cuts, one wrong picture used to flash by. It's gone, at 30 fps too.
- **Scene changes** no longer turn 60 fps off for a second.
- **Starting a battle on Windows** no longer stops the picture while Windows checks the game's files. At high resolutions like 4K, the start of a battle is smoother too.

## Widescreen

- **Cutscenes:** 16 more shots no longer show the edge of the set, such as the shops on Sailors' Island and Vyse's house ([#10](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/10)).
- **Effects:** more of them reach the sides of the picture, such as Galcian's flames and Grendel's glow.
- **4:3 screens:** if you never chose a picture shape, a 4:3 screen now starts with the original 4:3 in full screen. This can also happen on Android if you had picked 16:9. You can change it with **Graphics → Picture**.

## Fixed

- **Field speed:** at 1.5x to 3x, steering no longer changes the camera on the world map, and one press no longer counts twice ([#56](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/56)).
- **Save states from an older version:** the first picture after loading no longer flashes, and battle speed keeps working if you saved during a ship battle.
- **Save states at 6x resolution:** saving no longer fails right before or after a world map battle.
- **Full disk:** if your disk is full, the game no longer empties your memory card save or your settings. It can't write the new save then, and it doesn't tell you yet. Free some space and save again.
- **Small screens:** the launcher window now fits on laptops with a small or enlarged screen.
- **Windows PCs with Intel Iris Xe graphics:** grey, red or white blocks no longer show up around some battle effects.

## Steam Deck

- **European and Japanese discs:** the Deck tuning now works with them too, as we said in [#43](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/43). It means fewer sound gaps around battles.
- **After a slow moment,** 60 fps usually comes back after about one second instead of three.

## Android

- **Steadier picture on devices with a Snapdragon chip:** one late picture no longer holds up the next one.
- **Settings page:** it now fits large text sizes.

## Performance

- **Windows:** the game's own work needs about 40% less of your processor than in 0.95.0. We measured a town, a fight and the world map on two PCs.
- **Shadows** cost the graphics chip less.

## Good to know

- Short pauses can still happen when a new place loads.
- A save state made in this version may not load in 0.95.0.
- **After you save, wait two seconds before you close the game.** If you close it right away, the new save can get lost. This will be fixed in the next version.
- **Saves:** if you load an old save state and then save in the game, the next start can show an older save. Your new save is still there. We're working on a fix that brings it back.
- **Android: let the game finish starting.** If you close it during "Preparing shaders" or in the first 10 seconds, it uses OpenGL ES from then on. To go back: **Settings → Graphics → Renderer → Vulkan**. We're working on solving this in the next release.
