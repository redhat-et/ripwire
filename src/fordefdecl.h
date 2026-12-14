#pragma once

// fordefdecl.h — DEFINITION INHERITS DECLARATION on the routed --for lens: a C-family definition takes the lexical evidence of its
// header declaration.
//
// The question it answers: in C, C++ and Objective-C the prose that names what a function does is the doc comment on its
// DECLARATION in the header; the DEFINITION the task changes is a bare body in the source file. So a prose task's words hit the
// header row and the source file lands ten to fifty files down. The pair is one function; the evidence one half carries is the
// other half's too.
//
// WHAT IT DOES. A function or method definition in a C-family source file takes max( its own score, the score of a same-name
// function declaration in its TWIN header ) and is placed just above that declaration: the inherited score is the smallest float
// above the declaration's, so the definition sits directly above its declaration and below every row that outscored it. The
// header row keeps its own score (it is lifted past, never demoted). When the twin header holds a same-name declaration in the
// definition's own innermost scope (`Widget::rebuildAtlas` beside `class Widget { void rebuildAtlas(); }`) only those donate; when
// none does (an export-macro class head the extractor scoped to the namespace, a C header), every same-name declaration does.
// A definition whose path tier differs from its declaration's (filter.h rankTierMultiplierOf) keeps its own tier: the inherited
// score is rescaled by the ratio of the two multipliers.
//
// THE TWIN. A header (langfacts.h kApiHeaderExts: .h .hpp .hh .hxx .cuh) and a source (resolve.h cxxSourceFile: .c .cc .cpp .cxx
// .c++ .cu .m .mm .C) with the same stem, whose directories share the longest trailing run of components among all of that
// header's same-stem sources, with a unique winner — include/SFML/Graphics/Sprite.hpp pairs with src/SFML/Graphics/Sprite.cpp
// (two shared components) and not with examples/Sprite.cpp (none). A tie is no twin. No include graph is read: a tree that
// includes its own headers with angle brackets resolves none of them (resolve.h leaves angle includes alone), and stem plus path
// tail agreed with the include-based pairing on 145 of 146 headers where both could be read (sprint073 round-3 analysis).
// Test paths (filter.h isTestPath) take no part: a test is neither a header's twin nor a competitor that breaks its tie, and a
// test-scoped definition (isTestSymbol) is never raised.
//
// MEASURED (sprint073 round 3, 2026-12-12, graph pull and every default pass on). cppbench SFML, 120 commits, real binary against
// its own base: strict file@10 41 -> 48 (+7/-0), file@1 16 -> 22 (+6/-0), file@5 31 -> 37 (+6/-0), any@10 68 -> 76 (+8/-0), MRR
// 0.291 -> 0.379. LocBench, all 560 (tune 243 + holdout 317): zero file@k flips; fn@5 +1/-0 on tune. The analyst's simulation on
// stored rankings had predicted 41 -> 49 (+9/-1), with the same +9/-1 on the header-inclusive metric, so the gain is not bought
// by pushing never-gold headers down.
//
// Routed prose path only (the subtoken+body ranker); the name-exact route scores a definition and its declaration by the same name
// already. Runs right after the lexical pass, before fusion and the mention anchor: it corrects lexical evidence, it is not a lift
// over the evidence. RIPWIRE_DEFDECL=0 turns it off (byte-identical to the ranking without this pass).

#include "model.h"
#include "filter.h"            // isTestPath / isTestSymbol
#include "langfacts.h"         // kApiHeaderExts — the C-family header extensions
#include "resolve.h"           // cxxSourceFile — the C-family translation-unit extensions
#include "siblift.h"           // siblift_detail::dirOf — the ONE "directory of a path" primitive (and mention.h's pathStem / baseNameOf)
#include "infra/namesplit.h"   // afterLast — a scope's innermost component
#include "infra/sortutil.h"    // equalRange / svLess
#include "infra/flagswitch.h"  // flagOverEnvOn — the env kill switch every default-ON switch shares
#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>
#include <vector>

namespace rw
{

// Default ON; exactly RIPWIRE_DEFDECL=0 turns it off (the shared env kill-switch rule, with no flag).
inline bool defDeclOn() noexcept
{
    return flagOverEnvOn( {}, "on", "RIPWIRE_DEFDECL" );
}

struct DefDeclTwin
{
    std::uint32_t source = 0;   // the implementation file
    std::uint32_t header = 0;   // its twin header
};

struct DefDeclInfo
{
    std::uint32_t symbolCount = 0;   // definitions whose score rose
    std::uint32_t fileCount   = 0;   // source files holding one
};

namespace defdecl_detail
{

inline bool isCFamilyHeader( std::string_view path ) noexcept
{
    return std::ranges::any_of( kApiHeaderExts, [ & ]( std::string_view ext ) { return path.ends_with( ext ); } );
}

// The trailing directory components two paths share: include/SFML/Graphics/Sprite.hpp and src/SFML/Graphics/Sprite.cpp share 2.
inline int sharedDirTail( std::string_view a, std::string_view b ) noexcept
{
    int shared = 0;
    for( std::string_view da = siblift_detail::dirOf( a ), db = siblift_detail::dirOf( b ); !da.empty() && !db.empty();
         da = siblift_detail::dirOf( da ), db = siblift_detail::dirOf( db ) )
    {
        if( mention_detail::baseNameOf( da ) != mention_detail::baseNameOf( db ) )
        {
            break;
        }
        ++shared;
    }
    return shared;
}

// One donating declaration: a positive-scored bodyless function row of a twin header.
struct Donor
{
    std::uint32_t    file;
    std::string_view name;
    std::string_view innerScope;
    NodeId           id;
};

} // namespace defdecl_detail

// Every (source, header) twin of the tree, sorted by source then header. Empty when the tree has no C-family pair.
inline std::vector<DefDeclTwin> defDeclTwins( const IngestResult& ing )
{
    struct StemFile
    {
        std::string_view stem;
        std::string_view path;
        std::uint32_t    file;
        bool             header;
    };
    std::vector<StemFile> cFiles;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view p      = rootRelPath( ing, f );
        const bool             header = defdecl_detail::isCFamilyHeader( p );
        if( ( header || cxxSourceFile( p ) ) && !isTestPath( p ) )
        {
            cFiles.push_back( { mention_detail::pathStem( p ), p, f, header } );
        }
    }
    std::sort( cFiles.begin(), cFiles.end(), []( const StemFile& a, const StemFile& b )
               { return sortutil::svLess( a.stem, b.stem ) || ( a.stem == b.stem && a.file < b.file ); } );
    std::vector<DefDeclTwin> twins;
    for( std::size_t groupStart = 0, groupEnd = 0; groupStart < cFiles.size(); groupStart = groupEnd )
    {
        for( groupEnd = groupStart + 1; groupEnd < cFiles.size() && cFiles[ groupEnd ].stem == cFiles[ groupStart ].stem; ++groupEnd )
        {
        }
        for( std::size_t h = groupStart; h < groupEnd; ++h )
        {
            if( !cFiles[ h ].header )
            {
                continue;
            }
            int           bestTail = -1, atBest = 0;
            std::uint32_t bestFile = 0;
            for( std::size_t c = groupStart; c < groupEnd; ++c )
            {
                if( cFiles[ c ].header )
                {
                    continue;
                }
                const int tail = defdecl_detail::sharedDirTail( cFiles[ h ].path, cFiles[ c ].path );
                if( tail > bestTail )
                {
                    bestTail = tail;
                    bestFile = cFiles[ c ].file;
                    atBest   = 1;
                }
                else if( tail == bestTail )
                {
                    ++atBest;
                }
            }
            if( atBest == 1 )
            {
                twins.push_back( { bestFile, cFiles[ h ].file } );
            }
        }
    }
    std::sort( twins.begin(), twins.end(), []( const DefDeclTwin& a, const DefDeclTwin& b ) { return a.source != b.source ? a.source < b.source : a.header < b.header; } );
    return twins;
}

// The pass. `tierMul` is the per-symbol path tier the lexical pass applied (nullptr = 1.0 everywhere). Returns what it raised.
inline DefDeclInfo applyDefinitionInheritsDeclaration( const IngestResult& ing, std::vector<float>& lensRank, const std::vector<float>* tierMul )
{
    using defdecl_detail::Donor;
    DefDeclInfo out;
    if( lensRank.empty() || lensRank.size() != ing.symbols.size() )
    {
        return out;   // the graph pull's and the sibling lift's guard: no per-symbol rank, nothing to raise
    }
    const std::vector<DefDeclTwin> twins = defDeclTwins( ing );
    if( twins.empty() )
    {
        return out;
    }
    // a function or method row: the shapes a declaration/definition pair takes
    const auto callable = []( const Symbol& s ) noexcept { return s.kind == SymKind::Function || s.kind == SymKind::Method; };
    // per file: bit 1 = a twin header (its declarations donate), bit 2 = a twin source (its definitions inherit)
    std::vector<std::uint8_t> role( ing.files.size(), 0 );
    for( const DefDeclTwin& t : twins )
    {
        role[ t.header ] |= 1;
        role[ t.source ] |= 2;
    }
    std::vector<Donor> donors;
    for( NodeId id = 0; id < ing.symbols.size(); ++id )
    {
        const Symbol& s = ing.symbols[ id ];
        if( ( role[ s.fileId ] & 1 ) != 0 && lensRank[ id ] > 0.f && callable( s ) && !isDefinitionNotDeclaration( s ) )
        {
            donors.push_back( { s.fileId, s.name, namesplit::afterLast( s.scope, "::" ), id } );
        }
    }
    if( donors.empty() )
    {
        return out;
    }
    const auto donorLess = []( const Donor& a, const Donor& b ) { return a.file != b.file ? a.file < b.file : sortutil::svLess( a.name, b.name ); };
    std::sort( donors.begin(), donors.end(), [ & ]( const Donor& a, const Donor& b ) { return donorLess( a, b ) || ( !donorLess( b, a ) && a.id < b.id ); } );
    const auto tierOf = [ & ]( NodeId id ) { return tierMul != nullptr && id < tierMul->size() ? ( *tierMul )[ id ] : 1.f; };

    std::vector<char> raisedFile( ing.files.size(), 0 );
    for( NodeId id = 0; id < ing.symbols.size(); ++id )
    {
        const Symbol& s = ing.symbols[ id ];
        if( ( role[ s.fileId ] & 2 ) == 0 || !callable( s ) || !isDefinitionNotDeclaration( s ) || isTestSymbol( ing, id ) )
        {
            continue;
        }
        const std::string_view inner = namesplit::afterLast( s.scope, "::" );
        float                  scoped = 0.f, any = 0.f;
        const auto [ twinLo, twinHi ] = sortutil::equalRange( twins.begin(), twins.end(), DefDeclTwin{ s.fileId, 0 },
                                                              []( const DefDeclTwin& a, const DefDeclTwin& b ) { return a.source < b.source; } );
        for( auto t = twinLo; t != twinHi; ++t )
        {
            const auto [ lo, hi ] = sortutil::equalRange( donors.begin(), donors.end(), Donor{ t->header, s.name, {}, 0 }, donorLess );
            for( auto d = lo; d != hi; ++d )
            {
                const float tierDonor = tierOf( d->id );
                const float inherited = tierDonor > 0.f ? lensRank[ d->id ] * ( tierOf( id ) / tierDonor ) : 0.f;
                any                   = std::max( any, inherited );
                if( d->innerScope == inner )
                {
                    scoped = std::max( scoped, inherited );
                }
            }
        }
        const float donor  = scoped > 0.f ? scoped : any;
        const float placed = std::nextafter( donor, std::numeric_limits<float>::infinity() );   // directly above, a tie included
        if( donor > 0.f && placed > lensRank[ id ] )
        {
            lensRank[ id ] = placed;
            ++out.symbolCount;
            if( raisedFile[ s.fileId ] == 0 )
            {
                raisedFile[ s.fileId ] = 1;
                ++out.fileCount;
            }
        }
    }
    return out;
}

} // namespace rw
