#!/usr/bin/env bash
# wrapverbscheck.sh — A4-S2 drift gate: `ripwire wrap claude` must mention EVERY verb name the
# live MCP server actually serves via tools/list, and must point at skills/install.sh. Without
# this gate, a new MCP verb can ship (tools/list grows) without ever appearing in the wrap
# recipe — the only portable adoption surface silently goes stale (exactly what A4-S2 found: 10
# of 21 verbs listed, no install.sh line).
#
# Flow (mirrors test/mcpverbscheck.sh's JSON-RPC-over-stdin pattern):
#   1. Start the MCP server, send initialize + tools/list, extract every tool "name".
#   2. Run `ripwire wrap claude`.
#   3. Assert every live verb name appears in the wrap output (word-boundary match, so e.g.
#      "for" doesn't false-positive on "before").
#   4. Assert the wrap output names skills/install.sh.
#   5. Every agent recipe (and every --all stanza) carries the pasteable use-when blurb block,
#      naming the right context file per client (CLAUDE.md / AGENTS.md / .cursor/rules / …).
#   6. The blurb body is emitted from ONE shared source — byte-identical across agents, except the one
#      edit-routing line pair an agent with a read-before-edit rule (Claude Code) swaps for the ranged-Read route.
#   7. The skills-install line is a three-way probe, not an unconditional `bash skills/install.sh`:
#      (a) cwd has ./skills/install.sh → the checkout line; (b) else <exeDir>/../share/ripwire/
#      skills/install.sh exists (the curl installer's staged copy) → `bash "<abs path>"`;
#      (c) else a clone-pointer comment, never a dead command. Plus byte-determinism per case.
#   9. WRAP-KEEPS-AGENTS-MD: in a directory with AGENTS.md and no CLAUDE.md, the CLAUDE.md block opens with `@AGENTS.md`;
#      with a CLAUDE.md (or none of either) the recipe is unchanged; wrap writes no file.
#
# Usage:
#   test/wrapverbscheck.sh                          # uses build/ripwire
#   RIPWIRE_BIN=build_w3i/ripwire test/wrapverbscheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.
# Does NOT edit regression.sh.

set -u
# the blurb checks below read the default (prefix-diet) block; an exported OFF switch prints the pre-diet one (CodeRabbit #911)
unset RIPWIRE_PREFIX_FULL
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" wrapverbscheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required for JSON assertions"; exit 2; }

echo "wrapverbscheck: BIN=$BIN"

mcp_call() {
    printf '%s\n' "$@" | "$BIN" --mcp 2>/dev/null
}

echo
echo "=== 1. tools/list — collect every live verb name ==="

# `ripwire wrap claude` registers the server with --mcp-tools=no-edit (Claude Code reads before it edits), so the verbs
# that recipe must name are the ones THAT server lists; section 2b keeps the full-catalog twin on `--mcp-tools=full`.
mcp_call_flags() {
    _flags="$1"; shift
    # shellcheck disable=SC2086
    printf '%s\n' "$@" | "$BIN" --mcp $_flags 2>/dev/null
}
LIST_REQ_INIT='{"jsonrpc":"2.0","id":1,"method":"initialize"}'
LIST_REQ_LIST='{"jsonrpc":"2.0","id":2,"method":"tools/list"}'
names_of() { python3 -c '
import sys, json
resp = json.loads(sys.argv[1])
if "error" in resp:
    print("__ERROR__:" + json.dumps(resp["error"]))
    sys.exit(0)
for t in resp["result"]["tools"]:
    print(t["name"])
' "$1"; }
FULL_LIST_OUT="$( mcp_call_flags "" "$LIST_REQ_INIT" "$LIST_REQ_LIST" | tail -1 )"
LIST_OUT="$( mcp_call_flags "--mcp-tools=no-edit" "$LIST_REQ_INIT" "$LIST_REQ_LIST" | tail -1 )"
names_of "$FULL_LIST_OUT" >"$TMP/full_verbs"

python3 -c '
import sys, json
resp = json.loads(sys.argv[1])
if "error" in resp:
    print("__ERROR__:" + json.dumps(resp["error"]))
    sys.exit(0)
for t in resp["result"]["tools"]:
    print(t["name"])
' "$LIST_OUT" >"$TMP/live_verbs"

if head -1 "$TMP/live_verbs" | grep -q '^__ERROR__'; then
    echo "$( cat "$TMP/live_verbs" )"
    no "tools/list returned an error — cannot enumerate live verbs"
    echo; echo "SOME CHECKS FAILED"; exit 1
fi

LIVE_COUNT="$( wc -l <"$TMP/live_verbs" | tr -d ' ' )"
if [ "$LIVE_COUNT" -gt 0 ]; then ok "tools/list returned $LIVE_COUNT verb(s)"; else no "tools/list returned zero verbs"; fi

echo
echo "=== 2. ripwire wrap claude — verb coverage ==="

WRAP_OUT="$( "$BIN" wrap claude 2>&1 )"
WRAP_FULL_OUT="$( "$BIN" wrap claude --mcp-tools=full 2>&1 )"

missing=0
while IFS= read -r verb; do
    [ -n "$verb" ] || continue
    # word-boundary match: "for" must not match inside "before"/"forgotten" etc.
    if echo "$WRAP_OUT" | grep -qE "(^|[^A-Za-z0-9_])${verb}([^A-Za-z0-9_]|\$)"; then
        ok "wrap claude mentions verb '$verb'"
    else
        no "wrap claude is MISSING verb '$verb' (shipped in tools/list, absent from the recipe — A4-S2 regression)"
        missing=$(( missing + 1 ))
    fi
done <"$TMP/live_verbs"

[ "$missing" -eq 0 ] && ok "all $LIVE_COUNT live verbs are mentioned in 'ripwire wrap claude'" \
                     || no "$missing live verb(s) missing from 'ripwire wrap claude'"

echo
echo "=== 2b. claude's recipe: the edit twins are NOT registered by default, and --mcp-tools=full gets them back ==="

# The twin of section 2 on the full catalog: with --mcp-tools=full the recipe names every verb the full server lists.
fullmissing=0
while IFS= read -r verb; do
    [ -n "$verb" ] || continue
    if ! echo "$WRAP_FULL_OUT" | grep -qE "(^|[^A-Za-z0-9_])${verb}([^A-Za-z0-9_]|\$)"; then
        no "wrap claude --mcp-tools=full is MISSING verb '$verb'"; fullmissing=$(( fullmissing + 1 ))
    fi
done <"$TMP/full_verbs"
[ "$fullmissing" -eq 0 ] && ok "wrap claude --mcp-tools=full names all $( wc -l <"$TMP/full_verbs" | tr -d ' ' ) verbs (edit twins included)" \
                         || no "$fullmissing verb(s) missing from 'wrap claude --mcp-tools=full'"
for _edit in replace_symbol_body insert_before_symbol insert_after_symbol; do
    if echo "$WRAP_OUT" | grep -qE "(^|[^A-Za-z0-9_])${_edit}([^A-Za-z0-9_]|\$)"; then
        no "wrap claude (default) still lists the edit twin '$_edit' — Claude Code edits through its native Edit"
    else
        ok "wrap claude (default) lists no '$_edit'"
    fi
    grep -qx "$_edit" "$TMP/live_verbs" && no "the no-edit server still lists '$_edit'" || true
done
if echo "$WRAP_OUT" | grep -qE '^claude mcp add ripwire -- .* --mcp --mcp-tools=no-edit$'; then
    ok "wrap claude (default) registers the server with --mcp-tools=no-edit"
else
    no "wrap claude (default) does not register the server with --mcp-tools=no-edit"
fi
if echo "$WRAP_FULL_OUT" | grep -qE '^claude mcp add ripwire -- .* --mcp$'; then
    ok "wrap claude --mcp-tools=full registers the unflagged (full) server"
else
    no "wrap claude --mcp-tools=full does not print the plain 'claude mcp add ... --mcp' command"
fi

echo
echo "=== 2c. every MCP-capable NON-claude agent still lists the FULL server's verbs (edit twins included) ==="

# fix1 N3: only claude had its verb list held to a server. Dropping insert_after_symbol from codex's "# edit:" line
# stayed green because the per-row switch (wrapListingFor) was never asserted for the other rows. Each of these
# agents registers the unflagged server, so its recipe must name every verb the FULL tools/list serves and say
# "(N total)" with that N. aider has no MCP surface and is excluded.
FULL_COUNT="$( wc -l <"$TMP/full_verbs" | tr -d ' ' )"
# Pin each command/args destination independently of the agent table.
check_json_path() {
    "$BIN" wrap "$1" --force >"$TMP/recipe" && grep -Fxq "# ripwire -> add to $2" "$TMP/recipe" \
        || no "wrong JSON configuration path for $1"
}
check_json_path cursor '.cursor/mcp.json  (project)  or  ~/.cursor/mcp.json  (global)'
check_json_path windsurf '~/.codeium/windsurf/mcp_config.json'
check_json_path gemini '~/.gemini/settings.json'
check_json_path zed '~/.config/zed/settings.json (macOS/Linux)'

# Zed recommends the CLI and keeps context_servers as an alternative.
for spec in full core; do
    # The recipe is stdout. A stderr NOTE (run in this repo, --scan-skills flags skills/install.ps1) must not precede it.
    "$BIN" wrap zed --force "--mcp-tools=$spec" >"$TMP/zed" 2>"$TMP/zed.err" || no "wrap zed failed ($spec): $( head -3 "$TMP/zed.err" )"
    if python3 - "$TMP/zed" "$spec" <<'PYZ'
import json, os, sys
recipe = open(sys.argv[1]).read()
note = ".rules, .cursorrules, .windsurfrules, .clinerules, .github/copilot-instructions.md, AGENT.md"
if recipe.count(note) != 1:
    sys.exit("expected the Zed instruction precedence note exactly once")
if not (recipe.startswith("# ripwire -> Zed (CLI-first)") and
        recipe.index(' . --for="<your task>"') < recipe.index("# ALTERNATIVE") < recipe.index('"context_servers"')):
    sys.exit("expected Zed CLI before optional MCP")
config, _ = json.JSONDecoder().raw_decode(recipe[recipe.index("{"):])
server = config["context_servers"]["ripwire"]
args = ["--mcp"] + ([] if sys.argv[2] == "full" else ["--mcp-tools=core"])
command = server["command"]
if (not (command == "ripwire" or os.path.isabs(command)) or
        config != {"context_servers": {"ripwire": {"command": command, "args": args}}}):
    sys.exit("wrong Zed settings path, key or argv")
PYZ
    then ok "Zed settings ($spec)"
    else no "invalid Zed settings ($spec)"
    fi
done

# Keep the count intact but replace an advertised name. Put the proxy on PATH so the
# recipe resolves back to it and both calls still reach the real binary under test.
mkdir -p "$TMP/proxy"
cat >"$TMP/proxy/ripwire" <<'PROXY'
#!/usr/bin/env bash
if [ "$1" = wrap ] && [ "$MUTATE" = yes ]; then
    "$REAL_BIN" "$@" | sed 's/^#   read:  *[^,]*/#   read:             unexpected_tool/'
else
    exec "$REAL_BIN" "$@"
fi
PROXY
chmod +x "$TMP/proxy/ripwire"
verify_zed() {
    PATH="$TMP/proxy:$PATH" RIPWIRE_BIN="$TMP/proxy/ripwire" REAL_BIN="$BIN" MUTATE="$1" \
        bash "$ROOT/scripts/verify-agent-integration.sh" zed >"$TMP/verify" 2>&1
}
if verify_zed no && ! verify_zed yes && grep -qF 'tools/list names differ' "$TMP/verify"; then
    ok "Zed verification rejects a swapped tool even at the right count"
else
    no "Zed verification mutation control: $( head -5 "$TMP/verify" )"
fi

for _agent in codex cursor windsurf gemini zed opencode openclaw hermes; do
    _out="$( "$BIN" wrap "$_agent" 2>&1 )"
    _miss=""
    while IFS= read -r verb; do
        [ -n "$verb" ] || continue
        echo "$_out" | grep -qE "(^|[^A-Za-z0-9_])${verb}([^A-Za-z0-9_]|\$)" || _miss="$_miss $verb"
    done <"$TMP/full_verbs"
    if [ -z "$_miss" ]; then
        ok "wrap $_agent names all $FULL_COUNT verbs of the full server"
    else
        no "wrap $_agent is MISSING verb(s):$_miss (the full server serves them; its recipe must keep them)"
    fi
    echo "$_out" | grep -qF "($FULL_COUNT total)" \
        && ok "wrap $_agent says ($FULL_COUNT total)" \
        || no "wrap $_agent does not say ($FULL_COUNT total) — its verb list no longer matches the full server"
done

echo
echo "=== 3. skills/install.sh line present ==="

if echo "$WRAP_OUT" | grep -q 'skills/install\.sh'; then
    ok "wrap claude names skills/install.sh"
else
    no "wrap claude does NOT mention skills/install.sh — the skill-adoption step is invisible"
fi

echo
echo "=== 4. wrap --all with fake agent config dirs ==="

# Create a temporary HOME with two agent config directories
TEST_HOME="$TMP/test_home"
mkdir -p "$TEST_HOME/.claude" "$TEST_HOME/.codex"

# Run wrap --all with HOME redirected. XDG_CONFIG_HOME must be cleared too: opencode resolves its
# config dir through xdg-basedir, so a developer (or CI image) with XDG_CONFIG_HOME set would leak a
# real opencode install into this fake home and break the surface count below. HERMES_HOME gets the
# same clearing treatment: Hermes is detected via ${HERMES_HOME:-~/.hermes}, and a leaked real
# HERMES_HOME would count a Hermes surface that is not actually in this fake home.
WRAP_ALL_OUT="$( HOME="$TEST_HOME" XDG_CONFIG_HOME= HERMES_HOME= "$BIN" wrap --all 2>&1 )"

# Check that both agents are mentioned
if echo "$WRAP_ALL_OUT" | grep -q 'claude'; then
    ok "wrap --all includes claude"
else
    no "wrap --all missing claude configuration"
fi

if echo "$WRAP_ALL_OUT" | grep -q 'codex'; then
    ok "wrap --all includes codex"
else
    no "wrap --all missing codex configuration"
fi

# aider is always available (doesn't need a config dir)
if echo "$WRAP_ALL_OUT" | grep -q 'aider'; then
    ok "wrap --all includes aider (always available)"
else
    no "wrap --all missing aider configuration"
fi

# Check that summary line is present and correct (claude + codex + aider = 3 configured)
if echo "$WRAP_ALL_OUT" | grep -q 'summary: 3 surfaces configured'; then
    ok "wrap --all summary line correct (3 surfaces: claude, codex, aider)"
else
    no "wrap --all summary line incorrect or missing"
fi

# Check that agents not detected are skipped
if echo "$WRAP_ALL_OUT" | grep -q 'skipped'; then
    ok "wrap --all mentions skipped agents"
else
    no "wrap --all does not mention skipped agents"
fi

# Det-gate: run twice and verify output is identical
WRAP_ALL_OUT2="$( HOME="$TEST_HOME" XDG_CONFIG_HOME= HERMES_HOME= "$BIN" wrap --all 2>&1 )"
if [ "$WRAP_ALL_OUT" = "$WRAP_ALL_OUT2" ]; then
    ok "wrap --all output is deterministic (byte-identical on two runs)"
else
    no "wrap --all output is NOT deterministic"
fi

echo
echo "=== 5. use-when blurb block — every agent, right target file ==="

# extract the blurb body (the lines BETWEEN the paste fences) from a recipe on stdin
blurb_body() {
    sed -n '/^# --- paste into /,/^# --- end paste ---$/p' | sed '1d;$d'
}

check_blurb() {
    _agent="$1"; _target="$2"
    _out="$( "$BIN" wrap "$_agent" 2>/dev/null )"
    if echo "$_out" | grep -qF -- "# --- paste into $_target"; then
        ok "wrap $_agent blurb fence names $_target"
    else
        no "wrap $_agent blurb fence missing or names the wrong file (wanted $_target)"
    fi
    if echo "$_out" | grep -qF -- "# --- end paste ---"; then
        ok "wrap $_agent blurb fence is closed"
    else
        no "wrap $_agent blurb fence never closes"
    fi
    _bodylines="$( echo "$_out" | blurb_body | wc -l | tr -d ' ' )"
    if [ "$_bodylines" -ge 10 ] && [ "$_bodylines" -le 20 ]; then
        ok "wrap $_agent blurb body is $_bodylines lines (10-20 band)"
    else
        no "wrap $_agent blurb body is $_bodylines lines — outside the 10-20 band"
    fi
}

check_blurb claude   "CLAUDE.md"
check_blurb codex    "AGENTS.md"
check_blurb cursor   ".cursor/rules"
check_blurb windsurf ".windsurfrules"
check_blurb zed      "AGENTS.md"
check_blurb gemini   "GEMINI.md"
check_blurb opencode "AGENTS.md"
check_blurb aider    "CONVENTIONS.md"

# --all: each detected stanza carries its own blurb (fake HOME detects claude + codex + aider)
if echo "$WRAP_ALL_OUT" | grep -qF -- "# --- paste into CLAUDE.md" \
   && echo "$WRAP_ALL_OUT" | grep -qF -- "# --- paste into AGENTS.md" \
   && echo "$WRAP_ALL_OUT" | grep -qF -- "# --- paste into CONVENTIONS.md"; then
    ok "wrap --all stanzas each carry their blurb (CLAUDE.md + AGENTS.md + CONVENTIONS.md fences)"
else
    no "wrap --all is missing a per-stanza blurb fence"
fi

echo
echo "=== 6. blurb body — one shared source, byte-identical across agents ==="

"$BIN" wrap claude 2>/dev/null | blurb_body >"$TMP/blurb_claude"
# EVERY agent row (fix1 N2: cursor/windsurf/openclaw/hermes were never compared, so a one-byte fork of their
# blurb stayed green). gemini is the reference; the peers must be byte-identical to it.
_peers="gemini aider codex opencode cursor windsurf zed openclaw hermes"
for _peer in $_peers; do
    "$BIN" wrap "$_peer" 2>/dev/null | blurb_body >"$TMP/blurb_$_peer"
    [ -s "$TMP/blurb_$_peer" ] || no "$_peer: wrap printed no blurb body (the comparison below would pass vacuously)"
done
_diverged=""
for _peer in $_peers; do
    cmp -s "$TMP/blurb_gemini" "$TMP/blurb_$_peer" || _diverged="$_diverged $_peer"
done
if [ -z "$_diverged" ]; then
    ok "blurb body is byte-identical across all non-claude agents (single source of truth)"
else
    no "blurb body DIVERGES from gemini's for:$_diverged — the shared-source contract is broken"
fi
# Claude Code (read-before-edit enforced) swaps ONLY the edit-routing lines; every other blurb line is the shared text.
# (each side's edit-routing entry is two lines: the one naming the route, plus its continuation)
# ...and (lane HK2) the brief block its row appends to the parallel-agents line; test/subagentroutecheck.sh (K) holds that block.
grep -q ' When you delegate to subagents, paste this into every brief that reads source: ' "$TMP/blurb_claude" \
    || no "claude's blurb lost the subagent brief block (the strip below would then compare nothing)"
# ...and (lane LC1) the locator-route sentence its row appends to the orient line; test/locatoragentcheck.sh (E) holds that one.
grep -q ' Main thread: for a code lookup, delegate to the `ripwire-locator` subagent' "$TMP/blurb_claude" \
    || no "claude's blurb lost the locator-route sentence (the strip below would then compare nothing)"
sed -e '/native Edit/{N;d;}' -e 's/ When you delegate to subagents, paste this into every brief that reads source: .*$//' \
    -e 's/ Main thread: for a code lookup, delegate to the `ripwire-locator` subagent.*$//' "$TMP/blurb_claude" >"$TMP/blurb_claude_rest"
sed '/--replace-symbol-body/{N;d;}' "$TMP/blurb_gemini" >"$TMP/blurb_gemini_rest"
if cmp -s "$TMP/blurb_claude_rest" "$TMP/blurb_gemini_rest"; then
    ok "claude's blurb equals the shared blurb outside the edit-routing lines"
else
    no "claude's blurb differs from the shared blurb beyond the edit-routing lines: $( diff "$TMP/blurb_claude_rest" "$TMP/blurb_gemini_rest" | head -4 )"
fi
if grep -qF -- 'native Edit' "$TMP/blurb_claude" && grep -qF -- '--edit-check=' "$TMP/blurb_claude" \
   && ! grep -qF -- '--replace-symbol-body' "$TMP/blurb_claude"; then
    ok "claude's blurb routes an edit through a ranged Read + native Edit (no --replace-symbol-body)"
else
    no "claude's blurb does not route an edit through a ranged Read + native Edit, or still names --replace-symbol-body"
fi
# fix1 N1: the range the agent is told to Read must have an END. `--defs` prints only a start line (p=FILE:LINE), so the
# blurb must not offer it as a range source; a `--for` row's l=..e= (or --expand's printed body) does give one.
# PREFIX-DIET (2026-11-29): the slim blurb spells the range as `l`..`e` and offers --defs=NAME only for a single-name lookup, never on
# an edit/Read line.
if { grep -qF -- 'l=`..`e=' "$TMP/blurb_claude" || grep -qF -- '`l`..`e`' "$TMP/blurb_claude"; } && ! grep -qF -- 'p=FILE:LINE' "$TMP/blurb_claude" \
   && ! grep -E -- 'Edit|Read' "$TMP/blurb_claude" | grep -qF -- '--defs'; then
    ok "claude's blurb names a range with an end (l=..e= of a --for row) and does not offer --defs's start-only line"
else
    no "claude's blurb must name l=..e= and must not offer --defs / p=FILE:LINE as a range (it has no end line)"
fi
for _peer in $_peers; do
    if grep -qF -- '--replace-symbol-body=SYM' "$TMP/blurb_$_peer" && ! grep -qF -- 'native Edit' "$TMP/blurb_$_peer"; then
        ok "$_peer's blurb keeps the whole-symbol edit line (no read-before-edit rule)"
    else
        no "$_peer's blurb lost the --replace-symbol-body line or gained the native-Edit route"
    fi
done

# the body must carry the load-bearing verbs of the use-when protocol
for _needle in '--for=' '--pack-task=' '--callers=' '--impact=' '--uses=' \
               '--edit-check=' '--exemplar=' '--quality-delta' '--test-gate' 'counts_floor'; do
    if grep -qF -- "$_needle" "$TMP/blurb_claude"; then
        ok "blurb names $_needle"
    else
        no "blurb is missing $_needle — the use-when protocol lost a verb"
    fi
done

echo
echo "=== 7. skills-line three-way probe ==="

REAL_TMP="$( cd "$TMP" && pwd -P )"

# case a — cwd is a checkout (./skills/install.sh exists) → the relative checkout line
mkdir -p "$TMP/case_a/skills"
: > "$TMP/case_a/skills/install.sh"
A_OUT="$( cd "$TMP/case_a" && "$BIN" wrap claude 2>/dev/null )"
if echo "$A_OUT" | grep -q '^bash skills/install\.sh'; then
    ok "case a (checkout cwd): relative 'bash skills/install.sh' line kept"
else
    no "case a (checkout cwd): relative skills line missing"
fi

# case b — prebuilt prefix layout: <prefix>/bin/<binary> + <prefix>/share/ripwire/skills/install.sh
# (the curl installer's staged copy — a fixed design contract). Copy, don't symlink: the binary
# realpath()s itself, and a symlink would resolve back to the build tree.
mkdir -p "$TMP/prefix/bin" "$TMP/prefix/share/ripwire/skills" "$TMP/case_b"
cp "$BIN" "$TMP/prefix/bin/ripwire-copy"
: > "$TMP/prefix/share/ripwire/skills/install.sh"
STAGED="$REAL_TMP/prefix/share/ripwire/skills/install.sh"
B_OUT="$( cd "$TMP/case_b" && "$TMP/prefix/bin/ripwire-copy" wrap claude 2>/dev/null )"
if echo "$B_OUT" | grep -qF "bash \"$STAGED\""; then
    ok "case b (prebuilt prefix): absolute staged path printed ($STAGED)"
else
    no "case b (prebuilt prefix): absolute staged path NOT printed"
fi
B_CODEX_OUT="$( cd "$TMP/case_b" && "$TMP/prefix/bin/ripwire-copy" wrap codex 2>/dev/null )"
if echo "$B_CODEX_OUT" | grep -qF "bash \"$STAGED\" --codex"; then
    ok "case b (prebuilt prefix, codex): staged path printed with --codex"
else
    no "case b (prebuilt prefix, codex): staged --codex line NOT printed"
fi

# case c — no checkout, no staged copy → a clone-pointer comment, never a dead command
mkdir -p "$TMP/bare/bin" "$TMP/case_c"
cp "$BIN" "$TMP/bare/bin/ripwire-copy"
C_OUT="$( cd "$TMP/case_c" && "$TMP/bare/bin/ripwire-copy" wrap claude 2>/dev/null )"
if echo "$C_OUT" | grep -q 'skills not found locally' && echo "$C_OUT" | grep -qF 'github.com/redhat-et/ripwire'; then
    ok "case c (nothing local): clone-pointer comment printed"
else
    no "case c (nothing local): clone-pointer comment missing"
fi
if echo "$C_OUT" | grep -q '^bash skills/install\.sh'; then
    no "case c (nothing local): still prints the DEAD 'bash skills/install.sh' command"
else
    ok "case c (nothing local): no dead install command"
fi

# determinism per probe case: same invocation twice, byte-identical
B_OUT2="$( cd "$TMP/case_b" && "$TMP/prefix/bin/ripwire-copy" wrap claude 2>/dev/null )"
if [ "$B_OUT" = "$B_OUT2" ]; then
    ok "case b output is deterministic (byte-identical on two runs)"
else
    no "case b output is NOT deterministic"
fi
C_OUT2="$( cd "$TMP/case_c" && "$TMP/bare/bin/ripwire-copy" wrap claude 2>/dev/null )"
if [ "$C_OUT" = "$C_OUT2" ]; then
    ok "case c output is deterministic (byte-identical on two runs)"
else
    no "case c output is NOT deterministic"
fi

echo
echo "=== 8. one-shot --for recipes name no budget (never --max-tokens, never a --token-budget) ==="

# --for does not read --max-tokens: it warns on stderr and emits the full, unbudgeted result.
# --token-budget is the flag that actually shapes --for's output. The wrap recipes are the tool's
# own advice, so they must not teach the inert pairing (found live 2026-08-20: wrap claude
# recommended `--for="<task>" --max-tokens=2000`, which produced an unbudgeted map + a warning).
for _agent in claude codex cursor windsurf gemini zed opencode openclaw hermes aider; do
    _out="$( "$BIN" wrap "$_agent" 2>/dev/null )"
    if ! echo "$_out" | grep -q -- '--for='; then
        no "wrap $_agent printed no --for= line — the --max-tokens check below would pass on nothing"
    elif echo "$_out" | grep -- '--for=' | grep -q -- '--max-tokens'; then
        no "wrap $_agent pairs --for with --max-tokens — inert advice, --for ignores that flag"
    else
        ok "wrap $_agent never pairs --for with --max-tokens"
    fi
done
# K29 (2026-10-08): the one-shot --for recipes name NO budget: all CLI-first agents print
# the same line, plus aider's repo-map line. A budget handed to an agent is a ceiling it
# pastes for every task: in round-2 mechanical (provisional) scoring --token-budget=2000 answered fewer of the
# measured questions than the default, and the owner rule is lean AND answered. The default budget shapes the
# answer; the recipe must not narrow it.
for _agent in claude opencode codex openclaw hermes zed aider; do
    _out="$( "$BIN" wrap "$_agent" 2>/dev/null )"
    if ! echo "$_out" | grep -q -- ' --for="<your task>"'; then
        no "wrap $_agent lost its one-shot --for=\"<your task>\" recipe line"
    elif echo "$_out" | grep -- '--for=' | grep -q -e '--token-budget' -e '--max-tokens'; then
        no "wrap $_agent one-shot --for recipe carries a budget flag — it must recommend the default budget"
    else
        ok "wrap $_agent one-shot --for recipe is present and names no budget flag"
    fi
done

# ─── Summary ──────────────────────────────────────────────────────────────────
echo
echo "=== 7. agent surfaces ask for the compact legend (A1-2, owner decision 2026-09-12) ==="
# Every command the blurb spells for an XML verb carries --legend=compact (the legend is most of a small
# --callers/--uses/--impact answer, and byte-identical rows either way); --for never does (its compact legend is its
# own, and the first call of a session wants the full one). The verb list is the shipped policy, spelled here so a
# blurb edit that drops the flag on one of them is red, not a judgement call.
COMPACT_VERBS="callers impact uses expand exemplar quality-delta test-gate pack-task edit-check defs"
BT='`'
"$BIN" wrap claude 2>/dev/null | blurb_body >"$TMP/blurb7"
[ -s "$TMP/blurb7" ] || no "7 presence: no blurb body to inspect"
for _v in $COMPACT_VERBS; do
    _spans="$( grep -oE -- '`[^`]*`' "$TMP/blurb7" | grep -E -- "--$_v(=|$BT| )" )"
    [ -n "$_spans" ] || { no "7 presence: the blurb no longer spells --$_v — re-author this arm"; continue; }
    if printf '%s\n' "$_spans" | grep -vq -- '--legend=compact'; then
        no "7: a blurb command for --$_v lacks --legend=compact: $( printf '%s\n' "$_spans" | grep -v -- '--legend=compact' | head -1 )"
    else
        ok "7: every blurb command for --$_v carries --legend=compact"
    fi
done
if grep -oE -- '`[^`]*`' "$TMP/blurb7" | grep -E -- '--for=' | grep -q -- '--legend=compact'; then
    no "7: a --for command in the blurb carries --legend=compact (the first call wants the full legend; --for's compact legend is its own)"
else
    ok "7: no --for command in the blurb carries --legend=compact"
fi

echo
echo "=== 8. every agent surface also says how to get the FULL legend back (owner question, 2026-09-13) ==="
# Compact is what the generated commands ask for; an agent must also know when and how to ask for the full
# legend (a term it does not recognise, a floor or cap it needs explained, a map a human will read). Four
# surfaces, one sentence each — the wrap blurb (the session-start primer extracts it), the router skill (the
# skills' shared conventions, not seventeen bodies), the prompt router's injected context, and the MCP
# schema's `legend` field. The phrase asserted is the one the four surfaces share; a surface that drops it
# is red, not a judgement call.
FULL_PHRASE='--legend=full'
if grep -qF -- "$FULL_PHRASE" "$TMP/blurb7" && grep -qiF 'definition' "$TMP/blurb7"; then
    ok "8: the wrap blurb says when to add --legend=full"
else
    no "8: the wrap blurb never says how to get the full legend back (no --legend=full line)"
fi
if grep -qF -- "$FULL_PHRASE" "$ROOT/skills/ripwire-router/SKILL.md"; then
    ok "8: skills/ripwire-router/SKILL.md carries the --legend=full convention"
else
    no "8: skills/ripwire-router/SKILL.md never mentions --legend=full"
fi
for _h in ripwire-claude-route.sh ripwire-claude-toolroute.sh ripwire-codex-route.sh; do
    if grep -q -- "add --legend=full" "$ROOT/hooks/$_h"; then
        ok "8: hooks/$_h's injected context says to add --legend=full when a definition is unclear"
    else
        no "8: hooks/$_h's injected context never mentions --legend=full"
    fi
done
if printf '{"jsonrpc":"2.0","id":1,"method":"tools/list"}\n' | "$BIN" --mcp 2>/dev/null | grep -q 'restores the full legend'; then
    ok "8: the MCP schema's legend field says \"full\" restores the full legend"
else
    no "8: the MCP schema's legend field does not say that \"full\" restores the full legend"
fi

echo
echo "=== 9. WRAP-KEEPS-AGENTS-MD: a CLAUDE.md created beside AGENTS.md imports it; AGENTS.md is never touched ==="
# Claude Code reads AGENTS.md only while no CLAUDE.md exists (code.claude.com/docs/en/memory), so a block pasted into a NEW
# CLAUDE.md beside AGENTS.md must open with `@AGENTS.md` (LR6: envoy's 9.5 KB AGENTS.md went unread). Fixtures: only_agents
# (AGENTS.md alone), both (+ CLAUDE.md), dotclaude (+ .claude/CLAUDE.md), none (neither). Premise: the AGENTS.md fixtures
# exist and wrap sees them; zero seen is a FAIL, not a pass.
WK="$TMP/wk"; mkdir -p "$WK/only_agents" "$WK/both" "$WK/dotclaude/.claude" "$WK/none"
for _d in only_agents both dotclaude; do printf '# repo rules\nRun make check before commit.\n' >"$WK/$_d/AGENTS.md"; done
printf '# my rules\n' >"$WK/both/CLAUDE.md"; printf '# my rules\n' >"$WK/dotclaude/.claude/CLAUDE.md"
wk_seen=0
for _d in only_agents both dotclaude; do [ -f "$WK/$_d/AGENTS.md" ] && wk_seen=$(( wk_seen + 1 )); done
wk_sum(){ find "$WK" -type f -exec cksum {} + | sort; }
wk_sum >"$TMP/wk_before"
for _d in only_agents both dotclaude none; do ( cd "$WK/$_d" && "$BIN" wrap claude >"$TMP/wk_$_d.out" 2>/dev/null ); done
( cd "$WK/only_agents" && "$BIN" wrap codex >"$TMP/wk_codex.out" 2>/dev/null )
wk_block(){ sed -n '/^# --- paste into/,/^# --- end paste ---$/p' "$1" | sed '1d;$d'; }
if [ "$wk_seen" -eq 3 ]; then ok "9: premise — 3 AGENTS.md fixtures exist"; else no "9: premise — saw $wk_seen of 3 AGENTS.md fixtures"; fi
if [ "$( wk_block "$TMP/wk_only_agents.out" | head -n 1 )" = "@AGENTS.md" ]; then
    ok "9: AGENTS.md without CLAUDE.md — the CLAUDE.md block opens with the @AGENTS.md import"
else
    no "9: AGENTS.md without CLAUDE.md — the CLAUDE.md block does not open with @AGENTS.md (a new CLAUDE.md would hide AGENTS.md)"
fi
if grep -qF '# AGENTS.md is here and CLAUDE.md is not. Claude Code reads AGENTS.md only while no CLAUDE.md exists, so the' "$TMP/wk_only_agents.out"; then
    ok "9: the recipe says why the import is there"
else
    no "9: the recipe adds the import without saying why"
fi
wk_block "$TMP/wk_only_agents.out" | sed '1,2d' >"$TMP/wk_rest"; wk_block "$TMP/wk_none.out" >"$TMP/wk_plain"
if [ -s "$TMP/wk_plain" ] && cmp -s "$TMP/wk_rest" "$TMP/wk_plain"; then
    ok "9: after the import line and its blank line, the block is the plain block byte for byte"
else
    no "9: the block after the import differs from the plain block (or the plain block is empty)"
fi
for _d in both dotclaude none; do
    if cmp -s "$TMP/wk_$_d.out" "$TMP/wk_none.out" && ! grep -q '^@AGENTS.md$' "$TMP/wk_$_d.out"; then
        ok "9: $_d — no import, output identical to the no-AGENTS.md recipe"
    else
        no "9: $_d — output differs from the no-AGENTS.md recipe or carries @AGENTS.md"
    fi
done
if ! grep -qF -- '# --- paste into AGENTS.md ---' "$TMP/wk_codex.out"; then no "9: wrap codex printed no AGENTS.md block — the arm saw nothing"
elif grep -q '^@AGENTS.md$' "$TMP/wk_codex.out"; then no "9: wrap codex (its block goes INTO AGENTS.md) carries an @AGENTS.md import"
else ok "9: wrap codex — its AGENTS.md block is printed and has no self-import"; fi
wk_sum >"$TMP/wk_after"
if cmp -s "$TMP/wk_before" "$TMP/wk_after"; then ok "9: wrap wrote no file — AGENTS.md and CLAUDE.md bytes unchanged, nothing created"
else no "9: wrap changed or created a file in the fixtures"; fi

echo
if [ "$fail" -eq 0 ]; then
    echo "ALL PASS"
    exit 0
else
    echo "SOME CHECKS FAILED"
    exit 1
fi
