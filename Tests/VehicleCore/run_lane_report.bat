@echo off
rem Builds and runs lane_report: the audit cross-check and the comparison of two lane drives (replace the former Python tools).
rem   run_lane_report.bat cross <lanes.csv> <quality.json> [reach m]
rem   run_lane_report.bat compare <old.csv> <new.csv> [radius m]
rem The JSON reader is the traffic core's (Plugins/HtsTraffic/Source/HtsTrafficCore, used read-only). Everything on D:.
setlocal
set "HERE=%~dp0"
set "TC=%HERE%..\..\Plugins\HtsTraffic\Source\HtsTrafficCore"
set "OUT=D:\HimalayanTruckSim_UE\scratch\vehicle_tests"
set "OBJ=%OUT%\obj_report"
set "EXE=%OUT%\lane_report.exe"
set "TEMP=%OUT%\tmp"
set "TMP=%OUT%\tmp"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%TEMP%" mkdir "%TEMP%"
if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl >nul 2>nul
if errorlevel 1 ( echo the Visual C++ compiler was not found & exit /b 1 )
cl /nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W3 /permissive- /utf-8 /I"%TC%\Public" /I"%TC%\Private" /O2 /DNDEBUG /MP3 /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%tools\LaneReportMain.cpp" "%TC%\Private\HtsJson.cpp"
if errorlevel 1 exit /b 1
"%EXE%" %*
exit /b %errorlevel%