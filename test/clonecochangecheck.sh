#!/usr/bin/env bash
# clonecochangecheck.sh — --clones' cochange="C/T" column (src/clonecochange.h): of the last cochange_window= first-parent commits,
# T changed at least one member's LINES and C changed two or more. A report, never a gate (research plan 2026-12-18, Q10).
#
# Fixture: one git repo, one Python file holding the clone pair f / g with an unrelated function h and a top-level `-- 1` between them.
#   c1  writes the file                          the birth of both members: not an edit, not counted
#   c2  edits f and g                            together 1, touched 1
#   c3  edits f                                  touched 2
#   c4  inserts lines at the top                 shifts both spans, touches neither
#   c5  edits h (between f and g)                touches neither: LINE-level, where a file-level rate would count it
#   c6  turns `-- 1` into `++ 1`, edits g        touched 3. The hunk prints `--- 1` and `+++ 1`: a parser that read those as
#                                                file headers would drop g's hunk after them
#   c7  edits f and g                            together 2, touched 4
#   working tree: lines inserted at the top, f edited, uncommitted — not a commit, so not counted; spans must map through it
#   (A) the pair's row says cochange="2/4" and the root cochange_window="7"
#   (B) the same file outside git: no cochange= and no cochange_window= (the column needs history)
#   (C) two runs byte-identical
#   (D) PREMISE: the pair is one type-2 row (the column has a row to sit on)
#
# Usage: test/clonecochangecheck.sh [BIN]   (default build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "clonecochangecheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false -c core.autocrlf=false )

# write the file: $1 top lines, $2 f's constant, $3 g's constant, $4 h's constant, $5 1 = the `-- 1` line, 0 = `++ 1` in its place
write() {
    local top="$1" fc="$2" gc="$3" hc="$4" dash="$5"
    {
        for (( i = 0; i < top; i++ )); do echo "# header line $i"; done
        cat <<EOF
def f(items, rate):
    total = 0
    for item in items:
        if item.count > 0:
            total += item.price * item.count
    return round(total * rate, $fc)


def h(xs):
    return [x * $hc for x in xs]
EOF
        if [ "$dash" = 1 ]; then echo "-- 1"; else echo "++ 1"; fi
        cat <<EOF


def g(rows, factor):
    acc = 0
    for row in rows:
        if row.count > 0:
            acc += row.price * row.count
    return round(acc * factor, $gc)
EOF
    } > "$R/m.py"
}
R="$TMP/repo"; mkdir -p "$R"; "${G[@]}" -C "$R" init -q
c(){ "${G[@]}" -C "$R" add -A && "${G[@]}" -C "$R" commit -q -m "$1"; }
write 0 2 2 3 1; c c1
write 0 3 3 3 1; c c2
write 0 4 3 3 1; c c3
write 5 4 3 3 1; c c4
write 5 4 3 7 1; c c5
write 5 4 5 7 0; c c6
write 5 6 6 7 0; c c7
write 8 9 6 7 0          # the working tree: shifted and f edited, uncommitted

out="$( "$BIN" "$R" --clones 2>/dev/null )"
row="$( printf '%s' "$out" | grep -o '<group type="2"[^>]*>' | head -1 )"
if [ -n "$row" ]; then ok "(D) premise: f | g is a type-2 row"
else no "(D) premise: no type-2 row for f | g: $( printf '%s' "$out" | grep -o '<clones [^>]*>' )"; fi
case "$row" in
    *'cochange="2/4"'*) ok "(A) cochange=\"2/4\": 2 commits edited both, 4 edited one or more (birth, shift, h and the working tree not counted)";;
    *)                  no "(A) expected cochange=\"2/4\": $row";;
esac
win="$( printf '%s' "$out" | grep -o '<clones [^>]*>' | grep -o 'cochange_window="[0-9]*"' )"
if [ "$win" = 'cochange_window="7"' ]; then ok "(A) cochange_window=\"7\" (the whole 7-commit history)"
else no "(A) expected cochange_window=\"7\", got '${win}'"; fi
if printf '%s' "$out" | grep -q 'cochange_unread'; then no "(A) cochange_unread on a readable history"
else ok "(A) no cochange_unread"; fi

N="$TMP/nogit"; mkdir -p "$N"; cp "$R/m.py" "$N/"
outn="$( "$BIN" "$N" --clones 2>/dev/null )"
if printf '%s' "$outn" | grep -q '<group type="2"'; then
    if printf '%s' "$outn" | grep -qE ' cochange="| cochange_window=| cochange_unread='; then no "(B) a tree outside git carries the column"
    else ok "(B) outside git: the row is there, the column is not"; fi
else no "(B) premise: no type-2 row outside git"; fi

"$BIN" "$R" --clones > "$TMP/r1" 2>/dev/null; "$BIN" "$R" --clones > "$TMP/r2" 2>/dev/null
if ! grep -q ' cochange="' "$TMP/r1"; then no "(C) premise: the run compared carries no cochange= row"
elif cmp -s "$TMP/r1" "$TMP/r2"; then ok "(C) two runs byte-identical, cochange= rows included"
else no "(C) two runs differ"; fi

if [ "$fail" -eq 0 ]; then echo "clonecochangecheck: PASS"; exit 0; fi
echo "clonecochangecheck: FAIL"; exit 1
