#pragma once
// forstage2learn.h — STAGE-2 SCORING: how stage 2 (forstage2.h) orders its neighbourhood, and the research surfaces around it.
//
// Two scorers. The LEARNED TABLE (the default): a regression-tree ensemble over the kStage2FeatCount signals below, fitted offline
// (LambdaMART, bench/stage2/train.py) on the vectors RIPWIRE_STAGE2_FEATURES=<file> writes, and compiled into the binary as
// stage2model_gen.h (bench/stage2/gen_header.py from bench/stage2/model.txt; the static_asserts below tie it to this feature order).
// RIPWIRE_STAGE2_MODEL=<file> (a dev surface) reads another table of the same format at run time. The HAND BLEND, -ln( 1 + place ) + weight
// * bodyScore / max (forstage2.h), is the baseline the table is measured against: RIPWIRE_STAGE2_MODEL=hand selects it, and a model file
// that cannot be read or fails validation is reported on stderr and falls back to it (DISCLOSE: the note names the fallback) rather than to
// the compiled table, so a broken experiment never passes for one that ran. Either way the re-sorted neighbourhood takes the head
// PROMOTE-ONLY (stage2Lead), and the answer's note names which scorer ran.
//
// THE SIGNALS, per neighbourhood row. A row with no body read (a class, a row of a file past the leading ones) reads 0 for every body
// signal and 1 for the size bucket. Every statistic is local to the leading files' bodies, like bodyScore's:
//   place and -ln(1+place); the file's rank among the files of the leading kStage2FileWindow rows; the rank inside its file among the
//   neighbourhood; a size bucket; has-a-body; BM25 (and / max); idf coverage of the task's terms (and / max, and / sqrt of the body's
//   distinct terms, and its percentile inside its length tercile); the in-file share and exclusivity of the covered terms; the name spelled
//   as a task word; reverse coverage (the share of the body's most file-specific terms the task names); rare-term overlap with the first
//   pass's top bodies, same file and other file; a name-family link to those bodies; callers' task terms the body lacks; and the task's
//   error-type names the body mentions.
// THE STRUCTURE COLUMNS (kS2Nested on, stage2StructureColumns): facts of the neighbourhood's own rows and paths, the same in every
// language, that a table weighs per language through the other signals: a row nested inside another function or method of the
// neighbourhood (a closure: the edited span is the OUTERMOST one) and how many rows one holds; a name the neighbourhood's other files also
// hold (a twin), in another directory, with a larger body (this row may declare what another file defines), a C-family header prototype
// whose definition is in a C-family source file; and each file's share of twin names and how many files they come from (an amalgamated
// copy restates several). A table reads the FIRST F features of the vector (22 <= F <= kStage2FeatCount): a 22-feature table never reads
// them, so it ranks exactly as it did before they existed.
// THE TITLE COLUMN (kS2TitleCover, stage2title.h): the share of the row's name, scope, file-stem and directory words, weighted by rarity
// among the candidates, that the task's first line spells. A table of 30 or fewer features never reads it.
// DETERMINISTIC: every loop runs in body or neighbourhood order; ties fall back to place; the ensemble sums int64 fixed point in tree order.
#include "forstage2.h"
#include "infra/Diagnostics.h" // DISCLOSE: an unusable model file falls back to the hand blend
#include "infra/emit.h"
#include "infra/namesplit.h" // forEachRunOf, afterLast: task identifiers and path parts
#include "infra/ownedfile.h"
#include "infra/sortutil.h"
#include "learnedtrees.h" // LearnedTrees, --explain-model / --explain-rank (the generic read-back)
#include "model.h"
#include "stage2model_gen.h" // the compiled learned table
#include "stage2title.h"     // title_cover: the task's first line against a row's name and qualifier words

#include <algorithm>
#include <array>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <format>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace rw
{
enum Stage2Feat : std::uint32_t
{
    kS2NegLogPlace,
    kS2Place,
    kS2FileRank,
    kS2InFileRank,
    kS2SizeBucket,
    kS2HasBody,
    kS2Body,
    kS2BodyRel,
    kS2Cover,
    kS2CoverRel,
    kS2CoverSqrt,
    kS2CoverSqrtRel,
    kS2CoverBand,
    kS2Share,
    kS2Exclusive,
    kS2NameInTask,
    kS2RevCover,
    kS2AnchorSame,
    kS2AnchorCross,
    kS2Family,
    kS2CallerTerms,
    kS2ErrorType,
    kS2Nested,
    kS2NInner,
    kS2TwinFiles,
    kS2TwinOtherDir,
    kS2TwinBigger,
    kS2DeclDefElsewhere,
    kS2FileTwinShare,
    kS2FileTwinFiles,
    kS2TitleCover,
    kStage2FeatCount
};
// The first kStage2FeatCountV1 features are the vector the first tables were trained on: the narrowest table the loader accepts.
inline constexpr std::uint32_t kStage2FeatCountV1 = kS2Nested;

inline constexpr std::array<std::string_view, kStage2FeatCount> kStage2FeatNames = {
    "neglogplace", "place", "filerank", "infilerank", "sizebucket", "hasbody", "body", "body_rel", "cover", "cover_rel", "cover_sqrt",
    "cover_sqrt_rel", "cover_band", "share", "exclusive", "name_in_task", "revcover", "anchor_same", "anchor_cross", "family", "caller_terms",
    "error_type", "nested", "n_inner", "twin_files", "twin_otherdir", "twin_bigger", "decl_def_elsewhere", "file_twin_share", "file_twin_files",
    "title_cover" };

// What each signal measures, by index (the THE SIGNALS paragraph above, one line each): --explain-model prints them beside the names.
inline constexpr std::array<std::string_view, kStage2FeatCount> kStage2FeatMeanings = {
    "-ln(1 + place): the row's place before the pass, log-scaled",
    "the row's 0-based place in the order before the pass",
    "the rank of the row's file among the files of the leading rows",
    "the row's rank inside its file among the neighbourhood",
    "floor(log2(1 + body lines)), capped at 6; 1 when no body was read",
    "1 when the row's body was read",
    "BM25 of the task's terms in the body",
    "body / the best body score of the neighbourhood",
    "idf coverage of the task's terms in the body",
    "cover / the neighbourhood's highest cover",
    "cover / sqrt of the body's distinct terms",
    "cover_sqrt / the neighbourhood's highest",
    "cover's percentile inside the body's length tercile",
    "the in-file share of the covered task terms (files of 4+ bodies)",
    "exclusivity of the covered task terms in the file (terms at most 2 bodies use)",
    "1 when the row's name is spelled as a task word",
    "the share of the body's 8 most file-specific terms the task names",
    "rare-term overlap with the first pass's top bodies in the same file",
    "rare-term overlap with the first pass's top bodies in other files",
    "a name-family link to the first pass's top bodies",
    "idf of task terms the body's best-covering callers use and it lacks",
    "the task's error-type names the body uses, each 1 / ln(2 + bodies using it)",
    "1 when the row starts inside another function or method row of the neighbourhood (same file, after its first line, by its last)",
    "ln(1 + neighbourhood rows of the same file inside this function or method row)",
    "ln(1 + other files of the neighbourhood holding a row of the same leaf name)",
    "1 when one of those files is in another directory",
    "1 when one of those files holds that name with a larger size bucket",
    "1 for a C-family header row of size bucket <= 1 whose name a C-family source file of the neighbourhood holds with a larger one",
    "the share of the row's file's neighbourhood rows whose leaf name another file of the neighbourhood holds",
    "ln(1 + other files those names come from)",
    "the idf share of the row's name, scope, file-stem and last-two-directory words that the task's first line spells (loosely)" };

inline constexpr std::uint32_t kStage2Anchors       = 3;     // the first pass's top bodies the overlap and family signals compare with
inline constexpr double        kStage2AnchorBody    = 3.0;   // the first pass: -ln(1+place) + 3 * body / max + 2 * has-a-body
inline constexpr double        kStage2AnchorHasBody = 2.0;
inline constexpr double        kStage2RareShare     = 0.02;  // a rare term: in at most max( 3, 2% ) of the bodies
inline constexpr double        kStage2RareMinDf     = 3.0;
inline constexpr std::size_t   kStage2RevCoverTerms = 8;     // reverse coverage reads the body's 8 most file-specific terms
inline constexpr std::size_t   kStage2CallerRows    = 5;     // caller terms read the 5 best-covering callers
inline constexpr std::uint32_t kStage2ShareMinRows  = 4;     // in-file share needs a file of 4+ bodies
inline constexpr std::uint32_t kStage2ExclusiveDf   = 2;     // exclusive: a term at most 2 bodies of the file use
inline constexpr double        kStage2SizeBuckets   = 6.0;
inline constexpr std::uint32_t kStage2NoFileRank    = std::uint32_t( kStage2FileWindow );
inline constexpr std::uint32_t kStage2MaxTreeDepth  = 16;
inline constexpr std::uint32_t kStage2MaxTrees      = 4096;
inline constexpr std::uint32_t kStage2MaxNodes      = 1u << 20;
inline constexpr std::uint32_t kStage2MaxLeafShift  = 30;
inline constexpr std::string_view kStage2ModelSchema = "ripwire.stage2_trees/v1";

namespace stage2detail
{
inline double idfOf( double n, double df ) noexcept { return std::log( 1.0 + ( n - df + 0.5 ) / ( df + 0.5 ) ); }

inline std::string lowerAscii( std::string_view s )
{
    std::string out( s );
    std::ranges::transform( out, out.begin(), []( char c ) { return isUpper( c ) ? char( c - 'A' + 'a' ) : c; } );
    return out;
}

// A symbol name's leaf, the spelling every name signal reads: the part after the last `.` or `:` (`webpackDevServer.config` -> `config`,
// `project.entry-points."kedro.hooks"` -> `hooks"`, `a::b` -> `b`), else the whole name. Quotes stay, and `#` is not a separator
// (`#queryCache` stays whole) — exactly what the training dumps' binary did (bench/stage2/DATA_LOCK.json; test/forstage2check.sh arm N).
inline std::string_view leafName( std::string_view name ) noexcept
{
    const std::size_t at = name.find_last_of( ".:" );
    return at == std::string_view::npos ? name : name.substr( at + 1 );
}

// A name's lowercased parts: each identifier run (a name like `operator<` or `~Buffer` also holds other bytes, which stage2Parts never
// sees), split at '_', then at case changes.
inline std::vector<std::string> nameParts( std::string_view name )
{
    std::vector<std::string_view> parts;
    std::size_t                   i = 0;
    while( i < name.size() )
    {
        if( !isIdentChar( name[i] ) || name[i] == '_' )
        {
            ++i;
            continue;
        }
        std::size_t j = i;
        while( j < name.size() && isIdentChar( name[j] ) && name[j] != '_' )
        {
            ++j;
        }
        stage2Parts( name.substr( i, j - i ), parts );
        i = j;
    }
    std::vector<std::string> out;
    for( const std::string_view part : parts )
    {
        out.push_back( lowerAscii( part ) );
    }
    return out;
}

// Two part lists of one size with exactly one part different.
inline bool onePartChanged( const std::vector<std::string>& a, const std::vector<std::string>& b )
{
    std::size_t diff = 0;
    for( std::size_t k = 0; k < a.size(); ++k )
    {
        diff += a[k] != b[k] ? 1u : 0u;
    }
    return diff == 1;
}

// `l` is `s` with one part added.
inline bool onePartAdded( const std::vector<std::string>& s, const std::vector<std::string>& l )
{
    if( l.size() != s.size() + 1 )
    {
        return false;
    }
    for( std::size_t skip = 0; skip < l.size(); ++skip )   // l without its part at `skip` is s
    {
        const auto at = std::ptrdiff_t( skip );
        if( std::equal( l.begin(), l.begin() + at, s.begin() ) && std::equal( l.begin() + at + 1, l.end(), s.begin() + at ) )
        {
            return true;
        }
    }
    return false;
}

// Two part lists one part apart: one part changed, or one part added or dropped.
inline bool onePartApart( const std::vector<std::string>& a, const std::vector<std::string>& b )
{
    if( a == b )
    {
        return false;
    }
    if( a.size() == b.size() )
    {
        return onePartChanged( a, b );
    }
    return a.size() < b.size() ? onePartAdded( a, b ) : onePartAdded( b, a );
}

// The task's error-type names: whole identifiers spelled Xxx…Error / Exception / Warning / Failure, as the vocabulary's ids (a name no
// body uses is not in it and cannot match), ascending.
inline std::vector<std::uint32_t> errorTypeIds( std::string_view task, const Stage2Vocab& vocab )
{
    static constexpr std::array<std::string_view, 4> kSuffix = { "Error", "Exception", "Warning", "Failure" };
    std::vector<std::uint32_t>                         ids;
    namesplit::forEachRunOf( task, []( std::string_view t, std::size_t i ) { return isIdentChar( t[i] ); },
                             [&]( std::string_view w, std::size_t )
                             {
                                 const bool alnum = std::ranges::none_of( w, []( char c ) { return c == '_'; } );
                                 const bool named = std::ranges::any_of( kSuffix, [&]( std::string_view s ) { return w.size() > s.size() && w.ends_with( s ); } );
                                 const auto id    = alnum && named && isUpper( w[0] ) ? vocab.find( lowerAscii( w ) ) : std::nullopt;
                                 if( id )
                                 {
                                     ids.push_back( *id );
                                 }
                             } );
    rw::sortutil::sortUnique( ids );
    return ids;
}

inline bool holds( const std::vector<std::uint32_t>& sortedWords, std::uint32_t w )
{
    return rw::sortutil::binarySearch( sortedWords, w );
}
} // namespace stage2detail

// The leading files' statistics every body signal reads.
struct Stage2Stats
{
    std::vector<double>        idfQ;    // per task term: idf over the bodies
    std::vector<double>        cover;   // per body: sum of idfQ over the task terms it uses
    std::vector<std::uint32_t> df;      // per vocabulary term: bodies using it
    std::vector<char>          isTask;  // per vocabulary term: a task term
};

// Per task term: how many of the bodies [from, to) use it.
inline std::vector<std::uint32_t> stage2TermDf( const std::vector<Stage2Body>& bodies, std::size_t from, std::size_t to, std::size_t termCount )
{
    std::vector<std::uint32_t> dfQ( termCount, 0u );
    for( std::size_t k = from; k < to; ++k )
    {
        for( std::size_t t = 0; t < termCount; ++t )
        {
            dfQ[t] += bodies[k].tf[t] > 0 ? 1u : 0u;
        }
    }
    return dfQ;
}

inline Stage2Stats stage2Stats( const std::vector<Stage2Body>& bodies, const std::vector<std::string>& q, const Stage2Vocab& vocab )
{
    Stage2Stats st { std::vector<double>( q.size(), 0.0 ), std::vector<double>( bodies.size(), 0.0 ), std::vector<std::uint32_t>( vocab.words.size(), 0u ),
                     std::vector<char>( vocab.words.size(), 0 ) };
    for( const Stage2Body& b : bodies )
    {
        for( const std::uint32_t w : b.words )
        {
            ++st.df[w];
        }
    }
    const std::vector<std::uint32_t> dfQ = stage2TermDf( bodies, 0, bodies.size(), q.size() );
    for( std::size_t t = 0; t < q.size(); ++t )
    {
        st.idfQ[t] = stage2detail::idfOf( double( bodies.size() ), double( dfQ[t] ) );
        if( const auto id = vocab.find( q[t] ) )
        {
            st.isTask[*id] = 1;
        }
    }
    for( std::size_t k = 0; k < bodies.size(); ++k )
    {
        for( std::size_t t = 0; t < q.size(); ++t )
        {
            st.cover[k] += bodies[k].tf[t] > 0 ? st.idfQ[t] : 0.0;
        }
    }
    return st;
}

// Each body's coverage as a percentile inside its third of the bodies by distinct-term count (0 for no coverage).
inline std::vector<double> stage2CoverBand( const std::vector<Stage2Body>& bodies, const std::vector<double>& cover )
{
    const std::size_t        n = bodies.size();
    std::vector<std::size_t> byLen( n );
    for( std::size_t k = 0; k < n; ++k )
    {
        byLen[k] = k;
    }
    std::ranges::sort( byLen, [&]( std::size_t a, std::size_t b ) { return bodies[a].words.size() != bodies[b].words.size() ? bodies[a].words.size() < bodies[b].words.size() : bodies[a].id < bodies[b].id; } );
    std::vector<double> band( n, 0.0 );
    for( std::size_t third = 0; third < 3; ++third )
    {
        const std::size_t   lo = third * n / 3;
        const std::size_t   hi = ( third + 1 ) * n / 3;
        std::vector<double> vals;
        for( std::size_t k = lo; k < hi; ++k )
        {
            vals.push_back( cover[byLen[k]] );
        }
        std::ranges::sort( vals );
        const double span = double( vals.size() > 1 ? vals.size() - 1 : 1 );
        for( std::size_t k = lo; k < hi; ++k )
        {
            const double c  = cover[byLen[k]];
            band[byLen[k]]  = c == 0.0 ? 0.0 : double( rw::sortutil::lowerBound( vals, c ) - vals.begin() ) / span;
        }
    }
    return band;
}

// In-file signals per body: share and exclusivity of the covered task terms, and reverse coverage.
struct Stage2InFile
{
    std::vector<double> share;
    std::vector<double> exclusive;
    std::vector<double> revCover;
};

// One body's reverse coverage: the share of its kStage2RevCoverTerms most file-specific terms (lowest in-file df, ties by id; its own name
// left out when no other body uses it) that are task terms.
inline double stage2RevCoverOf( const IngestResult& ing, const Stage2Body& body, const std::vector<std::uint32_t>& dfFile, const Stage2Stats& st, const Stage2Vocab& vocab )
{
    const auto                 own = vocab.find( stage2detail::lowerAscii( stage2detail::leafName( ing.symbols[body.id].name ) ) );
    std::vector<std::uint32_t> cand;
    for( const std::uint32_t w : body.words )
    {
        if( !( own && w == *own && st.df[w] == 1 ) )
        {
            cand.push_back( w );
        }
    }
    const std::size_t take = std::min( kStage2RevCoverTerms, cand.size() );
    std::ranges::partial_sort( cand, cand.begin() + std::ptrdiff_t( take ), [&]( std::uint32_t a, std::uint32_t b ) { return dfFile[a] != dfFile[b] ? dfFile[a] < dfFile[b] : a < b; } );
    const auto named = std::count_if( cand.begin(), cand.begin() + std::ptrdiff_t( take ), [&]( std::uint32_t w ) { return st.isTask[w] != 0; } );
    return take == 0 ? 0.0 : double( named ) / double( take );
}

// The end of the run of one file's bodies that starts at `from` (bodies come file by file).
inline std::size_t stage2FileRunEnd( const IngestResult& ing, const std::vector<Stage2Body>& bodies, std::size_t from )
{
    std::size_t to = from;
    while( to < bodies.size() && ing.symbols[bodies[to].id].fileId == ing.symbols[bodies[from].id].fileId )
    {
        ++to;
    }
    return to;
}

// Count (add) or uncount the words of the bodies [from, to) into the in-file document frequencies.
inline void stage2CountFileWords( const std::vector<Stage2Body>& bodies, std::size_t from, std::size_t to, std::vector<std::uint32_t>& dfFile, bool add )
{
    for( std::size_t k = from; k < to; ++k )
    {
        for( const std::uint32_t w : bodies[k].words )
        {
            if( add )
            {
                ++dfFile[w];
            }
            else
            {
                --dfFile[w];
            }
        }
    }
}

// The share and exclusivity of the covered task terms of the bodies [from, to) of one file (0 for a file of under kStage2ShareMinRows).
inline void stage2ShareExclusive( const std::vector<Stage2Body>& bodies, std::size_t from, std::size_t to, const Stage2Stats& st, Stage2InFile& out )
{
    if( to - from < kStage2ShareMinRows )
    {
        return;
    }
    const std::size_t                termCount = st.idfQ.size();
    const std::vector<std::uint32_t> dfQ       = stage2TermDf( bodies, from, to, termCount );
    for( std::size_t k = from; k < to; ++k )
    {
        for( std::size_t t = 0; t < termCount; ++t )
        {
            const double part = bodies[k].tf[t] > 0 ? st.idfQ[t] / double( dfQ[t] ) : 0.0;
            out.share[k] += part;
            out.exclusive[k] += dfQ[t] <= kStage2ExclusiveDf ? part : 0.0;
        }
    }
}

inline Stage2InFile stage2InFile( const IngestResult& ing, const std::vector<Stage2Body>& bodies, const Stage2Stats& st, const Stage2Vocab& vocab )
{
    Stage2InFile out { std::vector<double>( bodies.size(), 0.0 ), std::vector<double>( bodies.size(), 0.0 ), std::vector<double>( bodies.size(), 0.0 ) };
    std::vector<std::uint32_t> dfFile( vocab.words.size(), 0u );
    for( std::size_t from = 0; from < bodies.size(); )
    {
        const std::size_t to = stage2FileRunEnd( ing, bodies, from );
        stage2CountFileWords( bodies, from, to, dfFile, true );
        stage2ShareExclusive( bodies, from, to, st, out );
        for( std::size_t k = from; k < to; ++k )
        {
            out.revCover[k] = st.cover[k] > 0.0 ? stage2RevCoverOf( ing, bodies[k], dfFile, st, vocab ) : 0.0;
        }
        stage2CountFileWords( bodies, from, to, dfFile, false );
        from = to;
    }
    return out;
}

// The first pass's top bodies: the neighbourhood by -ln(1+place) + 3 * body / max + 2 * has-a-body, its leading kStage2Anchors rows that
// have a body (body indices).
inline std::vector<std::size_t> stage2Anchors( const Stage2Set& set, const std::vector<std::int32_t>& bodyAt, const std::vector<std::uint32_t>& place, double bestBody )
{
    std::vector<NodeId> ids = set.ids;
    std::vector<double> fp( bodyAt.size(), 0.0 );
    for( const NodeId id : ids )
    {
        const bool has = bodyAt[id] >= 0;
        fp[id]         = -std::log( 1.0 + double( place[id] ) ) + kStage2AnchorBody * set.bodyOf[id] / bestBody + ( has ? kStage2AnchorHasBody : 0.0 );
    }
    std::ranges::sort( ids, [&]( NodeId a, NodeId b ) { return fp[a] != fp[b] ? fp[a] > fp[b] : place[a] < place[b]; } );
    std::vector<std::size_t> anchors;
    for( std::size_t k = 0; k < ids.size() && k < kStage2Anchors; ++k )
    {
        if( bodyAt[ids[k]] >= 0 )
        {
            anchors.push_back( std::size_t( bodyAt[ids[k]] ) );
        }
    }
    return anchors;
}

// Rare-term overlap of each body with the anchors in its own file and in other files: the best idf-weighted cosine of the two bodies'
// rare terms, lifted by the body's own coverage.
struct Stage2AnchorOverlap
{
    std::vector<double> same;
    std::vector<double> cross;
};

// Per vocabulary term: its idf when it is rare (used by at most max( kStage2RareMinDf, kStage2RareShare x n ) of the n bodies), else 0.
inline std::vector<double> stage2RareIdf( const Stage2Stats& st, std::size_t n )
{
    const double        cut = std::max( kStage2RareMinDf, kStage2RareShare * double( n ) );
    std::vector<double> rare( st.df.size(), 0.0 );
    for( std::size_t w = 0; w < st.df.size(); ++w )
    {
        rare[w] = double( st.df[w] ) <= cut ? stage2detail::idfOf( double( n ), double( st.df[w] ) ) : 0.0;
    }
    return rare;
}

// Body k's best rare-term cosine with the anchors of its own file and of other files, into its slots of `out` (before the coverage lift).
inline void stage2OverlapOf( const IngestResult& ing, const std::vector<Stage2Body>& bodies, std::size_t k, const std::vector<std::size_t>& anchors,
                             const std::vector<double>& mass, const std::vector<double>& rare, Stage2AnchorOverlap& out )
{
    for( const std::size_t a : anchors )
    {
        if( a == k || mass[k] <= 0.0 || mass[a] <= 0.0 )
        {
            continue;
        }
        double shared = 0.0;
        for( const std::uint32_t w : bodies[k].words )
        {
            shared += stage2detail::holds( bodies[a].words, w ) ? rare[w] : 0.0;
        }
        const double s     = shared / std::sqrt( mass[k] * mass[a] );
        const bool   sameF = ing.symbols[bodies[a].id].fileId == ing.symbols[bodies[k].id].fileId;
        double&      slot  = sameF ? out.same[k] : out.cross[k];
        slot               = std::max( slot, s );
    }
}

inline Stage2AnchorOverlap stage2AnchorOverlap( const IngestResult& ing, const std::vector<Stage2Body>& bodies, const Stage2Stats& st, const std::vector<std::size_t>& anchors )
{
    const std::size_t         n    = bodies.size();
    const std::vector<double> rare = stage2RareIdf( st, n );
    std::vector<double>       mass( n, 0.0 );
    for( std::size_t k = 0; k < n; ++k )
    {
        for( const std::uint32_t w : bodies[k].words )
        {
            mass[k] += rare[w];
        }
    }
    const double        maxCover = std::max( 1e-12, *std::ranges::max_element( st.cover ) );
    Stage2AnchorOverlap out { std::vector<double>( n, 0.0 ), std::vector<double>( n, 0.0 ) };
    for( std::size_t k = 0; k < n; ++k )
    {
        stage2OverlapOf( ing, bodies, k, anchors, mass, rare, out );
        out.same[k] *= 1.0 + st.cover[k] / maxCover;
        out.cross[k] *= 1.0 + st.cover[k] / maxCover;
    }
    return out;
}

// A row's name-family link to the anchors (every name read as its leafName): the same name (1 / ln(2 + how many bodies share it)), or names one part apart (half that).
inline double stage2Family( const IngestResult& ing, NodeId id, const std::vector<Stage2Body>& bodies, const std::vector<std::size_t>& anchors )
{
    const std::string_view leaf = stage2detail::leafName( ing.symbols[id].name );
    std::size_t            same = 0;
    for( const Stage2Body& b : bodies )
    {
        same += stage2detail::leafName( ing.symbols[b.id].name ) == leaf ? 1u : 0u;
    }
    const double             w     = 1.0 / std::log( 2.0 + double( same ) );
    const std::vector<std::string> parts = stage2detail::nameParts( leaf );
    double                   best  = 0.0;
    for( const std::size_t a : anchors )
    {
        const NodeId           aid   = bodies[a].id;
        const std::string_view aleaf = stage2detail::leafName( ing.symbols[aid].name );
        if( aid == id )
        {
            continue;
        }
        best = aleaf == leaf ? std::max( best, w ) : stage2detail::onePartApart( parts, stage2detail::nameParts( aleaf ) ) ? std::max( best, 0.5 * w ) : best;
    }
    return best;
}

// Per body: the bodies that call it (body indices; a caller once per call edge, unsorted).
inline std::vector<std::vector<std::size_t>> stage2CallersOf( const Graph& g, const std::vector<Stage2Body>& bodies, const std::vector<std::int32_t>& bodyAt )
{
    std::vector<std::vector<std::size_t>> callers( bodies.size() );
    for( std::size_t b = 0; b < bodies.size(); ++b )
    {
        const NodeId from = bodies[b].id;
        if( std::size_t( from ) + 1 >= g.outOff.size() )
        {
            continue;
        }
        for( std::uint32_t e = g.outOff[from]; e < g.outOff[from + 1]; ++e )
        {
            const NodeId to = g.outTargets[e];
            if( to < bodyAt.size() && bodyAt[to] >= 0 && std::size_t( bodyAt[to] ) != b )
            {
                callers[std::size_t( bodyAt[to] )].push_back( b );
            }
        }
    }
    return callers;
}

// Per body: the idf of the task terms its best-covering callers among the bodies use and it does not.
inline std::vector<double> stage2CallerTerms( const Graph& g, const std::vector<Stage2Body>& bodies, const std::vector<std::int32_t>& bodyAt, const Stage2Stats& st )
{
    std::vector<std::vector<std::size_t>> callers = stage2CallersOf( g, bodies, bodyAt );
    std::vector<double>                   out( bodies.size(), 0.0 );
    for( std::size_t k = 0; k < bodies.size(); ++k )
    {
        std::vector<std::size_t>& cs = callers[k];
        rw::sortutil::sortUnique( cs );
        std::ranges::sort( cs, [&]( std::size_t a, std::size_t b ) { return st.cover[a] != st.cover[b] ? st.cover[a] > st.cover[b] : a < b; } );
        cs.resize( std::min( cs.size(), kStage2CallerRows ) );
        for( std::size_t t = 0; t < st.idfQ.size(); ++t )
        {
            const bool lent = std::ranges::any_of( cs, [&]( std::size_t c ) { return bodies[c].tf[t] > 0; } );
            out[k] += lent && bodies[k].tf[t] == 0 ? st.idfQ[t] : 0.0;
        }
    }
    return out;
}

// Per body: the task's error-type names it uses, each weighted 1 / ln(2 + how many bodies use it).
inline std::vector<double> stage2ErrorTypes( std::string_view task, const std::vector<Stage2Body>& bodies, const Stage2Stats& st, const Stage2Vocab& vocab )
{
    const std::vector<std::uint32_t> errs = stage2detail::errorTypeIds( task, vocab );
    std::vector<double>              out( bodies.size(), 0.0 );
    for( std::size_t k = 0; k < bodies.size() && !errs.empty(); ++k )
    {
        for( const std::uint32_t e : errs )
        {
            out[k] += stage2detail::holds( bodies[k].words, e ) ? 1.0 / std::log( 2.0 + double( st.df[e] ) ) : 0.0;
        }
    }
    return out;
}

// Each file's rank among the files of the leading kStage2FileWindow rows (kStage2NoFileRank past them), by file id.
inline std::vector<std::uint32_t> stage2FileRanks( const IngestResult& ing, const std::vector<NodeId>& order )
{
    std::vector<std::uint32_t> rank( ing.files.size(), kStage2NoFileRank );
    std::uint32_t              next = 0;
    for( std::size_t k = 0; k < order.size() && k < kStage2FileWindow; ++k )
    {
        const std::uint32_t f = ing.symbols[order[k]].fileId;
        if( f < rank.size() && rank[f] == kStage2NoFileRank )
        {
            rank[f] = next++;
        }
    }
    return rank;
}

namespace stage2detail
{
// The lowercased extension of a path's last component (after its last '.'), "" when it has none; and the path up to and including its last
// '/' ("" at the root), which two paths share exactly when they sit in one directory. Both cut with namesplit::afterLast.
inline std::string stage2LowerExt( std::string_view path )
{
    const std::string_view base = rw::namesplit::afterLast( path, "/" );
    return base.contains( '.' ) ? lowerAscii( rw::namesplit::afterLast( base, "." ) ) : std::string();
}
inline std::string_view stage2DirOf( std::string_view path ) noexcept
{
    return path.substr( 0, path.size() - rw::namesplit::afterLast( path, "/" ).size() );
}
inline constexpr std::string_view kStage2CFamilyExts[] = { "c", "cc", "cpp", "cu", "cuh", "cxx", "h", "hh", "hpp", "hxx", "inl", "ipp", "m", "mm", "tpp" };
inline constexpr std::string_view kStage2CHeaderExts[] = { "h", "hh", "hpp", "hxx" };
static_assert( std::ranges::is_sorted( kStage2CFamilyExts ) && std::ranges::is_sorted( kStage2CHeaderExts ), "binary-searched below" );

// One neighbourhood row as the structure columns read it.
struct Stage2StructRow
{
    std::string_view leaf;
    std::uint32_t    file  = 0;
    std::uint32_t    row   = 0;
};

// One row's twin columns. `fileSb` is (file, max size bucket) per distinct file of the row's leaf-name group, in file order; every other
// file of the group is recorded in `twinPairs` as (the row's file, that file).
inline void stage2TwinRow( const IngestResult& ing, const Stage2StructRow& r, std::span<const std::pair<std::uint32_t, float>> fileSb, float* f,
                           std::vector<std::pair<std::uint32_t, std::uint32_t>>& twinPairs )
{
    const std::string_view path     = rootRelPath( ing, r.file );
    const std::string      ext      = stage2LowerExt( path );
    const bool             declSide = f[kS2SizeBucket] <= 1.0f
                         && rw::sortutil::binarySearch( std::begin( kStage2CHeaderExts ), std::end( kStage2CHeaderExts ), std::string_view( ext ), rw::sortutil::svLess );
    bool                   otherDir = false, bigger = false, declDef = false;
    for( const auto& [g, sb] : fileSb )
    {
        if( g == r.file )
        {
            continue;
        }
        twinPairs.emplace_back( r.file, g );
        const std::string_view gpath = rootRelPath( ing, g );
        otherDir                     = otherDir || stage2DirOf( gpath ) != stage2DirOf( path );
        bigger                       = bigger || sb > f[kS2SizeBucket];
        if( declSide && sb > f[kS2SizeBucket] && !declDef )
        {
            const std::string gext = stage2LowerExt( gpath );
            declDef = rw::sortutil::binarySearch( std::begin( kStage2CFamilyExts ), std::end( kStage2CFamilyExts ), std::string_view( gext ), rw::sortutil::svLess )
                   && !rw::sortutil::binarySearch( std::begin( kStage2CHeaderExts ), std::end( kStage2CHeaderExts ), std::string_view( gext ), rw::sortutil::svLess );
        }
    }
    f[kS2TwinFiles]        = float( std::log1p( double( fileSb.size() - 1 ) ) );
    f[kS2TwinOtherDir]     = otherDir ? 1.0f : 0.0f;
    f[kS2TwinBigger]       = bigger ? 1.0f : 0.0f;
    f[kS2DeclDefElsewhere] = declDef ? 1.0f : 0.0f;
}

// The twin columns: `byLeaf` (sorted by leaf, file, row) cut into leaf-name groups, each group's distinct files with their largest size bucket.
inline void stage2TwinColumns( const IngestResult& ing, const std::vector<Stage2StructRow>& byLeaf, std::vector<float>& x,
                               std::vector<std::pair<std::uint32_t, std::uint32_t>>& twinPairs )
{
    std::vector<std::pair<std::uint32_t, float>> fileSb;
    for( std::size_t g0 = 0; g0 < byLeaf.size(); )
    {
        std::size_t g1 = g0;
        fileSb.clear();
        for( ; g1 < byLeaf.size() && byLeaf[g1].leaf == byLeaf[g0].leaf; ++g1 )
        {
            const float sb = x[std::size_t( byLeaf[g1].row ) * kStage2FeatCount + kS2SizeBucket];
            if( fileSb.empty() || fileSb.back().first != byLeaf[g1].file )
            {
                fileSb.emplace_back( byLeaf[g1].file, sb );
            }
            fileSb.back().second = std::max( fileSb.back().second, sb );
        }
        for( std::size_t k = g0; k < g1; ++k )
        {
            stage2TwinRow( ing, byLeaf[k], fileSb, x.data() + std::size_t( byLeaf[k].row ) * kStage2FeatCount, twinPairs );
        }
        g0 = g1;
    }
}

// One file's rows (`rows`: (file, line, row), sorted by line): its twin share and twin source files on every row, and nesting — a function or
// method row spans line .. line + loc - 1; the rows strictly after its line and inside that span are nested, and their count is its n_inner.
inline void stage2FileColumns( const IngestResult& ing, const Stage2Set& set, std::span<const std::array<std::uint32_t, 3>> rows, double sources,
                               std::vector<float>& x )
{
    std::size_t twins = 0;
    for( const auto& e : rows )
    {
        twins += x[std::size_t( e[2] ) * kStage2FeatCount + kS2TwinFiles] > 0.0f ? 1 : 0;
    }
    const auto lineOf = []( const std::array<std::uint32_t, 3>& e ) { return e[1]; };
    for( const auto& e : rows )
    {
        float* f            = x.data() + std::size_t( e[2] ) * kStage2FeatCount;
        f[kS2FileTwinShare] = float( double( twins ) / double( rows.size() ) );
        f[kS2FileTwinFiles] = float( std::log1p( sources ) );
        const Symbol& s     = ing.symbols[set.ids[e[2]]];
        if( ( s.kind != SymKind::Function && s.kind != SymKind::Method ) || s.loc < 2 )
        {
            continue;
        }
        const auto lo = rw::sortutil::upperBound( rows, s.line, {}, lineOf );
        const auto hi = rw::sortutil::upperBound( rows, s.line + s.loc - 1, {}, lineOf );
        f[kS2NInner]  = float( std::log1p( double( hi - lo ) ) );
        for( auto it = lo; it != hi; ++it )
        {
            x[std::size_t( ( *it )[2] ) * kStage2FeatCount + kS2Nested] = 1.0f;
        }
    }
}

// The structure columns of every neighbourhood row (see the banner): twins by leaf name, each file's twin share and source files, and
// nesting by Symbol::loc (a function or method row spans line .. line + loc - 1).
inline void stage2StructureColumns( const IngestResult& ing, const Stage2Set& set, std::vector<float>& x )
{
    const std::size_t            n = set.ids.size();
    std::vector<Stage2StructRow> byLeaf( n );
    for( std::size_t r = 0; r < n; ++r )
    {
        const Symbol& s = ing.symbols[set.ids[r]];
        byLeaf[r]       = { leafName( s.name ), s.fileId, std::uint32_t( r ) };
    }
    std::ranges::sort( byLeaf, []( const Stage2StructRow& a, const Stage2StructRow& b ) { return std::tie( a.leaf, a.file, a.row ) < std::tie( b.leaf, b.file, b.row ); } );
    std::vector<std::pair<std::uint32_t, std::uint32_t>> twinPairs;   // (file, another file holding one of its rows' names)
    stage2TwinColumns( ing, byLeaf, x, twinPairs );
    std::ranges::sort( twinPairs );
    twinPairs.erase( std::unique( twinPairs.begin(), twinPairs.end() ), twinPairs.end() );
    // per file, in row order: (file, line, row); twin rows and source files counted per file
    std::vector<std::array<std::uint32_t, 3>> byFile( n );
    for( std::size_t r = 0; r < n; ++r )
    {
        const Symbol& s = ing.symbols[set.ids[r]];
        byFile[r]       = { s.fileId, s.line, std::uint32_t( r ) };
    }
    std::ranges::sort( byFile );
    for( std::size_t a = 0; a < n; )
    {
        std::size_t b = a;
        while( b < n && byFile[b][0] == byFile[a][0] )
        {
            ++b;
        }
        const auto from = rw::sortutil::lowerBound( twinPairs, std::pair<std::uint32_t, std::uint32_t>( byFile[a][0], 0u ) );
        const auto to   = rw::sortutil::lowerBound( twinPairs, std::pair<std::uint32_t, std::uint32_t>( byFile[a][0] + 1, 0u ) );
        stage2FileColumns( ing, set, std::span<const std::array<std::uint32_t, 3>>( byFile ).subspan( a, b - a ), double( to - from ), x );
        a = b;
    }
}

} // namespace stage2detail

// Everything the signals read, gathered once per call.
struct Stage2Inputs
{
    const IngestResult&              ing;
    const Graph&                     g;
    std::string_view                 task;
    const std::vector<std::string>&  q;
    const Stage2Vocab&               vocab;
    const std::vector<Stage2Body>&   bodies;
    const std::vector<NodeId>&       order;
    const std::vector<std::uint32_t>& place;
    std::string_view                 titleText;   // the task as typed, its first newline intact (computeLensRankingFor's typedTask)
};

namespace stage2detail
{
// kS2TitleCover (stage2title.h): rarity over the candidates, the first kTitleCandidateRows rows of the order and the neighbourhood rows.
inline void stage2TitleColumn( const Stage2Inputs& in, const Stage2Set& set, std::vector<float>& x )
{
    std::vector<NodeId> cand( in.order.begin(), in.order.begin() + std::ptrdiff_t( std::min( in.order.size(), stage2title::kTitleCandidateRows ) ) );
    cand.insert( cand.end(), set.ids.begin(), set.ids.end() );
    std::ranges::sort( cand );
    cand.erase( std::unique( cand.begin(), cand.end() ), cand.end() );
    std::vector<std::vector<std::string>> bags;
    bags.reserve( cand.size() );
    for( const NodeId id : cand )
    {
        const Symbol& s = in.ing.symbols[id];
        bags.push_back( stage2title::rowBag( rootRelPath( in.ing, s.fileId ), s.scope, s.name ) );
    }
    std::vector<std::uint32_t> rows;
    rows.reserve( set.ids.size() );
    for( const NodeId id : set.ids )
    {
        rows.push_back( std::uint32_t( rw::sortutil::lowerBound( cand, id ) - cand.begin() ) );
    }
    const std::vector<float> v = stage2title::titleCover( in.titleText, bags, rows );
    for( std::size_t r = 0; r < v.size(); ++r )
    {
        x[r * kStage2FeatCount + kS2TitleCover] = v[r];
    }
}
} // namespace stage2detail

// The feature rows of the neighbourhood, row-major in set.ids order.
inline std::vector<float> stage2Features( const Stage2Inputs& in, const Stage2Set& set, double bestBody )
{
    const std::size_t         nSym = in.place.size();
    std::vector<std::int32_t> bodyAt( nSym, -1 );
    for( std::size_t k = 0; k < in.bodies.size(); ++k )
    {
        bodyAt[in.bodies[k].id] = std::int32_t( k );
    }
    const Stage2Stats                st       = stage2Stats( in.bodies, in.q, in.vocab );
    const std::vector<double>        band     = stage2CoverBand( in.bodies, st.cover );
    const Stage2InFile               inFile   = stage2InFile( in.ing, in.bodies, st, in.vocab );
    const std::vector<std::size_t>   anchors  = stage2Anchors( set, bodyAt, in.place, bestBody );
    const Stage2AnchorOverlap        overlap  = stage2AnchorOverlap( in.ing, in.bodies, st, anchors );
    const std::vector<double>        callers  = stage2CallerTerms( in.g, in.bodies, bodyAt, st );
    const std::vector<double>        errs     = stage2ErrorTypes( in.task, in.bodies, st, in.vocab );
    const std::vector<std::uint32_t> fileRank = stage2FileRanks( in.ing, in.order );
    double                           maxCover = 1e-12;
    double                           maxSqrt  = 1e-12;
    for( std::size_t k = 0; k < in.bodies.size(); ++k )
    {
        maxCover = std::max( maxCover, st.cover[k] );
        maxSqrt  = std::max( maxSqrt, st.cover[k] / std::sqrt( std::max( 8.0, double( in.bodies[k].words.size() ) ) ) );
    }
    std::vector<std::uint32_t> inFileRank( nSym, 0u );
    {
        std::vector<NodeId> byPlace = set.ids;
        std::ranges::sort( byPlace, [&]( NodeId a, NodeId b ) { return in.place[a] < in.place[b]; } );
        std::vector<std::uint32_t> seen( in.ing.files.size(), 0u );
        for( const NodeId id : byPlace )
        {
            inFileRank[id] = seen[in.ing.symbols[id].fileId]++;
        }
    }
    std::vector<float> x( set.ids.size() * kStage2FeatCount, 0.0f );
    for( std::size_t r = 0; r < set.ids.size(); ++r )
    {
        const NodeId  id  = set.ids[r];
        float*        f   = x.data() + r * kStage2FeatCount;
        const Symbol& s   = in.ing.symbols[id];
        f[kS2NegLogPlace] = float( -std::log( 1.0 + double( in.place[id] ) ) );
        f[kS2Place]       = float( in.place[id] );
        f[kS2FileRank]    = float( s.fileId < fileRank.size() ? fileRank[s.fileId] : kStage2NoFileRank );
        f[kS2InFileRank]  = float( inFileRank[id] );
        f[kS2NameInTask]  = rw::sortutil::binarySearch( in.q, std::string_view( stage2detail::lowerAscii( stage2detail::leafName( s.name ) ) ) ) ? 1.0f : 0.0f;
        f[kS2Family]      = float( stage2Family( in.ing, id, in.bodies, anchors ) );
        f[kS2SizeBucket]  = 1.0f;
        if( bodyAt[id] < 0 )
        {
            continue;
        }
        const std::size_t k  = std::size_t( bodyAt[id] );
        const double      sq = st.cover[k] / std::sqrt( std::max( 8.0, double( in.bodies[k].words.size() ) ) );
        f[kS2SizeBucket]     = float( std::min( kStage2SizeBuckets, std::floor( std::log2( 1.0 + double( in.bodies[k].lines ) ) ) ) );
        f[kS2HasBody]        = 1.0f;
        f[kS2Body]           = float( set.bodyOf[id] );
        f[kS2BodyRel]        = float( set.bodyOf[id] / bestBody );
        f[kS2Cover]          = float( st.cover[k] );
        f[kS2CoverRel]       = float( st.cover[k] / maxCover );
        f[kS2CoverSqrt]      = float( sq );
        f[kS2CoverSqrtRel]   = float( sq / maxSqrt );
        f[kS2CoverBand]      = float( band[k] );
        f[kS2Share]          = float( inFile.share[k] );
        f[kS2Exclusive]      = float( inFile.exclusive[k] );
        f[kS2RevCover]       = float( inFile.revCover[k] );
        f[kS2AnchorSame]     = float( overlap.same[k] );
        f[kS2AnchorCross]    = float( overlap.cross[k] );
        f[kS2CallerTerms]    = float( callers[k] );
        f[kS2ErrorType]      = float( errs[k] );
    }
    stage2detail::stage2StructureColumns( in.ing, set, x );
    stage2detail::stage2TitleColumn( in, set, x );
    return x;
}

// The research dumps' shared shape (RIPWIRE_STAGE2_FEATURES here, RIPWIRE_STAGE2_TOPFILE_FEATURES in forstage2topfile.h): a `# <schema>`
// line, then the header `lead` and one tab-separated column per name (no newline: the caller ends it).
inline std::string stage2DumpHeader( std::string_view schema, std::string_view lead, std::span<const std::string_view> names )
{
    std::string text = std::format( "# {}\n{}", schema, lead );
    for( const std::string_view n : names )
    {
        std::format_to( std::back_inserter( text ), "\t{}", n );
    }
    return text;
}

// The dump file `var` names, or null when it is unset or empty (the dump is off).
inline const char* stage2DumpPath( const char* var )
{
    const char* path = std::getenv( var );
    return path == nullptr || *path == '\0' ? nullptr : path;
}

// A dump row's leading cells: symbol id, root-relative path, line, kind tag, name (a tab or newline written as a space: rw::appendTsvField).
inline void stage2DumpSymbol( std::string& text, const IngestResult& ing, NodeId id )
{
    const Symbol& s = ing.symbols[id];
    std::format_to( std::back_inserter( text ), "{}\t", id );
    rw::appendTsvField( text, rootRelPath( ing, s.fileId ) );
    std::format_to( std::back_inserter( text ), "\t{}\t{}\t", s.line, symTag( s.kind ) );
    rw::appendTsvField( text, s.name );
}

// One tab-led cell per value.
inline void stage2DumpCells( std::string& text, std::span<const float> v )
{
    for( const float f : v )
    {
        std::format_to( std::back_inserter( text ), "\t{}", f );
    }
}

// Writes `text` to `path`, or reports on stderr that `var`'s dump was not written whole; nothing else changes either way. The write and
// the close are both checked: fclose flushes, so a buffered write can still fail there (EFBIG, ENOSPC) after fopen and fwrite succeeded.
inline void stage2WriteDump( const char* path, const std::string& text, std::string_view var, std::string_view what )
{
    rw::OwnedFile f( std::fopen( path, "w" ) );
    const bool    wrote = f && std::fwrite( text.data(), 1, text.size(), f.file ) == text.size();
    if( !( f.close() && wrote ) )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "the dump is a side file; the answer never reads it", "stage-2 research dump: write failed" );
        rw::emitTo( stderr, "ripwire: {}: cannot write {} whole — the {} dump is missing or truncated\n", var, path, what );
    }
}

// One RIPWIRE_STAGE2_*FEATURES dump: nothing, and no text built, when `var` is unset or empty; else `head()` (the schema line and column
// header, its newline included) then `rows` lines, each appended by `row( text, k )`, written to the file `var` names (stage2WriteDump
// reports a failure).
template <class MakeHead, class AppendRow>
inline void stage2DumpRows( const char* var, std::string_view what, MakeHead&& head, std::size_t rows, AppendRow&& row )
{
    const char* path = stage2DumpPath( var );
    if( path == nullptr )
    {
        return;
    }
    std::string text = head();
    for( std::size_t k = 0; k < rows; ++k )
    {
        row( text, k );
    }
    stage2WriteDump( path, text, var, what );
}

// RIPWIRE_STAGE2_FEATURES=<file> (an offline-research hook, inert when unset): the neighbourhood's feature rows as tab-separated text —
// a `# ripwire.stage2_features/v3` line (v2: the structure columns after the first 22; v3: title_cover, the 31st), a header line, then one row per neighbourhood row: symbol id, root-relative path, line, kind tag,
// name (a tab or newline in the path or name written as a space: rw::appendTsvField), then the kStage2FeatCount features. A file that
// cannot be written is reported on stderr and nothing else changes.
inline void stage2DumpFeatures( const IngestResult& ing, const Stage2Set& set, const std::vector<float>& x )
{
    stage2DumpRows( "RIPWIRE_STAGE2_FEATURES", "feature",
                    [] { return stage2DumpHeader( "ripwire.stage2_features/v3", "id\tpath\tline\tkind\tname", kStage2FeatNames ) + "\n"; }, set.ids.size(), [&]( std::string& text, std::size_t r )
                    {
                        stage2DumpSymbol( text, ing, set.ids[r] );
                        stage2DumpCells( text, std::span( x ).subspan( r * kStage2FeatCount, kStage2FeatCount ) );
                        text += '\n';
                    } );
}

// A regression-tree ensemble (learnedtrees.h LearnedTrees). A node is (feature, threshold): go left when the feature is <= the float32
// whose bit pattern is the threshold, else right; a negative child -1-L is leaf L. The start is round( f[initFeature] * initWeight ), leaves
// are fixed point (value * 2^leafShift), all summed in int64 in tree order.
using Stage2Trees = LearnedTrees;

namespace stage2detail
{
// The bounds a stage-2 table file is held to (learnedtrees.h parseLearnedTrees): a ripwire.stage2_trees/v1 file reading the first F
// features, kStage2FeatCountV1 <= F <= kStage2FeatCount.
inline constexpr LearnedTreesBounds kStage2TreeBounds { .schema   = kStage2ModelSchema,
                                                        .featMin  = kStage2FeatCountV1,
                                                        .featMax  = kStage2FeatCount,
                                                        .maxShift = kStage2MaxLeafShift,
                                                        .maxTrees = kStage2MaxTrees,
                                                        .maxNodes = kStage2MaxNodes,
                                                        .maxDepth = kStage2MaxTreeDepth };

// THE FILE: a `ripwire.stage2_trees/v1` line, then the integers learnedtrees.h parseLearnedTrees reads, within kStage2TreeBounds.
inline std::optional<Stage2Trees> parseTrees( std::string_view text ) { return parseLearnedTrees( text, kStage2TreeBounds ); }
} // namespace stage2detail

namespace stage2detail
{
// The compiled table reaches its leaves within kStage2MaxTreeDepth steps from node k, through children that exist (checked at compile time).
constexpr bool compiledWellFormedFrom( std::int32_t k, std::uint32_t depth )
{
    using namespace stage2model;
    if( k < 0 )
    {
        return std::size_t( -1 - std::int64_t( k ) ) < kStage2Leaf.size();
    }
    if( std::size_t( k ) >= kStage2Feature.size() || depth >= kStage2MaxTreeDepth || kStage2Feature[std::size_t( k )] >= kStage2FeatureCountTrained )
    {
        return false;
    }
    return compiledWellFormedFrom( kStage2Left[std::size_t( k )], depth + 1 ) && compiledWellFormedFrom( kStage2Right[std::size_t( k )], depth + 1 );
}
constexpr bool compiledWellFormed()
{
    return std::ranges::all_of( stage2model::kStage2Root, []( std::int32_t r ) { return compiledWellFormedFrom( r, 0 ); } );
}
} // namespace stage2detail

static_assert( stage2model::kStage2FeatureCountTrained >= kStage2FeatCountV1 && stage2model::kStage2FeatureCountTrained <= kStage2FeatCount,
               "the compiled stage-2 table reads the first F features of the vector stage2Features builds" );
static_assert( std::ranges::equal( stage2model::kStage2FeatNamesTrained, std::span( kStage2FeatNames ).first( stage2model::kStage2FeatureCountTrained ) ),
               "the compiled stage-2 table reads the features in the order it was trained on" );
static_assert( stage2model::kStage2InitFeature < stage2model::kStage2FeatureCountTrained && stage2model::kStage2LeafShift <= kStage2MaxLeafShift,
               "the start reads a feature of the vector" );
static_assert( stage2model::kStage2Root.size() == stage2model::kStage2TreeCount && stage2model::kStage2TreeCount <= kStage2MaxTrees
                   && stage2model::kStage2Left.size() == stage2model::kStage2Feature.size() && stage2model::kStage2Right.size() == stage2model::kStage2Feature.size()
                   && stage2model::kStage2Threshold.size() == stage2model::kStage2Feature.size() && stage2model::kStage2Feature.size() <= kStage2MaxNodes,
               "the compiled stage-2 table is within the loader's own bounds" );
static_assert( stage2detail::compiledWellFormed(), "every compiled stage-2 tree reaches its leaves within kStage2MaxTreeDepth steps" );
static_assert( Stage2Params {}.headRows == stage2model::kStage2HeadRowsTrained && Stage2Params {}.topFiles == stage2model::kStage2TopFilesTrained,
               "the built-in neighbourhood is the one the compiled table was trained on" );

// The compiled table (stage2model_gen.h), in the run-time form stage2Predict walks.
inline Stage2Trees stage2CompiledTrees()
{
    using namespace stage2model;
    return learnedTreesFrom( kStage2LeafShift, kStage2InitFeature, kStage2InitWeightFixed, kStage2Root, kStage2Feature, kStage2Threshold, kStage2Left, kStage2Right,
                             kStage2Leaf );
}

// Which scorer ordered the neighbourhood.
enum class Stage2Scorer : std::uint8_t
{
    Compiled,       // the learned table compiled into the binary: the default
    File,           // RIPWIRE_STAGE2_MODEL=<file>: a learned table read at run time (dev)
    Hand,           // RIPWIRE_STAGE2_MODEL=hand: the hand blend (dev: the baseline the table is measured against)
    HandFallback,   // RIPWIRE_STAGE2_MODEL=<file> unusable: reported on stderr; the hand blend ran and the note says so
};

// The scorer and its table (nullopt = the hand blend). Also the DISCLOSE sink of the unusable-file fallback: it marks the scorer, and the
// answer's note names it.
struct Stage2Table
{
    std::optional<Stage2Trees> trees;
    Stage2Scorer               scorer = Stage2Scorer::Compiled;

    enum class DisclosureWhy : std::uint8_t
    {
        ModelUnusable,   // the RIPWIRE_STAGE2_MODEL file is unreadable or fails validation
    };
    void disclose( DisclosureWhy ) noexcept { scorer = Stage2Scorer::HandFallback; }
};

// RIPWIRE_STAGE2_MODEL: unset (or empty) = the compiled table; `hand` = the hand blend; <file> = that table, or (reported on stderr and
// disclosed in the note) the hand blend when the file is unreadable or malformed.
inline Stage2Table stage2Table()
{
    const char* path = std::getenv( "RIPWIRE_STAGE2_MODEL" );
    if( path == nullptr || *path == '\0' )
    {
        return Stage2Table { stage2CompiledTrees(), Stage2Scorer::Compiled };
    }
    if( std::string_view( path ) == "hand" )
    {
        return Stage2Table { std::nullopt, Stage2Scorer::Hand };
    }
    Stage2Table t { learnedTreesFromEnv( "RIPWIRE_STAGE2_MODEL", stage2detail::kStage2TreeBounds, "stage 2 uses the hand blend" ).trees, Stage2Scorer::File };
    if( !t.trees )
    {
        DISCLOSE( t, Stage2Table::DisclosureWhy::ModelUnusable, "RIPWIRE_STAGE2_MODEL: the table file is unusable; the hand blend orders stage 2 and the note names it" );
    }
    return t;
}

inline std::int64_t stage2Predict( const Stage2Trees& m, const float* f ) noexcept { return learnedTreesPredict( m, f ); }

// The rows that take the head after the re-sort: the leading `headRows` of the re-sorted set, then the head rows they displaced (in
// re-sorted order). `place` = each id's place before the stage.
inline std::vector<NodeId> stage2Lead( const std::vector<NodeId>& sorted, const std::vector<std::uint32_t>& place, std::uint32_t headRows )
{
    const std::size_t   take = std::min<std::size_t>( headRows, sorted.size() );
    std::vector<NodeId> lead( sorted.begin(), sorted.begin() + std::ptrdiff_t( take ) );
    for( std::size_t k = take; k < sorted.size(); ++k )
    {
        if( place[sorted[k]] < headRows )
        {
            lead.push_back( sorted[k] );
        }
    }
    return lead;
}

// What stage 2 did: how many rows changed place, and which scorer ordered them; the top-slot chooser's move (the former position of the
// row it put first, 0 = none), whether its RIPWIRE_STAGE2_TOPFILE table was unusable, and whether the head was too short for it.
struct Stage2Outcome
{
    std::uint32_t moved           = 0;
    Stage2Scorer  scorer          = Stage2Scorer::Compiled;
    std::uint32_t topFileFrom      = 0;
    bool          topFileUnusable  = false;
    bool          topFileHeadShort = false;   // the chooser was asked for, but stage 2's head is under kTopFileRows rows: it did not run
};

// Each id's place in `order` (its 0-based row).
inline std::vector<std::uint32_t> stage2Places( const std::vector<NodeId>& order, std::size_t n )
{
    std::vector<std::uint32_t> place( n );
    for( std::uint32_t k = 0; const NodeId id : order )
    {
        place[id] = k++;
    }
    return place;
}

// Each neighbourhood row's score, by id: the table's prediction on its feature row, or (no table) the hand blend.
inline std::vector<double> stage2Scores( const std::optional<Stage2Trees>& trees, const std::vector<float>& x, const Stage2Set& set, const std::vector<std::uint32_t>& place,
                                         double best, const Stage2Params& p )
{
    const double        weight = double( p.weightX10 ) / 10.0;
    std::vector<double> s( place.size(), 0.0 );
    for( std::size_t r = 0; r < set.ids.size(); ++r )
    {
        const NodeId id = set.ids[r];
        s[id]           = trees ? double( stage2Predict( *trees, x.data() + r * kStage2FeatCount ) )
                                : -std::log( 1.0 + double( place[id] ) ) + weight * set.bodyOf[id] / best;
    }
    return s;
}

// PROMOTE-ONLY: the re-sorted set's leading headRows rows take the head, the original head rows they pushed out follow, and every
// other row keeps its order. Handing the whole set the leading slots instead would move hundreds of functions of the leading files
// ahead of the next files' rows and push those files out of a capped list (tune: file@10 -1.5, all losses). Returns how many rows
// changed place.
inline std::uint32_t stage2Promote( std::vector<float>& rank, const std::vector<NodeId>& order, const std::vector<NodeId>& sorted, const std::vector<std::uint32_t>& place,
                                    std::uint32_t headRows )
{
    const std::vector<NodeId> lead = stage2Lead( sorted, place, headRows );
    std::vector<float>        slots( lead.size() );
    for( std::size_t k = 0; k < lead.size(); ++k )
    {
        slots[k] = rank[order[k]];
    }
    // the lead takes the final order's leading scores, strictly above every row outside it
    const std::vector<float> v     = ltrHeadScores( slots, ltrOutsideBest( rank, lead ) );
    std::uint32_t            moved = 0;
    for( std::size_t k = 0; k < lead.size(); ++k )
    {
        moved += place[lead[k]] != k ? 1u : 0u;
        rank[lead[k]] = v[k];
    }
    return moved;
}

// How many scored rows the block lists: by default the head after the pass and every row that crossed it (in or out); `all` lists every
// scored row. `allHow` is the spelling of `all` on the asking surface (the CLI --explain-rank=all, MCP explain_rank="all").
struct Stage2ExplainList
{
    bool             all = false;
    std::string_view allHow;
};

// --explain-rank: each scored row, in its order after the pass, with its exact score, its place before and after, and the three features
// whose credits (learnedtrees.h ATTRIBUTION) moved it most. `sorted` is the neighbourhood re-sorted, `x` its feature rows in set order.
struct Stage2ExplainIn
{
    const IngestResult&               ing;
    const std::optional<Stage2Trees>& trees;             // nullopt: the hand blend ordered the rows
    Stage2Scorer                      scorer;            // Compiled: sha= is the table's digest; File: a RIPWIRE_STAGE2_MODEL table
    const std::vector<NodeId>&        setOrder;          // the neighbourhood in feature-row order
    const std::vector<float>&         x;
    const std::vector<double>&        s;                 // the score applyStage2 sorted by, by id
    const std::vector<std::uint32_t>& before;            // place before the pass, by id
    const std::vector<std::uint32_t>& after;             // place after it, by id
    std::uint32_t                     moved = 0;
    const Stage2Params&               p;
    Stage2ExplainList                 list;
};
// One <r> row of the block: row `r` of the feature rows, symbol `id`.
inline void stage2ExplainRowXml( std::string& body, const Stage2ExplainIn& in, const Stage2Trees& trees, const std::vector<std::int64_t>& mean, std::size_t r )
{
    using learnedtrees::attr;
    const NodeId          id  = in.setOrder[r];
    const Symbol&         sy  = in.ing.symbols[id];
    const float*          f   = in.x.data() + r * kStage2FeatCount;
    const TreeAttribution a   = learnedTreesAttribute( trees, mean, f, kStage2FeatCount );
    const TopCredits      top = learnedTreesTopCredits( a, kStage2FeatNames, f, trees.leafShift, 3 );
    std::format_to( std::back_inserter( body ), "<r n=\"{}\" p=\"{}\" l=\"{}\" s=\"{}\" q=\"{}\" from=\"{}\" to=\"{}\"", attr( sy.name ),
                    attr( rootRelPath( in.ing, sy.fileId ) ), sy.line, learnedtrees::fixedText( a.score, trees.leafShift ), std::int64_t( in.s[id] ),
                    in.before[id] + 1, in.after[id] + 1 );
    if( a.start != 0 )
    {
        std::format_to( std::back_inserter( body ), " start=\"{}\"", learnedtrees::fixedText( a.start, trees.leafShift ) );
    }
    std::format_to( std::back_inserter( body ), " top=\"{}\" rest=\"{}\"/>", attr( top.text ), learnedtrees::fixedText( top.rest, trees.leafShift ) );
}

// The block's root element and legend: `rows` scored, `listed` of them shown, `base` the trees' part before any split.
inline std::string stage2ExplainRootXml( const Stage2ExplainIn& in, const Stage2Trees& trees, std::size_t rows, std::size_t listed, std::int64_t base )
{
    std::string out = std::format( "<stage2_explain schema=\"{}\" ran=\"1\" table=\"{}\"", kExplainRankSchema, in.scorer == Stage2Scorer::Compiled ? "compiled" : "file" );
    if( in.scorer == Stage2Scorer::Compiled )
    {
        std::format_to( std::back_inserter( out ), " sha=\"{}\"", stage2model::kStage2ModelDigest );
    }
    std::format_to( std::back_inserter( out ), " rows=\"{}\" listed=\"{}\"", rows, listed );
    if( listed < rows )
    {
        std::format_to( std::back_inserter( out ), " why=\"{}\"",
                        learnedtrees::attr( std::format( "rows in the head neither before nor after the pass are counted, not listed; {} lists every row", in.list.allHow ) ) );
    }
    std::format_to( std::back_inserter( out ),
                    " moved=\"{}\" head_rows=\"{}\" top_files=\"{}\" base=\"{}\" leaf_shift=\"{}\"><!-- stage2_explain: why each row the "
                    "learned stage-2 pass scored sits where it does, in its order after the pass. Root: schema= this block's format; ran=1 the pass ran; table= compiled (the "
                    "table in this binary, sha= its digest; ripwire explain-model prints it) or file (RIPWIRE_STAGE2_MODEL); rows= rows scored; listed= rows listed "
                    "below (by default the head after the pass and every row that entered or left it; why= names the cut and how to list every "
                    "row); moved= rows whose place changed; head_rows= and top_files= the neighbourhood scored (the leading rows, and every function of "
                    "the leading files); base= the part of every score the trees give before any split (the sum of each tree's mean leaf); "
                    "leaf_shift= q is the score times 2^leaf_shift. r: one row: n= p= l= the symbol, file and line; s= its learned score, EXACT "
                    "(4 decimals); q= the same score as the exact integer the pass sorted by (higher first, ties by from); from= its 1-based "
                    "place before the pass, to= after it (the pass promotes only into the head: a row it did not lift keeps its order); start= the "
                    "start term when it is not 0; top= the three features that moved it most, as name=value:credit, where value is the row's "
                    "feature value and credit what the splits on that feature added along the row's paths; rest= the credit of every other "
                    "feature. s = start + base + the credits in top + rest, up to rounding. The split among features is APPROXIMATE (a split's "
                    "effect lands on the feature it tests); the score is exact. Not priced in est_tokens. -->",
                    in.moved, in.p.headRows, in.p.topFiles, learnedtrees::fixedText( base, trees.leafShift ), trees.leafShift );
    return out;
}

// --explain-rank, after a learned pass: the listed rows (Stage2ExplainList) in their order after the pass, under stage2ExplainRootXml.
inline std::string stage2ExplainXml( const Stage2ExplainIn& in, const Stage2Trees& trees )
{
    const std::vector<std::int64_t> mean = learnedTreesNodeMeans( trees );
    std::vector<std::size_t>        row( in.setOrder.size() );
    for( std::size_t r = 0; r < row.size(); ++r )
    {
        row[r] = r;
    }
    std::ranges::sort( row, [ & ]( std::size_t a, std::size_t b ) { return in.after[in.setOrder[a]] < in.after[in.setOrder[b]]; } );
    std::int64_t base = 0;   // the trees' part before any split: the same for every row
    for( const std::int32_t r : trees.root )
    {
        base += learnedtrees::childMean( trees, mean, r );
    }
    std::string body;
    std::size_t listed = 0;
    for( const std::size_t r : row )
    {
        const NodeId id = in.setOrder[r];
        if( in.list.all || in.before[id] < in.p.headRows || in.after[id] < in.p.headRows )   // else counted in rows=, not listed
        {
            stage2ExplainRowXml( body, in, trees, mean, r );
            ++listed;
        }
    }
    return stage2ExplainRootXml( in, trees, row.size(), listed, base ) + body + "</stage2_explain>";
}

// The pass scored nothing: `explain` (when asked) says why, and nothing moved.
inline Stage2Outcome stage2Skipped( std::string* explain, std::string_view why )
{
    if( explain != nullptr )
    {
        *explain = stage2ExplainSkipped( why );
    }
    return {};
}

// `explain` (when asked) after the pass: the rows' read-back under a learned table, or the plain statement that the hand blend ran.
inline void stage2ExplainAfter( std::string* explain, const Stage2ExplainIn& in )
{
    if( explain == nullptr )
    {
        return;
    }
    if( in.trees )
    {
        *explain = stage2ExplainXml( in, *in.trees );
        return;
    }
    *explain = stage2ExplainSkipped( in.scorer == Stage2Scorer::Hand ? "RIPWIRE_STAGE2_MODEL=hand: the hand blend ordered the rows, no learned table"
                                                                      : "the RIPWIRE_STAGE2_MODEL table is unusable: the hand blend ordered the rows, no learned table" );
}

} // namespace rw
#include "forstage2topfile.h" // the opt-in top-slot file chooser (RIPWIRE_STAGE2_TOPFILE): reads the feature enum above
namespace rw
{

// Re-sort the neighbourhood of `rank`. `explain` (--explain-rank; null otherwise) receives the stage2_explain block.
inline Stage2Outcome applyStage2( const IngestResult& ing, const Graph& g, std::string_view task, std::string_view titleText, const Stage2Params& p,
                                  std::vector<float>& rank,
                                  std::string* explain = nullptr, Stage2ExplainList list = {} )
{
    const std::vector<std::string> q = stage2QueryTerms( task );
    if( q.empty() || rank.size() < 2 )
    {
        return stage2Skipped( explain, "the task has no term the pass reads" );
    }
    const std::vector<NodeId>        order = rankFiles( rank );   // every id by (score desc, id asc)
    const std::vector<std::uint32_t> files = stage2LeadingFiles( ing, order );
    stage2DumpGraph( ing, g, order, files );
    const Stage2Corpus corpus = stage2Bodies( ing, files, q );
    Stage2Set          set    = stage2Neighbourhood( ing, order, files, corpus.bodies, stage2BodyScores( corpus.bodies, q.size() ), p );
    double             best   = 0.0;
    for( const NodeId id : set.ids )
    {
        best = std::max( best, set.bodyOf[id] );
    }
    if( best <= 0.0 || set.ids.size() < 2 )
    {
        return stage2Skipped( explain, "no body of the leading rows names a task term" );
    }
    const std::vector<std::uint32_t> place = stage2Places( order, rank.size() );
    const Stage2Table                table   = stage2Table();
    const Stage2TopFile              topFile = stage2TopFileForHead( stage2TopFileTable(), p.headRows );
    const bool                       topOn   = table.trees.has_value() && !topFile.headShort
                         && ( topFile.trees.has_value() || std::getenv( "RIPWIRE_STAGE2_TOPFILE_FEATURES" ) != nullptr );
    const bool                       wantX   = table.trees.has_value() || std::getenv( "RIPWIRE_STAGE2_FEATURES" ) != nullptr;
    const std::vector<float>         x     = wantX ? stage2Features( Stage2Inputs { ing, g, task, q, corpus.vocab, corpus.bodies, order, place, titleText }, set, best ) : std::vector<float>();
    stage2DumpFeatures( ing, set, x );
    const std::vector<double> s = stage2Scores( table.trees, x, set, place, best, p );
    const std::vector<NodeId> setOrder = explain != nullptr || topOn ? set.ids : std::vector<NodeId>();   // the feature rows' order (read-back, chooser)
    std::ranges::sort( set.ids, [&]( NodeId a, NodeId b ) { return s[a] != s[b] ? s[a] > s[b] : place[a] < place[b]; } );
    const std::uint32_t lifted = topOn ? stage2TopFileApply( topFile, TopFileInputs { ing, setOrder, x, s, table.trees->leafShift }, set.ids ) : 0u;
    const Stage2Outcome out { stage2Promote( rank, order, set.ids, place, p.headRows ), table.scorer, lifted, topFile.unusable, topFile.headShort };
    if( explain != nullptr )
    {
        stage2ExplainAfter( explain, Stage2ExplainIn { ing, table.trees, table.scorer, setOrder, x, s, place, stage2Places( rankFiles( rank ), rank.size() ), out.moved, p, list } );
    }
    return out;
}

inline std::string_view stage2ScorerPhrase( Stage2Scorer s ) noexcept
{
    switch( s )
    {
        case Stage2Scorer::Compiled:
            return "a learned tree table over the task's terms in their bodies";
        case Stage2Scorer::File:
            return "a learned tree table read from RIPWIRE_STAGE2_MODEL over the task's terms in their bodies";
        case Stage2Scorer::Hand:
            return "the hand blend of the task's terms in their bodies (RIPWIRE_STAGE2_MODEL=hand)";
        case Stage2Scorer::HandFallback:
            return "the hand blend of the task's terms in their bodies, because the RIPWIRE_STAGE2_MODEL table is unusable";
    }
    return "an unnamed scorer";
}

inline std::string stage2Note( const Stage2Outcome& o, const Stage2Params& p )
{
    std::string note = o.moved == 0 ? std::string()
                                    : std::format( " [stage 2: {} rows changed place when the top {} rows were re-picked from them and every function of the top {} files by "
                                                   "{} (RIPWIRE_STAGE2=0 turns it off)]",
                                                   o.moved, p.headRows, p.topFiles, stage2ScorerPhrase( o.scorer ) );
    if( o.topFileFrom > 0 )
    {
        note += std::format( " [stage 2 top slot: the file chooser read from RIPWIRE_STAGE2_TOPFILE moved row {} of stage 2's order to the top]", o.topFileFrom + 1 );
    }
    if( o.topFileUnusable )
    {
        note += " [stage 2 top slot: the RIPWIRE_STAGE2_TOPFILE table is unusable, so no file chooser ran]";
    }
    if( o.topFileHeadShort )
    {
        note += std::format( " [stage 2 top slot: RIPWIRE_STAGE2's head of {} rows is under the file chooser's {}, so no file chooser ran]", p.headRows, kTopFileRows );
    }
    return note;
}
} // namespace rw
