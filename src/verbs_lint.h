#pragma once

#include <algorithm>   // std::any_of (H8: findings_capped over the emitted rules)
#include <charconv>    // std::from_chars — parseProfTsv's line column (never std::atoi: undefined past INT_MAX)
#include <system_error> // std::errc — from_chars' result
#include <cstdio>      // stdout / stderr — the two streams the shims below name
#include <format>      // std::format_string — the shims' format contract (see test/printffmtparitycheck.sh)
#include "valuerefs.h"  // VrRender / vrPath — a row's p= spelled as every other verb's
#include "outputceiling.h"   // kOutputCeilingChars — the default page's byte ceiling (CL1)
#include "nextverb.h"   // nextFlag — findings_next='s pasteable spelling (knob-honesty-068)
#include "filter.h"   // isToolOrVendoredPath — the shipped-not-authored path tier --lint's order sorts last (LT1)
#include "infra/emit.h" // rw::emitTo — THE emitter: std::print where the library has <print>, std::format+fputs
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes
#include "infra/namesplit.h"   // namesplit::isIdentChar / isIdentStart — the one identifier-byte pair
                       // where it does not, chosen by feature test and DISCLOSED as emit= on --version. The
                       // pilot conversion used to spell the fallback here; the choice now lives in one header.
#if !defined( RIPWIRE_MAIN_TU )
#error "verbs_lint.h is a SECTION of src/main.cpp's translation unit - include it only from main.cpp (see the verb-family split note there)"
#endif

// The printf-family pilot's two shims, kept by name for the call sites below; the body is the house
// emitter (infra/emit.h), so which of std::print / std::format+fputs actually runs is decided ONCE, there.
template<class... A> inline void lintPrintOut( std::format_string<A...> f, A&&... a )
{
    rw::emitTo( stdout, f, std::forward<A>( a )... );
}
template<class... A> inline void lintPrintErr( std::format_string<A...> f, A&&... a )
{
    rw::emitTo( stderr, f, std::forward<A>( a )... );
}


// verbs_lint.h — the --lint verb family, moved VERBATIM from main.cpp in the 2026-08-29 split: the
// number/lambda/return body-scan primitives, the symbol-level checks, the rule plumbing (catalog,
// selection, tally, dedupe, heat annotations), the SARIF emitter, the --match/--regex query outcomes
// (their only caller is runLint's dispatch block), and runLint itself. Same contract as every
// verbs_*.h: reopens main.cpp's unnamed namespace — one TU, one unnamed namespace, internal linkage
// unchanged, zero new API surface — and the RIPWIRE_MAIN_TU guard makes a second includer a compile
// error instead of an ODR trap.

namespace
{

// Magic-number filtering is semantic, not spelling-based: decimal forms such as 0.0, 1.0f, 2.0 and
// -1 are the same universal control/count idioms as their integer spellings. Base-prefixed literals are
// an explicit syntax allow-list for masks, protocol fields and character encodings; without type/dataflow
// evidence, calling 0x80 a maintenance defect creates much more noise than signal.
bool isUniversalOrAllowlistedNumber( std::string_view spelling ) noexcept
{
    std::string normalized;
    normalized.reserve( spelling.size() );
    for( char c : spelling )
    {
        if( c != '\'' )
        {
            normalized.push_back( c );
        }
    }

    std::string_view valueText = normalized;
    if( !valueText.empty() && ( valueText.front() == '+' || valueText.front() == '-' ) )
    {
        valueText.remove_prefix( 1 );
    }
    constexpr std::string_view kBasePrefixes[] = { "0x", "0X", "0b", "0B" };
    for( std::string_view prefix : kBasePrefixes )
    {
        if( valueText.rfind( prefix, 0 ) == 0 )
        {
            return true;
        }
    }

    while( !normalized.empty() )
    {
        const char suffix = normalized.back();
        if( suffix != 'u' && suffix != 'U' && suffix != 'l' && suffix != 'L' && suffix != 'f' && suffix != 'F' )
        {
            break;
        }
        normalized.pop_back();
    }
    if( normalized.empty() )
    {
        return false;
    }

    double parsed = 0.0;
    const auto [ end, error ] = rw::parseFloating( normalized.data(), normalized.data() + normalized.size(), parsed );
    if( error != std::errc {} || end != normalized.data() + normalized.size() )
    {
        return false;
    }
    return parsed == -2.0 || parsed == -1.0 || parsed == 0.0 || parsed == 1.0 || parsed == 2.0;
}

// A number captured inside a local const/constexpr initializer is named policy, not a magic number. Walk
// only to the current statement/block boundary: a `const` in an earlier statement must not pardon this one.
bool isConstantInitializerNumber( std::string_view src, std::size_t numberByte ) noexcept
{
    if( numberByte > src.size() )
    {
        return false;
    }
    std::size_t statementStart = numberByte;
    while( statementStart > 0 )
    {
        const char c = src[ statementStart - 1 ];
        if( c == ';' || c == '{' || c == '}' )
        {
            break;
        }
        --statementStart;
    }
    const std::string_view head = src.substr( statementStart, numberByte - statementStart );
    const std::size_t      eq   = head.rfind( '=' );
    if( eq == std::string_view::npos || ( eq > 0 && std::strchr( "=!<>+-*/%&|^~", head[ eq - 1 ] ) != nullptr ) )
    {
        return false;
    }
    return rw::darkflags::containsWord( head.substr( 0, eq ), "constexpr" ) || rw::darkflags::containsWord( head.substr( 0, eq ), "const" );
}

// The raw-body return scanner deliberately avoids a second AST pass. A nested lambda body is the one C++
// callable shape an outer function's byte span contains without a separately indexed Symbol; recognise its
// capture list between the previous statement/block boundary and this opening brace.
bool opensLambdaBody( std::string_view src, std::size_t bodyStart, std::size_t braceByte ) noexcept
{
    std::size_t headStart = braceByte;
    while( headStart > bodyStart )
    {
        const char c = src[ headStart - 1 ];
        if( c == ';' || c == '{' || c == '}' )
        {
            break;
        }
        --headStart;
    }
    const std::string_view head  = src.substr( headStart, braceByte - headStart );
    const std::size_t      close = head.rfind( ']' );
    if( close == std::string_view::npos )
    {
        return false;
    }
    const std::size_t open = head.rfind( '[', close );
    if( open == std::string_view::npos )
    {
        return false;
    }
    std::string_view prefix = rw::darkflags::trimView( head.substr( 0, open ) );
    if( prefix.empty() )
    {
        return true; // immediately-invoked `[]{ ... }()`
    }
    if( rw::darkflags::identByte( (unsigned char)prefix.back() ) )
    {
        const std::size_t returnAt = prefix.size() >= 6 ? prefix.size() - 6 : std::string_view::npos;
        return returnAt != std::string_view::npos && prefix.substr( returnAt ) == "return"
            && ( returnAt == 0 || !rw::darkflags::identByte( (unsigned char)prefix[ returnAt - 1 ] ) );
    }
    return prefix.back() != ']' && prefix.back() != ')';   // `flags[i]` / `(array)[i]` are subscripts, not captures
}

// Return the first bare-return line only when this callable also owns a value return. Nested lambda returns
// are outside that contract even though their bytes lie inside the outer function's indexed span.
std::optional<std::uint32_t> inconsistentReturnLine( std::string_view src, std::uint32_t bodyStart, std::uint32_t bodyEnd ) noexcept
{
    bool hasValue = false, hasBare = false;
    std::uint32_t bareLine = 1, currentLine = rw::layout::lineOf( src, bodyStart );
    std::uint32_t braceDepth = 0, lambdaRootDepth = 0;
    bool          sawOuterBrace = false;
    for( std::uint32_t i = bodyStart; i < bodyEnd; )
    {
        const char c = src[i];
        const std::size_t inertEnd = rw::layout::skipInert( src, i );
        if( inertEnd != i )
        {
            const std::size_t scanEnd = std::min<std::size_t>( inertEnd, bodyEnd );
            currentLine += static_cast<std::uint32_t>( std::count( src.begin() + i, src.begin() + scanEnd, '\n' ) );
            i = static_cast<std::uint32_t>( scanEnd );
            continue;
        }
        if( c == '\n' ) { ++currentLine; ++i; continue; }
        if( c == '{' )
        {
            const bool isLambdaRoot = sawOuterBrace && lambdaRootDepth == 0 && opensLambdaBody( src, bodyStart, i );
            ++braceDepth;
            if( isLambdaRoot )
            {
                lambdaRootDepth = braceDepth;
            }
            sawOuterBrace = true;
            ++i;
            continue;
        }
        if( c == '}' )
        {
            if( lambdaRootDepth == braceDepth )
            {
                lambdaRootDepth = 0;
            }
            if( braceDepth > 0 )
            {
                --braceDepth;
            }
            ++i;
            continue;
        }
        if( lambdaRootDepth == 0 && c == 'r' && i + 6 <= bodyEnd
            && src[i+1]=='e' && src[i+2]=='t' && src[i+3]=='u' && src[i+4]=='r' && src[i+5]=='n'
            && ( i + 6 == bodyEnd || !rw::strkern::isAsciiAlnum( src[i+6] ) && src[i+6] != '_' ) )
        {
            std::uint32_t j = i + 6;
            while( j < bodyEnd && ( src[j] == ' ' || src[j] == '\t' ) )
            {
                ++j;
            }
            if( j < bodyEnd && src[j] == ';' )
            {
                hasBare = true;
                bareLine = currentLine;
            }
            else if( j < bodyEnd && src[j] != '}' )
            {
                hasValue = true;
            }
            i = j;
            continue;
        }
        ++i;
    }
    return hasValue && hasBare ? std::optional<std::uint32_t>( bareLine ) : std::nullopt;
}

// Symbol-level lint checks (S6-A), lifted verbatim out of the --lint block so runLint stays under the
// complexity bar. Walks each C-family Function/Method body for large-function / deep-nesting /
// inconsistent-return; returns the findings the caller merges into the combined lint set.
std::vector<rw::AstMatch> lintSymbolLevelChecks( const rw::IngestResult& ing, const std::vector<std::string>* preRead )
{
    using namespace rw;
            // Build per-file byte map (read each file once).
            // preRead: bytes the caller's corpus walk already holds (astQueryGrouped's keptBytesOut). An
            // empty or missing slot falls through to the read below and yields the same bytes, so the two
            // paths cannot disagree; the size guard keeps a vector built for another corpus in bounds.
            std::vector<std::string> fileBytes( ing.files.size() );
            HashSet<std::uint32_t>       fileRead;
            const auto getBytes = [ & ]( std::uint32_t fid ) -> const std::string&
            {
                if( preRead != nullptr && fid < preRead->size() && !( *preRead )[fid].empty() )
                {
                    return ( *preRead )[fid];
                }
                if( fileRead.find( fid ) == fileRead.end() )
                {
                    FILE* fp = std::fopen( diskPath( ing, fid ).c_str(), "rb" );
                    if( fp )
                    {
                        std::fseek( fp, 0, SEEK_END );
                        const long sz = std::ftell( fp );
                        std::fseek( fp, 0, SEEK_SET );
                        if( sz > 0 ) { fileBytes[fid].resize( std::size_t( sz ) ); std::fread( fileBytes[fid].data(), 1, std::size_t( sz ), fp ); }
                        std::fclose( fp );
                    }
                    fileRead.insert( fid );
                }
                return fileBytes[fid];
            };

            // Only check C/C++ functions (SymKind::Function or Method) — the nesting/line checks are
            // most meaningful and least noisy for C-family code. Python/Go/Rust have different idioms.
            // Extension guard: check if the file is a C/C++ source.
            const auto isCFamily = [ & ]( std::uint32_t fid ) -> bool
            {
                const std::string& p = ing.files[fid];
                const std::size_t  d = p.rfind( '.' );
                if( d == std::string::npos )
                {
                    return false;
                }
                const std::string_view ext( p.data() + d );
                return ext == ".c" || ext == ".cpp" || ext == ".cc" || ext == ".cxx"
                    || ext == ".h" || ext == ".hpp" || ext == ".hh" || ext == ".hxx";
            };

            std::vector<AstMatch> symHits;
            for( const Symbol& s : ing.symbols )
            {
                if( s.kind != SymKind::Function && s.kind != SymKind::Method )
                {
                    continue;
                }
                if( s.endByte <= s.sigEndByte )
                {
                    continue; // no body (prototype / abstract)
                }
                if( !isCFamily( s.fileId ) )
                {
                    continue;
                }

                const std::string& src = getBytes( s.fileId );
                if( src.empty() )
                {
                    continue;
                }
                const std::uint32_t bodyA = std::min( s.sigEndByte, std::uint32_t( src.size() ) );
                const std::uint32_t bodyB = std::min( s.endByte,    std::uint32_t( src.size() ) );
                if( bodyB <= bodyA )
                {
                    continue;
                }

                // large-function: count newlines in body span
                {
                    std::uint32_t lines = 0;
                    for( std::uint32_t i = bodyA; i < bodyB; ++i )
                    {
                        if( src[i] == '\n' )
                        {
                            ++lines;
                        }
                    }
                    if( lines > 80 )
                    {
                        AstMatch hit;
                        hit.fileId    = s.fileId;
                        hit.startByte = s.sigStartByte;
                        hit.endByte   = s.endByte;
                        hit.line      = s.line;
                        hit.tag       = "large-function";
                        hit.text      = s.name + " (" + std::to_string( lines ) + " lines)";
                        symHits.push_back( std::move( hit ) );
                    }
                }

                // deep-nesting: track curly-brace depth inside the body, ignoring string/char literals
                // and single-line comments. Report when depth exceeds 4 (the outer body `{` counts as 1).
                {
                    std::uint32_t maxDepth = 0, depth = 0;
                    std::uint32_t deepLine = s.line;
                    std::uint32_t curLine  = s.line;
                    bool          inLineComment = false, inBlockComment = false;
                    char          inString = 0;   // '\0' = not in a string, otherwise the quote char
                    for( std::uint32_t i = bodyA; i < bodyB; ++i )
                    {
                        const char c = src[i];
                        if( c == '\n' ) { ++curLine; inLineComment = false; continue; }
                        if( inLineComment )
                        {
                            continue;
                        }
                        if( inBlockComment )
                        {
                            if( c == '*' && i + 1 < bodyB && src[i + 1] == '/' ) { inBlockComment = false; ++i; }
                            continue;
                        }
                        if( inString != 0 )
                        {
                            if( c == '\\' ) { ++i; continue; }
                            if( c == inString )
                            {
                                inString = 0;
                            }
                            continue;
                        }
                        if( c == '/' && i + 1 < bodyB && src[i + 1] == '/' ) { inLineComment = true; continue; }
                        if( c == '/' && i + 1 < bodyB && src[i + 1] == '*' ) { inBlockComment = true; ++i; continue; }
                        if( c == '"' || c == '\'' ) { inString = c; continue; }
                        if( c == '{' )
                        {
                            ++depth;
                            if( depth > maxDepth ) { maxDepth = depth; deepLine = curLine; }
                        }
                        else if( c == '}' && depth > 0 )
                        {
                            --depth;
                        }
                    }
                    // depth=1 is the outer function body `{` — threshold is >4 meaning depth 5+
                    if( maxDepth > 4 )
                    {
                        AstMatch hit;
                        hit.fileId    = s.fileId;
                        hit.startByte = s.sigStartByte;
                        hit.endByte   = s.endByte;
                        hit.line      = deepLine;
                        hit.tag       = "deep-nesting";
                        hit.text      = s.name + " (max depth " + std::to_string( maxDepth ) + ")";
                        symHits.push_back( std::move( hit ) );
                    }
                }

                // inconsistent-return: the scanner owns the lexical callable-boundary rules; this loop
                // only translates its optional bare-return line into the shared lint finding shape.
                {
                    const std::optional<std::uint32_t> bareReturnLine = inconsistentReturnLine( src, bodyA, bodyB );
                    if( bareReturnLine )
                    {
                        AstMatch hit;
                        hit.fileId    = s.fileId;
                        hit.startByte = s.sigStartByte;
                        hit.endByte   = s.endByte;
                        hit.line      = *bareReturnLine;
                        hit.tag       = "inconsistent-return";
                        hit.text      = s.name + " (bare return in a value-returning function)";
                        symHits.push_back( std::move( hit ) );
                    }
                }
            }   // for each symbol

            // Sort by (file, line) for determinism, then merge into ms.
            std::sort( symHits.begin(), symHits.end(), [ & ]( const AstMatch& x, const AstMatch& y )
                       {
                if( ing.files[x.fileId] != ing.files[y.fileId] ) { return ing.files[x.fileId] < ing.files[y.fileId];
}
                if( x.line != y.line ) { return x.line < y.line;
}
                return x.tag < y.tag; } );
            return symHits;
}

// Unified lint finding shape (built-in tags and user rule ids emit identically). sev is empty for
// built-ins (facts, not severities); user findings carry their declared sev=. Lives at file scope
// (not local to runLint) so dedupeLintFindings below can share it.
struct LintOut { std::uint32_t fileId, startByte, line; std::string rule, sev, text; };

// THE in= lookup of the lint family: the innermost symbol whose span holds a byte of a file — atoms.h's
// OwnerIndex, the same rule the atoms pack applies, bound to the corpus it indexes. Built once per --match /
// --pattern / --lint run; every step that names a row's enclosing symbol reads this one.
struct EnclosingSymbolIndex
{
    const rw::IngestResult&                  ing;
    const rw::atoms::atomdetail::OwnerIndex owners;

    explicit EnclosingSymbolIndex( const rw::IngestResult& ingest ) : ing( ingest ), owners( ingest ) {}

    const rw::Symbol* operator()( std::uint32_t fileId, std::uint32_t byteOffset ) const { return owners.ownerOf( ing, fileId, byteOffset ); }
};

// One <rule> tally row. The built-in and user-rule tally loops in runLint differ ONLY in whether sev=
// is present (nullptr ⇒ omitted, a built-in row) — everything else (capped=, and L7's applicable=) is
// identical branching duplicated twice; this is the one copy. Callers pass already-escaped strings
// (name/sev safety differs: built-in names are compile-time-known, user ids/severities are ex()'d at
// the call site) so this stays a pure formatter with no XML-escaping policy of its own.
//
// wave-4 item 12 (the recorded liability from the six-smalls round, docs/EVALS.md): the DEFAULT PAYLOAD
// byte cap (kLintDefaultPayloadBytes above) keeps a sorted PREFIX of `outs`, so a rule whose findings all
// sort past that prefix loses every <f> locator row while its own count= — computed over the full,
// uncapped `outs` — stays a truthful total. Before this, that rule's tally row was indistinguishable from
// one with real locator rows sitting just below the fold; shown_rows= closes the gap by naming exactly how
// many of THIS rule's rows survived the row/byte window the caller actually gets, unconditionally (never
// omitted, so a fully-capped-away rule reads shown_rows="0" instead of silently locator-less) and always
// <= count (== count on an unpaged, uncapped run, or under an explicit --limit/--offset).
//
// NOUN-PREFIXED, not the bare shown=/capped= pair (src/pageview.h, THE TRUNCATION VOCABULARY rule 1's
// exception): this element's bare `capped=` already carries a DIFFERENT fact — this rule's own raw-capture
// stream hit ITS OWN per-rule match budget, so count= itself is a floor — and rule 3 requires the bit
// paired with shown= to describe the SAME truncation event. Conflating the two under one name would make
// capped="1" mean "match-budget floor" on one row and "row-window cut" on the next, indistinguishably;
// shown_rows=/rows_capped= is its own pair (truncvocabcheck.sh rules 1+3) so the two facts stay legible
// side by side rather than colliding under one bit.
// §L10: `compiled` (default true — every built-in query is checked at compile time by test/lintcheck.sh's
// own fixture sweep, never user text) is false only for a USER rule whose tree-sitter query compiled for
// NO linked grammar at all. Before this, that row was a bare count="0" — byte-identical to a well-formed
// query that legitimately matched nothing, with the ONLY tell being a one-line stderr alert a machine
// reader of stdout never sees. compiled="0" makes the distinction part of the row itself.
void printLintRuleTallyRow( const std::string& name, const std::string* sev, std::uint32_t count, std::uint32_t shown, bool capped, bool applicable,
                            bool compiled = true )
{
    const char* sevPart        = "";
    std::string sevBuf;
    if( sev != nullptr )
    {
        sevBuf   = " sev=\"" + *sev + "\"";
        sevPart  = sevBuf.c_str();
    }
    // capture-audit 2026-09-04 (truncvocabcheck arm (F)): the match-budget floor is rule 4's marker on the
    // count= it floors — count_capped="1" — not a BARE capped="1" with no shown= beside it, which read as
    // rule 3's window bit missing its pair. Same fact, the vocabulary's own spelling for it.
    lintPrintOut( "<rule name=\"{}\"{} count=\"{}\" shown_rows=\"{}\" rows_capped=\"{}\"{}{}{}/>", name, sevPart, count, shown,
                shown < count ? 1u : 0u, capped ? " count_capped=\"1\"" : "", applicable ? "" : " applicable=\"0\"",
                compiled ? "" : " compiled=\"0\"" );
}

// wave-4 item 12: the (count, shown-inside-`lintPage`) pair for ONE rule's rows in the already-sorted
// `outs`. Lifted out of runLint's two per-rule tally loops (built-in and user) for the same reason
// mergeAtomsPack/dedupeLintFindings/lintSymbolLevelChecks above it were — runLint was already the file's
// largest dispatcher, and this is a second full-`outs` scan per rule either way, not new algorithmic
// weight, just a home outside the function whose size this whole file already works to keep down.
// `wantSevEmpty` is the one distinction between the built-in loop (bare rows, sev.empty()) and the user
// loop (every user finding carries sev=); passing it explicitly keeps this one function instead of two.
struct RuleTally { std::uint32_t count = 0, shown = 0; };
RuleTally tallyLintRule( const std::vector<LintOut>& outs, const std::string& ruleId, bool wantSevEmpty, rw::PageWindow lintPage )
{
    RuleTally t;
    for( std::size_t oi = 0; oi < outs.size(); ++oi )
    {
        const LintOut& m = outs[oi];
        if( m.rule == ruleId && m.sev.empty() == wantSevEmpty )
        {
            ++t.count;
            if( oi >= lintPage.begin && oi < lintPage.end )
            {
                ++t.shown;
            }
        }
    }
    return t;
}

// §P0.2: rules whose RAW capture stream spent its whole per-rule budget — their count= is a floor, not
// a total, and must say so (the contract --match already honours with hits_capped="1"). Keyed by
// (name, namespace): a user rule may share a built-in rule's name, and a cap must never leak across
// that boundary — a bare-name lookup painted `capped="1"` onto rules that were never capped (including
// symbol-level built-ins that have no query budget at all). File scope, like LintOut and for the same
// reason: mergeAtomsPack below fills it too.
struct RuleCap { std::string rule; bool isUserRule; };

// knob-honesty-068: THE FLOORED ANSWER'S CONTINUATION. A rule that spent its per-rule budget (count_capped="1") used to be a
// dead end: disclosed as a floor, with no call that counts the rest, because the budget had no flag. findings_next= is that
// call — the floored rules ONLY (by --lint-select, so the re-run spends nothing on rules that were already totals), under a
// 10x budget (lintNextMaxPerRule), keeping --lint-rules=DIR when a user rule floored and --naming-locals when it was on (it
// changes the naming-* counts), and --sarif on a SARIF run (its findingsNext). A re-run that is still floored names its own,
// so the chain ends. `emitted` is the H8
// predicate: a rule the selection dropped never floors this answer, so it never joins the call. "" ⇒ nothing floored.
// Spelled IN FULL whatever its length (nextverb.h: a next= is never dropped or truncated); nextFlag quotes a value a
// shell would split (a rules directory with a space, a user rule id with a quote).
template <class EmittedFn>
std::string lintFindingsNext( const rw::Config& cfg, const std::vector<RuleCap>& saturatedRules, EmittedFn&& emitted, std::size_t spentPerRule )
{
    std::vector<std::string> names;
    names.reserve( saturatedRules.size() );
    for( const RuleCap& rc : saturatedRules )
    {
        if( emitted( rc ) && std::find( names.begin(), names.end(), rc.rule ) == names.end() )
        {
            names.push_back( rc.rule );   // a built-in and a user rule of one name select as one PREFIX
        }
    }
    if( names.empty() )
    {
        return {};
    }
    std::string joined;
    for( const std::string& n : names )
    {
        joined += joined.empty() ? "" : ",";
        joined += n;
    }
    std::string inv;
    if( cfg.lint )
    {
        inv += "--lint";
    }
    if( !cfg.lintRulesDir.empty() )
    {
        inv += inv.empty() ? "" : " ";
        inv += rw::nextFlag( "--lint-rules=", cfg.lintRulesDir );
    }
    if( cfg.namingLocals )
    {
        inv += " --naming-locals";
    }
    inv += " " + rw::nextFlag( "--lint-select=", joined );
    inv += " --lint-max-per-rule=" + std::to_string( rw::lintNextMaxPerRule( spentPerRule, std::size_t( rw::kLintMaxPerRuleMost ) ) );
    if( cfg.sarif )
    {
        inv += " --sarif";   // the SARIF run's findingsNext re-runs in the dialect it was read from (rv-knob-honesty-068 N4)
    }
    inv += crawlScopeFlags( cfg );   // #1202: the floor-lifting re-run reads the same corpus this one did
    ENSURES( !inv.empty() && inv.front() == '-', "a findings_next= is a pasteable flag list (--lint or --lint-rules leads)" );
    return inv;
}

// --with-profile (the SYZYGY advice-mode pairing: static shape × PMU weight — Hundt et al., CGO 2006,
// already cited in fieldaffinity.h): one parsed row of the #PROF_TSV block a RIPWIRE_PROFILE build's
// report emits (profileScope.h::print_tsv — scope, file, line, then whatever data columns that run's
// counter tier armed). File scope like LintOut, for the same reason: runLint consumes it.
struct ProfScopeRow
{
    std::string file;      // basename, exactly as PROFILE_SCOPE's Site::file records it
    int         line = 0;  // the PROFILE_SCOPE site line
    std::string scope;     // description text, or the trimmed function name
    std::vector<std::pair<std::string, std::string>> cols;   // header name → raw cell, calls onward
};

// Parse FILE's #PROF_TSV block. nullopt = unreadable file, no sentinel pair, or a header that is not
// the block's own (scope/file/line first) — the caller REFUSES loudly rather than joining nothing
// silently, because "annotated zero findings" and "read the wrong file" must never look alike.
std::optional<std::vector<ProfScopeRow>> parseProfTsv( const std::string& path )
{
    std::FILE* fp = std::fopen( path.c_str(), "rb" );
    if( fp == nullptr )
    {
        return std::nullopt;
    }
    std::string all;
    char        buf[ 4096 ];
    std::size_t got = 0;
    while( ( got = std::fread( buf, 1, sizeof( buf ), fp ) ) > 0 )
    {
        all.append( buf, got );
    }
    std::fclose( fp );

    const auto splitTabs = []( std::string_view lineText )
    {
        std::vector<std::string> cells;
        std::size_t              from = 0;
        for( ;; )
        {
            const std::size_t tab = lineText.find( '\t', from );
            if( tab == std::string_view::npos )
            {
                cells.emplace_back( lineText.substr( from ) );
                return cells;
            }
            cells.emplace_back( lineText.substr( from, tab - from ) );
            from = tab + 1;
        }
    };

    std::vector<ProfScopeRow> rows;
    std::vector<std::string>      header;
    bool inBlock = false, sawEnd = false;
    std::size_t from = 0;
    while( from <= all.size() )
    {
        const std::size_t    nl       = all.find( '\n', from );
        const std::string_view lineText( all.data() + from, ( nl == std::string::npos ? all.size() : nl ) - from );
        from = ( nl == std::string::npos ) ? all.size() + 1 : nl + 1;
        if( !inBlock )
        {
            if( lineText.rfind( "#PROF_TSV_BEGIN", 0 ) == 0 )
            {
                inBlock = true;
            }
            continue;
        }
        if( lineText.rfind( "#PROF_TSV_END", 0 ) == 0 )
        {
            sawEnd = true;
            break;
        }
        if( header.empty() )
        {
            header = splitTabs( lineText );
            if( header.size() < 4 || header[0] != "scope" || header[1] != "file" || header[2] != "line" )
            {
                return std::nullopt;   // not print_tsv's own header — wrong file, refuse
            }
            continue;
        }
        const std::vector<std::string> cells = splitTabs( lineText );
        if( cells.size() < 4 )
        {
            continue;   // a short row carries nothing joinable; skip it rather than invent columns
        }
        // std::from_chars, not std::atoi: atoi is undefined past INT_MAX, and libc kept the low 32 bits, so a line of
        // 4294967329 read as 33 and joined a finding to a site that is not there. A column that is not wholly a number
        // in range is a row that carries nothing joinable, like the short row above (test/withprofilecheck.sh arm 8).
        int                             parsedLine = 0;
        const std::string&              lineCell   = cells[2];
        const auto [ lineEnd, lineErr ] = std::from_chars( lineCell.data(), lineCell.data() + lineCell.size(), parsedLine );
        if( lineErr != std::errc{} || lineEnd != lineCell.data() + lineCell.size() || parsedLine <= 0 )
        {
            continue;
        }
        ProfScopeRow row;
        row.scope = cells[0];
        row.file  = cells[1];
        row.line  = parsedLine;
        for( std::size_t cellIndex = 3; cellIndex < cells.size() && cellIndex < header.size(); ++cellIndex )
        {
            row.cols.emplace_back( header[cellIndex], cells[cellIndex] );
        }
        rows.push_back( std::move( row ) );
    }
    if( !inBlock || !sawEnd )
    {
        return std::nullopt;
    }
    return rows;
}


// The --with-profile join itself: annotate each finding with the NEAREST-PRECEDING PROFILE_SCOPE site
// inside its own enclosing symbol (same basename, symbol.line <= site.line <= finding.line — scopes
// lead the region they measure, so a later site never annotates an earlier finding). The measured
// columns are whatever counter tier the profiled run armed; an absent column was NOT measured, never
// zero. Returns the per-finding attribute strings (index-aligned with `outs`) plus the root
// heat_joined= attribute — or nullopt AFTER printing the refusal (unreadable FILE, or no #PROF_TSV
// block), so the caller exits 1: "annotated zero findings" and "read the wrong file" never look alike.
template <class EnclosingFn>
std::optional<std::pair<std::vector<std::string>, std::string>>
buildHeatAnnotations( std::string_view withProfile, const rw::IngestResult& ing, const std::vector<LintOut>& outs, EnclosingFn&& enclosing )
{
    using namespace rw;
    const auto profRows = parseProfTsv( std::string( withProfile ) );
    if( !profRows )
    {
        lintPrintErr( "ripwire: --with-profile={}: no readable #PROF_TSV block there — generate one with a "
                            "RIPWIRE_PROFILE build (ripwire <dir> 2>report.txt), or pass that report verbatim\n",
                    withProfile );
        return std::nullopt;
    }
    std::vector<char> esc;
    const auto        ex     = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };
    const auto        baseOf = []( std::string_view p ) -> std::string_view
    {
        const std::size_t slash = p.find_last_of( '/' );
        return slash == std::string_view::npos ? p : p.substr( slash + 1 );
    };
    std::vector<std::string> heatByFinding( outs.size() );
    std::size_t              joined = 0;
    for( std::size_t findingIndex = 0; findingIndex < outs.size(); ++findingIndex )
    {
        const LintOut& m = outs[ findingIndex ];
        const Symbol*  e = enclosing( m.fileId, m.startByte );
        if( e == nullptr )
        {
            continue;
        }
        const std::string_view fileBase = baseOf( ing.files[ m.fileId ] );
        const ProfScopeRow*    best     = nullptr;
        for( const ProfScopeRow& row : *profRows )
        {
            if( row.line <= 0 || fileBase != row.file )
            {
                continue;
            }
            if( std::uint32_t( row.line ) < e->line || std::uint32_t( row.line ) > m.line )
            {
                continue;
            }
            if( best == nullptr || row.line > best->line )
            {
                best = &row;
            }
        }
        if( best == nullptr )
        {
            continue;
        }
        ++joined;
        std::string attrs = " heat_scope=\"" + ex( best->scope ) + "\"";
        for( const auto& [ colName, colValue ] : best->cols )
        {
            std::string attrName;
            for( const char c : colName )
            { // XML-safe attribute name: the TSV's own names are safe, but a hand-edited one must not break well-formedness
                attrName += namesplit::isIdentChar( c ) ? c : '_';
            }
            attrs += " heat_" + attrName + "=\"" + ex( colValue ) + "\"";
        }
        heatByFinding[ findingIndex ] = std::move( attrs );
    }
    return std::make_pair( std::move( heatByFinding ), std::format( " heat_joined=\"{}\"", joined ) );
}

// Fold the atoms-of-confusion pack (src/atoms.h — Gopstein et al., ESEC/FSE 2017) into the built-in
// lint set: its findings, its per-rule floor disclosures, and its rule names for the tally. Three of
// its seven rules are decided by SUBTRACTION ("every update_expression EXCEPT the statement-level and
// for-header ones"), which no tree-sitter query can express, so the pack spends its own astQuery pass
// on a budget far above kLintMaxPerRule — an exclusion stream truncated at 5000 would manufacture
// false positives on this repo alone. kAtomRuleNames is THE list, so the tally cannot drift from what
// ONE parse pass for all four built-in producers, in the order runLint merges them: the [AST] checks it
// was handed, the atoms pack, the cache pack, and the unreachable-code walk. Each of those used to drive
// its OWN corpus pass, and each of those passes re-read and re-parsed every file -- four reads and four
// tree-sitter parses per file to ask four sets of questions about the SAME tree, plus three rounds of
// compiling every spec against every linked grammar. astQueryGrouped walks the corpus once and buckets the
// findings per group; each bucket is then sorted and budget-capped by exactly the code a standalone call
// runs, so the four results are byte-identical to the four passes they replace.
//
// The fourth is not a spec table: unreachable-code is an ORDERED scan of a block's statement siblings
// ("the first non-comment statement after an unconditional exit"), which no tree-sitter pattern can
// express, so it rides the shared walk as an AstWalk group instead (src/ingest.h). What it shares is what
// it was duplicating -- the read, the parse and the newline index -- not the traversal.
// keptBytes receives the corpus text the walk read (astQueryGrouped's keptBytesOut). The two symbol-level
// passes that run after it -- lintSymbolLevelChecks and the naming lens -- each opened the very files this
// walk had just read and closed, one at a time on the main thread, to look at spans of the same text. They
// now read from here and fall back to their own open only for a file the walk skipped.
// knob-honesty-068: the atoms/cache packs collect under an ENGINE budget 20x the per-rule one (kAtomsQueryBudget /
// kCacheQueryBudget = 100000 against kLintMaxPerRule = 5000), because their exclusion and loop-context streams must outrun
// the rows they emit. A raised --lint-max-per-rule keeps that ratio, or a pack row would stay floored by an engine budget
// the flag cannot reach and its findings_next= would promise a total no re-run delivers. At the default this is exactly
// the two constants, so a default run is byte-identical.
inline std::size_t lintPackQueryBudget( std::size_t packDefault, std::size_t maxPerRule ) noexcept
{
    constexpr std::size_t kEngineRatio = 20;
    static_assert( rw::atoms::kAtomsQueryBudget == kEngineRatio * rw::kLintMaxPerRule && rw::cachelint::kCacheQueryBudget == kEngineRatio * rw::kLintMaxPerRule,
                   "lintPackQueryBudget keeps the packs' default engine:per-rule ratio — re-derive kEngineRatio with the constants" );
    // CodeRabbit 5468003465: the flag's ceiling keeps this product, and the 10x continuation's, inside size_t (a 32-bit
    // size_t wrapped at --lint-max-per-rule=300000000); the continuation never names a value the flag refuses.
    static_assert( std::size_t( rw::kLintMaxPerRuleMost ) <= std::numeric_limits<std::size_t>::max() / ( kEngineRatio * 10 ),
                   "--lint-max-per-rule's ceiling keeps the pack budget and its 10x continuation representable" );
    static_assert( rw::lintNextMaxPerRule( std::size_t( rw::kLintMaxPerRuleMost ) / 10 + 1, std::size_t( rw::kLintMaxPerRuleMost ) )
                       == std::size_t( rw::kLintMaxPerRuleMost ),
                   "findings_next= saturates at the flag's own ceiling, never above it" );
    EXPECTS( maxPerRule <= std::size_t( rw::kLintMaxPerRuleMost ), "the per-rule budget is a parsed --lint-max-per-rule (cli.h refuses above its ceiling) or the default" );
    return maxPerRule > packDefault / kEngineRatio ? maxPerRule * kEngineRatio : packDefault;
}

std::vector<std::vector<rw::AstMatch>> builtInLintCaptures( const rw::IngestResult& ing, const std::vector<rw::AstQuerySpec>& checks,
                                                            std::vector<std::string>& keptBytes, std::size_t maxPerRule = rw::kLintMaxPerRule )
{
    PROFILE_SCOPE_DESCRIBE( "lint: astQueryGrouped (built-in + atoms + cache + unreachable)" );
    const std::vector<rw::AstQuerySpec> atomChecks  = rw::atoms::atomsSpecs();
    const std::vector<rw::AstQuerySpec> cacheChecks = rw::cachelint::cacheSpecs();
    return rw::astQueryGrouped( ing, { { &checks,      maxPerRule,                                                       nullptr },
                                       { &atomChecks,  lintPackQueryBudget( rw::atoms::kAtomsQueryBudget, maxPerRule ),     nullptr },
                                       { &cacheChecks, lintPackQueryBudget( rw::cachelint::kCacheQueryBudget, maxPerRule ), nullptr },
                                       { nullptr,      rw::kUnreachableMaxHits,          nullptr, rw::AstWalk::UnreachableCode } },
                                &keptBytes );
}

// the pack can emit. Lifted out of runLint for the same reason lintSymbolLevelChecks was.
void mergeAtomsPack( const rw::IngestResult& ing, std::vector<rw::AstMatch>& ms,
                     std::vector<RuleCap>& saturatedRules, std::vector<std::string>& allRuleNames,
                     std::vector<rw::AstMatch> captures, std::size_t maxPerRule )
{
    const rw::atoms::AtomsRun pack = rw::atoms::atomsOfConfusionFromCaptures( ing, maxPerRule, std::move( captures ),
                                                                              lintPackQueryBudget( rw::atoms::kAtomsQueryBudget, maxPerRule ) );
    for( const rw::AstMatch& hit : pack.findings )      { ms.push_back( hit ); }
    for( const std::string& tag : pack.saturatedTags )  { saturatedRules.push_back( { tag, false } ); }
    for( const std::string_view rule : rw::atoms::kAtomRuleNames ) { allRuleNames.emplace_back( rule ); }
}

// Fold the cache-friendliness pack (src/cachelint.h — the access-pattern half of the locality story;
// the layout half is --field-affinity) into the built-in lint set: its findings, its per-rule floor
// disclosures, and its rule names for the tally. Same shape as mergeAtomsPack for the same reasons.
void mergeCachePack( const rw::IngestResult& ing, std::vector<rw::AstMatch>& ms,
                     std::vector<RuleCap>& saturatedRules, std::vector<std::string>& allRuleNames,
                     std::vector<rw::AstMatch> captures, std::size_t maxPerRule )
{
    const rw::cachelint::CacheRun pack = rw::cachelint::cacheFriendliness( ing, maxPerRule, std::move( captures ),
                                                                           lintPackQueryBudget( rw::cachelint::kCacheQueryBudget, maxPerRule ) );
    for( const rw::AstMatch& hit : pack.findings )      { ms.push_back( hit ); }
    for( const std::string& tag : pack.saturatedTags )  { saturatedRules.push_back( { tag, false } ); }
    for( const std::string_view rule : rw::cachelint::kCacheRuleNames ) { allRuleNames.emplace_back( rule ); }
}

// Fold the identifier-naming lens (src/naminglens.h) into the built-in lint set: its findings go straight
// into ms, and a rule that spent its per-rule budget comes back here to be disclosed as a floor. Its rule
// names are NOT appended — unlike the atoms pack they are spelled in runLint's allRuleNames table, because
// the naming rules are symbol-level built-ins that were declared there before the pack existed. Lifted out
// of runLint for the same reason mergeAtomsPack and lintSymbolLevelChecks were.
void mergeNamingLens( const rw::IngestResult& ing, std::vector<rw::AstMatch>& ms, std::vector<RuleCap>& saturatedRules, bool namingLocals,
                      const std::vector<std::string>* preRead, std::size_t maxPerRule )
{
    for( std::string& namingRule : rw::naminglens::appendNamingFindings( ing, maxPerRule, ms, namingLocals, preRead ) )
    {
        saturatedRules.push_back( { std::move( namingRule ), false } );
    }
}

// --lint-catalog: print the static rule registry (src/lintcatalog.h) and nothing else — needs no
// corpus. Lifted out of runLint for the same reason mergeAtomsPack/mergeNamingLens were: runLint was
// already the file's largest function, and this branch is fully self-contained.
int emitLintCatalog()
{
    std::vector<char> esc;
    const auto        ex = [ & ]( std::string_view s ) -> std::string { return std::string( rw::escapeXml( s, esc ) ); };
    lintPrintOut( "<!-- ripwire lint-catalog: the built-in lint rule registry, one row per rule, in the SAME order the plain lint "
                "run's own tally uses. sev/cat/rationale describe the rule; lang= is the language TOKEN SET (the spelling the "
                "lint-rules loader's own language: field accepts) whose grammar can ever satisfy this rule's query or scan — a "
                "STRUCTURAL ceiling, not which languages happen to be in any one corpus (that disclosure is the lint run's own "
                "applicable=/inert_rules=). since= is the ripwire release the rule first shipped in. -->" );
    lintPrintOut( "<lintcatalog rules=\"{}\">", rw::lintcatalog::kLintCatalog.size() );
    for( const rw::lintcatalog::LintCatalogRow& row : rw::lintcatalog::kLintCatalog )
    {
        lintPrintOut( "<rule name=\"{}\" sev=\"{}\" cat=\"{}\" lang=\"{}\" since=\"{}\">{}</rule>",
                    ex( row.name ), ex( row.severity ), ex( row.category ),
                    ex( rw::lintcatalog::lintCatalogLangList( row.langMask ) ), ex( row.since ),
                    ex( row.rationale ) );
    }
    lintPrintOut( "</lintcatalog>" );
    return 0;
}

// --lint-select=/--lint-ignore=PREFIX[,...]: resolve BOTH into a LintSelection, validating every token
// against the combined rule-name pool (the static catalog ∪ whatever user rule ids --lint-rules=DIR
// just loaded ∪ the family stems) — done HERE, not in validateConfig, because a token can legitimately
// name a user rule id that is only known after --lint-rules=DIR has been read. nullopt ⇒ a refusal
// was already printed to stderr; the caller's job is just to `return 1`. Lifted out of runLint for the
// same reason emitLintCatalog was — this block alone was worth a third of runLint's complexity growth.
std::optional<rw::lintcatalog::LintSelection> resolveLintSelection( const rw::Config& cfg, const std::vector<rw::LintRule>& userRules )
{
    rw::lintcatalog::LintSelection sel;
    if( cfg.lintSelect.empty() && cfg.lintIgnore.empty() )
    {
        return sel;   // inactive — every rule kept, nothing to disclose
    }

    std::vector<std::string_view> pool;
    pool.reserve( rw::lintcatalog::kLintCatalog.size() + userRules.size() + rw::lintcatalog::kLintFamilyStems.size() );
    for( const rw::lintcatalog::LintCatalogRow& row : rw::lintcatalog::kLintCatalog ) { pool.push_back( row.name ); }
    for( const rw::LintRule& r : userRules ) { pool.push_back( r.id ); }
    for( std::string_view stem : rw::lintcatalog::kLintFamilyStems ) { pool.push_back( stem ); }

    const auto resolve = [ & ]( std::string_view raw, std::vector<std::string>& tokens, const char* flagName ) -> bool
    {
        if( !rw::lintcatalog::splitLintPrefixList( raw, tokens ) )
        {
            lintPrintErr( "ripwire: {}: malformed PREFIX list (empty entry) — comma-separate PREFIXes, e.g. {}=cache-,goto\n",
                        flagName, flagName );
            return false;
        }
        for( const std::string& tok : tokens )
        {
            if( tok == "*" )
            {
                continue;   // the reserved "everything" sentinel — never itself a rule-name prefix
            }
            const bool found = std::any_of( pool.begin(), pool.end(),
                                            [ & ]( std::string_view n ) { return rw::lintcatalog::lintPrefixMatches( tok, n ); } );
            if( !found )
            {
                const std::string near = rw::lintcatalog::lintNameNearMiss( pool, tok );
                std::string        msg = "ripwire: " + std::string( flagName ) + ": '" + tok + "' matches no rule or family";
                if( !near.empty() )
                {
                    msg += " (did you mean '" + near + "'?)";
                }
                msg += " — see --lint-catalog for the full registry\n";
                lintPrintErr( "{}", msg );
                return false;
            }
        }
        return true;
    };
    if( !resolve( cfg.lintSelect, sel.selectPrefixes, "--lint-select" ) ) { return std::nullopt; }
    if( !resolve( cfg.lintIgnore, sel.ignorePrefixes, "--lint-ignore" ) ) { return std::nullopt; }
    sel.active = true;

    // selected="K of N" counts actual RULES (built-ins + loaded user rules) — the family stems above
    // exist only to widen the near-miss pool and are never rules themselves.
    for( const rw::lintcatalog::LintCatalogRow& row : rw::lintcatalog::kLintCatalog )
    {
        ++sel.totalCount;
        if( rw::lintcatalog::lintSelectionKeeps( sel, row.name ) ) { ++sel.selectedCount; }
    }
    for( const rw::LintRule& r : userRules )
    {
        ++sel.totalCount;
        if( rw::lintcatalog::lintSelectionKeeps( sel, r.id ) ) { ++sel.selectedCount; }
    }
    return sel;
}

// The corpus' own language mask plus how many of the PRINTED <rule> rows (post --lint-select/-ignore
// filtering — a filtered-out rule was never a row, so it cannot be inert either) are structurally
// inert on it: none of the rule's registered languages (lintcatalog.h) are present at all. Lifted out
// of runLint for the same reason resolveLintSelection was.
struct LintApplicability { std::uint32_t corpusLangs = 0; std::size_t inertRuleCount = 0; };

LintApplicability computeLintApplicability( const rw::IngestResult& ing, bool builtinsRan, const std::vector<std::string>& allRuleNames,
                                            const std::vector<rw::LintRule>& userRules, const rw::lintcatalog::LintSelection& sel )
{
    LintApplicability out;
    out.corpusLangs = rw::lintcatalog::corpusLangMask( ing );
    const auto kept  = [ & ]( std::string_view name ) { return !sel.active || rw::lintcatalog::lintSelectionKeeps( sel, name ); };
    if( builtinsRan )
    {
        for( const std::string& rn : allRuleNames )
        {
            if( !kept( rn ) ) { continue; }
            const rw::lintcatalog::LintCatalogRow* row = rw::lintcatalog::lintCatalogFind( rn );
            if( row != nullptr && ( row->langMask & out.corpusLangs ) == 0 ) { ++out.inertRuleCount; }
        }
    }
    for( const rw::LintRule& r : userRules )
    {
        if( !kept( r.id ) ) { continue; }
        if( ( rw::langBit( r.lang ) & out.corpusLangs ) == 0 ) { ++out.inertRuleCount; }
    }
    return out;
}

// THE emitted order of --lint's rows: (file path, startByte, rule, sev, text) — the TIE-BREAK since LT1 (rankLintRowsByImportance
// below sorts the most important rows first and keeps this order inside each of its groups). sev and text are part of
// the KEY, not decoration. (file, startByte, rule) alone is NOT a total order — one rule can emit two
// findings at the same byte (naming-confusable pairs `rbegin` with both `begin` and `cbegin`, both
// anchored at the symbol's own offset) — and std::sort is unstable, so tied rows came out in whatever
// order the producers happened to have appended them. That made a VISIBLE part of the output depend on
// the order the checks run in rather than on the data: a determinism contract held by accident, and it
// flipped the moment the two built-in packs were merged from one call site instead of two. Everything a
// reader can SEE is now in the key, so rows that still tie are byte-identical and dedupeLintFindings
// collapses them. Lifted out of runLint for the same reason dedupeLintFindings was.
void sortLintRows( const rw::IngestResult& ing, std::vector<LintOut>& outs )
{
    std::sort( outs.begin(), outs.end(), [ & ]( const LintOut& x, const LintOut& y )
    {
        if( ing.files[x.fileId] != ing.files[y.fileId] ) { return ing.files[x.fileId] < ing.files[y.fileId]; }
        if( x.startByte != y.startByte )                 { return x.startByte < y.startByte; }
        if( x.rule != y.rule )                           { return x.rule < y.rule; }
        if( x.sev != y.sev )                             { return x.sev < y.sev; }
        return x.text < y.text;
    } );
}

// LT1 (2026-11-21): THE IMPORTANCE ORDER, applied over sortLintRows' total order by a STABLE sort, so the emitted order is
//   (1) the file's TIER — a shipped-not-authored file (lintShippedFiles below) sorts after every authored one: its findings are
//       its upstream's to fix, not the reader's;
//   (2) the rule's SEVERITY, error > warn > info: the lint catalog's sev for a built-in rule, a user rule's own sev=;
//   (3) the file's CENTRALITY: first the house's path tier (source before a test / bench / fixture file, filter.h pathTierOf —
//       the same down-weight every ranking lens prices), then its place in the map's PageRank file order (filter.h fileRanks
//       over the map's default rank) — a file with no ranked symbol after every ranked one;
//   (4) sortLintRows' (file path, startByte, rule, sev, text), whole, as the tie-break — so the order stays TOTAL.
// WHY: the output ceiling (outputceiling.h) made a default answer a byte-budgeted PREFIX of these rows, so the order decides what
// page 1 shows. MEASURED on GA1 DEV ga-eslint-01 (parent dfc8d95fd, 571 findings, 99 on page 1): path order opened with a
// do-while in Makefile.js and then ten rows of a vendored ponyfill. The path tier inside (3) is MEASURED too (results LT1 §4):
// without it 382 of 1,248 page-1 rows across GA1 DEV's 11 trees were test/fixture rows (bat's page 1 opened on syntax-test
// fixtures, black's on formatter test cases), because raw PageRank ranks such files high. Nothing is dropped: the order is
// total, so --offset pages chain without a gap or a repeat, and --page-bytes=0 prints every row in it. Keys (1)-(3) are
// constant within one file and one rule, so they never split a group dedupeLintFindings would merge.
struct LintRowOrder
{
    std::vector<char>          shipped;   // per file: 1 = shipped, not authored (lintShippedFiles)
    std::vector<char>          testTier;  // per file: 1 = a test / bench / fixture path (filter.h pathTierOf TestOrBench)
    std::vector<std::uint32_t> place;     // per file: 1-based place in the map's PageRank file order; 0 = no ranked symbol
};

// The files nobody here authors, by the house's OWN verdicts — no new heuristic: a tool / vendored / generated path
// (filter.h rw::isToolOrVendoredPath, which already holds the demo/generated table), a minified file
// (--skipped's minified-suspect, ingest.h isMinifiedHealth), and a bundle (filter.h's evidence tier, vendoredBundleFiles).
std::vector<char> lintShippedFiles( const rw::IngestResult& ing )
{
    std::vector<char> shipped = rw::vendoredBundleFiles( ing );
    for( std::uint32_t f = 0; f < shipped.size(); ++f )
    {
        const bool minified = f < ing.fileHealth.size() && rw::isMinifiedHealth( ing.fileHealth[f] );
        shipped[f] = char( shipped[f] != 0 || minified || rw::isToolOrVendoredPath( rw::rootRelPath( ing, f ) ) );
    }
    return shipped;
}

LintRowOrder lintRowOrder( const rw::IngestResult& ing, const rw::Graph& g )
{
    std::vector<char> testTier( ing.files.size(), 0 );
    for( std::uint32_t f = 0; f < testTier.size(); ++f )
    {
        testTier[f] = char( rw::pathTierOf( rw::rootRelPath( ing, f ) ) == rw::PathTier::TestOrBench );
    }
    return LintRowOrder{ .shipped = lintShippedFiles( ing ), .testTier = std::move( testTier ),
                         .place = rw::fileRanks( ing, rw::warmsnap::defaultRank( g ).rank ) };
}

// error 0, warn 1, info 2 (kLintSeverities lists them info-first); 3 for a rule the catalog does not name.
std::uint8_t lintSeverityRank( const LintOut& o ) noexcept
{
    std::string_view sev = o.sev;
    if( sev.empty() )
    {
        const rw::lintcatalog::LintCatalogRow* row = rw::lintcatalog::lintCatalogFind( o.rule );
        sev = row != nullptr ? row->severity : std::string_view();
    }
    const auto at = std::ranges::find( rw::kLintSeverities, sev );
    return at == rw::kLintSeverities.end() ? std::uint8_t( 3 ) : std::uint8_t( rw::kLintSeverities.size() - 1 - std::size_t( at - rw::kLintSeverities.begin() ) );
}

// One row's importance key, packed most-significant first: shipped (1 bit), severity (2 bits), test tier (1 bit), then the
// file's PageRank place (32 bits; 0 = unranked → last). A smaller key is more important.
std::uint64_t lintImportanceKey( const LintRowOrder& order, const LintOut& o ) noexcept
{
    const std::uint32_t f       = o.fileId;
    const std::uint64_t shipped = f < order.shipped.size() && order.shipped[f] != 0 ? 1u : 0u;
    const std::uint64_t test    = f < order.testTier.size() && order.testTier[f] != 0 ? 1u : 0u;
    const std::uint32_t place   = f < order.place.size() ? order.place[f] : 0;
    return ( shipped << 35 ) | ( std::uint64_t( lintSeverityRank( o ) ) << 33 ) | ( test << 32 ) | ( place == 0 ? UINT32_MAX : place );
}

// Reorders sortLintRows' output most important first; std::stable_sort keeps its total order inside each importance group.
void rankLintRowsByImportance( const LintRowOrder& order, std::vector<LintOut>& outs )
{
    std::vector<std::pair<std::uint64_t, std::uint32_t>> keyed( outs.size() );
    for( std::uint32_t i = 0; i < outs.size(); ++i )
    {
        keyed[i] = { lintImportanceKey( order, outs[i] ), i };
    }
    std::stable_sort( keyed.begin(), keyed.end(), []( const auto& a, const auto& b ) { return a.first < b.first; } );
    std::vector<LintOut> ranked;
    ranked.reserve( outs.size() );
    for( const auto& [ key, i ] : keyed )
    {
        ranked.push_back( std::move( outs[i] ) );
    }
    outs.swap( ranked );
}

// §P6.1: two DIFFERENT AST captures (different startByte — e.g. the same magic-number value
// spelled twice on one line, `h >> 33` appearing twice in the same expression) can still render
// as a byte-identical <f> row, because the row carries only file:line — no column — so a reader
// cannot tell them apart. A second identical row adds no information a reader can act on
// differently from the first, so collapse on the row's own visible identity (rule, sev,
// file:line, enclosing symbol, text) — keep the first occurrence in the caller's already-
// deterministic sort order. This also keeps findings= and each rule's count= truthful: they
// count distinct VISIBLE findings, not raw captures. Lifted out of the --lint block (same reason
// as lintSymbolLevelChecks above) so runLint stays under the complexity/verbosity bar. `enclosing` is
// the run's own index (the in= every row prints, over the corpus it indexes), not a second copy built here.
std::vector<LintOut> dedupeLintFindings( const EnclosingSymbolIndex& enclosing, std::vector<LintOut> outs )
{
    using namespace rw;
    const IngestResult& ing = enclosing.ing;
    HashMap<std::string, char> seenRow;
    std::vector<LintOut>       deduped;  deduped.reserve( outs.size() );
    for( LintOut& o : outs )   // `outs` is ours (moved in): a kept row moves out of it
    {
        const Symbol* e = enclosing( o.fileId, o.startByte );
        std::string   key;
        key.reserve( o.rule.size() + o.sev.size() + ing.files[ o.fileId ].size() + o.text.size() + 32 );
        key += o.rule;                                key += '\x1f';
        key += o.sev;                                 key += '\x1f';
        key += ing.files[ o.fileId ];                 key += '\x1f';
        key += std::to_string( o.line );              key += '\x1f';
        key += e ? e->name : std::string();           key += '\x1f';
        key += o.text;
        if( seenRow.find( key ) != seenRow.end() )
        {
            continue; // same visible row already kept
        }
        seenRow.emplace( std::move( key ), 0 );
        deduped.push_back( std::move( o ) );
    }
    return deduped;
}

// --sarif: build the SARIF rule catalogue + finding list from the SAME `outs` / `allRuleNames` /
// `userRules` / `saturatedRules` runLint's XML path already computed, and emit it (src/sarif.h).
// Lifted out of runLint for the same reason lintSymbolLevelChecks / dedupeLintFindings /
// buildHeatAnnotations above were — pure re-serialization, zero new analysis, and runLint was already
// the file's largest verb. `capOf` is redefined locally (a small linear scan over `saturatedRules`,
// mirroring runLint's own) rather than shared by reference, so this stays a self-contained call.
// The two per-rule DISCLOSURES the XML path states and this one has to state differently. Both are read
// off the SAME inputs the XML arm below uses (lintSelectionKeeps for the row it would have dropped,
// lintCatalogFind ∧ corpusLangs for its applicable="0"), never recomputed from a second source of truth —
// see sarif.h's own header for why SARIF spells them as defaultConfiguration.enabled / properties.applicable
// instead of "omit the row" / "omit the attribute".
// `d` replaces the ing/root/cfg trio this used to take one by one — the same MainDispatch every other verb
// handler in this file is already given, and the reason the two new disclosures below cost no signature
// growth: the run's flags (builtinsActive, the raw select=/ignore=) are fields of d.cfg, so the next fact
// the XML root grows will not widen this signature either.
template <class EnclosingFn>
void emitRunLintSarif( const MainDispatch& d,
                       const std::vector<std::string>& allRuleNames, const std::vector<rw::LintRule>& userRules,
                       const std::vector<RuleCap>& saturatedRules, const std::vector<LintOut>& outs,
                       const rw::lintcatalog::LintSelection& lintSel, std::uint32_t corpusLangs,
                       EnclosingFn&& enclosing )
{
    using namespace rw;
    const Config&       cfg = d.cfg;
    const IngestResult& ing = d.ing;
    const auto capOf = [ & ]( const std::string& ruleName, bool isUserRule ) -> const RuleCap*
    {
        for( const RuleCap& rc : saturatedRules )
        {
            if( rc.rule == ruleName && rc.isUserRule == isUserRule )
            {
                return &rc;
            }
        }
        return nullptr;
    };
    const auto keptBySelection = [ & ]( std::string_view name ) noexcept
    {
        return !lintSel.active || rw::lintcatalog::lintSelectionKeeps( lintSel, name );
    };

    std::vector<rw::sarif::SarifRuleDecl> sarifRules;
    sarifRules.reserve( allRuleNames.size() + userRules.size() );
    if( cfg.lint )   // built-in rule catalogue only enters the tally under --lint (mirrors the XML arm)
    {
        for( const std::string& rn : allRuleNames )
        {
            const rw::lintcatalog::LintCatalogRow* catRow = rw::lintcatalog::lintCatalogFind( rn );
            const bool applicable = catRow == nullptr || ( catRow->langMask & corpusLangs ) != 0;
            sarifRules.push_back( { rn, false, capOf( rn, false ) != nullptr, keptBySelection( rn ), applicable } );
        }
    }
    for( const LintRule& r : userRules )
    {
        const bool applicable = ( rw::langBit( r.lang ) & corpusLangs ) != 0;
        sarifRules.push_back( { r.id, true, capOf( r.id, true ) != nullptr, keptBySelection( r.id ), applicable } );
    }

    std::vector<rw::sarif::SarifFinding> sarifFindings;
    sarifFindings.reserve( outs.size() );
    for( const LintOut& m : outs )
    {
        const Symbol* e = enclosing( m.fileId, m.startByte );
        sarifFindings.push_back( { m.rule, m.sev, ing.files[ m.fileId ], m.line, e ? e->name : std::string(), m.text } );
    }

    rw::sarif::SarifRunProperties props;
    // H8: over the EMITTED rules only — the XML root's findings_capped= applies the same predicate.
    props.anyRuleCapped   = std::any_of( saturatedRules.begin(), saturatedRules.end(), [ & ]( const RuleCap& rc )
                                         { return !lintSel.active || rw::lintcatalog::lintSelectionKeeps( lintSel, rc.rule ); } );
    props.selectionActive = lintSel.active;
    props.selectedCount   = lintSel.selectedCount;
    props.totalCount      = lintSel.totalCount;
    props.select.assign( cfg.lintSelect );
    props.ignore.assign( cfg.lintIgnore );
    props.findingsNext    = lintFindingsNext( cfg, saturatedRules, [ & ]( const RuleCap& rc )
                                              { return !lintSel.active || rw::lintcatalog::lintSelectionKeeps( lintSel, rc.rule ); },
                                              rw::lintMaxPerRuleOf( cfg.lintMaxPerRule ) );
    rw::sarif::emitLintSarif( stdout, sarifRules, sarifFindings, props, d.root );
}

// §L3 / octocode F3: everything one --match run answers with, as ONE structured-binding-friendly return
// (CONTRIBUTING.md §3 Interfaces) instead of a growing out-param list — matches/uncompiled/grammarsAttr/
// eligibleFiles/nearestKind/nearestGrammar are all facts about the SAME query, so a caller reading five
// separate by-ref writes was already the wrong shape before this fix added a sixth.
struct MatchQueryOutcome
{
    std::vector<rw::AstMatch> matches;
    std::vector<std::string>  uncompiled;      // non-empty ⇒ the query compiled for NO grammar, refuse
    std::string                grammarsAttr;    // §L3: pre-joined, see AstQueryGroup::grammarsOut
    std::size_t                eligibleFiles = 0;
    std::string                nearestKind;     // octocode F3: "" when no candidate was close enough
    std::string                nearestGrammar;  // "" alongside a "" nearestKind
    std::vector<std::string>   regexRefused;    // src/regexguard.h: "'PATTERN' refused: REASON" per refused #match? pattern
    rw::AstRegexUndecidedReport regexUndecided;      // #match? evaluations that could not be decided, by cause, first site named
};

// Runs a --match query and reports the grammar-applicability disclosure (see AstQueryGroup::grammarsOut/
// eligibleFilesOut in ingest.h and mcprefusal.h's joinClauses), so a query that compiles for SOME grammars
// but none are present in the corpus can say so instead of reporting a bare hits="0" indistinguishable from
// "this pattern does not occur" (§P0.1's gap, one level up the stack). Standalone so runLint's own
// dispatcher body, already one of the largest in this file, doesn't grow by the plumbing.
static MatchQueryOutcome runMatchQuery( const rw::IngestResult& ing, const std::string& matchQuery, std::size_t maxHits )
{
    const std::vector<rw::AstQuerySpec> specs{ { matchQuery, std::string() } };
    MatchQueryOutcome                   out;
    std::vector<std::string>            grammarsOut, nearestKinds, nearestGrammars;
    rw::AstQueryGroup                   grp;
    grp.specs             = &specs;
    grp.maxMatches        = maxHits;
    grp.uncompiledOut     = &out.uncompiled;
    grp.grammarsOut       = &grammarsOut;
    grp.eligibleFilesOut  = &out.eligibleFiles;
    grp.nearestKindOut    = &nearestKinds;      // octocode F3: parallel to uncompiledOut — a one-spec caller
    grp.nearestGrammarOut = &nearestGrammars;   // ever gets at most one entry in either
    rw::AstRegexUndecided      regexUndecided;
    grp.regexRefusedOut   = &out.regexRefused;  // the query is the user's, so its #match? patterns are too
    grp.regexUndecidedOut = &regexUndecided;
    out.matches = std::move( rw::astQueryGrouped( ing, { grp } )[0] );
    out.regexUndecided = regexUndecided.report();
    out.grammarsAttr = rw::mcprefuse::joinClauses( std::vector<std::string_view>( grammarsOut.begin(), grammarsOut.end() ), "," );
    if( !nearestKinds.empty() )    { out.nearestKind    = std::move( nearestKinds[0] ); }
    if( !nearestGrammars.empty() ) { out.nearestGrammar = std::move( nearestGrammars[0] ); }
    return out;
}

// src/regexguard.h, applied to a user's tree-sitter query: a #match?/#not-match? predicate the guard could not
// DECIDE used to filter nothing — a refused pattern kept every row, an abandoned match kept that one — and the
// verb printed the rows as the query's answer at exit 0 (on libstdc++ the catastrophic pattern backtracked
// without end instead). A user wrote the pattern, so the verb refuses by name, the way --regex does: a pattern
// refusal is decided when the query compiles, whatever the files hold; the undecided count is what the walk met.
// `verb` is the flag the user typed; `where` is the closing clause that locates the pattern (the query echoed, or
// the rules directory).
//
// An undecided evaluation is reported BY CAUSE, and the first site (lowest file, then byte) is named with the text
// that caused it: "the regex engine abandoned the match" is the right sentence only for an abandoned match, and a
// captured string literal that the screen refused, or that does not parse, needs the reader to see THAT text.
static std::string undecidedPredicateCauses( const rw::AstRegexUndecidedReport& u )
{
    std::vector<std::string> parts;
    if( u.textScreened != 0 )     { parts.push_back( std::to_string( u.textScreened ) + " captured text(s) the structural screen refused as a pattern" ); }
    if( u.textUncompilable != 0 ) { parts.push_back( std::to_string( u.textUncompilable ) + " captured text(s) that do not compile as a pattern" ); }
    if( u.abandoned != 0 )        { parts.push_back( std::to_string( u.abandoned ) + " match(es) the regex engine abandoned" ); }
    if( u.skipped != 0 )          { parts.push_back( std::to_string( u.skipped ) + " match(es) whose captured text was too long to reach the regex engine" ); }
    std::string joined;
    for( const std::string& part : parts )
    {
        joined += joined.empty() ? part : ", " + part;
    }
    return joined;
}

static std::string undecidedPredicateFirstSite( const rw::Config& cfg, const rw::IngestResult& ing, const rw::AstRegexUndecidedReport& u )
{
    if( !u.hasFirst )
    {
        return {};
    }
    const bool             singleRoot = ing.realPaths.empty() && cfg.roots.size() == 1;
    const std::string      rootPrefix = singleRoot ? rw::sarif::rootPrefixOf( std::string( cfg.roots[0] ) ) : std::string();
    const std::string_view path       = singleRoot ? rw::sarif::rootRelativeUri( ing.files[ u.firstFileId ], rootPrefix ) : std::string_view( ing.files[ u.firstFileId ] );
    const std::string      at         = std::string( path ) + ":" + std::to_string( u.firstLine );
    if( u.firstCause == rw::AstRegexUndecidedCause::Abandoned )
    {
        return "the first, at " + at + ", ran the pattern '" + u.firstPattern + "': " + u.firstReason;
    }
    if( u.firstCause == rw::AstRegexUndecidedCause::Skipped )
    {
        return "the first, at " + at + ", never ran the pattern '" + u.firstPattern + "': " + u.firstReason;
    }
    const char* const verdict = ( u.firstCause == rw::AstRegexUndecidedCause::TextScreened ) ? "which the structural screen refused" : "which does not compile";
    return "the first, at " + at + ", used the captured text '" + u.firstPattern + "' as its pattern, " + verdict + ": " + u.firstReason;
}

// `firstSite` is undecidedPredicateFirstSite's clause for this report (empty when nothing was undecided).
static bool refuseUndecidedMatchRegex( std::string_view verb, const std::vector<std::string>& refused, const rw::AstRegexUndecidedReport& undecided,
                                       std::string_view firstSite, std::string_view where )
{
    if( !refused.empty() )
    {
        lintPrintErr( "ripwire: {}: the #match? pattern {}, nothing was reported ({} refused pattern(s); a predicate that cannot be compiled "
                      "would filter nothing, so the rows would not be the query's answer — fix the pattern) ({})\n",
                      verb, refused.front(), refused.size(), where );
        return true;
    }
    if( undecided.total() != 0 && undecided.hasFirst )
    {
        lintPrintErr( "ripwire: {}: {} #match?/#not-match? evaluation(s) could not be decided ({}); {} — refusing rather than reporting rows no "
                      "predicate judged ({})\n",
                      verb, undecided.total(), undecidedPredicateCauses( undecided ), firstSite, where );
        return true;
    }
    return false;
}

// The ids of the user rules any of whose queries (main or combinator) carries a #match?/#not-match? predicate, in
// load order — the rules an undecided-predicate refusal can be about, so the refusal names them rather than only the
// directory (the per-evaluation counter is kept per group, not per rule).
static std::string rulesWithMatchPredicate( const std::vector<rw::LintRule>& rules )
{
    const auto hasPredicate = []( const std::string& query ) { return query.find( "match?" ) != std::string::npos; };
    std::string ids;
    for( const rw::LintRule& r : rules )
    {
        const bool any = hasPredicate( r.query ) || std::any_of( r.inside.begin(), r.inside.end(), hasPredicate )
                      || std::any_of( r.notInside.begin(), r.notInside.end(), hasPredicate )
                      || std::any_of( r.notMatches.begin(), r.notMatches.end(), hasPredicate );
        if( any )
        {
            ids += ids.empty() ? r.id : "," + r.id;
        }
    }
    return ids;
}

// Join owned strings through the ONE joiner the refusal surfaces already use, so a list this file prints
// and a list an MCP refusal prints cannot drift in spelling. (joinClauses takes views; every caller here
// holds owned strings, and hand-rolling the conversion at each call site is how they drift.)
static std::string joinOwned( const std::vector<std::string>& parts, const char* sep )
{
    return rw::mcprefuse::joinClauses( std::vector<std::string_view>( parts.begin(), parts.end() ), sep );
}

// The pattern verb's schema legend, named and hoisted out of runLint: a fifteen-line string literal inside
// an already-large dispatcher body is verbosity the reader pays for at every OTHER verb in that function,
// and a legend nobody can grep for by name is one nobody audits. No literal flag spelling in it — a `-`
// pair is illegal inside an XML comment.
inline constexpr std::string_view kPatternLegend =
    "<!-- ripwire pattern: structural search written in CODE, not in tree-sitter node kinds; each hit = a matching "
                         "node + its enclosing symbol. q= is the pattern as received. grammars= names every served grammar the pattern "
                         "resolved for and shapes= the node KIND it became in each, so what was actually searched for is auditable; "
                         "unsupported= names the families this verb does not serve at all (a zero there would be a lie, so it never "
                         "reports one). Every grammar name here is per grammar OBJECT, so a dialect that borrows another's templates "
                         "is spelled apart from it (cpp/cu = the CUDA grammar); a bare cpp NEVER stands for its dialects. "
                         "eligible_files= = corpus files whose grammar the pattern resolved for, i.e. the files "
                         "actually SCANNED; skipped_files= = files in a served language it did NOT resolve for, which were never read "
                         "at all; of_files= = total indexed files. $NAME binds one node and the same $NAME twice must match "
                         "structurally; $_ binds nothing; the ellipsis is matched by a single first-match-wins probe (never an "
                         "exhaustive search) under the disclosed ellipsis_bound sibling cap. Comments are transparent on both sides; "
                         "everything else is kind- and text-exact. unresolved_in= names the served grammars the pattern did not "
                         "resolve for, and appears whenever that could mislead - on a zero result (the zero may be theirs, not the "
                         "code's) or on any run with skipped_files above zero. shown=/capped= = rows printed vs found. hits= is a "
                         "FLOOR, not a total, when EITHER hits_capped=\"1\" (engine match limit reached; the root then also carries "
                         "counts_floor=\"1\" and capped=\"1\" — rows exist that no page holds) or ellipsis_capped=\"1\"; "
                         "the latter means an ellipsis probe gave up on ellipsis_skipped= candidate nodes whose sibling run exceeded "
                         "ellipsis_bound, so a node that would have matched can be missing (ellipsis_skipped= counts ABANDONS and is "
                         "itself a floor on those nodes). nest_refused= (absent if 0) counts corpus files a pre-parse nesting guard "
                         "refused before this walk could reach them, excluded from both eligible_files= and skipped_files=; see the "
                         "skipped verb's why=\"nest-refused\" rows for which. raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it) -->";

// R2 — everything ONE pattern run answers with before a byte is emitted, as one structured return (the
// same shape, and the same reason, as MatchQueryOutcome above). A non-empty `refusal` is the whole result:
// the caller prints it and exits 1, and no <pattern> element is ever opened.
struct PatternSearchOutcome
{
    std::vector<rw::AstMatch> matches;
    std::string               refusal;         // non-empty ⇒ refuse; already ends in a newline
    std::string               grammarsAttr;    // resolved grammar names, joined
    std::string               shapesAttr;      // "name:node_kind" per resolved grammar, joined
    std::string               ellipsisAttr;    // "" unless the pattern uses an ellipsis
    std::string               unresolvedAttr;  // "" unless some served grammar did not resolve
    std::size_t               eligibleFiles = 0;
    std::size_t               skippedFiles  = 0;   // served-language files this pattern never scanned (V-3)
    bool                      ellipsisCapped = false;   // an ellipsis probe abandoned a node at the bound (V-2)
    std::uint64_t             ellipsisSkipped = 0;      // how many times — a floor on the nodes left unevaluated
    std::uint64_t             qualifiedUnmatched = 0;   // nodes only a qualified spelling of a pattern leaf matches (not hits)
    std::uint64_t             memberUnmatched    = 0;   // member calls only the bare callee names (kMemberCallShapes; not hits)
    std::uint64_t             memberCapped       = 0;   // member probes the ellipsis bound abandoned: memberUnmatched is a floor
    std::uint64_t             memberArrow        = 0;   // of memberUnmatched, the calls spelled `->`
    std::uint64_t             memberOptChain     = 0;   // of memberUnmatched, the calls spelled `?.` (JS/TS optional chaining)
};

// unmatched_qualified= / unmatched_member= (present only when non-zero): their reading rides the answer that carries
// either, beside the root. ONE comment for both near-miss counts, emitted once.
inline constexpr std::string_view kPatternQualifiedLegend =
    "<!-- unmatched_qualified=N: N more nodes match only when a name in q= is read as the last segment of a "
    "scope-qualified name (ns::name, a::b::name) - NOT in hits=; spell the qualifier in the pattern to match them. "
    "unmatched_member=N: N more calls match only when the called name is read as a member (obj.f(x), self.f(x)) "
    "- NOT in hits=; next= is the pattern with a receiver metavariable that matches them (C, C++, Go, Rust, "
    "JS/TS, Python, C#; Java, Swift and ObjC member calls are not counted). "
    "unmatched_member_arrow=K: K of them call through a pointer (the arrow); next= spells the arrow only when all do, "
    "else repeat it with the arrow. unmatched_member_optchain=K: K of them use optional chaining (obj?.f(x)), the same "
    "way: next= spells ?. only when all do. unmatched_member_capped=1: a member call too long to probe was skipped (the "
    "ellipsis bound), so unmatched_member= is a floor. "
    "A floor when the hit budget stops the walk (hits_capped=1): nodes past the stop are not counted -->";

// unmatched_member='s next=: the same pattern with a receiver metavariable in front of its leading callee name, or ""
// when the pattern does not start with `name(` or the continuation would pass the pattern byte limit (then the count
// still rides, with no follow-up to offer). The receiver
// is the first of `$O`, `$RECV`, `$RW_RECEIVER`, `$RW_RECEIVER2`, ... the pattern does not already spell, so it never
// binds to one of the pattern's own metavariables (CR #624). `op` is the member operator every counted call shares
// (`->` or `?.`), else `.`.
inline std::string memberPatternNext( std::string_view pattern, std::string_view op, std::string_view crawlScope = {} )
{
    std::size_t start = 0;
    while( start < pattern.size() && ( pattern[start] == ' ' || pattern[start] == '\t' ) )
    {
        ++start;
    }
    std::size_t end = start;
    while( end < pattern.size() && rw::namesplit::isIdentChar( pattern[end] ) )
    {
        ++end;
    }
    std::size_t paren = end;
    while( paren < pattern.size() && pattern[paren] == ' ' )
    {
        ++paren;
    }
    if( end == start || !rw::namesplit::isIdentStart( pattern[start] ) || paren >= pattern.size() || pattern[paren] != '(' )
    {
        return {};
    }
    static constexpr std::string_view kReceivers[] = { "$O", "$RECV", "$RW_RECEIVER" };
    std::string                       receiver( kReceivers[0] );
    for( std::size_t k = 1; pattern.find( receiver ) != std::string_view::npos; ++k )
    {
        receiver = k < std::size( kReceivers ) ? std::string( kReceivers[k] ) : std::string( kReceivers[2] ) + std::to_string( k - 1 );
    }
    // PATTERN-NEXT-LIMITS (CodeRabbit #633): a pattern already at the metavariable limit takes the anonymous `$_`
    // receiver (it binds nothing, so it needs no slot), and a continuation past the byte limit is not offered: next=
    // must compile when pasted.
    if( rw::pattern::normalizePattern( pattern, "$" ).metaNames.size() >= rw::pattern::kMaxMetavars )
    {
        receiver = "$_";
    }
    std::string next( pattern.substr( 0, start ) );
    next += receiver;
    next += op;
    next += pattern.substr( start );
    if( next.size() > rw::pattern::kMaxPatternBytes )
    {
        return {};
    }
    return rw::nextFlag( "--pattern=", next ) + std::string( crawlScope );   // #1202: the re-run scans the same corpus
}

// The member near-miss attributes, in reading order: the count, its floor and arrow facts, then the pasteable next=.
inline std::string memberNearMissAttrs( const PatternSearchOutcome& ps, std::string_view pattern, std::string_view crawlScope = {} )
{
    // the operator next= spells is one the counted calls use (CodeRabbit 4570578110): `.` while any dot call is among them, else
    // `->`, else `?.` (a fixed priority: C++ `p->f(1)` beside JS `o?.f(1)` with no dot call took `.`, which matched neither)
    const auto             dots = ps.memberUnmatched - std::min( ps.memberUnmatched, ps.memberArrow + ps.memberOptChain );
    const std::string_view op   = dots > 0 || ps.memberUnmatched == 0 ? "." : ps.memberArrow > 0 ? "->" : ps.memberOptChain > 0 ? "?." : ".";
    return " unmatched_member=\"" + std::to_string( ps.memberUnmatched ) + "\""
         + ( ps.memberArrow > 0 ? " unmatched_member_arrow=\"" + std::to_string( ps.memberArrow ) + "\"" : std::string() )
         + ( ps.memberOptChain > 0 ? " unmatched_member_optchain=\"" + std::to_string( ps.memberOptChain ) + "\"" : std::string() )
         + ( ps.memberCapped > 0 ? std::string( " unmatched_member_capped=\"1\"" ) : std::string() )
         + rw::nextAttrXml( memberPatternNext( pattern, op, crawlScope ) );
}

// Compile the pattern for every served grammar, decide refusal-or-proceed, run the walk, and assemble the
// disclosures. The refusal path is the load-bearing half: §P0.1's rule one level out — a pattern nothing
// could ask is not a zero, it is a refusal — and the served / not-served lists ride the message so the fix
// arrives in the same breath as the fault.
static PatternSearchOutcome runPatternSearch( const rw::IngestResult& ing, std::string_view rawPattern )
{
    PatternSearchOutcome                      out;
    const std::vector<rw::pattern::GrammarRow> rows     = rw::supportedPatternGrammars();
    const rw::pattern::CompileOutcome          compiled = rw::pattern::compileAll( rawPattern, rows );
    if( !compiled.ok )
    {
        out.refusal = "ripwire: --pattern: " + compiled.err + " (pattern as received: " + std::string( rawPattern ) + ")"
                      + " — served grammars: " + joinOwned( rw::pattern::servedNames( rows ), "," )
                      + "; not served: " + std::string( rw::pattern::kUnsupportedGrammars ) + "\n";
        return out;
    }
    const rw::pattern::PatternProgramSet& progs = compiled.set;

    std::atomic<std::uint64_t> ellipsisCapped{ 0 };
    std::atomic<std::uint64_t> qualifiedUnmatched{ 0 };
    rw::MemberNearMissTally    member;

    rw::AstQueryGroup grp;
    grp.walk              = rw::AstWalk::Pattern;
    grp.patternPrograms   = &progs;
    grp.maxMatches        = rw::pattern::kMaxHits;
    grp.ellipsisCappedOut = &ellipsisCapped;
    grp.qualifiedUnmatchedOut = &qualifiedUnmatched;
    grp.memberOut             = &member;
    out.matches           = std::move( rw::astQueryGrouped( ing, { grp } )[0] );

    out.ellipsisSkipped = ellipsisCapped.load( std::memory_order_relaxed );
    out.ellipsisCapped  = out.ellipsisSkipped != 0;
    out.qualifiedUnmatched = qualifiedUnmatched.load( std::memory_order_relaxed );
    out.memberUnmatched    = member.counted.load( std::memory_order_relaxed );
    out.memberCapped       = member.capped.load( std::memory_order_relaxed );
    out.memberArrow        = member.arrow.load( std::memory_order_relaxed );
    out.memberOptChain     = member.optchain.load( std::memory_order_relaxed );

    out.grammarsAttr                 = joinOwned( rw::pattern::resolvedNames( progs ), "," );
    out.shapesAttr                   = joinOwned( rw::pattern::resolvedShapes( progs ), "," );
    const rw::PatternFileCensus cens = rw::eligiblePatternFiles( ing, progs );
    out.eligibleFiles                = cens.eligibleCount;
    out.skippedFiles                 = cens.skippedCount;
    // Both attributes below are emitted ONLY when they are facts about THIS pattern: an ellipsis fact on a
    // pattern with no ellipsis, or a partial-resolution note on a run that found plenty, is decoration —
    // and decoration is how a reader learns to stop reading attributes. unresolved_in= in particular is
    // ast-grep's PatternHasError posture: a partial resolution only MISLEADS when the answer is zero, so
    // the caller withholds it unless the row list is empty.
    if( progs.usesEllipsis )
    {
        // ellipsis_capped=/ellipsis_skipped= ride the same condition as ellipsis_bound= — they are facts
        // about an ellipsis run and decoration on anything else — but unlike the bound they are facts about
        // THIS run. ellipsis_capped= is always spelled, 0 or 1, exactly like hits_capped=/capped=: a
        // disclosure that only appears when it is bad teaches the reader to skim past it.
        out.ellipsisAttr = " ellipsis=\"first-match\" ellipsis_bound=\"" + std::to_string( rw::pattern::kEllipsisBound ) + "\""
                           + " ellipsis_capped=\"" + ( out.ellipsisCapped ? "1" : "0" ) + "\""
                           + " ellipsis_skipped=\"" + std::to_string( out.ellipsisSkipped ) + "\"";
    }
    if( !progs.unresolved.empty() )
    {
        out.unresolvedAttr = " unresolved_in=\"" + joinOwned( progs.unresolved, "," ) + "\"";
    }
    return out;
}

// octocode F3: the "compiled for no grammar" refusal's optional trailer — "" when nearestKind is empty (no
// candidate node-kind token in the query landed within the edit-distance cutoff of any linked grammar's
// vocabulary), which reads exactly as the refusal did before this fix (an honest "no plausible near-miss",
// never a guess). Extracted so the refusal call site stays a single fprintf, not a nested if beside it.
static std::string matchNearestKindClause( const std::string& kind, const std::string& grammar )
{
    if( kind.empty() )
    {
        return std::string();
    }
    std::string clause = " — nearest_kind=\"" + kind + "\"";
    if( !grammar.empty() )
    {
        clause += " grammar=\"" + grammar + "\"";
    }
    return clause;
}

// The facts every --match / --pattern / --lint answer reads while it EMITS, built once by runLint before the
// three verbs split: the enclosing-symbol index behind every row's in=, how a row's p= is spelled, the root=
// attribute, and the XML escaper. R-E (2026-08-17 harvest): same single-root condition every other verb's root=
// uses (sarif.h) — --lint's OWN --sarif re-serialization (writeSarifResult) already applies it; this brings the
// native --match/--lint XML forms into parity rather than leaving them the only two still absolute per row.
struct LintAnswerView
{
    mutable std::vector<char>  esc;   // ex()'s scratch, declared first: rootAttr's initializer already escapes
    const rw::IngestResult&    ing;
    const EnclosingSymbolIndex enclosing;
    const bool                 singleRoot;
    const std::string          rootPrefix;
    const rw::VrRender         render;   // p= spelled as every other verb's row (valuerefs.h vrPath); views rootPrefix above
    const std::string          rootAttr;

    LintAnswerView( const rw::Config& cfg, const rw::IngestResult& ingest )
        : ing( ingest ),
          enclosing( ingest ),
          singleRoot( ingest.realPaths.empty() && cfg.roots.size() == 1 ),
          rootPrefix( singleRoot ? rw::sarif::rootPrefixOf( cfg.roots[0] ) : std::string() ),
          render{ singleRoot, rootPrefix },
          rootAttr( singleRoot ? " root=\"" + ex( cfg.roots[0] ) + "\"" : std::string() )
    {
    }
    LintAnswerView( const LintAnswerView& )            = delete;   // render views this object's own rootPrefix
    LintAnswerView& operator=( const LintAnswerView& ) = delete;

    std::string ex( std::string_view s ) const { return std::string( rw::escapeXml( s, esc ) ); }

    // a row's p= path: root-relative under a single root, the indexed path otherwise
    std::string rowPath( std::uint32_t fileId ) const { return rw::vrPath( ing, fileId, render ); }
};

// A captured node's text as element content: rw::appendXmlText (serialize.h) escapes the three markup characters and
// applies the shared invalid-byte rule; quotes and \t \n \r stay as they are (this is never an attribute value).
void emitEscapedText( const std::string& s )
{
    std::string text;
    text.reserve( s.size() );
    rw::appendXmlText( s, text );
    rw::emitRaw( stdout, text.c_str() );   // appendXmlText leaves no NUL (xmlSafeByte maps it to a space)
}

// #157: a file the nesting guard refused is excluded from every walk below, so each answer over a corpus that
// held one says how many. Absent when 0 (absent = nothing to say), so an answer over a corpus with no refusal
// is byte-identical to one from before the disclosure existed.
std::string nestRefusedAttr( const rw::IngestResult& ing )
{
    return ing.crawlSkips.nestRefusedFiles > 0 ? " nest_refused=\"" + std::to_string( ing.crawlSkips.nestRefusedFiles ) + "\"" : std::string();
}

// The row window's default cap for the two structural-search verbs: --pack-top-n, else 100 (§P8 G3).
int searchRowCap( const rw::Config& cfg )
{
    return cfg.packTopN > 0 ? cfg.packTopN : 100;
}

// The <m> rows --match and --pattern share: one per hit inside the page window, each the hit's file:line, its
// enclosing symbol, and the captured text.
void emitSearchHitRows( const LintAnswerView& view, const std::vector<rw::AstMatch>& hits, rw::PageWindow page )
{
    for( std::size_t hitIndex = page.begin; hitIndex < page.end; ++hitIndex )
    {
        const rw::AstMatch& m = hits[ hitIndex ];
        const rw::Symbol*   e = view.enclosing( m.fileId, m.startByte );
        lintPrintOut( "<m p=\"{}:{}\" in=\"{}\">", view.ex( view.rowPath( m.fileId ) ), m.line, e ? view.ex( e->name ) : "" );
        emitEscapedText( m.text );
        lintPrintOut( "</m>" );
    }
}

// §P0.1: astQuery reports CAPTURES, so a query binding none matches nothing it can report —
// `--match='(if_statement)'` produced a clean, confident hits="0" next to 5000 for the same
// query with `@i`. A capture-less bare zero must be unreachable: auto-capture the query when
// appending a capture is provably what the user would have typed (exactly one top-level
// pattern), and refuse loudly otherwise. Never scan a query we did not understand.
// nullopt ⇒ refused, the refusal already printed.
struct CapturedMatchQuery { std::string query; bool autoCaptured = false; };

std::optional<CapturedMatchQuery> captureMatchQuery( std::string_view rawQuery )
{
    CapturedMatchQuery out{ std::string( rawQuery ), false };
    const rw::AstQueryShape shape = rw::astQueryShape( out.query );
    if( shape.hasCapture )
    {
        return out;
    }
    // A `;` comment makes appending unsafe (` @m` on the end of a comment line is itself
    // commented out), so a capture-less query that carries one is refused, not guessed at.
    if( !shape.isSingleTopLevel || shape.hasComment )
    {
        // Deliberately does NOT assert a cause: this branch catches several top-level
        // patterns, zero patterns, and a mis-quoted query alike, and naming the wrong one
        // would be its own small fabrication. Show the query as received and let the
        // reader see the stray quote / second pattern for themselves.
        lintPrintErr( "ripwire: --match: this query captures nothing — add @name, e.g. '(if_statement) @m'. "
                            "ripwire auto-captures only a query that is exactly ONE top-level pattern, and will not guess for this one "
                            "(query as received: {})\n",
                    out.query );
        return std::nullopt;
    }
    out.query       += " @m";
    out.autoCaptured = true;
    return out;
}

// --match=QUERY: structural search with the user's tree-sitter query (≥1 @capture).
// P2.1: the listing stops at `cap` (--pack-top-n, default 100) while hits= counted everything the
// engine collected — a `hits="5000"` header over 100 rows said nothing about the other 4900.
// And hits= is itself bounded by astQuery's own maxMatches, so `hits="5000"` is a FLOOR, not a
// total; hits_capped= says which of the two it is (same contract as --grep's).
int runMatchVerb( const rw::Config& cfg, const LintAnswerView& view )
{
    const rw::IngestResult& ing = view.ing;
    const std::optional<CapturedMatchQuery> captured = captureMatchQuery( cfg.match );
    if( !captured )
    {
        return 1;
    }
    constexpr std::size_t        kMatchMaxHits = 5000;   // astQuery's per-spec budget, named not implied
    const MatchQueryOutcome      mq = runMatchQuery( ing, captured->query, kMatchMaxHits );
    const std::vector<rw::AstMatch>& ms        = mq.matches;
    // The engine stopped at kMatchMaxHits: hits= is a FLOOR. hits_capped= and the page disclosure's
    // collectionCapped (counts_floor=/capped= on the root) both say so, from this one fact.
    const bool                       hitsCapped = ms.size() >= kMatchMaxHits;
    // §P0.4's rule, applied to --match's own engine: a query no grammar compiled measured NOTHING,
    // so a hits="0" here would be a failure wearing a result. Refuse, exactly like an invalid --regex.
    if( !mq.uncompiled.empty() )
    {
        lintPrintErr( "ripwire: --match: the query compiled for no grammar — refusing rather than reporting a zero it did not measure "
                            "(query as received: {}){}\n",
                    cfg.match, matchNearestKindClause( mq.nearestKind, mq.nearestGrammar ) );
        return 1;
    }
    if( refuseUndecidedMatchRegex( "--match", mq.regexRefused, mq.regexUndecided, undecidedPredicateFirstSite( cfg, ing, mq.regexUndecided ),
                                   "query as received: " + std::string( cfg.match ) ) )
    {
        return 1;
    }
    // §P8 G3: --match was missed when its sibling --grep got paging — `--limit=5` still emitted the
    // full 100-row cap, so the two structurally identical search verbs disagreed about whether
    // --limit meant anything. Same window, same disclosure, same default cap (--pack-top-n, else
    // 100): pageDisclosure emits exactly the ` shown= capped=` bytes this tag used to hand-roll, so
    // an un-paginated --match is byte-identical. See src/pageview.h, THE TRUNCATION VOCABULARY.
    const rw::PageWindow matchPage  = rw::pageWindow( ms.size(), rw::effectiveRowCap( cfg.pageLimit, searchRowCap( cfg ) ), cfg.pageOffset );
    const std::size_t    matchShown = matchPage.end - matchPage.begin;
    char                 mpab[ rw::kPageDisclosureCap ];
    // §L3: no `attr="value"` spelled out below for grammars=/eligible_files=/of_files= — a naive
    // whole-line grep (matchcapturecheck.sh's own idiom) would match the WORDED example first.
    // #157: a file the nesting guard refused is excluded from eligible_files= and never reaches this
    // walk, so a reader must be told the corpus held one rather than reading a clean match answer as
    // proof the pattern does not occur there too. Same reused why token the skipped verb's rows carry.
    lintPrintOut( "<!-- ripwire match: tree-sitter structural query; each hit = a captured node + its enclosing symbol. "
                "shown=/capped= = rows printed vs found; hits_capped=\"1\" ⇒ hits= is a FLOOR (engine match limit reached) and the "
                "root then also carries counts_floor=\"1\" and capped=\"1\" — rows exist that NO page holds (the engine cap, not the "
                "window, dropped them; narrow the query), while has_more= keeps its window meaning so a loop still terminates. "
                "auto_captured=\"1\" ⇒ the query bound no @capture and ripwire appended `@m` to its single top-level pattern. "
                "grammars= names every grammar the query compiled against; eligible_files=/of_files= are corpus files in that "
                "language set vs total indexed files. nest_refused= (absent if 0) counts corpus files a pre-parse nesting guard "
                "refused before this walk could reach them, excluded from eligible_files=; see the skipped verb's why=\"nest-refused\" "
                "rows for which. raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it) -->" );
    lintPrintOut( "<match hits=\"{}\"{} hits_capped=\"{}\"{} grammars=\"{}\" eligible_files=\"{}\" of_files=\"{}\"{}{}>",
                ms.size(),
                rw::pageDisclosure( mpab, sizeof( mpab ), matchShown, ms.size(), matchPage.end,
                                    cfg.pageLimit, cfg.pageOffset, true, rw::kXmlPageSyntax,
                                    /*collectionCapped=*/ hitsCapped ),   // H8: the same cap hits_capped= names
                hitsCapped ? 1 : 0,
                captured->autoCaptured ? " auto_captured=\"1\"" : "",
                view.ex( mq.grammarsAttr ),   // §L3: which grammars the query compiled against
                mq.eligibleFiles,
                ing.files.size(),
                view.rootAttr,
                nestRefusedAttr( ing ) );
    emitSearchHitRows( view, ms, matchPage );
    lintPrintOut( "</match>" );
    return 0;
}

// R2 — the PATTERN surface: structural search written in CODE instead of in node kinds.
// A sibling of --match because it answers the same question through the same walk and must
// emit through the same conventions (enclosing symbol, page window, grammar applicability). The
// work BEFORE the walk — compile per grammar, refuse or proceed, assemble the disclosures — is
// runPatternSearch, extracted for exactly the reason runMatchQuery was.
int runPatternVerb( const rw::Config& cfg, const LintAnswerView& view )
{
    const rw::IngestResult&    ing = view.ing;
    const PatternSearchOutcome ps  = runPatternSearch( ing, cfg.pattern );
    if( !ps.refusal.empty() )
    {
        lintPrintErr( "{}", ps.refusal );
        return 1;
    }
    const rw::PageWindow patPage  = rw::pageWindow( ps.matches.size(), rw::effectiveRowCap( cfg.pageLimit, searchRowCap( cfg ) ), cfg.pageOffset );
    const std::size_t    patShown = patPage.end - patPage.begin;
    char                 ppab[ rw::kPageDisclosureCap ];
    lintPrintOut( "{}", kPatternLegend );
    const bool memberNearMiss = ps.memberUnmatched > 0 || ps.memberCapped > 0;
    if( ps.qualifiedUnmatched > 0 || memberNearMiss )
    {
        lintPrintOut( "{}", kPatternQualifiedLegend );
    }
    // unresolved_in= is withheld only when it could not mislead: a run that found matches AND read
    // every file it serves. The moment a served-language file went unscanned (skipped_files>0), the
    // partial resolution is exactly what explains it, hits>0 or not — V-3's second case, where a
    // matched .tsx sat beside a silently unread .ts.
    const bool tellUnresolved = ps.matches.empty() || ps.skippedFiles > 0;
    // #157: same disclosure as --match, over the same shared walk (AstWalk::Pattern reaches the
    // identical per-file skip). Absent when nothing was refused.
    const std::string patNestRefusedAttr = nestRefusedAttr( ing )
        + ( ps.qualifiedUnmatched > 0 ? " unmatched_qualified=\"" + std::to_string( ps.qualifiedUnmatched ) + "\"" : std::string() )
        + ( memberNearMiss ? memberNearMissAttrs( ps, cfg.pattern, crawlScopeFlags( cfg ) ) : std::string() );
    lintPrintOut( "<pattern hits=\"{}\"{} hits_capped=\"{}\" q=\"{}\" grammars=\"{}\" shapes=\"{}\" unsupported=\"{}\"{}{} eligible_files=\"{}\" skipped_files=\"{}\" of_files=\"{}\"{}{}>",
                ps.matches.size(),
                rw::pageDisclosure( ppab, sizeof( ppab ), patShown, ps.matches.size(), patPage.end, cfg.pageLimit, cfg.pageOffset, true,
                                    rw::kXmlPageSyntax, /*collectionCapped=*/ ps.matches.size() >= rw::pattern::kMaxHits ),   // H8
                ps.matches.size() >= rw::pattern::kMaxHits ? 1 : 0,
                view.ex( cfg.pattern ),
                view.ex( ps.grammarsAttr ),
                view.ex( ps.shapesAttr ),
                rw::pattern::kUnsupportedGrammars,
                ps.ellipsisAttr,
                tellUnresolved ? ps.unresolvedAttr : std::string(),
                ps.eligibleFiles,
                ps.skippedFiles,
                ing.files.size(),
                view.rootAttr,
                patNestRefusedAttr );
    emitSearchHitRows( view, ps.matches, patPage );
    lintPrintOut( "</pattern>" );
    return 0;
}

// All BUILT-IN rule names in declaration order — drives the per-rule tally in the XML header.
// Symbol-level checks are appended after the query-based checks; order matches the conceptual list.
// The atoms and cache packs append their own names to this list when they merge (mergeAtomsPack /
// mergeCachePack), so the list a run tallies is this one plus whatever its packs registered.
std::vector<std::string> builtInLintRuleNames()
{
    return {
        "c-style-cast", "goto", "do-while", "unsafe-c-fn", "weak-crypto", "redundant-parens",
        "suspicious-semicolon", "typedef-over-using", "magic-number", "empty-catch", "self-assign",
        "large-function", "deep-nesting", "inconsistent-return", "unreachable-code",
        "naming-short", "naming-wordy", "naming-series", "naming-underscore", "naming-case",
        "naming-predicate", "naming-setter", "naming-confusable", "naming-uninformative",
    };
}

// --lint: built-in single-capture [AST]-only checks (C-family). Descriptive — facts, not gates;
// never the [FLOW]/[TYPE] checks ripwire can't see soundly.
//
// S6-A: added 4 new AST-query checks + 3 symbol-level checks (large-function, deep-nesting,
// inconsistent-return) that require body-text analysis beyond what a single tree-sitter capture gives.
// Checks skipped (too noisy / require real semantics):
//   missing-const — needs type inference + mutation analysis ([TYPE]) — false positives on out-params
//   non-virtual-dtor — needs inheritance graph ([TYPE]) — not reliably detectable from the AST alone
//   implicit-bool-conv — `if(ptr)` is idiomatic C++; flagging it produces near-universal noise
std::vector<rw::AstQuerySpec> builtInLintQueries()
{
    return {
        { "(cast_expression) @c",                                                                       "c-style-cast" },         // cppcoreguidelines-pro-type-cstyle-cast
        { "(goto_statement) @c",                                                                        "goto" },                  // cppcoreguidelines-avoid-goto
        { "(do_statement) @c",                                                                          "do-while" },              // cppcoreguidelines-avoid-do-while
        { "(call_expression function: (identifier) @c (#match? @c \"^(strcpy|strcat|sprintf|gets)$\"))","unsafe-c-fn" },           // bugprone unbounded C string fns
        { "(call_expression function: (identifier) @c (#match? @c \"^(MD5|md5|SHA1|sha1|MD4|md4|RC4|rc4)$\"))","weak-crypto" },   // broken hash/cipher (the one [AST] security item; insecure rand() excluded — too noisy)
        { "(parenthesized_expression (parenthesized_expression) @c)",                                   "redundant-parens" },      // clang-tidy readability-redundant-parentheses
        { "(if_statement consequence: (expression_statement) @c)",                                      "suspicious-semicolon" },  // clang-tidy bugprone-suspicious-semicolon (post-filtered below)
        // S6-A new checks:
        { "(type_definition declarator: (type_identifier) @c)",                                         "typedef-over-using" },    // C-style typedef struct/union in C++ — prefer using T = ...
        { "(number_literal) @c",                                                                        "magic-number" },          // numeric literal outside const/constexpr init (post-filtered below)
        { "(catch_clause body: (compound_statement) @c)",                                               "empty-catch" },           // catch block with empty/comment-only body (post-filtered below)
        { "(assignment_expression left: (_) @lhs right: (_) @rhs (#eq? @lhs @rhs))",                   "self-assign" },           // x = x — predicate rejects unequal pairs before post-filtering
    };
}

// §P0.2: kLintMaxPerRule (lintrules.h) is spent PER RULE, not pooled — a rule can only ever be capped
// by its own matches. A rule that lands exactly on the budget has a count= that is a FLOOR, disclosed in
// the tally. Saturation is measured on the RAW captures, before the post-filters below thin them.
void recordSaturatedQueryRules( const std::vector<rw::AstQuerySpec>& checks, const std::vector<rw::AstMatch>& rawCaptures, std::size_t maxPerRule,
                                std::vector<RuleCap>& saturatedRules )
{
    for( const rw::AstQuerySpec& check : checks )
    {
        const auto rawForRule = std::size_t( std::count_if( rawCaptures.begin(), rawCaptures.end(), [ & ]( const rw::AstMatch& m ) { return m.tag == check.tag; } ) );
        if( rawForRule >= maxPerRule )
        {
            saturatedRules.push_back( { check.tag, false } );
        }
    }
}

// The whitespace the built-in post-filters trim a captured node's text by, at both ends: space, tab, LF, CR.
std::string_view trimCaptureSpace( std::string_view t ) noexcept
{
    const auto ws = []( char c ) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
    while( !t.empty() && ws( t.front() ) )
    {
        t.remove_prefix( 1 );
    }
    while( !t.empty() && ws( t.back() ) )
    {
        t.remove_suffix( 1 );
    }
    return t;
}

// suspicious-semicolon: the query also matches a normal `if(x) foo();` (the grammar gives both an
// expression_statement consequence). Keep ONLY an empty body — matched text trims to just ";" — the real bug.
bool isFilledIfBody( const rw::AstMatch& m )
{
    return m.tag == "suspicious-semicolon" && trimCaptureSpace( m.text ) != ";";   // non-empty body → not the bug → drop
}

// empty-catch: keep ONLY catch bodies whose trimmed text is empty (nothing but whitespace/braces).
// The captured node is the compound_statement — its text is "{...}"; trim and check for "{}".
bool isNonEmptyCatchBody( const rw::AstMatch& m )
{
    if( m.tag != "empty-catch" )
    {
        return false;
    }
    const std::string_view t = trimCaptureSpace( m.text );
    // After trimming, an empty body is "{}" or "{ }" (only whitespace between braces).
    if( t.size() < 2 || t.front() != '{' || t.back() != '}' )
    {
        return true; // malformed — drop
    }
    return !trimCaptureSpace( t.substr( 1, t.size() - 2 ) ).empty();   // non-whitespace inside → not empty → drop
}

// magic-number: drop literals that are:
//   (a) semantic -2..2 forms (universal idioms) or base-prefixed masks/protocol constants
//   (b) inside a const/constexpr variable initializer (that's exactly the right place for numbers)
//   (c) inside an enum body (enumerator values are naturally numeric)
// Keep only literals inside function/method bodies to limit noise.
// The enclosing symbol check (Function/Method) is the main guard. A file's text is read on the first
// literal that survives (a), once.
void dropUnflaggedMagicNumbers( const rw::IngestResult& ing, const EnclosingSymbolIndex& enclosing, std::vector<rw::AstMatch>& ms )
{
    std::vector<std::string> magicFileBytes( ing.files.size() );
    std::vector<char>        magicFileRead( ing.files.size(), 0 );
    const auto magicBytes = [ & ]( std::uint32_t fileId ) -> const std::string&
    {
        if( !magicFileRead[fileId] )
        {
            magicFileBytes[fileId] = rw::darkflags::readWhole( rw::diskPath( ing, fileId ) ).value_or( std::string() );
            magicFileRead[fileId] = 1;
        }
        return magicFileBytes[fileId];
    };
    std::erase_if( ms, [ & ]( const rw::AstMatch& m )
    {
        if( m.tag != "magic-number" )
        {
            return false;
        }
        if( isUniversalOrAllowlistedNumber( m.text ) )
        {
            return true;
        }
        const std::string& src = magicBytes( m.fileId );
        if( !src.empty() && isConstantInitializerNumber( src, m.startByte ) )
        {
            return true;
        }
        // must be inside a function/method body to be a magic-number finding
        const rw::Symbol* e = enclosing( m.fileId, m.startByte );
        return !e || ( e->kind != rw::SymKind::Function && e->kind != rw::SymKind::Method );
    } );
}

// #eq? rejected unequal assignment pairs inside tree-sitter, so the remaining captures arrive as
// lhs/rhs twins in byte order. Collapse every complete twin pair into one finding; unlike the old
// (file,line) bucket this cannot cross-wire two independent assignments sharing a source line.
// The collapsed findings go to the END of ms, sorted by (file, line) for determinism.
void collapseSelfAssignPairs( const rw::IngestResult& ing, std::vector<rw::AstMatch>& ms )
{
    std::vector<rw::AstMatch> saCaptured;
    for( const rw::AstMatch& m : ms )
    {
        if( m.tag == "self-assign" )
        {
            saCaptured.push_back( m );
        }
    }
    std::erase_if( ms, []( const rw::AstMatch& m ) { return m.tag == "self-assign"; } );
    std::vector<rw::AstMatch> saKeep;
    for( std::size_t i = 0; i + 1 < saCaptured.size(); i += 2 )
    {
        const rw::AstMatch& lhs = saCaptured[i];
        const rw::AstMatch& rhs = saCaptured[i + 1];
        if( lhs.fileId != rhs.fileId || lhs.text != rhs.text )
        {
            continue; // defensive: an incomplete/crossed capture pair is never evidence
        }
        const std::string expression( trimCaptureSpace( lhs.text ) );
        rw::AstMatch hit;
        hit.fileId    = lhs.fileId;
        hit.startByte = lhs.startByte;
        hit.endByte   = lhs.endByte;
        hit.line      = lhs.line;
        hit.tag       = "self-assign";
        hit.text      = expression + " = " + expression;
        saKeep.push_back( std::move( hit ) );
    }
    std::sort( saKeep.begin(), saKeep.end(), [ & ]( const rw::AstMatch& x, const rw::AstMatch& y )
    {
        if( ing.files[x.fileId] != ing.files[y.fileId] ) { return ing.files[x.fileId] < ing.files[y.fileId]; }
        return x.line < y.line;
    } );
    for( rw::AstMatch& hit : saKeep )
    {
        ms.push_back( std::move( hit ) );
    }
}

// Every --lint built-in finding, in its final deterministic order: the one grouped walk's rule captures
// (saturation recorded, post-filtered, self-assign twins collapsed), then the symbol-level checks, the
// unreachable-code sketch, and the three packs. Fills saturatedRules with the floors and allRuleNames with
// the packs' own rule names on the way.
std::vector<rw::AstMatch> collectBuiltInLintFindings( const rw::Config& cfg, const rw::IngestResult& ing, const EnclosingSymbolIndex& enclosing,
                                                      std::size_t lintMaxPerRule, std::vector<RuleCap>& saturatedRules,
                                                      std::vector<std::string>& allRuleNames )
{
    using namespace rw;
    const std::vector<AstQuerySpec> checks = builtInLintQueries();
    // The corpus text the one grouped walk read, kept alive for the symbol-level passes below so they
    // do not re-open the same files a second and third time. Lives exactly as long as this collection.
    std::vector<std::string>           corpusBytes;
    std::vector<std::vector<AstMatch>> grouped = builtInLintCaptures( ing, checks, corpusBytes, lintMaxPerRule );
    std::vector<AstMatch>              ms      = std::move( grouped[0] );
    recordSaturatedQueryRules( checks, ms, lintMaxPerRule, saturatedRules );
    std::erase_if( ms, isFilledIfBody );
    std::erase_if( ms, isNonEmptyCatchBody );
    dropUnflaggedMagicNumbers( ing, enclosing, ms );
    collapseSelfAssignPairs( ing, ms );

    // Symbol-level checks (S6-A): walk each Function/Method body — checks that need line-counting or
    // control-flow nesting depth, which a single tree-sitter @capture can't give without reparsing.
    // These produce AstMatch entries (same format) so they flow into the same XML tally/listing.
    //
    //   large-function    — body line-span (newlines in [sigEndByte, endByte)) > 80
    //   deep-nesting      — curly-brace nesting depth inside [sigEndByte, endByte) > 4
    //   inconsistent-return — mix of `return;` and `return <expr>;` in the same body
    //
    // Note: deep-nesting uses curly-brace depth as a proxy for control-flow depth (fast, no full reparse).
    // This correctly catches deeply nested if/for/while blocks because each adds a `{` in Allman/K&R style.
    // It can over-report on struct-initialiser nesting — acceptable, as those are also a complexity signal.
    { PROFILE_SCOPE_DESCRIBE( "lint: lintSymbolLevelChecks" );
    for( AstMatch& symHit : lintSymbolLevelChecks( ing, &corpusBytes ) )
    {
        ms.push_back( std::move( symHit ) );
    }
    }

    // unreachable-code (joern-lite CFG sketch): pure-syntactic intra-block dead-code — a statement
    // after an unconditional exit (return/break/continue/throw, +Python raise) in the SAME block.
    // Conservative: no dataflow, goto excluded, jump-target siblings stop the scan (no false positives
    // on code reached via a label or on `if(x) return; foo();` where foo() is a reachable sibling).
    // Already collected, sorted and capped: it rode the one grouped walk above as grouped[3] instead of
    // spending a fourth read + parse of the whole corpus on its own pool.
    {
        PROFILE_SCOPE_DESCRIBE( "lint: mergeUnreachable" );
        for( auto& h : grouped[3] )
        {
            ms.push_back( std::move( h ) );
        }
    }

    // The packs that live outside this function: the atoms-of-confusion pack (src/atoms.h), the
    // identifier-naming lens (src/naminglens.h) and the cache-friendliness pack (src/cachelint.h).
    // Each merges its own findings, its own floor disclosures and — for the packs whose rule list is
    // owned by the pack — its own rule names. All run here, so the sort below covers every built-in
    // finding regardless of its source.
    { PROFILE_SCOPE_DESCRIBE( "lint: mergeAtomsPack" ); mergeAtomsPack( ing, ms, saturatedRules, allRuleNames, std::move( grouped[1] ), lintMaxPerRule ); }
    { PROFILE_SCOPE_DESCRIBE( "lint: mergeNamingLens" ); mergeNamingLens( ing, ms, saturatedRules, cfg.namingLocals, &corpusBytes, lintMaxPerRule ); }
    { PROFILE_SCOPE_DESCRIBE( "lint: mergeCachePack" ); mergeCachePack( ing, ms, saturatedRules, allRuleNames, std::move( grouped[2] ), lintMaxPerRule ); }

    // Re-sort the combined findings (AST + symbol-level) for deterministic output.
    std::sort( ms.begin(), ms.end(), [ & ]( const AstMatch& x, const AstMatch& y )
    {
        if( ing.files[x.fileId] != ing.files[y.fileId] ) { return ing.files[x.fileId] < ing.files[y.fileId]; }
        if( x.startByte != y.startByte ) { return x.startByte < y.startByte; }
        return x.tag < y.tag;
    } );
    return ms;
}

// THE state one --lint / --lint-rules answer is assembled from, filled by runLintVerb's named steps in
// order — the built-in findings (with the packs' rule names and floors), then the user rules' findings,
// floors and uncompiled ids — and read whole by the emitting steps after it.
// LintOut = the unified finding shape so built-in tags and user rule ids emit identically (defined
// at file scope, above lintSymbolLevelChecks — dedupeLintFindings shares it). sev is empty for
// built-ins (facts, not severities); user findings carry their declared sev=.
struct LintFindingSet
{
    std::vector<std::string>  allRuleNames = builtInLintRuleNames();
    std::vector<RuleCap>      saturatedRules;   // see the RuleCap declaration at file scope for why the key is a PAIR
    std::vector<LintOut>      outs;
    std::vector<rw::LintRule> userRules;
    std::vector<std::string>  uncompiledUserRuleIds;   // §L10: main query compiled for NO grammar
};

// --lint-rules=DIR: load user YAML rules and run them through the SAME astQuery engine. Malformed
// files alert+skip inside the loader; a bad ts query alert+skips inside astQuery. Refuse (exit 1) ONLY
// if the flag was given but zero rules loaded (nothing to run = a user mistake worth surfacing), or a
// #match? predicate could not be decided. false ⇒ refused, the refusal already printed.
bool appendUserRuleFindings( const rw::Config& cfg, const rw::IngestResult& ing, std::size_t lintMaxPerRule, LintFindingSet& run )
{
    using namespace rw;
    run.userRules = loadLintRules( std::string( cfg.lintRulesDir ) );
    if( run.userRules.empty() )
    {
        lintPrintErr( "ripwire: --lint-rules={}: no rules loaded\n", cfg.lintRulesDir );
        return false;
    }
    const auto [ userFindings, saturatedUserRuleIds, uncompiledIds, regexRefused, regexUndecided ] = runLintRules( ing, run.userRules, lintMaxPerRule );
    if( refuseUndecidedMatchRegex( "--lint-rules", regexRefused, regexUndecided, undecidedPredicateFirstSite( cfg, ing, regexUndecided ),
                                   "rules loaded from " + std::string( cfg.lintRulesDir ) + " whose queries carry a #match?/#not-match? predicate: "
                                       + rulesWithMatchPredicate( run.userRules ) ) )
    {
        return false;
    }
    for( const LintFinding& f : userFindings )
    {
        run.outs.push_back( { f.fileId, f.startByte, f.line, f.id, f.severity, f.message } );
    }
    for( const std::string& id : saturatedUserRuleIds )
    {
        run.saturatedRules.push_back( { id, true } );
    }
    run.uncompiledUserRuleIds = uncompiledIds;
    return true;
}

// The one "is this rule in the answer" predicate of --lint-select / --lint-ignore: an inactive selection
// keeps every rule.
bool lintRuleSelected( const rw::lintcatalog::LintSelection& sel, std::string_view rule ) noexcept
{
    return !sel.active || rw::lintcatalog::lintSelectionKeeps( sel, rule );
}

// W3-S (2026-08-19): E6 found --lint emitting an UNCAPPED payload on a large corpus — 2,037,645 B /
// 6,169 findings (~330 B/finding, driven by long single-line minified text=) with no --help promise
// ("trims to fit") kept and no way for a caller to see it coming; every other verb in the catalog has
// a display default (--hotspots 40, --grep 100, …), --lint alone had none. Measured HERE before
// choosing the cap: this repo prints 367,924 B / 3,213 findings (~114 B/finding); a second, larger
// polyglot fixture (ripwire's pre-cutover ancestor, 1,033 tracked files) prints 254,445 B / 2,312 findings (~110 B/finding).
// kLintDefaultPayloadBytes=100,000 lands an order of magnitude under E6's pathological case while
// staying multiples of every other capped verb's default payload on this repo (--hotspots ~5.5 KB,
// --clones ~17 KB, --grep(100 hits) ~57 KB) — --lint's own facts are individually smaller so it earns
// a bigger budget. An explicit --limit=N always beats it (effectiveRowCap's existing rule), so a
// caller who already knew to page past a cap sees no change.
inline constexpr std::size_t kLintDefaultPayloadBytes = 100000;

// CL1 (outputceiling.h): the DEFAULT page's row budget, so the WHOLE answer — legend, root, one <rule> tally row per rule and
// the <f> rows — stays under kOutputCeilingChars. MEASURED on base 36a95d732 (GA1 DEV, one tree per repo): 9 of 11 default
// --lint answers printed over 30,000 characters (max 83,162), past the agent harness's inline limit.
// The reserve covers what is not a finding: the legend (579 B compact on Newtonsoft.Json; the full one ~3.7 KB), the root,
// and kLintTallyRowBytes per possible tally row (85 B on average there). lintFindingsWindow keeps kLintDefaultPayloadBytes as the
// upper bound. A page always holds at least one row, so a reserve past the ceiling still advances.
inline constexpr std::size_t kLintNonRowReserveBytes = 4000;
inline constexpr std::size_t kLintTallyRowBytes      = 90;
inline std::size_t lintPagePayloadBytes( std::size_t tallyRows ) noexcept
{
    const std::size_t reserve = kLintNonRowReserveBytes + kLintTallyRowBytes * tallyRows;
    return rw::kOutputCeilingChars > reserve ? rw::kOutputCeilingChars - reserve : 0;
}

// One <f> row's printed bytes, from above: the escaped text exactly (emitEscapedText grows & < > to 5/4/4 bytes), the
// rule, severity, path and enclosing name, plus a flat 40 for the tag markup and line number (26 B + the line's digits).
inline std::size_t lintRowBytes( const rw::IngestResult& ing, const EnclosingSymbolIndex& enclosing, const LintOut& m )
{
    std::size_t text = m.text.size();
    for( char ch : m.text )
    {
        text += ch == '&' ? 4 : ( ch == '<' || ch == '>' ) ? 3 : 0;
    }
    const rw::Symbol* e = enclosing( m.fileId, m.startByte );
    return text + m.rule.size() + m.sev.size() + rw::rootRelPath( ing, m.fileId ).size()   // #228: the row prints p= root-relative
         + ( e ? e->name.size() : 0 ) + 40;
}

// The tally rows a --lint answer can print: every built-in rule and the atoms and cache packs' rules (they join allRuleNames
// when their pass runs, not in builtInLintRuleNames), plus each user rule that found something (a user finding carries sev=). A user rule that found nothing also prints a row and is not counted here; the row estimate's margin (+40
// markup per finding, ~10 B over) covers a handful of them.
inline std::size_t lintTallyRowsBound( const std::vector<LintOut>& outs )
{
    std::vector<std::string_view> userRules;   // a handful of user rules at most: a linear membership test is the cheap one
    for( const LintOut& o : outs )
    {
        if( !o.sev.empty() && std::ranges::find( userRules, std::string_view( o.rule ) ) == userRules.end() )
        {
            userRules.emplace_back( o.rule );
        }
    }
    return builtInLintRuleNames().size() + std::size( rw::atoms::kAtomRuleNames ) + std::size( rw::cachelint::kCacheRuleNames ) + userRules.size();
}

// The <f> rows a --lint answer prints: the --limit page when the caller sized one, every row from --offset under --page-bytes=0
// (the whole answer, LT1), else the sorted run from --offset (0 on a bare call) that fits the page budget (lintPagePayloadBytes). CL1: --offset alone is a CONTINUATION of the default page, so
// it is byte-budgeted too — before, `--lint --offset=K` printed every row from K on, so the page after a capped default answer
// was larger than the answer it continued. Rows keep their final sorted order, so pages chain without a gap or a repeat.
rw::PageWindow lintFindingsWindow( const rw::Config& cfg, const rw::IngestResult& ing, const EnclosingSymbolIndex& enclosing, const std::vector<LintOut>& outs )
{
    if( cfg.pageLimit > 0 )
    {
        return rw::pageWindow( outs.size(), cfg.pageLimit, cfg.pageOffset );
    }
    const std::size_t begin = std::min<std::size_t>( cfg.pageOffset > 0 ? std::size_t( cfg.pageOffset ) : 0, outs.size() );
    if( rw::wholeAnswerAsked( cfg ) )
    {
        return rw::PageWindow{ begin, outs.size() };   // LT1: --page-bytes=0, the whole answer (from --offset=K when one was given)
    }
    // Byte-budget the default run. The stopping rule is bytes because a corpus with long text= rows (E6's vendored-bundle
    // case: 2,037,645 B / 6,169 findings) needs far FEWER rows to reach the same budget than a corpus of short rows does.
    const std::size_t budget           = std::min( lintPagePayloadBytes( lintTallyRowsBound( outs ) ), kLintDefaultPayloadBytes );   // the historic cap stays the upper bound
    std::size_t       bytesUsed        = 0;
    std::size_t       lintDefaultShown = 0;
    for( std::size_t i = begin; i < outs.size(); ++i )
    {
        const std::size_t rowBytes = lintRowBytes( ing, enclosing, outs[i] );
        if( lintDefaultShown > 0 && bytesUsed + rowBytes > budget )
        {
            break;   // the page already kept at least one row — stop BEFORE the overflow row
        }
        bytesUsed += rowBytes;
        ++lintDefaultShown;
    }
    return rw::PageWindow{ begin, begin + lintDefaultShown };
}

// CL1: the next page of a capped --lint answer, as one pasteable call — the run's own rule-shaping flags, then --offset=K
// (and --limit=N when the caller sized the page). "" when nothing is left. A user selection is kept AS TYPED, so the next
// page windows the same findings.
inline std::string lintPageNext( const rw::Config& cfg, std::size_t windowEnd, std::size_t total )
{
    if( windowEnd >= total )
    {
        return {};
    }
    std::string inv = cfg.lint ? "--lint" : "";
    const auto  add = [ & ]( const std::string& flag ) { inv += inv.empty() ? flag : " " + flag; };
    if( !cfg.lintRulesDir.empty() ) { add( rw::nextFlag( "--lint-rules=", cfg.lintRulesDir ) ); }
    if( !cfg.lintSelect.empty() )   { add( rw::nextFlag( "--lint-select=", cfg.lintSelect ) ); }
    if( !cfg.lintIgnore.empty() )   { add( rw::nextFlag( "--lint-ignore=", cfg.lintIgnore ) ); }
    if( cfg.lintMaxPerRule > 0 )    { add( "--lint-max-per-rule=" + std::to_string( cfg.lintMaxPerRule ) ); }
    if( cfg.namingLocals )          { add( "--naming-locals" ); }
    if( !cfg.withProfile.empty() )  { add( rw::nextFlag( "--with-profile=", cfg.withProfile ) ); }
    inv += crawlScopeFlags( cfg );
    return rw::pagedNext( inv, cfg.pageLimit, windowEnd );
}

// §P0.2 disclosure: which rules (if any) spent their whole per-rule budget, so their count= is a floor.
bool ruleFloored( const std::vector<RuleCap>& saturatedRules, std::string_view ruleName, bool isUserRule )
{
    return std::any_of( saturatedRules.begin(), saturatedRules.end(),
                        [ & ]( const RuleCap& rc ) { return rc.rule == ruleName && rc.isUserRule == isUserRule; } );
}

// The root's floor pair. H8 (capture-audit 2026-09-04, lens 1 F5): OR over the rules this document EMITS,
// never over every rule that saturated. `--lint-select=cache-` used to inherit findings_capped="1" from the
// UNSELECTED magic-number rule, so 398 had to be read as a floor when, by the legend's own definition, it
// was a total. Same predicate as the tally rows and the SARIF twin (lintRuleEmitted).
// knob-honesty-068: findingsNext is the call that counts the floored rules' rest, over the SAME emitted-rules
// predicate (H8).
struct LintFloors { bool anyRuleCapped = false; std::string findingsNext; };

LintFloors lintFloorsOf( const rw::Config& cfg, const std::vector<RuleCap>& saturatedRules, const rw::lintcatalog::LintSelection& lintSel,
                         std::size_t lintMaxPerRule )
{
    const auto lintRuleEmitted = [ & ]( const RuleCap& rc ) -> bool { return lintRuleSelected( lintSel, rc.rule ); };
    LintFloors floors;
    floors.anyRuleCapped = std::any_of( saturatedRules.begin(), saturatedRules.end(), lintRuleEmitted );
    floors.findingsNext  = lintFindingsNext( cfg, saturatedRules, lintRuleEmitted, lintMaxPerRule );
    ASSUME( floors.findingsNext.empty() != floors.anyRuleCapped, "findings_next= rides exactly the answers findings_capped=\"1\" floors (one predicate)" );
    return floors;
}

// §L7 root disclosure: inert_rules= (only when >0 — same "absent = nothing to say" convention as
// findings_capped=) and, only when --lint-select/--lint-ignore were given, selected="K of N" plus
// the raw select=/ignore= you passed, so a filtered zero is never confusable with an unfiltered one.
std::string lintRootExtraAttrs( const rw::Config& cfg, const LintAnswerView& view, std::size_t inertRuleCount, const rw::lintcatalog::LintSelection& lintSel )
{
    std::string lintRootExtra;
    if( inertRuleCount > 0 )
    {
        lintRootExtra += std::format( " inert_rules=\"{}\"", inertRuleCount );
    }
    if( lintSel.active )
    {
        lintRootExtra += std::format( " selected=\"{} of {}\"", lintSel.selectedCount, lintSel.totalCount );
        if( !cfg.lintSelect.empty() )
        {
            lintRootExtra += " select=\"" + view.ex( cfg.lintSelect ) + "\"";
        }
        if( !cfg.lintIgnore.empty() )
        {
            lintRootExtra += " ignore=\"" + view.ex( cfg.lintIgnore ) + "\"";
        }
    }
    // capture-audit 2026-09-04 (M16): a modifier's effect is stamped on the root the way --lint-select's
    // selected=/select= is — `--lint --naming-locals` moved the count 3717 -> 4898 on this repo with no
    // attribute saying why. Absent when the modifier is off (absent = nothing to say, as with inert_rules=).
    if( cfg.namingLocals )
    {
        lintRootExtra += " naming_locals=\"1\"";
    }
    // #157 (CodeRabbit on #331): the rule walk is astQueryGrouped, which skips every file ingest's nesting guard
    // refused — the same skip --match and --pattern disclose as nest_refused=, and the one the --skipped legend
    // says all three share. Without it here a refused .kt file vanished from every rule's count with no trace.
    // Absent when 0, like inert_rules=, so every lint answer over a corpus with no refusal is byte-identical.
    lintRootExtra += nestRefusedAttr( view.ing );
    return lintRootExtra;
}

// The --lint answer's legend comments: the main one always, then one per present-only root attribute
// (findings_next=, nest_refused=, the --with-profile heat columns) that this answer carries.
void emitLintLegends( const rw::Config& cfg, bool findingsFloored, bool nestRefused )
{
    // §P8 collision, documented not renamed — see the --grep legend above for the full reasoning.
    lintPrintOut( "<!-- ripwire lint: [AST]-only checks (descriptive facts, not gates). rule=the check; sev=user-rule severity; "
                "in=enclosing symbol NAME (the same spelling is a fan-in COUNT in for/pack-task/exemplar). "
                "A rule named atom-X is an atom of confusion (Gopstein, FSE 2017): a C-family shape that misleads READERS, C/C++/ObjC/CUDA only. "
                "Each rule is scanned under its OWN match budget, so no rule is ever starved by a noisier one. "
                "A rule that spends its whole budget carries count_capped=\"1\" — its count= is then a FLOOR (that rule's raw captures reached the "
                "per-rule budget; only its own matches can cap it); findings_capped=\"1\" on the root ⇒ at least one PRINTED rule row is a "
                "floor (never inherited from a rule lint-select/lint-ignore dropped), and the root then also carries counts_floor=\"1\" "
                "and capped=\"1\": findings= and total= are floors, rows exist that no page holds. "
                "Absent = nothing was capped and every count= is a total. raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it). "
                "next= on the root is that next page as one pasteable call: lint at offset=next_offset, with the rule-shaping flags this run was given. "
                "On the root, shown=/capped= are the ROW-COUNT pair (rows printed vs whether the DEFAULT payload byte-cap trimmed "
                "them, absent an explicit limit=) — a different fact from the per-rule count_capped=\"1\" above, which is a MATCH-BUDGET "
                "floor on one rule's own count=; findings= is the true total unless findings_capped=\"1\" floors it. "
                "A rule row's applicable=\"0\" ⇒ NONE of its registered languages (the lint-catalog listing) are present in this "
                "corpus at all — its count=\"0\" is structural inertness, never a measurement; the root's inert_rules=N tallies "
                "how many printed rows that is true for. lint-select=/lint-ignore=PREFIX[,...] narrow the printed rows to a "
                "family (e.g. cache-); the root then carries selected=\"K of N\" plus the raw select=/ignore= you passed. "
                "naming_locals=\"1\" on the root ⇒ the opt-in naming-locals modifier was on (the naming-* rules also read local "
                "variables inside already-flagged functions); absent ⇒ off, and the naming-* counts cover declarations only. "
                "Each rule row's own shown_rows=/rows_capped= is how many of THAT rule's rows fall inside the printed <f> window "
                "(the root's shown=/capped= trims a SORTED PREFIX of the combined findings, so a rule whose rows all sort past the "
                "cut carries shown_rows=\"0\" rows_capped=\"1\" while its count= stays the true total — never confuse a capped-away "
                "rule with one that measured zero); this is a DIFFERENT fact from the row's own count_capped=\"1\" above (that rule's "
                "own raw-capture stream hit its per-rule match budget) — the two can disagree on the same row. "
                "A lint-rules row's compiled=\"0\" ⇒ that rule's tree-sitter QUERY failed to compile for every linked grammar (a "
                "malformed or misspelled pattern) — its count=\"0\" never ran at all, a different claim from applicable=\"0\" above "
                "(a well-formed query whose declared language just is not in this corpus) and from an ordinary count=\"0\" (a "
                "well-formed query that ran and found nothing); absent ⇒ the query compiled. "
                "The rules that found nothing print no rule row: ONE <zero_rules> row after the counted rows names them all — n= how many, "
                "ran= those that ran on a language this corpus holds and matched nothing (a measured zero), inert= those none of whose "
                "languages are here (applicable=\"0\": structural, never a clean bill); every selected rule is named once, on its row or there. "
                "ran_unread_for_lang=rule:lang,... names a ran= rule that never read that language here: its zero is not measured there. "
                "<f> rows run most important first: files nobody here authors (a tool, vendored or generated path, a minified file, a "
                "bundle) last; then rule severity, error before warn before info; then source files before test, bench and fixture files; "
                "then the file's place in the map's PageRank order; then path and line. page-bytes=0 prints every row in one answer. -->" );
    if( findingsFloored )
    {
        // present-only (absent ⇒ nothing floored), like the nest_refused= clause below; compactlegend.h restates it
        lintPrintOut( "<!-- lint findings_next= on the root is the one call that counts the floored rules' rest: only the rules "
                    "that carry count_capped=\"1\", under a 10x per-rule budget (the lint-max-per-rule flag; the default budget is a "
                    "runaway guard, not a target); a re-run still floored names its own. -->" );
    }
    if( nestRefused )
    {
        lintPrintOut( "<!-- lint nest_refused= on the root counts corpus files a pre-parse nesting guard refused before any rule's walk "
                    "could reach them, so no count= includes them; the count is corpus-wide, not narrowed to a language any rule here "
                    "declares, so some of it was never going to be read by lint regardless; see the skipped verb's why=\"nest-refused\" "
                    "rows for which. -->" );
    }
    if( !cfg.withProfile.empty() )
    {
        lintPrintOut( "<!-- with-profile: heat_* on a finding = MEASURED inclusive totals of the joined #PROF_TSV scope — the nearest "
                    "PROFILE_SCOPE site at/above the finding inside its own enclosing symbol. Columns are whatever counter tier the "
                    "profiled run armed; an ABSENT heat column was not measured, never zero. heat_joined= on the root counts annotated "
                    "findings; 0 is honest (no finding sits inside a profiled scope), never an error. -->" );
    }
}

// LT1: the rules that found nothing, folded into ONE row after the counted ones — <zero_rules n= ran= inert=/>. The honesty rule
// still holds (what was checked and found nothing is SAID, never omitted): every selected rule is named exactly once, either on
// its own <rule> row or here. ran= names the rules that ran on a language this corpus holds and matched nothing (a measured
// zero); inert= the rules none of whose languages are here (what a row's applicable="0" said: structural, never a clean bill).
// MEASURED on GA1 DEV ga-eslint-01 (parent dfc8d95fd): 31 of 39 <rule> rows were count="0". A user rule whose query compiled for
// no grammar keeps its own row (compiled="0" — it never ran, a different claim from either list).
struct ZeroRuleFold
{
    std::size_t n = 0;
    std::string ran, inert, unread;   // unread: rule:lang pairs — a ran= zero that a language here was never read for
    void add( std::string_view name, bool applicable )
    {
        std::string& to = applicable ? ran : inert;
        to += to.empty() ? "" : ",";
        to += name;
        ++n;
    }
    // true (and the name folded) when the rule found nothing; false: the caller prints its row
    bool foldIfZero( std::string_view name, std::uint32_t count, bool applicable )
    {
        if( count == 0 )
        {
            add( name, applicable );
        }
        return count == 0;
    }
    // a ran= zero whose catalog row cannot read some language this corpus holds (LintCatalogRow::unreadMask): one rule:lang pair each
    void noteUnread( std::string_view name, std::uint32_t unreadHere )
    {
        for( rw::Lang l : rw::lintcatalog::kCatalogLangs )
        {
            if( ( unreadHere & rw::langBit( l ) ) != 0 )
            {
                unread += unread.empty() ? "" : ",";
                unread.append( name ).append( ":" ).append( rw::langTag( l ) );
            }
        }
    }
    void emit() const
    {
        if( n > 0 )
        {
            lintPrintOut( "<zero_rules n=\"{}\"{}{}{}/>", n, ran.empty() ? std::string() : " ran=\"" + ran + "\"", inert.empty() ? std::string() : " inert=\"" + inert + "\"",
                          unread.empty() ? std::string() : " ran_unread_for_lang=\"" + unread + "\"" );
        }
    }
};

// The user rules' half of emitLintRuleTally (declaration order): a row per selected rule that found something or whose query
// compiled for no grammar (compiled="0" — it never ran, so it is never folded as a zero); the rest fold into `zeros`.
void emitUserRuleTally( const LintAnswerView& view, const LintFindingSet& run, const rw::lintcatalog::LintSelection& lintSel, rw::PageWindow lintPage,
                        std::uint32_t corpusLangs, ZeroRuleFold& zeros )
{
    for( const rw::LintRule& r : run.userRules )
    {
        if( !lintRuleSelected( lintSel, r.id ) )
        {
            continue;
        }
        const RuleTally   rt         = tallyLintRule( run.outs, r.id, /*wantSevEmpty=*/false, lintPage );
        const bool        applicable = ( rw::langBit( r.lang ) & corpusLangs ) != 0;
        const bool        compiled   = std::find( run.uncompiledUserRuleIds.begin(), run.uncompiledUserRuleIds.end(), r.id ) == run.uncompiledUserRuleIds.end();
        if( compiled && zeros.foldIfZero( view.ex( r.id ), rt.count, applicable ) )
        {
            continue;
        }
        const std::string sevEx      = view.ex( r.severity );
        printLintRuleTallyRow( view.ex( r.id ), &sevEx, rt.count, rt.shown, ruleFloored( run.saturatedRules, r.id, true ), applicable, compiled );
    }
}

// One <rule> tally row per SELECTED rule that found something — the built-ins (declaration order, only under --lint) then the
// user rules (emitUserRuleTally) — then ONE <zero_rules> row naming every selected rule that found nothing, so the tally order
// is deterministic and a deselected rule has no row and no name at all (it can never look like a checked-and-empty rule).
void emitLintRuleTally( const rw::Config& cfg, const LintAnswerView& view, const LintFindingSet& run, const rw::lintcatalog::LintSelection& lintSel,
                        rw::PageWindow lintPage, std::uint32_t corpusLangs )
{
    ZeroRuleFold zeros;
    if( cfg.lint )
    {
        for( const std::string& rn : run.allRuleNames )
        {
            if( !lintRuleSelected( lintSel, rn ) )
            {
                continue;
            }
            const RuleTally rt = tallyLintRule( run.outs, rn, /*wantSevEmpty=*/true, lintPage );
            const rw::lintcatalog::LintCatalogRow* catRow = rw::lintcatalog::lintCatalogFind( rn );
            const bool applicable = catRow == nullptr || ( catRow->langMask & corpusLangs ) != 0;
            if( zeros.foldIfZero( rn, rt.count, applicable ) )
            {
                if( applicable && catRow != nullptr )
                {
                    zeros.noteUnread( rn, catRow->unreadMask & corpusLangs );
                }
                continue;
            }
            printLintRuleTallyRow( rn, nullptr, rt.count, rt.shown, ruleFloored( run.saturatedRules, rn, false ), applicable );
        }
    }
    emitUserRuleTally( view, run, lintSel, lintPage, corpusLangs, zeros );
    zeros.emit();
}

// The <f> rows inside the window: a built-in finding keeps its bare shape (no sev=), a user finding carries
// sev=; either one gains the --with-profile heat attributes when they were joined.
void emitLintFindingRows( const LintAnswerView& view, const std::vector<LintOut>& outs, rw::PageWindow lintPage, const std::vector<std::string>& heatByFinding )
{
    for( std::size_t findingIndex = lintPage.begin; findingIndex < lintPage.end; ++findingIndex )
    {
        const LintOut&    m    = outs[ findingIndex ];
        const rw::Symbol* e    = view.enclosing( m.fileId, m.startByte );
        const std::string heat = heatByFinding.empty() ? std::string() : heatByFinding[ findingIndex ];
        if( m.sev.empty() )
        {
            lintPrintOut( "<f rule=\"{}\" p=\"{}:{}\" in=\"{}\"{}>", view.ex( m.rule ), view.ex( view.rowPath( m.fileId ) ), m.line, e ? view.ex( e->name ) : "", heat );
        }
        else
        {
            lintPrintOut( "<f rule=\"{}\" sev=\"{}\" p=\"{}:{}\" in=\"{}\"{}>", view.ex( m.rule ), view.ex( m.sev ), view.ex( view.rowPath( m.fileId ) ), m.line,
                        e ? view.ex( e->name ) : "", heat );
        }
        emitEscapedText( m.text );
        lintPrintOut( "</f>" );
    }
}

// --lint (built-in checks) and/or --lint-rules=DIR (user rules): collect, select, order, window, then emit
// as SARIF or as the native <lint> document.
int runLintVerb( const MainDispatch& d, const LintAnswerView& view )
{
    using namespace rw;
    const Config&       cfg = d.cfg;
    const IngestResult& ing = d.ing;
    // knob-honesty-068: the per-rule budget this run spends (--lint-max-per-rule=N, else kLintMaxPerRule)
    const std::size_t lintMaxPerRule = rw::lintMaxPerRuleOf( cfg.lintMaxPerRule );

    LintFindingSet run;
    if( cfg.lint )   // built-in [AST] checks only run with --lint; --lint-rules alone emits user findings only
    {
        std::vector<AstMatch> builtIns = collectBuiltInLintFindings( cfg, ing, view.enclosing, lintMaxPerRule, run.saturatedRules, run.allRuleNames );
        run.outs.reserve( builtIns.size() );
        for( AstMatch& m : builtIns )
        {
            run.outs.push_back( { m.fileId, m.startByte, m.line, std::move( m.tag ), std::string(), std::move( m.text ) } );
        }
    }
    if( !cfg.lintRulesDir.empty() && !appendUserRuleFindings( cfg, ing, lintMaxPerRule, run ) )
    {
        return 1;
    }

    // --lint-select=PREFIX[,...] / --lint-ignore=PREFIX[,...]: resolved HERE, not in validateConfig,
    // because a PREFIX can legitimately name a user rule id that --lint-rules=DIR has only just
    // loaded above. See resolveLintSelection's own header for the pool it validates against.
    const std::optional<rw::lintcatalog::LintSelection> lintSelOpt = resolveLintSelection( cfg, run.userRules );
    if( !lintSelOpt )
    {
        return 1;   // refusal already printed
    }
    const rw::lintcatalog::LintSelection& lintSel = *lintSelOpt;
    std::erase_if( run.outs, [ & ]( const LintOut& o ) { return !lintRuleSelected( lintSel, o.rule ); } );

    // Final deterministic order over the COMBINED set: most important first (LT1), then the old total order — see
    // sortLintRows for the keys and why the tie-break runs all the way out to the row's own text.
    sortLintRows( ing, run.outs );
    // §P6.1: collapse rows that would render byte-identically (see dedupeLintFindings above for why —
    // two genuinely different AST captures, e.g. the same magic-number value spelled twice on one line,
    // can share the same rule/file:line/enclosing-symbol/text because the row carries no column).
    run.outs = dedupeLintFindings( view.enclosing, std::move( run.outs ) );
    rankLintRowsByImportance( lintRowOrder( ing, d.g ), run.outs );   // LT1: most important first, the order above kept inside each group

    const PageWindow  lintPage   = lintFindingsWindow( cfg, ing, view.enclosing, run.outs );
    const std::size_t shownCount = lintPage.end - lintPage.begin;
    const LintFloors  floors     = lintFloorsOf( cfg, run.saturatedRules, lintSel, lintMaxPerRule );

    // §L7: per-rule LANGUAGE applicability — a rule whose registered languages (lintcatalog.h) never
    // intersect the corpus' own languages is not "measured zero", it is structurally inert here.
    // Applicability is per-LANGUAGE granularity (does the corpus contain ANY file of a language this
    // rule's grammar could ever satisfy), never per-file-content — a rule can be "applicable" and
    // still find nothing. See computeLintApplicability's own header for why it lives outside this function.
    const LintApplicability lintApplicability = computeLintApplicability( ing, cfg.lint, run.allRuleNames, run.userRules, lintSel );

    // --sarif: `outs` re-serialized as SARIF instead of the native XML below (emitRunLintSarif above).
    // validateConfig already refused this alongside --match / --with-profile / paging.
    if( cfg.sarif )
    {
        emitRunLintSarif( d, run.allRuleNames, run.userRules, run.saturatedRules, run.outs, lintSel, lintApplicability.corpusLangs, view.enclosing );
        return 0;
    }

    // --with-profile join, lifted into buildHeatAnnotations: per-finding heat_* attribute strings
    // index-aligned with `outs`, + the root attribute.
    std::pair<std::vector<std::string>, std::string> heat;   // (heatByFinding, heatJoinedAttr)
    if( !cfg.withProfile.empty() )
    {
        auto joined = buildHeatAnnotations( cfg.withProfile, ing, run.outs, view.enclosing );
        if( !joined )
        {
            return 1;   // refusal already printed — never join nothing silently
        }
        heat = std::move( *joined );
    }

    const std::string lintRootExtra = lintRootExtraAttrs( cfg, view, lintApplicability.inertRuleCount, lintSel );
    emitLintLegends( cfg, !floors.findingsNext.empty(), ing.crawlSkips.nestRefusedFiles > 0 );
    // §P8 vocabulary (see src/pageview.h, THE TRUNCATION VOCABULARY, rule 3): --lint ESTABLISHED the
    // six-attribute paging block that pageDisclosure() now serves to every other paging verb, but its
    // own hand-rolled copy never grew the capped= bit pageDisclosure emits, so the verb that defined
    // the shape was the one verb that did not spell it — fixed here by calling the shared helper
    // instead of hand-rolling a second copy (W3-S: this is also what lets the default byte cap
    // disclose shown=/capped= on the UNPAGED path, which the old hand-rolled `else` branch could
    // not do at all). discloseCap=true unconditionally, same as every other default-capped verb
    // (--impact, --hotspots, …): pageDisclosure only adds the paging half (total=/has_more=/
    // next_offset=/offset=/limit=) when --limit/--offset was actually given, so an un-paged, un-capped
    // run (a small corpus under kLintDefaultPayloadBytes) is byte-identical to before this change.
    // Distinct from findings_capped= below, which is rule 4's FLOOR marker on the total itself.
    char lintPageBuf[ kPageDisclosureCap ];
    lintPrintOut( "<lint findings=\"{}\"{}{}{}{}{}{}>", run.outs.size(),
                pageDisclosure( lintPageBuf, sizeof( lintPageBuf ), shownCount, run.outs.size(), lintPage.end,
                               cfg.pageLimit, cfg.pageOffset, /*discloseCap=*/true, kXmlPageSyntax,
                               /*collectionCapped=*/ floors.anyRuleCapped ),   // H8: a floored rule floors findings=
                floors.anyRuleCapped ? " findings_capped=\"1\"" + rw::nextAttrXml( floors.findingsNext, "findings_next" ) : std::string(),
                heat.second, lintRootExtra, view.rootAttr, rw::nextAttrXml( lintPageNext( cfg, lintPage.end, run.outs.size() ) ) );
    emitLintRuleTally( cfg, view, run, lintSel, lintPage, lintApplicability.corpusLangs );
    emitLintFindingRows( view, run.outs, lintPage, heat.first );
    lintPrintOut( "</lint>" );
    return 0;
}

// The lint verb family's dispatcher: --lint-catalog needs no corpus; --match, --pattern and --lint /
// --lint-rules all ride the shared AST-query pass and annotate each hit with its enclosing symbol, so they
// share one LintAnswerView and split into their own verbs. nullopt ⇒ none of the family's flags was given.
std::optional<int> runLint( const MainDispatch& d )
{
    const rw::Config& cfg = d.cfg;
    if( cfg.lintCatalog )
    {
        return emitLintCatalog();
    }
    const bool lintFamilyAsked = !cfg.match.empty() || !cfg.pattern.empty() || cfg.lint || !cfg.lintRulesDir.empty();
    if( !lintFamilyAsked )
    {
        return std::nullopt;
    }
    const LintAnswerView view( cfg, d.ing );
    if( !cfg.match.empty() )
    {
        return runMatchVerb( cfg, view );
    }
    if( !cfg.pattern.empty() )
    {
        return runPatternVerb( cfg, view );
    }
    return runLintVerb( d, view );
}

}   // namespace — verbs_lint.h section of main.cpp
