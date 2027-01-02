#!/usr/bin/env bash
# vrdeclscanlinearcheck.sh — Q2-A: the value-reference walk's "does this scope declare that name?" test
# (src/ingest_valuerefs.h) is near-LINEAR in a file's size, not quadratic in (identifiers x declarations).
#
# THE DEFECT. The walk declares on encounter and then, once per identifier in a value position, asks whether
# an enclosing scope already declares that name — `std::ranges::find( sc.decls, name )`, a LINEAR scan of
# that scope's declaration list. At FILE scope that list is every top-level name in the translation unit, so
# the cost is identifiers x top-level names. Four sites asked it: the shadow test in valueRefAt (the hot
# one, once per value-position identifier), declaringScope, typeOfName, and emitForwardedCalls. Ordinary
# hand-written code never notices — a file declares tens of names. A GENERATED or AMALGAMATED translation
# unit (one dispatch table, one bison/protobuf output, one sqlite-style amalgamation) has thousands of
# top-level names and hundreds of thousands of identifiers, and the product is the whole run.
#
# MEASURED BEFORE THE FIX, in INSTRUCTIONS RETIRED (`/usr/bin/time -l`, which is exact and does not care
# what else the host is doing — the readings below were taken at load average 16-37 on 18 cores and are
# reproducible to better than 0.03%), on the two corpora arm (C) generates. Both are ~3.08 MB, both hold
# 100 000 call-argument identifiers, and both declare 14 000 file-scope names; they differ only in whether
# those names are in the SAME file as the identifiers:
#
#            declarations in the hot file   instructions retired
#   lo              100 (13 900 next door)        20.04 e9
#   hi           14 000                           46.03 e9
#
# so the scan is 25.99 e9 instructions — 56.5% of the whole run. After the fix the same pair reads 19.87 e9
# and 19.90 e9: the difference is 0.15%, and the hi corpus costs 2.31x fewer instructions than it did.
#
# THE FIX. VrScope grows a MEMBERSHIP side-table (`declSet`, filled lazily from a watermark past
# kVrDeclSetMin names) and those four tests read it. `decls` stays the ordered, duplicate-preserving truth:
# every reader that depends on ORDER or MULTIPLICITY still reads the vector — emitForwardedCalls' sortUnique
# inputs, and `types`' reverse scan, which must find the LAST type recorded for a name. Only a yes/no
# membership question moved, so no answer byte moves. Arm (A) is what holds that claim to account.
#
# Arms:
#   (P) THE RUNNER — test/lib/caprun.py works on this host: an exit status passes through, the cap is
#       enforced, and a command that cannot start reports EXECFAIL rather than a fast timing (#277).
#   (A) CORRECTNESS, as a CROSS-IMPLEMENTATION ORACLE. The fix has two code paths — the short-list scan
#       under kVrDeclSetMin and the side-table past it — and the only way an input picks one is the number
#       of names in the scope. So arm A runs the SAME shadowing question in four cells: file scope under /
#       over the threshold x the shadowing block scope under / over it, where the padding names are never
#       referenced and so cannot legitimately move anything. All four must report value_refs="1" for a
#       function that is bound once as a value and shadowed once by a local of the same name. A cell that
#       answered 2 would mean the scan found a shadow the set missed, or the reverse.
#   (B) NEAR-LINEAR SCALING — a generated file at ~190 KB / ~770 KB / ~3.1 MB, where BOTH the declaration
#       count and the identifier count step 4x, so the input is 4x and a quadratic term is 16x. Each 4x step
#       must cost at most 8x, the same generous-but-decisive slack test/traceasanlinearcheck.sh uses. Three
#       reps per size in CPU time, round-robin across the sizes, and the ratios compare each size's MINIMUM.
#   (C) THE DECL-COUNT DIFFERENTIAL — the 56.5% measurement above, as a bound: the many-declaration corpus
#       must cost at most 1.6x the symbol-matched twin that keeps its declarations next door.
#
# WHY THESE TWO ARMS ARE TIMED AND NOT COUNTED, when the measurement of record above is a counter: there is
# no instruction counter a shell gate can read on BOTH CI legs. `/usr/bin/time -l` reports one on macOS and
# not on Linux; `perf stat` needs perf_event access a CI container usually refuses. So the bars here are
# the child's user+sys CPU time (caprun.py --clock cpu), the next-best thing to a counter: a process that is
# runnable but waiting for a core accrues none of it. They were WALL medians of 5 until 12-01, and on
# overloaded macOS runners the wait dominated — B1 read 116 -> 1218 ms ("looks quadratic") for a step that
# costs 3.4x (TIMING-ARMS-CPU). Noise in CPU time can only ADD cost, never remove it, so each size keeps
# its MINIMUM of three rather than a median: a quadratic is slow on every rep, so the minimum keeps it. The
# fixed binary read 3.4x / 3.9x against the 8x step cap and 1.06x against the 1.6x differential cap, the
# unfixed one 9.3x and 2.27x in instructions (5.3x / 9.3x counted, 2.20-2.35x timed). A number taken here
# is a regression bar, not a published delta; the counter above is the published one.
#   (D) RULE SELF-TESTS — arms B and C decide on integer arithmetic over per-size minimums; (D) runs those two rules
#       on fixed numbers (the pre-fix readings, and a passing post-fix set) so a green B/C cannot come from
#       an arithmetic slip in the comparison itself.
#
# MUTATION CONTROL. Revert the four call sites to `std::ranges::find( sc.decls, … )` — or just point this
# gate at a binary built before the fix — and re-run: (A) still passes, because the fix is a cost change and
# not a capability change, while B2 and C1 go red. The readings it was taken from, instructions retired on
# the left (exact) and wall medians of 5 on the right (load 16-37, 18 cores):
#
#                arm B, instructions           arm B, wall medians        arm C
#                1x      4x      16x           1x     4x     16x         lo       hi      ratio
#   pre-fix      1.35e9  7.12e9  66.51e9       0.05s  0.30s  2.66s       946ms    2149ms  2.27x
#   fixed        1.14e9  3.89e9  15.11e9       0.08s  0.30s  1.23s       952ms    1001ms  1.05x
#   pre-fix step         5.3x    9.3x
#   fixed step           3.4x    3.9x
#
# B1 is NOT a red arm: pre-fix its step is 5.3x counted, under the same cap, because the quadratic term is
# still small at 190 KB. It is kept because it is what proves the 1x cell is a real baseline and not a
# timer-granularity reading. B2 and C1 are the arms that bite.
#
# Usage:  bash test/vrdeclscanlinearcheck.sh   |   bash test/vrdeclscanlinearcheck.sh ./build/ripwire .
#         RIPWIRE_BIN=asan/ripwire bash test/vrdeclscanlinearcheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" vrdeclscanlinearcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "vrdeclscanlinearcheck: python3 required"; exit 2; }
echo "vrdeclscanlinearcheck: BIN=$BIN"

# ===================================================================================================
# (P) THE RUNNER — arms B and C time every run through test/lib/caprun.py, never timeout(1): stock macOS
# ships no timeout(1), and a shell's 127 in one millisecond reads as a very fast sample (#277).
# ===================================================================================================
echo "-- (P) the capped runner works on this host"
CAPRUN="$ROOT/test/lib/caprun.py"
capRun(){ python3 "$CAPRUN" "$@" 2>&1 | tail -1; }   # capRun SECONDS [opts] -- CMD… -> "rc=N ms=M" | "TIMEOUT ms=M" | "EXECFAIL …"
if [ ! -f "$CAPRUN" ]; then
    no "P0: the runner test/lib/caprun.py is missing — arms B and C cannot time anything"
else
    # P1/P3/P4/P5 caps are 30-60 s, not 5: they only stop a hang, and under 8 background copies on an M2 starting even
    # `sh -c 'exit 3'` took over 5 s (TIMING-ARMS-CPU 12-01) -- a cap that tight is itself a wall-clock arm.
    P1="$( capRun 30 -- sh -c 'exit 3' )"; P2="$( capRun 1 -- sleep 5 )"; P3="$( capRun 30 -- "$TMP/no-such-binary" )"
    case "$P1" in "rc=3 "*) ok "P1: an exit status passes through the runner ($P1)" ;; *) no "P1: the runner did not report rc=3: $P1" ;; esac
    case "$P2" in "TIMEOUT "*) ok "P2: the runner enforces its cap ($P2)" ;; *) no "P2: the runner did not time out a 5 s sleep under a 1 s cap: $P2" ;; esac
    case "$P3" in "EXECFAIL "*) ok "P3: a command that cannot start is EXECFAIL, never a timing" ;; *) no "P3: a missing command was not reported as EXECFAIL: $P3" ;; esac
    # P4/P5: the arms below time with --clock cpu. A process that only WAITS accrues no CPU (P4: a 1 s sleep reads under
    # 300 ms), and one that works does (P5: a 0.4 s busy loop reads at least 200 ms) -- so a samples row can be neither
    # wall time in disguise nor a clock stuck at its 1 ms floor.
    P4="$( capRun 30 --clock cpu -- sleep 1 )"
    P5="$( capRun 60 --clock cpu -- python3 -c 'import time
t = time.process_time()
while time.process_time() - t < 0.4: pass' )"
    p4ms=-1; case "$P4" in "rc=0 ms="*) p4ms="${P4#rc=0 ms=}" ;; esac
    p5ms=-1; case "$P5" in "rc=0 ms="*) p5ms="${P5#rc=0 ms=}" ;; esac
    if [ "$p4ms" -ge 0 ] && [ "$p4ms" -lt 300 ]; then
        ok "P4: --clock cpu does not count waiting (a 1 s sleep reads $P4)"
    else
        no "P4: a 1 s sleep read '$P4' under --clock cpu -- the clock counts waiting, or did not time it"
    fi
    if [ "$p5ms" -ge 200 ]; then
        ok "P5: --clock cpu counts work (a 0.4 s busy loop reads $P5)"
    else
        no "P5: a 0.4 s busy loop read '$P5' under --clock cpu -- the clock misses work, or did not time it"
    fi
fi

# ===================================================================================================
# (A) the cross-implementation oracle: the same shadowing question on both sides of kVrDeclSetMin
# ===================================================================================================
echo
echo "-- (A) the shadow test answers identically under the short-list scan and the side-table"
# kVrDeclSetMin is 32 in src/ingest_valuerefs.h. 4 pads stay under it; 60 cross it. The pad names are
# declared and never referenced, so no reading of the fixture makes them change value_refs.
genShadow(){ # $1 = dir, $2 = file-scope pads, $3 = block-scope pads
    python3 - "$1" "$2" "$3" <<'PY'
import os, sys
d, fpad, bpad = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
os.makedirs(d, exist_ok=True)
L = ["extern void reg( void (*cb)( int ) );\n"]
for i in range(fpad):
    L.append("static int f_pad_%05d = %d;\n" % (i, i))
L.append("\nstatic void handler( int x )\n{\n    (void)x;\n}\n\n")
L.append("static void bind_one( void )\n{\n    reg( handler );\n}\n\n")
L.append("static void shadowed_bind( void )\n{\n    int handler = 1;\n")
for i in range(bpad):
    L.append("    int b_pad_%05d = %d;\n" % (i, i))
L.append("    reg( handler );\n}\n")
open(os.path.join(d, "a.c"), "w").write("".join(L))
PY
}
refsOf(){ "$BIN" "$1" --callers=handler --no-cache 2>/dev/null | grep -o 'value_refs="[0-9]*"' | head -1; }
aCells=0
for fpad in 4 60; do
    for bpad in 1 60; do
        cell="$TMP/sh_${fpad}_${bpad}"
        genShadow "$cell" "$fpad" "$bpad"
        got="$( refsOf "$cell" )"
        aCells=$(( aCells + 1 ))
        if [ "$got" = 'value_refs="1"' ]; then
            ok "A$aCells: file-scope pads=$fpad block-scope pads=$bpad -> $got (the local shadow still hides the function)"
        else
            no "A$aCells: file-scope pads=$fpad block-scope pads=$bpad -> '$got', wanted value_refs=\"1\""
        fi
    done
done
[ "$aCells" = 4 ] || no "A0: expected 4 oracle cells, ran $aCells"

# ===================================================================================================
# the generated-amalgamation fixture, and the timing plumbing arms B and C share
# ===================================================================================================
# H declarations and U call-argument uses of them in ONE hot file, plus SPILL further declarations in a
# SECOND file. The spill file is what makes arm C a real control: a corpus with 100 declarations in the hot
# file and 13 900 next door has the SAME byte size, the SAME identifier count AND the SAME symbol count as
# one with all 14 000 in the hot file, so the only thing that differs is the length of the list the shadow
# test scans. An earlier revision padded with COMMENT lines instead, which matched the bytes but left the
# low-declaration twin 13 900 symbols lighter — a real linear saving in resolve and rank that rode on the
# measurement as if it were the scan, and that widened the ratio from 1.05x to 1.38x on a loaded host.
genAmalg(){ # $1 = dir, $2 = H (hot file), $3 = U, $4 = SPILL (second file)
    python3 - "$1" "$2" "$3" "$4" <<'PY'
import os, sys
d, H, U, SPILL = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), int(sys.argv[4])
os.makedirs(d, exist_ok=True)
w = ["/* generated dispatch amalgamation */\n", "extern void reg( int );\n"]
for i in range(H):
    w.append("static int g_slot_%06d = %d;\n" % (i, i))
k = 0
f = 0
while k < U:
    w.append("static void drive_%06d( void )\n{\n" % f)
    for _ in range(200):
        if k >= U:
            break
        w.append("    reg( g_slot_%06d );\n" % (k % max(H, 1)))
        k += 1
    w.append("}\n")
    f += 1
open(os.path.join(d, "amalg.c"), "w").write("".join(w))
e = ["/* generated dispatch amalgamation */\n", "extern void reg( int );\n"]
for i in range(SPILL):
    e.append("static int g_more_%06d = %d;\n" % (i, i))
open(os.path.join(d, "spill.c"), "w").write("".join(e))
PY
}
# A hang is the failure mode itself, not "slow": a per-run 60 s cap turns "it never returned" into an
# explicitly huge number instead of killing the gate out from under the harness.
TIMED_OUT_MS=99999999
samplesOk=1
# --stdout/--stderr go to the runner's own sinks, not to this shell: the map is one long line with NO
# trailing newline (G4), so letting it share stdout with the runner would glue the XML onto the "rc=0 ms="
# line and `tail -1` would hand back a result nothing can parse.
# --clock cpu: ms= is the child's user+sys CPU time, not wall (the 60 s cap stays wall: a hang may burn no CPU).
timedMap(){ capRun 60 --cwd "$TMP" --stdout /dev/null --stderr /dev/null --clock cpu -- "$BIN" "$1" --no-cache; }
msOf(){ case "$1" in "rc=0 ms="*) printf '%s' "${1#rc=0 ms=}" ;; *) printf '%s' "$TIMED_OUT_MS" ;; esac; }
checkSamples(){ local label="$1" r; shift; for r in "$@"; do
    case "$r" in "rc=0 ms="*|"TIMEOUT "*) ;; *) samplesOk=0; no "B0: a $label run is not a timing sample — $r" ;; esac
done; }
minMs(){ local r; for r in "$@"; do msOf "$r"; echo; done | sort -n | head -1; }   # a timeout counts as TIMED_OUT_MS
allMs(){ local r; for r in "$@"; do printf '%s ' "$( msOf "$r" )"; done; }
REPS=3

# ===================================================================================================
# (B) near-linear scaling: both the declaration count and the identifier count step 4x
# ===================================================================================================
echo
echo "-- (B) near-linear scaling: declarations AND identifiers both step 4x (input 4x, a quadratic term 16x)"
genAmalg "$TMP/s1" 3250  3250   0
genAmalg "$TMP/s2" 13000 13000  0
genAmalg "$TMP/s3" 52000 52000  0
echo "     sizes: $( wc -c < "$TMP/s1/amalg.c" ) / $( wc -c < "$TMP/s2/amalg.c" ) / $( wc -c < "$TMP/s3/amalg.c" ) bytes"
B1S=(); B2S=(); B3S=()
for (( rep = 0; rep < REPS; ++rep )); do
    B1S+=( "$( timedMap "$TMP/s1" )" ); B2S+=( "$( timedMap "$TMP/s2" )" ); B3S+=( "$( timedMap "$TMP/s3" )" )
done
checkSamples "1x" "${B1S[@]}"; checkSamples "4x" "${B2S[@]}"; checkSamples "16x" "${B3S[@]}"
b1=$( minMs "${B1S[@]}" ); b2=$( minMs "${B2S[@]}" ); b3=$( minMs "${B3S[@]}" )
echo "     samples (cpu ms): 1x [ $( allMs "${B1S[@]}" )]  4x [ $( allMs "${B2S[@]}" )]  16x [ $( allMs "${B3S[@]}" )]"
echo "     min of $REPS (cpu): 1x ${b1} ms   4x ${b2} ms   16x ${b3} ms"
# B_FLOOR_MS: the 1x cell is ~50 ms, close enough to process-start cost that a fast host could read it as
# 25 and turn a healthy 3.4x step into a false 7x. Treating anything under the floor as the floor makes the
# cap no tighter than "4x the floor x 8" and cannot hide a quadratic, which is 16x of a much larger number.
B_FLOOR_MS=40
stepOk(){ # $1 = the smaller cell's min ms, $2 = the 4x cell's
    if [ "$1" -ge "$TIMED_OUT_MS" ] || [ "$2" -ge "$TIMED_OUT_MS" ]; then return 1; fi
    local base="$1"; [ "$base" -lt "$B_FLOOR_MS" ] && base="$B_FLOOR_MS"
    [ "$2" -le $(( base * 8 )) ]
}
if [ "$samplesOk" = 1 ]; then
    if stepOk "$b1" "$b2"; then
        ok "B1: 1x -> 4x cost ${b1}ms -> ${b2}ms, <= 8x — not quadratic"
    else
        no "B1: 1x -> 4x cost ${b1}ms -> ${b2}ms, more than 8x — looks quadratic"
    fi
    if stepOk "$b2" "$b3"; then
        ok "B2: 4x -> 16x cost ${b2}ms -> ${b3}ms, <= 8x — not quadratic"
    else
        no "B2: 4x -> 16x cost ${b2}ms -> ${b3}ms, more than 8x — looks quadratic"
    fi
fi

# ===================================================================================================
# (C) the decl-count differential at matched bytes AND matched symbols — the 56.5% measurement, as a bound
# ===================================================================================================
echo
echo "-- (C) 14 000 declarations in the hot file vs 100 (the other 13 900 next door): same bytes, same symbols,"
echo "       same 100 000 identifiers — the only difference is the length of the list the shadow test scans"
genAmalg "$TMP/hi" 14000 100000 0
genAmalg "$TMP/lo" 100   100000 13900
cBytes(){ printf '%s' "$(( $( wc -c < "$1/amalg.c" ) + $( wc -c < "$1/spill.c" ) ))"; }
echo "     corpus bytes: hi $( cBytes "$TMP/hi" )   lo $( cBytes "$TMP/lo" )"
CH=(); CL=()
for (( rep = 0; rep < REPS; ++rep )); do CH+=( "$( timedMap "$TMP/hi" )" ); CL+=( "$( timedMap "$TMP/lo" )" ); done
checkSamples "hi" "${CH[@]}"; checkSamples "lo" "${CL[@]}"
ch=$( minMs "${CH[@]}" ); cl=$( minMs "${CL[@]}" )
echo "     samples (cpu ms): hi [ $( allMs "${CH[@]}" )]  lo [ $( allMs "${CL[@]}" )]"
echo "     min of $REPS (cpu): hi ${ch} ms   lo ${cl} ms"
# The cap is RELATIVE to the lo cell measured in the same minute on the same host, so a loaded box slows
# both arms together and moves the ratio very little. C_FLOOR_MS keeps a timer-granular lo minimum from
# making the cap absurdly tight.
C_CAP_PCT=160; C_FLOOR_MS=50
cWithin(){ # $1 = lo ms, $2 = hi ms
    if [ "$1" -ge "$TIMED_OUT_MS" ] || [ "$2" -ge "$TIMED_OUT_MS" ]; then return 1; fi
    local base="$1"; [ "$base" -lt "$C_FLOOR_MS" ] && base="$C_FLOOR_MS"
    [ $(( $2 * 100 )) -le $(( base * C_CAP_PCT )) ]
}
if [ "$samplesOk" = 1 ]; then
    capMs=$(( ( cl < C_FLOOR_MS ? C_FLOOR_MS : cl ) * C_CAP_PCT / 100 ))
    if cWithin "$cl" "$ch"; then
        ok "C1: the 14 000-in-the-hot-file corpus cost ${ch} ms, within ${capMs} ms (1.6x the symbol-matched twin's ${cl} ms)"
    else
        no "C1: the 14 000-in-the-hot-file corpus cost ${ch} ms, over ${capMs} ms (1.6x the symbol-matched twin's ${cl} ms) — the scan is still paid per identifier"
    fi
fi

# ===================================================================================================
# (D) the two rules, on fixed numbers
# ===================================================================================================
echo
echo "-- (D) the B and C rules, self-tested on fixed readings"
dn=0
dB(){ dn=$(( dn + 1 )); local got=fail; stepOk "$2" "$3" && got=pass
      if [ "$got" = "$4" ]; then ok "D$dn: B rule, $1 -> $got"; else no "D$dn: B rule, $1 -> said $got, wanted $4"; fi; }
dC(){ dn=$(( dn + 1 )); local got=fail; cWithin "$2" "$3" && got=pass
      if [ "$got" = "$4" ]; then ok "D$dn: C rule, $1 -> $got"; else no "D$dn: C rule, $1 -> said $got, wanted $4"; fi; }
dB "pre-fix 4x step (300 -> 2660 ms, 8.9x)" 300 2660 fail
dB "a linear 4x step (300 -> 1200 ms)" 300 1200 pass
dB "a step that hit the runner cap" 300 "$TIMED_OUT_MS" fail
dC "pre-fix differential (946 / 2149 ms, 2.27x)" 946 2149 fail
dC "a flat differential (952 / 1001 ms, 1.05x)" 952 1001 pass
dC "a differential whose lo cell timed out" "$TIMED_OUT_MS" 1001 fail
[ "$dn" = 6 ] || no "D0: expected 6 rule self-tests, ran $dn"

if [ "$fail" = 0 ]; then
    echo "ALL PASS"
else
    echo "FAILURES ABOVE"
fi
exit "$fail"
