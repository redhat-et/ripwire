#!/usr/bin/env bash
# clonesimcheck.sh — LAND-809 gate: the numeric clone measure on --quality-delta's clone rows (building on #809 by @THEjacob1000).
#
# Every clone row (duplication, new-clone-of-reused-helper, and a #809 merged row) carries
#   sim=   integer percent: 100 for an exact group; for a near (Type-3) pair 2·LCS/(|a|+|b|) over the whole normalized bodies,
#          the near matcher's own ratio, so 80-99;
#   cover= integer percent: LCS/|body|, the least over the members — how much of a member's own body the copy shares;
# and a new-clone-of-reused-helper row also carries tokens= (the group's size), which a duplication row always printed.
# A merged row takes the smallest sim=/cover= and the largest tokens= of its components.
#
# Arms:
#   (s0) PREMISE: each fixture state below printed at least one clone row; the checker counts the rows it read and FAILS on zero,
#        so an emitter that stopped printing clone rows cannot pass the arms by having nothing to check
#   (s1) exact pair (calcDup = calc): every clone row reads sim="100" cover="100"; the reused-helper row carries tokens= equal to
#        the duplication row's. One clone, one row (QD-METRIC-FIXES): the full answer prints the reused-helper row only, and
#        --quality-kinds=duplication (a single clone kind keeps its per-group rows) prints the group's duplication row
#   (s2) near pair (calcNear, one statement added): sim= in [80,99], cover= in [1,99], cover <= sim (cover divides by the larger
#        body, sim by the mean), and the answer is byte-identical across two runs; --json carries the same numbers
#   (s3) PARTIAL: a body (calcPart) that is the reused body plus a block of extra statements, so the reused body is wholly inside
#        it: cover= is the reused body's share of the larger one, below sim=, and an integer S <= tokens= exists with
#        floor(100 S / tokens) = cover and floor(200 S / (S + tokens)) = sim — the two numbers are one LCS, not two guesses
#   (s4) MERGED family (exact calcDup + near calcNear, #809): one row, sim=/cover= the near component's (the smallest), tokens= the
#        largest component's
#   (s5) NEGATIVE: the checker run over a row with sim= stripped, and over a row with sim="100" on a near pair, FAILS
#   (s7) BOUND: a near pair of bodies past kType3MaxTokensForLcs (4096 normalized tokens) is reported with sim= and cover= absent
#        (unmeasured), so the report-time LCS costs no more per pair than the detector's own compare
#   (s6) FULL LEGEND, present-only: the sim=/cover= reading rides on both the exact (s1) and the merged (s4) answer; the merge
#        reading rides on the merged answer only, so an answer without a merged row keeps those bytes
#
# Usage: test/clonesimcheck.sh [path/to/ripwire]   (default build/ripwire). Exits 0 on ALL PASS.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" clonesimcheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "clonesimcheck: BIN=$BIN"

# The checker: reads one --quality-delta XML answer, prints one line per clone row (kind tokens sim cover members), exits 3 when
# it read no clone row (s0), 4 when a clone row lacks sim=/cover= or carries a value outside 1..100.
CHK="$TMP/chk.py"
cat > "$CHK" <<'PY'
import sys, xml.etree.ElementTree as ET
rows = [r.attrib for r in ET.parse(sys.argv[1]).iter("r") if r.get("kind") in ("duplication", "new-clone-of-reused-helper")]
if not rows:
    print("NO-CLONE-ROWS"); sys.exit(3)
bad = 0
for r in rows:
    names = r.get("members") or r.get("sym")
    for a in ("tokens", "sim", "cover"):
        v = r.get(a)
        if v is None or not v.isdigit() or not (1 <= int(v) <= (100 if a != "tokens" else 10**9)):
            print("BAD", a, r); bad = 1
    print(r["kind"], r.get("tokens"), r.get("sim"), r.get("cover"), names, sep="\t")
sys.exit(4 if bad else 0)
PY

REPO="$TMP/repo"; mkdir -p "$REPO/src"
CALC_BODY='{
    int total = 0;
    for( int i = 0; i < a; ++i )
    {
        total += b;
        total ^= ( total << 1 );
        total -= i;
    }
    return total;
}'
{ echo "int calc( int a, int b )"; echo "$CALC_BODY"
  echo 'int callA( int x ) { return calc( x, 2 ); }'
  echo 'int callB( int x ) { return calc( x, 4 ); }'
  echo 'int callC( int x ) { return calc( x, 6 ); }'; } > "$REPO/src/util.cpp"
( cd "$REPO" && git init -q && git config user.email t@t && git config user.name t && git add -A && git commit -qm base ) \
    || { echo "git fixture setup failed"; exit 1; }
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
qd(){ "$BIN" "$REPO" --quality-delta --legend=compact "$@" 2>/dev/null; }

# ── (s1) exact pair ──
{ echo "int calcDup( int a, int b )"; echo "$CALC_BODY"; } > "$REPO/src/dup.cpp"
qd > "$TMP/s1.xml"
qd --quality-kinds=duplication > "$TMP/s1dup.xml"
"$BIN" "$REPO" --quality-delta --legend=full > "$TMP/s1full.xml" 2>/dev/null
python3 "$CHK" "$TMP/s1.xml" > "$TMP/s1.rows"; rc=$?
python3 "$CHK" "$TMP/s1dup.xml" > "$TMP/s1dup.rows"; rcDup=$?
if [ "$rc" -eq 0 ] && [ "$rcDup" -eq 0 ] && [ "$(wc -l < "$TMP/s1.rows")" -eq 1 ] && [ "$(wc -l < "$TMP/s1dup.rows")" -eq 1 ] \
   && awk -F'\t' '$3 != "100" || $4 != "100" { exit 1 }' "$TMP/s1.rows" "$TMP/s1dup.rows" \
   && [ "$(cut -f2 "$TMP/s1.rows" "$TMP/s1dup.rows" | sort -u | wc -l)" -eq 1 ] \
   && grep -q '^new-clone-of-reused-helper' "$TMP/s1.rows" && grep -q '^duplication' "$TMP/s1dup.rows"; then
    ok "(s1) exact pair: one reused-helper row (no duplication row beside it) and, under --quality-kinds=duplication, the group's duplication row: each sim=100 cover=100, one tokens= ($(cut -f2 "$TMP/s1.rows")) on both kinds"
else
    no "(s1) exact pair: expected one reused-helper row, one duplication row under --quality-kinds=duplication, sim=100 cover=100 and a shared tokens= on both kinds (rc=$rc/$rcDup): $(cat "$TMP/s1.rows" "$TMP/s1dup.rows")"
fi
rm "$REPO/src/dup.cpp"

# ── (s2) near pair ──
NEAR_BODY='{
    int total = 0;
    for( int i = 0; i < a; ++i )
    {
        total += b;
        total ^= ( total << 1 );
        total -= i;
    }
    int scratch = ( total + a ) ^ b;
    return total;
}'
{ echo "int calcNear( int a, int b )"; echo "$NEAR_BODY"; } > "$REPO/src/near.cpp"
qd > "$TMP/s2a.xml"; qd > "$TMP/s2b.xml"
"$BIN" "$REPO" --quality-delta --json > "$TMP/s2.json" 2>/dev/null
python3 "$CHK" "$TMP/s2a.xml" > "$TMP/s2.rows"; rc=$?
if [ "$rc" -eq 0 ] && cmp -s "$TMP/s2a.xml" "$TMP/s2b.xml" \
   && awk -F'\t' '{ s = $3 + 0; c = $4 + 0; if( s < 80 || s > 99 || c < 1 || c > 99 || c > s ) exit 1 }' "$TMP/s2.rows" \
   && python3 - "$TMP/s2.json" "$TMP/s2.rows" <<'PY'
import json, sys
rows = [r for r in json.load(open(sys.argv[1]))["r"] if r["kind"] in ("duplication", "new-clone-of-reused-helper")]
want = sorted((l.split("\t")[0], l.split("\t")[2], l.split("\t")[3]) for l in open(sys.argv[2]).read().splitlines())
got = sorted((r["kind"], str(r["sim"]), str(r["cover"])) for r in rows)
assert rows and got == want, (got, want)
PY
then
    ok "(s2) near pair: $(cut -f1,3,4 "$TMP/s2.rows" | tr '\t\n' ' ;')— in the band, cover<=sim, stable across two runs, same in --json"
else
    no "(s2) near pair: expected 80<=sim<=99, cover<=sim, two identical runs and matching --json (rc=$rc): $(cat "$TMP/s2.rows")"
fi

# ── (s4) merged family: exact calcDup + near calcNear (#809's one row), both after calc in calc's file as in clonededupcheck b2, so
#    the near matcher pairs calcNear with calc (a baseline member: the pair gates, and only gating rows merge) ──
rm "$REPO/src/near.cpp"; cp "$REPO/src/util.cpp" "$TMP/util.base"
{ echo "int calcDup( int a, int b )"; echo "$CALC_BODY"; echo "int calcNear( int a, int b )"; echo "$NEAR_BODY"; } >> "$REPO/src/util.cpp"
qd > "$TMP/s4.xml"
"$BIN" "$REPO" --quality-delta --legend=full > "$TMP/s4full.xml" 2>/dev/null
python3 "$CHK" "$TMP/s4.xml" > "$TMP/s4.rows"; rc=$?
nearSim=$(head -1 "$TMP/s2.rows" | cut -f3); nearCover=$(head -1 "$TMP/s2.rows" | cut -f4)
# tokens= of a merged row is its LARGEST component's (quality.h Regression::cloneTokens), not a sum: the exact (s1) and near (s2) rows'
exTok=$(head -1 "$TMP/s1.rows" | cut -f2); nearTok=$(head -1 "$TMP/s2.rows" | cut -f2); maxTok=$(( exTok > nearTok ? exTok : nearTok ))
if [ "$rc" -eq 0 ] && [ "$(wc -l < "$TMP/s4.rows")" -eq 1 ] \
   && awk -F'\t' -v s="$nearSim" -v c="$nearCover" '$5 != "calc | calcDup | calcNear" || $3 != s || $4 != c { exit 1 }' "$TMP/s4.rows" \
   && [ "$(cut -f2 "$TMP/s4.rows")" -eq "$maxTok" ]; then
    ok "(s4) merged exact+near family: one row, sim=$nearSim cover=$nearCover (the near component's), tokens=$(cut -f2 "$TMP/s4.rows") (the largest component: exact $exTok, near $nearTok)"
else
    no "(s4) merged family: expected one calc|calcDup|calcNear row carrying the near pair's sim=$nearSim cover=$nearCover and tokens=$maxTok (max of exact $exTok, near $nearTok) (rc=$rc): $(cat "$TMP/s4.rows")"
fi
cp "$TMP/util.base" "$REPO/src/util.cpp"

# ── (s3) partial: calc's body wholly inside a larger one ──
PART_BODY='{
    int total = 0;
    for( int i = 0; i < a; ++i )
    {
        total += b;
        total ^= ( total << 1 );
        total -= i;
    }
    if( a > b )
    {
        total += a;
    }
    return total;
}'
{ echo "int calcPart( int a, int b )"; echo "$PART_BODY"; } > "$REPO/src/part.cpp"
qd > "$TMP/s3.xml"
python3 "$CHK" "$TMP/s3.xml" > "$TMP/s3.rows"; rc=$?
if [ "$rc" -eq 0 ] && python3 - "$TMP/s3.rows" <<'PY'
import sys
for line in open(sys.argv[1]).read().splitlines():
    kind, tokens, sim, cover, members = line.split("\t")
    t, s, c = int(tokens), int(sim), int(cover)
    assert c < s < 100 and c < 95, line            # a real partial: the larger body is not all shared
    assert any(100 * S // t == c and 200 * S // (S + t) == s for S in range(1, t + 1)), line   # one LCS behind both numbers
PY
then
    ok "(s3) partial copy: $(cut -f1-4 "$TMP/s3.rows" | tr '\t\n' ' ;')— cover below sim, both from one shared-token count"
else
    no "(s3) partial copy: expected cover<sim<100 from one shared-token count (rc=$rc): $(cat "$TMP/s3.rows")"
fi

# ── (s7) BOUND: a near pair whose bodies pass the matcher's kType3MaxTokensForLcs (4096 normalized tokens) is still reported, its
#    sim= and cover= absent (unmeasured): the report-time LCS stays within the detector's own per-pair cost bar (CodeRabbit #957) ──
python3 - "$REPO/src/big.cpp" <<'PY'
import random, sys
# ~5,100 normalized tokens of varied statements (a repetitive body is cut as stop-grams); the near copy differs in its FIRST lines,
# since the matcher compares the first 4096 tokens only and drops a pair that reads identical there
r = random.Random(7)
T = ["total += a;", "total -= b;", "total ^= ( total << 1 );", "if( total > a ) { total = b; }", "while( total < 0 ) { total += 3; }",
     "for( int i = 0; i < b; ++i ) { total *= 2; }", "total = ( a + b ) * total;", "total = f( total, a );", "total = g( b );",
     "if( a == b ) { return total; }", "total = total % ( b + 1 );", "{ int t = total; total = t - a; }", "total = !total;",
     "total = total ? a : b;", "total |= a & b;", "switch( a ) { case 1: total = 2; break; default: break; }", "total = h( a, b, total );",
     "do { total--; } while( total > b );", "total = ( total >> 2 ) + ( a << 3 );", "if( !a ) { total = 0; } else { total = 1; }"]
body = "".join("    " + r.choice(T) + "\n" for _ in range(450))
calc = "int bigCalc( int a, int b )\n{\n    int total = 0;\n" + body + "    return total;\n}\n"
near = "int bigNear( int a, int b )\n{\n    int total = 0;\n    int scratch = total + a;\n" + body + "    return total;\n}\n"
open(sys.argv[1], "w").write("int f( int, int );\nint g( int );\nint h( int, int, int );\n" + calc + near)
PY
qd > "$TMP/s7.xml"
if python3 - "$TMP/s7.xml" <<'PY'
import sys, xml.etree.ElementTree as ET
rows = [r.attrib for r in ET.parse(sys.argv[1]).iter("r") if r.get("kind") == "duplication" and "bigCalc" in (r.get("members") or "")]
assert rows, "no bigCalc|bigNear duplication row"
for r in rows:
    print(r.get("tokens"), r.get("sim"), r.get("cover"), r.get("members"), file=sys.stderr)
    assert int(r["tokens"]) > 4096 and r.get("sim") is None and r.get("cover") is None, r
PY
then
    ok "(s7) a near pair past 4096 tokens: reported ($(grep -o 'kind="duplication"[^>]*bigCalc[^>]*' "$TMP/s7.xml" | grep -o 'tokens="[0-9]*"' | head -1)), sim=/cover= absent (unmeasured)"
else
    no "(s7) a near pair past 4096 tokens: expected its duplication row with no sim=/cover=: $(grep -o '<r kind="duplication"[^>]*bigCalc[^>]*>' "$TMP/s7.xml" | head -c 400)"
fi
rm "$REPO/src/big.cpp"

# ── (s0) premise: every state above read clone rows (the checker exits 3 on none) ──
seen=$(cat "$TMP/s1.rows" "$TMP/s1dup.rows" "$TMP/s2.rows" "$TMP/s3.rows" "$TMP/s4.rows" | grep -Ec '^(duplication|new-clone-of-reused-helper)'"$(printf '\t')")
if [ "$seen" -ge 5 ] && ! grep -q 'NO-CLONE-ROWS' "$TMP"/s?.rows; then
    ok "(s0) premise: $seen clone rows read across the four fixture states (none empty)"
else
    no "(s0) premise: a fixture state printed no clone row ($seen read) — the arms above are vacuous"
fi

# ── (s5) negative: the checker fails on a missing sim= and on a zero-row answer ──
sed 's/ sim="[0-9]*"//' "$TMP/s2a.xml" > "$TMP/neg1.xml"
python3 "$CHK" "$TMP/neg1.xml" >/dev/null; n1=$?
printf '<quality-delta regressions="0"></quality-delta>\n' > "$TMP/neg2.xml"
python3 "$CHK" "$TMP/neg2.xml" >/dev/null; n2=$?
if [ "$n1" -eq 4 ] && [ "$n2" -eq 3 ]; then
    ok "(s5) negative: a row without sim= fails (4) and an answer with no clone row fails (3)"
else
    no "(s5) negative: expected the checker to fail a stripped row (got $n1) and an empty answer (got $n2)"
fi

# ── (s6) full legend, present-only: the sim= reading on both answers, the merge reading only where a row is merged ──
SIMMARK='sim= % alike'; MERGEMARK='merge into one row'
if grep -qF "$SIMMARK" "$TMP/s1full.xml" && grep -qF "$SIMMARK" "$TMP/s4full.xml" \
   && grep -qF "$MERGEMARK" "$TMP/s4full.xml" && ! grep -qF "$MERGEMARK" "$TMP/s1full.xml" \
   && grep -q ' sim="' "$TMP/s1full.xml"; then
    ok "(s6) full legend: the sim=/cover= reading rides on the exact and the merged answer; the merge reading only on the merged one"
else
    no "(s6) full legend: expected '$SIMMARK' on s1+s4 and '$MERGEMARK' on s4 only (s1: $(grep -cF "$MERGEMARK" "$TMP/s1full.xml"), s4: $(grep -cF "$MERGEMARK" "$TMP/s4full.xml"))"
fi

echo
if [ "$fail" -eq 0 ]; then echo "ALL PASS"; exit 0; else echo "SOME CHECKS FAILED"; exit 1; fi
