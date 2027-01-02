#!/usr/bin/env python3
"""Regenerate the ripwire command showcase against the CURRENT binary. Successor to runner.py."""
import subprocess, time, os, re, sys, json, tempfile, shutil, shlex, html

# No absolute machine paths here: test/ is a SHIP path and ripwirepubliccheck greps it for home-dir
# prefixes. REPO is derived from this script's own location; SCRATCH is a per-run temp dir (override
# via RIPWIRE_SHOWCASE_SCRATCH to keep the sandbox around for inspection).
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCRATCH = os.environ.get("RIPWIRE_SHOWCASE_SCRATCH") or tempfile.mkdtemp(prefix="ripwire_showcase_")
BIN = "./build/ripwire"
ABIN = os.path.join(REPO, "build", "ripwire")
DIRTY = os.path.join(SCRATCH, "dirty")          # throwaway --local clone with ONE deliberate regression
CLEAN = os.path.join(SCRATCH, "clean")          # throwaway clean clone: seeds the --show-stale contrast pair
AUX = os.path.join(SCRATCH, "aux")

# The capture is a SHIPPED document, so it goes through the SAME public-export scrub docs/COMMANDS.md
# is built with — imported, not re-spelled, so the two can never drift apart and a new leak shape has
# exactly one place to be fixed. A missing scrub must be a hard stop, never a silently unscrubbed
# write: that failure would ship the leak while looking like a successful regeneration.
sys.path.insert(0, os.path.join(REPO, "docs"))
try:
    import docs_commands_build as exportscrub
except ImportError as exc:
    sys.exit(f"showcase_capture: cannot import the export scrub from docs/docs_commands_build.py ({exc}) — "
             f"refusing to write an unscrubbed capture")
if not exportscrub.scratch_outside_repo( REPO, SCRATCH ):
    sys.exit(f"showcase_capture: the scratch dir is inside the repo ({SCRATCH}) — it would publish as ./… paths, "
             f"not <scratch>; point RIPWIRE_SHOWCASE_SCRATCH outside the checkout")
os.makedirs(AUX, exist_ok=True)

# --- formatting (defined HERE, above the command table, because the --in=DIR case DERIVES its own
# --since window from what the PUBLISHED block shows — see chooseInWindow below — and cannot do that
# with the formatters defined after the table that needs them) ------------------------------------
def explode(text):
    """Re-wrap minified single-line XML/JSON at tag seams for display (real output is one line).

    A long line is XML to re-wrap when it CONTAINS a tag seam, not only when it STARTS with one
    (SHOWCASE-TAIL-SEAM, 2026-11-20, IN5). The seam test used to be `startswith("<")`, which cannot see the
    line that CLOSES an answer whose last payload is a CDATA body: the raw line reads
    `}]]></b></fold><tail total=…><t …></tail><!-- legend --></ctx>` and begins with the body's own `}`. It
    was therefore left whole — one 300-byte-truncated display line — so the entire tail of an answer-first
    `--for` document, its trailing LEGEND included, never became display lines at all and
    trailing_legend_start had nothing it could keep. MEASURED on this repo's own
    `--for="tree-sitter parse of a source file" --adaptive`: 91 display lines with the tail glued into the
    last one, against 164 once the seam test looks inside, where the final six ARE the trailing legend —
    which is how the `[adaptive: kept N of N]` clause that case's caption names reaches the page. The JSON
    branch is tested FIRST so an object line keeps its own seams, and a line under the 300-byte cut is
    untouched either way."""
    lines = []
    exploded = False
    for ln in text.split("\n"):
        stripped = ln.lstrip()
        if len(ln) > 300 and stripped.startswith("{"):
            lines.extend(ln.replace("},{", "},\n{").replace('],"', '],\n"').split("\n"))
            exploded = True
        elif len(ln) > 300 and ( stripped.startswith("<") or "><" in ln ):
            lines.extend(ln.replace("><", ">\n<").split("\n"))
            exploded = True
        else:
            lines.append(ln)
    return lines, exploded

def trailing_legend_start(lines):
    """Index where a cut block's kept TRAILING legend starts (len(lines) when it keeps none).

    INT1 (2026-11-19): an answer-first --for document ENDS in its legend (the trailing comments before the root closes),
    so the 30-line window cut every legend clause a caption may name ([adaptive: …], [doc mentions: …]) and
    showcasecapturecheck (G) went red. The trailing run of comment lines (and the closing tags among them) is kept after
    the marker, like the head comments the preamble already promises in full; the marker counts only the lines between.
    A block whose trailing run holds no comment (every legend-first answer) is cut exactly as before."""
    k = len(lines)
    while k > 30 and (lines[k - 1].lstrip().startswith("<!--") or re.match(r'^\s*</[\w-]+>\s*$', lines[k - 1])):
        k -= 1
    return k if any(ln.lstrip().startswith("<!--") for ln in lines[k:]) else len(lines)

def keep_from_start( lines, keepFrom ):
    """Index where a cut block's kept TRAILING ELEMENT starts (len(lines) when there is none to keep).

    SHOWCASE-KEEP-FROM (2026-11-20, IN5). trailing_legend_start keeps a trailing LEGEND after the marker; a block
    whose caption promises an ELEMENT needs the same for that element. The case that needs it is `--in=DIR`: its
    promise (a second `<recent scope="DIR">` page that CUTS, and the `<symbols stubbed=>` stub) lives in the LAST
    display lines, behind a global `<recent>` block whose rows are capped at 40 by the tool. On a MERGE-HEAVY tip
    every window wide enough for the scoped page to cut also widens the global block past 22 rows, which pushed
    the scoped page past the 30-line cut; chooseInWindow then found no window and the generator refused to write
    the whole capture over one case (measured on integration/070-1120: windows of 1 src file at HEAD~2..4 and 53
    at HEAD~5 and beyond — the merge of main contributes 53 by itself, so no window lands in the 4..22 band).
    The tool's answer in the wide window is COMPLETE (capped="1" has_more="1" next= and the stub are all there);
    only the capture's own display cut hid it. So the cut keeps the promised element rather than the window moving.
    Nothing is hidden: the marker still counts exactly the lines between, and it is the elided MIDDLE of the global
    block — the preamble says so. Only lines PAST the ordinary 30-line window qualify, so a block that already
    shows its element is cut exactly as before and no train tip's capture moves."""
    if keepFrom is None:
        return len( lines )
    return next( ( i for i, ln in enumerate( lines ) if i > 30 and ln.lstrip().startswith( keepFrom ) ), len( lines ) )

def fmt_block(data, keepFrom=None):
    text = data.decode("utf-8", "replace").rstrip("\n")
    if not text:
        return "(empty)"
    total_bytes = len(data)
    raw_line_count = len(text.split("\n"))
    lines, exploded = explode(text)
    shown = lines
    marker = None
    tail = []
    if len(lines) > 40:
        k = min( trailing_legend_start(lines), keep_from_start( lines, keepFrom ) )
        tail = lines[k:]
        shown = lines[:30]
        if exploded:
            marker = f"… [{k-30} more display lines; full output is {total_bytes} bytes on {raw_line_count} raw line(s)]"
        else:
            marker = f"… [{k-30} more lines, {total_bytes} bytes total]"
    out = []
    for ln in shown:
        # §B11.2: header COMMENTS are exempt from the 300-byte display cut — the preamble promises they
        # "appear in full", and the cut was truncating exactly the attribute-dictionary legends the capture
        # exists to expose (76 of 131 commands last round: quality-delta lost 1544 bytes, doc-drift 2221).
        # Ordinary long lines (row data) keep the cut; the preamble states both halves honestly.
        # §B12.10: the marker says "bytes" (see the preamble below) so the cut and the count must be BYTES,
        # not Python str CHARACTERS — len(ln)/ln[:300] on a str counts/slices codepoints, which undercounts
        # every multi-byte UTF-8 character (this file's own doc-comments use em-dashes and arrows). Cut the
        # UTF-8 ENCODING at 300 bytes, back off at most 3 bytes so a multi-byte sequence is never split, and
        # report the TRUE remaining byte count via wc-c-equivalent len() on bytes, not on the decoded str.
        ln_bytes = ln.encode("utf-8")
        if len(ln_bytes) > 300 and not ln.lstrip().startswith("<!--"):
            cut = ln_bytes[:300]
            for _ in range(4):
                try:
                    shown_text = cut.decode("utf-8")
                    break
                except UnicodeDecodeError:
                    cut = cut[:-1]
            else:
                shown_text = cut.decode("utf-8", "replace")
            out.append(shown_text + f" … [line truncated: {len(ln_bytes)-len(cut)} more bytes on this line]")
        else:
            out.append(ln)
    if marker:
        out.append(marker)
        out.extend(tail)   # the trailing legend comments of an answer-first document (never cut: they are comment lines),
                           # or the element a caption promises (keep_from_start)
    return "\n".join(out)

def publish_block(data, keepFrom=None):
    """fmt_block, then the project's own rebrand rows withheld (exportscrub.withhold_rebrand_rows).

    AFTER the display cut, deliberately: the window and its `… [N more display lines]` marker still describe
    the real output, and the disclosure's count is exactly the rows taken out of what this block shows. So
    rows shown + withheld + past the cut still equals the pairs= the tool reported — the sum
    test/docscommandscheck.sh arm (E) checks on every capture."""
    lines, _withheld = exportscrub.withhold_rebrand_rows(fmt_block(data, keepFrom).split("\n"))
    return "\n".join(lines)

# --- helper input files -------------------------------------------------

def openBraceLine( lines, i ):
    """Index of the line carrying the opening brace of the definition matched at i, or -1 if there is none.

    -1 means "that match was a DECLARATION, keep looking" — the distinction bodySeed's first version got
    wrong by testing for `;` on the line AFTER the match, so an ordinary prototype block with no blank
    line after it walked into the next function and returned a line inside IT.
    """
    code = lines[i].split( '//' )[0].rstrip()
    if code.endswith( ';' ):
        return -1                                 # a declaration at the match line itself
    if '{' in code:
        return i                                  # brace on the signature line
    for j in range( i + 1, min( i + 10, len( lines ) ) ):
        t = lines[j].split( '//' )[0].strip()
        if t == '':
            continue                              # blank, or a comment-only line between sig and brace
        if t.endswith( ';' ):
            return -1                             # a MULTI-LINE declaration
        if '{' in t:
            return j
        # anything else is a continued parameter list or trailing specifier: keep walking
    return -1

def bodySeed( rel, sigRe ):
    """First body line (1-based) of the DEFINITION whose signature matches sigRe.

    These line numbers used to be typed as literals, and the comment above the trace fixture asserted
    they were "the CURRENT ones for those symbols". That assertion decayed the moment anything above
    them moved. What actually happened, precisely, because a wrong story here is worse than none:
    the 2930 literal was written on 2026-09-08 and PR #72 shifted rankGraphTeleport to 2943 the NEXT
    DAY, so the refusal lived about one day and never reached main — main's own 09-08 capture shows
    l="2930" sym="rankGraphTeleport", resolved. The lasting damage was the earlier literal 1148: the
    09-05 and 09-07 captures on main published `rankGraphTeleport p="src/graph.h:1148"` while 1148
    resolved to buildGraph. That shipped. It exited 0, so NO exit-code arm can ever see it — which is
    why showcasecapturecheck grew a live arm asserting the seed resolves to the symbol it names, and
    why deriving the line is not on its own enough.

    The scan is deliberately plain TEXT, never a ripwire query: a fixture that asked ripwire where its
    own symbols are could not fail, and being able to fail is the whole job of a fixture.

    Requires the signature to be followed by a line that is exactly `{` (or to end in one), so a
    forward declaration or a `;`-terminated prototype cannot match ahead of the real definition and
    hand back a line outside any body. Returns the first line after that brace, comment or not; the
    only contract is that it is INSIDE the definition, which is what a seed has to be.
    """
    path  = os.path.join( REPO, rel )
    lines = open( path, encoding='utf-8' ).read().splitlines()
    rx    = re.compile( sigRe )
    for i, line in enumerate( lines ):
        if not rx.search( line ):
            continue
        brace = openBraceLine( lines, i )
        if brace < 0:
            continue
        if brace == i and '}' in lines[i].split( '{', 1 )[1]:
            return i + 1                          # a one-liner: the only line inside it is this one
        if brace + 1 < len( lines ):
            return brace + 2
    sys.exit( f"showcase_capture: no DEFINITION matching /{sigRe}/ in {rel} (a declaration alone does not "
              f"count) — the seed fixture names a symbol this tree no longer defines; fix the pattern "
              f"rather than shipping a stale seed" )

# The location-seed demos (--at=FILE:LINE, --callers=@FILE:LINE) and the ASan trace frames seed from src/pagerank.cpp,
# NOT src/graph.h: graph.h is ~15k lines that nearly every PR edits, so a line number in it moved with each one and
# turned showcasecapturecheck arm (H) red, forcing a full re-record (#814, #816, #822, #826 in one day). pagerank.cpp
# is ~200 lines whose last edit was 2026-09-19; arm (H) also asserts the seed file stays short.
SEED_FILE = 'src/pagerank.cpp'
SEED_LN = bodySeed( SEED_FILE, r'^PageRankRun pageRankDouble\(' )
INNER_LN = bodySeed( SEED_FILE, r'^double probabilityMass\(' )
DEFAULTMAP_LN = bodySeed( 'src/main.cpp', r'^int runDefaultMap\(' )
MAIN_LN = bodySeed( 'src/main.cpp', r'^int main\(' )

# A realistic fabricated ASan report. Frame line numbers are DERIVED above from the current source,
# so the locus lane is being asked a fair question on every regeneration, not just the day this was
# written.
TRACE = f"""AddressSanitizer:DEADLYSIGNAL
=================================================================
==41337==ERROR: AddressSanitizer: SEGV on unknown address 0x000000000018 (pc 0x000102f4a1c8 bp 0x00016d2f1a40 sp 0x00016d2f19e0 T0)
    #0 0x102f4a1c8 in rw::(anonymous namespace)::probabilityMass(std::span<double const, 18446744073709551615ul>) src/pagerank.cpp:{INNER_LN}
    #1 0x102f3e884 in rw::pageRankDouble(rw::sparseCsr<float> const&, std::span<double const, 18446744073709551615ul>, std::span<double const, 18446744073709551615ul>, std::span<double, 18446744073709551615ul>, rw::PageRankConfig) src/pagerank.cpp:{SEED_LN}
    #2 0x102e11f30 in runDefaultMap(MainDispatch const&) src/main.cpp:{DEFAULTMAP_LN}
    #3 0x102e01a44 in main src/main.cpp:{MAIN_LN}
    #4 0x1a2b3c0dc in start+0x9dc (dyld:arm64e+0x60dc)
==41337==ABORTING
"""
trace_path = os.path.join(AUX, "asan_trace_now.txt")
open(trace_path, "w").write(TRACE)

# §A10.9: the three words below live on separate lines/variables (not one contiguous source line) so
# this harness does not duplicate the --for="incremental cache invalidation ..." demo phrase elsewhere in
# this file closely enough to rank itself as a hit for that query (instrument self-pollution, the §P17
# class recurring through this NEW harness — same cause as the filter.h banner's "no verbatim eval-query
# vocabulary" rule, applied here since this is DATA the batch demo still needs, not a comment to omit).
# The written aux file's bytes are unaffected: f-string interpolation reproduces the identical text.
_batchWord1 = "incremental"
_batchWord2 = "cache"
_batchWord3 = "invalidation"
BATCH = f"""for:{_batchWord1} {_batchWord2} {_batchWord3}
callers:rankGraphTeleport
grep:DISCLOSE
lego:Vehicle
"""
batch_path = os.path.join(AUX, "batch2.txt")
open(batch_path, "w").write(BATCH)

_realRefs = subprocess.run( "git for-each-ref --format='%(refname:short)' refs/heads | grep -v '^main$' | head -3", shell=True, cwd=REPO, capture_output=True ).stdout.decode().split()
while len( _realRefs ) < 3:
    _realRefs.append( f"no-such-ref-{len( _realRefs )}" )   # a label naming a ref that does not exist — the eval must not credit it as merged
STRAY_TSV = "# ref<TAB>verdict labels for --eval-stray (the first three local branches, resolved at capture time; a missing branch is padded with a nonexistent name on purpose)\n" + f"{_realRefs[0]}\tmerged\n{_realRefs[1]}\tunmerged\n{_realRefs[2]}\tmerged\n"
stray_tsv_path = os.path.join(AUX, "stray_labels2.tsv")
open(stray_tsv_path, "w").write(STRAY_TSV)

SKILLS_TSV = ("orient in an unfamiliar codebase fast\tripwire-orient\tjudged\n"
              "who calls this function and what is the blast radius\tripwire-navigate\tjudged\n"
              "plan parallel worktrees so the lanes do not collide\tripwire-change-check\tjudged\n"
              "what is the weather in Paris\tnone\tneg\n")
skills_tsv_path = os.path.join(AUX, "skills_labels2.tsv")
open(skills_tsv_path, "w").write(SKILLS_TSV)

BRIEF = ("add a --since filter to the doc-drift verb\n"
         "add the CLI parse arm and help text for the new filter\n"
         "write regression tests for the new filter\n")
brief_path = os.path.join(AUX, "lanes_brief.txt")
open(brief_path, "w").write(BRIEF)

# --legend-seen=FILE (lane LS1): the file a caller keeps of the legend definitions it already RECEIVED. Made here the way a caller
# makes it — the S1 `--for="rankGraphTeleport"` answer piped into `--legend-dict=seen` — so the captured block shows that same
# answer with those definitions left out. (Built at setup because a block's pre= runs after its command.)
seen_path = os.path.join(AUX, "legend_seen.txt")
with open(seen_path, "w") as _seen:
    subprocess.run(f'{BIN} . --for="rankGraphTeleport" | {BIN} --legend-dict=seen', shell=True, cwd=REPO, stdout=_seen,
                   stderr=subprocess.DEVNULL, stdin=subprocess.DEVNULL, timeout=300)

# A minimal two-file corpus for the --lint --with-profile heat-join demo: one function with a
# pointer-chase loop (trips cache-pointer-chase-loop) and a PROFILE_SCOPE site above it, plus a
# fabricated report whose #PROF_TSV row names that site. Fabricated because a real RIPWIRE_PROFILE
# report needs a profile build of ripwire itself; the row's shape is print_tsv's own
# (src/infra/profileScope.h) so the join is being asked a fair question. Line 9 below IS the
# PROFILE_SCOPE line — the TSV row must point inside walk() and at-or-above the finding line.
HEATDEMO = os.path.join(AUX, "heatdemo")
os.makedirs(os.path.join(HEATDEMO, "src"), exist_ok=True)
open(os.path.join(HEATDEMO, "src", "x.cpp"), "w").write(
"""struct Node
{
    int   value;
    Node* next;
};

int walk( const Node* head )
{
    PROFILE_SCOPE( "walk: chase pass" );
    int total = 0;
    for( const Node* p = head; p != nullptr; p = p->next )
    {
        total += p->value;
    }
    return total;
}
""")
open(os.path.join(HEATDEMO, "report.txt"), "w").write(
    "#PROF_TSV_BEGIN\tone row per scope, aggregated across threads; counters are RAW integers\n"
    "scope\tfile\tline\tcalls\ttotal_ms\tl1d_mpki\n"
    "walk: chase pass\tx.cpp\t9\t12\t48.500\t7.250\n"
    "#PROF_TSV_END\n")

html_out = os.path.join(AUX, "map2.html")
cc_out = os.path.join(AUX, "ripwire2.cc.json")
cache_out = os.path.join(AUX, "warm2.ripwirecache")
idx_out = os.path.join(AUX, "ci_index")
census_out = os.path.join(AUX, "pin_census.tsv")
payload_less_path = os.path.join(AUX, "payload_lessByScoreDescId.h")      # written after OLD_LESS is defined (sandbox section)
payload_note_path = os.path.join(AUX, "payload_note.h")
open(payload_note_path, "w").write("// inserted by the showcase capture: a one-line marker the insert verbs place verbatim\n")
edit_plan_path = os.path.join(AUX, "edit_plan.json")
open(os.path.join(AUX, "plan_note.h"), "w").write("// edit-plan payload: placed before nonNegativeFloatDescKey by ONE transaction\n")
open(edit_plan_path, "w").write(json.dumps({"version": 1, "edits": [
    {"op": "insert_before_symbol", "target": "nonNegativeFloatDescKey", "payload": "plan_note.h"}]}, indent=1) + "\n")
empty_payload_path = os.path.join(AUX, "empty_payload.h")
manifest_py = os.path.join(AUX, "manifest_summary.py")
open(manifest_py, "w").write('''import sys, json
r = json.load(sys.stdin)
ts = r["result"]["tools"]
blob = json.dumps(r, separators=(",", ":"))
print("tools=", len(ts), " manifest_bytes=", len(blob), " (~tokens at 4 bytes/token:", len(blob) // 4, ")")
for t in sorted(ts, key=lambda t: -len(json.dumps(t))):
    d = t.get("description", ""); sch = json.dumps(t.get("inputSchema", {}), separators=(",", ":"))
    print(f"{t[\'name\']:28s} desc_bytes={len(d):5d} schema_bytes={len(sch):5d} required={t.get(\'inputSchema\', {}).get(\'required\', [])}")
''')
open(empty_payload_path, "w").write("")

def mcp(*reqs):
    """One-shot stdio JSON-RPC exchange: newline-delimited requests piped into `--mcp`, one response line each."""
    return "printf '%s\\n' " + " ".join(shlex.quote(r) for r in reqs) + f" | {BIN} --mcp"
MCP_INIT = '{"jsonrpc":"2.0","id":1,"method":"initialize"}'
def mcp_call(verb, **args):
    return json.dumps({"jsonrpc": "2.0", "id": 2, "method": "tools/call",
                       "params": {"name": verb, "arguments": dict(path=".", **args)}}, separators=(",", ":"))

# --- directory-as-knowledge-base fixture ------------------------------------------------------------
# --recall never distinguishes "a codebase" from any other directory it can walk. This scratch dir
# holds only DUMPED TOOL OUTPUT — a git log, this repo's own generated command reference, --help
# text, an architecture doc, and a fabricated API access log — the shapes an agent actually
# accumulates mid-task, never crawled as source. Real files, built at capture time, not fabricated
# sample text.
KBCORPUS = os.path.join(AUX, "kbcorpus")
os.makedirs(KBCORPUS, exist_ok=True)
_kbGitLog = subprocess.run("git log --stat -n 400", shell=True, cwd=REPO, capture_output=True).stdout.decode(errors="replace")
open(os.path.join(KBCORPUS, "git-log-stat.txt"), "w").write(_kbGitLog)
shutil.copy(os.path.join(REPO, "docs", "COMMANDS.md"), os.path.join(KBCORPUS, "commands.md"))
shutil.copy(os.path.join(REPO, "docs", "ARCHITECTURE.md"), os.path.join(KBCORPUS, "architecture.md"))
_kbHelp = subprocess.run(f"{ABIN} --help", shell=True, cwd=REPO, capture_output=True).stdout.decode(errors="replace")
open(os.path.join(KBCORPUS, "ripwire-help.txt"), "w").write(_kbHelp)
# A fabricated 1,200-row JSON access log — the kind of API/tool dump an agent pastes into a scratch
# dir mid-task. Seeded so the capture is reproducible.
import random as _kbrandom, datetime as _kbdatetime
_kbRng      = _kbrandom.Random(42)
_kbPaths    = ["/api/v1/users", "/api/v1/orders", "/api/v1/products", "/api/v1/search", "/api/v1/health",
               "/api/v1/auth/login", "/api/v1/auth/logout", "/api/v1/cart", "/api/v1/checkout", "/api/v1/webhooks"]
_kbMethods  = ["GET", "POST", "PUT", "DELETE", "PATCH"]
_kbStatuses = [200, 200, 200, 201, 204, 301, 400, 401, 403, 404, 404, 500, 502, 503]
_kbBase     = _kbdatetime.datetime(2026, 8, 1)
_kbRows = [{
    "id": i,
    "ts": (_kbBase + _kbdatetime.timedelta(seconds=i * 37)).isoformat() + "Z",
    "method": _kbRng.choice(_kbMethods),
    "path": _kbRng.choice(_kbPaths),
    "status": _kbRng.choice(_kbStatuses),
    "latency_ms": round(_kbRng.uniform(1.2, 890.5), 2),
    "ip": f"10.{_kbRng.randint(0,255)}.{_kbRng.randint(0,255)}.{_kbRng.randint(0,255)}",
    "user_agent": _kbRng.choice(["curl/8.4.0", "Mozilla/5.0", "python-requests/2.31", "Go-http-client/1.1"]),
    "bytes_sent": _kbRng.randint(120, 98304),
} for i in range(1200)]
open(os.path.join(KBCORPUS, "access-log.json"), "w").write(json.dumps(_kbRows, indent=2))
KBCORPUS_BYTES = sum(os.path.getsize(os.path.join(KBCORPUS, f)) for f in os.listdir(KBCORPUS))

# --- the recorded tree condition ----------------------------------------
# The diff-aware verbs (--situ / --test-gate / --quality-delta / --pr-context / --map-diff / --edit-check)
# answer a question ABOUT THE WORKING TREE, so their captions are claims about the tree this run recorded
# against. Hardcoding "clean tree = empty" made those captions lie the moment a regeneration happened on a
# dirty tree: the document then asserted an empty bundle directly above a populated one. Read the condition
# once, up front, and branch every such caption on it — the generator is the only thing that knows.
REPO_DIRTY_LINES = subprocess.run("git status --porcelain", shell=True, cwd=REPO,
                                  capture_output=True).stdout.decode().strip()
REPO_DIRTY = bool(REPO_DIRTY_LINES)
TREE = "a DIRTY tree" if REPO_DIRTY else "a CLEAN tree"
def onTree(clean, dirty):
    """Pick the caption that matches the tree this run is actually recording against.

    A DIRTY caption must also DISCLOSE that the block's recorded exit code is a real one. These verbs
    exit non-zero exactly when the working copy has something to say (test-gate 4, quality-delta 2),
    so a dirty regeneration is the mode in which they carry an exit at all — and a caption that only
    explained WHY the rows are populated left showcasecapturecheck arm (E) correctly red on an
    otherwise honest capture. Every dirty branch of a verb that CAN exit
    non-zero names it (test-gate 4, quality-delta 2, edit-check 1). The ones that cannot — pr-context,
    map-diff — say nothing about an exit: promising a "recorded exit code" the renderer never prints is
    the same lie pointed the other way, prose written to satisfy a regex. With no exit line, arm (E)
    never asks."""
    return dirty if REPO_DIRTY else clean

# --- command table ------------------------------------------------------
C = []
def add(section, cmd, what, **opts):
    C.append(dict(section=section, cmd=cmd, what=what, **opts))

S1 = "understand a codebase cold"
# the --explain-rank demo needs a task of 200 characters or more: shorter tasks skip the learned stage-2 pass (ran="0")
_explainTask = ("The learned stage-2 pass re-sorts the head of the --for answer by a compiled tree table: say why each scored row sits where "
                "it does, with its exact score, its place before and after the pass, and the three features that moved it most")
add(S1, f"{BIN} .", "The default ranked symbol map — start here when landing cold in a repo.")
add(S1, f"{BIN} . --top-k=5", "Same map, capped to the 5 highest-ranked symbols.")
add(S1, f"{BIN} . --top-k=5 --no-inventory", "The same capped map without its inventory tier: --top-k=5 leaves files out, so the default map appends <inv listed= unlisted=> (program entries, and the files the ranked rows left out) after its rows; --no-inventory drops that tier, and the ranked rows are the same.")
add(S1, f"{BIN} . --top-k=0 --expand=rankGraphTeleport", "NEW since the last capture: --top-k=0 means PAYLOAD-ONLY — no ranked map rides along with the body you asked for.")
add(S1, f"{BIN} . --top-k=0", "--top-k=0 with NO payload verb asked for — REFUSES (exit 1) naming the payload verbs, never an empty map.")
add(S1, f"{BIN} . --max-tokens=1500", "SHAPE the map to fit ~1500 tokens (binary-search top-K).")
add(S1, f"{BIN} . --token-budget=100", "GATE form: exit 3 if the map's own est_tokens exceeds the budget (over-budget failure shape).")
add(S1, f'{BIN} . --for="{_batchWord1} {_batchWord2} {_batchWord3} when a file content hash changes"', "The task lens: ranked signatures + quality metrics framed for the task.")   # §A10.9/V2-8: same split as BATCH — no contiguous source quote of the demo phrase
add(S1, f'{BIN} . --for="rankGraphTeleport"', "Name-shaped query: the router picks name-exact BM25 (header says which/why).")
add(S1, f'{BIN} . --for="rankGraphTeleport" --no-route', "Same query with routing forced OFF (plain subtoken+body BM25) — contrast with the routed run.")
add(S1, f'{BIN} . --for="rankGraphTeleport" --signatures-only', "T3 opt-out: the signatures-only lens (no auto bodies, no bundle=\"auto\" attribute) — contrast with the terminal default above.")
add(S1, f'{BIN} . --for="rankGraphTeleport" --legend-seen={seen_path}', "The same --for answer for a caller that already RECEIVED the first one: the file (that answer piped into `--legend-dict=seen`, shown above) names the legend definitions it holds, and they are left out — each place says so ([legend-seen: N held]) and the trailer names the dictv= that holds them all. Rows unchanged.", pre=f"cat {seen_path}")
add(S1, f'{BIN} . --for="rerank the answer around a site the agent already confirmed" --given=src/forgiven.h:applyGivenRerank', "A site the agent has confirmed (read or changed) leads the answer at r=1, and the next 20 rows are reranked around it: the function rows of the top 10 files plus the site's file, by body words, call edges, same class, line distance and the task order. The file order is unchanged; the head keeps the reranked order (no files-first round-robin). A selector that resolves to nothing is named in the note and changes nothing.")
add(S1, f'{BIN} . --for="{_explainTask}" --explain-rank', "Why each row the learned stage-2 pass scored sits where it does: the <stage2_explain> block before </ctx> gives each row its exact learned score, its place before and after the pass and the three features that moved it most. Bare, it lists the head and the rows that crossed it; =all lists every scored row. Without the flag the answer is byte-identical.", keep_from="<stage2_explain")
add(S1, f"{BIN} . --explain-model", "The learned stage-2 table compiled into this binary, as one XML document: its digest, training note and switches, every feature with how many nodes test it and how far it moves scores (unused=1 when none does), then every tree as nested if/else. =ltr prints the learned rerank before it. Answered wherever it stands; nothing else runs.")
add(S1, f"{BIN} . --for='who calls `rankGraphTeleport`'", "A --for question that names its symbol in backticks and asks a call-graph question is ROUTED: the verb it asks for answers (here --callers), under a <route> row: kind=, the verb it ran, complete=not-proven, next= the unrouted --for call; a reason the row names (why=) also brings page 1 of the --for answer (page1=1).")
add(S1, f"{BIN} . --for='who calls `rankGraphTeleport`' --no-verb-route", "Same question, never routed: the --for answer itself, answer-first and paged — contrast with the routed run above.")
add(S1, f'{BIN} . --for="rankGraphTeleport" --page-bytes=4000:2', "Page 2 of the answer-first --for answer cut at 4,000-byte pages: page=/pages= on the root, and what page 1 deferred (here its bodies and syms blocks) arrives here.")
add(S1, f'{BIN} . --for="rankGraphTeleport" --rows=elements', "The same --for answer with its <sigs> and <tail> rows as XML elements, one per row, instead of the default text lines in one CDATA: the element form the line form decodes to byte for byte.")
add(S1, f'{BIN} . --for="rankGraphTeleport" --bodies=pointer', "The same --for answer with every body its first page would carry served as the skip row that names it (l..e its source lines, next= the --expand that serves it), the page ending at the row it ended at: off by default, the pointer form a live check is pre-registered to judge.")
add(S1, f'{BIN} . --for="who calls rankGraphTeleport" --answer-grade=off', "The same who-calls --for answer without the report-only grade: by default its callers block says set=\"exact\" (every caller in the indexed tree) or set=\"floor\" why= (at least these, and which kinds of site are unproven); --answer-grade=off drops the attribute and its legend clause, byte for byte the answer before the grade existed.")
add(S1, f"{BIN} . --defs=rankGraphTeleport --lookup-stop=off", "The same --defs answer without the stop page: by default an answer graded set=\"exact\" says so in stop= on its root (every definition of the name is a row here) and drops next=; --lookup-stop=off serves it byte for byte as before.")
add(S1, f"{BIN} . --for='Where is `rankGraphTeleport` defined?' --qsubject=off", "The same where-defined question with the subject reading off: by default the question's subject is read from its words (subject= on the root) and a plain where-defined question is answered by the defs verb; --qsubject=off prints no subject= and routes as before.")
add(S1, f'{BIN} . --for="tree-sitter parse of a source file" --adaptive', "Cut the result at the relevance cliff (Adaptive-k) — on this flat ranking nothing is cut (`sigs shown=\"40\" total=\"40\"`). The cut's own legend note is not on this default page 1: the core legend (1 KiB) ends before it, and the same call with --legend=last prints it.")
add(S1, f'{BIN} . --for="why does src/lexical.h chooseForRanker pick name-exact BM25"', "Mention anchoring (default-on): a path and a Symbol literally named in the task get lifted; the header says what anchored.")
add(S1, f'{BIN} . --for="why does src/lexical.h chooseForRanker pick name-exact BM25" --no-mention-boost', "Same task with the anchor disabled — the contrast the flag exists for.")
add(S1, f"{BIN} . --lego=Vehicle", "Interface -> implementors view: every existing impl of the named interface; the method contract is extracted for the C-family/Java/TS/Python tiers — for a Rust trait (this fixture) it discloses caveat=\"not-extracted-for-lang\" rather than an empty list.")
add(S1, f'{BIN} . --exemplar="format byte sizes for humans"', "The repo's best-in-class instance to imitate before writing new code (picked by ROLE).")
add(S1, f'{BIN} . --help-task="calls(runDefaultMap, rankGraphTeleport)"', "Deterministic enhanced help: a closed claim in the task is a structured shape, so the router recommends the ONE command that answers it (--verify) with the evidence behind the pick. Advice only — nothing executes.")
add(S1, f'{BIN} . --help-task="write a cheerful release announcement"', "The honest half of the contract: a task with no ripwire-shaped evidence ABSTAINS with zero commands rather than guessing.")
add(S1, f'{BIN} . --recall="quality delta gating exit codes"', "Most relevant DOCS' full bodies (markdown only) — recall what is already written down.")
add(S1, f'{BIN} {KBCORPUS} --recall="field affinity cache line data layout which fields are read together" --top-k=3 --max-tokens=1200', f"The directory-as-knowledge-base pattern: --recall pointed at a {KBCORPUS_BYTES}-byte scratch dir of DUMPED TOOL OUTPUT (a git log, this repo's own generated command reference, --help text, an architecture doc, a fabricated JSON access log) instead of a source repo — no index to build, no daemon.")
add(S1, f"{BIN} . --tree", "File-by-file orientation map (top symbols per file).")
add(S1, f"{BIN} . --html={html_out}", "Self-contained HTML force-directed call graph.", post=f"wc -c {html_out}")
add(S1, f"{BIN} . --order=stable --top-k=5", "Stable (path/id) emit order — provider KV-cache hits across re-runs.")

S2 = "navigate / answer a question"
add(S2, f"{BIN} . --around=rankGraphTeleport", "Ego graph around one symbol — depth 1 BY DEFAULT now (the root's depth= says so): ~6 KB where the 2-hop neighbourhood is ~64 KB on this repo.")
add(S2, f"{BIN} . --around=rankGraphTeleport --around-depth=2", "The restoring knob: --around-depth=2 brings back the whole 2-hop neighbourhood (depth=\"2\" on the root) — pay for it only when the 1-hop view was not enough.")
add(S2, f"{BIN} . --around=rankGraphTeleport --around-fanout=4", "The other knob: --around-fanout=4 keeps only the 4 strongest edges per node (default 32) — the same 1-hop depth, a quarter of the rows.")
add(S2, f"{BIN} . --callers=rankGraphTeleport", "Who calls SYM (1-hop in-edges).")
add(S2, f"{BIN} . --callers=rankGraphTeleport --legend=full", "The same rows under --legend=full: the default is the compact dialect (one compact comment plus schema=\"ripwire.callers/v1\" on the root), and --legend=full restores the prose legend — every row byte and every completeness attribute (counts_floor=, graph_ambiguous=, next=) identical, ~3 KB more legend. Works on EVERY XML verb.")
add(S2, f"{BIN} . --callers=DoesNotExist", "Unknown-symbol REFUSAL shape (exit 1) with a did-you-mean from real edit distance.")
add(S2, f"{BIN} . --callees=rankGraphTeleport", "What SYM calls (1-hop out-edges).")
add(S2, f"{BIN} . --uses=rankGraphTeleport", "The resolvable use-sites (call/read/write/import/extends) with file:line; count= is a floor.")
add(S2, f"""{BIN} . --graph-query='and(callers(name("rankGraphTeleport"),2),kind(all,fn))'""", "Composable node-set query: functions within 2 caller-hops of rankGraphTeleport.")
add(S2, f"{BIN} . --external-surface", "Names referenced but never defined in-corpus (stdlib/third-party surface). The root carries names/shown/capped; the default is a 100-row window now, so total= and a pasteable next= join them when it bites (the explicit --limit form carries the same quintet). The sh BUILTINS (cd/echo/set…) are dropped and COUNTED as builtins_excluded= — grep/sed/git stay, they ARE the surface.")
add(S2, f"{BIN} . --external-surface --include-builtins", "The restoring knob: --include-builtins keeps the shell builtins in the same 100-row window (they now compete for rows, so the window's tail differs).")
add(S2, f"{BIN} . --path=main,rankGraphTeleport", "Shortest directed call-path SRC -> DST. CHANGED: now reports from_p/to_p/from_defs and resolves the right `main` (was reachable=\"0\").")
add(S2, f"{BIN} . --defs=main,rankGraphTeleport", "Which definitions each name binds, one row per definition group with sel= (the spelling that picks it alone in any verb), class=source|test and in= callers; source first.")
add(S2, f"{BIN} . --defs=main,rankGraphTeleport --def-sigs=off", "The same --defs answer without the signature line: by default each row carries sig= (its signature up to the body, whitespace folded, cut past 90 B with an ellipsis); --def-sigs=off drops it and its legend clause, byte for byte the answer before it existed.")
add(S2, f"{BIN} . --connect=rankGraphTeleport,runEval,getIndex", "Minimal connecting subgraph over 3 symbols (finds shared-caller joins).")
add(S2, f"{BIN} . --impact=rankGraphTeleport", "Transitive blast radius — everything that reaches SYM. NOW carries shown/capped.")
add(S2, f"{BIN} . --impact=rankGraph --exploratory-stop=off", "The coverage page's kill switch. By default this answer's root says stop=\"covered: every file with a function that reaches rankGraph in the indexed call graph is listed (N files). …\" (the symbol window is cut, the file rollup is not); a cut rollup says covered_d=K on <files> and stop=\"covered to d=K: …\"; an uncut answer, \"covered: every function that reaches …\". --exploratory-stop=off drops stop=, covered_d= and their legend readings: byte for byte the answer before the page existed.")
add(S2, f"{BIN} . --mentions=rankGraphTeleport", "Markdown docs that name SYM in a backtick (doc<->code edges).")
add(S2, f"{BIN} . --affected=src/graph.h", "Test files that transitively reach the changed file.")
add(S2, f"{BIN} . --situ", f"Mid-task situational report for the current git diff — recorded against {TREE} (contrast with the sandbox run below).")
add(S2, f"{BIN} . --test-gate", onTree(
    "Pre-PR gate on a CLEAN tree: no obligations, exit 0.",
    "Pre-PR gate recorded against a DIRTY tree, so the obligations below are the working copy's real ones — the recorded exit code says which way it went."))
add(S2, f"{BIN} . --grep=DISCLOSE", "Literal trigram-indexed search. Each hit carries its MATCHED line as the <hit> element's own CDATA (the <m> wrapper is gone), plus shown/capped/hits_capped and a pasteable next= on the root.")
add(S2, f"{BIN} . --grep=DISCLOSE --grep-context=1", "Same search with one line of source context either side.")
add(S2, f"{BIN} . --grep=DISCLOSE --grep-before=1 --grep-after=2 --limit=3", "The asymmetric spelling of the same context: one line before and two after each hit (ripgrep's -B/-A), on a three-hit window.")
add(S2, f"{BIN} . --regex='fnv1a\\w+'", "Regex search + enclosing symbol.")
add(S2, f"{BIN} . --match='(if_statement)'", "Tree-sitter structural query WITHOUT a capture — a bare node query gets a capture AUTO-ADDED (auto_captured=\"1\") and matches the same nodes the explicit form does.")
add(S2, f"{BIN} . --match='(if_statement) @i'", "The same shape query WITH an explicit capture — identical hits, no auto_captured= attribute.")
add(S2, f'{BIN} . --query="teleport pagerank" --top-k=5', "Raw BM25 ranking (debug lens; --for is the real verb).")

S3 = "zoom the detail ladder"
add(S3, f'{BIN} . --for="pagerank power iteration" --detail=2', "Importance-weighted detail: FULL bodies for top-2, signatures for the rest.")
add(S3, f"{BIN} . --pack-signatures --top-k=10", "Body-elided decl skeletons — recounted on this corpus. Measured as element bytes: the <d> signature+doc elements --pack-signatures emits, against the SAME symbols' full <b> bodies from --expand, with the CORPUS-ROOT PREFIX SUBTRACTED FROM BOTH SIDES. That subtraction is the whole methodology and the figure is meaningless without it: the root repeats inside every element's id= and p=, it is not what this verb elides, and counting it makes the headline a function of how deep the checkout happens to sit on disk — on one corpus, three spellings of the same root read 18.6 points apart before the subtraction and agree exactly after it. Root-neutralised on THIS repo: 88.3% fewer bytes at top-10, 87.4% at top-50, 88.6% at top-100 (re-derived 2026-11-21 when train 1118a's qualified C++ calls began binding the namespace their qualifier names (qual-ns-call-bind; with the train's other lanes this repo's graph went from 44,435 to 44,883 edges on main 5df5a26be): the ranked top-10 lost the RW_CHECK_ macro and gained enumcount.h's enumTableAt, whose signature is most of its short body, from 89.7/88.0/87.8 (main 5df5a26be recounts 90.0/88.5/88.8); before that, re-derived 2026-10-10 when the C++ standard-member gate stopped std::vector/std::string calls such as out.push_back() and s.empty() from binding to in-tree namesakes by name: the ranked top-10/50 lost one-line container accessors (svector::push_back, WidePath::c_str, every empty) and gained one-line forwarding helpers and macros (kindIs, ASSUME, formatTo, emitTo) whose signature is nearly the whole body, so less of the set is elidable, from 92.7/88.7/87.6; before that, re-derived 2026-09-20 when the native Windows port landed: src/infra/os_win32.cpp and os_win32_logic.h are ~3,900 lines of new, heavily commented infra that the ranked top-10/50/100 now reach, and their bodies are this ratio's DENOMINATOR, so the figure rises without --pack-signatures eliding anything new, from top-50 87.1. Measured by test/showcasecapturecheck.sh's own recount arm on the combined tree, which is the gate that would otherwise report the drift; before that, re-derived 2026-09-17 at the self-check macro vocabulary rename: VERIFY/VERIFY_TEXT/VERIFY_DEBUG_ONLY/VERIFY_NOT_REACHED/VERIFY_SAME_THREAD/VERIFY_NO_ALIAS*/DYNMAP_VERIFY/DEGRADED_PATH_ALERT renamed to ASSUME/EXPECTS/ENSURES/DASSERT/UNREACHABLE/ASSUME_SAME_THREAD*/ASSUME_NO_ALIAS*/DYNMAP_ASSUME/DISCLOSE (plus new VALIDATE sites) across 839 identifier renames in 179 files, and a hand-written Diagnostics.h/diagnostics.cpp replacing the old ones outright: this moves both WHICH symbols the ranked top-10/50/100 hold and how large their bodies are, from top-50 85.2. A real re-derivation of a corpus that changed, not a tolerance edit; previously re-derived 2026-09-12 when the <d> rows dropped the path-repeating id= for the short sc= scope: the signature side shrank, the bodies did not; before that, 89.5% / 81.8% / 84.3% re-derived 2026-09-10 at the sibs= cap raise: kMaxExpandSibs went 8 -> 100, so --expand's <b> bodies now carry the file context the old cap hid — 89.3% of all sibling names — and the body side is this ratio's DENOMINATOR, so the figure rises without --pack-signatures eliding anything new. Measured on a fixed tree with the top-50 membership and the signature side unchanged: top-50 from 71.0. A real re-derivation of a corpus that changed, not a tolerance edit; previously re-derived 2026-09-09 at the printf-family -> std::print conversion: converting ~1,500 emitter call sites to rw::emitTo/emitRaw/formatTo across 93 files changes how large the ranked symbols' BODIES are, and the body side is this ratio's denominator — top-50 from 72.3. A real re-derivation of a corpus that changed, not a tolerance edit; previously re-derived 2026-09-08 at the confident-zero round, issues #62/#63/#66: that change adds symbols to src/graphlegend.h and the new src/preprocdead.h and re-homes two long comment blocks from call sites onto the helpers they explain, which moves both WHICH symbols the ranked top-50 holds and how large their bodies are — top-50 from 74.0. A real re-derivation of a corpus that changed, not a tolerance edit; previously re-derived 2026-09-06 at the stranger-audit fix round: the doctor, cache-sweep and html-provenance bodies grew this corpus's BODY side, moving top-50 from 75.6 — a real re-derivation, not a tolerance edit; before that, re-derived 2026-09-05 at the capture-audit close: lane L7's P16 caps --expand's sibs= at 8 names, which SHRINKS the body side of this ratio and moved the figure down from 84.5/80.2/80.6 — the V1 2026-08-15 re-center, when sibs=/inc= first grew the body side from 70.0/61.0/63.8, in reverse; both were real re-derivations, not tolerance edits). top-50 is the number to quote, because the sigs payload is top-50 regardless of --top-k and is therefore what THIS command emits. A single small/trivial body can still invert it (signature+doc bigger than the body), like the --format=columnar sibling below. test/showcasecapturecheck.sh (C) re-derives all three from this repo every run, in the same quantity, and fails if the caption and the recount drift apart.")
add(S3, f"{BIN} . --outline=rankGraphTeleport --top-k=0", "Control-flow skeleton of one symbol, payload-only via the new --top-k=0.")
add(S3, f"{BIN} . --outline=rankGraphTeleport:1-10 --top-k=0", "CHANGED: a line range on --outline is now STRIPPED with a stderr note (it used to refuse).")
add(S3, f"{BIN} . --expand=rankGraphTeleport --top-k=0", "Full body + inline callee signatures.")
add(S3, f"{BIN} . --expand=rankGraphTeleport:1-12 --top-k=0", "Body SLICE: lines 1..12 of the symbol's own body, with lines=\"lo-hi/total\" marking it partial.")
add(S3, f"{BIN} . --expand=collapseBlankLineRuns --top-k=0 --compress", "Comments stripped + blank runs collapsed — collapseBlankLineRuns is --compress's own second step (compressBody is now the one-line stripCommentsKeepLiterals-then-collapse pipeline, with nothing left to strip), chosen because it is comment-heavy enough to show a real reduction (a symbol with no comments or blank runs reads byte-identical, or a few bytes larger for the compress attribute, under a caption promising a difference).")
add(S3, f"{BIN} . --expand=readAckRecords --top-k=0 --no-redact", "--no-redact: emit bodies verbatim (credential redaction is on by default).")
add(S3, f"{BIN} . --pack-top-n=3 --top-k=0", "Pack the top-3 ranked symbols' full bodies (deprecated verb; see stderr).")

S4 = "assess quality / structure"
add(S4, f"{BIN} . --metrics --top-k=10", "Fan-in/out + complexity annotations on the map.")
add(S4, f"{BIN} . --deps", "File->file dependency graph (god-files, cycles).")
add(S4, f"{BIN} . --hotspots", "Complexity x recent git churn (maintenance pain).")
add(S4, f"{BIN} . --clones", "Token-normalized duplicate bodies.")
add(S4, f"{BIN} . --cochange", "Files that change together in git (hidden coupling).")
add(S4, f'{BIN} . --hotspots --since="2 weeks ago"', "Hotspots scoped to RECENT churn (the regression lens).")
add(S4, f"{BIN} . --arch=test/archfix/rules.txt", "Enforce layering rules (exit 2 on violation) — run against the repo's own test fixture rules.")
add(S4, f"{BIN} . --lint", "Built-in AST checks (c-style-cast, goto, unsafe-c-fn, ...).")
add(S4, f"{BIN} . --lint-rules=test/lintrulesfix/rules", "User lint rules (YAML, ast-grep style) from a directory.")
add(S4, f"{ABIN} . --lint --with-profile=report.txt", "Join MEASURED heat onto --lint findings — runs in a tiny fabricated demo corpus (one cache-pointer-chase-loop finding under a PROFILE_SCOPE site) because a real report needs a RIPWIRE_PROFILE build; the finding inside the profiled scope gains heat_* columns from the report's #PROF_TSV row.", cwd=HEATDEMO, pre="cat report.txt",
    post=f"{ABIN} . --lint --with-profile=report.txt 2>/dev/null | grep -o '<f rule=[^<]*</f>'",
    post_label="The joined finding — past the display cut above, extracted so the join is visible:")
add(S4, f"{BIN} . --communities", "Cluster the call graph into cohesive modules.")
add(S4, f"{BIN} . --zoom", "Nested module hierarchy (multi-level Louvain) + cross-module bridges — shown_levels=\"2\" of levels= BY DEFAULT over the 40 largest top modules (~8 KB, where the whole tree is ~220 KB); a module AT the cut carries children=.")
add(S4, f"{BIN} . --zoom --zoom-levels=3", "The restoring knob: --zoom-levels=N prints N levels (0 = the whole tree); here three, ~11 KB.")
add(S4, f"{BIN} . --report", "Architecture summary (modules, god-files, cycles) as markdown.")
add(S4, f"{BIN} . --seams", "Cross-module call seams no test reaches. NOW carries seam_pairs/shown/capped.")
add(S4, f"{BIN} . --mermaid", "Module (directory) dependency graph as a Mermaid diagram.")
add(S4, f"{BIN} . --owners", "Bus-factor: recency-weighted author ownership per file.")
add(S4, f"{BIN} . --dead-code=src", "Internal functions with no caller found in the index — a name-based graph reading, not a confidence score. NOTE the filter is a path-COMPONENT match: 'src' matches any .../src/... segment; use ./src to pin the root directory.")
add(S4, f"{BIN} . --exercises=test/regression.sh", "Which symbols a TEST FILE exercises — the reverse direction of --affected.")
add(S4, f"{BIN} . --community=0", "Drill into ONE call-graph community by id — the drill= the --communities output itself advertises.")
add(S4, f"{ABIN} . --quality-delta",
    "The regression-free answer on a clone whose ledger holds stale acknowledgements (its HEAD's own history plus one demo row keyed to a finding that no longer measures as worse): the verdict-only document, every stale row collapsed to stale= and stale_by_kind=, with stale_next= naming the call below. Recorded in a throwaway clone of the clean HEAD whose ONE uncommitted change is that demo row in the tracked ledger, so its at= stamp reads <sha>+dirty by construction; the contrast is structural — not a race with the release checkout's drift — and every regeneration on every machine sees the same pair.",
    cwd=CLEAN)
add(S4, f"{ABIN} . --quality-delta --show-stale",
    "The same run, the same clone, the folded rows printed back: each stale acknowledgement as an <sa kind= key= why=> row under the full header — the demo row included, and no quarter of the bytes saved by silence. Refused without --quality-delta.",
    cwd=CLEAN)
add(S4, f"{BIN} . --edit-check=rankGraphTeleport", onTree(
    "Fast per-symbol post-edit contract check vs git HEAD (unchanged on a clean tree).",
    "Fast per-symbol post-edit contract check vs git HEAD — recorded against a DIRTY tree, so the verdict describes the working copy, not HEAD alone, and the recorded exit code is the working copy's."))
add(S4, f"{BIN} . --pr-context", onTree(
    "No-LLM review-evidence bundle for the working-tree diff (clean tree = empty).",
    "No-LLM review-evidence bundle for the working-tree diff — recorded against a DIRTY tree, so it is populated rather than empty."))
add(S4, f"{BIN} . --pr-context=HEAD~1", "The BASEREF form: diffed against merge-base(BASEREF, HEAD), never the ref tip — here the previous commit on the current line (a ref with NO merge base falls back to a disclosed two-dot diff: anchor=\"ref-tip-two-dot\").")
add(S4, f"{BIN} . --merge-scout=HEAD~2,HEAD~1", "Pairwise cross-arm conflict sites + suggested landing order (any committish sharing a merge base with HEAD works as an arm; one that does not is reported ok=\"0\", never compared).", timeout=600)
# wave-3 close (2026-09-05): the two ref-family substrings below used to be hard-coded (`worktree-agent-a1`,
# `r27`) and matched nothing on this checkout — both blocks recorded a refusal under a caption describing the
# healthy path (showcasecapturecheck arm E). A family substring is now the first of a preferred list that
# selects >= 1 local ref, else the first real ref itself; the caption follows the choice, so a checkout with
# none of the families still records an honest block (a REAL ref, caption saying so) rather than a refusal
# captioned as a measurement. 2026-09-10: the plain `--stray-content=lane` / `--stray-content=lane --abi` pair
# just below was still hard-coded to "lane" and hit the exact same failure the moment a checkout's short-lived
# `lane/*` branches were merged and deleted (routine post-merge cleanup, so this is the COMMON case, not an
# edge one) — moved onto the same _refFamily mechanism rather than adding a third ad hoc substring.
# 2026-09-12: the pick varies with whatever refs the recording checkout holds, so every part of a block now
# follows it. Captions NAME the substring (they said "lane-*" for any family, and "a second ref family" over a
# second block that repeated the first when only one family existed); the second block never re-selects what
# the first showed; the single-branch fallback is a branch no other ref's name contains, so its filter selects
# exactly that branch; every substring is shell-quoted, because add() runs through a shell and a ref name may
# carry characters the shell would expand; and the recorded output is checked against the heading before the
# capture is written (the stray-content agreement check after the run loop).
_localRefs = subprocess.run( "git for-each-ref --format='%(refname:short)' refs/heads", shell=True, cwd=REPO, capture_output=True ).stdout.decode().split()
def _refFamily( preferred, shown="" ):
    """(substring, kind) for one stray-content selection. kind is "family" (the first preferred substring that
    selects a ref `shown` does not), "branch" (no such family: one real branch whose name no other local ref
    contains, so the substring filter selects exactly it) or "none" (nothing left to select: a name no local
    ref carries, which the verb refuses)."""
    fresh = [ r for r in _localRefs if not ( shown and shown in r ) ]
    for sub in preferred:
        if sub != shown and any( sub in r for r in fresh ):
            return sub, "family"
    for r in fresh:
        if sum( r in other for other in _localRefs ) == 1:
            return r, "branch"
    return "no-such-ref", "none"
def _strayScope( sub, kind ):
    return { "family": f"the `{sub}` ref family",
             "branch": f"the one branch `{sub}` (no ref family left to select on this checkout)",
             "none":   f"`{sub}`, which no local ref carries, so the verb REFUSES (exit 1)" }[ kind ]
_famB, _famBKind = _refFamily( [ "lane/", "feat/", "fix/", "worktree-agent-" ] )
_famA, _famAKind = _refFamily( [ "worktree-agent-", "feat/", "fix/", "lane/" ], shown=_famB )
add(S4, f"{BIN} . --stray-content={shlex.quote( _famB )}", f"Which refs of {_strayScope( _famB, _famBKind )} still hold divergent authored work vs HEAD, with verdicts.", timeout=600)
add(S4, f"{BIN} . --stray-content={shlex.quote( _famA )}", f"A second selection, {_strayScope( _famA, _famAKind )}, picked at capture time from the refs this checkout really has and never the selection above: merged refs are OMITTED from the rows and counted in merged=; refs sharing no merge base with HEAD (a shallow clone, or a pre-rewrite history) land in unknown= with ok=\"0\" — the counters always reconcile against refs=.", timeout=600)
add(S4, f"{BIN} . --stray-content={shlex.quote( _famB )} --plan", f"Select the genuinely-unmerged refs of {_strayScope( _famB, _famBKind )} and feed them to merge-scout for a landing order (a fully merged selection yields an empty landing set — still a measurement, disclosed on the root).", timeout=900)
add(S4, f"{BIN} . --stray-content=zzzz-no-such-ref --plan", "A --plan filter that selects NO ref REFUSES (exit 1) naming the substring — before the wave-3 close this fell through to the '>512 refs match' sentence, and --abi under the same filter answered an empty measurement at exit 0.")
add(S4, f"{BIN} . --stray-content={shlex.quote( _famB )} --abi", f"Cross-branch ABI-break gate over {_strayScope( _famB, _famBKind )}: struct byte-contract drift on each ref's AUTHORED paths — exit 2 when any drift row is found (the only kind that gates), 0 when the compared refs are clean, and exit 1 if the --stray-content filter matches no ref at all.", timeout=600)
add(S4, f"{BIN} . --whereis=rankGraphTeleport", "Which ref's tree defines or mentions SYM — HEAD first, then every local branch. The default renders two pages under the same 60-row cap, the definitions page (kind=\"def\" rows and the kind=\"text\" lines no parse read, the references counted in <refs count= next=>) and the whole list, and serves the definitions page when it shows more definitions, whatever its bytes, else only when it is strictly shorter. Which page a run serves depends on the branches it reads, and the root says which: listing=\"defs\" is the definitions page, no listing= is the whole list. In this capture the definitions page shows more definitions, so the default serves it (listing=\"defs\"): HEAD's definition, then the branches' kind=\"text\" rows, with HEAD's references counted rather than listed; some branch copies sit in blobs past the parse guard (<unparsed>).", timeout=600)
add(S4, f"{BIN} . --whereis=rankGraphTeleport --whereis-listing=all", "The whole hit list asked for by name: under the same 60-row cap HEAD's references fill the list before any branch row arrives, so it can show fewer definitions than the definitions page. The default serves this page only when both show the same definitions and the definitions page is not strictly shorter (a tie serves this page); in this capture the default above served the definitions page instead, so the two outputs differ: this page is HEAD's one definition, then its references.", timeout=600)
add(S4, f"{BIN} . --quality-delta=HEAD~1..HEAD --quality-kinds=complexity,dead-code", "A ref range run for two of the sixteen kinds only: the named kinds' rows are exactly their rows in the full answer, the header names the others (kinds_skipped=, skipped_why=\"selector\"), and a pass no named kind needs does not run. The replay a memory-stopped range answer hands back (kinds_next=) is this flag. It needs --quality-delta (either form); refused beside --quality-ack or --quality-baseline.")
add(S4, f"{BIN} . --whereis=rankGraphTeleport --whereis-listing=all --whereis-full-text", "The --whereis-listing=all page with every t= line whole: that page previews each line over 300 B (200 B and t_bytes=, its <t_cut rows= next=> naming this call), and --whereis-full-text replays it with the same listing, window, rows and labels. MCP: full_text=true.")
add(S4, f"{BIN} . --whereis=computeOnePairOverlap --with-history", "Same, plus a git-history <fate> row (never / removed-by-commit) for names no tree carries.", timeout=600)
add(S4, f"{BIN} . --flags", "The dark-content dashboard: gates BUILT but OFF. CHANGED: no longer invents gates from comments/heredocs, so the count only reflects real ifndef/define, CMake option(), and getenv gates.")
add(S4, f"{BIN} . --flags --flip=RIPWIRE_ASAN", "Blast radius of turning ONE gate on: live code, symbols, transitive reach, covering tests.")
add(S4, f"{BIN} . --flags --flip=RIPWIRE_ASA", "Unknown-gate refusal (exit 1) with a did-you-mean from a real edit distance (one character off RIPWIRE_ASAN).")
add(S4, f'{BIN} . --plan-lanes=3 --task="add a --since filter to the doc-drift verb and cover it with tests"', "NEW VERB: pre-hoc lane plan — which of 3 parallel worktrees would COLLIDE, before a line is written. JSON on stdout.")
add(S4, f"{BIN} . --plan-lanes --brief={brief_path}", "NEW VERB, explicit form: one line per lane, lane boundaries are the ones you wrote (the defensible mode).", pre=f"cat {brief_path}")
add(S4, f"{BIN} . --plan-lanes=99 --task=x", "Out-of-range refusal shape for the lane count.")
add(S4, f"{BIN} . --dump-graph --role=import", "NEW VERB (#477): the whole file/import graph as ONE uncapped, versioned JSON document for a tool consumer. totals are totals; omitted counts what this graph leaves out by design; languages says per language whether its edges are a total (unmeasured is not zero). JSON on stdout.")
add(S4, f"{BIN} . --dump-graph --role=call", "Slice-1 refusal shape: call edges are a later slice, so --role=call exits 1 with one stderr line rather than an import-only answer.")
add(S4, f"{BIN} . --layout=Symbol", "CPU/GPU contract view of one struct: computed offsets/sizes/padding + mirror check.")
add(S4, f"{BIN} . --layout=Lang", "The honest refusal (exit 1): Lang is an `enum class`, not a struct — no offsets are fabricated.")
add(S4, f"{BIN} . --doc-drift", "Which of this repo's doc claims are now false. CHANGED: row attribute at= renamed to tgt= (at= is now only the root sha stamp).", timeout=600)
add(S4, f"{BIN} . --doc-drift --gateability", "The finishable to-do list: docs whose LIVE failing anchors a date-stamp would reclassify.", timeout=600,
    post=f"{BIN} . --doc-drift --gateability 2>/dev/null | grep -o '<gateability.*' | sed 's/></>\\n</g' | head -25",
    post_label="Tail of the same output — the `<gateability>` section:")
add(S4, f"{BIN} . --doc-drift --with-history", "Same report, with git history splitting stale mentions into deleted-by-commit vs never-existed.", timeout=600)
add(S4, f"{BIN} . --from-trace=-", "Map a pasted stack trace onto indexed symbols. CHANGED: in_corpus= now reports the real count (was 0).", stdin=trace_path, pre=f"cat {trace_path}")
add(S4, f"{BIN} . --notes", "List all field notes (write-side memory) — the committed .ripwire_notes at the repo root, each with the sha/branch it was recorded at.")
add(S4, f'{BIN} . --pack-task="add a new output format flag to the CLI"', "ONE budget-shared bundle: ranking + top bodies + caller sigs + notes + tests_to_run. CHANGED: <d> rows now carry n=/id=.")
add(S4, f'{BIN} . --pack-task="add a new output format flag to the CLI" --partition=3', "Fan-out form: one shared core + 3 per-agent slices carved along call-graph communities.")
add(S4, f'{BIN} . --for="pagerank power iteration" --with-graph', "Task lens + a compact Mermaid flowchart of the top anchors' 1-hop edges.")
add(S4, f"{BIN} . --export=cc.json:{cc_out}", "Per-file metrics as CodeCharta cc.json.", post=f"wc -c {cc_out} && head -c 400 {cc_out}")
add(S4, f"{BIN} . --batch={batch_path}", "One-turn sweep: 4 newline-delimited verb:arg sub-queries answered in ONE deduped <batch>.", pre=f"cat {batch_path}")

S5 = "self-diagnosis"
add(S5, f"{BIN} . --doctor", "Environment self-check: binary staleness, grammars, cache dir, git, tracked-binary staleness — exit 1 when any check fails (here: the PATH install is older than ./build).")

S6 = "security"
add(S6, f"{BIN} --scan-skill=skills/ripwire-orient/SKILL.md", "Scan a single skill file for injection/exfiltration patterns before installing.")
add(S6, f"{BIN} --scan-skills=skills", "Scan a whole skills directory (exit 2 = CRITICAL, 1 = WARN). Explicit-DIR form only.")

S7 = "knobs / modes"
add(S7, f"{BIN} . --rank-by=churn --top-k=5", "Rank by git change-frequency prior instead of PageRank.")
add(S7, f"{BIN} . --rank-by=churn --include-bots --top-k=5",
    "The same churn prior with bot-authored commits KEPT — they are left out by default (gitmine.h WHOSE HISTORY), so this is the switch that says whose history the ranking counted.")
# THE N IN --since=HEAD~N IS DERIVED, NOT PINNED, because this demo's whole point is visible only inside a
# narrow band and the band MOVES with the repository's own history. Too wide and the global block runs past
# fmt_block's display cut, so the reader never reaches the scoped one, its next= or the stub; too narrow and
# DIR has --limit or fewer touched files, the page does not cut, and the block prints capped="0" with no
# paging half and no next= — the case showing none of what it exists to show. A THIRD constraint squeezes
# from the side: every --exclude lengthens the continuation the scoped page replays, and (as of
# 2026-09-25) next= is now emitted in FULL whatever its length — a narrower corpus keeps the demonstrated
# next= short and readable, not the difference between showing one and showing nothing.
#
# Two hand-measured Ns have now rotted, so the literal is gone: HEAD~7 read of="5" with a 13-row global block
# on 2026-09-12 and a 40-row one (everything cut) on 2026-09-14, because two merges of main landed in the
# branch and HEAD~N is relative. chooseInWindow measures instead, at generation time, against the PUBLISHED
# block — the same publish_block the document is written with, so what it checks is what a reader sees — and
# it takes the smallest N where BOTH N and N-1 satisfy every promise. N-1 is the margin the old comment asked
# for in words: the commit that lands the capture is itself a commit, so a published HEAD~N spans today's
# HEAD~(N-1) plus that commit the moment it is committed, and an N with no margin demonstrates in the
# document and stops demonstrating for anyone who pastes it. Nothing is pinned here but the corpus flags and
# the page size; if no N in range works, the generator REFUSES rather than publish a block that shows
# nothing, and the message says which half broke so the next person re-measures rather than re-guesses.
_IN_DIR      = "src"
_IN_LIMIT    = 3
# The element this case's caption promises, and therefore the one the display cut keeps when it falls past the
# ordinary 30-line window (keep_from_start). It is the SCOPED page's own opening tag: everything the caption
# names — its counts, capped=/has_more=/next_offset=/next=, its rows, and the <symbols stubbed=> stub behind it —
# follows this line, so keeping from here keeps the whole demonstration and elides only the global block's middle.
_IN_KEEP_FROM = '<recent scope='
# The corpus flags are not decoration: they narrow the mined window so the GLOBAL block fits the display cut,
# and they make next= replay real corpus/window flags, which is the fact a hand-spelled next= used to lose.
# --exclude=skills joined them on 2026-09-14 (18 skills/ files in the window, and 17 of the ~24 bytes of
# next= headroom); a fourth exclude then cost more than the cap had left (superseded by the next paragraph).
# --exclude=changelog.d joined them on 2026-10-23 (train 33): the per-change fragment directory holds one small file per
# entry, 16 in the first window that carried it, and they filled the global block past the display cut at every N whose
# src/ page could cut. next= is emitted in full since 2026-09-25, so the headroom note above no longer limits a fourth.
_IN_EXCLUDES = "--exclude=test --exclude=docs --exclude=skills --exclude=changelog.d"

_IN_LIMIT_NARROW = 2   # the page size the last-resort pass tries (see chooseInWindow)
# SHOWCASE-LIMIT-1 (2026-11-19): the page size of the LAST passes, tried only after every --limit=3 and --limit=2 pass and the
# lane-merge pass have refused. A lane whose change window holds only two src/ files (M1, #693: graph.h and resolve.h) cannot
# cut a page of 2, and every wider HEAD~N spans the previous train; the same refusal hit main right after #687 merged. The
# published command spells --limit=1 and the caption says it was the last resort, so a reader sees which page size was used.
_IN_LIMIT_LAST = 1

def inSince( n ):
    """The --since= revision of window n: HEAD~n, or a revision spelled as-is (the lane-merge pass's commit id)."""
    return f"HEAD~{n}" if isinstance( n, int ) else n

def inCaseCmd( n, limit=_IN_LIMIT ):
    """n: HEAD~n, or a revision spelled as-is (the lane-merge pass's commit, see laneMergeSince)."""
    return f"{BIN} . --rank-by=churn-decay --since={inSince( n )} {_IN_EXCLUDES} --in={_IN_DIR} --limit={limit}"

# The probe runs at MODULE INITIALISATION, before the capture loop below and therefore before the per-case
# timeout that loop applies. A non-terminating run here would hang the generator with nothing on stderr and no
# partial document — stalling a release capture with no diagnostic at all — so the budget is explicit and a
# timeout is a REFUSAL, never a silently-skipped window. 120 s is ~200x the measured probe (0.2-0.3 s warm on
# this repo, ~2 s cold) and well under the capture loop's own 600 s cases.
_IN_PROBE_TIMEOUT_S = 120

def inCaseUnshown( n, limit=_IN_LIMIT, keepFrom=_IN_KEEP_FROM ):
    """Which of the caption's promises the PUBLISHED block for HEAD~n does not keep ([] = keeps them all).

    keepFrom is the SAME argument the published block is formatted with, so what this measures is what a reader
    sees — the invariant the comment above insists on. keepFrom=None measures the block as the plain display cut
    would render it, which is how the caption learns whether the kept tail was needed (_inKeptNote below)."""
    try:
        p = subprocess.run( inCaseCmd( n, limit ), shell=True, cwd=REPO, capture_output=True,
                            timeout=_IN_PROBE_TIMEOUT_S, stdin=subprocess.DEVNULL )
    except subprocess.TimeoutExpired:
        sys.exit( f"showcase_capture: refusing to write — the --in= window probe did not terminate within "
                  f"{_IN_PROBE_TIMEOUT_S}s and the window cannot be measured:\n  {inCaseCmd( n, limit )}\n"
                  f"  run that command by hand; this probe precedes the per-case timeout, so a hang here has "
                  f"no other diagnostic" )
    if p.returncode != 0:
        return [f"the run exited {p.returncode}"]
    shown = publish_block( p.stdout, keepFrom )
    scoped = re.search( r'<recent scope="[^"]*"[^>]*>', shown )
    gone = []
    if scoped is None:
        gone.append( "the scoped <recent scope=> page itself (past the display cut: the global block is too wide)" )
    else:
        if 'capped="1"' not in scoped.group( 0 ):
            gone.append( f'capped="1" (the window is too narrow for --limit={limit} to cut)' )
        if "next=" not in scoped.group( 0 ):
            gone.append( "the scoped page's next= (unexpectedly absent — next= is no longer dropped for length, as of 2026-09-25)" )
    if "<symbols stubbed=" not in shown:
        gone.append( "the <symbols stubbed=> stub (past the display cut)" )
    return gone

# lo=1 (N from 2) since 2026-10-25 (train 35): main's first-parent history is one merge commit per train, so every
# HEAD~N with N >= 3 spans a whole earlier train (train 34: 37+ indexed files) and its global <recent> block pushes the
# scoped page past the display cut; HEAD~2 (margin HEAD~1) spans only this train's own merges. Every promise is still
# measured as before; only the smallest N tried moved.
#
# ONE-MERGE TRAINS (train 41b): a train whose only source change arrives as ONE lane merge has, after it, commits that
# touch no source (the pin, the capture itself), so the margin HEAD~(N-1) = HEAD~1 holds no source file at all and every
# N >= 3 spans the previous train. The margin exists to survive the commit that lands the capture; a margin made only
# of source-free commits that sits right behind a MERGE whose first-parent diff touches source is held by that merge —
# the miner counts a merge by its first-parent diff, and the PR's own merge commit on main plays the same part. This
# is a FALLBACK: it is tried only when the scan above found no N, so every train that regenerated before regenerates
# to the same N. A one-merge train that ALSO carries a few source fixes after the merge has a margin of only a few source
# files (train 41b: three), too few for --limit=3 to cut; the last resort repeats the scan with the page size
# _IN_LIMIT_NARROW (the command then spells --limit=2), so the case still shows a capped page and its next=.
def marginHeldByMerge( n, repo, inDir ):
    """True when HEAD~n is a merge whose first-parent diff touches inDir/ and HEAD~n..HEAD touches nothing there."""
    def git( *a ):
        p = subprocess.run( [ "git", *a ], cwd=repo, capture_output=True, text=True, stdin=subprocess.DEVNULL )
        return p.stdout if p.returncode == 0 else None
    parents = git( "rev-list", "--parents", "-n", "1", f"HEAD~{n}" )
    if parents is None or len( parents.split() ) < 3:
        return False
    behind = git( "diff", "--name-only", f"HEAD~{n}", "HEAD", "--", f"{inDir}/" )
    viaMerge = git( "diff", "--name-only", f"HEAD~{n}^1", f"HEAD~{n}", "--", f"{inDir}/" )
    return behind is not None and viaMerge is not None and behind.strip() == "" and viaMerge.strip() != ""

# LANE MERGES (SHOWCASE-LANE-MERGE, 2026-11-14). A lane that merged main has that merge on its first-parent line (#637:
# HEAD~2). Every HEAD~N past the merge also takes in main's whole second-parent side (#637: 84 commits, a 35-row global
# block past the display cut), and every N short of it holds no source (the lane's own work sits behind the merge), so no
# HEAD~N shows and the generator refused: a lane could not regenerate its capture. The last resort walks the first-parent
# line to the newest merge and anchors the window at that merge's SECOND parent (the main tip it took in): the window is
# then the lane's own commits plus the merge, and the probe measures it like any other. It is spelled as a commit id, not
# HEAD~k^2, because the commit that lands the capture moves HEAD~k^2 off the merge (the margin the scan above keeps), while
# a fixed commit only gains that source-free commit. Train tips never reach it: their scan finds an N first.
def laneMergeSince( repo, hi ):
    """The second parent of the newest merge within hi first-parent steps of HEAD, as a 12-hex commit id; else None."""
    p = subprocess.run( [ "git", "rev-list", "--first-parent", "--parents", "-n", str( hi ), "HEAD" ], cwd=repo,
                        capture_output=True, text=True, stdin=subprocess.DEVNULL )
    merge = next( ( row.split() for row in p.stdout.splitlines() if len( row.split() ) >= 3 ), None ) if p.returncode == 0 else None
    return merge[ 2 ][ :12 ] if merge else None

def firstWindow( lo, hi, ok ):
    """The smallest N in (lo, hi] with ok( N ), else None."""
    return next( ( n for n in range( lo + 1, hi + 1 ) if ok( n ) ), None )

def scanPasses( passes, lo, hi ):
    """The first pass, in order, that accepts some N in (lo, hi]: ( N, page limit, why ), else None."""
    for lim, ok, why in passes:
        n = firstWindow( lo, hi, ok )
        if n is not None:
            return n, lim, why( n )
    return None

def windowPasses( unshown, mergeHolds ):
    """The HEAD~N passes as ( tried before the lane-merge pass, the last resorts after it ); a pass is ( limit, ok( N ), why( N ) ).
    A window is accepted when it shows and its margin HEAD~(N-1) either shows too or is held by the merge HEAD~(N-1)."""
    marginShows = lambda n, lim: not unshown( n, lim ) and not unshown( n - 1, lim )
    marginHeld  = lambda n, lim: not unshown( n, lim ) and mergeHolds( n - 1 )
    before = [
        ( _IN_LIMIT, lambda n: marginShows( n, _IN_LIMIT ), lambda n: f"margin HEAD~{n-1} holds" ),
        ( _IN_LIMIT, lambda n: marginHeld( n, _IN_LIMIT ),
          lambda n: f"margin HEAD~{n-1} holds as the merge HEAD~{n-1}: source-free commits behind it, its first-parent diff counted" ),
        ( _IN_LIMIT_NARROW, lambda n: marginShows( n, _IN_LIMIT_NARROW ),
          lambda n: f"--limit={_IN_LIMIT_NARROW}, margin HEAD~{n-1} holds; the margin has too few source files for --limit={_IN_LIMIT}" ),
    ]
    lastResort = [
        ( _IN_LIMIT_LAST, lambda n: marginShows( n, _IN_LIMIT_LAST ),
          lambda n: f"--limit={_IN_LIMIT_LAST}, LAST RESORT: margin HEAD~{n-1} holds; no larger page cuts in any window" ),
        ( _IN_LIMIT_LAST, lambda n: marginHeld( n, _IN_LIMIT_LAST ),
          lambda n: f"--limit={_IN_LIMIT_LAST}, LAST RESORT: margin HEAD~{n-1} holds as the merge HEAD~{n-1}; no larger page cuts in any window" ),
    ]
    return before, lastResort

def laneMergeWindow( laneSince, unshown ):
    """The lane-merge pass (see laneMergeSince): ( commit id, page limit, why ) when that window shows, else None."""
    rev = laneSince()
    if rev is None or unshown( rev, _IN_LIMIT ):
        return None
    return rev, _IN_LIMIT, ( "no HEAD~N shows: the newest first-parent merge took in "
                             "main; the window is this branch's own commits since that main tip" )

def refuseNoWindow( lo, hi, unshown ):
    """Exit naming, for every N tried, which promise HEAD~N and its margin HEAD~(N-1) broke at the usual page size."""
    tried = [ f"HEAD~{n}: {'; '.join( unshown( n, _IN_LIMIT ) ) or 'shows everything'} (margin HEAD~{n-1}: {'; '.join( unshown( n - 1, _IN_LIMIT ) ) or 'shows everything'})"
              for n in range( lo + 1, hi + 1 ) ]
    sys.exit( "showcase_capture: refusing to write — no --since=HEAD~N in [%d,%d] shows what the --in=%s case promises:\n  %s"
              % ( lo + 1, hi, _IN_DIR, "\n  ".join( tried ) ) )

def chooseInWindow( lo=1, hi=14, unshown=None, mergeHolds=None, laneSince=None ):
    """Return ( N, page limit ): N is HEAD~N, or the lane-merge pass's commit id (a str). The passes run in order — the
    HEAD~N scans, the lane-merge window, the --limit=1 last resorts — and the first that finds a window wins; none refuses."""
    unshown = unshown or inCaseUnshown
    mergeHolds = mergeHolds or ( lambda n: marginHeldByMerge( n, REPO, _IN_DIR ) )
    laneSince = laneSince or ( lambda: laneMergeSince( REPO, hi ) )
    before, lastResort = windowPasses( unshown, mergeHolds )
    found = scanPasses( before, lo, hi ) or laneMergeWindow( laneSince, unshown ) or scanPasses( lastResort, lo, hi )
    if found is None:
        refuseNoWindow( lo, hi, unshown )
    n, lim, why = found
    print( f"showcase_capture: --in= case window derived as {inSince( n )} ({why})", file=sys.stderr )
    return n, lim

_inN, _inLimit = chooseInWindow()
# Whether the chosen window needed the kept tail (keep_from_start): measured by re-rendering the SAME window with the
# plain display cut. A train tip answers False and the caption says nothing; a merge-heavy tip answers True and the
# caption says which half of the block the reader is looking at, because a marker alone would not say WHY the middle
# of the global block is the part that went.
_inKept = bool( inCaseUnshown( _inN, _inLimit, keepFrom=None ) )
_inKeptNote = ( "" if not _inKept else
    f" The global block's rows are elided in the MIDDLE here, not at the end: every change window on this branch that is wide "
    f"enough for the scoped page to cut also fills the global block past the display cut (the tool caps it at 40 rows), so the "
    f"cut keeps the scoped page and the stub the caption promises and the `… [N more display lines]` marker counts exactly the "
    f"global rows taken out. The tool's answer is complete either way; only this document's own 30-line window moved." )
_inLimitNote = ( "" if _inLimit == _IN_LIMIT else
    f" This page holds {_inLimit} row(s), not the usual {_IN_LIMIT}: no change window on this branch held enough src/ files "
    f"for a larger page to cut, so the generator fell back to a smaller one (see chooseInWindow)." )
add(S7, inCaseCmd( _inN, _inLimit ), "Scope the recent-changes answer to ONE directory. The global <recent> block stays byte-identical, a second <recent scope=\"src\"> page follows it — n=/of= are its counts (of= IS the total, so the paging half carries no total=), capped=\"1\" has_more=\"1\" next_offset= offset= limit= page it, and next= replays THIS run's own corpus flags (--since/--exclude) so the page it names is a page of the same answer. The symbol map collapses to a disclosed <symbols stubbed=\"1\" would_show= next=/> stub — the map was not asked for and was not ranked at all, which is why the header carries no pr_iters=. merge_bombs_skipped= stays on the global block: it counts the window's skipped commits, not the directory's." + _inLimitNote + _inKeptNote, keep_from=_IN_KEEP_FROM)
add(S7, f"{BIN} . --rank-by=bogus --top-k=5", "An unknown value REFUSES (exit 1), NAMED, with the supported set listed.")
add(S7, f"{BIN} . --callers=rankGraphTeleport --format=columnar", "Columnar output: paths table + parallel arrays, ~15-60% fewer tokens on MANY-row lists — small results can be LARGER (the columnar legend is a fixed cost).")
add(S7, f'{BIN} . --for="cache invalidation" --format=candidates --top-k=5', "Flat top-K export for an external reranker.")
add(S7, f"{BIN} . --callers=rankGraphTeleport --format=bogus", "An unknown --format value REFUSES (exit 1), named, with the supported set listed.")
add(S7, f"{BIN} . --callers=rankGraphTeleport --json", "Machine-parseable JSON, same content, keys mirror the XML attrs.")
add(S7, f"{BIN} . --hotspots --json", "JSON refusal shape: an unsupported verb refuses loudly instead of silently falling back to XML.")
add(S7, f"{BIN} . --hotspots --limit=3 --offset=3", "Pagination: 3 items, skipping the first 3 (deterministic seams).")
add(S7, f"{BIN} . --ignore-tests --top-k=5", "Drop test paths from the corpus before ranking.")
add(S7, f"{BIN} . --exclude=present --exclude=bench --top-k=5", "Drop matching paths (repeatable) before ranking.")
add(S7, f"{BIN} . --map-diff --top-k=5", onTree(
    "Full map re-ranked with teleport toward git-changed files — clean tree, so changed=0 and it degrades to the plain map.",
    "Full map re-ranked with teleport toward git-changed files — recorded against a DIRTY tree, so changed= counts the working copy's files and the teleport is live."))
add(S7, f"{BIN} . --no-cache --top-k=3", "Force a cold parse (bypass the warm TMPDIR cache) — shows the cold-vs-warm cost.", timeout=600)
add(S7, f"{BIN} . --cache={cache_out} --top-k=3", "Explicit incremental cache at a path OUTSIDE the repo (first call writes it).", post=f"wc -c {cache_out}")
add(S7, f"{BIN} . --max-file-size=8K --top-k=3", "Skip files above a size bound before parsing (note the corpus shrink in the header).")
add(S7, f"{BIN} . --scip=does_not_exist.scip --callers=rankGraphTeleport", "SCIP overlay with a missing index REFUSES (exit 1) naming the file — never silently serves the name-based map you named a precision index to improve on (it used to degrade in silence).")
add(S7, f"{BIN} src test --top-k=5", "Multi-root workspace: ONE merged graph over two roots, paths labeled <root>/<rel>.")
add(S7, f"{BIN} . --eval", "Self-eval: co-change recall vs BM25.", timeout=900)
add(S7, f"{BIN} . --eval-retrieval", "Known-item retrieval eval: MRR + recall@k per ranker per query mode.", timeout=900)
add(S7, f"{BIN} . --eval-stray={stray_tsv_path}", "Labelled verdict-accuracy eval for --stray-content — three labels over REAL local refs (names resolved at capture time); exit 3 when accuracy is under the floor. Read got= against v= in the stray-content run: a ref the verb could not analyse (unknown) must never be credited as a merged hit.", timeout=900, pre=f"cat {stray_tsv_path}")
add(S7, f"{BIN} skills --eval-skills={skills_tsv_path}", "Labelled skill-ROUTING eval over the repo's own skills/ directory (4 hand-labelled prompts).", timeout=600, pre=f"cat {skills_tsv_path}")
add(S7, f"{BIN} wrap claude", "Print the recipe to wire ripwire into Claude Code as an MCP server.")
add(S7, f"{BIN} --version", "Version + short build info.")


S2B = "navigate — seeds, claims, slices, shapes"
add(S2B, f"{BIN} . --at={SEED_FILE}:{SEED_LN}", "Hold a LOCATION, not a name: the enclosing-definition chain at FILE:LINE (a compiler error, a diff hunk, a stack frame), outermost -> innermost.")
add(S2B, f"{BIN} . --callers=@{SEED_FILE}:{SEED_LN}", "The same seed in a SELECTOR position: @FILE:LINE resolves to the innermost enclosing definition, then --callers runs on it.")
add(S2B, f"{BIN} . --at={SEED_FILE}:999999", "A seed past the end of the file — the refusal shape for a faulted location.")
add(S2B, f'{BIN} . --verify="calls(runDefaultMap, rankGraphTeleport)"', "VERIFY a closed claim in one call: three-valued verdict (confirmed / refuted / not-established) with the evidence rows inline.")
add(S2B, f'{BIN} . --verify="unused(rankGraphTeleport)"', "A claim that is FALSE — the refuted shape, with the references that refute it.")
add(S2B, f'{BIN} . --verify="contains(src/graph.h, \\"no such literal anywhere\\")"', "A literal-scan absence: refuted only with complete= evidence, never on a partial scan.")
add(S2B, f'{BIN} . --verify="frobnicate(x)"', "An unparseable claim — the refusal names the accepted shapes.")
add(S2B, f"{BIN} . --slice=rankGraphTeleport", "Bare --slice=SYM: the INVENTORY of sliceable locals (<v n= l= t=/>), so a caller can pick VAR.")
add(S2B, f"{BIN} . --slice=rankGraphTeleport:teleport", "Intra-procedural def-use slice of ONE variable: one <s> row per line touching it, k=def|use|both, reaching definitions flow-sensitive (reach=cfg).")
add(S2B, f"{BIN} . --slice=rankGraphTeleport:teleport --slice-flow=back --slice-depth=3", "TRANSITIVE backward value-flow from the seed variable, bounded BFS (depth= disclosed; a cut frontier says flow_truncated=1).")
add(S2B, f"{BIN} . --slice=rankGraphTeleport:teleport --slice-flow=fwd", "Forward flow: which statements the seed's value reaches, at the default depth bound.")
add(S2B, f"{BIN} . --slice=rankGraphTeleport:nosuchvar", "A variable the definition does not bind — the refusal shape, naming the inventory.")
add(S2B, f"{BIN} . --slice-depth=3", "--slice-depth without --slice-flow is refused loudly rather than silently ignored.")
add(S2B, f"{BIN} . --slice=rankGraphTeleport:teleport --legend=compact", "The compact legend posture: rows byte-identical, a versioned schema id replaces the repeated explanatory prose — for a many-small-calls loop.")
add(S2B, f"{BIN} . --pattern='rankGraphTeleport($A, $B, $C)'", "Structural search written in CODE: $NAME binds one node; grammars=/shapes= disclose what the pattern became per grammar (a 3-argument call shape — the 2-argument spelling has no call site in this repo and correctly reports hits=0).")
add(S2B, f"{BIN} . --pattern='DISCLOSE(...)'", "The ellipsis form over a macro-shaped call site; unsupported= names the families this verb does not serve.")
add(S2B, f"{BIN} . --pattern='x'", "A pattern that collapses to a bare token is REFUSED — never reported as hits=0.")
add(S2B, f"{BIN} . --grep=DISCLOSE --and=cache", "Boolean grep: hits where BOTH literals share the matched line (--grep-scope=line is the default).")
add(S2B, f"{BIN} . --grep=DISCLOSE --not=test --grep-scope=file", "Drop every hit in a file that ALSO contains the --not literal anywhere (file scope).")
add(S2B, f"{BIN} . --grep=DISCLOSE --grep=cache", "A second --grep= REFUSES and names --and= as the AND spelling — no silent overwrite.")
add(S2B, f"{BIN} . --grep=pageoffset", "Smart case (the default): an all-lowercase pattern finds the camelCase spelling \u2014 pageOffset is a hit here, where a byte-exact scan would answer 0.")
add(S2B, f"{BIN} . --grep=pageoffset --case=sensitive", "--case=sensitive is the byte-exact reading: the same all-lowercase pattern answers only its exact spelling (hits= drops from the folded answer's 282 to 9), and case_only= on that folded answer said 273 rows matched only through the fold.")
add(S2B, f"{BIN} . --grep=DISCLOSE --grep-in=any", "Span tiers off: the exhaustive view — the comment and string hits the default tier held back (suppressed_comment=96 / suppressed_string=29 in the plain --grep block above) now print alongside the code hits; hits= grows accordingly.")
add(S2B, f"{BIN} . --grep=deterministic", "A literal whose classified hits are all prose: the answer serves tier=\"comment+string\" rather than an empty code tier, and tier_unclassified= says how many hits the fixed parse budget never classified.")
add(S2B, f"{BIN} . --grep=DISCLOSE --handles", "h= on each editable enclosing-symbol row: a freshness-pinned identity an edit verb can target and must refuse on after any file change.")
add(S2B, f"{BIN} . --grep=DISCLOSE --legend=compact", "The grep compact legend (ripwire.grep/v1).")
add(S2B, f'{BIN} . --for="tree-sitter parse of a source file" --legend=compact', "The --for compact legend (ripwire.for/v1) — every data/completeness attribute kept.")
add(S2B, f'{BIN} . --for="tree-sitter parse of a source file" --sections=lego,compose', "Restore the <lego>/<compose> sections the --for bundle collapses to a counted stub by default (this is the stub's own next= spelling).")
add(S2B, f'{BIN} . --for="tree-sitter parse of a source file" --auto-bodies', "Opt OUT of compact conceptual serving: restore the rank-first auto <bodies> walk (bundle=\"auto\").")
add(S2B, f'{BIN} . --for="quality delta acks ledger rubber stamp"', "Doc-mention surfacing (default ON): a markdown doc naming a top-resolved symbol in a backtick rides in below that symbol — the root's doc_mentions= attribute counts the docs it surfaced.")
add(S2B, f'{BIN} . --for="quality delta acks ledger rubber stamp" --no-doc-mention', "The same task with doc-mention surfacing OFF — the contrast the flag exists for (no doc_mentions= on the root).")
add(S2B, f"{BIN} . --safe-delete=rankGraphTeleport", "\"Can I delete this?\" — callers + transitive impact + every use site + how much of the radius is tested, composed in ONE call; risk= names what was found, never a verdict.")
add(S2B, f"{BIN} . --safe-delete=DoesNotExist", "Unknown-symbol refusal shape for --safe-delete.")
add(S2B, f"{BIN} . --handoff", "The continuation packet for the NEXT session: <verified> disk truth (branch/sha, changed symbols, blast radius, tests) + <heuristic> labeled suggestions. Recorded against " + TREE + ".")
add(S2B, f"{BIN} . --handoff --token-budget=1200", "The same packet under a hard ceiling: heuristic rows drop tail-first (withheld= disclosed), verified rows never drop.")
add(S2B, f"{BIN} . --skipped", "WHY a file is not in the index (oversize / excluded / unsupported-ext / gitignored) and which indexed files it cannot vouch for (degraded-parse, minified-suspect), plus the per-language census.")
add(S2B, f"{BIN} . --no-ignore --top-k=3", "Crawl paths the repo's own .gitignore covers (default honours it and discloses ignored_files=/ignored_dirs= only when it dropped anything — this repo's crawl drops nothing, so the header is identical to the default map's; --skipped's ignore_mode= says which rule applied).")
add(S2B, f"{BIN} . --no-stable --top-k=3", "--no-stable outside --mcp: what the flag does (or says) when there is no stable-by-default ordering to opt out of.")
add(S2B, f'{BIN} . --run-trace="cat {trace_path}; exit 1"', "EXEC-MODE --from-trace: run a command, and on a non-zero exit map its captured output onto indexed symbols in the same call — the whole fix-loop entry. ripwire exits 4 here because the wrapped command failed, which is the signal, not an incident.")
add(S2B, f'{BIN} . --run-trace="true"', "A command that exits 0: a minimal success record (exit, measured duration, disclosed output tail) and NO bundle — nothing failed, nothing to map.")
add(S2B, f'{BIN} . --run-trace="sleep 30" --run-timeout=2', "A command still running at the cap: its process group is killed and the run reports timed_out=1 — an honest timeout, never an empty success.", timeout=120)
add(S2B, f"{BIN} . --run-timeout=5", "--run-timeout alone is refused loudly (it only modifies --run-trace).")

S4B = "assess quality — the wider lens family"
add(S4B, f"{BIN} . --quality-panel", "THE single wide-angle quality read: six families in one pass, an eligible/ranked shortlist rather than a firehose.", timeout=600)
add(S4B, f"{BIN} . --biggest-first --limit=8", "Per-function size ranking, largest Halstead volume/token entropy/lines first — a size proxy, not a readability order (withdrawn, docs/EVALS.md §8) — a RANKING lens, not a grade.")
add(S4B, f"{BIN} . --comment-coherence --limit=8", "Functions WITH a doc comment, most name-restating first: c_coeff (high = the comment repeats the name) and cic (Jaccard of comment vs identifier vocabulary), both reported, never collapsed.")
add(S4B, f"{BIN} . --context-ratio --limit=8", "The local-reasoning lens: to understand this symbol, how much must you know that is NOT in front of you (ent_ratio= edge share, read_ratio= token-weighted).")
add(S4B, f"{BIN} . --nonlocal-state --limit=8", "Per function, the non-local MUTABLE state it can reach (transitively), most writes first — unsound by construction, and the legend says where.")
add(S4B, f"{BIN} . --ensemble --limit=8", "The family join: per function, which of four orthogonal evidence families fire, ranked by how many agree.")
add(S4B, f"{BIN} . --field-affinity", "The cache-locality lens over every aggregate: fields READ TOGETHER but declared FAR APART (split-line / straddle findings, Chilimbi separation weight) — advice only, never a rewrite.", timeout=600)
add(S4B, f"{BIN} . --field-affinity=Symbol", "The same lens narrowed to ONE struct — the one --layout=Symbol shows the offsets for.")
add(S4B, f"{BIN} . --naming-consistency --limit=8", "The corpus's OWN case-convention vote per (language, kind) group; off-convention names get a mechanical propose= (a suggestion, never a blind rename).")
add(S4B, f"{BIN} . --naming-calibration", "Score the naming-* rules against this repo's own rename history: proxy=old/(old+new) per rule, 0.50 = chance; read pairs= (sample size) first.", timeout=600)
add(S4B, f"{BIN} . --lint --naming-locals", "The opt-in --lint modifier: naming predicates over LOCAL variable names too, C/C++ only, only inside functions already past a size/complexity gate.")
add(S4B, f"{BIN} . --lint-catalog", "The built-in rule registry — one row per rule with sev=/category=/rationale/lang=/since=; no corpus needed.")
add(S4B, f"{BIN} . --legend-dict", "The session legend dictionary the MCP server serves as ripwire://legend-dict/full — one definition per line, headed by its dictv= version; no corpus needed. =roster lists the completeness attributes it defines.")
add(S4B, f"{BIN} . --lint --lint-select=cache-", "Run ONLY one rule family; the root carries selected=\"K of N\" so a filtered zero is never confusable with an unfiltered one.")
add(S4B, f"{BIN} . --lint --lint-ignore=naming-,cache-", "DROP two families, applied after selection; the raw select=/ignore= you passed rides on the root.")
add(S4B, f"{BIN} . --lint --lint-select=goto --lint-max-per-rule=4", "A rule that spends its own match budget (here 4, set BELOW the default 5000 so the floor shows on this repo): goto carries count_capped=\"1\", its count= is a FLOOR, and the root names the call that counts the rest — findings_next= re-runs only the floored rules under a 10x budget.")
add(S4B, f"{BIN} . --lint --lint-select=goto --lint-max-per-rule=40", "Pasting that findings_next=: the same rule under a 10x budget counts its true total — no count_capped=, no findings_next=.")
add(S4B, f"{BIN} . --lint --lint-select=cach-", "An unresolvable PREFIX refuses (exit 1) with a did-you-mean from a real edit distance (one character off cache-).")
add(S4B, f"{BIN} . --lint --lint-select=nosuchfamily", "A PREFIX with no near miss at all: the refusal points at --lint-catalog instead of guessing.")
add(S4B, f"{BIN} . --lint --sarif", "The SAME findings as SARIF 2.1.0 (what github/codeql-action/upload-sarif consumes) — pure re-serialization, results count == the native run's.",
    post=f"{BIN} . --lint --sarif 2>/dev/null | python3 -c 'import sys,json; d=json.load(sys.stdin); r=d[\"runs\"][0]; print(\"sarif\", d[\"version\"], \"rules=\", len(r[\"tool\"][\"driver\"][\"rules\"]), \"results=\", len(r[\"results\"]))'",
    post_label="Parsed summary of the same SARIF (past the display cut):")
add(S4B, f"{BIN} . --lint --sarif --limit=5", "SARIF is always the FULL result set: paging alongside it refuses loudly.")
add(S4B, f"{BIN} . --dmm", "The Delta Maintainability Model scalar for the WORKING TREE vs HEAD — recorded against " + TREE + " (the sandbox section shows a real delta). UNAVAILABLE is a stated reason, never 0 or 1.")
add(S4B, f"{BIN} . --dmm=HEAD", "The per-commit scalar: HEAD vs its first parent, with the three separately actionable sub-scores.", timeout=600)
add(S4B, f"{BIN} . --dmm=HEAD~3..HEAD", "The range form: tree HEAD vs tree HEAD~3.", timeout=600)
add(S4B, f"{BIN} . --cochange --cochange-groups", "Modularity-violation GROUPS instead of pairs: \"X co-changes with {A,B,C}, none of which it depends on\" — a greedy cover, disclosed as greedy.", timeout=600)
add(S4B, f"{BIN} . --cochange --cochange-recur=2", "Only pairs whose co-change RECURS in 2+ sub-windows of the mined window (sub_windows= is the denominator) — a one-off sprint stops reading like a structural defect.", timeout=600)
add(S4B, f"{BIN} . --html={html_out} --color-by=community", "The HTML graph with the initial colour mode set to community (the page embeds all five modes and keeps a live selector).", post=f"wc -c {html_out}")
add(S4B, f"{BIN} . --index-out={idx_out}", "CI generate-and-exit: cold-parse once and write the committable parse blob under both names (lean + rich), no map on stdout.", timeout=600,
    post=f"wc -c {idx_out}.lean.ripwirecache {idx_out}.rich.ripwirecache")   # sizes only — an `ls -l` here leaked the owner column into the public capture (ripwirepubliccheck arm 5)
add(S4B, f"{BIN} . --cache={idx_out}.lean.ripwirecache --top-k=3", "Consume the lean artifact in a PR job: restore-equivalence, never blob-byte-identity.")
add(S4B, f"{BIN} . --pin-census={census_out} --top-k=3", "Eval-only: a per-call-site census of WHICH mechanism resolved each call, and the canonical id of every surviving target.", post=f"head -8 {census_out}; wc -l {census_out}")
add(S4B, f"{BIN} . --plan-lint=test/planlintfix/wave.md", "The house PLAN/DESIGN format's STRUCTURE check — never semantics; exit 2 when a card or ledger row gates.")
add(S4B, f"{BIN} . --plan-lint=test/planlintfix/wave_ledger.md", "The ledger-shaped fixture through the same check (exit 2: one gating card).")
add(S4B, f"{BIN} . --doctor --agent=claude", "--doctor plus a LIVE integration inspection for one agent: PATH binary, installed-skill manifest parity, hook executability, MCP wiring — read-only, fixed repair commands, never config contents; exit 1 when any check fails.")
add(S4B, f"{BIN} . --doctor --agent=nosuch", "Other --agent values refuse.")

# --- the sandbox clone: verbs that need a DIRTY tree -------------------
S8 = "the dirty-tree verbs (throwaway clone, NOT the read-only repo)"
D = ABIN
add(S8, f"{D} . --situ", "Situational report for a real diff: blast radius + tests + co-change + forgotten co-change partners.", cwd=DIRTY)
add(S8, f"{D} . --test-gate", "The pre-PR gate with real obligations — exit 4 when tests-to-run or untested blast radius is non-empty.", cwd=DIRTY)
add(S8, f"{D} . --quality-delta", "Every row carries p=\"file:line\", the gating rows are marked gating=\"1\" and now bar= (the threshold each numeric row is judged against), and the exit-2 refusal prints a naming line on stderr; a gating row carries a pasteable next=.", cwd=DIRTY)
add(S8, f"{D} . --quality-delta --legend=full", "The same gating report under --legend=full — same rows, same exit 2; the default compact comment (schema=\"ripwire.quality-delta/v1\", the shape an agent's edit loop should run) becomes ~4 KB of prose legend.", cwd=DIRTY)
add(S8, f"{D} . --quality-delta --json", "The same findings as JSON (one of the CI/scripting verbs --json supports) — same exit 2 as the XML form.", cwd=DIRTY)
add(S8, f"{D} . --quality-delta --quality-ack --ack-only=zzznope", "NEW FLAG: --ack-only matching nothing REFUSES rather than falling back to acking everything.", cwd=DIRTY)
add(S8, f"{D} . --quality-delta --quality-ack --ack-only=api-surface", "NEW FLAG: ack only the api-surface findings — a per-finding ratchet instead of a rubber stamp.", cwd=DIRTY)
add(S8, f"{D} . --quality-delta", "Re-run after the partial ack: acked=3, the rest still gate (exit 2).", cwd=DIRTY)
add(S8, f"{D} . --ack-only=gating", "--ack-only WITHOUT --quality-ack REFUSES loudly (exit 1, the pairing named) — it used to be silently ignored.", cwd=DIRTY)
add(S8, f"{D} . --edit-check=nonNegativeFloatDescKey", "A real contract-change: was=1 now=2 params, with the call sites that are now provably incompatible, and a pasteable next= (--uses=SYM) on the root.", cwd=DIRTY)
add(S8, f"{D} . --edit-check=nonNegativeFloatDescKey --legend=full", "The same verdict under --legend=full: the default's one compact comment (the post-edit reflex at its cheapest) becomes ~5.7 KB of prose legend, every <c incompatible=> row identical.", cwd=DIRTY)
add(S8, f"{D} . --pr-context", "The review-evidence bundle with an actual changed file.", cwd=DIRTY)
add(S8, f"{D} . --map-diff --top-k=5", "The map re-ranked with a teleport toward the changed file (changed=1 here, not 0).", cwd=DIRTY)
add(S8, f"{D} . --clones", "The duplicated helper the sandbox edit introduced shows up as a clone group.", cwd=DIRTY)
add(S8, f"{D} . --stray-content=zz-orphan", "CHANGED: a ref with NO merge base with HEAD now reports v=\"unknown\" ok=\"0\" in its own bucket — the absence of an answer, never a claim it is merged. (The sandbox carries a deliberately parentless branch built with `git commit-tree`; a shallow CI clone puts every ref here.)", cwd=DIRTY, timeout=600)
add(S8, f"{D} . --stray-content=zz-orphan --plan", "CHANGED: --plan surfaces those same refs as an <undetermined> row rather than silently dropping them.", cwd=DIRTY, timeout=600)
add(S8, f"{D} . --dmm", "The DMM scalar on a REAL delta: the sandbox edit grew one unit past the nesting/complexity thresholds and added an 8-parameter one, so dmm is low and the three sub-scores say which property moved.", cwd=DIRTY)
add(S8, f"{D} . --quality-delta --scope=src/graph.h", "OWNERSHIP partition for a shared tree: every regression here lives in src/infra/, so under a scope naming src/graph.h they ALL print under <out-of-scope> with a do-not-ack banner and never gate — scoped-out-gating= says how many would have.", cwd=DIRTY)
add(S8, f"{D} . --quality-delta --quality-ack --scope=src/graph.h --ack-only=api-surface", "The rubber-stamp guard: an --ack-only that names an OUT-OF-SCOPE row refuses (exit 1) and writes nothing.", cwd=DIRTY)
add(S8, f"{D} . --handoff", "The continuation packet with a REAL diff: verified changed symbols + blast radius + tests-to-run, then the heuristic rows.", cwd=DIRTY)
add(S8, f'{D} . --note-add="lessByScoreDescId: keep this branch-free — it sits inside the PageRank sort comparator"', "Pin a field note (write-side memory) to a symbol; committed to .ripwire_notes in the sandbox. The BARE name is resolved through the same resolver the read verbs use and stored as the canonical id — the rewrite is echoed on stderr, because a silent one is not a disclosure.", cwd=DIRTY)
add(S8, f"{D} . --notes", "The note is listed under the canonical id, dangling=\"0\" — i.e. it will actually surface. (Before the H1 fix the bare name was stored verbatim and read dangling=\"1\": recorded, and surfaced nowhere.)", cwd=DIRTY)
add(S8, f'{D} . --note-add="gitOneLine: which one?"', "Two definitions carry this name, so the write REFUSES rather than pick one: a note keys ONE canonical id, and an ambiguous selector is refused, never silently narrowed. Every candidate is named, with a runnable retry.", cwd=DIRTY)
add(S8, f'{D} . --note-add="lessByScoreDescIdd: typo"', "A name that resolves to nothing is refused with the read verbs' own did-you-mean — never written as a dead note.", cwd=DIRTY)
add(S8, f'{D} . --note-add="src/infra/sortutil.h::rw::sortutil::lessByScoreDescId: chose the flat two-branch compare over the nested ladder because the comparator sits inside the PageRank sort"', "The same symbol addressed by its CANONICAL id: already canonical, so nothing is rewritten and both notes land on ONE target.", cwd=DIRTY)
add(S8, f"{D} . --expand=lessByScoreDescId --top-k=0", "Both notes riding along with the symbol's body — the <note> elements follow the body, past the display cut, so they are extracted below.", cwd=DIRTY,
    post=f"{D} . --expand=lessByScoreDescId --top-k=0 2>/dev/null | sed 's/></>\\n</g' | grep -A2 '<note'", post_label="The <note> element on the same output — past the 30-line display cut above:")
add(S8, f"{D} . --replace-symbol-body=lessByScoreDescId --edit-payload={empty_payload_path}", "An EMPTY payload refuses — it never implies deletion.", cwd=DIRTY)
add(S8, f"{D} . --replace-symbol-body=lessByScoreDescId --edit-payload={payload_less_path}", "Whole-symbol replace without a whole-file read: the payload is the ORIGINAL flat body, so this edit undoes the sandbox's deep-nesting regression. The receipt's span is the POST-edit byte range; replaced_bytes counts the old bytes overwritten.", cwd=DIRTY, pre=f"cat {payload_less_path}")
add(S8, f"{D} . --edit-check=lessByScoreDescId", "The closed loop: contract unchanged (same params, same publicness) after the replace — nothing provably incompatible.", cwd=DIRTY)
add(S8, f"{D} . --insert-after-symbol=lessByScoreDescId --edit-payload={payload_note_path}", "Insert immediately AFTER one uniquely-resolved definition; replaced_bytes=0 because the insert verbs never overwrite. The receipt carries the folded post-edit verification (lines=, edit_check, tests_to_run) so the loop closes in one call.", cwd=DIRTY)
add(S8, f"{D} . --insert-after-symbol=lessByScoreDescId --edit-payload={payload_note_path} --no-post-check", "The opt-out: the same insert with the folded verification skipped — lines= still rides (it is free), edit_check/tests_to_run do not, and the two pasteable commands stay on stderr.", cwd=DIRTY)
add(S8, f"{D} . --insert-before-symbol=nonNegativeFloatDescKey --edit-payload={payload_note_path} --edit-target-file=src/infra/sortutil.h", "Insert BEFORE, with --edit-target-file pinning which same-named definition (here unambiguous — the disambiguator is simply honoured).", cwd=DIRTY)
add(S8, f"{D} . --replace-symbol-body=DoesNotExist --edit-payload={payload_note_path}", "An unknown TARGET refuses and leaves every file byte-identical.", cwd=DIRTY)
add(S8, f"{D} . --edit-plan={edit_plan_path} --dry-run", "A versioned multi-edit TRANSACTION preflighted without writing: the receipt shows what each op would read and touch.", cwd=DIRTY, pre=f"cat {edit_plan_path}")
add(S8, f"{D} . --edit-plan={edit_plan_path} --apply", "The same plan committed: per-file locks, re-verify-before-write, atomic rename, rollback on a later failure.", cwd=DIRTY)
add(S8, f"{D} . --edit-plan={edit_plan_path}", "Neither --dry-run nor --apply: the mode is explicit, so this refuses.", cwd=DIRTY)
add(S8, f"{D} . --quality-delta", "After the agent's edits: the complexity/nesting rows on lessByScoreDescId are gone (the replace undid them), the rest still gate (exit 2).", cwd=DIRTY)
add(S8, f"{D} . --quality-baseline", "REFUSES, exit 1: this sandbox tree is already regressed, and pinning here would swallow that debt into the floor so every later delta read clean. It names how many gating findings it would absorb, the first of them, and the way forward.", cwd=DIRTY)
add(S8, f"{D} . --quality-baseline --allow-dirty", "The consent form: pin anyway. The sidecar is stamped with the dirty pin and the absorbed count, so the fact outlives the process that knew it.", cwd=DIRTY, post="wc -c .ripwire_quality_baseline && head -c 300 .ripwire_quality_baseline")
add(S8, f"{D} . --quality-delta", "Against that sidecar the same tree reads regressions=0 — but baseline_absorbed= is on the root, so this green means clean SINCE THE PIN, never clean. A baseline is a floor YOU chose, and it belongs BEFORE the change.", cwd=DIRTY)

S9 = "the MCP dialect — the same verbs over stdio JSON-RPC (one-shot exchange, not a persistent server)"
add(S9, mcp(MCP_INIT, '{"jsonrpc":"2.0","id":2,"method":"tools/list"}'), "initialize + tools/list: the manifest an agent host loads at session start — every verb's name, description and input schema.",
    post=mcp(MCP_INIT, '{"jsonrpc":"2.0","id":2,"method":"tools/list"}') + f" | tail -1 | python3 {manifest_py}",
    post_label="The manifest, summarised (name / description bytes / required args) — what the host pays in context every session:")
add(S9, mcp(MCP_INIT, '{"jsonrpc":"2.0","id":2,"method":"tools/list"}') + " --mcp-tools=core", "--mcp-tools=core: the server lists only the core profile's tools (explore, batch, from_trace, impact, uses, fetch_body, edit_check, quality_delta), so a host that loads every schema at session start pays only for those.",
    post=mcp(MCP_INIT, '{"jsonrpc":"2.0","id":2,"method":"tools/list"}') + f" --mcp-tools=core | tail -1 | python3 {manifest_py}",
    post_label="The core manifest, summarised (name / description bytes / required args):")
add(S9, mcp(MCP_INIT, mcp_call("for", task="pagerank power iteration")), "MCP `for`: always bundle=sigs (never the CLI's compact route), the same ranked signatures as --for.")
add(S9, mcp(MCP_INIT, mcp_call("whereis", symbol="rankGraphTeleport"), mcp_call("whereis", symbol="computeOnePairOverlap").replace('"id":2', '"id":3', 1)) + " --mcp-legend=inline", "--mcp-legend=inline: every answer of the stdio session carries its own legend (the default, session, sends each definition once per session after the first answer).")
add(S9, mcp(MCP_INIT, mcp_call("explore", task="add a new output format flag to the CLI", budget_tokens=2000)), "MCP `explore` = --pack-task under a token budget, one call.")
add(S9, mcp(MCP_INIT, mcp_call("fetch_body", handle="rankGraphTeleport")), "MCP `fetch_body`: the lazy-body handle posture — bodies only after ranked retrieval, by bare name here.")
add(S9, mcp(MCP_INIT, mcp_call("grep", pattern="DISCLOSE", limit=3)), "MCP `grep` with paging args.")
add(S9, mcp(MCP_INIT, mcp_call("slice", symbol="rankGraphTeleport", var="teleport", flow="back", depth=3)), "MCP `slice` — the CLI's --slice/--slice-flow/--slice-depth as one verb.")
add(S9, mcp(MCP_INIT, mcp_call("find_symbol", symbol="DoesNotExist")), "MCP error shape: an unknown symbol comes back as a JSON-RPC error/refusal, not an empty success.")
add(S9, mcp(MCP_INIT, mcp_call("batch", queries=[{"verb": "for", "task": "incremental cache invalidation"}, {"verb": "find_referencing_symbols", "symbol": "rankGraphTeleport"}, {"verb": "grep", "pattern": "DISCLOSE", "limit": 2}])), "MCP `batch`: three independent read queries answered in ONE round-trip — NOTE the sub-query grammar is {verb, ...args} objects with MCP verb names, not the CLI --batch file's verb:arg lines.")
add(S9, mcp(MCP_INIT, mcp_call("batch", queries=["for:incremental cache invalidation", "callers:rankGraphTeleport"])), "The CLI --batch spelling handed to MCP `batch`: refused, with the accepted shape named.")
add(S9, mcp(MCP_INIT, mcp_call("edit_check", symbol="rankGraphTeleport")), "MCP `edit_check` on " + TREE + ".")
add(S9, mcp(MCP_INIT, mcp_call("edit_check", symbol="rankGraphTeleport", legend="compact")), "The same MCP `edit_check` with legend:\"compact\" — the CLI --legend=compact dialect on the MCP side (declared on the 16 XML verbs): ~5.5 KB of legend down to ~600 B, rows identical; an unknown or empty legend value is refused, never read as the default.")
add(S9, mcp(MCP_INIT, '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"nosuchverb","arguments":{"path":"."}}}'), "An unknown verb name — the JSON-RPC error shape.")

# --- build the sandbox clone (was hand-built in the 07-27 round; folded in so
# --- regeneration stays ONE command). git clone --local + ONE deliberate
# --- regression in src/infra/sortutil.h carrying four shapes: a preexisting fn made
# --- deeply nested, an arity change 1 -> 2, a copy-paste duplicate helper, a
# --- new 8-parameter public fn. Plus a parentless zz-orphan-lane branch
# --- (git commit-tree) feeding --stray-content's no-merge-base bucket.
def mustReplace( text, old, new, what ):
    n = text.count( old )
    if n != 1:
        print( f"FATAL: sandbox edit anchor for '{what}' found {n}x (expected 1) — src/infra/sortutil.h drifted; update the anchors in showcase_capture.py", file=sys.stderr )
        sys.exit( 1 )
    return text.replace( old, new )

if os.path.isdir( DIRTY ):
    shutil.rmtree( DIRTY )
subprocess.run( [ "git", "clone", "--local", "--quiet", REPO, DIRTY ], check=True )
# the clean sandbox for the --show-stale contrast pair: HEAD's own ledger + ONE demo ack row whose key
# no current measurement produces — stale by construction, so the collapsed/restored contrast regenerates
# identically on every machine instead of depending on whatever drift the release checkout happens to have
if os.path.isdir( CLEAN ):
    shutil.rmtree( CLEAN )
subprocess.run( [ "git", "clone", "--local", "--quiet", REPO, CLEAN ], check=True )
# the clone carries REPO's own origin/main ref, so --quality-delta measures the SAME range there as here
# (objects already exist via --local; this is ref metadata, no network, no new objects) — without it the
# range mis-resolves and every historical ack reads stale, which would demo the flag honestly badly
_originMain = subprocess.run( [ "git", "-C", REPO, "rev-parse", "--verify", "--quiet", "origin/main^{commit}" ],
                              capture_output=True, text=True ).stdout.strip()
if not _originMain:
    sys.exit( "showcase_capture: " + REPO + " has no origin/main ref (a --single-branch clone of another branch?): "
              "`git fetch origin main:refs/remotes/origin/main` first, the --quality-delta captures measure that range" )
subprocess.run( [ "git", "-C", CLEAN, "update-ref", "refs/remotes/origin/main", _originMain ], check=True )
with open( os.path.join( CLEAN, ".ripwire_quality_acks" ), "a" ) as _ackf:
    _ackf.write( "ack api-surface 0123456789abcdef 1 showcase demo row: no current finding carries this key, so it folds silently until --show-stale prints it back\n" )
subprocess.run( "git branch zz-orphan-lane $(git commit-tree 'HEAD^{tree}' -m 'zz-orphan-lane: parentless probe branch for the no-merge-base bucket')",
                shell=True, cwd=DIRTY, check=True )

sortutil_path = os.path.join( DIRTY, "src", "infra", "sortutil.h" )
src = open( sortutil_path ).read()

OLD_LESS = """inline bool lessByScoreDescId( const std::vector<float>& scores, std::uint32_t a, std::uint32_t b ) noexcept
{
    if( scores[a] != scores[b] )
    {
        return scores[a] > scores[b];
    }
    return a < b;
}"""
NEW_LESS = """inline bool lessByScoreDescId( const std::vector<float>& scores, std::uint32_t a, std::uint32_t b ) noexcept
{
    if( a < scores.size() )
    {
        if( b < scores.size() )
        {
            if( scores[ a ] != scores[ b ] )
            {
                if( scores[ a ] > scores[ b ] )
                {
                    if( scores[ a ] > 0.0f && scores[ b ] > 0.0f ) return true;
                    else if( scores[ a ] > 0.0f && scores[ b ] == 0.0f ) return true;
                    else if( scores[ a ] == 0.0f || scores[ b ] == 0.0f ) return true;
                    else return true;
                }
                else
                {
                    if( scores[ b ] > 0.0f && scores[ a ] > 0.0f ) return false;
                    else if( scores[ b ] > 0.0f && scores[ a ] == 0.0f ) return false;
                    else if( scores[ b ] == 0.0f || scores[ a ] == 0.0f ) return false;
                    else return false;
                }
            }
            else
            {
                if( a != b )
                {
                    if( a < b )
                    {
                        if( scores[ a ] >= 0.0f || scores[ b ] >= 0.0f ) return true;
                        else return true;
                    }
                    else
                    {
                        if( scores[ b ] >= 0.0f || scores[ a ] >= 0.0f ) return false;
                        else return false;
                    }
                }
                else return false;
            }
        }
        else if( a < b || scores[ a ] >= 0.0f ) return true;
        else return false;
    }
    else if( b < scores.size() && a < b ) return true;
    else return a < b;
}"""
src = mustReplace( src, OLD_LESS, NEW_LESS, "lessByScoreDescId deep-nesting" )
open( payload_less_path, "w" ).write( OLD_LESS + "\n" )   # the edit-verb demo restores the flat original

OLD_DESC = """inline std::uint32_t nonNegativeFloatDescKey( float value ) noexcept
{
    std::uint32_t bits = std::bit_cast<std::uint32_t>( value );
    if( ( bits & 0x7fffffffu ) == 0u )
    {
        bits = 0u;   // bitwise normalization survives the global no-signed-zeros fast-math contract
    }
    return ~bits;
}"""
NEW_DESC = """inline std::uint32_t nonNegativeFloatDescKey( float value, bool flushDenormals ) noexcept
{
    std::uint32_t bits = std::bit_cast<std::uint32_t>( value );
    if( ( bits & 0x7fffffffu ) == 0u )
        bits = 0u;   // bitwise normalization survives the global no-signed-zeros fast-math contract
    if( flushDenormals && ( bits & 0x7f800000u ) == 0u )
        bits = 0u;
    return ~bits;
}

inline std::uint32_t nonNegativeFloatAscKeyCopy( float value, bool flushDenormals ) noexcept
{
    std::uint32_t bits = std::bit_cast<std::uint32_t>( value );
    if( ( bits & 0x7fffffffu ) == 0u )
        bits = 0u;   // bitwise normalization survives the global no-signed-zeros fast-math contract
    if( flushDenormals && ( bits & 0x7f800000u ) == 0u )
        bits = 0u;
    return ~bits;
}

inline void sortScoredIdsWithOptions( std::vector<std::uint32_t>& order, const std::vector<float>& scores, std::vector<std::uint32_t>& scratch,
                                      bool descending, bool stableTies, bool flushDenormals, std::uint32_t idFloor, std::uint32_t idCeiling )
{
    ( void ) descending; ( void ) stableTies; ( void ) flushDenormals; ( void ) idFloor; ( void ) idCeiling;
    radixSortByScoreDescId( order, scores, scratch );
}"""
src = mustReplace( src, OLD_DESC, NEW_DESC, "nonNegativeFloatDescKey arity + duplicate helper + 8-param fn" )
open( sortutil_path, "w" ).write( src )

# --- run ---------------------------------------------------------------
results = []
for i, c in enumerate(C):
    stdin_data = open(c["stdin"], "rb").read() if "stdin" in c else None
    wd = c.get("cwd", REPO)
    t0 = time.time()
    try:
        p = subprocess.run(c["cmd"], shell=True, cwd=wd, capture_output=True,
                           input=stdin_data, timeout=c.get("timeout", 300))
        out, err, rc = p.stdout, p.stderr, p.returncode
    except subprocess.TimeoutExpired as e:
        out = e.stdout or b""; err = (e.stderr or b"") + b"\n[TIMED OUT]"; rc = "timeout"
    dt = time.time() - t0
    post_out = ""
    if "post" in c:
        pp = subprocess.run(c["post"], shell=True, cwd=wd, capture_output=True)
        post_out = pp.stdout.decode("utf-8", "replace")
    pre_out = ""
    if "pre" in c:
        pp = subprocess.run(c["pre"], shell=True, cwd=wd, capture_output=True)
        pre_out = pp.stdout.decode("utf-8", "replace")
    results.append(dict(c=c, out=out, err=err, rc=rc, dt=dt, post=post_out, pre=pre_out))
    print(f"[{i+1}/{len(C)}] rc={rc} {dt:.2f}s  {c['cmd'][:100]}", file=sys.stderr)

# --- the stray-content agreement check ---------------------------------
# A block's heading IS its command (both are c["cmd"]), so the half left to prove is the output's: the root's
# filter= and every ref row must name the substring that heading shows. A capture once published a
# `--stray-content=<one branch>` heading over filter="lane" rows — two same-date captures merged as text, which
# no generator can see afterwards. What the generator can do is never write a block that disagrees with
# itself, whatever refs the recording checkout holds: checked on the raw output, before anything is written.
_strayArg = re.compile(r"--stray-content=(\S+)")
_strayBad = []
for r in results:
    m = _strayArg.search(r["c"]["cmd"])
    if not m:
        continue
    want = shlex.split(m.group(1))[0]
    text = r["out"].decode("utf-8", "replace")
    root = re.search(r'<(?:stray-content|landing-plan|abi)\b[^>]*?\sfilter="([^"]*)"', text)
    rows = [html.unescape(n) for n in re.findall(r'<(?:ref|undetermined|excluded) name="([^"]*)"', text)]
    if (root and html.unescape(root.group(1)) != want) or any(want not in n for n in rows):
        _strayBad.append(f"{r['c']['cmd']} -> filter={root.group(1) if root else '(none)'} rows={rows[:3]}")
if _strayBad:
    sys.exit("showcase_capture: refusing to write — a --stray-content block's output does not select what its heading names:\n  "
             + "\n  ".join(_strayBad))

ver = subprocess.run(f"{BIN} --version", shell=True, cwd=REPO, capture_output=True).stdout.decode().strip()
# §B11.5: the --help line count is DERIVED at generation time — the hardcoded "543 lines" went stale
# (live was 669) and a meta-claim about the binary must come from the binary.
help_line_count = len(subprocess.run(f"{BIN} --help", shell=True, cwd=REPO, capture_output=True).stdout.decode().splitlines())
sha = subprocess.run("git rev-parse --short HEAD", shell=True, cwd=REPO, capture_output=True).stdout.decode().strip()
# Same reading the captions branch on (REPO_DIRTY, taken at the top of the run) — one source of truth for
# the tree condition, so the header and the per-command captions cannot disagree about it.
dirty_note = ("CLEAN — `git status --porcelain` is empty" if not REPO_DIRTY else
              f"DIRTY — `git status --porcelain` reports {len(REPO_DIRTY_LINES.splitlines())} entr(ies)")
sandbox_diffstat = subprocess.run("git diff --stat", shell=True, cwd=DIRTY, capture_output=True).stdout.decode().strip()

doc = []
FENCE = "`````"  # 5 backticks: some outputs (--recall, --report) contain 3-backtick fences of their own
date = time.strftime("%Y-%m-%d")
doc.append("# ripwire — every verb, run for real\n")
doc.append(f"- **Date:** {date} (regenerated capture; supersedes any older `docs/captures/COMMANDS_showcase_*.md`)")
doc.append(f"- **Lives in `docs/captures/`** — a directory the crawl/retrieval lenses SKIP (`kCrawlSkipDirs`, src/ingest.h): a generated doc that quotes every verb's output out-scores the source for any query about the tool and was measured at 77% of `--recall` on this repo when it sat at the root. `test/argvdiffcheck.sh` harvests its `## `-heading command lines as differential vectors — keep that format.")
doc.append(f"- **Version:** `{ver}`")
doc.append(f"- **Repo:** the ripwire repo @ `{sha}` — **{dirty_note}**. The diff-aware verbs (`--situ`/`--test-gate`/`--quality-delta`/`--pr-context`/`--map-diff`/`--edit-check`) answer a question about the WORKING TREE, so that condition is part of their answer and every one of their captions below states which tree it recorded against. " + onTree("A clean tree is the honest default for a showcase, so they appear TWICE: once here on the clean tree (their empty/exit-0 shape) and once in the final section against a throwaway `git clone --local` sandbox carrying one deliberate regression, so their real gating shapes are visible without writing a byte into the read-only repo.", "This run recorded against a dirty tree, so their output here reflects uncommitted working-copy edits rather than the empty/exit-0 shape a clean checkout gives. They appear a SECOND time in the final section against a throwaway `git clone --local` sandbox carrying one KNOWN, deliberate regression — that is the reproducible gating demonstration; this one is whatever the tree happened to hold."))
doc.append(f"- **Corpus:** the ripwire repo itself (dogfood), via `./build/ripwire`")
doc.append(f"- **Sandbox diff** (the last section only): `{sandbox_diffstat}` — one preexisting function made deeply nested, one function's arity changed 1 -> 2, one copy-paste duplicate helper, one new 8-parameter public function.")
doc.append("")
doc.append("**How to read the blocks:** ripwire's real XML output is minified — often ONE long line. For scanability, long minified lines are displayed re-wrapped with a line break at every tag seam (`><`). Header COMMENT lines (the legends) always appear in full — they are exempt from the per-line cut; any OTHER display line over 300 bytes is cut with a `… [line truncated: N more bytes]` marker, which can hit a long root element or row. `--plan-lanes` emits JSON and is re-wrapped at object seams the same way. Long outputs are cut to their first ~30 display lines with a `… [N more display lines; full output is M bytes]` marker giving the true size; an answer that ENDS in its legend (the answer-first `--for` document) keeps those trailing comment lines after the marker, and N counts only the lines between. One block (`--in=DIR`) keeps a trailing ELEMENT the same way — its caption's whole subject, the scoped `<recent scope=>` page, is the last thing the tool prints — so there the elided lines are the MIDDLE of the preceding global block and the marker counts exactly those; its caption says so when it happens. Exit codes are recorded when non-zero; wall time when >1s.")
doc.append("")
doc.append(f"**Not run (and why):** `ripwire <git-url>` (network clone), `--legend-have` (a per-CALLER handshake — the caller names the legend dictionary version it already holds — so a one-shot capture has nothing to hold and nothing to show; gated by `test/legendhavecheck.sh`), `--listen` / `--mcp-token` / `--allow-remote-edits` (the HTTP-server posture; `--mcp` itself IS captured in its own section as a one-shot stdio JSON-RPC exchange, and `wrap claude` shows the wiring), `--arch --baseline[-update]` (state writer against the read-only repo — `--note-add` / `--quality-baseline` / `--quality-ack` / the three edit verbs / `--edit-plan` ARE shown, inside the throwaway sandbox clone; `--index-out` / `--pin-census` write to scratch), `--eval-mined` (needs a `minedpair.jsonl` artifact from `bench/mine_traces.py`; none present in the tree), `--refetch` (git-url only), `--lsp` / `--lsp-langmap` (the editor transport and its language-map config — their one-shot dialogues, including every map and hint arm, are gated by `test/lspcheck.sh`, not by showcase blocks), `--max-memory` (the memory guard is silent on this repo by construction; its stops are gated by `test/memguardcheck.sh`), `--qsubject` (the report-only `subject=` switch on `--for`, on by default; its ON/OFF, kill-switch and refusal arms are gated by `test/questionsubjectcheck.sh`, not by showcase blocks), `--skeleton` (the whole-repo orient page of `--for`, on by default; its ON/OFF, kill-switch, ceiling and refusal arms are gated by `test/orientskeletoncheck.sh`, not by showcase blocks), `--quality-off` (the super-linear kind's kill switch, `--quality-off=super-linear[:<lang>]` or `RIPWIRE_QUALITY_OFF`; its OFF arms are gated by `test/loopcheck.sh`, not by showcase blocks), `--force` (wrap-only modifier), `--deadline-ms` (a timing modifier on `--help-task`: a warm index prints exactly the `--help-task` blocks shown only when it finishes within the deadline (a warm run past it abstains as well), and the cold abstention depends on wall-clock timing; gated by `test/helptaskdeadlinecheck.sh`), `--scan-skills` bare form (would sweep `~/.claude/skills`; the explicit-DIR form is shown instead), `--help` ({help_line_count} lines — read it from the binary).")
doc.append("")

cur_section = None
for r in results:
    c = r["c"]
    if c["section"] != cur_section:
        cur_section = c["section"]
        doc.append(f"\n---\n\n# {cur_section}\n")
        if cur_section == S8:
            doc.append(f"Everything below runs with `cwd` = the throwaway clone at `{DIRTY}` (`git clone --local` of this repo, then one deliberate regression in `src/infra/sortutil.h`). The read-only repo is never touched. The binary is the same `build/ripwire`, addressed absolutely.\n")
    doc.append(f"## `{c['cmd']}`\n")
    doc.append(f"*{c['what']}*\n")
    meta = []
    if r["rc"] != 0:
        meta.append(f"**exit code: {r['rc']}**")
    if r["dt"] > 1.0:
        meta.append(f"**wall time: {r['dt']:.2f}s**")
    if meta:
        doc.append(" — ".join(meta) + "\n")
    if r["pre"]:
        doc.append("Input file:\n")
        doc.append(FENCE)
        doc.append(r["pre"].rstrip())
        doc.append(FENCE + "\n")
    doc.append(FENCE)
    doc.append(publish_block(r["out"], c.get("keep_from")))
    doc.append(FENCE + "\n")
    if r["err"].strip():
        doc.append("stderr:\n")
        doc.append(FENCE)
        doc.append(publish_block(r["err"], c.get("keep_from")))
        doc.append(FENCE + "\n")
    if r["post"]:
        doc.append(c.get("post_label", "Artifact written:") + "\n")
        doc.append(FENCE)
        doc.append(r["post"].rstrip())
        doc.append(FENCE + "\n")

# The capture lands directly where it lives: docs/captures/ (see the header note — the lenses skip it,
# argvdiffcheck harvests it). The run summary is a scratch artifact, not part of the capture.
outpath = os.path.join(REPO, "docs", "captures", f"COMMANDS_showcase_{date}.md")
os.makedirs(os.path.dirname(outpath), exist_ok=True)
# Root-neutralise the published text: the checkout's absolute path is machine detail, not a claim
# (same rationale as the --pack-signatures methodology), and the public scrub gate bans home paths.
# Disclosed here rather than silent, in the order applied:
#   1. every occurrence of this run's per-run temp dir becomes "<scratch>" (first: it is the longer,
#      more specific path) — same mechanism as 2, same
#      reason: `/var/folders/…/ripwire_showcase_o6h2ey7l/aux/batch2.txt` is one mktemp draw on one
#      machine, so publishing it dates the document to a directory nobody can reproduce
#   2. every occurrence of the repo root becomes "." — both via exportscrub.scrub_root, which replaces only
#      a WHOLE path (a checkout at /w once turned src/wrap into src.rap; showcasecapturecheck arm (S))
#   3. the shared public-export scrub (exportscrub.scrub): home paths, other temp paths, internal
#      branch/document names, OWNERSHIP-row identity attributes and git author addresses. The last two
#      matter most here — --owners and --pr-context read real git history, so a capture of a real run
#      leaks real commit identities unless this runs. It is CONTEXT-GATED (see the long note in
#      docs/docs_commands_build.py): `top=` on --hotspots is a SYMBOL NAME and survives untouched, as
#      do ripwire's own `symbol@file.ext` community labels, which have the address shape but are not
#      addresses. One implementation, shared with docs/COMMANDS.md, so a widened scrub reaches both.
published = exportscrub.scrub_root(exportscrub.scrub_root("\n".join(doc), SCRATCH, "<scratch>"), REPO, ".")
published = exportscrub.scrub(published, "ripwire")

# Refuse rather than write what test/docscommandscheck.sh arm (E) would reject. Note which class is
# checked but NOT substituted: an audit COORDINATE has no honest rewrite in a transcript (the
# generator DROPS such lines from COMMANDS.md samples, which a recorded run cannot do), so a coordinate
# reaching the output is a human decision about the source it came from, not something to paper over.
# The same goes for a rebrand rename row that survived publish_block: withholding takes out only a row
# that is its line's whole content, so one sharing a line with other output stops the write here.
HOME_RE = re.compile(r"/[Uu]sers/")
CLASSES = (("the project's own rebrand rename row", exportscrub.rebrand_rename_row),
           ("absolute home path", HOME_RE.search),
           ("temp/scratch path", exportscrub.TMP_PATH.search),
           ("internal coordinate shape", exportscrub.COORD.search),
           ("internal document name", exportscrub.INTERNAL_DOC.search),
           ("email address", exportscrub.find_address))
def leak_shown(line):
    """A line carrying a rebrand row is named by that row's public side, never printed: the refusal would
    otherwise publish the old spelling in the very log that reports it."""
    row = exportscrub.rebrand_rename_row(line)
    return exportscrub.rebrand_row_public_side(row) if row is not None else line.strip()[:100]
leaks = [f"{i}: {label}: {leak_shown(line)}"
         for i, line in enumerate(published.split("\n"), 1)
         for label, hit in CLASSES if hit(line)]
if leaks:
    sys.exit("showcase_capture: refusing to write — %d scrub violation(s) survived:\n  %s"
             % (len(leaks), "\n  ".join(leaks[:20])))
open(outpath, "w").write(published)
summ = [{"cmd": r["c"]["cmd"], "cwd": r["c"].get("cwd", REPO), "rc": r["rc"], "dt": round(r["dt"],2),
         "out_bytes": len(r["out"]), "err_bytes": len(r["err"])} for r in results]
open(os.path.join(SCRATCH, "run_summary_new.json"), "w").write(json.dumps(summ, indent=1))
print("DONE", len(results), "commands ->", outpath, file=sys.stderr)
