#!/usr/bin/env python3
"""Jeu d'icônes VLCAD (ruban) : SVG dessinés ici, rendus en PNG pour les thèmes sombre et clair.

    python3 tools/icons/make_icons.py      (nécessite rsvg-convert : paquet librsvg2-bin / librsvg2-tools)

Produit src/resources/icons/ribbon/{dark,light}/<nom>.png (32 px) et <nom>@2x.png (64 px),
plus src/resources/icons.qrc. Les SVG sources sont écrits dans tools/icons/svg/ (pour retouche).
Style : grille 32 x 32, trait 2 px arrondi, une couleur de trait (S), un bleu VLCAD (A),
un aplat clair (F) et un orange pour les actions destructives / d'alerte (W).
"""
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SVG_DIR = os.path.join(ROOT, "tools", "icons", "svg")
OUT = os.path.join(ROOT, "src", "resources", "icons", "ribbon")

THEMES = {
    "dark": {"S": "#d7dde5", "A": "#3b9cff", "F": "#3b9cff55", "W": "#ff9a3c", "G": "#8a96a6"},
    "light": {"S": "#2b3440", "A": "#0b6fd6", "F": "#0b6fd633", "W": "#e07000", "G": "#7a8696"},
}

# ---------------------------------------------------------------- briques

def L(*pts, c="S", w=2):
    d = " ".join(("M" if i == 0 else "L") + f"{x} {y}" for i, (x, y) in enumerate(pts))
    return f'<path d="{d}" fill="none" stroke="{{{c}}}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'

def P(d, c="S", w=2, fill="none"):
    f = fill if fill == "none" else "{" + fill + "}"
    return f'<path d="{d}" fill="{f}" stroke="{{{c}}}" stroke-width="{w}" stroke-linecap="round" stroke-linejoin="round"/>'

def poly(pts, c="S", fill="none", w=2):
    d = "M" + " L".join(f"{x} {y}" for x, y in pts) + " Z"
    return P(d, c, w, fill)

def circ(cx, cy, r, c="S", fill="none", w=2):
    f = fill if fill == "none" else "{" + fill + "}"
    return f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="{f}" stroke="{{{c}}}" stroke-width="{w}"/>'

def dot(cx, cy, r=2.2, c="A"):
    return f'<circle cx="{cx}" cy="{cy}" r="{r}" fill="{{{c}}}"/>'

def rect(x, y, w, h, c="S", fill="none", rx=1.5, sw=2):
    f = fill if fill == "none" else "{" + fill + "}"
    return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{f}" stroke="{{{c}}}" stroke-width="{sw}"/>'

def text(x, y, s, c="A", size=9, weight="bold"):
    return (f'<text x="{x}" y="{y}" font-family="DejaVu Sans, Arial, sans-serif" font-size="{size}" '
            f'font-weight="{weight}" fill="{{{c}}}" text-anchor="middle">{s}</text>')

def cube(cx=16, cy=17, s=9, top="F", c="S", fill_side=None):
    """Cube isométrique centré : renvoie les 3 faces."""
    h = s * 0.58
    t = [(cx, cy - s), (cx + s, cy - s + h), (cx, cy - s + 2 * h), (cx - s, cy - s + h)]
    l = [(cx - s, cy - s + h), (cx, cy - s + 2 * h), (cx, cy + s), (cx - s, cy + s - h)]
    r = [(cx + s, cy - s + h), (cx, cy - s + 2 * h), (cx, cy + s), (cx + s, cy + s - h)]
    out = poly(t, c, top)
    out += poly(l, c, fill_side or "none")
    out += poly(r, c)
    return out

def plus(x, y, s=4, c="A"):
    return L((x - s, y), (x + s, y), c=c, w=2.4) + L((x, y - s), (x, y + s), c=c, w=2.4)

def arrow(x1, y1, x2, y2, c="A", w=2, head=4):
    import math
    a = math.atan2(y2 - y1, x2 - x1)
    hx1 = x2 - head * math.cos(a - 0.5); hy1 = y2 - head * math.sin(a - 0.5)
    hx2 = x2 - head * math.cos(a + 0.5); hy2 = y2 - head * math.sin(a + 0.5)
    return L((x1, y1), (x2, y2), c=c, w=w) + L((round(hx1, 2), round(hy1, 2)), (x2, y2), (round(hx2, 2), round(hy2, 2)), c=c, w=w)

def page(x=7, y=4, w=18, h=24, c="S"):
    return P(f"M{x} {y} H{x + w - 6} L{x + w} {y + 6} V{y + h} H{x} Z", c) + L((x + w - 6, y), (x + w - 6, y + 6), (x + w, y + 6), c=c)

def grid_bg():
    out = ""
    for i in (8, 16, 24):
        out += L((4, i), (28, i), c="G", w=0.8) + L((i, 4), (i, 28), c="G", w=0.8)
    return out

# ---------------------------------------------------------------- icônes

ICONS = {}

def icon(name):
    def deco(f):
        ICONS[name] = f()
        return f
    return deco

# Fichier
@icon("nouveau")
def _(): return page() + plus(22, 23, 4)
@icon("ouvrir")
def _(): return P("M4 9 V25 H24 L28 13 H10 L6 25", "S") + P("M4 9 H11 L13 11 H22 V13", "S") + P("M10 13 H28 L24 25 H6 Z", "A", 2, "F")
@icon("enregistrer")
def _(): return P("M5 5 H23 L27 9 V27 H5 Z", "S") + rect(10, 5, 11, 7, "S", rx=0.5) + rect(9, 17, 14, 10, "A", "F", rx=0.5)
@icon("enregistrer-sous")
def _(): return P("M5 5 H21 L25 9 V18", "S") + P("M5 5 V27 H16", "S") + rect(9, 5, 10, 6, "S", rx=0.5) + P("M18 27 L19 23 L27 15 L30 18 L22 26 Z", "A", 2, "F")
@icon("export-step")
def _(): return cube(13, 15, 8) + arrow(20, 21, 29, 21) + text(22.5, 31, "STEP", "A", 6)
@icon("export-stl")
def _(): return poly([(4, 24), (13, 6), (22, 24)], "S", "F") + L((13, 6), (13, 24)) + L((4, 24), (13, 17), (22, 24)) + arrow(20, 21, 29, 21) + text(24, 31, "STL", "A", 6)
@icon("annuler")
def _(): return P("M10 8 L5 13 L10 18", "A", 2.4) + P("M5 13 H19 A7 7 0 0 1 19 27 H12", "S", 2.4)
@icon("retablir")
def _(): return P("M22 8 L27 13 L22 18", "A", 2.4) + P("M27 13 H13 A7 7 0 0 0 13 27 H20", "S", 2.4)

# Mode / vue
@icon("mode-3d")
def _(): return cube(16, 16, 11)
@icon("mode-esquisse")
def _(): return grid_bg() + L((6, 24), (14, 8), (26, 18), c="A", w=2.4) + dot(6, 24) + dot(14, 8) + dot(26, 18)
@icon("vue-eclatee")
def _():
    return (cube(16, 16, 5) + cube(6.5, 8.5, 3.6, "none") + cube(25.5, 8.5, 3.6, "none") +
            cube(6.5, 25.5, 3.6, "none") + cube(25.5, 25.5, 3.6, "none") +
            L((11, 12), (9, 10.5), c="A", w=1.4) + L((21, 12), (23, 10.5), c="A", w=1.4) +
            L((11, 20.5), (9, 22), c="A", w=1.4) + L((21, 20.5), (23, 22), c="A", w=1.4))
@icon("ajuster")
def _():
    return (L((4, 11), (4, 4), (11, 4)) + L((21, 4), (28, 4), (28, 11)) + L((28, 21), (28, 28), (21, 28)) +
            L((11, 28), (4, 28), (4, 21)) + cube(16, 16, 6.5))
@icon("vue-iso")
def _(): return cube(16, 16, 11, "none") + poly([(16, 5), (27, 11.4), (16, 17.8), (5, 11.4)], "A", "F")
@icon("vue-face")
def _(): return rect(7, 7, 18, 18, "A", "F", rx=0.5) + L((3, 28), (29, 28), c="G", w=1.2)
@icon("vue-dessus")
def _(): return poly([(16, 6), (28, 12), (16, 18), (4, 12)], "A", "F") + L((4, 12), (4, 20), (16, 26), (28, 20), (28, 12), c="G", w=1.2) + L((16, 18), (16, 26), c="G", w=1.2)
@icon("vue-droite")
def _(): return poly([(16, 9), (27, 4), (27, 22), (16, 27)], "A", "F") + L((16, 9), (5, 4), (5, 22), (16, 27), c="G", w=1.2)

# Esquisse
@icon("esquisse-plan")
def _(): return poly([(3, 20), (13, 13), (29, 13), (19, 20)], "S", "F") + L((9, 18), (14, 15.5), (22, 15.5), c="A", w=1.8) + plus(25, 26, 4)
@icon("esquisse-face")
def _(): return cube(13, 17, 10, "none") + poly([(9, 12.6), (13, 10.3), (17, 12.6), (13, 14.9)], "A", "none", 1.8) + dot(13, 12.6, 1.4) + plus(25, 26, 4)
@icon("esquisse-contour")
def _(): return cube(13, 17, 10, "none") + poly([(13, 7), (23, 12.8), (13, 18.6), (3, 12.8)], "A", "F", 2.4) + plus(26, 26, 4)
@icon("projection")
def _():
    return (cube(10, 10, 6, "F") + arrow(16, 14, 22, 18, "A", 1.8) + rect(18, 18, 11, 11, "S", rx=0.5) +
            L((20.5, 26.5), (20.5, 21), (26.5, 21), (26.5, 26.5), (20.5, 26.5), c="A", w=1.6))
@icon("selection")
def _(): return P("M8 4 V24 L13 19 L17 28 L21 26 L17 18 H24 Z", "S", 2, "F")
@icon("ligne")
def _(): return L((6, 26), (26, 6), c="S", w=2.4) + dot(6, 26, 3) + dot(26, 6, 3)
@icon("rectangle")
def _(): return rect(5, 9, 22, 14, "S", rx=0.5, sw=2.4) + dot(5, 9, 2.6) + dot(27, 23, 2.6)
@icon("cercle")
def _(): return circ(16, 16, 11, "S", w=2.4) + dot(16, 16, 2.2) + L((16, 16), (24, 8), c="A", w=1.4)
@icon("arc")
def _(): return P("M5 25 A13 13 0 0 1 27 17", "S", 2.4) + dot(5, 25, 2.6) + dot(27, 17, 2.6) + dot(16, 23, 1.6, "G")
@icon("conge")
def _(): return P("M5 27 V14 A9 9 0 0 1 14 5 H27", "S", 2.4) + P("M5 14 A9 9 0 0 1 14 5", "A", 3) + L((5, 5), (11, 11), c="G", w=1.2)
@icon("chanfrein")
def _(): return L((5, 27), (5, 13), (13, 5), (27, 5), c="S", w=2.4) + L((5, 13), (13, 5), c="A", w=3)
@icon("modifier")
def _(): return L((5, 22), (17, 22), c="G", w=1.4) + P("M7 27 L8 22 L22 8 L26 12 L12 26 Z", "S", 2, "F") + L((19, 11), (23, 15), c="A", w=1.6)
@icon("eclater-polylignes")
def _():
    return (L((4, 22), (11, 10), c="S", w=2.2) + P("M14 9 A7 7 0 0 1 22 15", "A", 2.2) + L((25, 18), (28, 26), c="S", w=2.2) +
            dot(4, 22, 1.8, "S") + dot(11, 10, 1.8, "S") + dot(14, 9) + dot(22, 15) + dot(25, 18, 1.8, "S") + dot(28, 26, 1.8, "S"))
@icon("grille")
def _(): return rect(4, 4, 24, 24, "S", rx=1) + grid_bg() + dot(16, 16, 2.6)
@icon("cotes")
def _():
    return (L((5, 26), (27, 26), c="S") + L((5, 21), (5, 29), c="G", w=1.2) + L((27, 21), (27, 29), c="G", w=1.2) +
            L((5, 26), (9, 24), c="S") + L((5, 26), (9, 28), c="S") + L((27, 26), (23, 24), c="S") + L((27, 26), (23, 28), c="S") +
            text(16, 19, "25", "A", 12))
@icon("import-dxf")
def _(): return page(4, 4, 17, 22) + text(12.5, 20, "DXF", "S", 6.5) + arrow(28, 16, 22, 22, "A", 2)
@icon("import-svg")
def _(): return page(4, 4, 17, 22) + P("M8 18 C10 10 14 10 16 18", "A", 1.8) + text(12.5, 25, "SVG", "S", 5.5) + arrow(28, 16, 22, 22, "A", 2)
@icon("export-dxf")
def _(): return page(4, 4, 17, 22) + text(12.5, 20, "DXF", "S", 6.5) + arrow(21, 22, 29, 15, "A", 2)
@icon("extruder")
def _():
    return (poly([(4, 24), (14, 29), (26, 23), (16, 18)], "A", "F") + L((4, 24), (4, 13), (16, 7), (26, 12), (26, 23), c="S") +
            L((4, 13), (14, 18), (26, 12), c="S") + L((14, 18), (14, 29), c="S") + arrow(29, 22, 29, 6, "A", 2))
@icon("revolution")
def _():
    return (L((16, 3), (16, 29), c="G", w=1.2) + P("M16 7 H22 V12 H25 V22 H16", "A", 2.2) +
            P("M8 22 A8 3 0 0 0 24 22", "S", 1.6) + P("M6 11 A10 3.2 0 0 1 26 11", "S", 1.6) + arrow(9, 12, 6, 11.4, "S", 1.6, 3))
@icon("quitter-esquisse")
def _(): return grid_bg() + L((6, 24), (14, 10), (20, 18), c="G", w=1.6) + P("M18 6 H27 V27 H18", "S") + arrow(11, 16, 25, 16, "A", 2.4)

# Fonctions
@icon("boite")
def _(): return cube(16, 16, 11, "F")
@icon("cylindre")
def _():
    return (P("M6 9 V23 A10 4 0 0 0 26 23 V9", "S") + f'<ellipse cx="16" cy="9" rx="10" ry="4" fill="{{F}}" stroke="{{S}}" stroke-width="2"/>')
@icon("eclater-piece")
def _(): return cube(10, 11, 6, "F") + cube(22, 21, 6, "F") + L((15, 18), (17, 14), c="W", w=1.6) + L((14, 14), (18, 18), c="W", w=1.6)
@icon("supprimer")
def _(): return P("M8 9 L9.5 27 H22.5 L24 9", "S") + L((5, 9), (27, 9)) + P("M12 9 V5 H20 V9", "S") + L((13, 13), (13.5, 23), c="W") + L((19, 13), (18.5, 23), c="W")

# Édition directe
@icon("longueur")
def _():
    return (rect(4, 11, 14, 10, "S", "F", rx=0.5) + P("M18 11 H25 V21 H18", "A", 2, "none") +
            L((18, 11), (18, 21), c="S", w=1) + arrow(20, 27, 28, 27, "A", 1.8, 3) + L((18, 24), (18, 30), c="G", w=1))
@icon("trou-diametre")
def _(): return rect(4, 4, 24, 24, "S", "F", rx=2) + circ(16, 16, 7, "S") + arrow(16, 16, 22.5, 12.5, "A", 1.8, 3) + arrow(16, 16, 9.5, 19.5, "A", 1.8, 3)
@icon("trou-deplacer")
def _():
    return (rect(4, 4, 24, 24, "S", "F", rx=2) + circ(10, 21, 4, "G", w=1.4) + circ(21, 11, 4, "S") +
            arrow(13, 18, 18, 13.5, "A", 2, 3))
@icon("arrondi-rayon")
def _():
    return (P("M4 28 V16 A12 12 0 0 1 16 4 H28", "S", 2) + P("M4 16 A12 12 0 0 1 16 4", "A", 3) +
            dot(16, 16, 1.8, "G") + arrow(16, 16, 8.5, 8.5, "A", 1.6, 3) + text(23, 25, "R", "A", 10))
@icon("aide")
def _(): return circ(16, 16, 12) + P("M12 12.5 A4 4 0 1 1 17.5 16 C16.3 16.6 16 17.4 16 19", "A", 2.4) + dot(16, 23.5, 1.7)

# Évaluer
@icon("sel-pieces")
def _(): return cube(12, 15, 8, "F") + P("M19 13 V29 L22.5 25.5 L25 31 L27.5 30 L25 24.5 H30 Z", "A", 1.4, "F")
@icon("sel-faces")
def _(): return cube(12, 15, 8, "none") + poly([(12, 7), (20, 11.6), (12, 16.3), (4, 11.6)], "A", "F", 2.4) + P("M19 13 V29 L22.5 25.5 L25 31 L27.5 30 L25 24.5 H30 Z", "S", 1.4, "F")
@icon("mesurer")
def _():
    out = P("M3 20 L20 3 L29 12 L12 29 Z", "S", 2, "F")
    for i, k in enumerate((6, 9, 12, 15, 18)):
        ln = 4 if i % 2 == 0 else 2.5
        out += L((k + 3 - 0.2, 20 - k + 3), (k + 3 + ln * 0.7, 20 - k + 3 + ln * 0.7), c="A", w=1.6)
    return out
@icon("mesurer-points")
def _():
    # deux points A et B reliés par une cote fléchée
    return (dot(6, 24, 3, c="A") + dot(26, 8, 3, c="A") +
            L((6, 24), (26, 8), c="G", w=1.2) +
            arrow(16, 16, 9.5, 21.2, c="S", w=1.8, head=3.5) + arrow(16, 16, 22.5, 10.8, c="S", w=1.8, head=3.5) +
            text(4, 13, "A", c="S", size=8) + text(23, 28, "B", c="S", size=8))
@icon("cote-garder")
def _():
    return (L((4, 12), (24, 12), c="S") + L((4, 8), (4, 16), c="G", w=1.2) + L((24, 8), (24, 16), c="G", w=1.2) +
            L((4, 12), (7.5, 10), c="S") + L((4, 12), (7.5, 14), c="S") + L((24, 12), (20.5, 10), c="S") + L((24, 12), (20.5, 14), c="S") +
            P("M18 18 H27 V29 L22.5 25.5 L18 29 Z", "A", 2, "F"))
@icon("cotes-effacer")
def _():
    return (L((4, 12), (22, 12), c="G") + L((4, 8), (4, 16), c="G", w=1.2) + L((22, 8), (22, 16), c="G", w=1.2) +
            P("M14 26 L21 19 L28 26 L24 30 H18 Z", "W", 2, "none") + L((17.5, 22.5), (24.5, 29.5), c="W", w=1.6))

# Mise en plan
@icon("plan-2d")
def _():
    return (rect(3, 5, 26, 22, "S", rx=0.5) + rect(19, 21, 10, 6, "S", rx=0) +
            rect(6, 8, 7, 7, "A", rx=0, sw=1.6) + rect(15, 8, 4, 7, "A", rx=0, sw=1.6) + rect(6, 17, 7, 4, "A", rx=0, sw=1.6))
@icon("contour-face-dxf")
def _(): return cube(12, 13, 8, "none") + poly([(12, 5), (20, 9.6), (12, 14.3), (4, 9.6)], "A", "F", 2) + text(21, 29, "DXF", "A", 7)

# Devis
@icon("devis")
def _(): return page(6, 3, 20, 26) + L((10, 12), (20, 12), c="G", w=1.4) + L((10, 16), (20, 16), c="G", w=1.4) + text(16, 26, "€", "A", 11)
@icon("tarifs")
def _(): return P("M4 17 L15 6 H26 V17 L15 28 Z", "S", 2, "F") + circ(21, 11, 2.2, "A") + text(14, 21.5, "€", "A", 9)
@icon("dossier")
def _(): return P("M4 9 V26 H28 V12 H15 L13 9 Z", "S", 2, "F") + text(16, 23, "€", "A", 9)

# Aide
@icon("mise-a-jour")
def _(): return P("M25 12 A10 10 0 1 0 26 18", "S", 2.4) + L((20, 12), (26, 12), (26, 6), c="A", w=2.4) + arrow(16, 11, 16, 21, "A", 2, 3.5)

# Contraintes d'esquisse (relations et cotes pilotantes)
@icon("coter")
def _():
    return (L((7, 27), (25, 27)) + L((7, 25), (7, 11), c="G", w=1.4) + L((25, 25), (25, 11), c="G", w=1.4) +
            arrow(16, 15, 8.5, 15, "A", 1.8, 3.5) + arrow(16, 15, 23.5, 15, "A", 1.8, 3.5) + text(16, 11, "25", "A", 8))
@icon("c-horizontal")
def _(): return L((5, 22), (27, 22)) + dot(5, 22, 2, "S") + dot(27, 22, 2, "S") + text(16, 15, "H", "A", 11)
@icon("c-vertical")
def _(): return L((10, 5), (10, 27)) + dot(10, 5, 2, "S") + dot(10, 27, 2, "S") + text(21, 20, "V", "A", 11)
@icon("c-coincident")
def _(): return L((4, 27), (16, 15)) + L((16, 15), (28, 23)) + circ(16, 15, 3.2, "A", "A")
@icon("c-parallel")
def _(): return L((4, 20), (18, 6)) + L((14, 28), (28, 14), c="A", w=2.4)
@icon("c-perpendicular")
def _(): return L((5, 26), (27, 26)) + L((11, 26), (11, 5), c="A", w=2.4) + P("M11 20 H17 V26", "S", 1.4)
@icon("c-equal")
def _(): return L((3, 5), (15, 5)) + L((17, 28), (29, 28)) + L((9, 13.5), (23, 13.5), c="A", w=2.8) + L((9, 19.5), (23, 19.5), c="A", w=2.8)
@icon("c-tangent")
def _(): return circ(16, 13, 8) + L((3, 21), (29, 21), c="A", w=2.4) + dot(16, 21, 2.4, "A")
@icon("c-concentric")
def _(): return circ(16, 16, 11) + circ(16, 16, 5.5, "A", w=2.4) + dot(16, 16, 1.8, "S")
@icon("c-fixed")
def _():
    return (L((4, 9), (28, 9)) + circ(16, 9, 3, "A", "A") + poly([(16, 12), (9, 23), (23, 23)], "A", "F", 2) +
            L((7, 27), (10, 24), c="G", w=1.4) + L((12, 27), (15, 24), c="G", w=1.4) + L((17, 27), (20, 24), c="G", w=1.4) +
            L((22, 27), (25, 24), c="G", w=1.4))
@icon("c-midpoint")
def _(): return L((4, 26), (28, 6)) + circ(16, 16, 3.2, "A", "A") + L((19, 22), (23, 26), c="A", w=1.6) + L((9, 10), (13, 14), c="A", w=1.6)
@icon("c-pointon")
def _(): return P("M4 26 A16 16 0 0 1 28 8", "S") + circ(13.4, 12.6, 3.2, "A", "A")
@icon("c-symmetric")
def _():
    # deux points symétriques de part et d'autre d'un axe (trait mixte), flèche double
    return (P("M16 3 V29", "S", 1.6).replace('stroke-linecap="round"', 'stroke-dasharray="5 2 1.5 2"') +
            dot(6, 16, 3, "A") + dot(26, 16, 3, "A") + L((10, 16), (22, 16), c="A", w=1.6) +
            L((12, 13), (9.5, 16), (12, 19), c="A", w=1.6) + L((20, 13), (22.5, 16), (20, 19), c="A", w=1.6))
@icon("c-supprimer")
def _(): return rect(4, 5, 16, 14, "A", "F", rx=2) + text(12, 16, "H", "A", 9) + L((18, 18), (28, 28), c="W", w=2.6) + L((28, 18), (18, 28), c="W", w=2.6)
@icon("c-afficher")
def _(): return rect(3, 4, 14, 12, "A", "F", rx=2) + text(10, 13.5, "H", "A", 8) + rect(15, 17, 14, 12, "A", "F", rx=2) + text(22, 26.5, "=", "A", 9)

# Arbre des fonctions, déplacement, plans
@icon("deplacer")
def _():
    return (rect(10, 10, 12, 12, "S", "F", rx=1.5) + arrow(16, 16, 29, 16, "A", 2, 4) + arrow(16, 16, 3, 16, "A", 2, 4) +
            arrow(16, 16, 16, 3, "A", 2, 4) + arrow(16, 16, 16, 29, "A", 2, 4))
@icon("deplacer-distance")
def _():
    # pièce, flèche de déplacement et cote saisie
    return (rect(3, 12, 10, 10, "S", "F", rx=1.5) + arrow(14, 17, 29, 17, "A", 2, 4) +
            L((14, 8), (28, 8), c="S", w=1.4) + L((14, 5), (14, 11), c="S", w=1.2) + L((28, 5), (28, 11), c="S", w=1.2) +
            text(16, 30, "mm", "A", 7))
@icon("f-enlevement")
def _(): return P("M4 12 L16 6 L28 12 V22 L16 28 L4 22 Z", "S", 2, "F") + P("M12 13 L16 11 L20 13 V19 L16 21 L12 19 Z", "W", 2) + L((16, 11), (16, 2), c="W", w=2)
@icon("plans")
def _():
    return (P("M4 22 L14 27 L28 20 L18 15 Z", "A", 1.6, "F") + P("M4 22 V7 L14 2 V17", "S", 1.4) + P("M18 15 V3", "S", 1.4) +
            arrow(14, 17, 14, 4, "W", 1.6, 3) + arrow(14, 17, 27, 11, "G", 1.6, 3) + dot(14, 17, 2, "W"))

@icon("f-conge")
def _():
    # bloc dont l'arête avant est arrondie (arc accentué)
    return (P("M4 13 L16 7 L28 13 V23 L16 29 L4 23 Z", "S", 1.8, "F") + P("M4 13 L16 19 L28 13", "S", 1.4) +
            P("M16 19 V29", "S", 1.4) + P("M7 14.5 Q16 19.5 16 27", "W", 3.2))

@icon("f-chanfrein")
def _():
    # bloc dont l'arête avant est coupée en biais (pan accentué)
    return (P("M4 13 L16 7 L28 13 V23 L16 29 L4 23 Z", "S", 1.8, "F") + P("M4 13 L16 19 L28 13", "S", 1.4) +
            P("M16 19 V29", "S", 1.4) + P("M7 14.5 L12.5 17.5 L16 22 L16 27", "W", 3.2))

@icon("esquisse-nouvelle")
def _():
    return (P("M3 20 L13 26 L29 18 L19 12 Z", "S", 1.8, "F") + P("M10 19 L15 16 L21 19", "A", 2) +
            L((24, 3), (24, 11), c="A", w=2.4) + L((20, 7), (28, 7), c="A", w=2.4))

# Vue en coupe, propriétés de section, styles d'affichage, projection, fond (alpha 0.21)
@icon("coupe")
def _():
    # tube coupé par le milieu : moitié arrière visible, parois coupées en bleu, plan de coupe en trait fin
    return (P("M6 9 A10 4 0 0 1 26 9", "S", 1.8) + P("M10 9 A6 2.4 0 0 1 22 9", "S", 1.4) +
            P("M10 9 V24 M22 9 V24", "G", 1.2) + P("M10 24 A6 2.4 0 0 1 22 24", "G", 1.2) +
            rect(6, 9, 4, 17, "A", "A", rx=0.3, sw=1.2) + rect(22, 9, 4, 17, "A", "A", rx=0.3, sw=1.2) +
            P("M10 26 H22", "A", 2.2) + P("M2 5 L30 5 M2 30 L30 30", "G", 1))

@icon("section-props")
def _():
    return (rect(5, 6, 16, 16, "A", "F", rx=0.3, sw=1.8) + rect(9.5, 10.5, 7, 7, "S", "none", rx=0.3, sw=1.4) +
            text(23, 30, "mm²", "A", 7.5))

@icon("style-affichage")
def _():
    return (cube(11, 13, 7) + P("M17 19 L25 14.5 L31 18 L23 22.5 Z", "S", 1.4) + P("M17 19 V27 L23 30.5 V22.5", "S", 1.4) +
            P("M31 18 V26 L23 30.5", "S", 1.4, ) + P("M23 22.5 L31 26", "G", 1, ) )

@icon("perspective")
def _():
    return (P("M4 8 L28 4 V28 L4 24 Z", "S", 1.8, "F") + P("M4 16 L28 16", "G", 1) + P("M10 7 L10 25", "G", 1) +
            P("M17 5.8 L17 26.2", "G", 1) + P("M4 8 L28 16 L4 24", "A", 1.6))

@icon("fond")
def _():
    return ('<defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{A}"/>'
            '<stop offset="1" stop-color="{S}" stop-opacity="0.15"/></linearGradient></defs>'
            '<rect x="4" y="5" width="24" height="22" rx="2" fill="url(#g)" stroke="{S}" stroke-width="1.8"/>' +
            cube(16, 17, 5))

@icon("orientation")
def _():
    return (cube(16, 17, 8) + arrow(16, 4, 16, 1.5, "A", 1.6, 2.5) + arrow(28, 25, 31, 27, "A", 1.6, 2.5) +
            arrow(4, 25, 1, 27, "A", 1.6, 2.5))

# Matériau et masse (alpha 0.24)
@icon("materiau")
def _():
    # trois échantillons de matière (métal, plastique, bois) en pastilles
    return (rect(4, 6, 11, 11, "S", "F", rx=2, sw=1.8) + circ(22, 11.5, 5.5, "A", "A", 1.6) +
            rect(9, 18, 15, 9, "S", "none", rx=2, sw=1.8) + P("M12 22.5 H21", "G", 1.2) + P("M13 20.5 H19", "G", 1))

@icon("masse")
def _():
    # poids de balance avec « kg »
    return (P("M7 12 H25 L28 28 H4 Z", "S", 1.8, "F") + circ(16, 7.5, 3.5, "S", "none", 1.8) + text(16, 24, "kg", "A", 8))

# Presse-papiers (alpha 0.24)
@icon("copier")
def _():
    return rect(5, 4, 14, 18, "S", "none", rx=1.5, sw=1.8) + rect(12, 10, 14, 18, "A", "F", rx=1.5, sw=1.8)

@icon("coller")
def _():
    return (rect(5, 6, 18, 22, "S", "none", rx=1.5, sw=1.8) + rect(10, 3, 8, 5, "S", "F", rx=1, sw=1.6) +
            rect(14, 14, 13, 14, "A", "F", rx=1.5, sw=1.8))

@icon("tout-selectionner")
def _():
    return (rect(4, 4, 24, 24, "A", "none", rx=1, sw=1.6) + rect(8, 8, 7, 7, "A", "F", rx=1, sw=1.4) +
            rect(17, 8, 7, 7, "A", "F", rx=1, sw=1.4) + rect(8, 17, 7, 7, "A", "F", rx=1, sw=1.4) + rect(17, 17, 7, 7, "A", "F", rx=1, sw=1.4))

@icon("export-image")
def _():
    return (rect(4, 6, 20, 16, "S", "none", rx=1.5, sw=1.8) + P("M6 20 L11 14 L15 18 L18 15 L22 20", "A", 1.6) +
            circ(18, 10.5, 1.8, "A", "A", 1) + arrow(20, 26, 29, 26))

# ---- plans de référence (alpha 0.27)
def plane(dx=0, dy=0, c="A", fill="F", w=1.6):
    return poly([(3 + dx, 21 + dy), (13 + dx, 27 + dy), (29 + dx, 19 + dy), (19 + dx, 13 + dy)], c, fill, w)

@icon("plan-ref")
def _():
    return plane() + L((24, 3), (24, 11), c="W", w=2) + L((20, 7), (28, 7), c="W", w=2)

@icon("plan-decale")
def _():
    return (plane(0, 2, "G", "none", 1.4) + plane(0, -9, "A", "F") + arrow(16, 22, 16, 13, "W", 1.6, 3))

@icon("plan-3points")
def _():
    return plane() + dot(9, 22, 2.4, "W") + dot(19, 17, 2.4, "W") + dot(18, 24, 2.4, "W")

@icon("plan-milieu")
def _():
    return (poly([(3, 8), (9, 5), (9, 25), (3, 28)], "G", "none", 1.4) + poly([(23, 8), (29, 5), (29, 25), (23, 28)], "G", "none", 1.4) +
            poly([(13, 8), (19, 5), (19, 25), (13, 28)], "A", "F", 1.6) + L((6, 16), (11, 16), c="W", w=1.4) + L((21, 16), (26, 16), c="W", w=1.4))

@icon("plan-perpendiculaire")
def _():
    return (P("M3 26 C10 24 14 18 16 15 S24 6 29 5", "S", 2.2) + poly([(10, 7), (20, 4), (22, 25), (12, 28)], "A", "F", 1.6) +
            dot(16, 15.5, 2.4, "W"))

@icon("plan-incline")
def _():
    return (plane(0, 0, "G", "none", 1.4) + poly([(3, 21), (13, 27), (17, 7), (7, 3)], "A", "F", 1.6) +
            P("M20 22 A9 9 0 0 0 16 13", "W", 1.4))

@icon("plan-incline-arete")
def _():
    return (plane(0, 0, "G", "none", 1.4) + poly([(3, 21), (13, 27), (17, 7), (7, 3)], "A", "F", 1.6) +
            L((3, 21), (13, 27), c="W", w=2.6) + P("M20 22 A9 9 0 0 0 16 13", "W", 1.4))

@icon("assistant-ia")
def _():
    return (P("M5 6 H23 Q26 6 26 9 V18 Q26 21 23 21 H13 L7 26 V21 H5 Q2 21 2 18 V9 Q2 6 5 6 Z", "A", 1.8) +
            P("M24 2 L25.2 5.8 L29 7 L25.2 8.2 L24 12 L22.8 8.2 L19 7 L22.8 5.8 Z", "W", 1.0, "W") +
            dot(9, 13.5, 1.6, "W") + dot(14, 13.5, 1.6, "W") + dot(19, 13.5, 1.6, "W"))

@icon("axe-ref")
def _():
    return (P("M4 28 L28 4", "A", 2.2).replace('stroke-linecap="round"', 'stroke-dasharray="5 2 1.5 2"') + poly([(9, 13), (13, 9), (23, 19), (19, 23)], "G", "none", 1.3) +
            L((24, 3), (29, 3), c="W", w=1.6) + L((29, 3), (29, 8), c="W", w=1.6))

@icon("f-coque")
def _():
    # boîte ouverte en haut : parois épaisses (aplat), intérieur creux
    return (P("M4 11 L16 5 L28 11 V22 L16 28 L4 22 Z", "S", 1.8, "F") +
            P("M8 11 L16 7.2 L24 11 L16 14.8 Z", "S", 1.4, "none").replace('fill="none"', 'fill="#00000000"') +
            P("M8 11 V18 L16 22 L24 18 V11", "W", 1.6) + P("M16 14.8 V22", "W", 1.2))

@icon("f-repetition-lineaire")
def _():
    # original plein, deux copies en contour, flèche de direction
    return (rect(3, 12, 7, 7, "S", "F", 1.2, 1.6) + rect(12.5, 12, 7, 7, "A", "none", 1.2, 1.6) +
            rect(22, 12, 7, 7, "A", "none", 1.2, 1.6) + L((4, 25), (27, 25), c="W", w=1.6) +
            L((24, 22.5), (27, 25), (24, 27.5), c="W", w=1.6))

@icon("f-repetition-circulaire")
def _():
    # cercle de positions autour d'un axe, original accentué
    import math
    out = circ(16, 16, 10, "G", "none", 1.2) + dot(16, 16, 1.8, "W")
    for k in range(6):
        a = math.radians(90 - 60 * k)
        x, y = 16 + 10 * math.cos(a), 16 - 10 * math.sin(a)
        out += circ(round(x, 2), round(y, 2), 3, "S", "F" if k == 0 else "none", 1.5 if k == 0 else 1.3).replace(
            '{S}', '{S}' if k == 0 else '{A}')
    return out

@icon("f-symetrie")
def _():
    # plan de symétrie (trait mixte), forme et sa symétrique
    return (P("M16 3 V29", "A", 2).replace('stroke-linecap="round"', 'stroke-dasharray="5 2 1.5 2"') +
            poly([(13, 7), (13, 25), (4, 25), (4, 16)], "S", "F", 1.6) +
            poly([(19, 7), (19, 25), (28, 25), (28, 16)], "A", "none", 1.6) +
            L((9, 4), (23, 4), c="W", w=1.4) + L((11, 2), (9, 4), (11, 6), c="W", w=1.4) + L((21, 2), (23, 4), (21, 6), c="W", w=1.4))

@icon("balayage")
def _():
    # chemin courbe (trait mixte) et tube qui le suit, profil circulaire au départ
    return (P("M6 26 L6 16 Q6 8 14 8 L26 8", "G", 1.2).replace('stroke-linecap="round"', 'stroke-dasharray="4 2"') +
            P("M2.5 26 L2.5 16 Q2.5 4.5 14 4.5 L26 4.5", "S", 1.6) + P("M9.5 26 L9.5 16 Q9.5 11.5 14 11.5 L26 11.5", "S", 1.6) +
            '<ellipse cx="6" cy="26" rx="3.5" ry="1.6" fill="{F}" stroke="{A}" stroke-width="1.6"/>' +
            '<ellipse cx="26" cy="8" rx="1.6" ry="3.5" fill="none" stroke="{S}" stroke-width="1.4"/>')

@icon("cotes-nommees")
def _():
    # « a = » au-dessus d'une cote
    return (text(10, 13, "a", "A", 11) + text(19, 13, "=", "S", 11) + L((4, 22), (28, 22), c="S", w=1.4) +
            L((4, 18), (4, 26), c="S", w=1.4) + L((28, 18), (28, 26), c="S", w=1.4) +
            L((4, 22), (8, 20), c="S", w=1.4) + L((4, 22), (8, 24), c="S", w=1.4) +
            L((28, 22), (24, 20), c="S", w=1.4) + L((28, 22), (24, 24), c="S", w=1.4) + dot(26, 8, 2.4, "W"))

@icon("symetrie-esquisse")
def _():
    # axe (trait mixte), demi-profil et sa copie symétrique
    return (P("M16 3 V29", "S", 1.6).replace('stroke-linecap="round"', 'stroke-dasharray="5 2 1.5 2"') +
            P("M16 6 H8 L4 12 V26 H16", "S", 2.2) + P("M16 6 H24 L28 12 V26 H16", "A", 2.2) +
            dot(16, 6, 1.8, "S") + dot(16, 26, 1.8, "S"))

@icon("construction")
def _():
    # ligne de construction (trait mixte) entre deux points, et un trait plein barré
    return (P("M5 26 L27 6", "A", 2.2).replace('stroke-linecap="round"', 'stroke-dasharray="6 2.5 1.5 2.5"') +
            dot(5, 26, 2.4, "A") + dot(27, 6, 2.4, "A") + L((5, 12), (13, 12), c="S", w=1.8) + L((19, 26), (27, 26), c="S", w=1.8))

@icon("zebrures")
def _():
    # sphère éclairée par des bandes : reflets noirs et blancs courbés
    stripe = lambda y: f'<path d="M2 {y} Q16 {y + 6} 30 {y} L30 {y + 4} Q16 {y + 10} 2 {y + 4} Z" fill="#1d1f24"/>'
    return ('<clipPath id="zc"><circle cx="16" cy="16" r="12"/></clipPath>' +
            '<circle cx="16" cy="16" r="12" fill="#f2f3f5"/>' +
            '<g clip-path="url(#zc)">' + stripe(1) + stripe(9) + stripe(17) + stripe(25) + '</g>' +
            circ(16, 16, 12, "A", "none", 1.8))

@icon("courbure")
def _():
    # pièce arrondie colorée du bleu au rouge selon la courbure
    return ('<defs><linearGradient id="cg" x1="0" y1="0" x2="1" y2="0"><stop offset="0" stop-color="#2f6fe0"/>'
            '<stop offset="0.5" stop-color="#39c46a"/><stop offset="1" stop-color="#e24a3b"/></linearGradient></defs>' +
            '<path d="M4 26 V12 H18 A8 8 0 0 1 26 20 V26 Z" fill="url(#cg)" stroke="{S}" stroke-width="1.6" stroke-linejoin="round"/>' +
            rect(28, 6, 2.5, 20, "S", "none", rx=0.5, sw=1))

@icon("interferences")
def _():
    # deux pièces qui se chevauchent, volume commun en rouge
    return (rect(4, 10, 15, 16, "S", "none", rx=1.5, sw=2) + rect(13, 5, 15, 16, "S", "none", rx=1.5, sw=2) +
            '<rect x="13" y="10" width="6" height="11" fill="#e0262b"/>' +
            rect(4, 10, 15, 16, "S", "none", rx=1.5, sw=2) + rect(13, 5, 15, 16, "S", "none", rx=1.5, sw=2))

@icon("point-ref")
def _():
    return (L((16, 6), (16, 26), c="A", w=2.2) + L((6, 16), (26, 16), c="A", w=2.2) + L((9, 9), (23, 23), c="A", w=1.6) +
            L((23, 9), (9, 23), c="A", w=1.6) + dot(16, 16, 3, "W"))

@icon("f-percage")
def _():
    # coupe d'une plaque avec un trou lamé et un axe
    return (P("M3 9 H10 V14 H13 V27 H3 Z", "S", 1.6, "F") + P("M29 9 H22 V14 H19 V27 H29 Z", "S", 1.6, "F") +
            L((16, 4), (16, 30), c="A", w=1.4) + L((13, 9), (19, 9), c="W", w=1.2))

@icon("f-filetage")
def _():
    # tige filetée : contour en dents de scie, spires inclinées accentuées (bêta 0.5)
    left = "M12 3 " + " ".join(f"L9 {y + 2} L12 {y + 4}" for y in range(3, 27, 4))
    right = "M20 3 " + " ".join(f"L23 {y + 2} L20 {y + 4}" for y in range(3, 27, 4))
    spires = "".join(L((9.5, y + 3.5), (22.5, y + 1), c="A", w=1.6) for y in range(3, 27, 4))
    return (rect(12, 3, 8, 24, "S", "F", rx=0.5, sw=0) + P(left, "S", 1.5) + P(right, "S", 1.5) + spires +
            L((12, 3), (20, 3), c="S", w=1.6))

@icon("asm-coincidence")
def _():
    # deux blocs plaqués face contre face
    return (rect(4, 6, 11, 20, "S", "F", rx=1.2, sw=1.8) + rect(17, 6, 11, 20, "S", "none", rx=1.2, sw=1.8) +
            L((16, 3), (16, 29), c="A", w=2.2))

@icon("asm-distance")
def _():
    return (rect(3, 8, 9, 18, "S", "F", rx=1.2, sw=1.8) + rect(20, 8, 9, 18, "S", "none", rx=1.2, sw=1.8) +
            L((13, 17), (19, 17), c="A", w=1.6) + L((15, 15), (13, 17), (15, 19), c="A", w=1.6) +
            L((17, 15), (19, 17), (17, 19), c="A", w=1.6))

@icon("asm-concentrique")
def _():
    return circ(16, 16, 11, "S", "F", 1.8) + circ(16, 16, 5.5, "S", "none", 1.8) + dot(16, 16, 2.2, "A") + \
        L((16, 2), (16, 7), c="A", w=1.4) + L((16, 25), (16, 30), c="A", w=1.4)

@icon("asm-parallele")
def _():
    # deux plaques parallèles et le symbole //
    return (rect(4, 5, 24, 6, "S", "F", rx=1.2, sw=1.8) + rect(4, 21, 24, 6, "S", "none", rx=1.2, sw=1.8) +
            L((13, 19), (16, 13), c="A", w=1.8) + L((17, 19), (20, 13), c="A", w=1.8))

@icon("asm-angle")
def _():
    # deux plaques formant un angle, arc d'angle
    return (P("M4 26 L28 26 L28 22 L8 22 Z", "S", 1.6, "F") + P("M4 26 L18 6 L21.3 8.3 L8 26 Z", "S", 1.6, "none") +
            P("M17 26 A13 13 0 0 0 11.5 15.5", "A", 1.8))

@icon("asm-tangence")
def _():
    # rouleau posé sur une plaque
    return rect(3, 21, 26, 7, "S", "F", rx=1.2, sw=1.8) + circ(16, 13, 8, "S", "none", 1.8) + dot(16, 21, 2.4, "A")

@icon("asm-auto")
def _():
    # pièce et flèches circulaires : recalage automatique
    return (rect(10, 10, 12, 12, "S", "F", rx=1.2, sw=1.8) + P("M5 13 A11 11 0 0 1 22 5", "A", 1.8) +
            L((19, 3), (22, 5), (20, 8), c="A", w=1.8) + P("M27 19 A11 11 0 0 1 10 27", "A", 1.8) +
            L((13, 29), (10, 27), (12, 24), c="A", w=1.8))

@icon("nomenclature")
def _():
    # tableau de nomenclature : colonne des repères et lignes
    return (rect(4, 4, 24, 24, "S", "F", rx=1.5, sw=1.8) + L((4, 10), (28, 10), c="S", w=1.4) +
            L((4, 16), (28, 16), c="S", w=1.0) + L((4, 22), (28, 22), c="S", w=1.0) + L((10, 4), (10, 28), c="S", w=1.4) +
            L((13, 13), (24, 13), c="A", w=1.6) + L((13, 19), (21, 19), c="A", w=1.6) + L((13, 25), (23, 25), c="A", w=1.6))

@icon("asm-fixe")
def _():
    # pièce posée sur un bâti hachuré (encastrement)
    return (rect(9, 6, 14, 14, "S", "F", rx=1.2, sw=1.8) + L((4, 22), (28, 22), c="A", w=2.2) +
            L((7, 27), (10, 22), c="A", w=1.4) + L((13, 27), (16, 22), c="A", w=1.4) +
            L((19, 27), (22, 22), c="A", w=1.4) + L((25, 27), (28, 22), c="A", w=1.4))

@icon("asm-resoudre")
def _():
    return (rect(4, 12, 10, 14, "S", "F", rx=1.2, sw=1.8) + rect(18, 6, 10, 14, "S", "none", rx=1.2, sw=1.8) +
            P("M9 9 A8 8 0 0 1 21 3", "A", 1.8) + L((18, 2.5), (21, 3), (20, 6), c="A", w=1.8))

@icon("asm-glisser")
def _():
    # glisser contraint (bêta 0.14) : coulisseau sur un rail, flèche double le long du rail
    return (rect(3, 20, 26, 5, "S", "F", rx=1, sw=1.6) + rect(10, 9, 12, 11, "S", "none", rx=1.2, sw=1.8) +
            L((5, 5), (27, 5), c="A", w=1.8) + L((8, 2.5), (5, 5), (8, 7.5), c="A", w=1.8) +
            L((24, 2.5), (27, 5), (24, 7.5), c="A", w=1.8))

@icon("asm-engrenage")
def _():
    # engrenage (bêta 0.16) : deux roues dentées simplifiées qui s'engrènent
    import math
    def gear(cx, cy, r, n, col):
        pts = []
        for k in range(n * 2):
            a = math.pi * k / n
            rr = r + (2.2 if k % 2 == 0 else 0)
            pts.append((cx + rr * math.cos(a), cy + rr * math.sin(a)))
        return L(*pts, pts[0], c=col, w=1.4) + dot(cx, cy, 1.6)
    return gear(11, 13, 7, 8, "S") + gear(23.5, 21.5, 4.5, 6, "A")

@icon("asm-cremaillere")
def _():
    # pignon et crémaillère (bêta 0.16)
    import math
    pts = []
    for k in range(16):
        a = math.pi * k / 8
        rr = 8 + (2.2 if k % 2 == 0 else 0)
        pts.append((16 + rr * math.cos(a), 12 + rr * math.sin(a)))
    teeth = []
    for x in range(3, 30, 4):
        teeth += [(x, 28), (x, 25), (x + 2, 25), (x + 2, 28)]
    return L(*pts, pts[0], c="S", w=1.4) + dot(16, 12, 1.6) + L((2, 28), *teeth, (30, 28), c="A", w=1.4)

@icon("asm-repetition-lineaire")
def _():
    # répétition linéaire de composants (bêta 0.15) : une pièce pleine, deux copies en contour, flèche de direction
    return (rect(2, 12, 8, 8, "S", "F", rx=1, sw=1.6) + rect(12, 12, 8, 8, "S", "none", rx=1, sw=1.4) +
            rect(22, 12, 8, 8, "S", "none", rx=1, sw=1.4) + L((4, 26), (28, 26), c="A", w=1.6) +
            L((25, 23.5), (28, 26), (25, 28.5), c="A", w=1.6))

@icon("asm-repetition-circulaire")
def _():
    # répétition circulaire de composants (bêta 0.15) : copies autour d'un axe
    return (circ(16, 16, 10, "A", w=1.2) + dot(16, 16, 1.8) + rect(12, 2, 8, 8, "S", "F", rx=1, sw=1.6) +
            rect(22, 18, 8, 8, "S", "none", rx=1, sw=1.4) + rect(2, 18, 8, 8, "S", "none", rx=1, sw=1.4))

@icon("asm-ddl")
def _():
    # degrés de liberté (bêta 0.14) : pièce, flèche de translation et flèche de rotation
    return (rect(9, 11, 12, 12, "S", "F", rx=1.2, sw=1.8) + L((15, 17), (29, 17), c="A", w=1.6) +
            L((26, 14.5), (29, 17), (26, 19.5), c="A", w=1.6) + P("M6 8 A10 10 0 0 1 20 4", "A", 1.6) +
            L((17, 2.5), (20, 4), (18.5, 7), c="A", w=1.6))

@icon("asm-sous-ensemble")
def _():
    # sous-ensemble : cadre en pointillés regroupant deux pièces (bêta 0.8)
    return (P("M3 7 H29 V27 H3 Z", "S", 1.4).replace('/>', ' stroke-dasharray="3 2"/>', 1) +
            rect(7, 12, 9, 11, "A", "F", rx=1.2, sw=1.8) + rect(18, 15, 7, 8, "S", "F", rx=1.2, sw=1.8))

# Mise en plan éditable (bêta 0.11)
@icon("mise-en-plan")
def _():
    # feuille avec cartouche, une vue cotée
    return (rect(3, 5, 26, 22, "S", rx=0.5) + rect(19, 21, 10, 6, "S", rx=0) + rect(7, 11, 9, 7, "A", "F", rx=0, sw=1.6) +
            L((7, 8.5), (16, 8.5), c="A", w=1.2) + L((7, 7), (7, 10), c="A", w=1.0) + L((16, 7), (16, 10), c="A", w=1.0))

@icon("dp-vue")
def _():
    return rect(4, 4, 24, 24, "G", rx=0.5, sw=1.2) + rect(9, 10, 14, 10, "S", "F", rx=0, sw=2) + plus(25, 25, 4)

@icon("dp-coupe-h")
def _():
    # pièce hachurée, trait de coupe horizontal et flèches vers le bas
    return (rect(7, 8, 18, 16, "S", rx=0, sw=1.8) + L((9, 22), (13, 18), c="G", w=1.1) + L((13, 22), (17, 18), c="G", w=1.1) +
            L((17, 22), (21, 18), c="G", w=1.1) + L((2, 16), (30, 16), c="A", w=1.6) + arrow(4, 9, 4, 15, "A", 1.6, 3) +
            arrow(28, 9, 28, 15, "A", 1.6, 3))

@icon("dp-coupe-v")
def _():
    return (rect(8, 7, 16, 18, "S", rx=0, sw=1.8) + L((10, 23), (14, 19), c="G", w=1.1) + L((10, 19), (14, 15), c="G", w=1.1) +
            L((16, 2), (16, 30), c="A", w=1.6) + arrow(23, 4, 17, 4, "A", 1.6, 3) + arrow(23, 28, 17, 28, "A", 1.6, 3))

@icon("dp-coupe-oblique")
def _():
    # bêta 0.15 : pièce hachurée, trait de coupe incliné et flèches perpendiculaires
    return (rect(7, 8, 18, 16, "S", rx=0, sw=1.8) + L((9, 22), (13, 18), c="G", w=1.1) + L((13, 22), (17, 18), c="G", w=1.1) +
            L((3, 25), (29, 7), c="A", w=1.6) + arrow(1.5, 17, 5.5, 22.5, "A", 1.6, 3) + arrow(24.5, 2, 28.5, 7.5, "A", 1.6, 3))

@icon("dp-feuille-nomenclature")
def _():
    # bêta 0.16 : feuille portant un tableau
    return (rect(5, 3, 22, 26, "S", rx=1, sw=1.6) + rect(9, 8, 14, 15, "A", "none", rx=0, sw=1.2) +
            L((9, 13), (23, 13), c="A", w=1.1) + L((9, 18), (23, 18), c="A", w=1.1) + L((13, 8), (13, 23), c="A", w=1.1))

@icon("dp-detail")
def _():
    return rect(3, 12, 14, 14, "S", rx=0, sw=1.8) + circ(16, 12, 5, "A", w=1.4) + circ(16, 12, 9.5, "A", "F", 1.6) + \
        L((16, 2.5), (16, 21.5), c="S", w=1.2)

@icon("dp-cote-h")
def _():
    return (L((5, 22), (5, 28), c="G", w=1.2) + L((27, 22), (27, 28), c="G", w=1.2) + rect(5, 6, 22, 10, "S", "F", rx=0, sw=1.6) +
            arrow(16, 25, 6, 25, "A", 1.6, 3) + arrow(16, 25, 26, 25, "A", 1.6, 3))

@icon("dp-cote-v")
def _():
    return (L((22, 5), (28, 5), c="G", w=1.2) + L((22, 27), (28, 27), c="G", w=1.2) + rect(6, 5, 10, 22, "S", "F", rx=0, sw=1.6) +
            arrow(25, 16, 25, 6, "A", 1.6, 3) + arrow(25, 16, 25, 26, "A", 1.6, 3))

@icon("dp-cote-alignee")
def _():
    return (poly([(4, 26), (12, 26), (24, 8), (16, 8)], "S", "F", 1.6) + arrow(19, 21, 13.5, 29, "A", 1.6, 3) +
            arrow(19, 21, 27, 10, "A", 1.6, 3))

@icon("dp-cote-aretes")
def _():
    # bêta 0.15 : deux arêtes parallèles inclinées et la cote perpendiculaire entre elles
    return (L((4, 20), (16, 4), c="S", w=2.2) + L((14, 28), (26, 12), c="S", w=2.2) +
            arrow(17, 16, 11, 11.5, "A", 1.6, 3) + arrow(17, 16, 23, 20.5, "A", 1.6, 3))

@icon("dp-cote-arete-point")
def _():
    # bêta 0.16 : arête inclinée, point, cote perpendiculaire du point à l'arête
    return (L((4, 22), (18, 4), c="S", w=2.2) + dot(24, 24, 2.4) +
            arrow(16.5, 18.5, 12, 14.5, "A", 1.6, 3) + arrow(16.5, 18.5, 22, 22.5, "A", 1.6, 3))

@icon("dp-cote-diametre")
def _():
    return circ(14, 18, 10, "S", "F", 1.8) + L((7, 25), (21, 11), (28, 4), c="A", w=1.6) + \
        arrow(14, 18, 7, 25, "A", 1.6, 3) + arrow(14, 18, 21, 11, "A", 1.6, 3)

@icon("dp-cote-rayon")
def _():
    return P("M4 28 A20 20 0 0 1 24 8", "S", 1.8) + dot(24, 28, 1.8, "S") + arrow(24, 28, 10, 14, "A", 1.6, 3) + text(21, 18, "R", "A", 8)

@icon("dp-feuille")
def _():
    return rect(4, 6, 24, 20, "S", rx=0.5) + rect(16, 19, 12, 7, "A", "F", rx=0, sw=1.6) + L((16, 22.5), (28, 22.5), c="A", w=1)

@icon("dp-feuille-ajouter")
def _():
    return rect(3, 6, 20, 17, "S", rx=0.5) + rect(13, 17, 10, 6, "S", rx=0, sw=1.4) + plus(25, 25, 4.5)

@icon("dp-maj")
def _():
    return (rect(8, 8, 16, 16, "S", "F", rx=0.5, sw=1.6) + P("M5 13 A11 11 0 0 1 22 5", "A", 1.8) +
            L((19, 3), (22, 5), (20, 8), c="A", w=1.8) + P("M27 19 A11 11 0 0 1 10 27", "A", 1.8) +
            L((13, 29), (10, 27), (12, 24), c="A", w=1.8))

@icon("dp-pdf")
def _():
    return page() + text(16, 21, "PDF", "A", 7)

@icon("dp-dxf")
def _():
    return page() + text(16, 21, "DXF", "A", 7)

# Mise en plan, bêta 0.12
@icon("dp-cote-angle")
def _():
    return L((5, 27), (27, 27), c="S", w=1.8) + L((5, 27), (22, 8), c="S", w=1.8) + P("M18 27 A13 13 0 0 0 13.7 17.3", "A", 1.6) + \
        arrow(15.5, 20, 13.7, 17.3, "A", 1.4, 2.5) + text(22, 21, "°", "A", 9)

@icon("dp-chanfrein")
def _():
    return poly([(4, 28), (4, 8), (18, 8), (26, 16), (26, 28)], "S", "F", 1.8) + L((22, 12), (28, 4), c="A", w=1.4) + \
        L((28, 4), (31, 4), c="A", w=1.4) + text(15, 24, "C", "A", 9)

@icon("dp-bulle")
def _():
    return circ(20, 11, 7.5, "A", w=1.8) + text(20, 14.5, "1", "A", 10) + L((14.5, 16), (6, 27), c="S", w=1.4) + dot(6, 27, 1.8, "S")

@icon("dp-surface")
def _():
    return L((5, 18), (9, 25), (20, 5), c="S", w=1.8) + L((5, 18), (13, 18), c="S", w=1.8) + L((20, 5), (30, 5), c="S", w=1.6) + \
        text(24, 14, "Ra", "A", 7)

@icon("dp-texte")
def _():
    return text(16, 22, "Aa", "A", 16) + L((5, 27), (27, 27), c="S", w=1.2)

@icon("dp-vue-projetee")
def _():
    return rect(4, 4, 12, 10, "S", rx=0, sw=1.6) + rect(4, 19, 12, 9, "S", "F", rx=0, sw=1.6) + rect(20, 4, 8, 10, "S", rx=0, sw=1.6) + \
        L((10, 15), (10, 18), c="A", w=1.2) + L((17, 9), (19, 9), c="A", w=1.2)

@icon("dp-vue-auxiliaire")
def _():
    return poly([(3, 28), (3, 16), (13, 16), (19, 22), (19, 28)], "S", "F", 1.6) + arrow(25, 11, 18, 18, "A", 1.6, 3) + \
        poly([(21, 3), (29, 11), (25, 15), (17, 7)], "A", "F", 1.4)

@icon("dp-coupe-brisee")
def _():
    return rect(5, 9, 22, 18, "S", rx=0, sw=1.6) + L((2, 15), (14, 15), (14, 21), (30, 21), c="A", w=1.8) + \
        arrow(3, 8, 3, 13, "A", 1.4, 2.5) + arrow(29, 14, 29, 19, "A", 1.4, 2.5)

@icon("dp-demi-coupe")
def _():
    return rect(5, 6, 22, 20, "S", rx=0, sw=1.6) + L((7, 24), (12, 19), c="G", w=1.1) + L((11, 24), (15, 20), c="G", w=1.1) + \
        L((16, 3), (16, 29), c="A", w=1.2) + L((5, 16), (16, 16), c="A", w=1.6)

@icon("dp-gdt")
def _():
    # cadre de tolérance géométrique : trois cases, symbole de localisation, référence (bêta 0.13)
    return (P("M2 10 H30 V22 H2 Z", "S", 1.6) + L((12, 10), (12, 22), c="S", w=1.4) + L((24, 10), (24, 22), c="S", w=1.4) +
            circ(7, 16, 3, c="A", w=1.4) + L((3, 16), (11, 16), c="A", w=1.2) + L((7, 12), (7, 20), c="A", w=1.2) +
            L((14, 16), (22, 16), c="S", w=1.2) + P("M25.5 19 L27 13 L28.5 19 M26 17.3 H28", "S", 1.1))

@icon("dp-reference")
def _():
    # référence spécifiée : lettre dans un carré reliée à un triangle noirci (bêta 0.13)
    return (P("M9 3 H23 V15 H9 Z", "S", 1.6) + P("M13 12 L16 6 L19 12 M14.2 9.8 H17.8", "A", 1.5) +
            L((16, 15), (16, 23), c="S", w=1.6) + P("M10 29 H22 L16 23 Z", "S", 1, "S"))

@icon("dp-soudure")
def _():
    # symbole de soudure : flèche, ligne de référence, triangle de soudure d'angle (bêta 0.13)
    return (L((3, 27), (12, 14), c="S", w=1.6) + P("M3 27 L4 22 L7 24 Z", "S", 1, "S") + L((12, 14), (30, 14), c="S", w=1.6) +
            P("M18 14 V22 L25 14", "A", 1.6) + L((12, 10.5), (15, 10.5), c="S", w=1) + L((17, 10.5), (20, 10.5), c="S", w=1) +
            L((22, 10.5), (25, 10.5), c="S", w=1) + L((27, 10.5), (30, 10.5), c="S", w=1))

@icon("f-tole")
def _():
    # tôle pliée en U (bêta 0.12) : plaque et deux rabats d'équerre, plis arrondis, vue en perspective
    return (P("M6 7 V21 Q6 25 10 25 H22 Q26 25 26 21 V7", "S", 3.2) + P("M6 7 L10 4 V18 Q10 21 13 21 H22", "S", 1.4) +
            L((26, 7), (29, 4), c="S", w=1.4) + L((29, 4), (29, 18), c="S", w=1.4) + L((10, 25), (13, 21), c="A", w=1.4))

@icon("f-developpe")
def _():
    # développé : plaque et rabats dépliés en croix, lignes de pliage en trait mixte (bêta 0.12)
    return (P("M10 3 H22 V10 H29 V22 H22 V29 H10 V22 H3 V10 H10 Z", "S", 1.8, "F") +
            L((10, 10), (22, 10), c="A", w=1.2) + L((10, 22), (22, 22), c="A", w=1.2) +
            L((10, 10), (10, 22), c="A", w=1.2) + L((22, 10), (22, 22), c="A", w=1.2))

def main():
    import shutil
    if shutil.which("rsvg-convert") is None:
        sys.exit("rsvg-convert introuvable (Fedora : sudo dnf install librsvg2-tools ; Ubuntu : sudo apt install librsvg2-bin)")
    os.makedirs(SVG_DIR, exist_ok=True)
    files = []
    for theme, colors in THEMES.items():
        d = os.path.join(OUT, theme)
        os.makedirs(d, exist_ok=True)
        for name, body in sorted(ICONS.items()):
            svg = ('<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32" viewBox="0 0 32 32">' + body + "</svg>")
            for k, v in colors.items():
                svg = svg.replace("{" + k + "}", v)
            if theme == "dark":
                with open(os.path.join(SVG_DIR, name + ".svg"), "w") as f:
                    f.write(svg)
            for size, suffix in ((32, ""), (64, "@2x")):
                png = os.path.join(d, f"{name}{suffix}.png")
                subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size), "-o", png],
                               input=svg.encode(), check=True)
                files.append(os.path.relpath(png, os.path.join(ROOT, "src", "resources")))
    qrc = os.path.join(ROOT, "src", "resources", "icons.qrc")
    with open(qrc, "w") as f:
        f.write('<!DOCTYPE RCC>\n<RCC version="1.0">\n    <qresource prefix="/">\n')
        for p in sorted(files):
            f.write(f'        <file>{p}</file>\n')
        f.write("    </qresource>\n</RCC>\n")
    print(f"{len(ICONS)} icônes x {len(THEMES)} thèmes -> {OUT}")


if __name__ == "__main__":
    main()
