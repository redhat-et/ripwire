#!/bin/bash
# run_ext.sh — the ext pair miner (fn074), stages 1-4 chained. Launch:
#   RIPWIRE_LEARNED_DATA=<data root> nohup bench/learned/pairs/ext/run_ext.sh > /dev/null 2>&1 &
# State (caches, logs, pairs_ext.jsonl) goes to $LEARNED_PAIRS/ext (default <data root>/pairs/ext); the scripts stay where they are.
# Each stage logs to logs/<stage>.log and ends it with an `exit=<rc>` line; run_ext.log gets per-stage lines and a final `exit=<rc>`.
# Rerunnable: a stage whose log already has `exit=0` is skipped; a stage that runs again resumes from its own state files.
# Stage 4 waits (inside s4_fetch.py) for the first fetch's log to carry an `exit=` line, since both spend the same REST budget.
SRC=$( cd "$( dirname "$0" )" && pwd )
abs() { mkdir -p "$1" && ( cd "$1" && pwd ); }   # a relative data root must mean the same directory after the cd below
if [ -n "${RIPWIRE_LEARNED_DATA:-}" ]; then RIPWIRE_LEARNED_DATA=$( abs "$RIPWIRE_LEARNED_DATA" ) || exit 1; export RIPWIRE_LEARNED_DATA; fi
if [ -n "${LEARNED_PAIRS:-}" ]; then LEARNED_PAIRS=$( abs "$LEARNED_PAIRS" ) || exit 1; export LEARNED_PAIRS; fi
PAIRS=${LEARNED_PAIRS:-${RIPWIRE_LEARNED_DATA:-$PWD/learned-data}/pairs}
D=$PAIRS/ext
FIRST_LOG=$PAIRS/fetch.log
mkdir -p "$D"
cd "$D" || exit 1
# wait for the first fetch only when its log exists (a fetch launched with `>> $FIRST_LOG`); pipeline.py runs that fetch to completion
# before this script and writes no such log, so an unconditional wait would never end
WAIT=(); [ -f "$FIRST_LOG" ] && WAIT=( --wait-log="$FIRST_LOG" )
mkdir -p "$D/logs"
say() { echo "$( date '+%F %T' ) $*" >> "$D/run_ext.log"; }
stage()
{
    local name=$1; shift
    local lg="$D/logs/$name.log"
    if [ -f "$lg" ] && grep -q '^exit=0$' "$lg"; then say "$name: already done (exit=0 in $lg), skipped"; return 0; fi
    say "$name: start"
    python3 "$@" >> "$lg" 2>&1
    local rc=$?
    echo "exit=$rc" >> "$lg"
    say "$name: exit=$rc"
    return $rc
}
say "run_ext start (pid $$)"
stage s1_repos  "$SRC/s1_repos.py"  "$D" --top=11000 && \
stage s2_cands  "$SRC/s2_cands.py"  "$D" && \
stage s3_select "$SRC/s3_select.py" "$D" --per-repo=40 && \
stage s4_fetch  "$SRC/s4_fetch.py"  "$D" --jobs=2 "${WAIT[@]}"
rc=$?
echo "exit=$rc" >> "$D/run_ext.log"
exit "$rc"
