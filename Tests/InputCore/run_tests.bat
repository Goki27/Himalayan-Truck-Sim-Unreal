@echo off
rem Builds the input device core (Source/HimalayanTruckSim/Input/Core: axis calibration, capture, profiles, shifter, force feedback model) with its tests and runs them (no Unreal needed). Everything is written to D: (never C:).
rem   run_tests.bat                     build (optimised) and run all tests
rem   run_tests.bat --filter Axis       any runner argument goes through (--filter, --list, --seed, --scale, --verbose, --set key=value)
rem   set HTS_ASAN=1                    build with the address sanitizer instead
rem   set HTS_MAIN=1                    build the files of the main tree (Source\HimalayanTruckSim of the project next to Tests) instead of the private copy HtsDevInput
setlocal
set "HERE=%~dp0"
set "PROJ=%HERE%..\.."
set "MAINSRC=D:\HimalayanTruckSim_UE\HimalayanTruckSim\Source\HimalayanTruckSim"
set "SRC=%PROJ%\Source\HimalayanTruckSim"
set "OUT=D:\HimalayanTruckSim_UE\claude_temp\input_tests"
set "MODE=release"
if "%HTS_ASAN%"=="1" set "MODE=asan"
set "SUFFIX="
if defined HTS_TAG set "SUFFIX=_%HTS_TAG%"
set "OBJ=%OUT%\obj_%MODE%%SUFFIX%"
set "EXE=%OUT%\hts_input_tests_%MODE%%SUFFIX%.exe"
set "TEMP=%OUT%\tmp"
set "TMP=%OUT%\tmp"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%TEMP%" mkdir "%TEMP%"
if not exist "%OUT%\data" mkdir "%OUT%\data"

if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl >nul 2>nul
if errorlevel 1 (
	echo the Visual C++ compiler was not found
	exit /b 1
)

rem Shadow warnings are errors in engine builds, so they are errors here too. The core reads JSON with the world map core and takes action names from the UI core's control names (inline, header only).
set "COMMON=/nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W4 /WX /we4456 /we4457 /we4458 /we4459 /permissive- /utf-8 /I"%SRC%" /I"%MAINSRC%" /I"%HERE%.""

if "%MODE%"=="asan" goto :asan_build

cl %COMMON% /O2 /DNDEBUG /MP /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%*.cpp" "%SRC%\Input\Core\*.cpp" "%MAINSRC%\World\Core\HtsWorldJson.cpp"
if errorlevel 1 exit /b 1
goto :run

:asan_build
del /q "%OBJ%\*.obj" >nul 2>nul
for %%f in ("%HERE%*.cpp" "%SRC%\Input\Core\*.cpp" "%MAINSRC%\World\Core\HtsWorldJson.cpp") do (
	cl %COMMON% /Od /Z7 /fsanitize=address /c /Fo"%OBJ%\\" "%%~f"
	if errorlevel 1 exit /b 1
)
cl /nologo /fsanitize=address /Fe"%EXE%" "%OBJ%\*.obj" /link /DEBUG
if errorlevel 1 exit /b 1

:run
"%EXE%" --set project=%PROJ% --set mainproject=D:\HimalayanTruckSim_UE\HimalayanTruckSim --data %OUT%\data %*
exit /b %errorlevel%
