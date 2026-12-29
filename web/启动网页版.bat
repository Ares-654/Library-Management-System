@echo off
setlocal
pushd "%~dp0.." || exit /b 1
chcp 65001 >nul
node web\server.js "%~1"
if errorlevel 1 (
  pause
  popd
  exit /b 1
)
popd
