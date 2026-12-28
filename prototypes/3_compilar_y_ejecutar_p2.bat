@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo  Paso 3: Compilar y ejecutar Prototipo P2 (Stylus UGEE 1600)
echo ============================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\run_p2.ps1"
echo.
echo Presiona cualquier tecla para cerrar esta ventana...
pause >nul
