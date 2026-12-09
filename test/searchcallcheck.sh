#!/usr/bin/env bash
# searchcallcheck.sh — every ordered search in src/ goes through the house family in src/infra/sortutil.h
# (rw::sortutil::lowerBound / upperBound / equalRange / binarySearch: branchless for integer keys, std's bisection
# for text and structs, svLess for text under the default comparator). No std::lower_bound / upper_bound /
# equal_range / binary_search, plain or std::ranges::, anywhere in src/ outside sortutil.h — called, named as a
# function object, or pulled in by a using-declaration. A mention inside a // comment is not code and is not counted.
# VENDORED: src/infra/timsort.hpp (gfx::timsort) is exempt — it stays upstream's text plus its recorded LOCAL PATCH,
# test/timsortcheck.sh compiles it standalone, and it has no call site in src/ (timsortcheck arm I).
#
# PLANTED CONTROLS run first, through the same scanner: a fixture tree with one violation of each spelling must be
# flagged on exactly those lines, and a comment mention and a sortutil.h body must not be. A scanner that flags
# nothing (or everything) fails here before its verdict on src/ is believed.
#
# NON-VACUITY: the scan must read > 0 source files and find > 0 house-family call sites in src/ (the family is in use,
# so a scan that sees none is reading the wrong tree).
#
# Usage: bash test/searchcallcheck.sh [ROOT]

set -u
ROOT="${1:-$( cd "$( dirname "$0" )/.." && pwd )}"
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT

# scan DIR — prints FILE:LINE:TEXT for every violation; the last line is "scanned=N house=M"
scan()
{
    python3 - "$1" <<'PY'
import os, re, sys
root = sys.argv[1]
bad = re.compile(r'\bstd::(?:ranges::)?(?:binary_search|lower_bound|upper_bound|equal_range)\b')
house = re.compile(r'\b(?:lowerBound|upperBound|equalRange|binarySearch)\s*\(')
strlit = re.compile(r'"(?:[^"\\\n]|\\.)*"')
chrlit = re.compile(r"\x27(?:[^\x27\\\n]|\\.)\x27")   # one character or one escape, so a double quote in a character literal opens no string (CodeRabbit #1013)
scanned = 0
uses = 0
for d, dirs, files in os.walk(root):
    dirs.sort()
    for f in sorted(files):
        if not f.endswith(('.h', '.hpp', '.cpp', '.cc', '.inl')):
            continue
        p = os.path.join(d, f)
        rel = os.path.relpath(p, root)
        scanned += 1
        for n, line in enumerate(open(p, encoding='utf-8', errors='replace'), 1):
            # a string literal names a function, it does not call one (a loop-reader table spelling "std::lower_bound"):
            # its contents are blanked BEFORE the comment cut, so a "//" inside a literal cannot hide the code after it
            code = strlit.sub('""', chrlit.sub('0', line)).split('//', 1)[0]
            if rel.replace(os.sep, '/').endswith(('infra/sortutil.h', 'infra/timsort.hpp')):
                continue
            uses += len(house.findall(code))   # adopters only: the family's own definitions are no use of it (CodeRabbit #984)
            if bad.search(code):
                print(f'{rel}:{n}:{line.strip()[:160]}')
print(f'scanned={scanned} house={uses}')
PY
}

# ── planted controls ──
mkdir -p "$WORK/ctl/infra"
cat > "$WORK/ctl/a.h" <<'EOF'
auto a = std::lower_bound( v.begin(), v.end(), k );
auto b = std::ranges::binary_search ( v, k );
using std::upper_bound;
auto c = std::ranges::equal_range;
// std::lower_bound( mentioned in a comment only )
static const char* kTable[] = { "std::lower_bound", "std::equal_range" };   // names in a table, not calls
auto d = rw::sortutil::lowerBound( v, k );
EOF
# line 8: a call after a character literal that holds a double quote (written with printf: the quote pair stays balanced here)
printf "if( ch == '\"' ) { auto e = std::lower_bound( v.begin(), v.end(), k ); log( \"x\" ); }\n" >> "$WORK/ctl/a.h"
cat > "$WORK/ctl/infra/sortutil.h" <<'EOF'
auto e = std::lower_bound( v.begin(), v.end(), k );
EOF
CTL="$( scan "$WORK/ctl" )"
CTL_HITS="$( printf '%s\n' "$CTL" | grep -c '^a\.h:' )"
CTL_LINES="$( printf '%s\n' "$CTL" | grep '^a\.h:' | cut -d: -f2 | tr '\n' ' ' )"
if [ "$CTL_HITS" -ne 5 ] || [ "$CTL_LINES" != "1 2 3 4 8 " ] || printf '%s\n' "$CTL" | grep -q 'sortutil'; then
    echo "searchcallcheck: FAIL — planted controls: expected a.h lines 1-4 and 8 flagged and sortutil.h/comment exempt, got:"
    printf '%s\n' "$CTL" | sed 's/^/    /'
    exit 1
fi
echo "  PASS  planted controls: 5/5 spellings flagged (call, ranges call, using-declaration, function object, a call after a character literal holding a double quote); comment, string-literal table + sortutil.h exempt"
# non-vacuity control: a tree holding only the implementation header (its definitions and forwarding calls) has NO adopter
mkdir -p "$WORK/ctl-impl/infra"
cat > "$WORK/ctl-impl/infra/sortutil.h" <<'IMPL'
inline auto lowerBound( auto& v, auto& k ) { return std::ranges::lower_bound( v, k ); }
inline bool binarySearch( auto& v, auto& k ) { return lowerBound( v, k ) != v.end(); }
IMPL
IMPL_HOUSE="$( scan "$WORK/ctl-impl" | tail -1 | sed -E 's/.*house=([0-9]+)/\1/' )"
CTL_HOUSE="$( printf '%s\n' "$CTL" | tail -1 | sed -E 's/.*house=([0-9]+)/\1/' )"
if [ "$IMPL_HOUSE" != 0 ] || [ "$CTL_HOUSE" != 1 ]; then
    echo "searchcallcheck: FAIL — adoption count: the implementation header alone counted house=$IMPL_HOUSE (want 0); the planted adopter tree house=$CTL_HOUSE (want 1)"
    exit 1
fi
echo "  PASS  adoption count: the implementation header alone is house=0, one planted adopter is house=1"

# ── the tree ──
OUT="$( scan "$ROOT/src" )"
SUMMARY="$( printf '%s\n' "$OUT" | tail -1 )"
HITS="$( printf '%s\n' "$OUT" | sed '$d' )"
SCANNED="$( printf '%s\n' "$SUMMARY" | sed -E 's/scanned=([0-9]+).*/\1/' )"
HOUSE="$( printf '%s\n' "$SUMMARY" | sed -E 's/.*house=([0-9]+)/\1/' )"
if [ -n "$HITS" ]; then
    echo "searchcallcheck: FAIL — std ordered search outside src/infra/sortutil.h (use rw::sortutil::lowerBound / upperBound / equalRange / binarySearch):"
    printf '%s\n' "$HITS" | sed 's/^/    src\//'
    exit 1
fi
if [ "$SCANNED" -eq 0 ] || [ "$HOUSE" -eq 0 ]; then
    echo "searchcallcheck: FAIL — non-vacuity: scanned=$SCANNED house-family call sites=$HOUSE under $ROOT/src"
    exit 1
fi
echo "  PASS  src/: $SCANNED files, 0 std ordered-search sites, $HOUSE house-family call sites"
echo "searchcallcheck: PASS"
