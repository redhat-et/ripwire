#!/usr/bin/env bash
# walksilencecheck.sh — WALK-CLOCK-SILENCE (owner 2026-12-02): the history walk is cut when git goes QUIET, not when a total clock
# runs out; a slow walk leaves timing lines in the cache dir, and a terminal user sees a progress line (src/gitmine.h THE BUDGET,
# src/gitwalklog.h).
#
# Why: a 20 s TOTAL clock cut a loaded machine's walk at a different commit each run, so two runs of one question differed
# (#961: estchargecheck #7, cold vs warm --metrics). Under load git keeps writing, only slower; a silence clock lets that walk finish.
# Every arm drives a PATH shim git that shapes only the record walk (`-z --raw`), over a 601-commit fast-import fixture (no network).
# The stored qchurn stream is deleted before every run: a stored COMPLETE stream answers without walking, which would make an arm vacuous.
#
# Arms:
#   (A) slow but steady: the walk arrives in 500 pieces 50 ms apart (25 s, never quiet). --for answers with no history_unread, and the
#       walk log shows a complete churn walk of all 601 commits that took >= 24 s (the premise: it WAS slow). Red on the old 20 s clock.
#   (B) a git silent mid-walk past the silence limit (2 s here, 3 s of silence): --for is cut and says git wrote nothing for 2 s, NOT
#       that the prefix moves with machine load; the log says silence_cut; --cochange's history_cut names the silence too.
#   (C) a git that streams past a 3 s total backstop: --for is cut and says the backstop's prefix moves with machine load; the log says
#       total_cap; --cochange's history_cut names the 3 s backstop.
#   (D) the log: a walk faster than the threshold leaves no line; a slower one leaves a `running` line (end_utc `-`) when it crosses
#       the threshold and its end line when it ends, 8 tab-separated fields each (start_utc end_utc seconds commits outcome repo_root
#       kind longest_silence); a log past 1 MiB rotates to .1; the answer's stdout is byte-identical with and without log lines, and
#       stderr stays empty.
#   (K) a process killed mid-walk (an agent's tool timeout, played by a 3 s alarm, threshold 1 s) leaves exactly one `running`
#       line and no end line: a running line without its end line now means "killed".
#   (P) the progress line: (P1) stderr to a file shows no progress byte on a 25 s walk; under a terminal (`script`), (P2) stdout and
#       the exit code are byte-identical to the non-terminal run and (P3) at least one `reading git history…` line appears.
#   (R) red, only when RIPWIRE_BASE_BIN names a pre-fix binary: (A) is cut and (D) writes no line.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
TMP="$(mktemp -d "${TMPDIR:-/tmp}/rw-walksilence.XXXXXX")"; trap 'rm -rf "$TMP"' EXIT
fail=0; pass=0
ok()  { pass=$((pass+1)); echo "ok   $1"; }
bad() { fail=$((fail+1)); echo "FAIL $1"; }
check() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }
REALGIT="$(command -v git)"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com GIT_CONFIG_NOSYSTEM=1 HOME="$TMP/home"
mkdir -p "$HOME"

# ── the fixture: 1 + 600 commits over the last 25 days, one C file of ten touched per commit ──
FX="$TMP/fx"; git init -q -b main "$FX"
for i in 0 1 2 3 4 5 6 7 8 9; do printf 'int f%s( int a ) { return a + %s; }\nint g%s( int a ) { return f%s( a ) * 2; }\n' "$i" "$i" "$i" "$i" > "$FX/m$i.c"; done
git -C "$FX" add -A; git -C "$FX" commit -qm base
now=$(date +%s)
{ for n in $(seq 1 600); do
    f=$(( n % 10 )); ts=$(( now - (600 - n) * 3600 )); body="int f$f( int a ) { return a + $n; }"
    printf 'commit refs/heads/main\ncommitter t <t@example.com> %s +0000\ndata %s\nc%s\n' "$ts" "$(( ${#n} + 1 ))" "$n"
    [ "$n" = 1 ] && printf 'from refs/heads/main^0\n'
    printf 'M 100644 inline m%s.c\ndata %s\n%s\n\n' "$f" "$(( ${#body} + 1 ))" "$body"
  done; } | git -C "$FX" fast-import --quiet 2>/dev/null
git -C "$FX" reset -q --hard main
COMMITS="$(git -C "$FX" rev-list --count HEAD)"
[ "$COMMITS" = 601 ] || { echo "SKIP: the fixture has $COMMITS commits, not 601"; exit 2; }

# ── the shim: only the record walk is shaped ──
SHIM="$TMP/shim"; mkdir -p "$SHIM"
cat > "$SHIM/git" <<SH
#!/bin/sh
case " \$* " in
  *" -z "*" --raw "*|*" -z --raw "*) ;;
  *) exec "$REALGIT" "\$@" ;;
esac
case "\${SHIM_MODE:-}" in
  steady) "$REALGIT" "\$@" | perl -e 'local \$/; my \$all = <STDIN>; my ( \$n, \$gap ) = @ARGV; my \$len = length \$all; my \$per = int( ( \$len + \$n - 1 ) / \$n ) || 1;
            for( my \$o = 0; \$o < \$len; \$o += \$per ) { syswrite( STDOUT, substr( \$all, \$o, \$per ) ); select( undef, undef, undef, \$gap ) }' "\${SHIM_CHUNKS:-500}" "\${SHIM_GAP:-0.05}"; exit 0 ;;
  stall)  "$REALGIT" "\$@" | perl -e 'local \$/; my \$all = <STDIN>; my ( \$head, \$s ) = @ARGV; syswrite( STDOUT, substr( \$all, 0, \$head ) ); sleep \$s;
            syswrite( STDOUT, substr( \$all, \$head ) )' "\${SHIM_HEAD:-20000}" "\${SHIM_SILENT:-3}"; exit 0 ;;
esac
exec "$REALGIT" "\$@"
SH
chmod +x "$SHIM/git"

export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
LOG="$TMPDIR/ripwire/gitwalk.log"
# a stored COMPLETE qchurn stream answers without walking, even under --no-cache; the blobs live in hashed subdirectories
forget() { find "$TMPDIR/ripwire" -name '*qchurn*' -type f -exec rm -f {} + 2>/dev/null; }
# run BIN OUT ERR [VAR=value ...] -- ARGS...: from the fixture, the shim first on PATH, an ALARM s alarm (90); prints "rc seconds"
run() {
  local bin=$1 out=$2 err=$3; shift 3
  local envs=(); while [ "$1" != "--" ]; do envs+=( "$1" ); shift; done; shift
  forget
  local t0 rc; t0=$(date +%s)
  ( cd "$FX" && env PATH="$SHIM:$PATH" "${envs[@]}" perl -e "alarm ${ALARM:-90}; exec @ARGV" "$bin" . --no-cache "$@" >"$out" 2>"$err" ); rc=$?
  echo "$rc $(( $(date +%s) - t0 ))"
}
unread()  { grep -q 'history_unread="1"' "$1"; }
comment() { grep -o '<!-- history_unread=1[^>]*-->' "$1" | head -1; }
loglines() { [ -f "$LOG" ] && wc -l < "$LOG" | tr -d ' ' || echo 0; }

# ── (A) slow but steady ──
rm -f "$LOG"
read -r rc secs <<<"$(run "$BIN" "$TMP/a.out" "$TMP/a.err" SHIM_MODE=steady RIPWIRE_GIT_WALK_LOG_SECONDS=1 -- --for="edit f1")"
echo "    (A) rc=$rc ${secs}s log: $( tr '\t' '|' < "$LOG" 2>/dev/null | tr '\n' ' ' )"
check "(A) a 25 s walk that never goes quiet completes: no history_unread (rc=$rc ${secs}s)" '[ "$rc" = 0 ] && ! unread "$TMP/a.out"'
check "(A) premise: the log shows a complete churn walk of all 601 commits that took >= 24 s" \
  'awk -F"\t" "\$5==\"complete\" && \$7==\"churn\" && \$4==601 && \$3>=24 {f=1} END{exit !f}" "$LOG"'
check "(P1) stderr to a file: no progress byte on a 25 s walk ($(wc -c < "$TMP/a.err" | tr -d ' ') stderr bytes)" '! grep -q "reading git history" "$TMP/a.err" && ! grep -q "$(printf "\r")" "$TMP/a.err"'

# ── (B) git silent mid-walk past the silence limit ──
rm -f "$LOG"
read -r rc secs <<<"$(run "$BIN" "$TMP/b.out" "$TMP/b.err" SHIM_MODE=stall RIPWIRE_GIT_WALK_SILENCE_SECONDS=2 RIPWIRE_GIT_WALK_LOG_SECONDS=0 -- --for="edit f1")"
echo "    (B) rc=$rc ${secs}s $(comment "$TMP/b.out" | cut -c1-400)"
check "(B) --for against a git silent 3 s mid-walk (limit 2 s): cut, disclosed as a silence cut (rc=$rc ${secs}s)" \
  '[ "$rc" = 0 ] && unread "$TMP/b.out" && comment "$TMP/b.out" | grep -q "Git wrote nothing for 2 s, so the walk stopped where git stalled"'
check "(B) ... and a silence cut does not claim its prefix moves with machine load" '! comment "$TMP/b.out" | grep -q "moves with machine load"'
check "(B) ... the log says silence_cut for the churn walk" 'awk -F"\t" "\$5==\"silence_cut\" && \$7==\"churn\" {f=1} END{exit !f}" "$LOG"'
read -r rc secs <<<"$(run "$BIN" "$TMP/b2.out" "$TMP/b2.err" SHIM_MODE=stall RIPWIRE_GIT_WALK_SILENCE_SECONDS=2 -- --cochange=m1.c)"
check "(B2) --cochange: history_cut names the silence, not machine load ($(grep -o 'history_cut=[^.]*' "$TMP/b2.err" | head -1))" \
  'grep -q "1 of them stopped because git wrote nothing for 2 s" "$TMP/b2.err" && ! grep -q "moves with machine load" "$TMP/b2.err"'

# ── (C) a git that streams past the total backstop ──
rm -f "$LOG"
read -r rc secs <<<"$(run "$BIN" "$TMP/c.out" "$TMP/c.err" SHIM_MODE=steady RIPWIRE_GIT_WALK_SECONDS=3 RIPWIRE_GIT_WALK_LOG_SECONDS=0 -- --for="edit f1")"
echo "    (C) rc=$rc ${secs}s $(comment "$TMP/c.out" | cut -c1-400)"
check "(C) --for streaming past a 3 s backstop: cut, and the backstop's prefix moves with machine load (rc=$rc ${secs}s)" \
  '[ "$rc" = 0 ] && unread "$TMP/c.out" && comment "$TMP/c.out" | grep -q "Where the total time backstop or the commit cap cut it, the prefix reached moves with machine load"'
check "(C) ... the log says total_cap for the churn walk" 'awk -F"\t" "\$5==\"total_cap\" && \$7==\"churn\" {f=1} END{exit !f}" "$LOG"'
read -r rc secs <<<"$(run "$BIN" "$TMP/c2.out" "$TMP/c2.err" SHIM_MODE=steady RIPWIRE_GIT_WALK_SECONDS=3 -- --cochange=m1.c)"
check "(C2) --cochange: history_cut names the 3 s backstop" 'grep -q "1 of them ran into the 3 s total backstop" "$TMP/c2.err"'

# ── (D) the log ──
rm -f "$LOG" "$LOG.1"
run "$BIN" "$TMP/d0.out" "$TMP/d0.err" RIPWIRE_GIT_WALK_LOG_SECONDS=1 -- --for="edit f1" >/dev/null
check "(D0) a walk faster than the 1 s threshold leaves no line ($(loglines) lines)" '[ "$(loglines)" = 0 ]'
run "$BIN" "$TMP/d1.out" "$TMP/d1.err" SHIM_MODE=steady SHIM_CHUNKS=40 RIPWIRE_GIT_WALK_LOG_SECONDS=1 -- --for="edit f1" >/dev/null
RUNNING="$( sed -n 1p "$LOG" 2>/dev/null )"; ENDED="$( sed -n 2p "$LOG" 2>/dev/null )"
echo "    (D1) $( printf '%s' "$RUNNING" | tr '\t' '|' )"
echo "    (D1) $( printf '%s' "$ENDED" | tr '\t' '|' )"
ISO='[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}Z'
check "(D1) a 2 s walk leaves exactly two lines: running, then its end" '[ "$(loglines)" = 2 ]'
check "(D1) ... the running line, written as the walk crossed 1 s: ISO start, end -, seconds, commits so far, running, root, churn, silence" \
  'printf "%s\n" "$RUNNING" | grep -Eq "^$ISO	-	[0-9]+\.[0-9]	[0-9]+	running	[^	]+	churn	[0-9]+\.[0-9]$"'
check "(D1) ... the end line: ISO start, ISO end, seconds, 601 commits, complete, the root, churn, longest silence; the same start" \
  'printf "%s\n" "$ENDED" | grep -Eq "^$ISO	$ISO	[0-9]+\.[0-9]	601	complete	[^	]+	churn	[0-9]+\.[0-9]$" && [ "$(printf "%s" "$RUNNING" | cut -f1)" = "$(printf "%s" "$ENDED" | cut -f1)" ]'
perl -e 'print "x" x 1048600, "\n"' > "$LOG"
run "$BIN" "$TMP/d2.out" "$TMP/d2.err" SHIM_MODE=steady SHIM_CHUNKS=40 RIPWIRE_GIT_WALK_LOG_SECONDS=1 -- --for="edit f1" >/dev/null
check "(D2) a log past 1 MiB rotates to .1, and the new lines start a fresh file" \
  '[ -f "$LOG.1" ] && [ "$( wc -c < "$LOG.1" | tr -d " " )" -ge 1048576 ] && [ "$(loglines)" = 2 ] && grep -q "	complete	" "$LOG"'
run "$BIN" "$TMP/d3.out" "$TMP/d3.err" SHIM_MODE=steady SHIM_CHUNKS=40 RIPWIRE_GIT_WALK_LOG_SECONDS=0 -- --for="edit f1" >/dev/null
check "(D3) the log changes no answer byte: stdout identical with and without a line, stderr empty" 'cmp -s "$TMP/d1.out" "$TMP/d3.out" && [ ! -s "$TMP/d3.err" ]'

# ── (K) killed mid-walk: a running line and no end line ──
rm -f "$LOG"
read -r rc secs <<<"$(ALARM=3 run "$BIN" "$TMP/k.out" "$TMP/k.err" SHIM_MODE=steady RIPWIRE_GIT_WALK_LOG_SECONDS=1 -- --for="edit f1")"
echo "    (K) rc=$rc ${secs}s log: $( tr '\t' '|' < "$LOG" 2>/dev/null | tr '\n' ' ' )"
check "(K) premise: the 3 s alarm killed ripwire mid-walk (rc=$rc ${secs}s)" '[ "$rc" != 0 ] && [ "$secs" -lt 10 ]'
check "(K) ... the log holds exactly one line, a running churn line, and no end line" \
  '[ "$(loglines)" = 1 ] && awk -F"\t" "NR==1 && \$2==\"-\" && \$5==\"running\" && \$7==\"churn\" {f=1} END{exit !f}" "$LOG"'

# ── (P) the progress line under a terminal ──
# `script` gives the child a pseudo-terminal; stdout goes to a file inside it, so only stderr is the terminal. BSD and util-linux
# spell it differently; a host with neither says so and skips (P2/P3), never passes them blind.
cat > "$TMP/ttyrun.sh" <<SH
cd "$FX" || exit 2
find "$TMPDIR/ripwire" -name '*qchurn*' -type f -exec rm -f {} + 2>/dev/null
env PATH="$SHIM:\$PATH" SHIM_MODE=steady perl -e 'alarm 90; exec @ARGV' "$BIN" . --no-cache --for="edit f1" > "$TMP/p.out"
echo \$? > "$TMP/p.rc"
SH
if script --version >/dev/null 2>&1; then
  script -q -e -c "sh $TMP/ttyrun.sh" "$TMP/p.tty" >/dev/null 2>&1 </dev/null
elif command -v script >/dev/null 2>&1; then
  script -q "$TMP/p.tty" sh "$TMP/ttyrun.sh" >/dev/null 2>&1 </dev/null
fi
if [ -f "$TMP/p.rc" ]; then
  echo "    (P) tty transcript: $( tr '\r' '~' < "$TMP/p.tty" | cut -c1-200 )"
  check "(P2) under a terminal, stdout and the exit code are byte-identical to the non-terminal run (rc=$(cat "$TMP/p.rc"))" \
    '[ "$(cat "$TMP/p.rc")" = 0 ] && cmp -s "$TMP/a.out" "$TMP/p.out"'
  check "(P3) ... and the terminal shows at least one progress line ($(grep -o "reading git history[^,]*, [0-9]* s" "$TMP/p.tty" | wc -l | tr -d " ") seen)" \
    'grep -q "ripwire: reading git history… [0-9,]* commits, [0-9]* s" "$TMP/p.tty"'
else
  echo "SKIP (P2/P3): no working script(1) on this host to fake a terminal"
fi

# ── (R) red-first, on a named pre-fix binary ──
if [ -n "${RIPWIRE_BASE_BIN:-}" ]; then
  rm -f "$LOG"
  read -r rc secs <<<"$(run "$RIPWIRE_BASE_BIN" "$TMP/r.out" "$TMP/r.err" SHIM_MODE=steady RIPWIRE_GIT_WALK_LOG_SECONDS=1 -- --for="edit f1")"
  check "(R1) the pre-fix binary cut the slow-but-steady walk (rc=$rc ${secs}s)" 'unread "$TMP/r.out"'
  check "(R2) ... and wrote no log line" '[ "$(loglines)" = 0 ]'
fi

echo "walksilencecheck: $pass ok, $fail failed"
[ "$fail" = 0 ]
