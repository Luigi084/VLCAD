#!/usr/bin/env bash
# Notice d'utilisation en PDF, français et anglais (bêta 0.15).
#
#   tools/notice/make_notice.sh <vlcad> <dossier de sortie>
#
# 1. Captures d'écran : « vlcad --capture-notice » dans chaque langue, sur un écran virtuel (Xvfb) si aucun écran
#    n'est ouvert ; 2. PDF : tools/notice/build_notice.py (Markdown docs/notice/<langue>.md + captures).
# Produit <sortie>/VLCAD-Notice-fr.pdf et <sortie>/VLCAD-Manual-en.pdf.
# Dépendances : Xvfb (xvfb-run), python3 avec markdown et weasyprint, polices DejaVu.
set -euo pipefail
VLCAD="$(realpath "$1")"
OUT="$(realpath -m "$2")"
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$OUT"
export QT_QPA_PLATFORM=xcb
export XDG_RUNTIME_DIR="$WORK/run" && mkdir -p "$XDG_RUNTIME_DIR" && chmod 700 "$XDG_RUNTIME_DIR"
export HOME="$WORK/home" && mkdir -p "$HOME"   # réglages neufs : même rendu à chaque fois
capture() {
    local lang="$1"
    if [[ -n "${DISPLAY:-}" ]]; then
        "$VLCAD" --no-splash --lang="$lang" --capture-notice="$WORK/$lang"
    else
        xvfb-run -a -s "-screen 0 1600x1000x24" "$VLCAD" --no-splash --lang="$lang" --capture-notice="$WORK/$lang"
    fi
}
for lang in fr en; do
    echo "== Captures ($lang)"
    capture "$lang"
done
python3 "$ROOT/tools/notice/build_notice.py" --lang fr --images "$WORK/fr" --out "$OUT/VLCAD-Notice-fr.pdf"
python3 "$ROOT/tools/notice/build_notice.py" --lang en --images "$WORK/en" --out "$OUT/VLCAD-Manual-en.pdf"
