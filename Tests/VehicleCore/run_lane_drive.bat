@echo off
rem Builds the lane drive-through harness (vehicle core + autopilot + ribbon ground) and runs it on a lane file made by run_lane_export.bat. Everything on D:.
rem   run_lane_drive.bat --lanes D:\HimalayanTruckSim_UE\scratch\lanes_graph_base.hln --limit 300 --csv D:\HimalayanTruckSim_UE\scratch\lanes_sample.csv
setlocal
set "HERE=%~dp0"
set "SRC=%HERE%..\..\Source\HimalayanTruckSim"
set "OUT=D:\HimalayanTruckSim_UE\scratch\vehicle_tests"
set "OBJ=%OUT%\obj_lanes"
set "EXE=%OUT%\lane_drive.exe"
set "TEMP=%OUT%\tmp"
set "TMP=%OUT%\tmp"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%TEMP%" mkdir "%TEMP%"
if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl >nul 2>nul
if errorlevel 1 ( echo the Visual C++ compiler was not found & exit /b 1 )
cl /nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W4 /WX /permissive- /utf-8 /I"%SRC%" /I"%HERE%." /O2 /DNDEBUG /MP3 /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%tools\LaneDriveMain.cpp" "%SRC%\Vehicle\Core\*.cpp" "%SRC%\World\Core\HtsWorldJson.cpp"
if errorlevel 1 exit /b 1
"%EXE%" %*
exit /b %errorlevel%
