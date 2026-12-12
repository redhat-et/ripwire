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
// THREE VIEWS (the default-on part). The same long task is ranked three times by the SAME subtoken+body ranker: whole, with
// its English function words removed, and by its LEAD SEGMENT alone (the text before the first markdown structure marker
// within kFusionLeadChars bytes, else its first sentence, else that many bytes cut at a word). An issue states its subject
// first; the template, the environment dump and the narrative after it dilute that statement. The three rankings are fused
// by reciprocal rank, weight / ( k + rank ) summed over the views a symbol scores in, weights 1 : 1 : 2 and k = 60, and
// mapped back onto the prose score scale (the top fused symbol keeps the top prose score), so every later stage, the
// mention anchor first among them, reads the scale it always read. The form and constants are the ones measured on the
// sprint's train half with the frozen binary (sprint notes, Lane 11: row-level RRF of the three answers), not tuned here.
// RIPWIRE_FUSION_LEAD="<leadChars>,<rrfK>,<leadWeight>" overrides them; "0,0,0" turns the views off.
//
// NAME BLEND (default ON at 50,10,50 since sprint073 round 2). Measured with the built binary on the LocBench R2-TUNE half
// (n=243, env RIPWIRE_FUSION="50,10,50" vs 0,0,0): file@10 +3/-0, fn@10 +6/-2, module@10 +5/-3, file@1 +15/-6 issues.
// The value is the one this header proposed before any run, not a grid optimum (a tune80 grid of 4 points showed no better one).
//
// GATE. Only when the routed ranker is subtoken+body AND the task has at least kFusionMinContentWords non-stopword
// words AND at least one code-like token. A short ordinary query (every in-repo eval row, every routing-eval row) has
// fewer words than the gate, takes none of this code, and is byte-identical. Pure function of (ing, task): no clock,
// no RNG, sequential float arithmetic in symbol-id order.
//
// KNOB. RIPWIRE_FUSION="<betaPct>,<gammaPct>,<scopePct>" overrides the three constants (the house experiment pattern:
// filepool.h, siblift.h); "0,0,0" turns the name blend off. With RIPWIRE_FUSION_LEAD="0,0" as well, the ranking is the unfused one exactly.

#include "lexical.h"            // lexicalScoresNameExactRanked, splitRouteWords, routeLower, isRouteStopword
#include "model.h"              // scopeLastSegment — the innermost owner of a Symbol::scope
#include "infra/namesplit.h"    // hasIdentifierShape, isIdentChar, isIdentStart
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iterator>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

inline constexpr std::size_t kFusionMinContentWords = 40;    // below this the task is a query, not an issue: the router owns it
inline constexpr std::size_t kFusionMaxTokens       = 32;    // distinct code-like tokens read, in task order
inline constexpr std::size_t kFusionMinTokenBytes   = 3;     // `os`, `np`, `id` name nothing worth a blend
inline constexpr std::size_t kFusionDefaultBetaPct  = 50;    // fused prose multiplier at n == 1 is ( 1 + beta )
inline constexpr std::size_t kFusionDefaultGammaPct = 10;    // name-only floor, as a share of the top prose score
inline constexpr std::size_t kFusionDefaultScopePct = 50;    // a member of a named scope: this share of beta, no floor
inline constexpr float       kFusionRarityHalfDf    = 4.f;   // defining files past the first at which a name's evidence halves
inline constexpr std::size_t kFusionMaxPct          = 400;   // env values past this are OFF, never a clamp-and-guess
inline constexpr std::size_t kFusionLeadChars       = 200;   // the lead segment's cap when no structure marker or sentence ends it sooner
inline constexpr std::size_t kFusionLeadWeight      = 2;     // the lead view's reciprocal-rank weight; the other two views weigh 1
inline constexpr std::size_t kFusionLeadMinChars    = 20;    // a marker before this is the task's own opening, not the end of its lead
inline constexpr std::size_t kFusionRrfK            = 60;    // the reciprocal-rank constant

struct NameProseFusion
{
    std::string              codeTokens;    // the task's code-like tokens, space-joined, task order, deduplicated
    std::vector<std::string> lowerTokens;   // the same tokens lowercased, same order
    float                    beta  = 0.f;
    float                    gamma = 0.f;
    float                    scope = 0.f;   // a named-scope member's n, as a share of a name hit's
    std::string_view         lead;          // the task's lead segment (a view into the task); empty = no lead view
    std::string              noStopTask;    // the task without its English function words; empty = no such view
    std::size_t              rrfK       = 0;
    std::size_t              leadWeight = 0;
    bool                     nameOn() const noexcept { return !codeTokens.empty() && ( beta > 0.f || gamma > 0.f ); }
    bool                     viewsOn() const noexcept { return rrfK > 0 && ( !lead.empty() || !noStopTask.empty() ); }
    bool                     on() const noexcept { return nameOn() || viewsOn(); }
};

namespace rankfusion_detail
{

// "<betaPct>,<gammaPct>,<scopePct>" from RIPWIRE_FUSION; the defaults when unset; all zero = off for anything malformed or
// out of range (never a clamp-and-guess).
inline std::array<std::size_t, 3> fusionEnvValues( const char* name, std::size_t count, const std::array<std::size_t, 3>& defaults )
{
    const char* env = std::getenv( name );
    if( !env )
    {
        return defaults;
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
        else if( *p == ',' && which + 1 < count && digit )
        {
            ++which;
            digit = false;
        }
        else
        {
            return { 0, 0, 0 };
        }
    }
    if( which + 1 != count || !digit )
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

// is `word` (punctuation at either end ignored, case ignored) an English function word? Only an all-letter word can be one,
// so `is_valid`, `in()` and `--for` are never dropped.
inline bool isProseStopword( std::string_view word ) noexcept
{
    static constexpr std::string_view kStop[] = {
        "the", "a", "an", "is", "are", "was", "were", "be", "been", "being", "am", "to", "of", "in", "for", "on", "with", "at", "by", "from",
        "as", "into", "about", "and", "or", "but", "if", "then", "than", "so", "that", "this", "these", "those", "it", "its", "i", "we", "you",
        "they", "he", "she", "my", "our", "your", "their", "me", "us", "them", "do", "does", "did", "done", "have", "has", "had", "having",
        "will", "would", "can", "could", "should", "may", "might", "must", "shall", "not", "no", "there", "here", "when", "where", "which",
        "what", "who", "how", "why", "also", "just", "very", "some", "any", "all", "each", "only", "such", "both", "more", "most", "other",
        "same", "too", "please", "thanks", "hi", "hello" };
    const auto isLetter = []( char c ) noexcept { return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ); };
    while( !word.empty() && !isLetter( word.front() ) && !namesplit::isIdentChar( word.front() ) )
    {
        word.remove_prefix( 1 );
    }
    while( !word.empty() && !isLetter( word.back() ) && !namesplit::isIdentChar( word.back() ) )
    {
        word.remove_suffix( 1 );
    }
    if( word.empty() || !std::all_of( word.begin(), word.end(), isLetter ) )
    {
        return false;
    }
    return std::any_of( std::begin( kStop ), std::end( kStop ), [ & ]( std::string_view stop ) noexcept { return equalsLowerAscii( word, stop ); } );
}

// The lead segment of a long task: the text before its first markdown structure marker (a heading, a fence, bold, an HTML
// comment, a task-list box) within maxChars, else its first sentence, else the first maxChars bytes cut back to a whole
// word. Empty when the task is not meaningfully longer than its own lead.
inline std::string_view leadSegment( std::string_view task, std::size_t maxChars )
{
    static constexpr std::string_view kMarkers[] = { " ##", " ```", " **", " <!--", " - [" };
    std::size_t cut = std::min( maxChars, task.size() );
    bool              marked = false;
    for( const std::string_view marker : kMarkers )
    {
        const std::size_t at = task.find( marker, kFusionLeadMinChars );
        if( at != std::string_view::npos && at < cut )
        {
            cut    = at;
            marked = true;
        }
    }
    static constexpr std::string_view kSentenceEnds[] = { ". ", "? ", "! " };
    for( const std::string_view stop : kSentenceEnds )
    {
        const std::size_t at = marked ? std::string_view::npos : task.find( stop, kFusionLeadMinChars );
        if( at != std::string_view::npos && at + 1 < cut )
        {
            cut = at + 1;   // keep the stop itself, cut at the space after it
        }
    }
    while( cut > 0 && cut < task.size() && task[cut] != ' ' && task[cut - 1] != ' ' )
    {
        --cut;   // inside a word: back to its start
    }
    if( cut < kFusionLeadMinChars || cut * 2 > task.size() )
    {
        return {};
    }
    return task.substr( 0, cut );
}

// each positive score's 1-based rank by ( score desc, id asc ); 0 for a symbol the view did not score
inline std::vector<std::uint32_t> positiveRanks( const std::vector<float>& score )
{
    std::vector<std::uint32_t> order;
    for( std::size_t i = 0; i < score.size(); ++i )
    {
        if( score[i] > 0.f )
        {
            order.push_back( std::uint32_t( i ) );
        }
    }
    std::sort( order.begin(), order.end(), [ & ]( std::uint32_t a, std::uint32_t b ) noexcept
    {
        if( score[a] > score[b] ) { return true; }
        if( score[b] > score[a] ) { return false; }
        return a < b;
    } );
    std::vector<std::uint32_t> rank( score.size(), 0 );
    for( std::size_t r = 0; r < order.size(); ++r )
    {
        rank[ order[r] ] = std::uint32_t( r + 1 );
    }
    return rank;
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
    const auto [ betaPct, gammaPct, scopePct ] =
        rankfusion_detail::fusionEnvValues( "RIPWIRE_FUSION", 3, { kFusionDefaultBetaPct, kFusionDefaultGammaPct, kFusionDefaultScopePct } );
    const auto [ leadChars, rrfK, leadWeight ] =
        rankfusion_detail::fusionEnvValues( "RIPWIRE_FUSION_LEAD", 3, { kFusionLeadChars, kFusionRrfK, kFusionLeadWeight } );
    std::string noStop;
    bool        droppedStop = false;
    std::size_t              contentWords = 0;
    std::vector<std::string> seenLower;
    std::string              tokens;
    for( const std::string_view w : splitRouteWords( task ) )
    {
        if( isRouteStopword( routeLower( w ) ) )
        {
            droppedStop = true;   // the router's own stopwords are function words too: not counted, not in the view
            continue;
        }
        ++contentWords;
        if( rankfusion_detail::isProseStopword( w ) )
        {
            droppedStop = true;
        }
        else
        {
            noStop += noStop.empty() ? "" : " ";
            noStop += w;
        }
        if( w.find( "://" ) == std::string_view::npos )
        {
            rankfusion_detail::collectCodeLikeRuns( w, seenLower, tokens );
        }
    }
    if( contentWords < kFusionMinContentWords )
    {
        return fusion;
    }
    if( rrfK > 0 )
    {
        fusion.rrfK       = rrfK;
        fusion.leadWeight = leadWeight;
        fusion.lead       = ( leadChars > 0 && leadWeight > 0 ) ? rankfusion_detail::leadSegment( task, leadChars ) : std::string_view{};
        if( droppedStop && !noStop.empty() )
        {
            fusion.noStopTask = std::move( noStop );
        }
    }
    if( !tokens.empty() && ( betaPct > 0 || gammaPct > 0 ) )
    {
        fusion.codeTokens  = std::move( tokens );
        fusion.lowerTokens = std::move( seenLower );
        fusion.beta        = float( betaPct ) / 100.f;
        fusion.gamma       = float( gammaPct ) / 100.f;
        fusion.scope       = float( scopePct ) / 100.f;
    }
    return fusion;
}

// Reciprocal-rank fusion of the whole-task prose score (`lensRank`, weight 1) with the same ranker's score over the task minus
// its function words (`stopRank`, weight 1) and over its lead segment (`leadRank`, weight `leadWeight`), written back into
// `lensRank` on its own scale: the top fused symbol keeps the top prose score. An EMPTY view vector is a view the task does
// not have. Returns the symbols it re-scored; 0 means the vector is byte-identical to what it was.
inline std::uint32_t applyViewFusion( std::vector<float>& lensRank, const std::vector<float>& stopRank, const std::vector<float>& leadRank,
                                      std::size_t rrfK, std::size_t leadWeight )
{
    const bool hasStop = stopRank.size() == lensRank.size();
    const bool hasLead = leadRank.size() == lensRank.size() && leadWeight > 0;
    if( rrfK == 0 || lensRank.empty() || ( !hasStop && !hasLead ) )
    {
        return 0;
    }
    float proseTop = 0.f;
    for( const float v : lensRank )
    {
        proseTop = std::max( proseTop, v );
    }
    if( !( proseTop > 0.f ) )
    {
        return 0;   // the whole task scored nothing: there is no scale to map a fused ranking onto
    }
    const std::vector<std::uint32_t> wholeRanks = rankfusion_detail::positiveRanks( lensRank );
    const std::vector<std::uint32_t> stopRanks  = hasStop ? rankfusion_detail::positiveRanks( stopRank ) : std::vector<std::uint32_t>{};
    const std::vector<std::uint32_t> leadRanks  = hasLead ? rankfusion_detail::positiveRanks( leadRank ) : std::vector<std::uint32_t>{};
    const auto reciprocal = [ & ]( std::uint32_t rank ) noexcept { return rank == 0 ? 0.0 : 1.0 / double( rrfK + rank ); };
    std::vector<double> fused( lensRank.size(), 0.0 );
    double              fusedTop = 0.0;
    for( std::size_t i = 0; i < lensRank.size(); ++i )
    {
        fused[i] = reciprocal( wholeRanks[i] ) + ( hasStop ? reciprocal( stopRanks[i] ) : 0.0 )
                   + ( hasLead ? double( leadWeight ) * reciprocal( leadRanks[i] ) : 0.0 );
        fusedTop = std::max( fusedTop, fused[i] );
    }
    std::uint32_t touched = 0;
    for( std::size_t i = 0; i < lensRank.size(); ++i )
    {
        if( fused[i] > 0.0 )
        {
            lensRank[i] = float( double( proseTop ) * fused[i] / fusedTop );
            ++touched;
        }
    }
    return touched;
}

// Fold the name-exact score of the task's code-like tokens into `lensRank` (the prose score, size == ing.symbols.size()).
// Returns how many symbols the blend touched; 0 means the vector is byte-identical to what it was.
inline std::uint32_t applyNameProseFusion( const IngestResult& ing, const NameProseFusion& fusion, const std::vector<float>* symbolScoreMul,
                                           std::vector<float>& lensRank )
{
    if( !fusion.nameOn() || lensRank.size() != ing.symbols.size() || lensRank.empty() )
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

inline std::string nameProseFusionNote( std::uint32_t leadFused, std::uint32_t nameFused )
{
    return " [view fusion: " + std::to_string( leadFused ) + " symbols ranked by reciprocal-rank fusion of the whole task, the task minus its function words and its lead segment; "
           + std::to_string( nameFused ) + " whose name or enclosing scope the task spells as code had that name evidence blended in]";
}

}   // namespace rw
