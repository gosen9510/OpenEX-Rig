@echo off
rem Compila el fork buzzyc (firmware\source) con la configuracion pirate43B.
rem Requisitos: ESP-IDF v6.0.2 en C:\esp\v6.0.2 y Git instalado.
rem La carpeta de compilacion es corta (C:\t\p43) porque las rutas largas rompen la linea de comandos.
set "PATH=C:\Program Files\Git\cmd;%PATH%"
call C:\esp\v6.0.2\export.bat >nul 2>&1
if errorlevel 1 exit /b 1
cd /d "%~dp0..\firmware\source"
if not exist C:\t\p43 mkdir C:\t\p43
idf.py -B C:\t\p43 -DSDKCONFIG=C:\t\p43\sdkconfig "-DSDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.pirate43B" set-target esp32s3 build
