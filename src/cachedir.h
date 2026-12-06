#pragma once

// cachedir.h — the per-user cache directory every ripwire artifact lives under (cacheDirLadder).
//
// Moved down from quality.h 2026-12-02 (WALK-CLOCK-SILENCE) so gitmine.h's slow-walk log can name the same directory without
// reaching up into quality.h; quality.h re-exports it with a using-declaration, so quality::cacheDirLadder still resolves.

#include <atomic>
#include <cstdlib>
#include <string>

#include "infra/os.h"   // rw::os — mkdir/lstat/chmod/getuid/rebased_path
#include "infra/emit.h"          // rw::emitTo — the relative-override error (#303)
#include "infra/Diagnostics.h"   // VALIDATE — the override must be absolute (#303)

namespace rw
{

// S4: shared per-user cache-directory ladder: $RIPWIRE_CACHE_DIR/ripwire → $TMPDIR/ripwire → $XDG_CACHE_HOME/ripwire →
// /tmp/ripwire-<uid>, always mode 0700. Keeping our artifacts one level below TMPDIR is a performance
// boundary as well as a security one: cache hygiene must never enumerate an unbounded shared TMPDIR full of
// unrelated agent-session files. Returns the dir with NO trailing slash. Deterministic per (user, env).
//
// #326 (structural follow-up): the value RETURNED here is what EVERY consumer in the tree builds cache paths
// from — resolveCacheBlobPath (the choke point nearly every blob path routes through), evictOldCacheFamily/
// sweepStaleCacheBlobsOnce, slicediff.h/editpreview.h's temp parse roots, crossref.h's blob-batch listing,
// ingest_docpass.h's doc-bridge cache, and main.cpp's remote-clone cache all take this string and either hand
// it straight to os:: calls (already correctly rebased internally, no bug there) or to something OUTSIDE the
// os:: layer — std::filesystem, a bare std::fopen — that is not. `--doctor`'s cache-dir check used to be the
// one LOCAL fix (rebasing only its own copy of this string before use); rebasing HERE instead makes every one
// of those consumers correct by construction, with none of them needing to know this ever mattered. os::
// mkdir/lstat/chmod below still verify the PRE-rebase spelling (harmless either way — rebased_path is a no-op
// on an already-native path, since NativePath's own dispatch only fires on a leading "/tmp" or "/dev/null"),
// so the verification logic is unchanged; only the RETURN value is now the spelling every downstream reader
// needs. Identity on POSIX (rebased_path is `return path;` there), and identity on Windows for the two
// TMPDIR/XDG_CACHE_HOME tiers too UNLESS the value they hold is itself "/tmp"-shaped (a plausible real case:
// Git Bash sets TMPDIR=/tmp) — rebasing unconditionally, regardless of which tier produced the string, is
// what makes that case correct too, rather than special-casing only the hardcoded third tier.
//
// #334, THE WINDOWS LAST RUNG, RULED AND KEPT: the third tier's "/tmp" rebases to GetTempPathW, whose documented order
// is TMP, TEMP, USERPROFILE, then the Windows directory. So with TMPDIR, TEMP and TMP all unset the cache lands in the
// profile root (%USERPROFILE%\ripwire-<uid>), not %LOCALAPPDATA%. That is kept: it is what every Win32 program calls
// "temp" in that environment, it is per-user, --doctor's cache-dir row discloses it, and a Windows-only
// %LOCALAPPDATA%\ripwire rung would break this ladder's one-shape-everywhere rule for an environment Windows itself
// never produces (it sets TEMP and TMP per user). README's Windows section says where the cache goes.
struct CacheDirSource
{
    const char* label = "fallback";
    const char* location = "the platform temp directory";
};

// #303: the rung that names the cache's parent directory: RIPWIRE_CACHE_DIR, TMPDIR, XDG_CACHE_HOME, or none (parent
// "" = the per-uid fallback). A relative override is not usable (usable=false), so the ladder fails closed; its error
// prints once per process, however many cache lookups ask (a plain run asks twice, one --for about fifteen times).
struct CacheDirParent
{
    std::string    parent;
    CacheDirSource source;
    bool           usable = true;
};

inline CacheDirParent cacheDirParent()
{
    if( const char* overrideDir = std::getenv( "RIPWIRE_CACHE_DIR" ); overrideDir && *overrideDir )
    {
        const CacheDirSource source { "override", "RIPWIRE_CACHE_DIR" };
        if( VALIDATE( os::path_is_absolute( overrideDir ), "RIPWIRE_CACHE_DIR must be absolute" ) )
        {
            return { overrideDir, source };
        }
        static std::atomic<bool> warned { false };
        if( !warned.exchange( true, std::memory_order_relaxed ) )
        {
            rw::emitTo( stderr, "ripwire: RIPWIRE_CACHE_DIR must be an absolute path — got '{}'\n", overrideDir );
        }
        return { "", source, false };
    }
    if( const char* tmpDir = std::getenv( "TMPDIR" ); tmpDir && *tmpDir )
    {
        return { tmpDir, { "tmpdir", "TMPDIR" } };
    }
    if( const char* xdgCache = std::getenv( "XDG_CACHE_HOME" ); xdgCache && *xdgCache )
    {
        return { xdgCache, { "xdg", "XDG_CACHE_HOME" } };
    }
    return {};
}

inline std::string cacheDirLadder( CacheDirSource* source = nullptr )
{
    auto [parent, selected, usable] = cacheDirParent();
    if( source )
    {
        *source = selected;
    }
    if( !usable )
    {
        return os::rebased_path( "/dev/null/ripwire-cache-unavailable" );
    }

    const bool fallback = parent.empty();
    while( !parent.empty() && parent.back() == '/' )
    {
        parent.pop_back();
    }
    const std::string d = fallback
        ? "/tmp/ripwire-" + std::to_string( static_cast<unsigned long long>( os::getuid() ) )
        : parent + "/ripwire";

    const int mkdirRc = os::mkdir( d.c_str(), 0700 );
    os::stat_t st {};
    if( mkdirRc == 0 || ( os::lstat( d.c_str(), &st ) == 0 && S_ISDIR( st.st_mode ) && st.st_uid == os::getuid() ) )
    {
        // Win32 chmod propagates inheritable ACLs through the whole cache tree, even when unchanged.
        // lstat already verifies a protected owner-only DACL; repair only a missing/private-mode mismatch.
        const bool alreadyOwnerOnly = ( st.st_mode & 0777 ) == 0700;
        if( ( alreadyOwnerOnly || os::chmod( d.c_str(), 0700 ) == 0 )
            && os::lstat( d.c_str(), &st ) == 0 && S_ISDIR( st.st_mode ) && st.st_uid == os::getuid()
            && ( st.st_mode & 0777 ) == 0700 )
        {
            return os::rebased_path( d.c_str() );
        }
    }
    // unsafe/unusable candidate: make cache I/O fail closed. Rebased too, for the same reason — Windows'
    // rebaseDevNull spelling ("|unusable|...", a byte no Win32 filename may hold) is what actually makes it
    // unopenable there; the raw "/dev/null/..." spelling is only fail-closed by accident (drive-relative,
    // usually absent) the way the bug this file exists for relied on.
    return os::rebased_path( "/dev/null/ripwire-cache-unavailable" );
}

} // namespace rw
