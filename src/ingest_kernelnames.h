// GPU-STRING-BIND, ingest side (kernelnames.h has the contract and the reader; gate test/gpustringbindcheck.sh): the records
// that let a host STRING name a GPU kernel. A TEXT scan, not a tree walk, on purpose: the shader lines that export a name
// (`template [[host_name("kernel_norm_f32")]] kernel kernel_norm_t kernel_norm_impl<float>;`) sit inside ERROR nodes under the
// C++ grammar (audit r1204 MEDIUM-5: 3,332 ERROR nodes in llama.cpp's .metal files) and the macro forms are preprocessor text
// the tree never holds. The scan reads tokens: identifiers, string literals, punctuation; comments and character literals skipped.
//
// What it records (kernelnames.h record kinds), each a RefRole::Pattern RawRef that no call loop, use count or rank reads:
//   ka  `host_name( "X" )` … impl            (the last identifier before `<` `(` `;` `{`; `decltype( … )` and `[[ … ]]` skipped)
//   km  `#define M( name, func, … )` whose body is `host_name( name )` … func          (first and second parameter only)
//   kb  `M( "lit" #x, impl, …` — a name argument with a stringized hole, then an identifier (counts when M is a km)
//   kd  `kernel void K(` / `[[kernel]] void K(`
//   ks  a string literal that is wholly an identifier template with a printf hole and a prefix of kKernelNameMinLiteral
//       (with the identifier literals its function body wrote in value positions before it: what may fill a hole)
//   ke  a string literal that is wholly an identifier of kKernelNameMinLiteral characters with an underscore, in a value
//       position (after `(` `,` `:` `?` `=` `@` or `return`)
// A log message, a format with other text, `"%s"` alone, and a name with no underscore record nothing.
#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "kernelnames.h"

namespace rw
{

class KernelNameScan
{
public:
    KernelNameScan( Lang lang, std::uint32_t fileId, std::string_view src, std::vector<RawRef>& out ) : m_lang( lang ), m_fileId( fileId ), m_src( src ), m_out( out ) {}

    void run()
    {
        int         kernelState = 0;   // kd: 1 after `kernel`, 2 after `void`, 3 after the name
        std::string kernelName;
        std::uint32_t kernelAt = 0, kernelLine = 0;
        Tok         prev;              // the token before `t`
        for( Tok t = next(); t.kind != Kind::End; prev = t, t = next() )
        {
            if( m_newline )
            {
                m_newline = false;
                m_defName.clear();
                m_defParams.clear();
            }
            // kd: `kernel` [ `]` `]` ] `void` NAME `(`
            if( t.kind == Kind::Ident && t.text == "kernel" )
            {
                kernelState = 1;
            }
            else if( kernelState == 1 && t.kind == Kind::Punct && t.text == "]" )
            {
                kernelState = 1;   // the `]]` that closes `[[kernel]]`
            }
            else if( kernelState == 1 && t.kind == Kind::Ident && t.text == "void" )
            {
                kernelState = 2;
            }
            else if( kernelState == 2 && t.kind == Kind::Ident )
            {
                kernelState = 3;
                kernelName  = std::string( t.text );
                kernelAt    = t.at;
                kernelLine  = t.line;
            }
            else
            {
                if( kernelState == 3 && t.kind == Kind::Punct && t.text == "(" )
                {
                    emit( kKernelExportSelf, kernelAt, kernelLine, kernelName, {}, {}, {} );
                }
                kernelState = 0;
            }

            // the function body a host site sits in (hole-fill literals are per body): a `{` after `)` opens one, its `}` ends it
            if( t.kind == Kind::Punct && t.text == "{" )
            {
                if( m_fnDepth < 0 && prev.kind == Kind::Punct && prev.text == ")" )
                {
                    m_fnDepth  = m_depth;
                    m_fillsCut = false;
                    m_fills.clear();
                }
                ++m_depth;
            }
            else if( t.kind == Kind::Punct && t.text == "}" )
            {
                m_depth = std::max( m_depth - 1, 0 );
                if( m_depth <= m_fnDepth )
                {
                    m_fnDepth = -1;
                    m_fills.clear();
                }
            }
            if( t.kind == Kind::Punct && t.text == "#" && prev.kind != Kind::Str )
            {
                readDefine();
                continue;
            }
            if( t.kind == Kind::Ident && peekIs( '(' ) )
            {
                const Mark mark = here();
                next();   // the `(`
                if( t.text == "host_name" )
                {
                    exportAt( t );
                    continue;
                }
                if( macroUseAt( t ) )
                {
                    continue;
                }
                rewind( mark );
                continue;
            }
            if( t.kind == Kind::Str )
            {
                hostSite( t, prev );
            }
        }
    }

private:
    enum class Kind : std::uint8_t { End, Ident, Str, Punct };
    struct Tok
    {
        Kind             kind = Kind::End;
        std::uint32_t    at   = 0;
        std::uint32_t    line = 0;
        std::string_view text;   // Str: the content between the quotes
    };
    struct Mark
    {
        std::size_t   pos;
        std::uint32_t line;
        bool          newline;
    };
    // A name argument: string literals and stringized parameters, up to its `,` or `)` (not consumed).
    struct NameArg
    {
        bool        ok   = false;
        bool        hole = false;    // a `#param` piece sits between prefix and suffix
        std::string prefix, suffix;
        std::string bare;            // the argument is one bare identifier (a macro parameter)
    };

    Mark here() const noexcept { return Mark{ m_pos, m_line, m_newline }; }
    void rewind( const Mark& m ) noexcept
    {
        m_pos     = m.pos;
        m_line    = m.line;
        m_newline = m.newline;
    }
    static bool identStart( char c ) noexcept { return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || c == '_'; }

    // Skip blanks and comments; an unescaped line end sets m_newline (a #define ends there).
    void skipBlank()
    {
        while( m_pos < m_src.size() )
        {
            const char c = m_src[ m_pos ];
            if( c == '\n' )
            {
                ++m_line;
                ++m_pos;
                m_newline = true;
            }
            else if( c == ' ' || c == '\t' || c == '\r' || c == '\f' || c == '\v' )
            {
                ++m_pos;
            }
            else if( c == '\\' && m_pos + 1 < m_src.size() && ( m_src[ m_pos + 1 ] == '\n' || m_src[ m_pos + 1 ] == '\r' ) )
            {
                m_pos += m_src[ m_pos + 1 ] == '\r' && m_pos + 2 < m_src.size() && m_src[ m_pos + 2 ] == '\n' ? std::size_t( 3 ) : std::size_t( 2 );   // a continued line
                ++m_line;
            }
            else if( c == '/' && m_pos + 1 < m_src.size() && m_src[ m_pos + 1 ] == '/' )
            {
                while( m_pos < m_src.size() && m_src[ m_pos ] != '\n' )
                {
                    ++m_pos;
                }
            }
            else if( c == '/' && m_pos + 1 < m_src.size() && m_src[ m_pos + 1 ] == '*' )
            {
                m_pos += 2;
                while( m_pos < m_src.size() && !( m_src[ m_pos ] == '*' && m_pos + 1 < m_src.size() && m_src[ m_pos + 1 ] == '/' ) )
                {
                    m_line += m_src[ m_pos ] == '\n' ? 1u : 0u;
                    ++m_pos;
                }
                m_pos = std::min( m_pos + 2, m_src.size() );
            }
            else
            {
                return;
            }
        }
    }
    bool peekIs( char c )
    {
        const Mark m = here();
        skipBlank();
        const bool hit = m_pos < m_src.size() && m_src[ m_pos ] == c;
        rewind( m );
        return hit;
    }
    // A quoted run starting at the opening quote: m_pos ends one past the closing quote (or at the line end of an unterminated one).
    std::string_view quoted( char q )
    {
        const std::size_t from = ++m_pos;
        while( m_pos < m_src.size() && m_src[ m_pos ] != q && m_src[ m_pos ] != '\n' )
        {
            m_pos += m_src[ m_pos ] == '\\' && m_pos + 1 < m_src.size() ? std::size_t( 2 ) : std::size_t( 1 );
        }
        m_pos = std::min( m_pos, m_src.size() );
        const std::string_view body = m_src.substr( from, m_pos - from );
        if( m_pos < m_src.size() && m_src[ m_pos ] == q )
        {
            ++m_pos;
        }
        return body;
    }
    Tok next()
    {
        skipBlank();
        Tok t;
        if( m_pos >= m_src.size() )
        {
            return t;
        }
        t.at   = std::uint32_t( m_pos );
        t.line = m_line;
        const char c = m_src[ m_pos ];
        if( identStart( c ) )
        {
            const std::size_t from = m_pos;
            while( m_pos < m_src.size() && kernelNameIdentChar( m_src[ m_pos ] ) )
            {
                ++m_pos;
            }
            t.kind = Kind::Ident;
            t.text = m_src.substr( from, m_pos - from );
            // a raw string R"tag( … )tag": skipped whole, never a name
            if( m_pos < m_src.size() && m_src[ m_pos ] == '"' && !t.text.empty() && t.text.back() == 'R' )
            {
                const std::size_t open = m_src.find( '(', m_pos );
                if( open != std::string_view::npos && open - m_pos <= 17 )
                {
                    const std::string close = ")" + std::string( m_src.substr( m_pos + 1, open - m_pos - 1 ) ) + "\"";
                    const std::size_t end   = m_src.find( close, open );
                    const std::size_t stop  = end == std::string_view::npos ? m_src.size() : end + close.size();
                    m_line += std::uint32_t( std::ranges::count( m_src.substr( m_pos, stop - m_pos ), '\n' ) );
                    m_pos = stop;
                }
            }
            return t;
        }
        if( c >= '0' && c <= '9' )
        {
            // a number, digit separators included (1'000): one opaque punctuation token
            while( m_pos < m_src.size() && ( kernelNameIdentChar( m_src[ m_pos ] ) || m_src[ m_pos ] == '.' || m_src[ m_pos ] == '\'' ) )
            {
                ++m_pos;
            }
            t.kind = Kind::Punct;
            t.text = m_src.substr( t.at, 1 );
            return t;
        }
        if( c == '"' )
        {
            t.kind = Kind::Str;
            t.text = quoted( '"' );
            return t;
        }
        if( c == '\'' )
        {
            quoted( '\'' );
            t.kind = Kind::Punct;
            t.text = m_src.substr( t.at, 1 );
            return t;
        }
        ++m_pos;
        t.kind = Kind::Punct;
        t.text = m_src.substr( t.at, 1 );
        return t;
    }

    // After `#`: a `define NAME( p0, p1, …` opens a macro whose parameters the export forms read; any other directive is skipped
    // token by token like code (an #include's quoted path is no identifier, so it records nothing).
    void readDefine()
    {
        const Mark m = here();
        const Tok  d = next();
        if( d.kind != Kind::Ident || d.text != "define" || m_newline )
        {
            rewind( m );
            return;
        }
        const Tok name = next();
        if( name.kind != Kind::Ident || m_newline || m_pos >= m_src.size() || m_src[ m_pos ] != '(' )
        {
            return;   // an object-like macro: nothing to read
        }
        next();   // the `(`
        m_defName = std::string( name.text );
        m_defParams.clear();
        for( Tok p = next(); p.kind != Kind::End && !m_newline; p = next() )
        {
            if( p.kind == Kind::Ident )
            {
                m_defParams.emplace_back( p.text );
            }
            else if( p.text == ")" )
            {
                break;
            }
        }
    }

    NameArg nameArg()
    {
        NameArg a;
        a.ok = true;
        bool any = false;
        for( int guard = 0; guard < 16; ++guard )
        {
            const Mark m = here();
            const Tok  t = next();
            if( t.kind == Kind::Punct && ( t.text == "," || t.text == ")" ) )
            {
                rewind( m );
                a.ok = a.ok && any;
                return a;
            }
            if( t.kind == Kind::Str )
            {
                ( a.hole ? a.suffix : a.prefix ) += std::string( t.text );
            }
            else if( t.kind == Kind::Punct && t.text == "#" )
            {
                const Tok p = next();
                if( p.kind != Kind::Ident )
                {
                    a.ok = false;
                    return a;
                }
                a.hole = true;
                a.suffix.clear();   // a later hole: only what follows the LAST one is the suffix
            }
            else if( t.kind == Kind::Ident && !any )
            {
                a.bare = std::string( t.text );
            }
            else
            {
                a.ok = false;
                return a;
            }
            any = true;
        }
        a.ok = false;
        return a;
    }
    static bool identOnly( std::string_view s ) noexcept { return std::ranges::all_of( s, kernelNameIdentChar ); }

    // `host_name(` just read: the name argument, then the implementing name the declaration that follows instantiates.
    void exportAt( const Tok& at )
    {
        const NameArg a = nameArg();
        if( !a.ok )
        {
            return;
        }
        std::string impl;
        int         depth = 0;   // inside `decltype( … )` / `[[ … ]]`
        Tok         last;
        for( int guard = 0; guard < 64; ++guard )
        {
            const Mark m = here();
            const Tok  t = next();
            if( t.kind == Kind::End || ( m_newline && !m_defName.empty() ) )
            {
                rewind( m );
                break;
            }
            if( t.kind == Kind::Punct && ( t.text == "(" || t.text == "[" ) && ( t.text == "[" || last.text == "decltype" ) )
            {
                ++depth;
            }
            else if( t.kind == Kind::Punct && ( t.text == ")" || t.text == "]" ) )
            {
                depth = std::max( depth - 1, 0 );
            }
            else if( depth == 0 && t.kind == Kind::Ident )
            {
                if( t.text != "decltype" )
                {
                    impl = std::string( t.text );
                }
            }
            else if( depth == 0 && t.kind == Kind::Punct && ( t.text == "<" || t.text == "(" || t.text == ";" || t.text == "{" ) )
            {
                break;
            }
            last = t;
        }
        if( impl.empty() )
        {
            return;
        }
        if( !a.bare.empty() )
        {
            // `host_name( name )` in `#define M( name, func, … )` instantiating `func`: M exports its first argument for its second
            if( m_defParams.size() >= 2 && a.bare == m_defParams[0] && impl == m_defParams[1] )
            {
                emit( kKernelExportMacroDef, at.at, at.line, m_defName, {}, {}, {} );
            }
            return;
        }
        if( !identOnly( a.prefix ) || !identOnly( a.suffix ) || ( a.prefix.empty() && a.suffix.empty() )
            || std::ranges::find( m_defParams, impl ) != m_defParams.end() )
        {
            return;
        }
        emit( kKernelExportAlias, at.at, at.line, a.hole ? a.prefix + "*" + a.suffix : a.prefix, impl, {}, {} );
    }
    // `M(` just read: `"lit" #x, impl` then `,` or `)`. False (nothing consumed that matters: the caller rewinds) otherwise.
    bool macroUseAt( const Tok& macro )
    {
        const Mark m = here();
        const Tok  first = next();
        rewind( m );
        if( first.kind != Kind::Str )
        {
            return false;
        }
        const NameArg a = nameArg();
        if( !a.ok || !a.hole || a.prefix.size() < 2 || !identOnly( a.prefix ) || !identOnly( a.suffix ) )
        {
            return false;
        }
        const Tok comma = next();
        const Tok impl  = next();
        const Tok after = next();
        if( comma.text != "," || impl.kind != Kind::Ident || after.kind != Kind::Punct || ( after.text != "," && after.text != ")" ) )
        {
            return false;
        }
        emit( kKernelExportMacroUse, macro.at, macro.line, a.prefix + "*" + a.suffix, impl.text, {}, macro.text );
        return true;
    }
    // A string literal in code: a host site when it is wholly an identifier template or a whole identifier in a value position.
    void hostSite( const Tok& s, const Tok& prev )
    {
        const std::string_view c = s.text;
        const bool value = ( prev.kind == Kind::Punct && ( prev.text == "(" || prev.text == "," || prev.text == ":" || prev.text == "?" || prev.text == "=" || prev.text == "@" ) )
                        || ( prev.kind == Kind::Ident && prev.text == "return" );
        // a hole-fill candidate: an identifier literal in a value position of this function body (`op_str = "add_id"`). Past the
        // cap the list is dropped whole: a partial list would call a true fill absent
        if( value && m_fnDepth >= 0 && !c.empty() && c.size() <= kFillMaxChars && identOnly( c ) && !m_fillsCut )
        {
            if( std::ranges::find( m_fills, c ) == m_fills.end() )
            {
                m_fills.emplace_back( c );
                m_fillsCut = m_fills.size() > kFillMaxCount;
            }
        }
        if( c.size() < kKernelNameMinLiteral || !kernelNameIdentChar( c.front() ) )
        {
            return;
        }
        if( c.find( '%' ) != std::string_view::npos )
        {
            const std::vector<std::string_view> segs = kernelNameSegments( c );
            if( segs.size() >= 2 && segs.front().size() >= kKernelNameMinLiteral )
            {
                std::string fills;
                for( std::size_t i = 0; i < m_fills.size() && !m_fillsCut; ++i )
                {
                    fills += ( i == 0 ? "" : "," ) + m_fills[i];
                }
                emit( kKernelSiteTemplate, s.at, s.line, c, segs.front(), segs.back(), fills );
            }
            return;
        }
        if( value && identOnly( c ) && c.find( '_' ) != std::string_view::npos )
        {
            emit( kKernelSiteExact, s.at, s.line, c, c, {}, {} );   // fieldName = the literal: the --callees next= scan reads it
        }
    }
    void emit( std::string_view kind, std::uint32_t at, std::uint32_t line, std::string_view name, std::string_view field, std::string_view rel, std::string_view recv )
    {
        RawRef r;
        r.fileId    = m_fileId;
        r.startByte = at;
        r.line      = line;
        r.lang      = m_lang;
        r.role      = RefRole::Pattern;
        r.qualifier = std::string( kind );
        r.setFieldName( std::string( field ) );
        r.setComposeRel( std::string( rel ) );
        r.name      = std::string( name );
        r.recvVar   = std::string( recv );
        m_out.push_back( std::move( r ) );
    }

    Lang                     m_lang;
    std::uint32_t            m_fileId;
    std::string_view         m_src;
    std::vector<RawRef>&     m_out;
    std::size_t              m_pos     = 0;
    std::uint32_t            m_line    = 1;
    bool                     m_newline = false;   // an unescaped line end was crossed since run() last looked
    static constexpr std::size_t kFillMaxChars = 48;    // a hole-fill literal longer than this is no name piece
    static constexpr std::size_t kFillMaxCount = 128;   // literals per function body; past it the body's list is dropped (m_fillsCut)
    int                      m_depth    = 0;      // brace depth
    int                      m_fnDepth  = -1;     // the depth the current function body opened at; -1 outside one
    std::vector<std::string> m_fills;             // the current body's identifier literals in value positions, first-seen order
    bool                     m_fillsCut = false;  // the current body passed kFillMaxCount
    std::string              m_defName;           // the function-like macro whose body is being read ("" outside one)
    std::vector<std::string> m_defParams;
};

// The file gate (review G1-1): the scan reads only a file whose text can hold GPU string dispatch — a shader export
// (`host_name`, a `kernel` function) or a host that says Metal (`metal` / `Metal` / `MTL`, in an include path, a type or a
// comment). Every other C-family file records nothing and costs one substring search per marker; a host that never
// mentions Metal records no site (none found, not none exists).
inline bool kernelNameFileMarked( std::string_view src ) noexcept
{
    constexpr std::string_view kMarkers[] = { "host_name", "[[kernel]]", "kernel void", "metal", "Metal", "MTL" };
    return std::ranges::any_of( kMarkers, [ & ]( std::string_view m ) { return src.find( m ) != std::string_view::npos; } );
}

// The pass's entry point: one file's kernel-name records, appended to `refs`. Inert outside the C family.
inline void captureKernelNameRefs( Lang lang, std::uint32_t fileId, std::string_view src, std::vector<RawRef>& refs )
{
    if( !kernelNameLang( lang ) || !kernelNameFileMarked( src ) )
    {
        return;
    }
    KernelNameScan scan( lang, fileId, src, refs );
    scan.run();
}

// The whole-tree half, after every file's records are in (and after the cache blob holds them all): a host site stays only
// when its literal fits a name some record in the tree exports; a tree that exports no kernel name, or whose host strings fit
// none, keeps no kernel-name record at all — its references are the ones it had before this pass existed.
inline void pruneKernelNameRefs( std::vector<RawRef>& refs )
{
    const auto kind = [ ]( const RawRef& r ) noexcept
    {
        const std::string_view q = r.qualifier;
        return r.role == RefRole::Pattern && !q.empty() && q[0] == kKernelNameScope ? q : std::string_view();
    };
    std::vector<std::string_view> exported, macros;
    std::size_t                   records = 0;
    for( const RawRef& r : refs )
    {
        const std::string_view q = kind( r );
        records += q.empty() ? 0u : 1u;
        if( q == kKernelExportAlias || q == kKernelExportSelf )
        {
            exported.push_back( r.name );
        }
        else if( q == kKernelExportMacroDef )
        {
            macros.push_back( r.name );
        }
    }
    if( records == 0 )
    {
        return;
    }
    std::ranges::sort( macros );
    for( const RawRef& r : refs )
    {
        if( kind( r ) == kKernelExportMacroUse && std::ranges::binary_search( macros, std::string_view( r.recvVar ) ) )
        {
            exported.push_back( r.name );
        }
    }
    std::ranges::sort( exported );
    exported.erase( std::ranges::unique( exported ).begin(), exported.end() );
    const auto fitsAny = [ & ]( const RawRef& r )
    {
        const bool exact = kind( r ) == kKernelSiteExact;
        if( exact && std::ranges::binary_search( exported, std::string_view( r.name ) ) )
        {
            return true;
        }
        return std::ranges::any_of( exported, [ & ]( std::string_view e ) { return kernelSiteFitsExport( exact, r.name, r.fieldName(), e ); } );
    };
    bool anySite = false;
    std::erase_if( refs, [ & ]( const RawRef& r )
    {
        const std::string_view q = kind( r );
        if( q != kKernelSiteTemplate && q != kKernelSiteExact )
        {
            return false;
        }
        const bool keep = fitsAny( r );
        anySite         = anySite || keep;
        return !keep;
    } );
    if( !anySite )
    {
        std::erase_if( refs, [ & ]( const RawRef& r ) { return !kind( r ).empty(); } );   // exports nobody names: no row could ride on them
    }
}

}   // namespace rw
