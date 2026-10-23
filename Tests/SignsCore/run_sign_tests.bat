@echo off
rem Unit, integration and break tests of the sign stage (the real stage on small synthetic maps, the real sign kit). Builds the same files as run_signs.bat. Temp files go to D:\HimalayanTruckSim_UE\scratch\signs_tests.
rem   run_sign_tests.bat                 all tests
rem   run_sign_tests.bat --only break_   the tests whose name contains the text
setlocal
set "HERE=%~dp0"
call "%HERE%run_signs.bat" --tests --root "%HERE%..\.." --tmp D:\HimalayanTruckSim_UE\scratch\signs_tests %*
exit /b %errorlevel%
