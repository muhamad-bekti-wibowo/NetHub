@echo off
setlocal enabledelayedexpansion

set "EXT_ID=%~1"
set "BROWSER=%~2"

if "%EXT_ID%"=="" (
    set /p EXT_ID="Masukkan Extension ID Chrome/Edge (misal aoenmjakiikfjkjmjilimaccnbekafjm): "
)
if "%EXT_ID%"=="" (
    echo Extension ID wajib diisi.
    pause
    exit /b 1
)

if "%BROWSER%"=="" (
    set /p BROWSER="Pilih browser [Chrome / Edge / Both] (default Chrome): "
)
if "%BROWSER%"=="" set "BROWSER=Chrome"

powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0register-dev-host.ps1" -ExtensionId "%EXT_ID%" -Browser "%BROWSER%"
if errorlevel 1 (
    echo Gagal mendaftarkan native host.
    if "%~1"=="" pause
    exit /b 1
)

echo Selesai! Silakan reload ekstensi di browser.
if "%~1"=="" pause
