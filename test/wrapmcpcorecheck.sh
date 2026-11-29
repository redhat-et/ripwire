#!/usr/bin/env bash
# wrapmcpcorecheck.sh — WRAP-MCP-CORE: an agent whose PRIMARY route is the MCP server (the `MCP config:` row of
# `ripwire wrap`: cursor, windsurf, gemini) registers the 8-tool `core` profile by default, not all 33 tools.
#
# THE COST IT EXISTS FOR. Those agents have no CLI route in their recipe, so the server's tools/list is resident in
# every request of every session: the full catalog is ~40 KB of schemas, the core profile ~12 KB (arm D prints both,
# MEASURED on this binary). `--mcp-tools=full` on `ripwire wrap` is the OFF arm (kill switch): the unflagged server.
#
# THE CONTRACT this gate holds:
#   (A) [red on base] each MCP-primary agent's default recipe writes `"args": ["--mcp", "--mcp-tools=core"]`, counts
#             "(8 total)", and prints ONE comment line naming `--mcp-tools=full` and what batch does and does not reach.
#   (B) `--mcp-tools=full` (the OFF arm) gives the unflagged `["--mcp"]` and "(33 total)"; an explicit list beats
#             the default; OFF and ON outputs differ (GATE-CONTRACT 1), and the switch in force is printed per arm.
#   (C) every agent NOT in the MCP-primary row is byte-identical with and without the change: always against its own
#             explicit-profile twin (claude: `--mcp-tools=no-edit`; the rest: `--mcp-tools=full`), and against a base
#             binary when RIPWIRE_BASE_BIN is set. Counts the agents it compared and FAILs on zero.
#   (D) tools/list under the args the cursor recipe prints = exactly the 8 core tools; bytes full vs core printed.
#   (E) selection premise: one task per dropped tool family, asked through what core lists. A batch-served family must
#             answer ok="1" through batch; a family batch cannot serve must be refused (and the recipe's out-of-reach
#             list must name it). Counts both sides and FAILs on zero.
#
# Usage: bash test/wrapmcpcorecheck.sh [BIN]     (RIPWIRE_BASE_BIN=<base ripwire> adds the base byte-compare in C)

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
BASE_BIN="${RIPWIRE_BASE_BIN:-}"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
check(){ local label="$1"; shift; if "$@"; then ok "$label"; else no "$label"; fi; }
report(){ while IFS= read -r l; do case "$l" in PASS*) ok "${l#PASS }";; *) no "${l#FAIL }";; esac; done; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required for JSON assertions"; exit 2; }
echo "wrapmcpcorecheck: BIN=$BIN BASE_BIN=${BASE_BIN:-<unset>}"

WRAPDIR="$TMP/wrapcwd"; mkdir -p "$WRAPDIR"   # no ./skills here, so the skill scan and install line are stable
wrap(){ local b="$1"; shift; ( cd "$WRAPDIR" && "$b" wrap "$@" --force 2>"$TMP/wrap.err" ); }

# The MCP-primary row, read from the binary's own listing: a row added later is held without editing this gate.
"$BIN" wrap >"$TMP/list.txt" 2>&1 || no "(premise) ripwire wrap (the agent listing) exited $?"
MCP_AGENTS="$( sed -n 's/^  MCP config:  //p' "$TMP/list.txt" )"
ALL_AGENTS="$( sed -n -e 's/^  CLI-first:   //p' -e 's/^  MCP config:  //p' -e 's/^  repo-map:    //p' "$TMP/list.txt" | tr '\n' ' ' )"
echo "MCP-primary: $MCP_AGENTS | all: $ALL_AGENTS"
n_mcp=0; for a in $MCP_AGENTS; do n_mcp=$(( n_mcp + 1 )); done
check "(premise) the listing names $n_mcp MCP-primary agent(s) (FAIL on zero)" test "$n_mcp" -gt 0

echo; echo "=== (A) the default recipe of each MCP-primary agent registers the core profile ==="
for a in $MCP_AGENTS; do
    wrap "$BIN" "$a" >"$TMP/on.$a"
    wrap "$BIN" "$a" --mcp-tools=full >"$TMP/off.$a"
    wrap "$BIN" "$a" --mcp-tools=grep,impact >"$TMP/list.$a"
    echo "  [$a] switch: ON = no --mcp-tools (row default)   OFF = --mcp-tools=full   LIST = --mcp-tools=grep,impact"
    check "(A) $a: JSON args carry --mcp-tools=core" grep -qF '"args": ["--mcp", "--mcp-tools=core"]' "$TMP/on.$a"
    check "(A) $a: verb list says (8 total) and has no edit group" sh -c "grep -qF '(8 total)' '$TMP/on.$a' && ! grep -qE '^#   edit:' '$TMP/on.$a'"
    n_note="$( grep -c -- '--mcp-tools=full lists every tool' "$TMP/on.$a" )"
    check "(A) $a: exactly one comment line names --mcp-tools=full (saw $n_note)" test "$n_note" = 1
    check "(A) $a: the comment line says what batch reaches and what is out of reach" \
        grep -qE '^# .*batch answers .*grep.* as sub-queries; out of reach under core: .*memory_recall' "$TMP/on.$a"
done

echo; echo "=== (B) the OFF arm and an explicit list beat the row default ==="
for a in $MCP_AGENTS; do
    check "(B) $a --mcp-tools=full: the unflagged server, args [\"--mcp\"]" grep -qF '"args": ["--mcp"] }' "$TMP/off.$a"
    check "(B) $a --mcp-tools=full: (33 total), the edit group, no core note" \
        sh -c "grep -qF '(33 total)' '$TMP/off.$a' && grep -qE '^#   edit:' '$TMP/off.$a' && ! grep -qF 'lists every tool' '$TMP/off.$a'"
    check "(B) $a --mcp-tools=grep,impact: that list, not core" \
        sh -c "grep -qF '\"args\": [\"--mcp\", \"--mcp-tools=grep,impact\"]' '$TMP/list.$a' && grep -qF '(2 total)' '$TMP/list.$a'"
    check "(B) $a: OFF and ON outputs differ (GATE-CONTRACT 1)" sh -c "! cmp -s '$TMP/on.$a' '$TMP/off.$a'"
done

echo; echo "=== (C) agents outside the MCP-primary row are unchanged ==="
n_same=0; n_base=0
for a in $ALL_AGENTS; do
    case " $MCP_AGENTS " in *" $a "*) continue;; esac
    wrap "$BIN" "$a" >"$TMP/c.$a"
    if [ "$a" = claude ]; then twin=--mcp-tools=no-edit; else twin=--mcp-tools=full; fi
    wrap "$BIN" "$a" "$twin" >"$TMP/t.$a"
    if [ -s "$TMP/c.$a" ] && cmp -s "$TMP/c.$a" "$TMP/t.$a"; then ok "(C) $a: default == $twin twin"; n_same=$(( n_same + 1 ))
    else no "(C) $a: default differs from its $twin twin"; fi
    if grep -qF -- '--mcp-tools=core' "$TMP/c.$a"; then no "(C) $a: a non-MCP-primary recipe carries --mcp-tools=core"; fi
    if [ -n "$BASE_BIN" ]; then
        wrap "$BASE_BIN" "$a" >"$TMP/b.$a"
        # the command token may be an absolute path to EACH binary when PATH has no ripwire: compare with it masked
        sed -e "s#$BIN#RIPWIRE#g" -e "s#$( dirname "$BIN" )#BINDIR#g" "$TMP/c.$a" >"$TMP/cm.$a"
        sed -e "s#$BASE_BIN#RIPWIRE#g" -e "s#$( dirname "$BASE_BIN" )#BINDIR#g" "$TMP/b.$a" >"$TMP/bm.$a"
        if cmp -s "$TMP/cm.$a" "$TMP/bm.$a"; then ok "(C) $a: byte-identical to base ($( wc -c <"$TMP/c.$a" | tr -d ' ' ) B)"; n_base=$(( n_base + 1 ))
        else no "(C) $a: differs from base: $( diff "$TMP/bm.$a" "$TMP/cm.$a" | head -4 | tr '\n' ' ' )"; fi
    fi
done
check "(C) compared $n_same non-MCP-primary agent(s) to their twin (FAIL on zero)" test "$n_same" -gt 0
if [ -n "$BASE_BIN" ]; then check "(C) compared $n_base agent(s) to base (FAIL on zero)" test "$n_base" -gt 0
else echo "  NOTE  (C) base byte-compare not run: RIPWIRE_BASE_BIN unset (the twin arm above still ran)"; fi

echo; echo "=== (D) tools/list under the recipe's own args ==="
FIX="$TMP/fix"; cp -R "$ROOT/test/zoomfix" "$FIX"
FIRST="$( printf '%s\n' $MCP_AGENTS | head -1 )"
ARGS="$( python3 - "$TMP/on.$FIRST" <<'PY'
import json, re, sys
t = open(sys.argv[1]).read()
m = re.search(r'"args": (\[[^\]]*\])', t)
print(" ".join(json.loads(m.group(1))) if m else "")
PY
)"
echo "  [$FIRST] recipe args: $ARGS"
INIT='{"jsonrpc":"2.0","id":1,"method":"initialize"}'
LIST='{"jsonrpc":"2.0","id":2,"method":"tools/list"}'
# shellcheck disable=SC2086
printf '%s\n%s\n' "$INIT" "$LIST" | "$BIN" "$FIX" $ARGS 2>/dev/null >"$TMP/core.out" || no "(D) the server under the recipe args exited $?"
printf '%s\n%s\n' "$INIT" "$LIST" | "$BIN" "$FIX" --mcp 2>/dev/null >"$TMP/full.out" || no "(D) the full server exited $?"
python3 - "$TMP/core.out" "$TMP/full.out" <<'PY' | report
import json, sys
want = sorted("explore batch from_trace impact uses fetch_body edit_check quality_delta".split())
def load(p):
    ls = [l for l in open(p, encoding="utf-8") if l.strip()]
    return json.loads(ls[0]), ls[1].rstrip("\n"), json.loads(ls[1])
ci, craw, cl = load(sys.argv[1]); fi, fraw, fl = load(sys.argv[2])
got = sorted(t["name"] for t in cl["result"]["tools"])
print(("PASS" if got == want else "FAIL") + " (D) tools/list under the recipe args lists the 8 core tools: %s" % " ".join(got))
cb, fb = len(craw.encode()), len(fraw.encode())
cins, fins = len(ci["result"]["instructions"].encode()), len(fi["result"]["instructions"].encode())
print(("PASS" if cb < fb else "FAIL") + " (D) MEASURED tools/list response: full %d B (%d tools) -> core %d B (%d tools), -%d B; instructions %d -> %d B"
      % (fb, len(fl["result"]["tools"]), cb, len(got), fb - cb, fins, cins))
PY

echo; echo "=== (E) selection premise: each dropped family through what core lists ==="
# A batch-served family: the sub-query must answer ok="1" on the server the recipe registers.
n_served=0; n_out=0
batch_q(){ printf '%s\n%s\n' "$INIT" "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"tools/call\",\"params\":{\"name\":\"batch\",\"arguments\":{\"queries\":[$1]}}}" \
           | "$BIN" "$FIX" $ARGS 2>/dev/null | tail -1; }   # status: judged by the JSON-RPC reply; a refusal is in-band and the server exits 0 at EOF
served(){ # $1 = task label, $2 = sub-query JSON object, $3 = verb
    local r; r="$( batch_q "$2" )"
    if printf '%s' "$r" | python3 -c 'import json,sys; t=json.load(sys.stdin)["result"]["content"][0]["text"]; v=sys.argv[1]; sys.exit(0 if ("verb=\"%s\"" % v) in t and "ok=\"1\"" in t else 1)' "$3" 2>/dev/null
    then ok "(E) served: $1 -> batch {verb:$3} ok=1"; n_served=$(( n_served + 1 ))
    else no "(E) $1 -> batch {verb:$3} did not answer ok=1: $( printf '%s' "$r" | cut -c1-200 )"; fi
}
served "who calls schedRun? (--callers)"          '{"verb":"find_referencing_symbols","symbol":"schedRun"}' find_referencing_symbols
served "what does appMain call? (--callees)"      '{"verb":"find_symbol","symbol":"appMain"}'               find_symbol
served "where is the literal schedRun? (--grep)"   '{"verb":"grep","pattern":"schedRun"}'                    grep
served "building blocks for a task (--for)"        '{"verb":"for","task":"run the scheduler"}'               for
served "repo map (--analyze)"                      '{"verb":"analyze"}'                                      analyze
served "path appMain -> schedRun (--path)"         '{"verb":"path_between","from":"appMain","to":"schedRun"}' path_between
served "best function to imitate (--exemplar)"     '{"verb":"exemplar","kind":"function"}'                   exemplar
# A family batch cannot serve: the direct call is refused on this server, and the recipe names it out of reach.
NOTE_LINE="$( grep -F 'out of reach under core:' "$TMP/on.$FIRST" )"
unserved(){ # $1 = task label, $2 = tool, $3 = arguments JSON
    local r; r="$( printf '%s\n%s\n' "$INIT" "{\"jsonrpc\":\"2.0\",\"id\":8,\"method\":\"tools/call\",\"params\":{\"name\":\"$2\",\"arguments\":$3}}" \
                   | "$BIN" "$FIX" $ARGS 2>/dev/null | tail -1 )"   # status: judged by the JSON-RPC reply (the refusal is in-band)
    local refused=0 named=0
    printf '%s' "$r" | grep -qF 'is not enabled on this server' && refused=1
    printf '%s' "${NOTE_LINE#*out of reach under core:}" | grep -qE "(^|[^a-z_])$2([^a-z_]|\$)" && named=1
    if [ "$refused" = 1 ] && [ "$named" = 1 ]; then ok "(E) NOT served under core: $1 -> $2 refused, and named out of reach"; n_out=$(( n_out + 1 ))
    else no "(E) $1 -> $2: refused=$refused named-in-recipe=$named: $( printf '%s' "$r" | cut -c1-160 )"; fi
}
unserved "recall saved notes (--recall)"           memory_recall         '{"task":"scheduler"}'
unserved "diff blast radius (--situ)"              situational_awareness '{}'
unserved "tests to run for a change (--affected)"  affected              '{"files":"core/scheduler.cpp"}'
unserved "how do N symbols relate (--connect)"     connect               '{"symbols":"appMain,schedRun"}'
unserved "dark/built-off code (--flags)"           flags                 '{}'
unserved "stale doc claims (--doc-drift)"          doc_drift             '{}'
unserved "alternate ranking (--rank-by)"           rank_by               '{"rank_by":"authority"}'
unserved "edit a symbol body (MCP edit twin)"      replace_symbol_body   '{"symbol":"schedRun","new_body":"int schedRun(){return 0;}"}'
check "(E) $n_served dropped family task(s) served through batch (FAIL on zero)" test "$n_served" -gt 0
check "(E) $n_out dropped family task(s) honestly out of reach (FAIL on zero)" test "$n_out" -gt 0

echo
if [ "$fail" = 0 ]; then echo "ALL PASS"; exit 0; fi
echo "SOME CHECKS FAILED"; exit 1
