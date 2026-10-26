@echo off
rem Unit, integration and break tests of the infrastructure stage (toll plazas, railway stations) on small synthetic maps with the real kit files. Temp files go to D:\HimalayanTruckSim_UE\claude_temp\infra_tests.
rem   run_infra_tests.bat                 all tests
rem   run_infra_tests.bat --only break_   the tests whose name contains the text
setlocal
set "HERE=%~dp0"
call "%HERE%run_infra.bat" --tests --root "%HERE%..\.." --tmp D:\HimalayanTruckSim_UE\claude_temp\infra_tests %*
exit /b %errorlevel%
