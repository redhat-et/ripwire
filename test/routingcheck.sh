#!/usr/bin/env bash
# routingcheck.sh — THE ROUTING SWITCH (src/forrouteswitch.h, lane ROUTING 11-25) and the first of its two defaults, the FILE-GAP
# GROUND of `--for`'s confidence= (src/lexical.h headFileGapPct + deriveForConfidence): when the best row of any other file trails
# r=1 by 20 % or more, confidence="high" even without a 20 % adjacent step, and the header says why with file_gap_pct="N".
# The second default (the θ17 edit-file body form) has its own gate, test/bodyeditcheck.sh; arm (T) here only pins that it is on.
# ARMS (every one NEW: a binary without the switch serves no file_gap_pct=, so G1/G2/T fail)
#   (G0)  not vacuous: the GAP question answers confidence="low" with the switch off and "high" with it on
#   (G1)  ON, GAP question: the header has confidence="high" margin_pct="0" file_gap_pct="N", N >= 20; the default (compact) legend
#         and --legend=compact carry the compact clause exactly once, --legend=full its full definition exactly once; MCP carries it too
#   (G2)  PRESENT ONLY WHEN IT GROUNDS: a low answer and a sharp/complete high answer carry no file_gap_pct= and no clause
#   (O)   OFF SWITCH: RIPWIRE_ROUTING=0 answers carry no file_gap_pct=, no clause, no body_form="edit"; with RIPWIRE_PARENT_BIN set (a
#         binary from before the switch) every OFF answer is the parent's default byte for byte (GAP, LOW, NAMED, EDIT, EDIT page 2,
#         EDIT whole, GAP --legend=compact, GAP --legend=full, GAP over MCP, GAP --json)
#   (J)   --json: the header carries "file_gap_pct":N, the XML value, on the GAP answer; none on LOW, NAMED or RIPWIRE_ROUTING=0
#   (T)   θ17 default: the EDIT question's default page has body_form="edit"; RIPWIRE_ROUTING=0 has none
#   (C)   CAPPED DEFAULTS (int-071 round 3; the arms above read the uncapped pages): GAP's header stays grounded and its clause is on
#         page 1 or one --legend=last away; every EDIT body is on page 1 or behind a pointer row with next= (test/lib/honestcut.py)
#   (D)   well formed (xmllint) and deterministic (two ON runs)
#   (M)   MUTATION NEGATIVE CONTROLS: G1's detector FAILS on the OFF GAP page; G2's detector FAILS on the ON GAP page
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" routingcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "routingcheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "routingcheck: xmllint required"; exit 2; }
PARENT="${RIPWIRE_PARENT_BIN:-}"
echo "routingcheck: BIN=$BIN${PARENT:+ PARENT=$PARENT}"
cd "$ROOT" || exit 2
unset RIPWIRE_ROUTING RIPWIRE_BODIES_EDIT RIPWIRE_BODY_POINTERS
# EXPLORE-CAP + ORD (int-071 round 3): GAP and EDIT are exploratory pages over the 10,000 B cap. Capped, GAP's page 1 sheds its legend
# to the core pointer (the file-gap clause one --legend=last away) and EDIT's bodies take the cap's pointer form, not the edit form.
# This gate pins the routing defaults, not the cap (classbudgetcheck owns that): read the uncapped pages, as forbodyslotcheck does;
# (C) holds the capped defaults to the honest-cut contract.
export RIPWIRE_EXPLORATORY_CAP=0
# ISOLATION (sprint073r4): GAP's ground is a property of this tree's lexical scores — lexical.h's best row 23.97, verbs_for.h's
# 18.57, a 22 % file gap. The file-evidence prior (src/filepool.h, default on, conceptual route) adds a file-level term to every
# leading row, and verbs_for.h pools more matching rows than lexical.h (+3.6 against +3.3), so the gap reads 18 % and the answer
# is honestly low: the prior's own belief is that the second file is closer. That is a ranking pass moving the fixture across the
# 20 % line, not the routing switch; this gate pins the switch and its clause, so every run reads the pre-prior scores.
export RIPWIRE_NO_FILE_PRIOR=1
exec python3 - "$BIN" "$PARENT" <<'PY'
import json, os, re, subprocess, sys
BIN, PARENT = sys.argv[1], sys.argv[2]
GAP   = "where is the adaptive cut computed"            # no 20 % adjacent step; the 2nd file trails r=1 by >= 20 %
LOW   = "tiny shape detector"                           # low either way
NAMED = "headFileGapPct"                                # high on its own (complete), no file-gap ground needed
EDIT  = "fix the act line insertion in a for answer"    # an edit task: θ17's form
fail = 0
def ok(m): print("  PASS  " + m)
def no(m):
    global fail; fail = 1; print("  FAIL  " + m)
def run(argv, off=False, binary=None, capped=False):
    env = dict(os.environ)
    if off: env["RIPWIRE_ROUTING"] = "0"
    if capped: env.pop("RIPWIRE_EXPLORATORY_CAP", None)   # the shipped default: the exploratory cap on
    p = subprocess.run([binary or BIN, "src", "--no-cache"] + argv, capture_output=True, env=env, stdin=subprocess.DEVNULL)
    if p.returncode != 0:   # a crash or refusal fails here, with its stderr, not later as a confusing missing attribute
        no(f"{argv} exited {p.returncode}: {p.stderr.decode('utf8', 'replace').strip()[:400]}")
    return p.stdout.decode("utf8", "replace")
def mcp(args, off=False, binary=None):
    env = dict(os.environ)
    if off: env["RIPWIRE_ROUTING"] = "0"
    req = [{"jsonrpc": "2.0", "id": 0, "method": "initialize"}, {"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": {"name": "for", "arguments": args}}]
    p = subprocess.run([binary or BIN, "src", "--mcp"], input="".join(json.dumps(r) + "\n" for r in req).encode(), capture_output=True, env=env)
    if p.returncode != 0:
        no(f"--mcp {args} exited {p.returncode}: {p.stderr.decode('utf8', 'replace').strip()[:400]}")
    for line in p.stdout.decode("utf8", "replace").splitlines():
        try: r = json.loads(line)
        except ValueError: continue
        if r.get("id") == 1: return "".join(c.get("text", "") for c in r.get("result", {}).get("content", []))
    return ""
root = lambda t: t.split(">", 1)[0]
attr = lambda t, k: (re.search(r' ' + k + r'="([^"]*)"', root(t)) or [None, None])[1]
FULL_DEF = "file_gap_pct= how far the best row of any other file trails r=1"
COMPACT_DEF = "file_gap_pct=: other files trail r=1"
def grounded(t, compact=False):   # G1's detector
    n = attr(t, "file_gap_pct")
    return (attr(t, "confidence") == "high" and attr(t, "margin_pct") == "0" and n is not None and n.isdigit() and int(n) >= 20
            and t.count(COMPACT_DEF if compact else FULL_DEF) == 1)
def absent(t):                     # G2's detector
    return "file_gap_pct" not in t
A = {k: run(["--for=" + q]) for k, q in (("gap", GAP), ("low", LOW), ("named", NAMED), ("edit", EDIT))}
O = {k: run(["--for=" + q], off=True) for k, q in (("gap", GAP), ("low", LOW), ("named", NAMED), ("edit", EDIT))}
gapc, gapc_off = run(["--for=" + GAP, "--legend=compact"]), run(["--for=" + GAP, "--legend=compact"], off=True)
gapf, gapf_off = run(["--for=" + GAP, "--legend=full"]), run(["--for=" + GAP, "--legend=full"], off=True)
gapm, gapm_off = mcp({"task": GAP}), mcp({"task": GAP}, off=True)
p2, p2_off = run(["--for=" + EDIT, "--page-bytes=12000:2"]), run(["--for=" + EDIT, "--page-bytes=12000:2"], off=True)
wh_off = run(["--for=" + EDIT, "--page-bytes=0"], off=True)
J = {k: run(["--for=" + q, "--json"]) for k, q in (("gap", GAP), ("low", LOW), ("named", NAMED))}
gapj_off = run(["--for=" + GAP, "--json"], off=True)
# G0
if attr(O["gap"], "confidence") == "low" and attr(A["gap"], "confidence") == "high": ok("(G0) GAP: low with the switch off, high with it on")
else: no(f"(G0) vacuous: GAP off={attr(O['gap'], 'confidence')} on={attr(A['gap'], 'confidence')}")
# G1
if grounded(A["gap"], compact=True): ok(f"(G1) GAP: confidence=high margin_pct=0 file_gap_pct={attr(A['gap'], 'file_gap_pct')}, its clause once")
else: no("(G1) GAP: no grounded high header, or the clause is missing / repeated")
if grounded(gapf): ok("(G1) GAP --legend=full: the full definition once")
else: no("(G1) GAP --legend=full: the full definition is missing or repeated")
if grounded(gapc, compact=True): ok("(G1) GAP --legend=compact: the compact clause once")
else: no("(G1) GAP --legend=compact: the compact clause is missing or repeated")
mcpgap = re.search(r' file_gap_pct="(\d+)"', gapm)
if mcpgap and mcpgap.group(1) == attr(A["gap"], "file_gap_pct"): ok("(G1) GAP over MCP carries file_gap_pct= (same value)")
else: no("(G1) GAP over MCP has no file_gap_pct= (or another value)")
# G2
for k in ("low", "named"):
    if absent(A[k]): ok(f"(G2) {k.upper()} ({attr(A[k], 'confidence')}): no file_gap_pct=, no clause")
    else: no(f"(G2) {k.upper()}: file_gap_pct= or its clause where it does not ground the level")
if attr(A["named"], "confidence") == "high": ok("(G2) NAMED is high on its own (the present-only arm is not vacuous)")
else: no("(G2) NAMED is not high: the present-only arm on a high answer is vacuous")
# O
offs = list(O.values()) + [gapc_off, gapf_off, gapm_off, p2_off, wh_off, gapj_off]
if all(absent(t) and 'body_form="edit"' not in t for t in offs) and all(t for t in offs): ok("(O) RIPWIRE_ROUTING=0: no file_gap_pct=, no clause, no edit form")
else: no("(O) an OFF answer is empty or carries a routing default")
if PARENT:
    P = {k: run(["--for=" + q], binary=PARENT) for k, q in (("gap", GAP), ("low", LOW), ("named", NAMED), ("edit", EDIT))}
    pairs = [(k, O[k], P[k]) for k in P] + [("gap compact", gapc_off, run(["--for=" + GAP, "--legend=compact"], binary=PARENT)),
             ("gap full", gapf_off, run(["--for=" + GAP, "--legend=full"], binary=PARENT)),
             ("gap mcp", gapm_off, mcp({"task": GAP}, binary=PARENT)), ("edit p2", p2_off, run(["--for=" + EDIT, "--page-bytes=12000:2"], binary=PARENT)),
             ("edit whole", wh_off, run(["--for=" + EDIT, "--page-bytes=0"], binary=PARENT)),
             ("gap json", gapj_off, run(["--for=" + GAP, "--json"], binary=PARENT))]
    for k, a, b in pairs:
        if a and a == b: ok(f"(O) {k}: the OFF answer is the parent's default byte for byte")
        else: no(f"(O) {k}: the OFF answer moved against the parent")
else: ok("(O) no RIPWIRE_PARENT_BIN: parent comparison skipped (the lane runs it)")
# J
jgap = re.search(r'"file_gap_pct":(\d+)', J["gap"])
if jgap and jgap.group(1) == attr(A["gap"], "file_gap_pct"): ok(f"(J) GAP --json: \"file_gap_pct\":{jgap.group(1)}, the XML value")
else: no("(J) GAP --json: no file_gap_pct key, or another value than the XML root")
if all(t and "file_gap_pct" not in t for t in (J["low"], J["named"], gapj_off)): ok("(J) LOW, NAMED, OFF --json: no file_gap_pct key")
else: no("(J) a --json answer carries file_gap_pct where it does not ground the level (or is empty)")
# T
if 'body_form="edit"' in root(A["edit"]) and 'body_form="edit"' not in root(O["edit"]): ok("(T) EDIT: the edit-file form is the default, off under RIPWIRE_ROUTING=0")
else: no("(T) EDIT: the edit-file form is not the default (or not off under the switch)")
# C: the capped defaults (int-071 round 3). GAP keeps its grounded header; its clause rides page 1 or the page names the full-legend
# pointer and the capped --legend=last page carries it. EDIT keeps every body the uncapped edit page serves or points at, on page 1 or
# behind a pointer row with next= (test/lib/honestcut.py).
POINTER = "FULL LEGEND (every definition): this call with the legend=last flag"
gcap, gcap_last = run(["--for=" + GAP], capped=True), run(["--for=" + GAP, "--legend=last"], capped=True)
n = attr(gcap, "file_gap_pct")
head_ok = attr(gcap, "confidence") == "high" and n is not None and n.isdigit() and int(n) >= 20
if head_ok and (gcap.count(COMPACT_DEF) == 1 or (POINTER in gcap and gcap_last.count(COMPACT_DEF) == 1)):
    ok(f"(C) GAP capped: file_gap_pct={n} on a high header; the clause " + ("rides page 1" if COMPACT_DEF in gcap else "is one --legend=last away (the page names the pointer)"))
else: no("(C) GAP capped: no grounded high header, or the clause is neither on page 1 nor one --legend=last away")
ecap = run(["--for=" + EDIT], capped=True)
import tempfile
with tempfile.TemporaryDirectory() as td:
    for name, text in (("cap", ecap), ("ref", A["edit"])):
        with open(os.path.join(td, name), "w") as fh: fh.write(text)
    hc = subprocess.run([sys.executable, "-I", os.path.join("test", "lib", "honestcut.py"), os.path.join(td, "cap"), "--from", os.path.join(td, "ref")],
                        capture_output=True, text=True)
why = hc.stdout.strip().replace("\n", "; ")
if hc.returncode == 0: ok("(C) EDIT capped: " + why)
else: no("(C) EDIT capped: " + (why or hc.stderr.strip()[:300]))
# D
for k, t in (("gap", A["gap"]), ("edit", A["edit"]), ("gap compact", gapc), ("gap full", gapf)):
    if subprocess.run(["xmllint", "--noout", "-"], input=t.encode(), capture_output=True).returncode == 0: ok(f"(D) {k}: well formed")
    else: no(f"(D) {k}: xmllint rejects it")
if run(["--for=" + GAP]) == A["gap"]: ok("(D) two ON runs byte-identical")
else: no("(D) two ON runs differ")
# M
if not grounded(O["gap"], compact=True) and not grounded(gapf_off): ok("(M) mutation: G1's detector fails on the OFF GAP page")
else: no("(M) G1's detector passed the OFF GAP page")
if not absent(A["gap"]): ok("(M) mutation: G2's detector fails on the ON GAP page")
else: no("(M) G2's detector passed the ON GAP page")
print("routingcheck: " + ("PASS" if fail == 0 else "FAIL"))
sys.exit(fail)
PY
