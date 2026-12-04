#!/usr/bin/env bash
# tscorebumpcheck.sh — the tree-sitter CORE pin: three records agree, every grammar loads, and the linked
# runtime is the one the pin names.
#
# Why this gate exists. The core runtime (third_party/deps/tree_sitter) is the one dependency every parse
# and every structural query goes through, and it is recorded in three places that a bump has to move
# together: the provenance GIT_TAG in CMakeLists.txt, the THIRD_PARTY.md row, and the vendored tree's own
# CMakeLists.txt `VERSION`. test/dependencypincheck.sh checks that each pin is a 40-hex commit and that
# nothing is fetched; nothing checked that the three name the SAME release, or that a grammar generated
# for a newer ABI than the core accepts would be noticed before it silently stopped parsing
# (ts_parser_set_language returns false and the file is simply never indexed).
#
# Arms:
#   A  pin agreement — CMakeLists.txt's `GIT_TAG <sha>  # vX.Y.Z`, THIRD_PARTY.md's `deps/tree_sitter`
#      row (version and sha) and third_party/deps/tree_sitter/CMakeLists.txt's `VERSION "X.Y.Z"` name
#      one release and one commit.
#   B  ABI band — every vendored grammar's `#define LANGUAGE_VERSION` lies inside the vendored api.h's
#      [TREE_SITTER_MIN_COMPATIBLE_LANGUAGE_VERSION, TREE_SITTER_LANGUAGE_VERSION]. Static, so it holds
#      for a grammar no fixture happens to exercise. The population is every parser.c under
#      third_party/deps/, never a hand-kept list.
#   C  the linked runtime is at least v0.27 — a BEHAVIOURAL witness, because a version string proves
#      what was recorded, not what was linked (the mixed-binary class in CLAUDE.md). Up to v0.26.9,
#      ts_language_symbol_for_name compared a named node kind to "ERROR" over the QUERY's length only,
#      so any prefix of it — `(E)`, `(ERRO)` — compiled as the ERROR node: a mistyped kind in --match
#      answered with every ERROR node in the tree at exit 0, a wrong answer that looks like a result.
#      v0.27 compares lengths first. C0 is the control (the fixture really holds an ERROR node and the
#      true spelling still matches it); C1 asserts the prefix is REFUSED, by ripwire's own
#      "compiled for no grammar" refusal, with no <m> row. Red on any binary linked against <= v0.26.9
#      (measured on 89c597dd4: four <m> rows on this gate's own fixture).
#   D  the one query shape v0.27 re-read — `[...]* .` (a quantified step, then an anchor). From v0.27 the
#      anchor is vacuous when the step matched zero times and is not itself anchored, so Clojure's
#      `(list_lit [(comment) …]* . value: (sym_lit …)) @reference.call` captured EVERY symbolic child:
#      each argument of `(assoc m :c 3)` became a call of `m` in a file with no ERROR node (found on
#      the one .clj file in a 17,980-file corpus; measured on the v0.27.2 core before the query was
#      anchored: --uses=m count="2"). D0 is the control (a real call of a defined head is still a use);
#      D1 asserts an argument is not a call; D2 is the static family audit — every `* .` / `? .` in
#      queries/**/*.scm has an anchor in front of the quantified step, so the next grammar's query
#      cannot reintroduce the shape unnoticed.
#
# What this gate does NOT prove: that a bump left extraction unchanged. That is a pre/post comparison of
# two binaries over real corpora and belongs to the bump's own evidence; error recovery is upstream's to
# change, and when it moves, files with ERROR nodes extract differently and kParserVer must move with the
# pin (0.26.9 -> 0.27.2: four such files in envoy, none in restic or django).
#
# Usage:  bash test/tscorebumpcheck.sh [path/to/ripwire]      (or RIPWIRE_BIN=…)
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
echo "tscorebumpcheck: BIN=$BIN"
CMAKE="$ROOT/CMakeLists.txt"
THIRD="$ROOT/THIRD_PARTY.md"
CORE="$ROOT/third_party/deps/tree_sitter"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT

# ── A: the three pin records name one release and one commit ─────────────────────────────────────────
cmLine="$( sed -n '/^FetchContent_Declare(tree_sitter$/,/^FetchContent_MakeAvailable(tree_sitter)$/p' "$CMAKE" | grep -E '^[[:space:]]*GIT_TAG' )"
cmSha="$( printf '%s\n' "$cmLine" | sed -nE 's/^[[:space:]]*GIT_TAG[[:space:]]+([0-9a-f]{40}).*/\1/p' )"
cmVer="$( printf '%s\n' "$cmLine" | sed -nE 's/.*#[[:space:]]*v([0-9]+\.[0-9]+\.[0-9]+)[[:space:]]*$/\1/p' )"
tpRow="$( grep -E '^\| `deps/tree_sitter` \|' "$THIRD" )"
tpSha="$( printf '%s\n' "$tpRow" | grep -oE '[0-9a-f]{40}' | head -n 1 )"
tpVer="$( printf '%s\n' "$tpRow" | sed -nE 's/.*core runtime, v([0-9]+\.[0-9]+\.[0-9]+)\).*/\1/p' )"
vdVer="$( sed -nE 's/^[[:space:]]*VERSION "([0-9]+\.[0-9]+\.[0-9]+)".*/\1/p' "$CORE/CMakeLists.txt" | head -n 1 )"
if [ -n "$cmSha" ] && [ -n "$cmVer" ] && [ -n "$tpSha" ] && [ -n "$tpVer" ] && [ -n "$vdVer" ]; then
    ok "A  all five pin fields were read (CMake sha+version, THIRD_PARTY sha+version, vendored VERSION)"
else
    no "A  a pin field could not be read — CMake sha='$cmSha' ver='$cmVer', THIRD_PARTY sha='$tpSha' ver='$tpVer', vendored ver='$vdVer' (an unread field would make the comparisons below pass on two empty strings)"
fi
if [ -n "$cmSha" ] && [ "$cmSha" = "$tpSha" ]; then
    ok "A  CMakeLists.txt and THIRD_PARTY.md record the same core commit ($cmSha)"
else
    no "A  core commit disagrees: CMakeLists.txt '$cmSha' vs THIRD_PARTY.md '$tpSha'"
fi
if [ -n "$cmVer" ] && [ "$cmVer" = "$tpVer" ] && [ "$cmVer" = "$vdVer" ]; then
    ok "A  CMakeLists.txt, THIRD_PARTY.md and the vendored tree name the same release (v$cmVer)"
else
    no "A  core release disagrees: CMakeLists.txt 'v$cmVer', THIRD_PARTY.md 'v$tpVer', vendored tree 'v$vdVer' — a bump moved one record and not the others"
fi

# ── B: every vendored grammar's ABI is inside the vendored core's accepted band ──────────────────────
API="$CORE/lib/include/tree_sitter/api.h"
abiMax="$( sed -nE 's/^#define TREE_SITTER_LANGUAGE_VERSION ([0-9]+).*/\1/p' "$API" )"
abiMin="$( sed -nE 's/^#define TREE_SITTER_MIN_COMPATIBLE_LANGUAGE_VERSION ([0-9]+).*/\1/p' "$API" )"
if [ -n "$abiMin" ] && [ -n "$abiMax" ] && [ "$abiMin" -le "$abiMax" ]; then
    ok "B  vendored api.h accepts grammar ABI [$abiMin, $abiMax]"
else
    no "B  could not read the ABI band from $API (min='$abiMin' max='$abiMax')"
    abiMin=0; abiMax=0
fi
nParsers=0; outOfBand=""
while IFS= read -r p; do
    nParsers=$(( nParsers + 1 ))
    v="$( sed -nE 's/^#define LANGUAGE_VERSION ([0-9]+).*/\1/p' "$p" | head -n 1 )"
    if [ -z "$v" ] || [ "$v" -lt "$abiMin" ] || [ "$v" -gt "$abiMax" ]; then
        outOfBand="$outOfBand${p#"$ROOT"/} (LANGUAGE_VERSION='${v}')
"
    fi
done < <( find "$ROOT/third_party/deps" -name parser.c -not -path "$CORE/*" | LC_ALL=C sort )
if [ "$nParsers" -ge 20 ]; then
    ok "B  $nParsers generated parser.c files found under third_party/deps (the population, not a list)"
else
    no "B  only $nParsers parser.c files found under third_party/deps — the band check would pass over an empty set"
fi
if [ -z "$outOfBand" ]; then
    ok "B  every grammar's LANGUAGE_VERSION is inside [$abiMin, $abiMax]"
else
    no "B  grammar ABI outside the core's band [$abiMin, $abiMax] — ts_parser_set_language would refuse it and its files would silently never parse:"
    printf '%s' "$outOfBand" | sed 's/^/          /'
fi

# ── C: the LINKED runtime is >= v0.27 (the ERROR-prefix node-kind fix) ────────────────────────────────
mkdir -p "$TMP/c"
printf 'int weirdErrorFn( int x )\n{\n    @@@ x garbage !!! more\n    return x + 1;\n}\nint after( int y ) { return weirdErrorFn( y ); }\n' > "$TMP/c/weird.c"
cd "$TMP" || exit 2
"$BIN" c --no-cache --match='(ERROR) @e' > "$TMP/c0.out" 2> "$TMP/c0.err"; rc0=$?
if [ "$rc0" -eq 0 ] && grep -q '<m p="weird.c:' "$TMP/c0.out"; then
    ok "C0 control: --match='(ERROR) @e' still compiles and finds the fixture's ERROR node"
else
    no "C0 control failed (rc=$rc0): the fixture holds no ERROR node the true spelling finds, so C1 would pass by finding nothing"
    sed 's/^/          /' "$TMP/c0.err" | head -n 5
fi
"$BIN" c --no-cache --match='(ERRO) @e' > "$TMP/c1.out" 2> "$TMP/c1.err"; rc1=$?
if grep -q '<m p=' "$TMP/c1.out"; then
    no "C1 --match='(ERRO) @e' matched $( grep -o '<m p=' "$TMP/c1.out" | wc -l | tr -d ' ' ) node(s): a PREFIX of ERROR compiled as the ERROR node — the linked tree-sitter runtime predates v0.27 (ts_language_symbol_for_name), whatever the pin records say"
elif [ "$rc1" -ne 0 ] && grep -q 'compiled for no grammar' "$TMP/c1.err"; then
    ok "C1 --match='(ERRO) @e' is refused (rc=$rc1, \"compiled for no grammar\") — a prefix of ERROR is no longer the ERROR node"
else
    no "C1 --match='(ERRO) @e' neither matched nor produced the no-grammar refusal (rc=$rc1) — the witness no longer measures what it was written for:"
    sed 's/^/          /' "$TMP/c1.err" | head -n 5
fi

# ── D: a quantified step followed by an anchor is itself anchored ───────────────────────────────────
mkdir -p "$TMP/d"
printf '(defn helper [x] x)\n(def m {:a 1})\n(assoc m :c 3)\n(helper m)\n' > "$TMP/d/args.clj"
"$BIN" d --no-cache --uses=helper > "$TMP/d0.out" 2>/dev/null
if grep -q '<u role="call" p="args.clj:4"' "$TMP/d0.out"; then
    ok "D0 control: (helper m) is a call use of helper at args.clj:4"
else
    no "D0 control failed: the head of (helper m) is not reported as a call of helper, so D1 would pass on a query that captures nothing"
fi
"$BIN" d --no-cache --uses=m > "$TMP/d1.out" 2>/dev/null
if ! grep -q '<def [^>]*p="args.clj:2"' "$TMP/d1.out"; then
    no "D1 --uses=m did not find the definition of m at args.clj:2 — the fixture no longer defines what the arm asks about"
elif grep -q '<u role="call"' "$TMP/d1.out"; then
    no "D1 an ARGUMENT is reported as a call: --uses=m lists $( grep -o '<u role="call"' "$TMP/d1.out" | wc -l | tr -d ' ' ) call site(s) for m in (assoc m :c 3) / (helper m) — an unanchored \`[...]* .\` in queries/clojure/tags.scm under tree-sitter >= v0.27"
else
    ok "D1 m, passed as an argument on two lines, has no call use"
fi
shapeHits="$( python3 - "$ROOT/queries" <<'PYEOF'
import glob, os, re, sys
bad = []
for p in sorted( glob.glob( os.path.join( sys.argv[1], '**', '*.scm' ), recursive=True ) ):
    src = re.sub( r';[^\n]*', '', open( p, encoding='utf-8' ).read() )
    # a quantified step followed by an anchor: `)* .`, `]* .`, `)? .`, `]? .`
    for m in re.finditer( r'[\])][*?]\s*\.(?=\s)', src ):
        # walk back over the balanced step the quantifier belongs to
        close = m.start(); depth = 0; i = close
        while i >= 0:
            c = src[i]
            if c in ')]': depth += 1
            elif c in '([':
                depth -= 1
                if depth == 0: break
            i -= 1
        before = src[:i].rstrip()
        if not before.endswith( '.' ):
            bad.append( '%s:%d' % ( os.path.relpath( p, sys.argv[1] ), src.count( '\n', 0, m.start() ) + 1 ) )
print( '\n'.join( bad ) )
PYEOF
)"
nScm="$( find "$ROOT/queries" -name '*.scm' | wc -l | tr -d ' ' )"
if [ "$nScm" -lt 20 ]; then
    no "D2 only $nScm .scm files under queries/ — the family audit would pass over an empty set"
elif [ -z "$shapeHits" ]; then
    ok "D2 no unanchored quantified-step-then-anchor in $nScm query files"
else
    no "D2 a quantified step followed by \`.\` has no anchor in front of it (vacuous under tree-sitter >= v0.27 when the step matches zero times):"
    printf '%s\n' "$shapeHits" | sed 's/^/          queries\//'
fi

if [ "$fail" -eq 0 ]; then
    echo "tscorebumpcheck: PASS"
else
    echo "tscorebumpcheck: FAIL"
fi
exit "$fail"
