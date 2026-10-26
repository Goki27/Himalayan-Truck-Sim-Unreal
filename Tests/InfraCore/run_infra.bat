@echo off
rem Builds the infrastructure stage (Plugins/HtsWorldGen/Source/HtsWorldGenCore/Private/HtsInfra*.cpp) with the test driver and runs it (no Unreal needed). The plain-C++ sign core it reuses (HtsSigns*.cpp) is built ONCE into
rem a library: delete D:\HimalayanTruckSim_UE\claude_temp\infra_core\hts_signs_core.lib to rebuild it after a change there. Everything is written to D: (never C:).
rem   run_infra.bat --net <net_prepared.json> --ground <carved.r16> --controls <controls.json> --pois <pois.json> --rail <rail.json> --out <folder> [--root <project>]
rem   run_infra.bat --tests --root <project> --tmp <folder> [--only text]
setlocal
set "HERE=%~dp0"
set "PROJ=%HERE%..\.."
set "PLUG=%PROJ%\Plugins\HtsWorldGen\Source\HtsWorldGenCore"
set "OUT=D:\HimalayanTruckSim_UE\claude_temp\infra_core"
set "OBJ=%OUT%\obj"
set "LIBOBJ=%OUT%\libobj"
set "LIB_=%OUT%\hts_signs_core.lib"
set "EXE=%OUT%\hts_infra.exe"
set "TEMP=%OUT%\tmp"
set "TMP=%OUT%\tmp"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%LIBOBJ%" mkdir "%LIBOBJ%"
if not exist "%TEMP%" mkdir "%TEMP%"

if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl >nul 2>nul
if errorlevel 1 (
	echo the Visual C++ compiler was not found
	exit /b 1
)

rem The shadow and narrowing warnings are errors in engine builds, so they are errors here too.
set "FLAGS=/nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W4 /WX /we4456 /we4457 /we4458 /we4459 /we4244 /we4267 /we4305 /permissive- /utf-8 /O2 /DNDEBUG /MP"
if not exist "%LIB_%" (
	cl %FLAGS% /c /I"%PLUG%\Public" /I"%PLUG%\Private" /Fo"%LIBOBJ%\\" "%PLUG%\Private\HtsSigns*.cpp"
	if errorlevel 1 exit /b 1
	lib /nologo /OUT:"%LIB_%" "%LIBOBJ%\*.obj"
	if errorlevel 1 exit /b 1
)
cl %FLAGS% /I"%PLUG%\Public" /I"%PLUG%\Private" /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%InfraMain.cpp" "%HERE%InfraTests.cpp" "%PLUG%\Private\HtsInfra*.cpp" "%LIB_%"
if errorlevel 1 exit /b 1
"%EXE%" %*
exit /b %errorlevel%
