#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include <string_view>       // %.*s (precision, pointer) collapses to one view


// darkflags.h — `--flags`, the DARK-CONTENT DASHBOARD.
// Evidence: twice in one day an owner asked "why don't I see X?" and the answer both times was that X ships
// COMPILED OUT — a `#ifndef F / #define F 0` header gate, a CMake `option()`, or a `getenv()` read that
// nothing sets. That question has no verb: `--grep` finds the gate's spelling but not its DEFAULT, not how
// much code hangs off it, and not the second place that overrides it. One call should answer "what is built
// but dark in this repo".
//
// Three gate patterns, one report:
//   compile — `#ifndef NAME` immediately followed by `#define NAME VALUE` (the build-dark-then-flip idiom:
//             the guard is what lets `-DNAME=1` win from the command line without editing the header).
//   cmake   — `option( NAME "doc" ON|OFF )` in CMakeLists.txt / *.cmake.
//   env     — `getenv("NAME")` / `std::getenv` / Python `os.environ.get` / `os.getenv` / JS/TS `process.env.NAME`. Default: unset.
//
// ── the override rule (the actual bug this verb catches) ─────────────────────────────────────────────────
// A name is routinely BOTH a header gate defaulting to 0 AND a CMake option defaulting to ON — the header
// says dark, the build says lit, and the header is what a reader greps. The CMake option WINS here, because
// it is what the build actually passes on the command line, and the loser is still reported as an <also/>
// row so the contradiction is visible rather than resolved silently.
//
// ── guarded size ─────────────────────────────────────────────────────────────────────────────────────────
// A gate's weight is how much code it turns off: every `#if`-family region whose condition MENTIONS the gate
// is counted, along with the lines inside it, tracking nesting so an inner `#if` cannot close an outer one.
// This is a lexical region count, not a preprocessor evaluation — see the LIMITS note in the help text.
//
// Determinism: files come from the caller's already-sorted ingest file list plus a sorted CMake walk; gates
// iterate in name order; every site list is sorted by (path, line). No wall clock, no hashing of addresses.

#include "model.h"
#include "ingest.h"             // kCrawlSkipDirs / isSkippedCrawlDir — the SHARED crawl denylist
#include "arch.h"               // relForHash
#include "serialize.h"          // escapeXml
#include "docparse.h"           // lowerExtOf / isDocExtension — which files are PROSE, not code
#include "pageview.h"           // §P8: pageWindow / effectiveRowCap / secondaryCutAttrs — the ONE paging contract
#include "nextverb.h"           // P3: nextAttrXml — the ONE pasteable follow-up a cut root carries
#include "infra/Diagnostics.h"  // DISCLOSE
#include "infra/sortutil.h"     // svLess — the portable string_view order (portablebuildcheck #6b)
#include "infra/tablelookup.h"  // findByField — the shell keyword table
#include "infra/shellword.h"   // trimView / shellIsRedirect — shared with shstatus.h (one copy)

#include "btree.hpp"      // gtl::btree_map — sorted iteration (house rule: never std::map)

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <memory>
#include <numeric>
#include <optional>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace rw
{
namespace darkflags
{

// 64 MiB — past this a "source" file is generated data. A runaway guard, not a filter: GitHub warns at 50 MB and refuses
// 100 MB, and the crawl's own default ceiling (--max-file-size, 4 MB) drops a file long before this one does. A file
// either ceiling drops is counted in oversize= on the root (#699): gates= is then a floor, the other counts incomplete.
constexpr std::size_t kMaxFlagFileBytes = 67108864;   // 64 MiB read cap; a file past it counts in oversize= (#699)
// Every OTHER readWhole caller (--doc-drift, subject anchors, lint, layout, field uses, ...) keeps the 4 MiB read cap its
// legend names ("unreadable or over 4 MiB"): #699 raised the --flags cap only, so computeFlags passes kMaxFlagFileBytes.
constexpr std::size_t kMaxReadWholeBytes = 4194304;   // 4 MiB read cap for every verb but --flags; a file past it is disclosed unread
constexpr std::size_t kMaxSitesShown    = 8;          // <read> sites per gate; a DEFAULT, raisable by --limit=N (effectiveRowCap), lifted by --detail
constexpr std::size_t kMaxEnvNameLen    = 128;        // longest plausible environment-variable name

enum class GateKind : std::uint8_t { Compile = 0, CMake, Env };
inline constexpr std::size_t kGateKindCount = static_cast<std::size_t>( GateKind::Env ) + 1;
static_assert( enumCountIsExact<GateKind, kGateKindCount>(), "kGateKindCount must name the LAST GateKind — move it with the append" );

inline constexpr const char* kGateKindTag[] = { "compile", "cmake", "env" };
static_assert( std::size( kGateKindTag ) == kGateKindCount, "kGateKindTag is indexed by GateKind — one tag per enumerator" );

inline const char* gateKindTag( GateKind k ) noexcept { return kGateKindTag[ std::size_t( k ) ]; }

// ── the Bash read FORM (the shell env lane, harvestShellLine below) ────────────────────────────────────────
// A getenv call has one shape; a Bash parameter expansion has eight, and they say different things about the
// caller's obligation: `${X:?}` dies when X is missing, `${X:-d}` supplies its own default, `${X:+w}` and
// `[[ -n "$X" ]]` only ASK whether it is set. A contract check that joins a script's reads against what its
// caller supplies needs that distinction per site, so every Bash read carries it; every other lane's read
// carries ShellForm::None and emits exactly the bytes it always did.
enum class ShellForm : std::uint8_t { None = 0, Plain, Required, Default, UnsetDefault, SetTest, Assign };
inline constexpr std::size_t kShellFormCount = static_cast<std::size_t>( ShellForm::Assign ) + 1;
static_assert( enumCountIsExact<ShellForm, kShellFormCount>(), "kShellFormCount must name the LAST ShellForm — move it with the append" );

// `${X:?}`/`${X?}` required · `${X:-d}` default · `${X-d}` unset-default · `${X:+w}`/`${X+w}`/`-n`/`-z` settest ·
// `${X:=d}`/`${X=d}` assign (a default that is also written back) · `$X`/`${X}` plain
inline constexpr const char* kShellFormTag[] = { "", "plain", "required", "default", "unset-default", "settest", "assign" };
static_assert( std::size( kShellFormTag ) == kShellFormCount, "kShellFormTag is indexed by ShellForm — one tag per enumerator" );

struct ShellRead
{
    ShellForm   form = ShellForm::None;
    bool        hasOperator = false;   // the expansion carried an operator (`:-`, `?`, `+`, …): colon= is meaningful
    bool        isColon = false;       // the `:` spelling — an EMPTY value counts as unset
    bool        hasDefault = false;    // `-` / `:-` / `=` / `:=`: def holds the literal word, possibly ""
    char        test = 0;              // 'n' / 'z': the expansion is the operand of a `-n` / `-z` test
    std::string def;
    // #1016: the nearest pass-through write in effect at this read (`X="${X:-${Y:-}}"` before `${X:?}`), so the value
    // read is the caller's X OR that write's default. after: its line (0 = no pass-through reaches the read). orNames:
    // the other names its default reads, sorted, shared by every read that write reaches (one list per write, not one
    // per read: a long default before many reads must not multiply). orLiteral: that default can never be empty.
    std::uint32_t                                   after = 0;
    bool                                            orLiteral = false;
    std::shared_ptr<const std::vector<std::string>> orNames;
};

inline const std::vector<std::string>& shellOrNames( const ShellRead& sh ) noexcept
{
    static const std::vector<std::string> none;
    return sh.orNames ? *sh.orNames : none;
}

struct Site
{
    std::string   path;
    std::uint32_t line = 0;
    ShellRead     sh;                  // Bash read sites only; form None everywhere else
};

// (path, line) first — the order every reader of a site list relies on — then the Bash form, so two different
// expansions of one name on one line keep a total, deterministic order instead of whatever std::sort left.
inline auto siteKey( const Site& s )
{
    return std::tie( s.path, s.line, s.sh.form, s.sh.hasOperator, s.sh.isColon, s.sh.test, s.sh.hasDefault, s.sh.def, s.sh.after, s.sh.orLiteral, shellOrNames( s.sh ) );
}
inline bool siteLess( const Site& a, const Site& b ) { return siteKey( a ) < siteKey( b ); }
inline bool siteSame( const Site& a, const Site& b ) { return siteKey( a ) == siteKey( b ); }

// One `#if`-family region whose condition mentions a gate, kept as a SPAN rather than folded straight into
// the counters. `--flags` only ever prints the counts, but `--flip` (flipimpact.h) needs the span itself to
// ask "which indexed SYMBOLS sit inside the code this gate turns on" — a question the count cannot answer.
// Additive: nothing in the `--flags` output reads this.
struct Region
{
    Site          site;             // the `#if` line that opens the region
    std::uint32_t lines = 0;        // lines strictly INSIDE it (the same number folded into guardedLines)
};

inline std::uint32_t regionEndLine( const Region& r ) noexcept { return r.site.line + r.lines + 1; }   // the `#endif`

struct Gate
{
    std::string       name;
    GateKind          kind = GateKind::Compile;   // the WINNING kind (cmake beats compile — see the header note)
    std::string       def;                        // the winning default, as written ("0" / "ON" / "unset")
    Site              defSite;
    bool              hasAlso = false;            // the same name also declared by the losing pattern
    GateKind          alsoKind = GateKind::Compile;
    std::string       alsoDef;
    Site              alsoSite;
    std::uint32_t     regions = 0;                // `#if`-family regions whose condition mentions this gate
    std::uint32_t     guardedLines = 0;           // lines inside them
    std::vector<Site> reads;                      // every site that TESTS the gate (#if / getenv / cmake use)
    std::vector<Region> regionSpans;              // the SAME regions as spans (sorted by path,line) — `--flip` only

    // Alias chain: `#define CANYON_RRF_WALLS CANYON_RRF_ALL` makes WALLS an alias OF ALL. A master switch
    // spelled that way guards nothing directly, so without the roll-up below it reports regions=0/loc=0 —
    // technically true and completely misleading, since flipping it is what lights every child's code.
    std::string       aliasOf;                    // this gate's default IS another gate's name (the ROOT of the chain)
    std::string       aliasParent;                // the IMMEDIATE `#define CHILD PARENT` link — equals aliasOf on a
                                                  // 2-level chain, differs on A->B->C (aliasOf=C, aliasParent=B).
                                                  // `--flip` walks THIS to build the family a flip actually lights:
                                                  // flipping B must light A, which the root-only link cannot express.
    std::uint32_t     aliasCount = 0;             // (on the PARENT) how many gates alias to it
    std::uint32_t     aliasRegions = 0;           // (on the PARENT) regions its aliases guard
    std::uint32_t     aliasLines = 0;             // (on the PARENT) lines those regions hold

    // The shell env lane: every Bash site that ASSIGNS this name (`X=`, `export X=`, `local X`, `read X`, …),
    // repo-wide. A Bash read that FOLLOWS a write in its own file is the script's own state and is not a read
    // at all; the writes are still listed so a consumer joining a script against the files it sources can see
    // that a library set the name, which one file's lexical order cannot.
    std::vector<Site> writes;
    bool              isShellOnly = true;         // every declaration came from the shell lane (no getenv, #define, option())
    bool              isAmbient = false;          // kind env, a Bash read, and a name Bash or the login sets (kAmbientEnvNames)
};

// A gate is DARK when its effective default keeps the guarded code out of the build: 0/OFF/FALSE/NO/unset.
// Anything else (1, ON, a version number, a path) is live. Case-insensitive: CMake accepts ON/on/On.
inline bool isDarkDefault( std::string_view v )
{
    std::string low;
    low.reserve( v.size() );
    for( char c : v )
    {
        low.push_back( char( std::tolower( (unsigned char)c ) ) );
    }
    return low.empty() || low == "0" || low == "off" || low == "false" || low == "no" || low == "unset";
}

// ── lexical helpers ──────────────────────────────────────────────────────────────────────────────────────

inline bool identByte( unsigned char c ) noexcept { return std::isalnum( c ) || c == '_'; }

// `hay[at, at+len)` is a WHOLE word (not flanked by identifier bytes) — so `Foo` never matches `FooBar` /
// `myFoo`. Lives HERE, beside identByte, because three modules need the same test on raw file text:
// layout.h's declaration scanner, flipimpact.h's value lane, and the harvest below.
inline bool wholeWordAt( std::string_view hay, std::size_t at, std::size_t len ) noexcept
{
    if( at > 0 && identByte( (unsigned char)hay[at - 1] ) )
    {
        return false;
    }
    if( at + len < hay.size() && identByte( (unsigned char)hay[at + len] ) )
    {
        return false;
    }
    return true;
}

// Does byte `at` of `hay` sit inside a `/* … */` opened on an earlier line? The last opener before it is newer than the last
// closer. A `/*` inside a string or a `//` comment reads as an opener too: the scan then claims nothing, the safe direction.
// One forward pass (LEXDEF-ONEPASS, CodeRabbit #630): the candidate lines firstLineWhere hands over ascend, so each query
// reads only the bytes since the previous one (plus one byte, for a delimiter straddling the boundary) instead of an rfind
// over the whole prefix per line — quadratic on a 4 MiB `//`-only header with tens of thousands of mentions. Shared by
// degradedscan.h lexicalDefHit and subjectanchor.h opensScopeNamed.
class BlockCommentState
{
public:
    explicit BlockCommentState( std::string_view hay ) noexcept : hay_( hay ) {}

    // `at` must not decrease between calls (firstLineWhere's candidates ascend).
    bool insideAt( std::size_t at ) noexcept
    {
        at = std::min( at, hay_.size() );
        DASSERT( at >= scanned_ );
        if( at > scanned_ )
        {
            // An occurrence counts once both its bytes lie before `at`: one starting at scanned_ - 1 was not whole before.
            const std::size_t      from   = scanned_ == 0 ? 0 : scanned_ - 1;
            const std::string_view window = hay_.substr( from, at - from );
            if( const std::size_t o = window.rfind( "/*" ); o != std::string_view::npos )
            {
                lastOpen_ = from + o;
            }
            if( const std::size_t c = window.rfind( "*/" ); c != std::string_view::npos )
            {
                lastClose_ = from + c;
            }
            scanned_ = at;
        }
        return lastOpen_ != std::string_view::npos && ( lastClose_ == std::string_view::npos || lastClose_ < lastOpen_ );
    }

private:
    std::string_view hay_;
    std::size_t      scanned_   = 0;
    std::size_t      lastOpen_  = std::string_view::npos;
    std::size_t      lastClose_ = std::string_view::npos;
};

// An IDENTIFIER-shaped run: a letter or underscore, then identifier bytes only, with a length in
// [minLen, maxLen]. Lives beside identByte because more than one lane needs the identical test —
// docdrift's doc-name filter (identOk) and this file's env-name filter, where it is the whole reason
// `,`, `, `, `" sym="` and `CANYON_*` cannot be gates: nothing else can name an environment variable.
inline bool isIdentShaped( std::string_view s, std::size_t minLen, std::size_t maxLen ) noexcept
{
    if( s.size() < minLen || s.size() > maxLen )
    {
        return false;
    }
    if( !( std::isalpha( (unsigned char)s[0] ) || s[0] == '_' ) )
    {
        return false;
    }
    for( char c : s )
    {
        if( !identByte( (unsigned char)c ) )
        {
            return false;
        }
    }
    return true;
}

inline bool endsWithView( std::string_view s, std::string_view suffix ) noexcept
{
    return s.size() >= suffix.size() && s.compare( s.size() - suffix.size(), suffix.size(), suffix ) == 0;
}

// Offset of the first WHOLE-WORD occurrence of `word` in `hay`, or npos. containsWord is the yes/no form;
// a caller that must read what sits to the LEFT of the hit (flipimpact's binding declarator) needs WHERE.
inline std::size_t firstWordAt( std::string_view hay, std::string_view word ) noexcept
{
    if( word.empty() )
    {
        return std::string_view::npos;
    }
    for( std::size_t at = hay.find( word ); at != std::string_view::npos; at = hay.find( word, at + 1 ) )
    {
        if( wholeWordAt( hay, at, word.size() ) )
        {
            return at;
        }
    }
    return std::string_view::npos;
}

inline bool containsWord( std::string_view hay, std::string_view word ) noexcept
{
    return firstWordAt( hay, word ) != std::string_view::npos;
}

// Split `bytes` into 1-based lines (CR stripped) and hand each to `perLine`; returns the line COUNT. The ONE
// line splitter over raw file text — docdrift's anchor scan and flipimpact's value lane both sit on it, so a
// CRLF file is handled identically by both instead of by whichever one remembered.
//
// The bound is `i < bytes.size()`, NOT `<=`: a file's terminating `\n` ENDS its last line, it does not OPEN
// an empty one. With the `<=` bound every newline-terminated file reported one line more than it has (and an
// empty file reported 1), which `--doc-drift` printed verbatim — `got="849 lines"` for a file `wc -l` calls
// 848 — and, worse, let an anchor citing exactly line lineCount+1 pass the past-eof bounds test.
// `lineIndex` (the 1-based number handed to `perLine`) and `lineCount` (what this returns) are the same
// number only because the last visited index IS the count; they are named apart on purpose.
template<class PerLine>
inline std::uint32_t forEachLine( std::string_view bytes, PerLine&& perLine )
{
    std::uint32_t lineCount = 0;
    for( std::size_t i = 0; i < bytes.size(); )
    {
        std::size_t e = bytes.find( '\n', i );
        if( e == std::string_view::npos )
        {
            e = bytes.size();
        }
        std::string_view line = bytes.substr( i, e - i );
        if( !line.empty() && line.back() == '\r' )
        {
            line.remove_suffix( 1 );
        }
        ++lineCount;
        perLine( line, lineCount );
        if( e == bytes.size() )
        {
            break;
        }
        i = e + 1;
    }
    return lineCount;
}

using shellword::trimView;   // infra/shellword.h: the one trim shstatus.h shares

// The identifier starting at `i` (empty if src[i] does not open one), advancing `i` past it.
inline std::string_view takeIdent( std::string_view src, std::size_t& i )
{
    const std::size_t s = i;
    while( i < src.size() && identByte( (unsigned char)src[i] ) )
    {
        ++i;
    }
    return src.substr( s, i - s );
}

// Every identifier mentioned in `expr` (a preprocessor condition), skipping the `defined` keyword itself.
inline std::vector<std::string_view> identsIn( std::string_view expr )
{
    std::vector<std::string_view> out;
    for( std::size_t i = 0; i < expr.size(); )
    {
        if( !identByte( (unsigned char)expr[i] ) ) { ++i; continue; }
        const std::string_view id = takeIdent( expr, i );
        if( !id.empty() && id != "defined" && !std::isdigit( (unsigned char)id[0] ) )
        {
            out.push_back( id );
        }
    }
    return out;
}

// ── per-file harvest ─────────────────────────────────────────────────────────────────────────────────────

// What one file contributes, before gate identity is resolved across the whole tree.
struct FileHarvest
{
    struct Def  { std::string name; std::string value; std::uint32_t line; GateKind kind; bool isShell = false; };
    struct Cond { std::vector<std::string> idents; std::uint32_t line; std::uint32_t lines; };
    // col (shell lane only): a read's `$`, or for a write the column of (effLine, col) where it takes effect — the
    // end of its command, which may be lines after `line` (`X='a` + `b'`, `X=$(` … `)`). line/stmtCol: where that
    // write's statement starts (the row it is reported at), so a read between the start and the effect is the write's
    // own right-hand side. scopeLine/scopeCol: where a write STOPS shadowing (exclusive) — the `}` closing the function
    // a `local` sits in, the `)` closing the `$( … )` subshell it ran in, the end of the file otherwise. isElement: a
    // subscripted read (`${X[1]}`) or an element write (`X[1]=v`). An element write hides only subscripted reads: it
    // leaves the scalar `$X` (which is X[0]) as the caller set it.
    struct Read
    {
        std::string   name;
        std::uint32_t line;
        ShellRead     sh = {};
        std::uint32_t col = 0;
        std::uint32_t stmtCol = 0;
        std::uint32_t scopeLine = UINT32_MAX;
        std::uint32_t scopeCol = UINT32_MAX;
        bool          isElement = false;
        std::uint32_t effLine = 0;
        std::uint32_t wordEnd = 0;     // a braced read: the column of its `}` (its default word is [wordEnd - def.size(), wordEnd));
                                       // 0 when that `}` is not on the read's line (the word was not read whole)
        std::uint8_t  braceDepth = 0;  // a read: the braced words around it (`${X:+${X:-d}}`: the inner read is 1)
        std::uint8_t  codeDepth = 0;   // the child shells and lists around it (`X="$( f "${X:-d}" )"`: the read is 1, the write 0)
        std::uint8_t  condDepth = 0;   // a write: the if/while/until/for/select/case around it, plus one after && / || (shellCondDepth)
    };

    // The DISCLOSE sink for the shell lane's one degrade: a braced expansion nested deeper than kMaxShellNesting
    // (`${A:-${B:-…}}`) whose inner word the scan did not read. Bounds a crafted line's stack and work; the file is
    // counted on the root as nesting_cut=, so a read it might hold is disclosed as unscanned, never as absent.
    struct ShellNestingCut
    {
        enum class DisclosureWhy : std::uint8_t { TooDeep };
        std::uint32_t expansions = 0;
        void disclose( DisclosureWhy ) noexcept { ++expansions; }
    };

    std::vector<Def>  defs;
    std::vector<Cond> conds;
    std::vector<Read> reads;
    std::vector<Read> writes;          // the shell env lane's assignments (sh unused)
    ShellNestingCut   nestingCut;
};

// One open `#if` region while scanning — its start line and the identifiers its condition mentioned.
struct OpenCond
{
    std::vector<std::string> idents;
    std::uint32_t            line = 0;
    bool                     declared = false;   // a `#define NAME …` for this guard's own name fired inside it
};

// Handle one preprocessor directive line. `pending` carries the `#ifndef NAME` seen on the previous
// directive so the `#define NAME VALUE` that follows it can be recognised as the guarded-default idiom.
inline void harvestDirective( std::string_view d, std::uint32_t lineNo, FileHarvest& fh,
                              std::vector<OpenCond>& stack, std::string& pendingIfndef )
{
    std::size_t            i = 0;
    const std::string_view kw = takeIdent( d, i );
    const std::string_view rest = trimView( d.substr( i ) );

    if( kw == "define" )
    {
        std::size_t j = 0;
        const std::string_view name = takeIdent( rest, j );
        // The trailing comment is NOT part of the value: `#define F 1   // shipped ON` must report "1",
        // not the whole rest of the line (which then lands verbatim in an XML attribute).
        std::string_view raw = rest.substr( j );
        if( const std::size_t c = raw.find( "//" ); c != std::string_view::npos )
        {
            raw = raw.substr( 0, c );
        }
        if( const std::size_t c = raw.find( "/*" ); c != std::string_view::npos )
        {
            raw = raw.substr( 0, c );
        }
        const std::string value( trimView( raw ) );

        // A VALUE is required. `#ifndef X / #define X` with nothing after it is an INCLUDE GUARD, which
        // wears the identical shape — and every header in the tree has one, so admitting them would bury
        // the real gates under one row per file. A feature gate always states its default (`0` / `1`);
        // that is the whole point of the idiom (see the LIMITS note in the help text).
        // `#define CHILD MASTER` is a READ of MASTER — and often its ONLY one, when a master switch exists
        // purely to drive sub-gates (its own `#if` count is zero by construction). Without this the master
        // fails the has-a-reader filter below and disappears from the report entirely, which is precisely
        // backwards: it is the switch the owner actually flips.
        if( !value.empty() && ( std::isalpha( (unsigned char)value[0] ) || value[0] == '_' ) )
        {
            std::size_t k = 0;
            const std::string_view target = takeIdent( std::string_view( value ), k );
            if( k == value.size() )
            {
                fh.reads.push_back( FileHarvest::Read { std::string( target ), lineNo } );
            }
        }

        if( name == pendingIfndef && !name.empty() && !value.empty() )
        {
            fh.defs.push_back( FileHarvest::Def{ std::string( name ), value, lineNo, GateKind::Compile } );
            // The enclosing `#ifndef NAME` is this gate's DECLARATION, not a use of it — mark it so the
            // region is not later counted as guarded code or as a read site of the gate it declares.
            if( !stack.empty() && stack.back().idents.size() == 1 && stack.back().idents[0] == name )
            {
                stack.back().declared = true;
            }
        }
        pendingIfndef.clear();
        return;
    }

    if( kw == "ifndef" )
    {
        std::size_t j = 0;
        const std::string_view name = takeIdent( rest, j );
        pendingIfndef.assign( name );
        stack.push_back( OpenCond{ { std::string( name ) }, lineNo } );
        return;
    }
    pendingIfndef.clear();

    if( kw == "if" || kw == "ifdef" || kw == "elif" )
    {
        // `#if !defined(NAME)` is the same guard idiom spelled the other way; treat it like `#ifndef NAME`
        // so the `#define` beneath it is still recognised as that gate's default.
        std::vector<std::string> ids;
        for( std::string_view s : identsIn( rest ) )
        {
            ids.emplace_back( s );
        }
        if( kw == "if" && rest.find( '!' ) != std::string_view::npos && rest.find( "defined" ) != std::string_view::npos && ids.size() == 1 )
        {
            pendingIfndef = ids[0];
        }
        if( kw == "elif" && !stack.empty() )
        {
            stack.back().idents.insert( stack.back().idents.end(), ids.begin(), ids.end() );
        }
        else
        {
            stack.push_back( OpenCond { std::move( ids ), lineNo } );
        }
        return;
    }

    if( kw == "endif" )
    {
        if( stack.empty() )
        {
            return; // unbalanced (a file fragment) — degrade, never crash
        }
        OpenCond top = std::move( stack.back() );
        stack.pop_back();
        if( top.declared )
        {
            return; // the gate's own declaration guard — not a use of it
        }
        fh.conds.push_back( FileHarvest::Cond{ std::move( top.idents ), top.line,
                                               ( lineNo > top.line ) ? ( lineNo - top.line - 1 ) : 0u } );
    }
}

// ── what counts as CODE on a line (the anti-cry-wolf filter for the env lane) ────────────────────────────
// A gate harvested out of a doc comment or out of a string literal is not a gate, it is a mention of one.
// Measured on this repo before the filter existed: 7 of 45 reported gates (~16%) came from exactly there —
// `NAME` from THIS header's own `getenv("NAME")` doc comment, `,` and `, ` from the commas BETWEEN the probe
// spellings in the table below, `" sym="` from a single-quoted shell fragment, and `CANYON_*` / `env` from
// markdown prose. Every one of them then accrued read sites and sorted alongside real switches.

// Where a line stops being code, per language family. `#` is a COMMENT opener in Python/shell/Ruby and the
// preprocessor's DIRECTIVE opener in C — the two must never share a rule, which is why this is a per-file
// property rather than one global guess.
struct LineSyntax
{
    bool hasSlashComments = true;    // `//` to end of line and `/* … */` across lines — C family + brace langs
    bool hasHashComments  = false;   // `#` to end of line — Python / shell / Ruby / Perl / YAML / CMake
    bool hasHeredocs      = false;   // `<<WORD` opens a multi-line string — SHELL ONLY, because `a << B` is a
                                     //   shift in Python and Ruby and mistaking one for a heredoc would blind
                                     //   the rest of the file
    bool isProse          = false;   // markdown or an extracted-doc format: the env lane skips it entirely
    bool hasTemplates     = false;   // 0.6.6 D5: a backtick template literal — JavaScript / TypeScript ONLY (a shell `…` is
                                     //   a command substitution, a Go `…` a raw string: neither changes here)
};

inline constexpr std::string_view kTemplateLiteralExtTable[] = { ".js", ".jsx", ".mjs", ".cjs", ".ts", ".tsx", ".mts", ".cts" };

// 0.6.6 D5 (review B1): the per-file state of the JS/TS template literals that are open at a line boundary. Each entry
// is one open construct, innermost last: kTemplateText = inside a template's TEXT (a string), n >= 0 = inside a `${…}`
// substitution (CODE) with n unclosed `{` of its own. Empty = plain code. A template spans lines, so the caller keeps
// this per file, like the block-comment flag.
using TemplateStack = std::vector<std::int32_t>;
inline constexpr std::int32_t kTemplateText = -1;

inline constexpr std::string_view kShellExtTable[] = { ".sh", ".bash", ".zsh" };

inline constexpr std::string_view kHashCommentExtTable[] = {
    ".py", ".pyi", ".sh", ".bash", ".zsh", ".rb", ".rake", ".jbuilder", ".pl", ".cmake", ".yml", ".yaml", ".toml", ".r", ".jl"
};

inline LineSyntax lineSyntaxFor( std::string_view path )
{
    const std::string ext = docparse::lowerExtOf( path );
    LineSyntax        syn;
    for( std::string_view hashExt : kHashCommentExtTable )
    {
        if( ext == hashExt )
        {
            syn.hasHashComments = true;
            syn.hasSlashComments = false;
            for( std::string_view shellExt : kShellExtTable )
            {
                if( ext == shellExt )
                {
                    syn.hasHeredocs = true;
                }
            }
            return syn;
        }
    }
    if( docparse::isProseExtension( ext ) )   // the shared prose vocabulary, not a fifth private list
    {
        syn.isProse = true;
    }
    syn.hasTemplates = std::find( std::begin( kTemplateLiteralExtTable ), std::end( kTemplateLiteralExtTable ), ext ) != std::end( kTemplateLiteralExtTable );
    return syn;
}

// 0.6.6 D5 (review B1): one byte of a JS/TS template construct. Returns true when the byte was consumed as template
// TEXT or template punctuation (never code), false when it is code the caller classifies as usual. `i` may advance
// past an escaped byte or the `{` of `${`.
inline bool stepTemplate( std::string_view line, std::size_t& i, TemplateStack& templates )
{
    const char c = line[i];
    if( !templates.empty() && templates.back() == kTemplateText )
    {
        if( c == '\\' ) { ++i; }                                            // an escaped byte closes nothing
        else if( c == '`' ) { templates.pop_back(); }                        // the template ends
        else if( c == '$' && i + 1 < line.size() && line[ i + 1 ] == '{' ) { templates.push_back( 0 ); ++i; }   // `${` opens code
        return true;
    }
    if( c == '`' )
    {
        templates.push_back( kTemplateText );
        return true;
    }
    if( !templates.empty() && c == '{' )
    {
        ++templates.back();
    }
    else if( !templates.empty() && c == '}' )
    {
        if( templates.back() == 0 )
        {
            templates.pop_back();                                            // `}` closes the `${`: back to the text
            return true;
        }
        --templates.back();
    }
    return false;
}

// Visit every byte of `line` that is CODE — outside every comment and outside every string literal — handing
// its index to `onCode`. `isInBlockComment` carries `/* … */` across lines, so it is the caller's per-file
// state, not a per-line local. Classification and probing are fused so no per-line buffer is allocated.
// `templates` (JS/TS only, syn.hasTemplates) carries open template literals the same way — see TemplateStack.
template<class OnCode>
inline void forEachCodeByte( std::string_view line, const LineSyntax& syn, bool& isInBlockComment, TemplateStack& templates, OnCode&& onCode )
{
    char quote = 0;
    for( std::size_t i = 0; i < line.size(); ++i )
    {
        const char c = line[i];
        if( isInBlockComment )
        {
            if( c == '*' && i + 1 < line.size() && line[ i + 1 ] == '/' ) { isInBlockComment = false; ++i; }
            continue;
        }
        if( syn.hasTemplates && quote == 0 && stepTemplate( line, i, templates ) )
        {
            continue;
        }
        if( quote != 0 )
        {
            if( c == '\\' ) { ++i; continue; }                      // an escaped byte closes nothing
            if( c == quote )
            {
                quote = 0;
            }
            continue;
        }
        if( c == '"' || c == '\'' ) { quote = c; continue; }
        if( syn.hasSlashComments && c == '/' && i + 1 < line.size() )
        {
            if( line[i + 1] == '/' )
            {
                return; // line comment: nothing after it is code
            }
            if( line[ i + 1 ] == '*' ) { isInBlockComment = true; ++i; continue; }
        }
        if( syn.hasHashComments && c == '#' )
        {
            return;
        }
        onCode( i );
    }
}

// Every `getenv`-family read on one line (the env lane). Python's `os.environ.get(...)` and `os.getenv(...)`
// share the literal-argument shape, so one probe covers C/C++/ObjC and Python alike.
//
// Three filters, all narrower than the old "find the probe anywhere, then take the next quoted run":
//   1. the probe must sit in CODE (forEachCodeByte), and must open its own identifier (`my_getenv` is not it);
//   2. it must wear the CALL shape `probe ( "…" )` — the loose reader turned the commas separating the probe
//      SPELLINGS in kEnvProbeTable below into gates named `,` and `, `, because it happily read across a `"`
//      that closed one literal and into the one that opened the next;
//   3. the harvested name must be identifier-shaped.
// `isInBlockComment` is threaded through from the file scan. Deliberately still permissive about WHICH call
// it is: `std::getenv( "RIPWIRE_NO_MENTION" )`, `os.getenv("X")` and `os.environ["X"]` all match.
inline constexpr std::string_view kEnvProbeTable[] = { "getenv", "environ.get", "environ[" };

// The environment-variable name a `probe` occurrence at `at` reads, or "" when this occurrence is not a call
// of the shape `probe ( "NAME" )`. Filters 2 and 3 live here: the walk from the probe to the literal never
// leaves the ONE call (the old reader crossed a `"` that closed one literal and entered the next, which is
// how the commas separating kEnvProbeTable's own spellings became gates named `,` and `, `), and the name it
// finds must be identifier-shaped.
// The identifier-shaped name inside ONE quoted literal that opens at `i` (after optional whitespace), with an opening
// quote from `quotes`, closed by the same quote; "" otherwise (a computed name, an unclosed literal, a non-name).
// Shared by the getenv-family call shape and Node's `process.env[...]` subscript.
inline std::string_view quotedEnvNameAt( std::string_view line, std::size_t i, std::string_view quotes )
{
    while( i < line.size() && std::isspace( (unsigned char)line[i] ) )
    {
        ++i;
    }
    if( i >= line.size() || quotes.find( line[i] ) == std::string_view::npos )
    {
        return {}; // computed name — cannot be named
    }
    const std::size_t close = line.find( line[i], i + 1 );
    if( close == std::string_view::npos )
    {
        return {};
    }
    const std::string_view name = line.substr( i + 1, close - i - 1 );
    return isIdentShaped( name, 1, kMaxEnvNameLen ) ? name : std::string_view{};
}

inline std::string_view envNameAt( std::string_view line, std::size_t at, std::string_view probe )
{
    if( line.compare( at, probe.size(), probe ) != 0 )
    {
        return {};
    }

    std::size_t i = at + probe.size();
    if( probe.back() != '[' )                                            // `environ[` already opened its own
    {
        while( i < line.size() && std::isspace( (unsigned char)line[i] ) )
        {
            ++i;
        }
        if( i >= line.size() || line[i] != '(' )
        {
            return {};
        }
        ++i;
    }
    return quotedEnvNameAt( line, i, "\"" );
}

// 0.6.6 D5: Node's environment read — `process.env.NAME`, `process.env["NAME"]`, `process.env['NAME']` — is the getenv of
// JavaScript and TypeScript, and a TS repo whose switches are all `process.env.X === "1"` answered gates="0" env="0".
// The name after the dot (or the one quoted literal in the brackets) must be identifier-shaped; `process.env` alone
// (`const env = process.env`, a spread) names nothing and is not a read. Same CODE-only filter as the probes above.
inline std::string_view processEnvNameAt( std::string_view line, std::size_t at )
{
    constexpr std::string_view probe = "process.env";
    if( line.compare( at, probe.size(), probe ) != 0 )
    {
        return {};
    }
    std::size_t i = at + probe.size();
    if( i < line.size() && line[i] == '.' )
    {
        std::size_t end = i + 1;
        while( end < line.size() && identByte( (unsigned char)line[end] ) )
        {
            ++end;
        }
        const std::string_view name = line.substr( i + 1, end - i - 1 );
        return isIdentShaped( name, 1, kMaxEnvNameLen ) ? name : std::string_view{};
    }
    return ( i < line.size() && line[i] == '[' ) ? quotedEnvNameAt( line, i + 1, "\"'`" ) : std::string_view{};
}

inline void harvestEnvReads( std::string_view line, std::uint32_t lineNo, FileHarvest& fh,
                             const LineSyntax& syn, bool& isInBlockComment, TemplateStack& templates )
{
    forEachCodeByte( line, syn, isInBlockComment, templates, [ & ]( std::size_t at )
                     {
        if( at > 0 && identByte( (unsigned char)line[ at - 1 ] ) ) { return;   // mid-identifier — not a call of ours
}
        for( std::string_view probe : kEnvProbeTable )
        {
            const std::string_view name = envNameAt( line, at, probe );
            if( name.empty() ) { continue;
}
            fh.reads.push_back( FileHarvest::Read{ std::string( name ), lineNo } );
            fh.defs.push_back( FileHarvest::Def{ std::string( name ), "unset", lineNo, GateKind::Env } );
            return;
        }
        if( const std::string_view nodeName = processEnvNameAt( line, at ); !nodeName.empty() )   // 0.6.6 D5
        {
            fh.reads.push_back( FileHarvest::Read{ std::string( nodeName ), lineNo } );
            fh.defs.push_back( FileHarvest::Def{ std::string( nodeName ), "unset", lineNo, GateKind::Env } );
        } } );
}

// `option( NAME "doc" ON )` — CMake's own declaration of a build switch, with its default as the LAST token.
// A missing default means OFF (CMake's documented behavior), which is exactly the dark case.
inline void harvestCMakeOption( std::string_view line, std::uint32_t lineNo, FileHarvest& fh )
{
    const std::size_t at = line.find( "option" );
    if( at == std::string_view::npos )
    {
        return;
    }
    if( at > 0 && identByte( (unsigned char)line[at - 1] ) )
    {
        return; // e.g. `add_option(`
    }
    std::size_t i = at + 6;
    while( i < line.size() && std::isspace( (unsigned char)line[i] ) )
    {
        ++i;
    }
    if( i >= line.size() || line[i] != '(' )
    {
        return;
    }
    ++i;
    while( i < line.size() && std::isspace( (unsigned char)line[i] ) )
    {
        ++i;
    }
    const std::string_view name = takeIdent( line, i );
    if( name.empty() )
    {
        return;
    }

    const std::size_t close = line.rfind( ')' );
    std::string       def( "OFF" );
    if( close != std::string_view::npos && close > i )
    {
        std::string_view tail = trimView( line.substr( i, close - i ) );
        const std::size_t sp  = tail.find_last_of( " \t\"" );
        const std::string_view last = ( sp == std::string_view::npos ) ? tail : trimView( tail.substr( sp + 1 ) );
        if( !last.empty() && last.find( '"' ) == std::string_view::npos )
        {
            def.assign( last );
        }
    }
    fh.defs.push_back( FileHarvest::Def{ std::string( name ), def, lineNo, GateKind::CMake } );
}

// The delimiter word a shell HEREDOC opener on this line introduces, or "" if there is none. A heredoc body
// is a multi-line STRING LITERAL — text a script writes to a file — so nothing inside it declares a gate of
// THIS repo. Measured: gate scripts write C fixtures with `cat >x.h <<'EOF' … #ifndef SYNFIX_FEATURE …`, and
// without this the fixture's gates land in the report as if the shell script itself declared them.
// `<<<` (a here-STRING) and `1 << 2` (a shift) both fall out: neither is followed by a bare word.
inline std::string_view heredocDelimiterOn( std::string_view line )
{
    for( std::size_t at = line.find( "<<" ); at != std::string_view::npos; at = line.find( "<<", at + 1 ) )
    {
        std::size_t i = at + 2;
        if( i < line.size() && line[i] == '<' )
        {
            continue; // <<< is a here-string, not a heredoc
        }
        if( i < line.size() && line[i] == '-' )
        {
            ++i; // <<- strips leading tabs
        }
        if( i < line.size() && ( line[i] == '\'' || line[i] == '"' ) )
        {
            ++i;
        }
        const std::string_view word = takeIdent( line, i );
        if( !word.empty() )
        {
            return word;
        }
    }
    return {};
}

// The shell env lane's own heredoc reader, for a `<<` the Bash scanner met in CODE (never inside a string, which is
// where the whole-line probe above can be fooled: `"operator<< missing"`). It needs more than the delimiter: an
// UNQUOTED one (`<<EOF`) still expands `$X` in the body, while `<<'EOF'`, `<<"EOF"` and `<<\EOF` expand nothing.
// Bash allows blanks before the word (`cat << EOF`), and the word is a shell WORD, not an identifier: it runs to the
// next blank or operator byte with its quotes removed, so `<<'END-OF-HELP'`, `<<'!'` and `<<"E"OF` close at
// `END-OF-HELP`, `!` and `EOF`. Any quote or backslash in it makes the body literal. `at` is the first `<`; returns
// the word and the index of its last byte in `end`. isValid: a word was there at all — `<<''` is a valid EMPTY
// delimiter (an empty line closes it), a bare `<<` at the end of a line is not. isTabStrip: `<<-`, whose body and
// closing line lose their leading TABS only; every other byte, blanks included, must match exactly.
struct HeredocOpener
{
    std::string word;
    bool        isQuoted = false;
    bool        isValid = false;
    bool        isTabStrip = false;
};

// The quoted part of a heredoc delimiter whose `'` or `"` is at `at`, appended to `word` with its quotes removed.
// Inside "…" a backslash escapes $ ` " \ (so <<"E\"OF" closes at E"OF); inside '…' nothing is escaped. Returns the
// index of the closing quote, or the last byte when the line ends first.
inline std::size_t shellHeredocQuoted( std::string_view line, std::size_t at, std::string& word )
{
    const char  quote = line[at];
    std::size_t j     = at + 1;
    for( ; j < line.size() && line[j] != quote; ++j )
    {
        const bool isEscape = quote == '"' && line[j] == '\\' && j + 1 < line.size() && std::string_view( "$`\"\\" ).find( line[ j + 1 ] ) != std::string_view::npos;
        j += isEscape ? 1 : 0;
        word += line[j];
    }
    return j < line.size() ? j : line.size() - 1;
}

// The delimiter WORD from `i`: up to a blank or operator byte, quotes removed (any quote or backslash marks the
// body literal). Returns the index one past the word.
inline std::size_t shellHeredocWord( std::string_view line, std::size_t i, HeredocOpener& opener )
{
    for( ; i < line.size() && line[i] != ' ' && line[i] != '\t' && std::string_view( ";&|<>()" ).find( line[i] ) == std::string_view::npos; ++i )
    {
        const char c = line[i];
        if( c != '\\' && c != '\'' && c != '"' )
        {
            opener.word += c;
            continue;
        }
        opener.isQuoted = true;
        if( c == '\\' )
        {
            if( i + 1 < line.size() ) { opener.word += line[ ++i ]; }
            continue;
        }
        i = shellHeredocQuoted( line, i, opener.word );
    }
    return i;
}

inline HeredocOpener heredocOpenerAt( std::string_view line, std::size_t at, std::size_t& end )
{
    std::size_t i = at + 2;
    end = at + 1;
    if( i < line.size() && line[i] == '<' )
    {
        end = i;
        return {}; // <<< is a here-string
    }
    HeredocOpener opener;
    if( i < line.size() && line[i] == '-' ) { ++i;  opener.isTabStrip = true; }
    while( i < line.size() && ( line[i] == ' ' || line[i] == '\t' ) ) { ++i; }
    const std::size_t wordEnd = shellHeredocWord( line, i, opener );
    opener.isValid = wordEnd > i;
    end = wordEnd - 1;
    return opener;
}

// ── the shell env lane: Bash parameter-expansion READS and the assignments that make them internal ───────
// A shell script has no getenv: every `$X` is an environment read unless the script itself set X first. So the
// lane records two things per file — each expansion with its form (ShellRead), and each assignment — and
// harvestFile drops a read that a write on an EARLIER line of the same file shadows. That is lexical order in
// one file, the same file-local precision every other lane here has; there is no flow, call or `source`
// analysis. The writes are kept as rows so a consumer that does model `source` can join them itself.
//
// What is CODE follows Bash, not forEachCodeByte's C-ish rule: `'…'` expands nothing (and spans lines), `"…"`
// expands `$X` but not `'`, `$( … )` opens a fresh command context even inside `"…"`, `#` is a comment only at
// the start of a word (`${#X}` and `$#` are not), and a backslash escapes the next byte. A heredoc body is
// literal text whose `$X` still expands unless its delimiter was quoted (harvestFile routes those lines to
// shellLiteralReads).

// Names Bash sets for every script, plus the two the login always supplies (HOME, PATH). A read of one is not a
// requirement on the caller, so the gate is tagged ambient="1" rather than dropped: the read is real, it is just
// never unsupplied. Sorted: binary-searched (finishGate). REPLY, OPTARG and MAPFILE are NOT here: Bash sets them only
// when `read`/`select`, `getopts` or `mapfile` runs, so the scanner records those commands as writes of them instead
// (ShellScan::Implicit), and a read no such command precedes stays a caller requirement.
inline constexpr std::string_view kAmbientEnvNames[] = {
    "BASH", "BASHOPTS", "BASHPID", "BASH_ALIASES", "BASH_ARGC", "BASH_ARGV", "BASH_ARGV0", "BASH_CMDS", "BASH_COMMAND",
    "BASH_EXECUTION_STRING", "BASH_LINENO", "BASH_REMATCH", "BASH_SOURCE", "BASH_SUBSHELL", "BASH_VERSINFO", "BASH_VERSION",
    "COLUMNS", "DIRSTACK", "EPOCHREALTIME", "EPOCHSECONDS", "EUID", "FUNCNAME", "GROUPS", "HISTCMD", "HOME", "HOSTNAME",
    "HOSTTYPE", "IFS", "LINENO", "LINES", "MACHTYPE", "OLDPWD", "OPTERR", "OPTIND", "OSTYPE", "PATH", "PIPESTATUS",
    "PPID", "PS4", "PWD", "RANDOM", "SECONDS", "SHELLOPTS", "SHLVL", "SRANDOM", "UID",
};

// `GENERATED … DO NOT EDIT` in a `#` comment within the first docparse::kGeneratedMarkerHeadLines lines: a bundle a
// build step writes from a hand-edited source (fullsend-ai's `scripts/*.sh`, inlined from `*.src.sh` and its
// libraries). Its reads are the source's reads, counted twice and pinned to lines nobody edits, so the shell
// lane skips the whole file and the root discloses how many (generated_skipped=). Upper case on purpose: the
// prose "generated by `tool new`" in an ordinary header must not trip it.
inline bool hasGeneratedShellBanner( std::string_view bytes )
{
    bool          isGenerated = false;
    std::uint32_t seen = 0;
    forEachLine( bytes, [ & ]( std::string_view line, std::uint32_t )
    {
        if( isGenerated || ++seen > docparse::kGeneratedMarkerHeadLines )
        {
            return;
        }
        const std::string_view t = trimView( line );
        if( !t.empty() && t[0] == '#' && t.find( "GENERATED" ) != std::string_view::npos && t.find( "DO NOT EDIT" ) != std::string_view::npos )
        {
            isGenerated = true;
        }
    } );
    return isGenerated;
}

// `-n` / `-z` immediately before the expansion that opens at `dollarAt` (an optional `"` between): the operand
// of a set test. Returns 'n', 'z' or 0. The caller asks only inside `[`, `[[` or `test` (shellExpansionAt's
// isTestCtx): `echo -n "$X"`, `kubectl -n "$NS"`, `head -n "$N"` consume the value, and calling them set tests
// would tell a contract checker the script only asks whether X is set.
inline char shellSetTestBefore( std::string_view line, std::size_t dollarAt ) noexcept
{
    std::size_t k = dollarAt;
    if( k > 0 && line[ k - 1 ] == '"' ) { --k; }
    const std::size_t blanksEnd = k;
    while( k > 0 && ( line[ k - 1 ] == ' ' || line[ k - 1 ] == '\t' ) ) { --k; }
    if( k == blanksEnd || k < 2 || line[ k - 2 ] != '-' || ( line[ k - 1 ] != 'n' && line[ k - 1 ] != 'z' ) )
    {
        return 0;
    }
    if( k > 2 && !std::isspace( (unsigned char)line[ k - 3 ] ) && line[ k - 3 ] != '[' )
    {
        return 0;
    }
    return line[ k - 1 ];
}

// The index of the quote closing the `'` or `"` at `at`, or npos when the line ends first. Bash's rules: `'…'` has
// no escapes at all (`'a\'` closes at the second quote); inside `"…"` a backslash escapes the next byte.
inline std::size_t shellQuoteEnd( std::string_view line, std::size_t at ) noexcept
{
    if( line[at] == '\'' )
    {
        return line.find( '\'', at + 1 );
    }
    std::size_t i = at + 1;
    while( i < line.size() && line[i] != '"' )
    {
        i += line[i] == '\\' ? 2 : 1;
    }
    return i < line.size() ? i : std::string_view::npos;
}

// The index of the `)` matching the `(` at `at`, quotes and escapes skipped, or npos when the line ends first.
inline std::size_t shellParenEnd( std::string_view line, std::size_t at ) noexcept
{
    std::uint32_t depth = 0;
    for( std::size_t i = at; i < line.size(); ++i )
    {
        const char c = line[i];
        if( c == '\\' ) { ++i; continue; }
        if( c == '\'' || c == '"' )
        {
            i = shellQuoteEnd( line, i );
            if( i == std::string_view::npos ) { return i; }
            continue;
        }
        if( c == '(' ) { ++depth; }
        if( c == ')' && --depth == 0 )
        {
            return i;
        }
    }
    return std::string_view::npos;
}

// The last byte of a `\x` escape, a quoted string or a balanced `$( … )` that starts at `i`, or npos when none
// starts there (or the line never closes it, which makes its first byte ordinary). `openToEol` keeps one scan
// LINEAR: once a `"` or a `$(` has run to the end of the line unclosed, a later one of the same kind is an ordinary
// byte without a second scan to the end — a line of 100,000 unclosed `$(` is otherwise 100,000 scans of the rest
// of the line (CodeRabbit, #641). `'…'` needs no flag: an unclosed `'` means no `'` follows it at all.
struct ShellOpenToEol
{
    bool isDouble = false;
    bool isSubst = false;
};

inline std::size_t shellNestedWordEnd( std::string_view line, std::size_t i, ShellOpenToEol& openToEol ) noexcept
{
    const char c = line[i];
    if( c == '\\' )
    {
        return i + 1 < line.size() ? i + 1 : std::string_view::npos;
    }
    const bool isSubst = c == '$' && i + 1 < line.size() && line[ i + 1 ] == '(';
    bool&      seen = c == '"' ? openToEol.isDouble : openToEol.isSubst;
    if( ( c != '\'' && c != '"' && !isSubst ) || ( c != '\'' && seen ) )
    {
        return std::string_view::npos;
    }
    const std::size_t close = isSubst ? shellParenEnd( line, i + 1 ) : shellQuoteEnd( line, i );
    seen = seen || ( c != '\'' && close == std::string_view::npos );
    return close;
}

// The index of the `}` closing the `${` whose body starts at `from`, or npos when the line ends first. Nested `${`
// count; a `}` inside a quote, after a backslash or inside a balanced `$( … )` does not close it
// (`${X:-$(awk '{print $1}' f)}`, `"${X:-"a}b"}"`). A quote or `$(` the line never closes is an ordinary byte, so a
// stray one cannot swallow the rest of the line.
inline std::size_t shellBraceClose( std::string_view line, std::size_t from ) noexcept
{
    std::uint32_t  depth = 1;
    ShellOpenToEol openToEol;
    for( std::size_t i = from; i < line.size(); ++i )
    {
        const char c = line[i];
        if( const std::size_t skipTo = shellNestedWordEnd( line, i, openToEol ); skipTo != std::string_view::npos ) { i = skipTo; continue; }
        if( c == '$' && i + 1 < line.size() && line[ i + 1 ] == '{' ) { ++depth; ++i; continue; }
        if( c == '}' && --depth == 0 )
        {
            return i;
        }
    }
    return std::string_view::npos;
}

// The `]` closing the subscript whose `[` is at `at`, within [at, end): brackets count, so `${A[${B[1]}]}` closes at
// the outer `]`. Returns `end` when the expansion closes first.
inline std::size_t shellSubscriptEnd( std::string_view line, std::size_t at, std::size_t end ) noexcept
{
    std::uint32_t depth = 0;
    for( std::size_t i = at; i < end; ++i )
    {
        if( line[i] == '\\' ) { ++i; continue; }
        if( line[i] == '[' ) { ++depth; }
        if( line[i] == ']' && --depth == 0 )
        {
            return i;
        }
    }
    return end;
}

// How deep one braced expansion's WORD is followed into the next (`${A:-${B:-${C}}}` is depth 2 at C). Scripts nest
// two or three; a crafted line nests 100,000 (#641 review: 2.5 GB and then a segfault at 600 KB, inside the file
// size cap). Past this the inner word is not read, and FileHarvest::nestingCut discloses it.
inline constexpr std::uint32_t kMaxShellNesting = 32;

inline void shellLiteralReads( std::string_view line, std::size_t from, std::uint32_t lineNo, FileHarvest& fh, std::uint32_t depth, bool isUnquoted = false );

// A braced expansion's WORD or SUBSCRIPT `line[from, to)`, one nesting level down: read, or — past kMaxShellNesting —
// skipped and disclosed. isUnquoted: the expansion stands in unquoted code, where `'…'` in its word quotes.
inline void shellNestedReads( std::string_view line, std::size_t from, std::size_t to, std::uint32_t lineNo, FileHarvest& fh, std::uint32_t depth, bool isUnquoted )
{
    if( from >= to )
    {
        return;
    }
    if( depth >= kMaxShellNesting )
    {
        DISCLOSE( fh.nestingCut, FileHarvest::ShellNestingCut::DisclosureWhy::TooDeep,
                  "flags: a Bash expansion nested past kMaxShellNesting — its inner word is not scanned (nesting_cut=)" );
        return;
    }
    shellLiteralReads( line.substr( 0, to ), from, lineNo, fh, depth + 1, isUnquoted );
}

// One `$…` expansion at `at` (line[at] == '$'): records the read, returns the index of its LAST byte (so the
// caller resumes after it), or `at` when nothing nameable starts here (`$1`, `$@`, `$(`, `${!X}`, a lone `$`).
// A braced expansion's WORD (`${X:-$Y}`) and SUBSCRIPT (`${A[${I:?}]}`) are scanned for their own reads here, as
// literal text, so a quote inside them can never unbalance the caller's quote state. isTestCtx: the expansion is an
// operand of `[`, `[[` or `test`. depth: how many braced words enclose this one (kMaxShellNesting). isUnquoted: it
// stands in unquoted code, so `'…'` in its word is a quote (`${X:-'$Y'}` reads no Y); inside `"…"` or a heredoc body a
// `'` is an ordinary byte (`"${X:-'$Y'}"` reads Y).
inline std::size_t shellExpansionAt( std::string_view line, std::size_t at, std::uint32_t lineNo, FileHarvest& fh, bool isTestCtx = false, std::uint32_t depth = 0,
                                     bool isUnquoted = false )
{
    if( at + 1 >= line.size() )
    {
        return at;
    }
    ShellRead sh;
    sh.test = isTestCtx ? shellSetTestBefore( line, at ) : '\0';
    if( line[ at + 1 ] != '{' )
    {
        std::size_t i = at + 1;
        if( !( std::isalpha( (unsigned char)line[i] ) || line[i] == '_' ) )
        {
            return at;
        }
        const std::string_view name = takeIdent( line, i );
        if( name == "_" || name.size() > kMaxEnvNameLen )
        {
            return i - 1;   // `$_` is the last argument, not a variable
        }
        sh.form = sh.test ? ShellForm::SetTest : ShellForm::Plain;
        fh.reads.push_back( FileHarvest::Read{ std::string( name ), lineNo, std::move( sh ), std::uint32_t( at ) } );
        return i - 1;
    }

    std::size_t i = at + 2;
    if( i < line.size() && line[i] == '#' && i + 1 < line.size() && ( std::isalpha( (unsigned char)line[ i + 1 ] ) || line[ i + 1 ] == '_' ) )
    {
        ++i; // ${#X}: the length of X — still a read of X
    }
    const std::size_t close = shellBraceClose( line, at + 2 );
    const std::size_t end   = close == std::string_view::npos ? line.size() : close;
    if( i >= line.size() || !( std::isalpha( (unsigned char)line[i] ) || line[i] == '_' ) )
    {
        // ${!X} (indirection), ${1}, ${@}: nothing nameable — but its word may still hold reads
        shellNestedReads( line, std::min( i, end ), end, lineNo, fh, depth, isUnquoted );
        return end == line.size() ? end - 1 : end;
    }
    const std::string_view name = takeIdent( line, i );
    const bool             isSubscript = i < end && line[i] == '[';
    if( isSubscript )
    {
        const std::size_t rb = shellSubscriptEnd( line, i, end );   // ${X[@]} / ${X[$I]}: a read of the array X
        shellNestedReads( line, i + 1, rb, lineNo, fh, depth, isUnquoted );   // … and of whatever the subscript expands
        i = rb == end ? end : rb + 1;
    }
    std::size_t wordFrom = end;
    if( i < end )
    {
        const bool        isColon = line[i] == ':';
        const std::size_t opAt    = isColon ? i + 1 : i;
        const char        op      = opAt < end ? line[ opAt ] : '\0';
        if( op == '-' || op == '=' || op == '?' || op == '+' )
        {
            sh.hasOperator = true;
            sh.isColon     = isColon;
            sh.form        = op == '-' ? ( isColon ? ShellForm::Default : ShellForm::UnsetDefault )
                           : op == '=' ? ShellForm::Assign
                           : op == '?' ? ShellForm::Required
                                       : ShellForm::SetTest;
            wordFrom = opAt + 1;
            if( op == '-' || op == '=' )
            {
                sh.hasDefault = true;
                sh.def.assign( line.substr( wordFrom, end - wordFrom ) );
            }
        }
        else
        {
            wordFrom = i;   // ${X:0:3}, ${X%pat}, ${X/a/b}, ${X^^}: a plain read; the rest may hold reads
        }
    }
    if( sh.form == ShellForm::None )
    {
        sh.form = sh.test ? ShellForm::SetTest : ShellForm::Plain;
    }
    if( name != "_" && name.size() <= kMaxEnvNameLen )
    {
        if( sh.form == ShellForm::Assign )
        {
            FileHarvest::Read write{ std::string( name ), lineNo, {}, std::uint32_t( end ), std::uint32_t( at ) };
            write.effLine = lineNo;   // ${X:=d} sets X past its `}`, at once
            fh.writes.push_back( std::move( write ) );
        }
        FileHarvest::Read read{ std::string( name ), lineNo, std::move( sh ), std::uint32_t( at ), 0, UINT32_MAX, UINT32_MAX, isSubscript };
        read.wordEnd    = close == std::string_view::npos ? 0 : std::uint32_t( end );   // #1098: a default cut at the line's end is no word
        read.braceDepth = std::uint8_t( std::min<std::uint32_t>( depth, UINT8_MAX ) );
        fh.reads.push_back( std::move( read ) );
    }
    shellNestedReads( line, wordFrom, end, lineNo, fh, depth, isUnquoted );
    return end == line.size() ? end - 1 : end;
}

// Every expansion in a heredoc body or a braced expansion's word. `line[from, size)` is the text; indices stay
// line-absolute so a read's col is too. A backslash protects the next byte. In a heredoc body, and in the word of an
// expansion inside `"…"`, quotes are ordinary bytes. isUnquoted (the word of an expansion in unquoted code): `'…'`
// quotes — nothing in it expands — except inside a `"…"` of the word itself, where a `'` is a byte again. An
// unclosed `'` is an ordinary byte, so a stray one cannot hide the reads after it.
inline void shellLiteralReads( std::string_view text, std::size_t from, std::uint32_t lineNo, FileHarvest& fh, std::uint32_t depth, bool isUnquoted )
{
    bool isInDouble = false;
    for( std::size_t i = from; i < text.size(); ++i )
    {
        const char c = text[i];
        if( c == '\\' ) { ++i; continue; }
        if( isUnquoted && c == '"' ) { isInDouble = !isInDouble; continue; }
        if( isUnquoted && !isInDouble && c == '\'' )
        {
            const std::size_t close = text.find( '\'', i + 1 );
            i = close == std::string_view::npos ? i : close;
            continue;
        }
        if( c == '$' )
        {
            i = shellExpansionAt( text, i, lineNo, fh, false, depth, isUnquoted && !isInDouble );
        }
    }
}

// A command's place in a pipeline or job, per frame. A pipeline component or a background job runs in a CHILD shell:
// none of its writes reach the script (shellEndCommand).
struct ShellCompound
{
    std::size_t writesFrom = 0;              // fh.writes from here on were made inside it
    std::size_t listFrom = 0;                // the && / || list it is part of starts here (ShellCommand::listFrom)
    bool        isAfterPipe = false;         // it is a pipeline component (`cmd | while …; do …; done`)
    bool        isLastPipeAtOpen = false;    // ShellScan::isLastPipe when it opened (a child's shopt is undone at its end)
    bool        isLastPipeAtList = false;    // … and when its && / || list started (ShellCommand::isLastPipeAtList)
    std::uint32_t function = UINT32_MAX;     // the function body this compound command opens (`f() if … fi`), else none
    bool        isCond = false;              // #1098 review: what it holds may not run (any opener but `{`, or one after && / ||)
};
struct ShellCommand
{
    bool          hasWords = false;          // the current command has a word (or a redirection) so far
    bool          isRedirTarget = false;     // the next word is a redirection's target: neither a command nor an assignment
    bool          isPipeTail = false;        // a `|` came before the current command: it is a pipeline component
    bool          isListTail = false;        // a `&&` / `||` came before the current command: its list goes on
    std::size_t   writesFrom = 0;            // fh.writes from here on were made by the current command
    std::size_t   listFrom = 0;              // … and from here on by the current && / || list (`X=1 && cmd &`)
    std::size_t   compoundFrom = SIZE_MAX;   // a compound command (`… done`, `}`) just closed: its writes start here
    std::size_t   callsFrom = 0;             // callGraph.calls from here on were made by the current command …
    std::size_t   listCallsFrom = 0;         // … and from here on by the current && / || list (a `&` backgrounds it all)
    std::vector<ShellCompound> compounds;    // open if / while / until / for / select / case / { … } at this level
    std::uint32_t condCompounds = 0;         // #1098 review: how many of them are isCond (kept with compounds, read in O(1))
    // ShellScan::isLastPipe when the current command, its && / || list, and the compound command that just closed
    // (with compoundFrom) STARTED. A `shopt` that ran in a child shell changed only the child's options, so the end
    // of that child puts the value back (shellEndCommand) — the same ranges whose writes stop shadowing there.
    bool          isLastPipeAtCmd = false;
    bool          isLastPipeAtList = false;
    bool          isLastPipeAtCompound = false;
};

// A write made inside a function body, so a later assignment to a name the function made `local` can be scoped to
// that function too (shellCloseScopes).
struct ShellFunctionWrite
{
    std::size_t   write = 0;                 // fh.writes index
    std::uint32_t function = 0;              // the innermost function body it sits in
    bool          isLocal = false;           // it IS the `local` / in-function `declare` that binds the name
    bool          isGlobal = false;          // `declare -g`: it sets the global even while a `local` binds the name (#701)
};

// The scan-time narrowing chain over fh.writes (shellNarrowFrom): next[k] == k while write k has not been narrowed,
// else an index past it to jump to. Narrow points come in scan order, so a write narrowed once already ends before any
// later point and is never visited again; `last` is that order, checked.
struct ShellNarrowChain
{
    std::vector<std::size_t>                next;
    std::pair<std::uint32_t, std::uint32_t> last{ 0, 0 };
};

// A write waiting for its command to END, which is where it takes effect (FileHarvest::Read::effLine/col): `X=v`
// at command position is dropped if a command word follows (`X=v cmd` reaches only cmd), and every write — a
// keyword's too — commits at the separator, the line end or the `)` that closes its command, so a right-hand
// side that spans lines (`X='a` + `'${X:?}`) still reads the caller's X. function: the function a `local` binds
// to. isImplicit: the REPLY / MAPFILE a `read` / `mapfile` writes when it names no variable, withdrawn when it does.
// isGlobal: a `declare -g` write, which sets the global even inside a function that made the name local.
struct ShellPending
{
    FileHarvest::Read write;
    std::uint32_t     function = UINT32_MAX;   // ShellScan::kNoFunction
    bool              isImplicit = false;
    bool              isGlobal = false;
};

// What the call-order rule (#1015) reads from one file's scan: every function body that opened with `{`, every command
// word that may name a function, and whether some function body was not a `{ … }` group (then the rule stands down).
struct ShellCallGraph
{
    // A function body (`{ … }`, or a tracked compound `if … fi` / `while … done` / `case … esac`): its name, where the
    // body opens, the function it is nested in (UINT32_MAX = none, ShellScan::kNoFunction), and whether it was defined
    // at the file's top level (in no function and no subshell). Parallel to functionEnds.
    struct FunctionDef
    {
        std::string_view                        name;
        std::pair<std::uint32_t, std::uint32_t> open{ 0, 0 };
        std::uint32_t                           parent = UINT32_MAX;
        bool                                    isTopLevel = false;
        bool                                    isSure = false;   // #1098 review: defined at top level by a statement that always runs
    };

    // A word at command position that may name a function: where it runs, and the function body it sits in.
    struct Call
    {
        std::string_view name;
        std::uint32_t    line = 0;
        std::uint32_t    col = 0;
        std::uint32_t    function = UINT32_MAX;
        bool             isSure = false;   // #1098 review: a top-level command that always runs, in this shell (shellIsSureCommand)
    };

    std::vector<FunctionDef> defs;                 // per function, in the order the bodies open
    std::string_view         headName;             // the head just seen: the name its `{` defines
    std::vector<Call>        calls;                // command words that look like a function name, in scan order
    std::vector<std::uint32_t> sureCalls;          // #1098 review: calls still marked isSure, ascending (a `|` / `&` pops them)
    std::vector<Call>        dynamicCalls;         // command words the scan cannot name (`"$1"`, `$cmd`, `eval`): any function
    std::vector<Call>        sources;              // `source FILE` / `. FILE`: a file the scan does not read may call any
                                                   // function here (#1082). Beside dynamicCalls, never in it: #1015's spans
                                                   // are certified against dynamicCalls alone
    std::vector<Call>        computedNames;        // a command-position `$( … )`: the command NAME is computed, so any
                                                   // function may run here (#1082). New-rule-only, like `sources`: entry
                                                   // evidence for the call-aware shadow rule, never dynamicCalls — that
                                                   // channel is what #1015's certified spans are keyed on
    bool                     hasUntrackedBody = false;   // a body the call graph cannot name (`f() ( … )`, `f() (( … ))`):
                                                         // its writes look top-level, so the rule cannot trust them
};

// The scanner's state across lines: quoting and command context nest (`"$( cmd "$X" )"`), and both `'…'` and `"…"`
// may span lines, so this is per FILE, like forEachCodeByte's block-comment flag.
struct ShellScan
{
    // What the words after a command keyword mean, until the command ends.
    enum class Kw : std::uint8_t { None, Decl, Export, Read, MapFile, ForName, GetOpts, PrintfV, Case, Shopt };
    static constexpr std::uint32_t kNoFunction = UINT32_MAX;

    using Pending = ShellPending;
    static_assert( kNoFunction == UINT32_MAX, "ShellPending::function and ShellCallGraph default to kNoFunction, spelled UINT32_MAX there" );

    struct Frame
    {
        bool          isDq = false;          // inside "…" (no words, no comments: one string)
        std::int32_t  parens = 0;            // a `$( … )` / `(( … ))` / `( … )` frame: open parens; 0 = the file's top level
        bool          isArith = false;       // `$(( … ))` / `(( … ))`: `<<` is a shift there, never a heredoc
        bool          isSubshell = false;    // `$( … )` / `( … )`: a child shell, whose writes end at its `)`
        bool          isLastPipeAtOpen = false;   // ShellScan::isLastPipe when it opened: a subshell's `shopt` ends at its `)`
        bool          isList = false;        // `X=( … )`: a compound assignment's element list, part of X's command
        std::uint32_t cases = 0;             // open `case … in` statements (their `esac` not met yet)
        bool          isPattern = false;     // a case pattern is next: its `)` ends the pattern, it closes no paren
        bool          atWordStart = true;
        bool          isCmdPos = true;       // the next word is a command name (or a prefix assignment)
        bool          isTest = false;        // the command is `[`, `[[` or `test`: a -n / -z operand is a set test
        bool          isDblTest = false;     // inside `[[ … ]]`: && || ( ) do not end it, `]]` does
        Kw            kw = Kw::None;
        bool          isDeclLocal = false;   // local, or declare/typeset inside a function: the write ends with it
        bool          isDeclKeep = false;    // a bare NAME keeps its inherited value (readonly, -x, -g, top-level declare)
        bool          isDeclGlobal = false;  // declare -g / typeset -g: the write is the global's, whatever the function made local
        char          optArg = 0;            // the option letter whose argument the next word is (read -p, mapfile -d, …)
        char          wrapper = 0;           // `builtin` / `command` at command position: 'b' / 'c', upper-cased once a
                                             // -v / -V makes it a lookup (which runs nothing); 0 when none is due (#1163)
        std::uint8_t  wordsLeft = 0;         // getopts: optstring to skip before the name
        std::vector<Pending>     pending;    // this command's writes, until it ends
        std::vector<std::size_t> childWrites;   // a subshell frame: fh.writes indices committed inside it
        ShellCommand             cmd;            // the current command's place in a pipeline or job
    };

    struct Brace
    {
        bool          isFunction = false;    // this `{` opened a function body
        std::uint32_t function = kNoFunction;   // a function body's index in functionEnds; a plain group's enclosing function
    };

    // The next stop byte at or after a position on one line, memoized: a query from inside the span the previous
    // one crossed has the same answer, so the many word starts one long word holds (`a(a(a(…`) share one scan.
    struct NextStop
    {
        std::uint32_t line = 0;
        std::size_t   from = 0;
        std::size_t   found = 0;
    };

    std::vector<Frame>         frames{ Frame{} };
    bool                       isInSingle = false;
    bool                       isAnsiC = false;        // the open single quote is `$'…'`: backslash escapes inside it
    bool                       isContinued = false;    // the previous line ended in `\`: the same command goes on
    std::vector<HeredocOpener> heredocs;               // bodies still to come, in opening order (`cat <<A <<B`)
    bool                       isFunctionNext = false; // `name()` or `function name` seen: the next compound command is its body
    bool                       isFunctionName = false; // `function` seen: the next word is the name
    std::vector<Brace>         braces;
    std::vector<std::pair<std::uint32_t, std::uint32_t>> functionEnds;   // per function: its closing `}`, `fi`, `done` or `esac` (line, col)
    std::vector<std::uint32_t> functions;              // open function bodies, innermost last (a `{ … }` group or a compound body)
    ShellCallGraph             callGraph;              // what the call-order rule reads (#1015); defs is parallel to functionEnds, one per entry
    std::vector<std::pair<std::size_t, std::uint32_t>>   scopedWrites;  // (fh.writes index, function) per local write
    std::vector<ShellFunctionWrite> functionWrites;    // every write inside a function body (shellCloseScopes)
    bool                       isLastPipe = false;     // `shopt -s lastpipe` in force here (a child's is undone at its end)
    ShellNarrowChain           narrowed;               // shellNarrowFrom's visit-once chain over fh.writes
    NextStop                   wordEnd, bracket;       // the next blank or `;&|`, the next `]`

    std::uint32_t function() const noexcept { return functions.empty() ? kNoFunction : functions.back(); }
};

// #1098 review (pt-act): how many constructs around the current command may keep it from running — each open if / while / until /
// for / select / case, a `{ … }` opened after && / ||, and a command after && / || — in code frames [0, frames). Counted across
// function bodies and child shells alike: a count too high only withholds or_literal=, never claims it.
inline std::uint8_t shellCondDepth( const ShellScan& st, std::size_t frames ) noexcept
{
    std::uint32_t depth = 0;
    for( std::size_t k = 0; k < frames && k < st.frames.size(); ++k )
    {
        const ShellScan::Frame& f = st.frames[k];
        if( f.isDq )
        {
            continue;
        }
        depth += f.cmd.isListTail ? 1u : 0u;
        depth += f.cmd.condCompounds;
    }
    return std::uint8_t( std::min<std::uint32_t>( depth, UINT8_MAX ) );
}

// #1098 review: the current command always runs when the file does, in the file's own shell — top level, in no function, no
// child shell, in no compound command at all (a `{ … } | cmd` group runs in a child), not after && / || or a `|`. A `|` or `&`
// that ends it later clears the mark (shellEndCommand).
inline bool shellIsSureCommand( const ShellScan& st ) noexcept
{
    return st.frames.size() == 1 && st.function() == ShellScan::kNoFunction && st.frames[0].cmd.compounds.empty()
        && !st.frames[0].cmd.isPipeTail && !st.frames[0].cmd.isListTail;
}

// A command word that may name a function, with whether it surely runs (kept on sureCalls so a `|` / `&` can take that back).
inline void shellRecordCall( ShellScan& st, std::string_view word, std::uint32_t lineNo, std::size_t at )
{
    const bool isSure = shellIsSureCommand( st );
    if( isSure )
    {
        st.callGraph.sureCalls.push_back( std::uint32_t( st.callGraph.calls.size() ) );
    }
    st.callGraph.calls.push_back( ShellCallGraph::Call{ word, lineNo, std::uint32_t( at ), st.function(), isSure } );
}

// #1098 review: a function definition made by a statement that always runs: top level, no child shell, nothing conditional around
// it (its own `{` body counts 0, shellCondDepth).
inline bool shellIsSureDefinition( const ShellScan& st ) noexcept
{
    return st.frames.size() == 1 && st.function() == ShellScan::kNoFunction && shellCondDepth( st, 1 ) == 0;
}

inline constexpr std::string_view kShellCmdSeparators = ";&|";   // the bytes that end a simple command

// The first byte at or after `from` for which `isStop` holds, or line.size(); memoized in `cache` (ShellScan::NextStop).
template<class IsStop>
inline std::size_t shellNextStop( ShellScan::NextStop& cache, std::string_view line, std::uint32_t lineNo, std::size_t from, IsStop&& isStop )
{
    if( cache.line == lineNo && cache.from <= from && from <= cache.found )
    {
        return cache.found;
    }
    std::size_t at = from;
    while( at < line.size() && !isStop( line[at] ) ) { ++at; }
    cache = ShellScan::NextStop{ lineNo, from, at };
    return at;
}

// The shape of one WORD at `at`: its leading identifier (if any), whether that identifier IS the word (a bare
// NAME), and whether it is an assignment (`NAME=`, `NAME+=`, `NAME[i]=` — an element write — but not `NAME==`).
// The word ends at a blank, `;&|` or a paren (`name()` is the word `name`); a subscript runs to its `]` even past a
// paren (`X[$(f)]=v`). Both searches are memoized per line, so a line of one long word stays linear.
struct ShellWord
{
    std::string_view name;
    std::string_view word;
    bool             isBare    = false;
    bool             isAssign  = false;
    bool             isElement = false;
};

inline ShellWord shellWordShape( std::string_view line, std::size_t at, std::uint32_t lineNo, ShellScan& st )
{
    ShellWord   w;
    std::size_t k = at;
    if( std::isalpha( (unsigned char)line[at] ) || line[at] == '_' )
    {
        w.name = takeIdent( line, k );
    }
    const std::size_t looseEnd = shellNextStop( st.wordEnd, line, lineNo, at, []( char c )
    {
        return std::isspace( (unsigned char)c ) || kShellCmdSeparators.find( c ) != std::string_view::npos;
    } );
    std::size_t wordEnd = k;
    while( wordEnd < looseEnd && line[ wordEnd ] != '(' && line[ wordEnd ] != ')' ) { ++wordEnd; }
    w.word = line.substr( at, wordEnd - at );
    if( w.name.empty() )
    {
        return w;
    }
    w.isBare = k == wordEnd;
    if( k < looseEnd && line[k] == '[' )
    {
        const std::size_t rb = shellNextStop( st.bracket, line, lineNo, k, []( char c ) { return c == ']'; } );
        k = rb < looseEnd ? rb + 1 : looseEnd;   // X[i]=v: an element write of X
        w.isElement = true;
    }
    if( k < line.size() && line[k] == '+' ) { ++k; }
    w.isAssign = k < line.size() && line[k] == '=' && !( k + 1 < line.size() && line[ k + 1 ] == '=' );   // ((X==1)) tests
    return w;
}

// `<f`, `>f`, `2>f`, `<`: a redirection, which ends a keyword's name list (`read -r line < VERSION` writes `line`).
using shellword::shellIsRedirect;   // infra/shellword.h, shared with shstatus.h

// One option word of local / declare / typeset / readonly. -p, -f and -F print a variable or name functions:
// nothing after them is written. -g makes an in-function declare global; -g and -x leave a bare NAME's inherited
// value in place (`declare -x TOKEN` exports the caller's TOKEN, it does not set one).
inline void shellDeclOption( ShellScan::Frame& f, std::string_view opt )
{
    for( const char c : opt.substr( 1 ) )
    {
        if( c == 'p' || c == 'f' || c == 'F' )
        {
            f.kw = ShellScan::Kw::None;
            return;
        }
        if( c == 'g' ) { f.isDeclLocal = false;  f.isDeclGlobal = true; }
        if( c == 'g' || c == 'x' ) { f.isDeclKeep = true; }
    }
}

// A word inside a keyword's argument list (f.kw != None, or a pending option argument): does it WRITE its name?
// Advances the keyword state. Only called while a keyword is open.
inline bool shellKeywordArgWrites( ShellScan::Frame& f, const ShellWord& w )
{
    using Kw = ShellScan::Kw;
    if( shellIsRedirect( w.word ) )
    {
        f.kw = Kw::None;  f.optArg = 0;
        return false;
    }
    const bool isOption = w.word.size() > 1 && w.word[0] == '-';
    if( f.optArg != 0 )
    {
        const bool isArrayName = f.optArg == 'a' && w.isBare;   // read -a NAME, printf -v NAME
        f.optArg = 0;
        return isArrayName;
    }
    switch( f.kw )
    {
        case Kw::Decl:      // local / declare / typeset / readonly
            if( isOption ) { shellDeclOption( f, w.word ); return false; }
            return w.isAssign || ( w.isBare && !f.isDeclKeep );
        case Kw::Export:    return w.isAssign;   // a bare `export X` publishes the inherited value — no write
        case Kw::Read:
        case Kw::MapFile:
        {
            const std::string_view takesArg = f.kw == Kw::Read ? std::string_view( "adinNptu" ) : std::string_view( "dnOsuCc" );
            if( isOption && takesArg.find( w.word.back() ) != std::string_view::npos )
            {
                f.optArg = w.word.back();
            }
            return !isOption && w.isBare;
        }
        case Kw::GetOpts:   // getopts OPTSTRING NAME
            if( f.wordsLeft > 0 ) { --f.wordsLeft; return false; }
            f.kw = Kw::None;
            return w.isBare;
        case Kw::ForName:   // for NAME in … / select NAME in …
            f.kw = Kw::None;
            return w.isBare;
        case Kw::PrintfV:   // printf -v NAME …: the next bare word is written, exactly like read -a
            f.optArg = w.word == "-v" ? 'a' : 0;
            f.kw     = Kw::None;
            return false;
        case Kw::Case:      // never reached: shellCaseWord consumes a case's words
        case Kw::Shopt:     // never reached: shellShoptWord consumes shopt's words
        case Kw::None:
            return false;
    }
    return false;
}

// The command words that open a keyword argument list, and the reserved words after which a command still follows.
// implicit: the variable the command sets by itself — always (select: REPLY, getopts: OPTARG once it names its
// variable) or when it names none (read: REPLY, mapfile: MAPFILE).
struct ShellKeyword { std::string_view word; ShellScan::Kw kw; std::uint8_t wordsLeft; std::string_view implicit = {}; };
inline constexpr ShellKeyword kShellKeywords[] = {
    { "local", ShellScan::Kw::Decl, 0 },     { "declare", ShellScan::Kw::Decl, 0 },   { "typeset", ShellScan::Kw::Decl, 0 },
    { "readonly", ShellScan::Kw::Decl, 0 },  { "export", ShellScan::Kw::Export, 0 },  { "read", ShellScan::Kw::Read, 0, "REPLY" },
    { "mapfile", ShellScan::Kw::MapFile, 0, "MAPFILE" }, { "readarray", ShellScan::Kw::MapFile, 0, "MAPFILE" },
    { "for", ShellScan::Kw::ForName, 0 },    { "select", ShellScan::Kw::ForName, 0, "REPLY" },
    { "getopts", ShellScan::Kw::GetOpts, 1, "OPTARG" }, { "printf", ShellScan::Kw::PrintfV, 0 },
    { "shopt", ShellScan::Kw::Shopt, 0 },
};
inline constexpr std::string_view kShellReservedWords[] = {
    "if", "then", "else", "elif", "do", "while", "until", "!", "time", "{", "}", "function",
};

// `name()`, `name ()`, `name(){`: a function definition's head, so the next `{` opens its body.
inline bool shellIsFunctionHead( std::string_view line, std::size_t at, const ShellWord& w ) noexcept
{
    const std::size_t parens = w.word.find( "()" );
    if( parens != std::string_view::npos )
    {
        return parens > 0;
    }
    std::size_t k = at + w.word.size();
    while( k < line.size() && ( line[k] == ' ' || line[k] == '\t' ) ) { ++k; }
    if( w.word.empty() || k >= line.size() || line[k] != '(' )
    {
        return false;
    }
    for( ++k; k < line.size() && ( line[k] == ' ' || line[k] == '\t' ); ++k ) {}
    return k < line.size() && line[k] == ')';
}

// A plain Bash identifier: the only function names the call-order rule follows (#1015). A function named with `-`, `.`
// or `:` keeps its reads, as every function did before.
inline bool shellIsPlainName( std::string_view s ) noexcept
{
    return !s.empty() && !std::isdigit( static_cast<unsigned char>( s[0] ) )
        && std::all_of( s.begin(), s.end(), []( char c ) { return identByte( static_cast<unsigned char>( c ) ); } );
}

// `{` / `}` at command position: a group opens or closes. A `{` right after a function head opens that function's
// body, and its `}` is where the function's local writes stop shadowing.
inline void shellBraceWord( bool isOpen, std::uint32_t lineNo, std::size_t at, ShellScan& st )
{
    if( isOpen )
    {
        const bool    isFunction = std::exchange( st.isFunctionNext, false );
        std::uint32_t function   = st.function();
        if( isFunction )
        {
            function = std::uint32_t( st.functionEnds.size() );
            st.functionEnds.emplace_back( UINT32_MAX, UINT32_MAX );
            st.callGraph.defs.push_back( ShellCallGraph::FunctionDef{ std::exchange( st.callGraph.headName, {} ), { lineNo, std::uint32_t( at ) },
                                                                       st.function(), st.function() == ShellScan::kNoFunction && st.frames.size() == 1, shellIsSureDefinition( st ) } );
            st.functions.push_back( function );
        }
        st.braces.push_back( ShellScan::Brace{ isFunction, function } );
        return;
    }
    if( st.braces.empty() )
    {
        return;
    }
    if( st.braces.back().isFunction )
    {
        const std::uint32_t function = st.braces.back().function;
        st.functionEnds[ function ] = { lineNo, std::uint32_t( at ) };
        if( !st.functions.empty() && st.functions.back() == function )
        {
            st.functions.pop_back();
        }
    }
    st.braces.pop_back();
}

// A write of `name` by the command whose word starts at `at`, waiting in the frame until that command ends.
inline void shellHoldWrite( ShellScan::Frame& f, std::string_view name, std::uint32_t lineNo, std::size_t at, std::uint32_t function, bool isImplicit = false )
{
    f.pending.push_back( ShellScan::Pending{ FileHarvest::Read{ std::string( name ), lineNo, {}, 0, std::uint32_t( at ) }, function, isImplicit } );
}

// A command word that is not `{` / `}`: a function head (`f()`, or `function` whose name comes next), or a word that may
// call a function (#1015). A compound body (`if … fi`, `while … done`, `case … esac`) is bound by shellTrackBodyOpen;
// any other non-brace spelling (`f() ( … )`, `f() (( … ))`) marks the body untracked, so the rule stands down for the file.
inline void shellHeadOrCall( std::string_view line, std::size_t at, const ShellWord& w, std::uint32_t lineNo, ShellScan& st )
{
    st.callGraph.hasUntrackedBody = st.callGraph.hasUntrackedBody || st.isFunctionNext;
    st.isFunctionNext             = shellIsFunctionHead( line, at, w );
    st.isFunctionName             = w.word == "function";
    if( st.isFunctionNext )
    {
        st.callGraph.headName = w.word.substr( 0, w.word.find( "()" ) );
    }
    else if( !st.isFunctionName && ( w.word == "source" || w.word == "." ) )
    {
        // `source FILE` / `. FILE` runs a file this scan never reads, and that file may call any function here (#1082).
        // Recorded BESIDE dynamicCalls, never in it: #1015's spans are certified against dynamicCalls alone, and a
        // source position there would move them.
        st.callGraph.sources.push_back( ShellCallGraph::Call{ w.word, lineNo, std::uint32_t( at ), st.function() } );
        // The word is ALSO the ordinary call candidate: Bash runs a user function named `source` in place of the
        // builtin, so the record is truthful, and without it shellFollowedFunctions sees a mention with no call to
        // explain it and refuses to follow the function — which un-drops a #1015 read the merge-base hid (#1163 review).
        // With no such definition the record is inert, and a `.` word is no plain name (no `.` function is followable).
        if( shellIsPlainName( w.word ) )
        {
            shellRecordCall( st, w.word, lineNo, at );
        }
    }
    else if( !st.isFunctionName && shellIsPlainName( w.word ) && w.word != "eval" )
    {
        shellRecordCall( st, w.word, lineNo, at );
    }
    else if( !st.isFunctionName && ( w.word == "eval" || w.word.find_first_of( "$`" ) != std::string_view::npos ) )
    {
        st.callGraph.dynamicCalls.push_back( ShellCallGraph::Call{ w.word, lineNo, std::uint32_t( at ), st.function() } );
    }
}

// Arm the wrapper state when a `builtin` / `command` word starts a command (#1163 review): the next non-option word is
// the command it wraps. A named helper, not an inline branch, so shellCommandWord's own decision count does not move.
inline void shellNoteWrapper( const ShellWord& w, ShellScan::Frame& f )
{
    if( w.word == "builtin" || w.word == "command" )
    {
        f.wrapper = w.word == "builtin" ? 'b' : 'c';
    }
}

// A word offered to an armed `builtin` / `command` wrapper (#1163 review): skip its option words, upper-case the state
// on a -v / -V (a lookup runs nothing, so it is never a site), and record a wrapped `source` / `.` at the word's OWN
// position and enclosing function. No call record: both wrappers run the builtin, so no user function shadows it here.
inline void shellWrapperWord( const ShellWord& w, std::size_t at, std::uint32_t lineNo, ShellScan& st )
{
    ShellScan::Frame& f = st.frames.back();
    if( f.wrapper == 0 )
    {
        return;
    }
    if( w.isAssign )
    {
        return;   // `command X=1 cmd`: the prefix assignment only reaches the command still to come
    }
    if( w.word.size() > 1 && w.word.front() == '-' )
    {
        if( w.word.find( 'v' ) != std::string_view::npos || w.word.find( 'V' ) != std::string_view::npos )
        {
            f.wrapper = char( std::toupper( static_cast<unsigned char>( f.wrapper ) ) );
        }
        return;   // an option word: the command word is still to come
    }
    if( !std::isupper( static_cast<unsigned char>( f.wrapper ) ) && ( w.word == "source" || w.word == "." ) )
    {
        st.callGraph.sources.push_back( ShellCallGraph::Call{ w.word, lineNo, std::uint32_t( at ), st.function() } );
    }
    f.wrapper = 0;
}

// The COMMAND word of a simple command: a test opens a test context, a keyword opens its argument list, a group or
// function definition updates the scope state, and position-after-a-reserved-word continues.
inline void shellCommandWord( std::string_view line, std::size_t at, const ShellWord& w, std::uint32_t lineNo, ShellScan& st )
{
    ShellScan::Frame& f = st.frames.back();
    if( std::exchange( st.isFunctionName, false ) )
    {
        st.isFunctionNext = true;   // `function NAME`: the name; its body follows
        st.callGraph.headName = w.word.substr( 0, w.word.find( "()" ) );
        return;
    }
    if( w.word == "{" || w.word == "}" )
    {
        shellBraceWord( w.word == "{", lineNo, at, st );
        return;   // reserved words: a command still follows
    }
    shellHeadOrCall( line, at, w, lineNo, st );
    shellNoteWrapper( w, f );
    f.isTest    = w.word == "[" || w.word == "[[" || w.word == "test";
    f.isDblTest = w.word == "[[";
    f.isCmdPos  = std::find( std::begin( kShellReservedWords ), std::end( kShellReservedWords ), w.word ) != std::end( kShellReservedWords );
    const ShellKeyword* kw = findByField( kShellKeywords, &ShellKeyword::word, w.word );
    if( kw != nullptr )
    {
        const bool isInFunction = st.function() != ShellScan::kNoFunction;
        const bool isScopable   = kw->kw == ShellScan::Kw::Decl && w.word != "readonly";
        f.kw          = kw->kw;
        f.wordsLeft   = kw->wordsLeft;
        f.isDeclLocal = isScopable && ( w.word == "local" || isInFunction );
        f.isDeclGlobal = false;
        f.isDeclKeep  = kw->kw == ShellScan::Kw::Decl && !f.isDeclLocal;   // readonly X / top-level declare X keep X
        if( kw->kw == ShellScan::Kw::Read || kw->kw == ShellScan::Kw::MapFile || w.word == "select" )
        {
            shellHoldWrite( f, kw->implicit, lineNo, at, ShellScan::kNoFunction, /*isImplicit=*/w.word != "select" );
        }
    }
}

// A name a keyword's argument list writes: held until the command ends. A `read`/`mapfile` that names a variable
// withdraws its implicit REPLY/MAPFILE; `getopts` naming its variable also sets OPTARG.
inline void shellKeywordWrite( std::size_t at, const ShellWord& w, ShellScan::Kw kwBefore, std::uint32_t lineNo, ShellScan& st )
{
    ShellScan::Frame&   f       = st.frames.back();
    const bool          isLocal = kwBefore == ShellScan::Kw::Decl && f.isDeclLocal && st.function() != ShellScan::kNoFunction;
    std::erase_if( f.pending, []( const ShellScan::Pending& p ) { return p.isImplicit; } );
    shellHoldWrite( f, w.name, lineNo, at, isLocal ? st.function() : ShellScan::kNoFunction );
    f.pending.back().isGlobal = kwBefore == ShellScan::Kw::Decl && f.isDeclGlobal;
    if( kwBefore == ShellScan::Kw::GetOpts )
    {
        shellHoldWrite( f, "OPTARG", lineNo, at, ShellScan::kNoFunction );
    }
}

// A word inside an arithmetic frame (`(( … ))`, `$(( … ))`, `for (( … ))`): `NAME=v`, `NAME op= v`, `NAME++` and `++NAME`
// assign NAME (held, like any write, until the expression's command ends); `NAME==v`, `NAME<=v` and a bare NAME read it.
inline void shellArithWord( std::string_view line, std::size_t at, std::uint32_t lineNo, ShellScan::Frame& f )
{
    std::size_t k = at;
    const bool  isPreStep = k + 1 < line.size() && ( line[k] == '+' || line[k] == '-' ) && line[ k + 1 ] == line[k];
    k += isPreStep ? 2 : 0;
    if( k >= line.size() || !( std::isalpha( (unsigned char)line[k] ) || line[k] == '_' ) )
    {
        return;
    }
    const std::size_t      nameAt = k;
    const std::string_view name   = takeIdent( line, k );
    while( k < line.size() && ( line[k] == ' ' || line[k] == '\t' ) ) { ++k; }
    const std::string_view rest = line.substr( k );
    bool isAssign = isPreStep || rest.starts_with( "++" ) || rest.starts_with( "--" );
    for( const std::string_view op : { "=", "+=", "-=", "*=", "/=", "%=", "<<=", ">>=", "&=", "^=", "|=" } )
    {
        isAssign = isAssign || ( rest.starts_with( op ) && !( rest.size() > op.size() && rest[ op.size() ] == '=' ) );
    }
    if( isAssign && name.size() <= kMaxEnvNameLen )
    {
        shellHoldWrite( f, name, lineNo, nameAt, ShellScan::kNoFunction );
    }
}

// `case WORD in`, its patterns and its `esac`. Returns true when the word was case syntax (consumed here).
inline bool shellCaseWord( const ShellWord& w, ShellScan::Frame& f )
{
    if( f.kw == ShellScan::Kw::Case )
    {
        if( w.word == "in" )
        {
            f.kw = ShellScan::Kw::None;  ++f.cases;  f.isPattern = true;
        }
        return true;   // the subject word
    }
    const bool isEsac = w.word == "esac" && f.cases > 0 && ( f.isPattern || f.isCmdPos );
    if( isEsac )
    {
        --f.cases;  f.isPattern = false;  f.isCmdPos = false;
        return true;
    }
    if( f.isPattern )
    {
        return true;   // a pattern word (`a|b`): never a command or an assignment
    }
    if( f.isCmdPos && w.word == "case" )
    {
        f.pending.clear();  f.kw = ShellScan::Kw::Case;  f.isCmdPos = false;
        return true;
    }
    return false;
}

// A write stops shadowing at (line, col) if that comes before the end it already has.
inline void shellNarrowScope( FileHarvest::Read& w, std::uint32_t line, std::uint32_t col ) noexcept
{
    if( std::tie( line, col ) < std::tie( w.scopeLine, w.scopeCol ) )
    {
        w.scopeLine = line;
        w.scopeCol  = col;
    }
}

// fh.writes[from, size) were made in a child shell that ends at (line, col): none of them shadows anything past it.
// Each write is visited ONCE over the whole scan: nested background groups (`{ V=1` … `} &` N deep) re-walked every
// inner group's writes at each enclosing close, quadratic in the depth (#688 review, CodeRabbit 4614203147: 160,000
// levels took 23 s). A write narrowed earlier already ends at or before (line, col), so st.narrowed skips it.
inline void shellNarrowFrom( ShellScan& st, FileHarvest& fh, std::size_t from, std::uint32_t line, std::size_t col )
{
    DASSERT( std::pair( line, std::uint32_t( col ) ) >= st.narrowed.last );
    st.narrowed.last = { line, std::uint32_t( col ) };
    std::vector<std::size_t>& next = st.narrowed.next;
    const std::size_t         end  = fh.writes.size();
    for( std::size_t k = next.size(); k <= end; ++k )
    {
        next.push_back( k );   // writes committed since the last call start open; next[end] is the end sentinel
    }
    const auto firstOpen = [ & ]( std::size_t k )   // the first open write at or after k (path halving)
    {
        while( next[k] != k )
        {
            next[k] = next[ next[k] ];
            k       = next[k];
        }
        return k;
    };
    for( std::size_t k = firstOpen( std::min( from, end ) ); k < end; k = firstOpen( k ) )
    {
        shellNarrowScope( fh.writes[k], line, std::uint32_t( col ) );
        next[k] = k + 1;
    }
}

// The writes at `indices` were made in a child shell that ends at (line, col): `v=$(TOKEN=x)` sets no TOKEN for the
// script.
inline void shellNarrowEach( FileHarvest& fh, const std::vector<std::size_t>& indices, std::uint32_t line, std::size_t col ) noexcept
{
    for( const std::size_t k : indices )
    {
        shellNarrowScope( fh.writes[k], line, std::uint32_t( col ) );
    }
}

// `shopt -s NAME …` / `shopt -u NAME …`: only lastpipe matters here (ShellScan::isLastPipe, file order). The frame's
// wordsLeft holds the mode while the list runs: 1 = -s, 2 = -u. It takes effect at once; when the shopt turns out to
// have run in a child shell (`( shopt -u lastpipe )`, `shopt -u lastpipe &`), the end of that child undoes it.
// Not tracked: `set -m` (job control on), under which Bash runs a pipeline's last command in a child shell even with
// lastpipe set, so that command's write is taken as the script's and can hide a later read (--help says so).
inline void shellShoptWord( const ShellWord& w, ShellScan::Frame& f, ShellScan& st )
{
    if( w.word == "-s" || w.word == "-u" )
    {
        f.wordsLeft = w.word == "-s" ? 1 : 2;
        return;
    }
    if( w.word == "lastpipe" && f.wordsLeft != 0 )
    {
        st.isLastPipe = f.wordsLeft == 1;
    }
}

inline constexpr std::string_view kShellCompoundOpeners[] = { "if", "while", "until", "for", "select", "case", "{" };
inline constexpr std::string_view kShellCompoundClosers[] = { "fi", "done", "esac", "}" };

// `f() if … fi`, `f() while … done`, `f() case … esac`: the compound command at command position is the function's
// body, so its closer is where the function's local/declare writes stop shadowing, exactly like a `{ … }` body's `}`.
// Plain writes stay call-unaware, as they are in a `{ … }` body (#1082). A `{` is left to shellBraceWord, which owns
// the brace stack. Returns the body's function id, or kNoFunction when this compound opens no body. The callGraph def
// is appended in lockstep with functionEnds (#1015): the call graph indexes functions by that id.
inline std::uint32_t shellTrackBodyOpen( ShellScan& st, std::string_view opener, std::uint32_t lineNo, std::size_t at )
{
    if( !st.isFunctionNext || opener == "{" )
    {
        return ShellScan::kNoFunction;
    }
    const std::uint32_t function = std::uint32_t( st.functionEnds.size() );
    st.functionEnds.emplace_back( UINT32_MAX, UINT32_MAX );
    st.callGraph.defs.push_back( ShellCallGraph::FunctionDef{ std::exchange( st.callGraph.headName, {} ), { lineNo, std::uint32_t( at ) },
                                                               st.function(), st.function() == ShellScan::kNoFunction && st.frames.size() == 1, shellIsSureDefinition( st ) } );
    st.functions.push_back( function );
    st.isFunctionNext = false;
    return function;
}

// The compound that was a function's body closed at (line, col): record where its local/declare writes stop shadowing
// and close the body. A compound that opened no body is a no-op.
inline void shellTrackBodyClose( ShellScan& st, const ShellCompound& closed, std::uint32_t lineNo, std::size_t at )
{
    if( closed.function == ShellScan::kNoFunction )
    {
        return;
    }
    st.functionEnds[ closed.function ] = { lineNo, std::uint32_t( at ) };
    if( !st.functions.empty() && st.functions.back() == closed.function )
    {
        st.functions.pop_back();
    }
}

// A compound command opens or closes at command position (an `esac` also where a pattern is due). One that is a
// pipeline component runs in a child shell: after a `|` it ends at its closer (unless lastpipe runs the pipeline's
// last command here), and before a `|` or `&` at that separator (ShellCommand::compoundFrom, shellEndCommand).
inline void shellCompoundWord( const ShellWord& w, std::uint32_t lineNo, std::size_t at, ShellScan& st, FileHarvest& fh )
{
    ShellScan::Frame& f     = st.frames.back();
    const bool        isCmd = f.isCmdPos && !f.isPattern && f.kw == ShellScan::Kw::None;
    const auto        isIn  = [ & ]( const auto& words ) { return std::find( std::begin( words ), std::end( words ), w.word ) != std::end( words ); };
    if( isCmd && isIn( kShellCompoundOpeners ) )
    {
        const std::uint32_t function = shellTrackBodyOpen( st, w.word, lineNo, at );
        const bool isCond = w.word != "{" || f.cmd.isListTail;   // #1098 review: a `{ … }` group always runs, unless after && / ||
        f.cmd.compounds.push_back( ShellCompound{ fh.writes.size(), f.cmd.listFrom, std::exchange( f.cmd.isPipeTail, false ),
                                                  st.isLastPipe, f.cmd.isLastPipeAtList, function, isCond } );
        f.cmd.condCompounds += isCond ? 1u : 0u;
        return;
    }
    const bool isEsac = w.word == "esac" && f.cases > 0 && ( f.isPattern || f.isCmdPos );
    if( f.cmd.compounds.empty() || !( isEsac || ( isCmd && isIn( kShellCompoundClosers ) ) ) )
    {
        return;
    }
    const ShellCompound closed = f.cmd.compounds.back();
    f.cmd.compounds.pop_back();
    f.cmd.condCompounds -= closed.isCond ? 1u : 0u;
    shellTrackBodyClose( st, closed, lineNo, at );
    if( closed.isAfterPipe && !closed.isLastPipeAtOpen )   // lastpipe as the pipeline started decides where it runs
    {
        shellNarrowFrom( st, fh, closed.writesFrom, lineNo, at );
        st.isLastPipe = closed.isLastPipeAtOpen;
    }
    f.cmd.compoundFrom         = closed.writesFrom;
    f.cmd.isLastPipeAtCompound = closed.isLastPipeAtOpen;
    f.cmd.listFrom             = closed.listFrom;   // the lists inside it ended; the one it is a command of goes on
    f.cmd.isLastPipeAtList     = closed.isLastPipeAtList;
}

// One WORD that starts at `at` in a command context: an assignment, a declaration keyword, or the name a
// keyword's argument list writes. Every write waits in the frame's pending list until its command ends (a prefix
// assignment is dropped there if a command word follows); the frame's command state advances.
inline void shellWordAt( std::string_view line, std::size_t at, std::uint32_t lineNo, ShellScan& st, FileHarvest& fh )
{
    ShellScan::Frame& f = st.frames.back();
    if( f.isList )
    {
        return;   // the elements of `X=( … )`: values, never commands or assignments
    }
    if( f.isArith )
    {
        shellArithWord( line, at, lineNo, f );
        return;   // (( … )): no commands, only arithmetic assignments
    }
    f.cmd.hasWords = true;
    if( std::exchange( f.cmd.isRedirTarget, false ) )
    {
        return;   // `X=v >/dev/null`: the file a redirection names; X=v is still an assignment-only command
    }
    const ShellWord w = shellWordShape( line, at, lineNo, st );
    shellWrapperWord( w, at, lineNo, st );   // a word due to an armed `builtin` / `command` (#1163 review)
    if( f.kw == ShellScan::Kw::Shopt )
    {
        shellShoptWord( w, f, st );
        return;
    }
    shellCompoundWord( w, lineNo, at, st, fh );
    if( shellCaseWord( w, f ) )
    {
        return;
    }
    if( f.isDblTest )
    {
        if( w.word == "]]" ) { f.isDblTest = false;  f.isTest = false; }
        return;   // inside [[ … ]] nothing is assigned and no command starts
    }
    if( f.kw != ShellScan::Kw::None || f.optArg != 0 )
    {
        const ShellScan::Kw kwBefore = f.kw;
        if( shellKeywordArgWrites( f, w ) )
        {
            shellKeywordWrite( at, w, kwBefore, lineNo, st );
        }
        return;
    }
    if( !f.isCmdPos )
    {
        return;
    }
    if( w.isAssign )
    {
        shellHoldWrite( f, w.name, lineNo, at, ShellScan::kNoFunction );
        f.pending.back().write.isElement = w.isElement;   // X[i]=v: hides ${X[…]} reads, not the scalar $X
        return;   // command position continues: `X=v cmd`
    }
    if( shellIsRedirect( w.word ) )
    {
        return;   // `X=v <<EOF`, `X=v 2>err`: a redirection, not a command word
    }
    f.pending.clear();   // `X=v cmd`: the assignments only reached cmd's environment
    shellCommandWord( line, at, w, lineNo, st );
}

// The innermost frame `isWanted` accepts, or nullptr. Scan is ShellScan or const ShellScan.
template<class Scan, class IsWanted>
inline auto* shellInnermost( Scan& st, IsWanted&& isWanted ) noexcept
{
    using FramePtr = decltype( &st.frames.back() );
    for( auto it = st.frames.rbegin(); it != st.frames.rend(); ++it )
    {
        if( isWanted( *it ) )
        {
            return FramePtr( &*it );
        }
    }
    return FramePtr( nullptr );
}

// The nearest enclosing subshell frame (`$( … )`, `( … )`), or nullptr at the top level.
inline ShellScan::Frame* shellSubshell( ShellScan& st ) noexcept
{
    return shellInnermost( st, []( const ShellScan::Frame& f ) { return f.isSubshell; } );
}

// fh.writes[from, size) were set inside whatever subshell encloses the scan now: they end at its `)`.
inline void shellNoteSubshellWrites( ShellScan& st, const FileHarvest& fh, std::size_t from )
{
    if( ShellScan::Frame* sub = shellSubshell( st ); sub != nullptr )
    {
        for( std::size_t k = from; k < fh.writes.size(); ++k )
        {
            sub->childWrites.push_back( k );
        }
    }
}

// The frame's command ENDED at (lineNo, col) — a `;` `&` `|`, a paren, the start of the next command line, the end of
// `$( … )` or of the file: each held write takes effect there.
// #1098: the child shells and element lists open in frames [0, frames): what a pass-through's self-read must share with
// its write for the default it holds to be the value written (`X="$( f "${X:-d}" )"` writes f's output, not the default).
inline std::uint8_t shellCodeDepth( const ShellScan& st, std::size_t frames ) noexcept
{
    std::uint32_t depth = 0;
    for( std::size_t k = 0; k < frames && k < st.frames.size(); ++k )
    {
        const ShellScan::Frame& f = st.frames[k];
        depth += f.isSubshell || f.isArith || f.isList ? 1u : 0u;
    }
    return std::uint8_t( std::min<std::uint32_t>( depth, UINT8_MAX ) );
}

inline void shellCommitPending( ShellScan& st, ShellScan::Frame& f, FileHarvest& fh, std::uint32_t lineNo, std::size_t col )
{
    const std::size_t   from      = fh.writes.size();
    const std::uint32_t enclosing = st.function();
    std::size_t frameAt = 0;   // f's place in st.frames (every caller passes one of them; past the end if not)
    while( frameAt < st.frames.size() && &st.frames[ frameAt ] != &f ) { ++frameAt; }
    const std::uint8_t  codeDepth = shellCodeDepth( st, frameAt + 1 );
    const std::uint8_t  condDepth = shellCondDepth( st, frameAt + 1 );
    for( ShellScan::Pending& p : f.pending )
    {
        p.write.effLine   = lineNo;
        p.write.col       = std::uint32_t( col );
        p.write.codeDepth = codeDepth;
        p.write.condDepth = condDepth;
        if( p.function != ShellScan::kNoFunction )
        {
            st.scopedWrites.emplace_back( fh.writes.size(), p.function );
        }
        if( enclosing != ShellScan::kNoFunction )
        {
            st.functionWrites.push_back( ShellFunctionWrite{ fh.writes.size(), enclosing, p.function != ShellScan::kNoFunction, p.isGlobal } );
        }
        fh.writes.push_back( std::move( p.write ) );
    }
    f.pending.clear();
    shellNoteSubshellWrites( st, fh, from );
}

// #1098 review: the calls from `from` on ran in a child shell (a `|` / `&` ended their command): none of them surely ran here.
// Each sure call is cleared at most once, so nested background groups stay linear.
inline void shellUnsureChildCalls( ShellCallGraph& cg, std::size_t from )
{
    while( !cg.sureCalls.empty() && cg.sureCalls.back() >= from )
    {
        cg.calls[ cg.sureCalls.back() ].isSure = false;
        cg.sureCalls.pop_back();
    }
}

// A command ended: the next one's calls start at `calls`, and so do its list's when the list ended too.
inline void shellAdvanceCallMarks( ShellCommand& cmd, std::size_t calls, bool isListEnded ) noexcept
{
    cmd.callsFrom     = calls;
    cmd.listCallsFrom = isListEnded ? calls : cmd.listCallsFrom;
}

// What ended a command: a list separator (`;`, a new line, a paren), a `&&` / `||` (the list goes on), a `|` (or
// `|&`), or a background `&`.
enum class ShellSep : std::uint8_t { List, AndOr, Pipe, Background };

// The frame's current command ENDED at (lineNo, col) because of `sep`: its held writes take effect there. A command
// before a `|` or `&`, or after a `|` (unless lastpipe runs the pipeline's last command here), ran in a child shell,
// so everything it wrote — and a compound command that ends right before a `|` / `&` — stops shadowing at once. A `&`
// backgrounds the whole && / || list it ends (`X=1 && cmd &`), so every command of that list ran in the child.
inline void shellEndCommand( ShellScan& st, ShellScan::Frame& f, FileHarvest& fh, std::uint32_t lineNo, std::size_t col, ShellSep sep )
{
    const bool isChildSep = sep == ShellSep::Pipe || sep == ShellSep::Background;
    const bool isChild    = isChildSep || ( f.cmd.isPipeTail && !f.cmd.isLastPipeAtCmd );
    shellCommitPending( st, f, fh, lineNo, col );
    if( isChild )
    {
        shellUnsureChildCalls( st.callGraph, sep == ShellSep::Background ? std::min( f.cmd.listCallsFrom, f.cmd.callsFrom ) : f.cmd.callsFrom );
        const std::size_t from = sep == ShellSep::Background ? std::min( f.cmd.listFrom, f.cmd.writesFrom ) : f.cmd.writesFrom;
        shellNarrowFrom( st, fh, std::min( from, fh.writes.size() ), lineNo, col );
        // a shopt in the child changed the child's options: back to the value where the child began (the whole list
        // for a `&`, the compound command before a `|`, else this command)
        st.isLastPipe = sep == ShellSep::Background ? f.cmd.isLastPipeAtList
                      : ( isChildSep && f.cmd.compoundFrom != SIZE_MAX ) ? f.cmd.isLastPipeAtCompound
                                                                         : f.cmd.isLastPipeAtCmd;
    }
    if( isChildSep && f.cmd.compoundFrom != SIZE_MAX )
    {
        shellNarrowFrom( st, fh, f.cmd.compoundFrom, lineNo, col );
    }
    // The list goes on past a `&&` / `||`, also onto the next line (`a &&` + `b`: that new line ends a command with
    // no word); a `|` is inside one of its pipelines. Anything else ended it.
    const bool isListOpen = sep == ShellSep::AndOr || ( sep == ShellSep::List && f.cmd.isListTail && !f.cmd.hasWords );
    if( !isListOpen && sep != ShellSep::Pipe )
    {
        f.cmd.listFrom         = fh.writes.size();
        f.cmd.isLastPipeAtList = st.isLastPipe;
    }
    shellAdvanceCallMarks( f.cmd, st.callGraph.calls.size(), !isListOpen && sep != ShellSep::Pipe );
    f.cmd.isLastPipeAtCmd = st.isLastPipe;
    f.cmd.isListTail    = isListOpen;
    f.cmd.compoundFrom  = SIZE_MAX;
    f.cmd.writesFrom    = fh.writes.size();
    f.cmd.isPipeTail    = sep == ShellSep::Pipe;
    f.cmd.hasWords      = false;
    f.cmd.isRedirTarget = false;
}

// Whether an expansion in the current frame is an operand of `[` / `[[` / `test`: the nearest CODE frame decides
// (`[ -n "$X" ]` meets $X inside a "…" frame).
inline bool shellIsTestCtx( const ShellScan& st ) noexcept
{
    const ShellScan::Frame* code = shellInnermost( st, []( const ShellScan::Frame& f ) { return !f.isDq; } );
    return code != nullptr && code->isTest;
}

// A command separator or paren at line[col] in a code frame. Returns true when it closed a `$( … )` / `(( … ))` /
// `( … )` frame.
inline bool shellSeparator( char c, std::size_t col, std::uint32_t lineNo, ShellScan& st, FileHarvest& fh, ShellSep sep = ShellSep::List )
{
    ShellScan::Frame& f = st.frames.back();
    if( c == '(' && f.parens > 0 ) { ++f.parens; }
    const bool isCloseParen = c == ')' && f.parens > 0;
    if( isCloseParen )
    {
        --f.parens;
    }
    if( isCloseParen && f.parens == 0 && st.frames.size() > 1 )
    {
        shellEndCommand( st, f, fh, lineNo, col, ShellSep::List );
        if( f.isSubshell )
        {
            shellNarrowEach( fh, f.childWrites, lineNo, col );   // the parent shell never saw these writes …
            st.isLastPipe = f.isLastPipeAtOpen;                  // … nor its shopt (#688 review, CodeRabbit 4614203135)
        }
        st.frames.pop_back();
        return true;
    }
    f.atWordStart = true;
    if( f.isDblTest )
    {
        return false;   // `[[ -n $A && -z $B ]]`: one test
    }
    shellEndCommand( st, f, fh, lineNo, col, sep );
    f.isCmdPos = true;  f.isTest = false;  f.kw = ShellScan::Kw::None;  f.optArg = 0;  f.wrapper = 0;
    return false;
}

// A new line starts a new command unless the last one ended in `\` or a quote is still open (`X='a` + `b'`: one
// word, one command). The command that ended takes effect at this line's start, after any heredoc body it read.
inline void shellLineStart( std::uint32_t lineNo, ShellScan& st, FileHarvest& fh )
{
    ShellScan::Frame& f = st.frames.back();
    const bool isPipeOpen = f.cmd.isPipeTail && !f.cmd.hasWords;   // `a |` + `b`: the pipeline goes on onto this line
    if( !st.isContinued && !f.isDq && !st.isInSingle && !isPipeOpen )
    {
        shellEndCommand( st, f, fh, lineNo, 0, ShellSep::List );
        f.atWordStart = true;
        if( !f.isDblTest )
        {
            f.isCmdPos = true;  f.isTest = false;  f.kw = ShellScan::Kw::None;  f.optArg = 0;  f.wrapper = 0;
        }
    }
    st.isContinued = false;
}

// What the byte at `i` opens in frame `f`: a `$( … )` / `$(( … ))` or a word-start `<( … )` / `>( … )` process
// substitution (Subst: a child shell, whose writes end at its `)`), a command-position `( … )` / `(( … ))` or a
// `for (( … ))` header (Command), the element list of `X=( … )` (List), or nothing.
enum class ShellParen : std::uint8_t { None, Subst, Command, List };

// A `$(` anywhere code runs, or a `<(` / `>(` process substitution at a word's start in plain code: a child shell opens.
inline bool shellIsSubstOpen( const ShellScan::Frame& f, std::string_view line, std::size_t i ) noexcept
{
    if( i + 1 >= line.size() || line[ i + 1 ] != '(' )
    {
        return false;
    }
    if( line[i] == '$' )
    {
        return true;
    }
    const bool isPlainWordStart = f.atWordStart && !f.isDq && !f.isArith && !f.isList && !f.isDblTest && !f.isPattern;
    return ( line[i] == '<' || line[i] == '>' ) && isPlainWordStart;
}

inline ShellParen shellParenAt( const ShellScan::Frame& f, std::string_view line, std::size_t i ) noexcept
{
    if( shellIsSubstOpen( f, line, i ) )
    {
        return ShellParen::Subst;
    }
    if( line[i] != '(' || f.isDq || f.isList || f.isDblTest || f.isPattern )
    {
        return ShellParen::None;
    }
    if( f.atWordStart )
    {
        const bool isForArith = f.kw == ShellScan::Kw::ForName && i + 1 < line.size() && line[ i + 1 ] == '(';   // for (( i = 0; … ))
        return f.isCmdPos || isForArith ? ShellParen::Command : ShellParen::None;
    }
    return i > 0 && line[ i - 1 ] == '=' ? ShellParen::List : ShellParen::None;   // X=( … ), X+=( … )
}

// Whether the `(` at `i` is a pending function head's SPACED SIGNATURE, not a subshell: Bash rejects an empty subshell, so
// `( )` while a head is pending can only be that head's signature — on the head's own line (`function f ( )`) and on a
// CONTINUATION line (`function f \` then `( )`) alike (#1083 review + B02 round, joyful).
inline bool shellIsSignatureParen( const ShellScan& st, ShellParen kind, std::string_view line, std::size_t i ) noexcept
{
    if( kind != ShellParen::Command || !st.isFunctionNext )
    {
        return false;
    }
    const std::size_t close = line.find( ')', i + 1 );
    return close != std::string_view::npos
        && std::all_of( line.begin() + i + 1, line.begin() + close, []( char c ) { return c == ' ' || c == '\t'; } );
}

// Push the frame whatever opens at `i` needs (shellParenAt). Returns the index of its last opening byte, or npos when
// nothing opens here. `((` is arithmetic (`<<` a shift, words assignments); one `(` is a child shell.
inline std::size_t shellOpenFrame( std::string_view line, std::size_t i, std::uint32_t lineNo, ShellScan& st )
{
    ShellScan::Frame& f    = st.frames.back();
    const ShellParen  kind = shellParenAt( f, line, i );
    if( kind == ShellParen::None )
    {
        return std::string_view::npos;
    }
    if( shellIsSignatureParen( st, kind, line, i ) )
    {
        // `function f ( )`: the pending head's SPACED SIGNATURE, not a subshell — skip it as the tight `f()` spelling's
        // in-word `()` is skipped, so the body's opener still takes the marker (#1083 re-review + B02 round, joyful)
        return std::string_view::npos;
    }
    if( kind == ShellParen::Subst && f.atWordStart && !f.isDq && !f.isPattern && !f.isDblTest )
    {
        // A `$( … )` that starts a word in a code frame is that word: a redirection's target, or — at command
        // position — the command NAME (`$(printf printf) X=1` passes X=1 as an argument; X=v before it reached only
        // that command). `X=$( … )` starts its word at X, so it stays an assignment.
        f.cmd.hasWords = true;
        if( !std::exchange( f.cmd.isRedirTarget, false ) && f.isCmdPos && f.kw == ShellScan::Kw::None && f.optArg == 0 )
        {
            f.pending.clear();
            f.isCmdPos = false;
            // The command NAME is computed, so whichever function the substitution prints may run here (#1082). Entry
            // evidence only, and in the new-rule-only channel: a dynamicCalls record would move #1015's certified
            // spans — the hazard that keeps the `source` record beside that channel (#1163 review, finding 2).
            st.callGraph.computedNames.push_back( ShellCallGraph::Call{ line.substr( i, std::min<std::size_t>( 2, line.size() - i ) ), lineNo,
                                                                       std::uint32_t( i ), st.function() } );
        }
    }
    f.atWordStart = false;
    if( kind == ShellParen::List )
    {
        st.frames.push_back( ShellScan::Frame{ .parens = 1, .isList = true } );   // X's command goes on past its `)`
        return i;
    }
    if( kind == ShellParen::Command )
    {
        f.kw = ShellScan::Kw::None;   // a `for (( … ))` header is arithmetic, not a NAME list
        f.cmd.hasWords = true;        // `cmd | ( … )`: the subshell IS the pipeline's command, so a new line ends it
        st.callGraph.hasUntrackedBody = st.callGraph.hasUntrackedBody || st.isFunctionNext;   // `f() ( … )` / `f() (( … ))`: a body the call graph cannot name, so the rule stands down (#1015)
        st.isFunctionNext = false;    // `f() ( … )`: the subshell IS the body, its writes end at its `)`; the head must not leak onto a later group
    }
    const std::size_t paren   = kind == ShellParen::Subst ? i + 1 : i;   // the first `(`
    const bool        isArith = paren + 1 < line.size() && line[ paren + 1 ] == '(';
    st.frames.push_back( ShellScan::Frame{ .parens = isArith ? 2 : 1, .isArith = isArith, .isSubshell = !isArith } );
    return isArith ? paren + 1 : paren;
}

// A `$` expansion at `i` from the scan of a code line; a `${X:=d}` write it records belongs to any enclosing subshell.
inline std::size_t shellCodeExpansion( std::string_view line, std::size_t i, std::uint32_t lineNo, FileHarvest& fh, ShellScan& st, bool isTestCtx )
{
    const std::size_t from      = fh.writes.size();
    const std::size_t fromReads = fh.reads.size();
    const std::size_t last      = shellExpansionAt( line, i, lineNo, fh, isTestCtx, 0, !st.frames.back().isDq );
    const std::uint8_t codeDepth = shellCodeDepth( st, st.frames.size() );
    const std::uint8_t condDepth = shellCondDepth( st, st.frames.size() );   // #1098 review: a `${X:=d}` runs where its command does
    for( std::size_t k = fromReads; k < fh.reads.size(); ++k ) { fh.reads[k].codeDepth = codeDepth; }
    for( std::size_t k = from; k < fh.writes.size(); ++k ) { fh.writes[k].codeDepth = codeDepth;  fh.writes[k].condDepth = condDepth; }
    shellNoteSubshellWrites( st, fh, from );
    for( std::size_t k = from; k < fh.writes.size() && st.function() != ShellScan::kNoFunction; ++k )
    {
        st.functionWrites.push_back( ShellFunctionWrite{ k, st.function(), false } );
    }
    return last;
}

// The last byte of a redirection OPERATOR that starts at `i` in code frame `f` — `>`, `>>`, `>|`, `>&`, `<`, `<&`, `<>`,
// `&>`, `&>>`, `<<<`, with an optional descriptor number in front and `-` after `>&` / `<&` — or npos. Only at a word's
// start (or `&>` anywhere): `a>b` mid-word is one word. Not a heredoc `<<` (its own reader takes it), not `<(` / `>(`
// (process substitution), and nothing inside (( … )), [[ … ]] (where `<` / `>` compare) or a case pattern.
inline std::size_t shellRedirectAt( const ShellScan::Frame& f, std::string_view line, std::size_t i ) noexcept
{
    const bool isAmp = line[i] == '&' && i + 1 < line.size() && line[ i + 1 ] == '>';
    if( f.isArith || f.isList || f.isDblTest || f.isPattern || !( f.atWordStart || isAmp ) )
    {
        return std::string_view::npos;
    }
    std::size_t k = i;
    while( k < line.size() && std::isdigit( (unsigned char)line[k] ) ) { ++k; }
    const auto at = [ & ]( std::size_t j, char c ) { return j < line.size() && line[j] == c; };
    if( at( k, '&' ) && at( k + 1, '>' ) )
    {
        k += at( k + 2, '>' ) ? 3 : 2;   // &> / &>>
        return k - 1;
    }
    if( !at( k, '<' ) && !at( k, '>' ) )
    {
        return std::string_view::npos;
    }
    if( at( k, '<' ) && at( k + 1, '<' ) )
    {
        return at( k + 2, '<' ) ? k + 2 : std::string_view::npos;   // <<< here-string; <<WORD is a heredoc
    }
    const char op = line[k++];
    if( at( k, '(' ) && k == i + 1 )
    {
        return std::string_view::npos;   // <( … ) / >( … )
    }
    const bool isDup = at( k, '&' );
    if( isDup || at( k, '>' ) || ( op == '>' && at( k, '|' ) ) )
    {
        ++k;
    }
    if( isDup && at( k, '-' ) )
    {
        ++k;
    }
    return k - 1;
}

// A blank or a case pattern's own byte (`(`, `)`, `|`) in code frame `f`: true when consumed here.
inline bool shellPatternByte( ShellScan::Frame& f, char c ) noexcept
{
    if( c == ' ' || c == '\t' )
    {
        f.atWordStart = true;
        return true;
    }
    if( !f.isPattern || ( c != '(' && c != ')' && c != '|' ) )
    {
        return false;
    }
    if( c != '|' )   // `arm64|aarch64)`: an alternative's `|` is never a pipe
    {
        f.isPattern = c == '(';   // `(a|b)` / `a|b)`: the pattern's own parens; after `)` its commands follow
        f.isCmdPos  = c == ')';
    }
    f.atWordStart = true;
    return true;
}

// A redirection at `i` (shellRedirectAt), or the `&` / `|` of one inside a word (`cmd>&2`, `cmd>|f`): returns the
// index of its last byte, or npos.
inline std::size_t shellRedirectByte( ShellScan::Frame& f, std::string_view line, std::size_t i ) noexcept
{
    if( const std::size_t opEnd = shellRedirectAt( f, line, i ); opEnd != std::string_view::npos )
    {
        f.cmd.hasWords      = true;
        f.atWordStart       = true;                   // its target — attached (`>f`) or after blanks — is the next word
        f.cmd.isRedirTarget = line[ opEnd ] != '-';   // `>&-` closes a descriptor and names nothing
        return opEnd;
    }
    const bool isInRedirect = ( line[i] == '&' || line[i] == '|' ) && i > 0 && ( line[ i - 1 ] == '>' || line[ i - 1 ] == '<' );
    return isInRedirect ? i : std::string_view::npos;
}

// A command separator at `i` — `;`, `&&`, `||`, `|`, `|&`, `&`, a paren, or a case item's `;;` / `;&` / `;;&` — ends
// the current command (shellSeparator). Returns the index of its last byte, or npos.
inline std::size_t shellSeparatorAt( std::string_view line, std::size_t i, std::uint32_t lineNo, ShellScan& st, FileHarvest& fh )
{
    const char c    = line[i];
    const char next = i + 1 < line.size() ? line[ i + 1 ] : '\0';
    if( c == ';' && st.frames.back().cases > 0 && ( next == ';' || next == '&' ) )
    {
        shellSeparator( c, i, lineNo, st, fh );   // the item ends, the next pattern follows
        st.frames.back().isPattern = true;
        return i + ( next == ';' && i + 2 < line.size() && line[ i + 2 ] == '&' ? 2 : 1 );
    }
    if( kShellCmdSeparators.find( c ) == std::string_view::npos && c != '(' && c != ')' )
    {
        return std::string_view::npos;
    }
    const bool     isLogical = ( c == '|' || c == '&' ) && next == c;   // `||` / `&&`
    const bool     isPipe    = c == '|' && !isLogical;
    const bool     isJob     = c == '&' && !isLogical;
    const ShellSep sep       = isPipe ? ShellSep::Pipe : isJob ? ShellSep::Background : isLogical ? ShellSep::AndOr : ShellSep::List;
    shellSeparator( c, i, lineNo, st, fh, sep );
    return i + ( isLogical || ( isPipe && next == '&' ) ? 1 : 0 );   // `|&` pipes stderr too
}

// A code byte that is not part of a word: a blank, a case-pattern byte, a redirection or a separator. Returns the
// index of the last byte it consumed, or npos for a word byte.
inline std::size_t shellOperatorAt( std::string_view line, std::size_t i, std::uint32_t lineNo, ShellScan& st, FileHarvest& fh )
{
    ShellScan::Frame& f = st.frames.back();
    if( shellPatternByte( f, line[i] ) )
    {
        return i;
    }
    if( const std::size_t end = shellRedirectByte( f, line, i ); end != std::string_view::npos )
    {
        return end;
    }
    return shellSeparatorAt( line, i, lineNo, st, fh );
}

// One CODE line of a shell file (not a heredoc body): every expansion read and every assignment on it.
inline void harvestShellLine( std::string_view line, std::uint32_t lineNo, FileHarvest& fh, ShellScan& st )
{
    shellLineStart( lineNo, st, fh );
    for( std::size_t i = 0; i < line.size(); ++i )
    {
        const char c = line[i];
        if( st.isInSingle )
        {
            if( st.isAnsiC && c == '\\' ) { ++i; continue; }
            if( c == '\'' ) { st.isInSingle = false; }
            continue;
        }
        if( const std::size_t opened = shellOpenFrame( line, i, lineNo, st ); opened != std::string_view::npos )
        {
            ShellScan::Frame& inner = st.frames.back();
            inner.cmd.writesFrom = fh.writes.size();   // the new frame's first command starts here
            inner.cmd.listFrom   = fh.writes.size();   // … and so does its first list
            inner.isLastPipeAtOpen = inner.cmd.isLastPipeAtCmd = inner.cmd.isLastPipeAtList = st.isLastPipe;
            i = opened;
            continue;
        }
        ShellScan::Frame& f = st.frames.back();
        if( f.isDq )
        {
            if( c == '\\' ) { ++i; continue; }
            if( c == '"' ) { st.frames.pop_back(); continue; }
            if( c == '$' ) { i = shellCodeExpansion( line, i, lineNo, fh, st, shellIsTestCtx( st ) ); }
            continue;
        }
        if( const std::size_t op = shellOperatorAt( line, i, lineNo, st, fh ); op != std::string_view::npos )
        {
            i = op;
            continue;
        }
        if( c == '#' && f.atWordStart )
        {
            return;   // a comment: the rest of the line is prose
        }
        if( c == '\\' && i + 1 == line.size() )
        {
            st.isContinued = true;   // `X=$( … ) \` + `&& …`: a continuation, not a word (it must not end X's command)
            continue;
        }
        if( f.atWordStart )
        {
            f.atWordStart = false;
            shellWordAt( line, i, lineNo, st, fh );
        }
        if( c == '\\' )
        {
            ++i;
            continue;
        }
        if( c == '\'' ) { st.isInSingle = true; st.isAnsiC = false; continue; }
        if( c == '"' ) { st.frames.push_back( ShellScan::Frame{ .isDq = true } ); continue; }
        if( c == '$' && i + 1 < line.size() && line[ i + 1 ] == '\'' )
        {
            st.isInSingle = true;  st.isAnsiC = true;  ++i;
            continue;
        }
        if( c == '<' && i + 1 < line.size() && line[ i + 1 ] == '<' && !st.frames.back().isArith )
        {
            std::size_t   end    = i;
            HeredocOpener opener = heredocOpenerAt( line, i, end );
            if( opener.isValid )
            {
                st.heredocs.push_back( std::move( opener ) );   // its body starts on the NEXT line, after any earlier one's
            }
            i = end;
            continue;
        }
        if( c == '$' ) { i = shellCodeExpansion( line, i, lineNo, fh, st, f.isTest ); }
    }
}

// One line of a shell file for the env lane: a heredoc body line (literal text, expanded unless quoted) or code.
inline void harvestShellFileLine( std::string_view line, std::uint32_t lineNo, FileHarvest& fh, ShellScan& st )
{
    if( st.heredocs.empty() )
    {
        harvestShellLine( line, lineNo, fh, st );
        return;
    }
    const HeredocOpener& body = st.heredocs.front();
    std::string_view     text = line;
    while( body.isTabStrip && !text.empty() && text.front() == '\t' )
    {
        text.remove_prefix( 1 );   // <<-: leading tabs only; ` EOF` never closes a heredoc
    }
    if( text == body.word )
    {
        st.heredocs.erase( st.heredocs.begin() );
    }
    else if( !body.isQuoted )
    {
        shellLiteralReads( line, 0, lineNo, fh, 0 );
    }
}

// A write that reads its own name in its own statement (`X="${X:-}"`, `: "${X:=d}"`) passes the caller's value
// through: a read at or after the statement's start (line, stmtCol) and before the write takes effect (effLine, col).
// `reads` is the file's Bash reads sorted by (name, line, col).
inline bool shellWriteReadsItself( const std::vector<const FileHarvest::Read*>& reads, const FileHarvest::Read& w )
{
    const auto it = rw::sortutil::lowerBound( reads.begin(), reads.end(), w, []( const FileHarvest::Read* r, const FileHarvest::Read& x )
    {
        return std::tie( r->name, r->line, r->col ) < std::tie( x.name, x.line, x.stmtCol );
    } );
    return it != reads.end() && ( *it )->name == w.name && std::tie( ( *it )->line, ( *it )->col ) < std::tie( w.effLine, w.col );
}

// The writes that set the script's OWN value, in (name, line, col) order: every write except a pass-through one.
// The Bash reads are indexed once, so this is a sort plus one binary search per write.
inline std::vector<FileHarvest::Read> shellShadowingWrites( const FileHarvest& fh )
{
    std::vector<const FileHarvest::Read*> reads;
    for( const FileHarvest::Read& r : fh.reads )
    {
        if( r.sh.form != ShellForm::None ) { reads.push_back( &r ); }
    }
    std::sort( reads.begin(), reads.end(), []( const FileHarvest::Read* a, const FileHarvest::Read* b )
    {
        return std::tie( a->name, a->line, a->col ) < std::tie( b->name, b->line, b->col );
    } );
    std::vector<FileHarvest::Read> shadowing;
    std::copy_if( fh.writes.begin(), fh.writes.end(), std::back_inserter( shadowing ),
                  [ & ]( const FileHarvest::Read& w ) { return !shellWriteReadsItself( reads, w ); } );
    return shadowing;
}

// #1016: can a pass-through's default word never expand to an empty string? Conservative: true only on a literal byte
// outside a `$` (an escaped `\$` included), a non-empty '…', or a nested `${Y:-w}` / `${Y:=w}` whose own word never is.
// A `$( … )`, a backquote, `$'…'` or `$"…"` ends the scan, so a literal after one is not counted: a false here only
// leaves or_literal= off, while a true tells the reader that a later `${X:?}` cannot fail.
inline bool shellWordNeverEmpty( std::string_view word, std::uint32_t depth = 0 )
{
    if( depth > kMaxShellNesting )
    {
        return false;
    }
    for( std::size_t i = 0; i < word.size(); ++i )
    {
        const char c = word[i];
        if( c == '"' )
        {
            continue;   // a double quote is no byte of the value
        }
        if( c == '\'' )
        {
            const std::size_t close = word.find( '\'', i + 1 );
            if( close == std::string_view::npos )
            {
                return false;
            }
            if( close > i + 1 )
            {
                return true;
            }
            i = close;
            continue;
        }
        if( c == '`' )
        {
            return false;
        }
        if( c != '$' || i + 1 == word.size() )
        {
            return true;   // a literal byte, an escaped one, or a trailing `$`
        }
        const char next = word[ i + 1 ];
        if( next == '{' )
        {
            const std::size_t close = shellBraceClose( word, i + 2 );
            if( close == std::string_view::npos )
            {
                return false;
            }
            std::size_t            at   = i + 2;
            const std::string_view name = takeIdent( word, at );
            const std::string_view rest = word.substr( at, close - at );
            if( !name.empty() && rest.size() >= 2 && rest[0] == ':' && ( rest[1] == '-' || rest[1] == '=' ) && shellWordNeverEmpty( rest.substr( 2 ), depth + 1 ) )
            {
                return true;
            }
            i = close;
            continue;
        }
        if( std::isalnum( (unsigned char)next ) || next == '_' || std::string_view( "@*#?$!-" ).find( next ) != std::string_view::npos )
        {
            std::size_t at = i + 1;
            const auto nextByte = static_cast<unsigned char>( next );   // one cast: --lint folds two on one line into one finding
            if( !std::isdigit( nextByte ) && ( std::isalpha( nextByte ) || next == '_' ) )
            {
                takeIdent( word, at );
            }
            else
            {
                ++at;   // a positional or special parameter, one byte
            }
            i = at - 1;
            continue;   // a variable: may be empty
        }
        return false;   // `$( … )`, `$(( … ))`, `$'…'`, `$"…"`: stop
    }
    return false;
}

// One (function, name) group of shellCloseScopes, in effect order: [from, to) of `inFunction`. A `local` binds the name
// from where it takes effect to where its own shell ends — the function's `}`, or sooner when it ran in a child shell
// inside the function (`( local X )`, `$( local X )`, `local X | cat`), whose end the scan already narrowed it to (#700).
// A later write in effect inside a binding sets the local, so it ends at the function's `}` too; a write past every
// binding, or a `declare -g` (#701), sets the global and keeps the scope it has.
inline void shellNarrowBoundWrites( const std::vector<ShellFunctionWrite>& inFunction, std::size_t from, std::size_t to,
                                    std::pair<std::uint32_t, std::uint32_t> functionEnd, FileHarvest& fh )
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;
    Pos bindEnd{ 0, 0 };   // the furthest end of a local binding met so far (exclusive)
    for( std::size_t k = from; k < to; ++k )
    {
        FileHarvest::Read& w = fh.writes[ inFunction[k].write ];
        if( inFunction[k].isGlobal )
        {
            continue;
        }
        if( inFunction[k].isLocal )
        {
            bindEnd = std::max( bindEnd, std::min( Pos{ w.scopeLine, w.scopeCol }, functionEnd ) );
        }
        if( Pos{ w.effLine, w.col } < bindEnd )
        {
            shellNarrowScope( w, functionEnd.first, functionEnd.second );
        }
    }
}

// Each function-local write stops shadowing at its function's `}` (a function the file never closes runs to the end),
// or sooner when a subshell inside the function already ended it. A LATER write in that function to a name it made
// local (`local X; X=v`, `read X`, `: ${X:=d}`) sets the local too, so it ends there as well; before the `local`, a
// write is still the script's, and so is one after a `local` that ran in a child shell or one made by `declare -g`
// (shellNarrowBoundWrites). The function's writes are grouped by (function, name) in effect order: one sort.
inline void shellCloseScopes( const ShellScan& shell, FileHarvest& fh )
{
    std::vector<ShellFunctionWrite> inFunction = shell.functionWrites;
    std::sort( inFunction.begin(), inFunction.end(), [ & ]( const ShellFunctionWrite& a, const ShellFunctionWrite& b )
    {
        const FileHarvest::Read& x = fh.writes[ a.write ];
        const FileHarvest::Read& y = fh.writes[ b.write ];
        return std::tie( a.function, x.name, x.effLine, x.col, a.write ) < std::tie( b.function, y.name, y.effLine, y.col, b.write );
    } );
    for( std::size_t from = 0; from < inFunction.size(); )
    {
        const std::uint32_t function = inFunction[ from ].function;
        const std::string&  name     = fh.writes[ inFunction[ from ].write ].name;
        std::size_t         to       = from;
        while( to < inFunction.size() && inFunction[ to ].function == function && fh.writes[ inFunction[ to ].write ].name == name )
        {
            ++to;
        }
        shellNarrowBoundWrites( inFunction, from, to, shell.functionEnds[ function ], fh );
        from = to;
    }
    for( const auto& [ writeIndex, function ] : shell.scopedWrites )
    {
        shellNarrowScope( fh.writes[ writeIndex ], shell.functionEnds[ function ].first, shell.functionEnds[ function ].second );
    }
}

// Drop every Bash read a write in `shadowing` covers: the write sets the script's own value before the read, within
// the write's scope, and for the right shape (an element write hides only subscripted reads). A write is in effect
// from (effLine, col) — inclusive: a write that took effect at a line's start covers a `$X` in its first column, and
// no read starts on the separator or `}` a write takes effect at — up to its scope's end, exclusive.
//
// One sweep per name, over its reads in position order and its writes in effect order: a write joins once it is in
// effect, and from then on only the FURTHEST scope end per shape matters, so no write is looked at twice. A per-read
// scan of every earlier write was quadratic: 160,000 `(X=1)` lines, each scope closed at its `)`, then 160,000 reads
// of X took about 56 s (#641 merge review). Now it is two sorts.
inline void shellDropShadowedReads( const std::vector<FileHarvest::Read>& shadowing, FileHarvest& fh )
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;
    std::vector<std::uint32_t> reads;
    for( std::uint32_t k = 0; k < fh.reads.size(); ++k )
    {
        if( fh.reads[k].sh.form != ShellForm::None ) { reads.push_back( k ); }
    }
    std::sort( reads.begin(), reads.end(), [ & ]( std::uint32_t a, std::uint32_t b )
    {
        return std::tie( fh.reads[a].name, fh.reads[a].line, fh.reads[a].col ) < std::tie( fh.reads[b].name, fh.reads[b].line, fh.reads[b].col );
    } );
    std::vector<const FileHarvest::Read*> writes;
    writes.reserve( shadowing.size() );
    for( const FileHarvest::Read& w : shadowing ) { writes.push_back( &w ); }
    std::sort( writes.begin(), writes.end(), []( const FileHarvest::Read* a, const FileHarvest::Read* b )
    {
        return std::tie( a->name, a->effLine, a->col ) < std::tie( b->name, b->effLine, b->col );
    } );
    std::vector<std::uint8_t> isShadowed( fh.reads.size(), 0 );
    std::size_t w = 0;
    for( std::size_t k = 0; k < reads.size(); )
    {
        const std::string& name = fh.reads[ reads[k] ].name;
        while( w < writes.size() && writes[w]->name < name ) { ++w; }
        Pos scalarEnd{ 0, 0 };    // the furthest scope end of a scalar write in effect so far
        Pos elementEnd{ 0, 0 };   // … of an element write (`X[i]=v`)
        for( ; k < reads.size() && fh.reads[ reads[k] ].name == name; ++k )
        {
            const FileHarvest::Read& r  = fh.reads[ reads[k] ];
            const Pos                at{ r.line, r.col };
            for( ; w < writes.size() && writes[w]->name == name && Pos{ writes[w]->effLine, writes[w]->col } <= at; ++w )
            {
                Pos& end = writes[w]->isElement ? elementEnd : scalarEnd;
                end      = std::max( end, Pos{ writes[w]->scopeLine, writes[w]->scopeCol } );
            }
            isShadowed[ reads[k] ] = at < scalarEnd || ( r.isElement && at < elementEnd ) ? 1 : 0;
        }
    }
    std::size_t kept = 0;
    for( std::size_t k = 0; k < fh.reads.size(); ++k )
    {
        if( isShadowed[k] == 0 )
        {
            if( kept != k ) { fh.reads[ kept ] = std::move( fh.reads[k] ); }
            ++kept;
        }
    }
    fh.reads.resize( kept );
}

// For each position (sorted ascending), the innermost function body it sits in (an index into shell.callGraph.defs), or
// kNoFunction. One sweep: bodies open in callGraph.defs order and nest properly, so a stack holds exactly the bodies
// open at the current position.
inline std::vector<std::uint32_t> shellInnermostFunctions( const ShellScan& shell, const std::vector<std::pair<std::uint32_t, std::uint32_t>>& at )
{
    std::vector<std::uint32_t> out( at.size(), ShellScan::kNoFunction );
    std::vector<std::uint32_t> open;
    std::size_t                next = 0;
    const auto closeBefore = [ & ]( std::pair<std::uint32_t, std::uint32_t> pos )
    {
        while( !open.empty() && shell.functionEnds[ open.back() ] < pos ) { open.pop_back(); }
    };
    for( std::size_t k = 0; k < at.size(); ++k )
    {
        for( ; next < shell.callGraph.defs.size() && shell.callGraph.defs[ next ].open <= at[k]; ++next )
        {
            closeBefore( shell.callGraph.defs[ next ].open );
            open.push_back( std::uint32_t( next ) );
        }
        closeBefore( at[k] );
        out[k] = open.empty() ? ShellScan::kNoFunction : open.back();
    }
    return out;
}

// The functions the call-order rule may follow (#1015): defined once, at the top level, with a plain name, and every
// mention of that name in the file is the definition or a call the scan placed at command position. A name in a
// `trap`, a string, an assignment or a heredoc is a way to run the function this rule cannot see, so it keeps the
// function's reads; a full-line `#` comment is not. One token pass over the file, a binary search per word.
inline std::vector<std::uint8_t> shellFollowedFunctions( std::string_view bytes, const ShellScan& shell, const std::vector<std::uint32_t>& byName,
                                                         const std::vector<std::uint32_t>& callCount )
{
    const std::size_t          n = shell.callGraph.defs.size();
    std::vector<std::uint8_t>  isFollowed( n, 0 );
    std::vector<std::uint32_t> mentions( n, 0 );
    const auto nameOf = [ & ]( std::uint32_t f ) { return shell.callGraph.defs[f].name; };
    for( std::size_t k = 0; k < n; )
    {
        std::size_t to = k + 1;
        while( to < n && nameOf( byName[to] ) == nameOf( byName[k] ) ) { ++to; }
        const ShellCallGraph::FunctionDef& d = shell.callGraph.defs[ byName[k] ];
        isFollowed[ byName[k] ] = to == k + 1 && d.isTopLevel && shellIsPlainName( d.name ) ? 1 : 0;
        k = to;
    }
    forEachLine( bytes, [ & ]( std::string_view line, std::uint32_t )
    {
        const std::size_t first = line.find_first_not_of( " \t" );
        if( first != std::string_view::npos && line[first] == '#' )
        {
            return;
        }
        for( std::size_t i = 0; i < line.size(); )
        {
            if( !identByte( static_cast<unsigned char>( line[i] ) ) )
            {
                ++i;
                continue;
            }
            std::size_t j = i;
            while( j < line.size() && identByte( static_cast<unsigned char>( line[j] ) ) ) { ++j; }
            const std::string_view word = line.substr( i, j - i );
            const auto it = rw::sortutil::lowerBound( byName.begin(), byName.end(), word,
                                                      [ & ]( std::uint32_t f, std::string_view w ) { return sortutil::svLess( nameOf( f ), w ); } );
            if( it != byName.end() && nameOf( *it ) == word )
            {
                ++mentions[ *it ];
            }
            i = j;
        }
    } );
    for( std::size_t f = 0; f < n; ++f )
    {
        if( mentions[f] != 1 + callCount[f] )
        {
            isFollowed[f] = 0;
        }
    }
    return isFollowed;
}

// One file's call edges, built once for the two call-aware rules (#1015 and #1082). byName orders the definitions by
// name (the binary-search key); edgeCall[e] is the index of a call in callGraph.calls whose callee is definition f for
// edgeFrom[f] <= e < edgeFrom[f + 1]; isFollowed is shellFollowedFunctions' admission.
struct ShellCallEdges
{
    std::vector<std::uint32_t> byName;
    std::vector<std::uint32_t> edgeFrom;
    std::vector<std::uint32_t> edgeCall;
    std::vector<std::uint32_t> callCount;
    std::vector<std::uint8_t>  isFollowed;
};

inline ShellCallEdges shellCallEdges( std::string_view bytes, const ShellScan& shell )
{
    const std::size_t n = shell.callGraph.defs.size();
    ShellCallEdges    out;
    out.byName.resize( n );
    for( std::uint32_t f = 0; f < n; ++f ) { out.byName[f] = f; }
    std::sort( out.byName.begin(), out.byName.end(), [ & ]( std::uint32_t a, std::uint32_t b )
    {
        const std::strong_ordering c = sortutil::svCompare( shell.callGraph.defs[a].name, shell.callGraph.defs[b].name );
        return c != 0 ? c < 0 : a < b;
    } );
    // Calls grouped by callee (a definition's first index when a name repeats: a repeated name is not followed).
    std::vector<std::pair<std::uint32_t, std::uint32_t>> edges;   // (callee, call index)
    for( std::uint32_t k = 0; k < shell.callGraph.calls.size(); ++k )
    {
        const auto it = rw::sortutil::lowerBound( out.byName.begin(), out.byName.end(), shell.callGraph.calls[k].name, [ & ]( std::uint32_t f, std::string_view w )
        {
            return sortutil::svLess( shell.callGraph.defs[f].name, w );
        } );
        if( it != out.byName.end() && shell.callGraph.defs[ *it ].name == shell.callGraph.calls[k].name )
        {
            edges.emplace_back( *it, k );
        }
    }
    std::sort( edges.begin(), edges.end() );
    out.edgeFrom.assign( n + 1, 0 );
    out.edgeCall.resize( edges.size() );
    out.callCount.assign( n, 0 );
    for( std::size_t e = 0; e < edges.size(); ++e )
    {
        ++out.callCount[ edges[e].first ];
        out.edgeCall[e] = edges[e].second;
    }
    for( std::size_t f = 0; f < n; ++f ) { out.edgeFrom[f + 1] = out.edgeFrom[f] + out.callCount[f]; }
    out.isFollowed = shellFollowedFunctions( bytes, shell, out.byName, out.callCount );
    return out;
}

// Each followed function's call span (#1015): the first and last position it can be called from at the top level —
// its own top-level calls, and the spans of the functions that call it, which must be followed and provable too. A
// function with no call in the file, one called from a function nothing provably calls, and every function on a call
// cycle is not provable (isProvable 0): something outside this file may run it at any time. An explicit stack, so a
// long caller chain costs no recursion depth.
struct ShellCallSpan
{
    std::pair<std::uint32_t, std::uint32_t> first{ UINT32_MAX, UINT32_MAX };
    std::pair<std::uint32_t, std::uint32_t> last{ 0, 0 };
    std::uint8_t                            state = 0;   // 0 unseen, 1 on the stack, 2 provable, 3 not provable
};

inline std::vector<ShellCallSpan> shellCallSpans( const ShellScan& shell, const std::vector<std::uint8_t>& isFollowed,
                                                  const std::vector<std::uint32_t>& edgeFrom, const std::vector<std::uint32_t>& edgeCall )
{
    const std::size_t          n = shell.callGraph.defs.size();
    std::vector<ShellCallSpan> span( n );
    const auto widen = []( ShellCallSpan& s, std::pair<std::uint32_t, std::uint32_t> first, std::pair<std::uint32_t, std::uint32_t> last )
    {
        s.first = std::min( s.first, first );
        s.last  = std::max( s.last, last );
    };
    struct Visit { std::uint32_t function; std::uint32_t edge; };
    std::vector<Visit> stack;
    const auto enter = [ & ]( std::uint32_t f )
    {
        if( isFollowed[f] == 0 || edgeFrom[f] == edgeFrom[f + 1] )
        {
            span[f].state = 3;
            return;
        }
        span[f].state = 1;
        stack.push_back( Visit{ f, edgeFrom[f] } );
    };
    for( std::uint32_t root = 0; root < n; ++root )
    {
        if( span[root].state != 0 )
        {
            continue;
        }
        enter( root );
        while( !stack.empty() )
        {
            const std::uint32_t f = stack.back().function;
            if( span[f].state == 3 || stack.back().edge == edgeFrom[f + 1] )
            {
                if( span[f].state == 1 ) { span[f].state = 2; }
                stack.pop_back();
                if( !stack.empty() )
                {
                    ShellCallSpan& caller = span[ stack.back().function ];
                    if( span[f].state == 3 ) { caller.state = 3; }
                    else                     { widen( caller, span[f].first, span[f].last ); }
                }
                continue;
            }
            const ShellCallGraph::Call& c = shell.callGraph.calls[ edgeCall[ stack.back().edge++ ] ];
            if( c.function == ShellScan::kNoFunction )
            {
                widen( span[f], { c.line, c.col }, { c.line, c.col } );
            }
            else if( span[ c.function ].state == 0 )
            {
                enter( c.function );
                if( span[ c.function ].state == 3 ) { span[f].state = 3; }
            }
            else if( span[ c.function ].state == 2 )
            {
                widen( span[f], span[ c.function ].first, span[ c.function ].last );
            }
            else
            {
                span[f].state = 3;   // a caller on the stack (a cycle), or one already not provable
            }
        }
    }
    return span;
}

// Review of #1026: a command word the scan cannot name (`"$1"`, `$cmd`, `eval …`) may run any function, so each one
// is a call of every followed function. One at the top level widens every span to its position; one inside a function
// body widens every span to that function's span, and when that function is not provable no function is.
inline void shellWidenForDynamicCalls( const ShellScan& shell, std::vector<ShellCallSpan>& span )
{
    if( shell.callGraph.dynamicCalls.empty() )
    {
        return;
    }
    ShellCallSpan reach;
    for( const ShellCallGraph::Call& c : shell.callGraph.dynamicCalls )
    {
        const bool isTopLevel = c.function == ShellScan::kNoFunction;
        if( !isTopLevel && span[ c.function ].state != 2 )
        {
            reach.state = 3;
            break;
        }
        reach.first = std::min( reach.first, isTopLevel ? std::pair{ c.line, c.col } : span[ c.function ].first );
        reach.last  = std::max( reach.last, isTopLevel ? std::pair{ c.line, c.col } : span[ c.function ].last );
    }
    for( ShellCallSpan& s : span )
    {
        s.state = s.state == 2 && reach.state == 3 ? 3 : s.state;
        s.first = std::min( s.first, reach.first );
        s.last  = std::max( s.last, reach.last );
    }
}

// #1082: the earliest position at which each function can run — the reverse direction of shellCallSpans. A followed
// function's entry is the minimum over its call sites: a call at the top level contributes its own position, a call
// inside a followed caller contributes that caller's entry, and a call inside a function the rule does not follow
// makes the callee's entry UNKNOWN ({0,0}, before every read) — the same silence as before #1082, because "not called"
// is not provable there. A function with no call in the file keeps the infinite entry, which is the fix: it never ran,
// so its write cannot shadow a later top-level read. A command the scan cannot name (`eval`, `"$1"`), a `source FILE`,
// or a command-position `$( … )` whose substitution computes the NAME may run any followed function at its own
// position — or at the entry of the followed function it sits in — so it widens every entry to that position, as
// shellWidenForDynamicCalls widens #1015's spans. The last two live in their own vectors (sources, computedNames) and
// never in dynamicCalls, so #1015's certified spans stay where they were. Edges carry no weight, so sources are
// applied in position order and each function settles once; no recursion, no fixpoint loop.
struct ShellEntrySource
{
    std::pair<std::uint32_t, std::uint32_t> at;
    std::uint32_t                           function;
};

inline std::vector<std::pair<std::uint32_t, std::uint32_t>> shellMinEntry( const ShellScan& shell, const ShellCallEdges& edges )
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;
    constexpr Pos     kInfinite{ UINT32_MAX, UINT32_MAX };
    constexpr Pos     kUnknown{ 0, 0 };
    const std::size_t n = shell.callGraph.defs.size();
    std::vector<Pos>  entry( n, kInfinite );
    struct Edge { std::uint32_t caller; std::uint32_t callee; Pos at; };
    std::vector<Edge> calls;   // calls that resolved to a definition
    calls.reserve( shell.callGraph.calls.size() );
    for( const ShellCallGraph::Call& c : shell.callGraph.calls )
    {
        const auto it = rw::sortutil::lowerBound( edges.byName.begin(), edges.byName.end(), c.name, [ & ]( std::uint32_t f, std::string_view w )
        {
            return sortutil::svLess( shell.callGraph.defs[f].name, w );
        } );
        if( it != edges.byName.end() && shell.callGraph.defs[ *it ].name == c.name )
        {
            calls.push_back( Edge{ c.function, *it, { c.line, c.col } } );
        }
    }
    std::sort( calls.begin(), calls.end(), []( const Edge& a, const Edge& b )
    {
        return std::tie( a.caller, a.at, a.callee ) < std::tie( b.caller, b.at, b.callee );
    } );
    // Seeded entries: a top-level call with its position; a call in a function the rule cannot follow as unknown.
    std::vector<ShellEntrySource> sources;
    std::vector<std::uint32_t>    fromCaller( n + 1, 0 );   // per caller: its slice of `calls`
    for( const Edge& e : calls )
    {
        if( e.caller == ShellScan::kNoFunction ) { sources.push_back( ShellEntrySource{ e.at, e.callee } ); }
        else
        {
            if( edges.isFollowed[ e.caller ] == 0 ) { sources.push_back( ShellEntrySource{ kUnknown, e.callee } ); }
            ++fromCaller[ e.caller + 1 ];
        }
    }
    for( std::size_t f = 0; f < n; ++f ) { fromCaller[f + 1] += fromCaller[f]; }
    std::sort( sources.begin(), sources.end(), []( const ShellEntrySource& a, const ShellEntrySource& b )
    {
        return std::tie( a.at, a.function ) < std::tie( b.at, b.function );
    } );
    std::vector<std::uint32_t> stack;
    for( const ShellEntrySource& s : sources )
    {
        if( entry[ s.function ] != kInfinite )
        {
            continue;   // an earlier (smaller) source already settled it
        }
        entry[ s.function ] = s.at;
        stack.push_back( s.function );
        while( !stack.empty() )
        {
            const std::uint32_t f = stack.back();
            stack.pop_back();
            for( std::uint32_t e = fromCaller[f]; e < fromCaller[ f + 1 ]; ++e )
            {
                if( entry[ calls[e].callee ] == kInfinite )
                {
                    entry[ calls[e].callee ] = s.at;
                    stack.push_back( calls[e].callee );
                }
            }
        }
    }
    const auto posOf = [ & ]( const ShellCallGraph::Call& c ) -> Pos
    {
        if( c.function == ShellScan::kNoFunction ) { return { c.line, c.col }; }
        return edges.isFollowed[ c.function ] != 0 ? entry[ c.function ] : kUnknown;
    };
    Pos reach = kInfinite;
    for( const ShellCallGraph::Call& c : shell.callGraph.dynamicCalls )   { reach = std::min( reach, posOf( c ) ); }
    for( const ShellCallGraph::Call& c : shell.callGraph.sources )        { reach = std::min( reach, posOf( c ) ); }
    for( const ShellCallGraph::Call& c : shell.callGraph.computedNames )  { reach = std::min( reach, posOf( c ) ); }
    if( reach != kInfinite )
    {
        for( Pos& p : entry ) { p = std::min( p, reach ); }
    }
    return entry;
}

// The top-level shadowing writes of one file (#1015), by (name, shape, effect). Each carries the furthest scope end of
// its name's writes in effect so far (the one write whose scope reaches furthest is the one that can cover a span) and
// the effect of its group's first write (where a later `unset` starts to matter, ShellClears).
struct ShellCovers
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;
    struct Cover { std::string_view name; bool isElement; Pos effect; Pos end; Pos groupFirst; };

    static bool less( const Cover& a, const Cover& b )
    {
        const std::strong_ordering c = sortutil::svCompare( a.name, b.name );
        return c != 0 ? c < 0 : std::tie( a.isElement, a.effect, a.end ) < std::tie( b.isElement, b.effect, b.end );
    }

    // The last write of (name, shape) that takes effect at or before `at`, or nullptr.
    const Cover* coverOf( std::string_view name, bool isElement, Pos at ) const
    {
        const Cover key{ name, isElement, at, { UINT32_MAX, UINT32_MAX }, {} };
        const auto  it = rw::sortutil::upperBound( covers.begin(), covers.end(), key, less );
        if( it == covers.begin() || std::prev( it )->name != name || std::prev( it )->isElement != isElement )
        {
            return nullptr;
        }
        return &*std::prev( it );
    }

    std::vector<Cover> covers;
};

inline ShellCovers shellTopLevelCovers( const ShellScan& shell, const std::vector<FileHarvest::Read>& shadowing )
{
    std::vector<std::size_t>      writeOrder( shadowing.size() );
    std::vector<ShellCovers::Pos> writeAt( shadowing.size() );
    for( std::size_t k = 0; k < shadowing.size(); ++k ) { writeOrder[k] = k; }
    std::sort( writeOrder.begin(), writeOrder.end(), [ & ]( std::size_t a, std::size_t b )
    {
        return std::tie( shadowing[a].line, shadowing[a].stmtCol, a ) < std::tie( shadowing[b].line, shadowing[b].stmtCol, b );
    } );
    for( std::size_t k = 0; k < writeOrder.size(); ++k ) { writeAt[k] = { shadowing[ writeOrder[k] ].line, shadowing[ writeOrder[k] ].stmtCol }; }
    const std::vector<std::uint32_t> writeIn = shellInnermostFunctions( shell, writeAt );
    ShellCovers out;
    for( std::size_t k = 0; k < writeOrder.size(); ++k )
    {
        const FileHarvest::Read& w = shadowing[ writeOrder[k] ];
        if( writeIn[k] == ShellScan::kNoFunction )
        {
            out.covers.push_back( ShellCovers::Cover{ w.name, w.isElement, { w.effLine, w.col }, { w.scopeLine, w.scopeCol }, { w.effLine, w.col } } );
        }
    }
    std::sort( out.covers.begin(), out.covers.end(), ShellCovers::less );
    for( std::size_t k = 1; k < out.covers.size(); ++k )
    {
        ShellCovers::Cover& c = out.covers[k];
        if( c.name == out.covers[k - 1].name && c.isElement == out.covers[k - 1].isElement )
        {
            c.end        = std::max( c.end, out.covers[k - 1].end );
            c.groupFirst = out.covers[k - 1].groupFirst;
        }
    }
    return out;
}

// Review of #1026 (the `X=1; unset X; f` probe): an `unset X` or an empty `X=` ends the write that set X, so a call
// after it reads an unset (or empty) X. Lexical, like shellFollowedFunctions: the operands of every `unset` word and
// every `NAME=` whose value is empty, outside a full-line comment. A match inside a string only keeps a read. A clear
// inside a function body may run at any call of that function, so it ends every write of its name.
struct ShellClears
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;

    // Does a clear of `name` fall at or after `from` and before `to`, or inside any function body?
    bool endsBefore( std::string_view name, Pos from, Pos to ) const
    {
        if( rw::sortutil::binarySearch( inFunction.begin(), inFunction.end(), name, sortutil::svLess ) )
        {
            return true;
        }
        const auto it = rw::sortutil::lowerBound( topLevel.begin(), topLevel.end(), std::pair{ name, from }, []( const auto& a, const auto& b )
        {
            const std::strong_ordering c = sortutil::svCompare( a.first, b.first );
            return c != 0 ? c < 0 : a.second < b.second;
        } );
        return it != topLevel.end() && it->first == name && it->second < to;
    }

    std::vector<std::pair<std::string_view, Pos>> topLevel;     // sorted by (name, position)
    std::vector<std::string_view>                 inFunction;   // sorted names
};

// The empty-value test of `NAME=` at `eq` (the `=`): nothing, `""` or `''` before the word ends.
inline bool shellIsEmptyValue( std::string_view line, std::size_t eq ) noexcept
{
    std::size_t v = eq + 1;
    if( v + 1 < line.size() && ( line[v] == '"' || line[v] == '\'' ) && line[ v + 1 ] == line[v] )
    {
        v += 2;
    }
    return v >= line.size() || std::isspace( static_cast<unsigned char>( line[v] ) ) || std::string_view( ";&|)" ).find( line[v] ) != std::string_view::npos;
}

// Does a name start at `i`: an identifier's first byte, at the line's start or after a blank, an operator or a quote?
inline bool shellIsNameStart( std::string_view line, std::size_t i ) noexcept
{
    const bool isWordStart = i == 0 || std::isspace( static_cast<unsigned char>( line[ i - 1 ] ) ) || std::string_view( ";&|(\"'" ).find( line[ i - 1 ] ) != std::string_view::npos;
    return isWordStart && ( std::isalpha( static_cast<unsigned char>( line[i] ) ) || line[i] == '_' );
}

// The clears on one line, in order: each `unset` operand (options skipped, quotes and a `[i]` subscript stripped to the
// name) and each word-start `NAME=` with an empty value.
inline void shellLineClears( std::string_view line, std::uint32_t lineNo, std::vector<std::pair<std::string_view, ShellClears::Pos>>& out )
{
    bool isUnsetArgs = false;
    for( std::size_t i = 0; i < line.size(); )
    {
        isUnsetArgs = isUnsetArgs && std::string_view( ";&|#" ).find( line[i] ) == std::string_view::npos;
        if( !shellIsNameStart( line, i ) )
        {
            ++i;
            continue;
        }
        std::size_t j = i;
        while( j < line.size() && identByte( static_cast<unsigned char>( line[j] ) ) ) { ++j; }
        const std::string_view word = line.substr( i, j - i );
        if( isUnsetArgs || ( j < line.size() && line[j] == '=' && shellIsEmptyValue( line, j ) ) )
        {
            out.emplace_back( word, ShellClears::Pos{ lineNo, std::uint32_t( i ) } );
        }
        isUnsetArgs = isUnsetArgs || word == "unset";
        i = j;
    }
}

inline ShellClears shellClearsOf( std::string_view bytes, const ShellScan& shell )
{
    std::vector<std::pair<std::string_view, ShellClears::Pos>> all;
    forEachLine( bytes, [ & ]( std::string_view line, std::uint32_t lineNo )
    {
        const std::size_t first = line.find_first_not_of( " \t" );
        if( first == std::string_view::npos || line[first] != '#' )
        {
            shellLineClears( line, lineNo, all );
        }
    } );
    std::vector<ShellClears::Pos> at( all.size() );
    for( std::size_t k = 0; k < all.size(); ++k ) { at[k] = all[k].second; }
    const std::vector<std::uint32_t> in = shellInnermostFunctions( shell, at );
    ShellClears out;
    for( std::size_t k = 0; k < all.size(); ++k )
    {
        if( in[k] == ShellScan::kNoFunction ) { out.topLevel.push_back( all[k] ); }
        else                                  { out.inFunction.push_back( all[k].first ); }
    }
    std::sort( out.topLevel.begin(), out.topLevel.end(), []( const auto& a, const auto& b )
    {
        const std::strong_ordering c = sortutil::svCompare( a.first, b.first );
        return c != 0 ? c < 0 : a.second < b.second;
    } );
    std::sort( out.inFunction.begin(), out.inFunction.end(), sortutil::svLess );
    return out;
}

// #1015 (reported by jflowers): a read inside a function body is shadowed when every way the file runs that function
// comes after a top-level write still in effect there. The rule stays lexical and file local: it follows only
// functions shellFollowedFunctions admits, takes each one's call span from shellCallSpans, and drops a read when ONE
// top-level shadowing write is in effect from before the span's first call to past its last (a write's scope can end
// early, at a subshell's `)`, so one write must cover the whole span). Writes inside any function do not count: the
// rule does not follow when a function runs, only when it is called. Pass-through writes shadow nothing, as before.
inline void shellDropCalledAfterReads( std::string_view bytes, const ShellScan& shell, const ShellCallEdges& edges, const std::vector<FileHarvest::Read>& shadowing, FileHarvest& fh )
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;
    if( shell.callGraph.defs.empty() || shell.callGraph.hasUntrackedBody )
    {
        return;   // no function, or one whose body the scanner cannot bound: every read stays, as before #1015
    }
    std::vector<ShellCallSpan> span = shellCallSpans( shell, edges.isFollowed, edges.edgeFrom, edges.edgeCall );
    shellWidenForDynamicCalls( shell, span );
    const ShellCovers covers = shellTopLevelCovers( shell, shadowing );
    const ShellClears clears = shellClearsOf( bytes, shell );
    const auto isCovered = [ & ]( std::string_view name, bool isElement, const ShellCallSpan& s )
    {
        const ShellCovers::Cover* c = covers.coverOf( name, isElement, s.first );
        return c != nullptr && s.last < c->end && !clears.endsBefore( name, c->groupFirst, s.last );
    };

    std::vector<std::size_t> reads;
    for( std::size_t k = 0; k < fh.reads.size(); ++k )
    {
        if( fh.reads[k].sh.form != ShellForm::None ) { reads.push_back( k ); }
    }
    std::sort( reads.begin(), reads.end(), [ & ]( std::size_t a, std::size_t b )
    {
        return std::tie( fh.reads[a].line, fh.reads[a].col, a ) < std::tie( fh.reads[b].line, fh.reads[b].col, b );
    } );
    std::vector<Pos> readAt( reads.size() );
    for( std::size_t k = 0; k < reads.size(); ++k ) { readAt[k] = { fh.reads[ reads[k] ].line, fh.reads[ reads[k] ].col }; }
    const std::vector<std::uint32_t> readIn = shellInnermostFunctions( shell, readAt );
    std::vector<std::uint8_t> isDropped( fh.reads.size(), 0 );
    for( std::size_t k = 0; k < reads.size(); ++k )
    {
        const std::uint32_t f = readIn[k];
        if( f == ShellScan::kNoFunction || span[f].state != 2 )
        {
            continue;
        }
        const FileHarvest::Read& r = fh.reads[ reads[k] ];
        isDropped[ reads[k] ] = isCovered( r.name, false, span[f] ) || ( r.isElement && isCovered( r.name, true, span[f] ) ) ? 1 : 0;
    }
    std::size_t kept = 0;
    for( std::size_t k = 0; k < fh.reads.size(); ++k )
    {
        if( isDropped[k] == 0 )
        {
            if( kept != k ) { fh.reads[ kept ] = std::move( fh.reads[k] ); }
            ++kept;
        }
    }
    fh.reads.resize( kept );
}

// #1082 (reported by jflowers): a top-level read the lexical pass dropped with a write made inside a function body
// stays dropped only when that write can have run before the read. A write in a followed function starts to count at
// max(its effect, the function's earliest entry) — shellMinEntry — so a function never called, called only after the
// read, or reachable only through an uncalled caller stops hiding the read. A write in a function the rule does not
// follow (a redefinition, a name the scan cannot call plainly, a nested definition) keeps today's silence: "not
// called" is not provable there, so only an admitted function's entry may move a write's start. Reads inside a function
// body are left to #1015, which drops on its own evidence; this pass only restores top-level reads, so the two rules
// never compete. `before` is the read list as the lexical pass saw it; `shadowing` carries shellCloseScopes' narrowed
// scopes. The sweep is shellDropShadowedReads' own (the furthest end of any write in effect), over the same reads.
inline void shellRestoreCallAwareTopReads( const ShellScan& shell, const ShellCallEdges& edges, const std::vector<FileHarvest::Read>& shadowing,
                                           const std::vector<FileHarvest::Read>& before, FileHarvest& fh )
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;
    if( shell.callGraph.defs.empty() || shadowing.empty() || before.empty() )
    {
        return;
    }
    struct Write { std::uint32_t index; Pos start; Pos end; bool isElement; };
    // Innermost function per write, from a POSITION-sorted view: shellInnermostFunctions needs ascending positions.
    std::vector<std::size_t> byPos( shadowing.size() );
    for( std::size_t k = 0; k < shadowing.size(); ++k ) { byPos[k] = k; }
    std::sort( byPos.begin(), byPos.end(), [ & ]( std::size_t a, std::size_t b )
    {
        return std::tie( shadowing[a].line, shadowing[a].stmtCol, a ) < std::tie( shadowing[b].line, shadowing[b].stmtCol, b );
    } );
    std::vector<Pos> writeAt( shadowing.size() );
    for( std::size_t k = 0; k < shadowing.size(); ++k ) { writeAt[k] = { shadowing[ byPos[k] ].line, shadowing[ byPos[k] ].stmtCol }; }
    const std::vector<std::uint32_t> writeInSorted = shellInnermostFunctions( shell, writeAt );
    std::vector<std::uint32_t>       writeIn( shadowing.size(), ShellScan::kNoFunction );
    for( std::size_t k = 0; k < shadowing.size(); ++k ) { writeIn[ byPos[k] ] = writeInSorted[k]; }
    std::vector<Pos>                 entry;
    std::vector<Write>               writes;
    writes.reserve( shadowing.size() );
    bool                             hasFunctionWrite = false;
    for( std::size_t k = 0; k < shadowing.size(); ++k )
    {
        const FileHarvest::Read& w     = shadowing[k];
        Pos                      start{ w.effLine, w.col };
        if( writeIn[k] != ShellScan::kNoFunction )
        {
            hasFunctionWrite = true;
            if( edges.isFollowed[ writeIn[k] ] != 0 )
            {
                if( entry.empty() ) { entry = shellMinEntry( shell, edges ); }
                start = std::max( start, entry[ writeIn[k] ] );
            }
        }
        writes.push_back( Write{ std::uint32_t( k ), start, { w.scopeLine, w.scopeCol }, w.isElement } );
    }
    if( !hasFunctionWrite )
    {
        return;   // every write is the file's own: the function-aware sweep cannot differ
    }
    std::sort( writes.begin(), writes.end(), [ & ]( const Write& a, const Write& b )
    {
        const std::strong_ordering c = sortutil::svCompare( shadowing[ a.index ].name, shadowing[ b.index ].name );
        return c != 0 ? c < 0 : std::tie( a.start, a.end, a.index ) < std::tie( b.start, b.end, b.index );
    } );
    // The read's innermost function, from a POSITION-sorted view (shellInnermostFunctions needs ascending positions),
    // then the sweep's own name-ordered view: reads of one name must be contiguous for the write cursor below.
    std::vector<std::size_t> byPosReads;
    for( std::size_t k = 0; k < before.size(); ++k )
    {
        if( before[k].sh.form != ShellForm::None ) { byPosReads.push_back( k ); }
    }
    std::sort( byPosReads.begin(), byPosReads.end(), [ & ]( std::size_t a, std::size_t b )
    {
        return std::tie( before[a].line, before[a].col, a ) < std::tie( before[b].line, before[b].col, b );
    } );
    std::vector<Pos> readAt( byPosReads.size() );
    for( std::size_t k = 0; k < byPosReads.size(); ++k ) { readAt[k] = { before[ byPosReads[k] ].line, before[ byPosReads[k] ].col }; }
    const std::vector<std::uint32_t> readInSorted = shellInnermostFunctions( shell, readAt );
    std::vector<std::uint8_t>        isTopRead( before.size(), 0 );
    for( std::size_t k = 0; k < byPosReads.size(); ++k ) { isTopRead[ byPosReads[k] ] = readInSorted[k] == ShellScan::kNoFunction ? 1 : 0; }
    std::vector<std::size_t> reads = std::move( byPosReads );
    std::sort( reads.begin(), reads.end(), [ & ]( std::size_t a, std::size_t b )
    {
        const std::strong_ordering c = sortutil::svCompare( before[a].name, before[b].name );
        return c != 0 ? c < 0 : std::tie( before[a].line, before[a].col, a ) < std::tie( before[b].line, before[b].col, b );
    } );
    std::vector<std::uint8_t> restore( before.size(), 0 );
    std::size_t               w = 0;
    for( std::size_t k = 0; k < reads.size(); )
    {
        const std::string& name = before[ reads[k] ].name;
        while( w < writes.size() && sortutil::svLess( shadowing[ writes[w].index ].name, name ) ) { ++w; }
        Pos scalarEnd{ 0, 0 };    // the furthest scope end of a scalar write in effect so far
        Pos elementEnd{ 0, 0 };   // … of an element write
        for( ; k < reads.size() && before[ reads[k] ].name == name; ++k )
        {
            const FileHarvest::Read& r  = before[ reads[k] ];
            const Pos                at{ r.line, r.col };
            while( w < writes.size() && shadowing[ writes[w].index ].name == name && writes[w].start <= at )
            {
                Pos& end = writes[w].isElement ? elementEnd : scalarEnd;
                end      = std::max( end, writes[w].end );
                ++w;
            }
            if( isTopRead[ reads[k] ] != 0 && at >= scalarEnd && !( r.isElement && at < elementEnd ) )
            {
                restore[ reads[k] ] = 1;
            }
        }
    }
    // Merge back: the kept reads are a subsequence of `before` in the same (scan) order; a read this sweep keeps at a
    // position the lexical pass dropped is re-inserted. The defensive tail append means a mismatch loses nothing.
    const auto sameRead = []( const FileHarvest::Read& a, const FileHarvest::Read& b )
    {
        return a.line == b.line && a.col == b.col && a.stmtCol == b.stmtCol && a.sh.form == b.sh.form && a.name == b.name;
    };
    std::vector<FileHarvest::Read> out;
    out.reserve( fh.reads.size() + restore.size() / 8 + 1 );
    std::size_t kept = 0;
    for( std::size_t k = 0; k < before.size(); ++k )
    {
        if( kept < fh.reads.size() && sameRead( fh.reads[ kept ], before[k] ) )
        {
            out.push_back( std::move( fh.reads[ kept ] ) );
            ++kept;
        }
        else if( restore[k] != 0 )
        {
            out.push_back( before[k] );
        }
    }
    for( ; kept < fh.reads.size(); ++kept ) { out.push_back( std::move( fh.reads[ kept ] ) ); }
    fh.reads = std::move( out );
}

// #1016: the reads one pass-through write's own statement holds, and what they say about the value it writes. A write is a
// PASS-THROUGH when that statement reads its own name (`X="${X:-${Y:-}}"`, `: "${X:=d}"`, `X="$PWD/$X"`): the value is
// then the caller's X or what the statement made of it. orNames: the other names its defaults read. orLiteral: a default
// that SUPPLIES the value can never be empty (#1098 review), so a later `${X:?}` cannot fail. That holds only for a
// colon-spelled `:-` / `:=` read whole on its line (its `}` there: wordEnd), at no brace depth (an inner `${X:-d}` under
// `${X:+…}` never supplies it) and in the write's own shell (a default inside `$( … )` feeds a command, whose output
// is the value). Each test only ever drops the guarantee: a false leaves or_literal= off, a true is a promise.
struct ShellPassThrough
{
    std::uint32_t                                   write = 0;
    bool                                            isPassThrough = false;
    bool                                            orLiteral = false;
    std::shared_ptr<const std::vector<std::string>> orNames;
};
struct ShellPassReads
{
    std::vector<std::uint32_t> byName;   // every Bash read, by (name, line, col)
    std::vector<std::uint32_t> byPos;    // the same, by (line, col)
};
inline bool shellDefaultSupplies( const FileHarvest::Read& self, const FileHarvest::Read& w )
{
    return self.sh.isColon && ( self.sh.form == ShellForm::Default || self.sh.form == ShellForm::Assign ) && self.wordEnd > 0
        && self.braceDepth == 0 && self.codeDepth == w.codeDepth && w.condDepth == 0 && shellWordNeverEmpty( self.sh.def );
}
inline ShellPassThrough shellClassifyPassThrough( const FileHarvest& fh, const ShellPassReads& by, std::uint32_t writeIndex )
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;
    const FileHarvest::Read& w = fh.writes[ writeIndex ];
    ShellPassThrough         out{ writeIndex };
    std::vector<std::string> orNames;
    auto self = rw::sortutil::lowerBound( by.byName.begin(), by.byName.end(), w, [ & ]( std::uint32_t r, const FileHarvest::Read& x )
    {
        return std::tie( fh.reads[r].name, fh.reads[r].line, fh.reads[r].col ) < std::tie( x.name, x.line, x.stmtCol );
    } );
    for( ; self != by.byName.end() && fh.reads[ *self ].name == w.name && Pos{ fh.reads[ *self ].line, fh.reads[ *self ].col } < Pos{ w.effLine, w.col }; ++self )
    {
        out.isPassThrough = true;
        const FileHarvest::Read& s = fh.reads[ *self ];
        if( !s.sh.hasDefault || s.wordEnd == 0 || s.wordEnd < s.sh.def.size() )
        {
            continue;   // no default word, or one not read whole: no names, no guarantee
        }
        out.orLiteral = out.orLiteral || shellDefaultSupplies( s, w );
        const Pos wordFrom{ s.line, s.wordEnd - std::uint32_t( s.sh.def.size() ) };
        auto      inWord = rw::sortutil::lowerBound( by.byPos.begin(), by.byPos.end(), wordFrom, [ & ]( std::uint32_t r, const Pos& at )
        {
            return Pos{ fh.reads[r].line, fh.reads[r].col } < at;
        } );
        for( ; inWord != by.byPos.end() && Pos{ fh.reads[ *inWord ].line, fh.reads[ *inWord ].col } < Pos{ s.line, s.wordEnd }; ++inWord )
        {
            if( fh.reads[ *inWord ].name != w.name ) { orNames.push_back( fh.reads[ *inWord ].name ); }
        }
    }
    std::sort( orNames.begin(), orNames.end() );
    orNames.erase( std::unique( orNames.begin(), orNames.end() ), orNames.end() );
    out.orNames = orNames.empty() ? nullptr : std::make_shared<const std::vector<std::string>>( std::move( orNames ) );
    return out;
}
// Every scalar pass-through write, in (name, effect) order. Writes of one name in one statement share its range
// (`X=$X X=$X`): the previous one's answer is the next one's. An element write `X[i]=` sets one element, not the scalar.
inline std::vector<ShellPassThrough> shellPassThroughWrites( const FileHarvest& fh, const ShellPassReads& by )
{
    std::vector<std::uint32_t> writes;
    for( std::uint32_t writeIndex = 0; writeIndex < fh.writes.size(); ++writeIndex )
    {
        if( !fh.writes[ writeIndex ].isElement ) { writes.push_back( writeIndex ); }
    }
    std::sort( writes.begin(), writes.end(), [ & ]( std::uint32_t a, std::uint32_t b )
    {
        const FileHarvest::Read& x = fh.writes[a];
        const FileHarvest::Read& y = fh.writes[b];
        return std::tie( x.name, x.effLine, x.col, x.line, x.stmtCol, a ) < std::tie( y.name, y.effLine, y.col, y.line, y.stmtCol, b );
    } );
    std::vector<ShellPassThrough> passes;
    for( const std::uint32_t writeIndex : writes )
    {
        const FileHarvest::Read& w = fh.writes[ writeIndex ];
        if( !passes.empty() )
        {
            const FileHarvest::Read& last = fh.writes[ passes.back().write ];
            if( std::tie( last.name, last.line, last.stmtCol, last.effLine, last.col ) == std::tie( w.name, w.line, w.stmtCol, w.effLine, w.col ) )
            {
                passes.push_back( ShellPassThrough{ writeIndex, true, passes.back().orLiteral, passes.back().orNames } );
                continue;
            }
        }
        ShellPassThrough p = shellClassifyPassThrough( fh, by, writeIndex );
        if( p.isPassThrough )
        {
            passes.push_back( std::move( p ) );
        }
    }
    return passes;
}
// The innermost function body each position sits in, for positions in any order (shellInnermostFunctions wants them
// sorted); all kNoFunction in a file that defines none.
inline std::vector<std::uint32_t> shellFunctionsAt( const ShellScan& shell, const std::vector<std::pair<std::uint32_t, std::uint32_t>>& at )
{
    if( shell.callGraph.defs.empty() )
    {
        return std::vector<std::uint32_t>( at.size(), ShellScan::kNoFunction );
    }
    std::vector<std::uint32_t> order( at.size() );
    std::iota( order.begin(), order.end(), 0u );
    std::sort( order.begin(), order.end(), [ & ]( std::uint32_t a, std::uint32_t b ) { return std::tie( at[a], a ) < std::tie( at[b], b ); } );
    std::vector<std::pair<std::uint32_t, std::uint32_t>> sorted( at.size() );
    for( std::size_t k = 0; k < order.size(); ++k ) { sorted[k] = at[ order[k] ]; }
    const std::vector<std::uint32_t> in = shellInnermostFunctions( shell, sorted );
    std::vector<std::uint32_t>       out( at.size() );
    for( std::size_t k = 0; k < order.size(); ++k ) { out[ order[k] ] = in[k]; }
    return out;
}

// #1098 review (pt-act): function f surely ran, all of it, before the top-level position `at`: a top-level definition made by a
// statement that always runs, the only one of its name; a sure call to it after that definition and before `at`; and no
// `return` or `exit` in its own body that could stop it before a write. The caller checks the write is unconditional in it.
inline bool shellFunctionSurelyRan( const ShellScan& shell, std::uint32_t f, std::pair<std::uint32_t, std::uint32_t> at )
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;
    const ShellCallGraph& cg = shell.callGraph;
    if( f >= cg.defs.size() || !cg.defs[f].isTopLevel || !cg.defs[f].isSure )
    {
        return false;
    }
    const auto sameName = [ & ]( const ShellCallGraph::FunctionDef& d ) { return d.name == cg.defs[f].name; };
    if( std::count_if( cg.defs.begin(), cg.defs.end(), sameName ) != 1 )
    {
        return false;
    }
    bool isCalled = false;
    for( const ShellCallGraph::Call& c : cg.calls )
    {
        if( c.function == f && ( c.name == "return" || c.name == "exit" ) )
        {
            return false;
        }
        const Pos callAt{ c.line, c.col };
        isCalled = isCalled || ( c.isSure && c.function == ShellScan::kNoFunction && c.name == cg.defs[f].name && cg.defs[f].open < callAt && callAt < at );
    }
    return isCalled;
}

// #1016: mark each Bash read that a pass-through write reaches with the NEAREST such write in effect there: its line,
// the names its defaults read, and whether one that supplies the value can never be empty. The value read is then the
// caller's X or what that write made of it, not the caller's X alone. Earlier pass-throughs are not folded in: the
// nearest one's own read carries the mark of the one before it, so a reader can follow the chain.
//
// Runs before the drops, while every read is in place; a read a drop removes takes its marks with it. One sweep per
// name: that name's pass-throughs in effect order on a stack, an ended one (a function's `}`, a subshell's `)`) popped
// when it is on top, so the top is always the latest one joined and still in effect. #1098 review: a clear of the name
// between that write and the read (`unset X`, `X=`, or one inside any function body: ShellClears) reaches no further,
// and a write inside a function body reaches only reads in that same body (`f() { X="${X:-d}"; }; : "${X:?}"`: f has
// not run). A subscripted read is left out.
inline void shellMarkPassThroughReads( std::string_view bytes, const ShellScan& shell, FileHarvest& fh )
{
    using Pos = std::pair<std::uint32_t, std::uint32_t>;
    ShellPassReads by;
    for( std::uint32_t readIndex = 0; readIndex < fh.reads.size(); ++readIndex )
    {
        if( fh.reads[ readIndex ].sh.form != ShellForm::None ) { by.byName.push_back( readIndex ); }
    }
    by.byPos = by.byName;
    std::sort( by.byName.begin(), by.byName.end(), [ & ]( std::uint32_t a, std::uint32_t b )
    {
        return std::tie( fh.reads[a].name, fh.reads[a].line, fh.reads[a].col, a ) < std::tie( fh.reads[b].name, fh.reads[b].line, fh.reads[b].col, b );
    } );
    std::sort( by.byPos.begin(), by.byPos.end(), [ & ]( std::uint32_t a, std::uint32_t b )
    {
        return std::tie( fh.reads[a].line, fh.reads[a].col, a ) < std::tie( fh.reads[b].line, fh.reads[b].col, b );
    } );
    const std::vector<ShellPassThrough> passes = shellPassThroughWrites( fh, by );
    if( passes.empty() )
    {
        return;
    }
    const ShellClears clears = shellClearsOf( bytes, shell );
    std::vector<Pos>  passAt( passes.size() ), readAt( by.byName.size() );
    for( std::size_t k = 0; k < passes.size(); ++k ) { passAt[k] = Pos{ fh.writes[ passes[k].write ].line, fh.writes[ passes[k].write ].stmtCol }; }
    for( std::size_t k = 0; k < by.byName.size(); ++k ) { readAt[k] = Pos{ fh.reads[ by.byName[k] ].line, fh.reads[ by.byName[k] ].col }; }
    const std::vector<std::uint32_t> passIn = shellFunctionsAt( shell, passAt );
    const std::vector<std::uint32_t> readIn = shellFunctionsAt( shell, readAt );

    std::vector<std::size_t> live;   // indices into passes: the stack of one name's sweep
    std::size_t              next = 0;
    for( std::size_t k = 0; k < by.byName.size(); )
    {
        const std::string& name = fh.reads[ by.byName[k] ].name;
        while( next < passes.size() && fh.writes[ passes[ next ].write ].name < name ) { ++next; }
        live.clear();
        for( ; k < by.byName.size() && fh.reads[ by.byName[k] ].name == name; ++k )
        {
            FileHarvest::Read& r = fh.reads[ by.byName[k] ];
            const Pos          at{ r.line, r.col };
            for( ; next < passes.size() && fh.writes[ passes[ next ].write ].name == name && Pos{ fh.writes[ passes[ next ].write ].effLine, fh.writes[ passes[ next ].write ].col } <= at; ++next )
            {
                live.push_back( next );
            }
            while( !live.empty() && Pos{ fh.writes[ passes[ live.back() ].write ].scopeLine, fh.writes[ passes[ live.back() ].write ].scopeCol } <= at )
            {
                live.pop_back();
            }
            if( live.empty() || r.isElement )
            {
                continue;
            }
            const std::size_t        top = live.back();
            const FileHarvest::Read& w   = fh.writes[ passes[ top ].write ];
            const bool isOtherBody = passIn[ top ] != ShellScan::kNoFunction && passIn[ top ] != readIn[k];
            if( ( isOtherBody && !( readIn[k] == ShellScan::kNoFunction && w.condDepth == 0 && shellFunctionSurelyRan( shell, passIn[ top ], at ) ) )
                || clears.endsBefore( name, Pos{ w.effLine, w.col }, at ) )
            {
                continue;   // that write never ran before this read, or a clear since undid it
            }
            r.sh.after     = w.line;
            r.sh.orLiteral = passes[ top ].orLiteral;
            r.sh.orNames   = passes[ top ].orNames;
        }
    }
}

// The Bash env lane over one shell file, as its own pass: its quote, command and heredoc state is its own (a `<<` it
// meets in CODE, never one inside a string), so the lanes harvestFile runs line by line keep exactly the
// whole-line heredoc rule they always had.
//
// Then: drop each read a write EARLIER in the same file shadows (the script set it before reading it), and sort the
// writes into the (name, line, col) order the resolver expects. "Earlier" is the position where the write takes
// effect — the end of its command (effLine, col), which a quoted or `$( … )` right-hand side may carry lines on — so `X="${X:-d}"` — which reads X before it assigns it — keeps its read: that read IS a
// requirement-or-default on the caller. That same write is also PASS-THROUGH: its value is the caller's X (or a
// default standing in for it), so it shadows nothing. `X="${X:-}"` (the set -u normaliser) followed, a hundred lines
// on, by `${X:-post-script-error}` still has a caller-facing default there. Measured on fullsend-ai agents: without
// this, every `${POST_FAILURE_CATEGORY:-…}` after the library's normaliser vanished. A pass-through write is still
// listed as a write. A write also stops shadowing at its scope's end: a function's `local` (and every later write of
// that name in the function) at that function's `}`, anything set inside `$( … )` or `( … )` at that subshell's `)`,
// and anything a pipeline component or a background job set — a child shell too — at the end of its command.
// Last, the two call rules: #1015 (shellDropCalledAfterReads) drops a read inside a function whose every call follows a
// top-level write still in effect, and #1082 (shellRestoreCallAwareTopReads) restores a top-level read a function-body
// write hid when that function cannot have run before the read. Both follow calls, never control flow; #1082 follows
// `source` as an unknown call, #1015 does not.
inline void harvestShellEnv( std::string_view bytes, FileHarvest& fh )
{
    ShellScan shell;
    forEachLine( bytes, [ & ]( std::string_view line, std::uint32_t lineIndex ) { harvestShellFileLine( line, lineIndex, fh, shell ); } );
    for( ShellScan::Frame& f : shell.frames )
    {
        shellCommitPending( shell, f, fh, UINT32_MAX, 0 );   // a file that ends mid-command: its writes take effect past every read
    }
    shellCloseScopes( shell, fh );
    const auto byPosition = []( const FileHarvest::Read& a, const FileHarvest::Read& b )
    {
        return std::tie( a.name, a.line, a.col ) < std::tie( b.name, b.line, b.col );
    };
    std::sort( fh.writes.begin(), fh.writes.end(), byPosition );
    const std::vector<FileHarvest::Read> shadowing = shellShadowingWrites( fh );
    shellMarkPassThroughReads( bytes, shell, fh );
    std::vector<FileHarvest::Read>       beforeReads;   // #1082 restores a top-level read the lexical pass dropped
    if( !shell.callGraph.defs.empty() ) { beforeReads = fh.reads; }
    shellDropShadowedReads( shadowing, fh );
    if( !shell.callGraph.defs.empty() )
    {
        const ShellCallEdges edges = shellCallEdges( bytes, shell );
        shellDropCalledAfterReads( bytes, shell, edges, shadowing, fh );
        shellRestoreCallAwareTopReads( shell, edges, shadowing, beforeReads, fh );
    }
    // Every surviving read declares an env gate, exactly as a getenv("X") does: default unset.
    for( const FileHarvest::Read& r : fh.reads )
    {
        if( r.sh.form != ShellForm::None )
        {
            fh.defs.push_back( FileHarvest::Def{ r.name, "unset", r.line, GateKind::Env, /*isShell=*/true } );
        }
    }
}

// Scan one file's bytes into a FileHarvest. `isCMake` selects the CMake lane; everything else runs the
// preprocessor + getenv lanes (a getenv read is just as real in Python or shell as in C++), with `path`
// choosing the comment syntax those lanes must respect.
//
// A PROSE file returns empty. A design doc writing `getenv("CANYON_*")` or `#ifndef F / #define F 0` in a
// fenced example is DOCUMENTING a gate — often someone else's — and admitting it declares switches this repo
// does not have. Markdown is also where `--flags`' own help text lives, so the verb was reading itself.
inline FileHarvest harvestFile( std::string_view bytes, std::string_view path, bool isCMake )
{
    FileHarvest           fh;
    const LineSyntax      syn = isCMake ? LineSyntax{ /*slash=*/false, /*hash=*/true, /*heredoc=*/false, /*prose=*/false }
                                      : lineSyntaxFor( path );
    if( syn.isProse )
    {
        return fh;
    }

    std::vector<OpenCond> stack;
    std::string           pendingIfndef;
    std::string           heredocDelimiter;              // non-empty ⇒ this line is heredoc BODY, i.e. data
    bool                  isInBlockComment = false;
    TemplateStack         templates;                     // 0.6.6 D5: open JS/TS template literals across lines

    forEachLine( bytes, [ & ]( std::string_view line, std::uint32_t lineIndex )
    {
        if( isCMake )
        {
            harvestCMakeOption( line, lineIndex, fh );
            // A CMake mention of an already-declared option (`${NAME}`, a generator expression, a
            // target_compile_definitions row) is a READ site — it is where the switch reaches the build.
            for( std::string_view id : identsIn( line ) )
            {
                if( id.size() > 2 )
                {
                    fh.reads.push_back( FileHarvest::Read { std::string( id ), lineIndex } );
                }
            }
            return;
        }

        // Heredoc bodies, in the shell family only: skipped whole, until their own delimiter line closes them.
        if( !heredocDelimiter.empty() )
        {
            if( trimView( line ) == heredocDelimiter )
            {
                heredocDelimiter.clear();
            }
            return;
        }

        // The block-comment state must be read BEFORE the env lane advances it, so a `#define` on the first
        // line of a `/* … */` block is judged by the state the line OPENED in.
        const bool wasInBlockComment = isInBlockComment;
        harvestEnvReads( line, lineIndex, fh, syn, isInBlockComment, templates );

        // The opener line itself IS code (it can carry a real call); only what follows it is data. A `#`
        // comment mentioning a heredoc must not open one, or the rest of the file goes dark.
        if( syn.hasHeredocs && !trimView( line ).empty() && trimView( line )[0] != '#' )
        {
            heredocDelimiter.assign( heredocDelimiterOn( line ) );
        }

        // The preprocessor lane is C-family only. In a hash-comment language every `#` line is a comment, and
        // feeding those to harvestDirective made `# if the cache is warm` open an unbalanced `#if` region.
        if( wasInBlockComment || syn.hasHashComments )
        {
            return;
        }
        const std::string_view t = trimView( line );
        if( t.empty() || t[0] != '#' )
        {
            return;
        }
        harvestDirective( trimView( t.substr( 1 ) ), lineIndex, fh, stack, pendingIfndef );
    } );
    if( syn.hasHeredocs )   // ⇔ a shell file: the Bash env lane is its own pass (harvestShellEnv)
    {
        harvestShellEnv( bytes, fh );
    }
    return fh;
}

// ── tree walk + resolution ───────────────────────────────────────────────────────────────────────────────

// Why readWhole returned nothing: the file could not be opened or read to its end, or it grew past its read cap.
enum class ReadWholeFail : std::uint8_t { None, Unreadable, TooLarge };

// The whole file, or nullopt when it cannot be opened, cannot be read to its end, or grows past maxBytes
// (kMaxReadWholeBytes unless the caller names its own cap; `why`, when given, says which). A read error part-way
// through is a failure, never a shorter file: fread's short count alone cannot tell an error from the end, so the
// stream's error flag decides (#641 merge review — the prefix used to be harvested as if it were the whole file).
// An empty file is an engaged empty string.
inline std::optional<std::string> readWhole( const std::string& path, ReadWholeFail* why = nullptr,
                                             std::size_t maxBytes = kMaxReadWholeBytes )
{
    const auto fail = [ & ]( ReadWholeFail reason ) -> std::optional<std::string>
    {
        if( why != nullptr ) { *why = reason; }
        return std::nullopt;
    };
    std::FILE* fp = std::fopen( path.c_str(), "rb" );
    if( fp == nullptr )
    {
        return fail( ReadWholeFail::Unreadable );
    }
    std::string out;
    char        buf[ 65536 ];
    bool        isTooLarge = false;
    // A short count means end of file OR an error, and either way the next fread would only repeat it, so the loop
    // stops there (never a read on a stream already at EOF: clang-analyzer-unix.Stream, #681) and ferror decides.
    for( std::size_t n = sizeof( buf ); n == sizeof( buf ) && !isTooLarge; )
    {
        n = std::fread( buf, 1, sizeof( buf ), fp );
        out.append( buf, n );
        isTooLarge = out.size() > maxBytes;
    }
    const bool isReadError = std::ferror( fp ) != 0;
    std::fclose( fp );
    if( isTooLarge || isReadError )
    {
        return fail( isTooLarge ? ReadWholeFail::TooLarge : ReadWholeFail::Unreadable );
    }
    return out;
}

// §SEC1 — what the CMake walk found, and what it refused. Two fields rather than an out-param because the
// refusal is not an error the caller can ignore: it has to reach the report.
struct CMakeScan
{
    std::vector<std::string> files;        // sorted
    std::uint64_t            escaped = 0;  // links whose target left the root — EXACT count
    // The root itself could not be walked (permission denied, missing, …). `files` and `escaped` then read
    // exactly like a healthy repo with zero CMake presence — that is the lie this flag exists to prevent:
    // the caller must disclose that cmake= and escaped_root= are floors, not totals, for this run.
    bool                      rootWalkFailed = false;

    // rv-s2 review LOW-4: CMakeScan IS the field the caller already reads for this answer, so it models
    // Diagnostics::DisclosureSink directly rather than the flag being set beside a sink-less DISCLOSE — the
    // flag-setting becomes the disclosure itself, and disclose() is the ONE place rootWalkFailed and escaped are written.
    enum class DisclosureWhy : std::uint8_t
    {
        RootWalkFailed,
        SymlinkEscapesRoot,
    };
    void disclose( DisclosureWhy why ) noexcept   // the DISCLOSE sink: the fields the emitter reads
    {
        rootWalkFailed = rootWalkFailed || why == DisclosureWhy::RootWalkFailed;
        escaped += why == DisclosureWhy::SymlinkEscapesRoot ? 1u : 0u;
    }
};

// Can the root itself be LISTED? libc++ AND libstdc++ swallow EACCES on the root under skip_permission_denied (the flag is
// meant for entries met mid-walk, not the walk's own starting point), so a recursive walk of an unlistable root reads as
// an EMPTY SUCCESSFUL walk with its error_code clear (measured: `ec=0 atEnd=1` with the flag, `ec=13` without it, on both
// libraries). A walker that must not mistake that for an empty tree probes here first, without the flag.
inline bool crawlRootIsListable( const std::string& root )
{
    std::error_code                             ec;
    const std::filesystem::directory_iterator  probe( root, ec );
    return !ec;
}

// THE prune-aware file walk the two non-ingest walkers share (collectCMakeFiles below, docdrift.h collectRepoPaths):
// every entry under `root` in readdir order, a directory pruned when `isPrunedDir( base )` holds or it holds a
// CMakeCache.txt (a build-output tree), a path containing any non-empty `excludes` substring skipped, and each remaining
// non-directory handed to `onFile( entry, fullPath, base )`. A per-entry error is skipped, as the walk always did. Returns
// false — having visited nothing — when the root itself cannot be walked (crawlRootIsListable, or the iterator's own
// error): the caller discloses that through its own sink, because an empty walk and a failed one must not read alike.
template<class PruneDir, class OnFile>
inline bool walkCrawlFiles( const std::string& root, const std::vector<std::string>& excludes, PruneDir&& isPrunedDir, OnFile&& onFile )
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const bool      isListable = crawlRootIsListable( root );   // checked together with `ec` below: one verdict, no TOCTOU gap
    fs::recursive_directory_iterator it( root, fs::directory_options::skip_permission_denied, ec );
    if( !isListable || ec )
    {
        return false;
    }
    const fs::recursive_directory_iterator end;
    for( ; it != end; it.increment( ec ) )
    {
        if( ec ) { ec.clear(); continue; }
        const std::string base = it->path().filename().string();
        if( it->is_directory( ec ) )
        {
            std::error_code sec;
            if( isPrunedDir( base ) || fs::exists( it->path() / "CMakeCache.txt", sec ) )
            {
                it.disable_recursion_pending();
            }
            continue;
        }
        const std::string full = it->path().string();
        const bool isExcluded = std::any_of( excludes.begin(), excludes.end(),
                                             [ & ]( const std::string& x ) { return !x.empty() && full.find( x ) != std::string::npos; } );
        if( !isExcluded )
        {
            onFile( *it, full, base );
        }
    }
    return true;
}

// The CMake files under `root`, sorted. ingest() never collects these (CMake is not one of the indexed
// grammars), so this is the ONE crawl this module owns; every other file it reads comes from the caller's
// already-crawled, already-excluded ingest file list — which is exactly why this walk needs the crawl
// boundary applied HERE and not inherited: the reporter who found the ingest-side symlink escape found this
// second copy of it in the same pass, and a linked CMakeLists.txt outside the root had its option() names and
// defaults parsed and reported. ingest.h owns the rule (crawlPathStaysInRoot); this is the second caller, for
// the same reason kCrawlSkipDirs is shared — a boundary two walkers disagreed about is not a boundary.
inline CMakeScan collectCMakeFiles( const std::string& root, const std::vector<std::string>& excludes )
{
    CMakeScan       out;
    // libc++ AND libstdc++ swallow EACCES on the ROOT itself under skip_permission_denied below (the flag is
    // meant for subdirectories encountered mid-walk, not the root the walk starts from): an unreadable root
    // then reads as an EMPTY successful walk with `ec` clear — exactly the false zero rootWalkFailed exists
    // to disclose (measured: `ec=0 atEnd=1` with the flag, `ec=13 Permission denied` without it, both libc++
    // and libstdc++). Probe the root without the flag first, mirroring main.cpp's rootIsReadable shape, which
    // this walk cannot rely on: `--flags` reaches this walk on a warm index even after the root's mode
    // changed out from under it, a path rootIsReadable's own one-shot CLI check never revisits. One combined
    // check (walkCrawlFiles, not two DISCLOSE sites) so a TOCTOU between the two constructions is still caught.
    const std::string rootReal = canonicalCrawlRoot( root );
    // Prune with ingest's OWN denylist (ingest.h kCrawlSkipDirs), plus walkCrawlFiles' CMakeCache.txt sentinel for
    // build-output trees. Without this the walk finds every nested agent worktree's and build dir's copy
    // of CMakeLists.txt, and a stale copy declaring `option(X … OFF)` shadows the real `ON` — measured on
    // the motivating repo, where a worktree copy inverted CANYON_SPHERE_FIRE's reported default.
    const bool isWalked = walkCrawlFiles( root, excludes, []( const std::string& base ) { return isSkippedCrawlDir( base ); },
                                          [ & ]( const std::filesystem::directory_entry& entry, const std::string& p, const std::string& base )
    {
        if( base == "CMakeLists.txt" || ( base.size() > 6 && base.compare( base.size() - 6, 6, ".cmake" ) == 0 ) )
        {
            // §SEC1 — the crawl boundary, tested only once the file is one this walk would actually OPEN, so
            // escaped= counts refusals and nothing else. is_symlink() reads the cached readdir type; only a
            // symlink pays the realpath.
            std::error_code lec;
            const bool      isLink = entry.is_symlink( lec );
            if( isLink && !rw::crawlPathStaysInRoot( p, rootReal ) )
            {
                DISCLOSE( out, CMakeScan::DisclosureWhy::SymlinkEscapesRoot, "flags: a CMake file's symlink target leaves the root — file refused" );
                return;
            }
            out.files.push_back( p );
        }
    } );
    if( !isWalked )
    {
        DISCLOSE( out, CMakeScan::DisclosureWhy::RootWalkFailed, "flags: cannot walk root for CMake files — cmake gates omitted" );
        return out;
    }
    std::sort( out.files.begin(), out.files.end() );
    return out;
}

struct FlagsResult
{
    std::vector<Gate> gates;          // sorted: dark first, then by guarded size desc, then name
    std::uint32_t     dark = 0;
    std::uint32_t     compileCount = 0, cmakeCount = 0, envCount = 0;
    std::size_t       filesScanned = 0;
    // §SEC1 — CMake files this verb's own walk REFUSED to open because a symlink took them out of the root.
    // Reported (absent when zero, the house rule) rather than dropped in silence: --flags answers "what is
    // built but dark here", and a switch that vanished because its file was refused is the same shape of lie
    // as one that was never declared. There is no ROW class here the way --skipped has one — this walk has no
    // drop taxonomy at all (its --exclude and denylist prunes are silent too) — so the count is the disclosure.
    std::uint64_t     escapedRoot  = 0;
    // The CMake sub-walk (§SEC1) never reached the root at all — cmake=/escaped_root= above are a floor for
    // this run, not a total; see CMakeScan::rootWalkFailed. Absent from the XML when false, same house rule.
    bool              cmakeScanFailed = false;
    std::string       filter;          // H14/M6: the --flags=SUBSTR this harvest was narrowed by ("" = none)
    // H7 (capture-audit 2026-09-04): true when --flags=SUBSTR names no DECLARED gate at all. `gates="0"`
    // beside `files="1550"` reads exactly like the true and interesting fact "this repo has no dark gates",
    // so a filter that owns nothing has to refuse instead — the ruling --dead-code / --doc-drift / --scope
    // already apply to their own filters. Set on the DECLARED name set, before the dead-name drop: a filter
    // that names a real gate which then failed the has-a-reader test HAS selected something, and its zero is
    // a measurement.
    bool              filterMatchedNothing = false;
    // Shell files the env lane skipped whole because a `GENERATED … DO NOT EDIT` banner opens them
    // (hasGeneratedShellBanner). They are still in files= (they were read); absent from the XML when zero.
    std::uint64_t     generatedSkipped = 0;
    // Shell files where a braced expansion nested deeper than kMaxShellNesting left its inner word unread
    // (FileHarvest::ShellNestingCut): a read there may be missing. Absent from the XML when zero.
    std::uint64_t     nestingCut = 0;
    // The DISCLOSE sink for a file the harvest could not open or read to its end (readWhole: ReadWholeFail::
    // Unreadable). Its gates are missing, so every count on the root is a floor; unreadable= says how many files.
    // Absent from the XML when zero.
    struct UnreadableFiles
    {
        enum class DisclosureWhy : std::uint8_t { OpenOrReadFailed };
        std::uint64_t files = 0;
        void disclose( DisclosureWhy ) noexcept { ++files; }
    };
    UnreadableFiles   unreadable;
    // The DISCLOSE sink for a file whose gates are missing because it is too big (#699): the crawl dropped it over its
    // size ceiling (IngestResult::skippedOversize, a file this scan would have read), or readWhole refused it past
    // kMaxFlagFileBytes (ReadWholeFail::TooLarge). Every count on the root is then a floor. limitBytes: the smallest
    // ceiling that dropped one. Absent from the XML when zero.
    struct OversizeFiles
    {
        enum class DisclosureWhy : std::uint8_t { CrawlCeiling, FlagsReadCap };
        std::uint64_t files      = 0;
        std::uint64_t limitBytes = 0;
        void disclose( DisclosureWhy ) noexcept { ++files; }
        void noteLimit( std::uint64_t bytes ) noexcept { limitBytes = limitBytes == 0 ? bytes : std::min( limitBytes, bytes ); }
    };
    OversizeFiles     oversize;
};

// Fold one harvested definition into the gate table, applying the cmake-beats-compile override rule.
inline void mergeDef( gtl::btree_map<std::string, Gate>& gates, const FileHarvest::Def& d, const std::string& rel )
{
    Gate& g = gates[ d.name ];
    g.isShellOnly = g.isShellOnly && d.isShell;
    if( g.name.empty() )
    {
        g.name = d.name;  g.kind = d.kind;  g.def = d.value;  g.defSite = Site{ rel, d.line };
        return;
    }
    if( g.kind == d.kind )
    {
        return; // first site of a kind wins (sorted walk ⇒ stable)
    }

    // Different kinds for one name: CMake is what the build actually passes, so it wins the headline and the
    // other becomes the <also/> row. Env never displaces a real build switch (it is a runtime read, not a
    // declaration), so it only fills the loser slot.
    const bool cmakeIncoming = d.kind == GateKind::CMake;
    if( cmakeIncoming && g.kind != GateKind::CMake )
    {
        g.hasAlso = true;  g.alsoKind = g.kind;  g.alsoDef = g.def;  g.alsoSite = g.defSite;
        g.kind = d.kind;   g.def = d.value;      g.defSite = Site{ rel, d.line };
    }
    else if( !g.hasAlso )
    {
        g.hasAlso = true;  g.alsoKind = d.kind;  g.alsoDef = d.value;  g.alsoSite = Site{ rel, d.line };
    }
}

// Alias resolution. A gate whose DEFAULT is literally another gate's name (`#define F_WALLS F_ALL`)
// inherits that gate's effective default — so a child of an OFF master reads dark, as it truly is — and
// rolls its guarded size up to the master, which otherwise reports a misleading loc="0" despite being the
// switch that actually turns the code on. Bounded walk: a cycle (`#define A B` / `#define B A`) stops at
// the depth cap rather than spinning; a malformed header must never hang the report.
inline void resolveAliases( gtl::btree_map<std::string, Gate>& gates )
{
    constexpr std::uint32_t kMaxAliasDepth = 8;
    for( auto& [ name, g ] : gates )
    {
        std::string cursor = g.def;
        std::string master;
        for( std::uint32_t depth = 0; depth < kMaxAliasDepth; ++depth )
        {
            const auto p = gates.find( cursor );
            if( p == gates.end() || p->first == name )
            {
                break;
            }
            if( depth == 0 )
            {
                g.aliasParent = cursor; // the immediate link, before the walk climbs past it
            }
            master = cursor;
            cursor = p->second.def;
        }
        if( master.empty() )
        {
            continue;
        }
        const auto m = gates.find( master );
        if( m == gates.end() )
        {
            continue;
        }
        g.aliasOf = master;
        g.def     = m->second.def;                                       // inherit the master's effective default
    }

    // Roll up through a plain vector rather than while iterating the map: the parent being CREDITED is a
    // different key than the child being read, and gtl::btree_map promises no reference stability across a
    // lookup that could insert.
    struct RollUp { std::string parent; std::uint32_t regions, lines; };
    std::vector<RollUp> rolls;
    for( const auto& [ name, g ] : gates )
    {
        if( !g.aliasOf.empty() )
        {
            rolls.push_back( RollUp { g.aliasOf, g.regions, g.guardedLines } );
        }
    }
    for( const RollUp& r : rolls )
    {
        const auto p = gates.find( r.parent );
        if( p == gates.end() )
        {
            continue;
        }
        ++p->second.aliasCount;
        p->second.aliasRegions += r.regions;
        p->second.aliasLines   += r.lines;
    }
}

// One harvested file, as the resolver below consumes it.
struct HarvestedFile
{
    std::string rel;
    FileHarvest fh;
    bool        isCMake = false;
};

// Pass 2a: every `#if`-family region of `h` whose condition names a declared gate.
inline void attachRegions( gtl::btree_map<std::string, Gate>& gates, const HarvestedFile& h )
{
    for( const FileHarvest::Cond& c : h.fh.conds )
    {
        for( const std::string& id : c.idents )
        {
            const auto it = gates.find( id );
            if( it == gates.end() )
            {
                continue;
            }
            ++it->second.regions;
            it->second.guardedLines += c.lines;
            it->second.reads.push_back( Site{ h.rel, c.line } );
            it->second.regionSpans.push_back( Region{ Site{ h.rel, c.line }, c.lines } );
        }
    }
}

// Pass 2b: the read sites of declared gates, and the Bash writes of declared env gates.
inline void attachReadsAndWrites( gtl::btree_map<std::string, Gate>& gates, const HarvestedFile& h )
{
    for( const FileHarvest::Read& r : h.fh.reads )
    {
        const auto it = gates.find( r.name );
        // A CMake file's every identifier is a candidate read of a DECLARED switch. A name only a shell script
        // declared (`$WRONG`, `$C`) is not a switch CMake can mention, so the word is just a word there.
        if( it != gates.end() && !( h.isCMake && it->second.isShellOnly ) )
        {
            it->second.reads.push_back( Site{ h.rel, r.line, r.sh } );
        }
    }
    for( const FileHarvest::Read& w : h.fh.writes )
    {
        const auto it = gates.find( w.name );
        // A write only matters beside an env read — including one whose env declaration lost the headline to a CMake
        // option() of the same name and sits in the <also/> slot.
        if( it != gates.end() && ( it->second.kind == GateKind::Env || ( it->second.hasAlso && it->second.alsoKind == GateKind::Env ) ) )
        {
            it->second.writes.push_back( Site{ h.rel, w.line } );
        }
    }
}

// A kept gate's site lists in their canonical order, duplicates folded, and the ambient verdict.
inline void finishGate( Gate& g )
{
    // `#endif` order is not start-line order once regions nest (the inner one closes first) — sort so the
    // span list is deterministic and reads top-down like the file does.
    std::sort( g.regionSpans.begin(), g.regionSpans.end(),
               []( const Region& a, const Region& b ) { return siteLess( a.site, b.site ); } );
    for( std::vector<Site>* sites : { &g.reads, &g.writes } )
    {
        std::sort( sites->begin(), sites->end(), siteLess );
        sites->erase( std::unique( sites->begin(), sites->end(), siteSame ), sites->end() );
    }
    // Ambient is a Bash lane verdict: a getenv("HOME") gate in C keeps the exact bytes it always had.
    g.isAmbient = g.kind == GateKind::Env && rw::sortutil::binarySearch( kAmbientEnvNames, std::string_view( g.name ), sortutil::svLess )
               && std::any_of( g.reads.begin(), g.reads.end(), []( const Site& r ) { return r.sh.form != ShellForm::None; } );
}

// The files the crawl dropped over a size ceiling (--max-file-size, or a data lane's own) whose gates are missing too
// (#699): every one this scan would have read, except JSON. harvestFile reads no prose file, and a .json file is data
// with no code in it — no #if, option() or env read can be live there — so the crawl's 256 KB JSON data ceiling,
// which fires on fixtures and dumps in most repositories, hides no gate.
inline FlagsResult::OversizeFiles crawlOversize( const IngestResult& ing )
{
    FlagsResult::OversizeFiles oversize;
    for( const SkippedOversize& s : ing.skippedOversize )
    {
        if( !lineSyntaxFor( s.path ).isProse && docparse::lowerExtOf( s.path ) != ".json" )
        {
            DISCLOSE( oversize, FlagsResult::OversizeFiles::DisclosureWhy::CrawlCeiling,
                      "flags: the crawl dropped a file over its size ceiling — its gates are missing (oversize=)" );
            oversize.noteLimit( s.limitBytes );
        }
    }
    return oversize;
}

// A file readWhole refused: its gates are missing, counted in unreadable= (it could not be opened or read to its end)
// or in oversize= (it grew past kMaxFlagFileBytes).
inline void discloseUnread( ReadWholeFail why, FlagsResult::UnreadableFiles& unreadable, FlagsResult::OversizeFiles& oversize )
{
    if( why == ReadWholeFail::TooLarge )
    {
        DISCLOSE( oversize, FlagsResult::OversizeFiles::DisclosureWhy::FlagsReadCap,
                  "flags: a file grew past kMaxFlagFileBytes — its gates are missing (oversize=)" );
        oversize.noteLimit( kMaxFlagFileBytes );
        return;
    }
    DISCLOSE( unreadable, FlagsResult::UnreadableFiles::DisclosureWhy::OpenOrReadFailed,
              "flags: a file could not be opened or read to its end — its gates are missing (unreadable=)" );
}

// Harvest every file, then resolve: gate identities first (so a read site can be attributed only to a name
// that is actually a declared gate), then regions and reads, then alias chains.
// `keepUnreadGates` (default false = the `--flags` contract, byte-identical): normally a DECLARED name with
// no reader is dropped as a dead name. `--flip` needs them kept — an alias CHILD (`#define F_WALLS F_ALL`)
// whose code is consumed as a VALUE has zero preprocessor readers by construction, so the dead-name filter
// deletes exactly the gates a master's flip lights. The flag only widens the table; it changes no gate's fields.
inline FlagsResult computeFlags( const IngestResult& ing, const std::string& root,
                                 const std::vector<std::string>& excludes, std::string_view filter,
                                 bool keepUnreadGates = false )
{
    std::vector<HarvestedFile> harvest;
    std::uint64_t          generatedSkipped = 0;
    std::uint64_t          nestingCut = 0;
    FlagsResult::UnreadableFiles unreadable;
    FlagsResult::OversizeFiles   oversize = crawlOversize( ing );

    const auto scan = [ & ]( const std::string& full, bool isCMake )
    {
        ReadWholeFail                    why   = ReadWholeFail::None;
        const std::optional<std::string> bytes = readWhole( full, &why, kMaxFlagFileBytes );
        if( !bytes )
        {
            discloseUnread( why, unreadable, oversize );
            return;
        }
        std::string rel( relForHash( full, root ) );
        // A generated shell bundle repeats its sources' reads at lines nobody edits: read, counted, not harvested.
        if( !isCMake && lineSyntaxFor( full ).hasHeredocs && hasGeneratedShellBanner( *bytes ) )
        {
            ++generatedSkipped;
            harvest.push_back( HarvestedFile{ std::move( rel ), FileHarvest{} } );
            return;
        }
        FileHarvest fh = harvestFile( *bytes, full, isCMake );
        nestingCut += fh.nestingCut.expansions != 0 ? 1u : 0u;
        harvest.push_back( HarvestedFile{ std::move( rel ), std::move( fh ), isCMake } );
    };

    for( const std::string& f : ing.files )
    {
        scan( f, false );
    }
    const CMakeScan cmakeScan = collectCMakeFiles( root, excludes );   // §SEC1: .files plus what the boundary refused
    for( const std::string& f : cmakeScan.files )
    {
        scan( f, true );
    }

    // Pass 1 — gate identities (declarations only).
    gtl::btree_map<std::string, Gate> gates;
    for( const HarvestedFile& h : harvest )
    {
        for( const FileHarvest::Def& d : h.fh.defs )
        {
            mergeDef( gates, d, h.rel );
        }
    }

    // Pass 2 — regions and read sites, attributed only to declared gates.
    for( const HarvestedFile& h : harvest )
    {
        attachRegions( gates, h );
        attachReadsAndWrites( gates, h );
    }

    resolveAliases( gates );

    FlagsResult res;
    res.filesScanned = harvest.size();
    res.escapedRoot  = cmakeScan.escaped;   // §SEC1 — a refusal this verb made is this verb's to disclose
    res.cmakeScanFailed = cmakeScan.rootWalkFailed;
    res.generatedSkipped = generatedSkipped;
    res.nestingCut       = nestingCut;
    res.unreadable       = unreadable;
    res.oversize         = oversize;
    std::size_t filterNameHits = 0;
    for( auto& [ name, g ] : gates )
    {
        if( !filter.empty() && name.find( filter ) == std::string::npos )
        {
            continue;
        }
        ++filterNameHits;
        // A declaration with no reader is a dead name, not a gate — the getenv lane especially would
        // otherwise report every one-off environment probe as a repo-wide switch.
        if( g.reads.empty() && !keepUnreadGates )
        {
            continue;
        }

        finishGate( g );
        if( isDarkDefault( g.def ) )
        {
            ++res.dark;
        }
        if( g.kind == GateKind::CMake )
        {
            ++res.cmakeCount;
        }
        else if( g.kind == GateKind::Env )
        {
            ++res.envCount;
        }
        else
        {
            ++res.compileCount;
        }
        res.gates.push_back( std::move( g ) );
    }

    // Dark gates first (that IS the question), then by how much code they turn off INCLUDING what their
    // aliases guard (a master switch's weight is its children's), then by name.
    const auto weight = []( const Gate& g ) { return std::uint64_t( g.guardedLines ) + g.aliasLines; };
    std::sort( res.gates.begin(), res.gates.end(), [ & ]( const Gate& a, const Gate& b )
    {
        const bool ad = isDarkDefault( a.def ), bd = isDarkDefault( b.def );
        if( ad != bd )
        {
            return ad;
        }
        if( weight( a ) != weight( b ) )
        {
            return weight( a ) > weight( b );
        }
        return a.name < b.name;
    } );
    res.filterMatchedNothing = !filter.empty() && filterNameHits == 0;
    // H14/M6: the filter is what makes gates= a count for a NAME SET rather than for the repo, so it is
    // carried on the result and echoed on the root.
    res.filter = std::string( filter );
    return res;
}

// ── XML emission (G4: minified, xmllint-clean; no `--` inside a comment, no `\n` outside CDATA) ──────────

using XmlEscaper = std::function<std::string( std::string_view )>;

// C1 F-07 (2026-09-10): the <read> site list was cut at 8 and this file emitted no shown=/total=/capped=
// token anywhere — a reporting verb dropping rows in silence, with only the <more reads=> remainder to say
// so and no flag that could lift it. The GATE rows are the answer here ("what is built but dark") and are
// never windowed; the SITES under one gate are context, so they are what pages. reads= on the same element
// is already this listing's rule-2 total, so the disclosure is rule 1's pair alone (pageview.h).
// A gate's Bash WRITE sites page the same way, through the same window. Shared with flipimpact.h's listings.
inline PageWindow siteCapWindow( std::size_t total, std::size_t maxSites, int pageOffset ) noexcept
{
    // maxSites == SIZE_MAX is --detail ("every row"), which pageWindow spells as limit <= 0.
    return pageWindow( total, maxSites >= std::size_t( INT_MAX ) ? 0 : int( maxSites ), pageOffset );
}

// #1016: after= / or= / or_literal= of a read a pass-through write reaches; empty for every other read.
inline std::string shellPassThroughAttrsXml( const ShellRead& sh, const XmlEscaper& ex )
{
    if( sh.after == 0 )
    {
        return {};
    }
    std::string joined;
    for( const std::string& n : shellOrNames( sh ) )
    {
        joined += ( joined.empty() ? "" : " " ) + n;
    }
    return " after=\"" + std::to_string( sh.after ) + "\"" + ( joined.empty() ? std::string() : " or=\"" + ex( joined ) + "\"" )
         + ( sh.orLiteral ? " or_literal=\"1\"" : "" );
}

// The same keys in JSON: after a number, or a list of names, or_literal a boolean.
inline std::string shellPassThroughJson( const ShellRead& sh )
{
    if( sh.after == 0 )
    {
        return {};
    }
    std::string names;
    for( const std::string& n : shellOrNames( sh ) )
    {
        names += ( names.empty() ? "\"" : ",\"" ) + jsonStr( n ) + "\"";
    }
    return ",\"after\":" + std::to_string( sh.after ) + ( names.empty() ? std::string() : ",\"or\":[" + names + "]" )
         + ( sh.orLiteral ? ",\"or_literal\":true" : "" );
}

// A Bash read's form attributes (empty for every other lane, so those rows keep their exact bytes):
// form= always, colon= only when the expansion had an operator, default= (possibly "") only when it supplies one,
// test= only as the operand of `-n` / `-z`.
inline std::string shellReadAttrsXml( const ShellRead& sh, const XmlEscaper& ex )
{
    if( sh.form == ShellForm::None )
    {
        return {};
    }
    std::string a = " form=\"" + std::string( kShellFormTag[ std::size_t( sh.form ) ] ) + "\"";
    if( sh.hasOperator )
    {
        a += sh.isColon ? " colon=\"1\"" : " colon=\"0\"";
    }
    if( sh.hasDefault )
    {
        a += " default=\"" + ex( sh.def ) + "\"";
    }
    if( sh.test != 0 )
    {
        a += std::string( " test=\"" ) + sh.test + "\"";
    }
    return a + shellPassThroughAttrsXml( sh, ex );
}

inline void writeGate( std::FILE* out, const Gate& g, const XmlEscaper& ex, std::size_t maxSites, int pageOffset = 0 )
{
    const PageWindow  readPage    = siteCapWindow( g.reads.size(), maxSites, pageOffset );
    const std::size_t shownCount  = readPage.end - readPage.begin;
    const PageWindow  writePage   = siteCapWindow( g.writes.size(), maxSites, pageOffset );
    const std::size_t shownWrites = writePage.end - writePage.begin;
    // Present-only, so a gate with no Bash writes and a non-ambient name keeps its exact bytes.
    const std::string writesAttr = g.writes.empty() ? std::string()
                                                    : " writes=\"" + std::to_string( g.writes.size() ) + "\"" + secondaryCutAttrs( "writes", shownWrites, g.writes.size() );
    rw::emitTo( out, "<gate name=\"{}\" kind=\"{}\" default=\"{}\" dark=\"{}\" regions=\"{}\" loc=\"{}\" reads=\"{}\" p=\"{}\" l=\"{}\"{}{}{}>",
                  ex( g.name ).c_str(), gateKindTag( g.kind ), ex( g.def ).c_str(), isDarkDefault( g.def ) ? 1 : 0,
                  g.regions, g.guardedLines, g.reads.size(), ex( g.defSite.path ).c_str(), g.defSite.line,
                  secondaryCutAttrs( "reads", shownCount, g.reads.size() ).c_str(), g.isAmbient ? " ambient=\"1\"" : "", writesAttr.c_str() );
    if( !g.aliasOf.empty() )
    {
        rw::emitTo( out, "<alias-of name=\"{}\"/>", ex( g.aliasOf ).c_str() );
    }
    if( g.aliasCount )
    {
        rw::emitTo( out, "<aliases n=\"{}\" regions=\"{}\" loc=\"{}\"/>", g.aliasCount, g.aliasRegions, g.aliasLines );
    }
    if( g.hasAlso )
    {
        rw::emitTo( out, "<also kind=\"{}\" default=\"{}\" p=\"{}\" l=\"{}\"/>",
                      gateKindTag( g.alsoKind ), ex( g.alsoDef ).c_str(), ex( g.alsoSite.path ).c_str(), g.alsoSite.line );
    }
    // "Nothing is dropped without a number": shownCount is what the loop will PRINT, so the <more/> remainder
    // is exactly what it will not. The `shown++ >= cap` form got this wrong twice over — it left the counter
    // at cap+1, so <more/> under-reported the drop by one, and at exactly cap+1 reads the element vanished
    // entirely and one row disappeared unmarked. abicheck.h::writeAbiRef is the shape this follows.
    for( std::size_t readIndex = readPage.begin; readIndex < readPage.end; ++readIndex )
    {
        const Site& r = g.reads[ readIndex ];
        rw::emitTo( out, "<read p=\"{}\" l=\"{}\"{}/>", ex( r.path ).c_str(), r.line, shellReadAttrsXml( r.sh, ex ).c_str() );
    }
    if( g.reads.size() > shownCount )
    {
        rw::emitTo( out, "<more reads=\"{}\"/>", g.reads.size() - shownCount );
    }
    for( std::size_t writeIndex = writePage.begin; writeIndex < writePage.end; ++writeIndex )
    {
        rw::emitTo( out, "<write p=\"{}\" l=\"{}\"/>", ex( g.writes[ writeIndex ].path ).c_str(), g.writes[ writeIndex ].line );
    }
    if( g.writes.size() > shownWrites )
    {
        rw::emitTo( out, "<more writes=\"{}\"/>", g.writes.size() - shownWrites );
    }
    rw::emitRaw( out, "</gate>" );
}

// The shell env lane's vocabulary, defined where the reader meets it — and only then: an answer that carries no
// Bash row and no generated_skipped= keeps the exact bytes it had before the lane existed (G4).
inline void writeShellLegend( std::FILE* out, const FlagsResult& res )
{
    const bool hasShellRows = res.generatedSkipped != 0 || res.nestingCut != 0 || std::any_of( res.gates.begin(), res.gates.end(), []( const Gate& g )
    {
        return g.isAmbient || !g.writes.empty()
            || std::any_of( g.reads.begin(), g.reads.end(), []( const Site& r ) { return r.sh.form != ShellForm::None; } );
    } );
    if( !hasShellRows )
    {
        return;
    }
    rw::emitRaw( out, "<!-- BASH: a parameter expansion in a .sh/.bash/.zsh file is an env read (kind=\"env\") unless the same file "
                       "assigned that name before it (lexical order in one file: no flow, no source following; a read in a function "
                       "every call of which follows one top-level write still in effect is hidden too). An assignment "
                       "takes effect where its command ends, so X=\"${X:-d}\" or a quoted value spanning lines still reads the "
                       "caller's X. Each "
                       "Bash read row carries form= (required for :? and ?, default for :-, unset-default for -, settest for "
                       "+ and :+ and a -n/-z operand of [, [[ or test, assign for := and =, plain for $X and ${X}); colon=\"1\" when the colon "
                       "spelling makes an EMPTY value count as unset (colon=\"0\" when not, absent when the expansion has no "
                       "operator); default= the literal default word, possibly empty; test=\"n\" or \"z\" when the read is "
                       "the operand of that test. after=N when the nearest write in effect at the read that reads its own name in its "
                       "own statement (a pass-through default, X=\"${X:-d}\" or : \"${X:=d}\", or a transform of X such as "
                       "X=\"$PWD/$X\") sits on line N of the same file (in a function, once a call that always runs has run it), so the "
                       "value read is not the caller's X alone; or= the "
                       "other names its default reads, space-separated (absent when none), and that expression decides which of "
                       "them a required read needs; or_literal=\"1\" when a default that supplies the value, under a colon "
                       "spelling, can never be empty and its write always runs before the read, so a required read there "
                       "cannot fail. A "
                       "subscripted read and an element write X[i]= take no after=. writes= on a gate counts, and write rows list, every Bash assignment of the "
                       "name anywhere in the repo (X=, export X=, local, declare, readonly, read, for, mapfile, getopts, printf -v, := "
                       "expansions, and the REPLY, OPTARG or MAPFILE that read, select, getopts and mapfile set themselves; not a "
                       "prefix X=v cmd, which reaches only that command). A local, or a declare inside a "
                       "function, hides reads only to the end of that function; a write inside $( ) or ( ) only to that "
                       "subshell's end; an element write X[i]= hides only subscripted ${X[i]} reads, never the scalar $X. "
                       "Write rows are paged like the reads (shown_writes= writes_capped= and more writes= as for "
                       "reads). ambient=\"1\": a name Bash or the login always sets (BASH_*, PWD, HOME, PATH, RANDOM "
                       "and the like), never unsupplied. generated_skipped=N on the root: shell files this "
                       "verb read but did not harvest because a GENERATED and DO NOT EDIT banner opens them." );
    rw::emitTo( out, " nesting_cut=N on the root: shell files where an expansion nested more than {} deep inside another's "
                     "word (${{A:-${{B:-…}}}}) was not read past that depth, so a read there may be missing. -->", kMaxShellNesting );
}

// P3 (nextverb.h): the ONE pasteable follow-up, and it is EXACT — the same gate filter (--flags=SUBSTR) and the
// smallest --limit that cuts no gate's read or write list. Empty when nothing was cut, so an uncut root is byte-identical to what it was. Both dialects.
inline std::string flagsNextInvocation( const FlagsResult& res, std::size_t maxSites, int pageOffset, std::string_view extra = {} )
{
    std::size_t widestCut = 0;
    for( const Gate& g : res.gates )
    {
        for( const std::vector<Site>* sites : { &g.reads, &g.writes } )
        {
            const PageWindow probe = siteCapWindow( sites->size(), maxSites, pageOffset );
            if( probe.end - probe.begin < sites->size() )
            {
                widestCut = std::max( widestCut, sites->size() );
            }
        }
    }
    const std::string flags = res.filter.empty() ? std::string( "--flags" ) : nextFlag( "--flags=", res.filter );   // keep the gate filter
    return widestCut == 0 ? std::string() : flags + std::string( extra ) + " --limit=" + std::to_string( widestCut );
}

// The legend for the root's counts of files whose gates are missing (unreadable=, oversize=): present only when one is.
inline void writeMissingFilesLegend( std::FILE* out, const FlagsResult& res )
{
    if( res.unreadable.files != 0 )
    {
        rw::emitRaw( out, "<!-- unreadable=N on the root: files this scan could not open or read to their end. Their gates "
                           "are missing, so gates= is a floor for this run, and dark_gates= and the per-kind counts are "
                           "incomplete in either direction (a declaration in a missing file can reclassify a gate). -->" );
    }
    if( res.oversize.files != 0 )
    {
        rw::emitTo( out, "<!-- oversize=N on the root: files this scan did not read because they are too big — over the crawl's "
                         "size ceiling (max-file-size, default 4 MB; skipped lists each one), a data lane's own ceiling (YAML {} KB), "
                         "or this scan's own {} MB read cap. JSON over its {} KB ceiling is not counted: no gate is live in a .json "
                         "file. Their gates are missing, so gates= is a floor for this run, and dark_gates= and the per-kind counts "
                         "are incomplete in either direction (a declaration in a missing file can reclassify a gate); files= does "
                         "not count them. oversize_limit=B: the smallest of those ceilings that dropped one, in bytes. -->",
                    kMaxYamlConfigBytes >> 10, kMaxFlagFileBytes >> 20, kMaxJsonConfigBytes >> 10 );
    }
}

// The root's scan-cut attributes, each absent when zero: generated_skipped=, nesting_cut=, unreadable=, oversize= with
// oversize_limit=.
inline std::string flagsScanCutAttrs( const FlagsResult& res )
{
    const auto count = []( std::string_view name, std::uint64_t n )
    {
        return n == 0 ? std::string() : " " + std::string( name ) + "=\"" + std::to_string( n ) + "\"";
    };
    return count( "generated_skipped", res.generatedSkipped ) + count( "nesting_cut", res.nestingCut )
         + count( "unreadable", res.unreadable.files ) + count( "oversize", res.oversize.files )
         + ( res.oversize.files == 0 ? std::string() : " oversize_limit=\"" + std::to_string( res.oversize.limitBytes ) + "\"" );
}

inline void writeFlags( std::FILE* out, const FlagsResult& res, std::size_t maxSites, int pageOffset = 0 )
{
    std::vector<char> esc;
    const XmlEscaper  ex = [ & ]( std::string_view s ) { return std::string( escapeXml( s, esc ) ); };

    rw::emitRaw( out, "<!-- ripwire flags: what is BUILT but DARK here. Three gate patterns in one report: ifndef/define "
                       "header gates (kind=\"compile\"), CMake option() switches (kind=\"cmake\"), and getenv reads "
                       "(kind=\"env\", default unset; os.environ in Python, process.env in JavaScript/TypeScript). dark=\"1\" means the default keeps the guarded code out of the build; "
                       "regions/loc size what it turns off, and are measured only for #if/#ifdef regions: an env gate (getenv, "
                       "os.environ, process.env) guards a runtime branch this verb does not size, so it reads regions=0 loc=0. When one name is BOTH a header gate and a CMake option the CMake "
                       "default wins (that is what the build passes) and the header shows as an also row. Lexical, not "
                       "preprocessed: this reports the in-repo default, never the value your build used. dark_gates on this root "
                       "is the COUNT of dark gates; it was spelled dark until that collided with the child bool. files= is THIS "
                       "verb's own harvest scan (source + CMakeLists files it read looking for gates) — a wider crawl than the "
                       "map's indexed corpus, so it will not equal the map's files= -->" );
    writeShellLegend( out, res );
    writeMissingFilesLegend( out, res );
    // C1 F-07: the site listing's own vocabulary, DEFINED where the reader meets it (legendcoveragecheck's
    // rule). Emitted unconditionally because it describes a listing every run carries, unlike the attributes
    // themselves, which appear only on a gate that was actually cut.
    rw::emitRaw( out, "<!-- ROWS AND WHAT IS NEVER CUT: the gate rows ARE the answer this verb was asked for "
                       "and are never windowed, capped or paged, and gates/dark_gates/compile/cmake/env/files "
                       "on the root plus regions/loc/reads/dark on every gate are counted over the FULL set "
                       "before any cap exists. What pages is the read SITES under one gate, at 8 a gate by "
                       "default: a gate whose sites were cut says shown_reads= (the rows this run printed) "
                       "with reads_capped=\"1\", against the reads= total already on the same element, and the "
                       "more reads= child keeps naming the remainder. The pair is emitted ONLY on a gate that "
                       "was cut, never as a capped=\"0\" on the gates that fit. limit=N raises the per gate "
                       "cap (offset=M skips that many sites in every gate), detail lifts it entirely, and "
                       "next= on the root is the exact pasteable invocation that shows every site this run "
                       "dropped. -->" );
    // §P8 collision: `dark=` was a COUNT here and a BOOL on the <gate/> children beneath — indistinguishable
    // to a parser. The count is renamed (index-vs-count rule) and reads correctly beside its
    // gates=/compile=/cmake=/env= siblings; it had ZERO parsers, so the bool half keeps its name.
    // H14/M6: gates="41" under a name filter is not gates="69" for the repo, and only the echoed filter
    // separates the two. --doc-drift already carried filter=; this is the same attribute on its sibling.
    std::vector<char> fgEsc;
    const std::string fgFilterAttr = res.filter.empty() ? std::string()
                                                        : ( " filter=\"" + std::string( rw::escapeXml( res.filter, fgEsc ) ) + "\"" );
    // P3 (nextverb.h): the ONE pasteable follow-up, and it is EXACT — the smallest --limit that cuts no
    // gate's site list. Empty when nothing was cut, so an uncut root is byte-identical to what it was.
    const std::string flagsNext = nextAttrXml( flagsNextInvocation( res, maxSites, pageOffset ) );
    // §SEC1 — absent when zero, so every repository without a hostile symlink keeps a byte-identical report.
    const std::string fgEscapedAttr = res.escapedRoot == 0 ? std::string()
                                                           : " escaped_root=\"" + std::to_string( res.escapedRoot ) + "\"";
    // Absent when false: a repo whose CMake sub-walk always succeeds keeps a byte-identical report.
    const std::string fgCmakeFailedAttr = res.cmakeScanFailed ? " cmake_scan_failed=\"1\"" : std::string();
    const std::string fgGeneratedAttr = flagsScanCutAttrs( res );
    rw::emitTo( out, "<flags gates=\"{}\" dark_gates=\"{}\" compile=\"{}\" cmake=\"{}\" env=\"{}\" files=\"{}\"{}{}{}{}{}>",
                  res.gates.size(), res.dark, res.compileCount, res.cmakeCount, res.envCount, res.filesScanned,
                  fgGeneratedAttr.c_str(), fgEscapedAttr.c_str(), fgCmakeFailedAttr.c_str(), fgFilterAttr.c_str(), flagsNext.c_str() );
    for( const Gate& g : res.gates )
    {
        writeGate( out, g, ex, maxSites, pageOffset );
    }
    rw::emitRaw( out, "</flags>" );
}

// One JSON site list ("read" / "write") over the window: {"p","l"} plus a Bash read's form keys, present-only.
inline void appendSitesJson( std::string& doc, std::string_view key, const std::vector<Site>& sites, const PageWindow& page )
{
    doc += ",\"" + std::string( key ) + "\":[";
    for( std::size_t siteIndex = page.begin; siteIndex < page.end; ++siteIndex )
    {
        const Site& r = sites[ siteIndex ];
        doc += std::string( siteIndex > page.begin ? ",{" : "{" ) + "\"p\":\"" + jsonStr( r.path ) + "\",\"l\":" + std::to_string( r.line );
        if( r.sh.form != ShellForm::None )
        {
            doc += ",\"form\":\"" + std::string( kShellFormTag[ std::size_t( r.sh.form ) ] ) + "\"";
            doc += r.sh.hasOperator ? std::string( ",\"colon\":" ) + ( r.sh.isColon ? "true" : "false" ) : std::string();
            doc += r.sh.hasDefault ? ",\"default\":\"" + jsonStr( r.sh.def ) + "\"" : std::string();
            doc += r.sh.test != 0 ? std::string( ",\"test\":\"" ) + r.sh.test + "\"" : std::string();
            doc += shellPassThroughJson( r.sh );
        }
        doc += "}";
    }
    doc += "]";
}

// One gate as a JSON object: writeGate's attributes and children, key for key.
inline void appendGateJson( std::string& doc, const Gate& g, std::size_t maxSites, int pageOffset )
{
    const auto q = []( std::string_view v ) { return "\"" + jsonStr( v ) + "\""; };
    const PageWindow  readPage    = siteCapWindow( g.reads.size(), maxSites, pageOffset );
    const PageWindow  writePage   = siteCapWindow( g.writes.size(), maxSites, pageOffset );
    const std::size_t shownReads  = readPage.end - readPage.begin;
    const std::size_t shownWrites = writePage.end - writePage.begin;
    doc += "{\"name\":" + q( g.name ) + ",\"kind\":\"" + gateKindTag( g.kind ) + "\",\"default\":" + q( g.def )
         + ",\"dark\":" + ( isDarkDefault( g.def ) ? "true" : "false" ) + ",\"regions\":" + std::to_string( g.regions )
         + ",\"loc\":" + std::to_string( g.guardedLines ) + ",\"reads\":" + std::to_string( g.reads.size() )
         + ",\"p\":" + q( g.defSite.path ) + ",\"l\":" + std::to_string( g.defSite.line );
    if( shownReads < g.reads.size() ) { doc += ",\"shown_reads\":" + std::to_string( shownReads ) + ",\"reads_capped\":true"; }
    if( g.isAmbient )                 { doc += ",\"ambient\":true"; }
    if( !g.writes.empty() )
    {
        doc += ",\"writes\":" + std::to_string( g.writes.size() );
        if( shownWrites < g.writes.size() ) { doc += ",\"shown_writes\":" + std::to_string( shownWrites ) + ",\"writes_capped\":true"; }
    }
    if( !g.aliasOf.empty() ) { doc += ",\"alias_of\":" + q( g.aliasOf ); }
    if( g.aliasCount )
    {
        doc += ",\"aliases\":{\"n\":" + std::to_string( g.aliasCount ) + ",\"regions\":" + std::to_string( g.aliasRegions )
             + ",\"loc\":" + std::to_string( g.aliasLines ) + "}";
    }
    if( g.hasAlso )
    {
        doc += ",\"also\":{\"kind\":\"" + std::string( gateKindTag( g.alsoKind ) ) + "\",\"default\":" + q( g.alsoDef )
             + ",\"p\":" + q( g.alsoSite.path ) + ",\"l\":" + std::to_string( g.alsoSite.line ) + "}";
    }
    appendSitesJson( doc, "read", g.reads, readPage );
    if( g.reads.size() > shownReads ) { doc += ",\"more_reads\":" + std::to_string( g.reads.size() - shownReads ); }
    if( !g.writes.empty() )
    {
        appendSitesJson( doc, "write", g.writes, writePage );
        if( g.writes.size() > shownWrites ) { doc += ",\"more_writes\":" + std::to_string( g.writes.size() - shownWrites ); }
    }
    doc += "}";
}

// `--flags --json`: the SAME content as writeFlags, keys mirroring the XML attribute names one to one — the root's
// counts, then "gate":[…] with each gate's attributes, "read":[…] / "write":[…] site rows (the same window) and the
// child elements as keys ("alias_of", "aliases", "also", "more_reads", "more_writes"). Present-only attributes stay
// present-only; the XML's 0/1 flags are JSON booleans. A machine consumer (a CI contract check joining Bash reads
// against what a caller supplies) wants exactly the rows, so this twin carries no legend.
inline void writeFlagsJson( std::FILE* out, const FlagsResult& res, std::size_t maxSites, int pageOffset = 0 )
{
    const auto q = []( std::string_view v ) { return "\"" + jsonStr( v ) + "\""; };
    std::string doc = "{\"schema\":\"ripwire.flags/v1\",\"gates\":" + std::to_string( res.gates.size() )
                    + ",\"dark_gates\":" + std::to_string( res.dark ) + ",\"compile\":" + std::to_string( res.compileCount )
                    + ",\"cmake\":" + std::to_string( res.cmakeCount ) + ",\"env\":" + std::to_string( res.envCount )
                    + ",\"files\":" + std::to_string( res.filesScanned );
    if( res.generatedSkipped != 0 ) { doc += ",\"generated_skipped\":" + std::to_string( res.generatedSkipped ); }
    if( res.nestingCut != 0 )       { doc += ",\"nesting_cut\":" + std::to_string( res.nestingCut ); }
    if( res.unreadable.files != 0 ) { doc += ",\"unreadable\":" + std::to_string( res.unreadable.files ); }
    if( res.oversize.files != 0 )
    {
        doc += ",\"oversize\":" + std::to_string( res.oversize.files ) + ",\"oversize_limit\":" + std::to_string( res.oversize.limitBytes );
    }
    if( res.escapedRoot != 0 )      { doc += ",\"escaped_root\":" + std::to_string( res.escapedRoot ); }
    if( res.cmakeScanFailed )       { doc += ",\"cmake_scan_failed\":true"; }
    if( !res.filter.empty() )       { doc += ",\"filter\":" + q( res.filter ); }
    doc += nextFieldJson( flagsNextInvocation( res, maxSites, pageOffset, " --json" ) );
    doc += ",\"gate\":[";
    for( std::size_t gateIndex = 0; gateIndex < res.gates.size(); ++gateIndex )
    {
        doc += gateIndex ? "," : "";
        appendGateJson( doc, res.gates[ gateIndex ], maxSites, pageOffset );
    }
    doc += "]}\n";
    rw::emitRaw( out, doc.c_str() );
}

}}   // namespace rw::darkflags
