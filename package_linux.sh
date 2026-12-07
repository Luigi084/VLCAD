#!/usr/bin/env bash
# Fabrique l'AppImage de VLCAD (un seul fichier à donner aux testeurs Linux).
#   ./package_linux.sh
# 1. compile VLCAD et lance les tests (build_linux.sh) ;
# 2. rassemble vlcad, Qt, OpenCASCADE et leurs dépendances dans un AppDir (linuxdeploy + module Qt) ;
# 3. fabrique dist/VLCAD-<version>-x86_64.AppImage ;
# 4. vérifie que l'AppImage démarre (vlcad --selftest), sans quoi rien n'est livré.
# Les outils linuxdeploy sont téléchargés depuis GitHub au premier lancement (dossier tools/linux).
set -euo pipefail

info() { echo "[INFO] $*"; }
err()  { echo "[ERREUR] $*" >&2; exit 1; }

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT"
BUILD_DIR=build/linux
DIST="$ROOT/dist"
TOOLS="$ROOT/tools/linux"
ARCH="$(uname -m)"
[[ "$ARCH" == "x86_64" ]] || err "Architecture $ARCH non prise en charge (x86_64 uniquement)."

# --- 1. Compilation ---
# Garde-fou : si build_linux.sh a été remplacé par ce script (copie au mauvais nom), on boucherait à l'infini.
if [[ -n "${VLCAD_PACKAGING:-}" ]] || grep -q "Fabrique l'AppImage de VLCAD" build_linux.sh 2>/dev/null; then
    err "build_linux.sh contient le script de l'AppImage (fichier écrasé ?). Remettez le vrai build_linux.sh (archive vlcad-alpha), puis relancez."
fi
export VLCAD_PACKAGING=1
# Toujours relancer build_linux.sh (incrémental, quelques secondes si rien n'a changé) : l'AppImage contient
# ainsi la dernière version des sources, et seulement si tous les tests passent.
info "Compilation et tests (build_linux.sh)"
./build_linux.sh
VERSION_H="$BUILD_DIR/generated/core/Version.h"
[[ -f "$VERSION_H" ]] || err "Fichier de version introuvable ($VERSION_H) : relancez ./build_linux.sh"
LABEL="$(sed -n 's/.*VLCAD_VERSION_LABEL "\(.*\)".*/\1/p' "$VERSION_H")"
[[ -n "$LABEL" ]] || err "Version illisible dans $VERSION_H"
FILE_LABEL="$(echo "$LABEL" | sed 's/[^A-Za-z0-9.]\+/-/g; s/^-//; s/-$//')"
info "Version : $LABEL"

# --- 2. Outils (téléchargés une seule fois) ---
mkdir -p "$TOOLS"
fetch() {   # fetch <fichier> <url>
    local f="$TOOLS/$1"
    if [[ ! -x "$f" ]]; then
        info "Téléchargement de $1"
        if command -v curl >/dev/null; then curl -fL --retry 3 -o "$f.part" "$2" || err "Téléchargement impossible : $2"
        elif command -v wget >/dev/null; then wget -O "$f.part" "$2" || err "Téléchargement impossible : $2"
        else err "Ni curl ni wget : installez curl (sudo dnf install curl)."; fi
        mv "$f.part" "$f"
        chmod +x "$f"
    fi
}
fetch linuxdeploy-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy/releases/download/continuous/linuxdeploy-x86_64.AppImage
fetch linuxdeploy-plugin-qt-x86_64.AppImage \
    https://github.com/linuxdeploy/linuxdeploy-plugin-qt/releases/download/continuous/linuxdeploy-plugin-qt-x86_64.AppImage
# Pas besoin de FUSE sur le poste qui fabrique l'AppImage.
export APPIMAGE_EXTRACT_AND_RUN=1
# Pas de « strip » : celui fourni avec linuxdeploy est trop ancien pour les bibliothèques des distributions
# récentes (Fedora 44 : section .relr.dyn), et les bibliothèques des paquets sont déjà épurées.
export NO_STRIP=1
# patchelf récent : le module Qt embarque patchelf 0.15 (2022), linuxdeploy en fournit un plus récent (statique).
# On l'extrait une fois et on le donne aux deux outils (variable PATCHELF).
if [[ ! -x "$TOOLS/patchelf" ]]; then
    tmpx="$(mktemp -d)"
    (cd "$tmpx" && "$TOOLS/linuxdeploy-x86_64.AppImage" --appimage-extract usr/bin/patchelf >/dev/null 2>&1) || true
    [[ -x "$tmpx/squashfs-root/usr/bin/patchelf" ]] && cp "$tmpx/squashfs-root/usr/bin/patchelf" "$TOOLS/patchelf"
    rm -rf "$tmpx"
fi
if [[ -x "$TOOLS/patchelf" ]]; then
    export PATCHELF="$TOOLS/patchelf"
    info "patchelf : $("$PATCHELF" --version)"
fi
export PATH="$TOOLS:$PATH"

# qmake de Qt 6 : le module Qt de linuxdeploy s'en sert pour trouver les plugins Qt.
QMAKE_BIN=""
for q in qmake6 qmake-qt6 /usr/lib64/qt6/bin/qmake /usr/lib/qt6/bin/qmake /usr/lib/x86_64-linux-gnu/qt6/bin/qmake; do
    if command -v "$q" >/dev/null 2>&1; then QMAKE_BIN="$(command -v "$q")"; break; fi
done
[[ -n "$QMAKE_BIN" ]] || err "qmake de Qt 6 introuvable. Fedora : sudo dnf install qt6-qtbase-devel   Ubuntu : sudo apt install qmake6"
export QMAKE="$QMAKE_BIN"
info "qmake : $QMAKE"

# --- 3. AppDir ---
APPDIR="$DIST/AppDir"
rm -rf "$APPDIR"
mkdir -p "$APPDIR" "$DIST"
mkdir -p "$APPDIR/usr/share/doc/vlcad"
# Module TLS de Qt (https / wss des assistants IA) : copié d'office, linuxdeploy y ajoute ses dépendances.
# Le module OpenSSL charge libssl du système à l'exécution (présente sur toutes les distributions courantes).
QT_PLUGIN_DIR="$("$QMAKE" -query QT_INSTALL_PLUGINS 2>/dev/null || true)"
if [[ -d "$QT_PLUGIN_DIR/tls" ]]; then
    mkdir -p "$APPDIR/usr/plugins/tls"
    cp "$QT_PLUGIN_DIR"/tls/*.so "$APPDIR/usr/plugins/tls/"
    info "Module TLS de Qt : $(ls "$APPDIR/usr/plugins/tls" | tr '\n' ' ')"
else
    info "ATTENTION : module TLS de Qt introuvable ($QT_PLUGIN_DIR/tls) : https indisponible dans l'AppImage"
fi
cp LICENSE NOTICE.md THIRD_PARTY.md "$APPDIR/usr/share/doc/vlcad/" 2>/dev/null || true
DESKTOP="$DIST/vlcad.desktop"
cat > "$DESKTOP" <<EOF
[Desktop Entry]
Type=Application
Name=VLCAD
GenericName=CAO mécanique
Comment=Concevoir, modéliser, produire
Exec=vlcad %F
Icon=vlcad
Terminal=false
Categories=Graphics;3DGraphics;
MimeType=model/step;
EOF
ICON="$DIST/vlcad.png"
cp src/resources/icons/vlcad.png "$ICON"   # 256 x 256

# xcb : la vue 3D passe par X11/XWayland ; offscreen : pour l'auto-test sans écran.
export EXTRA_PLATFORM_PLUGINS="libqoffscreen.so"
OUT="$DIST/VLCAD-$FILE_LABEL-x86_64.AppImage"
rm -f "$OUT"
export LDAI_OUTPUT="$OUT"     # nom du fichier produit (module appimage de linuxdeploy)
export OUTPUT="$OUT"
export LINUXDEPLOY_OUTPUT_VERSION="$FILE_LABEL"
LOG="$DIST/linuxdeploy.log"
info "Assemblage de l'AppImage (journal : dist/linuxdeploy.log)"
if ! linuxdeploy-x86_64.AppImage --appdir "$APPDIR" \
        --executable "$BUILD_DIR/vlcad" \
        --desktop-file "$DESKTOP" \
        --icon-file "$ICON" \
        --plugin qt \
        --output appimage >"$LOG" 2>&1; then
    tail -30 "$LOG" >&2
    err "linuxdeploy a échoué : voir dist/linuxdeploy.log"
fi
# Selon la version de linuxdeploy, le fichier peut être créé dans le dossier courant.
if [[ ! -f "$OUT" ]]; then
    produced="$(ls -t ./*.AppImage 2>/dev/null | head -1 || true)"
    [[ -n "$produced" ]] && mv "$produced" "$OUT"
fi
[[ -f "$OUT" ]] || err "AppImage non produite : voir dist/linuxdeploy.log"
chmod +x "$OUT"

# --- 4. Auto-test de l'AppImage elle-même ---
REPORT="$DIST/autotest-linux.txt"
rm -f "$REPORT"
TESTLOG="$DIST/autotest-linux.log"
set +e
env -u LD_LIBRARY_PATH -u QT_PLUGIN_PATH QT_QPA_PLATFORM=offscreen "$OUT" --selftest "$REPORT" >"$TESTLOG" 2>&1
rc=$?
set -e
[[ -f "$REPORT" ]] && sed 's/^/    /' "$REPORT"
if [[ $rc -ne 0 ]]; then
    echo "----- sortie de l'auto-test (dist/autotest-linux.log) -----" >&2
    grep -v '^\*\*\*\*\|^$' "$TESTLOG" | tail -25 >&2 || true
    echo "----- bibliothèques introuvables dans l'AppDir (ldd) -----" >&2
    LD_LIBRARY_PATH="$APPDIR/usr/lib" ldd "$APPDIR/usr/bin/vlcad" 2>&1 | grep -i "not found\|introuvable" >&2 || echo "(aucune)" >&2
    err "Auto-test de l'AppImage échoué (code $rc). Envoyez la sortie ci-dessus, dist/autotest-linux.log et dist/linuxdeploy.log"
fi
rm -rf "$APPDIR" "$DESKTOP" "$ICON"

size="$(du -h "$OUT" | cut -f1)"
echo
echo "[OK] AppImage : $OUT ($size)"
echo "     À donner au testeur. Une seule fois : clic droit > Propriétés > « Exécutable »"
echo "     (ou chmod +x), puis double-clic pour lancer VLCAD."
