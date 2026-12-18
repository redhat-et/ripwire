#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include <string_view>       // %.*s (precision, pointer) collapses to one view

// naminglens.h — identifier-naming quality lens v1: the naming-* built-in --lint rules.
//
// Deterministic, dictionary-free, ML-free. Every rule is a
// LENS over facts the index already holds (symbol name / kind / lang / scope / spans) plus the raw
// signature and body bytes — never a verdict. The false-positive discipline is the whole game:
// a rule fires ONLY when its needed fact is KNOWN (an unresolvable return type keeps
// naming-predicate / naming-setter silent; an un-indexed loop local can never be flagged).
//
// WITHDRAWN — naming-body-mismatch (name↔body zero-vocabulary-overlap). Measured on ripwire's own
// src/ at the commit that shipped it, the rule produced 159 of the lens's 217 naming findings — 73% of
// the whole signal from the rule labelled weakest-confidence — and the flagged set was dominated by the
// BEST names in the tree (didYouMean, transitiveCallers, symbolAdjacency, contractGraph): a good
// abstraction name states INTENT while its body states MECHANISM, so zero overlap is the signature of
// successful abstraction, not of a bad name. The axis is non-monotonic with quality — near-0 holds
// great abstractions AND genuine lies — so no threshold on it has a defensible direction and it cannot
// be a lint rule at any cut. Do not re-add it. The substrate it needed (splitIdentifier, toLowerAscii,
// tokensAgree) is kept below and now also feeds naming-uninformative, its successor.
//
// naming-uninformative is the §9.0a candidate-1 successor: corpus IDF, not name↔body overlap, and a
// ONE-SIDED direction — it fires ONLY on LOW informativeness, so unlike the withdrawn rule a high-idf
// name (didYouMean's "you", say — rare as a C++ identifier subtoken even though common English) is
// NEVER penalised. See the rule's own comment below for the exact formula and gate.
//
// The rules (each cites the empirical work it mechanizes; bracketed tags are the lineage):
//   naming-short         — 1–2 letter Function/Method/Var name (Var = module/global role; a
//                          function name is visible far beyond any 20-line scope) [Beniamini/Hofmeister]
//   naming-wordy         — more than 5 split tokens in one name [Butler; AlSuhaibani]; a marker prefix (the k of
//                          kMaxNodes; C-family g_/m_/s_) is not a word of the name (namingWordCount, measured 2026-11-17)
//   naming-series        — foo1/foo2/… digit-suffix siblings sharing a base in one scope [Butler]
//   naming-underscore    — internal consecutive underscores; C-family reserved __x / _X forms [Butler]
//   naming-case          — snake_case and camelCase mixed inside ONE name [Butler]
//   naming-predicate     — is/has/can/should/was name whose KNOWN return type is not bool-like [LAPD A2]
//   naming-setter        — set-prefixed name whose KNOWN return type is not void-like [LAPD A3]
//   naming-confusable    — co-visible pair: edit distance ≤2 (both ≥5 chars), same tokens reordered,
//                          or a bare/digit-suffixed twin [Namesake]
//   naming-uninformative — every split subtoken is corpus-ubiquitous (BM25 idf, src/lexindex.h) AND the
//                          body clears a size floor — fires ONLY at the low end [Sparck Jones 1972; §9.0a]
//
// Findings flow through the SAME lint tally/listing as every other built-in rule (AstMatch → runLint),
// under the same per-rule budget semantics: a rule that hits its budget — or a confusable scan too big
// to run in full — is reported saturated, so its count= is disclosed as a FLOOR (§P0.2).
//
// The splitter is a reimplementation of the conservative Spiral heuristic_split semantics (case
// transitions, digit boundaries, separators, ACRONYMWord handling) — from the paper's description,
// not the GPL source. It preserves case (lexical.h's subtokens() lowercases and drops 1-char tokens,
// which the casing rules here cannot afford).

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

#include "model.h"
#include "ingest.h"              // AstMatch — naming findings ride the shared lint finding shape
#include "lexindex.h"            // lexSubtokenHash — the SAME normalized-token hash the BM25 postings path uses
#include "infra/tablelookup.h"   // isOneOf
#include "infra/profileScope.h"  // PROFILE_SCOPE self-profiling — gated by PROFILE_ENABLED, ((void)0) in the normal build

namespace rw
{
namespace naminglens
{

// char classes — ASCII only; a name holding any non-ASCII byte is skipped entirely (conservative).
inline bool ncUpper( char c ) noexcept { return c >= 'A' && c <= 'Z'; }
inline bool ncLower( char c ) noexcept { return c >= 'a' && c <= 'z'; }
inline bool ncDigit( char c ) noexcept { return c >= '0' && c <= '9'; }
inline bool ncAlpha( char c ) noexcept { return ncUpper( c ) || ncLower( c ); }
inline bool ncAlnum( char c ) noexcept { return ncAlpha( c ) || ncDigit( c ); }
inline bool ncIdent( char c ) noexcept { return ncAlnum( c ) || c == '_'; }

inline bool ncAllAscii( std::string_view name ) noexcept
{
    for( const char ch : name )
    {
        if( static_cast<unsigned char>( ch ) >= 0x80 )
        {
            return false;
        }
    }
    return true;
}

// conservative case-preserving split: separators, digit↔alpha boundaries, lower→Upper transitions,
// and the ACRONYMWord rule (the LAST upper of an ≥2-upper run starts the next word: "HTTPServer" →
// [HTTP, Server]). Keeps 1-char tokens and original case — both load-bearing for the rules here.
inline void splitIdentifier( std::string_view identifier, std::vector<std::string>& out )
{
    out.clear();
    std::string cur;
    const auto flush = [ & ] { if( !cur.empty() ) { out.push_back( cur ); } cur.clear(); };
    for( const char c : identifier )
    {
        if( !ncAlnum( c ) )
        {
            flush();    // separator (underscore or any other non-alnum)
            continue;
        }
        if( !cur.empty() )
        {
            const char prev = cur.back();
            if( ncDigit( prev ) != ncDigit( c ) )
            {
                flush();    // digit↔alpha boundary
            }
            else if( ncLower( prev ) && ncUpper( c ) )
            {
                flush();    // camelCase boundary
            }
            else if( ncUpper( prev ) && ncLower( c ) && cur.size() >= 2 && ncUpper( cur[ cur.size() - 2 ] ) )
            {
                const char lastUpper = cur.back();      // ACRONYMWord: the run's last upper opens the next word
                cur.pop_back();
                flush();
                cur.push_back( lastUpper );
            }
        }
        cur.push_back( c );
    }
    flush();
}

inline std::string toLowerAscii( std::string_view token )
{
    std::string lowered;
    lowered.reserve( token.size() );
    for( const char c : token )
    {
        lowered.push_back( ncUpper( c ) ? char( c - 'A' + 'a' ) : c );
    }
    return lowered;
}

// Levenshtein distance capped at `cap` — returns cap+1 as soon as the distance provably exceeds it.
inline std::size_t editDistanceCapped( std::string_view a, std::string_view b, std::size_t cap )
{
    const std::size_t lenA = a.size(), lenB = b.size();
    const std::size_t over = cap + 1;
    if( lenA > lenB )
    {
        return editDistanceCapped( b, a, cap );
    }
    if( lenB - lenA > cap )
    {
        return over;
    }
    std::vector<std::size_t> row( lenA + 1 );
    for( std::size_t i = 0; i <= lenA; ++i )
    {
        row[i] = i;
    }
    for( std::size_t j = 1; j <= lenB; ++j )
    {
        std::size_t diag    = row[0];
        std::size_t rowBest = over;
        row[0]              = j;
        for( std::size_t i = 1; i <= lenA; ++i )
        {
            const std::size_t sub  = diag + ( a[ i - 1 ] == b[ j - 1 ] ? 0 : 1 );
            const std::size_t next = std::min( { sub, row[i] + 1, row[ i - 1 ] + 1 } );
            diag                   = row[i];
            row[i]                 = next;
            rowBest                = std::min( rowBest, next );
        }
        if( rowBest > cap )
        {
            return over;    // the whole row exceeds the cap — no path back under it
        }
    }
    return std::min( row[lenA], over );
}

// name minus a trailing digit run. hasDigits ⇔ a non-empty digit suffix was stripped AND an
// alphabetic base remains ("foo2" → base "foo"; "2" / "v2x" untouched).
inline std::string_view digitSuffixBase( std::string_view name, bool& hasDigits )
{
    std::size_t end = name.size();
    while( end > 0 && ncDigit( name[ end - 1 ] ) )
    {
        --end;
    }
    hasDigits = end < name.size() && end > 0;
    return name.substr( 0, end );
}

// register/integer WIDTH suffixes (u8/u32/u64, hsum32/hsum64, utf8/utf16…) are semantic variants, not
// an arbitrary enumeration — the number-series rule must not paint them foo1/foo2 (found by running the
// lens on ripwire's own src, not by inspection).
inline bool ncWidthSuffix( std::string_view name ) noexcept
{
    bool                   hasDigits = false;
    const std::string_view base      = digitSuffixBase( name, hasDigits );
    if( !hasDigits )
    {
        return false;
    }
    return isOneOf( name.substr( base.size() ), { "8", "16", "32", "64", "128", "256", "512" } );
}

// A Python protocol dunder (`__init__`, `__exit__`, `__eq__`): its name is fixed by the language, not chosen, so two of
// them that read alike (`__init__` ~ `__exit__`) are never a confusable pair the author could rename (#1064). Python only
// (LangFacts protocolDunderNames): elsewhere `__cache__` / `__cached__` are names the author chose, and the pair stays a finding.
inline bool ncProtocolDunder( const Symbol& s ) noexcept
{
    const std::string_view name = s.name;
    return langFacts( s.lang ).protocolDunderNames && name.size() > 4 && name.starts_with( "__" ) && name.ends_with( "__" ) && name[ 2 ] != '_';
}

// ---- return-type recovery from the SIGNATURE bytes (the index stores a symbol's signature span but
// no parsed return type). Per language family; anything not confidently parseable stays UNKNOWN, and an
// unknown fact keeps naming-predicate / naming-setter silent. ----
struct ReturnTypeFact
{
    bool known    = false;
    bool boolLike = false;
    bool voidLike = false;
};

inline bool ncBoolTypeName( std::string_view token ) noexcept
{
    return isOneOf( token, { "bool", "_Bool", "Bool", "BOOL", "boolean", "Boolean", "jboolean" } );
}

// a bare identifier token, or empty view if the text is anything more structured (generics,
// attributes, tuples, quoted annotations…) — structured means NOT confidently known here.
inline std::string_view bareIdentifierOnly( std::string_view text ) noexcept
{
    while( !text.empty() && ( text.front() == ' ' || text.front() == '\t' || text.front() == '\n' || text.front() == '\r' ) )
    {
        text.remove_prefix( 1 );
    }
    while( !text.empty() && ( text.back() == ' ' || text.back() == '\t' || text.back() == '\n' || text.back() == '\r' ) )
    {
        text.remove_suffix( 1 );
    }
    if( text.empty() || !( ncAlpha( text.front() ) || text.front() == '_' ) )
    {
        return {};
    }
    for( const char c : text )
    {
        if( !ncIdent( c ) )
        {
            return {};
        }
    }
    return text;
}

// tokens that mean "the token before the name is NOT a usable return type" in C-family signatures.
inline bool ncCFamilyNonType( std::string_view token ) noexcept
{
    return isOneOf( token, { "auto", "decltype", "const", "constexpr", "consteval", "constinit", "static", "inline", "virtual",
                             "extern", "friend", "explicit", "typename", "mutable", "register", "volatile", "thread_local",
                             "signed", "unsigned", "long", "short", "operator", "template", "typedef", "using", "struct",
                             "class", "enum", "union", "public", "private", "protected", "final", "abstract", "synchronized",
                             "native", "strictfp", "default", "new", "delete", "return", "override" } );
}

inline ReturnTypeFact returnTypeFromSignature( const Symbol& s, std::string_view sig )
{
    ReturnTypeFact fact;
    const Lang lang = s.lang;

    // arrow annotation family: Python `-> int:` / Rust `-> i32` / Swift `-> Bool`. No arrow = unknown
    // (an unannotated Python def genuinely tells us nothing — never guess).
    if( lang == Lang::Python || lang == Lang::Rust || lang == Lang::Swift )
    {
        const std::size_t arrowPos = sig.rfind( "->" );
        if( arrowPos == std::string_view::npos )
        {
            return fact;
        }
        std::string_view annotation = sig.substr( arrowPos + 2 );
        while( !annotation.empty() && ( annotation.back() == ':' || annotation.back() == '{' || annotation.back() == ' ' || annotation.back() == '\t'
                                        || annotation.back() == '\n' || annotation.back() == '\r' ) )
        {
            annotation.remove_suffix( 1 );
        }
        const std::string_view token = bareIdentifierOnly( annotation );
        if( token.empty() )
        {
            return fact;    // Optional[bool], tuples, quoted annotations … — structured ⇒ unknown
        }
        fact.known    = true;
        fact.boolLike = token == "bool" || token == "Bool";
        fact.voidLike = token == "None" || token == "Void";
        return fact;
    }

    // TypeScript `): type` (JavaScript stays silent — it has no annotations to know).
    if( lang == Lang::TypeScript )
    {
        const std::size_t parenPos = sig.rfind( ')' );
        if( parenPos == std::string_view::npos )
        {
            return fact;
        }
        std::string_view after = sig.substr( parenPos + 1 );
        while( !after.empty() && ( after.front() == ' ' || after.front() == '\t' ) )
        {
            after.remove_prefix( 1 );
        }
        if( after.empty() || after.front() != ':' )
        {
            return fact;
        }
        after.remove_prefix( 1 );
        while( !after.empty() && ( after.back() == '{' || after.back() == ' ' || after.back() == '\t' || after.back() == '\n' || after.back() == '\r' ) )
        {
            after.remove_suffix( 1 );
        }
        const std::string_view token = bareIdentifierOnly( after );
        if( token.empty() )
        {
            return fact;
        }
        fact.known    = true;
        fact.boolLike = token == "boolean";
        fact.voidLike = token == "void";
        return fact;
    }

    // C-family / Java / C#: the type token immediately precedes the name. Find `name (`-shaped
    // occurrence, scan back one token (skipping * & and whitespace, keeping :: qualifications).
    if( lang == Lang::Cpp || lang == Lang::C || lang == Lang::ObjC || lang == Lang::Java || lang == Lang::CSharp )
    {
        std::size_t namePos = std::string_view::npos;
        for( std::size_t from = 0; from < sig.size(); )
        {
            const std::size_t candidate = sig.find( s.name, from );
            if( candidate == std::string_view::npos )
            {
                break;
            }
            from = candidate + 1;
            if( candidate > 0 && ncIdent( sig[ candidate - 1 ] ) )
            {
                continue;   // substring of a longer identifier
            }
            std::size_t after = candidate + s.name.size();
            while( after < sig.size() && ( sig[after] == ' ' || sig[after] == '\t' || sig[after] == '\n' || sig[after] == '\r' ) )
            {
                ++after;
            }
            if( after < sig.size() && sig[after] == '(' )
            {
                namePos = candidate;
                break;
            }
        }
        if( namePos == std::string_view::npos || namePos == 0 )
        {
            return fact;
        }
        std::size_t cursor = namePos;
        while( cursor > 0 && ( sig[ cursor - 1 ] == ' ' || sig[ cursor - 1 ] == '\t' || sig[ cursor - 1 ] == '\n' || sig[ cursor - 1 ] == '\r'
                               || sig[ cursor - 1 ] == '*' || sig[ cursor - 1 ] == '&' ) )
        {
            --cursor;
        }
        std::size_t tokenEnd = cursor;
        while( cursor > 0 && ( ncIdent( sig[ cursor - 1 ] ) || sig[ cursor - 1 ] == ':' ) )
        {
            --cursor;
        }
        std::string_view token = sig.substr( cursor, tokenEnd - cursor );
        while( !token.empty() && token.front() == ':' )
        {
            token.remove_prefix( 1 );   // `::Type` — keep the qualified spelling but not a dangling lead
        }
        if( token.empty() || !( ncAlpha( token.front() ) || token.front() == '_' ) )
        {
            return fact;    // `>` of a template, `)` of a macro, nothing at all … — unknown
        }
        // the UNQUALIFIED tail decides bool/void-ness for a qualified spelling like std::string.
        std::string_view tail = token;
        const std::size_t lastColon = token.rfind( ':' );
        if( lastColon != std::string_view::npos )
        {
            tail = token.substr( lastColon + 1 );
        }
        if( tail.empty() || ncCFamilyNonType( token ) || token == s.name )
        {
            return fact;    // qualifier keyword or a constructor — not a return type we know
        }
        fact.known    = true;
        fact.boolLike = ncBoolTypeName( tail );
        fact.voidLike = tail == "void";
        return fact;
    }

    return fact;    // Go/Ruby/Bash/… — no extraction implemented ⇒ unknown ⇒ silent (never guess)
}

// prefix + boundary: `is`+`Valid` / `is`+`_valid` / `set`+`Limit` — but never `island` or `setup`.
inline bool prefixedWithBoundary( std::string_view name, std::string_view prefix ) noexcept
{
    if( name.size() <= prefix.size() || name.substr( 0, prefix.size() ) != prefix )
    {
        return false;
    }
    const char boundary = name[ prefix.size() ];
    return boundary == '_' || ncUpper( boundary ) || ncDigit( boundary );
}

inline bool predicatePrefixed( std::string_view name ) noexcept
{
    return prefixedWithBoundary( name, "is" ) || prefixedWithBoundary( name, "has" ) || prefixedWithBoundary( name, "can" )
           || prefixedWithBoundary( name, "should" ) || prefixedWithBoundary( name, "was" );
}

// ---- the lens itself ----
struct NamingLensResult
{
    std::vector<AstMatch>    hits;
    std::vector<std::string> saturatedRules;    // rule names whose count= is a FLOOR (budget spent, or a scan too big to run in full)
};

inline constexpr std::size_t kConfusableGroupMax = 512;   // beyond this many co-visible names the O(n²) pair scan
inline constexpr std::size_t kConfusableWindow   = 24;    //   degrades to a sorted-neighbor window — disclosed as a floor

// naming-uninformative thresholds (§9.0a candidate 1). Both are principled, not fitted:
//   kNameInfoLowIdfThreshold = ln(2) is the EXACT idf value at n = S/2 (ignoring the +0.5 smoothing) —
//     "this subtoken sits in the majority of the corpus's eligible names", not merely "is frequent".
//     idf is monotonically DEcreasing in document frequency, so "< threshold" means "common enough".
//   kNameInfoMinBodyLines gates a name-only signal behind a body big enough for the name's information
//     content to matter at all — a 3-line `fill` needs no name richer than its body (kept < this bar
//     well below naming-body-mismatch's era and below the unrelated large-function bar of 80).
inline const double        kNameInfoLowIdfThreshold = std::log( 2.0 );
inline constexpr std::uint32_t kNameInfoMinBodyLines = 20;

namespace detail
{

// shared per-rule budget bookkeeping: an AstMatch sink that never exceeds maxHitsPerRule per tag and
// remembers which rules it had to stop counting for (§P0.2 floor semantics, same as astQuery's budget).
struct RuleSink
{
    struct Tally
    {
        const char* tag;
        std::size_t count     = 0;
        bool        saturated = false;
    };
    std::vector<AstMatch> hits;
    std::size_t           maxHitsPerRule = 0;
    // APPENDED ONLY: renamemine.h's §9.5 calibration (kRuleCount=8) indexes tallies[0..7] by POSITION —
    // naming-uninformative rides at index 8 and is intentionally invisible to that harness (its scoring
    // needs a whole-corpus subtoken population, which a two-symbol old/new rename pair cannot supply);
    // it clears its own hand-controlled-corpus gate instead (test/nameinfocheck.sh). Never reorder 0..7.
    Tally                 tallies[9]     = { { "naming-short" }, { "naming-wordy" }, { "naming-series" }, { "naming-underscore" }, { "naming-case" },
                                             { "naming-predicate" }, { "naming-setter" }, { "naming-confusable" }, { "naming-uninformative" } };

    Tally& tallyFor( std::string_view tag )
    {
        for( Tally& tally : tallies )
        {
            if( tag == tally.tag )
            {
                return tally;
            }
        }
        return tallies[0];  // unreachable by construction (every caller passes a table name)
    }

    void add( const char* tag, const Symbol& s, std::uint32_t anchorLine, std::string text )
    {
        Tally& tally = tallyFor( tag );
        if( tally.count >= maxHitsPerRule )
        {
            tally.saturated = true;
            return;
        }
        ++tally.count;
        hits.push_back( { s.fileId, s.sigStartByte, s.endByte, anchorLine, tag, std::move( text ) } );
    }
};

// A language whose symbol names this pack reads: a code language (isCodeLang) whose method keys are identifiers. A Smali method
// is indexed as `Lcom/example/A;->run()V` (LangFacts classArrowSignatureKeys): the class and the JVM descriptor are part of
// the key, so word counts, short-name and return-type rules would judge the spelling, not the method (CodeRabbit #1014). The
// same predicate is the lexical family's coverage precondition (src/ensemble.h countCoverage), so a Smali-only corpus reports
// the family as not measured rather than quiet.
inline bool namingLang( Lang l )
{
    return isCodeLang( l ) && !langFacts( l ).classArrowSignatureKeys;
}

// eligibility: the kinds the spec names (functions/methods/vars — params and locals are not indexed,
// which is exactly what keeps the idiom allow-list roles silent), data/doc languages excluded,
// prototypes excluded (the definition owns the name), operators/destructors/non-ASCII skipped.
//
// The language test is namingLang above, built on isCodeLang (model.h): a data or doc language carries no identifier this pack has an opinion about, so its silence is out of
// scope rather than a clean bill of health, and src/ensemble.h's coverage precondition asks the same function, so the pack and the report that says
// it ran cannot disagree. It replaced namingEvaluableLang (slice 6d, #490), an `!=` chain over Json, Toml, Yaml, Proto, Markdown and Unknown. The two
// agree on every enumerator and differ only past the enum: for a corrupt Lang byte the chain said true (evaluate the symbol), isCodeLang says
// false (not a language), so such a symbol is now skipped.
inline bool eligibleSymbol( const Symbol& s )
{
    if( s.kind != SymKind::Function && s.kind != SymKind::Method && s.kind != SymKind::Var )
    {
        return false;
    }
    if( !namingLang( s.lang ) )
    {
        return false;
    }
    if( s.name.empty() || !ncAllAscii( s.name ) )
    {
        return false;
    }
    if( s.name[0] == '~' || s.name.rfind( "operator", 0 ) == 0 )
    {
        return false;
    }
    if( ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && s.endByte <= s.sigEndByte )
    {
        return false;   // prototype / abstract — the definition carries the findings
    }
    return true;
}

inline bool isPythonDunder( std::string_view name ) noexcept
{
    return name.size() > 4 && name.substr( 0, 2 ) == "__" && name.substr( name.size() - 2 ) == "__";
}

// local-variable-indexing plan, Phase 2 (docs/LOCALS_INDEXING.md): the four NAME-SHAPE facts
// checkNameShape computes, as booleans (naming-wordy as its word count) — pure function of (name, lang, toks), no Symbol/RuleSink
// dependency, so it is equally usable for an indexed Symbol OR an un-indexed local variable name. This is
// the checkNameShapeCore extraction the plan specifies; `reservedForm` disambiguates naming-underscore's
// TWO message variants (both existing Symbol callers and the new local-scoped caller need it).
struct NameShapeFacts
{
    std::size_t wordCount = 0;     // naming-wordy's count: split tokens minus a marker prefix (namingWordCount)
    bool shortName      = false;   // naming-short candidate (1-2 letter alphabetic core)
    bool underscoreIssue = false;   // naming-underscore candidate (either sub-case below)
    bool reservedForm    = false;   // TRUE ⇒ underscoreIssue is the C-family reserved-identifier form,
                                    // FALSE ⇒ it is the internal-consecutive-underscores form (message text differs)
    bool caseIssue       = false;   // naming-case candidate (snake_case + camelCase mixed)

    bool wordy() const noexcept { return wordCount > 5; }   // naming-wordy candidate (>5 words)
};

// naming-wordy counts the WORDS of a name, and a scope or kind MARKER prefix is not one: the `k` of a
// constant (`k` + an uppercase letter: kPathFromReachMaxNodes is five words, not six) and, in the C family only,
// the `g_` / `m_` / `s_` of a global, member or static. Measured 2026-11-17 (test/namingcalibrationcheck.sh
// LIVE arm): EVERY naming-wordy fire on a developer's CHOSEN spelling (7 at main 5139f7840, 8 with #565) was a
// k constant that gained a unit or role word under the house cap convention (kCMakeCallLines -> kCMakeMaxCallLines):
// five words plus the k.
// The scope markers are C-family only on evidence: across 88 cloned Python repos g_/m_/s_ open real words
// (g_loss = generator loss, s_start, m_name), while C/C++ use them as markers (m_tempPool, g_object_new).
// Deliberately NOT stripped: an acronym run the splitter breaks (CMake -> C|Make). Telling CMake from
// IThing or XAxis needs a dictionary, and the calibration pairs never needed it.
inline std::size_t namingWordCount( std::string_view name, bool cFamily, const std::vector<std::string>& toks ) noexcept
{
    const bool constantMarker = name.size() >= 2 && name[0] == 'k' && ncUpper( name[1] );
    const bool scopeMarker    = cFamily && name.size() >= 3 && ( name[0] == 'g' || name[0] == 'm' || name[0] == 's' )
                                && name[1] == '_' && ncAlpha( name[2] );
    const bool markerPrefix   = ( constantMarker || scopeMarker ) && !toks.empty();
    return toks.size() - ( markerPrefix ? 1 : 0 );
}

// N1 + N2 + N4: facts derivable from the name alone (plus lang for the C-family reserved-form gate).
// role (Var vs Function/Method vs local) is NOT a parameter here — it only ever changes MESSAGE TEXT,
// never which facts fire, so it stays out of the core and lives in each caller's own sink.add wording.
inline NameShapeFacts checkNameShapeCore( std::string_view name, Lang lang, const std::vector<std::string>& toks ) noexcept
{
    NameShapeFacts facts;
    // the C family (C/C++/ObjC) owns the reserved-identifier forms and the g_/m_/s_ scope markers.
    const bool cFamily = lang == Lang::Cpp || lang == Lang::C || lang == Lang::ObjC;

    // naming-short — strip decorating underscores; a 1–2 letter alphabetic core.
    {
        std::string_view core = name;
        while( !core.empty() && core.front() == '_' )
        {
            core.remove_prefix( 1 );
        }
        while( !core.empty() && core.back() == '_' )
        {
            core.remove_suffix( 1 );
        }
        bool allAlpha = !core.empty();
        for( const char c : core )
        {
            allAlpha = allAlpha && ncAlpha( c );
        }
        facts.shortName = allAlpha && core.size() <= 2;
    }

    // naming-wordy — more than 5 words (split tokens, a marker prefix not counted: namingWordCount; facts.wordy()).
    facts.wordCount = namingWordCount( name, cFamily, toks );

    // naming-underscore — internal consecutive underscores anywhere; C-family reserved forms
    // (leading __ or _Capital). Python dunders and single leading/trailing underscores are idiomatic.
    {
        bool internalDouble = false;
        bool sawAlnumBefore = false;
        for( std::size_t i = 0; i + 1 < name.size(); ++i )
        {
            sawAlnumBefore = sawAlnumBefore || ncAlnum( name[i] );
            if( name[i] == '_' && name[ i + 1 ] == '_' && sawAlnumBefore )
            {
                bool alnumAfter = false;
                for( std::size_t j = i + 2; j < name.size(); ++j )
                {
                    alnumAfter = alnumAfter || ncAlnum( name[j] );
                }
                internalDouble = internalDouble || alnumAfter;
            }
        }
        // the reserved-identifier forms are a C-family rule only (C/C++/ObjC reserve leading _Capital and __).
        const bool reserved = cFamily && name.size() >= 2 && name[0] == '_' && ( name[1] == '_' || ncUpper( name[1] ) );
        facts.underscoreIssue = ( internalDouble && !isPythonDunder( name ) ) || reserved;
        facts.reservedForm    = reserved;
    }

    // naming-case — one name mixing a snake separator AND an in-word camel transition.
    {
        bool sawSeparator  = false;
        bool sawTransition = false;
        for( std::size_t i = 0; i + 1 < name.size(); ++i )
        {
            if( name[i] == '_' && i > 0 && ncAlnum( name[ i - 1 ] ) && ncAlnum( name[ i + 1 ] ) )
            {
                sawSeparator = true;
            }
            if( ncLower( name[i] ) && ncUpper( name[ i + 1 ] ) )
            {
                sawTransition = true;
            }
        }
        facts.caseIssue = sawSeparator && sawTransition;
    }

    return facts;
}

// existing Symbol-based caller — UNCHANGED behavior/output (byte-identical), now a thin wrapper over
// checkNameShapeCore that supplies the Symbol-specific message wording and Var-vs-fn/method role text.
inline void checkNameShape( const Symbol& s, const std::vector<std::string>& toks, RuleSink& sink )
{
PROFILE_SCOPE_DESCRIBE( "naminglens/sym: checkNameShape" );
    const NameShapeFacts facts = checkNameShapeCore( s.name, s.lang, toks );

    if( facts.shortName )
    {
        sink.add( "naming-short", s, s.line,
                  s.kind == SymKind::Var ? s.name + " (1-2 letter name for a module/global variable)"
                                         : s.name + " (1-2 letter function name; visible far beyond a 20-line scope)" );
    }
    if( facts.wordy() )
    {
        sink.add( "naming-wordy", s, s.line, s.name + " (" + std::to_string( facts.wordCount ) + " words in one name)" );
    }
    if( facts.underscoreIssue )
    {
        sink.add( "naming-underscore", s, s.line,
                  facts.reservedForm ? s.name + " (reserved identifier form: leading underscore + capital or double underscore)"
                                     : s.name + " (consecutive underscores inside a name)" );
    }
    if( facts.caseIssue )
    {
        sink.add( "naming-case", s, s.line, s.name + " (snake_case and camelCase mixed in one name)" );
    }
}

// local-variable-indexing plan, Phase 2 (docs/LOCALS_INDEXING.md): checkNameShapeCore applied to an
// UN-INDEXED local variable name. Deliberately breaks this file's own stated invariant ("an un-indexed
// loop local can never be flagged") — see the WITHDRAWN note atop this file for the precedent this design
// exists to avoid repeating (a plausible-but-unaudited rule that shipped and was wrong on real code).
// naming-short gets an EXTRA per-local gate (declDepth>=2, i.e. nested — not the function's own outermost
// block): gating only at the function level reproduces the withdrawn naming-body-mismatch rule's failure
// shape (plausible, wrong axis) — a top-level loop-adjacent local like a single accumulator is exactly the
// idiomatic-short-name case docs/LOCALS_INDEXING.md §4 (8) says this gate does not fully solve; declDepth>=2
// narrows to the class most likely to be a REAL problem (a short name reused several control-structure
// levels deep, far from its declaration) without pretending to solve the axis entirely.
// The idiomatic-loop-counter axis, MEASURED (2026-08-06, probe fixture + naminglocalscheck.sh arm 4b):
// the depth gate is NOT what protects `for( int i = 0; … )` — cc_isCountableLocalDecl's
// compound-statement-parent rule structurally excludes every for-init declaration at ANY depth, so the
// modern spelling of the conventional counter can never fire, whitelist-free. The RESIDUAL class that
// still fires is the C-style block-declared counter (`int j;` on its own line, then `for( j = 0; … )`) at
// declDepth>=2 — a real false-positive shape this gate does not close. Deliberately NOT patched with an
// i/j/k name whitelist or a used-as-loop-counter heuristic: either would be exactly the
// plausible-but-unaudited guard the WITHDRAWN note warns about; the plan's default-enable blocker (a
// real-corpus manual audit) is where that class gets quantified before any further narrowing ships.
// Findings ride the SAME tags as the Symbol-scoped rule (docs/LOCALS_INDEXING.md §4 (3): reuse over a new
// `-local`-suffixed tag family, which would extend renamemine.h's position-pinned tallies[9]) — the
// enclosing FUNCTION symbol supplies the finding's byte span (a local has none of its own), the LOCAL's
// own declaration line is the anchor, and the message text names the enclosing function so a reader is
// never left wondering which "x" is meant.
inline void checkLocalNameShape( const Symbol& enclosingFn, const LocalNameFact& local, std::vector<std::string>& toks, RuleSink& sink )
{
    splitIdentifier( local.name, toks );
    const NameShapeFacts facts = checkNameShapeCore( local.name, enclosingFn.lang, toks );

    if( facts.shortName && local.declDepth >= 2 )
    {
        sink.add( "naming-short", enclosingFn, local.line,
                  local.name + " (1-2 letter local variable name, nested " + std::to_string( local.declDepth )
                      + " blocks deep in " + enclosingFn.name + ")" );
    }
    if( facts.wordy() )
    {
        sink.add( "naming-wordy", enclosingFn, local.line,
                  local.name + " (" + std::to_string( facts.wordCount ) + " words in one local variable name, in " + enclosingFn.name + ")" );
    }
    if( facts.underscoreIssue )
    {
        sink.add( "naming-underscore", enclosingFn, local.line,
                  facts.reservedForm ? local.name + " (reserved identifier form on a local variable, in " + enclosingFn.name + ")"
                                     : local.name + " (consecutive underscores in a local variable name, in " + enclosingFn.name + ")" );
    }
    if( facts.caseIssue )
    {
        sink.add( "naming-case", enclosingFn, local.line,
                  local.name + " (snake_case and camelCase mixed in a local variable name, in " + enclosingFn.name + ")" );
    }
}

// local-variable-indexing plan, Phase 2 gate thresholds. The size/complexity trio mirrors the SHIPPED
// large-function (loc>80) / deep-nesting (nest>4) lint rules' own thresholds exactly (main.cpp) plus
// quality.h's kCcxBar=15 (SonarSource's own cognitive-complexity bar, already used by --quality-delta) —
// "reused unchanged", per the plan, computed here from Symbol's own already-indexed s.loc/s.maxNest/s.ccx
// rather than re-deriving via main.cpp's newline-count/brace-depth proxy scan (duplicated logic for a
// value the codebase already computes precisely via cc_walk). Local constants, not an #include of
// quality.h (a heavyweight, unrelated-dependency header) just for one shared number — a drift here would
// only ever change WHICH already-rare gated functions Phase 2 additionally scans, never anything
// safety-critical, and the whole feature ships opt-in/disabled-by-default regardless (see --naming-locals).
inline constexpr std::uint32_t kNamingLocalsSizeLocBar  = 80;   // matches main.cpp's large-function bar
inline constexpr std::uint8_t  kNamingLocalsSizeNestBar = 4;    // matches main.cpp's deep-nesting bar
inline constexpr std::uint32_t kNamingLocalsSizeCcxBar  = 15;   // matches quality.h's kCcxBar (SonarSource)
// locals>=8 (docs/LOCALS_INDEXING.md §4 (1)) — MEASURED, not invented: on ripwire's own src/ at the commit this
// landed, 377 functions clear the trio above; among THOSE, locals= has median=9, p25=6, p75=18 (histogram
// in this session's own report). 8 sits just below the median of the population it gates within — high
// enough to skip the smallest-locals gated functions (where a handful of names would dominate the noise),
// covering roughly the upper half of the already-gated set. Re-measure before ever changing this: run
// `ripwire src --metrics --no-cache --top-k=10000` and bucket locals= among rows clearing the trio above.
inline constexpr std::uint32_t kNamingLocalsGateFloor = 8;

// local-variable-indexing plan, Phase 2: does this FUNCTION/METHOD Symbol clear the gate that makes it
// worth an extra, un-indexed local-variable-name re-parse? Split out so the gate a caller CHECKS and the
// gate this file's own tests ASSERT can never quietly diverge from each other or from --help's prose.
inline bool namingLocalsGate( const Symbol& s ) noexcept
{
    const bool sizeOrComplexity = s.loc > kNamingLocalsSizeLocBar || s.maxNest > kNamingLocalsSizeNestBar || s.ccx >= kNamingLocalsSizeCcxBar;
    return sizeOrComplexity && s.locals >= kNamingLocalsGateFloor;
}

// N5 + N6: role-vs-known-return-type checks. `sig` = the raw signature bytes; an empty view or an
// unparseable type keeps both rules silent.
inline void checkRoleReturnTypes( const Symbol& s, std::string_view sig, RuleSink& sink )
{
PROFILE_SCOPE_DESCRIBE( "naminglens/sym: checkRoleReturnTypes" );
    if( ( s.kind != SymKind::Function && s.kind != SymKind::Method ) || sig.empty() )
    {
        return;
    }
    const bool isPredicate = predicatePrefixed( s.name );
    const bool isSetter    = prefixedWithBoundary( s.name, "set" );
    if( !isPredicate && !isSetter )
    {
        return;
    }
    const ReturnTypeFact fact = returnTypeFromSignature( s, sig );
    if( !fact.known )
    {
        return;     // the needed fact is unknown — stay silent, never guess
    }
    if( isPredicate && !fact.boolLike )
    {
        sink.add( "naming-predicate", s, s.line, s.name + " (predicate-named but the declared return type is not bool-like)" );
    }
    if( isSetter && !fact.voidLike )
    {
        sink.add( "naming-setter", s, s.line, s.name + " (set-prefixed but declares a non-void return type)" );
    }
}

// two lowercased tokens "agree" when equal, or when one is a ≥4-char prefix of the other — the
// deterministic, dictionary-free stand-in for plural/inflection morphology ("candidates" agrees with
// candidate, "building" with build).
//
// KEPT ON PURPOSE, with no caller today: this is the token-agreement half of the substrate the withdrawn
// naming-body-mismatch rule was built on (splitIdentifier, its other half, is still live under
// checkScopeGroups). What was measured wrong was the RULE's direction, not this predicate — and comparing
// two spellings of one concept is exactly what the corpus-CONSISTENCY work (synonym / abbreviation
// unification) needs, so it is the part of that rule worth keeping. See the WITHDRAWN note at the top.
inline bool tokensAgree( std::string_view a, std::string_view b ) noexcept
{
    if( a == b )
    {
        return true;
    }
    if( a.size() < 4 || b.size() < 4 )
    {
        return false;
    }
    return a.size() < b.size() ? b.substr( 0, a.size() ) == a : a.substr( 0, b.size() ) == b;
}

// ── naming-uninformative substrate: corpus IDF over the IDENTIFIER-NAME vocabulary ─────────────────────
//
// The "corpus" here is deliberately narrower than lexical.h's BM25 doc/body corpus: one "document" is
// one ELIGIBLE symbol's NAME (splitIdentifier, lowercased) — never its doc-comment or body — because the
// question is "how common is this subtoken AS A NAMING CHOICE in this codebase", not "how common is this
// word in prose/code text". reuses lexSubtokenHash (lexindex.h) so a name subtoken and a query subtoken
// normalize identically, and the exact BM25 idf expression from lexical.h (S = document count, n = the
// term's document frequency): idf = log( (S − n + 0.5) / (n + 0.5) + 1 ). Tokens under 2 bytes are
// dropped, mirroring subtokens()/forEachLexSubtoken's own floor (a bare "x" carries no lexical signal
// either way and naming-short already owns 1–2 letter FULL names).
struct NameCorpusStats
{
    HashMap<std::uint64_t, std::uint32_t> subtokenDf;   // subtoken hash -> # distinct eligible NAMES containing it
    std::size_t                            docCount = 0; // S — eligible names indexed
};

// ONE pass over every eligible symbol's name, building the whole-corpus subtoken document-frequency
// table this lens needs. A subtoken repeated within one name (rare, but "dataData" is legal) counts
// ONCE for that name — df is a document count, not a token count — via the per-name `seen` scratch.
inline NameCorpusStats buildNameCorpusStats( const IngestResult& ing )
{
PROFILE_SCOPE_DESCRIBE( "naminglens: buildNameCorpusStats (subtoken df)" );
    NameCorpusStats            stats;
    std::vector<std::string>   toks;
    std::vector<std::uint64_t> seen;
    for( const Symbol& s : ing.symbols )
    {
        if( !eligibleSymbol( s ) )
        {
            continue;
        }
        splitIdentifier( s.name, toks );
        seen.clear();
        for( const std::string& tok : toks )
        {
            if( tok.size() < 2 )
            {
                continue;
            }
            const std::string   lowered = toLowerAscii( tok );
            const std::uint64_t hash    = lexSubtokenHash( lowered.data(), lowered.size() );
            if( std::find( seen.begin(), seen.end(), hash ) != seen.end() )
            {
                continue;   // already counted for THIS name
            }
            seen.push_back( hash );
            ++stats.subtokenDf[hash];
        }
        ++stats.docCount;
    }
    return stats;
}

// the shared BM25 idf expression (lexical.h), over the name corpus above. An unseen hash (n=0) is the
// most-informative case, not an error — every eligible name was scanned into subtokenDf, so a genuine
// zero means the token literally never occurs elsewhere, which is correctly maximally informative.
inline double subtokenIdf( const NameCorpusStats& stats, std::uint64_t hash )
{
    const auto           it = stats.subtokenDf.find( hash );
    const std::uint32_t  n  = it == stats.subtokenDf.end() ? 0 : it->second;
    const double          S = double( stats.docCount );
    return std::log( ( S - double( n ) + 0.5 ) / ( double( n ) + 0.5 ) + 1.0 );
}

// N9: naming-uninformative. MAX (never mean/min) over the name's ≥2-byte subtokens: a name is only
// uninformative when it is built ENTIRELY of corpus-common parts — one genuinely rare word is enough to
// earn the name its silence (`processQuixotrope` is fine even though "process" alone would not be).
// Function/Method only (a body-size condition needs a body); Var carries no such shape. Silent when the
// name has no ≥2-byte token at all (naming-short's 1–2 letter core already owns that case).
inline void checkNameInformativeness( const Symbol& s, const std::vector<std::string>& toks, const NameCorpusStats& corpus,
                                      std::uint32_t bodyLines, RuleSink& sink )
{
    if( ( s.kind != SymKind::Function && s.kind != SymKind::Method ) || bodyLines < kNameInfoMinBodyLines )
    {
        return;
    }
    bool   any    = false;
    double maxIdf = 0.0;
    for( const std::string& tok : toks )
    {
        if( tok.size() < 2 )
        {
            continue;
        }
        const std::string   lowered = toLowerAscii( tok );
        const std::uint64_t hash    = lexSubtokenHash( lowered.data(), lowered.size() );
        const double         idf     = subtokenIdf( corpus, hash );
        maxIdf = any ? std::max( maxIdf, idf ) : idf;
        any    = true;
    }
    if( !any || maxIdf >= kNameInfoLowIdfThreshold )
    {
        return;
    }
    char idfBuf[32];
    rw::formatTo( idfBuf, sizeof( idfBuf ), "{:.2f}", maxIdf );
    sink.add( "naming-uninformative", s, s.line,
              s.name + " (" + std::to_string( bodyLines ) + "-line body; every name subtoken is corpus-ubiquitous, max idf=" + idfBuf + ")" );
}

// caller-side wrapper: derives bodyLines from the SAME [sigEndByte, endByte) span large-function counts
// (main.cpp) and calls checkNameInformativeness above — pulled out of namingLensChecks' own loop body so
// the byte-scan and the size guard do not add nesting/complexity to that already-large function.
inline void checkNameInformativenessInBytes( const Symbol& s, const std::vector<std::string>& toks, const NameCorpusStats& corpus,
                                             std::string_view bytes, RuleSink& sink )
{
PROFILE_SCOPE_DESCRIBE( "naminglens/sym: checkNameInformativenessInBytes" );
    const std::uint32_t bodyA = std::min( s.sigEndByte, std::uint32_t( bytes.size() ) );
    const std::uint32_t bodyB = std::min( s.endByte,    std::uint32_t( bytes.size() ) );
    if( bodyB <= bodyA )
    {
        return;
    }
    std::uint32_t bodyLines = 0;
    for( std::uint32_t i = bodyA; i < bodyB; ++i )
    {
        if( bytes[i] == '\n' )
        {
            ++bodyLines;
        }
    }
    checkNameInformativeness( s, toks, corpus, bodyLines, sink );
}

// N3 + N7: the pair rules over names co-visible in one (file, scope) group.
inline void checkScopeGroups( const IngestResult& ing, RuleSink& sink )
{
PROFILE_SCOPE_DESCRIBE( "naminglens: checkScopeGroups (series + confusable)" );
    // eligible symbols, ordered by (fileId, scope, name, sigStartByte) — fileId order IS the sorted
    // crawl-path order, so the walk (and therefore the output) is deterministic.
    std::vector<const Symbol*> pool;
    pool.reserve( ing.symbols.size() );
    for( const Symbol& s : ing.symbols )
    {
        if( eligibleSymbol( s ) )
        {
            pool.push_back( &s );
        }
    }
    std::sort( pool.begin(), pool.end(), []( const Symbol* a, const Symbol* b )
               {
        if( a->fileId != b->fileId ) { return a->fileId < b->fileId;
}
        if( a->scope != b->scope ) { return a->scope < b->scope;
}
        if( a->name != b->name ) { return a->name < b->name;
}
        return a->sigStartByte < b->sigStartByte; } );

    std::vector<std::vector<std::string>> uniqToks;     // lowercased sorted tokens per unique name, computed once per group
    for( std::size_t groupBegin = 0; groupBegin < pool.size(); )
    {
        std::size_t groupEnd = groupBegin;
        while( groupEnd < pool.size() && pool[groupEnd]->fileId == pool[groupBegin]->fileId && pool[groupEnd]->scope == pool[groupBegin]->scope )
        {
            ++groupEnd;
        }

        // unique names in the group (overloads collapse to their first declaration).
        std::vector<const Symbol*> uniq;
        for( std::size_t poolIndex = groupBegin; poolIndex < groupEnd; ++poolIndex )
        {
            if( uniq.empty() || uniq.back()->name != pool[poolIndex]->name )
            {
                uniq.push_back( pool[poolIndex] );
            }
        }

        // naming-series: ≥2 distinct digit-suffixed names sharing (kind, base). Sorted-by-name means
        // every same-base sibling is adjacent (they share the base as a literal prefix).
        for( std::size_t nameIndex = 0; nameIndex < uniq.size(); )
        {
            bool                   headHasDigits = false;
            const std::string_view headBase      = digitSuffixBase( uniq[nameIndex]->name, headHasDigits );
            if( !headHasDigits )
            {
                ++nameIndex;
                continue;
            }
            std::size_t runEnd = nameIndex + 1;
            while( runEnd < uniq.size() )
            {
                bool                   nextHasDigits = false;
                const std::string_view nextBase      = digitSuffixBase( uniq[runEnd]->name, nextHasDigits );
                if( !nextHasDigits || nextBase != headBase || uniq[runEnd]->kind != uniq[nameIndex]->kind )
                {
                    break;
                }
                ++runEnd;
            }
            bool allWidthSuffixes = true;   // width families (hsum32/hsum64) and 1-char bases (u8/u32) are semantic, not a series
            for( std::size_t memberIndex = nameIndex; memberIndex < runEnd; ++memberIndex )
            {
                allWidthSuffixes = allWidthSuffixes && ncWidthSuffix( uniq[memberIndex]->name );
            }
            if( runEnd - nameIndex >= 2 && headBase.size() >= 2 && !allWidthSuffixes )
            {
                for( std::size_t memberIndex = nameIndex; memberIndex < runEnd; ++memberIndex )
                {
                    const Symbol& member = *uniq[memberIndex];
                    sink.add( "naming-series", member, member.line,
                              member.name + " (number-series name; " + std::to_string( runEnd - nameIndex ) + " siblings share the base '"
                                  + std::string( headBase ) + "')" );
                }
            }
            nameIndex = runEnd;
        }

        // naming-confusable: pairwise over unique names. A group too big for the O(n²) scan degrades
        // to a sorted-neighbor window and the rule is reported saturated (its count= becomes a floor).
        const bool windowed = uniq.size() > kConfusableGroupMax;
        if( windowed )
        {
            sink.tallyFor( "naming-confusable" ).saturated = true;
        }
        uniqToks.assign( uniq.size(), {} );
        std::vector<std::string> splitScratch;
        for( std::size_t nameIndex = 0; nameIndex < uniq.size(); ++nameIndex )
        {
            splitIdentifier( uniq[nameIndex]->name, splitScratch );
            for( const std::string& tok : splitScratch )
            {
                uniqToks[nameIndex].push_back( toLowerAscii( tok ) );
            }
            std::sort( uniqToks[nameIndex].begin(), uniqToks[nameIndex].end() );
        }
        for( std::size_t firstIndex = 0; firstIndex < uniq.size(); ++firstIndex )
        {
            const std::size_t secondEnd = windowed ? std::min( uniq.size(), firstIndex + 1 + kConfusableWindow ) : uniq.size();
            for( std::size_t secondIndex = firstIndex + 1; secondIndex < secondEnd; ++secondIndex )
            {
                const Symbol& first  = *uniq[firstIndex];
                const Symbol& second = *uniq[secondIndex];
                bool                   firstHasDigits = false, secondHasDigits = false;
                const std::string_view firstBase  = digitSuffixBase( first.name, firstHasDigits );
                const std::string_view secondBase = digitSuffixBase( second.name, secondHasDigits );
                if( ( firstHasDigits && secondHasDigits && firstBase == secondBase ) || ( ncProtocolDunder( first ) && ncProtocolDunder( second ) ) )
                {
                    continue;   // a number series (naming-series owns that family), or two Python protocol dunders
                }
                const char* reason = nullptr;
                if( ( firstHasDigits != secondHasDigits )
                    && ( ( firstHasDigits && firstBase == second.name ) || ( secondHasDigits && secondBase == first.name ) )
                    && ( firstHasDigits ? firstBase : secondBase ).size() >= 2 )
                {
                    reason = "differ only by a digit suffix";
                }
                else if( first.name.size() >= 5 && second.name.size() >= 5 && editDistanceCapped( first.name, second.name, 2 ) <= 2 )
                {
                    reason = "edit distance <=2";
                }
                else if( uniqToks[firstIndex].size() >= 2 && uniqToks[firstIndex] == uniqToks[secondIndex] )
                {
                    reason = "same words in a different order";
                }
                if( reason == nullptr )
                {
                    continue;
                }
                const Symbol& earlier = first.sigStartByte <= second.sigStartByte ? first : second;
                const Symbol& later   = first.sigStartByte <= second.sigStartByte ? second : first;
                sink.add( "naming-confusable", later, later.line, earlier.name + " ~ " + later.name + " (" + reason + ")" );
            }
        }

        groupBegin = groupEnd;
    }
}

}   // namespace detail

// The lens entry point runLint merges: every finding is an AstMatch with a naming-* tag, flowing
// through the same sort/dedupe/tally/paging as the other built-ins. maxHitsPerRule is the caller's
// per-rule lint budget (kLintMaxPerRule) — same floor semantics as the query-based rules. `namingLocals`
// (default false ⇒ byte-identical to before Phase 2 existed) is --naming-locals, the local-variable-
// indexing plan Phase 2 opt-in (docs/LOCALS_INDEXING.md) — see cli.h's own comment for why it defaults
// off.
// preRead (optional): bytes the caller ALREADY holds for a file, indexed by fileId — astQueryGrouped's
// keptBytesOut (src/ingest.h), when the caller ran that walk first. `--lint` does, so the naming lens no
// longer re-opens 900-odd files the one shared corpus walk had just read and closed. Partial by
// construction: an empty (or absent) slot falls through to the read below, which is what every file did
// before this existed, so passing nothing costs nothing but a re-read.
inline NamingLensResult namingLensChecks( const IngestResult& ing, std::size_t maxHitsPerRule, bool namingLocals = false,
                                          const std::vector<std::string>* preRead = nullptr );

// The shape runLint actually calls, matching the house pattern of the other symbol-level checks
// (`for( AstMatch& h : lintSymbolLevelChecks( ing ) )`): findings are APPENDED to `out`, and the
// return value is the rule names whose count= must be disclosed as a floor.
inline std::vector<std::string> appendNamingFindings( const IngestResult& ing, std::size_t maxHitsPerRule, std::vector<AstMatch>& out, bool namingLocals = false,
                                                      const std::vector<std::string>* preRead = nullptr )
{
    NamingLensResult res = namingLensChecks( ing, maxHitsPerRule, namingLocals, preRead );
    out.insert( out.end(), std::make_move_iterator( res.hits.begin() ), std::make_move_iterator( res.hits.end() ) );
    return std::move( res.saturatedRules );
}

inline NamingLensResult namingLensChecks( const IngestResult& ing, std::size_t maxHitsPerRule, bool namingLocals, const std::vector<std::string>* preRead )
{
PROFILE_SCOPE_DESCRIBE( "naminglens: namingLensChecks TOTAL" );
    detail::RuleSink sink;
    sink.maxHitsPerRule = maxHitsPerRule;

    // ONE whole-corpus pass, up front: naming-uninformative needs the NAME subtoken document-frequency
    // table before it can score any individual symbol (§9.0a candidate 1 — see the struct's own comment).
    const detail::NameCorpusStats nameCorpus = detail::buildNameCorpusStats( ing );

    // memoized whole-file reads (same shape as lintSymbolLevelChecks) — an unreadable file yields an
    // empty view, and every rule needing bytes goes silent for it (degrade, not failure).
    // `preRead` short-circuits the read entirely for a file the caller's corpus walk already held; an
    // empty slot there is indistinguishable from a genuinely empty file and both fall through to the
    // read below, which returns the same empty string — so the FAST path and the SLOW path agree by
    // construction and the memo cannot serve different bytes depending on who called.
    std::vector<std::string> fileBytes( ing.files.size() );
    std::vector<char>        fileRead( ing.files.size(), 0 );
    const auto getBytes = [ & ]( std::uint32_t fileId ) -> const std::string&
    {
        if( preRead != nullptr && fileId < preRead->size() && !( *preRead )[fileId].empty() )
        {   // the size guard is not paranoia: a caller may hand over a vector filled for a DIFFERENT
            // corpus (or none at all), and a short one must degrade to the read, never index past its end
            return ( *preRead )[fileId];
        }
        if( !fileRead[fileId] )
        {
PROFILE_SCOPE_DESCRIBE( "naminglens: getBytes whole-file read" );
            std::FILE* fp = std::fopen( diskPath( ing, fileId ).c_str(), "rb" );
            if( fp )
            {
                std::fseek( fp, 0, SEEK_END );
                const long fileSize = std::ftell( fp );
                std::fseek( fp, 0, SEEK_SET );
                if( fileSize > 0 )
                {
                    fileBytes[fileId].resize( std::size_t( fileSize ) );
                    const std::size_t readCount = std::fread( fileBytes[fileId].data(), 1, std::size_t( fileSize ), fp );
                    fileBytes[fileId].resize( readCount );
                }
                std::fclose( fp );
            }
            fileRead[fileId] = 1;
        }
        return fileBytes[fileId];
    };

    std::vector<std::string> toks;
    std::vector<std::string> localToks;   // separate scratch — checkLocalNameShape re-splits per local name
    for( const Symbol& s : ing.symbols )    // symbols are already in deterministic (file, line, name) order
    {
        if( !detail::eligibleSymbol( s ) )
        {
            continue;
        }
        splitIdentifier( s.name, toks );
        detail::checkNameShape( s, toks, sink );
        if( s.kind == SymKind::Function || s.kind == SymKind::Method )
        {
            const std::string& bytes = getBytes( s.fileId );
            const std::uint32_t sigA = std::min( s.sigStartByte, std::uint32_t( bytes.size() ) );
            const std::uint32_t sigB = std::min( s.sigEndByte,   std::uint32_t( bytes.size() ) );
            detail::checkRoleReturnTypes( s, std::string_view( bytes ).substr( sigA, sigB - sigA ), sink );
            detail::checkNameInformativenessInBytes( s, toks, nameCorpus, bytes, sink );

            // local-variable-indexing plan, Phase 2 (--naming-locals, opt-in, default off — see cli.h).
            // ONLY for a function that already clears detail::namingLocalsGate (size/complexity trio AND
            // locals>=kNamingLocalsGateFloor) — a RARE pass, never a whole-corpus local-name sweep.
            if( namingLocals && detail::namingLocalsGate( s ) )
            {
                const std::uint32_t defA = std::min( s.sigStartByte, std::uint32_t( bytes.size() ) );
                const std::uint32_t defB = std::min( s.endByte,      std::uint32_t( bytes.size() ) );
                if( defB > defA )
                {
                    std::uint32_t defStartLine = 1;
                    for( std::uint32_t i = 0; i < defA; ++i )
                    {
                        if( bytes[i] == '\n' )
                        {
                            ++defStartLine;
                        }
                    }
                    const std::vector<LocalNameFact> locals = collectGatedLocalNames(
                        std::string_view( bytes ).substr( defA, defB - defA ), defStartLine, s.lang );
                    for( const LocalNameFact& local : locals )
                    {
                        detail::checkLocalNameShape( s, local, localToks, sink );
                    }
                }
            }
        }
    }
    detail::checkScopeGroups( ing, sink );

    NamingLensResult res;
    res.hits = std::move( sink.hits );
    for( const detail::RuleSink::Tally& tally : sink.tallies )
    {
        if( tally.saturated )
        {
            res.saturatedRules.push_back( tally.tag );
        }
    }
    // runLint re-sorts the combined set; sorting here as well keeps this unit independently deterministic.
PROFILE_SCOPE_DESCRIBE( "naminglens: final sort" );
    std::sort( res.hits.begin(), res.hits.end(), [ & ]( const AstMatch& x, const AstMatch& y )
               {
        if( ing.files[x.fileId] != ing.files[y.fileId] ) { return ing.files[x.fileId] < ing.files[y.fileId];
}
        if( x.startByte != y.startByte ) { return x.startByte < y.startByte;
}
        return x.tag < y.tag; } );
    return res;
}

}   // namespace naminglens
}   // namespace rw
