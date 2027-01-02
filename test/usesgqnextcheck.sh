#!/usr/bin/env bash
# usesgqnextcheck.sh — USES-GQ-NEXT (verbs_navigate.h runUses / runGraphQuery, crawlscopeflags.h): a CUT --uses or --graph-query page
# carries a pasteable root next= that serves the next page of the SAME listing, as --callers/--impact/--grep already do (R1). Additive:
# an uncut page and the last page carry none. Every arm is NEW: red on a binary without it (15/15 and 14/14 cut dev pages had none).
# ARMS (each counts what it saw and FAILS on zero)
#   (R1)  a cut --uses page (100 of 210 sites), a cut member --uses=Owner.field page (100 of 210 field sites, fielduses.h) and a cut
#         --graph-query page (200 of 210 rows; --top-k=20; --limit=7; a 'single-quoted' literal) carry next=; following next= from page
#         1 visits every row exactly once, in order, and the last page carries no next=; every next= is --offset= the page's next_offset=.
#         next= is followed as the RAW attribute text (shlex on the bytes printed, never entity-decoded): a --graph-query next= spells
#         its literals 'X' (query.h singleQuotedLiterals), so it holds no &quot; and pastes as printed.
#   (K)   a spelled --limit, a non-default --top-k, --format=columnar (uses) and a crawl-scope flag (--exclude=) ride next=.
#   (O)   an uncut page carries no next= and, with RIPWIRE_BASE_BIN (the pre-change binary), is byte-identical to it.
#   (M)   the MCP `uses` tool (live) names the same next= as the CLI on a cut page (name-matched and member arm), none on an uncut one
#         (mcpclidiffcheck LENS 1 parity).
#   (J)   --json: both verbs refuse it (rc=1, empty stdout, a stderr line naming --json), so no next= can reach a JSON answer; with
#         RIPWIRE_BASE_BIN the rc and stderr equal the base binary's.
#   (L)   --legend=full carries the next-page clause exactly when next= rides; every page is well formed (xmllint).
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" usesgqnextcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "usesgqnextcheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "usesgqnextcheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "usesgqnextcheck: BIN=$BIN${RIPWIRE_BASE_BIN:+ BASE=$RIPWIRE_BASE_BIN}"
fail=0
python3 -I - "$BIN" "$WORK" "${RIPWIRE_BASE_BIN:-}" <<'PY' || fail=1
import os, re, shlex, subprocess, sys
BIN, WORK, BASE = sys.argv[1], sys.argv[2], sys.argv[3]
bad = [0]; seen = {"mcp": 0, "chains": 0, "legend": 0, "legend_off": 0, "pages": 0, "uncut": 0, "base": 0, "keep": 0, "raw": 0, "member": 0, "json": 0}
def ok(m): print("  PASS  " + m)
def no(m): print("  FAIL  " + m); bad[0] = 1
R = os.path.join(WORK, "repo")
os.makedirs(os.path.join(R, "skip"), exist_ok=True)
open(os.path.join(R, "core.py"), "w").write("def target(x):\n    return x\n\ndef lone(x):\n    return x\n")
for f in range(21):
    open(os.path.join(R, "m%02d.py" % f), "w").write("from core import target\n" + "".join("def c%02d_%d():\n    return target(%d)\n" % (f, j, j) for j in range(10)))
open(os.path.join(R, "use_lone.py"), "w").write("from core import lone\ndef one():\n    return lone(1)\n")
open(os.path.join(R, "skip", "s.py"), "w").write("from core import target\ndef s0():\n    return target(0)\n")
# the member arm (fielduses.h): one C++ struct field read at 210 sites (a .c file pins no field site)
open(os.path.join(R, "pt.h"), "w").write("struct Pt\n{\n    int xv;\n};\n")
for f in range(21):
    open(os.path.join(R, "p%02d.cpp" % f), "w").write('#include "pt.h"\n' + "".join("int r%02d_%d(struct Pt* p)\n{\n    return p->xv + %d;\n}\n" % (f, j, j) for j in range(10)))
def run_rc(argv, binary=None):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    p = subprocess.run([binary or BIN, R, "--no-cache"] + list(argv), cwd=R, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    return p.returncode, p.stdout.decode("utf8", "replace"), p.stderr.decode("utf8", "replace")
def run(argv, binary=None):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    p = subprocess.run([binary or BIN, R, "--no-cache"] + list(argv), cwd=R, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    return p.stdout.decode("utf8", "replace")
def unesc(s): return s.replace("&quot;", '"').replace("&apos;", "'").replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&")
def root(doc, tag):
    i = doc.find("<" + tag + " "); return doc[i:doc.find(">", i) + 1] if i >= 0 else ""
def attr(t, n):
    m = re.search(r'\s' + n + r'="([^"]*)"', t or ""); return unesc(m.group(1)) if m else None
def raw_attr(t, n):   # the attribute's bytes as printed: what an agent pastes out of a raw document
    m = re.search(r'\s' + n + r'="([^"]*)"', t or ""); return m.group(1) if m else None
def rows(doc, tag): return re.findall(r'<u [^>]*/>' if tag == "uses" else r'<s t="[^"]*" n="[^"]*" p="[^"]*"/>', doc[doc.find("<" + tag + " "):])
def wf(doc): return subprocess.run(["xmllint", "--noout", "-"], input=doc.encode(), capture_output=True).returncode == 0
def chain(tag, argv, label, must=()):
    whole = rows(run(argv + ["--limit=5000"]), tag)
    cur = list(argv); doc, got, pages, nexts = run(cur), [], 0, []
    while True:
        pages += 1
        if not wf(doc): no("(L) %s page %d not well formed" % (label, pages))
        r = root(doc, tag); got += rows(doc, tag); nx = raw_attr(r, "next")
        cut = attr(r, "has_more") == "1"
        if cut != (nx is not None): no("(R1) %s page %d: has_more=%s but next=%s" % (label, pages, attr(r, "has_more"), nx)); return
        if nx is None: break
        nexts.append(nx)
        if not nx.endswith("--offset=" + attr(r, "next_offset")): no("(R1) %s: next= %r is not --offset=next_offset (%s)" % (label, nx, attr(r, "next_offset")))
        full = run(cur + ["--legend=full"])   # THIS cut page in the full posture: the clause rides beside its next=
        if "the next page of this capped answer" not in full[:full.find("<" + tag + " ")]: no("(L) %s page %d: --legend=full lacks the next-page clause beside next=" % (label, pages))
        else: seen["legend"] += 1
        if "&" in nx: no("(R1) %s page %d: next= holds an entity, a raw paste fails: %r" % (label, pages, nx))
        else: seen["raw"] += 1
        cur = shlex.split(nx); doc = run(cur); seen["pages"] += 1
        if pages > 60: no("(R1) %s: next= chain does not end" % label); return
    if pages >= 2 and got == whole and whole:
        seen["chains"] += 1; ok("(R1) %s: %d pages by next=, %d rows each once in order, last page no next= (first next=%r)" % (label, pages, len(got), nexts[0]))
    else: no("(R1) %s: chain of %d pages gave %d rows, whole listing %d" % (label, pages, len(got), len(whole)))
    for m in must:
        if all(m in n for n in nexts): seen["keep"] += 1; ok("(K) %s: every next= keeps %s" % (label, m))
        else: no("(K) %s: a next= dropped %s: %s" % (label, m, nexts[:2]))
chain("uses", ["--uses=target"], "--uses default (100 of 211)")
chain("uses", ["--uses=target", "--limit=40"], "--uses --limit=40", ("--limit=40",))
chain("uses", ["--uses=target", "--exclude=skip"], "--uses --exclude=skip", ("--exclude=skip",))
GQ = '--graph-query=callers(name("target"),1)'
chain("query", [GQ], "--graph-query default (200 of 210)")
chain("query", [GQ, "--top-k=20"], "--graph-query --top-k=20", ("--top-k=20",))
chain("query", [GQ, "--limit=7"], "--graph-query --limit=7", ("--limit=7",))
chain("query", ["--graph-query=callers(name('target'),1)"], "--graph-query 'single-quoted' literal")
# the member arm: a cut --uses=Owner.field page pages by next= like the name-matched arm
m1 = run(["--uses=Pt.xv"])
if attr(root(m1, "uses"), "member") == "Pt.xv" and attr(root(m1, "uses"), "has_more") == "1":
    seen["member"] += 1; chain("uses", ["--uses=Pt.xv"], "--uses=Pt.xv member (100 of 210)")
    chain("uses", ["--uses=Pt.xv", "--limit=60"], "--uses=Pt.xv member --limit=60", ("--limit=60",))
else: no("(R1) premise: --uses=Pt.xv is not a cut member answer: %s" % root(m1, "uses")[:200])
# columnar --uses: next= keeps the form
c = run(["--uses=target", "--format=columnar"]); nx = attr(root(c, "uses"), "next")
if nx and "--format=columnar" in nx and nx.endswith("--offset=100") and attr(root(run(shlex.split(nx)), "uses"), "offset") == "100":
    seen["keep"] += 1; ok("(K) --uses columnar: next=%r serves offset 100" % nx)
else: no("(K) --uses columnar next= %r" % nx)
# (O) uncut pages
for argv, tag in ((["--uses=lone"], "uses"), (['--graph-query=callers(name("lone"),1)'], "query"), (["--uses=target", "--limit=500"], "uses"),
                  ([GQ, "--limit=500"], "query"), (["--uses=lone", "--legend=full"], "uses")):
    d = run(argv)
    if attr(root(d, tag), "next") is None and attr(root(d, tag), "has_more") != "1" and root(d, tag):
        seen["uncut"] += 1; ok("(O) %s: uncut, no next=" % " ".join(argv))
        if "--legend=full" in argv:
            if "the next page of this capped answer" in d: no("(L) %s: the next-page clause rides an uncut page" % " ".join(argv))
            else: seen["legend_off"] += 1; ok("(L) %s: no next-page clause without next=" % " ".join(argv))
    else: no("(O) %s: uncut page carries next= or is cut" % " ".join(argv))
    if BASE:
        if d == run(argv, BASE): seen["base"] += 1
        else: no("(O) %s: uncut page differs from RIPWIRE_BASE_BIN" % " ".join(argv))
import json
def mcp_uses(sym, extra=None):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    args = {"path": R, "symbol": sym}; args.update(extra or {})
    req = '{"jsonrpc":"2.0","id":1,"method":"initialize"}\n' + json.dumps({"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "uses", "arguments": args}}) + "\n"
    p = subprocess.run([BIN, "--mcp"], input=req.encode(), env=env, capture_output=True, timeout=300)
    lines = p.stdout.decode("utf8", "replace").strip().splitlines()
    r = json.loads(lines[-1]) if lines else {}
    # CodeRabbit #1009 #13: an error reply (no "result", or isError) is no answer — "" here, which the arm below refuses
    return r["result"]["content"][0]["text"] if "result" in r and not r["result"].get("isError") else ""
for sym, extra, argv in (("target", None, ["--uses=target"]), ("Pt.xv", None, ["--uses=Pt.xv"]), ("target", {"limit": 40, "offset": 40}, ["--uses=target", "--limit=40", "--offset=40"]),
                         ("lone", None, ["--uses=lone"])):
    mroot, croot = root(mcp_uses(sym, extra), "uses"), root(run(argv), "uses")
    m, c = raw_attr(mroot, "next"), raw_attr(croot, "next")
    if not mroot or not croot: no("(M) MCP uses %s %s: no <uses> answer (MCP %dB, CLI %dB root)" % (sym, extra or "", len(mroot), len(croot)))
    elif m == c and (m is not None or sym == "lone"):
        seen["mcp"] += 1; ok("(M) MCP uses %s %s: next=%r, as the CLI" % (sym, extra or "", m))
    else: no("(M) MCP uses %s %s: next=%r, CLI next=%r" % (sym, extra or "", m, c))
for argv in (["--uses=target", "--json"], ["--uses=Pt.xv", "--json"], [GQ, "--json"]):
    rc, out, err = run_rc(argv)
    if rc == 1 and out == "" and "--json" in err:
        seen["json"] += 1; ok("(J) %s: refused (rc=1, no stdout, stderr names --json)" % " ".join(argv))
    else: no("(J) %s: rc=%d stdout=%dB stderr=%r" % (" ".join(argv), rc, len(out), err[:120]))
    if BASE:
        if run_rc(argv, BASE)[0::2] == (rc, err): seen["base"] += 1
        else: no("(J) %s: rc/stderr differ from RIPWIRE_BASE_BIN" % " ".join(argv))
for k, need in (("chains", 9), ("legend", 9), ("legend_off", 1), ("pages", 14), ("uncut", 5), ("keep", 6), ("raw", 14), ("member", 1), ("json", 3), ("mcp", 4)):
    if seen[k] < need: no("premise: %s seen %d < %d" % (k, seen[k], need))
print("  counts: " + " ".join("%s=%d" % kv for kv in seen.items()) + ("" if BASE else "  (no RIPWIRE_BASE_BIN: the BASE arm SKIPPED)"))
sys.exit(1 if bad[0] else 0)
PY
[ $fail -eq 0 ] && echo "usesgqnextcheck: PASS" || { echo "usesgqnextcheck: FAIL"; exit 1; }
