#!/usr/bin/env bash
# smalicheck.sh — smali ingest gate.
#
# Synthetic apktool-shaped fixture (test/smalifix/), not a decoded APK:
#   A.smali     — Lcom/example/A; with <init>, addOne(I)I, addTwo(I)I.
#                 addTwo invokes Lcom/example/A; -> addOne(I)I (spaces around ->).
#   Decoy.smali — Lcom/example/Decoy;->addOne(I)I, which must not receive that edge.
#   R.smali     — Lcom/example/R; with an abstract run()V: a method with no statements stays bodyless;
#                 and an abstract tagged()V whose only child after the signature is an .annotation block;
#                 an abstract noted()V holding only a comment (bodyless); lead()V, a comment then return-void (bodied).
#
# Indexed names keep the class and the JVM descriptor, so <init> stays intact and a
# bare addOne does not collide across classes. Fields, const-string, switches,
# annotations, .super, and .implements are not symbols.
#
# Usage:
#   test/smalicheck.sh
#   RIPWIRE_BIN=asan/ripwire test/smalicheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/smalifix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" smalicheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required for XML assertions"; exit 2; }
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }

echo "smalicheck: BIN=$BIN  FIX=$FIX"

CLS='Lcom/example/A;'
INIT='Lcom/example/A;-><init>()V'
ONE='Lcom/example/A;->addOne(I)I'
TWO='Lcom/example/A;->addTwo(I)I'
DECOY_CLS='Lcom/example/Decoy;'
DECOY_ONE='Lcom/example/Decoy;->addOne(I)I'

MAP_OUT="$TMP/map.xml"
"$BIN" "$FIX" --no-cache >"$MAP_OUT" 2>"$TMP/map.err"
MAP_EXIT=$?
if [ "$MAP_EXIT" -eq 0 ]; then ok "default map: exits 0"; else no "default map: exited $MAP_EXIT: $( cat "$TMP/map.err" )"; fi

if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout "$MAP_OUT"; then ok "default map: passes xmllint --noout"; else no "default map: xmllint failed"; fi
else
    ok "default map: xmllint absent — skipped"
fi

[ -s "$TMP/map.err" ] && no "default map: unexpected stderr: $( cat "$TMP/map.err" )" || ok "default map: clean stderr"

python3 - "$MAP_OUT" "$CLS" "$INIT" "$ONE" "$TWO" "$DECOY_CLS" "$DECOY_ONE" <<'PYEOF' >"$TMP/parsed"
import sys, xml.etree.ElementTree as ET
xml_path, cls, init, one, two, decoy_cls, decoy_one = sys.argv[1:]
root = ET.parse(xml_path).getroot()
by_file = {}
for f in root.iter("f"):
    name = f.get("p", "").rsplit("/", 1)[-1]
    syms = []
    for s in f.findall("s"):
        calls = [c.get("n") for c in s.findall("c")]
        syms.append({"t": s.get("t"), "n": s.get("n"), "calls": calls})
    by_file[name] = syms

def report(file_name, expected):
    syms = by_file.get(file_name, [])
    names = [s["n"] for s in syms]
    missing = [n for n in expected if n not in names]
    extra = [n for n in names if n not in expected]
    kinds_ok = all(any(s["n"] == n and s["t"] == t for s in syms) for n, t in expected.items())
    print("FILE:%s SYMS:%d MISSING:%s EXTRA:%s KINDS:%s" % (
        file_name, len(syms),
        ",".join(missing) or "none",
        ",".join(extra) or "none",
        kinds_ok))

report("A.smali", {cls: "cls", init: "method", one: "method", two: "method"})
report("Decoy.smali", {decoy_cls: "cls", decoy_one: "method"})
a = by_file.get("A.smali", [])
edge_n = sum(s["calls"].count(one) for s in a if s["n"] == two)
decoy_hit = sum(s["calls"].count(decoy_one) for s in a if s["n"] == two)
print("EDGE_N:%d DECOY_HIT:%d" % (edge_n, decoy_hit))
PYEOF
cat "$TMP/parsed"

grep -q 'FILE:A.smali SYMS:4 MISSING:none EXTRA:none KINDS:True' "$TMP/parsed" \
    && ok "A.smali: class, <init>, addOne, addTwo — qualified, no extras" \
    || no "A.smali: expected those four symbols: $( grep 'FILE:A.smali' "$TMP/parsed" )"
grep -q 'FILE:Decoy.smali SYMS:2 MISSING:none EXTRA:none KINDS:True' "$TMP/parsed" \
    && ok "Decoy.smali: class and its own addOne" \
    || no "Decoy.smali: expected class + addOne: $( grep 'FILE:Decoy.smali' "$TMP/parsed" )"
grep -q 'EDGE_N:1 DECOY_HIT:0' "$TMP/parsed" \
    && ok "addTwo calls A.addOne once and not Decoy.addOne" \
    || no "edge: $( grep EDGE_N "$TMP/parsed" )"

echo
echo "=== body span: a method's statements are its body (LangFacts statementsAfterSignature) ==="
# The grammar names no body field. Without the positional body start, addTwo would read as bodyless (decl_only=1) and
# its sig= would run to .end method; the abstract run()V has no statements and must stay a declaration.
"$BIN" "$FIX" --no-cache --defs="$TWO" >"$TMP/defs_two" 2>&1
"$BIN" "$FIX" --no-cache --defs='Lcom/example/R;->run()V' >"$TMP/defs_run" 2>&1
"$BIN" "$FIX" --no-cache --defs='Lcom/example/R;->tagged()V' >"$TMP/defs_tagged" 2>&1
seen=$( grep -c '<d n=' "$TMP/defs_two" "$TMP/defs_run" "$TMP/defs_tagged" | awk -F: '{ s += $2 } END { print s + 0 }' )
[ "$seen" -eq 3 ] && ok "body span: premise — all three --defs answers hold one definition row ($seen rows)" \
                  || no "body span: premise — expected 3 definition rows, saw $seen"
if grep -q 'sig=".method public addTwo(I)I"' "$TMP/defs_two" && ! grep -q 'decl_only=' "$TMP/defs_two"; then
    ok "body span: addTwo has a body — its signature stops at the first statement"
else
    no "body span: addTwo reads as bodyless: $( grep -o '<d [^>]*>' "$TMP/defs_two" )"
fi
grep -q 'decl_only="1"' "$TMP/defs_run" \
    && ok "body span: the abstract run()V (no statements) stays bodyless" \
    || no "body span: run()V gained a body: $( grep -o '<d [^>]*>' "$TMP/defs_run" )"
grep -q 'decl_only="1"' "$TMP/defs_tagged" \
    && ok "body span: the abstract tagged()V (an .annotation block, no statements) stays bodyless" \
    || no "body span: tagged()V's .annotation block read as its body: $( grep -o '<d [^>]*>' "$TMP/defs_tagged" )"
# CR #1030: a comment alone after the signature is no body; a comment before a statement still starts one
"$BIN" "$FIX" --no-cache --defs='Lcom/example/R;->noted()V' >"$TMP/defs_noted" 2>&1
"$BIN" "$FIX" --no-cache --defs='Lcom/example/R;->lead()V' >"$TMP/defs_lead" 2>&1
if [ "$( grep -c '<d n=' "$TMP/defs_noted" )" -ne 1 ]; then no "body span: premise — --defs noted()V holds no one definition row"
elif grep -q 'decl_only="1"' "$TMP/defs_noted"; then ok "body span: the abstract noted()V (a comment, no statements) stays bodyless"
else no "body span: noted()V's comment read as its body: $( grep -o '<d [^>]*>' "$TMP/defs_noted" )"; fi
if [ "$( grep -c '<d n=' "$TMP/defs_lead" )" -ne 1 ]; then no "body span: premise — --defs lead()V holds no one definition row"
elif ! grep -q 'decl_only=' "$TMP/defs_lead" && grep -q 'sig=".method public lead()V"' "$TMP/defs_lead"; then ok "body span: lead()V (a comment, then return-void) has a body, its signature stopping at the comment"
else no "body span: lead()V: $( grep -o '<d [^>]*>' "$TMP/defs_lead" )"; fi

echo
echo "=== naming: the pack does not judge a class->signature key as one identifier ==="
# A Smali key (Lcom/example/A;->addOne(I)I) split as an identifier reads as 7 words; the naming rules skip it (namingLang).
"$BIN" "$FIX" --no-cache --lint >"$TMP/lint.xml" 2>/dev/null
grep -q '<lint schema=' "$TMP/lint.xml" \
    && ok "naming: premise — --lint answered on the fixture" \
    || no "naming: premise — --lint printed no <lint> root"
grep -q 'rule="naming-' "$TMP/lint.xml" \
    && no "naming: a naming rule judged a Smali key: $( tr '<' '\n' <"$TMP/lint.xml" | grep 'rule="naming-' | head -3 )" \
    || ok "naming: no naming-* finding on the qualified Smali method keys"

echo
echo "=== determinism and warm == cold ==="
"$BIN" "$FIX" --no-cache >"$TMP/det_a.xml" 2>/dev/null
"$BIN" "$FIX" --no-cache >"$TMP/det_b.xml" 2>/dev/null
grep -qF "addTwo(I)I" "$TMP/det_a.xml" \
    && ok "determinism: premise — the first run's map names addTwo" \
    || no "determinism: premise — the first run printed no map"
cmp -s "$TMP/det_a.xml" "$TMP/det_b.xml" \
    && ok "determinism: two --no-cache runs byte-identical" \
    || no "determinism: runs differ"
"$BIN" "$FIX" --cache="$TMP/c.bin" >"$TMP/cold" 2>/dev/null
"$BIN" "$FIX" --cache="$TMP/c.bin" >"$TMP/warm" 2>/dev/null
# premise: the cold run answered (an empty pair would compare equal and prove nothing)
[ -s "$TMP/cold" ] && grep -qF "addTwo(I)I" "$TMP/cold" \
    && ok "warm == cold: premise — the cold run's map names addTwo" \
    || no "warm == cold: premise — the cold run printed no map"
cmp -s "$TMP/cold" "$TMP/warm" \
    && ok "warm == cold" \
    || no "warm != cold"

echo
echo "=== mutation: rename the invoke target → the edge vanishes ==="
MUT="$TMP/mut"
mkdir -p "$MUT"
cp "$FIX/Decoy.smali" "$MUT/Decoy.smali"
sed 's/Lcom\/example\/A; -> addOne(I)I/Lcom\/example\/A;->addOneX(I)I/' "$FIX/A.smali" >"$MUT/A.smali"
"$BIN" "$MUT" --no-cache >"$TMP/mut.xml" 2>/dev/null
python3 - "$TMP/mut.xml" "$TWO" "$ONE" <<'PYEOF' >"$TMP/mut_check"
import sys, xml.etree.ElementTree as ET
xml_path, two, one = sys.argv[1:]
root = ET.parse(xml_path).getroot()
callers = []
for f in root.iter("f"):
    if not f.get("p", "").endswith("A.smali"):
        continue
    callers += [s for s in f.findall("s") if s.get("n") == two]
# premise: exactly one addTwo survived the mutation, or a vanished caller would read as a vanished edge
edge = len(callers) == 1 and any(c.get("n") == one for c in callers[0].findall("c"))
print("CALLERS:%d EDGE_GONE:%s" % (len(callers), not edge))
PYEOF
cat "$TMP/mut_check"
grep -q 'CALLERS:1 EDGE_GONE:True' "$TMP/mut_check" \
    && ok "mutation: addTwo still indexed once, and the renamed invoke target drops its addTwo -> addOne edge" \
    || no "mutation: expected one addTwo without the edge: $( cat "$TMP/mut_check" )"

echo
if [ "$fail" -eq 0 ]; then
    echo "ALL PASS"
    exit 0
else
    echo "SOME CHECKS FAILED"
    exit 1
fi
