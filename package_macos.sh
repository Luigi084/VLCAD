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

# Fichiers Mach-O de l'application (exécutable, bibliothèques, plugins).
machos() {
    find "$APP" -type f | while read -r f; do
        if file -b "$f" | grep -q "Mach-O"; then echo "$f"; fi
    done
}

info "Nettoyage des chemins de recherche absolus (dossier de compilation, vcpkg)"
while read -r f; do
    otool -l "$f" | awk '/cmd LC_RPATH/{r=1} r&&/ path /{print $2; r=0}' | while read -r rp; do
        if [[ "$rp" == /* ]]; then install_name_tool -delete_rpath "$rp" "$f" 2>/dev/null || true; fi
    done
done < <(machos)
# L'exécutable doit chercher les bibliothèques dans Contents/Frameworks.
EXE="$APP/Contents/MacOS/VLCAD"
if ! otool -l "$EXE" | grep -q "@executable_path/../Frameworks"; then
    install_name_tool -add_rpath "@executable_path/../Frameworks" "$EXE"
fi

info "Contrôle des dépendances"
while read -r f; do
    # Première ligne d'otool -L : le fichier lui-même ; ensuite ses dépendances.
    otool -L "$f" | tail -n +2 | awk '{print $1}' | while read -r dep; do
        case "$dep" in
            /System/*|/usr/lib/*) ;;
            @executable_path/*|@loader_path/*) ;;
            @rpath/*)
                name="${dep#@rpath/}"
                [[ -e "$APP/Contents/Frameworks/$name" ]] || { echo "  $f -> $dep : absent de Contents/Frameworks"; echo BAD; } ;;
            *) echo "  $f -> $dep : chemin hors de l'application"; echo BAD ;;
        esac
    done
done < <(machos) > "$OUT/dependances.txt"
if grep -q '^BAD$' "$OUT/dependances.txt"; then
    grep -v '^BAD$' "$OUT/dependances.txt" >&2
    err "Dépendances non embarquées (voir ci-dessus)."
fi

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
