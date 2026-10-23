@echo off
rem Builds the traffic core together with its tests and runs them. Everything is written to D: (never C:).
rem   run_tests.bat                     build (optimised) and run all tests
rem   run_tests.bat --filter Json       any runner argument goes through (--filter, --list, --seed, --scale, --verbose)
rem   set HTS_ASAN=1                    build with the address sanitizer instead (slower, finds memory errors)
setlocal
set "HERE=%~dp0"
set "SRC=%HERE%..\Source\HtsTrafficCore"
set "OUT=D:\HimalayanTruckSim_UE\scratch\traffic_tests"
set "MODE=release"
if "%HTS_ASAN%"=="1" set "MODE=asan"
rem HTS_TAG=name builds into its own folder and program, so a long run in one window does not block a build in another
set "SUFFIX="
if defined HTS_TAG set "SUFFIX=_%HTS_TAG%"
set "OBJ=%OUT%\obj_%MODE%%SUFFIX%"
set "EXE=%OUT%\hts_core_tests_%MODE%%SUFFIX%.exe"
set "TEMP=%OUT%\tmp"
set "TMP=%OUT%\tmp"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%TEMP%" mkdir "%TEMP%"

rem vcvars64.bat prints a harmless complaint about vswhere.exe when it is not on the PATH; the toolchain is found anyway.
if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl >nul 2>nul
if errorlevel 1 (
	echo the Visual C++ compiler was not found
	exit /b 1
)

rem The shadow warnings are errors in engine builds, so they are errors here too.
set "COMMON=/nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W4 /WX /we4456 /we4457 /we4458 /we4459 /permissive- /utf-8 /I"%SRC%\Public" /I"%HERE%.""

if "%MODE%"=="asan" goto :asan_build

cl %COMMON% /O2 /DNDEBUG /MP3 /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%*.cpp" "%SRC%\Private\*.cpp"
if errorlevel 1 exit /b 1
goto :run

rem The sanitizer build compiles file by file: one invocation with several files stalled more than once.
:asan_build
del /q "%OBJ%\*.obj" >nul 2>nul
for %%f in ("%HERE%*.cpp" "%SRC%\Private\*.cpp") do (
	cl %COMMON% /Od /Z7 /fsanitize=address /c /Fo"%OBJ%\\" "%%~f"
	if errorlevel 1 exit /b 1
)
cl /nologo /fsanitize=address /Fe"%EXE%" "%OBJ%\*.obj" /link /DEBUG
if errorlevel 1 exit /b 1

:run
"%EXE%" --data "%HERE%data" %*
exit /b %errorlevel%
