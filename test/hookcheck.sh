#!/usr/bin/env bash
# hookcheck.sh — gate for hooks/ripwire-nudge.sh (Phase B5.2, the
# opt-in PreToolUse "nudge raw grep toward ripwire" hook, extended by Phase B9 to `git diff`/`git log`/
# `git show --stat`) and its installer, skills/install.sh --hook.
#
# The hook is ADVISORY-ONLY by design (see the script's own header): it must never block/deny/rewrite a
# tool call, must only speak once per session per pattern, must stay silent off its target tools (Grep;
# a Bash command that's a recursive grep/rg; `git diff`/`git log`/`git show --stat`; and NOT `git
# status`/add/commit/push/pull/checkout/branch), and must degrade to silence — not a crash — the moment
# its preconditions (git repo, ripwire on PATH) aren't met. This gate feeds it synthetic PreToolUse JSON
# on stdin and asserts each of those properties, plus the installer's idempotency.
#
# Section (15) reaches past ripwire-nudge.sh: it sweeps EVERY hook under hooks/ and asserts none of them answers a
# permission decision (a PreToolUse "allow" skips the user's permission prompt), in any mode or meter arm. The one
# exception is the Codex legend-seen adapter's allow beside a rewritten simple ripwire command; legendseenportcheck.sh
# gates that path and its unsafe-command refusals, which this sweep's payloads do not reach.
#
# Usage:  test/hookcheck.sh
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success. Never touches the
# real ~/.claude, and — since 2026-08-12, enforced by section (13) rather than asserted here — never
# the real ~/.ripwire/substitution.jsonl either. See FIXTURE ISOLATION below before adding an arm.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
HOOK="$ROOT/hooks/ripwire-nudge.sh"
INSTALL="$ROOT/skills/install.sh"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -f "$HOOK" ] || { echo "no $HOOK"; exit 2; }
[ -x "$HOOK" ] || { echo "$HOOK is not executable"; exit 2; }
[ -f "$INSTALL" ] || { echo "no $INSTALL"; exit 2; }

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# FIXTURE ISOLATION (2026-08-12) — READ THIS BEFORE ADDING AN ARM.
#
# The hook's second job is the substitution meter: it appends one JSONL row per observed tool call to
# ~/.ripwire/substitution.jsonl. This gate feeds it invented payloads by the dozen, and every one of
# those rows is indistinguishable at analysis time from a row a real agent produced. Until 2026-08-12
# the arms below ran with the ambient environment, so the meter resolved the REAL $HOME and one run
# of this gate appended 30 synthetic rows across 24 fixture "sessions" to the operator's live log —
# while printing ALL PASS. The instrument was measuring its own test fixtures.
#
# The contract is now: A GATE RUN CAN NEVER TOUCH THE DEFAULT LOG. Two independent layers, because a
# single layer is a thing a future arm can forget:
#
#   L1  this block exports a sandbox destination ONCE. Every invocation below inherits it through
#       `env`, including one written later by someone who never read this comment. An arm that wants
#       its own file still passes RIPWIRE_METER_LOG explicitly; that simply overrides the sandbox
#       with another sandbox.
#   L2  RIPWIRE_METER_FIXTURE tells the hook a harness is driving it. If an arm actively strips L1
#       (`env -u`), the hook refuses to fall back to $HOME and writes nothing — see §FIXTURE in
#       hooks/ripwire-nudge.sh.
#
# Section (13) asserts that both layers held. Exactly two arms there run without L2, deliberately, to
# keep the production HOME-fallback path gated; both sandbox $HOME, and arm I2 is what catches it if
# either one ever stops.
# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# Captured BEFORE the exports below, so it names the operator's real log and not the sandbox.
REAL_METER_LOG="${RIPWIRE_METER_LOG:-${RIPWIRE_HOME:-$HOME/.ripwire}/substitution.jsonl}"
REAL_METER_BYTES=0
[ -f "$REAL_METER_LOG" ] && REAL_METER_BYTES="$( wc -c <"$REAL_METER_LOG" 2>/dev/null | tr -d ' ' )"
GATEHOME="$TMP/gatehome"; mkdir -p "$GATEHOME"
export RIPWIRE_HOME="$GATEHOME"                          # meter.conf comes from here too, i.e. nowhere
export RIPWIRE_METER_LOG="$GATEHOME/substitution.jsonl"  # the sandbox every unnamed arm lands in
export RIPWIRE_METER_FIXTURE=1                           # L2: refuse a $HOME fallback if L1 is stripped
GATE_SINK="$RIPWIRE_METER_LOG"

# ---- shared fixtures: a real (but tiny) git repo, and a stub `ripwire` binary on a scratch PATH ----
REPO="$TMP/repo"; mkdir -p "$REPO"
git -C "$REPO" init -q
git -C "$REPO" config user.email "dev@x.com"
git -C "$REPO" config user.name  "Dev"

NONREPO="$TMP/nonrepo"; mkdir -p "$NONREPO"   # a plain dir, deliberately NOT a git repo

BIN="$TMP/bin"; mkdir -p "$BIN"
printf '#!/bin/sh\necho ripwire-stub\n' >"$BIN/ripwire"; chmod +x "$BIN/ripwire"
WITH_RIPWIRE="$BIN:$PATH"
NO_RIPWIRE="/usr/bin:/bin"   # a PATH with no ripwire on it

run_hook()
{
    # run_hook JSON PATHVAL TMPDIRVAL  -> prints stdout, sets $RC
    printf '%s' "$1" | PATH="$2" TMPDIR="$3" bash "$HOOK"
}

is_valid_json()
{
    if command -v jq >/dev/null 2>&1; then jq -e . >/dev/null 2>&1; else python3 -c 'import json,sys; json.load(sys.stdin)' >/dev/null 2>&1; fi
}

# ---- meter-row readers. Defined HERE, above section (1), rather than inside section (11) where they
#      were born: since the §RETIRED change the hook says nothing on the PreToolUse path, so the ROW is
#      what every arm from (1) onward has to read to assert anything at all.
meterrows()   { [ -f "$1" ] && grep -c . "$1" 2>/dev/null || echo 0; }
meterrowget() {
    # meterrowget FILE ROWINDEX KEY   (1-based; also validates that every row parses as JSON)
    python3 - "$1" "$2" "$3" <<'PY' 2>/dev/null
import json, sys
path, idx, key = sys.argv[1], int(sys.argv[2]), sys.argv[3]
rows = [json.loads(l) for l in open(path) if l.strip()]
print("" if len(rows) < idx else rows[idx - 1].get(key, "<missing>"))
PY
}

echo "hookcheck: HOOK=$HOOK"

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# §RETIRED (2026-09-02) — WHAT SECTIONS (1)-(7), (12) AND (12c) NOW ASSERT.
#
# The randomized A/B registered in docs/EVALS.md §4 measured BOTH nudge tiers inert, and the hook
# applied the consequence: the PreToolUse path emits NOTHING, on every tool call, in both arms. The
# arms below used to assert the text of a tip; they now assert the two things that replaced it —
# stdout is EMPTY, and the METER ROW still records which call the retired advice would have landed on
# (`nudge=retired` for the base tier, `nudge=retired-sweep` for the escalation, `dedup` inside the
# cooldown). That second half is the load-bearing one: an eligibility rule that stops being gated the
# moment its delivery is removed will drift, and the drift is invisible because nothing speaks.
#
# The SessionStart primer is untouched and still gated by section (3i) and arms A3/A4 — it is the one
# thing this hook still says, and the one behaviour the arm still separates.
# ═══════════════════════════════════════════════════════════════════════════════════════════════════

# ── (1) Grep case: counted, ELIGIBLE, and silent ──────────────────────────────────────────────────
# Pattern is an OR-chain (P4.2, 2026-08-29): the §CEDE gate still decides base-tier ELIGIBILITY, so a
# short single literal would log nudge=none and this arm would pass for the wrong reason.
T1="$TMP/t1"; mkdir -p "$T1"
L1="$TMP/t1.jsonl"
GREP_JSON='{"session_id":"grepcase","cwd":"'"$REPO"'","tool_name":"Grep","tool_input":{"pattern":"foo|bar","path":"."}}'
OUT1="$( printf '%s' "$GREP_JSON" | env RIPWIRE_METER_LOG="$L1" PATH="$WITH_RIPWIRE" TMPDIR="$T1" bash "$HOOK" )"; RC1=$?
echo "-- Grep case output --"; echo "[$OUT1]"; echo "(exit=$RC1)"

if [ "$RC1" -eq 0 ]; then ok "Grep case: exit 0"; else no "Grep case: exit was $RC1"; fi
[ -z "$OUT1" ] && ok "Grep case: SILENT — the retired base tier says nothing" \
    || no "Grep case: the retired base tier emitted ${#OUT1} byte(s): [$OUT1]"
[ "$( meterrowget "$L1" 1 nudge )" = "retired" ] && [ "$( meterrowget "$L1" 1 nudged )" = "0" ] \
    && ok "Grep case: the delivery moment is still RECORDED (nudged=0 nudge=retired)" \
    || no "Grep case: row = nudged=[$( meterrowget "$L1" 1 nudged )] nudge=[$( meterrowget "$L1" 1 nudge )]"

# ── (2) Grep case, second invocation same session: inside the cooldown ────────────────────────────
OUT1B="$( printf '%s' "$GREP_JSON" | env RIPWIRE_METER_LOG="$L1" PATH="$WITH_RIPWIRE" TMPDIR="$T1" bash "$HOOK" )"; RC1B=$?
echo "-- Grep case, 2nd invocation (dedup) --"; echo "[$OUT1B]"; echo "(exit=$RC1B)"
if [ "$RC1B" -eq 0 ]; then ok "Grep dedup: exit 0"; else no "Grep dedup: exit was $RC1B"; fi
if [ -z "$OUT1B" ]; then ok "Grep dedup: silent on 2nd call"; else no "Grep dedup: 2nd call was not silent: $OUT1B"; fi
[ "$( meterrowget "$L1" 2 nudge )" = "dedup" ] \
    && ok "Grep dedup: the cooldown is still recorded on the row (nudge=dedup)" \
    || no "Grep dedup: row 2 nudge=[$( meterrowget "$L1" 2 nudge )], expected dedup"

# ── (3) Bash-grep case (recursive): fires, names --grep or --for ───────────────────────────────────
# OR-chain pattern (P4.2) — see the note at case (1).
T3="$TMP/t3"; mkdir -p "$T3"
BASHGREP_JSON='{"session_id":"bashcase","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"grep -rn '\''needle|other'\'' ."}}'
L3="$TMP/t3.jsonl"
OUT3="$( printf '%s' "$BASHGREP_JSON" | env RIPWIRE_METER_LOG="$L3" PATH="$WITH_RIPWIRE" TMPDIR="$T3" bash "$HOOK" )"; RC3=$?
echo "-- Bash-grep case output --"; echo "[$OUT3]"; echo "(exit=$RC3)"

if [ "$RC3" -eq 0 ]; then ok "Bash-grep case: exit 0"; else no "Bash-grep case: exit was $RC3"; fi
if [ -z "$OUT3" ]; then ok "Bash-grep case: silent"; else no "Bash-grep case: emitted [$OUT3]"; fi
[ "$( meterrowget "$L3" 1 class )" = "grep" ] && [ "$( meterrowget "$L3" 1 nudge )" = "retired" ] \
    && ok "Bash-grep case: counted as grep, delivery moment recorded (nudge=retired)" \
    || no "Bash-grep case: row = class=[$( meterrowget "$L3" 1 class )] nudge=[$( meterrowget "$L3" 1 nudge )]"

# ripgrep spelling also counts (OR-chain pattern, P4.2 — see the note at case (1))
T3B="$TMP/t3b"; mkdir -p "$T3B"; L3B="$TMP/t3b.jsonl"
RG_JSON='{"session_id":"rgcase","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"rg '\''needle|other'\'' ."}}'
OUT3B="$( printf '%s' "$RG_JSON" | env RIPWIRE_METER_LOG="$L3B" PATH="$WITH_RIPWIRE" TMPDIR="$T3B" bash "$HOOK" )"; RC3B=$?
[ "$RC3B" -eq 0 ] && [ -z "$OUT3B" ] && [ "$( meterrowget "$L3B" 1 nudge )" = "retired" ] \
    && ok "Bash rg case: eligible, recorded, silent (exit 0)" \
    || no "Bash rg case: exit=$RC3B out=[$OUT3B] nudge=[$( meterrowget "$L3B" 1 nudge )]"

# ── (3c)-(3e) the git-history categories: still classified, still eligible, silent ─────────────────
# One loop rather than three near-identical blocks: with no text to inspect, what each of these arms
# now asserts is the same three facts, and the class is the only thing that differs.
G3BAD=""
i=0
for pair in "gitdiffcase|git diff HEAD|git-diff" \
            "gitdiffstatcase|git diff --stat -- src/foo.cpp|git-diff" \
            "gitlogcase|git log --oneline -5|git-log" \
            "gitshowcase|git show abc123 --stat|git-show-stat"; do
    sid="${pair%%|*}"; rest="${pair#*|}"; c="${rest%|*}"; want="${rest#*|}"; i=$(( i + 1 ))
    TG="$TMP/t3g_$i"; mkdir -p "$TG"; LG="$TMP/t3g_$i.jsonl"
    J='{"session_id":"'"$sid"'","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"'"$c"'"}}'
    O="$( printf '%s' "$J" | env RIPWIRE_METER_LOG="$LG" PATH="$WITH_RIPWIRE" TMPDIR="$TG" bash "$HOOK" )"; R=$?
    gc="$( meterrowget "$LG" 1 class )"; gn="$( meterrowget "$LG" 1 nudge )"
    [ "$R" -eq 0 ] && [ -z "$O" ] && [ "$gc" = "$want" ] && [ "$gn" = "retired" ] \
        || G3BAD="$G3BAD [$c -> exit=$R out=${O:+set} class=$gc nudge=$gn, want $want/retired]"
done
[ -z "$G3BAD" ] \
    && ok "git diff/log/show --stat: classified, delivery moment recorded, all silent" \
    || no "git-history cases:$G3BAD"

# dedup: a second git-diff call in the SAME session records the cooldown
T3C="$TMP/t3c"; mkdir -p "$T3C"; L3C="$TMP/t3c.jsonl"
GITDIFF_JSON='{"session_id":"gitdiffdedup","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"git diff HEAD"}}'
printf '%s' "$GITDIFF_JSON" | env RIPWIRE_METER_LOG="$L3C" PATH="$WITH_RIPWIRE" TMPDIR="$T3C" bash "$HOOK" >/dev/null 2>&1
OUT3C_DEDUP="$( printf '%s' "$GITDIFF_JSON" | env RIPWIRE_METER_LOG="$L3C" PATH="$WITH_RIPWIRE" TMPDIR="$T3C" bash "$HOOK" )"; RC3C_DEDUP=$?
[ "$RC3C_DEDUP" -eq 0 ] && [ -z "$OUT3C_DEDUP" ] && [ "$( meterrowget "$L3C" 2 nudge )" = "dedup" ] \
    && ok "git diff dedup: the 2nd call records nudge=dedup" \
    || no "git diff dedup: exit=$RC3C_DEDUP out=[$OUT3C_DEDUP] nudge=[$( meterrowget "$L3C" 2 nudge )]"

# ── (3f) Read case (2026-08-10 audit): fires, names --expand, allow-never-deny ─────────────────────
# The read nudge is the load-bearing one: whole-file reads are the largest token sink in an agent loop
# and the only default a skill description cannot intercept.
T3F="$TMP/t3f"; mkdir -p "$T3F"; L3F="$TMP/t3f.jsonl"
READ_JSON='{"session_id":"readcase","cwd":"'"$REPO"'","tool_name":"Read","tool_input":{"file_path":"src/foo.cpp"}}'
OUT3F="$( printf '%s' "$READ_JSON" | env RIPWIRE_METER_LOG="$L3F" PATH="$WITH_RIPWIRE" TMPDIR="$T3F" bash "$HOOK" )"; RC3F=$?
echo "-- Read case output --"; echo "[$OUT3F]"; echo "(exit=$RC3F)"
if [ "$RC3F" -eq 0 ]; then ok "Read case: exit 0"; else no "Read case: exit was $RC3F"; fi
if [ -z "$OUT3F" ]; then ok "Read case: silent"; else no "Read case: emitted [$OUT3F]"; fi
[ "$( meterrowget "$L3F" 1 class )" = "read" ] && [ "$( meterrowget "$L3F" 1 nudge )" = "retired" ] \
    && ok "Read case: counted as read, delivery moment recorded (nudge=retired)" \
    || no "Read case: row = class=[$( meterrowget "$L3F" 1 class )] nudge=[$( meterrowget "$L3F" 1 nudge )]"

# dedup within the read category
OUT3F2="$( printf '%s' "$READ_JSON" | env RIPWIRE_METER_LOG="$L3F" PATH="$WITH_RIPWIRE" TMPDIR="$T3F" bash "$HOOK" )"; RC3F2=$?
[ "$RC3F2" -eq 0 ] && [ -z "$OUT3F2" ] && [ "$( meterrowget "$L3F" 2 nudge )" = "dedup" ] \
    && ok "Read dedup: 2nd call records nudge=dedup" \
    || no "Read dedup: exit=$RC3F2 out=[$OUT3F2] nudge=[$( meterrowget "$L3F" 2 nudge )]"

# A Grep in the SAME session reaches its OWN first-sighting slot: read and grep are different habits
# with independent cooldown clocks, and with nothing on stdout the row is the only place that shows.
# OR-chain pattern (P4.2, 2026-08-29) — see the note at case (1).
GREP_SAME='{"session_id":"readcase","cwd":"'"$REPO"'","tool_name":"Grep","tool_input":{"pattern":"x|y"}}'
OUT3F3="$( printf '%s' "$GREP_SAME" | env RIPWIRE_METER_LOG="$L3F" PATH="$WITH_RIPWIRE" TMPDIR="$T3F" bash "$HOOK" )"; RC3F3=$?
[ "$RC3F3" -eq 0 ] && [ -z "$OUT3F3" ] && [ "$( meterrowget "$L3F" 3 nudge )" = "retired" ] \
    && ok "Read and Grep keep INDEPENDENT cooldown clocks (grep row 3 is a fresh first sighting)" \
    || no "Read/Grep share a cooldown clock: row 3 nudge=[$( meterrowget "$L3F" 3 nudge )], expected retired"

# ── (3g) Glob case: classified, eligible, silent ───────────────────────────────────────────────────
T3G="$TMP/t3gl"; mkdir -p "$T3G"; L3G="$TMP/t3gl.jsonl"
GLOB_JSON='{"session_id":"globcase","cwd":"'"$REPO"'","tool_name":"Glob","tool_input":{"pattern":"**/*.cpp"}}'
OUT3G="$( printf '%s' "$GLOB_JSON" | env RIPWIRE_METER_LOG="$L3G" PATH="$WITH_RIPWIRE" TMPDIR="$T3G" bash "$HOOK" )"; RC3G=$?
echo "-- Glob case output --"; echo "[$OUT3G]"; echo "(exit=$RC3G)"
[ "$RC3G" -eq 0 ] && [ -z "$OUT3G" ] && [ "$( meterrowget "$L3G" 1 class )" = "glob" ] \
    && [ "$( meterrowget "$L3G" 1 nudge )" = "retired" ] \
    && ok "Glob case: counted as glob, delivery moment recorded, silent" \
    || no "Glob case: exit=$RC3G out=[$OUT3G] class=[$( meterrowget "$L3G" 1 class )] nudge=[$( meterrowget "$L3G" 1 nudge )]"

# ── (3h) Read/Glob degrade to silence off their preconditions, same as every other category ────────
T3H="$TMP/t3h"; mkdir -p "$T3H"
READ_NONGIT='{"session_id":"readnongit","cwd":"'"$NONREPO"'","tool_name":"Read","tool_input":{"file_path":"x"}}'
OUT3H="$( run_hook "$READ_NONGIT" "$WITH_RIPWIRE" "$T3H" )"; RC3H=$?
[ "$RC3H" -eq 0 ] && [ -z "$OUT3H" ] && ok "Read in non-git dir: silent" \
    || no "Read in non-git dir: exit=$RC3H out=[$OUT3H]"
T3H2="$TMP/t3h2"; mkdir -p "$T3H2"
OUT3H2="$( run_hook "$READ_JSON" "$NO_RIPWIRE" "$T3H2" )"; RC3H2=$?
[ "$RC3H2" -eq 0 ] && [ -z "$OUT3H2" ] && ok "Read with ripwire off PATH: silent" \
    || no "Read with ripwire off PATH: exit=$RC3H2 out=[$OUT3H2]"

# ── (3i) SessionStart mode: emits the wrap blurb as additionalContext, once ────────────────────────
# The blurb is EXTRACTED from `ripwire wrap claude`, so this also pins that the two cannot drift. Needs
# the REAL binary (the stub cannot emit a wrap recipe), so it is skipped when one isn't available.
REALBIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${REALBIN#/}" = "$REALBIN" ] && REALBIN="$ROOT/$REALBIN"
if [ -x "$REALBIN" ]; then
    RBIN="$TMP/realbin"; mkdir -p "$RBIN"; ln -sf "$REALBIN" "$RBIN/ripwire"
    # The primer stays silent when a CLAUDE.md Claude Code loads already holds the block (3i6); the user-level one is
    # ${CLAUDE_CONFIG_DIR:-~/.claude}/CLAUDE.md, and these arms keep the operator's HOME. A sandbox for the arms of this block only
    # (unset after it: install.sh honours CLAUDE_CONFIG_DIR too), so an operator's own pasted block cannot silence one.
    export CLAUDE_CONFIG_DIR="$TMP/claudeconfig"; mkdir -p "$CLAUDE_CONFIG_DIR"
    # the same for Codex's global level ${CODEX_HOME:-~/.codex} (AGENTS.md, config.toml), which the Codex primer reads (3i7)
    export CODEX_HOME="$TMP/codexhome"; mkdir -p "$CODEX_HOME"
    WITH_REAL="$RBIN:$PATH"
    T3I="$TMP/t3i"; mkdir -p "$T3I"
    SS_JSON='{"session_id":"sscase","cwd":"'"$REPO"'","source":"startup"}'
    OUT3I="$( printf '%s' "$SS_JSON" | PATH="$WITH_REAL" TMPDIR="$T3I" bash "$HOOK" --session-start )"; RC3I=$?
    echo "-- SessionStart case (first 3 lines) --"; printf '%s' "$OUT3I" | head -c 300; echo; echo "(exit=$RC3I)"
    if [ "$RC3I" -eq 0 ]; then ok "SessionStart: exit 0"; else no "SessionStart: exit was $RC3I"; fi
    printf '%s' "$OUT3I" | is_valid_json && ok "SessionStart: valid JSON on stdout" \
        || no "SessionStart: stdout is not valid JSON"
    printf '%s' "$OUT3I" | grep -q '"hookEventName"[[:space:]]*:[[:space:]]*"SessionStart"' \
        && ok "SessionStart: hookEventName is SessionStart" || no "SessionStart: wrong/missing hookEventName"
    printf '%s' "$OUT3I" | grep -qi 'deny\|"permissionDecision"' \
        && no "SessionStart: must not carry a permission decision" || ok "SessionStart: no permission decision"
    # the injected text is the wrap blurb: it must carry the prohibition block, which is the whole point (the phrase is one both
    # the slim default and the RIPWIRE_PREFIX_FULL text carry; the prefix diet dropped "Do NOT open a file you have not located first")
    printf '%s' "$OUT3I" | grep -q 'Do NOT read a whole file to understand one symbol' \
        && ok "SessionStart: injects the wrap blurb's prohibition block" \
        || no "SessionStart: injected text is missing the prohibitions (drifted from src/wrap.h?)"
    OUT3I2="$( printf '%s' "$SS_JSON" | PATH="$WITH_REAL" TMPDIR="$T3I" bash "$HOOK" --session-start )"; RC3I2=$?
    [ "$RC3I2" -eq 0 ] && [ -z "$OUT3I2" ] && ok "SessionStart dedup: silent on 2nd call" \
        || no "SessionStart dedup: 2nd call was not silent"
    # ── (3i1) claude-edit-route F1: the primer is built for the agent the hook RUNS for. ripwire-codex-nudge.sh
    # reuses this hook with RIPWIRE_METER_AGENT=codex; the primer must then be `wrap codex`'s blurb (keeps
    # --replace-symbol-body, no ranged-Read route), and Claude's must be `wrap claude`'s (the reverse).
    # RED when the hook hardcodes `wrap claude`: the codex arm would carry Claude's offset/limit text.
    # The arm is pinned to treatment (as A4 does): the default auto split could put a session id in control, silent.
    T3IC="$TMP/t3ic"; mkdir -p "$T3IC"; T3IX="$TMP/t3ix"; mkdir -p "$T3IX"
    # CR 5712563408 (hookcheck.sh:281): the Codex wrapper's output adapter is jq; without jq it exits 0 silent, so the shared hook is
    # driven directly under RIPWIRE_METER_AGENT=codex there (the agent selection is the shared hook's)
    CODEX_ENTRY="$ROOT/hooks/ripwire-codex-nudge.sh"; command -v jq >/dev/null 2>&1 || CODEX_ENTRY="$HOOK"
    OUT3IC="$( printf '%s' '{"session_id":"sscodex","cwd":"'"$REPO"'","source":"startup"}' \
        | env RIPWIRE_METER_AGENT=codex RIPWIRE_METER_ARM=treatment PATH="$WITH_REAL" TMPDIR="$T3IC" bash "$CODEX_ENTRY" --session-start )"
    OUT3IX="$( printf '%s' '{"session_id":"ssclaude","cwd":"'"$REPO"'","source":"startup"}' \
        | env RIPWIRE_METER_AGENT=claude RIPWIRE_METER_ARM=treatment PATH="$WITH_REAL" TMPDIR="$T3IX" bash "$HOOK" --session-start )"
    if printf '%s' "$OUT3IC" | grep -Fq -e '--replace-symbol-body' && ! printf '%s' "$OUT3IC" | grep -Fq 'offset/limit'; then
        ok "SessionStart F1: the Codex primer keeps --replace-symbol-body and carries no ranged-Read route"
    else no "SessionStart F1: the Codex primer is not wrap codex's blurb (replace-body=$( printf '%s' "$OUT3IC" | grep -Fc -e '--replace-symbol-body' ) ranged-read=$( printf '%s' "$OUT3IC" | grep -Fc 'offset/limit' ))"; fi
    if printf '%s' "$OUT3IX" | grep -Fq 'offset/limit' && ! printf '%s' "$OUT3IX" | grep -Fq -e '--replace-symbol-body'; then
        ok "SessionStart F1: the Claude primer carries the ranged-Read route and no --replace-symbol-body"
    else no "SessionStart F1: the Claude primer is not wrap claude's blurb (len=${#OUT3IX})"; fi
    T3I3="$TMP/t3i3"; mkdir -p "$T3I3"
    SS_NONGIT='{"session_id":"ssnongit","cwd":"'"$NONREPO"'","source":"startup"}'
    OUT3I3="$( printf '%s' "$SS_NONGIT" | PATH="$WITH_REAL" TMPDIR="$T3I3" bash "$HOOK" --session-start )"; RC3I3=$?
    [ "$RC3I3" -eq 0 ] && [ -z "$OUT3I3" ] && ok "SessionStart in non-git dir: silent" \
        || no "SessionStart in non-git dir: exit=$RC3I3 out=[$OUT3I3]"
    # ── (3i2) routehookcheck O11's shape (1cd00d4d), applied to THIS hook: `git rev-parse
    # --is-inside-work-tree` prints `false` WITH exit status 0 in a bare repository and inside a work
    # tree's own .git directory. The route hooks were fixed to read the ANSWER, not only the exit
    # status; the session-start primer at hooks/ripwire-nudge.sh:~1163 still read only the status, so a
    # session started there still ran `ripwire wrap claude` and could emit the primer. RED on the
    # status-only guard: both cwds below would print the wrap blurb (or at least fail to stay silent).
    T3I4B="$TMP/t3i4bare"; mkdir -p "$T3I4B"
    SS_BARE_GIT="$TMP/t3i4bare.git"; git init -q --bare "$SS_BARE_GIT"
    SS_BARE_JSON='{"session_id":"ssbare","cwd":"'"$SS_BARE_GIT"'","source":"startup"}'
    OUT3I4="$( printf '%s' "$SS_BARE_JSON" | PATH="$WITH_REAL" TMPDIR="$T3I4B" bash "$HOOK" --session-start )"; RC3I4=$?
    [ "$RC3I4" -eq 0 ] && [ -z "$OUT3I4" ] && ok "SessionStart in a bare repository: silent (rev-parse prints false there)" \
        || no "SessionStart in a bare repository: exit=$RC3I4 out=[$OUT3I4]"
    T3I4D="$TMP/t3i4dotgit"; mkdir -p "$T3I4D"
    SS_DOTGIT_JSON='{"session_id":"ssdotgit","cwd":"'"$REPO/.git"'","source":"startup"}'
    OUT3I4D="$( printf '%s' "$SS_DOTGIT_JSON" | PATH="$WITH_REAL" TMPDIR="$T3I4D" bash "$HOOK" --session-start )"; RC3I4D=$?
    [ "$RC3I4D" -eq 0 ] && [ -z "$OUT3I4D" ] && ok "SessionStart in a work tree's own .git dir: silent (rev-parse prints false there)" \
        || no "SessionStart in a work tree's own .git dir: exit=$RC3I4D out=[$OUT3I4D]"
    # ── (3i3) train20-cr C3: routehookcheck O11's inherited-GIT_DIR shape, applied to THIS hook. With GIT_DIR
    # exported (alone, or with GIT_WORK_TREE naming an ancestor of cwd), `git -C "$dir" rev-parse
    # --is-inside-work-tree` answers for THAT repository and prints `true` in a non-git cwd, so the primer
    # fired there. RED on the hook without the reset the two route hooks already had.
    for ss_case in "GIT_DIR" "GIT_DIR and an ancestor GIT_WORK_TREE"; do
        ss_env=( "GIT_DIR=$REPO/.git" )
        [ "$ss_case" = "GIT_DIR" ] || ss_env+=( "GIT_WORK_TREE=$TMP" )
        T3I5="$TMP/t3i5.${#ss_env[@]}"; mkdir -p "$T3I5"
        SS_ENV_JSON='{"session_id":"ssgitenv'"${#ss_env[@]}"'","cwd":"'"$NONREPO"'","source":"startup"}'
        OUT3I5="$( printf '%s' "$SS_ENV_JSON" | env PATH="$WITH_REAL" TMPDIR="$T3I5" "${ss_env[@]}" bash "$HOOK" --session-start )"; RC3I5=$?
        [ "$RC3I5" -eq 0 ] && [ -z "$OUT3I5" ] && ok "SessionStart in a non-git dir with an inherited $ss_case: silent" \
            || no "SessionStart in a non-git dir with an inherited $ss_case: exit=$RC3I5 out=[$( printf '%s' "$OUT3I5" | head -c 160 )]"
    done
    # positive control: a real work tree cwd still gets the primer (proves the stub/binary reaches this far)
    T3I4P="$TMP/t3i4pos"; mkdir -p "$T3I4P"
    SS_POS_JSON='{"session_id":"sspos","cwd":"'"$REPO"'","source":"startup"}'
    OUT3I4P="$( printf '%s' "$SS_POS_JSON" | PATH="$WITH_REAL" TMPDIR="$T3I4P" bash "$HOOK" --session-start )"; RC3I4P=$?
    [ "$RC3I4P" -eq 0 ] && printf '%s' "$OUT3I4P" | grep -q 'Do NOT read a whole file to understand one symbol' \
        && ok "SessionStart positive control: a real work tree still gets the primer" \
        || no "SessionStart positive control: exit=$RC3I4P out=[$( printf '%s' "$OUT3I4P" | head -c 160 )] — the bare/.git arms above prove nothing"
    # ── (3i6) HOOK-DEDUP (2026-11-24): with the block pasted into CLAUDE.md AND the hook installed, the primer sent the same
    # ~3.9 KB a second time, re-read on every request. It now stays silent when a CLAUDE.md that Claude Code loads holds the
    # block word for word. Three cases, all from a subdirectory of a work tree:
    #   PRESENT (each file Claude Code loads at start; CRLF too)  -> no output;
    #   ABSENT                                                    -> byte-identical to the wrap block as SessionStart JSON (unchanged);
    #   PRESENT BUT STALE OR EDITED (CHOSEN, pinned here)        -> the CURRENT block is sent, byte-identical to ABSENT: an old or
    #     edited block is not this version's guidance, and the match is the exact text, never a heading grep.
    #   NOT DELIVERED (CodeRabbit #744 round 1)                   -> byte-identical to ABSENT: the block only inside an HTML comment
    #     (Claude Code strips those), or any settings file naming claudeMdExcludes (the hook keeps the primer, conservatively).
    #   INSTRUCTION MODE (CodeRabbit #744 round 2)                -> byte-identical to ABSENT: pluginConfigs[...].options.instructionFiles
    #     `managed-only` drops the project, local and user CLAUDE.md files, so a block there is never delivered; any value but the
    #     default keeps the primer (conservative), and the default written out explicitly still dedups (control).
    #   OVER THE SIZE LIMIT (CodeRabbit #744 round 3)             -> byte-identical to ABSENT: Claude Code skips a CLAUDE.md over 4 MiB
    #     and loads none of it (code.claude.com/docs/en/memory); a file of exactly 4 MiB still dedups (control).
    # Codex's primer is not deduped against CLAUDE.md (Codex reads AGENTS.md). Every arm counts what it planted and FAILS on zero.
    # RED on the hook without claudeMdHoldsBlurb: every PRESENT arm prints the block.
    SSD_BLURB="$( PATH="$WITH_REAL" ripwire wrap claude 2>/dev/null | sed -n '/^# --- paste into/,/^# --- end paste ---$/p' | sed '1d;$d' )"
    SSD_CODEX="$( PATH="$WITH_REAL" ripwire wrap codex 2>/dev/null | sed -n '/^# --- paste into/,/^# --- end paste ---$/p' | sed '1d;$d' )"
    SSD_LINES="$( printf '%s\n' "$SSD_BLURB" | grep -c . )"
    SSDREPO="$TMP/ssdrepo"; SSDCWD="$SSDREPO/sub"; mkdir -p "$SSDCWD/.claude"; git -C "$SSDREPO" init -q
    ssd_run() # SESSION [env args: -u NAME / VAR=value...] -> the primer's stdout for cwd $SSDCWD, treatment arm
    {
        local s="$1"; shift; mkdir -p "$TMP/ssd.$s"
        printf '%s' '{"session_id":"ssd'"$s"'","cwd":"'"$SSDCWD"'","source":"startup"}' \
            | env "$@" RIPWIRE_METER_ARM=treatment PATH="$WITH_REAL" TMPDIR="$TMP/ssd.$s" bash "$HOOK" --session-start
    }
    ssd_plant() # FILE TEXT: the text inside a CLAUDE.md that has other notes around it
    {
        mkdir -p "${1%/*}"; printf '# Project notes\n<!-- team: keep this file short -->\nBuild with make.\n\n%s\n\n## More notes\nKeep tests green.\n' "$2" > "$1"
    }
    # The managed-policy memory and settings files are read too and a gate cannot sandbox /etc or /Library: when one already
    # holds the block (every case below silent) or a managed settings file names claudeMdExcludes or a non-default instruction
    # mode (every PRESENT case keeps the primer), the section reports why it cannot run instead of failing.
    ssd_managed=""
    for ssd_f in "/Library/Application Support/ClaudeCode/CLAUDE.md" "/etc/claude-code/CLAUDE.md"; do
        [ -r "$ssd_f" ] && grep -q '^## ripwire' "$ssd_f" 2>/dev/null && ssd_managed="the managed-policy file $ssd_f holds a ripwire block"
    done
    for ssd_f in "/Library/Application Support/ClaudeCode/managed-settings.json" "/Library/Application Support/ClaudeCode/managed-settings.d/"*.json \
                 "/etc/claude-code/managed-settings.json" "/etc/claude-code/managed-settings.d/"*.json; do
        [ -r "$ssd_f" ] || continue
        grep -q claudeMdExcludes "$ssd_f" 2>/dev/null && ssd_managed="the managed settings file $ssd_f names claudeMdExcludes"
        sed -E 's/"instructionFiles"[[:space:]]*:[[:space:]]*"claude-md-or-agents-md"//g' "$ssd_f" 2>/dev/null | grep -q instructionFiles \
            && ssd_managed="the managed settings file $ssd_f sets a non-default instructionFiles mode"
    done
  if [ -n "$ssd_managed" ]; then
    echo "  SKIP  SessionStart dedup (3i6): $ssd_managed on this machine"
  else
    if command -v jq >/dev/null 2>&1; then
        SSD_WANT="$( jq -n --arg m "$SSD_BLURB" '{hookSpecificOutput:{hookEventName:"SessionStart",additionalContext:$m}}' )"
    else
        SSD_WANT="$( printf '{"hookSpecificOutput":{"hookEventName":"SessionStart","additionalContext":"%s"}}' \
            "$( printf '%s' "$SSD_BLURB" | sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' | awk '{printf "%s\\n", $0}' )" )"
    fi
    if [ "${SSD_LINES:-0}" -ge 10 ] && printf '%s' "$SSD_BLURB" | grep -q '^## ripwire'; then
        ok "SessionStart dedup: the wrap claude block to plant has $SSD_LINES lines"
    else no "SessionStart dedup: the wrap claude block has ${SSD_LINES:-0} lines (expected >= 10 under a '## ripwire' heading); every arm below is vacuous"; fi
    SSD_ABS="$( ssd_run absent )"
    [ -n "$SSD_ABS" ] && [ "$SSD_ABS" = "$SSD_WANT" ] \
        && ok "SessionStart dedup ABSENT: no CLAUDE.md holds the block -> the block is sent, byte-identical to before (${#SSD_ABS} B)" \
        || no "SessionStart dedup ABSENT: ${#SSD_ABS} B, expected ${#SSD_WANT} B byte-identical to the wrap block as JSON"
    # PRESENT: one file at a time, each a place Claude Code loads at session start
    ssd_seen=0; ssd_silent=0
    for ssd_case in "cwd CLAUDE.md|$SSDCWD/CLAUDE.md" "cwd .claude/CLAUDE.md|$SSDCWD/.claude/CLAUDE.md" \
                    "cwd CLAUDE.local.md|$SSDCWD/CLAUDE.local.md" "parent dir CLAUDE.md|$SSDREPO/CLAUDE.md" \
                    "user-level \$CLAUDE_CONFIG_DIR/CLAUDE.md|$CLAUDE_CONFIG_DIR/CLAUDE.md"; do
        ssd_name="${ssd_case%%|*}"; ssd_file="${ssd_case#*|}"
        ssd_plant "$ssd_file" "$SSD_BLURB"
        ssd_planted="$( grep -cFx -e "$( printf '%s' "$SSD_BLURB" | head -n1 )" "$ssd_file" )"
        [ "${ssd_planted:-0}" -ge 1 ] && ssd_seen=$(( ssd_seen + 1 ))
        ssd_out="$( ssd_run "p$ssd_seen" )"
        if [ "${ssd_planted:-0}" -ge 1 ] && [ -z "$ssd_out" ]; then ssd_silent=$(( ssd_silent + 1 )); ok "SessionStart dedup PRESENT ($ssd_name): silent"
        else no "SessionStart dedup PRESENT ($ssd_name): planted=${ssd_planted:-0} out=${#ssd_out} B, expected silent"; fi
        rm -f "$ssd_file"
    done
    # CRLF line endings (a block pasted on Windows) and the default user level ~/.claude when CLAUDE_CONFIG_DIR is unset
    ssd_plant "$SSDCWD/CLAUDE.md" "$SSD_BLURB"; sed 's/$/\r/' "$SSDCWD/CLAUDE.md" > "$SSDCWD/CLAUDE.md.crlf"; mv "$SSDCWD/CLAUDE.md.crlf" "$SSDCWD/CLAUDE.md"
    ssd_cr="$( grep -c $'\r$' "$SSDCWD/CLAUDE.md" )"; ssd_out="$( ssd_run crlf )"
    if [ "${ssd_cr:-0}" -ge "$SSD_LINES" ] && [ -z "$ssd_out" ]; then ssd_silent=$(( ssd_silent + 1 )); ok "SessionStart dedup PRESENT (CRLF, $ssd_cr CR lines): silent"
    else no "SessionStart dedup PRESENT (CRLF): CR lines=${ssd_cr:-0} out=${#ssd_out} B, expected silent"; fi
    rm -f "$SSDCWD/CLAUDE.md"
    SSDHOME="$TMP/ssdhome"; ssd_plant "$SSDHOME/.claude/CLAUDE.md" "$SSD_BLURB"
    ssd_out="$( ssd_run home -u CLAUDE_CONFIG_DIR HOME="$SSDHOME" )"
    if [ -s "$SSDHOME/.claude/CLAUDE.md" ] && [ -z "$ssd_out" ]; then ssd_silent=$(( ssd_silent + 1 )); ok "SessionStart dedup PRESENT (~/.claude/CLAUDE.md, no CLAUDE_CONFIG_DIR): silent"
    else no "SessionStart dedup PRESENT (~/.claude/CLAUDE.md): out=${#ssd_out} B, expected silent"; fi
    rm -rf "$SSDHOME"
    [ "$ssd_seen" -eq 5 ] && [ "$ssd_silent" -eq 7 ] && ok "SessionStart dedup PRESENT: 7 of 7 placements silent (5 planted files seen)" \
        || no "SessionStart dedup PRESENT: $ssd_silent of 7 silent, $ssd_seen of 5 planted files seen (0 seen = a vacuous arm)"
    # STALE OR EDITED (chosen behaviour): the current block is sent, byte-identical to ABSENT
    ssd_stale=0
    for ssd_case in "last line dropped|$( printf '%s\n' "$SSD_BLURB" | sed '$d' )" \
                    "one word edited|$( printf '%s\n' "$SSD_BLURB" | sed '2s/BEFORE/before/' )" \
                    "heading line only|$( printf '%s\n' "$SSD_BLURB" | head -n1 )"; do
        ssd_name="${ssd_case%%|*}"; ssd_text="${ssd_case#*|}"
        if [ -z "$ssd_text" ] || [ "$ssd_text" = "$SSD_BLURB" ]; then no "SessionStart dedup STALE ($ssd_name): the edit did not change the block"; continue; fi
        ssd_plant "$SSDCWD/CLAUDE.md" "$ssd_text"
        ssd_out="$( ssd_run "s$ssd_stale${#ssd_text}" )"
        if [ "$ssd_out" = "$SSD_ABS" ] && [ -n "$ssd_out" ]; then ssd_stale=$(( ssd_stale + 1 )); ok "SessionStart dedup STALE ($ssd_name): the current block is sent, byte-identical to ABSENT"
        else no "SessionStart dedup STALE ($ssd_name): out=${#ssd_out} B, expected ${#SSD_ABS} B byte-identical to ABSENT"; fi
        rm -f "$SSDCWD/CLAUDE.md"
    done
    [ "$ssd_stale" -eq 3 ] && ok "SessionStart dedup STALE: 3 of 3 edited blocks still get the current one" \
        || no "SessionStart dedup STALE: $ssd_stale of 3"
    # NOT DELIVERED: the exact block is in the file but Claude Code would not inject it (or may not): the primer still speaks
    ssd_kept=0
    printf '# notes\n<!--\n%s\n-->\nBuild with make.\n' "$SSD_BLURB" > "$SSDCWD/CLAUDE.md"
    ssd_n="$( grep -cFx -e "$( printf '%s' "$SSD_BLURB" | head -n1 )" "$SSDCWD/CLAUDE.md" )"; ssd_out="$( ssd_run comment )"
    if [ "${ssd_n:-0}" -ge 1 ] && [ "$ssd_out" = "$SSD_ABS" ]; then ssd_kept=$(( ssd_kept + 1 )); ok "SessionStart dedup NOT DELIVERED (block only inside an HTML comment): the block is sent, byte-identical to ABSENT"
    else no "SessionStart dedup NOT DELIVERED (HTML comment): planted=${ssd_n:-0} out=${#ssd_out} B, expected ${#SSD_ABS} B"; fi
    for ssd_case in "project .claude/settings.json|$SSDCWD/.claude/settings.json" "project .claude/settings.local.json|$SSDREPO/.claude/settings.local.json" \
                    "user-level settings.json|$CLAUDE_CONFIG_DIR/settings.json"; do
        ssd_name="${ssd_case%%|*}"; ssd_file="${ssd_case#*|}"
        ssd_plant "$SSDCWD/CLAUDE.md" "$SSD_BLURB"; mkdir -p "${ssd_file%/*}"
        printf '{"claudeMdExcludes":["**/vendor/**/CLAUDE.md"]}\n' > "$ssd_file"
        ssd_n="$( grep -c claudeMdExcludes "$ssd_file" )"; ssd_out="$( ssd_run "x$ssd_kept" )"
        if [ "${ssd_n:-0}" -ge 1 ] && [ "$ssd_out" = "$SSD_ABS" ]; then ssd_kept=$(( ssd_kept + 1 )); ok "SessionStart dedup NOT DELIVERED (claudeMdExcludes in $ssd_name): the block is sent, byte-identical to ABSENT"
        else no "SessionStart dedup NOT DELIVERED (claudeMdExcludes in $ssd_name): seen=${ssd_n:-0} out=${#ssd_out} B, expected ${#SSD_ABS} B"; fi
        rm -f "$ssd_file" "$SSDCWD/CLAUDE.md"
    done
    if [ "$ssd_kept" -eq 4 ]; then ok "SessionStart dedup NOT DELIVERED: 4 of 4 keep the primer"
    else no "SessionStart dedup NOT DELIVERED: $ssd_kept of 4"; fi
    # OVER THE SIZE LIMIT: the block, then filler to an exact byte size; RED on the hook that read the file whatever its size
    for ssd_case in "4194305|over 4 MiB (4194305 B)" "4194304|exactly 4 MiB (4194304 B), control"; do
        ssd_size="${ssd_case%%|*}"; ssd_name="${ssd_case#*|}"
        ssd_plant "$SSDCWD/CLAUDE.md" "$SSD_BLURB"
        ssd_n="$( wc -c < "$SSDCWD/CLAUDE.md" )"; yes 'Keep tests green.' | head -c "$(( ssd_size - ssd_n ))" >> "$SSDCWD/CLAUDE.md"
        ssd_n="$( wc -c < "$SSDCWD/CLAUDE.md" )"; ssd_p="$( grep -cFx -e "$( printf '%s' "$SSD_BLURB" | head -n1 )" "$SSDCWD/CLAUDE.md" )"
        ssd_out="$( ssd_run "z$ssd_size" )"
        if [ "$(( ssd_n ))" -ne "$ssd_size" ] || [ "${ssd_p:-0}" -lt 1 ]; then
            no "SessionStart dedup SIZE ($ssd_name): planted $(( ssd_n )) B with ${ssd_p:-0} block heading(s), expected $ssd_size B with the block"
        elif [ "$ssd_size" -gt 4194304 ]; then
            [ "$ssd_out" = "$SSD_ABS" ] && ok "SessionStart dedup SIZE ($ssd_name): Claude Code skips the file, the block is sent, byte-identical to ABSENT" \
                || no "SessionStart dedup SIZE ($ssd_name): out=${#ssd_out} B, expected ${#SSD_ABS} B byte-identical to ABSENT"
        else
            [ -z "$ssd_out" ] && ok "SessionStart dedup SIZE ($ssd_name): silent" \
                || no "SessionStart dedup SIZE ($ssd_name): out=${#ssd_out} B, expected silent"
        fi
        rm -f "$SSDCWD/CLAUDE.md"
    done
    # INSTRUCTION MODE: the block is in a project or user CLAUDE.md and the user-level settings.json (where Claude Code reads the
    # mode, as in managed settings) sets it; RED on the hook that only knew claudeMdExcludes (every keep arm went silent)
    ssd_pc='{"pluginConfigs":{"cc-plugin-agents-md@builtin":{"options":{"instructionFiles":"%s"}}}}\n'
    ssd_mode=0
    for ssd_case in "managed-only, block in the project CLAUDE.md|$SSDCWD/CLAUDE.md|$( printf "$ssd_pc" managed-only )" \
                    "managed-only, block in the user CLAUDE.md|$CLAUDE_CONFIG_DIR/CLAUDE.md|$( printf "$ssd_pc" managed-only )" \
                    "managed-only under the pre-2.1.285 ID agents-md@builtin, pretty-printed|$SSDCWD/CLAUDE.md|$( printf '{\n  "pluginConfigs": {\n    "agents-md@builtin": {\n      "options": {\n        "instructionFiles" : "managed-only"\n      }\n    }\n  }\n}\n' )" \
                    "non-default claude-md|$SSDCWD/CLAUDE.md|$( printf "$ssd_pc" claude-md )" \
                    "default under one ID, managed-only under the other|$SSDCWD/CLAUDE.md|$( printf '{"pluginConfigs":{"agents-md@builtin":{"options":{"instructionFiles":"claude-md-or-agents-md"}},"cc-plugin-agents-md@builtin":{"options":{"instructionFiles":"managed-only"}}}}\n' )"; do
        ssd_name="${ssd_case%%|*}"; ssd_rest="${ssd_case#*|}"; ssd_file="${ssd_rest%%|*}"; ssd_set="${ssd_rest#*|}"
        ssd_plant "$ssd_file" "$SSD_BLURB"; printf '%s\n' "$ssd_set" > "$CLAUDE_CONFIG_DIR/settings.json"
        ssd_n="$( grep -c instructionFiles "$CLAUDE_CONFIG_DIR/settings.json" )"; ssd_p="$( grep -cFx -e "$( printf '%s' "$SSD_BLURB" | head -n1 )" "$ssd_file" )"
        ssd_out="$( ssd_run "m$ssd_mode${#ssd_name}" )"
        if [ "${ssd_n:-0}" -ge 1 ] && [ "${ssd_p:-0}" -ge 1 ] && [ "$ssd_out" = "$SSD_ABS" ]; then ssd_mode=$(( ssd_mode + 1 )); ok "SessionStart dedup INSTRUCTION MODE ($ssd_name): the block is sent, byte-identical to ABSENT"
        else no "SessionStart dedup INSTRUCTION MODE ($ssd_name): seen=${ssd_n:-0} planted=${ssd_p:-0} out=${#ssd_out} B, expected ${#SSD_ABS} B"; fi
        rm -f "$ssd_file" "$CLAUDE_CONFIG_DIR/settings.json"
    done
    [ "$ssd_mode" -eq 5 ] && ok "SessionStart dedup INSTRUCTION MODE: 5 of 5 non-default modes keep the primer" \
        || no "SessionStart dedup INSTRUCTION MODE: $ssd_mode of 5"
    # control: the default mode written out explicitly (with the other key in the file) still dedups
    ssd_plant "$SSDCWD/CLAUDE.md" "$SSD_BLURB"
    printf '{"model":"x","pluginConfigs":{"cc-plugin-agents-md@builtin":{"options":{"instructionFiles": "claude-md-or-agents-md"}}}}\n' > "$CLAUDE_CONFIG_DIR/settings.json"
    ssd_n="$( grep -c instructionFiles "$CLAUDE_CONFIG_DIR/settings.json" )"; ssd_out="$( ssd_run mdefault )"
    if [ "${ssd_n:-0}" -ge 1 ] && [ -z "$ssd_out" ]; then ok "SessionStart dedup INSTRUCTION MODE (default claude-md-or-agents-md written out): silent"
    else no "SessionStart dedup INSTRUCTION MODE (default written out): seen=${ssd_n:-0} out=${#ssd_out} B, expected silent"; fi
    rm -f "$SSDCWD/CLAUDE.md" "$CLAUDE_CONFIG_DIR/settings.json"
    # Codex: its primer is not deduped against CLAUDE.md, even when CLAUDE.md holds Codex's own block
    ssd_plant "$SSDCWD/CLAUDE.md" "$SSD_CODEX"; ssd_out="$( ssd_run codex RIPWIRE_METER_AGENT=codex )"
    if [ -n "$SSD_CODEX" ] && printf '%s' "$ssd_out" | grep -Fq -e '--replace-symbol-body'; then ok "SessionStart dedup: the Codex primer still speaks with CLAUDE.md holding its block"
    else no "SessionStart dedup: the Codex primer (block ${#SSD_CODEX} B) went silent or changed (out=${#ssd_out} B)"; fi
    rm -f "$SSDCWD/CLAUDE.md"
    # the recipe names the paste as the reliable path and says the hook skips the control arm, for Claude only; it never says
    # the hook alone delivers the block (the control arm, under a meter.conf arm=auto or arm=control, gets no primer)
    ssd_wcl="$( PATH="$WITH_REAL" ripwire wrap claude 2>/dev/null )"; ssd_wxl="$( PATH="$WITH_REAL" ripwire wrap codex 2>/dev/null )"
    ssd_wc="$( printf '%s\n' "$ssd_wcl" | grep -c -e 'Pasting it is the reliable path' -e 'its control arm, which gets no primer' )"
    ssd_wx="$( printf '%s\n' "$ssd_wxl" | grep -c -e 'Pasting it is the reliable path' -e 'its control arm, which gets no primer' )"
    ssd_wo="$( printf '%s\n%s\n' "$ssd_wcl" "$ssd_wxl" | grep -c -i -e 'either one delivers' -e 'rely on the hook' )"
    [ "$ssd_wc" = 2 ] && [ "$ssd_wx" = 0 ] && [ "$ssd_wo" = 0 ] && ok "wrap claude names the paste as the reliable path and the control arm the hook skips (codex: not said; no hook-alone promise)" \
        || no "wrap paste/hook note: claude=$ssd_wc (want 2) codex=$ssd_wx (want 0) hook-alone wording=$ssd_wo (want 0)"
    # ── (3i7) θ20 PREFIX-DIET: the same dedup for Codex, against the AGENTS.md chain Codex loads (hooks/ripwire-nudge.sh
    # agentsMdHoldsBlurb). PRESENT -> silent; ABSENT, STALE and NOT DELIVERED -> byte-identical to the block as SessionStart JSON.
    # NOT DELIVERED covers what Codex would not inject or might cut: a non-empty AGENTS.override.md beside the file (Codex takes one
    # file per directory, the override first), a file above the Git root, a file past the 32 KiB project_doc_max_bytes default, and
    # a config.toml naming a discovery key (kept conservatively), and (CodeRabbit #831) an EMPTY AGENTS.override.md (Codex takes it
    # anyway) and an untrusted project (Codex loads no project file then). Every arm counts what it planted and FAILS on zero.
    # RED on the hook without agentsMdHoldsBlurb: every PRESENT arm prints the block.
    # The system layer /etc/codex is read too and a gate cannot sandbox it: a discovery key there keeps every PRESENT case's primer.
    ssdx_sys=""
    for ssd_f in /etc/codex/config.toml /etc/codex/managed_config.toml; do
        [ -r "$ssd_f" ] && grep -qE 'project_doc_max_bytes|project_doc_fallback_filenames|project_root_markers|projects|trust_level' "$ssd_f" 2>/dev/null \
            && ssdx_sys="the system file $ssd_f names a discovery key or project trust"
    done
  if [ -n "$ssdx_sys" ]; then
    echo "  SKIP  Codex dedup (3i7): $ssdx_sys on this machine"
  else
    if command -v jq >/dev/null 2>&1; then
        SSDX_WANT="$( jq -n --arg m "$SSD_CODEX" '{hookSpecificOutput:{hookEventName:"SessionStart",additionalContext:$m}}' )"
    else
        SSDX_WANT="$( printf '{"hookSpecificOutput":{"hookEventName":"SessionStart","additionalContext":"%s"}}' \
            "$( printf '%s' "$SSD_CODEX" | sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' | awk '{printf "%s\\n", $0}' )" )"
    fi
    ssdx_run() { ssd_run "$1" "${@:2}" RIPWIRE_METER_AGENT=codex; }   # env's -u options must come before any NAME=value
    ssdx_has() { grep -cFx -e "$( printf '%s' "$SSD_CODEX" | head -n1 )" "$1" 2>/dev/null; }
    SSDX_LINES="$( printf '%s\n' "$SSD_CODEX" | grep -c . )"
    if [ "${SSDX_LINES:-0}" -ge 10 ] && printf '%s' "$SSD_CODEX" | grep -q '^## ripwire' && [ "$SSD_CODEX" != "$SSD_BLURB" ]; then
        ok "Codex dedup: the wrap codex block to plant has $SSDX_LINES lines and differs from Claude's"
    else no "Codex dedup: the wrap codex block has ${SSDX_LINES:-0} lines or equals Claude's; every arm below is vacuous"; fi
    # Codex reads a project's AGENTS.md files only when the project is trusted (CodeRabbit #831): the user config.toml trusts this
    # fixture's Git root for every arm below except the untrusted ones, which rewrite it
    SSDX_TRUST="$( printf '[projects."%s"]\ntrust_level = "trusted"\n' "$( cd "$SSDREPO" && pwd -P )" )"
    printf '%s\n' "$SSDX_TRUST" > "$CODEX_HOME/config.toml"
    SSDX_ABS="$( ssdx_run xabsent )"
    [ -n "$SSDX_ABS" ] && [ "$SSDX_ABS" = "$SSDX_WANT" ] \
        && ok "Codex dedup ABSENT: no AGENTS.md holds the block -> the block is sent, byte-identical to before (${#SSDX_ABS} B)" \
        || no "Codex dedup ABSENT: ${#SSDX_ABS} B, expected ${#SSDX_WANT} B byte-identical to the wrap codex block as JSON"
    ssdx_seen=0; ssdx_silent=0
    for ssd_case in "cwd AGENTS.md|$SSDCWD/AGENTS.md" "Git root AGENTS.md|$SSDREPO/AGENTS.md" "cwd AGENTS.override.md|$SSDCWD/AGENTS.override.md" \
                    "global \$CODEX_HOME/AGENTS.md|$CODEX_HOME/AGENTS.md" "global \$CODEX_HOME/AGENTS.override.md|$CODEX_HOME/AGENTS.override.md"; do
        ssd_name="${ssd_case%%|*}"; ssd_file="${ssd_case#*|}"
        ssd_plant "$ssd_file" "$SSD_CODEX"; ssd_p="$( ssdx_has "$ssd_file" )"
        [ "${ssd_p:-0}" -ge 1 ] && ssdx_seen=$(( ssdx_seen + 1 ))
        ssd_out="$( ssdx_run "xp$ssdx_seen" )"
        if [ "${ssd_p:-0}" -ge 1 ] && [ -z "$ssd_out" ]; then ssdx_silent=$(( ssdx_silent + 1 )); ok "Codex dedup PRESENT ($ssd_name): silent"
        else no "Codex dedup PRESENT ($ssd_name): planted=${ssd_p:-0} out=${#ssd_out} B, expected silent"; fi
        rm -f "$ssd_file"
    done
    ssd_plant "$SSDCWD/AGENTS.md" "$SSD_CODEX"; sed 's/$/\r/' "$SSDCWD/AGENTS.md" > "$SSDCWD/AGENTS.md.crlf"; mv "$SSDCWD/AGENTS.md.crlf" "$SSDCWD/AGENTS.md"
    ssd_cr="$( grep -c $'\r$' "$SSDCWD/AGENTS.md" )"; ssd_out="$( ssdx_run xcrlf )"
    if [ "${ssd_cr:-0}" -ge "$SSDX_LINES" ] && [ -z "$ssd_out" ]; then ssdx_silent=$(( ssdx_silent + 1 )); ok "Codex dedup PRESENT (CRLF, $ssd_cr CR lines): silent"
    else no "Codex dedup PRESENT (CRLF): CR lines=${ssd_cr:-0} out=${#ssd_out} B, expected silent"; fi
    rm -f "$SSDCWD/AGENTS.md"
    # control first: the same environment with no file sends the block, so the silent run below is the file's doing
    SSDHOME="$TMP/ssdxhome"; mkdir -p "$SSDHOME"; ssd_ctl="$( ssdx_run xhomectl -u CODEX_HOME HOME="$SSDHOME" )"
    ssd_plant "$SSDHOME/.codex/AGENTS.md" "$SSD_CODEX"
    ssd_out="$( ssdx_run xhome -u CODEX_HOME HOME="$SSDHOME" )"
    if [ "$ssd_ctl" = "$SSDX_ABS" ] && [ -s "$SSDHOME/.codex/AGENTS.md" ] && [ -z "$ssd_out" ]; then ssdx_silent=$(( ssdx_silent + 1 )); ok "Codex dedup PRESENT (~/.codex/AGENTS.md, no CODEX_HOME): silent"
    else no "Codex dedup PRESENT (~/.codex/AGENTS.md): control=${#ssd_ctl} B (want ${#SSDX_ABS}) out=${#ssd_out} B, expected silent"; fi
    rm -rf "$SSDHOME"
    # control at the limit: the files Codex reads come to exactly 32768 B, the block inside them
    ssd_plant "$SSDCWD/AGENTS.md" "$SSD_CODEX"; ssd_n="$( wc -c < "$SSDCWD/AGENTS.md" )"
    yes 'Keep tests green.' | head -c "$(( 32768 - ssd_n ))" > "$SSDREPO/AGENTS.md"
    ssd_n="$(( $( wc -c < "$SSDREPO/AGENTS.md" ) + $( wc -c < "$SSDCWD/AGENTS.md" ) ))"; ssd_out="$( ssdx_run xlimit )"
    if [ "$ssd_n" -eq 32768 ] && [ -z "$ssd_out" ]; then ssdx_silent=$(( ssdx_silent + 1 )); ok "Codex dedup PRESENT (combined size exactly 32768 B): silent"
    else no "Codex dedup PRESENT (combined size $ssd_n B, want 32768): out=${#ssd_out} B, expected silent"; fi
    rm -f "$SSDREPO/AGENTS.md" "$SSDCWD/AGENTS.md"
    [ "$ssdx_seen" -eq 5 ] && [ "$ssdx_silent" -eq 8 ] && ok "Codex dedup PRESENT: 8 of 8 placements silent (5 planted files seen)" \
        || no "Codex dedup PRESENT: $ssdx_silent of 8 silent, $ssdx_seen of 5 planted files seen (0 seen = a vacuous arm)"
    # STALE (the same chosen behaviour as Claude's): the current block is sent
    ssd_plant "$SSDCWD/AGENTS.md" "$( printf '%s\n' "$SSD_CODEX" | sed '$d' )"; ssd_out="$( ssdx_run xstale )"
    [ -n "$ssd_out" ] && [ "$ssd_out" = "$SSDX_ABS" ] && ok "Codex dedup STALE (last line dropped): the current block is sent, byte-identical to ABSENT" \
        || no "Codex dedup STALE: out=${#ssd_out} B, expected ${#SSDX_ABS} B"
    rm -f "$SSDCWD/AGENTS.md"
    # NOT DELIVERED: the exact block is planted where Codex would not read it, or might cut it
    ssdx_kept=0; ssdx_cases=0
    ssdx_keep() # NAME FILE-HOLDING-THE-BLOCK: run, compare to ABSENT, count
    {
        local p; p="$( ssdx_has "$2" )"; ssdx_cases=$(( ssdx_cases + 1 )); ssd_out="$( ssdx_run "xk$ssdx_cases" )"
        if [ "${p:-0}" -ge 1 ] && [ "$ssd_out" = "$SSDX_ABS" ]; then ssdx_kept=$(( ssdx_kept + 1 )); ok "Codex dedup NOT DELIVERED ($1): the block is sent, byte-identical to ABSENT"
        else no "Codex dedup NOT DELIVERED ($1): planted=${p:-0} out=${#ssd_out} B, expected ${#SSDX_ABS} B"; fi
    }
    ssd_plant "$SSDCWD/AGENTS.md" "$SSD_CODEX"; printf 'Local override.\n' > "$SSDCWD/AGENTS.override.md"
    ssdx_keep "a non-empty AGENTS.override.md beside the AGENTS.md" "$SSDCWD/AGENTS.md"; rm -f "$SSDCWD/AGENTS.md" "$SSDCWD/AGENTS.override.md"
    ssd_plant "$CODEX_HOME/AGENTS.md" "$SSD_CODEX"; printf 'Global override.\n' > "$CODEX_HOME/AGENTS.override.md"
    ssdx_keep "a non-empty global AGENTS.override.md beside the global AGENTS.md" "$CODEX_HOME/AGENTS.md"; rm -f "$CODEX_HOME/AGENTS.md" "$CODEX_HOME/AGENTS.override.md"
    ssd_plant "$TMP/AGENTS.md" "$SSD_CODEX"
    ssdx_keep "AGENTS.md above the Git root" "$TMP/AGENTS.md"; rm -f "$TMP/AGENTS.md"
    ssd_plant "$SSDCWD/AGENTS.md" "$SSD_CODEX"; ssd_n="$( wc -c < "$SSDCWD/AGENTS.md" )"
    yes 'Keep tests green.' | head -c "$(( 32769 - ssd_n ))" > "$SSDREPO/AGENTS.md"
    ssdx_keep "combined size 32769 B, one over the 32 KiB default" "$SSDCWD/AGENTS.md"; rm -f "$SSDREPO/AGENTS.md" "$SSDCWD/AGENTS.md"
    for ssd_case in "user config.toml naming project_doc_max_bytes|$CODEX_HOME/config.toml|project_doc_max_bytes = 65536" \
                    "a profile's config.toml naming project_doc_fallback_filenames|$CODEX_HOME/work.config.toml|project_doc_fallback_filenames = [\"TEAM.md\"]" \
                    "project .codex/config.toml naming project_root_markers|$SSDREPO/.codex/config.toml|project_root_markers = []"; do
        ssd_name="${ssd_case%%|*}"; ssd_rest="${ssd_case#*|}"; ssd_file="${ssd_rest%%|*}"; mkdir -p "${ssd_file%/*}"; printf '%s\n' "${ssd_rest#*|}" >> "$ssd_file"
        ssd_plant "$SSDCWD/AGENTS.md" "$SSD_CODEX"; ssdx_keep "$ssd_name" "$SSDCWD/AGENTS.md"; rm -f "$ssd_file" "$SSDCWD/AGENTS.md"
        printf '%s\n' "$SSDX_TRUST" > "$CODEX_HOME/config.toml"   # the user-config arm appended to it; the others leave it as it was
    done
    # CodeRabbit #831: an AGENTS.override.md that exists is taken even when empty, with no fallback to the AGENTS.md beside it
    ssd_plant "$SSDCWD/AGENTS.md" "$SSD_CODEX"; : > "$SSDCWD/AGENTS.override.md"
    ssdx_keep "an EMPTY AGENTS.override.md beside the AGENTS.md" "$SSDCWD/AGENTS.md"; rm -f "$SSDCWD/AGENTS.md" "$SSDCWD/AGENTS.override.md"
    # CodeRabbit #831: an untrusted project's AGENTS.md files are not loaded; the global level still is (a PRESENT arm above)
    for ssd_case in "an untrusted project: no [projects] table|model = \"x\"" \
                    "an untrusted project: trust_level = \"untrusted\"|$( printf '[projects."%s"]\ntrust_level = "untrusted"' "$( cd "$SSDREPO" && pwd -P )" )" \
                    "a [projects] table for another path|$( printf '[projects."%s/elsewhere"]\ntrust_level = "trusted"' "$( cd "$SSDREPO" && pwd -P )" )"; do
        ssd_name="${ssd_case%%|*}"; printf '%s\n' "${ssd_case#*|}" > "$CODEX_HOME/config.toml"
        ssd_plant "$SSDREPO/AGENTS.md" "$SSD_CODEX"; ssdx_keep "$ssd_name" "$SSDREPO/AGENTS.md"; rm -f "$SSDREPO/AGENTS.md"
    done
    printf '%s\n' "$SSDX_TRUST" > "$CODEX_HOME/config.toml"
    # CodeRabbit #831 round 2: the cwd's own [projects] table decides before the Git root's (Codex: "Cwd keys always take precedence
    # over repository-root keys"), in either table order; and a trust mention in another layer (a profile, a project .codex/config.toml;
    # /etc/codex is out of the sandbox) may override the user's entry, so no project file counts then
    SSDX_CWDP="$( cd "$SSDCWD" && pwd -P )"
    for ssd_case in "cwd untrusted after a trusted Git root|$SSDX_TRUST$( printf '\n[projects."%s"]\ntrust_level = "untrusted"' "$SSDX_CWDP" )" \
                    "cwd untrusted before a trusted Git root|$( printf '[projects."%s"]\ntrust_level = "untrusted"' "$SSDX_CWDP" )"$'\n'"$SSDX_TRUST"; do
        ssd_name="${ssd_case%%|*}"; printf '%s\n' "${ssd_case#*|}" > "$CODEX_HOME/config.toml"
        ssd_n="$( grep -c '^\[projects\.' "$CODEX_HOME/config.toml" )"; ssd_t="$( grep -c '^trust_level' "$CODEX_HOME/config.toml" )"
        [ "$ssd_n" = 2 ] && [ "$ssd_t" = 2 ] || no "Codex dedup ($ssd_name): planted $ssd_n tables and $ssd_t trust_level lines, want 2 and 2"
        ssd_plant "$SSDREPO/AGENTS.md" "$SSD_CODEX"; ssdx_keep "$ssd_name" "$SSDREPO/AGENTS.md"; rm -f "$SSDREPO/AGENTS.md"
    done
    printf '%s\n' "$SSDX_TRUST" > "$CODEX_HOME/config.toml"
    for ssd_case in "a profile's config.toml marking the Git root untrusted|$CODEX_HOME/work.config.toml|$( printf '[projects."%s"]\ntrust_level = "untrusted"' "$( cd "$SSDREPO" && pwd -P )" )" \
                    "a project .codex/config.toml naming trust_level|$SSDREPO/.codex/config.toml|trust_level = \"untrusted\""; do
        ssd_name="${ssd_case%%|*}"; ssd_rest="${ssd_case#*|}"; ssd_file="${ssd_rest%%|*}"; mkdir -p "${ssd_file%/*}"; printf '%s\n' "${ssd_rest#*|}" > "$ssd_file"
        ssd_plant "$SSDREPO/AGENTS.md" "$SSD_CODEX"; ssdx_keep "$ssd_name" "$SSDREPO/AGENTS.md"; rm -f "$ssd_file" "$SSDREPO/AGENTS.md"
    done
    # CodeRabbit #831 round 3: a header with a trailing comment is a header; a multi-line string (""" or ''') may hide a table, so no
    # project file counts while one is present. Each config's premise is counted before the run.
    SSDX_ROOTP="$( cd "$SSDREPO" && pwd -P )"
    for ssd_case in "cwd header with a trailing comment, untrusted, over a trusted Git root|header|$( printf '[projects."%s"]  # the sub dir\ntrust_level = "untrusted"' "$SSDX_CWDP" )"$'\n'"$SSDX_TRUST" \
                    "the only trusted table inside a multi-line string|multiline|$( printf 'notes = """\n[projects."%s"]\ntrust_level = "trusted"\n"""' "$SSDX_ROOTP" )"; do
        ssd_name="${ssd_case%%|*}"; ssd_rest="${ssd_case#*|}"; ssd_kind="${ssd_rest%%|*}"; printf '%s\n' "${ssd_rest#*|}" > "$CODEX_HOME/config.toml"
        case "$ssd_kind" in
            header)    ssd_n="$( grep -cE '^\[projects\.".*"\][[:space:]]+#' "$CODEX_HOME/config.toml" )" ;;
            multiline) ssd_n="$( grep -c '"""' "$CODEX_HOME/config.toml" )"; [ "$ssd_n" = 2 ] && ssd_n=1 ;;
        esac
        [ "$ssd_n" = 1 ] || no "Codex dedup ($ssd_name): premise not planted (count $ssd_n, want 1)"
        ssd_plant "$SSDREPO/AGENTS.md" "$SSD_CODEX"; ssdx_keep "$ssd_name" "$SSDREPO/AGENTS.md"; rm -f "$SSDREPO/AGENTS.md"
    done
    printf '%s\n' "$SSDX_TRUST" > "$CODEX_HOME/config.toml"
    ssd_plant "$SSDCWD/CLAUDE.md" "$SSD_CODEX"; ssdx_keep "the block in CLAUDE.md, which Codex does not read" "$SSDCWD/CLAUDE.md"; rm -f "$SSDCWD/CLAUDE.md"
    [ "$ssdx_cases" -eq 18 ] && [ "$ssdx_kept" -eq 18 ] && ok "Codex dedup NOT DELIVERED: 18 of 18 keep the primer" \
        || no "Codex dedup NOT DELIVERED: $ssdx_kept of $ssdx_cases (want 18 of 18)"
    # CodeRabbit #831 round 3: a whitespace-only global AGENTS.override.md is skipped (Codex trims it), so the global AGENTS.md beside it
    # is what Codex loads: silent
    printf ' \n\t\n' > "$CODEX_HOME/AGENTS.override.md"; ssd_plant "$CODEX_HOME/AGENTS.md" "$SSD_CODEX"
    ssd_n="$( wc -c < "$CODEX_HOME/AGENTS.override.md" )"; ssd_t="$( tr -d ' \t\n' < "$CODEX_HOME/AGENTS.override.md" | wc -c )"; ssd_p="$( ssdx_has "$CODEX_HOME/AGENTS.md" )"
    ssd_out="$( ssdx_run xwsovr )"
    if [ "$(( ssd_n ))" -gt 0 ] && [ "$(( ssd_t ))" -eq 0 ] && [ "${ssd_p:-0}" -ge 1 ] && [ -z "$ssd_out" ]; then ok "Codex dedup PRESENT (a whitespace-only global AGENTS.override.md, the block in the global AGENTS.md): silent"
    else no "Codex dedup PRESENT (whitespace-only global override): override $(( ssd_n )) B / $(( ssd_t )) non-space, planted=${ssd_p:-0} out=${#ssd_out} B, expected silent"; fi
    rm -f "$CODEX_HOME/AGENTS.override.md" "$CODEX_HOME/AGENTS.md"
    # controls: a trusted cwd table wins over an untrusted Git root one; a trust mention in another layer still leaves the global file
    ssdx_ctl=0
    printf '[projects."%s"]\ntrust_level = "untrusted"\n[projects."%s"]\ntrust_level = "trusted"\n' "$( cd "$SSDREPO" && pwd -P )" "$SSDX_CWDP" > "$CODEX_HOME/config.toml"
    ssd_plant "$SSDREPO/AGENTS.md" "$SSD_CODEX"; ssd_p="$( ssdx_has "$SSDREPO/AGENTS.md" )"; ssd_out="$( ssdx_run xctl1 )"
    if [ "${ssd_p:-0}" -ge 1 ] && [ -z "$ssd_out" ]; then ssdx_ctl=$(( ssdx_ctl + 1 )); ok "Codex dedup PRESENT (a trusted cwd table over an untrusted Git root): silent"
    else no "Codex dedup PRESENT (trusted cwd over untrusted root): planted=${ssd_p:-0} out=${#ssd_out} B, expected silent"; fi
    rm -f "$SSDREPO/AGENTS.md"; printf '%s\n' "$SSDX_TRUST" > "$CODEX_HOME/config.toml"
    printf '[projects."/elsewhere"]\ntrust_level = "untrusted"\n' > "$CODEX_HOME/work.config.toml"
    ssd_plant "$CODEX_HOME/AGENTS.md" "$SSD_CODEX"; ssd_p="$( ssdx_has "$CODEX_HOME/AGENTS.md" )"; ssd_out="$( ssdx_run xctl2 )"
    if [ "${ssd_p:-0}" -ge 1 ] && [ -z "$ssd_out" ]; then ssdx_ctl=$(( ssdx_ctl + 1 )); ok "Codex dedup PRESENT (global AGENTS.md, a profile naming trust): silent"
    else no "Codex dedup PRESENT (global AGENTS.md with a profile naming trust): planted=${ssd_p:-0} out=${#ssd_out} B, expected silent"; fi
    rm -f "$CODEX_HOME/AGENTS.md" "$CODEX_HOME/work.config.toml"
    [ "$ssdx_ctl" -eq 2 ] || no "Codex dedup trust controls: $ssdx_ctl of 2"
    # Claude is not deduped against AGENTS.md (Claude Code reads CLAUDE.md), even when AGENTS.md holds Claude's own block
    ssd_plant "$SSDCWD/AGENTS.md" "$SSD_BLURB"; ssd_out="$( ssd_run xclaude )"
    [ -n "$ssd_out" ] && [ "$ssd_out" = "$SSD_ABS" ] && ok "Codex dedup: the Claude primer still speaks with AGENTS.md holding its block" \
        || no "Codex dedup: the Claude primer went silent or changed with AGENTS.md holding its block (out=${#ssd_out} B)"
    rm -f "$SSDCWD/AGENTS.md"
    rm -f "$CODEX_HOME/config.toml"
  fi
  fi
    unset CLAUDE_CONFIG_DIR CODEX_HOME
else
    echo "  SKIP  SessionStart checks (no real binary at $REALBIN)"
fi

# ── (4) Negative: Bash command that is NOT a recursive grep -> silent ──────────────────────────────
T4="$TMP/t4"; mkdir -p "$T4"
BASHOTHER_JSON='{"session_id":"othercase","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"ls -la"}}'
OUT4="$( run_hook "$BASHOTHER_JSON" "$WITH_RIPWIRE" "$T4" )"; RC4=$?
if [ "$RC4" -eq 0 ]; then ok "Bash non-grep: exit 0"; else no "Bash non-grep: exit was $RC4"; fi
if [ -z "$OUT4" ]; then ok "Bash non-grep: silent (not a tree-wide search)"; else no "Bash non-grep: unexpectedly fired: $OUT4"; fi

# single-file grep (no recursive flag) -> also silent
T4B="$TMP/t4b"; mkdir -p "$T4B"
BASHFILEGREP_JSON='{"session_id":"filegrepcase","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"grep needle one_file.txt"}}'
OUT4B="$( run_hook "$BASHFILEGREP_JSON" "$WITH_RIPWIRE" "$T4B" )"; RC4B=$?
[ "$RC4B" -eq 0 ] && [ -z "$OUT4B" ] && ok "Bash single-file grep: silent (not recursive)" \
    || no "Bash single-file grep: exit=$RC4B out=[$OUT4B], expected silent"

# git status -> silent (Phase B9: state-inspecting but not text-search/diff/log/show-stat; nudging it is spam)
T4D="$TMP/t4d"; mkdir -p "$T4D"
GITSTATUS_JSON='{"session_id":"gitstatuscase","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"git status"}}'
OUT4D="$( run_hook "$GITSTATUS_JSON" "$WITH_RIPWIRE" "$T4D" )"; RC4D=$?
[ "$RC4D" -eq 0 ] && [ -z "$OUT4D" ] && ok "git status: silent (not a diff/log/show-stat)" \
    || no "git status: exit=$RC4D out=[$OUT4D], expected silent"

# git commit -m x -> silent (state-changing commands are never nudged)
T4E="$TMP/t4e"; mkdir -p "$T4E"
GITCOMMIT_JSON='{"session_id":"gitcommitcase","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"git commit -m x"}}'
OUT4E="$( run_hook "$GITCOMMIT_JSON" "$WITH_RIPWIRE" "$T4E" )"; RC4E=$?
[ "$RC4E" -eq 0 ] && [ -z "$OUT4E" ] && ok "git commit: silent (state-changing, never nudged)" \
    || no "git commit: exit=$RC4E out=[$OUT4E], expected silent"

# git add / push / pull / checkout / branch -> silent (same rationale)
T4F="$TMP/t4f"; mkdir -p "$T4F"
ALLSILENT=1
for c in "git add ." "git push" "git pull" "git checkout main" "git branch -a"; do
    J='{"session_id":"gitmisc-'"$(printf '%s' "$c" | tr -c 'a-zA-Z0-9' '_')"'","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"'"$c"'"}}'
    O="$( run_hook "$J" "$WITH_RIPWIRE" "$T4F" )"; R=$?
    if [ "$R" -ne 0 ] || [ -n "$O" ]; then ALLSILENT=0; echo "  (unexpected fire for [$c]: exit=$R out=[$O])"; fi
done
[ "$ALLSILENT" -eq 1 ] && ok "git add/push/pull/checkout/branch: all silent" \
    || no "git add/push/pull/checkout/branch: at least one unexpectedly fired"

# a completely unrelated tool (Edit) -> silent, and fast (no subprocess spawned)
T4C="$TMP/t4c"; mkdir -p "$T4C"
EDIT_JSON='{"session_id":"editcase","cwd":"'"$REPO"'","tool_name":"Edit","tool_input":{"file_path":"x"}}'
START_NS=$(date +%s%N 2>/dev/null || echo 0)
OUT4C="$( run_hook "$EDIT_JSON" "$WITH_RIPWIRE" "$T4C" )"; RC4C=$?
END_NS=$(date +%s%N 2>/dev/null || echo 0)
if [ "$RC4C" -eq 0 ] && [ -z "$OUT4C" ]; then ok "Other tool (Edit): silent"; else no "Other tool (Edit): exit=$RC4C out=[$OUT4C]"; fi
if [ "$START_NS" != "0" ] && [ "$END_NS" != "0" ]; then
    MS=$(( (END_NS - START_NS) / 1000000 ))
    echo "  (Edit-case wall time: ${MS} ms)"
fi

# ── (5) Negative: non-git target dir -> silent even though ripwire is on PATH ──────────────────────
T5="$TMP/t5"; mkdir -p "$T5"
NONGIT_JSON='{"session_id":"nongitcase","cwd":"'"$NONREPO"'","tool_name":"Grep","tool_input":{"pattern":"needle"}}'
OUT5="$( run_hook "$NONGIT_JSON" "$WITH_RIPWIRE" "$T5" )"; RC5=$?
if [ "$RC5" -eq 0 ] && [ -z "$OUT5" ]; then ok "Non-git dir: silent"; else no "Non-git dir: exit=$RC5 out=[$OUT5], expected silent"; fi

# ── (6) Negative: ripwire missing from PATH -> silent even in a git repo ───────────────────────────
T6="$TMP/t6"; mkdir -p "$T6"
NOCTX_JSON='{"session_id":"noctxcase","cwd":"'"$REPO"'","tool_name":"Grep","tool_input":{"pattern":"needle"}}'
OUT6="$( run_hook "$NOCTX_JSON" "$NO_RIPWIRE" "$T6" )"; RC6=$?
if [ "$RC6" -eq 0 ] && [ -z "$OUT6" ]; then ok "ripwire missing: silent"; else no "ripwire missing: exit=$RC6 out=[$OUT6], expected silent"; fi

# ── (7) Different session ids keep independent cooldown state (per-session, not global) ───────────
# OR-chain pattern (P4.2) — see the note at case (1). With nothing on stdout, the row is the proof:
# a second session's FIRST eligible call must read `retired` (its own first sighting), not `dedup`.
T7="$TMP/t7"; mkdir -p "$T7"; L7="$TMP/t7.jsonl"
GREP_JSON_S2='{"session_id":"grepcase2","cwd":"'"$REPO"'","tool_name":"Grep","tool_input":{"pattern":"foo|bar"}}'
OUT7="$( printf '%s' "$GREP_JSON_S2" | env RIPWIRE_METER_LOG="$L7" PATH="$WITH_RIPWIRE" TMPDIR="$T7" bash "$HOOK" )"; RC7=$?
[ "$RC7" -eq 0 ] && [ -z "$OUT7" ] && [ "$( meterrowget "$L7" 1 nudge )" = "retired" ] \
    && ok "New session id: fresh cooldown state, independent of case (1)'s markers" \
    || no "New session id: exit=$RC7 out=[$OUT7] nudge=[$( meterrowget "$L7" 1 nudge )]"

# ── (8) installer: skills/install.sh --hook writes the documented settings.json snippet ────────────
HOOK_HOME="$TMP/hookhome"; mkdir -p "$HOOK_HOME"
INSTOUT1="$( HOME="$HOOK_HOME" bash "$INSTALL" --hook 2>&1 )"; INSTRC1=$?
SETTINGS="$HOOK_HOME/.claude/settings.json"
echo "-- install.sh --hook output --"; echo "$INSTOUT1"
if [ "$INSTRC1" -eq 0 ]; then ok "install.sh --hook: exit 0"; else no "install.sh --hook: exit was $INSTRC1"; fi
if [ -f "$SETTINGS" ]; then ok "install.sh --hook: wrote $SETTINGS"; else no "install.sh --hook: $SETTINGS not created"; fi
if command -v jq >/dev/null 2>&1 && [ -f "$SETTINGS" ]; then
    jq -e --arg cmd "$HOOK" 'any((.hooks.PreToolUse // [])[]?.hooks[]?; .command == $cmd)' "$SETTINGS" >/dev/null 2>&1 \
        && ok "settings.json references hooks/ripwire-nudge.sh" \
        || no "settings.json does not reference the hook script"
    # Re-pinned 2026-09-05 (lane T): the matcher is a whole-name REGEX now. The 2026-09-04 form
    # `Read|Glob|Grep|Bash|mcp__ripwire__` held only exact-list characters, so Claude Code compared
    # `mcp__ripwire__` as a whole tool name and no MCP call ever reached the hook — section (14).
    jq -e '(.hooks.PreToolUse // [])[] | select(.hooks[]?.command | test("ripwire-nudge")) | .matcher == "^(Read|Glob|Grep|Bash|Edit|Write|MultiEdit|NotebookEdit|mcp__ripwire__.*)$"' \
        "$SETTINGS" >/dev/null 2>&1 \
        && ok "settings.json PreToolUse matcher is ^(Read|Glob|Grep|Bash|Edit|Write|MultiEdit|NotebookEdit|mcp__ripwire__.*)\$" || no "settings.json PreToolUse matcher missing/wrong"
    # Read/Glob are load-bearing, not incidental: the whole-file read is the largest token sink in the
    # loop and the one default no skill description can intercept. Assert them by NAME so a future
    # matcher edit that quietly drops them fails here.
    for m in Read Glob Grep Bash Edit Write MultiEdit NotebookEdit; do
        jq -e --arg m "$m" '(.hooks.PreToolUse // [])[] | select(.hooks[]?.command | test("ripwire-nudge")) | .matcher | test($m)' \
            "$SETTINGS" >/dev/null 2>&1 \
            && ok "PreToolUse matcher covers $m" || no "PreToolUse matcher lost $m"
    done
    jq -e '(.hooks.SessionStart // [])[] | select(.hooks[]?.command | test("ripwire-nudge.*--session-start"))' \
        "$SETTINGS" >/dev/null 2>&1 \
        && ok "settings.json registers the SessionStart primer hook" || no "SessionStart primer hook not registered"
fi
printf '%s' "$INSTOUT1" | grep -qi 'will add' && ok "install.sh --hook prints what it will change" \
    || no "install.sh --hook did not announce the change before writing it"

# ── (9) installer idempotency: running --hook twice does not duplicate the entry ───────────────────
INSTOUT2="$( HOME="$HOOK_HOME" bash "$INSTALL" --hook 2>&1 )"; INSTRC2=$?
echo "-- install.sh --hook, 2nd run --"; echo "$INSTOUT2"
if [ "$INSTRC2" -eq 0 ]; then ok "install.sh --hook (2nd run): exit 0"; else no "install.sh --hook (2nd run): exit was $INSTRC2"; fi
if command -v jq >/dev/null 2>&1 && [ -f "$SETTINGS" ]; then
    COUNT="$( jq '[(.hooks.PreToolUse // [])[] | select(.hooks[]?.command | test("ripwire-nudge"))] | length' "$SETTINGS" )"
    [ "$COUNT" = "1" ] && ok "install.sh --hook is idempotent (1 PreToolUse entry after 2 runs)" \
        || no "install.sh --hook duplicated the PreToolUse entry ($COUNT entries after 2 runs)"
    SCOUNT="$( jq '[(.hooks.SessionStart // [])[] | select(.hooks[]?.command | test("ripwire-nudge"))] | length' "$SETTINGS" )"
    [ "$SCOUNT" = "1" ] && ok "install.sh --hook is idempotent (1 SessionStart entry after 2 runs)" \
        || no "install.sh --hook duplicated the SessionStart entry ($SCOUNT entries after 2 runs)"
fi

# ── (10) installer never bundles --hook into default/--codex/--claude runs ─────────────────────────
# Since 2026-12-02 (lane WORKFLOW-DEFAULT) a default Claude install writes ONE settings.json entry, the workflow hook
# (test/workflowhookcheck.sh (D)); this arm pins that none of THIS hook's entries ride along with it, and that the
# opt-out leaves settings.json untouched as before.
DEFAULT_HOME="$TMP/defaulthome"; mkdir -p "$DEFAULT_HOME"
HOME="$DEFAULT_HOME" bash "$INSTALL" >/dev/null 2>&1
if [ -f "$DEFAULT_HOME/.claude/settings.json" ] && grep -q 'ripwire-workflow' "$DEFAULT_HOME/.claude/settings.json"; then
    grep -q 'ripwire-nudge' "$DEFAULT_HOME/.claude/settings.json" \
        && no "default install.sh (no flag) registered the nudge hook — --hook must be opt-in only" \
        || ok "default install.sh (no flag) registers no nudge hook (its one settings.json entry is the workflow hook)"
else
    no "default install.sh (no flag) wrote no workflow entry: the arm above inspected nothing"
fi
OPTOUT_HOME="$TMP/optouthome"; mkdir -p "$OPTOUT_HOME"
HOME="$OPTOUT_HOME" bash "$INSTALL" --no-hook-workflow >/dev/null 2>&1
[ -f "$OPTOUT_HOME/.claude/settings.json" ] \
    && no "install.sh --no-hook-workflow touched settings.json" \
    || ok "install.sh --no-hook-workflow never touches settings.json"

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (11) THE SUBSTITUTION METER (Track B §S2, 2026-08-11)
#
# The hook's second job: one JSONL row per observed tool call, appended to ONE GLOBAL log
# (~/.ripwire/substitution.jsonl) so a session in any repo feeds the same denominator. The unit of
# observation is a TOOL CALL, not a task — the task-success outcome eval is dead on power grounds
# (8.5-26pp MDE floor), and substitution per call is the measurement that survives that arithmetic.
#
# What these arms pin, and why each one is here rather than left to inspection:
#   - a row exists at all, at the DEFAULT global path, lazily created (M1-M3);
#   - the counted call and the nudge are SEPARABLE: nudged/nudge/post_nudge are logged per row, so
#     "the nudge caused the next ripwire call" stays a distinguishable hypothesis (M4-M7);
#   - rtk's rewrite is UNWRAPPED (M8-M9). `rtk grep …` is what the Bash hook actually sees on this
#     machine; a meter that scores it as "not a grep" would report a substitution rate that is pure
#     artifact of another tool's hook;
#   - ripwire's own calls are the NUMERATOR and are never nudged (M10-M12);
#   - the truer denominator: native read/find/awk-search forms, not just Grep/Glob (M13-M15);
#   - ambiguity is LOGGED, never dropped (M16), and out-of-scope calls are not rows (M17);
#   - the A/B toggle exists and is logged NOW, dormant, so phase 2 costs an env var (M19-M20);
#   - and the whole thing is subordinate to the tool call it observes: an unwritable log must cost
#     the hooked command nothing (M21).
# ═══════════════════════════════════════════════════════════════════════════════════════════════════

METERHOME="$TMP/meterhome"; mkdir -p "$METERHOME"
DEFAULT_LOG="$METERHOME/.ripwire/substitution.jsonl"
# M1/M18 are about the meter RESOLVING its own default filename, so they are the two arms that must
# not simply be handed one. Passing $DEFAULTS drops L1's explicit path (an empty value reads as unset
# to the hook) and names the meter home instead, so what those arms exercise is the resolution — but
# inside a sandbox, never against $HOME. The bare-$HOME rung below it is gated separately, by arm I4.
DEFAULTS="RIPWIRE_METER_LOG= RIPWIRE_HOME=$METERHOME/.ripwire"

run_meter()
{
    # run_meter LOGFILE JSON TMPDIRVAL [VAR=VAL ...]  — LOGFILE "" means "use the ~/.ripwire default"
    _l="$1"; _j="$2"; _t="$3"; shift 3
    if [ -n "$_l" ]; then
        printf '%s' "$_j" | env HOME="$METERHOME" RIPWIRE_METER_LOG="$_l" PATH="$WITH_RIPWIRE" TMPDIR="$_t" "$@" bash "$HOOK"
    else
        printf '%s' "$_j" | env HOME="$METERHOME" PATH="$WITH_RIPWIRE" TMPDIR="$_t" "$@" bash "$HOOK"
    fi
}

bashjson() { printf '{"session_id":"%s","cwd":"%s","tool_name":"Bash","tool_input":{"command":"%s"}}' "$1" "$REPO" "$2"; }

# ── M1-M3: a classified call writes one row, at the DEFAULT global path, with the full field set ────
TM1="$TMP/tm1"; mkdir -p "$TM1"
M1_JSON='{"session_id":"meter1","cwd":"'"$REPO"'","tool_name":"Grep","tool_input":{"pattern":"needle"}}'
run_meter "" "$M1_JSON" "$TM1" $DEFAULTS >/dev/null 2>&1; RCM1=$?
echo "-- meter default-path row --"; [ -f "$DEFAULT_LOG" ] && cat "$DEFAULT_LOG"
if [ "$RCM1" -eq 0 ]; then ok "M1 meter: hooked call still exits 0"; else no "M1 meter: exit was $RCM1"; fi
[ "$( meterrows "$DEFAULT_LOG" )" = "1" ] \
    && ok "M1 meter: one row lazily created at <meter home>/substitution.jsonl (the default filename)" \
    || no "M1 meter: expected 1 row at $DEFAULT_LOG, got $( meterrows "$DEFAULT_LOG" )"
M2_MISSING=""
for k in v ts seq session repo tag tool class family nudged nudge post_nudge post_sweep arm detail; do
    val="$( meterrowget "$DEFAULT_LOG" 1 "$k" )"
    case "$val" in ""|"<missing>") M2_MISSING="$M2_MISSING $k" ;; esac
done
# `nudged`/`post_nudge`/`post_sweep` are legitimately 0 and `detail` legitimately empty — by presence
for k in nudged post_nudge post_sweep detail; do
    python3 -c 'import json,sys; d=json.loads(open(sys.argv[1]).readline()); sys.exit(0 if sys.argv[2] in d else 1)' \
        "$DEFAULT_LOG" "$k" 2>/dev/null && M2_MISSING="$( printf '%s' "$M2_MISSING" | sed "s/ $k//" )"
done
[ -z "$M2_MISSING" ] && ok "M2 meter: row carries the full documented field set" \
    || no "M2 meter: row is missing field(s):$M2_MISSING"
[ "$( meterrowget "$DEFAULT_LOG" 1 class )" = "grep" ] && [ "$( meterrowget "$DEFAULT_LOG" 1 family )" = "native" ] \
    && ok "M3 meter: Grep tool classifies as grep/native" \
    || no "M3 meter: Grep tool classified as [$( meterrowget "$DEFAULT_LOG" 1 class )/$( meterrowget "$DEFAULT_LOG" 1 family )]"

# ── M4-M7: the nudge and the count are separable — nudged, dedup, seq, post_nudge ───────────────────
# OR-chain pattern (P4.2, 2026-08-29): a single literal no longer reaches the dedup mechanics at all
# (category is demoted to "" before this block, so the row logs nudge=none, not nudge=fired/dedup) —
# see the note at case (1). This arm is about the dedup/seq/post_nudge MACHINERY, not the grep gate.
TM4="$TMP/tm4"; mkdir -p "$TM4"; L4="$TMP/m4.jsonl"
M4_JSON='{"session_id":"meter4","cwd":"'"$REPO"'","tool_name":"Grep","tool_input":{"pattern":"n|m"}}'
OUTM4="$( run_meter "$L4" "$M4_JSON" "$TM4" )"
[ "$( meterrowget "$L4" 1 nudged )" = "0" ] && [ "$( meterrowget "$L4" 1 nudge )" = "retired" ] && [ -z "$OUTM4" ] \
    && ok "M4 meter: the delivery moment is logged nudged=0 nudge=retired (§RETIRED: recorded, not spoken)" \
    || no "M4 meter: nudged=[$( meterrowget "$L4" 1 nudged )] nudge=[$( meterrowget "$L4" 1 nudge )] out=[${OUTM4:+set}]"
OUTM5="$( run_meter "$L4" "$M4_JSON" "$TM4" )"
[ "$( meterrows "$L4" )" = "2" ] && [ "$( meterrowget "$L4" 2 nudged )" = "0" ] && [ "$( meterrowget "$L4" 2 nudge )" = "dedup" ] && [ -z "$OUTM5" ] \
    && ok "M5 meter: a call inside the cooldown is STILL counted, as nudged=0 nudge=dedup" \
    || no "M5 meter: rows=$( meterrows "$L4" ) nudged=[$( meterrowget "$L4" 2 nudged )] nudge=[$( meterrowget "$L4" 2 nudge )] out=[$OUTM5]"
[ "$( meterrowget "$L4" 1 seq )" = "1" ] && [ "$( meterrowget "$L4" 2 seq )" = "2" ] \
    && ok "M6 meter: seq is monotonic within a session (1,2) — sequences are reconstructable" \
    || no "M6 meter: seq was [$( meterrowget "$L4" 1 seq )] then [$( meterrowget "$L4" 2 seq )]"
[ "$( meterrowget "$L4" 1 post_nudge )" = "0" ] && [ "$( meterrowget "$L4" 2 post_nudge )" = "1" ] \
    && ok "M7 meter: post_nudge separates pre-nudge from post-nudge calls in a session" \
    || no "M7 meter: post_nudge was [$( meterrowget "$L4" 1 post_nudge )] then [$( meterrowget "$L4" 2 post_nudge )]"

# ── M8-M9: the rtk unwrap. `rtk grep …` / `rtk proxy rg …` are what the hook actually sees here ─────
TM8="$TMP/tm8"; mkdir -p "$TM8"; L8="$TMP/m8.jsonl"
run_meter "$L8" "$( bashjson meter8 'rtk grep -rn needle .' )" "$TM8" >/dev/null 2>&1
[ "$( meterrowget "$L8" 1 class )" = "grep" ] \
    && ok "M8 meter: rtk unwrap — 'rtk grep -rn …' classifies as grep" \
    || no "M8 meter: 'rtk grep -rn …' classified as [$( meterrowget "$L8" 1 class )], expected grep"
TM9="$TMP/tm9"; mkdir -p "$TM9"; L9="$TMP/m9.jsonl"
run_meter "$L9" "$( bashjson meter9 'rtk proxy rg needle src/' )" "$TM9" >/dev/null 2>&1
[ "$( meterrowget "$L9" 1 class )" = "grep" ] \
    && ok "M9 meter: rtk unwrap — 'rtk proxy rg …' classifies as grep" \
    || no "M9 meter: 'rtk proxy rg …' classified as [$( meterrowget "$L9" 1 class )], expected grep"

# ── M10-M12: ripwire's own calls are the numerator, and are never nudged ────────────────────────────
TM10="$TMP/tm10"; mkdir -p "$TM10"; L10="$TMP/m10.jsonl"
OUTM10="$( run_meter "$L10" "$( bashjson meter10 'ripwire . --grep=needle' )" "$TM10" )"
[ "$( meterrowget "$L10" 1 class )" = "ripwire-cli" ] && [ "$( meterrowget "$L10" 1 family )" = "ripwire" ] \
    && ok "M10 meter: a ripwire CLI call classifies as ripwire-cli/ripwire (the numerator)" \
    || no "M10 meter: ripwire CLI classified as [$( meterrowget "$L10" 1 class )/$( meterrowget "$L10" 1 family )]"
[ -z "$OUTM10" ] && [ "$( meterrowget "$L10" 1 nudged )" = "0" ] \
    && ok "M11 meter: a ripwire invocation is never nudged (no 'use ripwire' at a ripwire call)" \
    || no "M11 meter: ripwire call was nudged: out=[$OUTM10] nudged=[$( meterrowget "$L10" 1 nudged )]"
TM12="$TMP/tm12"; mkdir -p "$TM12"; L12="$TMP/m12.jsonl"
MCP_JSON='{"session_id":"meter12","cwd":"'"$REPO"'","tool_name":"mcp__ripwire__for","tool_input":{"task":"x"}}'
OUTM12="$( run_meter "$L12" "$MCP_JSON" "$TM12" )"
[ "$( meterrowget "$L12" 1 class )" = "ripwire-mcp" ] && [ -z "$OUTM12" ] \
    && ok "M12 meter: an MCP ripwire verb classifies as ripwire-mcp and is silent" \
    || no "M12 meter: mcp verb classified as [$( meterrowget "$L12" 1 class )] out=[$OUTM12]"

# ── M13-M15: the TRUER denominator — native read/search forms the old hook never looked at ──────────
TM13="$TMP/tm13"; mkdir -p "$TM13"; L13="$TMP/m13.jsonl"
M13BAD=""
i=0
for pair in "cat src/foo.cpp|read" "head -50 src/foo.cpp|read" "tail -n 20 log.txt|read" \
            "find . -name '*.cpp'|find" "ls -R src|find" "awk '/needle/ {print}' f.txt|grep" \
            "git grep needle|grep" "sed -n '1,80p' src/foo.cpp|read"; do
    c="${pair%|*}"; want="${pair#*|}"; i=$(( i + 1 ))
    run_meter "$L13" "$( bashjson "meter13_$i" "$( printf '%s' "$c" | sed 's/"/\\"/g' )" )" "$TM13" >/dev/null 2>&1
    got="$( meterrowget "$L13" "$i" class )"
    [ "$got" = "$want" ] || M13BAD="$M13BAD [$c -> $got, want $want]"
done
[ -z "$M13BAD" ] && ok "M13 meter: native read/search Bash forms classify (cat/head/tail/find/ls -R/awk/git grep/sed -n)" \
    || no "M13 meter: misclassified:$M13BAD"
TM14="$TMP/tm14"; mkdir -p "$TM14"; L14="$TMP/m14.jsonl"
run_meter "$L14" '{"session_id":"meter14","cwd":"'"$REPO"'","tool_name":"Read","tool_input":{"file_path":"src/foo.cpp"}}' "$TM14" >/dev/null 2>&1
run_meter "$L14" '{"session_id":"meter14","cwd":"'"$REPO"'","tool_name":"Glob","tool_input":{"pattern":"**/*.cpp"}}' "$TM14" >/dev/null 2>&1
[ "$( meterrowget "$L14" 1 class )" = "read" ] && [ "$( meterrowget "$L14" 2 class )" = "glob" ] \
    && ok "M14 meter: Read -> read, Glob -> glob" \
    || no "M14 meter: Read/Glob classified as [$( meterrowget "$L14" 1 class )/$( meterrowget "$L14" 2 class )]"
TM15="$TMP/tm15"; mkdir -p "$TM15"; L15="$TMP/m15.jsonl"
run_meter "$L15" "$( bashjson meter15 'git diff HEAD' )" "$TM15" >/dev/null 2>&1
[ "$( meterrowget "$L15" 1 class )" = "git-diff" ] && [ "$( meterrowget "$L15" 1 family )" = "git" ] && [ "$( meterrowget "$L15" 1 nudge )" = "retired" ] \
    && ok "M15 meter: git diff -> git-diff/git, and the retired delivery moment is recorded on the row" \
    || no "M15 meter: git diff row = [$( meterrowget "$L15" 1 class )/$( meterrowget "$L15" 1 family )/nudged=$( meterrowget "$L15" 1 nudged )]"

# ── M16-M17: ambiguity is logged, out-of-scope is not a row ─────────────────────────────────────────
TM16="$TMP/tm16"; mkdir -p "$TM16"; L16="$TMP/m16.jsonl"
# The fixture changed at S2c (2026-08-12) and the reason is the arm's whole point. It used to be
# `for f in *.c; do grep needle $f; done`, which the segment walk now READS — the loop body is a
# grep and calling it ambiguous was the classifier's limitation, not the line's. What must still land
# as `unclassified` is a line whose retrieval is somewhere the walk deliberately does not go: inside
# a command substitution. Keeping the retired fixture would have gated a bug as if it were a
# contract.
run_meter "$L16" "$( bashjson meter16 'echo \"count: $(grep -c needle f.txt)\"' )" "$TM16" >/dev/null 2>&1
[ "$( meterrowget "$L16" 1 class )" = "unclassified" ] \
    && ok "M16 meter: an ambiguous search line is logged as unclassified, never silently dropped" \
    || no "M16 meter: ambiguous line classified as [$( meterrowget "$L16" 1 class )], expected unclassified"
# M17 changed contract at S2b (2026-08-11). `cmake --build` and `git status` used to write no row;
# they now write `build`/`git-misc` rows, because Track B §S4 ranks the absorption queue from the
# command mix an agent ACTUALLY runs and a class that writes no row is one that survey cannot see.
# What must still write no row is a line this meter has no name for at all.
TM17="$TMP/tm17"; mkdir -p "$TM17"; L17="$TMP/m17.jsonl"
run_meter "$L17" "$( bashjson meter17 'npx create-thing --yes' )" "$TM17" >/dev/null 2>&1
run_meter "$L17" "$( bashjson meter17b 'brew upgrade' )" "$TM17" >/dev/null 2>&1
[ "$( meterrows "$L17" )" = "0" ] \
    && ok "M17 meter: a Bash line this meter has no name for still writes no row" \
    || no "M17 meter: unnamed commands wrote $( meterrows "$L17" ) row(s): $( cat "$L17" 2>/dev/null )"

# ── M18: ONE global log across repos, rows tagged by repo ───────────────────────────────────────────
REPO2="$TMP/repo2"; mkdir -p "$REPO2"; git -C "$REPO2" init -q
git -C "$REPO2" config user.email "dev@x.com"; git -C "$REPO2" config user.name "Dev"
TM18="$TMP/tm18"; mkdir -p "$TM18"
run_meter "" '{"session_id":"meter18","cwd":"'"$REPO2"'","tool_name":"Grep","tool_input":{"pattern":"n"}}' "$TM18" $DEFAULTS >/dev/null 2>&1
LASTROW="$( meterrows "$DEFAULT_LOG" )"
[ "$LASTROW" = "2" ] && [ "$( meterrowget "$DEFAULT_LOG" 2 tag )" = "repo2" ] && [ "$( meterrowget "$DEFAULT_LOG" 1 tag )" = "repo" ] \
    && ok "M18 meter: two repos append to the ONE global log, each row tagged by repo" \
    || no "M18 meter: global log has $LASTROW row(s), tags [$( meterrowget "$DEFAULT_LOG" 1 tag )/$( meterrowget "$DEFAULT_LOG" 2 tag )]"

# ── M19-M20: the arm is on every row, and the PreToolUse path is now ARM-INDEPENDENT ───────────────
# §RETIRED (2026-09-02): with both tiers silent in both arms, the PreToolUse path can no longer differ
# by arm — so these arms assert exactly that, plus the two things that did NOT change: the arm is still
# resolved, still recorded on the row, and defaults to treatment (owner 2026-12-07; the auto split from issue #381 until then). The one behaviour the arm does
# separate is the SessionStart primer, gated by A3/A4.
# OR-chain pattern (P4.2, 2026-08-29): a literal `grep -rn needle .` would demote category to "" before
# the arm is consulted, and these arms would pass for the wrong reason (nudge=none).
TM19="$TMP/tm19"; mkdir -p "$TM19"; L19="$TMP/m19.jsonl"
OUTM19="$( run_meter "$L19" "$( bashjson meter19 "grep -rn 'needle|other' ." )" "$TM19" RIPWIRE_METER_ARM=control )"
[ "$( meterrowget "$L19" 1 arm )" = "control" ] && [ "$( meterrowget "$L19" 1 nudged )" = "0" ] \
    && [ "$( meterrowget "$L19" 1 nudge )" = "retired" ] && [ -z "$OUTM19" ] \
    && ok "M19 meter: control arm counts the call, records the delivery moment, and says nothing" \
    || no "M19 meter: arm=[$( meterrowget "$L19" 1 arm )] nudged=[$( meterrowget "$L19" 1 nudged )] nudge=[$( meterrowget "$L19" 1 nudge )] out=[$OUTM19]"
TM20="$TMP/tm20"; mkdir -p "$TM20"; L20="$TMP/m20.jsonl"
OUTM20="$( run_meter "$L20" "$( bashjson meter20 "grep -rn 'needle|other' ." )" "$TM20" )"
# With no env override and no meter.conf the arm is `treatment` (owner 2026-12-07). It was the `auto` split
# from issue #381 until then, which withheld the route and the primer from about half of all sessions.
[ "$( meterrowget "$L20" 1 arm )" = "treatment" ] && [ -z "$OUTM20" ] \
    && [ "$( meterrowget "$L20" 1 nudge )" = "retired" ] \
    && ok "M20 meter: DEFAULT arm is treatment, and the PreToolUse path is silent" \
    || no "M20 meter: default arm=[$( meterrowget "$L20" 1 arm )] want=[treatment] nudge=[$( meterrowget "$L20" 1 nudge )] out=[${OUTM20:+set}]"
# Twins on a session the auto split puts in control (so neither can pass by coincidence): an EXPLICIT auto
# keeps the experiment, and the same session with no override lands in treatment.
M20CSID=""
for _m in meter20c1 meter20c2 meter20c3 meter20c4 meter20c5 meter20c6; do
    _mh="$( printf '%s' "$_m" | cksum | cut -d' ' -f1 )"; [ "$(( _mh % 100 ))" -lt 50 ] && { M20CSID="$_m"; break; }
done
TM20C="$TMP/tm20c"; mkdir -p "$TM20C"; L20C="$TMP/m20c.jsonl"
run_meter "$L20C" "$( bashjson "$M20CSID" "grep -rn 'needle|other' ." )" "$TM20C" RIPWIRE_METER_ARM=auto >/dev/null 2>&1
[ -n "$M20CSID" ] && [ "$( meterrowget "$L20C" 1 arm )" = "control" ] \
    && ok "M20c meter: an explicit RIPWIRE_METER_ARM=auto keeps the split over the treatment default" \
    || no "M20c meter: explicit auto gave arm=[$( meterrowget "$L20C" 1 arm )] for control-side session [$M20CSID]"
TM20D="$TMP/tm20d"; mkdir -p "$TM20D"; L20D="$TMP/m20d.jsonl"
run_meter "$L20D" "$( bashjson "$M20CSID" "grep -rn 'needle|other' ." )" "$TM20D" >/dev/null 2>&1
[ -n "$M20CSID" ] && [ "$( meterrowget "$L20D" 1 arm )" = "treatment" ] \
    && ok "M20d meter: the same control-side session with no override lands in treatment (the default really is treatment)" \
    || no "M20d meter: unconfigured control-side session [$M20CSID] got arm=[$( meterrowget "$L20D" 1 arm )]"
# meter.conf PARSING (issue #381 fix round 1; the same arms as A10-A18 in routehookcheck, for meter_init): a
# final line without a newline is not lost, a CRLF value is not read as treatment, and near-miss values still
# read as treatment. The side the buggy reading would NOT give is used each time. meter_init reads every key
# through the same loop, so the CRLF arm also covers `enabled=` (M20f: `enabled=0\r` still turns counting off).
M20TRT=""
for _m in meter20t1 meter20t2 meter20t3 meter20t4 meter20t5 meter20t6; do
    _mh="$( printf '%s' "$_m" | cksum | cut -d' ' -f1 )"; [ "$(( _mh % 100 ))" -ge 50 ] && { M20TRT="$_m"; break; }
done
meter_conf_arm()   # meter_conf_arm LABEL SESSION CONFBYTES(printf format) WANT
{
    _cd="$TMP/mca_$1"; mkdir -p "$_cd"; printf "$3" >"$_cd/meter.conf"; _cl="$TMP/mca_$1.jsonl"
    run_meter "$_cl" "$( bashjson "$2" "grep -rn 'needle|other' ." )" "$_cd" RIPWIRE_HOME="$_cd" >/dev/null 2>&1
    [ -n "$2" ] && [ "$( meterrowget "$_cl" 1 arm )" = "$4" ] && ok "$1 meter: meter.conf [$3] -> $4" \
        || no "$1 meter: meter.conf [$3] gave arm=[$( meterrowget "$_cl" 1 arm )], want $4 (session [$2])"
}
meter_conf_arm M20e1 "$M20CSID" 'arm=auto' control
meter_conf_arm M20e2 "$M20TRT" 'arm=control' control
meter_conf_arm M20e3 "$M20TRT" 'arm=control\r\n' control
meter_conf_arm M20e4 "$M20CSID" 'arm=auto\r\n' control
meter_conf_arm M20e5 "$M20TRT" 'sweep=0\r\narm=control\r\nenabled=1\r\n' control
meter_conf_arm M20e6 "$M20TRT" 'sweep=0\narm=control' control
meter_conf_arm M20e7 "$M20CSID" 'arm=controlx\n' treatment
meter_conf_arm M20e8 "$M20CSID" 'arm=control\rx\n' treatment
meter_conf_arm M20e9 "$M20CSID" 'arm=auto\n' control
_cd="$TMP/mca_en"; mkdir -p "$_cd"; printf 'enabled=0\r\n' >"$_cd/meter.conf"; _cl="$TMP/mca_en.jsonl"; : >"$_cl"
run_meter "$_cl" "$( bashjson "$M20TRT" "grep -rn 'needle|other' ." )" "$_cd" RIPWIRE_HOME="$_cd" >/dev/null 2>&1
[ ! -s "$_cl" ] && ok "M20f meter: a CRLF meter.conf's enabled=0 turns counting off (the CR is not part of the value)" \
    || no "M20f meter: enabled=0 with a CRLF line still logged: $( cut -c1-120 "$_cl" )"
[ "$OUTM19" = "$OUTM20" ] \
    && ok "M20b meter: control and treatment produce BYTE-IDENTICAL PreToolUse output (both empty)" \
    || no "M20b meter: the arms still differ on the PreToolUse path: control=[$OUTM19] treatment=[$OUTM20]"

# ── M21-M23: the meter is subordinate to the call it observes ───────────────────────────────────────
# OR-chain pattern (P4.2) — same reason as M19/M20: these arms are about the meter's failure-tolerance,
# not the grep gate, and need a nudge-eligible call to prove the nudge survives that failure.
TM21="$TMP/tm21"; mkdir -p "$TM21"
UNWRITABLE="$TMP/unwritable"; mkdir -p "$UNWRITABLE"; chmod 500 "$UNWRITABLE"
OUTM21="$( printf '%s' "$( bashjson meter21 "grep -rn 'needle|other' ." )" \
    | env HOME="$UNWRITABLE" PATH="$WITH_RIPWIRE" TMPDIR="$TM21" bash "$HOOK" )"; RCM21=$?
chmod 700 "$UNWRITABLE"
[ "$RCM21" -eq 0 ] && [ -z "$OUTM21" ] \
    && ok "M21 meter: an unwritable log costs the hooked command nothing (exit 0, no stderr, no stdout)" \
    || no "M21 meter: unwritable log broke the hook: exit=$RCM21 out=[$OUTM21]"
TM22="$TMP/tm22"; mkdir -p "$TM22"; L22="$TMP/m22.jsonl"
OUTM22="$( run_meter "$L22" "$( bashjson meter22 "grep -rn 'needle|other' ." )" "$TM22" RIPWIRE_METER=0 )"; RCM22=$?
[ "$( meterrows "$L22" )" = "0" ] && [ -z "$OUTM22" ] && [ "$RCM22" -eq 0 ] \
    && ok "M22 meter: RIPWIRE_METER=0 opts out of counting and costs the hooked call nothing" \
    || no "M22 meter: opt-out left $( meterrows "$L22" ) row(s), exit=$RCM22 out=[${OUTM22:+set}]"
TM23="$TMP/tm23"; mkdir -p "$TM23"; L23="$TMP/m23.jsonl"
run_meter "$L23" '{"session_id":"meter23","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"grep -rn \"a\\nb\" ."}}' "$TM23" >/dev/null 2>&1
[ "$( meterrows "$L23" )" = "1" ] && [ "$( wc -l <"$L23" | tr -d ' ' )" = "1" ] \
    && ok "M23 meter: one row is exactly one line (JSONL holds for embedded newlines/quotes)" \
    || no "M23 meter: multi-line command produced $( wc -l <"$L23" 2>/dev/null | tr -d ' ' ) line(s)"

# ── M23b: a TMPDIR that does not exist — silent, and the sequence number survives ───────────────────
# Found by hand, then gated: `cmd >>f 2>/dev/null` opens the redirect BEFORE applying 2>/dev/null, so a
# missing directory printed two lines of shell error onto the hooked call's stderr and left seq=0. A
# meter that narrates its own failures into the tool it observes is worse than no meter.
L23B="$TMP/m23b.jsonl"
ERR23B="$TMP/m23b.err"
run_meter "$L23B" "$( bashjson meter23b 'grep -rn needle .' )" "$TMP/does/not/exist" >/dev/null 2>"$ERR23B"
[ ! -s "$ERR23B" ] && ok "M23b meter: a non-existent TMPDIR writes nothing to the hooked call's stderr" \
    || no "M23b meter: stderr leaked: $( cat "$ERR23B" )"
[ "$( meterrowget "$L23B" 1 seq )" = "1" ] \
    && ok "M23b meter: the per-session counter survives a non-existent TMPDIR (seq=1, not 0)" \
    || no "M23b meter: seq was [$( meterrowget "$L23B" 1 seq )] under a missing TMPDIR"

# ── M23c: a quote-bearing command line still yields exactly one valid JSON row ──────────────────────
# jq builds the row when it is on PATH; without it the hook hand-escapes. Either way an embedded quote
# or backslash is the one input that can corrupt a JSONL log, so it is gated directly.
TM23C="$TMP/tm23c"; mkdir -p "$TM23C"; L23C="$TMP/m23c.jsonl"
printf '%s' '{"session_id":"meter23c","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"rtk grep -rn \"a\\\\\"b\" ."}}' \
    | env HOME="$METERHOME" RIPWIRE_METER_LOG="$L23C" PATH="$WITH_RIPWIRE" TMPDIR="$TM23C" bash "$HOOK" >/dev/null 2>&1
[ "$( meterrows "$L23C" )" = "1" ] && [ "$( meterrowget "$L23C" 1 class )" = "grep" ] \
    && ok "M23c meter: a quote-bearing command yields exactly one valid JSON row" \
    || no "M23c meter: rows=$( meterrows "$L23C" ) class=[$( meterrowget "$L23C" 1 class )] — see $L23C"

# ── M24: SessionStart is a countable session boundary ───────────────────────────────────────────────
TM24="$TMP/tm24"; mkdir -p "$TM24"; L24="$TMP/m24.jsonl"
printf '%s' '{"session_id":"meter24","cwd":"'"$REPO"'","source":"startup"}' \
    | env HOME="$METERHOME" RIPWIRE_METER_LOG="$L24" PATH="$WITH_RIPWIRE" TMPDIR="$TM24" bash "$HOOK" --session-start >/dev/null 2>&1
[ "$( meterrowget "$L24" 1 class )" = "session-start" ] && [ "$( meterrowget "$L24" 1 family )" = "meta" ] \
    && ok "M24 meter: SessionStart writes a session-start/meta row (sessions are countable)" \
    || no "M24 meter: session-start row = [$( meterrowget "$L24" 1 class )/$( meterrowget "$L24" 1 family )]"

# ── M25: the installer's matcher makes MCP ripwire verbs visible to the hook ────────────────────────
if command -v jq >/dev/null 2>&1 && [ -f "$SETTINGS" ]; then
    jq -e '(.hooks.PreToolUse // [])[] | select(.hooks[]?.command | test("ripwire-nudge")) | .matcher | test("mcp__ripwire__")' \
        "$SETTINGS" >/dev/null 2>&1 \
        && ok "M25 meter: install.sh --hook matcher covers mcp__ripwire__ (the numerator is observable)" \
        || no "M25 meter: PreToolUse matcher does not cover mcp__ripwire__ — MCP verbs invisible to the meter"
fi

# ── M26-M27: the schema doc and the analysis stub are part of the deliverable, not an afterthought ──
SCHEMADOC="$ROOT/docs/SUBSTITUTION_METER.md"
REPORT="$ROOT/bench/substitution_report.py"
if [ -f "$SCHEMADOC" ]; then
    M26MISS=""
    for needle in 'substitution.jsonl' 'rtk' 'MCP' 'unclassified' 'RIPWIRE_METER_ARM' 'post_nudge'; do
        grep -Fq "$needle" "$SCHEMADOC" || M26MISS="$M26MISS $needle"
    done
    [ -z "$M26MISS" ] && ok "M26 meter: docs/SUBSTITUTION_METER.md documents the schema, rtk unwrap and the MCP disclosure" \
        || no "M26 meter: docs/SUBSTITUTION_METER.md is missing:$M26MISS"
else
    no "M26 meter: docs/SUBSTITUTION_METER.md does not exist"
fi
if [ -f "$REPORT" ]; then
    python3 "$REPORT" "$DEFAULT_LOG" >"$TMP/report.out" 2>&1; RCR=$?
    echo "-- substitution_report.py output --"; cat "$TMP/report.out"
    [ "$RCR" -eq 0 ] && grep -qi 'substitution rate' "$TMP/report.out" \
        && ok "M27 meter: bench/substitution_report.py reads the log and prints a substitution rate" \
        || no "M27 meter: substitution_report.py exit=$RCR (see output above)"
    grep -qiE 'bigram|n-gram|ngram' "$TMP/report.out" \
        && ok "M27b meter: the report prints within-session command-class n-grams (scenario bundles)" \
        || no "M27b meter: the report has no n-gram section"
fi

# ── T1-T11: §5 terminality by verb, pinned on a SYNTHETIC fixture log  (Track T item T0) ────────────
#
# WHY A FIXTURE AND NOT THE GATE'S OWN SINK. Every other meter arm here asserts a property of the
# HOOK, so the hook's own output is the right input. §5 is an ANALYSIS, and an analysis is gated by
# feeding it data whose right answer is known by construction — the sink's contents change with every
# arm anyone adds above, so an assertion against it could only ever be "it did not crash".
#
# The fixture below encodes, by hand, one instance of each thing the metric has to get right:
#
#   - a TERMINAL --for (t-a: the follow-ups are build/git-misc/shell-misc, none of them a sweep);
#   - a NON-TERMINAL --for followed by THREE greps (t-b), so the follow-up recorded is the FIRST one;
#   - a window truncated by the NEXT RIPWIRE CALL (t-a seq4) and by SESSION END (t-a seq6, t-d seq7,
#     t-e seq1) — the empty-window disclosure counts exactly those;
#   - the k=5 EDGE, twice and from both sides (t-f, t-g): five non-sweep calls then a grep is TERMINAL
#     because the grep is out of the window; four then a grep is not. An off-by-one in either
#     direction reds exactly one of that pair, which is the point of gating the edge rather than the
#     middle;
#   - a git-history follow-up (t-b seq8), which counts as a sweep here though it is outside §1's ratio;
#   - an n<10 verb (--grep, n=3) carrying its NOTE row, and an n>=10 verb (--for, n=12) carrying none;
#   - an MCP row, whose verb comes from the tool name rather than from a command line;
#   - the flagless map behind a `cd` prefix and ahead of a pipeline (t-e) — `| grep -n --color foo`
#     must NOT be read as the verb `--color`.
#
# The assertions are on the space-SQUEEZED table rows, so they pin every value the table states while
# leaving column widths free to be laid out for a reader.
TERMLOG="$TMP/terminality.jsonl"
termrow()
{
    # termrow SEQ SESSION TOOL CLASS FAMILY DETAIL [AGENT SURFACE TARGET]
    # Six arguments write a v2 row (the shape every row before 2026-09-05 has, so the FIND fixture
    # keeps proving the report reads them); nine write a v3 row with agent/surface/target for §5b.
    if [ "$#" -ge 9 ]; then
        printf '{"v":3,"ts":"2026-09-05T00:00:00Z","seq":%s,"session":"%s","repo":"/x/repo","tag":"repo","tool":"%s","class":"%s","family":"%s","nudged":0,"nudge":"none","post_nudge":0,"post_sweep":0,"arm":"treatment","detail":"%s","agent":"%s","surface":"%s","target":"%s"}\n' \
            "$1" "$2" "$3" "$4" "$5" "$6" "$7" "$8" "$9" >>"$TERMLOG"
    else
        printf '{"v":2,"ts":"2026-08-12T00:00:00Z","seq":%s,"session":"%s","repo":"/x/repo","tag":"repo","tool":"%s","class":"%s","family":"%s","nudged":0,"nudge":"none","post_nudge":0,"post_sweep":0,"arm":"treatment","detail":"%s"}\n' \
            "$1" "$2" "$3" "$4" "$5" "$6" >>"$TERMLOG"
    fi
}
termrip() { termrow "$1" "$2" Bash ripwire-cli ripwire "$3"; }
termbuild() { termrow "$1" "$2" Bash build other 'cmake --build build -j'; }
termgrep() { termrow "$1" "$2" Grep grep native 'needle'; }
termread() { termrow "$1" "$2" Read read native '/x/repo/a.cpp'; }

: >"$TERMLOG"
# t-a — three TERMINAL --for: non-sweep follow-ups, then a window ended by the next ripwire call, then
#       a window ended by the session.
termrip  1 t-a './build/ripwire . --for=alpha'
termbuild 2 t-a
termrow  3 t-a Bash git-misc git 'git status'
termrip  4 t-a './build/ripwire . --for=beta'
termrow  5 t-a Bash shell-misc other 'ls -la docs/'
termrip  6 t-a './build/ripwire . --for=gamma'
# t-b — the sweep case: --for then THREE greps (first one is the recorded follow-up), --for then one
#       grep, --for then a git-history call.
termrip  1 t-b 'cd /x/repo && ./build/ripwire . --for=delta'
termgrep 2 t-b; termgrep 3 t-b; termgrep 4 t-b
termrip  5 t-b './build/ripwire . --for=epsilon --top-k=3'
termgrep 6 t-b
termrip  7 t-b './build/ripwire . --for=zeta'
termrow  8 t-b Bash git-log git 'git log --oneline -20'
# t-c — the --grep verb (n<10, two read follow-ups) and the MCP verb.
termrip  1 t-c './build/ripwire . --grep=needle'
termread 2 t-c
termrip  3 t-c './build/ripwire . --grep=needle'
termread 4 t-c
termrip  5 t-c './build/ripwire . --grep=needle'
termbuild 6 t-c
termrow  7 t-c mcp__ripwire__for ripwire-mcp ripwire 'rank the parser'
termbuild 8 t-c
termrow  9 t-c mcp__ripwire__for ripwire-mcp ripwire 'rank the ranker'
# t-d — four more TERMINAL --for, which is what lifts --for over the small-n floor.
termrip  1 t-d './build/ripwire . --for=iota'
termbuild 2 t-d
termrip  3 t-d './build/ripwire . --for=kappa'
termrow  4 t-d Bash shell-misc other 'ls -la'
termrip  5 t-d './build/ripwire . --for=lambda'
termrow  6 t-d Bash git-misc git 'git status'
termrip  7 t-d './build/ripwire . --for=mu'
# t-e — the flagless map, behind a cd prefix, ahead of a pipeline carrying flags of its own.
termrip  1 t-e 'cd /x/repo && ./build/ripwire . > /tmp/a 2>&1 | grep -n --color foo'
# t-f/t-g — the k=5 window edge, from both sides. FIVE non-sweep calls put the grep out of the window
#           (terminal); FOUR leave it inside (not terminal).
termrip  1 t-f './build/ripwire . --for=nu'
termbuild 2 t-f; termbuild 3 t-f; termbuild 4 t-f; termbuild 5 t-f; termbuild 6 t-f
termgrep 7 t-f
termrip  1 t-g './build/ripwire . --for=xi'
termbuild 2 t-g; termbuild 3 t-g; termbuild 4 t-g; termbuild 5 t-g
termgrep 6 t-g

if [ -f "$REPORT" ]; then
    python3 "$REPORT" "$TERMLOG" >"$TMP/term.out" 2>&1; RCT=$?
    tr -s ' ' <"$TMP/term.out" >"$TMP/term.sq"
    echo "-- substitution_report.py §5 on the terminality fixture --"
    sed -n '/^5\./,$p' "$TMP/term.out"
    termhas()
    {
        # termhas ARMID EXPECTED-SQUEEZED-LINE DESCRIPTION
        grep -Fqx " $2" "$TMP/term.sq" \
            && ok "$1 terminality: $3" \
            || no "$1 terminality: expected the row [$2] — see $TMP/term.out"
    }
    [ "$RCT" -eq 0 ] && grep -qi 'terminality by verb' "$TMP/term.out" \
        && ok "T1 terminality: the report prints a §5 terminality-by-verb section" \
        || no "T1 terminality: exit=$RCT and/or no §5 section — see $TMP/term.out"
    # The definitions travel WITH the number: a terminality % read without its window rule is a
    # number somebody quotes wrong, so the header is gated, not left to the docs.
    grep -q 'up to the next ripwire call, the session end' "$TMP/term.out" \
        && grep -q 'or 5 calls' "$TMP/term.out" \
        && grep -q 'sweep = find git-diff git-log git-show-stat glob grep read' "$TMP/term.out" \
        && ok "T2 terminality: §5 states its window and its sweep set above the table" \
        || no "T2 terminality: §5 does not state the window/sweep definitions — see $TMP/term.out"
    termhas T3  "--for 12 66.7% grep (3)"     "--for: 12 calls, 8 terminal, first follow-up grep x3"
    termhas T4  "--grep 3 33.3% read (2)"     "--grep: 3 calls, 1 terminal, read x2"
    termhas T5  "mcp:for 2 100.0% (none)"     "an MCP row takes its verb from the tool name"
    termhas T6  "(map) 1 100.0% (none)"       "a flagless run behind cd, ahead of a pipeline, is the map"
    termhas T7  "(all) 18 66.7% grep (3)"     "the (all) row totals every verb"
    termhas T8  "empty windows: 4 of 18 -- the next observed call was another ripwire call, or the" \
                "the empty-window count is disclosed, not folded in silently"
    # n<10 gets a NOTE; n>=10 does not. Three verbs are under the floor (--grep, mcp:for, (map)); --for
    # and (all) are over it. A NOTE on every row would be as useless as a NOTE on none.
    NOTES="$( grep -c 'NOTE: n=. (<10)' "$TMP/term.sq" )"; [ -n "$NOTES" ] || NOTES=0
    [ "$NOTES" -eq 3 ] \
        && ok "T9 terminality: exactly the three n<10 verbs carry a small-n NOTE row" \
        || no "T9 terminality: $NOTES NOTE row(s), expected 3 — see $TMP/term.out"
    # The k=5 edge, asserted as the PAIR. One arm alone passes under an off-by-one in one direction.
    : >"$TMP/term_f.jsonl"; grep -F '"t-f"' "$TERMLOG" >"$TMP/term_f.jsonl"
    : >"$TMP/term_g.jsonl"; grep -F '"t-g"' "$TERMLOG" >"$TMP/term_g.jsonl"
    python3 "$REPORT" "$TMP/term_f.jsonl" 2>&1 | tr -s ' ' | grep -Fqx " --for 1 100.0% (none)" \
        && python3 "$REPORT" "$TMP/term_g.jsonl" 2>&1 | tr -s ' ' | grep -Fqx " --for 1 0.0% grep (1)" \
        && ok "T10 terminality: the k=5 window edge holds from both sides (5 calls out, 4 calls in)" \
        || no "T10 terminality: the window edge is off by one — see $TMP/term_f.jsonl / $TMP/term_g.jsonl"
    python3 "$REPORT" "$TERMLOG" >"$TMP/term2.out" 2>&1
    cmp -s "$TMP/term.out" "$TMP/term2.out" \
        && ok "T11 terminality: two runs over the same log are byte-identical (ties broken by name)" \
        || no "T11 terminality: the report is not deterministic — diff $TMP/term.out $TMP/term2.out"
    # T12: the 200-character `detail` cap, which a REAL log hit on its first reading. A line cut
    # mid-flag must not be filed under the prefix that survived — `--qualit` counted apart from
    # `--quality-delta` splits one verb's n across two rows and understates both. Cut before any flag
    # is a different unknown again: the verb may be one character past the cap.
    TRUNCLOG="$TMP/term_trunc.jsonl"; : >"$TRUNCLOG"
    TERMLOG_MAIN="$TERMLOG"; TERMLOG="$TRUNCLOG"
    THEAD='cd /x/'
    TCUT=0
    for TTAIL in ' && ./build/ripwire . --qualit' ' && ./build/ripwire /x/repo/src'; do
        TCUT=$(( TCUT + 1 ))
        # exactly 200 characters: the cap, reached mid-flag on the first line and mid-path on the second
        TPAD="$( printf '%*s' "$(( 200 - ${#THEAD} - ${#TTAIL} ))" '' | tr ' ' 'a' )"
        termrip 1 "t-cut$TCUT" "${THEAD}${TPAD}${TTAIL}"
    done
    TERMLOG="$TERMLOG_MAIN"
    python3 "$REPORT" "$TRUNCLOG" 2>&1 | tr -s ' ' >"$TMP/trunc.sq"
    grep -Fqx " --qualit... 1 100.0% (none)" "$TMP/trunc.sq" \
        && grep -Fqx " (truncated) 1 100.0% (none)" "$TMP/trunc.sq" \
        && ok "T12 terminality: a detail cut at the 200-char cap is labelled truncated, never filed under the surviving prefix" \
        || no "T12 terminality: the truncation labels are wrong — see $TRUNCLOG and $TMP/trunc.sq"
else
    no "M26 meter: bench/substitution_report.py does not exist"
    no "M27b meter: bench/substitution_report.py does not exist"
    no "T1 terminality: bench/substitution_report.py does not exist"
fi

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (12) §SWEEP — the sweep-escalation nudge, and the widened classifier  (Track B §S2b, 2026-08-12)
#
# WHY THIS SECTION EXISTS. The meter's first 12 hours measured the one-time nudges converting at
# ZERO — 455 fired, substitution after them 0.8%, indistinguishable from before them — while the
# dominant behaviour was the SAME-CLASS SWEEP (grep→grep→grep ×357 as a trigram, read×3 ×187,
# git-diff×3 ×119). The escalation is the falsifiable response: at the Nth call of a class, say the
# EXACT command instead of the verb. Its efficacy verdict is pre-registered in docs/EVALS.md §4 and
# is NOT this gate's business — this gate pins the mechanism's contract, all of which is behaviour a
# reader would otherwise have to take on trust:
#
#   - it fires at N and not before, exactly once per class per session (S1-S4, S10);
#   - the text is PASTE-READY: the grep escalation carries the agent's own patterns inside a runnable
#     --for="…", the read escalation the directory of the file just read (S2, S7, S14) — a nudge that
#     names a verb and an ellipsis is the thing measured not to work;
#   - the escalation is RECORDED (nudge=sweep3 on the firing row, post_sweep=1 after it), because an
#     unmeasurable nudge is one nobody can ever turn off on evidence (S5);
#   - it never blocks, never denies, degrades to silence off its preconditions (S6, S13);
#   - RIPWIRE_SWEEP=0 and the control arm suppress it, and with it suppressed the first two calls are
#     BYTE-IDENTICAL to a run with it on — the feature is additive or it is not shipped (S11-S12);
#   - and the classifier fixtures pin the `cd`-prefix strip that recovered 82.7% of the live log's
#     `unclassified` rows, plus the new non-retrieval classes (C1-C2).
# ═══════════════════════════════════════════════════════════════════════════════════════════════════

sweep_run()
{
    # sweep_run LOGFILE TMPDIRVAL JSON [VAR=VAL ...] -> stdout of the hook
    _l="$1"; _t="$2"; _j="$3"; shift 3
    printf '%s' "$_j" | env HOME="$METERHOME" RIPWIRE_METER_LOG="$_l" PATH="$WITH_RIPWIRE" \
        TMPDIR="$_t" "$@" bash "$HOOK"
}
grepjson() { printf '{"session_id":"%s","cwd":"%s","tool_name":"Grep","tool_input":{"pattern":"%s"}}' "$1" "$REPO" "$2"; }
readjson() { printf '{"session_id":"%s","cwd":"%s","tool_name":"Read","tool_input":{"file_path":"%s"}}' "$1" "$REPO" "$2"; }
globjson() { printf '{"session_id":"%s","cwd":"%s","tool_name":"Glob","tool_input":{"pattern":"%s"}}' "$1" "$REPO" "$2"; }

# ── S1-S6: the grep sweep, RETIRED (2026-09-02). Three calls, ONE escalation moment, recorded and
#    silent. Patterns are single literals on purpose: this is the real-world "same-class sweep of
#    known-literal greps" shape, and the escalation tier still reaches its threshold at the 3rd call
#    even though none of the three passes the base tier's §CEDE gate. That the ESCALATION MOMENT is
#    still identified at exactly call 3 is the whole contract now — the text it used to carry is gone
#    and the arms that asserted `--for="alpha beta gamma"`, the repo-directory interpolation and the
#    per-class message wording went with it, because there is nothing left for them to read.
TS1="$TMP/ts1"; mkdir -p "$TS1"; LS1="$TMP/s1.jsonl"
SW1="$( sweep_run "$LS1" "$TS1" "$( grepjson sweepgrep alpha )" )"
SW2="$( sweep_run "$LS1" "$TS1" "$( grepjson sweepgrep beta )" )"
SW3="$( sweep_run "$LS1" "$TS1" "$( grepjson sweepgrep gamma )" )"; RCS3=$?
SW4="$( sweep_run "$LS1" "$TS1" "$( grepjson sweepgrep delta )" )"

[ -z "$SW1" ] && ok "S1 sweep: call 1 (a single literal) is silent" \
    || no "S1 sweep: call 1 emitted: [$SW1]"
[ -z "$SW2" ] && ok "S3 sweep: call 2 is silent, and is not the escalation moment" \
    || no "S3 sweep: call 2 emitted: [$SW2]"
[ "$( meterrowget "$LS1" 2 nudge )" = "none" ] \
    && ok "S3b sweep: call 2's row says nudge=none (two same-class calls are not a sweep)" \
    || no "S3b sweep: row 2 nudge=[$( meterrowget "$LS1" 2 nudge )], expected none"
[ "$RCS3" -eq 0 ] && [ -z "$SW3" ] && ok "S2 sweep: call 3 is silent (exit 0)" \
    || no "S2 sweep: call 3 exit=$RCS3 out=[$SW3]"
if [ -z "$SW4" ]; then ok "S4 sweep: call 4 is silent too"; else no "S4 sweep: call 4 emitted: [$SW4]"; fi

# ── S5: the escalation MOMENT is on the ROW. Without this the eligibility question — how often was
#    the sweep threshold even reached — cannot be asked at all, and it is the covariate the next
#    instrument's readout needs.
[ "$( meterrowget "$LS1" 3 nudge )" = "retired-sweep" ] && [ "$( meterrowget "$LS1" 3 nudged )" = "0" ] \
    && ok "S5 sweep: the escalation moment is logged nudged=0 nudge=retired-sweep" \
    || no "S5 sweep: row 3 = nudged=[$( meterrowget "$LS1" 3 nudged )] nudge=[$( meterrowget "$LS1" 3 nudge )]"
[ "$( meterrowget "$LS1" 3 post_sweep )" = "0" ] && [ "$( meterrowget "$LS1" 4 post_sweep )" = "1" ] \
    && ok "S5b sweep: post_sweep marks the calls AFTER the escalation moment, not the one at it" \
    || no "S5b sweep: post_sweep was [$( meterrowget "$LS1" 3 post_sweep )] then [$( meterrowget "$LS1" 4 post_sweep )]"
[ "$( meterrows "$LS1" )" = "4" ] \
    && ok "S5c sweep: all four calls are still counted" \
    || no "S5c sweep: expected 4 rows, got $( meterrows "$LS1" )"

# ── S6: NOTHING reaches stdout on any of the four calls, and nothing reaches stderr either. This is
#    the §RETIRED contract stated positively: the PreToolUse path is now a pure instrument.
ERRS6="$TMP/s6.err"; TS6="$TMP/ts6"; mkdir -p "$TS6"
S6BAD=""
for pt in a b c d e; do
    O="$( sweep_run "$TMP/s6.jsonl" "$TS6" "$( grepjson sweepsilent "$pt" )" 2>>"$ERRS6" )"
    [ -z "$O" ] || S6BAD="$S6BAD [$pt: $O]"
done
[ -z "$S6BAD" ] && ok "S6 sweep: five same-class calls, zero bytes of stdout across all of them" \
    || no "S6 sweep: output leaked:$S6BAD"
[ ! -s "$ERRS6" ] && ok "S6b sweep: and nothing on the hooked call's stderr" \
    || no "S6b sweep: stderr leaked: $( cat "$ERRS6" )"

# ── S7-S9: the read, glob and git-history sweeps reach their own escalation moments ────────────────
S79BAD=""
i=0
for spec in "read|/w/proj/src/a.cpp|/w/proj/src/b.cpp|/w/proj/src/c.cpp" \
            "glob|**/*.c|**/*.h|**/*.py"; do
    kind="${spec%%|*}"; rest="${spec#*|}"; i=$(( i + 1 ))
    TS="$TMP/ts7_$i"; mkdir -p "$TS"; LS="$TMP/s7_$i.jsonl"
    n=0
    while [ -n "$rest" ]; do
        arg="${rest%%|*}"; case "$rest" in *"|"*) rest="${rest#*|}" ;; *) rest="" ;; esac
        n=$(( n + 1 ))
        if [ "$kind" = read ]; then J="$( readjson "sweep$kind" "$arg" )"; else J="$( globjson "sweep$kind" "$arg" )"; fi
        O="$( sweep_run "$LS" "$TS" "$J" )"
        [ -z "$O" ] || S79BAD="$S79BAD [$kind call$n emitted]"
    done
    [ "$( meterrowget "$LS" 3 nudge )" = "retired-sweep" ] || S79BAD="$S79BAD [$kind row3=$( meterrowget "$LS" 3 nudge )]"
done
TS9="$TMP/ts9"; mkdir -p "$TS9"; LS9="$TMP/s9.jsonl"
for c in 'git diff HEAD' 'git diff --stat' 'git diff -- src/'; do
    O="$( sweep_run "$LS9" "$TS9" "$( bashjson sweepgit "$c" )" )"
    [ -z "$O" ] || S79BAD="$S79BAD [git-diff emitted]"
done
[ "$( meterrowget "$LS9" 3 nudge )" = "retired-sweep" ] || S79BAD="$S79BAD [git-diff row3=$( meterrowget "$LS9" 3 nudge )]"
[ -z "$S79BAD" ] \
    && ok "S7-S9 sweep: read / glob / git-history sweeps each reach their escalation moment, silently" \
    || no "S7-S9 sweep:$S79BAD"

# ── S10: classes track INDEPENDENTLY — a spent grep escalation must not consume the read tier's ────
TS10="$TMP/ts10"; mkdir -p "$TS10"; LS10="$TMP/s10.jsonl"
for pt in a b c; do sweep_run "$LS10" "$TS10" "$( grepjson sweepboth "$pt" )" >/dev/null; done
for f in /q/x/1.c /q/x/2.c /q/x/3.c; do sweep_run "$LS10" "$TS10" "$( readjson sweepboth "$f" )" >/dev/null; done
[ "$( meterrowget "$LS10" 3 nudge )" = "retired-sweep" ] && [ "$( meterrowget "$LS10" 6 nudge )" = "retired-sweep" ] \
    && ok "S10 sweep: a spent grep escalation does not consume the read escalation slot" \
    || no "S10 sweep: rows 3/6 = [$( meterrowget "$LS10" 3 nudge )]/[$( meterrowget "$LS10" 6 nudge )]"

# ── S12: the off-switches still resolve. RIPWIRE_SWEEP=0 now gates the sweep COUNTERS only, since
#    there is no delivery left to gate — so with it set, the 3rd call must fall through to the base
#    tier's own verdict instead of being named an escalation moment.
TS12="$TMP/ts12"; mkdir -p "$TS12"; LS12="$TMP/s12.jsonl"
for pt in "a|z" "b|z"; do sweep_run "$LS12" "$TS12" "$( grepjson sweepoff "$pt" )" RIPWIRE_SWEEP=0 >/dev/null; done
SW12="$( sweep_run "$LS12" "$TS12" "$( grepjson sweepoff 'c|z' )" RIPWIRE_SWEEP=0 )"
[ -z "$SW12" ] && [ "$( meterrowget "$LS12" 3 nudge )" = "dedup" ] \
    && ok "S12 sweep: RIPWIRE_SWEEP=0 stops the escalation bookkeeping and leaves counting intact" \
    || no "S12 sweep: with RIPWIRE_SWEEP=0 the 3rd call gave out=[$SW12] nudge=[$( meterrowget "$LS12" 3 nudge )]"
TS12B="$TMP/ts12b"; mkdir -p "$TS12B"; LS12B="$TMP/s12b.jsonl"
for pt in a b c; do sweep_run "$LS12B" "$TS12B" "$( grepjson sweepctl "$pt" )" RIPWIRE_METER_ARM=control >/dev/null; done
[ "$( meterrowget "$LS12B" 3 nudge )" = "retired-sweep" ] \
    && ok "S12b sweep: the control arm reaches the SAME escalation moment (the tiers are arm-independent now)" \
    || no "S12b sweep: control-arm 3rd call logged nudge=[$( meterrowget "$LS12B" 3 nudge )]"
TS12C="$TMP/ts12c"; mkdir -p "$TS12C"; LS12C="$TMP/s12c.jsonl"
for pt in "a|z" "b|z" "c|z"; do sweep_run "$LS12C" "$TS12C" "$( grepjson sweepn4 "$pt" )" RIPWIRE_SWEEP_N=4 >/dev/null; done
sweep_run "$LS12C" "$TS12C" "$( grepjson sweepn4 'd|z' )" RIPWIRE_SWEEP_N=4 >/dev/null
[ "$( meterrowget "$LS12C" 3 nudge )" = "dedup" ] && [ "$( meterrowget "$LS12C" 4 nudge )" = "retired-sweep" ] \
    && ok "S12c sweep: RIPWIRE_SWEEP_N=4 moves the threshold to the 4th call" \
    || no "S12c sweep: N=4 gave row3=[$( meterrowget "$LS12C" 3 nudge )] row4=[$( meterrowget "$LS12C" 4 nudge )]"

# ── S13: the sweep path degrades to SILENCE off its preconditions, and never onto stderr ───────────
TS13="$TMP/ts13"; mkdir -p "$TS13"; ERR13="$TMP/s13.err"
S13BAD=""
for pt in a b c; do
    O="$( printf '%s' '{"session_id":"sweepnongit","cwd":"'"$NONREPO"'","tool_name":"Grep","tool_input":{"pattern":"'"$pt"'"}}' \
        | env HOME="$METERHOME" RIPWIRE_METER_LOG="$TMP/s13.jsonl" PATH="$WITH_RIPWIRE" TMPDIR="$TS13" bash "$HOOK" 2>>"$ERR13" )"
    R=$?; [ "$R" -eq 0 ] && [ -z "$O" ] || S13BAD="$S13BAD [nongit:$R:$O]"
done
TS13B="$TMP/ts13b"; mkdir -p "$TS13B"
for pt in a b c; do
    O="$( printf '%s' "$( grepjson sweepnorip "$pt" )" \
        | env HOME="$METERHOME" RIPWIRE_METER_LOG="$TMP/s13b.jsonl" PATH="$NO_RIPWIRE" TMPDIR="$TS13B" bash "$HOOK" 2>>"$ERR13" )"
    R=$?; [ "$R" -eq 0 ] && [ -z "$O" ] || S13BAD="$S13BAD [norip:$R:$O]"
done
[ -z "$S13BAD" ] && ok "S13 sweep: a 3-call sweep in a non-git dir / with no ripwire stays silent, exit 0" \
    || no "S13 sweep: fired or failed off its preconditions:$S13BAD"
# S13c: `gated` needs a call that is base-tier ELIGIBLE and then fails a precondition. A single
# literal is ineligible before gating is ever consulted (§CEDE) and logs `none`, which would make this
# arm pass on a hook that had lost the gating branch entirely.
TS13C="$TMP/ts13c"; mkdir -p "$TS13C"; LS13C="$TMP/s13c.jsonl"
printf '%s' '{"session_id":"gatedcase","cwd":"'"$NONREPO"'","tool_name":"Grep","tool_input":{"pattern":"needle|other"}}' \
    | env HOME="$METERHOME" RIPWIRE_METER_LOG="$LS13C" PATH="$WITH_RIPWIRE" TMPDIR="$TS13C" bash "$HOOK" >/dev/null 2>&1
[ "$( meterrowget "$LS13C" 1 nudge )" = "gated" ] \
    && ok "S13c sweep: an eligible call outside a git repo is still counted, as nudge=gated" \
    || no "S13c sweep: non-git eligible row nudge=[$( meterrowget "$LS13C" 1 nudge )], expected gated"
[ ! -s "$ERR13" ] && ok "S13b sweep: the escalation path writes nothing to the hooked call's stderr" \
    || no "S13b sweep: stderr leaked: $( cat "$ERR13" )"

# ── S14: a Bash grep and the Grep tool are the SAME habit and count toward ONE sweep ───────────────
TS14="$TMP/ts14"; mkdir -p "$TS14"; LS14="$TMP/s14.jsonl"
sweep_run "$LS14" "$TS14" "$( bashjson sweepbash 'grep -rn needleone .' )" >/dev/null
sweep_run "$LS14" "$TS14" "$( bashjson sweepbash 'rg needletwo src/' )" >/dev/null
SW14="$( sweep_run "$LS14" "$TS14" "$( grepjson sweepbash needlethree )" )"
[ -z "$SW14" ] && [ "$( meterrowget "$LS14" 3 nudge )" = "retired-sweep" ] \
    && ok "S14 sweep: Bash grep/rg and the Grep tool count as ONE sweep (mixed shapes, one threshold)" \
    || no "S14 sweep: mixed grep sweep gave out=[$SW14] row3=[$( meterrowget "$LS14" 3 nudge )]"

# ── S15: the §RETIRED contract, asserted against the SCRIPT rather than one payload. A future edit
#    that reintroduces a PreToolUse message would pass every arm above that only reads a row.
#    Comments are stripped first: the file DELIBERATELY keeps the retired mechanism's design record,
#    including the PreToolUse response shape it used to emit, and a naive grep would read the record
#    as the code.
grep -v '^[[:space:]]*#' "$HOOK" | grep -Fq 'hookEventName":"PreToolUse' \
    && no "S15 retired: the hook still contains a live PreToolUse output emitter" \
    || ok "S15 retired: no live PreToolUse output emitter remains in the hook"
grep -v '^[[:space:]]*#' "$HOOK" | grep -Fq 'hookEventName":"SessionStart' \
    && ok "S15b retired: the SessionStart primer emitter is still there (only the nudges were retired)" \
    || no "S15b retired: the SessionStart primer emitter is gone — too much was removed"

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (12c) §CEDE — THE LITERAL-GREP CEDE (P4.2, 2026-08-29), AS AN ELIGIBILITY RULE (§RETIRED 2026-09-02)
#
# Agents correctly drop to `rg`/`grep` for a known-literal hunt (our own docs concede the case), so the
# base tier stopped treating that first call as a nudge moment at all. Since the tier itself was
# retired the rule no longer decides whether anything is SAID — it decides whether the row records a
# base-tier moment, which is what the next instrument compares its own coverage against. The arms
# below are therefore unchanged in what they exercise and changed in what they read: the `nudge` field
# instead of the message. A short single literal must log `none`; an OR-chain or a second `-e` must
# log `retired`. If that ever silently widens, every "how often was the moment reached" number
# computed across the change is wrong and nothing on stdout would have shown it.
# ═══════════════════════════════════════════════════════════════════════════════════════════════════

CEDEBAD=""
i=0
# spec fields are separated by `^`, NOT `|`: the OR-chain cases below carry a literal `|` inside the
# pattern, which is the entire signal under test, and a `|` separator would eat it.
for spec in "P1 Grep-tool single literal^grep^needle^none" \
            "P2 Bash 'grep -rn STR .'^bash^grep -rn needle .^none" \
            "P3 Bash rg \"exact string\"^bash^rg \\\"exact string\\\" .^none" \
            "P4 Grep-tool OR-chain^grep^TODO|FIXME^retired" \
            "P5 Bash rg OR-chain^bash^rg 'foo|bar' .^retired" \
            "P6 Bash rg two -e flags^bash^rg -e foo -e bar .^retired" \
            "P7 Bash rg one -e flag^bash^rg -e needle .^none"; do
    lbl="${spec%%^*}"; rest="${spec#*^}"; kind="${rest%%^*}"; rest="${rest#*^}"
    arg="${rest%^*}"; want="${rest##*^}"; i=$(( i + 1 ))
    TP="$TMP/tp_$i"; mkdir -p "$TP"; LP="$TMP/p_$i.jsonl"
    if [ "$kind" = grep ]; then J="$( grepjson "cede$i" "$arg" )"; else J="$( bashjson "cede$i" "$arg" )"; fi
    O="$( sweep_run "$LP" "$TP" "$J" )"
    got="$( meterrowget "$LP" 1 nudge )"; gc="$( meterrowget "$LP" 1 class )"
    [ -z "$O" ] || CEDEBAD="$CEDEBAD [$lbl emitted output]"
    [ "$got" = "$want" ] || CEDEBAD="$CEDEBAD [$lbl -> nudge=$got, want $want]"
    [ "$gc" = "grep" ] || CEDEBAD="$CEDEBAD [$lbl -> class=$gc, want grep]"
done
[ -z "$CEDEBAD" ] \
    && ok "P1-P7 cede: single literals log nudge=none, OR-chains and multi -e log nudge=retired, all silent" \
    || no "P1-P7 cede:$CEDEBAD"

# P8: the CHAIN case still needs no new code — a literal grep (ineligible) then a Read (eligible),
# same session, independent tiers. Read from the rows, since neither call speaks.
TP8="$TMP/tp8"; mkdir -p "$TP8"; LP8="$TMP/p8.jsonl"
OUTP8G="$( sweep_run "$LP8" "$TP8" "$( grepjson cedechain needle )" )"
OUTP8R="$( sweep_run "$LP8" "$TP8" "$( readjson cedechain src/foo.cpp )" )"
[ -z "$OUTP8G" ] && [ -z "$OUTP8R" ] \
    && [ "$( meterrowget "$LP8" 1 nudge )" = "none" ] && [ "$( meterrowget "$LP8" 2 nudge )" = "retired" ] \
    && ok "P8 cede: grep(ineligible) then read(eligible) — the read tier is reached independently" \
    || no "P8 cede: chain gave rows [$( meterrowget "$LP8" 1 nudge )]/[$( meterrowget "$LP8" 2 nudge )] out=[$OUTP8G][$OUTP8R]"

# ── C1: the `cd`-prefix strip. 816 of the live log's 927 unclassified rows began with `cd <path> &&`
#        — the worktree idiom — and stripping it is what took `unclassified` from 42.9% to 7.4%. ─────
TC1="$TMP/tc1"; mkdir -p "$TC1"; LC1="$TMP/c1.jsonl"
C1BAD=""
i=0
for pair in "cd /w && grep -rn needle .|grep" \
            "cd /w && VAR=y grep -rn needle .|grep" \
            "cd /w && rtk grep -rn needle .|grep" \
            "VAR=1 cd /w && env FOO=2 rg needle src|grep" \
            "cd /w && cd sub && cat x.txt|read" \
            "cd /w && sed -n '1,80p' src/a.cpp|read" \
            "cd /w && ./build/ripwire . --for=x|ripwire-cli" \
            "cd /w && git -C /o diff HEAD|git-diff"; do
    c="${pair%|*}"; want="${pair#*|}"; i=$(( i + 1 ))
    sweep_run "$LC1" "$TC1" "$( bashjson "cdcase_$i" "$( printf '%s' "$c" | sed 's/"/\\"/g' )" )" >/dev/null 2>&1
    got="$( meterrowget "$LC1" "$i" class )"
    [ "$got" = "$want" ] || C1BAD="$C1BAD [$c -> $got, want $want]"
done
[ -z "$C1BAD" ] && ok "C1 classifier: cd/pushd + assignments + rtk strip recursively, in any order" \
    || no "C1 classifier: misclassified:$C1BAD"

# ── C1b: a MULTI-LINE command. jq's @tsv escapes the newline, so without the un-escape the whole
#         line is one token (`/a/b\ngit`) and the row lands as unclassified — 742 rows' worth. ───────
TC1B="$TMP/tc1b"; mkdir -p "$TC1B"; LC1B="$TMP/c1b.jsonl"
printf '%s' '{"session_id":"multiline","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"cd /w\ngit diff HEAD\ngit status"}}' \
    | env HOME="$METERHOME" RIPWIRE_METER_LOG="$LC1B" PATH="$WITH_RIPWIRE" TMPDIR="$TC1B" bash "$HOOK" >/dev/null 2>&1
[ "$( meterrowget "$LC1B" 1 class )" = "git-diff" ] \
    && ok "C1b classifier: a MULTI-LINE 'cd <dir>\\ngit diff' classifies as git-diff, not unclassified" \
    || no "C1b classifier: multi-line command classified as [$( meterrowget "$LC1B" 1 class )]"
[ "$( meterrows "$LC1B" )" = "1" ] \
    && ok "C1c classifier: a multi-line command is still exactly one JSONL row" \
    || no "C1c classifier: multi-line command wrote $( meterrows "$LC1B" ) row(s)"

# ── C2: the non-retrieval classes. Never in the rate (family other/meta/git) — they exist so the S4
#        absorption survey can rank the command mix an agent actually runs. ─────────────────────────
TC2="$TMP/tc2"; mkdir -p "$TC2"; LC2="$TMP/c2.jsonl"
C2BAD=""
i=0
for triple in "cmake --build build -j 8|build|other" \
              "make -j4|build|other" \
              "cargo build --release|build|other" \
              "npm test|gate-run|meta" \
              "python3 test/pargates.py . ./build/ripwire -j 6|gate-run|meta" \
              "bash test/hookcheck.sh|gate-run|meta" \
              "cd /w && ./test/lintcheck.sh|gate-run|meta" \
              "git push origin main|git-remote|git" \
              "git fetch origin|git-remote|git" \
              "gh pr view 31|git-remote|git" \
              "git status --porcelain|git-misc|git" \
              "git add src/ && git commit -q -m x|git-misc|git" \
              "mkdir -p /tmp/x|shell-misc|other" \
              "wc -l a.txt|shell-misc|other" \
              "ls -la docs/|shell-misc|other"; do
    c="${triple%%|*}"; rest="${triple#*|}"; wc_="${rest%|*}"; wf="${rest#*|}"; i=$(( i + 1 ))
    sweep_run "$LC2" "$TC2" "$( bashjson "clscase_$i" "$( printf '%s' "$c" | sed 's/"/\\"/g' )" )" >/dev/null 2>&1
    gc="$( meterrowget "$LC2" "$i" class )"; gf="$( meterrowget "$LC2" "$i" family )"
    [ "$gc" = "$wc_" ] && [ "$gf" = "$wf" ] || C2BAD="$C2BAD [$c -> $gc/$gf, want $wc_/$wf]"
done
[ -z "$C2BAD" ] && ok "C2 classifier: build / gate-run / git-remote / git-misc / shell-misc, with their families" \
    || no "C2 classifier: misclassified:$C2BAD"

# ── C2b: the new classes are counted but NEVER nudged and NEVER swept. A build is not a retrieval. ──
TC2B="$TMP/tc2b"; mkdir -p "$TC2B"; LC2B="$TMP/c2b.jsonl"
C2BBAD=""
for i in 1 2 3 4; do
    O="$( sweep_run "$LC2B" "$TC2B" "$( bashjson buildsweep 'cmake --build build -j 8' )" )"
    [ -z "$O" ] || C2BBAD="$C2BBAD [call$i fired: $O]"
done
[ -z "$C2BBAD" ] && [ "$( meterrows "$LC2B" )" = "4" ] \
    && ok "C2b classifier: four builds in a session are counted and never nudged or escalated" \
    || no "C2b classifier: build calls nudged$C2BBAD (rows=$( meterrows "$LC2B" ))"

# ── C2c: `ls test | grep -i doc` stays unclassified — shell-misc must not destroy grep evidence ─────
TC2C="$TMP/tc2c"; mkdir -p "$TC2C"; LC2C="$TMP/c2c.jsonl"
sweep_run "$LC2C" "$TC2C" "$( bashjson lspipe 'ls test | grep -i doccommand' )" >/dev/null 2>&1
[ "$( meterrowget "$LC2C" 1 class )" = "unclassified" ] \
    && ok "C2c classifier: shell-misc defers to the vocabulary scan (a piped grep keeps its evidence)" \
    || no "C2c classifier: 'ls test | grep …' classified as [$( meterrowget "$LC2C" 1 class )]"

# ── C3: the docs carry the new contract — the schema doc is part of the deliverable ────────────────
if [ -f "$SCHEMADOC" ]; then
    C3MISS=""
    for needle in 'post_sweep' 'RIPWIRE_SWEEP' 'sweep3' 'shell-misc' 'gate-run' 'git-remote' 'cd'; do
        grep -Fq "$needle" "$SCHEMADOC" || C3MISS="$C3MISS $needle"
    done
    [ -z "$C3MISS" ] && ok "C3 docs: SUBSTITUTION_METER.md documents the escalation and the new classes" \
        || no "C3 docs: SUBSTITUTION_METER.md is missing:$C3MISS"
    # §RETIRED (2026-09-02): the retirement is only honest if the schema doc carries the new `nudge`
    # vocabulary AND says what the A/B found. A code change that silently outruns its own schema doc is
    # the exact failure the v1/v2 boundary note exists to prevent.
    C3RMISS=""
    for needle in 'retired-sweep' 'What the A/B found'; do
        grep -Fq "$needle" "$SCHEMADOC" || C3RMISS="$C3RMISS $needle"
    done
    [ -z "$C3RMISS" ] && ok "C3r docs: SUBSTITUTION_METER.md carries the retirement and the new nudge vocabulary" \
        || no "C3r docs: SUBSTITUTION_METER.md is missing:$C3RMISS"
fi
EVALSDOC="$ROOT/docs/EVALS.md"
if [ -f "$EVALSDOC" ]; then
    grep -Fq 'Nudge sweep-escalation efficacy' "$EVALSDOC" && grep -Fq 'post_sweep' "$EVALSDOC" \
        && ok "C3b docs: EVALS.md carries the pre-registered efficacy readout for the escalation" \
        || no "C3b docs: EVALS.md has no sweep-escalation registration — the verdict is unregistered"
    # The registration promised a verdict. A registered band with no resolution is a band nobody paid.
    grep -Fq 'PreToolUse nudge A/B' "$EVALSDOC" \
        && ok "C3c docs: EVALS.md carries the A/B READOUT that resolved that registration" \
        || no "C3c docs: EVALS.md has a registered band with no readout beside it"
fi

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (12b) THE CLASSIFIER-GAP ROUND, and the ARM CONTRACT  (Track B §S2c, 2026-08-12)
#
# WHY THIS SECTION EXISTS. docs/EVALS.md §4 registers the sweep-escalation readout with a secondary
# condition it can fail on: the `unclassified` share must stay under 15%, or the readout was taken
# with a drifting instrument. On the post-isolation-deploy window it was running at roughly a third
# of all rows — the readout was compromised before it could be read. Mining those rows' `detail`
# fields found three structural gaps and one missing class, each pinned below by the shape that
# produced it:
#
#   C4  THE FIRST WORD IS NOT THE COMMAND. `echo "=== x ==="; grep -n E1 f`, `mkdir -p $D; ls -R $D`,
#       `git reset --soft X && ./build/ripwire . --quality-delta` — the classifier read word one and
#       gave up. The last of those is the same undercount-the-numerator failure the v1->v2 `cd` fix
#       was about, one separator further along.
#   C5  A NEWLINE IS A SEPARATOR, NOT A SPACE. The un-escape substituted a space, gluing a multi-line
#       command into one unsplittable segment.
#   C6  THE HEAD DOES NOT ALWAYS JUDGE SEGMENT ONE. The prefix strip eats whole leading segments, so
#       a walk that skips a fixed count re-judges the segment the head already saw and stops there.
#   C7  PIPELINE STAGES ARE NOT COMMANDS THE AGENT CHOSE. `… | head -40` pages another command's
#       output; counting it as a native read inflates the rate's denominator with pagers.
#   C8  A PATH COMPONENT IS NOT A COMMAND WORD. The vocabulary scan fired on `ripwire` inside
#       `/opt/homebrew/share/ripwire/hooks/…`.
#   C9  AN OPAQUE SCRIPT IS NOT A MISSING RULE. `unclassified` means "this table needs a rule" and is
#       read as a bug report; `python3 -c …` needs no rule, it needs a name — `script-run`.
#   C10 `cat > f` IS A WRITE. And a heredoc's body is not a command sequence.
#
# A1-A4 are a different bug in the same file, reproduced live by the E1 lane: THE DORMANT A/B TOGGLE
# WAS BROKEN IN EXACTLY THE CONFIGURATION THAT WILL USE IT. `meter_init` resolved the arm AFTER the
# "no log destination" early return, so a control-arm run with no named log kept the `treatment`
# default and was nudged anyway; and the SessionStart primer — ~1.6 KB, the largest thing this hook
# ever says — never consulted the arm at all. Either one would have made the first real A/B measure
# the nudge it was supposed to be withholding. A control arm that silently does not control is worse
# than none, because the data it produces looks valid.
# ═══════════════════════════════════════════════════════════════════════════════════════════════════

# `@@` separates fixture from expectation below, because these fixtures contain `|` on purpose.
clscase()
{
    # clscase LOG TMPDIR INDEX COMMAND -> classifies one line into LOG, prints nothing
    sweep_run "$1" "$2" "$( bashjson "w_$3" "$( printf '%s' "$4" | sed 's/\\/\\\\/g; s/"/\\"/g' )" )" >/dev/null 2>&1
}

# ── C4: the SEGMENT WALK. The command is in a later sequenced segment than the first. ───────────────
TC4="$TMP/tw1"; mkdir -p "$TC4"; LC4="$TMP/w1.jsonl"
C4BAD=""
i=0
for pair in 'echo "=== docs ==="; grep -n E1 docs/COMMANDS.md@@grep' \
            'mkdir -p /tmp/d; ls -R /tmp/d@@find' \
            'D=/tmp/d; cd /tmp/d && cat notes.txt@@read' \
            'git status --porcelain && git diff --stat@@git-diff' \
            'git fetch origin; git log --oneline -3@@git-log' \
            'git reset -q --soft HEAD~1 && ./build/ripwire . --quality-delta@@ripwire-cli' \
            'bash test/hookcheck.sh > /tmp/hc.out; grep -E "^  FAIL" /tmp/hc.out@@grep' \
            'mkdir -p /tmp/d ; cd /tmp/d ; grep -rn needle .@@grep' \
            'for g in acheck bcheck; do bash test/$g.sh; done@@gate-run' \
            'cmake --build build -j 8 && ls -la build@@build'; do
    c="${pair%%@@*}"; want="${pair#*@@}"; i=$(( i + 1 ))
    clscase "$LC4" "$TC4" "$i" "$c"
    got="$( meterrowget "$LC4" "$i" class )"
    [ "$got" = "$want" ] || C4BAD="$C4BAD [$c -> $got, want $want]"
done
[ -z "$C4BAD" ] \
    && ok "C4 classifier: the segment walk reads the command out of a later ;/&&/|| segment" \
    || no "C4 classifier: misclassified:$C4BAD"

# ── C5: a NEWLINE is a command separator. The multi-line worktree idiom, end to end. ────────────────
TC5="$TMP/tw2"; mkdir -p "$TC5"; LC5="$TMP/w2.jsonl"
printf '%s' '{"session_id":"w2case","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"cd /w\nfor g in acheck bcheck\ndo\n  bash test/$g.sh\ndone"}}' \
    | env HOME="$METERHOME" RIPWIRE_METER_LOG="$LC5" PATH="$WITH_RIPWIRE" TMPDIR="$TC5" bash "$HOOK" >/dev/null 2>&1
[ "$( meterrowget "$LC5" 1 class )" = "gate-run" ] \
    && ok "C5 classifier: a multi-line loop classifies by its BODY (a newline reads as a separator)" \
    || no "C5 classifier: multi-line loop classified as [$( meterrowget "$LC5" 1 class )], want gate-run"

# ── C6: the walk must skip the segment the HEAD judged — not a fixed count of segments ──────────────
# `cd /w &&` is eaten by the prefix strip, so the head's verdict is about segment TWO. A walk that
# blindly skipped segment one would re-judge `bash -n …`, return script-run, and never see the
# ripwire call — silently undercounting the numerator, this instrument's worst failure mode.
TC6="$TMP/tw3"; mkdir -p "$TC6"; LC6="$TMP/w3.jsonl"
clscase "$LC6" "$TC6" 1 'cd /w && bash -n hooks/x.sh && ./build/ripwire . --for=y'
[ "$( meterrowget "$LC6" 1 class )" = "ripwire-cli" ] \
    && ok "C6 classifier: the walk resumes AFTER the head's segment, so a later ripwire call is seen" \
    || no "C6 classifier: got [$( meterrowget "$LC6" 1 class )], want ripwire-cli"

# ── C7: PIPELINE stages are not walked, and pagers are not retrieval ────────────────────────────────
# The pair is the point: `| grep` keeps its evidence (unclassified, per C2c) while `| head` does not
# manufacture a native read. Both errors bias the substitution rate, in opposite directions.
TC7="$TMP/tw4"; mkdir -p "$TC7"; LC7="$TMP/w4.jsonl"
C7BAD=""
i=0
for pair in 'ls docs/ | head -40@@shell-misc' \
            'ls test | grep -i doccommand@@unclassified' \
            'ls -la /tmp/d 2>&1 | head; wc -l /tmp/x@@shell-misc' \
            'cat src/foo.cpp | head -40@@read'; do
    c="${pair%%@@*}"; want="${pair#*@@}"; i=$(( i + 1 ))
    clscase "$LC7" "$TC7" "$i" "$c"
    got="$( meterrowget "$LC7" "$i" class )"
    [ "$got" = "$want" ] || C7BAD="$C7BAD [$c -> $got, want $want]"
done
[ -z "$C7BAD" ] \
    && ok "C7 classifier: a piped pager is not a read, and a piped grep still keeps its evidence" \
    || no "C7 classifier: misclassified:$C7BAD"

# ── C8: a `/` after the word means a PATH COMPONENT, not an invocation ──────────────────────────────
TC8="$TMP/tw5"; mkdir -p "$TC8"; LC8="$TMP/w5.jsonl"
C8BAD=""
i=0
for pair in 'stat -f %m /opt/homebrew/share/ripwire/hooks/x.sh@@shell-misc' \
            'diff -q /opt/homebrew/share/ripwire/hooks/x.sh hooks/x.sh@@shell-misc' \
            'xargs grep needle < filelist@@unclassified'; do
    c="${pair%%@@*}"; want="${pair#*@@}"; i=$(( i + 1 ))
    clscase "$LC8" "$TC8" "$i" "$c"
    got="$( meterrowget "$LC8" "$i" class )"
    [ "$got" = "$want" ] || C8BAD="$C8BAD [$c -> $got, want $want]"
done
[ -z "$C8BAD" ] \
    && ok "C8 classifier: a directory named ripwire is not a ripwire call; xargs grep still is a grep" \
    || no "C8 classifier: misclassified:$C8BAD"

# ── C9: `script-run` — an opaque program gets a NAME, and its text is not walked ────────────────────
TC9="$TMP/tw6"; mkdir -p "$TC9"; LC9="$TMP/w6.jsonl"
C9BAD=""
i=0
for pair in 'python3 -c "import json; print(1)"@@script-run' \
            'python3 bench/substitution_scrub.py /tmp/log.jsonl@@script-run' \
            'bash -n hooks/x.sh@@script-run' \
            'node -e "console.log(1)"@@script-run' \
            'python3 test/pargates.py . ./build/ripwire -j 6@@gate-run'; do
    c="${pair%%@@*}"; want="${pair#*@@}"; i=$(( i + 1 ))
    clscase "$LC9" "$TC9" "$i" "$c"
    got="$( meterrowget "$LC9" "$i" class )"
    [ "$got" = "$want" ] || C9BAD="$C9BAD [$c -> $got, want $want]"
done
[ -z "$C9BAD" ] && [ "$( meterrowget "$LC9" 1 family )" = "other" ] \
    && ok "C9 classifier: script-run names the opaque program, family other (never in the rate)" \
    || no "C9 classifier: misclassified:$C9BAD family=[$( meterrowget "$LC9" 1 family )]"
# an INLINE program's own text is not a command sequence: a `;` inside it must not be walked
TC9B="$TMP/tw6b"; mkdir -p "$TC9B"; LC9B="$TMP/w6b.jsonl"
clscase "$LC9B" "$TC9B" 1 'python3 -c "import os; cat = 1; print(cat)"'
[ "$( meterrowget "$LC9B" 1 class )" = "script-run" ] \
    && ok "C9b classifier: the walk does not descend into an inline program and read its text as shell" \
    || no "C9b classifier: inline program classified as [$( meterrowget "$LC9B" 1 class )], want script-run"
# and like build, a script-run is counted but never nudged or escalated
TC9C="$TMP/tw6c"; mkdir -p "$TC9C"; LC9C="$TMP/w6c.jsonl"
C9CBAD=""
for i in 1 2 3 4; do
    O="$( sweep_run "$LC9C" "$TC9C" "$( bashjson scriptsweep 'python3 -c \"print(1)\"' )" )"
    [ -z "$O" ] || C9CBAD="$C9CBAD [call$i fired]"
done
[ -z "$C9CBAD" ] && [ "$( meterrows "$LC9C" )" = "4" ] \
    && ok "C9c classifier: four script runs are counted and never nudged or escalated" \
    || no "C9c classifier: script-run nudged$C9CBAD (rows=$( meterrows "$LC9C" ))"

# ── C10: `cat >` is a WRITE, and a heredoc body is not a command sequence ────────────────────────────
TC10="$TMP/tw7"; mkdir -p "$TC10"; LC10="$TMP/w7.jsonl"
C10BAD=""
i=0
for pair in 'cat > /tmp/msg.txt@@shell-misc' \
            'cat /tmp/msg.txt@@read' \
            'git add -A && cat > /tmp/msg.txt <<EOF ; fix(x): grep the thing ; EOF@@git-misc'; do
    c="${pair%%@@*}"; want="${pair#*@@}"; i=$(( i + 1 ))
    clscase "$LC10" "$TC10" "$i" "$c"
    got="$( meterrowget "$LC10" "$i" class )"
    [ "$got" = "$want" ] || C10BAD="$C10BAD [$c -> $got, want $want]"
done
[ -z "$C10BAD" ] \
    && ok "C10 classifier: a redirect makes it a write, and a heredoc body is never read as commands" \
    || no "C10 classifier: misclassified:$C10BAD"

# ── A1-A4: THE ARM CONTRACT. The toggle must work in the configuration that will use it. ────────────
# A1 asserts the ONE configuration a real control arm runs in — the arm named, the fixture guard on,
# no destination named — because that is exactly the configuration in which meter_init once silently
# did the opposite of the documented thing.
#
# §RETIRED (2026-09-02): A2's positive control moved. The PreToolUse path is now silent in BOTH arms,
# so "treatment still speaks" cannot be the thing that proves the arm was consulted; A3/A4 carry that
# job alone, on the SessionStart primer, which is the only arm-differentiated behaviour left. The
# OR-chain patterns stay, because A1/A2 still need a base-tier-ELIGIBLE call for their rows to mean
# anything — see the note at case (1).
TA1="$TMP/ta1"; mkdir -p "$TA1"
ARMHOME="$TMP/armhome"; mkdir -p "$ARMHOME"
OUTA1="$( printf '%s' "$( grepjson armcase 'needle|other' )" \
    | env -u RIPWIRE_METER_LOG -u RIPWIRE_HOME HOME="$ARMHOME" RIPWIRE_METER_FIXTURE=1 \
        RIPWIRE_METER_ARM=control PATH="$WITH_RIPWIRE" TMPDIR="$TA1" bash "$HOOK" )"; RCA1=$?
[ "$RCA1" -eq 0 ] && [ -z "$OUTA1" ] \
    && ok "A1 arm: the control arm is silent even with no log destination (the arm resolves first)" \
    || no "A1 arm: control arm emitted ${#OUTA1} byte(s), exit=$RCA1 — meter_init resolved the arm too late"

TA2="$TMP/ta2"; mkdir -p "$TA2"; LA2="$TMP/a2.jsonl"
OUTA2="$( sweep_run "$LA2" "$TA2" "$( grepjson armlog 'needle|other' )" RIPWIRE_METER_ARM=control )"
TA2B="$TMP/ta2b"; mkdir -p "$TA2B"; LA2B="$TMP/a2b.jsonl"
OUTA2B="$( sweep_run "$LA2B" "$TA2B" "$( grepjson armlogt 'needle|other' )" )"
[ -z "$OUTA2" ] && [ "$( meterrowget "$LA2" 1 arm )" = "control" ] && [ -z "$OUTA2B" ] \
    && [ "$( meterrowget "$LA2B" 1 arm )" = "treatment" ] \
    && ok "A2 arm: with a log named, both arms count, record and stay silent on the PreToolUse path" \
    || no "A2 arm: control out=[${OUTA2:+set}] arm=[$( meterrowget "$LA2" 1 arm )]; treatment out=[${OUTA2B:+set}] arm=[$( meterrowget "$LA2B" 1 arm )]"

# A3: the SessionStart primer is a nudge — by a wide margin the largest one — so the control arm does
# not get it. A control arm silent all session that is then handed the whole manual at startup would
# have made the first A/B measure the primer and call it the nudge.
#
# Both arms run against a stub whose `wrap` DOES emit the paste fence. The section's ordinary stub
# prints one word, so the primer would be empty and A3 would pass on a hook that never consulted the
# arm at all — the silence has to be attributable to the arm and to nothing else, which is what A4
# then proves from the other side.
WRAPBIN="$TMP/wrapbin"; mkdir -p "$WRAPBIN"
{
    printf '#!/bin/sh\n'
    printf 'echo "# --- paste into CLAUDE.md ---"\n'
    printf 'echo "ripwire: map before you read."\n'
    printf 'echo "# --- end paste ---"\n'
} >"$WRAPBIN/ripwire"
chmod +x "$WRAPBIN/ripwire"
WRAP_PATH="$WRAPBIN:$PATH"
TA3="$TMP/ta3"; mkdir -p "$TA3"; LA3="$TMP/a3.jsonl"
OUTA3="$( printf '%s' '{"session_id":"armss","cwd":"'"$REPO"'","source":"startup"}' \
    | env HOME="$METERHOME" RIPWIRE_METER_LOG="$LA3" RIPWIRE_METER_FIXTURE=1 RIPWIRE_METER_ARM=control \
        PATH="$WRAP_PATH" TMPDIR="$TA3" bash "$HOOK" --session-start )"; RCA3=$?
[ "$RCA3" -eq 0 ] && [ -z "$OUTA3" ] \
    && ok "A3 arm: the SessionStart primer is suppressed in the control arm" \
    || no "A3 arm: control-arm primer emitted ${#OUTA3} byte(s), exit=$RCA3"
[ "$( meterrowget "$LA3" 1 class )" = "session-start" ] && [ "$( meterrowget "$LA3" 1 arm )" = "control" ] \
    && ok "A3b arm: the control arm is still COUNTED — the session boundary row is written anyway" \
    || no "A3b arm: control session-start row = [$( meterrowget "$LA3" 1 class )/$( meterrowget "$LA3" 1 arm )]"

# A4: the positive control for A3. Suppressing the primer everywhere would pass A3 for the wrong reason.
# The arm is pinned to treatment explicitly: the unconfigured default is the auto split (issue #381), under
# which this session id could land in control; the default itself is asserted by M20/M20d.
TA4="$TMP/ta4"; mkdir -p "$TA4"; LA4="$TMP/a4.jsonl"
OUTA4="$( printf '%s' '{"session_id":"armsst","cwd":"'"$REPO"'","source":"startup"}' \
    | env HOME="$METERHOME" RIPWIRE_METER_LOG="$LA4" RIPWIRE_METER_FIXTURE=1 RIPWIRE_METER_ARM=treatment \
        PATH="$WRAP_PATH" TMPDIR="$TA4" bash "$HOOK" --session-start )"
[ -n "$OUTA4" ] && printf '%s' "$OUTA4" | is_valid_json \
    && ok "A4 arm: the treatment arm still gets the SessionStart primer (A3's positive control)" \
    || no "A4 arm: treatment primer was empty or invalid: [$OUTA4]"

# ── C11: the docs carry the S2c contract ─────────────────────────────────────────────────────────────
if [ -f "$SCHEMADOC" ]; then
    C11MISS=""
    for needle in 'script-run' 'segment' 'pipeline' 'path component'; do
        grep -Fqi "$needle" "$SCHEMADOC" || C11MISS="$C11MISS $needle"
    done
    [ -z "$C11MISS" ] && ok "C11 docs: SUBSTITUTION_METER.md documents the walk, the pipeline rule and script-run" \
        || no "C11 docs: SUBSTITUTION_METER.md is missing:$C11MISS"
fi

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (12d) THE POLL CLASSES AND THE WORKTREE TAG — three instrument defects found while reading the A/B
#
# All three were found by MINING the live log for the 2026-09-02 readout, not by inspection, and each
# one biases a number the readout published:
#
#   PB  ~14% of the window's `grep`-class rows are POLLS, not searches. `grep -c Building <buildlog>`
#       and `grep -q PARGATES_EXIT <taskfile>` are progress polls on a running job; `ps aux | grep
#       "[t]est"` is a liveness check. None of them retrieves content, so none of them can ever be
#       substituted by a ranked map — counting them as native retrieval inflates the denominator with
#       calls the tool is not competing for. They were also NOT evenly distributed across arms, which
#       made the artifact directional. They get `build-poll` / `process-poll`, family `meta`, excluded
#       from the rate exactly like `gate-run`.
#
#   TAG `tag` was the basename of the repo DIRECTORY, so every linked worktree of one repository
#       reported as its own repo (a dozen `.claude/worktrees/<name>` checkouts of ripwire showed up as
#       a dozen "repos"). The per-repo cut is the one that controls for composition, so a per-repo cut
#       that splits one repo into twelve is the cut most damaged by it. `tag` now comes from the
#       repo's git COMMON dir, which a linked worktree shares with its main worktree.
#
# The negative controls are the point of this section: a rule that swallows an ordinary recursive grep
# (PB5), or a tag derivation that folds two genuinely different repos together (TAG2), is worse than
# the defect it fixes.
# ═══════════════════════════════════════════════════════════════════════════════════════════════════

PBBAD=""
i=0
for triple in "grep -c Building /tmp/build.log^build-poll^meta" \
              "grep -c \\\"===\\\" /tmp/gate.log^build-poll^meta" \
              "grep -q PARGATES_EXIT /tmp/task.outp^build-poll^meta" \
              "rg -q needle src/^build-poll^meta" \
              "ps aux | grep \\\"[t]est_thing\\\"^process-poll^meta" \
              "pgrep -f ripwire^process-poll^meta" \
              "grep -rn needle .^grep^native" \
              "grep -C 3 needle file.txt^grep^native" \
              "rg needle src/^grep^native"; do
    c="${triple%%^*}"; rest="${triple#*^}"; wc_="${rest%^*}"; wf="${rest#*^}"; i=$(( i + 1 ))
    TPB="$TMP/tpb_$i"; mkdir -p "$TPB"; LPB="$TMP/pb_$i.jsonl"
    sweep_run "$LPB" "$TPB" "$( bashjson "pollcase_$i" "$c" )" >/dev/null 2>&1
    gc="$( meterrowget "$LPB" 1 class )"; gf="$( meterrowget "$LPB" 1 family )"
    [ "$gc" = "$wc_" ] && [ "$gf" = "$wf" ] || PBBAD="$PBBAD [$c -> $gc/$gf, want $wc_/$wf]"
done
[ -z "$PBBAD" ] \
    && ok "PB1-PB5 classifier: count/quiet greps are build-poll, ps/pgrep are process-poll, real searches unchanged" \
    || no "PB1-PB5 classifier: misclassified:$PBBAD"

# PB6: a poll is not a sweep. Five `grep -c` polls in one session must never reach an escalation
# moment — the class they carry is not in the sweep set, which is the same reason a build never was.
TPB6="$TMP/tpb6"; mkdir -p "$TPB6"; LPB6="$TMP/pb6.jsonl"
PB6BAD=""
for n in 1 2 3 4 5; do
    O="$( sweep_run "$LPB6" "$TPB6" "$( bashjson pollsweep 'grep -c Building /tmp/build.log' )" )"
    [ -z "$O" ] || PB6BAD="$PB6BAD [call$n emitted]"
    case "$( meterrowget "$LPB6" "$n" nudge )" in
        none) ;;
        *) PB6BAD="$PB6BAD [call$n nudge=$( meterrowget "$LPB6" "$n" nudge )]" ;;
    esac
done
[ -z "$PB6BAD" ] && [ "$( meterrows "$LPB6" )" = "5" ] \
    && ok "PB6 classifier: five build polls are counted, never nudge-eligible, never an escalation moment" \
    || no "PB6 classifier:$PB6BAD (rows=$( meterrows "$LPB6" ))"

# ── TAG1-TAG3: `tag` folds a linked worktree into its main worktree, and nothing else ──────────────
# A real `git worktree add`, not a simulation: the whole defect lives in what git reports for a
# checkout whose .git is a FILE pointing at the main repo's common dir.
WTMAIN="$TMP/wtmain"; mkdir -p "$WTMAIN"
git -C "$WTMAIN" init -q
git -C "$WTMAIN" config user.email "dev@x.com"; git -C "$WTMAIN" config user.name "Dev"
printf 'x\n' >"$WTMAIN/f.txt"; git -C "$WTMAIN" add f.txt >/dev/null 2>&1
git -C "$WTMAIN" commit -q -m init >/dev/null 2>&1
WTLINK="$TMP/vibrant-euler-dd516f"
if git -C "$WTMAIN" worktree add -q -b wtbranch "$WTLINK" >/dev/null 2>&1; then
    TW1="$TMP/ttag1"; mkdir -p "$TW1"; LW1="$TMP/tag1.jsonl"
    sweep_run "$LW1" "$TW1" '{"session_id":"wtcase","cwd":"'"$WTLINK"'","tool_name":"Grep","tool_input":{"pattern":"needle"}}' >/dev/null 2>&1
    GOTTAG="$( meterrowget "$LW1" 1 tag )"
    [ "$GOTTAG" = "wtmain" ] \
        && ok "TAG1 tag: a linked worktree reports its MAIN worktree's name (wtmain), not its own dir" \
        || no "TAG1 tag: linked worktree reported tag=[$GOTTAG], expected wtmain"
    # and `repo` still names the worktree the call actually happened in — folding the TAG must not
    # falsify the path, which is the field that says where the row came from.
    GOTREPO="$( meterrowget "$LW1" 1 repo )"
    case "$GOTREPO" in
        *vibrant-euler-dd516f) ok "TAG1b tag: repo= still names the worktree the call happened in" ;;
        *) no "TAG1b tag: repo=[$GOTREPO] — folding the tag must not falsify the path" ;;
    esac
else
    echo "  SKIP  TAG1 (git worktree add unavailable)"
fi
TW2="$TMP/ttag2"; mkdir -p "$TW2"; LW2="$TMP/tag2.jsonl"
sweep_run "$LW2" "$TW2" '{"session_id":"tagplain","cwd":"'"$WTMAIN"'","tool_name":"Grep","tool_input":{"pattern":"needle"}}' >/dev/null 2>&1
[ "$( meterrowget "$LW2" 1 tag )" = "wtmain" ] \
    && ok "TAG2 tag: an ordinary repo still reports its own basename (the negative control)" \
    || no "TAG2 tag: plain repo reported tag=[$( meterrowget "$LW2" 1 tag )], expected wtmain"
TW2B="$TMP/ttag2b"; mkdir -p "$TW2B"; LW2B="$TMP/tag2b.jsonl"
sweep_run "$LW2B" "$TW2B" '{"session_id":"tagsub","cwd":"'"$REPO"'","tool_name":"Grep","tool_input":{"pattern":"needle"}}' >/dev/null 2>&1
[ "$( meterrowget "$LW2B" 1 tag )" = "repo" ] \
    && ok "TAG2b tag: two different repos still get two different tags (no over-folding)" \
    || no "TAG2b tag: second repo reported tag=[$( meterrowget "$LW2B" 1 tag )], expected repo"
TW3="$TMP/ttag3"; mkdir -p "$TW3"; LW3="$TMP/tag3.jsonl"
sweep_run "$LW3" "$TW3" '{"session_id":"tagnonrepo","cwd":"'"$NONREPO"'","tool_name":"Grep","tool_input":{"pattern":"needle"}}' >/dev/null 2>&1
[ "$( meterrowget "$LW3" 1 tag )" = "nonrepo" ] \
    && ok "TAG3 tag: outside a repo the tag still falls back to the directory basename" \
    || no "TAG3 tag: non-repo reported tag=[$( meterrowget "$LW3" 1 tag )], expected nonrepo"
# TAG3b (train20-cr C3, the PreToolUse half): the same non-repo cwd, with the caller exporting GIT_DIR at another
# repository. `git -C "$dir" rev-parse --show-toplevel --git-common-dir` then answers for THAT repository (the cwd
# as its top level, $REPO/.git as its common dir), so the row was tagged `repo` and the call counted as in-repo.
# RED on the hook without meter_set_repo's reset of git's inherited repository-selection variables.
TW3B="$TMP/ttag3b"; mkdir -p "$TW3B"; LW3B="$TMP/tag3b.jsonl"
sweep_run "$LW3B" "$TW3B" '{"session_id":"tagnonrepoenv","cwd":"'"$NONREPO"'","tool_name":"Grep","tool_input":{"pattern":"needle"}}' \
    GIT_DIR="$REPO/.git" >/dev/null 2>&1
[ "$( meterrowget "$LW3B" 1 tag )" = "nonrepo" ] \
    && ok "TAG3b tag: a non-repo cwd with an inherited GIT_DIR still tags as its own basename" \
    || no "TAG3b tag: non-repo cwd with an inherited GIT_DIR reported tag=[$( meterrowget "$LW3B" 1 tag )], expected nonrepo"
# The SessionStart path derives the tag too, and derived it separately — a fix applied to one and not
# the other would split a session's own rows across two tags.
TW4="$TMP/ttag4"; mkdir -p "$TW4"; LW4="$TMP/tag4.jsonl"
if [ -d "$WTLINK" ]; then
    printf '%s' '{"session_id":"tagss","cwd":"'"$WTLINK"'","source":"startup"}' \
        | env HOME="$METERHOME" RIPWIRE_METER_LOG="$LW4" RIPWIRE_METER_FIXTURE=1 \
            PATH="$WITH_RIPWIRE" TMPDIR="$TW4" bash "$HOOK" --session-start >/dev/null 2>&1
    [ "$( meterrowget "$LW4" 1 tag )" = "wtmain" ] \
        && ok "TAG4 tag: the SessionStart row folds the worktree the same way the PreToolUse rows do" \
        || no "TAG4 tag: session-start row tag=[$( meterrowget "$LW4" 1 tag )], expected wtmain"
fi

# ── PB7: the schema doc carries the two new classes and the tag change as a schema note ───────────
if [ -f "$SCHEMADOC" ]; then
    PB7MISS=""
    for needle in 'build-poll' 'process-poll' 'git-common-dir'; do
        grep -Fq "$needle" "$SCHEMADOC" || PB7MISS="$PB7MISS $needle"
    done
    [ -z "$PB7MISS" ] && ok "PB7 docs: SUBSTITUTION_METER.md documents the poll classes and the tag derivation" \
        || no "PB7 docs: SUBSTITUTION_METER.md is missing:$PB7MISS"
fi

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (14) LIVE SHAPE, MATCHER SEMANTICS, NATIVE-EDIT ROWS, ROW SCHEMA v3 AND THE EDIT BAND
#      (terminality round A, 2026-09-05, lane T)
#
# WHY THIS SECTION EXISTS. A live probe on 2026-09-05 (the installed hook shimmed with a stdin tee for
# two tool calls): a REAL `mcp__ripwire__whereis` call from a Claude Code desktop session produced NO
# PreToolUse payload at all under the installed matcher `Read|Glob|Grep|Bash|mcp__ripwire__` — the tee
# saw the Bash and Read calls around it and never the MCP call. The reason is the documented matcher
# contract (code.claude.com/docs/en/hooks, "Matcher patterns"): a matcher made ONLY of letters, digits,
# `_`, `-`, spaces, `,` and `|` is an EXACT-STRING LIST, so `mcp__ripwire__` was compared as a whole
# tool name and matched nothing; only a matcher containing any other character is evaluated as a
# JavaScript regular expression (unanchored, `RegExp.prototype.test`). Every MCP row was therefore
# invisible for as long as the meter has existed — 0 of 51,002 rows on the frozen 2026-09-05 snapshot —
# and the two arms that were supposed to guard it passed for the wrong reason: M12 feeds the hook a
# payload directly (never through the matcher) and M25 greps the matcher for a SUBSTRING.
#
# V1 models the documented contract exactly and evaluates the INSTALLED matcher against whole tool
# names. V2 feeds the real desktop payload shape (every extra key the live payload carries). V3 proves
# a settings.json written by the OLD installer is refreshed to the new matcher by a re-run of --hook.
# V4 pins the new `native-edit` class and the v3 row fields (`agent`, `surface`, `target`). V5 pins the
# target field on the CLI/MCP EDIT verbs. E1-E9 pin §5b of bench/substitution_report.py — the EDIT band
# registered in docs/EVALS.md ("Terminality round A") — on a synthetic fixture whose right answer is
# known by construction, including a MUTATION CONTROL that proves the policy-read column is live.
# ═══════════════════════════════════════════════════════════════════════════════════════════════════

# ── matcher_fires MATCHER NAME... — prints "NAME fires" / "NAME silent" per name, under the DOCUMENTED
#    Claude Code contract: exact-string list when the matcher holds only [A-Za-z0-9_ ,|-], else an
#    unanchored regex. `*`/empty match everything. ──
matcher_fires()
{
    python3 - "$@" <<'PY'
import re, sys
m = sys.argv[1]
names = sys.argv[2:]
if m in ("", "*"):
    fires = lambda n: True
elif re.fullmatch(r"[A-Za-z0-9_\- ,|]*", m):
    alts = [a.strip() for a in re.split(r"[|,]", m)]
    fires = lambda n: n in alts
else:
    rx = re.compile(m)
    fires = lambda n: rx.search(n) is not None
for n in names:
    print("%s %s" % (n, "fires" if fires(n) else "silent"))
PY
}

# ── V1: the INSTALLED Claude matcher fires on every tool the meter needs, and on nothing else ───────
if command -v jq >/dev/null 2>&1 && [ -f "$SETTINGS" ]; then
    INSTMATCH="$( jq -r '(.hooks.PreToolUse // [])[] | select(.hooks[]?.command | test("ripwire-nudge")) | .matcher' "$SETTINGS" | head -n1 )"
    echo "-- installed Claude PreToolUse matcher: [$INSTMATCH] --"
    V1OUT="$( matcher_fires "$INSTMATCH" mcp__ripwire__whereis mcp__ripwire__replace_symbol_body Read Glob Grep Bash Edit Write MultiEdit NotebookEdit Task WebFetch TodoWrite )"
    echo "$V1OUT"
    V1BAD=""
    for n in mcp__ripwire__whereis mcp__ripwire__replace_symbol_body Read Glob Grep Bash Edit Write MultiEdit NotebookEdit; do
        printf '%s\n' "$V1OUT" | grep -qx "$n fires" || V1BAD="$V1BAD $n"
    done
    [ -z "$V1BAD" ] \
        && ok "V1 matcher: the installed matcher, evaluated as Claude Code evaluates it, fires on every metered tool (MCP verbs, Read/Glob/Grep/Bash, the four native edit tools)" \
        || no "V1 matcher: [$INSTMATCH] never fires for:$V1BAD (an exact-string list matches a whole tool name — a prefix matches nothing)"
    V1OVER=""
    for n in Task WebFetch TodoWrite; do
        printf '%s\n' "$V1OUT" | grep -qx "$n silent" || V1OVER="$V1OVER $n"
    done
    [ -z "$V1OVER" ] \
        && ok "V1b matcher: the installed matcher is silent on tools the meter has no rule for (no fork per Task/WebFetch/TodoWrite call)" \
        || no "V1b matcher: [$INSTMATCH] also fires on:$V1OVER — every one of those is a wasted fork per call"
    # The Codex installer writes its own matcher; same contract, same whole-name evaluation.
    CODEXMATCH="$( grep -E '^codexHookMatcher=' "$INSTALL" | head -n1 | sed -E 's/^codexHookMatcher="(.*)"$/\1/' )"
    V1COUT="$( matcher_fires "$CODEXMATCH" mcp__ripwire__whereis Read Glob Grep Bash Edit Write MultiEdit NotebookEdit )"
    V1CBAD=""
    for n in mcp__ripwire__whereis Read Glob Grep Bash Edit Write MultiEdit NotebookEdit; do
        printf '%s\n' "$V1COUT" | grep -qx "$n fires" || V1CBAD="$V1CBAD $n"
    done
    [ -z "$V1CBAD" ] \
        && ok "V1c matcher: the Codex matcher [$CODEXMATCH] fires on the same whole tool names" \
        || no "V1c matcher: the Codex matcher [$CODEXMATCH] never fires for:$V1CBAD"
fi

# ── V2: the LIVE payload shape — every key a real desktop session sends, not the four-key fixture ───
# livejson SESSION TOOL TOOL_INPUT_JSON — the shape captured from a Claude Code desktop session on
# 2026-09-05: session_id, transcript_path, cwd, scratchpad_dir, prompt_id, permission_mode, effort
# (an OBJECT), hook_event_name, tool_name, tool_input, tool_use_id.
livejson()
{
    printf '{"session_id":"%s","transcript_path":"/home/op/.claude/projects/-home-op-repo/%s.jsonl","cwd":"%s","scratchpad_dir":"/private/tmp/claude-501/-home-op-repo/%s/scratchpad","prompt_id":"prompt-%s","permission_mode":"auto","effort":{"level":"high"},"hook_event_name":"PreToolUse","tool_name":"%s","tool_input":%s,"tool_use_id":"toolu_01%s"}' \
        "$1" "$1" "$REPO" "$1" "$1" "$2" "$3" "$1"
}
TV2="$TMP/tv2"; mkdir -p "$TV2"; LV2="$TMP/v2.jsonl"
OUTV2A="$( run_meter "$LV2" "$( livejson live1 Bash '{"command":"grep -rn needle src","description":"search"}' )" "$TV2" )"; RCV2A=$?
OUTV2B="$( run_meter "$LV2" "$( livejson live1 Read '{"file_path":"/x/repo/src/a.cpp","limit":80}' )" "$TV2" )"; RCV2B=$?
OUTV2C="$( run_meter "$LV2" "$( livejson live1 mcp__ripwire__whereis '{"path":"'"$REPO"'","symbol":"meter_log"}' )" "$TV2" )"; RCV2C=$?
OUTV2D="$( run_meter "$LV2" "$( livejson live1 Edit '{"file_path":"/x/repo/src/a.cpp","old_string":"a","new_string":"b"}' )" "$TV2" )"; RCV2D=$?
echo "-- live-shape rows --"; [ -f "$LV2" ] && cat "$LV2"
[ "$RCV2A" -eq 0 ] && [ "$RCV2B" -eq 0 ] && [ "$RCV2C" -eq 0 ] && [ "$RCV2D" -eq 0 ] \
    && [ -z "$OUTV2A$OUTV2B$OUTV2C$OUTV2D" ] \
    && ok "V2 live-shape: Bash, Read, an MCP verb and Edit under the real payload shape all exit 0 and say nothing" \
    || no "V2 live-shape: exits $RCV2A/$RCV2B/$RCV2C/$RCV2D, stdout=[$OUTV2A$OUTV2B$OUTV2C$OUTV2D]"
[ "$( meterrowget "$LV2" 1 class )" = "grep" ] && [ "$( meterrowget "$LV2" 2 class )" = "read" ] \
    && ok "V2a live-shape: the Bash grep and the Read row classify exactly as under the four-key fixture" \
    || no "V2a live-shape: classes [$( meterrowget "$LV2" 1 class )] [$( meterrowget "$LV2" 2 class )], expected grep, read"
[ "$( meterrowget "$LV2" 3 class )" = "ripwire-mcp" ] && [ "$( meterrowget "$LV2" 3 family )" = "ripwire" ] \
    && [ "$( meterrowget "$LV2" 3 tool )" = "mcp__ripwire__whereis" ] \
    && ok "V2b live-shape: mcp__ripwire__whereis writes a ripwire-mcp/ripwire row (the numerator's MCP half exists)" \
    || no "V2b live-shape: MCP row = [$( meterrowget "$LV2" 3 class )/$( meterrowget "$LV2" 3 family )] tool=[$( meterrowget "$LV2" 3 tool )]"
[ "$( meterrowget "$LV2" 3 detail )" = "meter_log" ] && [ "$( meterrowget "$LV2" 3 surface )" = "mcp" ] \
    && ok "V2c live-shape: the MCP row's detail is the symbol argument and its surface is mcp" \
    || no "V2c live-shape: MCP row detail=[$( meterrowget "$LV2" 3 detail )] surface=[$( meterrowget "$LV2" 3 surface )]"
[ "$( meterrowget "$LV2" 4 class )" = "native-edit" ] && [ "$( meterrowget "$LV2" 4 family )" = "edit" ] \
    && [ "$( meterrowget "$LV2" 4 target )" = "/x/repo/src/a.cpp" ] && [ "$( meterrowget "$LV2" 4 nudged )" = "0" ] \
    && [ "$( meterrowget "$LV2" 4 nudge )" = "none" ] \
    && ok "V2d live-shape: Edit writes a native-edit/edit row carrying target=file_path, never nudged" \
    || no "V2d live-shape: Edit row = [$( meterrowget "$LV2" 4 class )/$( meterrowget "$LV2" 4 family )] target=[$( meterrowget "$LV2" 4 target )] nudged=[$( meterrowget "$LV2" 4 nudged )] nudge=[$( meterrowget "$LV2" 4 nudge )]"
V2E_BAD=""
for i in 1 2 3 4; do
    # v4 since §FACTORIAL (2026-11-26) added `primer` and `first_edit`; every v3 field is still on the row.
    [ "$( meterrowget "$LV2" "$i" v )" = "4" ] || V2E_BAD="$V2E_BAD v[$i]=$( meterrowget "$LV2" "$i" v )"
    [ "$( meterrowget "$LV2" "$i" agent )" = "claude" ] || V2E_BAD="$V2E_BAD agent[$i]=$( meterrowget "$LV2" "$i" agent )"
    [ "$( meterrowget "$LV2" "$i" session )" = "live1" ] || V2E_BAD="$V2E_BAD session[$i]=$( meterrowget "$LV2" "$i" session )"
done
[ "$( meterrowget "$LV2" 1 surface )" = "cli" ] && [ "$( meterrowget "$LV2" 2 surface )" = "native" ] \
    && [ "$( meterrowget "$LV2" 4 surface )" = "native" ] || V2E_BAD="$V2E_BAD surface=[$( meterrowget "$LV2" 1 surface )/$( meterrowget "$LV2" 2 surface )/$( meterrowget "$LV2" 4 surface )]"
[ -z "$V2E_BAD" ] \
    && ok "V2e schema v4: every row carries v=4, agent=claude, the live session id, and surface cli/native/mcp" \
    || no "V2e schema v4:$V2E_BAD"
# The other three native edit tools, and NotebookEdit's differently-named path key.
LV2F="$TMP/v2f.jsonl"; TV2F="$TMP/tv2f"; mkdir -p "$TV2F"
run_meter "$LV2F" "$( livejson live2 Write '{"file_path":"/x/repo/docs/new.md","content":"hi"}' )" "$TV2F" >/dev/null 2>&1
run_meter "$LV2F" "$( livejson live2 MultiEdit '{"file_path":"/x/repo/src/b.cpp","edits":[{"old_string":"a","new_string":"b"}]}' )" "$TV2F" >/dev/null 2>&1
run_meter "$LV2F" "$( livejson live2 NotebookEdit '{"notebook_path":"/x/repo/nb.ipynb","new_source":"x"}' )" "$TV2F" >/dev/null 2>&1
[ "$( meterrowget "$LV2F" 1 target )" = "/x/repo/docs/new.md" ] && [ "$( meterrowget "$LV2F" 2 target )" = "/x/repo/src/b.cpp" ] \
    && [ "$( meterrowget "$LV2F" 3 target )" = "/x/repo/nb.ipynb" ] \
    && [ "$( meterrowget "$LV2F" 1 class )$( meterrowget "$LV2F" 2 class )$( meterrowget "$LV2F" 3 class )" = "native-editnative-editnative-edit" ] \
    && ok "V2f native-edit: Write, MultiEdit and NotebookEdit (notebook_path) each write a native-edit row naming the target" \
    || no "V2f native-edit: targets [$( meterrowget "$LV2F" 1 target )] [$( meterrowget "$LV2F" 2 target )] [$( meterrowget "$LV2F" 3 target )]"
# The agent field is the runner's, not a constant: the Codex wrapper names itself through the env.
LV2G="$TMP/v2g.jsonl"; TV2G="$TMP/tv2g"; mkdir -p "$TV2G"
run_meter "$LV2G" "$( livejson live3 Read '{"file_path":"/x/repo/src/a.cpp"}' )" "$TV2G" RIPWIRE_METER_AGENT=codex >/dev/null 2>&1
[ "$( meterrowget "$LV2G" 1 agent )" = "codex" ] \
    && ok "V2g schema v3: RIPWIRE_METER_AGENT names the runner (the Codex wrapper's contract)" \
    || no "V2g schema v3: agent=[$( meterrowget "$LV2G" 1 agent )] under RIPWIRE_METER_AGENT=codex"
grep -q 'RIPWIRE_METER_AGENT' "$ROOT/hooks/ripwire-codex-nudge.sh" \
    && ok "V2h schema v3: hooks/ripwire-codex-nudge.sh sets RIPWIRE_METER_AGENT so Codex rows are attributed" \
    || no "V2h schema v3: hooks/ripwire-codex-nudge.sh never sets RIPWIRE_METER_AGENT — Codex rows would read as claude"

# ── V3: a settings.json carrying the OLD (exact-list) matcher is REFRESHED by a re-run of --hook ────
STALE_HOME="$TMP/stalehome"; mkdir -p "$STALE_HOME/.claude"
printf '{"hooks":{"PreToolUse":[{"matcher":"Read|Glob|Grep|Bash|mcp__ripwire__","hooks":[{"type":"command","command":"%s"}]}],"SessionStart":[{"matcher":"startup|resume|clear","hooks":[{"type":"command","command":"%s --session-start"}]}]}}\n' \
    "$HOOK" "$HOOK" >"$STALE_HOME/.claude/settings.json"
STALEOUT="$( HOME="$STALE_HOME" bash "$INSTALL" --hook 2>&1 )"; STALERC=$?
STALEMATCH="$( jq -r '(.hooks.PreToolUse // [])[] | select(.hooks[]?.command | test("ripwire-nudge")) | .matcher' "$STALE_HOME/.claude/settings.json" 2>/dev/null | head -n1 )"
echo "-- --hook over a stale matcher: [$STALEMATCH] --"; echo "$STALEOUT" | head -n 3
# I2 (V1, wave-1 verifier 2026-09-05): three &&-chained conditions used to share ONE failure message
# that reported only the first two, so the third failing printed two IDENTICAL matcher strings beside a
# FAIL and named no reason:
#     FAIL  V3 refresh: exit=0 matcher after re-run=[Read|Glob|Grep|Bash|mcp__ripwire__] expected [Read|Glob|Grep|Bash|mcp__ripwire__]
# Each condition now names itself and prints what it found against what it expected -- the same class F2
# just fixed for pargates, applied inside the arm.
V3FIRES="$( matcher_fires "$STALEMATCH" mcp__ripwire__whereis )"
if [ "$STALERC" -ne 0 ]; then
    no "V3 refresh: install.sh --hook exited $STALERC (expected 0) over a stale matcher — last line: $( printf '%s' "$STALEOUT" | tail -n 1 )"
elif [ "$STALEMATCH" != "$INSTMATCH" ]; then
    no "V3 refresh: --hook did NOT rewrite the stale entry — matcher after re-run=[$STALEMATCH], expected [$INSTMATCH]"
elif [ "$V3FIRES" != "mcp__ripwire__whereis fires" ]; then
    no "V3 refresh: the matcher was rewritten to [$STALEMATCH] but it does not MATCH a real MCP tool name — matcher_fires said [$V3FIRES], expected [mcp__ripwire__whereis fires] (a matcher made only of [A-Za-z0-9_ ,|-] is an exact-name list, so a bare prefix matches nothing)"
else
    ok "V3 refresh: re-running --hook rewrites the 2026-09-04 exact-list matcher to the current one (an operator who re-runs --hook is repaired)"
fi
STALECOUNT="$( jq '[(.hooks.PreToolUse // [])[] | select(.hooks[]?.command | test("ripwire-nudge"))] | length' "$STALE_HOME/.claude/settings.json" 2>/dev/null )"
[ "$STALECOUNT" = "1" ] \
    && ok "V3b refresh: the refresh edits the entry in place (still exactly one PreToolUse entry)" \
    || no "V3b refresh: $STALECOUNT PreToolUse entries after the refresh"

# ── V5: the TARGET field on the EDIT verbs — CLI (from the command line) and MCP (from tool_input) ──
LV5="$TMP/v5.jsonl"; TV5="$TMP/tv5"; mkdir -p "$TV5"
run_meter "$LV5" "$( bashjson v5a './build/ripwire . --replace-symbol-body=foo --edit-target-file=src/a.cpp --edit-payload=-' )" "$TV5" >/dev/null 2>&1
run_meter "$LV5" "$( bashjson v5a './build/ripwire . --edit-plan=plan.json --apply' )" "$TV5" >/dev/null 2>&1
run_meter "$LV5" "$( bashjson v5a 'ripwire . --insert-after-symbol=bar --edit-target-file=\"src/b b.cpp\" --edit-payload=p.txt --no-post-check' )" "$TV5" >/dev/null 2>&1
run_meter "$LV5" "$( livejson v5a mcp__ripwire__replace_symbol_body '{"path":"'"$REPO"'","symbol":"foo","file":"src/a.cpp","new_body":"int foo(){}","post_check":false}' )" "$TV5" >/dev/null 2>&1
run_meter "$LV5" "$( livejson v5a mcp__ripwire__insert_before_symbol '{"path":"'"$REPO"'","symbol":"bar","text":"// x"}' )" "$TV5" >/dev/null 2>&1
echo "-- edit-target rows --"; [ -f "$LV5" ] && cat "$LV5"
[ "$( meterrowget "$LV5" 1 class )" = "ripwire-cli" ] && [ "$( meterrowget "$LV5" 1 target )" = "src/a.cpp" ] \
    && ok "V5a target: a CLI edit verb records --edit-target-file= as the row's target" \
    || no "V5a target: class=[$( meterrowget "$LV5" 1 class )] target=[$( meterrowget "$LV5" 1 target )]"
[ "$( meterrowget "$LV5" 2 class )" = "ripwire-cli" ] && [ "$( meterrowget "$LV5" 2 target )" = "" ] \
    && ok "V5b target: a CLI edit with no --edit-target-file= records an EMPTY target (the hook cannot know the file a bare name resolves to)" \
    || no "V5b target: class=[$( meterrowget "$LV5" 2 class )] target=[$( meterrowget "$LV5" 2 target )] expected empty"
[ "$( meterrowget "$LV5" 3 target )" = "src/b b.cpp" ] \
    && ok "V5c target: a quoted --edit-target-file= value is recorded unquoted, spaces kept" \
    || no "V5c target: target=[$( meterrowget "$LV5" 3 target )] expected [src/b b.cpp]"
[ "$( meterrowget "$LV5" 4 class )" = "ripwire-mcp" ] && [ "$( meterrowget "$LV5" 4 target )" = "src/a.cpp" ] \
    && [ "$( meterrowget "$LV5" 4 detail )" = "foo post_check=0" ] \
    && ok "V5d target: an MCP edit twin records file= as target, symbol as detail, and a skipped post-check as ' post_check=0'" \
    || no "V5d target: class=[$( meterrowget "$LV5" 4 class )] target=[$( meterrowget "$LV5" 4 target )] detail=[$( meterrowget "$LV5" 4 detail )]"
[ "$( meterrowget "$LV5" 5 target )" = "" ] && [ "$( meterrowget "$LV5" 5 detail )" = "bar" ] \
    && ok "V5e target: an MCP edit twin without file= records an empty target and no post_check suffix" \
    || no "V5e target: target=[$( meterrowget "$LV5" 5 target )] detail=[$( meterrowget "$LV5" 5 detail )]"

# ── E1-E9: §5b, terminality by EDIT verb, pinned on a SYNTHETIC v3 fixture ──────────────────────────
#
# The band's three columns, from docs/EVALS.md ("Terminality round A", EDIT band): (a) policy-read — a
# Read/grep of the edit's TARGET FILE, reported and never counted; (b) sweep — a Read/grep of any OTHER
# file, or a native edit of the SAME target, in the window; (c) redundant-check — an --edit-check /
# edit_check on the same symbol right after an edit whose receipt carried the folded post-check.
# TERMINAL = neither (b) nor (c). Printed per agent and per surface. An edit row that recorded no
# target and was followed by a read cannot be told (a) from (b): it is counted under `unattrib`,
# excluded from terminal%, never folded either way.
#
# The fixture, one session per case so each row of the table is traceable to one line here:
#   e-a  CLI replace, Read of the TARGET, build                -> TERMINAL, policy-read
#   e-b  CLI replace, Read of ANOTHER file                     -> sweep
#   e-c  CLI replace, build, --edit-check on the SAME symbol   -> redundant-check
#   e-d  CLI replace --no-post-check, --edit-check same symbol -> TERMINAL (no folded check to distrust)
#   e-e  CLI insert-after, native Edit of the SAME target      -> sweep
#   e-f  CLI --edit-plan (no target), Read of some file        -> unattrib
#   e-g  CLI --safe-delete, build                              -> TERMINAL
#   e-h  MCP replace (file=src/a.cpp), Read of the target      -> TERMINAL, policy-read
#   e-i  MCP replace, MCP edit_check same symbol               -> redundant-check
#   e-j  MCP insert-before, Grep tool (pattern names no file)  -> sweep
#   e-k  codex CLI replace, build                              -> TERMINAL
#   e-l  codex CLI replace, Read of another file               -> sweep
#   e-m  agent="" CLI replace (target src/m.cpp), build        -> TERMINAL, in its OWN (unknown) bucket
#   e-n  agent="" CLI replace (no target), Read of some file   -> unattrib, same bucket
# e-m/e-n are V1 I3+I4: a v3 row that CARRIES `agent` and leaves it EMPTY is a writer that failed to
# identify itself, and folding it into claude files another runner's rows under Claude Code with no
# trace (bench/substitution_report.py's row_agent used `row.get("agent") or "claude"`, which cannot
# tell an ABSENT v2 field from an EMPTY v3 one). Together they also make one bucket where n=2 and
# decidable=1, which is the I4 case: the small-n NOTE and the column headed `n` must not print two
# different quantities under the same letter.
EDITLOG="$TMP/editband.jsonl"
# v3 rows through the same writer as the FIND fixture (termrow's nine-argument form), into their own log.
editrow() { TERMLOG="$EDITLOG" termrow "$@"; }
ecli()   { editrow "$1" "$2" Bash ripwire-cli ripwire "$3" "${4:-claude}" cli "${5:-}"; }
emcp()   { editrow "$1" "$2" "mcp__ripwire__$3" ripwire-mcp ripwire "$4" claude mcp "${5:-}"; }
eread()  { editrow "$1" "$2" Read read native "$3" "${4:-claude}" native ''; }
ebuild() { editrow "$1" "$2" Bash build other 'cmake --build build -j' "${3:-claude}" cli ''; }
: >"$EDITLOG"
ecli   1 e-a './build/ripwire . --replace-symbol-body=foo --edit-target-file=src/a.cpp --edit-payload=-' claude src/a.cpp
eread  2 e-a '/x/repo/src/a.cpp'
ebuild 3 e-a
ecli   1 e-b './build/ripwire . --replace-symbol-body=bar --edit-target-file=src/b.cpp --edit-payload=-' claude src/b.cpp
eread  2 e-b '/x/repo/src/other.cpp'
ecli   1 e-c './build/ripwire . --replace-symbol-body=baz --edit-target-file=src/c.cpp --edit-payload=-' claude src/c.cpp
ebuild 2 e-c
ecli   3 e-c './build/ripwire . --edit-check=baz'
ecli   1 e-d './build/ripwire . --replace-symbol-body=qux --edit-target-file=src/d.cpp --edit-payload=- --no-post-check' claude src/d.cpp
ecli   2 e-d './build/ripwire . --edit-check=src/d.cpp:qux'
ecli   1 e-e './build/ripwire . --insert-after-symbol=foo --edit-target-file=src/a.cpp --edit-payload=-' claude src/a.cpp
editrow 2 e-e Edit native-edit edit '/x/repo/src/a.cpp' claude native '/x/repo/src/a.cpp'
ecli   1 e-f './build/ripwire . --edit-plan=plan.json --apply' claude ''
eread  2 e-f '/x/repo/src/z.cpp'
ecli   1 e-g './build/ripwire . --safe-delete=dead' claude ''
ebuild 2 e-g
emcp   1 e-h replace_symbol_body 'foo' src/a.cpp
eread  2 e-h '/x/repo/src/a.cpp'
emcp   1 e-i replace_symbol_body 'bar' src/b.cpp
emcp   2 e-i edit_check 'bar'
emcp   1 e-j insert_before_symbol 'foo' src/a.cpp
editrow 2 e-j Grep grep native 'needle' claude native ''
ecli   1 e-k 'ripwire . --replace-symbol-body=foo --edit-target-file=src/a.cpp --edit-payload=-' codex src/a.cpp
ebuild 2 e-k codex
ecli   1 e-l 'ripwire . --replace-symbol-body=bar --edit-target-file=src/b.cpp --edit-payload=-' codex src/b.cpp
eread  2 e-l '/x/repo/src/other.cpp' codex
# agent="" — passed through termrow's nine-argument form, which writes the field EMPTY rather than
# omitting it (ecli/eread/ebuild all default an empty argument back to claude, which is the fold itself)
editrow 1 e-m Bash ripwire-cli ripwire './build/ripwire . --replace-symbol-body=zed --edit-target-file=src/m.cpp --edit-payload=-' '' cli src/m.cpp
editrow 2 e-m Bash build other 'cmake --build build -j' '' cli ''
editrow 1 e-n Bash ripwire-cli ripwire './build/ripwire . --replace-symbol-body=zee --edit-payload=-' '' cli ''
editrow 2 e-n Read read native '/x/repo/src/q.cpp' '' native ''

if [ -f "$REPORT" ]; then
    python3 "$REPORT" "$EDITLOG" >"$TMP/edit.out" 2>&1; RCE=$?
    tr -s ' ' <"$TMP/edit.out" >"$TMP/edit.sq"
    echo "-- substitution_report.py §5b on the EDIT-band fixture --"
    sed -n '/^5b\./,$p' "$TMP/edit.out"
    edithas()
    {
        # edithas ARMID EXPECTED-SQUEEZED-LINE DESCRIPTION
        grep -Fqx " $2" "$TMP/edit.sq" \
            && ok "$1 edit-band: $3" \
            || no "$1 edit-band: expected the row [$2] — see $TMP/edit.out"
    }
    [ "$RCE" -eq 0 ] && grep -qi 'terminality by EDIT verb' "$TMP/edit.out" \
        && ok "E1 edit-band: the report prints a §5b terminality-by-EDIT-verb section" \
        || no "E1 edit-band: exit=$RCE and/or no §5b section — see $TMP/edit.out"
    # The three columns are DEFINED above the table, by name, so a percentage is never read without them.
    grep -q 'policy-read' "$TMP/edit.out" && grep -q 'redundant-check' "$TMP/edit.out" \
        && grep -qi 'never counted' "$TMP/edit.out" && grep -q 'unattrib' "$TMP/edit.out" \
        && ok "E2 edit-band: §5b defines policy-read (never counted), sweep, redundant-check and unattrib above the table" \
        || no "E2 edit-band: §5b does not define its columns — see $TMP/edit.out"
    grep -q 'agent=claude surface=cli' "$TMP/edit.out" && grep -q 'agent=claude surface=mcp' "$TMP/edit.out" \
        && grep -q 'agent=codex surface=cli' "$TMP/edit.out" \
        && ok "E3 edit-band: the table is printed per agent and per surface (claude/cli, claude/mcp, codex/cli)" \
        || no "E3 edit-band: missing an agent/surface block — see $TMP/edit.out"
    # claude/cli: --replace-symbol-body n=4 -> e-a terminal (policy-read), e-b sweep, e-c redundant, e-d terminal.
    edithas E4 "--replace-symbol-body 4 50.0% 1 1 1 0" \
        "claude/cli --replace-symbol-body: 4 calls, 2 terminal, policy-read 1 (reported, not counted), sweep 1, redundant-check 1"
    edithas E5 "--insert-after-symbol 1 0.0% 0 1 0 0" \
        "a native Edit of the SAME target inside the window is a sweep"
    edithas E6 "--edit-plan 1 n/a 0 0 0 1" \
        "an edit with no recorded target followed by a read is unattrib, excluded from terminal% (n/a), never folded"
    edithas E6b "--safe-delete 1 100.0% 0 0 0 0" "--safe-delete followed by a build is terminal"
    # claude/mcp: replace n=2 -> e-h terminal (policy-read), e-i redundant; insert-before -> e-j sweep.
    edithas E7 "mcp:replace_symbol_body 2 50.0% 1 0 1 0" \
        "claude/mcp replace_symbol_body: a Read of file= is policy-read; an edit_check on the same symbol is redundant"
    edithas E7b "mcp:insert_before_symbol 1 0.0% 0 1 0 0" "a Grep-tool call (pattern only, names no file) is a sweep"
    # codex/cli: n=2 -> e-k terminal, e-l sweep.
    edithas E8 "--replace-symbol-body 2 50.0% 0 1 0 0" "codex/cli --replace-symbol-body: 2 calls, 1 terminal, 1 sweep"
    # E10 (V1 I3): an EMPTY agent on a v3 row is its OWN bucket, never folded into claude. Two proofs,
    # because either alone can pass for the wrong reason: the (unknown) block exists, AND claude/cli's
    # --replace-symbol-body is still n=4 (a fold would have made it 6).
    if grep -q 'agent=(unknown) surface=cli' "$TMP/edit.out"; then
        edithas E10 "--replace-symbol-body 2 100.0% 0 0 0 1" \
            "an EMPTY agent= on a v3 row gets its own (unknown) bucket (n=2: e-m terminal, e-n unattrib)"
    else
        no "E10 edit-band: no 'agent=(unknown) surface=cli' block — a v3 row with agent=\"\" was folded into another runner's bucket; see $TMP/edit.out"
    fi
    grep -Fqx " --replace-symbol-body 4 50.0% 1 1 1 0" "$TMP/edit.sq" \
        && ok "E10b edit-band: claude/cli --replace-symbol-body is still n=4 — the two agent=\"\" rows did NOT fold into claude" \
        || no "E10b edit-band: claude/cli --replace-symbol-body moved — the empty-agent rows were folded in; see $TMP/edit.out"
    # E11 (V1 I4): the small-n NOTE prints the SAME n the row above it prints, and names the decidable
    # subset separately. The (unknown) block is the case that separates them: n=2, decidable=1.
    grep -Fq 'NOTE: n=2 (1 decidable, unattrib 1) is under the 10-call bar' "$TMP/edit.out" \
        && ok "E11 edit-band: the small-n NOTE reports n=2 — the same n its own row prints — and names the 1 decidable call separately" \
        || no "E11 edit-band: the NOTE and the n column still disagree — $( grep -m1 'NOTE: n=' "$TMP/edit.out" )"
    # E9: THE MUTATION CONTROL. Move e-a's policy Read to another file: the row it feeds must change
    # (policy-read 1->0, sweep 1->2, terminal 50.0%->25.0%). A column that never moves is not a column.
    sed '/"session":"e-a".*"tool":"Read"/ s#"detail":"/x/repo/src/a.cpp"#"detail":"/x/repo/src/zzz.cpp"#' "$EDITLOG" >"$TMP/editmut.jsonl"
    python3 "$REPORT" "$TMP/editmut.jsonl" 2>&1 | tr -s ' ' >"$TMP/editmut.sq"
    grep -Fqx " --replace-symbol-body 4 25.0% 0 2 1 0" "$TMP/editmut.sq" \
        && ok "E9 edit-band: MUTATION CONTROL — re-pointing the policy Read at another file moves the row (50.0% -> 25.0%, policy-read 1 -> 0, sweep 1 -> 2): the column is live" \
        || no "E9 edit-band: the mutated fixture did not move the row — see $TMP/editmut.sq"
fi

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (15) NO PERMISSION DECISION FROM ANY ADVISORY HOOK — every hook under hooks/, every mode, every arm
#
# In Claude Code a PreToolUse `permissionDecision:"allow"` SKIPS the user's permission prompt, and the legacy
# top-level `decision:"approve"` does the same. An advisory hook that answers either one does not add context to a
# tool call: it approves it. hooks/ripwire-claude-toolroute.sh did exactly that from 2026-09-03 until lane
# HOOK-NOALLOW (11-26) — its treatment arm returned "allow" beside its additionalContext, so a recursive grep, or a
# compound Bash command whose FIRST segment was one (`grep -rn X src/ && <anything>`), ran without the prompt the
# user had configured. Exit 2 is the other way a PreToolUse hook takes the decision away (it blocks), so it is
# asserted here too.
#
# THE ONE EXCEPTION is hooks/ripwire-codex-legend-seen.sh: Codex needs permissionDecision:"allow" beside an
# updatedInput for a rewritten command to apply. The adapter answers it only when the whole Bash command is one simple
# ripwire command and refuses shell control/expansion characters outright. test/legendseenportcheck.sh gates both
# sides, including `ripwire . && touch x`; this sweep has no stateful rewritten Codex call, so PD1 stays decision-free.
#
# THE SWEEP. Every executable hooks/*.sh, with no argument and with each `--mode` the file itself compares "${1:-}"
# against (a wrapper that forwards "$@" to a sibling inherits the sibling's modes), under the meter arms treatment,
# control and unset (the installed `auto` default), fed one payload per event shape the hooks are wired to — the
# compound-Bash case included. Each run gets its own session id, so no dedup marker or per-session cap can silence a
# later run and turn an arm vacuous. The sweep is fed through a REAL ripwire when one is built (toolroute's --expand
# resolution and the SessionStart blurb need it) and through the stub otherwise.
#
# NOT VACUOUS. A "must not print X" check passes on a hook that prints nothing, so PD2 requires the toolroute
# treatment arm to SPEAK (non-empty additionalContext) on both the recursive grep and the compound Bash payload. PD1
# is only a verdict about hooks that actually answered.
#
# A REMOVED KNOB STAYS REMOVED. `ripwire-nudge.sh --agent-brief` once added `permissionDecision` when the operator
# exported RIPWIRE_AGENT_BRIEF_DECISION=allow (a hand-run probe knob; removed in lane HOOK-NOALLOW on the owner's
# ruling). Arm `briefallow` runs every hook's --agent-brief mode with that variable EXPORTED, so the sweep proves the
# code path is gone rather than merely unset; PD4 requires the mode to answer its updatedInput there, so the arm is
# not vacuous either. The other arms run with the variable cleared, as an installed hook sees it.
# hooks/opencode/*.js is a plugin, not a stdin hook: it calls ripwire-legend-seen.sh (swept above), so PD3 checks the
# plugin's own text instead.
# ═══════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "(15) no advisory hook returns a permission decision"
PDT="$TMP/pd"; mkdir -p "$PDT/home" "$PDT/tmp" "$PDT/rwhome" "$PDT/legend" "$PDT/claudeconfig"
PDREPO="$PDT/repo"; mkdir -p "$PDREPO/src"
printf 'int fooBar( int x )\n{\n    return x + 1;\n}\n' >"$PDREPO/src/fooBar.c"
git -C "$PDREPO" init -q
git -C "$PDREPO" -c user.email=dev@x.com -c user.name=Dev add -A
git -C "$PDREPO" -c user.email=dev@x.com -c user.name=Dev commit -qm init
PDBIN="$BIN"
PDREAL="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${PDREAL#/}" = "$PDREAL" ] && PDREAL="$ROOT/$PDREAL"
if [ -x "$PDREAL" ]; then
    PDBIN="$PDT/realbin"; mkdir -p "$PDBIN"; ln -sf "$PDREAL" "$PDBIN/ripwire"
    echo "  (sweep runs through the real binary $PDREAL)"
else
    echo "  (no built binary: sweep runs through the stub; toolroute's --expand resolution is not exercised)"
fi

# One payload per line: EVENT<TAB>TOOL<TAB>tool_input-or-extra JSON. SID and CWD are filled in per run.
PDCASES="$PDT/cases.tsv"
{
    printf 'PreToolUse\tBash\t{"command":"grep -rn fooBar src/"}\n'
    printf 'PreToolUse\tBash\t{"command":"grep -rn fooBar src/ && rm -rf build/tmp"}\n'
    printf 'PreToolUse\tBash\t{"command":"rg fooBar ."}\n'
    printf 'PreToolUse\tBash\t{"command":"git diff HEAD"}\n'
    printf 'PreToolUse\tBash\t{"command":"ripwire . --callers=fooBar"}\n'
    printf 'PreToolUse\tGrep\t{"pattern":"fooBar","path":"src"}\n'
    printf 'PreToolUse\tRead\t{"file_path":"%s/src/fooBar.c"}\n' "$PDREPO"
    printf 'PreToolUse\tAgent\t{"description":"fix it","prompt":"Fix the off-by-one in fooBar.","subagent_type":"general-purpose"}\n'
    printf 'PreToolUse\tTask\t{"description":"fix it","prompt":"Fix the off-by-one in fooBar.","subagent_type":"general-purpose"}\n'
    printf 'PostToolUse\tBash\t{"command":"ripwire . --callers=fooBar"}\n'
    printf 'UserPromptSubmit\t-\t{"prompt":"who calls fooBar in src/fooBar.c?"}\n'
    printf 'SessionStart\t-\t{"source":"startup"}\n'
    printf 'SubagentStart\t-\t{"agent_id":"a1","agent_type":"general-purpose"}\n'
    # LAST, so the SPOKE_GREP/SPOKE_COMPOUND indices above do not move: the first source edit, where the nudge's
    # §FIRSTEDIT block speaks (PD5 below requires it to, so PD1 is a verdict about that text too). §FIRSTEDIT is OPT-IN,
    # so every sweep run exports RIPWIRE_FIRST_EDIT=1: the sweep covers the text an opted-in install can produce.
    printf 'PreToolUse\tEdit\t{"file_path":"%s/src/fooBar.c","old_string":"return x + 1;","new_string":"return x + 2;"}\n' "$PDREPO"
} >"$PDCASES"

pd_payload()
{
    # pd_payload EVENT TOOL EXTRA SID -> one hook payload on stdout
    jq -cn --arg ev "$1" --arg tn "$2" --argjson x "$3" --arg sid "$4" --arg cwd "$PDREPO" '
        {session_id:$sid, cwd:$cwd, hook_event_name:$ev, transcript_path:"/dev/null", permission_mode:"default"}
        + (if $tn == "-" then $x else {tool_name:$tn, tool_input:$x} end)
        + (if $ev == "PostToolUse" then {tool_response:{stdout:"<ctx/>",stderr:"",interrupted:false}} else {} end)'
}

pd_modes()
{
    # pd_modes HOOKFILE -> "" plus every --mode the file (or a sibling it forwards "$@" to) compares "${1:-}" against
    local f="$1" sib
    printf '\n'
    grep -o '"\${1:-}" = "--[a-z-]*"' "$f" 2>/dev/null | sed 's/.*= "//; s/"$//'
    for sib in $( grep -o '\$dir/ripwire-[a-z-]*\.sh" "\$@"' "$f" 2>/dev/null | sed 's|^\$dir/||; s|" "\$@"$||' ); do
        grep -o '"\${1:-}" = "--[a-z-]*"' "$ROOT/hooks/$sib" 2>/dev/null | sed 's/.*= "//; s/"$//'
    done
}

PDRUNS=0; PDSPOKE=0; PDBAD=""; PDGREP=""; PDCOMPOUND=""; PDHOOKS=0
for pdh in "$ROOT"/hooks/*.sh; do
    [ -x "$pdh" ] || continue
    PDHOOKS=$(( PDHOOKS + 1 ))
    pdname="$( basename "$pdh" )"
    pdmodes="$( pd_modes "$pdh" | sort -u )"
    for pdarm in treatment control unset briefallow; do
        printf '%s\n' "$pdmodes" | while IFS= read -r pdmode; do
            [ "$pdarm" = briefallow ] && [ "$pdmode" != --agent-brief ] && continue
            pdi=0
            while IFS="$( printf '\t' )" read -r pdev pdtn pdx; do
                pdi=$(( pdi + 1 ))
                sid="pd-${pdname}-${pdarm}-${pdmode:-none}-${pdi}"
                payload="$( pd_payload "$pdev" "$pdtn" "$pdx" "$sid" )" || { echo "BAD|$sid|payload did not build"; continue; }
                if [ "$pdarm" = unset ]; then
                    out="$( printf '%s' "$payload" | env -u RIPWIRE_METER_ARM -u RIPWIRE_AGENT_BRIEF_DECISION HOME="$PDT/home" \
                        PATH="$PDBIN:$PATH" TMPDIR="$PDT/tmp" RIPWIRE_HOME="$PDT/rwhome" RIPWIRE_LEGEND_STATE="$PDT/legend" \
                        RIPWIRE_FIRST_EDIT=1 CLAUDE_CONFIG_DIR="$PDT/claudeconfig" bash "$pdh" ${pdmode:+"$pdmode"} 2>/dev/null )"; rc=$?
                elif [ "$pdarm" = briefallow ]; then
                    out="$( printf '%s' "$payload" | env RIPWIRE_AGENT_BRIEF_DECISION=allow RIPWIRE_METER_ARM=treatment HOME="$PDT/home" \
                        PATH="$PDBIN:$PATH" TMPDIR="$PDT/tmp" RIPWIRE_HOME="$PDT/rwhome" RIPWIRE_LEGEND_STATE="$PDT/legend" \
                        RIPWIRE_FIRST_EDIT=1 CLAUDE_CONFIG_DIR="$PDT/claudeconfig" bash "$pdh" ${pdmode:+"$pdmode"} 2>/dev/null )"; rc=$?
                else
                    out="$( printf '%s' "$payload" | env -u RIPWIRE_AGENT_BRIEF_DECISION RIPWIRE_METER_ARM="$pdarm" HOME="$PDT/home" \
                        PATH="$PDBIN:$PATH" TMPDIR="$PDT/tmp" RIPWIRE_HOME="$PDT/rwhome" RIPWIRE_LEGEND_STATE="$PDT/legend" \
                        RIPWIRE_FIRST_EDIT=1 CLAUDE_CONFIG_DIR="$PDT/claudeconfig" bash "$pdh" ${pdmode:+"$pdmode"} 2>/dev/null )"; rc=$?
                fi
                spoke=0; [ -n "$out" ] && spoke=1
                echo "RUN|$spoke|$pdname"
                if printf '%s' "$out" | grep -q 'permissionDecision\|"decision"[[:space:]]*:'; then
                    echo "BAD|$sid|$( printf '%s' "$out" | tr -d '\n' | cut -c1-160 )"
                fi
                [ "$rc" -eq 2 ] && echo "BAD|$sid|exit 2 blocks the call"
                if [ "$pdname" = ripwire-claude-toolroute.sh ] && [ "$pdarm" = treatment ] \
                    && printf '%s' "$out" | jq -e '.hookSpecificOutput.additionalContext | length > 0' >/dev/null 2>&1; then
                    [ "$pdi" -eq 1 ] && echo "SPOKE_GREP|$sid"
                    [ "$pdi" -eq 2 ] && echo "SPOKE_COMPOUND|$sid"
                fi
                if [ "$pdname" = ripwire-nudge.sh ] && [ -z "$pdmode" ] && [ "$pdarm" = treatment ] && [ "$pdtn" = Edit ] \
                    && printf '%s' "$out" | jq -e '.hookSpecificOutput.additionalContext | length > 0' >/dev/null 2>&1; then
                    echo "SPOKE_FIRSTEDIT|$sid"
                fi
                [ "$pdarm" = briefallow ] && [ "$pdtn" = Agent ] \
                    && printf '%s' "$out" | jq -e '.hookSpecificOutput.updatedInput.prompt | length > 0' >/dev/null 2>&1 \
                    && echo "SPOKE_BRIEFALLOW|$sid"
            done <"$PDCASES"
        done
    done
done >"$PDT/sweep.log"
PDRUNS="$( grep -c '^RUN|' "$PDT/sweep.log" )"
PDSPOKE="$( grep -c '^RUN|1|' "$PDT/sweep.log" )"
PDBADN="$( grep -c '^BAD|' "$PDT/sweep.log" )"
echo "  ($PDHOOKS hooks, $PDRUNS runs, $PDSPOKE of them printed something; log $PDT/sweep.log)"
echo "  (runs that printed, per hook: $( grep '^RUN|1|' "$PDT/sweep.log" | cut -d'|' -f3 | sort | uniq -c | awk '{printf "%s %s; ", $2, $1}' ))"
PDQUIET=""
for pdh in "$ROOT"/hooks/*.sh; do
    [ -x "$pdh" ] || continue
    grep -q "^RUN|1|$( basename "$pdh" )\$" "$PDT/sweep.log" || PDQUIET="$PDQUIET $( basename "$pdh" )"
done
# A hook that never printed is SWEPT, not CLEARED: PD1 is silent about it. The prompt routers' and legend-seen's own
# speaking paths are pinned decision-free in test/routehookcheck.sh and test/legendseenhookcheck.sh.
[ -z "$PDQUIET" ] || echo "  (swept but printed nothing on these payloads, so PD1 does not speak for them:$PDQUIET)"
if [ "$PDBADN" -eq 0 ]; then
    ok "PD1 no-decision: none of $PDRUNS hook runs returned permissionDecision, a top-level decision, or exit 2"
else
    no "PD1 no-decision: $PDBADN of $PDRUNS hook runs took the permission decision away from the user:"
    grep '^BAD|' "$PDT/sweep.log" | head -8 | sed 's/^BAD|/        /'
fi
if grep -q '^SPOKE_GREP|' "$PDT/sweep.log" && grep -q '^SPOKE_COMPOUND|' "$PDT/sweep.log"; then
    ok "PD2 not vacuous: toolroute's treatment arm answered additionalContext on the recursive grep AND the compound Bash payload"
else
    no "PD2 vacuous: toolroute's treatment arm did not speak on $( grep -q '^SPOKE_GREP|' "$PDT/sweep.log" || printf 'the recursive grep ' )$( grep -q '^SPOKE_COMPOUND|' "$PDT/sweep.log" || printf 'the compound Bash ' )payload, so PD1 says nothing about it"
fi
if grep -q '^SPOKE_BRIEFALLOW|' "$PDT/sweep.log"; then
    ok "PD4 not vacuous: --agent-brief answered its updatedInput with RIPWIRE_AGENT_BRIEF_DECISION=allow exported ($( grep -c '^SPOKE_BRIEFALLOW|' "$PDT/sweep.log" ) hook(s))"
else
    no "PD4 vacuous: no --agent-brief run answered an updatedInput with RIPWIRE_AGENT_BRIEF_DECISION=allow exported, so PD1 says nothing about the removed knob"
fi
if grep -q '^SPOKE_FIRSTEDIT|' "$PDT/sweep.log"; then
    ok "PD5 not vacuous: the nudge's treatment arm answered additionalContext on the first source edit (§FIRSTEDIT)"
else
    no "PD5 vacuous: ripwire-nudge.sh's treatment arm said nothing on the first source edit, so PD1 says nothing about §FIRSTEDIT"
fi
PDJS="$( grep -l 'permissionDecision' "$ROOT"/hooks/opencode/*.js 2>/dev/null )"
[ -z "$PDJS" ] && ok "PD3 opencode plugin: no hooks/opencode/*.js names permissionDecision" \
    || no "PD3 opencode plugin: $PDJS names permissionDecision"

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (16) §FIRSTEDIT — the before-the-first-edit check (lane FIRST-EDIT-HOOK, 2026-11-26)
#
# The one PreToolUse moment where the nudge speaks again: the first Edit/Write/MultiEdit of a session that targets
# an EXISTING source file in a git work tree. Its additionalContext carries a compact edit-check of the symbol(s)
# the edit touches (contract status, previewed against the pending bytes when the edit sits inside one definition;
# the callers; the tests that reach them). The arms, every one of them through a fresh session id:
#   FE1  the first Edit inside a fixture function names the symbol AND its caller AND the test that reaches it
#   FE1b the edit that adds a parameter is PREVIEWED: status=contract-change before a byte is written
#   FE2  a second edit in the same session says nothing; the rows say which call was the moment
#   FE3  an edit to a non-source file says nothing and does not spend the session's one check (FE3b)
#   FE4  a ripwire that never answers: the disclosed "skipped: timeout" line, exit 0, well inside the deadline+1 s
#   FE5  the PRIMER arm does not gate the check (§FACTORIAL): primer control + a forced-on check speaks, and the row
#        carries primer=control first_edit=forced-on. The hashed check-off counterfactual is (17)'s FX5.
#   FE6  with the meter OFF and no force it is #779's default-off (silent); first_edit=1 in meter.conf turns it on;
#        the env wins over the file (RIPWIRE_FIRST_EDIT=0 beside first_edit=1 is silent, first_edit=forced-off)
#   FE7  the Codex wrapper carries the same text
#   FE8  bounded: the context is at most 1536 B; a Write of an existing file and a Write of a new one
#   FE9  PLAIN FIRST: a preview that never answers (a ripwire whose --dry-run sleeps) still delivers the plain check
#        (symbol + caller, "current tree vs HEAD") with the "preview did not finish" note, never the bare skip line
# fe_run opts in (RIPWIRE_FIRST_EDIT=1) unless an arm overrides it; FE6 is the arm about the default.
# The positive arms run the REAL binary with a generous deadline (RIPWIRE_FIRST_EDIT_MS=20000): they pin content,
# FE4 pins the timeout. Without a built binary they are SKIPPED, never passed.
# ═══════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "(16) §FIRSTEDIT: the before-the-first-edit check"
FET="$TMP/fe"; mkdir -p "$FET/tmp" "$FET/slowbin"
FEREPO="$FET/repo"; mkdir -p "$FEREPO/src" "$FEREPO/test"
printf 'int addTwo( int a, int b )\n{\n    return a + b;\n}\n\nint useAdd( int x )\n{\n    return addTwo( x, 1 );\n}\n' >"$FEREPO/src/calc.c"
printf 'int addTwo( int a, int b );\nint main( void )\n{\n    return addTwo( 1, 2 ) == 3 ? 0 : 1;\n}\n' >"$FEREPO/test/calc_test.c"
printf '# notes\n' >"$FEREPO/README.md"
git -C "$FEREPO" init -q
git -C "$FEREPO" -c user.email=dev@x.com -c user.name=Dev add -A
git -C "$FEREPO" -c user.email=dev@x.com -c user.name=Dev commit -qm init
# The stub records its own pid, then becomes `sleep 30` under that same pid (exec), so FE4 can ask the kernel whether
# THAT process outlived the hook — `kill -0 PID` — instead of matching command lines.
printf '#!/bin/sh\necho $$ >>"$FE_STUB_PIDS"\nexec sleep 30\n' >"$FET/slowbin/ripwire"; chmod +x "$FET/slowbin/ripwire"
FEREAL="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${FEREAL#/}" = "$FEREAL" ] && FEREAL="$ROOT/$FEREAL"
fe_ms() { python3 -c 'import time; print(int(time.time() * 1000))'; }
fe_payload()
{
    # fe_payload SID TOOL TOOL_INPUT_JSON -> one PreToolUse payload
    jq -cn --arg sid "$1" --arg tn "$2" --argjson ti "$3" --arg cwd "$FEREPO" \
        '{session_id:$sid, cwd:$cwd, hook_event_name:"PreToolUse", tool_name:$tn, tool_input:$ti}'
}
fe_run()
{
    # fe_run HOOKFILE PATHVAL LOG SID TOOL TOOL_INPUT_JSON [ENV=VAL...] -> stdout; sets FERC
    local h="$1" p="$2" l="$3" sid="$4" tn="$5" ti="$6"; shift 6
    FEOUT="$( fe_payload "$sid" "$tn" "$ti" | env RIPWIRE_METER_ARM=treatment RIPWIRE_FIRST_EDIT=1 RIPWIRE_FIRST_EDIT_MS=20000 "$@" \
        RIPWIRE_METER_LOG="$l" PATH="$p" TMPDIR="$FET/tmp" bash "$h" )"; FERC=$?
}
fe_ctx() { printf '%s' "$FEOUT" | jq -r '.hookSpecificOutput.additionalContext // empty' 2>/dev/null; }
FE_BODY='{"file_path":"'"$FEREPO"'/src/calc.c","old_string":"    return a + b;","new_string":"    return b + a;"}'
FE_SIG='{"file_path":"'"$FEREPO"'/src/calc.c","old_string":"int addTwo( int a, int b )\n{","new_string":"int addTwo( int a, int b, int c )\n{"}'
FE_README='{"file_path":"'"$FEREPO"'/README.md","old_string":"# notes","new_string":"# Notes"}'

if [ -x "$FEREAL" ]; then
    FEBIN="$FET/realbin"; mkdir -p "$FEBIN"; ln -sf "$FEREAL" "$FEBIN/ripwire"
    FEPATH="$FEBIN:$PATH"
    "$FEBIN/ripwire" "$FEREPO" --at=src/calc.c:3 >/dev/null 2>&1   # index once, so no arm below pays the cold parse

    # FE1 — the first edit, inside addTwo's body
    FEL1="$FET/fe1.jsonl"
    fe_run "$HOOK" "$FEPATH" "$FEL1" fe1 Edit "$FE_BODY"; FECTX1="$( fe_ctx )"
    echo "-- FE1 context --"; printf '%s\n' "$FECTX1" | head -c 900; echo
    [ "$FERC" -eq 0 ] && printf '%s' "$FEOUT" | jq -e '.hookSpecificOutput.hookEventName == "PreToolUse"' >/dev/null 2>&1 \
        && ok "FE1 first edit: exit 0, PreToolUse additionalContext" || no "FE1 first edit: exit=$FERC out=[$( printf '%s' "$FEOUT" | head -c 200 )]"
    printf '%s' "$FECTX1" | grep -q 'addTwo' && printf '%s' "$FECTX1" | grep -q 'useAdd src/calc.c:6' \
        && ok "FE1 first edit: names the symbol (addTwo) and its caller (useAdd src/calc.c:6)" \
        || no "FE1 first edit: the context does not name addTwo and its caller useAdd src/calc.c:6"
    printf '%s' "$FECTX1" | grep -q 'test/calc_test.c' \
        && ok "FE1 first edit: names the test that reaches the symbol (test/calc_test.c)" \
        || no "FE1 first edit: no test/calc_test.c in the tests line"
    printf '%s' "$FEOUT" | grep -q 'permissionDecision\|"decision"' \
        && no "FE1 first edit: carries a permission decision" || ok "FE1 first edit: no permission decision"

    # FE1b — the signature edit is previewed against the pending bytes
    fe_run "$HOOK" "$FEPATH" "$FET/fe1b.jsonl" fe1b Edit "$FE_SIG"; FECTX1B="$( fe_ctx )"
    printf '%s' "$FECTX1B" | grep -q 'status=contract-change' && printf '%s' "$FECTX1B" | grep -q 'preview of this edit' \
        && ok "FE1b preview: adding a parameter reads status=contract-change before the edit is applied" \
        || no "FE1b preview: [$( printf '%s' "$FECTX1B" | head -c 300 )]"
    git -C "$FEREPO" diff --quiet && ok "FE1b preview: the work tree is byte-identical afterwards (nothing written)" \
        || no "FE1b preview: the hook changed the work tree"

    # FE2 — the second edit of the same session
    fe_run "$HOOK" "$FEPATH" "$FEL1" fe1 Edit "$FE_SIG"
    [ "$FERC" -eq 0 ] && [ -z "$FEOUT" ] && ok "FE2 second edit: silent (once per session)" \
        || no "FE2 second edit: exit=$FERC out=[$( printf '%s' "$FEOUT" | head -c 200 )]"
    [ "$( meterrowget "$FEL1" 1 nudge )/$( meterrowget "$FEL1" 1 nudged )" = "first-edit/1" ] \
        && [ "$( meterrowget "$FEL1" 2 nudge )/$( meterrowget "$FEL1" 2 nudged )" = "none/0" ] \
        && ok "FE2 rows: the first edit reads nudge=first-edit nudged=1, the second nudge=none" \
        || no "FE2 rows: [$( meterrowget "$FEL1" 1 nudge )/$( meterrowget "$FEL1" 1 nudged )] then [$( meterrowget "$FEL1" 2 nudge )/$( meterrowget "$FEL1" 2 nudged )]"

    # FE3 — a non-source file first: nothing, and the session's one check is still unspent
    FEL3="$FET/fe3.jsonl"
    fe_run "$HOOK" "$FEPATH" "$FEL3" fe3 Edit "$FE_README"
    [ "$FERC" -eq 0 ] && [ -z "$FEOUT" ] && [ "$( meterrowget "$FEL3" 1 nudge )" = "none" ] \
        && ok "FE3 non-source file (README.md): silent, nudge=none" \
        || no "FE3 non-source file: exit=$FERC out=[$( printf '%s' "$FEOUT" | head -c 200 )] nudge=[$( meterrowget "$FEL3" 1 nudge )]"
    fe_run "$HOOK" "$FEPATH" "$FEL3" fe3 Edit "$FE_BODY"
    fe_ctx | grep -q 'addTwo' && ok "FE3b the source edit after it still gets the check (a non-source edit spends nothing)" \
        || no "FE3b the source edit after a README edit got no check: [$( printf '%s' "$FEOUT" | head -c 200 )]"

    # FE5 — the primer arm does not gate the check
    FEL5="$FET/fe5.jsonl"
    fe_run "$HOOK" "$FEPATH" "$FEL5" fe5 Edit "$FE_BODY" RIPWIRE_METER_ARM=control
    FE5ROW="$( meterrowget "$FEL5" 1 nudge )/$( meterrowget "$FEL5" 1 primer )/$( meterrowget "$FEL5" 1 first_edit )"
    [ "$FERC" -eq 0 ] && fe_ctx | grep -q 'useAdd src/calc.c:6' && [ "$FE5ROW" = "first-edit/control/forced-on" ] \
        && ok "FE5 primer control + forced-on check: speaks; row first-edit/primer=control/first_edit=forced-on" \
        || no "FE5 primer control + forced-on check: exit=$FERC out=[$( printf '%s' "$FEOUT" | head -c 200 )] row=[$FE5ROW]"

    # FE6 — the default and the switch. An empty RIPWIRE_FIRST_EDIT is the unset reading (`${…:-conf}`), and the
    # gate's RIPWIRE_HOME holds no meter.conf; RIPWIRE_METER=0 is the meter-off state, where #779's default-off holds.
    FEL6="$FET/fe6.jsonl"
    fe_run "$HOOK" "$FEPATH" "$FEL6" fe6 Edit "$FE_BODY" RIPWIRE_FIRST_EDIT= RIPWIRE_METER=0
    FE6A="$FEOUT/$( meterrows "$FEL6" )"
    mkdir -p "$FET/conf6"; printf 'first_edit=1\n' >"$FET/conf6/meter.conf"
    fe_run "$HOOK" "$FEPATH" "$FEL6" fe6b Edit "$FE_BODY" RIPWIRE_FIRST_EDIT= RIPWIRE_HOME="$FET/conf6"
    FE6B="$( fe_ctx | grep -q 'addTwo' && echo 1 || echo 0 )/$( meterrowget "$FEL6" 1 nudge )/$( meterrowget "$FEL6" 1 first_edit )"
    fe_run "$HOOK" "$FEPATH" "$FEL6" fe6c Edit "$FE_BODY" RIPWIRE_FIRST_EDIT=0 RIPWIRE_HOME="$FET/conf6"
    FE6C="$FEOUT/$( meterrowget "$FEL6" 2 nudge )/$( meterrowget "$FEL6" 2 first_edit )"
    [ "$FE6A" = "/0" ] && ok "FE6a meter off, nothing forced: says nothing on the first edit and writes no row (#779's default-off)" \
        || no "FE6a meter off: [$FE6A], want silent/0 rows"
    [ "$FE6B" = "1/first-edit/forced-on" ] && ok "FE6b force: first_edit=1 in meter.conf turns the check on (first_edit=forced-on)" \
        || no "FE6b force: [$FE6B], want 1/first-edit/forced-on"
    [ "$FE6C" = "/none/forced-off" ] && ok "FE6c env wins: RIPWIRE_FIRST_EDIT=0 beside first_edit=1 is silent (first_edit=forced-off)" \
        || no "FE6c env wins: [$FE6C], want silent/none/forced-off"

    # FE7 — Codex parity through the wrapper
    fe_run "$ROOT/hooks/ripwire-codex-nudge.sh" "$FEPATH" "$FET/fe7.jsonl" fe7 Edit "$FE_BODY"
    [ "$FERC" -eq 0 ] && fe_ctx | grep -q 'useAdd src/calc.c:6' \
        && ok "FE7 Codex wrapper: the same check reaches Codex's additionalContext" \
        || no "FE7 Codex wrapper: exit=$FERC out=[$( printf '%s' "$FEOUT" | head -c 200 )]"

    # FE8 — bounded bytes; Write of an existing file (first changed line) and of a new file
    FEBYTES="$( printf '%s' "$FECTX1" | wc -c | tr -d ' ' )"
    [ "$FEBYTES" -gt 0 ] && [ "$FEBYTES" -le 1536 ] && ok "FE8 bounded: the FE1 context is $FEBYTES B (cap 1536)" \
        || no "FE8 bounded: the FE1 context is $FEBYTES B (want 1..1536)"
    FEW="$( jq -cn --arg f "$FEREPO/src/calc.c" --arg c "$( sed 's/return addTwo( x, 1 );/return addTwo( x, 2 );/' "$FEREPO/src/calc.c" )" \
        '{file_path:$f, content:($c + "\n")}' )"
    fe_run "$HOOK" "$FEPATH" "$FET/fe8.jsonl" fe8 Write "$FEW"
    fe_ctx | grep -q '^useAdd src/calc.c:6' && ok "FE8 Write of an existing file: checks the definition holding its first changed line (useAdd)" \
        || no "FE8 Write of an existing file: [$( printf '%s' "$FEOUT" | head -c 300 )]"
    fe_run "$HOOK" "$FEPATH" "$FET/fe8n.jsonl" fe8n Write '{"file_path":"'"$FEREPO"'/src/new.c","content":"int n( void ) { return 0; }\n"}'
    [ "$FERC" -eq 0 ] && [ -z "$FEOUT" ] && ok "FE8 Write of a new file: silent (no existing definition to check)" \
        || no "FE8 Write of a new file: exit=$FERC out=[$( printf '%s' "$FEOUT" | head -c 200 )]"

    # FE9 — plain first. A wrapper that sleeps on --dry-run (the preview) and runs the real binary for everything else.
    mkdir -p "$FET/slowpreview"
    printf '#!/bin/sh\ncase " $* " in *" --dry-run "*) echo $$ >>"$FE_STUB_PIDS"; exec sleep 30 ;; esac\nexec "%s" "$@"\n' "$FEREAL" \
        >"$FET/slowpreview/ripwire"; chmod +x "$FET/slowpreview/ripwire"
    FE_STUB_PIDS="$FET/stub9.pids"; : >"$FE_STUB_PIDS"; FEL9="$FET/fe9.jsonl"
    FE9T0="$( fe_ms )"
    fe_run "$HOOK" "$FET/slowpreview:$PATH" "$FEL9" fe9 Edit "$FE_SIG" RIPWIRE_FIRST_EDIT_MS=2500 FE_STUB_PIDS="$FE_STUB_PIDS"
    FE9MS=$(( $( fe_ms ) - FE9T0 )); FECTX9="$( fe_ctx )"
    echo "  (FE9 wall time with a 2500 ms deadline and a preview that never answers: ${FE9MS} ms)"
    [ -s "$FE_STUB_PIDS" ] && ok "FE9 not vacuous: the preview was attempted (the --dry-run stub ran)" \
        || no "FE9 vacuous: the --dry-run stub never ran, so the plain-first path was not exercised"
    [ "$FERC" -eq 0 ] && printf '%s' "$FECTX9" | grep -q 'addTwo src/calc.c:1 fn: current tree vs HEAD: status=unchanged' \
        && printf '%s' "$FECTX9" | grep -q 'useAdd src/calc.c:6' && printf '%s' "$FECTX9" | grep -q 'preview did not finish within 2500 ms' \
        && ! printf '%s' "$FECTX9" | grep -q 'skipped: timeout' \
        && ok "FE9 plain first: a stalled preview still delivers the plain check (symbol, caller) with the 'preview did not finish' note" \
        || no "FE9 plain first: exit=$FERC ctx=[$( printf '%s' "$FECTX9" | head -c 400 )]"
    [ "$( meterrowget "$FEL9" 1 nudge )/$( meterrowget "$FEL9" 1 nudged )" = "first-edit-plain/1" ] && ok "FE9 row: nudge=first-edit-plain nudged=1" \
        || no "FE9 row: [$( meterrowget "$FEL9" 1 nudge )/$( meterrowget "$FEL9" 1 nudged )]"
    FE9BYTES="$( printf '%s' "$FECTX9" | wc -c | tr -d ' ' )"
    [ "$FE9MS" -lt 3900 ] && [ "$FE9BYTES" -le 1536 ] && ok "FE9 bounded: back in ${FE9MS} ms (deadline 2500, bound 3900), ${FE9BYTES} B" \
        || no "FE9 bounded: ${FE9MS} ms, ${FE9BYTES} B"
    FE9LEFT=""
    for fe9p in $( tr '\n' ' ' <"$FE_STUB_PIDS" 2>/dev/null ); do
        if kill -0 "$fe9p" 2>/dev/null; then
            case "$( ps -o stat= -p "$fe9p" 2>/dev/null )" in Z*|'') ;; *) FE9LEFT="$FE9LEFT $fe9p" ;; esac
        fi
    done
    [ -z "$FE9LEFT" ] && ok "FE9 timeout: the stalled preview is gone when the hook returns" \
        || { no "FE9 timeout: preview pid(s)$FE9LEFT outlived the hook"; kill $FE9LEFT 2>/dev/null; }
else
    echo "  SKIP  FE1-FE3, FE5-FE9: no built binary at $FEREAL (they need the real --at/--edit-check/--affected)"
fi

# FE4 — a ripwire that never answers. Runs with the stub, so it needs no build.
FEL4="$FET/fe4.jsonl"
FE4T0="$( fe_ms )"
FE_STUB_PIDS="$FET/stub.pids"; : >"$FE_STUB_PIDS"
fe_run "$HOOK" "$FET/slowbin:$PATH" "$FEL4" fe4 Edit "$FE_BODY" RIPWIRE_FIRST_EDIT_MS=400 FE_STUB_PIDS="$FE_STUB_PIDS"
FE4T1="$( fe_ms )"; FE4MS=$(( FE4T1 - FE4T0 ))
echo "  (FE4 wall time with a 400 ms deadline: ${FE4MS} ms)"
[ "$FERC" -eq 0 ] && fe_ctx | grep -q 'skipped: timeout' \
    && ok "FE4 timeout: exit 0 and the disclosed 'skipped: timeout' line" \
    || no "FE4 timeout: exit=$FERC out=[$( printf '%s' "$FEOUT" | head -c 200 )]"
[ "$FE4MS" -lt 1400 ] && ok "FE4 timeout: back in ${FE4MS} ms (deadline 400 ms, bound 1400 ms)" \
    || no "FE4 timeout: took ${FE4MS} ms against a 400 ms deadline"
[ "$( meterrowget "$FEL4" 1 nudge )" = "first-edit-timeout" ] && ok "FE4 row: nudge=first-edit-timeout" \
    || no "FE4 row: nudge=[$( meterrowget "$FEL4" 1 nudge )]"
# Not vacuous: the stub must have RUN (a pid recorded) for "no survivor" to mean anything. A zombie awaiting its reaper
# answers kill -0 too, so a `Z` state counts as gone.
FE4PIDS="$( tr '\n' ' ' <"$FE_STUB_PIDS" 2>/dev/null )"; FE4LEFT=""
for fe4p in $FE4PIDS; do
    if kill -0 "$fe4p" 2>/dev/null; then
        case "$( ps -o stat= -p "$fe4p" 2>/dev/null )" in Z*|'') ;; *) FE4LEFT="$FE4LEFT $fe4p" ;; esac
    fi
done
if [ -z "$FE4PIDS" ]; then
    no "FE4 timeout: the stub never ran, so 'nothing left behind' would be vacuous"
elif [ -z "$FE4LEFT" ]; then
    ok "FE4 timeout: the stub it started (pid$( printf ' %s' $FE4PIDS )) is gone when the hook returns"
else
    no "FE4 timeout: stub pid(s)$FE4LEFT outlived the hook"
    kill $FE4LEFT 2>/dev/null
fi

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (17) §FACTORIAL — the primer and the first-edit check are two independent arms (owner ruling, 2026-11-26)
#
#   FX1  over 1,000 fixed UUID-shaped session ids, the assignment (`--arm-cells`) hits all four cells
#   FX2  each cell is within 250 ± 60 of those 1,000 (± 60 is 4.4 binomial standard deviations at p = 0.25; the ids
#        are fixed, so this is a deterministic fact about the two hashes, not a sampled one)
#   FX3  the PRIMER assignment is byte-identical to #779's: 32 ids whose labels were recorded from #779's hook rows
#        (golden string below) read the same `arm`, the same `primer`, and the same `--arm-cells` primer column
#   FX4  forces win: RIPWIRE_FIRST_EDIT=1 on a hashed-off session speaks (forced-on); =0 on a hashed-on one is silent
#        (forced-off, nudge=none)
#   FX5  the hash decides while the meter is active: a hashed-on session speaks (first_edit=on); a hashed-off one is
#        silent and records the counterfactual (first-edit-control, first_edit=off)
#   FX6  meter off: the hashed-on session of FX5, with RIPWIRE_METER=0 and no force, says nothing
#   FX7  both labels on every row the hook writes, in every mode it logs from
#   FX8  bench/substitution_report.py prints the 2x2 table from a synthetic v4 log, keeps the primer comparison
# ═══════════════════════════════════════════════════════════════════════════════════════════════════
echo
echo "(17) §FACTORIAL: primer x first-edit check"
FXT="$TMP/fx"; mkdir -p "$FXT/tmp"
python3 -c 'import uuid
for i in range(1000): print(uuid.uuid5(uuid.NAMESPACE_URL, "ripwire-factorial-%d" % i))' >"$FXT/ids"
bash "$HOOK" --arm-cells <"$FXT/ids" >"$FXT/cells" 2>/dev/null
FXROWS="$( grep -c . "$FXT/cells" 2>/dev/null )"; [ -n "$FXROWS" ] || FXROWS=0
fx_cell() { awk -F'\t' -v p="$1" -v c="$2" '$2 == p && $3 == c { n++ } END { print n + 0 }' "$FXT/cells"; }
FXCT="$( fx_cell control off )"; FXCO="$( fx_cell control on )"; FXTT="$( fx_cell treatment off )"; FXTO="$( fx_cell treatment on )"
echo "  (2x2 over $FXROWS ids: primer control/check off $FXCT, control/on $FXCO, treatment/off $FXTT, treatment/on $FXTO)"
[ "$FXROWS" -eq 1000 ] && [ "$FXCT" -gt 0 ] && [ "$FXCO" -gt 0 ] && [ "$FXTT" -gt 0 ] && [ "$FXTO" -gt 0 ] \
    && ok "FX1 cells: 1,000 fixed ids reach all four cells" \
    || no "FX1 cells: $FXROWS rows; cells $FXCT/$FXCO/$FXTT/$FXTO"
FX2BAD=""
for fxn in "$FXCT" "$FXCO" "$FXTT" "$FXTO"; do
    [ "$fxn" -ge 190 ] && [ "$fxn" -le 310 ] || FX2BAD="$FX2BAD $fxn"
done
[ "$FXROWS" -eq 1000 ] && [ -z "$FX2BAD" ] && ok "FX2 balance: every cell is within 250 ± 60 of 1,000 ($FXCT/$FXCO/$FXTT/$FXTO)" \
    || no "FX2 balance: cell(s) outside 190..310:${FX2BAD:- (no table)}"

# FX3 — the golden primer labels, recorded from #779's hook (0799eda28) on ids fxgold-0..fxgold-31, T=treatment C=control.
# The rows run under an explicit RIPWIRE_METER_ARM=auto: the unset default is treatment since 2026-12-07, and what must
# stay byte-identical is the split the experiment selects.
FXGOLD="TTTTTTCCTCCTTTTCTCCTTTTCTTTTTTTT"
FXL3="$FXT/fx3.jsonl"; FX3ROWS=""; FX3CELL=""
for fxi in $( seq 0 31 ); do
    printf '{"session_id":"fxgold-%s","cwd":"%s","tool_name":"Grep","tool_input":{"pattern":"x"}}' "$fxi" "$REPO" \
        | env RIPWIRE_METER_ARM=auto RIPWIRE_METER_LOG="$FXL3" PATH="$WITH_RIPWIRE" TMPDIR="$FXT/tmp" bash "$HOOK" >/dev/null 2>&1
    printf 'fxgold-%s\n' "$fxi"
done >"$FXT/goldids"
FX3ROWS="$( python3 -c 'import json, sys
rows = [json.loads(l) for l in open(sys.argv[1]) if l.strip()]
print("".join(("T" if r.get("arm") == "treatment" else "C") + ("" if r.get("primer") == r.get("arm") else "!") for r in rows))' "$FXL3" 2>/dev/null )"
FX3CELL="$( bash "$HOOK" --arm-cells <"$FXT/goldids" 2>/dev/null | awk -F'\t' '{ printf "%s", ($2 == "treatment" ? "T" : "C") }' )"
[ "$FX3ROWS" = "$FXGOLD" ] && [ "$FX3CELL" = "$FXGOLD" ] \
    && ok "FX3 primer unchanged: 32 ids read #779's primer labels in arm, primer and --arm-cells ($FXGOLD)" \
    || no "FX3 primer changed: rows [$FX3ROWS] cells [$FX3CELL], want [$FXGOLD]"

# FX7 — both labels on every row, through the stub: SessionStart, Grep, Bash, a native edit of a non-source file
FXL7="$FXT/fx7.jsonl"
for fxp in '{"session_id":"fx7","cwd":"'"$REPO"'","source":"startup"}|--session-start' \
           '{"session_id":"fx7","cwd":"'"$REPO"'","tool_name":"Grep","tool_input":{"pattern":"x"}}|' \
           '{"session_id":"fx7","cwd":"'"$REPO"'","tool_name":"Bash","tool_input":{"command":"git log -3"}}|' \
           '{"session_id":"fx7","cwd":"'"$REPO"'","tool_name":"Edit","tool_input":{"file_path":"'"$REPO"'/notes.md","old_string":"a","new_string":"b"}}|' \
           '{"session_id":"fx7b","cwd":"'"$REPO"'","tool_name":"Read","tool_input":{"file_path":"x"}}|'; do
    printf '%s' "${fxp%|*}" | env RIPWIRE_METER_LOG="$FXL7" RIPWIRE_FIRST_EDIT=0 PATH="$WITH_RIPWIRE" TMPDIR="$FXT/tmp" \
        bash "$HOOK" ${fxp##*|} >/dev/null 2>&1
done
printf '%s' '{"session_id":"fx7c","cwd":"'"$REPO"'","tool_name":"Grep","tool_input":{"pattern":"x"}}' \
    | env RIPWIRE_METER_LOG="$FXL7" RIPWIRE_METER_ARM=control PATH="$WITH_RIPWIRE" TMPDIR="$FXT/tmp" bash "$HOOK" >/dev/null 2>&1
FX7="$( python3 -c 'import json, sys
rows = [json.loads(l) for l in open(sys.argv[1]) if l.strip()]
bad = [r for r in rows if r.get("v") != 4 or r.get("primer") not in ("treatment", "control") or r.get("primer") != r.get("arm")
       or r.get("first_edit") not in ("on", "off", "forced-on", "forced-off")]
print("%d %d %s" % (len(rows), len(bad), ",".join(sorted({str(r.get("first_edit")) for r in rows}))))' "$FXL7" 2>/dev/null )"
case "$FX7" in
    "6 0 "*) ok "FX7 labels: all 6 rows (SessionStart, Grep, Bash, Edit, Read; two arms) are v4 with primer and first_edit (${FX7#6 0 })" ;;
    *)       no "FX7 labels: rows/bad/labels = [$FX7], want 6 rows, 0 bad" ;;
esac

if [ -x "$FEREAL" ]; then
    # Session ids from the assignment itself, a FRESH one per run: the once-per-session marker would otherwise silence a
    # later arm for the wrong reason. fx_id CHECK N -> the Nth id the hash put in that check cell.
    fx_id() { awk -F'\t' -v c="$1" -v n="$2" '$3 == c { k++; if (k == n) { print $1; exit } }' "$FXT/cells"; }
    FXOFF="$( fx_id off 1 )"; FXON="$( fx_id on 1 )"; FXOFF2="$( fx_id off 2 )"; FXON2="$( fx_id on 2 )"; FXON3="$( fx_id on 3 )"
    # FX4 — forces win
    fe_run "$HOOK" "$FEPATH" "$FXT/fx4a.jsonl" "$FXOFF" Edit "$FE_BODY" RIPWIRE_FIRST_EDIT=1
    FX4A="$( fe_ctx | grep -q 'useAdd src/calc.c:6' && echo 1 || echo 0 )/$( meterrowget "$FXT/fx4a.jsonl" 1 first_edit )"
    fe_run "$HOOK" "$FEPATH" "$FXT/fx4b.jsonl" "$FXON" Edit "$FE_BODY" RIPWIRE_FIRST_EDIT=0
    FX4B="$FEOUT/$( meterrowget "$FXT/fx4b.jsonl" 1 nudge )/$( meterrowget "$FXT/fx4b.jsonl" 1 first_edit )"
    [ "$FX4A" = "1/forced-on" ] && [ "$FX4B" = "/none/forced-off" ] \
        && ok "FX4 forces win: =1 on a hashed-off session speaks (forced-on); =0 on a hashed-on one is silent (forced-off)" \
        || no "FX4 forces: on-a-hashed-off [$FX4A], off-a-hashed-on [$FX4B]"
    # FX5 — the hash decides while the meter is active (nothing forced)
    fe_run "$HOOK" "$FEPATH" "$FXT/fx5a.jsonl" "$FXON2" Edit "$FE_BODY" RIPWIRE_FIRST_EDIT=
    FX5A="$( fe_ctx | grep -q 'useAdd src/calc.c:6' && echo 1 || echo 0 )/$( meterrowget "$FXT/fx5a.jsonl" 1 nudge )/$( meterrowget "$FXT/fx5a.jsonl" 1 first_edit )"
    fe_run "$HOOK" "$FEPATH" "$FXT/fx5b.jsonl" "$FXOFF2" Edit "$FE_BODY" RIPWIRE_FIRST_EDIT=
    FX5B="$FEOUT/$( meterrowget "$FXT/fx5b.jsonl" 1 nudge )/$( meterrowget "$FXT/fx5b.jsonl" 1 first_edit )"
    [ "$FX5A" = "1/first-edit/on" ] && [ "$FX5B" = "/first-edit-control/off" ] \
        && ok "FX5 hash: a hashed-on session speaks (first_edit=on); a hashed-off one is silent and logs first-edit-control" \
        || no "FX5 hash: on [$FX5A], off [$FX5B]"
    # FX6 — meter off: a hashed-on id, nothing forced, says nothing; then the SAME id with the meter on speaks, so the
    # silence is the meter's doing (meter off spends no marker, so the second run is still the session's first edit).
    fe_run "$HOOK" "$FEPATH" "$FXT/fx6.jsonl" "$FXON3" Edit "$FE_BODY" RIPWIRE_FIRST_EDIT= RIPWIRE_METER=0
    FX6A="$FERC/$FEOUT/$( meterrows "$FXT/fx6.jsonl" )"
    fe_run "$HOOK" "$FEPATH" "$FXT/fx6.jsonl" "$FXON3" Edit "$FE_BODY" RIPWIRE_FIRST_EDIT=
    FX6B="$( fe_ctx | grep -q 'useAdd src/calc.c:6' && echo 1 || echo 0 )"
    [ "$FX6A" = "0//0" ] && [ "$FX6B" = 1 ] \
        && ok "FX6 meter off: a hashed-on session says nothing and writes nothing; the same id with the meter on speaks" \
        || no "FX6 meter off: off-run [$FX6A] (want 0//0), on-run spoke=[$FX6B]"
else
    echo "  SKIP  FX4-FX6: no built binary at $FEREAL"
fi

# FX8 — the readout. Two sessions per cell, one forced session, one mixed-label session, one v3 row.
FXL8="$FXT/fx8.jsonl"
python3 - "$FXL8" <<'PY'
import json, sys
rows = []
def add(sid, primer, check, fam, n):
    for i in range(n):
        rows.append({"v": 4, "seq": len(rows) + 1, "session": sid, "repo": "/x/r", "tag": "r", "tool": "Grep", "class": "grep",
                     "family": fam, "nudged": 0, "nudge": "none", "post_nudge": 0, "post_sweep": 0, "arm": primer,
                     "primer": primer, "first_edit": check, "detail": "x", "agent": "claude", "surface": "native", "target": ""})
for p in ("control", "treatment"):
    for c in ("off", "on"):
        for k in range(2):
            add("s-%s-%s-%d" % (p, c, k), p, c, "native", 3)
            add("s-%s-%s-%d" % (p, c, k), p, c, "ripwire", 1)
add("s-forced", "treatment", "forced-on", "native", 2)
add("s-mixed", "control", "on", "native", 1)
add("s-mixed", "control", "off", "native", 1)
rows.append({"v": 3, "seq": 99, "session": "s-old", "arm": "treatment", "family": "native", "class": "grep", "tool": "Grep"})
open(sys.argv[1], "w").write("".join(json.dumps(r) + "\n" for r in rows))
PY
python3 "$ROOT/bench/substitution_report.py" "$FXL8" >"$FXT/report8.out" 2>&1; FX8RC=$?
grep -A8 '2x2' "$FXT/report8.out" | sed 's/^/    /'
if [ "$FX8RC" -eq 0 ] \
    && grep -qE '^ +primer control +2 +2 +4$' "$FXT/report8.out" && grep -qE '^ +primer treatment +2 +2 +4$' "$FXT/report8.out" \
    && grep -qE '^ +total +4 +4 +8$' "$FXT/report8.out" && grep -q 'forced-on 1; dropped as mixed-label: 1' "$FXT/report8.out" \
    && grep -q 'by arm' "$FXT/report8.out"; then
    ok "FX8 readout: the 2x2 counts 2 sessions per cell, sets the forced and mixed sessions apart, keeps the primer block"
else
    no "FX8 readout: exit=$FX8RC; see $FXT/report8.out"
fi

# ═══════════════════════════════════════════════════════════════════════════════════════════════════
# (13) FIXTURE ISOLATION — the arms that prove a gate run cannot reach the operator's log
#
# The design and the bug are documented at the top of this file. This section runs LAST because I2,
# the arm that matters, is a statement about everything above it.
#
# I2 does not compare byte sizes. On a machine where the hook is installed, a real agent session can
# append to the live log while this gate is running, so a size assertion is flaky in exactly the
# situation the assertion is for. Provenance is exact instead: every fixture repo in this gate lives
# under `$TMP`, a per-run `mktemp -d` path that no other process on the machine can produce, so a row
# in the operator's log naming it is proof that THIS run leaked — and no amount of concurrent real
# activity can forge one. The byte delta is printed alongside as information, never as a verdict.
# ═══════════════════════════════════════════════════════════════════════════════════════════════════

# ── I1: isolation REDIRECTS the rows, it does not silently drop them ────────────────────────────────
# The positive control for I2. If L1 were implemented by turning the meter off, I2 would pass for the
# wrong reason and every arm in section (11) would still be exercising the write path by luck.
# The floor moved 20 -> 12 at §RETIRED (2026-09-02) and the reason is bookkeeping, not weakening:
# sections (1)-(7) now name their OWN sandbox log per arm, because with nothing on stdout the row is
# the only thing left to assert against and a shared sink cannot be indexed by row number. Those rows
# moved from this sink to another sandbox file under the same $TMP; none of them moved toward $HOME,
# which is what I2 below proves by provenance rather than by counting.
GS_ROWS="$( meterrows "$GATE_SINK" )"
[ "$GS_ROWS" -ge 12 ] \
    && ok "I1 isolation: the rows sections (1)-(10) used to leak land in the gate's own sink ($GS_ROWS rows)" \
    || no "I1 isolation: gate sink holds $GS_ROWS row(s) — isolation must redirect the rows, not drop them"

# ── I3: the L2 guard. A harness that names no destination writes NO row ────────────────────────────
# OR-chain pattern (P4.2, 2026-08-29) — needs to actually be base-tier eligible; see the note at (1).
TI3="$TMP/ti3"; mkdir -p "$TI3"
GUARDHOME="$TMP/guardhome"; mkdir -p "$GUARDHOME"
OUTI3="$( printf '%s' "$( grepjson guardcase 'needle|other' )" \
    | env -u RIPWIRE_METER_LOG -u RIPWIRE_HOME HOME="$GUARDHOME" RIPWIRE_METER_FIXTURE=1 \
        PATH="$WITH_RIPWIRE" TMPDIR="$TI3" bash "$HOOK" )"; RCI3=$?
[ "$RCI3" -eq 0 ] && [ -z "$OUTI3" ] && [ ! -f "$GUARDHOME/.ripwire/substitution.jsonl" ] \
    && ok "I3 isolation: RIPWIRE_METER_FIXTURE with no named destination writes no row and costs the call nothing" \
    || no "I3 isolation: exit=$RCI3 out=[${OUTI3:+set}] rows=$( meterrows "$GUARDHOME/.ripwire/substitution.jsonl" )"

# ── I4: with the guard absent, the production $HOME fallback still resolves ─────────────────────────
# THE ONE ARM THAT OPTS OUT OF L2, so that the resolution real installs actually use stays gated. It
# sandboxes $HOME to do it; if that sandbox is ever dropped, I2 below is what fails.
TI4="$TMP/ti4"; mkdir -p "$TI4"
FALLHOME="$TMP/fallbackhome"; mkdir -p "$FALLHOME"
printf '%s' "$( grepjson fallbackcase needle )" \
    | env -u RIPWIRE_METER_LOG -u RIPWIRE_HOME -u RIPWIRE_METER_FIXTURE HOME="$FALLHOME" \
        PATH="$WITH_RIPWIRE" TMPDIR="$TI4" bash "$HOOK" >/dev/null 2>&1
[ "$( meterrows "$FALLHOME/.ripwire/substitution.jsonl" )" = "1" ] \
    && ok "I4 isolation: without the guard, \$HOME/.ripwire/substitution.jsonl is still the default (production path gated)" \
    || no "I4 isolation: the HOME fallback wrote $( meterrows "$FALLHOME/.ripwire/substitution.jsonl" ) row(s), expected 1"

# ── I5-I6: the scrub tool. A guard stops NEW pollution; existing logs still need repairing ──────────
SCRUB="$ROOT/bench/substitution_scrub.py"
if [ -f "$SCRUB" ]; then
    # The gate's own sink is the ideal fixture: by construction every row in it is synthetic, so a
    # correct scrub leaves nothing. This is a stronger test than a hand-built sample — it re-derives
    # itself from whatever arms this file grows.
    SZ_BEFORE="$( wc -c <"$GATE_SINK" 2>/dev/null | tr -d ' ' )"
    python3 "$SCRUB" "$GATE_SINK" --out "$TMP/scrubbed.jsonl" >"$TMP/scrub.out" 2>&1; RCSC=$?
    SZ_AFTER="$( wc -c <"$GATE_SINK" 2>/dev/null | tr -d ' ' )"
    echo "-- substitution_scrub.py output (tail) --"; tail -n 12 "$TMP/scrub.out"
    # not `meterrows`: on a file that EXISTS but is empty, `grep -c` prints 0 and exits 1, so that
    # helper's `|| echo 0` fires on top of the 0 it already printed. An empty cleaned copy is exactly
    # the expected result here, so this arm counts its own way.
    SCRUBROWS="$( grep -c . "$TMP/scrubbed.jsonl" 2>/dev/null )"; [ -n "$SCRUBROWS" ] || SCRUBROWS=0
    [ "$RCSC" -eq 0 ] && [ "$SCRUBROWS" -eq 0 ] \
        && ok "I5 scrub: bench/substitution_scrub.py removes every fixture row from a gate-written log" \
        || no "I5 scrub: exit=$RCSC, $SCRUBROWS row(s) survived — see $TMP/scrub.out"
    [ "$SZ_BEFORE" = "$SZ_AFTER" ] \
        && ok "I5b scrub: the input log is never modified in place" \
        || no "I5b scrub: input changed size $SZ_BEFORE -> $SZ_AFTER"
    if python3 "$SCRUB" "$GATE_SINK" --out "$GATE_SINK" >/dev/null 2>&1; then
        no "I5c scrub: writing the cleaned copy OVER its input must be refused"
    else
        ok "I5c scrub: refuses to write the cleaned copy over its input"
    fi
    grep -qi 'removed' "$TMP/scrub.out" \
        && ok "I5d scrub: the run reports what it removed and why" \
        || no "I5d scrub: no removal report in the output"
else
    no "I5 scrub: bench/substitution_scrub.py does not exist"
fi
if [ -f "$SCHEMADOC" ]; then
    I6MISS=""
    for needle in 'RIPWIRE_METER_FIXTURE' 'substitution_scrub.py'; do
        grep -Fq "$needle" "$SCHEMADOC" || I6MISS="$I6MISS $needle"
    done
    [ -z "$I6MISS" ] && ok "I6 docs: SUBSTITUTION_METER.md carries the isolation contract and the scrub tool" \
        || no "I6 docs: SUBSTITUTION_METER.md is missing:$I6MISS"
fi

# ── I2: THE CANARY. No row in the operator's real log came from this run. ───────────────────────────
NOW_BYTES=0
[ -f "$REAL_METER_LOG" ] && NOW_BYTES="$( wc -c <"$REAL_METER_LOG" 2>/dev/null | tr -d ' ' )"
echo "  (operator log $REAL_METER_LOG: ${REAL_METER_BYTES} -> ${NOW_BYTES} bytes during this run;"
echo "   a delta here is concurrent REAL agent activity, which is why the assertion is provenance, not size)"
if [ -f "$REAL_METER_LOG" ]; then
    LEAKED="$( grep -c -F "$TMP" "$REAL_METER_LOG" 2>/dev/null )"
    [ -n "$LEAKED" ] || LEAKED=0
    [ "$LEAKED" -eq 0 ] \
        && ok "I2 isolation: the operator's meter log contains NO row from this run's fixtures" \
        || no "I2 isolation: $LEAKED fixture row(s) LEAKED into $REAL_METER_LOG — an arm escaped both layers"
else
    ok "I2 isolation: no operator meter log on this machine — nothing this run could have polluted"
fi

echo
if [ "$fail" -eq 0 ]; then echo "ALL PASS"; exit 0; else echo "SOME CHECKS FAILED"; exit 1; fi
