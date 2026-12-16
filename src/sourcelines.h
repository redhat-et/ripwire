#pragma once
// sourcelines.h — one file's bytes and line breaks, read once per answer through the one disk-path seam (clones.h
// readCloneSourceFile), so a line number can be computed from a symbol's byte offsets (serialize.h defEndLine). An answer names a
// handful of files, so the cache is a small vector searched linearly. Readers: forbodyptr.h (the --for body-pointer rows' l..e) and
// callerrange.h (the --callers row's e=, the --uses row's in_at=).

#include "clones.h"       // readCloneSourceFile
#include "model.h"
#include "serialize.h"    // lineBreaksOf

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace rw
{

struct SourceLines
{
    std::uint32_t              fileId = 0;
    bool                       ok     = false;   // false: the file could not be read (its lines are unknown, never guessed)
    std::string                bytes;
    std::vector<std::uint32_t> breaks;
};

// The cached bytes and line breaks of `fileId`, read on first use.
inline const SourceLines& sourceLinesOf( std::vector<SourceLines>& cache, const IngestResult& ing, std::uint32_t fileId )
{
    if( const auto it = std::ranges::find( cache, fileId, &SourceLines::fileId ); it != cache.end() )
    {
        return *it;
    }
    SourceLines& s = cache.emplace_back();
    s.fileId       = fileId;
    s.ok           = readCloneSourceFile( ing, fileId, s.bytes );
    s.breaks       = s.ok ? lineBreaksOf( s.bytes ) : std::vector<std::uint32_t>{};
    return s;
}

}   // namespace rw
