#!/usr/bin/env bash
# classbudgetcheck.sh — CLASS-BUDGET (src/forpagebudgetswitch.h the caps + switch, src/lookupgate.h the class, src/forpages.h classPlan
# the degrade order): page 1 of a paged default `--for` answer to a LOOKUP (a terminal lookup about a subject the question names) is
# capped at 7,000 B — every byte it serves included (root, rows, legend, the question-sites block). Every other question is EXPLORATORY
# and capped at kExploratoryCapBytes (10000 B with the ORD cut order, EXPLORE-CAP-BUILD); RIPWIRE_EXPLORATORY_CAP=0 serves it as under the switch.
# A page over its cap degrades in order: (1) the core legend to the full-legend pointer, (2) bodies to pointer rows, (3) rows from the
# end onto page 2. Default ON; RIPWIRE_CLASS_BUDGET=0 is off (COMMON_RULES GATE-CONTRACT item 1: set in this script's own env, and each
# arm's log prints the effective switch). Design of record: tmp/orch-1130/class-page/REPORT.txt §4 brief A.
# ARMS (each counts what it saw and FAILS on zero)
#   (P)  PREMISE: ON differs from OFF on at least one of this repo's questions (a dead switch fails); the count is printed
#   (S)  SERVED BYTES: every ON lookup page 1 that pages is no larger than its root's budget_bytes=, and that is no larger than 7000;
#        the question-sites block is counted
#   (K)  KEY: plain where-defined / who-calls / find-literal questions — written in C++, Python, Go, Rust and TypeScript name forms —
#        state budget_bytes="7000"; the import form of a where-defined question (Python from-import, ES named import, Rust use), a
#        question that names nothing, and how / path / change questions are exploratory though their page 1 is over 7000: over
#        10000 B they state budget_bytes="10000" and fit it, and under RIPWIRE_EXPLORATORY_CAP=0 (the exploratory OFF switch) they are
#        served byte for byte as under RIPWIRE_CLASS_BUDGET=0 (both sides counted, FAIL on zero)
#   (N)  MOVED, NEVER LOST: on every question either posture pages (or the class budget changes), ON page 1 holds no row the OFF
#        page 1 (or OFF whole answer) does not, and every OFF page-1 row is on ON page 1 or ON page 2 (its root next=), no row twice
#   (D)  DEGRADE ORDER: an ON page 1 that holds fewer rows than OFF carries the pointer legend, and the pointer bodies when OFF's page 1
#        had a body (steps 1 and 2 before step 3); at least one lookup is brought under its cap by steps 1-2 alone and keeps every
#        OFF page-1 row
#   (L)  WHO-CALLS LEADS (step 3a, foranswerfirst.h leadSmallSubjectCallers): a who-calls lookup page that must cut rows and whose OFF
#        page 1 holds a small subject callers block (<graph_verb endpoints="subject" verb="--callers=…">, defs="1", count 1-8) keeps that
#        block on page 1 as its first row block — the cut takes rows from the end, not the answer
#   (O)  OFF: RIPWIRE_CLASS_BUDGET=0 carries no pointer legend from this lane and states the SIZE-PAGE budget_bytes= (today's page);
#        --version names classbudget=on by default, classbudget=off under the switch and under a RIPWIRE_PAGE_BUDGET arm; the
#        RIPWIRE_PAGE_BUDGET=9000 arm states budget_bytes="9000" (an arm keeps its meaning). With CLASSBUDGET_BASE_BIN set (a build of
#        the parent commit), OFF stdout+stderr+rc are byte-identical to it on every question.
#   (C)  LEGEND-FLAG-BUDGET (owner 12-04): a SPELLED --legend=compact (75 of 117 real agent --for calls) and --legend=dict are the default
#        posture: every lookup page 1 the default caps is <= 7000 with the flag spelled and byte-identical to the flagless page 1;
#        --legend=last keeps its whole legend (no pointer) and is still held to the lookup cap, its next= spelling --legend=last
#   (F)  FULL GROWS ONLY THE LEGEND (LEGEND-FULL-LEAK, owner 12-05): --legend=full on the same lookup questions is served the flagless
#        page 1 byte for byte when its full-legend answer is over the cap, else that whole answer within the cap (legendfullcapcheck owns it)
#   (Q)  ORD (EXPLORE-CAP-BUILD item 5, foranswerfirst.h capOrderTail): an exploratory page 1 that cuts rows leads its tail with the
#        rows of files the page names and of the question-sites files (cut_first= on <tail>, defined by --legend=last): order only, no
#        row past the plain cut's pages 1-2 on page 1 and every plain page-1 row on page 1 or 2; a question-sites block leaves page 1
#        for page 2 whole (deferred= names qs). (Q0) RIPWIRE_CAP_ORDER=0 states neither, and with ORD_BASE_BIN set (a build of the
#        parent commit) RIPWIRE_CAP_ORDER=0 RIPWIRE_EXPLORATORY_CAP=12000 is byte-identical to it
#   (QN) DEFERRED-NEEDS-NEXT (CodeRabbit #1009 #7): on src/infra questions a page 1 whose deferred= names qs has a next= whose page 2
#        carries the block; a block whose bytes were the whole overflow stays on page 1 (counted, FAIL on zero)
#   (R)  every run exited 0; (X) every page served is well-formed (xmllint when present); (Z) two ON runs are byte-identical (3 questions)
# RED FIRST: on the parent build (no class budget) (P), (S), (K), (D), (L) and the --version arm fail; on the item-4 build (Q) and
# the question-sites move fail (nothing reordered); (L) also fails on a build without
# step 3a (the block kept but behind <sigs>).
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # no inherited agent homes / GIT_DIR / memory knobs
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" classbudgetcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "classbudgetcheck: python3 required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "classbudgetcheck: BIN=$BIN BASE=${CLASSBUDGET_BASE_BIN:-<none: the byte-identity half of (O) is skipped>}"
unset RIPWIRE_CLASS_BUDGET RIPWIRE_EXPLORATORY_CAP RIPWIRE_PAGE_BUDGET RIPWIRE_NO_CORE_LEGEND RIPWIRE_BODY_POINTERS RIPWIRE_QSUBJECT
cd "$ROOT" || exit 2
python3 -I - "$BIN" "$WORK" "${CLASSBUDGET_BASE_BIN:-}" <<'PY'
import os, re, shlex, subprocess, sys
BIN, WORK, BASE = sys.argv[1], sys.argv[2], sys.argv[3]
fails = 0
def say(ok, msg):
    global fails
    print(("  PASS  " if ok else "  FAIL  ") + msg)
    fails += 0 if ok else 1
LOOKUP, EXPLORATORY = "7000", "10000"   # kLookupCapBytes, kExploratoryCapBytes
# (question, expected cap, what it keys) — the class is read from the words only, so the name forms of every language are asked here
QS = [
    ("who calls budgetedPlan", LOOKUP, "C++ who-calls, plain name"),
    ("callers of rw::forpages::pageAnswer", LOOKUP, "C++ who-calls, qualified name"),
    ("callers of pricePage", LOOKUP, "who-calls whose answer is a small subject callers block (step 3a)"),
    ("where PageAsk used in verbs_for.h is defined", LOOKUP, "where-defined, plain name + file scope"),
    ("who calls `forpages.page_answer`", LOOKUP, "Python dotted name"),
    ("what calls `(*Stream).Cut`", LOOKUP, "Go receiver form"),
    ("who calls `Stream::cut_rows`", LOOKUP, "Rust path"),
    ("where is `PageAsk.capBytes` defined", LOOKUP, "TypeScript member"),
    ('where "this answer has" is raised', LOOKUP, "find-literal"),
    ("where is `from forpages import PageAsk` defined", EXPLORATORY, "Python import form (re-export chain)"),
    ("where is `import { PageAsk } from './forpages'` defined", EXPLORATORY, "ES import form"),
    ("where is `use crate::forpages::PageAsk` defined", EXPLORATORY, "Rust use form"),
    ("where is the page cut defined", EXPLORATORY, "where-defined that names nothing"),
    ("how does the answer-first page cut decide where page 1 ends and what the legend says about it", EXPLORATORY, "how"),
    ("how does a --for call reach pageAnswer from main", EXPLORATORY, "path"),
    ("add a per-class cap to the page budget so lookups get a shorter page", EXPLORATORY, "change"),
    # (D) steps 1-2 alone: this whole lookup answer (about 8.3 KB at the time of writing) is brought under 7,000 by the legend pointer
    # and the pointer bodies, every row kept
    ("who calls `validate`", LOOKUP, "who-calls, small root (steps 1-2 alone)", "scripts"),
]
def run(binp, argv, env_extra=None, tag=""):
    env = {k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}
    env.update(env_extra or {})
    p = subprocess.run([binp, CUR_ROOT] + argv, capture_output=True, env=env)
    if p.returncode != 0:
        open(os.path.join(WORK, "rc_fail.txt"), "a").write(f"rc={p.returncode} {tag} {argv}\n")
    return p
def text(p): return p.stdout.decode("utf-8", "replace")
def root(t): m = re.search(r"<ctx\b[^>]*>", t); return m.group(0) if m else ""
def attr(tag, a):
    m = re.search(r"\s" + a + r'="([^"]*)"', tag); return m.group(1) if m else None
def paged(t): r = root(t); return attr(r, "page") == "1" and attr(r, "pages") not in (None, "1")
def unesc(s): return s.replace("&quot;", '"').replace("&apos;", "'").replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&")
POINTER = "<!-- FULL LEGEND (every definition): this call with the legend=last flag"
def rows(t):
    """the page's rows by identity: a line row (P:L-E N / P SYMS) by its path and name, an element row by tag, path and name; a body
    (<b>) and the pointer row that replaces it (<skip>) are the same row"""
    keys = []
    # comments out, CDATA kept: one left-to-right scan, so a "<!--" spelled inside a CDATA row (this repo's own sources) opens nothing
    body = re.sub(r"(<!\[CDATA\[.*?\]\]>)|<!--.*?-->", lambda m: m.group(1) or "", t, flags=re.S)
    for cd in re.findall(r"<(?:sigs|tail)\b[^>]*><!\[CDATA\[(.*?)\]\]>", body, flags=re.S):   # row lines; a body's CDATA is source text
        for line in cd.split("\n"):
            # READ-NARROW-A (#963): a ranged tail pointer spells 'P L-E SYMS'; its range rides only where the page has room for it
            # (never under a full class cap), so the row is P and its first SYM with or without one (train 0.7.1)
            m = re.match(r"([^\s:]+)(?::\d+-\d+)?\s+(?:\d+-\d+\s+)?([^\s|]+)", line)
            if m and not line.startswith("<"):
                keys.append(("line", m.group(1), m.group(2)))
    flat = re.sub(r"<!\[CDATA\[.*?\]\]>", "", body, flags=re.S)
    for m in re.finditer(r"<(b|skip|s|d|t|field|e)\s([^>]*?)/?>", flat):
        a = m.group(2)
        p = attr(" " + a, "p"); n = attr(" " + a, "n") or attr(" " + a, "name") or attr(" " + a, "sym")
        if p is None and n is None: continue
        tag = "body" if m.group(1) in ("b", "skip") else m.group(1)
        keys.append((tag, (p or "").split(":")[0], n))
    return keys
on, off, on2 = {}, {}, {}
seen = {"P": 0, "S": 0, "K7": 0, "K10": 0, "K0": 0, "N": 0, "D": 0, "D12": 0, "L": 0, "O": 0, "Ob": 0, "C": 0, "Cl": 0, "F": 0,
        "Q0": 0, "Q": 0, "Qs": 0, "Qb": 0, "QNk": 0, "QNd": 0}
SMALLCALLERS = re.compile(r'<graph_verb endpoints="subject" verb="--callers=[^"]*"[^>]*><callers [^>]*defs="1" count="[1-8]"')
def first_row_block(t):
    """the name of page 1's first top-level row element after the root (comments skipped)"""
    body = re.sub(r"<!--.*?-->", "", t[len(root(t)):], flags=re.S).lstrip()
    m = re.match(r"<([A-Za-z_][\w-]*)", body); return m.group(1) if m else None
CUR_ROOT = "."
for i, (q, want, what, *where) in enumerate(QS):
    CUR_ROOT = where[0] if where else "."
    a = [f"--for={q}"]
    pon, poff = run(BIN, a, tag="on"), run(BIN, a, {"RIPWIRE_CLASS_BUDGET": "0"}, tag="off")
    on[i], off[i] = text(pon), text(poff)
    # (Z) on a lookup, an exploratory and a cut page (three runs keep the gate's call count down)
    if i in (0, 9, 13):
        say(run(BIN, a, tag="on-again").stdout == pon.stdout, f"(Z) q{i}: two ON runs are byte-identical")
    # (P)
    if on[i] != off[i]: seen["P"] += 1
    ro, rf = root(on[i]), root(off[i])
    if paged(on[i]):
        # page 2 by the root's next= (the same class re-derived from the same words), for (N) on every class
        nx = attr(ro, "next")
        p2 = run(BIN, shlex.split(unesc(nx)), tag="on-page2") if nx else None
        on2[i] = text(p2) if p2 else ""
    if want == EXPLORATORY:
        # (K) the exploratory key, counted only where OFF's page 1 is over the lookup cap: over the exploratory cap the root states it and
        # page 1 fits it; under it, ON is OFF byte for byte; and RIPWIRE_EXPLORATORY_CAP=0 is OFF byte for byte either way
        if len(poff.stdout) > int(LOOKUP):
            size, bb = len(pon.stdout), attr(ro, "budget_bytes")
            if len(poff.stdout) > int(EXPLORATORY):
                say(paged(on[i]) and bb == EXPLORATORY and size <= int(EXPLORATORY),
                    f"(K) q{i} [{what}]: exploratory, page 1 {size} B <= budget_bytes=\"{bb}\", the exploratory cap {EXPLORATORY}")
            else:
                say(pon.stdout == poff.stdout, f"(K) q{i} [{what}]: exploratory under its cap ({size} B), served as under RIPWIRE_CLASS_BUDGET=0")
            seen["K10"] += 1
            pz = run(BIN, a, {"RIPWIRE_EXPLORATORY_CAP": "0"}, tag="explore-off")
            say(pz.stdout == poff.stdout, f"(K) q{i} [{what}]: RIPWIRE_EXPLORATORY_CAP=0 serves it as under RIPWIRE_CLASS_BUDGET=0 ({len(pz.stdout)} B)")
            seen["K0"] += 1
        else:
            print(f"  ....  q{i} [{what}]: exploratory, OFF page 1 {len(poff.stdout)} B is within the lookup cap: no key to read")
    elif paged(on[i]):
        # (S)
        size, bb = len(pon.stdout), attr(ro, "budget_bytes")
        # an answer that states no budget_bytes= gains none (SIZE-PAGE): its page is held to the cap all the same
        say(size <= int(want) and (bb is None or size <= int(bb) <= int(want)),
            f"(S) q{i} [{what}]: page 1 {size} B <= its class cap {want} (budget_bytes=\"{bb}\")")
        seen["S"] += 1
        # (K): the class is read off the cap the root states
        if bb is not None:
            say(bb == want, f"(K) q{i} [{what}]: budget_bytes=\"{bb}\", the lookup cap {want}")
            seen["K7"] += 1
    elif on[i] != off[i]:
        say(len(pon.stdout) <= int(want), f"(S) q{i} [{what}]: the whole ON answer the class steps changed is {len(pon.stdout)} B <= its class cap {want}")
        seen["S"] += 1
    else:
        print(f"  ....  q{i} [{what}]: ON page 1 not paged (route={attr(ro, 'route')}, {len(pon.stdout)} B): no class cap to read")
    # the cut step ran: ON page 1 withholds more than OFF's (a page steps 1-2 alone fit withholds the same)
    stepcut = paged(on[i]) and int(attr(ro, "withheld_bytes") or 0) > (int(attr(rf, "withheld_bytes") or 0) if paged(off[i]) else 0)
    # (N) on every answer either posture pages, and on a whole answer the class budget changed
    if paged(off[i]) or paged(on[i]) or on[i] != off[i]:
        r_off, r_on, r_on2 = rows(off[i]), rows(on[i]), rows(on2.get(i, ""))
        extra = [r for r in r_on if r not in r_off]
        lost = [r for r in r_off if r not in r_on and r not in r_on2]
        twice = [r for r in set(r_on) if r in r_on2 and r_off.count(r) <= 1]   # a row on both pages that OFF holds once
        say(not extra and not lost and not twice,
            f"(N) q{i}: OFF page 1 {len(r_off)} rows = ON page 1 {len(r_on)} + {len([r for r in r_off if r not in r_on])} moved to page 2; extra {extra[:2]} lost {lost[:2]} twice {twice[:2]}")
        seen["N"] += 1
        # (D)
        cut = stepcut or len([r for r in r_off if r not in r_on]) > 0
        had_body = re.search(r"<b\s", re.sub(r"<!\[CDATA\[.*?\]\]>", "", off[i], flags=re.S)) is not None
        if cut:
            say(POINTER in on[i] and (not had_body or 'body_form="pointer"' in ro),
                f"(D) q{i}: rows were cut, and only after the legend pointer{' and the pointer bodies' if had_body else ''} (steps 1-2 before 3)")
            seen["D"] += 1
        elif POINTER in on[i] and on[i] != off[i]:
            seen["D12"] += 1
            print(f"  ....  q{i}: steps 1-2 alone brought page 1 under its cap ({len(pon.stdout)} B <= {attr(ro, 'budget_bytes')}), every OFF page-1 row kept")
    # (L) step 3a: a who-calls lookup whose OFF page 1 holds a small subject callers block keeps it on a cut ON page 1, leading
    if want == LOOKUP and SMALLCALLERS.search(off[i]) and stepcut:
        say(SMALLCALLERS.search(on[i]) is not None and first_row_block(on[i]) == "graph_verb",
            f"(L) q{i}: the cut page keeps its subject callers block and leads with it (first row block <{first_row_block(on[i])}>)")
        seen["L"] += 1
    # (C) / (F): the spelled postures on every lookup page 1 the default caps
    if want == LOOKUP and paged(on[i]) and attr(ro, "budget_bytes") == LOOKUP:
        for flag in ("--legend=compact", "--legend=dict"):
            pc = run(BIN, a + [flag], tag="compact")
            say(len(pc.stdout) <= int(LOOKUP) and pc.stdout == pon.stdout,
                f"(C) q{i} {flag}: page 1 {len(pc.stdout)} B <= {LOOKUP} and byte-identical to the flagless page 1 ({len(pon.stdout)} B)")
            seen["C"] += 1
        pl = run(BIN, a + ["--legend=last"], tag="last"); tl = text(pl); rl = root(tl)
        say(len(pl.stdout) <= int(LOOKUP) and attr(rl, "budget_bytes") == LOOKUP and POINTER not in tl and "--legend=last" in unesc(attr(rl, "next") or ""),
            f"(C) q{i} --legend=last: page 1 {len(pl.stdout)} B <= {LOOKUP} (budget_bytes=\"{attr(rl, 'budget_bytes')}\"), whole legend kept, next= spells --legend=last")
        seen["Cl"] += 1
        pf = run(BIN, a + ["--legend=full"], tag="full"); tf = text(pf)
        same = pf.stdout == pon.stdout and pf.returncode == pon.returncode
        whole = len(pf.stdout) <= int(LOOKUP) and POINTER not in tf
        say(same or whole,
            f"(F) q{i} --legend=full: {len(pf.stdout)} B, {'the flagless page 1 byte for byte' if same else 'the whole full-legend answer' if whole else 'NEITHER the flagless page nor within the cap'}")
        seen["F"] += 1
    # (O)
    say(POINTER not in off[i] and 'body_form="pointer"' not in rf,
        f"(O) q{i}: OFF serves no class step (no pointer-only legend, no pointer bodies; budget_bytes=\"{attr(rf, 'budget_bytes')}\")")
    seen["O"] += 1
    if BASE:
        # --no-cache on both: two builds sharing one cache read each other's records and say so on stderr
        pb, po = run(BASE, a + ["--no-cache"], tag="base"), run(BIN, a + ["--no-cache"], {"RIPWIRE_CLASS_BUDGET": "0"}, tag="off-nocache")
        same = pb.stdout == po.stdout and pb.stderr == po.stderr and pb.returncode == po.returncode
        say(same, f"(O) q{i}: RIPWIRE_CLASS_BUDGET=0 is byte-identical to the base build (stdout+stderr+rc)")
        seen["Ob"] += 1
    # (X)
    if subprocess.run(["sh", "-c", "command -v xmllint"], capture_output=True).returncode == 0:
        for name, t in (("on", on[i]), ("off", off[i]), ("on page 2", on2.get(i, ""))):
            if t:
                r = subprocess.run(["xmllint", "--noout", "-"], input=t.encode(), capture_output=True)
                say(r.returncode == 0, f"(X) q{i} {name}: well-formed")
# (Q) ORD (EXPLORE-CAP-BUILD item 5): an exploratory page 1 that cuts rows reorders the tail rows it holds and moves the question-sites
# block to page 2; RIPWIRE_CAP_ORDER=0 is the plain cut
ORD_BASE = os.environ.get("ORD_BASE_BIN", "")
for i, (q, want, what, *where) in enumerate(QS):
    if want != EXPLORATORY or not paged(on[i]):
        continue
    CUR_ROOT = where[0] if where else "."
    a = [f"--for={q}"]
    po = run(BIN, a, {"RIPWIRE_CAP_ORDER": "0"}, tag="ord-off"); t0 = text(po); r0 = root(t0)
    tail0, tail1 = re.search(r"<tail\b[^>]*>", t0), re.search(r"<tail\b[^>]*>", on[i])
    say(not (tail0 and "cut_first=" in tail0.group(0)) and "qs" not in (attr(r0, "deferred") or "").split(),
        f"(Q0) q{i}: RIPWIRE_CAP_ORDER=0 states no cut_first= and moves no question-sites block")
    seen["Q0"] += 1
    if ORD_BASE:   # the parent build capped exploratory pages at 12000 B; with ORD the default is 10000 B
        pb, pp = run(ORD_BASE, a, tag="ord-base"), run(BIN, a, {"RIPWIRE_CAP_ORDER": "0", "RIPWIRE_EXPLORATORY_CAP": "12000"}, tag="ord-off-12k")
        say(pb.stdout == pp.stdout and pb.returncode == pp.returncode,
            f"(Q0) q{i}: RIPWIRE_CAP_ORDER=0 RIPWIRE_EXPLORATORY_CAP=12000 is byte-identical to ORD_BASE_BIN")
        seen["Qb"] += 1
    if not (tail1 and "cut_first=" in tail1.group(0)):
        continue
    seen["Q"] += 1
    nx0 = attr(r0, "next")
    t02 = text(run(BIN, shlex.split(unesc(nx0)), {"RIPWIRE_CAP_ORDER": "0"}, tag="ord-off-p2")) if nx0 else ""
    r1, r2, o1, o2 = set(rows(on[i])), set(rows(on2.get(i, ""))), set(rows(t0)), set(rows(t02))
    say(r1 <= o1 | o2 and o1 <= r1 | r2,
        f"(Q) q{i}: order only: page 1 holds no row past the plain pages 1-2 ({len(r1 - o1 - o2)}), every plain page-1 row is on page 1 or 2 ({len(o1 - r1 - r2)} lost); {tail1.group(0)[:80]}")
    tl = text(run(BIN, a + ["--legend=last"], tag="ord-last"))
    say('cut_first="' not in tl or "<!-- tail cut_first=:" in tl, f"(Q) q{i}: --legend=last defines cut_first= wherever its page 1 carries it")
    qs0 = re.search(r"<!-- qs:.*</qs>", t0, flags=re.S)
    if qs0 and "<qs " not in on[i]:
        seen["Qs"] += 1
        say("qs" in (attr(root(on[i]), "deferred") or "").split() and qs0.group(0) in on2.get(i, ""),
            f"(Q) q{i}: the question-sites block ({len(qs0.group(0))} B) left page 1 for page 2: deferred= names qs and page 2 carries it whole")
# (QN) DEFERRED-NEEDS-NEXT (CodeRabbit #1009 #7): a page 1 whose deferred= names qs carries the next= that serves the block, and page 2
# carries it; when the block's bytes were the whole overflow (page 1 holds every row without it) the block stays on page 1. Red on
# d0d7aabfa: these src/infra questions said deferred="qs" with no next=/pages= and the 5 question-sites entries were lost.
QN = ["how is the emit fallback chosen when print is missing", "what happens when the output ceiling is exceeded",
      "how does strkern pick the SIMD kernel", "how are environment knobs parsed"]
CUR_ROOT = "src/infra"
for j, q in enumerate(QN):
    t = text(run(BIN, [f"--for={q}", "--no-cache"], tag="qn")); r = root(t)
    if not r:
        say(False, f"(QN) n{j}: no <ctx> page 1"); continue
    if "<qs " in t:
        seen["QNk"] += 1
        say("qs" not in (attr(r, "deferred") or "").split(), f"(QN) n{j}: the question-sites block rides page 1 and deferred= does not name it")
        continue
    if "qs" not in (attr(r, "deferred") or "").split():
        print(f"  ....  n{j} [{q[:50]}]: no question-sites block on this page"); continue
    seen["QNd"] += 1
    nx = attr(r, "next")
    t2 = text(run(BIN, shlex.split(unesc(nx)) + ["--no-cache"], tag="qn-p2")) if nx else ""
    say(nx is not None and "<qs " in t2, f"(QN) n{j}: deferred=\"qs\" with next={nx!r} whose page 2 carries the block ({'<qs ' in t2})")
# an arm keeps its meaning; --version
CUR_ROOT = "."
arm = run(BIN, [f"--for={QS[13][0]}"], {"RIPWIRE_PAGE_BUDGET": "9000"}, tag="arm9000")
say(attr(root(text(arm)), "budget_bytes") == "9000" and POINTER not in text(arm), '(O) RIPWIRE_PAGE_BUDGET=9000: budget_bytes="9000", no class step')
def ver(env): return subprocess.run([BIN, "--version"], capture_output=True, text=True, env={**{k: v for k, v in os.environ.items() if not k.startswith("RIPWIRE_")}, **env}).stdout
say("classbudget=on" in ver({}) and "classbudget=off" in ver({"RIPWIRE_CLASS_BUDGET": "0"}) and "classbudget=off" in ver({"RIPWIRE_PAGE_BUDGET": "9000"}),
    "(O) --version: classbudget=on by default, off under RIPWIRE_CLASS_BUDGET=0 and under a RIPWIRE_PAGE_BUDGET arm")
print(f"  counts: ON != OFF on {seen['P']} of {len(QS)}; capped pages {seen['S']}; lookup-cap keys {seen['K7']}, exploratory keys {seen['K10']} (OFF switch {seen['K0']}); "
      f"row censuses {seen['N']}; cut pages {seen['D']}; steps-1-2-only pages {seen['D12']}; who-calls leads {seen['L']}; base compares {seen['Ob']}")
for name, k in (("(P) questions where the switch changes the answer", "P"), ("(S) capped pages", "S"), ("(K) lookup-cap keys", "K7"),
                ("(K) exploratory keys", "K10"), ("(K) exploratory keys under RIPWIRE_EXPLORATORY_CAP=0", "K0"), ("(N) row censuses", "N"), ("(D) cut pages", "D"), ("(D) pages steps 1-2 alone brought under", "D12"), ("(L) cut who-calls pages with a subject callers block", "L"),
                ("(O) off answers", "O"), ("(C) spelled compact/dict lookup pages", "C"), ("(C) spelled last lookup pages", "Cl"), ("(F) spelled full lookup pages", "F"),
                ("(Q0) plain-cut pages", "Q0"), ("(Q) reordered cut pages", "Q"), ("(Q) question-sites blocks moved to page 2", "Qs"),
                ("(QN) src/infra pages that keep the question-sites block on page 1", "QNk")):
    say(seen[k] > 0, f"{name}: {seen[k]} seen (an arm that saw nothing fails)")
rcf = os.path.join(WORK, "rc_fail.txt")
say(not os.path.exists(rcf), "(R) every run exited 0" + ("" if not os.path.exists(rcf) else ": " + open(rcf).read().strip().replace("\n", "; ")[:400]))
print("classbudgetcheck: " + ("PASS" if fails == 0 else f"FAIL ({fails})"))
sys.exit(1 if fails else 0)
PY
