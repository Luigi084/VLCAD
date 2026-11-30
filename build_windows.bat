@echo off
setlocal
where cmake >nul 2>nul || (echo [ERREUR] CMake introuvable dans le PATH. & exit /b 1)
if "%VCPKG_ROOT%"=="" (echo [ERREUR] Variable VCPKG_ROOT non definie. Installez vcpkg et definissez VCPKG_ROOT. & exit /b 1)
if not exist "%VCPKG_ROOT%\vcpkg.exe" (echo [ERREUR] vcpkg.exe introuvable dans %VCPKG_ROOT%. & exit /b 1)

echo [INFO] Configuration (la premiere fois, vcpkg compile Qt et OpenCASCADE : plusieurs dizaines de minutes)
cmake --preset windows || (echo [ERREUR] Echec de la configuration. & exit /b 1)

echo [INFO] Compilation Release
cmake --build build\windows --config Release --parallel || (echo [ERREUR] Echec de la compilation. & exit /b 1)

echo [INFO] Tests
ctest --test-dir build\windows -C Release --output-on-failure || (echo [ERREUR] Des tests ont echoue. & exit /b 1)

echo [OK] Executable : build\windows\Release\vlcad.exe
endlocal
