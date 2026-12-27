#pragma once

// clones.h — token-normalized duplicate detection (--clones), function/method level. The CCFinder/PMD-CPD
// idea: normalize each body to a token stream (identifiers → $I, literals →
// $N/$S, keywords + operators + punctuation kept), then group functions with identical normalized streams.
// Catches Type-1 (exact) and Type-2 (renamed-variable) clones. Agent value: "this already exists — reuse
// it, don't reimplement" (and "if you fix this, fix its twins"). Type-3 (gapped) clones are a later upgrade.

#include "infra/profileScope.h"   // PROFILE_SCOPE_DESCRIBE — compiled out unless -DRIPWIRE_PROFILE=ON
#include "model.h"
#include "infra/sortutil.h"   // sortUnique
#include "infra/Diagnostics.h"  // DISCLOSE — graceful-degrade on the Type-3 pair-cap guard (never throw)
#include "infra/hashutil.h"     // sanitizer-clean modulo-2^64 FNV multiplication
#include "infra/depwatch.h"     // digest64 — a path's bytes in the clone pass's input digest
#include "verbfs_seam.h"        // VERB-FS: the groups of an unchanged input are served from the record (src/verbfs.h)
#include "infra/namesplit.h"    // isIdentChar / isIdentStart — the ONE ASCII identifier-byte pair (scanCodeTokens)
#include "infra/strkern.h"      // strkern::find — the block-comment close (scanCodeTokens)
#include "infra/emit.h"         // rw::faultSwitchOnOnce — RIPWIRE_FAULT_TYPE3_PAIR_CAP_ZERO (Type3PairSearch)
#include "infra/parallelfor.h"  // rw::parallelFor — the candidate walk's range slots (Type3PairSearch)
#include "poolworkers.h"        // rw::choosePoolWorkers / poolBudget — the candidate walk's worker count (Type3PairSearch::walkWorkers)

#include <algorithm>
#include <array>
#include <atomic>       // gType3PassRuns / gType3PassPairs — the QD-ENVOY-TIME cost-bound counters
#include <bit>          // std::popcount — CloneLcsBits counts the zero bits of its DP vector
#include <cctype>
#include <cstdint>
#include <cstdlib>      // std::getenv — RIPWIRE_LCS_VERIFY
#include <exception>    // std::exception_ptr — a walk range's throw, held for its slot
#include <span>         // cloneLcsLen — a clamped token run is a view, not a copy
#include <limits>       // std::numeric_limits — the mask-width static_assert: an index shifted into a mask must fit it
#include <new>          // std::bad_alloc — what the range-throw fault switch throws
#include <cstdio>
#include <string>
#include <utility>      // std::forward — the C-family scanCodeTokens spelling hands its sink to the CodeScanOptions one
#include <vector>

namespace rw
{

// union of control-flow / declaration keywords across our 7 languages — kept verbatim (not normalised to
// $I) so two bodies with different control flow don't collide. Completeness isn't critical: a missed
// keyword just becomes $I (slightly more permissive matching).
inline bool cloneIsKeyword( std::string_view w ) noexcept
{
    // O(1) membership (A4-P3): a function-local static hash set, built once on first use (guaranteed-safe
    // C++ static init), replaces the old ~150-wide linear std::find that ran per identifier token, millions
    // of times per pass. Determinism is trivially preserved: this is a pure membership test, order-free.
    static const HashMap<std::string_view, std::uint8_t> kw = []
    {
        HashMap<std::string_view, std::uint8_t> m;
        for( std::string_view k : {
                 "if","else","for","while","do","switch","case","default","break","continue","return","goto",
                 "struct","class","enum","union","namespace","template","typename","typedef","using","public","private","protected","virtual","override","final",
                 "const","constexpr","consteval","static","inline","extern","volatile","mutable","auto","void","int","float","double","char","bool","long","short","unsigned","signed",
                 "new","delete","this","nullptr","true","false","sizeof","operator","friend","explicit","try","catch","throw",
                 "def","elif","except","finally","lambda","pass","raise","with","yield","import","from","as","global","nonlocal","in","is","not","and","or","None","True","False","self",
                 "func","var","let","mutating","protocol","extension","guard","defer","where","repeat","fallthrough","init","deinit","fn","impl","trait","mod","pub","use","match","loop","move","ref","dyn","async","await",
                 "package","interface","map","chan","go","select","type","range","function","typeof","instanceof","export" } )
        {
            m.emplace( k, std::uint8_t( 1 ) );
        }
        return m;
    }();
    return kw.find( w ) != kw.end();
}

// Bounded char-literal probe: at src[i]=='\'', return the FULL token length (incl. both quotes, ≥3) iff a
// plausible close exists within a short lookahead — 'x', '\n', '\\', '\0', '\xNN', '\123'; else 0, meaning the
// caller must treat ' as ordinary punctuation. This is the A4-F2 fix: an unpaired ' (Rust lifetime `'a`, an
// apostrophe that survived into a token stream) no longer scans to the next quote and swallows the whole body.
inline std::size_t cloneCharLiteralLen( const std::string& src, std::size_t i, std::size_t n ) noexcept
{
    // caller guarantees src[i] == '\''
    std::size_t j = i + 1;
    if( j >= n )
    {
        return 0;
    }
    if( src[j] == '\\' )
    {
        j += 2;                                          // backslash + at least one escaped byte ('\n', '\\', '\'')
        const std::size_t cap = i + 8;                   // bound the scan so '\xFFFF'-shaped input stays a constant
        while( j < n && j < cap && src[j] != '\'' )
        {
            ++j; // consume multi-byte escapes ('\xNN', '\123')
        }
    }
    else
    {
        j += 1; // exactly one content byte ('x')
    }
    return ( j < n && src[j] == '\'' ) ? ( j - i + 1 ) : 0;
}

// Multi-byte operator spellings, for the scanner's maximal-munch mode (see munchMultiByteOperators below).
// Only --readability asks for it today: `!=` scored as TWO operators is measuring punctuation, not operators.
// Maximal munch over the WHOLE table (longest match wins), so declaration order here is not load-bearing and
// a later addition cannot silently shadow an existing row.
// The `?\?` spellings are ESCAPED on purpose: `??=` is the trigraph for `#`. C++17 removed trigraph
// translation so the literal is correct either way, but clang warns (-Wtrigraphs) and a -Werror toolchain
// would turn that warning into a broken build on another platform. The backslash costs nothing and says why.
inline constexpr std::string_view kMultiByteOperators[] = {
    "<<=", ">>=", "...", "**=", "<=>", "===", "!==", "?\?=",
    "==", "!=", "<=", ">=", "&&", "||", "++", "--", "+=", "-=", "*=", "/=", "%=",
    "&=", "|=", "^=", "<<", ">>", "->", "=>", "::", "**", "?\?", "?.", "|>", ":=", "<-", ".."
};

// Longest operator spelling starting at src[i], or 0 when none matches (caller falls back to one byte).
inline std::size_t multiByteOperatorLen( const std::string& src, std::size_t i, std::size_t n ) noexcept
{
    std::size_t best = 0;
    for( const std::string_view op : kMultiByteOperators )
    {
        if( op.size() > best && i + op.size() <= n && src.compare( i, op.size(), op ) == 0 )
        {
            best = op.size();
        }
    }
    return best;
}

// Languages whose `#` opens a line comment. Two call sites in this file spelled the disjunction inline; a
// third consumer (readability.h) made it three, so it is named once here.
//
// A constexpr BITMASK, not a `==` chain and not a linear scan of a 3-row table. Both of those spellings were
// tried first and both landed on top of an existing helper — the `==` chain on graph.h's methodsCompatible,
// the scan on lintrules.h's isValidSeverity and two more — because "is this one of N constants" is the most
// re-derived shape in the tree, and --quality-delta names each new copy of it. The mask is one shift and one
// AND with no branch, so it is also the cheapest form for something called once per indexed symbol.
inline constexpr std::uint32_t langBit( Lang lang ) noexcept { return std::uint32_t( 1 ) << std::uint32_t( lang ); }
// SHIFT WIDTH vs ENUM COUNT. A shift by a value at or past the mask's width is undefined behaviour, and the language
// masks are shifted by a Lang at RUNTIME (usesHashLineComments below, lintcatalog.h's corpusLangMask), where no
// constant evaluation refuses it. So the count every such mask is built over is pinned to the mask type's width: a
// 33rd language is a build error here, beside the shift, not UB in a lens. (A Lang byte past the enum from a corrupt
// cache is the cache reader's to refuse; this is the bound for every value the enum can name.)
static_assert( kLangCount <= std::numeric_limits<decltype( langBit( Lang::Cpp ) )>::digits,
               "Lang outgrew the 32-bit language masks (langBit, kHashLineCommentLangMask, LintCatalogRow::langMask) — widen them" );
// Toml and Yaml belong here and Json/Markdown deliberately do not: `#` opens a real line comment in TOML
// and YAML alike, whereas
// JSON has no comment syntax at all and markdown's `#` is a heading. The distinction is load-bearing rather
// than cosmetic — the loop below runs over EVERY symbol in a file with no SymKind filter, so a TOML/YAML
// t="sec"
// body reaches normalizeSpan/scanCodeTokens exactly like a function body, and a `#`-blind scan would tokenize
// a table's comments as content and let two unrelated tables clone-match on their prose.
// PHP joins them: `#` is one of PHP's THREE comment openers (`//`, `#`, `/* */`), and a `#`-blind scan
// would tokenize `# TODO` lines as body content. Lua deliberately does NOT: its line comment is `--`,
// and `#t` is the LENGTH operator on a real expression — masking it in would delete live code from the
// normalized span and manufacture clone matches. (Lua's `--` opener is not modelled here at all; that is
// a disclosed floor of the clone lens for Lua, in the safe direction — comments count as content, so two
// bodies must agree on their COMMENTS too before they clone-match, which can only ever miss a clone.)
// Kotlin is not in this mask: its line comment is `//`, handled unconditionally by the scanner below.
inline constexpr std::uint32_t kHashLineCommentLangMask = langBit( Lang::Python ) | langBit( Lang::Bash ) | langBit( Lang::Ruby ) | langBit( Lang::Toml ) | langBit( Lang::Yaml )
                                                       | langBit( Lang::Php ) | langBit( Lang::Elixir ) | langBit( Lang::GDScript ) | langBit( Lang::Smali );
static_assert( kLangCount <= std::numeric_limits<decltype( kHashLineCommentLangMask )>::digits,
               "Lang outgrew a 32-bit mask — widen kHashLineCommentLangMask" );

// Is `lang`'s bit set in a langBit mask? One shift and one AND, the form every mask predicate below shares (so the
// second predicate did not land as a 29-token clone of the first, which --quality-delta named when it did).
inline constexpr bool langInMask( std::uint32_t mask, Lang lang ) noexcept { return ( ( mask >> std::uint32_t( lang ) ) & std::uint32_t( 1 ) ) != 0; }

inline bool usesHashLineComments( Lang lang ) noexcept { return langInMask( kHashLineCommentLangMask, lang ); }

// Languages whose `'` opens a STRING literal (CodeScanOptions::singleQuoteStrings), not a char literal: the three the
// builtin-method name gate has a table for (graph.h BuiltinMethodGate::tableFor), which is the one consumer that asks.
// Only Python is exercised today (the gate's same-file rule is Python-only; test/commenttokencheck.sh A-I); the JS-family
// and Ruby rows are the lexical fact, kept so a later extension of that rule cannot scan `'…'` as code by omission. Not
// in this mask, deliberately: C/C++/Java/Rust (char literals), and every language the clone/readability lenses scan,
// whose normalized streams must keep their bytes.
inline constexpr std::uint32_t kSingleQuoteStringLangMask = langBit( Lang::Python ) | langBit( Lang::Ruby ) | langBit( Lang::JavaScript ) | langBit( Lang::TypeScript );
static_assert( kLangCount <= std::numeric_limits<decltype( kSingleQuoteStringLangMask )>::digits,
               "Lang outgrew a 32-bit mask — widen kSingleQuoteStringLangMask" );

inline bool usesSingleQuoteStrings( Lang lang ) noexcept { return langInMask( kSingleQuoteStringLangMask, lang ); }

// What the scanner decided a token IS. The consumer decides what to DO with that — normalize it away
// (--clones) or keep it verbatim (--readability) — which is the whole reason the two are separable.
enum class CodeTokenKind : std::uint8_t { Identifier, Keyword, Number, String, Punctuation };

// The layout bytes at span[i], which the scanner skips: 1 for an ASCII space byte (the "C" locale's isspace, the only locale ripwire
// runs in, without a libc call per byte), 2 or 3 for a `\\` ending its line (LF or CRLF), which is a line continuation in Python,
// shell, Ruby and the C preprocessor's splice, so wrapping a line with it leaves a stream unchanged (clonerobustcheck py/reformat);
// 0 when span[i] starts a token. A `\\` inside a literal never gets here: the literal's own branch consumes it.
inline std::size_t codeLayoutLen( std::string_view span, std::size_t i ) noexcept
{
    const unsigned char c = static_cast<unsigned char>( span[i] );
    if( c == ' ' || ( c >= '\t' && c <= '\r' ) )
    {
        return 1;
    }
    if( c != '\\' )
    {
        return 0;
    }
    if( span.substr( i + 1, 1 ) == "\n" )
    {
        return 2;
    }
    return span.substr( i + 1, 2 ) == "\r\n" ? 3 : 0;
}

// ══ THE ONE CODE SCANNER ══════════════════════════════════════════════════════════════════════════════
// Bytes [a,b) → every token, as a VERBATIM slice of `src` plus its kind; whitespace and `//`, `/* */` (and,
// with stripHashComments, `#`-to-EOL) comments dropped. Every token-stream consumer in the tree is a
// projection of this one loop:
//   --clones       erases identity  — identifiers→$I, numbers→$N, strings/chars→$S (normalizeSpan below)
//   --readability  keeps identity   — the slices ARE the Halstead operand/operator vocabulary
// It was two copies before readability.h would have made it three, and --quality-delta named the third as a
// 778-token clone of both the moment it landed. A template sink rather than a returned vector: --clones runs
// this over every function body in the corpus, so the shared form must not add an allocation per body.
//
// stripHashComments (A4-F2): without it an apostrophe in a `# don't …` comment opens a bogus char literal.
// Strings and chars are consumed by the branches ABOVE `#`, so a `#` inside a literal is never a comment.
//
// munchMultiByteOperators: OFF (the --clones shape) emits punctuation one byte at a time, so `!=` is two
// tokens. ON (the --readability shape) takes the longest match from kMultiByteOperators, because a Halstead
// operator count that scores `!=` as two operators is measuring punctuation, not operators. It is a
// PARAMETER and not a unification precisely because flipping it for --clones would change that verb's
// normalized streams — i.e. its output bytes — and the new lens must be purely additive (G5).
//
// singleQuoteStrings (CodeScanOptions): OFF (every C-family consumer) keeps the `'` branch below — a char literal with a
// plausible close, else punctuation. ON, a `'` opens a STRING that runs to the next unescaped `'`, exactly as `"` does,
// because in Python, Ruby and the JS family `'…'` IS a string: with it off, `'Pool warm'` scans as `'` `Pool` `warm` `'`
// and the words inside a log message count as code. An f-string's `{…}` is string content here (the graph.h consumer reads
// the fields itself, StringTokenPosition::isFormatString).
//
// tripleQuoteStrings (CodeScanOptions): OFF (the default) reads `"""` as `""` then `"` — a quote INSIDE the triple would then
// close the string early and flip code and string for the rest of the span. ON, a `"""` or `'''` opens one STRING that runs
// to the matching closing triple, as Python reads it, so an apostrophe or a lone `"` inside a docstring stays string
// content (commenttokencheck arm Q). The one consumer is graph.h identifierTokenCountExceeds, for Python.
//
// slashComments (CodeScanOptions): ON (every C-family consumer, and the default) drops `//`-to-EOL and `/* … */` as
// comments. OFF keeps them as punctuation, because in Python `//` is floor division: `n = total // 2; kind = Pool` must
// not lose the rest of its line (commenttokencheck arm P). The one consumer that turns it off is the same graph.h count,
// for Python (PHP has `#` AND `//` comments, so the `#`-comment mask is not the right switch).
//
// `sink( std::string_view token, CodeTokenKind kind )` is called once per token, in source order.
struct CodeScanOptions
{
    bool stripHashComments       = false;   // `#` to EOL is a comment (usesHashLineComments)
    bool munchMultiByteOperators = false;   // longest match from kMultiByteOperators (the --readability shape)
    bool singleQuoteStrings      = false;   // `'` opens a string literal, not a char literal (Python, Ruby, the JS family)
    bool slashComments           = true;    // `//` to EOL and `/* … */` are comments (off: Python's `//` is floor division)
    bool tripleQuoteStrings      = false;   // `"""…"""` / `'''…'''` is one string to its closing triple (Python)
};

// The scanner options for `lang`'s comment and string rules, in ONE place (the two consumers that read string literals spelled the
// same five fields: graph.h identifierTokenCountExceeds, forcallerhop.h forBodyHoldsTaskMessage). Python: `//` is floor division, not a
// comment, and `"""`/`'''` open one triple-quoted string; `#` comments and `'` strings per the two language masks above.
inline CodeScanOptions stringAwareScanOptions( Lang lang, bool munchMultiByteOperators ) noexcept
{
    return CodeScanOptions{ .stripHashComments = usesHashLineComments( lang ), .munchMultiByteOperators = munchMultiByteOperators,
                            .singleQuoteStrings = usesSingleQuoteStrings( lang ), .slashComments = lang != Lang::Python,
                            .tripleQuoteStrings = lang == Lang::Python };
}

template<typename Sink>
inline void scanCodeTokens( const std::string& src, std::size_t a, std::size_t b, CodeScanOptions options, Sink&& sink )
{
    const bool        stripHashComments       = options.stripHashComments;
    const bool        munchMultiByteOperators = options.munchMultiByteOperators;
    const std::size_t n = std::min<std::size_t>( b, src.size() );
    std::size_t       i = std::min<std::size_t>( a, n );
    // ASCII byte classes, spelled out: the "C" locale's isalnum/isdigit/isalpha, the only locale ripwire runs in, without a libc call
    // per byte (isspace: codeLayoutLen).
    const auto        idc   = []( unsigned char c ) noexcept { return namesplit::isIdentChar( char( c ) ); };
    const std::string_view span( src.data(), n );   // the scan never looks past n
    // a `"`-style string: from the opening quote to the next unescaped close (or the end of the span), one String token;
    // with tripleQuoteStrings, an opening `"""` runs to the next unescaped `"""`
    const auto        quoted = [ & ]( char quote )
    {
        const std::size_t begin  = i;
        const bool        triple = options.tripleQuoteStrings && i + 2 < n && src[i + 1] == quote && src[i + 2] == quote;
        const std::size_t width  = triple ? 3 : 1;
        i += width;
        while( i < n )
        {
            if( src[i] == '\\' )
            {
                i += 2;
                continue;
            }
            if( src[i] == quote && ( !triple || ( i + 2 < n && src[i + 1] == quote && src[i + 2] == quote ) ) )
            {
                break;
            }
            ++i;
        }
        i = std::min( n, i + width );
        sink( std::string_view( src.data() + begin, i - begin ), CodeTokenKind::String );
    };

    while( i < n )
    {
        const unsigned char c = static_cast<unsigned char>( src[i] );   // explicit: a raw char >=0x80 implicitly converting is the UBSan sign-change class (CI round 4 artifact)
        if( const std::size_t layout = codeLayoutLen( span, i ); layout != 0 )
        {
            i += layout;
            continue;
        }
        if( options.slashComments && c == '/' && i + 1 < n && src[i + 1] == '/' )
        {
            i = std::min( n, span.find( '\n', i + 2 ) );   // to the newline (memchr), or the end of the span
            continue;
        }
        if( options.slashComments && c == '/' && i + 1 < n && src[i + 1] == '*' )
        {
            const std::size_t close = strkern::find( span, "*/", i + 2 );
            i                       = close == std::string_view::npos ? n : close + 2;
            continue;
        }
        if( stripHashComments && c == '#' )
        {
            i = std::min( n, span.find( '\n', i + 1 ) );
            continue;
        }
        if( c == '"' )
        {
            quoted( '"' );
            continue;
        }
        if( c == '\'' && options.singleQuoteStrings )
        {
            quoted( '\'' );
            continue;
        }
        // ' opens a char literal only with a plausible close (bounded lookahead) AND not directly after an
        // identifier/digit byte — else it's punctuation (Rust lifetime `'a`, a stray apostrophe). Digit
        // separators (1'000'000) are absorbed by the number branch below, never reaching here.
        if( c == '\'' )
        {
            const bool        afterWord = i > a && idc( static_cast<unsigned char>( src[i - 1] ) );
            const std::size_t lit       = afterWord ? 0 : cloneCharLiteralLen( src, i, n );
            if( lit != 0 )
            {
                sink( std::string_view( src.data() + i, lit ), CodeTokenKind::String );
                i += lit;
                continue;
            }
            sink( std::string_view( src.data() + i, 1 ), CodeTokenKind::Punctuation );
            ++i;
            continue;
        }
        if( strkern::isAsciiDigit( c ) )
        {
            const std::size_t begin = i;
            while( i < n && ( idc( static_cast<unsigned char>( src[i] ) ) || src[i] == '.'
                              || ( src[i] == '\'' && i + 1 < n && idc( static_cast<unsigned char>( src[i + 1] ) ) ) ) )
            {
                ++i;
            }
            sink( std::string_view( src.data() + begin, i - begin ), CodeTokenKind::Number );
            continue;
        }
        if( namesplit::isIdentStart( char( c ) ) )
        {
            const std::size_t begin = i;
            while( i < n && idc( static_cast<unsigned char>( src[i] ) ) )
            {
                ++i;
            }
            const std::string_view w( src.data() + begin, i - begin );
            sink( w, cloneIsKeyword( w ) ? CodeTokenKind::Keyword : CodeTokenKind::Identifier );
            continue;
        }
        const std::size_t opLen = munchMultiByteOperators ? multiByteOperatorLen( src, i, n ) : std::size_t( 0 );
        const std::size_t len   = opLen != 0 ? opLen : std::size_t( 1 );
        sink( std::string_view( src.data() + i, len ), CodeTokenKind::Punctuation );
        i += len;
    }
}

// The C-family spelling every --clones / --readability / --comment-coherence / --clone-idiom call site uses: `'` stays a
// char literal. The two flags map onto CodeScanOptions in declaration order; nothing else differs.
template<typename Sink>
inline void scanCodeTokens( const std::string& src, std::size_t a, std::size_t b, bool stripHashComments,
                            bool munchMultiByteOperators, Sink&& sink )
{
    scanCodeTokens( src, a, b, CodeScanOptions{ stripHashComments, munchMultiByteOperators, false }, std::forward<Sink>( sink ) );
}

// The --clones PROJECTION of a scanned token: identity erased, control flow kept. One statement of the
// mapping, so the joined-string and vector forms below cannot drift apart. A declarative table indexed by
// the kind, not a switch chain (CONTRIBUTING.md §3) — an EMPTY row means "keep the token verbatim", which is
// what keywords and punctuation do. Row order is the CodeTokenKind declaration order; the static_assert is
// what makes reordering the enum a compile error rather than a silent re-mapping of $I onto $N.
inline constexpr std::string_view kCloneNormalForms[] = { "$I", "", "$N", "$S", "" };
static_assert( std::size( kCloneNormalForms ) == std::size_t( CodeTokenKind::Punctuation ) + 1,
               "kCloneNormalForms must carry exactly one row per CodeTokenKind, in declaration order" );

// THE CLONE NORMALIZATION'S KEYWORDS ARE PER LANGUAGE. cloneIsKeyword is the union over every language, so a name one language
// reserves stayed verbatim in a body where it is an ordinary identifier: a Python local `match`, a C++ local `ref`, a Go local
// `self`. A rename onto or off such a name changed the normalized stream, so a pure rename lost its Type-2 pair, and in C++ and Go
// (86 tokens, clonerobustcheck kwrename) the pair was not found at all. Each row below lists what `lang` reserves; a union word
// missing from a listed language's row normalizes to $I there. Only union words are consulted: a word the union lacks is already
// $I, so no row can ADD a keyword. Contextual words kept verbatim where they shape a body (C++ override/final, TS `as`, C# LINQ
// words); `self` stays a Python keyword by convention. A language with no row (Bash, PHP with its `$name` variables, Lua, Dart,
// Elixir, the config formats) keeps the union exactly as before.
struct CloneReservedRow
{
    Lang             lang;
    std::string_view words;   // space-separated
};
inline constexpr std::string_view kCloneCppReserved =
    "alignas alignof and and_eq asm auto bitand bitor bool break case catch char class compl concept const consteval constexpr constinit "
    "const_cast continue co_await co_return co_yield decltype default delete do double dynamic_cast else enum explicit export extern "
    "false final float for friend goto if inline int long mutable namespace new noexcept not not_eq nullptr operator or or_eq override "
    "private protected public register reinterpret_cast requires return short signed sizeof static static_assert static_cast struct "
    "switch template this thread_local throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while "
    "xor xor_eq";
inline constexpr CloneReservedRow kCloneReservedRows[] = {
    { Lang::Cpp, kCloneCppReserved },
    { Lang::ObjC, kCloneCppReserved },   // Objective-C++ shares the file kind; `self` and for-in's `in` below
    { Lang::ObjC, "self in" },
    { Lang::C, "alignas alignof auto bool break case char const constexpr continue default do double else enum extern false float for "
               "goto if inline int long nullptr register restrict return short signed sizeof static static_assert struct switch "
               "thread_local true typedef typeof union unsigned void volatile while" },
    { Lang::Python, "False None True and as assert async await break class continue def del elif else except finally for from global "
                    "if import in is lambda nonlocal not or pass raise return self try while with yield" },
    { Lang::JavaScript, "async await break case catch class const continue debugger default delete do else enum export extends false "
                        "finally for function if implements import in instanceof interface let new null package private protected "
                        "public return static super switch this throw true try typeof var void while with yield" },
    { Lang::TypeScript, "abstract any as async await boolean break case catch class const constructor continue debugger declare default "
                        "delete do else enum export extends false finally for function if implements import in instanceof interface "
                        "is keyof let namespace never new null number override package private protected public readonly return "
                        "satisfies static string super switch this throw true try typeof unknown var void while with yield" },
    { Lang::Go, "break case chan const continue default defer else fallthrough false for func go goto if import interface map nil "
                "package range return select struct switch true type var" },
    { Lang::Rust, "as async await break const continue crate dyn else enum extern false fn for if impl in let loop match mod move mut "
                  "pub ref return self static struct super trait true type union unsafe use where while" },
    { Lang::Swift, "Any as associatedtype async await break case catch class continue default defer deinit do else enum extension "
                   "fallthrough false fileprivate final for func guard if import in init inout internal is let mutating nil open "
                   "operator override private protocol public repeat rethrows return self static struct subscript super switch throw "
                   "throws true try typealias var where while" },
    { Lang::Java, "abstract assert boolean break byte case catch char class const continue default do double else enum extends false "
                  "final finally float for goto if implements import instanceof int interface long native new null package private "
                  "protected public return short static strictfp super switch synchronized this throw throws transient true try var "
                  "void volatile while yield" },
    { Lang::CSharp, "abstract as async await base bool break byte case catch char checked class const continue decimal default "
                    "delegate do double dynamic else enum event explicit extern false finally fixed float for foreach from goto if "
                    "implicit in init int interface internal is let lock long namespace new null object operator out override params "
                    "private protected public readonly record ref return sbyte sealed select short sizeof stackalloc static string "
                    "struct switch this throw true try typeof uint ulong unchecked unsafe ushort using var virtual void volatile where "
                    "while with yield" },
    { Lang::Ruby, "BEGIN END alias and begin break case class def defined do else elsif end ensure false for if in module next nil not "
                  "or redo rescue retry return self super then true undef unless until when while yield" },
    { Lang::Kotlin, "as break catch class const continue do else enum external false final finally for fun if import in init inline "
                    "interface internal is null object open operator out override package private protected public return super "
                    "this throw true try typealias typeof val var when where while" },
};

// The languages kCloneReservedRows lists, as a langBit mask: any other language keeps the union.
inline constexpr std::uint32_t kCloneReservedListedMask = []
{
    std::uint32_t mask = 0;
    for( const CloneReservedRow& row : kCloneReservedRows )
    {
        mask |= langBit( row.lang );
    }
    return mask;
}();

// Does `lang` reserve the union keyword `w`? Called only for a token the scanner tagged Keyword (a union word).
inline bool cloneKeywordReservedIn( std::string_view w, Lang lang ) noexcept
{
    if( !langInMask( kCloneReservedListedMask, lang ) )
    {
        return true;   // no row: the union, as before
    }
    // union word → the langBit mask of the listed languages reserving it; built once, a pure membership table (order-free)
    static const HashMap<std::string_view, std::uint32_t> reservedBy = []
    {
        HashMap<std::string_view, std::uint32_t> m;
        for( const CloneReservedRow& row : kCloneReservedRows )
        {
            for( std::size_t at = 0; at < row.words.size(); )
            {
                const std::size_t      end  = std::min( row.words.find( ' ', at ), row.words.size() );
                const std::string_view word = row.words.substr( at, end - at );
                if( cloneIsKeyword( word ) )
                {
                    m[ word ] |= langBit( row.lang );
                }
                at = end + 1;
            }
        }
        return m;
    }();
    const auto it = reservedBy.find( w );
    return it != reservedBy.end() && langInMask( it->second, lang );
}

// The scanner's `kind` for `token` as the clone normalization reads it in a body of `lang`: a union keyword `lang` does not reserve
// is an identifier there (kCloneReservedRows). Every clone consumer passes its kind through this before cloneNormalizedForm.
inline CodeTokenKind cloneKindIn( std::string_view token, CodeTokenKind kind, Lang lang ) noexcept
{
    return kind == CodeTokenKind::Keyword && !cloneKeywordReservedIn( token, lang ) ? CodeTokenKind::Identifier : kind;
}

inline std::string_view cloneNormalizedForm( std::string_view token, CodeTokenKind kind ) noexcept
{
    const std::string_view form = kCloneNormalForms[ std::size_t( kind ) ];
    return form.empty() ? token : form;
}

// THE clone normalization of bytes [a,b) of a `lang` body: each token's normalized form, in source order (comments per `lang`'s
// rule, keywords per its row). normalizeSpan, cloneBodyKey and normalizeTokens are its three collectors, so they cannot disagree.
template<typename Emit>
inline void forEachCloneToken( const std::string& src, std::uint32_t a, std::uint32_t b, Lang lang, Emit&& emit )
{
    scanCodeTokens( src, a, b, usesHashLineComments( lang ), false,
                    [ & ]( std::string_view token, CodeTokenKind kind ) { emit( cloneNormalizedForm( token, cloneKindIn( token, kind, lang ) ) ); } );
}

// normalize bytes [a,b) → a token stream; identifiers→$I, numbers→$N, strings/chars→$S, // and /* */
// comments dropped, keywords/operators/punctuation kept. tokenCount returns the number of tokens emitted.
// stripHashComments: when the body's language uses `#` for line comments (Python/shell/Ruby), drop `#`-to-EOL
// too (A4-F2 — otherwise an apostrophe in a `# don't …` comment opened a bogus char literal). Strings/chars are
// consumed by the branches above `#`, so a `#` inside a literal is never mistaken for a comment.
inline std::string normalizeSpan( const std::string& src, std::uint32_t a, std::uint32_t b, std::uint32_t& tokenCount,
                                  Lang lang = Lang::Unknown )
{
    std::string out;
    tokenCount = 0;
    forEachCloneToken( src, a, b, lang,
                       [ & ]( std::string_view form )
                       {
                           out += form;
                           out += ' ';
                           ++tokenCount;
                       } );
    return out;
}

// CLONES-PERSIST: the exact-clone KEY of one body, packed in one u64 so the cache can carry it per Function/Method def
// and a warm findClones groups bodies with no file I/O. High 40 bits: FNV-1a over the SAME byte stream normalizeSpan
// builds (each normalized form plus its ' '), top bit forced so a computed key is never kCloneKeyNone; low 24 bits:
// the token count, SATURATING at 2^24-1 (a floor the minTokens test can still pass; the verify step re-counts).
// Equal normalized strings give equal keys, so grouping by key yields a SUPERSET of every true clone group;
// findClones then re-reads only the members of keys with >= 2 bodies and compares the real strings, so a hash
// collision can never print a false clone.
inline constexpr unsigned      kCloneKeyTokenBits = 24;
inline constexpr std::uint64_t kCloneKeyTokenMask = ( std::uint64_t( 1 ) << kCloneKeyTokenBits ) - 1;
inline constexpr std::uint64_t kCloneKeyNone      = 0;   // not computed (old record, keyless def, oversized body)

inline std::uint32_t cloneKeyTokens( std::uint64_t key ) noexcept
{
    return std::uint32_t( key & kCloneKeyTokenMask );
}

inline std::uint64_t cloneBodyKey( const std::string& src, std::uint32_t a, std::uint32_t b, Lang lang )
{
    std::uint64_t hash   = hashutil::kFnv1aOffset64;
    std::uint64_t tokens = 0;
    forEachCloneToken( src, a, b, lang,
                       [ & ]( std::string_view form )
                       {
                           for( const char c : form )
                           {
                               hash = hashutil::fnv1aAbsorb( hash, c );
                           }
                           hash = hashutil::fnv1aAbsorb( hash, ' ' );
                           ++tokens;
                       } );
    const std::uint64_t tokenField = tokens < kCloneKeyTokenMask ? tokens : kCloneKeyTokenMask;   // saturates: findClones re-counts on verify
    return ( hash & ~kCloneKeyTokenMask ) | ( std::uint64_t( 1 ) << 63 ) | tokenField;
}

// VERB-FS: while findClones offers its result to the record, every file the exact pass opens is listed here (this thread only).
inline thread_local std::vector<std::uint32_t>* tlCloneReads = nullptr;

// Read one indexed file whole, the way both clone passes always have. false (and `bytes` empty) when it cannot be
// opened or read, or is empty: such a file contributes no bodies (never a crash).
inline bool readCloneSourceFile( const IngestResult& ing, std::uint32_t fileId, std::string& bytes )
{
    bytes.clear();
    if( tlCloneReads != nullptr )
    {
        tlCloneReads->push_back( fileId );
    }
    std::FILE* fp = std::fopen( diskPath( ing, fileId ).c_str(), "rb" );
    if( !fp )
    {
        return false;
    }
    std::fseek( fp, 0, SEEK_END );
    const long sz = std::ftell( fp );
    std::fseek( fp, 0, SEEK_SET );
    if( sz > 0 )
    {
        bytes.resize( std::size_t( sz ) );
        if( std::fread( bytes.data(), 1, std::size_t( sz ), fp ) != std::size_t( sz ) )
        {
            bytes.clear();
        }
    }
    std::fclose( fp );
    return !bytes.empty();
}

// type: 2 = exact normalized-stream match (Type-1/2, similarity==1); 3 = near-miss (Type-3, similarity in
// [kType3MinSimilarity,1)). Defaults keep every existing consumer (main.cpp --clones emit, quality.h duplication
// delta) byte-identical: they read only .members/.tokens, and findClones() still returns ONLY type==2 groups.
// normalize bytes [a,b) → a VECTOR of normalized tokens (same normalization as normalizeSpan: identifiers→$I,
// numbers→$N, strings→$S, comments dropped, keywords/operators/punctuation verbatim). The Type-3 pass needs the
// token SEQUENCE (for LCS / k-gram fingerprints), not the joined string. tokenCount == out.size() by construction.
inline std::vector<std::string> normalizeTokens( const std::string& src, std::uint32_t a, std::uint32_t b,
                                                 Lang lang = Lang::Unknown )
{
    std::vector<std::string> out;
    forEachCloneToken( src, a, b, lang, [ & ]( std::string_view form ) { out.emplace_back( form ); } );
    return out;
}

struct CloneGroup
{
    std::vector<NodeId> members;
    std::uint32_t       tokens;
    std::uint8_t        type       = 2;      // 2 = exact (Type-1/2), 3 = gapped near-miss (Type-3), 4 = shared block (cloneblock.h)
    float               similarity = 1.0f;   // 1.0 for exact; LCS-ratio in [kType3MinSimilarity,1) for Type-3; run/smaller body for a block
    // NEARCLONE-BLOCK, type 4 only (zero otherwise): the shared run's first and last line in members[0] and members[1].
    // `tokens` is then the run's length, not a body's.
    std::uint32_t       runLine[2] = { 0, 0 };
    std::uint32_t       runEnd[2]  = { 0, 0 };
};

// CLONES-PERSIST: findClones runs in two passes over flat arrays (no per-body string, no node map).
//   (1) KEY every candidate body: from ing.cloneKeys (written at ingest, carried by the cache) with no file I/O; a
//       body without a key (a def no parse worker keyed, an IngestResult built without the side array) reads its
//       file once and is keyed here.
//   (2) VERIFY: only bodies whose key is shared by >= 2 bodies (clone groups are ~2 % of keys) are re-read and their
//       real normalized strings compared, exactly as the one-pass detector compared them, so a key collision splits
//       into its true groups and never prints a false clone.
namespace clonepass
{
struct KeyRow
{
    std::uint64_t key;
    std::uint32_t seq;   // the one-pass detector's visiting order (file, then id): a group's member order
    NodeId        id;
};

struct VerifyRow
{
    std::uint32_t seq;
    std::uint32_t run;           // which shared key this body belongs to
    NodeId        id;
    std::uint32_t tokens = 0;
    bool          read   = false;   // false: the file could not be read now, or the body is under minTokens — no part
    std::string   norm;
};

// Pass 1. Same candidate set as the one-pass detector: a Function/Method with a real body region [sigEndByte,endByte)
// — this excludes prototypes AND the most-vexing-parse phantoms (block-scope `Type name(args);` variable decls the
// grammar shapes like a function declarator have no body, so sigEndByte==endByte). We compare the BODY, so
// same-implementation / different-name still matches.
inline SymbolsByFile cloneCandidates( const IngestResult& ing )
{
    return symbolsByFileInIdOrder( ing, []( const Symbol& s ) { return ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && s.endByte > s.sigEndByte; } );
}

inline std::vector<KeyRow> keyBodies( const IngestResult& ing, int minTokens )
{
    const SymbolsByFile byFile = cloneCandidates( ing );
    const bool keysFit = ing.cloneKeys.size() == ing.symbols.size();
    std::vector<KeyRow> rows;
    std::string         bytes;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        bool loaded = false;
        bool ok     = false;
        for( NodeId id : byFile[f] )
        {
            std::uint64_t key = keysFit ? ing.cloneKeys[id] : kCloneKeyNone;
            if( key == kCloneKeyNone )
            {
                if( !loaded )
                {
                    ok     = readCloneSourceFile( ing, f, bytes );
                    loaded = true;
                }
                if( !ok )
                {
                    continue;
                }
                const Symbol& s = ing.symbols[id];
                key             = cloneBodyKey( bytes, s.sigEndByte, s.endByte, s.lang );
            }
            // A saturated token field is a floor, not a count: keep the body for the verify step, which re-counts.
            const std::uint32_t keyTokens = cloneKeyTokens( key );
            if( keyTokens == kCloneKeyTokenMask || int( keyTokens ) >= minTokens )
            {
                rows.push_back( { key, std::uint32_t( rows.size() ), id } );
            }
        }
    }
    return rows;
}

// The rows of keys shared by >= 2 bodies, numbered by run (one run per shared key), in seq order.
inline std::vector<VerifyRow> sharedKeyRows( std::vector<KeyRow> rows )
{
    std::sort( rows.begin(), rows.end(), []( const KeyRow& x, const KeyRow& y ) { return x.key != y.key ? x.key < y.key : x.seq < y.seq; } );
    std::vector<VerifyRow> shared;
    std::uint32_t          runCount = 0;
    for( std::size_t i = 0; i < rows.size(); )
    {
        std::size_t j = i + 1;
        while( j < rows.size() && rows[j].key == rows[i].key )
        {
            ++j;
        }
        if( j - i >= 2 )
        {
            for( std::size_t k = i; k < j; ++k )
            {
                shared.push_back( { rows[k].seq, runCount, rows[k].id } );
            }
            ++runCount;
        }
        i = j;
    }
    std::sort( shared.begin(), shared.end(), []( const VerifyRow& x, const VerifyRow& y ) { return x.seq < y.seq; } );
    return shared;
}

// Pass 2's reads: in seq order, so each file is read once; fills norm/tokens/read.
inline void normalizeShared( const IngestResult& ing, int minTokens, std::vector<VerifyRow>& shared )
{
    std::string   bytes;
    std::uint32_t loadedFile = std::numeric_limits<std::uint32_t>::max();
    bool          fileOk     = false;
    for( VerifyRow& v : shared )
    {
        const Symbol& s = ing.symbols[v.id];
        if( s.fileId != loadedFile )
        {
            fileOk     = readCloneSourceFile( ing, s.fileId, bytes );
            loadedFile = s.fileId;
        }
        if( fileOk )
        {
            v.norm = normalizeSpan( bytes, s.sigEndByte, s.endByte, v.tokens, s.lang );
            v.read = int( v.tokens ) >= minTokens;
        }
    }
}

// One shared key's rows [first, last) (seq order): split by the real normalized string, keep every split of >= 2.
inline void appendVerifiedGroups( const std::vector<VerifyRow>& shared, std::size_t first, std::size_t last, std::vector<CloneGroup>& out )
{
    std::vector<std::size_t>         heads;   // the first row of each distinct normalized string
    std::vector<std::vector<NodeId>> split;   // parallel to heads
    for( std::size_t k = first; k < last; ++k )
    {
        if( !shared[k].read )
        {
            continue;
        }
        std::size_t h = 0;
        while( h < heads.size() && shared[heads[h]].norm != shared[k].norm )
        {
            ++h;
        }
        if( h == heads.size() )
        {
            heads.push_back( k );
            split.emplace_back();
        }
        split[h].push_back( shared[k].id );
    }
    for( std::size_t h = 0; h < heads.size(); ++h )
    {
        if( split[h].size() >= 2 )
        {
            out.push_back( { std::move( split[h] ), shared[heads[h]].tokens } );
        }
    }
}

// Biggest clones first; tiebreak by first member's file:line, then its id (a total order: two groups never share a
// first member).
inline void sortGroups( const IngestResult& ing, std::vector<CloneGroup>& groups )
{
    std::sort( groups.begin(), groups.end(), [ & ]( const CloneGroup& x, const CloneGroup& y ) {
        if( x.tokens != y.tokens )
        {
            return x.tokens > y.tokens;
        }
        const Symbol& sx = ing.symbols[x.members[0]];
        const Symbol& sy = ing.symbols[y.members[0]];
        if( ing.files[sx.fileId] != ing.files[sy.fileId] )
        {
            return ing.files[sx.fileId] < ing.files[sy.fileId];
        }
        return sx.line != sy.line ? sx.line < sy.line : x.members[0] < y.members[0];
    } );
}
// VERB-FS: a digest of EVERY input the pass takes from the model — the threshold; whether the stored keys line up with the symbols;
// for each file holding a candidate body its id, the path a read opens and the path sortGroups orders by; for each candidate its
// id, line, body span, language (its comment rule and keyword row) and stored key. With the files it read unchanged (their signatures, checked by the record),
// an equal digest is the same computation on the same inputs. The candidates are keyBodies' own (cloneCandidates).
inline std::uint64_t cloneInputDigest( const IngestResult& ing, int minTokens )
{
    const SymbolsByFile byFile  = cloneCandidates( ing );
    const bool    keysFit = ing.cloneKeys.size() == ing.symbols.size();
    std::uint64_t h       = hashutil::hashMix( hashutil::packPair( std::uint32_t( minTokens ), keysFit ? 1u : 0u ) );
    const auto    absorb  = [ &h ]( std::uint64_t v ) { h = hashutil::hashMix( h ^ v ); };
    absorb( hashutil::packPair( std::uint32_t( ing.files.size() ), std::uint32_t( ing.symbols.size() ) ) );
    for( std::uint32_t f = 0; f < byFile.size(); ++f )
    {
        if( byFile[f].empty() )
        {
            continue;
        }
        absorb( f );
        absorb( depwatch::digest64( diskPath( ing, f ) ) );
        absorb( depwatch::digest64( ing.files[f] ) );
        for( const NodeId id : byFile[f] )
        {
            const Symbol& s = ing.symbols[id];
            absorb( hashutil::packPair( id, s.line ) );
            absorb( hashutil::packPair( s.sigEndByte, s.endByte ) );
            absorb( std::uint64_t( s.lang ) );   // the comment rule AND the per-language keyword rows (kCloneReservedRows)
            absorb( keysFit ? ing.cloneKeys[id] : kCloneKeyNone );
        }
    }
    return h;
}

// Lists every file readCloneSourceFile opens on this thread for its lifetime (findClones' VERB-FS offer).
class CloneReadLog
{
public:
    explicit CloneReadLog( std::vector<std::uint32_t>& reads ) noexcept : outer_( tlCloneReads ) { tlCloneReads = &reads; }
    ~CloneReadLog() { tlCloneReads = outer_; }
    CloneReadLog( const CloneReadLog& )            = delete;
    CloneReadLog& operator=( const CloneReadLog& ) = delete;

private:
    std::vector<std::uint32_t>* outer_;
};
}   // namespace clonepass

inline std::vector<CloneGroup> findClonesComputed( const IngestResult& ing, int minTokens );

// VERB-FS, both clone passes: the record's groups for `digest` while every file their computation read still carries its stored
// signature; otherwise `compute()`'s, offered to the record with the files it read (each through readCloneSourceFile, on this thread).
struct RecordedCloneGroups
{
    std::vector<CloneGroup> groups;
    bool                    served = false;
};
template<class Compute>
inline RecordedCloneGroups recordedCloneGroups( const verbfs::Seams& seam, const IngestResult& ing, int minTokens, std::uint64_t digest, Compute&& compute )
{
    RecordedCloneGroups      r;
    const verbfs::CloneServe served = seam.cloneServe( ing, minTokens, digest, r.groups );
    if( served.served )
    {
        r.served = true;
        return r;
    }
    std::vector<std::uint32_t> reads;
    {
        const clonepass::CloneReadLog log( reads );
        r.groups = compute();
    }
    sortutil::sortUnique( reads );
    seam.cloneKeep( ing, minTokens, digest, r.groups, reads, served.startNs );
    return r;
}

// CLONES-QD-FLOOR-AGREE (2026-12-04): the size floor of the EXACT (Type-1/2) clone family, in normalized tokens, and the ONE
// definition of it. --clones lists its exact groups from it and --quality-delta's duplication kind (quality.h kMinCloneTokens)
// gates from it, so a pair qd calls a duplicate is a pair --clones lists. Before, --clones passed a literal 40 while qd ran at
// 18: a 24-token copy of a small helper gated in qd and --clones said groups="0". qd's floor is the one kept: raising it was
// measured and refuted (quality.h, "NOT a token floor either"). Lowering --clones' exact floor 40 -> 18 left the default page's
// rows unchanged on ripwire / code-review-graph (Py) / aislop (TS) (the head ranks by size), and grew the whole answer
// +39 % / +7 % / +8 %, most of it on ripwire fixture/shell-runner groups that --clones already marks exempt=.
inline constexpr int kCloneExactMinTokens = 18;
// --clones' floor for GAPPED (Type-3) near-miss pairs. Deliberately NOT kCloneExactMinTokens: at 18 the Type-3 listing grew
// 3.0x / 1.5x / 1.3x on the same three repos (whole answer 2.8x on ripwire). So qd's Type-3 pass (at kCloneExactMinTokens) can
// still name an 18-39 token near-miss pair that --clones does not list; exact pairs always agree.
inline constexpr int kCloneGappedListMinTokens = 40;
// The Q3 clone-membership MARK (clone="1" on --for / --pack-task / --partition rows) stays at 40, deliberately NOT
// kCloneExactMinTokens: it is a risk annotation carried on every answer, and an 18-39 token helper copy is too weak a signal for
// the bytes it would add there. (NEARCLONE-BLOCK's shared-block floor is its own, cloneblock.h kBlockMinTokens, read by both verbs.)
inline constexpr int kCloneMarkMinTokens = 40;

// Find function/method bodies with identical normalized token streams (≥ minTokens, ≥2 members).
// VERB-FS (src/verbfs.h): on the primary index of a cached run, the groups of an input digest whose read files all still carry
// their stored signatures are the stored ones; otherwise the pass runs exactly as it always did and offers its result.
inline std::vector<CloneGroup> findClones( const IngestResult& ing, int minTokens )
{
    const verbfs::Seams& seam = verbfs::seams();
    if( seam.cloneServe == nullptr || seam.cloneKeep == nullptr )
    {
        return findClonesComputed( ing, minTokens );
    }
    return recordedCloneGroups( seam, ing, minTokens, clonepass::cloneInputDigest( ing, minTokens ), [ & ] { return findClonesComputed( ing, minTokens ); } ).groups;
}

// The exact pass itself: key, verify, group, order.
inline std::vector<CloneGroup> findClonesComputed( const IngestResult& ing, int minTokens )
{
    PROFILE_SCOPE_DESCRIBE( "clones: findClonesComputed (exact/type-2 groups, whole corpus)" );
    std::vector<clonepass::VerifyRow> shared = clonepass::sharedKeyRows( clonepass::keyBodies( ing, minTokens ) );
    clonepass::normalizeShared( ing, minTokens, shared );
    std::sort( shared.begin(), shared.end(), []( const clonepass::VerifyRow& x, const clonepass::VerifyRow& y ) { return x.run != y.run ? x.run < y.run : x.seq < y.seq; } );
    std::vector<CloneGroup> out;
    for( std::size_t i = 0; i < shared.size(); )
    {
        std::size_t j = i + 1;
        while( j < shared.size() && shared[j].run == shared[i].run )
        {
            ++j;
        }
        clonepass::appendVerifiedGroups( shared, i, j, out );
        i = j;
    }
    clonepass::sortGroups( ing, out );
    return out;
}

// ── Type-3 (gapped / near-miss) clone detection ────────────────────────────────────────────────────────────
//
// Two symbols are a Type-3 clone when their NORMALIZED token streams are HIGHLY similar but NOT identical (an
// inserted / deleted / changed statement). Exact (Type-1/2) matches are handled by findClones() and are EXCLUDED
// here (they would score 1.0). Algorithm + cost bound:
//
//   1. Normalize each candidate body to a token vector (normalizeTokens). Keep only bodies with ≥ minTokens
//      tokens (same floor as findClones) — small bodies produce noise.
//   2. Collapse exact duplicates: bodies with an identical stream are Type-1/2, not Type-3; one representative
//      per distinct stream enters the candidate set (dedup by stream hash — deterministic, no cost blowup).
//   3. Fingerprint each candidate: the SET of its k-gram (k=kFpGram) hashes. Bucket candidates by fingerprint so
//      only pairs SHARING ≥1 k-gram are ever compared — the prefilter that avoids O(N²).
//   4. For each candidate pair, three cheap gates gate the expensive compare:
//         (a) length band  min(len)/max(len) ≥ kType3LenBand   — an LCS-ratio ≥ 0.8 is impossible outside it,
//         (a′) minhash sketch pre-gate (Y3): a 128-component 8-bit minhash of the fingerprint set (fixed
//              permutation constants — zero randomness), compared in O(kSketchHashes) byte ops; a pair whose
//              matching-component count sits far below the kType3MinFpJaccard operating point is rejected
//              WITHOUT running the O(|fp|) exact merge. See the bound table beside kSketchMinMatches.
//         (b) Jaccard of the k-gram fingerprint sets ≥ kType3MinFpJaccard — a lexical lower bound on similarity.
//      B1 ORDER: gate (a) is O(1) and PURE, so it runs BEFORE the `pairSeen` de-dup bookkeeping — a length-mismatched
//      pair (the common case) is dropped with one float compare and never touches the hashmap, skipping its share of
//      the ~60.5 M raw-visit find+emplace ops that dominated the pass. Gates (a′) and (b) are O(kSketchHashes) and
//      O(|fp|), NOT O(1), so they stay AFTER the de-dup: a pair recurs in every bucket it shares a k-gram with, and
//      re-running them per recurrence is a large net loss (measured ~3× slower for (b)) — behind `pairSeen` each runs
//      once per distinct pair. Gates (a)+(b) are pure, so their order relative to the de-dup never changes WHICH
//      distinct pairs pass both: with the sketch pre-gate compiled out (-DCTX_TYPE3_SKETCH_OFF) the emitted SET is
//      byte-identical to the pre-Y3 code. The sketch gate (a′) is also pure and deterministic, but it is an
//      ε-approximation of (b): its miss probability at the J=0.40 boundary is ≤ 4.8e-7 per pair (table below), and
//      the emitted set was verified pair-identical against the exact baseline on this repo src/, SFML, and llama.cpp
//      (test/clonebandcheck.sh asserts the parity on a borderline-including fixture on every run).
//   5. Only pairs passing (a)+(a′)+(b) get the O(n·m) LCS over the two token sequences (n,m ≤ per-body token count;
//      QD-LCS runs it bit-parallel, n·⌈m/64⌉ word steps, and stops once the pair cannot reach the threshold;
//      capped at kType3MaxTokensForLcs so one pathological pair can't dominate). similarity = 2·LCS/(|a|+|b|).
//   6. Report pairs with kType3MinSimilarity ≤ similarity < 1.0 as CloneGroup{ {a,b}, tokens, type=3, similarity }.
//
// Cost bound: N candidates, bucketed by k-gram → the number of compared pairs is bounded by shared-fingerprint
// co-occurrence (near-linear for typical corpora), NOT N². Each compare is O(n·m) with n,m ≤ kType3MaxTokensForLcs,
// so worst-case per pair is a fixed constant. No full all-pairs edit distance is ever computed. Deterministic:
// similarity is a pure function of the two token streams; groups are emitted sorted by (first id, second id).

constexpr float         kType3MinSimilarity  = 0.80f;   // report pairs with LCS-ratio ≥ this (and < 1.0)
constexpr float         kType3LenBand        = 0.70f;   // skip pairs whose token-count ratio is below this
constexpr float         kType3MinFpJaccard   = 0.40f;   // lexical prefilter: skip pairs with k-gram Jaccard below this
constexpr std::uint32_t kFpGram              = 5;       // k for the k-gram fingerprints
constexpr std::size_t   kType3MaxTokensForLcs = 4096;   // cap the LCS DP dimension per body (cost guard)
// Hard cap on compared (LCS-worthy) pairs (belt-and-suspenders guard) — bounds `comparedPairs`, the count of pairs
// that clear BOTH gates and reach the LCS. Since B1 the O(1) length band runs before the `pairSeen` bookkeeping (so a
// length-mismatched pair never enters the hashmap), so on a pathological cap-hitting corpus the kept set is "the first
// N pairs that survive the length band AND the Jaccard gate" in the deterministic (insertion-ordered bucket, idx-sorted)
// walk — never the raw ~60.5 M intra-bucket visits. It affects emitted output only on such a corpus (none of the
// shipped corpora reach it; verified byte-identical). Overridable at COMPILE TIME via -DCTX_TYPE3_MAX_PAIRS=<n> for the
// cap-hitting gate fixture ONLY (test/type3clonecheck.sh); the shipped binary always uses the 200000 default.
#ifndef CTX_TYPE3_MAX_PAIRS
#define CTX_TYPE3_MAX_PAIRS 200000
#endif
constexpr std::size_t   kType3MaxPairs        = CTX_TYPE3_MAX_PAIRS;
// The candidate walk runs its ia ranges on up to this many workers once the candidate count clears the
// floor below (#1105: the near-miss pass sat on one core while the host idled); memory can make it fewer
// (Type3PairSearch::walkWorkers). The ceiling mirrors the file walk's (qdfilewalk.h kMaxWorkers): past it
// the sketch gate's byte traffic, not cores, is the limit, and a long-lived host process must not fan out
// without bound. Below the floor the whole walk is a few thousand sketch gates at most — cheaper than the
// threads that would split it — so small corpora run the one-range walk exactly as before.
#ifdef CTX_TYPE3_MAX_WALK_WORKERS   // test seam (test/clonebandcheck.sh W5-W7); the shipped literal stays where the cap lints read it
constexpr std::size_t   kType3MaxWalkWorkers  = CTX_TYPE3_MAX_WALK_WORKERS;
#else
constexpr std::size_t   kType3MaxWalkWorkers  = 8;
#endif
// Test seam (test/clonebandcheck.sh W5-W8): 0 = the walk's ranges run on the workers, as shipped; 1 / 2 = one after another
// on one thread, ascending / descending, with a range count that does not depend on the host, so a schedule is forced.
#ifndef CTX_TYPE3_WALK_ORDER
#define CTX_TYPE3_WALK_ORDER 0
#endif
constexpr int           kType3WalkOrder       = CTX_TYPE3_WALK_ORDER;
constexpr std::size_t   kType3ParallelMinCands = 64;
// What one walk worker may hold beyond its stamp and partner list, generously: the LCS scratch (a slot per interned token id,
// masks for at most kType3MaxTokensForLcs tokens) and its thread's touched stack. Measured in the #1115 review (M2, 10 cores):
// 8 workers add under 2 MB of footprint during the walk on CPython's Lib (29k candidates), llvm/include and this repo.
constexpr std::uint64_t kType3WalkWorkerBytes = 8ull * 1024 * 1024;
// A4-P2 stop-gram rule: a k-gram shared by MORE than this many candidate bodies is ubiquitous boilerplate — it
// carries no discriminative signal yet generates O(bucket²) pairs into `pairSeen` (the churn P2 measured). Skipping
// such a bucket only drops a pair whose EVERY shared k-gram is this common (it shares nothing rare); a genuine
// near-clone shares rarer grams and is still compared through a smaller bucket. Deterministic (fixed const, checked
// before any per-pair work). The bound is set well ABOVE the largest bucket real corpora produce (a large private
// C++ corpus's peak is ≈500) so it never perturbs the answer there — it is a worst-case guard for pathological duplicate-heavy
// inputs where a single boilerplate 5-gram would otherwise spawn millions of pairs.
constexpr std::size_t   kType3MaxBucket       = 1024;   // skip fingerprint buckets larger than this (stop-gram cut)

// ── Y3: the deterministic minhash pre-gate ────────────────────────────────────────────────────────────────
// On real corpora the overwhelming majority of distinct length-band-surviving pairs are grossly dissimilar
// (llama.cpp: 99.1 % of 4.48 M pairs at k-gram Jaccard < 0.20, yet each paid the full O(|fp|) exact merge —
// the --quality-delta floor). The pre-gate estimates the Jaccard with kSketchHashes independent 8-bit minhash
// components and rejects a pair when fewer than kSketchMinMatches components agree; only plausibly-similar
// pairs reach the exact merge, which stays the sole authority on kType3MinFpJaccard.
//
// DETERMINISM: each component j is min over the fingerprint set of a FIXED bijection of the 64-bit gram hash
// (multiply by the odd constant kSketchMul[j], then one xorshift — both bijective mod 2^64), truncated to its
// low byte (b-bit minhash). The constants come from a compile-time splitmix64 stream: no randomness, no seed,
// no wall clock — byte-identical across runs and machines, exactly like the fingerprints it is built from.
//
// RECALL BOUND (exact binomial, match probability p = J + (1-J)/256 — the +1/256 is the 8-bit truncation
// collision floor; H = 128, threshold m ≥ 26 ⇒ operating point m/H ≈ 0.20):
//     P( reject | J = 0.40 ) = 4.8e-7      P( accept | J = 0.10 ) = 6.1e-4
//     P( reject | J = 0.45 ) = 1.0e-9      P( accept | J = 0.15 ) = 7.8e-2
//     P( reject | J = 0.50 ) = 7.1e-13     P( accept | J = 0.20 ) = 5.4e-1
// i.e. a pair AT the exact-gate boundary is lost with p < 5e-7 (per pair, fixed for a given corpus — the
// "probability" is over the fixed hash family, so the miss set is deterministic), while the sub-0.15-Jaccard
// mass that dominates real corpora is rejected at ≥ 92 %. Verified pair-identical vs the exact baseline on
// this repo src/, SFML, and llama.cpp (0 pairs lost of 25k emitted); test/clonebandcheck.sh re-proves parity
// on every run, including a borderline pair engineered just above the 0.40 boundary.
// -DCTX_TYPE3_SKETCH_OFF compiles the pre-gate out (the exact-everywhere baseline; used by the parity gate).
constexpr std::uint32_t kSketchHashes     = 128;   // minhash components per candidate (1 byte each)
constexpr std::uint32_t kSketchMinMatches = 26;    // pass to the exact merge iff ≥ this many components match

// splitmix64 — the standard 64-bit mix; constexpr so the permutation-constant table is built at compile time.
inline constexpr std::uint64_t sketchSplitmix64( std::uint64_t x ) noexcept
{
    // wraparound mod 2^64 is the design; this function is ONLY evaluated at compile time (the kSketchMul
    // constexpr table below), so the G1 unsigned-overflow sanitizer never sees it — but the multiplies are
    // routed through the sanitizer-clean helper anyway so a future runtime caller can't trip G1.
    x += 0x9e3779b97f4a7c15ull;
    x = hashutil::multiplyModulo64( x ^ ( x >> 30 ), 0xbf58476d1ce4e5b9ull );
    x = hashutil::multiplyModulo64( x ^ ( x >> 27 ), 0x94d049bb133111ebull );
    return x ^ ( x >> 31 );
}

// the FIXED permutation constants — one odd multiplier per component, from the splitmix64 stream.
inline constexpr std::array<std::uint64_t, kSketchHashes> kSketchMul = []
{
    std::array<std::uint64_t, kSketchHashes> m{};
    for( std::uint32_t j = 0; j < kSketchHashes; ++j )
    {
        m[j] = sketchSplitmix64( j + 1 ) | 1ull; // odd ⇒ bijective multiply mod 2^64
    }
    return m;
}();

// build one candidate's sketch: sig[j] = low byte of min over the fp set of the j-th fixed bijection.
// O(kSketchHashes·|fp|) integer ops, done ONCE per candidate — amortized across every pair it appears in.
inline void cloneSketchSig( const std::vector<std::uint64_t>& fp, std::uint8_t* sig ) noexcept
{
    for( std::uint32_t j = 0; j < kSketchHashes; ++j )
    {
        const std::uint64_t mul = kSketchMul[j];
        std::uint64_t       mn  = ~0ull;                 // empty fp ⇒ 0xFF sentinel components (never bucketed anyway)
        for( const std::uint64_t g : fp )
        {
            std::uint64_t h = hashutil::multiplyModulo64( g, mul );   // sanitizer-clean modulo-2^64 (G1 integer stack)
            h ^= h >> 32;                                // fold the well-mixed high half into the compared/stored bits
            if( h < mn )
            {
                mn = h;
            }
        }
        sig[j] = std::uint8_t( mn );
    }
}

// matching-component count of two sketches — the pre-gate's whole per-pair cost (auto-vectorizes to byte lanes).
inline std::uint32_t cloneSketchMatches( const std::uint8_t* a, const std::uint8_t* b ) noexcept
{
    std::uint32_t m = 0;
    for( std::uint32_t j = 0; j < kSketchHashes; ++j )
    {
        m += std::uint32_t( a[j] == b[j] );
    }
    return m;
}

// Optional per-pass observability (test/clonebandcheck.sh asserts the reduction on these COUNTERS, never wall
// time). Production callers pass nothing; the counters cost a handful of register increments.
struct Type3Stats
{
    std::uint64_t candidateCount = 0;   // distinct-stream candidates entering the pair search
    std::uint64_t rawPairVisits  = 0;   // intra-bucket pair visits, incl. per-bucket recurrences (pre length-band)
    std::uint64_t distinctPairs  = 0;   // post length-band + de-dup — the pre-gate's input
    std::uint64_t sketchRejects  = 0;   // rejected by the minhash pre-gate (never merged)
    std::uint64_t jaccardMerges  = 0;   // exact fingerprint merges run
    std::uint64_t lcsRuns        = 0;   // pairs that cleared every gate and reached the LCS DP
    std::uint64_t emittedPairs   = 0;   // final Type-3 pairs returned
    std::uint64_t lcsComputed    = 0;   // LCS DPs actually run (a cap re-run reuses the candidate walk's; never a parity counter)
    std::uint64_t partnersPeak   = 0;   // the candidate walk's largest partner list (distinct candidates: <= candidateCount)
    // RIPWIRE_LCS_VERIFY=1 only (test/lcsidentitycheck.sh): every LCS the pass ran, re-run by the plain DP and compared
    std::uint64_t lcsVerified         = 0;   // pairs compared against the plain DP
    std::uint64_t lcsVerifyExits      = 0;   // ... of which the fast path answered "below need" (the early exit)
    std::uint64_t lcsVerifyMismatches = 0;   // a kept length that differs, or an exit on a pair that reaches need
    bool          pairCapHit     = false;   // kType3MaxPairs fired: the pair list (and every count built on it) is a FLOOR
    bool          bucketRerun    = false;   // the candidate walk's result was discarded and the bucket walk answered (never a parity counter)
    std::uint64_t walkWorkers    = 0;       // the workers the candidate walk was sized for (never a parity counter)
    bool          walkRetried    = false;   // a range threw and the candidate walk re-ran as one serial range (never a parity counter)

    // The DISCLOSE sink for the pass's one degrade. Until 2026-09-24 the cap used the one-argument DISCLOSE, whose
    // trace compiles out under NDEBUG, so a shipped binary that hit the cap said nothing, while --clones printed
    // counts_floor="1" on every run whether or not the cap fired. The sink records it; the emitters read pairCapHit.
    enum class DisclosureWhy : std::uint8_t
    {
        PairCapHit,
    };
    void disclose( DisclosureWhy why ) noexcept
    {
        switch( why )
        {
            case DisclosureWhy::PairCapHit: pairCapHit = true; break;
        }
    }
};

// FNV-1a over a token — used to reduce a k-gram to a single 64-bit fingerprint (order-sensitive within the gram).
// The fingerprint + stream-dedup hashes are computed over the token TEXT (not the interned id) on purpose: it keeps
// the bucketing / Jaccard / exact-dedup equivalence classes BYTE-IDENTICAL to the pre-A4-P2 code, so the perf work
// (interning → scalar LCS) never perturbs which pairs are found. Only the LCS DP itself moved to interned u32 ids.
// The Y3 minhash sketch is likewise computed from these same token-TEXT fingerprints (with the fixed kSketchMul
// constants above), so the pre-gate inherits the identical equivalence classes — never a second hash domain.
inline std::uint64_t cloneTokenHash( const std::string& t, std::uint64_t seed ) noexcept
{
    std::uint64_t h = seed;
    for( const char c : t )
    {
        h = hashutil::fnv1aAbsorb( h, c );
    }
    h ^= 0x9e3779b97f4a7c15ull;  h = hashutil::fnv1aMultiply( h );   // token separator so [ab][c] != [a][bc]
    return h;
}

// The sorted, de-duplicated kFpGram-gram fingerprint set of one normalized token stream (empty under kFpGram tokens): the one
// definition the Type-3 pass buckets and Jaccard-compares on, and the moved-body sketch (cloneSketchOfStream) is built from.
inline std::vector<std::uint64_t> cloneGramFingerprints( const std::vector<std::string>& raw )
{
    std::vector<std::uint64_t> fp;
    if( raw.size() >= kFpGram )
    {
        fp.reserve( raw.size() - kFpGram + 1 );
        for( std::size_t i = 0; i + kFpGram <= raw.size(); ++i )
        {
            std::uint64_t g = hashutil::kFnv1aLegacySeed64;   // stored: the persisted minhash sketch is built from these
            for( std::uint32_t k = 0; k < kFpGram; ++k )
            {
                g = cloneTokenHash( raw[i + k], g );
            }
            fp.push_back( g );
        }
        rw::sortutil::sortUnique( fp );
    }
    return fp;
}

// QD-ENTRY-CEILING MOVES (2026-11-13) — the Type-3 pass's own minhash sketch of one body, kept as a value so a Snapshot can carry it
// (128 bytes) where it cannot carry the body: --quality-delta reads a moved-and-edited body by comparing the sketch of a NEW body with
// the sketch the baseline recorded for a body that left its key. Same normalization (identifiers, numbers, strings erased), same
// grams, same fixed permutations as the pre-gate above, so a near-miss here is a near-miss there.
using CloneSketch = std::array<std::uint8_t, kSketchHashes>;
inline CloneSketch cloneSketchOfStream( const std::vector<std::string>& raw )
{
    CloneSketch sig{};
    cloneSketchSig( cloneGramFingerprints( raw ), sig.data() );
    return sig;
}
// The k-gram Jaccard the two sketches estimate: the matching-component share, with the 8-bit truncation's 1/256 collision floor
// taken out (the RECALL BOUND table above: p = J + (1-J)/256). Standard error about sqrt(J(1-J)/128): 0.03 at J = 0.85.
inline float cloneSketchJaccard( const CloneSketch& a, const CloneSketch& b ) noexcept
{
    const float p = float( cloneSketchMatches( a.data(), b.data() ) ) / float( kSketchHashes );
    return std::max( 0.0f, ( p - 1.0f / 256.0f ) / ( 1.0f - 1.0f / 256.0f ) );
}

// LCS length of two token-ID sequences via rolling two-row DP. O(|a|·|b|) time, O(min) space. Comparing interned
// u32 ids (A4-P2) instead of std::string cells makes each DP cell a scalar compare. Sequences are clamped to
// kType3MaxTokensForLcs by the caller so this stays a bounded constant per pair.
//
// T3-LCS (QD-ENVOY-TIME): the two rows are the CALLER's scratch, grown once per pass instead of allocated per pair,
// and the per-row refill is gone. It was dead work: column 0 of every row is 0 and never written, and columns 1..nb
// of the row about to be filled are all overwritten before any is read (cell j reads only the previous row and
// cell j-1 of its own row). The rows swap as pointers; the result is the same value cell for cell.
//
// QD-LCS early exit: `need` > 0 asks only "does the LCS reach `need`?". Row i's last cell is LCS(a[0..i], b), and each
// later row adds at most 1, so once that cell plus the rows left is below `need` the answer is no, and the DP stops
// and returns that bound (a value below `need`). A pair that reaches `need` never stops early and gets its exact
// length. `need` = 0 (the default) is the plain DP.
inline std::size_t cloneLcsLen( std::span<const std::uint32_t> a, std::span<const std::uint32_t> b, std::vector<std::uint32_t>& prevRow,
                                std::vector<std::uint32_t>& curRow, std::size_t need = 0 )
{
    const std::size_t na = a.size(), nb = b.size();
    if( na == 0 || nb == 0 )
    {
        return 0;
    }
    if( std::min( na, nb ) < need )
    {
        return std::min( na, nb );
    }
    prevRow.assign( nb + 1, 0 );
    curRow.assign( nb + 1, 0 );
    std::uint32_t*       prev = prevRow.data();
    std::uint32_t*       cur  = curRow.data();
    const std::uint32_t* bs   = b.data();
    for( std::size_t i = 0; i < na; ++i )
    {
        const std::uint32_t ai = a[i];
        for( std::size_t j = 1; j <= nb; ++j )
        {
            cur[j] = ( ai == bs[j - 1] ) ? prev[j - 1] + 1 : std::max( prev[j], cur[j - 1] );
        }
        std::swap( prev, cur );
        const std::size_t reach = prev[nb] + ( na - 1 - i );   // the most the LCS can still reach
        if( reach < need )
        {
            return reach;
        }
    }
    return prev[nb];
}

// The early exit's `need` for a pair whose ratio denominator is `den` (= |a| + |b|): ceil(0.4·den) less one. A kept pair
// has 2·LCS/den ≥ kType3MinSimilarity (0.8), so LCS ≥ ceil(0.4·den); the one-token margin keeps the exit clear of float
// rounding (the global profile builds with -ffast-math), since a length two below that ceiling is at least 2/den under
// the threshold. Integer arithmetic only, so it is the same on every compiler.
inline std::size_t type3LcsNeed( std::size_t den ) noexcept
{
    static_assert( kType3MinSimilarity == 0.80f, "type3LcsNeed hard-codes the 0.8 ratio as 2/5" );
    const std::size_t ceilTwoFifths = ( 2 * den + 4 ) / 5;
    return ceilTwoFifths == 0 ? 0 : ceilTwoFifths - 1;
}

// QD-LCS bit-parallel: the LCS length of `a` against many `b`s, 64 DP cells per machine word (Allison-Dix 1986, in the
// form of Hyyrö 2004, "Bit-parallel LCS-length computation revisited"). load(a) builds one match mask per distinct token
// of a: bit k is set where a[k] is that token. lcs(b) then keeps one bit vector V over a's positions, all ones at the
// start, and for each token of b updates
//     U = V & M[token];   V = (V + U) | (V & ~M[token])
// where the add carries across words. After the last token the LCS is the number of zero bits in V's low |a| bits. A
// token of b that a does not hold leaves V unchanged, so its row costs one table load. The answer equals cloneLcsLen's
// cell for cell; test/lcsidentitycheck.sh checks both against an independent DP on a fuzz set and on real pairs.
//
// Built for the Type-3 pair walk, where one candidate meets every partner in turn: the walk loads a candidate once and
// runs every partner against its masks. The slot table is indexed by token id (the pass interns ids densely), grows to
// the largest id seen and is cleared through the list of ids a load touched, so a load costs O(|a|) and no hashing.
//
// `need` has cloneLcsLen's contract: an answer ≥ need is exact, and once the LCS cannot reach `need` the scan stops and
// returns a bound below it. The bound after j tokens of b is zeros(V) + (|b| - j), and it falls by at most one per token,
// so it is counted (a popcount pass) only at the first token where it could have fallen below `need`, not every row.
class CloneLcsBits
{
public:
    void load( std::span<const std::uint32_t> a )
    {
        for( const std::uint32_t t : used_ )
        {
            slot_[t] = 0;
        }
        used_.clear();
        masks_.clear();
        size_  = a.size();
        words_ = ( size_ + 63 ) / 64;
        for( std::size_t k = 0; k < size_; ++k )
        {
            const std::uint32_t t = a[k];
            if( t >= slot_.size() )
            {
                slot_.resize( std::size_t( t ) + 1, 0 );
            }
            if( slot_[t] == 0 )
            {
                used_.push_back( t );
                slot_[t] = std::uint32_t( used_.size() );
                masks_.resize( masks_.size() + words_, 0 );
            }
            masks_[ ( slot_[t] - 1 ) * words_ + k / 64 ] |= std::uint64_t( 1 ) << ( k % 64 );
        }
    }

    std::size_t lcs( std::span<const std::uint32_t> b, std::size_t need = 0 )
    {
        const std::size_t nb       = b.size();
        const std::size_t shortest = std::min( size_, nb );
        if( shortest == 0 || shortest < need )
        {
            return shortest;
        }
        v_.assign( words_, ~std::uint64_t( 0 ) );
        std::uint64_t* const v    = v_.data();
        std::size_t          next = nb - need + 1;   // the first token count after which the bound can be below need
        for( std::size_t j = 0; j < nb; ++j )
        {
            const std::uint32_t t = b[j];
            if( t < slot_.size() && slot_[t] != 0 )
            {
                const std::uint64_t* const m     = masks_.data() + std::size_t( slot_[t] - 1 ) * words_;
                std::uint64_t              carry = 0;
                for( std::size_t w = 0; w < words_; ++w )
                {
                    const std::uint64_t vw = v[w];
                    const std::uint64_t u  = vw & m[w];
                    v[w]                   = infra::platform::addWithCarry64( vw, u, carry ) | ( vw & ~m[w] );
                }
            }
            if( j + 1 == next )
            {
                const std::size_t reach = zeros() + ( nb - j - 1 );   // the most the LCS can still reach
                if( reach < need )
                {
                    return reach;
                }
                next = j + 2 + ( reach - need );
            }
        }
        return zeros();
    }

private:
    // the zero bits of V in a's |a| positions: the LCS of a and the tokens of b seen so far
    std::size_t zeros() const noexcept
    {
        std::size_t ones = 0;
        for( std::size_t w = 0; w + 1 < words_; ++w )
        {
            ones += std::size_t( std::popcount( v_[w] ) );
        }
        const std::size_t topBits = size_ - ( words_ - 1 ) * 64;   // 1..64 live bits in the last word
        const std::uint64_t topMask = topBits == 64 ? ~std::uint64_t( 0 ) : ( std::uint64_t( 1 ) << topBits ) - 1;
        ones += std::size_t( std::popcount( v_[words_ - 1] & topMask ) );
        return size_ - ones;
    }

    std::vector<std::uint32_t> slot_;    // token id -> 1 + its mask row in masks_; 0 = not in a
    std::vector<std::uint32_t> used_;    // the ids the last load gave a slot (cleared by the next load)
    std::vector<std::uint64_t> masks_;   // one row of words_ words per distinct token of a
    std::vector<std::uint64_t> v_;       // the DP's bit vector, words_ words
    std::size_t                size_  = 0;
    std::size_t                words_ = 0;
};

// One Type-3 candidate: one representative per DISTINCT normalized stream (findClonesType3 below collects them).
struct Type3Cand
{
    NodeId                     id;
    std::vector<std::uint32_t> toks;    // normalized token sequence (interned ids; LCS input)
    std::vector<std::uint64_t> fp;      // sorted, de-duplicated k-gram fingerprint set
};
// fingerprint gram → the candidates holding it, in ascending candidate order (see findClonesType3 on N=4)
using Type3Buckets = HashMap<std::uint64_t, rw::SmallVec<std::uint32_t, 4>>;

// THE PAIR SEARCH of findClonesType3: every distinct candidate pair that shares a usable bucket and is in the length
// band goes through the cap, the sketch, the Jaccard merge and the LCS, once. run() returns the kept pairs (unsorted;
// the caller sorts) and leaves the counters in `st`.
//
// THE WALK (T3-PAIRSEEN, QD-ENVOY-TIME): candidate-major, with no global pair table. Candidate ia's partners are every
// ib > ia that shares a usable bucket with it and is in its length band; they are gathered from ia's own grams into one
// scratch list, sorted and de-duplicated, then gated in ascending ib. That visits exactly the raw pairs the bucket walk
// visits (each bucket's every a < b once) and gates exactly the same distinct pairs, so every Type3Stats count and —
// after the caller's id sort — the emitted vector are the same. What it drops is the `pairSeen` hash the bucket walk
// de-duplicates through: one find (and, for a new pair, an emplace with rehash growth) per length-band survivor, 31 %
// of the pass on envoy and the bulk of its 1.68 GB peak.
//
// THE CAP is the one place the two walks can differ. kType3MaxPairs keeps the FIRST N gated pairs, and "first" is a
// visit order: ascending (ia, ib) in the candidate walk, bucket order in the bucket walk. A pass that reaches the cap
// is therefore re-run by the bucket walk from the start, so the pairs a capped corpus keeps — and the disclosure — are
// the ones it always kept. The re-run does not pay the LCS twice (CodeRabbit 4542253199): the candidate walk records
// each LCS it ran, (pair, similarity) in ascending pair order (its visit order), and the bucket walk looks a pair up
// there before running the DP (except under RIPWIRE_LCS_VERIFY, which checks every pair the re-run compares). The
// record is at most kType3MaxPairs entries (12 B each) and dies with the search.
// The partner list holds each partner ONCE (CodeRabbit 4542253208): a per-candidate stamp drops a repeat as it is
// visited, so the list is bounded by the candidate count, not by ia's raw bucket visits. Shipped corpora do not reach the cap, and test/clonebandcheck.sh runs both walks, capped and
// uncapped, against each other (-DCTX_TYPE3_BUCKET_WALK compiles the candidate walk out).
// THE PARALLEL WALK (#1105). The candidate walk partitions ia into contiguous ranges gated beside each
// other (rw::parallelFor over range slots, more ranges than workers so an early, partner-heavy range does
// not strand the rest) and merged in range order. Pairs are partitioned by ia, so each distinct pair is
// still gated exactly once; the merged out_ is the serial visit order, the counters are the serial sums
// (partnersPeak the serial max), and the LCS record concatenates range-ascending into the serial ascending
// record. The cap keeps its meaning exactly: ranges share one atomic counter and take a slot in it for each
// pair that is about to be compared. Only a comparable pair that finds no slot left stops a range: that
// pair exists in every schedule, so the rejection does not depend on thread timing. (A count that has
// merely REACHED the cap stops nothing.) The result is accepted only when no pair was refused a slot (so
// every range completed) AND either the compared total is under the cap, or it equals the cap with no
// distinct pair after the cap-th compared pair in candidate order — the one case the serial walk also
// accepts without a disclosure. Anything else is discarded and the bucket walk re-runs as today, owning the
// kept pairs, the counters (the RIPWIRE_LCS_VERIFY ones included) and the disclosure. The only traces of a
// discarded walk are partnersPeak and lcsComputed, never parity counters: it runs at most cap LCS DPs, but
// which pairs they are, and how long its partner lists got, depend on the schedule. A range that throws
// discards the parallel attempt and the walk re-runs as one serial range, so a partial answer is never
// returned. How many workers the ranges run on is walkWorkers(); the answer does not depend on it.
struct FaultType3PairCapZero;   // the fault switch's tag (rw::faultSwitchOnOnce); never defined
struct FaultType3RangeThrow;    // likewise
class Type3PairSearch
{
public:
    Type3PairSearch( const std::vector<Type3Cand>& cands, const std::vector<std::uint32_t>& candTokens, const std::vector<std::uint8_t>& candSig,
                     const Type3Buckets& buckets, Type3Stats& st, bool verifyLcs = false ) noexcept
        : cands_( cands ), candTokens_( candTokens ), candSig_( candSig ), buckets_( buckets ), st_( st ), verifyLcs_( verifyLcs )
    {
    }

    std::vector<CloneGroup> run()
    {
        for( const auto& [g, idxs] : buckets_ )
        {
            (void)g;
            ASSUME( std::is_sorted( idxs.begin(), idxs.end() ) && std::adjacent_find( idxs.begin(), idxs.end() ) == idxs.end(),
                    "a bucket lists each candidate once, in candidate order" );
        }
#ifndef CTX_TYPE3_BUCKET_WALK
        if( walkByCandidate() )
        {
            return std::move( out_ );
        }
        st_.bucketRerun = true;
#endif
        // The bucket walk, as it has always run: every counter restarts, and the cap's "first N" are bucket order. The LCS
        // ratios the candidate walk computed are read back, not recomputed (similarityOf).
        out_.clear();
        rerun_            = true;
        st_.rawPairVisits = st_.distinctPairs = st_.sketchRejects = st_.jaccardMerges = st_.lcsRuns = 0;
        walkByBucket();
        return std::move( out_ );
    }

private:
    // One range's walk state: everything a range's walk writes lives here, so walks share only the read-only
    // candidates/buckets and the atomic compared counter (gateRanges' throw switch aside). The bucket walk has its own.
    struct WalkState
    {
        std::vector<CloneGroup>    out;
        std::uint64_t              rawPairVisits  = 0;
        std::uint64_t              distinctPairs  = 0;
        std::uint64_t              sketchRejects  = 0;
        std::uint64_t              jaccardMerges  = 0;
        std::uint64_t              lcsRuns        = 0;
        std::uint64_t              lcsComputed    = 0;
        std::uint64_t              partnersPeak   = 0;
        std::uint64_t              lcsVerified    = 0;
        std::uint64_t              lcsVerifyExits = 0;
        std::uint64_t              lcsVerifyMismatches = 0;
        std::size_t                compared       = 0;   // pairs that reached the LCS in this range
        std::uint64_t              lastDistinctKey = 0;  // the last distinct pair gated, (ia << 32 | ib)
        bool                       stopped        = false;   // the shared cap stopped this range early
        CloneLcsBits               lcsBits;          // the bit-parallel LCS, loaded with candidate lcsBitsFor
        std::uint32_t              lcsBitsFor     = ~std::uint32_t( 0 );
        std::vector<std::uint32_t> verifyPrevRow, verifyCurRow;   // the RIPWIRE_LCS_VERIFY plain DP's rows
        std::vector<std::uint64_t> lcsKeys;          // this range's LCS record, ascending (see the class comment)
        std::vector<float>         lcsSims;
        std::exception_ptr         error;            // a throw out of this range, held for the serial fallback
        std::atomic<std::size_t>*  shared         = nullptr;   // the candidate walk's compared counter, one for all ranges; none in the bucket walk

        // The LCS scratch (token-id table, masks, verify rows) is working memory, not a result: a finished range drops it, so
        // no more sets are live than there are workers. The counters, `out` and the LCS record stay for the merge.
        void releaseScratch() noexcept
        {
            lcsBits       = CloneLcsBits();
            lcsBitsFor    = ~std::uint32_t( 0 );
            verifyPrevRow = std::vector<std::uint32_t>();   // not `= {}`: that keeps the capacity
            verifyCurRow  = std::vector<std::uint32_t>();
        }

        // The identity check behind RIPWIRE_LCS_VERIFY: the fast answer `lcs` for `need` (lcsBits holds pa) against the plain
        // DP's exact length. A length at or above `need` must be exact; one below it must come from a pair whose exact length
        // is below it too. The bit-parallel LCS run to the end (no need) must equal the plain DP on every pair, exited or not.
        void verify( std::span<const std::uint32_t> pa, std::span<const std::uint32_t> pb, std::size_t need, std::size_t lcs )
        {
            const std::size_t exact = cloneLcsLen( pa, pb, verifyPrevRow, verifyCurRow );
            const bool        bad   = ( lcs >= need ? lcs != exact : exact >= need ) || lcsBits.lcs( pb ) != exact;
            ++lcsVerified;
            lcsVerifyExits += lcs < need ? 1 : 0;
            lcsVerifyMismatches += bad ? 1 : 0;
        }

        // The parity counters this walk answers for (not lcsComputed / partnersPeak: see the class comment).
        void addCountersTo( Type3Stats& st ) const noexcept
        {
            st.rawPairVisits += rawPairVisits;
            st.distinctPairs += distinctPairs;
            st.sketchRejects += sketchRejects;
            st.jaccardMerges += jaccardMerges;
            st.lcsRuns       += lcsRuns;
            st.lcsVerified         += lcsVerified;
            st.lcsVerifyExits      += lcsVerifyExits;
            st.lcsVerifyMismatches += lcsVerifyMismatches;
        }
    };

    // a candidate's LCS input: a view of its first kType3MaxTokensForLcs tokens (T3-LCS)
    std::span<const std::uint32_t> lcsTokens( std::uint32_t i ) const noexcept
    {
        return { cands_[i].toks.data(), std::min( cands_[i].toks.size(), kType3MaxTokensForLcs ) };
    }

    // (a) length band FIRST (B1) — O(1) and a PURE function of the pair, so it runs ahead of any de-dup bookkeeping and
    // drops the common length-mismatched pair with a single float compare. The Jaccard gate (b) is O(|fp|) and
    // DELIBERATELY stays behind the de-dup: a pair recurs in every bucket it shares a k-gram with, so re-running the
    // merge per recurrence is a large net loss (measured ~3× slower). Emitted SET is unchanged by where either sits: the
    // gates are pure. Outside the band an LCS-ratio ≥ kType3MinSimilarity is impossible, so dropping here is exact.
    // Reads the SoA candTokens array ONLY (Y3): two 4-byte loads from a cache-resident array per raw visit.
    bool inLengthBand( std::uint32_t ia, std::uint32_t ib ) const noexcept
    {
        const std::uint32_t lo = std::min( candTokens_[ia], candTokens_[ib] ), hi = std::max( candTokens_[ia], candTokens_[ib] );
        return hi != 0 && !( float( lo ) / float( hi ) < kType3LenBand );
    }
    // Stop-gram cut (A4-P2): a bucket bigger than kType3MaxBucket is a ubiquitous k-gram — O(size²) pairs of pure
    // boilerplate. Skipped by both walks; any real near-clone in it shares a rarer gram and is compared via a smaller
    // bucket. A fixed threshold, decided before any per-pair work, so the decision is fully deterministic.
    static bool usableBucket( const rw::SmallVec<std::uint32_t, 4>& idxs ) noexcept { return idxs.size() >= 2 && idxs.size() <= kType3MaxBucket; }

    // One DISTINCT length-band-surviving pair (ia < ib) through the cap, the sketch, the Jaccard merge and the LCS, in
    // the order the pass has always run them; false = the cap stops this walk. The bucket walk (no shared counter) stops at the
    // first distinct pair after its cap-th compared one; the candidate walk only at a comparable pair past the cap (step c).
    bool gatePair( std::uint32_t ia, std::uint32_t ib, WalkState& w )
    {
        if( w.shared == nullptr && w.compared >= maxPairs_ )
        {
            w.stopped = true;
            return false;
        }
        ++w.distinctPairs;
        w.lastDistinctKey = ( std::uint64_t( ia ) << 32 ) | ib;
#ifndef CTX_TYPE3_SKETCH_OFF
        // (a′) Y3 minhash pre-gate — O(kSketchHashes) byte compares against the operating point; the grossly
        // dissimilar pairs that dominate real corpora (99 % at J < 0.20 on llama.cpp) die here without ever
        // paying the O(|fp|) exact merge. Pure + deterministic (fixed constants); recall bound at the top.
        if( cloneSketchMatches( candSig_.data() + std::size_t( ia ) * kSketchHashes, candSig_.data() + std::size_t( ib ) * kSketchHashes ) < kSketchMinMatches )
        {
            ++w.sketchRejects;
            return true;
        }
#endif
        const Type3Cand& ca = cands_[ia];
        const Type3Cand& cb = cands_[ib];
        // (b) fingerprint Jaccard — lexical lower bound on similarity, both fp sets sorted → merge count. Behind the
        // de-dup, so it runs once per distinct length-band-surviving pair, not once per recurrence.
        ++w.jaccardMerges;
        std::size_t inter = 0;
        for( std::size_t i = 0, j = 0; i < ca.fp.size() && j < cb.fp.size(); )
        {
            if( ca.fp[i] == cb.fp[j] ) { ++inter; ++i; ++j; }
            else if( ca.fp[i] < cb.fp[j] ) { ++i; }
            else
            {
                ++j;
            }
        }
        const std::size_t uni = ca.fp.size() + cb.fp.size() - inter;
        if( uni == 0 || float( inter ) / float( uni ) < kType3MinFpJaccard )
        {
            return true;
        }
        // (c) the expensive compare: LCS over token sequences, each a view of its first kType3MaxTokensForLcs (T3-LCS).
        if( w.shared != nullptr && w.shared->fetch_add( 1, std::memory_order_relaxed ) >= maxPairs_ )
        {
            w.stopped = true;   // a comparable pair past the cap: every schedule has one, so every schedule rejects the walk
            return false;
        }
        ++w.compared;
        ++w.lcsRuns;
        const std::size_t den = lcsTokens( ia ).size() + lcsTokens( ib ).size();
        const float       sim = similarityOf( ia, ib, w );
        if( den == 0 || sim < kType3MinSimilarity || sim >= 1.0f )
        {
            return true; // < 1.0: exact would be Type-1/2
        }
        // member order stable by symbol id (small id first) → deterministic emit.
        w.out.push_back( { { std::min( ca.id, cb.id ), std::max( ca.id, cb.id ) }, std::max( candTokens_[ia], candTokens_[ib] ), std::uint8_t( 3 ), sim } );
        return true;
    }

    // The LCS ratio of (ia, ib): the candidate walk computes and records it; the bucket walk's cap re-run reads the record
    // first (the walk recorded in ascending pair order, so the record is sorted) and computes only a pair it lacks. Under
    // RIPWIRE_LCS_VERIFY the re-run reads nothing back: it checks every pair it compares, so the printed totals are its own.
    float similarityOf( std::uint32_t ia, std::uint32_t ib, WalkState& w )
    {
        const std::uint64_t key = ( std::uint64_t( ia ) << 32 ) | ib;
        if( rerun_ && !verifyLcs_ )
        {
            const auto it = rw::sortutil::lowerBound( lcsKeys_.begin(), lcsKeys_.end(), key );
            if( it != lcsKeys_.end() && *it == key )
            {
                return lcsSims_[ std::size_t( it - lcsKeys_.begin() ) ];
            }
        }
        ++w.lcsComputed;
        const std::span<const std::uint32_t> pa  = lcsTokens( ia );
        const std::span<const std::uint32_t> pb  = lcsTokens( ib );
        const std::size_t                    den = pa.size() + pb.size();
        // below type3LcsNeed the ratio cannot reach kType3MinSimilarity, so the DP may stop early with a smaller value
        const std::size_t need = type3LcsNeed( den );
        if( w.lcsBitsFor != ia )   // the candidate walk meets every partner of ia in a row: one load serves them all
        {
            w.lcsBits.load( pa );
            w.lcsBitsFor = ia;
        }
        const std::size_t lcs = w.lcsBits.lcs( pb, need );
        if( verifyLcs_ )
        {
            w.verify( pa, pb, need, lcs );
        }
        const float       sim = den == 0 ? 0.0f : 2.0f * float( lcs ) / float( den );
        if( !rerun_ )
        {
            ASSUME( w.lcsKeys.empty() || w.lcsKeys.back() < key, "a walk range gates pairs in ascending (ia, ib)" );
            w.lcsKeys.push_back( key );
            w.lcsSims.push_back( sim );
        }
        return sim;
    }

    // One contiguous ia range of the candidate walk, into its own state. Stops early once the shared
    // counter has gone PAST the cap (some range found a comparable pair with no slot left): the result is then
    // discarded for the bucket walk anyway, so the range owes no further gating, and its LCS record stays
    // valid. A counter AT the cap says nothing yet, so it stops no range: this one may have no pair left.
    void walkRange( std::uint32_t iaBegin, std::uint32_t iaEnd, WalkState& w )
    {
        std::vector<std::uint32_t> partners;
        std::vector<std::uint32_t> stamp( cands_.size(), 0 );   // stamp[ib] == ia + 1: ib is already in ia's list
        for( std::uint32_t ia = iaBegin; ia < iaEnd; ++ia )
        {
            if( w.shared->load( std::memory_order_relaxed ) > maxPairs_ )
            {
                w.stopped = true;
                return;
            }
            partners.clear();
            for( const std::uint64_t g : cands_[ia].fp )
            {
                const auto it = buckets_.find( g );   // every gram of every candidate was bucketed
                if( it == buckets_.end() || !usableBucket( it->second ) )
                {
                    continue;
                }
                for( auto p = rw::sortutil::upperBound( it->second.begin(), it->second.end(), ia ); p != it->second.end(); ++p )
                {
                    ++w.rawPairVisits;
                    if( stamp[ *p ] != ia + 1 && inLengthBand( ia, *p ) )
                    {
                        stamp[ *p ] = ia + 1;
                        partners.push_back( *p );
                    }
                }
            }
            w.partnersPeak = std::max<std::uint64_t>( w.partnersPeak, partners.size() );
            std::sort( partners.begin(), partners.end() );
            for( const std::uint32_t ib : partners )
            {
                if( !gatePair( ia, ib, w ) )
                {
                    return;
                }
            }
        }
    }

    // How many workers the candidate walk runs on: the house pool rule (poolworkers.h choosePoolWorkers, with the gates
    // qdfilewalk.h workersFor applies). One below kType3ParallelMinCands. Else one under a --max-memory / RIPWIRE_MAX_MEMORY
    // below the default limit or under OS memory pressure; else min( cores, kType3MaxWalkWorkers, n / 8, the workers the pool's
    // room pays for: poolBudget, the less of what is left under the hard line and what the OS can hand out now ). RIPWIRE_TYPE3_WORKERS=N (1..64) pins min( N, n / 8 ) past the ceiling and the memory
    // gates, so a determinism gate can diff a one-worker and a many-worker run. A value that is no pin (empty, not a
    // whole number, past 64) pins nothing: it is refused with one stderr line naming it and the walk is sized as if
    // the knob were unset, ceiling and memory gates included (poolPinFromEnv) — a typo must not fan the walk out
    // past 8 or past a memory limit the run was given.
    static std::size_t walkWorkers( std::size_t n )
    {
        if( n < kType3ParallelMinCands )
        {
            return 1;
        }
        if( const std::optional<unsigned> pin = poolPinFromEnv( "RIPWIRE_TYPE3_WORKERS", 64, "sizing the walk by the pool rule" ) )
        {
            return std::min<std::size_t>( *pin, n / 8 );
        }
        const memguard::Limits& limit = memguard::limits();
        if( ( limit.source != memguard::Source::Default && limit.hardBytes < memguard::defaultLimitBytes() ) || os::mem_pressure() >= 2 )
        {
            return 1;
        }
        // a worker holds its range's stamp + partner list (n u32 each) and one LCS scratch set + thread stack (kType3WalkWorkerBytes)
        const std::uint64_t perWorker = std::uint64_t( n ) * 8 + kType3WalkWorkerBytes;
        return choosePoolWorkers( std::max( std::thread::hardware_concurrency(), 1u ), n / 8, kType3MaxWalkWorkers, poolBudget( PoolLine::Hard ),
                                  [ & ]( std::size_t k ) { return std::uint64_t( k ) * perWorker; } ).workers;
    }

    // One range on one worker, else eight per worker; a forced order (the test seam) takes the most, whatever the host.
    static std::size_t rangeCount( std::size_t n, std::size_t workers ) noexcept
    {
        if( kType3WalkOrder != 0 && n >= kType3ParallelMinCands )
        {
            return std::min( n, kType3MaxWalkWorkers * 8 );
        }
        return workers == 1 ? 1 : std::min( n, workers * 8 );
    }

    // Every range once: on the workers, or (kType3WalkOrder, the test seam) on this thread in a forced order.
    template <typename Fn>
    static void runRanges( std::size_t ranges, std::size_t workers, Fn&& gateRange )
    {
        if constexpr( kType3WalkOrder == 0 )
        {
            rw::parallelFor( ranges, workers, 1, gateRange );
        }
        else
        {
            for( std::size_t i = 0; i < ranges; ++i )
            {
                gateRange( kType3WalkOrder == 1 ? i : ranges - 1 - i );
            }
        }
    }

    // Every range of the candidate walk gated into its own state, in range order; a throw in any range discards the attempt
    // whole and walks one serial range instead, whose own throw, if any, propagates as it always has.
    std::vector<WalkState> gateRanges( std::atomic<std::size_t>& sharedCompared )
    {
        const std::size_t n       = cands_.size();
        const std::size_t workers = walkWorkers( n );
        st_.walkWorkers           = workers;
        // More ranges than workers: early ia carry more partners than late ia, so a worker that finishes a
        // late range claims another instead of idling behind the first range. Ranges merge in ia order
        // whatever order they ran in, so the answer does not depend on the claiming.
        const std::size_t      ranges = rangeCount( n, workers );
        std::vector<WalkState> states( ranges );
        // non-NDEBUG fault switch (test/clonebandcheck.sh W9): the first range to finish throws, once per walk, its state full
        std::atomic<bool>      throwOnce{ rw::faultSwitchOnOnce<FaultType3RangeThrow>( "RIPWIRE_FAULT_TYPE3_RANGE_THROW" ) };
        runRanges( ranges, workers, [ & ]( std::size_t r ) noexcept
        {
            states[r].shared = &sharedCompared;
            try
            {
                walkRange( std::uint32_t( n * r / ranges ), std::uint32_t( n * ( r + 1 ) / ranges ), states[r] );
                if( throwOnce.exchange( false, std::memory_order_relaxed ) )
                {
                    throw std::bad_alloc();
                }
            }
            catch( ... )
            {
                states[r].error = std::current_exception();   // held for the serial fallback below
            }
            states[r].releaseScratch();
        } );
        if( std::any_of( states.begin(), states.end(), []( const WalkState& w ) { return w.error != nullptr; } ) )
        {
            states.assign( 1, WalkState{} );   // no counter has reached st_ yet
            st_.walkRetried = true;
            sharedCompared.store( 0, std::memory_order_relaxed );
            states[0].shared = &sharedCompared;
            walkRange( 0, std::uint32_t( n ), states[0] );
        }
        return states;
    }

    // The ranges' LCS records, concatenated in range order: the serial walk's ascending record (see the class comment).
    void mergeLcsRecord( const std::vector<WalkState>& states )
    {
        std::size_t recordSize = 0;
        for( const WalkState& w : states )
        {
            recordSize += w.lcsKeys.size();
        }
        lcsKeys_.clear();
        lcsSims_.clear();
        lcsKeys_.reserve( recordSize );
        lcsSims_.reserve( recordSize );
        for( const WalkState& w : states )
        {
            lcsKeys_.insert( lcsKeys_.end(), w.lcsKeys.begin(), w.lcsKeys.end() );
            lcsSims_.insert( lcsSims_.end(), w.lcsSims.begin(), w.lcsSims.end() );
        }
        ASSUME( std::is_sorted( lcsKeys_.begin(), lcsKeys_.end() ), "the merged LCS record is in ascending pair order" );
    }

    // Accept exactly what the serial walk accepts (see the class comment): no range refused a slot, and either under the
    // cap or at it with the cap-th compared pair the last distinct pair gated (no trailing pair for the serial walk to
    // stop on, so no disclosure either). Reads the merged record: call after mergeLcsRecord.
    bool walkAccepted( const std::vector<WalkState>& states ) const
    {
        std::size_t   totalCompared = 0;
        std::uint64_t lastDistinct  = 0;
        for( const WalkState& w : states )
        {
            if( w.stopped )
            {
                return false;
            }
            totalCompared += w.compared;
            lastDistinct = std::max( lastDistinct, w.lastDistinctKey );
        }
        const bool atCapEdge = totalCompared == maxPairs_ && maxPairs_ > 0 && !lcsKeys_.empty() && lcsKeys_.back() == lastDistinct;
        return totalCompared < maxPairs_ || atCapEdge;
    }

    // The candidate walk (see the class comment); false = the cap bites and the bucket walk must answer. partnersPeak and
    // lcsComputed (neither a parity counter) land in st_ either way; every other counter only from an accepted walk.
    bool walkByCandidate()
    {
        std::atomic<std::size_t> sharedCompared{ 0 };
        std::vector<WalkState>   states = gateRanges( sharedCompared );
        for( const WalkState& w : states )
        {
            st_.partnersPeak = std::max( st_.partnersPeak, w.partnersPeak );
            st_.lcsComputed += w.lcsComputed;
        }
        mergeLcsRecord( states );
        if( !walkAccepted( states ) )
        {
            return false;
        }
        for( WalkState& w : states )
        {
            w.addCountersTo( st_ );
            out_.insert( out_.end(), std::make_move_iterator( w.out.begin() ), std::make_move_iterator( w.out.end() ) );
        }
        return true;
    }

    // The bucket walk: every usable bucket's a < b pairs in bucket order, de-duplicated through `pairSeen` (pure
    // membership; the walk is insertion-ordered, so the kept/dropped split on a cap-hitting corpus is deterministic).
    void walkByBucket()
    {
        WalkState                               w;
        HashMap<std::uint64_t, std::uint8_t>    pairSeen;
        const auto                              mergeCounters = [ & ]()
        {
            w.addCountersTo( st_ );
            st_.lcsComputed += w.lcsComputed;
            out_ = std::move( w.out );
        };
        for( const auto& [g, idxs] : buckets_ )
        {
            (void)g;
            if( !usableBucket( idxs ) )
            {
                continue;
            }
            for( std::size_t a = 0; a < idxs.size(); ++a )
            {
                for( std::size_t b = a + 1; b < idxs.size(); ++b )
                {
                    const std::uint32_t ia = idxs[a], ib = idxs[b];   // ia < ib: the bucket is in candidate order
                    ++w.rawPairVisits;
                    if( !inLengthBand( ia, ib ) || !pairSeen.emplace( ( std::uint64_t( ia ) << 32 ) | ib, std::uint8_t( 1 ) ).second )
                    {
                        continue;
                    }
                    if( !gatePair( ia, ib, w ) )
                    {
                        DISCLOSE( st_, Type3Stats::DisclosureWhy::PairCapHit, "clones: Type-3 pair cap hit — first N compared (both-gate-surviving) near-misses kept, rest skipped" );
                        mergeCounters();
                        return;
                    }
                }
            }
        }
        mergeCounters();
    }

    const std::vector<Type3Cand>&     cands_;
    const std::vector<std::uint32_t>& candTokens_;   // SoA token counts (the length band's only read)
    const std::vector<std::uint8_t>&  candSig_;      // SoA minhash bytes, kSketchHashes per candidate
    const Type3Buckets&               buckets_;
    Type3Stats&                       st_;
    std::vector<CloneGroup>           out_;
    // kType3MaxPairs; 0 under the non-NDEBUG fault switch RIPWIRE_FAULT_TYPE3_PAIR_CAP_ZERO (test/qdpassoncecheck.sh P: a capped
    // value, served from the clone record, discloses the cap again), so a fixture reaches the cap a shipped corpus does not
    const std::size_t                 maxPairs_ = rw::faultSwitchOnOnce<FaultType3PairCapZero>( "RIPWIRE_FAULT_TYPE3_PAIR_CAP_ZERO" ) ? 0 : kType3MaxPairs;
    std::vector<std::uint64_t>        lcsKeys_;   // the candidate walk's LCS record: (ia << 32 | ib), ascending
    std::vector<float>                lcsSims_;   // ... and each pair's similarity
    bool                              rerun_ = false;   // the bucket walk is re-running a capped pass: read the record first
    bool                              verifyLcs_ = false;   // RIPWIRE_LCS_VERIFY: check every LCS against the plain DP
};

// Find Type-3 (gapped) clone PAIRS: normalized streams highly similar (LCS-ratio ≥ kType3MinSimilarity) but not
// identical. Each returned group has exactly two members {loId,hiId} with type==3 and the measured similarity.
// Deterministic; bounded (see the header block). Does NOT alter findClones() — callers opt into this pass.
// statsOut (optional): per-pass pair-visit counters for the clonebandcheck gate; never affects the result.
// QD-ENVOY-TIME cost bound: Type-3 passes this process ran, and the pairs they emitted in all. --quality-delta prints both on
// its RIPWIRE_STATS line, and test/qdtype3oncecheck.sh holds the run count to one per call (the pairs are its premise).
// Relaxed: a count read once at the end, never a synchronization point.
inline std::atomic<std::uint32_t> gType3PassRuns{ 0 };
inline std::atomic<std::uint64_t> gType3PassPairs{ 0 };

inline std::vector<CloneGroup> findClonesType3Computed( const IngestResult& ing, int minTokens, Type3Stats* statsOut );

// QD-TYPE3-RECORD (perf/VERB_PERF_AUDIT_1204 L1: the near-miss pass was 42 % of an unchanged-tree --quality-delta on envoy after
// QD-PASS-ONCE). The near-miss pairs are a function of the same inputs the exact pass's VERB-FS record already keys (src/verbfs.h part 2):
// the candidate bodies cloneInputDigest covers (the same predicate, cloneCandidates), the threshold, and the bytes of every file the
// pass reads, each through readCloneSourceFile, which the read log lists. So the pairs ride that record under their own digest (the
// exact pass's, mixed with a salt: an entry of one pass is never the other's), served only while every read file still carries its
// stored signature; anything else computes exactly as before and offers its result. A caller that asks for the pass's statistics
// (--clones) or its self-check (RIPWIRE_LCS_VERIFY) always computes. RIPWIRE_NO_VERBFS=1 is the kill switch (no record armed).
// type3_runs / type3_pairs (the quality-passes stats line) count the value a call OBTAINED, computed or served; the `[verbfs] clones`
// line beside it says which.
inline constexpr std::uint64_t kType3DigestSalt = 0x5433'5f50'4149'5253ull;   // "SRIAP_3T"
inline constexpr std::uint64_t kType3CapHitSalt = 0x5433'5f50'4143'4150ull;   // "PACAP_3T": the pairs of a run whose cap fired

inline std::vector<CloneGroup> findClonesType3( const IngestResult& ing, int minTokens, Type3Stats* statsOut = nullptr )
{
    const verbfs::Seams& seam = verbfs::seams();
    if( statsOut != nullptr || seam.cloneServe == nullptr || seam.cloneKeep == nullptr || std::getenv( "RIPWIRE_LCS_VERIFY" ) != nullptr )
    {
        return findClonesType3Computed( ing, minTokens, statsOut );
    }
    const std::uint64_t digest = hashutil::hashMix( clonepass::cloneInputDigest( ing, minTokens ) ^ kType3DigestSalt );
    // A value computed with the pair cap fired is a FLOOR and its run disclosed that; it is kept under its own digest, so a
    // served copy discloses it again (the cap's degrade line, never on stdout) instead of passing a floor off as complete.
    const std::uint64_t capDigest = hashutil::hashMix( digest ^ kType3CapHitSalt );
    Type3Stats          st;
    std::vector<CloneGroup> groups;
    const verbfs::CloneServe served = seam.cloneServe( ing, minTokens, digest, groups );
    if( served.served || seam.cloneServe( ing, minTokens, capDigest, groups ).served )
    {
        if( !served.served )
        {
            DISCLOSE( st, Type3Stats::DisclosureWhy::PairCapHit, "clones: Type-3 pair cap hit — first N compared (both-gate-surviving) near-misses kept, rest skipped" );
        }
        gType3PassRuns.fetch_add( 1, std::memory_order_relaxed );   // a computed value counts itself
        gType3PassPairs.fetch_add( groups.size(), std::memory_order_relaxed );
        return groups;
    }
    std::vector<std::uint32_t> reads;
    {
        const clonepass::CloneReadLog log( reads );
        groups = findClonesType3Computed( ing, minTokens, &st );
    }
    sortutil::sortUnique( reads );
    seam.cloneKeep( ing, minTokens, st.pairCapHit ? capDigest : digest, groups, reads, served.startNs );
    return groups;
}

inline std::vector<CloneGroup> findClonesType3Computed( const IngestResult& ing, int minTokens, Type3Stats* statsOut )
{
    PROFILE_SCOPE_DESCRIBE( "clones: findClonesType3 (near-miss groups, whole corpus)" );
    Type3Stats st;

    // per-file candidate ids: same body-region gate as findClones (real body, function/method).
    const SymbolsByFile byFile = symbolsByFileInIdOrder(
        ing, []( const Symbol& s ) { return ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && s.endByte > s.sigEndByte; } );

    // Candidate = one representative per DISTINCT normalized stream (exact dups are Type-1/2, excluded here).
    // A4-P2: token streams are interned to u32 ids (one repo-wide HashMap) so the LCS DP and the k-gram
    // fingerprints compare/hash scalars, not std::strings. Interning order is process-local and never leaks:
    // ids feed only equality-compares, hashes, and set membership — every emitted field stays name/path/line-based.
    std::vector<Type3Cand>                cands;
    std::vector<std::uint32_t>            candTokens;   // SoA: token count per candidate — the ONLY field the hot
                                                        // length-band check reads (flat u32 array ⇒ cache-resident
                                                        // across the tens of millions of raw pair visits, instead of
                                                        // two random ~80-byte Cand loads per visit)
    std::vector<std::uint8_t>             candSig;      // SoA: kSketchHashes minhash bytes per candidate (Y3 pre-gate)
    HashMap<std::uint64_t, NodeId>        streamSeen;   // stream-hash → first id with that exact stream (dedup)
    HashMap<std::string, std::uint32_t>   interner;     // normalized token text → dense u32 id (order-free semantics)

    std::string bytes;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( byFile[f].empty() )
        {
            continue;
        }
        if( !readCloneSourceFile( ing, f, bytes ) )
        {
            continue; // degrade: an unreadable or empty file just contributes no candidates (never a crash)
        }

        for( NodeId id : byFile[f] )
        {
            const Symbol&            s    = ing.symbols[id];
            std::vector<std::string> raw = normalizeTokens( bytes, s.sigEndByte, s.endByte, s.lang );
            if( int( raw.size() ) < minTokens )
            {
                continue;
            }

            // dedup exact streams: hash the joined token TEXT (byte-identical to the pre-A4-P2 hash); keep only the
            // first id per distinct stream. Done over `raw` so the exact-dedup equivalence classes never shift. Build-local
            // (never stored, only compared for equality), so it takes the standard basis.
            std::uint64_t sh = hashutil::kFnv1aOffset64;
            for( const std::string& t : raw )
            {
                for( const char c : t )
                {
                    sh = hashutil::fnv1aAbsorb( sh, c );
                }
                sh ^= 0x2full;
                sh = hashutil::fnv1aMultiply( sh );
            }
            if( streamSeen.find( sh ) != streamSeen.end() )
            {
                continue; // exact clone of an earlier candidate → skip (Type-1/2)
            }
            streamSeen.emplace( sh, id );

            // k-gram fingerprint set (sorted+unique for Jaccard by merge) — hashed over the token TEXT, exactly as
            // before, so bucketing + Jaccard are unchanged. (Only the LCS below moved to interned u32 ids.)
            std::vector<std::uint64_t> fp = cloneGramFingerprints( raw );

            // intern each token text → dense u32 id: the LCS DP (the O(n·m) hot loop, item 2) then compares scalars
            // instead of std::strings. Interning order is process-local and feeds only equality-compares.
            std::vector<std::uint32_t> toks;
            toks.reserve( raw.size() );
            for( const std::string& t : raw )
            {
                auto it = interner.find( t );
                const std::uint32_t tid = ( it != interner.end() ) ? it->second : interner.emplace( t, std::uint32_t( interner.size() ) ).first->second;
                toks.push_back( tid );
            }
            candTokens.push_back( std::uint32_t( toks.size() ) );
#ifndef CTX_TYPE3_SKETCH_OFF
            candSig.resize( candSig.size() + kSketchHashes );
            cloneSketchSig( fp, candSig.data() + candSig.size() - kSketchHashes );
#endif
            cands.push_back( { id, std::move( toks ), std::move( fp ) } );
        }
    }
    st.candidateCount = cands.size();

    // Bucket candidates by fingerprint hash → candidate indices sharing a k-gram. Only intra-bucket pairs are
    // ever compared, so a pair with ZERO shared k-grams is never touched (the O(N²) escape hatch).
    //
    // N=4, and the census' N=8 OVERSHOOTS — this is the one place in the wave where more inline slots make
    // total memory WORSE, because the payload is concentrated in a handful of huge buckets (max 1 423/2 986)
    // while the COUNT is dominated by tiny ones. Coverage by N over the two census corpora:
    //     N :   1     2     4     8    16          instance bytes: 16 16 24 40 72
    //   here: 48.3  63.6  76.1  84.8  90.8
    //   cr48: 39.9  55.0  68.1  78.6  86.6
    // Marginal coverage per byte is 1.57/1.64 going 2→4 and 0.54/0.66 going 4→8 — a 2.6-2.9x cliff, the
    // knee. Above it the header array grows faster than the heap blocks it saves: at 53 127 buckets, N=8
    // adds 850 KB of inline slots to spare ~225 KB of heap, so total footprint is ~5.1 MB against N=4's
    // ~4.5 MB (std::vector today: ~5.3 MB). N=4 is also exactly the 24 bytes a std::vector header already
    // costs, so the array itself does not grow at all and two thirds of the heap blocks simply stop.
    Type3Buckets buckets;
    for( std::uint32_t ci = 0; ci < cands.size(); ++ci )
    {
        for( std::uint64_t g : cands[ci].fp )
        {
            buckets[g].push_back( ci );
        }
    }

    const bool              verifyLcs = std::getenv( "RIPWIRE_LCS_VERIFY" ) != nullptr;
    std::vector<CloneGroup> out       = Type3PairSearch( cands, candTokens, candSig, buckets, st, verifyLcs ).run();
    if( verifyLcs )
    {
        rw::emitTo( stderr, "ripwire: lcs-verify pairs={} early_exits={} mismatches={}\n", st.lcsVerified, st.lcsVerifyExits, st.lcsVerifyMismatches );
    }
    // Deterministic order: by (first member id, second member id). Similarity is a pure function of the streams,
    // so ties are impossible for a fixed pair; the id sort fully determines the sequence.
    std::sort( out.begin(), out.end(), []( const CloneGroup& p, const CloneGroup& q )
               { return p.members[0] != q.members[0] ? p.members[0] < q.members[0] : p.members[1] < q.members[1]; } );
    st.emittedPairs = out.size();
    gType3PassRuns.fetch_add( 1, std::memory_order_relaxed );
    gType3PassPairs.fetch_add( out.size(), std::memory_order_relaxed );
    if( statsOut )
    {
        *statsOut = st;
    }
    return out;
}


// LAND-809 (building on #809 by @THEjacob1000) — HOW MUCH OF A CLONE a reported group is, in integer percent, for the rows that name it:
//   sim   = 2·LCS/(|a|+|b|), the near matcher's own ratio (findClonesType3), over the WHOLE normalized bodies — the matcher caps each
//           at kType3MaxTokensForLcs for its cost bar, a measure of a few reported groups has none; the least over the group's pairs
//           with its first member (a near group is a pair, so that one pair);
//   cover = LCS/|body|: how much of a member's own body the copy shares, the least over the members (LCS over the larger body), so a
//           200-token body sharing 40 tokens reads 20.
// An exact group (type 2) has one normalized stream: 100 and 100, no file read. Integer arithmetic, floored; a pure function of the
// token streams (interning order never reaches a length). The LCS is exact, not the minhash estimate. {0, 0} = unmeasured: the row
// prints neither number rather than a guess, when a member's body could not be read, its span no longer fits the file read now (the
// file changed since the scan: a clamped span would measure a fragment as the whole body), or it is longer than the matcher's own
// kType3MaxTokensForLcs (the cost bar: the bit-parallel LCS is |a|*|b|/64 word steps per pair, so the bound keeps a reported row as
// cheap as the detector's compare; under it the whole body is measured).
struct CloneMeasure
{
    std::uint8_t simPct   = 0;
    std::uint8_t coverPct = 0;
};
// The tokens a member shares with the first: the LCS for a near group; for a block group (NEARCLONE-BLOCK) its contiguous run
// (cg.tokens), a floor on the LCS, so the same two ratios read it.
inline std::size_t cloneSharedTokens( const CloneGroup& cg, CloneLcsBits& firstMember, const std::vector<std::uint32_t>& other )
{
    return cg.type == 4 ? std::size_t( cg.tokens ) : firstMember.lcs( other );
}
// The group types whose measure reads the bodies: near (3) and block (4); an exact group (2) is 100/100 by definition.
inline constexpr bool cloneTypeReadsBodies( std::uint8_t type ) noexcept { return type == 3 || type == 4; }
inline CloneMeasure measureCloneGroup( const CloneGroup& cg, const IngestResult& ing )
{
    if( !cloneTypeReadsBodies( cg.type ) )
    {
        return { 100, 100 };
    }
    HashMap<std::string, std::uint32_t>     ids;   // token text -> dense id, the LCS's alphabet (CloneLcsBits indexes by id)
    std::vector<std::vector<std::uint32_t>> streams;
    std::string                             bytes;
    for( const NodeId id : cg.members )
    {
        if( id >= ing.symbols.size() || !readCloneSourceFile( ing, ing.symbols[id].fileId, bytes ) )
        {
            return {};
        }
        const Symbol& s = ing.symbols[id];
        if( !VALIDATE( s.sigEndByte <= s.endByte && s.endByte <= bytes.size(), "clone measure: a member's span past the file read now" ) )
        {
            return {};
        }
        std::vector<std::uint32_t>& out = streams.emplace_back();
        for( const std::string& t : normalizeTokens( bytes, s.sigEndByte, s.endByte, s.lang ) )
        {
            out.push_back( ids.emplace( t, std::uint32_t( ids.size() ) ).first->second );
        }
        if( out.empty() || out.size() > kType3MaxTokensForLcs )
        {
            return {};
        }
    }
    CloneMeasure m{ 100, 100 };
    CloneLcsBits lcs;
    lcs.load( streams.front() );
    for( std::size_t k = 1; k < streams.size(); ++k )
    {
        const std::size_t shared = cloneSharedTokens( cg, lcs, streams[k] );
        const std::size_t a = streams.front().size(), b = streams[k].size();
        m.simPct   = std::min( m.simPct, std::uint8_t( 200 * shared / ( a + b ) ) );
        m.coverPct = std::min( m.coverPct, std::uint8_t( 100 * shared / std::max( a, b ) ) );
    }
    return m;
}
// Two measures folded the way a merged row reads them: the least of each; an unmeasured side leaves the whole fold unmeasured.
inline CloneMeasure leastCloneMeasure( CloneMeasure a, CloneMeasure b ) noexcept
{
    if( a.simPct == 0 || b.simPct == 0 )
    {
        return {};
    }
    return { std::min( a.simPct, b.simPct ), std::min( a.coverPct, b.coverPct ) };
}

// ── P0-6: from PAIRS to GROUPS, and the corpus duplication percentage ────────────────────────────────
//
// WHY. The detector's output shape is a lie of omission at the reporting layer. findClones() returns real
// groups, but findClonesType3() returns PAIRS by construction — three functions that are all near-copies of
// each other come out as three rows of two, and a reader counting rows concludes there are three separate
// duplication problems instead of one cluster of three. Union-find over the pair graph recovers the cluster
// (every row gets the id of the component it belongs to), and once components exist the corpus can be
// priced: how much of this codebase is redundant?
//
// THE DEFINITION, because a percentage without one is a number nobody can act on:
//
//   duplicated LOC  = Σ over components of ( Σ member loc − max member loc )
//   total LOC       = Σ loc over every symbol the DETECTOR considered (function/method with a real body)
//   dup_pct         = 100 × duplicated / total
//
// The per-component rule — "all members except the largest one" — is the deliberate choice the brief asks
// to be disclosed. A 3-clone group counts its LOC TWICE, not once and not three times: one instance is the
// code you would keep, the other two are the redundancy. Counting all three would say a corpus that is one
// function copied twice is 100% duplicated, which is not a number anyone can reduce; counting one would
// price a 3-way clone the same as a 2-way. The largest member is the representative (the most conservative
// choice: it minimises the reported redundancy).
//
// A symbol reachable from several clone relations lands in ONE component by construction, so no LOC is
// double-counted and duplicated ≤ total always holds.
//
// FLOOR, not total. The Type-3 pair list is capped upstream (kType3MaxPairs) and the per-file candidate
// walk is prefiltered, so a dropped pair is a component that did not get merged and a percentage that is
// too LOW. When the cap fired (Type3Stats::pairCapHit) every derived count here is a floor, and the emitter
// labels it counts_floor="1" type3_capped="1" — on that run only (2026-09-24; it used to print on every run).
//
// Deterministic: components are numbered by their smallest member id ascending, and members are collected
// by an ascending id sweep — no hash-map iteration reaches the result.
struct CloneGrouping
{
    std::vector<std::uint32_t> gidOfGroup;              // parallel to the caller's flat row stream (type-1/2 rows, then type-3 rows)
    std::uint32_t              componentCount = 0;      // distinct clone clusters (a FLOOR — see above)
    std::uint64_t              duplicatedLoc  = 0;      // redundant physical lines (a FLOOR)
    std::uint64_t              totalLoc       = 0;      // physical lines in the detector's own universe
};

// dup_pct as the emitter prints it: 0.0 when there is nothing to divide (a real zero — "none found").
inline double cloneDuplicationPercent( const CloneGrouping& gp ) noexcept
{
    return gp.totalLoc == 0 ? 0.0 : 100.0 * double( gp.duplicatedLoc ) / double( gp.totalLoc );
}

// `exact` = findClones() output, `gapped` = findClonesType3() output; gidOfGroup comes back in that same
// concatenated order, which is the order --clones emits rows in.
inline CloneGrouping groupClones( const IngestResult& ing, const std::vector<CloneGroup>& exact, const std::vector<CloneGroup>& gapped )
{
    CloneGrouping out;
    out.gidOfGroup.assign( exact.size() + gapped.size(), 0u );

    // The detector's own universe — the SAME predicate findClones/findClonesType3 filter candidates with, so
    // the denominator can never include code the numerator was never allowed to look at.
    for( const Symbol& s : ing.symbols )
    {
        if( ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && s.endByte > s.sigEndByte )
        {
            out.totalLoc += s.loc;
        }
    }

    const std::uint32_t symbolCount = static_cast<std::uint32_t>( ing.symbols.size() );
    if( symbolCount == 0 || out.gidOfGroup.empty() )
    {
        return out;
    }

    // union-find over symbol ids: flat u32 parent array, path-halving find, union-by-smaller-root so the
    // representative of a component is always its smallest member (which is also the numbering key below).
    std::vector<std::uint32_t> parent( symbolCount );
    for( std::uint32_t i = 0; i < symbolCount; ++i )
    {
        parent[i] = i;
    }
    const auto find = [ & ]( std::uint32_t x )
    {
        while( parent[x] != x )
        {
            parent[x] = parent[ parent[x] ];
            x         = parent[x];
        }
        return x;
    };
    const auto unite = [ & ]( std::uint32_t a, std::uint32_t b )
    {
        const std::uint32_t ra = find( a ), rb = find( b );
        if( ra == rb )
        {
            return;
        }
        // smaller root wins ⇒ root == min member id
        if( ra < rb ) { parent[rb] = ra; } else { parent[ra] = rb; }
    };
    const auto uniteGroup = [ & ]( const CloneGroup& gp )
    {
        for( std::size_t m = 1; m < gp.members.size(); ++m )
        {
            if( gp.members[m] < symbolCount && gp.members[0] < symbolCount )
            {
                unite( gp.members[0], gp.members[m] );
            }
        }
    };
    for( const CloneGroup& gp : exact )
    {
        uniteGroup( gp );
    }
    for( const CloneGroup& gp : gapped )
    {
        uniteGroup( gp );
    }

    // Number the components that a clone relation actually touched, by smallest member id ascending. An
    // ascending sweep over ids means the numbering is a pure function of the graph, not of iteration order.
    std::vector<std::uint32_t> denseIdOfRoot( symbolCount, UINT32_MAX );
    std::vector<char>          inClone( symbolCount, 0 );
    const auto markGroup = [ & ]( const CloneGroup& gp )
    {
        for( NodeId id : gp.members )
        {
            if( id < symbolCount )
            {
                inClone[id] = 1;
            }
        }
    };
    for( const CloneGroup& gp : exact )
    {
        markGroup( gp );
    }
    for( const CloneGroup& gp : gapped )
    {
        markGroup( gp );
    }

    std::vector<std::uint64_t> sumLocOfDense, maxLocOfDense;
    for( std::uint32_t id = 0; id < symbolCount; ++id )
    {
        if( !inClone[id] )
        {
            continue;
        }
        const std::uint32_t root = find( id );
        if( denseIdOfRoot[root] == UINT32_MAX )
        {
            denseIdOfRoot[root] = static_cast<std::uint32_t>( sumLocOfDense.size() );
            sumLocOfDense.push_back( 0 );
            maxLocOfDense.push_back( 0 );
        }
        const std::uint32_t dense = denseIdOfRoot[root];
        const std::uint64_t loc   = ing.symbols[id].loc;
        sumLocOfDense[dense] += loc;
        maxLocOfDense[dense] = std::max( maxLocOfDense[dense], loc );
    }
    out.componentCount = static_cast<std::uint32_t>( sumLocOfDense.size() );
    for( std::size_t d = 0; d < sumLocOfDense.size(); ++d )
    {
        out.duplicatedLoc += sumLocOfDense[d] - maxLocOfDense[d];   // every copy but the representative
    }

    // Finally, the per-ROW ids, in the emitter's own row order.
    for( std::size_t i = 0; i < exact.size(); ++i )
    {
        out.gidOfGroup[i] = exact[i].members.empty() ? 0u : denseIdOfRoot[ find( exact[i].members[0] ) ];
    }
    for( std::size_t i = 0; i < gapped.size(); ++i )
    {
        out.gidOfGroup[ exact.size() + i ] = gapped[i].members.empty() ? 0u : denseIdOfRoot[ find( gapped[i].members[0] ) ];
    }
    return out;
}

}   // namespace rw
