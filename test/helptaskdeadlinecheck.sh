#!/usr/bin/env bash
# helptaskdeadlinecheck.sh — gate for `--help-task --deadline-ms=N` (issue #594, reported by @WingedGuardian).
#
# The prompt hooks run --help-task under the harness's hard timeout (Claude Code: 8 s). A cold index killed at the
# timeout saved no cache, so every prompt in a fresh worktree timed out forever. --deadline-ms=N answers in time or
# prints the ordinary abstention by N, while a detached child (forked before any thread) finishes the index and writes
# the cache; src/helpdeadline.h holds the design. Arms (red on a binary without the flag: it refuses --deadline-ms):
#   (A)  modifier contract: --deadline-ms without --help-task, =0 and =abc refuse with exit 1
#   (B)  NO REGRESSION: on a small fixture the in-time run's stdout and exit code are byte-identical to the run without
#        the flag, for a recommend, an abstain and a --legend=full task; an in-time run writes no meter row
#   (C)  slow index (the test-only RIPWIRE_TEST_HELPTASK_DELAY_MS knob): exit 0 by N + slack with status="abstain",
#        well-formed XML, a `deferred` cause=cold row (a root with no parse cache abstains at once, ROUTE-HOOK-DELIVER);
#        the child then finishes (status file state=finished rc=0), appends `warm-done` with rc=0 files=1, the root's
#        cache blob exists, and the next call is the plain answer
#   (M)  a WARM root whose answer outlasts N (the knob again) abstains by N + slack with ONE cause=overrun row
#   (N)  a warm answer that lands between N/2 (where the abstention's git facts are read) and N is still relayed,
#        byte-identical to the plain run, with no deferred row
#   (D)  a second prompt while the deferred child still runs abstains at once (cause=busy), not after its own deadline
#   (E)  two concurrent cold calls: both exit 0 (never 2), both abstain, ONE cold row, ONE warm-done row (one index)
#   (F)  a child killed mid-index is visible: the next call writes `warm-crashed` and answers like the plain run
#   (G)  a stale `running` record (started long ago) with the lock held is ignored: the call waits for the lock up to
#        its deadline (cause=lock-wait), never takes the busy shortcut
#   (H)  no call in this gate exited 2
#   (I)  a verb that dispatches AHEAD of --help-task (--index-out) is never supervised: it runs in-process to the end
#        (both blobs written when the call returns), never a help-task abstention while a detached child keeps writing
#   (J)  the relay pipes and the warm lock are close-on-exec: git grandchildren that outlive their git (a fake git on
#        PATH that backgrounds a sleep) keep neither the parent's pipe write ends (the in-time answer would wait out N)
#        nor the child's flock (every later call would wait on a lock nobody indexes under)
#   (K)  an abstention whose git facts outlast the deadline still relays a child that finished in time, the moment it
#        finishes: the answer, byte-identical to the plain run, not the abstention. The facts are read by the facts helper
#        from N/2 (helpdeadline.h); the knob holds the child past N/2, and a fake git makes the helper's `status` sleep 8 s,
#        past N
#   (O)  a COLD root whose abstention facts outlast the hook timeout (a fake git makes the parent's `status` sleep 5 s,
#        and the gate SIGKILLs the parent at N + 1 s, as a harness timeout does) still leaves an indexing child: it
#        finishes (state=finished rc=0) and the root's cache exists. Red on 3b0103d5f, which read the cold facts
#        BEFORE the fork, so the kill left no child and the next prompt was cold again (CodeRabbit #1018 [11])
#   (P)  an answer that is ready in time is relayed before the warm snapshot is finalized: with the finalization held
#        6 s (the test-only RIPWIRE_TEST_SNAPSHOT_FINISH_DELAY_MS knob) a warm call answers by N, byte-identical to the
#        plain run, with no deferred and no warm-done row, and the child still finishes (state=finished rc=0). Premise:
#        a plain run with a 2.5 s finalization delay takes at least 2.5 s (the knob is live on this path). Red on
#        3b0103d5f, whose parent relayed only after the child exited (CodeRabbit #1018 [28])
#   (I), (J) and (K) are red on f9079aa56 (before the CodeRabbit round 1 fixes on #598); (K) there exits 141: the
#        parent's 'D' to a child that had already exited raised SIGPIPE (os::write_nosigpipe now).
#
# TEST KNOB, test-only: RIPWIRE_TEST_HELPTASK_DELAY_MS=N makes the deadline child sleep N ms before the verb runs.
# TEST KNOB, test-only: RIPWIRE_TEST_SNAPSHOT_FINISH_DELAY_MS=N makes the warm snapshot's finalization (main.cpp
# finishWarmSnapshot) sleep N ms, on any run that finalizes one; (P) uses it.
# Each arm runs under its own TMPDIR (the cache dir) and RIPWIRE_HOME (the meter log) inside a private temp tree.
# Usage:  test/helptaskdeadlinecheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/helptaskdeadlinecheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "helptaskdeadlinecheck: no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" helptaskdeadlinecheck   # a binary that cannot run fails every arm: stop before them
command -v xmllint >/dev/null 2>&1 || { echo "helptaskdeadlinecheck: xmllint required"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "helptaskdeadlinecheck: python3 required"; exit 2; }
echo "helptaskdeadlinecheck: BIN=$BIN"

WORK="$( mktemp -d )"
SLACK_MS=3000          # exit-by-N+slack: the abstention's git facts and process start under a loaded CI runner
saw2=0

now_ms(){ python3 -c 'import time; print(int(time.time() * 1000))'; }
status_file(){ find "$1/ripwire/locks" -name 'ripwire-warm-*.status' 2>/dev/null | head -1; }
# Wait (bounded) for every deadline child under TMPDIR $1 to leave state=running, so nothing outlives the gate.
wait_children(){
    local st i
    st="$( status_file "$1" )"
    [ -n "$st" ] || return 0
    for i in $( seq 1 300 ); do
        grep -q '^state=running' "$st" 2>/dev/null || return 0
        kill -0 "$( sed -n 's/^pid=//p' "$st" )" 2>/dev/null || return 0   # a planted or crashed record names no live child
        sleep 0.2
    done
    return 1
}
cleanup(){
    for d in "$WORK"/env*/tmp; do [ -d "$d" ] && wait_children "$d"; done
    rm -rf "$WORK"
}
trap cleanup EXIT

# a small git fixture: one caller and one callee, so the router has a symbol to resolve
mkdir -p "$WORK/repo"
cat >"$WORK/repo/a.c" <<'EOF'
int parseConfig( int x ) { return x + 1; }
int main( void ) { return parseConfig( 2 ); }
EOF
git -C "$WORK/repo" init -q
git -C "$WORK/repo" add a.c
git -C "$WORK/repo" -c user.email=gate@example.invalid -c user.name=gate commit -qm fixture

# fresh_env NAME: a private cache dir + meter home; exports TMPDIR / RIPWIRE_HOME for the calls that follow
fresh_env(){
    E="$WORK/env-$1"
    mkdir -p "$E/tmp" "$E/home"
    export TMPDIR="$E/tmp" RIPWIRE_HOME="$E/home"
    unset RIPWIRE_ROUTE_METER RIPWIRE_TEST_HELPTASK_DELAY_MS
}
# counts print 0, not nothing, when no row was ever written (no routing.jsonl yet)
rows(){ cat "$RIPWIRE_HOME/routing.jsonl" 2>/dev/null | grep -c "\"status\":\"$1\"" || true; }
causes(){ cat "$RIPWIRE_HOME/routing.jsonl" 2>/dev/null | grep -c "\"cause\":\"$1\"" || true; }
note_rc(){ [ "$1" = 2 ] && saw2=1; return 0; }
TASK_NAMED="who calls parseConfig"
TASK_RECOMMEND="plan a feature"

# ── (A) modifier contract ─────────────────────────────────────────────────────────────────────────────────────────
fresh_env a
"$BIN" "$WORK/repo" --deadline-ms=500 >"$E/a1.out" 2>"$E/a1.err"; rc=$?; note_rc $rc
if [ "$rc" = 1 ] && grep -q -- '--deadline-ms' "$E/a1.err" && grep -q -- '--help-task' "$E/a1.err"; then
    ok "(A) --deadline-ms without --help-task refuses (exit 1) naming both flags"
else
    no "(A) --deadline-ms alone: exit $rc, stderr: $( head -c 200 "$E/a1.err" )"
fi
for bad in 0 abc 600001; do
    "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=$bad >/dev/null 2>"$E/a2.err"; rc=$?; note_rc $rc
    if [ "$rc" = 1 ] && grep -q -- '--deadline-ms' "$E/a2.err"; then
        ok "(A) --deadline-ms=$bad refuses (exit 1)"
    else
        no "(A) --deadline-ms=$bad: exit $rc"
    fi
done

# ── (B) in time = byte-identical ──────────────────────────────────────────────────────────────────────────────────
fresh_env b
"$BIN" "$WORK/repo" --help-task="$TASK_NAMED" >/dev/null 2>&1   # warm the cache; (C) covers the cold path
for spec in "recommend|$TASK_RECOMMEND|" "named|$TASK_NAMED|" "abstain|hello there|" "full|$TASK_RECOMMEND|--legend=full"; do
    name="${spec%%|*}"; rest="${spec#*|}"; task="${rest%%|*}"; extra="${rest#*|}"
    # shellcheck disable=SC2086
    "$BIN" "$WORK/repo" --help-task="$task" $extra >"$E/$name.plain" 2>/dev/null; rcP=$?; note_rc $rcP
    # shellcheck disable=SC2086
    "$BIN" "$WORK/repo" --help-task="$task" $extra --deadline-ms=120000 >"$E/$name.dl" 2>/dev/null; rcD=$?; note_rc $rcD
    if [ "$rcP" = "$rcD" ] && [ -s "$E/$name.plain" ] && cmp -s "$E/$name.plain" "$E/$name.dl"; then
        ok "(B) $name: stdout byte-identical with and without --deadline-ms (exit $rcP, $( wc -c <"$E/$name.plain" | tr -d ' ' ) B)"
    else
        no "(B) $name: plain exit $rcP vs deadline exit $rcD; $( cmp "$E/$name.plain" "$E/$name.dl" 2>&1 | head -1 )"
    fi
done
if grep -q 'status="recommend"' "$E/recommend.plain"; then
    ok "(B) the recommend task recommends (the identity covers a real answer)"
else
    no "(B) the recommend task did not recommend: $( head -c 300 "$E/recommend.plain" )"
fi
if [ ! -s "$RIPWIRE_HOME/routing.jsonl" ]; then
    ok "(B) in-time runs wrote no meter row"
else
    no "(B) in-time runs wrote meter rows: $( cat "$RIPWIRE_HOME/routing.jsonl" )"
fi

# ── (C) slow index: abstain by N + slack, the child finishes and the cache appears ────────────────────────────────
fresh_env c
N=1000
t0=$( now_ms )
RIPWIRE_TEST_HELPTASK_DELAY_MS=4000 "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=$N >"$E/c.out" 2>"$E/c.err"; rc=$?; note_rc $rc
t1=$( now_ms ); wall=$(( t1 - t0 ))
if [ "$rc" = 0 ] && [ "$wall" -lt $(( N + SLACK_MS )) ] && grep -q '<task-route[^>]* status="abstain"' "$E/c.out"; then
    ok "(C) slow index: exit 0 in ${wall} ms (N=$N, slack $SLACK_MS) with status=\"abstain\""
else
    no "(C) slow index: exit $rc in ${wall} ms; stdout: $( head -c 300 "$E/c.out" )"
fi
if xmllint --noout "$E/c.out" 2>/dev/null; then
    ok "(C) the abstention is well-formed XML"
else
    no "(C) the abstention fails xmllint"
fi
if [ "$( causes cold )" = 1 ] && [ "$( causes overrun )" = 0 ]; then
    ok "(C) one deferred cause=cold meter row (a root with no index abstains at once)"
else
    no "(C) cold rows: $( causes cold ), overrun rows: $( causes overrun )"
fi
if ! grep -q '"agent":"claude"' "$RIPWIRE_HOME/routing.jsonl" && grep -q '"agent":"ripwire","router":"warm"' "$RIPWIRE_HOME/routing.jsonl"; then
    ok "(C) the rows are agent=ripwire router=warm (never pooled into the agent=claude A/B readout)"
else
    no "(C) row identity wrong: $( head -1 "$RIPWIRE_HOME/routing.jsonl" )"
fi
if grep -q -- "$WORK" "$RIPWIRE_HOME/routing.jsonl" || grep -q 'parseConfig' "$RIPWIRE_HOME/routing.jsonl"; then
    no "(C) a meter row carries the root path or task text"
else
    ok "(C) the meter rows carry neither the root path nor the task text"
fi
st="$( status_file "$TMPDIR" )"
if [ -n "$st" ] && grep -q '^state=running' "$st"; then
    ok "(C) the status file says running while the child indexes"
else
    no "(C) status while running: $( cat "$st" 2>/dev/null | tr '\n' ' ' )"
fi
# (D) belongs here: the child is still running
t0=$( now_ms )
"$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=60000 >"$E/d.out" 2>/dev/null; rc=$?; note_rc $rc
t1=$( now_ms ); wall=$(( t1 - t0 ))
if [ "$rc" = 0 ] && [ "$wall" -lt "$SLACK_MS" ] && grep -q 'status="abstain"' "$E/d.out" && [ "$( causes busy )" = 1 ]; then
    ok "(D) a second prompt while the child runs abstains at once (${wall} ms of a 60000 ms deadline, cause=busy)"
else
    no "(D) second prompt: exit $rc in ${wall} ms, busy rows $( causes busy )"
fi
if wait_children "$TMPDIR"; then
    ok "(C) the child finished"
else
    no "(C) the child never left state=running"
fi
if grep -q '^state=finished' "$st" && grep -q '^rc=0' "$st" && grep -q '^files=1' "$st"; then
    ok "(C) status file: state=finished rc=0 files=1"
else
    no "(C) status file after: $( tr '\n' ' ' <"$st" )"
fi
if [ "$( rows warm-done )" = 1 ] && grep '"status":"warm-done"' "$RIPWIRE_HOME/routing.jsonl" | grep -q '"rc":0,"files":1'; then
    ok "(C) one warm-done row with rc=0 files=1"
else
    no "(C) warm-done rows: $( grep warm-done "$RIPWIRE_HOME/routing.jsonl" )"
fi
blobs=$( find "$TMPDIR/ripwire" -name 'ripwire-*.bin' -not -path '*/locks/*' 2>/dev/null | wc -l | tr -d ' ' )
if [ "$blobs" -ge 1 ]; then
    ok "(C) the child wrote the root's cache ($blobs blob)"
else
    no "(C) no cache blob after the child finished"
fi
"$BIN" "$WORK/repo" --help-task="$TASK_NAMED" >"$E/c.plain" 2>/dev/null
"$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=120000 >"$E/c.after" 2>/dev/null; rc=$?; note_rc $rc
[ -s "$E/c.plain" ] || no "zero-evidence premise (helptaskdeadlinecheck.sh:208): the file the next arm judges is empty, so its verdict proves nothing"
if cmp -s "$E/c.plain" "$E/c.after"; then
    ok "(C) the next call answers in time, byte-identical to the plain run"
else
    no "(C) the next call differs from the plain run"
fi

# ── (M) a warm root that overruns N abstains by N + slack (cause=overrun) ───────────────────────────────────────
N=1000
t0=$( now_ms )
RIPWIRE_TEST_HELPTASK_DELAY_MS=4000 "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=$N >"$E/m.out" 2>/dev/null; rc=$?; note_rc $rc
t1=$( now_ms ); wall=$(( t1 - t0 ))
if [ "$rc" = 0 ] && [ "$wall" -lt $(( N + SLACK_MS )) ] && grep -q '<task-route[^>]* status="abstain"' "$E/m.out" && [ "$( causes overrun )" = 1 ]; then
    ok "(M) warm overrun: exit 0 in ${wall} ms (N=$N, slack $SLACK_MS) with status=\"abstain\" and one cause=overrun row"
else
    no "(M) warm overrun: exit $rc in ${wall} ms, overrun rows $( causes overrun ); stdout: $( head -c 200 "$E/m.out" )"
fi
wait_children "$TMPDIR" || no "(M) the child never finished"

# ── (N) an answer after N/2 (the facts are read from there) but before N is relayed ─────────────────────────────
fresh_env n
"$BIN" "$WORK/repo" --help-task="$TASK_NAMED" >"$E/n.plain" 2>/dev/null   # warm: the parse cache exists
[ -s "$E/n.plain" ] || no "zero-evidence premise (helptaskdeadlinecheck.sh (N)): the plain answer is empty, so the identity proves nothing"
RIPWIRE_TEST_HELPTASK_DELAY_MS=6500 "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=12000 >"$E/n.out" 2>/dev/null; rc=$?; note_rc $rc
if [ "$rc" = 0 ] && cmp -s "$E/n.plain" "$E/n.out" && [ "$( rows deferred )" = 0 ]; then
    ok "(N) an answer past N/2 is relayed, byte-identical to the plain run, no deferred row"
else
    no "(N) answer past N/2: exit $rc, deferred rows $( rows deferred ); stdout $( head -c 200 "$E/n.out" )"
fi
wait_children "$TMPDIR" || no "(N) the child never finished"

# ── (E) two concurrent cold calls index once ──────────────────────────────────────────────────────────────────────
fresh_env e
for k in 1 2; do
    ( RIPWIRE_TEST_HELPTASK_DELAY_MS=3000 "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=800 >"$E/e$k.out" 2>/dev/null
      echo $? >"$E/e$k.rc" ) &
done
wait
rc1=$( cat "$E/e1.rc" ); rc2=$( cat "$E/e2.rc" ); note_rc "$rc1"; note_rc "$rc2"
if [ "$rc1" = 0 ] && [ "$rc2" = 0 ] && grep -q 'status="abstain"' "$E/e1.out" && grep -q 'status="abstain"' "$E/e2.out"; then
    ok "(E) both concurrent cold calls exit 0 with the abstention"
else
    no "(E) concurrent calls: exit $rc1 / $rc2"
fi
if [ "$( causes cold )" = 1 ]; then
    ok "(E) exactly one call started an index (one cold row)"
else
    no "(E) cold rows: $( causes cold )"
fi
wait_children "$TMPDIR" || no "(E) the child never finished"
if [ "$( rows warm-done )" = 1 ]; then
    ok "(E) exactly one warm-done row (one index)"
else
    no "(E) warm-done rows: $( rows warm-done )"
fi

# ── (F) a crashed child is visible, and the next call recovers ────────────────────────────────────────────────────
fresh_env f
RIPWIRE_TEST_HELPTASK_DELAY_MS=60000 "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=300 >/dev/null 2>&1; note_rc $?
st="$( status_file "$TMPDIR" )"
pid="$( sed -n 's/^pid=//p' "$st" 2>/dev/null )"
if [ -n "$pid" ] && kill -9 "$pid" 2>/dev/null; then
    for i in $( seq 1 50 ); do kill -0 "$pid" 2>/dev/null || break; sleep 0.1; done
    "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" >"$E/f.plain" 2>/dev/null
    "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=120000 >"$E/f.out" 2>/dev/null; rc=$?; note_rc $rc
    if [ "$( rows warm-crashed )" = 1 ] && grep -q '^state=finished' "$st" && cmp -s "$E/f.plain" "$E/f.out"; then
        ok "(F) the killed child is recorded (warm-crashed) and the next call answers like the plain run"
    else
        no "(F) after the crash: warm-crashed rows $( rows warm-crashed ), status $( tr '\n' ' ' <"$st" )"
    fi
else
    no "(F) no running child pid to kill (status: $( tr '\n' ' ' <"$st" 2>/dev/null ))"
fi

# ── (G) a stale running record is ignored ─────────────────────────────────────────────────────────────────────────
# One deferred run leaves the lock, status and marker files; then a planted `running` record + a marker naming the same
# pid, with the lock held by a stand-in. A FRESH record takes the busy shortcut (the control); a STALE one does not.
fresh_env g
RIPWIRE_TEST_HELPTASK_DELAY_MS=1000 "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=200 >/dev/null 2>&1; note_rc $?
wait_children "$TMPDIR" || no "(G) the setup child never finished"
st="$( status_file "$TMPDIR" )"
lock="$( find "$TMPDIR/ripwire/locks" -name 'ripwire-warm-*.lock' | head -1 )"
marker="$( find "$TMPDIR/ripwire/locks" -name 'ripwire-warm-*.deferred' | head -1 )"
held_call(){   # held_call STARTED OUTNAME DEADLINE -> wall ms in $wall, exit in $rc
    printf 'state=running\npid=999999\nstarted=%s\nrc=-1\nms=-1\nfiles=-1\n' "$1" >"$st"
    printf '999999\n' >"$marker"
    rm -f "$E/held"
    python3 -c 'import fcntl, sys, time; f = open(sys.argv[1], "a"); fcntl.flock(f, fcntl.LOCK_EX); open(sys.argv[2], "w").close(); time.sleep(3)' \
        "$lock" "$E/held" &
    holder=$!
    for i in $( seq 1 50 ); do [ -f "$E/held" ] && break; sleep 0.1; done
    t0=$( now_ms )
    "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms="$3" >"$E/$2.out" 2>/dev/null; rc=$?; note_rc $rc
    t1=$( now_ms ); wall=$(( t1 - t0 ))
    wait "$holder"
}
if [ -n "$st" ] && [ -n "$lock" ] && [ -n "$marker" ]; then
    held_call "$( date +%s )" gfresh 20000
    if [ "$rc" = 0 ] && [ "$( causes busy )" = 1 ] && [ "$wall" -lt "$SLACK_MS" ]; then
        ok "(G) control: a fresh running record with the lock held takes the busy shortcut (${wall} ms of a 20000 ms deadline)"
    else
        no "(G) control: exit $rc in ${wall} ms, busy rows $( causes busy )"
    fi
    held_call 1 gstale 700
    if [ "$rc" = 0 ] && [ "$wall" -ge 650 ] && [ "$( causes lock-wait )" = 1 ] && [ "$( causes busy )" = 1 ]; then
        ok "(G) a stale running record is ignored: the call waited for the lock (${wall} ms, cause=lock-wait)"
    else
        no "(G) stale record: exit $rc in ${wall} ms, lock-wait $( causes lock-wait ) busy $( causes busy )"
    fi
else
    no "(G) setup: status '$st' lock '$lock' marker '$marker'"
fi

# ── (I) a verb ahead of --help-task is not supervised ─────────────────────────────────────────────────────────────
fresh_env i
RIPWIRE_TEST_HELPTASK_DELAY_MS=3000 "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --index-out="$E/idx" --deadline-ms=300 \
    >"$E/i.out" 2>"$E/i.err"; rc=$?; note_rc $rc
if [ "$rc" = 0 ] && [ -s "$E/idx.lean.ripwirecache" ] && [ -s "$E/idx.rich.ripwirecache" ] && ! grep -q '<task-route' "$E/i.out" \
    && [ ! -s "$RIPWIRE_HOME/routing.jsonl" ]; then
    ok "(I) --index-out with --help-task --deadline-ms runs in-process: both blobs written at exit, no abstention, no row"
else
    no "(I) --index-out under --deadline-ms: exit $rc, stdout $( head -c 200 "$E/i.out" ), blobs $( ls "$E" | grep -c ripwirecache )"
fi
wait_children "$TMPDIR" || no "(I) a deadline child never finished"

# fake_git DIR MODE: a `git` on PATH that runs the real one; MODE=linger backgrounds an 8 s sleep that inherits every
# descriptor not marked close-on-exec; MODE=slowfacts makes every `status` call of the facts helper sleep 8 s: outside
# THIS gate's process group (the helper and the deadline child each left it, setsid) and not under the deadline child
# (the pid its status file names, found among the call's ancestors); MODE=slowcold makes every `status` call NOT under the
# deadline child sleep 5 s (the parent's abstention facts; before the fork there is no child, so every call sleeps).
REAL_GIT="$( command -v git )"
GATE_PGID="$( ps -o pgid= -p $$ | tr -d ' ' )"
fake_git(){
    mkdir -p "$1"
    cat >"$1/git" <<EOF
#!/bin/sh
case "$2" in
    linger) ( sleep 8 ) </dev/null >/dev/null 2>&1 & ;;
    slowfacts) case " \$* " in *" status "*)
        child=\$( find "\$TMPDIR/ripwire/locks" -name 'ripwire-warm-*.status' -exec sed -n 's/^pid=//p' {} + 2>/dev/null | head -1 )
        p=\$\$; mine=0
        for _ in 1 2 3 4; do p=\$( ps -o ppid= -p "\$p" | tr -d ' ' ); [ "\$p" = "\$child" ] && mine=1; done
        [ "\$( ps -o pgid= -p \$\$ | tr -d ' ' )" != "$GATE_PGID" ] && [ "\$mine" = 0 ] && { mkdir -p "$1/slept"; sleep 8; } ;; esac ;;
    slowcold) case " \$* " in *" status "*)
        child=\$( find "\$TMPDIR/ripwire/locks" -name 'ripwire-warm-*.status' -exec sed -n 's/^pid=//p' {} + 2>/dev/null | head -1 )
        p=\$\$; mine=0
        for _ in 1 2 3 4; do p=\$( ps -o ppid= -p "\$p" | tr -d ' ' ); [ "\$p" = "\$child" ] && mine=1; done
        [ "\$mine" = 0 ] && { mkdir -p "$1/slept"; sleep 5; touch "$1/slept/done"; } ;; esac ;;
esac
exec "$REAL_GIT" "\$@"
EOF
    chmod +x "$1/git"
}

# ── (J) no descriptor leaks into a git grandchild ─────────────────────────────────────────────────────────────────
# The lingering sleeps start under BOTH processes' git calls: the parent's (the abstention's facts) would hold its relay
# pipes' write ends, so the child's answer never reads as finished; the child's would hold the flock past its exit.
fresh_env j
"$BIN" "$WORK/repo" --help-task="$TASK_NAMED" >"$E/j.plain" 2>/dev/null   # warm: the child answers in well under N
fake_git "$E/bin" linger
t0=$( now_ms )
PATH="$E/bin:$PATH" "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=3000 >"$E/j.out" 2>/dev/null; rc=$?; note_rc $rc
t1=$( now_ms ); wall=$(( t1 - t0 ))
lock="$( find "$TMPDIR/ripwire/locks" -name 'ripwire-warm-*.lock' | head -1 )"
held="$( python3 -c 'import fcntl, sys
f = open(sys.argv[1], "a")
try:
    fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB); print("free")
except OSError:
    print("held")' "$lock" 2>&1 )"
if [ "$rc" = 0 ] && cmp -s "$E/j.plain" "$E/j.out" && [ "$wall" -lt 3000 ] && [ "$held" = free ]; then
    ok "(J) lingering git grandchildren hold no relay pipe and no warm lock: answered in ${wall} ms, byte-identical; lock free"
else
    no "(J) lingering git grandchildren: exit $rc in ${wall} ms, lock $held, stdout $( head -c 200 "$E/j.out" )"
fi

# ── (K) slow abstention facts never cost an in-time answer ────────────────────────────────────────────────────────
fresh_env k
"$BIN" "$WORK/repo" --help-task="$TASK_NAMED" >"$E/k.plain" 2>/dev/null   # warm: the child answers in well under N
fake_git "$E/bin" slowfacts
t0=$( now_ms )
RIPWIRE_TEST_HELPTASK_DELAY_MS=6500 PATH="$E/bin:$PATH" "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=12000 >"$E/k.out" 2>/dev/null; rc=$?; note_rc $rc
t1=$( now_ms ); wall=$(( t1 - t0 ))
if [ -d "$E/bin/slept" ] && [ "$rc" = 0 ] && cmp -s "$E/k.plain" "$E/k.out" && [ "$wall" -lt 12000 ]; then
    ok "(K) git facts slower than N: the child's in-time answer is relayed (${wall} ms of 12000), byte-identical to the plain run"
else
    no "(K) slow git facts: slept=$( [ -d "$E/bin/slept" ] && echo 1 || echo 0 ) exit $rc in ${wall} ms, stdout $( head -c 200 "$E/k.out" )"
fi
wait_children "$TMPDIR" || no "(K) the child never finished"

# ── (O) a hook timeout during a cold root's abstention facts still leaves an indexing child ────────────────────────
fresh_env o
fake_git "$E/bin" slowcold
N=1000
PATH="$E/bin:$PATH" "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=$N >"$E/o.out" 2>/dev/null &
parent=$!
t0=$( now_ms )
# the kill must land inside the delayed facts call: wait (bounded) for the fake git's marker, then past the deadline (CR #1030:
# a startup slower than the fixed sleep killed the parent before the facts call began, and the arm failed a correct build)
for i in $( seq 1 300 ); do [ -d "$E/bin/slept" ] && break; kill -0 "$parent" 2>/dev/null || break; sleep 0.1; done
left=$(( ( N / 1000 + 1 ) * 1000 - ( $( now_ms ) - t0 ) ))
[ "$left" -gt 0 ] && sleep "$( printf '%d.%03d' $(( left / 1000 )) $(( left % 1000 )) )"
killed=0; [ ! -s "$E/o.out" ] && kill -9 "$parent" 2>/dev/null && killed=1   # the harness's hard timeout, mid-facts
wait "$parent" 2>/dev/null
for i in $( seq 1 50 ); do [ -f "$E/bin/slept/done" ] && break; sleep 0.2; done   # the orphaned slow git, gone
st="$( status_file "$TMPDIR" )"
blobs=0
if [ -n "$st" ] && wait_children "$TMPDIR"; then
    blobs=$( find "$TMPDIR/ripwire" -name 'ripwire-*.bin' -not -path '*/locks/*' 2>/dev/null | wc -l | tr -d ' ' )
fi
if [ ! -d "$E/bin/slept" ] || [ "$killed" = 0 ]; then
    no "(O) zero-evidence premise: the parent's git facts never slept (slept=$( [ -d "$E/bin/slept" ] && echo 1 || echo 0 )) or the parent had already exited (killed=$killed), so the arm judged nothing"
elif [ -n "$st" ] && grep -q '^state=finished' "$st" && grep -q '^rc=0' "$st" && [ "$blobs" -ge 1 ]; then
    ok "(O) the parent killed mid-facts (N=$N, killed at $(( N / 1000 + 1 )) s) left an indexing child: state=finished rc=0, $blobs cache blob"
else
    no "(O) the parent killed mid-facts left no finished child: status '$( tr '\n' ' ' <"$st" 2>/dev/null )', blobs $blobs"
fi

# ── (P) an in-time answer is relayed before the snapshot is finalized ────────────────────────────────────────────
fresh_env p
"$BIN" "$WORK/repo" --help-task="$TASK_NAMED" >"$E/p.plain" 2>/dev/null   # warm: the parse cache and the snapshot exist
t0=$( now_ms )
RIPWIRE_TEST_SNAPSHOT_FINISH_DELAY_MS=2500 "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" >/dev/null 2>&1
t1=$( now_ms ); pwall=$(( t1 - t0 ))
N=2000
t0=$( now_ms )
RIPWIRE_TEST_SNAPSHOT_FINISH_DELAY_MS=6000 "$BIN" "$WORK/repo" --help-task="$TASK_NAMED" --deadline-ms=$N >"$E/p.out" 2>/dev/null; rc=$?; note_rc $rc
t1=$( now_ms ); wall=$(( t1 - t0 ))
wait_children "$TMPDIR" || no "(P) the child never finished"
st="$( status_file "$TMPDIR" )"
if [ "$pwall" -lt 2500 ] || [ ! -s "$E/p.plain" ]; then
    no "(P) zero-evidence premise: a plain run with a 2500 ms finalization delay took ${pwall} ms (the knob is not live), or the plain answer is empty"
elif [ "$rc" = 0 ] && cmp -s "$E/p.plain" "$E/p.out" && [ "$wall" -lt "$N" ] && [ "$( rows deferred )" = 0 ] && [ "$( rows warm-done )" = 0 ] \
     && [ -n "$st" ] && grep -q '^state=finished' "$st" && grep -q '^rc=0' "$st"; then
    ok "(P) a 6 s finalization never costs an in-time answer: relayed in ${wall} ms (N=$N), byte-identical, no deferred or warm-done row; the child finished"
else
    no "(P) slow finalization: exit $rc in ${wall} ms (N=$N), deferred rows $( rows deferred ), warm-done rows $( rows warm-done ), status '$( tr '\n' ' ' <"$st" 2>/dev/null )', stdout $( head -c 200 "$E/p.out" )"
fi

# ── (L) each prompt hook's deadline fits the timeout skills/install.sh registers for it ─────────────────────────
# deadline + helpdeadline.h kStartedWaitMs (the bounded handoff past N) + 1000 ms for the rest of the hook <= timeout.
# The Codex hook once passed 6000 ms under a 6 s timeout: a cold index was still killed before the abstention printed.
started=$( sed -nE 's/.*kStartedWaitMs *= *([0-9]+);.*/\1/p' "$ROOT/src/helpdeadline.h" )
for pair in "claude:Ripwire routing hook" "codex:Selecting a focused Ripwire CLI route"; do
    agent=${pair%%:*}
    dl=$( sed -nE 's/.*--deadline-ms=([0-9]+).*/\1/p' "$ROOT/hooks/ripwire-$agent-route.sh" | head -1 )
    if [ "$agent" = claude ]; then
        to=$( grep -E 'UserPromptSubmit \+=' "$ROOT/skills/install.sh" | sed -nE 's/.*timeout: *([0-9]+).*/\1/p' | head -1 )
    else
        to=$( grep -E -B1 "statusMessage: \"${pair#*:}\"" "$ROOT/skills/install.sh" | sed -nE 's/.*timeout: *([0-9]+).*/\1/p' | head -1 )
    fi
    if [ -n "$dl" ] && [ -n "$to" ] && [ -n "$started" ] && [ $(( dl + started + 1000 )) -le $(( to * 1000 )) ]; then
        ok "(L) $agent hook: --deadline-ms=$dl + ${started} ms handoff + 1000 ms fits its ${to} s timeout"
    else
        no "(L) $agent hook: deadline '${dl}' ms + '${started}' ms handoff + 1000 ms does not fit timeout '${to}' s"
    fi
done

# ── (H) ──────────────────────────────────────────────────────────────────────────────────────────────────────────
if [ "$saw2" = 0 ]; then
    ok "(H) no call in this gate exited 2"
else
    no "(H) a call exited 2"
fi

echo
[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
