@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo  Paso 2: Compilar y ejecutar Prototipo P1 (Renderizado QRhi)
echo ============================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\run_p1.ps1"
echo.
echo Presiona cualquier tecla para cerrar esta ventana...
pause >nul
