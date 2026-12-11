#pragma once
// rankfusion.h — NAME/PROSE FUSION for long mixed --for tasks (sprint073/rank-fusion).
//
// WHY. lexical.h chooseForRanker picks ONE ranker per task: whole-name BM25 when the task is a symbol lookup,
// subtoken+body BM25 otherwise. A pasted issue is both at once — a paragraph of prose that also spells a few exact
// symbol names — and the router (correctly) sends it down the prose route, where an exactly-named symbol competes as
// one subtoken bag among thousands. The B8 mention anchor (mention.h) recovers the UNAMBIGUOUS names with a hard lift
// and deliberately refuses a name defined in many files (precision over recall). That refused remainder is this
// file's subject: `handle`, `forward`, `run` named in the issue AND defined 40 times — the name cannot pick the
// definition, the prose can.
//
// WHAT. On a long task with code-like tokens, run the name-exact ranker over THOSE TOKENS ONLY and fold its score into
// the prose score as a bounded blend:
//
//     fused = prose * ( 1 + beta * n ) + gamma * proseTop * n        n = nameScore / max nameScore, in (0, 1]
//
// The multiplicative half is the AND: a named symbol rises in proportion to how well the prose already matches it, so
// among forty namesakes the one the issue describes wins. The additive half is the floor: a named symbol the prose
// ranker scored zero (its blind spot — a name with no body words in common with the issue) still becomes a candidate,
// bounded at gamma of the top prose score so it can never outrank real prose evidence on the name alone. A symbol the
// name ranker scored zero is untouched (n = 0), so the name ranker's blind spot zeroes nothing either.
//
// SCOPE. A method whose ENCLOSING scope the task spells as code (`Truncator` named, `Truncator.words` edited) takes the
// multiplicative half only, at kFusionDefaultScopePct of a name hit: the class name cannot pick the method, the prose can,
// and with no additive floor a named class never floods the answer with every member it has.
//
// RARITY. A name's evidence falls with the number of FILES that define it: n is scaled by 1 / ( 1 + ( df - 1 ) / kFusionRarityHalfDf ),
// one at a name a single file defines, a half at five files, an eighth at thirty. Measured on the sprint's train half (the
// issue-signal table in the sprint notes): a code-shaped token one file defines points at an edited file about 40% of the
// time, 15% at 2-5 files, under 5% past that. BM25's own IDF is far flatter than that curve, so it is not left to carry it alone.
//
// GATE. Only when the routed ranker is subtoken+body AND the task has at least kFusionMinContentWords non-stopword
// words AND at least one code-like token. A short ordinary query (every in-repo eval row, every routing-eval row) has
// fewer words than the gate, takes none of this code, and is byte-identical. Pure function of (ing, task): no clock,
// no RNG, sequential float arithmetic in symbol-id order.
//
// KNOB. RIPWIRE_FUSION="<betaPct>,<gammaPct>,<scopePct>" overrides the three constants (the house experiment pattern:
// filepool.h, siblift.h); "0,0,0" turns the fusion off, which must reproduce the unfused ranking exactly.

#include "lexical.h"            // lexicalScoresNameExactRanked, splitRouteWords, routeLower, isRouteStopword
#include "model.h"              // scopeLastSegment — the innermost owner of a Symbol::scope
#include "infra/namesplit.h"    // hasIdentifierShape, isIdentChar, isIdentStart
#include <algorithm>
#include <array>
#include <cstdlib>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

inline constexpr std::size_t kFusionMinContentWords = 24;    // below this the task is a query, not an issue: the router owns it
inline constexpr std::size_t kFusionMaxTokens       = 32;    // distinct code-like tokens read, in task order
inline constexpr std::size_t kFusionMinTokenBytes   = 3;     // `os`, `np`, `id` name nothing worth a blend
inline constexpr std::size_t kFusionDefaultBetaPct  = 50;    // fused prose multiplier at n == 1 is ( 1 + beta )
inline constexpr std::size_t kFusionDefaultGammaPct = 10;    // name-only floor, as a share of the top prose score
inline constexpr std::size_t kFusionDefaultScopePct = 50;    // a member of a named scope: this share of beta, no floor
inline constexpr float       kFusionRarityHalfDf    = 4.f;   // defining files past the first at which a name's evidence halves
inline constexpr std::size_t kFusionMaxPct          = 400;   // env values past this are OFF, never a clamp-and-guess

struct NameProseFusion
{
    std::string              codeTokens;    // the task's code-like tokens, space-joined, task order, deduplicated
    std::vector<std::string> lowerTokens;   // the same tokens lowercased, same order
    float                    beta  = 0.f;
    float                    gamma = 0.f;
    float                    scope = 0.f;   // a named-scope member's n, as a share of a name hit's
    bool                     on() const noexcept { return !codeTokens.empty() && ( beta > 0.f || gamma > 0.f ); }
};

namespace rankfusion_detail
{

// "<betaPct>,<gammaPct>,<scopePct>" from RIPWIRE_FUSION; the defaults when unset; all zero = off for anything malformed or
// out of range (never a clamp-and-guess).
inline std::array<std::size_t, 3> fusionPercents()
{
    const char* env = std::getenv( "RIPWIRE_FUSION" );
    if( !env )
    {
        return { kFusionDefaultBetaPct, kFusionDefaultGammaPct, kFusionDefaultScopePct };
    }
    std::array<std::size_t, 3> vals  = { 0, 0, 0 };
    std::size_t                which = 0;
    bool                       digit = false;
    for( const char* p = env; *p != '\0'; ++p )
    {
        if( *p >= '0' && *p <= '9' )
        {
            vals[which] = vals[which] * 10 + std::size_t( *p - '0' );
            digit       = true;
            if( vals[which] > kFusionMaxPct )
            {
                return { 0, 0, 0 };
            }
        }
        else if( *p == ',' && which < 2 && digit )
        {
            ++which;
            digit = false;
        }
        else
        {
            return { 0, 0, 0 };
        }
    }
    if( which != 2 || !digit )
    {
        return { 0, 0, 0 };
    }
    return vals;
}

// does `name`, lowercased byte by byte, equal the already-lowercase `lower`?
inline bool equalsLowerAscii( std::string_view name, std::string_view lower ) noexcept
{
    if( name.size() != lower.size() )
    {
        return false;
    }
    for( std::size_t k = 0; k < name.size(); ++k )
    {
        const char c = name[k];
        if( ( ( c >= 'A' && c <= 'Z' ) ? char( c - 'A' + 'a' ) : c ) != lower[k] )
        {
            return false;
        }
    }
    return true;
}

// One whitespace word's identifier runs that are spelled as CODE: identifier shape (snake_case / camelCase), call form
// (`name(`), a member of a dotted or `::` chain, or a single backticked word. A plain English word is none of these.
inline void collectCodeLikeRuns( std::string_view word, std::vector<std::string>& seenLower, std::string& out )
{
    std::size_t k = 0;
    while( k < word.size() && seenLower.size() < kFusionMaxTokens )
    {
        if( !namesplit::isIdentChar( word[k] ) )
        {
            ++k;
            continue;
        }
        std::size_t e = k;
        while( e < word.size() && namesplit::isIdentChar( word[e] ) )
        {
            ++e;
        }
        const std::string_view tok   = word.substr( k, e - k );
        const char             prev  = k > 0 ? word[k - 1] : ' ';
        const char             next  = e < word.size() ? word[e] : ' ';
        const bool             chainAfter  = ( next == '.' && e + 1 < word.size() && namesplit::isIdentStart( word[e + 1] ) )
                                             || ( next == ':' && e + 1 < word.size() && word[e + 1] == ':' );
        const bool             chainBefore = ( prev == '.' && k >= 2 && namesplit::isIdentChar( word[k - 2] ) ) || ( prev == ':' && k >= 2 && word[k - 2] == ':' );
        const bool             codeLike    = namesplit::hasIdentifierShape( tok ) || next == '(' || chainAfter || chainBefore || ( prev == '`' && next == '`' );
        k = e;
        if( !codeLike || tok.size() < kFusionMinTokenBytes || !namesplit::isIdentStart( tok[0] ) )
        {
            continue;
        }
        std::string lower = routeLower( tok );
        if( std::find( seenLower.begin(), seenLower.end(), lower ) != seenLower.end() )
        {
            continue;
        }
        seenLower.push_back( std::move( lower ) );
        if( !out.empty() )
        {
            out += ' ';
        }
        out += tok;
    }
}

}   // namespace rankfusion_detail

// The fusion this task gets: empty (off) unless it is long prose carrying code-like tokens. A URL word is skipped whole —
// its host and path segments are dotted chains that name no symbol, and the mention anchor already reads the path.
inline NameProseFusion nameProseFusionFor( std::string_view task )
{
    NameProseFusion fusion;
    const auto [ betaPct, gammaPct, scopePct ] = rankfusion_detail::fusionPercents();
    if( betaPct == 0 && gammaPct == 0 )
    {
        return fusion;
    }
    std::size_t              contentWords = 0;
    std::vector<std::string> seenLower;
    std::string              tokens;
    for( const std::string_view w : splitRouteWords( task ) )
    {
        if( isRouteStopword( routeLower( w ) ) )
        {
            continue;
        }
        ++contentWords;
        if( w.find( "://" ) == std::string_view::npos )
        {
            rankfusion_detail::collectCodeLikeRuns( w, seenLower, tokens );
        }
    }
    if( contentWords < kFusionMinContentWords || tokens.empty() )
    {
        return fusion;
    }
    fusion.codeTokens  = std::move( tokens );
    fusion.lowerTokens = std::move( seenLower );
    fusion.beta        = float( betaPct ) / 100.f;
    fusion.gamma       = float( gammaPct ) / 100.f;
    fusion.scope       = float( scopePct ) / 100.f;
    return fusion;
}

// Fold the name-exact score of the task's code-like tokens into `lensRank` (the prose score, size == ing.symbols.size()).
// Returns how many symbols the blend touched; 0 means the vector is byte-identical to what it was.
inline std::uint32_t applyNameProseFusion( const IngestResult& ing, const NameProseFusion& fusion, const std::vector<float>* symbolScoreMul,
                                           std::vector<float>& lensRank )
{
    if( !fusion.on() || lensRank.size() != ing.symbols.size() || lensRank.empty() )
    {
        return 0;
    }
    const std::vector<float> nameScore = lexicalScoresNameExactRanked( ing, fusion.codeTokens, symbolScoreMul );
    if( nameScore.size() != lensRank.size() )
    {
        return 0;
    }
    float nameTop  = 0.f;
    float proseTop = 0.f;
    for( std::size_t i = 0; i < lensRank.size(); ++i )
    {
        nameTop  = std::max( nameTop, nameScore[i] );
        proseTop = std::max( proseTop, lensRank[i] );
    }
    if( !( nameTop > 0.f ) || !( proseTop > 0.f ) )
    {
        return 0;   // no token names a symbol, or the prose ranker found nothing to anchor the scale on
    }
    // which task token each symbol's name / innermost scope spells, and how many files define each token's name. Symbols are in
    // file order, so one "last file seen" per token counts distinct files; an out-of-order tree over-counts, the cautious side.
    constexpr std::uint32_t          kNoToken = std::numeric_limits<std::uint32_t>::max();
    const std::size_t                tokenCount = fusion.lowerTokens.size();
    std::vector<std::uint32_t>       nameToken( lensRank.size(), kNoToken );
    std::vector<std::uint32_t>       scopeToken( lensRank.size(), kNoToken );
    std::vector<std::uint32_t>       definingFiles( tokenCount, 0 );
    std::vector<std::uint32_t>       lastFile( tokenCount, kNoToken );
    const auto tokenOf = [ & ]( std::string_view word ) noexcept
    {
        for( std::size_t t = 0; t < tokenCount; ++t )
        {
            if( rankfusion_detail::equalsLowerAscii( word, fusion.lowerTokens[t] ) )
            {
                return std::uint32_t( t );
            }
        }
        return kNoToken;
    };
    for( std::size_t i = 0; i < lensRank.size(); ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( const std::uint32_t t = tokenOf( s.name ); t != kNoToken )
        {
            nameToken[i] = t;
            if( lastFile[t] != s.fileId )
            {
                lastFile[t] = s.fileId;
                ++definingFiles[t];
            }
        }
        if( fusion.scope > 0.f && !s.scope.empty() )
        {
            scopeToken[i] = tokenOf( scopeLastSegment( s.scope ) );
        }
    }
    const auto rarity = [ & ]( std::uint32_t t ) noexcept
    {
        const float df = float( std::max<std::uint32_t>( t == kNoToken ? 1u : definingFiles[t], 1u ) );
        return 1.f / ( 1.f + ( df - 1.f ) / kFusionRarityHalfDf );
    };

    std::uint32_t touched = 0;
    for( std::size_t i = 0; i < lensRank.size(); ++i )
    {
        if( nameScore[i] > 0.f )
        {
            const float n = ( nameScore[i] / nameTop ) * rarity( nameToken[i] );
            lensRank[i]   = lensRank[i] * ( 1.f + fusion.beta * n ) + fusion.gamma * proseTop * n;
            ++touched;
            continue;
        }
        // a member of a scope the task spells: the multiplicative half only, and only where the prose already scored it
        if( scopeToken[i] != kNoToken && lensRank[i] > 0.f )
        {
            lensRank[i] *= 1.f + fusion.beta * fusion.scope * rarity( scopeToken[i] );
            ++touched;
        }
    }
    return touched;
}

inline std::string nameProseFusionNote( std::uint32_t touched )
{
    return " [name fusion: " + std::to_string( touched ) + " symbols whose name or enclosing scope the task spells as code had that name evidence blended into the prose score]";
}

}   // namespace rw
