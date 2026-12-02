#pragma once

// qdunscanned.h — CHECK-DEFAULTS (audit U1): the changed files behind --quality-delta's unscanned_langs= (quality.h unscannedLangs).
//
// A kind's "not checked" sentences print only beside a row of that kind, so a clean answer on a TypeScript change read as
// "defect-shape checked it, clean" when defect-shape scans no TypeScript at all. The attribute names those languages, and it is
// decided from the files the change touched, never the whole tree: a C++ repository with one stray script keeps every byte until
// a change touches the script. The CLI and the MCP quality_delta tool both read it here, so the two surfaces cannot disagree.

#include "crossref.h"   // crossref::worktreeChangedPaths / gitListChecked — the changed paths, root-relative
#include "quality.h"    // unscannedLangs, gitHeadSha

#include <string>
#include <string_view>

namespace rw::quality
{

// The value when git could not list the changed files: the languages are unknown, which is not "none".
inline constexpr std::string_view kUnscannedLangsUnknown = "unknown";

// The value from a changed-path listing judged against `ing` (whose paths are relative to `rootPath`): "unknown" when git failed.
inline std::string unscannedLangsOf( const crossref::GitListing& changed, const IngestResult& ing, std::string_view rootPath )
{
    return changed.ok ? unscannedLangs( ing, rootPath, changed.lines ) : std::string( kUnscannedLangsUnknown );
}

// The working-tree answer's value: the paths that differ from HEAD (modified, staged, deleted) and the untracked, not-ignored files,
// judged against the working tree's index. `treeIsHead` (HeadBasis::treeIsHead): nothing differs from HEAD, so git need not be asked.
inline std::string worktreeUnscannedLangs( const std::string& root, const IngestResult& ing, std::string_view rootPath, bool treeIsHead )
{
    if( treeIsHead )
    {
        return {};
    }
    return unscannedLangsOf( crossref::worktreeChangedPaths( root, gitHeadSha( root ) ), ing, rootPath );
}

// The range form's changed files: what git says changed between the two commits (judge them against the target commit's index).
// NUL-separated (-z), so a path git would quote still matches the index spelling.
inline crossref::GitListing rangeChangedPaths( const std::string& root, const std::string& baseSha, const std::string& targetSha )
{
    crossref::GitListing out;
    out.ok = forEachGitNulRecord( root, "diff --no-ext-diff --no-textconv --name-only --no-renames --relative -z " + shSingleQuote( baseSha ) + " " + shSingleQuote( targetSha ) + " --",
                                  [ & ]( std::string_view path ) { out.lines.emplace_back( path ); } );
    return out;
}

}   // namespace rw::quality
