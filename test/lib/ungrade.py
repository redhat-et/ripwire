#!/usr/bin/env python3
# ungrade.py — a --for answer (stdin, or the files named, rewritten in place) MINUS the ANSWER-GRADE marks (src/answergrade.h):
# the set= why= unproven= attributes on the <callers>/<sigs>/<reexports> open tags, the root's class= answer= grade=, the
# legend clauses that define them (S3 GRADE-REACH: and the callers/defs/grep verbs' own set= sentences), and the est_tokens=
# tokens the grade's bytes added (verbs_for.h applyAnswerGrade prices them once, at kBytesPerTokenDefault, rounded; the <reexports>
# attributes are not in it: that held block is priced outside the root's est_tokens=, CodeRabbit #954). Report-only: the result is the --answer-grade=off answer byte for byte
# (test/answergradecheck.sh holds that), so a gate that pins something else — a block's rows, an open tag's counts, a budget's
# byte identity — reads this and stays a pin on its own subject: the one attribute is ignored, no pattern is widened.
import re, sys

BYTES_PER_TOKEN = 2.50   # src/serialize.h kBytesPerTokenDefault
ATTRS = re.compile(r'(<(?:callers|sigs|reexports)\b[^>]*?) set="(?:exact|floor|ranked)"(?: why="[^"]*")?(?: unproven="\d+")?')
HELD = re.compile(r'(<reexports\b[^>]*?) set="(?:exact|floor|ranked)"(?: why="[^"]*")?(?: unproven="\d+")?')
ROOT = re.compile(r'(<ctx\b[^>]*?) class="where-defined"(?: answer="defs" grade="(?:exact|floor|ranked)")?')
CLAUSES = (re.compile(r"; set=exact: in the indexed tree this block is the whole set \(.*?\. set=ranked or no set=: a ranked search"),
           re.compile(r"; set=exact: the whole set in the indexed tree \(.*?\. set=ranked or none: a ranked search"),
           re.compile(r"; class=where-defined: the question reads as where is X defined \(a cue rule over its words\)\. answer=defs grade=: "
                      r"the definitions block and its set="),
           re.compile(r"; class=where-defined: a where-is-X-defined question \(cue rule\)\. answer=defs grade= that block's set="))
# S3 GRADE-REACH: the callers / defs / grep VERBS' own set= sentences (answergrade.h kCallersSetLegend, kDefsSetLegend, kGrepSetLegend)
# and the root's class=who-calls (kWhoCallsLegend, kCompactWhoCallsLegend). A verb's sentence sits in the verb's own legend comment,
# which no <ctx est_tokens=> prices (a routed --for answer states the same est_tokens= with the grade on and off), so its bytes are
# not taken off est_tokens=.
WHO = re.compile(r'(<ctx\b[^>]*?) class="who-calls" answer="callers" grade="(?:exact|floor|ranked)"')
WHO_CLAUSES = ("; class=who-calls: the question reads as who calls X (a cue rule over its words) and the callers block bound one function. "
               "answer=callers grade=: that block and its set=",
               "; class=who-calls: a who-calls-X question (cue rule) whose callers block bound one function. answer=callers grade= that block's set=")
VERB_CLAUSES = ("set=exact: the whole caller set in the indexed tree (one definition, every site of the name proven; by-name, framework and "
                "outside calls unseen). set=floor why=K:N unproven=: at least these, N sites of kind K unproven. ",
                "set=exact: every parsed definition the name binds is a row here. set=floor why=: at least these, cut (a window of defs=), "
                "defs:K (K same-named definitions untied, unproven_defs=). ",
                "set=exact: complete=1 restated, every occurrence in the indexed tree is a row here. set=floor why=: at least these; why= "
                "names what withheld complete=: regex (a regex scan), short (a file unread), cut (a window of the hits), tier:N (N comment "
                "or string hits held back, unproven=N). ",
                # LEGEND-PRESENT-ALL: the compact dialect carries one value's sentence, the one the page's set= prints
                "set=exact: the whole caller set in the indexed tree (one definition, every site of the name proven; by-name, framework and "
                "outside calls unseen). ",
                "set=floor why=K:N unproven=: at least these, N sites of kind K unproven. ",
                "name set=exact: every parsed definition the name binds is a row here. ",
                "name set=floor why=: at least these, cut (a window of defs=), defs:K (K untied, unproven_defs=). ",
                "set=exact: complete=1 restated, every occurrence in the indexed tree is a row here. ",
                "set=floor why=: at least these; why= names what withheld complete=: regex (a regex scan), short (a file unread), cut (a "
                "window of the hits), tier:N (N comment or string hits held back, unproven=N). ")


def ungrade(t):
    held = sum(len(m.group(0).encode("utf-8")) - len(m.group(1).encode("utf-8")) for m in HELD.finditer(t))
    before = len(t.encode("utf-8"))
    t = ATTRS.sub(r"\1", t)
    t = ROOT.sub(r"\1", t, count=1)
    t = WHO.sub(r"\1", t, count=1)
    for c in CLAUSES:
        t = c.sub("", t, count=1)
    for c in WHO_CLAUSES:
        t = t.replace(c, "", 1)
    verb = len(t.encode("utf-8"))
    for c in VERB_CLAUSES:
        t = t.replace(c, "", 1)
    removed = before - verb - held
    if removed:
        m = re.search(r'^(<ctx\b[^>]*? est_tokens=")(\d+)"', t)
        if m:
            n = int(m.group(2)) - int(removed / BYTES_PER_TOKEN + 0.5)
            t = t[:m.start(2)] + str(n) + t[m.end(2):]
    return t


if __name__ == "__main__":
    if len(sys.argv) > 1:
        for p in sys.argv[1:]:
            with open(p, encoding="utf-8", errors="surrogateescape") as f:
                s = f.read()
            with open(p, "w", encoding="utf-8", errors="surrogateescape") as f:
                f.write(ungrade(s))
    else:
        sys.stdout.reconfigure(errors="surrogateescape")
        sys.stdout.write(ungrade(sys.stdin.buffer.read().decode("utf-8", "surrogateescape")))
