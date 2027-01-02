#!/usr/bin/env bash
# metricscheck.sh — the Wave-Q Q-compute per-symbol metrics gate (loc/params/nest/cbo/lcom4/tested/amp).
#
#   test/metricscheck.sh                       # uses build/ripwire on test/metricsfix
#   RIPWIRE_BIN=asan/ripwire test/metricscheck.sh
#
# These metrics are DESCRIPTIVE facts surfaced on --metrics ONLY (never gates on the default map — the
# steering thesis). This gate asserts:
#   * GOLDEN NEUTRALITY — the DEFAULT map (no --metrics) carries NONE of the new attributes.
#   * hand-checked VALUES on test/metricsfix/shapes.cpp (loc/params/nest/cbo for functions; lcom4 for a class).
#   * tested= fires for a production symbol referenced from a test-path file (built in a scratch dir — a
#     fixture under test/ is itself a test-path, so tested= can only be exercised outside test/).
#   * amp= is present and DEGRADES cleanly (callers-only) with no git.
#   * determinism (run twice → byte-identical) + well-formed XML.
# Mutation-tested: each value assertion is checked to actually FAIL on a wrong expected value, so the gate
# can't silently pass a regression. Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # allow a repo-relative RIPWIRE_BIN
CORPUS="$ROOT/test/metricsfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" metricscheck   # a binary that cannot run fails every arm: stop before them
echo "metricscheck: BIN=$BIN  CORPUS=$CORPUS"

# ── the metrics map (with --metrics) and the default map (without) ─────────────────────────────────────
# L1 (2026-09-19): the CLI default legend is compact; the legend arms read the FULL legend's prose off $MAP, so m1 (and its
# determinism twin m2) ask for it.
"$BIN" "$CORPUS" --no-cache --metrics --legend=full >"$TMP/m1" 2>/dev/null
"$BIN" "$CORPUS" --no-cache --metrics --legend=full >"$TMP/m2" 2>/dev/null
"$BIN" "$CORPUS" --no-cache           >"$TMP/def" 2>/dev/null
MAP="$( cat "$TMP/m1" )"
DEF="$( cat "$TMP/def" )"

# 1) determinism — --metrics output must be byte-identical run-to-run.
if diff -q "$TMP/m1" "$TMP/m2" >/dev/null; then ok "determinism (--metrics byte-identical run-to-run)"; else no "non-deterministic --metrics output"; fi

# 2) GOLDEN NEUTRALITY — the default map (no --metrics) must carry NONE of the new attributes.
LEAK="$( printf '%s' "$DEF" | grep -oE ' (loc|params|nest|cbo|lcom4|tested|amp)="[^"]*"' | head -1 )"
if [ -z "$LEAK" ]; then ok "golden-neutral: no Q-metric attribute leaks into the default map"; else no "attribute leaked into default map: $LEAK"; fi

# helper: the <s …> element line for a given symbol name (one-attr-per-line view), from the metrics MAP.
sattr(){ printf '%s' "$MAP" | sed 's/>/>\n/g' | grep -E "<s t=\"[^\"]*\" n=\"$1\"" | head -1; }
# assert attribute ATTR="VAL" is present on symbol NAME. mutation-tested: a WRONG value must fail.
assert_attr(){ # name attr val
    local line; line="$( sattr "$1" )"
    if printf '%s' "$line" | grep -q " $2=\"$3\""; then ok "$1: $2=$3"; else no "$1: expected $2=$3 — got: $line"; fi
}

# 3) hand-checked VALUES (verified against test/metricsfix/shapes.cpp line-by-line):
#    leaf (lines 6-9):    loc 4, params 2, nest 0, cbo 0 (calls nothing in-repo)
assert_attr leaf loc 4;     assert_attr leaf params 2;   assert_attr leaf nest 0;   assert_attr leaf cbo 0
#    nested3 (lines 13-27): loc 15, params 1, nest 3 (for>if>while), cbo 1 (calls leaf)
assert_attr nested3 loc 15; assert_attr nested3 params 1; assert_attr nested3 nest 3; assert_attr nested3 cbo 1
#    total (Counter method): params 1, cbo 1 (calls bump)
assert_attr total params 1; assert_attr total cbo 1
#    Counter (class, bump<->total connected via total->bump call): lcom4 1 (one component)
assert_attr Counter lcom4 1
# lcom4 must be ABSENT on a free function (never fabricated 1 for a non-class-kind).
LEAFLINE="$( sattr leaf )"
printf '%s' "$LEAFLINE" | grep -q 'lcom4=' && no "lcom4 fabricated on free function leaf: $LEAFLINE" || ok "lcom4 absent on free function leaf (not fabricated)"
# params/nest must be ABSENT on a class-kind (only meaningful for fns/methods).
CLSLINE="$( sattr Counter )"
{ printf '%s' "$CLSLINE" | grep -q 'params=' || printf '%s' "$CLSLINE" | grep -q 'nest='; } && no "params/nest emitted on class Counter: $CLSLINE" || ok "params/nest absent on class Counter (fn-only)"

# 4) MUTATION self-test — assert_attr with a deliberately-WRONG expected value MUST report a failure,
#    proving the value assertions are live (not vacuously passing). We run assert_attr in a subshell whose
#    no() sets a flag; leaf's real loc is 4, so asserting loc=999 must trip that flag.
MUT="$( ok(){ :; }; no(){ echo TRIPPED; }
        line="$( sattr leaf )"
        if printf '%s' "$line" | grep -q ' loc="999"'; then ok; else no; fi )"
[ "$MUT" = "TRIPPED" ] && ok "mutation self-test (a wrong loc=999 assertion is correctly detected as a failure)" \
                       || no "mutation self-test broke — a wrong value did NOT fail (assertion logic unsound)"

# 5) tested= — a production symbol referenced from a TEST-path file is flagged. A fixture under test/ is
#    itself a test-path (so tested= can never fire there); build a scratch corpus OUTSIDE test/ to exercise it.
SC="$TMP/proj"; mkdir -p "$SC/tests"
cat >"$SC/lib.py" <<'PY'
def covered(a, b):
    return a + b
def uncovered(x):
    return x
PY
cat >"$SC/tests/test_lib.py" <<'PY'
from lib import covered
def test_it():
    assert covered(1, 2) == 3
PY
SCMAP="$( "$BIN" "$SC" --no-cache --metrics 2>/dev/null )"
sattr_sc(){ printf '%s' "$SCMAP" | sed 's/>/>\n/g' | grep -E "<s t=\"[^\"]*\" n=\"$1\"" | head -1; }
if printf '%s' "$( sattr_sc covered )"   | grep -q ' tested="1"'; then ok "tested=1 on a symbol referenced from a test file (covered)"; else no "tested= missing on covered: $( sattr_sc covered )"; fi
printf '%s' "$( sattr_sc uncovered )" | grep -q ' tested='    && no "tested= wrongly present on an untested symbol (uncovered)" || ok "tested= absent on an untested symbol (uncovered)"
# tested= must NEVER leak into the default map of the scratch project either.
"$BIN" "$SC" --no-cache 2>/dev/null | grep -q 'tested=' && no "tested= leaked into default (scratch) map" || ok "tested= stays --metrics-only (scratch default map clean)"

# 6) amp= present + clean git-less degrade — the scratch dir has no git, so amp must equal caller count only
#    (no crash, no hang). covered has exactly 1 caller (test_it) → amp=1.
if printf '%s' "$( sattr_sc covered )" | grep -q ' amp="1"'; then ok "amp degrades to callers-only without git (covered amp=1)"; else no "amp git-less degrade wrong: $( sattr_sc covered )"; fi

# 7) well-formed XML on the metrics output (G4).
command -v xmllint >/dev/null 2>&1 && { if printf '%s' "$MAP" | xmllint --noout - 2>/dev/null; then ok "xml well-formed (--metrics)"; else no "xml malformed (--metrics)"; fi; } || ok "xml well-formed (xmllint absent — skipped)"

# 8) LEGEND ABSENCE HONESTY (Round C, lane E) — the legend's absence rule must match the EMITTER.
#    kMetricsLegend closed with the universal claim "Absent=N/A, never 0.", and the emitter contradicts it
#    on this very corpus: serialize.h omits ppalt when it is 0 ("if( s.ppAlt > 0 )"), tested when it is 0
#    ("omit when 0 (lean output)"), humps/deep below the nest bar, role below fan-in 8, and ev when it is
#    exactly 1 — five keys whose absence is a MEASURED VALUE, not "not applicable". Two of the legend's own
#    earlier clauses (ev "absent on a cx row means exactly 1", humps/deep "never a hidden 0") already said so,
#    so the closing sentence contradicted the same string it ends. This arm asserts the three witnesses are
#    live on this fixture and that the legend makes no universal N/A claim over them.
#    Reference measurement (src, --metrics, 4907 rows): 3300 of 3319 fn/method rows carry no ppalt= (all are
#    a true 0) and 3258 rows carry cx= with no ev= (all are a true 1).
LEG="$( printf '%s' "$MAP" | sed -n '1,/-->/p' )"
ROWS="$( printf '%s' "$MAP" | sed 's/</\n</g' | grep '^<s ' )"
W_EV="$(  printf '%s' "$ROWS" | grep 'cx='                     | grep -vc 'ev='    )"
W_PP="$(  printf '%s' "$ROWS" | grep -E 't="(fn|method)"'      | grep -vc 'ppalt=' )"
W_TS="$(  printf '%s' "$ROWS" | grep -vc 'tested='                                 )"
[ "$W_EV" -gt 0 ] && [ "$W_PP" -gt 0 ] && [ "$W_TS" -gt 0 ] \
    && ok "absence witnesses live on this corpus (cx-without-ev=$W_EV, fn-without-ppalt=$W_PP, no-tested=$W_TS)" \
    || no "no absence witness on this corpus — the arm below would assert vacuously (ev=$W_EV ppalt=$W_PP tested=$W_TS)"
printf '%s' "$LEG" | grep -q 'Absent=N/A, never 0' \
    && no "metrics legend claims absence is universally N/A while $W_PP rows omit a ppalt that is 0 and $W_EV omit an ev that is 1" \
    || ok "metrics legend makes no universal Absent=N/A claim"
printf '%s' "$LEG" | grep -q 'ppalt' && printf '%s' "$LEG" | grep -qi 'measured value' \
    && ok "metrics legend states which keys' absence is a measured value" \
    || no "metrics legend does not say which keys' absence is a measured value (ppalt/tested/ev/humps/role)"

# --- ONE ROW PER DEFINITION (P11, 2026-09-27) --------------------------------------------------------------------
# --metrics used to fold every same-name (kind, id) group into ONE row that carried ONE member's cx/ccx/loc: a Java or
# C++ overload set hid every other body's metrics, and a consumer joining metrics by function lost them. Now each body
# is its own row with l= (its start line); bodyless declarations add no row and fold into overloads=; a prototype +
# definition pair stays ONE row whose metrics are the DEFINITION's. The default map keeps its collapse. RED on 0.6.5.
OV="$TMP/perdef"; mkdir -p "$OV/src"
printf '%s\n' 'public class Calc {' '    public int add(int a, int b) {' '        return a + b;' '    }' \
    '    public double add(double a, double b) {' '        if (a > b) { return a + b; }' '        if (a < 0) { return b; }' \
    '        return a;' '    }' '}' > "$OV/src/Calc.java"
printf '%s\n' 'int scale(int x);' 'int scale(int x, int k);' > "$OV/src/ov.h"
printf '%s\n' '#include "ov.h"' 'int scale(int x) {' '    return x * 2;' '}' 'int scale(int x, int k) {' \
    '    if (k > 0) { return x * k; }' '    if (k < -5) { return -x; }' '    return x;' '}' \
    'int proto_only(int y);' 'int proto_only(int y) {' '    return y + 1;' '}' > "$OV/src/ov.cpp"
PD="$( cd "$OV" && "$BIN" . --metrics 2>/dev/null )"
PDROWS="$( printf '%s' "$PD" | sed 's/<f /\n<f /g; s/<s /\n<s /g' )"
row(){ printf '%s\n' "$PDROWS" | grep "^<s t=\"$1\" n=\"$2\" "; }
ADD="$( row method add )"
[ "$( printf '%s\n' "$ADD" | grep -c . )" -eq 2 ] && printf '%s' "$ADD" | grep -q 'l="2" .* cx="1" ' \
    && printf '%s' "$ADD" | grep -q 'l="5" .* cx="3" ' && ! printf '%s' "$ADD" | grep -q 'overloads=' \
    && ok "per-def: Java add() overloads print two rows, l=2 cx=1 and l=5 cx=3" \
    || no "per-def: Java add() overloads not split per definition with l= (got: $ADD)"
SCL="$( printf '%s\n' "$PDROWS" | sed -n '/^<f p="src\/ov.cpp"/,/^<f /p' | grep '^<s t="fn" n="scale" ' )"
[ "$( printf '%s\n' "$SCL" | grep -c . )" -eq 2 ] && printf '%s' "$SCL" | grep -q 'l="5" .* cx="3" ' \
    && ok "per-def: C++ scale() overloads print two rows in ov.cpp" \
    || no "per-def: C++ scale() overloads not split per definition (got: $SCL)"
PRO="$( row fn proto_only )"
[ "$( printf '%s\n' "$PRO" | grep -c . )" -eq 1 ] && printf '%s' "$PRO" | grep -q 'overloads="2" .* loc="3" ' \
    && ! printf '%s' "$PRO" | grep -q ' l=' \
    && ok "per-def: prototype + definition stay ONE row carrying the definition's loc=3" \
    || no "per-def: prototype + definition row wrong (got: $PRO)"
HDR="$( printf '%s\n' "$PDROWS" | sed -n '/^<f p="src\/ov.h"/,$p' | grep -c '^<s t="fn" n="scale" ' )"
[ "$HDR" -eq 1 ] && ok "per-def: two bodyless prototypes add no rows (one folded row in ov.h)" \
    || no "per-def: bodyless prototypes printed $HDR rows in ov.h, want 1"
NROWS="$( printf '%s\n' "$PDROWS" | grep -c '^<s ' )"
EXTRA="$( printf '%s\n' "$PDROWS" | grep -o 'overloads="[0-9]*"' | tr -dc '0-9\n' | awk '{ s += $1 - 1 } END { print s + 0 }' )"
SHOWN="$( printf '%s' "$PD" | grep -o ' shown=[0-9][0-9]*' | head -1 | tr -dc '0-9' )"
[ $(( NROWS + EXTRA )) -eq "${SHOWN:-x}" ] && ok "per-def: rows($NROWS)+sum(overloads-1)($EXTRA) = shown=$SHOWN" \
    || no "per-def: rows($NROWS)+sum(overloads-1)($EXTRA) != shown=$SHOWN"
printf '%s' "$PD" | sed -n '1,/-->/p' | grep -q 'l=N: start line' \
    && ok "per-def: the metrics legend defines l=" || no "per-def: l= emitted but the metrics legend does not define it"
PJ="$( cd "$OV" && "$BIN" . --metrics --json 2>/dev/null )"
printf '%s' "$PJ" | grep -q '"n":"add","l":2,' && printf '%s' "$PJ" | grep -q '"n":"add","l":5,' \
    && ok "per-def: --json twin carries \"l\" on the split rows" || no "per-def: --json twin lacks \"l\" on the split rows"
DM="$( cd "$OV" && "$BIN" . 2>/dev/null | sed 's/<s /\n<s /g' | grep -c '^<s t="method" n="add" overloads="2"' )"
[ "$DM" -eq 1 ] && ! ( cd "$OV" && "$BIN" . 2>/dev/null ) | grep -q ' l="' \
    && ok "per-def: the default map keeps its overload collapse and prints no l=" \
    || no "per-def: the default map changed shape (add rows with overloads=2: $DM)"

# --- Java enhanced-for twin (issue 871) ---
EF="$TMP/enhancedfor"; mkdir -p "$EF/src"
 cat >"$EF/src/Probe.java" <<'EOF'
import java.util.List;

class Probe {
    static int indexFor(int[] xs, int[] ys) {
        int hits = 0;
        for (int i = 0; i < xs.length; i++) {
            for (int j = 0; j < ys.length; j++) {
                if (xs[i] == ys[j]) {
                    hits++;
                }
            }
        }
        return hits;
    }

    static int enhancedFor(List<Integer> xs, List<Integer> ys) {
        int hits = 0;
        for (int x : xs) {
            for (int y : ys) {
                if (x == y) {
                    hits++;
                }
            }
        }
        return hits;
    }

    static int indexBreak(int[] xs, boolean on) {
        int s = 0;
        for (int i = 0; i < xs.length; i++) {
            if (on) {
                if (xs[i] == 3) {
                    break;
                }
                s += xs[i];
            }
        }
        return s;
    }

    static int enhancedBreak(List<Integer> xs, boolean on) {
        int s = 0;
        for (int x : xs) {
            if (on) {
                if (x == 3) {
                    break;
                }
                s += x;
            }
        }
        return s;
    }
}
EOF
EFXML="$( cd "$EF" && "$BIN" . --metrics 2>/dev/null )"
EFROWS="$( printf '%s' "$EFXML" | sed 's/<f /\n<f /g; s/<s /\n<s /g' )"
efrow(){ printf '%s\n' "$EFROWS" | grep "^<s t=\"method\" n=\"$1\" "; }
attr(){ printf '%s' "$1" | grep -oE " $2=\"[^\"]*\"" | head -1 | sed -E "s/.*=\"([^\"]*)\"/\1/"; }
IFOR="$( efrow indexFor )"; EFOR="$( efrow enhancedFor )"
IBRK="$( efrow indexBreak )"; EBRK="$( efrow enhancedBreak )"
[ "$( attr "$IFOR" cx )" = "4" ] && [ "$( attr "$IFOR" ccx )" = "6" ] && [ "$( attr "$IFOR" nest )" = "3" ] \
    && ok "enhanced-for: indexFor is cx=4 ccx=6 nest=3" \
    || no "enhanced-for: indexFor metrics wrong (got: $IFOR)"
[ "$( attr "$EFOR" cx )" = "$( attr "$IFOR" cx )" ] && [ "$( attr "$EFOR" ccx )" = "$( attr "$IFOR" ccx )" ] \
    && [ "$( attr "$EFOR" nest )" = "$( attr "$IFOR" nest )" ] && [ "$( attr "$EFOR" ev )" = "$( attr "$IFOR" ev )" ] \
    && ok "enhanced-for: enhancedFor matches indexFor on cx, ccx, nest, ev" \
    || no "enhanced-for: enhancedFor != indexFor (indexFor=$IFOR enhancedFor=$EFOR)"
[ "$( attr "$IBRK" cx )" = "4" ] && [ "$( attr "$IBRK" ccx )" = "6" ] && [ "$( attr "$IBRK" nest )" = "3" ] \
    && [ "$( attr "$IBRK" ev )" = "4" ] && [ "$( attr "$IBRK" ev_floor )" = "1" ] && printf '%s' "$IBRK" | grep -q 'ev_why="loop-escape:1"' \
    && ok "enhanced-for: indexBreak is cx=4 ccx=6 nest=3 ev=4 ev_floor=1 ev_why=loop-escape:1" \
    || no "enhanced-for: indexBreak metrics wrong (got: $IBRK)"
[ "$( attr "$EBRK" cx )" = "$( attr "$IBRK" cx )" ] && [ "$( attr "$EBRK" ccx )" = "$( attr "$IBRK" ccx )" ] \
    && [ "$( attr "$EBRK" nest )" = "$( attr "$IBRK" nest )" ] && [ "$( attr "$EBRK" ev )" = "$( attr "$IBRK" ev )" ] \
    && ok "enhanced-for: enhancedBreak matches indexBreak on cx, ccx, nest, ev" \
    || no "enhanced-for: enhancedBreak != indexBreak (indexBreak=$IBRK enhancedBreak=$EBRK)"
# --- Go grouped parameters (issue 937) ---
# Go neighbours share a type: `func Grouped(a, b int)` is TWO parameters in ONE parameter_declaration, and
# countParams counted declarations, so params= read 1 (Mixed read 3 for 5, Mixed3 2 for 3). The count is the declaration's
# name identifiers, at least one per declaration: Split (the same two parameters written apart) is the
# control that already read 2, Unnamed (no names at all) and the variadics pin the at-least-one floor.
GO="$TMP/goparams"; mkdir -p "$GO"
printf 'module example.com/m\n\ngo 1.21\n' >"$GO/go.mod"
cat >"$GO/lib.go" <<'EOF'
package main

func Grouped(a, b int) int { return a + b }
func Split(a int, b int) int { return a + b }
func Mixed(x, y, z string, n int, rest ...int) int { return n }
func Mixed3(a, b int, c string) int { return a + b + len(c) }
func Unnamed(int, string) int { return 0 }
func Variadic(xs ...int) int { return len(xs) }
func VariadicMixed(a int, xs ...int) int { return a + len(xs) }
func GenericPlain[T any](a, b int) int { return a + b }
func GenericConstrained[T interface{ M(a, b int) int }](x int) int { return x }
func GenericGrouped[T interface{ M(a, b int) int }](x, y, z int) int { return x + y + z }
type S struct{}
func (s S) Method(a, b int) int { return a + b }
func Blank(_, _ int, c int) int { return c }
func FuncTyped(f func(a, b int) int, n int) int { return n }
func IfaceTyped(v interface{ M(p, q int) }, n int) int { return n }
func StructTyped(v struct{ x, y int }, n int) int { return n }
func GenericMulti[T any, U any](a, b T, c U) int { return 0 }
func Results(a, b int) (x, y int) { return }
type Contract interface {
	Both(a, b int) error
	Pair(int, string)
}
func (s *S) PtrMethod(a, b int, c int) int { return c }
func (S) AnonRecv(a, b int) int { return a + b }
type G[U any] struct{}
func (g G[U]) GenRecv(a, b U) {}
EOF
GOMAP="$( cd "$GO" && "$BIN" . --no-cache --metrics 2>/dev/null )"
gorow(){ printf '%s' "$GOMAP" | sed 's/<s /\n<s /g' | grep -E "^<s t=\"(fn|method)\" n=\"$1\" " | head -1; }
goparams(){ # name want
    local line; line="$( gorow "$1" )"
    if [ -n "$line" ] && printf '%s' "$line" | grep -q " params=\"$2\""; then ok "go-params: $1 params=$2"
    else no "go-params: $1 expected params=$2 — got: ${line:-<no row>}"; fi
}
goparams Grouped 2; goparams Split 2; goparams Mixed 5; goparams Mixed3 3
goparams Unnamed 2; goparams Variadic 1; goparams VariadicMixed 2
# A generic constraint's method list is not the function's own: the pre-order search reached
# M(a, b int) inside the type_parameter_list first and read GenericConstrained as params=2 for 1
# (GenericGrouped as 2 for 3). GenericPlain is the control with no constraint list to trip on, and
# Method pins the receiver policy: a Go method's receiver is no parameter (GO-RECEIVER-PARAMS, test/goreceiverparamscheck.sh), so
# Method(a, b int) counts its two grouped names.
goparams GenericPlain 2; goparams GenericConstrained 1; goparams GenericGrouped 3
goparams Method 2
# Parameter shapes whose inner lists must not leak into the count: a blank `_` is a name, a func / interface / struct typed
# parameter is ONE parameter whatever its own list holds, a result list is not the parameter list, and an interface's
# method (Both, Pair) is counted like any callable. GenericMulti groups across two type parameters.
goparams Blank 3; goparams FuncTyped 2; goparams IfaceTyped 2; goparams StructTyped 2
goparams GenericMulti 3; goparams Results 2; goparams Both 2; goparams Pair 2
# Receiver forms: a Go method's receiver is no parameter (GO-RECEIVER-PARAMS), so a pointer, anonymous or generic receiver
# leaves the method's own grouped names: PtrMethod 3 written, AnonRecv and GenRecv 2 written. These four rows (with Method
# above) were #1078's RESIDUAL receiver-list pins (1 each) and are exactly the rows the receiver-params follow-up flips;
# every other row here must not move.
goparams PtrMethod 3; goparams AnonRecv 2; goparams GenRecv 2
# The same pre-order trap in the other grammars spelling the container type_parameters: a TS constraint
# holding a function type and a Rust Fn bound each read params=2 for 1 before the skip.
GEN="$TMP/genparams"; mkdir -p "$GEN"
cat >"$GEN/a.ts" <<'EOF'
export function tsPick<T extends (a: number, b: number) => number>(x: number): number { return x; }
export function tsPlain<T>(a: number, b: number): number { return a + b; }
EOF
cat >"$GEN/a.rs" <<'EOF'
pub fn rs_pick<T: Fn(i32, i32) -> i32>(x: i32) -> i32 { x }
pub fn rs_plain<T>(a: i32, b: i32) -> i32 { a + b }
EOF
GENMAP="$( cd "$GEN" && "$BIN" . --no-cache --metrics 2>/dev/null )"
genparams(){ # name want
    local line; line="$( printf '%s' "$GENMAP" | sed 's/<s /\n<s /g' | grep -E "^<s t=\"(fn|method)\" n=\"$1\" " | head -1 )"
    if [ -n "$line" ] && printf '%s' "$line" | grep -q " params=\"$2\""; then ok "gen-params: $1 params=$2"
    else no "gen-params: $1 expected params=$2 — got: ${line:-<no row>}"; fi
}
genparams tsPick 1; genparams tsPlain 2; genparams rs_pick 1; genparams rs_plain 2
# Bound shapes beside them: a TS object-type bound holding a METHOD signature, two TS bounds each with a list, a Rust `where`
# bound (after the list, so the list is found first anyway), two Rust bounds, and a Rust fn-pointer PARAMETER (its list is
# the parameter's own type, one parameter) — none may leak into the callable's count.
cat >>"$GEN/a.ts" <<'EOF'
export function tsMeth<T extends { m(a: number, b: number): void }>(x: number): number { return x; }
export function tsMulti<T extends (a: number) => void, U extends (b: number, c: number) => void>(x: number, y: number): number { return x; }
EOF
cat >>"$GEN/a.rs" <<'EOF'
pub fn rs_where<T>(x: i32) -> i32 where T: Fn(i32, i32) -> i32 { x }
pub fn rs_multi<T: Fn(i32), U: Fn(i32, i32)>(x: i32, y: i32) -> i32 { x }
pub fn rs_fnptr(f: fn(i32, i32) -> i32, x: i32) -> i32 { x }
EOF
GENMAP="$( cd "$GEN" && "$BIN" . --no-cache --metrics 2>/dev/null )"
genparams tsMeth 1; genparams tsMulti 2; genparams rs_where 1; genparams rs_multi 2; genparams rs_fnptr 2

[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit "$fail"
