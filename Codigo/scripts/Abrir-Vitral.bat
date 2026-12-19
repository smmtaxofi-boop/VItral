@echo off
cd /d "%~dp0App" || goto error
start "" "Vitral.exe" || goto error
exit /b 0
:error
echo No se pudo iniciar Vitral. Extrae la carpeta completa y revisa App\Vitral.exe.
pause
exit /b 1
