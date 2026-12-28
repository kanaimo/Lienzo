@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo   Taller de Dibujo 2D - Fase 4 (Nucleo + Superficies + Obsidian)
echo ============================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0app\scripts\build_and_run.ps1"
echo.
if errorlevel 1 (
    echo Presiona cualquier tecla para salir...
    pause >nul
)
