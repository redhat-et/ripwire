#!/usr/bin/env bash
# deliverymetercheck.sh — gate for the DELIVERED-VS-USED columns in bench/tokenaudit/loop_ledger.py,
# research finding 5 of the 2026-11-29 agent-papers scan (arXiv:2611.01718). The design note is a
# LOCAL working document and not committed, so each arm below states the property it pins.
#
# WHY THIS GATE EXISTS AT ALL, AND WHY IT IS WRITTEN FIRST. The old substitution meter records whether a
# native Read/Grep FOLLOWED a ripwire call. That is a substitution proxy: it cannot tell a used answer
# from an ignored one. The new unit is the DELIVERED ROW — was the row the answer handed over actually
# cited afterwards. A row inventory and a citation matcher are exactly the kind of instrument CLAUDE.md
# non-negotiable 1 is about: they look plausible whether or not they are correct. So the pairs of cases
# the design claims to separate are written here, as fixtures, BEFORE the code that separates them.
#
# Builds SYNTHETIC Claude Code transcripts in a mktemp dir. Never reads ~/.claude, never reads
# ~/.ripwire, never writes outside $TMP.
#
#   P1  the row inventory of a fixture answer is EXACTLY its `path:L-E` rows — not a superset
#   P2  `<act read="a:L-E,b:L-E">` ranges are recovered too, and deduped against the rows they repeat
#   S1  design §6 PAIR 1 — a ranged Read that OVERLAPS a delivered range vs a ranged Read of a file the
#       answer never named. The OLD instrument scores both NON-TERMINAL (identically); the new columns
#       must separate them. This is the gate's central claim.
#   S2  design §6 PAIR 2 — an Edit of a delivered file vs a next call that is another ripwire call. The
#       OLD instrument scores both TERMINAL (identically); the new columns must separate them.
#   Z   delivered == 0 -> uncited fraction is n/a. NOT 0%, NOT 100%. This is the "lower is better
#       rewards not answering" guard: an answer that delivers nothing may never score as clean.
#   W   a WHOLE-FILE Read of a delivered file is `whole-file`, counted in its own column and folded into
#       NEITHER used nor uncited (the §5b `unattrib` posture — undecidable, never guessed either way)
#   T   a truncated receipt is excluded from the fraction and makes delivered a FLOOR (non-negotiable 3)
#   D   saturation: if >90% of answers land in ONE uncited-fraction decile the definition is
#       near-tautological and the run says so. This is the 92.1%->31.7% lesson as a gate condition.
#   M   a malformed transcript line is counted and skipped, never fatal
#   V   privacy: the delivery output prints no file path, no session id, no tool argument
#
# Usage:  test/deliverymetercheck.sh [PATH_TO_RIPWIRE]     ($1 is BIN; unused, kept for gate parity)
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
: "$BIN"   # unused -- this gate exercises a standalone Python script, like routingreportcheck.sh
SCRIPT="$ROOT/bench/tokenaudit/loop_ledger.py"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -f "$SCRIPT" ] || { echo "no $SCRIPT"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "deliverymetercheck: python3 is required"; exit 2; }

TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
echo "deliverymetercheck: SCRIPT=$SCRIPT"

# ── fixture builder ───────────────────────────────────────────────────────────────────────────────────
# Writes one synthetic Claude Code session transcript per CASE name into $1. Each case is a (ripwire
# call + its delivered answer + the calls that follow) triple, shaped exactly as Claude Code writes it:
# an assistant entry carrying tool_use blocks, then a user entry carrying the tool_result.
build()
{
    python3 - "$1" "$2" <<'PYEOF'
import json, os, sys
outdir, case = sys.argv[1], sys.argv[2]
os.makedirs(outdir, exist_ok=True)

# A delivered answer with three rows, in the real `--for` sigs shape (CDATA lines of `path:L-E name`).
ANSWER3 = (
    '<ctx task="t" schema="ripwire.for/v1"><sigs shown="3" total="3"><![CDATA['
    'src/alpha.cpp:100-140 alphaFn cx=5 | void alphaFn()\n'
    'src/beta.h:200-230 betaFn cx=2 | void betaFn()\n'
    'src/gamma.cc:300-310 gammaFn cx=1 | void gammaFn()\n'
    ']]></sigs></ctx>'
)
# The same three rows PLUS an <act read=> list that repeats two of them (span dedupe must fold these).
ANSWER_ACT = ANSWER3.replace('</sigs>', '</sigs><act read="src/alpha.cpp:100-140,src/beta.h:200-230"/>')
ANSWER0 = '<ctx task="t" schema="ripwire.for/v1"><sigs shown="0" total="0"><![CDATA[]]></sigs></ctx>'

def assistant(blocks):
    return {"type": "assistant", "message": {"usage": {"input_tokens": 1, "output_tokens": 1},
                                             "content": blocks}}
def tool_use(tid, name, inp):
    return {"type": "tool_use", "id": tid, "name": name, "input": inp}
def result(tid, text, interrupted=False, is_image=False):
    return {"type": "user",
            "toolUseResult": {"stdout": text, "stderr": "", "interrupted": interrupted,
                              "isImage": is_image},
            "message": {"content": [{"type": "tool_result", "tool_use_id": tid, "content": text}]}}
def rip(tid, answer, cmd="ripwire . --for='t'"):
    return [assistant([tool_use(tid, "Bash", {"command": cmd})]), result(tid, answer)]

rows = []
if case == "P1":                      # three rows, nothing follows
    rows = rip("t1", ANSWER3)
elif case == "P2":                    # rows + a repeating <act read=> list
    rows = rip("t1", ANSWER_ACT)
elif case == "S1a":                   # PAIR 1 case 1: ranged Read OVERLAPPING a delivered range
    rows = rip("t1", ANSWER3) + [assistant([tool_use("t2", "Read",
              {"file_path": "/repo/src/alpha.cpp", "offset": 100, "limit": 41})]),
              result("t2", "...file bytes...")]
elif case == "S1b":                   # PAIR 1 case 2: ranged Read of a file never named
    rows = rip("t1", ANSWER3) + [assistant([tool_use("t2", "Read",
              {"file_path": "/repo/src/zzz.cpp", "offset": 1, "limit": 400})]),
              result("t2", "...file bytes...")]
elif case == "S2a":                   # PAIR 2 case 3: an Edit of a delivered file
    rows = rip("t1", ANSWER3) + [assistant([tool_use("t2", "Edit",
              {"file_path": "/repo/src/alpha.cpp", "old_string": "void alphaFn()",
               "new_string": "void alphaFn( int )"})]), result("t2", "edited")]
elif case == "S2b":                   # PAIR 2 case 4: the next call is another ripwire call
    rows = rip("t1", ANSWER3) + rip("t2", ANSWER0, cmd="ripwire . --callers=unrelated")
elif case == "Z":                     # an answer that delivered no rows at all
    rows = rip("t1", ANSWER0)
elif case == "W":                     # a WHOLE-FILE Read of a delivered file (no offset/limit)
    rows = rip("t1", ANSWER3) + [assistant([tool_use("t2", "Read",
              {"file_path": "/repo/src/alpha.cpp"})]), result("t2", "...whole file...")]
elif case == "T":                     # a truncated receipt: at the Bash display limit
    big = ANSWER3 + ("\n<!-- " + "x" * 31000 + " -->")
    rows = [assistant([tool_use("t1", "Bash", {"command": "ripwire . --for='t'"})]),
            result("t1", big)] + \
           [assistant([tool_use("t2", "Read", {"file_path": "/repo/src/alpha.cpp",
                                               "offset": 100, "limit": 41})]),
            result("t2", "x")]
elif case == "I":                     # an INTERRUPTED receipt
    rows = [assistant([tool_use("t1", "Bash", {"command": "ripwire . --for='t'"})]),
            result("t1", ANSWER3, interrupted=True)]
elif case == "G1":                    # known-item: the GOLD row delivered AND cited
    rows = rip("t1", ANSWER3, cmd="ripwire . --for='goldq'") + \
           [assistant([tool_use("t2", "Read",
              {"file_path": "/repo/src/beta.h", "offset": 200, "limit": 31})]),
            result("t2", "...file bytes...")]
elif case == "G2":                    # known-item: the GOLD row delivered and NEVER cited, and the
                                      # next call is another ripwire call -- so the OLD instrument
                                      # scores this TERMINAL, i.e. as a WIN. This is the case the
                                      # design says today's meter gets exactly backwards.
    rows = rip("t1", ANSWER3, cmd="ripwire . --for='goldq'") + \
           rip("t2", ANSWER0, cmd="ripwire . --callers=unrelated")
elif case == "G3":                    # known-item: the gold row was NOT delivered at all
    rows = rip("t1", ANSWER3.replace("src/beta.h:200-230 betaFn cx=2 | void betaFn()\n", ""),
               cmd="ripwire . --for='goldq'")
elif case == "X1":                    # two rows sharing a BASENAME in different directories
    A = ('<ctx><sigs><![CDATA['
         'src/a/config.h:10-20 cfgA cx=1 | void cfgA()\n'
         'src/b/config.h:10-20 cfgB cx=1 | void cfgB()\n'
         ']]></sigs></ctx>')
    rows = rip("t1", A) + [assistant([tool_use("t2", "Read",
              {"file_path": "/repo/src/a/config.h", "offset": 10, "limit": 11})]),
              result("t2", "...bytes...")]
elif case == "X2":                    # a --grep answer: path on <f p=>, line on each <hit l=>
    A = ('<grep pattern="x" schema="ripwire.grep/v1"><f p="src/alpha.cpp">'
         '<hit l="207" in="alphaFn"><![CDATA[code here]]></hit>'
         '<hit l="300" in="other"><![CDATA[more code]]></hit></f></grep>')
    rows = rip("t1", A)
elif case == "X3":                    # a fold body: attributes are tiny, the CDATA payload is not
    body = "x" * 2000
    A = ('<ctx><fold kind="bodies"><b t="fn" l="100" e="140" p="src/alpha.cpp" n="alphaFn">'
         '<![CDATA[' + body + ']]></b></fold></ctx>')
    rows = rip("t1", A)
elif case == "X4":                    # the SAME row delivered by two answers in one session
    rows = rip("t1", ANSWER3) + rip("t2", ANSWER3, cmd="ripwire . --expand=alphaFn")
elif case == "X5":                    # ripwire call and a Read issued by ONE assistant message
    rows = [assistant([tool_use("t1", "Bash", {"command": "ripwire . --for='t'"}),
                       tool_use("t2", "Read", {"file_path": "/repo/src/alpha.cpp",
                                               "offset": 100, "limit": 41})]),
            result("t1", ANSWER3), result("t2", "...bytes...")]
elif case == "X7":                    # gold row delivered, receipt TRUNCATED, never cited
    big = ANSWER3 + ("\n<!-- " + "x" * 31000 + " -->")
    rows = [assistant([tool_use("t1", "Bash", {"command": "ripwire . --for='goldq'"})]),
            result("t1", big)]
elif case == "M":                     # a malformed line in the middle
    rows = rip("t1", ANSWER3)
else:
    sys.exit("unknown case " + case)

with open(os.path.join(outdir, "sess-%s.jsonl" % case.lower()), "w") as f:
    for i, r in enumerate(rows):
        r.setdefault("sessionId", "fixture-%s" % case.lower())
        f.write(json.dumps(r) + "\n")
        if case == "M" and i == 0:
            f.write("{this is not json\n")
PYEOF
}

# run the delivery readout over a directory, emitting JSON to $2
run_json()
{
    python3 "$SCRIPT" "$1" --delivery --json "$2" >"$TMP/stdout.txt" 2>"$TMP/stderr.txt"
}
# read one dotted key out of the delivery JSON
jget()
{
    python3 - "$1" "$2" <<'PYEOF'
import json, sys
d = json.load(open(sys.argv[1]))
cur = d.get("delivery", {})
for k in sys.argv[2].split("."):
    if isinstance(cur, dict):
        cur = cur.get(k)
    else:
        cur = None
print("MISSING" if cur is None else cur)
PYEOF
}

# ── P1: the inventory is exactly the rows ─────────────────────────────────────────────────────────────
D="$TMP/p1"; build "$D" P1
if run_json "$D" "$TMP/p1.json"; then
    got="$( jget "$TMP/p1.json" delivered_rows )"
    [ "$got" = "3" ] && ok "P1: three delivered rows recovered from a three-row answer" \
        || no "P1: delivered_rows=$got, expected 3"
    inv="$( jget "$TMP/p1.json" inventory_sample )"
    case "$inv" in
        *alpha.cpp:100-140*beta.h:200-230*gamma.cc:300-310*) ok "P1b: the inventory is the three rows, in order" ;;
        *) no "P1b: inventory_sample=$inv" ;;
    esac
else
    no "P1: the delivery readout did not run (rc=$?) -- $( head -3 "$TMP/stderr.txt" )"
    no "P1b: skipped"
fi

# ── P2: <act read=> ranges recovered, and deduped (injection span) ────────────────────────────────────
D="$TMP/p2"; build "$D" P2
if run_json "$D" "$TMP/p2.json"; then
    got="$( jget "$TMP/p2.json" delivered_rows )"
    [ "$got" = "3" ] && ok "P2: an <act read=> list repeating two rows does not inflate the count (span dedupe)" \
        || no "P2: delivered_rows=$got, expected 3 after dedupe"
    red="$( jget "$TMP/p2.json" redelivered_rows )"
    [ "$red" = "2" ] && ok "P2b: the two repeated rows are reported as redelivered" \
        || no "P2b: redelivered_rows=$red, expected 2"
else
    no "P2: the delivery readout did not run"; no "P2b: skipped"
fi

# ── S1: design §6 PAIR 1 — the old instrument cannot tell these apart ─────────────────────────────────
Da="$TMP/s1a"; build "$Da" S1a
Db="$TMP/s1b"; build "$Db" S1b
if run_json "$Da" "$TMP/s1a.json" && run_json "$Db" "$TMP/s1b.json"; then
    # the OLD verdict: both are a ripwire call with a native Read inside the next 3 calls
    oa="$( jget "$TMP/s1a.json" old_nonterminal )"; ob="$( jget "$TMP/s1b.json" old_nonterminal )"
    [ "$oa" = "1" ] && [ "$ob" = "1" ] \
        && ok "S1: the OLD instrument scores both halves of PAIR 1 NON-TERMINAL (identically)" \
        || no "S1: old_nonterminal a=$oa b=$ob -- the pair must be identical under the old metric, or it proves nothing"
    ua="$( jget "$TMP/s1a.json" used_rows )"; ub="$( jget "$TMP/s1b.json" used_rows )"
    [ "$ua" = "1" ] && [ "$ub" = "0" ] \
        && ok "S1b: the NEW columns separate them -- used_rows 1 (range overlap) vs 0 (file never named)" \
        || no "S1b: used_rows a=$ua (want 1) b=$ub (want 0)"
    fa="$( jget "$TMP/s1b.json" uncited_fraction )"
    case "$fa" in 1|1.0|1.00) ok "S1c: the ignored answer reports 100% of delivered row bytes uncited" ;;
        *) no "S1c: uncited_fraction=$fa, expected 1.0" ;; esac
    # A 100% uncited fraction means two different things and the readout must not conflate them:
    # the window looked at the file and ignored the rows, or it never went near the file at all.
    da="$( jget "$TMP/s1a.json" decidable_answers )"; db="$( jget "$TMP/s1b.json" decidable_answers )"
    [ "$da" = "1" ] && ok "S1d: an answer whose window named a delivered file is DECIDABLE" \
        || no "S1d: decidable_answers=$da on the overlapping case, expected 1"
    [ "$db" = "0" ] && ok "S1e: an answer whose window named no delivered file is NOT decidable -- 100% uncited there is an absence of evidence" \
        || no "S1e: decidable_answers=$db on the never-named case, expected 0"
    grep -qi 'NO DECIDABLE ANSWER' "$TMP/stdout.txt" \
        && ok "S1f: with zero decidable answers the printed report says so beside the fraction" \
        || no "S1f: a 100% fraction over zero decidable answers printed no disclosure"
else
    no "S1: the delivery readout did not run"; no "S1b: skipped"; no "S1c: skipped"
    no "S1d: skipped"; no "S1e: skipped"; no "S1f: skipped"
fi

# ── S2: design §6 PAIR 2 — the old instrument scores both TERMINAL ────────────────────────────────────
Da="$TMP/s2a"; build "$Da" S2a
Db="$TMP/s2b"; build "$Db" S2b
if run_json "$Da" "$TMP/s2a.json" && run_json "$Db" "$TMP/s2b.json"; then
    oa="$( jget "$TMP/s2a.json" old_nonterminal )"; ob="$( jget "$TMP/s2b.json" old_nonterminal )"
    [ "$oa" = "0" ] && [ "$ob" = "0" ] \
        && ok "S2: the OLD instrument scores both halves of PAIR 2 TERMINAL (identically)" \
        || no "S2: old_nonterminal a=$oa b=$ob -- both must be 0 for the pair to prove anything"
    ua="$( jget "$TMP/s2a.json" used_rows )"; ub="$( jget "$TMP/s2b.json" used_rows )"
    [ "$ua" = "1" ] && [ "$ub" = "0" ] \
        && ok "S2b: the NEW columns separate them -- an Edit of a delivered row cites it; a next ripwire call does not" \
        || no "S2b: used_rows a=$ua (want 1) b=$ub (want 0)"
else
    no "S2: the delivery readout did not run"; no "S2b: skipped"
fi

# ── Z: delivered == 0 is n/a, never 0% and never 100% ─────────────────────────────────────────────────
D="$TMP/z"; build "$D" Z
if run_json "$D" "$TMP/z.json"; then
    dr="$( jget "$TMP/z.json" delivered_rows )"
    frac="$( jget "$TMP/z.json" uncited_fraction )"
    [ "$dr" = "0" ] && ok "Z: an answer with no rows reports delivered_rows=0" \
        || no "Z: delivered_rows=$dr"
    case "$frac" in
        MISSING|None|null|n/a) ok "Z2: delivered==0 makes the fraction n/a -- the lower-is-better guard holds" ;;
        0|0.0|0.00) no "Z2: delivered==0 reported 0% -- an answer that delivers NOTHING must not score clean" ;;
        1|1.0) no "Z2: delivered==0 reported 100% -- an empty answer is not a maximally-wasted one either" ;;
        *) no "Z2: uncited_fraction=$frac, expected n/a" ;;
    esac
    grep -qE 'uncited fraction +n/a' "$TMP/stdout.txt" \
        && ok "Z3: the printed line says n/a, not a number" \
        || no "Z3: the printed report did not say 'uncited fraction n/a' -- $( grep -i uncited "$TMP/stdout.txt" | head -2 )"
else
    no "Z: the delivery readout did not run"; no "Z2: skipped"; no "Z3: skipped"
fi

# ── W: a whole-file Read is its own column, folded neither way ────────────────────────────────────────
D="$TMP/w"; build "$D" W
if run_json "$D" "$TMP/w.json"; then
    wf="$( jget "$TMP/w.json" wholefile_rows )"
    u="$( jget "$TMP/w.json" used_rows )"
    [ "$wf" -ge 1 ] 2>/dev/null && ok "W: a whole-file Read of a delivered file lands in wholefile_rows" \
        || no "W: wholefile_rows=$wf, expected >=1"
    [ "$u" = "0" ] && ok "W2: it is NOT counted as used -- a bare Read overlaps every range, so it is undecidable" \
        || no "W2: used_rows=$u -- a whole-file Read must not be folded into used (this is the 92.1%->31.7% defect)"
else
    no "W: the delivery readout did not run"; no "W2: skipped"
fi

# ── T / I: an incomplete receipt is excluded, and delivered becomes a FLOOR ───────────────────────────
D="$TMP/t"; build "$D" T
if run_json "$D" "$TMP/t.json"; then
    tr="$( jget "$TMP/t.json" recv.truncated )"
    fl="$( jget "$TMP/t.json" delivered_rows_floor )"
    [ "$tr" -ge 1 ] 2>/dev/null && ok "T: an answer past the Bash display limit is recv=truncated" \
        || no "T: recv.truncated=$tr, expected >=1"
    [ "$fl" = "1" ] && ok "T2: a truncated receipt makes delivered a FLOOR, not a total (non-negotiable 3)" \
        || no "T2: delivered_rows_floor=$fl, expected 1"
    grep -qiE 'floor' "$TMP/stdout.txt" && ok "T3: the printed report discloses the floor" \
        || no "T3: the report did not disclose a floor"
else
    no "T: the delivery readout did not run"; no "T2: skipped"; no "T3: skipped"
fi
D="$TMP/i"; build "$D" I
if run_json "$D" "$TMP/i.json"; then
    iv="$( jget "$TMP/i.json" recv.interrupted )"
    [ "$iv" -ge 1 ] 2>/dev/null && ok "I: an interrupted receipt is recv=interrupted and outside the fraction" \
        || no "I: recv.interrupted=$iv, expected >=1"
else
    no "I: the delivery readout did not run"
fi

# ── D: saturation -- a near-tautological definition must announce itself ──────────────────────────────
D="$TMP/sat"
build "$D" S1b; build "$D" Z
for n in 1 2 3 4 5 6 7 8 9; do
    cp "$D/sess-s1b.jsonl" "$D/sess-sat$n.jsonl" 2>/dev/null || true
done
if run_json "$D" "$TMP/sat.json"; then
    red="$( jget "$TMP/sat.json" saturation_red )"
    shr="$( jget "$TMP/sat.json" saturation_decile_max_share )"
    [ "$red" = "1" ] && ok "D: >90% of answers in one decile sets saturation_red -- the definition says so itself" \
        || no "D: saturation_red=$red (max share $shr), expected 1 on a fixture set built to saturate"
    grep -qiE 'saturat' "$TMP/stdout.txt" && ok "D2: the printed report names the saturation" \
        || no "D2: the report did not mention saturation"
else
    no "D: the delivery readout did not run"; no "D2: skipped"
fi

# ── M: a malformed line is counted and skipped, never fatal ──────────────────────────────────────────
D="$TMP/m"; build "$D" M
if run_json "$D" "$TMP/m.json"; then
    ok "M: a transcript with an unparseable line still produces a readout"
    bad="$( jget "$TMP/m.json" malformed_lines )"
    [ "$bad" -ge 1 ] 2>/dev/null && ok "M2: the malformed line is counted, not silently dropped" \
        || no "M2: malformed_lines=$bad, expected >=1"
else
    no "M: a malformed line was FATAL -- it must be counted and skipped"
    no "M2: skipped"
fi

# ── V: privacy -- the delivery readout prints no path, no session id ─────────────────────────────────
D="$TMP/v"; build "$D" S1a
if run_json "$D" "$TMP/v.json"; then
    if grep -qE '/repo/src|fixture-s1a|alpha\.cpp' "$TMP/stdout.txt"; then
        no "V: the readout printed a transcript path or session id -- $( grep -oE '/repo/src[^ ]*|fixture-[a-z0-9]*' "$TMP/stdout.txt" | head -2 )"
    else
        ok "V: the printed readout carries no file path and no session id"
    fi
    if python3 -c "
import json,sys
d=json.load(open('$TMP/v.json'))
s=json.dumps(d.get('delivery',{}))
sys.exit(0 if 'fixture-' not in s else 1)"; then
        ok "V2: the delivery JSON carries no session id either"
    else
        no "V2: the delivery JSON leaked a session id"
    fi
else
    no "V: the delivery readout did not run"; no "V2: skipped"
fi

# ── G: COLUMN A, the known-item form -- the only honest relevance label available ────────────────────
# The paper's unused-but-RELEVANT rate needs a relevance judge, which the design drops. The one real
# label in this tree is --eval-retrieval's KNOWN-ITEM set: one gold symbol per query. So column A is
# narrow by construction -- "the gold row was delivered and never cited" -- and it must never be
# printed as, or compared to, the paper's 51-80%.
printf '{"query":"goldq","gold":"src/beta.h:200-230"}\n' >"$TMP/gold.jsonl"
run_gold()
{
    python3 "$SCRIPT" "$1" --delivery --gold "$TMP/gold.jsonl" --json "$2" \
        >"$TMP/stdout.txt" 2>"$TMP/stderr.txt"
}
D="$TMP/g1"; build "$D" G1
if run_gold "$D" "$TMP/g1.json"; then
    gd="$( jget "$TMP/g1.json" gold_delivered )"
    gc="$( jget "$TMP/g1.json" gold_delivered_cited )"
    gu="$( jget "$TMP/g1.json" gold_delivered_uncited )"
    [ "$gd" = "1" ] && ok "G1: the gold row is recognised as delivered" \
        || no "G1: gold_delivered=$gd, want 1"
    [ "$gc" = "1" ] && [ "$gu" = "0" ] && ok "G1b: a gold row read at its own range counts as cited" \
        || no "G1b: cited=$gc uncited=$gu, want 1/0"
else
    no "G1: --gold did not run -- $( head -2 "$TMP/stderr.txt" )"; no "G1b: skipped"
fi

D="$TMP/g2"; build "$D" G2
if run_gold "$D" "$TMP/g2.json"; then
    on="$( jget "$TMP/g2.json" old_nonterminal )"
    gu="$( jget "$TMP/g2.json" gold_delivered_uncited )"
    [ "$on" = "0" ] \
        && ok "G2: the OLD instrument scores this TERMINAL -- i.e. as a WIN" \
        || no "G2: old_nonterminal=$on, want 0 (the whole point of this arm is that the old metric likes this case)"
    [ "$gu" = "1" ] \
        && ok "G2b: column A catches it -- the gold row was delivered and never cited" \
        || no "G2b: gold_delivered_uncited=$gu, want 1"
else
    no "G2: --gold did not run"; no "G2b: skipped"
fi

D="$TMP/g3"; build "$D" G3
if run_gold "$D" "$TMP/g3.json"; then
    gd="$( jget "$TMP/g3.json" gold_delivered )"
    gr="$( jget "$TMP/g3.json" gold_uncited_rate )"
    [ "$gd" = "0" ] && ok "G3: a gold row the answer never carried is not counted as delivered" \
        || no "G3: gold_delivered=$gd, want 0"
    case "$gr" in
        MISSING|None|null|n/a) ok "G3b: with no gold row delivered the rate is n/a -- zero denominator, no rate" ;;
        *) no "G3b: gold_uncited_rate=$gr over a zero denominator, expected n/a" ;;
    esac
else
    no "G3: --gold did not run"; no "G3b: skipped"
fi

# G4: without --gold the column must be ABSENT, not a fabricated zero a reader could mistake for a
# measurement over an empty gold set.
D="$TMP/g4"; build "$D" G1
if run_json "$D" "$TMP/g4.json"; then
    gd="$( jget "$TMP/g4.json" gold_delivered )"
    [ "$gd" = "MISSING" ] && ok "G4: with no --gold the known-item column is absent, not zero" \
        || no "G4: gold_delivered=$gd without a gold set -- an absent label must not read as a measurement"
else
    no "G4: the delivery readout did not run"
fi

# G5: the readout must not let column A be mistaken for the paper's figure.
D="$TMP/g5"; build "$D" G2
if run_gold "$D" "$TMP/g5.json"; then
    grep -qi 'known-item' "$TMP/stdout.txt" \
        && ok "G5: the printed column names itself known-item, so it cannot be read as the paper's 51-80%" \
        || no "G5: the gold block does not say 'known-item' -- $( grep -i gold "$TMP/stdout.txt" | head -2 )"
else
    no "G5: --gold did not run"
fi

# ── X: the review findings, each as a regression arm (PR #897, CodeRabbit) ───────────────────────────
D="$TMP/x1"; build "$D" X1
if run_json "$D" "$TMP/x1.json"; then
    dr="$( jget "$TMP/x1.json" delivered_rows )"; u="$( jget "$TMP/x1.json" used_rows )"
    [ "$dr" = "2" ] && ok "X1: two files sharing a basename in different directories are TWO rows" \
        || no "X1: delivered_rows=$dr, expected 2 -- a basename key collapses src/a/config.h and src/b/config.h"
    [ "$u" = "1" ] && ok "X1b: a Read of src/a/config.h cites only that row, not its namesake" \
        || no "X1b: used_rows=$u, expected 1 -- a basename comparison credits the wrong file"
else
    no "X1: the delivery readout did not run"; no "X1b: skipped"
fi

D="$TMP/x2"; build "$D" X2
if run_json "$D" "$TMP/x2.json"; then
    dr="$( jget "$TMP/x2.json" delivered_rows )"
    [ "$dr" = "2" ] && ok "X2: a --grep answer delivers rows (path from <f p=>, line from each <hit l=>)" \
        || no "X2: delivered_rows=$dr, expected 2 -- grep answers must not fall out of the count entirely"
else
    no "X2: the delivery readout did not run"
fi

D="$TMP/x3"; build "$D" X3
if run_json "$D" "$TMP/x3.json"; then
    db="$( jget "$TMP/x3.json" delivered_bytes )"
    [ "$db" -gt 2000 ] 2>/dev/null \
        && ok "X3: a fold row is priced by its CDATA body ($db B), not by its attribute text" \
        || no "X3: delivered_bytes=$db, expected >2000 -- pricing the attributes understates uncited bytes"
else
    no "X3: the delivery readout did not run"
fi

D="$TMP/x4"; build "$D" X4
if run_json "$D" "$TMP/x4.json"; then
    dr="$( jget "$TMP/x4.json" delivered_rows )"; rd="$( jget "$TMP/x4.json" redelivered_rows )"
    [ "$dr" = "3" ] && ok "X4: a row delivered by two answers is ONE delivered unit (session-wide span)" \
        || no "X4: delivered_rows=$dr, expected 3 -- re-delivering an ignored row must not inflate delivered"
    [ "$rd" -ge 3 ] 2>/dev/null && ok "X4b: the second delivery is counted as redelivered" \
        || no "X4b: redelivered_rows=$rd, expected >=3"
else
    no "X4: the delivery readout did not run"; no "X4b: skipped"
fi

D="$TMP/x5"; build "$D" X5
if run_json "$D" "$TMP/x5.json"; then
    u="$( jget "$TMP/x5.json" used_rows )"
    [ "$u" = "0" ] \
        && ok "X5: a call issued by the SAME assistant message gets no credit -- it never saw the receipt" \
        || no "X5: used_rows=$u, expected 0 -- a same-message Read cannot cite an answer it predates"
else
    no "X5: the delivery readout did not run"
fi

# X6: a gold file whose lines are valid JSON but not objects must be skipped, not fatal
printf '[]\nnull\n"a string"\n{"query":"goldq","gold":"src/beta.h:200-230"}\n' >"$TMP/gold_junk.jsonl"
D="$TMP/x6"; build "$D" G1
if python3 "$SCRIPT" "$D" --delivery --gold "$TMP/gold_junk.jsonl" --json "$TMP/x6.json" \
        >"$TMP/stdout.txt" 2>"$TMP/stderr.txt"; then
    gd="$( jget "$TMP/x6.json" gold_delivered )"
    [ "$gd" = "1" ] \
        && ok "X6: a gold file with [] / null / a bare string still loads its valid records" \
        || no "X6: gold_delivered=$gd -- a non-object record must be skipped and counted, never fatal"
else
    no "X6: a non-object gold record was FATAL -- $( head -2 "$TMP/stderr.txt" )"
fi

D="$TMP/x7"; build "$D" X7
if run_gold "$D" "$TMP/x7.json"; then
    gu="$( jget "$TMP/x7.json" gold_delivered_uncited )"
    gn="$( jget "$TMP/x7.json" gold_delivered_undecidable )"
    [ "$gu" = "0" ] \
        && ok "X7: a gold row from a TRUNCATED receipt is not called uncited -- the agent may never have held it" \
        || no "X7: gold_delivered_uncited=$gu, expected 0 -- gold must use the same whole-receipt population as the fraction"
    [ "$gn" = "1" ] && ok "X7b: it is reported as undecidable instead, explicitly" \
        || no "X7b: gold_delivered_undecidable=$gn, expected 1"
else
    no "X7: --gold did not run"; no "X7b: skipped"
fi

# X8: incomplete receipts must stay OUT of the fraction, with a whole-receipt control proving the
# scorer still works. T and I asserted classification only, so both could pass on a scorer that
# included them.
D="$TMP/t"; build "$D" T
if run_json "$D" "$TMP/x8t.json"; then
    db="$( jget "$TMP/x8t.json" delivered_bytes )"; fr="$( jget "$TMP/x8t.json" uncited_fraction )"
    [ "$db" = "0" ] && ok "X8: a truncated answer contributes NO bytes to the fraction's denominator" \
        || no "X8: delivered_bytes=$db over a truncated-only corpus, expected 0"
    case "$fr" in MISSING|None|null|n/a) ok "X8b: so the fraction is n/a, not a number scored on bytes the agent may not have held" ;;
        *) no "X8b: uncited_fraction=$fr over a truncated-only corpus, expected n/a" ;; esac
else
    no "X8: the delivery readout did not run"; no "X8b: skipped"
fi
D="$TMP/x8i"; build "$D" I
if run_json "$D" "$TMP/x8i.json"; then
    db="$( jget "$TMP/x8i.json" delivered_bytes )"
    [ "$db" = "0" ] && ok "X8c: an interrupted answer likewise contributes no denominator bytes" \
        || no "X8c: delivered_bytes=$db over an interrupted-only corpus, expected 0"
else
    no "X8c: the delivery readout did not run"
fi
D="$TMP/x8ctl"; build "$D" S1a
if run_json "$D" "$TMP/x8c.json"; then
    db="$( jget "$TMP/x8c.json" delivered_bytes )"
    [ "$db" -gt 0 ] 2>/dev/null \
        && ok "X8d: whole-receipt control -- a complete receipt DOES score, so X8 is not vacuous" \
        || no "X8d: delivered_bytes=$db on a complete receipt, expected >0"
else
    no "X8d: the delivery readout did not run"
fi

echo ""
if [ "$fail" = 0 ]; then
    echo "ALL PASS"
    exit 0
else
    echo "SOME FAILED"
    exit 1
fi
