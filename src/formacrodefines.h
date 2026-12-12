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
//   defines_more="N"    N more DISTINCT names it did not list (absent when none was cut).
// A row whose macro source could not be read back (the file is unreadable, or shorter than the indexed span) carries
//   defines_unread="1"  instead: no list, and the absence of one is "not read", never "declares nothing".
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
#include <cstdint>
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
    "; d defines= names a macro_rules! body declares, defines_more= cut, defines_unread= source unread";
inline constexpr std::string_view kForMacroDefinesLegend =
    "; defines= on a Rust macro_rules! d row: up to 8 item names its transcriber declares at ITS OWN top level (source "
    "order, first-wins), each spelled literally and never built by a metavariable. Where to look, NOT a claim that an "
    "invocation minted it, and no definition row of its own (no p=, no line), defines_more= the names not listed, "
    "defines_unread=\"1\" its source span could not be read (no list, not none)";
static_assert( kForCompactMacroDefinesLegend.find( ';', 1 ) == std::string_view::npos
                   && kForMacroDefinesLegend.find( ';', 1 ) == std::string_view::npos,
               "one clause each: a ';' inside would split it (the legend's clause separator)" );
static_assert( kForMacroDefinesCap == 8, "kForMacroDefinesLegend states the cap: move the sentence with the constant" );

namespace macrodefines_detail
{
// The item keywords a transcriber's top-level declaration opens with. `impl` is NOT one: an impl block names a type and a
// trait, not one item, so there is no single name to print. `macro_rules` is (a macro that mints a macro).
inline constexpr std::string_view kItemKeywords[] = { "const", "static", "fn", "struct", "enum", "trait", "type", "mod", "union", "macro_rules" };

// The words that may stand between an item keyword and its name, and are never the name: `static mut COUNTER`,
// `const unsafe fn f`, `const async fn f`, `const extern "C" fn f`. (`pub`, `unsafe trait` and `async fn` put theirs BEFORE the
// keyword, where no name is wanted yet.)
inline constexpr std::string_view kItemModifiers[] = { "mut", "unsafe", "async", "extern" };

// A name worth printing: an identifier that is not the `_` of `const _: () = …` and carries no metavariable paste.
inline bool printableName( std::string_view w ) noexcept
{
    return !w.empty() && w != "_" && w.find( '$' ) == std::string_view::npos;
}

// What the scanner waits for after an item keyword. `macro_rules` is followed by its required `!` before the name; a `$` there
// (`macro_rules! $name`) is punctuation that ends the wait, so a metavariable name is still never printed.
enum class Want : std::uint8_t
{
    None,
    Name,           // the next identifier is the item's name (a modifier keeps the wait)
    BangThenName,   // `macro_rules` was seen: `!` comes first, then the name
};

// First-wins dedup over EVERY name the transcriber declares, listed or not: the first kForMacroDefinesCap distinct names in
// source order are listed and `more` counts the rest of the DISTINCT names, so two arms that both mint a name past the cap
// count it once. Sorting a copy of the indices keeps this O(n log n) on a macro that mints thousands of items.
inline void keepFirstDistinct( const std::vector<std::string_view>& seen, std::vector<std::string_view>& names, std::size_t& more )
{
    std::vector<std::size_t> order( seen.size() );
    for( std::size_t k = 0; k < order.size(); ++k )
    {
        order[k] = k;
    }
    std::ranges::stable_sort( order, {}, [ & ]( std::size_t k ) { return seen[k]; } );   // stable: the first occurrence leads each run
    std::vector<std::uint8_t> first( seen.size(), 0 );
    for( std::size_t k = 0; k < order.size(); ++k )
    {
        first[order[k]] = ( k == 0 || seen[order[k]] != seen[order[k - 1]] ) ? 1 : 0;
    }
    for( std::size_t k = 0; k < seen.size(); ++k )
    {
        if( first[k] == 0 )
        {
            continue;   // a name an earlier arm (or an earlier item) already declared
        }
        if( names.size() < kForMacroDefinesCap )
        {
            names.push_back( seen[k] );
        }
        else
        {
            ++more;   // cut by the count: counted once per distinct name, never silent
        }
    }
}
}   // namespace macrodefines_detail

// The item names a `macro_rules!` transcriber declares at its own top level, read from the macro's span [a,b) of `src`.
// `more` counts the distinct names past the cap — a count, never a silent cut.
struct MacroDefinedNames
{
    std::vector<std::string_view> names;
    std::size_t                   more = 0;
};

namespace macrodefines_detail
{
// DEPTH AND PHASE. `macro_rules` `!` `name` `{` opens the macro block (depth 1). Inside it every rule is `( matcher ) => {
// transcriber }`: both groups open at depth 2, so depth alone cannot tell them apart. The PHASE does: a group opened at depth
// 1 right after `=>` is a TRANSCRIBER, any other is a matcher, whose words (`(struct Phantom) =>`) are patterns the macro
// accepts, never items it mints. An item declared at depth 2 inside a transcriber is one the macro mints; one at depth 3 or
// deeper is that item's own internal. A `(`/`[` transcriber delimiter (`=> (` is legal Rust) counts the same way, which is
// why every group opener steps the one counter.
struct TranscriberItemScan
{
    std::vector<std::string_view> seen;                  // every literal name, source order, repeats included
    int                           depth       = 0;
    bool                          transcriber = false;   // the depth-2 group now open is a rule's transcriber
    bool                          sawEq       = false;   // the last depth-1 token was `=` (the first half of `=>`)
    bool                          sawArrow    = false;   // `=>` was the last thing at depth 1: the next group is a transcriber
    bool                          afterExtern = false;   // `extern` just kept the wait: its ABI string keeps it too
    Want                          want        = Want::None;

    // A group opener or closer: steps the depth, and an opener at depth 1 takes its phase from a preceding `=>`.
    void group( bool opens ) noexcept
    {
        if( opens && depth == 1 )
        {
            transcriber = sawArrow;
        }
        depth = opens ? depth + 1 : ( depth > 0 ? depth - 1 : 0 );
        sawEq = sawArrow = false;
        want  = Want::None;   // a group opens or closes before the name arrived: not an item declaration
    }

    // A word at a transcriber's own top level: an item keyword, a modifier, or the name the keyword waits for.
    void word( std::string_view token )
    {
        if( isOneOf( token, kItemKeywords ) )
        {
            want = token == "macro_rules" ? Want::BangThenName : Want::Name;   // `const fn f`: the second keyword keeps the want
            return;
        }
        if( want == Want::Name && isOneOf( token, kItemModifiers ) )
        {
            afterExtern = token == "extern";   // `static mut X`, `const unsafe fn f`: a modifier keeps the wait
            return;
        }
        if( want == Want::Name && printableName( token ) )
        {
            seen.push_back( token );   // `_` and a metavariable paste are not names
        }
        want = Want::None;
    }

    void operator()( std::string_view token, CodeTokenKind kind )
    {
        const char c = kind == CodeTokenKind::Punctuation && token.size() == 1 ? token.front() : '\0';
        if( c == '{' || c == '(' || c == '[' || c == '}' || c == ')' || c == ']' )
        {
            group( c == '{' || c == '(' || c == '[' );
            return;
        }
        if( depth == 1 )
        {
            sawArrow = sawEq && c == '>';
            sawEq    = c == '=';
            return;
        }
        const bool keptByExtern = afterExtern && kind == CodeTokenKind::String;
        afterExtern             = false;
        if( depth != 2 || !transcriber )
        {
            want = Want::None;   // only a transcriber's own top level declares what the macro mints
        }
        else if( c == '!' && want == Want::BangThenName )
        {
            want = Want::Name;   // `macro_rules !`: the bang is declaration syntax, the name follows
        }
        else if( kind == CodeTokenKind::Keyword || kind == CodeTokenKind::Identifier )
        {
            word( token );
        }
        else if( !keptByExtern )
        {
            want = Want::None;   // a number, a string, `$`, or other punctuation between the keyword and a name
        }
    }
};
}   // namespace macrodefines_detail

// The item names a `macro_rules!` transcriber declares at its own top level, read from the macro's span [a,b) of `src`
// (macrodefines_detail::TranscriberItemScan says which tokens count).
inline MacroDefinedNames macroDefinedItemNames( const std::string& src, std::size_t a, std::size_t b )
{
    macrodefines_detail::TranscriberItemScan scan;
    scanCodeTokens( src, a, b, stringAwareScanOptions( Lang::Rust, /*munchMultiByteOperators=*/false ), scan );
    MacroDefinedNames out;
    macrodefines_detail::keepFirstDistinct( scan.seen, out.names, out.more );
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

// The row's disclosure when its macro's source span could not be read: the sink sets the flag, and the row prints it as
// defines_unread="1" (the to_unread= posture of --defs), so a missing list reads as "not read", never as "declares nothing".
struct MacroDefinesUnread
{
    enum class DisclosureWhy : std::uint8_t
    {
        SourceSpan,   // the file could not be read, or is shorter than the span the index recorded for the macro
    };
    bool unread = false;
    void disclose( DisclosureWhy ) noexcept { unread = true; }
    std::string attribute() const { return unread ? std::string( " defines_unread=\"1\"" ) : std::string(); }
};

// THE SPLICE: ` defines="…"[ defines_more="N"]` (or ` defines_unread="1"`) on each shown Rust macro row the header comment admits, over the shared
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
                                    MacroDefinesUnread unread;
                                    if( text.size() < s.endByte )
                                    {
                                        // unreadable (OneFileText::of hands back empty text), or shorter than the span the index
                                        // recorded: there is no list to give, and an absent defines= would read as "declares nothing"
                                        DISCLOSE( unread, MacroDefinesUnread::DisclosureWhy::SourceSpan,
                                                  "spliceMacroDefines: a macro row's source span could not be read (defines_unread=1)" );
                                        return unread.attribute();
                                    }
                                    const MacroDefinedNames mn = macroDefinedItemNames( text, s.sigStartByte, s.endByte );
                                    // nothing to name: more= alone would claim items it cannot show
                                    return rowListAttribute( "defines", mn.names, mn.more, esc );
                                } );
}

}   // namespace rw
