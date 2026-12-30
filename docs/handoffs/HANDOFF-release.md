# Handoff: releases (Windows, Linux, macOS, Android)

## How a release goes since v0.95.2 (2026-12-27) [run: v0.95.2, v0.95.4 and v0.95.5]

The files players get are the files that were tested. The steps are in `BUILDING.md`, *Cutting a release*. In short:

1. The new notes are in the commit: `tools/release.sh check VERSION SHA` stops when they are still the last release's. (Before the build it then ends with "No green release-mode validate run": right so.)
   The owner says yes to a build. Then the release-mode run on `dev`: `gh workflow run validate.yml --ref dev -f release=true -f vname=VERSION`.
2. Test its packages (30 days). Write the run's number down here: v0.95.2 52193798754, v0.95.4 52333686513, v0.95.5 52374594924.
3. `tools/release.sh check VERSION SHA`, then, with the owner's word for push and tag, `tools/release.sh VERSION SHA`.
4. The run waits at `android-sign`. The owner approves it, or says so for this one release.
5. Check the draft (*Release checks* below), then the owner's word to publish.

**Before approving `android-sign`:**

- The run is `release.yml` on the tag, at the expected commit.
- The job `packages` is green. Its summary names the run that was tested and the five SHA-256s: compare the run's number with step 2.
- Only `android-sign` waits. It asks a few minutes after the tag now, not after half an hour.

**The draft check** (*Release checks* below) stays the owner's rule, for every platform. What is new:

- Windows, Linux and macOS: compare `SHA256SUMS.txt` with the tested files first. The same sum = the same file. Whether that is enough for these three is the owner's to say.
- Android is signed after the test, so its full check on a device is always needed.
- `--build` makes new files: then every platform is tested from the draft, as before.

**Don't run `tools/setup-github-protection.sh` between the test and the release:** it deletes every artifact, the tested packages too.

Sections below this one tell how earlier releases went. Where they say that the tag builds the packages, that was before v0.95.2.

## Versions and the release path (the owner, 2026-11-21)

"We drop the standalone addition and go back to normal versioning": no more `-standalone.N` tags. main, dev and
`aurora-backend` hold the same line (the new engine), so releases are cut the normal way again:
`tools/release.sh VERSION SHA` fast-forwards main to a validated dev commit and tags it. `release.yml` now accepts
tags on main only (the `aurora-backend` prerelease exception is gone) and ALWAYS makes a draft, with
`release/release-notes.md` (renamed from `test-build-notes.md`) as its notes: the old normal path published at
once with a generic text (Android 7+, an old known issue) and generated notes. A `-suffix` tag is still a
prerelease. Publish by hand after the checks below: `gh release edit vVERSION --draft=false`.
**Branches (2026-11-22):** dev is the only working line. `aurora-backend` stays frozen at `090d2b5` (v0.91.0-beta's
docs): no workflow builds it and nothing pushes to it any more (the first dev-only push: `090d2b5..3813448`, the
`interp60-warp` merge). Deleting it on GitHub is the owner's call. Release path: dev, then fast-forward main, tag.
The owner's picks: the next release is **v0.91.0-beta** (a prerelease, like v0.83.0-beta), and the new engine is
now the recommended release in both READMEs (v0.83.0-beta: the last Dolphin-engine release; Android 7 / 8 keep
using the Dolphin engine).

**State 2026-11-21 afternoon (history; released, see below):** the owner kept the v0.91.0-beta notes and added a round of fixes: #35 (823db67),
#25's Bar + grid HUD (88f931e), game patch ws36 (d9b5384: #21, #25 banners, #22; new release patches for all
three discs, so every install repatches on first start), the notes updated for them. Pushed to dev at the owner's
word for CI. Next: a green validate on dev's head, fast-forward main and `aurora-backend`,
`tools/release.sh 0.91.0-beta <sha>`, approve `android-sign`, the full draft checks below, then the owner's word
to publish. After publishing: the replies in `build/issue-replies-1121.md` (#35, #25, #21, #22, #23; #34 posted).
**Devices (2026-11-21):** both the Thor's and the Pocket 5's test apps (`com.skiesofarcadia.recomp.test`) hold
`skies-recomp-ws36b-2026-11-21-test.apk` (ws36 + the #34 order-bias trial, off unless `env.txt` sets
`AURORA_ORDER_BIAS`); their games were repatched to ws36 (the Thor's `Games/GEAE8P` got `sys/main.dol.orig`, the
Pocket 5's `GEAP8P` the ws36 DOL pushed by hand). The release apps weren't touched.

Ordering lesson (2026-11-21): GitHub dates a release by its tag's commit and orders same-day releases by version,
comparing `standalone.11` as text, so `.11` sat below `.9`; moving its tag to a commit of the next UTC day fixed it.

## Released (2026-11-22): v0.91.0-beta, the first normal release of the new engine

- **Published** 2026-11-22 00:57 UTC as a prerelease (the owner: "Publish it"); tag on `21e6c02` (main = dev),
  release run 44961345404, all jobs green. `android-sign` is gated by the GitHub environment named `release`
  (approve that one on the run's pending deployments). The public downloads match `SHA256SUMS.txt`.
- **Checked on the draft:** SHA256SUMS; PII scan of 14166 extracted files (only the known Dolphin / PEM / doc
  strings); APK signer, versionName `0.91.0-beta`, not debuggable / testOnly, JNI 97 of 97; the Thor's release app
  over `.11` (it repatched its disc to ws36) past Start Game, 5461 of 5461, 1.00x; Linux tar.gz and the AppImage's
  own binary from the save-point state (5461 of 5461, Vulkan); Windows (D3D12, 5461 of 5461, 1.00x); macOS on
  the Mac mini (Metal, digits, the #21 bridge, the #25 banners).
- **Windows lesson:** with the PC's display asleep every build runs at 0.20x (`.11` too); check with the screen on.
- **Replies posted** on #35, #25, #21, #22, #23 (after publishing), #16 closed (confirmed on an M4), #29's font
  textures tried (they work as an HD texture pack; results posted).

## Release checks (the owner's rule, 2026-11-20)

Every release, before publishing: download the draft's own files and test **each platform's package on that
platform**. A local or test build never stands in for a release package. This is how `.6` and `.7` shipped
an Android APK that closed at Start Game: only debug test APKs were ever run, and R8 shrinks release builds only.

| Package | Where | What |
|---|---|---|
| All | here | `SHA256SUMS`; a PII scan of every extracted file (the sweep's patterns) |
| Android APK | here, then a device (AYN Thor, or the Nova; never the owner's own release app or data) | signer against `release/android-signer.sha256`; no testOnly or debuggable; versionName; `tools/check-apk-jni.sh`. Then install, import the disc, and play past Start Game |
| Windows zip | Windows (the Windows session, or `cmd.exe`) | `skies-run.exe` from a save state: D3D12, module chunks 5461/5461, 1.00×, a log without user paths |
| Linux tar.gz / AppImage | WSL or Linux | the same from a state: Vulkan, chunks, log |
| macOS zip | the Mac | the same; plus battle damage digits (#16, FEAT_AFP) |

## Released (2026-11-21): v0.90.0-standalone.11, the fifth test build (replaces `.10`)

- **Published** 2026-11-21 02:19 UTC as a **prerelease** (the owner: "Publish .11"); tag on `94c1a1b`, release run
  44847089410, all jobs green; `android-sign` approved by the owner. The public downloads match `SHA256SUMS.txt`.
- **Checked on the draft:** SHA256SUMS; PII scan of 14140 extracted files (only Dolphin's known strings); APK
  signer, versionName `0.90.0-standalone.11`, not debuggable / testOnly, JNI 97 of 97; the Thor past Start Game
  over `.10`; Linux and Windows from the save-point state (5461 of 5461, Vulkan / D3D12, 1.00x, logs clean); macOS
  on the Mac mini (Metal, digits, seeded cache, Display refresh at 144 Hz, the mouse turn settles and lets go).
- **First release without the Dolphin runner build:** dev's validate 44840065408 green; the Windows launcher step
  18.3 -> 14.0 min (the job 23 -> 18 min), Linux and macOS unchanged.
- **Replies posted** on #20 (Display refresh), #34 (shader preparation; the throne room flicker asked about,
  not looked at yet) and #35 (soft textures, sky seams, 60 fps squash, after Fina's flashback).

### How `.11` was made

- **Why not `.10`:** its draft passed every package check (SHA256SUMS; PII scan of 14166 extracted files: only
  Dolphin's Triforce / BBA / PEM strings and upstream doc emails; APK signer, flags, versionName, JNI 97 of 97;
  the Thor past Start Game over `.9`; Linux and Windows from the save-point state, 5461 of 5461, Vulkan / D3D12;
  macOS on the Mac mini: Metal, digits, seeded cache, Display refresh at 144 Hz), but the Mac's mouse-camera run
  found the field turn never settling: the game turns in steps of 0x200, the mouse code wanted 16, so after any
  mouse turn it held a small C-stick X for good and the pad's and keyboard's camera turn stopped working. The
  owner: "Fix it in .11". The `.10` draft stays unpublished.
- **What `.11` adds:** that fix (`058e9dd`); the desktop jobs no longer build the Dolphin runner
  (`79c0aab`, `8f29994`); dev now holds the new engine's line (`00ab9be`, merge of dev's README). The notes
  (`release/test-build-notes.md`) are `.10`'s, in short bullets (the owner's edit on the `.10` draft).
- **Before the tag:** dev's validate run on the new CI (no Dolphin runner) green on every platform.

## TAGGED (2026-11-20 evening): v0.90.0-standalone.10, the fifth test build, NOT published (superseded by `.11`)

- **Tagged** `v0.90.0-standalone.10` on `fa57e89` (lightweight, as `.9`) with the owner's word ("do what needs to
  be done to properly get the next release out"); release run 44829795770. The owner also said "just approve it"
  for `android-sign` (approved through the pending-deployments API once it asks). Publishing waits for the
  draft checks (*Release checks* above) and the owner.
- **Draft checks:** this session does the checksums, the APK (signer, flags, versionName, `check-apk-jni.sh`, the
  AYN Thor), Linux (WSL) and Windows (`cmd.exe`); the Mac session (Remote Control, "Caffinate session" on the Mac
  mini M4) downloads the macOS zip itself with `gh` and runs it headless / windowed: Metal, chunks, 1.00x, #16
  digits, the seeded list ("1626 rows merged"), Display refresh (`SKIES_INTERP=2`) and the mouse camera
  (`SKIES_MOUSE_SCRIPT`). The menu click and a real mouse capture on the Mac are the owner's to try by hand.
- **Pushed before the tag:** `standalone-issues` -> `aurora-backend` `7ef653b..fa57e89` in three pushes (the
  owner's "read the whole pii sweep and then push", then "push" twice): this build's commits, the Dusklight ports,
  docs, and `fa57e89` (the shader list from the sweeps, the notes). Secrets `5e0d68d`. Every sweep clean: the
  tree, the new commits' lines / messages / identities, and `strings` over every binary in the tree.
- **Contents** (commits after `7ef653b`; notes drafted in `release/test-build-notes.md`):
  - #35 soft textures: Resolution "window" covers widescreen windows (`d1bce57`).
  - #35 the slowdown after Fina's flashback (`1cfaf23`).
  - #35 the Tenkou Island sky seams: centroid varyings with MSAA (`c85534e`).
  - #35 60 fps "warping": a model turning in one frame no longer squashed (`f4be57a`).
  - #34 shaders prepared at start: `release/initial_pipeline_cache.db` in every package, the bar, and the MSAA
    sample-count fix for cached rows (`821ccab`, `deaff82`, `170aef6`).
  - Tools and docs: `tools/interp-check.py`, `tools/merge-pipeline-cache.py`; `60dd22d` and later docs commits.
  - The European and Japanese PGO profiles: secrets `5e0d68d` (pushed; it was `8c0c0cb` locally). The sweep
    found the build machine's path in 6 entries of each profile (static host helpers: `psq_load_value` /
    `psq_store_value`, `fma3`, the module's dispatch, named `/home/<user>/...;name`). The owner had them removed:
    `llvm-profdata-20 merge --text`, those blocks dropped, merged back (format 12), every other function identical.
    `pgo/windows.profdata` too (its older copy stays in the private repo's history). CI never used those entries
    (DolRecomp's game code is keyed by addresses; the helpers compile without a profile). Check a newly trained
    profile with `strings | grep` before pushing it.
  - The Dusklight ports (`522d085`..`f59e370`): Display refresh frame rate, the upstream Aurora GX fixes, crash
    reports, mouse camera, controller light, launcher drop, the Resolution row's size, AppStream metadata; in
    the notes' *New* section.
- **Checked:** Windows (the cover cost, the flashback, the MSAA seams and the 60 fps squash, RTX 5080 and UHD 770,
  D3D12 and Vulkan); the Pocket 5 test app (`ws35n10`, `ws35n11`); the Mac mini M4 (`skies-s9` at `6654e9a`); the
  AYN Thor test app (`ws35n15`: the shader preparation, 725 pipelines in 12.6 s cold, 0.9 s after, tap skip);
  a Fable review of the shader preparation, its findings fixed. The 255-map warp sweep: no engine problems.
- **Left before tagging:**
  - DONE 2026-11-20 evening: `release/initial_pipeline_cache.db` rebuilt from the old list, the Windows sweep cache
    (`%APPDATA%\Skies of Arcadia Legends\pipeline_cache.db`, 1575 rows) and WSL's (775):
    `tools/merge-pipeline-cache.py`, 1626 pipelines (was 854), 0 skipped at the seed. Cold preparation: the AYN
    Thor 1203 pipelines in 19.5 s (was 725 in 12.6 s), the RTX 5080 1194 in 9.7 s, WSL llvmpipe 1200 in 7.0 s;
    a second start compiles nothing.
  - DONE: the Windows keyboard skip (Space posted to the game's window at ~2.5 s: "161 pipelines in 2.5 s
    (skipped by the player)"; `C:\dev\SkiesStandalone\dl-prepskip.ps1`, its own `--title` so the cache is
    cold). Not checked: a controller's skip on Windows (none connected; the same SDL check), the Mac (the
    bundle's Resources path: on the draft).
  - A CI run that shows the EU / JP modules built with their profiles. `validate` started by hand on
    `aurora-backend` can't show it: its codegen jobs need the `ci` environment, which deploys only from `dev`,
    `main` and `v*` tags ("Branch aurora-backend is not allowed to deploy to ci"; every dispatched run on this
    branch fails there, e.g. 44826619922 at `f59e370`); its host jobs (`standalone-host.yml`) still build the
    engine for Linux / macOS / Windows (all three green at `f59e370`: the Dusklight ports compile on macOS too). The codegen with the profiles runs at the tag's `release.yml`.
  - Then the usual *Release checks* on the draft, every platform's own package.
- **Devices:** the Thor has the test app (`com.skiesofarcadia.recomp.test`, the game pushed to its
  `Games/GEAE8P`) beside the `.9` release install, now on `ws35dl1` (the `ws35n15` module and the Dusklight
  ports' host); the Pocket 5's test app is on `ws35n11`.

## Released (2026-11-20): v0.90.0-standalone.9, the fourth test build

- **Published** 2026-11-20 18:25 UTC as a prerelease; #35 comment posted.

- **Tagged** on `7ef653b` with the owner's approval: "push, tag and publish v0.90.0-standalone.9, and approve
  android-sign for it". Release run 44781370962; `android-sign` approved through the pending-deployments API.
- **Contents:**
  - #35: the character menu speed on D3D;
  - the frame-wait skip;
  - background save states;
  - the vertex-size cache, the audio and 60 fps tidy-ups, the headless build;
  - the CI APK guard (`tools/check-apk-jni.sh` in `validate.yml`).
  - The fast-FP patch is registered but unused.
- **Notes** (`release/test-build-notes.md`): thank Cawl87.
- **Checked on the draft:**
  - SHA256SUMS; the pinned signer; versionName `0.90.0-standalone.9`; `check-apk-jni.sh` 97 of 97; a PII scan
    of all 11434 extracted files (only `/home/runner`, `/Users/runner` and Dolphin's known strings).
  - Linux: `skies-run` from the save-point state, Vulkan (CPU), 5461 of 5461, 1.00× (`.8` was 0.76× there).
  - Android: the signed APK on the AYN Thor as an update over `.8`, past Start Game, no crash.
  - Windows (the Windows session): D3D12, 5461 of 5461, 1.00×, log clean. Character menu on the UHD 770 at
    1440p: D3D12 about 4.0×, D3D11 about 3.7× uncapped.
  - macOS (Mac mini M4): Metal, 5461 of 5461, 1.00×, real damage digits (#16), log clean.

## Released (2026-11-20): v0.90.0-standalone.8, the third test build

- **Published** 2026-11-20 16:38 UTC as a prerelease, tag on `67cc84b`, release run 44763742068. The
  owner approved the push, the tag, the publish and `android-sign` for this build.
- **The first tag was remade.** The first `.8` tag (on `001c4d5`) was cancelled and deleted before any
  draft existed, once the Thor showed every Android APK closing at Start Game. Owner's choice: remake `.8`
  with the fix.
- **What it has:**
  - #34: Android's Start Game crash. R8 removed Java methods the native code needs;
    `recompcore-android-standalone-r8.patch`.
  - #35: blocky textures (min filter), the boss battle entry swirl (copies without alpha), and the FPS
    counter in 60 fps mode.
- **Checked on the draft:**
  - SHA256SUMS; the APK signer is the pinned key; no testOnly or debuggable; versionName
    `0.90.0-standalone.8`.
  - `tools/check-apk-jni.sh`: 97 of 97 methods present.
  - A PII scan of every extracted file: only `/home/runner` and `/Users/runner`, plus Dolphin's known
    PEM, Triforce IP and BBA MAC strings.
  - The Linux package's `skies-run` from the save-point state: Vulkan, 5461 of 5461 chunks, log clean.
  - The Windows package, checked by the Windows session: D3D12, 1.00×, 5461 of 5461, log clean.
- **New release rule:** **the signed APK from the draft, installed on a device (the AYN Thor) and played
  past Start Game.** `.6` and `.7` were only ever run as debug test APKs, which R8 doesn't shrink, and that's
  how the crash got out.
- **Next build:** the local performance commits after `67cc84b` (frame-wait skip, async saves, vertex-size
  cache, the small fixes, the CI APK guard). Fast FP stays an experiment; development notes, *Performance work*.

## Released (2026-11-20): v0.90.0-standalone.7, the second test build

- **Published** 2026-11-20 03:57 UTC as a **prerelease** ("Do it!" from the owner); tag on `7eecdfc`, release run
  44664011739, all jobs green. The owner gave explicit permission to approve `android-sign` for this build only
  (done through the API's pending-deployments call; ask again for the next one).
- **What it has** (`release/test-build-notes.md`, the whole body): #16 (FPCR.AH: damage numbers on M4 / Exynos
  1580), #26's DC blocker and the Dreamcast pinned-output log line, the log in `Logs/skies-standalone.log` on
  every platform, the renderer crash safeguards (Android, Windows, Linux; maybe #34), the Android launcher
  reading the game's settings again, the in-game menu taking taps and clicks, the new READMEs and licences.
- **Checked on the draft before publishing:** SHA256SUMS; the APK's signer = `release/android-signer.sha256`, no
  `testOnly` / `debuggable`, versionName `0.90.0-standalone.7`, `libskies.so`, `libskiesvk.so` and the three
  modules; the arm64 module's and `libskies.so`'s `msr FPCR` paths set only the rounding mode and FZ, never AH;
  a PII scan of all 11434 extracted files (only `/home/runner/` paths); the Linux package's `skies-run` (module
  5461 / 5461, Vulkan, `Logs/skies-standalone.log` written) and the Windows package's (Direct3D 12, 1.00x, the
  log written, no user paths) from the converted save-point state. Android: the same code on the Pocket 5's test
  app (the release app wasn't touched).
- **Before the tag:** two `validate` dispatches on `aurora-backend` (the codegen jobs fail there by design, the
  `ci` environment being dev and tags only): 44658171850 caught a macOS compile error (the renderer guard's call
  outside its `#if`), fixed in `7eecdfc`; 44662688280 built the Windows, Linux and macOS hosts.
- **Replies:** #16 (fixed, asks both reporters to confirm), #26 and #34 (ask for the new log) posted.
- **Next build:** write `release/test-build-notes.md` fresh again.
  - **What it has** (pushed to `aurora-backend` 2026-11-20; it becomes `.8`):
    - `a0224ea`: #35's texture filter and the FPS counter in 60 fps mode.
    - `0194554`: #35's boss battle entry swirl, from EFB copies without alpha.
  - Each fix has its own patch (`recompcore-gxruntime-min-filter`, `recompcore-gxruntime-copy-no-alpha`).
  - Checked on WSL and on Windows (D3D12 and D3D11), not yet on Android or macOS.
  - Credit Cawl87 (#35).

## Released (2026-11-19): v0.90.0-standalone.6, the first public test build of the new engine

- **Published** 2026-11-19 20:35 UTC as a **prerelease** at the owner's request ("we need to release something so
  people can test the standalone"); tag on `ddff295`, release run 44597768457. "Latest" stays v0.83.0-beta (every
  release is a prerelease, so GitHub's latest-release lookup returns none either way).
- **How it got there:** `.5` was tagged on `3e03ed7`; its run failed in the Android Dawn job (`yes | sdkmanager`
  under pipefail: the step had been `continue-on-error` before release mode, so it never showed) and was
  cancelled before a release existed. The fix is `ddff295`; moving the `.5` tag needed a remote tag deletion the
  permission rules refused, so the fixed build is `.6`. Afterwards the owner approved deleting the orphan `.5`
  tag and the `.4` draft (which had review S1); the `.4` **tag** remains. The owner approved `android-sign` for
  `.6` (done through the API's pending-deployments call); ask again for the next build.
- **Checked on the draft before publishing:** SHA256SUMS; the APK's signer = `release/android-signer.sha256`
  (the v0.83 key), no `testOnly` / `debuggable` (the v0.9.0 install bug), `libskies.so`, `libskiesvk.so` and the
  three modules; a PII scan of all 14090 extracted files (only `/home/runner/` paths); the Linux package's
  `skies-run` on a European Dolphin state (converted, patched Dawn: MSAA 1x / 4x / 8x); the Windows package in
  portable mode (`portable.txt`: the launcher made `User\` beside it; `skies-run --user-dir` used its card
  folder; MSAA 1x-8x; 2.33x; no user paths in the log). Android: the same code tested on the Pocket 5's test app
  (the release app wasn't touched).
- **Release notes:** rewritten in v0.83's layout (summary line, warning and disc callouts, New, Expected
  performance with the measured table, Fixed with reporters thanked, Not in this build, Installing and updating);
  `release/test-build-notes.md` is now the **whole** body of a test build's notes (`release.yml`, no generated
  changelog): write it fresh for each build.
- **After publishing:** README.md and `release/README.md` rewritten for the new engine, and the new engine's
  third-party components credited with their licence texts shipped (`release/licenses/`, `d24c6ad`): the `.6`
  downloads still carry the old READMEs and lack those licence files, so the next build should follow soon. The
  front-page README (main / dev, `22d4398`, pushed to both at the owner's request) now has *Where the project
  stands*: v0.83 recommended, `.6` in testing, no more Dolphin-engine releases. That commit is not on
  `aurora-backend`: at the cut-over merge keep `aurora-backend`'s README and carry the status section over.
- **Next** (superseded by `.7` above): its items all shipped in v0.90.0-standalone.7. The test folders on C: were deleted with the owner's approval (2026-11-19), with the old Dolphin-era ones (below).

- **C: cleanup (2026-11-19, the owner approved twice):** deleted `C:\dev\SkiesRelTest6` and this session's test
  folders in `C:\dev\SkiesStandalone`, plus the Dolphin-era test folders `C:\dev\SkiesAuroraRun`, `SkiesUncensor`,
  `SkiesPerf`, `SkiesLang`, `SkiesCI`, `SkiesPal60`, `SkiesGfx`, `apk`, `fmabench`, `skiesperf-src.tar` and old Skies
  APKs in `C:\Users\Public` (~45 GB). Kept: `SkiesRecomp` and `SkiesRomhack` (the Dolphin side of the performance
  comparison, for the cut-over's re-measurement), `SkiesIssues` (the owner's #24 VRR test), `SkiesInterp` (2026-11-22: the `interp60-warp` build, its
  run folder and test logs; `lib` there is a junction to `SkiesStandalone\lib`, so delete only the junction), `SkiesI37` (2026-11-22: the #37 Windows checks, its own copy of the sources, `shot37.ps1`; no junctions), `SkiesStandalone`,
  `SkiesAurora` (its build takes Dawn / libpng / zlib from there), `dawn-src`, the LLVM toolchain. Handoffs that
  name the deleted folders describe past work.

## The .5 preparation (2026-11-19): review, fixes, CI (history; shipped as .6)

- **Review and its fixes (2026-11-19 afternoon, `ceecbed` on origin/aurora-backend):** a Fable review
  (`HANDOFF-review-standalone.md` -> `REVIEW-standalone-2026-11.md`, its *Fix status* section) found a High: a
  crafted save state makes the memory card write a file anywhere (S1). Fixed in the standalone (`hw_memcard.cpp`)
  **and in the Dolphin build**, which had the same flaw in Dolphin's own card code
  (`recompcore-gci-state-paths.patch`): **the released v0.83.0 is exposed.** The Dolphin-build fix waits on a
  local dev-based branch `gci-state-fix` (`f427c65`, worktree `~/projects/skies-gcifix`, applies on dev's
  chain), and stays there: **the owner decided against a Dolphin-engine fix release** (2026-11-19: no v0.83.1, the
  standalone is the remedy; the Dolphin engine is to be dropped, `HANDOFF-dolphin-removal.md`). The other Mediums and most Lows are
  fixed too (Android test hooks for test builds only, crafted-file limits, log redaction, the Invincible key, ...).
  **Never publish the `.4` draft** (it has S1); `.5` from `aurora-backend` has every fix.
- **CI since `ceecbed`:** `.github/workflows/standalone-host.yml`, called by `validate.yml` once per platform
  (`host-windows`, `host-linux`, `host-darwin`, `host-android`): the patched Dawn (cached) and the standalone
  built against it with no secrets; each platform job waits for its own and unpacks the host before it decrypts
  the game's code. In a release a missing patched Dawn fails the job. A `workflow_dispatch` of `validate` on
  `aurora-backend` runs these jobs fully (the codegen jobs fail there by design: the `ci` environment takes dev
  and tags), so the host build is proven before a tag; the first such run is 44590023832.

- **Release status (2026-11-19, ~10:30 EST):** nothing published. `v0.90.0-standalone.4` is still a **draft**
  (the workflow makes every standalone test build a draft; the owner never published it), and it's out of date:
  built from `52bbf15`, before the touch controls, ws35, the launchers' dead zone / rumble fix and the rest
  below (its notes say Android needs a controller). `v0.90.0-standalone.5` doesn't exist: Claude's tag push was
  refused by the permission rules (the owner had approved pushing the branch, not a release). The owner asked
  why the draft isn't published; Claude recommended not publishing `.4` and offered either to tag + build `.5`
  and leave it a draft, or to tag, build, check and publish `.5` as a prerelease and delete the `.4` draft.
  **Waiting on the owner's choice.**
- **Code:** all of it on `origin/aurora-backend` (newest code `ceecbed`, then docs; tag the branch's newest
  commit): `git tag v0.90.0-standalone.5 origin/aurora-backend && git push origin v0.90.0-standalone.5`. Since
  the first push: test tools (relative times, `tools/sa-run.sh`, `tools/sa-sweep.sh`, `tools/sa-device-sweep.sh`,
  `SKIES_EXTRA_ARGS` on Android), `highlytheoretical-dsp-shift-wrap.patch` (#26, not confirmed as its cause),
  cheat codes (#5: `Cheats/<disc ID>.ini`, a switch in the in-game menu and both launchers, the Android launcher's
  Cheat file import), the graphics adapter in every log and dual-GPU exports (#32), the READMEs.
- **Parity pass (2026-11-19, after "do all of them except not worth it"):** the Dolphin build's features worth
  bringing over, all on the branch: desktop **Renderer** choice (`[Skies] Renderer` → `DOL_AURORA_BACKEND`, in-game
  menu + launcher, `moderngekko-renderer.patch`; Windows D3D12 / Vulkan / D3D11 and WSL GL ES checked), touch
  controls **opacity / size** (`recompcore-touch-style.patch`), the **Menu / Invincible hotkeys** rebindable
  (`[SkiesHotkeys]`, Button mapping's last rows; xdotool-checked), **custom GPU drivers** on Android (libadrenotools,
  `libskiesvk.so`, `recompcore-aurora-vulkan-dir.patch`, `recompcore-standalone-driver.patch`; Pocket 5 Turnip
  v26 R8 battles at 1.00x, keep prompt and crash safeguard work, test app back on the system driver), and
  **MSAA 2x / 8x** from a CI-built patched Dawn (`standalone-host.yml` since `ceecbed`, `tools/ci-dawn.sh`; falls back to the
  stock package, Off / 4x, if it fails). Left out by the owner: Android 7 / 8, the Windows File menu. **The first
  tag after this builds Dawn again** (branch caches don't reach tags; Linux 18-28 min, Android 13 min; Windows 26 min, macOS 16 min:
  all four built in run 44577309166 after two Windows fixes; Windows checked locally with MSAA 1x-8x; macOS
  needed a GitHub arm64 runner, which twice never came, so a tag's macOS build may fall back to the stock
  Dawn; backlog *Patched Dawn*); check in the release jobs' logs that each found
  its `dawn-<target>` artifact (`DAWN_PACKAGE` set) and, after the draft, that Anti-aliasing offers 2x.
- **What it has** (`release/test-build-notes.md`, appended to the draft's notes by `release.yml`): the `issues`
  branch (#25 Ship battle HUD, #19 DC music level, #18 60 fps texture-change pairing, #22 screen plane, #24 in
  the Dolphin build only), game patch ws35 on all three discs (`release/*.dolpatch` regenerated, CI rebuilds the
  modules from them), Android touch controls + the Touch controls setting (in-game menu and launcher,
  `recompcore-touch-setting.patch`), dead zone / rumble read from the controller profile (the launchers' rows
  did nothing in v0.90.0-standalone.4), the game clock in local time, F1 saves a state on desktop (#19).
- **Checked before the push:** WSL (ws35 Linux modules for US / EU / JP, a 47-start sweep: no errors, every start
  repeatable; HANDOFF-emulator-free *Sweep (2026-11-19)*), the Pocket 5 (a 31-start device sweep, all 1.00x, no
  errors; cheats there: the picker import and 99999999 Gold), Windows (MSVC runner + ws35 module in
  `C:\dev\SkiesStandalone`: ship battle HUD, a battle, 60 fps, the clock), the Pocket 5's test app (ws35 APK:
  re-patch, touch controls and their setting, the launcher rows, Continue / Quit). Not checked: macOS (CI builds
  it), #22 in game (no state reaches Drachma's pose), two controllers / remapping by hand, #24 on a VRR display.
- **To ship it:** push; wait for `validate` to go green (the codegen jobs regenerate the ws35 modules); tag
  `v0.90.0-standalone.5` on that commit and push the tag; `release.yml` makes a draft; check the downloads as for
  `.4` (SHA256SUMS, APK signer, PII scan, one Windows / Linux / Android run); approve `android-sign` (ask the
  owner: their permission for `.4` was for that release only); the owner publishes. Then clear
  `release/test-build-notes.md` for the build after.
- `v0.90.0-standalone.4` is still a draft and has the S1 flaw: delete it, never publish it (the owner's call when).

## Test prerelease of the standalone: v0.90.0-standalone.4 (2026-11-18, branch `aurora-backend`)

- **A DRAFT, not published** (still so on 2026-11-19; superseded by `.5` above): the owner reads the notes and
  publishes (Releases page, Edit -> Publish release).
  It is a prerelease, so "Latest" stays v0.83.0-beta. Built by run 44441854078 from `52bbf15` (the branch has
  moved on since: the #28 time zone fix and docs; a later test build takes them).
- **How it was made:** `release.yml` on `aurora-backend` accepts a `vX.Y.Z-suffix` tag on that branch and
  publishes a draft with the test notes (`STANDALONE=true` in the publish step). Tags `.1`-`.3` were deleted
  (no releases): `.1` Windows had no Dawn DLLs and Android took the host's libzstd; `.3` macOS linked Homebrew's
  zstd (caught by the Homebrew check, now run on the shipped `skies-run`); `.2` cancelled. `.4`'s Android job
  failed once with no output (likely memory at `-j8`; rerun passed; now `-j$(nproc)` and the log's tail).
- **Signing:** `android-sign` waits for the `release` environment's reviewer (the owner). The owner gave
  explicit permission to approve it for this prerelease only; ask again for others.
- **Checked on the downloads:** SHA256SUMS; the APK's signer = `release/android-signer.sha256`,
  `com.skiesofarcadia.recomp` versionName `0.90.0-standalone.4`, `libskies.so` + the three modules; macOS links
  only system libraries; a PII scan of all 11377 files (only Dawn's own `/home/runner/work/dawn` paths). The
  same code's Windows package ran a Dolphin-build state from a Dolphin-era data folder (C:\dev\SkiesCI, 1.00x)
  and the Linux package a fresh US game (DOL patched, module 5461/5461, 1.00x); Android on the Pocket 5's test
  app (installed over the ws34 Dolphin build: Continue, Quit game, Back, D-pad, game in progress, the Language
  restart, Dreamcast music).
- **Players going back:** Android needs an uninstall to return to v0.83 (versionCode = build time); states made
  by the test build don't load in v0.83; the notes say to back up saves.
- **Open by hand:** the desktop launcher's Continue click (my scripts can't take focus while the owner uses the
  PC), two controllers / remapping with a pad.
- **Issue replies drafted, not posted** (#26, #27, #28, #32): in the 2026-11-18 session's handoff; #28 / #32
  point at the test build, so after publishing.

## On dev after v0.82.0-beta (2026-10-22)

- **Camera control on the European and Japanese discs** (code review D1): game patch **ws33**. Only
  `release/skies-widescreen-eu.dolpatch` (output `6a246b64`) and `-jp` (`98a49ed7`) changed, each
  checked with `tools/applydolpatch.py`; the USA patch is the same as 0.82's, so only European and
  Japanese players get the disc update. Checked on WSL (European disc); the Japanese DOL offline.
- **60 fps: no use after free when the second EFB can't be made** (review D6): new
  `patches/recompcore-review-d.patch`, last in `recompcore.series`, for section D's RecompCore fixes.
  Checked on WSL with the test switch `FrameInterpolation.failefb`.
- **Auto-save keeps its earlier saves when a save fails** (review D5): `recompcore-review-d.patch`.
  Checked on WSL (a working save prunes after writing; a read-only folder keeps all three).
- **Android: save import / backup / driver install show the busy screen; Remove waits for the game**
  (review D7, D8): `recompcore-review-d.patch`. Device-checked on the Retroid Pocket 5 (below).
- Review section D (HANDOFF-review) is on `dev` up to D8 (D1, D5, D6, D7, D8).

## On the local branch `review` (pal60 worktree, on `origin/dev` `fec46d6`, not pushed)

The user pushes when ready; before that, read the whole PII sweep and check that every author is the
noreply address. The rest of review section D, all of it but D10 (netplay, not used: not fixed):
- **Game patch ws34** (`0dc57fe`, review D9): the Japanese Continue's card work at the Japanese load
  screen's size (0x274; it wrote one word past 0x270). Only `release/skies-widescreen-jp.dolpatch`
  changed (output `fdd1ce0f`); the USA and European DOLs are byte-identical to ws33, so their players
  aren't asked again. `gamepatch.py` now defines `GAME_<ID>` for the sources. WSL: Japanese Continue
  from files 2 and 3 from a cold boot.
- **D2-D4** (texture-pack paths, damaged Dreamcast driver) and **the Lows D11-D31**, all in
  `recompcore-review-d.patch` (22 files) or the repo's tools / CI / READMEs; each item's notes and
  checks are in HANDOFF-review, and `patches/README.md`'s `review-d` row. D27 (macOS Dock / logout
  quit) was fixed and tested by the Mac session.
- **Android build fix** (`25aa1e9`): D4's file stamp didn't compile with libc++'s `__int128` file
  times (Android, likely macOS).
- **Devices:** the Retroid Pocket 5's `.test` app has `skies-recomp-ws34-2026-10-22-test.apk` (built
  from this branch): D7 backup, D8 Dreamcast Remove with the game running, D11 a picker result after
  the process was killed, D15 automation, Continue at 1.002x all pass (2026-10-22). Its Dreamcast
  folders and Music / Uncensored settings were put back after the Remove test. The Nova keeps the
  Aurora session's build; both release apps are on 0.81.
- Not yet: a Dock > Quit by hand on the Mac (D27); the Japanese disc on a device with ws34.
- **#13 CPUs without FMA3** (`192f0bf`, `recompcore-module-fma.patch`, last in the series): the module's
  own `fma()`, exact (`tools/fma-exact-test.c`); development notes *CPUs without FMA3*. WSL simulation
  0.84 -> 1.57; Windows (v0.82 runtime, relinked ws34 USA DLL in `C:\dev\fmabench`) unchanged on FMA3,
  no-FMA3 path forced plays (`fallback=0`). No codegen change. Not run on a real non-FMA3 CPU; the #13
  reply (asking for the CPU model and resolution) waits for the user.
- Release notes draft: `build/notes-next.md` in the main checkout covers all of the above.

## Released (2026-10-22 UTC): v0.82.0-beta

**v0.82.0-beta is the current release** (prerelease, the user's version number; tag on `8bf2116`, `main`
fast-forwarded to it from `1bd19c7`, release run 39838808411, published 19:59 UTC; `android-sign`
approved by the user): https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/releases/tag/v0.82.0-beta.
Notes: `build/notes-0.82.0-beta.md` in the main checkout (0.81 layout). Carries #12 (both landscapes),
#9 (ws31) and #10's two new shots (ws32); game patch **ws32**, so desktop players may be asked for their
disc once more and Android re-patches by itself.

- Before the tag: validate 39829041151 green on `fb7e138` (ws32) and 39835670457 on `8bf2116` (started by
  hand: the version bump is docs only); version strings bumped (README, release/README, BUILDING, the bug
  template); PII sweep clean; `.github` unchanged since v0.81.0 apart from the bug template's version.
- After: SHA256SUMS match all five downloads; every platform carries the ws32 dolpatches (USA output
  `0886a47b`, Europe `baa96638`, Japan `cf86fb7b`); the APK has 2161 `Sys` assets and is signed with the
  same certificate as before (`e2c00b0b…a92f`).
- Issue replies (#9, #10, #12) and #13 wait for the user.

## Shipped in v0.82.0-beta (was: on dev after v0.81.0-beta)

For the release after v0.81.0-beta (shipped as v0.82.0-beta):

- **#9 Drachma's victory pose squeezed into 4:3**: game patch **ws31** (`bb38213`; development notes
  *Battle screen plane*). `release/*.dolpatch` are ws31 (outputs USA `7ef9451c`, Europe `b559fc7a`,
  Japan `92d83c42`, each checked with `tools/applydolpatch.py`). The patch changes, so desktop players
  are asked for their disc once more and Android re-patches by itself: the notes' *Updating* section
  says so. ws31 only adds code at the end of the MetroTRK area (`.trkcave_late`), so ws30 states load.
- **#10 two more cutscene shots**: game patch **ws32** (development notes *Cutscene shots framed for
  widescreen*, ws32): the opening's horizon shot and the Moon Stone night's walk to the ladder, from
  GLEclipseGaming's two comments. `release/*.dolpatch` are ws32 now (outputs USA `0886a47b`, Europe
  `baa96638`, Japan `cf86fb7b`, each checked with `tools/applydolpatch.py`). The cutscene stubs are
  pinned where ws29-ws31 had them, so ws31 states load and zoom.
  Checked: WSL (static ws32 module) and the Retroid Pocket 5 (`skies-recomp-ws32-2026-10-22-test.apk`,
  now on its `.test` app, USA disc re-patched to ws32; the Nova keeps the Aurora session's build).
- **#12 Android: both landscapes**: `recompcore-android-orientation.patch` (`af2d899`). A Retroid's
  firmware overlay forces landscape, so it can only be seen on a phone (development notes, Android app).
- Checked: WSL (static modules, ws30 against ws31), Retroid Pocket Nova and Pocket 5 (local test APK
  `skies-recomp-ws31-2026-10-22-test.apk`; both `.test` apps hold it now, their USA discs re-patched to
  ws31, the Pocket 5's European disc still ws29 until it's started). Not run: Windows, Linux, macOS (the
  change is game code, the same on every platform). Validate 39809242068 on `72bf7bf`.
- Replies to #9 and #12 wait for the release, as before.

## Released (2026-10-22 UTC): v0.81.0-beta

**v0.81.0-beta is the current release** (prerelease, the user's version number; tag on `1bd19c7`,
`main` fast-forwarded to it from `616d635`, release run 39715279768, published 03:34 UTC):
https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/releases/tag/v0.81.0-beta. Notes:
`build/notes-0.81.0-beta.md` (local), in the layout the 0.80 notes were given on GitHub after their
release (one line per paragraph, an `[!IMPORTANT]` box for the disc, sub-bullets per item, `---` before
the footer, reporters linked to their GitHub profiles); the published 0.80 body has doubled links
(`[[#8](…)](…)`), not copied. What it carries over 0.80.0: *Shipped in v0.81.0-beta* below (graphics
options, the 3x / 4x freeze, #7 and ship battles' specials, #3 European disc at 60 Hz, #10 cutscene
shots, #11 tutorial grid). Game patch **ws30**: desktop players may be asked for their disc once more;
Android re-patches by itself.

- Before the tag: validate 39709570103 green on `431d2fb` (the last code commit) and 39713536928 on
  `1bd19c7` (started by hand: the version bump is docs only); version strings (README, release/README,
  BUILDING, the bug template) bumped first; PII sweep of the tree clean (only the `/home/someone` test
  placeholders). `android-sign` approved by Claude after every other job was green; `.github` unchanged
  since v0.80.0 apart from the bug template's version.
- After: SHA256SUMS match all five downloads; the APK has 2161 `Sys` assets and the ws30 dolpatch
  (USA output `c615035e`), signed with the same certificate as before (`e2c00b0b…a92f`). Release app
  updated with `adb install -r` on the Retroid Nova (0.80.0) and the Pocket 5 (0.9.1): both re-patched
  their USA disc to `c615035e` on the launcher's first start, the Pocket 5 still offers its auto-save.
- Issues (the user's go-ahead): #3, #7 and #11 closed with replies; #10 answered (the opening's shots)
  and left open for more shots. AppImage catalog PR #10524 is merged, so no retest is needed.
- New open issues: **#9** "Drachma's winning animation breaks aspect ratio" (likely another
  full-screen picture or 2D drawn full width, as #11 was), **#12** Android: both landscape
  orientations (both fixed on dev since: the section above). Still open: #5 (cheats), #8 (DSF rips), #10.

## Shipped in v0.81.0-beta (on dev after v0.80.0-beta, 2026-10-21)

- **Graphics options** (`ce9b6df`, validate 39626291735 green): Texture filtering, Anisotropic
  filtering, Scaling (Reddit request; development notes *Texture filtering, anisotropic filtering,
  scaling*). Checked on Windows (test folder `C:\dev\SkiesGfx`) and the Retroid Pocket 5 test app.
- **Battle freeze at 3x / 4x fixed and #7 done** (the #7 session, branch `smove`, on `dev`; validate 39633691151 on `c18ddc4` green, all 12 codegen jobs: `e106420` the
  guest timebase under overclock, `b84913f` docs, `c18ddc4` **game patch ws27**: spells and special
  attacks at normal speed). ws27 changes the game patch, so the next release asks desktop players for
  their disc once more (Android re-patches by itself); the draft notes' *Updating from 0.80* says so.
  States made with earlier builds load and battle under ws27 (checked by that session).
  `release/*.dolpatch` are ws27 already (`c18ddc4`; USA output `bd2d267f…`); release.yml pins only
  the original DOLs, which don't change.
- **Ship battles' spells and specials (game patch ws28, branch `smove`, 2026-10-21):** the same
  normal speed in ship battles (magic, crew specials, enemy special attacks, the S-Cannon), and frame
  interpolation stays on for spells and specials at speed (new `recompcore-battle-specials.patch`).
  `release/*.dolpatch` are ws28 (USA output `7af78727…`); the *Updating from 0.80* note holds as it is
  (the patch changes either way). Windows-checked (development notes *Ship battles' spells and special
  attacks*), on macOS (the Mac session) and on the Retroid Pocket 5 (test app, USA disc now imported
  in it beside the Japanese one); Linux not run.
- **European disc at 60 Hz (#3) and cutscene shots (#10)**, game patch ws29 + `recompcore-pal60.patch`
  (branches `cutscene` and `pal60`, HANDOFF-pal60), and **#11** (game patch ws30, development notes
  *Ship battle tutorial grid*).
- **AppImage catalog** (#10524): v0.80.0-beta passed and the PR was merged. Update information
  (zsync) is in the backlog.
- **Shared Windows tree:** `C:\dev\SkiesRomhack` is ws28 now (the #7 session configured it); re-sync
  `release\` and reconfigure before a build from another branch.

## Earlier release (2026-10-21 UTC): v0.80.0-beta

**v0.80.0-beta was the current release** (prerelease, the user's version number: "a big release,
following releases most likely incremental"; tag on `616d635`, `main` fast-forwarded to it, release run
39619750781, published 15:13 UTC):
https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/releases/tag/v0.80.0-beta. Notes:
`build/notes-0.80.0-beta.md` (local), put on the release by `tools/release.sh`. What it carries over
0.60.0: the Japanese disc, Uncensored (with Gilder's victory pose and Vigoro), the Settings Dreamcast
tab, the Dreamcast music's reverb (issue #8; the notes thank aro-1790, as the user asked), save states
per version, the European card-save import fix, portable mode (#6), Linux on glibc 2.35+.

- Before the tag: validate 39615788682 green on `616d635` (started by hand: the version bump was
  docs only); the version strings (README, release/README, BUILDING, the bug template) bumped first;
  PII sweep of the tree clean. `android-sign` approved by Claude after checking the run (tag at
  `616d635`, every other job green, the workflow diff since v0.60.0 only the Japanese disc).
- After: SHA256SUMS match all five downloads; the APK carries the 73-file Uncensored manifest per game,
  2161 `Sys` assets and three modules, signed with the same certificate as v0.60.0's
  (`e2c00b0b…a92f`), so it installs over it. On the Retroid Nova (the user's release app at
  0.51.0-beta, 2026-10-21): `adb install -r` of the published APK succeeded, the app keeps the imported
  game and the save state (Continue), and the Dreamcast tab's Uncensored line says it needs Eternal
  Arcadia, which it only says with the manifest loaded: `Sys` was extracted again on the update.
- Issues answered after the release (the user's go-ahead): #4 (Japanese disc) and #6 (portable)
  closed, #8 answered and left open (DSF rips undecided). #7 (super attacks at battle speed): fixed on
  `dev` 2026-10-21 (game patch ws27, `c18ddc4`: spells and special attacks at normal speed; with it the 3x / 4x
  battle freeze, `e106420`), reply posted on #7, issue left open until the release; #3 and #5 open.
- `/retest` commented on AppImage/appimage.github.io#10524 (2026-10-21, the user's go-ahead; the
  22.04 build and the new AppImage name are in this release): watch its result.

## After v0.60.0-beta (2026-10-20)

- **On `origin/dev`:** `4bd2c05`, credits for cleartonic (the Hold B idea), Maeson (the rebalance
  romhack support was made for) and Shoopkid (the HD texture pack the import was tested with) in
  README, release/README and release/CREDITS.md (docs only: no CI run).
- **Linux for older distributions (2026-10-20):** the AppImage catalog's bot (probonopd's
  discover workflow) opened AppImage/appimage.github.io#10524 for v0.60.0-beta; its test (Ubuntu 22.04)
  failed on glibc 2.38 and named the `-linux-` in the file name. validate's `linux` job now builds in
  an `ubuntu:22.04` container with GCC 12 (`recompcore-wayland-old-headers.patch`, `std::ranges::find`
  for GCC 12 in `moderngekko-local.patch`), the AppImage is `SkiesOfArcadiaLegends-VERSION-x86_64.AppImage`.
  Checked locally in podman: the 22.04 build's AppImage needs glibc 2.34 / `GLIBCXX_3.4.30` at most;
  on a stock 22.04 with Xvfb and no network the launcher shows its home screen, and the Japanese disc
  imports and boots to the title. After the next release: comment `/retest` on #10524.
- **Branch `japan`: pushed to `dev` `1b33bac`** (validate 39479175431 green, all four Japanese codegen jobs; worktree `~/projects/skies-romhack`, rebased on `4598e1d`): the Japanese
  disc (GEAJ8P, `f55f594`, docs `9c00386`) and a fix for every release since 0.10.0-beta: Import a
  save put European card saves in `GC/EUR`, which the European game (run as NTSC-U) never reads
  (`3f0bc95`). HANDOFF-japan. `main-jp.dol` is in the secrets repo (`83fe499`, 2026-10-20); every package
  carries three modules. Checked on WSL, Windows, macOS and both Retroids (no Japanese Android
  profile needed); then save states per version (`dd9c0f7` after the rebase onto `3f4c4ec`).
- Draft notes for the next release: `~/projects/SkiesOfArcadiaLegends-Recomp/build/notes-next.md`
  (rewritten 2026-10-20 for the release after 0.60).
- **Uncensored merged into `dev` (`f07f81e`, 2026-10-21; validate 39606694304):** the Uncensored
  setting (Gilder's victory pose and Vigoro included) and the Settings, Dreamcast tab (the Dreamcast
  disc import, Music and Intro music moved from Sound). The user wants it in the next release.
  Checked on WSL, Windows, macOS and the Retroid Pocket 5 (HANDOFF-uncensor). Before the tag: the CI
  packages, and the release-signed Android update over v0.60.0 (`Sys` must be extracted again:
  `f655178`). The draft notes cover it.
- **Dreamcast music reverb (issue #8) on `dev` `e7cafe4`** (validate 39612368720): the release notes
  must thank the reporter, aro-1790 (the user's request, 2026-10-21); the draft notes do.

## Released (2026-10-20 UTC): v0.60.0-beta

**v0.60.0-beta is the current release** (prerelease, the user's version number; tag on `0eb4012`,
`main` fast-forwarded to it, release run 39382371726, published 07:10 UTC):
https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/releases/tag/v0.60.0-beta. Notes:
`build/notes-0.60.0-beta.md` (local; same layout as 0.51), put on the release by `tools/release.sh`
(then edited once: the macOS file name needs the `v`). What it carries over 0.51.0: field speed
(below; game patch ws26), the macOS download (next sections), HD texture archives inside a pack and
Android's multi-select, and the in-game menu's dead-controls fix (`recompcore-menu-close`).

- The user gave full approval for the whole way through release (2026-10-20 ~00:40 local), version
  0.60.0-beta, README and notes in the earlier layout. `android-sign` approved by Claude on that
  approval after checking the run (release.yml on the tag at `0eb4012`, every other job green, only
  `android-sign` waiting) and the workflow diff since 0.51 (macOS packaging, codegen matrix).
- Before the tag: validate 39380369446 green on `0eb4012`; PII sweep of the tree clean (only the
  existing `/home/someone` test placeholders); the macOS zip of `1e7e586` checked on the Mac by the
  Mac session (below), the Windows and Linux CI packages here.
- Verified after publishing: SHA256SUMS OK; APK signer `e2c00b0b...` (the pinned one), versionCode
  420892, versionName 0.60.0-beta, no testOnly / debuggable; both games' modules and both
  `.dolpatch` files (outputs `c4152e68` / `c3bb09fe`, ws26) in the zip, the tar.gz, the AppImage,
  the macOS app and the APK; the packages' README says v0.60; 666 64-byte samples of the USA and
  European original DOLs: 0 hits in 14069 unpacked files.
- Not checked: the Retroid's own release app (the user's; only the debug test app was used), the
  release APK on a device, the AppImage on Bazzite / Fedora.

## On dev after v0.60.0-beta (2026-10-20): portable mode fixes (issue #6), unreleased

[Issue #6](https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/issues/6) (Windows): "with
portable.txt, installing the game still puts ~1.5 GB in AppData". Not reproduced on v0.60.0; the
launcher changes that came of it are on `dev` as `3f4c4ec` (pushed after a PII sweep of the tree and
history: no new hits; validate run 39474645790 green: codegen for all 8 targets, Windows, Linux, macOS, Android). Details and tests: development-notes *Data folder*
(the *Portable mode, issue #6* item); draft release-notes entry in `build/notes-next.md` (local).

- The reply on the issue is **not posted** (draft: check Settings → Disc → Data folder for
  *Portable*, file name extensions, the file beside `Skies of Arcadia Legends.exe` not in the zip's
  top folder, data left from before, which version; and that the next release handles the first
  three by itself).
- Branch `japan` (`~/projects/skies-romhack`) also rewrites `patches/moderngekko-local.patch`:
  regenerate it when it rebases onto `dev` (fresh worktree, local patch only; the macOS patch applies
  after it, and its context includes `user_directory.hpp`'s header comment).
- The main checkout's `lib/ModernGekko` working copy is **behind the committed patches** (found
  2026-10-20 with `tools/check-patches.sh`: the macOS hunks, field speed in the launcher and
  `recompcore-field-speed`, DolRecomp's `fp_fixups.cpp`, ...). CI and releases build from `patches/`,
  so only local builds from the main checkout are affected; re-apply before building there.

## Field speed, game patch ws26 (2026-10-20): shipped in v0.60.0-beta

User request: speed up cutscenes and traversal like the battle speed; then (same night) full approval
to release it as **v0.60.0-beta** with the README and release notes in the earlier releases' layout.
Built in the worktree `~/projects/skies-romhack` (branch `speed`, off `origin/dev` 87ba4f3), pushed to
`dev`. **Field speed** (Normal / 1.5x / 2x / 3x) in the in-game menu, both launchers and `[Skies]
FieldSpeed` (percent); hold Z and press X outside battle cycles it (a Z tap there is the game's). Game
patch **ws26** (`qol.c`: `QOL_SPEED_FIELD`, speeds in quarters, per-frame retrace budget), so CI
regenerates every module; both release `.dolpatch` files regenerated. Notes: development-notes *QOL*
(Field speed), `patches/game/README.md` (ws26), `patches/README.md` (`recompcore-field-speed.patch`),
decomp `docs/qol_cheats.md` *Field speed*. Release notes: `~/projects/skies-romhack/build/notes-0.60.0-beta.md`.

- Windows (`C:\dev\SkiesRomhack`, synced from the worktree; release build, ws26 module
  `build\modules-llvm-pgo-ws26`; `RUNNER=lib\ModernGekko\build-release\skies-run.exe
  tools/qol-test-win.sh ... field|speed`): 1.5x / 2x exact at 1.00x (world map, ship), 3x ~2.8x;
  battle 2x / 3x / 4x unchanged; Z tap unchanged, Z+X cycles; the menu row by eye.
- Retroid Pocket 5, the debug test app only (`BRAND=1 TEST_ID=1 NAME=ws26 DOL_EU=/nonexistent
  tools/android-ws-build.sh`, USA module only; the ws26 DOL pushed over its ws25 import; started by
  tapping Start Game, the branded app doesn't take the dev deep link; frontend-only rebuilds with
  `JNILIBS=` around the module): 2x settles at 1.5x (ship) / 1.25x (world map, cutscene) at 1.00x,
  retries back off; the launcher's Gameplay row by eye. The test app was left on the last of those
  (`skies-recomp-ws26g-2026-10-20-test.apk`, USA module only), with `[Skies] Encounters = 0` and
  `FieldSpeed` set (`Config/Dolphin.ini.before-fieldspeed` is its earlier file).
- The CI package of `1e7e586` checked: Windows (USA and European, `C:\dev\Skies060`), macOS on the
  Mac by the Mac session (zip, ad hoc signature, ws25 import asks for the disc and re-imports to
  `c4152e68`, Field speed 2x at 1.00x, Z+X to 3x, save state round trip), Linux on WSL (European:
  WSL can't hold even 1x on the world map, so it stepped to normal, as it should).
- Linux release tree compiles (WSL). macOS / Android release builds: CI.

## Shipped in v0.60.0-beta (on dev after v0.51.0-beta, 2026-10-19): macOS, HD texture archives, codegen in parallel

For the next release's notes: macOS (below), HD texture packs whose archives were put into one
folder / `.zip` / `.7z` now import, and Android picks several archives at once (`127b9a1`,
HANDOFF-hdtextures *2026-10-19*), and CI's codegen runs in parallel (next section; nothing for
players).

- **macOS joins the packages** (HANDOFF-macos): `6d54f6f` (the port, its patches and the Sys /
  Bluetooth pad / keyboard fixes; rebased onto dev, `check-patches` exact) and `04bc86d` (CI). The
  codegen job also generates `codegen/macos{,-eu}` (in the encrypted artifact; the cache key changed,
  so the first run regenerates everything), validate.yml's `macos` job builds
  `SkiesOfArcadiaLegends-<version>-macos.zip` on `macos-15`, and release.yml downloads it, unpacks it
  in *Refuse anything game-shaped* (both `.dylib` modules required by name) and names macOS in the
  notes. The zip is packed without extended attributes (`ditto --norsrc --noextattr --noqtn`). First
  run: 39341292040.
- Done for v0.60.0-beta: the macOS job green, the zip checked on the Mac (import, start, a state;
  by the Mac session on the `1e7e586` package), and the README's download table no longer says
  "from the release after v0.51.0-beta".
- The app is signed ad hoc, not notarized: players allow it once (README). Developer ID signing is in
  the backlog (*macOS release*).

## CI since v0.51.0-beta: codegen per target and region (2026-10-19)

- With macOS (above), codegen was 8 DolRecomp runs in one job, one after another; each takes ~12-15 min on the 4-core runner (4 min
  locally), so a cache miss held every build up for 1.5-2 hours (earlier misses: 52, 73, 90, 90 min).
  `04bc86d`'s run 39341292040 was such a miss (codegen 105 min): it changed `tools/ci-codegen.sh`, a
  cache input. Its `macos` job failed (macos-15's Xcode 16.4 libc++ has no `std::jthread`); `a8d0007`
  selects Xcode 26, and run 39354677233 was all green (codegen cached, 1 min). The zips of `127b9a1`
  and `b62186d` didn't start on the Mac (Homebrew's zstd etc. from the runner, linked by path);
  `87ba4f3` builds the bundled ones and fails the package on such a link (HANDOFF-macos).
- Now: `codegen` is a matrix, one job per target and region
  (8 at once, `fail-fast: false`). The targets' settings moved from the script to
  `tools/codegen-targets.txt` (NAME PROFILE CPU TRIPLE ARGS); each job's cache key has its target's
  line (spacing evened out) and its region's DOL patch only, so a new or changed target, or one
  region's patch, regenerates only those. Each job clones the secrets but keeps only its DOL and
  profile. Artifacts: `run-codegen-NAME` per run (the build jobs take `run-codegen-TARGET*`), and
  `codegen-NAME-KEY` kept 30 days. The build jobs still wait for all 8.
- On dev as `b62186d`. Its run 39357356589 regenerated everything (new keys) and was all green:
  codegen 02:09-02:28 UTC, 18.5 min for all 8 (Generate code 7 min windows-eu to 17 min android-us;
  the USA ones are slower, with PGO), the whole run 41 min (the run before: 105 min of codegen, 2 h
  14 min in all). 8 caches of 250-265 MB on `dev` and the 8 keyed artifacts (30 days).
- The `ci` environment takes only `dev` and tags, so a workflow change can't be tried on a side
  branch (a dispatch on branch `ci-codegen` was refused).
- Considered and not done (the user chose to wait): codegen on a self-hosted runner on the dev PC,
  or uploading locally made codegen for CI to fetch. The repo is public, so GitHub-hosted minutes
  (macOS too) cost nothing.

## Earlier release (2026-10-19 UTC): v0.51.0-beta

**v0.51.0-beta was the current release** (prerelease, the user's version number; tag on `992ae4f`,
`main` fast-forwarded to it, run 39193654173, published 03:39 UTC):
https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/releases/tag/v0.51.0-beta. Notes:
`build/notes-0.51.0-beta.md` (local; same layout as 0.10 / 0.50), put on the release by
`tools/release.sh`. What it carries over 0.50.0: *Shipped in v0.51.0-beta* below (Linux libraries +
AppImage, Language tab, Romhacks + Hold B with game patch ws25, Dreamcast streamed songs, the HD
textures fix). The version strings were bumped before the tag this time (`992ae4f`).

- Before the tag, the PII sweep found `7f0e385` (the AppImage commit, made in the Mac clone) authored
  under a real name and a `.local` host, already on public `origin/dev`. With the user's OK, `dev`
  was rebased with only that author changed (trees identical) and force-pushed (2026-10-18); the
  commits from it up got new hashes (it is now `4c9dcdb`). The Mac clone must commit as the noreply
  identity. Check every new commit's identity before a push.
- `android-sign` approved by Claude on the user's delegation for this release only, after checking
  the run (tag, `992ae4f`, every other job green, only `android-sign` waiting) and the workflow diff
  since 0.50 (AppImage only).
- Verified after publishing: SHA256SUMS OK; APK signer `e2c00b0b...` (the pinned one), versionCode
  419244, versionName 0.51.0-beta, no testOnly / debuggable; both games' modules and both
  `.dolpatch` files in the zip, the tar.gz, the AppImage and the APK; the packages' README says v0.51;
  666 64-byte samples of the USA and European original DOLs: 0 hits in 11416 unpacked files.
- Not checked before release (the user chose to release): the HD textures fix on Windows, Android and
  in game; the AppImage / tar.gz on Bazzite or Fedora.

## Earlier release (2026-10-18): v0.50.0-beta

**v0.50.0-beta** (prerelease, the user's version number; tag on `db0f23a`, run
39104413365, published 10:49 UTC):
https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/releases/tag/v0.50.0-beta. Notes are in
`build/notes-0.50.0-beta.md` (local). The run published the generic fallback body; it was replaced
with the notes file afterwards, so pass the notes file to `tools/release.sh` next time.

What it carries over 0.10.0: everything listed under *Shipped in v0.50.0-beta* below (Match screen,
HUD placement, HD textures, data folder, game patch ws23 + ws24, Windows fullscreen / DPI,
controllers, the missing-module message). Builds took ~26 min; `android-sign` waited for the
`release` approval until 10:48.

**Version strings lag the tag:** `README.md`, `release/README.md` (shipped in every package),
`BUILDING.md`'s examples and the bug template still said v0.10 at the tag. They were fixed after the
release (`dc5641e`, `dev` and `main`), so the v0.50 packages' own README says "v0.10". Before the next
tag, bump those four files first.

**macOS (2026-10-18, not in this repo yet):** a separate session on the user's Apple Silicon Mac
(Remote Control) builds the port from its own clone at `dc5641e`: Metal, Cubeb, DolRecomp LLVM to
`arm64-apple-macosx`, `gGEAE8P_recomp.dylib`. The USA disc boots there with `fallback=0` at about full
speed without PGO. Its work and notes live in that clone until it's merged; known gaps from this side:
`recompcore-win32-exit` / `-win32-fullscreen` have no macOS counterpart, `user_directory.cpp` falls back
to the XDG folder on macOS, and the default keyboard layout has no macOS key names.

## Earlier release (2026-10-17): v0.10.0-beta

**v0.10.0-beta** (prerelease, `61ac70e`, run 39070491053, published 22:29 UTC):
https://github.com/ogdanimal/SkiesOfArcadiaLegends-Recomp/releases/tag/v0.10.0-beta. Notes are in
`build/notes-0.10.0-beta.md` (local; `release.sh` puts them on the release).

What it carries over 0.9.1:
- **European disc** (`GEAP8P`; both games' modules in every package, one disc installed at a time) and
  **Dreamcast music** (optional, from the player's Dreamcast disc, GDI / CHD): the DC-music / EU
  session, `docs/handoffs/HANDOFF-dcmusic-eu.md`. The USA game patch moved from ws20 to **ws22**.
- **Keyboard + remapping** (launcher Settings → Controls, in-game Button mapping; controller 1 follows
  the pad in use; the launcher no longer needs a controller): `docs/handoffs/HANDOFF-input.md`.
- **Android Back up saves** (`b527364`) and **codegen reuse in CI** (`177be84`, below).
- **A DolRecomp fix** (`patches/dolrecomp-halfword-byterev.patch`): the LLVM path byte-swapped `lhbrx` /
  `sthbrx` as 32-bit, so halfword stores wrote 0 (broke every European text lookup; in 0.9.1's USA
  modules it zeroed two header halfwords in Ninja's PVR texture loader, no symptom seen).
- **Desktop update message** (`61ac70e`): Windows / Linux patch the imported DOL in place, so a 0.9
  import can't be repatched to ws22 by itself. The launcher now says the update needs the disc once
  more, and the runner shows a message box instead of a silent failure. Select Disc with the same
  image refreshes the import; saves, states and settings are kept. Android keeps `main.dol.orig` and
  repatches by itself.

Checks before the tag (2026-10-17): the Retroid at 60 fps on ws22; a USA regression pass from 0.9.1
(the release app's auto-save loaded through Continue after the update repatched ws20 to ws22, battle
at 59.9, Z battle speed); European checks on WSL (save point + autoload, state round trip, a ship
battle at 1.00x); Windows keyboard re-run on the release code; the desktop upgrade path (launcher text
on Linux, runner box on Windows); Back up saves round trip on the Retroid (11/11 files identical).
Not measured: European speed on the Retroid (its module has no PGO; the device dropped off adb).

The user approved the `release` environment themselves (from their phone). Every published file was
checked: checksums; the APK is signed with the same key as 0.9.1 (`e2c00b0b...`), versionCode 417449
(> 0.9.1's 417012, so it installs over it), no `testOnly`; `gGEAE8P` + `gGEAP8P` modules and both
`.dolpatch` files in the APK, the Windows zip and the Linux tar; no disc image / DOL / GCI / save; 289
sampled 64-byte runs of the USA and European DOLs matched nothing in the 8701 unpacked files.

## Earlier releases (2026-10-17): v0.9.0-beta, then v0.9.1-beta

v0.9.1-beta: `4eebf7f`, run 39035626182, notes `build/notes-0.9.1-beta.md`.

How it went:
- **v0.9.0-beta, first try** (run 39004174568, tag on `3bd58db`): every build passed, then `android-sign`
  failed: the runner's newest build-tools (37.0.0) print `V3.0 Signer: certificate DN:` where older ones
  printed `Signer #1 certificate DN:`, so `tools/sign-apk.sh` counted no signer. Fixed in `a311b1a`
  (matches the text after the label; tested with 36.0.0 and 37.0.0). Nothing was published; the tag was
  deleted and made again on `a311b1a` (run 39027600679, published 11:36 UTC).
- **A player couldn't install the 0.9.0 APK** ("App not installed" after Play Protect passed, Snapdragon
  8 Elite Gen 5): it was `android:testOnly`, because `-Pandroid.injected.build.abi` (how the build stays
  arm64-only) is an Android Studio property and AGP marks such builds test-only; only `adb install -t`
  takes them, which is why the Retroid never showed it. `838f4c0`: `-Pandroid.injected.testOnly=false`,
  and `sign-apk.sh` refuses a test-only APK.
- **No Z on Android controllers** (found writing the controls table): the default profile's Z is SDL's
  `Shoulder R`, not an Android name; the Retroid only worked because its Z was mapped to L1 by hand. A
  fresh install also lost the face buttons. `4eebf7f` (HANDOFF-android *2026-10-17*).
- **v0.9.1-beta** from `4eebf7f` (published 14:32 UTC) carries both Android fixes; Windows and Linux are
  unchanged. The 0.9.0 APK was deleted from that release, whose notes now point Android players to 0.9.1.
- Signing: the user approves the `release` environment, or delegates it for one release; before
  approving check that the run is `release.yml` on the tag at the expected SHA, that only
  `android-sign` waits and that every other job passed.
- Every published file was checked: checksums, the APK's signer is the pinned key, no `testOnly`, no
  disc image / DOL / REL / GCI, and 3000 sampled 32-byte runs of the DOL only matched alphabet and
  counting tables that the MS runtime DLLs and the fonts hold too.
- The Retroid runs the release 0.9.1 APK with the user's data (backups in
  `C:\Users\Public\claude\retroid-backup-20261017`). Restoring with plain `adb pull` / `adb push`
  resets file times and Continue then picks a stale save: use `adb pull -a` / `adb push -a`.
- Players found the `dev` builds in the Actions artifacts (the repo is public); the Android one is
  debug-signed, so it can't update to or from a release install without an uninstall.

Since 0.9.1, before 0.10 (all in 0.10.0-beta):
- `177be84`: a release reuses its commit's codegen. Each cache key's encrypted codegen is also kept as an
  artifact named by the key for 30 days (once per key), and a cache miss downloads it (it must decrypt
  with `SOAL_ARTIFACT_KEY`) instead of generating; tags no longer pay ~55 min of codegen. Verified by
  run 39043183100 (dev cache deleted: codegen job 1.5 min, the reuse step 25 s). A tag must be on a
  commit validated within 30 days, or it generates again. `177be84` also carries the DC-music
  session's `lib/HighlyTheoretical` + `lib/libchdr` submodules (staged in the shared checkout and swept
  into that commit; the user approved keeping them).
- `b527364`: Android **Back up saves** (Settings → Saves, one `.zip` through the system picker) and
  Import a save takes that `.zip`; README and release README got the default controller table.
- `2436886`: the European disc in CI (`main-eu.dol`, SHA-256 `d0e9fc91...`, in the secrets repo):
  `REGIONS: us eu`, both modules in every package; the publish check knows both games' DOL hashes and
  requires both modules. No European PGO profiles yet.

## Shipped in v0.51.0-beta

Released 2026-10-19 UTC as v0.51.0-beta (tag `992ae4f`, validate 39191738208, release 39193654173).
Hashes here are the ones after the author rewrite (*Released* at the top); the earlier validate runs
(39175810228, 39178782588, 39187359736, 39189129132) ran on the same trees under the old hashes.
- **Linux on other distributions** (`4c9dcdb`, docs `ed60d09`; *Linux on other distributions* below):
  the launcher didn't start on Bazzite (the build machine's `libbz2.so.1.0`); Dolphin's own bzip2,
  zstd, lzma, zlib and lz4 are linked in now, and an AppImage ships beside the tar.gz. glibc 2.38.
- **Language** (`cd294e4`..`5e36c00`): a Language tab in the in-game menu, the launcher and Android
  Settings; A twice in the menu restarts the game in the new language (European disc).
- **Romhacks** (`5fa0082`..`0b01896`, HANDOFF-romhacks): a romhack that changes only the game's data
  plays on the release's module (Maeson's rebalance, romhacking.net 2859); one that changes code is
  refused at import with a message; **Hold B** (Settings → Gameplay) for no random battles while B is
  held; a romhack's save states in a folder of their own; "[GEAE8P, modified]" under Start Game.
  **Game patch ws25** (USA output `31e43962`, European `54adb1a4`): the release patches changed, so
  CI must regenerate every module (the patches carry the new keys; `tools/ci-codegen.sh` needs no
  change) and players' imports get repatched on update as for 0.10.0. The European Android module is
  still without a profile.
- Release-note wording: "Romhacks: play a romhack that changes the game's data, such as Maeson's
  rebalance: patch your disc image with it and pick that image. Hold B (Settings → Gameplay) stops
  random battles while you hold B. A romhack's save states are kept apart from the original game's."
- **Dreamcast streamed songs** (`d2e8430`..`49526ab`, development notes *Dreamcast music*,
  HANDOFF-dcmusic-eu): with the Dreamcast music on, the intro's song (`m01`, a different cut, disc 1)
  and a story scene's (`m03`, another mix, disc 2) play the Dreamcast disc's recordings, converted
  once into the GameCube streams' format (`recompcore-dcmusic-streams.patch`); **Intro music**
  (Dreamcast / GameCube) under the import in the launcher and on Android. The title / staff roll and
  ending songs are the same recordings on both, so they stay. No game patch or codegen change.
  Checked on WSL, Windows and the Retroid (test app). Music imported with 0.10 / 0.50 has no streamed
  songs: the player imports the disc again (the Sound tab says so). Release-note wording: "Dreamcast
  music: the intro and one story scene now play the Dreamcast recordings too (import your Dreamcast
  disc again to get them). Intro music (Settings → Sound) picks the intro's song: the Dreamcast cut
  doesn't line up with this intro's scenes."
- **HD textures fix** (`6ddc770`, HANDOFF-hdtextures 2026-10-18): a player's "texture pack is
  damaged" with the HD Texture Pack 4x Upscaled DDS v1 (six archives, no `GEA` folder). Packs
  without a `GEA` folder now import, and each import adds to what's imported (Remove clears all).
  Linux CLI only so far; Windows / Android / in game not checked. Workaround for v0.50.0 players:
  unpack all six into a folder named `GEA`, then Import a folder (desktop) or zip that folder and
  import the .zip. Release-note wording: "Fixed: texture packs without a GEA folder (such as the HD
  Texture Pack 4x Upscaled) were refused. Each import now adds to the textures already imported, so
  a pack in several archives can be imported one archive at a time."

## Shipped in v0.50.0-beta

**Released 2026-10-18** (the user's number and go-ahead: full approval to release, including signing
and device checks; *Released* at the top). Everything below went in; on 2026-10-18 the
`hud`, `datadir` and `hdtex` branches were merged in that order (rebased, patches regenerated,
`tools/check-patches.sh` green, Linux release builds and the CLI import / move tests passing).
- `b9f0157` Windows: the Fullscreen setting works at start (it needed Alt+Enter), no white border in
  fullscreen, sharp on high-DPI (4K at 150%) screens. Issue #2 / a Reddit report (HANDOFF-desktop
  *Status 2026-10-17, night*).
- `0e3a0cf` Controllers: the launcher finds the Steam Controller the game uses (it showed
  "#SettingsController_SteamController (not connected)" on SteamOS, issue #1), a controller moves
  through the launcher's home menu, and a profile with no controller buttons gets the default layout
  (HANDOFF-input *Steam Controller*). Release-note wording: the controller works in the launcher's
  menu; Steam Controller names; fullscreen fixes.
- `b1493b4` Game patch **ws23**: Continue from a memory card save crashed the first battle ("Invalid
  read from 0x00000004", black screen; ws20-ws22, so 0.9.0 to 0.10.0, both games, every platform),
  and save states made after such a Continue carried it. Checked on the Retroid in both games; desktop
  not run yet (HANDOFF-desktop). Release patches ws23 (USA output `018a9ffb`, European `8b556a56`);
  players' imports get repatched on update as for 0.10.0. Release-note wording: "Fixed: the first
  battle after Continue from a memory card save could crash (black screen)". Workaround for 0.10.0
  players until then: Continue from a save state, or start the game and load from the title menu.
  Draft notes for these: `build/notes-next.md` (local).
- **HD textures** (branch `hdtex`, merged 2026-10-18; the user lifted the hold): import a texture pack the player downloaded (.7z / .zip / folder) in Settings,
  Graphics, all three platforms; switch in game. Checked on Linux, the Retroid and Windows
  (HANDOFF-hdtextures). It was held for the world map's flight meter / compass "stretch", which
  turned out to be a Picture change made while the world map's menu was open (development-notes
  *Known issues*, left as is by the user). Release-note wording: "HD textures: import a texture pack you
  downloaded (Settings → Graphics); none is included. On Android take a pack's PNG download."
- **Match screen** (ultrawide; branch `aspect` merged into `dev` 2026-10-17 night): Picture gets a
  third choice that shapes the picture like the window or screen (4:3 to 32:9: 21:9 / 32:9
  ultrawides, 16:10, phones' 20:9), in the launcher, the in-game menu and Android Settings
  (`patches/recompcore-match-screen.patch`, development-notes *Match screen*). Checked on WSL,
  Windows (window resized through every shape) and the Retroid (16:9, and 20:9 via `wm size`); not
  looked at: the launcher's dropdown and the branded Android Settings row (same lists as the menu).
  Known: at 32:9 a few scenes show unbuilt scenery at the edges. Release-note wording: "Picture: Match screen fills any screen
  shape, ultrawide (21:9, 32:9) included; on an ultrawide raise Resolution for a sharp picture."
- **HUD placement** (branch `hud`, merged 2026-10-18): Settings → Graphics → HUD puts a wide picture's HUD at the screen edges
  (default), in a centred 21:9 or 16:9 area, or in the original 4:3 layout (`[Skies] Hud`, the game
  patch's `ws_hud_aspect`, `patches/recompcore-hud.patch`; development-notes *HUD placement*).
  Checked on WSL at 32:9 with a test DOL. The game patch is **ws24** (`patches/game/README.md`; USA
  output `c9da6ee4`, European `16241d84`, both release `.dolpatch` files regenerated 2026-10-18). Release-note wording: "HUD:
  on a wide picture, keep the HUD at the screen edges, in a 21:9 or 16:9 area, or in the original
  layout (Settings → Graphics → HUD)."
- **"Game files missing"** (same merge): a missing `g<ID>_recomp.dll` (partly extracted zip,
  antivirus) now says which file and what to do instead of "The game process exited with code 1";
  the runner exits with 20 for it and for the earlier-release DOL message, and the launcher shows no
  second box (development-notes *A missing game module*). Release-note wording: "A missing game file
  now says which one and how to fix it."
- **Data folder** (branch `datadir`, merged 2026-10-18): Settings → Disc → Data folder moves the imported game, saves and
  settings to any folder or drive (desktop: folder picker; Android 11+: internal storage, SD card or
  another folder, with All files access), Move Back to the Default, portable `portable.txt` beside
  the programs; a moved folder that isn't there is asked about at start. Checked on Linux, Windows
  (C: to D: and back) and the Retroid; SD cards untested (HANDOFF-datadir). Release-note
  wording: "Data folder: keep your game, saves and settings anywhere (Settings → Disc → Data folder),
  or portable beside the program (an empty portable.txt). On Android 11 and later the data can leave
  the app's storage, so it survives an uninstall."

## Linux on other distributions (shipped in v0.51.0-beta)

The v0.50.0-beta launcher didn't start on Bazzite: it linked the build machine's `libbz2.so.1.0`
(Debian's name; Fedora's is `libbz2.so.1`). `4c9dcdb` (written by the macOS session, built, checked
and pushed from Linux): `tools/build-release-linux.sh configure` sets `-DUSE_SYSTEM_LIBS=OFF`
(Dolphin's own bzip2, zstd, lzma, zlib and lz4 linked in; iconv stays glibc's), and
`build-release-linux.sh appimage VERSION` makes `SkiesOfArcadiaLegends-VERSION-linux-x86_64.AppImage`
from the packaged folder (pinned linuxdeploy `1-alpha-20251107-1`, its SHA-256 checked); validate
uploads it beside the tar.gz, `release.yml` unpacks it for the game-data check and publishes it.

Checked: validate run 39175810228 green (every job), and 39178782588 (with Language and Romhacks,
ws25, every module regenerated) too, its Linux build checked the same way (ws25 patches, CI AppImage
imported the USA RVZ and booted). The first one's artifact: the launcher and runner need no
bz2 / zstd / lzma / lz4 from the system; the modules need only libc and libm; glibc 2.38 and
`GLIBCXX_3.4.32` at most (built on ubuntu-24.04). The AppImage carries everything else but glibc,
libstdc++, the graphics drivers and ALSA (the zstd / lzma / lz4 inside are libsystemd's). Locally
(WSL), the AppImage through FUSE with a scratch HOME imported the USA RVZ, showed "Ready", booted the
opening; the release workflow's game-data check passes on both Linux packages. Not checked on Bazzite
or Fedora itself yet. The tar.gz still needs the system's `libbluetooth.so.3` (bluez-libs) and
PulseAudio client library; the AppImage has its own.

## Next

- Held by the user: the **nightly prerelease** (latest green `dev` on a fixed `nightly` tag, Android
  under its own app ID such as `com.skiesofarcadia.recomp.nightly`, no signing approval).
- European Android PGO profile: the European game runs 0.93x (55 fps) on the Retroid against 1.003 for
  the USA one (HANDOFF-android top); train `pgo/android-eu.profdata` on ws23, add it to the secrets
  repo (ask before using the device). Started 2026-10-17 night, paused after the ws23 states and the
  instrumented build (HANDOFF-android *European PGO profile*, Progress).
- The Retroid's app version: check HANDOFF-android before assuming (it ran the 0.9.1 release app with
  the user's data on 2026-10-17; release APKs install over each other, same key). Ask before updating it.
- The Japanese disc (branch `japan`, top of this file): pushed to `dev` 2026-10-20 after the
  0.60-follow-up run; a release still to be cut.
- Unscheduled requests (dual audio, ...): `docs/backlog.md`.

Other sessions on this repo (2026-10-17): DC music + European disc (shares the main checkout; commit
with explicit paths only), keyboard / remapping / input (own worktree, branch `input`), HD
texture packs (own worktree, branch `hdtex`), Match screen (own worktree `~/projects/skies-aspect`,
branch `aspect`, merged) and the data folder (own worktree, branch `datadir`).

Decided by the user (2026-10-11): first release **v0.9.0 beta**, **Windows + Android** (Linux later),
source in a **private repo for now**, Android app ID **`com.skiesofarcadia.recomp`** (like the user's
other ports). Hard rule: **no game files in anything we build or publish** (no disc, no DOL, no
extracted files); the player's own disc supplies them at import. Later: Linux joined for v0.9.0-beta, the repo
went public with that release, and v0.10.0-beta added the European disc.

## Status (2026-10-13): working towards the release

User: "let's work towards a prod release". Game patch ws20 committed (`feca39c`; battle freeze fix +
direct card Continue, Retroid-checked by the user); Windows zip and Linux tarball rebuilt locally
and smoke-tested (packaged runners: Continue -> card file 5 in 2.5 s).

The first CI run (validate, 2026-10-12, run 38308428665) failed in two jobs; codegen (1h49m) and
linux (30m) passed:
- **windows:** checkout died on SPIRV-Cross test files past Windows' 260-character path limit ->
  `git config --system core.longpaths true` before the checkout.
- **android:** `gradle/actions/wrapper-validation` rejected SDL's sample `android-project` wrapper jar
  (sha256 `2c23278a...`, not a released Gradle build; nothing references that project) -> the jar is
  deleted before validation instead of being allow-listed.
- Cost: codegen's encrypted output is now cached (key: DOL patch, DolRecomp pin + patches,
  `gen_module_tables.py`, LLVM apt version, secrets repo HEAD, a hash of the artifact key), and pushes
  to `main` no longer run validate (the tag's release run builds that commit anyway). Caches made on
  `dev` aren't visible to tag runs (GitHub scopes caches to the branch and the default branch), so a
  release still ran codegen once (until `177be84`: tags now reuse the validated codegen artifact).
- **Pushes don't start workflows on this repo** (the 10-12 and 10-13 pushes are recorded as
  PushEvents, no runs; Hybrid Heaven, public, runs on every push). validate is started by hand
  (`gh workflow run validate.yml --ref dev`); `release.yml` now also takes `workflow_dispatch` on the
  tag (the guard refuses any ref that isn't a tag), and `tools/release.sh` starts it that way when the
  tag push starts nothing within two minutes. Since the repo went public (2026-10-17) pushes to `dev` start validate again;
  pushes that touch only `**.md`, `.gitignore`, `.recomp.json` or the issue templates don't.

**CI security audit (2026-10-17, user: "are there any other ci security gaps"):** all `uses:` pinned
to SHAs, every checkout `persist-credentials: false`, no `${{ }}` inside `run:` scripts, token read-only
except publish, no `pull_request` / `pull_request_target` triggers; public logs hold no generated code
(no compiler warnings quote it; codegen's DolRecomp log stays on the runner). Fixed:
- Android's Gradle (unverified Maven dependencies; Dolphin has no `verification-metadata.xml`) ran in
  the job that decrypted the generated code, so a poisoned dependency could read that code or, with the
  runner's sudo, the artifact key from the runner's memory (the tj-actions attack). Now `android-module`
  (decrypt + NDK only) builds the module and `android` (Gradle) gets only that `.so`, no secrets
  (`tools/android-ws-build.sh` `MODULE_ONLY=1` / `JNILIBS=DIR`; JNILIBS path built locally, the module in
  the APK). Windows and Linux still decrypt and build in one job: their other code is pinned (vendored
  submodules, msvc-dev-cmd by SHA, Ubuntu-signed apt packages). **Green 2026-10-17 on `fe1e2a0`**
  (run 38996289115: codegen, windows, linux, android-module, android; android-sign skipped, tag only).
- `tools/setup-github-protection.sh` now also allows only GitHub's own actions plus the three
  third-party ones with SHA pinning required, turns on secret scanning + push protection, Dependabot
  alerts and private vulnerability reporting, and deletes every old artifact and cache (the encrypted
  codegen artifacts were downloadable by anyone once public; their key is replaced that day).
Left as is: the AES-CBC codegen artifact has no MAC (only produced and read inside one run); the
secrets repo token is a fine-grained token with an expiry, so CI's codegen fails when it lapses.

User decisions (2026-10-13): **v0.9.0-beta** (prerelease); **the repo goes public at release**;
clean-machine test in **Windows Sandbox** (the user enables it: admin + reboot); the **Retroid moves to
the release-signed APK** once CI makes it (backup, uninstall the debug-signed test app, install,
restore; ask before touching the device).

Release checklist from here:
1. **validate green 2026-10-17 on `a83b05e`** (run 38986860040; codegen 52 s from the cache, all four
   jobs passed). On the way: Windows `core.autocrlf false` (CRLF checkout broke the patches),
   setup-android `packages: platform-tools`, `tar --force-local` for the Windows LLVM archive. The
   published refs (`origin/main`, `origin/dev`) swept clean 2026-10-17 (the local clone also holds the
   draft history, which the plain history sweep flags; it isn't on this repo).
2. **Sandbox: done 2026-10-13** (`tools/sandbox/skies-sandbox.wsb` + `test.ps1`; the user enabled the
   feature). On a clean Windows (only the .NET copies of the VC runtime DLLs) the zip unpacks, the
   launcher runs, `--extract` imports the RVZ to DOL `f1ee9e8d`. Found and fixed (`5649cd9`): a console
   window beside the launcher (both exes were console programs; the release is a GUI program now), and
   no way past a missing Vulkan (automatic OpenGL fallback; development-notes *Known issues*). Sandbox
   has neither Vulkan nor OpenGL 3.3, so the game itself can't be shown there; the fallback was
   checked on the real GPU instead.
3. Going public (the user flips it): re-run the PII sweep (tree + history), then
   `tools/setup-github-protection.sh ogdanimal/SkiesOfArcadiaLegends-Recomp` (environments `ci` /
   `release`, rulesets for `v*` tags and `main`), the user runs
   `tools/set-release-secrets.sh --environments ogdanimal/SkiesOfArcadiaLegends-Recomp ogdanimal/SkiesOfArcadiaLegends-RecompSecrets`
   (hidden prompts; deletes the repo-level copies), then `environment: ${{ inputs.release && 'release' || 'ci' }}`
   on validate.yml's four jobs (B7 closed), validate green again.
   **Done 2026-10-17 (this session is primary for the release):** pre-public sweep of a fresh clone of
   the published repo clean (tree + history; 3000 high-entropy 24-byte chunks of the original DOL, raw
   and hex, found 0 times in all 189 published blobs, control found); the user made the repo public;
   `setup-github-protection.sh` ran (29 old artifacts/caches deleted); the user ran
   `set-release-secrets.sh --environments` (ci: SOAL_*, release: RELEASE_*, repo level empty);
   `environment:` lines added (ci on codegen/windows/linux/android-module, release on android-sign).
   `.recomp.json` added (user: status playable; original USA / GEAE8P / disc SHA-1 `46105320...` from
   `dolphin-tool verify`, no problems found; Wikidata Q2292272). Notes: `build/notes-0.9.0-beta.md`.
4. `tools/release.sh 0.9.0-beta SHA notes.md`; the `release` environment waits for the user's
   approval (Actions page) before the signed builds. **Done 2026-10-17** (see *Released* above).
5. Retroid onto the release APK. **Done 2026-10-17** (on 0.9.1-beta).

## Set up like the N64 recomps (2026-10-12, afternoon)

User: "prepare for release, set up like the N64 recomps" (Hybrid Heaven / Goemon). Decisions:
**Linux joins v0.9.0**; **repos the Hybrid Heaven way** (the full working history goes to a private
`SkiesOfArcadiaLegends-Recomp-draft`; `SkiesOfArcadiaLegends-Recomp` starts from ONE clean root
commit, noreply identity, branches `main` + `dev`, private until the user flips it); **the decomp
gets a private repo** (`SkiesOfArcadiaLegends-Decomp`, one clean root commit). Android GPU-driver
problems (Mali etc.) are handled through bug reports, no extra toggle (Dolphin's `DriverDetails`
already carries per-driver workarounds, Mali's readback one included).

Done:
- **Docs split like Hybrid Heaven's:** a player `README.md` (download table, getting started,
  quick fixes, controls, features, known issues, reporting), `BUILDING.md` (source, dependencies,
  codegen, per-platform builds, CI and releases), `docs/development-notes.md` (was `NOTES.md`) and
  `docs/handoffs/` (these files). `release/README.md` stays the copy shipped in every package.
- **Bug report template** `.github/ISSUE_TEMPLATE/bug_report.md` (Goemon's, for all three platforms:
  no game files, settings, Android *Copy device info*, desktop `Logs/ModernGekko.log`).
- **Linux in CI:** `tools/ci-codegen.sh` gains the `linux` target (x86_64-pc-linux-gnu, the desktop
  profile `pgo/windows.profdata`, which was trained on Linux anyway; `TARGETS=` limits a local run);
  `tools/module-linux.sh` links the module (system compiler, no DOL: prebuilt tables);
  `validate.yml` job `linux` on ubuntu-24.04 (older glibc than the 26.04 build machine, whose
  binaries need glibc 2.43) packages `SkiesOfArcadiaLegends-<ver>-linux.tar.gz`; `release.yml`
  downloads it, unpacks tarballs in the game-file check, wants each package's own module, sums it.
  Checked locally through the CI path (DolRecomp built as CI does, `TARGETS=linux`, module, package
  `v0.9.0-beta`): import of the RVZ with the packaged launcher (scratch HOME) gives DOL `39dd1e6c`,
  the runner boots into the opening in 16:9 with 0 fallbacks; the release check passes on the
  tarball; DOL byte sampling of the module 0/293 (control 13/13). 12 profile hash-mismatch warnings
  (the profile predates ws18; same for Windows). The runtime itself is not yet built on 24.04 (CI's
  first run is the check).
- **Fix:** an empty or relative `XDG_DATA_HOME` put the Linux user folder in the current directory;
  now it counts as unset (launcher + runner, `moderngekko-local.patch`, check-patches OK).
- `tools/release.sh VERSION SHA NOTES.md` (Hybrid Heaven's `hh-release` script, generic): refuses
  unless SHA is on `origin/dev` with a green validate run and `main` is behind it; fast-forwards
  `main`, tags, waits for the release, replaces its text with the notes.
- PII sweep script `~/projects/skies-pii-sweep.sh` (outside the repo: its patterns are PII; broad
  Hybrid Heaven patterns, `-i`, controls with planted strings incl. a PNG comment): recomp tree and
  decomp tree clean.

Next: commit; create the draft + decomp repos, push; clean root to `SkiesOfArcadiaLegends-Recomp`
(`main`, `dev`); check Actions is really enabled there (Hybrid Heaven's repo had it off despite the
API); first `validate` run; at go-public: rulesets on `main` / `v*`, secret scanning + Dependabot.

## Status (2026-10-11, late)

Done:

- **PII sweep** (the Hybrid Heaven recipe: tracked tree, every added line in history, commit
  messages, identities, filenames, tags, image metadata, the decomp repo, the shipped binaries; every
  pattern controlled with a planted string). Decomp repo clean. Recomp repo: local paths and the
  device serial removed from 7 tools and the Android handoff (`18a560e`); the APK's `libmain.so`
  carried the build machine's paths (~420 source-file strings): `tools/android-ws-build.sh` now passes
  `-ffile-prefix-map` (not rebuilt yet); the app ID that carried a personal domain is renamed
  (`0a4f289`). Windows release binaries, release images and the Windows zip: clean. **History still
  holds the old tool lines**: before the repo goes public, publish a fresh root commit or rewrite
  history (content AND messages), then re-sweep.
- **No game data in the binaries, checked:** 1,289 32-byte samples from all 8 sections of the
  original DOL (control: 13/13 planted samples found): 0 in the Windows module and the APK's module;
  the only hits anywhere (7, in `libmain.so` / the exes) are counting tables (`1b00 1c00 1d00 ...`).
  The module stores FNV hashes of the DOL's code ranges (`gen_module_tables.py`), not its bytes. The
  DOL patch (`release/skies-widescreen.dolpatch`, 27 KB) is our changes keyed to the original DOL's
  SHA-256, plus a few relocated game instructions around the hooks (as in ROM-hack patches).
- **Source reproduces the build:** fresh worktrees of the pinned ModernGekko / RecompCore /
  DolRecomp + `patches/` (README order) are byte-identical to the working copies (64 + 11 + 17
  files; the only extra is a stray `.profraw`). The three pinned commits exist on the public
  ExpansionPak remotes.
- **Licences:** `COPYING` (GPL-3.0, as ModernGekko / DolRecomp and the user's other ports),
  `release/THIRD-PARTY.md`, Dolphin's `Externals/licenses.md` shipped as `THIRD-PARTY-DOLPHIN.md`
  plus its `LICENSES/` texts. Fonts aren't bundled (system fonts).
- **Player README** `release/README.md` (requirements, getting started, features, controls, known
  issues, credits, licence).
- **Windows package:** `tools\build-release-win.bat package MODULE [VERSION]` makes
  `build\SkiesOfArcadiaLegends-v0.9.0-windows.zip` (named `SkiesRecomp-...` before the rename) + `.sha256` (one top-level folder: exes, module, `Sys`,
  `patches\skies-widescreen.dolpatch`, launcher art, app-local Visual C++ runtime, README, COPYING,
  notices; 56 MB). Checked: unzipped copy imports the RVZ (scratch `LOCALAPPDATA`) to DOL `7b4c416c`.
  Module: `C:\dev\SkiesRecomp\build\modules-llvm-pgo-ws16`. Not yet: a boot from the zip, a clean
  Windows machine (VM or Windows Sandbox).

**Later the same night (user: rename to "Skies of Arcadia Legends", "proceed"):**

- **Name:** Android app label, Windows launcher `Skies of Arcadia Legends.exe`, Windows user folder
  `%LOCALAPPDATA%\Skies of Arcadia Legends`, release files `SkiesOfArcadiaLegends-v<ver>-windows.zip` /
  `-android.apk`. The user's Windows folder was copied (robocopy, 5,580 files identical,
  `default-game.txt` re-pointed); the old `SkiesRecomp` folder is kept as a backup, and so is the
  old `SkiesRecomp.exe` in `build-release`.
- **Android shell** (`recompcore-skies-android-app.patch`, audit by a worker): Back menu cut to
  Pause / Overlay Controls / Exit (no Dolphin settings, its savestate slots, screenshot, disc swap),
  own boot hint, Dolphin's game list / TV UI / deep link not exported (`dolphinExported`), Files-app
  root with the app's icon, import and memory-card (`recompcore-skies-branding.patch`) messages
  without "Dolphin", licences in `assets/licenses`. Class names stay `org.dolphinemu.*` (invisible
  to players; renaming means every JNI symbol). `RELEASE=1 VERSION=x tools/android-ws-build.sh` builds
  a minified APK signed with the release key; checked with a throwaway key: signer, ID, label,
  `0.9.0-beta`, exports, no local paths, no DOL bytes. Not installed anywhere yet.
- **Windows zip** rebuilt under the new names; import from the unpacked zip checked again.
- **CI written** (`.github/workflows/validate.yml`, `release.yml`), not run yet (no repo). Helpers:
  `tools/apply-patches.sh` (verified: fresh worktrees + all patches == working copies),
  `tools/applydolpatch.py`, `tools/ci-codegen.sh` (the only step that sees the DOL),
  `-DMODULE_TABLES_INC` (`recompcore-module-tables-prebuilt.patch`), `PREGEN=` in
  `android-ws-build.sh`, the `.bat` files skip the local vcvars when MSVC is set up,
  `tools/make-release-key.sh`, `tools/set-release-secrets.sh`.

**Linux caught up (10-11, user request):** `tools/build-release-linux.sh configure|build|package
MODULE.so [VERSION]` (the bat's branding + EGL + `-ffile-prefix-map`) in
`lib/ModernGekko/build-release-linux`: launcher `SkiesOfArcadiaLegends` (no spaces, like the Hybrid
Heaven Linux binary), runner `skies-run`, user folder `~/.local/share/Skies of Arcadia Legends`,
`build/SkiesOfArcadiaLegends-v0.9.0-linux.tar.gz` (67 MB, module `build/modules-llvm-ws16`, not PGO).
Checked on WSLg from the unpacked tarball: import (patched DOL `7b4c416c`), the art home screen and
the Settings window (captures), boot to the opening in widescreen; no PII, no DOL bytes in the module.
No window icon on Linux (Windows embeds it; `icon.png` ships for a desktop entry). Not in CI; Linux
isn't in v0.9.0 (user decision), adding it = a third codegen target (x86_64 Linux) + a job.

**Device support (10-11, user: "2-4 now", from the Goemon / Hybrid Heaven review):** Android GPU
driver row + crash safeguard, About tab with Copy device info and Licences, the one-time 60 fps
prompt (NOTES *Slower devices and GPU drivers*), README *Reporting a problem*. Tools:
`patches/recompcore.series`, `tools/regen-recompcore-patch.sh`, `tools/check-patches.sh` (passes).
Other devices (Galaxy A15 Mali, Pixel 3 XL Adreno 630) are for later (user).

Open, in order:

1. **User steps for CI:** done 10-11 (secrets repo filled: main.dol + both profiles, checked by API;
   release key `~/skies-release-key/release.jks`, alias `skiesrecomp-release`; all six Actions secrets
   set on the port repo). Left: push the port repo (`skies-windows-android` as `main`, user's OK), then
   a first `workflow_dispatch` run of validate.
2. **Retroid (2026-10-12, user OK; done, HANDOFF-android top):** a debug-signed branded test build is on
   as the new app with the saves copied over (backup first: `C:\dev\SkiesRecomp\build\backup\retroid-before-rename-2026-10-12`;
   HANDOFF-android top). Claude can't build release-signed APKs locally (the key's password is a hidden
   prompt, by design), so the release-signed APK comes from CI (or the user's own terminal); installing it
   over the debug-signed test app needs an uninstall first, i.e. back up and restore the saves once more.
   The old-ID app stays until the user says to remove it.
3. Clean-machine tests (Windows Sandbox for the zip; Android fresh install), disc formats, a
   wrong-region disc refused, 4:3, both Continue paths, the Back menu, Import a save through the real
   pickers (a Dolphin `.gci` and `.raw`; done on the Retroid 2026-10-12, NOTES *Importing saves*).
4. **Review fixes (2026-10-12, [HANDOFF-review.md](HANDOFF-review.md)):** section A (9 items) before the
   tag: the Android driver-guard never runs after a crash (A1), disc import trusts FST file names on
   all platforms (A2), the stale ship-battle pointer in `qol.c` (A3), spare-EFB alloc failure (A4),
   card-save block count and state `uncompressed_size` unchecked at import (A5, A6), import failure
   can destroy a working install (A7), Activity recreation mid-import (A8), Dolphin Settings still
   reachable from the Back menu (A9). Section B's CI items (B7 guard-in-tagged-workflow, B8 publish
   check, B10 keystore check) before the first secret-bearing workflow run.
   **A1-A9 fixed 2026-10-12 (`0afcabc`; details and checks under each item in HANDOFF-review.md).** The game
   patch is now **ws17** (A3; `release/skies-widescreen.dolpatch` output `0fcdb786`), so the release
   builds need `configure` again. **ws18** later the same day (review section C's three game-patch
   items; output `39dd1e6c`; release builds reconfigured, ws18 APK built, not installed). The ws17 debug APK is on the Retroid (A2, A7, A8, A9 checked there;
   your ws16 auto-save Continues at 59.85 fps). Still open: A1 on a device (needs a marker in the
   app's private files; recipe under A1); B7 (needs Environments: a public repo or a paid plan;
   steps under B7). B8 and B10 done 2026-10-12; for B10, pin the release cert once (command under B10).
5. Changelog, tag `v0.9.0-beta` on main, the release workflow publishes.
6. Before going public: history scrub / fresh root, re-sweep, the source link in THIRD-PARTY.md.

## CI plan (like Hybrid Heaven / Goemon)

Same shape as `HybridHeavenRecomp/.github/workflows/{validate,release}.yml`:

- **Private secrets repo** (e.g. `<handle>/SkiesOfArcadiaLegends-RecompSecrets`) holding the
  original `main.dol` (SHA-256 `87c240ac...`, 3 MB; the only game input codegen needs) and the PGO
  profiles (`skies-android-gp.profdata`, 22 MB, and the Windows `merged.profdata`; function counters,
  no game bytes, but they're game-derived, so private). A read-only fine-grained token for it goes in
  the port repo's secrets; the clone is deleted right after copying (its `.git/config` holds the token).
- **`validate.yml`** (push to dev/main + `workflow_dispatch`, never `pull_request`, so forks never
  reach the secret; also `workflow_call` with `release: true` for tags):
  1. *codegen* (ubuntu): checkout with submodules, apply `patches/`, build `dolrecomp`, patch the DOL
     with the dolpatch (checked against its own `output-sha256`, ws18 `39dd1e6c...` since 2026-10-12 late), run DolRecomp (LLVM backend, PGO) for
     x86_64-windows and aarch64-android; encrypt the output with `ARTIFACT_KEY` and upload it
     short-lived (generated code is game-derived).
  2. *windows* (windows-latest): MSVC + LLVM 20, build the module (clang) and the launcher / runner
     (`build-release-win.bat configure|build|package`), upload the zip.
  3. *android* (ubuntu): NDK 29, module + `assembleRelease` (`-PskiesBrand`, `-ffile-prefix-map`),
     signed from `RELEASE_KEYSTORE_BASE64` etc. on release, verify the signature, upload the APK.
- **`release.yml`** (tag `v*` only): guard (tag on main), version from the tag (Android versionCode
  from it too, replacing minutes-since-2026), call validate, then **refuse anything game-shaped**
  (`*.dol`, `*.iso`, `*.gcm`, `*.rvz`, `*.gcz`, `*.wia`, `*.ciso`, `opening.bnr`, `*.elf`,
  generated chunks, any file whose SHA-256 matches the DOL) before `gh release create` (prerelease
  for `-beta`).
- Secrets: `SOAL_SECRETS_REPO_WITH_PAT`, `ARTIFACT_KEY`, `RELEASE_KEYSTORE_BASE64`,
  `RELEASE_STORE_PASSWORD`, `RELEASE_KEY_PASSWORD`, `RELEASE_KEY_ALIAS` (a new Skies release key,
  backed up like the Hybrid Heaven one; `~/projects/hh-make-release-key.sh` /
  `hh-public-secrets.sh` are the patterns: hidden input, each value proven before it is stored).
- Cost: on a private repo Actions minutes are metered (Windows at 2x); a cold Dolphin build on
  windows-latest is long, so cache with ccache / sccache keyed on the submodule pins + patches.

**User steps** (Claude can't create repos or enter secrets): create the private port repo and the
private secrets repo, push the DOL + profiles to the secrets repo, make the token, run the secrets
script, make the release key.

### User steps

1. (Created 10-11, private: `ogdanimal/SkiesOfArcadiaLegends-Recomp` and
   `ogdanimal/SkiesOfArcadiaLegends-RecompSecrets`, the user's `<Game>-Recomp` / `-RecompSecrets` naming.)
   Fill them: the port (push this repo's `skies-windows-android` branch as
   `main`; the release guard wants tags on main) and a secrets repo with the ORIGINAL `main.dol` at
   its root plus `pgo/windows.profdata` (`build/modules-llvm-pgo-gp/GEAE8P/pgo/merged.profdata`) and
   `pgo/android.profdata` (`build/android/pgo/skies-android-gp.profdata`).
2. A fine-grained token with read-only Contents access to the secrets repo only.
3. `tools/make-release-key.sh` (asks for a password; back the key up off this PC), then
   `tools/set-release-secrets.sh ogdanimal/SkiesOfArcadiaLegends-Recomp ogdanimal/SkiesOfArcadiaLegends-RecompSecrets` (asks for the token and the password).
4. Actions -> validate -> Run workflow.
