#!/usr/bin/env python3
"""Génère le site GitHub Pages : page de flash (ESP Web Tools), tuto, binaires.

Usage : build_site.py --bins DOSSIER --out DOSSIER --version X.Y.Z
  DOSSIER des binaires : ledarcade-<cible>-factory.bin (flash USB, en 0x0) et
  ledarcade-<cible>-app.bin (mise à jour sans fil), pour chaque cible (esp32, esp32s3).

Mises à jour sans fil : l'appareil lit flash/<cible>/manifest.json (version, taille, md5)
puis télécharge flash/<cible>/firmware.bin.
"""
import argparse, hashlib, json, shutil, sys
from pathlib import Path

import markdown

ROOT = Path(__file__).resolve().parent.parent
TARGETS = [  # (nom de fichier, chipFamily ESP Web Tools, libellé)
    ("esp32", "ESP32", "ESP32 (WROOM, DevKit…)"),
    ("esp32s3", "ESP32-S3", "ESP32-S3"),
]

CSS = """
:root{color-scheme:light dark;--bg:#fff;--fg:#1c1e21;--mut:#5d6470;--acc:#d9480f;--card:#f4f5f7;--bd:#d9dce1}
@media(prefers-color-scheme:dark){:root{--bg:#14161a;--fg:#e8eaed;--mut:#9aa3b0;--acc:#ff8a4c;--card:#1d2026;--bd:#323740}}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--fg);font:16px/1.6 system-ui,sans-serif}
main{max-width:46rem;margin:0 auto;padding:1.5rem 1rem 4rem}
nav{display:flex;gap:1rem;flex-wrap:wrap;padding:.8rem 1rem;border-bottom:1px solid var(--bd)}
nav a{color:var(--fg);text-decoration:none;font-weight:600}nav a:hover{color:var(--acc)}
a{color:var(--acc)}h1,h2,h3{line-height:1.25}h2{margin-top:2rem;border-bottom:1px solid var(--bd);padding-bottom:.3rem}
table{border-collapse:collapse;width:100%;display:block;overflow-x:auto}th,td{border:1px solid var(--bd);padding:.35rem .6rem;text-align:left}
code{background:var(--card);padding:.1rem .3rem;border-radius:4px}pre{background:var(--card);padding:.8rem;border-radius:8px;overflow-x:auto}pre code{padding:0}
.card{background:var(--card);border:1px solid var(--bd);border-radius:12px;padding:1rem 1.2rem;margin:1rem 0}
.mut{color:var(--mut);font-size:.9rem}
esp-web-install-button button{background:var(--acc);color:#fff;border:0;border-radius:8px;padding:.7rem 1.4rem;font-size:1.05rem;font-weight:600;cursor:pointer}
"""

PAGE = """<!doctype html>
<html lang="fr"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>{title} – LEDArcade</title><style>{css}</style></head>
<body><nav><a href="./">LEDArcade</a><a href="./">Flasher</a><a href="tuto.html">Tutoriel</a>
<a href="https://github.com/lstux/LEDsArcade">GitHub</a></nav>
<main>{body}</main></body></html>"""

INDEX = """
<h1>LEDArcade</h1>
<p>Horloge, effets d'ambiance et Tetris sur matrice de LEDs adressables, avec un ESP32.
Version <strong>{version}</strong>.</p>

<div class="card">
<h2 style="margin-top:0;border:0">Installer le firmware</h2>
<p>Branchez l'ESP32 en USB, puis cliquez. Le flash se fait directement depuis le navigateur.</p>
<p>
<script type="module" src="https://unpkg.com/esp-web-tools@10/dist/web/install-button.js?module"></script>
<esp-web-install-button manifest="manifest.json">
  <span slot="unsupported">Navigateur non compatible : utilisez Chrome ou Edge sur ordinateur.</span>
  <span slot="not-allowed">Le flash exige une page en HTTPS.</span>
</esp-web-install-button></p>
<p class="mut">Chrome ou Edge sur ordinateur (Web Serial). Le bouton détecte seul s'il s'agit d'un ESP32 ou d'un ESP32-S3.
Cochez « Effacer » seulement pour repartir d'une configuration vierge : les réglages (broches, Wi-Fi) sont sinon conservés.</p>
</div>

<h2>Ensuite</h2>
<ol>
<li>Le firmware crée un réseau Wi-Fi <code>LEDArcade-XXXX</code> : connectez-vous-y avec votre téléphone.</li>
<li>La page de configuration s'ouvre seule (sinon <code>http://192.168.4.1</code>) : choisissez votre Wi-Fi.</li>
<li>Ouvrez ensuite <code>http://ledarcade.local</code>, réglez vos broches, puis jouez.</li>
</ol>
<p>Le <a href="tuto.html">tutoriel complet</a> détaille le câblage, le premier démarrage et le dépannage.</p>

<h2>Téléchargements</h2>
<ul>
{downloads}
</ul>
<p class="mut">Code source et licence GPL-3.0 : <a href="https://github.com/lstux/LEDsArcade">github.com/lstux/LEDsArcade</a>.
Version non testée sur matériel réel : signalez les problèmes via les « Issues » GitHub.</p>
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bins", required=True, type=Path)
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--version", required=True)
    a = ap.parse_args()

    out = a.out
    if out.exists():
        shutil.rmtree(out)
    (out / "firmware").mkdir(parents=True)
    (out / ".nojekyll").write_text("")

    builds, links = [], []
    for env, chip, label in TARGETS:
        src = a.bins / f"ledarcade-{env}-factory.bin"
        if not src.exists():
            sys.exit(f"binaire manquant : {src}")
        shutil.copy(src, out / "firmware" / src.name)
        app = a.bins / f"ledarcade-{env}-app.bin"
        if not app.exists():
            sys.exit(f"binaire manquant : {app}")
        ota = out / "flash" / env
        ota.mkdir(parents=True)
        shutil.copy(app, ota / "firmware.bin")
        data = app.read_bytes()
        (ota / "manifest.json").write_text(json.dumps({
            "name": "LEDArcade", "target": env, "version": a.version,
            "ota": {"path": "firmware.bin", "size": len(data), "md5": hashlib.md5(data).hexdigest()},
        }, indent=2))
        builds.append({"chipFamily": chip, "parts": [{"path": f"firmware/{src.name}", "offset": 0}]})
        size = src.stat().st_size // 1024
        links.append(f'<li><a href="firmware/{src.name}">{src.name}</a> – {label}, {size} Ko '
                     f'(à écrire à l\'adresse <code>0x0</code>)</li>')

    (out / "manifest.json").write_text(json.dumps(
        {"name": "LEDArcade", "version": a.version, "new_install_prompt_erase": True, "builds": builds},
        indent=2))

    (out / "index.html").write_text(PAGE.format(
        title="Flasher", css=CSS, body=INDEX.format(version=a.version, downloads="\n".join(links))))

    md = markdown.Markdown(extensions=["tables", "fenced_code", "toc", "sane_lists"])
    tuto = md.convert((ROOT / "docs" / "TUTO.md").read_text(encoding="utf-8"))
    (out / "tuto.html").write_text(PAGE.format(title="Tutoriel", css=CSS, body=tuto))
    print(f"site généré dans {out} (version {a.version})")


if __name__ == "__main__":
    main()
