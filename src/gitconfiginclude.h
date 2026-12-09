#pragma once

// gitconfiginclude.h — could this git config text open an [include] or [includeIf "..."] section?
//
// Two shortcuts read a checkout's own config bytes to decide whether git could be reached by something they did not read:
// githarden's cheap tier (may a local config carry core.fsmonitor or a filter driver, so the probe must run?) and
// gitstampcache's clean-tree record (may a config name a file the record does not watch?). An include section can bring in
// any key from any file, so both answer "yes, ask git" when one is present.
//
// Both used to test for the BYTES "include" anywhere in the file. A branch named lane/include-target, a remote URL or any
// value with the word in it then counted as an include: in every checkout of such a repository the clean-tree record was
// never written, so each not-found probe asked git again, and the cheap tier never skipped its two probes (M2 kit 1209c2
// T5: 7 git children per probe in a linked worktree of ripwire's own repo, 0 in a fresh clone of the same commit).
//
// SOUNDNESS. Only a section header opens an include, and a header starts with '['. Git does not require it at a line start:
// after one header another may follow on the same line (`[core] [include]`), and a lone CR is whitespace to its parser. So
// EVERY '[' in the text is tried, wherever it sits: blanks after it are skipped, and the section name — up to a blank, '"',
// '.', or ']' — is compared case-insensitively (section names are) with "include" and "includeif". A '[' inside a value can
// only add a false "yes" (the caller asks git), never hide a real header. The old `[include.sub]` form counts too.
// Branch names cannot hold '[' (git check-ref-format), so they no longer answer yes.

#include "infra/strkern.h"   // strkern::lowerFoldedEquals — the house A-Z case fold

#include <cstddef>
#include <string_view>

namespace rw::gitconfig
{

inline bool opensIncludeSection( std::string_view config ) noexcept
{
    const auto isBlank = []( char c ) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
    for( std::size_t open = config.find( '[' ); open != std::string_view::npos; open = config.find( '[', open + 1 ) )
    {
        std::size_t at = open + 1;
        while( at < config.size() && isBlank( config[at] ) )
        {
            ++at;
        }
        std::size_t end = at;
        while( end < config.size() && !isBlank( config[end] ) && config[end] != '"' && config[end] != '.' && config[end] != ']' )
        {
            ++end;
        }
        const std::string_view name = config.substr( at, end - at );
        if( strkern::lowerFoldedEquals( name, "include" ) || strkern::lowerFoldedEquals( name, "includeif" ) )
        {
            return true;
        }
    }
    return false;
}

}   // namespace rw::gitconfig
