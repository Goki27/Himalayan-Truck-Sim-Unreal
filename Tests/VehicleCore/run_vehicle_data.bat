@echo off
rem Builds and runs vehicle_data: Data/Vehicles/catalogue.json from the Unity truck exports and the prepared Indian vehicles, and Docs/VEHICLE_CATALOGUE.md from it
rem (replaces Tools/vehicles/build_vehicle_data.py and make_catalogue_doc.py).
rem   run_vehicle_data.bat catalogue
rem   run_vehicle_data.bat doc
rem   run_vehicle_data.bat check           (numeric check of the 29 vehicles)
rem   run_vehicle_data.bat audit [words]   (pre-ship scan of Content / Data names for the brand words of Tests/VehicleCore/data/brand_words.txt, the list Test_Brands reads too; exit 1 on a hit)
rem   run_vehicle_data.bat audit-selftest  (the audit on a scratch tree)
rem Stand-alone, standard library only. Everything on D:.
setlocal
set "HERE=%~dp0"
set "OUT=D:\HimalayanTruckSim_UE\scratch\vehicle_tests"
set "OBJ=%OUT%\obj_vehdata"
set "EXE=%OUT%\vehicle_data.exe"
set "TEMP=%OUT%\tmp"
set "TMP=%OUT%\tmp"
if not exist "%OBJ%" mkdir "%OBJ%"
if not exist "%TEMP%" mkdir "%TEMP%"
if not defined VSCMD_VER call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
where cl >nul 2>nul
if errorlevel 1 ( echo the Visual C++ compiler was not found & exit /b 1 )
cl /nologo /std:c++20 /EHsc /D_CRT_SECURE_NO_WARNINGS /W3 /permissive- /utf-8 /O2 /DNDEBUG /Fo"%OBJ%\\" /Fe"%EXE%" "%HERE%tools\VehicleDataMain.cpp"
if errorlevel 1 exit /b 1
"%EXE%" %*
exit /b %errorlevel%
