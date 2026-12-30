// questionsubject.h — QSUBJECT v1: the ONE reading of what a --for question asks about (TERMINAL-P1 stage 0, card S1).
//
// WHY ONE PLACE. Five readers each took a question's subject their own way: forroute.h rule E2 (the last code-shaped backtick span),
// lexical.h chooseForRanker + subjectanchor.h (the sentence as `name-exact`), fortinyshape.h namedSymbols (its own scan against the top
// rows), forreexport.h reexportTaskNames, and lexical.h parseGraphSubject (the #635 graph forms). On 105 lookup questions (stage 0,
// MEASURED on main 2fd57ecfb) 36 were bound to the right subject; 32 named a symbol the readers did not take (a keyword or a kind word
// beside the name, an import statement, several-definitions wording, a name with no code shape, an extra clause), 8 took the wrong
// verb or symbol. The names themselves resolve: only the sentence reading failed. This header is that reading, in one function, and
// the readers move onto it in card S2 (SUBJECT-ROUTE); until then each of them names this header beside its own rule.
//
// THE RULE (frozen as tmp/orch-1130/terminal-p1/qsubject_v1_frozen.py, sha256 61bbfccf…, before its held-out split was read; this
// file transcribes it and adds nothing):
//   A. CANDIDATES. Backtick spans, normalised by the span forms of kLangFacts (langfacts.h: declaration keywords as a kind hint,
//      import statements as the imported names with the module as their scope, Go's `(*pkg.T).M` receiver form, `@x` / `#[x]`
//      annotations; `name(args)` and `name<T>` read as the name); then double-quoted literals, path tokens (a `/` or a known source
//      extension: a scope, never the subject), and bare code-shaped words (`_`, `::`, `.`, `#` or a lower/digit-to-upper step).
//   B. ROLE, from the text. A candidate after "as opposed to / rather than / instead of / unlike / not (the)" is a negative. The
//      subject is the first candidate after the first class cue ("where is/are/does/do", "who calls / callers of / which … calls",
//      "if I change / signature of / safe to …", "never called / dead code / unused", "produced / raised"), else the last one
//      before it, else the only one, else the last; an import-form name wins on a where-defined question when it is repeated as a
//      plain span or is the only imported name. "the `A` interface's `m` method": owner A, subject m. A path within 48 characters
//      after the subject is its scope. "for each / every copy / for A and for B / all definitions …" sets multi. With no name: a
//      quoted literal, a file scope or a name glob is the subject, each of its own type; otherwise nothing binds.
//   C. INDEX. A symbol subject binds only when the existing resolver binds its selector (graph.h resolveAllByNameQualified: `Owner.name`
//      or the name), else the M1 pick for a spelling refused over several fitting definitions (forgraphverb.h narrowRefusedSpelling).
//      A file subject binds only when the index holds a file whose path contains it. Literals and globs are read as written.
// MEASURED (stage 0, text level, the subject's leaf in the question author's key): held-out lookups 24 right / 3 wrong / 0 missed of
// 27 that name a symbol (89 %, Wilson lower bound 72 %); today's rule E on the same questions 19 / 2 / 6.
//
// REPORT-ONLY (card S1). The answer prints what bound as root attributes defined in its own legend (subject=, subject_type=,
// subject_multi=); nothing routes, ranks or pages by it, and with the switch off (RIPWIRE_QSUBJECT=0 / --qsubject=off) every byte is
// as before. Gate: test/questionsubjectcheck.sh.
//
// TRANSCRIPTION LIMITS. Python's `re` reads str as code points; this file reads bytes. Every length and window the rule counts in
// characters (the 24-character look-back, the 48-character scope reach, the {1,40} / {0,60} runs, the 3-character literal floor) is
// counted in UTF-8 code points here, and \w / \b take forroute.h's reading of a non-ASCII byte. Lowercasing is ASCII only. A quoted
// literal's TEXT is copied from the question, not from the frozen file's scan buffer (whose backtick spans are blanked): which literal
// binds, and where, is the frozen rule's; only its printed words differ when it quotes a backtick span.
#pragma once

#include <algorithm>
#include <ranges>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "forgraphverb.h"            // narrowRefusedSpelling, GraphSubjectForm — stage C's fallback for a refused spelling
#include "forroute.h"                // detail::isWordAt / isBoundary (Python's \w and \b), detail::forEachBacktickSpan
#include "graph.h"                   // resolveAllByNameQualified, filePathContainsRootRel — stage C
#include "infra/namesplit.h"         // trimTrailing — the trailing-whitespace cut without npos + 1
#include "langfacts.h"               // kLangFacts: the per-language span forms
#include "lexical.h"                 // routeLower — the ASCII-lowered question
#include "questionsubjectswitch.h"   // questionSubjectOn
#include "serialize.h"               // escapeXml — the attribute values
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

namespace rw::qsubject
{

// What a question's subject is, when one binds.
enum class SubjectType : std::uint8_t
{
    None,
    Symbol,    // a definition the index resolves (text = its selector)
    Literal,   // a quoted string, or a backticked text that names no identifier
    File,      // a file the question is scoped to ("functions in grid.c … never called")
    Glob,      // a name pattern (`cmd_*_exec`)
};

// Stages A + B: what the question's TEXT says, before the index is asked. Empty strings: not read.
struct TextSubject
{
    std::string              primary;     // the subject's name as normalised (`Owner.m`, `T.M`, `name`), "" when no name is the subject
    std::string              kind;        // a kind hint: a declaration keyword (`struct`), a kind word beside it (`class`), "attr"
    std::string              scope;       // the import module, or a path just after the subject
    std::string              owner;       // "the `A` interface's `m` method" → A
    std::string              literal;     // the first quoted literal, or (no name) a backticked text that names no identifier
    std::string              file;        // no name: the first path the question names
    std::string              glob;        // no name: a backticked name pattern
    std::string_view         cue;         // the first class cue: where-defined | who-calls | radius | dead | literal | ""
    std::string_view         why;         // which step chose (the rule's own labels: first-after-cue, import-sole, rule-E-last, …)
    bool                     viaImport = false;
    bool                     multi     = false;   // the question asks for every definition / copy
    std::size_t              plainCount = 0;      // plain (not imported, negated or scope) name candidates the text holds
    std::vector<std::string> negatives;           // names the question excludes ("as opposed to `X`")
};

// Stage C: what bound in the index, as the answer prints it.
struct BoundSubject
{
    SubjectType type  = SubjectType::None;
    std::string text;            // Symbol: a selector the verbs resolve; Literal / File / Glob: as written
    bool        multi = false;
};

namespace detail
{
using rw::forroute::detail::isBoundary;
using rw::forroute::detail::isWordAt;

// ── the frozen rule's English tables (language-neutral; a language's own spellings are langfacts.h columns) ──
// QSUBJECT v1's KW set is these plus every kLangFacts row's subjectDeclKeywords (the static_assert below pins the union).
inline constexpr std::string_view kEnglishKindKeywords[] = { "method" };
// The frozen KW set, for the pin only (qsubject_v1_frozen.py KW).
inline constexpr std::string_view kFrozenKeywords[] = { "struct", "class", "enum", "union", "trait", "interface", "type", "fn", "def",
                                                        "func", "function", "method", "macro", "const", "static", "namespace", "module",
                                                        "mod", "package", "impl", "typedef", "protocol", "object", "async", "pub",
                                                        "abstract" };
// The kind word just BEFORE a candidate ("the class `X`"); leftmost-starting match wins, so the two-word forms come with their own.
inline constexpr std::string_view kKindWordsBefore[] = { "class", "struct", "enum", "trait", "interface", "function", "method", "macro",
                                                         "type", "decorator", "message class", "utility function" };
// The kind word just AFTER a candidate ("`X` class"), tried in this order.
inline constexpr std::string_view kKindWordsAfter[] = { "class", "struct", "enum", "trait", "interface", "function", "method", "macro",
                                                        "type", "decorator", "command", "option", "environment variable",
                                                        "response header", "message class" };
// The words that make the next candidate a negative ("as opposed to the `X`").
inline constexpr std::string_view kNegationPhrases[] = { "as opposed to", "rather than", "instead of", "unlike", "not" };
inline constexpr std::string_view kArticles[]        = { "the", "a", "an" };
// The source extensions a path token may end with (EXT).
inline constexpr std::string_view kPathExtensions[] = { "c", "h", "cc", "cpp", "cxx", "hpp", "hh", "py", "pyi", "ts", "tsx", "js", "jsx",
                                                        "mjs", "cjs", "rs", "go", "rb", "java", "kt", "cs", "swift", "m", "mm", "sh",
                                                        "toml", "json", "yml", "yaml", "md", "proto" };

// Every frozen keyword is spelled by some row or by the English table, and every row's word is a frozen one: the union IS v1's KW.
[[nodiscard]] constexpr bool keywordUnionIsFrozen() noexcept
{
    const auto inRows = [ ]( std::string_view w )
    {
        return std::ranges::any_of( kLangFacts, [ & ]( const LangFacts& r ) { return std::ranges::contains( r.subjectDeclKeywords, w ); } )
               || std::ranges::contains( kEnglishKindKeywords, w );
    };
    const bool rowsFrozen = std::ranges::all_of( kLangFacts, [ ]( const LangFacts& r )
                                                 { return std::ranges::all_of( r.subjectDeclKeywords, [ ]( std::string_view w ) { return std::ranges::contains( kFrozenKeywords, w ); } ); } );
    return rowsFrozen && std::ranges::all_of( kFrozenKeywords, inRows );
}
static_assert( keywordUnionIsFrozen(), "QSUBJECT v1: the declaration keywords of kLangFacts plus kEnglishKindKeywords must be exactly the frozen KW set" );

// The span forms some row reads (the binder applies the union: a question does not say its language).
template <class Pred>
[[nodiscard]] constexpr bool anyRow( Pred pred ) noexcept
{
    return std::ranges::any_of( kLangFacts, pred );
}
inline constexpr bool kReadsPythonFrom  = anyRow( []( const LangFacts& r ) { return r.subjectImportForm == SubjectImportForm::PythonFrom; } );
inline constexpr bool kReadsEsNamed     = anyRow( []( const LangFacts& r ) { return r.subjectImportForm == SubjectImportForm::EsNamed; } );
inline constexpr bool kReadsRustUse     = anyRow( []( const LangFacts& r ) { return r.subjectImportForm == SubjectImportForm::RustUse; } );
inline constexpr bool kReadsParenRecv   = anyRow( []( const LangFacts& r ) { return r.parenReceiverSpelling; } );
inline constexpr bool kReadsAtSigil     = anyRow( []( const LangFacts& r ) { return r.subjectAttributeForm == SubjectAttributeForm::AtSigil; } );
inline constexpr bool kReadsHashBracket = anyRow( []( const LangFacts& r ) { return r.subjectAttributeForm == SubjectAttributeForm::HashBracket; } );
static_assert( kReadsPythonFrom && kReadsEsNamed && kReadsRustUse && kReadsParenRecv && kReadsAtSigil && kReadsHashBracket,
               "QSUBJECT v1 reads all six span forms: some kLangFacts row must spell each" );

[[nodiscard]] inline bool isDeclKeyword( std::string_view lowered ) noexcept
{
    return std::ranges::contains( kEnglishKindKeywords, lowered )
           || std::ranges::any_of( kLangFacts, [ & ]( const LangFacts& r ) { return std::ranges::contains( r.subjectDeclKeywords, lowered ); } );
}

// ── characters ──
// Python's \s on ASCII: the six whitespace bytes, one set for every test, trim and skip below.
inline constexpr std::string_view kSpaceBytes = " \t\n\r\f\v";
[[nodiscard]] constexpr bool isSpace( char c ) noexcept { return c != '\0' && kSpaceBytes.find( c ) != std::string_view::npos; }
[[nodiscard]] constexpr bool isSegHead( char c ) noexcept { return strkern::isAsciiAlpha( c ) || c == '_' || c == '$'; }
[[nodiscard]] inline bool isWordOrDollar( std::string_view s, std::size_t i ) noexcept { return s[ i ] == '$' || isWordAt( s, i ); }
[[nodiscard]] constexpr bool isContinuation( char c ) noexcept { return ( static_cast<unsigned char>( c ) & 0xC0u ) == 0x80u; }
// Code points in s[a, b).
[[nodiscard]] inline std::size_t codePoints( std::string_view s, std::size_t a, std::size_t b ) noexcept
{
    return std::size_t( std::ranges::count_if( s.substr( a, b - a ), [ ]( char c ) { return !isContinuation( c ); } ) );
}
// The byte offset `n` code points before `at` (0 when there are fewer).
[[nodiscard]] inline std::size_t codePointsBack( std::string_view s, std::size_t at, std::size_t n ) noexcept
{
    while( at > 0 && n > 0 )
    {
        --at;
        if( !isContinuation( s[ at ] ) )
        {
            --n;
        }
    }
    return at;
}
// The byte offset `n` code points after `at` (the end when there are fewer).
[[nodiscard]] inline std::size_t codePointsAhead( std::string_view s, std::size_t at, std::size_t n ) noexcept
{
    while( at < s.size() && n > 0 )
    {
        ++at;
        while( at < s.size() && isContinuation( s[ at ] ) )
        {
            ++at;
        }
        --n;
    }
    return at;
}
[[nodiscard]] inline std::string_view trimChars( std::string_view s, std::string_view chars ) noexcept
{
    const std::size_t a = s.find_first_not_of( chars );
    if( a == std::string_view::npos )
    {
        return {};
    }
    return s.substr( a, s.find_last_not_of( chars ) - a + 1 );
}
[[nodiscard]] inline std::string_view trimSpaces( std::string_view s ) noexcept { return trimChars( s, kSpaceBytes ); }
// The end of the whitespace run starting at `i`.
[[nodiscard]] inline std::size_t skipSpaces( std::string_view s, std::size_t i ) noexcept { return std::min( s.find_first_not_of( kSpaceBytes, i ), s.size() ); }

// ── identifier paths ──
// SEG = [A-Za-z_$][\w$]* at `i`: its end, or npos.
[[nodiscard]] inline std::size_t segEnd( std::string_view s, std::size_t i ) noexcept
{
    if( i >= s.size() || !isSegHead( s[ i ] ) )
    {
        return std::string_view::npos;
    }
    const auto rest = std::views::iota( i + 1, s.size() );
    const auto stop = std::ranges::find_if_not( rest, [ s ]( std::size_t k ) { return isWordOrDollar( s, k ); } );
    return stop == rest.end() ? s.size() : *stop;
}
// IDPATH = SEG ((::|.|#|->) SEG)* at `i`, greedy: its end, or npos.
[[nodiscard]] inline std::size_t idPathEnd( std::string_view s, std::size_t i ) noexcept
{
    std::size_t end = segEnd( s, i );
    while( end != std::string_view::npos && end < s.size() )
    {
        const std::size_t sep  = s.substr( end, 2 ) == "::" || s.substr( end, 2 ) == "->" ? 2 : ( s[ end ] == '.' || s[ end ] == '#' ) ? 1 : 0;
        const std::size_t next = sep == 0 ? std::string_view::npos : segEnd( s, end + sep );
        if( next == std::string_view::npos )
        {
            break;
        }
        end = next;
    }
    return end;
}
[[nodiscard]] inline bool isIdPath( std::string_view s ) noexcept { return !s.empty() && idPathEnd( s, 0 ) == s.size(); }
[[nodiscard]] inline bool isSeg( std::string_view s ) noexcept { return !s.empty() && segEnd( s, 0 ) == s.size(); }
// `[\w.]` / `[\w:]` runs.
[[nodiscard]] inline std::size_t wordRunEnd( std::string_view s, std::size_t i, char extra ) noexcept
{
    while( i < s.size() && ( s[ i ] == extra || isWordAt( s, i ) ) )
    {
        ++i;
    }
    return i;
}

// is_path: a `/` with no space, `@` head or `'`, or a known source extension at the end.
[[nodiscard]] inline bool endsWithSourceExtension( std::string_view s ) noexcept
{
    return std::ranges::any_of( kPathExtensions, [ & ]( std::string_view ext )
                                { return s.size() > ext.size() && s.ends_with( ext ) && s[ s.size() - ext.size() - 1 ] == '.'; } );
}
[[nodiscard]] inline bool isPathLike( std::string_view s ) noexcept
{
    const bool slashPath = s.find( '/' ) != std::string_view::npos && s.find( ' ' ) == std::string_view::npos && !s.starts_with( '@' )
                        && s.find( '\'' ) == std::string_view::npos;
    return slashPath || endsWithSourceExtension( s );
}
// code_shaped: forroute.h's codeish (`_`, `::`, `.`, `#`, a lower-to-upper step) or a DIGIT-to-upper step (`utf8String`, `md5Sum`):
// QSUBJECT v1's code_shaped reads [a-z0-9][A-Z] where rules.py's codeish reads [a-z][A-Z].
[[nodiscard]] inline bool isCodeShaped( std::string_view s ) noexcept
{
    const auto digitUpper = std::ranges::adjacent_find( s, []( char a, char b ) { return strkern::isAsciiDigit( a ) && strkern::isAsciiUpper( b ); } );
    return rw::forroute::detail::isCodeShaped( s ) || digitUpper != s.end();
}

// ── stage A: one backtick span ──
// A name a span holds. `module` is set on an import-form name (the imported-from module: its scope).
struct SpanName
{
    std::string name;
    std::string kind;
    std::string module;
    bool        imported = false;
};
using SpanNames = std::vector<SpanName>;

// `text` split at `sep`, each piece's part before " as " (an alias), trimmed.
[[nodiscard]] inline std::vector<std::string_view> importedNames( std::string_view text, char sep )
{
    std::vector<std::string_view> out;
    std::size_t                   from = 0;
    for( std::size_t at = text.find( sep ); ; at = text.find( sep, from ) )
    {
        const std::string_view piece = trimSpaces( text.substr( from, at == std::string_view::npos ? std::string_view::npos : at - from ) );
        out.push_back( piece );
        if( at == std::string_view::npos )
        {
            break;
        }
        from = at + 1;
    }
    return out;
}
[[nodiscard]] inline std::string_view beforeAlias( std::string_view n ) noexcept
{
    return trimSpaces( n.substr( 0, n.find( " as " ) ) );
}
// The word `w` at `i` followed by at least one space: the end of that space run, or npos.
[[nodiscard]] inline std::size_t afterWordAndSpaces( std::string_view s, std::size_t i, std::string_view w ) noexcept
{
    if( s.substr( i, w.size() ) != w || i + w.size() >= s.size() || !isSpace( s[ i + w.size() ] ) )
    {
        return std::string_view::npos;
    }
    return skipSpaces( s, i + w.size() );
}

// `from M import a, b as c` → a, b (module M). nullopt: not this form.
[[nodiscard]] inline std::optional<SpanNames> pythonFromImport( std::string_view s )
{
    const std::size_t modAt = afterWordAndSpaces( s, 0, "from" );
    if( modAt == std::string_view::npos )
    {
        return std::nullopt;
    }
    const std::size_t modEnd   = wordRunEnd( s, modAt, '.' );
    const std::size_t importAt = modEnd > modAt && modEnd < s.size() && isSpace( s[ modEnd ] ) ? skipSpaces( s, modEnd ) : std::string_view::npos;
    const std::size_t namesAt  = importAt == std::string_view::npos ? importAt : afterWordAndSpaces( s, importAt, "import" );
    if( namesAt == std::string_view::npos || namesAt >= s.size() )
    {
        return std::nullopt;
    }
    SpanNames out;
    for( const std::string_view piece : importedNames( trimChars( s.substr( namesAt ), "() " ), ',' ) )
    {
        if( const std::string_view n = beforeAlias( piece ); isSeg( n ) )
        {
            out.push_back( { std::string( n ), {}, std::string( s.substr( modAt, modEnd - modAt ) ), true } );
        }
    }
    return out;
}

// `import { a, type b as c } from 'M'` → a, b (module M). nullopt: not this form.
[[nodiscard]] inline std::optional<SpanNames> esNamedImport( std::string_view s )
{
    std::size_t at = afterWordAndSpaces( s, 0, "import" );
    if( at == std::string_view::npos )
    {
        return std::nullopt;
    }
    if( const std::size_t afterType = afterWordAndSpaces( s, at, "type" ); afterType != std::string_view::npos )
    {
        at = afterType;
    }
    const std::size_t close = at < s.size() && s[ at ] == '{' ? s.find( '}', at ) : std::string_view::npos;
    const std::size_t from  = close == std::string_view::npos || close + 1 >= s.size() || !isSpace( s[ close + 1 ] )
                                  ? std::string_view::npos : afterWordAndSpaces( s, skipSpaces( s, close + 1 ), "from" );
    if( from == std::string_view::npos || from >= s.size() || ( s[ from ] != '\'' && s[ from ] != '"' ) )
    {
        return std::nullopt;
    }
    const std::size_t modEnd = s.find_first_of( "'\"", from + 1 );
    const std::size_t modLen = ( modEnd == std::string_view::npos ? s.size() : modEnd ) - from - 1;
    if( modLen == 0 )
    {
        return std::nullopt;
    }
    SpanNames out;
    for( const std::string_view piece : importedNames( s.substr( at + 1, close - at - 1 ), ',' ) )
    {
        if( piece.empty() )
        {
            continue;
        }
        const std::size_t      typeEnd = afterWordAndSpaces( piece, 0, "type" );
        const std::string_view n       = beforeAlias( typeEnd == std::string_view::npos ? piece : piece.substr( typeEnd ) );
        out.push_back( { std::string( n ), {}, std::string( s.substr( from + 1, modLen ) ), true } );
    }
    return out;
}

// `[pub] use a::b::{c, d}` → c, d (module a::b); `use a::b::C` → C (module a::b::C); `use a::*` → no name. nullopt: not this form.
// The path is the SHORTEST run of [\w:] that leaves `::{…}`, `::*` or nothing (the frozen pattern's lazy group).
[[nodiscard]] inline std::optional<SpanNames> rustUse( std::string_view s )
{
    std::size_t at = afterWordAndSpaces( s, 0, "pub" );
    at             = afterWordAndSpaces( s, at == std::string_view::npos ? 0 : at, "use" );
    if( at == std::string_view::npos )
    {
        return std::nullopt;
    }
    const std::string_view rest    = s.substr( at );
    const std::size_t      pathMax = wordRunEnd( rest, 0, ':' );
    for( std::size_t k = 1; k <= pathMax; ++k )
    {
        const std::string_view tail   = rest.substr( k );
        const bool             braces = tail.starts_with( "::{" ) && tail.ends_with( '}' ) && tail.substr( 3, tail.size() - 4 ).find( '}' ) == std::string_view::npos;
        if( !( tail.empty() || tail == "::*" || braces ) )
        {
            continue;
        }
        const std::string module( rest.substr( 0, k ) );
        SpanNames         out;
        if( braces && tail.size() > 4 )
        {
            for( const std::string_view n : importedNames( tail.substr( 3, tail.size() - 4 ), ',' ) )
            {
                if( isSeg( n ) )
                {
                    out.push_back( { std::string( n ), {}, module, true } );
                }
            }
        }
        else if( !s.ends_with( "::*" ) )
        {
            const std::size_t last = module.rfind( "::" );
            out.push_back( { module.substr( last == std::string::npos ? 0 : last + 2 ), {}, module, true } );
        }
        return out;
    }
    return std::nullopt;
}

// Go's `(*pkg.T).M` / `(T).M` → T.M. nullopt: not this form.
[[nodiscard]] inline std::optional<SpanNames> parenReceiver( std::string_view s )
{
    if( !s.starts_with( '(' ) )
    {
        return std::nullopt;
    }
    const std::size_t typeAt  = s.size() > 1 && s[ 1 ] == '*' ? 2 : 1;
    const std::size_t typeEnd = wordRunEnd( s, typeAt, '.' );
    if( typeEnd == typeAt || s.substr( typeEnd, 2 ) != ")." )
    {
        return std::nullopt;
    }
    const std::size_t methodEnd = wordRunEnd( s, typeEnd + 2, '\0' );
    if( methodEnd == typeEnd + 2 )
    {
        return std::nullopt;
    }
    const std::string_view type   = s.substr( typeAt, typeEnd - typeAt );
    const std::size_t      dot    = type.rfind( '.' );
    const std::string      method( s.substr( typeEnd + 2, methodEnd - typeEnd - 2 ) );
    return SpanNames{ { std::string( dot == std::string_view::npos ? type : type.substr( dot + 1 ) ) + "." + method, {}, {}, false } };
}

// `name (args)` / `name<T>!(args)`: the name. Unchanged when the span is not that shape.
[[nodiscard]] inline std::string_view callOrSignatureName( std::string_view s ) noexcept
{
    const std::size_t nameEnd = s.empty() ? std::string_view::npos : idPathEnd( s, 0 );
    const std::size_t paren   = nameEnd == std::string_view::npos ? nameEnd : s.find( '(', nameEnd );
    if( paren == std::string_view::npos || !s.ends_with( ')' ) || s.substr( nameEnd, paren - nameEnd ).find( ')' ) != std::string_view::npos )
    {
        return s;
    }
    // between the name and the paren: \s* (<[^()]*>)? \s* !? \s*
    std::string_view between = trimSpaces( s.substr( nameEnd, paren - nameEnd ) );
    if( between.starts_with( '<' ) )
    {
        const std::size_t gt = between.rfind( '>' );
        if( gt == std::string_view::npos )
        {
            return s;
        }
        between = trimSpaces( between.substr( gt + 1 ) );
    }
    between = trimSpaces( between.starts_with( '!' ) ? between.substr( 1 ) : between );
    return between.empty() ? s.substr( 0, nameEnd ) : s;
}
// A trailing `<…>` (no nested angle brackets) and trailing `!`s removed.
[[nodiscard]] inline std::string_view withoutGenericTail( std::string_view s ) noexcept
{
    const std::size_t lt = s.rfind( '<' );
    if( s.ends_with( '>' ) && lt != std::string_view::npos && s.substr( lt + 1, s.size() - lt - 2 ).find( '>' ) == std::string_view::npos )
    {
        s = s.substr( 0, lt );
    }
    while( s.ends_with( '!' ) )
    {
        s.remove_suffix( 1 );
    }
    return s;
}

// norm_span: the names one backtick span holds (empty when it holds no identifier path: a flag, a literal, an operator).
[[nodiscard]] inline SpanNames spanNames( std::string_view raw )
{
    // s.strip().rstrip(";").strip()
    std::string_view t = trimSpaces( raw );
    while( t.ends_with( ';' ) )
    {
        t.remove_suffix( 1 );
    }
    t = trimSpaces( t );
    // import statements first, on the whole span
    for( const auto form : { &pythonFromImport, &esNamedImport, &rustUse } )
    {
        if( std::optional<SpanNames> names = form( t ) )
        {
            return std::move( *names );
        }
    }
    if( std::optional<SpanNames> recv = parenReceiver( t ) )
    {
        return std::move( *recv );
    }
    // leading declaration keywords: a kind hint (`struct window_pane`, `pub fn parse`)
    std::vector<std::string_view> toks;
    for( std::size_t i = skipSpaces( t, 0 ); i < t.size(); i = skipSpaces( t, i ) )
    {
        const std::size_t e = std::min( t.size(), std::size_t( std::ranges::find_if( t.substr( i ), isSpace ) - t.substr( i ).begin() ) + i );
        toks.push_back( t.substr( i, e - i ) );
        i = e;
    }
    std::string kind;
    std::size_t first = 0;
    while( toks.size() - first >= 2 && isDeclKeyword( rw::routeLower( toks[ first ] ) ) )
    {
        kind = kind.empty() ? rw::routeLower( toks[ first ] ) : kind;
        ++first;
    }
    std::string joined;
    for( std::size_t i = first; i < toks.size(); ++i )
    {
        joined += i > first ? " " : "";
        joined += toks[ i ];
    }
    std::string_view rest = joined;
    // an attribute: `#[derive(...)]` / `#![allow]` → its name
    if( rest.starts_with( "#[" ) || rest.starts_with( "#![" ) )
    {
        const std::size_t at  = rest[ 1 ] == '!' ? 3 : 2;
        const std::size_t end = segEnd( rest, at );
        if( end != std::string_view::npos )
        {
            return { { std::string( rest.substr( at, end - at ) ), "attr", {}, false } };
        }
    }
    while( rest.starts_with( '@' ) )
    {
        rest.remove_prefix( 1 );
    }
    rest = withoutGenericTail( callOrSignatureName( rest ) );
    if( isIdPath( rest ) && !isPathLike( rest ) )
    {
        return { { std::string( rest ), std::move( kind ), {}, false } };
    }
    return {};
}

// ── stage A: the question ──
enum class Role : std::uint8_t
{
    Plain,
    Imported,
    Scope,
    Negative,
};
struct Candidate
{
    std::string name;
    std::string kind;
    std::string module;   // Imported: the module it was imported from
    Role        role = Role::Plain;
    std::size_t pos  = 0;   // byte offsets of the token in the question
    std::size_t end  = 0;
};
struct Literal
{
    std::string text;   // as found in the scan buffer (backtick spans blanked)
    std::size_t pos = 0, end = 0;
    std::size_t textAt = 0;   // where `text` starts, in the question and the scan buffer alike
};

inline void blank( std::string& s, std::size_t pos, std::size_t end )
{
    std::fill( s.begin() + std::ptrdiff_t( pos ), s.begin() + std::ptrdiff_t( end ), ' ' );
}

// Backtick spans: a path is a scope, any other span's names are candidates. Each span is blanked in `text` for the later scans.
inline void collectTickCandidates( std::string_view q, std::string& text, std::vector<Candidate>& out )
{
    rw::forroute::detail::forEachBacktickSpan( q, [ & ]( std::string_view span )
    {
        const std::size_t      pos   = std::size_t( span.data() - q.data() ) - 1;
        const std::size_t      end   = pos + span.size() + 2;
        const std::string_view whole = trimSpaces( span );
        if( isPathLike( whole ) )
        {
            out.push_back( { std::string( whole ), "path", {}, Role::Scope, pos, end } );
        }
        else
        {
            for( SpanName& n : spanNames( span ) )
            {
                out.push_back( { std::move( n.name ), std::move( n.kind ), std::move( n.module ), n.imported ? Role::Imported : Role::Plain, pos, end } );
            }
        }
        blank( text, pos, end );
    } );
}

// "…" / “…” literals of three or more characters, leftmost first; each is blanked in `text`. They are FOUND in `text` (backtick spans
// already blanked, as the frozen rule scans); `textAt` is where each one's text starts, so the reader copies the words from the question
// as asked (readSubject: `"error: `--quiet`"` reports its backticked words, not the blanks; CodeRabbit on #914).
[[nodiscard]] inline std::vector<Literal> collectLiterals( std::string& text )
{
    static constexpr std::string_view kCurlyOpen = "\xE2\x80\x9C", kCurlyClose = "\xE2\x80\x9D";
    std::vector<Literal> out;
    for( std::size_t i = 0; i < text.size(); )
    {
        const bool        straight = text[ i ] == '"';
        const bool        curly    = !straight && std::string_view( text ).substr( i, 3 ) == kCurlyOpen;
        const std::size_t open     = straight ? 1 : 3;
        const std::size_t close    = straight ? text.find_first_of( "\"\n", i + 1 ) : curly ? std::min( text.find( kCurlyClose, i + 3 ), text.find( '\n', i + 3 ) ) : std::string::npos;
        const bool        closes   = close != std::string::npos && ( straight ? text[ close ] == '"' : text[ close ] != '\n' );
        if( ( straight || curly ) && closes && codePoints( text, i + open, close ) >= 3 )
        {
            const std::size_t end = close + ( straight ? 1 : 3 );
            out.push_back( { text.substr( i + open, close - i - open ), i, end, i + open } );
            blank( text, i, end );
            i = end;
            continue;
        }
        ++i;
    }
    return out;
}

// [\w.\-] and [\w\-] path characters; the look-behind set [\w/.\-@'].
[[nodiscard]] inline bool isPathChar( std::string_view s, std::size_t i, bool dot ) noexcept
{
    return ( dot && s[ i ] == '.' ) || s[ i ] == '-' || isWordAt( s, i );
}
// A bare path token at `i`: `a/b/c` (two or more [\w.-] segments) or `name.ext`; its end, or npos.
[[nodiscard]] inline std::size_t barePathEnd( std::string_view s, std::size_t i ) noexcept
{
    std::size_t lastSegEnd = std::string_view::npos, k = i;
    int         segs       = 0;
    while( k < s.size() && isPathChar( s, k, true ) )
    {
        while( k < s.size() && isPathChar( s, k, true ) )
        {
            ++k;
        }
        ++segs;
        if( segs >= 2 )
        {
            lastSegEnd = k;
        }
        if( k + 1 < s.size() && s[ k ] == '/' && isPathChar( s, k + 1, true ) )
        {
            ++k;
            continue;
        }
        break;
    }
    if( lastSegEnd != std::string_view::npos )
    {
        return lastSegEnd;
    }
    std::size_t stem = i;
    while( stem < s.size() && s[ stem ] != '.' && isPathChar( s, stem, false ) )
    {
        ++stem;
    }
    if( stem == i || stem >= s.size() || s[ stem ] != '.' )
    {
        return std::string_view::npos;
    }
    std::size_t ext = stem + 1;
    while( ext < s.size() && isWordAt( s, ext ) )
    {
        ++ext;
    }
    return std::ranges::contains( kPathExtensions, s.substr( stem + 1, ext - stem - 1 ) ) ? ext : std::string_view::npos;
}
inline void collectBarePaths( std::string& text, std::vector<Candidate>& out )
{
    for( std::size_t i = 0; i < text.size(); )
    {
        const bool        behindOk = i == 0 || !( text[ i - 1 ] == '/' || text[ i - 1 ] == '.' || text[ i - 1 ] == '-' || text[ i - 1 ] == '@'
                                                  || text[ i - 1 ] == '\'' || isWordAt( text, i - 1 ) );
        const std::size_t end      = behindOk ? barePathEnd( text, i ) : std::string_view::npos;
        if( end == std::string_view::npos )
        {
            ++i;
            continue;
        }
        out.push_back( { text.substr( i, end - i ), "path", {}, Role::Scope, i, end } );
        std::string& name = out.back().name;
        while( !name.empty() && ( name.back() == '.' || name.back() == ',' ) )
        {
            name.pop_back();
        }
        blank( text, i, end );
        i = end;
    }
}
// Bare code-shaped identifier paths (not "e.g", "i.e", "etc").
inline void collectBareNames( std::string_view text, std::vector<Candidate>& out )
{
    for( std::size_t i = 0; i < text.size(); )
    {
        const bool        behindOk = i == 0 || !isWordOrDollar( text, i - 1 );
        const std::size_t end      = behindOk ? idPathEnd( text, i ) : std::string_view::npos;
        if( end == std::string_view::npos )
        {
            ++i;
            continue;
        }
        const std::string_view w     = text.substr( i, end - i );
        const std::string      lower = rw::routeLower( w );
        const bool abbreviation      = lower == "e.g" || lower == "i.e" || lower == "etc" || lower == "e.g." || lower == "i.e." || lower == "etc.";
        if( isCodeShaped( w ) && !abbreviation )
        {
            out.push_back( { std::string( w ), {}, {}, Role::Plain, i, end } );
        }
        i = end;
    }
}

// ── stage B: roles ──
// NEG: the window before a candidate ends with a negation phrase, whitespace, and an optional article.
[[nodiscard]] inline bool endsWithBoundedWord( std::string_view w, std::string_view word, bool boundedBefore ) noexcept
{
    return w.ends_with( word ) && ( !boundedBefore || isBoundary( w, w.size() - word.size() ) );
}
[[nodiscard]] inline bool negatedBefore( std::string_view low, std::size_t pos )
{
    const std::size_t      from  = codePointsBack( low, pos, 24 );
    const std::string_view w     = low.substr( from, pos - from );
    const auto             phrase = [ ]( std::string_view t )
    {
        const std::string_view head = namesplit::trimTrailing( t, kSpaceBytes );
        if( head.size() == t.size() || head.empty() )
        {
            return false;   // the phrase must be followed by whitespace
        }
        return std::ranges::any_of( kNegationPhrases, [ & ]( std::string_view p ) { return endsWithBoundedWord( head, p, p == "not" ); } );
    };
    if( phrase( w ) )
    {
        return true;
    }
    const std::string_view noTrail = namesplit::trimTrailing( w, kSpaceBytes );
    if( noTrail.size() == w.size() || noTrail.empty() )
    {
        return false;
    }
    return std::ranges::any_of( kArticles, [ & ]( std::string_view a ) { return noTrail.ends_with( a ) && phrase( noTrail.substr( 0, noTrail.size() - a.size() ) ); } );
}
// The kind word around a candidate: just after it ("`X` class"), else just before it ("the class `X`").
[[nodiscard]] inline std::string kindWordAround( std::string_view low, std::size_t pos, std::size_t end )
{
    const std::size_t      aheadEnd = codePointsAhead( low, end, 28 );
    const std::string_view ahead    = low.substr( end, aheadEnd - end );
    const std::size_t      w0       = skipSpaces( ahead, 0 );
    if( w0 > 0 )
    {
        for( const std::string_view k : kKindWordsAfter )
        {
            if( ahead.substr( w0, k.size() ) == k && isBoundary( ahead, w0 + k.size() ) )
            {
                return std::string( k );
            }
        }
    }
    const std::size_t      from   = codePointsBack( low, pos, 24 );
    const std::string_view before = low.substr( from, pos - from );
    const std::string_view head   = namesplit::trimTrailing( before, kSpaceBytes );
    std::string_view       best;
    for( const std::string_view k : kKindWordsBefore )
    {
        if( endsWithBoundedWord( head, k, true ) && k.size() > best.size() )
        {
            best = k;   // the leftmost-starting match is the longest one ending here
        }
    }
    return std::string( best );
}

// ── the class cues: the first match of each pattern, leftmost wins (ties: the earlier cue) ──
struct CueMatch
{
    std::size_t start = std::string_view::npos;
    std::size_t end   = 0;
};
// `word` at `i` with \b before and after: its end, or npos.
[[nodiscard]] inline std::size_t boundedWordAt( std::string_view lq, std::size_t i, std::string_view word ) noexcept
{
    return lq.substr( i, word.size() ) == word && isBoundary( lq, i ) && isBoundary( lq, i + word.size() ) ? i + word.size() : std::string_view::npos;
}
// A sequence of words at `i`, each separated by one or more spaces, \b at both ends: its end, or npos. An empty word is skipped.
[[nodiscard]] inline std::size_t phraseAt( std::string_view lq, std::size_t i, std::initializer_list<std::string_view> words ) noexcept
{
    std::size_t at    = i;
    bool        first = true;
    for( const std::string_view w : words )
    {
        if( !first )
        {
            const std::size_t sp = skipSpaces( lq, at );
            if( sp == at )
            {
                return std::string_view::npos;
            }
            at = sp;
        }
        if( lq.substr( at, w.size() ) != w || ( first && !isBoundary( lq, at ) ) )
        {
            return std::string_view::npos;
        }
        at += w.size();
        first = false;
    }
    return isBoundary( lq, at ) ? at : std::string_view::npos;
}
[[nodiscard]] inline std::size_t firstOf( std::string_view lq, std::size_t i, std::initializer_list<std::initializer_list<std::string_view>> phrases ) noexcept
{
    for( const auto& p : phrases )
    {
        if( const std::size_t e = phraseAt( lq, i, p ); e != std::string_view::npos )
        {
            return e;
        }
    }
    return std::string_view::npos;
}
// \bwhich\b[^?.]{0,60}\bcalls?\b — the LAST call/calls word within 60 characters of "which", the run free of ? and .
[[nodiscard]] inline std::size_t whichCallsAt( std::string_view lq, std::size_t i ) noexcept
{
    const std::size_t afterWhich = boundedWordAt( lq, i, "which" );
    if( afterWhich == std::string_view::npos )
    {
        return afterWhich;
    }
    std::size_t limit = afterWhich;
    for( std::size_t n = 0; n < 60 && limit < lq.size() && lq[ limit ] != '?' && lq[ limit ] != '.'; ++n )
    {
        limit = codePointsAhead( lq, limit, 1 );
    }
    for( std::size_t k = limit + 1; k-- > afterWhich; )
    {
        for( const std::string_view w : { "calls", "call" } )
        {
            if( const std::size_t e = boundedWordAt( lq, k, w ); e != std::string_view::npos )
            {
                return e;
            }
        }
    }
    return std::string_view::npos;
}
// \bif\s+(?:i\s+)?chang\w*: "if i change", "if changing".
[[nodiscard]] inline std::size_t ifChangeAt( std::string_view lq, std::size_t i ) noexcept
{
    std::size_t at = phraseAt( lq, i, { "if" } );
    if( at == std::string_view::npos || at == lq.size() || !isSpace( lq[ at ] ) )
    {
        return std::string_view::npos;
    }
    at = skipSpaces( lq, at );
    if( lq.substr( at, 1 ) == "i" && at + 1 < lq.size() && isSpace( lq[ at + 1 ] ) && lq.substr( skipSpaces( lq, at + 1 ), 5 ) == "chang" )
    {
        at = skipSpaces( lq, at + 1 );
    }
    if( lq.substr( at, 5 ) != "chang" )
    {
        return std::string_view::npos;
    }
    at += 5;
    while( at < lq.size() && isWordAt( lq, at ) )
    {
        ++at;
    }
    return at;
}
// `safe to \w+`.
[[nodiscard]] inline std::size_t safeToAt( std::string_view lq, std::size_t i ) noexcept
{
    std::size_t at = phraseAt( lq, i, { "safe", "to" } );
    if( at == std::string_view::npos || at == lq.size() || !isSpace( lq[ at ] ) )
    {
        return std::string_view::npos;
    }
    at              = skipSpaces( lq, at );
    std::size_t end = at;
    while( end < lq.size() && isWordAt( lq, end ) )
    {
        ++end;
    }
    return end > at ? end : std::string_view::npos;
}

// The end of each cue's match at `i`, or npos (the cue's alternatives in the frozen order).
[[nodiscard]] inline std::size_t whereDefinedAt( std::string_view lq, std::size_t i ) noexcept
{
    return firstOf( lq, i, { { "where", "is" }, { "where", "are" }, { "where", "does" }, { "where", "do" } } );
}
[[nodiscard]] inline std::size_t whoCallsAt( std::string_view lq, std::size_t i ) noexcept
{
    const std::size_t e = firstOf( lq, i, { { "who", "calls" }, { "what", "calls" }, { "what", "actually", "calls" }, { "callers", "of" },
                                            { "caller", "of" }, { "calls", "both" }, { "call", "both" } } );
    return e != std::string_view::npos ? e : whichCallsAt( lq, i );
}
[[nodiscard]] inline std::size_t radiusAt( std::string_view lq, std::size_t i ) noexcept
{
    if( const std::size_t e = ifChangeAt( lq, i ); e != std::string_view::npos )
    {
        return e;
    }
    if( const std::size_t e = firstOf( lq, i, { { "changing" }, { "change", "the" } } ); e != std::string_view::npos )
    {
        return e;
    }
    if( const std::size_t e = safeToAt( lq, i ); e != std::string_view::npos )
    {
        return e;
    }
    return firstOf( lq, i, { { "signature", "of" }, { "layout", "of" }, { "blast", "radius", "of" }, { "if" } } );
}
[[nodiscard]] inline std::size_t deadAt( std::string_view lq, std::size_t i ) noexcept
{
    return firstOf( lq, i, { { "never", "called" }, { "never", "used" }, { "dead", "code" }, { "nothing", "uses" }, { "unused" } } );
}
[[nodiscard]] inline std::size_t literalCueAt( std::string_view lq, std::size_t i ) noexcept
{
    return firstOf( lq, i, { { "find", "every", "place" }, { "produced" }, { "raised" } } );
}

struct Cue
{
    std::string_view name;
    std::size_t      start = std::string_view::npos;
    std::size_t      end   = 0;
};
// The first class cue of the question: the leftmost match over the five cue patterns; a tie goes to the earlier pattern.
[[nodiscard]] inline Cue firstCue( std::string_view lq )
{
    using MatchAt = std::size_t ( * )( std::string_view, std::size_t ) noexcept;
    static constexpr std::pair<std::string_view, MatchAt> kCues[] = { { "where-defined", &whereDefinedAt }, { "who-calls", &whoCallsAt },
                                                                      { "radius", &radiusAt }, { "dead", &deadAt }, { "literal", &literalCueAt } };
    Cue best;
    for( const auto& [ name, matchAt ] : kCues )
    {
        for( std::size_t i = 0; i < lq.size() && i < best.start; ++i )
        {
            if( const std::size_t e = matchAt( lq, i ); e != std::string_view::npos )
            {
                best = { name, i, e };
                break;
            }
        }
    }
    return best;
}

// MULTI: the question asks for every definition or copy.
[[nodiscard]] inline bool pairedForAt( std::string_view lq, std::size_t i, std::string_view lead, std::string_view pair ) noexcept
{
    // \b<lead> [^,.?]{1,40}\b<pair>\b
    if( lq.substr( i, lead.size() ) != lead || !isBoundary( lq, i ) )
    {
        return false;
    }
    const std::size_t runAt = i + lead.size();
    std::size_t       k     = runAt;
    for( std::size_t n = 0; n < 40 && k < lq.size() && lq[ k ] != ',' && lq[ k ] != '.' && lq[ k ] != '?'; ++n )
    {
        k = codePointsAhead( lq, k, 1 );
        if( lq.substr( k, pair.size() ) == pair && isBoundary( lq, k ) && isBoundary( lq, k + pair.size() ) )
        {
            return true;
        }
    }
    return false;
}
[[nodiscard]] inline bool asksMulti( std::string_view lq )
{
    static constexpr std::string_view kPlain[] = { "every copy", "in every place", "every place it" };
    if( std::ranges::any_of( kPlain, [ & ]( std::string_view p ) { return lq.find( p ) != std::string_view::npos; } ) )
    {
        return true;
    }
    for( std::size_t i = 0; i < lq.size(); ++i )
    {
        const bool forEach = lq.substr( i, 8 ) == "for each" && isBoundary( lq, i + 8 );
        const bool bounded = [ & ]
        {
            static constexpr std::string_view kBounded[] = { "all definitions", "all copies", "each definition", "each copy" };
            return isBoundary( lq, i ) && std::ranges::any_of( kBounded, [ & ]( std::string_view p ) { return lq.substr( i, p.size() ) == p; } );
        }();
        if( forEach || bounded || phraseAt( lq, i, { "declared", "and", "where" } ) != std::string_view::npos
            || pairedForAt( lq, i, "for ", "and for" ) || pairedForAt( lq, i, "in the ", "and in the" ) )
        {
            return true;
        }
    }
    return false;
}

inline constexpr std::string_view kOwnerKinds[] = { "class", "interface", "struct", "trait", "type", "object" };
// OWN: the gap between an owner and its member ("'s", "interface's", "class's"), fully matched.
[[nodiscard]] inline bool isOwnerGap( std::string_view gap ) noexcept
{
    std::size_t at = skipSpaces( gap, 0 );
    if( const auto* k = std::ranges::find_if( kOwnerKinds, [ & ]( std::string_view w ) { return gap.substr( at, w.size() ) == w; } ); k != std::end( kOwnerKinds ) )
    {
        at += k->size();
        at += gap.substr( at, 2 ) == "'s" ? 2 : 0;
    }
    else if( gap.substr( at, 2 ) == "'s" )
    {
        at += 2;
    }
    at = skipSpaces( gap, at );
    if( gap.substr( at, 2 ) == "'s" )
    {
        at = skipSpaces( gap, at + 2 );
    }
    return at == gap.size();
}
[[nodiscard]] inline std::string withStraightApostrophes( std::string_view s )
{
    std::string out;
    out.reserve( s.size() );
    for( std::size_t i = 0; i < s.size(); ++i )
    {
        if( s.substr( i, 3 ) == "\xE2\x80\x99" )
        {
            out += '\'';
            i += 2;
            continue;
        }
        out += s[ i ];
    }
    return out;
}
[[nodiscard]] inline std::string_view leafOfDotted( std::string_view n ) noexcept
{
    n = rw::namesplit::afterLast( n, "." );
    return n.substr( n.rfind( "::" ) == std::string_view::npos ? 0 : n.rfind( "::" ) + 2 );
}

// The candidate the rule picks as the subject (an index into `cands`), and why; npos when none.
struct Pick
{
    std::size_t      index = std::string_view::npos;
    std::string_view why;
};
[[nodiscard]] inline Pick pickPrimary( const std::vector<Candidate>& cands, const std::vector<std::size_t>& plain, const std::vector<std::size_t>& imps,
                                       const Cue& cue )
{
    if( !imps.empty() && ( cue.name == "where-defined" || cue.name.empty() ) )
    {
        for( const std::size_t p : plain )
        {
            for( const std::size_t i : imps )
            {
                if( leafOfDotted( cands[ p ].name ) == cands[ i ].name )
                {
                    return { i, "import-name-repeated" };   // the first import of that name (imports are in question order)
                }
            }
        }
        if( imps.size() == 1 )
        {
            return { imps.front(), "import-sole" };
        }
    }
    if( !cue.name.empty() )
    {
        const auto after = std::ranges::find_if( plain, [ & ]( std::size_t p ) { return cands[ p ].pos + 1 >= cue.end; } );
        if( after != plain.end() )
        {
            return { *after, "first-after-cue" };
        }
        if( !plain.empty() )
        {
            return { plain.back(), "last-before-cue" };
        }
    }
    if( !plain.empty() )
    {
        return plain.size() == 1 ? Pick{ plain.front(), "sole" } : Pick{ plain.back(), "rule-E-last" };
    }
    if( !imps.empty() )
    {
        return { imps.front(), "import-first" };
    }
    return {};
}

// No name is the subject: a file scope, a name glob, or a backticked text that names no identifier.
inline void bindWithoutName( std::string_view q, const std::vector<Candidate>& cands, TextSubject& out )
{
    const auto scope = std::ranges::find_if( cands, [ ]( const Candidate& c ) { return c.role == Role::Scope; } );
    if( scope != cands.end() )
    {
        out.file = scope->name;
    }
    rw::forroute::detail::forEachBacktickSpan( q, [ & ]( std::string_view span )
    {
        const bool globShaped = span.find( '*' ) != std::string_view::npos
                             && std::ranges::all_of( span, [ & ]( const char& c ) { return c == '*' || isWordOrDollar( span, std::size_t( &c - span.data() ) ); } );
        if( out.glob.empty() && globShaped )
        {
            out.glob = span;
        }
        if( out.literal.empty() && spanNames( span ).empty() && !isPathLike( trimSpaces( span ) ) && span.find( '*' ) == std::string_view::npos
            && codePoints( span, 0, span.size() ) >= 3 )
        {
            out.literal = span;
        }
    } );
    out.why = !out.file.empty() ? "file-scope" : !out.glob.empty() ? "glob" : !out.literal.empty() ? "literal" : "no-name";
}

// The subject's scope (a path just after it) and owner ("the `A` interface's `m` method" / "`A`'s `m`").
inline void bindScopeAndOwner( std::string_view low, const std::vector<Candidate>& cands, const std::vector<std::size_t>& plain, std::size_t pick,
                               TextSubject& out )
{
    const Candidate& p = cands[ pick ];
    for( const Candidate& c : cands )
    {
        // the cheap tests first: only a reachable scope, while none is taken, pays for the intervening-name scan (CodeRabbit on #914)
        const bool reaches = out.scope.empty() && c.role == Role::Scope && c.pos >= p.end && codePoints( low, p.end, c.pos ) <= 48;
        if( reaches && std::ranges::none_of( plain, [ & ]( std::size_t o ) { return o != pick && p.end <= cands[ o ].pos && cands[ o ].pos < c.pos; } ) )
        {
            out.scope = c.name;
        }
    }
    const auto at = std::ranges::find( plain, pick );
    if( at == plain.end() )
    {
        return;
    }
    const std::size_t i = std::size_t( at - plain.begin() );
    if( i + 1 < plain.size() )
    {
        const Candidate&  next = cands[ plain[ i + 1 ] ];
        const std::string gap  = withStraightApostrophes( low.substr( p.end, next.pos - p.end ) );
        if( codePoints( gap, 0, gap.size() ) <= 22 && gap.find( "'s" ) != std::string::npos && isOwnerGap( gap ) && isSeg( next.name ) )
        {
            out.owner   = p.name;
            out.primary = next.name;
            out.kind    = next.kind;
            return;
        }
    }
    if( i > 0 )
    {
        const Candidate&       prev = cands[ plain[ i - 1 ] ];
        const std::string_view gap  = low.substr( prev.end, p.pos - prev.end );
        if( codePoints( gap, 0, gap.size() ) <= 22 && isOwnerGap( withStraightApostrophes( gap ) ) && p.name.find_first_of( ".:" ) == std::string::npos )
        {
            out.owner = prev.name;
        }
    }
}
} // namespace detail

// Stages A + B: the question's subject as its text says it (no index).
[[nodiscard]] inline TextSubject readSubject( std::string_view q )
{
    using namespace detail;
    std::vector<Candidate> cands;
    std::string            text( q );
    collectTickCandidates( q, text, cands );
    const std::vector<Literal> lits = collectLiterals( text );
    collectBarePaths( text, cands );
    collectBareNames( text, cands );
    std::ranges::stable_sort( cands, {}, &Candidate::pos );

    const std::string low = rw::routeLower( q );
    TextSubject       out;
    for( Candidate& c : cands )
    {
        if( c.role != Role::Scope && negatedBefore( low, c.pos ) )
        {
            c.role = Role::Negative;
            out.negatives.push_back( c.name );
        }
        if( c.role != Role::Scope && c.kind.empty() )
        {
            c.kind = kindWordAround( low, c.pos, c.end );
        }
    }
    std::vector<std::size_t> plain, imps;
    for( std::size_t i = 0; i < cands.size(); ++i )
    {
        if( cands[ i ].role == Role::Plain )
        {
            plain.push_back( i );
        }
        else if( cands[ i ].role == Role::Imported )
        {
            imps.push_back( i );
        }
    }
    const Cue cue = firstCue( low );
    out.cue        = cue.name;
    out.plainCount = plain.size();
    out.multi     = asksMulti( low );
    out.literal   = lits.empty() ? std::string() : std::string( q.substr( lits.front().textAt, lits.front().text.size() ) );   // the question's own words
    const Pick pick = pickPrimary( cands, plain, imps, cue );
    if( pick.index == std::string_view::npos )
    {
        bindWithoutName( q, cands, out );
        out.why = out.why == "no-name" && !lits.empty() ? std::string_view( "literal" ) : out.why;
        return out;
    }
    const Candidate& p = cands[ pick.index ];
    out.why            = pick.why;
    out.primary        = p.name;
    out.kind           = p.kind;
    if( p.role == Role::Imported )
    {
        out.scope     = p.module;
        out.viaImport = true;
    }
    bindScopeAndOwner( low, cands, plain, pick.index, out );
    return out;
}

// Stage C: what binds in the index. A symbol binds when the resolver binds its selector (`Owner.name`, else the name), else the M1
// pick for a spelling refused over several fitting definitions; a file when an indexed path contains it; a literal or a glob as read.
[[nodiscard]] inline BoundSubject bindSubject( const IngestResult& ing, const TextSubject& t )
{
    BoundSubject b{ .multi = t.multi };
    if( !t.primary.empty() )
    {
        const std::string sel = t.owner.empty() ? t.primary : t.owner + "." + t.primary;
        if( !resolveAllByNameQualified( ing, sel ).empty() )
        {
            b.type = SubjectType::Symbol;
            b.text = sel;
        }
        else if( std::optional<std::string> pick = narrowRefusedSpelling( ing, sel, GraphSubjectForm::Common ) )
        {
            b.type = SubjectType::Symbol;
            b.text = std::move( *pick );
        }
        return b;
    }
    if( !t.literal.empty() )
    {
        b.type = SubjectType::Literal;
        b.text = t.literal;
    }
    else if( !t.file.empty() )
    {
        bool indexed = false;
        for( std::uint32_t fileId = 0; fileId < ing.files.size() && !indexed; ++fileId )
        {
            indexed = filePathContainsRootRel( ing, fileId, t.file );
        }
        b.type             = indexed ? SubjectType::File : SubjectType::None;
        b.text             = indexed ? t.file : std::string();
    }
    else if( !t.glob.empty() )
    {
        b.type = SubjectType::Glob;
        b.text = t.glob;
    }
    return b;
}

// ── the report (card S1): root attributes and the clause that defines them ──
// What bound, as attributes of the answer's root: subject= (a symbol's selector, else the literal, file or pattern as written),
// subject_type= when it is not a symbol, subject_multi="1" when the question asks for every definition. Empty: nothing bound.
[[nodiscard]] inline std::string subjectAttrs( const BoundSubject& b )
{
    static constexpr std::string_view kTypeNames[] = { "", "", "literal", "file", "glob" };   // by SubjectType; a symbol states none
    static_assert( std::size( kTypeNames ) == std::size_t( SubjectType::Glob ) + 1, "one name per SubjectType, in enum order" );
    if( b.type == SubjectType::None )
    {
        return {};
    }
    std::vector<char> esc;
    std::string       out = " subject=\"";
    out += rw::escapeXml( b.text, esc );
    out += '"';
    if( const std::string_view type = kTypeNames[ std::size_t( b.type ) ]; !type.empty() )
    {
        out.append( " subject_type=\"" ).append( type ).append( "\"" );
    }
    out += b.multi ? " subject_multi=\"1\"" : "";
    return out;
}

// The clauses that define the attributes, PRESENT-ONLY: subject_type= and subject_multi= are defined only on an answer that prints them.
// `lead` opens each clause in the host legend's own syntax: "; " in a --for legend comment, ". route " in a routed answer's legend,
// which reads element by element (`route warn=1 why=: …`). The routed answer's subject is read the same way; whether the route read it
// depends on the posture (--qsubject=on: card S2) and on what it routed on.
inline constexpr std::string_view kSubjectWhatHead =
    "subject=: what the question asks about, read from its words (a symbol's selector unless subject_type= names another kind); ";
inline constexpr std::string_view kSubjectReportOnly = "report-only: ";
// S2 (--qsubject=on): the routed answer's verb= was chosen on the subject (forroute.h decideWithSubject).
inline constexpr std::string_view kSubjectReadByRoute = "the route read it: verb= is on it";
inline constexpr std::string_view kSubjectNotUsedPage  = "nothing was routed, ranked or cut by it";
inline constexpr std::string_view kSubjectNotUsedRoute = "the route did not read it";
inline constexpr std::string_view kSubjectTypeWhat     = "subject_type=literal|file|glob: a quoted text, a file or a name pattern";
inline constexpr std::string_view kSubjectMultiWhat    = "subject_multi=1: it asks for every definition";

// `routeRead`: a routed answer whose verb= the subject chose (card S2); else the report-only clause.
[[nodiscard]] inline std::string subjectClause( const BoundSubject& b, bool routed, bool routeRead = false )
{
    const std::string_view lead = routed ? ". route " : "; ";
    std::string            out;
    out.append( lead ).append( kSubjectWhatHead );
    if( routed && routeRead )
    {
        out.append( kSubjectReadByRoute );
    }
    else
    {
        out.append( kSubjectReportOnly ).append( routed ? kSubjectNotUsedRoute : kSubjectNotUsedPage );
    }
    if( b.type != SubjectType::Symbol )
    {
        out.append( lead ).append( kSubjectTypeWhat );
    }
    if( b.multi )
    {
        out.append( lead ).append( kSubjectMultiWhat );
    }
    return out;
}

// The report for question `q` over the index (stages A, B and C): the attributes and their clause; both empty when nothing bound.
struct SubjectReport
{
    std::string attrs;
    std::string clause;
};
[[nodiscard]] inline SubjectReport subjectReportFor( const IngestResult& ing, std::string_view q, bool routed, bool routeRead = false )
{
    const BoundSubject b = bindSubject( ing, readSubject( q ) );
    if( b.type == SubjectType::None )
    {
        return {};
    }
    return { subjectAttrs( b ), subjectClause( b, routed, routeRead ) };
}

// ── rule M (#933; the rule and its examples are in forroute.h's header): a type and its member in two backtick spans ──
namespace detail
{
enum class PairOrder : std::uint8_t
{
    None,
    TypeFirst,     // "`T` interface's `m`"
    MemberFirst,   // "`m` method of the `T`"
};
// Which of two neighbouring spans is the type, read off every word between them (lowered, straight apostrophes).
[[nodiscard]] inline PairOrder pairOrder( std::string_view gap )
{
    static constexpr std::string_view kMemberWords[] = { "method", "function", "member" };
    std::vector<std::string_view> words;
    rw::namesplit::forEachRunOf( gap, []( std::string_view s, std::size_t i ) { return !strkern::isAsciiSpace( s[ i ] ); },
                                 [ & ]( std::string_view w, std::size_t ) { words.push_back( w ); } );
    std::size_t at   = 0;
    const auto  take = [ & ]( bool hit ) { at += hit ? 1 : 0; return hit; };
    const auto  word = [ & ] { return at < words.size() ? words[ at ] : std::string_view{}; };
    const auto  owns = []( std::string_view w ) { return w == "'s" || ( w.ends_with( "'s" ) && rw::isOneOf( w.substr( 0, w.size() - 2 ), kOwnerKinds ) ); };
    PairOrder   order = PairOrder::None;
    if( take( owns( word() ) ) )
    {
        order = PairOrder::TypeFirst;
        take( rw::isOneOf( word(), kMemberWords ) );
    }
    else
    {
        take( rw::isOneOf( word(), kMemberWords ) );
        order = take( word() == "of" ) ? PairOrder::MemberFirst : PairOrder::None;
        take( word() == "the" );
        take( rw::isOneOf( word(), kOwnerKinds ) );
    }
    return at == words.size() ? order : PairOrder::None;
}
// Every type-member pair the question's text spells, in question order: two neighbouring spans of one name each, joined by a pair's words.
[[nodiscard]] inline std::vector<rw::forroute::TypeMember> memberPairs( std::string_view q )
{
    const std::string                       low = rw::routeLower( q );
    std::vector<rw::forroute::TypeMember>   out;
    std::string                             prev;
    std::size_t                             prevEnd = 0;
    rw::forroute::detail::forEachBacktickSpan( q, [ & ]( std::string_view span )
    {
        const std::size_t pos   = std::size_t( span.data() - q.data() ) - 1;
        const SpanNames   names = spanNames( span );
        std::string       name  = names.size() == 1 && !names.front().imported ? names.front().name : std::string();
        const PairOrder   order = prev.empty() || name.empty() ? PairOrder::None : pairOrder( withStraightApostrophes( low.substr( prevEnd, pos - prevEnd ) ) );
        if( order != PairOrder::None )
        {
            const bool typeFirst = order == PairOrder::TypeFirst;
            out.push_back( { typeFirst ? prev : name, typeFirst ? name : prev } );
        }
        prev    = std::move( name );
        prevEnd = pos + span.size() + 2;
    } );
    return out;
}
} // namespace detail

// The one pair whose first name is a type definition of the index and whose `T.m` the resolver binds. A pair with a name the question
// excludes ("not `Other`'s `match`", "`Router` rather than the `match` method of `Router`") is no subject; two different pairs ("does
// `A`'s `m` call `B`'s `n`") name no ONE member: none.
[[nodiscard]] inline rw::forroute::TypeMember boundMember( const IngestResult& ing, std::string_view q, const std::vector<std::string>& negatives )
{
    rw::forroute::TypeMember bound;
    const auto isType = [ & ]( NodeId id ) { return namespaceCompatible( RefRole::Type, ing.symbols[ id ].kind ); };
    for( const rw::forroute::TypeMember& p : detail::memberPairs( q ) )
    {
        const bool binds = p != bound && !rw::isOneOf( p.type, negatives ) && !rw::isOneOf( p.name, negatives ) && detail::isSeg( p.name )
                        && std::ranges::any_of( resolveAllByNameQualified( ing, p.type ), isType ) && !resolveAllByNameQualified( ing, p.selector() ).empty();
        if( binds && !bound.name.empty() )
        {
            return {};
        }
        if( binds )
        {
            bound = p;
        }
    }
    return bound;
}

// ── card S2 SUBJECT-ROUTE: the subject as the route reads it (forroute.h decideWithSubject) ──
// The bound symbol's selector, narrowed to the file the question scopes it to ("the `parseBody` utility function (src/utils/body.ts)")
// when that spelling binds too: the route's verb then answers for that definition, not every namesake. The cue and whether the name
// came from an import statement ride along; a literal only when no symbol bound. Nothing bound: an empty subject (rule E decides).
[[nodiscard]] inline rw::forroute::QuestionSubject routeSubjectOf( const IngestResult& ing, std::string_view q )
{
    const TextSubject  t = readSubject( q );
    const BoundSubject b = bindSubject( ing, t );
    rw::forroute::QuestionSubject s{ .cue = t.cue, .reexport = t.viaImport, .graphForm = parseGraphSubject( q ).has_value(), .negatives = t.negatives,
                                     .member = boundMember( ing, q, t.negatives ) };
    if( b.type == SubjectType::Symbol )
    {
        s.symbol = b.text;
        // a plain name only: a qualified one (`kvserver.NewReplicaEvalContext`, `Owner.m`) is already placed by its qualifier, and
        // `path:Owner.m` binds a selector the verbs read differently (MEASURED: --uses counted 0 call sites on two of the 105 lookups)
        const bool plainName = t.primary.find_first_of( ".:#" ) == std::string::npos;
        s.qualified          = !plainName || !t.owner.empty();
        if( plainName && !t.viaImport && t.owner.empty() && detail::isPathLike( t.scope ) )
        {
            std::string scoped = t.scope + ":" + t.primary;
            if( !resolveAllByNameQualified( ing, scoped ).empty() )
            {
                s.symbol = std::move( scoped );
            }
            else
            {
                // used in that file, defined elsewhere ("where `sayHello` used in use.ts is defined"): how the name resolves from there
                // is the answer, the --for page's <reexports> chain (reexportcheck T1), not every definition of the name
                s.reexport = true;
            }
        }
    }
    else if( b.type == SubjectType::Literal )
    {
        s.literal = b.text;
    }
    return s;
}

} // namespace rw::qsubject
