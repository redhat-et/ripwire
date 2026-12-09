#!/usr/bin/env bash
# LEGEND-LAST ON EVERY VERB (r1204 lane legend-last-all-verbs, finding D1 O1). `--legend=last` is a registered posture
# (cli.h kLegendPostures) that --help offers "for every XML verb", but until this gate only --for honoured it: on --pack-task,
# --callers, --impact, --uses, --expand, --grep, --edit-check, --quality-delta and --affected the answer was BYTE-IDENTICAL to
# the default (m5-work/r1204/expts/D1_HEADCUT_1204.md item 4). A flag that is accepted and silently does nothing is the
# honesty failure CLAUDE.md non-negotiable 3 forbids. The fix moves the verb's legend comment (`<!-- ripwire VERB schema=... -->`)
# AFTER the rows, keeping its parent: a legend in the prolog goes to the epilog (after the root's close tag), a legend that
# opens the root goes just before the root's close tag. Nothing else moves, so the answer is a permutation of the default.
#
# Arms, per verb:
#   (L1) the DEFAULT keeps the legend-first order -- the legend precedes the first row (the default answer is untouched)
#   (L2) --legend=last puts the first row BEFORE the legend
#   (L3) PLACEMENT ONLY: --legend=last minus its legend == the default minus its legend, byte for byte, and the legend text is
#        the same bytes -- so the multiset of elements and lines is unchanged and the legend count is still one (G4)
#   (L4) both answers parse as XML (a comment after the root is legal Misc)
# Once:
#   (L3n) the negative control -- a dropped row must make L3 fail, or L3 asserts nothing
#   (LF)  --for keeps its own answer-first page: its first row precedes its legend under --legend=last
#   (LM)  the MCP twin: legend:"last" is REFUSED (closed set compact|full|ref), never accepted and ignored
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # the throwaway fixture repos must not answer from an inherited GIT_DIR / agent home
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
if [ ! -x "$BIN" ]; then echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; fi
command -v python3 >/dev/null 2>&1 || { echo "legendlastcheck: python3 required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "legendlastcheck: BIN=$BIN"
cd "$ROOT" || exit 2
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

SYM="validateLegendModifier"
run(){  # run NAME ARGS... -> $WORK/NAME.default.xml and $WORK/NAME.last.xml
    local n="$1"; shift
    "$BIN" . "$@" >"$WORK/$n.default.xml" 2>/dev/null
    "$BIN" . "$@" --legend=last >"$WORK/$n.last.xml" 2>"$WORK/$n.last.err"
}
run callers   --callers="$SYM"
run impact    --impact="$SYM"
run uses      --uses="$SYM"
run expand    --expand="$SYM"
run grep      --grep=legendAnswerFirst
run editcheck --edit-check="$SYM"
run packtask  --pack-task="legend posture"
run for       --for="legend posture"

# --quality-delta and --affected need rows the clean tree above cannot give them (no regression; no test reaching src/cli.h):
# a two-file python fixture, committed, then one function made worse. Outside the worktree, so the gate never dirties it.
FX="$WORK/fx"; mkdir -p "$FX"
cat >"$FX/lib.py" <<'PYEOF'
def grade(x):
    return x + 1
PYEOF
cat >"$FX/test_lib.py" <<'PYEOF'
from lib import grade

def test_grade():
    assert grade(1) == 2
PYEOF
git -C "$FX" init -q && git -C "$FX" -c user.name=gate -c user.email=gate@example.invalid add -A \
  && git -C "$FX" -c user.name=gate -c user.email=gate@example.invalid commit -qm base
# (L5) the ROWLESS answer: a clean tree's --quality-delta is a self-closed root (plus, on a real history, an epilog data comment) --
# --legend=last must still answer, legend after the root, never refuse
"$BIN" "$FX" --quality-delta >"$WORK/qd0.default.xml" 2>/dev/null
"$BIN" "$FX" --quality-delta --legend=last >"$WORK/qd0.last.xml" 2>"$WORK/qd0.last.err"; qd0rc=$?; echo "$qd0rc" >"$WORK/qd0.rc"
if [ "$qd0rc" = 0 ]; then ok "(L5) rowless --quality-delta --legend=last exits 0"; else no "(L5) rowless --quality-delta --legend=last exited $qd0rc, want 0"; fi
python3 - "$FX/lib.py" <<'PYEOF'
import sys
body = "def grade(x):\n" + "".join(f"    if x == {i}:\n        if x > {i - 1}:\n            return {i}\n" for i in range(14)) + "    return x + 1\n"
open(sys.argv[1], "w").write(body)   # complexity 0 -> 42: one gating <r kind="complexity"> row
PYEOF
runfx(){  # runfx NAME ARGS... on the fixture
    local n="$1"; shift
    "$BIN" "$FX" "$@" >"$WORK/$n.default.xml" 2>/dev/null
    "$BIN" "$FX" "$@" --legend=last >"$WORK/$n.last.xml" 2>"$WORK/$n.last.err"
}
runfx qd       --quality-delta
runfx affected --affected=lib.py

# MCP twin: one initialize + one tools/call with legend:"last" on a verb that declares legend
printf '%s\n%s\n' \
  '{"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2024-11-05","capabilities":{},"clientInfo":{"name":"gate","version":"0"}}}' \
  "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"find_referencing_symbols\",\"arguments\":{\"symbol\":\"$SYM\",\"legend\":\"last\"}}}" \
  | "$BIN" . --mcp >"$WORK/mcp.out" 2>/dev/null

python3 - "$WORK" <<'PY' || fail=1
import os, re, sys
import xml.etree.ElementTree as ET
W = sys.argv[1]
fail = 0
def say(ok, msg):
    global fail
    print(("  PASS  " if ok else "  FAIL  ") + msg)
    if not ok:
        fail = 1

def rd(n):
    with open(os.path.join(W, n), encoding="utf-8", errors="replace") as fh:
        return fh.read()

LEG = re.compile(r"<!-- ripwire [a-z-]+ schema=[^\s:]+:.*?-->", re.S)

def root_open_end(doc):
    i = 0
    while i < len(doc):
        if doc[i] in " \n\r\t":
            i += 1
        elif doc.startswith("<!--", i):
            i = doc.index("-->", i) + 3
        elif doc.startswith("<?", i):
            i = doc.index("?>", i) + 2
        else:
            return doc.index(">", i) + 1
    return -1

def first_row(doc):
    """offset of the answer's first row: the first element start tag (or CDATA row block) inside the root, comments skipped --
    a legend comment quotes row shapes (`<sigs><d n=`), which are not rows"""
    i = root_open_end(doc)
    while i >= 0:
        i = doc.find("<", i)
        if i < 0:
            return -1
        if doc.startswith("<!--", i):
            i = doc.index("-->", i) + 3
        elif doc.startswith("<![CDATA[", i) or ( i + 1 < len(doc) and ( doc[i + 1].isalpha() or doc[i + 1] == "_" ) ):
            return i
        else:
            i += 1
    return -1

def strip(doc, leg):
    return doc.replace(leg, "", 1)

VERBS = ["callers", "impact", "uses", "expand", "grep", "editcheck", "qd", "affected", "packtask"]
for v in VERBS:
    d, l = rd(v + ".default.xml"), rd(v + ".last.xml")
    md, ml = LEG.search(d), LEG.search(l)
    if not d or not md:
        say(False, f"({v}) PREMISE: the default answer carries a legend comment ({len(d)} B)")
        continue
    fr = first_row(d)
    say(fr > 0, f"({v}) PREMISE: the default answer carries a row (first row at {fr}), or L2 arbitrates nothing")
    say(fr > 0 and md.start() < fr, f"({v} L1) default: legend at {md.start()} precedes the first row at {fr}")
    if not ml:
        say(False, f"({v} L2) --legend=last answer carries its legend ({len(l)} B; stderr: {rd(v + '.last.err').strip()[:160]})")
        continue
    frl = first_row(l)
    say(0 < frl < ml.start(), f"({v} L2) --legend=last: first row at {frl} precedes the legend at {ml.start()} (default {fr})")
    say(strip(l, ml.group(0)) == strip(d, md.group(0)) and ml.group(0) == md.group(0),
        f"({v} L3) --legend=last differs from the default by legend placement only ({len(l)} B vs {len(d)} B)")
    try:
        ET.fromstring(d); ET.fromstring(l); ok = True
    except ET.ParseError as e:
        ok = False
    say(ok, f"({v} L4) both answers parse as XML")

d0, l0, rc0 = rd("qd0.default.xml"), rd("qd0.last.xml"), rd("qd0.rc").strip()
m0d, m0l = LEG.search(d0), LEG.search(l0)
say(rc0 == "0" and m0d is not None and m0l is not None and m0l.start() > root_open_end(l0) - 1 and strip(l0, m0l.group(0)) == strip(d0, m0d.group(0)),
    f"(L5) rowless --quality-delta: --legend=last answers (rc={rc0}), legend after the root, placement only ({len(l0)} B; stderr: {rd('qd0.last.err').strip()[:120]})")

# (L3n) negative control on the first verb that has a row to drop
d, l = rd("callers.default.xml"), rd("callers.last.xml")
md, ml = LEG.search(d), LEG.search(l)
if md and ml:
    m = re.compile(r"<s [^>]*/>").search(l)
    dropped = l.replace(m.group(0), "", 1) if m else l
    say(m is not None and strip(dropped, ml.group(0)) != strip(d, md.group(0)), "(L3n) a dropped <s> row makes the placement-only comparison fail")
else:
    say(False, "(L3n) needs both callers answers with a legend")

f = rd("for.last.xml")
mf = re.compile(r"<!-- ripwire for |<!-- ripwire ").search(f)
frf = first_row(f)
say(mf is not None and 0 < frf < mf.start(), f"(LF) --for --legend=last: first row at {frf} precedes the legend at {mf.start() if mf else -1}")

mcp = rd("mcp.out")
refused = '"id":2' in mcp and ("legend" in mcp) and ('"error"' in mcp or '"isError":true' in mcp)
say(refused, "(LM) MCP legend:\"last\" is refused, not accepted and ignored")
print("FAILURES" if fail else "ALL PASS")
sys.exit(fail)
PY
if [ "$fail" = 0 ]; then echo "legendlastcheck: ALL PASS"; else echo "legendlastcheck: SOME CHECKS FAILED"; fi
exit "$fail"
