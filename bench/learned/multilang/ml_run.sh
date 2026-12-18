#!/bin/bash
# ml_run.sh — the multi-language mine + dump, chained. Two lanes run at once:
#   mine lane (1 process): per language, ml_cands.py then ml_fetch.py (GitHub API through the user's own gh login), each logging to
#                          logs/<stage>_<lang>.log and ending it with an `exit=<rc>` line;
#   dump lane (2 processes): per language, once its fetch log has exit=0, ml_dump.py workers 0 and 1 of 2 on that language.
# So at most three processes work at once. Every stage resumes from its own files; a stage whose log already has exit=0 is skipped.
#   LEARNED_MULTILANG=<root> ML_BIN=<stage-2 binary> ML_GIVEN_BIN=<--given dump binary> nohup bench/learned/multilang/ml_run.sh [LANGS...] &
# Stop: kill the ml_run.sh processes; rerun to resume. A dump worker that stopped on the disk or download guard leaves no exit=0.
# ML_LANES=mine|dump|both (default both) runs one lane alone, e.g. to restart the dump lane while the mine lane is still going.
SRC=$( cd "$( dirname "$0" )" && pwd )
: "${LEARNED_MULTILANG:?set LEARNED_MULTILANG}" "${ML_BIN:?set ML_BIN}" "${ML_GIVEN_BIN:?set ML_GIVEN_BIN}"
export LEARNED_MULTILANG
LANGS=${*:-java ts js go rust c cpp csharp ruby}
L=$LEARNED_MULTILANG/logs; mkdir -p "$L"
KEEP_REPOS=${ML_KEEP_REPOS:-60}; PER_REPO=${ML_PER_REPO:-12}
RUN=$$                     # this invocation: a stage it runs writes `start=$RUN` before its `exit=`, so an older attempt's exit= is not read as this one's
say() { echo "$( date '+%F %T' ) $*" >> "$L/ml_run.log"; }
stage()
{
    local lg=$1; shift
    if [ -f "$lg" ] && grep -q '^exit=0$' "$lg"; then return 0; fi
    echo "start=$RUN" >> "$lg"
    python3 "$@" >> "$lg" 2>&1; local rc=$?
    echo "exit=$rc" >> "$lg"; say "$( basename "$lg" ): exit=$rc"; return $rc
}
mine_lane()
{
    local bad=0
    for l in $LANGS; do
        if ! stage "$L/cands_$l.log" "$SRC/ml_cands.py" "$l" --keep-repos="$KEEP_REPOS" --min-cands=6 --max-pages=4; then
            bad=1; printf 'start=%s\nexit=cands\n' "$RUN" >> "$L/fetch_$l.log"   # a terminal result the dump lane can read: no fetch this run
            continue
        fi
        stage "$L/fetch_$l.log" "$SRC/ml_fetch.py" "$l" --per-repo="$PER_REPO" --min-cands=6 --jobs=2 || bad=1
    done
    return $bad
}
fetch_state()   # the fetch result the dump lane may act on: exit=0 from any run, else (when this invocation runs the mine lane) this run's own
{
    local lg="$L/fetch_$1.log"
    if grep -q '^exit=0$' "$lg" 2>/dev/null; then echo 0; return; fi
    if [ "$LANES" = dump ]; then   # the mine lane runs elsewhere: the latest attempt's exit= (none yet after its start= = still running)
        awk '/^start=/ { v = ""; next } /^exit=/ { v = substr( $0, 6 ) } END { if( v != "" ) print v }' "$lg" 2>/dev/null; return
    fi
    awk -v r="start=$RUN" '$0 == r { s = 1; next } s && /^exit=/ { v = substr( $0, 6 ) } END { if( v != "" ) print v }' "$lg" 2>/dev/null
}
dump_lane()
{
    local bad=0 st
    for l in $LANGS; do
        while st=$( fetch_state "$l" ); [ -z "$st" ]; do sleep 60; done
        [ "$st" = 0 ] || { say "dump $l: fetch failed (exit=$st), skipped"; continue; }
        if [ -f "$L/dumpdone_$l.log" ] && grep -q '^exit=0$' "$L/dumpdone_$l.log"; then continue; fi
        say "dump $l: start"
        n0=$( cat "$L"/dump_w0.log 2>/dev/null | wc -l ); n1=$( cat "$L"/dump_w1.log 2>/dev/null | wc -l )
        python3 "$SRC/ml_dump.py" 0 2 --langs="$l" --bin="$ML_BIN" --given-bin="$ML_GIVEN_BIN" >> "$L/dumpdone_$l.log" 2>&1 & p0=$!
        python3 "$SRC/ml_dump.py" 1 2 --langs="$l" --bin="$ML_BIN" --given-bin="$ML_GIVEN_BIN" >> "$L/dumpdone_$l.log" 2>&1 & p1=$!
        wait $p0; r0=$?; wait $p1; r1=$?
        if tail -n +$(( n0 + 1 )) "$L/dump_w0.log" | grep -q 'STOP:' || tail -n +$(( n1 + 1 )) "$L/dump_w1.log" | grep -q 'STOP:'; then
            echo "exit=3" >> "$L/dumpdone_$l.log"; say "dump $l: a worker stopped on a guard; lane ends"; return 3
        fi
        rc=$(( r0 | r1 )); echo "exit=$rc" >> "$L/dumpdone_$l.log"; say "dump $l: exit=$rc"
        [ "$rc" = 0 ] || bad=1
    done
    return $bad
}
say "ml_run start (pid $$) langs: $LANGS"
LANES=${ML_LANES:-both}
m=; d=; rm_=0; rd=0
[ "$LANES" = dump ] || { mine_lane & m=$!; }
[ "$LANES" = mine ] || { dump_lane & d=$!; }
if [ -n "$m" ]; then wait "$m"; rm_=$?; fi
if [ -n "$d" ]; then wait "$d"; rd=$?; fi
say "ml_run end (mine lane exit=$rm_, dump lane exit=$rd)"
[ "$rm_" = 0 ] && [ "$rd" = 0 ]
