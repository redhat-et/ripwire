#!/usr/bin/env bash
# usesexternalcheck.sh — USES-EXTERNAL-CREDIT: a Go package-qualified call into a dependency is no use-site of the in-tree namesake.
#
# THE DEFECT. --uses lists a call-role site by NAME. `uniseg.StringWidth( s )` (a Go dependency) was listed under fzf's in-tree
# `StringWidth` while --callers listed none: the resolver had already refused each call as bound outside the tree, because the
# package's import path lies outside the module (graph.h FalseEdgeRules::goImportProvesOutside).
#
# THE CONTRACT. The resolve loop records each Go call it refuses on that proof (Graph::externalCallSites). --uses (CLI and MCP) and
# the LSP references skip those call sites (model.h externalCallSkipped): the --callers verdict, read once, never a second rule. A
# call through the IN-TREE package keeps its row, and so does a bare same-package call. Other languages are not on this path: their
# --uses answers are unchanged.
#
# ARMS (fixture test/usesexternalfix/go: module example.com/u, a dependency github.com/rivo/uniseg, the standard library)
#   (A) red-first: the dependency's call is absent from --uses — `uniseg.StringWidth` alone, beside an in-tree call on one line
#       (exactly one row stays), through a renamed import `u.StringWidth`, and the standard library's `strings.Join` beside an
#       in-tree `util.Join`. Red on the pre-fix binary.
#   (N) negatives that must keep binding: the in-tree qualified calls (`util.StringWidth`, `util.Join`), the in-tree half of the
#       one-line pair, and a bare same-package call; count= equals the rows kept.
#   (P) premise: each fixture symbol has its in-tree definition (defs="1"), and --callers lists in-tree callers and none of the
#       dependency's callers (the verdict the fix reads exists).
#   (H) a parameter, local or range variable named like the imported package (`strings util.Splitter`, `strings := …`,
#       `for _, strings := range xs`, an anonymous-interface parameter) makes `strings.Fields( s )` a call on that value: it is
#       never recorded as outside the module, so its name-matched row stays (resolveworker.h: recvEv.localSeenAt).
#       The anonymous-interface and range-variable sites are red on the pre-review tip bf22eb976; the typed parameter and :=
#       local stay because the receiver narrows first; the control `strings.Fields` with no shadow is still dropped, and so is one
#       written before the range variable that shadows it later in the same function (the binding counts where it is visible).
#   (W) the warm snapshot round-trips Graph::externalCallSites: a cached run that LOADED the graph section (RIPWIRE_SNAPSHOT_STATS
#       graph=loaded, required: a rebuild after a failed load would equal --no-cache and prove nothing) equals the --no-cache run
#       byte for byte. Red under RIPWIRE_NO_WARMSNAP=1, where the old arm passed.
#   (S) scope control: the change is Go-only. In test/usesexternalfix/ts, lodash's `_.camelCase` beside an in-tree camelCase keeps
#       its row, exactly as before this lane (the TS half of #923 is not ported; a known floor, not a contract to keep forever:
#       a lane that ports it changes this arm). A recorder that leaked past Go files would drop it.
#   Every arm group counts what it saw and FAILs on zero.
#
# RED-FIRST (measured 2026-12-28, plain build at origin/main 7483d2d26): 6 FAIL (A x4, N count x2).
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
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" usesexternalcheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX/go" ] && [ -d "$FIX/ts" ] || { echo "no fixture at $FIX/go and $FIX/ts"; exit 2; }
echo "usesexternalcheck: BIN=$BIN  FIX=$FIX"
export HOME="$TMP/home"; mkdir -p "$HOME"
export RIPWIRE_CACHE_DIR="$TMP/cache"; mkdir -p "$RIPWIRE_CACHE_DIR"
cp -R "$FIX" "$TMP/fx"
GO="$TMP/fx/go"

# verdict PASS-TEXT FAIL-TEXT CMD...: run CMD and report through if/else (never `&& ok || no` on one line)
verdict(){ local pass fail_; pass=$1; fail_=$2; shift 2; if "$@"; then ok "$pass"; else no "$fail_"; fi; }
ask(){ # VERB SYM -> $TMP/SYM.VERB (cold); a non-zero exit is a FAIL
    ( cd "$GO" && "$BIN" . "--$1=$2" --no-cache 2>/dev/null ) >"$TMP/$2.$1"; local rc=$?
    if [ "$rc" -ne 0 ]; then no "--$1=$2 exited $rc"; fi
}
rows(){ sed 's/>/>\n/g' "$TMP/$1.uses" | grep -c "<u role=\"call\" p=\"$2\"" ; }   # SYM FILE:LINE
head_of(){ grep -o "<$2 [^>]*>" "$TMP/$1.$2" | head -1; }                               # SYM VERB
eq(){ [ "$1" -eq "$2" ]; }
ge(){ [ "$1" -ge "$2" ]; }
has(){ printf '%s' "$1" | grep -q -- "$2"; }

aseen=0; nseen=0; pseen=0
# check SYM "DEP_SITE:WANT_ROWS ..." "KEPT_SITE ..." "DEP_CALLER ..." WANT_COUNT
check(){
    local sym=$1 deps=$2 kept=$3 depcallers=$4 want=$5 d k c
    ask uses "$sym"; ask callers "$sym"
    local u; u="$( head_of "$sym" uses )"
    if [ -z "$u" ]; then no "no <uses> answer for $sym"; return; fi
    if has "$u" ' defs="1"'; then pseen=$(( pseen + 1 )); ok "P $sym has its in-tree definition (defs=1)"; else no "P $sym: expected defs=1 — got: $u"; fi
    if ! grep -q '<s t=' "$TMP/$sym.callers"; then no "P --callers=$sym listed no caller at all (premise)"
    else
        pseen=$(( pseen + 1 )); ok "P --callers=$sym lists in-tree callers"
        for c in $depcallers; do
            if sed 's/>/>\n/g' "$TMP/$sym.callers" | grep -q " n=\"$c\""; then no "P --callers=$sym lists $c — the verdict this fix reads is not there"
            else pseen=$(( pseen + 1 )); ok "P --callers=$sym does not list the dependency's caller $c"; fi
        done
    fi
    for d in $deps; do
        local site=${d%:*} want_rows=${d##*:}
        aseen=$(( aseen + 1 ))
        verdict "A $sym: $site has $want_rows row(s) (the dependency's call is no use)" "A $sym: $site has $( rows "$sym" "$site" ) rows, want $want_rows" \
            eq "$( rows "$sym" "$site" )" "$want_rows"
    done
    for k in $kept; do
        nseen=$(( nseen + 1 ))
        verdict "N $sym: in-tree use at $k kept" "N $sym: in-tree use at $k dropped" ge "$( rows "$sym" "$k" )" 1
    done
    verdict "N $sym: count=$want" "N $sym: expected count=$want — got: $u" has "$u" " count=\"$want\""
}

echo "(A/N/P) Go"
check StringWidth "app/main.go:9:0 app/main.go:13:1 app/more.go:13:0" "app/main.go:11 app/main.go:13 util/width.go:6" "External Aliased" 3
check Join        "app/more.go:11:0"                                   "app/more.go:15"                                "StdJoin"          1
verdict "A premise: $aseen dependency sites checked" "A premise: only $aseen dependency sites checked (want 4)" eq "$aseen" 4
verdict "N premise: $nseen in-tree sites checked" "N premise: only $nseen in-tree sites checked (want 4)" eq "$nseen" 4
verdict "P premise: $pseen premise checks held" "P premise: only $pseen premise checks held (want 7)" eq "$pseen" 7

echo "(H) a local binding named like the import: the call is on a value, never recorded as outside"
ask uses Fields
hseen=0
# SITE WANT_ROWS WHY
hrow(){ hseen=$(( hseen + 1 )); verdict "H Fields: $1 has $2 row(s) — $3" "H Fields: $1 has $( rows Fields "$1" ) rows, want $2 — $3" eq "$( rows Fields "$1" )" "$2"; }
hrow app/shadow.go:13 1 "an anonymous-interface parameter \`strings\` shadows the import (red on the pre-review tip)"
hrow app/shadow.go:23 1 "a range variable \`strings\` shadows the import (red on the pre-review tip)"
hrow app/shadow.go:11 1 "a parameter of the in-tree type: the receiver narrows first"
hrow app/shadow.go:17 1 "a := local of the in-tree type: the receiver narrows first"
hrow app/shadow.go:28 0 "control: no shadow, the standard library's strings.Fields is still no use"
hrow app/shadow.go:31 0 "a call BEFORE the range variable exists is the package's: the binding counts only where it is visible"
hrow app/shadow.go:33 1 "the same function's call inside the loop is the range variable's"
verdict "H premise: $hseen sites checked" "H premise: only $hseen sites checked (want 7)" eq "$hseen" 7
if has "$( head_of Fields uses )" ' count="5"'; then ok "H Fields: count=5"; else no "H Fields: expected count=5 — got: $( head_of Fields uses )"; fi

echo "(S) scope control: TypeScript keeps the name match"
( cd "$TMP/fx/ts" && "$BIN" . --uses=camelCase --no-cache 2>/dev/null ) >"$TMP/camelCase.ts.uses" || no "S: --uses=camelCase exited $?"
sseen=0
for k in src/main.ts:4 src/main.ts:6; do
    sseen=$(( sseen + 1 ))
    verdict "S ts: $k kept (name match, unchanged)" "S ts: $k dropped — the recorder reached a non-Go call" \
        eq "$( sed 's/>/>\n/g' "$TMP/camelCase.ts.uses" | grep -c "<u role=\"call\" p=\"$k\"" )" 1
done
verdict "S premise: 2 of 2 TS sites checked" "S premise: $sseen of 2" eq "$sseen" 2

echo "(W) warm snapshot round-trip"
wseen=0
# A failed snapshot load rebuilds the graph (main.cpp graphFromWarmSnapshot), and a rebuild equals --no-cache: the comparison
# counts only for a run whose RIPWIRE_SNAPSHOT_STATS line says graph=loaded. The first runs may re-record entries that were racy
# when the cache was filled (directory mtimes), so up to 4 runs 2 s apart are allowed to reach the load (test/warmsnapcheck.sh V).
warm(){ # SYM TRY -> $TMP/SYM.warm (stdout), $TMP/SYM.warm.stats (the snapshot-stats line); a non-zero exit is a FAIL
    ( cd "$GO" && RIPWIRE_SNAPSHOT_STATS=1 "$BIN" . --uses="$1" 2>"$TMP/$1.warm.err" ) >"$TMP/$1.warm" || no "W $1: warm --uses run $2 exited $?"
    grep '^ripwire: snapshot-stats ' "$TMP/$1.warm.err" >"$TMP/$1.warm.stats"
}
for s in StringWidth Join; do
    ( cd "$GO" && "$BIN" . --uses="$s" >/dev/null 2>&1 ) || no "W $s: the cache-filling --uses run exited $?"
    try=1
    warm "$s" "$try"
    while ! grep -q 'graph=loaded' "$TMP/$s.warm.stats" && [ "$try" -lt 4 ]; do sleep 2; try=$(( try + 1 )); warm "$s" "$try"; done
    if ! grep -q 'graph=loaded' "$TMP/$s.warm.stats"; then
        no "W $s: VACUOUS — no cached run of $try loaded the graph section ($( cat "$TMP/$s.warm.stats" 2>/dev/null )); a rebuilt graph proves nothing"
        continue
    fi
    wseen=$(( wseen + 1 ))
    if [ -s "$TMP/$s.uses" ] && cmp -s "$TMP/$s.uses" "$TMP/$s.warm"; then ok "W $s: warm --uses (graph=loaded, run $try) == --no-cache"; else no "W $s: warm --uses (graph=loaded) differs from --no-cache"; fi
done
verdict "W premise: 2 of 2 symbols round-tripped" "W premise: $wseen of 2" eq "$wseen" 2

if [ "$fail" -eq 0 ]; then echo "usesexternalcheck: PASS"; exit 0; fi
echo "usesexternalcheck: FAIL"; exit 1
