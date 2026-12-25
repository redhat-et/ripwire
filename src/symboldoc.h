#pragma once

// symboldoc.h — the doc text of one definition, for --graph-query doc( SET, "RE" ): the doc comment every answer shows
// (serialize.h symbolDocReadVia: the comment right above it, read past the attribute and decorator lines between the two by
// decoratorrun.h, the one reader of them), taken whole instead of capped, and a leading docstring (Python). doc() matches the
// WHOLE comment and the whole docstring: nothing is cut. A document's sections (SymKind::Section: headings, keys, schema
// columns) and every symbol of a file read through its extracted text (IngestResult::docText: a notebook, a page, a CSV)
// have no doc comment, so they have no doc text: their offsets are not offsets in the file's bytes.

#include "model.h"
#include "langfacts.h"         // LangFacts::leadingDocstring, pythonDocstringQuote
#include "serialize.h"         // symbolDocReadVia, docCommentText, lineBreaksOf
#include "pathguard.h"         // OwnedFd, readAllFromFd — the non-blocking, regular-file-only read
#include "infra/depwatch.h"    // each read reported to the warm snapshot's dependency log, as docparse's whole-file reads are
#include "infra/sortutil.h"    // rw::sortutil::upperBound — a symbol's line in the line-start table
#include "query.h"             // query::DocLookup — what doc() is handed for one node
#include "infra/strkern.h"   // kTrim* — the whitespace skips and trims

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
    return std::uint32_t( rw::sortutil::upperBound( starts.begin(), starts.end(), std::uint32_t( at ) ) - starts.begin() - 1 );
}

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
    after = strkern::kTrimBlank.firstNot( rest, after );
    return after == std::string_view::npos || rest[ after ] == '\n' || rest[ after ] == '\r' || rest[ after ] == '#' || rest[ after ] == ';';
}

}   // namespace symboldocdetail

// The whole doc comment above `defStart`, flattened and never cut: docCommentText with no cap, the comment reader doc() hands
// symbolDocReadVia.
inline std::string docCommentWhole( const std::string& src, std::size_t defStart )
{
    return docCommentText( src, defStart, SIZE_MAX, INT_MAX );
}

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
    if( open == std::string_view::npos || rest.substr( 0, open ).find_first_of( "fFbB" ) != std::string_view::npos )
    {
        return {};   // no literal, an f-string (evaluated) or a bytes literal: never a docstring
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
        const Symbol& s = m_ing.symbols[ id ];
        if( s.kind == SymKind::Section || m_ing.docText.contains( s.fileId ) )
        {
            return {};   // a heading, a key or a column, or a symbol of extracted text: no doc comment, and nothing to read
        }
        FileDocs& file = m_files[ s.fileId ];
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
            // the comment depends on the definition's line only (symbolDocRead backs up to its start), so every symbol on one
            // line shares it, and a long line many symbols share is read once
            hit = file.commentOfLine.emplace( line, symbolDocReadVia( file.bytes, s, &docCommentWhole ).text ).first;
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
