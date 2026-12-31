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
# Every arm counts what it saw and fails on zero. Red on a build before the fix: (A), (B), (C), (E).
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

run(){ local out="$1"; shift; "$BIN" "$FIX" --no-cache "$@" >"$TMP/$out.xml" 2>"$TMP/$out.err"; }
run defs --defs=build_phase,report_phase,run_phase,drive_all,helper,kick
for s in base_test::build_phase base_test::report_phase base_test::run_phase smoke_test::build_phase base_drv::run_phase \
         my_env::build_phase my_env::report_phase deep_test::build_phase stress_test::build_phase; do
    run "callers_$s" "--callers=$s"
done
for s in base_test::build_phase base_test::report_phase base_test::run_phase my_env::build_phase my_env::report_phase user::kick; do
    run "callees_$s" "--callees=$s"
done
run sdel --safe-delete=base_test::build_phase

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
             "base_drv::run_phase", "drv::run_phase", "base_drv::drive_all", "user::helper", "user::kick"}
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
sys.exit(bad)
PY

[ "$fail" = 0 ] && { echo "svsupercheck: PASS"; exit 0; }
echo "svsupercheck: FAIL"; exit 1
