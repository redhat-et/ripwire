#!/usr/bin/env bash
# gitreaddeadlinecheck.sh — the two `git diff` reads in src/prcontext.h keep their OWN finite deadline
# (RIPWIRE_GIT_READ_SECONDS / kGitReadMaxSeconds), independent of the history walk's budget
# (RIPWIRE_GIT_WALK_SECONDS / kGitWalkMaxSeconds, src/gitmine.h THE BUDGET).
#
# WHY THIS FILE EXISTS. Both budgets were one variable. The history walk is deliberately allowed to run
# unbounded — `RIPWIRE_GIT_WALK_SECONDS=0` is documented as "no limit" and scripts/ci-xplat-outputs.sh
# exports exactly that, so two runs of one script on one runner cut the walk at the same commit and their
# outputs agree. The same `0` also removed the deadline from `git diff --name-only` and `git diff
# --numstat`, which are not the walk: a hung or very slow git then held the whole process inside
# os::pipeReadSome until the job's own timeout killed it. Raised by CodeRabbit on #907. It was LATENT
# there — that script's ripwire surface never reaches these readers — but anyone exporting the walk budget
# process-wide got `--pr-context`, `--affected`, `--map-diff`, `--situ` and the MCP twins unbounded.
#
# NOT A PERF BUDGET. The standing ruling of 2026-08-08 is that a wall-clock threshold on how FAST our own
# code runs is an invalid gate. Nothing here measures our speed. Every arm drives a git SHIM that sleeps a
# fixed number of seconds, and asserts which side of its own deadline the read came back on — a
# behavioural outcome (cut / not cut, refused / served), with 3x or more between the shim's sleep and the
# deadline under test, and the deadline itself pinned to a steady_clock that no machine load can stretch.
# Do not retire this as a perf budget.
#
# ARMS
#   (A) THE REGRESSION, with a positive control. The walk budget is 0 — the #907 shape — and the read
#       budget is left at its default. A git that sleeps 90 s in `diff --numstat` must be CUT at the 20 s
#       default, the cut said on stderr naming RIPWIRE_GIT_READ_SECONDS, and the changed files served from
#       the tree-level list. On a pre-fix binary this run blocks for the whole sleep: arm (R) runs it.
#   (A3) ... and the same holds for --situ, the other verb a shell reaches these readers through.
#   (B) BOTH reads keep a deadline. `--numstat` and `--name-only` both stalled, read budget 3 s: the run
#       ends inside both budgets, says so, and serves NO list — a prefix of the rows is not an answer.
#   (B3) BOTH numstat passes keep one each. `--pr-context=REF` runs a second pass for the base-moved
#       probe (prcontext.h, result.baseAnchored), and the gate sees two cuts rather than one.
#   (C) INDEPENDENCE. Read budget 5 s beside a walk budget of 3 s: the READ variable decides the reads
#       (the cut is said at 5 s), so the walk variable has no say over them in either direction.
#   (D) `0` IS "no limit" on the new variable too, as it is on the walk's — opt-in, and honoured: a 25 s
#       stall under a read budget of 0 is NOT cut, and numstat's own rows are what gets served.
#   (E) A MALFORMED value keeps the DEFAULT, never "no limit" (gitBudgetValue's VALIDATE): `-1`, `+0` and
#       a whitespace-padded ` -0` under the same 90 s stall are each still cut at 20 s. strtoull is not the
#       screen — it skips space and takes a sign, so the last two parsed as a clean 0, which is "no limit"
#       (CodeRabbit on #913). The digit screen in front of the conversion is what these three pin.
#   (F) SOURCE: the walk's deadline reaches only the walk, and the read's deadline only the prior and prcontext.h's two
#       readers. This is the structural guard — an edit that re-couples them fails here even if every
#       behavioural arm above still passes on that day's defaults. The walks are two: forEachGitLogRecord, and
#       --clones' cochange= history walk (src/clonecochange.h, one walk deadline over its four reads through
#       forEachGitLineBy — CodeRabbit on #1072; its behaviour under a stalled git is test/clonecochangecheck.sh T1-T5).
#   (R) RED-FIRST, only when RIPWIRE_BASE_BIN names a pre-fix binary: (A)'s run outlives its own timeout.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
# arm (R) runs its binary from inside the fixture, so a relative RIPWIRE_BASE_BIN has to be resolved HERE, the way $BIN is: resolved
# later it would name nothing and (R) would go red on a binary that was never found. Its `secs -ge 39` bound means that red could not
# have been mistaken for a pass, but it is a red about the path and not about the deadline, so it is refused as setup instead.
case "${RIPWIRE_BASE_BIN:-}" in ''|/*) ;; *) RIPWIRE_BASE_BIN="$PWD/$RIPWIRE_BASE_BIN" ;; esac
[ -z "${RIPWIRE_BASE_BIN:-}" ] || [ -x "$RIPWIRE_BASE_BIN" ] || { echo "gitreaddeadlinecheck: RIPWIRE_BASE_BIN=$RIPWIRE_BASE_BIN is not executable"; exit 2; }
[ -x "$BIN" ] || { echo "gitreaddeadlinecheck: no ripwire binary at $BIN"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" gitreaddeadlinecheck   # a binary that cannot run fails every arm: stop before them
command -v perl >/dev/null 2>&1 || { echo "gitreaddeadlinecheck: perl is required (the per-run timeout)"; exit 2; }
TMP="$( mktemp -d "${TMPDIR:-/tmp}/rw-gitread.XXXXXX" )"; trap 'rm -rf "$TMP"' EXIT
fail=0; pass=0
ok()  { pass=$(( pass + 1 )); echo "ok   $1"; }
bad() { fail=$(( fail + 1 )); echo "FAIL $1"; }
check() { if eval "$2"; then ok "$1"; else bad "$1"; fi; }
REALGIT="$( command -v git )"
export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com GIT_CONFIG_NOSYSTEM=1 HOME="$TMP/home"
mkdir -p "$HOME"

# ── the fixture: a few commits of C, plus an uncommitted edit. A DIRTY tree diffed against HEAD is ONE
# numstat pass, which is what keeps the 20 s-default arms at one deadline each; (B3) asks for the two-pass
# shape on purpose by naming a base ref.
FX="$TMP/fx"; git init -q -b main "$FX" || exit 2
for i in 1 2 3; do
  printf 'int f%s( int a ) { return a + %s; }\nint g%s( int a ) { return f%s( a ) * 2; }\n' "$i" "$i" "$i" "$i" > "$FX/m$i.c"
done
git -C "$FX" add -A; git -C "$FX" commit -qm one
for i in 1 2 3; do echo "// edit $i" >> "$FX/m$i.c"; git -C "$FX" add -A; git -C "$FX" commit -qm "edit $i"; done
printf 'int uncommitted( int a ) { return a - 1; }\n' >> "$FX/m1.c"

# ── the adversary: a git earlier on PATH that sleeps in the diff reads and then execs the real one ──
SHIM="$TMP/shim"; mkdir -p "$SHIM"
cat > "$SHIM/git" <<SH
#!/bin/sh
case " \$* " in *" diff "*" --numstat "*) [ -n "\${NUMSTAT_SLEEP:-}" ] && sleep "\$NUMSTAT_SLEEP" ;; esac
case " \$* " in *" diff "*" --name-only "*) [ -n "\${NAMEONLY_SLEEP:-}" ] && sleep "\$NAMEONLY_SLEEP" ;; esac
exec "$REALGIT" "\$@"
SH
chmod +x "$SHIM/git"

# stalled <alarm> <binary> <verb> <env assignment>...  — the stalled run, timed. Sets $rc and $secs.
stalled() {
  local alarm="$1" bin="$2" verb="$3"; shift 3
  local t0; t0=$( date +%s )
  ( cd "$FX" && PATH="$SHIM:$PATH" env "$@" perl -e 'alarm shift; exec @ARGV' "$alarm" "$bin" "$FX" --no-cache "$verb" >"$TMP/out" 2>"$TMP/err" )
  rc=$?; secs=$(( $( date +%s ) - t0 ))
}
cuts() { grep -c 'git budget' "$TMP/err" 2>/dev/null || true; }

# LIVENESS. The fixture is dirty, the shim is in the path of the reads under test, and an unstalled run
# lists the changed file. Without this every arm below could be green because nothing was ever read.
stalled 60 "$BIN" --pr-context
check "(live) the shim passes an unstalled run through: the changed file is listed (rc=$rc)" \
      '[ "$rc" = 0 ] && grep -q "<pr-context [^>]*files=\"[1-9]" "$TMP/out" && [ "$( cuts )" = 0 ]'

# ── (A) the regression: the walk budget is 0 and the reads still keep the 20 s default ──
# 90 s of stall against a 20 s deadline, with a verdict bound of 60 s: 4.5x on one side, 3x on the other.
stalled 75 "$BIN" --pr-context NUMSTAT_SLEEP=90 RIPWIRE_GIT_WALK_SECONDS=0
check "(A) walk budget 0: a git stalled in --numstat is still cut at the 20 s read default (rc=$rc ${secs}s)" \
      '[ "$rc" = 0 ] && [ "$secs" -lt 60 ] && grep -q "git diff --numstat did not finish within the 20 s git budget (RIPWIRE_GIT_READ_SECONDS)" "$TMP/err"'
check "(A2) ... and the changed files are served from the tree-level list, not from a prefix of the rows" \
      'grep -q "<pr-context [^>]*files=\"[1-9]" "$TMP/out"'
stalled 40 "$BIN" --situ NUMSTAT_SLEEP=90 RIPWIRE_GIT_WALK_SECONDS=0 RIPWIRE_GIT_READ_SECONDS=3
check "(A3) ... and --situ reaches the same readers and the same budget (rc=$rc ${secs}s)" \
      '[ "$secs" -lt 30 ] && grep -q "did not finish within the 3 s git budget (RIPWIRE_GIT_READ_SECONDS)" "$TMP/err"'

# ── (B) both reads, each under its own deadline; the fallback list is a read too ──
stalled 60 "$BIN" --pr-context NUMSTAT_SLEEP=90 NAMEONLY_SLEEP=90 RIPWIRE_GIT_READ_SECONDS=3 RIPWIRE_GIT_WALK_SECONDS=0
check "(B) --numstat and --name-only both stalled: the run ends inside both 3 s budgets (rc=$rc ${secs}s)" \
      '[ "$secs" -lt 40 ] && grep -q "git diff --name-only did not finish within the 3 s git budget (RIPWIRE_GIT_READ_SECONDS)" "$TMP/err"'
check "(B2) ... and serves no changed-file list at all: a prefix of the rows is not an answer" \
      '! grep -q "files=\"[1-9]" "$TMP/out"'
stalled 60 "$BIN" --pr-context=HEAD~2 NUMSTAT_SLEEP=90 RIPWIRE_GIT_READ_SECONDS=3 RIPWIRE_GIT_WALK_SECONDS=0
check "(B3) --pr-context=REF: the base-moved probe is a second numstat pass, and it is cut too ($( cuts ) cuts, ${secs}s)" \
      '[ "$secs" -lt 40 ] && [ "$( cuts )" -ge 2 ]'

# ── (C) independence: the read variable decides the reads, with the walk variable set to something else ──
stalled 60 "$BIN" --pr-context NUMSTAT_SLEEP=90 RIPWIRE_GIT_READ_SECONDS=5 RIPWIRE_GIT_WALK_SECONDS=3
check "(C) read budget 5 s beside walk budget 3 s: the READ budget is the one that cut (rc=$rc ${secs}s)" \
      '[ "$rc" = 0 ] && [ "$secs" -lt 40 ] && grep -q "did not finish within the 5 s git budget" "$TMP/err"'

# ── (D) 0 is "no limit" here too: opt-in, and really honoured ──
# 25 s of stall against a default of 20: were the 0 not read, this run would carry a cut instead.
stalled 70 "$BIN" --pr-context NUMSTAT_SLEEP=25 RIPWIRE_GIT_READ_SECONDS=0
check "(D) read budget 0 means no limit: a 25 s stall is NOT cut (rc=$rc ${secs}s)" \
      '[ "$rc" = 0 ] && [ "$secs" -ge 24 ] && [ "$( cuts )" = 0 ]'
check "(D2) ... and numstat's own rows are what gets served, not the tree-level fallback" \
      'grep -q "<pr-context [^>]*files=\"[1-9]" "$TMP/out" && ! grep -q "listed from --name-only" "$TMP/err"'

# ── (E) a malformed value keeps the DEFAULT, never "no limit" ──
for bad in -1 +0 ' -0'; do
  stalled 75 "$BIN" --pr-context NUMSTAT_SLEEP=90 "RIPWIRE_GIT_READ_SECONDS=$bad"
  check "(E) read budget \"$bad\" keeps the 20 s default rather than becoming no limit (rc=$rc ${secs}s)" \
        '[ "$rc" = 0 ] && [ "$secs" -lt 60 ] && grep -q "within the 20 s git budget" "$TMP/err"'
done

# ── (F) the source structure: one deadline each, and neither reaches the other's reader ──
GITMINE="$ROOT/src/gitmine.h"; PRCTX="$ROOT/src/prcontext.h"
check "(F1) src/gitmine.h names gitWalkDeadline() twice — declared, and used by the walk" \
      '[ "$( grep -c "gitWalkDeadline()" "$GITMINE" )" = 2 ]'
check "(F2) ... and names gitReadDeadline() once, as a declaration it does not itself use" \
      '[ "$( grep -c "gitReadDeadline()" "$GITMINE" )" = 1 ]'
check "(F3) forEachGitLogRecord's reader is still the WALK's deadline (beside its silence limit, WALK-CLOCK-SILENCE)" \
      'grep -q "PipeFieldReader( pipe, &gGitWalksAbandoned, { .deadline = gitWalkDeadline(), .silence = " "$GITMINE"'
check "(F4) src/prcontext.h uses the READ deadline twice and the walk's not at all" \
      '[ "$( grep -c "gitReadDeadline()" "$PRCTX" )" = 2 ] && ! grep -q "gitWalkDeadline()" "$PRCTX"'
CLONECO="$ROOT/src/clonecochange.h"
PRIOR="$ROOT/src/forworktreeprior.h"
check "(F5) no other file in src/ reaches either deadline" \
      '[ "$( grep -rl -e "gitWalkDeadline()" -e "gitReadDeadline()" "$ROOT/src" | LC_ALL=C sort | tr "\n" " " )" = "$CLONECO $PRIOR $GITMINE $PRCTX " ]'
check "(F8) the prior shares one read deadline across Git commands and patch batches, never a walk deadline" \
      '[ "$( grep -Eo "(deadline = )?git(Read|Walk)Deadline\(\)" "$PRIOR" )" = "deadline = gitReadDeadline()" ] &&
       grep -q "gitCommandLinesBy( .*deadline )" "$PRIOR" && grep -q "forEachGitLineBy( cmd, deadline," "$PRIOR"'
check "(F7) src/clonecochange.h starts the WALK's deadline once, for its history walk, and never the read's" \
      '[ "$( grep -v "^ *//" "$CLONECO" | grep -c "gitWalkDeadline()" )" = 1 ] && ! grep -q "gitReadDeadline()" "$CLONECO"'
check "(F6) the read budget has its own constant at 20 s; the walk's total clock is now its 90 s backstop (WALK-CLOCK-SILENCE)" \
      'grep -q "kGitReadMaxSeconds = 20;" "$GITMINE" && grep -Eq "kGitWalkMaxSeconds +=  *90;" "$GITMINE"'

# ── (R) red-first, on a named pre-fix binary ──
if [ -n "${RIPWIRE_BASE_BIN:-}" ]; then
  stalled 40 "$RIPWIRE_BASE_BIN" --pr-context NUMSTAT_SLEEP=90 RIPWIRE_GIT_WALK_SECONDS=0
  check "(R) the pre-fix binary outlived its own timeout under walk budget 0 (rc=$rc ${secs}s)" \
        '[ "$rc" != 0 ] && [ "$secs" -ge 39 ] && [ "$( cuts )" = 0 ]'
fi

echo "gitreaddeadlinecheck: $pass ok, $fail failed"
[ "$fail" = 0 ]
