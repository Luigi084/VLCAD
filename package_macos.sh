#!/usr/bin/env bash
# Fabrique une VLCAD.app autonome pour UNE architecture (arm64 ou x86_64) :
# 1. compile et teste (build_macos.sh) ;
# 2. copie Qt, OpenCASCADE et leurs dépendances dans l'application (macdeployqt) ;
# 3. vérifie qu'aucune bibliothèque n'est cherchée hors de l'application ou du système ;
# 4. signe l'application (signature « ad hoc », indispensable pour démarrer sur Apple Silicon) ;
# 5. vérifie qu'elle démarre (VLCAD --selftest) sans le dossier vcpkg, sans quoi rien n'est livré.
# Résultat : dist/VLCAD-<arch>.app.tar.gz (fusionné ensuite en application universelle par package_macos_universal.sh).
# Usage : VCPKG_ROOT=~/vcpkg ./package_macos.sh [arm64|x86_64]
set -euo pipefail
cd "$(dirname "$0")"

err() { echo "[ERREUR] $*" >&2; exit 1; }
info() { echo "[INFO] $*"; }

ARCH="${1:-$(uname -m)}"
case "$ARCH" in
    arm64) TRIPLET=arm64-osx-vlcad ;;
    x86_64) TRIPLET=x64-osx-vlcad ;;
    *) err "Architecture inconnue : $ARCH" ;;
esac

info "Compilation et tests (build_macos.sh $ARCH)"
./build_macos.sh "$ARCH"

VCPKG_LIB="$PWD/vcpkg_installed/$TRIPLET/lib"
MACDEPLOYQT="$PWD/vcpkg_installed/$TRIPLET/tools/Qt6/bin/macdeployqt"
[[ -x "$MACDEPLOYQT" ]] || err "macdeployqt introuvable : $MACDEPLOYQT"

OUT="dist/macos-$ARCH"
APP="$OUT/VLCAD.app"
rm -rf "$OUT"
mkdir -p "$OUT"
cp -R "build/macos-$ARCH/VLCAD.app" "$APP"

info "Bibliothèques et plugins Qt dans l'application (macdeployqt)"
"$MACDEPLOYQT" "$APP" -always-overwrite -libpath="$VCPKG_LIB" -verbose=1 || err "macdeployqt a échoué."

# Module TLS de Qt (https / wss des assistants IA) : macdeployqt ne le copie pas avec le Qt de vcpkg, et sans lui
# l'autotest échoue (« module tls de Qt absent »). Copié d'office, comme sous Linux et Windows ;
# fix_bundle.py règle ensuite ses références (QtNetwork, libssl, libcrypto) comme pour les autres plugins.
QT_PLUGIN_DIR="$PWD/vcpkg_installed/$TRIPLET/Qt6/plugins"
compgen -G "$QT_PLUGIN_DIR/tls/*.dylib" >/dev/null || err "Module TLS de Qt introuvable : $QT_PLUGIN_DIR/tls"
mkdir -p "$APP/Contents/PlugIns/tls"
cp -f "$QT_PLUGIN_DIR"/tls/*.dylib "$APP/Contents/PlugIns/tls/"
info "Module TLS de Qt : $(ls "$APP/Contents/PlugIns/tls" | tr '\n' ' ')"

# Relevé avant correction (utile au diagnostic dans le journal de GitHub Actions).
info "Après macdeployqt : contenu de Contents/Frameworks"
ls -la "$APP/Contents/Frameworks" | sed 's/^/    /'

# vcpkg fournit Qt en .dylib : macdeployqt laisse des références incohérentes (plugins vers @rpath/libQt6Core.6.dylib,
# copie sous libQt6Core.6.12.0.dylib…). tools/macos/fix_bundle.py garde une seule copie de chaque bibliothèque,
# met toutes les références en @rpath/<fichier présent>, règle les chemins de recherche, retire les chemins
# absolus, puis vérifie que tout se résout dans l'application (sinon : erreur, rien n'est livré).
info "Références et chemins de recherche (tools/macos/fix_bundle.py)"
python3 tools/macos/fix_bundle.py "$APP" "$VCPKG_LIB" || err "Dépendances non embarquées (voir ci-dessus)."
EXE="$APP/Contents/MacOS/VLCAD"
info "Dépendances de l'exécutable et du plugin Cocoa"
otool -L "$EXE" | sed 's/^/    /'
otool -L "$APP/Contents/PlugIns/platforms/libqcocoa.dylib" | sed 's/^/    /'

# Licence (GNU GPL v3) et licences des bibliothèques, fournies avec le programme comme sous Windows et Linux.
mkdir -p "$APP/Contents/Resources"
cp LICENSE NOTICE.md THIRD_PARTY.md "$APP/Contents/Resources/" || err "Fichiers de licence introuvables."

info "Signature ad hoc"
codesign --force --deep --sign - "$APP" || err "Signature impossible."
codesign --verify --deep --strict "$APP" || err "Signature invalide."

info "Autotest sans le dossier vcpkg (l'application doit être autonome)"
mv vcpkg_installed vcpkg_installed.hidden
trap 'mv vcpkg_installed.hidden vcpkg_installed 2>/dev/null || true' EXIT
set +e
"$EXE" --selftest "$OUT/selftest.txt"
code=$?
set -e
mv vcpkg_installed.hidden vcpkg_installed
trap - EXIT
cat "$OUT/selftest.txt" 2>/dev/null || true
[[ $code -eq 0 ]] || err "L'autotest a échoué (code $code) : rien n'est livré."

file "$EXE"
( cd "$OUT" && tar -czf "../VLCAD-$ARCH.app.tar.gz" VLCAD.app )
info "Prêt : dist/VLCAD-$ARCH.app.tar.gz"
