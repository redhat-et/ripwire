#!/usr/bin/env bash
# impactptrcheck.sh — IMPACT-POINTER-TAIL (src/impactptrswitch.h, impactptrrows.h rw::impactptr::pointerRowsXml): on a CUT --impact window
# (XML, no --limit spelled) rows 1-10 stay full <s> rows and the rest of the window is one <t p=FILE sym=name:L,…/> row per file,
# naming every row it replaces. No file and no function name leaves the page; the root, the <files> rollup and stop= do not move.
# Every arm is NEW: red on a binary without the pointer rows (no <t> row on a cut window).
# ARMS (each counts what it saw and FAILS on zero)
#   (O)  OFF: RIPWIRE_IMPACT_PTR=0 prints no <t> row and every window row as <s>; ON == OFF byte for byte where the rule does not apply
#        (an uncut answer, a spelled --limit, --json, --format=columnar, --legend=full on an uncut answer); ON != OFF on every cut page.
#        With RIPWIRE_BASE_BIN (the pre-change binary) OFF == BASE's default answer byte for byte, every case, both legend postures.
#   (F)  FULL HEAD: ON's root open tag (less its rows_next=, and with shown="10" next_offset="10" where OFF says 40), <def>/<files>
#        block and first 10 <s> rows are OFF's, byte for byte.
#   (W)  OFFSET WALK: from page 1, following next_offset= with --offset=K pages (no --limit) rebuilds OFF's whole row list
#        (--limit=2000), every row as an <s> row, in order; every --offset page is unfolded and byte-identical to OFF's page.
#   (N)  NO ITEM LOST: the (name, file, line) of OFF's rows 11-40 equal the expanded <t> rows of ON, in order per file; every file of
#        OFF's rows is on ON's page; one <t> row per file, files in first-row order.
#   (R1) A cut page carries the same all_next= as OFF (present on every cut page); its next= continues its own rows (IMPACT-NEXT).
#   (NX) IMPACT-NEXT (PAGE1-AUDIT lane 5): pasting a cut page's next= raw, page after page, walks the whole reach once, in order (default
#        and --limit=15), and the last page ends the chain; an uncut answer keeps next=--safe-delete. RED on b9ee05807 (next= was
#        --safe-delete on every page). The MCP twin's next= equals the CLI's.
#   (RN) ROWS_NEXT: a page with <t> rows carries rows_next=, OFF and a page without <t> rows none; pasting its RAW text (shlex, no
#        entity decoding) serves exactly the rows the <t> rows name, in window order, as <s> rows and no <t> row (page 1 only: an
#        --offset page carries no <t> row and no rows_next=). The full legend's clause names all_next= exactly when it rides.
#   (RS) rows_next= keeps the crawl-scope flags (here --exclude) a cut page was asked with (CodeRabbit #1009 #6).
#   (R2) stop= on ON equals stop= on OFF on every page, through lookupstop.h kStopRules; stop pages on cut windows are counted (FAIL on 0).
#   (WS) WRONG-STOP: on every ON stop page, every file the whole reach holds within the claim (every file; or d<=K for covered_d=K),
#        read from --limit=2000 --exploratory-stop=off, is named on the page. 0 wrong.
#   (L)  LEGEND: the default compact legend carries the <t p= sym=> reading exactly when a <t> row rides; --legend=full the clause;
#        every answer is well formed (xmllint).
#   (M)  MCP TWIN: the MCP `impact` tool serves the same <t> rows (one renderer, impactptrrows.h) and the same full-legend clause on a
#        cut window, and none under RIPWIRE_IMPACT_PTR=0 or with a `limit` argument.
#   (D)  determinism: two ON runs are byte-identical.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "impactptrcheck: python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "impactptrcheck: xmllint required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "impactptrcheck: BIN=$BIN${RIPWIRE_BASE_BIN:+ BASE=$RIPWIRE_BASE_BIN}"
fail=0
python3 -I - "$BIN" "$WORK" "${RIPWIRE_BASE_BIN:-}" <<'PY' || fail=1
import os, re, shlex, subprocess, sys
BIN, WORK, BASE = sys.argv[1], sys.argv[2], sys.argv[3]
bad = [0]
seen = {"nx": 0, "nx_last": 0, "cut": 0, "uncut": 0, "stop": 0, "ws": 0, "names": 0, "files": 0, "base": 0, "mcp": 0, "rows_next": 0, "rows_scope": 0, "legend_all": 0, "walk": 0}
def ok(m): print("  PASS  " + m)
def no(m): print("  FAIL  " + m); bad[0] = 1

def fixture(name, files):
    d = os.path.join(WORK, name)
    for p, t in files.items():
        f = os.path.join(d, p); os.makedirs(os.path.dirname(f), exist_ok=True)
        open(f, "w").write(t)
    return d

def run(repo, argv, off=False, binary=None):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    os.makedirs(env["TMPDIR"], exist_ok=True); os.makedirs(env["HOME"], exist_ok=True)
    if off: env["RIPWIRE_IMPACT_PTR"] = "0"
    p = subprocess.run([binary or BIN, repo, "--no-cache"] + list(argv), cwd=repo, env=env, capture_output=True, stdin=subprocess.DEVNULL, timeout=300)
    return p.stdout.decode("utf8", "replace")

def mcp(repo, sym, off=False, limit=None):
    import json
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(HOME=os.path.join(WORK, "home"), TMPDIR=os.path.join(WORK, "tmp") + "/")
    if off: env["RIPWIRE_IMPACT_PTR"] = "0"
    args = {"path": repo, "symbol": sym, "legend": "full"}
    if limit: args["limit"] = limit
    req = '{"jsonrpc":"2.0","id":1,"method":"initialize"}\n' + json.dumps({"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "impact", "arguments": args}}) + "\n"
    p = subprocess.run([BIN, "--mcp"], input=req.encode(), env=env, capture_output=True, timeout=300)
    r = json.loads(p.stdout.decode("utf8", "replace").strip().splitlines()[-1])
    return r["result"]["content"][0]["text"] if "result" in r else ""

def attr(tag, name):
    m = re.search(r'\s' + name + r'="([^"]*)"', tag or "")
    return m.group(1) if m else None
def body(doc):
    i = doc.find("<impact ")
    return doc[i:] if i >= 0 else ""
def root_open(doc):
    b = body(doc); return b[:b.find(">") + 1]
def nonext(doc):   # the document less its root next= (IMPACT-NEXT moves only that value)
    ro = root_open(doc); return doc.replace(ro, re.sub(r' next="[^"]*"', "", ro, count=1), 1) if ro else doc
def srows(doc): return re.findall(r'<s t="[^"]*" n="[^"]*" p="[^"]*"[^>]*/>', body(doc))
def trows(doc): return re.findall(r'<t p="([^"]*)" sym="([^"]*)"/>', body(doc))
def unesc(s): return s.replace("&lt;", "<").replace("&gt;", ">").replace("&quot;", '"').replace("&apos;", "'").replace("&amp;", "&")
def srow_item(r):
    n = unesc(re.search(r' n="([^"]*)"', r).group(1)); p = re.search(r' p="([^"]*)"', r).group(1)
    f, l = p.rsplit(":", 1); return (n, unesc(f), l)
def expand(ts):
    out = []
    for p, sym in ts:
        for one in unesc(sym).split(","):
            n, l = one.rsplit(":", 1); out.append((n, unesc(p), l))
    return out
def wellformed(doc):
    p = subprocess.run(["xmllint", "--noout", "-"], input=doc.encode(), capture_output=True)
    return p.returncode == 0
def named_files(doc):
    b = body(doc)
    return set(unesc(p.rsplit(":", 1)[0]) for p in re.findall(r'<s [^>]*\bp="([^"]*)"', b)) | set(unesc(p) for p, _ in trows(doc)) \
         | set(unesc(p) for p in re.findall(r'<rf p="([^"]*)"', b))

# FIXTURES. band: 3 direct-caller files + 30 second-hop files (66 rows: cut window AND cut rollup -> covered_d=1 band stop).
# wide: 5 files of 10 direct callers each (50 rows, 6 files: cut window, whole rollup -> the every-file stop).
# py: a Python class hierarchy (Owner.name member rows) with 45 callers over 9 files, tests among them.
# small: 3 callers (uncut).
def band():
    f = {"t.c": "int band_tgt(int x)\n{\n    return x + 1;\n}\n"}
    for i in range(3):
        f["d%02d.c" % i] = "int band_tgt(int x);\nint near_%02d(void)\n{\n    return band_tgt(%d);\n}\n" % (i, i)
    for j in range(30):
        k = j % 3
        f["s%02d.c" % j] = ("int near_%02d(void);\nint far_%02d_a(void)\n{\n    return near_%02d();\n}\nint far_%02d_b(void)\n{\n    return near_%02d() + 1;\n}\n"
                            % (k, j, k, j, k))
    return f
def wide():
    f = {"t.c": "int wide_tgt(int x)\n{\n    return x * 2;\n}\n"}
    for i in range(5):
        f["w%d.c" % i] = "int wide_tgt(int x);\n" + "".join("int w%d_c%d(void)\n{\n    return wide_tgt(%d);\n}\n" % (i, j, j) for j in range(10))
    return f
def py():
    f = {"core.py": "class Store:\n    def put(self, k):\n        return k\n"}
    for i in range(9):
        cls = "".join("    def m%d(self, s):\n        return s.put(%d)\n" % (j, j) for j in range(5))
        f[("tests/test_u%d.py" if i >= 6 else "pkg/u%d.py") % i] = "from core import Store\nclass User%d:\n%s" % (i, cls)
    return f
def small():
    return {"t.c": "int small_tgt(int x)\n{\n    return x;\n}\n",
            "a.c": "int small_tgt(int x);\nint a1(void)\n{\n    return small_tgt(1);\n}\nint a2(void)\n{\n    return a1();\n}\n"}

CASES = [("band", band(), "band_tgt"), ("wide", wide(), "wide_tgt"), ("py", py(), "Store.put"), ("small", small(), "small_tgt")]
for name, files, sym in CASES:
    r = fixture(name, files)
    on, off = run(r, ["--impact=" + sym]), run(r, ["--impact=" + sym], off=True)
    ro = root_open(off)
    if not ro:
        no("(%s) no <impact> answer: %s" % (name, off[:200])); continue
    cut = attr(ro, "has_more") == "1"
    for lab, doc in (("ON", on), ("OFF", off)):
        if not wellformed(doc): no("(L) %s %s: not well formed" % (name, lab))
    if run(r, ["--impact=" + sym]) != on: no("(D) %s: two ON runs differ" % name)
    if BASE:
        for argv in (["--impact=" + sym], ["--impact=" + sym, "--legend=full"]):
            # IMPACT-NEXT moved a cut page's root next= (the --offset page, not --safe-delete): compared apart in (NX)
            if nonext(run(r, argv, off=True)) == nonext(run(r, argv, binary=BASE)): seen["base"] += 1
            else: no("(O) %s %s: OFF != BASE_BIN byte for byte" % (name, " ".join(argv)))
    if trows(off): no("(O) %s: OFF prints <t> rows" % name)
    # ON == OFF where the rule does not apply
    for argv in (["--limit=40"], ["--json"], ["--format=columnar"]) + ((["--legend=full"],) if not cut else ()):
        a = ["--impact=" + sym] + argv
        if run(r, a) != run(r, a, off=True): no("(O) %s %s: ON != OFF where the rule does not apply" % (name, " ".join(argv)))
    if not cut:
        seen["uncut"] += 1
        if (attr(ro, "next") or "").startswith("--safe-delete="): ok("(NX) %s: uncut answer keeps next=%s" % (name, attr(ro, "next")))
        else: no("(NX) %s: uncut answer's next= is %r, not the safe-delete read" % (name, attr(ro, "next")))
        if on == off: ok("(O) %s: uncut answer, ON == OFF byte for byte" % name)
        else: no("(O) %s: uncut answer differs ON vs OFF" % name)
        continue
    seen["cut"] += 1
    if on == off: no("(O) %s: cut page, the switch changed nothing" % name); continue
    # (F)
    so, sn = srows(off), srows(on)
    b_on, b_off = body(on), body(off)
    head_off = b_off[:b_off.find(so[0])] if so else ""
    ro_on = re.sub(r' (rows_)?next="[^"]*"', "", root_open(on)).replace(' shown="10" ', ' shown="40" ').replace(' next_offset="10" ', ' next_offset="40" ')
    ro = re.sub(r' next="[^"]*"', "", ro, count=1)   # IMPACT-NEXT: each next= is its own page's continuation, checked in (R1)/(NX)
    if attr(root_open(on), "shown") != "10" or attr(root_open(on), "next_offset") != "10": no("(F) %s: folded page 1 says shown=%s next_offset=%s, not 10" % (name, attr(root_open(on), "shown"), attr(root_open(on), "next_offset")))
    if ro_on == ro and b_on[len(root_open(on)):].startswith(head_off[len(root_open(off)):]) and sn == so[:10] and len(so) == 40:
        ok("(F) %s: root, rollup and the first 10 <s> rows are OFF's byte for byte (OFF shows %d rows)" % (name, len(so)))
    else:
        no("(F) %s: head differs (ON %d s rows, OFF %d)" % (name, len(sn), len(so)))
    # (N)
    want = [srow_item(x) for x in so[10:]]
    got = expand(trows(on))
    order = []
    for n, f, l in want:
        if f not in order: order.append(f)
    by_file = [x for f in order for x in want if x[1] == f]
    tfiles = [unesc(p) for p, _ in trows(on)]
    if got == by_file and tfiles == order and len(set(tfiles)) == len(tfiles) and want:
        seen["names"] += len(want); ok("(N) %s: rows 11-40's %d names, every one as name:L, in %d <t> rows (one per file, first-row order)" % (name, len(want), len(order)))
    else:
        no("(N) %s: pointer rows %s != OFF rows 11-40 %s" % (name, got[:6], by_file[:6]))
    offfiles = set(x[1] for x in map(srow_item, so))
    lost = offfiles - named_files(on)
    if offfiles and not lost: seen["files"] += len(offfiles); ok("(N) %s: all %d files of OFF's rows are on ON's page" % (name, len(offfiles)))
    else: no("(N) %s: files lost %s" % (name, sorted(lost)))
    # (R1) IMPACT-NEXT: each cut page's next= is its own --offset continuation (ON past its 10 full rows, OFF past its 40)
    ro_full = root_open(off)
    if attr(root_open(on), "all_next") and attr(root_open(on), "all_next") == attr(ro_full, "all_next") \
       and attr(root_open(on), "next") == "--impact=%s --offset=10" % sym and attr(ro_full, "next") == "--impact=%s --offset=40" % sym:
        ok("(R1) %s: cut page carries all_next=%s as OFF, and next= continues its own rows (ON --offset=10, OFF --offset=40)" % (name, attr(root_open(on), "all_next")))
    else: no("(R1) %s: next=/all_next= wrong: ON next=%r OFF next=%r" % (name, attr(root_open(on), "next"), attr(ro_full, "next")))
    # (NX) IMPACT-NEXT (PAGE1-AUDIT lane 5): pasting next= raw, page after page, walks the whole reach once and in order, at the
    # default page and at --limit=15; the last page's next= is no --offset call. RED on b9ee05807: page 1's next= is --safe-delete.
    whole_nx = [srow_item(x) for x in srows(run(r, ["--impact=" + sym, "--limit=2000"], off=True))]
    for extra in ([], ["--limit=15"]):
        doc = run(r, ["--impact=" + sym] + extra); walked = [srow_item(x) for x in srows(doc)]; pages = 1
        while pages < 200:
            nx = attr(root_open(doc), "next") or ""
            if "--offset=" not in nx: break
            doc = run(r, shlex.split(unesc(nx))); pages += 1
            walked += [srow_item(x) for x in srows(doc)]
        last_ok = attr(root_open(doc), "has_more") == "0" and "--offset=" not in (attr(root_open(doc), "next") or "")
        if walked == whole_nx and pages > 1 and last_ok:
            seen["nx"] += 1; seen["nx_last"] += 1
            ok("(NX) %s %s: next= pasted raw walks all %d rows in %d pages, in order; the last page ends the chain" % (name, " ".join(extra) or "default", len(whole_nx), pages))
        else: no("(NX) %s %s: the next= chain gave %d rows of %d in %d pages (last page ends chain: %s; page-1 next=%r)" % (name, " ".join(extra) or "default", len(walked), len(whole_nx), pages, last_ok, attr(root_open(run(r, ["--impact=" + sym] + extra)), "next")))
    # (W): the offset walk from page 1 rebuilds every row as an <s> row (forroutepagecheck L1 / dccolumnarcheck P2's check)
    whole_rows = [srow_item(x) for x in srows(run(r, ["--impact=" + sym, "--limit=2000"], off=True))]
    walked, doc, hops, unfolded = [srow_item(x) for x in srows(on)], on, 0, True
    while attr(root_open(doc), "has_more") == "1" and hops < 100:
        k = attr(root_open(doc), "next_offset"); hops += 1
        doc = run(r, ["--impact=" + sym, "--offset=" + k])
        if trows(doc) or doc != run(r, ["--impact=" + sym, "--offset=" + k], off=True): unfolded = False
        walked += [srow_item(x) for x in srows(doc)]
    if walked == whole_rows and whole_rows and unfolded:
        seen["walk"] += 1; ok("(W) %s: the --offset walk from page 1 (%d calls) rebuilds all %d rows as <s> rows, in order; every --offset page == OFF" % (name, hops + 1, len(whole_rows)))
    else: no("(W) %s: the offset walk gave %d rows of %d in %d calls%s" % (name, len(walked), len(whole_rows), hops + 1, "" if unfolded else "; an --offset page is folded or differs from OFF"))
    # (RN): page 1, then the last --offset page of the same reach
    for pg, argv in ((on, ["--impact=" + sym]), (None, ["--impact=" + sym, "--offset=%d" % (40 * ((int(attr(ro, "total") or attr(ro, "reaches")) - 1) // 40))])):
        doc = pg if pg is not None else run(r, argv)
        rt = root_open(doc); raw = re.search(r' rows_next="([^"]*)"', rt)
        if not trows(doc):
            if raw: no("(RN) %s %s: rows_next= without a <t> row" % (name, " ".join(argv)))
            continue
        if not raw: no("(RN) %s %s: <t> rows but no rows_next=" % (name, " ".join(argv))); continue
        served = run(r, shlex.split(raw.group(1)))
        want_rn = expand(trows(doc)); got_rn = [srow_item(x) for x in srows(served)]
        # in WINDOW order (CodeRabbit #1009 #18: sorting both lists passed a reversed window): the <t>-named rows as OFF's whole
        # rank-ordered list holds them; the <t> rows themselves are grouped by file, so their own order is not the window's
        want_set = set(want_rn); want_order = [x for x in whole_rows if x in want_set]
        if "&" not in raw.group(1) and not trows(served) and got_rn == want_order and sorted(got_rn) == sorted(want_rn) and len(got_rn) == len(want_rn):
            seen["rows_next"] += 1; ok("(RN) %s %s: rows_next=%r pasted raw serves the %d <t>-named rows as <s> rows" % (name, " ".join(argv), raw.group(1), len(got_rn)))
        else: no("(RN) %s %s: rows_next=%r served %d s / %d t rows, want the %d named" % (name, " ".join(argv), raw.group(1), len(got_rn), len(trows(served)), len(want_rn)))
        fl = run(r, argv + ["--legend=full"]); has_all = attr(root_open(fl), "all_next") is not None
        if ("all_next= lists the whole reach in columnar form" in fl[:fl.find("<impact ")]) == has_all: seen["legend_all"] += 1
        else: no("(RN) %s %s: the clause's all_next= half %s but the root %s all_next=" % (name, " ".join(argv), "rides" if not has_all else "is missing", "carries" if has_all else "lacks"))
    # (RS) CodeRabbit #1009 #6: rows_next= replays the crawl-scope flags (crawlScopeFlags), as next= does: under --exclude it names the
    # same --exclude, so a pasted rows_next= indexes the same files. Red on d0d7aabfa (rows_next= was --impact --limit --offset only).
    # (an --exclude that matches no file keeps the page cut; --ignore-tests could drop the rows that cut it)
    sc = run(r, ["--impact=" + sym, "--exclude=zz_cr1009_none"]); rs = re.search(r' rows_next="([^"]*)"', root_open(sc))
    if rs and "--exclude=zz_cr1009_none" in rs.group(1) and trows(sc) == trows(on):
        seen["rows_scope"] += 1; ok("(RS) %s: rows_next=%r keeps --exclude" % (name, rs.group(1)))
    else: no("(RS) %s: rows_next= under --exclude is %r" % (name, rs.group(1) if rs else None))
    if re.search(r' rows_next="', root_open(off)): no("(RN) %s: OFF carries rows_next=" % name)
    # (R2)
    st_on, st_off = attr(root_open(on), "stop"), attr(ro, "stop")
    if st_on == st_off:
        ok("(R2) %s: stop= unchanged (%s)" % (name, (st_on or "none")[:70]))
        if st_on: seen["stop"] += 1
    else: no("(R2) %s: stop= ON %s != OFF %s" % (name, st_on, st_off))
    # (WS)
    if st_on:
        whole = run(r, ["--impact=" + sym, "--limit=2000", "--exploratory-stop=off"])
        dd, depth = {}, None
        for s in srows(whole):
            d = attr(s, "d"); depth = int(d) if d else depth
            n, f, l = srow_item(s); dd[f] = min(dd.get(f, 99), depth)
        k = attr(re.search(r"<files [^>]*>", body(on)).group(0), "covered_d") if "<files " in body(on) else None
        need = set(f for f, d in dd.items() if k is None or d <= int(k))
        miss = need - named_files(on)
        seen["ws"] += 1
        if need and not miss: ok("(WS) %s: stop page names all %d files the claim covers (d<=%s)" % (name, len(need), k or "any"))
        else: no("(WS) %s: WRONG-STOP: %d files of the claim missing: %s" % (name, len(miss), sorted(miss)[:5]))
    # (L)
    leg = on[:on.find("<impact ")]
    if "<t p= sym=>" in leg and "<t p= sym=>" not in off[:off.find("<impact ")]: ok("(L) %s: compact legend carries the <t p= sym=> reading, OFF does not" % name)
    else: no("(L) %s: compact legend reading missing (or on OFF)" % name)
    full = run(r, ["--impact=" + sym, "--legend=full"]); fulloff = run(r, ["--impact=" + sym, "--legend=full"], off=True)
    if "<t p= sym=>: past the first 10 rows" in full and "<t p= sym=>" not in fulloff and trows(full) == trows(on) and wellformed(full):
        ok("(L) %s: --legend=full carries the clause and the same <t> rows" % name)
    else: no("(L) %s: --legend=full clause or rows wrong" % name)
    # (M)
    m_on, m_off, m_lim = mcp(r, sym), mcp(r, sym, off=True), mcp(r, sym, limit=40)
    if trows(m_on) == trows(on) and attr(root_open(m_on), "rows_next") == attr(root_open(on), "rows_next") and attr(root_open(m_on), "next") == attr(root_open(on), "next") and "<t p= sym=>: past the first 10 rows" in m_on and not trows(m_off) and not trows(m_lim) and len(srows(m_off)) == 40:
        seen["mcp"] += 1; ok("(M) %s: MCP impact serves the same %d <t> rows and the clause; none when off or limit=40" % (name, len(trows(on))))
    else: no("(M) %s: MCP <t> rows %d vs CLI %d (off %d, limit %d)" % (name, len(trows(m_on)), len(trows(on)), len(trows(m_off)), len(trows(m_lim))))

for k, need in (("nx", 6), ("nx_last", 6), ("mcp", 3), ("cut", 3), ("rows_next", 3), ("rows_scope", 3), ("legend_all", 3), ("walk", 3), ("uncut", 1), ("stop", 2), ("ws", 2), ("names", 60), ("files", 30)):
    if seen[k] < need: no("premise: %s seen %d < %d" % (k, seen[k], need))
print("  counts: " + " ".join("%s=%d" % kv for kv in seen.items()) + ("" if BASE else "  (no RIPWIRE_BASE_BIN: the OFF == BASE arm SKIPPED)"))
sys.exit(1 if bad[0] else 0)
PY
[ $fail -eq 0 ] && echo "impactptrcheck: PASS" || { echo "impactptrcheck: FAIL"; exit 1; }
