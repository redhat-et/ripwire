#!/usr/bin/env bash
# forstage2check.sh — STAGE-2 NEIGHBOURHOOD RESCORE on the routed --for lens (src/forstage2.h, src/forstage2learn.h applyStage2).
#
# THE CONTRACT THIS PINS ([P] arms are RED with the stage off; [G] arms must hold either way):
#   TRIGGER  ON by default: a routed --for task of 200 bytes or more (RIPWIRE_STAGE2 unset or "1" = the built-in 30,20,5; "0" = off).
#   WHAT     the top headRows rows plus every function of the topFiles leading files are re-sorted — by the learned table compiled into
#            the binary (src/stage2model_gen.h, generated since 2026-12-18 from bench/stage2/model_pooled_title.txt, the 31-column refit with
#            title_cover; earlier the 30-column refit bench/stage2/model_pooled_refit.txt and before that bench/stage2/model.txt, both now
#            opt-ins) unless RIPWIRE_STAGE2_MODEL names another — and the
#            best headRows take the head PROMOTE-ONLY; the rest keep their order below; the header note says how many rows changed place
#            and which scorer ran.
#   HAND     RIPWIRE_STAGE2_MODEL=hand scores by -ln(1+place) + weight x the task-term BM25 of the bodies (statistics over the leading files'
#            functions); a table file that fails validation is reported and the hand blend runs, and the note says so.
#   LEARNED  RIPWIRE_STAGE2_MODEL=<file> (a ripwire.stage2_trees/v1 table) scores instead of the compiled table. RIPWIRE_STAGE2_FEATURES=<file>
#            writes the feature rows and changes nothing in the answer.
#   NOT      RIPWIRE_STAGE2=0 is byte-identical to the binary before the stage; a short task is untouched; a malformed value is reported and off.
#
# Arms (fixture created at runtime):
#   A  [G] (a) the compiled table is the committed default: bench/stage2/gen_header.py on bench/stage2/model_pooled_title.txt reproduces
#          src/stage2model_gen.h byte for byte (31 features), and it is the table bench/ltr/pooled/TITLE_LOCK.json locks (table_sha256);
#          the previous defaults stay locked opt-ins (RIPWIRE_STAGE2_MODEL): the 30-column refit is REDUMP_LOCK.json's table, model.txt
#          bench/stage2/DATA_LOCK.json's all.txt
#   B1 [P] (b) the default answer on the long task differs from RIPWIRE_STAGE2=0 and carries the note naming the learned table
#   B2 [G] (b) where the stage cannot fire the default is byte-identical to RIPWIRE_STAGE2=0: a short task, and the long task under --no-route
#   B3 [G] unset is byte-identical to RIPWIRE_STAGE2=1 (on by default)
#   C  [G] (c) RIPWIRE_STAGE2=0 is byte-identical to the default of the binary before the stage (RIPWIRE_STAGE2_BASE=<old binary>; SKIP when
#          unset — the gate does not build an old tree): the long and short tasks, bundle and candidates
#   M  [G] the compiled table and the same table read from bench/stage2/model_pooled_title.txt order every row alike (only the note's scorer
#          differs); the previous defaults model_pooled_refit.txt and model.txt read the same way load, with no hand-blend fallback
#   P1 [P] (hand blend, learned rerank off) the function whose body holds four task words passes the one whose body holds one, and the
#          body-less class row falls below a function
#   P2 [P] the --for header carries the "[stage 2:" note with the stage on, and not off; RIPWIRE_STAGE2_MODEL=hand names the hand blend
#   G2 [G] a task under 200 bytes is byte-identical with the stage on and off
#   G3 [G] a malformed RIPWIRE_STAGE2 (a word; a fourth field; a zero weight) is reported on stderr and leaves the answer as off
#   G5 [G] promote-only: rows outside the old and new head keep their order (a 1-row head, so the rest is long), hand blend and table
#   G4 [G] the stage permutes the head and adds only functions of the leading files: every id on is a symbol id of the fixture
#   L1 [P] a table whose score is -ln(1+place) (no trees) keeps the stage-off order exactly, and the note names the file's table
#   L2 [P] a table whose score is +ln(1+place) puts a row other than the stage-off first row first
#   L3 [G] a malformed table (bad schema; a child past the node list) is reported on stderr, the rows are the hand blend's, and the note
#          names the fallback
#   L4 [G] the feature dump (schema v3) has the header, 31 feature columns and one row per neighbourhood row, and leaves the answer unchanged
#   L6 [G] a table reads the FIRST F features, 22 <= F <= 31: 30- and 31-feature tables (a node on title_cover) are accepted and named;
#          tables of 21 and 32 features, and a node past its own F, are reported and the hand blend runs
#   PT [G] the opt-in pooled table: bench/stage2/model_pooled.txt is the table bench/stage2/pooled/DATA_LOCK.json locks (table_sha256), it
#          reads all 30 features, and RIPWIRE_STAGE2_MODEL loads it (the note names the file's table; no hand-blend fallback on stderr)
#   S  [G] the structure columns (22..29) pinned on a fixture: an inner function is nested (and its outer counts it in n_inner), a C
#          header prototype whose definition is in a .c file is decl_def_elsewhere (and twin_bigger), a name held by two directories is a twin
#          in another directory, and file_twin_share / file_twin_files read each file's share of such names
#   N  [G] every name signal reads the symbol's leaf (after the last . or :, quotes kept, # not a separator), as the binary that wrote the
#          table's training dumps did: name_in_task and family pinned on six dotted / quoted / plain rows
#   L5 [G] C++ names that are not identifiers (~Buffer, operator<) in the neighbourhood: the feature path finishes (rc 0) and dumps them
#   L7 [G] a name holding a tab (a Markdown heading) is dumped with the tab as a space: every row has the header's 36 columns
#   X1 [G] (d) determinism: two default runs are byte-identical (bundle and candidates)   X2 [G] xmllint well-formed (when xmllint exists)
#
# Usage:  bash test/forstage2check.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/forstage2check.sh
#         RIPWIRE_STAGE2_BASE=<binary built before the stage> bash test/forstage2check.sh   (arm C)

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
unset RIPWIRE_STAGE2 RIPWIRE_STAGE2_MODEL RIPWIRE_STAGE2_FEATURES RIPWIRE_STAGE2_DUMP
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
BASE="${RIPWIRE_STAGE2_BASE:-}"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" forstage2check   # a binary that cannot run fails every arm: stop before them
echo "forstage2check: BIN=$BIN"

# (a) the compiled table is the committed, locked model
if command -v python3 >/dev/null 2>&1; then
    sha(){ python3 -c 'import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest())' "$1" 2>/dev/null; }
    lock="$( python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["table_sha256"])' "$ROOT/bench/ltr/pooled/TITLE_LOCK.json" 2>/dev/null )"
    have="$( sha "$ROOT/bench/stage2/model_pooled_title.txt" )"
    rlock="$( python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["table_sha256"])' "$ROOT/bench/ltr/pooled/REDUMP_LOCK.json" 2>/dev/null )"
    rhave="$( sha "$ROOT/bench/stage2/model_pooled_refit.txt" )"
    plock="$( python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["models_sha256"]["all.txt"])' "$ROOT/bench/stage2/DATA_LOCK.json" 2>/dev/null )"
    phave="$( sha "$ROOT/bench/stage2/model.txt" )"
    if python3 "$ROOT/bench/stage2/gen_header.py" "$ROOT/bench/stage2/model_pooled_title.txt" "$TMP/gen.h" >/dev/null 2>&1 \
       && cmp -s "$TMP/gen.h" "$ROOT/src/stage2model_gen.h" && grep -q 'kStage2FeatureCountTrained = 31;' "$ROOT/src/stage2model_gen.h" \
       && [ -n "$lock" ] && [ "$lock" = "$have" ] && [ -n "$rlock" ] && [ "$rlock" = "$rhave" ] && [ -n "$plock" ] && [ "$plock" = "$phave" ]; then
        ok "A src/stage2model_gen.h = gen_header.py(bench/stage2/model_pooled_title.txt), TITLE_LOCK's table (${have:0:16}); the 30-column refit is REDUMP_LOCK's, model.txt DATA_LOCK's all.txt"
    else
        no "A the compiled table is not the locked title table's (regenerated header differs, or sha256 ${have:0:16} != TITLE_LOCK ${lock:0:16}, or refit ${rhave:0:16} != REDUMP_LOCK ${rlock:0:16}, or model.txt ${phave:0:16} != DATA_LOCK ${plock:0:16})"
    fi
else
    no "A python3 is required to regenerate src/stage2model_gen.h"
fi

FIX="$TMP/fix"
mkdir -p "$FIX/net"
{
    echo 'class Connection:'
    echo '    """A pooled socket connection to the broker."""'
    for m in socket_timeout_keepalive reconnect_socket_heartbeat connection_timeout_interval socket_keepalive_options open_connection_heartbeat \
             connection_retry_timeout socket_interval_reader heartbeat_socket_writer keepalive_connection_close timeout_heartbeat_reset; do
        printf '    def %s(self, timeout=None):\n        """Socket connection step."""\n        return self.sock\n\n' "$m"
    done
    echo '    def drain_pending(self, queue):'
    echo '        """Empty the outgoing queue."""'
    echo '        while queue:'
    echo '            frame = queue.pop()'
    echo '            if frame.probe:'
    echo '                self.probe = frame.probe'
    echo '        return queue'
    echo ''
    echo '    def socket_options(self):'
    echo '        """Socket option table."""'
    echo '        return {"nodelay": True}'
    echo ''
    echo '    def socket_settings(self):'
    echo '        """Socket setting table."""'
    echo '        return {"heartbeat": self.heartbeat, "interval": self.interval, "keepalive": self.keepalive, "reset": self.reset}'
} > "$FIX/net/connection.py"
printf 'def parse_url(url):\n    """Split a broker url."""\n    return url.split(":")\n' > "$FIX/net/urls.py"

Q="The socket connection drops after a timeout even though keepalive is enabled: the heartbeat interval we configure is ignored, so the keepalive probe never fires and the connection times out; reconnecting the socket does not help either because the heartbeat interval is reset."
SHORT="socket connection keepalive heartbeat timeout"
[ "${#Q}" -ge 200 ] || { no "premise: the long task is ${#Q} bytes, under 200"; }
[ "${#SHORT}" -lt 200 ] || { no "premise: the short task is ${#SHORT} bytes"; }
cands(){ "$BIN" "$FIX" --for="$1" --format=candidates --top-k=30 --no-cache 2>/dev/null | grep -o '<cand [^>]*>' | sed 's/.* id="\([^"]*\)".*/\1/'; }
bundle(){ "$BIN" "$FIX" --for="$1" --no-cache 2>&1; }
rankof(){ grep -n -x -F "$2" <<<"$1" | head -1 | cut -d: -f1; }

# (b) default on where it fires; identical to off where it cannot
DEF_FULL="$( bundle "$Q" )"
OFF_FULL="$( RIPWIRE_STAGE2=0 bundle "$Q" )"
ONE_FULL="$( RIPWIRE_STAGE2=1 bundle "$Q" )"
if [ -n "$OFF_FULL" ] && [ "$DEF_FULL" != "$OFF_FULL" ] && grep -q '\[stage 2: [0-9]* rows changed place .* by a learned tree table over .*(RIPWIRE_STAGE2=0 turns it off)\]' <<<"$DEF_FULL"; then
    ok "B1 the default answer differs from RIPWIRE_STAGE2=0 and its note names the learned table"
else
    no "B1 the default answer equals RIPWIRE_STAGE2=0, or carries no note naming the learned table"
fi
b2=0
S_DEF="$( bundle "$SHORT" )"; S_OFF="$( RIPWIRE_STAGE2=0 bundle "$SHORT" )"
[ -n "$S_OFF" ] && [ "$S_DEF" = "$S_OFF" ] || { b2=1; no "B2 a short task: the default differs from RIPWIRE_STAGE2=0 (or is empty)"; }
N_DEF="$( "$BIN" "$FIX" --for="$Q" --no-route --no-cache 2>&1 )"; N_OFF="$( RIPWIRE_STAGE2=0 "$BIN" "$FIX" --for="$Q" --no-route --no-cache 2>&1 )"
[ -n "$N_OFF" ] && [ "$N_DEF" = "$N_OFF" ] || { b2=1; no "B2 --no-route: the default differs from RIPWIRE_STAGE2=0 (or is empty)"; }
[ "$b2" -eq 0 ] && ok "B2 where the stage cannot fire (a short task; --no-route) the default is byte-identical to RIPWIRE_STAGE2=0"
if [ -n "$DEF_FULL" ] && [ "$DEF_FULL" = "$ONE_FULL" ]; then ok "B3 unset == RIPWIRE_STAGE2=1 (on by default)"; else no "B3 the default differs from RIPWIRE_STAGE2=1"; fi

# (c) RIPWIRE_STAGE2=0 is the binary before the stage
if [ -z "$BASE" ]; then
    printf '  SKIP  C RIPWIRE_STAGE2_BASE is unset: no binary from before the stage to compare RIPWIRE_STAGE2=0 with\n'
elif [ ! -x "$BASE" ]; then
    no "C RIPWIRE_STAGE2_BASE=$BASE is not an executable"
else
    c=0
    for task in "$Q" "$SHORT"; do
        for args in "" "--format=candidates --top-k=100"; do
            new="$( RIPWIRE_STAGE2=0 "$BIN" "$FIX" --for="$task" $args --no-cache 2>/dev/null )"
            old="$( env -u RIPWIRE_STAGE2 "$BASE" "$FIX" --for="$task" $args --no-cache 2>/dev/null )"
            [ -n "$old" ] && [ "$new" = "$old" ] || { c=1; no "C RIPWIRE_STAGE2=0 differs from the old default (${#task}-byte task${args:+, $args})"; }
        done
    done
    [ "$c" -eq 0 ] && ok "C RIPWIRE_STAGE2=0 is byte-identical to the old binary's default (long and short task, bundle and candidates)"
fi

# M: the compiled table is the file's table
M_DEF="$( cands "$Q" )"
M_FILE="$( RIPWIRE_STAGE2_MODEL="$ROOT/bench/stage2/model_pooled_title.txt" cands "$Q" )"
M_PREV_N=0
for prev in model_pooled_refit.txt model.txt; do
    M_PREV_N=$(( M_PREV_N + $( RIPWIRE_STAGE2_MODEL="$ROOT/bench/stage2/$prev" "$BIN" "$FIX" --for="$Q" --no-cache 2>>"$TMP/errm" \
                               | grep -c 'by a learned tree table read from RIPWIRE_STAGE2_MODEL' ) ))
done
if [ -n "$M_DEF" ] && [ "$M_DEF" = "$M_FILE" ] && [ "$M_PREV_N" -ge 2 ] && ! grep -q 'stage 2 uses the hand blend' "$TMP/errm" 2>/dev/null; then
    ok "M the compiled table and bench/stage2/model_pooled_title.txt read at run time order every row alike; the refit and model.txt load as opt-ins"
else no "M the compiled table and model_pooled_title.txt order the rows differently, or the refit / model.txt do not load as opt-ins ($M_PREV_N of 2)"; fi

# P1 isolates the hand blend from the learned rerank (RIPWIRE_LTR=0): socket_settings's body holds four of the task's words
# (heartbeat, interval, keepalive, reset), drain_pending's one (probe); the stage puts the first above the second, and the body-less class row
# below connection_retry_timeout.
P_ON="$( RIPWIRE_LTR=0 RIPWIRE_STAGE2_MODEL=hand cands "$Q" )"
P_OFF="$( RIPWIRE_LTR=0 RIPWIRE_STAGE2=0 cands "$Q" )"
th="net/connection.py::Connection::socket_settings"; dp="net/connection.py::Connection::drain_pending"
cl="net/connection.py::Connection::Connection"; cr="net/connection.py::Connection::connection_retry_timeout"
a_off="$( rankof "$P_OFF" "$th" )"; b_off="$( rankof "$P_OFF" "$dp" )"; a_on="$( rankof "$P_ON" "$th" )"; b_on="$( rankof "$P_ON" "$dp" )"
c_off="$( rankof "$P_OFF" "$cl" )"; d_off="$( rankof "$P_OFF" "$cr" )"; c_on="$( rankof "$P_ON" "$cl" )"; d_on="$( rankof "$P_ON" "$cr" )"
if [ -n "$a_off" ] && [ -n "$b_off" ] && [ -n "$a_on" ] && [ -n "$b_on" ] && [ "$b_off" -lt "$a_off" ] && [ "$a_on" -lt "$b_on" ]; then
    ok "P1 socket_settings / drain_pending: $a_off/$b_off off -> $a_on/$b_on hand blend"
else
    no "P1 socket_settings / drain_pending: off $a_off/$b_off, hand blend $a_on/$b_on (want drain_pending first off, socket_settings first on)"
fi
if [ -n "$c_off" ] && [ -n "$d_off" ] && [ -n "$c_on" ] && [ -n "$d_on" ] && [ "$c_off" -lt "$d_off" ] && [ "$d_on" -lt "$c_on" ]; then
    ok "P1b the body-less class row falls below connection_retry_timeout ($c_off/$d_off -> $c_on/$d_on)"
else
    no "P1b class row / connection_retry_timeout: off $c_off/$d_off, hand blend $c_on/$d_on"
fi
ON="$( RIPWIRE_STAGE2=1 cands "$Q" )"

# G5 PROMOTE-ONLY: with a 1-row head (RIPWIRE_STAGE2="30,1,1"), every row that was in neither the stage-off head nor the stage-on head
# keeps its stage-off order — under the hand blend and under the compiled table. Handing the whole re-sorted set the leading slots broke
# this and pushed later files out of a capped list.
H_OFF="$( RIPWIRE_LTR=0 RIPWIRE_STAGE2=0 cands "$Q" )"
for scorer in hand compiled; do
    if [ "$scorer" = hand ]; then H_ON="$( RIPWIRE_LTR=0 RIPWIRE_STAGE2=30,1,1 RIPWIRE_STAGE2_MODEL=hand cands "$Q" )"
    else H_ON="$( RIPWIRE_LTR=0 RIPWIRE_STAGE2=30,1,1 cands "$Q" )"; fi
    HEADS="$( { head -1 <<<"$H_ON"; head -1 <<<"$H_OFF"; } | sort -u )"
    REST_ON="$( grep -v -x -F "$HEADS" <<<"$H_ON" )"
    REST_OFF="$( grep -v -x -F "$HEADS" <<<"$H_OFF" )"
    if [ "$scorer" = compiled ] && [ "$H_ON" = "$H_OFF" ]; then
        ok "G5 promote-only ($scorer): the head did not change, so nothing moved"
    elif [ -n "$REST_OFF" ] && [ "$REST_ON" = "$REST_OFF" ] && { [ "$scorer" = compiled ] || [ "$H_ON" != "$H_OFF" ]; }; then
        ok "G5 promote-only ($scorer): the $( wc -l <<<"$REST_OFF" | tr -d ' ' ) rows outside both heads kept their order"
    else
        no "G5 promote-only ($scorer): head changed=$( [ "$H_ON" != "$H_OFF" ] && echo yes || echo no ); rows outside both heads reordered or missing"
    fi
done

NOTE_ON="$( grep -c '\[stage 2: ' <<<"$ONE_FULL" )"
NOTE_OFF="$( grep -c '\[stage 2:' <<<"$OFF_FULL" )"
NOTE_HAND="$( RIPWIRE_STAGE2_MODEL=hand bundle "$Q" | grep -c '\[stage 2: .* by the hand blend of .*(RIPWIRE_STAGE2_MODEL=hand)' )"
if [ "$NOTE_ON" -ge 1 ] && [ "$NOTE_OFF" -eq 0 ] && [ "$NOTE_HAND" -ge 1 ]; then ok "P2 note on, absent off; RIPWIRE_STAGE2_MODEL=hand names the hand blend"
else no "P2 note on=$NOTE_ON off=$NOTE_OFF hand=$NOTE_HAND"; fi

S_ON="$( RIPWIRE_STAGE2=1 bundle "$SHORT" )"
if [ -n "$S_OFF" ] && [ "$S_ON" = "$S_OFF" ]; then ok "G2 a short task is untouched"; else no "G2 the short task changed with the stage on (or is empty)"; fi

g3=0
for bad in "on" "30,20,5,1" "0,20,5"; do
    out="$( RIPWIRE_STAGE2="$bad" "$BIN" "$FIX" --for="$Q" --no-cache 2>"$TMP/err" )"
    off="$( RIPWIRE_STAGE2=0 "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null )"
    if ! grep -q 'RIPWIRE_STAGE2 is set but malformed' "$TMP/err" || [ "$out" != "$off" ]; then g3=1; no "G3 RIPWIRE_STAGE2=$bad: not reported, or the answer is not the off answer"; fi
done
[ "$g3" -eq 0 ] && ok "G3 malformed values are reported and leave the stage off"

ALL="$( RIPWIRE_STAGE2=0 "$BIN" "$FIX" --for="$Q" --format=candidates --top-k=1000 --no-cache 2>/dev/null | grep -o '<cand [^>]*>' | sed 's/.* id="\([^"]*\)".*/\1/' | sort )"
extra="$( comm -13 <( printf '%s\n' "$ALL" ) <( printf '%s\n' "$ON" | sort ) )"
if [ -n "$ON" ] && [ -z "$extra" ]; then ok "G4 every id with the stage on is a fixture symbol"; else no "G4 ids not in the fixture's symbol list: $extra"; fi

# L1/L2: hand-made tables with no trees, only the start value: init feature 0 (-ln(1+place)) times +2^20 or -2^20.
printf 'ripwire.stage2_trees/v1\n22 20 0 1048576 0 0 0\n' >"$TMP/keep.txt"
printf 'ripwire.stage2_trees/v1\n22 20 0 -1048576 0 0 0\n' >"$TMP/flip.txt"
K_ON="$( RIPWIRE_LTR=0 RIPWIRE_STAGE2=1 RIPWIRE_STAGE2_MODEL="$TMP/keep.txt" cands "$Q" )"
F_ON="$( RIPWIRE_LTR=0 RIPWIRE_STAGE2=1 RIPWIRE_STAGE2_MODEL="$TMP/flip.txt" cands "$Q" )"
K_NOTE="$( RIPWIRE_LTR=0 RIPWIRE_STAGE2=1 RIPWIRE_STAGE2_MODEL="$TMP/flip.txt" "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null | grep -c 'by a learned tree table read from RIPWIRE_STAGE2_MODEL' )"
if [ -n "$K_ON" ] && [ "$K_ON" = "$P_OFF" ]; then ok "L1 a -ln(1+place) table keeps the stage-off order"; else no "L1 the -ln(1+place) table changed the stage-off order (or is empty)"; fi
if [ -n "$F_ON" ] && [ "$( head -1 <<<"$F_ON" )" != "$( head -1 <<<"$P_OFF" )" ] && [ "$K_NOTE" -ge 1 ]; then
    ok "L2 a +ln(1+place) table moves a new row first, and the note names the file's table"
else
    no "L2 the flipped table kept the first row, or the note does not name the file's table ($K_NOTE)"
fi
HAND="$( RIPWIRE_STAGE2_MODEL=hand cands "$Q" )"
sed 's#ripwire.stage2_trees/v1#ripwire.stage2_trees/v0#' "$TMP/keep.txt" >"$TMP/bad1.txt"
printf 'ripwire.stage2_trees/v1\n22 20 0 0 1 1 1\n0\n0 0 5 -1\n7\n' >"$TMP/bad2.txt"
l3=0
for bad in "$TMP/bad1.txt" "$TMP/bad2.txt"; do
    out="$( RIPWIRE_STAGE2_MODEL="$bad" cands "$Q" )"
    note="$( RIPWIRE_STAGE2_MODEL="$bad" "$BIN" "$FIX" --for="$Q" --no-cache 2>"$TMP/err" | grep -c 'by the hand blend of .* because the RIPWIRE_STAGE2_MODEL table is unusable' )"
    if ! grep -q 'RIPWIRE_STAGE2_MODEL: .* stage 2 uses the hand blend' "$TMP/err" || [ -z "$out" ] || [ "$out" != "$HAND" ] || [ "$note" -lt 1 ]; then
        l3=1; no "L3 $( basename "$bad" ): not reported, not the hand blend's rows, or the note does not name the fallback ($note)"
    fi
done
[ "$l3" -eq 0 ] && ok "L3 malformed tables are reported, the hand blend runs, and the note names the fallback"
DUMPED="$( RIPWIRE_STAGE2_FEATURES="$TMP/feat.tsv" "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null )"
PLAIN="$( "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null )"
cols="$( sed -n 2p "$TMP/feat.tsv" 2>/dev/null | awk -F'\t' '{print NF}' )"
rows="$( grep -vc '^#' "$TMP/feat.tsv" 2>/dev/null )"
if [ "$DUMPED" = "$PLAIN" ] && head -1 "$TMP/feat.tsv" | grep -q '^# ripwire.stage2_features/v3$' && [ "$cols" = "36" ] && [ "${rows:-0}" -ge 3 ]; then
    ok "L4 the feature dump: header, 31 features, $(( rows - 1 )) rows; the answer unchanged"
else
    no "L4 feature dump: columns=$cols rows=$rows, answer unchanged=$( [ "$DUMPED" = "$PLAIN" ] && echo yes || echo no )"
fi
# L6: a table reads the first F features of the vector, 22 <= F <= kStage2FeatCount (31). w30: L2's flip start (+ln(1+place)) and one tree
# whose node reads feature 29 (file_twin_files <= 0.5, float bits 0x3f000000) into two zero leaves: it loads, moves rows, and reads past 22.
printf 'ripwire.stage2_trees/v1\n30 20 0 -1048576 1 1 2\n0\n29 1056964608 -1 -2\n0 0\n' >"$TMP/w30.txt"
printf 'ripwire.stage2_trees/v1\n31 20 0 -1048576 1 1 2\n0\n30 1056964608 -1 -2\n0 0\n' >"$TMP/w31.txt"   # a node on title_cover (feature 30)
printf 'ripwire.stage2_trees/v1\n32 20 0 1048576 0 0 0\n' >"$TMP/w32.txt"
printf 'ripwire.stage2_trees/v1\n21 20 0 1048576 0 0 0\n' >"$TMP/w21.txt"
printf 'ripwire.stage2_trees/v1\n22 20 0 0 1 1 2\n0\n25 0 -1 -2\n7 8\n' >"$TMP/w22n25.txt"
l6=0
n30="$( RIPWIRE_STAGE2_MODEL="$TMP/w30.txt" "$BIN" "$FIX" --for="$Q" --no-cache 2>"$TMP/err30" | grep -c 'by a learned tree table read from RIPWIRE_STAGE2_MODEL' )"
if [ "$n30" -lt 1 ] || grep -q 'stage 2 uses the hand blend' "$TMP/err30"; then l6=1; no "L6 a 30-feature table is refused or not named in the note ($n30)"; fi
n31="$( RIPWIRE_STAGE2_MODEL="$TMP/w31.txt" "$BIN" "$FIX" --for="$Q" --no-cache 2>"$TMP/err31" | grep -c 'by a learned tree table read from RIPWIRE_STAGE2_MODEL' )"
if [ "$n31" -lt 1 ] || grep -q 'stage 2 uses the hand blend' "$TMP/err31"; then l6=1; no "L6 a 31-feature table (a node on title_cover) is refused or not named in the note ($n31)"; fi
for bad in w32 w21 w22n25; do
    RIPWIRE_STAGE2_MODEL="$TMP/$bad.txt" "$BIN" "$FIX" --for="$Q" --no-cache >/dev/null 2>"$TMP/err"
    grep -q 'RIPWIRE_STAGE2_MODEL: .* stage 2 uses the hand blend' "$TMP/err" || { l6=1; no "L6 $bad.txt was accepted"; }
done
[ "$l6" -eq 0 ] && ok "L6 tables of 22..31 features load (30- and 31-feature tables are named in the note); 21, 32 and a node past F are refused"
PT_FILE="$ROOT/bench/stage2/model_pooled.txt"
pt_lock="$( python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["table_sha256"])' "$ROOT/bench/stage2/pooled/DATA_LOCK.json" 2>/dev/null )"
pt_have="$( python3 -c 'import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest())' "$PT_FILE" 2>/dev/null )"
pt_f="$( sed -n 2p "$PT_FILE" 2>/dev/null | awk '{print $1}' )"
pt_n="$( RIPWIRE_STAGE2_MODEL="$PT_FILE" "$BIN" "$FIX" --for="$Q" --no-cache 2>"$TMP/errpt" | grep -c 'by a learned tree table read from RIPWIRE_STAGE2_MODEL' )"
if [ -n "$pt_lock" ] && [ "$pt_have" = "$pt_lock" ] && [ "$pt_f" = "30" ] && [ "$pt_n" -ge 1 ] && ! grep -q 'stage 2 uses the hand blend' "$TMP/errpt"; then
    ok "PT model_pooled.txt is pooled/DATA_LOCK.json's table (${pt_have:0:16}), reads 30 features, and loads"
else
    no "PT model_pooled.txt: sha256 ${pt_have:0:16} vs lock ${pt_lock:0:16}, F=$pt_f, named in the note $pt_n, fallback $( grep -c 'hand blend' "$TMP/errpt" )"
fi

# S: the structure columns on a fixture. web/session.js: createSession holds two inner functions; api/refresh.js holds another
# refreshToken (a twin in another directory); native/session.h declares session_refresh, defined with a body in native/session.c.
SF="$TMP/struct"; mkdir -p "$SF/web" "$SF/api" "$SF/native"
cat >"$SF/web/session.js" <<'JS'
function createSession(store, timeout, renew) {
  function refreshToken(token) {
    const fresh = store.refresh(token, timeout);
    store.save(fresh);
    return fresh;
  }
  function expireToken(token) {
    store.expire(token, renew);
    return null;
  }
  return { refreshToken, expireToken, store, timeout };
}
module.exports = { createSession };
JS
cat >"$SF/api/refresh.js" <<'JS'
function refreshToken(client, token) {
  return client.post('/token/refresh', { token });
}
module.exports = { refreshToken };
JS
printf 'struct session;\nint session_refresh(struct session *s, int timeout);\n' >"$SF/native/session.h"
cat >"$SF/native/session.c" <<'C'
#include "session.h"
int session_refresh(struct session *s, int timeout)
{
    int renewed = 0;
    if (s && timeout > 0) {
        renewed = session_token_refresh(s, timeout);
        session_store_save(s);
    }
    return renewed;
}
C
SQ="The session token refresh does not happen before the timeout: createSession's refreshToken never renews the token in the store, and session_refresh in the native session code returns before the token refresh; the api refreshToken client posts the stale token so the session expires."
RIPWIRE_STAGE2_FEATURES="$TMP/struct.tsv" "$BIN" "$SF" --for="$SQ" --no-cache >/dev/null 2>&1
# path, name, then the eight structure columns by header name
sgot="$( awk -F'\t' 'NR == 2 { for( i = 1; i <= NF; ++i ) c[$i] = i; next }
                     NR > 2  { printf "%s\t%s", $2, $5; n = split( "nested n_inner twin_files twin_otherdir twin_bigger decl_def_elsewhere file_twin_share file_twin_files", w, " " );
                               for( k = 1; k <= n; ++k ) printf "\t%s", ( w[k] in c ) ? $( c[w[k]] ) : "-"; printf "\n" }' "$TMP/struct.tsv" 2>/dev/null )"
s=0
while IFS='|' read -r want why; do
    if ! grep -q -x -F "$want" <<<"$sgot"; then s=1; no "S $why: want row '$( tr '\t' ' ' <<<"$want" )'"; fi
done <<EOF
web/session.js	refreshToken	1	0	0.6931472	1	0	0	0.33333334	0.6931472|an inner function is nested; refreshToken is also held by api/ (another directory)
web/session.js	expireToken	1	0	0	0	0	0	0.33333334	0.6931472|the second inner function is nested and holds no twin
web/session.js	createSession	0	1.0986123	0	0	0	0	0.33333334	0.6931472|the outer function counts its two inner functions: ln(1 + 2)
api/refresh.js	refreshToken	0	0	0.6931472	1	0	0	1	0.6931472|the other refreshToken: a twin in another directory of the same body bucket (not bigger), alone in its file
native/session.h	session_refresh	0	0	0.6931472	0	1	1	1	0.6931472|a header prototype whose definition (a larger body) is in a .c file
native/session.c	session_refresh	0	0	0.6931472	0	0	0	1	0.6931472|the definition: a twin in the same directory, not a declaration
EOF
[ "$s" -eq 0 ] && ok "S structure columns pinned: nested / n_inner, twins across files and directories, the header prototype, file twin shares"

# N: every name signal reads a symbol's LEAF (forstage2learn.h stage2detail::leafName): the part after the last '.' or ':', quotes kept,
# '#' not a separator — the rule of the binary the compiled table's training dumps came from. A dotted function (a JS module export named
# by its file, socket.heartbeat) and dotted / quoted TOML sections against single-word Python and Ruby functions; the values are those
# the training-dump binary writes for this fixture (fn073 bin/stage2_v3). Dropping the leaf (the full name) moved family on 2 of 1,990
# tune dumps (feast-5406, kedro-5187) and broke the table's reproducibility.
NF="$TMP/leaf"; mkdir -p "$NF/pkg" "$NF/web"
cat >"$NF/pkg/net.py" <<'PY'
def heartbeat(sock, interval, keepalive):
    """Send the heartbeat on the socket at the keepalive interval."""
    if keepalive and interval:
        sock.send_heartbeat(interval, keepalive)
    return sock.heartbeat_interval(keepalive)


def keepalive(sock, interval, heartbeat):
    """Keep the socket alive: heartbeat every interval."""
    while heartbeat and interval:
        sock.keepalive_probe(heartbeat, interval)
    return sock


def reconnect(sock, interval):
    """Reconnect the socket after the heartbeat interval timeout."""
    return sock.reconnect(interval)


def timeout(sock):
    return sock.timeout
PY
printf 'class Conn\n  def heartbeat(interval)\n    keepalive(interval)\n  end\nend\n' >"$NF/pkg/Conn.rb"
cat >"$NF/web/socket.heartbeat.js" <<'JS'
module.exports = function (sock, interval, keepalive, settings, probe, timeout, reset) {
  if (keepalive && interval && settings.heartbeat && probe) {
    sock.heartbeat(interval, keepalive, settings.keepalive, settings.interval);
    sock.probe(timeout, reset, settings.reset, settings.timeout);
  }
  return sock.keepalive(interval, settings.heartbeat, settings.reset, probe, timeout);
};
JS
cat >"$NF/web/conn.ts" <<'TS'
export class Conn {
  #heartbeat(sock: any, interval: number, keepalive: boolean) {
    return sock.heartbeat(interval, keepalive);
  }
  #keepaliveProbe(sock: any, interval: number) {
    return sock.keepalive(interval);
  }
}
TS
printf '[server."heartbeat"]\ninterval = 5\n[server.%s]\ninterval = 5\n[socket."keepalive.interval"]\ninterval = 5\n[probe.timeout]\nx = 1\n' "'keepalive'" >"$NF/settings.toml"
printf '[heartbeat."aa#bb"]\ninterval = 1\n[keepalive."cc:dd"]\ninterval = 1\n[timeout."ee::ff"]\ninterval = 1\n' >>"$NF/settings.toml"
NQ="The socket heartbeat is not sent at the keepalive interval: when the heartbeat interval is configured in settings the keepalive probe never fires and the socket times out; reconnecting the socket after the timeout does not help either because the heartbeat interval and keepalive settings are reset."
RIPWIRE_STAGE2_FEATURES="$TMP/leaf.tsv" "$BIN" "$NF" --for="$NQ" --no-cache >/dev/null 2>&1
# kind, name, name_in_task, family
leafgot="$( awk -F'\t' 'NR > 2 { print $4 "\t" $5 "\t" $21 "\t" $25 }' "$TMP/leaf.tsv" 2>/dev/null )"
n=0
while IFS='|' read -r want why; do
    if ! grep -q -x -F "$want" <<<"$leafgot"; then n=1; no "N $why: want row '$( tr '\t' ' ' <<<"$want" )'"; fi
done <<EOF
fn	socket.heartbeat	1	0.6213349|a dotted function reads its leaf: heartbeat is a task word, and it is the same name as two other bodies
fn	heartbeat	1	0.6213349|the leaf of the dotted anchor socket.heartbeat is the same name as this row (and three bodies share it)
sec	probe.timeout	1	0.4551196|a dotted section's leaf timeout is a task word
sec	server."heartbeat"	0	0.7213475|quotes stay in the leaf: "heartbeat" (quoted) is not the task word heartbeat
sec	keepalive."cc:dd"	0	0.7213475|':' separates: the leaf dd" is one part apart from a one-word anchor
sec	heartbeat."aa#bb"	0	0|'#' does not separate: the leaf "aa#bb" is two parts, apart from no anchor
EOF
[ "$n" -eq 0 ] && ok "N name signals read the leaf (after the last . or :, quotes kept, # not a separator): 6 rows of name_in_task / family pinned"

FIX2="$TMP/fix2"; cp -R "$FIX" "$FIX2"
{
    echo 'struct Buffer {'
    echo '    int interval = 0;'
    echo '    ~Buffer() { heartbeat_reset( interval ); keepalive_close( interval ); }'
    echo '    bool operator<( const Buffer& o ) const { return interval < o.interval; }'
    echo '    void heartbeat_reset( int keepalive ) { interval = keepalive; }'
    echo '    void keepalive_close( int timeout ) { interval = timeout; }'
    echo '};'
} >"$FIX2/net/buffer.cpp"
RIPWIRE_STAGE2_FEATURES="$TMP/feat2.tsv" "$BIN" "$FIX2" --for="$Q" --no-cache >/dev/null 2>&1; rc=$?
if [ "$rc" -eq 0 ] && grep -q -e '~Buffer' -e 'operator<' "$TMP/feat2.tsv" 2>/dev/null; then
    ok "L5 ~Buffer / operator< in the neighbourhood: the feature path finished and dumped them"
else
    no "L5 C++ operator / destructor names: rc=$rc, dumped=$( grep -c -e '~Buffer' -e 'operator<' "$TMP/feat2.tsv" 2>/dev/null )"
fi

# L7: a symbol name can hold a tab (a Markdown heading here; 12-17 an AsciiDoc section titled by a code block): the dump writes it as a space,
# so every row keeps the header's columns (a raw tab shifted the row and broke the offline loader).
TF="$TMP/tabfx"; mkdir -p "$TF/docs" "$TF/src"
printf '# Session refresh\n\n## refresh\ttoken renewal\n\nThe session token refresh renews the token before the timeout.\n\n## expiry\n\nTokens expire.\n' >"$TF/docs/session.md"
printf 'function refreshToken(store) {\n  return store.renew("token");\n}\nfunction expireToken(store) {\n  store.drop("token");\n}\n' >"$TF/src/session.js"
TQ="The session token refresh renewal does not happen before the timeout: refreshToken never renews the token and the session token renewal documentation says refresh token renewal happens before expiry of the session token."
RIPWIRE_STAGE2_FEATURES="$TMP/tab.tsv" "$BIN" "$TF" --for="$TQ" --no-cache >/dev/null 2>&1
tcols="$( awk -F'\t' 'NR > 1 { print NF }' "$TMP/tab.tsv" 2>/dev/null | sort -u | tr '\n' ' ' )"
if [ "$tcols" = "36 " ] && awk -F'\t' '$5 == "refresh token renewal"' "$TMP/tab.tsv" 2>/dev/null | grep -q .; then
    ok "L7 a heading holding a tab is dumped as 'refresh token renewal': every row has 36 columns"
else
    no "L7 a name holding a tab: column counts '$tcols' (want 36 only), the row 'refresh token renewal' $( awk -F'\t' '$5 == "refresh token renewal"' "$TMP/tab.tsv" 2>/dev/null | grep -c . )"
fi

# (d) determinism
ON2="$( cands "$Q" )"
DEF2="$( bundle "$Q" )"
if [ -n "$M_DEF" ] && [ "$M_DEF" = "$ON2" ] && [ "$DEF_FULL" = "$DEF2" ]; then ok "X1 deterministic: two default runs are byte-identical (bundle and candidates)"
else no "X1 two default runs differ (or are empty)"; fi
if command -v xmllint >/dev/null 2>&1; then
    if "$BIN" "$FIX" --for="$Q" --no-cache 2>/dev/null | xmllint --noout - 2>/dev/null; then ok "X2 well-formed"; else no "X2 xmllint rejects the answer"; fi
fi

[ "$fail" -eq 0 ] && echo "forstage2check: PASS" || echo "forstage2check: FAIL"
exit "$fail"
