#!/usr/bin/env bash
# workflowhookcheck.sh — gate for the session-start workflow text: hooks/ripwire-workflow.md (the single source), the README
# block that shows it to people, and hooks/ripwire-workflow.sh, the OPT-IN Claude Code SessionStart hook that gives it to the agent
# (skills/install.sh --hook-workflow). Written before the hook and the installer flag existed (lane WORKFLOW-W3B, 2026-11-30).
#
# What it must do, and must never do, and the arms that hold it:
#   (A) the text, the README block and (when WORKFLOW_TEXT_REF names one) an outside copy agree BYTE FOR BYTE; the README holds
#       exactly one marked block; the text ends in one newline and holds no control byte the hook's no-jq path cannot quote
#   (B) the hook speaks on SessionStart: rc 0, one JSON object, hookEventName SessionStart, additionalContext == the text
#       (jq -r adds back the one trailing newline the hook drops, as the measured delivery did), with jq and without it
#   (C) OFF arms: RIPWIRE_WORKFLOW_HOOK=0|off|typo, outside a git work tree, inside .git, no ripwire on PATH give no output and
#       rc 0, and ON differs from OFF (COMMON_RULES GATE-CONTRACT 1); a hostile cwd cannot reach the text
#   (D) the installer: a plain skills install and `--hook` alone register NO workflow entry (the OFF arm: never without its own
#       flag); --hook-workflow registers exactly ONE SessionStart entry, idempotently, keeps other hooks and keys, refreshes a
#       copy registered from another path, composes with --hook; refused for another client; the registered command, run as
#       Claude Code runs it, prints the text. PREMISE: the arms count the registrations they inspected and FAIL on zero (#607)
#   (E) every `ripwire .` command the text names is a verb this gate runs on a fixture repo with the real binary (a new verb in
#       the text without an arm here fails), and each one runs
#
# Usage: test/workflowhookcheck.sh [PATH_TO_RIPWIRE]. Never touches the real ~/.claude or ~/.ripwire.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_WORKFLOW_HOOK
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
for tool in cat tr sed grep head dirname; do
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
    HOUT="$( printf '%s' "$_j" | env HOME="$FHOME" PATH="$_p" "$@" "$BASHBIN" "$HOOK" )"
    HRC=$?
    [ "$HRC" -eq 0 ] || no "exit status $HRC (every path must exit 0) for: $*"
}
# delivered — the additionalContext of HOUT, as `jq -r` prints it (one trailing newline added back), into $TMP/ctx.
delivered(){ printf '%s' "$HOUT" | "$JQ" -r '.hookSpecificOutput.additionalContext' >"$TMP/ctx" 2>/dev/null; }

# The two lines that send the agent to --exemplar before it writes and to --edit-check AFTER it changes a signature
# (lane WORKFLOW-EXEMPLAR, 2026-12-01): every copy of the text must carry both, on one line each. --edit-check compares the
# symbol with git HEAD, so run before the edit it reports status="unchanged": no copy may send the agent there before the edit.
for copy in "$TEXT" "$TMP/readme_block"; do
    cn="$( basename "$copy" )"
    grep -qxF -- '- about to write a new function, helper or test → `ripwire . --exemplar="<what it does>"`, and reuse or imitate what it names' "$copy" \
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

echo "(D) the installer registers it only with --hook-workflow"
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

CFG="$TMP/cfg-plain"; mkdir -p "$CFG"
inst "$CFG"; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$WF" = 0 ] && ok "plain skills install: rc 0, no workflow entry ($ALL hook commands in settings)" \
    || no "plain skills install: rc $IRC, $WF workflow entries"
CFG="$TMP/cfg-hook"; mkdir -p "$CFG"
inst "$CFG" --hook; reg "$CFG/settings.json"
[ "$IRC" = 0 ] && [ "$ALL" -gt 0 ] && [ "$WF" = 0 ] && ok "--hook alone: $ALL hook commands registered, none of them the workflow hook" \
    || no "--hook alone: rc $IRC, $ALL hook commands, $WF workflow entries (want >0 and 0)"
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

[ "$fail" = 0 ] && echo "workflowhookcheck: ALL PASS" || echo "workflowhookcheck: FAIL"
exit "$fail"
