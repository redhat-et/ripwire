#pragma once
// forstage2topfile.h — THE TOP-SLOT FILE CHOOSER after stage 2's re-sort (opt-in: RIPWIRE_STAGE2_TOPFILE=<table>; unset = off, and the
// answer is byte-identical to the one before this pass existed). Research and reference: bench/stage2/pooled/topfile.py (the candidates
// and every column, bit for bit: gate test/stage2topfilecheck.sh); the measurement is lane 8's note (2026-12-18).
//
// WHY: the integration branch's fn@1 losses ride on the gold FILE losing the first slot (lane 1's analysis: 35 of 63 dev-B fn@1 losses,
// none of the 95 wins). Stage 2's table scores rows one at a time, so it never sees a row's file as a whole; this pass looks at files.
//
// WHAT: stage 2 has sorted its neighbourhood (score desc, place asc); its first kTopFileRows rows are the answer's first rows, in that
// order. Each distinct file among them is a candidate, represented by its first row there. A second regression-tree table scores the
// candidates (kTopFileColumns below); the best (ties: the earlier position) has its representative moved to the front, the rows before it
// shift down one, and nothing else moves. The first kTopFileRows rows stay the same SET, so fn@5, fn@10 and file@10 cannot change: only
// what leads. Fewer than two candidates, or the hand blend (no learned stage-2 scores), and the pass does nothing. The guarantee needs
// stage 2's head to hold the first kTopFileRows rows: promotion (stage2Promote) keeps only the first headRows rows' order, so under a
// smaller head (RIPWIRE_STAGE2=<w>,<headRows < kTopFileRows>,<f>) a lifted row could swap a first-five row for another; the pass is then
// off, on stderr and in the note (CodeRabbit #1074). The default head is 20.
//
// A table file that cannot be used is reported on stderr and DISCLOSEd: the pass is off and stage 2's note says so.
// DETERMINISTIC: candidates in sorted order; maxima and counts in neighbourhood order; file ranks by (value desc, path asc); the table sums
// int64 fixed point in tree order.
// INCLUDED BY forstage2learn.h only, after the stage-2 feature enum and before applyStage2 (it reads kS2* and calls nothing back).
#include "infra/Diagnostics.h"
#include "infra/emit.h"
#include "infra/namesplit.h"
#include "learnedtrees.h"
#include "model.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{
inline constexpr std::uint32_t    kTopFileRows      = 5;      // the candidates come from the first kTopFileRows sorted rows
inline constexpr std::uint32_t    kTopFileCountRows = 20;     // n20: a file's rows among the first 20
inline constexpr float            kTopFileNoSecond  = -64.0f; // ds2 when the file has one neighbourhood row
inline constexpr std::string_view kTopFileSchema    = "ripwire.stage2_topfile_trees/v1";

// The stage-2 feature columns a candidate's representative carries (rep_*), by stage-2 index.
inline constexpr std::array<std::uint32_t, 14> kTopFileRepCols = { kS2Place,    kS2FileRank,  kS2InFileRank,     kS2SizeBucket, kS2BodyRel,
                                                                   kS2CoverRel, kS2CoverBand, kS2NameInTask,     kS2TitleCover, kS2NInner,
                                                                   kS2Share,    kS2Exclusive, kS2AnchorSame,     kS2Family };
enum TopFileCol : std::uint32_t
{
    kTfNegLogPos,
    kTfPos,
    kTfIsInit,
    kTfIsTop,
    kTfDs,
    kTfDs2,
    kTfNK,
    kTfN20,
    kTfRep0,
    kTfFileBodyMax = kTfRep0 + std::uint32_t( kTopFileRepCols.size() ),
    kTfFileCoverMax,
    kTfFileTitleMax,
    kTfFileNitAny,
    kTfFileRowsLog,
    kTfFileCoverRank,
    kTfFileTitleRank,
    kTopFileColumns
};
inline constexpr std::array<std::string_view, kTopFileColumns> kTopFileColNames = {
    "neglogpos",     "pos",           "is_init",       "is_top",           "ds",            "ds2",           "n_k",          "n20",
    "rep_place",     "rep_filerank",  "rep_infilerank", "rep_sizebucket",  "rep_body_rel",  "rep_cover_rel", "rep_cover_band", "rep_name_in_task",
    "rep_title_cover", "rep_n_inner", "rep_share",     "rep_exclusive",    "rep_anchor_same", "rep_family",   "file_body_max", "file_cover_max",
    "file_title_max", "file_nit_any", "file_rows_log", "file_cover_rank",  "file_title_rank" };

inline constexpr LearnedTreesBounds kTopFileBounds { .schema   = kTopFileSchema,
                                                     .featMin  = kTopFileColumns,
                                                     .featMax  = kTopFileColumns,
                                                     .maxShift = kStage2MaxLeafShift,
                                                     .maxTrees = kStage2MaxTrees,
                                                     .maxNodes = kStage2MaxNodes,
                                                     .maxDepth = kStage2MaxTreeDepth };

// The pass's state for one answer: off (unset), a usable table, an unusable file, or a head too short for it (the DISCLOSE sink: the
// note names either).
struct Stage2TopFile
{
    std::optional<LearnedTrees> trees;
    bool                        unusable  = false;
    bool                        headShort = false;

    enum class DisclosureWhy : std::uint8_t
    {
        TableUnusable,   // the RIPWIRE_STAGE2_TOPFILE file is unreadable or fails validation
        HeadTooShort,    // the chooser (table or candidate dump) was asked for, but stage 2's head is under kTopFileRows rows
    };
    void disclose( DisclosureWhy why ) noexcept
    {
        unusable  = unusable || why == DisclosureWhy::TableUnusable;
        headShort = headShort || why == DisclosureWhy::HeadTooShort;
    }
};

inline Stage2TopFile stage2TopFileTable()
{
    LearnedTreesFromEnv e = learnedTreesFromEnv( "RIPWIRE_STAGE2_TOPFILE", kTopFileBounds, "the top-slot file chooser is off" );
    Stage2TopFile       t { std::move( e.trees ), false, false };
    if( e.set && !t.trees )
    {
        DISCLOSE( t, Stage2TopFile::DisclosureWhy::TableUnusable, "RIPWIRE_STAGE2_TOPFILE: the table file is unusable; the top-slot chooser is off and the note says so" );
    }
    return t;
}

// `t` for a stage 2 whose head is `headRows` rows: under kTopFileRows the chooser (table or candidate dump) is off, on stderr and in the note.
inline Stage2TopFile stage2TopFileForHead( Stage2TopFile t, std::uint32_t headRows )
{
    if( headRows < kTopFileRows && ( t.trees || stage2DumpPath( "RIPWIRE_STAGE2_TOPFILE_FEATURES" ) != nullptr ) )
    {
        rw::emitTo( stderr, "ripwire: RIPWIRE_STAGE2_TOPFILE: stage 2's head is {} rows, under the chooser's {} — the top-slot chooser is off (no candidate dump)\n",
                    headRows, kTopFileRows );
        t.trees.reset();
        DISCLOSE( t, Stage2TopFile::DisclosureWhy::HeadTooShort, "RIPWIRE_STAGE2 headRows under kTopFileRows: the top-slot chooser is off and the note says so" );
    }
    return t;
}

namespace topfiledetail
{
// A package's entry file: __init__.py, mod.rs, lib.rs, or a basename whose part before its first '.' is `index`.
inline constexpr std::array<std::string_view, 3> kInitBasenames = { "__init__.py", "lib.rs", "mod.rs" };
inline bool isInitFile( std::string_view path ) noexcept
{
    const std::string_view base = namesplit::afterLast( path, "/" );
    return std::ranges::find( kInitBasenames, base ) != kInitBasenames.end() || base.substr( 0, base.find( '.' ) ) == "index";
}

// Per file of the neighbourhood (by fileId): the maxima of body_rel / cover_rel / title_cover / name_in_task, the row count, and the two ranks.
struct FileAgg
{
    std::uint32_t fileId    = 0;
    float         bodyMax   = 0.0f;
    float         coverMax  = 0.0f;
    float         titleMax  = 0.0f;
    float         nitMax    = 0.0f;
    std::uint32_t rows      = 0;
    std::uint32_t coverRank = 0;
    std::uint32_t titleRank = 0;
};

// `x` row-major in `ids` order (stage2Features); returns one FileAgg per distinct file, and `slotOf[fileId]` = its index there.
inline std::vector<FileAgg> fileAggregates( const IngestResult& ing, std::span<const NodeId> ids, std::span<const float> x, std::vector<std::int32_t>& slotOf )
{
    std::vector<FileAgg> agg;
    slotOf.assign( ing.files.size(), -1 );
    for( std::size_t r = 0; r < ids.size(); ++r )
    {
        const std::uint32_t fid = ing.symbols[ids[r]].fileId;
        const float*        f   = x.data() + r * kStage2FeatCount;
        if( slotOf[fid] < 0 )
        {
            slotOf[fid] = std::int32_t( agg.size() );
            agg.push_back( FileAgg { .fileId = fid, .bodyMax = f[kS2BodyRel], .coverMax = f[kS2CoverRel], .titleMax = std::max( 0.0f, f[kS2TitleCover] ),
                                     .nitMax = f[kS2NameInTask], .rows = 0 } );
        }
        FileAgg& a = agg[std::size_t( slotOf[fid] )];
        a.bodyMax  = std::max( a.bodyMax, f[kS2BodyRel] );
        a.coverMax = std::max( a.coverMax, f[kS2CoverRel] );
        a.titleMax = std::max( a.titleMax, f[kS2TitleCover] );
        a.nitMax   = std::max( a.nitMax, f[kS2NameInTask] );
        ++a.rows;
    }
    std::vector<std::uint32_t> by( agg.size() );
    for( std::uint32_t k = 0; k < by.size(); ++k )
    {
        by[k] = k;
    }
    const auto pathOf = [&]( std::uint32_t k ) { return rootRelPath( ing, agg[k].fileId ); };
    std::ranges::sort( by, [&]( std::uint32_t a, std::uint32_t b )
                       {
                           if( agg[a].coverMax != agg[b].coverMax ) { return agg[a].coverMax > agg[b].coverMax; }
                           if( agg[a].bodyMax != agg[b].bodyMax ) { return agg[a].bodyMax > agg[b].bodyMax; }
                           return pathOf( a ) < pathOf( b );
                       } );
    for( std::uint32_t n = 0; n < by.size(); ++n )
    {
        agg[by[n]].coverRank = n;
    }
    std::ranges::sort( by, [&]( std::uint32_t a, std::uint32_t b )
                       {
                           if( agg[a].titleMax != agg[b].titleMax ) { return agg[a].titleMax > agg[b].titleMax; }
                           if( agg[a].coverMax != agg[b].coverMax ) { return agg[a].coverMax > agg[b].coverMax; }
                           return pathOf( a ) < pathOf( b );
                       } );
    for( std::uint32_t n = 0; n < by.size(); ++n )
    {
        agg[by[n]].titleRank = n;
    }
    return agg;
}
} // namespace topfiledetail

// What the pass reads of stage 2: its neighbourhood in feature-row order and the features (stage2Features), the scores by id (int64 fixed
// point at 2^-leafShift, held in double).
struct TopFileInputs
{
    const IngestResult&        ing;
    std::span<const NodeId>    ids;
    std::span<const float>     x;
    const std::vector<double>& s;
    std::uint32_t              leafShift = 0;
};

// The candidates of one answer: each one's position among the first kTopFileRows sorted rows, and its kTopFileColumns columns (row-major).
struct TopFileCandidates
{
    std::vector<std::uint32_t> pos;
    std::vector<float>         cols;
};

namespace topfiledetail
{
// The file's rows among the first `top` and the first kTopFileCountRows sorted rows, and its second row's position (-1: it has one).
struct FileCounts
{
    std::uint32_t nK     = 0;
    std::uint32_t n20    = 0;
    std::int32_t  second = -1;
};
inline FileCounts fileCounts( const IngestResult& ing, std::span<const NodeId> sorted, std::uint32_t fid, std::size_t top )
{
    FileCounts c;
    for( std::size_t q = 0, seen = 0; q < sorted.size(); ++q )
    {
        if( ing.symbols[sorted[q]].fileId != fid )
        {
            continue;
        }
        c.nK += q < top ? 1u : 0u;
        c.n20 += q < kTopFileCountRows ? 1u : 0u;
        c.second = ++seen == 2 ? std::int32_t( q ) : c.second;
    }
    return c;
}

// One candidate's columns: the representative at sorted position j, its file's counts and aggregates.
inline void candidateColumns( const TopFileInputs& in, std::span<const NodeId> sorted, std::uint32_t j, const FileCounts& n, const FileAgg& a, std::int32_t row,
                              float* v )
{
    const NodeId id  = sorted[j];
    const double den = std::ldexp( 1.0, int( in.leafShift ) );
    const double s0  = in.s[sorted[0]];
    v[kTfNegLogPos]  = float( -std::log1p( double( j ) ) );
    v[kTfPos]        = float( j );
    v[kTfIsInit]     = isInitFile( rootRelPath( in.ing, in.ing.symbols[id].fileId ) ) ? 1.0f : 0.0f;
    v[kTfIsTop]      = j == 0 ? 1.0f : 0.0f;
    v[kTfDs]         = float( ( in.s[id] - s0 ) / den );
    v[kTfDs2]        = n.second < 0 ? kTopFileNoSecond : float( ( in.s[sorted[std::size_t( n.second )]] - s0 ) / den );
    v[kTfNK]         = float( n.nK );
    v[kTfN20]        = float( n.n20 );
    const float* rep = in.x.data() + std::size_t( row ) * kStage2FeatCount;
    for( std::size_t k = 0; k < kTopFileRepCols.size(); ++k )
    {
        v[kTfRep0 + k] = rep[kTopFileRepCols[k]];
    }
    v[kTfFileBodyMax]   = a.bodyMax;
    v[kTfFileCoverMax]  = a.coverMax;
    v[kTfFileTitleMax]  = a.titleMax;
    v[kTfFileNitAny]    = a.nitMax;
    v[kTfFileRowsLog]   = float( std::log1p( double( a.rows ) ) );
    v[kTfFileCoverRank] = float( a.coverRank );
    v[kTfFileTitleRank] = float( a.titleRank );
}
} // namespace topfiledetail

// The candidates of stage 2's order `sorted`; fewer than two -> empty.
inline TopFileCandidates stage2TopFileCandidates( const TopFileInputs& in, std::span<const NodeId> sorted )
{
    TopFileCandidates          out;
    const std::size_t          top = std::min<std::size_t>( kTopFileRows, sorted.size() );
    std::vector<std::uint32_t> firstFiles;   // at most kTopFileRows: a linear scan is the cheapest set
    for( std::size_t j = 0; j < top; ++j )
    {
        const std::uint32_t fid = in.ing.symbols[sorted[j]].fileId;
        if( std::ranges::find( firstFiles, fid ) == firstFiles.end() )
        {
            firstFiles.push_back( fid );
            out.pos.push_back( std::uint32_t( j ) );
        }
    }
    if( out.pos.size() < 2 )
    {
        out.pos.clear();
        return out;
    }
    std::vector<std::int32_t>                 slotOf;
    const std::vector<topfiledetail::FileAgg> agg = topfiledetail::fileAggregates( in.ing, in.ids, in.x, slotOf );
    std::vector<std::int32_t>                 rowOf( in.ing.symbols.size(), -1 );
    for( std::size_t r = 0; r < in.ids.size(); ++r )
    {
        rowOf[in.ids[r]] = std::int32_t( r );
    }
    out.cols.assign( out.pos.size() * kTopFileColumns, 0.0f );
    for( std::size_t c = 0; c < out.pos.size(); ++c )
    {
        const NodeId        id  = sorted[out.pos[c]];
        const std::uint32_t fid = in.ing.symbols[id].fileId;
        topfiledetail::candidateColumns( in, sorted, out.pos[c], topfiledetail::fileCounts( in.ing, sorted, fid, top ), agg[std::size_t( slotOf[fid] )], rowOf[id],
                                         out.cols.data() + c * kTopFileColumns );
    }
    return out;
}

// RIPWIRE_STAGE2_TOPFILE_FEATURES=<file> (offline-research hook, inert when unset): a `# ripwire.stage2_topfile_features/v1` line, a header,
// then one row per candidate: its representative's id, path, line, kind tag and name (as RIPWIRE_STAGE2_FEATURES writes them), its
// position, the kTopFileColumns columns, and the table's score (empty when no table runs). An unwritable file is reported on stderr and
// nothing else changes.
inline void stage2TopFileDump( const IngestResult& ing, std::span<const NodeId> sorted, const TopFileCandidates& c, std::span<const std::int64_t> score )
{
    stage2DumpRows( "RIPWIRE_STAGE2_TOPFILE_FEATURES", "candidate",
                    [] { return stage2DumpHeader( "ripwire.stage2_topfile_features/v1", "id\tpath\tline\tkind\tname\tj", kTopFileColNames ) + "\tscore\n"; },
                    c.pos.size(),
                    [&]( std::string& text, std::size_t k )
                    {
                        stage2DumpSymbol( text, ing, sorted[c.pos[k]] );
                        std::format_to( std::back_inserter( text ), "\t{}", c.pos[k] );
                        stage2DumpCells( text, std::span( c.cols ).subspan( k * kTopFileColumns, kTopFileColumns ) );
                        text += k < score.size() ? std::format( "\t{}\n", score[k] ) : std::string( "\t\n" );
                    } );
}

// The pass: moves the chosen candidate's representative to the front of `sorted`. Returns its former position (0 = nothing moved).
inline std::uint32_t stage2TopFileApply( const Stage2TopFile& t, const TopFileInputs& in, std::vector<NodeId>& sorted )
{
    if( !t.trees && stage2DumpPath( "RIPWIRE_STAGE2_TOPFILE_FEATURES" ) == nullptr )
    {
        return 0;
    }
    const TopFileCandidates   c = stage2TopFileCandidates( in, sorted );
    std::vector<std::int64_t> score;
    for( std::size_t k = 0; t.trees && k < c.pos.size(); ++k )
    {
        score.push_back( learnedTreesPredict( *t.trees, c.cols.data() + k * kTopFileColumns ) );
    }
    stage2TopFileDump( in.ing, sorted, c, score );
    if( score.empty() )
    {
        return 0;
    }
    std::size_t best = 0;
    for( std::size_t k = 1; k < score.size(); ++k )
    {
        best = score[k] > score[best] ? k : best;   // ties keep the earlier position
    }
    const std::uint32_t j = c.pos[best];
    std::rotate( sorted.begin(), sorted.begin() + std::ptrdiff_t( j ), sorted.begin() + std::ptrdiff_t( j ) + 1 );
    return j;
}
} // namespace rw
