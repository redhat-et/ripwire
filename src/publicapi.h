#pragma once
// publicapi.h — ONE decision for every language: is this definition part of the code's PUBLIC API, the surface code outside its
// package uses? Two readers ask it: --quality-delta's api-surface kind (quality.h: Verdict::api, the contract a change can break
// under its callers) and the --for unused table (forunused.h isPublicDef: Verdict::declared, the definition's own export mark).
//
// THE LANGUAGE LAYER IS DATA. Each language is one LangFacts::api row (langfacts.h ApiSurface): a mark (HeaderFile, Keyword,
// Default, CapitalName, or Unread / None) and the words, name prefixes and path shapes that row spells it with. This file reads
// the row; it has no `== Lang::X`. The one hook is Rust's library target (rustLibraryTargetAbove): it reads a Cargo manifest, which
// no word list can say.
//
// THE RULES, in the order judge() applies them:
//   own mark   the words on the definition's line before its name (ApiSurface), its name's private prefix, a capital first letter
//              (Go), a header file (C family), or a name an export list or `__all__` holds.
//   members    a member with no word of its own is public when the language says members follow their class (TS/JS) or when its
//              owner is an interface, trait or protocol (whose members take the owner's visibility); every member is capped by its
//              owner's verdict, except under HeaderFile (a header member is the header's, as before) and CapitalName (Go exports
//              an identifier wherever it is declared). A definition inside a function body is never API. A Ruby member after a line
//              holding only `private` or `protected` in its class (and before a `public` line) is private.
//   package    a test file, a path under a package-only directory (Go, Java, Kotlin internal/; Rust src/bin/), a program file (Go
//              `package main`, Rust main.rs and build.rs) or a crate with no library target (Rust) keeps a definition inside its
//              package: declared, never API.
// FLOORS, stated: the words must sit on the definition's own line (a modifier on a line above is unread); a Rust method of a trait
// impl (`impl T for X`) carries no `pub` and reads private; a Swift `public extension` does not lend its members `public`; a JS
// `module.exports = { a, b }` object is no export list (ES `export`, export lists and `exports.NAME =` are); a Python `__all__` built by anything but one
// literal list is no list (the name rule applies); a Ruby `private :name` call is unread, and a section line inside a nested class
// also closes the outer class's later members.
#include "infra/profileScope.h"   // PROFILE_SCOPE_DESCRIBE — compiled out unless -DRIPWIRE_PROFILE=ON
#include "docparse.h"   // docparse::detail::readWholeFile — the canonical whole-file read
#include "filter.h"     // isTestPath
#include "graph.h"      // namespaceCompatible: what a type definition is
#include "langfacts.h"
#include "model.h"
#include "infra/namesplit.h"  // isIdentChar
#include "infra/sortutil.h"   // svLess
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw
{
namespace publicapi
{

// What one file says about its own surface, read once per file.
struct ApiFile
{
    std::string_view              rel;                  // root-relative path
    std::string_view              src;                  // the whole file; empty = unread, and every word reads as absent
    std::span<const std::string_view> listed;           // sorted: names an export list (`export { a }`) or the name list (`__all__`) holds
    bool                          hasNameList = false;  // the file's name list is one literal: a top-level name outside it is not API
    bool                          packageOnly = false;  // a test file, a package-only directory, a program file, a crate with no library
};

// The enclosing definition, when there is one. `present` false = a top-level definition.
struct Enclosing
{
    bool present     = false;
    bool declared    = false;   // the owner's own Verdict
    bool api         = false;
    bool isInterface = false;   // an interface, trait or protocol: its members take its visibility
    bool inCallable  = false;   // the definition sits inside a function body
    std::uint32_t ownerStart = 0;   // the owner's first byte: a section line (Ruby `private`) between it and a member governs the member
};

struct Verdict
{
    bool declared = false;   // the definition's own export mark (or, for a member that follows its class, its class's)
    bool api      = false;   // part of the public API: declared, outside every package-only shape, and its owner is API too
};

// The first occurrence of `name` in `text` as a whole identifier (`pub` is not the start of `public`).
inline std::size_t wordAt( std::string_view text, std::string_view name ) noexcept
{
    const auto ident = []( char c ) noexcept { return namesplit::isIdentChar( c ) || c == '$'; };   // JS names may hold '$'
    for( std::size_t at = name.empty() ? std::string_view::npos : text.find( name ); at != std::string_view::npos; at = text.find( name, at + 1 ) )
    {
        const std::size_t after = at + name.size();
        if( ( at == 0 || !ident( text[at - 1] ) ) && ( after == text.size() || !ident( text[after] ) ) )
        {
            return at;
        }
    }
    return std::string_view::npos;
}

// The words before a definition's name on its own line, cut at the last `{`, `}` or `;`: `pub(crate)` is one word.
inline std::string_view headBeforeName( const Symbol& s, std::string_view src ) noexcept
{
    if( s.sigStartByte >= src.size() )
    {
        return {};
    }
    const std::size_t sigEnd   = std::min<std::size_t>( std::max( s.sigEndByte, s.sigStartByte ), src.size() );
    const std::string_view bare = std::string_view( s.name ).substr( 0, s.name.find( '/' ) );   // Elixir names carry their arity (`f/2`); the source spells `f`
    const std::size_t nameAt   = wordAt( src.substr( s.sigStartByte, sigEnd - s.sigStartByte ), bare );
    const std::size_t stop     = nameAt == std::string_view::npos ? s.sigStartByte : s.sigStartByte + nameAt;
    const std::size_t newline  = stop == 0 ? std::string_view::npos : src.rfind( '\n', stop - 1 );
    std::size_t       from     = newline == std::string_view::npos ? 0 : newline + 1;
    const std::size_t brace    = src.substr( from, stop - from ).find_last_of( "{};" );
    from = brace == std::string_view::npos ? from : from + brace + 1;
    return src.substr( from, stop - from );
}

// Does `head` hold one of `words` as a whole word? A word ending in '(' matches every word it starts (`pub(crate)`); `exports.` needs
// no prefix rule, since the head stops at the name, so `exports.f`'s head word is `exports.` itself.
inline bool headHolds( std::string_view head, std::span<const std::string_view> words ) noexcept
{
    std::size_t at = 0;
    while( at < head.size() )
    {
        while( at < head.size() && ( head[at] == ' ' || head[at] == '\t' || head[at] == '\r' ) )
        {
            ++at;
        }
        std::size_t end   = at;
        int         depth = 0;
        while( end < head.size() && ( depth > 0 || ( head[end] != ' ' && head[end] != '\t' && head[end] != '\r' ) ) )
        {
            depth += head[end] == '(' && end > at ? 1 : head[end] == ')' ? -1 : 0;   // a word's OWN opening paren is a Lisp form: `(defn-`
            ++end;
        }
        const std::string_view word = head.substr( at, end - at );
        const bool             hit  = std::ranges::any_of( words, [&]( std::string_view w )
                                                           { return w.ends_with( '(' ) ? word.starts_with( w ) : word == w; } );
        if( !word.empty() && hit )
        {
            return true;
        }
        at = end;
    }
    return false;
}

// `name` carries the private prefix, and is not protocol (`__init__` opens and closes with the prefix doubled).
inline bool privateName( std::string_view name, std::string_view prefix ) noexcept
{
    if( prefix.empty() || !name.starts_with( prefix ) )
    {
        return false;
    }
    const std::size_t p = prefix.size();
    const auto doubledAt = [&]( std::size_t at ) noexcept { return name.substr( at, p ) == prefix && name.substr( at + p, p ) == prefix; };
    return !( name.size() > 4 * p && doubledAt( 0 ) && doubledAt( name.size() - 2 * p ) );
}

// A type definition: a class, struct, named type or interface (graph.h's one statement of it, the Type role).
inline bool isTypeDef( SymKind k ) noexcept
{
    return namespaceCompatible( RefRole::Type, k );
}

// THE DECISION. `s` is a definition of `f`, `e` its enclosing definition (absent for a top-level one).
// Ruby: does a section line (a line holding only `private` or `protected`) between the owner's start and the member's, not reopened
// by a later `public` line, make the member private? Each line's text is trimmed of blanks and a trailing `#` comment.
inline bool inPrivateSection( std::string_view src, std::size_t from, std::size_t to, const ApiSurface& row ) noexcept
{
    if( row.privateSections.empty() || to > src.size() || from >= to )
    {
        return false;
    }
    bool closed = false;
    for( std::size_t ls = from; ls < to; )
    {
        const std::size_t le   = std::min( src.find( '\n', ls ), to );
        std::string_view  line = src.substr( ls, le - ls );
        ls = le + 1;
        line = line.substr( 0, std::min( line.find( '#' ), line.size() ) );
        const std::size_t b = line.find_first_not_of( " \t\r" );   // the set `e` uses: a blank CRLF line ("\r") takes the empty branch, never npos - 0 + 1
        const std::size_t e = line.find_last_not_of( " \t\r" );
        line = b == std::string_view::npos ? std::string_view() : line.substr( b, e - b + 1 );
        closed = std::ranges::contains( row.privateSections, line ) || ( closed && !std::ranges::contains( row.publicSections, line ) );
    }
    return closed;
}

inline Verdict judge( const Symbol& s, const ApiFile& f, const Enclosing& e ) noexcept
{
    const ApiSurface& row = langFacts( s.lang ).api;
    if( s.kind == SymKind::Section || s.kind == SymKind::ModuleScope )
    {
        return {};   // a markdown heading / a file's module scope: neither is a code contract
    }
    if( row.mark == ApiMark::HeaderFile )
    {
        // The header convention, unchanged: every definition in a header is the surface, whatever its linkage or class access; an
        // entry-point word (a Metal kernel) makes one outside a header the surface too. A C-family definition's own export mark is
        // its linkage, which the --for unused table reads itself (forunused.h isPublicDef: quality::symbolHasStaticLinkage).
        const bool header = std::ranges::any_of( row.headers, [&]( std::string_view x ) { return f.rel.ends_with( x ); } );
        const bool entry  = !row.words.empty() && std::ranges::any_of( row.wordFiles, [&]( std::string_view x ) { return f.rel.ends_with( x ); } )
                         && headHolds( headBeforeName( s, f.src ), row.words );
        return { .declared = header || entry, .api = header || entry };
    }
    if( row.mark == ApiMark::Unread || row.mark == ApiMark::None || e.inCallable )
    {
        return {};
    }
    const bool             member = e.present;
    const std::string_view head   = row.mark == ApiMark::CapitalName ? std::string_view() : headBeforeName( s, f.src );
    if( headHolds( head, row.privateWords ) || privateName( s.name, row.privateNamePrefix )
        || privateName( scopeLastSegment( s.scope ), row.privateNamePrefix ) || ( !row.nameList.empty() && s.name == row.nameList )
        || ( member && inPrivateSection( f.src, e.ownerStart, s.sigStartByte, row ) ) )
    {
        return {};   // the name list itself is the list, not a member of it
    }
    const bool packageWord = headHolds( head, row.packageWords );
    bool       declared    = false;
    switch( row.mark )
    {
        case ApiMark::Keyword:
            declared = packageWord || headHolds( head, row.words )
                    || ( !member && rw::sortutil::binarySearch( f.listed, std::string_view( s.name ), sortutil::svLess ) )
                    || ( !member && !row.declarationFiles.empty() && f.rel.ends_with( row.declarationFiles ) )
                    || ( member && ( row.membersByOwner || e.isInterface ) && e.declared );
            break;
        case ApiMark::Default:
            declared = !member || e.declared;   // nothing opts out, so a member of a private class is as private as its class
            break;
        case ApiMark::CapitalName:
            declared = !s.name.empty() && strkern::isAsciiUpper( s.name.front() );
            break;
        default:
            break;
    }
    const bool unlisted = !member && f.hasNameList && !rw::sortutil::binarySearch( f.listed, std::string_view( s.name ), sortutil::svLess );
    const bool ownerCap = !member || row.mark == ApiMark::CapitalName || e.api;
    return { .declared = declared, .api = declared && !packageWord && !f.packageOnly && !unlisted && ownerCap };
}

// ---- the file's facts ----------------------------------------------------------------------------------------------------------

// The quoted names of the module-level literal list `name = [ "a", "b" ]` (or a tuple), after any annotation; nullopt when the
// first such assignment is anything but one literal list (a concatenation, a call, a comprehension), so the name rule stays.
inline std::optional<std::vector<std::string_view>> literalNameList( std::string_view src, std::size_t at )
{
    const std::size_t eq = src.find( '=', at );
    if( eq == std::string_view::npos )
    {
        return std::nullopt;
    }
    std::size_t p = src.find_first_not_of( " \t", eq + 1 );
    if( p == std::string_view::npos || ( src[p] != '[' && src[p] != '(' ) )
    {
        return std::nullopt;
    }
    const char                    close = src[p] == '[' ? ']' : ')';
    std::vector<std::string_view> names;
    for( ++p; p < src.size(); ++p )
    {
        const char c = src[p];
        if( c == close )
        {
            const std::size_t after = src.find_first_not_of( " \t\r", p + 1 );
            if( after != std::string_view::npos && src[after] != '\n' && src[after] != '#' )
            {
                return std::nullopt;   // `[ … ] + other`: not one literal
            }
            return names;
        }
        if( c == '"' || c == '\'' )
        {
            const std::size_t end = src.find( c, p + 1 );
            if( end == std::string_view::npos )
            {
                return std::nullopt;
            }
            names.push_back( src.substr( p + 1, end - p - 1 ) );
            p = end;
        }
        else if( c == '#' )
        {
            p = std::min( src.find( '\n', p ), src.size() );
        }
        else if( c != ',' && c != ' ' && c != '\t' && c != '\n' && c != '\r' )
        {
            return std::nullopt;
        }
    }
    return std::nullopt;
}

// A line of `src` that is exactly `line`, or `line` followed by a blank or a comment.
inline bool opensWithLine( std::string_view src, std::string_view line ) noexcept
{
    for( std::size_t at = src.find( line ); at != std::string_view::npos; at = src.find( line, at + 1 ) )
    {
        const std::size_t after = at + line.size();
        if( ( at == 0 || src[at - 1] == '\n' ) && ( after == src.size() || src[after] == ' ' || src[after] == '\t' || src[after] == '\r' || src[after] == '\n' || src[after] == '/' ) )
        {
            return true;
        }
    }
    return false;
}

inline bool underPackageDir( std::string_view rel, std::span<const std::string_view> dirs ) noexcept
{
    for( const std::string_view d : dirs )
    {
        for( std::size_t at = rel.find( d ); at != std::string_view::npos; at = rel.find( d, at + 1 ) )
        {
            if( ( at == 0 || rel[at - 1] == '/' ) && at + d.size() < rel.size() && rel[at + d.size()] == '/' )
            {
                return true;
            }
        }
    }
    return false;
}

// A `[lib]` table header on its own line (comments and spacing allowed): `[lib]`, `[ lib ]`.
inline bool cargoHasLib( std::string_view toml ) noexcept
{
    for( std::size_t ls = 0; ls < toml.size(); )
    {
        const std::size_t le = std::min( toml.find( '\n', ls ), toml.size() );
        std::string_view  t  = toml.substr( ls, le - ls );
        ls = le + 1;
        const std::size_t b = t.find_first_not_of( " \t" );
        t = b == std::string_view::npos ? std::string_view() : t.substr( b );
        if( !t.starts_with( '[' ) || t.starts_with( "[[" ) )
        {
            continue;
        }
        const std::size_t close = t.find( ']' );
        t = t.substr( 1, close == std::string_view::npos ? std::string_view::npos : close - 1 );
        const std::size_t first = t.find_first_not_of( " \t" );
        const std::size_t last  = t.find_last_not_of( " \t" );
        if( first != std::string_view::npos && t.substr( first, last - first + 1 ) == "lib" )
        {
            return true;
        }
    }
    return false;
}

// THE HOOK (Rust), and why it is no column: whether a crate has consumers is written in its Cargo manifest, beside the code, not in
// any definition. The nearest Cargo.toml at or above `fileAbs`'s directory, no higher than `stopAbs` (empty = the filesystem root),
// decides: a `[lib]` table or a src/lib.rs is a library target. An unreadable manifest hedges toward a library. No manifest found
// answers `noManifest`: the api-surface kind reads such a file as a library (report rather than hide); the --for unused table's
// `api` hedge does not (forunused.h inRustLibCrate).
inline bool rustLibraryTargetAbove( std::string_view fileAbs, std::string_view stopAbs, bool noManifest )
{
    namespace fs = std::filesystem;
    std::string     dir( fileAbs );
    std::error_code ec;
    for( std::size_t sl = dir.rfind( '/' ); sl != std::string::npos && sl > 0 && sl >= stopAbs.size(); sl = dir.rfind( '/' ) )
    {
        dir.resize( sl );
        if( fs::is_regular_file( dir + "/Cargo.toml", ec ) )
        {
            const std::optional<std::string> toml = docparse::detail::readWholeFile( dir + "/Cargo.toml" );
            return fs::is_regular_file( dir + "/src/lib.rs", ec ) || !toml || cargoHasLib( *toml );
        }
    }
    return noManifest;
}

// The facts of the file holding definitions `ids`, for its language's row. `listed` holds the names its export lists hold (JsExport
// bindings) and receives the name list's; the answer's `listed` views it, sorted. `libraryTarget`: the Rust hook's answer for the file.
inline ApiFile apiFileOf( const IngestResult& ing, std::span<const NodeId> ids, std::string_view rel, std::string_view src, std::vector<std::string_view>& listed,
                          bool libraryTarget )
{
    ApiFile out{ .rel = rel, .src = src };
    Lang lang = Lang::Unknown;
    for( const NodeId i : ids )
    {
        const Symbol& s = ing.symbols[i];
        lang = s.lang;
        const ApiSurface& row = langFacts( s.lang ).api;
        if( !row.nameList.empty() && s.name == row.nameList && s.scope.empty() && s.kind == SymKind::Var )
        {
            const std::optional<std::vector<std::string_view>> names = literalNameList( src, s.sigStartByte );
            out.hasNameList = names.has_value();
            if( names )
            {
                listed.insert( listed.end(), names->begin(), names->end() );
            }
            break;
        }
    }
    std::ranges::sort( listed, sortutil::svLess );
    out.listed = listed;
    const ApiSurface& row = langFacts( lang ).api;
    const std::size_t      slash = rel.rfind( '/' );
    const std::string_view base  = slash == std::string_view::npos ? rel : rel.substr( slash + 1 );   // no npos + 1: the integer sanitizer traps the wrap
    out.packageOnly = isTestPath( rel ) || underPackageDir( rel, row.packageDirs ) || ( !row.packageLine.empty() && opensWithLine( src, row.packageLine ) )
                   || std::ranges::contains( row.programFiles, base ) || ( row.libraryTarget && !libraryTarget );
    return out;
}

// Does the row need the file's text? HeaderFile reads it only for an entry-point word or a `static`; Unread and None never.
inline bool rowReadsText( const ApiSurface& row ) noexcept
{
    return row.mark != ApiMark::Unread && row.mark != ApiMark::None;
}

// ---- every definition of a tree: the api-surface kind's input ------------------------------------------------------------------

// The root-relative spelling of an indexed path (the path itself when it does not sit under `root`).
inline std::string_view relativeTo( std::string_view path, std::string_view root ) noexcept
{
    while( root.size() > 1 && root.ends_with( '/' ) )
    {
        root.remove_suffix( 1 );
    }
    if( !root.empty() && root != "." && path.starts_with( root ) && path.size() > root.size() && path[root.size()] == '/' )
    {
        return path.substr( root.size() + 1 );
    }
    return path.starts_with( "./" ) ? path.substr( 2 ) : path;
}

// The export-list names of every file (JsExport bindings: the local name and the exported one), sorted by file then name.
inline std::vector<std::pair<std::uint32_t, std::string_view>> exportNamesByFile( const IngestResult& ing )
{
    std::vector<std::pair<std::uint32_t, std::string_view>> exports;
    for( const Binding& b : ing.bindings )
    {
        if( b.kind == LocalBindKind::JsExport )
        {
            exports.emplace_back( b.fileId, std::string_view( b.var ) );
            if( !std::string_view( b.importedName ).empty() )
            {
                exports.emplace_back( b.fileId, std::string_view( b.importedName ) );
            }
        }
    }
    std::ranges::sort( exports, []( const auto& a, const auto& b ) { return a.first != b.first ? a.first < b.first : sortutil::svLess( a.second, b.second ); } );
    return exports;
}

// The definitions of each file to judge: every file, or (`only` non-empty) just the files holding those nodes.
inline std::vector<std::vector<NodeId>> defsByFile( const IngestResult& ing, std::span<const NodeId> only )
{
    std::vector<std::uint8_t> wanted( ing.files.size(), only.empty() ? 1 : 0 );
    for( const NodeId i : only )
    {
        if( i < ing.symbols.size() && ing.symbols[i].fileId < wanted.size() )
        {
            wanted[ ing.symbols[i].fileId ] = 1;
        }
    }
    std::vector<std::vector<NodeId>> byFile( ing.files.size() );
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        if( ing.symbols[i].fileId < byFile.size() && wanted[ ing.symbols[i].fileId ] != 0 )
        {
            byFile[ ing.symbols[i].fileId ].push_back( i );
        }
    }
    return byFile;
}

// Sorts `ids` (one file's definitions) by start, widest first, and answers each one's enclosing definition: the innermost whose span
// holds its start; else, for a scoped member declared outside its type's body (a Rust impl block, a Go receiver), the type of that
// name in this file; else kNoNode. parent[k] belongs to ids[k].
inline std::vector<NodeId> enclosingOf( const IngestResult& ing, std::vector<NodeId>& ids )
{
    std::ranges::sort( ids, [&]( NodeId a, NodeId b )
                       {
        const Symbol& x = ing.symbols[a];
        const Symbol& y = ing.symbols[b];
        return x.sigStartByte != y.sigStartByte ? x.sigStartByte < y.sigStartByte : x.endByte != y.endByte ? x.endByte > y.endByte : a < b; } );
    std::vector<std::pair<std::string_view, NodeId>> types;
    for( const NodeId i : ids )
    {
        if( isTypeDef( ing.symbols[i].kind ) )
        {
            types.emplace_back( ing.symbols[i].name, i );
        }
    }
    std::ranges::sort( types, []( const auto& a, const auto& b ) { return a.first != b.first ? sortutil::svLess( a.first, b.first ) : a.second < b.second; } );
    std::vector<NodeId> parent( ids.size(), kNoNode );
    std::vector<NodeId> open;   // the definitions whose span is still open at the current start
    for( std::size_t k = 0; k < ids.size(); ++k )
    {
        const Symbol& s = ing.symbols[ ids[k] ];
        while( !open.empty() && ing.symbols[ open.back() ].endByte <= s.sigStartByte )
        {
            open.pop_back();
        }
        parent[k] = open.empty() ? kNoNode : open.back();
        if( parent[k] == kNoNode && !s.scope.empty() )
        {
            const std::string_view tail = scopeLastSegment( s.scope );
            const auto hit = rw::sortutil::lowerBound( types, tail, sortutil::svLess, &std::pair<std::string_view, NodeId>::first );
            parent[k] = hit != types.end() && hit->first == tail && hit->second != ids[k] ? hit->second : kNoNode;
        }
        if( s.endByte > s.sigStartByte )
        {
            open.push_back( ids[k] );
        }
    }
    return parent;
}

// Judges one file's definitions (`ids` and `parent` from enclosingOf), owners first: a containment parent starts earlier, a
// scope-named type may not, so an owner is judged on demand (a cycle reads the owner as absent). Writes Verdict::api into `out`.
inline void judgeFileDefs( const IngestResult& ing, std::span<const NodeId> ids, std::span<const NodeId> parent, const ApiFile& file, std::vector<std::uint8_t>& out )
{
    std::vector<Verdict>      verdict( ids.size() );
    std::vector<std::uint8_t> state( ids.size(), 0 );   // 0 unjudged, 1 in progress, 2 judged
    std::vector<std::pair<NodeId, std::size_t>> slots;
    for( std::size_t k = 0; k < ids.size(); ++k )
    {
        slots.emplace_back( ids[k], k );
    }
    std::ranges::sort( slots );
    const auto slot = [&]( NodeId id ) { return rw::sortutil::lowerBound( slots, id, {}, &std::pair<NodeId, std::size_t>::first )->second; };
    const auto judgeAt = [&]( auto&& self, std::size_t k ) -> Verdict
    {
        if( state[k] == 2 )
        {
            return verdict[k];
        }
        state[k] = 1;
        Enclosing e;
        if( parent[k] != kNoNode )
        {
            const Symbol& p = ing.symbols[ parent[k] ];
            const std::size_t pk = slot( parent[k] );
            e.inCallable = p.kind == SymKind::Function || p.kind == SymKind::Method;
            if( isTypeDef( p.kind ) && state[pk] != 1 )
            {
                const Verdict pv = self( self, pk );
                e = { .present = true, .declared = pv.declared, .api = pv.api, .isInterface = p.kind == SymKind::Interface, .ownerStart = p.sigStartByte };
            }
        }
        verdict[k] = judge( ing.symbols[ ids[k] ], file, e );
        state[k]   = 2;
        return verdict[k];
    };
    for( std::size_t k = 0; k < ids.size(); ++k )
    {
        out[ ids[k] ] = judgeAt( judgeAt, k ).api ? 1 : 0;
    }
}

// One byte per node: 1 = part of the public API (Verdict::api). Each file is read at most once, and only when its row reads text.
// `only` non-empty: judge just the files holding those nodes (--edit-check asks about one definition); other bytes stay 0.
// An unreadable file reads as empty text: no word, list or package line of its own (each row's default for a definition).
// What apiByNode reads for every file: the export names, the root, and the root's absolute spelling (the Cargo.toml walk's stop).
struct ApiTree
{
    std::vector<std::pair<std::uint32_t, std::string_view>> exports;
    std::string_view                                        root;
    std::string                                             rootAbs;
};
inline ApiTree apiTreeOf( const IngestResult& ing, std::string_view root )
{
    namespace fs = std::filesystem;
    std::error_code ec;
    ApiTree tree{ exportNamesByFile( ing ), root, root.empty() ? std::string() : fs::absolute( fs::path( std::string( root ) ), ec ).lexically_normal().generic_string() };
    while( tree.rootAbs.size() > 1 && tree.rootAbs.back() == '/' )
    {
        tree.rootAbs.pop_back();   // root `.` normalizes to "/cwd/": the Cargo.toml walk stops above stopAbs.size(), so a kept slash skipped the root manifest
    }
    return tree;
}

// What one file's decision needs: nothing (no definition, or a row that reads no text), no text (a header outside the row's word
// files: apiJudgeFile's `src` is never read), or the file's text.
enum class ApiFileNeeds : std::uint8_t
{
    Nothing,
    NoText,
    Text,
};
inline ApiFileNeeds apiFileNeeds( const IngestResult& ing, std::string_view root, std::uint32_t f, std::span<const NodeId> ids )
{
    if( ids.empty() )
    {
        return ApiFileNeeds::Nothing;
    }
    const ApiSurface row = langFacts( ing.symbols[ ids.front() ].lang ).api;   // a copy of spans over static tables
    if( !rowReadsText( row ) )
    {
        return ApiFileNeeds::Nothing;
    }
    const std::string_view rel = relativeTo( ing.files[f], root );
    if( row.mark == ApiMark::HeaderFile && !std::ranges::any_of( row.wordFiles, [&]( std::string_view x ) { return rel.ends_with( x ); } ) )
    {
        return ApiFileNeeds::NoText;
    }
    return ApiFileNeeds::Text;
}

// One file's decisions into out[ ids ] (each node of file f, so files may be judged on several threads at once). `ids` is
// file f's definitions (enclosingOf reorders them); `src` its text, read only when apiFileNeeds says Text.
inline void apiJudgeFile( const IngestResult& ing, const ApiTree& tree, std::uint32_t f, std::vector<NodeId>& ids, std::string_view src, std::vector<std::uint8_t>& out )
{
    namespace fs = std::filesystem;
    const ApiFileNeeds needs = apiFileNeeds( ing, tree.root, f, ids );
    if( needs == ApiFileNeeds::Nothing )
    {
        return;
    }
    const ApiSurface       row = langFacts( ing.symbols[ ids.front() ].lang ).api;
    const std::string_view rel = relativeTo( ing.files[f], tree.root );
    if( needs == ApiFileNeeds::NoText )
    {
        for( const NodeId i : ids )   // a header needs no text, and outside wordFiles only a header is API
        {
            out[i] = judge( ing.symbols[i], ApiFile{ .rel = rel }, {} ).api ? 1 : 0;
        }
        return;
    }
    std::vector<std::string_view> names;
    const auto fileIdOf = &std::pair<std::uint32_t, std::string_view>::first;   // the file id, never the name, is the key here
    for( auto it = rw::sortutil::lowerBound( tree.exports, f, std::ranges::less{}, fileIdOf ); it != tree.exports.end() && it->first == f; ++it )
    {
        names.push_back( it->second );
    }
    std::error_code ec;
    const bool library = !row.libraryTarget
                      || rustLibraryTargetAbove( fs::absolute( fs::path( ing.files[f] ), ec ).lexically_normal().generic_string(), tree.rootAbs, true );
    const ApiFile file = apiFileOf( ing, ids, rel, src, names, library );
    const std::vector<NodeId> parent = enclosingOf( ing, ids );
    judgeFileDefs( ing, ids, parent, file, out );
}

inline std::vector<std::uint8_t> apiByNode( const IngestResult& ing, std::string_view root, std::span<const NodeId> only = {} )
{
    PROFILE_SCOPE_DESCRIBE( "publicapi: apiByNode (public surface decision per symbol)" );
    std::vector<std::uint8_t> out( ing.symbols.size(), 0 );
    const ApiTree tree = apiTreeOf( ing, root );
    std::vector<std::vector<NodeId>> byFile = defsByFile( ing, only );
    for( std::uint32_t f = 0; f < byFile.size(); ++f )
    {
        std::string src;
        if( apiFileNeeds( ing, root, f, byFile[f] ) == ApiFileNeeds::Text )
        {
            src = docparse::detail::readWholeFile( ing.files[f] ).value_or( std::string() );
        }
        apiJudgeFile( ing, tree, f, byFile[f], src, out );
    }
    return out;
}

// The languages a delta touched whose surface no row reads (ApiMark::Unread, code languages only): one bit per Lang.
inline bool surfaceUnread( Lang l ) noexcept
{
    const LangFacts& facts = langFacts( l );
    return facts.api.mark == ApiMark::Unread && !facts.notCode;
}

// `mask`'s languages as their short tags, comma-joined in enum order ("proto").
inline std::string unreadLangList( std::uint32_t mask )
{
    std::string out;
    for( std::size_t l = 0; l < kLangCount; ++l )
    {
        if( ( mask >> l ) & 1u )
        {
            out += out.empty() ? "" : ",";
            out += langTag( static_cast<Lang>( l ) );
        }
    }
    return out;
}

} // namespace publicapi
} // namespace rw
