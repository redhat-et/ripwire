#!/usr/bin/env bash
# coveragegroupscheck.sh — COVERAGE-GROUPS: --pack-task's sufficiency is a property of the SET, not of the top-K.
#
# THE DEFECT. --pack-task ranked symbols and filled the token budget until it was full, then stopped. "The budget ran
# out" was the only stopping rule, so a bundle could be handed to an agent with the edit site and nothing to wire it
# into: no caller, no test that reaches it, no sight of the constant it reads. Nothing in the answer said which of
# those were missing, so a caller could not tell a bundle that carried the whole requirement set from one that had
# simply run out of room.
#
# THE RULE THIS GATE PINS. Four requirement groups the task's shape implies:
#   site     — the ranked subject itself (a signature row or its served body)
#   callers  — its 1-hop callers
#   tests    — a test that reaches it
#   reads    — the non-local data definitions (constants, globals, #define values) its body reads or writes
# The bundle fills by group coverage — every group with rows gets at least one before the tail spends the leftovers —
# and the root DISCLOSES the verdict: coverage= lists the groups a row rides for, complete=1 iff all four do, and
# three present-only siblings say why each missing group is missing. THE THREE REASONS ARE NOT INTERCHANGEABLE:
#   coverage_none=      ripwire looked and nothing qualified   ("none found", never "none exists")
#   coverage_unindexed= ripwire CANNOT compute that group here (the subject's language has no read/write capture:
#                       countfloor.h kValueUsesArmed is C++, ObjC and Python only — a Go `const` read is in no index,
#                       so "none found" there would be the confident, wrong zero CONTRIBUTING #3 forbids)
#   coverage_cut=       rows exist and the budget could not seat even one
# The four buckets PARTITION the four groups: coverage ∪ none ∪ unindexed ∪ cut is always exactly the four, with no
# group in two buckets. Arm 5 checks that invariant on every answer this gate produces, which is what makes the
# "never none when merely unseen" claim checkable rather than a promise in prose.
#
# RED-FIRST. Arms 1, 2, 3, 4, 6, 7, 8, 9, 10 fail on a binary without the feature (no coverage=, no complete=, no
# <reads>, no legend clause). Arms 5 and 11 (the partition invariant and well-formedness) hold on any binary that
# emits the attributes at all — they guard the shape, they do not prove the feature; arm 5 is made non-vacuous by
# requiring the attribute it partitions. Arm 3's prohibition ("reads is never reported none-found for Go") is paired
# with its positive half in the SAME condition: Go's reads must be in coverage_unindexed AND Go's callers/tests must
# still be covered, so the arm cannot pass on a binary that simply omits every coverage attribute.
#
# Arms:
#   1. C++ subject with a caller, a reaching test and a constant it reads: coverage lists all four groups, complete="1"
#   2. the <reads> element carries the constant it reads (t=var dir=r) with its declaration p= and an at= site in
#      the key body — AND the same body's two object-like #define reads, which the symbol index mints no
#      definition for, are counted on the root as reads_unnamed="2" rather than silently lost
#  6b. a SQUEEZED bundle names the groups it could not seat (coverage_cut=) with complete="0", instead of looking
#      complete because the budget ran out — and every group it names really has rows and really shows none
#  2b. a Python subject exercises dir= in both directions: a module constant (dir=r) and a written module
#      global (dir=rw). Python mints every module-level binding, so it is the language where this group is whole
#   3. THE HONESTY ARM — a Go subject (caller + reaching test + a package-level const it reads): reads lands in
#      coverage_unindexed=, NEVER in coverage_none=, and no <reads> element claims a measured zero
#   4. a C++ subject that reads no non-local data at all: reads lands in coverage_none= (ripwire looked), and
#      coverage_unindexed= does not name it — the two states are distinguished, not collapsed
#   5. the partition invariant on every answer above: the four buckets cover the four groups exactly once, and
#      complete="1" iff coverage= lists all four
#   6. THE FILL RULE — on a budget ladder, every group whose rows exist is seated: no answer shows a group with
#      total>0 and shown=0 while the tail still printed rows; complete= never falls as the budget grows
#   7. the JSON twin carries the same verdict ("coverage":[...], "complete":true/false)
#   8. the full legend defines coverage=, complete=, coverage_none=, coverage_unindexed=, coverage_cut= and the
#      <reads> row keys
#   9. the compact legend defines them too (G4: every attribute a default answer emits is defined in that answer)
#  10. deterministic: two runs, byte-identical, compact and full
#  11. every answer above is well-formed XML
#
# Usage: test/coveragegroupscheck.sh [BIN]   (default build/ripwire)
# Exits non-zero on any failure. Does NOT edit regression.sh (its caller does, per CONTRIBUTING §1).
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "xmllint required"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "coveragegroupscheck: BIN=$BIN"

TMP="$( mktemp -d )"
trap '[ -n "${KEEP:-}" ] || rm -rf "$TMP"' EXIT
CPP="$TMP/cpp"; GO="$TMP/go"; BARE="$TMP/bare"; OUT="$TMP/out"
mkdir -p "$CPP" "$GO" "$BARE" "$OUT"

# ── fixture 1 (C++): resizeWidgetFrame has two callers, one reaching test, and reads two data definitions ───────
cat > "$CPP/widget.h" <<'EOF'
#pragma once
#define WIDGET_MAX_FRAMES 64
inline constexpr int kWidgetRetryLimit = 7;
EOF
cat > "$CPP/widget.cpp" <<'EOF'
#include "widget.h"

int resizeWidgetFrame( int width )
{
    if( width > kWidgetRetryLimit )
    {
        return width - kWidgetRetryLimit;
    }
    if( width > WIDGET_MAX_FRAMES )
    {
        return WIDGET_MAX_FRAMES;
    }
    return width + 1;
}

int driveWidgetFrame( int w )
{
    return resizeWidgetFrame( w ) + resizeWidgetFrame( w + 1 );
}
EOF
cat > "$CPP/test_widget.cpp" <<'EOF'
#include "widget.h"
int resizeWidgetFrame( int width );
int main()
{
    return resizeWidgetFrame( 3 ) == 4 ? 0 : 1;
}
EOF

# ── fixture 2 (Go): the SAME shape, in a language whose read/write sites no index carries ───────────────────────
cat > "$GO/widget.go" <<'EOF'
package widget

const WidgetRetryLimit = 7

var widgetCalls = 0

func ResizeWidgetFrame(width int) int {
	widgetCalls = widgetCalls + 1
	if width > WidgetRetryLimit {
		return width - WidgetRetryLimit
	}
	return width + 1
}

func DriveWidgetFrame(w int) int {
	return ResizeWidgetFrame(w) + ResizeWidgetFrame(w+1)
}
EOF
cat > "$GO/widget_test.go" <<'EOF'
package widget

import "testing"

func TestResizeWidgetFrame(t *testing.T) {
	if ResizeWidgetFrame(3) != 4 {
		t.Fatal("bad")
	}
}
EOF

# ── fixture 3 (C++): a subject that reads NO non-local data — the genuine none-found for the reads group ────────
cat > "$BARE/plain.cpp" <<'EOF'
int scalePlainBox( int width )
{
    if( width > 3 )
    {
        return width - 3;
    }
    return width + 1;
}

int drivePlainBox( int w )
{
    return scalePlainBox( w ) + scalePlainBox( w + 1 );
}
EOF
cat > "$BARE/test_plain.cpp" <<'EOF'
int scalePlainBox( int width );
int main()
{
    return scalePlainBox( 3 ) == 4 ? 0 : 1;
}
EOF

CPPTASK='resize `resizeWidgetFrame` in widget.cpp'
PYTASK='resize `resize_frame` in m.py'
GOTASK='resize `ResizeWidgetFrame` in widget.go'
BARETASK='scale `scalePlainBox` in plain.cpp'

run(){ # run DIR TASK OUTFILE [extra flags...]
    local dir="$1" task="$2" outf="$3"; shift 3
    "$BIN" "$dir" --pack-task="$task" "$@" > "$outf" 2>/dev/null
}

attr(){ python3 - "$1" "$2" <<'PY'
import re,sys
doc=open(sys.argv[1],encoding='utf-8',errors='replace').read()
m=re.search(r'<ctx\b[^>]*>',doc)
head=m.group(0) if m else ''
a=re.search(r'\b%s="([^"]*)"'%re.escape(sys.argv[2]),head)
print(a.group(1) if a else '\x00ABSENT')
PY
}

run "$CPP"  "$CPPTASK"  "$OUT/cpp.xml"  --legend=compact
run "$CPP"  "$CPPTASK"  "$OUT/cppfull.xml" --legend=full
run "$GO"   "$GOTASK"   "$OUT/go.xml"   --legend=compact
run "$BARE" "$BARETASK" "$OUT/bare.xml" --legend=compact

# ── oracle: the fixtures are what the arms claim ───────────────────────────────────────────────────────────────
# C++ reads ARE in the index (role=read sites exist); Go reads are NOT (unindexed_roles= rides, count="0").
cppuses="$( "$BIN" "$CPP" --uses=kWidgetRetryLimit --legend=compact 2>/dev/null )"
gouses="$(  "$BIN" "$GO"  --uses=WidgetRetryLimit  --legend=compact 2>/dev/null )"
case "$cppuses" in *'role="read"'*) : ;; *) no "oracle: the C++ fixture has no role=\"read\" use site — the fixture, not the feature, is wrong"; esac
case "$gouses" in *'unindexed_roles='*) : ;; *) no "oracle: the Go fixture does not report unindexed_roles= — the ceiling this gate is about has moved"; esac

# ── arm 1 — every group covered, complete="1" ──────────────────────────────────────────────────────────────────
cov="$( attr "$OUT/cpp.xml" coverage )"
cmp1="$( attr "$OUT/cpp.xml" complete )"
missing=''
for gname in site callers tests reads; do
    case ",$cov," in *",$gname,"*) : ;; *) missing="$missing $gname";; esac
done
if [ -z "$missing" ] && [ "$cmp1" = "1" ]; then
    ok "arm 1: C++ bundle covers all four groups (coverage=\"$cov\" complete=\"1\")"
else
    no "arm 1: coverage=\"$cov\" complete=\"$cmp1\" — groups not covered:${missing:- none}"
fi

# ── arm 2 — the <reads> rows: the two data definitions, with direction and an own-body site ────────────────────
reads_el="$( python3 - "$OUT/cpp.xml" <<'PY'
import re,sys
doc=open(sys.argv[1],encoding='utf-8',errors='replace').read()
m=re.search(r'<reads\b.*?</reads>',doc,re.S)
print(m.group(0) if m else '')
PY
)"
if [ -n "$reads_el" ]; then
    arm2=1
    python3 - "$reads_el" <<'PY' || arm2=0
import re,sys
el=sys.argv[1]
rows={}
for row in re.findall(r'<v\b[^>]*/>',el):
    n=re.search(r'\bn="([^"]*)"',row); d=re.search(r'\bdir="([^"]*)"',row)
    at=re.search(r'\bat="([^"]*)"',row); p=re.search(r'\bp="([^"]*)"',row)
    t=re.search(r'\bt="([^"]*)"',row)
    if not (n and d and at and p and t): sys.exit('a <v> row is missing t=/n=/p=/dir=/at=: '+row)
    rows[n.group(1)]=(t.group(1),d.group(1),at.group(1),p.group(1))
if 'kWidgetRetryLimit' not in rows: sys.exit('no row for the constant kWidgetRetryLimit: %r'%list(rows))
t,d,at,p=rows['kWidgetRetryLimit']
if t!='var': sys.exit('kWidgetRetryLimit t=%s, expected var'%t)
if d!='r':   sys.exit('kWidgetRetryLimit dir=%s, expected r (a constant is read, never written)'%d)
if not at.startswith('widget.cpp:'): sys.exit('at=%s is not a site in the key body'%at)
if not p.startswith('widget.h:'):    sys.exit('p=%s is not its declaration'%p)
PY
    # THE FLOOR, in the SAME arm so it cannot be dropped: the same body reads WIDGET_MAX_FRAMES twice, an
    # object-like #define the index mints no definition for, so those two sites are COUNTED rather than
    # silently lost. Without reads_unnamed= a body that reads only such names would answer "none found".
    un="$( attr "$OUT/cpp.xml" reads_unnamed )"
    if [ "$un" != "2" ]; then
        arm2=0; no "arm 2: reads_unnamed=\"$un\", expected 2 — read sites with no nameable definition must be counted, not dropped"
    fi
    [ "$arm2" = 1 ] && ok "arm 2: <reads> carries the constant with t=/dir=/p=/at=, and reads_unnamed= counts the sites it cannot name"
else
    no "arm 2: no <reads> element in the C++ bundle"
fi

# ── arm 2b — a Python subject: a module constant (dir=r) AND a written module global (dir=rw). Python mints
#    every module-level binding as a definition, so this is the one language where the group's intent is served
#    whole, and the arm exists so the dir= vocabulary is exercised in both directions by real code.
mkdir -p "$TMP/py"
cat > "$TMP/py/m.py" <<'EOF'
RETRY_LIMIT = 7
counter = 0

def resize_frame(width):
    global counter
    counter = counter + 1
    if width > RETRY_LIMIT:
        return width - RETRY_LIMIT
    return width + 1

def drive_frame(w):
    return resize_frame(w) + resize_frame(w + 1)
EOF
cat > "$TMP/py/test_m.py" <<'EOF'
from m import resize_frame

def test_resize_frame():
    assert resize_frame(3) == 4
EOF
run "$TMP/py" "$PYTASK" "$OUT/py.xml" --legend=compact
arm2b=1
python3 - "$OUT/py.xml" <<'PY' || arm2b=0
import re,sys
doc=open(sys.argv[1],encoding='utf-8',errors='replace').read()
m=re.search(r'<reads\b.*?</reads>',doc,re.S)
if not m: sys.exit('no <reads> element in the Python bundle')
rows={}
for row in re.findall(r'<v\b[^>]*/>',m.group(0)):
    n=re.search(r'\bn="([^"]*)"',row); d=re.search(r'\bdir="([^"]*)"',row)
    rows[n.group(1)]=d.group(1)
for want,dirn in (('RETRY_LIMIT','r'),('counter','rw')):
    if rows.get(want)!=dirn:
        sys.exit('%s dir=%r, expected %r (rows: %r)'%(want,rows.get(want),dirn,rows))
PY
[ "$arm2b" = 1 ] && ok "arm 2b: a Python subject reports its constant dir=r and its written module global dir=rw"

# ── arm 3 — THE HONESTY ARM: Go's reads group is UNINDEXED, never none-found ──────────────────────────────────
gcov="$( attr "$OUT/go.xml" coverage )"
gnone="$( attr "$OUT/go.xml" coverage_none )"
gunx="$( attr "$OUT/go.xml" coverage_unindexed )"
arm3=1
# the POSITIVE half, in the same condition: the Go bundle must really cover the groups it CAN compute, so this
# arm cannot pass on a binary that emits no coverage attribute at all.
case ",$gcov," in *",site,"*) : ;; *) arm3=0; no "arm 3: Go bundle does not cover 'site' (coverage=\"$gcov\") — the prohibition below would be vacuous";; esac
case ",$gcov," in *",callers,"*) : ;; *) arm3=0; no "arm 3: Go bundle does not cover 'callers' (coverage=\"$gcov\")";; esac
case ",$gunx," in *",reads,"*) : ;; *) arm3=0; no "arm 3: Go's reads group is not in coverage_unindexed=\"$gunx\" — a group ripwire cannot compute must say so";; esac
case ",$gnone," in *",reads,"*) arm3=0; no "arm 3: Go's reads group is reported in coverage_none=\"$gnone\" — that claims a measured zero where nothing was measured";; *) : ;; esac
case "$( cat "$OUT/go.xml" )" in *'<reads'*) arm3=0; no "arm 3: the Go bundle emits a <reads> element — an unindexed group must not print a shown=\"0\" that reads as a measured zero";; *) : ;; esac
[ "$arm3" = 1 ] && ok "arm 3: Go reads = coverage_unindexed (not none-found), callers/site still covered"

# ── arm 4 — a genuine none-found, distinguished from the unindexed one ────────────────────────────────────────
bnone="$( attr "$OUT/bare.xml" coverage_none )"
bunx="$( attr "$OUT/bare.xml" coverage_unindexed )"
arm4=1
case ",$bnone," in *",reads,"*) : ;; *) arm4=0; no "arm 4: a C++ subject reading no non-local data does not report reads in coverage_none=\"$bnone\"";; esac
case ",$bunx," in *",reads,"*) arm4=0; no "arm 4: C++ reads reported as coverage_unindexed=\"$bunx\" — the index DOES carry C++ reads";; *) : ;; esac
[ "$arm4" = 1 ] && ok "arm 4: C++ with no data reads = coverage_none (looked, found nothing), not unindexed"

# ── arm 5 — the four buckets PARTITION the four groups, and complete= agrees with coverage= ───────────────────
arm5=1
for f in "$OUT/cpp.xml" "$OUT/cppfull.xml" "$OUT/go.xml" "$OUT/bare.xml" "$OUT/py.xml"; do
    python3 - "$f" <<'PY' || arm5=0
import re,sys
doc=open(sys.argv[1],encoding='utf-8',errors='replace').read()
head=re.search(r'<ctx\b[^>]*>',doc)
if not head: sys.exit('%s: no <ctx> root'%sys.argv[1])
head=head.group(0)
def items(name):
    m=re.search(r'\b%s="([^"]*)"'%name,head)
    if not m: return []
    return [x for x in m.group(1).split(',') if x]
cov=items('coverage')
if 'coverage' not in head: sys.exit('%s: no coverage= on the root'%sys.argv[1])
buckets=cov+items('coverage_none')+items('coverage_unindexed')+items('coverage_cut')
groups=['site','callers','tests','reads']
if sorted(buckets)!=sorted(groups):
    sys.exit('%s: the four buckets do not partition the groups: %r'%(sys.argv[1],buckets))
comp=re.search(r'\bcomplete="([01])"',head)
if not comp: sys.exit('%s: no complete= on the root'%sys.argv[1])
want='1' if len(cov)==len(groups) else '0'
if comp.group(1)!=want:
    sys.exit('%s: complete="%s" but coverage lists %d of %d groups'%(sys.argv[1],comp.group(1),len(cov),len(groups)))
PY
done
[ "$arm5" = 1 ] && ok "arm 5: coverage/none/unindexed/cut partition the four groups; complete= agrees with coverage="

# ── arm 6 — THE FILL RULE: a group with rows is seated before the tail spends the leftovers ──────────────────
arm6=1
prev_complete=-1
for tb in 600 900 1200 1600 2200 3000 6000 12000; do
    run "$CPP" "$CPPTASK" "$OUT/lad.xml" --legend=compact --token-budget="$tb"
    python3 - "$OUT/lad.xml" "$tb" <<'PY' || arm6=0
import re,sys
doc=open(sys.argv[1],encoding='utf-8',errors='replace').read(); tb=sys.argv[2]
tail=re.search(r'<tail\b[^>]*>',doc)
tailrows=int(re.search(r'\bshown="(\d+)"',tail.group(0)).group(1)) if tail and re.search(r'\bshown="(\d+)"',tail.group(0)) else 0
for tag in ('callers','tests','reads'):
    m=re.search(r'<%s\b[^>]*>'%tag,doc)
    if not m: continue
    s=re.search(r'\bshown="(\d+)"',m.group(0)); t=re.search(r'\btotal="(\d+)"',m.group(0))
    if not (s and t): continue
    if int(t.group(1))>0 and int(s.group(1))==0 and tailrows>0:
        sys.exit('budget=%s: <%s total=%s shown=0> while the tail printed %d rows — the group floor did not fill'%(tb,tag,t.group(1),tailrows))
PY
    c="$( attr "$OUT/lad.xml" complete )"
    if [ "$prev_complete" = "1" ] && [ "$c" != "1" ]; then
        arm6=0; no "arm 6: complete= fell from 1 to \"$c\" at budget=$tb (a bigger budget made the bundle less complete)"
    fi
    prev_complete="$c"
    xmllint --noout "$OUT/lad.xml" 2>/dev/null || { arm6=0; no "arm 6: budget=$tb produced malformed XML"; }
done
[ "$arm6" = 1 ] && ok "arm 6: no group with rows is left unseated while the tail prints; complete= is monotone in the budget"

# ── arm 6b — THE FILL RULE, red-first. Arm 6 is an invariant and an unfixed binary can satisfy it by serving
#    nothing anywhere; this arm asserts the floor POSITIVELY: somewhere on the ladder a requirement group is
#    still CAPPED (its share could not hold the whole section) and yet carries its FIRST row, which is only
#    possible if the group's first row was floored ahead of the ranking's overspend and the tail's leftovers.
#    MEASURED on this fixture at --token-budget=1200: the pre-fix binary emits no <callers> element at all
#    (0 of 2) while <sigs> shows 4 rows, and the fixed binary serves callers shown="1" total="2". No budget is
#    pinned — the claim is over the sweep, so a fixture whose cliff moves still exercises the rule.
# THE FIXTURE this arm needs is not fixture 1: with five ranked symbols nothing is ever squeezed. Fixture 1 plus
# 28 decoys whose names carry the task's words gives the ranking enough real content to crowd the sections after
# it — the shape packtaskquotacheck's own fixture uses, and for the same reason.
BIGC="$TMP/bigc"; mkdir -p "$BIGC"
cp "$CPP/widget.h" "$CPP/widget.cpp" "$CPP/test_widget.cpp" "$BIGC/"
{
    printf '#include "widget.h"\n\n'
    i=1
    while [ "$i" -le 28 ]; do
        printf 'int resizeWidgetFrameVariantNumber%02d( int widgetFrameWidth, int widgetFrameHeight, int widgetFrameDepth )\n{\n    if( widgetFrameWidth > kWidgetRetryLimit ) { return widgetFrameWidth - %d; }\n    return widgetFrameHeight + widgetFrameDepth + %d;\n}\n\n' "$i" "$i" "$i"
        i=$(( i + 1 ))
    done
} > "$BIGC/decoys.cpp"

arm6b=0
cutstate(){ python3 - "$1" <<'PY'
import re,sys
doc=open(sys.argv[1],encoding='utf-8',errors='replace').read()
head=re.search(r'<ctx\b[^>]*>',doc)
if not head: sys.exit('no <ctx> root')
head=head.group(0)
def items(name):
    m=re.search(r'\b%s="([^"]*)"'%name,head)
    return [x for x in m.group(1).split(',') if x] if m else []
cut=items('coverage_cut')
comp=re.search(r'\bcomplete="([01])"',head)
if not cut: sys.exit(1)                      # this budget seated everything that has rows
if comp.group(1)!='0': sys.exit('coverage_cut=%r beside complete="1"'%cut)
# every group named in coverage_cut= must really have rows it could not seat: its element is absent or shown=0
for g in cut:
    tag={'callers':'callers','tests':'tests','reads':'reads','site':'bodies'}[g]
    el=None
    for m in re.findall(r'<%s\b[^>]*>'%tag,doc):
        if 'shown=' in m: el=m
    if el is not None and int(re.search(r'\bshown="(\d+)"',el).group(1))>0:
        sys.exit('%s is in coverage_cut= but its element shows rows: %s'%(g,el))
print(','.join(cut))
PY
}
for tb in 900 1200 1500 1800 2100; do
    run "$BIGC" "$CPPTASK" "$OUT/cut2.xml" --legend=compact --token-budget="$tb"
    if cut="$( cutstate "$OUT/cut2.xml" )"; then arm6b=1; fired="budget=$tb coverage_cut=\"$cut\""; break; fi
done
if [ "$arm6b" = 1 ]; then
    ok "arm 6b: a squeezed bundle says which groups the budget could not seat instead of looking complete ($fired)"
else
    no "arm 6b: no budget in 900..2100 produced a coverage_cut= group on the ranking-heavy fixture — the squeeze this arm needs has moved, or an unseated group is being reported as something other than cut"
fi

# ── arm 7 — the JSON twin reports the same verdict ────────────────────────────────────────────────────────────
run "$CPP" "$CPPTASK" "$OUT/cpp.json" --json
run "$GO"  "$GOTASK"  "$OUT/go.json"  --json
arm7=1
python3 - "$OUT/cpp.json" "$OUT/go.json" <<'PY' || arm7=0
import json,sys
cpp=json.load(open(sys.argv[1])); go=json.load(open(sys.argv[2]))
if sorted(cpp.get('coverage',[]))!=['callers','reads','site','tests']:
    sys.exit('the C++ JSON twin reports coverage=%r'%cpp.get('coverage'))
if cpp.get('complete') is not True:
    sys.exit('the C++ JSON twin reports complete=%r'%cpp.get('complete'))
if 'reads' not in go.get('coverage_unindexed',[]):
    sys.exit('the Go JSON twin does not report reads as unindexed: %r'%go.get('coverage_unindexed'))
if 'reads' in go.get('coverage_none',[]):
    sys.exit('the Go JSON twin reports reads as none-found: %r'%go.get('coverage_none'))
if go.get('complete') is not False:
    sys.exit('the Go JSON twin reports complete=%r with a group it cannot compute'%go.get('complete'))
PY
[ "$arm7" = 1 ] && ok "arm 7: the --json twin carries the same coverage verdict as the XML"

# ── arm 8 — the full legend defines every coverage attribute and the <reads> row keys ────────────────────────
arm8=1
full="$( cat "$OUT/cppfull.xml" )"
for needle in 'coverage=' 'complete=' 'coverage_none=' 'coverage_unindexed=' 'coverage_cut=' '<reads'; do
    case "$full" in *"$needle"*) : ;; *) arm8=0; no "arm 8: the full legend never mentions $needle";; esac
done
# The distinction this whole card rests on, stated in prose — on an answer that CARRIES a reason list, since the
# reason clause is rows-gated and a complete bundle is right not to pay for it.
run "$BARE" "$BARETASK" "$OUT/barefull.xml" --legend=full
barefull="$( cat "$OUT/barefull.xml" )"
case "$barefull" in *'none found'*) : ;; *) arm8=0; no "arm 8: the full legend of a bundle carrying coverage_none= does not say a missing group reads 'none found'";; esac
case "$barefull" in *'no zero was measured'*) : ;; *) arm8=0; no "arm 8: the full legend does not distinguish coverage_unindexed= as a group where no zero was measured";; esac
[ "$arm8" = 1 ] && ok "arm 8: the full legend defines coverage=/complete=/none/unindexed/cut and <reads>"

# ── arm 9 — the compact legend defines them too (G4), each on an answer that CARRIES it ─────────────────────
#    Three of the five are present-only, so they ride only the answer that emits them: asking a complete C++
#    bundle to define coverage_none= would be asking it to define an attribute it is right not to carry. The
#    pairing is the arm: coverage=/complete= on every root, each reason list on the document that reports it.
arm9=1
legend_of(){ python3 - "$1" <<'PY'
import re,sys
doc=open(sys.argv[1],encoding='utf-8',errors='replace').read()
print(' '.join(re.findall(r'<!--(.*?)-->',doc,re.S)))
PY
}
# a squeezed bundle, so coverage_cut= is a document that exists rather than a hypothetical
run "$CPP" "$CPPTASK" "$OUT/cut.xml" --legend=compact --token-budget=600
cutattr="$( attr "$OUT/cut.xml" coverage_cut )"
for pair in "cpp.xml|coverage=" "cpp.xml|complete=" "bare.xml|coverage_none=" "go.xml|coverage_unindexed=" "cpp.xml|reads_unnamed=" "py.xml|dir="; do
    f="${pair%%|*}"; needle="${pair#*|}"
    lg="$( legend_of "$OUT/$f" )"
    case "$lg" in *"$needle"*) : ;; *) arm9=0; no "arm 9: the COMPACT legend of $f never defines $needle (G4: an attribute a default answer emits must be defined in it)";; esac
done
if [ "$cutattr" = "$( printf '\000ABSENT' )" ] || [ -z "$cutattr" ]; then
    no "arm 9: --token-budget=600 seated every group, so coverage_cut= was never exercised — the squeeze this arm needs has moved"
    arm9=0
else
    lg="$( legend_of "$OUT/cut.xml" )"
    case "$lg" in *'coverage_cut='*) : ;; *) arm9=0; no "arm 9: a bundle carrying coverage_cut=\"$cutattr\" does not define it in its compact legend";; esac
fi
case "$( legend_of "$OUT/cpp.xml" )" in *'reads'*) : ;; *) arm9=0; no "arm 9: the compact legend never defines the <reads> section";; esac
[ "$arm9" = 1 ] && ok "arm 9: every coverage attribute is defined in the compact legend of an answer that emits it"

# ── arm 10 — determinism ────────────────────────────────────────────────────────────────────────────────────
arm10=1
for post in compact full; do
    for dir_task in "$CPP|$CPPTASK" "$GO|$GOTASK" "$BARE|$BARETASK" "$TMP/py|$PYTASK"; do
        d="${dir_task%%|*}"; t="${dir_task#*|}"
        run "$d" "$t" "$OUT/d1" --legend="$post"
        run "$d" "$t" "$OUT/d2" --legend="$post"
        cmp -s "$OUT/d1" "$OUT/d2" || { arm10=0; no "arm 10: two runs differ ($post, $d)"; }
    done
done
[ "$arm10" = 1 ] && ok "arm 10: two runs are byte-identical in both legend postures"

# ── arm 11 — well-formedness ────────────────────────────────────────────────────────────────────────────────
arm11=1
for f in "$OUT/cpp.xml" "$OUT/cppfull.xml" "$OUT/go.xml" "$OUT/bare.xml" "$OUT/py.xml"; do
    xmllint --noout "$f" 2>/dev/null || { arm11=0; no "arm 11: $f is not well-formed XML"; }
done
[ "$arm11" = 1 ] && ok "arm 11: every answer is well-formed XML"

[ "$fail" = 0 ] && echo "coveragegroupscheck: ALL PASS" || echo "coveragegroupscheck: FAILURES"
exit "$fail"
