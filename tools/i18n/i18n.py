#!/usr/bin/env python3
"""Textes de l'interface de VLCAD : extraction et vérification des catalogues de traduction.

Les textes sont écrits en français dans les sources et marqués :
  - vt("…") / VT_NOOP("…")            interface (Qt) ;
  - tr("…") / trf("…", {…}) / GT_NOOP("…")   géométrie (src/geom, sans Qt), et geom::tr("…") ailleurs.
Les catalogues src/resources/i18n/<code>.json associent chaque texte français à sa traduction.

  i18n.py check            vérifie tous les catalogues (textes manquants, inutilisés, %1… et balises différents)
  i18n.py missing <code>   textes absents du catalogue <code> (JSON à compléter)
  i18n.py list             tous les textes marqués
Code de sortie 1 si la vérification échoue (utilisé par CTest : test_i18n_catalogs).
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SRC = ROOT / "src"
CATALOGS = SRC / "resources" / "i18n"
LANGS = ["en", "de", "es", "it"]


def tokens(src):
    """(type, début, fin) des littéraux de chaîne et des commentaires."""
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if src.startswith("//", i):
            j = src.find("\n", i)
            j = n if j < 0 else j
            yield ("com", i, j)
            i = j
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            yield ("com", i, j)
            i = j
        elif src.startswith('R"', i) and (i == 0 or not (src[i - 1].isalnum() or src[i - 1] == "_")):
            m = re.match(r'R"([^(]*)\(', src[i:])
            j = src.find(")" + m.group(1) + '"', i) + len(m.group(1)) + 2
            yield ("raw", i, j)
            i = j
        elif c == '"':
            j = i + 1
            while src[j] != '"':
                j += 2 if src[j] == "\\" else 1
            yield ("str", i, j + 1)
            i = j + 1
        elif c == "'" and not (i > 0 and src[i - 1].isalnum()):   # pas les séparateurs 1'000
            j = i + 1
            while src[j] != "'":
                j += 2 if src[j] == "\\" else 1
            i = j + 1
        else:
            i += 1


def unescape(lit):
    body = lit[1:-1]
    out, i = bytearray(), 0
    simple = {"n": 10, "t": 9, "r": 13, "\\": 92, '"': 34, "'": 39, "0": 0, "a": 7, "b": 8, "f": 12, "v": 11, "?": 63}
    raw = body.encode("utf-8")
    while i < len(raw):
        b = raw[i]
        if b == 92:
            e = chr(raw[i + 1])
            if e in simple:
                out.append(simple[e])
                i += 2
                continue
            if e == "x":
                m = re.match(rb"[0-9a-fA-F]+", raw[i + 2:])
                out.append(int(m.group(0), 16))
                i += 2 + len(m.group(0))
                continue
            raise ValueError("échappement non géré : " + body)
        out.append(b)
        i += 1
    return out.decode("utf-8")


MARK = re.compile(r"(?:\bvt|\bVT_NOOP|\bGT_NOOP|\bgeom::tr|(?<![\w:.>])tr|(?<![\w:.>])trf)\s*\(\s*$")


def extract():
    """{texte: [fichier:ligne, …]}"""
    found = {}
    for path in sorted(list(SRC.rglob("*.cpp")) + list(SRC.rglob("*.h"))):
        src = path.read_text(encoding="utf-8")
        rel = path.relative_to(ROOT).as_posix()
        in_geom = rel.startswith("src/geom/")
        toks = [t for t in tokens(src)]
        strs = [(a, b) for k, a, b in toks if k == "str"]
        groups = []
        for a, b in strs:
            if groups and src[groups[-1][1]:a].strip() == "":
                groups[-1] = (groups[-1][0], b)
            else:
                groups.append((a, b))
        for a, b in groups:
            before = src[max(0, a - 40):a]
            m = MARK.search(before)
            if not m:
                continue
            word = m.group(0).split("(")[0].strip()
            if word in ("tr", "trf") and not in_geom:
                continue
            text = "".join(unescape(l) for l in re.findall(r'"(?:[^"\\]|\\.)*"', src[a:b]))
            line = src.count("\n", 0, a) + 1
            found.setdefault(text, []).append(f"{rel}:{line}")
    return found


PH = re.compile(r"%\d+")
TAG = re.compile(r"</?(?:a|b|i|u|br|p|span|table|tr|td|th|html|body|img|div|small|font|h[1-6])\b[^>]*>", re.I)


def tags(s):
    return sorted(re.sub(r"\s.*", "", t.lower()).rstrip(">") for t in TAG.findall(s))


def check_pair(src, dst):
    errs = []
    if sorted(set(PH.findall(src))) != sorted(set(PH.findall(dst))):
        errs.append("espaces réservés %1… différents")
    if tags(src) != tags(dst):
        errs.append("balises HTML différentes")
    amp = lambda t: len(re.findall(r"&(?![a-zA-Z]+;|&)", t))
    if amp(src) == 1 and amp(dst) != 1:
        errs.append("raccourci « & » absent ou en double")
    for marker in ("vlcadfile:", "href="):
        if src.count(marker) != dst.count(marker):
            errs.append(f"« {marker} » différent")
    if src.count("\n") != dst.count("\n") and src.strip() and "\n" in src:
        errs.append("nombre de retours à la ligne différent")
    # Espace avant « : » / « ; » propre au français (« texte : suite ») : pas exigée dans les autres langues.
    french_space = re.match(r" [:;!?]", src) is not None
    if (src.startswith(" ") != dst.startswith(" ") and not french_space) or src.endswith(" ") != dst.endswith(" "):
        errs.append("espace de début ou de fin différent")
    return errs


def load(code):
    p = CATALOGS / f"{code}.json"
    return json.loads(p.read_text(encoding="utf-8")) if p.exists() else {}


def main(argv):
    cmd = argv[1] if len(argv) > 1 else "check"
    found = extract()
    if cmd == "list":
        json.dump(sorted(found), sys.stdout, ensure_ascii=False, indent=1)
        return 0
    if cmd == "missing":
        code = argv[2]
        cat = load(code)
        json.dump({k: "" for k in sorted(found) if k not in cat}, sys.stdout, ensure_ascii=False, indent=1)
        return 0
    if cmd == "check":
        ok = True
        print(f"{len(found)} textes marqués dans les sources")
        for code in LANGS:
            cat = {k: v for k, v in load(code).items() if not k.startswith("@")}
            missing = [k for k in found if k not in cat or not str(cat[k]).strip()]
            unused = [k for k in cat if k not in found]
            bad = []
            for k, v in cat.items():
                if k in found:
                    e = check_pair(k, v)
                    if e:
                        bad.append((k, v, e))
            status = "OK" if not missing and not bad else "ÉCHEC"
            print(f"{code} : {len(cat)} traductions, {len(missing)} manquante(s), {len(unused)} inutilisée(s), "
                  f"{len(bad)} incohérente(s) — {status}")
            for k in missing[:15]:
                print(f"   manquant : {k!r}  ({found[k][0]})")
            for k, v, e in bad[:15]:
                print(f"   {', '.join(e)} : {k!r} -> {v!r}")
            for k in unused[:5]:
                print(f"   inutilisé : {k!r}")
            ok = ok and status == "OK"
        return 0 if ok else 1
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv))
