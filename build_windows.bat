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
rem --timeout : un test bloque (boite de dialogue, attente) echoue au bout de 10 min au lieu de bloquer la compilation.
ctest --test-dir build\windows -C Release --output-on-failure --timeout 600
if errorlevel 1 (
    rem Detail des tests en echec : chacun relance seul avec la trace QtTest et son code de sortie.
    for %%F in (build\windows\Testing\Temporary\LastTestsFailed*.log) do (
        for /f "usebackq tokens=2 delims=:" %%T in ("%%F") do (
            echo ===== %%T relance seul
            rem Trace QtTest ecrite dans un fichier (-o) : sur le runner Windows, la sortie console du test arrive vide.
            build\windows\Release\%%T.exe -v2 -o build\windows\%%T-trace.txt,txt > build\windows\%%T-console.txt 2>&1
            echo [INFO] %%T : code de sortie !ERRORLEVEL!
            echo ----- trace QtTest
            if exist build\windows\%%T-trace.txt (type build\windows\%%T-trace.txt) else (echo [INFO] aucune trace ecrite)
            echo ----- sortie console
            type build\windows\%%T-console.txt
        )
    )
    echo [ERREUR] Des tests ont echoue.
    exit /b 1
)

echo [OK] Executable : build\windows\Release\vlcad.exe
endlocal
