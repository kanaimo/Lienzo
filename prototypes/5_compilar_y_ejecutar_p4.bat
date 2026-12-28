@echo off
setlocal
cd /d "%~dp0"
echo ============================================================
echo  Paso 5: Compilar y ejecutar Prototipo P4 (.canvas SQLite+LZ4)
echo ============================================================
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0scripts\run_p4.ps1"
echo.
echo Presiona cualquier tecla para cerrar esta ventana...
pause >nul
