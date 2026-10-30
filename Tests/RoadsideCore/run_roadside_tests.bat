@echo off
rem Unit, break and regression tests of the roadside stage (HtsRoadside*.cpp) with the real standards profiles and the kit manifest. Builds the same files as run_roadside.bat.
rem   run_roadside_tests.bat                 all tests
rem   run_roadside_tests.bat --only km       the tests whose name contains the text
setlocal
set "HERE=%~dp0"
call "%HERE%run_roadside.bat" --tests --root "%HERE%..\.." %*
exit /b %errorlevel%
