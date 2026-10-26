@echo off
rem Builds the UI core (Source/HimalayanTruckSim/UI/Core: strings, settings, screen flow, notifications, loading, saves, jobs, economy) together with its tests and runs them (no Unreal needed). Everything is written to D: (never C:).
rem   run_tests.bat                     build (optimised) and run all tests
rem   run_tests.bat --filter Flow       any runner argument goes through (--filter, --list, --seed, --scale, --verbose, --set key=value)
rem   set HTS_ASAN=1                    build with the address sanitizer instead
setlocal
set "HERE=%~dp0"
set "PROJ=%HERE%..\.."
set "SRC=%PROJ%\Source\HimalayanTruckSim"
set "OUT=D:\HimalayanTruckSim_UE\claude_temp\ui_tests"
set "MODE=release"
if "%HTS_ASAN%"=="1" set "MODE=asan"
set "SUFFIX="
if defined HTS_TAG set "SUFFIX=_%HTS_TAG%"
set "OBJ=%OUT%\obj_%MODE%%SUFFIX%"
set "EXE=%OUT%\hts_ui_tests_%MODE%%SUFFIX%.exe"
set "TEMP=%OUT%\tmp"
set "TMP=%OUT%\tmp"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%TEMP%" mkdir "%TEMP%"

if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl >nul 2>nul
if errorlevel 1 (
	echo the Visual C++ compiler was not found
	exit /b 1
)

rem The shadow warnings are errors in engine builds, so they are errors here too. The core uses the JSON reader of the world map core.
set "COMMON=/nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W4 /WX /we4456 /we4457 /we4458 /we4459 /permissive- /utf-8 /I"%SRC%" /I"%HERE%.""

if "%MODE%"=="asan" goto :asan_build

cl %COMMON% /O2 /DNDEBUG /MP /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%*.cpp" "%SRC%\UI\Core\*.cpp" "%SRC%\Jobs\Core\*.cpp" "%SRC%\World\Core\HtsWorldJson.cpp" "%SRC%\World\Core\HtsWorldGeo.cpp"
if errorlevel 1 exit /b 1
goto :run

:asan_build
del /q "%OBJ%\*.obj" >nul 2>nul
for %%f in ("%HERE%*.cpp" "%SRC%\UI\Core\*.cpp" "%SRC%\Jobs\Core\*.cpp" "%SRC%\World\Core\HtsWorldJson.cpp" "%SRC%\World\Core\HtsWorldGeo.cpp") do (
	cl %COMMON% /Od /Z7 /fsanitize=address /c /Fo"%OBJ%\\" "%%~f"
	if errorlevel 1 exit /b 1
)
cl /nologo /fsanitize=address /Fe"%EXE%" "%OBJ%\*.obj" /link /DEBUG
if errorlevel 1 exit /b 1

:run
"%EXE%" --set project=%PROJ% --set tmp=%OUT%\data %*
exit /b %errorlevel%
