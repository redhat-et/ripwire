#!/usr/bin/env bash
# inlinecapcheck.sh — X2 INLINE-GUARD 3a SPILL: with stdout not a terminal, page 1 of a paged --for answer is at most
# RIPWIRE_INLINE_CAP_BYTES (default 28,000) bytes, legend included; the rows that no longer fit open page 2. No row is lost.
#
#   test/inlinecapcheck.sh [BIN]     # BIN defaults to $RIPWIRE_BIN, then build/ripwire; BASE_BIN= adds the [N] arms
#
# WHY. Claude Code's Bash tool shows a result inline up to about 30,000 characters; past that the agent gets a file path and a
# 2,000-character preview (src/outputceiling.h). MEASURED in L4 (X2 census, tmp/orch-1202/phasex-x2d spill.out): 12 of 25
# `--for … --legend=full` answers reached the agent as that preview. --legend=full is legend-first and UNPAGED (AF1), so its whole
# prose legend and every row came in one answer: 25,814-48,644 B on 13 of 15 measured questions (tmux, textual, hono, ripwire).
#
# THE RULE (src/verbs_for.h runForLensFullCapped, src/forpages.h inlineCapPlan, src/outputceiling.h inlineCapBytes): with stdout not
# a terminal, a --legend=full answer over the cap is served as its answer-first PAGED form — rows, then the whole full legend on
# page 1 within the cap, the rest one next= away (`--legend=full --page-bytes=12000:2`). Any paged --for page 1 over the cap is re-cut
# at the last row cut that fits. An answer within the cap, an explicit --page-bytes size, --token-budget, RIPWIRE_INLINE_CAP_BYTES=0
# and a terminal stdout serve today's bytes.
#
# Arm classes: [P] a NEW bar — RED on the parent build; [C] holds on every binary; [N] must NOT change (needs BASE_BIN).
# Every arm counts what it checked and FAILS on zero.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
BASE="${BASE_BIN:-}"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN"; exit 1; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" inlinecapcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "inlinecapcheck: python3 required"; exit 2; }
DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
echo "inlinecapcheck: BIN=$BIN${BASE:+ BASE_BIN=$BASE}"

BIN="$BIN" BASE="$BASE" DIR="$DIR" REPO="$ROOT" python3 - <<'PY'
import json, os, pty, re, shutil, subprocess, sys
BIN, BASE, W, REPO = os.environ["BIN"], os.environ["BASE"], os.environ["DIR"], os.environ["REPO"]
CAP = 28000            # src/outputceiling.h kInlineCapBytesDefault
bad = 0


def say(okay, msg):
    global bad
    print("  %s  %s" % ("PASS" if okay else "FAIL", msg))
    bad += 0 if okay else 1


def w(p, s):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, "w").write(s)


# ── the corpus, written here ─────────────────────────────────────────────────────────────────────────────────────────
# big/  48 C modules: a widget renderer whose rows, layout and paint passes call each other, each function documented, so a
#       how-it-works question ranks far more than one 12,000 B row page and the full legend carries most of its clauses.
# small/ one module: every answer fits whole, far under the cap.
for m in range(48):
    fns = []
    for k in range(6):
        nxt = "widget_row_render_%02d_%d" % ((m + 1) % 48, k)
        fns.append(
            "/* Render one widget row of panel %02d, pass %d: lays out the cells, measures the glyph run and paints\n"
            " * the row into the frame buffer, then hands the cursor to the next row renderer. */\n"
            "int widget_row_render_%02d_%d(struct frame *frame, int row, int col)\n{\n"
            "    int width = widget_measure_glyphs_%02d(frame, row) + col;\n"
            "    if (width > frame->limit) { return %s(frame, row + 1, 0); }\n"
            "    return widget_paint_cells_%02d(frame, row, width);\n}\n" % (m, k, m, k, m, nxt, m))
    fns.append("int widget_measure_glyphs_%02d(struct frame *frame, int row) { return frame->glyphs[row] * %d; }\n" % (m, m + 1))
    fns.append("int widget_paint_cells_%02d(struct frame *frame, int row, int width) { frame->rows[row] = width; return width; }\n" % m)
    w("%s/big/src/widget_%02d.c" % (W, m), "#include \"frame.h\"\n" + "\n".join(fns))
w(W + "/big/src/frame.h", "struct frame { int limit; int glyphs[64]; int rows[64]; };\n")
w(W + "/small/lib.c", "/* Add one. */\nint inc(int x) { return x + 1; }\nint twice(int x) { return inc(inc(x)); }\n")

ENV = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
ENV.update(HOME=W + "/home", TMPDIR=W + "/tmp/")
# LEGEND-FULL-LEAK (2026-12-06): with the class cap on, a --for --legend=full answer over the class cap is served the default page
# (legendfullcapcheck); the 3a inline cap this gate owns applies when no class cap does, so every run here turns the class cap off.
ENV["RIPWIRE_CLASS_BUDGET"] = "0"
os.makedirs(W + "/home", exist_ok=True); os.makedirs(W + "/tmp", exist_ok=True)
Q = "how does the widget row renderer measure glyphs and paint the cells of each row"


def run(b, repo, *args, env=None):
    e = dict(ENV); e.update(env or {})
    p = subprocess.run([b, W + "/" + repo] + list(args), cwd=W + "/" + repo, env=e, capture_output=True, stdin=subprocess.DEVNULL, timeout=600)
    return p.returncode, p.stdout.decode("utf-8", "replace"), p.stderr.decode("utf-8", "replace")


def root(doc):
    m = re.search(r"<ctx\b[^>]*>", doc)
    return m.group(0) if m else ""


def attr(tag, name):
    m = re.search(r'\s%s="([^"]*)"' % name, tag)
    return m.group(1) if m else None


ROW = re.compile(r'(?m)^([^\s<"][^\s"]*:\d+(?:-\d+)?) (\S+)|<[a-z]+ [^>]*?\bl="(\d+)"[^>]*?\bn="([^"]+)"[^>]*?\bp="([^"]+)"')


def items(doc):
    """one key per row, whichever form it takes: rows as lines `P:L-E N` (answer-first) or an element's p= and l= (legend-first)"""
    out = set()
    for m in ROW.finditer(doc):
        out.add(m.group(1).split("-")[0] if m.group(1) else "%s:%s" % (m.group(5), m.group(3)))
    return out


def pages(b, repo, q, legend, env=None, limit=12):
    """every page of one answer: [(bytes, doc)], following the root's next= while it names a --page-bytes page"""
    out = []
    args = ["--for=" + q] + (["--legend=" + legend] if legend else [])
    for k in range(1, limit + 1):
        a = args if k == 1 else args + ["--page-bytes=12000:%d" % k]
        rc, so, _ = run(b, repo, *a, env=env)
        if rc != 0:
            break
        out.append((len(so.encode()), so))
        if 'next="' not in root(so) or "--page-bytes=12000:%d" % (k + 1) not in root(so):
            break
    return out


LOW = {"RIPWIRE_INLINE_CAP_BYTES": "15000"}   # the knob, so the corpus need not be 30 KB: base ignores it, so S1 is red there
NEXT2 = "--legend=full --page-bytes=12000:2"

# ── [P] S1: a --legend=full answer over the cap is paged answer-first; page 1 within the cap, next= names page 2 ─────────
print("[S1] --legend=full page 1 is at most the cap")
rc, full, _ = run(BIN, "big", "--for=" + Q, "--legend=full", env=LOW)
r = root(full)
n = len(full.encode())
say(rc == 0 and 0 < n <= 15000, "[P] S1 big --legend=full under a 15000 B cap: page 1 is %d B" % n)
say(NEXT2 in (attr(r, "next") or ""), "[P] S1 the root's next= names page 2 (%s)" % NEXT2)
say(attr(r, "page") == "1" and full.rfind("-->") > full.find("<sigs"), "[P] S1 page 1 is answer-first: rows, then the whole legend")
if BASE:
    _, bfull, _ = run(BASE, "big", "--for=" + Q, "--legend=full", env=LOW)
    say(len(bfull.encode()) > 15000, "[C] S1 premise: the parent's answer is over that cap (%d B)" % len(bfull.encode()))
# the default cap on a real tree: this repository's own src/ (copied, so every binary reads one root path)
shutil.copytree(os.path.join(REPO, "src"), W + "/self/src")
QS = "how is a page budget applied to the for answer"
rc, selfp, _ = run(BIN, "self", "--for=" + QS, "--legend=full")
say(rc == 0 and 0 < len(selfp.encode()) <= CAP, "[P] S1d src/ --legend=full page 1 is %d B (cap %d)" % (len(selfp.encode()), CAP))
if BASE:
    _, bself, _ = run(BASE, "self", "--for=" + QS, "--legend=full")
    print("  INFO  S1d the parent's answer on src/ is %d B (%s the cap)" % (len(bself.encode()), "over" if len(bself.encode()) > CAP else "within"))

# ── [C] S2: no item is lost — the pages joined are the whole answer, and hold every item the parent's answer holds ──────
print("[S2] items(page 1 + page 2 + ...) are the whole answer's")


def pages(b, repo, env):
    out = []
    for k in range(1, 13):
        a = ["--for=" + Q, "--legend=full"] + ([] if k == 1 else ["--page-bytes=12000:%d" % k])
        rc, so, _ = run(b, repo, *a, env=env)
        if rc != 0:
            break
        out.append((len(so.encode()), so))
        if "--page-bytes=12000:%d" % (k + 1) not in (attr(root(so), "next") or ""):
            break
    return out


mine = pages(BIN, "big", LOW)
got = set().union(*[items(d) for _, d in mine]) if mine else set()
say(len(mine) >= 2 and len(got) > 0, "[C] S2 the capped answer has %d pages and %d items" % (len(mine), len(got)))
say(mine and mine[0][0] <= 15000, "[C] S2 page 1 within the cap (%d B)" % (mine[0][0] if mine else 0))
whole_rc, whole, _ = run(BIN, "big", "--for=" + Q, "--legend=full", "--page-bytes=0", env=LOW)
say(whole_rc == 0 and len(items(whole)) > 0 and items(whole) == got, "[C] S2 the pages joined are the whole answer's %d items" % len(items(whole)))
if BASE:
    _, theirs, _ = run(BASE, "big", "--for=" + Q, "--legend=full")
    say(len(items(theirs)) > 0 and items(theirs) <= got, "[N] S2 the parent's %d items are all on the pages (%d missing)" % (len(items(theirs)), len(items(theirs) - got)))

# ── [N] S3: what is not capped is byte-identical ─────────────────────────────────────────────────────────────────────
print("[S3] answers under the cap, and every OFF form, are unchanged")
same = 0
checks = [("big", ["--for=" + Q, "--legend=compact"], None), ("big", ["--for=" + Q], None), ("big", ["--for=" + Q, "--legend=full"], None),
          ("small", ["--for=" + Q, "--legend=full"], None), ("big", ["--for=" + Q, "--legend=full"], {"RIPWIRE_INLINE_CAP_BYTES": "0"}),
          ("big", ["--for=" + Q, "--legend=compact"], LOW)]
for repo, a, env in checks:
    rc_on, on, _ = run(BIN, repo, *a, env=env)
    rc_off, off, _ = run(BIN, repo, *a, env={"RIPWIRE_INLINE_CAP_BYTES": "0"})
    lim = int((env or {}).get("RIPWIRE_INLINE_CAP_BYTES", CAP)) or CAP
    if len(on.encode()) <= lim and (env or {}).get("RIPWIRE_INLINE_CAP_BYTES") != "0":
        say(on == off, "[C] S3 %s %s%s: within the cap, ON == OFF (%d B)" % (repo, " ".join(a[1:]) or "default", " cap=%d" % lim, len(on.encode())))
        same += on == off
    if BASE:
        _, b, _ = run(BASE, repo, *a)
        say(off == b, "[N] S3 %s %s: OFF == parent (%d B)" % (repo, " ".join(a[1:]) or "default", len(b.encode())))
        same += off == b
# an explicit page size wins: --legend=full --page-bytes=N is the paged form at N, with no inline cap
rc_on, on, _ = run(BIN, "big", "--for=" + Q, "--legend=full", "--page-bytes=6000", env=LOW)
rc_off, off, _ = run(BIN, "big", "--for=" + Q, "--legend=full", "--page-bytes=6000", env={"RIPWIRE_INLINE_CAP_BYTES": "0"})
say(rc_on == 0 and on == off and 'page="1"' in root(on), "[C] S3 --legend=full --page-bytes=6000: the asked size wins, no cap (%d B)" % len(on.encode()))
same += on == off
say(same > 0, "[C] S3 compared %d answers" % same)

# a terminal stdout is not capped (the inline limit is a harness's, not a terminal's)
mfd, sfd = pty.openpty()
e = dict(ENV)
e.update(LOW)
p = subprocess.Popen([BIN, W + "/big", "--for=" + Q, "--legend=full"], cwd=W + "/big", env=e, stdout=sfd, stderr=subprocess.DEVNULL,
                     stdin=subprocess.DEVNULL)
os.close(sfd)   # the child holds the slave; reading the master drains it while the child writes (a pty buffer is small)
buf = b""
while True:
    try:
        chunk = os.read(mfd, 65536)
    except OSError:   # Linux: EIO once the slave side is closed
        break
    if not chunk:
        break
    buf += chunk
p.wait(timeout=600)
os.close(mfd)
tty = re.sub(rb"\r+\n", b"\n", buf).decode("utf-8", "replace").rstrip("\n")   # the tty's ONLCR (the corpus holds no \r)
_, off, _ = run(BIN, "big", "--for=" + Q, "--legend=full", env={"RIPWIRE_INLINE_CAP_BYTES": "0"})
say(len(tty) > 0 and tty == off.rstrip("\n"), "[C] S3 a terminal stdout gets the uncapped answer (%d B)" % len(tty.encode()))
if tty != off.rstrip("\n"):
    at = next((i for i, (x, y) in enumerate(zip(tty, off)) if x != y), min(len(tty), len(off)))
    print("        first difference at %d: tty %r | pipe %r" % (at, tty[at - 40:at + 40], off[at - 40:at + 40]))

# ── [P] S5: what is added AFTER paging (the subject, the grade, ranged pointers) stays within the inline cap ─────────────
# CodeRabbit #984: the planner held page 1 to the cap, but the post-paging inserts read only the root's budget_bytes= and the class
# cap; with the page budget off (RIPWIRE_PAGE_BUDGET=0) and --legend=full (no class cap) a subject-bearing page went over (red on
# 49b3af707: 15,193 B and 15,126 B under a 15,000 B cap). Premise: the inserts are on the page (subject= seen), FAIL on zero.
print("[S5] post-paging inserts within the cap")
QV = "how does `widget_row_render_07_1` measure glyphs and paint the cells of each row"
s5 = 0
for extra in ([], ["--answer-grade=on"]):
    for cap in ("14000", "15000", "17000"):
        env = {"RIPWIRE_INLINE_CAP_BYTES": cap, "RIPWIRE_PAGE_BUDGET": "0"}
        rc, so, _ = run(BIN, "big", "--for=" + QV, "--legend=full", *extra, env=env)
        n = len(so.encode())
        if rc != 0 or attr(root(so), "page") != "1":
            say(False, "[P] S5 premise: cap=%s %s is not a paged page 1 (rc %d)" % (cap, " ".join(extra), rc)); continue
        _, bare, _ = run(BIN, "big", "--for=" + QV, "--legend=full", "--qsubject=off", env=env)   # the page with no insert
        tight = len(bare.encode()) + len(' subject="widget_row_render_07_1"') > int(cap)
        s5 += tight
        say(n <= int(cap), "[P] S5 cap=%s %s: page 1 is %d B (subject=%s; without inserts %d B%s)"
            % (cap, " ".join(extra) or "default", n, 'subject="' in root(so), len(bare.encode()), ", the subject alone would not fit" if tight else ""))
say(s5 > 0, "[P] S5 premise: %d pages where the subject attribute alone would pass the cap" % s5)

# ── [C] S4: census — no paged verb answer on the corpus is over the cap ──────────────────────────────────────────────
print("[S4] every paged verb, compact and full, within the cap")
seen = 0; worst = (0, "")
for leg in ("compact", "full"):
    for a in (["--for=" + Q], ["--callers=widget_paint_cells_07"], ["--uses=widget_paint_cells_07"], ["--impact=widget_paint_cells_07"],
              ["--defs=widget_row_render_07_1"], ["--grep=widget_row"], [], ["--callees=widget_row_render_07_1"], ["--dead-code"]):
        rc, so, _ = run(BIN, "big", *(a + ["--legend=" + leg]))
        if rc not in (0, 1) or not so:
            continue
        seen += 1
        if len(so.encode()) > worst[0]:
            worst = (len(so.encode()), " ".join(a + ["--legend=" + leg]) or "map")
say(seen > 0 and worst[0] <= CAP, "[C] S4 %d answers checked, largest %d B (%s)" % (seen, worst[0], worst[1]))
sys.exit(1 if bad else 0)
PY
rc=$?
[ "$rc" -eq 0 ] && echo "inlinecapcheck: PASS" || echo "inlinecapcheck: FAIL"
exit "$rc"
