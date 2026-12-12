#!/usr/bin/env bash
# ITEM R — `--for` serves its answer FIRST: the legend goes last, and a RESOLVED routed section goes ahead
# of <sigs>. A PERMUTATION, and this gate's whole job is to prove it is one.
#
# WHY THIS IS THE ONE LEVER LEFT. Four pre-registered attempts to make a --for answer shorter by CUTTING
# failed their own zero-gold-loss rules: a fixed tail cap (item K), a specific height of 64 (K1), collapsing
# the tail when a routed element is PRESENT (item C, lost on 19 cells), and collapsing it when a routed verb
# RESOLVES (item C', lost on 3 of the 27 it fires on). Unconditional tail removal costs 92 anchors across 63
# of 275 cells. A permutation removes nothing, so it cannot lose an anchor and cannot fail that bar.
#
# WHAT IT BUYS, measured as offline permutations of all 216 recorded --for cells before any code was written:
# gold items found at a 2 KB budget 0.4 % -> 54.8 %, at 4 KB 19.3 % -> 70.6 %, at 8 KB 69.5 % -> 84.1 %;
# median bytes-to-complete 10,279 -> 5,541; ZERO of 212 cells worse; 27 of 27 repos improved. On the 13 cells
# carrying <path reachable="1"> or <met_bridge>, bytes-to-complete falls from 37,125 B (92.9 % depth) to
# 3,377 B (8.0 %).
#
# WHY THE LEGEND MAY MOVE AT ALL. G4 constrains the legend's COUNT -- "the legend is emitted once per answer
# on the CLI" -- not its position, and its next clause already describes an answer that "ends with" its
# legend material. The legend STAYS IN THE ANSWER, so the ~80 gates asserting "defined in this answer" still
# pass; this is the ref posture's move without the ref posture's drop, which src/legenddict.h already
# documents as "rows first ... legend comment ... moved after the rows".
#
# RESOLVED IS NARROW, AND THAT IS NOT AN ACCIDENT. Three separate bands this round mistook element PRESENCE
# for resolution. <lego> and <compose> ship as `shown="0" capped="1"` STUBS when nothing resolved, and
# <graph_verb> is often an unresolved `reachable="0"` cascade -- moving any graph_verb has a worst case of
# +17,479 B, of which one cell's answering path was 1,348 B. So: <reexports> with BOTH a <def> row and at
# least one <rx> row, or <graph_verb> whose resolved element is <path reachable="1"> or <met_bridge> -- and
# only the resolved element moves.
#
# Arms:
#   (R1)  PERMUTATION: the multiset of top-level blocks is identical to the legacy order's, byte for byte
#   (R1n) the negative control -- a DROPPED row must make R1 fail, or R1 asserts nothing
#   (R2)  the legend is LAST, and still present (count unchanged: G4 is about count)
#   (R3)  a RESOLVED routed section precedes <sigs>; an UNRESOLVED one does not move
#   (R4)  byte-for-byte identical totals: a permutation changes no byte count
#   (R5)  determinism -- two runs byte-identical, and the order depends on argv alone
#   (R6)  the default order is reproducible
#   (R9)  --legend=first is the legend-first order: the legend precedes the rows
#   (R9d) AF1 (owner decision 2026-11-18): the DEFAULT is answer-first -- its rows precede its legend
#   (G3)  R1: a BODY-bearing section (<fold kind="bodies">, a non-key <bodies>) precedes <tail>
#   (G4p) PREMISE: the probe's promoted body plus 24 tail rows fit the stop; red says "re-pin the probe", and (G4)/(G5b) wait on it
#   (G4)  with it there, the guard still holds -- tail row 24 ends inside the page stop
#   (G4b) ruling 120: with a body promoted, tail row 12 (kGuardTailRowsBody) ends inside the stop; (G5c) page 1 carries >= 12 tail rows
#   (G5)  the DELIVERED page 1 carries a body AND still carries its first 24 tail rows
#   (G3n) the non-vacuity control: the fixture must offer a post-tail body section to promote
#   (G6)  R1b: AF2's RES section <lit> is still promoted and still DELIVERED on page 1, legend and all
#   (G7)  R1b: no RES section was displaced by a promotion -- the crowding-out prohibition (RED on R1's widening)
#   (G6n) the non-vacuity control: the probe must offer BOTH classes after </tail>, or G6/G7 arbitrate nothing
#   (G8n) TL2: the POPULATION -- the fixture's tail must FIT the stop, carry > 24 rows and offer a body section after </tail>
#   (G8)  TL2: a body section is emitted ahead of <tail> ALTHOUGH the whole tail fits page 1 (RED on the pre-TL2 binary)
#   (G9)  TL2: the delivered page 1 keeps a body AND its first 24 tail rows, with row 24 inside the stop
#   (G10) TL3: no section AT ALL the legacy page 1 DELIVERS is deferred by that promotion -- the page-1 floor (ruling 115's
#         conjunct (iv) in code), with the kPromotable subset reported beside it so a RES displacement is never merely implied
#   (G10n) the vacuity disclosure: the fixture's own population for G10, in both directions, including whether it offers a
#         post-tail RES section at all -- where it does not, the RES half is recorded UNTESTED rather than passed
#   (CP1) P-CALLERS-PROMOTE: a subject --callers <graph_verb> with defs="1" and count <= kCallersPromoteMaxCount precedes <tail>
#   (CP2) ...and one over the cap stays behind </tail>; (CP0/CPn/CP2n) the cap is read from the source and both probes offer the shape
#   (G11) TL3: the two guarantees are the ruling's -- kGuardTailRows 24 (AF2, frozen) and kGuardTailRowsBody 12 (ruling 120).
#         A VALUE PIN, read out of src/foranswerfirst.h: either default moving reddens this arm and forces a decision, which
#         is the opposite of a gate that follows its own constant wherever it goes
set -u
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
# SIGX (src/forsigx.h, TL1 M1) runs AFTER this permutation and is lossless but not a permutation (it adds the <x r=R> envelopes and
# the <sigx> block). This gate pins the PERMUTATION alone, so SIGX is off here; test/forsigxcheck.sh pins SIGX, and its (S1) rebuilds
# this gate's answer-first document from the default one byte for byte.
export RIPWIRE_NO_SIGX=1
# TL1 M2 (src/fortailorder.h) reorders the tail AND adds the legend clause that states the order, so it is no longer a permutation of
# --legend=first either: the permutation arms run with it off, and the (SD) arms below switch it back on.
export RIPWIRE_NO_TAIL_SAMEDIR=1
# KB1 (src/forkeybody.h) likewise runs after the permutation and ADDS the key-body group, so it is off here too; test/forkeybodycheck.sh
# (K3n) proves the default answer minus that group is this gate's document byte for byte (est_tokens= aside).
export RIPWIRE_NO_KEY_BODY=1
# EXPLORE-CAP-BUILD (src/forpagebudgetswitch.h kExploratoryCapBytes): an exploratory page 1 over its cap degrades (legend and bodies to
# pointers, then rows cut, in the cut order) and so no longer carries the uncapped page 1 these arms pin (R9d, G5, G9, G10, CP1).
# This gate pins the answer-first layout of the uncapped page, so the exploratory cap is off here; test/classbudgetcheck.sh (K, N, Q)
# pins the capped page and its MOVED, NEVER LOST guarantee.
export RIPWIRE_EXPLORATORY_CAP=0
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
if [ ! -x "$BIN" ]; then echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; fi
command -v python3 >/dev/null 2>&1 || { echo "foranswerfirstcheck: python3 required"; exit 2; }
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$1"; fail=1; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "foranswerfirstcheck: BIN=$BIN"

# The opt-out knob is GATE ENVIRONMENT ONLY, never a binary knob -- the same posture test/legendtarget.sh's
# RIPWIRE_LEGEND_PINS=strict uses. Without a legacy baseline R1 has nothing to compare against, and a
# permutation gate with no baseline is a gate that cannot fail.
# AF1 (owner decision 2026-11-18): answer-first IS the default now, and the default answer is PAGED (src/forpages.h,
# test/forpagescheck.sh). This gate compares WHOLE answers, so the answer-first side asks --page-bytes=0, and the legacy
# baseline is the opt-out --legend=first. The budgeted path (R7) does not page, so it takes $OPTIN alone.
OPTIN="--legend=last"   # answer-first, spelled
WHOLE="--page-bytes=0"  # the whole answer in one call: the permutation is judged on whole documents
LEGACY="--legend=first" # the legend-first order the permutation is measured against

# Two tasks: one conceptual (the 84 % population) and one that resolves a routed section (the 13-cell shape
# the band's largest effect comes from). If the second never resolves on this tree, (R3) says so rather than
# passing vacuously.
TASK_A="legend posture"
TASK_B="path from runForLens to runForLensPosture"

cap(){  # cap FILE TASK [extra-args-to-the-binary]
    local f="$1" t="$2"; shift 2
    "$BIN" . --for="$t" "$@" >"$f" 2>/dev/null
}

cap "$WORK/a_new.xml" "$TASK_A" $OPTIN $WHOLE
cap "$WORK/a_old.xml" "$TASK_A" $LEGACY
cap "$WORK/b_new.xml" "$TASK_B" $OPTIN $WHOLE
cap "$WORK/b_old.xml" "$TASK_B" $LEGACY
for f in a_new a_old b_new b_old; do
    [ -s "$WORK/$f.xml" ] || { no "(R0) $f.xml is empty -- nothing to check"; echo "FAILURES"; exit 1; }
done
ok "(R0) four answers captured, opt-in and default order, two task shapes"

python3 - "$WORK" <<'PY'
import re, sys, os
WORK = sys.argv[1]
WS = " \n\r\t"

def read(n):
    with open(os.path.join(WORK, n), encoding="utf-8", errors="replace") as fh:
        return fh.read()

ROOT = re.compile(r"<([A-Za-z_][A-Za-z0-9_-]*)\b[^>]*>")

def blocks(doc):
    """Top-level children of the root, as (kind, name, exact text) in document order.

    A hand-rolled scanner, not a regex: --for answers carry ripwire's own C++ inside CDATA, and that source
    contains both comment-shaped and tag-shaped text. 228 of 295 recorded answers carry CDATA, and an
    unmasked scan once lost an entire 16.9 KB section from a different band's instrument.
    """
    m = ROOT.search(doc)
    if not m:
        return None, None, None
    open_tag, i = m.group(0), m.end()
    close = "</%s>" % m.group(1)
    endAt = doc.rfind(close)
    if endAt < i:
        endAt = len(doc)
    out, depth, start, kind = [], 0, None, None
    while i < endAt:
        if doc.startswith("<!--", i):
            j = doc.find("-->", i)
            if j < 0: break
            if depth == 0: out.append(("comment", None, doc[i:j+3]))
            i = j + 3
            continue
        if doc.startswith("<![CDATA[", i):
            j = doc.find("]]>", i)
            i = (j + 3) if j >= 0 else endAt
            continue
        if doc.startswith("</", i):
            j = doc.find(">", i)
            if j < 0: break
            depth -= 1
            if depth == 0 and start is not None:
                out.append(("element", kind, doc[start:j+1])); start = None
            i = j + 1
            continue
        if doc[i] == "<":
            j = doc.find(">", i)
            if j < 0: break
            tag = doc[i:j+1]
            nm = re.match(r"<([A-Za-z_][A-Za-z0-9_-]*)", tag)
            selfclose = tag.endswith("/>")
            if depth == 0:
                if selfclose:
                    out.append(("element", nm.group(1) if nm else "?", tag))
                else:
                    start, kind = i, (nm.group(1) if nm else "?")
            if not selfclose:
                depth += 1
            i = j + 1
            continue
        i += 1
    return open_tag, out, doc[endAt:]

def kids(text):
    """Direct children of one container element's text, as (kind, name, exact text): the same CDATA-safe scan,
    run on the element's interior (a wrapper root lets blocks() do it)."""
    i = text.find(">") + 1; j = text.rfind("</")
    if text.endswith("/>") and i == len(text): return []
    _, out, _ = blocks("<w>" + text[i:j] + "</w>")
    return out or []

def units(bs):
    """AF2 (results/AF2_FIRST12K_1118 §SPEC): a unit is each top-level block's open tag, close tag and each of its
    DIRECT children (rows and comments) -- a top-level comment or self-closing element is one unit. AF2's move A
    lifts direct-child comments out of a section into the legend, so a whole-block multiset can no longer be
    equal; the UNIT multiset must be, and that still fails on any dropped row (R1n)."""
    out = []
    for k, n, t in bs:
        if k == "comment" or t.endswith("/>") and t.find(">") + 1 == len(t):
            out.append(t); continue
        out.append(t[:t.find(">") + 1]); out.append(t[t.rfind("</"):])
        out += [c for _, _, c in kids(t)]
    return out

def multiset(bs):
    return sorted(units(bs))

def names(bs):
    return [n for k, n, _ in bs if k == "element"]

def comments(bs):
    return [t for k, _, t in bs if k == "comment"]

bad = 0
for label, new_n, old_n in (("conceptual", "a_new.xml", "a_old.xml"), ("routed", "b_new.xml", "b_old.xml")):
    newd, oldd = read(new_n), read(old_n)
    o_new, b_new, t_new = blocks(newd)
    o_old, b_old, t_old = blocks(oldd)
    if b_new is None or b_old is None:
        print("  FAIL  (R1) %-11s not one XML document" % label); bad += 1; continue

    # (R1) THE PERMUTATION. Same blocks, byte for byte, in some order. Root open tag and trailer identical.
    if multiset(b_new) == multiset(b_old) and o_new == o_old and t_new == t_old:
        print("  PASS  (R1) %-11s permutation: %d units identical byte for byte (AF2: open/close tags + direct children), root and trailer unchanged"
              % (label, len(multiset(b_new))))
    else:
        lost = [t[:60] for t in multiset(b_old) if t not in multiset(b_new)]
        print("  FAIL  (R1) %-11s NOT a permutation -- %d units vs %d; first missing: %s"
              % (label, len(multiset(b_new)), len(multiset(b_old)), (lost[:1] or ["<root/trailer differs>"])[0]))
        bad += 1

    # (R4) A permutation changes no byte count.
    if len(newd) == len(oldd):
        print("  PASS  (R4) %-11s byte count unchanged (%d B)" % (label, len(newd)))
    else:
        print("  FAIL  (R4) %-11s byte count moved %d -> %d -- a permutation cannot" % (label, len(oldd), len(newd)))
        bad += 1

    # (R2) THE LEGEND IS LAST, and still present. G4 constrains COUNT, so the count must not move either.
    cn, co = comments(b_new), comments(b_old)
    # AF2 A: a comment lifted out of a section becomes a top-level legend comment, so G4's COUNT is over every comment a
    # unit can be (top-level + direct children of a section), never over the top level alone.
    allc = lambda bs: sum(1 for u in units(bs) if u.startswith("<!--"))
    if allc(b_new) != allc(b_old):
        print("  FAIL  (R2) %-11s comment count moved %d -> %d -- G4 is about count" % (label, allc(b_old), allc(b_new)))
        bad += 1
    elif False:
        print("  FAIL  (R2) %-11s legend comment count moved %d -> %d -- G4 is about count" % (label, len(co), len(cn)))
        bad += 1
    elif not cn:
        print("  FAIL  (R2) %-11s no top-level comment to place -- this task proves nothing about the legend" % label)
        bad += 1
    else:
        kinds = [k for k, _, _ in b_new]

        # A BLOCK-LOCAL legend is EXEMPT here, by design: it names its own element and travels with that block
        # so it still sits immediately before the block's open tag. Excluding them is not a relaxation of R2 --
        # R2 and R8 TOGETHER are stricter than R2 alone ever was. R2 alone said "every comment is at the tail";
        # R2+R8 say "the DOCUMENT legend is at the tail AND each block legend is exactly adjacent to its block",
        # which forbids strictly more arrangements. R8 is what makes this exemption safe, so if R8 is ever
        # deleted this exemption must go with it.
        # AF1-fix: `<!-- ripwire for X …` is the other spelling of a block-local legend (foranswerfirst.h commentFirstWord)
        def blockLocal( idx ):
            m = re.match( r'<!--\s*(?:ripwire for )?([A-Za-z_][\w-]*)', b_new[ idx ][ 2 ] )
            if not m:
                return False
            for k2, n2, _ in b_new[ idx + 1: ]:
                if k2 == "comment":
                    continue          # several comments may queue in front of one block
                return n2 == m.group( 1 )
            return False              # nothing follows it: the document legend by position as well as by name

        docC   = [ i for i, k in enumerate( kinds ) if k == "comment" and not blockLocal( i ) ]
        local  = sum( 1 for i, k in enumerate( kinds ) if k == "comment" and blockLocal( i ) )
        lastEl = max( ( i for i, k in enumerate( kinds ) if k == "element" ), default = -1 )
        firstC = min( docC, default = len( kinds ) )
        if not docC:
            print("  FAIL  (R2) %-11s every comment is block-local -- no document legend was placed, so R2 proves nothing" % label)
            bad += 1
        elif firstC > lastEl:
            print("  PASS  (R2) %-11s every one of the %d document legend comments follows every row block (%d block-local, pinned by R8)" % (label, len(docC), local))
        else:
            print("  FAIL  (R2) %-11s a document legend comment at index %d precedes the last row block at %d" % (label, firstC, lastEl))
            bad += 1

    # (R3) A RESOLVED routed section precedes <sigs>; an UNRESOLVED one does not move.
    nm = names(b_new)
    resolved = []
    for k, n, t in b_new:
        if k != "element":
            continue
        if n == "reexports" and "<def" in t and "<rx" in t:
            resolved.append(n)
        elif n == "graph_verb" and ('reachable="1"' in t or "<met_bridge" in t):
            resolved.append(n)
    if resolved:
        si = nm.index("sigs") if "sigs" in nm else len(nm)
        firstRes = min(nm.index(r) for r in resolved)
        if firstRes < si:
            print("  PASS  (R3) %-11s resolved %s precedes <sigs> (index %d < %d)" % (label, resolved[0], firstRes, si))
        else:
            print("  FAIL  (R3) %-11s resolved %s did NOT move ahead of <sigs> (%d >= %d)" % (label, resolved[0], firstRes, si))
            bad += 1
    else:
        unres = [n for k, n, t in b_new if k == "element" and n in ("graph_verb", "reexports", "lego", "compose")]
        print("  INFO  (R3) %-11s no RESOLVED routed section here; unresolved/stub blocks present: %s"
              % (label, ",".join(unres) if unres else "none"))
        if unres and "sigs" in nm:
            si = nm.index("sigs")
            moved = [n for n in unres if nm.index(n) < si]
            if moved:
                print("  FAIL  (R3b) %-11s an UNRESOLVED/stub block moved ahead of <sigs>: %s -- presence is not resolution" % (label, ",".join(moved)))
                bad += 1
            else:
                print("  PASS  (R3b) %-11s no unresolved or stub block moved ahead of <sigs>" % label)

# (R1n) THE NEGATIVE CONTROL. R1 compares multisets; if deleting a row does not break it, it asserts nothing.
newd = read("a_new.xml")
_, bs, _ = blocks(newd)
victim = next((t for k, n, t in bs if k == "element" and n == "sigs"), None)
if victim is None:
    print("  FAIL  (R1n) no <sigs> block to delete -- the control cannot run")
    bad += 1
else:
    mutated = newd.replace(victim, "", 1)
    _, bm, _ = blocks(mutated)
    if bm is not None and multiset(bm) != multiset(bs):
        print("  PASS  (R1n) deleting the <sigs> block (%d B) DOES break the permutation check -- R1 can fail" % len(victim))
    else:
        print("  FAIL  (R1n) deleting a whole block did NOT break the permutation check -- R1 asserts nothing")
        bad += 1

sys.exit(1 if bad else 0)
PY
[ $? -eq 0 ] || fail=1

# (R5) DETERMINISM. The order depends on argv and the tree alone -- never on whether an earlier call happened.
cap "$WORK/z1.xml" "$TASK_A" $OPTIN $WHOLE
cap "$WORK/z2.xml" "$TASK_A" $OPTIN $WHOLE
if cmp -s "$WORK/z1.xml" "$WORK/z2.xml"; then
    ok "(R5) two runs byte-identical"
else
    no "(R5) two runs differ -- the order is not a function of argv and the tree"
fi

# (R6) THE DEFAULT IS REPRODUCIBLE, so the baseline every arm above rests on is itself trustworthy.
cap "$WORK/r1.xml" "$TASK_A" $LEGACY
if cmp -s "$WORK/r1.xml" "$WORK/a_old.xml"; then
    ok "(R6) the default order is reproducible byte for byte"
else
    no "(R6) two default runs differ -- the gate's own baseline is unstable"
fi

# (R9) THE OPT-OUT IS LEGEND-FIRST. Until AF1 this was the arm the owner's opt-in decision rested on, and no other arm
# implies it: R1-R8 all compare an opt-in answer against the default, and every one of them would still pass if
# the permutation ALSO ran by default. Measured 2026-11-17: as the default this ordering left an active cut or
# floor disclosure outside the 2 KB prefix on 9 of 50 --for answers, so "off by default" is a correctness
# property here, not a preference.
for subj in a_old b_old; do
    legAt=$( python3 -c "
import sys
d = open( sys.argv[ 1 ], 'rb' ).read()
print( d.find( b'<!-- ripwire for' ), d.find( b'<sigs' ) )
" "$WORK/$subj.xml" )
    set -- $legAt
    if [ "$1" -ge 0 ] && [ "$2" -ge 0 ] && [ "$1" -lt "$2" ]; then
        ok "(R9) $subj: --legend=first serves its legend BEFORE the rows (legend@$1 < sigs@$2)"
    else
        no "(R9) $subj: --legend=first no longer puts the legend first (legend@$1 sigs@$2) -- the opt-out leaked answer-first"
    fi
done
# (R9d) AF1: the DEFAULT is answer-first. Without this arm R1-R8 would all pass with the flip reverted, because they
# compare two ASKED postures; this is the arm that makes "the default is answer-first" checkable.
cap "$WORK/dflt.xml" "$TASK_A"
legAt=$( python3 -c "
import sys
d = open( sys.argv[ 1 ], 'rb' ).read()
print( d.find( b'<!-- ripwire for' ), d.find( b'<sigs' ) )
" "$WORK/dflt.xml" )
set -- $legAt
if [ "$1" -ge 0 ] && [ "$2" -ge 0 ] && [ "$2" -lt "$1" ]; then
    ok "(R9d) the DEFAULT serves its rows BEFORE its legend (sigs@$2 < legend@$1) -- answer-first is the default"
else
    no "(R9d) the default is not answer-first (legend@$1 sigs@$2)"
fi

# (R7) THE BUDGETED PATH -- the regime where ordering actually decides what survives, and the one every arm
# above missed. runForLens() routes a fitting budget to runForLensFitted(), a SECOND code path that renders
# its own whole document; the permutation lived only on the default path. A feature live on one path and
# dead on another, with every arm green, is exactly how the inverted capture predicate shipped earlier in
# this same lane -- so the budgeted path gets its own arms rather than an assumption.
#
# The budget is set far above the answer's est_tokens so that a difference can only be an ORDERING
# difference and never a cut. (R7nv) proves that is so on THIS tree instead of trusting the constant.
BIG=100000
"$BIN" . --for="$TASK_A" --token-budget="$BIG" $OPTIN >"$WORK/a_bud.xml" 2>/dev/null
if [ ! -s "$WORK/a_bud.xml" ]; then
    no "(R7) the budgeted answer is empty -- the budget arms cannot run"
elif [ "$( wc -c <"$WORK/a_bud.xml" )" != "$( wc -c <"$WORK/a_new.xml" )" ]; then
    # A budget that BOUND would legitimately change the answer, and R7 would then be grading a cut.
    no "(R7nv) --token-budget=$BIG BOUND on this tree ($( wc -c <"$WORK/a_bud.xml" | tr -d ' ' ) B vs $( wc -c <"$WORK/a_new.xml" | tr -d ' ' ) B) -- raise BIG; R7 must compare orders, not cuts"
else
    ok "(R7nv) the budget binds nothing: same byte count, so any difference below is ordering alone"
    if cmp -s "$WORK/a_bud.xml" "$WORK/a_new.xml"; then
        ok "(R7) a budget that binds nothing leaves the answer-first order intact"
    else
        no "(R7) --token-budget changed the ORDER -- the permutation does not run on the budgeted path"
    fi
    # (R7n) THE MUTATION CONTROL. R7 is an equality test, so it is evidence only if the two orderings are
    # DISTINGUISHABLE by it. The budgeted answer must NOT equal the legacy-order answer -- if it did, R7
    # would pass with the permutation switched off everywhere, and the measured defect was exactly this:
    # --token-budget was byte-identical to RIPWIRE_FOR_LEGACY_ORDER=1.
    if cmp -s "$WORK/a_bud.xml" "$WORK/a_old.xml"; then
        no "(R7n) the budgeted answer is byte-identical to the LEGACY order -- a budget silently opts out of item R"
    else
        ok "(R7n) the budgeted answer differs from the legacy order -- R7 can fail"
    fi
fi

# (R8) A BLOCK-LOCAL LEGEND TRAVELS WITH ITS BLOCK.
#
# Two kinds of comment ride a --for answer and they are not interchangeable. The DOCUMENT legend opens with
# the verb or the root ("<!-- ripwire for ...", "<!-- root ...") and documents the answer as a whole: item R
# moves that one to the tail on purpose. A BLOCK-LOCAL legend NAMES ITS OWN ELEMENT ("<!-- syms ..." before
# <syms>, "<!-- shortkey ..." before <shortkey>) and the house convention is that it sits in the comment
# IMMEDIATELY before that element's open tag, so the block can be switched off without moving a byte in
# front of it and so a reader meets the definition exactly where the block starts.
#
# Moving those to the tail broke readers that are RIGHT to depend on the adjacency. Measured: formaxtokens'
# judge strips one self-declaring trailing block before pricing and its pattern requires comment-then-block,
# so with the comment relocated 1,447 B stopped being stripped and est_tokens looked like it under-charged by
# exactly 579 tokens. That was not an est_tokens defect at all -- it was this adjacency.
"$BIN" . --for="legend posture" --detail=5 $OPTIN $WHOLE >"$WORK/rich_new.xml" 2>/dev/null
"$BIN" . --for="legend posture" --detail=5 $LEGACY >"$WORK/rich_old.xml" 2>/dev/null
python3 - "$WORK" <<'PY_EOF'
import os, re, sys
WORK = sys.argv[1]
bad  = 0

def read( n ):
    with open( os.path.join( WORK, n ), 'rb' ) as fh:
        return fh.read()

def selfNaming( raw ):
    """(comment span, named element) for every comment whose FIRST WORD is an element the document opens.

    The first word is the convention: a block-local legend names its own element, the document legend opens
    with the verb or the root instead."""
    out = []
    for m in re.finditer( rb'<!--\s*(?:ripwire for )?([A-Za-z_][\w-]*)', raw ):   # AF1-fix: both spellings
        word = m.group( 1 )
        end  = raw.find( b'-->', m.start() )
        if end < 0:
            continue
        if re.search( rb'<' + re.escape( word ) + rb'[ />]', raw ):
            out.append( ( m.start(), end + 3, word ) )
    return out

def adjacent( raw ):
    """Every self-naming comment is immediately followed by the element it names."""
    off = []
    for begin, end, word in selfNaming( raw ):
        if not raw[ end: ].startswith( b'<' + word ):
            off.append( word.decode() )
    return off

newd, oldd = read( 'rich_new.xml' ), read( 'rich_old.xml' )
pairs = selfNaming( oldd )
if not pairs:
    print( '  FAIL  (R8nv) the fixture carries NO self-naming comment -- R8 would pass vacuously' )
    bad += 1
else:
    print( '  PASS  (R8nv) the fixture carries %d self-naming comment(s): %s'
           % ( len( pairs ), ', '.join( sorted( { w.decode() for _, _, w in pairs } ) ) ) )

    # The legacy order is the reference: adjacency holds there by construction, so if it does NOT, the
    # predicate itself is wrong and every verdict below is worthless.
    offOld = adjacent( oldd )
    if offOld:
        print( '  FAIL  (R8ref) adjacency already fails in the LEGACY order for %s -- the predicate is wrong, not the permutation' % ', '.join( offOld ) )
        bad += 1
    else:
        print( '  PASS  (R8ref) adjacency holds in the legacy order -- the predicate is sound' )

        off = adjacent( newd )
        if off:
            print( '  FAIL  (R8) the permutation separated a block-local legend from its block: %s' % ', '.join( off ) )
            bad += 1
        else:
            print( '  PASS  (R8) every block-local legend still sits immediately before its own block' )

        # (R8n) MUTATION CONTROL. R8 is a "nothing is out of place" assertion, so it is evidence only if
        # putting something out of place makes it red. Relocate one self-naming comment to the tail.
        begin, end, word = pairs[ 0 ]
        moved = oldd[ :begin ] + oldd[ end: ]
        at    = moved.rfind( b'</ctx>' )
        moved = moved[ :at ] + oldd[ begin:end ] + moved[ at: ]
        if adjacent( moved ):
            print( '  PASS  (R8n) relocating the %s legend to the tail DOES make R8 red -- R8 can fail' % word.decode() )
        else:
            print( '  FAIL  (R8n) relocating a block-local legend did NOT make R8 red -- R8 asserts nothing' )
            bad += 1

sys.exit( 1 if bad else 0 )
PY_EOF
[ $? -eq 0 ] || fail=1

# (A1/A2/G) AF2's ORDER SPEC (results/AF2_FIRST12K_1118/READOUT.md §SPEC, built by lane AF1 2026-11-18). A: a comment that is
# a direct child of a top-level section joins the document legend; a zero-row <lego/>/<compose/> stub goes after </tail>.
# G: a RES section after </tail> moves ahead of <tail> only if the tail has more than 24 rows, ends past the page stop
# (12,000 B, src/foranswerfirst.h kAnswerPageBytesDefault), and tail row 24 still ends within it. The lit task is the
# fixture G must FIRE on (a quoted message gives a late <lit>); if this tree stops producing one, (G0) says so rather than
# passing on nothing.
# AF1-fix (2026-11-18): re-authored. A block legend spelled `ripwire for lit:` now travels with its <lit> (foranswerfirst.h
# commentFirstWord), so G sizes the old fixture's <lit> WITH its three legend comments (1,798 + 1,529 B) and the guard rightly
# declines it (tail row 24 would leave the stop); G is unchanged. This task's <lit> fits with its legend, so G fires again.
# Train 0.7.1: G judges the permutation's plan, which runs before READ-NARROW-A (#963, src/forreadnarrow.h) writes its pointer
# ranges, so this pair is captured with RIPWIRE_READ_NARROW_A=0. On this whole answer (--page-bytes=0: no page, so no ceiling) the
# ranges add ~270 B ahead of <tail> after the guard decided (tail row 24: 11,784 B planned, 12,052 B decorated); on a paged page 1
# they go in only within the budget_bytes= it states (readnarrowacheck), so they never push a row the plan delivered off the page.
# Train 0.7.2 (fix-g1, 12-10): G1 judges the RES promotion with the BODY sections taken back out. promoteGuarded runs two passes:
# pass 1 (kPromotable) keeps AF2's 24 rows; pass 2 (kPromotableBody) spends the headroom pass 1 left against kGuardTailRowsBody (12)
# rows (owner ruling 120), so a body promoted behind the <lit> may push rows 13-24 past the stop BY DESIGN. This fixture promotes
# both (<lit> 1,538 B with its legend, then <fold> 1,647 B). On main it held row 24 by 365 B (11,635 B); Train C's own tree (code
# unchanged: the base binary emits the same bytes) moved row 24 by +914 B, 908 of it ahead of <tail> -- <sigs> +395 (notestale whereNoteKey,
# c522e4c1b, now ranks 2nd), a non-empty <lego> +175 (was a post-tail stub), <fold> +338 (its whereNoteKey body) -- so row 24 ended
# at 12,549 B with the fold in and 10,902 B without it (pass 1's plan: 10,793 B; the 109 B is the act line and late root attributes,
# which paging does not count). (G1) now asserts row 24 inside the stop with the promoted body bytes subtracted, and (G1b) the body
# class's own guarantee, row 12, less the act line (as G and paging count it).
TASK_L="where is RIPWIRE_NO_SHORT_KEY read"
RIPWIRE_READ_NARROW_A=0 cap "$WORK/l_new.xml" "$TASK_L" $OPTIN $WHOLE
RIPWIRE_READ_NARROW_A=0 cap "$WORK/l_old.xml" "$TASK_L" $LEGACY
python3 - "$WORK" <<'PY_AF2'
import re, sys, os
W = sys.argv[1]; STOP = 12000; K = 24; bad = 0
# R1b: RES is AF2's frozen ten and STAYS SO. The body-bearing sections are a SECOND, LOWER-PRIORITY class
# (src/foranswerfirst.h kPromotableBody) — R1 had put them INTO this tuple, which is the preemption this lane undoes.
RES = ("lit", "dotted_strings", "graph_verb", "callers", "selfhooks", "manifest_rows", "listed", "ep", "reexports", "exemplar_family")
BODYCLS = ("fold", "bodies")
def rd(n): return open(os.path.join(W, n), "rb").read().decode("latin-1")
def mask(d): return re.sub(r"<!--.*?-->|<!\[CDATA\[.*?\]\]>", lambda m: " " * len(m.group(0)), d, flags=re.S)
def tops(d):
    """top-level children of <ctx> as (name, begin, end) -- comments and CDATA masked first"""
    m = mask(d); r = re.search(r"<ctx\b[^>]*>", m); i = r.end(); end = m.rfind("</ctx>"); out = []; depth = 0; start = 0; name = ""
    for t in re.finditer(r"<(/?)([A-Za-z_][\w-]*)[^>]*?(/?)>", m[i:end]):
        a, b = i + t.start(), i + t.end()
        if t.group(1):
            depth -= 1
            if depth == 0: out.append((name, start, b))
        elif t.group(3):
            if depth == 0: out.append((t.group(2), a, b))
        else:
            if depth == 0: start, name = a, t.group(2)
            depth += 1
    return out
def say(ok, msg):
    global bad
    print("  %s  %s" % ("PASS" if ok else "FAIL", msg)); bad += 0 if ok else 1
fired = False
for lbl, nn, on in (("conceptual", "a_new.xml", "a_old.xml"), ("routed", "b_new.xml", "b_old.xml"), ("literal", "l_new.xml", "l_old.xml")):
    n, o = rd(nn), rd(on); tn, to = tops(n), tops(o); m = mask(n)
    names_n = [x[0] for x in tn]; names_o = [x[0] for x in to]
    # (A1) no section but <bodies> keeps a direct-child comment: A lifted them into the legend. <sigs> keeps no
    # demote:/decl-twin:/one-side: note either (AF4 T-C: the pointer's kind is its ptr=, so the notes define by attribute and may
    # leave; AF1 had kept them in place because they labelled the rows after them by position). Another <sigs> comment stays.
    def direct_comments(x, only=None):
        inner = n[n.find(">", x[1]) + 1:n.rfind("</", 0, x[2])] if not re.fullmatch(r"<[^>]*/>", n[x[1]:x[2]]) else ""
        inner = re.sub(r"<!\[CDATA\[.*?\]\]>", lambda q: " " * len(q.group(0)), inner, flags=re.S)
        c = 0; depth = 0
        for t in re.finditer(r"<!--.*?-->|<(/?)[A-Za-z_][\w-]*[^>]*?(/?)>", inner, re.S):
            if t.group(0).startswith("<!--"): c += depth == 0 and (only is None or re.match(only, t.group(0)) is not None)
            elif t.group(1): depth -= 1
            elif not t.group(2): depth += 1
        return c
    left = [(x[0], direct_comments(x, r"<!-- (demote|decl-twin|one-side):" if x[0] == "sigs" else None)) for x in tn if x[0] != "bodies"]
    left = [(nm, c) for nm, c in left if c]
    say(not left, "(A1) %-10s no section but <bodies> keeps a direct-child comment (<sigs>: no pointer note)%s" % (lbl, (" (%s)" % left) if left else ""))
    if "tail" not in names_n: print("  INFO  (G) %-10s no <tail>" % lbl); continue
    ti = names_n.index("tail"); tb, te = tn[ti][1], tn[ti][2]
    stubs = [x for x in tn if x[0] in ("lego", "compose") and x[1] < tb and re.fullmatch(r"<[^>]*/>", n[x[1]:x[2]])]
    say(not stubs, "(A2) %-10s no zero-row lego/compose stub sits ahead of <tail>" % lbl)
    rows = [q.end() + tb for q in re.finditer(r"<t\b[^>]*/>", m[tb:te])]
    si = names_n.index("sigs") if "sigs" in names_n else -1   # G places between <sigs> and <tail>; item R's routed move goes ahead of <sigs>
    moved = [x[0] for x in tn[si + 1:ti] if x[0] in RES and x[0] in names_o and names_o.index(x[0]) > names_o.index("tail")]
    if moved:
        fired = fired or lbl == "literal"
        # the body sections pass 2 promoted, each with the lead comments that travel with it (the bytes from the previous section's end)
        bodies = [(x, tn[j - 1][2] if j else n.find(">", n.find("<ctx")) + 1) for j, x in enumerate(tn) if si < j < ti and x[0] in BODYCLS
                  and x[0] in names_o and names_o.index(x[0]) > names_o.index("tail")]
        bb = sum(x[2] - lead for x, lead in bodies)
        act = sum(x[2] - x[1] for x in tn[:ti] if x[0] == "act")   # no page counts the act line (forpages.h markActLine), nor does G
        say(len(rows) > K and rows[K - 1] - bb <= STOP and te > STOP,
            "(G1) %-10s moved %s ahead of <tail>: tail has %d rows, row %d ends at %s - %d B of promoted bodies (%s) <= %d, </tail> at %d > %d"
            % (lbl, ",".join(moved), len(rows), K, rows[K - 1] if len(rows) >= K else "?", bb, ",".join(x[0] for x, _ in bodies) or "none",
               STOP, te, STOP))
        if bodies:
            KB = 12   # src/foranswerfirst.h kGuardTailRowsBody (G11 pins the constant)
            say(len(rows) > KB and rows[KB - 1] - act <= STOP,
                "(G1b) %-10s with %s promoted too, tail row %d (the body class's guarantee) ends at %s - %d B of act line <= %d"
                % (lbl, ",".join(x[0] for x, _ in bodies), KB, rows[KB - 1] if len(rows) >= KB else "?", act, STOP))
    else:
        print("  INFO  (G) %-10s nothing promoted (tail rows %d, </tail> at %d)" % (lbl, len(rows), te))
    if te <= STOP: say(not moved, "(G2) %-10s </tail> ends inside the stop, so nothing moved" % lbl)
say(fired, "(G0) the literal fixture FIRES G (a late <lit> promoted) -- if not, the tree drifted and G is untested here")
sys.exit(1 if bad else 0)
PY_AF2
[ $? -eq 0 ] || fail=1

# (G3/G4/G5) R1 BODIES-BEFORE-TAIL (lane R1, 2026-11-20; diagnosis results/EB1_ERRORBRANCH_1119/READOUT.md §3, prior art
# results/AF2_FIRST12K_1118 §1 cause table, where "a <fold> body" is the last-gold carrier in 4 of 29 design late cells).
# AF2 froze G with RES = ten SIGNATURE-shaped sections and left the BODY-bearing ones (<fold kind="bodies">, a non-key
# <bodies>) out of it, so on a how-it-works answer the body that carries the mechanism is emitted after a 15-22 KB <tail>
# and starts at 20-40 KB -- page 1 of such an answer carries ZERO body bytes while 42-66 % of its priced bytes are tail
# rows that carry no r=. R1 widens RES to the body sections and nothing else: same guard, same stop, same constant.
# THE GUARD IS THE FILE-RUNG BAR, in code: a body is promoted only while tail row 24 still ends inside the stop, and
# AF2 measured first-satisfactions per 100 KB inside 12 KB at 13 for tail rows 1-24 but 3.6 for rows 25-40 and 0 for
# rows 41-80 -- so what a promoted body displaces is the cheapest file-grain bytes in the answer, and rows 1-24 never move.
# (G3) the body section is emitted ahead of <tail>; (G4) the guard still holds with it there; (G5) the DELIVERED page 1
# carries a body AND still carries its first 24 tail rows. (G3n) is the non-vacuity arm: the fixture must present a
# post-tail body section with G's preconditions met in the LEGACY order, or these arms assert nothing and say so.
# THE PROBE'S PREMISE, and why it is re-pinned (lane THETA6 on #742, 11-26; precedent CL1b above). (G4)/(G5b) demand 24 tail rows
# inside the stop with a body promoted, a property of THIS probe on THIS tree, not a product guarantee: ruling 120 guarantees the body
# class kGuardTailRowsBody (12) rows ((G4b)/(G5c) pin that). The old probe "how does the page cut decide which sections land on page 1"
# held it by 1.1 KB until a ~10-line forpages.h edit pulled continuationPage into its <fold> (+1,046 B): row 24 ended at 12,380 and
# page 1 carried 20 rows, with the main binary red the same way on that tree. (G4p) now says so instead of a bare (G4) red.
# Candidates measured on that tree (row 24's end; margin = 12,000 - it; the fold promoted ahead of <tail>):
#   page cut ... sections land on page 1   12,380  -380  fold 2,946      answer-first ordering promote a section   11,271  +729  fold 1,278
#   tail decide which file rows to list    10,884 +1,116 fold 1,746      body section promoted ahead of tail rows  11,116  +884  fold   496
#   legend hoist a section's comment       10,896 +1,104 fold 1,346      act line pick its read ranges             12,594  -594  fold 2,947
#   crawl order assign symbol ids          12,943  -943  fold 3,510      jsrunner sandbox a script                 12,776  -776  fold 3,174
#   gitignore matcher skip ignored files   12,923  -923  fold 3,342      bus factor count authors                  10,926 +1,074 fold   946
#   security scan flag an exfiltration     11,587  +413  fold 3,028      deps verb resolve an include path         11,857  +143  fold 1,403
#   clone detector hash token windows       9,947 +2,053 fold 1,776      mcp server answer the initialize request   9,727 +2,273 fold 1,586
#   fold choose which bodies / warm snapshot key its cache / pagerank personalize the restart vector: no body promoted (G3 would fail)
# Picked the largest margin with a body promoted, so a ~1 KB edit on this tree cannot flip it. If (G4p) reddens, re-pin from a fresh table.
TASK_P="how does the mcp server answer the initialize request"
cap "$WORK/p_new.xml" "$TASK_P" $OPTIN $WHOLE
cap "$WORK/p_old.xml" "$TASK_P" $LEGACY
cap "$WORK/p_page1.xml" "$TASK_P" $OPTIN
for f in p_new p_old p_page1; do
    [ -s "$WORK/$f.xml" ] || { no "(G3n) $f.xml is empty -- the R1 arms assert nothing"; echo "FAILURES"; exit 1; }
done
python3 - "$WORK" <<'PY_R1'
import re, sys, os
W = sys.argv[1]; STOP = 12000; K = 24; bad = 0
BODYSEC = ("fold", "bodies")
def rd(n): return open(os.path.join(W, n), "rb").read().decode("latin-1")
def mask(d): return re.sub(r"<!--.*?-->|<!\[CDATA\[.*?\]\]>", lambda m: " " * len(m.group(0)), d, flags=re.S)
def tops(d):
    """top-level children of <ctx> as (name, begin, end) -- comments and CDATA masked first"""
    m = mask(d); r = re.search(r"<ctx\b[^>]*>", m)
    if r is None: return []
    i = r.end(); end = m.rfind("</ctx>"); out = []; depth = 0; start = 0; name = ""
    for t in re.finditer(r"<(/?)([A-Za-z_][\w-]*)[^>]*?(/?)>", m[i:end]):
        a, b = i + t.start(), i + t.end()
        if t.group(1):
            depth -= 1
            if depth == 0: out.append((name, start, b))
        elif t.group(3):
            if depth == 0: out.append((t.group(2), a, b))
        else:
            if depth == 0: start, name = a, t.group(2)
            depth += 1
    return out
def say(ok, msg):
    global bad
    print("  %s  %s" % ("PASS" if ok else "FAIL", msg)); bad += 0 if ok else 1
def tailrows(d, tb, te): return [q.end() + tb for q in re.finditer(r"<t\b[^>]*/>", mask(d)[tb:te])]

# ── (G3n) NON-VACUITY, read off the LEGACY order: the fixture must carry a post-tail body section and meet G's
# preconditions there, or (G3)/(G4) would pass on an answer that has nothing to promote.
old = rd("p_old.xml"); to = tops(old); no_ = [x[0] for x in to]
if "tail" not in no_:
    say(False, "(G3n) the fixture's legacy answer has no <tail> -- the R1 arms assert nothing")
else:
    oi = no_.index("tail"); otb, ote = to[oi][1], to[oi][2]; orows = tailrows(old, otb, ote)
    post = [x[0] for x in to[oi + 1:] if x[0] in BODYSEC]
    say(bool(post) and len(orows) > K and ote > STOP,
        "(G3n) fixture: legacy order emits %s AFTER </tail>, tail has %d rows (> %d), </tail> at %d (> %d)"
        % (",".join(post) or "NO BODY SECTION", len(orows), K, ote, STOP))

# ── (G3) the body section is emitted AHEAD of <tail> in the answer-first document.
new = rd("p_new.xml"); tn = tops(new); nn = [x[0] for x in tn]
premise = False   # (G4p) below; False when there is no <tail> to judge
if "tail" not in nn:
    say(False, "(G3) the answer-first document has no <tail>")
else:
    ti = nn.index("tail"); tb, te = tn[ti][1], tn[ti][2]
    si = nn.index("sigs") if "sigs" in nn else -1
    ahead = [x[0] for x in tn[si + 1:ti] if x[0] in BODYSEC]
    behind = [x[0] for x in tn[ti + 1:] if x[0] in BODYSEC]
    say(bool(ahead), "(G3) a body section is emitted ahead of <tail>: ahead=%s behind=%s"
        % (",".join(ahead) or "NONE", ",".join(behind) or "none"))
    # ── (G4p) THE PROBE'S PREMISE: the promoted body plus 24 tail rows fit the stop. Ruling 120 guarantees the body class only 12
    # rows, so when they do not, the product is within its contract and the PROBE is what broke: say that, and judge (G4)/(G5b) only
    # on a probe whose premise holds (see the re-pin note above TASK_P).
    rows = tailrows(new, tb, te)
    fold = sum(x[2] - x[1] for x in tn[:ti] if x[0] in BODYSEC)
    premise = len(rows) > K and rows[K - 1] <= STOP
    say(premise, "(G4p) premise: TASK_P's promoted body (%d B) and tail row %d end at %s <= %d (margin %s B)%s"
        % (fold, K, rows[K - 1] if len(rows) >= K else "?", STOP, STOP - rows[K - 1] if len(rows) >= K else "?",
           "" if premise else " -- premise broken: TASK_P fold grew to %d B; re-pin the probe (see CL1b)" % fold))
    # ── (G4) the guard still holds with it there: tail row 24 ends inside the stop (the file rung is not displaced).
    if premise:
        say(len(rows) > K and rows[K - 1] <= STOP,
            "(G4) with the body ahead of it, tail row %d still ends at %s <= %d (tail has %d rows)"
            % (K, rows[K - 1] if len(rows) >= K else "?", STOP, len(rows)))
    # ── (G4b) THE BODY CLASS'S OWN GUARANTEE (ruling 120, src/foranswerfirst.h kGuardTailRowsBody): with a body promoted, tail row 12
    # ends inside the stop, on any probe.
    KB = 12
    say(len(rows) >= KB and rows[KB - 1] <= STOP,
        "(G4b) ruling 120: with the body ahead of it, tail row %d ends at %s <= %d" % (KB, rows[KB - 1] if len(rows) >= KB else "?", STOP))

# ── (G5) THE DELIVERED PAGE. Page 1 of the default paged call must carry a real body element AND its first 24 tail rows.
# Both halves matter: the first is the gain, the second is the bar it must not buy the gain with.
p1 = rd("p_page1.xml"); t1 = tops(p1); n1 = [x[0] for x in t1]
bodies_on_page = [x for x in t1 if x[0] in BODYSEC]
nbody = sum(len(re.findall(r"<b\b[^>]*>", mask(p1)[x[1]:x[2]])) for x in bodies_on_page)
say(nbody > 0, "(G5a) page 1 carries %d body element(s) in %s" % (nbody, ",".join(x[0] for x in bodies_on_page) or "no body section"))
if "tail" in n1:
    i1 = n1.index("tail"); r1 = tailrows(p1, t1[i1][1], t1[i1][2])
    if "tail" in nn and premise:   # (G4p) judged the probe; a broken premise is already red and says why
        say(len(r1) >= K, "(G5b) page 1 still carries its first %d tail rows (%d present)" % (K, len(r1)))
    say(len(r1) >= 12, "(G5c) ruling 120: page 1 carries at least kGuardTailRowsBody (12) tail rows (%d present)" % len(r1))
else:
    say(False, "(G5b) page 1 carries no <tail> at all -- the file rung was displaced whole")
sys.exit(1 if bad else 0)
PY_R1
[ $? -eq 0 ] || fail=1

# (G6/G7) R1b THE PRIORITY RULE: RES KEEPS ITS SLOTS (lane R1b, 2026-11-20; prereg
# results/R1B_PRIORITY_RULE_1120/PREREG_R1B_1120.md §1, frozen before the product change was written).
# WHAT THESE GUARD. promoteGuarded used to walk the post-tail sections ONCE in emit order inside a finite headroom, so once the
# body sections became promotable a body won a slot by its POSITION, not by its value: lane R1 MEASURED <fold> taking <lit>'s
# slot on this very probe, which left <lit> deferred to a later page and turned test/legendseencheck.sh (ALL PASS on the parent)
# red (results/R1_BODIESFIRST_1119/READOUT.md §8). The rule is now two class-ordered passes -- kPromotable first,
# kPromotableBody from what is left -- so a RES section cannot be displaced by a body for ANY input.
# (G6n) is the non-vacuity control: this probe must offer BOTH a RES section and a body section after </tail> in the legacy
# order, or G6/G7 arbitrate a competition that does not exist and say so. (G6) is POSITIVE: the RES section <lit> is ahead of
# <tail> AND on the delivered page 1, with the block-local legend legendseencheck reads. (G7) is the PROHIBITION, and it is RED
# on a binary built with R1's one-line widening -- verified in this lane on work/bin/ripwire-R1 against the GENERATED output,
# with the forbidden behaviour restored on a scratch build rather than reasoned about.
# RE-PINNED 2026-11-22 (lane CL1b). The probe ran on THIS tree and was "the --page-bytes flag": its premise (the <lit> section
# fits page 1 when no body competes) held by an accident of the corpus. CL1 and the 0.7.0 train added definition sites and
# mentions of that literal (src=2 -> 3, mention 24 -> 41), the legacy <lit> grew 1,632 B -> 2,838 B, and the RES pass refused it
# under its OWN floor -- with the body pass not yet run, so nothing displaced it (MEASURED: the parent binary on CL1's tree is red
# the same way; any binary on the parent's tree is green). The probe now names a literal whose <lit> fits with room on this tree
# AND loses its slot under a bodies-first sweep (the forbidden behaviour, rebuilt as a scratch binary: G6/G7 red on it, green on
# the product, results/CL1B_REDS_1122). If this arm reddens again with G6n green, first ask whether the literal grew.
TASK_R="the --sections flag"
cap "$WORK/r_new.xml" "$TASK_R" $OPTIN $WHOLE
cap "$WORK/r_old.xml" "$TASK_R" $LEGACY
cap "$WORK/r_page1.xml" "$TASK_R" $OPTIN
for f in r_new r_old r_page1; do
    [ -s "$WORK/$f.xml" ] || { no "(G6n) $f.xml is empty -- the R1b arms assert nothing"; echo "FAILURES"; exit 1; }
done
python3 - "$WORK" <<'PY_R1B'
import re, sys, os
W = sys.argv[1]; STOP = 12000; K = 24; bad = 0
RES     = ("lit", "dotted_strings", "graph_verb", "callers", "selfhooks", "manifest_rows", "listed", "ep", "reexports", "exemplar_family")
BODYCLS = ("fold", "bodies")
def rd(n): return open(os.path.join(W, n), "rb").read().decode("latin-1")
def mask(d): return re.sub(r"<!--.*?-->|<!\[CDATA\[.*?\]\]>", lambda m: " " * len(m.group(0)), d, flags=re.S)
def tops(d):
    m = mask(d); r = re.search(r"<ctx\b[^>]*>", m)
    if r is None: return []
    i = r.end(); end = m.rfind("</ctx>"); out = []; depth = 0; start = 0; name = ""
    for t in re.finditer(r"<(/?)([A-Za-z_][\w-]*)[^>]*?(/?)>", m[i:end]):
        a, b = i + t.start(), i + t.end()
        if t.group(1):
            depth -= 1
            if depth == 0: out.append((name, start, b))
        elif t.group(3):
            if depth == 0: out.append((t.group(2), a, b))
        else:
            if depth == 0: start, name = a, t.group(2)
            depth += 1
    return out
def say(ok, msg):
    global bad
    print("  %s  %s" % ("PASS" if ok else "FAIL", msg)); bad += 0 if ok else 1

# -- (G6n) NON-VACUITY, read off the LEGACY order: both classes must be present after </tail> and the guard's
# preconditions met, or there is no competition for the priority rule to arbitrate.
old = rd("r_old.xml"); to = tops(old); no_ = [x[0] for x in to]
offered_res, offered_body = [], []
if "tail" not in no_:
    say(False, "(G6n) the probe's legacy answer has no <tail> -- the R1b arms assert nothing")
else:
    oi = no_.index("tail"); ote = to[oi][2]
    orows = len(re.findall(r"<t\b[^>]*/>", mask(old)[to[oi][1]:ote]))
    offered_res  = [x[0] for x in to[oi + 1:] if x[0] in RES]
    offered_body = [x[0] for x in to[oi + 1:] if x[0] in BODYCLS]
    say(bool(offered_res) and bool(offered_body) and orows > K and ote > STOP,
        "(G6n) probe: legacy order offers RES=%s and BODY=%s after </tail>, tail has %d rows (> %d), </tail> at %d (> %d)"
        % (",".join(offered_res) or "NONE", ",".join(offered_body) or "NONE", orows, K, ote, STOP))

# -- (G6) the RES section is promoted and DELIVERED: ahead of <tail> in the document and present on page 1 with its
# block-local legend (the object test/legendseencheck.sh reads; R1 left it on page 2).
new = rd("r_new.xml"); tn = tops(new); nn = [x[0] for x in tn]
p1 = rd("r_page1.xml"); t1 = tops(p1); n1 = [x[0] for x in t1]
if "tail" not in nn:
    say(False, "(G6) the answer-first document has no <tail>")
else:
    ti = nn.index("tail")
    res_ahead  = [x[0] for x in tn[:ti] if x[0] in RES]
    body_ahead = [x[0] for x in tn[:ti] if x[0] in BODYCLS]
    nlegend = len(re.findall(r"<!-- ripwire for lit", p1))
    say("lit" in res_ahead and "lit" in n1 and nlegend > 0,
        "(G6) RES <lit> promoted ahead of <tail> (res_ahead=%s body_ahead=%s) and on page 1 with %d block-local legend(s)"
        % (",".join(res_ahead) or "NONE", ",".join(body_ahead) or "none", nlegend))
    # -- (G7) THE PROHIBITION: no RES section the legacy order offered is deferred off page 1, and no body sits
    # ahead of a promoted RES section. Either would mean a body took a slot by position.
    deferred = re.search(r'\sdeferred="([^"]*)"', p1[:p1.find(">") + 1])
    dnames = deferred.group(1).split() if deferred else []
    res_deferred = [x for x in set(offered_res) if x in dnames]
    first_body = min([i for i, x in enumerate(nn[:ti]) if x in BODYCLS], default=10**9)
    last_res = max([i for i, x in enumerate(nn[:ti]) if x in RES], default=-1)
    say(not res_deferred and first_body > last_res,
        "(G7) no RES section was displaced by a promotion: res_deferred=%s, first promoted body at %s is behind the last "
        "promoted RES at %s" % (",".join(res_deferred) or "none",
                                "none" if first_body == 10**9 else first_body, "none" if last_res < 0 else last_res))
sys.exit(1 if bad else 0)
PY_R1B
[ $? -eq 0 ] || fail=1

# (CL) AF4 T-B -- CALLERS FIRST UNDER A CALLERS CUE (the P1 verb-route spec, section 2 (local results, not shipped), results/AF4_TOPLOAD_1118/PREREG.md).
# A who-calls question's <callers by="subject"> block is the FIRST row block of the answer-first document; a change / blast-radius
# or transitive question keeps it where it was. ORDER-ONLY: the who-calls answer is still a permutation of its legacy order
# (equal length, identical unit multiset). (CL1) is RED on the parent binary (f6288ec32 emits the block after <sigs>).
TASK_C="Which functions call \`topLevelBlocks\` directly?"
TASK_X="What is the blast radius of changing \`topLevelBlocks\`?"
TASK_T="Which functions call \`topLevelBlocks\` transitively?"
# (CL5) the T5d misfire shape (hb-rake-01/02): a change cue on the LEAF the sentence spells, then a pronoun call cue. The block's
# of= is qualified (rw::answerfirst::topLevelBlocks), so a change cue read only on the whole of= misses it while "calls it" matches.
TASK_R="What breaks if I change \`topLevelBlocks\`? List every non-test source file that defines or calls it."   # hb-rake-02's wording
cap "$WORK/c_new.xml" "$TASK_C" $OPTIN $WHOLE
cap "$WORK/c_old.xml" "$TASK_C" $LEGACY
cap "$WORK/x_new.xml" "$TASK_X" $OPTIN $WHOLE
cap "$WORK/t_new.xml" "$TASK_T" $OPTIN $WHOLE
cap "$WORK/r_new.xml" "$TASK_R" $OPTIN $WHOLE
python3 - "$WORK" <<'PY_CL'
import re, sys, os
W = sys.argv[1]; bad = 0
def rd(n): return open(os.path.join(W, n), "rb").read().decode("latin-1")
def cdata(d): return re.sub(r"<!\[CDATA\[.*?\]\]>", lambda m: " " * len(m.group(0)), d, flags=re.S)
def mask(d): return re.sub(r"<!--.*?-->", lambda m: " " * len(m.group(0)), cdata(d), flags=re.S)
def tops(d):
    """top-level row blocks of <ctx> as (name, open tag) in order -- comments and CDATA masked first"""
    m = mask(d); r = re.search(r"<ctx\b[^>]*>", m); i = r.end(); end = m.rfind("</ctx>"); out = []; depth = 0; start = 0; name = ""
    for t in re.finditer(r"<(/?)([A-Za-z_][\w-]*)[^>]*?(/?)>", m[i:end]):
        a, b = i + t.start(), i + t.end()
        if t.group(1):
            depth -= 1
            if depth == 0: out.append((name, d[start:d.find(">", start) + 1]))
        elif t.group(3):
            if depth == 0: out.append((t.group(2), d[a:b]))
        else:
            if depth == 0: start, name = a, t.group(2)
            depth += 1
    return out
def units(d):
    """AF2's unit multiset: root open/close, each top-level block's open and close tag, its direct children, top-level comments"""
    m = cdata(d); r = re.search(r"<ctx\b[^>]*>", m); end = m.rfind("</ctx>"); out = [d[:r.end()], d[end:]]; depth = 0; kid = 0
    for t in re.finditer(r"<!--.*?-->|<(/?)([A-Za-z_][\w-]*)[^>]*?(/?)>", m[r.end():end], re.S):
        a, b = r.end() + t.start(), r.end() + t.end()
        if t.group(0).startswith("<!--"):
            if depth <= 1: out.append(d[a:b])
        elif t.group(1):
            depth -= 1
            if depth == 0: out.append(d[a:b])
            elif depth == 1: out.append(d[kid:b])
        elif t.group(3):
            if depth <= 1: out.append(d[a:b])
        else:
            if depth == 0: out.append(d[a:b])
            elif depth == 1: kid = a
            depth += 1
    return sorted(out)
def say(ok, msg):
    global bad
    print("  %s  %s" % ("PASS" if ok else "FAIL", msg)); bad += 0 if ok else 1
def leads(d):
    t = tops(d)
    return bool(t) and t[0][0] == "callers" and ' by="subject"' in t[0][1], [x[0] for x in t][:4]
c_new, c_old, x_new, t_new, r_new = rd("c_new.xml"), rd("c_old.xml"), rd("x_new.xml"), rd("t_new.xml"), rd("r_new.xml")
has = lambda d: any(n == "callers" and ' by="subject"' in o for n, o in tops(d))
say(has(c_new) and has(x_new) and has(t_new) and has(r_new), "(CL0) all four fixture answers carry <callers by=\"subject\"> -- if not, the tree drifted and CL is untested")
ok, order = leads(c_new)
say(ok, "(CL1) who-calls: <callers by=\"subject\"> is the FIRST row block (order %s)" % order)
ok, order = leads(x_new)
say(not ok, "(CL2) blast-radius / change cue: the block does NOT lead (order %s)" % order)
ok, order = leads(t_new)
say(not ok, "(CL3) transitive cue: the block does NOT lead (order %s)" % order)
ok, order = leads(r_new)
say(not ok, "(CL5) change cue on the leaf + pronoun call cue (\"what breaks if I change X ... calls it\"): the block does NOT lead (order %s)" % order)
say(len(c_new) == len(c_old) and units(c_new) == units(c_old),
    "(CL4) the who-calls answer is a permutation of its legacy order: %d B vs %d B, %d units identical" % (len(c_new), len(c_old), len(units(c_new))))
i = c_new.find('<callers by="subject"'); j = c_new.find("</callers>", i); k = c_new.rfind("<s ", i, j)
cut = c_new[:k] + c_new[c_new.find("/>", k) + 2:] if k > 0 else c_new
say(units(cut) != units(c_old), "(CL4n) dropping one <callers> row DOES break CL4 -- CL4 can fail")
sys.exit(1 if bad else 0)
PY_CL
[ $? -eq 0 ] || fail=1

# (G8/G9/G10) TL2 -- THE TAIL'S PAGE-1 PRESENCE IS A GUARANTEE OF 24 ROWS, NOT OF THE WHOLE TAIL (lane TL2, owner
# ruling 112, 2026-11-20; results/TL2_TAIL_CAP_1120/READOUT.md §2-§3).
# WHAT THIS GUARDS. AF2's G asked TWO questions before promoting anything: has the tail more than kGuardTailRows rows, AND
# does </tail> itself end past the page stop? The second is not a guard -- it is a precondition on the tail's own SIZE --
# and it made a tail that FITS page 1 untouchable: the <fold> behind such a tail was never promoted, so page 1 ended on
# file-grain pointer rows while the body the question was about started after the cut. The guarantee is rows
# 1..kGuardTailRows and only those; the rows past it carry no rank (MEASURED on GA1 DEV: 0 of 88 page-1 tails carry a
# single r= row) and are what funds the body. So the SIZE precondition now scopes PASS 1 ALONE.
# NOTHING IS REMOVED: the tail keeps every row it had, in order, so this is not item K's fixed tail cap (which CUT rows
# and lost 92 anchors across 63 of 275 cells) -- (R1)/(R4) above still hold byte for byte on the same answers.
# THE OTHER HALF, and it is what makes this a cap rather than a shove: a tail that fits page 1 is FOLLOWED on page 1 by
# the sections after it, and a body promoted ahead of the tail shifts every one of them. R1b's priority rule says a RES
# section cannot lose its place to a body, so on this branch the body's fit test is floored by the end of the last
# kPromotable section page 1 already delivers. MEASURED without that floor: <callers> left page 1 in ga-jq-05 and
# ga-jq-08 -- and B-NO-CROWDOUT v2 is structurally blind to it, because all three of its conjuncts read the prefix up to
# </tail> and that section was BEHIND it.
# TL3 (owner rulings 120/121) WIDENED that floor, because the RES-only reading was not enough for the bar that grades it:
# src/foranswerfirst.h postPageOneFloors keeps a RES section's every delivered byte AND every section's page-1 PRESENCE, per
# candidate, since promoting a section shifts only what is ahead of it. MEASURED without the presence half: <hops> left
# page 1 in ga-jq-01 and ga-jq-09. (G10) below is that prohibition over ALL sections, which is also what made it stop being
# vacuous on this fixture.
#   (G8n) the POPULATION arm, read off the LEGACY order, asserting in BOTH directions: this fixture's tail must FIT the
#         stop, carry more than kGuardTailRows rows, and offer a body section after </tail>. The fixture is a SUBTREE
#         (src/infra), because on the whole repo every tail overflows -- the fitting-tail population is empty there, and
#         an arm aimed at the repo root would have been green while asserting nothing.
#   (G8)  the body section is emitted AHEAD of <tail> although the whole tail fits the stop. RED on the unfixed binary by
#         construction -- AF2's size precondition returns before any promotion -- which is the proof this arm's
#         direction admits (a NEW behaviour, not a relaxed comparison).
#   (G9)  the CAP's own guarantee, on the DELIVERED page: page 1 carries a body element AND still carries its first
#         kGuardTailRows tail rows, with row kGuardTailRows inside the stop. This is the FILE rung's bar in code, on the
#         one fixture where this change is what puts it at risk.
#   (G10) the RES floor: no kPromotable section the legacy order DELIVERS on page 1 is deferred in the capped answer, and
#         the RES names ahead of <tail> are the legacy order's. (G10n) states whether this fixture offers a post-tail RES
#         section at all -- where it does not, the prohibition is recorded as untested HERE rather than counted as a pass.
TASK_T="how is a path normalised"
ROOT_T="src/infra"
capat(){  # capat FILE ROOT TASK [extra-args]
    local f="$1" r="$2" t="$3"; shift 3
    "$BIN" "$r" --for="$t" "$@" >"$f" 2>/dev/null
}
capat "$WORK/u_new.xml" "$ROOT_T" "$TASK_T" $OPTIN $WHOLE
capat "$WORK/u_old.xml" "$ROOT_T" "$TASK_T" $LEGACY
capat "$WORK/u_page1.xml" "$ROOT_T" "$TASK_T" $OPTIN
capat "$WORK/u_oldpage1.xml" "$ROOT_T" "$TASK_T"
for f in u_new u_old u_page1 u_oldpage1; do
    [ -s "$WORK/$f.xml" ] || { no "(G8n) $f.xml is empty -- the TL2 arms assert nothing"; echo "FAILURES"; exit 1; }
done
python3 - "$WORK" "$ROOT" <<'PY_TL2'
import re, sys, os
W = sys.argv[1]; STOP = 12000; K = 24; bad = 0
RES     = ("lit", "dotted_strings", "graph_verb", "callers", "selfhooks", "manifest_rows", "listed", "ep", "reexports", "exemplar_family")
BODYCLS = ("fold", "bodies")
def rd(n): return open(os.path.join(W, n), "rb").read().decode("latin-1")
def mask(d): return re.sub(r"<!--.*?-->|<!\[CDATA\[.*?\]\]>", lambda m: " " * len(m.group(0)), d, flags=re.S)
def tops(d):
    """top-level children of <ctx> as (name, begin, end) -- comments and CDATA masked first (the answers carry C++)"""
    m = mask(d); r = re.search(r"<ctx\b[^>]*>", m)
    if r is None: return []
    i = r.end(); end = m.rfind("</ctx>"); out = []; depth = 0; start = 0; name = ""
    for t in re.finditer(r"<(/?)([A-Za-z_][\w-]*)[^>]*?(/?)>", m[i:end]):
        a, b = i + t.start(), i + t.end()
        if t.group(1):
            depth -= 1
            if depth == 0: out.append((name, start, b))
        elif t.group(3):
            if depth == 0: out.append((t.group(2), a, b))
        else:
            if depth == 0: start, name = a, t.group(2)
            depth += 1
    return out
def say(ok, msg):
    global bad
    print("  %s  %s" % ("PASS" if ok else "FAIL", msg)); bad += 0 if ok else 1
def tailrows(d, tb, te): return [q.end() + tb for q in re.finditer(r"<t\b[^>]*/>", mask(d)[tb:te])]
def deferred(d):
    h = re.match(r"<ctx\b[^>]*>", d)
    m = re.search(r'\sdeferred="([^"]*)"', h.group(0) if h else "")
    return m.group(1).split() if m else []

# -- (G8n) THE POPULATION, read off the LEGACY order, in both directions.
old = rd("u_old.xml"); to = tops(old); no_ = [x[0] for x in to]
if "tail" not in no_:
    say(False, "(G8n) the fixture's legacy answer has no <tail> -- the TL2 arms assert nothing")
    sys.exit(1)
oi = no_.index("tail"); otb, ote = to[oi][1], to[oi][2]; orows = tailrows(old, otb, ote)
opost_body = [x[0] for x in to[oi + 1:] if x[0] in BODYCLS]
opost_res  = [x for x in to[oi + 1:] if x[0] in RES]
say(bool(opost_body) and len(orows) > K and ote <= STOP,
    "(G8n) fixture %s: legacy order's tail FITS the stop (</tail> at %d <= %d) with %d rows (> %d) and emits %s after it"
    % ("src/infra", ote, STOP, len(orows), K, ",".join(opost_body) or "NO BODY SECTION"))

# -- (G8) the body section is ahead of <tail> although the whole tail fits. RED on the unfixed binary.
new = rd("u_new.xml"); tn = tops(new); nn = [x[0] for x in tn]
if "tail" not in nn:
    say(False, "(G8) the answer-first document has no <tail>")
else:
    ti = nn.index("tail")
    ahead  = [x[0] for x in tn[:ti] if x[0] in BODYCLS]
    behind = [x[0] for x in tn[ti + 1:] if x[0] in BODYCLS]
    say(bool(ahead), "(G8) a body section is ahead of <tail> on a tail that FITS page 1: ahead=%s behind=%s"
        % (",".join(ahead) or "NONE", ",".join(behind) or "none"))
    rows = tailrows(new, tn[ti][1], tn[ti][2])
    say(len(rows) > K and rows[K - 1] <= STOP,
        "(G9a) tail row %d still ends at %s <= %d with the body ahead of it (tail has %d rows)"
        % (K, rows[K - 1] if len(rows) >= K else "?", STOP, len(rows)))

# -- (G9) THE DELIVERED PAGE: a body element AND the first 24 tail rows, on the same page 1.
p1 = rd("u_page1.xml"); t1 = tops(p1); n1 = [x[0] for x in t1]
onpage = [x for x in t1 if x[0] in BODYCLS]
nbody = sum(len(re.findall(r"<b\b[^>]*>", mask(p1)[x[1]:x[2]])) for x in onpage)
say(nbody > 0, "(G9b) page 1 carries %d body element(s) in %s" % (nbody, ",".join(x[0] for x in onpage) or "no body section"))
if "tail" in n1:
    i1 = n1.index("tail"); r1 = tailrows(p1, t1[i1][1], t1[i1][2])
    say(len(r1) >= K, "(G9c) page 1 still carries its first %d tail rows (%d present)" % (K, len(r1)))
else:
    say(False, "(G9c) page 1 carries no <tail> at all -- the guarantee was displaced whole")

# -- (G10/G10n) THE PAGE-1 FLOOR. The legacy page 1 is the baseline for what a promotion may not push off. TL2 scoped this
# arm to the kPromotable class and it was VACUOUS on this fixture, which offers no post-tail RES section. Ruling 115's
# conjunct (iv) is wider -- "no section the parent's page 1 delivered is deferred" -- and ruling 121 kept that wording
# against the lane whose own mechanism it failed. Widening the arm to every section can only reject more inputs than the
# RES-only arm did (LANE_CONSTRAINTS §4b: check the direction), and it is what makes the arm LIVE here: the fixture
# delivers sections on page 1 even though none of them is RES. The RES subset is still reported, so a RES displacement is
# never merely implied by a wider pass.
oldp1 = rd("u_oldpage1.xml"); tp = tops(oldp1); delivered_all = [x[0] for x in tp]
delivered_res = [n for n in delivered_all if n in RES]
res_new_ahead = [x[0] for x in tn[:nn.index("tail")] if x[0] in RES] if "tail" in nn else []
res_old_ahead = [x[0] for x in to[:oi] if x[0] in RES]
newly_all = [n for n in delivered_all if n in deferred(p1)]
newly_res = [n for n in newly_all if n in RES]
say(bool(delivered_all) and (bool(opost_res) or not delivered_res),
    "(G10n) G10's population on this fixture: the legacy page 1 delivers %d section(s) (%s), so the ALL-sections floor is LIVE "
    "here; post-tail RES sections: %s -- where that is none, the RES HALF is UNTESTED here and is measured on GA1 DEV "
    "ga-jq-05/ga-jq-08 (TL2 READOUT §6). G10 has NO CONTRAST on this fixture either way: MEASURED, the pre-TL2 parent binary "
    "and TL2's own both PASS it here, so its red is the GA1 DEV pair ga-jq-01/ga-jq-09, not this arm (TL3 READOUT §4)"
    % (len(delivered_all), ",".join(delivered_all) or "none", ",".join(x[0] for x in opost_res) or "none"))
say(not newly_all and res_new_ahead == res_old_ahead,
    "(G10) no section the legacy page 1 delivers (%s) is deferred by the promotion (newly deferred: all=%s res=%s), and the RES "
    "order ahead of <tail> is the legacy order's (%s vs %s)"
    % (",".join(delivered_all) or "none", ",".join(newly_all) or "none", ",".join(newly_res) or "none",
       ",".join(res_new_ahead) or "none", ",".join(res_old_ahead) or "none"))

# -- (G11) THE TWO GUARANTEES ARE THE RULING'S. A value pin, read out of the source, asserted in both directions: AF2's RES
# guard stays at 24 (so pass 1, tailSameDirFirst's partition point and the legend clause that discloses it are untouched) and
# ruling 120's BODY guarantee is 12. This is deliberately NOT "the gate reads whatever the constant says": a default that
# moves must redden a gate and force a decision, which is the trap TL2 named when it declined to edit (G4)/(G5b) to match a
# constant it had just lowered. The semantic arms above ((G4)/(G9a)/(G9c)) still assert 24 rows on the DELIVERED page and
# still pass -- the body guarantee is a floor on what may be promoted, not a promise that fewer rows will be served.
src = open(os.path.join(sys.argv[2], "src/foranswerfirst.h"), encoding="utf8").read()
got = dict(re.findall(r"inline constexpr std::size_t\s+(kGuardTailRows\w*)\s*=\s*(\d+)", src))
say(got.get("kGuardTailRows") == "24" and got.get("kGuardTailRowsBody") == "12",
    "(G11) src/foranswerfirst.h pins both guarantees: kGuardTailRows=%s (AF2, frozen, expected 24) and kGuardTailRowsBody=%s "
    "(owner ruling 120, expected 12)" % (got.get("kGuardTailRows", "MISSING"), got.get("kGuardTailRowsBody", "MISSING")))
sys.exit(1 if bad else 0)
PY_TL2
[ $? -eq 0 ] || fail=1

# (SD) TL1 M2 -- SAME-DIRECTORY TAIL LEAD (foranswerfirst.h tailSameDirFirst; lane TL1 PREREG M2, F1's post-hoc P1t lead). Inside
# <tail>, rows 1..24 keep their place; rows past 24 are stably partitioned, rows whose p= directory is the directory of a <sigs> <d>
# row with r <= 5 first. ORDER-ONLY: the answer is a permutation of its RIPWIRE_NO_TAIL_SAMEDIR=1 twin and of --legend=first.
# (SD3) the LEGEND states the order actually served: an answer whose tail is reordered carries the order clause in its document legend,
# and one served in rank order (the RIPWIRE_NO_TAIL_SAMEDIR=1 twin, and a budget that sheds) does not. Red before the clause existed.
TASK_S="legend posture"
unset RIPWIRE_NO_TAIL_SAMEDIR
cap "$WORK/s_new.xml" "$TASK_S" $OPTIN $WHOLE
cap "$WORK/s_bud.xml" "$TASK_S" --token-budget=8000   # sheds part of the tail, keeps > 24 rows
RIPWIRE_NO_TAIL_SAMEDIR=1 cap "$WORK/s_off.xml" "$TASK_S" $OPTIN $WHOLE
cap "$WORK/s_old.xml" "$TASK_S" $LEGACY
python3 - "$WORK" <<'PY_SD'
import re, sys, os
W = sys.argv[1]; bad = 0
def rd(n): return open(os.path.join(W, n), "rb").read().decode("latin-1")
def say(ok, msg):
    global bad
    print("  %s  %s" % ("PASS" if ok else "FAIL", msg)); bad += 0 if ok else 1
def attr(tag, k):
    m = re.search(r' %s="([^"]*)"' % k, tag); return m.group(1) if m else ""
def tail_rows(d):
    i = d.find("<tail"); i = d.find(">", i) + 1; j = d.find("</tail>", i)
    return [m.group(0) for m in re.finditer(r"<([A-Za-z_][\w-]*)\b[^>]*?/>|<([A-Za-z_][\w-]*)\b[^>]*>.*?</\2>", d[i:j], re.S)]
def dirof(p):
    p = re.sub(r":[0-9:-]+$", "", p); return p[:p.rfind("/")] if "/" in p else ""
def heads(d):
    i = d.find("<sigs"); s = d[i:d.find("</sigs>", i)]
    return {dirof(attr(t, "p")) for t in re.findall(r"<d [^>]*>", s) if attr(t, "r").isdigit() and int(attr(t, "r")) <= 5 and attr(t, "p")}
new, off, old = rd("s_new.xml"), rd("s_off.xml"), rd("s_old.xml")
rn, ro = tail_rows(new), tail_rows(off); H = heads(off)
near = lambda r: dirof(attr(r[:r.find(">") + 1], "p")) in H
want = ro[:24] + [r for r in ro[24:] if near(r)] + [r for r in ro[24:] if not near(r)]
fires = len(ro) > 24 and want != ro
say(fires, "(SD0) the fixture FIRES: %d tail rows, %d past row 24 sit in a top-5 sigs directory (%s), and the twin's order differs -- if not, SD is untested" % (len(ro), sum(near(r) for r in ro[24:]), ",".join(sorted(H))))
say(rn[:24] == ro[:24], "(SD1) tail rows 1-24 are the twin's rows 1-24, in place")
say(rn == want, "(SD1) rows past 24: same-directory rows first, each part in the twin's own order")
CLAUSE = "; t order past row 24: files in the directory of a sigs row with r<=5 first, then the rest, each part in the order above"
def legend(d):
    """the document legend: the trailing run of top-level comments after the last row block"""
    body = d[:d.rfind("</ctx>")]; i = len(body)
    while body[:i].endswith("-->"):
        j = body.rfind("<!--", 0, i)
        if j < 0: break
        i = j
    return body[i:]
units = lambda d: sorted(re.findall(r"<[^>]*>|[^<]+", d))
strip = lambda d: d.replace(CLAUSE, "", 1)
estless = lambda d: re.sub(r' est_tokens="\d+"', "", d, count=1)
say(len(strip(new)) - len(off) in range(-8, 9) and units(estless(strip(new))) == units(estless(off)),
    "(SD2) the same rows and blocks as the RIPWIRE_NO_TAIL_SAMEDIR=1 twin, in another tail order, plus the order clause (est_tokens= masked: the clause is priced)")
cut = new.replace(rn[-1], "", 1) if rn else new
say(units(estless(strip(cut))) != units(estless(off)), "(SD2n) dropping one tail row DOES break SD2 -- SD2 can fail")
say(CLAUSE in legend(new) and rn != ro, "(SD3) the reordered answer's document legend states its order (the order clause rides with the tail clause)")
say(CLAUSE not in off and rn != ro, "(SD3) the rank-order twin carries no order clause")
say(not (CLAUSE in legend(strip(new))), "(SD3n) the reordered answer with its clause deleted FAILS the legend arm -- SD3 can fail")
bud = rd("s_bud.xml"); rb = tail_rows(bud); pos = {r: k for k, r in enumerate(ro)}
inrank = all(pos.get(a, -1) < pos.get(b, -1) for a, b in zip(rb, rb[1:]))
say(len(rb) > 24 and (CLAUSE in legend(bud)) == (not inrank),
    "(SD3) a budget that sheds (%d tail rows kept) states the order it serves: clause %s, rows in rank order %s" % (len(rb), "present" if CLAUSE in legend(bud) else "absent", inrank))
sys.exit(1 if bad else 0)
PY_SD
[ $? -eq 0 ] || fail=1

# (CP) P-CALLERS-PROMOTE (2026-11-24, src/foranswerfirst.h smallSubjectCallers): a `callers of X` task's subject --callers
# <graph_verb> whose <callers> bound ONE definition and lists <= kCallersPromoteMaxCount callers goes directly ahead of <tail>.
# LD bisect: ld-cockroach-08's 4-caller block sat on page 3 behind a 16 KB tail. Positive probe: rowBlockOrder (one definition,
# one caller on this tree); negative probe: topLevelBlocks (one definition, well over the cap). Each arm first proves its probe
# offers the shape (CPn / CP2n), so a renamed function or a moved count reddens the arm instead of passing it blind.
CP_MAX="$( sed -n 's/^inline constexpr std::size_t kCallersPromoteMaxCount = \([0-9]*\);.*/\1/p' "$ROOT/src/foranswerfirst.h" )"
# A who-calls question is a LOOKUP, and since LEGEND-FLAG-BUDGET (EXPLORE-CAP-BUILD item 1) a spelled --legend page 1 is held to the
# lookup cap too, which cuts this probe's <tail> off page 1 whole; this arm pins the uncapped order, so the class budget is off for it
# (test/classbudgetcheck.sh (L) pins the capped who-calls page: its subject callers block leads the cut).
RIPWIRE_CLASS_BUDGET=0 "$BIN" . --for="callers of rowBlockOrder" $OPTIN >"$WORK/cp_new.xml" 2>/dev/null
RIPWIRE_CLASS_BUDGET=0 "$BIN" . --for="callers of rowBlockOrder" $LEGACY >"$WORK/cp_old.xml" 2>/dev/null
"$BIN" . --for="callers of topLevelBlocks" $OPTIN $WHOLE >"$WORK/cp_big.xml" 2>/dev/null
python3 - "$WORK" "${CP_MAX:-}" <<'PY_CP'
import os, re, sys
W, cap = sys.argv[1], sys.argv[2]
bad = 0
def say(ok, msg):
    global bad
    print(("  PASS  " if ok else "  FAIL  ") + msg); bad |= (not ok)
rd = lambda n: open(os.path.join(W, n), encoding="utf-8", errors="replace").read()
GV = re.compile(r'<graph_verb endpoints="subject" verb="--callers=[^"]*"[^>]*>(?:<!--.*?-->)*<callers [^>]*\bdefs="(\d+)"[^>]*\bcount="(\d+)"', re.S)   # legacy order: the block's notes sit ahead of <callers>
def shape(d):
    m = GV.search(d); return (m.start(), int(m.group(1)), int(m.group(2))) if m else (-1, 0, 0)
say(cap.isdigit() and int(cap) >= 1, "(CP0) kCallersPromoteMaxCount read out of src/foranswerfirst.h: %r" % cap)
cap = int(cap) if cap.isdigit() else 0
new, old, big = rd("cp_new.xml"), rd("cp_old.xml"), rd("cp_big.xml")
at, defs, n = shape(new); oat, _, _ = shape(old)
say(at >= 0 and defs == 1 and 1 <= n <= cap and new.find("<tail") > 0 and oat > old.find("</tail>") > 0,
    "(CPn) the positive probe offers the shape: subject --callers block defs=%d count=%d (cap %d), behind </tail> in the legacy order (at %d, </tail> at %d)" % (defs, n, cap, oat, old.find("</tail>")))
say(0 <= at < new.find("<tail"), "(CP1) the small subject callers block is emitted ahead of <tail> on the default page 1 (block at %d, <tail> at %d)" % (at, new.find("<tail")))
bat, bdefs, bn = shape(big)
say(bat >= 0 and bdefs == 1 and bn > cap, "(CP2n) the negative probe offers the shape over the cap: defs=%d count=%d (cap %d)" % (bdefs, bn, cap))
say(bat > big.find("</tail>") > 0, "(CP2) a caller list over the cap does NOT move: block at %d, </tail> at %d" % (bat, big.find("</tail>")))
sys.exit(1 if bad else 0)
PY_CP
[ $? -eq 0 ] || fail=1

if [ "$fail" -ne 0 ]; then echo "foranswerfirstcheck: FAILURES"; exit 1; fi
echo "foranswerfirstcheck: ALL PASS"
