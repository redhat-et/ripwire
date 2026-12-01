#!/usr/bin/env bash
# nographverbscheck — the three runMaintenanceViews winners that never read the call graph.
#
# --ensemble, --context-ratio and --hotspots answer from the INGEST: mineChurnPerFile and
# ensemble::writeEnsembleReport take d.ing, contextratio::writeContextRatioReport reads the symbol and
# reference tables, and --hotspots' arm calls hotspotWorstFnOf( d.ing, … ) and emits window= /
# unranked_no_complexity= — no cbo/amp/callers/tested column, each of which would need qmetrics. The one
# d.g in runMaintenanceViews is --cochange's coCorroboratedTail, a different arm. So main leaves `g` empty
# (kGraphUnreadWinners, src/main.cpp) when one of the three is the dispatch winner.
#
# Each shape is counted PREMISE FIRST, the way straynographcheck does it, so the gate cannot pass
# vacuously: the --metrics twin must actually have built the graph (graph-end x1) before "the bare run
# built none and matched it byte for byte" means anything.
#
#   P[verb]  bare: graph-end x0; --metrics twin: graph-end x1; stdout and rc byte-identical between them.
#   W        --callers wins over --hotspots: the graph IS built and --callers' own answer is printed.
#   M        --hotspots --pin-census: a modifier that reads the graph forces the build, stdout unchanged.
#   N        --grep still builds the graph: the table is selective, not a blanket skip.
#   S        the WARM snapshot: a skipped run must not poison it. A run that builds no graph stores
#            none, so the next graph verb builds its own rather than serving an empty one; and a
#            skipped run must not DROP a graph an earlier verb stored. Unlike P and W2, this arm is
#            green on the parent commit too — it is the safety property the skip must not break,
#            not a detector for the change. Its absence is how a skip ships a wrong answer at exit 0.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
echo "nographverbscheck: BIN=$BIN  $( "$BIN" --version 2>/dev/null | head -1 )"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ fail=1; printf '  FAIL  %s\n' "$*"; return 0; }
if ! "$BIN" --version 2>/dev/null | grep -q '^ripwire '; then
    echo "  FAIL  $BIN does not run"; echo "FAIL nographverbscheck"; exit 1
fi
command -v git >/dev/null 2>&1 || { echo "  FAIL  git is required (the fixture is a repository)"; echo "FAIL nographverbscheck"; exit 1; }
export XDG_CACHE_HOME="$TMP/xdg" TMPDIR="$TMP/tmpdir"; mkdir -p "$XDG_CACHE_HOME" "$TMPDIR"

REPO="$TMP/repo"; mkdir -p "$REPO/core" "$REPO/ui"
g(){ git -C "$REPO" -c user.name=gate -c user.email=gate@example.invalid -c commit.gpgsign=false "$@" >/dev/null 2>&1; }
g init -q -b main || g init -q
g checkout -q -B main
cat >"$REPO/core/store.h" <<'EOF'
struct Store { int get() const; void put( int v ); int value = 0; };
int storeCount();
EOF
cat >"$REPO/core/store.cpp" <<'EOF'
#include "store.h"
int Store::get() const { return value; }
void Store::put( int v ) { if( v > 0 ) { value = v; } else { value = 0; } }
int storeCount() { Store s; s.put( 3 ); return s.get(); }
EOF
cat >"$REPO/ui/view.cpp" <<'EOF'
#include "../core/store.h"
int drawAll() { Store s; s.put( storeCount() ); return s.get() + storeCount(); }
EOF
g add -A; g commit -q -m one
# a second commit so --hotspots and --ensemble have churn to mine
printf 'int storeTwice() { return storeCount() + storeCount(); }\n' >>"$REPO/core/store.cpp"
g add -A; g commit -q -m two

run(){ local tag="$1"; shift
    RIPWIRE_STATS=1 "$BIN" "$REPO" "$@" --no-cache >"$TMP/$tag.out" 2>"$TMP/$tag.err"
    printf '%s' "$?" >"$TMP/$tag.rc"
}
# grep -c prints 0 and EXITS 1 when nothing matches, so the count must be captured, never ||-chained
# (a `|| printf 0` appends a second zero and every comparison against it fails).
ends(){ local n; n="$( grep -c 'graph-end' "$TMP/$1.err" 2>/dev/null )" || n=0; printf '%s' "$n"; }

# ---- P: each verb builds no graph, and its answer is the graph-built answer ----------------------
for verb in --ensemble --context-ratio --hotspots; do
    shape="${verb#--}"
    run "p_$shape"  "$verb"
    run "pm_$shape" "$verb" --metrics
    rc="$( cat "$TMP/p_$shape.rc" )"
    if [ "$( ends "pm_$shape" )" != "1" ]; then
        no "P[$shape]: premise failed — $verb --metrics printed graph-end x$( ends "pm_$shape" ) (want 1), so this shape proves nothing"
    elif [ "$( ends "p_$shape" )" != "0" ]; then
        no "P[$shape]: $verb printed graph-end x$( ends "p_$shape" ) (want 0) — the graph was built after all"
    elif [ ! -s "$TMP/p_$shape.out" ]; then
        no "P[$shape]: $verb printed nothing; the fixture does not exercise it"
    elif ! cmp -s "$TMP/p_$shape.out" "$TMP/pm_$shape.out" || ! cmp -s "$TMP/p_$shape.rc" "$TMP/pm_$shape.rc"; then
        no "P[$shape]: $verb stdout or rc differs between the skipped build and the built graph ($( cmp "$TMP/p_$shape.out" "$TMP/pm_$shape.out" 2>&1 | head -1 ))"
    else
        ok "P[$shape]: $verb builds no graph; stdout and rc byte-identical to the graph-built run ($( wc -c <"$TMP/p_$shape.out" | tr -d ' ' ) B, rc $rc)"
    fi
done

# ---- W: a graph verb that OUTRANKS the three still builds, and answers as itself ----------------
# Direction matters and is easy to get backwards: --hotspots sits at dispatch row 9 and --callers at row
# 22, so `--callers --hotspots` is won by --hotspots. --lego (row 5) is the one that outranks it.
run lego --lego=Store
run win  --lego=Store --hotspots
if [ "$( ends win )" != "1" ] || ! cmp -s "$TMP/win.out" "$TMP/lego.out"; then
    no "W: --lego --hotspots printed graph-end x$( ends win ) (want 1) and $( cmp -s "$TMP/win.out" "$TMP/lego.out" && echo "answered --lego" || echo "did NOT answer --lego" )"
else
    ok "W: --lego outranks --hotspots — the graph is built and --lego's own answer is printed"
fi

# ---- W2: the other direction — --hotspots outranks --callers, so the graph is SKIPPED and said so ----
run lose --callers=storeCount --hotspots
if [ "$( ends lose )" != "0" ]; then
    no "W2: --callers --hotspots printed graph-end x$( ends lose ) (want 0) — --hotspots won but the graph was built"
elif ! cmp -s "$TMP/lose.out" "$TMP/p_hotspots.out"; then
    no "W2: --callers --hotspots did not print --hotspots' own answer"
elif ! grep -q 'IGNORED this run: --callers' "$TMP/lose.err"; then
    no "W2: --callers was dropped without the precedence warning naming it"
else
    ok "W2: --hotspots outranks --callers — no graph is built, and the dropped verb is DISCLOSED"
fi

# ---- M: a graph-reading MODIFIER forces the build without changing the answer --------------------
run pin --hotspots --pin-census="$TMP/census.tsv"
if [ "$( ends pin )" != "1" ] || ! cmp -s "$TMP/pin.out" "$TMP/p_hotspots.out"; then
    no "M: --hotspots --pin-census printed graph-end x$( ends pin ) (want 1), stdout $( cmp -s "$TMP/pin.out" "$TMP/p_hotspots.out" && echo same || echo differs )"
else
    ok "M: --pin-census reads the graph, so --hotspots builds it — and the answer is unchanged"
fi

# ---- N: the table is selective. --grep binds `const Graph& g = d.g` and must still build ---------
run grep --grep=storeCount
if [ "$( ends grep )" != "1" ]; then
    no "N: --grep printed graph-end x$( ends grep ) (want 1) — the skip list has over-reached"
else
    ok "N: --grep still builds the graph (it reads d.g), so the skip list is selective"
fi

# ---- S: the warm snapshot — a skipped run neither serves an absent graph nor drops a stored one ----
# These runs are deliberately NOT --no-cache: the cache and the snapshot are the thing under test.
runc(){ local cache="$1" tag="$2"; shift 2
    mkdir -p "$TMP/$cache"
    XDG_CACHE_HOME="$TMP/$cache" TMPDIR="$TMP/$cache" RIPWIRE_STATS=1 RIPWIRE_SNAPSHOT_STATS=1 "$BIN" "$REPO" "$@" \
        >"$TMP/$tag.out" 2>"$TMP/$tag.err"
    printf '%s' "$?" >"$TMP/$tag.rc"
}
runc sref s_ref_callers  --callers=storeCount          # the answer a clean cache gives
runc sref s_ref_hotspots --hotspots
runc s1   s1_hot         --hotspots                    # a skipped run writes the snapshot FIRST
runc s1   s1_callers     --callers=storeCount          # ... then a graph verb must build its own
if ! cmp -s "$TMP/s1_callers.out" "$TMP/s_ref_callers.out"; then
    no "S1: --callers after a graph-skipping --hotspots differs from a clean-cache --callers — an absent graph was served"
else
    ok "S1: a skipped run stores no graph, and the next graph verb builds its own (--callers answer unchanged)"
fi
runc s2   s2_callers     --callers=storeCount          # a graph verb stores a graph FIRST
runc s2   s2_hot         --hotspots                    # ... a skipped run must not drop it
runc s2   s2_callers2    --callers=storeCount
# S2 READS THE MECHANISM, NOT THE OUTPUT (CodeRabbit on #906). The byte comparison alone CANNOT see what this
# arm is about: if s2_hot dropped the stored graph, s2_callers2 would simply REBUILD it and print exactly the
# bytes a clean cache prints, so the arm passed whether the graph was reused or rebuilt and the line beside it
# claimed "intact" on evidence that could not show it. main.cpp's snapshot-stats line carries the distinction:
# graph=loaded when snap.graphLoaded, graph=built otherwise. So assert the premise (the first run SAVED one),
# then the mechanism (the later run LOADED it), and keep the byte comparisons as their own correctness check.
gstat(){ sed -n 's/.*snapshot-stats .*[^_]graph=\([a-z]*\).*/\1/p' "$TMP/$1.err" | tail -1; }
gsaved(){ sed -n 's/.*snapshot-stats .*saved=\([01]\).*/\1/p' "$TMP/$1.err" | tail -1; }
if [ "$( gsaved s2_callers )" != "1" ]; then
    no "S2 premise: the first --callers reported saved=$( gsaved s2_callers ) (want 1) — no snapshot was stored, so there was no graph to keep and the arm proves nothing"
elif [ "$( gstat s2_callers2 )" != "loaded" ]; then
    no "S2: the --callers after a skipped run reports graph=$( gstat s2_callers2 ) (want loaded) — the skipped run dropped the stored graph and this one rebuilt it"
elif ! cmp -s "$TMP/s2_hot.out" "$TMP/s_ref_hotspots.out"; then
    no "S2: --hotspots on a graph-bearing snapshot differs from a clean-cache --hotspots"
elif ! cmp -s "$TMP/s2_callers2.out" "$TMP/s_ref_callers.out"; then
    no "S2: --callers after a skipped run differs from a clean-cache --callers"
else
    ok "S2: a skipped run leaves the stored graph intact — the later --callers reports graph=loaded, and both answers are unchanged"
fi
# S2 CONTROL: graph= is a real distinction, not a constant. The clean-cache --callers built its graph from
# nothing and MUST say so. Without this the arm above could pass on a hardwired "loaded" and be vacuous in a
# new way, which is the whole failure mode being fixed here.
if [ "$( gstat s_ref_callers )" != "built" ]; then
    no "S2 control: a clean-cache --callers reports graph=$( gstat s_ref_callers ) (want built) — graph= cannot tell loaded from built, so S2's assertion is vacuous"
else
    ok "S2 control: a clean-cache --callers reports graph=built, so graph=loaded in S2 distinguishes reuse from a rebuild"
fi

[ "$fail" = "0" ] && { echo "PASS nographverbscheck"; exit 0; } || { echo "FAIL nographverbscheck"; exit 1; }
