#pragma once
#include <string_view>       // %.*s (precision, pointer) collapses to one view

// diffhunks.h — THE zero-context diff-hunk primitive: what `git diff --unified=0 vs HEAD` says moved, as
// (oldStart, oldCount, newStart, newCount) ranges, and the two access shapes over it —
//   gitDiffHunksVsHead / diffHunksMemoized   ONE spawn per PATH, lazily (quality.h's churn lens)
//   gitDiffHunksAllVsHead                    ONE spawn for the WHOLE working tree (situ.h's symbol-granular
//                                            change set — the change set is known up front there, so the
//                                            per-path lazy shape would be a subprocess per changed file)
// Both parse hunk headers through the SAME parseHunkHeaderLine, so the four sscanf forms live once.
//
// Extracted from quality.h (2026-09-27) when --situ grew the symbol-granular change set: situ.h could not
// include quality.h (a late, heavy header), and a second hunk parser beside the churn lens's is exactly the
// clone the house rules exist to prevent. quality.h now includes THIS header; its churn kind's churnEditWindowCommitCount
// (qdkind_churn.h, a section of quality.h's translation unit) consumes these types unchanged.
//
// THE CONTRACT, both shapes: degrade-only. No git, no HEAD, spawn failure, an unparseable header → an empty
// result, which every caller reads as "no evidence" and falls back to its conservative superset — never as
// "nothing changed". A hunk is (oldStart, oldCount, newStart, newCount), 1-based, git's own spelling: a count
// of 1 is omitted in the header, oldCount==0 is a pure insertion, newCount==0 a pure deletion.

#include "model.h"           // HashMap
#include "gitcmd.h"          // rw::gitCmd — every git child starts with the hardened prefix (githarden.h)
#include "infra/jsonesc.h"   // rw::shSingleQuote — the ONE shell-quote (gitmine.h names it canonical here)
#include "infra/os.h"        // rw::os::popen / pclose — the OS seam
#include "infra/Diagnostics.h"   // DISCLOSE — the degrade path's one record

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace rw
{

// One zero-context unified-diff hunk, in the two coordinate systems the consumers need: the OLD-side range
// (what `git blame` is asked about) and the NEW-side range (what a working-tree symbol's line span is
// compared against). SoA is pointless for four u32s read together — this is one cache line either way.
struct DiffHunk
{
    std::uint32_t oldStart = 0;
    std::uint32_t oldCount = 0;
    std::uint32_t newStart = 0;
    std::uint32_t newCount = 0;
};
static_assert( sizeof( DiffHunk ) == 16, "DiffHunk is a 4×u32 POD" );

// The ONE hunk-header parser: "@@ -oldStart[,oldCount] +newStart[,newCount] @@", git omitting a count of 1.
// Returns false (out untouched) on any line that is not a well-formed header — the caller skips it, which is
// the per-hunk degrade both access shapes share. Negative components are refused rather than wrapped; git
// never emits them, and a hostile path cannot reach these fields anyway (the values only ever index line
// ranges), but a wrapped u32 would silently become a huge range.
inline bool parseHunkHeaderLine( const char* buf, DiffHunk& out )
{
    if( buf[0] != '@' || buf[1] != '@' )
    {
        return false;   // only hunk-header lines matter here
    }
    int oldStart = 0, oldCount = 1, newStart = 0, newCount = 1;
    if( std::sscanf( buf, "@@ -%d,%d +%d,%d @@", &oldStart, &oldCount, &newStart, &newCount ) == 4 ) {}
    else if( std::sscanf( buf, "@@ -%d,%d +%d @@", &oldStart, &oldCount, &newStart ) == 3 ) { newCount = 1; }
    else if( std::sscanf( buf, "@@ -%d +%d,%d @@", &oldStart, &newStart, &newCount ) == 3 ) { oldCount = 1; }
    else if( std::sscanf( buf, "@@ -%d +%d @@", &oldStart, &newStart ) == 2 ) { oldCount = 1; newCount = 1; }
    else
    {
        return false;   // malformed/unexpected header — skip (degrade per-hunk)
    }
    if( oldStart < 0 || oldCount < 0 || newStart < 0 || newCount < 0 )
    {
        return false;   // git never emits these; refuse rather than wrap
    }
    out = DiffHunk{ std::uint32_t( oldStart ), std::uint32_t( oldCount ),
                    std::uint32_t( newStart ), std::uint32_t( newCount ) };
    return true;
}

// The ONE git invocation shape both access forms share. `pathspec` is the already-quoted " -- <path>" tail,
// or empty for the whole tree. FLAG ORDER IS LOAD-BEARING for one substring: test/qchurnmemocheck.sh's shim
// log greps the per-path form "--no-ext-diff --no-textconv --ignore-submodules=dirty --unified=0 --no-color HEAD -- <path>"
// (contiguous) — do not insert a flag inside it. --src-prefix/--dst-prefix pin the a/ b/ spelling regardless of a configured
// diff.noprefix (the whole-tree parser reads "+++ b/<path>"). --no-ext-diff disarms a diff.external driver
// (NOT `-c diff.external=` — an EMPTY value is an external diff whose command is "", and git dies trying to
// exec it; see quality.h's churn-lens note, where that mistake was first measured: 8 gating rows silently
// went AMBIENT). -c diff.algorithm=myers pins hunk BOUNDARIES against a configured histogram/patience
// algorithm, same reason as the churn lens. --inter-hunk-context=0 pins the other half of a hunk's extent: --unified=0 does not
// override a configured diff.interHunkContext, which FUSES hunks up to that many unchanged lines apart (git 2.50: edits at lines 2
// and 5 under diff.interHunkContext=3 print as one hunk -2,4 +2,4), so the unchanged lines between two edits read as edited. It
// sits before --no-ext-diff so the per-path substring qchurnmemocheck pins stays contiguous.
// `baseRev`: the commit the working tree is diffed against — HEAD, or a resolved sha (#1064: --quality-delta=A.., quoted).
// The working-tree prior supplies a nonempty batch of literal paths. Other readers keep their existing pathspec semantics.
inline std::string gitDiffHunksCmd( const std::string& root, const std::string& quotedPathspec, std::string_view baseRev = "HEAD", bool literalBatch = false )
{
    EXPECTS( !literalBatch || !quotedPathspec.empty() );
    return gitCmd( " -c core.quotepath=false -c diff.algorithm=myers -C " ) + shSingleQuote( root ) + ( literalBatch ? " --literal-pathspecs" : "" )
         + " diff --inter-hunk-context=0 --no-ext-diff --no-textconv --ignore-submodules=dirty --unified=0 --no-color"
         + ( quotedPathspec.empty() || literalBatch ? " --src-prefix=a/ --dst-prefix=b/" : "" )   // per-path form pinned by qchurnmemocheck
         + ( literalBatch ? " --no-relative --no-renames" : "" )
         + " " + ( baseRev == "HEAD" ? std::string( "HEAD" ) : shSingleQuote( std::string( baseRev ) ) ) + quotedPathspec + " 2>/dev/null";
}

// One C escape of git's quoted spelling, the byte after the backslash: \a \b \t \n \v \f \r decode to their control byte; any other
// (\" and \\ among them) stands for itself. Octal is read by the caller, which sees the three digits.
inline char gitUnescapedByte( char escape ) noexcept
{
    constexpr std::string_view kEscaped = "abtnvfr";
    constexpr std::string_view kDecoded = "\a\b\t\n\v\f\r";
    const std::size_t          named    = kEscaped.find( escape );
    return named == std::string_view::npos ? escape : kDecoded[named];
}

// A C-quoted name, `quoted` starting at its opening '"', decoded; "" when the closing quote never comes (not a spelling git writes).
// Whatever follows the closing quote (git's tab after a name holding a space) is not part of the name.
inline std::string gitUnquotedName( std::string_view quoted )
{
    const auto  isOctal = []( char c ) noexcept { return c >= '0' && c <= '7'; };
    std::string name;
    for( std::size_t at = 1; at < quoted.size(); ++at )
    {
        const char c = quoted[at];
        if( c == '"' )
        {
            return name;
        }
        if( c != '\\' || at + 1 == quoted.size() )
        {
            name += c;
            continue;
        }
        const std::string_view digits = quoted.substr( at + 1, 3 );
        if( digits.size() == 3 && digits[0] <= '3' && std::ranges::all_of( digits, isOctal ) )
        {
            name += static_cast<char>( ( ( digits[0] - '0' ) << 6 ) | ( ( digits[1] - '0' ) << 3 ) | ( digits[2] - '0' ) );
            at   += 3;
            continue;
        }
        name += gitUnescapedByte( quoted[++at] );
    }
    return {};
}

// The path a patch's `+++ b/<path>` / `--- a/<path>` header names, decoded from git's spelling: `rest` is the line after "+++ " or
// "--- " (its '\n' and '\r' already cut). "" for /dev/null, for a spelling with no a/ or b/ prefix (every reader pins them with
// --src-prefix/--dst-prefix), and for an unterminated quote. Git spells a name two ways a byte-exact join misses:
//   * a name holding a SPACE ends the header with a TAB (`+++ b/with space.py<TAB>`; git 2.50, diff.c) — one tab is cut, and nothing
//     else: a name may end in a space, and an unquoted name never holds a tab (a tab is quoted, below);
//   * a name holding a control byte, `"` or `\` is C-quoted even under core.quotepath=false (`+++ "b/tab\there.py"`): \a \b \t \n \v
//     \f \r \" \\ and three-digit octal are decoded, and the tab git may print after the closing quote is not part of the name.
// Before this, clonecochange.h kept the tab and the quotes, joined to no page file, and a successful walk said cochange="0/0".
inline std::string gitPatchHeaderPath( std::string_view rest )
{
    if( !rest.starts_with( '"' ) && rest.ends_with( '\t' ) )
    {
        rest.remove_suffix( 1 );
    }
    std::string path = rest.starts_with( '"' ) ? gitUnquotedName( rest ) : std::string( rest );
    if( !path.starts_with( "a/" ) && !path.starts_with( "b/" ) )
    {
        return {};
    }
    path.erase( 0, 2 );
    return path;
}

// The run-scoped hunk memo (P3, r27 — moved with its primitive). `git diff --unified=0 HEAD -- <path>` is a
// pure function of (HEAD, working tree), both FIXED for the life of one call, yet the churn blame pass once
// spawned it per SYMBOL: a subprocess-shim log showed EIGHT byte-identical spawns for a single dirty file.
// Caller owns the storage (house rule — views/handles at seams, no hidden process-global state that a second
// root or a second MCP request would silently share).
// hwh-fix4 (N1): the read carries whether git answered. A failed diff (git refused, an absent HEAD blob on a partial clone) is not
// "no hunks": the churn lens reports that row's self/ambient split as unknown instead of reading the silence as ambient.
struct DiffHunkRead
{
    std::vector<DiffHunk> hunks;
    bool                  ok = true;   // false: the spawn failed or git exited non-zero; `hunks` is then empty
};
using DiffHunkMemo = HashMap<std::string, DiffHunkRead>;

// Parse `relPath`'s zero-context hunk headers vs HEAD. Degrade-only: no git / no HEAD / path absent at HEAD →
// an EMPTY vector, which the caller reads as "no evidence" → its conservative fallback (quality.h's churn
// lens: AMBIENT, never inflates severity; situ.h: file-granular, never narrows on missing evidence).
inline std::vector<DiffHunk> gitDiffHunksVsHead( const std::string& root, const std::string& relPath, bool* okOut = nullptr )
{
    if( okOut )
    {
        *okOut = false;
    }
    std::vector<DiffHunk> hunks;
    const std::string cmd = gitDiffHunksCmd( root, " -- " + shSingleQuote( relPath ) );
    std::FILE* pipe = os::popen( cmd.c_str(), "r" );
    if( !pipe ) { DISCLOSE( "diffhunks: hunk diff could not be spawned" ); return hunks; }

    char buf[ 4096 ];
    while( std::fgets( buf, sizeof( buf ), pipe ) )
    {
        DiffHunk h;
        if( parseHunkHeaderLine( buf, h ) )
        {
            hunks.push_back( h );
        }
    }
    const int rc = os::pclose( pipe );
    if( okOut )
    {
        *okOut = rc == 0;
    }
    if( rc != 0 )
    {
        hunks.clear();   // a non-zero git exit is not an empty diff (CR lens 5): no partial hunk list survives it
    }
    return hunks;
}

// Memoized accessor: one `git diff` spawn per PATH per run, not per symbol. A path with no hunks memoizes the
// empty vector too, so a repeatedly-queried clean path costs one spawn, not N.
inline const DiffHunkRead& diffHunksMemoized( DiffHunkMemo& memo, const std::string& root, const std::string& relPath )
{
    const auto it = memo.find( relPath );
    if( it != memo.end() )
    {
        return it->second;
    }
    DiffHunkRead read;
    read.hunks = gitDiffHunksVsHead( root, relPath, &read.ok );
    return memo.emplace( relPath, std::move( read ) ).first->second;
}

// The WHOLE-TREE shape: ONE spawn, every dirty path's hunks, keyed by the diff's own repo-root-relative
// NEW-side spelling (gitmine.h's forEachBoundGitPath is the ONE join from that spelling to ingested
// fileIds — the same join the numstat mask builder uses, so hunks and the changed-file mask can never
// disagree about which file a path names). `ok` is false ONLY when the spawn itself failed; ok=true with an
// empty map is a MEASUREMENT (nothing content-changed vs HEAD — every consumer then keeps its file-granular
// superset, which is exactly the pre-hunk behavior).
//
// DEGRADE DIRECTIONS, all conservative — the parser never invents a hunk and never moves one to another
// file, so every failure mode lands on "this file has no evidence" and its consumer falls back:
//   * "+++ /dev/null" (a deleted file): its hunks are dropped — the file has no working-tree symbols to
//     locate them in anyway, and the mask builder's own numstat pass is what decides deletion handling.
//   * a path line longer than the read buffer: the key is cut mid-path, binds to nothing, and the real file
//     degrades to no-evidence → file-granular. (git pathspecs beyond PATH_MAX are refused by git first.)
//   * a binary file / mode-only change / pure rename: git emits no hunks for it, so it simply has no entry.
struct HunkDiffAll
{
    HashMap<std::string, std::vector<DiffHunk>> byPath;
    bool ok = false;
};

// The whole-tree parse, one line at a time — shared by gitDiffHunksAllVsHead's blocking read below and clonecochange.h's, which keeps
// the history walk's clocks (gitmine.h forEachGitLineBy). `line` is one diff line without its '\n'; a reader whose buffer cut a long
// line hands over its first piece only.
//
// HEADER POSITION ONLY (the "+++ " trap): an ADDED line whose content starts "++ " is "+++ …" in the diff,
// and a DELETED line starting "-- " is "--- …". Read as a file header, the first reset the current path and
// silently dropped every later hunk of the file — a narrower answer from a parser bug. A hunk header
// announces its body exactly (oldCount '-' lines plus newCount '+' lines; "\ No newline" markers are not
// counted), so `bodyLeft` consumes the body before any line is allowed to be a file header again.
// NOTE: no pointer into byPath is held across lines — ankerl::unordered_dense stores values in one
// contiguous vector, so the NEXT file's insert could reallocate and dangle it. The section key is a
// string; each hunk pays one hash lookup, which beside a git spawn is noise.
struct HunkDiffAllParser
{
    HunkDiffAll&  out;
    std::string   curPath;        // the diff's NEW-side spelling of the current file section; empty = drop (deletion / preamble)
    std::uint64_t bodyLeft = 0;   // '-' / '+' body lines the last hunk header announced and this stream has not yet delivered

    void take( std::string_view line )
    {
        if( bodyLeft > 0 )
        {
            if( line.starts_with( '-' ) || line.starts_with( '+' ) ) { --bodyLeft; return; }
            if( line.starts_with( '\\' ) ) { return; }   // "\ No newline at end of file" belongs to the body and is not counted
            bodyLeft = 0;   // not a body line at all (the counts lied): resynchronise on the header rules below
        }
        if( line.starts_with( "+++ " ) )
        {
            // "+++ b/<path>" (prefixes pinned by --dst-prefix=b/), "+++ /dev/null" for a deletion (dropped), or git's quoted or
            // tab-ended spelling, decoded by gitPatchHeaderPath. A trailing '\r' (a CRLF artifact on the path line) is cut first; an
            // unquoted name never ends in one, since git quotes a control byte.
            while( line.ends_with( '\r' ) )
            {
                line.remove_suffix( 1 );
            }
            curPath = gitPatchHeaderPath( line.substr( 4 ) );
            return;
        }
        DiffHunk h;
        if( !curPath.empty() && line.starts_with( "@@" ) && parseHunkHeaderLine( std::string( line ).c_str(), h ) )
        {
            out.byPath[ curPath ].push_back( h );
            bodyLeft = std::uint64_t( h.oldCount ) + h.newCount;
        }
    }

    // A file section that collected no hunks (a mode line, a pure rename's similarity block) leaves an empty
    // vector behind — indistinguishable from "no entry" to every consumer, but erase it so byPath.size()
    // counts files WITH hunk evidence, which is what situ.h's disclosure could otherwise overstate.
    void finish()
    {
        for( auto it = out.byPath.begin(); it != out.byPath.end(); )
        {
            it = it->second.empty() ? out.byPath.erase( it ) : std::next( it );
        }
    }
};

// The whole working tree against `baseRev` (default HEAD; a resolved sha for --quality-delta=A..'s done verdict).
inline HunkDiffAll gitDiffHunksAllVsHead( const std::string& root, std::string_view baseRev = "HEAD" )
{
    HunkDiffAll out;
    const std::string cmd = gitDiffHunksCmd( root, {}, baseRev );
    std::FILE* pipe = os::popen( cmd.c_str(), "r" );
    // No DISCLOSE( msg ) here on purpose: `ok=false` IS the sink — it is what the caller reads, and situ.h's
    // change_set: line surfaces it as evidence=0 (a sink-less trace ships nothing under NDEBUG and spends
    // the sink-less ratchet, test/selfcheckcheck.sh arm R).
    if( !pipe ) { return out; }
    out.ok = true;

    // fgets reads the stream in fixed chunks; a line longer than the buffer arrives in pieces. For hunk
    // headers (short, bounded) that cannot happen below 4096; for +++ path lines it degrades as documented
    // above. `lineCut` tracks a split line so its continuation chunks are not re-read as new lines — a body
    // line longer than the buffer must not have its tail mistaken for a header either.
    char              buf[ 8192 ];
    bool              lineCut = false;   // the previous chunk ended mid-line (no '\n')
    HunkDiffAllParser parse{ out };
    while( std::fgets( buf, sizeof( buf ), pipe ) )
    {
        const std::size_t len = std::strlen( buf );
        const bool        eol  = len > 0 && buf[len - 1] == '\n';
        if( lineCut )
        {
            lineCut = !eol;   // swallow the continuation; a cut path key stays cut (documented degrade)
            continue;
        }
        lineCut = !eol;
        parse.take( std::string_view( buf, eol ? len - 1 : len ) );
    }
    if( os::pclose( pipe ) != 0 )
    {
        // git failed (no repo, no HEAD, a killed child): whatever was parsed is a truncated or empty stream, so it
        // is "no evidence", never a measurement of "nothing changed" — `ok=false` is what the change_set: line reads
        // as evidence=0. `git diff` without --exit-code exits 0 on a diff, so non-zero is always a failure.
        out.byPath.clear();
        out.ok = false;
        return out;
    }
    parse.finish();
    return out;
}

}   // namespace rw
