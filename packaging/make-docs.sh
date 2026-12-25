#!/bin/sh
# make-docs.sh <dir> - the documentation as web pages: every .md of docs/
# becomes a page with the same menu, links between pages follow, and the
# pictures and the video go along. Needs pandoc.
# (c) 2026 JCV Games
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
ROOT=$(cd "$(dirname "$0")/.." && pwd)
OUT=$1
[ -n "$OUT" ] || { echo "usage: make-docs.sh <dir>"; exit 1; }
command -v pandoc > /dev/null || { echo "make-docs: pandoc is not installed (sudo apt install pandoc)"; exit 1; }
VER=$(sed -n 's/#define A26_VERSION "\(.*\)"/\1/p' "$ROOT/a26/util.h")
rm -rf "$OUT"
mkdir -p "$OUT/tutorials"
cp -r "$ROOT/docs/img" "$OUT/"
cp "$ROOT/packaging/docs.css" "$OUT/"

# links between pages: .md to .html
cat > "$OUT/links.lua" <<'LUA'
function Link(l)
  if not l.target:match("^%a+:") then l.target = l.target:gsub("%.md$", ".html"):gsub("%.md#", ".html#"):gsub("^video/", "../video/") end
  return l
end
LUA

page() { # source, page, prefix to the root of the pages
    title=$(sed -n 's/^# //p' "$ROOT/docs/$1" | head -1)
    toc=""
    [ "$(grep -c '^## ' "$ROOT/docs/$1")" -gt 4 ] && toc="--toc --toc-depth=2"
    pandoc -f gfm+gfm_auto_identifiers -t html5 --standalone $toc --lua-filter "$OUT/links.lua" \
        --template "$ROOT/packaging/docs.html" -V "base=$3" -V "version=$VER" -M "pagetitle=$title" \
        -o "$OUT/$2" "$ROOT/docs/$1"
}
for f in "$ROOT"/docs/*.md; do b=$(basename "$f" .md); page "$b.md" "$b.html" ""; done
for f in "$ROOT"/docs/tutorials/*.md; do b=$(basename "$f" .md); page "tutorials/$b.md" "tutorials/$b.html" "../"; done
cp "$OUT/guide.html" "$OUT/index.html"
rm "$OUT/links.lua"
