// crawlscopeflags.h — the crawl-scope flags a pasted continuation (next=) replays so it indexes the SAME files this run did. Moved out
// of main.cpp (USES-GQ-NEXT, VERB-CAP-071) so a verb header can spell its own next page with them: the map's next=
// (scopedMapNextInvocation, leanMapPointer) and the cut --uses / --graph-query page (verbs_navigate.h) read this one function.
#pragma once

#include <string>

#include "cli.h"        // rw::Config, rw::kDefaultMaxFileBytes
#include "infra/jsonesc.h"   // xmlScrubIsLossy — the one scrub decision
#include "nextverb.h"   // rw::nextFlag — the one pasteable flag spelling

// #1202: can this scope be replayed BYTE FOR BYTE? An --exclude holding an invalid UTF-8 byte (POSIX allows one in
// a path) is scrubbed on the way into any next= — '?' in XML, U+FFFD in JSON — so a pasted continuation excludes a
// DIFFERENT path. The continuation is still printed (dropping it leaves a cut with no way back) and the answer that
// prints it discloses the fact; this is the one predicate that decides it.
inline bool crawlScopeIsLossy( const rw::Config& cfg )
{
    for( const std::string& x : cfg.excludes )
    {
        if( rw::xmlScrubIsLossy( x ) )
        {
            return true;
        }
    }
    return false;
}

// The crawl-scope flags a pasted continuation must replay so it indexes the SAME files this run did: --exclude,
// --max-file-size, --no-ignore, --ignore-tests (the enumeration below says why these four and no others). Each is
// returned with its leading space; empty at the defaults. Shared by scopedMapNextInvocation and leanMapPointer.
inline std::string crawlScopeFlags( const rw::Config& cfg )
{
    std::string inv;
    for( const std::string& x : cfg.excludes )
    {
        inv += " " + rw::nextFlag( "--exclude=", x );
    }
    // The ceiling is replayed as the BYTE COUNT it resolved to, not as the caller's "2K": parseByteSize accepts
    // plain digits, and the number is what shaped the crawl. Omitted at the default, so the common hint is
    // unchanged to the byte.
    if( cfg.maxFileBytes != rw::kDefaultMaxFileBytes )
    {
        inv += " --max-file-size=" + std::to_string( cfg.maxFileBytes );
    }
    if( cfg.noIgnore )     { inv += " --no-ignore"; }
    if( cfg.ignoreTests )  { inv += " --ignore-tests"; }
    return inv;
}
