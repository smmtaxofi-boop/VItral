@echo off
setlocal
cd /d "%~dp0"
title Vitral - Vista previa nativa
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\preview-native.ps1"
if errorlevel 1 (
  echo.
  echo La vista previa no pudo completarse.
  pause
)
