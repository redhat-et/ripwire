#!/usr/bin/env bash
# readnarrowacheck.sh — READ-NARROW-A (src/forreadnarrowswitch.h the switch + range log, src/forreadnarrow.h the writer;
# tmp/orch-1129/read-narrow/RESULT.md shape (a)): a <sigs> pointer row <t> (SIBLING-DEMOTE, DECL-TWIN, ONE-SIDE-REACH rewrite a <d> row
# as one) keeps that row's l= e=, so a reader can Read the range it names instead of the whole file. DECORATIONS NEVER DISPLACE
# CONTENT: the row is made as with the switch off and its range logged; the finished page gains the ranges (decoratePointers) in page
# order while it stays within its stated ceiling. Element form <t p= sym= l= e= r=/>; line form `P L-E SYMS` (a space before L:
# `P:L-E N` with no signature is a sigx short <d> line), defined by kRangedPointerClause right after the row-lines clause.
#
# SIX one-language trees (C, C++, Python, TypeScript, Rust, Go), each one file: the head parse_widget_config and 14 same-file siblings
# widget_config_variant_NN of four lines each, so SIBLING-DEMOTE prints the deep ones as pointers. Every arm runs the DEFAULT --for
# answer (rows as lines, sigx on) and reads it back through test/rowlines.py.
# ARMS
#   (P)  PREMISE (GATE-CONTRACT 7): the ranged pointer rows seen, per language and in all; FAIL on zero in any language
#   (A)  per language: every sigs <t> carries l= e=, l= is the start line --defs names for that symbol, e= the last line of its
#        --expand body; the raw answer holds the line `P L-E SYM` for each and the clause once, last before </ctx>
#   (L)  lossless: decode(answer) == the RIPWIRE_NO_ROWLINES=1 twin byte for byte (whole answer, --page-bytes=0)
#   (N)  NEGATIVE: rows that already carry a range are unchanged — the ON answer with l= e= taken off its <t> rows (and est_tokens=
#        aside, re-priced over the added bytes) is the RIPWIRE_READ_NARROW_A=0 answer byte for byte, element form, whole answer; and
#        the <d> rows with an e= (counted, FAIL on zero) are the same rows in both
#   (B)  BUDGET (decorations never displace content): under --token-budget=T, T halfway between the switched-off and the switched-on
#        price of the unshed answer, the page is the switched-off page at T but for its ranges, clause and est_tokens=; est_tokens=
#        <= T; its ranged pointers are the FIRST k of the n the unshed answer ranges, k < n (the lowest-ranked shed first). And a
#        budget at the switched-on answer's own est_tokens= returns it byte for byte (TOKEN-BUDGET-MONOTONE, invariant I1)
#   (O)  OFF (GATE-CONTRACT 1, the kill switch): RIPWIRE_READ_NARROW_A=0 has no ranged pointer and no clause, and differs from ON on
#        every tree (else the switch proves nothing); with RIPWIRE_BASE_BIN set (a binary without the lane), OFF == base byte for byte,
#        default page 1 and the whole answer (stdout + rc), else that comparison is reported SKIP (fire321 carries it per lane)
#   (D)  deterministic: two ON runs byte-identical
#   (X)  a served body is text: a Python head whose string spells `<sigs><![CDATA[`, a logged pointer line and the clause is served
#        as on disk, the real pointer is still ranged, and the page's own clause stands once outside CDATA (CodeRabbit #963)
#   (U)  test/rowlines.py unranged strips an element pointer's range but leaves one spelled inside a CDATA body
#   (M)  MCP `for` under budget_tokens (no graph subject): over budgets from the OFF to past the ON price, each answer is the OFF one
#        plus a page-order prefix of the ranges with est_tokens= <= T, and some T takes a strict non-empty prefix (CodeRabbit #963)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "readnarrowacheck: BIN=$BIN BASE=${RIPWIRE_BASE_BIN:-none}"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" readnarrowacheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
unset RIPWIRE_READ_NARROW_A RIPWIRE_NO_ROWLINES RIPWIRE_NO_SIGX RIPWIRE_NO_SIBLING_DEMOTE

python3 - "$ROOT" "$BIN" "$TMP" "${RIPWIRE_BASE_BIN:-}" <<'PY'
import json, os, re, subprocess, sys
root, binp, tmp, base = sys.argv[1:5]
sys.path.insert(0, root + "/test")
from rowlines import decode, in_cdata, unranged, RANGED_CLAUSE
fail = 0
def say(c, m):
    global fail
    print(("  PASS  " if c else "  FAIL  ") + m)
    if not c: fail = 1

N = 14
def variants(fn):
    return "".join(fn(i) for i in range(1, N + 1))
LANGS = {
    "c": ("widget.c", "int widget_config_reader(const char *path) {\n    return path != 0;\n}\n\nint parse_widget_config(const char *path) {\n    int data = widget_config_reader(path);\n    return data;\n}\n"
          + variants(lambda i: "\nint widget_config_variant_%02d(int x) {\n    int y = x;\n    return y;\n}\n" % i)),
    "cpp": ("widget.cpp", "int widget_config_reader(const char *path) {\n    return path != nullptr;\n}\n\nint parse_widget_config(const char *path) {\n    int data = widget_config_reader(path);\n    return data;\n}\n"
            + variants(lambda i: "\nint widget_config_variant_%02d(int x) {\n    int y = x;\n    return y;\n}\n" % i)),
    "py": ("widget.py", "def widget_config_reader(path):\n    return path\n\n\ndef parse_widget_config(path):\n    data = widget_config_reader(path)\n    return data\n"
           + variants(lambda i: "\n\ndef widget_config_variant_%02d(x):\n    y = x\n    return y\n" % i)),
    "ts": ("widget.ts", "export function widget_config_reader(path: string): string {\n  return path;\n}\n\nexport function parse_widget_config(path: string): string {\n  const data = widget_config_reader(path);\n  return data;\n}\n"
           + variants(lambda i: "\nexport function widget_config_variant_%02d(x: number): number {\n  const y = x;\n  return y;\n}\n" % i)),
    "rs": ("widget.rs", "pub fn widget_config_reader(path: &str) -> &str {\n    path\n}\n\npub fn parse_widget_config(path: &str) -> &str {\n    let data = widget_config_reader(path);\n    data\n}\n"
           + variants(lambda i: "\npub fn widget_config_variant_%02d(x: i32) -> i32 {\n    let y = x;\n    y\n}\n" % i)),
    "go": ("widget.go", "package widget\n\nfunc widget_config_reader(path string) string {\n\treturn path\n}\n\nfunc parse_widget_config(path string) string {\n\tdata := widget_config_reader(path)\n\treturn data\n}\n"
           + variants(lambda i: "\nfunc widget_config_variant_%02d(x int) int {\n\ty := x\n\treturn y\n}\n" % i)),
}
TASK = "--for=how does parse widget config work"

def run(tree, argv, env=None, binary=None):
    e = dict(os.environ); e.pop("RIPWIRE_READ_NARROW_A", None); e.pop("RIPWIRE_NO_ROWLINES", None); e.update(env or {})
    p = subprocess.run([binary or binp, tree] + argv, capture_output=True, env=e, timeout=300)
    return p.stdout, p.returncode

TROW = re.compile(rb'<t ([^<>]*?)/>')
ATTR = re.compile(rb'([a-z_]+)="([^"]*)"')
def sigs_of(b):
    m = re.search(rb'<sigs[ >].*?</sigs>', b, re.S)
    return m.group(0) if m else b""
def tparts(b):
    return [{k.decode(): v for k, v in ATTR.findall(m.group(1))} for m in TROW.finditer(sigs_of(b))]
def unrange(b):   # the <t> rows with l= e= taken off (rowlines.unranged: not text in a CDATA body), est_tokens= aside
    b = unranged(b)[0]
    return re.sub(rb' est_tokens="\d+"', b'', b)
EST = re.compile(rb'<ctx\b[^>]*? est_tokens="(\d+)"')
def est_of(b):
    m = EST.match(b); return int(m.group(1)) if m else -1
RANGED_HEAD = re.compile(rb'^\S+ \d+-\d+ \S')
def heads(b):   # each CDATA line's head (before its tab fields), in page order
    return [l.split(b"\t")[0] for l in re.split(rb"\n|<!\[CDATA\[|\]\]>", b)]
def plain(b):   # the page with READ-NARROW-A's decorations taken off: line ranges, element ranges, the clause, est_tokens=
    b = b.replace(RANGED_CLAUSE, b"")
    b = re.sub(rb"(?m)(^|<!\[CDATA\[)(\S+) \d+-\d+ (?=\S)", rb"\1\2 ", b)
    return unrange(b)
def ranged_drows(b):
    return [m.group(0) for m in re.finditer(rb'<d [^<>]*? e="\d+"[^<>]*?(?:/>|>.*?</d>)', sigs_of(b), re.S)]

seen_total = 0
for lang, (fname, src) in sorted(LANGS.items()):
    tree = os.path.join(tmp, lang); os.makedirs(tree)
    open(os.path.join(tree, fname), "w").write(src)
    whole = ["--page-bytes=0"]
    on, rc = run(tree, [TASK] + whole)
    on2, _ = run(tree, [TASK] + whole)
    dec = decode(on)
    ptrs = [t for t in tparts(dec) if "l" in t and "e" in t]
    bare = [t for t in tparts(dec) if not ("l" in t and "e" in t)]
    seen_total += len(ptrs)
    say(rc == 0 and len(ptrs) > 0, "(P) %s: %d ranged sigs pointer row(s) seen, %d without a range (rc=%d)" % (lang, len(ptrs), len(bare), rc))
    # (A) the range is the symbol's extent: l= per --defs, e= the last line of its --expand body
    bad = []
    rawlines = set(re.split(rb"\n|\t|<!\[CDATA\[|\]\]>", on))   # each CDATA line's head (a tab starts its k=v fields)
    for t in ptrs:
        sym = t["sym"].decode()
        defs, _ = run(tree, ["--defs=" + sym, "--legend=compact"])
        dm = re.findall(rb'<d n="[^"]*" t="[^"]*" p="([^"]*):(\d+)"', defs)
        exp, _ = run(tree, ["--expand=" + sym, "--legend=compact"])
        bm = re.search(rb'<b [^>]*?l="(\d+)"[^>]*><!\[CDATA\[(.*?)\]\]></b>', exp, re.S)
        want_l = dm[0][1].decode() if len(dm) == 1 else None
        want_e = str(int(bm.group(1)) + bm.group(2).rstrip(b"\n").count(b"\n")) if bm else None
        line = t["p"] + b" " + t["l"] + b"-" + t["e"] + b" " + t["sym"]
        if not (len(dm) == 1 and dm[0][0] == t["p"] and t["l"].decode() == want_l and t["e"].decode() == want_e and line in rawlines):
            bad.append("%s l=%s e=%s defs=%s expand_end=%s" % (sym, t["l"].decode(), t["e"].decode(), want_l, want_e))
    say(ptrs and not bad, "(A) %s: every ranged pointer's l-e is its --defs start and --expand end, and the raw answer holds `P L-E SYM` (%d checked)%s"
        % (lang, len(ptrs), "" if not bad else ": " + "; ".join(bad[:4])))
    say(on.count(RANGED_CLAUSE) == 1 and on.rstrip(b"\n").endswith(RANGED_CLAUSE + b"</ctx>"), "(A) %s: the ranged-pointer clause once, last before </ctx>" % lang)
    say(not bare, "(A) %s: no sigs pointer row without a range (%s)" % (lang, ",".join(t.get("sym", b"").decode() for t in bare[:4])))
    # (L) lossless against the element-form twin
    twin, _ = run(tree, [TASK] + whole, {"RIPWIRE_NO_ROWLINES": "1"})
    say(dec == twin, "(L) %s: decode(answer) == RIPWIRE_NO_ROWLINES=1 twin, byte for byte" % lang)
    # (N) negative: everything but the pointers' ranges is the switched-off answer
    offel, _ = run(tree, [TASK] + whole, {"RIPWIRE_NO_ROWLINES": "1", "RIPWIRE_READ_NARROW_A": "0"})
    say(unrange(twin) == unrange(offel), "(N) %s: ON minus the pointers' l= e= (est_tokens= aside) == RIPWIRE_READ_NARROW_A=0, element form" % lang)
    dr_on, dr_off = ranged_drows(twin), ranged_drows(offel)
    say(len(dr_on) > 0 and dr_on == dr_off, "(N) %s: the %d sigs <d> rows that already carry e= are unchanged" % (lang, len(dr_on)))
    # (B) under a token budget: the switched-off page plus ranges, a page-order prefix of them, within the budget
    big, _ = run(tree, [TASK, "--token-budget=100000"])
    offbig, _ = run(tree, [TASK, "--token-budget=100000"], {"RIPWIRE_READ_NARROW_A": "0"})
    est_on, est_off = est_of(big), est_of(offbig)
    order = [h for h in heads(big) if RANGED_HEAD.match(h)]
    T = (est_on + est_off) // 2
    mid, midrc = run(tree, [TASK, "--token-budget=%d" % T])
    offmid, offmidrc = run(tree, [TASK, "--token-budget=%d" % T], {"RIPWIRE_READ_NARROW_A": "0"})
    got = [h for h in heads(mid) if RANGED_HEAD.match(h)]
    say(midrc == 0 and offmidrc == 0 and len(order) >= 2 and est_off < T < est_on and plain(mid) == plain(offmid) and 0 <= est_of(mid) <= T
        and got == order[:len(got)] and len(got) < len(order),
        "(B) %s: --token-budget=%d (OFF %d, ON %d): the OFF page plus %d of %d ranges, the first in page order, est_tokens=%d <= budget (rc %d/%d)"
        % (lang, T, est_off, est_on, len(got), len(order), est_of(mid), midrc, offmidrc))
    at, _ = run(tree, [TASK, "--token-budget=%d" % est_on])
    say(at == big, "(B) %s: --token-budget=%d (the ON answer's est_tokens=) returns that answer byte for byte" % (lang, est_on))
    # (O) OFF: no range, no clause, and the switch moves bytes
    off, offrc = run(tree, [TASK] + whole, {"RIPWIRE_READ_NARROW_A": "0"})
    offptr = [t for t in tparts(decode(off)) if "l" in t]
    say(offrc == 0 and not offptr and RANGED_CLAUSE not in off and off != on,
        "(O) %s: RIPWIRE_READ_NARROW_A=0 has no ranged pointer (%d) and no clause, and differs from ON" % (lang, len(offptr)))
    if base:
        for argv in ([TASK], [TASK] + whole):
            b, brc = run(tree, argv, binary=base)
            o, orc = run(tree, argv, {"RIPWIRE_READ_NARROW_A": "0"})
            say((o, orc) == (b, brc), "(O) %s %s: RIPWIRE_READ_NARROW_A=0 == base binary, byte for byte (rc %d/%d)" % (lang, " ".join(argv[1:]) or "page 1", orc, brc))
    else:
        print("  SKIP  (O) %s: OFF == base (set RIPWIRE_BASE_BIN to a binary without READ-NARROW-A)" % lang)
    say(on == on2, "(D) %s: two ON runs byte-identical" % lang)

say(seen_total > 0, "(P) premise: %d ranged pointer rows seen over %d languages" % (seen_total, len(LANGS)))

# (X) a served body is text: one that spells a <sigs> CDATA with a logged pointer line, and the ranged-pointer clause itself
#     (forreadnarrow.h's own source does), is served as on disk, and the page still writes its own clause (outside CDATA, once)
xtree = os.path.join(tmp, "xbody"); os.makedirs(xtree)
xsrc = LANGS["py"][1].replace("    data = widget_config_reader(path)\n",
                              '    data = widget_config_reader(path)\n    note = """<sigs><![CDATA[\nwidget.py widget_config_variant_14\n%s"""\n'
                              % RANGED_CLAUSE.decode())
open(os.path.join(xtree, "widget.py"), "w").write(xsrc)
xon, xrc = run(xtree, [TASK, "--page-bytes=0"])
xbody = re.search(rb'<b [^>]*n="parse_widget_config"><!\[CDATA\[(.*?)\]\]></b>', xon, re.S)
xwant = re.search(r"def parse_widget_config\(path\):.*?return data", xsrc, re.S).group(0).encode()
xclauses = [i for i in (m.start() for m in re.finditer(re.escape(RANGED_CLAUSE), xon)) if not in_cdata(xon, i)]
xranged = re.search(rb"\nwidget\.py \d+-\d+ widget_config_variant_14\]\]></sigs>", xon)
say(xrc == 0 and xbody is not None and xranged is not None and xbody.group(1) == xwant and len(xclauses) == 1,
    "(X) a served body spelling a <sigs> CDATA pointer line and the clause is served as on disk (%s), the real pointer is ranged (%s), "
    "the clause once outside CDATA (%d) (rc %d)" % ("same" if xbody is not None and xbody.group(1) == xwant else "body changed or missing",
                                                    xranged is not None, len(xclauses), xrc))

# (U) rowlines.unranged (the gates' range stripper) leaves a pointer spelled inside a CDATA body as it is
ub, um = unranged(b'<b><![CDATA[<t p="a.py" sym="f" l="1" e="2"/>]]></b><t p="a.py" sym="f" l="3" e="4"/>')
say(ub == b'<b><![CDATA[<t p="a.py" sym="f" l="1" e="2"/>]]></b><t p="a.py" sym="f"/>' and um == {(b"a.py", b"f"): (b"3", b"4")},
    "(U) unranged strips the element pointer's range and keeps the one spelled in a CDATA body (%r)" % (um,))

# (M) MCP `for` under budget_tokens (no graph subject): the ranges stay within the budget as on the CLI (B): est_tokens= plus the held
#     blocks' price (forHeldBlocksPrice). Budgets T from the switched-off price up past the switched-on one, in one server per
#     switch: every answer is the OFF answer at T plus a page-order prefix of the ranges, est_tokens= <= T, and some T takes a strict
#     non-empty prefix. RIPWIRE_FOR_ENDLINES=always so e= (and with it the logged ranges) rides under a budget below the default share
def mcp_for(tree, calls, env=None):
    e = dict(os.environ); e.pop("RIPWIRE_READ_NARROW_A", None); e.update(env or {})
    req = [{"jsonrpc": "2.0", "id": 0, "method": "initialize"}]
    req += [{"jsonrpc": "2.0", "id": i, "method": "tools/call", "params": {"name": "for", "arguments": a}} for i, a in enumerate(calls, 1)]
    p = subprocess.run([binp, tree, "--mcp"], input="".join(json.dumps(r) + "\n" for r in req).encode(), capture_output=True, env=e, timeout=600)
    got = {}
    for l in p.stdout.decode("utf8", "replace").splitlines():
        try: r = json.loads(l)
        except ValueError: continue
        if isinstance(r.get("id"), int) and r["id"] > 0:
            got[r["id"]] = "".join(c.get("text", "") for c in r.get("result", {}).get("content", [])).encode("utf8")
    return [got.get(i, b"") for i in range(1, len(calls) + 1)]
EL = {"RIPWIRE_FOR_ENDLINES": "always"}
MOFF = dict(EL, RIPWIRE_READ_NARROW_A="0")
mtree = os.path.join(tmp, "py"); mtask = TASK[len("--for="):]
mest = lambda b: est_of(b) if est_of(b) >= 0 else -1
mbig, = mcp_for(mtree, [{"task": mtask, "budget_tokens": 100000}], EL)
moffbig, = mcp_for(mtree, [{"task": mtask, "budget_tokens": 100000}], MOFF)
morder = [h for h in heads(mbig) if RANGED_HEAD.match(h)]
mranged = lambda b: [h for h in heads(b) if RANGED_HEAD.match(h)]
MTS = list(range(max(mest(moffbig), 0), mest(mbig) + 400, 5))
mon = mcp_for(mtree, [{"task": mtask, "budget_tokens": t} for t in MTS], EL)
moff = mcp_for(mtree, [{"task": mtask, "budget_tokens": t} for t in MTS], MOFF)
mbad = ["T=%d est=%d k=%d" % (t, mest(m), len(mranged(m))) for t, m, mo in zip(MTS, mon, moff)
        if not (0 <= mest(m) <= t and plain(m) == plain(mo) and mranged(m) == morder[:len(mranged(m))])]
mpart = [t for t, m in zip(MTS, mon) if 0 < len(mranged(m)) < len(morder)]
say(len(morder) >= 2 and len(MTS) > 0 and not mbad and len(mpart) > 0,
    "(M) MCP for budget_tokens=T over %d budgets in [%d, %d] (OFF %d, ON %d unbudgeted): each the OFF answer plus a page-order prefix of "
    "the %d ranges, est_tokens= <= T; %d take a strict non-empty prefix (first T=%s)%s"
    % (len(MTS), MTS[0] if MTS else -1, MTS[-1] if MTS else -1, mest(moffbig), mest(mbig), len(morder), len(mpart),
       mpart[0] if mpart else "none", "" if not mbad else ": " + "; ".join(mbad[:4])))
sys.exit(fail)
PY
rc=$?
[ "$rc" -eq 0 ] && echo "readnarrowacheck: PASS" || echo "readnarrowacheck: FAIL"
exit "$rc"
