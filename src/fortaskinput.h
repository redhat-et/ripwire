#pragma once
// fortaskinput.h — --for=@FILE and --for=- : the task text read from a file or stdin, whole (lane 9, 2026-12-18).
//
// WHY. An agent that maps an issue condenses it before it reaches --for: across 577 arm-H runs the median --for text was
// 16% of the issue, and the body's file paths, stack frames and URLs were the carriers it dropped most (46%, 52%, 65%).
// Pasting the whole issue through a shell argument means quoting a document that holds quotes, `$`, backticks and
// newlines; a hook or an agent that already holds the text in a file should pass the FILE. This header is that intake.
//
// THE RULE (the whole grammar, stated once):
//   • `--for=-`      the task is stdin, read to EOF. Its follow-ups spell the task text itself (stdin cannot be re-read).
//   • `--for=@FILE`  the task is FILE's bytes. A value that begins with `@` and holds no whitespace names a file; any
//                    other value is the task text verbatim (`--for="@Override is ignored"` stays literal).
//   • `--for=@@TEXT` the task is the literal `@TEXT` — the one spelling of a whitespace-free task that begins with `@`, which the
//                    file form would otherwise claim (a file whose name begins with `@` is `--for=@./@name`).
//   • Both drop trailing newlines exactly as a shell's "$(cat FILE)" does, so `--for=@F` ranks byte-for-byte the task
//     `--for="$(cat F)"` ranks (gate fortaskinputcheck, arm A). Everything else, the title rule included (the first newline
//     ends the title), is the ordinary --for text's.
//   • ECHO. A task read from FILE is echoed as its spelling `@FILE` — on the root's task= and on every --for= follow-up
//     (nextFlag) — so a 4 KB issue is not repeated on each next= and every follow-up re-reads the same file. A follow-up
//     pasted after FILE is gone refuses by name, the same refusal as below; it never ranks a different text. A task that
//     would itself read as the file form (stdin's `@geometry.cpp`, or `--for=@@x`) echoes as `@@…`, so a follow-up ranks the
//     same literal text rather than opening a file.
//   • REFUSALS (exit 1, stderr, no document): FILE cannot be opened or fails part-way; stdin fails part-way; the text is
//     empty after the newline strip (the --for= empty-value refusal); `--for=-` while stdin is already claimed by
//     --batch=-, --from-trace=-, --edit-payload=-, --mcp or --lsp.
//
// CLI ONLY. The MCP `for` verb takes its task as a request string and never reads a file named by it; under a server mode
// (--mcp/--lsp/--listen) the startup task records no echo spelling, so no request's task is ever re-spelled as `@FILE`.

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

#include "infra/Diagnostics.h"
#include "infra/emit.h"
#include "infra/ownedfile.h"

namespace rw::taskinput
{

// the text a --for=@FILE / --for=- / --for=@@TEXT named, owned for the process (Config borrows it as a view), and the
// spelling that echoes it: `@FILE` for a file, `@@TEXT` for a text the file form would claim, empty otherwise (echoed as the text)
struct Store
{
    std::string text;
    std::string spelling;
};

inline Store& store() noexcept
{
    static Store s;
    return s;
}

// the spelling a --for task echoes: its recorded spelling when this exact text was resolved here, else the task itself
inline std::string_view echoSpelling( std::string_view task ) noexcept
{
    const Store& s = store();
    return ( !s.spelling.empty() && task == s.text ) ? std::string_view( s.spelling ) : task;
}

// `@` + a non-empty value with no whitespace: the file form. Anything else is literal task text.
inline bool namesFile( std::string_view v ) noexcept
{
    return v.size() > 1 && v.front() == '@' && v.find_first_of( " \t\r\n" ) == std::string_view::npos;
}

// `@@` + the rest of a file-form value: the literal task `@…` (the escape the echo of such a task spells)
inline bool escapesFileForm( std::string_view v ) noexcept
{
    return namesFile( v ) && v.size() > 2 && v[1] == '@';
}

inline void readAll( std::FILE* f, std::string& out )
{
    char        buf[ 8192 ];
    std::size_t n = 0;
    while( ( n = std::fread( buf, 1, sizeof buf, f ) ) > 0 )
    {
        out.append( buf, n );
    }
}

enum class Outcome : std::uint8_t { Literal, Resolved, Refused };

// stdin, whole: refused when another flag already reads it, or when the read fails part-way (never a truncated task)
inline Outcome readStdinTask( std::string& out, const char* stdinClaimedBy )
{
    if( !VALIDATE( stdinClaimedBy == nullptr, "--for=-: stdin is read once; another flag already reads it" ) )
    {
        DISCLOSE( Diagnostics::answerRefused, "--for=- exits 1 and names the flag that already reads stdin" );
        rw::emitTo( stderr, "ripwire: --for=- reads the task from stdin, which {} already reads — pass the task as --for=@FILE\n", stdinClaimedBy );
        return Outcome::Refused;
    }
    readAll( stdin, out );
    if( !VALIDATE( std::ferror( stdin ) == 0, "--for=-: stdin reads to its end" ) )
    {
        DISCLOSE( Diagnostics::answerRefused, "--for=- exits 1 when the stdin read fails part-way, rather than ranking a truncated task" );
        rw::emitTo( stderr, "ripwire: --for=-: the read of stdin failed part-way ({} bytes read) — pass the task as --for=@FILE\n", out.size() );
        return Outcome::Refused;
    }
    return Outcome::Resolved;
}

// stdin's text echoes as itself (an empty spelling), or as `@@TEXT` when it would read as the file form
inline std::string stdinEchoSpelling( const std::string& text )
{
    return namesFile( text ) ? "@" + text : std::string();
}

// resolve `forTask` in place. `stdinClaimedBy` names the flag that already reads stdin (nullptr: none).
inline Outcome resolve( std::string_view& forTask, const char* stdinClaimedBy )
{
    const bool isStdin = forTask == "-";
    if( !isStdin && !namesFile( forTask ) )
    {
        return Outcome::Literal;
    }
    Store& s = store();
    s.text.clear();
    s.spelling.clear();
    if( escapesFileForm( forTask ) )   // --for=@@TEXT: the literal @TEXT, echoed as it was spelled
    {
        s.text.assign( forTask.substr( 1 ) );
        s.spelling.assign( forTask );
        forTask = s.text;
        return Outcome::Resolved;
    }
    if( isStdin )
    {
        if( readStdinTask( s.text, stdinClaimedBy ) == Outcome::Refused )
        {
            return Outcome::Refused;
        }
    }
    else
    {
        const std::string path( forTask.substr( 1 ) );
        const rw::OwnedFile f = rw::openOwnedFile( path.c_str(), "rb" );
        if( !VALIDATE( f.file != nullptr, "--for=@FILE: the named file opens" ) )
        {
            DISCLOSE( Diagnostics::answerRefused, "--for=@FILE exits 1 and names the file it cannot open" );
            rw::emitTo( stderr, "ripwire: --for=@{}: cannot open '{}' (a --for value that begins with @ and holds no whitespace names a file)\n",
                        path, path );
            return Outcome::Refused;
        }
        readAll( f.file, s.text );
        if( !VALIDATE( std::ferror( f.file ) == 0, "--for=@FILE: the named file reads to its end" ) )
        {
            DISCLOSE( Diagnostics::answerRefused, "--for=@FILE exits 1 when the read fails part-way, rather than ranking a truncated task" );
            rw::emitTo( stderr, "ripwire: --for=@{}: the read of '{}' failed part-way\n", path, path );
            return Outcome::Refused;
        }
    }
    // trailing newlines dropped, as "$(cat FILE)" drops them (only newlines; an all-newline text becomes empty)
    const std::size_t lastKept = s.text.find_last_not_of( '\n' );
    s.text.resize( lastKept == std::string::npos ? 0 : lastKept + 1 );
    if( !VALIDATE( !s.text.empty(), "--for=@FILE / --for=-: the task read is non-empty" ) )
    {
        DISCLOSE( Diagnostics::answerRefused, "an empty --for task from a file or stdin exits 1, as an empty --for= does" );
        rw::emitTo( stderr, "ripwire: --for={} read an empty task — it needs a task in words, e.g. --for=\"add retry to the http client\"\n",
                    forTask );   // still the spelling: `-` for stdin, `@FILE` for a file
        return Outcome::Refused;
    }
    // a file echoes as @FILE; stdin's text as itself, or as @@TEXT when it would read as the file form (never a file named TEXT)
    s.spelling = isStdin ? stdinEchoSpelling( s.text ) : std::string( forTask );
    forTask = s.text;
    return Outcome::Resolved;
}

// CLI ONLY: a server mode's requests carry their own tasks, so none may inherit the startup task's echo spelling
inline void forgetSpelling() noexcept
{
    store().spelling.clear();
}

}   // namespace rw::taskinput
