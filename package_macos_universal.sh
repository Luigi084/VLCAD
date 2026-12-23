#!/usr/bin/env bash
# Assemble l'application universelle (Apple Silicon + Intel) et l'image disque à distribuer.
# Entrée : dist/VLCAD-arm64.app.tar.gz et dist/VLCAD-x86_64.app.tar.gz (package_macos.sh sur chaque type de Mac).
# Si une seule des deux est là (machines Apple Silicon de GitHub indisponibles, par exemple), l'image disque est
# faite avec celle-là seule : dist/VLCAD-<version>-macos-<arch>.dmg (une application Intel tourne aussi sur Apple
# Silicon par Rosetta 2), avec un avertissement.
# 1. fusionne les deux applications (tools/macos/make_universal.py, lipo) ;
# 2. vérifie que chaque binaire contient bien arm64 ET x86_64 ;
# 3. signe (ad hoc) et vérifie la signature ;
# 4. autotest en arm64 et, si Rosetta est présent, en x86_64 ;
# 5. fabrique dist/VLCAD-<version>-macos-universal.dmg (glisser VLCAD dans Applications), puis relance
#    l'autotest depuis l'image montée.
set -euo pipefail
cd "$(dirname "$0")"

err() { echo "[ERREUR] $*" >&2; exit 1; }
info() { echo "[INFO] $*"; }

VERSION=$(sed -n 's/^project(VLCAD VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)
[[ -n "$VERSION" ]] || err "Version introuvable dans CMakeLists.txt"
W=dist/universal
rm -rf "$W"
present=()
for a in arm64 x86_64; do
    if [[ -f "dist/VLCAD-$a.app.tar.gz" ]]; then
        mkdir -p "$W/$a"
        tar -xzf "dist/VLCAD-$a.app.tar.gz" -C "$W/$a"
        present+=("$a")
    fi
done
[[ ${#present[@]} -gt 0 ]] || err "Aucune application macOS (dist/VLCAD-arm64.app.tar.gz, dist/VLCAD-x86_64.app.tar.gz)."

if [[ ${#present[@]} -eq 2 ]]; then
    KIND=universal
    info "Fusion arm64 + x86_64"
    python3 tools/macos/make_universal.py "$W/arm64/VLCAD.app" "$W/x86_64/VLCAD.app" "$W/VLCAD.app" || err "Fusion impossible."
    APP="$W/VLCAD.app"
    info "Contrôle : chaque binaire contient les deux architectures"
    n=0
    while read -r f; do
        archs=$(lipo -archs "$f")
        [[ "$archs" == *arm64* && "$archs" == *x86_64* ]] || err "$f : architectures « $archs »"
        n=$((n + 1))
    done < <(find "$APP" -type f -exec sh -c 'file -b "$1" | grep -q "Mach-O" && echo "$1"' _ {} \;)
    info "$n binaires universels (arm64 + x86_64)."
else
    KIND=${present[0]}
    missing=arm64; [[ $KIND == arm64 ]] && missing=x86_64
    echo "::warning title=macOS ${KIND} seulement::La version macOS ${missing} manque (job annulé ou en échec) : image disque ${KIND} seule."
    APP="$W/$KIND/VLCAD.app"
    info "Contrôle : chaque binaire contient $KIND"
    n=0
    while read -r f; do
        archs=$(lipo -archs "$f")
        [[ "$archs" == *"$KIND"* ]] || err "$f : architectures « $archs »"
        n=$((n + 1))
    done < <(find "$APP" -type f -exec sh -c 'file -b "$1" | grep -q "Mach-O" && echo "$1"' _ {} \;)
    info "$n binaires $KIND."
fi
EXE="$APP/Contents/MacOS/VLCAD"
lipo -info "$EXE"

info "Signature ad hoc"
codesign --force --deep --sign - "$APP" || err "Signature impossible."
codesign --verify --deep --strict "$APP" || err "Signature invalide."

selftest() {   # $1 : préfixe (vide ou « arch -x86_64 »), $2 : application, $3 : rapport
    set +e
    $1 "$2/Contents/MacOS/VLCAD" --selftest "$3"
    local c=$?
    set -e
    cat "$3" 2>/dev/null || true
    return $c
}

HOST=$(uname -m)
if [[ $KIND == universal || $KIND == "$HOST" || $KIND == x86_64 ]]; then
    info "Autotest natif ($HOST)"
    selftest "" "$APP" "$W/selftest-native.txt" || err "Autotest natif en échec."
else
    echo "::warning title=Autotest arm64 sur Mac Intel::Application arm64 non lancée ici (elle a été testée sur Mac Apple Silicon)."
fi
if [[ $HOST == arm64 && $KIND != arm64 ]] && arch -x86_64 /usr/bin/true 2>/dev/null; then
    info "Autotest Intel (x86_64, via Rosetta)"
    selftest "arch -x86_64" "$APP" "$W/selftest-x86_64.txt" || err "Autotest x86_64 en échec."
    grep -q "Architecture : 64 bits" "$W/selftest-x86_64.txt" || err "Rapport x86_64 incomplet."
elif [[ $HOST == arm64 && $KIND != arm64 ]]; then
    echo "::warning title=Rosetta absent::Autotest x86_64 de l'application universelle non exécuté (la version x86_64 seule a été testée sur Mac Intel)."
elif [[ $HOST == x86_64 && $KIND == universal ]]; then
    echo "::notice title=Partie arm64::Partie arm64 de l'application universelle non lancée sur ce Mac Intel (testée sur Mac Apple Silicon)."
fi

info "Image disque"
DMG="dist/VLCAD-$VERSION-macos-$KIND.dmg"
STAGE="$W/dmg"
mkdir -p "$STAGE"
cp -R "$APP" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
rm -f "$DMG"
# hdiutil échoue parfois sur les machines de GitHub (« Resource busy ») : jusqu'à 3 essais.
for essai in 1 2 3; do
    if hdiutil create -volname "VLCAD $VERSION" -srcfolder "$STAGE" -ov -format UDZO "$DMG"; then break; fi
    [[ $essai -lt 3 ]] || err "hdiutil create a échoué 3 fois."
    info "hdiutil create a échoué (essai $essai), nouvel essai dans 15 s"
    rm -f "$DMG"
    sleep 15
done

info "Autotest depuis l'image montée"
MNT="$W/mnt"
mkdir -p "$MNT"
hdiutil attach "$DMG" -nobrowse -readonly -mountpoint "$MNT" >/dev/null || err "Image disque illisible."
code=0
if [[ $KIND != arm64 || $HOST == arm64 ]]; then
    set +e
    selftest "" "$MNT/VLCAD.app" "$W/selftest-dmg.txt"
    code=$?
    set -e
fi
hdiutil detach "$MNT" >/dev/null || hdiutil detach -force "$MNT" >/dev/null || true
[[ $code -eq 0 ]] || err "L'application de l'image disque ne démarre pas."

ls -l "$DMG"
info "Prêt : $DMG"
