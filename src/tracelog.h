#pragma once
// tracelog.h — E10 (r1204): log-line / exception-message anchoring for --from-trace when the input carries NO frame.
//
// A pasted log line (`WARNING:app.sessions:Session data corrupted for abc123`) or the frameless last line of an
// exception (`ValueError: Invalid OGR layer name given: foo.`) names no path:line, so extractFrames finds nothing and
// the verb refused — while the string literal that produced the message sits in the index. This header is the PURE
// string half of reading such a line: strip the log prefix, cut the message into literal fragments around the runs
// that look like filled placeholders, and match a source string literal (a format string with %s / {} / %(name)d /
// f-string holes) against the whole message. No index access here; tracelocus.h's logLiteralBundle owns the search.
// Everything is a deterministic function of the input bytes.

#include "infra/namesplit.h"   // trimTrailing — the ONE right-trim to a byte set
#include "tracein.h"           // tracein::trim — the trace readers' whitespace trim
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace rw::tracelog
{

inline constexpr int kMinFragmentBytes   = 6;   // a fragment shorter than this is too common to anchor on
inline constexpr int kMinFragmentLetters = 3;
inline constexpr int kFragmentsPerLine   = 3;   // the longest K fragments of each message are searched
inline constexpr int kMinFragmentScore   = 8;   // a fragment-only site must share at least this many literal bytes

inline bool isSpaceByte( char c ) noexcept { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

inline std::string_view trimSpaces( std::string_view s ) noexcept { return tracein::detail::trim( s ); }

// ── prefix stripping ─────────────────────────────────────────────────────────────────────────────────────────────
// A level word is matched UPPER-CASE only: `Error creating geometry` is a message, `ERROR` is a level.
inline bool isLevelWord( std::string_view w ) noexcept
{
    static constexpr std::string_view kLevels[] = { "TRACE", "DEBUG", "INFO", "NOTICE", "WARN", "WARNING", "ERROR", "ERR",
                                                    "CRITICAL", "FATAL", "SEVERE", "PANIC", "ALERT", "EMERG" };
    return std::ranges::contains( kLevels, w );
}

inline bool isTimestampToken( std::string_view w ) noexcept
{
    if( w.empty() || !std::isdigit( static_cast<unsigned char>( w.front() ) ) ) { return false; }
    return std::ranges::all_of( w, []( char c ) { return std::isdigit( static_cast<unsigned char>( c ) ) || c == ':' || c == '.' || c == ',' || c == '-'
                                                         || c == '/' || c == 'T' || c == 'Z' || c == '+'; } );
}

// a dotted/underscored identifier (a logger name or an exception type): letters, digits, '_', '.', no spaces
inline bool isNameToken( std::string_view w ) noexcept
{
    if( w.empty() || !( std::isalpha( static_cast<unsigned char>( w.front() ) ) || w.front() == '_' ) ) { return false; }
    return std::ranges::all_of( w, []( char c ) { return std::isalnum( static_cast<unsigned char>( c ) ) || c == '_' || c == '.'; } );
}

// `ValueError`, `django.core.exceptions.ImproperlyConfigured`, `Error`: CamelCase last segment (one lower-case letter at least)
inline bool isExceptionTypeToken( std::string_view w ) noexcept
{
    if( !isNameToken( w ) ) { return false; }
    const std::size_t dot = w.rfind( '.' );
    const std::string_view last = dot == std::string_view::npos ? w : w.substr( dot + 1 );
    return !last.empty() && std::isupper( static_cast<unsigned char>( last.front() ) )
        && std::ranges::any_of( last, []( char c ) { return std::islower( static_cast<unsigned char>( c ) ) != 0; } );
}

// klog's header `I1204 17:00:00.123456   12345 `: a severity letter, four digits, then the time and pid tokens
inline bool isKlogSeverityToken( std::string_view w ) noexcept
{
    return w.size() == 5 && ( w[0] == 'I' || w[0] == 'W' || w[0] == 'E' || w[0] == 'F' )
        && std::ranges::all_of( w.substr( 1 ), []( char c ) { return std::isdigit( static_cast<unsigned char>( c ) ) != 0; } );
}

// The message a log line carries, its prefix (timestamps, [bracket] groups, level, logger name, pid, `ExcType: `) removed.
// Each rule fires only when a non-empty message remains after it, so a bare word is never stripped to nothing.
inline std::string_view stripLogPrefix( std::string_view line ) noexcept
{
    std::string_view s = trimSpaces( line );
    bool strippedType = false;
    for( int guard = 0; guard < 32; ++guard )
    {
        s = trimSpaces( s );
        if( s.empty() ) { break; }
        // [anything short] — envoy's [ts][tid][level][logger], a bracketed level or timestamp
        if( s.front() == '[' )
        {
            const std::size_t close = s.find( ']' );
            if( close != std::string_view::npos && close <= 96 && !trimSpaces( s.substr( close + 1 ) ).empty() )
            {
                s.remove_prefix( close + 1 );
                continue;
            }
        }
        const std::size_t sp   = s.find_first_of( " \t" );
        const std::string_view word = s.substr( 0, sp );
        const std::string_view rest = sp == std::string_view::npos ? std::string_view() : trimSpaces( s.substr( sp ) );
        // klog structured: the message is the leading quoted string `"Starting controller" controller="x"`
        if( s.front() == '"' )
        {
            const std::size_t q = s.find( '"', 1 );
            if( q != std::string_view::npos && q > 1 )
            {
                return s.substr( 1, q - 1 );
            }
            break;
        }
        if( !rest.empty() && ( isTimestampToken( word ) || isKlogSeverityToken( word ) ) )
        {
            s = rest;
            continue;
        }
        // LEVEL:logger.name:message (Python logging's default format), LEVEL: message, LEVEL message
        {
            const std::size_t colon = s.find( ':' );
            const std::string_view head = colon == std::string_view::npos ? word : s.substr( 0, std::min( colon, word.size() ) );
            if( isLevelWord( head ) )
            {
                std::string_view after = s.substr( head.size() );
                if( !after.empty() && after.front() == ':' )
                {
                    after.remove_prefix( 1 );
                    const std::size_t c2 = after.find( ':' );
                    if( c2 != std::string_view::npos && isNameToken( after.substr( 0, c2 ) ) && !trimSpaces( after.substr( c2 + 1 ) ).empty() )
                    {
                        after.remove_prefix( c2 + 1 );   // the logger name
                    }
                }
                if( !trimSpaces( after ).empty() )
                {
                    s = after;
                    continue;
                }
            }
        }
        // `name: message` / `ExcType: message` — a logger name (dotted) or an exception type, once
        if( word.size() >= 2 && word.back() == ':' && !rest.empty() )
        {
            const std::string_view name = word.substr( 0, word.size() - 1 );
            if( !strippedType && ( isExceptionTypeToken( name ) || ( isNameToken( name ) && name.find( '.' ) != std::string_view::npos ) ) )
            {
                strippedType = true;
                s = rest;
                continue;
            }
        }
        // klog's `file.go:123]` source tag
        if( !rest.empty() && word.size() >= 4 && word.back() == ']' && word.find( ':' ) != std::string_view::npos )
        {
            s = rest;
            continue;
        }
        // a pid / thread number token
        if( !rest.empty() && std::ranges::all_of( word, []( char c ) { return std::isdigit( static_cast<unsigned char>( c ) ) != 0; } ) )
        {
            s = rest;
            continue;
        }
        break;
    }
    return trimSpaces( s );
}

// ── fragments ────────────────────────────────────────────────────────────────────────────────────────────────────
// A byte is a HOLE byte when it sits in a run that looks like a filled placeholder: the inside of a quoted value, or a
// whitespace-delimited token (edge punctuation aside) carrying a digit, a path separator, '=' or '@'. Fragments are
// the maximal runs of non-hole bytes, trimmed of spaces and quote marks.
inline std::vector<char> holeMask( std::string_view m )
{
    std::vector<char> hole( m.size(), 0 );
    const auto n = std::ssize( m );
    // quoted values: an opening quote not preceded by a letter/digit, a closing one not followed by a letter/digit. A quote
    // kind whose search for a close ran to the end once has no close after any later opening either (its suffix is a
    // subset), so it is not searched again: each kind fails at most once, and the pass stays linear.
    bool noClose[3] = { false, false, false };   // ' " `
    for( std::ptrdiff_t i = 0; i < n; ++i )
    {
        const char q = m[ std::size_t( i ) ];
        if( ( q != '\'' && q != '"' && q != '`' ) || ( i > 0 && std::isalnum( static_cast<unsigned char>( m[ std::size_t( i - 1 ) ] ) ) ) ) { continue; }
        bool& exhausted = noClose[ q == '\'' ? 0 : q == '"' ? 1 : 2 ];
        if( exhausted ) { continue; }
        exhausted = true;
        for( std::ptrdiff_t j = i + 1; j < n; ++j )
        {
            if( m[ std::size_t( j ) ] == q && ( j + 1 == n || !std::isalnum( static_cast<unsigned char>( m[ std::size_t( j + 1 ) ] ) ) ) )
            {
                for( std::ptrdiff_t k = i + 1; k < j; ++k ) { hole[ std::size_t( k ) ] = 1; }
                i = j;
                exhausted = false;
                break;
            }
        }
    }
    // value-shaped tokens — split at spaces AND at brackets/quotes/commas, so `MiddlewareNotUsed('x42'):` keeps its
    // literal head and only `x42` is a hole
    static constexpr std::string_view kTokenBreak = "()[]{}<>,;'\"`";
    const auto isBreak = [ & ]( char c ) { return isSpaceByte( c ) || kTokenBreak.find( c ) != std::string_view::npos; };
    std::ptrdiff_t i = 0;
    while( i < n )
    {
        while( i < n && isBreak( m[ std::size_t( i ) ] ) ) { ++i; }
        std::ptrdiff_t j = i;
        while( j < n && !isBreak( m[ std::size_t( j ) ] ) ) { ++j; }
        std::ptrdiff_t a = i;
        std::ptrdiff_t b = j;
        static constexpr std::string_view kLead  = "([{<'\"`";
        static constexpr std::string_view kTrail = ")]}>'\"`.,:;!?";
        while( a < b && kLead.find( m[ std::size_t( a ) ] ) != std::string_view::npos )      { ++a; }
        while( b > a && kTrail.find( m[ std::size_t( b - 1 ) ] ) != std::string_view::npos ) { --b; }
        const std::string_view core = m.substr( std::size_t( a ), std::size_t( b - a ) );
        const bool valueShaped = std::ranges::any_of( core, []( char c ) { return std::isdigit( static_cast<unsigned char>( c ) ) || c == '/' || c == '\\'
                                                                                   || c == '=' || c == '@'; } );
        if( valueShaped )
        {
            for( std::ptrdiff_t k = a; k < b; ++k ) { hole[ std::size_t( k ) ] = 1; }
        }
        i = j;
    }
    return hole;
}

inline std::string_view trimFragment( std::string_view s ) noexcept
{
    static constexpr std::string_view kEdge = " \t'\"`";
    s.remove_prefix( std::min( s.find_first_not_of( kEdge ), s.size() ) );
    return namesplit::trimTrailing( s, kEdge );
}

// every fragment of the message (in order), each at least kMinFragmentBytes with kMinFragmentLetters letters
inline std::vector<std::string> messageFragments( std::string_view m )
{
    const std::vector<char> hole = holeMask( m );
    std::vector<std::string> out;
    std::size_t i = 0;
    while( i < m.size() )
    {
        while( i < m.size() && hole[i] ) { ++i; }
        std::size_t j = i;
        while( j < m.size() && !hole[j] ) { ++j; }
        const std::string_view f = trimFragment( m.substr( i, j - i ) );
        const auto letters = std::ranges::count_if( f, []( char c ) { return std::isalpha( static_cast<unsigned char>( c ) ) != 0; } );
        if( std::ssize( f ) >= kMinFragmentBytes && letters >= kMinFragmentLetters )
        {
            out.emplace_back( f );
        }
        i = j;
    }
    return out;
}

// a fragment less its last / first word: a fill with no value shape (`given: foo.`) stays glued to the literal text, so each
// end is also tried bare. Empty when what remains is below the fragment floor.
inline std::string fragmentWithoutEdgeWord( std::string_view f, bool dropLast )
{
    const std::size_t cut = dropLast ? f.find_last_of( ' ' ) : f.find_first_of( ' ' );
    if( cut == std::string_view::npos ) { return {}; }
    const std::string_view rest = trimFragment( dropLast ? f.substr( 0, cut ) : f.substr( cut + 1 ) );
    const auto letters = std::ranges::count_if( rest, []( char c ) { return std::isalpha( static_cast<unsigned char>( c ) ) != 0; } );
    return std::ssize( rest ) >= kMinFragmentBytes && letters >= kMinFragmentLetters ? std::string( rest ) : std::string();
}

// the longest K fragments (ties: earlier first) and each one's two edge-word trims: the patterns searched
inline std::vector<std::string> searchFragments( const std::vector<std::string>& all )
{
    std::vector<std::size_t> order( all.size() );
    for( std::size_t i = 0; i < order.size(); ++i ) { order[i] = i; }
    std::ranges::stable_sort( order, [ & ]( std::size_t a, std::size_t b ) { return all[a].size() > all[b].size(); } );
    std::vector<std::string> out;
    for( std::size_t k = 0; k < order.size() && std::ssize( out ) < kFragmentsPerLine; ++k )
    {
        if( std::ranges::find( out, all[ order[k] ] ) == out.end() )
        {
            out.push_back( all[ order[k] ] );
        }
    }
    const std::size_t picked = out.size();
    const auto add = [ & ]( std::string t )
    {
        if( !t.empty() && std::ranges::find( out, t ) == out.end() ) { out.push_back( std::move( t ) ); }
    };
    for( std::size_t k = 0; k < picked; ++k )
    {
        add( fragmentWithoutEdgeWord( out[k], /*dropLast=*/true ) );
        add( fragmentWithoutEdgeWord( out[k], /*dropLast=*/false ) );
        // a wrapped error `context: <cause>` — the cause has no value shape (`connection refused`), so the head up to
        // the last ": " (colon kept) and the tail after the first ": " are tried bare too
        const std::string f = out[k];   // a copy: add() grows `out`, and a view into out[k] would dangle (a short string lives inline)
        if( const std::size_t c = f.rfind( ": " ); c != std::string_view::npos ) { add( fragmentWithoutEdgeWord( std::string( f.substr( 0, c + 1 ) ) + " x", true ) ); }
        if( const std::size_t c = f.find( ": " ); c != std::string_view::npos )  { add( fragmentWithoutEdgeWord( "x " + std::string( f.substr( c + 2 ) ), false ) ); }
    }
    return out;
}

// ── the string literal around a fragment occurrence in a source line ─────────────────────────────────────────────
// A lexical scan of the line FROM ITS START: quotes open and close by parity (backslash escapes skipped), and a comment
// opener outside a string (`#` where hashComments, else `//` and `/*`) ends the scan, so comment text — an apostrophe in
// `# don't log …`, or text between two quoted words of a comment — is never a literal. The span holding [at, at+len)
// whole is returned; empty when the occurrence sits outside every string (code, a comment). The scan is per line: a line
// inside a multi-line string or block comment is read from its own start (a hit there anchors only if the line itself
// carries the quotes).
inline std::string_view enclosingLiteral( std::string_view line, std::size_t at, std::size_t len, bool hashComments ) noexcept
{
    std::size_t i = 0;
    const std::size_t n = line.size();
    while( i < n )
    {
        const char c = line[i];
        if( ( hashComments && c == '#' ) || ( !hashComments && c == '/' && i + 1 < n && ( line[i + 1] == '/' || line[i + 1] == '*' ) ) )
        {
            return {};   // the rest of the line is a comment
        }
        if( c == '"' || c == '\'' || c == '`' )
        {
            std::size_t j = i + 1;
            while( j < n && line[j] != c )
            {
                j += line[j] == '\\' ? 2 : 1;
            }
            if( j >= n )
            {
                return {};   // unterminated on this line: no span is proven
            }
            if( at > i && at + len <= j )
            {
                return line.substr( i + 1, j - i - 1 );
            }
            i = j + 1;
            continue;
        }
        ++i;
    }
    return {};
}

// the comment convention of a source path: `#` for Python/Ruby/shell/Perl/R/YAML/TOML/CMake, `//` + `/*` otherwise
inline bool usesHashComments( std::string_view path ) noexcept
{
    const std::size_t dot = path.rfind( '.' );
    const std::string_view ext = dot == std::string_view::npos ? std::string_view() : path.substr( dot + 1 );
    static constexpr std::string_view kHash[] = { "py", "pyi", "rb", "sh", "bash", "zsh", "pl", "pm", "r", "R", "yaml", "yml", "toml", "cmake", "txt" };
    return std::ranges::find( kHash, ext ) != std::end( kHash );
}

// ── format-string templates ──────────────────────────────────────────────────────────────────────────────────────
// The literal pieces between holes. Holes: printf/Python %-conversions (incl. %(name)s, %-5.2f, Go %v/%q/%w), `{…}`
// (str.format, f-strings, fmt/{fmt}, Rust), `${…}` and `#{…}`. `%%`, `{{`, `}}` are literal; simple backslash escapes
// (\' \" \\) are undone. A literal with no hole is one piece.
inline std::vector<std::string> templatePieces( std::string_view lit )
{
    std::vector<std::string> pieces( 1 );
    const auto n = lit.size();
    std::size_t i = 0;
    while( i < n )
    {
        const char c = lit[i];
        if( c == '\\' && i + 1 < n && ( lit[i + 1] == '\'' || lit[i + 1] == '"' || lit[i + 1] == '\\' || lit[i + 1] == '`' ) )
        {
            pieces.back() += lit[i + 1];
            i += 2;
            continue;
        }
        if( c == '\\' && i + 1 < n && ( lit[i + 1] == 'n' || lit[i + 1] == 'r' || lit[i + 1] == 't' ) )
        {
            pieces.back() += ' ';   // a line/tab escape: whitespace, trimmed at the template's ends
            i += 2;
            continue;
        }
        if( c == '%' && i + 1 < n )
        {
            if( lit[i + 1] == '%' ) { pieces.back() += '%'; i += 2; continue; }
            std::size_t k = i + 1;
            if( lit[k] == '(' )
            {
                const std::size_t close = lit.find( ')', k );
                if( close == std::string_view::npos ) { pieces.back() += c; ++i; continue; }
                k = close + 1;
            }
            while( k < n && std::string_view( "-+ #0" ).find( lit[k] ) != std::string_view::npos ) { ++k; }
            while( k < n && ( std::isdigit( static_cast<unsigned char>( lit[k] ) ) || lit[k] == '*' || lit[k] == '.' ) ) { ++k; }
            while( k < n && std::string_view( "hlLqjzt" ).find( lit[k] ) != std::string_view::npos ) { ++k; }
            if( k < n && std::string_view( "sdirfFgGeExXocuvqpTwbaA" ).find( lit[k] ) != std::string_view::npos )
            {
                pieces.emplace_back();
                i = k + 1;
                continue;
            }
            pieces.back() += c;
            ++i;
            continue;
        }
        if( c == '{' && i + 1 < n && lit[i + 1] == '{' ) { pieces.back() += '{'; i += 2; continue; }
        if( c == '}' && i + 1 < n && lit[i + 1] == '}' ) { pieces.back() += '}'; i += 2; continue; }
        if( ( c == '$' || c == '#' ) && i + 1 < n && lit[i + 1] == '{' ) { ++i; continue; }   // the '{' below opens the hole
        if( c == '{' )
        {
            const std::size_t close = lit.find( '}', i + 1 );
            if( close != std::string_view::npos )
            {
                pieces.emplace_back();
                i = close + 1;
                continue;
            }
        }
        pieces.back() += c;
        ++i;
    }
    return pieces;
}

// the template's literal byte count (its specificity)
inline int templateLiteralBytes( const std::vector<std::string>& pieces ) noexcept
{
    int total = 0;
    for( const std::string& p : pieces ) { total += int( p.size() ); }
    return total;
}

// does the template match the WHOLE message (each hole any run, possibly empty)?
inline bool templateMatchesWhole( const std::vector<std::string>& pieces, std::string_view m ) noexcept
{
    if( pieces.size() == 1 ) { return m == trimSpaces( pieces[0] ); }
    std::string_view first = pieces.front();
    std::string_view last  = pieces.back();
    first.remove_prefix( std::min( first.find_first_not_of( " \t\r\n" ), first.size() ) );
    last = namesplit::trimTrailing( last, " \t\r\n" );
    if( m.size() < first.size() + last.size() || !m.starts_with( first ) || !m.ends_with( last ) ) { return false; }
    std::string_view mid = m.substr( first.size(), m.size() - first.size() - last.size() );
    for( std::size_t k = 1; k + 1 < pieces.size(); ++k )
    {
        const std::size_t at = mid.find( pieces[k] );
        if( at == std::string_view::npos ) { return false; }
        mid.remove_prefix( at + pieces[k].size() );
    }
    return true;
}

// the source line carries an emitting call (a raise/throw, a logger, an error constructor) — a tie-breaker only
inline bool looksLikeEmitSite( std::string_view line ) noexcept
{
    static constexpr std::string_view kMarks[] = { "raise", "throw", "log", "Log", "LOG", "warn", "Warn", "WARN", "rror(", "rrorf(",
                                                   "panic", "Fatal", "fatal", "print", "Print", "abort", "critical", "xception(" };
    return std::ranges::any_of( kMarks, [ & ]( std::string_view k ) { return line.find( k ) != std::string_view::npos; } );
}

}   // namespace rw::tracelog
