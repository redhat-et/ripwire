#!/usr/bin/env bash
# svsupercheck.sh — SystemVerilog `super.m()` binds along the enclosing class's `extends` chain only (the OPTIONAL grammar,
# -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON; audit 12-28 SV-1).
#
# The bug: tags.scm captured no `extends` and `super.` was no receiver, so `super.build_phase(phase)` bound BY NAME — to every
# sibling class's build_phase (a UVM test's call split over the other tests) and never only to the parent's; the parent's
# override read `--safe-delete` risk="none-found" (ibex: 40 super.build_phase sites). Now `extends` is a base capture and
# `super.m()` / `this.super.m()` is RecvKind::SuperObj: the resolver walks the caller class's bases (Narrower::rule1BaseWalk),
# nearest first, and a base outside the tree (uvm_test, uvm_env) is the @external veto — no in-tree target at all.
#
#   (P) premise   the binary names the grammar; every class method of the fixture is a definition (--defs counts them).
#   (A) parent    each in-tree parent's method is called by exactly its subclasses' super calls: through one level, two levels
#                 (deep_test -> smoke_test lacks report_phase -> base_test), `this.super.`, and a parent written `Base #(T)`.
#   (B) sibling   no super call binds a class off the caller's extends chain: my_env (unrelated) and deep_test (a subclass of the
#                 caller) gain no super caller.
#   (C) outside   a super call whose parent is out of tree binds nothing: base_test's and my_env's methods call nothing.
#   (D) controls  `obj.m()` and `this.m()` bind exactly as before (by name / the own method).
#   (E) verbs     --safe-delete=base_test::build_phase counts the callers --callers lists (two super calls, one by-name call).
#   (F) typedef   a base named through an in-tree typedef (`typedef tbase #(int) tbase_t; class tchild extends tbase_t`, and a
#                 typedef of that typedef) walks on to the class it names (ingest_relations.h svCaptureTypeAlias): tbase::tm is
#                 called by tchild's super call only, never the sibling tsib::tm, and --safe-delete=tbase::tm never reads
#                 none-found; a typedef of an out-of-tree class (uvm_object) still binds nothing.
#   (G) FLOOR     `extends pa::base` beside a class `base` in package pb: classes are keyed without their package, so the call
#                 splits over pa::base::km (the true parent) and pb::base::km. Pinned as the disclosed floor (README): the true
#                 parent is always listed, the namesake with it, prov="split". A fix that uses the qualifier updates this arm.
#   (H) extern    an out-of-body method (`function void echild::em(); super.em();`) walks echild's bases: ebase::em only.
#   (I) tparam    `class pchild #(type pt = pbase) extends pt` beside an unrelated class pt: the base is the type parameter, so the
#                 super call binds nothing (ingest_relations.h svBaseNamesTypeParameter), also spelled `parameter type` (pchild3);
#                 pchild2 #(type X) extends pbase still binds.
#   (J) namesake  qa::jc extends qA and qb::jc extends qB: one class name, two declared bases, so each super call lists both bases
#                 (LangFacts::singleBaseClass) — the first-declared shortcut dropped qb's true parent.
#   (K) local     a typedef 30 blocks deep in a function body stays local (svInsideSubroutine walks to the root; its 64-hop cap
#                 read it as file scope), while a file-scope typedef still walks on.
# Every arm counts what it saw and fails on zero. Red on a build before the fix: (A), (B), (C), (E); (F) also on the first cut
# of this branch (the typedef read as out of tree, tbase::tm none-found); (I), (J), (K) on bf44db9ab (#1225 before its CodeRabbit
# round).
#
# SVCHECK_EXPECT is test/svcheck.sh's switch: `on` makes a build without the grammar a FAILURE; unset, the gate prints one SKIP
# line there and exits 0 (svcheck.sh's OFF arm covers what a default build says about .sv).
#
# Usage:  SVCHECK_EXPECT=on bash test/svsupercheck.sh build-sv/ripwire
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "svsupercheck: no ripwire binary at $BIN — build first"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "svsupercheck: python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/tmp"; mkdir -p "$TMPDIR"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "svsupercheck: BIN=$BIN"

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

FIX="$TMP/fix"; mkdir -p "$FIX/tb"
cat >"$FIX/tb/env_pkg.sv" <<'SV'
package env_pkg;
  class base_test extends uvm_test;
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
    endfunction
    function void report_phase(uvm_phase phase);
      super.report_phase(phase);
    endfunction
    virtual task run_phase(uvm_phase phase);
      super.run_phase(phase);
    endtask
  endclass
  class smoke_test extends base_test;
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
    endfunction
  endclass
  class stress_test extends base_test;
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
    endfunction
    virtual task run_phase(uvm_phase phase);
      this.super.run_phase(phase);
    endtask
  endclass
  class deep_test extends smoke_test;
    function void report_phase(uvm_phase phase);
      super.report_phase(phase);
    endfunction
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
    endfunction
  endclass
  class my_env extends uvm_env;
    function void build_phase(uvm_phase phase);
      super.build_phase(phase);
    endfunction
    function void report_phase(uvm_phase phase);
      super.report_phase(phase);
    endfunction
  endclass
  class base_drv #(type T = int) extends uvm_driver #(T);
    virtual task run_phase(uvm_phase phase);
      drive_all();
    endtask
    task drive_all();
    endtask
  endclass
  class drv #(type T = int) extends base_drv #(T);
    virtual task run_phase(uvm_phase phase);
      super.run_phase(phase);
    endtask
  endclass
  class user;
    base_test t;
    function void kick(uvm_phase phase);
      t.build_phase(phase);
      this.helper();
    endfunction
    function void helper();
    endfunction
  endclass
endpackage
SV

cat >"$FIX/tb/alias.sv" <<'SV'
class tbase #(type T = int);
  virtual function void tm();
  endfunction
  virtual function void tn();
  endfunction
endclass
class tsib;
  virtual function void tm();
  endfunction
  virtual function void tn();
  endfunction
endclass
typedef tbase #(int) tbase_t;
typedef tbase_t tbase_t2;
typedef uvm_object ext_t;
class tchild extends tbase_t;
  virtual function void tm();
    super.tm();
  endfunction
endclass
class tchild2 extends tbase_t2;
  virtual function void tn();
    super.tn();
  endfunction
endclass
class ochild extends ext_t;
  virtual function void tm();
    super.tm();
  endfunction
endclass
SV
cat >"$FIX/tb/pkgs.sv" <<'SV'
package pa;
  class base;
    virtual function void km();
    endfunction
  endclass
endpackage
package pb;
  class base;
    virtual function void km();
    endfunction
  endclass
endpackage
package pc;
  class kchild extends pa::base;
    virtual function void km();
      super.km();
    endfunction
  endclass
endpackage
SV
cat >"$FIX/tb/extern.sv" <<'SV'
class ebase;
  virtual function void em();
  endfunction
endclass
class esib;
  virtual function void em();
  endfunction
endclass
class echild extends ebase;
  extern virtual function void em();
endclass
function void echild::em();
  super.em();
endfunction
SV
cat >"$FIX/tb/tparam.sv" <<'SV'
class pbase;
  virtual function void pm();
  endfunction
endclass
class pt;
  virtual function void pm();
  endfunction
endclass
class pchild #(type pt = pbase) extends pt;
  virtual function void pm();
    super.pm();
  endfunction
endclass
class pchild2 #(type X = int) extends pbase;
  virtual function void pm();
    super.pm();
  endfunction
endclass
class pq;
  virtual function void pm();
  endfunction
endclass
class pchild3 #(int W = 4, parameter type pq = pbase) extends pq;
  virtual function void pm();
    super.pm();
  endfunction
endclass
SV
cat >"$FIX/tb/namesake.sv" <<'SV'
package qa;
  class qA;
    virtual function void jm();
    endfunction
  endclass
  class jc extends qA;
    virtual function void jm();
      super.jm();
    endfunction
  endclass
endpackage
package qb;
  class qB;
    virtual function void jm();
    endfunction
  endclass
  class jc extends qB;
    virtual function void jm();
      super.jm();
    endfunction
  endclass
endpackage
SV
{
    echo "class lbase;"; echo "  virtual function void lm();"; echo "  endfunction"; echo "endclass"
    echo "function automatic void deep_local();"
    for (( i = 0; i < 30; i++ )); do echo "  begin"; done
    echo "  typedef lbase llocal_t;"
    for (( i = 0; i < 30; i++ )); do echo "  end"; done
    echo "endfunction"
    echo "typedef lbase lglob_t;"
    echo "class luser extends llocal_t;"; echo "  virtual function void lm();"; echo "    super.lm();"; echo "  endfunction"; echo "endclass"
    echo "class luser2 extends lglob_t;"; echo "  virtual function void lm();"; echo "    super.lm();"; echo "  endfunction"; echo "endclass"
} >"$FIX/tb/deeplocal.sv"

run(){ local out="$1"; shift; "$BIN" "$FIX" --no-cache "$@" >"$TMP/$out.xml" 2>"$TMP/$out.err"; }
run defs --defs=build_phase,report_phase,run_phase,drive_all,helper,kick,tm,tn,km,em,pm,jm,lm
for s in base_test::build_phase base_test::report_phase base_test::run_phase smoke_test::build_phase base_drv::run_phase \
         my_env::build_phase my_env::report_phase deep_test::build_phase stress_test::build_phase; do
    run "callers_$s" "--callers=$s"
done
for s in base_test::build_phase base_test::report_phase base_test::run_phase my_env::build_phase my_env::report_phase user::kick; do
    run "callees_$s" "--callees=$s"
done
run sdel --safe-delete=base_test::build_phase
for s in tbase::tm tbase::tn tsib::tm tsib::tn ebase::em esib::em; do
    run "callers_$s" "--callers=$s"
done
for s in ochild::tm kchild::km; do
    run "callees_$s" "--callees=$s"
done
run sdel_tbase --safe-delete=tbase::tm
for s in pbase::pm pt::pm pq::pm qA::jm qB::jm lbase::lm; do
    run "callers_$s" "--callers=$s"
done
run callees_pchild --callees=pchild::pm

python3 - "$TMP" <<'PY' || fail=1
import sys
from pathlib import Path
from xml.etree import ElementTree as ET
tmp = Path(sys.argv[1])
bad = 0
def ok(m): print("  PASS  " + m)
def no(m):
    global bad
    bad = 1
    print("  FAIL  " + m)
def rows(name, tag):
    root = ET.parse(tmp / (name + ".xml")).getroot()
    node = root if root.tag == tag else root.find(tag)
    if node is None:
        return None, set()
    return node, {s.get("n") for s in node.iter("s") if s.get("n")}

defs = {d.get("n") for d in ET.parse(tmp / "defs.xml").getroot().iter("d")}
want_defs = {"base_test::build_phase", "smoke_test::build_phase", "stress_test::build_phase", "deep_test::build_phase", "my_env::build_phase",
             "base_test::report_phase", "deep_test::report_phase", "my_env::report_phase", "base_test::run_phase", "stress_test::run_phase",
             "base_drv::run_phase", "drv::run_phase", "base_drv::drive_all", "user::helper", "user::kick",
             "tbase::tm", "tbase::tn", "tsib::tm", "tsib::tn", "tchild::tm", "tchild2::tn", "ochild::tm", "kchild::km", "ebase::em",
             "esib::em", "echild::em", "pbase::pm", "pt::pm", "pchild::pm", "pchild2::pm", "pq::pm", "pchild3::pm", "qA::jm", "qB::jm", "jc::jm", "lbase::lm",
             "luser::lm", "luser2::lm"}
(ok if want_defs <= defs else no)(f"(P) --defs sees {len(want_defs & defs)}/{len(want_defs)} class methods{'' if want_defs <= defs else ': missing ' + str(sorted(want_defs - defs))}")

# (A) each in-tree parent method: exactly its subclasses' super calls
parent = {
    "base_test::build_phase":  {"smoke_test::build_phase", "stress_test::build_phase"},   # one level
    "smoke_test::build_phase": {"deep_test::build_phase"},                                # the nearest base wins
    "base_test::report_phase": {"deep_test::report_phase"},                               # two levels: smoke_test has none
    "base_test::run_phase":    {"stress_test::run_phase"},                                # this.super.
    "base_drv::run_phase":     {"drv::run_phase"},                                        # extends base_drv #(T)
}
seen = 0
for callee, want in parent.items():
    _, got = rows("callers_" + callee, "callers")
    # user::kick's `t.build_phase()` is a by-name call (control D); it may sit beside the super callers
    got_super = got - {"user::kick"}
    seen += len(got_super & want)
    (ok if got_super == want else no)(f"(A) --callers={callee}: {sorted(got_super)} (want {sorted(want)})")
(ok if seen == sum(map(len, parent.values())) else no)(f"(A) premise: {seen} super->parent edges seen")

# (B) no sibling: the unrelated my_env and the caller's own subclass gain no super caller
supers = {"base_test::build_phase", "smoke_test::build_phase", "stress_test::build_phase", "deep_test::build_phase", "my_env::build_phase",
          "base_test::report_phase", "deep_test::report_phase", "my_env::report_phase", "stress_test::run_phase", "drv::run_phase"}
checked = 0
for callee in ("my_env::build_phase", "my_env::report_phase", "deep_test::build_phase", "stress_test::build_phase"):
    node, got = rows("callers_" + callee, "callers")
    checked += node is not None
    wrong = sorted(got & supers)
    (ok if node is not None and not wrong else no)(f"(B) --callers={callee}: no super caller off the extends chain{'' if not wrong else ': ' + str(wrong)}")
(ok if checked == 4 else no)(f"(B) premise: {checked}/4 callers answers read")

# (C) a parent out of tree: the method's super call binds nothing in-tree
for caller in ("base_test::build_phase", "base_test::report_phase", "base_test::run_phase", "my_env::build_phase", "my_env::report_phase"):
    node, got = rows("callees_" + caller, "callees")
    (ok if node is not None and not got else no)(f"(C) --callees={caller}: {sorted(got) if got else 'none'} (parent out of tree)")

# (D) controls: obj.m() still binds by name, this.m() its own method
_, got = rows("callees_user::kick", "callees")
(ok if "user::helper" in got and "base_test::build_phase" in got else no)(f"(D) --callees=user::kick keeps t.build_phase (by name) and this.helper: {sorted(got)}")

# (E) --safe-delete counts the callers --callers lists
sd = ET.parse(tmp / "sdel.xml").getroot()
node = sd if sd.tag == "safe-delete" else sd.find("safe-delete")
attrs = node.attrib if node is not None else {}
_, listed = rows("callers_base_test::build_phase", "callers")
(ok if attrs.get("callers") == "3" == str(len(listed)) and attrs.get("risk") != "none-found" else no)(
    f"(E) --safe-delete=base_test::build_phase callers={attrs.get('callers')} risk={attrs.get('risk')}, --callers lists {len(listed)} "
    "(want 3: two super calls and user::kick's by-name call, never none-found)")

# (F) a base named through an in-tree typedef (and a typedef of it) reaches the class the typedef names; an out-of-tree one does not
fseen = 0
for callee, want in (("tbase::tm", {"tchild::tm"}), ("tbase::tn", {"tchild2::tn"})):
    node, got = rows("callers_" + callee, "callers")
    fseen += len(got & want)
    (ok if node is not None and got == want else no)(f"(F) --callers={callee}: {sorted(got)} (want {sorted(want)}: the typedef'd base's super call)")
for callee in ("tsib::tm", "tsib::tn"):
    node, got = rows("callers_" + callee, "callers")
    (ok if node is not None and not got else no)(f"(F) --callers={callee}: {sorted(got) if got else 'none'} (a sibling, off every chain)")
node, got = rows("callees_ochild::tm", "callees")
(ok if node is not None and not got else no)(f"(F) --callees=ochild::tm: {sorted(got) if got else 'none'} (typedef of uvm_object: out of tree)")
sd = ET.parse(tmp / "sdel_tbase.xml").getroot()
node = sd if sd.tag == "safe-delete" else sd.find("safe-delete")
attrs = node.attrib if node is not None else {}
(ok if attrs.get("callers") == "1" and attrs.get("risk") not in (None, "none-found") else no)(
    f"(F) --safe-delete=tbase::tm callers={attrs.get('callers')} risk={attrs.get('risk')} (want 1, never none-found on a live parent)")
(ok if fseen == 2 else no)(f"(F) premise: {fseen}/2 typedef'd super->parent edges seen")

# (G) FLOOR, pinned: the package qualifier is not read, so pa::base's km and pb::base's km are both listed
root = ET.parse(tmp / "callees_kchild::km.xml").getroot()
node = root if root.tag == "callees" else root.find("callees")
hits = [(s.get("n"), s.get("p"), s.get("prov")) for s in node.iter("s")] if node is not None else []
lines = sorted(p for n, p, _ in hits if n == "base::km")
(ok if lines == ["tb/pkgs.sv:3", "tb/pkgs.sv:9"] and all(pv == "split" for _, _, pv in hits) else no)(
    f"(G) FLOOR --callees=kchild::km: {hits} (want pa's km pkgs.sv:3, the true parent, beside pb's namesake pkgs.sv:9, prov=split)")

# (H) an out-of-body method walks its class's bases
node, got = rows("callers_ebase::em", "callers")
(ok if node is not None and got == {"echild::em"} else no)(f"(H) --callers=ebase::em: {sorted(got)} (want ['echild::em']: out-of-body super call)")
node, got = rows("callers_esib::em", "callers")
(ok if node is not None and not got else no)(f"(H) --callers=esib::em: {sorted(got) if got else 'none'} (a sibling)")

# (I) a base written as the class's own type parameter names no class: pchild's super call binds neither the unrelated class pt
#     nor the default pbase; a parameterized class with a real base (pchild2) still binds it
node, got = rows("callers_pt::pm", "callers")
(ok if node is not None and not got else no)(f"(I) --callers=pt::pm: {sorted(got) if got else 'none'} (want none: `extends pt` names the type parameter pt)")
node, got = rows("callers_pq::pm", "callers")
(ok if node is not None and not got else no)(f"(I) --callers=pq::pm: {sorted(got) if got else 'none'} (want none: `#(parameter type pq = pbase) extends pq`)")
node, got = rows("callees_pchild", "callees")
(ok if node is not None and not got else no)(f"(I) --callees=pchild::pm: {sorted(got) if got else 'none'} (want none: a dependent base)")
node, got = rows("callers_pbase::pm", "callers")
(ok if node is not None and got == {"pchild2::pm"} else no)(f"(I) --callers=pbase::pm: {sorted(got)} (want ['pchild2::pm']: a parameterized class's real base)")

# (J) namesake derived classes (qa::jc extends qA, qb::jc extends qB): classes are keyed without their package, so each jc's super
#     call lists both bases (a split) — never only the first declared, which dropped qB::jm's true caller
jseen = 0
for callee in ("qA::jm", "qB::jm"):
    root = ET.parse(tmp / ("callers_" + callee + ".xml")).getroot()
    node = root if root.tag == "callers" else root.find("callers")
    ps = sorted(s.get("p") for s in node.iter("s") if s.get("n") == "jc::jm") if node is not None else []
    jseen += len(ps)
    (ok if ps == ["tb/namesake.sv:18", "tb/namesake.sv:7"] else no)(f"(J) --callers={callee}: jc::jm at {ps} (want both namesakes, namesake.sv:7 and :18)")
(ok if jseen == 4 else no)(f"(J) premise: {jseen}/4 namesake super->base rows seen")

# (K) a typedef inside a function body is local at any depth (30 nested blocks: past the old 64-hop walk): luser's base llocal_t
#     names nothing in the global graph; the file-scope typedef lglob_t still walks on to lbase
node, got = rows("callers_lbase::lm", "callers")
(ok if node is not None and got == {"luser2::lm"} else no)(f"(K) --callers=lbase::lm: {sorted(got)} (want ['luser2::lm']: the deep local typedef stays local)")
sys.exit(bad)
PY

[ "$fail" = 0 ] && { echo "svsupercheck: PASS"; exit 0; }
echo "svsupercheck: FAIL"; exit 1
