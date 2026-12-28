@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo  Comprobando instalacion de Qt y compiladores en tu PC
echo ============================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\check_env.ps1"
echo.
echo Presiona cualquier tecla para cerrar esta ventana...
pause >nul
