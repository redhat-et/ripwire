#!/usr/bin/env bash
# corelegendcheck.sh — θ5 (lane THETA5, 2026-11-24; PLAN_071 §1.5): THE DEFAULT --for PAGE 1 CARRIES THE CORE LEGEND (src/forpages.h).
#
# Page 1 of the defaulted CLI posture keeps the first (schema) comment of the document legend, cut at a "; " clause boundary to at
# most 1 KiB INCLUDING a pointer to the full legend (the same call with --legend=last), and gives the freed bytes to rows. A spelled
# posture, MCP, --page-bytes=0 and RIPWIRE_NO_CORE_LEGEND keep today's full page-1 legend.
#
# Arms:
#   (C0) PREMISE: the fixture answer is paged (>= 2 pages) and its full page-1 legend is over 1 KiB — without both, (C1)/(C3) are
#        vacuous; the checker COUNTS the legend comments it read and fails on zero
#   (C1) the default page 1's document legend (every comment after the last row block, less the row-line clauses
#        forrowlines.h, and READ-NARROW-A's forreadnarrow.h, write after paging) is the schema comment (<= 1024 B, carrying the full-legend pointer) plus at most one
#        paging/act comment (<= 512 B)
#   (C1n) negative control: the same checker on page 1 with the pointer removed fails, and on the --legend=last page 1 (the full
#        legend, > 1 KiB) fails
#   (C2) the pointer works: --legend=last's page 1 carries the page clause (page=K of pages=N) and a legend over 1 KiB
#   (C10) THE DATA NOTES SURVIVE THE CUT (lane CORE-NOTES, 2026-11-27): a " [label: ...]" note is this ANSWER'S DATA, not a
#        definition, so the pointer cannot stand in for it -- following it RE-DERIVES the datum instead of reading it back. Every
#        note the full (--legend=last) page 1 carries is in the core schema comment too, on the default fixture and on the
#        --adaptive one (two notes, so the multi-note walk is exercised), and that comment still meets (C1)'s bounds: the notes are
#        charged to the same 1 KiB and displace definition clauses. COUNTS the notes it read and fails on zero. Before this arm the
#        notes sat in the comment's last bytes and were the FIRST thing the cut dropped -- a default --adaptive run disclosed no
#        narrowing at all. (C10n) the same comparison against a core page with its note tail stripped fails
#   (C11) THE DATA NOTES ARE THE SCHEMA COMMENT'S LAST CLAUSES, on the one path that appends a DEFINITION clause late:
#        the degraded header (kForDegradedBundleNote, reached with forautobodycheck #11's RIPWIRE_FAULT_CHARGE_BUFFER=1 and
#        compiled out under NDEBUG, where this arm SKIPs). (C10) can only hold if the walk forpages.h coreNoteTailAt makes
#        -- back from the end over " [label: text]" runs -- reaches them, and a clause appended AFTER them ends that walk on
#        prose. This arm runs the walk here, over the degraded comment, and requires it to recover every note. (C11n) the same
#        walk over that comment respelled the pre-fix way (the degrade clause moved back behind the notes) recovers none
#   (C3) REFILL, never growth: the default page 1 (rows as lines, as served) is no larger than --legend=last's page 1 (today's: the
#        page budget off), and its withheld_bytes= is <= (it holds at least the rows the full-legend page 1 holds)
#   (C4) the switch: RIPWIRE_NO_CORE_LEGEND=1 serves --legend=last's page 1 byte for byte, but for the --legend=last its next= names (C9)
#        and the root's est_tokens= / budget_bytes= digits that price and cap it; --page-bytes=0 is unchanged by the core
#   (C5) ROW IDENTITY under the core: following next= to the last page, every page's <d>/<t> rows joined equal the
#        --page-bytes=0 answer's rows in order; (C5n) dropping one row makes it fail. A sigs pointer row may differ by READ-NARROW-A's
#        range alone (src/forreadnarrow.h decoratePointers writes l= e= while the page stays under ITS ceiling, so the whole answer can
#        carry a range page 1 had no room for): ` l="L" e="E"` after sym= on one side only; a range on both sides must match
#   (C6) a one-page default answer carries the core legend too, and every default page is well-formed XML
#   (C8) CORE + PAGING/ACT (owner 11-24, CLAUDE.md G4): every paging/act attribute page 1 carries is DEFINED on page 1 — the root's
#        page= pages= withheld_bytes= continued= deferred= next= root= at=, the act line's read=, and demote's ptr= when a sigs <t> has
#        none — on the paged page 1 and on a one-page answer; (C8n) page 1 with its paging/act comment removed fails
#   (C7) THE CUT IS FORM-INDEPENDENT: page 1 in the line form and in the element form (RIPWIRE_NO_ROWLINES) ends at the same row
#        (equal withheld_bytes=), so the row form stays a lossless re-spelling (rowlinescheck (L1)) and next= needs no --rows=
#   (C9) A SPELLED POSTURE KEEPS ITS PLAN (CR #740): page 1 of --legend=last names --legend=last in next= (a continuation without it
#        is cut under the core-legend refill, and the rows between the two cuts land on no page); --legend=compact and --legend=dict
#        ARE the default posture (LEGEND-FLAG-BUDGET, 12-04: core legend, class budget): their page 1 is the default page 1 byte for
#        byte and, like the default, their next= names no --legend; following the --legend=last chain to the last page delivers the
#        --page-bytes=0 rows in order.
#        COUNTS the next= calls it read and fails on zero
# (C1), (C3) and (C6) run in the shipped row-line form too (CR #740 nitpick); (C5) and (C9)'s row identity read element rows.
set -u
export RIPWIRE_NO_ROWLINES=1   # (C5)/(C9) read rows as elements; (C1)/(C3)/(C6) also read the line form (env -u below)
unset RIPWIRE_NO_CORE_LEGEND
export RIPWIRE_CLASS_BUDGET=0   # CLASS-BUDGET off: this gate pins the core legend page 1 (test/classbudgetcheck.sh pins its pointer step)
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
if [ ! -x "$BIN" ]; then echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; fi
command -v python3 >/dev/null 2>&1 || { echo "corelegendcheck: python3 required"; exit 2; }
fail=0
no(){ printf '  FAIL  %s\n' "$1"; fail=1; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "corelegendcheck: BIN=$BIN"
cd "$ROOT" || exit 2
TASK="legend posture answer first ordering of blocks"

"$BIN" . --for="$TASK"                                   >"$WORK/core_1.xml" 2>/dev/null
"$BIN" . --for="$TASK" --legend=last                     >"$WORK/last_1.xml" 2>/dev/null
RIPWIRE_NO_CORE_LEGEND=1 "$BIN" . --for="$TASK"          >"$WORK/knob_1.xml" 2>/dev/null
"$BIN" . --for="$TASK" --page-bytes=0                    >"$WORK/whole.xml" 2>/dev/null
RIPWIRE_NO_CORE_LEGEND=1 "$BIN" . --for="$TASK" --page-bytes=0 >"$WORK/whole_knob.xml" 2>/dev/null
"$BIN" . --for="$TASK" --page-bytes=100000000            >"$WORK/onepage.xml" 2>/dev/null
env -u RIPWIRE_NO_ROWLINES "$BIN" . --for="$TASK"                 >"$WORK/lines_1.xml" 2>/dev/null
# (C3) reads TODAY'S full-legend page 1: SIZE-PAGE (src/forpages.h capLegend) shortens the full legend's budget_bytes= reading on a
# capped page, a clause the core legend never carries, so the ON --legend=last page is smaller than the page the refill fills to
env -u RIPWIRE_NO_ROWLINES RIPWIRE_PAGE_BUDGET=0 "$BIN" . --for="$TASK" --legend=last   >"$WORK/lines_last_1.xml" 2>/dev/null
env -u RIPWIRE_NO_ROWLINES "$BIN" . --for="$TASK" --page-bytes=100000000 >"$WORK/lines_onepage.xml" 2>/dev/null
for p in compact dict; do "$BIN" . --for="$TASK" --legend=$p >"$WORK/${p}_1.xml" 2>/dev/null; done
# (C10): the same task with --adaptive, whose answer carries TWO data notes (adaptive + doc mentions) back to back
"$BIN" . --for="$TASK" --adaptive                        >"$WORK/anote_1.xml" 2>/dev/null
"$BIN" . --for="$TASK" --adaptive --legend=last           >"$WORK/anote_last_1.xml" 2>/dev/null
# (C11): the degraded header is the one path that appends a definition clause (kForDegradedBundleNote) where the data notes
# end. The fault switch is compiled out of an NDEBUG binary, so read the flavour from --version (forautobodycheck #11's
# reading) and SKIP rather than pass blind. test/fixture, not '.', is where the fault path still emits notes beside it.
DG_FLAVOUR="$( "$BIN" --version 2>/dev/null | sed -nE 's/^[^(]*\(([^,)]*).*/\1/p' )"
case "$DG_FLAVOUR" in
    Release|RelWithDebInfo|MinSizeRel)
        printf '  SKIP  (C11) the charge-buffer fault switch is compiled out of this %s (NDEBUG) binary -- the plain-flavour leg proves it\n' "$DG_FLAVOUR" ;;
    *)
        env -u RIPWIRE_NO_ROWLINES RIPWIRE_FAULT_CHARGE_BUFFER=1 "$BIN" test/fixture --for=parseConfig --adaptive --no-cache >"$WORK/degraded_1.xml" 2>/dev/null ;;
esac
follow(){   # follow next= from $WORK/$1_1.xml to the last page (pasteable shell: shlex, never by hand); pages served -> $1.n
    local k=1 nx   # $2..: the env(1) arguments every continuation runs under
    while :; do
        nx="$( python3 -c 'import re,sys,html; d=open(sys.argv[1],encoding="utf-8").read(); m=re.match(r"<ctx\b[^>]*?\snext=\"([^\"]*)\"",d); print(html.unescape(m.group(1)) if m else "")' "$WORK/$1_$k.xml" )"
        [ -n "$nx" ] || break
        [ "$k" -lt 60 ] || break
        env "${@:2}" python3 -c 'import shlex,sys,subprocess; a=shlex.split(sys.argv[3]); sys.exit(subprocess.run([sys.argv[1], "."]+a, stdout=open(sys.argv[2],"wb"), stderr=subprocess.DEVNULL).returncode)' \
            "$BIN" "$WORK/$1_$(( k + 1 )).xml" "$nx" || break
        k=$(( k + 1 ))
    done
    echo "$k" >"$WORK/$1.n"
}
follow core RIPWIRE_NO_ROWLINES=1; mv "$WORK/core.n" "$WORK/pages.n"
follow last RIPWIRE_NO_ROWLINES=1
follow lines -u RIPWIRE_NO_ROWLINES   # the shipped form, for (C6)'s xmllint

python3 - "$WORK" <<'PY'
import re, sys, os, glob, subprocess, shlex, html
W = sys.argv[1]; bad = 0
POINTER = "FULL LEGEND (every definition): this call with the legend=last flag"
ROWCLAUSES = ("<!-- sigs rseq=1:", "<!-- sigs/tail rows are lines:", "<!-- 'P L-E SYMS' is")   # READ-NARROW-A: the ranged-pointer line's clause (forreadnarrow.h), written after paging as the other two
def rd(p): return open(p, encoding="utf-8").read()
def say(okay, msg):
    global bad
    print(("  PASS  " if okay else "  FAIL  ") + msg); bad |= (not okay)
def doc_legend(t):
    """the trailing run of top-level comments before </ctx>, less the row-line clauses; -> (bytes, count)"""
    body = t[: t.rfind("</ctx>")]
    comments = []
    while body.endswith("-->"):
        s = body.rfind("<!--"); comments.insert(0, body[s:]); body = body[:s]
    kept = [c for c in comments if not c.startswith(ROWCLAUSES)]
    return "".join(kept), len(kept)
def core_ok(t):
    leg, n = doc_legend(t)
    cs = re.findall(r"<!--.*?-->", leg, re.S)
    ok = 1 <= n <= 2 and len(cs[0].encode()) <= 1024 and POINTER in cs[0] and all(len(c.encode()) <= 512 for c in cs[1:])
    return ok, len(leg.encode()), n
PAGING = ("page", "pages", "withheld_bytes", "continued", "deferred", "next", "root", "at")
def undefined(t):
    """paging/act attributes page t carries with no `name=` spelled in its comments; -> (missing, how many it checked)"""
    comments = " ".join(re.findall(r"<!--.*?-->", t, re.S))
    root = t[: t.find(">") + 1]
    need = [a for a in PAGING if re.search(r"\s" + a + r'="', root)]
    m = re.search(r"<act\b[^>]*\sread=", t)
    if m: need.append("read")
    sg = re.search(r"<sigs\b.*?</sigs>", re.sub(r"<!--.*?-->", "", t, flags=re.S), re.S)
    if sg and re.search(r"<t\b(?![^>]*\sptr=)[^>]*>", sg.group(0)): need.append("ptr")
    return [a for a in need if not re.search(r"(?<![a-z_])" + a + "=", comments)], len(need)
def root_int(t, a):
    m = re.match(r'<ctx\b[^>]*?\s' + a + r'="(\d+)"', t); return int(m.group(1)) if m else None
core, last, knob = rd(W + "/core_1.xml"), rd(W + "/last_1.xml"), rd(W + "/knob_1.xml")
pages = int(open(W + "/pages.n").read())
lleg, ln = doc_legend(last)
say(pages >= 2 and len(lleg.encode()) > 1024 and ln > 0, f"(C0) premise: {pages} pages, full page-1 legend {len(lleg.encode())} B in {ln} comments (> 1 KiB)")
okc, nb, nc = core_ok(core)
cs = [len(c.encode()) for c in re.findall(r"<!--.*?-->", doc_legend(core)[0], re.S)]
say(okc, f"(C1) default page 1 legend {nb} B in {nc} comment(s) {cs}: schema <= 1024 B with the full-legend pointer, paging/act <= 512 B")
okl, nbl, ncl = core_ok(rd(W + "/lines_1.xml"))
say(okl, f"(C1) row-line form (as served): page 1 legend {nbl} B in {ncl} comment(s), the same core bounds")
say(not core_ok(core.replace(POINTER, ""))[0], "(C1n) the checker fails page 1 with the pointer removed")
say(not core_ok(last)[0], "(C1n) the checker fails the full-legend (--legend=last) page 1")
say("<!-- page=K of pages=N:" in last and len(lleg.encode()) > 1024, "(C2) --legend=last page 1 carries the page clause and the full legend")
# (C10) the data-note tail. A note is " [label: text]" with no ']' inside it -- the shape every emitter writes
# (verbs_for.h/mcpverbs.h formatTo sites) and the shape forpages.h coreNoteTailAt holds back from the clause cut.
NOTE = re.compile(r" \[[a-z][a-z ]*: [^\]]*\]")
def notes_of(t):
    return NOTE.findall(doc_legend(t)[0])
def schema_of(t):
    cs = re.findall(r"<!--.*?-->", doc_legend(t)[0], re.S)
    return cs[0] if cs else ""
anote, anote_last = rd(W + "/anote_1.xml"), rd(W + "/anote_last_1.xml")
for name, cf, lf, least in (("default", core, last, 1), ("--adaptive", anote, anote_last, 2)):
    want, have = notes_of(lf), schema_of(cf)
    miss = [n for n in want if n not in have]
    say(len(want) >= least and not miss,
        f"(C10) {name} page 1: {len(want)} data note(s) in the full legend, all in the core schema comment; lost: {miss}")
oka, nba, nca = core_ok(anote)
say(oka, f"(C10) --adaptive page 1 legend {nba} B in {nca} comment(s): the notes are charged to the same 1 KiB, (C1) bounds held")
stripped = NOTE.sub("", anote)
say([n for n in notes_of(anote_last) if n not in schema_of(stripped)] != [],
    "(C10n) the comparison fails a core page with its data-note tail stripped")
# (C11) the walk itself, mirroring forpages.h coreNoteTailAt: back from the end while the text ends in ']', over runs
# of " [label: text]" that hold no ']' and do carry ": ". Whatever it returns is what survives the 1 KiB clause cut.
DEGRADE = "; reason=degraded: "
def note_tail(inner):
    at = len(inner)
    while at > 0 and inner[at - 1] == "]":
        o = inner.rfind(" [", 0, at - 1)
        if o < 0:
            break
        body = inner[o + 2:at - 1]
        if "]" in body or ": " not in body:
            break
        at = o
    return inner[at:]
def first_comment(t):
    """the document's FIRST comment -- the schema one. Not doc_legend: on the faulted path the answer's last element is
    <syms held="uncaptured"/>, so the trailing-comment run is empty and the schema comment is not in it."""
    cs = re.findall(r"<!--.*?-->", t, re.S)
    return cs[0] if cs else ""
def inner_of(t):
    s = first_comment(t)
    return s[4:-3].rstrip() if s.endswith("-->") else s
dgp = W + "/degraded_1.xml"
if os.path.exists(dgp):
    dg = inner_of(rd(dgp))
    dn = NOTE.findall(first_comment(rd(dgp)))
    kept = note_tail(dg)
    lost = [n for n in dn if n not in kept]
    say(DEGRADE in dg and len(dn) >= 1 and not lost,
        f"(C11) degraded header: the reason=degraded clause and {len(dn)} data note(s) in one comment, and the "
        f"coreNoteTailAt walk recovers all of them ({len(kept)} B of tail); lost: {lost}")
    # (C11n) THE SAME WALK LOSES THEM when that clause sits behind the notes. On a fixed binary the comment has to be
    # respelled to get there (lift the clause out, re-append it after the note run); on a binary that still emits the
    # pre-fix order the text already IS that case, so the control reads it as served. Either way it asserts the loss,
    # which is what makes (C11) non-vacuous -- measured against a pre-lane binary, where (C11) reds with 0 B of tail.
    at = dg.find(DEGRADE)
    end = dg.find(" [", at) if at >= 0 else -1
    if at >= 0 and end > at:
        pre, how = dg[:at] + dg[end:] + dg[at:end], "respelled behind the notes"
    elif at > 0 and dn and dg.rfind(dn[-1]) < at:
        pre, how = dg, "already behind the notes, as served"
    else:
        pre, how = "", ""
    say(bool(how) and not [n for n in dn if n in note_tail(pre)],
        f"(C11n) the same walk recovers none with the degrade clause {how or 'MOVED: neither spelling could be read'}")
lc, ll = rd(W + "/lines_1.xml"), rd(W + "/lines_last_1.xml")
cw, lw = root_int(lc, "withheld_bytes"), root_int(ll, "withheld_bytes")
say(len(lc.encode()) <= len(ll.encode()) and cw is not None and lw is not None and cw <= lw,
    f"(C3) refill: page 1 as served {len(lc.encode())} B <= {len(ll.encode())} B; withheld_bytes {cw} <= {lw}")
def unposture(t):   # --legend=last's page 1 less the posture its next= names and the est_tokens= digits that price those bytes
    t = re.sub(r'(<ctx\b[^>]*?\snext="[^"]*?) --legend=last', r"\1", t, count=1)
    t = re.sub(r'(<ctx\b[^>]*?\sbudget_bytes=")\d+', r"\g<1>N", t, count=1)   # SIZE-PAGE: the page cap counts those bytes too
    return re.sub(r'(<ctx\b[^>]*?\sest_tokens=")\d+', r"\g<1>N", t, count=1)
say(knob != last and unposture(knob) == unposture(last),
    "(C4) RIPWIRE_NO_CORE_LEGEND=1 page 1 == --legend=last page 1, byte for byte but for next='s --legend=last and the est_tokens= / budget_bytes= digits")
say(rd(W + "/whole.xml") == rd(W + "/whole_knob.xml"), "(C4) --page-bytes=0 is untouched by the core legend")
ROW = re.compile(r"<d\b[^>]*>.*?</d>|<t\b[^>]*/>", re.S)
def rows(t): return ROW.findall(re.sub(r"<!--.*?-->", "", t, flags=re.S))
RANGE = re.compile(r'^(<t\b[^>]*?\ssym="[^"]*") l="\d+" e="\d+"')
def same_rows(a, b):   # equal, or equal but for one side's READ-NARROW-A range (never two different ranges); returns (ok, rows so differing)
    if len(a) != len(b): return False, 0
    ranged = 0
    for x, y in zip(a, b):
        if x == y: continue
        bx, by = RANGE.sub(r"\1", x), RANGE.sub(r"\1", y)
        if bx != by or (bx != x and by != y): return False, ranged
        ranged += 1
    return True, ranged
joined = [r for k in range(1, pages + 1) for r in rows(rd(f"{W}/core_{k}.xml"))]
whole = rows(rd(W + "/whole.xml"))
ok5, rg5 = same_rows(joined, whole)
say(len(whole) > 0 and ok5, f"(C5) row identity: {len(joined)} rows over {pages} pages == {len(whole)} whole-answer rows ({rg5} differ by a pointer range alone)")
say(not same_rows(joined[:-1], whole)[0], "(C5n) a page chain with one row dropped fails the identity")
nrw = sum(1 for r in whole if RANGE.sub(r"\1", r) != r)
twin = [RANGE.sub(r'\1 l="1" e="2"', r) for r in whole]
say(nrw == 0 or not same_rows(twin, whole)[0], f"(C5n) a row whose range differs between the two sides fails the identity ({nrw} ranged whole-answer rows)")
one = rd(W + "/onepage.xml")
say(' page="' not in one[:one.find(">")] and core_ok(one)[0], "(C6) a one-page default answer is served whole with the core legend")
lone = rd(W + "/lines_onepage.xml")
say(' page="' not in lone[:lone.find(">")] and core_ok(lone)[0], "(C6) row-line form: a one-page default answer is served whole with the core legend")
xs = sorted(glob.glob(W + "/core_*.xml")) + sorted(glob.glob(W + "/lines_*.xml")) + [W + "/onepage.xml"]
for p in xs:
    r = subprocess.run(["xmllint", "--noout", p], capture_output=True)
    if r.returncode: say(False, f"(C6) {p.rsplit('/',1)[1]} is not well-formed: {r.stderr[:200]!r}")
lpages = len(glob.glob(W + "/lines_[0-9]*.xml"))
say(lpages == pages == int(open(W + "/lines.n").read()) and len(xs) == 2 * pages + 3,
    f"(C6) every default page parsed (xmllint): {len(xs)} documents, {pages} element + {lpages} row-line pages")
for name, t in (("paged page 1", core), ("one-page answer", one)):
    miss, n = undefined(t)
    say(n >= 3 and not miss, f"(C8) {name}: {n} paging/act attributes carried, undefined: {miss}")
pa = [c for c in re.findall(r"<!--.*?-->", doc_legend(core)[0], re.S) if "withheld_bytes=" in c]
say(len(pa) == 1 and undefined(core.replace(pa[0], ""))[0] != [], "(C8n) page 1 with its paging/act comment removed fails (C8)")
ew = root_int(core, "withheld_bytes")
say(cw is not None and cw == ew, f"(C7) one cut in both row forms: withheld_bytes lines {cw} == elements {ew}")
def next_of(t):
    m = re.match(r'<ctx\b[^>]*?\snext="([^"]*)"', t); return html.unescape(m.group(1)) if m else None
seen, wrong = 0, []
lpn = int(open(W + "/last.n").read())
for posture, files in (("last", [f"{W}/last_{k}.xml" for k in range(1, lpn + 1)]), ("compact", [W + "/compact_1.xml"]), ("dict", [W + "/dict_1.xml"])):
    for f in files:
        nx = next_of(rd(f))
        if nx is None: continue
        seen += 1
        want = "--legend=last" if posture == "last" else None   # compact / dict: the default posture, whose next= names no --legend
        legends = [a for a in shlex.split(nx) if a.startswith("--legend")]
        if legends != ( [want] if want else [] ): wrong.append(f"{posture} {f.rsplit('/',1)[1]}: {nx}")
say(seen >= 3 and not wrong, f"(C9) {seen} spelled-posture next= call(s) read: --legend=last names itself, compact and dict name no --legend; wrong: {wrong}")
say(rd(W + "/compact_1.xml") == rd(W + "/core_1.xml"), "(C9) --legend=compact page 1 == the default page 1, byte for byte (next= included)")
say(rd(W + "/dict_1.xml") == rd(W + "/compact_1.xml"), "(C9) --legend=dict page 1 == --legend=compact page 1, byte for byte (next= included)")
dn = [next_of(rd(f"{W}/core_{k}.xml")) for k in range(1, pages + 1)]
dn = [x for x in dn if x is not None]
say(len(dn) >= 1 and not any("--legend" in x for x in dn), f"(C9) {len(dn)} default next= call(s) read, none names a --legend (the default call is unchanged)")
ljoined = [r for k in range(1, lpn + 1) for r in rows(rd(f"{W}/last_{k}.xml"))]
ok9, rg9 = same_rows(ljoined, whole)
say(lpn >= 2 and ok9, f"(C9) --legend=last chain: {len(ljoined)} rows over {lpn} pages == {len(whole)} whole-answer rows ({rg9} differ by a pointer range alone)")
sys.exit(1 if bad else 0)
PY
[ $? -eq 0 ] || no "an arm above failed"
[ "$fail" -eq 0 ] && echo "corelegendcheck: PASS" || echo "corelegendcheck: FAIL"
exit "$fail"
