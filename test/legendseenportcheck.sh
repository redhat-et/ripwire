#!/usr/bin/env bash
# legendseenportcheck.sh — the Codex and opencode ports of the legend-seen hook, their installers, and the --doctor rows.
#
# The shared shell hook (hooks/ripwire-legend-seen.sh, gated by legendseenhookcheck.sh) owns every rule; the ports only
# translate a client's payload into it. So the arms here hold the translation and the posture, the same way:
#   (A) Codex: hooks/ripwire-codex-legend-seen.sh records what a Codex PostToolUse received (tool_response as a string
#       or as {output}), names the FILE on the next PreToolUse with Codex's required permissionDecision:"allow" envelope
#       only for one simple ripwire command, leaves commands carrying shell control/expansion characters completely
#       untouched (no rewrite and no allow), strips permission fields when there is no updatedInput, forgets on
#       SessionStart compact, keeps its state apart from Claude Code's, and honours RIPWIRE_LEGEND_SEEN=0
#   (B) the installers, DEFAULT-ON since owner ruling 111 (2026-11-20): --hook / --codex --hook REGISTER it, as do
#       --hook-legend-seen (Claude), --codex --hook-legend-seen and --opencode --hook-legend-seen, once each however
#       often they run — and --no-hook-legend-seen installs the advisory entries without it, for both clients
#   (C) opencode: the plugin, loaded through the loader the installer writes (one default export), under BOTH plugin
#       APIs — 1.x (the default called as a factory: tool.execute.before/after, tool "bash") and 2.x (the default's
#       id + setup(api): api.tool.hook execute.before/after, tool "shell", rewrite by assigning ev.input) — rewrites the
#       shell call's command once the session holds definitions, leaves other tools alone, records nothing from a
#       truncated output, and forgets on session.compacted
#   (D) --doctor --agent=claude|codex: the legend-seen row is ok and installed="0" when absent, installed="1" and ok
#       when installed, and ok="0" once its script is gone
#   (H) every rewritten call: rc 0, a smaller answer, rows byte-identical to the untouched call
# Usage: test/legendseenportcheck.sh [PATH_TO_RIPWIRE]. Never touches the real ~/.claude, ~/.codex, ~/.config or ~/.ripwire.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_LEGEND_SEEN RIPWIRE_LEGEND_STATE RIPWIRE_HOME BASH_MAX_OUTPUT_LENGTH CLAUDE_CONFIG_DIR CODEX_HOME XDG_CONFIG_HOME
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "legendseenportcheck: no ripwire binary at $BIN"; exit 2; }
JQ="$( command -v jq )" || { echo "legendseenportcheck: jq is required"; exit 2; }
NODE="$( command -v node || true )"

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
H="$TMP/home"; mkdir -p "$H"
PBIN="$TMP/pbin"; mkdir -p "$PBIN"; ln -s "$BIN" "$PBIN/ripwire"; ln -s "$JQ" "$PBIN/jq"; [ -n "$NODE" ] && ln -s "$NODE" "$PBIN/node"
HPATH="$PBIN:/usr/bin:/bin"
REPO="$TMP/repo"; mkdir -p "$REPO"
cat >"$REPO/app.py" <<'SRC'
def helper(x):
    return x + 1

def caller_one():
    return helper(1)

def caller_two():
    return helper(2) + caller_one()
SRC
strip(){ python3 -c 'import re,sys; d=open(sys.argv[1]).read(); d=re.sub(r"<!--.*?-->","",d,flags=re.S); print(re.sub(r"est_tokens=\"\d+\"","",d))' "$1"; }
( cd "$REPO" && env PATH="$HPATH" ripwire . --callers=helper ) >"$TMP/plain" 2>/dev/null
PLAINB=$( wc -c <"$TMP/plain" | tr -d ' ' )
[ "$PLAINB" -gt 0 ] || no "fixture: the plain --callers answer is empty"

# ═══ (A) Codex ═══════════════════════════════════════════════════════════════════════════════════════════════════
CX="$ROOT/hooks/ripwire-codex-legend-seen.sh"
[ -x "$CX" ] || no "(A) $CX missing or not executable"
cx(){ env HOME="$H" PATH="$HPATH" "$@" bash "$CX"; }
cxpre(){ jq -cn --arg c "$1" --arg cwd "$REPO" '{session_id:"cx1",hook_event_name:"PreToolUse",cwd:$cwd,tool_name:"Bash",tool_input:{command:$c}}'; }
cxpost(){ jq -cn --arg c "$1" --rawfile o "$2" --arg shape "$3" --arg cwd "$REPO" \
    '{session_id:"cx1",hook_event_name:"PostToolUse",cwd:$cwd,tool_name:"Bash",tool_input:{command:$c},
      tool_response:(if $shape=="string" then $o else {output:$o} end)}'; }
C1="ripwire . --callers=helper"
out="$( cxpre "$C1" | cx )"
if [ -z "$out" ]; then ok "(A) Codex first call: untouched"; else no "(A) Codex first call touched: $out"; fi
cxpost "$C1" "$TMP/plain" object | cx >/dev/null
SEEN="$H/.ripwire/legend-seen-codex/cx1/main/seen"
if [ -s "$SEEN" ] && [ ! -e "$H/.ripwire/legend-seen/cx1" ]; then ok "(A) a PostToolUse with tool_response {output} is recorded, under Codex's own state dir"
else no "(A) Codex PostToolUse not recorded where expected ($( ls -R "$H/.ripwire" 2>/dev/null | head -5 | tr '\n' ' ' ))"; fi
out="$( cxpre "$C1" | cx )"
got="$( printf '%s' "$out" | jq -r '.hookSpecificOutput.updatedInput.command // empty' )"
rewritten="$got"
if [ "$got" = "ripwire --legend-seen=$SEEN . --callers=helper" ] && printf '%s' "$out" | jq -e '.hookSpecificOutput.permissionDecision == "allow"' >/dev/null; then
    ok "(A) Codex second call: updatedInput names the FILE after the binary word, with permissionDecision allow"
else no "(A) Codex rewrite wrong: $out"; fi

# An allow for a compound Bash call would also approve everything after ripwire. Every character that can separate,
# redirect or expand into another command must therefore produce NO output: no rewrite and no permission decision.
UNSAFE_CMDS=(
    'ripwire . && touch x'
    'ripwire . --callers=helper; touch x'
    'ripwire . --callers=helper & touch x'
    'ripwire . --callers=helper | cat'
    'ripwire . --callers=helper > /tmp/ripwire-hook-out'
    'ripwire . --callers=helper < /dev/null'
    'ripwire . --callers=helper $(touch x)'
    'ripwire . --callers=helper `touch x`'
    $'ripwire . --callers=helper\n touch x'
)
for unsafe in "${UNSAFE_CMDS[@]}"; do
    out="$( cxpre "$unsafe" | cx )"
    shown="$( printf '%s' "$unsafe" | tr '\n' ' ' )"
    if [ -z "$out" ]; then ok "(A) Codex unsafe compound command untouched (no rewrite, no allow): $shown"
    else no "(A) Codex unsafe compound command emitted a rewrite or permission decision: $shown -> $out"; fi
done

# The allow value is not an independent approval. Codex's PreToolUse parser discards updatedInput unless allow accompanies
# it, and its normal approval flow still runs afterwards. Pin the adapter shape independently of the shared hook: every
# other field survives, allow is added only beside updatedInput, and a stray permission field without updatedInput is
# removed. Direct inputs isolate this adapter from changes to the shared hook's output shape.
FA="$TMP/codex-adapter"; mkdir -p "$FA"
cp "$CX" "$FA/ripwire-codex-legend-seen.sh"
cat >"$FA/ripwire-legend-seen.sh" <<'SH'
#!/usr/bin/env bash
cat >/dev/null
printf '%s\n' "$FAKE_SHARED_OUT"
SH
chmod +x "$FA/ripwire-codex-legend-seen.sh" "$FA/ripwire-legend-seen.sh"
fake_out(){ printf '%s' "$1" | env HOME="$H" PATH="$HPATH" FAKE_SHARED_OUT="$2" bash "$FA/ripwire-codex-legend-seen.sh"; }
FAKE_WITH='{"hookSpecificOutput":{"hookEventName":"PreToolUse","updatedInput":{"command":"ripwire --legend-seen=/tmp/seen . --callers=helper","description":"keep me","timeout":120000}},"tracking":"keep"}'
got="$( fake_out "$(cxpre "$C1")" "$FAKE_WITH" )"
if [ "$got" = "$( printf '%s' "$FAKE_WITH" | jq -c '.hookSpecificOutput.permissionDecision="allow"' )" ]; then
    ok "(A) Codex adapter: updatedInput gets permissionDecision allow and every other field is byte-preserved"
else no "(A) Codex adapter changed fields or omitted allow: $got"; fi
FAKE_WITHOUT='{"hookSpecificOutput":{"hookEventName":"PreToolUse","permissionDecision":"allow"},"tracking":"keep"}'
got="$( fake_out "$(cxpre "$C1")" "$FAKE_WITHOUT" )"
if [ "$got" = "$( printf '%s' "$FAKE_WITHOUT" | jq -c 'del(.hookSpecificOutput.permissionDecision)' )" ]; then
    ok "(A) Codex adapter: permissionDecision is stripped when no updatedInput is present"
else no "(A) Codex adapter kept or altered a permission field without updatedInput: $got"; fi
got="$( fake_out "$( cxpre 'ripwire . && touch x' )" "$FAKE_WITH" )"
if [ -z "$got" ]; then
    ok "(A) Codex adapter refuses a fake rewrite for ripwire . && touch x before consulting the shared hook"
else no "(A) Codex adapter accepted a fake rewrite for a compound command: $got"; fi
( cd "$REPO" && env PATH="$HPATH" bash -c "$rewritten" ) >"$TMP/cx.out" 2>/dev/null; rc=$?
if [ "$rc" -eq 0 ] && [ "$( wc -c <"$TMP/cx.out" | tr -d ' ' )" -lt "$PLAINB" ] && [ "$( strip "$TMP/cx.out" )" = "$( strip "$TMP/plain" )" ]; then
    ok "(H) Codex rewritten call: rc 0, $( wc -c <"$TMP/cx.out" | tr -d ' ' ) B against $PLAINB B, rows byte-identical"
else no "(H) Codex rewritten call rc=$rc"; fi
rm -rf "$H/.ripwire"; cxpost "$C1" "$TMP/plain" string | cx >/dev/null
if [ -s "$SEEN" ]; then ok "(A) a PostToolUse with tool_response as a string is recorded too"; else no "(A) string tool_response not recorded"; fi
jq -cn '{session_id:"cx1",hook_event_name:"SessionStart",source:"compact"}' | cx >/dev/null
if [ ! -e "$SEEN" ]; then ok "(A) Codex SessionStart compact forgets the FILE"; else no "(A) SessionStart compact left the FILE"; fi
rm -rf "$H/.ripwire"; cxpost "$C1" "$TMP/plain" object | cx RIPWIRE_LEGEND_SEEN=0 >/dev/null
if [ ! -e "$H/.ripwire" ]; then ok "(A) RIPWIRE_LEGEND_SEEN=0: no state"; else no "(A) opt-out wrote state"; fi

# ═══ (B) installers: DEFAULT-ON (ruling 111), and overridable off in both directions ═════════════════════════════
#     PROOF DIRECTION (§17): the first arm is TIGHTENED (it requires a registration the pre-111 tree does not make),
#     so it carries the red-on-the-unfixed-TREE proof — measured 0/0 on 21d4b66b7. The --no- arm pairs its "no
#     legend-seen entry" with "the advisory entries ARE registered, rc 0", because on a tree that rejects the flag
#     the prohibition half alone would pass having installed nothing.
count(){ jq '[.. | objects | select(has("command")) | .command | select(test("legend-seen"))] | length' "$1" 2>/dev/null || echo x; }
acount(){ jq '[.. | objects | select(has("command")) | .command | select(test("ripwire-nudge|ripwire-codex-nudge"))] | length' "$1" 2>/dev/null || echo x; }
# A HOME OF ITS OWN, and that is load-bearing: the banner below prints on FIRST registration only, so a default
# arm sharing the explicit flags' home would silence the "every installer discloses the rewrite" arm and read as a
# disclosure regression. Measured — it did, once, before this split.
DF="$TMP/idefault"; mkdir -p "$DF"
HOME="$DF" PATH="$HPATH" bash "$ROOT/skills/install.sh" --hook >"$TMP/i.dc" 2>&1; rdc=$?
HOME="$DF" PATH="$HPATH" bash "$ROOT/skills/install.sh" --codex --hook >"$TMP/i.dx" 2>&1; rdx=$?
if [ "$rdc" -eq 0 ] && [ "$rdx" -eq 0 ] && [ "$( count "$DF/.claude/settings.json" )" = 4 ] && [ "$( count "$DF/.codex/hooks.json" )" = 3 ]; then
    ok "(B) --hook and --codex --hook register the legend-seen hook BY DEFAULT: Claude 4 entries, Codex 3 (ruling 111)"
else no "(B) default-on: rc=$rdc/$rdx claude=$( count "$DF/.claude/settings.json" ) codex=$( count "$DF/.codex/hooks.json" ) (want 4 and 3)"; fi
IH="$TMP/ih"; mkdir -p "$IH"
if grep -q "REWRITES a ripwire" "$TMP/i.dc" && grep -q "REWRITES a ripwire" "$TMP/i.dx"; then
    ok "(B) both default installs disclose the rewrite before they write"
else no "(B) a default install registered a rewriting hook silently"; fi
NH="$TMP/nh"; mkdir -p "$NH"
HOME="$NH" PATH="$HPATH" bash "$ROOT/skills/install.sh" --hook --no-hook-legend-seen >"$TMP/i.nc" 2>&1; rnc=$?
HOME="$NH" PATH="$HPATH" bash "$ROOT/skills/install.sh" --codex --hook --no-hook-legend-seen >"$TMP/i.nx" 2>&1; rnx=$?
if [ "$rnc" -eq 0 ] && [ "$rnx" -eq 0 ] && [ "$( count "$NH/.claude/settings.json" )" = 0 ] && [ "$( count "$NH/.codex/hooks.json" )" = 0 ] \
   && [ "$( acount "$NH/.claude/settings.json" )" -gt 0 ] && [ "$( acount "$NH/.codex/hooks.json" )" -gt 0 ]; then
    ok "(B) --no-hook-legend-seen: both clients get the advisory entries and NO rewriting hook"
else no "(B) --no-hook-legend-seen: rc=$rnc/$rnx seen=$( count "$NH/.claude/settings.json" )/$( count "$NH/.codex/hooks.json" ) advisory=$( acount "$NH/.claude/settings.json" )/$( acount "$NH/.codex/hooks.json" )"; fi
for i in 1 2; do
    HOME="$IH" PATH="$HPATH" bash "$ROOT/skills/install.sh" --hook-legend-seen >"$TMP/i.c$i" 2>&1 || no "(B) --hook-legend-seen run $i failed"
    HOME="$IH" PATH="$HPATH" bash "$ROOT/skills/install.sh" --codex --hook-legend-seen >"$TMP/i.x$i" 2>&1 || no "(B) --codex --hook-legend-seen run $i failed"
    HOME="$IH" PATH="$HPATH" bash "$ROOT/skills/install.sh" --opencode --hook-legend-seen >"$TMP/i.o$i" 2>&1 || no "(B) --opencode --hook-legend-seen run $i failed"
done
if [ "$( count "$IH/.claude/settings.json" )" = 4 ] && [ "$( count "$IH/.codex/hooks.json" )" = 3 ] && [ -f "$IH/.config/opencode/plugin/ripwire-legend-seen.js" ]; then
    ok "(B) --hook-legend-seen: Claude 4 entries, Codex 3, the opencode loader — once each after two runs"
else no "(B) counts after two runs: claude=$( count "$IH/.claude/settings.json" ) codex=$( count "$IH/.codex/hooks.json" )"; fi
if grep -q "REWRITES a ripwire" "$TMP/i.c1" && grep -q "REWRITES a ripwire" "$TMP/i.x1" && grep -q "REWRITES a ripwire" "$TMP/i.o1"; then ok "(B) every installer says it rewrites a command before it does"
else no "(B) an installer did not disclose the rewrite"; fi
# --opencode alone: the legend-seen plugin is the ONLY thing this installer has for opencode, so ruling 111's
# default makes it install rather than refuse and name the flag. TIGHTENED arm (it requires the loader to exist):
# red on the unfixed tree, which exits 2 and writes nothing. The refusal is kept for --no-hook-legend-seen, where
# there is genuinely nothing left to do, and that half is asserted too — by its MESSAGE, because a bare "exits 2"
# passes on the unfixed tree as well (it refuses with "unknown option --no-hook-legend-seen"), which is a pass that
# carries no information. Measured red on 21d4b66b7 once the message is part of the arm.
OA="$TMP/oa"; mkdir -p "$OA"
HOME="$OA" PATH="$HPATH" bash "$ROOT/skills/install.sh" --opencode >"$TMP/i.oa" 2>&1; rc=$?
if [ "$rc" -eq 0 ] && [ -f "$OA/.config/opencode/plugin/ripwire-legend-seen.js" ] && grep -q "REWRITES a ripwire" "$TMP/i.oa"; then
    ok "(B) --opencode alone installs the legend-seen plugin BY DEFAULT, disclosing the rewrite (ruling 111)"
else no "(B) --opencode alone: rc=$rc loader=$( [ -f "$OA/.config/opencode/plugin/ripwire-legend-seen.js" ] && echo yes || echo no )"; fi
# Since 2026-12-28 --opencode also installs the skills (opencode 2.x's `skill` tool reads ~/.config/opencode/skills; the
# skill side is gated in skillinstallcheck.sh (2c)), so --no-hook-legend-seen no longer leaves nothing to do: it installs
# the skills, writes no loader, says so, and exits 0. Red on the tree before, which refused with status 2.
HOME="$TMP/ob" PATH="$HPATH" bash "$ROOT/skills/install.sh" --opencode --no-hook-legend-seen >"$TMP/i.ob" 2>&1; rc=$?
if [ "$rc" -eq 0 ] && [ ! -e "$TMP/ob/.config/opencode/plugin/ripwire-legend-seen.js" ] && [ -f "$TMP/ob/.config/opencode/skills/.ripwire-manifest-v1" ] \
   && grep -q 'skipped the opencode legend-seen plugin' "$TMP/i.ob"; then
    ok "(B) --opencode --no-hook-legend-seen installs the skills and no plugin, and says it skipped the plugin"
else no "(B) --opencode --no-hook-legend-seen rc=$rc: $( tail -2 "$TMP/i.ob" | tr '\n' ' ' )"; fi
# ONE export in the loader, the default: opencode 2.x refuses a plugin module without a default ("Plugin must export a
# default definition with an id and an effect or setup function", measured on 2.0.29), and opencode 1.x calls EVERY
# exported function as a plugin, so a second export would register the rewrite twice there. Red before (one named export).
LOADER="$OA/.config/opencode/plugin/ripwire-legend-seen.js"
if [ "$( grep -c '^export' "$LOADER" 2>/dev/null )" = 1 ] && grep -q '^export default ' "$LOADER"; then
    ok "(B) the opencode loader has exactly one export, the default (2.x needs it; 1.x would register a second export twice)"
else no "(B) opencode loader exports: $( grep '^export' "$LOADER" 2>/dev/null | tr '\n' ' ' )"; fi

# ═══ (C) opencode, through the loader the installer wrote ════════════════════════════════════════════════════════
if [ -z "$NODE" ]; then
    no "(C) node is not on PATH: the opencode plugin cannot be exercised here"
else
    cmd0="ripwire . --callers=helper"
    # Through the LOADER's default export, under BOTH plugin APIs one module serves (measured against opencode 2.0.29):
    #   1.x: the default is called as a factory ({ directory }) => { "tool.execute.before", "tool.execute.after", event },
    #        shell tool "bash";
    #   2.x: the default is a plain { id, setup(api) } object (2.x refuses a function, measured); hooks come from api.tool.hook("execute.before"|"execute.after", fn), a
    #        rewrite assigns ev.input, the shell tool is "shell", a finished call is { status, result: { content: [text] } },
    #        and events are { type, data: { sessionID } }.
    # The 2.x api object below is the shape opencode 2.0.29's own setup adapter hands a plugin; tmp/orch-1228's sandbox run
    # verified the real thing end to end. Every 2.x arm is red on the tree before (no default export, "bash" only).
    cat >"$TMP/oc.mjs" <<'JS'
import { pathToFileURL } from "node:url";
import { execSync } from "node:child_process";
import { readFileSync } from "node:fs";
const [ loader, repo, plain ] = process.argv.slice( 2 );
// OC_FAKE_HOST stands in for the host binary the plugin asks `--version`, for the import only (CodeRabbit #1167)
const realExec = process.execPath;
if( process.env.OC_FAKE_HOST ) { process.execPath = process.env.OC_FAKE_HOST; }
const def = ( await import( pathToFileURL( loader ).href ) ).default;
process.execPath = realExec;
const out = { kind: typeof def, v1: {}, v2: {} };
const cmd = "ripwire . --callers=helper";
const text = readFileSync( plain, "utf8" );
// ── 1.x ──
if( typeof def === "function" )
{
    const p = await def( { directory: repo } );
    const before = async ( tool, command ) => { const o = { args: { command } }; await p[ "tool.execute.before" ]( { tool, sessionID: "ses_v1", callID: "c" }, o ); return o.args.command; };
    const after = async ( tool, command, output, truncated ) => p[ "tool.execute.after" ]( { tool, sessionID: "ses_v1", callID: "c", args: { command } }, { title: "", output, metadata: { truncated } } );
    out.v1.first = await before( "bash", cmd );
    await after( "bash", cmd, text, true );
    out.v1.afterTruncated = await before( "bash", cmd );
    await after( "bash", cmd, text, false );
    out.v1.second = await before( "bash", cmd );
    out.v1.shell = await before( "shell", cmd );
    out.v1.otherTool = await before( "read", cmd );
    out.v1.ran = execSync( out.v1.second, { cwd: repo, encoding: "utf8" } );
    await p.event( { event: { type: "session.compacted", properties: { sessionID: "ses_v1" } } } );
    out.v1.afterCompact = await before( "bash", cmd );
}
// ── 2.x ──
out.v2.shape = typeof def?.id === "string" && def.id.length > 0 && typeof def?.setup === "function";
if( out.v2.shape )
{
    const hooks = {};
    let sub;
    await def.setup( { location: { directory: repo }, tool: { hook: async ( name, fn ) => { hooks[ name ] = fn; } }, event: { subscribe: async ( fn ) => { sub = fn; } } } );
    const before = async ( tool, command ) => { const ev = { tool, sessionID: "ses_v2", id: "c", input: { command, description: "d" } }; await hooks[ "execute.before" ]( ev ); return ev.input; };
    const after = async ( tool, command, output, truncated ) => hooks[ "execute.after" ]( { tool, sessionID: "ses_v2", id: "c", input: { command }, status: "completed",
        result: { content: [ { type: "text", text: output }, { type: "text", text: "Exited with code 0" } ], metadata: { status: "completed", truncated, exit: 0 } } } );
    out.v2.hooks = Object.keys( hooks ).sort().join( "," );
    out.v2.first = ( await before( "shell", cmd ) ).command;
    await after( "shell", cmd, text, true );
    out.v2.afterTruncated = ( await before( "shell", cmd ) ).command;
    await after( "shell", cmd, text, false );
    const second = await before( "shell", cmd );
    out.v2.second = second.command;
    out.v2.keptOtherArgs = second.description === "d";
    out.v2.otherTool = ( await before( "read", cmd ) ).command;
    out.v2.ran = execSync( out.v2.second, { cwd: repo, encoding: "utf8" } );
    await sub?.( { type: "session.compacted", data: { sessionID: "ses_v2" } } );
    out.v2.afterCompact = ( await before( "shell", cmd ) ).command;
}
console.log( JSON.stringify( out ) );
JS
    # The module picks its default from the HOST's `<execPath> --version`: under node (no "opencode vN" answer) the 1.x
    # factory, which is also what an unrecognized host gets; RIPWIRE_OPENCODE_API=2 pins the 2.x { id, setup } object,
    # which is what opencode 2.0.29 gets on its own (verified in the sandbox run). Each API runs in its own process.
    OC1="$( cd "$REPO" && env -u RIPWIRE_OPENCODE_API HOME="$IH" PATH="$HPATH" node "$TMP/oc.mjs" "$IH/.config/opencode/plugin/ripwire-legend-seen.js" "$REPO" "$TMP/plain" 2>"$TMP/oc.err" )"
    OC2="$( cd "$REPO" && env RIPWIRE_OPENCODE_API=2 HOME="$IH" PATH="$HPATH" node "$TMP/oc.mjs" "$IH/.config/opencode/plugin/ripwire-legend-seen.js" "$REPO" "$TMP/plain" 2>>"$TMP/oc.err" )"
    OC="$( printf '%s\n%s\n' "$OC1" "$OC2" | jq -cs '{ kind1: .[0].kind, kind2: .[1].kind, v1: .[0].v1, v2: .[1].v2 }' 2>/dev/null )"
    j(){ printf '%s' "$OC" | jq -r "$1" 2>/dev/null; }
    if [ "$( j .kind1 )" = function ] && [ "$( j .kind2 )" = object ]; then
        ok "(C) the loader's default is the 1.x factory on a host that is not opencode 2.x, and the 2.x { id, setup } object when 2.x is pinned"
    else no "(C) loader default kinds: unpinned=$( j .kind1 ) pinned-2=$( j .kind2 ) (want function, object)"; fi
    # hostMajor()'s positive detection, unpinned: a host that answers "opencode v2.0.29" gets the object, "opencode v1.4.3"
    # the factory, and RIPWIRE_OPENCODE_API=1 wins over a detected 2.x host. A probe that always answered 0 passes the arm
    # above; it fails this one.
    printf '#!/bin/sh\necho "opencode v2.0.29"\n' >"$TMP/host2"; printf '#!/bin/sh\necho "opencode v1.4.3"\n' >"$TMP/host1"
    chmod +x "$TMP/host2" "$TMP/host1"
    ock(){ ( cd "$REPO" && env "$@" HOME="$IH" PATH="$HPATH" node "$TMP/oc.mjs" "$IH/.config/opencode/plugin/ripwire-legend-seen.js" "$REPO" "$TMP/plain" 2>>"$TMP/oc.err" ) | jq -r .kind 2>/dev/null; }
    kH2="$( ock -u RIPWIRE_OPENCODE_API OC_FAKE_HOST="$TMP/host2" )"; kH1="$( ock -u RIPWIRE_OPENCODE_API OC_FAKE_HOST="$TMP/host1" )"
    kP1="$( ock RIPWIRE_OPENCODE_API=1 OC_FAKE_HOST="$TMP/host2" )"
    if [ "$kH2" = object ] && [ "$kH1" = function ] && [ "$kP1" = function ]; then
        ok "(C) unpinned, a host answering 'opencode v2.0.29' gets the { id, setup } object and 'v1.4.3' the factory; RIPWIRE_OPENCODE_API=1 overrides a 2.x host"
    else no "(C) host detection: v2 host=$kH2 v1 host=$kH1 pinned-1 on v2 host=$kP1 (want object, function, function)"; fi
    for api in v1 v2; do
        if [ "$api" = v1 ]; then sid=ses_v1; sh=bash; label="opencode 1.x (default called as a factory)"; else sid=ses_v2; sh=shell; label="opencode 2.x (default id + setup)"; fi
        SEENO="$IH/.ripwire/legend-seen-opencode/$sid/main/seen"
        if [ "$( j ".$api.first" )" = "$cmd0" ] && [ "$( j ".$api.afterTruncated" )" = "$cmd0" ]; then ok "(C) $label: first call untouched, and a truncated output records nothing"
        else no "(C) $label first/truncated: [$( j ".$api.first" )] [$( j ".$api.afterTruncated" )] $( head -c 300 "$TMP/oc.err" )"; fi
        if [ "$( j ".$api.second" )" = "ripwire --legend-seen=$SEENO . --callers=helper" ]; then ok "(C) $label: the next $sh call's command names the session FILE"
        else no "(C) $label rewrite: [$( j ".$api.second" )]"; fi
        if [ "$( j ".$api.otherTool" )" = "$cmd0" ]; then ok "(C) $label: another tool's args are left alone"; else no "(C) $label touched a non-shell tool: [$( j ".$api.otherTool" )]"; fi
        j ".$api.ran" >"$TMP/oc.$api.out"
        if [ "$( wc -c <"$TMP/oc.$api.out" | tr -d ' ' )" -lt "$PLAINB" ] && [ "$( strip "$TMP/oc.$api.out" )" = "$( strip "$TMP/plain" )" ]; then ok "(H) $label rewritten call: a smaller answer, rows byte-identical"
        else no "(H) $label rewritten call differs or did not shrink"; fi
        if [ "$( j ".$api.afterCompact" )" = "$cmd0" ]; then ok "(C) $label: session.compacted forgets the FILE"; else no "(C) $label compaction kept the FILE: [$( j ".$api.afterCompact" )]"; fi
    done
    if [ "$( j .v1.shell )" = "ripwire --legend-seen=$IH/.ripwire/legend-seen-opencode/ses_v1/main/seen . --callers=helper" ]; then ok "(C) opencode 1.x: a tool named shell is rewritten too"
    else no "(C) opencode 1.x shell tool: [$( j .v1.shell )]"; fi
    if [ "$( j .v2.shape )" = true ] && [ "$( j .v2.hooks )" = "execute.after,execute.before" ] && [ "$( j .v2.keptOtherArgs )" = true ]; then
        ok "(C) opencode 2.x: the default carries id + setup, setup registers execute.before and execute.after, a rewrite keeps the call's other args"
    else no "(C) opencode 2.x shape: shape=$( j .v2.shape ) hooks=[$( j .v2.hooks )] keptOtherArgs=$( j .v2.keptOtherArgs )"; fi
fi

# ═══ (D) --doctor rows ═══════════════════════════════════════════════════════════════════════════════════════════
row(){ ( cd "$REPO" && env HOME="$1" PATH="$HPATH" ripwire . --doctor --agent="$2" 2>/dev/null ) | grep -o "<c n=\"$2-legend-seen\"[^>]*>"; }
DH="$TMP/dh"; mkdir -p "$DH"
r="$( row "$DH" claude )"
if printf '%s' "$r" | grep -q 'ok="1"' && printf '%s' "$r" | grep -q 'installed="0"'; then ok "(D) claude-legend-seen absent: ok, installed=\"0\" (a home that ran no installer)"; else no "(D) claude row absent-case: [$r]"; fi
r="$( row "$IH" claude )"
if printf '%s' "$r" | grep -q 'ok="1"' && printf '%s' "$r" | grep -q 'installed="1"'; then ok "(D) claude-legend-seen installed: ok, installed=\"1\""; else no "(D) claude row installed-case: [$r]"; fi
r="$( row "$IH" codex )"
if printf '%s' "$r" | grep -q 'ok="1"' && printf '%s' "$r" | grep -q 'installed="1"'; then ok "(D) codex-legend-seen installed: ok, installed=\"1\""; else no "(D) codex row installed-case: [$r]"; fi
# a broken install: registered from a copy whose script is then removed
BR="$TMP/broken"; mkdir -p "$BR/home"; cp -R "$ROOT/skills" "$BR/skills"; cp -R "$ROOT/hooks" "$BR/hooks"
HOME="$BR/home" PATH="$HPATH" bash "$BR/skills/install.sh" --hook-legend-seen >/dev/null 2>&1
rm -f "$BR/hooks/ripwire-legend-seen.sh"
r="$( row "$BR/home" claude )"
if printf '%s' "$r" | grep -q 'ok="0"' && printf '%s' "$r" | grep -q 'hint='; then ok "(D) claude-legend-seen with its script gone: ok=\"0\" and a hint"; else no "(D) broken install not reported: [$r]"; fi

if [ "$fail" -eq 0 ]; then echo "legendseenportcheck: all arms PASS"; exit 0; fi
echo "legendseenportcheck: FAILURES"; exit 1
