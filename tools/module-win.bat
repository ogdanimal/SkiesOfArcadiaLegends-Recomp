@echo off
rem Link a module from an existing DolRecomp output with the module template and the clang 20 tarball,
rem configured as moderngekko-port configures it. For outputs the port doesn't build itself: LLVM objects
rem cross-generated on WSL (tools/module-llvm-win.sh) and the PGO-use step after tools/pgo-win.sh.
rem usage: tools\module-win.bat GENERATED_DIR BUILD_DIR [PROFDATA]   (absolute Windows paths)
rem GAME_ID=GEAP8P links the European game's module (default GEAE8P, the USA one)
rem Local Build Tools unless the environment already has MSVC set up (CI: msvc-dev-cmd)
if not defined VCINSTALLDIR (
  call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
)
cd /d "%~dp0.." || exit /b 1
if "%LLVM_ROOT%"=="" set LLVM_ROOT=C:\dev\clang+llvm-20.1.8-x86_64-pc-windows-msvc
set "PATH=%LLVM_ROOT%\bin;%PATH%"
set CMAKE_NINJA_FORCE_RESPONSE_FILE=1
if "%GAME_ID%"=="" set GAME_ID=GEAE8P
set PGO=
rem MODULE_TABLES_INC (CI): the module tables made where the DOL is, so no DOL here
set TABLES=
if not "%MODULE_TABLES_INC%"=="" set "TABLES=-DMODULE_TABLES_INC=%MODULE_TABLES_INC%"
rem Forward slashes: CMake strips the backslashes of a path inside CMAKE_C_FLAGS.
set PROF=%~3
if not "%~3"=="" set PROF=%PROF:\=/%
if not "%~3"=="" set PGO="-DCMAKE_C_FLAGS=-fprofile-use=%PROF% -Wno-profile-instr-unprofiled" "-DCMAKE_SHARED_LINKER_FLAGS=-fprofile-use=%PROF%"
rem The faster path of the matrix routines and of the sine (standalone/module/affine.cpp, sine.cpp, vertices.cpp; SKIES_AFFINE=0, SKIES_SINE=0, SKIES_VERTEX_LOOP=0 turn them off), for LLVM objects. The linker has no
rem --wrap: in the object that holds a routine it gets the name __real_..., and affine.S takes the old one. Once per output:
rem a second link finds it renamed. A changed code generator fails here, not in the game (tools/module-routines.sh has the addresses).
set AFFINE=
if exist "%~1\chunks\*.o" call :affine "%~1" "%~2" || exit /b 1
cmake -S lib\ModernGekko\vendor\dolphin\module-template -B %2 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DGAME_ID=%GAME_ID% -DGENERATED_DIR=%1 -DGXRUNTIME_DIR=%CD%\lib\ModernGekko\vendor\dolphin\GXRuntime -DCHASSIS_ABI_DIR=%CD%\lib\ModernGekko\vendor\dolphin\Source\Core\Core\PowerPC\StaticRecomp %PGO% %TABLES% %AFFINE% || exit /b 1
cmake --build %2 || exit /b 1
exit /b 0

:affine
for /f "tokens=2-20" %%a in ('findstr /c:"%GAME_ID%) " tools\module-routines.sh') do (
  set "%%a"
  set "%%b"
  set "%%c"
  set "%%d"
  set "%%e"
  set "%%f"
  set "%%g"
  set "%%h"
  set "%%i"
  set "%%j"
  set "%%k"
  set "%%l"
  set "%%m"
  set "%%n"
  set "%%o"
  set "%%p"
  set "%%q"
  set "%%r"
  set "%%s"
)
if "%WEIGHTS_TOP%"=="" echo no matrix routine known for %GAME_ID% & exit /b 1
if not exist "%~2\affine" mkdir "%~2\affine"
rem How the generated functions call each other (DOLRECOMP_LLVM_CALLS when they were made; standalone/module/parts.h)
set CALLS=
set CALLS_O=
findstr /b /c:"// calls: preserve-none" "%~1\generated.c" >nul && set CALLS=-DSKIES_PRESERVE_NONE
if not "%CALLS%"=="" clang -c standalone\module\calls.S -o "%~2\affine\calls.o" || exit /b 1
if not "%CALLS%"=="" set CALLS_O= %~2\affine\calls.o
clang++ %CALLS% -std=c++20 -O3 -Wall -Wextra -Werror -D_CRT_SECURE_NO_WARNINGS -D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH -fms-runtime-lib=dll -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffp-contract=off -DSKIES_AFFINE_ENTRY=0x%ENTRY%u -DSKIES_AFFINE_CONSTANT=0x%CONSTANT%u -DSKIES_VECTOR_ENTRY=0x%VECTOR%u -DSKIES_MATRIX_COPY_ENTRY=0x%MATRIX_COPY%u -Ilib\ModernGekko\include -c standalone\module\affine.cpp -o "%~2\affine\affine.o" || exit /b 1
clang++ %CALLS% -std=c++20 -O3 -Wall -Wextra -Werror -D_CRT_SECURE_NO_WARNINGS -D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH -fms-runtime-lib=dll -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffp-contract=off -DSKIES_SINE_ENTRY=0x%SINE%u -DSKIES_COSINE_ENTRY=0x%COSINE%u -DSKIES_SINE_PART=func_%SINE_PART%_budget -DSKIES_COSINE_PART=func_%COSINE_PART%_budget -Ilib\ModernGekko\include -c standalone\module\sine.cpp -o "%~2\affine\sine.o" || exit /b 1
clang++ %CALLS% -std=c++20 -O3 -Wall -Wextra -Werror -D_CRT_SECURE_NO_WARNINGS -D_ALLOW_COMPILER_AND_STL_VERSION_MISMATCH -fms-runtime-lib=dll -fno-exceptions -fno-rtti -fno-threadsafe-statics -ffp-contract=off -DSKIES_PLAIN_ENTRY=0x%PLAIN%u -DSKIES_WORD_ENTRY=0x%WORD%u -DSKIES_WEIGHTS_ENTRY=0x%WEIGHTS%u -DSKIES_PLAIN_PART=func_%PLAIN_PART%_budget -DSKIES_WORD_PART=func_%WORD_PART%_budget -DSKIES_WEIGHTS_PART=func_%WEIGHTS_PART%_budget -DSKIES_PLAIN_TOP_PART=func_%PLAIN_TOP%_budget -DSKIES_WORD_TOP_PART=func_%WORD_TOP%_budget -DSKIES_WEIGHTS_TOP_PART=func_%WEIGHTS_TOP%_budget -Ilib\ModernGekko\include -c standalone\module\vertices.cpp -o "%~2\affine\vertices.o" || exit /b 1
set OBJECTS=%~2\affine\affine.o %~2\affine\sine.o %~2\affine\vertices.o%CALLS_O%
for %%p in (%PART% %VECTOR_PART%) do call :entry "%~1" "%~2" %%p SkiesTryAffine || exit /b 1
for %%p in (%SINE_PART% %COSINE_PART%) do call :entry "%~1" "%~2" %%p SkiesTrySine || exit /b 1
for %%p in (%PLAIN_PART% %WORD_PART% %WEIGHTS_PART%) do call :entry "%~1" "%~2" %%p SkiesTryVertices || exit /b 1
set AFFINE="-DCMAKE_SHARED_LINKER_FLAGS=%OBJECTS:\=/%"
exit /b 0

:entry
clang %CALLS% -DSKIES_AFFINE_PART=func_%3_budget -DSKIES_TRY=%4 -c standalone\module\affine.S -o "%~2\affine\entry-%3.o" || exit /b 1
set FOUND=
for %%f in ("%~1\chunks\chunk_*_%3.o") do set "FOUND=%%~f"
if "%FOUND%"=="" echo no object with func_%3_budget & exit /b 1
llvm-objcopy --redefine-sym func_%3_budget=__real_func_%3_budget "%FOUND%" || exit /b 1
set OBJECTS=%OBJECTS% %~2\affine\entry-%3.o
exit /b 0
