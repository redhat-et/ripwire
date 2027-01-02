#!/usr/bin/env bash
# selfhookvetocheck.sh — PY-SELFHOOK-VETO: a warm --for reads the self hook's renamed-import bases from the snapshot; it does
# not rebuild the resolver's whole-corpus Python import-veto tables to derive them.
#
# The incident (repo-study BRIEF-py-selfhook-veto): the self hook (src/forselfhook.h) reads one base edge buildGraph never draws,
# a base clause spelled with a RENAMED import (`from pkg.core import Command as CoreCommand` ... `class Command(CoreCommand)`).
# It derived those edges from buildExternalVetoTables + buildPythonImportPins on every run that served a Python method. On a
# warm run the graph comes from the snapshot, so those tables were built ONLY for the self hook: 19 % (vllm) to 25 %
# (vllm-omni) of the main thread. Now buildGraph derives the edges once from its own tables (Graph::renamedImportBases),
# the snapshot's GRAPH section stores them, and the self hook reads them from the graph.
#
# The observables, both under RIPWIRE_STATS=1 on stderr:
#   [stats] selfhook veto_builds=N   — printed by each self-hook render that reads the bases: N is the process's count of
#                                      whole-corpus veto-table builds (1 on a cold run: buildGraph's; 0 on a served run)
#   [mem] py_suffix asks= scans=     — printed by every Python import-veto build (buildPythonImportVetoes, reached only through
#                                      buildExternalVetoTables). The binary before this change has no counter, so this line
#                                      is the counted proxy that shows it rebuilt the tables on the warm run.
#
# ARMS (each counts what it parsed and FAILs on zero; the binary before this change FAILs P1 and P2)
#   V   vacuity: the third run on an unchanged, aged tree LOADED the graph and the model (snapshot-stats line)
#   P0  premise: the cold run printed >= 1 py_suffix line — the proxy counts a real build
#   C0  premise: the cold run's counter reads >= 1 — the counter counts the build buildGraph made
#   P1  [P] the warm run printed >= 1 counter line and every one reads veto_builds=0
#   P2  [P] the warm run printed no py_suffix line: no veto table was built
#   B   the <selfhooks> block names the renamed base (absolute and relative import), and is byte-identical
#       cold == warm == --no-cache; so is the whole answer
#   T   the same identity over every test/*fix tree copied into one corpus, with the warm run served and veto_builds=0
#
# Usage:  bash test/selfhookvetocheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/selfhookvetocheck.sh
# Exits non-zero on any failure. Prints ALL PASS on success.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_NO_SELF_HOOK
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
# every verdict is an if/else: a failed write of a PASS line must never print FAIL for an arm that passed (gateexitcheck G2)
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" selfhookvetocheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "selfhookvetocheck: BIN=$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
export XDG_CACHE_HOME="$TMP/xdg"; mkdir -p "$XDG_CACHE_HOME"
export TMPDIR="$TMP/tmpdir"; mkdir -p "$TMPDIR"   # TMPDIR outranks XDG_CACHE_HOME in the cache-dir ladder: snapshots stay in TMP

# run CACHE ROOT OUT [verb args...] — one cached run under both stats switches; stdout to OUT, stderr to OUT.err
run(){ local cache="$1" root="$2" out="$3"; shift 3; ( cd "$root" && RIPWIRE_STATS=1 RIPWIRE_SNAPSHOT_STATS=1 "$BIN" "$root" --cache="$cache" "$@" >"$out" 2>"$out.err" </dev/null ); }
full(){ local root="$1" out="$2"; shift 2; ( cd "$root" && "$BIN" "$root" --no-cache "$@" >"$out" 2>/dev/null </dev/null ); }
hook(){ python3 -c 'import re,sys; print("".join(re.findall(r"<selfhooks [^>]*/>|<selfhooks [^>]*>.*?</selfhooks>", open(sys.argv[1]).read(), re.S)))' "$1"; }
counters(){ grep -F '[stats] selfhook veto_builds=' "$1.err" | sed 's/.*veto_builds=\([0-9]*\).*/\1/'; }
proxies(){ grep -cF '[mem] py_suffix ' "$1.err"; }
# cold-warm-full TAG ROOT [verb args...] — the aged tree's cold, second and third cached runs, and the --no-cache reference
cwf(){ local tag="$1" root="$2"; shift 2; local c="$TMP/$tag.bin"
    run "$c" "$root" "$TMP/$tag.cold" "$@"; sleep 2
    run "$c" "$root" "$TMP/$tag.w1" "$@"; sleep 2
    run "$c" "$root" "$TMP/$tag.warm" "$@"
    full "$root" "$TMP/$tag.full" "$@"; }
# served TAG — V: the warm run loaded the graph and the model; no stats line at all is a FAIL, never a pass
served(){ local s; s="$( grep '^ripwire: snapshot-stats ' "$TMP/$1.warm.err" )"
    if [ -z "$s" ]; then no "(V $1) no snapshot-stats line: the warm run is not evidence"
    elif printf '%s' "$s" | grep -q 'graph=loaded' && printf '%s' "$s" | grep -q 'model=loaded'; then ok "(V $1) the warm run was served (${s#ripwire: snapshot-stats })"
    else no "(V $1) VACUOUS: the warm run built what it should have loaded: $s"; fi; }
# warmzero TAG — P1: >= 1 counter line on the warm run, every one 0; P2: no py_suffix line on it
warmzero(){ local n z p; n="$( counters "$TMP/$1.warm" | wc -l | tr -d ' ' )"; z="$( counters "$TMP/$1.warm" | grep -cvx 0 )"; p="$( proxies "$TMP/$1.warm" )"
    if [ "$n" -eq 0 ]; then no "(P1 $1) [P] the warm run printed no '[stats] selfhook veto_builds=' line (parsed 0)"
    elif [ "$z" -eq 0 ]; then ok "(P1 $1) [P] warm: $n counter line(s), every one veto_builds=0"
    else no "(P1 $1) [P] warm: veto tables built: $( counters "$TMP/$1.warm" | tr '\n' ' ' )"; fi
    if [ "$p" -eq 0 ]; then ok "(P2 $1) [P] warm: no Python import-veto build (py_suffix lines=0)"
    else no "(P2 $1) [P] warm: $p Python import-veto build(s) — the served run rebuilt the tables"; fi; }
# same LABEL A B — byte identity; an empty reference is no evidence
same(){ if [ ! -s "$3" ]; then no "$1 — the reference is empty"; elif cmp -s "$2" "$3"; then ok "$1"; else no "$1 — differs ($( cmp "$2" "$3" 2>&1 | head -1 ))"; fi; }
want(){ local id="$1" text="$2"; shift 2; local p; for p in "$@"; do printf '%s' "$text" | grep -qF -- "$p" || { no "($id) expected [$p] in: [$text]"; return; }; done; ok "($id) ${#} attributes present"; }

# ── the fixture tree, aged past the racy slack so the cold run records the snapshot ──────────────────────────────
F="$TMP/fx"; mkdir -p "$F"; cp -R "$ROOT/test/selfhookvetofix/." "$F/"
sleep 3
Q1="--for=what calls pkg/plug.py Command.handler"
Q2="--for=what calls Relative.handler"
cwf q1 "$F" "$Q1"
cwf q2 "$F" "$Q2"

echo "[premises]"
p="$( proxies "$TMP/q1.cold" )"
if [ "$p" -ge 1 ]; then ok "(P0) the cold run built the Python import-veto tables (py_suffix lines=$p)"
else no "(P0) the cold run printed no '[mem] py_suffix' line (parsed 0): the proxy counts nothing here"; fi
c="$( counters "$TMP/q1.cold" | tail -1 )"
if [ -n "$c" ] && [ "$c" -ge 1 ]; then ok "(C0) the cold run's counter reads veto_builds=$c"
else no "(C0) the cold run's counter: '${c:-no line}' (want >= 1: buildGraph's build)"; fi

echo "[V P1 P2] the served runs"
for t in q1 q2; do served "$t"; warmzero "$t"; done

echo "[B] the block and the answer"
want B1 "$( hook "$TMP/q1.full" )" 'p="pkg/plug.py:4"' 'overrides="Command.handler" op="pkg/core.py:5"' 'n="Command.serve" p="pkg/core.py:3"'
want B2 "$( hook "$TMP/q2.full" )" 'n="Relative.handler"' 'overrides="Command.handler" op="pkg/core.py:5"'
for t in q1 q2; do
    hook "$TMP/$t.cold" >"$TMP/$t.cold.h"; hook "$TMP/$t.warm" >"$TMP/$t.warm.h"; hook "$TMP/$t.full" >"$TMP/$t.full.h"
    same "(B3 $t) <selfhooks> cold == --no-cache" "$TMP/$t.cold.h" "$TMP/$t.full.h"
    same "(B3 $t) <selfhooks> warm == --no-cache" "$TMP/$t.warm.h" "$TMP/$t.full.h"
    same "(B4 $t) whole answer cold == --no-cache" "$TMP/$t.cold" "$TMP/$t.full"
    same "(B4 $t) whole answer warm == --no-cache" "$TMP/$t.warm" "$TMP/$t.full"
done

echo "[T] every test/*fix tree in one corpus"
W="$TMP/w"; mkdir -p "$W"
for d in "$ROOT"/test/*fix; do cp -R "$d" "$W/" 2>/dev/null; done
n="$( find "$W" -name '*.py' | wc -l | tr -d ' ' )"
if [ "$n" -ge 1 ]; then ok "(T0) premise: the corpus holds $n Python files"; else no "(T0) the corpus holds no Python file (parsed 0)"; fi
sleep 3
cwf t1 "$W" "$Q2"
cwf t2 "$W" "--for=what calls Command.handler"
for t in t1 t2; do
    served "$t"; warmzero "$t"
    same "(T $t) whole answer cold == --no-cache" "$TMP/$t.cold" "$TMP/$t.full"
    same "(T $t) whole answer warm == --no-cache" "$TMP/$t.warm" "$TMP/$t.full"
done
want T1 "$( hook "$TMP/t1.full" )" 'n="Relative.handler"' 'overrides="Command.handler" op="selfhookvetofix/pkg/core.py:5"'

if [ "$fail" = 0 ]; then echo "selfhookvetocheck: ALL PASS"; else echo "selfhookvetocheck: FAIL"; fi
exit "$fail"
