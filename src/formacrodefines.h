#pragma once
// formacrodefines.h — MACRO-MINTED (MR1): defines= on a shown Rust `macro_rules!` row of a compact-route --for answer.
//
// WHY. A compact --for answer names a `macro_rules!` as one <d> row: its declaration line (`macro_rules! tools`), never
// what the macro MINTS. zed's `crates/agent/src/tools.rs` declares `pub const ALL_TOOL_NAMES` inside `macro_rules! tools`,
// so a question whose answer IS `ALL_TOOL_NAMES` had the macro on screen and the constant nowhere: a `macro_definition`
// node owns a token tree, not items, so the name is in no index (ingest_rustmacroargs.h says so at its head — a matcher's
// literal words are not calls, and a token tree is not items). Measured before this code: `--for` on zed's agent crate
// printed the `tools` row and never the name the question asked for.
//
// WHAT. On a SHOWN row whose symbol is a Rust macro definition, the row gains
//   defines="a,b,…"     up to kForMacroDefinesCap item names the macro's TRANSCRIBER declares at its own top level, in
//                       source order, first-wins on a repeat (two arms minting the same name name it once), and
//   defines_more="N"    N more it did not list (absent when none was cut).
// A name is LITERAL: spelled in the transcriber as itself. A name built from a metavariable (`$name`, a `paste!`/
// `concat_idents!` paste) is not one and is not counted — the macro mints a name this code cannot know.
//
// A POINTER, NOT A CLAIM. defines= says "the transcriber declares this name", which is where a reader goes to look. It is
// not a claim that any invocation minted it (an arm that never matches mints nothing) and not a definition row: the name
// has no span of its own, so it carries no p= and no line. Items nested inside one of those items (a `const fn` inside a
// `const _: () = { … }` block, a helper `fn` inside a minted fn's body) are NOT listed: they are that item's internals,
// not the macro's surface.
//
// NOT ON: a row whose text the answer already carries (the fold or the body slot serves its body, or an enclosing body:
// the declarations are on screen). Same posture as mem= (formembers.h) and slots= (forslots.h): the compact route, XML,
// the DEFAULT regime. Kill switch RIPWIRE_NO_MACRO_DEFINES.
//
// ONE SCANNER. The transcriber is read through clones.h `scanCodeTokens` — "THE ONE CODE SCANNER" — so a brace inside a
// string literal or a comment cannot shift the depth this code counts. A second hand-rolled tokenizer here is the third
// copy that header's own comment was written to prevent.

#include "clones.h"
#include "infra/tablelookup.h"
#include "langfacts.h"
#include "docparse.h"
#include "forfold.h"
#include "forliteral.h"
#include "formembers.h"
#include "model.h"
#include "receiverevidence.h"
#include "serialize.h"

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <ranges>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// How many names one row lists; the rest is counted in defines_more= (the mem= cap, formembers.h kOwnerMemberNameCap, is
// the row-length budget this attribute shares).
inline constexpr std::size_t kForMacroDefinesCap = 8;
static_assert( kForMacroDefinesCap > 0, "a row that carries defines= names at least one item" );

// The A/B switch: defines= rides unless RIPWIRE_NO_MACRO_DEFINES is set. The caller adds the posture (compact route, XML, default).
inline bool forMacroDefinesOn()
{
    return std::getenv( "RIPWIRE_NO_MACRO_DEFINES" ) == nullptr;
}

// The legend clauses, present-only beside the attribute (a row carries defines=). Terse; no "--" (an XML comment); one clause each.
inline constexpr std::string_view kForCompactMacroDefinesLegend =
    "; d defines= names a macro_rules! body declares, defines_more= cut";
inline constexpr std::string_view kForMacroDefinesLegend =
    "; defines= on a Rust macro_rules! d row: up to 8 item names its transcriber declares at ITS OWN top level (source "
    "order, first-wins), each spelled literally and never built by a metavariable. Where to look, NOT a claim that an "
    "invocation minted it, and no definition row of its own (no p=, no line), defines_more= the names not listed";
static_assert( kForCompactMacroDefinesLegend.find( ';', 1 ) == std::string_view::npos
                   && kForMacroDefinesLegend.find( ';', 1 ) == std::string_view::npos,
               "one clause each: a ';' inside would split it (the legend's clause separator)" );
static_assert( kForMacroDefinesCap == 8, "kForMacroDefinesLegend states the cap: move the sentence with the constant" );

namespace macrodefines_detail
{
// The item keywords a transcriber's top-level declaration opens with. `impl` is NOT one: an impl block names a type and a
// trait, not one item, so there is no single name to print. `macro_rules` is (a macro that mints a macro).
inline constexpr std::string_view kItemKeywords[] = { "const", "static", "fn", "struct", "enum", "trait", "type", "mod", "union", "macro_rules" };

// A name worth printing: an identifier that is not the `_` of `const _: () = …` and carries no metavariable paste.
inline bool printableName( std::string_view w ) noexcept
{
    return !w.empty() && w != "_" && w.find( '$' ) == std::string_view::npos;
}
}   // namespace macrodefines_detail

// The item names a `macro_rules!` transcriber declares at its own top level, read from the macro's span [a,b) of `src`.
// `more` counts the names past the cap — a count, never a silent cut.
struct MacroDefinedNames
{
    std::vector<std::string_view> names;
    std::size_t                   more = 0;
};

// DEPTH. `macro_rules` `!` `name` `{` opens the macro block (depth 1); an arm's `( matcher )` returns to 1 and its `=> {`
// opens the TRANSCRIBER (depth 2). An item declared at depth 2 is one the macro mints; one at depth 3 or deeper is that
// item's own internal. A `(`/`[` transcriber delimiter (`=> (` is legal Rust) counts the same way, which is why every
// group opener steps the one counter.
inline MacroDefinedNames macroDefinedItemNames( const std::string& src, std::size_t a, std::size_t b )
{
    using namespace macrodefines_detail;
    MacroDefinedNames out;
    int               depth     = 0;
    bool              wantName  = false;   // an item keyword was seen at transcriber depth: the next identifier is its name
    scanCodeTokens( src, a, b, stringAwareScanOptions( Lang::Rust, /*munchMultiByteOperators=*/false ),
                    [ & ]( std::string_view token, CodeTokenKind kind )
                    {
                        if( kind == CodeTokenKind::Punctuation && token.size() == 1 )
                        {
                            const char c = token.front();
                            if( c == '{' || c == '(' || c == '[' )
                            {
                                ++depth;
                                wantName = false;   // a group opens before the name arrived: not an item declaration
                                return;
                            }
                            if( c == '}' || c == ')' || c == ']' )
                            {
                                depth   = depth > 0 ? depth - 1 : 0;
                                wantName = false;
                                return;
                            }
                        }
                        if( depth != 2 )
                        {
                            wantName = false;   // only the transcriber's own top level declares what the macro mints
                            return;
                        }
                        if( kind == CodeTokenKind::Keyword || kind == CodeTokenKind::Identifier )
                        {
                            if( isOneOf( token, kItemKeywords ) )
                            {
                                wantName = true;   // `const fn f`: the second keyword keeps the want, the identifier takes it
                                return;
                            }
                            if( wantName )
                            {
                                wantName = false;
                                if( !printableName( token ) || std::ranges::find( out.names, token ) != out.names.end() )
                                {
                                    return;   // `_`, a metavariable paste, or a name another arm already minted
                                }
                                if( out.names.size() < kForMacroDefinesCap )
                                {
                                    out.names.push_back( token );
                                }
                                else
                                {
                                    ++out.more;   // cut by the count: counted, never silent
                                }
                            }
                            return;
                        }
                        wantName = false;   // a number, a string, or multi-byte punctuation between the keyword and a name
                    } );
    return out;
}

// Is this shown symbol a `macro_rules!`-style definition — the one kind of row defines= rides?
//
// The test is LangFacts::bangMacros rather than a direct per-language comparison, and it is the right one on the merits
// rather than only to clear langidentitycheck's shared-file ratchet: bangMacros names the languages whose macro is
// spelled `name!(..)`, and whose definition therefore owns a TRANSCRIBER token tree, as against a C-family `#define`
// whose body is a replacement list with no items to find. callhierarchy.h asks the same question the other way round for
// the same reason. Rust is the only language that sets it today, and kItemKeywords above spells Rust's item keywords, so
// a second bangMacros language needs that table extended before its rows can carry defines=.
inline bool macroDefinesRow( const IngestResult& ing, NodeId id ) noexcept
{
    if( id >= ing.symbols.size() )
    {
        return false;
    }
    const Symbol& s = ing.symbols[id];
    return s.kind == SymKind::Macro && langFacts( s.lang ).bangMacros && s.endByte > s.sigStartByte;
}

// THE SPLICE: ` defines="…"[ defines_more="N"]` on each shown Rust macro row the header comment admits, over the shared
// skeleton in formembers.h (spliceRowAttributes: the row walk, the id/row disagreement disclosure, the back-to-front
// insert). Returns the bytes added (0: no row got a list, `sigs` untouched).
inline std::size_t spliceMacroDefines( std::string& sigs, const IngestResult& ing, const std::vector<NodeId>& shownIds,
                                       const MemberNamesServed& served )
{
    std::vector<std::size_t> heads;
    if( !sigsRowHeadsMatch( sigs, shownIds, heads ) )
    {
        // the rows are not the ones the ids name: no row gets a list, and the answer is the one it was without defines=
        DISCLOSE( Diagnostics::answerUnchanged, "no row carries defines=: the answer is the one without macro item names",
                  "spliceMacroDefines: the <sigs> rows and the shown ids disagree" );
        return 0;
    }
    lit_detail::OneFileText file;
    std::vector<char>       esc;
    return spliceRowAttributes( sigs, heads,
                                [ & ]( std::size_t i ) -> std::string
                                {
                                    const NodeId id = shownIds[i];
                                    if( !macroDefinesRow( ing, id ) || fold_detail::overlapsServed( ing, id, served.bodies, /*orHolds=*/false ) )
                                    {
                                        return {};   // not a Rust macro row, or the answer already carries its text (its body, or an enclosing body)
                                    }
                                    const Symbol&      s    = ing.symbols[id];
                                    const std::string& text = file.of( ing, s.fileId );
                                    if( text.size() < s.endByte )
                                    {
                                        return {};   // unreadable, or shorter than the span the index recorded: no names, and nothing claimed
                                    }
                                    const MacroDefinedNames mn = macroDefinedItemNames( text, s.sigStartByte, s.endByte );
                                    // nothing to name: more= alone would claim items it cannot show
                                    return rowListAttribute( "defines", mn.names, mn.more, esc );
                                } );
}

}   // namespace rw
