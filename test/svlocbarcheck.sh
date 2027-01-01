#!/usr/bin/env bash
# svlocbarcheck.sh — the function LOC bar judges SystemVerilog functions and tasks, not their containers (the OPTIONAL grammar,
# -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON; audit 12-28 SV-3).
#
# The bug: --quality-delta's verbosity row (kLocBar = 60, the "large function" bar) judged every symbol with an extent, so a
# module grown from 52 to 82 lines read `<r kind="verbosity" sym="big" … gating="1">` and blocked: almost every real RTL module
# edit gated. A module, interface, program, package or class is a container whose extent is its items. The SystemVerilog row of
# LangFacts says so (locBarCallablesOnly) and quality.h locBarJudges skips those rows; a function or task is still judged.
#
#   (P) premise   --quality-delta answers on the two-commit tree and the head side holds every grown symbol (--defs).
#   (N) container no verbosity row for the grown module, interface, program, package, class, the module holding the task, or
#                 the class holding the method.
#   (T) callable  the grown task and the grown class method still gate (verbosity, gating="1", exit 2): the bar is not off for
#                 the language, and a method is judged whatever holds it.
#   (C) control   the same growth in a C++ struct still gates: no other language moved (that wider question stays open).
#   (S) stale ack a verbosity ack on a symbol that is now a container reads why="finding-gone"; a live function's ack does not.
# Red on a build before the fix: (N); (S) on bf44db9ab (#1225 before its CodeRabbit round: stale="0"). Mutant killed: every
# SystemVerilog symbol exempt (T).
#
# SVCHECK_EXPECT is test/svcheck.sh's switch: `on` makes a build without the grammar a FAILURE; unset, the gate prints one SKIP
# line there and exits 0.
#
# Usage:  SVCHECK_EXPECT=on bash test/svlocbarcheck.sh build-sv/ripwire
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "svlocbarcheck: no ripwire binary at $BIN — build first"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "svlocbarcheck: git required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/tmp"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "svlocbarcheck: BIN=$BIN"

VERSION="$( "$BIN" --version 2>&1 )"
case "$VERSION" in "ripwire "*) ;; *) no "premise: --version does not name ripwire: $VERSION"; exit 1 ;; esac
case "$VERSION" in
    *"grammars+=systemverilog"*) ok "premise: --version names grammars+=systemverilog" ;;
    *)  if [ "${SVCHECK_EXPECT:-auto}" = on ]; then
            no "premise: --version lacks grammars+=systemverilog (a default build?): $VERSION"; exit 1
        fi
        echo "  SKIP  a build without the optional SystemVerilog grammar (svcheck.sh's OFF arm covers it)"
        exit 0 ;;
esac

D="$TMP/tree"; mkdir -p "$D"
G=( git -C "$D" -c user.name=t -c user.email=t@t -c commit.gpgsign=false )
git -C "$D" init -q .
lines(){ local i; for (( i = 0; i < $1; i++ )); do printf "$2\n" "$i" "$i"; done; }
write(){   # write N: every construct holds N item lines
    { echo "module big_mod (input logic clk, output logic [7:0] y);"; echo "  logic [7:0] r;"; lines "$1" "  assign r[0] = clk ^ %d; // %d"; echo "endmodule"; } >"$D/mod.sv"
    { echo "interface big_if;"; lines "$1" "  logic s%d; // %d"; echo "endinterface"; } >"$D/ifc.sv"
    { echo "program big_prog;"; lines "$1" "  int p%d = %d;"; echo "endprogram"; } >"$D/prog.sv"
    { echo "package big_pkg;"; lines "$1" "  localparam int P%d = %d;"; echo "endpackage"; } >"$D/pkg.sv"
    { echo "class big_cls;"; lines "$1" "  int f%d = %d;"; echo "endclass"; } >"$D/cls.sv"
    { echo "module host;"; echo "  task automatic big_task(inout int n);"; lines "$1" "    n = n + %d; // %d"; echo "  endtask"; echo "endmodule"; } >"$D/task.sv"
    { echo "class mcls;"; echo "  function void big_meth(inout int n);"; lines "$1" "    n = n + %d; // %d"; echo "  endfunction"; echo "endclass"; } >"$D/meth.sv"
    { echo "struct BigS {"; lines "$1" "  int f%d = %d;"; echo "};"; } >"$D/s.cpp"
}
write 50; "${G[@]}" add -A; "${G[@]}" commit -q -m base
write 80; "${G[@]}" add -A; "${G[@]}" commit -q -m head

"$BIN" "$D" --no-cache --quality-delta=HEAD~1..HEAD --legend=compact >"$TMP/qd.xml" 2>"$TMP/qd.err"; qrc=$?
"$BIN" "$D" --no-cache --defs=big_mod,big_if,big_prog,big_pkg,big_cls,host,big_task,mcls,big_meth,BigS >"$TMP/defs.xml" 2>/dev/null
defs="$( grep -o '<d [^>]*>' "$TMP/defs.xml" | grep -c . )"
if grep -q '<quality-delta ' "$TMP/qd.xml" && [ "$defs" -ge 10 ]; then ok "(P) --quality-delta answered (exit $qrc); --defs sees $defs grown symbols"
else no "(P) --quality-delta gave no answer (exit $qrc: $( head -c 200 "$TMP/qd.err" )) or --defs saw $defs/10"; fi

row(){ grep -o "<r kind=\"verbosity\" sym=\"[^\"]*$1\"[^>]*>" "$TMP/qd.xml" | head -1; }
for s in big_mod big_if big_prog big_pkg big_cls host mcls; do
    r="$( row "$s" )"
    if [ -z "$r" ]; then ok "(N) container $s: no verbosity row"; else no "(N) container $s still judged by the function bar: $r"; fi
done
r="$( row big_task )"
if printf '%s' "$r" | grep -q 'gating="1"' && [ "$qrc" = 2 ]; then ok "(T) the grown task still gates: $r (exit $qrc)"
else no "(T) the grown task does not gate (exit $qrc): ${r:-no row}"; fi
r="$( row big_meth )"
if printf '%s' "$r" | grep -q 'gating="1"'; then ok "(T) the grown class method still gates: $r"
else no "(T) the grown class method does not gate: ${r:-no row}"; fi
r="$( row BigS )"
if printf '%s' "$r" | grep -q 'gating="1"'; then ok "(C) a C++ struct grown the same way still gates: $r"
else no "(C) the C++ control moved: ${r:-no row}"; fi

# (S) stale ack: a verbosity ack written while a module's extent was still judged reads finding-gone now that the bar skips it
#     (quality.h staleForMetricKind, Snapshot::locBarExempt). The ack is acquired the only way a fixed binary can: on a file-scope
#     function of the same name in the same file (the same quality key), which is then rewritten as the module. A function acked
#     the same way and still 80 lines stays a live ack (not stale).
A="$TMP/ack"; mkdir -p "$A"
GA=( git -C "$A" -c user.name=t -c user.email=t@t -c commit.gpgsign=false )
git -C "$A" init -q .
fn(){ { echo "function automatic int $1(input int n);"; echo "  int r = n;"; lines "$2" "  r = r + %d; // %d"; echo "  return r;"; echo "endfunction"; } >"$A/$1.sv"; }
fn stale_mod 50; fn live_fn 50; "${GA[@]}" add -A; "${GA[@]}" commit -q -m base
fn stale_mod 80; fn live_fn 80
"$BIN" "$A" --no-cache --quality-delta --quality-ack="fixture: accepted" >/dev/null 2>"$TMP/ack.err"
acked="$( grep -c '^ack verbosity ' "$A/.ripwire_quality_acks" 2>/dev/null )"
skey="$( grep '^ack verbosity .* p=stale_mod.sv:1 ' "$A/.ripwire_quality_acks" 2>/dev/null | awk '{print $3}' )"
lkey="$( grep '^ack verbosity .* p=live_fn.sv:1 ' "$A/.ripwire_quality_acks" 2>/dev/null | awk '{print $3}' )"
if [ "${acked:-0}" = 2 ] && [ -n "$skey" ] && [ -n "$lkey" ]; then ok "(S) premise: two verbosity acks written (stale_mod $skey, live_fn $lkey)"
else no "(S) premise: $acked verbosity acks (want 2: $( head -c 200 "$TMP/ack.err" ))"; fi
{ echo "module stale_mod (input logic clk, output logic [7:0] y);"; echo "  logic [7:0] r;"; lines 80 "  assign r[0] = clk ^ %d; // %d"; echo "endmodule"; } >"$A/stale_mod.sv"
"$BIN" "$A" --no-cache --quality-delta --show-stale --legend=compact >"$TMP/stale.xml" 2>/dev/null
sa="$( grep -o "<sa kind=\"verbosity\"[^>]*key=\"${skey:-none}\"[^>]*>" "$TMP/stale.xml" | head -1 )"
if printf '%s' "$sa" | grep -q 'why="finding-gone"'; then ok "(S) the module's verbosity ack reads finding-gone: $sa"
else no "(S) the module's verbosity ack is not reported stale: ${sa:-no <sa> row} ($( grep -o 'stale="[0-9]*"' "$TMP/stale.xml" | head -1 ))"; fi
if [ -n "$lkey" ] && ! grep -q "<sa [^>]*key=\"$lkey\"" "$TMP/stale.xml"; then ok "(S) the live 80-line function's ack is not stale"
else no "(S) the live function's ack ${lkey:-<unread>} was reported stale"; fi

[ "$fail" = 0 ] && { echo "svlocbarcheck: PASS"; exit 0; }
echo "svlocbarcheck: FAIL"; exit 1
