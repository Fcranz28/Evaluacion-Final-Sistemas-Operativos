@echo off
REM Corre la MISMA bateria de pruebas antes (inicial) y despues (optimizado)
REM y genera resultados\comparacion.csv con el % de mejora.
cd /d "%~dp0.."
if not exist bin\simserver.exe call scripts\compilar.bat || exit /b 1

echo ===== LINEA BASE (inicial) =====
bin\simserver.exe inicial --bench
echo.
echo ===== DESPUES (optimizado) =====
bin\simserver.exe optimizado --bench
echo.
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\comparar.ps1
