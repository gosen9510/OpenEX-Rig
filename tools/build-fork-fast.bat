@echo off
rem Igual que build-fork.bat, pero sin set-target: recompila solo lo que cambio en C:\t\p43.
rem Usalo cuando C:\t\p43 ya existe y no cambio el objetivo (esp32s3).
set "PATH=C:\Program Files\Git\cmd;%PATH%"
call C:\esp\v6.0.2\export.bat >nul 2>&1
if errorlevel 1 exit /b 1
cd /d "%~dp0..\firmware\source"
rem Con el argumento "reconfigure" vuelve a generar C:\t\p43\sdkconfig (hace falta al cambiar Kconfig).
if /i "%1"=="reconfigure" (
    idf.py -B C:\t\p43 -DSDKCONFIG=C:\t\p43\sdkconfig "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.pirate43B" reconfigure
    if errorlevel 1 exit /b 1
)
idf.py -B C:\t\p43 -DSDKCONFIG=C:\t\p43\sdkconfig "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.pirate43B" build
