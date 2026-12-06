#!/usr/bin/env bash
# routedclasscapcheck.sh — ROUTED-VERB-BUDGET (src/routedclasscap.h): a default `--for` answer ROUTED to --callers / --uses / --impact
# is held to its question's class cap (every byte it serves) and carries the act line; one that cannot be held is not routed.
#
#   test/routedclasscapcheck.sh [BIN]     # BIN defaults to $RIPWIRE_BIN, then build/ripwire; BASE_BIN= adds arm (B)
#
# WHY. RL1 holds a routed answer to the page as the pager counts one (legends and key bodies free), so on the 0.7.1 tag-gate rerun 27 of
# 33 routed q-posture answers served 10-25 KB against the 10,000 B class cap the unrouted page 1 keeps, 9 with no <act read=>.
#
# Arms. Every arm counts what it saw and FAILS on zero.
#   (C) every default answer to a routing question, on three corpora (wide / deep / small), served <= the class cap the same question's
#       unrouted page 1 states (budget_bytes=; the exploratory 10,000 B where it states none); a routed one (root not <ctx>) carries <act read=>, and a root next= when it is cut.
#   (S) both outcomes are seen: at least one answer stays ROUTED (small corpus) and at least one is served UNROUTED (a routed answer that
#       could not be held: wide / deep). The unrouted one is the --no-verb-route answer byte for byte.
#   (L) a routed answer whose legend left page 1 names the call that serves it (RIPWIRE_ROUTED_CLASS_CAP=0), and that call's answer is
#       over the cap (the cut was needed); at least one is seen (wide/imp).
#   (R) every act range P:L-E of a routed answer's own act line (no carried --for page: that one brings the --for act line) is a whole
#       function of the corpus: line L opens a definition, line E is its "}".
#   (O) RIPWIRE_ROUTED_CLASS_CAP=0: the routed answer comes back ROUTED and over the cap on wide (the rule moved it), with no routed act line.
#   (N) RIPWIRE_NO_CORE_LEGEND=1 (the class budget does not apply): the rule does nothing — the same bytes as under (O).
#   (M) MCP `for` keeps RL1/MR1's routed answer — its own answer carries no class cap (MCP's limit/offset contract, the full legend) —
#       and still routes on wide/who, where the CLI now serves the --for page; MCP-ROUTED-ACT gives it step (1) alone, the act line:
#       on small/ (fits) the answer is the switch-off answer plus the act line and its clause, byte for byte, and the act line is the
#       CLI's for the same question (CLI/MCP parity); an unrouted MCP answer is the switch-off one, byte for byte.
#   (B) BASE_BIN given (a binary before this rule): under RIPWIRE_ROUTED_CLASS_CAP=0 every answer, CLI and MCP `for`, is
#       byte-identical to BASE_BIN's default answer.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
BASE="${BASE_BIN:-}"
[ -x "$BIN" ] || { echo "  FAIL  no ripwire binary at $BIN"; exit 1; }
command -v python3 >/dev/null 2>&1 || { echo "routedclasscapcheck: python3 required"; exit 2; }
DIR="$( mktemp -d )"; trap 'rm -rf "$DIR"' EXIT
echo "routedclasscapcheck: BIN=$BIN${BASE:+ BASE_BIN=$BASE}"

BIN="$BIN" BASE="$BASE" DIR="$DIR" python3 - <<'PY'
import json, os, re, subprocess, sys
BIN, BASE, W = os.environ["BIN"], os.environ["BASE"], os.environ["DIR"]
bad = 0


def say(okay, msg):
    global bad
    print("  %s  %s" % ("PASS" if okay else "FAIL", msg))
    bad += 0 if okay else 1


# wide/ 30 modules x 8 callers of compute_total (a routed answer far over the cap); deep/ 70 x 4 under doc comments, plus a callback
# registration (the route warns and carries a page); small/ 6 x 4 (every routed answer fits); mid/ 15 x 4 (the routed --impact answer
# is the verb's own 10-row window of 60, cut, and held).
def corpus(name, mods, fns, rich, cb):
    d = os.path.join(W, name)
    os.makedirs(d)
    open(d + "/lib.h", "w").write("int compute_total( int a );\n")
    open(d + "/lib.c", "w").write('#include "lib.h"\nint compute_total( int a )\n{\n    return a + 1;\n}\n')
    for m in range(mods):
        s = '#include "lib.h"\n'
        for f in range(fns):
            if rich:
                s += "// step %d of module %d: folds one value into the running total\n" % (f, m)
            s += "int mod_%02d_step_%d( int v )\n{\n    return compute_total( v + %d );\n}\n" % (m, f, f)
        open(d + "/mod_%02d.c" % m, "w").write(s)
    if cb:
        open(d + "/cb.c", "w").write('#include "lib.h"\nstruct ops\n{\n    int ( *on_total )( int );\n};\nstatic int total_hook( int c )\n{\n'
                                     '    return compute_total( c );\n}\nstatic struct ops table = { total_hook };\nint dispatch( int c )\n{\n'
                                     '    return table.on_total( c );\n}\n')
    return d


FX = {"wide": corpus("wide", 30, 8, False, False), "deep": corpus("deep", 70, 4, True, True), "small": corpus("small", 6, 4, False, False),
      "mid": corpus("mid", 15, 4, False, False)}
Q = {"who": "Who calls `compute_total`?", "uses": "Where is `compute_total` used?", "imp": "Trace the transitive callers of `compute_total`."}
EXPLORATORY_CAP = 10000   # src/forpagebudgetswitch.h kExploratoryCapBytes (the lookup cap is 7,000 B)
ENV = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}


def run(fx, args, binary=None, **env):
    e = dict(ENV, **env)
    r = subprocess.run([binary or BIN, FX[fx]] + args, stdin=subprocess.DEVNULL, capture_output=True, env=e)
    if r.returncode != 0:
        say(False, "%s %s %s exited %d" % (os.path.basename(binary or BIN), fx, " ".join(args), r.returncode))
        return ""
    return r.stdout.decode("utf-8", "replace")


def root(doc):
    m = re.search(r"<(\w+)([^>]*)>", re.sub(r"<!--.*?-->", "", doc, flags=re.S))
    return (m.group(1), m.group(2)) if m else ("", "")


def attr(open_tag, name):
    m = re.search(r'(?<![\w])' + name + r'="([^"]*)"', open_tag)
    return m.group(1) if m else None


routed = unrouted = ranges = ranges_ok = routed_cut = cored = 0
for fx in FX:
    for q, text in Q.items():
        doc = run(fx, ["--for=" + text])
        unr = run(fx, ["--for=" + text, "--no-verb-route"])
        # the cap the unrouted page 1 states; a page that did not need cutting states none: then the larger class cap (exploratory)
        cap = attr(root(unr)[1], "budget_bytes") or str(EXPLORATORY_CAP)
        tag, open_tag = root(doc)
        size = len(doc.encode())
        say(size <= int(cap), "(C) %s/%s: served %d B <= class cap %s B (<%s>)" % (fx, q, size, cap, tag))
        if tag == "ctx":
            unrouted += 1
            say(doc == unr, "(S) %s/%s: served unrouted, byte for byte the --no-verb-route answer" % (fx, q))
            continue
        routed += 1
        act = re.search(r'<act read="([^"]*)"/>', re.sub(r"<!--.*?-->", "", doc, flags=re.S))
        cut = attr(open_tag, "has_more") == "1" or attr(open_tag, "capped") == "1"
        if "this call with RIPWIRE_ROUTED_CLASS_CAP=0" in doc:   # step (2): the legend left page 1 behind the routed pointer
            cored += 1
            full = run(fx, ["--for=" + text], RIPWIRE_ROUTED_CLASS_CAP="0")
            say(root(full)[0] == tag and len(full.encode()) > int(cap), "(L) %s/%s: the legend was cut only because the whole routed answer "
                "(%d B, its pointer's call) is over the cap" % (fx, q, len(full.encode())))
        routed_cut += cut
        say(act is not None and (attr(open_tag, "next") is not None or not cut),
            "(C) %s/%s: routed answer carries <act read=>%s" % (fx, q, " and, cut, a root next=" if cut else " (whole: no next= owed)"))
        # a carried --for page brings its own act line (the --for one: actlinecheck pins it), and the routed one is then not added
        for rng in (act.group(1).split(",") if act and "<ctx " not in doc else []):
            ranges += 1
            m = re.fullmatch(r"(.+):(\d+)-(\d+)", rng)
            lines = open(os.path.join(FX[fx], m.group(1))).read().split("\n") if m and os.path.exists(os.path.join(FX[fx], m.group(1))) else []
            ok = bool(m) and len(lines) >= int(m.group(3)) and re.match(r"(static )?int \w+\(", lines[int(m.group(2)) - 1]) is not None \
                and lines[int(m.group(3)) - 1] == "}"
            ranges_ok += ok
            if not ok:
                say(False, "(R) %s/%s: act range %s is not a whole function" % (fx, q, rng))
say(cored > 0, "(L) %d routed answers held to the cap by cutting the verb's legend to the routed pointer" % cored)
say(routed_cut > 0, "(C) %d routed answers held to the cap were cut (their root next= checked)" % routed_cut)
say(routed > 0 and unrouted > 0, "(S) both outcomes seen: %d routed answers held to the cap, %d served unrouted" % (routed, unrouted))
say(ranges > 0 and ranges == ranges_ok, "(R) %d of %d act ranges are whole functions (L opens it, E is its close)" % (ranges_ok, ranges))

# (O) / (N): the switch, and the class budget's own absence
off = run("wide", ["--for=" + Q["who"]], RIPWIRE_ROUTED_CLASS_CAP="0")
cap = attr(root(run("wide", ["--for=" + Q["who"], "--no-verb-route"]))[1], "budget_bytes") or str(EXPLORATORY_CAP)
say(root(off)[0] != "ctx" and len(off.encode()) > int(cap) and "functions holding the top 3 rows" not in off,
    "(O) RIPWIRE_ROUTED_CLASS_CAP=0: wide/who comes back routed (<%s>), %d B over the %s B cap, no routed act line" % (root(off)[0], len(off.encode()), cap))
nocore = run("wide", ["--for=" + Q["who"]], RIPWIRE_NO_CORE_LEGEND="1")
nocore_off = run("wide", ["--for=" + Q["who"]], RIPWIRE_NO_CORE_LEGEND="1", RIPWIRE_ROUTED_CLASS_CAP="0")
say(len(nocore) > 0 and nocore == nocore_off, "(N) RIPWIRE_NO_CORE_LEGEND=1 (no class budget): the rule changes no byte (%d B)" % len(nocore))


# (M) MCP parity
def mcpfor(fx, task, binary=None, **env):
    req = [{"jsonrpc": "2.0", "id": 1, "method": "initialize"},
           {"jsonrpc": "2.0", "id": 2, "method": "tools/call", "params": {"name": "for", "arguments": {"path": FX[fx], "task": task}}}]
    p = subprocess.run([binary or BIN, "--mcp"], input="".join(json.dumps(r) + "\n" for r in req), capture_output=True, text=True, env=dict(ENV, **env))
    if p.returncode != 0:
        say(False, "(M) %s: ripwire --mcp exited %d" % (fx, p.returncode))
        return ""
    for line in p.stdout.splitlines():
        try:
            r = json.loads(line)
        except ValueError:
            continue
        if r.get("id") == 2:
            if r.get("result", {}).get("isError"):
                say(False, "(M) %s: MCP `for` answered isError" % fx)
                return ""
            return "".join(c.get("text", "") for c in r.get("result", {}).get("content", []))
    return ""


ACT = re.compile(r'<act read="([^"]*)"/>')
CLAUSE = "<!-- act read= P:L-E: the functions holding the top 3 rows; Read ALL in ONE turn (parallel ranged Reads) but a served key body -->"
seen = acts = added = 0
for fx in ("wide", "small"):
    mcp, mcp_off = mcpfor(fx, Q["who"]), mcpfor(fx, Q["who"], RIPWIRE_ROUTED_CLASS_CAP="0")
    seen += bool(mcp) and "<route " in mcp
    # the routed act line (its clause on, gone with the switch off), or — wide's capped verb page — the verb's own, unchanged
    add = CLAUSE in mcp and CLAUSE not in mcp_off and len(ACT.findall(mcp)) == len(ACT.findall(mcp_off)) + 1
    acts += bool(mcp) and (add or (CLAUSE not in mcp and ACT.search(mcp) is not None and mcp == mcp_off))
    added += add
    if fx == "small":   # fits the page: nothing but the act line moves
        say(bool(mcp) and ACT.sub("", mcp, count=1).replace(CLAUSE, "", 1) == mcp_off,
            "(M) small/who: MCP `for` is the RL1/MR1 routed answer plus the act line and its clause, byte for byte (%d B)" % len(mcp))
        cli = run("small", ["--for=" + Q["who"]])
        m, c = ACT.search(mcp), ACT.search(re.sub(r"<!--.*?-->", "", cli, flags=re.S))
        say(root(cli)[0] != "ctx" and m is not None and c is not None and m.group(1) == c.group(1),
            "(M) small/who: the MCP act line is the CLI routed answer's (read=\"%s\")" % (m.group(1) if m else ""))
say(seen == 2, "(M) MCP routed %d of 2 calls (wide/who routes on MCP while the CLI serves it unrouted)" % seen)
say(acts == 2 and added > 0, "(M) %d of 2 routed MCP answers carry an act line, %d of them the routed one (gone with RIPWIRE_ROUTED_CLASS_CAP=0)" % (acts, added))
nm = [(fx, mcpfor(fx, "How does the running total get computed?"), mcpfor(fx, "How does the running total get computed?", RIPWIRE_ROUTED_CLASS_CAP="0"))
      for fx in ("wide", "small")]
say(all(a and "<route " not in a and a == b for _, a, b in nm),
    "(M) an unrouted MCP `for` answer is unchanged by the switch, byte for byte (%s)" % ", ".join("%s %d B" % (fx, len(a)) for fx, a, _ in nm))

# (B) the switch against the base binary
if BASE:
    n = same = 0
    for fx in FX:
        for q, text in Q.items():
            n += 1
            same += run(fx, ["--for=" + text], RIPWIRE_ROUTED_CLASS_CAP="0") == run(fx, ["--for=" + text], binary=BASE)
    say(n > 0 and same == n, "(B) RIPWIRE_ROUTED_CLASS_CAP=0: %d of %d answers byte-identical to BASE_BIN" % (same, n))
    pairs = [(mcpfor(fx, text, RIPWIRE_ROUTED_CLASS_CAP="0"), mcpfor(fx, text, binary=BASE)) for fx in FX for text in Q.values()]
    same = sum(1 for a, b in pairs if a and a == b)
    say(same == len(pairs) > 0, "(B) RIPWIRE_ROUTED_CLASS_CAP=0: %d of %d MCP `for` answers byte-identical to BASE_BIN's" % (same, len(pairs)))
print("routedclasscapcheck: %s" % ("PASS" if bad == 0 else "FAIL (%d)" % bad))
sys.exit(1 if bad else 0)
PY
