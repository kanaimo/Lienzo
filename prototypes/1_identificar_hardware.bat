@echo off
setlocal
echo ============================================================
echo  Paso 1: Identificando PC Windows 11, GPU Intel y UGEE 1600
echo ============================================================
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\collect_windows_hw.ps1"
echo.
echo Si todo salio bien, abre la carpeta "results" y revisa:
echo   hardware_profile.txt
echo   hardware_profile.json
echo.
pause
