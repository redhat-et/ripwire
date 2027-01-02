#!/usr/bin/env bash
# readhintcheck.sh — READ-HINT H1 (src/forreadhint.h): under RIPWIRE_READ_HINT=1 a `--for` act line carries its own ranges once more as
# Claude Code Read parameters, <act read="P:L-E,…" Read="P offset=O limit=N|…"/>, O = max(1, L-3), N = (E+3) - O + 1. Off (unset, or any
# value but the text 1, '01' too) every answer is the answer served before the pass existed. The ORACLE re-derives Read= from the act line's read= in
# Python, so the binary is checked against the rule as written, not against itself.
#
#   (R1) DERIVED FROM ONE SOURCE: on every ON answer that has an act line, Read= is present and equals the oracle's derivation of that
#        same element's read= item for item (path, offset, limit); non-vacuous: C++, Python, TypeScript, Rust and Go each carry one
#   (R2) THE RANGE IS THE SYMBOL'S: every listed range is a sigs <d> row of the page (p= l= e=), its l..e sits inside the fixture file,
#        and the row's own name is spelled within its first lines (the generator's range, checked against the source text)
#   (R3) MODULE SCOPE GETS NONE: no Read= item names a module-scope (<file-scope>) range; non-vacuous: the Python fixture's module
#        scope is a row the page could have listed (counted, FAIL on zero)
#   (R4) OFF TWIN: unset == RIPWIRE_READ_HINT=0 == RIPWIRE_READ_HINT=yes, byte for byte, with no Read= and no clause; ON minus the
#        attribute, the clause and the est_tokens= rise is the OFF answer; with BASE_BIN= given, OFF is BASE_BIN's answer byte for byte
#   (R5) PRESENT-ONLY LEGEND: the full legend carries the clause iff the answer carries Read= (once); the default page 1's core legend
#        carries the short form iff the page carries Read=
#   (R6) THE EDIT FORM: an edit task whose page took body_form="edit" (forbodyptr.h appendActRanges grew read=) carries a Read= derived
#        from the GROWN read= (refreshActReadHint), not the three-row one. Read uncapped (RIPWIRE_EXPLORATORY_CAP=0): capped, these
#        edit tasks take the cap's pointer form. (R6c): on the capped default Read= still derives read=, and every body is on page 1
#        or behind a pointer row with next= (test/lib/honestcut.py)
#   (R7) THE TINY SHAPE and MCP `for` carry Read= with its clause, derived the same way
#   (R8) determinism, xmllint clean, no newline outside CDATA, on every ON answer
#   (R9) A PATH WITH '|': an act line listing a path that holds '|' (the Read= item separator) carries no Read= (macOS/Linux)
#   (X)  MUTATION CONTROLS: the checker reds a moved offset, a dropped item, a wrong limit and a dropped clause
# Red on a binary without the pass (main ace637eed, an ancestor of the base bac0afa49: 28 FAIL lines): (R1) finds no Read= on any act line.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" readhintcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "readhintcheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "readhintcheck: xmllint required"; exit 2; }
fail=0
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "readhintcheck: BIN=$BIN${BASE_BIN:+ BASE_BIN=$BASE_BIN}"
cd "$ROOT" || exit 2
unset RIPWIRE_READ_HINT RIPWIRE_NO_ACTLINE RIPWIRE_NO_ROWLINES RIPWIRE_NO_CORE_LEGEND RIPWIRE_TINY_SHAPE_FORCE

BIN="$BIN" BASE="${BASE_BIN:-}" W="$WORK" REPO="$ROOT" python3 - <<'PY'
import json, os, re, subprocess, sys
BIN, BASE, W, REPO = os.environ["BIN"], os.environ["BASE"], os.environ["W"], os.environ["REPO"]
sys.path.insert(0, os.path.join(REPO, "test"))
from rowlines import decode
bad = 0
CLAUSE = b"<!-- Read= the act ranges"
CORE = b"Read= the act ranges as Read offset= limit="
MARGIN = 3


def say(okay, msg):
    global bad
    print("  %s  %s" % ("PASS" if okay else "FAIL", msg))
    bad += 0 if okay else 1


# ── the fixtures: one small tree per language, each with a module scope that does work and three ranked functions
FIX = {
    "cpp": ("src/cache.cpp", "#include <vector>\n\nstatic int g_hits = 0;\n\nint lookupCacheEntry(int key)\n{\n    g_hits++;\n    return key * 2;\n}\n\n"
            "int evictCacheEntry(int key)\n{\n    int v = lookupCacheEntry(key);\n    return v - 1;\n}\n\nint refreshCacheEntry(int key)\n{\n"
            "    int v = evictCacheEntry(key);\n    v += lookupCacheEntry(key);\n    return v;\n}\n", "how does the cache lookup evict and refresh an entry"),
    "py": ("pkg/cache.py", "import os\n\nHITS = []\nfor name in os.listdir('.'):\n    HITS.append(name)\n\n\ndef lookup_cache_entry(key):\n"
           "    HITS.append(key)\n    return key * 2\n\n\ndef evict_cache_entry(key):\n    v = lookup_cache_entry(key)\n    return v - 1\n\n\n"
           "def refresh_cache_entry(key):\n    v = evict_cache_entry(key)\n    v += lookup_cache_entry(key)\n    return v\n\n\n"
           "refresh_cache_entry(len(HITS))\n", "how does the cache lookup evict and refresh an entry"),
    "ts": ("src/cache.ts", "const hits: number[] = [];\nhits.push(0);\n\nexport function lookupCacheEntry(key: number): number {\n  hits.push(key);\n"
           "  return key * 2;\n}\n\nexport function evictCacheEntry(key: number): number {\n  const v = lookupCacheEntry(key);\n  return v - 1;\n}\n\n"
           "export function refreshCacheEntry(key: number): number {\n  let v = evictCacheEntry(key);\n  v += lookupCacheEntry(key);\n  return v;\n}\n",
           "how does the cache lookup evict and refresh an entry"),
    "rs": ("src/cache.rs", "pub fn lookup_cache_entry(key: i32) -> i32 {\n    key * 2\n}\n\npub fn evict_cache_entry(key: i32) -> i32 {\n"
           "    let v = lookup_cache_entry(key);\n    v - 1\n}\n\npub fn refresh_cache_entry(key: i32) -> i32 {\n    let mut v = evict_cache_entry(key);\n"
           "    v += lookup_cache_entry(key);\n    v\n}\n", "how does the cache lookup evict and refresh an entry"),
    "go": ("cache/cache.go", "package cache\n\nvar hits []int\n\nfunc LookupCacheEntry(key int) int {\n\thits = append(hits, key)\n\treturn key * 2\n}\n\n"
           "func EvictCacheEntry(key int) int {\n\tv := LookupCacheEntry(key)\n\treturn v - 1\n}\n\nfunc RefreshCacheEntry(key int) int {\n"
           "\tv := EvictCacheEntry(key)\n\tv += LookupCacheEntry(key)\n\treturn v\n}\n", "how does the cache lookup evict and refresh an entry"),
}
for lang, (rel, text, _) in FIX.items():
    p = os.path.join(W, lang, rel); os.makedirs(os.path.dirname(p), exist_ok=True); open(p, "w").write(text)


def run(argv, hint=None, binary=None, **extra):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    if hint is not None: env["RIPWIRE_READ_HINT"] = hint
    env.update(extra)
    return subprocess.run([binary or BIN] + argv, capture_output=True, env=env, stdin=subprocess.DEVNULL).stdout


def mcp(root, args, hint=None):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    if hint is not None: env["RIPWIRE_READ_HINT"] = hint
    req = [{"jsonrpc": "2.0", "id": 0, "method": "initialize"}, {"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": {"name": "for", "arguments": args}}]
    p = subprocess.run([BIN, root, "--mcp"], input="".join(json.dumps(r) + "\n" for r in req).encode(), capture_output=True, env=env)
    for line in p.stdout.decode("utf8", "replace").splitlines():
        try: r = json.loads(line)
        except ValueError: continue
        if r.get("id") == 1:
            return "".join(c.get("text", "") for c in r.get("result", {}).get("content", [])).encode("utf8")
    return b""


ACT = re.compile(rb'<act read="([^"]*)"((?: [A-Za-z]+="[^"]*")*)/>')
D_ROW = re.compile(rb'<d ((?:[A-Za-z_]+="[^"]*"\s*)+)/?>')


def acts(doc):
    """[(read value, Read value or None, element bytes)] of every act element outside CDATA"""
    plain = re.sub(rb"<!\[CDATA\[.*?\]\]>", lambda m: b" " * len(m.group(0)), doc, flags=re.S)
    out = []
    for m in ACT.finditer(plain):
        extra = dict(re.findall(rb' ([A-Za-z]+)="([^"]*)"', m.group(2)))
        out.append((doc[m.start(1):m.end(1)], extra.get(b"Read"), doc[m.start():m.end()]))
    return out


def oracle(read):
    items = []
    for ent in read.split(b","):
        p, _, le = ent.rpartition(b":"); l, _, e = le.partition(b"-")
        l, e = int(l), int(e); o = max(1, l - MARGIN)
        items.append(b"%s offset=%d limit=%d" % (p, o, e + MARGIN - o + 1))
    return b"|".join(items)


def rows(doc):
    """{(p, l, e): name} of the decoded page's <d> rows"""
    out = {}
    for m in D_ROW.finditer(decode(doc)):
        a = dict(re.findall(rb'([A-Za-z_]+)="([^"]*)"', m.group(1)))
        if a.get(b"p") and a.get(b"l") and a.get(b"e"): out[(a[b"p"], a[b"l"], a[b"e"])] = a.get(b"n", b"")
    return out


def check(on, label, root=None):
    """(R1)/(R2)/(R3)/(R5-full) verdicts on one ON answer: list of (ok, msg); also the number of act lines seen"""
    out = []; A = acts(on)
    for read, hint, el in A:
        out.append((hint is not None and hint == oracle(read), "(R1) %s: Read=%s is the derivation of read=%s" % (label, hint, read)))
        if root is None: continue
        rr = rows(on)
        for ent in read.split(b","):
            p, _, le = ent.rpartition(b":"); l, _, e = le.partition(b"-")
            name = rr.get((p, l, e))
            src = open(os.path.join(root, p.decode()), errors="replace").read().split("\n") if os.path.exists(os.path.join(root, p.decode())) else None
            short = (name or b"").decode().split("::")[-1].split(".")[-1]
            ok = name is not None and src is not None and int(e) <= len(src) and any(short and short in x for x in src[int(l) - 1:int(l) + 2])
            out.append((ok, "(R2) %s: %s is the <d> row %s, inside the file, its name on its first lines" % (label, ent.decode(), name)))
            out.append((b"file-scope" not in (name or b"") and b"module" not in (name or b""), "(R3) %s: %s is not a module scope" % (label, ent.decode())))
    tail = on[:on.rindex(b"</ctx>")] if b"</ctx>" in on else on
    want = 1 if any(h for _, h, _ in A) else 0
    out.append((tail.count(CLAUSE) == want, "(R5) %s: the clause %d time(s), Read= on %d act line(s)" % (label, tail.count(CLAUSE), want)))
    return out, len(A)


def wellformed(doc):
    r = subprocess.run(["xmllint", "--noout", "-"], input=doc, capture_output=True)
    return r.returncode == 0 and b"\n" not in re.sub(rb"<!\[CDATA\[.*?\]\]>", b"", doc, flags=re.S)


def strip_hint(on):
    """ON minus the attribute, the clause and the est_tokens= value (compared separately)"""
    s = re.sub(rb' Read="[^"]*"(?=/>)', b"", on, count=1)
    k = s.find(CLAUSE)
    if k >= 0: s = s[:k] + s[s.index(b"-->", k) + 3:]
    return re.sub(rb' est_tokens="\d+"', b' est_tokens="N"', s, count=1)


langs = 0; modscope_rows = 0
for lang, (rel, text, task) in FIX.items():
    root = os.path.join(W, lang)
    argv = [root, "--no-cache", "--for=" + task, "--page-bytes=0"]
    on, on2 = run(argv, "1", RIPWIRE_NO_CORE_LEGEND="1"), run(argv, "1", RIPWIRE_NO_CORE_LEGEND="1")
    off = run(argv, RIPWIRE_NO_CORE_LEGEND="1")
    res, n = check(on, lang, root)
    for okay, msg in res: say(okay, msg)
    langs += n > 0 and all(ok for ok, _ in res)
    say(n > 0, "(R1) non-vacuous: %s carries an act line (%d)" % (lang, n))
    say(on == on2 and wellformed(on), "(R8) %s: two runs byte-identical, xmllint clean, no newline outside CDATA" % lang)
    say(strip_hint(on) == strip_hint(off) and on != off and not acts(off)[0][1] if acts(off) else False,
        "(R4) %s: ON minus Read=, its clause and est_tokens= is the OFF answer" % lang)
    e_on = re.search(rb' est_tokens="(\d+)"', on); e_off = re.search(rb' est_tokens="(\d+)"', off)
    say(e_on is not None and e_off is not None and int(e_on.group(1)) > int(e_off.group(1)), "(R4) %s: est_tokens= prices the added bytes (%s > %s)"
        % (lang, e_on and e_on.group(1), e_off and e_off.group(1)))
    if lang == "py":
        nocomment = re.sub(rb"<!--.*?-->", b"", decode(off), flags=re.S)   # a legend comment naming <file-scope> is not a row
        modscope_rows = nocomment.count(b"&lt;file-scope&gt;") + nocomment.count(b" <file-scope>")
    # (R5) the default page 1 (core legend) defines Read= iff it carries it
    dflt = run([root, "--no-cache", "--for=" + task], "1")
    say(bool(acts(dflt)) and acts(dflt)[0][1] is not None and CORE in dflt and CLAUSE not in run([root, "--no-cache", "--for=" + task]),
        "(R5) %s: the default page 1's core legend defines Read= (and the OFF default carries no clause)" % lang)
say(langs >= 5, "(R1) C++/Python/TypeScript/Rust/Go: %d of 5 languages carry a derived Read= with every arm passing" % langs)
say(modscope_rows > 0, "(R3) non-vacuous: the Python fixture's module scope appears on its page (%d) and is never a Read= item" % modscope_rows)

# (R4) the OFF twin on the repo's own source: unset == 0 == yes, no Read=, no clause; and BASE_BIN's default byte for byte
SRC = os.path.join(REPO, "src")
for task in ("rank symbols by pagerank and serialize the map", "edit routing ranged read wrap hook brief"):
    argv = [SRC, "--no-cache", "--for=" + task]
    u, z, y, o1 = run(argv), run(argv, "0"), run(argv, "yes"), run(argv, "01")
    say(len(u) > 0 and u == z == y == o1 and b' Read="' not in u and CLAUSE not in u and CORE not in u,
        "(R4) %s: unset == RIPWIRE_READ_HINT=0 == =yes == =01 (only the text 1 opts in), no Read=, no clause" % task[:30])
    if BASE:
        say(u == run(argv, binary=BASE), "(R4) %s: OFF == BASE_BIN's default answer, byte for byte" % task[:30])

# (R9) A PATH HOLDING '|' (the Read= item separator): the act line lists it, Read= is withheld (it would not split back). Windows
# cannot name such a file: the arm says so instead of passing.
if os.name == "nt":
    print("SKIP: (R9) a path holding '|' cannot be created on Windows (KNOWN platform limit, arm runs on macOS/Linux)")
else:
    pipe_root = os.path.join(W, "pipe"); pp = os.path.join(pipe_root, "pkg", "cache|old.py")
    os.makedirs(os.path.dirname(pp), exist_ok=True); open(pp, "w").write(FIX["py"][1])
    pon = run([pipe_root, "--no-cache", "--for=" + FIX["py"][2]], "1")
    pacts = acts(pon)
    say(len(pacts) > 0 and all(b"|" in r for r, _, _ in pacts) and all(h is None for _, h, _ in pacts),
        "(R9) a ranged path with '|': %d act line(s) list it, none carries Read= (%s)" % (len(pacts), b";".join(e for _, _, e in pacts)[:200]))

# (R6) the edit form: appendActRanges grew read=, Read= follows it. These edit tasks are exploratory pages over the 10,000 B cap
# (EXPLORE-CAP + ORD), where the cap's pointer form decides and the edit form never runs, so R6 reads the uncapped page
# (RIPWIRE_EXPLORATORY_CAP=0; int-071 round 3) and (R6c) holds the capped default to the same two contracts.
UNCAP = {"RIPWIRE_EXPLORATORY_CAP": "0"}
edit = None
for task in ("change insertActLine to write the read hint attribute", "fix appendActRanges so it keeps the read hint", "add a margin parameter to readParams"):
    on = run([SRC, "--no-cache", "--for=" + task], "1", **UNCAP)
    if b'body_form="edit"' in on[:on.index(b">")] and acts(on): edit = (task, on); break
if edit is None:
    say(False, "(R6) no edit task produced body_form=\"edit\" with an act line")
else:
    task, on = edit; read, hint, _ = acts(on)[0]
    off = run([SRC, "--no-cache", "--for=" + task], **UNCAP)
    say(hint == oracle(read) and read.count(b",") >= 1 and acts(off) and acts(off)[0][0] == read,
        "(R6) edit form (%s): Read= derives the grown read= (%d items), read= equals the OFF page's" % (task[:30], read.count(b",") + 1))
    say(b'body_form="edit"' in off[:off.index(b">")], "(R6) the switch does not change which form the page gets")
    # (R6c) capped default: the act line's Read= still derives from its read=, and every body the uncapped edit page serves or points
    # at is on page 1 or behind a pointer row with next= (test/lib/honestcut.py)
    cap = run([SRC, "--no-cache", "--for=" + task], "1")
    cacts = acts(cap)
    say(bool(cacts) and cacts[0][1] == oracle(cacts[0][0]),
        "(R6c) capped default (%s): Read= derives the act line's read= (%d items)" % (task[:30], cacts[0][0].count(b",") + 1 if cacts else 0))
    capf, reff = os.path.join(W, "r6c.cap"), os.path.join(W, "r6c.ref")
    open(capf, "wb").write(cap); open(reff, "wb").write(on)
    hc = subprocess.run([sys.executable, "-I", os.path.join(REPO, "test", "lib", "honestcut.py"), capf, "--from", reff], capture_output=True, text=True)
    say(hc.returncode == 0, "(R6c) capped default: " + (hc.stdout.strip().replace("\n", "; ") or hc.stderr.strip()[:300]))

# (R7) the tiny shape and MCP `for`
for lang in ("py", "go"):
    root = os.path.join(W, lang); task = FIX[lang][2]
    t = run([root, "--no-cache", "--for=" + task], "1", RIPWIRE_TINY_SHAPE_FORCE="1")
    tA = acts(t)
    say(b'shape="tiny"' in t[:t.index(b">")] and tA and tA[0][1] == oracle(tA[0][0]) and t.count(CLAUSE) == 1 and wellformed(t),
        "(R7) %s tiny shape: the copied act line keeps a derived Read= and its clause" % lang)
    m = mcp(root, {"task": task}, "1"); mA = acts(m)
    say(bool(mA) and mA[0][1] == oracle(mA[0][0]) and m.count(CLAUSE) == 1 and wellformed(m), "(R7) %s MCP `for`: derived Read= with its clause" % lang)
    m0 = mcp(root, {"task": task})
    say(bool(acts(m0)) and acts(m0)[0][1] is None and CLAUSE not in m0, "(R7) %s MCP `for` OFF: no Read=, no clause" % lang)

# (X) mutation controls
root = os.path.join(W, "py"); on = run([root, "--no-cache", "--for=" + FIX["py"][2], "--page-bytes=0"], "1", RIPWIRE_NO_CORE_LEGEND="1")
A = acts(on)
if not A or A[0][1] is None or b"|" not in A[0][1]:
    say(False, "(X) no Read= of >= 2 items to mutate")
else:
    h = A[0][1]; items = h.split(b"|")
    first = re.sub(rb"offset=(\d+)", lambda m: b"offset=%d" % (int(m.group(1)) + 1), items[0], count=1)
    lim = re.sub(rb"limit=(\d+)", lambda m: b"limit=%d" % (int(m.group(1)) - 1), items[0], count=1)
    k = on.find(CLAUSE)
    muts = {"moved offset": on.replace(h, b"|".join([first] + items[1:]), 1), "dropped item": on.replace(h, b"|".join(items[1:]), 1),
            "wrong limit": on.replace(h, b"|".join([lim] + items[1:]), 1), "dropped clause": on[:k] + on[on.index(b"-->", k) + 3:]}
    for name, mu in muts.items():
        res, _ = check(mu, "py/" + name, root)
        say(mu != on and not all(ok for ok, _ in res), "(X) mutation '%s' is caught" % name)
sys.exit(1 if bad else 0)
PY
[ $? -eq 0 ] || fail=1
if [ "$fail" -eq 0 ]; then echo "readhintcheck: all arms PASS"; else echo "readhintcheck: FAILED"; fi
exit "$fail"
