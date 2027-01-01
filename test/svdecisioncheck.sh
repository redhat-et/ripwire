#!/usr/bin/env bash
# svdecisioncheck.sh — SystemVerilog if / case / loops are decisions (the OPTIONAL grammar, -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON;
# audit 12-28 SV-2).
#
# The bug: the shared decision predicate (ingest_metrics.h isDecisionType) named no SystemVerilog kind except the ternary, and
# counted `case_statement`, which is the WHOLE case in this grammar — a 15-branch if chain read cx=1 ccx=0, a triple loop cx=1.
# The language's vocabulary is now its row of the keyword channel (cc_svControlFacts): one decision per cond_predicate (if / else
# if), per non-default case / case-inside / randcase arm, per loop (for, foreach, while, do-while, repeat, forever), per ternary
# and per && / ||; the if, the case container, the loops and the ternary open a nesting level; an else / else-if costs a flat +1
# (cognitive) and does not deepen, whichever of the grammar's two else-if shapes the parse took.
#
#   (P) premise   the binary names the grammar and --metrics lists every function / task of the fixture.
#   (S) values    cx, ccx and nest of each SV def equal the hand count — the same numbers the C++ twin of each def reads.
#   (C) control   the C++ twins in the same tree read their known values (no other language moved), and the module itself is
#                 still not measured (cx="0").
#                 f_attr: an attribute between `else` and `if` keeps the link, f_label: a label still breaks it; f_ifdef: an item holding only a compiler directive
#                 (`ifdef / `else / `endif between the arms) is no arm (CodeRabbit on #1225).
#   (W) twins     each SV chain reads its C++ twin's numbers, read from this run (dec_c / dec_l: a comment between `else` and
#                 `if`, in a chain long enough for the parse to take the nested shape). A comma case list is the one shape
#                 pinned to DIFFER: `1, 2, 3:` is one arm (one decision), C's `case 1: case 2: case 3:` three.
# Red on a build before the fix: (S); dec_c / dec_l and (W) also on the first cut of this branch (the comment broke the link:
# 16/35/6). Mutants killed: the case container counted (f_case), the default arm counted (f_case, f_casezx), the nested else-if
# read as a fresh if (decode's nest and ccx), the comment not skipped (dec_c, dec_l). Red on bf44db9ab (#1225 before its review
# round): f_attr 4/8/3 and f_ifdef 7/1/1.
#
# SVCHECK_EXPECT is test/svcheck.sh's switch: `on` makes a build without the grammar a FAILURE; unset, the gate prints one SKIP
# line there and exits 0.
#
# Usage:  SVCHECK_EXPECT=on bash test/svdecisioncheck.sh build-sv/ripwire
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "svdecisioncheck: no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "svdecisioncheck: python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/tmp"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "svdecisioncheck: BIN=$BIN"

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

FIX="$TMP/fix"; mkdir -p "$FIX"
cat >"$FIX/cx.sv" <<'SV'
module cxm;
  function automatic int f_line(input int a);
    return a + 1;
  endfunction
  function automatic int f_chain(input int a);
    if (a == 0) return 1;
    else if (a == 1) return 2;
    else if (a == 2) return 3;
    else return 4;
  endfunction
  function automatic int f_case(input int a);
    case (a)
      0: return 1;
      1, 2: return 2;
      3: return 3;
      default: return 4;
    endcase
  endfunction
  function automatic int f_casezx(input logic [3:0] a);
    casez (a) 4'b1???: return 1; 4'b01??: return 2; endcase
    casex (a) 4'b001x: return 3; default: return 4; endcase
  endfunction
  function automatic int f_inside(input int a);
    case (a) inside
      [0:3]: return 1;
      5: return 2;
      default: return 3;
    endcase
  endfunction
  task automatic t_rand(inout int n);
    randcase
      1: n = 0;
      2: n = 1;
    endcase
  endtask
  task automatic t_loops(input int n);
    int q[$];
    for (int i = 0; i < n; i++) n++;
    foreach (q[i]) n++;
    while (n > 0) n--;
    do n++; while (n < 5);
    repeat (3) n++;
    forever begin n++; end
  endtask
  function automatic int f_bool(input int a, b);
    if (a > 0 && b > 0 || a == b) return 1;
    return a ? b : 0;
  endfunction
  task automatic t_nest(input int n);
    for (int i = 0; i < n; i++)
      for (int j = 0; j < n; j++)
        for (int k = 0; k < n; k++)
          if (i == j) n++;
  endtask
  function automatic logic decode(input logic [3:0] o, input logic x);
    if (o == 4'h0) return x;
    else if (o == 4'h1) return x;
    else if (o == 4'h2) return ~x;
    else if (o == 4'h3) return x;
    else if (o == 4'h4) return ~x;
    else if (o == 4'h5) return x;
    else if (o == 4'h6) return ~x;
    else if (o == 4'h7) return x;
    else if (o == 4'h8) return ~x;
    else if (o == 4'h9) return x;
    else if (o == 4'ha) return ~x;
    else if (o == 4'hb) return x;
    else if (o == 4'hc) return ~x;
    else if (o == 4'hd) return x;
    else if (o == 4'he) return ~x;
    return ~x;
  endfunction
  function automatic logic dec_c(input logic [3:0] o, input logic x);
    if (o == 4'h0) return x;
    else /* arm 1 */ if (o == 4'h1) return ~x;
    else /* arm 2 */ if (o == 4'h2) return x;
    else /* arm 3 */ if (o == 4'h3) return ~x;
    else /* arm 4 */ if (o == 4'h4) return x;
    else /* arm 5 */ if (o == 4'h5) return ~x;
    else /* arm 6 */ if (o == 4'h6) return x;
    else /* arm 7 */ if (o == 4'h7) return ~x;
    else /* arm 8 */ if (o == 4'h8) return x;
    else /* arm 9 */ if (o == 4'h9) return ~x;
    else /* arm 10 */ if (o == 4'ha) return x;
    else /* arm 11 */ if (o == 4'hb) return ~x;
    else /* arm 12 */ if (o == 4'hc) return x;
    else /* arm 13 */ if (o == 4'hd) return ~x;
    else /* arm 14 */ if (o == 4'he) return x;
    return ~x;
  endfunction
  function automatic logic dec_l(input logic [3:0] o, input logic x);
    if (o == 4'h0) return x;
    else
      // arm 1
      if (o == 4'h1) return x;
    else
      // arm 2
      if (o == 4'h2) return x;
    else
      // arm 3
      if (o == 4'h3) return x;
    else
      // arm 4
      if (o == 4'h4) return x;
    else
      // arm 5
      if (o == 4'h5) return x;
    else
      // arm 6
      if (o == 4'h6) return x;
    else
      // arm 7
      if (o == 4'h7) return x;
    else
      // arm 8
      if (o == 4'h8) return x;
    else
      // arm 9
      if (o == 4'h9) return x;
    else
      // arm 10
      if (o == 4'ha) return x;
    else
      // arm 11
      if (o == 4'hb) return x;
    else
      // arm 12
      if (o == 4'hc) return x;
    else
      // arm 13
      if (o == 4'hd) return x;
    else
      // arm 14
      if (o == 4'he) return x;
    return ~x;
  endfunction
  function automatic int f_comma(input int a);
    case (a)
      1, 2, 3: return 1;
      4: return 2;
      default: return 0;
    endcase
  endfunction
  function automatic int f_attr(input int a, b, c);
    if (a) return 1;
    else (* mark = 1 *) if (b) return 2;
    else (* mark = 2 *) if (c) return 3;
    return 0;
  endfunction
  function automatic int f_label(input int a, b);
    if (a) return 1;
    else lbl: if (b) return 2;
    return 0;
  endfunction
  function automatic int f_ifdef(input int a);
    case (a)
`ifdef FOO
      0: return 1;
`else
      2: return 4;
`endif
      1: return 3;
      default: return 2;
    endcase
  endfunction
endmodule
SV
cat >"$FIX/twin.cpp" <<'CPP'
int c_chain(int a) {
    if (a == 0) return 1;
    else if (a == 1) return 2;
    else if (a == 2) return 3;
    else return 4;
}
int c_bool(int a, int b) {
    if (a > 0 && b > 0 || a == b) return 1;
    return a ? b : 0;
}
void c_nest(int n) {
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++)
            for (int k = 0; k < n; k++)
                if (i == j) n++;
}
bool cdec_c(int o, bool x) {
    if (o == 0) return x;
    else /* arm 1 */ if (o == 1) return !x;
    else /* arm 2 */ if (o == 2) return x;
    else /* arm 3 */ if (o == 3) return !x;
    else /* arm 4 */ if (o == 4) return x;
    else /* arm 5 */ if (o == 5) return !x;
    else /* arm 6 */ if (o == 6) return x;
    else /* arm 7 */ if (o == 7) return !x;
    else /* arm 8 */ if (o == 8) return x;
    else /* arm 9 */ if (o == 9) return !x;
    else /* arm 10 */ if (o == 10) return x;
    else /* arm 11 */ if (o == 11) return !x;
    else /* arm 12 */ if (o == 12) return x;
    else /* arm 13 */ if (o == 13) return !x;
    else /* arm 14 */ if (o == 14) return x;
    return !x;
}
bool cdec_l(int o, bool x) {
    if (o == 0) return x;
    else
      // arm 1
      if (o == 1) return x;
    else
      // arm 2
      if (o == 2) return x;
    else
      // arm 3
      if (o == 3) return x;
    else
      // arm 4
      if (o == 4) return x;
    else
      // arm 5
      if (o == 5) return x;
    else
      // arm 6
      if (o == 6) return x;
    else
      // arm 7
      if (o == 7) return x;
    else
      // arm 8
      if (o == 8) return x;
    else
      // arm 9
      if (o == 9) return x;
    else
      // arm 10
      if (o == 10) return x;
    else
      // arm 11
      if (o == 11) return x;
    else
      // arm 12
      if (o == 12) return x;
    else
      // arm 13
      if (o == 13) return x;
    else
      // arm 14
      if (o == 14) return x;
    return !x;
}
int c_comma(int a) {
    switch (a) {
        case 1: case 2: case 3: return 1;
        case 4: return 2;
        default: return 0;
    }
}
CPP

"$BIN" "$FIX" --no-cache --metrics >"$TMP/metrics.xml" 2>"$TMP/metrics.err" || no "--metrics failed: $( head -c 300 "$TMP/metrics.err" )"
python3 - "$TMP/metrics.xml" <<'PY' || fail=1
import sys
from xml.etree import ElementTree as ET
bad = 0
def ok(m): print("  PASS  " + m)
def no(m):
    global bad
    bad = 1
    print("  FAIL  " + m)
got = {s.get("n"): (s.get("cx"), s.get("ccx"), s.get("nest"), s.get("t")) for s in ET.parse(sys.argv[1]).getroot().iter("s")}
#        name        cx    ccx   nest   (a C++ twin of a shape reads the same numbers, except a comma case list: see f_comma)
sv = {"f_line":   ("1",  "0",  "0"),
      "f_chain":  ("4",  "4",  "1"),    # if + 2 else-if + else: 3 decisions; cognitive 1 + 1 + 1 + 1
      "f_case":   ("4",  "1",  "1"),    # 3 arms + default (none); the container is one cognitive +1
      "f_casezx": ("4",  "2",  "1"),    # casez 2 arms, casex 1 arm + default
      "f_inside": ("3",  "1",  "1"),    # case inside: 2 arms + default
      "t_rand":   ("3",  "1",  "1"),    # randcase: 2 arms
      "t_loops":  ("7",  "6",  "1"),    # for foreach while do-while repeat forever
      "f_bool":   ("5",  "4",  "1"),    # if + && + || + ternary; two boolean runs
      "t_nest":   ("5",  "10", "4"),    # 1 + 2 + 3 + 4 cognitive
      "decode":   ("16", "15", "1"),    # 15 conditions; else-ifs flat whichever shape the parse took
      "dec_c":    ("16", "15", "1"),    # the same chain with `else /* arm */ if`: a comment keeps the link
      "dec_l":    ("16", "15", "1"),    # and with a `// arm` line between `else` and `if`
      "f_comma":  ("3",  "1",  "1"),    # RULE: a comma list `1, 2, 3:` is ONE arm (C's `case 1: case 2: case 3:` is three)
      "f_attr":   ("4",  "3",  "1"),    # `else (* mark *) if`: an attribute on the else arm keeps the link (f_chain's numbers less the else)
      "f_label":  ("3",  "4",  "2"),    # `else lbl: if`: a label is no attribute, so the if is a nested one (as C's labeled statement)
      "f_ifdef":  ("4",  "1",  "1")}    # 3 arms + default; the `ifdef / `else / `endif items between them are no arms
seen = [n for n in sv if n in got]
(ok if len(seen) == len(sv) else no)(f"(P) --metrics lists {len(seen)}/{len(sv)} SV functions and tasks")
for n, want in sv.items():
    have = got.get(n, (None, None, None, None))[:3]
    (ok if have == want else no)(f"(S) {n}: cx/ccx/nest {'/'.join(map(str, have))} (want {'/'.join(want)})")
cpp = {"c_chain": ("4", "4", "1"), "c_bool": ("5", "4", "1"), "c_nest": ("5", "10", "4"),
       "cdec_c": ("16", "15", "1"), "cdec_l": ("16", "15", "1"),   # dec_c / dec_l's twins: the SV chains must read these
       "c_comma": ("5", "1", "1")}                                 # one decision per label; f_comma's one-arm rule differs by design
for n, want in cpp.items():
    have = got.get(n, (None, None, None, None))[:3]
    (ok if have == want else no)(f"(C) C++ twin {n}: cx/ccx/nest {'/'.join(map(str, have))} (want {'/'.join(want)})")
twins = [("dec_c", "cdec_c"), ("dec_l", "cdec_l")]
wseen = 0
for a, b in twins:
    ha, hb = got.get(a, (None,) * 4)[:3], got.get(b, (None,) * 4)[:3]
    wseen += None not in ha and None not in hb
    (ok if None not in ha and ha == hb else no)(f"(W) {a} reads its C++ twin {b}: {'/'.join(map(str, ha))} vs {'/'.join(map(str, hb))}")
ca, cb = got.get("f_comma", (None,) * 4)[:3], got.get("c_comma", (None,) * 4)[:3]
wseen += None not in ca and None not in cb
(ok if ca[0] == "3" and cb[0] == "5" and ca[1:] == cb[1:] else no)(
    f"(W) RULE comma case list: SV f_comma cx {ca[0]} (one arm per item list) vs C++ c_comma cx {cb[0]} (one per label); ccx/nest equal {ca[1:]} {cb[1:]}")
(ok if wseen == 3 else no)(f"(W) premise: {wseen}/3 SV/C++ twin pairs read")
mod = got.get("cxm")
(ok if mod is not None and mod[0] == "0" else no)(f"(C) the module cxm is not measured: cx={mod[0] if mod else 'absent'}")
sys.exit(bad)
PY

[ "$fail" = 0 ] && { echo "svdecisioncheck: PASS"; exit 0; }
echo "svdecisioncheck: FAIL"; exit 1
