#!/usr/bin/env bash
# qdunscannedcheck.sh — CHECK-DEFAULTS (audit U1): --quality-delta's unscanned_langs= names the languages of the change's code
# files that the defect-shape kind has no scanner for (it scans C, C++, Python, Bash and Markdown). A kind's "not checked"
# sentences print only beside a row of that kind, so before this a clean answer on a TypeScript change read as "checked, clean".
# The attribute is present-only and decided from the CHANGED files, so a C++/Python/Bash change keeps every byte it had.
#
# One repo, one commit holding a file of each language below; each arm edits a fresh copy.
#   (p)  premise: the base commit indexes cpp, py, sh, ts, go, json and md files.
#   (a)  a C++ + Python + Bash working-tree edit: no unscanned_langs= anywhere in the answer, full or compact legend.
#   (b)  a TypeScript edit: unscanned_langs="ts" on the root; --legend=full and --legend=compact both define it; --json carries
#        "unscanned_langs":"ts"; the MCP quality_delta tool carries the same key and value (CLI parity).
#   (c)  a TypeScript and a Go edit beside a C++ one: "go,ts" (alphabetical, scanned languages left out).
#   (d)  an UNTRACKED new Go file, never added: "go" (git diff alone would miss it).
#   (e)  JSON and Markdown edits only: absent (not code / scanned).
#   (f)  the TypeScript edit committed (the tree is its HEAD): absent — nothing changed.
#   (g)  --quality-kinds=complexity on the TypeScript edit: absent — defect-shape did not run (kinds_skipped= names it).
#   (h)  the range form over the TypeScript commit: unscanned_langs="ts"; over a C++-only commit: absent.
#   (i)  a tracked file the crawl prunes (node_modules/lib.ts, edited) does not count: absent.
#   (j)  git cannot list the changed files — the working tree's untracked listing, or the range form's diff (a PATH shim fails
#        that one call): unscanned_langs="unknown", never absent.
#   (k)  a tree that IS its HEAD but holds an untracked Go file, with stale acks (the shape the identity-tree verdict folds to its
#        root line): unscanned_langs="go" survives — the fold never drops it.
# Usage: test/qdunscannedcheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdunscannedcheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "  SKIP  qdunscannedcheck (git not available)"; exit 0; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
export HOME="$TMP/home"; mkdir -p "$HOME"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "qdunscannedcheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false )

BASE="$TMP/base"; mkdir -p "$BASE/src" "$BASE/web" "$BASE/svc" "$BASE/test" "$BASE/node_modules"
"${G[@]}" -C "$BASE" init -q
printf 'int add( int a, int b ) { return a + b; }\n' >"$BASE/src/a.cpp"
printf 'def mul(a, b):\n    return a * b\n' >"$BASE/src/m.py"
printf '#!/usr/bin/env bash\nhello() { echo hi; }\n' >"$BASE/test/s.sh"
printf 'export function sub( a: number, b: number ): number { return a - b; }\n' >"$BASE/web/x.ts"
printf 'package svc\n\nfunc Div( a int, b int ) int { return a / b }\n' >"$BASE/svc/g.go"
printf '{ "name": "fixture" }\n' >"$BASE/cfg.json"
printf '# Notes\n\nSome text.\n' >"$BASE/README.md"
printf 'export function vendored() { return 1; }\n' >"$BASE/node_modules/lib.ts"
"${G[@]}" -C "$BASE" add -A; "${G[@]}" -C "$BASE" commit -qm base

# fresh REPO copy per arm; qd ARGS... -> $TMP/o (stdout), $TMP/e, RC
fresh(){ rm -rf "$TMP/r"; cp -R "$BASE" "$TMP/r"; R="$TMP/r"; }
qd(){ ( cd "$R" && "$BIN" . --quality-delta --no-cache "$@" ) >"$TMP/o" 2>"$TMP/e"; RC=$?; }   # status: every arm first requires a <quality-delta> answer (absent()/presence lines)
attr(){ sed -n 's/.*<quality-delta [^>]* '"$1"'="\([^"]*\)".*/\1/p' "$TMP/o" | head -n 1; }
has_attr(){ grep -q "<quality-delta [^>]* $1=" "$TMP/o"; }
# an absence verdict needs an answer first: a crash or an empty stdout is red, never "no unscanned_langs="
absent(){
    if ! grep -q '<quality-delta ' "$TMP/o"; then no "$1: no <quality-delta> answer (rc=$RC): $( head -c 300 "$TMP/e" )"
    elif has_attr unscanned_langs; then no "$1 carries unscanned_langs=\"$( attr unscanned_langs )\""
    else ok "$1: no unscanned_langs=$2"; fi
}
legend_has(){ sed -n 's/^\(<!--.*-->\).*/\1/p' "$TMP/o" | grep -q "$1"; }

# (p) premise
fresh
"$BIN" "$R" --no-cache --top-k=200 >"$TMP/map" 2>/dev/null   # status: the premise needs every file of the map; an empty map FAILs it
missing=""
for f in a.cpp m.py s.sh x.ts g.go cfg.json README.md; do grep -q "$f" "$TMP/map" || missing="$missing $f"; done
if [ -z "$missing" ]; then ok "(p) premise: the base commit's map names a file of each language"; else no "(p) premise: the map lacks:$missing"; fi

# (a) C++ + Python + Bash only: absent everywhere
fresh
printf 'int add( int a, int b ) { return a + b + 0; }\n' >"$R/src/a.cpp"
printf 'def mul(a, b):\n    return a * b * 1\n' >"$R/src/m.py"
printf '#!/usr/bin/env bash\nhello() { echo hello; }\n' >"$R/test/s.sh"
qd --legend=full; afull="$( grep -c 'unscanned_langs' "$TMP/o" )"; arc=$RC; aseen="$( grep -c '<quality-delta ' "$TMP/o" )"
qd --legend=compact; acomp="$( grep -c 'unscanned_langs' "$TMP/o" )"; aseen="$aseen$( grep -c '<quality-delta ' "$TMP/o" )"
qd --json; ajson="$( grep -c 'unscanned_langs' "$TMP/o" )"; aseen="$aseen$( grep -c '"regressions"' "$TMP/o" )"
[ "$aseen" = 111 ] || no "(a) presence: an answer is missing (full/compact/json seen: $aseen; rc=$arc): $( head -c 300 "$TMP/e" )"
[ "$aseen" = 111 ] && [ "$arc" -le 2 ] && [ "$afull$acomp$ajson" = "000" ] \
    && ok "(a) a C++/Python/Bash change: no unscanned_langs= in the full, compact or JSON answer (rc=$arc)" \
    || no "(a) a C++/Python/Bash change mentions unscanned_langs (full $afull, compact $acomp, json $ajson; rc=$arc): $( head -c 300 "$TMP/e" )"

# (b) TypeScript: "ts", defined in both legends, JSON and MCP twins
fresh
printf 'export function sub( a: number, b: number ): number { return a - b - 0; }\n' >"$R/web/x.ts"
qd --legend=full
if [ "$( attr unscanned_langs )" = ts ]; then ok "(b) a TypeScript change: unscanned_langs=\"ts\""; else no "(b) TypeScript change: unscanned_langs=\"$( attr unscanned_langs )\" (rc=$RC) $( head -c 300 "$TMP/e" )"; fi
legend_has 'unscanned_langs= lists' && legend_has 'scans C, C++, Python, Bash and Markdown only' \
    && ok "(b) --legend=full defines unscanned_langs= and names the five scanned languages" || no "(b) --legend=full does not define unscanned_langs="
qd --legend=compact
if legend_has 'unscanned_langs=: languages of changed code files'; then ok "(b) --legend=compact defines unscanned_langs="; else no "(b) --legend=compact does not define unscanned_langs="; fi
qd --json
if grep -q '"unscanned_langs":"ts"' "$TMP/o"; then ok "(b) --json carries \"unscanned_langs\":\"ts\""; else no "(b) --json lacks \"unscanned_langs\":\"ts\""; fi
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"quality_delta","arguments":{"path":"'"$R"'"}}}' \
    | "$BIN" --mcp 2>/dev/null | tail -1 >"$TMP/mcp"   # status: the presence line below needs an answer
grep -q 'quality-delta\|regressions' "$TMP/mcp" || no "(b) presence: the MCP quality_delta call returned no answer: $( head -c 300 "$TMP/mcp" )"
grep -q 'unscanned_langs\\":\\"ts\\"' "$TMP/mcp" && ok "(b) MCP quality_delta carries unscanned_langs \"ts\" (CLI parity)" \
    || no "(b) MCP quality_delta lacks unscanned_langs \"ts\": $( head -c 300 "$TMP/mcp" )"

# (c) TypeScript + Go + C++: "go,ts"
fresh
printf 'export function sub( a: number, b: number ): number { return a - b - 0; }\n' >"$R/web/x.ts"
printf 'package svc\n\nfunc Div( a int, b int ) int { return a / b / 1 }\n' >"$R/svc/g.go"
printf 'int add( int a, int b ) { return a + b + 0; }\n' >"$R/src/a.cpp"
qd
[ "$( attr unscanned_langs )" = "go,ts" ] && ok "(c) TypeScript + Go + C++: unscanned_langs=\"go,ts\" (alphabetical, C++ left out)" \
    || no "(c) TypeScript + Go + C++: unscanned_langs=\"$( attr unscanned_langs )\""

# (d) an untracked Go file
fresh
printf 'package svc\n\nfunc Mod( a int, b int ) int { return a %% b }\n' >"$R/svc/h.go"
qd
if [ "$( attr unscanned_langs )" = go ]; then ok "(d) an untracked new Go file: unscanned_langs=\"go\""; else no "(d) untracked Go file: unscanned_langs=\"$( attr unscanned_langs )\""; fi

# (e) JSON + Markdown only
fresh
printf '{ "name": "fixture2" }\n' >"$R/cfg.json"
printf '# Notes\n\nMore text.\n' >"$R/README.md"
qd
absent "(e) a JSON + Markdown change" " (config is not code; Markdown is scanned)"

# (f) the TypeScript edit committed: the tree is its HEAD
fresh
printf 'export function sub( a: number, b: number ): number { return a - b - 0; }\n' >"$R/web/x.ts"
"${G[@]}" -C "$R" commit -qam ts
qd
absent "(f) the TypeScript change committed (tree = HEAD)" ""

# (h) the range form, over that commit and over a C++-only one (same repo as (f))
qd --quality-delta=HEAD~1..HEAD
[ "$( attr unscanned_langs )" = ts ] && ok "(h) range form over the TypeScript commit: unscanned_langs=\"ts\"" \
    || no "(h) range form over the TypeScript commit: unscanned_langs=\"$( attr unscanned_langs )\" (rc=$RC) $( head -c 300 "$TMP/e" )"
printf 'int add( int a, int b ) { return a + b + 0; }\n' >"$R/src/a.cpp"
"${G[@]}" -C "$R" commit -qam cpp
qd --quality-delta=HEAD~1..HEAD
absent "(h) range form over a C++-only commit" ""

# (g) a selection without defect-shape
fresh
printf 'export function sub( a: number, b: number ): number { return a - b - 0; }\n' >"$R/web/x.ts"
qd --quality-kinds=complexity
[ "$RC" -le 2 ] && attr kinds_skipped | tr ',' '\n' | grep -qx defect-shape && ! has_attr unscanned_langs \
    && ok "(g) --quality-kinds=complexity on a TypeScript change: defect-shape in kinds_skipped=, no unscanned_langs=" \
    || no "(g) --quality-kinds=complexity: rc=$RC kinds_skipped=\"$( attr kinds_skipped )\" unscanned_langs=\"$( attr unscanned_langs )\" $( head -c 300 "$TMP/e" )"

# (i) a tracked TypeScript file under node_modules/ (the crawl prunes it) edited
fresh
printf 'export function vendored() { return 2; }\n' >"$R/node_modules/lib.ts"
git -C "$R" diff --name-only | grep -q 'node_modules/lib.ts' || no "(i) premise: git does not list the node_modules/lib.ts edit, so the arm tests nothing"
"$BIN" "$R" --no-cache --top-k=200 >"$TMP/map" 2>/dev/null   # status: the premise below needs a.cpp in the map
grep -q 'a.cpp' "$TMP/map" || no "(i) premise: the map printed nothing usable, so it cannot show lib.ts is unindexed"
grep -q 'lib.ts' "$TMP/map" && no "(i) premise: node_modules/lib.ts is indexed, so this arm cannot test an unindexed file"
qd
absent "(i) an edit to a file the crawl does not index" ""

# (j) the changed-file listing fails: the value says unknown rather than dropping the attribute
fresh
printf 'int add( int a, int b ) { return a + b + 0; }\n' >"$R/src/a.cpp"
REALGIT="$( command -v git )"; mkdir -p "$TMP/shim"
printf '#!/bin/sh\ncase " $* " in *" --others "*) exit 1 ;; esac\nexec "%s" "$@"\n' "$REALGIT" >"$TMP/shim/git"; chmod +x "$TMP/shim/git"
( cd "$R" && PATH="$TMP/shim:$PATH" "$BIN" . --quality-delta --no-cache ) >"$TMP/o" 2>"$TMP/e"; RC=$?   # status: the presence line below needs an answer
grep -q '<quality-delta ' "$TMP/o" || no "(j) presence: no <quality-delta> answer under the shim (rc=$RC): $( head -c 300 "$TMP/e" )"
if [ "$( attr unscanned_langs )" = unknown ]; then ok "(j) git cannot list the untracked files: unscanned_langs=\"unknown\" (rc=$RC)"; else no "(j) a failed listing: unscanned_langs=\"$( attr unscanned_langs )\" (rc=$RC)"; fi

# (j) the range form's listing fails the same way
"${G[@]}" -C "$R" commit -qam cpp-j
printf '#!/bin/sh\ncase " $* " in *" --relative -z "*) exit 1 ;; esac\nexec "%s" "$@"\n' "$REALGIT" >"$TMP/shim/git"; chmod +x "$TMP/shim/git"
( cd "$R" && PATH="$TMP/shim:$PATH" "$BIN" . --quality-delta=HEAD~1..HEAD --no-cache ) >"$TMP/o" 2>"$TMP/e"; RC=$?   # status: the presence line below needs an answer
grep -q '<quality-delta ' "$TMP/o" || no "(j) presence: no range <quality-delta> answer under the shim (rc=$RC): $( head -c 300 "$TMP/e" )"
if [ "$( attr unscanned_langs )" = unknown ]; then ok "(j) range form, git cannot list the changed files: unscanned_langs=\"unknown\" (rc=$RC)"; else no "(j) range form, a failed listing: unscanned_langs=\"$( attr unscanned_langs )\" (rc=$RC)"; fi

# (k) identity tree + stale acks + an untracked Go file: ack a new 7-param function, drop it, commit the ledger, add a Go main
fresh
printf 'int add( int a, int b ) { return a + b; }\nint wide( int a, int b, int c, int d, int e, int f, int g ) { return a + b + c + d + e + f + g; }\n' >"$R/src/a.cpp"
( cd "$R" && "$BIN" . --quality-delta --quality-ack --no-cache ) >/dev/null 2>&1   # status: the (k) premise needs stale acks
"${G[@]}" -C "$R" checkout -q -- src/a.cpp; "${G[@]}" -C "$R" add .ripwire_quality_acks; "${G[@]}" -C "$R" commit -qm acks
mkdir -p "$R/cmd"; printf 'package main\n\nfunc main() { }\n' >"$R/cmd/main.go"
qd
stk="$( attr stale )"
if [ -z "$stk" ] || [ "$stk" = 0 ] || [ "$( attr head_basis )" != identity ]; then no "(k) premise: want head_basis=identity with stale acks, got head_basis=\"$( attr head_basis )\" stale=\"$stk\" (rc=$RC)"
elif [ "$( attr unscanned_langs )" = go ]; then ok "(k) identity tree, $stk stale ack(s), untracked Go file: unscanned_langs=\"go\" kept"
else no "(k) identity tree with stale acks: unscanned_langs=\"$( attr unscanned_langs )\" (the verdict fold dropped it?): $( head -c 300 "$TMP/o" )"; fi

[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }
