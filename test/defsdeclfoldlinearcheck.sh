#!/usr/bin/env bash
# defsdeclfoldlinearcheck.sh — the C-family declaration fold behind --defs (and every verb that groups definitions:
# defattrib.h defGroupsOf) lexes each source file ONCE, not once per (declaration, definition) pair.
#
# THE DEFECT (2026-12-17). `--defs=mongoose.c:EDMAC_IRQHandler` on cesanta/mongoose at 05e5533 (issue 2641's base) took
# 30 s warm, and a 16-name call 235 s: the selector `mongoose.c` names 107 copies of the amalgamated file (examples/*),
# each holding a prototype and a definition, so the match list is 214 symbols. The fold (editcheck.h
# editCheckDeclFoldTargets, defattrib.h defGroupUntied) tests every (declaration, definition) pair the parser fields
# admit — 107 x 107 — and each test read the declaration's signature with editCheckSignatureOf, which built a fresh
# EditCheckBraceLexer and lexed the WHOLE ~600 KB file to learn one offset's scope chain. Work: pairs x file bytes,
# quadratic in the number of copies. The fix reads a file's scope chains once (EditCheckScopeIndex, the one-pass index
# argtypepick.h already uses) and keeps it on the EditCheckSources that holds the file's text.
#
# WHY A COUNTER AND NOT A CLOCK (the house rule, test/qualityrescanlinearcheck.sh): every arm reads an OPERATION COUNT
# out of the binary — RIPWIRE_TEST_BRACE_LEX_COUNTERS=1 prints one `ripwire: bracelex passes=P bytes=B` line on stderr
# at exit — never a wall-clock time. A count is exact, load-free and equal on every host: ONE run per size, no slack.
#
# ARM SHAPE. (P) the instrument is readable under the variable and silent without it. (A) the fold still folds: each
# copy's prototype joins its own definition (defs=N, not 2N), at both sizes — a fix that skipped the fold would pass
# (B) trivially. (B) 4x the copies (fixed file size) costs at most 8x the lexed bytes; the quadratic costs 16x.
# (S) self-tests the ratio rule on the numbers the unfixed binary measured, so a rule that cannot fail is caught here.
# Two prototype shapes, two code paths: `int f(int)` folds (editCheckDeclFoldTargets), `void f(void)` stays its own
# group and is tested pairwise by defGroupUntied — mongoose's IRQ handlers are the second shape.
#
# MUTATION CONTROL. The unfixed binary (the counter seam without the fix) must FAIL B1 and B2 of both shapes and pass
# every other arm (recorded 2026-12-17: exactly those four failed):
#     RIPWIRE_BIN=<unfixed>/ripwire bash test/defsdeclfoldlinearcheck.sh
#
# Usage:  bash test/defsdeclfoldlinearcheck.sh [./build/ripwire]
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" defsdeclfoldlinearcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "defsdeclfoldlinearcheck: python3 required"; exit 2; }
echo "defsdeclfoldlinearcheck: BIN=$BIN"

CTR=RIPWIRE_TEST_BRACE_LEX_COUNTERS

# counterOf NAME ERRFILE -> the counter's value, or the empty string when the line does not carry it
counterOf(){ grep -ao "ripwire: bracelex .*" "$2" | grep -ao "$1=[0-9]*" | head -1 | cut -d= -f2; }

# ratioVerdict SMALL BIG CAP -> "pass" when BIG <= SMALL * CAP, else "fail"; a zero SMALL is "zero" (the scan did not run)
ratioVerdict(){
    if [ "$1" -le 0 ]; then echo zero; elif [ "$2" -le $(( $1 * $3 )) ]; then echo pass; else echo fail; fi
}
ratio(){ # $1 label, $2 small, $3 big, $4 cap
    case "$( ratioVerdict "$2" "$3" "$4" )" in
        zero) no "$1: the 1x counter is $2 — nothing was lexed, so the ratio means nothing" ;;
        pass) ok "$1: 4x the copies cost $2 -> $3 ($(( $3 * 100 / $2 ))%, cap $(( $4 * 100 ))%) — not quadratic" ;;
        *)    no "$1: 4x the copies cost $2 -> $3 ($(( $3 * 100 / $2 ))%, over the $(( $4 * 100 ))% cap) — quadratic in the copies" ;;
    esac
}

# fixture DIR COPIES SHAPE -> COPIES directories m<i>/big.c, each a prototype of irq_handler, 300 filler functions
# (~12 KB), then irq_handler's definition: the amalgamated-file shape, one prototype + one definition per copy.
# SHAPE fold: `int irq_handler(int code)` — the identity rule proves each prototype declares its own file's
#             definition, so the fold joins them (editcheck.h editCheckDeclFoldTargets): defs=COPIES.
# SHAPE void: `void irq_handler(void)` — mongoose's IRQ-handler shape; the pair stays Unproven, so every prototype keeps
#             its own group and defattrib.h defGroupUntied tests it against every definition: defs=2 x COPIES.
fixture(){
    rm -rf "$1"; mkdir -p "$1"
    python3 - "$1" "$2" "$3" <<'PY2'
import os, sys
root, n, shape = sys.argv[1], int(sys.argv[2]), sys.argv[3]
proto, defn = ( "int irq_handler(int code)", "{ return filler0(code); }" ) if shape == "fold" else ( "void irq_handler(void)", "{ filler0(1); }" )
body = [proto + ";"]
body += ["static int filler%d(int x) { return x + %d; }" % (k, k) for k in range(300)]
body += [proto + " " + defn]
for i in range(n):
    os.makedirs(os.path.join(root, "m%d" % i))
    with open(os.path.join(root, "m%d" % i, "big.c"), "w") as f:
        f.write("\n".join(body) + "\n")
PY2
}

# warmDefs DIR TAG -> indexes DIR into a private cache, then runs the counted --defs call warm:
# "$TMP/TAG.out" (stdout), "$TMP/TAG.err" (stderr with the bracelex line), "$TMP/TAG.rc"
warmDefs(){
    "$BIN" "$1" --defs=big.c:irq_handler --def-sigs=off --cache="$TMP/$2.blob" >/dev/null 2>&1   # status: the counted run below is what is judged
    env "$CTR=1" "$BIN" "$1" --defs=big.c:irq_handler --def-sigs=off --cache="$TMP/$2.blob" >"$TMP/$2.out" 2>"$TMP/$2.err"
    echo $? >"$TMP/$2.rc"
}

# ===================================================================================================
# (P) THE INSTRUMENT
# ===================================================================================================
echo "-- (P) the brace-lexer counter seam"
fixture "$TMP/p" 2 fold
warmDefs "$TMP/p" p
"$BIN" "$TMP/p" --defs=big.c:irq_handler --def-sigs=off --cache="$TMP/p.blob" >/dev/null 2>"$TMP/p.off"; P_OFF_RC=$?
if grep -aq 'ripwire: bracelex ' "$TMP/p.err"; then
    ok "P1: a run under $CTR=1 emits the bracelex line"
else
    no "P1: no bracelex line under $CTR=1 (rc=$( cat "$TMP/p.rc" )) — every arm below would read nothing"; head -c 300 "$TMP/p.err"
fi
if [ "$P_OFF_RC" != 0 ]; then
    no "P2: the run without the variable failed (rc=$P_OFF_RC), so its silence proves nothing"
elif grep -aq 'ripwire: bracelex ' "$TMP/p.off"; then
    no "P2: a run WITHOUT $CTR emitted the bracelex line — the seam is not test-only"
else
    ok "P2: a run without the variable emits no bracelex line"
fi
pmiss=
for name in passes bytes; do
    grep -aq "bracelex .*$name=" "$TMP/p.err" || pmiss="$pmiss $name"
done
if [ -z "$pmiss" ]; then
    ok "P3: the line carries both counter names"
else
    no "P3: the bracelex line is missing:$pmiss"
fi

# ===================================================================================================
# (A)+(B) 6 copies, then 24 (4x), each file the same size, in both prototype shapes
# ===================================================================================================
SMALL=6; BIG=24
for shape in fold void; do
    fixture "$TMP/s_$shape" "$SMALL" "$shape"; warmDefs "$TMP/s_$shape" "s_$shape"
    fixture "$TMP/b_$shape" "$BIG" "$shape";   warmDefs "$TMP/b_$shape" "b_$shape"
done

echo "-- (A) the grouping is unchanged: a provable prototype folds into its definition, an unprovable one keeps its row"
for shape in fold void; do
    for n in $SMALL $BIG; do
        tag="$( [ "$n" = "$SMALL" ] && echo s || echo b )_$shape"
        want="$( [ "$shape" = fold ] && echo "$n" || echo $(( n * 2 )) )"
        rc="$( cat "$TMP/$tag.rc" )"
        got="$( grep -o '<name q="big.c:irq_handler" defs="[0-9]*"' "$TMP/$tag.out" | grep -o 'defs="[0-9]*"' )"
        if [ "$rc" = 0 ] && [ "$got" = "defs=\"$want\"" ]; then
            ok "A-$shape-$n: rc=0 and defs=\"$want\" for $n copies"
        else
            no "A-$shape-$n: rc=$rc, got '${got:-no name row}', want defs=\"$want\""
        fi
        rows="$( grep -o '<d n="irq_handler" t="fn"' "$TMP/$tag.out" | wc -l | tr -d ' ' )"
        decls="$( grep -o '<d n="irq_handler" t="fn"[^>]*decl_only="1"' "$TMP/$tag.out" | wc -l | tr -d ' ' )"
        # the page holds at most 16 rows (kDefRowsCap); unfolded, each copy's prototype and definition sort side by side
        wantDecls="$( [ "$shape" = fold ] && echo 0 || echo $(( rows / 2 )) )"
        if [ "$rows" -ge 1 ] && [ "$decls" = "$wantDecls" ]; then
            ok "A-$shape-$n rows: $rows irq_handler rows on the page, $decls of them decl_only (want $wantDecls)"
        else
            no "A-$shape-$n rows: $rows irq_handler rows, $decls decl_only (want >=1 rows and $wantDecls decl_only)"; head -c 600 "$TMP/$tag.out"
        fi
    done
done

echo "-- (B) 4x the copies of one file: lexed bytes and lexer passes grow at most 8x"
for shape in fold void; do
    SB="$( counterOf bytes "$TMP/s_$shape.err" )"; BB="$( counterOf bytes "$TMP/b_$shape.err" )"
    SP="$( counterOf passes "$TMP/s_$shape.err" )"; BP="$( counterOf passes "$TMP/b_$shape.err" )"
    if [ -n "$SB" ] && [ -n "$BB" ] && [ -n "$SP" ] && [ -n "$BP" ]; then
        ok "B0-$shape: both sizes report counters (bytes $SB / $BB, passes $SP / $BP)"
        ratio "B1-$shape lexed bytes" "$SB" "$BB" 8
        ratio "B2-$shape lexer passes" "$SP" "$BP" 8
    else
        no "B0-$shape: a counter is missing (bytes '$SB' / '$BB', passes '$SP' / '$BP')"
    fi
done

# ===================================================================================================
# (S) THE RULE ITSELF — measured on the unfixed binary (the counter seam alone, 2026-12-17): fold bytes 598,878 ->
#     8,555,400 and passes 42 -> 600 (14.29x); void bytes 697,907 -> 8,901,875 and passes 49 -> 625 (12.76x). Not a clean
#     16x because each copy is also lexed a fixed number of times; the pair term dominates by 24 copies and grows with them.
#     The rule must fail those and pass a linear 4x.
# ===================================================================================================
echo "-- (S) the ratio rule can fail"
if [ "$( ratioVerdict 598878 8555400 8 )" = fail ] && [ "$( ratioVerdict 49 625 8 )" = fail ]; then
    ok "S1: the unfixed binary's 14.29x / 12.76x fail the 8x cap"
else
    no "S1: the rule passes the unfixed binary's numbers — it cannot catch the defect"
fi
if [ "$( ratioVerdict 100 400 8 )" = pass ] && [ "$( ratioVerdict 0 400 8 )" = zero ]; then
    ok "S2: a linear 4x passes, and a zero baseline is refused rather than passed"
else
    no "S2: the rule mis-reads a linear 4x or a zero baseline"
fi

if [ "$fail" = 0 ]; then echo "ALL PASS"; exit 0; fi
echo "FAILURES"; exit 1
