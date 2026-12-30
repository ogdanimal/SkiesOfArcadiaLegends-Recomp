This small update fixes game starts, menu clicks and one cutscene. Nothing about how the game plays has changed.

## Starting the game

- **Windows:** the game now starts from a folder with accents in its name, like `Spiele é ü`. Before, no window came up. This needs Windows 10 version 1903 or newer, or Windows 11.
- **Windows and Linux:** closing the game very early a few times no longer stops it from starting. Before, it asked you to change the **Renderer** setting.

## Menu and saves

- **Mouse:** with **Mouse camera** on, you can click the rows of the open menu again. The pointer stays while the menu is open.
- **Dark picture:** the game gets darker if you don't press anything for five minutes. A save state made then no longer starts dark.

## 60 fps and Display refresh

- **Burning forest:** in one cutscene, parts of the big ship's arm came loose while it moved. Now the arm stays in one piece ([#60](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/60)).

## Portable folder

- **Windows and Linux:** if you use `portable.txt`, the prepared graphics files are now kept in the `User` folder too. The first start after this update takes longer, because the game prepares them once more.

## For people who build the game

- There is now a guide for helping with the project, some first automatic tests, and better Windows build scripts. Thanks to Katkat95 for all of these ([#62](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/pull/62), [#63](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/pull/63), [#64](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/pull/64), [#65](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/pull/65)).

> [!NOTE]
> **Updating on Windows, Linux or macOS**
> - From 0.93.0 or newer: open the new version and choose **Start Game** or **Continue**. You don't need your disc image.
> - From 0.92.0 or older: choose **Select Disc** and pick the same disc image once more. It takes a few seconds.
>
> **Updating on Android:** install the new APK over the old one. The rest happens by itself.
>
> Your saves, save states and settings stay. You don't need to add your Dreamcast discs or texture packs again.

> [!IMPORTANT]
> **You need your own Skies of Arcadia Legends disc** (GameCube: USA, European or Japanese) as RVZ, ISO, GCM, GCZ, WIA or CISO.
> Nothing here contains game data.
