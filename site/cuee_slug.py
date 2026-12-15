# Copyright 2026 Dr. Natthakorn Kasamsumran (NKR), ESID Research Laboratory, Chulalongkorn University
# SPDX-License-Identifier: Apache-2.0
"""Heading anchors for the docs site, identical to GitHub's (and tools/check_repo.py).

Python-Markdown's default slugify drops non-ASCII letters, and pymdownx's drops Thai
vowel and tone marks, so links such as `#174-การจัดการเรียนการสอนในชั้น` would break.
This keeps every letter, mark and number, lower-cases, and turns spaces into '-'.
"""
import re
import unicodedata


def slugify(value, separator="-"):
    text = re.sub(r"<[^>]+>", "", value).replace("`", "").strip().lower()
    out = []
    for ch in text:
        cat = unicodedata.category(ch)
        if ch in (" ", "-"):
            out.append(separator)
        elif ch == "_" or cat[0] in ("L", "M", "N"):
            out.append(ch)
    return "".join(out)
