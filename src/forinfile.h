#pragma once

// forinfile.h — FN-IN-FILE (sprint073, 2026-12-11): the top-ranked FILES surface more of their own definitions.
//
// The routed --for rank is per symbol, and a file's rank is its best symbol's. On issue-shaped tasks the file is
// found far more often than the function inside it: the definition that has to change is often not the one the
// words hit hardest, it is the second or fourth best match of the same file, and those rows sit behind the single
// best rows of twenty other files. This stage gives each of the top `files` files a short SLOT LADDER below its own
// best row: its next `rows` best-matching definitions (by their own lexical score — name, doc and body — and only
// when that score is positive) are raised to at least best * (ladder/100)^(j+1), j = 0 for the first.
//
// What it cannot do, by construction:
//   - reorder FILES: a raised row stays strictly below its own file's best row, so every file's first appearance
//     in the ranked list keeps its place relative to every other file's;
//   - invent evidence: a definition the query's words never touched (score 0) is never raised;
//   - reorder a file's own rows: the ladder is filled in the file's own score order.
// It needs every candidate's true score, so the caller scores exhaustively (no MaxScore pruning) when it is on.
//
// RIPWIRE_INFILE="<files>,<rows>,<ladder%>" overrides the default; RIPWIRE_INFILE=0 turns the stage off (the rank is
// then byte-identical to what it was before this header existed).

#include "infra/emit.h"   // rw::emitTo — a rejected RIPWIRE_INFILE is config feedback, reported in every build flavour
#include "model.h"
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <string_view>
#include <vector>

namespace rw
{

struct InFileLiftParams
{
    std::size_t files  = 0;   // top-ranked files that get a ladder; 0 = the stage is off
    std::size_t rows   = 0;   // definitions raised per file (the file's best row is not one of them)
    std::size_t ladder = 0;   // percent: slot j sits at best * (ladder/100)^(j+1)
};

inline constexpr std::size_t      kInFileMaxFiles  = 20;   // env values outside the ranges mean OFF, never a clamp-and-guess
inline constexpr std::size_t      kInFileMaxRows   = 8;
inline constexpr InFileLiftParams kInFileDefault   = { 3, 2, 90 };

// "<files>,<rows>,<ladder%>" — {0,0,0} for anything malformed or out of range.
inline InFileLiftParams inFileParamsParse( std::string_view s )
{
    std::size_t v[3]  = { 0, 0, 0 };
    std::size_t field = 0;
    bool        digit = false;
    for( const char c : s )
    {
        if( c == ',' )
        {
            if( !digit || ++field > 2 ) { return {}; }
            digit = false;
            continue;
        }
        if( c < '0' || c > '9' ) { return {}; }
        v[field] = v[field] * 10 + std::size_t( c - '0' );
        digit    = true;
        if( v[field] > 100 ) { return {}; }
    }
    if( field != 2 || !digit || v[0] < 1 || v[0] > kInFileMaxFiles || v[1] < 1 || v[1] > kInFileMaxRows || v[2] < 1 || v[2] > 99 )
    {
        return {};
    }
    return { v[0], v[1], v[2] };
}

inline InFileLiftParams inFileParams()
{
    const char* env = std::getenv( "RIPWIRE_INFILE" );
    if( !env )
    {
        return kInFileDefault;
    }
    if( std::string_view( env ) == "0" )
    {
        return {};
    }
    const InFileLiftParams p = inFileParamsParse( std::string_view( env ) );
    if( p.files == 0 )
    {
        rw::emitTo( stderr, "ripwire: RIPWIRE_INFILE is set but malformed or out of range (want \"<files 1-20>,<rows 1-8>,<ladder% 1-99>\", or 0) — in-file lift OFF\n" );
    }
    return p;
}

// A definition with a body of its own: the kinds an edit lands IN. Data rows (sections, keys, fields, variables)
// are left where the words put them.
inline bool inFileLiftKind( SymKind k ) noexcept
{
    return k == SymKind::Function || k == SymKind::Method || k == SymKind::Class || k == SymKind::Struct || k == SymKind::Interface;
}

// Apply the ladder to `rank` (size == ing.symbols.size()). Returns how many rows actually rose.
inline std::uint32_t applyInFileLift( const IngestResult& ing, std::vector<float>& rank, const InFileLiftParams& p )
{
    const std::size_t N = ing.symbols.size();
    if( p.files == 0 || p.rows == 0 || rank.size() != N || N == 0 )
    {
        return 0;
    }

    // each file's best row, in the list's own order (score desc, id asc)
    std::vector<NodeId> bestOf( ing.files.size(), kNoNode );
    for( NodeId i = 0; i < N; ++i )
    {
        const std::uint32_t f = ing.symbols[i].fileId;
        if( rank[i] > 0.f && f < bestOf.size() && ( bestOf[f] == kNoNode || rank[i] > rank[ bestOf[f] ] ) )
        {
            bestOf[f] = i;
        }
    }
    std::vector<NodeId> heads;
    for( const NodeId b : bestOf )
    {
        if( b != kNoNode ) { heads.push_back( b ); }
    }
    const auto        byScore   = [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; };
    const std::size_t fileCount = std::min( p.files, heads.size() );
    std::partial_sort( heads.begin(), heads.begin() + std::ptrdiff_t( fileCount ), heads.end(), byScore );
    heads.resize( fileCount );

    std::vector<char> isTopFile( ing.files.size(), 0 );
    for( const NodeId h : heads )
    {
        isTopFile[ ing.symbols[h].fileId ] = 1;
    }
    // the other positive-score definitions of those files, bucketed per file in one pass
    std::vector<std::vector<NodeId>> others( ing.files.size() );
    for( NodeId i = 0; i < N; ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( rank[i] > 0.f && s.fileId < isTopFile.size() && isTopFile[ s.fileId ] && bestOf[ s.fileId ] != i && inFileLiftKind( s.kind ) )
        {
            others[ s.fileId ].push_back( i );
        }
    }

    const float   step  = float( p.ladder ) / 100.f;
    std::uint32_t moved = 0;
    for( const NodeId h : heads )
    {
        std::vector<NodeId>& rows = others[ ing.symbols[h].fileId ];
        const std::size_t    take = std::min( p.rows, rows.size() );
        std::partial_sort( rows.begin(), rows.begin() + std::ptrdiff_t( take ), rows.end(), byScore );   // reads rank[] of THIS file's rows only: none raised yet
        float slot = rank[h];
        for( std::size_t j = 0; j < take; ++j )
        {
            slot *= step;
            if( slot > rank[ rows[j] ] )
            {
                rank[ rows[j] ] = slot;
                ++moved;
            }
        }
    }
    return moved;
}

// The header note for a lift that moved something ("" otherwise — silence means nothing happened).
inline std::string inFileLiftNote( std::uint32_t moved )
{
    if( moved == 0 )
    {
        return {};
    }
    char nb[ 160 ];
    rw::formatTo( nb, sizeof( nb ), " [in-file lift: {} more definition{} of the top-ranked files raised to just below their own file's best row]",
                  moved, moved == 1 ? "" : "s" );
    return nb;
}

} // namespace rw
