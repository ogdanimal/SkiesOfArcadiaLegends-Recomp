Shorter waits when you go somewhere new, and better care for your saves.

> [!IMPORTANT]
> **You need your own Skies of Arcadia Legends disc** (GameCube: USA, European or Japanese) as RVZ, ISO, GCM, GCZ, WIA or CISO.
> Nothing here contains game data.

> [!NOTE]
> **Updating on Windows, Linux or macOS**
> - From 0.95.1: open the new version and choose **Start Game** or **Continue**. You don't need your disc image this time.
> - From an older version: choose **Select Disc** and pick the same disc image once more. It takes a few seconds.
>
> **Updating on Android:** install the new APK over the old one. The rest happens by itself.
>
> Your saves, save states and settings stay. You don't need to add your Dreamcast discs or texture packs again.
>
> The first start after this update shows "Preparing shaders" once more. On a phone, that can take up to a minute.

## Shorter waits

- **New places:** towns and dungeons load much faster. In our tests, the wait went from about 2 seconds to less than 1.
- **World map:** getting there now takes about 1 second instead of 4 or 5.
- **Story scenes:** the picture stops less often while a scene loads its sounds.
- **New Game:** the first scene changes in the opening are shorter too.
- **Menus:** the save screen, shops, the world map's chart, and the lists of discoveries and bounties open without a short stop.

## Your saves

- **Right after saving:** your save is now safe as soon as the game says "Saving completed." You no longer need to wait before you close the game.
- **Closing the game while it saves** no longer damages the save that was there before.
- **Saves that seemed to be lost:** if you loaded an older save state and then saved in the game, the next start could show an older save. That's fixed. If an older version hid one of your saves this way, this version finds it and brings it back.
- **Full disk:** the game now tells you when your save did not reach the disk. It keeps trying, and tells you when it worked.
- **Settings and save states:** you now see a message when they can't be saved.
- **Auto-saves** no longer save the title movie, the Game Over screen or the disc error screen. So they don't push out your good ones.

## Fixed

- **Memory card or USB drive:** if it needs a moment to answer, the game now waits for it.
- **Drive pulled out:** you now see the game's own error screen. Put the drive back, and the game goes on by itself. Or hold B, X and Start together to start again.
- **60 fps:** in one scene, a beam of light no longer jumps in front of the ship for a moment.
- **Windows:** the game window opens in the middle of the screen.
- **Mouse camera:** it no longer turns by itself after you load a save state or walk through a door.
- **Android:** closing the app during "Preparing shaders" or right after it starts no longer changes the **Renderer** setting. If yours says OpenGL ES and you didn't choose it, set it back: **Settings → Graphics → Renderer → Vulkan**.

## Good to know

- Did you go back with an old save state and then save over a newer save? The newer one is kept as a spare file. Its name ends in `.replaced`.
- Short pauses can still happen when a new place loads.
