#!/usr/bin/env bash
# connectcheck.sh — gate for the --connect=A,B,C CLI verb + the `connect` MCP verb
# (; the core algorithm is gated separately by connectcorecheck.sh).
#
# Scratch corpus (OUTSIDE test/, so test/golden.xml is untouched): orch() calls a() and b();
# b() calls c(); island() calls nothing and is uncalled. Assertions (design §7):
#   1  connected triple --connect=a,b,c → ONE <g>; nodes {a,b,c,orch}; orch is the Steiner <s> WITH sig=;
#      edges exactly orch→a, orch→b, b→c
#   2  direction correctness: orch→a reported f="orch" t="a" even though the a-leg walked it caller-ward
#   3  unconnected: island lands in <unconnected> (never dropped, never an empty <connect/>)
#   4  determinism: 3 runs byte-identical; warm == --no-cache cold
#   5  G4: xmllint --noout clean
#   6  golden-neutrality: default map on test/fixture byte-identical to test/golden.xml
#   7  radius bound: a dist-8 chain splits at the default R=6, connects at --connect-radius=8
#   8  MUTATION self-tests: a swapped-f/t output MUST trip the direction assertion; an output with the
#      <unconnected> block removed MUST trip the unconnected assertion (the gate can catch both bugs)
#   9  MCP verb smoke: tools/list carries `connect`; tools/call connect {path,symbols} returns the same
#      <connect> payload, deterministic across two calls
#  10  0.6.6 D1 — a terminal NAME with several definitions: the definition that JOINS is searched from, not the
#      lowest id. (a) a Python `main` sorting first beside the C++ `main` that reaches leaf: ONE <g>, the <t> row
#      names src/main.cpp, no <unconnected>; (b) two C++ mains that join equally well: connected, and the root says
#      ambiguous_terminal="main"; (c) a name no definition of which joins: <unconnected>, no ambiguous_terminal=;
#      (d) the MCP connect verb makes the same pick as the CLI
#
# Usage:  test/connectcheck.sh              # uses build/ripwire
#         RIPWIRE_BIN=asan/ripwire test/connectcheck.sh
# Exits non-zero on any failure. Does NOT edit regression.sh.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" connectcheck   # a binary that cannot run fails every arm: stop before them
cd "$ROOT"
echo "connectcheck: BIN=$BIN"

# ── scratch corpus: shared-caller triple + island ──────────────────────────────────────────────────────
SC="$TMP/proj"; mkdir -p "$SC"
cat >"$SC/lib.cpp" <<'CPP'
// scratch corpus for --connect: orch is the shared caller joining a and b; b feeds c; island is alone.
void a() {}
void c() {}
void b() { c(); }
void orch() { a(); b(); }
void island() {}
CPP

# ── 1) connected triple: one <g>, Steiner node orch (as <s> with sig=), the exact 3 edges ──────────────
OUT="$( "$BIN" "$SC" --no-cache --connect=a,b,c 2>/dev/null )"
if printf '%s' "$OUT" | grep -q '<connect '; then ok "--connect emits a <connect> root"; else no "no <connect> root: $( printf '%s' "$OUT" | head -c 200 )"; fi
[ "$( printf '%s' "$OUT" | grep -o '<g ' | wc -l | tr -d ' ' )" = "1" ] \
    && ok "connected triple forms exactly ONE group" || no "expected exactly one <g>: $OUT"
printf '%s' "$OUT" | grep -q '<s n="orch"[^>]* sig="' \
    && ok "orch is the Steiner <s> node and carries sig=" || no "orch missing as <s> with sig=: $OUT"
# HOP-CONTEXT-1: an <e> row may carry the hop record after f= t= (site= call= sig=, test/hopcontextcheck.sh owns them)
for e in '<e f="orch" t="a"' '<e f="orch" t="b"' '<e f="b" t="c"'; do
    if printf '%s' "$OUT" | grep -qE "$e( [a-z_]+=\"[^\"]*\")*/>"; then ok "edge present: $e"; else no "edge missing: $e in $OUT"; fi
done
[ "$( printf '%s' "$OUT" | grep -o '<e f="' | wc -l | tr -d ' ' )" = "3" ] \
    && ok "exactly 3 edges (no spurious edges)" || no "edge count != 3: $OUT"
for t in a b c; do
    if printf '%s' "$OUT" | grep -q "<t n=\"$t\""; then ok "terminal <t n=\"$t\"> present"; else no "terminal $t missing: $OUT"; fi
done
if printf '%s' "$OUT" | grep -q 'est_tokens="'; then ok "root carries est_tokens="; else no "est_tokens missing: $OUT"; fi

# ── 2) direction correctness is covered by the exact-attribute greps above (f=\"orch\" t=\"a\") ────────

# ── 3) unconnected island: always present, never an empty <connect/> ───────────────────────────────────
OUT2="$( "$BIN" "$SC" --no-cache --connect=a,b,island 2>/dev/null )"
printf '%s' "$OUT2" | grep -q '<unconnected radius="[0-9]*"><t n="island"' \
    && ok "island lands in <unconnected> (with the radius that was tried)" || no "island not in <unconnected>: $OUT2"
if printf '%s' "$OUT2" | grep -q '<g '; then ok "the a,b pair still forms a connected <g> beside the island"; else no "a,b group missing: $OUT2"; fi
# a fully-disconnected pair: BOTH terminals appear, in <unconnected>, and the output is never empty
OUT3="$( "$BIN" "$SC" --no-cache --connect=a,island 2>/dev/null )"
printf '%s' "$OUT3" | grep -q '<t n="a"' && printf '%s' "$OUT3" | grep -q '<t n="island"' \
    && ok "a,island: both terminals present (honest partitions, no silent empty)" || no "a,island lost a terminal: $OUT3"

# ── 4) determinism: 3 cold runs byte-identical; warm == cold ───────────────────────────────────────────
"$BIN" "$SC" --no-cache --connect=a,b,c >"$TMP/d1" 2>/dev/null
"$BIN" "$SC" --no-cache --connect=a,b,c >"$TMP/d2" 2>/dev/null
"$BIN" "$SC" --no-cache --connect=a,b,c >"$TMP/d3" 2>/dev/null
diff -q "$TMP/d1" "$TMP/d2" >/dev/null && diff -q "$TMP/d2" "$TMP/d3" >/dev/null \
    && ok "determinism: 3 runs byte-identical" || no "non-deterministic --connect output"
"$BIN" "$SC" --connect=a,b,c >"$TMP/w1" 2>/dev/null     # first cached run
"$BIN" "$SC" --connect=a,b,c >"$TMP/w2" 2>/dev/null     # warm run
if diff -q "$TMP/d1" "$TMP/w2" >/dev/null; then ok "warm == cold (cache-neutral)"; else no "warm run differs from cold"; fi

# ── 5) G4: well-formed XML ──────────────────────────────────────────────────────────────────────────────
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$OUT2" | xmllint --noout - 2>/dev/null; then ok "xml well-formed (xmllint)"; else no "xml malformed"; fi
else
    ok "xmllint absent — skipped"
fi

# ── 6) golden-neutrality: the default map is untouched ─────────────────────────────────────────────────
if [ -f "$ROOT/test/golden.xml" ]; then
    # L1 (2026-09-19): the CLI default legend is compact; test/golden.xml was recorded from the full default, so this arm asks for it.
    "$BIN" test/fixture --no-cache --legend=full 2>/dev/null | diff -q - "$ROOT/test/golden.xml" >/dev/null \
        && ok "golden-neutral: default map byte-identical to test/golden.xml" \
        || no "default map drifted from golden.xml (--connect leaked into the default run)"
else
    ok "golden.xml absent — skipped"
fi

# ── 7) radius bound: dist-8 chain splits at default R=6, connects at --connect-radius=8 ────────────────
CH="$TMP/chain"; mkdir -p "$CH"
{
    echo "void n8() {}"
    for i in 7 6 5 4 3 2 1 0; do echo "void n$i() { n$(( i + 1 ))(); }"; done
} >"$CH/chain.cpp"
R6="$( "$BIN" "$CH" --no-cache --connect=n0,n8 2>/dev/null )"
printf '%s' "$R6" | grep -q '<unconnected' && ! printf '%s' "$R6" | grep -q '<g ' \
    && ok "dist-8 pair splits at the default radius 6" || no "radius bound not honored at R=6: $R6"
R8="$( "$BIN" "$CH" --no-cache --connect=n0,n8 --connect-radius=8 2>/dev/null )"
printf '%s' "$R8" | grep -q '<g ' && printf '%s' "$R8" | grep -q '<s n="n4"' \
    && ok "the pair connects at --connect-radius=8 (bound is real, not decorative)" || no "did not connect at R=8: $R8"

# ── degrade: unresolvable symbol → did-you-mean on stderr, exit 1 ───────────────────────────────────────
ERR="$( "$BIN" "$SC" --no-cache --connect=a,orcj 2>&1 >/dev/null )"; RC=$?
[ "$RC" -ne 0 ] && printf '%s' "$ERR" | grep -qi 'not found' \
    && ok "unresolvable terminal → hard error (exit $RC)" || no "bad terminal did not fail cleanly: rc=$RC err=$ERR"
if printf '%s' "$ERR" | grep -q 'orch'; then ok "did-you-mean suggests 'orch' for 'orcj'"; else no "no did-you-mean suggestion: $ERR"; fi
# terminal-count usage errors: 1 symbol / >16 symbols
"$BIN" "$SC" --no-cache --connect=a >/dev/null 2>&1 && no "single terminal accepted (usage error expected)" || ok "single terminal rejected (needs 2..16)"
MANY="a,b,c,orch,island,a1,a2,a3,a4,a5,a6,a7,a8,a9,a10,a11,a12"
"$BIN" "$SC" --no-cache --connect="$MANY" >/dev/null 2>&1 && no ">16 terminals accepted (usage error expected)" || ok ">16 terminals rejected"

# ── 8) MUTATION self-tests: the two most plausible bugs MUST trip their assertions ─────────────────────
# (a) swapped edge direction: transform the good output as the bug would emit it; the exact-attribute grep must FAIL on it.
MUT_DIR="$( printf '%s' "$OUT" | sed 's/<e f="\([^"]*\)" t="\([^"]*\)"/<e f="\2" t="\1"/g' )"
if printf '%s' "$MUT_DIR" | grep -qE '<e f="orch" t="a"( [a-z_]+="[^"]*")*/>'; then
    no "mutation self-test (direction): swapped f/t output still passes the direction grep — assertion is decoration"
else
    ok "mutation self-test (direction): swapped f/t output correctly FAILS the direction assertion"
fi
# (b) dropped <unconnected> handling: strip the block; the unconnected assertion must FAIL on it.
MUT_UNC="$( printf '%s' "$OUT2" | sed 's/<unconnected[^>]*>.*<\/unconnected>//g' )"
if printf '%s' "$MUT_UNC" | grep -q '<unconnected radius="[0-9]*"><t n="island"'; then
    no "mutation self-test (unconnected): stripped output still passes — assertion is decoration"
else
    ok "mutation self-test (unconnected): stripped <unconnected> correctly FAILS the assertion"
fi

# ── 9) MCP verb smoke (the mcpverbscheck.sh server-harness pattern) ────────────────────────────────────
if command -v python3 >/dev/null 2>&1; then
    mcp_call() { printf '%s\n' "$@" | "$BIN" --mcp 2>/dev/null; }
    LIST_OUT="$( mcp_call '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
                          '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' | tail -1 )"
    printf '%s' "$LIST_OUT" | python3 -c '
import sys, json
r = json.load(sys.stdin)
names = [t["name"] for t in r["result"]["tools"]]
sys.exit(0 if "connect" in names else 1)
' && ok "tools/list carries the connect verb" || no "connect missing from tools/list"

    CMSG='{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"connect","arguments":{"path":"'"$SC"'","symbols":["a","b","c"]}}}'
    mcp_call '{"jsonrpc":"2.0","id":1,"method":"initialize"}' "$CMSG" >"$TMP/m1"
    mcp_call '{"jsonrpc":"2.0","id":1,"method":"initialize"}' "$CMSG" >"$TMP/m2"
    INNER="$( tail -1 "$TMP/m1" | python3 -c '
import sys, json
r = json.load(sys.stdin)
print("__ERROR__:" + json.dumps(r["error"]) if "error" in r else r["result"]["content"][0]["text"])
' )"
    case "$INNER" in
        __ERROR__*) no "connect verb returned error: ${INNER#__ERROR__:}";;
        *'<connect '*) ok "connect verb returns a <connect> payload";;
        *) no "connect verb payload malformed: $( printf '%s' "$INNER" | head -c 200 )";;
    esac
    if printf '%s' "$INNER" | grep -q '<s n="orch"'; then ok "MCP payload carries the orch Steiner node"; else no "MCP payload missing orch: $INNER"; fi
    if diff -q "$TMP/m1" "$TMP/m2" >/dev/null; then ok "connect verb deterministic across two MCP calls"; else no "connect verb non-deterministic"; fi
    # comma-string symbols form + radius arg accepted
    CMSG2='{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"connect","arguments":{"path":"'"$SC"'","symbols":"a,b","radius":3}}}'
    INNER2="$( mcp_call '{"jsonrpc":"2.0","id":1,"method":"initialize"}' "$CMSG2" | tail -1 | python3 -c '
import sys, json
r = json.load(sys.stdin)
print("__ERROR__" if "error" in r else r["result"]["content"][0]["text"])
' )"
    if printf '%s' "$INNER2" | grep -q 'radius="3"'; then ok "comma-string symbols + radius arg honored"; else no "comma-string/radius form failed: $INNER2"; fi
else
    ok "python3 absent — MCP smoke skipped"
fi

# ── 10) 0.6.6 D1: a many-definition terminal is searched from the definition that joins ────────────────
MD="$TMP/multidef"; mkdir -p "$MD/a_bench" "$MD/src"
printf 'def main():\n    pass\n' >"$MD/a_bench/analyze.py"
cat >"$MD/src/main.cpp" <<'CPP'
void leaf() {}
void mid() { leaf(); }
void island2() {}
int main() { mid(); return 0; }
CPP
OUT10="$( "$BIN" "$MD" --no-cache --connect=main,leaf 2>/dev/null )"
if printf '%s' "$OUT10" | grep -q '<unconnected radius='; then no "10a a joining definition of main exists, yet a terminal is <unconnected>: $OUT10"; else ok "10a main,leaf connects (no <unconnected>)"; fi
printf '%s' "$OUT10" | grep -q '<t n="main" t="fn" p="src/main.cpp:4" defs="2"' \
    && ok "10a the main <t> row names the joining definition src/main.cpp:4 (defs=2)" || no "10a main <t> row does not name src/main.cpp:4: $OUT10"
printf '%s' "$OUT10" | grep -q 'ambiguous_terminal=' && no "10a one joining definition must not claim ambiguous_terminal=: $OUT10" || ok "10a a unique join carries no ambiguous_terminal="
MT="$TMP/multitie"; mkdir -p "$MT/src"
printf 'void leaf() {}\nint main() { leaf(); return 0; }\n' >"$MT/src/one.cpp"
printf 'void leaf();\nint main() { leaf(); return 1; }\n' >"$MT/src/two.cpp"
OUT10B="$( "$BIN" "$MT" --no-cache --connect=main,leaf 2>/dev/null )"
printf '%s' "$OUT10B" | grep -q 'ambiguous_terminal="main"' \
    && ok "10b two equally-joining mains: ambiguous_terminal=\"main\" on the root" || no "10b tie not disclosed: $OUT10B"
printf '%s' "$OUT10B" | grep -q '<unconnected radius=' && no "10b tie case must still connect: $OUT10B" || ok "10b tie case connects"
OUT10C="$( "$BIN" "$MD" --no-cache --connect=main,island2 2>/dev/null )"
if printf '%s' "$OUT10C" | grep -q '<unconnected radius='; then ok "10c no definition of main joins island2: <unconnected> kept"; else no "10c expected <unconnected>: $OUT10C"; fi
printf '%s' "$OUT10C" | grep -q 'ambiguous_terminal=' && no "10c an all-unconnected name must not claim ambiguous_terminal=" || ok "10c no ambiguous_terminal= when nothing joins"
if command -v python3 >/dev/null 2>&1; then
    CMSG10='{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"connect","arguments":{"path":"'"$MD"'","symbols":["main","leaf"]}}}'
    INNER10="$( mcp_call '{"jsonrpc":"2.0","id":1,"method":"initialize"}' "$CMSG10" | tail -1 | python3 -c '
import sys, json
r = json.load(sys.stdin)
print("__ERROR__" if "error" in r else r["result"]["content"][0]["text"])
' )"
    printf '%s' "$INNER10" | grep -q '<t n="main" t="fn" p="src/main.cpp:4"' && ! printf '%s' "$INNER10" | grep -q '<unconnected radius=' \
        && ok "10d MCP connect makes the CLI's pick (src/main.cpp:4, connected)" || no "10d MCP connect pick differs: $INNER10"
fi

[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit "$fail"
