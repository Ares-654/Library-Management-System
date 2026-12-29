@echo off
setlocal
pushd "%~dp0" || exit /b 1
if exist "library.exe" goto run
g++ -std=c++11 -O2 -static -s base.cpp insert_delete.cpp main.cpp -o library.exe
if errorlevel 1 goto failed
:run
".\library.exe"
if errorlevel 1 goto failed
popd
exit /b 0
:failed
pause
popd
exit /b 1
