#!/usr/bin/env python3
# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""Repository checks that need no board and no ModusToolbox (run in CI).

    python3 tools/check_repo.py

1. Every relative link in the Markdown files points to an existing file, and
   every #anchor to an existing heading (GitHub's heading-slug rules).
2. docs/en and docs/th contain the same guide files.
3. proj_cm33_ns/services/web_page.c matches the web sources
   (decompressed, so a different zlib version does not matter):
   after editing proj_cm33_ns/web/*, run `python3 tools/embed_web.py`.
4. APP_FW_VERSION in shared/include/app_shared.h has a CHANGELOG entry.
"""
import gzip
import pathlib
import re
import sys
import unicodedata

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "tools"))
SKIP_DIRS = {".git", "bsps", "node_modules", "build", "libs", "dist"}

errors = []


def md_files():
    for p in ROOT.rglob("*.md"):
        if not any(part in SKIP_DIRS for part in p.relative_to(ROOT).parts):
            yield p


def slug(text: str) -> str:
    """GitHub heading anchor: lower case, drop punctuation, spaces to '-'."""
    text = re.sub(r"<[^>]+>", "", text)                       # inline HTML
    text = re.sub(r"\[([^\]]*)\]\([^)]*\)", r"\1", text)      # links -> text
    text = text.replace("`", "").strip().lower()
    out = []
    for ch in text:
        cat = unicodedata.category(ch)
        if ch in (" ", "-"):
            out.append("-")
        elif ch == "_" or cat[0] in ("L", "M", "N"):
            out.append(ch)
    return "".join(out)


def anchors(path: pathlib.Path):
    seen = {}
    result = set()
    in_code = False
    for line in path.read_text(encoding="utf-8").splitlines():
        if line.lstrip().startswith("```"):
            in_code = not in_code
            continue
        m = re.match(r"^(#{1,6})\s+(.*?)\s*#*\s*$", line)
        if m and not in_code:
            s = slug(m.group(2))
            n = seen.get(s, 0)
            seen[s] = n + 1
            result.add(s if n == 0 else f"{s}-{n}")
    return result


LINK = re.compile(r"(?<!!)\[[^\]]*\]\(([^)\s]+)\)|<img[^>]+src=\"([^\"]+)\"|!\[[^\]]*\]\(([^)\s]+)\)")


def check_links():
    cache = {}
    for md in md_files():
        text = md.read_text(encoding="utf-8")
        text = re.sub(r"```.*?```", "", text, flags=re.S)        # ignore code blocks
        for m in LINK.finditer(text):
            target = next(g for g in m.groups() if g)
            if re.match(r"^[a-z]+:", target) or target.startswith("mailto:"):
                continue                                         # external
            path_part, _, frag = target.partition("#")
            dest = md if path_part == "" else (md.parent / path_part).resolve()
            rel = md.relative_to(ROOT)
            if not dest.exists():
                errors.append(f"{rel}: missing file {target}")
                continue
            if frag and dest.suffix == ".md":
                if dest not in cache:
                    cache[dest] = anchors(dest)
                if frag not in cache[dest]:
                    errors.append(f"{rel}: missing anchor {target}")


def check_doc_pairs():
    en = {p.name for p in (ROOT / "docs/en").glob("*.md")}
    th = {p.name for p in (ROOT / "docs/th").glob("*.md")}
    for name in sorted(en ^ th):
        errors.append(f"docs/en and docs/th differ: {name} exists in only one")


def check_web_page():
    from embed_web import build_html
    src = (ROOT / "proj_cm33_ns/services/web_page.c").read_text(encoding="ascii")
    body = src[src.index("{") + 1: src.rindex("}")]
    data = bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", body))
    if gzip.decompress(data) != build_html():
        errors.append("web_page.c is out of date: run `python3 tools/embed_web.py` and commit the result")


def check_version():
    hdr = (ROOT / "shared/include/app_shared.h").read_text(encoding="utf-8")
    ver = re.search(r'#define\s+APP_FW_VERSION\s+"([^"]+)"', hdr).group(1)
    log = (ROOT / "CHANGELOG.md").read_text(encoding="utf-8")
    if not re.search(rf"^## \[?{re.escape(ver)}\]?", log, flags=re.M):
        errors.append(f"CHANGELOG.md has no entry for APP_FW_VERSION {ver}")


def main() -> int:
    check_links()
    check_doc_pairs()
    check_web_page()
    check_version()
    for e in errors:
        print("ERROR:", e)
    print(f"check_repo: {len(errors)} problem(s)")
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
