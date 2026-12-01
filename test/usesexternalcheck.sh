#!/usr/bin/env bash
# usesexternalcheck.sh — USES-EXTERNAL-CREDIT: a package-qualified call into a dependency is no use-site of the in-tree namesake.
#
# THE DEFECT. --uses lists a call-role site by NAME. `uniseg.StringWidth( s )` (a Go dependency) was listed under fzf's in-tree
# `StringWidth` while --callers listed none: the resolver had already refused each call as bound outside the tree. The same shape
# held in TypeScript (`_.camelCase` through `import * as _ from 'lodash'`) and Rust (`serde_json::from_str`).
#
# THE CONTRACT. The resolve loop records each call it refuses because the WRITTEN QUALIFIER proves an outside target
# (Graph::externalCallSites: FE-A's member-call verdict — a Go import outside the module, a JS/TS alias of an outside module or a
# global object — and a Rust QualifiedExternal path the crate layout places outside). --uses (CLI and MCP) and the LSP references
# skip those call sites (model.h externalCallSkipped): the --callers verdict, read once, never a second rule. A call through the
# IN-TREE package or module keeps its row, and so does a bare call.
#
# PYTHON IS NOT ON THIS PATH, on purpose. Python's external verdict for `mod.f()` reads the import table (graph.h ExternalVeto),
# which marks a package's own re-export (`from .core import render as render`, flask's `flask.render_template`) outside the tree:
# --callers lists no caller there. Following that verdict dropped real in-tree uses (flask: 103 `flask.X` test sites), so Python
# keeps the name match until the import table is fixed: arm (K).
#
# ARMS (fixture test/usesexternalfix, one directory per language)
#   (A) red-first: the dependency's qualified call is absent from --uses — Go `uniseg.StringWidth` (alone and beside an in-tree
#       call on one line), TS `_.camelCase`, Rust `serde_json::from_str`. Red on the pre-fix binary.
#   (N) negatives that must keep binding: the in-tree qualified call (`util.StringWidth`, `strings.camelCase`,
#       `crate::util::from_str`), the in-tree half of the Go one-line pair, and a bare same-package Go call. count= equals the
#       rows kept.
#   (K) Python keeps the name match: `textwrap.dedent` and `textutil.dedent` both stay listed, and a src-layout test's
#       `mylib.render( … )` through the package's re-export stays listed although --callers lists it nowhere (premise: callers
#       count="0", the verdict a broader rule would have followed).
#   (P) premise: --callers lists in-tree callers and not the dependency's caller (the verdict the fix reads exists), and each
#       fixture holds the in-tree definition (defs="1").
#   (W) the warm snapshot round-trips Graph::externalCallSites: a second, cached run equals the --no-cache run byte for byte.
#   Every arm group counts what it saw and FAILs on zero.
#
# Usage: test/usesexternalcheck.sh [BIN]   (BIN defaults to RIPWIRE_BIN, then build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/usesexternalfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }
echo "usesexternalcheck: BIN=$BIN  FIX=$FIX"
export HOME="$TMP/home"; mkdir -p "$HOME"
cp -R "$FIX" "$TMP/fx"

# verdict PASS-TEXT FAIL-TEXT CMD...: run CMD and report through if/else (never `&& ok || no` on one line)
verdict(){ local pass fail_; pass=$1; fail_=$2; shift 2; if "$@"; then ok "$pass"; else no "$fail_"; fi; }
# uses LANG SYM: the cold --uses answer for SYM in the LANG fixture (saved as $TMP/LANG.uses); a non-zero exit is a FAIL
uses(){
    ( cd "$TMP/fx/$1" && "$BIN" . --uses="$2" --no-cache 2>/dev/null ) >"$TMP/$1.uses"; local rc=$?
    if [ "$rc" -ne 0 ]; then no "$1: --uses=$2 exited $rc"; fi
}
callers(){
    ( cd "$TMP/fx/$1" && "$BIN" . --callers="$2" --no-cache 2>/dev/null ) >"$TMP/$1.callers"; local rc=$?
    if [ "$rc" -ne 0 ]; then no "$1: --callers=$2 exited $rc"; fi
}
rows(){ sed 's/>/>\n/g' "$TMP/$1.uses" | grep -c "<u role=\"call\" p=\"$2\"" ; }
root(){ grep -o '<uses [^>]*>' "$TMP/$1.uses" | head -1; }
has(){ printf '%s' "$1" | grep -q "$2"; }   # has TEXT PATTERN
eq(){ [ "$1" -eq "$2" ]; }
ge(){ [ "$1" -ge "$2" ]; }

aseen=0; nseen=0; pseen=0
check(){ # LANG SYM DEP_SITE(file:line) DEP_IN KEPT_SITES(space list of file:line) EXPECT_COUNT
    local lang=$1 sym=$2 dep=$3 depin=$4 kept=$5 want=$6
    uses "$lang" "$sym"; callers "$lang" "$sym"
    local r; r="$( root "$lang" )"
    if [ -z "$r" ]; then no "$lang: no <uses> answer for $sym"; return; fi
    if has "$r" ' defs="1"'; then pseen=$(( pseen + 1 )); ok "P $lang: $sym has its in-tree definition (defs=1)"
    else no "P $lang: expected defs=1 — got: $r"; fi
    # the in-tree callers --callers DOES list (an empty answer would make the next check vacuous)
    if ! grep -q '<s t=' "$TMP/$lang.callers"; then no "P $lang: --callers listed no caller at all (premise)"
    elif [ "$depin" != "Both" ] && sed 's/>/>\n/g' "$TMP/$lang.callers" | grep -q " n=\"$depin\""; then no "P $lang: --callers lists $depin — the verdict this fix reads is not there"
    else pseen=$(( pseen + 1 )); ok "P $lang: --callers lists in-tree callers and not the dependency's caller $depin"; fi
    # (A) the dependency's site: for a pair line ("both"), exactly one row stays (the in-tree half)
    aseen=$(( aseen + 1 ))
    if [ "$depin" = "Both" ]; then
        verdict "A $lang: $dep keeps ONE row (the in-tree half), not two" "A $lang: $dep has $( rows "$lang" "$dep" ) rows, want 1" \
            eq "$( rows "$lang" "$dep" )" 1
    else
        verdict "A $lang: the dependency's call at $dep is no use of $sym" "A $lang: $dep is still listed: $( sed 's/>/>\n/g' "$TMP/$lang.uses" | grep "p=\"$dep\"" )" \
            eq "$( rows "$lang" "$dep" )" 0
    fi
    # (N) the in-tree sites stay
    local k
    for k in $kept; do
        nseen=$(( nseen + 1 ))
        verdict "N $lang: in-tree use at $k kept" "N $lang: in-tree use at $k dropped" ge "$( rows "$lang" "$k" )" 1
    done
    if [ -n "$want" ]; then verdict "N $lang: count=$want" "N $lang: expected count=$want — got: $r" has "$r" " count=\"$want\""; fi
}

echo "(A/N/P) Go"
check go StringWidth app/main.go:9 External "app/main.go:11 util/width.go:6" ""
check go StringWidth app/main.go:13 Both "app/main.go:13" 3
echo "(K) Python keeps the name match"
kseen=0
uses py dedent
for k in main.py:7 main.py:11; do
    kseen=$(( kseen + 1 ))
    verdict "K py: $k kept (name match)" "K py: $k dropped" ge "$( rows py "$k" )" 1
done
uses pysrc render; callers pysrc render
verdict "K premise: --callers=render lists no caller (the resolver's src-layout miss)" \
    "K premise: --callers=render now lists a caller — the arm no longer tests a wrong external verdict: $( grep -o '<callers [^>]*>' "$TMP/pysrc.callers" )" \
    grep -q '<callers [^>]* count="0"' "$TMP/pysrc.callers"
kseen=$(( kseen + 1 ))
verdict "K pysrc: mylib.render at tests/test_render.py:5 kept" "K pysrc: tests/test_render.py:5 dropped" ge "$( rows pysrc tests/test_render.py:5 )" 1
verdict "K premise: 3 of 3 Python sites checked" "K premise: $kseen of 3" eq "$kseen" 3
echo "(A/N/P) TypeScript"
check ts camelCase src/main.ts:4 external "src/main.ts:6" 1
echo "(A/N/P) Rust"
check rs from_str src/lib.rs:3 external "src/lib.rs:5" 1
verdict "A premise: $aseen dependency sites checked" "A premise: only $aseen dependency sites checked" ge "$aseen" 4
verdict "N premise: $nseen in-tree sites checked" "N premise: only $nseen in-tree sites checked" ge "$nseen" 5
verdict "P premise: $pseen premise checks held" "P premise: only $pseen premise checks held" ge "$pseen" 8

echo "(W) warm snapshot round-trip"
wseen=0
for l in go py ts rs pysrc; do
    case $l in go) s=StringWidth;; py) s=dedent;; ts) s=camelCase;; rs) s=from_str;; pysrc) s=render;; esac
    ( cd "$TMP/fx/$l" && "$BIN" . --uses="$s" >/dev/null 2>&1 ) || no "W $l: the cache-filling --uses run exited $?"
    ( cd "$TMP/fx/$l" && "$BIN" . --uses="$s" 2>/dev/null ) >"$TMP/$l.warm" || no "W $l: the warm --uses run exited $?"
    ( cd "$TMP/fx/$l" && "$BIN" . --uses="$s" --no-cache 2>/dev/null ) >"$TMP/$l.cold" || no "W $l: the --no-cache --uses run exited $?"
    wseen=$(( wseen + 1 ))
    if [ -s "$TMP/$l.cold" ] && cmp -s "$TMP/$l.cold" "$TMP/$l.warm"; then ok "W $l: warm --uses == --no-cache"; else no "W $l: warm --uses differs from --no-cache"; fi
done
verdict "W premise: 5 of 5 fixtures round-tripped" "W premise: $wseen of 5" eq "$wseen" 5

if [ "$fail" -eq 0 ]; then echo "usesexternalcheck: PASS"; exit 0; fi
echo "usesexternalcheck: FAIL"; exit 1
