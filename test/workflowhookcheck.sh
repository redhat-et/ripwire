#!/usr/bin/env bash
# workflowhookcheck.sh — gate for the session-start workflow text: hooks/ripwire-workflow.md (the single source), the README
# block that shows it to people, and hooks/ripwire-workflow.sh, the Claude Code SessionStart hook that gives it to the agent
# (registered by default since 2026-12-02, lane WORKFLOW-DEFAULT; skills/install.sh --hook-workflow alone, --no-hook-workflow to
# skip it). Written before the hook and the installer flag existed (lane WORKFLOW-W3B, 2026-11-30).
#
# What it must do, and must never do, and the arms that hold it:
#   (A) the text, the README block and (when WORKFLOW_TEXT_REF names one) an outside copy agree BYTE FOR BYTE; the README holds
#       exactly one marked block; the text ends in one newline and holds no control byte the hook's no-jq path cannot quote
#   (B) the hook speaks on SessionStart: rc 0, one JSON object, hookEventName SessionStart, additionalContext == the text
#       (jq -r adds back the one trailing newline the hook drops, as the measured delivery did), with jq and without it
#   (C) OFF arms: RIPWIRE_WORKFLOW_HOOK=0|off|typo, outside a git work tree, inside .git, no ripwire on PATH give no output and
#       rc 0, and ON differs from OFF (COMMON_RULES GATE-CONTRACT 1); a hostile cwd cannot reach the text
#   (D) the installer. DEFAULT ON for Claude (lane WORKFLOW-DEFAULT, 2026-12-02): (D1) a plain skills install, --claude and
#       --hook alone each register exactly ONE workflow entry, and it is the only entry a plain install writes; (D2) the
#       opt-out (--no-hook-workflow, RIPWIRE_NO_WORKFLOW_HOOK=1) registers nothing: no settings.json on a fresh home, a user's
#       settings.json byte-identical; (D3) a re-run leaves one entry; (D4) --codex, --hermes and an explicit path, with no
#       flag, print no error and register nothing; (D5) RIPWIRE_WORKFLOW_HOOK= (empty) is off at run time — (C) pins it;
#       (D6) INSTALL.md's documented hook strip removes the default entry and keeps a user's hook; (D7) without jq a plain
#       install still succeeds, says it skipped the hook and writes no settings.json; (D9) neither does a temp file it cannot
#       create (mk_tmp's exit is contained); (D8) --hook-workflow with
#       --no-hook-workflow is refused. --hook-workflow keeps its meaning: exactly ONE SessionStart entry and nothing else,
#       idempotently, keeps other hooks and keys, refreshes a copy registered from another path, composes with --hook;
#       refused for another client; the registered command, run as Claude Code runs it, prints the text.
#       PREMISE: the arms count the registrations they inspected and FAIL on zero (#607)
#   (E) every `ripwire .` command the text names is a verb this gate runs on a fixture repo with the real binary (a new verb in
#       the text without an arm here fails), and each one runs
#   (V) VERBATIM-Q (2026-12-02): the how/where line asks for the user's question word for word (V1); no shipped text under
#       hooks/, skills/, docs/ or README.md asks for it "in your (own) words" (V2, counting the files it scanned); the text
#       grows at most 16 B (V3); verbatim questions still get the --for page and rank the named definition first (V4);
#       the clause is single-quoted, `--for='<the question word for word, each ' as '\''>'` since VERBATIM-Q-APOSTROPHE, in the text (V1) and no shipped
#       text double-quotes a verbatim-question clause (V5, counting the files it scanned)
#   (R) ROUTE-NEVER-CALLED (2026-12-03): the find-literal, add-feature, dead-code and where-defined lines each name their exact
#       command right after the arrow (--grep, --exemplar, --dead-code, --defs), counting the cue lines found
#   (P) PREFIX-NO-PROBE (2026-12-04): line 1 of every copy says ripwire is on PATH and needs no --version or which check
#       (P1, counting the copies inspected); the text is no larger than 1,881 B, PREFIX-NO-PROBE plus ZSH-LINE (P2)
#   (Z) ZSH-LINE (2026-12-04): every copy carries the owner-approved zsh glob-quoting line verbatim, right after the
#       search-on-your-own line (Z1, counting the copies inspected, FAIL on zero)
#   (X) EXEC BUDGET (WORKFLOW-HOOK-TIMEOUT, 2026-12-07): a speaking SessionStart run starts jq, git and ripwire at most once
#       each, wc at most once per memory file, and no other command (2 runs, each must speak; zero counted FAILS)
#
# Usage: test/workflowhookcheck.sh [PATH_TO_RIPWIRE]. Never touches the real ~/.claude or ~/.ripwire.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_WORKFLOW_HOOK RIPWIRE_NO_WORKFLOW_HOOK
TEXT="$ROOT/hooks/ripwire-workflow.md"
HOOK="$ROOT/hooks/ripwire-workflow.sh"
README="$ROOT/README.md"
MARK='<!-- ripwire-workflow-text: hooks/ripwire-workflow.md, kept byte-identical by test/workflowhookcheck.sh -->'
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -f "$TEXT" ] || { echo "workflowhookcheck: $TEXT missing"; exit 2; }
[ -x "$HOOK" ] || { echo "workflowhookcheck: $HOOK missing or not executable"; exit 2; }
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "workflowhookcheck: no ripwire binary at $BIN"; exit 2; }
JQ="$( command -v jq )" || { echo "workflowhookcheck: jq is required"; exit 2; }
GIT="$( command -v git )" || { echo "workflowhookcheck: git is required"; exit 2; }
BASHBIN="$( command -v bash )" || { echo "workflowhookcheck: bash is required"; exit 2; }   # by path: the arms' PATHs hold no bash

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
# PATHs holding exactly the tools under test: macOS ships /usr/bin/jq, so a PATH that keeps /usr/bin cannot prove the no-jq arm.
PBIN="$TMP/pbin"; NORW="$TMP/norw"; NOJQ="$TMP/nojq"; mkdir -p "$PBIN" "$NORW" "$NOJQ"
for tool in cat tr sed grep head dirname wc; do   # wc: the CLAUDE.md check sizes each memory file (hooks/ripwire-claudemd.sh)
    tp="$( command -v "$tool" )" || { echo "workflowhookcheck: $tool is required"; exit 2; }
    ln -s "$tp" "$NORW/$tool"; ln -s "$tp" "$NOJQ/$tool"
done
ln -s "$BIN" "$PBIN/ripwire"; ln -s "$JQ" "$PBIN/jq"; ln -s "$GIT" "$PBIN/git"
ln -s "$JQ" "$NORW/jq"; ln -s "$GIT" "$NORW/git"; ln -s "$BIN" "$NOJQ/ripwire"; ln -s "$GIT" "$NOJQ/git"
HPATH="$PBIN:/usr/bin:/bin"
FHOME="$TMP/home"; mkdir -p "$FHOME"
REPO="$TMP/repo"; mkdir -p "$REPO"
cat >"$REPO/app.py" <<'SRC'
def helper(x):
    return x + 1

def caller_one():
    return helper(1)

def unused_one():
    return 3
SRC
git -C "$REPO" init -q && git -C "$REPO" add app.py \
    && git -C "$REPO" -c user.name=t -c user.email=t@t commit -qm init || { echo "workflowhookcheck: fixture repo"; exit 2; }
PLAIN="$TMP/plain"; mkdir -p "$PLAIN"

echo "(A) one text, byte for byte"
nmark="$( grep -cxF -- "$MARK" "$README" )"
[ "$nmark" = 1 ] \
    && ok "README holds exactly one marked workflow block" || no "README holds $nmark marked workflow blocks (want 1)"
# The block: the marker line, then a ```text fence, then every line up to the closing ``` fence.
awk -v m="$MARK" '
    st == 0 && $0 == m { st = 1; next }
    st == 1 { if( $0 == "```text" ) { st = 2; next } else { exit 3 } }
    st == 2 { if( $0 == "```" ) { st = 3; exit } print }
    END { if( st != 3 ) exit 4 }' "$README" >"$TMP/readme_block"; ar=$?
blines="$( wc -l <"$TMP/readme_block" | tr -d ' ' )"
[ "$ar" = 0 ] && [ "$blines" -gt 0 ] \
    && ok "README block extracted: $blines lines in a \`\`\`text fence right under the marker" \
    || no "README block not extracted (awk rc $ar, $blines lines): the marker must sit right above a \`\`\`text fence that closes"
cmp -s "$TMP/readme_block" "$TEXT" \
    && ok "README block == hooks/ripwire-workflow.md ($( wc -c <"$TEXT" | tr -d ' ' ) B)" \
    || { no "README block differs from hooks/ripwire-workflow.md:"; diff "$TEXT" "$TMP/readme_block" | head -8; }
if [ -n "${WORKFLOW_TEXT_REF:-}" ]; then
    cmp -s "$WORKFLOW_TEXT_REF" "$TEXT" && ok "hooks/ripwire-workflow.md == WORKFLOW_TEXT_REF ($WORKFLOW_TEXT_REF)" \
        || no "hooks/ripwire-workflow.md differs from WORKFLOW_TEXT_REF ($WORKFLOW_TEXT_REF)"
else
    echo "  NOTE  WORKFLOW_TEXT_REF unset: no outside copy compared"
fi
[ "$( tail -c 1 "$TEXT" | od -An -c | tr -d ' ' )" = '\n' ] && [ "$( tail -c 2 "$TEXT" | od -An -c | tr -d ' ' )" != '\n\n' ] \
    && ok "the text ends in exactly one newline" || no "the text must end in exactly one newline"
LC_ALL=C grep -q "$( printf '[\001-\011\013-\037\177]' )" "$TEXT" \
    && no "the text holds a control byte (tab, CR, ...): the hook's no-jq quoting covers only \\\\, \" and newline" \
    || ok "no control byte but newline in the text"

# payload CWD [EVENT] — a SessionStart payload in the documented shape (code.claude.com/docs/en/hooks).
payload()
{
    "$JQ" -cn --arg c "$1" --arg e "${2:-SessionStart}" \
        '{session_id:"sess-fixture", transcript_path:"/x/sess-fixture.jsonl", cwd:$c, hook_event_name:$e, source:"startup"}'
}
# hook JSON PATH [ENV...] — HOUT = stdout, HRC = status; every path must exit 0.
HRC=0
hook()
{
    _j="$1"; _p="$2"; shift 2
    HOUT="$( printf '%s' "$_j" | env HOME="$FHOME" CLAUDE_CONFIG_DIR="$FHOME/.claude" PATH="$_p" "$@" "$BASHBIN" "$HOOK" )"   # hermetic: never the real user CLAUDE.md
    HRC=$?
    [ "$HRC" -eq 0 ] || no "exit status $HRC (every path must exit 0) for: $*"
}
# delivered — the additionalContext of HOUT, as `jq -r` prints it (one trailing newline added back), into $TMP/ctx.
delivered(){ printf '%s' "$HOUT" | "$JQ" -r '.hookSpecificOutput.additionalContext' >"$TMP/ctx" 2>/dev/null; }

# The two lines that send the agent to --exemplar before it writes and to --edit-check AFTER it changes a signature
# (lane WORKFLOW-EXEMPLAR, 2026-12-01): every copy of the text must carry both, on one line each. WORKFLOW-TEXT-DIET (2026-12-06)
# folded the "add a feature" line and the "new function, helper or test" line into one (both named --exemplar). --edit-check compares the
# symbol with git HEAD, so run before the edit it reports status="unchanged": no copy may send the agent there before the edit.
for copy in "$TEXT" "$TMP/readme_block"; do
    cn="$( basename "$copy" )"
    grep -qxF -- "- add a feature, or write a new function, helper or test → \`ripwire . --exemplar='<what it does in plain words>'\`, and reuse or imitate what it names; change behaviour → \`ripwire . --for='<the change in plain words>'\`" "$copy" \
        && ok "$cn names --exemplar before writing" || no "$cn lacks the --exemplar line"
    grep -qxF -- "- after changing a function's signature or behaviour → \`ripwire . --edit-check=X\` (the callers it now breaks)" "$copy" \
        && ok "$cn names --edit-check after changing a signature" || no "$cn lacks the --edit-check line"
    grep -F -- '--edit-check' "$copy" | grep -qiw 'before' \
        && no "$cn sends the agent to --edit-check before the edit (it reports unchanged against HEAD then)" \
        || ok "$cn never names --edit-check before the edit"
done

echo "(B) the hook speaks on SessionStart"
hook "$( payload "$REPO" )" "$HPATH"
ON_OUT="$HOUT"
[ "$( printf '%s' "$HOUT" | "$JQ" -s 'length' 2>/dev/null )" = 1 ] \
    && ok "one JSON object" || no "not one JSON object: $( printf '%s' "$HOUT" | head -c 160 )"
[ "$( printf '%s' "$HOUT" | "$JQ" -r '.hookSpecificOutput.hookEventName' 2>/dev/null )" = SessionStart ] \
    && ok "hookEventName SessionStart" || no "hookEventName missing or wrong"
printf '%s' "$HOUT" | grep -q 'permissionDecision\|"decision"' && no "a context hook must not carry a decision" || ok "no decision field"
delivered; cmp -s "$TMP/ctx" "$TEXT" && ok "additionalContext == hooks/ripwire-workflow.md (with jq)" \
    || { no "additionalContext differs from the text (with jq):"; diff "$TEXT" "$TMP/ctx" | head -6; }
hook "$( payload "$REPO" )" "$NOJQ"
delivered; cmp -s "$TMP/ctx" "$TEXT" && ok "additionalContext == hooks/ripwire-workflow.md (no jq on PATH: the printf path)" \
    || { no "additionalContext differs from the text (no jq):"; printf '%s' "$HOUT" | head -c 200; echo; }
# escarm WHAT SUFFIX — a cwd the payload must ESCAPE, on the NO-JQ path: the flat scan has to match the whole value and
# decode it. Cut at the first \" (or left doubled, or left as a literal \t) the path does not exist, `git -C` answers
# nothing, and the hook stays silent inside an ELIGIBLE repository — an omission no reader could attribute. The jq arm
# above cannot see this, and the hostile-cwd arm in (C) drives a quote only with jq on PATH.
escarm()
{
    _er="$TMP/esc$2"
    mkdir -p "$_er" && git -C "$_er" init -q || { no "fixture: no repo at a cwd holding $1"; return 0; }
    hook "$( payload "$_er" )" "$NOJQ"
    delivered; cmp -s "$TMP/ctx" "$TEXT" \
        && ok "no jq, cwd holding $1: the text is delivered" \
        || no "no jq, cwd holding $1: not the text: $( printf '%s' "$HOUT" | head -c 120 )"
}
escarm 'a double quote' '"q'
escarm 'a backslash' '\b'
escarm 'a tab' "$( printf 't\tb' )"

echo "(C) OFF arms say nothing"
off=0
offarm(){ if [ -z "$HOUT" ]; then ok "$1: no output"; off=$(( off + 1 )); else no "$1: spoke: $( printf '%s' "$HOUT" | head -c 120 )"; fi; }
hook "$( payload "$REPO" )" "$HPATH" RIPWIRE_WORKFLOW_HOOK=0;    offarm "RIPWIRE_WORKFLOW_HOOK=0"
hook "$( payload "$REPO" )" "$HPATH" RIPWIRE_WORKFLOW_HOOK=off;  offarm "RIPWIRE_WORKFLOW_HOOK=off"
hook "$( payload "$REPO" )" "$HPATH" RIPWIRE_WORKFLOW_HOOK=yse;  offarm "RIPWIRE_WORKFLOW_HOOK=yse (an unknown value is off)"
hook "$( payload "$REPO" )" "$HPATH" RIPWIRE_WORKFLOW_HOOK=;     offarm "RIPWIRE_WORKFLOW_HOOK= (set but empty is off, not the unset default)"
hook "$( payload "$PLAIN" )" "$HPATH";                           offarm "outside a git work tree"
hook "$( payload "$REPO/.git" )" "$HPATH";                       offarm "inside .git"
hook "$( payload "$REPO" )" "$NORW";                             offarm "no ripwire on PATH"
hook "$( payload "$REPO" SessionEnd )" "$HPATH";                 offarm "another event (SessionEnd)"
hook '{not json' "$HPATH"
[ "$HRC" = 0 ] \
    && ok "malformed input: rc 0" || no "malformed input: rc $HRC"
hook "$( payload "$REPO" )" "$HPATH" RIPWIRE_WORKFLOW_HOOK=1
[ "$HOUT" = "$ON_OUT" ] \
    && ok "RIPWIRE_WORKFLOW_HOOK=1 speaks, byte-identical to the default" || no "RIPWIRE_WORKFLOW_HOOK=1 differs from the default"
[ "$off" -ge 8 ] && [ -n "$ON_OUT" ] && [ "$ON_OUT" != "$( printf '%s' "$( payload "$REPO" )" | env HOME="$FHOME" PATH="$HPATH" RIPWIRE_WORKFLOW_HOOK=0 "$BASHBIN" "$HOOK" )" ] \
    && ok "premise: ON output differs from OFF ($off OFF arms seen silent)" || no "premise: ON == OFF, or only $off OFF arms seen"
EVIL="$TMP/repo\"; echo pwned; \$(touch $TMP/owned)"
mkdir -p "$EVIL" && git -C "$EVIL" init -q
hook "$( payload "$EVIL" )" "$HPATH"
[ "$HOUT" = "$ON_OUT" ] && [ ! -e "$TMP/owned" ] && ok "a hostile cwd gives byte-identical output and runs nothing" \
    || no "a hostile cwd changed the output or ran a command"

echo "(D) the installer registers it by default for Claude Code; --no-hook-workflow skips it"
inspected=0; wfseen=0
# reg SETTINGS — WF = workflow entries (any event), ALL = hook commands of every event, both counted into the premise totals.
reg()
{
    if [ -f "$1" ]; then
        WF="$( "$JQ" '[.hooks // {} | .[]?[]?.hooks[]? | select((.command // "") | test("/hooks/ripwire-workflow\\.sh'"'"'?$"))] | length' "$1" )"
        ALL="$( "$JQ" '[.hooks // {} | .[]?[]?.hooks[]?] | length' "$1" )"
    else
        WF=0; ALL=0
    fi
    inspected=$(( inspected + ALL )); wfseen=$(( wfseen + WF ))
}
inst(){ _cfg="$1"; shift; env HOME="$FHOME" CLAUDE_CONFIG_DIR="$_cfg" PATH="$HPATH" bash "$ROOT/skills/install.sh" "$@" >"$TMP/inst.out" 2>&1; IRC=$?; }

# (D1) the default: a plain skills install, --claude and --hook alone
CFG="$TMP/cfg-plain"; mkdir -p "$CFG"
inst "$CFG"; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$WF" = 1 ] && [ "$ALL" = 1 ] \
    && ok "(D1) plain skills install: rc 0, one workflow entry, and it is the only hook entry in settings.json" \
    || no "(D1) plain skills install: rc $IRC, $WF workflow entries, $ALL hook commands (want 1 and 1)"
"$JQ" -e '(.hooks | keys) == ["SessionStart"] and .hooks.SessionStart[0].matcher == "startup|clear|compact"' "$CFG/settings.json" >/dev/null 2>&1 \
    && ok "(D1) the default entry is SessionStart (matcher startup|clear|compact), no other event" \
    || no "(D1) settings after a plain install: $( head -c 300 "$CFG/settings.json" 2>/dev/null )"
grep -q 'RIPWIRE_WORKFLOW_HOOK=0' "$TMP/inst.out" && grep -q -- '--no-hook-workflow' "$TMP/inst.out" \
    && ok "(D1) the default install discloses the entry, its run-time switch and the install-time opt-out" \
    || no "(D1) no disclosure of the default entry: $( head -c 200 "$TMP/inst.out" )"
CFG="$TMP/cfg-claude"; mkdir -p "$CFG"
inst "$CFG" --claude; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$WF" = 1 ] \
    && ok "(D1) --claude: rc 0, one workflow entry" || no "(D1) --claude: rc $IRC, $WF workflow entries"
CFG="$TMP/cfg-hook"; mkdir -p "$CFG"
inst "$CFG" --hook; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$ALL" -gt 1 ] && [ "$WF" = 1 ] \
    && ok "(D1) --hook alone: $ALL hook commands registered, exactly one of them the workflow hook" \
    || no "(D1) --hook alone: rc $IRC, $ALL hook commands, $WF workflow entries (want >1 and 1)"
CFG="$TMP/cfg-primer"; mkdir -p "$CFG"
inst "$CFG" --hook-subagent-primer; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$ALL" -gt 0 ] && [ "$WF" = 0 ] \
    && ok "(D1) --hook-subagent-primer alone stays its own narrow installer: $ALL hook command(s), no workflow entry" \
    || no "(D1) --hook-subagent-primer alone: rc $IRC, $ALL hook commands, $WF workflow entries (want >0 and 0)"

# (D3) a re-run of the default leaves one entry
CFG="$TMP/cfg-plain"
inst "$CFG"; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$WF" = 1 ] && grep -q 'already registered' "$TMP/inst.out" \
    && ok "(D3) plain install re-run: still exactly one entry, reported as already registered" \
    || no "(D3) plain install re-run: rc $IRC, $WF workflow entries"
CFG="$TMP/cfg-hook"
inst "$CFG" --hook; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$WF" = 1 ] \
    && ok "(D3) --hook re-run: still exactly one workflow entry" || no "(D3) --hook re-run: rc $IRC, $WF workflow entries"

# (D2) the opt-out writes nothing
CFG="$TMP/cfg-optout"; mkdir -p "$CFG"
inst "$CFG" --no-hook-workflow
[ "$IRC" = 0 ] && [ ! -e "$CFG/settings.json" ] && [ -d "$CFG/skills" ] && grep -q 'skipped the workflow hook' "$TMP/inst.out" \
    && ok "(D2) --no-hook-workflow: rc 0, skills installed, no settings.json written (as a plain install before the default)" \
    || no "(D2) --no-hook-workflow: rc $IRC, settings.json $( [ -e "$CFG/settings.json" ] && echo written || echo absent ): $( head -c 200 "$TMP/inst.out" )"
CFG="$TMP/cfg-optenv"; mkdir -p "$CFG"
env HOME="$FHOME" CLAUDE_CONFIG_DIR="$CFG" PATH="$HPATH" RIPWIRE_NO_WORKFLOW_HOOK=1 bash "$ROOT/skills/install.sh" >"$TMP/inst.out" 2>&1; IRC=$?
[ "$IRC" = 0 ] && [ ! -e "$CFG/settings.json" ] && [ -d "$CFG/skills" ] \
    && ok "(D2) RIPWIRE_NO_WORKFLOW_HOOK=1 (the curl installers' pass-through): rc 0, no settings.json" \
    || no "(D2) RIPWIRE_NO_WORKFLOW_HOOK=1: rc $IRC, settings.json $( [ -e "$CFG/settings.json" ] && echo written || echo absent )"
CFG="$TMP/cfg-optuser"; mkdir -p "$CFG"
printf '{"theme":"dark","hooks":{"SessionStart":[{"matcher":"startup","hooks":[{"type":"command","command":"/x/mine.sh"}]}]}}\n' >"$CFG/settings.json"
cp "$CFG/settings.json" "$TMP/optuser.before"
inst "$CFG" --no-hook-workflow
[ "$IRC" = 0 ] && cmp -s "$CFG/settings.json" "$TMP/optuser.before" \
    && ok "(D2) --no-hook-workflow over a user's settings.json: byte-identical" \
    || no "(D2) --no-hook-workflow changed a user's settings.json (rc $IRC)"
CFG="$TMP/cfg-optenvwf"; mkdir -p "$CFG"
env HOME="$FHOME" CLAUDE_CONFIG_DIR="$CFG" PATH="$HPATH" RIPWIRE_NO_WORKFLOW_HOOK=1 bash "$ROOT/skills/install.sh" --hook-workflow >"$TMP/inst.out" 2>&1; IRC=$?
reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$WF" = 1 ] \
    && ok "(D2) an explicit --hook-workflow wins over RIPWIRE_NO_WORKFLOW_HOOK in the environment" \
    || no "(D2) RIPWIRE_NO_WORKFLOW_HOOK=1 --hook-workflow: rc $IRC, $WF workflow entries (want 1)"
CFG="$TMP/cfg-hookopt"; mkdir -p "$CFG"
inst "$CFG" --hook --no-hook-workflow; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$ALL" -gt 0 ] && [ "$WF" = 0 ] \
    && ok "(D2) --hook --no-hook-workflow: $ALL advisory hook commands, no workflow entry" \
    || no "(D2) --hook --no-hook-workflow: rc $IRC, $ALL hook commands, $WF workflow entries (want >0 and 0)"

# (D8) contradictory flags are refused before anything is installed
CFG="$TMP/cfg-contra"; mkdir -p "$CFG"
inst "$CFG" --hook-workflow --no-hook-workflow
[ "$IRC" = 2 ] && [ ! -e "$CFG/settings.json" ] && [ ! -e "$CFG/skills" ] \
    && ok "(D8) --hook-workflow --no-hook-workflow: refused (rc 2), nothing written" \
    || no "(D8) --hook-workflow --no-hook-workflow: rc $IRC"

# (D4) other clients, with no flag: no error, nothing registered in Claude's settings
for client in --codex --hermes "$TMP/explicit-skills"; do
    CFG="$TMP/cfg-other"; rm -rf "$CFG"; mkdir -p "$CFG"
    env HOME="$FHOME" CLAUDE_CONFIG_DIR="$CFG" AGENTS_HOME="$TMP/agents" CODEX_HOME="$TMP/codex" HERMES_HOME="$TMP/hermes" \
        PATH="$HPATH" bash "$ROOT/skills/install.sh" "$client" >"$TMP/inst.out" 2>"$TMP/inst.err"; IRC=$?
    [ "$IRC" = 0 ] && [ ! -s "$TMP/inst.err" ] && [ ! -e "$CFG/settings.json" ] && ! grep -q 'workflow' "$TMP/inst.out" \
        && ok "(D4) ${client##*/} with no flag: rc 0, no error, no Claude settings.json, no workflow line" \
        || no "(D4) ${client##*/}: rc $IRC, stderr [$( head -c 160 "$TMP/inst.err" )], settings.json $( [ -e "$CFG/settings.json" ] && echo written || echo absent )"
done
CFG="$TMP/cfg-codexopt"; mkdir -p "$CFG"
env HOME="$FHOME" CLAUDE_CONFIG_DIR="$CFG" AGENTS_HOME="$TMP/agents" CODEX_HOME="$TMP/codex" PATH="$HPATH" \
    bash "$ROOT/skills/install.sh" --codex --no-hook-workflow >"$TMP/inst.out" 2>"$TMP/inst.err"; IRC=$?
[ "$IRC" = 0 ] && [ ! -s "$TMP/inst.err" ] && [ ! -e "$CFG/settings.json" ] \
    && ok "(D4) --codex --no-hook-workflow: accepted (the opt-out of a Claude-only hook is a no-op there)" \
    || no "(D4) --codex --no-hook-workflow: rc $IRC, stderr [$( head -c 160 "$TMP/inst.err" )]"

# (D6) INSTALL.md's documented hook strip ("**3. Hooks**"), run as written, removes the default entry and keeps a user's hook
SHOME="$TMP/striphome"; mkdir -p "$SHOME"
env HOME="$SHOME" CLAUDE_CONFIG_DIR="$SHOME/.claude" CODEX_HOME="$SHOME/.codex" PATH="$HPATH" bash "$ROOT/skills/install.sh" >"$TMP/inst.out" 2>&1; IRC=$?
"$JQ" '.hooks.SessionStart += [{matcher:"startup",hooks:[{type:"command",command:"/x/mine.sh"}]}]' "$SHOME/.claude/settings.json" >"$TMP/s6" 2>/dev/null \
    && mv "$TMP/s6" "$SHOME/.claude/settings.json"
reg "$SHOME/.claude/settings.json"; wfBefore="$WF"
STRIP="$( awk '/^\*\*3\. Hooks\*\*/{s=1} s&&/^```bash$/{c=1;next} c&&/^```$/{exit} c' "$ROOT/INSTALL.md" )"
if [ -z "$STRIP" ]; then
    no "(D6) INSTALL.md has no \`\`\`bash block after \"**3. Hooks**\" — the strip this arm runs is gone"
else
    ( cd "$TMP" && env HOME="$SHOME" CLAUDE_CONFIG_DIR="$SHOME/.claude" CODEX_HOME="$SHOME/.codex" PATH="$HPATH" sh -c "$STRIP" ) >"$TMP/strip.out" 2>&1
    reg "$SHOME/.claude/settings.json"
    mine="$( "$JQ" '[.. | objects | select(.command? == "/x/mine.sh")] | length' "$SHOME/.claude/settings.json" 2>/dev/null )"
    [ "$IRC" = 0 ] && [ "$wfBefore" = 1 ] && [ "$WF" = 0 ] && [ "$mine" = 1 ] \
        && ok "(D6) the documented strip removes the default workflow entry ($wfBefore before, 0 after) and keeps the user's hook" \
        || no "(D6) strip: install rc $IRC, workflow entries $wfBefore before, $WF after, user hook kept $mine (want 1, 0, 1)"
fi

# (D7) without jq the default is skipped, never fatal: the skills still install and settings.json is not created
NOJQI="$TMP/nojq-install"; mkdir -p "$NOJQI"
for d in /bin /usr/bin; do
    for t in "$d"/*; do
        n="${t##*/}"; [ "$n" = jq ] || [ -e "$NOJQI/$n" ] || ln -s "$t" "$NOJQI/$n"
    done
done
CFG="$TMP/cfg-nojq"; mkdir -p "$CFG"
env HOME="$FHOME" CLAUDE_CONFIG_DIR="$CFG" PATH="$NOJQI" "$BASHBIN" "$ROOT/skills/install.sh" >"$TMP/inst.out" 2>&1; IRC=$?
[ "$IRC" = 0 ] && [ -d "$CFG/skills" ] && [ ! -e "$CFG/settings.json" ] && grep -q 'skipped the workflow hook: it needs jq' "$TMP/inst.out" \
    && ok "(D7) no jq on PATH: rc 0, skills installed, the hook skipped with a reason, no settings.json" \
    || no "(D7) no jq: rc $IRC, skills $( [ -d "$CFG/skills" ] && echo yes || echo no ), settings.json $( [ -e "$CFG/settings.json" ] && echo written || echo absent ): $( tail -c 200 "$TMP/inst.out" )"

# (D9) a temp file the default cannot create is skipped, never fatal: mk_tmp exits on failure, and before #974's fix that exit
#      ended the whole skills install (rc 1) over an optional hook. A mktemp shim first on PATH fails for the settings.json
#      template and for the template-less fallback, and passes every other call to the real mktemp. PREMISE: the shim saw
#      at least one refused call, else the arm proves nothing.
SHIM="$TMP/mktemp-shim"; mkdir -p "$SHIM"; REALMKTEMP="$( PATH="$HPATH" command -v mktemp )"
printf '#!/bin/sh\ncase "$#:${1-}" in 0:|*settings.json.tmp.*) echo x >>"%s"; exit 1 ;; esac\nexec "%s" "$@"\n' "$SHIM/refused" "$REALMKTEMP" >"$SHIM/mktemp"
chmod +x "$SHIM/mktemp"
CFG="$TMP/cfg-notmp"; mkdir -p "$CFG"
env HOME="$FHOME" CLAUDE_CONFIG_DIR="$CFG" PATH="$SHIM:$HPATH" bash "$ROOT/skills/install.sh" >"$TMP/inst.out" 2>&1; IRC=$?
refused="$( wc -l <"$SHIM/refused" 2>/dev/null | tr -d ' ' )"; reg "$CFG/settings.json"
[ "${refused:-0}" -gt 0 ] && [ "$IRC" = 0 ] && [ -d "$CFG/skills" ] && [ "$WF" = 0 ] && grep -q 'skipped the workflow hook: registering it failed' "$TMP/inst.out" \
    && ok "(D9) no temp file for settings.json ($refused mktemp call(s) refused): rc 0, skills installed, the hook skipped with a reason" \
    || no "(D9) no temp file: $refused refused, rc $IRC, skills $( [ -d "$CFG/skills" ] && echo yes || echo no ), $WF workflow entries: $( tail -c 240 "$TMP/inst.out" )"

# --hook-workflow: its own hook-only install, unchanged
CFG="$TMP/cfg-wf"; mkdir -p "$CFG"
printf '{"theme":"dark","hooks":{"PreToolUse":[{"matcher":"Bash","hooks":[{"type":"command","command":"/x/other.sh"}]}]}}\n' >"$CFG/settings.json"
inst "$CFG" --hook-workflow; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$WF" = 1 ] \
    && ok "--hook-workflow: rc 0, one workflow entry" || no "--hook-workflow: rc $IRC, $WF workflow entries"
grep -q 'RIPWIRE_WORKFLOW_HOOK=0' "$TMP/inst.out" \
    && ok "the installer discloses the entry and its off switch" || no "no disclosure: $( head -c 200 "$TMP/inst.out" )"
"$JQ" -e '(.hooks.SessionStart | length) == 1 and .hooks.SessionStart[0].matcher == "startup|clear|compact"
          and .hooks.PreToolUse[0].hooks[0].command == "/x/other.sh" and .theme == "dark"
          and ([.hooks | keys[] | select(. != "SessionStart" and . != "PreToolUse")] | length) == 0' "$CFG/settings.json" >/dev/null \
    && ok "SessionStart only (matcher startup|clear|compact); other hooks and keys kept; no other event registered" \
    || no "settings after --hook-workflow: $( head -c 300 "$CFG/settings.json" )"
inst "$CFG" --hook-workflow; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$WF" = 1 ] \
    && ok "re-run: still exactly one entry" || no "re-run: rc $IRC, $WF entries"
"$JQ" '.hooks.SessionStart[0].hooks[0].command = "/opt/homebrew/share/ripwire/hooks/ripwire-workflow.sh"' "$CFG/settings.json" >"$TMP/s2" \
    && mv "$TMP/s2" "$CFG/settings.json" || no "fixture: could not rewrite the registered command"
inst "$CFG" --hook-workflow; reg "$CFG/settings.json"
CMD="$( "$JQ" -r '.hooks.SessionStart[0].hooks[0].command' "$CFG/settings.json" )"
# dequote CMD — the SCRIPT a registered command runs. hook_cmd (skills/install.sh) single-quotes a command whose path
# holds a space or another shell-special character, and jqIsScript there reads the script back out from between those
# quotes. The compare below needs the same reading: under such a path the entry is registered correctly — the arm after
# it runs the command and gets the text — so a raw compare against the unquoted path FAILS on a correct install, which
# would be a defect in this gate rather than a finding about the installer.
dequote(){ _d="$1"; case "$_d" in "'"*"'") _d="${_d#\'}"; _d="${_d%\'}" ;; esac; printf '%s' "$_d"; }
# PREMISE for that compare: this checkout's $ROOT holds no space, so the quoted spelling never reaches it here and the
# reading above would go unexercised — passing whether or not it is right. Drive both of hook_cmd's spellings through it.
SPACED="$TMP/a b/hooks/ripwire-workflow.sh"
[ "$( dequote "'$SPACED'" )" = "$SPACED" ] && [ "$( dequote "$SPACED" )" = "$SPACED" ] \
    && ok "premise: the registered-command compare reads a single-quoted path (a checkout under a path with a space)" \
    || no "premise: dequote does not recover $SPACED from both of hook_cmd's spellings"
[ "$WF" = 1 ] && [ "$( dequote "$CMD" )" = "$ROOT/hooks/ripwire-workflow.sh" ] && ok "another copy's registration is refreshed, not duplicated" \
    || no "refresh: $WF entries, command $CMD"
# Claude Code runs the command string through a shell, with the payload on stdin.
HOUT="$( printf '%s' "$( payload "$REPO" )" | env HOME="$FHOME" PATH="$HPATH" bash -c "$CMD" )"
delivered; cmp -s "$TMP/ctx" "$TEXT" \
    && ok "the registered command prints the text" || no "the registered command did not print the text"
CFG="$TMP/cfg-both"; mkdir -p "$CFG"
inst "$CFG" --hook --hook-workflow; reg "$CFG/settings.json"
# the script out of hook_cmd's quotes first (as dequote above): a checkout under a spaced path registers it single-quoted
nudge="$( "$JQ" '[.hooks.PreToolUse[]?.hooks[]? | select(.command | sub("^'"'"'"; "") | sub("'"'"'$"; "") | endswith("/hooks/ripwire-nudge.sh"))] | length' "$CFG/settings.json" )"
[ "$IRC" = 0 ] && [ "$WF" = 1 ] && [ "$nudge" = 1 ] && ok "--hook --hook-workflow: both installed in one run" \
    || no "--hook --hook-workflow: rc $IRC, workflow $WF, nudge $nudge"
CFG="$TMP/cfg-codex"; mkdir -p "$CFG"
env HOME="$FHOME" CLAUDE_CONFIG_DIR="$CFG" AGENTS_HOME="$TMP/agents" CODEX_HOME="$TMP/codex" PATH="$HPATH" \
    bash "$ROOT/skills/install.sh" --codex --hook-workflow >"$TMP/inst.out" 2>&1; IRC=$?
reg "$CFG/settings.json"
[ "$IRC" = 2 ] && [ "$WF" = 0 ] \
    && ok "--codex --hook-workflow: refused (rc 2), nothing registered" || no "--codex --hook-workflow: rc $IRC, $WF entries"
[ "$inspected" -gt 0 ] && [ "$wfseen" -gt 0 ] \
    && ok "premise: $inspected hook registrations inspected, $wfseen of them workflow entries in the ON arms" \
    || no "premise: $inspected registrations inspected, $wfseen workflow entries: the OFF arms above prove nothing"

echo "(E) the commands the text names run"
grep -o '`ripwire \.[^`]*`' "$TEXT" | sed -E 's/^`ripwire \.//; s/`$//; s/^ *//; s/=.*//' | sort -u >"$TMP/verbs"
nv="$( grep -c '' "$TMP/verbs" )"
[ "$nv" -gt 0 ] \
    && ok "premise: $nv distinct command forms named in the text" || no "premise: no \`ripwire .\` command found in the text"
while IFS= read -r v; do
    case "$v" in
        "")              args=() ;;
        --for)           args=( --for="where is helper called" ) ;;
        --defs)          args=( --defs=helper ) ;;
        --callers)       args=( --callers=helper ) ;;
        --impact)        args=( --impact=helper ) ;;
        --grep)          args=( --grep="return x" ) ;;
        --dead-code)     args=( --dead-code ) ;;
        --exemplar)      args=( --exemplar="return x plus one" ) ;;
        --edit-check)    args=( --edit-check=helper ) ;;
        --quality-delta) args=( --quality-delta ) ;;
        *) no "the text names \`ripwire . $v\` and this gate has no arm for it: add one"; continue ;;
    esac
    ( cd "$REPO" && "$BIN" . ${args[@]+"${args[@]}"} --legend=compact >"$TMP/e.out" 2>&1 ); r=$?
    # bash 3.2 cannot parse a $( ) inside a case arm: the size and the head are taken before the case
    eb="$( wc -c <"$TMP/e.out" | tr -d ' ' )"; eh="$( head -c 200 "$TMP/e.out" )"; vn="${v:-(map)}"
    case "$v:$r" in
        *:0|--quality-delta:2) ok "\`ripwire . $vn\`: rc $r, $eb B" ;;
        *) no "\`ripwire . $vn\` rc $r: $eh" ;;
    esac
done <"$TMP/verbs"

echo "(V) the --for line asks for the user's question as asked (lane VERBATIM-Q, X4 lever 1, 2026-12-02)"
# (V1) the how/where line of the text asks for the question word for word, not a paraphrase, in the exact single-quoted
#      clause the owner approved 2026-12-02 (CodeRabbit round): single quotes keep a backtick or $ in the question inert
VCLAUSE="--for='<the question word for word, each ' as '\\''>'"
nhow="$( grep -c 'how does X work' "$TEXT" )"
if [ "$nhow" = 1 ] && grep 'how does X work' "$TEXT" | grep -qF -- "\`ripwire . $VCLAUSE\`"; then
    ok "(V1) the text's one how-does-X-work line carries the exact clause \`ripwire . $VCLAUSE\`"
else
    no "(V1) $nhow how-does-X-work line(s) in the text; the line: $( grep 'how does X work' "$TEXT" | head -1 )"
fi
# (V2) no shipped text asks for a paraphrase: hooks/, skills/, docs/ and README.md. PREMISE: the files scanned are counted.
nscan=0; para=""
while IFS= read -r f; do
    nscan=$(( nscan + 1 ))
    if grep -q -E 'in your (own )?words' "$f"; then para="$para ${f#"$ROOT"/}"; fi
done < <( find "$ROOT/hooks" "$ROOT/skills" "$ROOT/docs" -type f \( -name '*.md' -o -name '*.sh' -o -name '*.txt' \) 2>/dev/null; echo "$ROOT/README.md" )
if [ "$nscan" -gt 0 ] && [ -z "$para" ]; then
    ok "(V2) $nscan shipped text files scanned, none asks for the question \"in your (own) words\""
else
    no "(V2) $nscan files scanned; still asking for a paraphrase:${para:- (none, but nothing was scanned)}"
fi
# (V5) no shipped text double-quotes the verbatim-question clause: inside "..." a backtick or $ the user typed would run in
#      the shell. Scans hooks/, skills/, docs/, README.md and src/wrap.h; PREMISE: the files scanned are counted, zero FAILS.
nscan=0; dq=""
while IFS= read -r f; do
    nscan=$(( nscan + 1 ))
    if grep -q -E -- '--for=\\?"<[^"]*(word for word|as asked)' "$f"; then dq="$dq ${f#"$ROOT"/}"; fi
done < <( find "$ROOT/hooks" "$ROOT/skills" "$ROOT/docs" -type f \( -name '*.md' -o -name '*.sh' -o -name '*.txt' \) 2>/dev/null; echo "$ROOT/README.md"; echo "$ROOT/src/wrap.h" )
if [ "$nscan" -gt 0 ] && [ -z "$dq" ]; then
    ok "(V5) $nscan shipped text files scanned, none double-quotes the verbatim-question --for clause"
else
    no "(V5) $nscan files scanned; a double-quoted verbatim-question --for clause in:${dq:- (none, but nothing was scanned)}"
fi
# (V3) size pin: the text grows by at most 16 B over the 1,748 B it holds after WORKFLOW-TEXT-DIET (2026-12-06: two pairs of
#      lines naming one verb folded, the done line made "once"; 1,881 B after ZSH-LINE, 1,774 B after WORKFLOW-QUOTE, 1,455 B on d46e04e80)
tb="$( wc -c <"$TEXT" | tr -d ' ' )"
[ "$tb" -le $(( 1748 + 16 )) ] \
    && ok "(V3) the text is $tb B, at most 16 B over the 1,748 B after WORKFLOW-TEXT-DIET" \
    || no "(V3) the text is $tb B, more than 16 B over the 1,748 B after WORKFLOW-TEXT-DIET"
# (V4) route pin on the fixture repo with the binary under test: a verbatim how question naming two symbols in backticks
#      gets the --for page (not a verb route); a verbatim where-defined question naming one still ranks that definition first.
#      (BUILD asked for the second to route to --defs: no --for route to --defs existed on main d46e04e80. S2 SUBJECT-ROUTE #909
#      added one: the where-defined question is now answered by `--defs=helper`, its row <d n="helper" p="app.py:1" e="2">; that
#      row counts as the definition ranked first, in either form. Train 0.7.1.)
VQ="$( cd "$REPO" && "$BIN" . --for='how does `caller_one` use `helper`?' 2>/dev/null )"
case "$VQ" in
    *'<ctx '*'schema="ripwire.for/v1"'*) ok "(V4) a verbatim how question with two backticked symbols gets the --for page" ;;
    *) no "(V4) the verbatim how question was not answered by the --for page: $( printf '%s' "$VQ" | grep -v '^<!--' | head -c 160 )" ;;
esac
VW="$( cd "$REPO" && "$BIN" . --for='where is `helper` defined?' 2>/dev/null | perl -pe 's/<!--.*?-->//g' \
       | sed -E 's#<d n="([A-Za-z_]+)"[^>]* p="(app\.py):([0-9]+)"[^>]* e="([0-9]+)"#\2:\3-\4 \1#' \
       | grep -o 'app\.py:[0-9-]* [A-Za-z_]*' | head -1 )"
[ "$VW" = "app.py:1-2 helper" ] \
    && ok "(V4) a verbatim where-defined question ranks the named definition first ($VW)" \
    || no "(V4) the verbatim where-defined question's first row is [$VW], not helper's definition app.py:1-2"
# (V6) VERBATIM-Q-APOSTROPHE (2026-12-03): the clause, taken LITERALLY as every shipped copy spells it, passes any question
#      through byte for byte and runs nothing in it. Each copy's `--for='<…>'` is read from the file; an `' as X` rule inside
#      the placeholder is applied to the question; the line `ripwire . --for='…'` runs under sh -c, bash -c and zsh -c (when
#      present) with `ripwire` a stub that records its argv. Questions hold 0-3+ apostrophes, $(touch F), `touch F`, double
#      quotes, backslashes, $VAR and a newline. Every copy must spell one clause (sync). PREMISE: the copies, the
#      apostrophe runs and the injection runs are counted, and zero of any FAILS. Red on the bare clause of 12-02.
mkdir -p "$TMP/vstub" "$TMP/vrun"
printf '#!/bin/sh\nprintf "%%s\\0" "$@" >"$VOUT"\n' >"$TMP/vstub/ripwire"; chmod +x "$TMP/vstub/ripwire"
V6OUT="$( python3 - "$ROOT" "$TMP/vstub" "$TMP/vrun" <<'PY'
import os, re, subprocess, sys
root, stub, run = sys.argv[1:4]
files = [ os.path.join( d, f ) for top in ( "hooks", "skills", "docs" ) for d, _, fs in os.walk( os.path.join( root, top ) ) for f in fs
          if f.endswith( ( ".md", ".sh", ".txt" ) ) ] + [ os.path.join( root, "README.md" ), os.path.join( root, "src/wrap.h" ) ]
clause = re.compile( r"(--for=')<([^\n]*?(?:word for word|as asked)[^\n]*?)>(')" )
copies = []
for f in sorted( files ):
    try:
        text = open( f, encoding = "utf-8" ).read()
    except OSError:
        continue
    copies += [ ( os.path.relpath( f, root ), m ) for m in clause.finditer( text ) ]
bad = []
if not copies:
    print( "FAIL no copy of the --for='<the question ...>' clause found" ); sys.exit( 0 )
spellings = sorted( { m.group( 0 ) for _, m in copies } )
if len( spellings ) != 1:
    bad.append( "copies disagree: " + " | ".join( spellings ) )
qs = [ "how does the ranking work", "what's the entry point?", "what's $(touch PWNED) doing in it's loop",
       "don't `touch PWNED` won't", "isn't it 'quoted' \"double\" and back\\slash \\' end", "trailing backslash it's \\",
       "it's $HOME and ${PATH} and $(true)", "two lines: what's\nthis", "''''" ]
shells = [ s for s in ( "sh", "bash", "zsh" ) if subprocess.run( [ "sh", "-c", "command -v " + s ], capture_output = True ).returncode == 0 ]
napos = ninj = 0
for spelling in spellings:
    m = clause.fullmatch( spelling )
    rules = re.findall( r"(?<!\S)(\S*'\S*) as (\S+)", m.group( 2 ) )
    for q in qs:
        e = q
        for frm, to in rules:
            e = e.replace( frm, to )
        line = "ripwire . " + m.group( 1 ) + e + m.group( 3 )
        for sh in shells:
            marker = os.path.join( run, "PWNED" )
            if os.path.exists( marker ):
                os.remove( marker )
            out = os.path.join( run, "argv" )
            if os.path.exists( out ):
                os.remove( out )
            env = { "PATH": stub + ":/usr/bin:/bin", "VOUT": out, "HOME": run }
            subprocess.run( [ sh, "-c", line ], cwd = run, env = env, capture_output = True, timeout = 30 )
            got = open( out, "rb" ).read() if os.path.exists( out ) else None
            want = b".\0" + ( "--for=" + q ).encode() + b"\0"
            napos += q.count( "'" ) > 0
            ninj += "touch PWNED" in q
            if got != want:
                bad.append( "%s: %r reached ripwire as %r" % ( sh, q, got ) )
            if os.path.exists( marker ):
                bad.append( "%s: %r RAN a command (PWNED exists)" % ( sh, q ) )
print( "copies=%d shells=%s apostrophe_runs=%d injection_runs=%d" % ( len( copies ), ",".join( shells ), napos, ninj ) )
if len( copies ) < 5 or napos == 0 or ninj == 0 or not shells:
    bad.append( "PREMISE: %d copies (want >= 5), %d apostrophe runs, %d injection runs" % ( len( copies ), napos, ninj ) )
for b in bad[:8]:
    print( "FAIL " + b )
print( "BAD %d" % len( bad ) )
PY
)"
v6fails="$( printf '%s\n' "$V6OUT" | grep -c '^FAIL' )"
if [ "$v6fails" = 0 ] && printf '%s\n' "$V6OUT" | grep -q '^BAD 0$'; then
    ok "(V6) every copy of the clause passes a question through byte for byte and runs nothing: $( printf '%s\n' "$V6OUT" | head -1 )"
else
    no "(V6) the clause does not pass every question through intact:"; printf '%s\n' "$V6OUT" | sed 's/^/        /'
fi

# (V6) WORKFLOW-QUOTE (2026-12-04, owner 0.7.1: single quotes + plain words): in the workflow text and its README copy, no
#      command template is double-quoted (inside "..." a pasted $(...) or backtick runs), every template is single-quoted,
#      and the literal line's `--grep='<the text, each ' as '\''>'` clause, with its own ' rule applied, passes every V6
#      question through byte for byte under sh, bash and zsh and runs nothing. PREMISE: 2 copies, at least 4 single-quoted
#      templates in each (5 until WORKFLOW-TEXT-DIET folded the two --exemplar lines into one), and the grep clause runs with apostrophes and injections; zero of any FAILS.
V6TOUT="$( python3 - "$TEXT" "$TMP/readme_block" "$TMP/vstub" "$TMP/vrun" <<'PY'
import os, re, subprocess, sys
text, block, stub, run = sys.argv[1:5]
dq = re.compile( r'--[a-z-]+=\\?"(<|the )' )
sq = re.compile( r"--[a-z-]+='<" )
grep_clause = re.compile( r"(--grep=')<([^\n]*?)>(')" )
bad = []; counts = []; clauses = []
for f in ( text, block ):
    try:
        t = open( f, encoding = "utf-8" ).read()
    except OSError:
        bad.append( "cannot read " + f ); continue
    name = os.path.basename( f )
    for m in dq.finditer( t ):
        line = t[ t.rfind( "\n", 0, m.start() ) + 1 : t.find( "\n", m.start() ) ]
        bad.append( "%s double-quotes a template: %s" % ( name, line[:140] ) )
    n = len( sq.findall( t ) )
    counts.append( n )
    if n < 4:
        bad.append( "PREMISE: %s holds %d single-quoted templates (want >= 4)" % ( name, n ) )
    clauses += [ m.group( 0 ) for m in grep_clause.finditer( t ) ]
if len( clauses ) != 2 or len( set( clauses ) ) != 1:
    bad.append( "want one --grep='<…>' clause in each copy, spelled the same: %r" % clauses )
qs = [ "ERROR_STRING", "can't open file", "$(touch PWNED) it's", "don't `touch PWNED` won't", "a \"double\" and back\\slash \\' end",
       "trailing backslash it's \\", "$HOME ${PATH} $(true)", "''''" ]
shells = [ s for s in ( "sh", "bash", "zsh" ) if subprocess.run( [ "sh", "-c", "command -v " + s ], capture_output = True ).returncode == 0 ]
napos = ninj = 0
for spelling in sorted( set( clauses ) ):
    m = grep_clause.fullmatch( spelling )
    rules = re.findall( r"(?<!\S)(\S*'\S*) as (\S+)", m.group( 2 ) )
    if not rules:
        bad.append( "the --grep clause carries no ' rule: " + spelling )
    for q in qs:
        e = q
        for frm, to in rules:
            e = e.replace( frm, to )
        line = "ripwire . " + m.group( 1 ) + e + m.group( 3 )
        for sh in shells:
            marker = os.path.join( run, "PWNED" ); out = os.path.join( run, "argv" )
            for p in ( marker, out ):
                if os.path.exists( p ):
                    os.remove( p )
            subprocess.run( [ sh, "-c", line ], cwd = run, env = { "PATH": stub + ":/usr/bin:/bin", "VOUT": out, "HOME": run },
                            capture_output = True, timeout = 30 )
            got = open( out, "rb" ).read() if os.path.exists( out ) else None
            napos += q.count( "'" ) > 0
            ninj += "touch PWNED" in q
            if got != b".\0" + ( "--grep=" + q ).encode() + b"\0":
                bad.append( "%s: %r reached ripwire as %r" % ( sh, q, got ) )
            if os.path.exists( marker ):
                bad.append( "%s: %r RAN a command (PWNED exists)" % ( sh, q ) )
print( "copies=2 single_quoted=%s grep_shells=%s apostrophe_runs=%d injection_runs=%d" % ( "/".join( map( str, counts ) ), ",".join( shells ), napos, ninj ) )
if napos == 0 or ninj == 0 or not shells:
    bad.append( "PREMISE: %d apostrophe runs, %d injection runs, shells %r" % ( napos, ninj, shells ) )
for b in bad[:8]:
    print( "FAIL " + b )
print( "BAD %d" % len( bad ) )
PY
)"
if [ "$( printf '%s\n' "$V6TOUT" | grep -c '^FAIL' )" = 0 ] && printf '%s\n' "$V6TOUT" | grep -q '^BAD 0$'; then
    ok "(V6) every template in the workflow text and its README copy is single-quoted, and the --grep clause passes text through intact: $( printf '%s\n' "$V6TOUT" | head -1 )"
else
    no "(V6) a workflow-text template is double-quoted, or the --grep clause does not pass text through intact:"; printf '%s\n' "$V6TOUT" | sed 's/^/        /'
fi

echo "(R) each never-called class names its command on its own line (lane ROUTE-NEVER-CALLED, 2026-12-03)"
# 43 of 297 ripwire-arm L4 sessions read or grepped before any ripwire call (find-literal 16, add-feature 13, dead-code 7, where-defined 5, 2 other); 37 never called it
# (tmp/orch-1203/next-hop-census rider a). A trigger works only when it names the call, so the line that carries each class's
# cue must name that class's exact command. PREMISE: the cue lines found are counted; a missing cue FAILS, not passes.
ncue=0
for pair in 'find a literal|`ripwire . --grep=' 'add a feature|`ripwire . --exemplar=' \
            'unused or dead code|`ripwire . --dead-code`' 'where is X defined|`ripwire . --defs=X`'; do
    cue="${pair%%|*}"; cmd="${pair#*|}"
    line="$( grep -F -- "$cue" "$TEXT" | head -1 )"
    [ -n "$line" ] && ncue=$(( ncue + 1 ))
    case "$line" in
        "- $cue"*" → $cmd"*) ok "(R) \"$cue\" names $cmd" ;;
        *) no "(R) the \"$cue\" line does not name $cmd first after its arrow: ${line:-(no such line)}" ;;
    esac
done
if [ "$ncue" = 4 ]; then
    ok "(R) premise: 4 of 4 class cue lines found"
else
    no "(R) premise: $ncue of 4 class cue lines found"
fi

echo "(P) the text says ripwire is on PATH, so the agent skips a probe call (lane PREFIX-NO-PROBE, 2026-12-04)"
# 15 of 153 measured sessions spent a whole request (about 32K tokens flat) on `ripwire --version` or `which ripwire` before
# their first real call, under a first line that said only "ripwire is installed for this repo" (SESSION_TOKENS_LEARNINGS.md,
# PREFIX-DIET / PREFIX-NO-PROBE). The hook speaks only when `command -v ripwire` succeeds, so "on PATH" is true whenever the
# text is delivered. (P1) the FIRST line of every copy opens with the PATH claim and names both probes it makes unneeded;
# (P2) the prefix is re-sent on every request, so the text is no larger than 1,881 B: the 1,772 B this lane left plus the
# owner-approved ZSH-LINE line (109 B), measured on int-071 round 2 (owner 12-04: raise P2 to the combined size).
# PREMISE: the copies inspected are counted and the arm FAILS on zero.
ncopy=0
for copy in "$TEXT" "$TMP/readme_block"; do
    [ -s "$copy" ] || continue
    ncopy=$(( ncopy + 1 ))
    cn="$( basename "$copy" )"
    first="$( head -1 "$copy" )"
    case "$first" in
        'ripwire is on PATH: no --version or which check.'*) ok "(P1) $cn opens with the PATH claim and names --version and which" ;;
        *) no "(P1) $cn line 1 does not open with the PATH claim: $( printf '%s' "$first" | head -c 80 )" ;;
    esac
done
if [ "$ncopy" = 2 ]; then
    ok "(P) premise: 2 of 2 copies inspected"
else
    no "(P) premise: $ncopy of 2 copies inspected"
fi
tb="$( wc -c <"$TEXT" | tr -d ' ' )"
if [ "$tb" -le 1748 ]; then
    ok "(P2) the text is $tb B, not over the 1,748 B of WORKFLOW-TEXT-DIET ($(( tb - 1748 )) B)"
else
    no "(P2) the text is $tb B, $(( tb - 1748 )) B over the 1,748 B of WORKFLOW-TEXT-DIET (re-sent every request: trim a line)"
fi

echo "(Z) the text tells the agent to quote its own globs under zsh (lane ZSH-LINE, 2026-12-04)"
# An agent's own unquoted glob (grep -r --include=*.h, find -name *.py) matches nothing under zsh, which then aborts the whole
# compound command with "no matches found": 1,215 such failing calls in 609 of 1,243 sessions (49 %), PRICED at 0.87 % of all
# session cost (tmp/orch-1204/spill-zsh/RESULT.md Q2). (Z1) every copy carries the owner-approved line byte for byte, on the
# line after "search on your own only for what it says is missing." PREMISE: the copies inspected are counted, zero FAILS.
zline="zsh: quote globs (grep -r --include='*.h', find -name '*.py'); an unmatched * or ? aborts the whole command."
ncopy=0
for copy in "$TEXT" "$TMP/readme_block"; do
    [ -s "$copy" ] || continue
    ncopy=$(( ncopy + 1 ))
    cn="$( basename "$copy" )"
    after="$( grep -A1 -F -- 'search on your own only for what it says is missing.' "$copy" | sed -n 2p )"
    if [ "$after" = "$zline" ]; then
        ok "(Z1) $cn carries the zsh line verbatim after the search-on-your-own line"
    else
        no "(Z1) $cn: the line after the search-on-your-own line is not the zsh line: ${after:-(none)}"
    fi
done
if [ "$ncopy" = 2 ]; then
    ok "(Z) premise: 2 of 2 copies inspected"
else
    no "(Z) premise: $ncopy of 2 copies inspected"
fi

echo "(D) no second copy: with this version's block in CLAUDE.md the lines that repeat it are left out (WORKFLOW-TEXT-DIET)"
# (D1) every prefix the hook drops starts exactly ONE line of the text: a reworded line cannot silently stay in (or drop out).
#      PREMISE: the prefixes are read from the hook itself and counted; zero FAILS.
prefixes="$( sed -n '/^kRepeatsBlock=(/,/)$/p' "$HOOK" | grep -oE '"[^"]+"' | sed 's/^"//;s/"$//' )"
npfx=0; bad=0
while IFS= read -r p; do
    [ -n "$p" ] || continue
    npfx=$(( npfx + 1 ))
    n="$( awk -v p="$p" 'index($0, p) == 1 { c++ } END { print c + 0 }' "$TEXT" )"
    [ "$n" = 1 ] || { no "(D1) prefix '$p' starts $n lines of the text (want 1)"; bad=1; }
done <<<"$prefixes"
[ "$npfx" -gt 0 ] && [ "$bad" = 0 ] && ok "(D1) $npfx prefixes, each starts exactly one line" \
    || { [ "$npfx" -gt 0 ] || no "(D1) premise: no prefix read from the hook"; }
# The expected delivery: the text minus those lines (the trailing newline added back, as delivered() does).
printf '%s\n' "$prefixes" >"$TMP/prefixes"   # a file, not awk -v: BSD awk refuses a newline inside a -v string
awk 'NR == FNR { if( $0 != "" ) P[++n] = $0; next } { for( i = 1; i <= n; i++ ) if( index($0, P[i]) == 1 ) next; print }' \
    "$TMP/prefixes" "$TEXT" >"$TMP/short"
DREPO="$TMP/drepo"; mkdir -p "$DREPO" && git -C "$DREPO" init -q
"$BIN" wrap claude 2>/dev/null | sed -n '/^# --- paste into/,/^# --- end paste ---$/p' | sed '1d;$d' >"$DREPO/CLAUDE.md"
[ -s "$DREPO/CLAUDE.md" ] && ok "(D) premise: the fixture CLAUDE.md holds the block ($( wc -c <"$DREPO/CLAUDE.md" | tr -d ' ' ) B)" \
    || no "(D) premise: \`ripwire wrap claude\` printed no block"
for arm in "$HPATH" "$NOJQ"; do
    hook "$( payload "$DREPO" )" "$arm"
    delivered
    cmp -s "$TMP/ctx" "$TMP/short" \
        && ok "(D2) block present ($( [ "$arm" = "$NOJQ" ] && echo no jq || echo jq )): the text minus $npfx lines, $( wc -c <"$TMP/ctx" | tr -d ' ' ) of $( wc -c <"$TEXT" | tr -d ' ' ) B" \
        || { no "(D2) block present: not the shortened text"; diff "$TMP/short" "$TMP/ctx" | head -6; }
done
# (D3) an edited block is not this version's: the full text again. And the user-level CLAUDE.md counts as well.
cp "$DREPO/CLAUDE.md" "$TMP/block.md"   # the unedited block, for (X)
sed 's/Orient on a task/Orient on a TASK/' "$DREPO/CLAUDE.md" >"$DREPO/CLAUDE.md.e" && mv "$DREPO/CLAUDE.md.e" "$DREPO/CLAUDE.md"
hook "$( payload "$DREPO" )" "$HPATH"; delivered
if cmp -s "$TMP/ctx" "$TEXT"; then ok "(D3) an edited block: the full text"; else no "(D3) an edited block did not get the full text"; fi
mkdir -p "$FHOME/.claude"
"$BIN" wrap claude 2>/dev/null | sed -n '/^# --- paste into/,/^# --- end paste ---$/p' | sed '1d;$d' >"$FHOME/.claude/CLAUDE.md"
hook "$( payload "$REPO" )" "$HPATH"; delivered
cmp -s "$TMP/ctx" "$TMP/short" && ok "(D4) the block in the user-level CLAUDE.md: the shortened text" \
    || no "(D4) the block in the user-level CLAUDE.md did not shorten the text"
rm -f "$FHOME/.claude/CLAUDE.md"

echo "(X) exec budget: the commands one SessionStart run starts (WORKFLOW-HOOK-TIMEOUT, 2026-12-07)"
# The hook has 5 s beside two other SessionStart hooks. On the L4 machine, whose endpoint agent checks every exec, each command
# costs 0.1-0.6 s under load, and the 0.7.2 hook (eleven commands) timed out in 8 of 48 L4 sessions. So every command it
# starts is counted here, on a PATH that holds only logging wrappers: jq, git and ripwire at most once each, wc at most once
# per memory file that exists, nothing else. The hook before this lane started cat, jq three times and dirname too, and fails.
# PREMISE: each arm must have spoken the expected text and logged at least the ripwire call; zero counted runs FAIL.
XB="$TMP/xbin"; XLOG="$TMP/xlog"; mkdir -p "$XB"
for tool in cat tr sed grep head tail dirname basename wc jq git mktemp date cksum cut awk sort env readlink stat; do
    tp="$( command -v "$tool" )" || continue
    printf '#!/bin/sh\necho %s >>"%s"\nexec "%s" "$@"\n' "$tool" "$XLOG" "$tp" >"$XB/$tool" && chmod +x "$XB/$tool"
done
printf '#!/bin/sh\necho ripwire >>"%s"\nexec "%s" "$@"\n' "$XLOG" "$BIN" >"$XB/ripwire" && chmod +x "$XB/ripwire"
xruns=0
# xarm WHAT CWD EXPECTED WC — one speaking run; WC = the most wc calls allowed (the memory files that exist).
xarm()
{
    rm -f "$XLOG"
    hook "$( payload "$2" )" "$XB"
    delivered
    if ! cmp -s "$TMP/ctx" "$3"; then no "(X) $1: premise: not the expected text, so the count proves nothing"; return 0; fi
    [ -s "$XLOG" ] || { no "(X) $1: premise: no command logged (not even ripwire): the wrappers saw nothing"; return 0; }
    xruns=$(( xruns + 1 ))
    _xl="$( sort "$XLOG" | uniq -c | awk '{ printf "%s%s=%s", s, $2, $1; s = " " }' )"
    _bad=""
    while read -r _n _t; do
        case "$_t" in
            jq|git|ripwire) [ "$_n" -le 1 ] || _bad="$_bad $_t=$_n" ;;
            wc) [ "$_n" -le "$4" ] || _bad="$_bad $_t=$_n" ;;
            *) _bad="$_bad $_t=$_n" ;;
        esac
    done <<<"$( sort "$XLOG" | uniq -c )"
    if [ -z "$_bad" ]; then ok "(X) $1: $( wc -l <"$XLOG" | tr -d ' ' ) commands ($_xl)"
    else no "(X) $1: over the exec budget:$_bad (all: $_xl)"; fi
}
xarm "full text, no memory file" "$REPO" "$TEXT" 0
cp "$TMP/block.md" "$DREPO/CLAUDE.md"   # (D3) edited the block: the unedited one again
xarm "block in CLAUDE.md, shortened text" "$DREPO" "$TMP/short" 1
if [ "$xruns" = 2 ]; then ok "(X) premise: 2 of 2 runs counted"; else no "(X) premise: $xruns of 2 runs counted"; fi

[ "$fail" = 0 ] && echo "workflowhookcheck: ALL PASS" || echo "workflowhookcheck: FAIL"
exit "$fail"
