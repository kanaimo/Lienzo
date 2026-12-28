@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo  Paso 4: Compilar y ejecutar Prototipo P3 (Motor de Pincel)
echo ============================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\run_p3.ps1"
echo.
echo Presiona cualquier tecla para cerrar esta ventana...
pause >nul
