#!/usr/bin/env python3
# make-reference.py - writes docs/reference.md from the comments of
# sdk/arm/a26.h. With --check it only says whether the page is up to date.
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "sdk/arm/a26.h")
PAGE = os.path.join(ROOT, "docs/reference.md")

INTRO = """# Runtime reference

Every call, type and constant of the runtime, as declared in
`sdk/arm/a26.h`, which `#include "assets.h"` brings in. Names of assets come
from their files: the sprite `ship` is `SPR_SHIP`, and the same goes for
`SFX_`, `SONG_`, `PHRASE_`, `LOGO_`, `SCENE_` and `pf_`.

The page is made from the header by `make reference`.
"""


def clean(text):
    text = re.sub(r"^\s*\*? ?", "", text, flags=re.M)
    return re.sub(r"\s+", " ", text).strip()


def cell(text):
    return text.replace("|", "\\|")


def main():
    src = open(HEADER).read()
    out = [INTRO]
    pos = 0
    group = re.compile(r"/\*\* @name (.*?)\*/(.*?)/\*\* @\} \*/", re.S)
    for m in group.finditer(src):
        name, _, more = m.group(1).partition("\n")
        name = name.strip()
        more = clean(more).replace("@{", "").strip()
        # "Sound (TIA). Channel 0 plays..." - the title ends at the first full stop
        if ". " in name:
            name, rest = name.split(". ", 1)
            more = rest + " " + more
        out.append("\n## " + name.rstrip(".") + "\n")
        if more:
            out.append(more[0].upper() + more[1:] + "\n")
        rows = []
        body = re.sub(r"/\*\* @\{ \*/", "", m.group(2))
        body = re.sub(r"/\* -+ \*/", "", body)
        doc = ""
        token = re.compile(r"/\*\*(?!<)(.*?)\*/|(typedef struct\s*\{.*?\}\s*\w+;)|(typedef [^{;]*;)|(enum\s*\{.*?\};)|"
                           r"(#define [^\n]*)|([A-Za-z_][^;{}#/]*;)([ \t]*/\*\*<(.*?)\*/)?", re.S)
        for t in token.finditer(body):
            if t.group(1) is not None:
                doc = clean(t.group(1))
                continue
            code = next(g for g in t.groups()[1:6] if g)
            after = clean(t.group(8)) if t.group(8) else ""
            if t.group(2):
                fields = re.sub(r"/\*\*<(.*?)\*/", lambda f: "/* " + clean(f.group(1)) + " */", code, flags=re.S)
                rows.append(("struct", fields, doc))
            else:
                one = re.sub(r"/\*.*?\*/", "", code, flags=re.S)
                rows.append(("line", re.sub(r"\s+", " ", one).strip().rstrip(";"), after or doc))
            if not t.group(6) or after:
                doc = ""
        table = False
        last = None
        for kind, code, text in rows:
            if kind == "struct":
                table = False
                out.append(("\n" + text + "\n" if text else "") + "\n```c\n" + code + "\n```\n")
                last = None
                continue
            if not table:
                out.append("\n| Declaration | |\n|---|---|")
                table = True
            shown = "" if text and text == last else text
            out.append("| `%s` | %s |" % (cell(code), cell(shown)))
            last = text
        out.append("")
    out.append("---\n(c) 2026 JCV Games")
    page = re.sub(r"\n{3,}", "\n\n", "\n".join(out)) + "\n"
    if "--check" in sys.argv:
        if not os.path.exists(PAGE) or open(PAGE).read() != page:
            print("docs/reference.md is not up to date: make reference")
            return 1
        return 0
    open(PAGE, "w").write(page)
    return 0


sys.exit(main())
