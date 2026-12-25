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
// EXPERIMENT, OFF unless RIPWIRE_INFILE="<files>,<rows>,<ladder%>" parses in range (the rank is then byte-identical to
// what it was before this header existed). The class-member ladder below is the part that is on by default.

#include "infra/emit.h"   // rw::emitTo — a rejected RIPWIRE_INFILE is config feedback, reported in every build flavour
#include "infra/tablelookup.h"   // inSet — the kind tables below
#include "mention.h"      // parseCappedCsvPair — the shared "<a>,<b>" env grammar
#include "model.h"
#include "siblift.h"      // siblift_detail::dirOf — a type's partner files share its directory
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <string>
#include <string_view>
#include <utility>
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
inline constexpr InFileLiftParams kInFileDefault   = {};   // OFF by default: an experiment until a train run supports a setting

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
        if( !strkern::isAsciiDigit( c ) ) { return {}; }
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
inline constexpr std::array<SymKind, 5> kBodiedDefKinds = { SymKind::Function, SymKind::Method, SymKind::Class, SymKind::Struct, SymKind::Interface };
// the type rows whose member functions the class-member lift places
inline constexpr std::array<SymKind, 3> kTypeRowKinds   = { SymKind::Class, SymKind::Struct, SymKind::Interface };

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
        if( rank[i] > 0.f && s.fileId < isTopFile.size() && isTopFile[ s.fileId ] && bestOf[ s.fileId ] != i && rw::inSet( kBodiedDefKinds, s.kind )
            && isDefinitionNotDeclaration( s ) )   // a prototype is no editable definition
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

// ── CLASS-MEMBER LADDER ─────────────────────────────────────────────────────────────────────────────────────────────
// A type row that ranks near the top is a CONTAINER: the words matched the class, and the place to read or edit is one
// of its member functions, whose own rows sit far down the list behind every other file's best row. Each type row
// among the top `seeds` rows therefore brings its best-matching member functions (own score positive, best first, at
// most `members`) to the slots directly BELOW it. The type row itself does not move, nothing rises above it, and a
// member the words never touched stays where it was — so the first row, the file order and the set of types shown
// are all unchanged; only what follows a type row is.
// A member is a function or method of the same file that lies inside the type's own byte span, or (languages whose
// methods are written outside the type body) whose scope is the type's name — in the type's own file, or in a file of
// the same language that shares its stem or its directory (C++'s build.h/build.cc and include/X.hpp/src/X.cpp, a Go
// package's other files), where an out-of-line definition lives — in a language that writes them (LangFacts::outOfLineMembers;
// a Python class in a sibling file that shares the name is another class). Only a member that owns a body rises: a header
// declaration is not where the code is. A constructor or destructor (named for the type) never rises: its only
// lexical evidence is the type's own name, which already placed the type row. A bodyless type row (a forward declaration)
// is no container and seeds nothing.
// RIPWIRE_CLSMEM="<seeds>,<members>" overrides the default; RIPWIRE_CLSMEM=0 turns it off.
struct ClassMemberParams
{
    std::size_t seeds   = 0;   // top-ranked rows scanned for type rows; 0 = off
    std::size_t members = 0;   // member functions raised per type row
};

inline constexpr std::size_t       kClassMemberMaxSeeds   = 40;
inline constexpr std::size_t       kClassMemberMaxMembers = 8;
inline constexpr ClassMemberParams kClassMemberDefault    = { 10, 5 };
inline constexpr float             kClassMemberStep       = 0.999f;   // slot j = type score * step^(j+1): directly below, in order

// unset = the default; "0" = off; "<seeds>,<members>" in range = those; anything else is reported and the lift is off
inline ClassMemberParams classMemberParams()
{
    const char* env = std::getenv( "RIPWIRE_CLSMEM" );
    if( !env || std::string_view( env ) == "0" )
    {
        return env ? ClassMemberParams{} : kClassMemberDefault;
    }
    const auto [ seeds, members ] = parseCappedCsvPair( std::string_view( env ), kClassMemberMaxSeeds, kClassMemberMaxMembers );
    if( seeds > 0 && members > 0 )
    {
        return { seeds, members };
    }
    rw::emitTo( stderr, "ripwire: RIPWIRE_CLSMEM is set but malformed or out of range (want \"<seeds 1-40>,<members 1-8>\", or 0) — class-member lift OFF\n" );
    return {};
}

// A constructor or destructor: a function named for its type (C++/Java/C# `X`, C++ `~X`).
inline bool isTypeLifecycle( const Symbol& s, const Symbol& type ) noexcept
{
    const std::string_view n = s.name;
    return n == type.name || ( n.size() == type.name.size() + 1 && n.front() == '~' && n.substr( 1 ) == type.name );
}

// A type row that can seed the ladder: a class/struct/interface DEFINITION. A bodyless type row (`class Widget;`, a forward
// declaration) contains nothing: the members of the type it names belong to its definition's row, which lifts them when it is a
// seed. Seeded, the partner-file rule (same directory, scope == the name) put the definition's in-body methods below a declaration
// in another header (defoverdeclcheck (g): z_widget.hpp's advance/count under m_more.hpp's `class Widget;`).
inline bool isContainerTypeRow( const Symbol& s ) noexcept
{
    return rw::inSet( kTypeRowKinds, s.kind ) && isDefinitionNotDeclaration( s );
}

// Where an out-of-line member of a type in file `typeFile` can live: a file sharing its stem (build.h / build.cc,
// include/X.hpp / src/X.cpp) or its directory (a Go package).
inline bool isMemberPartnerFile( const IngestResult& ing, std::uint32_t typeFile, std::uint32_t other ) noexcept
{
    const std::string_view a = ing.files[typeFile];
    const std::string_view b = ing.files[other];
    return mention_detail::pathStem( a ) == mention_detail::pathStem( b ) || siblift_detail::dirOf( a ) == siblift_detail::dirOf( b );
}

// The member functions of type row `seed` that may rise below it (see the header): positive-scored, bodied, not the
// type's constructor/destructor; inside the type's span in its own file, or scoped to the type in its own file or a partner.
inline void collectTypeMembers( const IngestResult& ing, const std::vector<float>& rank, NodeId seed, std::vector<NodeId>& members )
{
    const Symbol&     cls = ing.symbols[seed];
    const std::size_t N   = ing.symbols.size();
    members.clear();
    const auto eligible = [ & ]( const Symbol& s, NodeId m )
    {
        return ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && rank[m] > 0.f && isDefinitionNotDeclaration( s ) && !isTypeLifecycle( s, cls );
    };
    // symbols[] is dense per file (ids are assigned file by file), so the file's rows are the contiguous run around the seed
    NodeId first = seed;
    while( first > 0 && ing.symbols[first - 1].fileId == cls.fileId )
    {
        --first;
    }
    for( NodeId m = first; m < N && ing.symbols[m].fileId == cls.fileId; ++m )
    {
        const Symbol& s      = ing.symbols[m];
        const bool    inside = s.sigStartByte > cls.sigStartByte && s.sigStartByte < cls.endByte;
        if( m != seed && eligible( s, m ) && ( inside || ( !s.scope.empty() && s.scope == cls.name ) ) )
        {
            members.push_back( m );
        }
    }
    // out-of-line definitions in the type's partner files (same language, same stem or same directory) — only where the language
    // writes methods outside the type body; elsewhere a sibling file's same-named class is another class
    if( !langFacts( cls.lang ).outOfLineMembers )
    {
        return;
    }
    for( NodeId m = 0; m < N; ++m )
    {
        const Symbol& s = ing.symbols[m];
        if( s.fileId != cls.fileId && s.lang == cls.lang && eligible( s, m ) && scopeLastSegment( s.scope ) == cls.name
            && isMemberPartnerFile( ing, cls.fileId, s.fileId ) )
        {
            members.push_back( m );
        }
    }
}

// Returns how many member rows actually rose.
inline std::uint32_t applyClassMemberLift( const IngestResult& ing, std::vector<float>& rank, const ClassMemberParams& p )
{
    const std::size_t N = ing.symbols.size();
    if( p.seeds == 0 || p.members == 0 || rank.size() != N || N == 0 )
    {
        return 0;
    }
    std::vector<NodeId> top;
    for( NodeId i = 0; i < N; ++i )
    {
        if( rank[i] > 0.f ) { top.push_back( i ); }
    }
    const auto        byScore = [ & ]( NodeId a, NodeId b ) { return rank[a] != rank[b] ? rank[a] > rank[b] : a < b; };
    const std::size_t seedCount = std::min( p.seeds, top.size() );
    std::partial_sort( top.begin(), top.begin() + std::ptrdiff_t( seedCount ), top.end(), byScore );
    top.resize( seedCount );

    // Every seed's members are chosen from the scores as they stood BEFORE any slot was written (targets), so the result
    // does not depend on the order the seeds are visited in.
    std::vector<std::pair<NodeId, float>> targets;
    std::vector<NodeId>                   members;
    for( const NodeId seed : top )
    {
        const Symbol& cls = ing.symbols[seed];
        if( !isContainerTypeRow( cls ) )
        {
            continue;
        }
        collectTypeMembers( ing, rank, seed, members );
        const std::size_t take = std::min( p.members, members.size() );
        std::partial_sort( members.begin(), members.begin() + std::ptrdiff_t( take ), members.end(), byScore );
        float slot = rank[seed];
        for( std::size_t j = 0; j < take; ++j )
        {
            slot *= kClassMemberStep;
            targets.emplace_back( members[j], slot );
        }
    }
    std::uint32_t moved = 0;
    for( const auto& [ m, slot ] : targets )
    {
        if( slot > rank[m] )
        {
            rank[m] = slot;
            ++moved;
        }
    }
    return moved;
}

inline std::string classMemberLiftNote( std::uint32_t moved )
{
    return moved == 0 ? std::string{}
                      : std::format( " [class members: {} member function{} of the top-ranked type rows placed directly below their type's row]",
                                     moved, moved == 1 ? "" : "s" );
}

// The header note for a lift that moved something ("" otherwise — silence means nothing happened).
inline std::string inFileLiftNote( std::uint32_t moved )
{
    return moved == 0 ? std::string{}
                      : std::format( " [in-file lift: {} more definition{} of the top-ranked files raised to just below their own file's best row]",
                                     moved, moved == 1 ? "" : "s" );
}

} // namespace rw
