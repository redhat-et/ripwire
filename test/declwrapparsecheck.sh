#!/usr/bin/env bash
# declwrapparsecheck.sh — L2 (VERB_PERF_AUDIT_1204): a body verb parses each file at most ONCE to find where its declarations start.
#
# THE DEFECT. A served body starts at its declaration, wrapper prefix included (declwrap.h): wrappedDeclStart re-parses the file
# the body is cut from, at answer time. Its memo held ONE tree, and --expand renders its <bodies> section several times (the charged
# render, CL1's refits, PG1's prefix cut, the emission), each walk asking for every requested definition, including the ones the
# budget then omitted. envoy `--expand=encodeHeaders` (195 definitions) ran 551 tree-sitter parses for an answer that shows 5
# bodies: 75.6% of the main thread. Now an answer is memoised per (file content, span), so a re-render asks no grammar again, and a
# body the budget omits on its size alone (its span without any prefix already exceeds what is left) is never parsed for.
#
# THE ARMS (each reads `[stats] decl-wrap asks=N parses=P` off stderr under RIPWIRE_STATS=1; counts, never time):
#   P   PREMISE (every arm) — the answer serves a decorated body FROM its decorator (the re-parse is live: parses >= 1).
#   A   ALL FIT (control). 6 files x 3 decorated `encode` methods, a default --expand: all 18 shown, parses <= their 6 files.
#       Green before the fix too (one render, file-ordered asks): it pins that the memo does not cost a parse.
#   C   MANY NAMESAKES, DEFAULT POSTURE (the envoy shape). 40 files x 1 large `encode`: the page shows a prefix (PG1's offset cut,
#       unserved_next=), so the section is rendered twice. parses <= the distinct files of the SHOWN bodies.
#       Red before the fix: asks=46 parses=46 for 6 shown (every definition parsed for, then the prefix again).
#   B   BUDGET OVERRUN. 24 files x 1 large `encode`, --pack-budget-bytes=4000: parses <= the shown bodies' files, the others omitted
#       on their size alone. Red before the fix: 24 parses for 1 shown body.
#   D   DETERMINISM — two identical B calls are byte-identical on stdout and on the decl-wrap stats line.
#
# Usage:  bash test/declwrapparsecheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/declwrapparsecheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" declwrapparsecheck   # a binary that cannot run fails every arm: stop before them
echo "declwrapparsecheck: BIN=$BIN"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/home" "$TMP/cache" "$TMP/a" "$TMP/b"
export HOME="$TMP/home" XDG_CACHE_HOME="$TMP/cache"

# Fixture A: 6 modules, 3 classes each, every class a decorated `encode` (a small body: all 18 fit the default page).
for f in 1 2 3 4 5 6; do
    : > "$TMP/a/mod$f.py"
    for c in 1 2 3; do
        printf 'class Codec%s%s:\n    @staticmethod\n    def encode( value ):\n        return value + %s\n\n\n' "$f" "$c" "$f$c" >> "$TMP/a/mod$f.py"
    done
    # filler, so the whole file costs more than the bundle and --expand serves bodies (mode="bundle"), not the file
    printf 'def filler%s( x ):\n' "$f" >> "$TMP/a/mod$f.py"
    for l in $( seq 1 60 ); do printf '    x = x * %s + %s  # filler line %s, not a definition\n' "$f" "$l" "$l" >> "$TMP/a/mod$f.py"; done
    printf '    return x\n' >> "$TMP/a/mod$f.py"
done
# Fixtures B and C: 24 / 40 modules, one decorated `encode` each, ~2 KB of body (40 lines).
mkdir -p "$TMP/c"
for f in $( seq 1 40 ); do
    {
        printf 'class Big%s:\n    @staticmethod\n    def encode( value ):\n        total = value\n' "$f"
        for l in $( seq 1 40 ); do printf '        total = total * %s + %s  # step %s of the encoder\n' "$f" "$l" "$l"; done
        printf '        return total\n'
    } > "$TMP/c/big$f.py"
    [ "$f" -le 24 ] && cp "$TMP/c/big$f.py" "$TMP/b/big$f.py"
done

# run TAG DIR ARGS... — one --expand call; out/err/rc land in $TMP/TAG.{out,err,rc}
run(){
    local tag="$1" dir="$2"; shift 2
    ( cd "$dir" && RIPWIRE_STATS=1 "$BIN" . "$@" --legend=compact > "$TMP/$tag.out" 2> "$TMP/$tag.err" ); echo $? > "$TMP/$tag.rc"
}
field(){ sed -n "s/^\[stats\] decl-wrap .*$2=\([0-9][0-9]*\).*/\1/p" "$TMP/$1.err" | tail -1; }
shownFiles(){ grep -o '<b t="[^"]*" l="[^"]*" p="[^"]*"' "$TMP/$1.out" | sed 's/.* p="//; s/"$//' | sort -u | wc -l | tr -d ' '; }
shownBodies(){ grep -o '<b t="' "$TMP/$1.out" | wc -l | tr -d ' '; }

# check TAG NAME MINBODIES — parses <= distinct files of the shown bodies
check(){
    local rc parses asks files bodies
    rc="$( cat "$TMP/$1.rc" )"; parses="$( field "$1" parses )"; asks="$( field "$1" asks )"
    files="$( shownFiles "$1" )"; bodies="$( shownBodies "$1" )"
    if [ "$rc" != 0 ]; then no "$2: --expand exited $rc"; sed 's/^/    /' "$TMP/$1.err" | grep -v '^    \[mem\]' | head -5; return; fi
    if [ -z "$parses" ] || [ -z "$asks" ]; then no "$2: no '[stats] decl-wrap' line on stderr"; return; fi
    if [ "$bodies" -lt "$3" ] || [ "$parses" -lt 1 ] || ! grep -q '@staticmethod' "$TMP/$1.out"; then
        no "$2: premise — want >= $3 bodies served from their decorator and >= 1 parse (bodies=$bodies parses=$parses)"; return
    fi
    ok "$2: premise — $bodies bodies from $files files, served from their decorator (asks=$asks parses=$parses)"
    if [ "$parses" -le "$files" ]; then ok "$2: parses=$parses <= $files (the shown bodies' files)"
    else no "$2: parses=$parses > $files (the shown bodies' files): a file was parsed again, or for a body the answer did not show"; fi
}

# ── A: every body fits ──────────────────────────────────────────────────────────────────────────────────────────
run a "$TMP/a" --expand=encode
check a A 18
if [ "$( shownBodies a )" = 18 ]; then ok "A: premise — all 18 definitions shown"; else no "A: premise — $( shownBodies a ) of 18 definitions shown (want every one)"; fi

# ── B: the budget holds a few; the rest are omitted on their size ───────────────────────────────────────────────
run b "$TMP/b" --expand=encode --pack-budget-bytes=4000
check b B 1
if grep -q 'body omitted (over budget)' "$TMP/b.out"; then ok "B: premise — the budget omitted bodies (markers present)"; else no "B: premise — no omitted body: the arm proves nothing about omitted ones"; fi

# ── C: many namesakes, the default posture — the page serves a prefix ──────────────────────────────────────────
run c "$TMP/c" --expand=encode
check c C 2
if grep -q 'unserved_next=' "$TMP/c.out"; then ok "C: premise — the page served a prefix (unserved_next= names the rest)"; else no "C: premise — no unserved_next=: the page served every definition, so it is not the many-namesake shape"; fi

# ── D: determinism ─────────────────────────────────────────────────────────────────────────────────────────────
run b2 "$TMP/b" --expand=encode --pack-budget-bytes=4000
if cmp -s "$TMP/b.out" "$TMP/b2.out" && [ "$( grep '^\[stats\] decl-wrap' "$TMP/b.err" )" = "$( grep '^\[stats\] decl-wrap' "$TMP/b2.err" )" ]; then
    ok "D: two identical calls — stdout and the decl-wrap line byte-identical"
else
    no "D: two identical calls differ (stdout or the decl-wrap line)"
fi

if [ "$fail" -ne 0 ]; then echo "declwrapparsecheck: FAIL"; exit 1; fi
echo "declwrapparsecheck: OK"
exit 0
