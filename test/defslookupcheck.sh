#!/usr/bin/env bash
# defslookupcheck.sh — `--defs=NAME[,NAME…]` (src/defslookup.h rw::lookupDefs) and --path's inline <alts> (lane D2 DEFS-LOOKUP).
#
# RED-FIRST (recorded 2026-10-28 against the train-40 base 1318069a): every arm below fails there — the base has no --defs
# flag (18 FAIL) and its --path answer carries no <alts>. Three NEGATIVES pass vacuously there (no row is a JSON key, every
# sel= proven, P2 no <alts>); each was proven able to fail by a mutant on f966224b: the data-Section filter dropped (6 FAIL),
# picksAlone always false (4 FAIL), defPickProvablyUnique false at one group (P2 FAIL).
# FIX ROUND 1 (2026-10-28, review F15): the picksAlone all_of -> any_of mutant ("binds this group AND MAYBE OTHERS" counts as
# proven) survived all 21 arms because no fixture held two same-named definitions in ONE file, so file:name always picked alone.
# Arm B2 (src/pair.ts: P.go, Q.go) fails that mutant, as do the (C) re-resolution of its sels. Mutants of the fix round are recorded
# at the end of this header.
# Arms: namesakes across files with a test copy and a JSON key (A), a C prototype folded with its definition (B), every
# printed sel= re-resolved by another verb to one definition (C), file:name / Owner.name spellings (D), zero found (E), over
# the 16-row cap with --offset paging (F), several names in one call (G), the JSON twin spelling every row as the XML does (J),
# --path alternatives present only when the pick is not provably unique (P), a named location's end line e= and other-file callers
# by= (R), the RIPWIRE_DEFS_ENRICH=0 kill switch (K), and DEFS-DECL-TYPED's decl= / type= under RIPWIRE_DEFS_DECL (X, X1, X12).
# RED-FIRST (X, 2026-12-02): on the base c05a59827 every positive X arm fails (no decl= / type= / legend clause, no MCP keys); the
# negatives that pass there vacuously (bare head, 3 groups, second row, Python/TS under typed, external type, present-only legend)
# were each failed by a mutant of src/defsdecl.h (recorded in the PR): rowSelected without the <= 2 groups test, typeHop without
# the owner test, every printed row instead of the first, isTypedDeclLang always true, bareHead always false, the kill switch ignored,
# typeHop without the language test, without the declarator test, without the generic-parameter test.
#
# Usage:  test/defslookupcheck.sh [BIN]   (BIN falls back to RIPWIRE_BIN, then build/ripwire). Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/defslookupfix"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" defslookupcheck   # a binary that cannot run fails every arm: stop before them
echo "defslookupcheck: BIN=$BIN  FIX=$FIX"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
run(){ ( cd "$FIX" && "$BIN" "$FIX" --no-cache "$@" ); }
# the answer without its legend comments (the compact legend itself spells `<name q= defs=>` and `<d n= …>`)
body(){ perl -0pe 's/<!--.*?-->//gs' "$1"; }

echo "-- (A) namesakes: two source methods, one test copy, one JSON key"
run --defs=run --legend=full >"$TMP/a.xml" 2>"$TMP/a.err"; rc=$?
name="$( body "$TMP/a.xml" | grep -o '<name [^>]*>' )"
if [ "$rc" -eq 0 ] && printf '%s' "$name" | grep -q 'defs="3"'; then ok "defs=3 (two classes + the test copy)"; else no "defs= not 3 (rc=$rc): $name"; fi
if printf '%s' "$name" | grep -q 'data_defs="1"'; then ok "the JSON key is data_defs=1"; else no "no data_defs=1: $name"; fi
grep -q 'lang="json"' "$TMP/a.xml" && no "a JSON key is listed as a definition" || ok "no row is a JSON key"
classes="$( grep -o 'class="[a-z]*"' "$TMP/a.xml" | tr '\n' ' ' )"
if [ "$classes" = 'class="source" class="source" class="test" ' ]; then ok "source rows before the test row"; else no "row order by class wrong: $classes"; fi
if xmllint --noout "$TMP/a.xml" 2>/dev/null; then ok "--legend=full answer is well-formed XML"; else no "--legend=full answer is not well-formed"; fi
grep -q 'sel_proven=' "$TMP/a.xml" && no "a sel= was not proven: $( grep -o '<d [^>]*>' "$TMP/a.xml" )" || ok "every sel= proven"

echo "-- (B) a C prototype and its definition are one group"
run --defs=work >"$TMP/b.xml" 2>/dev/null
if grep -q '<name q="work" defs="1"[ >]' "$TMP/b.xml" && grep -q 'p="src/work.c:2"' "$TMP/b.xml"; then ok "work: one group, the bodied definition"; else no "work not one group: $( grep -o '<name.*' "$TMP/b.xml" | head -c 300 )"; fi

echo "-- (B2) two same-named methods in ONE file: the bare file:name binds both, so it proves neither (F15)"
run --defs=go >"$TMP/b2.xml" 2>/dev/null
selsb2="$( grep -o 'sel="[^"]*"' "$TMP/b2.xml" | sed 's/sel="//; s/"$//' )"
if grep -q '<name q="go" defs="2"[ >]' "$TMP/b2.xml" && [ "$( printf '%s\n' "$selsb2" | sort -u | wc -l | tr -d ' ' )" = 2 ] && ! printf '%s\n' "$selsb2" | grep -qx 'src/pair.ts:go' && ! grep -q 'sel_proven=' "$TMP/b2.xml"; then ok "go: 2 rows, 2 DIFFERENT proven sels (Owner-qualified), never the bare file:name that binds both"; else no "go: $( grep -o '<d [^>]*>' "$TMP/b2.xml" )"; fi
run --callers=src/pair.ts:go >"$TMP/b2c.xml" 2>/dev/null
# RE-PIN 2026-11-18 (lane v1-verbdef, VERB-DEF-ROWS): --callers prints its <def> table on a one-group answer too, so "a table
# rides" is no longer the multi-group proxy here; the count of DISTINCT ix= values is (test/verbdefrowscheck.sh).
ngroups(){ grep -o '<def ix="[0-9]*"' | sort -u | grep -c . || true; }
if [ "$( ngroups <"$TMP/b2c.xml" )" -ge 2 ]; then ok "B2 control: --callers=src/pair.ts:go really is a 2-group table (the spelling a wrong proof would have printed)"; else no "B2 control: src/pair.ts:go binds one group: the fixture cannot show the any_of mutant"; fi

echo "-- (C) every printed sel= re-resolves to exactly one definition group in another verb (no multi-group <def> table)"
n=0; bad=0
for s in $( grep -o 'sel="[^"]*"' "$TMP/a.xml" "$TMP/b.xml" "$TMP/b2.xml" | sed 's/.*sel="//; s/"$//' ); do
    n=$(( n + 1 ))
    out="$( run --callers="$s" 2>/dev/null )"
    { printf '%s' "$out" | grep -q '<callers ' && [ "$( printf '%s' "$out" | ngroups )" -le 1 ]; } || { bad=$(( bad + 1 )); echo "    sel=$s -> $( printf '%s' "$out" | grep -o '<callers [^>]*>' | head -c 200 )"; }
done
if [ "$n" -ge 6 ] && [ "$bad" -eq 0 ]; then ok "$n sel= spellings each bind one definition group"; else no "$bad of $n sel= spellings did not bind one definition group"; fi

echo "-- (D) spellings the shared resolver accepts"
run --defs=src/b.ts:run >"$TMP/d1.xml" 2>/dev/null
if grep -q 'defs="1"' "$TMP/d1.xml" && grep -q 'sel="src/b.ts:run"' "$TMP/d1.xml"; then ok "file:name -> one row, sel= as given"; else no "file:name: $( grep -o '<name.*' "$TMP/d1.xml" | head -c 300 )"; fi
run --defs=A.run >"$TMP/d2.xml" 2>/dev/null
if grep -q 'defs="1"' "$TMP/d2.xml" && grep -q 'n="A.run"' "$TMP/d2.xml"; then ok "Owner.name -> one row"; else no "Owner.name: $( grep -o '<name.*' "$TMP/d2.xml" | head -c 300 )"; fi

echo "-- (E) zero found: the shared refusal"
run --defs=zzqdefsnone >"$TMP/e.xml" 2>"$TMP/e.err"; rc=$?
if [ "$rc" -eq 1 ] && grep -q 'found="0"' "$TMP/e.xml" && grep -q 'symbol not found' "$TMP/e.err"; then ok "rc=1, found=0, stderr refusal"; else no "zero found: rc=$rc $( head -c 300 "$TMP/e.xml" )"; fi

echo "-- (F) over the cap: 16 rows, defs= the true count, --offset pages"
run --defs=many >"$TMP/f1.xml" 2>/dev/null
rows="$( body "$TMP/f1.xml" | grep -o '<d ' | wc -l | tr -d ' ' )"
if grep -q 'defs="18" shown="16" offset="0" next="--defs=many --offset=16"' "$TMP/f1.xml" && [ "$rows" = 16 ]; then ok "page 1: 16 rows of 18, next= names page 2"; else no "page 1: rows=$rows $( grep -o '<name [^>]*>' "$TMP/f1.xml" )"; fi
run --defs=many --offset=16 >"$TMP/f2.xml" 2>/dev/null
rows2="$( body "$TMP/f2.xml" | grep -o '<d ' | wc -l | tr -d ' ' )"
if [ "$rows2" = 2 ] && ! body "$TMP/f2.xml" | grep -q 'next='; then ok "page 2: the last 2 rows, no next="; else no "page 2: rows=$rows2"; fi
if cat "$TMP/f1.xml" "$TMP/f2.xml" | grep -o 'p="gen/m[0-9]*.ts:1"' | sort -u | wc -l | grep -q '^ *18$'; then ok "the two pages cover all 18, no repeats"; else no "pages do not cover 18 distinct definitions"; fi

run --defs=many --limit=5 --offset=5 >"$TMP/f3.xml" 2>/dev/null
if grep -q 'defs="18" shown="5" offset="5" next="--defs=many --offset=10 --limit=5"' "$TMP/f3.xml" && [ "$( body "$TMP/f3.xml" | grep -o '<d ' | wc -l | tr -d ' ' )" = 5 ]; then ok "--limit=5 --offset=5: rows 5..9, next= keeps the limit"; else no "--limit page: $( grep -o '<name [^>]*>' "$TMP/f3.xml" | tail -1 )"; fi
run --defs=many,run --offset=3 >/dev/null 2>"$TMP/f4.err"; rc=$?
if [ "$rc" -eq 1 ] && grep -q -- '--offset' "$TMP/f4.err"; then ok "--offset beside several names refuses (never ignored)"; else no "--offset with several names: rc=$rc"; fi

echo "-- (G) several names, one call"
run --defs=run,work,zzqdefsnone >"$TMP/g.xml" 2>/dev/null; rc=$?
if [ "$rc" -eq 0 ] && [ "$( body "$TMP/g.xml" | grep -o '<name q=' | wc -l | tr -d ' ' )" = 3 ] && grep -q '<name q="zzqdefsnone" defs="0" next="--defs=zzqdefsnone">' "$TMP/g.xml"; then ok "3 <name> rows; the missing one defs=0 with its refusal as next="; else no "multi-name: rc=$rc $( grep -o '<name [^>]*>' "$TMP/g.xml" | tr '\n' ' ' )"; fi

echo "-- (J) the JSON twin spells every row as the XML does (checklist 41)"
run --defs=run --json >"$TMP/j.json" 2>/dev/null
python3 - "$TMP/j.json" "$TMP/a.xml" <<'PY'
import json, re, sys
j = json.load( open( sys.argv[1] ) )["names"][0]["rows"]
x = re.findall( r'<d n="([^"]*)" t="[^"]*" p="([^"]*)" sel="([^"]*)" lang="[^"]*" class="([^"]*)" in="([0-9]+)"', open( sys.argv[2] ).read() )
sys.exit( 0 if [ ( r["n"], r["p"], r["sel"], r["class"], str( r["in"] ) ) for r in j ] == x and len( x ) == 3 else 1 )
PY
jrc=$?
if [ "$jrc" -eq 0 ]; then ok "JSON rows equal the XML rows (n, p, sel, class, in)"; else no "JSON twin differs from XML"; fi

echo "-- (P) --path lists the other definitions only when the pick is not provably unique"
run --path=run,helperA >"$TMP/p1.xml" 2>/dev/null
alts="$( grep -o '<alts .*</alts>' "$TMP/p1.xml" )"
if printf '%s' "$alts" | grep -q '^<alts side="from" of="run">' && [ "$( printf '%s' "$alts" | grep -o '<d ' | wc -l | tr -d ' ' )" = 2 ] && printf '%s' "$alts" | grep -q 'sel="src/b.ts:run"' && ! printf '%s' "$alts" | grep -q 'p="src/a.ts:2"'; then ok "P1: from=run binds A.run; <alts> lists the 2 others (B.run, the test copy), not the bound one"; else no "P1: $alts"; fi
run --path=A.run,helperA >"$TMP/p2.xml" 2>/dev/null
if grep -q 'reachable="1"' "$TMP/p2.xml" && ! grep -q '<alts' "$TMP/p2.xml"; then ok "P2: a unique pick prints no <alts> (0 bytes)"; else no "P2: $( head -c 400 "$TMP/p2.xml" )"; fi
run --path=many,helperA --legend=full >"$TMP/p3.xml" 2>/dev/null
if grep -q '<alts side="from" of="many" shown_alts="16" alts_capped="1" defs="18" next="--defs=many --offset=1[67]">' "$TMP/p3.xml" && xmllint --noout "$TMP/p3.xml" 2>/dev/null; then ok "P3: 17 others past the cap: shown_alts=16 defs=18 next=--defs=many --offset=16|17, well-formed"; else no "P3: $( grep -o '<alts [^>]*>' "$TMP/p3.xml" )"; fi
# F8: the continuation starts AFTER the rows already shown (it used to replay page 1): the 16 shown + the bound + the offset page = 18 distinct, no repeat
off="$( grep -o '<alts side="from" of="many"[^>]*next="--defs=many --offset=[0-9]*"' "$TMP/p3.xml" | sed 's/.*--offset=//; s/"$//' )"
run --defs=many --offset="${off:-0}" >"$TMP/p3n.xml" 2>/dev/null
shownp="$( grep -o '<alts side="from" of="many".*</alts>' "$TMP/p3.xml" | grep -o 'p="[^"]*"' | sort )"
boundp="$( grep -o '<path [^>]*from_p="[^"]*"' "$TMP/p3.xml" | sed 's/.*from_p=/p=/' )"
nextp="$( body "$TMP/p3n.xml" | grep -o '<d [^>]*' | grep -o 'p="[^"]*"' | sort )"
rep="$( printf '%s\n%s\n' "$shownp" "$nextp" | sort | uniq -d | grep -c . )"
cover="$( printf '%s\n%s\n%s\n' "$shownp" "$nextp" "$boundp" | sort -u | grep -c . )"
if [ -n "$off" ] && [ "$rep" = 0 ] && [ "$cover" = 18 ]; then ok "P3 next=: --defs=many --offset=$off adds only rows the <alts> did not show (shown 16 + bound + the offset page = 18 distinct, 0 repeats)"; else no "P3 next=: off=$off repeats=$rep distinct=$cover"; fi

# CR 4408459903 (harvest 463): sel= is computed for the first 17 sorted rows only. wd/: 18 TS `wide` + a C definition + an untied header
# prototype (row 0, skipped) + the bound w05 (skipped): the 16th alternative used to come from row 17 with sel="" sel_proven="0".
run --path=wide,helperA >"$TMP/p3b.xml" 2>/dev/null
altsw="$( grep -o '<alts side="from" of="wide".*</alts>' "$TMP/p3b.xml" )"
if printf '%s' "$altsw" | grep -q 'shown_alts=' && ! printf '%s' "$altsw" | grep -q 'sel=""' && ! printf '%s' "$altsw" | grep -q 'sel_proven' && [ "$( printf '%s' "$altsw" | grep -o '<d ' | wc -l | tr -d ' ' )" -ge 14 ]; then ok "P3b: two rows skipped above the window: every printed <alts> row carries a sel= (none empty, none sel_proven=0); the rest pages via next="; else no "P3b: $( printf '%s' "$altsw" | grep -o '<alts [^>]*>\|<d [^>]*sel=\"\"[^>]*>' | head -c 400 )"; fi
offw="$( printf '%s' "$altsw" | grep -o 'next="--defs=wide --offset=[0-9]*"' | sed 's/.*--offset=//; s/"$//' )"
run --defs=wide --offset="${offw:-0}" >"$TMP/p3bn.xml" 2>/dev/null
shownw="$( printf '%s' "$altsw" | grep -o 'p="[^"]*"' | sort )"
nextw="$( body "$TMP/p3bn.xml" | grep -o '<d [^>]*' | grep -o 'p="[^"]*"' | sort )"
repw="$( printf '%s\n%s\n' "$shownw" "$nextw" | sort | uniq -d | grep -c . )"
if [ -n "$offw" ] && [ "$repw" = 0 ] && printf '%s' "$nextw" | grep -q 'wd/w17.ts'; then ok "P3b next=: --defs=wide --offset=$offw starts at the first unprinted row (w17), repeating none"; else no "P3b next=: off=$offw repeats=$repw"; fi

echo "-- (P4) an untied C prototype is no second candidate: --path prints no <alts> (endpointDefinitionCount's rule)"
run --path=orphan,helperA >"$TMP/p4.xml" 2>/dev/null
if grep -q 'from_defs="2"' "$TMP/p4.xml" && ! grep -q '<alts' "$TMP/p4.xml"; then ok "P4: orphan = a definition + an untied header prototype -> from_defs=2 yet no <alts> (0 bytes)"; else no "P4: $( grep -o '<alts.*</alts>' "$TMP/p4.xml" | head -c 300 ) $( grep -o 'from_defs="[0-9]*"' "$TMP/p4.xml" )"; fi
run --defs=orphan >"$TMP/p4d.xml" 2>/dev/null
if grep -q '<name q="orphan" defs="2"[ >]' "$TMP/p4d.xml" && grep -q 'decl_only="1"' "$TMP/p4d.xml"; then ok "P4 control: --defs=orphan still lists both groups (the verb answering 'which definitions' is complete), the header decl_only"; else no "P4 control: $( grep -o '<name.*' "$TMP/p4d.xml" | head -c 300 )"; fi

run --path=twin,helperA >"$TMP/p4b.xml" 2>/dev/null
altsb="$( grep -o '<alts .*</alts>' "$TMP/p4b.xml" )"
if grep -q 'from_defs="3"' "$TMP/p4b.xml" && [ "$( printf '%s' "$altsb" | grep -o '<d ' | wc -l | tr -d ' ' )" = 2 ] && ! printf '%s' "$altsb" | grep -q 'twin.h'; then ok "P4b: twin = 2 real definitions + an untied header prototype: <alts> lists the 2 definitions, never the prototype"; else no "P4b: $altsb"; fi

echo "-- (P5) <alts> never re-lists a definition the answer prints as a pair endpoint; a tied contract still lists, decl_only rides"
run --path=ping,helperA --legend=full >"$TMP/p5.xml" 2>/dev/null
altsp="$( perl -0ne 'print "$1\n" while /<alts side="from"[^>]*>(.*?)<\/alts>/gs' "$TMP/p5.xml" )"
pairp="$( body "$TMP/p5.xml" | grep -o '<pair from_p="[^"]*"' | sed 's/.*from_p="//; s/"$//' | sort -u )"
dup=0; for pp in $pairp; do printf '%s' "$altsp" | grep -q "p=\"$pp\"" && dup=$(( dup + 1 )); done
if grep -q 'pairs_reaching="2"' "$TMP/p5.xml" && [ "$( printf '%s\n' "$pairp" | wc -l | tr -d ' ' )" = 2 ] && [ "$dup" -eq 0 ]; then ok "P5: 2 pairs print (ping1, ping2); neither is re-listed under <alts>"; else no "P5: pairs=[$pairp] dup=$dup alts=$altsp"; fi
if [ "$( printf '%s' "$altsp" | grep -o '<d ' | wc -l | tr -d ' ' )" = 2 ] && printf '%s' "$altsp" | grep -q 'p="src/ping3.ts:3"' && printf '%s' "$altsp" | grep -q 'sel="src/ping3.ts:Pinger.ping" class="source" decl_only="1"'; then ok "P5: the 2 definitions the answer does not print are listed; the interface contract carries decl_only=1"; else no "P5 rows: $altsp"; fi
if grep -q 'decl_only=1: no body (a header declaration' "$TMP/p5.xml" && xmllint --noout "$TMP/p5.xml" 2>/dev/null; then ok "P5: --legend=full reads decl_only=1 when a row carries it; well-formed"; else no "P5 legend / well-formedness"; fi
run --path=solo,helperA >"$TMP/p5d.xml" 2>/dev/null
if grep -q 'pairs_reaching="2"' "$TMP/p5d.xml" && ! grep -q '<alts' "$TMP/p5d.xml"; then ok "P5: solo = 2 definitions, both printed as pair endpoints -> nothing left to tell, no empty <alts> (0 bytes)"; else no "P5 solo: $( grep -o '<alts.*' "$TMP/p5d.xml" | head -c 300 )"; fi
run --path=run,helperA --legend=full >"$TMP/p5b.xml" 2>/dev/null
if grep -q '<alts' "$TMP/p5b.xml" && ! grep -q 'decl_only' "$TMP/p5b.xml"; then ok "P5 control: an <alts> with no decl_only row has no decl_only clause (present-only legend)"; else no "P5 control: decl_only text on an answer with no such row"; fi
run --path=ping,helperA >"$TMP/p5c.xml" 2>/dev/null
if grep -q 'alts d decl_only=1: no body' "$TMP/p5c.xml"; then ok "P5: the default (compact) legend reads decl_only=1 on --path"; else no "P5: compact legend lacks the path decl_only reading: $( grep -o '<!--.*-->' "$TMP/p5c.xml" | head -c 200 )"; fi

echo "-- (P6) an <alts> row whose sel= is NOT proven says so: the legend never claims it binds one alone (F7)"
run --path=inner,helperA --legend=full >"$TMP/p6.xml" 2>/dev/null
unp="$( grep -o '<alts .*</alts>' "$TMP/p6.xml" )"
if printf '%s' "$unp" | grep -q 'sel_proven="0"' && grep -q 'except on a sel_proven=0 row' "$TMP/p6.xml" && xmllint --noout "$TMP/p6.xml" 2>/dev/null; then ok "P6: a sel_proven=0 alts row -> --legend=full carries the 'except on a sel_proven=0 row' reading; well-formed"; else no "P6: alts=$unp"; fi
run --path=inner,helperA >"$TMP/p6c.xml" 2>/dev/null
if grep -q 'alts d sel_proven=0: no spelling tried' "$TMP/p6c.xml"; then ok "P6: the default (compact) legend reads sel_proven=0 on --path"; else no "P6: compact legend lacks the path sel_proven reading"; fi
if ! grep -q 'sel_proven' "$TMP/p5.xml" && ! grep -q 'sel_proven' "$TMP/p5c.xml"; then ok "P6 control: an <alts> whose sels are all proven carries no sel_proven text (present-only, both legends)"; else no "P6 control: sel_proven text on an all-proven <alts>"; fi

echo "-- (R) a named location, selective (owner 12-01; measured in ORCH s2-fix/EMUL.md): e= on every row, by= = the whole other-file callers list"
# fixture R: leaf (lines 1-3) with a same-file, an other-file and a test-file caller; solo with no caller; hub with 8 other-file callers;
# twin defined in 4 files, each called from one other file (by= on a name's first 3 printed rows only).
RF="$TMP/rfix"; mkdir -p "$RF/pkg" "$RF/tests" "$RF/tw"
printf 'def leaf(x):\n    y = x + 1\n    return y\n\n\ndef solo(x):\n    return x\n\n\ndef near_user():\n    return leaf(2)\n' >"$RF/pkg/core.py"
printf 'from pkg.core import leaf\n\n\ndef use_a():\n    return leaf(1)\n' >"$RF/pkg/a.py"
printf 'from pkg.core import leaf\n\n\ndef test_leaf():\n    assert leaf(1) == 2\n' >"$RF/tests/test_core.py"
printf 'def hub(x):\n    return x\n' >"$RF/pkg/hub.py"
for i in 1 2 3 4 5 6 7 8; do printf 'from pkg.hub import hub\n\n\ndef call_hub_%d(x):\n    return hub(x)\n' "$i" >"$RF/pkg/hc$i.py"; done
for i in 1 2 3 4; do
    printf 'def twin(x):\n    return x + %d\n' "$i" >"$RF/tw/m$i.py"
    printf 'from tw.m%d import twin\n\n\ndef use_twin_%d():\n    return twin(%d)\n' "$i" "$i" "$i" >"$RF/tw/u$i.py"
done
rrun(){ ( cd "$RF" && "$BIN" "$RF" --no-cache "$@" 2>/dev/null ); }
rrun --defs=leaf >"$TMP/r1.xml"; rrun --defs=solo >"$TMP/r3.xml"; rrun --defs=hub >"$TMP/r4.xml"; rrun --defs=leaf --legend=full >"$TMP/r5.xml"
rrun --defs=twin >"$TMP/r6.xml"
row1="$( body "$TMP/r1.xml" | grep -o '<d [^>]*p="pkg/core.py:1"[^>]*>' )"
if [ "$( printf '%s\n' "$row1" | grep -c '<d ' )" -eq 1 ] && printf '%s' "$row1" | grep -q ' e="3"'; then ok "R1: leaf's row says p=pkg/core.py:1 e=3 (its 3-line body)"; else no "R1: leaf's row has no e=3: $row1"; fi
if printf '%s' "$row1" | grep -q ' by="pkg/a.py:4 use_a"'; then ok "R2: by= is exactly the other-file caller: pkg/a.py:4 use_a"; else no "R2: by= wrong: $row1"; fi
if printf '%s' "$row1" | grep -q 'test_core\|near_user'; then no "R2: by= names a test-file or same-file caller: $row1"; else ok "R2: no test-file caller, no same-file caller in by="; fi
row3="$( body "$TMP/r3.xml" | grep -o '<d [^>]*p="pkg/core.py:6"[^>]*>' )"
if printf '%s' "$row3" | grep -q ' e="7"' && ! printf '%s' "$row3" | grep -q ' by='; then ok "R3: solo (no caller) has e=7 and no by="; else no "R3: solo: $row3"; fi
row4="$( body "$TMP/r4.xml" | grep -o '<d [^>]*p="pkg/hub.py:1"[^>]*>' )"
if printf '%s' "$row4" | grep -q ' in="8"' && ! printf '%s' "$row4" | grep -q ' by='; then ok "R4: 8 other-file callers (in=8) -> no by= (the whole list or none, at most 6)"; else no "R4: hub: $row4"; fi
rows6="$( body "$TMP/r6.xml" | grep -o '<d [^>]*>' )"
n6="$( printf '%s\n' "$rows6" | grep -c 'p="tw/m[1-4].py:1"' )"; b6="$( printf '%s\n' "$rows6" | grep -c ' by="tw/u[1-4].py:4 use_twin_[1-4]' )"
if [ "$n6" -eq 4 ] && [ "$b6" -eq 3 ] && [ "$( printf '%s\n' "$rows6" | sed -n 4p | grep -c ' by=' )" -eq 0 ] && [ "$( printf '%s\n' "$rows6" | sed -n 4p | grep -c ' in="[1-9]' )" -eq 1 ]; then
    ok "R6: 4 definitions, each called from another file: by= on the first 3 printed rows, the 4th (in>=1) has none"
else no "R6: by= on $b6 of $n6 twin rows (want 3 of 4; the 4th with in>=1): $rows6"; fi
if grep -q 'd e=: last line' "$TMP/r1.xml" && grep -q 'd by=: its callers' "$TMP/r1.xml" && grep -q 'e= last line; p= to e=' "$TMP/r5.xml" && grep -q 'by= its callers' "$TMP/r5.xml"; then ok "R5: both legends define e= and by="; else no "R5: a legend lacks e= or by=: compact e=$( grep -c 'd e=' "$TMP/r1.xml" ) by=$( grep -c 'd by=' "$TMP/r1.xml" ) full e=$( grep -c 'e= last line; p= to e=' "$TMP/r5.xml" )"; fi
if grep -q 'd e=' "$TMP/r3.xml" && ! grep -q 'by=' "$TMP/r3.xml"; then ok "R5: present-only: no by= clause on an answer without one"; else no "R5: solo's legend: e=$( grep -c 'd e=' "$TMP/r3.xml" ) by=$( grep -c 'by=' "$TMP/r3.xml" )"; fi
if cat "$TMP/r1.xml" "$TMP/r6.xml" | grep -q ' decl=\| type=\|<edges'; then no "R7: a decl=, type= or <edges> on a --defs answer (measured net loss: not printed)"; else ok "R7: no decl=, type= or <edges> (the measured selection)"; fi

echo "-- (K) the kill switch RIPWIRE_DEFS_ENRICH=0: the pre-card answer (no e=, no by=, no clause), and ON minus those = OFF byte for byte"
for a in r1 r6; do
    q=leaf; [ "$a" = r6 ] && q=twin
    ( cd "$RF" && RIPWIRE_DEFS_ENRICH=0 "$BIN" "$RF" --no-cache --defs=$q 2>/dev/null ) >"$TMP/${a}off.xml"
    stripped="$( perl -pe 's/ e="\d+"//g; s/ by="[^"]*"//g; s/ d e=: last line\.//; s/ d by=: its callers[^.]*\.//' "$TMP/$a.xml" )"
    if [ ! -s "$TMP/${a}off.xml" ]; then no "K: OFF printed nothing ($a)"; elif grep -q ' e=\| by=' "$TMP/${a}off.xml"; then no "K: OFF still prints e= or by= ($a)"; elif [ "$stripped" = "$( cat "$TMP/${a}off.xml" )" ]; then ok "K: $a OFF = ON without e=/by= and their clauses, byte for byte"; else no "K: $a OFF differs from ON-minus-enrichment: $( diff <(printf '%s\n' "$stripped" | tr '>' '\n') <(tr '>' '\n' <"$TMP/${a}off.xml") | head -6 )"; fi
done
if [ "$( grep -c ' e="' "$TMP/r1.xml" )" -ge 1 ] && [ "$( grep -c ' by="' "$TMP/r6.xml" )" -ge 1 ]; then ok "K premise: ON prints e= and by= ($( grep -o ' by="' "$TMP/r6.xml" | wc -l | tr -d ' ' ) by= on r6)"; else no "K premise: ON printed no e= or no by="; fi

for f in r1 r3 r4 r5 r6 r1off; do xmllint --noout "$TMP/$f.xml" 2>/dev/null || no "R: $f.xml is not well-formed"; done

echo "-- (X) DEFS-DECL-TYPED (X5, owner 12-02): RIPWIRE_DEFS_DECL=typed adds decl= and one type= on the first row of a 1-2 group answer, typed languages"
# One root per language so a type name binds only its own fixture's definition. Each arm names what it saw; a negative counts its rows.
XF="$TMP/xfix"; mkdir -p "$XF/cpp" "$XF/amb" "$XF/rs" "$XF/go" "$XF/java" "$XF/cs" "$XF/py" "$XF/ts" "$XF/cuda" "$XF/metal"
cat >"$XF/cpp/dog.h" <<'EOF'
struct Animal
{
    int legs;
};

struct Dog : public Animal
{
    int age;
    void bark();
};

struct Foo
{
    int x;
};

class Owner
{
public:
    Owner( const Owner& other );
    Dog make() const;
    void merge( const Owner& other );
};
EOF
cat >"$XF/cpp/dog.cpp" <<'EOF'
#include "dog.h"
#include <string>

const Dog kRex{};
const std::string label = "x";

void Dog::bark()
{
    age = age + 1;
}

Owner::Owner( const Owner& other )
{
}

Dog Owner::make() const
{
    return kRex;
}

void Owner::merge( const Owner& other )
{
}

static const char* const kVeryLongDeclarationName_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa = "x";
EOF
for i in 1 2 3; do printf '#include "dog.h"\n\nDog trio()\n{\n    return Dog();\n}\n' >"$XF/cpp/trio$i.cpp"; done
for i in 1 2; do printf '#include "dog.h"\n\nDog duo()\n{\n    return Dog();\n}\n' >"$XF/cpp/duo$i.cpp"; done
printf 'struct Twin\n{\n    int a;\n};\n' >"$XF/amb/a.h"
printf 'struct Twin\n{\n    int b;\n};\n' >"$XF/amb/b.h"
printf '#include "a.h"\n\nconst Twin pair{};\n' >"$XF/amb/use.cpp"
cat >"$XF/rs/lib.rs" <<'EOF'
pub struct Dog {
    pub age: u32,
}

pub fn make_dog(name: &str) -> Dog {
    Dog { age: name.len() as u32 }
}
EOF
cat >"$XF/go/main.go" <<'EOF'
package main

import "net"

type Config struct {
	Port int
}

type Server struct {
	cfg *Config
}

func (s *Server) Use(c *Config) error {
	s.cfg = c
	return nil
}

func Listen(l net.Listener) {
}
EOF
printf 'class Dog {\n    int age;\n}\n\nclass Kennel {\n    static final Dog CHAMP = new Dog();\n}\n' >"$XF/java/Kennel.java"
printf 'class Dog\n{\n    public int Age;\n}\n\nclass Kennel\n{\n    public Dog Resident { get; set; }\n}\n' >"$XF/cs/Kennel.cs"
printf 'class Cat:\n    pass\n\n\ndef adopt_cat(name: str) -> Cat:\n    return Cat()\n' >"$XF/py/pets.py"
printf 'export class Bird {\n  wings = 2;\n}\n\nexport function adoptBird(name: string): Bird {\n  return new Bird();\n}\n' >"$XF/ts/pets.ts"
printf 'struct SimParams\n{\n    float gravity;\n    float damping;\n};\n' >"$XF/cuda/particles.cuh"
printf '#include "particles.cuh"\n\n__constant__ SimParams cudaParams;\n' >"$XF/cuda/particles.cu"
cat >"$XF/metal/store.metal" <<'EOF'
#include <metal_stdlib>
using namespace metal;

struct Store
{
    float value;
};

constant Store gStore = { 1.0 };

void fill( thread Store& s )
{
    s.value = 2.0;
}

kernel void run( device Store* out [[buffer(0)]] )
{
    fill( out[0] );
}
EOF
# xrun LANG MODE ARGS...: --defs on one language root under RIPWIRE_DEFS_DECL=MODE ("-" = unset)
xrun(){ local l="$1" m="$2"; shift 2
    if [ "$m" = - ]; then ( cd "$XF/$l" && env -u RIPWIRE_DEFS_DECL "$BIN" "$XF/$l" --no-cache "$@" 2>/dev/null )
    else ( cd "$XF/$l" && RIPWIRE_DEFS_DECL="$m" "$BIN" "$XF/$l" --no-cache "$@" 2>/dev/null ); fi; }
drow(){ body "$1" | grep -o '<d [^>]*>' | sed -n "${2:-1}p"; }
attr(){ printf '%s' "$1" | grep -o " $2=\"[^\"]*\"" | sed "s/^ $2=\"//; s/\"\$//; s/&lt;/</g; s/&gt;/>/g; s/&quot;/\"/g; s/&amp;/\\&/g"; }   # the value, XML entities read
xeq(){ # xeq TAG ROW ATTR WANT
    local got; got="$( attr "$2" "$3" )"
    if [ "$got" = "$4" ]; then ok "$1: $3=\"$4\""; else no "$1: $3 is [$got], want [$4]: $2"; fi; }
xnone(){ # xnone TAG FILE ATTR: the answer prints no ATTR= on any row, and has at least one row (premise)
    local n; n="$( body "$2" | grep -o '<d [^>]*>' | grep -c . )"
    if [ "$n" -eq 0 ]; then no "$1: premise: no <d> row at all"; elif body "$2" | grep -q " $3=\""; then no "$1: a row carries $3=: $( body "$2" | grep -o '<d [^>]*>' | head -3 )"; else ok "$1: none of $n row(s) carries $3="; fi; }

xrun cpp typed --defs=kRex >"$TMP/x2.xml"; r="$( drow "$TMP/x2.xml" )"
xeq "X2 C++ variable" "$r" decl "const Dog kRex{}"; xeq "X2 C++ variable" "$r" type "Dog@dog.h:6-10"
xrun cpp typed --defs=make >"$TMP/x3a.xml"; r="$( drow "$TMP/x3a.xml" )"
xeq "X3 C++ out-of-class method" "$r" decl "Dog Owner::make() const"; xeq "X3 C++ out-of-class method" "$r" type "Dog@dog.h:6-10"
xrun rs typed --defs=make_dog >"$TMP/x3b.xml"; r="$( drow "$TMP/x3b.xml" )"
xeq "X3 Rust fn" "$r" decl "pub fn make_dog(name: &str) -> Dog"; xeq "X3 Rust fn" "$r" type "Dog@lib.rs:1-3"
xrun go typed --defs=Use >"$TMP/x3c.xml"; r="$( drow "$TMP/x3c.xml" )"
xeq "X3 Go method (receiver *Server skipped: its own type)" "$r" type "Config@main.go:5-7"
if printf '%s' "$( attr "$r" decl )" | grep -q 'func (s \*Server) Use(c \*Config) error'; then ok "X3 Go method: decl= is the head as written"; else no "X3 Go method decl: $r"; fi
xrun java typed --defs=CHAMP >"$TMP/x3d.xml"; r="$( drow "$TMP/x3d.xml" )"
xeq "X3 Java field" "$r" decl "static final Dog CHAMP = new Dog()"; xeq "X3 Java field" "$r" type "Dog@Kennel.java:1-3"
xrun cs typed --defs=Resident >"$TMP/x3e.xml"; r="$( drow "$TMP/x3e.xml" )"
xeq "X3 C# property" "$r" decl "public Dog Resident { get; set; }"; xeq "X3 C# property" "$r" type "Dog@Kennel.cs:1-4"

xrun cpp typed --defs=Foo >"$TMP/x4a.xml"; xnone "X4 bare head (struct Foo)" "$TMP/x4a.xml" decl
xrun cpp typed --defs=Dog >"$TMP/x4b.xml"; r="$( drow "$TMP/x4b.xml" )"
xeq "X4 class with a base" "$r" decl "struct Dog : public Animal"; xeq "X4 class with a base" "$r" type "Animal@dog.h:1-4"

xrun cpp typed --defs=Owner::Owner >"$TMP/x5.xml"; r="$( drow "$TMP/x5.xml" )"
if printf '%s' "$r" | grep -q ' decl="Owner::Owner( const Owner&amp; other )"' && ! printf '%s' "$r" | grep -q ' type='; then ok "X5 own class: the copy constructor's decl= prints and no type=Owner"; else no "X5 own class: $r"; fi
xrun cpp typed --defs=merge >"$TMP/x5b.xml"; r="$( drow "$TMP/x5b.xml" )"
if [ "$( attr "$r" decl )" = "void Owner::merge( const Owner& other )" ] && ! printf '%s' "$r" | grep -q ' type='; then ok "X5 own class: Owner::merge( const Owner& ) prints decl= and no type=Owner (its owner, not a type it uses)"; else no "X5 own class (merge): $r"; fi

xrun amb typed --defs=pair >"$TMP/x6a.xml"; r="$( drow "$TMP/x6a.xml" )"
if [ "$( attr "$r" type )" = Twin ] && [ "$( attr "$r" type_defs )" = 2 ]; then ok "X6 ambiguous type: type=\"Twin\" type_defs=\"2\", no location"; else no "X6 ambiguous: $r"; fi
xrun cpp typed --defs=label >"$TMP/x6b.xml"; r="$( drow "$TMP/x6b.xml" )"
if [ "$( attr "$r" decl )" = 'const std::string label = "x"' ] && ! printf '%s' "$r" | grep -q ' type='; then ok "X6 external type: std::string -> decl= and no type="; else no "X6 external std::string: $r"; fi
xrun go typed --defs=Listen >"$TMP/x6c.xml"; r="$( drow "$TMP/x6c.xml" )"
if [ -n "$( attr "$r" decl )" ] && ! printf '%s' "$r" | grep -q ' type='; then ok "X6 external type: net.Listener -> decl= and no type="; else no "X6 external net.Listener: $r"; fi

xrun cpp typed --defs=trio >"$TMP/x7a.xml"
if [ "$( body "$TMP/x7a.xml" | grep -c '<name q="trio" defs="3"' )" -eq 1 ]; then xnone "X7 three definition groups" "$TMP/x7a.xml" decl; else no "X7 premise: trio is not 3 groups"; fi
xrun cpp typed --defs=duo >"$TMP/x7b.xml"
if [ -n "$( attr "$( drow "$TMP/x7b.xml" 1 )" decl )" ] && [ -n "$( drow "$TMP/x7b.xml" 2 )" ] && [ -z "$( attr "$( drow "$TMP/x7b.xml" 2 )" decl )" ]; then ok "X7 two groups: decl= on the first row only"; else no "X7 duo: $( body "$TMP/x7b.xml" | grep -o '<d [^>]*>' )"; fi

xrun py typed --defs=adopt_cat >"$TMP/x8a.xml"; xnone "X8 Python under typed" "$TMP/x8a.xml" decl
xrun ts typed --defs=adoptBird >"$TMP/x8b.xml"; xnone "X8 TypeScript under typed" "$TMP/x8b.xml" decl
xrun py 1 --defs=adopt_cat >"$TMP/x8c.xml"; r="$( drow "$TMP/x8c.xml" )"
xeq "X8 Python under =1" "$r" decl "def adopt_cat(name: str) -> Cat"; xeq "X8 Python under =1" "$r" type "Cat@pets.py:1-2"
xrun ts 1 --defs=adoptBird >"$TMP/x8d.xml"; r="$( drow "$TMP/x8d.xml" )"
if [ -n "$( attr "$r" decl )" ] && [ "$( attr "$r" type )" = "Bird@pets.ts:1-3" ]; then ok "X8 TypeScript under =1: decl= and type=Bird@pets.ts:1-3"; else no "X8 TS =1: $r"; fi
xrun cpp 1 --defs=kRex >"$TMP/x8e.xml"
if grep -q ' decl="' "$TMP/x2.xml" && cmp -s "$TMP/x2.xml" "$TMP/x8e.xml"; then ok "X8 =1 on a typed language = typed, byte for byte"; else no "X8 =1 differs from typed on C++, or typed printed no decl= (premise)"; fi

xrun cuda typed --defs=cudaParams >"$TMP/x9a.xml"; r="$( drow "$TMP/x9a.xml" )"
xeq "X9 CUDA __constant__" "$r" decl "__constant__ SimParams cudaParams"; xeq "X9 CUDA __constant__" "$r" type "SimParams@particles.cuh:1-5"
xrun metal typed --defs=Store >"$TMP/x9b.xml"; xrun metal - --defs=Store >"$TMP/x9boff.xml"
if [ -s "$TMP/x9b.xml" ] && cmp -s "$TMP/x9b.xml" "$TMP/x9boff.xml"; then ok "X9 Metal: --defs=Store is unchanged under typed (a bare struct head)"; else no "X9 Metal --defs=Store changed: $( drow "$TMP/x9b.xml" )"; fi
xrun metal typed --defs=fill >"$TMP/x9d.xml"; r="$( drow "$TMP/x9d.xml" )"
xeq "X9 Metal: type= survives the thread address space (thread Store& s; DESIGN section 6 pin)" "$r" type "Store@store.metal:4-7"
xrun metal typed --defs=run >"$TMP/x9c.xml"; r="$( drow "$TMP/x9c.xml" )"
xeq "X9 Metal: type= survives the device address space (device Store* out)" "$r" type "Store@store.metal:4-7"
# KNOWN-GAP pin: a Metal program-scope `constant Store gStore` is not indexed (extraction, not this lever): no row, either switch value.
xrun metal typed --defs=gStore >"$TMP/x9e.xml"
if grep -q 'found="0"' "$TMP/x9e.xml"; then ok "X9 KNOWN-GAP: a Metal program-scope constant global is not indexed (found=0); flip this pin when it is"; else no "X9 KNOWN-GAP flipped: gStore now has a row: $( drow "$TMP/x9e.xml" )"; fi

xrun cpp typed --defs=kVeryLongDeclarationName_aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa --legend=full >"$TMP/x10.xml"
r="$( drow "$TMP/x10.xml" )"; d="$( attr "$r" decl )"
if [ "$( attr "$r" decl_cut )" = 1 ] && [ "$( printf '%s' "$d" | LC_ALL=C wc -c | tr -d ' ' )" -eq 123 ]; then ok "X10 cut: decl= is 120 B + the ellipsis, decl_cut=\"1\""; else no "X10 cut: $( printf '%s' "$d" | LC_ALL=C wc -c ) B: $r"; fi
if grep -q 'decl_cut=1: cut at 120 bytes' "$TMP/x10.xml"; then ok "X10 the full legend states the 120 B cut when a row is cut"; else no "X10 full legend lacks the decl_cut clause"; fi
xrun cpp typed --defs=kRex --legend=full >"$TMP/x10b.xml"
if grep -q 'decl= its declaration as written' "$TMP/x10b.xml" && ! grep -q 'decl_cut' "$TMP/x10b.xml"; then ok "X10 present-only: an uncut decl= carries no decl_cut clause"; else no "X10 present-only decl_cut"; fi
if grep -q 'd decl=: its declaration' "$TMP/x2.xml" && grep -q 'd type=Name@file:L-E' "$TMP/x2.xml" && ! grep -q 'decl_cut\|type_defs' "$TMP/x2.xml"; then ok "X10 compact legend: decl= and type= defined, no decl_cut/type_defs clause"; else no "X10 compact legend on rex: $( grep -o '<!--.*-->' "$TMP/x2.xml" | head -c 400 )"; fi

xrun cpp typed --defs=Foo --legend=full >"$TMP/x11.xml"; xrun cpp - --defs=Foo --legend=full >"$TMP/x11off.xml"
if [ -s "$TMP/x11.xml" ] && cmp -s "$TMP/x11.xml" "$TMP/x11off.xml"; then ok "X11 legend present-only: an answer with no decl= is byte-identical to OFF (full legend)"; else no "X11: typed Foo differs from OFF"; fi

echo "-- (X13-X15) no wrong type=: a namesake of another language, a parameter's name, a generic parameter (each names an in-tree type here)"
mkdir -p "$XF/mix" "$XF/param" "$XF/gen" "$XF/genj"
printf 'syntax = "proto3";\n\nmessage Type {\n  int32 v = 1;\n}\n' >"$XF/mix/bag.proto"
printf 'class Holder {\n    public final Type getType() {\n        return null;\n    }\n}\n' >"$XF/mix/Holder.java"
printf 'struct key\n{\n    int v;\n};\n\nunsigned lookupPort( const char* key )\n{\n    return 0;\n}\n' >"$XF/param/port.cpp"
printf 'pub struct T {\n    pub v: u32,\n}\n\npub struct Out {\n    pub v: u32,\n}\n\npub fn wrap<T: Clone>(v: T) -> Out {\n    Out { v: 0 }\n}\n' >"$XF/gen/lib.rs"
printf 'class T {\n}\n\nclass Out {\n}\n\nclass Conv {\n    public static <T> Out convert(T in) {\n        return null;\n    }\n}\n' >"$XF/genj/Conv.java"
xrun mix typed --defs=getType >"$TMP/x13.xml"; r="$( drow "$TMP/x13.xml" )"
if [ "$( attr "$r" decl )" = "public final Type getType()" ] && ! printf '%s' "$r" | grep -q ' type='; then ok "X13 a proto message Type is no type of a Java method (language-incompatible): decl= and no type="; else no "X13 language: $r"; fi
xrun param typed --defs=lookupPort >"$TMP/x14.xml"; r="$( drow "$TMP/x14.xml" )"
if [ "$( attr "$r" decl )" = "unsigned lookupPort( const char* key )" ] && ! printf '%s' "$r" | grep -q ' type='; then ok "X14 a parameter's name (key) is no type even where a struct key exists: decl= and no type="; else no "X14 declarator: $r"; fi
xrun gen typed --defs=wrap >"$TMP/x15.xml"; r="$( drow "$TMP/x15.xml" )"
xeq "X15 a Rust generic parameter T is skipped (an in-tree struct T exists)" "$r" type "Out@lib.rs:5-7"
xrun genj typed --defs=convert >"$TMP/x15j.xml"; r="$( drow "$TMP/x15j.xml" )"
xeq "X15 a Java generic parameter <T> after a modifier is skipped (an in-tree class T exists)" "$r" type "Out@Conv.java:4-5"

echo "-- (X1) OFF: unset and =0 are the same bytes, and ON minus decl=/type= and their clauses = OFF (each query, both legends)"
nx=0
for q in cpp:kRex cpp:make cpp:Dog cpp:Owner::Owner cpp:duo cpp:label amb:pair rs:make_dog go:Use java:CHAMP cs:Resident cuda:cudaParams metal:fill; do
    l="${q%%:*}"; n="${q#*:}"
    for lg in compact full; do
        xrun "$l" - --defs="$n" --legend=$lg >"$TMP/o1.xml"; ( cd "$XF/$l" && RIPWIRE_DEFS_DECL=0 "$BIN" "$XF/$l" --no-cache --defs="$n" --legend=$lg 2>/dev/null ) >"$TMP/o0.xml"
        xrun "$l" typed --defs="$n" --legend=$lg >"$TMP/on.xml"
        perl -pe 's/ decl="[^"]*"//g; s/ decl_cut="1"//g; s/ type="[^"]*"//g; s/ type_defs="\d+"//g; s/ d decl=: [^.]*\.//; s/ d decl_cut=1: [^.]*\.//; s/ d type=Name\@file:L-E: [^.]*\.//; s/ d type_defs=N: [^.]*\.//; s/decl= its declaration as written, one line(; decl_cut=1: cut at 120 bytes)?\. //; s/type= the first type decl= writes[^.]*\. //; s/type_defs=N: that name binds[^.]*\. //' "$TMP/on.xml" >"$TMP/onx.xml"
        if [ ! -s "$TMP/o1.xml" ] || ! cmp -s "$TMP/o1.xml" "$TMP/o0.xml"; then no "X1 $q ($lg): unset and =0 differ or are empty"
        elif grep -q ' decl=\| type=' "$TMP/o1.xml"; then no "X1 $q ($lg): OFF prints decl= or type="
        elif ! cmp -s "$TMP/onx.xml" "$TMP/o1.xml"; then no "X1 $q ($lg): ON minus decl/type != OFF: $( diff <(tr '>' '\n' <"$TMP/onx.xml") <(tr '>' '\n' <"$TMP/o1.xml") | head -4 )"
        elif ! grep -q ' decl="' "$TMP/on.xml"; then no "X1 premise: typed printed no decl= on $q ($lg), so the comparison proves nothing"
        else nx=$(( nx + 1 )); fi
    done
done
if [ "$nx" -eq 26 ]; then ok "X1: 26 of 26 answers: unset = 0, no decl=/type= OFF, ON minus them = OFF"; else no "X1: $nx of 26 answers held"; fi
( cd "$XF/cpp" && RIPWIRE_DEFS_DECL=typed RIPWIRE_DEFS_ENRICH=0 "$BIN" "$XF/cpp" --no-cache --defs=kRex 2>/dev/null ) >"$TMP/xk.xml"
( cd "$XF/cpp" && RIPWIRE_DEFS_ENRICH=0 "$BIN" "$XF/cpp" --no-cache --defs=kRex 2>/dev/null ) >"$TMP/xk0.xml"
( cd "$XF/cpp" && RIPWIRE_DEFS_DECL=typed "$BIN" "$XF/cpp" --no-cache --defs=kRex 2>/dev/null ) >"$TMP/xk1.xml"
if [ -s "$TMP/xk.xml" ] && cmp -s "$TMP/xk.xml" "$TMP/xk0.xml" && grep -q ' decl="' "$TMP/xk1.xml"; then ok "X1: RIPWIRE_DEFS_ENRICH=0 wins over RIPWIRE_DEFS_DECL=typed (the pre-#943 answer)"; else no "X1: the kill switch does not win over typed (or typed printed no decl= without it: premise)"; fi

echo "-- (X12) the same keys on --json and MCP find_symbol (surface parity), nothing with the switch off"
xrun cpp typed --defs=kRex --json >"$TMP/xj.json"; xrun cpp - --defs=kRex --json >"$TMP/xj0.json"
mcpq(){ printf '{"jsonrpc":"2.0","id":0,"method":"initialize","params":{}}\n{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"find_symbol","arguments":{"path":"%s","symbol":"%s"}}}\n' "$XF/$1" "$2" \
    | ( cd "$XF/$1" && perl -e 'alarm 120; exec @ARGV' "$BIN" --mcp 2>/dev/null ) | tail -1; }
RIPWIRE_DEFS_DECL=typed mcpq cpp kRex >"$TMP/xm.json"; env -u RIPWIRE_DEFS_DECL bash -c "$( declare -f mcpq ); XF='$XF' BIN='$BIN' mcpq cpp kRex" >"$TMP/xm0.json"
par="$( python3 - "$TMP/x2.xml" "$TMP/xj.json" "$TMP/xj0.json" "$TMP/xm.json" "$TMP/xm0.json" <<'PY'
import html, json, re, sys
x = open(sys.argv[1]).read(); row = re.search(r'<d [^>]*>', re.sub(r'<!--.*?-->', '', x, flags=re.S)).group(0)
xa = {k: html.unescape(v) for k, v in re.findall(r' (decl|type)="([^"]*)"', row)}
j = json.load(open(sys.argv[2]))["names"][0]["rows"][0]; j0 = json.load(open(sys.argv[3]))["names"][0]["rows"][0]
def mcp(p):
    t = json.loads(open(p).read())["result"]["content"][0]["text"]; return json.loads(t)["symbol"]
m = mcp(sys.argv[4]); m0 = mcp(sys.argv[5])
ja = {k: j[k] for k in ("decl", "type") if k in j}; ma = {k: m[k] for k in ("decl", "type") if k in m}
off = [k for k in ("decl", "type", "decl_cut", "type_defs") if k in j0 or k in m0]
print("ok" if len(xa) == 2 and xa == ja == ma and not off else f"xml={xa} json={ja} mcp={ma} off_keys={off}")
PY
)"
if [ "$par" = ok ]; then ok "X12: XML row, --json row and MCP find_symbol's symbol carry the same decl/type (2 keys); OFF carries none on either"; else no "X12 parity: $par"; fi
for f in x2 x3a x3b x3c x3d x3e x4b x5 x5b x13 x14 x15 x15j x6a x7b x8c x9a x9c x9d x9e x10 x10b; do xmllint --noout "$TMP/$f.xml" 2>/dev/null || no "X: $f.xml is not well-formed"; done

[ "$fail" -eq 0 ] && echo "defslookupcheck: OK" || echo "defslookupcheck: FAILURES above"
exit "$fail"
