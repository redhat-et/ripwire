// impactptrrows.h — IMPACT-POINTER-TAIL's row renderer (impactptrswitch.h holds the rule and the switch): the rows of a cut --impact
// window past its full rows, as one <t p=FILE sym=name:L,name:L/> row per file. ONE renderer for the CLI answer (verbs_navigate.h
// emitImpactXml) and its MCP twin (mcpverbs.h), so the two surfaces cannot spell the pointer rows differently.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "nextverb.h"       // nextFlag / pagedNext — rows_next=, the one pasteable call that serves the <t> rows full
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

// rows_next=: the ONE pasteable call that serves exactly the rows the <t> rows name — the window's [fullEnd, end) — as full <s>
// rows (a spelled --limit never folds, impactptrswitch.h fullRowsEnd). "" when no <t> row rides (fullEnd == end). `selector` is
// the --impact selector as typed; `scopeFlags` the crawl-scope flags the run was given (crawlscopeflags.h crawlScopeFlags, each with its
// leading space; CodeRabbit #1009 #6: without them a pasted rows_next= under --exclude / --ignore-tests indexed another file set).
// all_next= is not this call: it lists the whole reach, columnar.
[[nodiscard]] inline std::string rowsNext( std::string_view selector, std::size_t fullEnd, std::size_t end, std::string_view scopeFlags = {} )
{
    if( fullEnd >= end )
    {
        return {};
    }
    return pagedNext( nextFlag( "--impact=", selector ) + std::string( scopeFlags ), static_cast<int>( end - fullEnd ), fullEnd );
}

// IMPACT-NEXT (PAGE1-AUDIT lane 5, 2026-12-23): the root next= of a CUT window continues the answer's OWN rows — the --offset page
// that starts where this page's full rows end (`nextOffset`, the root's next_offset=), keeping a spelled --limit and the crawl-scope
// flags. Until this, a cut page's next= named the safe-delete read, a different verb, while its rows went on in rows_next=/all_next=
// (PAGE1-AUDIT §1.3: "the agent pastes next= and gets a different verb"). Chained from page to page, these calls walk the whole
// reach. "" when this page holds the last row (`nextOffset` >= `total`): the root's next= then keeps its other follow-ups.
// The full legend's clause for it, exactly when the window is cut past this page's rows (`cutPastPage`); the opener's "the safe-delete
// read" stays true of every uncut answer, so the pinned uncut legends do not move.
inline constexpr std::string_view kRowsContinueLegend = "next= on a cut window: the offset= call for the next page of these rows. ";
[[nodiscard]] inline std::string_view rowsContinueLegend( bool cutPastPage ) noexcept
{
    return cutPastPage ? kRowsContinueLegend : std::string_view();
}

[[nodiscard]] inline std::string rowsContinue( std::string_view selector, std::size_t nextOffset, std::size_t total, int pageLimit,
                                               std::string_view scopeFlags = {} )
{
    if( nextOffset >= total )
    {
        return {};
    }
    return pagedNext( nextFlag( "--impact=", selector ) + std::string( scopeFlags ), pageLimit, nextOffset );
}

}   // namespace rw::impactptr
