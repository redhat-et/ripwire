#!/usr/bin/env bash
# sigcheck.sh — QD-SIGNIFICANCE gate (src/significance.h). SIG-0: RIPWIRE_QD_EVIDENCE=dump writes the evidence of every
# --quality-delta row to stderr (one header line, one `qd-evidence-row` line per answer row: id fields, M, X, C, the cause the
# design's rule WOULD name, and every raw fact), and changes nothing else.
#
#   (A)  EVERY ROW, EXPECTED AXES. A Python fixture delta [on] (one commit, the clone kinds left out) holds rows on product, test,
#        fixture, bench, vendored, example, generated and build-script paths, at the margin, material, at the ceiling, reached by
#        fan-in and from `main`, and a parameter row with no reach; a second delta [dup] holds the clone kinds alone (a product
#        pair, a test-to-test pair, a fixture-to-product pair, a one-statement idiom pair). For each, the dump lists exactly the
#        answer's rows (the header counts them, every (kind, sym or members, p) of the XML has exactly one evidence line), and
#        each pinned row carries its expected M / X / C, cause, would-be tier and role.
#   (A0) PREMISE: the XML holds rows, the dump holds rows, and every pinned row was found (a vacuous arm is a FAIL).
#   (O)  OFF IS THE ANSWER. Unset and RIPWIRE_QD_EVIDENCE=0: stdout and exit status byte-identical to the dump run's, and no
#        evidence line on stderr. OFF-arm premise (COMMON_RULES GATE-CONTRACT 1): the ON run's stderr differs from OFF's (it
#        carries the dump); the effective switch of each run is printed.
#   (R)  determinism: the dump run twice gives the same stderr evidence lines.
# Red before SIG-0: (A) and (O)'s premise (no dump exists). SIG-1..5 add their arms here (B..E, named in DESIGN.md 6.2).
# Usage: test/sigcheck.sh [BIN]   (default build/ripwire)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
unset RIPWIRE_QD_EVIDENCE
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "sigcheck: BIN=$BIN"
G=( git -c user.name=t -c user.email=t@t -c commit.gpgsign=false )

# fn NAME IFS [PARAMS] — a Python function: one loop and IFS ifs at nesting 1 (ccx 1 + 2*IFS); each `if` compares to a distinct
# constant and adds a distinct expression so no two fixture functions clone each other.
fn(){
    local name="$1" n="$2" params="${3:-xs}" k
    printf 'def %s(%s):\n    total = 0\n    for x in xs:\n' "$name" "$params"
    for k in $( seq 1 "$n" ); do printf '        if x == %d:\n            total += x * %d - %d\n' "$(( k * 7 + n ))" "$k" "$n"; done
    printf '    return total\n\n'
}

S="$TMP/repo"; mkdir -p "$S/src" "$S/tests" "$S/fixtures" "$S/bench" "$S/external" "$S/examples"; "${G[@]}" -C "$S" init -q
printf 'def keep():\n    return 1\n' > "$S/src/app.py"
"${G[@]}" -C "$S" add -A; "${G[@]}" -C "$S" commit -qm base
{
    fn margin17 8                                     # ccx 17: a new function inside the margin band (bar 15 + 15/3)
    printf '    seven(1, "a", 1.0, b"x", [], {}, (1,))\n\n'
    fn mid29 14                                       # ccx 29: material, fan-in 3 (c1..c3) and reached from main
    fn big61 30                                       # ccx 61: at the new-function ceiling (4 x 15) — gates today
    printf 'def six(a: int, b: str, c: float, d: bytes, e: list, f: dict):\n    return a\n\n'
    printf 'def seven(a: int, b: str, c: float, d: bytes, e: list, f: dict, g: tuple):\n    return a\n\n'
    printf 'def c1(xs):\n    return mid29(xs)\n\ndef c2(xs):\n    return mid29(xs) + 1\n\ndef c3(xs):\n    return mid29(xs) + 2\n\n'
    printf 'def main():\n    c1([1])\n    c2([2])\n    c3([3])\n    big61([4])\n    six(1, "a", 1.0, b"x", [], {})\n'
} > "$S/src/app.py"
fn test_heavy 13 > "$S/tests/test_heavy.py"           # role test (new function: complexity folds a test file)
fn fixture_heavy 12 > "$S/fixtures/fx.py"             # role fixture
fn bench_heavy 11 > "$S/bench/b.py"                   # role bench (new function)
fn vendored_heavy 15 > "$S/external/v.py"             # role vendored
fn example_heavy 16 > "$S/examples/ex.py"             # role example (complexity does not fold it; dead-code does)
fn generated_heavy 17 > "$S/src/model_generated.py"   # role generated (a `_generated.` file name)
fn setup_heavy 18 > "$S/setup.py"                     # role build-script
"${G[@]}" -C "$S" add -A; "${G[@]}" -C "$S" commit -qm head
# a third commit for the clone kinds alone (the heavy bodies above share one token shape, so the main delta leaves those kinds out):
# a product pair, a test-to-test pair, a fixture-to-product pair and a one-statement pair (an idiom), each of its own shape
{ printf 'def alpha(rows):\n    out = []\n    for r in rows:\n        if r.ok and r.size > 2:\n            out.append(r.name.upper() + r.tag)\n    return out\n\n'
  printf 'def beta(rows):\n    out = []\n    for r in rows:\n        if r.ok and r.size > 2:\n            out.append(r.name.upper() + r.tag)\n    return out\n\n'; } > "$S/src/dup.py"
tpair(){ printf 'def %s(table):\n    seen = {}\n    i = 0\n    while i < len(table):\n        seen[table[i]] = seen.get(table[i], 0) + i\n        i += 2\n    assert seen\n\n' "$1"; }
{ tpair test_one; tpair test_two; } > "$S/tests/test_dup.py"
mixed(){ printf 'def %s(path, mode):\n    with open(path, mode) as fh:\n        for line in fh:\n            yield line.strip().split(",")[0], len(line)\n\n' "$1"; }
mixed fx_reader > "$S/fixtures/reader.py"; mixed src_reader > "$S/src/reader.py"
{ printf 'def weight_a(cfg):\n    return cfg.get("alpha", 1) * cfg.get("beta", 2) + cfg.get("gamma", 3) - cfg.get("delta", 4)\n\n'
  printf 'def weight_b(cfg):\n    return cfg.get("alpha", 1) * cfg.get("beta", 2) + cfg.get("gamma", 3) - cfg.get("delta", 4)\n'; } > "$S/src/acc.py"
"${G[@]}" -C "$S" add -A; "${G[@]}" -C "$S" commit -qm dup
MAINKINDS=api-surface,complexity,dead-code,defect-shape,error-masking,nesting,params,placeholder,short-horizon-churn,tangle,verbosity

# qd TAG RANGE KINDS ENV... — the range answer with the given environment: stdout, stderr and status kept apart
qd(){ local tag="$1" range="$2" kinds="$3"; shift 3; ( cd "$S" && env "$@" "$BIN" . --quality-delta="$range" ${kinds:+--quality-kinds="$kinds"} ) > "$TMP/$tag.out" 2> "$TMP/$tag.err"; echo $? > "$TMP/$tag.rc"; }   # status: checked below (0|2) and compared across the OFF arms (O)
qd on    HEAD~2..HEAD~1 "$MAINKINDS" RIPWIRE_QD_EVIDENCE=dump
qd on2   HEAD~2..HEAD~1 "$MAINKINDS" RIPWIRE_QD_EVIDENCE=dump
qd off   HEAD~2..HEAD~1 "$MAINKINDS" RIPWIRE_QD_EVIDENCE=
qd zero  HEAD~2..HEAD~1 "$MAINKINDS" RIPWIRE_QD_EVIDENCE=0
qd unset HEAD~2..HEAD~1 "$MAINKINDS" -u RIPWIRE_QD_EVIDENCE
qd dup   HEAD~1..HEAD   ""           RIPWIRE_QD_EVIDENCE=dump
# every run answered (0 = clean, 2 = rows to report); anything else is a crash or a usage error, not an answer
nrc=0; for t in on on2 off zero unset dup; do nrc=$(( nrc + 1 )); case "$( cat "$TMP/$t.rc" )" in
    0|2) ;; *) no "(A0) [$t] the range answer exited $( cat "$TMP/$t.rc" ) (stderr: $( head -c 300 "$TMP/$t.err" ))" ;; esac; done
[ "$nrc" = 6 ] || no "(A0) PREMISE: $nrc of 6 runs had their exit status checked"

# cover TAG — (A0) + (A) for one dump run: rows exist, the header counts them, and every answer row (kind, sym or members, p) has
# exactly one evidence line
cover(){
    local tag="$1" nxml ndump hdr missing=0 seen=0 r kind sym p n
    nxml="$( grep -oE '<r kind="[^"]*"' "$TMP/$tag.out" | wc -l | tr -d ' ' )"
    ndump="$( grep -c '^qd-evidence-row' "$TMP/$tag.err" )"
    if [ "$nxml" -gt 0 ]; then ok "(A0) PREMISE [$tag]: the fixture delta has $nxml rows (exit $( cat "$TMP/$tag.rc" ))"
    else no "(A0) PREMISE [$tag]: 0 rows in the fixture answer (stderr: $( head -c 300 "$TMP/$tag.err" ))"; fi
    if [ "$ndump" -gt 0 ]; then ok "(A0) PREMISE [$tag]: the dump holds $ndump row lines"; else no "(A0) PREMISE [$tag]: 0 evidence lines on stderr under RIPWIRE_QD_EVIDENCE=dump"; fi
    hdr="$( grep -m1 '^qd-evidence	' "$TMP/$tag.err" )"
    case "$hdr" in *"	rows=$nxml	"*) ok "(A) [$tag] the header counts the answer's $nxml rows" ;; *) no "(A) [$tag] header '${hdr:-none}' does not count $nxml rows" ;; esac
    if [ "$ndump" = "$nxml" ]; then ok "(A) [$tag] one evidence line per answer row ($ndump = $nxml)"; else no "(A) [$tag] $ndump evidence lines for $nxml answer rows"; fi
    while IFS= read -r r; do
        kind="$( printf '%s' "$r" | sed -nE 's/^<r kind="([^"]*)".*/\1/p' )"
        sym="$( printf '%s' "$r" | sed -nE 's/.* (sym|members)="([^"]*)".*/\2/p' )"
        p="$( printf '%s' "$r" | sed -nE 's/.* p="([^"]*)".*/\1/p' )"
        seen=$(( seen + 1 ))
        n="$( grep -cF "$( printf 'qd-evidence-row\tkind=%s\tsym=%s\tp=%s\t' "$kind" "$sym" "${p:--}" )" "$TMP/$tag.err" )"
        [ "$n" = 1 ] || { missing=$(( missing + 1 )); echo "    $n evidence lines for kind=$kind sym=$sym p=${p:--}"; }
    done < <( grep -oE '<r kind="[^>]*>' "$TMP/$tag.out" )
    if [ "$seen" -gt 0 ] && [ "$missing" = 0 ]; then ok "(A) [$tag] all $seen answer rows (kind, sym, p) have exactly one evidence line"; else no "(A) [$tag] $missing of $seen answer rows lack exactly one evidence line"; fi
}
cover on
cover dup

# field LINE KEY — one key's value on an evidence line
field(){ printf '%s\n' "$1" | tr '\t' '\n' | sed -n "s/^$2=//p" | head -1; }
# want TAG KIND SYM P M X C CAUSE WOULD ROLE — the pinned evidence of one row (SYM is sym= or members=, P the row's p= path:line)
pinned=0; found=0
want(){
    local tag="$1" kind="$2" sym="$3" p="$4" line got exp
    pinned=$(( pinned + 1 ))
    line="$( grep -m1 -F "$( printf 'qd-evidence-row\tkind=%s\tsym=%s\tp=%s\t' "$kind" "$sym" "$p" )" "$TMP/$tag.err" )"
    if [ -z "$line" ]; then no "(A) [$tag] no $kind row '$sym' at $p in the dump"; return; fi
    found=$(( found + 1 ))
    got="M=$( field "$line" M ) X=$( field "$line" X ) C=$( field "$line" C ) cause=$( field "$line" cause ) would=$( field "$line" would ) role=$( field "$line" role )"
    exp="M=$5 X=$6 C=$7 cause=$8 would=$9 role=${10}"
    if [ "$got" = "$exp" ]; then ok "(A) [$tag] $kind $sym ($p): $got"; else no "(A) [$tag] $kind $sym ($p): want $exp, got $got"; fi
}
#    tag kind        sym              p                         M X C cause             would  role
want on complexity  margin17         src/app.py:1              0 1 1 margin            report product    # inside bar + bar/3
want on complexity  mid29            src/app.py:24             1 2 1 none              show   product    # fan-in 3
want on complexity  big61            src/app.py:57             2 2 1 none              gate   product    # the ceiling; reached from main
want on complexity  test_heavy       tests/test_heavy.py:1     1 0 1 role:test         fold   test       # new function in a test file
want on complexity  fixture_heavy    fixtures/fx.py:1          1 0 1 role:fixture      fold   fixture
want on complexity  bench_heavy      bench/b.py:1              1 0 1 role:bench        fold   bench      # new function in a bench file
want on complexity  vendored_heavy   external/v.py:1           1 0 1 role:vendored     fold   vendored
want on complexity  example_heavy    examples/ex.py:1          1 1 1 none              show   example    # complexity does not fold examples
want on complexity  generated_heavy  src/model_generated.py:1  1 0 1 role:generated    fold   generated
want on complexity  setup_heavy      setup.py:1                1 1 1 none              show   build-script
want on verbosity   big61            src/app.py:57             0 2 1 margin            report product    # 64 lines < 60 + 20
want on dead-code   margin17         src/app.py:1              1 1 1 none              show   product
want on dead-code   example_heavy    examples/ex.py:1          1 0 1 role:example      fold   example    # dead-code folds examples
want on dead-code   bench_heavy      bench/b.py:1              1 1 1 none              show   bench      # dead-code does not fold bench
want on params      six              src/app.py:122            0 2 1 margin            report product    # bar + 1, no similar run
want on params      seven            src/app.py:125            1 1 1 reach:none        report product    # fan-in 1, not reached from main
want dup duplication "alpha | beta"              src/dup.py:1          1 1 1 none                 show   product   # a product pair
want dup duplication "test_one | test_two"        tests/test_dup.py:1   1 0 1 role:test-pair       fold   test      # every member a test
want dup duplication "fx_reader | src_reader"     fixtures/reader.py:1  1 1 1 none                 show   fixture   # a product member keeps it
want dup duplication "weight_a | weight_b"        src/acc.py:1          0 1 1 idiom:one-statement  fold   product   # idiom= set
want dup dead-code   src_reader                   src/reader.py:1       1 1 1 none                 show   product
if [ "$pinned" -gt 0 ] && [ "$found" = "$pinned" ]; then ok "(A0) PREMISE: $found of $pinned pinned rows found"; else no "(A0) PREMISE: $found of $pinned pinned rows found"; fi

# ── (O) OFF is the answer ──
for t in off zero unset; do
    sw="RIPWIRE_QD_EVIDENCE=$( [ "$t" = unset ] && echo '<unset>' || { [ "$t" = zero ] && echo 0 || echo '<empty>'; } )"
    if cmp -s "$TMP/on.out" "$TMP/$t.out" && cmp -s "$TMP/on.rc" "$TMP/$t.rc"; then ok "(O) $sw: stdout + exit status $( cat "$TMP/$t.rc" ) byte-identical to the dump run"
    else no "(O) $sw: stdout or exit status differs from the dump run"; fi
    n="$( grep -c '^qd-evidence' "$TMP/$t.err" )"
    if [ "$n" = 0 ]; then ok "(O) $sw: no evidence line on stderr"; else no "(O) $sw: $n evidence lines on stderr"; fi
done
if cmp -s "$TMP/on.err" "$TMP/unset.err"; then no "(O) OFF-arm PREMISE: RIPWIRE_QD_EVIDENCE=dump changed nothing on stderr (the switch did not reach the binary)"
else ok "(O) OFF-arm PREMISE: RIPWIRE_QD_EVIDENCE=dump stderr differs from unset ($( grep -c '^qd-evidence' "$TMP/on.err" ) vs 0 evidence lines)"; fi

# ── (R) determinism ──
if diff -q <( grep '^qd-evidence' "$TMP/on.err" ) <( grep '^qd-evidence' "$TMP/on2.err" ) > /dev/null && grep -q '^qd-evidence-row' "$TMP/on.err"; then ok "(R) the dump is identical on a second run"
else no "(R) the dump differs between two runs (or is empty)"; fi

[ "$fail" = 0 ] && echo "sigcheck: PASS" || echo "sigcheck: FAIL"
exit "$fail"
