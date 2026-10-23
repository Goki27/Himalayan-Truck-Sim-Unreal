@echo off
rem Builds the sign stage (Plugins/HtsWorldGen/Source/HtsWorldGenCore/Private/HtsSigns*.cpp) with the test driver and runs it (no Unreal needed). Everything is written to D: (never C:).
rem   run_signs.bat --net D:\HimalayanTruckSim_UE\scratch\uk_out\uk71\net_prepared.json --ground D:\HimalayanTruckSim_UE\scratch\uk_out\uk71\carved.r16 --out D:\HimalayanTruckSim_UE\scratch\signs\cpp_uk71 --lat0 29.95 --lon0 79.3
rem   run_signs.bat --compare ref\signs_manifest.json cpp\signs_manifest.json --tol 0.05      same signs? (exit code 0 = equal)
setlocal
set "HERE=%~dp0"
set "PROJ=%HERE%..\.."
set "PLUG=%PROJ%\Plugins\HtsWorldGen\Source\HtsWorldGenCore"
set "OUT=D:\HimalayanTruckSim_UE\scratch\signs_core"
set "OBJ=%OUT%\obj"
set "EXE=%OUT%\hts_signs.exe"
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

rem The shadow and narrowing warnings are errors in engine builds, so they are errors here too.
cl /nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W4 /WX /we4456 /we4457 /we4458 /we4459 /we4244 /we4267 /we4305 /permissive- /utf-8 /O2 /DNDEBUG /MP /I"%PLUG%\Public" /I"%PLUG%\Private" /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%SignsMain.cpp" "%HERE%SignsTests.cpp" "%PLUG%\Private\HtsSigns*.cpp"
if errorlevel 1 exit /b 1
"%EXE%" %*
exit /b %errorlevel%
