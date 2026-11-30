#!/usr/bin/env python3
# loop_ledger.py — what a ripwire call costs across a WHOLE EDIT LOOP, from the agent's own transcript.
#
# THE GAP. Every number ripwire prints is per call: est_tokens on the answer it just wrote. The claim the
# tool makes is per LOOP — "the agent needs no further native read after the call" (METHODOLOGY §9
# principle 1). Those are different quantities, and only the second one can go negative: an answer that
# costs 1,400 tokens and saves three 2,000-token file reads is a win; the same answer followed by the
# three reads anyway is a 1,400-token loss. Nothing in the tree measured the second quantity in TOKENS.
# `bench/substitution_report.py` counts the CALLS (the meter's terminality section, §5) and is the
# ancestor of this file; it deliberately prints no byte or token figure, so a verb could hold its
# terminality rate steady while its answers doubled in size and the report would not move.
#
# WHAT THIS READS, AND THE PRIVACY RULE. Claude Code writes one JSONL per session under
# ~/.claude/projects/<mangled-cwd>/. This script reads ONE project's directory, named on the command
# line, and prints AGGREGATES: per-session token counts and ratios, and distribution summaries over
# sessions. It never prints a prompt, a file path from a transcript, a tool argument, or a session id
# unless --sessions is passed (a local-only debugging aid). Nothing it prints is intended to be pasted
# anywhere that the transcripts themselves would not be.
#
# WHAT IT COUNTS.
#   * TOOL-RESULT tokens, split ripwire / native / other. This is context an answer PUT INTO the window.
#     ripwire  = mcp__ripwire__* tools, plus Bash commands that invoke the binary (`ripwire`,
#                `build/ripwire`, `./build/ripwire`, `asan/ripwire`).
#     native   = Read / Grep / Glob / NotebookRead, plus Bash commands whose head is a retrieval command
#                (grep, rg, cat, head, sed -n, find, ls, awk-over-a-file). These are the calls ripwire is
#                a substitute FOR — the same family split bench/substitution_report.py uses.
#     other    = everything else (edits, builds, git, gates, agent plumbing). Counted, never in a ratio.
#   * NON-TERMINAL ripwire calls: a ripwire call with at least one native call in the NEXT 3 tool calls.
#     Three is the substitution meter's own definition of a post-call sweep, kept identical on purpose so
#     the two instruments are comparable; the meter's own window is 5 and is reported beside it.
#   * PROVIDER-REPORTED session usage from `message.usage` (input / output / cache_creation /
#     cache_read). This is the codeburn-style measurement: what the API actually billed, not an estimate.
#     It is reported beside the tool-result totals so the tool-result share of a session is visible.
#
# TOKENIZER. tiktoken if importable (o200k_base), else bytes / 2.5 with `tokenizer=estimated` stamped on
# the output — never silently. The provider `usage` numbers need no tokenizer and are exact.
#
# Usage:
#   python3 bench/tokenaudit/loop_ledger.py ~/.claude/projects/<dir> [--json OUT] [--sessions]

import argparse
import collections
import hashlib
import glob
import json
import os
import posixpath
import re
import statistics
import sys

NATIVE_TOOLS = frozenset(("Read", "Grep", "Glob", "NotebookRead"))
SWEEP_LOOKAHEAD = 3   # the substitution meter's post-call sweep definition

# ── THE BASH CLASSIFIER IS THE METER'S, DELIBERATELY ──────────────────────────────────────────────
# The first version of this file matched a retrieval command only at the START of the line, and on
# this operator's log that under-counted native retrieval by ~3x: almost every Bash line here begins
# with plumbing (`cd X && grep …`, `echo "=== x ==="; sed -n …`), which is the exact gap
# hooks/ripwire-nudge.sh recorded and fixed in its 2026-08-12 classifier-gap round. The rules below
# are that function's, ported: walk the SEQUENCED segments (`;`, `&&`, `||`) and stop at the first
# the head table decides; do NOT walk pipeline stages (a `| grep` filters the FIRST command's output
# and is not a second observation); `grep -c`/`-q` is a poll, not a search; `cat > f` is a write;
# `sed -n` is a whole-file read; `ls -R` is a walk. The parity is the point — the two instruments
# measure the same population differently ONLY where they are meant to, so a disagreement between
# this file and bench/substitution_report.py is a finding rather than a definition mismatch.
RIPWIRE_WORD = re.compile(r"(^|[\s;&|(`\"'])(\./)?(build/|asan/)?ripwire(?![\w/])")
SEQ_SPLIT = re.compile(r"(?:;|&&|\|\||\n)")
GREP_POLL = re.compile(r"(^|\s)(-[A-Za-z]*[cq][A-Za-z]*|--count|--quiet)(\s|$)")
SED_QUIET = re.compile(r"(^|\s)-[A-Za-z]*n(\s|$)")
LS_WALK = re.compile(r"(^|\s)-[A-Za-z]*R[A-Za-z]*(\s|$)|--recursive(\s|$)")
AWK_PATTERN = re.compile(r"['\"]/")


def classify_segment(seg):
    words = seg.strip().split()
    if not words:
        return None
    lead = words[0]
    if lead == "sudo" and len(words) > 1:
        words = words[1:]
        lead = words[0]
    sub = words[1] if len(words) > 1 else ""
    base = lead.rsplit("/", 1)[-1]
    if base == "ripwire":
        return "ripwire"
    if base in ("grep", "egrep", "fgrep", "zgrep", "rg", "ag", "ack", "ack-grep", "ugrep"):
        return "other" if GREP_POLL.search(seg) else "native"
    if base in ("ps", "pgrep"):
        return "other"
    if base in ("find", "fd", "fdfind"):
        return "native"
    if base in ("cat", "head", "tail", "less", "more", "bat", "nl", "tac"):
        return "other" if sub.startswith(">") else "native"
    if base == "ls":
        return "native" if LS_WALK.search(seg) else None
    if base in ("awk", "gawk", "mawk"):
        return "native" if AWK_PATTERN.search(seg) else None
    if base == "sed":
        return "native" if SED_QUIET.search(seg) else None
    if base == "git":
        return "other"
    return None


def classify(name, inp):
    if isinstance(name, str) and name.startswith("mcp__ripwire__"):
        return "ripwire"
    if name in NATIVE_TOOLS:
        return "native"
    if name == "Bash":
        cmd = inp.get("command") or "" if isinstance(inp, dict) else ""
        # ripwire anywhere on the line wins before the walk, exactly as the meter's head table puts
        # `ripwire` first: `ripwire . --for=x | head -40` is one ripwire call, not a `head`.
        if RIPWIRE_WORD.search(cmd):
            return "ripwire"
        for seg in SEQ_SPLIT.split(cmd):
            verdict = classify_segment(seg)
            if verdict is not None:
                return verdict
    return "other"


def result_text(entry):
    """The bytes a tool result actually put into the context window, as text."""
    out = []
    tur = entry.get("toolUseResult")
    if isinstance(tur, str):
        out.append(tur)
    elif tur is not None:
        out.append(json.dumps(tur, ensure_ascii=False))
    else:
        msg = entry.get("message") or {}
        content = msg.get("content")
        if isinstance(content, list):
            for b in content:
                if isinstance(b, dict) and b.get("type") == "tool_result":
                    c = b.get("content")
                    out.append(c if isinstance(c, str) else json.dumps(c, ensure_ascii=False))
    return "".join(out)


# ══ DELIVERED-VS-USED ════════════════════════════════════════════════════════════════════════════════
# Research finding 5 of the 2026-11-29 agent-papers scan, from arXiv:2611.01718 "Delivered, Not Used:
# Evaluating Agent Memory at Its Point of Use" (Xu/Li/Xu, CUHK). Its design note is a LOCAL working
# document, not committed -- this repo keeps plan and design docs untracked at the root -- so the
# reasoning that decides the behaviour lives here, in this header and beside each rule it governs.
# Gate: test/deliverymetercheck.sh, written BEFORE this code.
#
# THE UNIT CHANGES. Above, the unit is a tool CALL and the verdict is an absence: was a native
# retrieval call seen in the next SWEEP_LOOKAHEAD calls. That is a substitution proxy and it cannot tell
# a used answer from an ignored one — the paper's result is that resolve rates stayed within 0.4pp of a
# no-memory baseline across 8,000 episodes while 51-80% of the RELEVANT delivered entries went unused.
# Here the unit is a DELIVERED ROW: ripwire printed `path:L-E name`, and the question is whether the
# agent then cited that row.
#
# WHAT IS KEPT FROM THE PAPER AND WHAT IS NOT. The credit window is NOT a new invention: it is
# SWEEP_LOOKAHEAD, reused unchanged, so these columns and the non-terminality rate above are read off
# one window and stay comparable. The injection span survives as a per-session dedupe on
# (path, L, E) — a row delivered twice is one delivered unit, or re-delivering an ignored row would
# LOWER the uncited fraction. The paper's prior-context mechanism is dropped: it needs the consuming
# prompt and a token-level diff, and at one-shot retrieval grain the novelty question collapses to
# "had the agent already been handed this row", which the span dedupe answers for free as
# `redelivered_rows`. The paper's agentic LLM judge is dropped entirely, which is why there is no
# relevance column here: see the design, §5.
#
# HASHES, NOT SOURCE TEXT (owner ruling, 2026-11-30). The strongest citation signal is an Edit whose
# old_string came from a body ripwire delivered. Both sides are reduced to line hashes before they are
# compared, and no delivered source text is ever stored or printed. A reformatted or re-indented line
# stops matching, which makes a used row read as uncited — a floor in the safe direction, disclosed.
#
# WHY A WHOLE-FILE READ IS ITS OWN COLUMN. A bare Read with no offset/limit overlaps every range in the
# file, so counting it as a citation would make "cited" satisfied by almost everything. This repo has
# already paid for that mistake once: a metric read 92.1% until someone noticed its +/-30-line windows
# covered 98% of the body, and then it read 31.7%. Such a row is reported as `wholefile_rows` and folded
# into NEITHER used nor uncited — the same posture bench/substitution_report.py §5b takes with
# `unattrib`: cannot be told apart, so excluded, never guessed either way.

CREDIT_WINDOW = SWEEP_LOOKAHEAD      # reused, deliberately. Do not mint a second window.
BASH_DISPLAY_LIMIT = 30000           # hooks/ripwire-legend-seen.sh's own ceiling for "received whole"
EDIT_TOOLS = frozenset(("Edit", "Write", "MultiEdit", "NotebookEdit"))
READ_TOOLS = frozenset(("Read", "NotebookRead"))
# `path:L-E` as every row-bearing verb prints it (--for sigs lines, <act read=> lists, next= hints).
ROW_PATHRANGE = re.compile(r"([A-Za-z0-9_./+-]+\.[A-Za-z0-9_+-]+):(\d+)-(\d+)")
ACT_READ = re.compile(r'<act\b[^>]*\bread="([^"]*)"')
# an xml row carrying its own line span AND path, e.g. a fold <b t="fn" l="282" p="hooks/x.sh" n="f">
XML_L_P = re.compile(r'\bl="(\d+)"(?:[^>]*?\be="(\d+)")?[^>]*?\bp="([^"]+)"')
# --grep splits the two across elements: the path sits on the enclosing <f p="...">, the line on each
# child <hit l="N"> (and on a folded <at l="N" in="...">). No single tag carries both, so a pattern
# that needs l= and p= together sees NO rows in a grep answer at all. These two carry the enclosing
# path forward instead.
F_ELEM = re.compile(r'<f\b[^>]*\bp="([^"]+)"')
HIT_ELEM = re.compile(r'<(?:hit|at)\b[^>]*\bl="(\d+)"(?:[^>]*?\be="(\d+)")?')


def _is_ripwire_call(name, inp):
    """A ripwire answer's own call: an MCP verb, or a Bash command that invokes the binary. Same family
    split classify() uses above; kept as its own predicate because the delivery pass needs the raw
    tool name and input, which the (family, id) call list has already discarded."""
    if isinstance(name, str) and name.startswith("mcp__ripwire__"):
        return True
    if name != "Bash" or not isinstance(inp, dict):
        return False
    return bool(RIPWIRE_WORD.search(inp.get("command") or ""))


def _path_key(path):
    """A path reduced to its comparable COMPONENT form: forward slashes, `.`/`..` resolved, no leading
    or trailing separator.

    `posixpath.normpath` does the collapsing, which also handles `a/./b` and `a/../b` that a
    prefix-stripping loop does not. `bench/substitution_report.py` has its own `norm_path`, but for a
    different question -- comparability by SUBSTRING, where this needs comparability by component --
    and the two bench scripts are deliberately standalone, so neither imports the other."""
    if not path:
        return ""
    return posixpath.normpath(path.replace("\\", "/")).strip("/")


def _same_file(a, b):
    """True when two spellings can name ONE file: one's components are a suffix of the other's.

    A Read reports an absolute `file_path` while a row carries a repo-relative path, so the two must
    be reconcilable -- but `os.path.basename` reconciles far too much. `src/a/config.h` and
    `src/b/config.h` share a basename and are different files; crediting a Read of one to a row of the
    other would be a silent false citation, and collapsing them in the inventory would silently drop a
    delivered row. Comparing the shared tail of the components keeps absolute-vs-relative working and
    keeps distinct directories distinct."""
    x, y = _path_key(a).split("/"), _path_key(b).split("/")
    n = min(len(x), len(y))
    return n > 0 and x[-n:] == y[-n:]


def _element_bytes(answer, start):
    """Bytes of the XML element beginning at `start`: its opening tag plus any CDATA payload.

    A fold body is `<b ...><![CDATA[ ...the body... ]]></b>`. The attributes alone are a few dozen
    bytes while the body the agent actually received can be thousands, so pricing a row by its matched
    attribute text understates uncited bytes by orders of magnitude -- on exactly the rows that carry
    the most content."""
    close = answer.find(">", start)
    if close < 0:
        return len(answer[start:].encode("utf-8", "replace"))
    end = close + 1
    cdata = answer.find("<![CDATA[", end)
    nxt = answer.find("<", end)
    if cdata >= 0 and (nxt < 0 or cdata <= nxt):
        fin = answer.find("]]>", cdata)
        if fin >= 0:
            end = fin + 3
    return len(answer[start:end].encode("utf-8", "replace"))


def _norm(line):
    """A line reduced to what a reformat should not change: collapsed whitespace, stripped."""
    return " ".join(line.split())


def _hash(line):
    """8-byte digest of a normalized line. Never reversible, never a store of source text."""
    return hashlib.blake2b(_norm(line).encode("utf-8", "replace"), digest_size=8).hexdigest()


def receipt_info(entry):
    """(stdout_text, recv_state) for a tool result.

    recv_state gates everything: a row the agent never actually held must not be counted against the
    answer. `truncated` is the Bash display limit, which is the same test
    hooks/ripwire-legend-seen.sh applies before it believes an answer was received whole."""
    tur = entry.get("toolUseResult")
    text, interrupted, is_image = "", False, False
    if isinstance(tur, dict):
        text = tur.get("stdout") if isinstance(tur.get("stdout"), str) else ""
        interrupted = bool(tur.get("interrupted"))
        is_image = bool(tur.get("isImage"))
    elif isinstance(tur, str):
        text = tur
    if not text:
        text = result_text(entry)
    if interrupted:
        return text, "interrupted"
    if is_image:
        return text, "unseen"
    if not text:
        return text, "unseen"
    if len(text.encode("utf-8", "replace")) > BASH_DISPLAY_LIMIT:
        return text, "truncated"
    return text, "whole"


def delivered_inventory(answer, session_seen=None):
    """The rows an answer delivered, first-seen order.

    Returns (rows, repeats). A row is {key, path, lo, hi, name, bytes, lines, first}. `key` is the
    FULL normalized path plus the span -- not the basename, which would collapse `src/a/config.h` and
    `src/b/config.h` into one row and silently drop a delivery.

    `session_seen` is the session's identity map, so the INJECTION SPAN spans the session rather than
    one answer: a row delivered by `--for` and again by `--expand` is ONE delivered unit, and
    `first=False` marks the repeat. Without this, re-delivering a row the agent ignored would LOWER
    the uncited fraction, which is the one thing the span dedupe exists to prevent. Each repeat still
    appears in the answer's own rows, so a citation in a LATER window can still credit it.

    `bytes` is the delivered weight: the whole CDATA row line, the element plus its CDATA payload, or
    the `path:L-E` token. `lines` holds HASHES of the signature/body text, never the text."""
    seen = session_seen if session_seen is not None else {}
    rows, repeats = [], 0

    def add(path, lo, hi, name, nbytes, lines):
        nonlocal repeats
        key = (_path_key(path), lo, hi)
        if any(r["key"] == key for r in rows):
            repeats += 1                      # the same row twice inside ONE answer
            return
        first = key not in seen
        if not first:
            repeats += 1                      # already delivered earlier in this SESSION
        seen[key] = True
        rows.append({"key": key, "path": path, "lo": lo, "hi": hi, "name": name,
                     "bytes": nbytes, "lines": lines, "first": first})

    # 1. CDATA sig/body rows: one row per line, so the line is the row's delivered weight.
    act_spans = set()
    for m in ACT_READ.finditer(answer):
        for tok in m.group(1).split(","):
            act_spans.add(tok.strip())
    for line in answer.splitlines():
        hits = list(ROW_PATHRANGE.finditer(line))
        if not hits:
            continue
        # a line that is only an <act read=> list is handled in step 2, not as a row line
        if len(hits) > 1 and ACT_READ.search(line) and all(
                h.group(0) in act_spans for h in hits):
            continue
        for h in hits:
            tail = line[h.end():].strip()
            name = tail.split()[0] if tail else ""
            body = line.split("|", 1)[1] if "|" in line else ""
            add(h.group(1), int(h.group(2)), int(h.group(3)), name,
                len(line.encode("utf-8", "replace")),
                [_hash(body)] if body.strip() else [])
    # 2. <act read="path:L-E,..."> ranges — real deliveries, but only token-weight ones.
    for tok in sorted(act_spans):
        m = ROW_PATHRANGE.fullmatch(tok)
        if m:
            add(m.group(1), int(m.group(2)), int(m.group(3)), "",
                len(tok.encode("utf-8", "replace")), [])
    # 3. xml rows that carry their own span AND path (fold bodies). Priced by the element plus its
    #    CDATA payload, not by the matched attribute text -- see _element_bytes.
    for m in XML_L_P.finditer(answer):
        lo = int(m.group(1))
        hi = int(m.group(2)) if m.group(2) else lo
        add(m.group(3), lo, hi, "", _element_bytes(answer, m.start()), [])
    # 4. the --grep shape: path on the enclosing <f p="...">, line on each child <hit l="N"> or
    #    folded <at l="N">. Walked in document order so each hit is attributed to the file it is
    #    under. A hit names one line, so its span is that line unless the element carries e=.
    marks = [(m.start(), "f", m) for m in F_ELEM.finditer(answer)]
    marks += [(m.start(), "h", m) for m in HIT_ELEM.finditer(answer)]
    marks.sort(key=lambda t: t[0])
    cur = ""
    for _pos, kind, m in marks:
        if kind == "f":
            cur = m.group(1)
            continue
        if not cur:
            continue                          # a hit with no enclosing path: nothing to attribute it to
        lo = int(m.group(1))
        hi = int(m.group(2)) if m.group(2) else lo
        add(cur, lo, hi, "", _element_bytes(answer, m.start()), [])
    return rows, repeats


def _cite_read(rows, fp, inp, used, wholefile):
    """A Read: a RANGED one citing every row its span overlaps; a bare one deciding nothing.

    A Read with no offset/limit covers the whole file and so overlaps every row in it. Counting that
    as a citation would make `cited` satisfied by almost anything, so those rows go to `wholefile` and
    are folded into neither used nor uncited."""
    off, lim = inp.get("offset"), inp.get("limit")
    ranged = isinstance(off, int) or isinstance(lim, int)
    lo = off if isinstance(off, int) else 1
    hi = lo + (lim if isinstance(lim, int) else 2000) - 1
    for i, r in enumerate(rows):
        if not _same_file(r["path"], fp):
            continue
        if not ranged:
            wholefile.add(i)
        elif not (hi < r["lo"] or lo > r["hi"]):
            used.add(i)


def _cite_edit(rows, fp, inp, used, wholefile):
    """An Edit: cited when its `old_string` hashes match the row's delivered body hashes.

    Hashes on both sides, never source text (owner ruling 2026-11-30). An edit that names no text
    decides nothing and goes to `wholefile`."""
    old = inp.get("old_string")
    cand = {_hash(l) for l in old.splitlines() if l.strip()} if isinstance(old, str) else set()
    for i, r in enumerate(rows):
        if not _same_file(r["path"], fp):
            continue
        if cand and r["lines"] and cand & set(r["lines"]):
            used.add(i)                                # placement proven, by hash
        elif not cand:
            wholefile.add(i)


def _cite_ripwire(rows, cmd, used):
    """A later ripwire call that names a row's symbol cites that row."""
    for i, r in enumerate(rows):
        if r["name"] and re.search(r"(^|[=\s'\"])%s($|[\s'\"])" % re.escape(r["name"]), cmd):
            used.add(i)


def cite_rows(rows, following):
    """Mark each row cited / whole-file from the calls inside the credit window.

    `following` is [(tool_name, input_dict)] in order. Returns (used, wholefile): two sets of row
    indices. A row in `wholefile` is undecidable and belongs to neither used nor uncited. One helper
    per citation signal -- see _cite_read / _cite_edit / _cite_ripwire."""
    used, wholefile = set(), set()
    for name, inp in following:
        if not isinstance(inp, dict):
            continue
        fp = inp.get("file_path") or inp.get("notebook_path") or ""
        if name in READ_TOOLS and fp:
            _cite_read(rows, fp, inp, used, wholefile)
        elif name in EDIT_TOOLS and fp:
            _cite_edit(rows, fp, inp, used, wholefile)
        elif name == "Bash":
            cmd = inp.get("command") or ""
            if RIPWIRE_WORD.search(cmd):
                _cite_ripwire(rows, cmd, used)
    return used, wholefile - used


def window_touched(rows, following):
    """True when at least one call in the window NAMED a file some delivered row is in.

    Without this, `used_rows 0` is ambiguous between two very different readings: the agent saw the
    rows and ignored them, or nothing in the window ever went near those files, so the question was
    never put. A 100% uncited fraction over zero decidable answers is an absence of evidence, and
    saying so is the difference between a measurement and a number."""
    for name, inp in following:
        if not isinstance(inp, dict):
            continue
        fp = inp.get("file_path") or inp.get("notebook_path") or ""
        if fp and any(_same_file(r["path"], fp) for r in rows):
            return True
        if name == "Bash":
            cmd = inp.get("command") or ""
            if any(_path_key(r["path"]) in cmd or os.path.basename(r["path"]) in cmd for r in rows):
                return True
    return False


# -- COLUMN A, the known-item form ------------------------------------------------------------------
# The paper's unused-but-RELEVANT rate needs a per-row relevance label, produced by an agentic LLM
# judge. That judge is dropped (see the header), so there is NO relevance column here. The one real
# label in this tree is --eval-retrieval's known-item set: ONE gold symbol per query. So column A is
# narrow by construction -- "the gold row was delivered and never cited" -- and it is labelled
# `known-item` everywhere it is printed, so it can never be read as, or compared against, the paper's
# 51-80%. It is also the single case the OLD instrument scores as a WIN: the right row was delivered,
# the agent ignored it, nothing native followed, so window_verdict() returns TERMINAL.
QUERY_FLAG = re.compile(r"""--(?:for|pack-task)(?:=|\s+)('([^']*)'|"([^"]*)"|(\S+))""")


def answer_query(cmd):
    """The task text a ripwire command asked, or "" -- the join key against a known-item gold set."""
    m = QUERY_FLAG.search(cmd or "")
    if not m:
        return ""
    return (m.group(2) or m.group(3) or m.group(4) or "").strip()


def load_gold(path):
    """{query: (path, lo, hi)} from a JSONL known-item set: {"query":..., "gold":"path:L-E"}.

    `path` of None is "no gold set given" and yields an empty map, so the caller needs no branch and
    column A stays ABSENT rather than becoming a measurement over an empty set.

    A malformed line is skipped and counted, never fatal -- the same posture load() takes."""
    gold, bad = {}, 0
    if not path:
        return gold, bad
    with open(path, errors="replace") as f:
        for line in f:
            line = line.strip()
            if not line:
                continue
            try:
                e = json.loads(line)
            except Exception:
                bad += 1
                continue
            if not isinstance(e, dict):
                bad += 1              # `[]`, `null` or a bare string parses fine and has no .get
                continue
            q = str(e.get("query") or "").strip()
            g = str(e.get("gold") or "").strip()
            m = ROW_PATHRANGE.fullmatch(g)
            if q and m:
                gold[q] = (_path_key(m.group(1)), int(m.group(2)), int(m.group(3)))
            else:
                bad += 1
    return gold, bad


def gold_verdict(gold, query, rows, used, wholefile):
    """One known-item verdict for one answer: (seen, delivered, cited, uncited, undecidable).

    `undecidable` is a gold row covered only by a whole-file read. It is NOT counted as uncited, for
    the same reason wholefile_rows is folded neither way: a bare Read overlaps every range, so the
    question was never actually decided."""
    if not query or query not in gold:
        return (0, 0, 0, 0, 0)
    want = gold[query]
    idx = [i for i, r in enumerate(rows)
           if r["lo"] == want[1] and r["hi"] == want[2] and _same_file(r["path"], want[0])]
    if not idx:
        return (1, 0, 0, 0, 0)        # the gold row was never delivered -- a retrieval miss, not a
                                      # delivery that went unused. Different failure, different column.
    i = idx[0]
    if i in used:
        return (1, 1, 1, 0, 0)
    if i in wholefile:
        return (1, 1, 0, 0, 1)
    return (1, 1, 0, 1, 0)


def decile_saturation(fractions):
    """(max single-decile share, red flag). A definition that puts >90% of answers in one decile is
    near-tautological and must say so rather than be read as a finding — the 92.1%->31.7% lesson."""
    if not fractions:
        return None, 0
    buckets = collections.Counter(min(9, int(f * 10)) for f in fractions)
    share = max(buckets.values()) / len(fractions)
    return round(share, 4), int(share > 0.90)


def delivery_section(answers):
    """Aggregate the per-answer records into the two columns the old instrument cannot produce."""
    scored = [a for a in answers if a["recv"] == "whole"]
    delivered = sum(a["delivered"] for a in answers)
    used = sum(a["used"] for a in scored)
    wholefile = sum(a["wholefile"] for a in answers)
    denom = sum(a["denom_bytes"] for a in scored)
    uncited = sum(a["uncited_bytes"] for a in scored)
    recv = collections.Counter(a["recv"] for a in answers)
    fracs = [a["fraction"] for a in scored if a["fraction"] is not None]
    share, red = decile_saturation(fracs)
    out = {
        "unit": "delivered row",
        "credit_window_calls": CREDIT_WINDOW,
        "answers": len(answers),
        "answers_with_rows": sum(1 for a in answers if a["delivered"]),
        # answers whose window even NAMED a delivered file. used_rows over zero of these is an
        # absence of evidence, not a finding that the rows were ignored.
        "decidable_answers": sum(a["decidable"] for a in answers),
        "answers_scored": len(scored),
        "delivered_rows": delivered,
        "delivered_rows_floor": int(any(a["recv"] != "whole" and a["delivered"] for a in answers)),
        "used_rows": used,
        "uncited_bytes": uncited,
        "delivered_bytes": denom,
        "wholefile_rows": wholefile,
        "redelivered_rows": sum(a["repeats"] for a in answers),
        "recv": {k: recv.get(k, 0) for k in ("whole", "truncated", "interrupted", "unseen")},
        "saturation_decile_max_share": share,
        "saturation_red": red,
    }
    # THE PAIR IS THE HEADLINE, AND THE FRACTION IS NEVER ALONE. A bare fraction rewards an answer that
    # delivers one row; `delivered == 0` is n/a and can never win a comparison. Owner ruling: byte bars
    # are absolute or net survival-equivalent, never a bare percentage.
    out["uncited_fraction"] = round(uncited / denom, 4) if denom else None
    # ── COLUMN A, known-item. Present ONLY when a gold set was given: an absent label must never
    #    read as a measurement over an empty gold set.
    g = [a["gold"] for a in answers if "gold" in a]
    if any(x[0] for x in g):
        seen = sum(x[0] for x in g)
        deliv = sum(x[1] for x in g)
        out["gold_label"] = "known-item (one gold symbol per query); NOT the paper's relevance judge"
        out["gold_queries_seen"] = seen
        out["gold_delivered"] = deliv
        out["gold_delivered_cited"] = sum(x[2] for x in g)
        out["gold_delivered_uncited"] = sum(x[3] for x in g)
        out["gold_delivered_undecidable"] = sum(x[4] for x in g)
        # same zero-denominator rule as the fraction above: no gold row delivered, no rate.
        out["gold_uncited_rate"] = (round(out["gold_delivered_uncited"] / deliv, 4)
                                    if deliv else None)
    return out


def credit_window(raw, i, rip_set):
    """The calls that may cite the answer at `raw[i]`: those after it, stopping at the next ripwire
    call or after CREDIT_WINDOW admitted calls.

    Calls issued by the SAME assistant message are skipped. Every tool_use in one message goes out
    before any of that message's results come back, so such a call cannot have seen the receipt, and
    crediting it would be a citation of an answer the agent did not yet hold."""
    out = []
    for j in range(i + 1, len(raw)):
        if j in rip_set:
            break
        if raw[j][3] <= raw[i][3]:
            continue
        if len(out) >= CREDIT_WINDOW:
            break
        out.append((raw[j][0], raw[j][1]))
    return out


def answer_record(a, used_keys, gold):
    """One answer's columns, scored against the SESSION-wide used set."""
    rows = a["rows"]
    sess_used = {idx for idx, r in enumerate(rows) if r["key"] in used_keys}
    firsts = [idx for idx, r in enumerate(rows) if r["first"]]
    scored = [idx for idx in firsts if idx not in a["wholefile"]]
    denom = sum(rows[idx]["bytes"] for idx in scored)
    unc = sum(rows[idx]["bytes"] for idx in scored if idx not in sess_used)
    gseen, gdel, gcit, gunc, gund = gold_verdict(gold, a["query"], rows, sess_used, a["wholefile"])
    # An incomplete receipt means the agent may never have held the gold row, so it cannot be called
    # UNCITED. It becomes undecidable, which keeps the gold columns on the same whole-receipt
    # population the uncited fraction uses. Whole-receipt verdicts are unchanged.
    if a["recv"] != "whole" and gunc:
        gund += gunc
        gunc = 0
    return {
        "gold": (gseen, gdel, gcit, gunc, gund),
        "delivered": len(firsts),
        "used": len([idx for idx in scored if idx in sess_used]),
        "wholefile": len(a["wholefile"]),
        "repeats": a["repeats"],
        "recv": a["recv"],
        "decidable": int(bool(rows) and window_touched(rows, a["following"])),
        "denom_bytes": denom,
        "uncited_bytes": unc,
        "fraction": (unc / denom) if denom else None,
        "inventory": ["%s:%d-%d" % (r["path"], r["lo"], r["hi"]) for r in rows],
    }


def session_answers(raw, receipts, gold, wanted=True):
    """One record per ripwire answer in a session, with delivered-vs-used resolved.

    TWO passes, because the unit is session-wide. A row is DELIVERED once -- in the answer that first
    delivered it -- and is USED if ANY window in the session cited it, so a repeat delivery
    contributes citation evidence rather than a second delivered unit."""
    if not wanted:
        return []
    rip_at = [i for i, r in enumerate(raw) if _is_ripwire_call(r[0], r[1])]
    rip_set = set(rip_at)
    seen, pend = {}, []
    for i in rip_at:
        text, recv = receipts.get(raw[i][2], ("", "unseen"))
        rows, repeats = delivered_inventory(text, seen)
        following = credit_window(raw, i, rip_set)
        used, wholefile = cite_rows(rows, following) if rows else (set(), set())
        pend.append({"rows": rows, "repeats": repeats, "recv": recv, "following": following,
                     "wholefile": wholefile, "used_idx": used,
                     "query": answer_query(raw[i][1].get("command") or "")})
    used_keys = {a["rows"][k]["key"] for a in pend for k in a["used_idx"]}
    return [answer_record(a, used_keys, gold) for a in pend]


def print_delivery(dsec):
    """The human-readable delivered-vs-used block.

    Lifted out of main() because it is presentation, not accounting, and because main() is already the
    file's longest function -- `--quality-delta` gated on its complexity, verbosity and tangle when
    this lived inline. stdout stays aggregates-only here: no path, no session id, no tool argument.
    The row inventory goes to --json, never through this function."""
    frac = dsec["uncited_fraction"]
    sys.stdout.write(
        "delivered-vs-used (unit: %s; credit window %d calls)\n"
        "  answers                  %7d   (with rows %d, scored %d, decidable %d)\n"
        "  delivered rows           %7d%s\n"
        "  used rows                %7d\n"
        "  whole-file (excluded)    %7d\n"
        "  redelivered rows         %7d\n"
        "  uncited bytes            %7d   of %d delivered\n"
        "  uncited fraction         %7s%s\n"
        "  receipts                 whole=%d truncated=%d interrupted=%d unseen=%d\n"
        "  saturation               max decile share %s%s\n"
        "  old instrument           %7d non-terminal ripwire calls\n\n"
        % (dsec["unit"], dsec["credit_window_calls"],
           dsec["answers"], dsec["answers_with_rows"], dsec["answers_scored"],
           dsec["decidable_answers"],
           dsec["delivered_rows"],
           "   FLOOR: an incomplete receipt is in this set" if dsec["delivered_rows_floor"] else "",
           dsec["used_rows"], dsec["wholefile_rows"], dsec["redelivered_rows"],
           dsec["uncited_bytes"], dsec["delivered_bytes"],
           "n/a" if frac is None else "%.1f%%" % (100.0 * frac),
           "" if dsec["decidable_answers"] else
           "   NO DECIDABLE ANSWER: no window named a delivered file, so this is an absence of"
           " evidence, not a used-rate",
           dsec["recv"]["whole"], dsec["recv"]["truncated"],
           dsec["recv"]["interrupted"], dsec["recv"]["unseen"],
           dsec["saturation_decile_max_share"],
           "   RED: >90% of answers in one decile -- read this as near-tautological, not a finding"
           if dsec["saturation_red"] else "",
           dsec["old_nonterminal"]))
    if "gold_delivered" not in dsec:
        return
    grate = dsec["gold_uncited_rate"]
    sys.stdout.write(
        "column A -- known-item (one gold symbol per query; NOT the paper's relevance judge)\n"
        "  gold queries seen        %7d\n"
        "  gold row delivered       %7d\n"
        "    cited                  %7d\n"
        "    never cited            %7d   <- the case the OLD instrument scores as a WIN\n"
        "    undecidable            %7d   (covered only by a whole-file read)\n"
        "  uncited rate             %7s\n\n"
        % (dsec["gold_queries_seen"], dsec["gold_delivered"],
           dsec["gold_delivered_cited"], dsec["gold_delivered_uncited"],
           dsec["gold_delivered_undecidable"],
           "n/a" if grate is None else "%.1f%%" % (100.0 * grate)))


def attach_delivery(report, answers, malformed_lines, nonterminal, wanted=True):
    """Build and print the delivery section, and return (stdout_report, file_report).

    The two reports differ in one field on purpose: the row INVENTORY names files, so it goes to the
    --json artifact a gate or a local analysis reads and never to stdout, which stays aggregates-only
    like the rest of this script."""
    if not wanted:
        return report, report
    dsec = delivery_section(answers)
    dsec["malformed_lines"] = malformed_lines
    # the OLD verdict, carried beside the new columns so the two instruments are read together
    dsec["old_nonterminal"] = nonterminal
    print_delivery(dsec)
    out = dict(report)
    out["delivery"] = dsec
    fil = dict(out)
    fil["delivery"] = dict(dsec)
    inv = [r for a in answers for r in a["inventory"]]
    fil["delivery"]["inventory_sample"] = inv[:64]
    return out, fil


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("project_dir")
    ap.add_argument("--json", default=None)
    ap.add_argument("--sessions", action="store_true", help="print per-session rows (local debugging only)")
    ap.add_argument("--gold", default=None,
                    help="known-item gold set (JSONL: query + gold path:L-E) for the column-A readout")
    ap.add_argument("--delivery", action="store_true",
                    help="delivered-vs-used columns: which delivered rows the agent then cited")
    args = ap.parse_args()

    try:
        import tiktoken
        enc = tiktoken.get_encoding("o200k_base")
        def tok(s):
            return len(enc.encode(s, disallowed_special=()))
        tokenizer = "o200k_base"
    except Exception:
        def tok(s):
            return int(len(s.encode("utf-8", "replace")) / 2.5 + 0.5)
        tokenizer = "estimated(bytes/2.5)"

    files = sorted(glob.glob(os.path.join(os.path.expanduser(args.project_dir), "*.jsonl")))
    sessions = {}
    answers = []            # one record per ripwire answer, for the delivery section
    malformed_total = 0
    gold, gold_bad = load_gold(args.gold)

    for path in files:
        # calls: ordered [(family, tool_use_id)]; results: tool_use_id -> tokens
        calls = []
        raw = []            # (tool_name, tool_input, tool_use_id, assistant_message_index)
        msg_idx = 0         # which assistant message issued a call -- the credit window needs it
        receipts = {}       # tool_use_id -> (stdout_text, recv_state)
        results = {}
        usage = collections.Counter()
        sid = None
        malformed = 0
        with open(path, errors="replace") as f:
            for line in f:
                line = line.strip()
                if not line:
                    continue
                try:
                    e = json.loads(line)
                except Exception:
                    malformed += 1
                    continue
                sid = sid or e.get("sessionId")
                msg = e.get("message") or {}
                if e.get("type") == "assistant":
                    msg_idx += 1
                    u = msg.get("usage") or {}
                    for k in ("input_tokens", "output_tokens",
                              "cache_creation_input_tokens", "cache_read_input_tokens"):
                        v = u.get(k)
                        if isinstance(v, int):
                            usage[k] += v
                    content = msg.get("content")
                    if isinstance(content, list):
                        for b in content:
                            if isinstance(b, dict) and b.get("type") == "tool_use":
                                calls.append((classify(b.get("name"), b.get("input")), b.get("id")))
                                raw.append((b.get("name"), b.get("input") or {}, b.get("id"),
                                            msg_idx))
                elif e.get("type") == "user":
                    ids = []
                    content = msg.get("content")
                    if isinstance(content, list):
                        for b in content:
                            if isinstance(b, dict) and b.get("type") == "tool_result":
                                ids.append(b.get("tool_use_id"))
                    if ids:
                        info = receipt_info(e)
                        for i in ids:
                            receipts[i] = info
                    if ids:
                        t = tok(result_text(e))
                        # a result block carries one id in practice; split evenly if ever more
                        for i in ids:
                            results[i] = results.get(i, 0) + t // max(1, len(ids))
        if not calls:
            continue

        fam_tokens = collections.Counter()
        fam_calls = collections.Counter()
        for fam, cid in calls:
            fam_calls[fam] += 1
            fam_tokens[fam] += results.get(cid, 0)

        nonterminal = 0
        rip_total = 0
        for i, (fam, _) in enumerate(calls):
            if fam != "ripwire":
                continue
            rip_total += 1
            if any(calls[j][0] == "native" for j in range(i + 1, min(i + 1 + SWEEP_LOOKAHEAD, len(calls)))):
                nonterminal += 1

        # ── the delivery pass: one record per ripwire ANSWER (see DELIVERED-VS-USED above) ──────
        answers.extend(session_answers(raw, receipts, gold, args.delivery))

        malformed_total += malformed

        sessions[sid or os.path.basename(path)] = {
            "calls": dict(fam_calls),
            "result_tokens": dict(fam_tokens),
            "ripwire_calls": rip_total,
            "nonterminal_ripwire_calls": nonterminal,
            "provider_usage": dict(usage),
        }

    # ── aggregates only ───────────────────────────────────────────────────────────────────────────
    tot = collections.Counter()
    tot_calls = collections.Counter()
    usage_tot = collections.Counter()
    rip = nonterm = 0
    with_rip = []
    for sid, s in sessions.items():
        for k, v in s["result_tokens"].items():
            tot[k] += v
        for k, v in s["calls"].items():
            tot_calls[k] += v
        for k, v in s["provider_usage"].items():
            usage_tot[k] += v
        rip += s["ripwire_calls"]
        nonterm += s["nonterminal_ripwire_calls"]
        if s["ripwire_calls"]:
            with_rip.append(s)

    report = {
        "schema": "ripwire.loopledger/v1",
        "tokenizer": tokenizer,
        "sweep_lookahead": SWEEP_LOOKAHEAD,
        "sessions": len(sessions),
        "sessions_with_a_ripwire_call": len(with_rip),
        "tool_calls": dict(tot_calls),
        "tool_result_tokens": dict(tot),
        "ripwire_calls": rip,
        "nonterminal_ripwire_calls": nonterm,
        "provider_usage_tokens": dict(usage_tot),
    }
    if rip:
        report["nonterminality_rate"] = round(nonterm / rip, 4)
    n = tot["native"] + tot["ripwire"]
    if n:
        report["ripwire_share_of_retrieval_tokens"] = round(tot["ripwire"] / n, 4)
    if tot_calls["native"] + tot_calls["ripwire"]:
        report["ripwire_share_of_retrieval_calls"] = round(
            tot_calls["ripwire"] / (tot_calls["native"] + tot_calls["ripwire"]), 4)
    for fam in ("ripwire", "native"):
        per = [s["result_tokens"].get(fam, 0) / s["calls"][fam]
               for s in sessions.values() if s["calls"].get(fam)]
        if per:
            report["median_tokens_per_%s_call" % fam] = round(statistics.median(per), 1)
            report["mean_tokens_per_%s_call" % fam] = round(statistics.mean(per), 1)
    if usage_tot:
        billed = sum(usage_tot.values())
        if billed:
            report["tool_result_share_of_billed_tokens"] = round(
                (tot["ripwire"] + tot["native"] + tot["other"]) / billed, 4)

    report, file_report = attach_delivery(report, answers, malformed_total, nonterm, args.delivery)
    json.dump(report, sys.stdout, indent=1, sort_keys=True)
    sys.stdout.write("\n")
    if args.json:
        with open(args.json, "w") as f:
            json.dump(file_report, f, indent=1, sort_keys=True)
            f.write("\n")
    if args.sessions:
        for sid, s in sorted(sessions.items()):
            sys.stderr.write("%s %s\n" % (sid[:8], json.dumps(s, sort_keys=True)))


if __name__ == "__main__":
    main()
