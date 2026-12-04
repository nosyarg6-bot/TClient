@echo off
:: vpnswitch.bat - WireGuard tunnel switcher for TClient
::   vpnswitch.bat <tunnel-name>   switch to conf\<tunnel-name>.conf
::   vpnswitch.bat random          switch to a random conf in conf\
::   vpnswitch.bat disable         remove all tunnels, back to normal IP
:: Needs admin rights (WireGuard installs a Windows service per tunnel).

setlocal EnableDelayedExpansion

set "WIREGUARD=C:\Program Files\WireGuard\wireguard.exe"
set "BASE_DIR=%~dp0"
set "CONF_DIR=%BASE_DIR%conf\"
set "LOG=%BASE_DIR%vpn.log"

if "%~1"=="" (
    echo [%date% %time%] ERROR: no argument>> "%LOG%"
    exit /b 1
)
set "ARG=%~1"
echo.>> "%LOG%"
echo === %date% %time% arg=%ARG% ===>> "%LOG%"

if /i "%ARG%"=="disable" goto :disable
if /i "%ARG%"=="random" goto :random
goto :switch

:: ---------------------------------------------------------------
:disable
call :stop_all
echo DISABLE: done, back to normal IP>> "%LOG%"
exit /b 0

:: ---------------------------------------------------------------
:random
set "COUNT=0"
for %%F in ("%CONF_DIR%*.conf") do (
    set /a COUNT+=1
    set "CONF_!COUNT!=%%~nF"
)
if "%COUNT%"=="0" (
    echo ERROR: no .conf files in %CONF_DIR%>> "%LOG%"
    exit /b 1
)
set /a "PICK=(%RANDOM% %% COUNT) + 1"
set "ARG=!CONF_%PICK%!"
echo RANDOM: chose %ARG% (%PICK%/%COUNT%)>> "%LOG%"
goto :switch

:: ---------------------------------------------------------------
:switch
set "TARGET_CONF=%CONF_DIR%%ARG%.conf"
if not exist "%TARGET_CONF%" (
    echo ERROR: conf not found: %TARGET_CONF%>> "%LOG%"
    exit /b 1
)
call :stop_all
timeout /t 1 /nobreak >nul
echo installing %ARG%>> "%LOG%"
"%WIREGUARD%" /installtunnelservice "%TARGET_CONF%"
if errorlevel 1 (
    echo ERROR: wireguard.exe install failed>> "%LOG%"
    exit /b 1
)
echo SUCCESS: switched to %ARG%>> "%LOG%"
exit /b 0

:: ---------------------------------------------------------------
:stop_all
for %%F in ("%CONF_DIR%*.conf") do (
    sc query "WireGuardTunnel$%%~nF" >nul 2>&1
    if not errorlevel 1 (
        echo removing %%~nF>> "%LOG%"
        "%WIREGUARD%" /uninstalltunnelservice "%%~nF"
    )
)
exit /b 0
