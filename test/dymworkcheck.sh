#!/usr/bin/env bash
# dymworkcheck.sh — the did-you-mean raw tie-break (didyoumean.h NameQuery::rawDistance) holds its band schedule by
# COUNT: a narrow pass, then ONE jump to the separator bound (#1187, thanks @IceCodeNew), never the old doubling.
#
# THE CHANGE IT HOLDS (#1187). Two candidates that fold to the same key as the typed name tie on tier and edits, and the
# raw OSA distance breaks the tie. Before #1187 the band started at max(4, length delta) and doubled, recomputing the
# banded DP from scratch each time, so a long folded-equal name paid passes at 4, 8, ..., 256, 512. After it, the band
# is narrow first and then jumps once to `wide` = the separators the fold removed on both sides, a bound the true raw
# distance never exceeds (every other edit would change the folded key). The answer cannot move either way: the loop
# returns only when the distance fits the band. A pure speed change passes every answer gate, so only a work count holds
# it: 2,000-char x 100-name pool, suggestion search 300 -> 142 ms (rev-small3 §1.1).
#
# WHY A COUNTER AND NOT A CLOCK (the house rule, test/defsdeclfoldlinearcheck.sh): RIPWIRE_TEST_DYM_COUNTERS=1 prints one
# `ripwire: dymosa passes=P cells=C` line on stderr at exit — every boundedOsa DP pass and the cells it filled (the band
# width of each row it reached). A count is exact, load-free and equal on every host.
#
# THE FIXTURE (generated, deterministic, seconds). One letter body of L letters; every name is `x` + the body with `_`
# separators in some gaps. The typed name has QGAPS separators in gaps = 0 (mod 4); each indexed name has CGAPS in gaps
# = 2 (mod 4), and one (the winner) has WGAPS. Separators sit at least two gaps apart, so no single edit removes two and
# the raw distance of each pair is exactly its separator count S (typed + candidate's): 270 for the others, 260 for the
# winner. 260 > 256 is the point: the doubling loop must run its 256 pass almost to the last row before it misses, then
# pay a full 512 (first candidate) or cap (the rest) pass on top.
#
# THE BOUND, DERIVED PER PAIR (not a magic number). rawDistance trims the common prefix and suffix, then runs at most two
# passes: band `narrow` = max(4, length delta), then band `wide` = min(cap, max(narrow, S)) <= max(narrow, S). A pass
# with band b fills at most 2b + 1 cells per row, and the rows are the trimmed candidate's bytes. So per candidate:
#     cells <= rows x (2 narrow + 1) + rows x (2 max(narrow, S) + 1),    passes <= 2.
# The #1187 algorithm meets that with room (its narrow pass stops early, and band edges fill less than 2b + 1); the
# doubling loop adds a 128 and a 256 pass that run most of the rows before they miss. Measured 2026-12-31: #1187 fills
# 30,149,050 cells in 96 passes (84% of the 35,617,312 bound); the doubling loop 45,963,382 in 286 (129%).
#
# TWO SEARCHES PER MISS. The --callers refusal runs the suggestion search twice today: selectorrefuse.h notFoundNear
# calls didYouMean, then verbs_navigate.h's withDidYouMean( ing, sel.suggestName, msg ) calls it again for the same
# name. SEARCHES = 2 scales the bound to that, and (P3) asks for at least one pass per candidate PER SEARCH, so a change
# that drops the second search fails (P3) loudly and must lower SEARCHES here, which tightens (B) rather than loosening it.
#
# ARMS. (P) premise: passes > 0 and cells > 0, and at least one pass per candidate per search, so a counter that never
# counts FAILS.
# (B) the bound: cells and passes at or under the per-pair formula above. (A) the answer: the hint names the winner, the
# name the construction makes nearest. (O) counters off: without the variable stdout and stderr carry no counter line,
# and with it stdout is byte-identical and stderr is the same plus exactly that one line. (M) over MCP with
# RIPWIRE_MCP_TIMINGS=1: the find_symbol miss's `ripwire-timing` line carries this request's dym_passes/dym_cells (> 0),
# tools/list's carries dym_passes=0 dym_cells=0, and every line keeps the old fields first with the work keys after.
#
# MUTATION CONTROL (recorded 2026-12-31): restoring the pre-#1187 doubling loop in rawDistance (band starts at
# std::min(cap, std::max(4, int(delta))), then `band = band > cap / 2 ? cap : band * 2;`) FAILS (B1) and (B2) and passes
# every other arm; a counter that never counts (noteWork removed from DymOsaPass) FAILS (P2), (P3) and (B).
#
# Usage:  bash test/dymworkcheck.sh [./build/ripwire]
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_TEST_DYM_COUNTERS
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "dymworkcheck: python3 required"; exit 2; }
echo "dymworkcheck: BIN=$BIN"

python3 -E - "$BIN" <<'PY'
import json, os, random, re, subprocess, sys, tempfile
from pathlib import Path

BIN = sys.argv[1]
L, K, QGAPS, CGAPS, WGAPS, WINNER, SEARCHES = 1200, 24, 140, 130, 120, 11, 2
CTR = "RIPWIRE_TEST_DYM_COUNTERS"
fails = []
def check(ok, label):
    print(("  PASS  " if ok else "  FAIL  ") + label, flush=True)
    if not ok: fails.append(label)

rnd = random.Random(1187)
body = "".join(rnd.choice("abcdefghij") for _ in range(L))
def spell(gaps):
    return "x" + "".join(("_" if i in gaps else "") + ch for i, ch in enumerate(body))
typed = spell(set(rnd.sample(range(4, L, 4), QGAPS)))
names = []
while len(names) < K:
    name = spell(set(rnd.sample(range(2, L, 4), WGAPS if len(names) == WINNER else CGAPS)))
    if name not in names: names.append(name)
winner = names[WINNER]

# The per-pair bound, from rawDistance's own trimming and band schedule (header comment).
def pair_bound(cand):
    p = 0
    while p < len(cand) and p < len(typed) and cand[p].lower() == typed[p].lower(): p += 1
    c, t = cand[p:], typed[p:]
    while c and t and c[-1].lower() == t[-1]: c, t = c[:-1], t[:-1]
    narrow = max(4, abs(len(c) - len(t)))
    seps = sum(ch in "_-" for ch in c) + sum(ch in "_-" for ch in t)
    return len(c) * (2 * narrow + 1) + len(c) * (2 * max(narrow, seps) + 1)
cell_bound, pass_bound = SEARCHES * sum(map(pair_bound, names)), SEARCHES * 2 * K

with tempfile.TemporaryDirectory() as tmp:
    fx = Path(tmp) / "fx"; fx.mkdir()
    (fx / "names.js").write_text("".join(f"function {n}(a) {{ return a; }}\n" for n in names))
    def run(env=None):
        return subprocess.run([BIN, str(fx), "--no-cache", f"--callers={typed}"], env=dict(os.environ, **(env or {})), capture_output=True, text=True)
    off, on = run(), run({CTR: "1"})
    line = re.compile(r"^ripwire: dymosa passes=(\d+) cells=(\d+)\n", re.M)
    hits = line.findall(on.stderr)

    # (P) the instrument counts
    check(len(hits) == 1, f"(P1) {CTR}=1 prints exactly one counter line (found {len(hits)})")
    passes, cells = (int(v) for v in hits[0]) if len(hits) == 1 else (0, 0)
    check(passes > 0 and cells > 0, f"(P2) the counter counted: passes={passes} cells={cells}")
    check(passes >= SEARCHES * K, f"(P3) at least one pass per folded-equal candidate per search: passes={passes} >= {SEARCHES} x K={K}")

    # (B) the bound
    check(0 < cells <= cell_bound, f"(B1) cells={cells} <= per-pair bound {cell_bound} ({100 * cells // max(1, cell_bound)}% of it) — narrow pass, then one jump")
    check(0 < passes <= pass_bound, f"(B2) passes={passes} <= 2 per candidate per search = {pass_bound} — no doubling")

    # (A) the answer
    hint = re.search(r"did you mean '([^']*)'", off.stderr)
    check(hint is not None and hint.group(1) == winner, f"(A1) the hint names the nearest candidate (raw {QGAPS + WGAPS} vs {QGAPS + CGAPS}): " + ("ok" if hint and hint.group(1) == winner else (f"got {hint.group(1)[:40]}..." if hint else f"no hint in {off.stderr[:200]!r}")))

    # (O) counters off: byte-identical
    check("dymosa" not in off.stderr, "(O1) without the variable stderr carries no counter line")
    check(on.stdout == off.stdout and on.returncode == off.returncode, "(O2) stdout and exit code are byte-identical with the counters on")
    check(len(hits) == 1 and line.sub("", on.stderr, count=1) == off.stderr, "(O3) stderr with the counters on = stderr without them + the one counter line")

    # (M) the same counters, per request, on the MCP timing line
    call = lambda i, name, args: {"jsonrpc": "2.0", "id": i, "method": "tools/call", "params": {"name": name, "arguments": args}}
    reqs = [{"jsonrpc": "2.0", "id": 1, "method": "initialize"}, {"jsonrpc": "2.0", "id": 2, "method": "tools/list"},
            call(3, "find_symbol", {"path": str(fx), "symbol": typed})]
    mcp = subprocess.run([BIN, "--mcp"], cwd=fx, input="".join(json.dumps(r) + "\n" for r in reqs), env=dict(os.environ, RIPWIRE_MCP_TIMINGS="1"),
                         capture_output=True, text=True, timeout=300)
    timing = [l for l in mcp.stderr.splitlines() if l.startswith("ripwire-timing ")]
    shape = re.compile(r"^ripwire-timing verb=\S+ wall_ms=[0-9.]+ rebuilt=[01] vri=[01] hmint=\d+( [a-z_]+=\d+)+$")
    fields = lambda l: dict(kv.split("=", 1) for kv in l.split()[1:])
    check(len(timing) == 3 and all(shape.match(l) for l in timing), f"(M1) one timing line per request, old fields first, work keys after: {len(timing)} lines")
    by = {fields(l)["verb"]: fields(l) for l in timing}
    miss, idle = by.get("find_symbol", {}), by.get("tools/list", {})
    check(winner[:40] in mcp.stdout and "did you mean" in mcp.stdout, "(M2) the MCP miss suggests the same winner")
    check(int(miss.get("dym_passes", 0)) >= K and int(miss.get("dym_cells", 0)) > 0,
          f"(M3) the miss's timing line reports its edit-distance work: dym_passes={miss.get('dym_passes')} dym_cells={miss.get('dym_cells')}")
    check(idle.get("dym_passes") == "0" and idle.get("dym_cells") == "0",
          f"(M4) tools/list does no edit distance and says 0: dym_passes={idle.get('dym_passes')} dym_cells={idle.get('dym_cells')}")
    check(list(miss) == list(idle), "(M5) the same keys in the same order on every line (0 printed, never omitted)")

print("ALL PASS" if not fails else f"{len(fails)} FAIL(S)")
sys.exit(1 if fails else 0)
PY
