#!/usr/bin/env python3
# make-reference.py - writes docs/reference.md from the comments of
# sdk/arm/a26.h, and docs/classic-reference.md from sdk/classic/classic.h.
# With --check it only says whether the pages are up to date.
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HEADER = os.path.join(ROOT, "sdk/arm/a26.h")
PAGE = os.path.join(ROOT, "docs/reference.md")
CLASSIC = os.path.join(ROOT, "sdk/classic/classic.h")
CLASSIC_PAGE = os.path.join(ROOT, "docs/classic-reference.md")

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
    return write(PAGE, "\n".join(out))


def write(path, text):
    page = re.sub(r"\n{3,}", "\n\n", text) + "\n"
    if "--check" in sys.argv:
        if not os.path.exists(path) or open(path).read() != page:
            print("docs/%s is not up to date: make reference" % os.path.basename(path))
            return 1
        return 0
    open(path, "w").write(page)
    return 0


CLASSIC_INTRO = """# Classic: all the functions

Everything a game for a 4K, 8K, 16K or 32K cartridge can call, as declared in
`sdk/classic/classic.h`, which `#include "assets.h"` brings in. The
[guide of Classic](classic.md) explains how they work together.

`x` goes from 0 to 159 and `y` from 0, at the top, to 87. `p` is a player, 0 or
1, and `m` a missile, 0 or 1. Names of assets come from their files: the
sprite `hero` is `SPR_HERO`, and the same goes for `PF_`, `SFX_`, `SONG_`,
`TEXT_` and `PHRASE_`. `SPR_HERO_FRAMES` and `SPR_HERO_HEIGHT` say how many
frames it has and how many rows.

What a game does not call takes no room in the cartridge.

The page is made from the header by `make reference`.

## The game

| You write | It runs |
|---|---|
| `void on_init()` | once, when the console is turned on |
| `void on_vblank()` | in every frame: the game |
| `void on_overscan()` | in every frame, after the picture; optional |
"""


def classic():
    src = open(CLASSIC).read()
    out = [CLASSIC_INTRO]
    for part in re.split(r"/\*\* @name ", src)[1:]:
        head, _, body = part.partition("*/")
        name, _, more = head.partition("\n")
        out.append("\n## " + name.strip() + "\n")
        if clean(more):
            out.append(clean(more) + "\n")
        out.append("| Call | |\n|---|---|")
        doc = ""
        token = re.compile(r"/\*\*(.*?)\*/|^#define (\w+)(\([^)]*\))?([^\n]*)|^(?:CL_BANK )?((?:unsigned char|void) \w+\([^)]*\))", re.S | re.M)
        for t in token.finditer(body):
            if t.group(1) is not None:
                doc = clean(t.group(1))
                continue
            after = re.search(r"/\*\*<(.*?)\*/", t.group(4) or "")
            if after:
                doc = clean(after.group(1))
            if t.group(5):
                call = re.sub(r"\bunsigned char (?=\w+[,)])", "", re.sub(r"^(unsigned char|void) ", "", t.group(5)))
                if re.search(r"_\(", call):
                    continue                    # the function behind a macro
            else:
                call = t.group(2) + (t.group(3) or "")
            out.append("| `%s` | %s |" % (cell(call), cell(doc)))
            doc = ""
        out.append("")
    out.append("---\n(c) 2026 JCV Games")
    return write(CLASSIC_PAGE, "\n".join(out))


sys.exit(main() | classic())
