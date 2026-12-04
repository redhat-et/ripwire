// impactptrrows.h — IMPACT-POINTER-TAIL's row renderer (impactptrswitch.h holds the rule and the switch): the rows of a cut --impact
// window past its full rows, as one <t p=FILE sym=name:L,name:L/> row per file. ONE renderer for the CLI answer (verbs_navigate.h
// emitImpactXml) and its MCP twin (mcpverbs.h), so the two surfaces cannot spell the pointer rows differently.
#pragma once

#include <algorithm>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "memberowner.h"   // MemberOwners / qualifiedMemberName — n="Owner.name", as the <s> row spells it
#include "sarif.h"         // sarif::rootRelativeUri — the <s> row's root-relative p=
#include "serialize.h"     // escapeXml

namespace rw::impactptr
{

// `rows` are the window's rows past its full rows, in window order. Files go in the order of their first row there (the window's own
// depth -> production -> rank order), each file's names in row order, each name as name:L. "" when `rows` is empty.
[[nodiscard]] inline std::string pointerRowsXml( const IngestResult& ing, std::span<const NodeId> rows, const MemberOwners& owners, bool singleRoot,
                                                 std::string_view rootPrefix )
{
    std::vector<std::uint32_t> fileOrder;   // distinct fileIds, first-row order (at most a window's worth)
    for( const NodeId n : rows )
    {
        if( std::find( fileOrder.begin(), fileOrder.end(), ing.symbols[ n ].fileId ) == fileOrder.end() )
        {
            fileOrder.push_back( ing.symbols[ n ].fileId );
        }
    }
    std::vector<char> esc;
    std::string       out;
    for( const std::uint32_t fileId : fileOrder )
    {
        std::string syms;
        for( const NodeId n : rows )
        {
            const Symbol& s = ing.symbols[ n ];
            if( s.fileId == fileId )
            {
                syms.append( syms.empty() ? "" : "," ).append( qualifiedMemberName( owners, s ) ).append( ":" ).append( std::to_string( s.line ) );
            }
        }
        const std::string_view rp = singleRoot ? sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix ) : std::string_view( ing.files[ fileId ] );
        out.append( "<t p=\"" ).append( escapeXml( rp, esc ) ).append( "\" sym=\"" ).append( escapeXml( syms, esc ) ).append( "\"/>" );
    }
    return out;
}

}   // namespace rw::impactptr
