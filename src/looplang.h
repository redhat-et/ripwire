#pragma once
// looplang.h — the super-linear kind's registry: one line per language that has a table. A language with no line has no
// super-linear rows (SUPERLINEAR-ALL-LANGS adds the rest, and a static_assert over kLangCount then makes a new Lang without
// a line a build error). The tables' (lang, status, revision) fold into the qsnap scheme, so a lane that turns a language on
// moves the cached baseline by editing its own table only.

#include <array>
#include <cstdint>
#include <string>

#include "infra/hashutil.h"
#include "looplang_cpp.h"
#include "looplang_py.h"
#include "looplang_rs.h"
#include "looplang_ts.h"

namespace rw::loopfacts
{

inline constexpr std::array<const LoopLang*, 4> kLoopLangs = { &cpp::kCpp, &py::kPython, &ts::kTypeScript, &rs::kRust };

// The table of language `l`, or null: no rows for it. Every table names a second language (its own when it has none), so an
// unknown language matches no table.
inline constexpr const LoopLang* loopLangOf( Lang l ) noexcept
{
    for( const LoopLang* t : kLoopLangs )
    {
        if( t->lang == l || t->alsoLang == l )
        {
            return t;
        }
    }
    return nullptr;
}

// What the cached snapshot's super-linear sites depend on: every table's language, status and revision.
inline std::uint64_t loopLangsSchemeFold()
{
    std::string bytes;
    for( const LoopLang* t : kLoopLangs )
    {
        bytes.append( langTag( t->lang ) ).push_back( static_cast<char>( '0' + static_cast<int>( t->status ) ) );
        bytes.append( std::to_string( t->revision ) ).push_back( ';' );
    }
    return hashutil::fnv1a64( bytes );
}

}   // namespace rw::loopfacts
