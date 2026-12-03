#pragma once
// selectorrecover.h — X2 INLINE-GUARD 3b NOTFOUND (owner OK 12-02): a symbol verb given a FILE PATH or a receiver spelling answers in
// the same call instead of with a not-found page.
//
// WHY. In the L4 census 5 of 42 non-answers were not-found pages for a selector the index could resolve: an agent passed the file it
// was reading (`--callers=src/utils/url.ts`) or the Go receiver spelling it read in a stack trace (`--callers='(*Context).Plan'`).
// A not-found page carries a pointer (near=, next=), and pointers are followed about 1 % of the time (X2 nextadopt.out), so the
// recovery runs here, in the call that missed.
//
// THE RULE. Only a selector that binds NOTHING as typed is recovered, so no selector that answered before answers differently.
//   * Spelling: `(*T).m`, `(T).m`, `(&T).m` (also behind a package: `pkg.(*T).m`) read as `T.m` (`pkg.T.m`), and a trailing `()` is
//     dropped. The resolver's own qualified tiers then bind it. An unknown qualifier is still refused: the qualifier is never dropped
//     (test/qualendpointcheck.sh (h)).
//   * File: a selector naming one indexed file (its root-relative path, or a unique path suffix that starts at a '/': impactPathSelect,
//     the --impact=PATH rule) answers for that file's definitions: --defs with each definition name spelled FILE:NAME, --callers with
//     the definitions another file calls.
// RIPWIRE_NOTFOUND_RECOVER=0 restores the not-found page byte for byte.
#include "graph.h"                 // selectorRootTail, rootRelPath
#include "infra/envnumber.h"       // readEnvNumber — the shared knob reader
#include "infra/namesplit.h"        // isIdentChar — the ONE ASCII identifier byte
#include "model.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// ON unless RIPWIRE_NOTFOUND_RECOVER=0.
[[nodiscard]] inline bool notFoundRecoverOn() noexcept
{
    return !readEnvNumber( "RIPWIRE_NOTFOUND_RECOVER" ).isZero();
}

// IMPACT-PATH (GRAPH-SCALE flood): the one indexed file a selector names. The file is matched by its root-relative path (a leading ./
// or the root itself stripped), else by a unique path suffix that starts at a '/'. Several suffix matches name none: `firstOfMany`
// is the first of them by path and `matches` counts them.
struct ImpactPathSelect
{
    std::uint32_t file      = kNoFile;   // the one file named, kNoFile when none or several
    std::string   firstOfMany;           // several suffix matches: the first, root-relative (the near= retry)
    std::size_t   matches   = 0;
    bool          suffix    = false;     // the file was found by a path suffix, not the whole path
};

inline ImpactPathSelect impactPathSelect( const IngestResult& ing, std::string_view spec )
{
    ImpactPathSelect sel;
    // The root's own spellings (as typed, from the cwd, absolute: graph.h selectorRootTail), so `$PWD/lib/core.h` under
    // `ripwire .` reads as lib/core.h
    if( const std::string_view tail = selectorRootTail( ing, spec ); !tail.empty() )
    {
        spec = tail;
    }
    else if( !ing.crawlRoot.empty() && spec.size() > ing.crawlRoot.size() && spec.substr( 0, ing.crawlRoot.size() ) == ing.crawlRoot
             && spec[ ing.crawlRoot.size() ] == '/' )
    {
        spec.remove_prefix( ing.crawlRoot.size() + 1 );
    }
    while( spec.size() > 2 && spec.substr( 0, 2 ) == "./" )
    {
        spec.remove_prefix( 2 );
    }
    if( spec.empty() || spec.back() == '/' )
    {
        return sel;
    }
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view rel = rootRelPath( ing, f );
        if( rel == spec )
        {
            return ImpactPathSelect{ f, {}, 1, false };   // an exact path is never ambiguous
        }
        if( rel.size() > spec.size() && rel[ rel.size() - spec.size() - 1 ] == '/' && rel.substr( rel.size() - spec.size() ) == spec )
        {
            if( sel.matches++ == 0 || rel < sel.firstOfMany )
            {
                sel.file        = f;
                sel.firstOfMany = std::string( rel );
            }
        }
    }
    sel.suffix = true;
    if( sel.matches != 1 )
    {
        sel.file = kNoFile;
    }
    return sel;
}

// The spelling a receiver-form selector is read as: `(*T).m` / `(T).m` / `(&T).m` → `T.m` (any package prefix kept), and a trailing
// `()` dropped. "" when the selector has neither form, so a caller never retries the spelling it already tried.
[[nodiscard]] inline std::string receiverSpelling( std::string_view spec )
{
    std::string out( spec );
    if( out.size() > 2 && out.ends_with( "()" ) )
    {
        out.resize( out.size() - 2 );
    }
    if( const std::size_t open = out.find( '(' ); open != std::string::npos )
    {
        const std::size_t close = out.find( ')', open );
        std::size_t       from  = open + 1;
        while( from < close && ( out[ from ] == '*' || out[ from ] == '&' ) )
        {
            ++from;
        }
        const bool atStart = open == 0 || out[ open - 1 ] == '.';
        if( close == std::string::npos || !atStart || from == close || close + 1 >= out.size() || out[ close + 1 ] != '.' )
        {
            return {};
        }
        out = out.substr( 0, open ) + out.substr( from, close - from ) + out.substr( close + 1 );
    }
    if( out == spec || out.empty() || out.find_first_of( "()*& " ) != std::string::npos )
    {
        return {};
    }
    return out;
}

// A definition of `file` a FILE:NAME selector spells: its name a bare identifier (letters, digits, `_`, `$`), not a synthesized row
// such as <file-scope>.
[[nodiscard]] inline bool spellableDefIn( const Symbol& s, std::uint32_t file ) noexcept
{
    const auto identByte = []( char c ) { return namesplit::isIdentChar( c ) || c == '$'; };
    return s.fileId == file && !s.name.empty() && std::ranges::all_of( s.name, identByte );
}

// The distinct definition names of `file`, in order of first definition line, each once.
[[nodiscard]] inline std::vector<std::string> fileDefNames( const IngestResult& ing, std::uint32_t file )
{
    std::vector<const Symbol*> defs;
    for( const Symbol& s : ing.symbols )
    {
        if( spellableDefIn( s, file ) )
        {
            defs.push_back( &s );
        }
    }
    std::ranges::stable_sort( defs, []( const Symbol* a, const Symbol* b ) { return a->line < b->line; } );
    std::vector<std::string> names;
    for( const Symbol* s : defs )
    {
        if( std::ranges::find( names, s->name ) == names.end() )
        {
            names.push_back( s->name );
        }
    }
    return names;
}

// Every definition of `file` a FILE:NAME selector spells, in id order.
[[nodiscard]] inline std::vector<NodeId> fileDefinitions( const IngestResult& ing, std::uint32_t file )
{
    std::vector<NodeId> out;
    for( const Symbol& s : ing.symbols )
    {
        if( spellableDefIn( s, file ) )
        {
            out.push_back( s.id );
        }
    }
    return out;
}

// The definitions of `file` that a definition in ANOTHER file calls, in id order (the resolver's order).
[[nodiscard]] inline std::vector<NodeId> fileCalledDefs( const IngestResult& ing, const Graph& g, std::uint32_t file )
{
    std::vector<NodeId> out;
    const auto*         ro = g.inEdges.rowOffsets();
    const auto*         ci = g.inEdges.colIndices();
    for( const Symbol& s : ing.symbols )
    {
        if( s.fileId != file )
        {
            continue;
        }
        for( std::uint32_t k = ro[ s.id ]; k < ro[ s.id + 1 ]; ++k )
        {
            if( const NodeId c = ci[ k ]; c < ing.symbols.size() && ing.symbols[ c ].fileId != file )
            {
                out.push_back( s.id );
                break;
            }
        }
    }
    return out;
}

}   // namespace rw
