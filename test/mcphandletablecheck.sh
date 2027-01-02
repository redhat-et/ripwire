#!/usr/bin/env bash
# mcphandletablecheck.sh — H3-A: the MCP handle resolver (src/mcpindex.h resolveHandleAll) costs
# symbols × INDEX BUILDS, not symbols × handle CALLS.
#
# THE DEFECT. resolveHandleAll answered "which NodeId has this handle id?" by walking EVERY symbol and
# re-minting its stable handle identity (handleIdentity → canonicalIdForEmit → two std::string, then
# stableHandleId + FNV-1a) until one hashed to the asked-for id. The identity is a pure function of
# (`ing`, `g`), so every call after the first recomputed a value that had not changed: one `fetch_body`
# by handle, and one handle-targeted edit, each cost a full pass over the corpus's symbols. A session
# that fetched k bodies paid the whole corpus k times — k × symbols, super-linear in the two things an
# agent session grows at once (a bigger repo, and more calls into it).
#
# THE FIX. One `idHash → ids` table (HandleIdTable: HashMap<uint64, SmallVec<NodeId,2>>) built ONCE per
# McpIndex by sharedOnce and dropped by releaseMcpIndexMemory with the `ing` it derives from, so the
# per-call cost is one hash lookup. The build walks ids ascending and only appends, so each list is in
# ascending id order — which is exactly resolveHandleAll's two contracts (`matches` in id order, `best`
# = the lowest id = front()). The answer bytes are the scan's bytes; only the cost moved.
#
# THE INSTRUMENT is a COUNT, not a clock: mcpHandleMintCounter (src/mcpindex.h) counts handle identities
# minted in the process, surfaced as `hmint=` on the RIPWIRE_MCP_TIMINGS line. Exact, load-independent,
# and it cannot pass because the machine was fast — which matters, because a wall-clock arm over an MCP
# session is exactly the shape that flakes on a loaded host.
#
# Arms:
#   (P) PREMISE — the field exists and is NON-VACUOUS: the request that first resolves a handle reports
#       hmint > 0, and that number is the corpus's symbol count, not a constant. Without (P) every
#       arm below would pass on a binary that prints hmint=0 unconditionally.
#   (A) CORRECTNESS — five fetch_body-by-handle calls in one session return BYTE-IDENTICAL payloads (the
#       table serves the same body the scan served), and the handle still round-trips from find_symbol.
#   (B) THE COUNTER — in one session, the FIRST handle resolution mints (P's number) and EVERY later one
#       mints exactly 0. The positive twin is (P): "must not mint" alone passes on unfixed code too.
#   (C) SCALING — a 4x corpus asked 4x as many times must cost at most 8x the counter. Unfixed that cell
#       is 4 × 4 = 16x by construction; fixed it is 4x (the one build over a 4x corpus). 8x is the same
#       generous-but-decisive slack test/traceasanlinearcheck.sh uses.
#
# MUTATION CONTROL. Keep the counter, revert ONLY the resolver to the per-call scan
# (`for id … handleIdentity … if str64(…) == idHash`) and re-run: (A) still passes — the fix is a cost
# change, not a capability change — while (B) goes red (every call mints) and (C) reads 16x. Proven that
# way on this lane before the fix was committed. A binary older than the fix has no `hmint=` field at
# all and fails (P) instead, which is a weaker red: the mutation above is the real control.
#
# Usage:  bash test/mcphandletablecheck.sh   |   bash test/mcphandletablecheck.sh ./build/ripwire .
#         RIPWIRE_BIN=asan/ripwire bash test/mcphandletablecheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" mcphandletablecheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "mcphandletablecheck: python3 required"; exit 2; }
echo "mcphandletablecheck: BIN=$BIN"

# ===================================================================================================
# the corpora: N single-function C files, so the symbol count is N by construction and the 4x step is
# exactly 4x the symbols. Nothing here is written again once the session starts, so no staleness sweep
# can rebuild the index mid-session and legitimately re-mint.
# ===================================================================================================
SMALL=400
BIG=$(( SMALL * 4 ))
gen(){ # $1 = dir, $2 = how many single-function files
    python3 - "$1" "$2" <<'PY'
import os, sys
d, n = sys.argv[1], int(sys.argv[2])
os.makedirs(d, exist_ok=True)
for i in range(n):
    open(os.path.join(d, "m%05d.c" % i), "w").write(
        "int step_%05d( int x )\n{\n    return x + %d;\n}\n" % (i, i))
PY
}
gen "$TMP/small" "$SMALL"
gen "$TMP/big"   "$BIG"

# One MCP session: find_symbol (builds the index and mints a handle), then K fetch_body-by-handle calls.
# Prints one line per fetch_body: "<hmint> <payload-sha>"; the find_symbol line goes to fd 3 as "build <hmint>".
session(){ # $1 = corpus dir, $2 = symbol name, $3 = how many fetch_body calls
    RIPWIRE_MCP_TIMINGS=1 python3 - "$BIN" "$1" "$2" "$3" <<'PY'
import hashlib, json, os, subprocess, sys

binp, root, sym, k = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
p = subprocess.Popen([binp, "--mcp"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                     stderr=subprocess.PIPE, text=True, errors="replace")


def ask(msg):
    p.stdin.write(json.dumps(msg) + "\n")
    p.stdin.flush()
    return p.stdout.readline()


ask({"jsonrpc": "2.0", "id": 1, "method": "initialize"})
line = ask({"jsonrpc": "2.0", "id": 2, "method": "tools/call",
            "params": {"name": "find_symbol", "arguments": {"path": root, "symbol": sym}}})
handle = json.loads(json.loads(line)["result"]["content"][0]["text"])["symbol"]["handle"]
bodies = []
for i in range(k):
    out = ask({"jsonrpc": "2.0", "id": 10 + i, "method": "tools/call",
               "params": {"name": "fetch_body", "arguments": {"path": root, "handle": handle}}})
    # the payload is the verb's own answer; the JSON-RPC envelope carries the per-call id, so compare
    # the payload text, not the line.
    bodies.append(json.loads(json.loads(out)["result"]["content"][0]["text"]))
p.stdin.close()
p.wait()
err = p.stderr.read()
mints = []
for e in err.splitlines():
    if e.startswith("ripwire-timing verb="):
        f = dict(t.split("=", 1) for t in e.split()[1:] if "=" in t)
        mints.append((f.get("verb", "?"), int(f.get("hmint", "-1"))))
print("handle %s" % handle)
for verb, m in mints:
    print("mint %s %d" % (verb, m))
for b in bodies:
    print("body %s" % hashlib.sha256(json.dumps(b, sort_keys=True).encode()).hexdigest())
PY
}

echo
echo "=== small corpus ($SMALL symbols), 5 fetch_body calls in ONE session ==="
OUT_S="$( session "$TMP/small" step_00007 5 2>/dev/null )"
printf '%s\n' "$OUT_S" | sed 's/^/     /'
FETCH_MINTS=( $( printf '%s\n' "$OUT_S" | awk '$1 == "mint" && $2 == "fetch_body" { print $3 }' ) )
BODY_SHAS=(  $( printf '%s\n' "$OUT_S" | awk '$1 == "body" { print $2 }' ) )
HANDLE_S="$( printf '%s\n' "$OUT_S" | awk '$1 == "handle" { print $2 }' )"

# ===================================================================================================
# (P) the premise: the field is there, and the first resolution's number is the corpus, not a constant
# ===================================================================================================
echo "-- (P) hmint is present and non-vacuous"
if [ "${#FETCH_MINTS[@]}" = 5 ]; then
    ok "P1: five fetch_body requests reported an hmint= field"
else
    no "P1: expected 5 fetch_body hmint readings, got ${#FETCH_MINTS[@]} — is RIPWIRE_MCP_TIMINGS's hmint= field present?"
fi
FIRST="${FETCH_MINTS[0]:--1}"
if [ "$FIRST" -ge "$SMALL" ]; then
    ok "P2: the first handle resolution minted $FIRST identities (>= the corpus's $SMALL symbols) — the counter is wired"
else
    no "P2: the first handle resolution minted $FIRST, under the corpus's $SMALL symbols — a constant, not a count"
fi
case "$HANDLE_S" in
    sym#*@*) ok "P3: find_symbol still mints a sym#<hex>@<hex> handle ($HANDLE_S)" ;;
    *)       no "P3: find_symbol did not return a well-formed handle: '$HANDLE_S'" ;;
esac

# ===================================================================================================
# (A) correctness: the table serves the same body, five times over
# ===================================================================================================
echo "-- (A) five resolutions of one handle return byte-identical payloads"
if [ "${#BODY_SHAS[@]}" = 5 ]; then
    same=1
    for s in "${BODY_SHAS[@]}"; do [ "$s" = "${BODY_SHAS[0]}" ] || same=0; done
    if [ "$same" = 1 ]; then
        ok "A1: all five fetch_body payloads are identical (${BODY_SHAS[0]:0:16}…)"
    else
        no "A1: the five fetch_body payloads are not identical: ${BODY_SHAS[*]}"
    fi
else
    no "A1: expected 5 fetch_body payloads, got ${#BODY_SHAS[@]}"
fi

# ===================================================================================================
# (B) the counter: only the FIRST resolution mints
# ===================================================================================================
echo "-- (B) every resolution after the first mints ZERO"
if [ "${#FETCH_MINTS[@]}" = 5 ]; then
    laterTotal=0
    for (( i = 1; i < 5; ++i )); do laterTotal=$(( laterTotal + FETCH_MINTS[i] )); done
    if [ "$laterTotal" = 0 ]; then
        ok "B1: resolutions 2-5 minted 0 identities in total (first: $FIRST) — the table is reused, not rebuilt"
    else
        no "B1: resolutions 2-5 minted $laterTotal identities (${FETCH_MINTS[*]}) — the resolver is re-minting per call"
    fi
fi

# ===================================================================================================
# (C) scaling: 4x corpus asked 4x as often must cost <= 8x the counter
# ===================================================================================================
echo "-- (C) scaling: ${SMALL} symbols x 1 call  vs  ${BIG} symbols x 4 calls"
OUT_B="$( session "$TMP/big" step_00007 4 2>/dev/null )"
sumMints(){ printf '%s\n' "$1" | awk '$1 == "mint" { s += $3 } END { print s + 0 }'; }
OUT_S1="$( session "$TMP/small" step_00007 1 2>/dev/null )"
C_BASE="$( sumMints "$OUT_S1" )"
C_BIG="$( sumMints "$OUT_B" )"
echo "     total hmint: ${SMALL}x1 = $C_BASE    ${BIG}x4 = $C_BIG"
if [ "$C_BASE" -le 0 ]; then
    no "C0: the 1x cell minted nothing — no baseline to scale against"
elif [ "$C_BIG" -le $(( C_BASE * 8 )) ]; then
    ok "C1: 4x corpus x 4x calls cost $C_BIG mints, <= 8x the 1x cell's $C_BASE — linear in the corpus, flat in the calls"
else
    no "C1: 4x corpus x 4x calls cost $C_BIG mints, over 8x the 1x cell's $C_BASE — the resolver still scales with CALLS"
fi
# C2: the rule itself, on fixed numbers, so a green C1 cannot come from an arithmetic slip.
c2(){ # $1 = label, $2 = base, $3 = big, $4 = want (pass|fail)
    got=fail; [ "$3" -le $(( $2 * 8 )) ] && got=pass
    if [ "$got" = "$4" ]; then ok "C2: $1 -> the rule says $got"; else no "C2: $1 -> the rule said $got, wanted $4"; fi
}
c2 "fixed (400 -> 1600 mints, 4x)" 400 1600 pass
c2 "unfixed (400 -> 6400 mints, 16x)" 400 6400 fail

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "FAILURES ABOVE"
fi
exit "$fail"
