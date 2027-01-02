#!/usr/bin/env bash
# multirootsnapcheck.sh — MULTIROOT-WARMSNAP gate: a multi-root run (`ripwire A B …`, a plugin repo beside its host) is
# served from ONE warm snapshot of the merged model and graph (src/warmsnap_workspace.h). Until this lane the snapshot was
# not armed for a multi-root merge, so every warm two-root call rebuilt the model and the graph from both blobs: 12.9-19.3 s
# for --callers and 50-81 s for --for on vllm-omni + vllm, against about a second for one root.
#
# The fixture: two git repositories, `hostlib` (A, the host: Request, init_logger in a header) and `plugin` (B: OmniRequest
# derives from A's Request and calls A's init_logger through an escaping relative include, the merged workspace's
# cross-root evidence), plus a Python module per root so the rich ingest has value-use rows.
# TMPDIR is private, so every blob and snapshot lands in a cache directory this gate owns.
#
# ARMS (each counts what it judged and FAILs on zero; the binary before this lane FAILs (A), (C), (O), (E) and (D))
#   (P) premise: the --no-cache workspace answer for --callers=init_logger names callers in BOTH roots (a real cross-root edge).
#   (A) warm hit: the third `A B --callers` run prints `tree=replayed model=loaded graph=loaded why=ok` (the control: the
#       binary before this lane prints no snapshot-stats line on a multi-root run at all).
#   (C) byte identity: every graph verb (map, --callers, --callees, --around, --impact, --defs) and the rich ones (--for,
#       --uses), each run SERVED from the snapshot (model=loaded graph=loaded), answers byte-identically to --no-cache —
#       lean verbs after rich ones and rich after lean, on one shared snapshot.
#   (O) root order: `B A` after `A B` is NOT served from A B's snapshot (the key holds the typed order), answers as
#       `B A --no-cache`, and is served from its own once recorded; then two workspace snapshots exist, with distinct names.
#   (E) edits invalidate: a new caller in B, then a content edit in A, then a same-size content edit in B: each next run is
#       not served the old model (model=built), answers as --no-cache, and shows the edit; once settled, it is served again.
#   (K) every root is in the key: `A B2`, where B2 is another directory with B's label and different content, answers as
#       `A B2 --no-cache` (a key holding only the first root would serve B's model for B2).
#   (D) disk + budget + LRU: the snapshot is a companion of the first canonical root's served group (its name carries that
#       root's key); a served run refreshes its mtime; a byte-budget sweep over sparse fillers evicts it in LRU order when
#       its group is the oldest (D3), and keeps it when it was just served (D4).
#
# Usage:
#   bash test/multirootsnapcheck.sh [BIN]
#   RIPWIRE_BIN=build/ripwire bash test/multirootsnapcheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check; prints ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )" && [ -n "$TMP" ] && [ -d "$TMP" ] || { echo "multirootsnapcheck: mktemp -d failed"; exit 2; }
TMP="$( cd "$TMP" && pwd -P )"
trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" multirootsnapcheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "multirootsnapcheck: git is required (the fixture roots are repositories)"; exit 2; }
echo "multirootsnapcheck: BIN=$BIN  TMP=$TMP"

# ── the fixture ──────────────────────────────────────────────────────────────────────────────────────────────────────
# C++ carries the cross-root edges (an escaping relative include is the merged workspace's evidence, test/multirootcheck.sh
# G-edge); a Python module per root adds value-use rows to the rich model.
mkrepo(){ ( cd "$1" && git init -q . && git add -A && git -c user.name=t -c user.email=t@t commit -q -m init ) >/dev/null 2>&1; }
mkhost()
{
    local d="$1"; mkdir -p "$d/include" "$d/src" "$d/py"
    cat >"$d/include/host_api.h" <<'EOF2'
#pragma once
inline int init_logger( int level )
{
    return level + 1;
}
struct Request
{
    int rid;
    int finish() { return rid + init_logger( 0 ); }
};
EOF2
    cat >"$d/src/host_main.cpp" <<'EOF2'
#include "../include/host_api.h"
int engine_step( int rid )
{
    Request req{ rid };
    return req.finish() + init_logger( 1 );
}
EOF2
    printf 'class HostConfig:\n    def __init__(self, level):\n        self.level = level\n\n\ndef host_config():\n    cfg = HostConfig(3)\n    return cfg.level\n' >"$d/py/hostcfg.py"
}
mkplugin()
{
    local d="$1" tag="$2"; mkdir -p "$d/src" "$d/py"
    cat >"$d/src/omni_request.cpp" <<EOF2
#include "../../hostlib/include/host_api.h"
struct OmniRequest : Request
{
    int stage_id() { return finish() + init_logger( 2 ); }
};
int run_plugin_$tag( int rid )
{
    OmniRequest req{};
    req.rid = rid;
    return req.stage_id();
}
EOF2
    printf 'class StageConfig:\n    def __init__(self, name):\n        self.name = name\n\n\ndef stage_config():\n    cfg = StageConfig("s")\n    return cfg.name\n' >"$d/py/stagecfg.py"
}
A="$TMP/ws/hostlib"; B="$TMP/ws/plugin"; B2="$TMP/other/plugin"
mkhost "$A"; mkplugin "$B" one; mkplugin "$B2" two
printf 'int plugin_two_only() { return 22; }\n' >"$B2/src/two_only.cpp"
mkrepo "$A"; mkrepo "$B"; mkrepo "$B2"
C="$TMP/third"; mkdir -p "$C"; printf 'def third():\n    return 3\n' >"$C/third.py"; mkrepo "$C"
sleep 3   # every signature older than the racy slack before call 1

X="$TMP/cache"; mkdir -p "$X"   # the cache directory every warm run shares (TMPDIR)
# run ARGS... — stdout to $TMP/o, stderr to $TMP/e; roots are absolute, the cwd is $TMP (never a repo)
run(){ ( cd "$TMP" && TMPDIR="$X" RIPWIRE_SNAPSHOT_STATS=1 "$BIN" "$@" >"$TMP/o" 2>"$TMP/e" </dev/null ); }
cold(){ ( cd "$TMP" && TMPDIR="$TMP/nocache" "$BIN" "$@" --no-cache >"$TMP/cold" 2>/dev/null </dev/null ); }
mkdir -p "$TMP/nocache"
statline(){ grep -m1 '^ripwire: snapshot-stats ' "$TMP/e"; }
lines=0
has()
{
    local l; l="$( statline )"
    [ -n "$l" ] || return 1
    lines=$(( lines + 1 ))
    local kv; for kv in "$@"; do printf ' %s \n' "${l#ripwire: snapshot-stats }" | grep -q " $kv " || return 1; done
    return 0
}
served(){ has model=loaded graph=loaded why=ok; }
wssnaps(){ find "$X" -type f -name 'ripwire-warmsnap-*' ! -name '*.tmp.*' 2>/dev/null | sort; }
keyof(){ basename "$1" | sed -E 's/^ripwire-(warmsnap-)?([0-9a-f]{16})-.*/\2/'; }

# ── (P) premise ──────────────────────────────────────────────────────────────────────────────────────────────────────
cold "$A" "$B" --callers=init_logger
inA="$( grep -c 'p="hostlib/' "$TMP/cold" || true )"; inB="$( grep -c 'p="plugin/src/omni_request.cpp' "$TMP/cold" || true )"
if [ "${inA:-0}" -gt 0 ] && [ "${inB:-0}" -gt 0 ]; then ok "(P) the workspace --callers=init_logger names callers in both roots (hostlib rows=$inA, plugin rows=$inB)"
else no "(P) no cross-root caller: hostlib rows=${inA:-0} plugin rows=${inB:-0}: $( head -c 300 "$TMP/cold" )"; fi

# ── (A) warm hit ─────────────────────────────────────────────────────────────────────────────────────────────────────
run "$A" "$B" --callers=init_logger; sleep 2
run "$A" "$B" --callers=init_logger
run "$A" "$B" --callers=init_logger
if has tree=replayed model=loaded graph=loaded why=ok; then ok "(A) the third A B run is served whole ($( statline | cut -c27- ))"
else no "(A) the third A B run is not served: $( statline || echo 'no snapshot-stats line on a multi-root run' )"; fi
cache_lines="$( grep -c '^ripwire: cache-stats ' "$TMP/e" || true )"
( cd "$TMP" && TMPDIR="$X" RIPWIRE_CACHE_STATS=1 "$BIN" "$A" "$B" --callers=init_logger >/dev/null 2>"$TMP/cs" </dev/null )
cs="$( grep -c '^ripwire: cache-stats reparsed=0 ' "$TMP/cs" || true )"
if [ "$cs" = 2 ]; then ok "(A) a served run still prints one cache-stats reparsed=0 line per root"
else no "(A) cache-stats lines on a served run: $cs (want 2): $( tr '\n' ';' <"$TMP/cs" )"; fi

# ── (C) byte identity, served ────────────────────────────────────────────────────────────────────────────────────
FOR='how does OmniRequest extend the host Request'
judged=0
ident()
{
    local label="$1"; shift
    cold "$A" "$B" "$@"
    run "$A" "$B" "$@"; run "$A" "$B" "$@"
    if ! served; then no "(C) $label: not served ($( statline || echo 'no stats line' ))"; return; fi
    judged=$(( judged + 1 ))
    if cmp -s "$TMP/cold" "$TMP/o" && [ -s "$TMP/o" ]; then ok "(C) $label: served and byte-identical to --no-cache ($( wc -c <"$TMP/o" | tr -d ' ' ) B)"
    else no "(C) $label: served answer differs from --no-cache (or is empty): $( diff "$TMP/cold" "$TMP/o" | head -4 | tr '\n' ' ' )"; fi
}
ident 'map'                      # lean
ident '--callers=Request' --callers=Request
ident "--for" --for="$FOR"      # rich after lean
ident '--callees=run_plugin_one' --callees=run_plugin_one   # lean after rich
ident '--around=OmniRequest' --around=OmniRequest
ident '--impact=init_logger' --impact=init_logger
ident '--defs=OmniRequest' --defs=OmniRequest
ident '--uses=Request' --uses=Request
ident '--callers=init_logger' --callers=init_logger
if [ "$judged" -ge 8 ]; then ok "(C) judged $judged served verbs"; else no "(C) only $judged verbs were served and compared (want >= 8)"; fi

# ── (O) root order ───────────────────────────────────────────────────────────────────────────────────────────────────
cold "$B" "$A" --callers=init_logger; cp "$TMP/cold" "$TMP/ba.cold"
run "$B" "$A" --callers=init_logger
if statline >/dev/null && ! has model=loaded && [ -s "$TMP/ba.cold" ] && cmp -s "$TMP/ba.cold" "$TMP/o"; then ok "(O) B A is not served A B's snapshot ($( statline | cut -c27- )) and answers as B A --no-cache"
else no "(O) B A after A B: $( statline || echo 'no stats line' ); identical to --no-cache: $( cmp -s "$TMP/ba.cold" "$TMP/o" && echo yes || echo no )"; fi
run "$B" "$A" --callers=init_logger; run "$B" "$A" --callers=init_logger
if served && [ -s "$TMP/ba.cold" ] && cmp -s "$TMP/ba.cold" "$TMP/o"; then ok "(O) B A is then served from its own snapshot, byte-identical to --no-cache"
else no "(O) B A once recorded: $( statline || echo 'no stats line' )"; fi
run "$A" "$B" --callers=init_logger
if served; then ok "(O) A B is still served beside it"; else no "(O) A B after B A: $( statline || echo 'no stats line' )"; fi
nsn="$( wssnaps | wc -l | tr -d ' ' )"; ndist="$( wssnaps | xargs -n1 basename 2>/dev/null | sort -u | wc -l | tr -d ' ' )"
if [ "$nsn" = 2 ] && [ "$ndist" = 2 ]; then ok "(O) two workspace snapshots on disk, distinct names"; else no "(O) workspace snapshots on disk: $nsn (distinct $ndist), want 2"; fi
cold "$A" "$B" --callers=init_logger
cmp -s "$TMP/cold" "$TMP/ba.cold" && echo "  note  A B and B A answer byte-identically (canonical root order)" || echo "  note  A B and B A answers differ"

# ── (E) edits invalidate, per root ───────────────────────────────────────────────────────────────────────────────────
edits=0
editarm()   # LABEL MARK: the run after an edit is not served the old model, answers as --no-cache and shows MARK
{
    local label="$1" mark="$2"
    cold "$A" "$B" --callers=init_logger
    run "$A" "$B" --callers=init_logger
    edits=$(( edits + 1 ))
    if has model=built && cmp -s "$TMP/cold" "$TMP/o" && grep -q "$mark" "$TMP/o"; then ok "(E) $label: rebuilt ($( statline | cut -c27- )), byte-identical to --no-cache, shows $mark"
    else no "(E) $label: $( statline || echo 'no stats line' ); identical: $( cmp -s "$TMP/cold" "$TMP/o" && echo yes || echo no ); shows $mark: $( grep -q "$mark" "$TMP/o" && echo yes || echo no )"; fi
    sleep 2; run "$A" "$B" --callers=init_logger; run "$A" "$B" --callers=init_logger
    if served && cmp -s "$TMP/cold" "$TMP/o"; then ok "(E) $label: settled, served again and byte-identical"
    else no "(E) $label: settled run $( statline || echo 'no stats line' )"; fi
}
printf '#include "../../hostlib/include/host_api.h"\nint new_plugin_caller() { return init_logger( 5 ); }\n' >"$B/src/newcall.cpp"
editarm 'a new file in B' 'new_plugin_caller'
printf 'int host_added_caller() { return init_logger( 7 ); }\n' >>"$A/src/host_main.cpp"
editarm 'a content edit in A' 'host_added_caller'
# same size, same counts: only the content names another caller (a key that missed B's tree would serve the old graph)
sed -i.bak 's/int new_plugin_caller/int xyz_plugin_caller/' "$B/src/newcall.cpp" && rm -f "$B/src/newcall.cpp.bak"
editarm 'a same-size content edit in B' 'xyz_plugin_caller'
[ "$edits" = 3 ] || no "(E) judged $edits edits (want 3)"

# ── (K) every root is in the key ─────────────────────────────────────────────────────────────────────────────────────
cold "$A" "$B2"
run "$A" "$B2"
if cmp -s "$TMP/cold" "$TMP/o" && grep -q 'plugin_two_only' "$TMP/o"; then ok "(K) A B2 (B's label, other content) answers as A B2 --no-cache ($( statline | cut -c27- ))"
else no "(K) A B2 answered B's snapshot or differs from --no-cache: $( statline || echo 'no stats line' ); shows plugin_two_only: $( grep -q plugin_two_only "$TMP/o" && echo yes || echo no )"; fi

# ── (D) disk, budget, LRU ────────────────────────────────────────────────────────────────────────────────────────────
run "$A" "$B" --callers=init_logger; run "$A" "$B" --callers=init_logger   # settle A B again
SN="$( for f in $( wssnaps ); do printf '%s\n' "$f"; done | head -1 )"
PB="$( find "$X" -type f -name 'ripwire-*.bin' ! -name 'ripwire-warmsnap-*' ! -name 'ripwire-verbfs-*' 2>/dev/null )"
if [ -n "$SN" ]; then
    k="$( keyof "$SN" )"; owner="$( printf '%s\n' "$PB" | grep -c "/ripwire-$k-" || true )"
    if [ "${owner:-0}" -ge 1 ]; then ok "(D1) the workspace snapshot is a companion of a root's served group (key $k owns ${owner} parse blob(s))"
    else no "(D1) the workspace snapshot's key $k names no parse blob in the cache dir"; fi
else no "(D1) no workspace snapshot on disk"; fi
# D2: a served run refreshes the snapshot's mtime (LRU)
for f in $( wssnaps ); do touch -t 202001010000 "$f"; done
run "$A" "$B" --callers=init_logger
fresh=0; for f in $( wssnaps ); do [ "$( stat -f %Sm -t %Y "$f" 2>/dev/null || date -r "$f" +%Y )" != 2020 ] && fresh=$(( fresh + 1 )); done
if served && [ "$fresh" -ge 1 ]; then ok "(D2) a served run refreshes its snapshot's mtime ($fresh refreshed)"; else no "(D2) served=$( served && echo 1 || echo 0 ) refreshed=$fresh"; fi
# D3/D4: a byte-budget sweep (2 GiB, low water 1.75 GiB) over sparse fillers. The sweep runs in a run that writes a blob:
# a cold single-root run on a third tree.
AKEY="$( keyof "$SN" )"
ABLOB="$( printf '%s\n' "$PB" | grep "/ripwire-$AKEY-" | head -1 )"
BBLOBS="$( printf '%s\n' "$PB" | grep -v "/ripwire-$AKEY-" )"
DIR="$( dirname "$ABLOB" )"; TAIL="$( basename "$ABLOB" | sed -E "s/^ripwire-$AKEY-//" )"
age(){ touch -t "$( date -v-"$1"d +%Y%m%d%H%M 2>/dev/null || date -d "$1 days ago" +%Y%m%d%H%M )" "${@:2}"; }
# A fresh path per sweep: a second run on the same copy is served warm, saves nothing, and so never sweeps.
sweep(){ rm -rf "$TMP/$1"; mkdir -p "$TMP/$1"; cp -R "$C/." "$TMP/$1/"; ( cd "$TMP" && TMPDIR="$X" "$BIN" "$TMP/$1" >/dev/null 2>"$TMP/sweep.err" </dev/null ); }
# The workspace snapshots of A's group only: the sweep run writes its own single-root snapshot of the third tree.
akeysnaps(){ wssnaps | grep -c "/ripwire-warmsnap-$AKEY-" || true; }
fillers(){   # the A group's own big companion, and a newer other root
    truncate -s 375809638 "$DIR/ripwire-verbfs-$AKEY-fill.bin"      # 0.35 GiB, in A's group
    truncate -s 1825361100 "$DIR/ripwire-ffffffffffff0001-$TAIL"     # 1.7 GiB, another root
}
if [ -n "$SN" ] && [ -n "$ABLOB" ] && [ -n "$BBLOBS" ] && command -v truncate >/dev/null 2>&1; then
    # D3: A's group is the oldest (its snapshots older still), B's newer, the other root newest
    fillers
    age 4 $( wssnaps ); age 3 "$ABLOB" "$DIR/ripwire-verbfs-$AKEY-fill.bin"; age 2 $BBLOBS; age 1 "$DIR/ripwire-ffffffffffff0001-$TAIL"
    before="$( akeysnaps )"
    sweep cs3
    after="$( akeysnaps )"; bleft=0; for b in $BBLOBS; do [ -f "$b" ] && bleft=$(( bleft + 1 )); done
    if [ "$before" -ge 1 ] && [ "$after" = 0 ] && [ -f "$DIR/ripwire-ffffffffffff0001-$TAIL" ] && [ "$bleft" -ge 1 ]; then
        ok "(D3) over budget, the oldest group's workspace snapshots ($before) go first; the newer roots' blobs stay ($( head -1 "$TMP/sweep.err" | cut -c1-90 ))"
    else no "(D3) snapshots before=$before after=$after; other root kept: $( [ -f "$DIR/ripwire-ffffffffffff0001-$TAIL" ] && echo yes || echo no ); B blobs kept=$bleft"; fi
    rm -f "$DIR/ripwire-verbfs-$AKEY-fill.bin" "$DIR/ripwire-ffffffffffff0001-$TAIL"
    # D4: the same, but the workspace was just served: its group is the newest, so the other roots go and it stays
    run "$A" "$B" --callers=init_logger; sleep 2; run "$A" "$B" --callers=init_logger; run "$A" "$B" --callers=init_logger
    s4=0; served && s4=1
    fillers
    age 3 "$ABLOB" "$DIR/ripwire-verbfs-$AKEY-fill.bin"; age 2 $BBLOBS; age 1 "$DIR/ripwire-ffffffffffff0001-$TAIL"
    sweep cs4
    kept="$( akeysnaps )"
    if [ "$s4" = 1 ] && [ "$kept" -ge 1 ] && [ ! -f "$DIR/ripwire-ffffffffffff0001-$TAIL" ]; then ok "(D4) a just-served workspace snapshot keeps its group: the older root went, the snapshot stayed ($kept)"
    else no "(D4) served=$s4 snapshots kept=$kept other root gone: $( [ -f "$DIR/ripwire-ffffffffffff0001-$TAIL" ] && echo no || echo yes )"; fi
    rm -f "$DIR/ripwire-verbfs-$AKEY-fill.bin" "$DIR/ripwire-ffffffffffff0001-$TAIL"
else
    no "(D3/D4) no workspace snapshot, no parse blob of its root, or no truncate(1): snapshot='${SN:-}' blob='${ABLOB:-}'"
fi

[ "$lines" -gt 0 ] || no "read no snapshot-stats line at all"
echo "multirootsnapcheck: $lines snapshot-stats lines judged"
[ "$fail" = 0 ] && { echo "ALL PASS"; exit 0; }
echo "multirootsnapcheck: FAILED"; exit 1
