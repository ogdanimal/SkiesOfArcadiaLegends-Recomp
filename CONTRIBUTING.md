# Contributing

Thanks for helping improve **Skies of Arcadia Legends: Recompiled**!

## Before starting

- **Check existing issues and PRs** (and leave a quick comment before starting on a larger change or bug fix) so work isn't duplicated.
- **Keep changes focused**: one issue or improvement per pull request.

## Pull request rules

- **Target branch:** open pull requests against `dev`. `main` only moves forward to `dev` commits that have passed `validate.yml`.
- **No game data:** never commit disc images (`.iso`, `.rvz`, `.gcm`, `.gcz`, `.wia`, `.ciso`), `main.dol`, generated code (`codegen/`), compiled game modules (`gGEA*P_recomp.*`), saves, or copyrighted textures/assets from the game or third-party packs.
- **Submodule changes:** edits inside `lib/ModernGekko`, `lib/ModernGekko/vendor/dolphin`, `lib/ModernGekko/vendor/dolphin/DolRecomp`, or `lib/HighlyTheoretical` must be exported as patch files in `patches/`. See [BUILDING.md](BUILDING.md) and [`patches/README.md`](patches/README.md). For `lib/ModernGekko/vendor/dolphin`, the first command below writes the patch; for the other three, use `git diff` inside the submodule. The second command checks all patches:
  ```sh
  tools/regen-recompcore-patch.sh NAME [NEW_FILE...]
  tools/check-patches.sh
  ```
- **License:** contributions are licensed under **GPL-3.0** (see [`COPYING`](COPYING)).

## Building and testing

CI does not run on pull requests from forks (so fork code never has access to the private secrets repository holding the retail DOLs). Please test your changes locally with your own disc before opening a PR, and describe in the PR:

- Which platform, renderer, and disc region (`GEAE8P` / `GEAP8P` / `GEAJ8P`) you tested.
- Which setting or scene you verified (and anything you couldn't test).

Full build instructions for Windows, Linux, macOS, and Android are in [BUILDING.md](BUILDING.md).

## Reporting bugs

See [Reporting a Problem](README.md#reporting-a-problem) in the README. Attach `Logs/skies-standalone.log` from your data folder (or **Settings → About → Copy device info** on Android) and mention the disc region and where in the game it happens.
