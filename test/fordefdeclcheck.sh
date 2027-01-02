#!/usr/bin/env bash
# fordefdeclcheck.sh — DEFINITION INHERITS DECLARATION on the routed --for lens (src/fordefdecl.h applyDefinitionInheritsDeclaration).
#
# THE CONTRACT THIS PINS ([P] arms are RED with the pass off, RIPWIRE_DEFDECL=0, which is the pre-change behavior; [G] arms are
# negatives that must hold either way):
#
#   TRIGGER  a prose (subtoken+body) --for task whose words hit a function DECLARATION in a C-family header (the doc comment lives
#            there) while the out-of-line DEFINITION sits in the header's twin source file with a bare body.
#   TWIN     a header (.h .hpp .hh .hxx .cuh) and a source (.c .cc .cpp .cxx .c++ .cu .m .mm .C) with the same stem whose directories
#            share the longest trailing run of components among the header's same-stem sources, with a unique winner; test paths
#            take no part (they neither pair nor break a tie).
#   WHAT     a function/method definition in the source takes max( own score, the score of its twin header's same-name declaration )
#            and sits immediately ABOVE that declaration — below every row that outscored the declaration. The header row keeps
#            its own score. The --for header says how many definitions it raised.
#   NOT      a header with no twin, an ambiguous twin, a test file, the name-exact route and every non-C-family tree are unchanged.
#
# Arms (fixture created at runtime in a temp dir):
#   A1 [P] the mechanism alone (RIPWIRE_NO_FILE_PRIOR=1, so no later pass rescales a file): Widget.cpp's Widget::rebuildAtlas (rank 10
#          off) sits directly above its declaration in Widget.hpp with the declaration's score; Dup.hpp's declaration, which outscored
#          Widget.hpp's, stays row 1
#   A1d [P] the shipped default (the file-evidence prior then weighs each file by its own evidence): the definition lands next to its
#          declaration (directly above or below it), Dup.hpp stays row 1
#   A2 [P] Widget.cpp's Widget::count is raised from 0 by its declaration's LEXICAL score, and ends ABOVE its declaration: the
#          class-member ladder (forinfile.h), which runs later, lifts a member that owns a body — the out-of-line definition in the
#          type's partner file — and never the header declaration (sprint073 round 3; it lifted the header row before that fix)
#   A3 [P] the --for header carries the "[definition-declaration lift: raised 2 symbols in 1 source file" note; absent off
#   B1 [G] every row the pass did not raise keeps its relative order and its score
#   B2 [G] a header with no twin (Lonely.hpp; its definition lives in Evictor.cpp): the definition's score is unchanged
#   B3 [G] an ambiguous twin (Dup.hpp, with src/a/Dup.cpp and src/b/Dup.cpp equally close): neither definition is raised
#   B4 [G] a test file's definition (tests/gadget/Widget.cpp rebuildAtlas) is never raised, and it does not break the src twin's tie
#   B5 [G] the name-exact route (--for=rebuildAtlas) is byte-identical with the pass on and off
#   B6 [G] non-C-family trees are byte-identical with the pass on and off: a TypeScript .d.ts/.js pair and a Python .pyi/.py pair
#   X1 [G] determinism   X2 [G] xmllint well-formed (when xmllint exists)
#
# Usage:  bash test/fordefdeclcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/fordefdeclcheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
unset RIPWIRE_DEFDECL
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" fordefdeclcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
echo "fordefdeclcheck: BIN=$BIN"

python3 - "$TMP" <<'PY' || { echo "fixture generator failed"; exit 2; }
import os, sys
d = sys.argv[1]
def w( p, s ):
    p = os.path.join( d, p ); os.makedirs( os.path.dirname( p ), exist_ok = True ); open( p, "w" ).write( s )
# ---- cpp/: the twin pair, a same-stem source farther away, a same-stem TEST source as close as the twin, distractors, a header
#      with no twin and an ambiguous header
w( "cpp/include/gadget/Widget.hpp", '''#pragma once
namespace gd
{
class Widget
{
public:
    /// Rebuild the glyph atlas after the glyph cache was evicted: the atlas pages are compacted and every glyph
    /// rectangle is packed again into the rebuilt atlas texture.
    void rebuildAtlas( int pages );
    /// The number of widgets.
    int count() const;
};
}
''' )
w( "cpp/src/gadget/Widget.cpp", '''#include <gadget/Widget.hpp>
namespace gd
{
void Widget::rebuildAtlas( int pages )
{
    int p = pages + 1;
    (void)p;
}
int Widget::count() const
{
    return 0;
}
}
''' )
w( "cpp/tools/legacy/Widget.cpp", '''// legacy tool
int legacyMain( int argc )
{
    return argc;
}
''' )
w( "cpp/tests/gadget/Widget.cpp", '''#include <gadget/Widget.hpp>
void rebuildAtlas( int pages )
{
    int q = pages;
    (void)q;
}
''' )
w( "cpp/src/gadget/AtlasBuilder.cpp", '''/// Rebuild the glyph atlas texture: evicted glyph cache entries are packed again, atlas pages compacted, the
/// rebuilt atlas texture uploaded. Rebuild glyph atlas pages after the glyph cache was evicted.
void rebuildGlyphAtlasTexture( int glyphCacheEvicted )
{
    int atlas = glyphCacheEvicted;
    (void)atlas;
}
''' )
for i in range( 1, 7 ):
    w( f"cpp/src/gadget/Pack{i}.cpp", f'''/// Pack one glyph rectangle into the atlas page {i}.
int packGlyphRect{i}( int glyph )
{{
    return glyph + {i};
}}
''' )
w( "cpp/include/gadget/Lonely.hpp", '''#pragma once
/// Evict the glyph cache so that the glyph atlas is rebuilt and its pages compacted.
void evictGlyphCache();
''' )
w( "cpp/src/gadget/Evictor.cpp", '''void evictGlyphCache()
{
    int n = 0;
    (void)n;
}
''' )
w( "cpp/include/gadget/Dup.hpp", '''#pragma once
/// Compact the glyph atlas pages after the glyph cache was evicted and the atlas rebuilt.
void compactAtlasPages();
''' )
for sub, v in ( ( "a", 1 ), ( "b", 2 ) ):
    w( f"cpp/src/{sub}/Dup.cpp", f'''void compactAtlasPages()
{{
    int {sub} = {v};
    (void){sub};
}}
''' )
# ---- ts/ and py/: the declaration/implementation pairs other languages have (non-C-family: the pass must not see them)
w( "ts/types/widget.d.ts", '''/** Rebuild the glyph atlas after the glyph cache was evicted and compact the atlas pages. */
export declare function rebuildAtlas(pages: number): void;
''' )
w( "ts/src/widget.js", '''export function rebuildAtlas(pages) {
  const p = pages + 1;
  return p;
}
''' )
w( "ts/package.json", '{ "name": "widget", "types": "types/widget.d.ts" }\n' )
w( "py/widget.pyi", '''def rebuild_atlas(pages: int) -> None:
    """Rebuild the glyph atlas after the glyph cache was evicted and compact the atlas pages."""
''' )
w( "py/widget.py", '''def rebuild_atlas(pages):
    p = pages + 1
    return p
''' )
PY

Q="Rebuild the glyph atlas after the glyph cache was evicted and compact the atlas pages"
# cands TREE [ENV...]: "id|path|score" per candidate row, rank order
cands(){ local tree="$1"; shift; env "$@" "$BIN" "$TMP/$tree" --for="$Q" --format=candidates --top-k=40 --no-cache 2>/dev/null \
         | grep -o '<cand [^>]*>' | sed 's/.* s="\([^"]*\)".* id="\([^"]*\)".* p="\([^"]*\)".*/\2|\3|\1/'; }
ON="$( cands cpp )"
OFF="$( cands cpp RIPWIRE_DEFDECL=0 )"
[ -n "$ON" ] && [ -n "$OFF" ] || no "no candidate rows (on: $( wc -l <<<"$ON" ), off: $( wc -l <<<"$OFF" ))"
rank(){ grep -n -F "$2" <<<"$1" | head -1 | cut -d: -f1; }   # rank LIST "id|path|": 1-based row of the first match
score(){ grep -F "$2" <<<"$1" | head -1 | cut -d'|' -f3; }
DEF="src/gadget/Widget.cpp::Widget::rebuildAtlas|src/gadget/Widget.cpp|"
DECL="include/gadget/Widget.hpp::Widget::rebuildAtlas|include/gadget/Widget.hpp|"
CDEF="src/gadget/Widget.cpp::Widget::count|src/gadget/Widget.cpp|"
CDECL="include/gadget/Widget.hpp::Widget::count|include/gadget/Widget.hpp|"
TOP="compactAtlasPages|include/gadget/Dup.hpp|"

ON1="$( cands cpp RIPWIRE_NO_FILE_PRIOR=1 )"; OFF1="$( cands cpp RIPWIRE_NO_FILE_PRIOR=1 RIPWIRE_DEFDECL=0 )"
# A1 [P] the mechanism alone
rd_off="$( rank "$OFF1" "$DEF" )"; rh_off="$( rank "$OFF1" "$DECL" )"; rd_on="$( rank "$ON1" "$DEF" )"; rh_on="$( rank "$ON1" "$DECL" )"
if [ -n "$rd_off" ] && [ -n "$rh_off" ] && [ -n "$rd_on" ] && [ "$rd_off" -gt $(( rh_off + 1 )) ] && [ "$rd_on" = "$rh_off" ] && [ "$rh_on" = $(( rh_off + 1 )) ] \
   && [ "$( score "$ON1" "$DEF" )" = "$( score "$ON1" "$DECL" )" ] && [ "$( rank "$ON1" "$TOP" )" = 1 ] && [ "$( rank "$OFF1" "$TOP" )" = 1 ]; then
    ok "A1 Widget::rebuildAtlas definition $rd_off -> $rd_on, directly above its declaration ($rh_off -> $rh_on) with its score; Dup.hpp stays row 1"
else
    no "A1 definition off=$rd_off on=$rd_on, declaration off=$rh_off on=$rh_on, scores $( score "$ON1" "$DEF" ) / $( score "$ON1" "$DECL" ), Dup.hpp on=$( rank "$ON1" "$TOP" )"
fi
# A1d [P] the shipped default
rd_off="$( rank "$OFF" "$DEF" )"; rh_off="$( rank "$OFF" "$DECL" )"; rd_on="$( rank "$ON" "$DEF" )"; rh_on="$( rank "$ON" "$DECL" )"
if [ -n "$rd_off" ] && [ -n "$rh_off" ] && [ -n "$rd_on" ] && [ "$rd_off" -gt $(( rh_off + 1 )) ] && { [ "$rd_on" = $(( rh_on - 1 )) ] || [ "$rd_on" = $(( rh_on + 1 )) ]; } \
   && [ "$( rank "$ON" "$TOP" )" = 1 ] && [ "$( rank "$OFF" "$TOP" )" = 1 ]; then
    ok "A1d default: Widget::rebuildAtlas definition $rd_off -> $rd_on, next to its declaration (row $rh_on); Dup.hpp stays row 1"
else
    no "A1d default: definition off=$rd_off on=$rd_on, declaration off=$rh_off on=$rh_on, Dup.hpp on=$( rank "$ON" "$TOP" )"
fi
# A2 [P]
sc_off="$( score "$OFF" "$CDEF" )"; sc_on="$( score "$ON" "$CDEF" )"
if [ "$sc_off" = 0 ] && [ -n "$sc_on" ] && [ "$sc_on" != 0 ] && [ "$( rank "$ON" "$CDEF" )" -lt "$( rank "$ON" "$CDECL" )" ]; then
    ok "A2 Widget::count definition score $sc_off -> $sc_on (its declaration's lexical evidence), then above its declaration (the member ladder lifts the bodied row)"
else
    no "A2 Widget::count definition score off=$sc_off on=$sc_on, rank on=$( rank "$ON" "$CDEF" ), declaration on=$( rank "$ON" "$CDECL" )"
fi
# A3 [P]
NOTE_ON="$( "$BIN" "$TMP/cpp" --for="$Q" --no-cache 2>/dev/null | grep -c '\[definition-declaration lift: raised 2 symbols in 1 source file' )"
NOTE_OFF="$( RIPWIRE_DEFDECL=0 "$BIN" "$TMP/cpp" --for="$Q" --no-cache 2>/dev/null | grep -c '\[definition-declaration lift:' )"
if [ "$NOTE_ON" -ge 1 ] && [ "$NOTE_OFF" -eq 0 ]; then ok "A3 note on, absent off"; else no "A3 note on=$NOTE_ON off=$NOTE_OFF"; fi

# B1 [G] the rows the pass did not raise: same relative order, same score
b1(){ # b1 LABEL ON OFF
    local on off
    on="$( grep -v -F -e "$DEF" -e "$CDEF" <<<"$2" )"; off="$( grep -v -F -e "$DEF" -e "$CDEF" <<<"$3" )"
    [ -n "$on" ] && [ "$on" = "$off" ] && ok "B1 ($1) every other row keeps its order and score ($( wc -l <<<"$on" | tr -d ' ' ) rows)" \
        || no "B1 ($1) the unraised rows differ: $( diff <( echo "$off" ) <( echo "$on" ) | head -6 | tr '\n' ' ' )"
}
b1 default "$ON" "$OFF"
b1 "no file prior" "$ON1" "$OFF1"
# B2 / B3 / B4 [G] (B1 already proves them; these name the shapes and check the premise that each declaration outscores its row)
for spec in "B2 no twin|evictGlyphCache|src/gadget/Evictor.cpp|evictGlyphCache|include/gadget/Lonely.hpp|" \
            "B3 ambiguous twin (src/a)|compactAtlasPages|src/a/Dup.cpp|compactAtlasPages|include/gadget/Dup.hpp|" \
            "B3 ambiguous twin (src/b)|compactAtlasPages|src/b/Dup.cpp|compactAtlasPages|include/gadget/Dup.hpp|" \
            "B4 test file|rebuildAtlas|tests/gadget/Widget.cpp|include/gadget/Widget.hpp::Widget::rebuildAtlas|include/gadget/Widget.hpp|"; do
    IFS='|' read -r label rid rpath hid hpath _ <<<"$spec"
    row="$rid|$rpath|"; hdr="$hid|$hpath|"
    so="$( score "$OFF" "$row" )"; sn="$( score "$ON" "$row" )"; sh="$( score "$OFF" "$hdr" )"
    if [ -n "$so" ] && [ "$so" = "$sn" ] && [ -n "$sh" ] && python3 -c "import sys; sys.exit( 0 if float( '$sh' ) > float( '$so' ) else 1 )"; then
        ok "$label: $rpath keeps score $so under a declaration scoring $sh"
    else
        no "$label: $rpath off=$so on=$sn, declaration $sh"
    fi
done
# B5 [G] the name-exact route
NE_ON="$( "$BIN" "$TMP/cpp" --for=rebuildAtlas --no-cache 2>/dev/null )"; NE_OFF="$( RIPWIRE_DEFDECL=0 "$BIN" "$TMP/cpp" --for=rebuildAtlas --no-cache 2>/dev/null )"
grep -q 'route="name-exact\|name-exact' <<<"$NE_ON" || no "B5 premise: --for=rebuildAtlas did not take the name-exact route"
if [ -n "$NE_ON" ] && [ "$NE_ON" = "$NE_OFF" ]; then ok "B5 name-exact route byte-identical"; else no "B5 name-exact route differs"; fi
# B6 [G] non-C-family trees
for tree in ts py; do
    A="$( "$BIN" "$TMP/$tree" --for="$Q" --no-cache 2>/dev/null )"; B="$( RIPWIRE_DEFDECL=0 "$BIN" "$TMP/$tree" --for="$Q" --no-cache 2>/dev/null )"
    C="$( cands "$tree" )"; D="$( cands "$tree" RIPWIRE_DEFDECL=0 )"
    if [ -n "$A" ] && [ "$A" = "$B" ] && [ -n "$C" ] && [ "$C" = "$D" ]; then ok "B6 $tree tree byte-identical (bundle and candidates)"; else no "B6 $tree tree differs"; fi
done

A="$( "$BIN" "$TMP/cpp" --for="$Q" --no-cache 2>/dev/null )"; B="$( "$BIN" "$TMP/cpp" --for="$Q" --no-cache 2>/dev/null )"
if [ -n "$A" ] && [ "$A" = "$B" ]; then ok "X1 deterministic"; else no "X1 two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
    if xmllint --noout - <<<"$A" 2>/dev/null; then ok "X2 well-formed"; else no "X2 xmllint rejects the answer"; fi
fi
[ "$fail" -eq 0 ] && echo "fordefdeclcheck: ALL PASS" || echo "fordefdeclcheck: FAIL"
exit "$fail"
