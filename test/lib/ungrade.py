#!/usr/bin/env python3
# ungrade.py — a --for answer (stdin, or the files named, rewritten in place) MINUS the ANSWER-GRADE marks (src/answergrade.h):
# the set= why= unproven= attributes on the <callers>/<sigs>/<reexports> open tags, the root's class= answer= grade=, the two
# legend clauses that define them, and the est_tokens= tokens the grade's bytes added (verbs_for.h applyAnswerGrade prices them
# once, at kBytesPerTokenDefault, rounded; the <reexports> attributes are not in it: that held block is priced outside the root's
# est_tokens=, CodeRabbit #954). Report-only: the result is the --answer-grade=off answer byte for byte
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


def ungrade(t):
    held = sum(len(m.group(0).encode("utf-8")) - len(m.group(1).encode("utf-8")) for m in HELD.finditer(t))
    before = len(t.encode("utf-8"))
    t = ATTRS.sub(r"\1", t)
    t = ROOT.sub(r"\1", t, count=1)
    for c in CLAUSES:
        t = c.sub("", t, count=1)
    removed = before - len(t.encode("utf-8")) - held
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
