@echo off
rem Builds and runs lane_export: exports the driving lanes of a road_graph.json as the .hln file of the lane drive harness (replaces the former Python exporter).
rem   run_lane_export.bat D:\HimalayanTruckSim_UE\scratch\uk_out\fin4\road_graph.json D:\HimalayanTruckSim_UE\scratch\lanes_fin4.hln
rem The graph reader is the traffic core's (Plugins/HtsTraffic/Source/HtsTrafficCore, used read-only). Everything on D:.
setlocal
set "HERE=%~dp0"
set "TC=%HERE%..\..\Plugins\HtsTraffic\Source\HtsTrafficCore"
set "OUT=D:\HimalayanTruckSim_UE\scratch\vehicle_tests"
set "OBJ=%OUT%\obj_export"
set "EXE=%OUT%\lane_export.exe"
set "TEMP=%OUT%\tmp"
set "TMP=%OUT%\tmp"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%TEMP%" mkdir "%TEMP%"
if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl >nul 2>nul
if errorlevel 1 ( echo the Visual C++ compiler was not found & exit /b 1 )
cl /nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W3 /permissive- /utf-8 /I"%TC%\Public" /I"%TC%\Private" /O2 /DNDEBUG /MP3 /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%tools\LaneExportMain.cpp" "%TC%\Private\HtsJson.cpp" "%TC%\Private\HtsGraph.cpp" "%TC%\Private\HtsGraphLoader.cpp"
if errorlevel 1 exit /b 1
"%EXE%" %*
exit /b %errorlevel%