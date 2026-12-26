@echo off
rem Branded release build (Windows): the launcher, Sys and (without STANDALONE) the Dolphin runner in
rem lib\ModernGekko\build-release,
rem configured for Skies (the USA disc GEAE8P, the European GEAP8P and the Japanese GEAJ8P, each with its widescreen DOL patch
rem applied to the players own main.dol and its game ini). Separate from the dev build: the release
rem runner patches the DOL of any game root it starts. Then package: the modules beside the exes and
rem the players' zip (see :package below).
rem usage: tools\build-release-win.bat configure^|build^|package <usa.dll> [europe.dll] [japan.dll] [version]
rem REGIONS=us eu jp (configure) makes the release take the European and the Japanese disc too (us eu: the
rem European one); the default is the USA disc alone, and package then needs only the USA module.
rem STANDALONE=DIR (configure and package): the emulator-free host built in DIR
rem (tools\build-standalone-release.bat) is the runner: the launcher without the backend row, the host as
rem skies-run.exe with Dawn's and libpng's DLLs.
rem Local Build Tools unless the environment already has MSVC set up (CI: msvc-dev-cmd)
if not defined VCINSTALLDIR (
  call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
)
cd /d "%~dp0.." || exit /b 1
set B=lib\ModernGekko\build-release
rem The DOLs the launcher must produce: the release patches' output hashes (as build-release-linux.sh)
for /f "tokens=2" %%h in ('findstr /b /c:"output-sha256 " release\skies-widescreen.dolpatch') do set DOL_SHA256=%%h
if not defined DOL_SHA256 (
  echo release\skies-widescreen.dolpatch has no output-sha256 line
  exit /b 1
)
set IDS=GEAE8P
set SHAS=%DOL_SHA256%
set PATCHES=%CD%\release\skies-widescreen.dolpatch
set INIS=%CD%\release\GEAE8P.ini
echo %REGIONS% | findstr /c:"eu" >nul || goto regions_done
for /f "tokens=2" %%h in ('findstr /b /c:"output-sha256 " release\skies-widescreen-eu.dolpatch') do set DOL_SHA256_EU=%%h
if not defined DOL_SHA256_EU (
  echo release\skies-widescreen-eu.dolpatch has no output-sha256 line
  exit /b 1
)
set IDS=%IDS%;GEAP8P
set SHAS=%SHAS%;%DOL_SHA256_EU%
set PATCHES=%PATCHES%;%CD%\release\skies-widescreen-eu.dolpatch
set INIS=%INIS%;%CD%\release\GEAP8P.ini
:regions_done
echo %REGIONS% | findstr /c:"jp" >nul || goto regions_jp_done
for /f "tokens=2" %%h in ('findstr /b /c:"output-sha256 " release\skies-widescreen-jp.dolpatch') do set DOL_SHA256_JP=%%h
if not defined DOL_SHA256_JP (
  echo release\skies-widescreen-jp.dolpatch has no output-sha256 line
  exit /b 1
)
set IDS=%IDS%;GEAJ8P
set SHAS=%SHAS%;%DOL_SHA256_JP%
set PATCHES=%PATCHES%;%CD%\release\skies-widescreen-jp.dolpatch
set INIS=%INIS%;%CD%\release\GEAJ8P.ini
:regions_jp_done
set STANDALONE_ARGS=
if defined STANDALONE set STANDALONE_ARGS=-DMODERNGEKKO_STANDALONE_RUNNER=ON
if "%1"=="configure" (
  cmake -S lib\ModernGekko -B %B% -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF -DDOLRECOMP_ENABLE_LLVM=OFF ^
    "-DMODERNGEKKO_FRONTEND_NAME=Skies of Arcadia Legends" "-DMODERNGEKKO_LAUNCHER_OUTPUT_NAME=Skies of Arcadia Legends" ^
    -DMODERNGEKKO_RUNNER_OUTPUT_NAME=skies-run "-DMODERNGEKKO_USER_DIRECTORY_NAME=Skies of Arcadia Legends" ^
    "-DMODERNGEKKO_REQUIRED_DISC_ID=%IDS%" "-DMODERNGEKKO_REQUIRED_DOL_SHA256=%SHAS%" ^
    "-DMODERNGEKKO_DOL_PATCH_MANIFEST=%PATCHES%" "-DMODERNGEKKO_GAME_SETTINGS_OVERRIDE=%INIS%" ^
    "-DMODERNGEKKO_DEFAULT_WINDOW_TITLE=Skies of Arcadia Legends" -DMODERNGEKKO_GAMECUBE_CONTROLLERS=ON ^
    "-DMODERNGEKKO_WINDOWS_ICON=%CD%\release\skies.ico" %STANDALONE_ARGS% || exit /b 1
)
rem build: configured with STANDALONE, the launcher alone (the emulator-free host is the runner; the
rem Dolphin runner isn't built, patches\moderngekko-no-dolphin-runner.patch)
if "%1"=="build" (
  findstr /b /c:"MODERNGEKKO_STANDALONE_RUNNER:BOOL=ON" %B%\CMakeCache.txt >nul
  if errorlevel 1 (
    cmake --build %B% --target moderngekko-run moderngekko-launcher || exit /b 1
  ) else (
    cmake --build %B% --target moderngekko-launcher || exit /b 1
  )
  copy /y release\launcher-background.png %B%\launcher-background.png >nul || exit /b 1
  copy /y release\CREDITS.md %B%\CREDITS.md >nul || exit /b 1
)
if "%1"=="package" goto package
exit /b 0

rem package USA_MODULE [EUROPE_MODULE] [JAPAN_MODULE] [VERSION]: the modules beside the exes, then the players' zip
rem build\SkiesOfArcadiaLegends-VERSION-windows.zip (+ .sha256): the exes, modules, Sys, launcher art, the
rem Visual C++ runtime DLLs (app-local, so a clean Windows needs no redistributable install), the
rem player README, COPYING and the third-party notices.
:package
if "%~2"=="" (echo usage: tools\build-release-win.bat package USA_MODULE [EUROPE_MODULE] [JAPAN_MODULE] [VERSION] & exit /b 1)
rem Optional European and Japanese modules (.dll files, told apart by their names: gGEAP8P_recomp.dll,
rem gGEAJ8P_recomp.dll), then the version
set "MODULE_US=%~2"
set MODULE_EU=
set MODULE_JP=
set VERSION=
shift
:package_arg
shift
if "%~1"=="" goto package_args_done
if /i "%~x1"==".dll" (
  echo "%~n1" | findstr /c:"GEAJ8P" >nul
  if errorlevel 1 (set "MODULE_EU=%~1") else (set "MODULE_JP=%~1")
) else (
  set "VERSION=%~1"
)
goto package_arg
:package_args_done
rem A tree configured for the standalone has no Dolphin runner of its own (or an old one): its package needs STANDALONE
if not defined STANDALONE findstr /b /c:"MODERNGEKKO_STANDALONE_RUNNER:BOOL=ON" %B%\CMakeCache.txt >nul && (echo %B% is configured for the standalone runner: set STANDALONE=DIR & exit /b 1)
if "%VERSION%"=="" set VERSION=v0.9.0
copy /y "%MODULE_US%" %B%\gGEAE8P_recomp.dll >nul || exit /b 1
if exist %B%\gGEAP8P_recomp.dll del %B%\gGEAP8P_recomp.dll
if defined MODULE_EU copy /y "%MODULE_EU%" %B%\gGEAP8P_recomp.dll >nul || exit /b 1
if exist %B%\gGEAJ8P_recomp.dll del %B%\gGEAJ8P_recomp.dll
if defined MODULE_JP copy /y "%MODULE_JP%" %B%\gGEAJ8P_recomp.dll >nul || exit /b 1
set P=build\SkiesOfArcadiaLegends-%VERSION%-windows
if exist %P% rmdir /s /q %P%
mkdir %P% || exit /b 1
for %%F in ("Skies of Arcadia Legends.exe" gGEAE8P_recomp.dll launcher-background.png) do (
  copy /y "%B%\%%~F" %P%\ >nul || exit /b 1
)
rem the pipelines compiled before the first scene (Aurora reads it beside the runner; issue #34)
copy /y release\initial_pipeline_cache.db %P%\ >nul || exit /b 1
if defined STANDALONE (
  copy /y "%STANDALONE%\skies-standalone.exe" %P%\skies-run.exe >nul || exit /b 1
  rem every DLL the build put beside it (Dawn, DXC, libpng and its zlib)
  for %%F in ("%STANDALONE%\*.dll") do copy /y "%%~F" %P%\ >nul || exit /b 1
) else (
  copy /y %B%\skies-run.exe %P%\ >nul || exit /b 1
)
if defined MODULE_EU copy /y %B%\gGEAP8P_recomp.dll %P%\ >nul || exit /b 1
if defined MODULE_JP copy /y %B%\gGEAJ8P_recomp.dll %P%\ >nul || exit /b 1
xcopy /e /i /q /y %B%\Sys %P%\Sys >nul || exit /b 1
rem the launcher reads the DOL patch from patches\ beside itself (only our changes, keyed to the original DOL)
mkdir %P%\patches || exit /b 1
copy /y release\skies-widescreen.dolpatch %P%\patches\ >nul || exit /b 1
if defined MODULE_EU copy /y release\skies-widescreen-eu.dolpatch %P%\patches\ >nul || exit /b 1
if defined MODULE_JP copy /y release\skies-widescreen-jp.dolpatch %P%\patches\ >nul || exit /b 1
for %%F in (README.md CREDITS.md THIRD-PARTY.md) do copy /y release\%%F %P%\ >nul || exit /b 1
rem RecompLauncher's file (its setup step and Play), at the top of the zip beside the exes
copy /y recomplauncher.json %P%\ >nul || exit /b 1
copy /y COPYING %P%\COPYING.txt >nul || exit /b 1
copy /y lib\ModernGekko\vendor\dolphin\Externals\licenses.md %P%\THIRD-PARTY-DOLPHIN.md >nul || exit /b 1
xcopy /e /i /q /y lib\ModernGekko\vendor\dolphin\LICENSES %P%\licenses >nul || exit /b 1
copy /y lib\libchdr\LICENSE.txt %P%\licenses\libchdr-LICENSE.txt >nul || exit /b 1
rem The emulator-free host's components (release\THIRD-PARTY.md)
copy /y release\licenses\*.txt %P%\licenses\ >nul || exit /b 1
set CRT=
for /d %%D in ("%VCToolsRedistDir%x64\Microsoft.VC*.CRT") do set CRT=%%D
if not defined CRT (echo no Visual C++ runtime under "%VCToolsRedistDir%" & exit /b 1)
for %%F in (msvcp140.dll msvcp140_2.dll msvcp140_atomic_wait.dll vcruntime140.dll vcruntime140_1.dll) do (
  copy /y "%CRT%\%%F" %P%\ >nul || exit /b 1
)
rem A DLL left out here starts nowhere but on a PC with the Visual C++ runtime installed
python tools\check-win-imports.py %P% || exit /b 1
if exist %P%.zip del %P%.zip
rem Windows' own tar (bsdtar) writes "/" separators; Compress-Archive writes "\", which other unzips mishandle
tar -a -cf %P%.zip -C build SkiesOfArcadiaLegends-%VERSION%-windows || exit /b 1
powershell -NoProfile -Command "(Get-FileHash '%P%.zip' -Algorithm SHA256).Hash.ToLower() + '  SkiesOfArcadiaLegends-%VERSION%-windows.zip' | Set-Content -NoNewline '%P%.zip.sha256'" || exit /b 1
echo %P%.zip
type %P%.zip.sha256
echo.
