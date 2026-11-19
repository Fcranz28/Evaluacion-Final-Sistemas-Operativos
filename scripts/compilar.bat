@echo off
REM Compila SimServer con gcc (MinGW-w64) si esta instalado; si no, con MSVC (Visual Studio).
cd /d "%~dp0.."
if not exist bin mkdir bin

where gcc >nul 2>nul
if %errorlevel%==0 (
    echo Compilando con gcc...
    gcc -O2 -Wall -Wno-format-truncation -Wno-stringop-truncation -Iinclude src\*.c -o bin\simserver.exe -lws2_32 -lpsapi -lpdh
    goto fin
)

set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" (
    echo No se encontro gcc ni Visual Studio. Instala MinGW-w64 o Visual Studio Community.
    exit /b 1
)
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -products * -property installationPath`) do set "VSPATH=%%i"
if not exist "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" (
    echo No se encontro vcvars64.bat de Visual Studio.
    exit /b 1
)
call "%VSPATH%\VC\Auxiliary\Build\vcvars64.bat" >nul
if not defined WindowsSdkDir (
    echo Visual Studio no tiene el Windows SDK instalado ^(falta winsock2.h^).
    echo Instala MinGW-w64 o agrega "Windows SDK" desde el Visual Studio Installer.
    exit /b 1
)
echo Compilando con MSVC...
cl /nologo /O2 /W3 /Iinclude src\*.c /Fe:bin\simserver.exe /Fo:bin\ ws2_32.lib psapi.lib pdh.lib

:fin
if exist bin\simserver.exe (echo OK: bin\simserver.exe) else (echo ERROR de compilacion & exit /b 1)
