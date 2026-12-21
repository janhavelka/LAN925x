@echo off
setlocal
if not defined PLATFORMIO_CORE_DIR set "PLATFORMIO_CORE_DIR=%USERPROFILE%\.platformio"
set "managed=%PLATFORMIO_CORE_DIR%\penv\Scripts\pio.exe"
if not exist "%managed%" (
    echo No managed PlatformIO executable at "%managed%" 1>&2
    exit /b 1
)
"%managed%" %*
exit /b %errorlevel%
