#!/usr/bin/env bash
# Compilation de VLCAD sous Linux (Fedora KDE, Ubuntu / Debian) avec les paquets du système.
# Usage : ./build_linux.sh            (Release, dans build/linux)
#         ./build_linux.sh --debug    (Debug, dans build/linux-debug)
set -euo pipefail
cd "$(dirname "$0")"

BUILD_TYPE=Release
BUILD_DIR=build/linux
if [[ "${1:-}" == "--debug" ]]; then BUILD_TYPE=Debug; BUILD_DIR=build/linux-debug; fi

err() { echo "[ERREUR] $*" >&2; exit 1; }
info() { echo "[INFO] $*"; }

suggest_packages() {
    if command -v dnf >/dev/null 2>&1; then
        echo "  sudo dnf install cmake ninja-build gcc-c++ qt6-qtbase-devel opencascade-devel zlib-devel"
    elif command -v apt-get >/dev/null 2>&1; then
        echo "  sudo apt install cmake ninja-build g++ qt6-base-dev libxkbcommon-dev libtbb-dev libfreeimage-dev libfontconfig-dev zlib1g-dev \\"
        echo "       libocct-foundation-dev libocct-modeling-data-dev libocct-modeling-algorithms-dev \\"
        echo "       libocct-data-exchange-dev libocct-ocaf-dev libocct-visualization-dev occt-misc"
    else
        echo "  Installez CMake, Ninja, un compilateur C++20, Qt 6 (Widgets) et OpenCASCADE (paquets -devel)."
    fi
}

command -v cmake >/dev/null 2>&1 || { echo "[ERREUR] CMake introuvable. Paquets à installer :"; suggest_packages; exit 1; }
command -v c++ >/dev/null 2>&1 || { echo "[ERREUR] Compilateur C++ introuvable. Paquets à installer :"; suggest_packages; exit 1; }
GENERATOR=()
if command -v ninja >/dev/null 2>&1; then GENERATOR=(-G Ninja); fi

info "Configuration ($BUILD_TYPE) dans $BUILD_DIR"
if ! cmake -S . -B "$BUILD_DIR" "${GENERATOR[@]}" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"; then
    echo "[ERREUR] Échec de la configuration : Qt 6 ou OpenCASCADE introuvable ? Paquets à installer :"
    suggest_packages
    exit 1
fi

info "Compilation"
cmake --build "$BUILD_DIR" --parallel || err "Échec de la compilation."

info "Tests"
QT_QPA_PLATFORM=offscreen ctest --test-dir "$BUILD_DIR" --output-on-failure --timeout 600 || err "Des tests ont échoué."

echo "[OK] Exécutable : $BUILD_DIR/vlcad"
echo "     Sous Wayland, VLCAD passe automatiquement par XWayland pour la vue 3D."
