#!/usr/bin/env bash
# Compilation de VLCAD sous macOS (une architecture), avec vcpkg (Qt 6, OpenCASCADE, zlib), puis tests.
# Usage : VCPKG_ROOT=~/vcpkg ./build_macos.sh [arm64|x86_64]      (défaut : architecture de la machine)
# Résultat : build/macos-<arch>/VLCAD.app (non autonome : voir package_macos.sh pour l'application à livrer).
#
# Qt et OpenCASCADE sont compilés par vcpkg pour macOS 14.4 minimum (triplets/<arch>-osx-vlcad.cmake) :
# la première compilation prend une à deux heures, ensuite le cache binaire de vcpkg est réutilisé.
set -euo pipefail
cd "$(dirname "$0")"

err() { echo "[ERREUR] $*" >&2; exit 1; }
info() { echo "[INFO] $*"; }

ARCH="${1:-$(uname -m)}"
case "$ARCH" in
    arm64) TRIPLET=arm64-osx-vlcad ;;
    x86_64) TRIPLET=x64-osx-vlcad ;;
    *) err "Architecture inconnue : $ARCH (arm64 ou x86_64)" ;;
esac
[[ "$(uname -s)" == "Darwin" ]] || err "Ce script est pour macOS."
[[ -n "${VCPKG_ROOT:-}" && -f "$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" ]] \
    || err "VCPKG_ROOT doit désigner un vcpkg installé (git clone https://github.com/microsoft/vcpkg ; ./vcpkg/bootstrap-vcpkg.sh)."
command -v cmake >/dev/null || err "CMake introuvable (brew install cmake)."
command -v ninja >/dev/null || err "Ninja introuvable (brew install ninja)."
# Outils dont certaines bibliothèques de vcpkg ont besoin pour se compiler.
for t in pkg-config autoconf automake libtool; do
    command -v "$t" >/dev/null || info "Conseillé pour vcpkg : brew install $t"
done

BUILD_DIR="build/macos-$ARCH"
info "Configuration ($ARCH, triplet $TRIPLET, macOS 14.4 minimum) dans $BUILD_DIR"
cmake -S . -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_TOOLCHAIN_FILE="$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" \
    -DVCPKG_OVERLAY_TRIPLETS="$PWD/triplets" \
    -DVCPKG_TARGET_TRIPLET="$TRIPLET" \
    -DVCPKG_HOST_TRIPLET="$TRIPLET" \
    -DVCPKG_INSTALLED_DIR="$PWD/vcpkg_installed" \
    -DCMAKE_OSX_ARCHITECTURES="$ARCH" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET=14.4 \
    || err "Échec de la configuration (voir le journal ci-dessus ; journaux vcpkg dans $VCPKG_ROOT/buildtrees)."

info "Compilation"
cmake --build "$BUILD_DIR" --parallel || err "Échec de la compilation."

info "Tests"
# Plateforme Qt « offscreen » : les tests n'ouvrent pas de fenêtre.
QT_QPA_PLATFORM=offscreen ctest --test-dir "$BUILD_DIR" --output-on-failure --timeout 600 || err "Des tests ont échoué."

[[ -x "$BUILD_DIR/VLCAD.app/Contents/MacOS/VLCAD" ]] || err "VLCAD.app introuvable dans $BUILD_DIR."
file "$BUILD_DIR/VLCAD.app/Contents/MacOS/VLCAD"
info "Compilé et testé : $BUILD_DIR/VLCAD.app ($ARCH)"
