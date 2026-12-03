// defsdecl.h — DEFS-DECL-TYPED (X5, owner 12-02): on a named-location --defs answer in a typed language, the row that IS the symbol
// carries how it is declared (decl=, the head as written, one line, cut at kDeclCapBytes) and where the first type that head writes
// is defined in this tree (type=Name@file:L-E, one hop). Env-gated and OFF by default: RIPWIRE_DEFS_DECL unset or 0 = today's bytes,
// `typed` = the selection below, 1 = the same selection in every language (report only). RIPWIRE_DEFS_ENRICH=0 wins over it.
//
// The selection (ORCH tmp/orch-1202/phasex-x35/x5/DESIGN.md section 1, "selective beats flat"): a name whose answer has at most
// kDeclGroupsMax definition groups; only that name's first printed row; only a typed language (isTypedDeclLang) under `typed`;
// decl= only when it says more than kind + name; type= only when the written name binds definitions here and is neither the
// symbol's own name nor its owner. One helper serves the CLI --defs row (XML and --json) and MCP find_symbol's symbol object.
#pragma once

#include "defattrib.h"        // defGroupsOf — the ONE definition-group rule (type_defs= counts groups as defs= does)
#include "defslookup.h"       // DefLookup / DefRow / DeclType — the rows this fills
#include "foraliashop.h"      // aliashop_for_detail::declText — the one declaration-text reader (fold, redact, cut)
#include "forroute.h"         // forroute::lastSegment — a qualified name's last segment (after ::, . or #)
#include "graph.h"            // resolveAllByNameQualified, namespaceCompatible
#include "infra/envnumber.h"  // readEnvNumber — the one environment-number reader every knob shares
#include "infra/namesplit.h"  // namesplit::isIdentChar — a declaration head's word bytes
#include "langfacts.h"        // langFacts( l ).declTypeSpelling — where a declaration head writes its type
#include "lexical.h"          // lexicalScanText
#include "memberowner.h"      // MemberOwners — the owner a type= never names
#include "model.h"            // isTypedDeclLang
#include "redact.h"           // RedactCounts
#include "serialize.h"        // defEndLine, lineBreaksOf, truncateUtf8WithEllipsis

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw::defsdecl
{
inline constexpr std::size_t kDeclCapBytes  = 120;   // decl= is cut here (decl_cut="1"): a head, not a body
inline constexpr std::size_t kDeclGroupsMax = 2;     // a named-location answer: at most 2 definition groups for the name

enum class Mode : std::uint8_t
{
    Off,     // unset, 0, or any other value: no decl=, no type=
    Typed,   // `typed`: typed-language rows only (isTypedDeclLang)
    All,     // 1: every language (a report arm; Python reads annotations only, JavaScript class heads only)
};

// RIPWIRE_DEFS_ENRICH=0: the pre-#943 answer, byte for byte. It wins over RIPWIRE_DEFS_DECL (verbs_navigate.h namedloc::enrichOn reads
// the same switch for e= / by=).
inline bool enrichKilled() noexcept
{
    return readEnvNumber( "RIPWIRE_DEFS_ENRICH" ).isZero();
}

// The switch as this run reads it: Off under the kill switch.
inline Mode mode() noexcept
{
    if( enrichKilled() )
    {
        return Mode::Off;
    }
    const EnvNumber n = readEnvNumber( "RIPWIRE_DEFS_DECL" );
    if( n.text == "typed" )
    {
        return Mode::Typed;
    }
    return n.parsed && n.value == 1 ? Mode::All : Mode::Off;
}

// The last line of `s` against its file (serialize.h defEndLine), or 0 = unknown.
inline std::uint32_t endLineOf( const IngestResult& ing, const Symbol& s )
{
    std::string              scratch;
    const std::string* const text = lexicalScanText( ing, s.fileId, scratch );
    return text == nullptr ? 0 : defEndLine( s, lineBreaksOf( *text ), text->size() );
}

namespace detail
{
// Where a type may be read from `decl`: a typed language's whole head before its initializer (`=`), but only what an annotation
// writes in Python (`: T`, `-> T`, `[T]`, `| T`) and nothing in JavaScript, whose types the source does not write — a class
// head (its bases) excepted. Never a guess from an initializer (`x = Dog()`).
inline bool typeWrittenAt( const Symbol& s, std::string_view decl, std::size_t at ) noexcept
{
    const bool classHead = s.kind == SymKind::Class || s.kind == SymKind::Interface;
    if( !classHead && s.kind != SymKind::Alias && decl.substr( 0, at ).find( '=' ) != std::string_view::npos )
    {
        return false;   // past the initializer (an alias's written target is its type)
    }
    const DeclTypeSpelling spelling = langFacts( s.lang ).declTypeSpelling;
    if( classHead || ( spelling != DeclTypeSpelling::PythonAnnotation && spelling != DeclTypeSpelling::Unwritten ) )
    {
        return true;
    }
    std::size_t k = at;
    while( k > 0 && decl[ k - 1 ] == ' ' )
    {
        --k;
    }
    const std::string_view before = decl.substr( 0, k );
    return spelling == DeclTypeSpelling::PythonAnnotation && ( before.ends_with( ":" ) || before.ends_with( "->" ) || before.ends_with( "[" ) || before.ends_with( "|" ) );
}

// The identifier-like names `decl` writes (letters, digits, '_' and the qualifiers ':' '.'), each with its offset; a trailing
// qualifier is dropped (`Dog:` in a Python head).
inline std::vector<std::pair<std::size_t, std::string_view>> writtenNames( std::string_view decl )
{
    const auto identByte = []( char c ) { return std::isalnum( static_cast<unsigned char>( c ) ) != 0 || c == '_' || c == ':' || c == '.'; };
    std::vector<std::pair<std::size_t, std::string_view>> names;
    for( std::size_t at = 0; at < decl.size(); )
    {
        const bool  starts = ( std::isalpha( static_cast<unsigned char>( decl[ at ] ) ) != 0 || decl[ at ] == '_' ) && ( at == 0 || !identByte( decl[ at - 1 ] ) );
        std::size_t end    = at + 1;
        while( starts && end < decl.size() && identByte( decl[ end ] ) )
        {
            ++end;
        }
        if( starts )
        {
            const std::string_view name = decl.substr( at, end - at );
            names.emplace_back( at, name.substr( 0, name.find_last_not_of( ":." ) + 1 ) );
        }
        at = end;
    }
    return names;
}

// The words a declaration head spends on kind and visibility: a head made of these and the name says nothing the row's t= and n=
// do not (`struct Foo`, `pub struct Foo`, `public final class Foo`, Go's `type Foo struct`).
inline constexpr std::array<std::string_view, 22> kBareHeadWords = {
    "abstract", "class", "default", "enum", "export", "final", "impl", "interface", "internal", "mod", "namespace",
    "partial", "private", "protected", "pub", "public", "record", "sealed", "static", "struct", "trait", "type",
};

// Is `decl` only kind words and the symbol's own name?
inline bool bareHead( const Symbol& s, std::string_view decl )
{
    bool sawName = false;
    for( std::size_t at = 0; at < decl.size(); )
    {
        const std::size_t space = decl.find( ' ', at );
        const std::string_view word = decl.substr( at, space == std::string_view::npos ? std::string_view::npos : space - at );
        at = space == std::string_view::npos ? decl.size() : space + 1;
        if( word.empty() )
        {
            continue;
        }
        if( word == s.name )
        {
            sawName = true;
        }
        else if( std::ranges::find( kBareHeadWords, word ) == kBareHeadWords.end() )
        {
            return false;
        }
    }
    return sawName;
}

// type= for a name that binds the type definitions `types`: Name@file:L-E when they are one group, else the bare name
// (`groupCount` = how many, the type_defs= value).
inline std::string typeLocation( const IngestResult& ing, std::string_view name, std::span<const NodeId> types, std::size_t& groupCount )
{
    const DefGroups groups = defGroupsOf( ing, types );
    groupCount             = groups.rep.size();
    if( groupCount != 1 )
    {
        return std::string( name );
    }
    const Symbol&       t = ing.symbols[ groups.rep[ 0 ] ];
    const std::uint32_t e = endLineOf( ing, t );
    return std::string( name ) + "@" + std::string( rootRelPath( ing, t.fileId ) ) + ":" + std::to_string( t.line ) + ( e > t.line ? "-" + std::to_string( e ) : std::string() );
}

// Is the written name ending at `end` a declarator — the name a parameter, field or variable is GIVEN, not a type it is given? Rust,
// TypeScript, Python: followed by a single ':' (`name: Type`, a bound `T: X`); Go: followed by a space and a type (`c *Config`); C, C++,
// Java, C#: followed by , ) = ; [ or the end (`const Owner& other)`), except in a class head, whose last name is its base.
inline bool declaratorAt( const Symbol& s, std::string_view decl, std::size_t end ) noexcept
{
    std::size_t k = end;
    while( k < decl.size() && decl[ k ] == ' ' )
    {
        ++k;
    }
    const char next = k < decl.size() ? decl[ k ] : '\0';
    const DeclTypeSpelling spelling = langFacts( s.lang ).declTypeSpelling;
    if( spelling == DeclTypeSpelling::NameColonType || spelling == DeclTypeSpelling::PythonAnnotation || spelling == DeclTypeSpelling::Unwritten )
    {
        return next == ':' && ( k + 1 >= decl.size() || decl[ k + 1 ] != ':' );
    }
    if( spelling == DeclTypeSpelling::NameThenType )
    {
        return k > end && ( namesplit::isIdentChar( next ) || next == '*' || next == '[' );
    }
    const bool classHead = s.kind == SymKind::Class || s.kind == SymKind::Interface;
    return !classHead && ( next == ',' || next == ')' || next == '=' || next == ';' || next == '[' || next == '\0' );
}

// The first name of one generic-parameter item starting at `from`, past `typename` / `class` / `const` ("" for a lifetime `'a`).
inline std::string_view itemName( std::string_view decl, std::size_t from )
{
    std::size_t at = decl.find_first_not_of( ' ', from );
    for( const std::string_view lead : { std::string_view( "typename " ), std::string_view( "class " ), std::string_view( "const " ) } )
    {
        at = at != std::string_view::npos && decl.substr( at ).starts_with( lead ) ? decl.find_first_not_of( ' ', at + lead.size() ) : at;
    }
    std::size_t end = at == std::string_view::npos ? decl.size() : at;
    while( end < decl.size() && namesplit::isIdentChar( decl[ end ] ) )
    {
        ++end;
    }
    return end > at ? decl.substr( at, end - at ) : std::string_view();
}

// Does the `<` at `open` open a generic-parameter DECLARATION? It does after the symbol's own name (`fn f<T: X>`, `void F<T>()`), after
// `template`, standing alone, or after a modifier (Java's `public <T> R f()`); after any other name (`Vec<Dog>`) it is a use.
inline bool declaresGenerics( std::string_view self, std::string_view decl, std::size_t open )
{
    const std::size_t k = open == 0 ? std::string_view::npos : decl.find_last_not_of( ' ', open - 1 );
    std::size_t       w = k == std::string_view::npos ? 0 : k + 1;
    while( w > 0 && namesplit::isIdentChar( decl[ w - 1 ] ) )
    {
        --w;
    }
    const std::string_view before = k == std::string_view::npos ? std::string_view() : decl.substr( w, k + 1 - w );
    return before.empty() || before == self || before == "template" || std::ranges::contains( kBareHeadWords, before );
}

// Append the first name of each top-level item of the `<...>` group that opens at `open`; returns the index of its closing `>`.
inline std::size_t groupItems( std::string_view decl, std::size_t open, std::vector<std::string_view>& params )
{
    int         depth = 0;
    std::size_t i     = open;
    for( ; i < decl.size() && ( i == open || depth > 0 ); ++i )
    {
        depth += decl[ i ] == '<' ? 1 : decl[ i ] == '>' ? -1 : 0;
        const std::string_view param = depth == 1 && ( decl[ i ] == '<' || decl[ i ] == ',' ) ? itemName( decl, i + 1 ) : std::string_view();
        if( !param.empty() )
        {
            params.push_back( param );
        }
    }
    return i - 1;
}

// The generic parameters `decl` declares — they name no type of this tree: each top-level item's first name in a declaring `<...>` group.
inline std::vector<std::string_view> genericParams( std::string_view self, std::string_view decl )
{
    std::vector<std::string_view> params;
    for( std::size_t i = 0; i < decl.size(); ++i )
    {
        i = decl[ i ] == '<' && declaresGenerics( self, decl, i ) ? groupItems( decl, i, params ) : i;
    }
    return params;
}

// What a head says is not a type it uses: its owner's last segment and the generic parameters it declares.
struct NotTypes
{
    std::string_view              ownerLeaf;
    std::vector<std::string_view> generics;
};

// Can the written name `name` at `at` not be the type= of `s`? Its own name, its owner (a constructor `Owner::Owner( const Owner& )` or
// a Go receiver `( s *Server )` names its own class, not a type it uses), a generic parameter, a declarator, or a place no type is written.
inline bool notAType( const Symbol& s, const NotTypes& notTypes, std::string_view decl, std::size_t at, std::string_view name )
{
    const std::string_view leaf = forroute::lastSegment( name );
    return leaf == s.name || ( !notTypes.ownerLeaf.empty() && leaf == notTypes.ownerLeaf ) || std::ranges::contains( notTypes.generics, name )
        || declaratorAt( s, decl, at + name.size() ) || !typeWrittenAt( s, decl, at );
}

// type= (and type_defs=) for `s` from its declaration: the first written name that can be a type and binds a type definition of a
// compatible language here (a proto message or a C struct named like a Java or Rust name is no type of it).
inline void typeHop( const IngestResult& ing, const Symbol& s, std::string_view owner, DeclType& out )
{
    const NotTypes notTypes{ forroute::lastSegment( owner ), genericParams( s.name, out.decl ) };
    for( const auto& [ at, name ] : writtenNames( out.decl ) )
    {
        if( notAType( s, notTypes, out.decl, at, name ) )
        {
            continue;
        }
        std::vector<NodeId> types = resolveAllByNameQualified( ing, name );
        std::erase_if( types, [ & ]( NodeId n )
        {
            const Symbol& t = ing.symbols[ n ];
            return !namespaceCompatible( RefRole::Type, t.kind ) || n == s.id || !langCompatible( s.lang, t.lang );
        } );
        if( !types.empty() )
        {
            out.type = typeLocation( ing, name, types, out.typeDefs );
            return;
        }
    }
}
}   // namespace detail

// Does the selection admit row `rowIndex` of `L` when the answer prints rows from `firstPrinted`? (mode on, at most kDeclGroupsMax
// groups, the name's first printed row, and under `typed` a typed language)
inline bool rowSelected( Mode m, const IngestResult& ing, const DefLookup& L, std::size_t rowIndex, std::size_t firstPrinted ) noexcept
{
    return m != Mode::Off && L.defs() <= kDeclGroupsMax && rowIndex == firstPrinted && rowIndex < L.defs()
        && ( m == Mode::All || isTypedDeclLang( ing.symbols[ L.rows[ rowIndex ].rep ].lang ) );
}

// decl= and type= for `s` (owner = its owner's name, "" for none): decl= empty when the head is bare or unreadable.
inline DeclType declTypeOf( const IngestResult& ing, const Symbol& s, std::string_view owner, RedactCounts* redact )
{
    DeclType           out;
    std::string        scratch;
    std::uint32_t      textOf = UINT32_MAX;
    const std::string* text   = nullptr;
    bool               cut = false, unread = false;
    out.decl = aliashop_for_detail::declText( ing, s, scratch, textOf, text, cut, unread, redact );
    while( langFacts( s.lang ).declTypeSpelling == DeclTypeSpelling::PythonAnnotation && !out.decl.empty() && ( out.decl.back() == ':' || out.decl.back() == ' ' ) )
    {
        out.decl.pop_back();   // a Python head's block colon is punctuation, not declaration
    }
    if( out.decl.empty() || detail::bareHead( s, out.decl ) )
    {
        return {};
    }
    detail::typeHop( ing, s, owner, out );   // read from the whole head (up to declText's own cap), before the decl= cut
    out.declCut = cut || out.decl.size() > kDeclCapBytes;
    truncateUtf8WithEllipsis( out.decl, kDeclCapBytes );
    return out;
}

// Fill the selected row of each lookup (its first printed row from `offset`); returns what the page carries, for the legend.
struct Seen
{
    bool decl = false, declCut = false, type = false, typeDefs = false;
};
inline Seen fillSelectedRows( const IngestResult& ing, const MemberOwners& owners, std::span<DefLookup> looks, std::size_t offset, RedactCounts* redact )
{
    const Mode m = mode();
    Seen       seen;
    for( DefLookup& L : looks )
    {
        const std::size_t first = std::min( offset, L.defs() );
        if( !rowSelected( m, ing, L, first, first ) )
        {
            continue;
        }
        DefRow&       r = L.rows[ first ];
        const Symbol& s = ing.symbols[ r.rep ];
        r.declType      = declTypeOf( ing, s, owners.ownerOf( s ), redact );
        seen.decl       = seen.decl || !r.declType.decl.empty();
        seen.declCut    = seen.declCut || r.declType.declCut;
        seen.type       = seen.type || !r.declType.type.empty();
        seen.typeDefs   = seen.typeDefs || r.declType.typeDefs > 1;
    }
    return seen;
}

// The full legend's clauses, present-only.
inline std::string legendOf( const Seen& seen )
{
    static_assert( kDeclCapBytes == 120, "the decl_cut clause (here and compactlegend.h) states 120 bytes: move the text with the constant" );
    std::string legend;
    legend += seen.decl ? ( seen.declCut ? "decl= its declaration as written, one line; decl_cut=1: cut at 120 bytes. " : "decl= its declaration as written, one line. " ) : "";
    legend += seen.type ? "type= the first type decl= writes that one in-tree definition binds, Name@file:L-E. " : "";
    legend += seen.typeDefs ? "type_defs=N: that name binds N definitions; type= has no location. " : "";
    return legend;
}

// MCP find_symbol: the symbol object's decl/type keys, by the CLI row's rule — the name's --defs answer, its first row, and only when
// `symbolId` is that row's definition group (else the object is another definition than the CLI row and carries none).
inline std::string symbolKeysJson( const IngestResult& ing, const Graph& g, std::string_view name, NodeId symbolId, RedactCounts* redact )
{
    const Mode m = mode();
    if( m == Mode::Off )
    {
        return {};
    }
    const DefLookup L = lookupDefs( ing, g, name, 0, 0 );
    if( !rowSelected( m, ing, L, 0, 0 ) )
    {
        return {};
    }
    bool inGroup = false;
    for( std::size_t i = 0; i < L.matches.size(); ++i )
    {
        inGroup = inGroup || ( L.matches[ i ] == symbolId && L.groups.ofMatch[ i ] == L.rows[ 0 ].group );
    }
    if( !inGroup )
    {
        return {};
    }
    const MemberOwners owners( ing );
    const Symbol&      s = ing.symbols[ L.rows[ 0 ].rep ];
    std::string        out;
    declTypeKeys( out, declTypeOf( ing, s, owners.ownerOf( s ), redact ), /*json=*/true );
    return out;
}
}   // namespace rw::defsdecl
