#!/usr/bin/env bash
# truncvocabcheck.sh — the gate for §P8's "Vocabulary" bullet 1: ONE truncation vocabulary across the whole
# tool, so a caller that can read "were rows dropped?" out of one verb can read it out of every verb.
#
# The audit counted SIX spellings for the same fact: shown=+capped= (the target); +hits_capped= (the floor
# marker); shown_<thing>= with no capped= at all (--communities, --graph-query); BOTH conventions in one
# element (--seams); the six-attribute paging block (--lint, now shared via src/pageview.h); and
# payload="capped", a STRING ENUM on --for's <sigs> that only string-matching could read. --abi added a
# seventh hazard the audit did not name: capped= holding a dropped-row COUNT, so `capped="12"` and
# `capped="1"` meant unrelated things under one attribute name.
#
# The convention is stated ONCE, in src/pageview.h under "THE TRUNCATION VOCABULARY". This gate is its
# executable half; every emitter comment points at that block rather than restating it. If you are adding a
# verb that can truncate, you satisfy this gate by following rules 1-3 there — you do not need to edit it.
#
# Asserts:
#   (A) UNIVERSAL SWEEP over ~20 verbs' real output, parsed as XML (so CDATA bodies can never be mistaken
#       for markup): every element carrying shown= carries capped="0|1"; every shown_<noun>= carries
#       <noun>_capped="0|1"; EVERY capped-family attribute in the tool is the 0|1 boolean and never a count;
#       and payload= appears nowhere. This is the check that makes the vocabulary a property of the TOOL
#       rather than of the verbs someone remembered to list.
#   (B) TRUNCATED case, per verb: the total + shown= + capped="1" are all present, and shown= equals the
#       number of rows actually emitted — the disclosure has to be arithmetic, not decoration.
#   (C) UNTRUNCATED case, per verb: capped="0". The bit is present-and-zero, never absent: "no capped
#       attribute" must never be something a caller has to interpret. (The FLOOR markers of rule 4 —
#       hits_capped=/findings_capped= — are the documented exception: absent there means "not a floor", as
#       --lint's §P0.2 legend promises. They are still 0|1 when present, which (A) enforces.)
#   (D) the three retired spellings are GONE: payload="capped", shown_seam_pairs=, and capped-as-a-count.
#   (E) §B8.3 — THE NAMED ROSTER, which exists because (A) has a structural blind spot: its rules are all
#       "if shown= then …", so an element that emits NOTHING is invisible to it. <bodies> carried no
#       attributes at all for several rounds and (A) could not see it; four pack-task sections spelled
#       their KEPT count `count=` — a TOTAL spelling under rule 2 — and (A) could not see that either. The
#       five budgeted SECTION elements are therefore named here, and each must be seen at least once (an
#       element nobody captured is an element nobody checked).
#   (F2) the same blind spot one level out: arm (F) judges whatever the sweep happened to CAP, and for
#       --abi that was a property of the checkout, never of the gate — the 12-listed-rows-per-ref cap
#       needs a branch that authored 13 differing structs, which no fresh clone has. So CI only ever saw
#       --abi's untruncated shape, while a long-lived checkout answered `<abi capped="1" dropped="142">`
#       and `<ref capped="1">` with no total= on either. (F2) BUILDS the capped state (ABICORP, two
#       commits) so the truncated shape is asserted on every run and not only on a developer's tree.
#
# Usage:
#   test/truncvocabcheck.sh
#   RIPWIRE_BIN=asan/ripwire test/truncvocabcheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
# The ABICORP fixture below builds a throwaway git repository, so the ambient git and agent-home
# environment has to be cleared FIRST — `git -C DIR` does not override GIT_DIR (test/lib/clean-env.sh;
# test/gitenvhermeticcheck.sh arm (D) sweeps for a gate that builds a repo without this line).
. "$ROOT/test/lib/clean-env.sh"
# FMT2 (ROWLINES + RANKSEQ, src/forrowlines.h): the default answer-first --for answer serves its <sigs>/<tail> rows as text lines in
# one CDATA (lossless; test/rowlinescheck.sh pins it: (L1) decodes the answer back to this element form byte for byte). This gate
# reads those rows as elements for another rule, so the line form is off here.
export RIPWIRE_NO_ROWLINES=1
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" truncvocabcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "truncvocabcheck: python3 required"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "truncvocabcheck: git required (the --abi capped fixture is a built repository)"; exit 2; }

echo "truncvocabcheck: BIN=$BIN"

# ---------------------------------------------------------------------------------------------------
# corpora. BIG = this repo's own src/ (every row cap engages: 207 communities, 1399 fns, a 100+ blast
# radius). TINY = a two-symbol tree small enough that NOTHING can be capped, which is the only way to
# test the untruncated half — a cap that is never exercised proves capped="0" is reachable, and a cap
# that is always exercised proves capped="1" is not a constant.
# ---------------------------------------------------------------------------------------------------
BIG="$ROOT/src"
TINY="$TMP/tiny"
mkdir -p "$TINY"
cat > "$TINY/a.c" <<'EOF'
int leafOne( int x ) { return x + 1; }
int rootOne( int x ) { return leafOne( x ) + 1; }
EOF

# ---------------------------------------------------------------------------------------------------
# ABICORP — the --abi CAPPED FIXTURE (2026-11-30). --abi's per-ref display cap is 12 LISTED rows, and a
# fresh clone has no branch that authored 13 differing structs, so on CI --abi has only ever answered
# capped="0" and arms (A)/(F) have only ever judged its untruncated shape. The truncated shape was real
# and wrong — <abi capped="1"> and <ref capped="1"> carried no total= at all — and it was visible ONLY on
# a developer's own long-lived checkout. A gate arm whose subject appears only off CI asserts nothing
# where it matters, so the capped state is BUILT here instead of hoped for: two commits, no history
# walk, no ref count to reach (test/historywalkcheck.sh is the precedent for a runtime git fixture).
#
# Shape: HEAD declares 14 structs whose first field is `int` plus 2 whose field NAMES alone differ from
# the branch's; the branch rewrites the first 14 to `double` on the one path it authored. So the branch
# carries 14 drift rows (listed, cap 12 -> dropped 2) and 2 rename rows (counted, NOT listed). The
# rename pair is load-bearing: it makes the kind counters sum to 16 over a total= of 14, so arm (F2) can
# prove total= is not a second spelling of something already beside it — the test the three attributes
# retired from this root on 2026-11-17 (head=, rows=, excluded=) each failed.
# ---------------------------------------------------------------------------------------------------
ABICORP="$TMP/abicorp"
abi_shapes(){ # $1 = the type of S01..S14's first field; $2 = S15/S16's first field NAME (same type: kind=rename)
    local i
    for i in 01 02 03 04 05 06 07 08 09 10 11 12 13 14; do printf 'struct S%s { %s a; int b; };\n' "$i" "$1"; done
    printf 'struct S15 { int %s; int b; };\nstruct S16 { int %s; int b; };\n' "$2" "$2"
}
(
    set -e
    export GIT_AUTHOR_NAME=t GIT_AUTHOR_EMAIL=t@example.com GIT_COMMITTER_NAME=t GIT_COMMITTER_EMAIL=t@example.com
    export GIT_CONFIG_NOSYSTEM=1 GIT_CONFIG_GLOBAL=/dev/null HOME="$TMP/abihome"
    mkdir -p "$HOME" "$ABICORP"
    git init -q -b main "$ABICORP"
    abi_shapes int head > "$ABICORP/shapes.h"
    printf '#include "shapes.h"\nint useShapes( void ) { return 0; }\n' > "$ABICORP/use.c"
    git -C "$ABICORP" add -A
    git -C "$ABICORP" commit -qm base
    git -C "$ABICORP" checkout -qb lane/widen
    abi_shapes double onref > "$ABICORP/shapes.h"
    git -C "$ABICORP" add -A
    git -C "$ABICORP" commit -qm widen
    git -C "$ABICORP" checkout -q main
) || { echo "truncvocabcheck: could not build the --abi capped fixture"; exit 2; }

run(){ "$BIN" "$@" 2>/dev/null; }

# ---------------------------------------------------------------------------------------------------
# (A) the universal sweep. Capture a broad slice of the tool's XML surface, then hold EVERY element in
#     EVERY document to the vocabulary. Verbs are captured best-effort: one that exits non-zero or needs
#     git history this checkout does not have is skipped rather than failed, but the sweep still refuses
#     to pass on an empty harvest (see the >= 12 floor below) — a silently-empty sweep is not a green one.
# ---------------------------------------------------------------------------------------------------
cap(){ local name="$1"; shift; run "$@" > "$TMP/sweep_$name.xml"; [ -s "$TMP/sweep_$name.xml" ] || rm -f "$TMP/sweep_$name.xml"; }

# L1 (2026-09-19): the CLI default legend is compact and spells row shapes (<community <bridge <s <x <seam) inside its
# comment; the (B)/(C) arithmetic arms count real rows, so the captures they read ask for --legend=full.
cap communities   "$BIG" --communities --legend=full
cap seams         "$ROOT" --seams
cap query         "$BIG" --graph-query='kind(all,fn)'
cap query_small   "$BIG" --graph-query='kind(all,fn)' --top-k=3 --legend=full
cap impact        "$BIG" --impact=escapeXml --legend=full
cap extsurface    "$BIG" --external-surface
cap extsurface_n  "$BIG" --external-surface --pack-top-n=2 --legend=full
cap grep          "$BIG" --grep=capped
cap match         "$BIG" --match='(call_expression)'
cap lint          "$BIG" --lint
cap lintpage      "$BIG" --lint --limit=3
cap hotspots      "$ROOT" --hotspots
cap clones        "$BIG" --clones
cap cochange      "$ROOT" --cochange
cap owners        "$ROOT" --owners
cap tree          "$BIG" --tree
cap deps          "$BIG" --deps
cap callers       "$BIG" --callers=escapeXml
cap callees       "$BIG" --callees=writeCommunities
cap whereis       "$ROOT" --whereis=escapeXml
cap docdrift      "$ROOT" --doc-drift
cap forbundle     "$BIG" --for="rank symbols by pagerank and serialize the map"
cap forbudget     "$BIG" --for="rank symbols" --token-budget=800
cap packtask      "$BIG" --pack-task="rank symbols by pagerank"
cap skillscan     "$ROOT" --scan-skills="$ROOT/skills"
cap abi           "$ROOT" --stray-content --abi
# the fixture above: the one --abi capture whose capped="1" is a property of the gate, not of the checkout
cap abi_capped    "$ABICORP" --stray-content --abi
cap map           "$BIG"
# §B8.3: the BUDGETED SECTION elements. <bodies> reaches the sweep only through a verb that emits bodies, and
# neither --expand nor --for --detail was captured — which is part of how it went several rounds carrying no
# attributes at all (see arm (E)).
cap expand        "$BIG" --expand=packBodies
# fordetail reads the UNCAPPED page (int-071 round 2): under EXPLORE-CAP + ORD this exploratory page is over the 10,000 B cap, so its
# bodies become pointer rows (<skip next=>, body_form="pointer" on the root) and <bodies shown=3> counts them, while this roster
# counts <b> rows only. Which reading of shown= a pointer-form <bodies> owes is an open question for the EXPLORE-CAP owner; until
# it is settled this arm keeps checking real <b> rows.
RIPWIRE_EXPLORATORY_CAP=0 cap fordetail "$BIG" --for="emit full definition bodies" --detail=3
cap packtasktests "$ROOT" --pack-task="escapeXml"          # this shape reaches the <tests> section
# <notes> only exists where a .ripwire_notes does, so build one — in a THROWAWAY corpus, never the tree.
NOTECORP="$TMP/notecorp"; mkdir -p "$NOTECORP"
cat > "$NOTECORP/widget.c" <<'NOTE_EOF'
int widgetHelper( int x ) { return x + 1; }
int widgetMain( int x ) { return widgetHelper( x ) * 2; }
NOTE_EOF
"$BIN" "$NOTECORP" --note-add="widgetHelper: the off-by-one lives here" >/dev/null 2>&1
[ -s "$NOTECORP/.ripwire_notes" ] || { echo "truncvocabcheck: --note-add wrote no notes — the <notes> roster arm cannot run"; exit 2; }
cap packtasknotes "$NOTECORP" --pack-task="widgetHelper off by one"

python3 - "$TMP" <<'PY'
import glob, os, re, sys, xml.etree.ElementTree as ET

tmp = sys.argv[1]
docs = sorted(glob.glob(os.path.join(tmp, "sweep_*.xml")))
problems, scanned, elements = [], [], 0

for path in docs:
    name = os.path.basename(path)[len("sweep_"):-len(".xml")]
    raw  = open(path, encoding="utf-8", errors="replace").read()
    try:
        # parse as XML so attribute-shaped text inside a CDATA body (--for ships real source code) can
        # never be mistaken for markup — the whole point of doing this with a parser and not a grep.
        root = ET.fromstring(raw)
    except ET.ParseError as e:
        problems.append(f"{name}: output is not parseable XML ({e})")
        continue
    scanned.append(name)
    for el in root.iter():
        elements += 1
        a = el.attrib
        for key, val in a.items():
            if key == "payload":
                problems.append(f'{name}: <{el.tag}> carries payload="{val}" — the retired string enum (rule 5)')
            if key == "capped" or key.endswith("_capped"):
                if val not in ("0", "1"):
                    problems.append(f'{name}: <{el.tag} {key}="{val}"> is not the 0|1 boolean (rule 3: capped is a bit, never a count)')
        if "shown" in a and "capped" not in a:
            problems.append(f"{name}: <{el.tag}> has shown= but no capped= (rule 3: the bit always rides with shown=)")
        for key in a:
            if key.startswith("shown_"):
                noun = key[len("shown_"):]
                if f"{noun}_capped" not in a:
                    problems.append(f"{name}: <{el.tag}> has {key}= but no {noun}_capped= (rules 1+3)")

if len(scanned) < 12:
    problems.append(f"sweep harvested only {len(scanned)} documents — too few to be a sweep (verbs failed to run?)")

print(f"  ..    swept {elements} elements across {len(scanned)} documents: {' '.join(scanned)}")
for p in problems:
    print("  FAIL  " + p)
sys.exit(1 if problems else 0)
PY
[ $? = 0 ] && ok "(A) universal sweep: shown=/shown_<noun>= always carry their 0|1 capped bit; no payload= enum" \
           || no "(A) universal sweep found vocabulary deviations (listed above)"

# ---------------------------------------------------------------------------------------------------
# (B) the TRUNCATED half, per verb: total + shown= + capped="1", and shown= == the rows actually emitted.
# ---------------------------------------------------------------------------------------------------
# truncated FILE ROOTTAG TOTALATTR SHOWNATTR CAPPEDATTR ROWTAG LABEL
truncated(){
    local f="$1" roottag="$2" totalattr="$3" shownattr="$4" cappedattr="$5" rowtag="$6" label="$7"
    [ -s "$f" ] || { no "$label: produced no output"; return; }
    local tag total shown capped rows
    tag="$( grep -o "<$roottag [^>]*>" "$f" | head -1 )"
    total="$(  printf '%s' "$tag" | sed -n "s/.*[[:space:]]$totalattr=\"\([^\"]*\)\".*/\1/p" )"
    shown="$(  printf '%s' "$tag" | sed -n "s/.*[[:space:]]$shownattr=\"\([^\"]*\)\".*/\1/p" )"
    capped="$( printf '%s' "$tag" | sed -n "s/.*[[:space:]]$cappedattr=\"\([^\"]*\)\".*/\1/p" )"
    rows="$( grep -o "<$rowtag[ /]" "$f" | wc -l | tr -d ' ' )"
    if [ -z "$total" ] || [ -z "$shown" ] || [ -z "$capped" ]; then
        no "$label: truncated run is missing one of $totalattr=/$shownattr=/$cappedattr= ($tag)"
    elif [ "$capped" != "1" ]; then
        no "$label: truncated run says $cappedattr=\"$capped\" (want 1; $totalattr=$total $shownattr=$shown)"
    elif [ "$shown" != "$rows" ]; then
        no "$label: $shownattr=$shown but $rows <$rowtag> rows were emitted (the disclosure must be arithmetic)"
    elif [ "$shown" -ge "$total" ] 2>/dev/null; then
        no "$label: $cappedattr=\"1\" while $shownattr=$shown >= $totalattr=$total (a cap that dropped nothing)"
    else
        ok "$label: $totalattr=$total $shownattr=$shown $cappedattr=\"1\" over $rows rows"
    fi
}

truncated "$TMP/sweep_communities.xml" communities modules      shown_modules modules_capped community "(B) --communities modules"
truncated "$TMP/sweep_communities.xml" communities bridges      shown_bridges bridges_capped bridge    "(B) --communities bridges"
truncated "$TMP/sweep_query_small.xml" query       count        shown         capped         s         "(B) --graph-query"
truncated "$TMP/sweep_impact.xml"      impact      reaches      shown         capped         s         "(B) --impact"
truncated "$TMP/sweep_extsurface_n.xml" external-surface names  shown         capped         x         "(B) --external-surface"

# --seams over this repo is genuinely under its 20-pair cap, so its truncated case needs a corpus that
# exceeds it. Build one: 25 directory pairs, each with an untested cross-directory call.
SEAMSRC="$TMP/seamcorpus"
i=0
while [ $i -lt 25 ]; do
    mkdir -p "$SEAMSRC/m$i" "$SEAMSRC/n$i"
    printf 'int callee%d( int x ) { return x + 1; }\n' "$i" > "$SEAMSRC/n$i/b.c"
    printf 'int callee%d( int x );\nint caller%d( int x ) { return callee%d( x ); }\n' "$i" "$i" "$i" > "$SEAMSRC/m$i/a.c"
    i=$(( i + 1 ))
done
run "$SEAMSRC" --seams --legend=full > "$TMP/seams_big.xml"
truncated "$TMP/seams_big.xml" seams seam_pairs shown capped seam "(B) --seams"

# ---------------------------------------------------------------------------------------------------
# §P9 N6: --deps' <godfiles> nested listing (own total=/shown=/capped=, not to be confused with the
# root <deps>'s own primary per-file listing — both use a bare <f p=.../> row shape, distinguished here
# by attribute: the primary listing's rows carry includes=, godfiles' rows carry afferent=). The generic
# truncated()/untruncated() helpers above blind-count every <f > in the document, which would double-count
# across the two listings, so this is a dedicated check rather than a call through them.
# ---------------------------------------------------------------------------------------------------
GFTAG="$( grep -o '<godfiles [^>]*>' "$TMP/sweep_deps.xml" 2>/dev/null | head -1 )"
GFTOTAL="$(  printf '%s' "$GFTAG" | sed -n 's/.*[[:space:]]total="\([^"]*\)".*/\1/p' )"
GFSHOWN="$(  printf '%s' "$GFTAG" | sed -n 's/.*[[:space:]]shown="\([^"]*\)".*/\1/p' )"
GFCAPPED="$( printf '%s' "$GFTAG" | sed -n 's/.*[[:space:]]capped="\([^"]*\)".*/\1/p' )"
GFROWS="$( grep -oE '<f p="[^"]*" afferent="[0-9]+"' "$TMP/sweep_deps.xml" 2>/dev/null | wc -l | tr -d ' ' )"
if [ -z "$GFTAG" ]; then
    no "(B) --deps godfiles: no <godfiles> element found in the sweep capture"
elif [ -z "$GFTOTAL" ] || [ -z "$GFSHOWN" ] || [ -z "$GFCAPPED" ]; then
    no "(B) --deps godfiles: missing total=/shown=/capped= ($GFTAG)"
elif [ "$GFSHOWN" != "$GFROWS" ]; then
    no "(B) --deps godfiles: shown=\"$GFSHOWN\" but $GFROWS <f afferent=> rows were emitted"
elif [ "$GFCAPPED" != "1" ]; then
    no "(B) --deps godfiles: this repo's src/ has >12 god-files, expected capped=\"1\", got \"$GFCAPPED\" ($GFTAG)"
elif [ "$GFSHOWN" -ge "$GFTOTAL" ] 2>/dev/null; then
    no "(B) --deps godfiles: capped=\"1\" while shown=$GFSHOWN >= total=$GFTOTAL (a cap that dropped nothing)"
else
    ok "(B) --deps godfiles: total=$GFTOTAL shown=$GFSHOWN capped=\"1\" over $GFROWS <f afferent=> rows"
fi

# untruncated case: a tiny corpus with a FEW #include edges (well under the 12-row cap) proves capped="0"
# is reachable, not hardwired to 1.
GFTINY="$TMP/gftiny"; mkdir -p "$GFTINY"
cat > "$GFTINY/shared.h" <<'EOF'
int shared_fn(void);
EOF
for i in 1 2 3; do
    printf '#include "shared.h"\nint c%s(void) { return shared_fn(); }\n' "$i" > "$GFTINY/c$i.c"
done
GFTOUT="$( run "$GFTINY" --deps --no-cache )"
GFTTAG="$( printf '%s' "$GFTOUT" | grep -o '<godfiles [^>]*>' | head -1 )"
GFTCAPPED="$( printf '%s' "$GFTTAG" | sed -n 's/.*[[:space:]]capped="\([^"]*\)".*/\1/p' )"
GFTSHOWN="$(  printf '%s' "$GFTTAG" | sed -n 's/.*[[:space:]]shown="\([^"]*\)".*/\1/p' )"
GFTROWS="$( printf '%s' "$GFTOUT" | grep -oE '<f p="[^"]*" afferent="[0-9]+"' | wc -l | tr -d ' ' )"
if [ -z "$GFTTAG" ]; then
    no "(C) --deps godfiles: under-cap corpus produced no <godfiles> element: $GFTOUT"
elif [ "$GFTCAPPED" != "0" ]; then
    no "(C) --deps godfiles: under-cap corpus expected capped=\"0\", got \"$GFTCAPPED\" ($GFTTAG)"
elif [ "$GFTSHOWN" != "$GFTROWS" ]; then
    no "(C) --deps godfiles: shown=\"$GFTSHOWN\" but $GFTROWS rows emitted"
else
    ok "(C) --deps godfiles: under-cap corpus -> capped=\"0\" with shown=$GFTSHOWN == $GFTROWS rows (bit reachable, not hardwired)"
fi

# ---------------------------------------------------------------------------------------------------
# (C) the UNTRUNCATED half: capped="0", present and zero. A verb whose bit is hardwired to 1 passes (B)
#     and is still broken; this is the half that catches it.
# ---------------------------------------------------------------------------------------------------
untruncated(){
    local f="$1" roottag="$2" shownattr="$3" cappedattr="$4" rowtag="$5" label="$6"
    [ -s "$f" ] || { no "$label: produced no output"; return; }
    local tag shown capped rows
    tag="$( grep -o "<$roottag [^>]*>" "$f" | head -1 )"
    shown="$(  printf '%s' "$tag" | sed -n "s/.*[[:space:]]$shownattr=\"\([^\"]*\)\".*/\1/p" )"
    capped="$( printf '%s' "$tag" | sed -n "s/.*[[:space:]]$cappedattr=\"\([^\"]*\)\".*/\1/p" )"
    rows="$( grep -o "<$rowtag[ /]" "$f" | wc -l | tr -d ' ' )"
    if [ -z "$capped" ]; then
        no "$label: untruncated run has NO $cappedattr= at all — absent must never mean \"complete\" ($tag)"
    elif [ "$capped" != "0" ]; then
        no "$label: untruncated run says $cappedattr=\"$capped\" (want 0 — a false truncation alarm)"
    elif [ "$shown" != "$rows" ]; then
        no "$label: $shownattr=$shown but $rows <$rowtag> rows were emitted"
    else
        ok "$label: $cappedattr=\"0\" with $shownattr=$shown == $rows rows (no false alarm, bit not missing)"
    fi
}

run "$TINY" --communities --legend=full      > "$TMP/tiny_communities.xml"
run "$TINY" --graph-query='kind(all,fn)' --legend=full > "$TMP/tiny_query.xml"
run "$TINY" --impact=leafOne --legend=full   > "$TMP/tiny_impact.xml"
run "$TINY" --external-surface --legend=full > "$TMP/tiny_ext.xml"
# The untruncated --seams case used to point at "$ROOT" on the assumption that this repo sits under the
# 20-pair cap. That is a property of the tree, not of the tool, and it stopped holding the moment the
# source layout grew another directory — the gate then reported a FALSE truncation alarm about itself.
# Build the small corpus explicitly, exactly as the truncated case above builds the big one: 3 pairs,
# same shape, far under the cap. Now both halves of the pair own their fixture.
SEAMSMALL="$TMP/seamsmall"
i=0
while [ $i -lt 3 ]; do
    mkdir -p "$SEAMSMALL/m$i" "$SEAMSMALL/n$i"
    printf 'int callee%d( int x ) { return x + 1; }\n' "$i" > "$SEAMSMALL/n$i/b.c"
    printf 'int callee%d( int x );\nint caller%d( int x ) { return callee%d( x ); }\n' "$i" "$i" "$i" > "$SEAMSMALL/m$i/a.c"
    i=$(( i + 1 ))
done
run "$SEAMSMALL" --seams --legend=full       > "$TMP/tiny_seams.xml"

untruncated "$TMP/tiny_communities.xml" communities      shown_modules modules_capped community "(C) --communities modules"
untruncated "$TMP/tiny_query.xml"       query            shown         capped         s         "(C) --graph-query"
untruncated "$TMP/tiny_impact.xml"      impact           shown         capped         s         "(C) --impact"
untruncated "$TMP/tiny_ext.xml"         external-surface shown         capped         x         "(C) --external-surface"
untruncated "$TMP/tiny_seams.xml"       seams            shown         capped         seam      "(C) --seams"

# --for's <sigs> is rule 5: a BYTE-budget trim — the marker is capped="1" WITH the shown=/total= row pair
# (capture-audit 2026-09-04, arm (F) below), and it is ABSENT when the payload was not trimmed. Both states
# must be reachable.
run "$TINY" --for="add one to a number" > "$TMP/tiny_for.xml"
grep -q '<sigs>' "$TMP/tiny_for.xml" \
    && ok "(C) --for <sigs> untrimmed: bare <sigs>, no marker (rule 5: absent = untrimmed)" \
    || no "(C) --for <sigs> on a two-symbol corpus is not the bare untrimmed <sigs>"
# TOKEN-BUDGET-MONOTONE (2026-11-14): the budget sheds the unbudgeted answer, whose <sigs> keeps its files_first= (now counting the
# rows left), so that attribute joins the optional run.
# knob-honesty-068: a trimmed tag also carries its continuation, next= (the call that serves it uncut) — the pair is
# still asserted immediately after the tag name; only the closing `>` admits the trailing attributes the tag may carry.
grep -qE '<sigs shown="[0-9]+" total="[0-9]+" capped="1"( past_target="[0-9]+")?( docs_dropped="[0-9]+")?( docs_after_code="[0-9]+")?( files_first="[0-9]+")?( next_offset="[0-9]+")?( next="[^"]*")?( next_budget_tokens="[0-9]+")?>' "$TMP/sweep_forbudget.xml" \
    && ok "(C) --for <sigs> trimmed by --token-budget: <sigs shown=N total=M capped=\"1\"> (rule 5, amended: the pair rides on a byte trim too)" \
    || no "(C) --for --token-budget=800 did not mark its trimmed payload <sigs shown= total= capped=\"1\">: $( grep -oE '<sigs[^>]*>' "$TMP/sweep_forbudget.xml" | head -1 )"

# ---------------------------------------------------------------------------------------------------
# (D) the retired spellings, named so a revert cannot pass quietly. Each of these three greps is RED
#     against the pre-migration binary, which is the proof this gate measures the change and not the sky.
# ---------------------------------------------------------------------------------------------------
# Scanned as ATTRIBUTES, not as text: --grep/--match echo matched source lines verbatim, and this repo's
# own source documents both retired spellings by name (pageview.h's rule 5 names payload="capped"; the
# --seams emitter names shown_seam_pairs=). A grep for the literal therefore fires on the tool CORRECTLY
# reporting its own comments — the exact false positive an attribute-level check cannot have.
retired(){
    local attr="$1"
    python3 - "$TMP" "$attr" <<'PY'
import glob, os, sys, xml.etree.ElementTree as ET
tmp, attr = sys.argv[1], sys.argv[2]
hits = []
for path in sorted(glob.glob(os.path.join(tmp, "*.xml"))):
    try:
        root = ET.fromstring(open(path, encoding="utf-8", errors="replace").read())
    except ET.ParseError:
        continue
    for el in root.iter():
        if attr in el.attrib:
            hits.append(f"{os.path.basename(path)}:<{el.tag}>")
print(" ".join(sorted(set(hits))))
sys.exit(1 if hits else 0)
PY
}
if out="$( retired payload )"; then ok "(D) payload= appears as an attribute in no verb's output (string enum retired)"
                             else no "(D) payload= is still an attribute somewhere: $out"; fi
if out="$( retired shown_seam_pairs )"; then ok "(D) shown_seam_pairs= is gone (--seams speaks one convention)"
                                       else no "(D) shown_seam_pairs= still emitted: $out"; fi
if [ -s "$TMP/sweep_abi.xml" ]; then
    abitag="$( grep -o '<abi [^>]*>' "$TMP/sweep_abi.xml" | head -1 )"
    printf '%s' "$abitag" | grep -qE 'capped="[01]"' \
        && ok "(D) --abi capped= is the 0|1 bit (the dropped-row COUNT moved to dropped=)" \
        || no "(D) --abi capped= is not a 0|1 bit: $abitag"
    printf '%s' "$abitag" | grep -q 'dropped="' \
        && ok "(D) --abi dropped= carries the count capped= used to hold" \
        || no "(D) --abi has no dropped= (the count lost its home)"
else
    ok "(D) --abi produced no output in this checkout (skipped)"
fi

# ---------------------------------------------------------------------------------------------------
# (E) §B8.3 — THE SWEEP'S OWN BLIND SPOT. Arm (A) judges an element only once it emits shown=: its rules
#     are all of the form "if shown= then …". An element that emits NOTHING AT ALL is therefore invisible
#     to it, which is exactly how <bodies> reached this round carrying no attributes while the JSON twin
#     emitted bodies_total/bodies_kept for the same section, and how four pack-task sections spelled their
#     KEPT count `count=` — a TOTAL spelling under rule 2 — with no capped= bit.
#
#     A sweep cannot infer that roster; it has to be NAMED. These five are the tool's budgeted section
#     elements: each always prints a row set out of a larger candidate set, so each must always carry the
#     rule-1/2/3 triple wherever it appears. (<sigs> is deliberately NOT here — it is rule 5, a bare
#     capped="1" on a byte-trimmed payload with no row total. <calls> is not here either: rule 3 lets an
#     UNCUT listing omit shown= and capped= together, which it does.)
#
#     "Absent from the sweep" is not a pass: an element nobody captured is an element nobody checked, so
#     each name must be seen in at least one document.
# ---------------------------------------------------------------------------------------------------
python3 - "$TMP" <<'PY'
import glob, os, sys, xml.etree.ElementTree as ET

# "far" is GONE from the roster (PB1, 2026-11-19): --pack-task's name-only <far> tier went with the distance mask
# that fed it when the bundle took --for's own 40-row head, and a roster entry that can no longer appear is an
# entry that checks nothing — which is what the never-appeared arm below says in as many words.
# <tail> is deliberately NOT added in its place. Its shown= counts FILES and its <t> rows are FOLDED (a same-dir
# group is one row, tl1-tail-samedir), so the one-row-per-shown rule this roster applies is simply not the
# contract that section keeps: MEASURED on this sweep, --for's own forbundle tail reads shown="157" over 96 <t>
# rows. Pinning it here would turn a correct answer red. Its cut is gated by its own arms and by packlocatecheck.
ROSTER = {"bodies": "b", "callers": "s", "notes": "target", "tests": "test"}
seen, problems = {k: 0 for k in ROSTER}, []

for path in sorted(glob.glob(os.path.join(sys.argv[1], "sweep_*.xml"))):
    name = os.path.basename(path)[len("sweep_"):-len(".xml")]
    try:
        root = ET.parse(path).getroot()
    except ET.ParseError:
        continue                                    # arm (A) already reported the parse failure
    # the ROOT is excluded on purpose: --callers/--notes are VERBS whose own root element happens to share a
    # section name, and they disclose through pageview.h's paging block instead (<callers of= defs= count=>).
    # The roster is about SECTIONS — children of a bundle — not about tag names.
    for el in root.iter():
        tag = el.tag if isinstance(el.tag, str) else None
        if tag not in ROSTER or el is root: continue
        seen[tag] += 1
        a = el.attrib
        missing = [k for k in ("shown", "total", "capped") if k not in a]
        if missing:
            problems.append(f'{name}: <{tag}> is missing {"/".join(missing)}= (rules 1+2+3; a budgeted '
                            f'section element must never disclose nothing)')
            continue
        if "count" in a:
            problems.append(f'{name}: <{tag}> carries count="{a["count"]}" beside shown= — rule 2 lists '
                            f'count= as a TOTAL spelling, so the two collide')
        rows = len(el.findall(ROSTER[tag]))
        if a["shown"] != str(rows):
            problems.append(f'{name}: <{tag} shown="{a["shown"]}"> but {rows} <{ROSTER[tag]}> rows emitted')
        try:
            # a <bodies> whose rows are all present but one is CUT (<b truncated="1">, lane/cutfix-bodies) is cut
            # too: capped="1" with shown == total, the same reading as the lens <sigs> "rows shrunk, none dropped".
            shrunk = tag == "bodies" and any(b.get("truncated") == "1" for b in el.findall("b"))
            if (a["capped"] == "1") != (int(a["shown"]) < int(a["total"]) or shrunk):
                problems.append(f'{name}: <{tag} shown={a["shown"]} total={a["total"]} '
                                f'capped="{a["capped"]}"> — the bit contradicts the arithmetic')
        except ValueError:
            problems.append(f'{name}: <{tag}> shown=/total= are not integers ({a["shown"]}/{a["total"]})')

for tag, n in seen.items():
    if n == 0:
        problems.append(f"<{tag}> never appeared in the sweep — add a verb that emits it, or this roster "
                        f"entry checks nothing")

print(f"  ..    roster occurrences: " + " ".join(f"{k}={v}" for k, v in sorted(seen.items())))
for p in problems: print("  FAIL  " + p)
sys.exit(1 if problems else 0)
PY
[ $? = 0 ] && ok "(E) every budgeted section element carries the shown=/total=/capped= triple, arithmetic, no count= collision" \
           || no "(E) a budgeted section element discloses nothing or contradicts itself (listed above)"

# ---------------------------------------------------------------------------------------------------
# (F) capture-audit 2026-09-04 (lens 4 MEDIUM, lens 1 F7, lens 2 L5): capped="1" NEVER appears without
#     shown= and a total on the SAME element. The audited binary's --for printed `<sigs capped="1">` — 29
#     rows, nothing saying how many were eligible — while every sibling listing in the same bundle
#     (<tail total= shown= capped=>, <hops shown= total=>, <calls total= shown=>, <bodies shown= total=>)
#     carried the pair, and with --adaptive the header said "kept 40 of 40" over those 29 rows. Rule 5's
#     "bare capped" exemption is retired: a byte-budget trim still knows how many rows it was handed and
#     how many it printed, and the pair is exactly what an agent needs to decide whether to widen.
#
#     PROPERTY, over every swept document (the same harvest arm (A) parses): an element carrying the bare
#     capped= bit must carry shown= and a total — total= itself, or one of rule 2's own-name spellings.
#     A `<noun>_capped=` marker with no `shown_<noun>=` is rule 4 (a FLOOR on the total) and is not a
#     bare capped=, so it is not in scope here.
# ---------------------------------------------------------------------------------------------------
python3 - "$TMP" <<'PYF'
import glob, os, sys, xml.etree.ElementTree as ET
# rule 2's own-name totals, plus the per-row spellings the sweep meets: a <seam> row's untested= (the edges it
# lists a window of), a <module> row's size=, --deps' files=, --lint's findings=, --cochange's pairs=.
TOTALS = { "total", "hits", "modules", "bridges", "reaches", "seam_pairs", "names", "count", "rows", "size", "files", "groups",
           "untested", "findings", "pairs" }
problems, seen = [], 0
for path in sorted( glob.glob( os.path.join( sys.argv[1], "sweep_*.xml" ) ) ):
    name = os.path.basename( path )[ len( "sweep_" ):-len( ".xml" ) ]
    try:
        root = ET.parse( path ).getroot()
    except ET.ParseError:
        continue                                    # arm (A) already reported the parse failure
    for el in root.iter():
        a = el.attrib
        if a.get( "capped" ) != "1":
            continue
        seen += 1
        tag = el.tag if isinstance( el.tag, str ) else "?"
        if "shown" not in a:
            problems.append( f'{name}: <{tag} capped="1"> carries no shown= (rules 1+3: a cut needs the printed count)' )
        if not ( TOTALS & set( a.keys() ) ):
            problems.append( f'{name}: <{tag} capped="1"> carries no total (total= or a rule-2 own-name spelling) — a reader cannot tell what the cut was against' )
if seen == 0:
    problems.append( "no element in the sweep carried capped=\"1\" — the arm asserted nothing (the --for --token-budget and --impact captures should cut)" )
print( f"  ..    (F) {seen} element(s) carried capped=\"1\" across the sweep" )
for p in problems: print( "  FAIL  " + p )
# mutation: the assertion shape can fail
mut = ET.fromstring( '<sigs capped="1"><f p="x"/></sigs>' ).attrib
if mut.get( "capped" ) == "1" and "shown" not in mut:
    print( "  PASS  (F) mutation: a bare <sigs capped=\"1\"> IS detected" )
else:
    print( "  FAIL  (F) mutation: the arm cannot see a bare capped element" ); problems.append( "mutation" )
sys.exit( 1 if problems else 0 )
PYF
[ $? = 0 ] && ok "(F) every capped=\"1\" element in the sweep carries shown= and a total" \
           || no "(F) a capped=\"1\" element discloses no shown=/total (listed above)"

# ---------------------------------------------------------------------------------------------------
# (F2) arm (F) ON A BUILT CORPUS — the CI-reachability half (2026-11-30). (F) is only as wide as the
#      sweep's capped="1" population, and for --abi that population is a property of the CHECKOUT: the
#      per-ref cap is 12 LISTED rows, no fresh clone has a branch that authored 13 differing structs, so
#      CI saw capped="0" every run while a long-lived checkout answered `<abi capped="1" dropped="142">`
#      and `<ref capped="1">` with NO total= on either — for as long as that cap has existed. The red was
#      real and structurally unreachable. ABICORP (built above) makes it reachable, so this asserts on
#      every run:
#        the root and the capped ref both carry total= and shown=, shown < total, shown + dropped == total
#        (the root), and the <more structs=N/> remainder == total - shown (the ref);
#        total= is NOT the sum of the kind counters — S15/S16 are rename rows this view counts and does
#        not list, so the counters sum to 16 over a total= of 14. Without that inequality the arm would
#        pass on an emitter that spelled total= as a duplicate of something already in the element, which
#        is precisely what head=/rows=/excluded= were retired from this root for being.
# ---------------------------------------------------------------------------------------------------
python3 - "$TMP/sweep_abi_capped.xml" <<'PYF2'
import copy, sys, xml.etree.ElementTree as ET
try:
    doc = ET.parse( sys.argv[ 1 ] ).getroot()
except ( OSError, ET.ParseError ) as e:
    print( f"  FAIL  (F2) the --abi fixture capture is unreadable ({e}) — the fixture did not answer" )
    sys.exit( 1 )

KINDS = ( "drift", "unknown", "absent", "rename", "spelling", "stub", "head-moved" )
def num( el, key ):
    v = el.attrib.get( key )
    return None if v is None else int( v )

def audit( root ):
    """Every (F2) finding about one <abi> document, so the mutation below re-runs the REAL checker."""
    problems = []
    a = root.attrib
    if root.tag != "abi":
        return [ f"the fixture capture's root is <{root.tag}>, not <abi>" ]
    if a.get( "capped" ) != "1":
        return [ f'the fixture did not cap: <abi capped="{a.get( "capped" )}" shown="{a.get( "shown" )}" '
                 f'dropped="{a.get( "dropped" )}"> — the arm asserted nothing (did the 12-per-ref cap move?)' ]
    total, shown, dropped = num( root, "total" ), num( root, "shown" ), num( root, "dropped" )
    if total is None:
        problems.append( '<abi capped="1"> carries no total= — a reader cannot tell what the cut was against' )
    elif shown is None:
        problems.append( '<abi capped="1"> carries no shown=' )
    else:
        if shown >= total:             problems.append( f'<abi> shown={shown} >= total={total} beside capped="1"' )
        if dropped is None:            problems.append( '<abi capped="1"> carries no dropped= (the count capped= used to hold)' )
        elif shown + dropped != total: problems.append( f'<abi> shown={shown} + dropped={dropped} != total={total} (the disclosure must be arithmetic)' )

    refs = [ r for r in root.iter( "ref" ) if r.attrib.get( "capped" ) == "1" ]
    if not refs:
        problems.append( 'no <ref capped="1"> in the fixture capture — the per-ref cap did not engage' )
    for r in refs:
        name         = r.attrib.get( "name", "?" )
        total, shown = num( r, "total" ), num( r, "shown" )
        if total is None:
            problems.append( f'<ref name="{name}" capped="1"> carries no total= (rule 2)' )
            continue
        if shown is None:
            problems.append( f'<ref name="{name}" capped="1"> carries no shown=' )
            continue
        if shown >= total: problems.append( f'<ref name="{name}"> shown={shown} >= total={total} beside capped="1"' )
        rows = len( r.findall( "struct" ) )
        if rows != shown:  problems.append( f'<ref name="{name}"> shown={shown} but {rows} <struct> rows were emitted' )
        more = [ int( m.attrib[ "structs" ] ) for m in r.findall( "more" ) if "structs" in m.attrib ]
        if len( more ) != 1:             problems.append( f'<ref name="{name}"> capped with {len( more )} <more structs=/> remainders (want exactly 1)' )
        elif more[ 0 ] != total - shown: problems.append( f'<ref name="{name}"> <more structs="{more[ 0 ]}"/> != total-shown={total - shown}' )
        if sum( num( r, k ) or 0 for k in KINDS ) == total:
            problems.append( f'<ref name="{name}"> total={total} equals the sum of its kind counters — the fixture lost its '
                             f'UNLISTED-kind rows, so this arm can no longer tell a real total= from a duplicate' )
    return problems

problems = audit( doc )
a = doc.attrib
print( f'  ..    (F2) fixture root: shown={a.get( "shown" )} total={a.get( "total" )} dropped={a.get( "dropped" )}; '
       f'{len( [ r for r in doc.iter( "ref" ) if r.attrib.get( "capped" ) == "1" ] )} capped ref(s)' )

# MUTATION: the PRE-FIX shape, which is what main emitted until 2026-11-30 — the same document with total=
# dropped from the root and from every capped <ref>, and nothing else touched. The checker must call both
# out, or (F2) is a green light for the very answer it was written against.
mut   = copy.deepcopy( doc )
mut.attrib.pop( "total", None )
for r in mut.iter( "ref" ):
    if r.attrib.get( "capped" ) == "1":
        r.attrib.pop( "total", None )
found = audit( mut )
if sum( "carries no total=" in m for m in found ) >= 2:
    print( '  PASS  (F2) mutation: the pre-fix shape (no total= on <abi>/<ref capped="1">) IS detected' )
else:
    print( f"  FAIL  (F2) mutation: the pre-fix shape passed the checker ({found})" )
    problems.append( "mutation" )

for m in problems: print( "  FAIL  " + m )
sys.exit( 1 if problems else 0 )
PYF2
[ $? = 0 ] && ok "(F2) a BUILT corpus reaches --abi's capped state, and both <abi> and <ref> spell the total the cut was against" \
           || no "(F2) the built --abi corpus did not reach, or did not disclose, the capped state (listed above)"

# ---------------------------------------------------------------------------------------------------
# G4: every document this gate reasoned about is well-formed XML. (A) already parses them, but xmllint
# is the project's own G4 oracle and catches what a permissive parser forgives.
# ---------------------------------------------------------------------------------------------------
if command -v xmllint >/dev/null 2>&1; then
    bad=""
    for f in "$TMP"/sweep_*.xml "$TMP"/tiny_*.xml "$TMP/seams_big.xml"; do
        [ -s "$f" ] || continue
        xmllint --noout "$f" 2>/dev/null || bad="$bad $( basename "$f" )"
    done
    if [ -z "$bad" ]; then ok "G4: every swept document is xmllint-clean"; else no "G4: malformed XML from:$bad"; fi
else
    ok "G4: xmllint unavailable (skipped)"
fi

# ── (H) ARM A of the paging spec (upstream issue #294, scope corrected by measurement) ──────────
echo
echo "── (H) ARM A: the BUDGETED bundle continuation carries the pageview quintet ──"
# SCOPE, corrected by what the tree already does (measured 2026-09-19, on this binary):
#   * `--for=TASK --limit=N` (+offset=M) is the FILE-GRAIN WIDENING PAGE — it exists, it carries the
#     full pageview quintet, and forwidencheck owns it. Re-gating it here would violate §6.4 (the gate
#     that already owns the subject takes the arm; a duplicate arm is coverage-shaped noise).
#   * The MCP `for` verb serves that widening page today (limit=5 → <files shown= total= has_more=
#     next_offset= next="…">); the MCP `explore` verb refuses limit ("unknown field").
#   * `--for --token-budget=N --offset=M` REFUSES (stdout empty). The byte-budgeted compact bundle —
#     the thing whose cut IS disclosed (over_ceiling= reason=) but with NO continuation handle — is the
#     actual open gap of issue #294. THIS arm guards exactly that: the budgeted bundle, paged by
#     candidate offset, must carry the pageview quintet, and offset=0 must be byte-identical to the
#     un-paged budgeted answer (the regression floor: existing callers must see identical output).
# RED on the pre-feature binary is the intended state — gate written BEFORE the code, red vs the
# pre-change binary, same discipline as runtracecheck.sh. It greens when the continuation ships.
paged(){ local name="$1"; shift; run "$@" > "$TMP/page_$name.xml"; }
paged for_budget_p0w  "$BIG"  --for="rank symbols" --token-budget=800 --limit=6 --offset=0
paged for_budget_page  "$BIG"  --for="rank symbols" --token-budget=800 --offset=5
paged pack_budget_page "$BIG"  --pack-task="rank symbols by pagerank" --token-budget=800 --offset=5
run "$BIG" --for="rank symbols" --token-budget=800 --offset=0 > "$TMP/page_for_budget_alone.xml"   # offset=0 ALONE = the un-paged bundle
run "$BIG" --for="rank symbols" --token-budget=800 > "$TMP/page_for_budget_nopage.xml"

python3 - "$TMP" <<'PY'
import os, sys, xml.etree.ElementTree as ET

tmp = sys.argv[1]
QUINTET = ("shown", "total", "capped", "has_more", "next_offset")
problems = []

def load(name):
    path = os.path.join(tmp, f"page_{name}.xml")
    if not os.path.exists(path) or os.path.getsize(path) == 0:
        problems.append(f"{name}: the paged run produced no output — the page arm asserted nothing "
                        "(today: --token-budget refuses --offset; that refusal IS the red this arm exists to record)")
        return None
    raw = open(path, encoding="utf-8", errors="replace").read()
    try:
        return ET.fromstring(raw), raw
    except ET.ParseError as e:
        problems.append(f'{name}: paged output is not parseable XML ({e}) — a paged task-lens answer must be a document')
        return None

paged_roots = {}
for name in ("for_budget_p0w", "for_budget_page", "pack_budget_page"):
    loaded = load(name)
    if loaded is None: continue
    paged_roots[name] = loaded[0]
    root, _ = loaded
    a = root.attrib
    missing = [k for k in QUINTET if k not in a]
    if missing:
        problems.append(f'{name}: paged budgeted root lacks the pageview quintet (missing: {", ".join(missing)}) — '
                        "the continuation contract pageview.h owns for every row verb is absent on the budgeted bundle")
        continue
    if a["capped"] not in ("0", "1"):
        problems.append(f'{name}: capped="{a["capped"]}" is not the 0|1 bit (rule 3)')
    if int(a["shown"]) > int(a["total"]):
        problems.append(f'{name}: shown={a["shown"]} > total={a["total"]} — a page cannot show more than the candidate set')
    # issue #294 ruling, suggestions 1+3: above_cliff (the head-tier count, next to total=) and the
    # at= index stamp (which index answered; a consumer compares across pages instead of mixing two
    # rankings silently). above_cliff must be < total unless the whole set is head-tier.
    if "above_cliff" not in a:
        problems.append(f'{name}: paged root lacks above_cliff= — the ruling\'s suggestion 1 (decide from page 1 whether the remainder is worth fetching)')
    elif int(a["above_cliff"]) >= int(a["total"]) and int(a["total"]) > 0:
        problems.append(f'{name}: above_cliff={a["above_cliff"]} >= total={a["total"]} — the boundary is not inside the set')
    if "at" not in a:
        problems.append(f'{name}: paged root lacks at= — the index stamp the ruling\'s suggestion 3 names (a stale continuation must be detectable, not silent)')
    # ARM C of the paging spec, housed here because THIS gate owns the <bodies> rule-5 vocabulary (the
    # §B8.3 sweep): within a candidate page, a body byte-trim must still disclose shown=/total=/capped=
    # on <bodies> — the candidate cursor advances the SET, rule 5 discloses the within-page byte trim.
    for el in root.iter():
        ea = el.attrib
        if ea.get("capped") == "1" and el.tag.lower().endswith("bodies"):
            if "shown" not in ea or "total" not in ea:
                problems.append(f'{name}: <{el.tag} capped="1"> within the page carries no '
                                "shown=/total= — the within-page byte trim is undisclosed (rule 5)")

# ARM F of the paging spec (CONTINGENT on the #294 ruling; it encodes the PROPOSED answer): the cliff
# boundary is computed ONCE over the full ranked candidate set — the boundary value reported must be
# IDENTICAL on every page of the same query. If maintainers pick the per-page re-cliff alternative, this
# assert is rewritten to that contract before any code lands (the spec does not assume its own question).
cliff_attrs = {}
for name, root in paged_roots.items():
    for el in root.iter():
        for key, val in el.attrib.items():
            if key in ("cliff_rank", "cliffrank", "cliff"):
                cliff_attrs.setdefault(key, set()).add(val)
if cliff_attrs:
    for key, vals in cliff_attrs.items():
        if len(vals) > 1:
            problems.append(f"cliff {key} moved across pages of the same query ({sorted(vals)}) — the boundary "
                            "must be computed once over the full candidate set, not re-decided per page")

alone = os.path.join(tmp, "page_for_budget_alone.xml")
nopage = os.path.join(tmp, "page_for_budget_nopage.xml")
if os.path.exists(alone) and os.path.getsize(alone) > 0 and os.path.exists(nopage) and os.path.getsize(nopage) > 0:
    if open(alone, encoding="utf-8", errors="replace").read() != open(nopage, encoding="utf-8", errors="replace").read():
        problems.append("for_budget_alone: --offset=0 ALONE must be byte-identical to the un-paged budgeted "
                        "answer (the un-paged bundle is the byte-pinned ladder, forbudgetmonotoncheck's ground — "
                        "the page contract ADDS a windowed mode, it must not touch the un-paged bytes)")

# mutation: the assertion shape can fail — a bare paged root with no continuation handle must be SEEN
mut = ET.fromstring('<ctx shown="5" total="9" capped="1"/>').attrib
if sorted(k for k in QUINTET if k not in mut) != ["has_more", "next_offset"]:
    problems.append("mutation: a bare paged root with no has_more=/next_offset= was NOT detected — the arm cannot fail")
else:
    print('  PASS  (H) mutation: a bare paged root (no has_more=/next_offset=) IS detected')

for p in problems: print("  FAIL  " + p)
print("  ..    (H) budgeted-bundle paged captures checked: 3, plus the offset=0 byte-identity floor")
sys.exit(1 if problems else 0)
PY
if [ $? = 0 ]; then
    ok '(H) paged budgeted-bundle roots carry the full pageview quintet; offset=0 is byte-identical to the un-paged budgeted answer'
else
    no '(H) the budgeted-bundle continuation contract (upstream issue #294, corrected scope) does not hold — see FAIL lines above'
fi

# ---------------------------------------------------------------------------------------------------
# (I) NOUN-FIRST `<noun>_shown=` IS RETIRED, AND EVERY CUT LISTING'S COMPANIONS ARE REGISTERED.
#     Rule 1 spells a secondary listing's printed count shown_<noun>= and rule 3 gives it <noun>_capped=. Seven
#     emitters spelled it noun-first instead (dc_shown, levels_shown, transitive_shown, implementors_shown,
#     alts_shown, cells_shown, d2_shown), so a reader scanning for shown_ prefixes (arm (A) did) found no cut on them.
#     Arm (A)'s regex is shown_-prefix-only, so it could not see them. This arm closes that, and the third
#     check is the load-bearing one: the compact legend carries a GENERIC row ("X_capped= (any attribute ending
#     _capped): 1 = cut"), so a *_capped attribute's NAME is glossed whether or not its own row was registered.
#     Testing for the name proves nothing. The registration check therefore reads `--legend-dict` (rows only, the
#     generic row keyed X_capped so it can never register a noun's own) and requires the shown_<noun> row to
#     spell its COMPANIONS — the total and the next — which only a real row spells.
#       I1  no `<noun>_shown` KEY anywhere: not in the dictionary, not on a cut answer's elements, not in src/'s
#           emitters (the static sweep covers dc_, d2_ and implementors_, whose cuts need a heavy fixture owned by
#           dctiercutcheck / countfloorcheck).
#       I2  on seven real cut answers, one per noun (--zoom, --lego --limit, --nonlocal-state, --path, --impact
#           --limit=1, --for with its caller hop, --for --sections=lego,compose), every shown_<noun>= is beside
#           <noun>_capped="1" (levels and d2 print theirs 0|1 always: those shown_ attributes are not cut-only),
#           its total and, where it has one, its next. All seven nouns have a live fixture; none rides on the
#           static sweep alone. The cheap dc fixture is `--impact=find --limit=1` on src (2,440 declined sites).
#
#     DELIBERATELY OUT OF SCOPE: the JSON keys sigs_shown / sigs_total / sigs_next (--for --json, MCP). That is a
#     different surface with external consumers and a self-consistent noun-first family; it is the owner's call,
#     not this arm's. Do not "finish the job" by extending the sweep to it. (dc's JSON twin, which the CLI --json
#     and MCP print under the SAME name as the XML attribute, was renamed with it: attribute parity.)
#
#     ENUMERATION TRAP, kept on purpose: the first sweep for these attributes used the character class
#     [a-z_]+ before _shown= and found SIX. d2_shown has a digit in it; the seventh was invisible to the sweep
#     for exactly that reason and was found only by widening to [A-Za-z0-9_]+ and recounting. A sweep over
#     attribute NAMES must allow digits; NOUN_FIRST below does ([a-z][a-z0-9]*(_[a-z0-9]+)*).
#       I3  every such noun has a dictionary row that spells the companions.
#     The arm can fail: the in-process mutations below run the same checker on a dictionary with a row deleted, a
#     row's companions deleted, the generic gloss standing in, and the old spelling defined; each must be flagged.
# ---------------------------------------------------------------------------------------------------
NF_WORK="$TMP/nf"; mkdir -p "$NF_WORK/j" "$NF_WORK/c" "$NF_WORK/py" "$NF_WORK/r"
# implementors_ cut: --for's <lego> block lists 16 of a 40-implementor interface, but ONLY on the task phrase and the
# --sections=lego,compose opt-in below (a bare --for stubs the block to <lego shown="0">; an interface-by-name task
# did not render it at all — an empty capture here is fixture drift, and the arm says so rather than passing)
printf 'interface Router { void run(); }\n' > "$NF_WORK/r/Router.java"
printf 'interface I { void run(); }\n' > "$NF_WORK/j/I.java"
i=0
while [ $i -lt 40 ]; do
    printf 'class C%d implements I { public void run() { } }\n' "$i" > "$NF_WORK/j/C$i.java"
    printf 'class Impl%d implements Router { public void run() { } }\n' "$i" > "$NF_WORK/r/Impl$i.java"
    printf 'class D%d extends C0 { }\n' "$i" > "$NF_WORK/j/D$i.java"       # a level BELOW the direct implementors: --lego's transitive= rows
    printf 'int dup( int x ) { return x + %d; }\n' "$i" > "$NF_WORK/c/f$i.c"
    i=$(( i + 1 ))
done
printf 'int a1( void ) { return dup( 1 ); }\n' > "$NF_WORK/c/a.c"
python3 - "$NF_WORK/py/m.py" <<'PYGEN'
import sys
n = 30
open( sys.argv[1], "w" ).write( "".join( f"g{i} = 0\n" for i in range( n ) ) + "def touch():\n    global " + ", ".join( f"g{i}" for i in range( n ) ) + "\n" + "".join( f"    g{i} = {i}\n" for i in range( n ) ) )
PYGEN
run "$BIG"            --zoom                           --legend=compact > "$TMP/nf_zoom.xml"
run "$NF_WORK/j"      --lego=I --limit=10              --legend=compact > "$TMP/nf_lego.xml"
run "$NF_WORK/py"     --nonlocal-state                 --legend=compact > "$TMP/nf_cells.xml"
run "$NF_WORK/c"      --path=a1,dup                    --legend=compact > "$TMP/nf_alts.xml"
run "$BIG"            --impact=find --limit=1          --legend=compact > "$TMP/nf_dc.xml"
run "$BIG"            --for=escapeXml                  --legend=compact > "$TMP/nf_d2.xml"
run "$NF_WORK/r"      '--for=which router classes implement the Router interface' --sections=lego,compose --legend=compact > "$TMP/nf_impl.xml"
run --legend-dict                                                       > "$TMP/nf_dict.txt"
python3 - "$TMP" "$ROOT/src" <<'PY'
import os, re, sys
import xml.etree.ElementTree as ET
tmp, srcdir = sys.argv[1], sys.argv[2]
# noun -> ( total attribute, next attribute or None ): the companions a reader needs beside shown_<noun>=
COMPANIONS = {
    "dc":           ( "declined_calls", "dc_next" ),
    "levels":       ( "levels",         None ),
    "transitive":   ( "transitive",     "next" ),
    "implementors": ( "implementors",   "implementors_next" ),
    "alts":         ( "defs",           "next" ),
    "cells":        ( "cells_total",    None ),
    "d2":           ( "d2",             "next" ),
}
NOUN_FIRST = re.compile( r"(?<![A-Za-z0-9_])(?!shown_)([a-z][a-z0-9]*(?:_[a-z0-9]+)*)_shown(?![A-Za-z0-9_])" )
problems = []

def dict_rows( text ):
    """{ key: [ row, ... ] }: a row is a dictionary line that DEFINES `key=` at its start."""
    rows = {}
    for line in text.splitlines():
        m = re.match( r"(?:[a-z]+ )?([a-z][a-z0-9_]*)=", line )   # a row is key=... or tag-led: tag key=... (alts shown_alts=K)
        if m:
            rows.setdefault( m.group( 1 ), [] ).append( line )
    return rows

def check_dict( text, label ):
    out = []
    rows = dict_rows( text )
    if len( rows ) < 400:
        out.append( f"{label}: the dictionary parsed to only {len( rows )} keyed rows — the legend-dict read failed, nothing below is evidence" )
        return out
    for key in rows:
        if NOUN_FIRST.fullmatch( key ):
            out.append( f"{label}: the dictionary DEFINES the noun-first spelling {key}= (rule 1 spells it shown_<noun>=)" )
    for line in text.splitlines():
        m = re.match( r"[a-z]+ ([a-z][a-z0-9_]*_shown)=", line )   # the `alts alts_shown=K` shape: a row led by its tag
        if m and NOUN_FIRST.fullmatch( m.group( 1 ) ):
            out.append( f"{label}: the dictionary DEFINES the noun-first spelling {m.group( 1 )}= inside a tag-led row" )
    for noun, ( total, nxt ) in COMPANIONS.items():
        key = "shown_" + noun
        rs = rows.get( key )
        if not rs:
            out.append( f"{label}: no dictionary row DEFINES {key}= (a row that starts `{key}=`)" )
            continue
        row = " ".join( rs )
        for need in ( noun + "_capped=", total + "=" ) + ( ( nxt + "=", ) if nxt else () ):
            if need not in row:
                out.append( f"{label}: the {key}= row does not spell its companion {need} — only a registered row can; the generic X_capped= gloss does not count" )
    return out

dict_text = open( os.path.join( tmp, "nf_dict.txt" ), encoding = "utf-8", errors = "replace" ).read()
problems += check_dict( dict_text, "I1/I3 dictionary" )

seen = set()
for name, noun in ( ( "nf_zoom", "levels" ), ( "nf_lego", "transitive" ), ( "nf_cells", "cells" ), ( "nf_alts", "alts" ),
                    ( "nf_dc", "dc" ), ( "nf_d2", "d2" ), ( "nf_impl", "implementors" ) ):
    path = os.path.join( tmp, name + ".xml" )
    text = open( path, encoding = "utf-8", errors = "replace" ).read() if os.path.exists( path ) else ""
    if not text.strip():
        problems.append( f"{name}: produced no output — an empty capture is not evidence" ); continue
    try:
        root = ET.fromstring( re.sub( r"<!--.*?-->", "", text, flags = re.S ) )
    except ET.ParseError as e:
        problems.append( f"{name}: not well-formed XML: {e}" ); continue
    found = False
    for el in root.iter():
        for key in el.attrib:
            if NOUN_FIRST.fullmatch( key ):
                problems.append( f"{name}: <{el.tag}> carries the noun-first {key}= (rule 1: shown_<noun>=)" )
            if key.startswith( "shown_" ) and key[ 6: ] in COMPANIONS:
                n = key[ 6: ]; found = found or n == noun; seen.add( n )
                total, nxt = COMPANIONS[ n ]
                if el.attrib.get( n + "_capped" ) != "1":
                    problems.append( f"{name}: <{el.tag}> has {key}= but {n}_capped is {el.attrib.get( n + '_capped' )!r}, want \"1\" (rule 3)" )
                if total not in el.attrib:
                    problems.append( f"{name}: <{el.tag}> has {key}= but no {total}= (rule 2: the total)" )
                if nxt and nxt not in el.attrib:
                    problems.append( f"{name}: <{el.tag}> has {key}= but no {nxt}= (the call that lists the rest)" )
    if not found:
        problems.append( f"{name}: no shown_{noun}= on a CUT answer — the cut did not engage (fixture drift) or the listing is still noun-first" )

# static sweep of src/: no emitter spells a noun-first _shown= (dc_, d2_ and implementors_ ride here; their cuts need a heavy fixture)
for dirpath, _, files in os.walk( srcdir ):
    for f in files:
        if not f.endswith( ( ".h", ".cpp" ) ):
            continue
        rel = os.path.relpath( os.path.join( dirpath, f ), srcdir )
        for ln, line in enumerate( open( os.path.join( dirpath, f ), encoding = "utf-8", errors = "replace" ), 1 ):
            for m in NOUN_FIRST.finditer( line ):
                if line[ m.end(): m.end() + 1 ] == "=":
                    problems.append( f"src/{rel}:{ln}: spells {m.group( 0 )}= (rule 1: shown_<noun>=)" ); break

# the checker can FAIL: mutate a good dictionary in-process and require it to notice
good = "\n".join( [ f"k{i}=filler row" for i in range( 450 ) ] + [
    f"shown_{n}=N: rows printed; {n}_capped=1 when cut; {t}= the total" + ( f"; {x}= lists the rest" if x else "" ) for n, ( t, x ) in COMPANIONS.items() ] )
if check_dict( good, "mutation-base" ):
    problems.append( "mutation: the checker flags a fully registered dictionary — it cannot be trusted green" )
if not check_dict( "\n".join( l for l in good.splitlines() if not l.startswith( "shown_dc=" ) ), "m" ):
    problems.append( "mutation: a dictionary with the shown_dc row DELETED was NOT flagged — the registration arm cannot fail" )
if not check_dict( good.replace( "dc_next=", "dc_nxt" ), "m" ):
    problems.append( "mutation: a shown_dc row with its next companion removed was NOT flagged — the arm tests names, not companions" )
if not check_dict( good.replace( "dc_capped=1 when cut", "" ) + "\nX_capped= (any attribute ending _capped): 1 = cut", "m" ):
    problems.append( "mutation: the generic X_capped= gloss satisfied dc_capped — the fallback trap is open" )
if not check_dict( good + "\ndc_shown=N: old spelling", "m" ):
    problems.append( "mutation: a dictionary defining the noun-first dc_shown= was NOT flagged" )

for p in problems:
    print( "  FAIL  " + p )
print( "  ..    (I) nouns seen on real cut answers: " + ( ",".join( sorted( seen ) ) or "none" ) )
sys.exit( 1 if problems else 0 )
PY
if [ $? = 0 ]; then
    ok '(I) no noun-first <noun>_shown=; every shown_<noun>= on a cut answer carries its capped bit, total and next; each noun has a dictionary row spelling them; the checker flags 4 mutations'
else
    no '(I) noun-first cut spelling and/or unregistered cut companions — see FAIL lines above'
fi

[ $fail = 0 ] && echo "ALL PASS" || echo "FAILURES"
exit $fail
