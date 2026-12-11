#pragma once

// cloneblock.h — NEARCLONE-BLOCK: a block COPIED INSIDE a bigger function, and the halves of an extract-method split.
//
// WHY A THIRD PASS. findClones (exact) and findClonesType3 (near) compare WHOLE bodies. A 12-line block pasted into a 40-line
// function shares ~100 of that function's ~300 normalized tokens with the original: an LCS ratio near 0.65, far under the near
// pass's 0.80. A helper split out of a function (extract-method) leaves each half under it too. Both are ONE CONTIGUOUS RUN of
// the original's normalized stream (the 0.7.1 near-clone probe measured runs of 97-133 tokens on all eight such fixtures), so
// this pass looks for exactly that: two candidate bodies that share a contiguous run of the same normalization --clones uses
// (identifiers $I, numbers $N, strings $S, keywords and punctuation kept) of at least kBlockMinTokens tokens, spanning at
// least kBlockMinLines lines and kBlockMinStatements statements, that the block idiom filter (blockRunIsIdiom) does not read as
// a table or a chain.
//
// WHAT IT LEAVES TO THE OTHER TWO. A pair whose bodies are exact twins is the exact pass's (one representative per distinct
// stream enters here, as in findClonesType3), and a pair the near pass reports is the near pass's (`nearPairs`), so a copy is
// one row, never two. A body nested inside the other (a closure, a local function) shares its own text with its parent by
// construction and is never a pair.
//
// ALGORITHM — winnowing (Schleimer, Wilkerson, Aiken, SIGMOD 2003). Each candidate's token stream is hashed as kBlockGram-grams;
// in every window of kBlockWindow consecutive gram hashes the least one is SELECTED (the rightmost on a tie). Any run of
// kBlockWindow + kBlockGram - 1 = kBlockMinTokens shared tokens holds one whole window in both bodies, whose least hash is the
// same gram in both, so every qualifying run shares at least one selected gram: the guarantee that lets the pass keep ~2/(W+1)
// of the positions (about 4 %) and still miss nothing at the floor. Selected grams are grouped by hash; a group held by more
// than kBlockMaxBucket bodies is boilerplate and seeds nothing. Each pair's seeds are walked in (diagonal, position) order, and
// a seed is verified token by token and extended both ways to the maximal shared run; a seed inside a run already extended on
// its diagonal is skipped. The pair's longest qualifying run is its row.
//
// COST. One tokenization of every function body (as findClonesType3 does), 8 bytes per token for the ids and lines, 16 per
// selected gram; seeds are bounded by kBlockMaxBucket per gram and by kBlockMaxSeeds in all (a cut pass sets `capped`).
// Deterministic: candidates in (file, id) order, ids interned in that order, every sort total, rows by (first id, second id).

#include "clones.h"
#include "infra/hashutil.h"
#include "infra/sortutil.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

inline constexpr std::uint32_t kBlockMinTokens     = 60;   // the shared run's floor, in normalized tokens
inline constexpr std::uint32_t kBlockMinLines      = 8;    // ... in physical lines, in BOTH members (the lesser span)
inline constexpr std::uint32_t kBlockMinStatements = 3;    // ... in statements (blockRunStatements)
inline constexpr std::uint32_t kBlockGram          = 16;   // winnowing k
inline constexpr std::uint32_t kBlockWindow        = kBlockMinTokens - kBlockGram + 1;   // winnowing w: w + k - 1 = the floor
inline constexpr std::size_t   kBlockMaxBucket     = 64;   // a selected gram in more bodies than this seeds nothing (boilerplate)
inline constexpr std::size_t   kBlockMaxSeeds      = 4'000'000;   // cost guard on the seed list (16 bytes each)
// The gating share: a block row gates only when its run is at least half the SMALLER member's body (a copy that IS most of a
// helper, or most of what a split moved), and is reported minor below it.
inline constexpr std::uint32_t kBlockGatePct       = 50;
// The idiom filter's table arm (cloneblockdetail::LiteralTexts): a run is a table when this share of its lines differ in a literal.
inline constexpr std::uint32_t kBlockTableLinePct  = 67;
static_assert( kBlockWindow >= 1 && kBlockGram >= 1, "the winnowing guarantee needs a window and a gram" );

namespace cloneblockdetail
{

// One candidate body: its symbol and its slice of the flat token arrays.
struct Cand
{
    NodeId        id;
    std::uint32_t first;   // index of its first token in the flat arrays
    std::uint32_t len;     // its normalized token count
};

// One selected gram: its hash, the candidate holding it and the gram's first token (relative to the candidate).
struct Mark
{
    std::uint64_t hash;
    std::uint32_t cand;
    std::uint32_t pos;
};

// One seed: two candidates (a < b) sharing a selected gram at pa / pb.
struct Seed
{
    std::uint32_t a, b, pa, pb;
    std::int64_t  diag() const noexcept { return std::int64_t( pa ) - std::int64_t( pb ); }
};

// The pass's flat state: every candidate's interned ids and physical lines, and the interner's reverse table.
struct Streams
{
    std::vector<Cand>          cands;
    std::vector<std::uint32_t> ids;
    std::vector<std::uint32_t> lines;
    std::vector<std::string>   text;   // interned id -> normalized token text
};

inline std::uint64_t gramHash( const std::uint32_t* t ) noexcept
{
    std::uint64_t h = hashutil::kFnv1aOffset64;
    for( std::uint32_t k = 0; k < kBlockGram; ++k )
    {
        h = hashutil::multiplyModulo64( h ^ ( std::uint64_t( t[k] ) + 0x9e3779b97f4a7c15ull ), hashutil::kFnv1aPrime64 );
    }
    return h ^ ( h >> 29 );
}

// The rightmost least hash in g[begin, end).
inline std::uint32_t windowMin( const std::vector<std::uint64_t>& g, std::uint32_t begin, std::uint32_t end ) noexcept
{
    std::uint32_t at = begin;
    for( std::uint32_t i = begin + 1; i < end; ++i )
    {
        at = g[i] <= g[at] ? i : at;
    }
    return at;
}

// Winnow one candidate: in every window of kBlockWindow gram hashes the least (rightmost on a tie), each position once. A window
// whose least is still inside it only has to compare the one hash that entered; one that lost its least is rescanned.
inline void winnow( const Streams& s, std::uint32_t ci, std::vector<Mark>& out )
{
    const Cand& c = s.cands[ci];
    if( c.len < kBlockGram + kBlockWindow - 1 )
    {
        return;
    }
    const std::uint32_t        grams = c.len - kBlockGram + 1;
    std::vector<std::uint64_t> g( grams );
    for( std::uint32_t i = 0; i < grams; ++i )
    {
        g[i] = gramHash( s.ids.data() + c.first + i );
    }
    std::uint32_t minAt = windowMin( g, 0, kBlockWindow );
    out.push_back( { g[minAt], ci, minAt } );
    for( std::uint32_t end = kBlockWindow + 1; end <= grams; ++end )
    {
        const std::uint32_t was = minAt;
        minAt = minAt < end - kBlockWindow ? windowMin( g, end - kBlockWindow, end ) : g[end - 1] <= g[minAt] ? end - 1 : minAt;
        if( minAt != was )
        {
            out.push_back( { g[minAt], ci, minAt } );
        }
    }
}

// The paren/bracket depth step of one normalized token: +1 on ( [, -1 on ) ], 0 otherwise. Braces do not count: a C-family body
// is one brace block, and its statements sit inside it.
inline int bracketStep( const std::string& t ) noexcept
{
    static constexpr std::string_view kOpen = "([", kClose = ")]";
    if( t.size() != 1 )
    {
        return 0;
    }
    return kOpen.find( t[0] ) != std::string_view::npos ? 1 : kClose.find( t[0] ) != std::string_view::npos ? -1 : 0;
}

// Whether a line break between `before` and `t` (outside parentheses and brackets) starts a statement: the line before does
// not continue (it ends in `,` `(` `[` `{` `.` or an operator, or in `;`, which counts itself) and the next line does not
// continue (it starts with `.` `)` `]` `}` or an operator). `:` ends a Python block opener (`if x:`), so it starts one.
inline bool breakStartsStatement( const std::string& before, const std::string& t ) noexcept
{
    static constexpr std::string_view kContinuesAfter  = ",([{.+-*/%=<>&|^!?~;";
    static constexpr std::string_view kContinuesBefore = ".)]}+-*/%=<>&|^?:";
    const auto oneOf = []( std::string_view set, const std::string& w ) { return w.size() == 1 && set.find( w[0] ) != std::string_view::npos; };
    return !oneOf( kContinuesAfter, before ) && !oneOf( kContinuesBefore, t );
}

// Statements in a run of normalized tokens: a `;` outside parentheses and brackets, and a line break outside them that
// breakStartsStatement accepts. A table literal (every line ends in `,`), a builder or fluent chain (every line starts with `.`)
// and one call spread over lines are one statement each, whatever their length.
inline std::uint32_t blockRunStatements( const Streams& s, std::uint32_t from, std::uint32_t to )
{
    std::uint32_t statements = 1;
    int           depth      = 0;
    for( std::uint32_t i = from; i < to; ++i )
    {
        const std::string& t = s.text[ s.ids[i] ];
        const bool newLine = i > from && s.lines[i] != s.lines[i - 1];
        statements += newLine && depth == 0 && breakStartsStatement( s.text[ s.ids[i - 1] ], t ) ? 1u : 0u;
        statements += t == ";" && depth == 0 && i + 1 < to ? 1u : 0u;
        depth = std::max( 0, depth + bracketStep( t ) );
    }
    return statements;
}

using Interner = HashMap<std::string, std::uint32_t>;

// Append one body's interned normalized tokens and their physical lines to `s`; returns the stream's hash (the exact-twin key).
inline std::uint64_t appendBody( Streams& s, Interner& interner, const std::string& bytes, const Symbol& sym )
{
    std::uint32_t line = sym.line + std::uint32_t( std::count( bytes.begin() + sym.sigStartByte, bytes.begin() + sym.sigEndByte, '\n' ) );
    std::size_t   at   = sym.sigEndByte;
    std::uint64_t sh   = hashutil::kFnv1aOffset64;
    scanCodeTokens( bytes, sym.sigEndByte, sym.endByte, usesHashLineComments( sym.lang ), false,
                    [ & ]( std::string_view token, CodeTokenKind kind )
                    {
                        const std::size_t off = std::size_t( token.data() - bytes.data() );
                        line += std::uint32_t( std::count( bytes.begin() + at, bytes.begin() + off, '\n' ) );
                        at = off;
                        const std::string_view norm = cloneNormalizedForm( token, kind );
                        const auto [ it, fresh ] = interner.try_emplace( std::string( norm.empty() ? token : norm ), std::uint32_t( s.text.size() ) );
                        if( fresh )
                        {
                            s.text.push_back( it->first );
                        }
                        s.ids.push_back( it->second );
                        s.lines.push_back( line );
                        sh = hashutil::multiplyModulo64( sh ^ ( std::uint64_t( it->second ) + 1 ), hashutil::kFnv1aPrime64 );
                    } );
    return sh;
}

// Whether the symbol's signature and body spans still fit the file read now.
inline bool spanFits( const Symbol& sym, const std::string& bytes ) noexcept
{
    return sym.sigStartByte <= sym.sigEndByte && sym.sigEndByte <= sym.endByte && sym.endByte <= bytes.size();
}

// Tokenize every candidate body (function/method with a real body, >= kBlockMinTokens tokens, one per distinct stream).
inline Streams readCandidates( const IngestResult& ing )
{
    Streams                        s;
    Interner                       interner;
    HashMap<std::uint64_t, NodeId> streamSeen;
    const SymbolsByFile byFile = symbolsByFileInIdOrder(
        ing, []( const Symbol& sym ) { return ( sym.kind == SymKind::Function || sym.kind == SymKind::Method ) && sym.endByte > sym.sigEndByte; } );
    std::string bytes;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( byFile[f].empty() || !readCloneSourceFile( ing, f, bytes ) )
        {
            continue;   // degrade: an unreadable file contributes no candidates
        }
        for( const NodeId id : byFile[f] )
        {
            const Symbol& sym = ing.symbols[id];
            if( !spanFits( sym, bytes ) )
            {
                continue;   // the file changed since the scan: a clamped span would read a fragment
            }
            const std::size_t   first = s.ids.size();
            const std::uint64_t sh    = appendBody( s, interner, bytes, sym );
            const std::size_t   len   = s.ids.size() - first;
            if( len < kBlockMinTokens || !streamSeen.try_emplace( sh ^ len, id ).second )
            {
                s.ids.resize( first );   // under the floor, or an exact twin of an earlier body (the exact pass's)
                s.lines.resize( first );
                continue;
            }
            s.cands.push_back( { id, std::uint32_t( first ), std::uint32_t( len ) } );
        }
    }
    return s;
}

inline std::uint64_t pairKey( NodeId a, NodeId b ) noexcept
{
    return a < b ? ( std::uint64_t( a ) << 32 ) | b : ( std::uint64_t( b ) << 32 ) | a;
}

// Two bodies that cannot be a block pair: one nested in the other (same file, overlapping spans), or a pair the near pass has.
inline bool pairExcluded( const IngestResult& ing, NodeId a, NodeId b, const std::vector<std::uint64_t>& nearPairs )
{
    const Symbol& x = ing.symbols[a];
    const Symbol& y = ing.symbols[b];
    if( x.fileId == y.fileId && x.sigStartByte < y.endByte && y.sigStartByte < x.endByte )
    {
        return true;
    }
    return rw::sortutil::binarySearch( nearPairs, pairKey( a, b ) );
}

// The end of the selected-gram group that starts at marks[i] (one hash), and how many distinct candidates hold it.
inline std::size_t gramGroupEnd( const std::vector<Mark>& marks, std::size_t i, std::size_t& distinct ) noexcept
{
    std::size_t j = i + 1;
    distinct      = 1;
    for( ; j < marks.size() && marks[j].hash == marks[i].hash; ++j )
    {
        distinct += marks[j].cand != marks[j - 1].cand ? 1u : 0u;
    }
    return j;
}

// Pair the entries of one group [i, j) across candidates; false when kBlockMaxSeeds cut it.
inline bool seedGroup( const std::vector<Mark>& marks, std::size_t i, std::size_t j, std::vector<Seed>& seeds, std::span<const std::uint32_t> candSide = {} )
{
    for( std::size_t x = i; x < j; ++x )
    {
        for( std::size_t y = x + 1; y < j; ++y )
        {
            if( marks[y].cand == marks[x].cand || ( !candSide.empty() && candSide[ marks[x].cand ] == candSide[ marks[y].cand ] ) )
            {
                continue;
            }
            if( seeds.size() >= kBlockMaxSeeds )
            {
                return false;
            }
            seeds.push_back( { marks[x].cand, marks[y].cand, marks[x].pos, marks[y].pos } );
        }
    }
    return true;
}

// The walk order of the seeds: by pair, then diagonal, then position along it.
inline bool seedLess( const Seed& x, const Seed& y ) noexcept
{
    if( x.a != y.a || x.b != y.b )
    {
        return x.a != y.a ? x.a < y.a : x.b < y.b;
    }
    return x.diag() != y.diag() ? x.diag() < y.diag() : x.pa < y.pa;
}

// Every seed: each selected-gram group held by 2..kBlockMaxBucket candidates pairs its entries across candidates. The list
// comes back in (a, b, diagonal, position) order, the order bestPairRun walks it in.
inline std::vector<Seed> seedPairs( std::vector<Mark>& marks, bool& capped, std::span<const std::uint32_t> candSide = {} )
{
    std::sort( marks.begin(), marks.end(), []( const Mark& x, const Mark& y )
               { return x.hash != y.hash ? x.hash < y.hash : x.cand != y.cand ? x.cand < y.cand : x.pos < y.pos; } );
    std::vector<Seed> seeds;
    std::size_t       distinct = 0;
    for( std::size_t i = 0, j = 0; i < marks.size() && !capped; i = j )
    {
        j = gramGroupEnd( marks, i, distinct );
        if( distinct >= 2 && distinct <= kBlockMaxBucket && j - i <= 2 * kBlockMaxBucket )
        {
            capped = !seedGroup( marks, i, j, seeds, candSide );
        }
    }
    std::sort( seeds.begin(), seeds.end(), seedLess );
    return seeds;
}

// One maximal shared run, in candidate-relative token positions.
struct Run
{
    std::uint32_t pa = 0, pb = 0, len = 0;
};

// The run cut to whole lines in both bodies: a maximal run usually starts on the tail of a line that only matches from its last
// token on (`if x is None :` against `if not y :` shares the `:`), and ends on the head of one; those partial lines are no part of
// the copied block, so the run starts at the first token that opens a line in both bodies and ends at the last that closes one.
inline Run trimToLines( const Streams& s, const Seed& sd, Run r )
{
    const Cand&          ca = s.cands[sd.a];
    const Cand&          cb = s.cands[sd.b];
    const std::uint32_t* la = s.lines.data() + ca.first;
    const std::uint32_t* lb = s.lines.data() + cb.first;
    const auto opens  = [ & ]( std::uint32_t pa, std::uint32_t pb ) { return ( pa == 0 || la[pa - 1] != la[pa] ) && ( pb == 0 || lb[pb - 1] != lb[pb] ); };
    const auto closes = [ & ]( std::uint32_t pa, std::uint32_t pb )
    { return ( pa + 1 == ca.len || la[pa + 1] != la[pa] ) && ( pb + 1 == cb.len || lb[pb + 1] != lb[pb] ); };
    while( r.len != 0 && !opens( r.pa, r.pb ) )
    {
        ++r.pa;
        ++r.pb;
        --r.len;
    }
    while( r.len != 0 && !closes( r.pa + r.len - 1, r.pb + r.len - 1 ) )
    {
        --r.len;
    }
    return r;
}

// The seed's maximal run cut to whole lines (trimToLines), or len 0 when the seed is a hash collision.
inline Run extendSeed( const Streams& s, const Seed& sd )
{
    const Cand&          ca = s.cands[sd.a];
    const Cand&          cb = s.cands[sd.b];
    const std::uint32_t* ta = s.ids.data() + ca.first;
    const std::uint32_t* tb = s.ids.data() + cb.first;
    if( !std::equal( ta + sd.pa, ta + sd.pa + kBlockGram, tb + sd.pb ) )
    {
        return {};
    }
    std::uint32_t lo = 0;
    while( sd.pa > lo && sd.pb > lo && ta[sd.pa - lo - 1] == tb[sd.pb - lo - 1] )
    {
        ++lo;
    }
    std::uint32_t hi = kBlockGram;
    while( sd.pa + hi < ca.len && sd.pb + hi < cb.len && ta[sd.pa + hi] == tb[sd.pb + hi] )
    {
        ++hi;
    }
    return trimToLines( s, sd, { sd.pa - lo, sd.pb - lo, lo + hi } );
}

// The lesser physical-line span of the run over its two bodies.
inline std::uint32_t runLineSpan( const Streams& s, const Seed& sd, const Run& r )
{
    const std::uint32_t a = s.cands[sd.a].first + r.pa;
    const std::uint32_t b = s.cands[sd.b].first + r.pb;
    return std::min( s.lines[a + r.len - 1] - s.lines[a] + 1, s.lines[b + r.len - 1] - s.lines[b] + 1 );
}

// THE IDIOM FILTER's table arm. A run whose lines mostly differ in a LITERAL between the two bodies is a table (an assertion list
// `EXPECT_EQ( format( "{:4}", -42 ), " -42" );` row after row, a test vector, a literal-keyed dispatch), not a copied block: the
// normalization erases exactly what makes each row a different row. Stage 0 (NEARCLONE-BLOCK, five repos, 30 hand-labelled fires)
// found every idiom fire was this shape. The raw literal of each token is read back only for candidates that reached a
// qualifying run: a hash of its text, 0 on a non-literal.
class LiteralTexts
{
public:
    LiteralTexts( const IngestResult& ing, const Streams& s ) : ing_( ing ), s_( s ), byCand_( s.cands.size() ) {}

    // Lines of the run (in member a) that hold a literal spelled differently in the two bodies, over all the run's lines;
    // the run is a table when that share reaches kBlockTableLinePct.
    bool isTable( const Seed& sd, std::uint32_t pa, std::uint32_t pb, std::uint32_t len )
    {
        const std::vector<std::uint64_t>& la = of( sd.a );
        const std::vector<std::uint64_t>& lb = of( sd.b );
        if( la.size() != s_.cands[sd.a].len || lb.size() != s_.cands[sd.b].len )
        {
            return false;   // the file changed since the scan: no evidence of a table, the row stands
        }
        const std::uint32_t* lines   = s_.lines.data() + s_.cands[sd.a].first;
        std::uint32_t        total   = 0;
        std::uint32_t        varying = 0;
        bool                 lineVaries = false;
        for( std::uint32_t i = 0; i < len; ++i )
        {
            if( i == 0 || lines[pa + i] != lines[pa + i - 1] )
            {
                ++total;
                varying += lineVaries ? 1u : 0u;
                lineVaries = false;
            }
            lineVaries = lineVaries || la[pa + i] != lb[pb + i];
        }
        varying += lineVaries ? 1u : 0u;
        return varying * 100 >= total * kBlockTableLinePct;
    }

private:
    const std::vector<std::uint64_t>& of( std::uint32_t ci )
    {
        std::vector<std::uint64_t>& out = byCand_[ci];
        if( out.empty() )
        {
            const Symbol& sym = ing_.symbols[ s_.cands[ci].id ];
            if( readCloneSourceFile( ing_, sym.fileId, bytes_ ) && sym.endByte <= bytes_.size() )
            {
                scanCodeTokens( bytes_, sym.sigEndByte, sym.endByte, usesHashLineComments( sym.lang ), false,
                                [ & ]( std::string_view token, CodeTokenKind kind )
                                {
                                    const bool literal = kind == CodeTokenKind::Number || kind == CodeTokenKind::String;
                                    out.push_back( literal ? ( hashutil::fnv1a64( token ) | 1u ) : 0u );
                                } );
            }
        }
        return out;
    }

    const IngestResult&                     ing_;
    const Streams&                          s_;
    std::vector<std::vector<std::uint64_t>> byCand_;
    std::string                             bytes_;
};

// The pair's longest qualifying run over its seeds [i, j) (one pair, in diagonal then position order); len 0 when none
// qualifies. A seed inside a run its diagonal already extended is skipped.
inline Run bestPairRun( const Streams& s, const std::vector<Seed>& seeds, std::size_t i, std::size_t j, LiteralTexts& literals )
{
    Run           best;
    std::int64_t  diag    = 0;
    std::uint32_t diagEnd = 0;
    bool          seen    = false;
    for( std::size_t k = i; k < j; ++k )
    {
        const Seed& sd = seeds[k];
        if( seen && sd.diag() == diag && sd.pa < diagEnd )
        {
            continue;
        }
        const Run r = extendSeed( s, sd );
        if( r.len == 0 )
        {
            continue;   // a hash collision, or no whole line in the run
        }
        seen    = true;
        diag    = sd.diag();
        diagEnd = r.pa + r.len;
        const std::uint32_t at = s.cands[sd.a].first + r.pa;
        if( r.len >= kBlockMinTokens && r.len > best.len && runLineSpan( s, sd, r ) >= kBlockMinLines
            && blockRunStatements( s, at, at + r.len ) >= kBlockMinStatements && !literals.isTable( sd, r.pa, r.pb, r.len ) )
        {
            best = r;
        }
    }
    return best;
}

// The row of one qualifying pair, members in id order, each with the run's first and last line in its body.
inline CloneGroup blockGroupOf( const Streams& s, const Seed& sd, const Run& r )
{
    const Cand& ca     = s.cands[sd.a];
    const Cand& cb     = s.cands[sd.b];
    const bool  aFirst = ca.id < cb.id;
    const Cand& lo     = aFirst ? ca : cb;
    const Cand& hi     = aFirst ? cb : ca;
    const std::uint32_t loAt = lo.first + ( aFirst ? r.pa : r.pb ), hiAt = hi.first + ( aFirst ? r.pb : r.pa );
    CloneGroup g{ { lo.id, hi.id }, r.len, 4, float( r.len ) / float( std::min( ca.len, cb.len ) ) };
    g.runLine[0] = s.lines[loAt];
    g.runLine[1] = s.lines[hiAt];
    g.runEnd[0]  = s.lines[loAt + r.len - 1];
    g.runEnd[1]  = s.lines[hiAt + r.len - 1];
    return g;
}

// Every member pair of the near pass's groups, as sorted pair keys.
inline std::vector<std::uint64_t> nearPairKeys( const std::vector<CloneGroup>& nearGroups )
{
    std::vector<std::uint64_t> keys;
    for( const CloneGroup& g : nearGroups )
    {
        for( std::size_t m = 1; m < g.members.size(); ++m )
        {
            keys.push_back( pairKey( g.members[0], g.members[m] ) );
        }
    }
    sortutil::sortUnique( keys );
    return keys;
}

}   // namespace cloneblockdetail

// The block pairs of `ing`: CloneGroup{ {lo, hi}, run tokens, type 4, similarity = run / smaller body } with runLine / runEnd =
// the run's first and last line in each member. `nearGroups` = findClonesType3's output (those pairs are skipped).
// `capped` (optional) is set when kBlockMaxSeeds cut the seed list: the rows are then a floor.
inline std::vector<CloneGroup> findClonesBlock( const IngestResult& ing, const std::vector<CloneGroup>& nearGroups, bool* capped = nullptr,
                                                const CloneSides* sides = nullptr )
{
    using namespace cloneblockdetail;
    const std::vector<std::uint64_t> nearPairs = nearPairKeys( nearGroups );
    const Streams                    s         = readCandidates( ing );
    std::vector<Mark>                marks;
    for( std::uint32_t ci = 0; ci < s.cands.size(); ++ci )
    {
        winnow( s, ci, marks );
    }
    bool                    cut   = false;
    std::vector<std::uint32_t> candSide;   // --cross-root only
    for( std::uint32_t ci = 0; sides != nullptr && ci < s.cands.size(); ++ci )
    {
        candSide.push_back( ( *sides )[ ing.symbols[ s.cands[ci].id ].fileId ] );
    }
    const std::vector<Seed> seeds = seedPairs( marks, cut, candSide );
    std::vector<Mark>().swap( marks );

    std::vector<CloneGroup> out;
    LiteralTexts            literals( ing, s );
    for( std::size_t i = 0, j = 0; i < seeds.size(); i = j )
    {
        for( j = i; j < seeds.size() && seeds[j].a == seeds[i].a && seeds[j].b == seeds[i].b; ++j )
        {
        }
        if( pairExcluded( ing, s.cands[ seeds[i].a ].id, s.cands[ seeds[i].b ].id, nearPairs ) )
        {
            continue;
        }
        const Run best = bestPairRun( s, seeds, i, j, literals );
        if( best.len != 0 )
        {
            out.push_back( blockGroupOf( s, seeds[i], best ) );
        }
    }
    std::sort( out.begin(), out.end(), []( const CloneGroup& p, const CloneGroup& q )
               { return p.members[0] != q.members[0] ? p.members[0] < q.members[0] : p.members[1] < q.members[1]; } );
    if( capped != nullptr )
    {
        *capped = cut;
    }
    return out;
}

// The gating share of a block group in integer percent (run / smaller body), floored.
inline std::uint32_t blockSharePct( const CloneGroup& g ) noexcept
{
    return std::uint32_t( g.similarity * 100.0f + 1e-4f );
}

// The run's line span, the lesser over the two members (what kBlockMinLines was checked against).
inline std::uint32_t blockRunLines( const CloneGroup& g ) noexcept
{
    return std::min( g.runEnd[0] - g.runLine[0], g.runEnd[1] - g.runLine[1] ) + 1;
}

}   // namespace rw
