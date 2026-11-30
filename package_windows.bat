@echo off
rem Fabrique l'installateur Windows de VLCAD (dist\VLCAD-Setup-<version>.exe).
rem Prerequis : build_windows.bat deja lance (compilation Release), Inno Setup 6 installe.
setlocal
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0package_windows.ps1" %*
if errorlevel 1 (
    echo.
    echo [ERREUR] La creation de l'installateur a echoue : voir les messages ci-dessus.
    exit /b 1
)
endlocal
