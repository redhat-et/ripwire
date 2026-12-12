#pragma once

// symboldoc.h — the doc text of one definition, for --graph-query doc( SET, "RE" ): the comment right above it, read past
// the attribute and decorator lines between the two (Rust `#[derive( .. )]`, `@Component({ .. })` written over several lines,
// C# `[Serializable]`), and a leading docstring (Python). Which lines are attributes is LangFacts::decoratorForm, so no rule
// names a language here. docCommentBefore alone stops at the first attribute line (redhat-et/ripwire#1031); this reads past
// them for doc() only, so no other answer changes. doc() matches the WHOLE comment and the whole docstring: nothing is cut.
//
// A decorator run is proved by a forward lexer (decoratorRunValid): brackets inside '…', "…", `…` (state carried across lines,
// so an Angular `template:` literal is one string) and inside // and /* */ comments do not count. A run the lexer cannot close
// is not read past, and then the doc above it is not read (a miss, never a wrong match).

#include "model.h"
#include "langfacts.h"         // DecoratorForm, LangFacts::leadingDocstring, pythonDocstringQuote
#include "serialize.h"         // docCommentText, lineBreaksOf
#include "pathguard.h"         // OwnedFd, readAllFromFd — the non-blocking, regular-file-only read
#include "infra/depwatch.h"    // each read reported to the warm snapshot's dependency log, as docparse's whole-file reads are
#include "query.h"             // query::DocLookup — what doc() is handed for one node
#include "resolve.h"           // trimWs

#include <algorithm>
#include <climits>
#include <functional>
#include <memory>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{
namespace symboldocdetail
{

inline constexpr int kMaxDecoratorLines = 64;   // a decorator run longer than this is not read past (a miss)

// Does the trimmed line `t` open an attribute or decorator, in the language's own form?
inline bool opensDecorator( std::string_view t, DecoratorForm form ) noexcept
{
    switch( form )
    {
        case DecoratorForm::AtSigil:     return t.starts_with( '@' );
        case DecoratorForm::HashBracket: return t.starts_with( "#[" );
        case DecoratorForm::Bracket:     return t.starts_with( '[' );
        case DecoratorForm::CapsMacro:
        {
            const std::size_t paren = t.find( '(' );
            return paren != std::string_view::npos && paren > 0
                && std::all_of( t.begin(), t.begin() + std::ptrdiff_t( paren ), []( char c ) { return ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ) || c == '_'; } );
        }
        case DecoratorForm::None:        return false;
    }
    return false;
}

// The line starts of one file: line i is [starts[i], starts[i+1] - 1), the last one runs to the end. Built once per file, so a
// symbol's line is a binary search, not a scan back over a long (minified) line that many symbols share.
inline std::vector<std::uint32_t> lineStartsOf( std::string_view src )
{
    std::vector<std::uint32_t> starts = lineBreaksOf( src );   // serialize.h: each '\n' — a line starts one past it
    for( std::uint32_t& at : starts )
    {
        ++at;
    }
    starts.insert( starts.begin(), 0 );
    return starts;
}

inline std::uint32_t lineOf( const std::vector<std::uint32_t>& starts, std::size_t at ) noexcept
{
    return std::uint32_t( std::upper_bound( starts.begin(), starts.end(), std::uint32_t( at ) ) - starts.begin() - 1 );
}

inline std::string_view lineText( std::string_view src, const std::vector<std::uint32_t>& starts, std::uint32_t line ) noexcept
{
    const std::size_t from = starts[ line ];
    const std::size_t to   = line + 1 < starts.size() ? starts[ line + 1 ] - 1 : src.size();
    return src.substr( from, to - from );
}

// The lexer state decoratorRunValid carries from byte to byte (and across lines): bracket depth outside strings and comments.
struct RunLexer
{
    int  depth   = 0;
    char quote   = 0;       // the open string's delimiter; 0 outside one
    bool triple  = false;   // a Python """ / ''' string, closed only by the same three
    bool block   = false;   // inside /* … */
    bool broken  = false;   // a closing bracket with nothing open

    // One byte at `i`; returns how many bytes it consumed.
    std::size_t step( std::string_view s, std::size_t i ) noexcept
    {
        const char c    = s[ i ];
        const auto next = [ & ]( std::size_t k ) { return i + k < s.size() ? s[ i + k ] : '\0'; };
        if( block )
        {
            block = !( c == '*' && next( 1 ) == '/' );
            return block ? 1 : 2;
        }
        if( quote != 0 )
        {
            if( c == '\\' )
            {
                return 2;   // an escaped byte never closes the string
            }
            if( c == '\n' && !triple && quote != '`' )
            {
                quote = 0;  // '…' and "…" end at the line's end: an unclosed one (a Rust lifetime) costs one line, not the run
                return 1;
            }
            if( c == quote && ( !triple || ( next( 1 ) == quote && next( 2 ) == quote ) ) )
            {
                const std::size_t width = triple ? 3 : 1;
                quote  = 0;
                triple = false;
                return width;
            }
            return 1;
        }
        if( c == '/' && next( 1 ) == '/' )
        {
            const std::size_t eol = s.find( '\n', i );
            return ( eol == std::string_view::npos ? s.size() : eol ) - i;
        }
        if( c == '/' && next( 1 ) == '*' )
        {
            block = true;
            return 2;
        }
        if( c == '"' || c == '\'' || c == '`' )
        {
            quote  = c;
            triple = c != '`' && next( 1 ) == c && next( 2 ) == c;
            return triple ? 3 : 1;
        }
        if( c == '(' || c == '[' || c == '{' )
        {
            ++depth;
        }
        else if( c == ')' || c == ']' || c == '}' )
        {
            broken = broken || depth == 0;
            --depth;
        }
        return 1;
    }

    bool atRest() const noexcept { return depth == 0 && quote == 0 && !block; }
};

// Is [lines first .. last) a run of complete decorators? Every line that starts at rest (no bracket, string or comment open)
// must open a decorator — a blank line, a comment or code there ends the run — and the run must be at rest after its last
// line. Lines inside an open decorator (blank ones included) are its arguments.
inline bool decoratorRunValid( std::string_view src, const std::vector<std::uint32_t>& starts, std::uint32_t first, std::uint32_t last,
                               DecoratorForm form ) noexcept
{
    RunLexer lex;
    for( std::uint32_t line = first; line < last; ++line )
    {
        if( lex.atRest() && !opensDecorator( trimWs( lineText( src, starts, line ) ), form ) )
        {
            return false;
        }
        const std::size_t from = starts[ line ];
        const std::size_t to   = starts[ line + 1 ];   // line < last <= the def's line, so line + 1 exists; includes the '\n'
        for( std::size_t i = from; i < to && !lex.broken; )
        {
            i += lex.step( src.substr( 0, to ), i );
        }
        if( lex.broken )
        {
            return false;
        }
    }
    return lex.atRest();
}

}   // namespace symboldocdetail

// The first line of the run of attribute and decorator lines directly above `defLine`; `defLine` itself when there is none.
// Walks up at most kMaxDecoratorLines lines and keeps the highest line from which decoratorRunValid proves a run down to the def.
inline std::uint32_t decoratorRunStart( std::string_view src, const std::vector<std::uint32_t>& starts, std::uint32_t defLine, DecoratorForm form ) noexcept
{
    using namespace symboldocdetail;
    std::uint32_t top = defLine;
    if( form == DecoratorForm::None )
    {
        return top;
    }
    for( std::uint32_t line = defLine; line > 0 && defLine - line < std::uint32_t( kMaxDecoratorLines ); )
    {
        --line;
        if( opensDecorator( trimWs( lineText( src, starts, line ) ), form ) && decoratorRunValid( src, starts, line, defLine, form ) )
        {
            top = line;
        }
    }
    return top;
}

namespace symboldocdetail
{

// The first unescaped `quote` in `rest` at or after `from` (an odd run of backslashes before it escapes it); npos when none.
inline std::size_t closingQuote( std::string_view rest, std::size_t from, std::string_view quote ) noexcept
{
    for( std::size_t close = rest.find( quote, from ); close != std::string_view::npos; close = rest.find( quote, close + 1 ) )
    {
        std::size_t slashes = 0;
        while( close - slashes > from && rest[ close - slashes - 1 ] == '\\' )
        {
            ++slashes;
        }
        if( slashes % 2 == 0 )
        {
            return close;
        }
    }
    return std::string_view::npos;
}

// Does the statement end at `after` — only blanks, then a line end, a # comment, a ; or the end of the body?
inline bool statementEndsAt( std::string_view rest, std::size_t after ) noexcept
{
    after = rest.find_first_not_of( " \t", after );
    return after == std::string_view::npos || rest[ after ] == '\n' || rest[ after ] == '\r' || rest[ after ] == '#' || rest[ after ] == ';';
}

}   // namespace symboldocdetail

// A leading docstring (LangFacts::leadingDocstring): a plain or raw string literal that is the whole first statement of the body.
// "" when there is none — and when the first statement is an f-string or the literal is only the start of an expression
// ("…".join( x )), since neither is a docstring. The text is the whole literal, unescaped only by flattening whitespace.
inline std::string leadingDocstringOf( std::string_view src, const Symbol& s )
{
    if( !langFacts( s.lang ).leadingDocstring || s.sigEndByte >= s.endByte || s.endByte > src.size() )
    {
        return {};
    }
    const std::size_t      p     = std::min( src.find_first_not_of( " \t\r\n:", s.sigEndByte ), std::size_t( s.endByte ) );
    const std::string_view rest  = src.substr( p, s.endByte - p );
    const std::string_view quote = pythonDocstringQuote( rest );
    const std::size_t      open  = quote.empty() ? std::string_view::npos : rest.find( quote );
    if( open == std::string_view::npos || rest.substr( 0, open ).find_first_of( "fF" ) != std::string_view::npos )
    {
        return {};   // no literal, or an f-string — evaluated, never a docstring
    }
    const std::size_t from  = open + quote.size();
    const std::size_t close = symboldocdetail::closingQuote( rest, from, quote );
    if( close == std::string_view::npos || ( quote.size() == 1 && rest.substr( from, close - from ).find( '\n' ) != std::string_view::npos )
        || !symboldocdetail::statementEndsAt( rest, close + quote.size() ) )
    {
        return {};   // unclosed, a one-quote literal across lines, or the start of a larger expression
    }
    std::string doc( rest.substr( from, close - from ) );
    std::replace_if( doc.begin(), doc.end(), []( char c ) { return c == '\n' || c == '\r' || c == '\t'; }, ' ' );
    return doc;
}

// The comment doc() reads for a definition on `defLine`: the comment above that line, or — when there is none — above the
// decorator run that sits between them. Whole, never cut. Depends on the line only, so every symbol on one line shares it.
inline std::string docCommentAboveLine( const std::string& src, const std::vector<std::uint32_t>& starts, std::uint32_t defLine, DecoratorForm form )
{
    std::string doc = docCommentText( src, starts[ defLine ], SIZE_MAX, INT_MAX );
    if( doc.empty() )
    {
        const std::uint32_t top = decoratorRunStart( src, starts, defLine, form );
        if( top < defLine )
        {
            doc = docCommentText( src, starts[ top ], SIZE_MAX, INT_MAX );
        }
    }
    return doc;
}

// Reads each file once, for every doc() a query asks. A file that cannot serve doc text — unreadable, not a regular file, over
// --max-file-size, or no longer the size the index parsed — gives a refusal naming why, and the query fails on it.
class SymbolDocReader
{
public:
    SymbolDocReader( const IngestResult& ing, std::uint64_t maxFileBytes )
        : m_ing( ing ), m_maxFileBytes( maxFileBytes ), m_files( ing.files.size() ) {}

    query::DocLookup of( NodeId id )
    {
        if( id >= m_ing.symbols.size() || m_ing.symbols[ id ].fileId >= m_ing.files.size() )
        {
            return {};
        }
        const Symbol& s    = m_ing.symbols[ id ];
        FileDocs&     file = m_files[ s.fileId ];
        if( !file.loaded )
        {
            load( s.fileId, file );
        }
        if( !file.refusal.empty() )
        {
            return { {}, file.refusal };
        }
        if( s.endByte > file.bytes.size() || s.sigStartByte > s.endByte )
        {
            return { {}, "it changed since it was indexed (a definition now lies past its end)" };
        }
        const std::uint32_t line = symboldocdetail::lineOf( file.starts, s.sigStartByte );
        auto                hit  = file.commentOfLine.find( line );
        if( hit == file.commentOfLine.end() )
        {
            hit = file.commentOfLine.emplace( line, docCommentAboveLine( file.bytes, file.starts, line, langFacts( s.lang ).decoratorForm ) ).first;
        }
        std::string doc       = hit->second;
        const std::string ds  = leadingDocstringOf( file.bytes, s );
        if( !ds.empty() )
        {
            doc += doc.empty() ? ds : " " + ds;
        }
        return { std::move( doc ), {} };
    }

private:
    struct FileDocs
    {
        bool                                    loaded = false;
        std::string                             refusal;   // why this file cannot serve doc text; "" when it can
        std::string                             bytes;
        std::vector<std::uint32_t>              starts;
        HashMap<std::uint32_t, std::string>     commentOfLine;
    };

    // Open without blocking (a FIFO at the name answers instead of waiting for a writer), take only a regular file, refuse one
    // over --max-file-size before reading it, and check the size against the one the index parsed (FileHealth::fileBytes, when
    // measured): offsets from the index are only meaningful in the bytes it read. A same-size edit is not detected.
    void load( std::uint32_t fileId, FileDocs& file )
    {
        file.loaded            = true;
        const std::string path = diskPath( m_ing, fileId );
        pathguard::OwnedFd fd( os::open( path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC ) );
        os::stat_t         st{};
        if( !fd.valid() || os::fstat( fd.get(), &st ) != 0 )
        {
            file.refusal = "it could not be opened";
        }
        else if( !S_ISREG( st.st_mode ) )
        {
            file.refusal = "it is no longer a regular file";
        }
        else if( std::uint64_t( st.st_size ) > m_maxFileBytes || !pathguard::readAllFromFd( fd.get(), file.bytes, m_maxFileBytes ) )
        {
            file.refusal = std::uint64_t( st.st_size ) > m_maxFileBytes ? "it is now larger than --max-file-size" : "it could not be read";
        }
        else if( const std::uint32_t parsed = fileId < m_ing.fileHealth.size() ? m_ing.fileHealth[ fileId ].fileBytes : 0;
                 parsed != 0 && parsed != file.bytes.size() )
        {
            file.refusal = "it changed since it was indexed (its size differs)";
        }
        depwatch::note( depwatch::Seam::WholeFile, path, file.refusal.empty() ? &file.bytes : nullptr );
        if( !file.refusal.empty() )
        {
            file.bytes.clear();
            return;
        }
        file.starts = symboldocdetail::lineStartsOf( file.bytes );
    }

    const IngestResult&   m_ing;
    std::uint64_t         m_maxFileBytes;
    std::vector<FileDocs> m_files;
};

// The doc() lookup --graph-query hands its Eval: one reader shared by every call of the query (std::function must copy).
inline std::function<query::DocLookup( NodeId )> docTextLookup( const IngestResult& ing, std::uint64_t maxFileBytes )
{
    auto reader = std::make_shared<SymbolDocReader>( ing, maxFileBytes );
    return [ reader ]( NodeId id ) { return reader->of( id ); };
}

}   // namespace rw
