#!/usr/bin/env bash
# mapinventorycheck.sh — the default map's inventory tier (<inv>): no indexed file is silently absent from an
# orient map, and the program entry points are named.
#
# WHY. The ranked map prints the top-k (200) symbols, which covers ~30-90 files of a few hundred. On the round-1
# comparison table that cut was the whole orient miss class (K19): tmux input.c / key-bindings.c, hono's
# validator/, textual's drivers/ and command.py, htop's SignalsPanel.c — every one an indexed file ranked just below
# the cut, with NOTHING in the answer saying the file existed. Entry points are worse: `main` has no in-repo caller,
# so PageRank puts it at the very bottom (htop main #2548 of 3206, tmux main #3220 of 6361) and no re-rank of the
# map can surface it. The tier appends, after the ranked rows and without touching them: <entry> rows for program
# entries by name convention, and <ls> rows naming (code) or counting (tests/docs/examples/config) every file the
# ranked rows did not show, grouped by directory.
#
# Fixture test/mapinvfix: C, Python, Go, Rust, Java and TS files; a test-dir main, an examples main, a Python main
# with a real caller (NOT an entry), a cli main reached from __main__.py (NOT an entry: the __main__ scope is).
set -u

ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
FAILED=0
fail() { printf '  FAIL  %s\n' "$*"; FAILED=$(( FAILED + 1 )); }
ok()   { printf '  PASS  %s\n' "$*" || { FAILED=$(( FAILED + 1 )); printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
[ -x "$BIN" ] || { echo "mapinventorycheck: no binary at $BIN — build first"; exit 2; }
echo "mapinventorycheck: BIN=$BIN"
cd "$ROOT" || exit 2
FIX=test/mapinvfix
[ -d "$FIX" ] || { echo "mapinventorycheck: fixture $FIX missing"; exit 2; }

run() { "$BIN" "$FIX" --no-cache "$@" 2>"$TMP/err"; }
run --top-k=3 >"$TMP/map";             rc=$?
[ "$rc" -eq 0 ] && [ -s "$TMP/map" ] || { echo "mapinventorycheck: the map run failed (rc=$rc)"; cat "$TMP/err"; exit 1; }
run --top-k=3 --legend=full >"$TMP/full"
run --top-k=3 --json >"$TMP/json"
run >"$TMP/whole"                       # default top-k: every file shown
run --top-k=3 --max-tokens=400 >"$TMP/maxtok"
run --top-k=3 --expand=run >"$TMP/expand"
run --top-k=3 --for="where does main start" >"$TMP/for"
run --top-k=3 --stable >"$TMP/stable"
run --top-k=3 --no-inventory --json >"$TMP/noinvjson"
run --top-k=3 >"$TMP/map2"

# The tier, isolated (one line of minified XML).
INV="$( grep -o '<inv listed="[0-9].*</inv>' "$TMP/map" )"

# (A) the tier rides a map whose ranked rows dropped a file — RED on a binary without it
if [ -n "$INV" ]; then ok "(A) a map with a ranked cut carries <inv>"; else fail "(A) no <inv> on a map whose top-k=3 dropped 15 of 18 files"; fi

# (B) it comes AFTER the ranked rows and the rows are untouched: </f><inv …>…</inv></r>
if grep -q '</f><inv [^>]*>.*</inv></r>' "$TMP/map"; then ok "(B) <inv> follows the last ranked <f> group and closes the root"; else fail "(B) <inv> is not appended after the ranked rows"; fi

# (C) entries: exactly the program entries by convention, sorted by path
ENTRIES="$( printf '%s' "$INV" | grep -o '<entry p="[^"]*" n="[^"]*"' | sed 's/<entry p="\([^"]*\)" n="\([^"]*\)"/\1:\2/' | tr '\n' ' ' )"
WANT='cs/Program.cs:Main go/cmd/main.go:main java/App.java:main prog.c:main py/pkg/__main__.py:&lt;file-scope&gt; py/tool.py:main rs/src/main.rs:main ts/cli.ts:main '
if [ "$ENTRIES" = "$WANT" ]; then ok "(C) entries = C/Go/Rust/Java/C# main, a __main__.py scope, a guarded Python main, a TS main its module scope calls"; else fail "(C) entries: got [$ENTRIES] want [$WANT]"; fi
# (C2) near-miss negatives, one per rule: a test-dir main, an examples main, a main with a real caller, a main
# reached only from ANOTHER file's module scope, a guarded main in a test-NAMED file outside any test dir
for neg in 'tests/test_prog.c' 'examples/demo.c' 'py/lib.py' 'py/pkg/cli.py' 'py/test_runner.py'; do
    if printf '%s' "$INV" | grep -q "<entry p=\"$neg\""; then fail "(C2) $neg claimed as an entry"; else ok "(C2) $neg is not an entry"; fi
done

# (D) an entry carries its resolved callees as c rows (the map row vocabulary)
if printf '%s' "$INV" | grep -q '<entry p="prog.c" n="main"><c n="run"/></entry>'; then ok "(D) prog.c main → run"; else fail "(D) prog.c main does not list its callee run"; fi
if printf '%s' "$INV" | grep -q '<entry p="py/pkg/__main__.py" n="&lt;file-scope&gt;"><c n="main"[^>]*/></entry>'; then ok "(D2) the __main__.py scope → main"; else fail "(D2) the __main__.py entry does not list main"; fi

# (E) a low-ranked code file is NAMED in its directory's <ls> row
if printf '%s' "$INV" | grep -q '<ls p="\." n="[0-9]*" f="[^"]*lowfile\.c'; then ok "(E) lowfile.c is named under p=\".\""; else fail "(E) lowfile.c is not named"; fi
# (E2) a test-named file next to code is counted, not named; a doc and a data file are counted, not named
if printf '%s' "$INV" | grep -q 'two\.test\.ts\|README\.md\|data\.json'; then fail "(E2) a test/doc/data file is named"; else ok "(E2) test-named, doc and data files are counted, not named"; fi

# (F) test and example dirs roll up count-only
for d in tests examples; do
    if printf '%s' "$INV" | grep -q "<ls p=\"$d\" n=\"1\"/>"; then ok "(F) $d/ rolls up count-only"; else fail "(F) $d/ is not a count-only <ls> row"; fi
done

# (G) arithmetic: listed + Σ n = the header's files=, and listed = the <f> groups the map printed
FILES="$( grep -o '<!-- files=[0-9]*' "$TMP/map" | grep -o '[0-9]*$' )"
LISTED="$( printf '%s' "$INV" | grep -o '<inv listed="[0-9]*"' | grep -o '[0-9]*' )"
UNL="$( printf '%s' "$INV" | grep -o 'unlisted="[0-9]*"' | grep -o '[0-9]*' )"
SUMN=0; for n in $( printf '%s' "$INV" | grep -o '<ls p="[^"]*" n="[0-9]*"' | grep -o 'n="[0-9]*"' | grep -o '[0-9]*' ); do SUMN=$(( SUMN + n )); done
FGROUPS="$( grep -o '<f p="' "$TMP/map" | wc -l | tr -d ' ' )"
if [ -n "$FILES" ] && [ "$(( ${LISTED:-0} + SUMN ))" = "$FILES" ] && [ "${UNL:-x}" = "$SUMN" ] && [ "${LISTED:-x}" = "$FGROUPS" ]; then
    ok "(G) listed=$LISTED (= <f> groups) + unlisted=$UNL (= Σ n) = files=$FILES"
else
    fail "(G) arithmetic: listed=${LISTED:-?} groups=$FGROUPS unlisted=${UNL:-?} Σn=$SUMN files=${FILES:-?}"
fi
# (G2) no file is both shown and named
DUP=0; for p in $( grep -o '<f p="[^"]*"' "$TMP/map" | sed 's/<f p="//;s/"$//' ); do
    b="${p##*/}"; d="${p%/*}"; [ "$d" = "$p" ] && d=.
    printf '%s' "$INV" | grep -q "<ls p=\"$d\" n=\"[0-9]*\" f=\"\([^\"]*,\)\?$b[,\"]" && DUP=1
done
if [ "$DUP" = 0 ]; then ok "(G2) no shown file is named again"; else fail "(G2) a file is both a ranked <f> group and an <ls> name"; fi

# (H) present-only: a map that shows every file carries no tier (small maps stay byte-identical)
if grep -q '<inv listed="' "$TMP/whole"; then fail "(H) <inv> on a map that shows every file"; else ok "(H) no <inv> when the ranked rows show every file"; fi

# (I) scope: never under --max-tokens (its fit is a binary search on top-k; the tier would make it non-monotone),
# never on a payload verb's ride-along map
for f in maxtok expand for noinvjson; do
    if grep -q '<inv listed="\|"inv":' "$TMP/$f"; then fail "(I) <inv> rides the $f answer"; else ok "(I) no <inv> on the $f answer"; fi
done

# (J) the JSON twin carries the same decision
JL="$( grep -o '"inv":{"listed":[0-9]*,"unlisted":[0-9]*' "$TMP/json" )"
if [ "$JL" = "\"inv\":{\"listed\":$LISTED,\"unlisted\":$UNL" ]; then ok "(J) JSON inv listed/unlisted = XML"; else fail "(J) JSON twin: got [$JL] want listed=$LISTED unlisted=$UNL"; fi
JE="$( python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(" ".join(e["p"]+":"+e["n"].replace("<","&lt;").replace(">","&gt;") for e in d["inv"]["entry"])+" ")' "$TMP/json" 2>/dev/null )"
if [ "$JE" = "$WANT" ]; then ok "(J2) JSON entries = XML entries"; else fail "(J2) JSON entries [$JE] want [$WANT]"; fi
if python3 -c 'import json,sys; json.load(open(sys.argv[1]))' "$TMP/json" 2>/dev/null; then ok "(J3) JSON parses"; else fail "(J3) JSON does not parse"; fi

# (K) legends: the full legend defines the tier; the compact (default) legend reads every new element
if grep -q '<!-- inv: ' "$TMP/full"; then ok "(K) --legend=full carries the inv: clause"; else fail "(K) no inv: clause in the full legend"; fi
if grep -q '<!-- inv: ' "$TMP/whole"; then fail "(K2) the inv: clause rides a map with no tier"; else ok "(K2) the clause is present-only"; fi
for t in '<inv listed=' '<entry p=' '<ls p='; do
    if head -c 6000 "$TMP/map" | grep -q -- "$t"; then ok "(K3) the compact legend reads $t"; else fail "(K3) the compact legend does not define $t"; fi
done
if grep -q '<!-- inv: ' "$TMP/map"; then fail "(K4) the full inv: prose survived compaction"; else ok "(K4) the full clause is stripped under compact"; fi

# (L) well-formed in both postures (xmllint when present, else python's parser)
wf() { if command -v xmllint >/dev/null 2>&1; then xmllint --noout "$1" 2>/dev/null; else python3 -c 'import sys,xml.dom.minidom as m; m.parse(sys.argv[1])' "$1" 2>/dev/null; fi; }
for f in map full stable; do if wf "$TMP/$f"; then ok "(L) $f is well-formed"; else fail "(L) $f is not well-formed XML"; fi; done

# (M) determinism, and --stable keeps the tier (path order is already stable)
if cmp -s "$TMP/map" "$TMP/map2"; then ok "(M) two runs byte-identical"; else fail "(M) non-deterministic"; fi
if grep -q '<inv listed="' "$TMP/stable"; then ok "(M2) --stable carries the tier"; else fail "(M2) --stable dropped the tier"; fi

# (N) the ranked rows are untouched (checklist 23): the same top-k under --no-inventory prints the identical <f>/<s>/<c>
# sequence the tiered map does, and nothing of the tier (element or legend clause)
rows_of(){ sed 's/<inv listed="[0-9].*<\/inv>//' "$1" | grep -oE '<f p="[^"]*"|<s t="[^"]*" n="[^"]*"[^>]*>(<c [^>]*/>)*' | tr '\n' ' '; }
run --top-k=3 --no-inventory >"$TMP/rowsonly"
run --top-k=3 --no-inventory --legend=full >"$TMP/rowsonly_full"
if ! grep -q '<inv listed="\|<!-- inv: ' "$TMP/rowsonly" "$TMP/rowsonly_full" && [ -n "$( rows_of "$TMP/map" )" ] && [ "$( rows_of "$TMP/map" )" = "$( rows_of "$TMP/rowsonly" )" ]; then
    ok "(N) ranked rows byte-identical to the tier-less twin"
else
    fail "(N) the tier changed the ranked rows (or the twin carries a tier)"
fi

# (O) important-last: the tier moves to the FRONT so the top-ranked rows keep the end position
run --top-k=3 --most-important-last >"$TMP/last"
if grep -q '"><inv listed="[0-9]*" unlisted="[0-9]*">.*</inv><f p="' "$TMP/last" && grep -q '</f></r>' "$TMP/last"; then ok "(O) --most-important-last: <inv> precedes the rows"; else fail "(O) --most-important-last: <inv> is not before the ranked rows"; fi

# (P) runaway guards, each at the boundary and one past it (generated corpora; top-k=1 shows one file). Past either
# guard the cut is RECOVERABLE (PROCESS rule 5): entries_next= / names_next= are argv on the same root that run and list
# what was cut — asserted by running them and finding a cut item in the answer.
gen_c(){ d="$1"; n="$2"; mkdir -p "$d/src"; i=0; while [ "$i" -lt "$n" ]; do printf 'int fn%d( void ) { return %d; }\n' "$i" "$i" >"$d/src/f$i.c"; i=$(( i + 1 )); done; }
gen_go(){ d="$1"; n="$2"; i=0; while [ "$i" -lt "$n" ]; do mkdir -p "$d/cmd/p$i"; printf 'package main\n\nfunc main() {}\n' >"$d/cmd/p$i/main.go"; i=$(( i + 1 )); done; }
gen_c "$TMP/c2001" 2001; gen_c "$TMP/c2002" 2002
gen_go "$TMP/g256" 256; gen_c "$TMP/g256" 2; gen_go "$TMP/g257" 257; gen_c "$TMP/g257" 2
"$BIN" "$TMP/c2001" --no-cache --top-k=1 >"$TMP/c2001.out" 2>/dev/null
"$BIN" "$TMP/c2002" --no-cache --top-k=1 >"$TMP/c2002.out" 2>/dev/null
"$BIN" "$TMP/c2002" --no-cache --top-k=1 --json >"$TMP/c2002.json" 2>/dev/null
"$BIN" "$TMP/g256" --no-cache --top-k=1 >"$TMP/g256.out" 2>/dev/null
"$BIN" "$TMP/g257" --no-cache --top-k=1 >"$TMP/g257.out" 2>/dev/null
"$BIN" "$TMP/g257" --no-cache --top-k=1 --json >"$TMP/g257.json" 2>/dev/null
NC1="$( grep -o '<ls p="src" n="[0-9]*" f="[^"]*"' "$TMP/c2001.out" | sed 's/.*f="//;s/"$//' | tr ',' '\n' | wc -l | tr -d ' ' )"
if [ "$NC1" = 2000 ] && ! grep -q 'names_capped=' "$TMP/c2001.out"; then ok "(P) 2000 unshown code files: all named, no names_capped="; else fail "(P) at the 2000-name ceiling: named=$NC1, $( grep -o 'names_capped="[0-9]*"' "$TMP/c2001.out" )"; fi
if grep -q '<inv listed="1" unlisted="2001" names_capped="1" names_total="2001" names_next="[^"]*">' "$TMP/c2002.out" && grep -q '<ls p="src" n="2001"/>' "$TMP/c2002.out"; then ok "(P) 2001 past the ceiling: the dir keeps n= only, names_capped=1 names_total=2001 names_next="; else fail "(P) past the ceiling: $( grep -o '<inv [^>]*>' "$TMP/c2002.out" ) $( grep -o '<ls p="src" n="[0-9]*"[^/]\{0,20\}' "$TMP/c2002.out" )"; fi
E256="$( grep -o '<entry p="' "$TMP/g256.out" | wc -l | tr -d ' ' )"; E257="$( grep -o '<entry p="' "$TMP/g257.out" | wc -l | tr -d ' ' )"
if [ "$E256" = 256 ] && ! grep -q 'entries_capped=\|entries_next=' "$TMP/g256.out"; then ok "(P) 256 entries: all shown, no entries_capped=/entries_next="; else fail "(P) 256 entries: shown=$E256 $( grep -o 'entries_total="[0-9]*"' "$TMP/g256.out" )"; fi
if [ "$E257" = 256 ] && grep -q 'entries_capped="1" entries_total="257" entries_next="' "$TMP/g257.out"; then ok "(P) 257 entries: 256 shown, entries_capped=1 entries_total=257 entries_next="; else fail "(P) 257 entries: shown=$E257 $( grep -o 'entries_total="[0-9]*"' "$TMP/g257.out" )"; fi
# (P2) each next= runs (rc=0, non-empty) on the same root and its answer carries an item the guard cut: the entry past
# the cap in path order (cmd/p99 sorts after the 256 kept), a file past the name ceiling (its basename)
xmlunesc(){ sed 's/&quot;/"/g;s/&apos;/'"'"'/g;s/&lt;/</g;s/&gt;/>/g;s/&amp;/\&/g'; }
CUTE="$( grep -o '<entry p="[^"]*"' "$TMP/g257.out" | sed 's/<entry p="//;s/"$//' | sort | tail -1 )"
LASTE="$( cd "$TMP/g257" && ls -d cmd/p*/main.go | sort | tail -1 )"
ENEXT="$( grep -o 'entries_next="[^"]*"' "$TMP/g257.out" | sed 's/^entries_next="//;s/"$//' | xmlunesc )"
if [ -n "$ENEXT" ] && [ "$LASTE" != "$CUTE" ]; then
    eval "\"\$BIN\" \"\$TMP/g257\" --no-cache $ENEXT" >"$TMP/enext.out" 2>"$TMP/enext.err"; rcE=$?
    if [ "$rcE" -eq 0 ] && [ -s "$TMP/enext.out" ] && grep -q "p=\"$LASTE:" "$TMP/enext.out"; then ok "(P2) entries_next [$ENEXT] runs and lists the cut entry $LASTE"; else fail "(P2) entries_next [$ENEXT]: rc=$rcE, cut entry $LASTE listed: $( grep -c "p=\"$LASTE:" "$TMP/enext.out" )"; fi
else
    fail "(P2) no entries_next= (or the cut entry $LASTE was shown)"
fi
NNEXT="$( grep -o 'names_next="[^"]*"' "$TMP/c2002.out" | sed 's/^names_next="//;s/"$//' | xmlunesc )"
if [ -n "$NNEXT" ]; then
    eval "\"\$BIN\" \"\$TMP/c2002\" --no-cache $NNEXT" >"$TMP/nnext.out" 2>"$TMP/nnext.err"; rcN=$?
    NLIST="$( grep -o '<file p="src/f[0-9]*\.c"' "$TMP/nnext.out" | sort -u | wc -l | tr -d ' ' )"
    if [ "$rcN" -eq 0 ] && [ "$NLIST" = 2002 ]; then ok "(P2) names_next [$NNEXT] runs and lists all 2002 files (the 2001 count-only names among them)"; else fail "(P2) names_next [$NNEXT]: rc=$rcN, files listed=$NLIST of 2002"; fi
else
    fail "(P2) no names_next= past the ceiling"
fi
# (P3) the JSON twin carries the same recovery argv
JEN="$( python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["inv"].get("entries_next",""))' "$TMP/g257.json" 2>/dev/null )"
JNN="$( python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["inv"].get("names_next",""))' "$TMP/c2002.json" 2>/dev/null )"
if [ -n "$JEN" ] && [ "$JEN" = "$ENEXT" ] && [ -n "$JNN" ] && [ "$JNN" = "$NNEXT" ]; then ok "(P3) JSON entries_next / names_next = XML"; else fail "(P3) JSON next: entries [$JEN] vs [$ENEXT], names [$JNN] vs [$NNEXT]"; fi

# (Q) an entry is claimed only by its language's OWN convention (fix round 1: a method or an uncalled script function
# named main was labelled a program entry). Ten near-misses, each must NOT be an entry: a Python / JS class method
# main, a Ruby singleton method main (each uncalled, then each called from module scope), a Python main with no
# __main__ guard and no caller, an uncalled exported TS main, a Bash main defined and never invoked, a Swift method main. Positive controls in the same run: a Bash script that runs
# `main "$@"`, a Python main under the __main__ guard, a C main.
Q="$TMP/langs"; mkdir -p "$Q/lib" "$Q/web" "$Q/bin" "$Q/pkg"
printf 'class Runner:\n    def main(self):\n        return 2\n' >"$Q/lib/runner.py"
printf 'class Job { main() { return 3 } }\nmodule.exports = Job\n' >"$Q/web/job.js"
printf 'module Foo\n  def self.main\n    1\n  end\nend\n' >"$Q/lib/foo.rb"
printf 'def helper():\n    return 1\n\ndef main():\n    return helper()\n' >"$Q/lib/unused_main.py"
printf 'export function main() { return 1 }\n' >"$Q/web/lib.ts"
printf 'main() { echo hi; }\n' >"$Q/lib/lib.sh"
# the same class members, now CALLED by their file's module scope: still methods, never the script's entry (Python
# indexes `def main(self)` as a Function scoped to its class, so the scope-call rule alone would claim it)
printf 'class Runner:\n    def main(self):\n        return 2\n\nRunner().main()\n' >"$Q/lib/runner_called.py"
printf 'class Job { main() { return 3 } }\nnew Job().main()\n' >"$Q/web/job_called.js"
printf 'class Tool\n  def self.main\n    1\n  end\nend\nTool.main\n' >"$Q/lib/tool_called.rb"
# a language whose entry convention is an ATTRIBUTE (#452): a method main is no claim, but @main on a new type is
printf 'class App {\n    func main() {}\n}\n' >"$Q/lib/App.swift"
# the entry's main also CONSTRUCTS the type and calls a method on it (#486 pt 2): the attribute is the claim,
# a reference must not veto the entry; run/go also pin main's own callees riding the row (#486 pt 3)
# a local `func main()` inside one of Tool's methods, declared BEFORE the entry's own main, is not the entry's callee (CodeRabbit 6149224310)
printf '@main\nstruct Tool {\n    static func helper() {\n        func main() { wrong() }\n        main()\n    }\n\n    static func main() {\n        run()\n        Tool().go()\n    }\n\n    func go() {}\n}\n\nfunc run() {}\n\nfunc wrong() {}\n' >"$Q/lib/Tool.swift"
# the same attribute on an EXTENSION (no `name:` field — no new type) must not claim an entry
printf 'struct S {}\n@main\nextension S {\n    func go() {}\n}\n' >"$Q/lib/Ext.swift"
# a second @main type (#486 pt 7): two entries is a Swift package's normal shape
printf '@main\nstruct Second {\n    static func main() {}\n}\n' >"$Q/lib/Second.swift"
# a @main type whose only main sits NESTED one type deeper (#486 pt 6): Inner's main, not Outer's —
# Outer is still the entry but carries no main callee row
printf '@main\nstruct Outer {\n    struct Inner {\n        static func main() { _ = Inner.self }\n    }\n}\n' >"$Q/lib/Outer.swift"
# another file constructs the entry type (#486 pt 2): the entry stays
printf 'let tool = Tool()\n_ = tool\n' >"$Q/lib/uses_tool.swift"
# a TEST-classified Swift file sorting before the entry files (#486 pt 1): --ignore-tests renumbers
# symbols, the entry fact must ride the renumbering or a wrong type gets named. `test_` prefix is the
# one language-neutral test-file convention (isTestPath); it sorts before bin/tool.py and every lib/ file
printf '@main\nstruct WrongOne {\n    static func main() {}\n}\n' >"$Q/bin/test_aaa.swift"
# a @main type under a test path: never an entry
mkdir -p "$Q/tests/swift"
printf '@main\nstruct TestApp {\n    static func main() {}\n}\n' >"$Q/tests/swift/TestApp.swift"
printf '#!/bin/sh\nwork() { echo w; }\nmain() { work; }\nmain "$@"\n' >"$Q/bin/run.sh"
printf 'def go():\n    return 1\n\ndef main():\n    return go()\n\nif __name__ == "__main__":\n    main()\n' >"$Q/bin/tool.py"
printf 'int step( void ) { return 0; }\nint main( void ) { return step(); }\n' >"$Q/prog.c"
i=0; while [ "$i" -lt 30 ]; do printf 'def g%d():\n    return %d\n' "$i" "$i" >"$Q/pkg/m$i.py"; i=$(( i + 1 )); done
"$BIN" "$Q" --no-cache --top-k=5 >"$TMP/langs.out" 2>/dev/null
QE="$( grep -o '<entry p="[^"]*" n="[^"]*"' "$TMP/langs.out" | sed 's/<entry p="\([^"]*\)" n="\([^"]*\)"/\1:\2/' | tr '\n' ' ' )"
for neg in lib/runner.py web/job.js lib/foo.rb lib/unused_main.py web/lib.ts lib/lib.sh lib/runner_called.py web/job_called.js lib/tool_called.rb lib/App.swift lib/Ext.swift bin/test_aaa.swift tests/swift/TestApp.swift; do
    if printf '%s' "$QE" | grep -q "$neg:"; then fail "(Q) $neg claimed as a program entry [$QE]"; else ok "(Q) $neg (a method main / an uncalled script main) is not an entry"; fi
done
if [ "$QE" = 'bin/run.sh:main bin/tool.py:main lib/Outer.swift:Outer lib/Second.swift:Second lib/Tool.swift:Tool prog.c:main ' ]; then ok "(Q) entries = a Bash main its script runs, a guarded Python main, two Swift @main types (one referenced, one nested-main), a C main"; else fail "(Q) positive controls: got [$QE] want [bin/run.sh:main bin/tool.py:main lib/Outer.swift:Outer lib/Second.swift:Second lib/Tool.swift:Tool prog.c:main ]"; fi
# the Tool row carries its static main AND what main itself calls (#486 pt 3), in XML
entryRowOf() { awk -v pat="<entry p=\"$1\" n=\"$2\">" 'index($0, pat) { s = $0; i = index(s, pat); t = substr(s, i); j = index(t, "</entry>"); print substr(t, 1, j + 7) }' "$TMP/langs.out"; }
TOOLROW="$( entryRowOf lib/Tool.swift Tool )"
if printf '%s' "$TOOLROW" | grep -q '<c n="main"/>' && printf '%s' "$TOOLROW" | grep -q '<c n="run"/>'; then ok "(Q) a @main entry's row carries its static main and main's own callees"; else fail "(Q) the Tool entry row lost main/run [$TOOLROW]"; fi
if [ -n "$TOOLROW" ] && ! printf '%s' "$TOOLROW" | grep -q '<c n="wrong"/>'; then ok "(Q) a local func main() inside a method is not the entry's callee (no wrong in Tool's row)"; else fail "(Q) Tool's row took a method's local main [$TOOLROW]"; fi
OUTERROW="$( entryRowOf lib/Outer.swift Outer )"
if [ -n "$OUTERROW" ] && ! printf '%s' "$OUTERROW" | grep -q '<c n='; then ok "(Q) a main nested one type deeper belongs to Inner: Outer's row carries no main (#486 pt 6)"; else fail "(Q) Outer's row wrongly carries a nested main [$OUTERROW]"; fi
# the same rows in JSON (#486 pt 3)
"$BIN" "$Q" --no-cache --top-k=5 --json >"$TMP/langs.json" 2>/dev/null
if grep -q '"p":"lib/Tool.swift","n":"Tool"' "$TMP/langs.json" 2>/dev/null; then ok "(Q) the JSON inventory carries the @main entry"; else fail "(Q) the JSON inventory lost the Tool entry"; fi
# the Tool entry object only: from its "p" up to the `]}` closing its callee array. The JSON writes no line break and
# prog.c:main follows Tool, so a fixed 400-byte window could reach that entry's "n":"main" (CodeRabbit 6149224310)
JSONTOOL="$( awk 'index($0, "\"p\":\"lib/Tool.swift\",\"n\":\"Tool\"") { s = $0; i = index(s, "\"p\":\"lib/Tool.swift\",\"n\":\"Tool\""); t = substr(s, i); j = index(t, "]}"); print (j ? substr(t, 1, j + 1) : "") }' "$TMP/langs.json" )"
if printf '%s' "$JSONTOOL" | grep -q '"n":"main"' && printf '%s' "$JSONTOOL" | grep -q '"n":"run"' && ! printf '%s' "$JSONTOOL" | grep -q '"n":"wrong"'; then ok "(Q) the JSON entry row carries main and its callees too (no method-local main's)"; else fail "(Q) the JSON Tool row lost main/run or took wrong [$JSONTOOL]"; fi
# --ignore-tests renumbers symbols: the entry fact must ride the remap or a wrong type gets named (#486 pt 1)
"$BIN" "$Q" --ignore-tests --no-cache --top-k=5 >"$TMP/igt.out" 2>/dev/null
QI="$( grep -o '<entry p="[^"]*" n="[^"]*"' "$TMP/igt.out" | sed 's/<entry p="\([^"]*\)" n="\([^"]*\)"/\1:\2/' | tr '\n' ' ' )"
if [ "$QI" = 'bin/run.sh:main bin/tool.py:main lib/Outer.swift:Outer lib/Second.swift:Second lib/Tool.swift:Tool prog.c:main ' ]; then ok "(Q) --ignore-tests renumbering keeps every @main entry on its own type"; else fail "(Q) --ignore-tests named a wrong entry [$QI]"; fi
# A WARM run reads IngestResult back from the snapshot (warmsnap_model.h), and entryDeclTypes lives only there: a
# snapshot that dropped it would serve a map with no @main entry. Age the tree past the racy slack, record, then
# demand call 2 is served (model=loaded — else the arm proves nothing) and names the cold run's entries.
QW="$TMP/qwarm"; mkdir -p "$QW/tmpdir"
sleep 3
for k in 1 2; do
    TMPDIR="$QW/tmpdir" XDG_CACHE_HOME="$QW/xdg" RIPWIRE_SNAPSHOT_STATS=1 "$BIN" "$Q" --cache="$QW/c.bin" --top-k=5 >"$QW/out.$k" 2>"$QW/err.$k"
done
QWS="$( grep '^ripwire: snapshot-stats ' "$QW/err.2" )"
QW2="$( grep -o '<entry p="[^"]*" n="[^"]*"' "$QW/out.2" | sed 's/<entry p="\([^"]*\)" n="\([^"]*\)"/\1:\2/' | tr '\n' ' ' )"
if printf '%s' "$QWS" | grep -q 'model=loaded'; then ok "(Q) premise: the second cached run loaded the model from the warm snapshot"
else fail "(Q) premise: the second cached run did not load a warm snapshot [$QWS] — the warm arm below proves nothing"; fi
if [ "$QW2" = "$QE" ]; then ok "(Q) a warm-snapshot run names the same entries as a cold one, every @main type included"
else fail "(Q) the warm-snapshot run's entries [$QW2] differ from the cold run's [$QE]"; fi

# (R) bench/example siblings roll up like examples/: benchmark/ (grpc-go's benchmark mains), Go's _examples/ and
# _example/, e2e/ — no entry claimed, a count-only <ls> row. integration/ and testing/ stay named (real package names,
# stated in mapinventory.h): their main is judged by the entry rule. Control: cmd/app/main.go stays an entry.
R="$TMP/sibs"
for d in benchmark _examples/hello _example/hi e2e integration cmd/app; do mkdir -p "$R/$d"; printf 'package main\n\nfunc helperX() {}\n\nfunc main() { helperX() }\n' >"$R/$d/main.go"; done
i=0; mkdir -p "$R/pkg"; while [ "$i" -lt 30 ]; do printf 'package pkg\n\nfunc G%d() int { return %d }\n' "$i" "$i" >"$R/pkg/m$i.go"; i=$(( i + 1 )); done
"$BIN" "$R" --no-cache --top-k=5 >"$TMP/sibs.out" 2>/dev/null
for d in benchmark _examples _example e2e; do
    if grep -q "<entry p=\"$d/" "$TMP/sibs.out"; then fail "(R) a main under $d/ claimed as an entry"; else ok "(R) no entry under $d/"; fi
    if grep -q "<ls p=\"$d\" n=\"1\"/>" "$TMP/sibs.out"; then ok "(R) $d/ rolls up count-only"; else fail "(R) $d/ is not a count-only <ls> row: $( grep -o "<ls p=\"$d[^>]*>" "$TMP/sibs.out" )"; fi
done
if grep -q '<entry p="cmd/app/main.go" n="main">' "$TMP/sibs.out" && grep -q '<entry p="integration/main.go" n="main">' "$TMP/sibs.out"; then ok "(R) controls: cmd/app and integration/ mains stay entries"; else fail "(R) controls: $( grep -o '<entry p="[^"]*"' "$TMP/sibs.out" | tr '\n' ' ' )"; fi

echo "mapinventorycheck: $FAILED failure(s)"
[ "$FAILED" -eq 0 ]
