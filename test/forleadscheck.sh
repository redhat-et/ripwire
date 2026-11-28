#!/usr/bin/env bash
# forleadscheck.sh — PAGE1-LEADS (src/forleads.h; XF-COMPLETE #1): on a --for answer that paging CUTS, the <syms> lead rows ride at
# the front, right after <act>, instead of last before </ctx> where the cut leaves them on page 2.
#
# The contract is a PURE MOVE of the whole document: the block and the block-local legend it owns change position, nothing else.
# Page 1 is NOT byte-neutral (rows are atomic), so this gate checks the INVARIANTS a move must keep, not a byte count:
# ARMS
#   (L0)  not vacuous: the twin's page 1 carries NO <y> row while the whole answer carries some — else every arm below is empty
#   (L1)  <syms> leads: on page 1 the <syms> block, with its own legend comment, sits immediately after the <act> element
#   (L1n) (L1) CAN fail: the RIPWIRE_NO_LEADS=1 twin must NOT satisfy (L1) — a negative control, so (L1) is not vacuous
#   (L2)  no row is copied: no <y> p= value appears on BOTH page 1 and page 2
#   (L3)  nothing gained or lost: the whole answer's set of <y> p= values is identical with the lift on and off
#   (L4)  THE WINDOW PROPERTY: --page-bytes=0 leads with <syms> too, so a page stays a window onto ONE document. A lift that
#         fired only on answers paging would cut made the document depend on the page decision and broke forpagescheck
#         (P2)/(P11) — 71 PASS / 4 FAIL. (L4b): with the lift off, <syms> is last in BOTH the paged and the whole answer.
#   (L5)  the legend travels: every attribute name the lifted <y> rows print is defined in a comment at or before <syms> on page 1
#   (L6)  well formed (xmllint) and deterministic (two runs byte-identical)
set -u
# ROWLINES serves <sigs>/<tail> rows as text lines in one CDATA; this gate reads rows as elements, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "forleadscheck: python3 required"; exit 2; }
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
# CR_LENS class A/AG (#760, #703): store the mktemp result and abort BEFORE arming the trap — an empty TMPDIR makes a bare
# mktemp -d resolve somewhere unintended, and `rm -rf` on an empty WORK would be the gate's own worst bug.
WORK="$( mktemp -d )" || { echo "forleadscheck: mktemp -d failed"; exit 2; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "forleadscheck: mktemp -d gave no usable directory"; exit 2; }
trap 'rm -rf "$WORK"' EXIT
echo "forleadscheck: BIN=$BIN"
cd "$ROOT" || exit 2
unset RIPWIRE_NO_LEADS
TASK="how are references resolved into a call graph"
PB=12000
rw(){ "$BIN" . --no-cache --for="$TASK" "$@" 2>/dev/null; }
rw --page-bytes=$PB:1 >"$WORK/on1.xml"; rw --page-bytes=$PB:2 >"$WORK/on2.xml"; rw --page-bytes=0 >"$WORK/onW.xml"
RIPWIRE_NO_LEADS=1 "$BIN" . --no-cache --for="$TASK" --page-bytes=$PB:1 >"$WORK/off1.xml" 2>/dev/null
RIPWIRE_NO_LEADS=1 "$BIN" . --no-cache --for="$TASK" --page-bytes=$PB:2 >"$WORK/off2.xml" 2>/dev/null
RIPWIRE_NO_LEADS=1 "$BIN" . --no-cache --for="$TASK" --page-bytes=0      >"$WORK/offW.xml" 2>/dev/null
for f in on1 on2 onW off1 off2 offW; do
    [ -s "$WORK/$f.xml" ] || { echo "forleadscheck: $f.xml is empty -- the binary wrote no answer"; exit 2; }
done

python3 - "$WORK" <<'PY' || fail=1
import re, sys, pathlib
W = pathlib.Path(sys.argv[1])
rd = lambda n: W.joinpath(n + ".xml").read_text()
on1, on2, onW = rd("on1"), rd("on2"), rd("onW")
off1, off2, offW = rd("off1"), rd("off2"), rd("offW")
ys = lambda s: re.findall(r'<y p="([^"]+)"', s)
bad = 0
def ok(m): print(f"  PASS  {m}")
def no(m):
    global bad; bad = 1; print(f"  FAIL  {m}")

# (L0) not vacuous
if ys(off1):
    no(f"(L0) the twin's page 1 already carries {len(ys(off1))} <y> row(s) -- every arm below is vacuous")
elif not (ys(off1) + ys(off2)):
    no("(L0) the twin's answer carries NO <y> row at all -- this task no longer produces <syms>, so the gate proves nothing")
else:
    ok(f"(L0) not vacuous: the twin's page 1 has no <y> row, its answer has {len(ys(off1)+ys(off2))}")

# (L1) / (L1n) <syms> leads, right after <act>
def leads(doc):
    a = re.search(r"<act\b[^>]*/>", doc)
    y = doc.find("<syms")
    if a is None or y < 0:
        return None, f"act={'yes' if a else 'NO'} syms={'yes' if y >= 0 else 'NO'}"
    between = doc[a.end():y]
    # only the block-local legend comment may sit between <act/> and <syms>
    only_comments = re.fullmatch(r"(?:<!--.*?-->)*", between, re.S) is not None
    return only_comments, f"gap={len(between)}B comments_only={only_comments}"
v, why = leads(on1)
if v is True: ok(f"(L1) <syms> leads page 1, right after <act> ({why})")
else:         no(f"(L1) <syms> does NOT lead page 1 ({why})")
v2, why2 = leads(off1)
if v2 is True: no(f"(L1n) NEGATIVE CONTROL FAILED: the RIPWIRE_NO_LEADS=1 twin also satisfies (L1) ({why2}) -- (L1) is vacuous")
else:          ok(f"(L1n) the twin does not satisfy (L1) ({why2}) -- so (L1) can fail")

# (L2) no row copied across pages
dup = sorted(set(ys(on1)) & set(ys(on2)))
if dup: no(f"(L2) {len(dup)} <y> row(s) appear on BOTH pages: {dup[:3]}")
else:   ok("(L2) no <y> row appears on both pages")

# (L3) nothing gained or lost
a, b = sorted(set(ys(on1) + ys(on2))), sorted(set(ys(off1) + ys(off2)))
if a != b:
    no(f"(L3) the whole answer's <y> set changed: on={len(a)} off={len(b)} only_on={sorted(set(a)-set(b))[:3]} only_off={sorted(set(b)-set(a))[:3]}")
else:
    ok(f"(L3) the whole answer's <y> set is unchanged ({len(a)} rows), and {len(ys(on1))} of them now sit on page 1")

# (L4) the window property: the WHOLE answer leads too, so the pages are windows onto one document
wv, wwhy = leads(onW)
if wv is True: ok(f"(L4) --page-bytes=0 leads with <syms> as well ({wwhy}) -- the pages window one document")
else:          no(f"(L4) --page-bytes=0 does NOT lead with <syms> ({wwhy}) -- a page would window a different document than the whole answer")
# (L4b) the switch restores the pre-feature place in both shapes
o1, _ = leads(off1); oW, _ = leads(offW)
if o1 is True or oW is True:
    no(f"(L4b) with the lift off, <syms> still leads (paged={o1} whole={oW}) -- the kill switch does not restore the pre-feature order")
elif "<syms" not in offW:
    no("(L4b) the twin's whole answer has no <syms> at all -- the arm cannot distinguish the switch from a missing block")
else:
    ok("(L4b) with the lift off, <syms> is back in its pre-feature place in both the paged and the whole answer")

# (L5) the legend travels with the rows
attrs = set()
for row in re.findall(r"<y\b([^>]*)>", on1):
    attrs |= set(re.findall(r"\b([a-z_][a-z_0-9]*)=\"", row))
head = on1[: on1.find("<syms") + 1] if "<syms" in on1 else on1
defined = {a for a in attrs if re.search(r"<!--[^>]*\b" + re.escape(a) + r"=", head, re.S)}
missing = sorted(attrs - defined)
if "<syms" not in on1:
    no("(L5) no <syms> on page 1, so the legend arm cannot run")
elif missing:
    no(f"(L5) {len(missing)} lifted <y> attribute(s) have no definition at or before <syms> on page 1: {missing}")
else:
    ok(f"(L5) every lifted <y> attribute ({len(attrs)}) is defined at or before <syms> on page 1")
sys.exit(bad)
PY

# (L6) well formed + deterministic
if command -v xmllint >/dev/null 2>&1; then
    # the PASS line must depend on the loop's result: an unconditional ok after a loop that can fail is a vacuous arm
    # (quality-delta defect-shape=vacuous-assert caught exactly this on the first draft of this gate)
    wf=0
    for f in on1 on2 onW; do
        xmllint --noout "$WORK/$f.xml" 2>/dev/null || { wf=1; no "(L6) $f.xml is not well-formed XML"; }
    done
    [ "$wf" -eq 0 ] && ok "(L6) pages 1, 2 and the whole answer are well-formed XML"
else
    echo "  SKIP  (L6) xmllint not installed -- well-formedness unchecked"
fi
rw --page-bytes=$PB:1 >"$WORK/again.xml"
if cmp -s "$WORK/on1.xml" "$WORK/again.xml"; then ok "(L6) two runs of page 1 are byte-identical"; else no "(L6) page 1 is not deterministic"; fi

if [ "$fail" -eq 0 ]; then echo "ALL CHECKS PASSED"; else echo "SOME CHECKS FAILED"; fi
exit "$fail"
