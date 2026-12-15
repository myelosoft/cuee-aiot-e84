#!/usr/bin/env python3
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""Build the project website for GitHub Pages into build/site/out/.

    python3 tools/build_site.py            # landing page + live demo + docs (needs mkdocs-material)
    python3 tools/build_site.py --no-docs  # landing page + live demo only (no extra packages)
    python3 tools/build_site.py --serve    # build, then serve on http://127.0.0.1:8000/cuee-aiot-e84/

Layout of the result (the site lives under /cuee-aiot-e84/ on GitHub Pages):
    index.html, assets/      landing page (site/index.html, site/assets/)
    demo/                    the real dashboard page (proj_cm33_ns/web/) + site/demo/mock-api.js
    docs/                    MkDocs Material site built from docs/ (site/mkdocs.yml)

The GitHub Actions workflow .github/workflows/pages.yml runs this on every push to main.
"""
import argparse
import functools
import http.server
import os
import pathlib
import re
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SITE = ROOT / "site"
BUILD = ROOT / "build" / "site"
OUT = BUILD / "out"
DOCS_SRC = BUILD / "docs-src"
REPO = "https://github.com/myelosoft/cuee-aiot-e84"
BASE = "/cuee-aiot-e84"
HOME = "https://myelosoft.github.io/cuee-aiot-e84/"

sys.path.insert(0, str(ROOT / "tools"))
from embed_web import build_html  # noqa: E402  (dashboard.html with its .js inlined)


def fw_version() -> str:
    text = (ROOT / "shared/include/app_shared.h").read_text(encoding="utf-8")
    return re.search(r'#define APP_FW_VERSION\s+"([^"]+)"', text).group(1)


# --------------------------------------------------------------------------- demo
DEMO_BANNER = """
<div id="cueeDemo" style="position:fixed;left:50%;bottom:14px;transform:translateX(-50%);z-index:9999;
 display:flex;gap:10px;align-items:center;padding:8px 10px 8px 14px;border-radius:999px;font:600 13px/1.2 system-ui,sans-serif;
 background:rgba(10,15,26,.92);color:#e8edf7;border:1px solid rgba(242,139,59,.6);box-shadow:0 10px 30px rgba(0,0,0,.45)">
 <span style="width:8px;height:8px;border-radius:50%;background:#f28b3b;box-shadow:0 0 10px #f28b3b"></span>
 <span>DEMO · simulated board · ข้อมูลจำลอง ไม่ได้ต่อบอร์ดจริง</span>
 <a href="../" target="_top" style="color:#0b0f18;background:#f28b3b;padding:5px 11px;border-radius:999px;text-decoration:none">← Home</a>
 <button onclick="this.parentNode.remove()" aria-label="close" style="all:unset;cursor:pointer;color:#8d99b0;padding:0 4px">✕</button>
</div>
"""


def build_demo(out: pathlib.Path) -> None:
    html = build_html(ROOT / "proj_cm33_ns/web/dashboard.html").decode("utf-8")
    head = ('<script>window.CUEE_DEMO_VERSION=%r;</script>\n<script src="mock-api.js"></script>\n'
            '<meta name="robots" content="noindex">\n' % fw_version())
    html = html.replace("<head>", "<head>\n" + head, 1)
    html = html.replace("</body>", DEMO_BANNER + "</body>", 1)
    out.mkdir(parents=True, exist_ok=True)
    (out / "index.html").write_text(html, encoding="utf-8")
    shutil.copy2(SITE / "demo/mock-api.js", out / "mock-api.js")


# --------------------------------------------------------------------------- docs
LINK = re.compile(r'(\]\(|src=")([^)"#\s]+)(#[^)"\s]*)?([)"])')

DOCS_HOME = """---
hide: [navigation, toc]
---
# AIoT PSoC™ Edge E84 · Documentation

Open firmware for the TESAIoT Development Kit (Infineon PSoC™ Edge E84) ·
เฟิร์มแวร์เปิดสำหรับ TESAIoT Development Kit

<div class="lang-cards" markdown>
<a href="th/"><b>ภาษาไทย</b>เริ่มต้นใช้งาน ฮาร์ดแวร์ ฟีเจอร์ การสอน และการพัฒนา — 19 หัวข้อ</a>
<a href="en/"><b>English</b>Getting started, hardware, features, teaching and development — 19 guides</a>
</div>

[← Project home]({home}) · [Live demo]({home}demo/) · [Source on GitHub]({repo})
"""


def prepare_docs() -> None:
    if DOCS_SRC.exists():
        shutil.rmtree(DOCS_SRC)
    # docs-src sits where docs/ sits relative to the repository root, so ../ resolves the same way
    shutil.copytree(ROOT / "docs", DOCS_SRC)
    for md in DOCS_SRC.rglob("*.md"):
        rewrite_links_relative_to_repo(md)
    (DOCS_SRC / "index.md").write_text(DOCS_HOME.format(home=HOME, repo=REPO), encoding="utf-8")
    (DOCS_SRC / "assets").mkdir(exist_ok=True)
    shutil.copy2(SITE / "docs-extra.css", DOCS_SRC / "assets/extra.css")


def rewrite_links_relative_to_repo(md: pathlib.Path) -> None:
    """Rewrite with paths computed against the real docs/ folder (same relative layout)."""
    rel = md.relative_to(DOCS_SRC)
    real = ROOT / "docs" / rel
    text = md.read_text(encoding="utf-8")

    def fix(m):
        target = m.group(2)
        if re.match(r"^[a-z]+:", target) or target.startswith("/"):
            return m.group(0)
        resolved = (real.parent / target).resolve()
        try:
            resolved.relative_to((ROOT / "docs").resolve())
            return m.group(0)                     # stays inside the docs site
        except ValueError:
            pass
        repo_path = resolved.relative_to(ROOT).as_posix()
        kind = "tree" if resolved.is_dir() else "blob"
        return f"{m.group(1)}{REPO}/{kind}/main/{repo_path}{m.group(3) or ''}{m.group(4)}"

    new = LINK.sub(fix, text)
    if new != text:
        md.write_text(new, encoding="utf-8")


def build_docs() -> None:
    prepare_docs()
    env = dict(os.environ, PYTHONPATH=str(SITE) + os.pathsep + os.environ.get("PYTHONPATH", ""))
    subprocess.run([sys.executable, "-m", "mkdocs", "build", "--strict", "--clean", "-f", str(SITE / "mkdocs.yml")],
                   check=True, env=env)


# --------------------------------------------------------------------------- landing
def build_landing(out: pathlib.Path) -> None:
    html = (SITE / "index.html").read_text(encoding="utf-8").replace("{{VERSION}}", fw_version())
    (out / "index.html").write_text(html, encoding="utf-8")
    shutil.copytree(SITE / "assets", out / "assets", dirs_exist_ok=True)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--no-docs", action="store_true", help="skip the MkDocs part")
    ap.add_argument("--serve", action="store_true", help="serve the result on http://127.0.0.1:8000/cuee-aiot-e84/")
    a = ap.parse_args()

    if OUT.exists():
        shutil.rmtree(OUT)
    OUT.mkdir(parents=True)
    if not a.no_docs:
        build_docs()                              # first: mkdocs --clean empties its own folder only
    build_landing(OUT)
    build_demo(OUT / "demo")
    print(f"site built in {OUT}")

    if a.serve:
        root = BUILD / "serve"
        if root.exists():
            shutil.rmtree(root)
        root.mkdir(parents=True)
        shutil.copytree(OUT, root / BASE.strip("/"))
        handler = functools.partial(http.server.SimpleHTTPRequestHandler, directory=str(root))
        print(f"open http://127.0.0.1:8000{BASE}/  (Ctrl+C to stop)")
        http.server.ThreadingHTTPServer(("127.0.0.1", 8000), handler).serve_forever()


if __name__ == "__main__":
    main()
