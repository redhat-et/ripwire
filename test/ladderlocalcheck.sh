#!/usr/bin/env bash
# ladderlocalcheck.sh — RESOLVER-LADDER: a call the caller's own file (or an included file) settles is proven without asking
# the hedge ladder about every same-spelled definition in the tree.
#
# THE COST. A receiverless call in a language whose bare calls are decided by FILE (JS / TS / Python / Lua ...: no implicit
# receiver, no scope rule of its own) is proven by ladderProves when the candidate is in the caller's file (and in reach), in a
# file the caller includes, or a .d.ts declaration. Each of those is a fact about the candidate's FILE, but the ladder asked it
# of every candidate of the name: a file-local helper re-declared in N files (openclaw: assertCurrent 1,365 fns, run 1,532,
# fixture 1,172) costs N asks per call and N x N over the tree. The fix reads the memoized, file-sorted candidate list by
# file: the caller's own run, the included files' runs and the .d.ts positions — the same proven set, in the same order.
#
# THE ARMS, on generated trees of N files in ONE directory (the widest name-only tier), each file defining the same helper
# and one function calling it twice; at N and 2N:
#   ts     `function assertCurrent( ctx )` at file scope, called bare
#   tsn    `function fixture( x )` nested inside the caller (lexical scope: localDefOutOfReach keeps the others out)
#   js     the same as ts in plain JavaScript (`function helper( x )`)
#   member `params.assertCurrent()` through a parameter, with N object-literal `assertCurrent()` methods and ONE nested
#          function-local `assertCurrent` elsewhere (openclaw's shape): the local makes every call name the list minus its
#          locals (ReachOutside), which the per-(name, language) memo did not key, so LADDER-GROUPS never ran and every call
#          asked about every namesake. The answer is the name-only spray, N x N edges, and stays so (E counts it).
#   P   PREMISE — the run parsed what it generated: N helper definitions (`--defs=` count) and 2N calls entered the ladder
#       (`[mem] ladder sites=`). FAILS on zero or a short count: a tree whose calls never reach the ladder proves nothing.
#   E   the answer: N edges, all proven, none split (`[mem] edge marks edges=N split=0 proven=N`), and header ambiguous=0;
#       for `member` the unchanged name-only answer: edges=N x N, split=N x N, proven=0, ambiguous=2N.
#   C   the ceiling: `[mem] ladder cands=` <= 2 x sites (each call asks about its own file's run, not N namesakes).
#       NEGATIVE: the per-candidate ladder (base 7cbb2404d) asks 2N x N here and FAILS this arm.
#   S   scaling: cands at 2N <= 2.5x cands at N (a per-candidate ladder is 4x).
#   D   determinism: two runs of the widest tree of each shape are byte-identical.
#   R   the Ruby memo key (PRECR-B F4): test/ladderlocalfix_rb/, 17 files each defining top-level `foo` and `bar`, class App
#       whose first_call calls foo and second_call calls bar, and a JS file with nested functions (so the local-scope path
#       runs). Ruby self-calls name a per-worker reachable list refilled per call; keyed in langCandMemo by its address, the
#       first call's survivors answered the second. `--callees=App.second_call` must list bar rows (> 0) and no foo row.
#   W   cache-blind stats: a cold and a warm map call print the same stats lines outside [mem] / [verbfs] / [warmsnap].
#
# Usage:  bash test/ladderlocalcheck.sh [BIN]   |   RIPWIRE_BIN=build/ripwire bash test/ladderlocalcheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" ladderlocalcheck   # a binary that cannot run fails every arm: stop before them
echo "ladderlocalcheck: BIN=$BIN"

TMP="$( mktemp -d )" || { echo "ladderlocalcheck: mktemp -d failed"; exit 2; }
[ -d "$TMP" ] || { echo "ladderlocalcheck: no scratch directory"; exit 2; }
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$TMP/home"; export HOME="$TMP/home"

N=${LADDERLOCAL_N:-200}
# gen SHAPE N: $TMP/SHAPE_N holds N files, each defining the shape's helper and run_i calling it twice
gen(){
    local shape="$1" n="$2" d="$TMP/$1_$2" i
    mkdir -p "$d"
    for (( i = 0; i < n; i++ )); do
        case "$shape" in
            ts)  printf 'function assertCurrent(ctx: number): number { return ctx + %d; }\nexport function run_%05d(v: number): number {\n    return assertCurrent(v) + assertCurrent(v + 1);\n}\n' "$i" "$i" > "$d/mod_$i.ts" ;;
            tsn) printf 'export function run_%05d(v: number): number {\n    function fixture(x: number): number { return x + %d; }\n    return fixture(v) + fixture(v + 1);\n}\n' "$i" "$i" > "$d/mod_$i.ts" ;;
            member)
                 printf 'export const impl_%d = { assertCurrent(): number { return %d; } };\nexport function run_%05d(params: { assertCurrent(): number }): number {\n    return params.assertCurrent() + params.assertCurrent();\n}\n' "$i" "$i" "$i" > "$d/mod_$i.ts"
                 [ "$i" = 0 ] && printf 'export function make(): () => number {\n    function assertCurrent(): number { return 1; }\n    return assertCurrent;\n}\n' > "$d/local.ts" ;;
            js)  printf 'function helper(x) { return x + %d; }\nexport function run_%05d(v) {\n    return helper(v) + helper(v + 1);\n}\n' "$i" "$i" > "$d/mod_$i.js" ;;
        esac
    done
}
helper_of(){ case "$1" in ts) echo assertCurrent ;; tsn) echo fixture ;; js) echo helper ;; member) echo assertCurrent ;; *) echo "ladderlocalcheck: no shape $1" >&2; exit 2 ;; esac; }
# run DIR TAG: map of $TMP/DIR with RIPWIRE_STATS into $TMP/TAG.{out,err}
run(){ ( cd "$TMP/$1" && RIPWIRE_STATS=1 "$BIN" . --no-cache > "$TMP/$2.out" 2> "$TMP/$2.err" ); echo $? > "$TMP/$2.rc"; }
stat(){ grep -E "^\[mem\] $2 " "$TMP/$1.err" | head -1 | grep -oE "(^| )$3=[0-9]+" | head -1 | cut -d= -f2; }

for shape in ts tsn js member; do
    helper=$( helper_of "$shape" )
    declare -a C=()
    for n in "$N" $(( 2 * N )); do
        gen "$shape" "$n"
        run "${shape}_$n" "${shape}_$n"
        tag="${shape}_$n"
        defs=$( cd "$TMP/$tag" && "$BIN" . --defs="$helper" 2>/dev/null | grep -oE '<name q="'"$helper"'" defs="[0-9]+' | grep -oE '[0-9]+$' )   # status: a failed --defs run leaves defs empty, which FAILs the P arm
        if [ "$(cat "$TMP/$tag.rc")" != 0 ]; then
            no "R  [$tag] the map run exited $(cat "$TMP/$tag.rc")"
        fi
        sites=$( stat "$tag" ladder sites ); cands=$( stat "$tag" ladder cands )
        edges=$( stat "$tag" 'edge marks' edges ); split=$( stat "$tag" 'edge marks' split ); proven=$( stat "$tag" 'edge marks' proven )
        amb=$( grep -oE 'ambiguous="?[0-9]+' "$TMP/$tag.out" | head -1 | grep -oE '[0-9]+$' )
        echo "  [$tag] rc=$(cat "$TMP/$tag.rc") defs=$defs ladder sites=${sites:-?} cands=${cands:-?} edges=${edges:-?} split=${split:-?} proven=${proven:-?} ambiguous=${amb:-?}"
        want_edges=$n want_split=0 want_proven=$n want_amb=0
        [ "$shape" = member ] && { want_edges=$(( n * n )); want_split=$(( n * n )); want_proven=0; want_amb=$(( 2 * n )); }
        if [ "${defs:-0}" -ge "$n" ] && [ "${sites:-0}" -ge $(( 2 * n )) ]; then
            ok "P  [$tag] premise: $defs $helper definitions parsed, ${sites} calls entered the ladder (>= $n, >= $(( 2 * n )))"
        else
            no "P  [$tag] premise: defs=${defs:-0} (want >= $n) sites=${sites:-0} (want >= $(( 2 * n ))) — the tree proves nothing"
            continue
        fi
        if [ "${edges:-x}" = "$want_edges" ] && [ "${split:-x}" = "$want_split" ] && [ "${proven:-x}" = "$want_proven" ] && [ "${amb:-x}" = "$want_amb" ]; then
            ok "E  [$tag] edges=$want_edges split=$want_split proven=$want_proven ambiguous=$want_amb"
        else
            no "E  [$tag] want edges=$want_edges split=$want_split proven=$want_proven ambiguous=$want_amb, got edges=${edges:-?} split=${split:-?} proven=${proven:-?} ambiguous=${amb:-?}"
        fi
        if [ "${cands:-999999999}" -le $(( 2 * sites )) ]; then
            ok "C  [$tag] ladder cands=$cands <= 2 x sites ($(( 2 * sites )))"
        else
            no "C  [$tag] ladder cands=${cands:-?} > 2 x sites ($(( 2 * sites ))): every call asked about every namesake"
        fi
        [ -n "$cands" ] && C+=( "$cands" )   # an unmeasured size leaves S one short, which FAILs
    done
    if [ "${#C[@]}" = 2 ] && [ $(( C[1] * 2 )) -le $(( C[0] * 5 )) ]; then
        ok "S  [$shape] cands ${C[0]} -> ${C[1]} at 2N (<= 2.5x)"
    else
        no "S  [$shape] cands ${C[*]:-none} at N, 2N: more than 2.5x (or a size was not measured)"
    fi
    run "${shape}_$(( 2 * N ))" "${shape}_again"
    if [ "$(cat "$TMP/${shape}_again.rc")" = 0 ] && cmp -s "$TMP/${shape}_$(( 2 * N )).out" "$TMP/${shape}_again.out"; then
        ok "D  [$shape] two runs of the widest tree are byte-identical"
    else
        no "D  [$shape] two runs of the widest tree differ"
    fi
done

# R: the per-call Ruby reachable list is no memo key
RB="$TMP/ladderlocalfix_rb"; cp -R "$ROOT/test/ladderlocalfix_rb" "$RB"
( cd "$RB" && "$BIN" . --no-cache --callees=App.second_call ) > "$TMP/rb.out" 2>/dev/null
rbFoo="$( grep -o '<s [^>]*n="foo"' "$TMP/rb.out" | wc -l | tr -d ' ' )"; rbBar="$( grep -o '<s [^>]*n="bar"' "$TMP/rb.out" | wc -l | tr -d ' ' )"
if [ "$rbBar" -gt 0 ] && [ "$rbFoo" = 0 ]; then ok "R  --callees=App.second_call lists $rbBar bar rows and no foo row (the first call's survivors are not served to the second)"
else no "R  --callees=App.second_call: foo rows=$rbFoo (want 0), bar rows=$rbBar (want > 0) — a memo keyed by a refilled buffer"; fi

# W: the name histogram is cache-blind. A cold call resolves and prints it; a warm call is served the graph and resolves
# nothing. So the RIPWIRE_STATS lines outside the per-run families ([mem], [verbfs], [warmsnap], git_spawns — the set
# qdtype3oncecheck D sets aside) must match cold and warm, stdout too. NEGATIVE: lane/resolver-ladder 2e0335f6d..e0d17f267
# printed the histogram as `[resolve] …`, only on the cold call, and FAILs this arm. PREMISE: the cold call printed the
# histogram (amb_total) and the warm call printed no `ladder` line (it really was served, not re-resolved).
# a fresh copy of the ts tree: the --defs probes above already cached ts_N, so its next call would not be cold
W="$TMP/w_tree"
cp -R "$TMP/ts_$N" "$W" || { no "W  could not copy the ts tree"; }
mkdir -p "$TMP/wcache"
for tag in wcold wwarm; do
    ( cd "$W" && XDG_CACHE_HOME="$TMP/wcache" RIPWIRE_STATS=1 "$BIN" . > "$TMP/$tag.out" 2> "$TMP/$tag.err" ); echo $? > "$TMP/$tag.rc"
    grep -v -e '^\[mem\] ' -e '^\[verbfs\] ' -e '^\[warmsnap\] ' -e '^ripwire: stats quality-delta git_spawns=' "$TMP/$tag.err" > "$TMP/$tag.rest" || true
done
if ! grep -q 'amb_total sites=' "$TMP/wcold.err" || grep -q '^\[mem\] ladder ' "$TMP/wwarm.err"; then
    no "W  premise: the cold call printed no name histogram, or the warm call re-resolved (not served from the cache)"
elif [ "$(cat "$TMP/wcold.rc")$(cat "$TMP/wwarm.rc")" = 00 ] && cmp -s "$TMP/wcold.out" "$TMP/wwarm.out" && cmp -s "$TMP/wcold.rest" "$TMP/wwarm.rest"; then
    ok "W  cold and warm calls match: stdout and the stats lines outside [mem]/[verbfs]/[warmsnap]"
else
    no "W  cold and warm calls differ outside the per-run stats families:"; diff "$TMP/wcold.rest" "$TMP/wwarm.rest" | head -6 | sed 's/^/      /'
fi

if [ "$fail" = 0 ]; then echo "ladderlocalcheck: ALL PASS"; else echo "ladderlocalcheck: FAILED"; fi
exit "$fail"
