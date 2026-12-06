#!/usr/bin/env bash
# actkeepcheck.sh — ACT-KEEP (src/forpages.h actCarried, firstPage, continuationPage; src/forbodyptr.h mergeListedRange): a class cap
# (lookup 7,000 B, exploratory 10,000 B: forpagebudgetswitch.h) never cuts the act line. When step 3 (rows cut from the end) would end
# page 1 before <act read=>, page 1 carries the act line after its last row, inside the cap, and the cut takes one more row instead; the
# rows cut are on page 2 (root next=), which does not serve the act line again. And the edit-file form (θ17, pointEditBodies) merges a
# body range into an act read= range of the same file that overlaps or abuts it, so one body is one range (one Read).
# ARMS (each counts what it saw and FAILS on zero)
#   (P)  PREMISE: questions on this repo whose page 1 the class cap cuts (ON page 1 differs from RIPWIRE_CLASS_BUDGET=0's, ON withholds
#        more) while the OFF page 1 carries <act read=>; the count is printed, and at least one of them is an EXPLORATORY page
#        (budget_bytes= under the 10,000 B cap; CodeRabbit #1009 #8: a stale 12000 in CAPS skipped every exploratory page silently)
#   (A)  ACT KEPT: every such ON page 1 carries <act read=>, every range of OFF's act line held by one of ON's, and its root's deferred=
#        does not name act
#   (B)  BUDGET: every such ON page 1 is no larger than its root's budget_bytes=, which is no larger than its class cap, and its root
#        carries next=
#   (2)  ONCE: page 2 of every such answer (by page 1's next=) carries no act line, and names no act in deferred=
#   (V)  OVERLAP: on edit-form pages (body_form="edit") and on every ON page above, no two act read= ranges of one file overlap or
#        abut; at least one edit-form page appended a range to its act line
#   (E)  EDIT-ACT-KEEP: an edit task on this repo whose page 1 the class cap moves from the edit-file form (uncapped,
#        RIPWIRE_EXPLORATORY_CAP=0: body_form="edit") to the pointer form keeps every act read= range the uncapped edit form gives (each
#        held by a capped range), and still fits its budget_bytes=; at least one such page had more than 3 uncapped ranges (the pointer
#        form's fixed 3 on the parent build)
#   (R)  every run exited 0
# RED FIRST: on the parent build (58289f5da) (A) fails on the cut-before-act lookups and (V) fails on the overlapping edit-form page;
# on int-071 r3 (7675d5f9c) (E) fails: the capped pointer page holds 3 ranges where the uncapped edit form holds 4-5.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # no inherited agent homes / GIT_DIR / memory knobs
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "actkeepcheck: python3 required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "actkeepcheck: BIN=$BIN"
unset RIPWIRE_CLASS_BUDGET RIPWIRE_EXPLORATORY_CAP RIPWIRE_PAGE_BUDGET RIPWIRE_NO_CORE_LEGEND RIPWIRE_BODY_POINTERS RIPWIRE_QSUBJECT
cd "$ROOT" || exit 2
python3 -I - "$BIN" "$WORK" <<'PY'
import os, re, shlex, subprocess, sys
BIN, WORK = sys.argv[1], sys.argv[2]
fails = 0
def say(ok, msg):
    global fails
    print(("  PASS  " if ok else "  FAIL  ") + msg)
    fails += 0 if ok else 1
LOOKUP_CAP, EXPLORATORY_CAP = "7000", "10000"   # forpagebudgetswitch.h kLookupCapBytes, kExploratoryCapBytes
CAPS = {LOOKUP_CAP, EXPLORATORY_CAP}
# questions whose class-capped page 1 cuts rows on this repo; on the parent build several of them ended page 1 before the act line
QS = [
    "who calls topLevelBlocks", "who calls readEnvNumber",                       # base: the cut ended page 1 before the act line
    "who calls budgetedPlan", "who calls firstPage", "who calls readStream", "who calls attrOf",
    "where PageAsk used in verbs_for.h is defined",
    "how does a --for call reach pageAnswer from main",                          # exploratory (10,000 B)
    "how are environment knobs read and validated",
]
# edit-task questions whose edit-file form appends body ranges to the act line (θ17)
EDITS = [
    "Allow max-age value to be specified separately in strict transport",      # nested Rack > Protection: body 3-35 vs row 4-34
    "fix the strict transport header to include preload",
]
# the edit-form fixture: one Ruby file whose top row (module Protection) sits one line inside the body the form points (module Rack)
FX = os.path.join(WORK, "fx")
os.makedirs(os.path.join(FX, "lib/rack/protection"))
open(os.path.join(FX, "lib/rack/protection/strict_transport.rb"), "w").write("""# frozen_string_literal: true

module Rack
  module Protection
    ##
    # Prevented attack::   Protocol downgrade attack
    # Supported browsers:: all
    #
    # Sets the Strict-Transport-Security header.
    #
    # Options:
    # max_age:: How long future requests to the domain should go over HTTPS
    # include_subdomains:: If all present and future subdomains will be HTTPS
    # preload:: Allow this domain to be included in browsers HSTS preload list
    class StrictTransport < Base
      default_options max_age: 31_536_000, include_subdomains: false, preload: false

      def strict_transport
        @strict_transport ||= begin
          strict_transport = "max-age=#{options[:max_age]}"
          strict_transport += '; includeSubDomains' if options[:include_subdomains]
          strict_transport += '; preload' if options[:preload]
          strict_transport.to_str
        end
      end

      def call(env)
        status, headers, body = @app.call(env)
        headers['strict-transport-security'] ||= strict_transport
        [status, headers, body]
      end
    end
  end
end
""")
open(os.path.join(FX, "lib/rack/protection/base.rb"), "w").write("""module Rack
  module Protection
    class Base
      def self.default_options(options)
        @default_options = options
      end

      def initialize(app, options = {})
        @app = app
        @options = options
      end

      def options
        @options
      end
    end
  end
end
""")
def run(argv, env_extra=None, tag="", where="."):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(env_extra or {})
    p = subprocess.run([BIN, where] + argv, capture_output=True, env=env)
    if p.returncode != 0:
        open(os.path.join(WORK, "rc_fail.txt"), "a").write(f"rc={p.returncode} {tag} {argv}\n")
    return p.stdout.decode("utf-8", "replace")
def root(t): m = re.search(r"<ctx\b[^>]*>", t); return m.group(0) if m else ""
def attr(tag, a):
    m = re.search(r"\s" + a + r'="([^"]*)"', tag); return m.group(1) if m else None
def unesc(s): return s.replace("&quot;", '"').replace("&apos;", "'").replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&")
def act(t):
    flat = re.sub(r"<!\[CDATA\[.*?\]\]>|<!--.*?-->", "", t, flags=re.S)
    m = re.search(r'<act read="([^"]*)"', flat); return m.group(1) if m else None
def spans(v):
    out = []
    for it in (v or "").split(","):
        p, _, le = it.rpartition(":")
        if p and re.fullmatch(r"\d+-\d+", le):
            l, e = le.split("-"); out.append((p, int(l), int(e)))
    return out
def overlaps(v):
    s = spans(v)
    return [(a, b) for i, a in enumerate(s) for b in s[i + 1:] if a[0] == b[0] and a[1] <= b[2] + 1 and b[1] <= a[2] + 1]
def held(off_v, on_v):
    on = spans(on_v)
    return all(any(p == q and l2 <= l and e2 >= e for q, l2, e2 in on) for p, l, e in spans(off_v))
seen = {"P": 0, "Px": 0, "A": 0, "B": 0, "2": 0, "V": 0, "Vapp": 0, "E": 0, "E3": 0}
# (E) edit tasks on this repo the exploratory cap moves from the edit form to the pointer form
EDIT_CAPPED = [
    "change pointEditBodies to keep the act ranges when the page is capped",
    "fix appendActRanges so it folds overlapping ranges",
    "fix markActLine to record the act line span",
]
for i, q in enumerate(QS):
    a = [f"--for={q}"]
    on, off = run(a, tag="on"), run(a, {"RIPWIRE_CLASS_BUDGET": "0"}, tag="off")
    ro, rf = root(on), root(off)
    cut = (on != off and attr(ro, "page") == "1" and attr(ro, "budget_bytes") in CAPS
           and int(attr(ro, "withheld_bytes") or 0) > int(attr(rf, "withheld_bytes") or 0))
    if not cut or act(off) is None:
        print(f"  ....  q{i} [{q[:60]}]: not a class-cut page with an OFF act line (cut={cut}, OFF act={act(off) is not None})")
        continue
    seen["P"] += 1
    seen["Px"] += attr(ro, "budget_bytes") == EXPLORATORY_CAP
    deferred = (attr(ro, "deferred") or "").split()
    say(act(on) is not None and held(act(off), act(on)) and "act" not in deferred,
        f"(A) q{i} [{q[:60]}]: page 1 carries the act line (OFF {act(off)[:70]!r}), deferred={' '.join(deferred)!r}")
    seen["A"] += 1
    bb = attr(ro, "budget_bytes")
    say(len(on.encode()) <= int(bb) and bb in CAPS and attr(ro, "next") is not None,
        f"(B) q{i}: page 1 {len(on.encode())} B <= budget_bytes=\"{bb}\", next= present")
    seen["B"] += 1
    p2 = run(shlex.split(unesc(attr(ro, "next") or "")), tag="page2") if attr(ro, "next") else ""
    say(p2 != "" and act(p2) is None and "act" not in (attr(root(p2), "deferred") or "").split(),
        f"(2) q{i}: page 2 ({len(p2.encode())} B) serves no act line again")
    seen["2"] += 1
    say(not overlaps(act(on)), f"(V) q{i}: no overlapping or abutting act ranges on page 1 {overlaps(act(on))[:1]}")
    seen["V"] += 1
for j, q in enumerate(EDITS):
    t = run([f"--for={q}", "--no-cache"], tag="edit", where=FX)
    if 'body_form="edit"' not in root(t):
        print(f"  ....  e{j} [{q[:60]}]: no edit-file form on this page")
        continue
    say(act(t) is not None and not overlaps(act(t)), f"(V) e{j} [{q[:60]}]: edit-form act line {act(t)!r} has no overlapping or abutting ranges")
    seen["V"] += 1
    seen["Vapp"] += 1
def bform(t): m = re.search(r'body_form="([^"]*)"', root(t)); return m.group(1) if m else None
for k, q in enumerate(EDIT_CAPPED):
    a = [f"--for={q}", "--no-cache"]
    cap, unc = run(a, tag="edit-capped"), run(a, {"RIPWIRE_EXPLORATORY_CAP": "0"}, tag="edit-uncapped")
    if bform(unc) != "edit" or bform(cap) != "pointer":
        print(f"  ....  x{k} [{q[:60]}]: not an edit page the cap points (capped {bform(cap)}, uncapped {bform(unc)})")
        continue
    seen["E"] += 1
    seen["E3"] += len(spans(act(unc))) > 3
    bb = attr(root(cap), "budget_bytes")
    say(held(act(unc), act(cap)) and bb is not None and len(cap.encode()) <= int(bb),
        f"(E) x{k} [{q[:60]}]: capped read= holds the uncapped edit form's {len(spans(act(unc)))} ranges ({len(spans(act(cap)))} capped), "
        f"page 1 {len(cap.encode())} B <= budget_bytes=\"{bb}\"")
print(f"  counts: class-cut pages with an OFF act line {seen['P']} of {len(QS)} ({seen['Px']} exploratory); act checks {seen['A']}; page-2 checks {seen['2']}; "
      f"overlap checks {seen['V']} (edit-form pages {seen['Vapp']})")
for name, k in (("(P) class-cut pages whose OFF page 1 carries the act line", "P"), ("(P) of them exploratory (budget_bytes=\"10000\")", "Px"), ("(A) act-kept checks", "A"), ("(B) budget checks", "B"),
                ("(2) page-2 checks", "2"), ("(V) overlap checks", "V"), ("(V) edit-form pages", "Vapp"),
                ("(E) edit pages the cap points", "E"), ("(E) of them with more than 3 uncapped ranges", "E3")):
    say(seen[k] > 0, f"{name}: {seen[k]} seen (an arm that saw nothing fails)")
rcf = os.path.join(WORK, "rc_fail.txt")
say(not os.path.exists(rcf), "(R) every run exited 0" + ("" if not os.path.exists(rcf) else ": " + open(rcf).read().strip().replace("\n", "; ")[:400]))
print("actkeepcheck: " + ("PASS" if fails == 0 else f"FAIL ({fails})"))
sys.exit(1 if fails else 0)
PY
