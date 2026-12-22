#pragma once

// firedlist.h — comma-joined lists: commaJoin over any range of strings ("a,b,c"; empty for none), and firedList, the reasons that
// FIRED in their fixed order — one spelling for every why= that names a set of flags (verbs_report.h healthWhyList's <h why=>,
// likely.h likelyWhyText's likely-to-change why=) and for ingest_valuerefs.h's directive list.

#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace rw
{

template <class Range>
inline std::string commaJoin( Range&& items )
{
    std::string out;
    for( const auto& item : items )
    {
        out += out.empty() ? "" : ",";
        out += item;
    }
    return out;
}

inline std::string firedList( std::span<const std::pair<bool, std::string_view>> reasons )
{
    return commaJoin( reasons | std::views::filter( []( const auto& r ) { return r.first; } )
                              | std::views::transform( []( const auto& r ) { return r.second; } ) );
}

} // namespace rw
