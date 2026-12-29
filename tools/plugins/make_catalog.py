#!/usr/bin/env python3
"""Catalogue des plugins (plugins.json) à partir des programmes compilés.

  make_catalog.py <dossier des programmes> <adresse de téléchargement>

Programmes attendus : vlcad-plugin-<id>-<système>[.exe], système = windows-x64, linux-x64 ou macos. Chacun est renommé
avec sa version ; plugins.json est écrit à côté. Erreur s'il
manque Windows ou Linux ; macOS manquant : simple avertissement.
"""
import hashlib
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SYSTEMS = {"windows-x64": ".exe", "linux-x64": "", "macos": ""}

dist, base = pathlib.Path(sys.argv[1]), sys.argv[2].rstrip("/")
plugins = []
for desc in sorted((ROOT / "plugins").glob("*/plugin.json")):
    p = json.loads(desc.read_text(encoding="utf-8"))
    p["files"] = {}
    for system, ext in SYSTEMS.items():
        src = dist / f"vlcad-plugin-{p['id']}-{system}{ext}"
        dst = dist / f"vlcad-plugin-{p['id']}-{p['version']}-{system}{ext}"
        if system == "macos" and not src.exists():
            print(f"::warning title=Plugins::{p['id']} publié sans version macOS.")
            continue
        src.rename(dst)
        data = dst.read_bytes()
        p["files"][system] = {"url": f"{base}/{dst.name}", "size": len(data), "sha256": hashlib.sha256(data).hexdigest()}
    plugins.append(p)
(dist / "plugins.json").write_text(json.dumps({"plugins": plugins}, ensure_ascii=False, indent=1) + "\n", encoding="utf-8")
print(", ".join(f"{p['id']} {p['version']}" for p in plugins))
