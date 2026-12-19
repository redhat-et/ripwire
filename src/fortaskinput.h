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
//   • Both drop trailing newlines exactly as a shell's "$(cat FILE)" does, so `--for=@F` ranks byte-for-byte the task
//     `--for="$(cat F)"` ranks (gate fortaskinputcheck, arm A). Everything else, the title rule included (the first newline
//     ends the title), is the ordinary --for text's.
//   • ECHO. A task read from FILE is echoed as its spelling `@FILE` — on the root's task= and on every --for= follow-up
//     (nextFlag) — so a 4 KB issue is not repeated on each next= and every follow-up re-reads the same file. A follow-up
//     pasted after FILE is gone refuses by name, the same refusal as below; it never ranks a different text.
//   • REFUSALS (exit 1, stderr, no document): FILE cannot be opened; the text is empty after the newline strip (the
//     --for= empty-value refusal); `--for=-` while stdin is already claimed by --batch=-, --from-trace=- or --mcp.
//
// CLI ONLY. The MCP `for` verb takes its task as a request string and never reads a file named by it.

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

// the text a --for=@FILE / --for=- named, owned for the process (Config borrows it as a view), and the spelling that
// echoes it: `@FILE` for a file, empty for stdin (echoed as the text)
struct Store
{
    std::string      text;
    std::string_view fileSpelling;
};

inline Store& store() noexcept
{
    static Store s;
    return s;
}

// the spelling a --for task echoes: `@FILE` when this exact text came from --for=@FILE, else the task itself
inline std::string_view echoSpelling( std::string_view task ) noexcept
{
    const Store& s = store();
    return ( !s.fileSpelling.empty() && task == s.text ) ? s.fileSpelling : task;
}

// `@` + a non-empty value with no whitespace: the file form. Anything else is literal task text.
inline bool namesFile( std::string_view v ) noexcept
{
    return v.size() > 1 && v.front() == '@' && v.find_first_of( " \t\r\n" ) == std::string_view::npos;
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
    if( isStdin )
    {
        if( !VALIDATE( stdinClaimedBy == nullptr, "--for=-: stdin is read once; another flag already reads it" ) )
        {
            DISCLOSE( Diagnostics::answerRefused, "--for=- exits 1 and names the flag that already reads stdin" );
            rw::emitTo( stderr, "ripwire: --for=- reads the task from stdin, which {} already reads — pass the task as --for=@FILE\n", stdinClaimedBy );
            return Outcome::Refused;
        }
        readAll( stdin, s.text );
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
        s.fileSpelling = forTask;   // argv storage: lives for the process
    }
    // trailing newlines dropped, as "$(cat FILE)" drops them (only newlines; an all-newline text becomes empty)
    const std::size_t lastKept = s.text.find_last_not_of( '\n' );
    s.text.resize( lastKept == std::string::npos ? 0 : lastKept + 1 );
    if( !VALIDATE( !s.text.empty(), "--for=@FILE / --for=-: the task read is non-empty" ) )
    {
        DISCLOSE( Diagnostics::answerRefused, "an empty --for task from a file or stdin exits 1, as an empty --for= does" );
        rw::emitTo( stderr, "ripwire: --for={} read an empty task — it needs a task in words, e.g. --for=\"add retry to the http client\"\n",
                    isStdin ? std::string_view( "-" ) : forTask );
        s.fileSpelling = {};
        return Outcome::Refused;
    }
    forTask = s.text;
    return Outcome::Resolved;
}

}   // namespace rw::taskinput
