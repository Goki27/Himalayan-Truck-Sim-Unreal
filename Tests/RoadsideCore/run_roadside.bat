@echo off
rem Builds the roadside stage (HtsRoadside*.cpp + the plain JSON of the sign stage) with its driver and runs it (no Unreal needed). Output on D: only.
rem   run_roadside.bat --tests --root <project>          the unit / break / audit tests
rem   run_roadside.bat --graph <graph_v2.json> ...        a run on real files (see RoadsideFiles.cpp)
setlocal
set "HERE=%~dp0"
if not defined HTS_ROADSIDE_SRC set "HTS_ROADSIDE_SRC=%HERE%..\..\Plugins\HtsWorldGen\Source\HtsWorldGenCore"
if not defined HTS_SIGNS_SRC set "HTS_SIGNS_SRC=%HERE%..\..\Plugins\HtsWorldGen\Source\HtsWorldGenCore"
set "OUT=D:\HimalayanTruckSim_UE\scratch\roadside_core"
set "OBJ=%OUT%\obj"
set "EXE=%OUT%\hts_roadside.exe"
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
cl /nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W4 /WX /we4456 /we4457 /we4458 /we4459 /we4244 /we4267 /we4305 /permissive- /utf-8 /O2 /DNDEBUG /MP /I"%HTS_ROADSIDE_SRC%\Public" /I"%HTS_SIGNS_SRC%\Public" /I"%HTS_SIGNS_SRC%\Private" /I"%HTS_ROADSIDE_SRC%\Private" /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%RoadsideMain.cpp" "%HERE%RoadsideTests.cpp" "%HERE%RoadsideFiles.cpp" "%HTS_ROADSIDE_SRC%\Private\HtsRoadside.cpp" "%HTS_ROADSIDE_SRC%\Private\HtsRoadsideIo.cpp" "%HTS_ROADSIDE_SRC%\Private\HtsRoadsideData.cpp" "%HTS_ROADSIDE_SRC%\Private\HtsRoadsideRun.cpp" "%HTS_ROADSIDE_SRC%\Private\HtsRoadsideSigns.cpp" "%HTS_ROADSIDE_SRC%\Private\HtsRoadsideTiles.cpp" "%HTS_SIGNS_SRC%\Private\HtsSigns*.cpp"
if errorlevel 1 exit /b 1
"%EXE%" %*
exit /b %errorlevel%
