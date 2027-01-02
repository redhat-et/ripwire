#!/usr/bin/env bash
# legendfullcapcheck.sh — LEGEND-FULL-LEAK (owner 12-06, "cap still applies"): `--for … --legend=full` grows ONLY the legend; it never
# lifts the question class's page-1 cap (CLASS-BUDGET: 7,000 B for a lookup, 10,000 B for any other question).
#
#   test/legendfullcapcheck.sh [BIN]     # BIN defaults to $RIPWIRE_BIN, then build/ripwire
#
# WHY. L4-BASE-071 (full sessions, 0.7.1): 22 of 41 agent `--for` calls added --legend=full, because the wrap block and the route hooks
# told them to "add --legend=full if a definition is unclear". The flag opted out of the class cap, so those page-1 answers ran at a
# median 19,579 B against 9,986 B for the capped ones, and the cap fired in only 19 of 48 sessions.
#
# THE RULE (src/verbs_for.h runForLensFullCapped): the legend-first --legend=full answer is served as before when it fits the cap of
# its question's class; over it the legend is cut to the core — the call is served the DEFAULT page, byte for byte: the same rows and
# bodies, the act line, and a next= that spells no --legend (its page 2 is the default page 2). The rule that keeps rows: a legend
# counted inside the cap would push rows to page 2 (a 3-8 KB prose legend against a 7-10 KB cap). With the class budget off
# (RIPWIRE_CLASS_BUDGET=0) the X2 inline cap is the only cap, as before. The MCP `for` tool decides no cap on its legend argument.
#
# Arm classes: [P] a NEW bar — RED on the parent build; [C] holds on every binary. Every arm counts what it checked and FAILS on zero.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # no inherited agent homes / GIT_DIR / memory knobs
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN"; exit 1; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" legendfullcapcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "legendfullcapcheck: python3 required"; exit 2; }
DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
echo "legendfullcapcheck: BIN=$BIN"

BIN="$BIN" DIR="$DIR" python3 -I - <<'PY'
import json, os, re, subprocess, sys
BIN, W = os.environ["BIN"], os.environ["DIR"]
LOOKUP, EXPLORATORY = 7000, 10000   # src/forpagebudgetswitch.h kLookupCapBytes, kExploratoryCapBytes
bad = 0


def say(okay, msg):
    global bad
    print("  %s  %s" % ("PASS" if okay else "FAIL", msg))
    bad += 0 if okay else 1


def w(p, s):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    open(p, "w").write(s)


# ── the corpus, written here (inlinecapcheck.sh's): big/ pages every question; small/ answers fit whole ─────────────────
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
os.makedirs(W + "/home", exist_ok=True); os.makedirs(W + "/tmp", exist_ok=True)
# (repo, question, class cap): an exploratory how question, a who-calls lookup, a where-defined lookup, and a who-calls question
# the flagless call ROUTES to the callers verb (verbs_forroute.h): over the cap --legend=full is that routed answer too (CodeRabbit #1011)
BIG = [("big", "how does the widget row renderer measure glyphs and paint the cells of each row", EXPLORATORY),
       ("big", "who calls widget_measure_glyphs_07", LOOKUP),
       ("big", "where is widget_paint_cells_12 defined", LOOKUP),
       ("big", "Who calls `widget_measure_glyphs_07`?", LOOKUP)]


def run(repo, *args, env=None):
    e = dict(ENV); e.update(env or {})
    p = subprocess.run([BIN, W + "/" + repo] + list(args), cwd=W + "/" + repo, env=e, capture_output=True, stdin=subprocess.DEVNULL, timeout=600)
    return p.returncode, p.stdout.decode("utf-8", "replace"), p.stderr.decode("utf-8", "replace")


def root(doc):
    m = re.search(r"<ctx\b[^>]*>", doc)
    return m.group(0) if m else ""


def attr(tag, name):
    m = re.search(r'\s%s="([^"]*)"' % name, tag)
    return m.group(1) if m else None


def nextargs(doc):
    """the root next= as argv (the flags only, as an agent re-asks it)"""
    n = (attr(root(doc), "next") or "").replace("&apos;", "'").replace("&quot;", '"').replace("&amp;", "&")
    import shlex
    return [a for a in shlex.split(n) if a.startswith("--")] if n else []


# ── [C] P: premise — today's legend-first --legend=full answer is over its class cap, and the default page 1 is capped ──────────
print("[P] premise: the full answer is over the cap, the default page is held to it")
premise = 0
for repo, q, cap in BIG:
    wrc, whole, _ = run(repo, "--for=" + q, "--legend=full", env={"RIPWIRE_CLASS_BUDGET": "0", "RIPWIRE_INLINE_CAP_BYTES": "0"})
    rc, dflt, _ = run(repo, "--for=" + q)
    n, d = len(whole.encode()), len(dflt.encode())
    stated = attr(root(dflt), "budget_bytes")   # a paged default page states its cap; a tiny page (a named location) states none
    ok = wrc == 0 and rc == 0 and n > cap and 0 < d <= cap and stated in (None, str(cap))
    premise += ok
    say(ok, "[C] P %r: the legend-first full answer %d B > cap %d; the default page 1 %d B (budget_bytes=%s)" % (q[:48], n, cap, d, stated))
say(premise > 0, "[C] P premise held on %d questions" % premise)

# ── [P] H: HELD — over the cap, --legend=full page 1 IS the default page 1 (rows, bodies, act line, next=, legend core) ─────────
print("[H] --legend=full over the cap: the default page, byte for byte")
held = 0
for repo, q, cap in BIG:
    rc, full, err = run(repo, "--for=" + q, "--legend=full")
    drc, dflt, derr = run(repo, "--for=" + q)
    say(drc == 0, "[P] H %r: the flagless call exited 0 (rc %d)" % (q[:48], drc))
    n = len(full.encode())
    say(rc == 0 and 0 < n <= cap, "[P] H %r: --legend=full page 1 is %d B (cap %d; parent: the legend-first answer)" % (q[:48], n, cap))
    same = full == dflt and err == derr
    held += same
    say(same, "[P] H %r: --legend=full stdout+stderr == the flagless call's (%d B vs %d B)" % (q[:48], n, len(dflt.encode())))
    if full != dflt:
        at = next((i for i, (x, y) in enumerate(zip(full, dflt)) if x != y), min(len(full), len(dflt)))
        print("        first difference at %d: full %r | default %r" % (at, full[at - 40:at + 40], dflt[at - 40:at + 40]))
    say("<act " not in dflt or "<act " in full, "[P] H %r: the act line rides --legend=full page 1 when the default carries it" % q[:48])
say(held > 0, "[P] H %d questions served the default page under --legend=full" % held)
routed = run("big", "--for=" + BIG[3][1])
say(routed[0] == 0 and routed[1].startswith("<!-- ripwire callers"), "[C] H premise: the flagless %r is the routed callers answer" % BIG[3][1])

# ── [P] K: with every page-1 insert off (act line, grade, θ11 block, subject) the legend-first answer is not finished, and the cap
# still holds: over it, the default page under the same knobs (CodeRabbit #1011: the cap was skipped with the act line and θ11 off) ──
print("[K] the inserts off: the cap still holds")
KNOBS = {"RIPWIRE_NO_ACTLINE": "1", "RIPWIRE_THETA11": "0", "RIPWIRE_QSUBJECT": "0"}
knobbed = 0
for repo, q, cap in BIG[:1]:
    rc, full, err = run(repo, "--for=" + q, "--legend=full", "--answer-grade=off", env=KNOBS)
    drc, dflt, derr = run(repo, "--for=" + q, "--answer-grade=off", env=KNOBS)
    ok = rc == 0 and drc == 0 and full == dflt and err == derr and 0 < len(full.encode()) <= cap
    knobbed += ok
    say(ok, "[P] K %r: --legend=full == the flagless call under the knobs (%d B vs %d B, cap %d)" % (q[:48], len(full.encode()), len(dflt.encode()), cap))
for q in ("how does twice add one",):
    rc, full, _ = run("small", "--for=" + q, "--legend=full", "--answer-grade=off", env=KNOBS)
    orc, old, _ = run("small", "--for=" + q, "--legend=full", "--answer-grade=off", env=dict(KNOBS, RIPWIRE_CLASS_BUDGET="0"))
    ok = rc == 0 and orc == 0 and full == old and "<!-- ripwire lens for" in full
    knobbed += ok
    say(ok, "[C] K small %r: within the cap the unfinished answer is served as with the class budget off (%d B)" % (q, len(full.encode())))
say(knobbed == 2, "[P] K %d answers under the knobs" % knobbed)

# ── [P] N: next= continues the DEFAULT answer — it spells no --legend, and the page it names is the default page 2 ───────────
print("[N] page 2: the next= of the held page")
cont = 0
for repo, q, cap in BIG:
    frc, full, _ = run(repo, "--for=" + q, "--legend=full")
    say(frc == 0, "[P] N %r: --legend=full page 1 exited 0 (rc %d)" % (q[:48], frc))
    a = nextargs(full)
    if attr(root(full), "pages") in (None, "1") or not a:
        continue
    say(not any(x.startswith("--legend") for x in a), "[P] N %r: next= spells no --legend (%s)" % (q[:48], " ".join(a[1:])))
    prc, p2, _ = run(repo, *a)
    drc, d1, _ = run(repo, "--for=" + q)
    d2rc, d2, _ = run(repo, *nextargs(d1))
    say(prc == 0 and drc == 0 and d2rc == 0, "[P] N %r: page 2, flagless page 1 and its page 2 exited 0 (rc %d/%d/%d)" % (q[:48], prc, drc, d2rc))
    cont += p2 == d2 and len(p2) > 0
    say(p2 == d2 and len(p2) > 0, "[P] N %r: its page 2 is the default page 2 (%d B)" % (q[:48], len(p2.encode())))
say(cont > 0, "[P] N followed %d next= pages" % cont)

# ── [C] W: WITHIN the cap the legend-first full answer is served as before: every row, the whole prose legend ─────────────
print("[W] within the cap: the full legend answer, unchanged")
within = 0
for q in ("how does twice add one", "who calls inc"):
    rc, full, _ = run("small", "--for=" + q, "--legend=full")
    orc, old, _ = run("small", "--for=" + q, "--legend=full", env={"RIPWIRE_CLASS_BUDGET": "0"})
    ok = rc == 0 and orc == 0 and full == old and 0 < len(full.encode()) <= LOOKUP and "<!-- ripwire lens for" in full
    within += ok
    say(ok, "[C] W small %r: %d B, the legend-first prose answer, as with the class budget off" % (q, len(full.encode())))
say(within > 0, "[C] W %d answers within the cap" % within)

# ── [C] O: OFF — with the class budget off --legend=full keeps its pre-lane forms (the X2 inline cap alone) ────────────────
print("[O] RIPWIRE_CLASS_BUDGET=0")
off = 0
for repo, q, cap in BIG:
    rc, full, _ = run(repo, "--for=" + q, "--legend=full", env={"RIPWIRE_CLASS_BUDGET": "0"})
    ok = rc == 0 and "<!-- ripwire lens for" in full and len(full.encode()) > cap
    off += ok
    say(ok, "[C] O %r: the full prose legend, %d B (no class cap)" % (q[:48], len(full.encode())))
say(off > 0, "[C] O %d answers" % off)

# ── [C] M: MCP parity — the `for` tool takes no legend argument, so no legend posture there can lift (or set) a cap ─────────
print("[M] MCP for: no legend argument")


def mcp(args):
    req = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/call", "params": {"name": "for", "arguments": args}})
    p = subprocess.run([BIN, "--mcp"], input=(req + "\n").encode(), env=dict(ENV), capture_output=True, timeout=600)
    say(p.returncode == 0, "[C] M the MCP server exited 0 at end of input (rc %d)" % p.returncode)
    for line in p.stdout.decode("utf-8", "replace").splitlines():
        try:
            r = json.loads(line)
        except ValueError:
            continue
        if r.get("id") == 1:
            return r
    return {}


mp = 0
for legend in ("full", "compact"):
    r = mcp({"path": W + "/big", "task": BIG[0][1], "legend": legend})
    msg = (r.get("error") or {}).get("message", "")
    ok = "unknown field: 'legend'" in msg
    mp += ok
    say(ok, "[C] M MCP for legend=%s is refused as an unknown field (%s)" % (legend, msg[:60]))
plain = mcp({"path": W + "/big", "task": BIG[0][1]})
text = ((plain.get("result") or {}).get("content") or [{}])[0].get("text", "")
say(len(text) > 0 and (plain.get("result") or {}).get("isError") is not True,
    "[C] M MCP for without it answers, isError not set (%d B)" % len(text.encode()))
say(mp == 2, "[C] M %d refusals" % mp)

# ── [C] R/Z: every run exited 0 above; two runs are byte-identical ────────────────────────────────────────────────────────
a, b = run("big", "--for=" + BIG[0][1], "--legend=full"), run("big", "--for=" + BIG[0][1], "--legend=full")
say(a == b and a[0] == 0, "[C] Z two --legend=full runs are byte-identical")
print("legendfullcapcheck: %s (%d failing)" % ("FAIL" if bad else "PASS", bad))
sys.exit(1 if bad else 0)
PY
