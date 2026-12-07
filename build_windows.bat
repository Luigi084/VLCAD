@echo off
setlocal EnableDelayedExpansion
where cmake >nul 2>nul || (echo [ERREUR] CMake introuvable dans le PATH. & exit /b 1)
if "%VCPKG_ROOT%"=="" (echo [ERREUR] Variable VCPKG_ROOT non definie. Installez vcpkg et definissez VCPKG_ROOT. & exit /b 1)
if not exist "%VCPKG_ROOT%\vcpkg.exe" (echo [ERREUR] vcpkg.exe introuvable dans %VCPKG_ROOT%. & exit /b 1)

echo [INFO] Configuration (la premiere fois, vcpkg compile Qt et OpenCASCADE : plusieurs dizaines de minutes)
cmake --preset windows || (echo [ERREUR] Echec de la configuration. & exit /b 1)

echo [INFO] Compilation Release
cmake --build build\windows --config Release --parallel || (echo [ERREUR] Echec de la compilation. & exit /b 1)

echo [INFO] Tests
ctest --test-dir build\windows -C Release --output-on-failure
if errorlevel 1 (
    rem Detail des tests en echec : chacun relance seul avec la trace QtTest et son code de sortie.
    for %%F in (build\windows\Testing\Temporary\LastTestsFailed*.log) do (
        for /f "usebackq tokens=2 delims=:" %%T in ("%%F") do (
            echo ===== %%T relance seul
            build\windows\Release\%%T.exe -v1 2>&1
            echo [INFO] %%T : code de sortie !ERRORLEVEL!
        )
    )
    echo [ERREUR] Des tests ont echoue.
    exit /b 1
)

echo [OK] Executable : build\windows\Release\vlcad.exe
endlocal
