#!/usr/bin/env python3
"""Notice d'utilisation de VLCAD en PDF (bêta 0.15).

    python3 tools/notice/build_notice.py --lang fr --images <dossier des captures> --out VLCAD-Notice-fr.pdf

Source : docs/notice/<lang>.md (Markdown, en-tête YAML simple). Une image « ![Légende](image:nom) » renvoie à
<images>/<nom>.png, capture faite par « vlcad --no-splash --lang=<lang> --capture-notice=<images> ». La version
(VLCAD_VERSION_LABEL) est lue dans CMakeLists.txt. Mise en page : weasyprint (CSS pour l'impression), A4, couverture,
sommaire avec numéros de page, en-têtes et pieds de page.

Dépendances : pip install markdown weasyprint
"""
import argparse
import datetime
import html
import pathlib
import re
import sys

import markdown
from weasyprint import HTML

ROOT = pathlib.Path(__file__).resolve().parents[2]

TEXTS = {
    "fr": {"toc": "Sommaire", "version": "Version", "doc": "Notice d'utilisation", "fig": "Figure",
           "authors": "Luigi Laplace et Vincent Belloy", "page": "Page", "date": "%d/%m/%Y"},
    "en": {"toc": "Contents", "version": "Version", "doc": "User manual", "fig": "Figure",
           "authors": "Luigi Laplace and Vincent Belloy", "page": "Page", "date": "%d %B %Y"},
}

CSS = r"""
@page {
  size: A4; margin: 22mm 18mm 20mm 18mm;
  @top-left { content: string(doctitle); font-size: 8pt; color: #6b7480; }
  @top-right { content: string(chapter); font-size: 8pt; color: #6b7480; }
  @bottom-center { content: counter(page) " / " counter(pages); font-size: 8pt; color: #6b7480; }
}
@page cover { margin: 0; @top-left { content: none } @top-right { content: none } @bottom-center { content: none } }
@page toc { @top-right { content: none } }
html { font-family: "DejaVu Sans", "Segoe UI", Arial, sans-serif; font-size: 10pt; line-height: 1.45; color: #1d232b; }
.doctitle { string-set: doctitle content(); display: none; }
section.cover { page: cover; height: 297mm; position: relative; background: #f4f6f9; }
section.cover img.logo { position: absolute; top: 52mm; left: 25mm; width: 160mm; }
section.cover .title { position: absolute; top: 140mm; left: 25mm; right: 25mm; font-size: 30pt; font-weight: bold; color: #1d3557; }
section.cover .subtitle { position: absolute; top: 158mm; left: 25mm; right: 25mm; font-size: 13pt; color: #44505e; }
section.cover .meta { position: absolute; bottom: 30mm; left: 25mm; right: 25mm; font-size: 11pt; color: #44505e; }
section.cover .meta b { color: #1d3557; }
nav.toc { page: toc; break-after: page; }
nav.toc h1 { string-set: chapter ""; }
nav.toc ol { list-style: none; padding: 0; }
nav.toc li { margin: 2.2mm 0; }
nav.toc li.h2 { margin: 0.8mm 0 0.8mm 7mm; font-size: 9pt; }
nav.toc a { color: #1d232b; text-decoration: none; }
nav.toc a::after { content: leader(".") target-counter(attr(href), page); color: #6b7480; }
nav.toc li.h1 a { font-weight: bold; }
h1 { string-set: chapter content(); break-before: page; font-size: 20pt; color: #1d3557; border-bottom: 2px solid #e07a1f;
     padding-bottom: 2mm; margin-top: 0; }
h1 .num, h2 .num { color: #e07a1f; margin-right: 2mm; }
h2 { font-size: 13.5pt; color: #1d3557; margin-top: 7mm; break-after: avoid; }
h3 { font-size: 11pt; color: #1d3557; break-after: avoid; }
p, li { orphans: 3; widows: 3; }
code { font-family: "DejaVu Sans Mono", monospace; font-size: 8.8pt; background: #eef1f5; padding: 0 1mm; border-radius: 1mm; }
kbd { font-family: "DejaVu Sans", sans-serif; font-size: 8pt; border: 0.3mm solid #9aa3ad; border-bottom-width: 0.6mm;
      border-radius: 1mm; padding: 0 1.2mm; background: #fbfbfc; white-space: nowrap; }
table { border-collapse: collapse; width: 100%; margin: 3mm 0; font-size: 9pt; break-inside: auto; }
th { background: #1d3557; color: white; text-align: left; padding: 1.5mm 2mm; }
td { border-bottom: 0.2mm solid #d5dae0; padding: 1.3mm 2mm; vertical-align: top; }
tr { break-inside: avoid; }
blockquote { margin: 4mm 0; padding: 2.5mm 4mm; background: #fff4e8; border-left: 1.2mm solid #e07a1f; color: #4a3a2a; }
blockquote p { margin: 0; }
figure { margin: 4mm 0 5mm 0; text-align: center; break-inside: avoid; }
figure img { max-width: 100%; max-height: 120mm; border: 0.3mm solid #c3cad2; }
figure img.strip { max-height: 30mm; }
figure figcaption { font-size: 8.5pt; color: #44505e; margin-top: 1.5mm; font-style: italic; }
figure figcaption b { font-style: normal; color: #1d3557; }
"""


def front_matter(text):
    meta = {}
    if text.startswith("---"):
        end = text.index("\n---", 3)
        for line in text[3:end].strip().splitlines():
            if ":" in line:
                k, v = line.split(":", 1)
                meta[k.strip()] = v.strip()
        text = text[end + 4:]
    return meta, text


def version_label():
    m = re.search(r'set\(VLCAD_VERSION_LABEL "([^"]+)"\)', (ROOT / "CMakeLists.txt").read_text(encoding="utf-8"))
    return m.group(1) if m else "?"


def build(lang, images, out):
    t = TEXTS[lang]
    meta, body = front_matter((ROOT / "docs" / "notice" / f"{lang}.md").read_text(encoding="utf-8"))
    images = pathlib.Path(images).resolve()
    missing = []
    figno = [0]

    def figure(m):
        caption, name = m.group(1), m.group(2)
        path = images / f"{name}.png"
        if not path.exists():
            missing.append(name)
            return f"<p><b>[{html.escape(name)}]</b></p>"
        figno[0] += 1
        cls = ' class="strip"' if name.startswith("ruban-") else ""
        cap = markdown.markdown(caption)[3:-4]   # légende en Markdown, sans <p>
        return (f'\n<figure><img{cls} src="{path.as_uri()}" alt=""><figcaption><b>{t["fig"]} {figno[0]}.</b> {cap}'
                f"</figcaption></figure>\n")

    body = re.sub(r"!\[([^\]]*)\]\(image:([a-z0-9-]+)\)", figure, body)
    content = markdown.markdown(body, extensions=["tables", "sane_lists"], output_format="html5")

    # Titres numérotés et ancrés, sommaire.
    toc = []
    counters = [0, 0]

    def heading(m):
        level, title = int(m.group(1)), m.group(2)
        if level == 1:
            counters[0] += 1
            counters[1] = 0
            num = f"{counters[0]}."
        else:
            counters[1] += 1
            num = f"{counters[0]}.{counters[1]}"
        anchor = f"s{counters[0]}-{counters[1]}"
        toc.append((level, num, re.sub("<[^>]+>", "", title), anchor))
        return f'<h{level} id="{anchor}"><span class="num">{num}</span> {title}</h{level}>'

    content = re.sub(r"<h([12])>(.*?)</h\1>", heading, content)
    toc_html = "".join(
        f'<li class="h{lv}"><a href="#{a}">{n} {html.escape(title)}</a></li>' for lv, n, title, a in toc)

    version = version_label()
    today = datetime.date.today()
    date = today.strftime(t["date"]) if lang == "fr" else today.strftime("%-d %B %Y")
    title = meta.get("title", t["doc"])
    logo = (ROOT / "docs" / "images" / "logo.png").as_uri()
    page = f"""<!DOCTYPE html><html lang="{lang}"><head><meta charset="utf-8"><title>VLCAD — {html.escape(title)}</title><style>{CSS}</style></head><body>
<span class="doctitle">VLCAD {html.escape(version)} — {html.escape(title)}</span>
<section class="cover"><img class="logo" src="{logo}" alt="VLCAD">
<div class="title">{html.escape(title)}</div><div class="subtitle">{html.escape(meta.get('subtitle', ''))}</div>
<div class="meta"><b>VLCAD {html.escape(version)}</b> — {date}<br>{t['authors']}<br>vlcad.crea-dictive.fr · github.com/Luigi084/VLCAD</div></section>
<nav class="toc"><h1>{t['toc']}</h1><ol>{toc_html}</ol></nav>
{content}
</body></html>"""
    if missing:
        print(f"captures manquantes ({lang}) : {', '.join(missing)}", file=sys.stderr)
        return 1
    HTML(string=page, base_url=str(ROOT)).write_pdf(out)
    print(f"{out} : {figno[0]} figure(s), {len(toc)} titre(s)")
    return 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lang", required=True, choices=sorted(TEXTS))
    ap.add_argument("--images", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    return build(a.lang, a.images, a.out)


if __name__ == "__main__":
    sys.exit(main())
