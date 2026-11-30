#!/usr/bin/env bash
# forleadscheck.sh — PAGE1-LEADS (src/forleads.h): page 1 names the cause-K leads in a <lead> digest right after
# <act>, as <t p= sym=/> pointer rows, while <syms> keeps the full block later in the answer.
#
# WHY A DIGEST AND NOT A MOVE. #852 lifted the block instead. That is ruled out: the charge model is MIXED-RATE
# PER SECTION, so relocating a block changes what it is charged at even at identical byte count (estchargecheck
# #11), and gating the lift on the page decision breaks forpagescheck (P2)/(P11) because a page must be a window
# onto ONE document. This adds and pays.
# ARMS
#   (L0)  not vacuous: the twin's page 1 names NONE of the <syms> rows, so there is something to gain
#   (L1)  the digest leads: on page 1 the <lead> block, with its own glued clause, sits immediately after <act>
#   (L1n) (L1) CAN fail: the RIPWIRE_NO_LEADS=1 twin does not satisfy it
#   (L2)  every digest row names a row <syms> carries — it is a POINTER, never a new claim
#   (L3)  <syms> is untouched: byte-identical to the twin's, rules, caps and by= intact
#   (L4)  NO NEW LEGEND: every attribute the digest's rows print is already defined on page 1 by the twin's own
#         legend. This is the whole reason it fits — a new attribute costs 19 verb-dialect registrations
#   (L5)  the cap holds: at most kLeadDigestRows rows, the measured bound foranswerfirst.h's guard imposes
#   (L6)  the kill switch restores the pre-feature answer byte for byte
#   (L7)  well formed and deterministic
set -u
export RIPWIRE_NO_ROWLINES=1   # read rows as elements; the line form is pinned by rowlinescheck
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "forleadscheck: python3 required"; exit 2; }
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
# CR_LENS A/AG (#760, #703): store the mktemp result and abort BEFORE arming the trap.
WORK="$( mktemp -d )" || { echo "forleadscheck: mktemp -d failed"; exit 2; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "forleadscheck: mktemp -d gave no usable directory"; exit 2; }
trap 'rm -rf "$WORK"' EXIT
echo "forleadscheck: BIN=$BIN"
cd "$ROOT" || exit 2
unset RIPWIRE_NO_LEADS
TASK="how are references resolved into a call graph"
"$BIN" . --no-cache --for="$TASK" --page-bytes=12000:1 >"$WORK/on1.xml" 2>/dev/null
"$BIN" . --no-cache --for="$TASK" --page-bytes=0        >"$WORK/onW.xml" 2>/dev/null
RIPWIRE_NO_LEADS=1 "$BIN" . --no-cache --for="$TASK" --page-bytes=12000:1 >"$WORK/off1.xml" 2>/dev/null
RIPWIRE_NO_LEADS=1 "$BIN" . --no-cache --for="$TASK" --page-bytes=0        >"$WORK/offW.xml" 2>/dev/null
for f in on1 onW off1 offW; do [ -s "$WORK/$f.xml" ] || { echo "forleadscheck: $f.xml is empty"; exit 2; }; done
CAP="$( grep -oE 'kLeadDigestRows = [0-9]+' src/forleads.h | grep -oE '[0-9]+' | head -1 )"
[ -n "$CAP" ] || { echo "forleadscheck: could not read kLeadDigestRows from src/forleads.h"; exit 2; }

python3 - "$WORK" "$CAP" <<'PY' || fail=1
import re, sys, pathlib
W, cap = pathlib.Path(sys.argv[1]), int(sys.argv[2])
rd = lambda n: W.joinpath(n + ".xml").read_text()
on1, onW, off1, offW = rd("on1"), rd("onW"), rd("off1"), rd("offW")
bad = 0
def ok(m): print(f"  PASS  {m}")
def no(m):
    global bad; bad = 1; print(f"  FAIL  {m}")

symrows = re.findall(r'<y p="([^"]+)" n="([^"]+)"', offW)
lead = re.search(r"<lead>(.*?)</lead>", on1, re.S)
digest = re.findall(r'<t p="([^"]+)" sym="([^"]+)"/>', lead.group(1)) if lead else []

# (L0) not vacuous
named = [ (p, n) for p, n in symrows if n in off1 ]
if not symrows:   no("(L0) the twin's whole answer has no <syms> row at all — nothing to lead with, so every arm is vacuous")
elif named:       no(f"(L0) the twin's page 1 already names {len(named)} of the {len(symrows)} <syms> rows — there is nothing to gain")
else:             ok(f"(L0) not vacuous: the twin names none of its {len(symrows)} <syms> rows on page 1")

# (L1) / (L1n)
def leads(doc):
    a = re.search(r"<act\b[^>]*/>", doc)
    l = doc.find("<lead>")
    if a is None or l < 0: return None, f"act={'yes' if a else 'NO'} lead={'yes' if l >= 0 else 'NO'}"
    between = doc[a.end():l]
    return re.fullmatch(r"(?:<!--.*?-->)*", between, re.S) is not None, f"gap={len(between)}B"
v, why = leads(on1)
if v is True: ok(f"(L1) the <lead> digest leads page 1, right after <act> ({why})")
else:         no(f"(L1) the digest does not lead page 1 ({why})")
v2, why2 = leads(off1)
if v2 is True: no(f"(L1n) NEGATIVE CONTROL FAILED: the RIPWIRE_NO_LEADS=1 twin also satisfies (L1) ({why2})")
else:          ok(f"(L1n) the twin does not satisfy (L1) ({why2}) — so (L1) can fail")

# (L2) a pointer, never a new claim
names = {n for _, n in symrows}
invented = [n for _, n in digest if n not in names]
if not digest:     no("(L2) the digest carries no rows")
elif invented:     no(f"(L2) the digest names {len(invented)} symbol(s) <syms> does not carry: {invented[:3]} — it must point, not claim")
else:              ok(f"(L2) all {len(digest)} digest row(s) name rows <syms> carries")

# (L3) <syms> untouched
a = re.search(r"<syms\b.*?</syms>", onW, re.S); b = re.search(r"<syms\b.*?</syms>", offW, re.S)
if not a or not b:            no("(L3) no <syms> block on one of the whole answers")
elif a.group(0) != b.group(0): no("(L3) <syms> is NOT byte-identical to the twin's — the digest must leave the block alone")
else:                          ok(f"(L3) <syms> is byte-identical to the twin's ({len(a.group(0))} B)")

# (L4) no new legend: every attribute the digest prints is already defined by the TWIN's legend
attrs = {m for row in re.findall(r"<t\b[^>]*/>", lead.group(1)) for m in re.findall(r'\b([a-z_]+)="', row)} if lead else set()
twinleg = "".join(re.findall(r"<!--.*?-->", off1, re.S))
missing = sorted(a for a in attrs if not re.search(r"\b" + re.escape(a) + r"=", twinleg))
if not attrs:    no("(L4) the digest prints no attributes — cannot check")
elif missing:    no(f"(L4) the digest prints attribute(s) the twin's legend does not define: {missing} — that costs new registrations")
else:            ok(f"(L4) every digest attribute ({sorted(attrs)}) is already defined by the twin's own legend")

# (L5) the cap
if len(digest) > cap: no(f"(L5) the digest carries {len(digest)} rows, over kLeadDigestRows={cap}")
else:                 ok(f"(L5) the digest carries {len(digest)} row(s), within kLeadDigestRows={cap}")
sys.exit(bad)
PY

# (L6) the kill switch restores the pre-feature answer
# Same rule as (L7): the re-run's own result is read before comparing, or a crashed run compares against nothing.
if ! RIPWIRE_NO_LEADS=1 "$BIN" . --no-cache --for="$TASK" --page-bytes=0 >"$WORK/again.xml" 2>/dev/null || [ ! -s "$WORK/again.xml" ]; then
    no "(L6) the RIPWIRE_NO_LEADS=1 re-run wrote nothing or exited non-zero — the switch is untested, not proven"
elif cmp -s "$WORK/offW.xml" "$WORK/again.xml"; then
    ok "(L6) RIPWIRE_NO_LEADS=1 is byte-identical across runs (the pre-feature answer)"
else
    no "(L6) the kill switch is not deterministic"
fi
# A prohibition arm is vacuous on its own: "offW has no <lead>" also passes on an empty file, a missing file, or
# a build where the feature never emitted one at all. So it is stated WITH its positive twin — the ON answer must
# HAVE the block — and both halves are required. (quality-delta flagged the bare half as defect="vacuous-assert".)
if ! grep -q '<lead>' "$WORK/onW.xml"; then
    no "(L6) premise: the digest-ON answer has no <lead> block, so 'the switch removes it' proves nothing"
elif grep -q '<lead>' "$WORK/offW.xml"; then
    no "(L6) the kill switch still emits a <lead> block"
else
    ok "(L6) the ON answer has a <lead> block and the RIPWIRE_NO_LEADS=1 twin has none"
fi

# (L7) well formed + deterministic
if command -v xmllint >/dev/null 2>&1; then
    wf=0
    for f in on1 onW; do xmllint --noout "$WORK/$f.xml" 2>/dev/null || { wf=1; no "(L7) $f.xml is not well-formed XML"; }; done
    [ "$wf" -eq 0 ] && ok "(L7) page 1 and the whole answer are well-formed XML"
else
    echo "  SKIP  (L7) xmllint not installed"
fi
# The second run's own result is read before comparing: a crashed run would write nothing, and a comparison
# against nothing is not a determinism test (quality-delta flagged exactly this as defect="vacuous-assert").
if ! "$BIN" . --no-cache --for="$TASK" --page-bytes=12000:1 >"$WORK/twice.xml" 2>/dev/null || [ ! -s "$WORK/twice.xml" ]; then
    no "(L7) the second run of page 1 wrote nothing or exited non-zero — determinism is untested, not proven"
elif cmp -s "$WORK/on1.xml" "$WORK/twice.xml"; then
    ok "(L7) two runs of page 1 are byte-identical"
else
    no "(L7) page 1 is not deterministic"
fi

if [ "$fail" -eq 0 ]; then echo "ALL CHECKS PASSED"; else echo "SOME CHECKS FAILED"; fi
exit "$fail"
