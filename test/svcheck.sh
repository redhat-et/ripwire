#!/usr/bin/env bash
# svcheck.sh — SystemVerilog/Verilog STEP 1 gate (the OPTIONAL grammar, -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON).
#
# Two arms, chosen by SVCHECK_EXPECT (default: auto, read off the binary's --version):
#   on   the binary must carry the grammar (--version grammars+=systemverilog, --doctor optional=), and
#        test/svfix/ (.sv/.svh/.v/.vh) must index: definitions with scopes and spans, tf / method calls and
#        module instantiations as edges, parse health in --skipped, determinism, warm == cold, xmllint.
#        Red on a default build: it has no such grammar.
#   off  a default build: no grammars+= token, no optional= on --doctor, and the same fixture is
#        UNINDEXED with the existing disclosure — the map's unindexed="sv:..,v:..,vh:..,svh:.." and
#        --skipped why="unsupported-ext" rows, no symbol from any of those files.
# auto runs `on` when the binary names the grammar and `off` otherwise. The CI leg that builds the option
# ON calls SVCHECK_EXPECT=on, so a broken ON build can never fall back to the OFF arm there.
#
# Disclosed STEP 1 floors (pinned below so they never become silent): `import pkg::*;` and `include are
# not file edges (DepDialect::None: --deps says no_file_edges="sv"); a caller set in this language is
# never exact (--callers set="floor" why=lang); class constructors (`new`), extern prototypes, `implements`
# lists, DPI, macros, parameters, nets and system tasks are not symbols or edges (`extends` is a base: svsupercheck.sh).
#
# Usage:
#   bash test/svcheck.sh [BIN]
#   SVCHECK_EXPECT=on bash test/svcheck.sh build-sv/ripwire
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX_SRC="$ROOT/test/svfix"
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "svcheck: missing ripwire binary: $BIN"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "svcheck: python3 required"; exit 2; }
[ -d "$FIX_SRC" ] || { echo "svcheck: missing fixture directory: $FIX_SRC"; exit 2; }

TMP="$( mktemp -d )"
trap 'rm -rf "$TMP"' EXIT
FIX="$TMP/fix"
cp -R "$FIX_SRC" "$FIX"

VERSION="$( "$BIN" --version 2>&1 )"
EXPECT="${SVCHECK_EXPECT:-auto}"
if [ "$EXPECT" = auto ]; then
    case "$VERSION" in *"grammars+=systemverilog"*) EXPECT=on ;; *) EXPECT=off ;; esac
fi
echo "svcheck: BIN=$BIN  arm=$EXPECT  FIX=$FIX_SRC"

"$BIN" --doctor >"$TMP/doctor.xml" 2>/dev/null
grammars_row="$( grep -o '<c n="grammars"[^>]*>' "$TMP/doctor.xml" | head -1 )"

"$BIN" "$FIX" --no-cache >"$TMP/map.xml" 2>"$TMP/map.err"
map_rc=$?
if [ "$map_rc" -eq 0 ]; then ok "map exits 0"; else no "map exited $map_rc: $( cat "$TMP/map.err" )"; fi
if [ -s "$TMP/map.err" ]; then no "map: unexpected stderr: $( cat "$TMP/map.err" )"; else ok "map: clean stderr"; fi
"$BIN" "$FIX" --no-cache --skipped >"$TMP/skipped.xml" 2>"$TMP/skipped.err" || no "--skipped failed: $( cat "$TMP/skipped.err" )"

# ── OFF: a default build is unchanged and discloses the files it does not read ───────────────────────────
if [ "$EXPECT" = off ]; then
    case "$VERSION" in *"grammars+="*) no "--version names an optional grammar on a default build: $VERSION" ;; *) ok "--version names no optional grammar" ;; esac
    case "$grammars_row" in
        *optional=*) no "--doctor grammars row carries optional= on a default build: $grammars_row" ;;
        *'ok="1"'*)  ok "--doctor grammars row: all loaded, no optional=" ;;
        *)           no "--doctor grammars row missing or not ok: $grammars_row" ;;
    esac
    if python3 - "$TMP" <<'PY'
import sys
from pathlib import Path
from xml.etree import ElementTree as ET
tmp = Path(sys.argv[1])
head = (tmp / "map.xml").read_text()
want = {"sv": 5, "v": 1, "vh": 1, "svh": 1}
attr = head.split('unindexed="', 1)[1].split('"', 1)[0] if 'unindexed="' in head else ""
got = dict(kv.split(":") for kv in attr.split(",") if kv)
for ext, n in want.items():
    assert got.get(ext) == str(n), f"unindexed= lacks {ext}:{n}: {attr!r}"
root = ET.parse(tmp / "map.xml").getroot()
paths = [f.get("p") for f in root.iter("f")]
assert not paths, f"an SV file was indexed by a default build: {paths}"
sk = ET.parse(tmp / "skipped.xml").getroot().find("skipped")
rows = {f.get("p"): (f.get("why"), f.get("ext")) for f in sk.iter("f")}
for p in ("pkg.sv", "top.sv", "bus_if.sv", "prog.sv", "degraded.sv", "legacy.v", "defs.vh", "sub.svh"):
    assert p in rows and rows[p][0] == "unsupported-ext", (p, rows.get(p))
assert sk.get("unsupported_ext") == "8", sk.attrib
assert all(l.get("n") != "sv" for l in sk.iter("lang")), "a default build reports an sv language census"
print("  PASS  OFF: .sv/.svh/.v/.vh unindexed and disclosed (map unindexed=, --skipped unsupported-ext x8), no SV symbol")
PY
    then :; else fail=1; fi
    [ "$fail" = 0 ] && printf 'ALL PASS\n' || printf 'FAILURES ABOVE\n'
    exit "$fail"
fi

# ── ON: the grammar is compiled in, and test/svfix indexes ───────────────────────────────────────────────
case "$VERSION" in *"grammars+=systemverilog"*) ok "--version names grammars+=systemverilog" ;; *) no "--version lacks grammars+=systemverilog (a default build?): $VERSION" ;; esac
case "$grammars_row" in
    *'ok="1"'*'optional="systemverilog"'*) ok "--doctor grammars row: all loaded, optional=\"systemverilog\" (its tags.scm compiles)" ;;
    *) no "--doctor grammars row: $grammars_row" ;;
esac

"$BIN" "$FIX" --no-cache --defs=leaf,top,legacy_top,ext_m,Base,my_pkg,parity,reset_q,after_broken \
    >"$TMP/defs.xml" 2>"$TMP/defs.err" || no "--defs failed: $( cat "$TMP/defs.err" )"
for sym in add1 leaf twice parity poke; do
    "$BIN" "$FIX" --no-cache "--callers=$sym" >"$TMP/callers_$sym.xml" 2>"$TMP/callers_$sym.err" || no "--callers=$sym failed: $( cat "$TMP/callers_$sym.err" )"
done
"$BIN" "$FIX" --no-cache --callees=top >"$TMP/callees_top.xml" 2>"$TMP/callees_top.err" || no "--callees=top failed"
"$BIN" "$FIX" --no-cache --deps >"$TMP/deps.xml" 2>"$TMP/deps.err" || no "--deps failed: $( cat "$TMP/deps.err" )"
"$BIN" "$FIX" --no-cache --for="which module instantiates leaf" >"$TMP/for.xml" 2>"$TMP/for.err" || no "--for failed"

if python3 - "$TMP" "$FIX" <<'PY'
import sys
from pathlib import Path
from xml.etree import ElementTree as ET
tmp, fix = map(Path, sys.argv[1:])
def xml(name):
    return ET.parse(tmp / (name + ".xml")).getroot()
def line_of(path, text):
    lines = (fix / path).read_text().splitlines()
    return next(i for i, l in enumerate(lines, 1) if l.strip().startswith(text))

# (1) registration: every extension, every construct, with its scope and kind
syms = {(f.get("p"), s.get("n"), s.get("sc", ""), s.get("t")) for f in xml("map").iter("f") for s in f.iter("s")}
want = {
    ("pkg.sv", "my_pkg", "", "other"), ("pkg.sv", "add1", "my_pkg", "fn"), ("pkg.sv", "Runner", "my_pkg", "iface"),
    ("pkg.sv", "Base", "my_pkg", "cls"), ("pkg.sv", "run", "Base", "fn"), ("pkg.sv", "ext_m", "Base", "fn"),
    ("top.sv", "leaf", "", "cls"), ("top.sv", "poke", "leaf", "fn"), ("top.sv", "top", "", "cls"),
    ("bus_if.sv", "bus_if", "", "cls"), ("bus_if.sv", "is_idle", "bus_if", "fn"), ("prog.sv", "prog", "", "cls"),
    ("legacy.v", "legacy_top", "", "cls"), ("legacy.v", "parity", "legacy_top", "fn"), ("legacy.v", "reset_q", "legacy_top", "fn"),
    ("defs.vh", "twice", "", "fn"), ("sub.svh", "Sub", "", "cls"), ("sub.svh", "scaled", "Sub", "fn"),
    ("degraded.sv", "after_broken", "", "cls"),
}
missing = want - syms
assert not missing, f"missing symbols: {sorted(missing)}"
names = {n for _, n, _, _ in syms}
for decoy in ("new", "SV_WIDTH", "$display", "$finish", "nib_t", "W", "req", "m", "u_leaf", "u2", "obj"):
    assert decoy not in names, f"{decoy} must not be a symbol (constructor, macro, system task, typedef, parameter, net, modport, instance)"
print(f"  PASS  {len(want)} definitions over .sv/.svh/.v/.vh with scopes (my_pkg::add1, Base::run, out-of-body Base::ext_m, leaf::poke); 11 decoys absent")

# (2) spans: the whole construct, and a body (not decl_only)
defs = {d.get("n").split("::")[-1]: d for d in xml("defs").iter("d")}
for name, path, start, end in (("leaf", "top.sv", "module leaf", "endmodule"), ("top", "top.sv", "module top", "endmodule"),
                               ("legacy_top", "legacy.v", "module legacy_top", "endmodule"), ("ext_m", "pkg.sv", "function void Base::ext_m", "endfunction"),
                               ("Base", "pkg.sv", "class Base", "endclass"), ("my_pkg", "pkg.sv", "package my_pkg", "endpackage"),
                               ("parity", "legacy.v", "function parity", "endfunction"), ("reset_q", "legacy.v", "task reset_q", "endtask"),
                               ("after_broken", "degraded.sv", "module after_broken", "endmodule")):
    d = defs[name]
    s = line_of(path, start)
    lines = (fix / path).read_text().splitlines()
    e = next(i for i, l in enumerate(lines, 1) if i > s and l.strip().startswith(end))
    assert d.get("p") == f"{path}:{s}" and d.get("e") == str(e), (name, d.attrib, s, e)
    assert d.get("lang") == "sv", d.attrib
    assert d.get("decl_only") is None, f"{name} read as bodyless: {d.attrib}"
assert defs["ext_m"].get("n") == "Base::ext_m", defs["ext_m"].attrib
print("  PASS  spans run header..end keyword, lang=sv, bodies present (9 constructs incl. non-ANSI and post-error)")

# (3) edges: instantiation, tf call, package-scoped call, method call, header function
def callers(sym):
    root = xml("callers_" + sym)
    root = root if root.tag == "callers" else root.find("callers")
    return root, {s.get("n") for s in root.iter("s")}
r, c = callers("leaf");   assert c == {"top", "legacy_top"}, ("leaf", c)
r, c = callers("add1");   assert c == {"leaf", "Base::run", "Base::ext_m"}, ("add1", c)
assert r.get("set") == "floor" and "lang" in (r.get("why") or ""), f"SV caller set must be a floor why=lang: {r.attrib}"
r, c = callers("twice");  assert c == {"Sub::scaled"}, ("twice", c)
r, c = callers("parity"); assert c == {"legacy_top"}, ("parity", c)
r, c = callers("poke");   assert c == {"top"}, ("poke", c)   # u_leaf.poke(): a hierarchical call binds by its last name
callees = {x.get("n") for x in xml("callees_top").iter("s")}
assert {"leaf", "bus_if", "Base::run", "Base::ext_m", "leaf::poke"} <= callees, callees
print("  PASS  edges: instantiation (leaf <- top, legacy_top), tf/pkg::/method calls, .vh function; callers set=floor why=lang")

# (4) floors: no file edges; parse health
deps = (tmp / "deps.xml").read_text()
assert 'no_file_edges="sv"' in deps, "--deps must disclose no_file_edges=\"sv\" (import/include not read)"
sk = xml("skipped").find("skipped")
health = {h.get("p"): h.get("why") for h in sk.iter("h")}
assert health.get("degraded.sv") == "degraded-parse", health
assert sk.get("unsupported_ext") == "0", sk.attrib
lang = {l.get("n"): l.attrib for l in sk.iter("lang")}
assert lang.get("sv", {}).get("files") == "8", lang
print("  PASS  floors: --deps no_file_edges=\"sv\"; --skipped degraded.sv degraded-parse, 0 unsupported, lang sv files=8")

forx = (tmp / "for.xml").read_text()
assert "leaf" in forx and "top.sv" in forx, "--for names leaf's file"
print("  PASS  --for answers over SV symbols")
PY
then :; else fail=1; fi

# (5) CodeRabbit #1075, each arm red on the build before its fix (temp fixtures, so test/svfix's counts stay put):
#   (5a) a bodied SV `function int step` must not evict a same-named C prototype: the C call keeps its only target
#        (graph.h collapseFamilyOf gives SystemVerilog its own family);
#   (5b) `bind target monitor mon();` instantiates monitor inside `target`, so the module holding the directive gains no
#        edge to `monitor` (ingest_names.h instantiationIsBindDirective) — while an ordinary instantiation still does;
#   (5c) a nested out-of-body method `function void Outer::Inner::m()` is Inner's, like the in-class one (the LAST class
#        segment, ingest_names.h svOutOfBodyClassName), and `pkg::Cls::n` stays Cls's.
CR="$TMP/cr"; mkdir -p "$CR/c" "$CR/rtl"
printf 'int step( int x );\n' >"$CR/c/api.h"
printf '#include "api.h"\nint drive( int y ) { return step( y ) + 1; }\n' >"$CR/c/main.c"
printf 'module m_step;\n  function int step( int x );\n    return x + 1;\n  endfunction\nendmodule\n' >"$CR/rtl/step.sv"
printf 'module monitor; endmodule\nmodule target; endmodule\nmodule binder;\n  bind target monitor mon();\nendmodule\nmodule plain;\n  monitor u_mon();\nendmodule\n' >"$CR/rtl/bind.sv"
printf 'package pkg;\n  class Cls;\n    extern function void n();\n  endclass\nendpackage\nclass Outer;\n  class Inner;\n    extern function void m();\n  endclass\nendclass\nfunction void Outer::Inner::m();\nendfunction\nfunction void pkg::Cls::n();\nendfunction\n' >"$CR/rtl/nested.sv"
"$BIN" "$CR" --no-cache --callees=drive >"$TMP/cr_callees.xml" 2>/dev/null
"$BIN" "$CR" --no-cache --callers=monitor >"$TMP/cr_callers.xml" 2>/dev/null
"$BIN" "$CR" --no-cache >"$TMP/cr_map.xml" 2>/dev/null
python3 - "$TMP" <<'PY' || fail=1
import sys, xml.etree.ElementTree as ET
t = sys.argv[1]
def ok(m): print("  PASS  " + m)
def no(m): print("  FAIL  " + m); global bad; bad = 1
bad = 0
callees = ET.parse(f"{t}/cr_callees.xml").getroot()
names = {s.get("n") for s in callees.iter("s")}
(ok if "step" in names else no)(f"(5a) the C call drive -> step keeps its C prototype target beside a same-named SV function (callees: {sorted(n for n in names if n)})")
callers = ET.parse(f"{t}/cr_callers.xml").getroot()
cs = {s.get("n") for s in callers.iter("s") if s.get("n")}
(ok if "plain" in cs and "binder" not in cs else no)(f"(5b) --callers=monitor names the ordinary instantiation (plain) and not the bind directive's module (binder): {sorted(cs)}")
mp = ET.parse(f"{t}/cr_map.xml").getroot()
sc = {(s.get("n"), s.get("sc") or "") for s in mp.iter("s") if s.get("n") in ("m", "n")}
(ok if ("m", "Inner") in sc and ("n", "Cls") in sc else no)(f"(5c) out-of-body methods take the LAST class segment: Outer::Inner::m -> Inner, pkg::Cls::n -> Cls: {sorted(sc)}")
sys.exit(bad)
PY

# (6) CodeRabbit 4990586374: --metrics params= counts a function's / task's ports (ingest_metrics.h svTfPortCount), red at
#     params="0" for every SV def before the fix. ANSI `(input int a, b, output int c)` is 3; a task's 2; an empty `()` and a
#     header with no list are 0; Verilog-2005 body ports `input [7:0] p, q; input r;` are 3 and `integer tmp;` is not a port.
PM="$TMP/params"; mkdir -p "$PM"
printf 'module mm;\n  function automatic int f3(input int a, b, output int c);\n    return a;\n  endfunction\n  task t2(input logic [3:0] x, ref int y);\n  endtask\n  function int f0();\n    return 0;\n  endfunction\n  function int f00;\n    return 0;\n  endfunction\n  function legacy2;\n    input [7:0] p, q;\n    input r;\n    integer tmp;\n    legacy2 = p[0];\n  endfunction\nendmodule\n' >"$PM/ports.sv"
"$BIN" "$PM" --no-cache --metrics >"$TMP/params.xml" 2>/dev/null
python3 - "$TMP/params.xml" <<'PY2' || fail=1
import sys, xml.etree.ElementTree as ET
want = {"f3": "3", "t2": "2", "f0": "0", "f00": "0", "legacy2": "3"}
got = {s.get("n"): s.get("params") for s in ET.parse(sys.argv[1]).iter("s") if s.get("n") in want}
if len(got) == len(want) and got == want:
    print(f"  PASS  (6) --metrics params= counts SV ports on {len(got)} defs: {got}")
    sys.exit(0)
print(f"  FAIL  (6) --metrics params= on SV defs: got {got}, want {want} ({len(got)} of {len(want)} seen)")
sys.exit(1)
PY2

"$BIN" "$FIX" --no-cache >"$TMP/again.xml" 2>/dev/null
"$BIN" "$FIX" --cache="$TMP/cache" >"$TMP/cold.xml" 2>/dev/null
"$BIN" "$FIX" --cache="$TMP/cache" >"$TMP/warm.xml" 2>/dev/null
if [ -s "$TMP/map.xml" ] && cmp -s "$TMP/map.xml" "$TMP/again.xml" && cmp -s "$TMP/map.xml" "$TMP/cold.xml" && cmp -s "$TMP/cold.xml" "$TMP/warm.xml"; then
    ok "determinism and warm == cold cache agreement"
else
    no "determinism or cold/warm cache mismatch"
fi
if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout "$TMP/map.xml" "$TMP/defs.xml" "$TMP/deps.xml" "$TMP/skipped.xml" "$TMP/callers_add1.xml"; then
        ok "xmllint --noout clean on map, defs, deps, skipped, callers"
    else
        no "xmllint --noout failed"
    fi
else
    no "xmllint not found"
fi

[ "$fail" = 0 ] && printf 'ALL PASS\n' || printf 'FAILURES ABOVE\n'
exit "$fail"
