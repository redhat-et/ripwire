#!/usr/bin/env bash
# nextcrawlscopecheck.sh — #1202: a cut page's next= (and held_next=) replays the crawl-scope flags the run was
# given (--exclude, --ignore-tests, --max-file-size, --no-ignore), so the page it names is a page of the SAME
# corpus instead of a re-crawl of the default one. Every arm is NEW: red on a binary without the replay (a page
# asked with --exclude=test named a next= that dropped it, and following it re-served the excluded rows).
#
# Corpus: the checkout itself (`$ROOT`) — the pagers below only cut on a tree this size, and the arms need a real
# excluded tree to be evidence. ARMS (each counts what it saw and FAILS on zero)
#   (G)  --grep: a cut page asked with --exclude=test carries --exclude=test in next=, and following that RAW
#        text returns the SAME files=/hits= the page it came from reported, with no row of the excluded tree.
#        Premise: the same page followed WITHOUT the flag differs (the flag really excludes something here).
#   (H)  --grep held_next= (a tier-held answer) carries the scope the same way.
#   (T)  --tree, --for, --lint, --clones, --external-surface, --zoom: a cut page's next= carries the scope.
#   (S)  the two SECONDARY continuations too: --doc-drift's next= (followed, keeping docs=/corpus=) and --lint's
#        findings_next= — both name a re-run of the same question, so both replay the corpus.
#   (K)  every crawl-scope flag rides: --ignore-tests, --max-file-size=, --no-ignore (not only --exclude).
#   (O)  the control: with NO crawl-scope flag the next= is byte-identical to the plain call (no empty flag text,
#        no trailing space) — a default run pays nothing for the replay.
#   (D)  determinism: two runs of a scoped page are byte-identical.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "nextcrawlscopecheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "nextcrawlscopecheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "nextcrawlscopecheck: BIN=$BIN"
fail=0
python3 -I - "$BIN" "$WORK" "$ROOT" <<'PY' || fail=1
import os, re, shlex, subprocess, sys
BIN, WORK, ROOT = sys.argv[1], sys.argv[2], sys.argv[3]
bad = [0]
seen = {"grep": 0, "held": 0, "tree": 0, "for": 0, "lint": 0, "clones": 0, "ext": 0, "zoom": 0, "flags": 0, "budget": 0, "control": 0, "det": 0, "docdrift": 0, "lintfn": 0, "callers": 0, "callees": 0, "uses": 0, "impact": 0, "defs": 0, "flagscmd": 0, "editcheck": 0, "testgate": 0, "forfile": 0, "forroute": 0, "whereis": 0, "qd": 0, "forbody": 0, "path": 0, "grepregexshape": 0, "packtask": 0, "packtaskbody": 0, "expand": 0, "lossy": 0, "forbudget": 0}
def ok(m): print("  PASS  " + m)
def no(m): print("  FAIL  " + m); bad[0] = 1

def run(argv):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    p = subprocess.run([BIN, ROOT, "--no-cache"] + list(argv), cwd=ROOT, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=600)
    return p.returncode, p.stdout.decode("utf8", "replace"), p.stderr.decode("utf8", "replace")

def root(doc, tag):
    i = doc.find("<" + tag + " "); return doc[i:doc.find(">", i) + 1] if i >= 0 else ""
def attr(t, n):
    m = re.search(r'\s' + n + r'="([^"]*)"', t or ""); return m.group(1) if m else None
def unesc(s): return (s or "").replace("&quot;", '"').replace("&amp;", "&").replace("&lt;", "<").replace("&gt;", ">")
def wf(doc): return subprocess.run(["xmllint", "--noout", "-"], input=doc.encode(), capture_output=True).returncode == 0
def has_exclude_arg( nx ):
    """True only when --exclude=test is an EXACT argument: a substring test accepts --exclude=tests,
    which excludes a different path (review finding)."""
    try:
        return "--exclude=test" in shlex.split( nx or "" )
    except ValueError:
        return False

def next_of(argv, tag):
    rc, doc, err = run(argv)
    if rc != 0 or not doc: return rc, doc, None
    return rc, doc, unesc(attr(root(doc, tag), "next"))

# ── (G) --grep: the next= carries --exclude, and following it stays in the same corpus ───────────────────────
rc, doc, nx = next_of(["--grep=DISCLOSE", "--exclude=test", "--limit=20"], "grep")
if nx:
    seen["grep"] += 1
    if not has_exclude_arg( nx ): no("(G) --grep next= dropped --exclude: %r" % nx)
    else: ok("(G) --grep next= carries --exclude=test: %r" % nx)
    r1 = root(doc, "grep"); f1, h1 = attr(r1, "files"), attr(r1, "hits")
    rc2, doc2, _ = run(shlex.split(nx))   # a raw paste of the bytes printed
    r2 = root(doc2, "grep"); f2, h2 = attr(r2, "files"), attr(r2, "hits")
    if (f1, h1) != (f2, h2): no("(G) following next= re-crawled another corpus: page1 files=%s hits=%s, page2 files=%s hits=%s" % (f1, h1, f2, h2))
    else: ok("(G) following the printed next= keeps files=%s hits=%s" % (f2, h2))
    if not wf(doc2): no("(G) the next page is not well formed")
    if 'p="test/' in doc2: no("(G) the next page served a row from the excluded tree")
    else: ok("(G) the next page serves no excluded row")
    # premise: the same offset WITHOUT the flag really is another corpus
    rc3, doc3, _ = run(["--grep=DISCLOSE", "--offset=" + attr(r1, "next_offset"), "--legend=compact"])
    r3 = root(doc3, "grep")
    if (attr(r3, "files"), attr(r3, "hits")) == (f1, h1): no("(G) premise: --exclude=test excluded nothing on this tree (totals equal without it)")
    else: ok("(G) premise: without the flag the same offset answers files=%s hits=%s" % (attr(r3, "files"), attr(r3, "hits")))
else:
    no("(G) premise: --grep=DISCLOSE --exclude=test --limit=20 was not a cut page (next= absent)")

# ── (H) held_next= carries the scope ────────────────────────────────────────────────────────────────────────
rc, doc, _ = run(["--grep=DISCLOSE", "--exclude=test"])
m = re.search(r'held_next="([^"]*)"', doc or "")
if m:
    held = unesc(m.group(1))
    if not has_exclude_arg( held ): no("(H) held_next= dropped --exclude: %r" % held)
    else: seen["held"] += 1; ok("(H) held_next= carries --exclude=test: %r" % held)
else:
    no("(H) premise: no held_next= on this tree (the arm saw nothing)")

# ── (T) the other pagers carry the scope ────────────────────────────────────────────────────────────────────
for argv, tag, key, label in (
        (["--tree", "--exclude=test", "--limit=5"], "tree", "tree", "--tree"),
        (["--for=disclose xml", "--exclude=test", "--limit=5"], "files", "for", "--for"),
        (["--lint", "--exclude=test", "--limit=3"], "lint", "lint", "--lint"),
        (["--clones", "--exclude=test", "--limit=2"], "clones", "clones", "--clones"),
        (["--external-surface", "--exclude=test", "--limit=5"], "external-surface", "ext", "--external-surface"),
        (["--zoom=2", "--exclude=test", "--limit=3"], "zoom", "zoom", "--zoom"),
):
    rc, doc, nx = next_of(argv, tag)
    if not nx:
        no("(T) premise: %s was not a cut page (no next=) — the arm saw nothing" % label); continue
    # EVERY continuation in the answer, not only the root's: a scoped root with an unscoped child next=
    # used to pass this arm (review finding).
    attrs = re.findall(r'\b([a-z_]*next)="([^"]*)"', doc or "")
    missing = [(n, unesc(v)) for n, v in attrs if not has_exclude_arg( unesc(v) )]
    if missing:
        no("(T) %s dropped --exclude from %s" % (label, ", ".join("%s=%s" % (n, v[:80]) for n, v in missing[:3])))
    else: seen[key] += 1; ok("(T) %s: all %d *next= attributes carry --exclude=test" % (label, len(attrs)))

# ── (S) the two SECONDARY continuation attributes: --doc-drift's next= and --lint's findings_next= ───────────
# Neither is the paging next=; both name a re-run of the same question (--detail lifts the per-doc anchor cap,
# --lint-select re-counts the floored rules), so both must replay the corpus too, or the re-run answers over a
# different tree. Measured before this: --doc-drift --exclude=test said docs="262" corpus="1131" and its next=
# answered docs="452" corpus="6455".
rc, doc, _ = run(["--doc-drift", "--exclude=test"])
dd = root(doc, "doc-drift")
ddnx = unesc(attr(dd, "next"))
if not ddnx:
    no("(S) premise: --doc-drift --exclude=test emitted no next= — the arm saw nothing")
elif not has_exclude_arg( ddnx ):
    no("(S) --doc-drift next= dropped --exclude: %r" % ddnx)
else:
    seen["docdrift"] += 1
    ok("(S) --doc-drift next= carries --exclude=test: %r" % ddnx)
    # following it stays in the same corpus (docs=/corpus= are the corpus shape)
    rc2, doc2, _ = run(shlex.split(ddnx))
    d2 = root(doc2, "doc-drift")
    if (attr(d2, "docs"), attr(d2, "corpus")) != (attr(dd, "docs"), attr(dd, "corpus")):
        no("(S) following --doc-drift's next= re-crawled another corpus: %s/%s -> %s/%s" % (attr(dd, "docs"), attr(dd, "corpus"), attr(d2, "docs"), attr(d2, "corpus")))
    else:
        seen["docdrift"] += 1
        ok("(S) following it keeps docs=%s corpus=%s" % (attr(d2, "docs"), attr(d2, "corpus")))

rc, doc, _ = run(["--lint", "--exclude=test", "--limit=3"])
fn = unesc(attr(root(doc, "lint"), "findings_next"))
if not fn:
    no("(S) premise: --lint --exclude=test --limit=3 emitted no findings_next= — the arm saw nothing")
elif not has_exclude_arg( fn ):
    no("(S) --lint findings_next= dropped --exclude: %r" % fn)
else:
    seen["lintfn"] += 1
    ok("(S) --lint findings_next= carries --exclude=test: %r" % fn)

# ── (C) the call-hierarchy and impact families: EVERY *next= they print carries the scope ───────────────────
# Review round 2 (and issue #1202's own comments) named these: --callers/--callees/--uses/--impact/--defs
# build several continuations (next=, uses_next=, expand_next=, via_macro_next=, all_next=, files_next=,
# importers_next=, dc_next=), and every one of them is a pasteable re-run of the same question.
# The arm reads EVERY attribute whose name ends in `next` out of the answer, so a continuation added later
# is covered without editing this list.
for argv, key in (
        (["--callers=emitTo", "--exclude=test", "--limit=1"], "callers"),
        (["--callees=emitGrepAnswer", "--exclude=test", "--limit=1"], "callees"),
        (["--uses=emitTo", "--exclude=test", "--limit=1"], "uses"),
        (["--impact=emitTo", "--exclude=test", "--limit=1"], "impact"),
        (["--defs=emitTo", "--exclude=test", "--limit=1"], "defs"),
        (["--flags", "--exclude=test"], "flagscmd"),
        (["--edit-check=emitTo", "--exclude=test"], "editcheck"),
        (["--test-gate=src/main.cpp", "--exclude=test"], "testgate"),
        (["--for=src/main.cpp", "--exclude=test"], "forfile"),
        (["--for=cachelint", "--exclude=test"], "forroute"),
        (["--whereis=emitTo", "--exclude=test"], "whereis"),
        (["--quality-delta", "--exclude=test"], "qd"),
        (["--for=main..emitTo", "--exclude=test"], "forbody"),
        (["--path=emitTo,emitGrepAnswer", "--exclude=test"], "path"),
        (["--grep=foo.*bar", "--exclude=test"], "grepregexshape"),
        (["--pack-task=emitTo", "--exclude=test"], "packtask"),
        # a truncated <b> in the same document: its next= is a second continuation the document-level
        # scan above would not have caught while the pointer row was scoped (review round 9).
        (["--pack-task=emitGrepAnswer", "--pack-budget-bytes=6000", "--exclude=test"], "packtaskbody"),
        (["--expand=src/verbs_grep.h:1202:emitGrepAnswer", "--exclude=test"], "expand"),
):
    rc, doc, _ = run(argv)
    # `next=` on ANY element (a <skip> row's next=, a <route>'s, the root's), not only the root's: the
    # review rounds found continuations on child elements the root-only read never saw.
    attrs = re.findall(r'\b([a-z_]*next)="([^"]*)"', doc or "")
    if not attrs:
        no("(C) premise: %s printed no *next= attribute — the arm saw nothing" % argv[0]); continue
    missing = [(n, unesc(v)) for n, v in attrs if not has_exclude_arg( unesc(v) )]
    if missing:
        no("(C) %s dropped --exclude from %s" % (argv[0], ", ".join("%s=%s" % (n, v[:80]) for n, v in missing[:3])))
    else:
        seen[key] += 1
        ok("(C) %s: all %d *next= attributes carry --exclude=test" % (argv[0], len(attrs)))

# ── (K) every crawl-scope flag rides, not only --exclude ───────────────────────────────────────────────────
for flag in ("--ignore-tests", "--max-file-size=2K", "--no-ignore"):
    rc, doc, nx = next_of(["--grep=DISCLOSE", flag, "--limit=20"], "grep")
    if not nx: no("(K) premise: --grep %s was not a cut page" % flag); continue
    # the VALUE must replay too, not only the flag name: --max-file-size=2K is replayed as the byte count
    # it resolved to, so a wrong number would pass a name-only check.
    want = flag.split("=")[0] if "=" not in flag else flag.split("=")[0] + "=2048"
    if want not in nx: no("(K) --grep next= dropped %s: %r" % (flag, nx))
    else: seen["flags"] += 1; ok("(K) --grep next= keeps %s: %r" % (flag, nx))

# ── (B) a BUDGET-SHED --for answer's continuations carry the scope too ───────────────────────────────────
# Every next= that answer emits (the shed block, the section stub, the held <syms>, the file tail) is a re-ask of
# the same question, so each must replay the corpus. The stub's byte charge is priced from the SAME plan the
# answer serves from (forSectionsSigChargePlan), or the served stub outgrows what the <sigs> budget paid for.
rc, doc, _ = run(["--for=disclose xml", "--exclude=test", "--token-budget=2000"])
budgetNexts = [] if rc != 0 or not wf(doc or "") else sorted(set(re.findall(r'next="([^"]*)"', doc or "")))
if rc != 0 or not wf(doc or ""):
    no("(B) premise: the budgeted --for answer failed (rc=%s) or is not well-formed XML" % rc)
elif len(budgetNexts) < 3:
    no("(B) premise: a budgeted --for answer emitted only %d next= value(s) — the arm saw nothing" % len(budgetNexts))
else:
    missing = [n for n in budgetNexts if not has_exclude_arg( n )]
    if missing: no("(B) a budgeted --for continuation dropped --exclude: %r" % missing[:2])
    else: seen["budget"] += 1; ok("(B) all %d budgeted --for continuations carry --exclude=test" % len(budgetNexts))

# ── (O) the control: no crawl-scope flag, next= is exactly the plain call ─────────────────────────────────
rc, doc, nx = next_of(["--grep=DISCLOSE", "--limit=20"], "grep")
r = root(doc, "grep")
want = "--grep=DISCLOSE --offset=%s --legend=compact" % attr(r, "next_offset")
if nx != want:
    no("(O) the default next= moved: %r (want %r)" % (nx, want))
else: seen["control"] += 1; ok("(O) the default next= is unchanged: %r" % nx)

# ── (Q) the two CodeRabbit re-review findings ──────────────────────────────────────────────────────────────
# (Q1) a --exclude holding an invalid UTF-8 byte cannot ride a next= verbatim (XML scrubs it to '?', JSON to
#      U+FFFD), so the answer that prints the continuation DISCLOSES it — and a clean scope says nothing.
def hubcorpus():
    d = os.path.join(WORK, "hub")
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "t.c"), "w") as f:
        f.write("struct ops { void (*run)( void ); };\nconst struct ops *get( void );\nvoid sink( void ) { }\n"
                "const struct ops S = { .run = sink };\nvoid hubf( void ) { const struct ops *o = get(); o->run(); }\n")
        for i in range(1, 21):
            f.write("void c%d( void ) { hubf(); }\n" % i)
        f.write("void p1( void ) { sink(); } void p2( void ) { sink(); } void p3( void ) { sink(); }\n")
    return d
def runin(d, argv):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    p = subprocess.run([BIN.encode(), d.encode(), b"--no-cache"] + list(argv), cwd=d, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=600)
    return p.returncode, p.stdout.decode("utf8", "replace"), p.stderr.decode("utf8", "replace")
HUB = hubcorpus()
rc, clean_xml, _ = runin(HUB, ["--impact=sink"])
rc2, lossy_xml, _ = runin(HUB, [b"--impact=sink", b"--exclude=bad\xff"])   # a RAW byte: chr(0xff) would encode to valid UTF-8
if rc != 0 or rc2 != 0:
    no("(Q1) the fixture commands failed (rc=%s, rc=%s) — the arm would prove nothing" % (rc, rc2))
elif "next_scope_scrubbed" in clean_xml:
    no("(Q1) a clean scope carried the scrub disclosure")
elif "next_scope_scrubbed=\"1\"" not in lossy_xml:
    no("(Q1) an --exclude byte the scrub rewrites was not disclosed in XML: %r" % lossy_xml[:200])
elif not wf(lossy_xml):
    no("(Q1) the disclosed XML is not well-formed")
else:
    seen["lossy"] += 1; ok("(Q1) XML discloses a scope the scrub rewrites, and is well-formed")
rc3, clean_json, _ = runin(HUB, ["--impact=sink", "--json"])
rc4, lossy_json, _ = runin(HUB, [b"--impact=sink", b"--exclude=bad\xff", b"--json"])
if rc3 != 0 or rc4 != 0:
    no("(Q1) the JSON fixture commands failed (rc=%s, rc=%s) — the arm would prove nothing" % (rc3, rc4))
elif "next_scope_scrubbed" in clean_json:
    no("(Q1) the JSON twin disclosed a clean scope")
elif "\"next_scope_scrubbed\":true" not in lossy_json:
    no("(Q1) the JSON twin did not disclose the scrubbed scope: %r" % lossy_json[:200])
else:
    import json as _json
    try:
        _json.loads(lossy_json)
    except ValueError as e:
        no("(Q1) the disclosed JSON is not parseable: %s" % e)
    else:
        seen["lossy"] += 1; ok("(Q1) the JSON twin discloses it and still parses")

# (Q2) the --for table's element byte budget PAYS for the crawl scope it appends. With a scope long enough to
#      push the element past the 40,000-byte cap the walk must skip that anchor rather than print an element
#      that busts it — without the reserve the element prints at 39,411 bytes (measured; mutation-checked).
TF = os.path.join(WORK, "tfix")
os.makedirs(os.path.join(TF, "internal", "lang"), exist_ok=True)
with open(os.path.join(TF, "internal", "lang", "functions.go"), "w") as f:
    f.write("package lang\n\nfunc (s *Scope) Functions() map[string]Function {\n"
            "\tbaseFunctions := map[string]Function{\n"
            "\t\t\"abspath\":  funcs.AbsPathFunc,\n"
            "\t\t\"basename\": funcs.BaseNameFunc,\n"
            "\t\t\"concat\":   funcs.ConcatFunc,\n"
            "\t}\n\treturn baseFunctions\n}\n")
TASK = "--for=add a new function; use `abspath` as the model"
rc, plain, _ = runin(TF, [TASK, b"--token-budget=1000000"])
if rc != 0:
    no("(Q2) the fixture command failed (rc=%s) — the arm would prove nothing" % rc)
elif "shape=\"table\"" not in plain:
    no("(Q2) the fixture task did not reach the table walk — the arm would prove nothing")
else:
    # 41,000 bytes of scope: WITHOUT the reserve the element prints at ~40,411 bytes, past the 40,000 cap, so
    # this arm goes red when the reserve is removed (39,000 was too short — 39,411 still passed the cap check).
    rc2, big, _ = runin(TF, [TASK, b"--token-budget=1000000", b"--exclude=" + b"z" * 41000])
    if rc2 != 0:
        no("(Q2) the scoped fixture command failed (rc=%s) — the arm would prove nothing" % rc2)
    else:
        sizes = [len(m.group(0)) for m in re.finditer(r"<lit [^>]*>.*?</lit>", big, re.S)]
        if not wf(big):
            no("(Q2) the scoped table answer is not well-formed")
        elif sizes and max(sizes) > 40000:
            no("(Q2) a table element is %d bytes — the scope was appended outside the budget" % max(sizes))
        else:
            seen["forbudget"] += 1; ok("(Q2) a scope that would bust the cap skips the element instead (%d printed)" % len(sizes))

# ── (D) determinism ────────────────────────────────────────────────────────────────────────────────────────
_, a, _ = run(["--grep=DISCLOSE", "--exclude=test", "--limit=20"])
_, b, _ = run(["--grep=DISCLOSE", "--exclude=test", "--limit=20"])
if a != b: no("(D) two runs of the scoped page differ")
else: seen["det"] += 1; ok("(D) two scoped runs are byte-identical")

for k, v in seen.items():
    if v == 0: no("arm %s saw nothing" % k)
print("counts: " + " ".join("%s=%d" % (k, v) for k, v in seen.items()))
sys.exit(1 if bad[0] else 0)
PY
[ "$fail" -eq 0 ] && echo 'ALL PASS' || echo 'FAILURES ABOVE'
exit "$fail"
