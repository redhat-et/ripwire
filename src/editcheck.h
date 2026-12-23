#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include "infra/sortutil.h"   // sortUnique
#include <string_view>       // %.*s (precision, pointer) collapses to one view


// editcheck.h — the shared contract-comparison core behind --edit-check=SYM (CLI, B11/L5) and the MCP
// edit_check verb (L4). "Did MY edit change a contract someone depends on", at
// edit time, for ONE symbol — compares the WORKING-TREE symbol against the git-HEAD baseline
// (computeHeadSnapshot — the SAME qheadsnap/qsnap cache family --quality-delta's auto-baseline uses, so a
// warm run is a cache-blob read, never a fresh git-archive/ingest/clone-detection pass). main.cpp's
// runEditCheck() and mcpverbs.h's editCheckText() both call editCheckBundleText() below for an
// ALREADY-RESOLVED focus symbol — symbol resolution + the "not found" message stay with each caller (the
// CLI's did-you-mean suggestion vs the MCP verb's plain not-found are presentation, not computation).
//
// Included BEFORE mcp.h in main.cpp so mcpverbs.h can reach editCheckBundleText() — self-contained (its own
// #includes only) so include ORDER elsewhere in main.cpp never matters to it.

#include "model.h"
#include "nextverb.h"     // P3 (L7): next= on the root
#include "graph.h"
#include "serialize.h"     // escapeXml / symTag
#include "quality.h"        // computeHeadSnapshot / baselineCanonId (publicapi::apiByNode via publicapi.h) — the SAME qheadsnap/qsnap cache family --quality-delta uses
#include "arch.h"           // fnv1a64
#include "gitstamp.h"       // r26-stamp Task A: gitstamp::atAttr — the at="<sha>[+dirty]" root anchor
#include "graphlegend.h"    // §H4 §3.4: the shared counts_floor= marker + floor/counting-unit legend tail
#include "compactlegend.h"
#include "pageview.h"       // LB-G: pageWindow / effectiveRowCap / pagingDisclosure — the ONE paging vocabulary
#include "editcheckdecl.h"   // the C/C++ declaration/definition identity: editCheckTieDeclaration / editCheckDeclDefaults
#include "editcheckarity.h"   // the accepted ARITY RANGE per definition: the family shape + the C/C++/Rust/Go signature reader
#include "valuerefs.h"      // CALLSITE-AT: VrRender / vrPath — the one root-relative file spelling a site token shares with <vr> rows
#include "sitetokens.h"     // SITES-SHORT: siteTokensFor — a site in the row's own file is a bare line, any other the full file:line
#include "sourcelines.h"    // PAGE1-SITES: sourceLinesOf — the call line of each caller site
#include "likely.h"         // LIKELY TO CHANGE TOO: likelyPartners — the <lk> rows --task adds

#include <algorithm>
#include <compare>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace rw
{

// the contract-comparison result (was/now only meaningful when status=="contract-change"). POD, no default
// member initializers — editCheckContractVsHead value-initializes it (`{}`), and an in-class initializer
// would generate an implicit-ctor symbol the quality-delta dead-code kind false-flags.
struct EditCheckContract
{
    const char*   status;
    std::uint32_t wasParams;
    std::uint32_t nowParams;
    std::uint32_t wasDefs;      // baseline overload-set CARDINALITY (quality::Snapshot::defsBySym) — the one
    std::uint32_t nowDefs;      //   baseline fact a MAX cannot express; see editCheckVerdict for why it exists
    bool          wasPublic;
    bool          nowPublic;
    bool          defsUnmeasured;   // the baseline carried no definition COUNT: that fact is not compared (defs_unmeasured="1")
    // The DISCLOSE sink for a comparison that cannot be made, in whole or in part: the emitter prints what it sets.
    enum class DisclosureWhy : std::uint8_t
    {
        NoHeadBaseline,           // no git HEAD: status="no-baseline", nothing claimed
        BaselineDefsCountMissing, // a snapshot with no definition count for the key (a cache defect): that dimension is skipped
    };
    void disclose( DisclosureWhy why ) noexcept
    {
        switch( why )
        {
            case DisclosureWhy::NoHeadBaseline:           status = "no-baseline"; break;
            case DisclosureWhy::BaselineDefsCountMissing: defsUnmeasured = true; wasDefs = nowDefs; break;
        }
    }
};

// the overload set sharing `focus`'s DEFINITION SITE (same file + scope + name) — the was/now comparison MUST
// be MAX-aggregated over this set, never read off `focus` alone (the B10 overload trap).
//
// §A6a — the file id is part of the key, not decoration: canonicalId() degrades to the BARE NAME whenever no
// scope is known (free functions, and every language whose scope we do not capture), so a canonId-only test
// unions three unrelated free functions named `empty` in three different files into one "overload set" and
// reports one contract for all of them. Two definitions are one contract only when they share a file AND a
// scope — which is exactly what the `file:name` selector can pick out.
//
// The CONTRACT ID a definition folds under is its canonical id minus an Elixir `name/N` arity. Elixir keys a
// callable by arity, so run/1 and run/2 are two canonical ids — two entities — but ONE contract at one
// definition site, exactly as C++ overloads of `f` are, and a widened arity is the very change this verb
// exists to report (PR #81 review item 4: run(x) -> run(x, y) answered "new-symbol" with 0 callers;
// test/elixirnamearitycheck.sh arm C). Every other language: the canonical id itself, unchanged.
inline std::string_view editCheckContractId( const std::string& canon, const Symbol& s ) noexcept
{
    return s.lang == Lang::Elixir ? elixirBaseName( canon ) : std::string_view( canon );
}

inline std::vector<NodeId> editCheckOverloadSet( const IngestResult& ing, const Graph& g, NodeId focus )
{
    std::vector<NodeId> overloadNodes;
    if( focus < g.canonId.size() && !g.canonId[ focus ].empty() )
    {
        const std::string_view focusContract = editCheckContractId( g.canonId[ focus ], ing.symbols[ focus ] );
        for( NodeId i = 0; i < ing.symbols.size(); ++i )
        {
            if( i < g.canonId.size() && !g.canonId[i].empty() && ing.symbols[i].fileId == ing.symbols[ focus ].fileId
                && editCheckContractId( g.canonId[i], ing.symbols[i] ) == focusContract )
            {
                overloadNodes.push_back( i );
            }
        }
    }
    if( overloadNodes.empty() )
    {
        overloadNodes.push_back( focus ); // degrade: no canonId — treat focus alone as its own set
    }
    return overloadNodes;
}

// XF-QUALIFIED-ENDPOINTS: a SCOPE-LESS grammar (TS/JS, langfacts.h containmentOwners) stores no owner, so its canonical id
// carries none and editCheckOverloadSet unions `Alpha.run` with a same-file `Beta.run` (or `ns.make` with `other.make`): the
// contract and its callers then answered about a definition the selector did not name. When the selector names an owner or
// module (graph.h splitWrittenSpec: a prefix before the leaf; `a.ts:run` names none), the set keeps only the members the
// selector itself resolves to (resolveAllByNameQualified, every tier). A bare or file:name selector, a focus with a stored
// scope (its canonical id already holds the owner), or a selector whose matches miss the focus keeps the set unchanged.
inline std::vector<NodeId> editCheckOwnerNarrowed( const IngestResult& ing, std::vector<NodeId> overloadNodes, NodeId focus, std::string_view selector )
{
    if( overloadNodes.size() < 2 || !ing.symbols[ focus ].scope.empty() || !splitWrittenSpec( selector ) )
    {
        return overloadNodes;
    }
    std::vector<NodeId> named = resolveAllByNameQualified( ing, selector );
    std::sort( named.begin(), named.end() );
    if( !rw::sortutil::binarySearch( named.begin(), named.end(), focus ) )
    {
        return overloadNodes;
    }
    std::erase_if( overloadNodes, [ & ]( NodeId id ) { return !rw::sortutil::binarySearch( named.begin(), named.end(), id ); } );
    return overloadNodes;
}

// The C/C++ declaration/definition identity (one contract, the declaration's defaults) lives in editcheckdecl.h.

// ── §A6a: the DISTINCT contracts one --edit-check selector matched ───────────────────────────────────────
// A contract is per definition site. --callers may honestly UNION the callers of every overload (it says so:
// defs="3"); this verb may not — "did I break a contract?" answered about a definition the agent never edited
// is worse than no answer, because status="unchanged" reads as reassurance. So a selector that matches more
// than one definition SITE is REFUSED, and the refusal hands back the spellings that pick one.
//
// The group key is (file, scope) — see editCheckOverloadSet on why canonId alone is not enough — with ONE exception for
// the post-hoc verb: a C/C++ declaration group folds into the definition group it provably declares (editCheckFoldDeclGroups,
// the identity rule in editcheckdecl.h), because a prototype and its definition are one contract. `spelling` is what the
// caller should retype: `file:name` when that file holds exactly one group, else the canonical id (both resolve through
// resolveAllByNameQualified), verified by editCheckRoundTripSpelling.
struct EditCheckGroup
{
    NodeId      focusNode;     // the group's tower-front member — its orientation node. resolveFocus picks the SAME node
                               // from these matches EXCEPT where its C/C++ body-yield (graph.h) moves to the first bodied
                               // same-scope member later in the group: a prototype beside its definition in one file keeps
                               // the declaration here while the single-pick verbs answer at the definition. No answer is
                               // wrong — editCheckOverloadSet unifies the contract from either node.
    std::string spelling;      // a selector that resolves to THIS group and no other (when `unique`)
    bool        declOnly;      // only C/C++ declarations, beside a group that holds a definition: never offered (M2)
    bool        unique;        // `spelling` was verified to resolve to this group alone
};

// The (file, contract) KEYS of a match list with each key's members, in first-seen order: the name/file tier of
// resolveAllByNameQualified comes back TOWER-ordered (applyNameTower), its early canonical-id tier ascends by id and its
// Scope::name tier by symbolContentKey, so members[i][0] is group i's tower front on the name path — a POSITION, not a guarantee of the lowest id, which is
// why editCheckRoundTripSpelling compares membership rather than first elements.
struct EditCheckGroupKeys
{
    std::vector<std::pair<std::uint32_t, std::string>> keys;
    std::vector<std::vector<NodeId>>                   members;
};

// How the groups fold: `decls` is the post-hoc verb's identity rule (editCheckFoldDeclGroups) and the stale-pair fold after
// it; `moved` is the C++ stale pair's git proof (editCheckStaleProofFor) — without it a C++ declaration never stale-pairs.
struct EditCheckFold
{
    bool                decls = false;
    EditCheckStaleProof moved;
};

inline bool editCheckDeclOnlyGroup( const IngestResult& ing, const std::vector<NodeId>& members )
{
    return std::all_of( members.begin(), members.end(), [ & ]( NodeId m )
                        { return langCompatible( ing.symbols[m].lang, Lang::C ) && !isDefinitionNotDeclaration( ing.symbols[m] ); } );
}

// THE FOLD (2026-10-01, the identity rule in editcheckdecl.h): a group made only of C/C++ declarations is dropped when
// every one of them DECLARES (editCheckTieDeclaration) a definition in the match list AND all of those definitions sit in
// ONE other group — the declaration and its definition are then one contract, answered at the definition. A declaration
// that declares nothing in the list, or definitions in two groups (one header, a posix.cpp and a win.cpp), keeps its
// group: those are distinct contracts and the refusal still counts them.
// The ONE group every declaration of group `groupIndex` declares into, or groupCount when some declaration declares
// nothing in the list or the declarations land in two groups. `declares( decl, def )` is the identity rule's verdict.
template <class Declares>
inline std::size_t editCheckDeclTargetGroup( const IngestResult& ing, const EditCheckGroupKeys& gk, std::size_t groupIndex, Declares& declares )
{
    const std::size_t groupCount = gk.keys.size();
    std::size_t       target     = groupCount;
    for( NodeId decl : gk.members[ groupIndex ] )
    {
        bool declaresAny = false;
        for( std::size_t other = 0; other < groupCount; ++other )
        {
            const bool hits = other != groupIndex && std::any_of( gk.members[ other ].begin(), gk.members[ other ].end(), [ & ]( NodeId def )
            {
                return isDefinitionNotDeclaration( ing.symbols[ def ] ) && declares( decl, def );
            } );
            if( hits && target != groupCount && target != other )
            {
                return groupCount;   // definitions in two groups: two contracts, nothing to fold into
            }
            target      = hits ? other : target;
            declaresAny = declaresAny || hits;
        }
        if( !declaresAny )
        {
            return groupCount;
        }
    }
    return target;
}

// The fold's verdict for every group: the index of the group it folds into, or its own index when it is kept. ONE rule
// with two readers: editCheckFoldDeclGroups below drops the folded groups (a prototype and its definition are one
// contract), and defattrib.h's definition groups (the per-row attribution of --callers/--callees/--impact) join a folded
// declaration to the definition it declares — so "which declarations are this definition" cannot mean two things.
// A pair is tried only when editCheckTieCandidate (parser fields alone) admits it, so a definition's signature is read
// only for a declaration that could declare it.
// `sources` holds the texts (and their scope indexes) the pairs read: a caller that runs a second pass over the same
// matches (defattrib.h defGroupsOf, then defGroupUntied) passes one, so each file is read and lexed once for both.
inline std::vector<std::size_t> editCheckDeclFoldTargets( const IngestResult& ing, const EditCheckGroupKeys& gk, EditCheckSources& sources )
{
    const std::size_t        groupCount = gk.keys.size();
    std::vector<std::size_t> target( groupCount );
    for( std::size_t groupIndex = 0; groupIndex < groupCount; ++groupIndex )
    {
        target[ groupIndex ] = groupIndex;
    }
    if( groupCount < 2 )
    {
        return target;
    }
    std::deque<std::pair<NodeId, EditCheckSignature>> defSigs;   // each definition's signature, read once (a deque: stable refs)
    const auto defSigOf = [ & ]( NodeId def ) -> const EditCheckSignature&
    {
        const auto at = std::find_if( defSigs.begin(), defSigs.end(), [ def ]( const auto& entry ) { return entry.first == def; } );
        if( at != defSigs.end() )
        {
            return at->second;
        }
        defSigs.emplace_back( def, editCheckSignatureOf( sources, ing.symbols[ def ] ) );
        return defSigs.back().second;
    };
    const auto declares = [ & ]( NodeId decl, NodeId def )
    {
        return editCheckTieCandidate( ing.symbols[ decl ], ing.symbols[ def ] )
            && editCheckTieDeclaration( ing, sources, decl, def, defSigOf( def ) ).tie == EditCheckTie::Declares;
    };
    for( std::size_t groupIndex = 0; groupIndex < groupCount; ++groupIndex )
    {
        if( editCheckDeclOnlyGroup( ing, gk.members[ groupIndex ] ) )
        {
            const std::size_t into = editCheckDeclTargetGroup( ing, gk, groupIndex, declares );
            target[ groupIndex ] = into < groupCount ? into : groupIndex;
        }
    }
    const bool targetsKept = std::all_of( target.begin(), target.end(), [ & ]( std::size_t t ) { return t < groupCount && target[ t ] == t; } );
    ENSURES( targetsKept, "a folded group names a kept one (a fold target holds a definition, so it never folds itself)" );
    return target;
}

inline std::vector<std::size_t> editCheckDeclFoldTargets( const IngestResult& ing, const EditCheckGroupKeys& gk )
{
    EditCheckSources sources( ing, EditCheckSpliced{} );
    return editCheckDeclFoldTargets( ing, gk, sources );
}

// THE STALE-PAIR FOLD (EDIT-CHECK-ARITY), after the identity fold: when ONE group holds definitions and every other group
// is only declarations that each stale-pair (editcheckdecl.h editCheckStalePair) with one of its definitions, those are the
// definition's own declarations left at the old parameter list — one symbol, answered at the definition, and the answer
// names the declaration (editCheckStaleDecls, decl_pair=). Two definition groups, or a declaration that pairs with none,
// keep every group: distinct contracts, still refused.
inline void editCheckFoldStaleDeclGroups( const IngestResult& ing, EditCheckGroupKeys& gk, const EditCheckStaleProof& moved )
{
    std::size_t defGroup = gk.keys.size();
    for( std::size_t groupIndex = 0; groupIndex < gk.keys.size(); ++groupIndex )
    {
        if( !editCheckDeclOnlyGroup( ing, gk.members[ groupIndex ] ) )
        {
            if( defGroup != gk.keys.size() )
            {
                return;   // two definition groups: two contracts
            }
            defGroup = groupIndex;
        }
    }
    if( gk.keys.size() < 2 || defGroup == gk.keys.size() )
    {
        return;
    }
    EditCheckSources            sources( ing, EditCheckSpliced{} );
    const std::vector<NodeId>&  defs = gk.members[ defGroup ];
    for( std::size_t groupIndex = 0; groupIndex < gk.keys.size(); ++groupIndex )
    {
        for( NodeId decl : gk.members[ groupIndex ] )
        {
            const bool paired = groupIndex == defGroup
                             || std::any_of( defs.begin(), defs.end(), [ & ]( NodeId def ) { return editCheckStalePair( ing, sources, decl, def, moved ); } );
            if( !paired )
            {
                return;
            }
        }
    }
    EditCheckGroupKeys kept;
    kept.keys.push_back( gk.keys[ defGroup ] );
    kept.members.push_back( gk.members[ defGroup ] );
    gk = std::move( kept );
}

// The declarations that stale-pair with a member of the overload set (the bare-name fold above, and the qualified spelling
// alike): what decl_pair= / decl_params= name. Ascending node id; empty for every symbol whose declarations match it.
// CodeRabbit #856: the preview's spans index the spliced bytes, so its signatures are read from them (`spliced`, empty on the
// post-hoc verb); and a declaration that DECLARES a member of the set under the identity rule (a header declaring the whole
// overload set `scale( int )` / `scale( int, int )`) is that member's own, never another member's stale one.
inline std::vector<NodeId> editCheckStaleDecls( const IngestResult& ing, std::span<const NodeId> overloadNodes, const EditCheckSpliced& spliced,
                                                const EditCheckStaleProof& moved )
{
    std::vector<NodeId> stale;
    if( overloadNodes.empty() || !langCompatible( ing.symbols[ overloadNodes[0] ].lang, Lang::C ) )
    {
        return stale;
    }
    EditCheckSources       sources( ing, spliced );
    const std::string_view name     = ing.symbols[ overloadNodes[0] ].name;
    const auto             declares = [ & ]( NodeId cand )
    {
        return std::any_of( overloadNodes.begin(), overloadNodes.end(), [ & ]( NodeId def )
        {
            return editCheckTieCandidate( ing.symbols[ cand ], ing.symbols[ def ] )
                && editCheckTieDeclaration( ing, sources, cand, def, editCheckSignatureOf( sources, ing.symbols[ def ] ) ).tie == EditCheckTie::Declares;
        } );
    };
    for( NodeId cand = 0; cand < ing.symbols.size(); ++cand )
    {
        if( ing.symbols[ cand ].name == name
            && std::any_of( overloadNodes.begin(), overloadNodes.end(), [ & ]( NodeId def ) { return editCheckStalePair( ing, sources, cand, def, moved ); } )
            && !declares( cand ) )
        {
            stale.push_back( cand );
        }
    }
    return stale;
}

inline void editCheckFoldDeclGroups( const IngestResult& ing, EditCheckGroupKeys& gk )
{
    const std::size_t groupCount = gk.keys.size();
    if( groupCount < 2 )
    {
        return;
    }
    const std::vector<std::size_t> target = editCheckDeclFoldTargets( ing, gk );
    EditCheckGroupKeys              kept;
    for( std::size_t groupIndex = 0; groupIndex < groupCount; ++groupIndex )
    {
        if( target[ groupIndex ] != groupIndex )
        {
            continue;   // folded into the definition group it declares
        }
        kept.keys.push_back( gk.keys[ groupIndex ] );
        kept.members.push_back( gk.members[ groupIndex ] );
    }
    ENSURES( !kept.keys.empty() );   // a folded group always names a kept one as its target
    gk = std::move( kept );
}

inline EditCheckGroupKeys editCheckGroupKeys( const IngestResult& ing, const Graph& g, std::span<const NodeId> matches, const EditCheckFold& fold )
{
    EditCheckGroupKeys gk;
    for( NodeId m : matches )
    {
        if( m >= ing.symbols.size() )
        {
            continue;
        }
        const std::uint32_t fileId = ing.symbols[m].fileId;
        const std::string   canon( editCheckContractId( ( m < g.canonId.size() ) ? g.canonId[m] : ing.symbols[m].name, ing.symbols[m] ) );
        const auto          at = std::find( gk.keys.begin(), gk.keys.end(), std::make_pair( fileId, canon ) );
        if( at != gk.keys.end() )
        {
            gk.members[ std::size_t( at - gk.keys.begin() ) ].push_back( m );
            continue;
        }
        gk.keys.emplace_back( fileId, canon );
        gk.members.push_back( { m } );
    }
    if( fold.decls )
    {
        editCheckFoldDeclGroups( ing, gk );
        editCheckFoldStaleDeclGroups( ing, gk, fold.moved );
    }
    return gk;
}

// E2 (2026-10-01): every spelling the refusal prints must be ACCEPTED when it is pasted back. `file:name` failed that
// for a header whose declaration the file:name tier widens to its definitions (#63): `./lib.h:scale` re-resolved to
// the declaration AND the definition and was refused again. So each shown spelling is re-resolved here and must land on
// exactly this group; otherwise the canonical id, then the `@FILE:LINE` seed (one place, one symbol) is tried. A
// cwd-spelled path the file tier would read as a substring of another (`./lib.cpp` inside `./sub/lib.cpp`) now names
// its own file exactly (graph.h preferExactFile), so it round-trips. The comparison is ORDER-INDEPENDENT on purpose: the
// tiers re-resolve in different orders (canonical id ascends by id, the name tier is tower-ordered), so the proof that a
// spelling lands on THIS group is that the one rebuilt group CONTAINS the focus node — its (file, contract) key is derived
// from that node, so containment pins the group whatever the arrival order. When nothing does — a line holding two
// definitions — `unique` stays false and the refusal SAYS so beside that spelling, never offering it as the example.
constexpr std::size_t kEditCheckSpellingsShown = 6;

inline void editCheckRoundTripSpelling( const IngestResult& ing, const Graph& g, EditCheckGroup& group, const std::string& canon,
                                        const EditCheckFold& fold )
{
    const Symbol&            s = ing.symbols[ group.focusNode ];
    std::vector<std::string> tries{ group.spelling };
    if( canon != s.name && canon != group.spelling )
    {
        tries.push_back( canon );
    }
    tries.push_back( "@" + ing.files[ s.fileId ] + ":" + std::to_string( s.line ) );
    for( const std::string& spelling : tries )
    {
        const std::vector<NodeId> again = resolveAllByNameQualified( ing, spelling );
        const EditCheckGroupKeys  gk    = editCheckGroupKeys( ing, g, again, fold );
        if( gk.keys.size() == 1 && std::find( gk.members[ 0 ].begin(), gk.members[ 0 ].end(), group.focusNode ) != gk.members[ 0 ].end() )
        {
            group.spelling = spelling;
            group.unique   = true;
            return;
        }
    }
}

// `fold.decls` is the post-hoc verb's identity rule (editCheckFoldDeclGroups); the pre-apply preview and the other
// readers of these groups (the write verbs, --slice) keep one group per (file, scope), so their answers are unchanged.
inline std::vector<EditCheckGroup> editCheckGroups( const IngestResult& ing, const Graph& g, std::span<const NodeId> matches,
                                                    const EditCheckFold& fold = {} )
{
    const EditCheckGroupKeys    gk = editCheckGroupKeys( ing, g, matches, fold );
    const bool                  anyDefinition = !std::all_of( gk.members.begin(), gk.members.end(),
                                                              [ & ]( const std::vector<NodeId>& members ) { return editCheckDeclOnlyGroup( ing, members ); } );
    std::vector<EditCheckGroup> groups;
    for( const std::vector<NodeId>& members : gk.members )
    {
        // M2: a declaration-only group beside a definition is never offered — its own answer has no call edges
        groups.push_back( EditCheckGroup{ members.front(), std::string{}, anyDefinition && editCheckDeclOnlyGroup( ing, members ), false } );
    }

    // the spelling: file:name is the form an agent can paste from any p="file:line" row, so prefer it and fall
    // back to the canonical id only where the file alone cannot separate two scopes — and NOT even then when
    // the canonical id has degraded to the bare name (a scope-less definition), which disambiguates nothing.
    for( std::size_t groupIndex = 0; groupIndex < groups.size(); ++groupIndex )
    {
        const Symbol&      s            = ing.symbols[ groups[ groupIndex ].focusNode ];
        const std::string& canonOfThis  = gk.keys[ groupIndex ].second;
        std::size_t        groupsInFile = 0;
        for( const auto& [fileId, canon] : gk.keys )
        {
            if( fileId == s.fileId )
            {
                ++groupsInFile;
            }
        }

        const bool fileIsEnough = ( groupsInFile == 1 ) || ( canonOfThis == s.name );
        groups[ groupIndex ].spelling = fileIsEnough ? ing.files[ s.fileId ] + ":" + s.name : canonOfThis;
    }
    // only a refusal prints spellings, and only the first kEditCheckSpellingsShown OFFERED ones
    for( std::size_t groupIndex = 0, offered = 0; groups.size() > 1 && groupIndex < groups.size() && offered < kEditCheckSpellingsShown; ++groupIndex )
    {
        if( !groups[ groupIndex ].declOnly )
        {
            editCheckRoundTripSpelling( ing, g, groups[ groupIndex ], gk.keys[ groupIndex ].second, fold );
            ++offered;
        }
    }
    return groups;
}

// A spelling as the CLI reader pastes it: wrapped in single quotes when it holds a byte a shell would split or expand
// on (a path with a space). The MCP form (`symbol=`) is a JSON string and is never quoted.
inline std::string editCheckPasteable( std::string_view exampleForm, const std::string& spelling )
{
    const bool cli  = !exampleForm.empty() && exampleForm.front() == '-';
    const bool safe = std::all_of( spelling.begin(), spelling.end(), []( char c )
                                   { return namesplit::isIdentChar( c ) || std::string_view( "./:@#+,=-~%" ).find( c ) != std::string_view::npos; } );
    if( !cli || safe )
    {
        return spelling;
    }
    std::string quoted = "'";
    for( const char c : spelling )
    {
        quoted += ( c == '\'' ) ? std::string( "'\\''" ) : std::string( 1, c );
    }
    return quoted + "'";
}

// The ONE ambiguity refusal both surfaces print, so the CLI and the MCP verb cannot drift apart: name what is
// ambiguous, say how many contracts it matched and why this verb cannot union them, list the spellings that
// pick one, and give one as a ready-to-run example. `exampleForm` is the surface's own retry syntax
// ("--edit-check=" for the CLI, "symbol=" for MCP). The listing is CAPPED — a name with forty definitions is
// a wall of text, and the count already tells the reader how many were left unsaid.
//
// §B4.1 — the message carries TWO DIFFERENT quantities and used to print `groups.size()` for both. They are
// not the same number: `groups` is the per-(file,scope) COLLAPSED count (the contracts this verb would have
// to choose between), while `definitionCount` is resolveAllByNameQualified's match count — exactly what
// --callers/--uses/--impact put in their `defs=`. The two diverge the moment one file holds two same-named
// defs (on this repo: 53 contracts, 58 definitions), and the refusal was then making a CHECKABLE FALSE CLAIM
// about a sibling verb's output, which is the worst kind of wrong — an agent can act on it without re-running
// anything. Each number now carries the noun it actually is. definitionCount >= groups.size() always
// (collapsing distinct matches into a group can never invent one), which is asserted rather than assumed.
//
// M2 (review of the declaration fold): a declaration-only contract beside a definition is COUNTED, never offered — its
// own answer reads callers="0" while the definition holds the calls, a false reassurance. A spelling that could not be
// verified unique says so, and is never the example; with no verified spelling there is no example at all.
// The offered half of the refusal: the first kEditCheckSpellingsShown offered spellings (declaration-only ones are counted,
// never listed), how many more there are, and the example — the first VERIFIED spelling, or none.
struct EditCheckOffer
{
    std::string        list;
    const std::string* example;
    std::size_t        more;
    std::size_t        declOnly;
};

inline EditCheckOffer editCheckOffer( std::span<const EditCheckGroup> groups, std::string_view exampleForm )
{
    EditCheckOffer offer{};
    std::size_t    shown = 0;
    for( const EditCheckGroup& group : groups )
    {
        offer.declOnly += group.declOnly ? 1u : 0u;
        const bool listed = !group.declOnly && shown < kEditCheckSpellingsShown;
        offer.more    += ( !group.declOnly && !listed ) ? 1u : 0u;
        if( listed )
        {
            offer.list   += ( shown++ ? ", " : "" ) + editCheckPasteable( exampleForm, group.spelling ) + ( group.unique ? "" : " [no selector names this contract alone]" );
            offer.example = ( offer.example == nullptr && group.unique ) ? &group.spelling : offer.example;
        }
    }
    return offer;
}

inline std::string editCheckAmbiguousMessage( std::string_view spec, std::span<const EditCheckGroup> groups,
                                              std::string_view exampleForm, std::size_t definitionCount )
{
    ASSUME( groups.size() > 1 );
    ASSUME( definitionCount >= groups.size() );

    const EditCheckOffer offer = editCheckOffer( groups, exampleForm );
    std::string msg = "'" + std::string( spec ) + "' is ambiguous — it matches " + std::to_string( definitionCount )
                    + " definitions in " + std::to_string( groups.size() ) + " distinct contracts, and a contract is per "
                      "definition SITE (--callers may union overloads and disclose defs=\""
                    + std::to_string( definitionCount ) + "\"; this verb cannot). Qualify one contract: " + offer.list;
    msg += offer.more ? " (+" + std::to_string( offer.more ) + " more contracts)" : std::string();
    msg += offer.declOnly ? " (+" + std::to_string( offer.declOnly ) + " declaration-only contract" + ( offer.declOnly > 1 ? "s" : "" )
                            + " not listed: a declaration has no call edges of its own, so its answer would read callers=\"0\" while a "
                              "definition of the name holds the calls)" : std::string();
    msg += offer.example ? " — e.g. " + std::string( exampleForm ) + editCheckPasteable( exampleForm, *offer.example )
                         : std::string( " — no listed spelling was verified unique" );
    return msg;
}

// compare the working-tree overload set's (MAX params, publicness) against the git-HEAD baseline snapshot.
// status is exactly one of unchanged / new-symbol / contract-change (see the CLI --edit-check doc comment in
// main.cpp for the full semantics). `root` MUST be spelled exactly as the caller's `ing`/`g` were built
// against — baselineCanonId keys are root-relative, so a mismatched root spelling manufactures phantom
// contract-changes (the same class of bug quality_delta's MCP verb already guards against).
//
// ── nowDefs: THE COMMENT INSIDE ONCE DESCRIBED A LOOP THAT DID NOT EXIST (fixed 2026-09-03, F-01) ─────────
// `defs_was` has always come out of a PATH-QUALIFIED bucket (quality::qualityKey). `defs_now` used to be
// counted over `g.canonId[i] == g.canonId[focus]` across the WHOLE CORPUS, with no file intersection at all,
// under a comment asserting the opposite. canonicalId degrades a scope-less name to the BARE NAME, so the
// commonest shape in any repo — one bare name defined independently in two files (`init`, `run`, `read`) —
// made the two sides bucket differently and reported `status="contract-change" change="defs" defs_was="1"
// defs_now="2"` on a tree byte-identical to its own HEAD. That headline word is the verb's whole value, and
// it was lying on the simplest possible fixture; every gate arm that existed used one file per name, which
// is exactly why none of them saw it (test/editcheckcheck.sh arm (j) is that fixture, Python and C++).
//
// The count is now taken under computeSnapshot's OWN KEY, behind the same "has a canonical id" presence gate
// that loop uses, rather than under a second rule that has to be ARGUED equal to it. `overloadNodes.size()`
// would give the same answer today — canonicalId degrades exactly when the scope is empty, so (fileId,
// canonId) equality and (path, scope, name) equality coincide — but that is a claim about a function in
// another header, i.e. the same kind of seam rule the publicness fold inside deliberately refuses to rest on.
// THE C++ STALE PAIR'S PROOF (editcheckdecl.h editCheckStalePair, CodeRabbit #856): the definition moved off the declaration's
// list since HEAD — HEAD's parameter count under the definition's own baseline key (the MAX over that site's overloads, the same
// key and fold editCheckContractVsHead reads) is the declaration's, and the tree's definition no longer has it. The HEAD
// snapshot is read once, on the first C++ pair that asks (the same qsnap cache editCheckContractVsHead hits); no git HEAD
// proves nothing.
inline EditCheckStaleProof editCheckStaleProofFor( std::string root, std::size_t maxFileBytes, std::vector<std::string> excludes )
{
    struct Head
    {
        bool              read = false;
        bool              ok   = false;
        quality::Snapshot snap;
    };
    auto head = std::make_shared<Head>();
    return [ root = std::move( root ), maxFileBytes, excludes = std::move( excludes ), head ]( const IngestResult& ing, NodeId def, std::uint16_t declParams )
    {
        if( !head->read )
        {
            auto [ snap, ok ] = quality::computeHeadSnapshot( root, nullptr, maxFileBytes, excludes );
            head->snap = std::move( snap );
            head->ok   = ok;
            head->read = true;
        }
        const auto at = head->ok ? head->snap.paramsBySym.find( quality::qualityKey( ing, def, root ) ) : head->snap.paramsBySym.end();
        return at != head->snap.paramsBySym.end() && at->second == declParams && ing.symbols[ def ].params != declParams;
    };
}

inline EditCheckContract editCheckContractVsHead( const IngestResult& ing, const Graph& g, const std::string& root,
                                                  std::size_t maxFileBytes, const std::vector<std::string>& excludes,
                                                  NodeId focus, std::span<const NodeId> overloadNodes )
{
    EditCheckContract res{};
    res.status  = "unchanged";
    // COUNTED UNDER THE BASELINE'S OWN KEY, not over `overloadNodes`, and the difference is the §A6a trap
    // recorded on editCheckOverloadSet — measured, on 118 of 953 sampled symbols of this repo, before it was
    // fixed. THE KEY MUST BE THE ONE computeSnapshot ACTUALLY STORED: since 2026-08-25 that is
    // quality::qualityKey (pathQualifiedKey), NOT hash(baselineCanonId). Deriving it independently here is
    // exactly how the two drifted — for the window between the key-space change and this line, every lookup
    // missed and --edit-check reported `new-symbol` for every symbol on a clean tree.
    //
    // `overloadNodes` is that same bucket, reached through g.canonId + fileId — a CONTRACT is per definition
    // SITE. Both sides are path-qualified, which is what makes them equal by construction on an unedited tree;
    // the doc comment above this function records the round in which that was true of the comment only.
    // `key` is hoisted here because it IS the loop's predicate; the baseline lookup below reads the same value.
    const std::uint64_t key = quality::qualityKey( ing, focus, root );   // the key computeSnapshot stored
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        if( i < g.canonId.size() && !g.canonId[i].empty() && quality::qualityKey( ing, i, root ) == key )
        {
            ++res.nowDefs;
        }
    }
    for( NodeId i : overloadNodes )
    {
        res.nowParams = std::max( res.nowParams, std::uint32_t( ing.symbols[i].params ) );
    }
    // §B11.3 — the WORKING-TREE side must fold the group exactly the way the BASELINE side folds it, or the
    // two numbers are answers to different questions. computeSnapshot takes the MAX of params over every node
    // sharing a baseline key and push_backs `publicApi` PER NODE (so presence in that sorted set is an OR over
    // the group). params was already MAX here; publicness was read off `focus` ALONE under a comment asserting
    // the two can never differ ("every overload shares the same file → same answer"). That assertion is true of
    // the old C/C++-only isPublicApi (a pure function of the file extension plus the Section kind) — but it
    // is a claim about a function in another header, i.e. exactly the kind of "the seam rule stated in a comment"
    // that rots. OR over the group instead: identical answer today, structurally symmetric with the snapshot
    // forever, and one fewer invariant to remember.
    const std::vector<std::uint8_t> publicByNode = publicapi::apiByNode( ing, root, overloadNodes );   // the snapshot's own decision
    for( NodeId i : overloadNodes )
    {
        res.nowPublic = res.nowPublic || publicByNode[i] != 0;
    }

    // HEAD baseline — the warm path MUST hit computeHeadSnapshot's own qsnap cache (the ≤100ms budget).
    auto [ base, baselineOk ] = quality::computeHeadSnapshot( root, nullptr, maxFileBytes, excludes );
    if( !baselineOk )
    {
        // 2026-09-06 stranger audit: a tarball, an export, any non-git tree used to answer "new-symbol" for a
        // symbol that plainly exists — a false contract claim whose only tell was a missing at=. No HEAD means
        // no comparison: say so, claim nothing.
        DISCLOSE( res, EditCheckContract::DisclosureWhy::NoHeadBaseline, "edit-check: no git HEAD baseline — status no-baseline" );
        return res;
    }
    if( base.locBySym.find( key ) == base.locBySym.end() )
    {
        res.status = "new-symbol";
        return res;
    }

    const auto pit = base.paramsBySym.find( key );
    res.wasParams  = ( pit == base.paramsBySym.end() ) ? 0u : pit->second;
    res.wasPublic  = rw::sortutil::binarySearch( base.publicApi.begin(), base.publicApi.end(), key );

    // the CARDINALITY of the baseline overload set — the one baseline fact none of the MAX-folded kinds can
    // express. computeSnapshot fills defsBySym in the same unconditional loop that fills locBySym, so a key
    // present in one is present in the other by construction; a blob where it is not is corrupt, and the
    // degrade is "claim no movement" (never a phantom contract-change out of a cache defect).
    const auto dit = base.defsBySym.find( key );
    if( dit == base.defsBySym.end() )
    {
        // the count cannot move the verdict (no phantom contract-change out of a cache defect), and the root says the
        // dimension was not compared, so an "unchanged" is never read as covering a removed overload
        DISCLOSE( res, EditCheckContract::DisclosureWhy::BaselineDefsCountMissing, "edit-check: baseline snapshot has no definition count for SYM — defs_was suppressed" );
    }
    else
    {
        res.wasDefs = dit->second;
    }

    res.status = ( res.wasParams != res.nowParams || res.wasPublic != res.nowPublic || res.wasDefs != res.nowDefs )
                 ? "contract-change" : "unchanged";
    return res;
}

// ── THE MAX FOLD'S SECOND CONSEQUENCE, AND WHY defs_was HAD TO EXIST ──────────────────────────────────────
// The MAX aggregation has TWO consequences and only the first is benign. ADDING a wider overload raises
// params_now with nothing broken — a false alarm, the one the legend used to name. REMOVING an overload whose
// parameter count is BELOW the max moves NEITHER number, because the max survives on both sides, while the
// call site that used the removed definition stops binding. status="unchanged" is then a false REASSURANCE
// out of the one verb whose whole value is that headline word — the worse of the two failures.
//
// WHY THE FIX IS defs_was AND NOT THE FLAGGED-CALLER COUNT — measured, because the obvious fix is wrong. The
// document already carries `incompatible=`, so "escalate whenever a caller is flagged" is one line. It is
// also a CATEGORY ERROR: status is a was-vs-now verdict and incompatible= is a property of the tree as it
// stands, computed against the CURRENT definitions from NAME-BASED call edges.
//
// RE-DERIVED, and the method matters because a differently-drawn population answers a different question.
// Population = every t="fn"/t="m" symbol of this repo addressed by its own CANONICAL ID (1378 of them), on a
// CLEAN tree — nothing edited, everything compiling. Before the implicit-receiver wildcard above: **19**
// carried a nonzero incompatible=. After it: **7**, all C++, and every one of the twelve that went away was
// the Python `self` off-by-one. The 7 that remain are the irreducible NAME-BINDING class — a receiver-
// qualified call to a same-named callee this tool does not index (a std/third-party method) resolves onto the
// one indexed definition and is then measured against the wrong arity. They are NOT a precision bug this verb
// can fix cheaply: a receiver-qualified suppression predicate was probed against the worst case and took
// `--edit-check=src/ingest.cpp:find` only from 151 flagged of 169 callers to 34 — carried forward from the
// probe that established it, NOT re-derived here, and recorded as such so the next reader knows which half of
// this paragraph is measured in-tree. Either way it trades a large false-positive rate for an unquantified
// false-NEGATIVE rate on the one signal that must not lie, so the honest move is the legend's, not a
// filter's. (The same three selectors are the gate's anchors: `src/ingest.cpp:find`
// 151/169, `src/notes.h:find` 41/171, `src/infra/svector.h:end` 5/265 — spelled `file:name`, which folds by file
// and so draws a WIDER caller set than the canonical-id form the sweep used.)
//
// Joining any of that into the headline would have moved a percent of an untouched tree to
// "contract-change". So the verdict joins only WAS-VS-NOW facts, and the third
// one is the overload set's CARDINALITY, which quality::Snapshot now carries (defsBySym) precisely because
// every other kind it stores is a MAX and a MAX cannot see a set shrink. On a clean tree defs_was == defs_now
// everywhere, so this adds no noise at all; on the removal it moves 2 -> 1 and carries the verdict.
//
// `broken-callers` therefore appears in change= only ALONGSIDE a was/now fact — never alone. It says "and a
// call site is flagged too", which is worth reading when the set demonstrably moved and is worth nothing when
// it did not. The residual, stated because a reader will look for it: an overload whose arity changes BELOW
// the max while the count stays (a 1-arg replaced by another 1-arg) moves nothing here either.
struct EditCheckVerdict
{
    const char* status;   // unchanged / new-symbol / contract-change / no-baseline — the DOCUMENT's headline
    std::string change;   // the evidence list, non-empty exactly when status == "contract-change"
};

inline EditCheckVerdict editCheckVerdict( const EditCheckContract& contract, std::size_t incompatibleCount )
{
    // new-symbol is not reassurance ABOUT A CONTRACT — there was none to compare against — so it is never
    // escalated and carries no change list. Its callers can still be flagged; that is the payload's job.
    if( std::string_view( contract.status ) == "new-symbol" || std::string_view( contract.status ) == "no-baseline" )
    {
        return EditCheckVerdict { contract.status, std::string {} };   // nothing to compare against: no evidence list
    }

    std::string change;
    const auto add = [ &change ]( const char* token ) { if( !change.empty() ) { change += ","; } change += token; };
    if( contract.wasParams != contract.nowParams )
    {
        add( "params" );
    }
    if( contract.wasPublic != contract.nowPublic )
    {
        add( "public" );
    }
    if( contract.wasDefs != contract.nowDefs )
    {
        add( "defs" );
    }
    // corroboration only, and only where something else already carried the verdict — see the note above for
    // the measurement that rules it out as a verdict-carrier of its own.
    if( !change.empty() && incompatibleCount > 0 )
    {
        add( "broken-callers" );
    }

    // the two derivations tied together so they cannot drift: editCheckContractVsHead's own status IS the
    // was/now half of exactly this expression, so the change list is empty exactly where that half said
    // unchanged.
    ASSUME( change.empty() == ( std::string_view( contract.status ) == "unchanged" ) );
    return EditCheckVerdict{ change.empty() ? "unchanged" : "contract-change", std::move( change ) };
}

// ── the implicit-RECEIVER wildcard, recognised here because ingest's own version cannot fire ──────────────
// A definition whose first parameter is a receiver the call site never writes: `params` counts it, the
// call-site argument count does not, so an EXACT-arity comparison is off by one — and off in the direction
// that manufactures a flag. ingest_metrics.h cc_paramShape already exempts this class, but it keys on
// `kind == SymKind::Method`, and Python's tags.scm has no `@definition.method` at all: every `def`, including
// one nested in a class, is captured as `@definition.function`. So the exemption is unreachable for Python —
// on this repo it could not fire on a single definition, and 12 of the 19 nonzero incompatible= counts on an
// untouched, compiling tree were exactly this shape (`self.m()` counted 0 args against a `def m( self )`
// counted 1 param).
//
// Recognised instead from the structural fact ingest DOES record: Python/Ruby capture the enclosing class as
// the definition's `scope` (P2-D Rule 1 for Python; rubyEnclosingScopeOf for Ruby, 2026-09-07 — before that
// arm no Ruby def carried a scope at all), so a non-empty scope in one of those languages means an implicit
// `self`/`cls`.
//
// The Ruby half of that predicate is BELT AND BRACES, not a live exemption, and saying so here is the point:
// Ruby's `def m(a)` has NO implicit receiver parameter — `params` and the call site's argument count already
// agree — so there is nothing to exempt, and in any case Ruby never reaches this disjunct. The caller test
// below short-circuits on `os.arityExact == 0` first, and `cc_paramShape`'s language gate
// (src/ingest_metrics.h) does not list Ruby, so every Ruby definition carries arityExact 0 and no Ruby caller
// is arity-flaggable at all. MEASURED both ways on a two-file Ruby repo whose method gained a parameter:
// `incompatible="0"` for a SCOPED method and for a top-level one alike, before and after the scope arm. What
// the scope arm actually bought --edit-check is the SELECTOR: `--edit-check=Widget::resize` answered
// "symbol not found" before it and returns a full contract verdict after.
//
// The test is deliberately made HERE rather than on `arityExact`, which is also graph.h's
// call-resolution arity filter — moving it there would move edge counts corpus-wide, which is the qualified-
// call round's agenda and not this one's. graph.h's filter drops a candidate for too MANY arguments
// (`argCount > params`, where the implicit receiver errs the other way: 0 args vs 1 param) and, since train 29,
// for too FEW (`argCount < paramsMin`); the too-few side is safe against this class because ingest gives a
// Python method no minimum at all (ingest_metrics.h kParamMinLangs `selfOwner`, the parse-tree test this
// predicate's scope test approximates). editCheckMinArity (editcheckdecl.h) computes its own declaration-aware
// minimum per QUERY from source text; graph.h reads Symbol::paramsMin, computed once per def at extraction —
// two readings of "fewest arguments", kept apart because the per-query text tie is too costly per def in buildGraph.
//
// Residual, stated because it is a deliberate over-approximation: a Python function nested inside another
// FUNCTION also has a non-empty scope and is exempted too. That direction only ever suppresses a flag, which
// is the safe side of a one-sided test.
inline bool editCheckImplicitReceiver( const Symbol& s ) noexcept
{
    return ( s.lang == Lang::Python || s.lang == Lang::Ruby ) && !s.scope.empty();
}

// The arity half of the incompatibility test, per member of the overload set: the range of argument counts a call may pass
// (editcheckarity.h). A language ingest gives a call-comparable arity keeps it — a fixed list (arityExact) accepts
// [minArity, params], where minArity is params less the defaults a matching C/C++ declaration carries (editCheckDeclDefaults),
// and a variadic/defaulted list or an implicit receiver is a wildcard. C, Rust and Go, which ingest leaves without one, and a
// C++ list ingest called a range, are read off the signature text instead (editCheckArityFromSignature).
inline std::vector<EditCheckArity> editCheckArities( const IngestResult& ing, std::span<const NodeId> overloadNodes,
                                                     const EditCheckDeclDefaults& declDefaults, const EditCheckSpliced& spliced )
{
    ASSUME( declDefaults.minArity.size() == overloadNodes.size() );
    std::vector<EditCheckArity> arity;
    arity.reserve( overloadNodes.size() );
    EditCheckSources sources( ing, spliced );
    for( std::size_t k = 0; k < overloadNodes.size(); ++k )
    {
        const Symbol& os = ing.symbols[ overloadNodes[k] ];
        if( os.arityExact != 0 || !editCheckArityLayerLang( os.lang ) )
        {
            arity.push_back( EditCheckArity{ declDefaults.minArity[k], os.params, EditCheckReceiver::None,
                                             os.arityExact != 0 && !editCheckImplicitReceiver( os ), false } );
            continue;
        }
        arity.push_back( editCheckArityFromSignature( sources, os, declDefaults.minArity[k] ) );
    }
    return arity;
}

// ── THE CALLEE TEST, with the Elixir arity fold ──────────────────────────────────────────────────────────
// "Does this call reference name the focus's contract?" For every language but Elixir it is the exact
// calleeName == name test the in-edge walk already implied, byte for byte. Elixir keys a callable by `name/N`,
// and an arity edit is a change of that key: after run(x) -> run(x, y) no reference spells run/2, the in-edge
// walk finds nothing, and the callers of the OLD arity — the ones the edit just broke — are exactly the rows
// this verb exists to print. So for an Elixir focus a call reference reaches the contract when its arity-less
// name matches AND the fold-arity ElixirResolver (elixir_resolve.h) binds it, through the caller's own
// aliases, imports and receiver, to a definition in the overload set: the same lexical evidence the map used,
// asked about the function rather than one arity of it. Built once per document; `scratch` is the resolver's
// output buffer, reused across a pass.
//
// CALLSITE-AT (2026-10-09): the test is split from the arity data. CallSiteCalleeTest is the name/Elixir half alone,
// which is all a SITE pass needs (the callers verb's sites_at= and safe-delete's sites_at=, callSitesAt below); EditCheckCalleeTest
// adds editCheckDeclDefaults, which reads the C/C++ declarations' source text and is only the arity verdict's input.
//
// PROVEN-SITE-KEEPS-NAMESAKES: `proven` (Graph::provenSites) holds the proven sites a name test would misplace — a call a rule bound to
// one definition, in a caller that also reaches another definition of the name. Such a site counts only for its own targets: envoy's
// proven `close_action.closeSocket()` lines are sites of ConnectionCloseAction::closeSocket, never of the caller's by-name
// ConnectionImpl::closeSocket row. Every site it does not list keeps the name test.
struct CallSiteCalleeTest
{
    const IngestResult&           ing;
    const Symbol&                 focus;
    std::span<const NodeId>       overloadNodes;
    std::span<const ProvenSite>   proven;
    std::optional<ElixirResolver> logical;   // engaged for an Elixir focus only
    std::vector<NodeId>           scratch;

    CallSiteCalleeTest( const IngestResult& input, const Symbol& focusSymbol, std::span<const NodeId> overloads, std::span<const ProvenSite> provenSites )
        : ing( input ), focus( focusSymbol ), overloadNodes( overloads ), proven( provenSites )
    {
        if( focus.lang == Lang::Elixir )
        {
            logical.emplace( ing, /*foldArityKeys=*/true );
        }
    }

    bool reaches( const Reference& r, std::uint32_t refIndex )
    {
        if( !logical || r.lang != Lang::Elixir )
        {
            return r.calleeName == focus.name && provenSiteCountsFor( proven, refIndex, overloadNodes );
        }
        if( elixirBaseName( r.calleeName ) != elixirBaseName( focus.name ) )
        {
            return false;
        }
        logical->resolve( r, scratch );
        for( NodeId target : scratch )
        {
            if( std::find( overloadNodes.begin(), overloadNodes.end(), target ) != overloadNodes.end() )
            {
                return true;
            }
        }
        return false;
    }
};

struct EditCheckCalleeTest : CallSiteCalleeTest
{
    EditCheckDeclDefaults       declDefaults;   // per overload: the fewest arguments a matching C/C++ declaration admits
    std::vector<EditCheckArity> arity;          // per overload: the argument counts a call may pass (editCheckArities)
    EditCheckSpliced            spliced{};      // the preview's in-memory file, so a call site there is re-read from its bytes
    std::size_t                 callsUnread = 0;   // calls the count alone would flag whose list could not be re-read: withheld (calls_unread=)

    EditCheckCalleeTest( const IngestResult& input, const Symbol& focusSymbol, std::span<const NodeId> overloads, std::span<const ProvenSite> provenSites )
        : CallSiteCalleeTest( input, focusSymbol, overloads, provenSites ), declDefaults( editCheckDeclDefaults( input, overloads, {} ) ),
          arity( editCheckArities( input, overloads, declDefaults, {} ) )
    {
    }

    // the pre-apply preview: its spans index the spliced bytes, so both per-overload readings are re-read from them
    void rereadFrom( const EditCheckSpliced& splicedFile )
    {
        declDefaults = editCheckDeclDefaults( ing, overloadNodes, splicedFile );
        arity        = editCheckArities( ing, overloadNodes, declDefaults, splicedFile );
        spliced      = splicedFile;
    }
};

// Is this counted call proven incompatible with every overload's accepted RANGE (editCheckArities)? A call whose written list
// may expand past its count (a Go multi-value call argument, a C/C++ macro argument: editcheckarity.h editCheckCallShape) is
// not counted when some overload would take more arguments than it passes, nor a C/C++ macro argument, which may also expand
// to NOTHING, when some overload would take fewer. A call that question has to re-read and cannot (CodeRabbit #856) withholds
// its flag and is counted in callee.callsUnread: calls_unread=, never a silent flag or a silent drop.
inline bool editCheckProvenIncompatible( EditCheckCalleeTest& callee, EditCheckSources& sources, const Reference& r )
{
    const bool             methodForm = r.memberCall && r.qualifier.empty();
    const std::string_view written    = editCheckWrittenReceiver( r );
    if( std::any_of( callee.arity.begin(), callee.arity.end(),
                     [ & ]( const EditCheckArity& a ) { return editCheckArityRangeAccepts( a, r.argCount, methodForm, written ); } ) )
    {
        return false;
    }
    const ArityReader reader    = langFacts( r.lang ).arityReader;   // only a C/C++ macro argument may contract
    const bool        roomAbove = std::any_of( callee.arity.begin(), callee.arity.end(), [ & ]( const EditCheckArity& a ) { return a.max > r.argCount; } );
    const bool        roomBelow = ( reader == ArityReader::C || reader == ArityReader::Cpp )
                               && std::any_of( callee.arity.begin(), callee.arity.end(), [ & ]( const EditCheckArity& a ) { return a.min < r.argCount; } );
    if( !roomAbove && !roomBelow )
    {
        return true;
    }
    const EditCheckCallShape shape = editCheckCallShape( sources, r );
    if( shape.unread )
    {
        ++callee.callsUnread;
        return false;
    }
    return !( ( roomAbove && shape.mayExpand ) || ( roomBelow && shape.mayContract ) );
}

// per-node flags for the seen callers whose call-site is incompatible with the CURRENT arity: a call site is
// flagged only when its argument count is reliably counted AND NO overload could accept it (every overload
// has a FIXED arity (arityExact!=0) that disagrees — a variadic/default-arg/implicit-receiver wildcard can
// never be proven wrong by an argument count). ONE pass over ing.references, bucketed by the seenCaller
// membership test — never an O(callers × references) rescan.
//
// The test is one-sided IN THE ARITY only: it never flags a call the compared definitions could accept. It is
// NOT a proof that the call site binds to those definitions at all — that half is name-based (module-resolved
// for Elixir, see EditCheckCalleeTest), and the emitted legend says so.
inline std::vector<char> editCheckIncompatibleFlags( const IngestResult& ing, std::span<const NodeId> overloadNodes,
                                                     EditCheckCalleeTest& callee, std::span<const char> seenCaller,
                                                     std::span<const std::uint32_t> keptForwards )
{
    // each overload's accepted RANGE (editCheckArities): a call is proven incompatible only when no range admits it
    ASSUME( callee.arity.size() == overloadNodes.size() );
    EditCheckSources sources( ing, callee.spliced );
    std::vector<char> callerIncompatible( ing.symbols.size(), 0 );
    for( std::uint32_t refIndex = 0; refIndex < ing.references.size(); ++refIndex )
    {
        const Reference& r = ing.references[refIndex];
        // a FORWARDED call buildGraph did not keep is no call the caller makes (model.h forwardCounts): it flags nothing
        if( r.role != RefRole::Call || r.fromSymbol >= seenCaller.size() || !seenCaller[r.fromSymbol] || !forwardCounts( r, refIndex, keptForwards ) )
        {
            continue;
        }
        if( !r.argCountKnown || !callee.reaches( r, refIndex ) )
        {
            continue;
        }
        if( editCheckProvenIncompatible( callee, sources, r ) )
        {
            callerIncompatible[r.fromSymbol] = 1;
        }
    }
    return callerIncompatible;
}

// P3/M21 (capture-audit 2026-09-04) — the CALL SITES behind the flagged rows, as (caller node, line) pairs
// sorted by both.
//
// WHY: a `<c>` row's p= is the CALLER'S DEFINITION line. The lines an agent has to open and edit are the
// call sites, and until this existed the only verb that printed them was `--uses` — so "the contract moved"
// → "where do I fix it" cost a second call whose answer this document already held. The measured shape was
// `<c n="benchScores" p="bench/bench_radix_ab.cpp:133" incompatible="1"/>` for an edit whose sites are 146
// and 152.
//
// The FILTERS ARE `--uses`' OWN (verbs_navigate.h collectUseSites): role=="call", and never a HAS-A compose
// edge, a markdown doc-mention or a wikilink. That is deliberate and is the whole reason the two verbs can
// be asserted equal (test/editcheckcheck.sh arm (k)) without either knowing about the other — one question,
// two documents, one answer. It deliberately does NOT filter on argCountKnown: a spread/splat call site
// cannot be PROVEN incompatible, but it is still a site to open, and `--uses` prints it.
//
// ONE pass over ing.references plus one sort — never a per-row rescan (editCheckIncompatibleFlags' own
// rule; a widely-shared name has hundreds of caller rows). Duplicate (node,line) pairs collapse: this is a
// set of LINES TO OPEN, so two calls on one line are one site. A FORWARDED call counts only where buildGraph kept it
// (model.h forwardCounts, `--uses`' own filter: `keptForwards` is Graph::keptForwards).
// THE call-site filter (--uses' own): a call reference that is a site to open. Shared by forEachCallSite and the hop record
// (hoprecord.h hopFacts), so the two site passes cannot disagree about which references are call sites.
// `macroToo`: a macro invocation counts as a site as well (the hop record, hoprecord.h — a C macro the edge calls through).
inline bool callSiteCounts( const Reference& r, std::uint32_t refIndex, std::span<const std::uint32_t> keptForwards, bool macroToo = false ) noexcept
{
    const bool callForm = ( r.role == RefRole::Call && !r.isCompose ) || ( macroToo && r.role == RefRole::Macro );
    return callForm && !r.isDocLink && r.lang != Lang::Markdown && forwardCounts( r, refIndex, keptForwards );
}

template <class OnSite>
inline void forEachCallSite( const IngestResult& ing, CallSiteCalleeTest& callee, std::span<const char> callerSelected,
                             std::span<const std::uint32_t> keptForwards, OnSite&& onSite )
{
    for( std::uint32_t refIndex = 0; refIndex < ing.references.size(); ++refIndex )
    {
        const Reference& r = ing.references[refIndex];
        if( !callSiteCounts( r, refIndex, keptForwards ) )
        {
            continue;
        }
        if( r.fromSymbol >= callerSelected.size() || !callerSelected[ r.fromSymbol ] || !callee.reaches( r, refIndex ) )
        {
            continue;
        }
        onSite( r );
    }
}

inline std::vector<std::pair<NodeId, std::uint32_t>>
editCheckCallSites( const IngestResult& ing, CallSiteCalleeTest& callee, std::span<const char> callerIncompatible,
                    std::span<const std::uint32_t> keptForwards )
{
    std::vector<std::pair<NodeId, std::uint32_t>> sites;
    forEachCallSite( ing, callee, callerIncompatible, keptForwards, [ & ]( const Reference& r ) { sites.emplace_back( r.fromSymbol, r.line ); } );
    rw::sortutil::sortUnique( sites );
    return sites;
}

// CALLSITE-AT (2026-10-09, idea #1 of the 26b ideas pass): the SAME pass as editCheckCallSites, keeping each site's own
// file, for the rows that print a site as a pasteable `file:line` token (the callers verb's sites_at=, safe-delete's sites_at=).
// A row's p= is where the CALLER is defined; until this, "every call site that must change" needed the uses verb as a
// second call (tmux-19: 15 caller rows in the first answer, the 23 sites only in the follow-up). The file is the
// reference's own fileId, never inferred from the caller row. Sorted (caller, file, line), (caller, file, line) unique:
// two calls on one line are one site to open. POD with no member initializers (EditCheckContract's reason above).
struct CallSiteAt
{
    NodeId        caller;
    std::uint32_t fileId;
    std::uint32_t line;

    friend auto operator<=>( const CallSiteAt&, const CallSiteAt& ) = default;
};

// The call sites of `defs` inside the caller rows `pageCallers` (one page of a callers listing). `defs` is the resolved
// definition set of ONE selector; a set whose members carry two leaf names (a qualified tier may) gets one pass per
// distinct name, so the second name's sites are never silently dropped. Each pass is one scan of the reference table.
inline std::vector<CallSiteAt> callSitesAt( const IngestResult& ing, std::span<const NodeId> defs, std::span<const NodeId> pageCallers, const Graph& g )
{
    std::vector<CallSiteAt> sites;
    if( defs.empty() || pageCallers.empty() )
    {
        return sites;
    }
    std::vector<char> onPage( ing.symbols.size(), 0 );
    for( const NodeId c : pageCallers )
    {
        EXPECTS( c < onPage.size(), "a caller row is an indexed symbol" );
        onPage[c] = 1;
    }
    std::vector<NodeId> sameName;
    for( std::size_t i = 0; i < defs.size(); ++i )
    {
        const std::string_view name    = ing.symbols[ defs[i] ].name;
        const auto             nameAt  = [ & ]( NodeId d ) { return ing.symbols[d].name == name; };
        if( std::any_of( defs.begin(), defs.begin() + std::ptrdiff_t( i ), nameAt ) )
        {
            continue;   // this name's pass already ran
        }
        sameName.clear();
        std::copy_if( defs.begin() + std::ptrdiff_t( i ), defs.end(), std::back_inserter( sameName ), nameAt );
        CallSiteCalleeTest callee( ing, ing.symbols[ defs[i] ], sameName, g.provenSites );
        forEachCallSite( ing, callee, onPage, g.keptForwards, [ & ]( const Reference& r ) { sites.push_back( CallSiteAt{ r.fromSymbol, r.fileId, r.line } ); } );
    }
    rw::sortutil::sortUnique( sites );
    return sites;
}

// One caller's slice of callSitesAt's sorted result (empty when the pass found none for it).
inline std::span<const CallSiteAt> callSitesOf( std::span<const CallSiteAt> sites, NodeId caller )
{
    const auto [ lo, hi ] = rw::sortutil::equalRange( sites, caller, {}, &CallSiteAt::caller );
    return { lo, hi };
}

// One caller's sites as tokens, ascending, at most kCallSitesPerRowCap of them (pageview.h: a runaway guard; the cut is
// disclosed by sites_total= and the uses verb lists the rest). SITES-SHORT (sitetokens.h): a site whose file, spelled by
// vrPath exactly as the row's own p= spells the caller's (root-relative on a single root), EQUALS that p= file is the bare
// line; any other is the full `file:line`. The comparison is of the two printed strings, so it holds whatever put the site
// there. The row is the slice's own caller (callSitesOf hands over one caller's sites; its p= is that symbol's file).
// Unescaped: each dialect escapes its own way.
static_assert( kCallSitesPerRowCap == 16, "compactlegend.h's sites_total= readings spell this cap as 16: change both together" );
inline std::vector<std::string> callSiteTokens( const IngestResult& ing, std::span<const CallSiteAt> mine, const VrRender& rr )
{
    if( mine.empty() )
    {
        return {};
    }
    EXPECTS( mine.front().caller < ing.symbols.size() && mine.back().caller == mine.front().caller, "one indexed caller's slice" );
    const std::size_t        shown = std::min( mine.size(), kCallSitesPerRowCap );
    std::vector<SpelledSite> spelled;
    spelled.reserve( shown );
    for( std::size_t i = 0; i < shown; ++i )
    {
        spelled.emplace_back( vrPath( ing, mine[i].fileId, rr ), mine[i].line );
    }
    std::vector<std::string> tokens = siteTokensFor( vrPath( ing, ing.symbols[ mine.front().caller ].fileId, rr ), spelled );
    ENSURES( tokens.size() == shown && tokens.size() <= kCallSitesPerRowCap, "one token per shown site, and the per-row site cap holds" );
    return tokens;
}

// A page of caller rows with their site tokens, computed ONCE and rendered by every dialect (XML, columnar, JSON, MCP):
// tokens[i]/totals[i] belong to rows[i]; `any` = some row has a site (the legend clause rides exactly then), `anyCut` =
// some row's list was cut (sites_total= rides). POD-style, value-initialized (EditCheckContract's reason above).
struct RowCallSites
{
    std::vector<std::vector<std::string>> tokens;
    std::vector<std::size_t>              totals;
    bool                                  any;
    bool                                  anyCut;
};

inline RowCallSites rowCallSites( const IngestResult& ing, std::span<const NodeId> defs, std::span<const NodeId> rows, const VrRender& rr, const Graph& g )
{
    RowCallSites out{};
    const std::vector<CallSiteAt> sites = callSitesAt( ing, defs, rows, g );
    out.tokens.reserve( rows.size() );
    out.totals.reserve( rows.size() );
    for( const NodeId r : rows )
    {
        const std::span<const CallSiteAt> mine = callSitesOf( sites, r );
        out.tokens.push_back( callSiteTokens( ing, mine, rr ) );
        out.totals.push_back( mine.size() );
        out.any    = out.any || !mine.empty();
        out.anyCut = out.anyCut || mine.size() > out.tokens.back().size();
    }
    ENSURES( out.tokens.size() == rows.size() && out.totals.size() == rows.size(), "one entry per row, in row order" );
    return out;
}

// The XML row attributes for one caller: ` sites_at="l l f:l"` (space-separated, XML-escaped; sitetokens.h: a bare line is in
// the row's own p= file) plus ` sites_total="N"` only when the list was cut. "" when the pass found no site in this caller (the attribute is never printed empty).
inline std::string callSitesAttrXml( const std::vector<std::string>& tokens, std::size_t total )
{
    if( tokens.empty() )
    {
        return {};
    }
    std::string joined;
    for( const std::string& t : tokens )
    {
        if( !joined.empty() ) { joined += ' '; }
        joined += t;
    }
    std::vector<char> esc;
    std::string out = " sites_at=\"" + std::string( escapeXml( joined, esc ) ) + "\"";
    if( total > tokens.size() )
    {
        out += " sites_total=\"" + std::to_string( total ) + "\"";
    }
    return out;
}

// The JSON twin (CLI --json rows and the MCP calledBy rows): `,"sites_at":["l","f:l",..]` (the same tokens, so a bare line
// is a string too) plus `,"sites_total":N` only when cut.
inline std::string callSitesKeyJson( const std::vector<std::string>& tokens, std::size_t total )
{
    if( tokens.empty() )
    {
        return {};
    }
    std::string out = ",\"sites_at\":[";
    for( std::size_t i = 0; i < tokens.size(); ++i )
    {
        out += i == 0 ? "\"" : ",\"";
        out += jsonStr( tokens[i] );
        out += "\"";
    }
    out += "]";
    if( total > tokens.size() )
    {
        out += ",\"sites_total\":" + std::to_string( total );
    }
    return out;
}

// One JSON row object with its sites_at/sites_total keys spliced in before the closing brace — only on the callers side and
// only when the page has sites (row k of `sites`); every other row comes back unchanged.
inline std::string withRowSites( std::string rowJson, const RowCallSites& sites, std::size_t k, bool callersSide )
{
    if( callersSide && sites.any && k < sites.tokens.size() && !rowJson.empty() )
    {
        rowJson.insert( rowJson.size() - 1, callSitesKeyJson( sites.tokens[k], sites.totals[k] ) );
    }
    return rowJson;
}

// The comma-joined, ascending site list for ONE caller, or "" when the pass above found none (a flagged
// caller always has at least one, so "" only happens on a degraded reference table — and an empty
// attribute is never printed; see the emitter).
inline std::string editCheckSiteList( std::span<const std::pair<NodeId, std::uint32_t>> sites, NodeId caller )
{
    std::string list;
    for( auto it = rw::sortutil::lowerBound( sites.begin(), sites.end(), std::make_pair( caller, std::uint32_t( 0 ) ) );
         it != sites.end() && it->first == caller; ++it )
    {
        if( !list.empty() ) { list += ","; }
        list += std::to_string( it->second );
    }
    return list;
}

// 1-hop callers of the overload set (the --callers in-edge walk, unioned), sorted (file, line, name), plus a
// parallel per-node flag for call-sites PROVABLY incompatible with the CURRENT arity.
inline std::pair<std::vector<NodeId>, std::vector<char>>
editCheckCallers( const IngestResult& ing, const Graph& g, std::span<const NodeId> overloadNodes, EditCheckCalleeTest& callee )
{
    std::vector<char>   seenCaller( ing.symbols.size(), 0 );
    std::vector<NodeId> callerIds;
    const auto* ro = g.inEdges.rowOffsets();
    const auto* ci = g.inEdges.colIndices();
    for( NodeId ov : overloadNodes )
    {
        if( ov >= ing.symbols.size() )
        {
            continue;
        }
        for( std::uint32_t k = ro[ov]; k < ro[ov + 1]; ++k )
        {
            if( NodeId c = ci[k]; c < seenCaller.size() && !seenCaller[c] ) { seenCaller[c] = 1; callerIds.push_back( c ); }
        }
    }
    // Elixir: the callers of an arity the edit REMOVED have no in-edge to walk — no definition spells their
    // callee any more — so they are recovered from the reference table through the fold-arity test
    // (EditCheckCalleeTest). Self is skipped as the in-edge walk skips it (an edge is never a self-loop), and
    // the sort below makes the union's order independent of which pass found a caller.
    if( callee.logical )
    {
        for( std::uint32_t refIndex = 0; refIndex < ing.references.size(); ++refIndex )
        {
            const Reference& r = ing.references[ refIndex ];
            if( r.role != RefRole::Call || r.fromSymbol >= seenCaller.size() || seenCaller[ r.fromSymbol ] )
            {
                continue;
            }
            if( std::find( overloadNodes.begin(), overloadNodes.end(), r.fromSymbol ) != overloadNodes.end() )
            {
                continue;
            }
            if( callee.reaches( r, refIndex ) )
            {
                seenCaller[ r.fromSymbol ] = 1;
                callerIds.push_back( r.fromSymbol );
            }
        }
    }

    std::vector<char> callerIncompatible = editCheckIncompatibleFlags( ing, overloadNodes, callee, seenCaller, g.keptForwards );

    std::sort( callerIds.begin(), callerIds.end(), [ & ]( NodeId a, NodeId b )
    {
        const Symbol& sa = ing.symbols[a];  const Symbol& sb = ing.symbols[b];
        if( sa.fileId != sb.fileId )
        {
            return ing.files[sa.fileId] < ing.files[sb.fileId];
        }
        return sa.line != sb.line ? sa.line < sb.line : sa.name < sb.name;
    } );
    return { std::move( callerIds ), std::move( callerIncompatible ) };
}

// ── THE ANSWER-SAFE WINDOW (2026-09-10) ──────────────────────────────────────────────────────────────────
// --edit-check emitted every caller row through a bare unwindowed loop, so a widely-shared name answered
// with the whole in-edge set — MEASURED here at 485 caller rows / 29,743 B for `push_back`, and far past
// that on a large tree (the case that started this: ~99,000 tokens for ONE symbol). Its four LB-G siblings
// (callers/callees/impact/uses) have windowed at kCallHierarchyRowCap for a round already.
//
// The reason this verb could not simply adopt pageWindow() over its row list is that ITS ROWS ARE NOT ALL
// CONTEXT. The rows flagged incompatible="1", and the sites_l= line list on each, ARE the answer; the
// verdict on the root is read against them. Windowing the row list would drop a flagged caller for no
// better reason than where its file sorts, and the document would then say "one incompatible caller"
// while naming none of them — or, with the count taken from the page instead of the set, say none exists.
// A wrong answer carrying capped="1" is still a wrong answer, so the split below is the whole design:
//
//   * the VERDICT (status=, defs=, callers=, incompatible=, the was/now group, change=) is computed from
//     the FULL caller set, before any window exists — removing the window cannot move it;
//   * FLAGGED rows and their complete sites_l= ride EVERY page, uncut, the way --test-gate's <t> rows do;
//   * the <def> overload census is the set behind defs= and is never windowed either;
//   * ONLY the unflagged context rows page, and they page under the family's own vocabulary.
//
// `total` here is therefore the UNFLAGGED count, not callers= — pageview.h's rule 6 ("the paging half always
// describes the report's PRIMARY, --limit/--offset-windowed listing"), the same shape --communities already
// ships (modules="1146" … total="1146" beside a larger bridges="1613"). The pair beside it is rule 1's
// noun-prefixed form, shown_unflagged=/unflagged_capped=, because a BARE shown= would have to mean "rows
// printed" and the flagged rows print outside the window.
//
// "unflagged", not "compatible": a row without incompatible="1" is a caller this run did not PROVE
// incompatible (the arity test is one-sided and skips a call site whose argument count could not be
// counted). Naming those rows compatible would be a claim the tool cannot make.
struct EditCheckRowWindow
{
    PageWindow  window;          // over the UNFLAGGED rows only, in document order
    std::size_t unflaggedTotal;  // callers - incompatible: the population the window is taken from
    std::size_t unflaggedShown;  // window.end - window.begin
    bool        active;          // emit the disclosure (and its legend clause) at all

    // THE ONE row-membership test, so the emitter's loop carries no window arithmetic of its own: a
    // condition spelled at the call site is a condition the next edit can spell differently.
    bool holds( std::size_t unflaggedIndex ) const noexcept
    {
        return unflaggedIndex >= window.begin && unflaggedIndex < window.end;
    }
    bool cut() const noexcept { return unflaggedShown < unflaggedTotal; }
};

inline EditCheckRowWindow editCheckRowWindow( std::size_t callerCount, std::size_t incompatibleCount,
                                              int pageLimit, int pageOffset ) noexcept
{
    const std::size_t unflaggedTotal = callerCount - std::min( incompatibleCount, callerCount );
    const PageWindow  window         = pageWindow( unflaggedTotal, effectiveRowCap( pageLimit, kCallHierarchyRowCap ), pageOffset );
    const std::size_t shown          = window.end - window.begin;
    // The family's own activity decision (computePageDisclosure), passed the UNFLAGGED counts: silent when
    // nothing was cut and no window was spelled, so an answer that fits is byte-identical to what it was.
    const bool        active         = computePageDisclosure( shown, unflaggedTotal, window.end, pageLimit, pageOffset,
                                                              /*discloseCap=*/shown < unflaggedTotal ).active;
    return { window, unflaggedTotal, shown, active };
}

// The clause that DEFINES the four attributes above where the reader meets them (legendcoveragecheck's
// rule), and states the split in band — an agent that reads "capped" has to be able to read, on the same
// screen, that what was capped is not the answer. Emitted only when the window is active, for the reason
// graphlegend.h's kNeighbourCapLegend is: a call never pays for vocabulary it cannot emit. No double hyphen
// anywhere in it — it rides inside an XML comment (G4).
inline constexpr const char* kEditCheckWindowLegend =
    "THE ANSWER IS NEVER WINDOWED: every caller flagged incompatible=\"1\", the complete sites_l= line list on each, and every "
    "def row behind defs= ride EVERY page in full — they are never paged and never cut — and status=, defs=, callers= and "
    "incompatible= are computed over the FULL caller set before any window is taken, so raising or removing the window cannot "
    "move them. What pages is the UNFLAGGED context rows (callers this run did not flag, which is not a proof they are "
    "compatible — the arity test above is one-sided): shown_unflagged= is how many of them this page printed, "
    "unflagged_capped=\"1\" says rows were dropped, and total=/has_more=/next_offset=/offset=/limit= window THAT listing alone, "
    "so total= is the unflagged count (callers= minus incompatible=), never the caller total. Raise the default cap with "
    "limit=N (offset=M pages, and a page past the end reads shown_unflagged=\"0\" with has_more=\"0\"); on the root, limit=\"0\" "
    "means no explicit limit was given and the verb's own default page size shaped the window — never a zero-row page. ";

// defaults_from="decl" (2026-10-01): the clause that reads it, emitted only beside it. No double hyphen (G4).
inline constexpr const char* kEditCheckDefaultsFromDeclLegend =
    "defaults_from=\"decl\": a C/C++ definition's own parameter list carries no default, but a DECLARATION of it does: same "
    "name, the same full scope chain (every enclosing namespace and class, and the written qualifier) and member qualifiers, "
    "the same parameter types, in the definition's file or a file it #includes directly. The declaration "
    "and the definition are one contract (the bare name and the declaration's file:name answer about the definition), and "
    "a call passing from params minus that declaration's defaults up to params arguments is accepted, so it is never "
    "flagged. A declaration that cannot be tied that way lends nothing, and its definition's callers are judged against "
    "the definition's own list. ";

// defaults_untied=N (review S2/S3): the declarations the identity rule could NOT prove or refute, that may carry a default,
// EDIT-CHECK-ARITY: the two root attributes editcheckarity.h / editCheckStaleDecls add, each defined only beside itself.
inline constexpr std::string_view kEditCheckArityUnknownLegend =
    "arity_unknown=N: N definitions in the folded set whose parameter list could not be read (a macro where parameters belong, "
    "a list that does not match the indexed parameter count, an unreadable or oversized signature): they are wildcards, so "
    "incompatible= says nothing about their callers — not compatible, UNKNOWN. ";
inline constexpr std::string_view kEditCheckCallsUnreadLegend =
    "calls_unread=N: N call sites the argument count alone would flag, whose written list had to be re-read (a macro or "
    "multi-value argument may change the count) and could not be (the name and its '(' on different lines, an unreadable "
    "file): their flags are WITHHELD, so incompatible= is a floor — open those calls before trusting a clean answer. ";
inline constexpr std::string_view kEditCheckDeclPairLegend =
    "decl_pair=FILE:LINE: a C/C++ declaration of this definition (same name and scope, its file included by the definition's; "
    "for C++, git HEAD's definition still had the declaration's count, so the edit moved it: an unmoved C++ list may be "
    "another overload) whose parameter list still differs from it — decl_params= is the declaration's count; a caller that sees only that "
    "declaration compiles against the old list. It is merged into this contract: the bare name answers here instead of "
    "refusing. decl_pairs=N: N such declarations (decl_pair= names the first). ";
// The EDIT-CHECK-ARITY facts one answer carries beside incompatible=: how many overloads have no readable arity
// (arity_unknown=) and the first C/C++ declaration left at the old parameter list (decl_pair= / decl_params= / decl_pairs=).
struct EditCheckArityFacts
{
    std::size_t   unread     = 0;
    std::size_t   callsUnread = 0;   // calls whose flag was withheld (calls_unread=)
    std::size_t   staleCount = 0;
    std::string   declAt;          // "path:line" of the first stale declaration (raw, escaped on emit)
    std::uint16_t declParams = 0;

    std::string legend() const
    {
        return std::string( unread > 0 ? kEditCheckArityUnknownLegend : std::string_view() )
             + std::string( callsUnread > 0 ? kEditCheckCallsUnreadLegend : std::string_view() )
             + std::string( staleCount > 0 ? kEditCheckDeclPairLegend : std::string_view() );
    }

    template <class Escape>
    std::string attrs( Escape&& ex ) const
    {
        std::string out = unread > 0 ? " arity_unknown=\"" + std::to_string( unread ) + "\"" : std::string();
        out += callsUnread > 0 ? " calls_unread=\"" + std::to_string( callsUnread ) + "\"" : std::string();
        if( staleCount > 0 )
        {
            out += " decl_pair=\"" + ex( declAt ) + "\" decl_params=\"" + std::to_string( declParams ) + "\"";
            out += staleCount > 1 ? " decl_pairs=\"" + std::to_string( staleCount ) + "\"" : std::string();
        }
        return out;
    }
};

template <class PathRel>
inline EditCheckArityFacts editCheckArityFacts( const IngestResult& ing, const EditCheckCalleeTest& callee, std::span<const NodeId> overloadNodes,
                                                PathRel&& pathRel, const EditCheckStaleProof& moved )
{
    EditCheckArityFacts       facts;
    const std::vector<NodeId> stale = editCheckStaleDecls( ing, overloadNodes, callee.spliced, moved );
    for( const EditCheckArity& a : callee.arity )
    {
        facts.unread += a.unread ? 1u : 0u;
    }
    facts.callsUnread = callee.callsUnread;
    facts.staleCount = stale.size();
    if( !stale.empty() )
    {
        const Symbol& d  = ing.symbols[ stale[0] ];
        facts.declAt     = std::string( pathRel( d.fileId ) ) + ":" + std::to_string( d.line );
        facts.declParams = d.params;
    }
    return facts;
}

// emitted only beside a nonzero incompatible= — a flag one of them might admit is then qualified instead of silent.
inline constexpr const char* kEditCheckDefaultsUntiedLegend =
    "defaults_untied=N (only beside a nonzero incompatible=): N C/C++ declarations of this name and scope may carry defaults "
    "for this definition but could not be tied to it, so their defaults were NOT applied: the definition's file does not "
    "include theirs directly (a transitive include is not followed), a scope chain could not be read (unbalanced braces, a "
    "template-qualified name), or a signature could not be parsed (past 16 KiB, a function-pointer parameter). A flagged "
    "call may be one such a default admits; open the declaration before acting on the flag. ";

// The root attributes that clause defines: rule 1's noun-prefixed pair plus rule 6's paging half, composed
// in ONE place so the pair and the half cannot come apart. Empty when the window is inactive, which is what
// keeps an answer that fits byte-identical to what it was.
inline std::string editCheckWindowAttrs( const EditCheckRowWindow& rowWindow, int pageLimit, int pageOffset )
{
    if( !rowWindow.active )
    {
        return {};
    }
    // §B14 — composed on std::string, not a fixed char[]: the same rule the assembler below follows. Nothing
    // here is corpus text (both values are counts), so the buffer would in fact have been safe — which is
    // exactly why it is not worth having, since a reader of test/fixedbufsweep.sh's table would have to
    // re-derive that. The paging half keeps the family's own char[kPageDisclosureCap], which pagingDisclosure
    // owns the sizing rule for.
    std::string attrs = " shown_unflagged=\"" + std::to_string( rowWindow.unflaggedShown )
                      + "\" unflagged_capped=\"" + ( rowWindow.cut() ? "1" : "0" ) + "\"";
    char        pab[ kPageDisclosureCap ];
    attrs += pagingDisclosure( pab, sizeof( pab ), rowWindow.unflaggedTotal, rowWindow.window.end, pageLimit, pageOffset );
    return attrs;
}

// est_tokens= is UNCONDITIONAL, matching the per-symbol bundle sibling this verb is read beside (--expand,
// which prices every answer however small) rather than the neighbour verbs' conditional cap pair: the whole
// point of the number is to be there BEFORE a caller has to guess whether the next call is affordable.
//
// THE ONE pricing step, and it is idempotent by construction: it strips any est_tokens= already on the root
// and re-splices the converged attribute at the root's closing '>'. That is not defensive coding — the
// pre-apply preview appends its <overwrite> child AFTER this assembler returns, so the document it hands
// back is bigger than the one that was priced, and a price that did not cover it would be the exact
// under-reporting §H7/M11 exist to prevent. editpreview.h re-prices through THIS function; there is no
// second estimator and no second formula (serialize.h's pricedRootAttr does the conversion and the digit
// convergence).
inline void editCheckPriceRoot( std::string& doc )
{
    const std::size_t open = doc.find( "<edit-check " );
    if( open == std::string::npos )
    {
        return;
    }
    std::size_t close = doc.find( '>', open );
    if( close == std::string::npos )
    {
        return;
    }
    constexpr std::string_view kAttrOpen = " est_tokens=\"";
    if( const std::size_t had = doc.rfind( kAttrOpen, close ); had != std::string::npos && had > open )
    {
        if( const std::size_t endq = doc.find( '"', had + kAttrOpen.size() ); endq != std::string::npos && endq < close )
        {
            doc.erase( had, endq + 1 - had );
            close = doc.find( '>', open );
            if( close == std::string::npos ) { return; }
        }
    }
    std::size_t       estTokens = 0;
    const std::string priced    = pricedRootAttr( doc.size(), kBytesPerTokenDefault, /*bodyBytes=*/0, &estTokens );
    doc.insert( close, priced );
}
// LIKELY TO CHANGE TOO (--edit-check=SYM --task=GOAL, MCP edit_check `task`): the functions --for ranks for the task around SYM — the
// --given head with SYM as the site (forgiven.h likelyPartners). Spliced into the finished document AFTER the contract and the callers,
// so a task-less answer is the document it always was, byte for byte: the legend clause, the root's likely= (and likely_total= when the
// list was cut), and one <lk> row each, then the price is taken again through THE ONE pricing step above.
inline constexpr std::string_view kEditCheckLikelyLegend =
    "likely=N: the functions the for lens ranks for the task around sym= (likely to change too), one <lk n= p= why=> row each; likely_total= "
    "counts them when more were ranked than shown, a floor (each anchor's ranked head is bounded). why= is the relation to sym=: call (a call "
    "edge), hop2 (two hops through one shared neighbour, either direction), "
    "class (same class), near (same file, within 50 lines), text (similar body words), or task (the task's rank alone). ";

inline void editCheckSpliceLikely( std::string& doc, const IngestResult& ing, const std::string& root, const LikelyInfo& li )
{
    const std::size_t open = doc.find( "<edit-check " );
    if( open == std::string::npos )
    {
        DISCLOSE( Diagnostics::answerUnchanged, "edit-check: the document carries no <edit-check> root, so there is no answer to add rows to" );
        return;
    }
    const std::size_t legendEnd = doc.find( "-->" );   // the answer's own legend comment, ahead of the root
    const bool         singleRoot = ing.realPaths.empty();
    const std::string  rootPrefix = singleRoot ? rw::sarif::rootPrefixOf( root ) : std::string();
    std::vector<char>  esc;
    std::string        rows;
    for( const LikelyRow& r : li.rows )
    {
        const Symbol&          s  = ing.symbols[ r.id ];
        const std::string_view fp = singleRoot ? rw::sarif::rootRelativeUri( ing.files[ s.fileId ], rootPrefix ) : std::string_view( ing.files[ s.fileId ] );
        rows += "<lk n=\"" + std::string( escapeXml( likelyQualName( s ), esc ) );
        rows += "\" p=\"" + std::string( escapeXml( fp, esc ) ) + ":" + std::to_string( s.line );
        rows += "\" why=\"" + likelyWhyText( r.why ) + "\"/>";
    }
    std::string attrs = " likely=\"" + std::to_string( li.rows.size() ) + "\"";
    if( li.total > li.rows.size() )
    {
        attrs += " likely_total=\"" + std::to_string( li.total ) + "\"";
    }
    // rows first (the end of the document), then the root's attributes, then the legend — each splice leaves the earlier offsets valid
    if( const std::size_t closeTag = doc.rfind( "</edit-check>" ); closeTag != std::string::npos )
    {
        doc.insert( closeTag, rows );
    }
    else if( const std::size_t selfClose = doc.rfind( "/>" ); selfClose != std::string::npos && selfClose > open )
    {
        doc.replace( selfClose, 2, ">" + rows + "</edit-check>" );
    }
    doc.insert( doc.find( '>', open ), attrs );
    if( legendEnd != std::string::npos && legendEnd < open )
    {
        doc.insert( legendEnd, kEditCheckLikelyLegend );
    }
    editCheckPriceRoot( doc );
}

// #60: will this receipt PRINT a <c n="<file-scope>"> caller row? The kind's legend clause is owed exactly
// then — not when the corpus holds an owner, and not when one is merely a caller the window cut. rowWindow's
// own holds() is the single row-membership test the emitter's row loop uses, so asking it here means the
// clause and the rows cannot disagree about which callers the document carries. A flagged (incompatible)
// caller is always printed, whatever the window says, which is why it short-circuits the same way there.
inline bool editCheckShowsModuleScope( const IngestResult& ing, const std::vector<NodeId>& callerIds,
                                       const std::vector<char>& callerIncompatible, const EditCheckRowWindow& rowWindow ) noexcept
{
    std::size_t unflaggedIndex = 0;
    for( const NodeId caller : callerIds )
    {
        if( caller >= ing.symbols.size() )
        {
            continue;
        }
        const bool flagged = caller < callerIncompatible.size() && callerIncompatible[ caller ] != 0;
        const bool printed = flagged || rowWindow.holds( unflaggedIndex );
        unflaggedIndex += flagged ? 0u : 1u;
        if( printed && ing.symbols[ caller ].kind == SymKind::ModuleScope )
        {
            return true;
        }
    }
    return false;
}


// THE bundle assembler for an ALREADY-RESOLVED `focus` symbol: builds the <edit-check>…</edit-check> XML
// (status + was/now on contract-change + the flagged 1-hop callers) and returns it as a string — never
// touches stdout. `root`/`maxFileBytes`/`excludes` feed the HEAD-baseline comparison (see
// editCheckContractVsHead's root-spelling note). `ni` is the L3 field-notes index (notes.h) — the SAME
// index --for/--expand read, reused verbatim via serialize.h's renderNoteChildren/symbolNoteTarget/
// fileNoteTarget so the matching + row grammar cannot drift between verbs. Defaults to nullptr, which stays
// the pre-existing behaviour byte-for-byte (renderNoteChildren is null-safe and emits nothing) — the CLI
// caller (main.cpp's runEditCheck) passes the loaded index; the MCP edit_check verb (mcpverbs.h) is
// deliberately left on the nullptr default for this round.
//
// `preview` (card A1, editpreview.h): the caller built `ing`/`g` by splicing an UNWRITTEN payload over one
// definition's span and re-deriving the tree, so this same document describes an edit that has not happened.
// It is a FLAG ON THE ONE ASSEMBLER rather than a second emitter on purpose: a preview that could drift from
// the post-hoc answer would be worth nothing, and test/editpreviewcheck.sh compares the two documents
// byte-for-byte (modulo the legend, at= and this flag's own attribute).
//
// `pageLimit`/`pageOffset` (2026-09-10) are --limit/--offset, and they window the UNFLAGGED context rows and
// nothing else — see editCheckRowWindow above for why this verb cannot take the family's plain row window.
// Both default to 0, which is "no explicit window": the verb's own default cap then shapes the page, the
// same posture the four neighbour verbs took when they adopted kCallHierarchyRowCap.
//
// `unprovenDefs` (H1) is the residue the caller's resolver reported for the selector that picked `focus`: same-named
// definitions a file:name spelling found and could not tie to the file it named. callers=/incompatible= are read from
// `focus` alone, so without it a declaration whose dropped definition carries the broken caller answered incompatible="0"
// with nothing beside it. Defaults to 0 — absent attribute, absent clause — for a caller that resolved no file:name.
// `page` (2026-09-10, folded into one value by lane lean-trio): --limit/--offset, and — idea #11 — the CLI's clean-answer
// posture: `verdictOnly` makes an unchanged contract with nothing flagged print the verdict and the call that lists the
// callers instead of 40 caller rows, under every legend posture; `selector` is the CLI's own spelling of SYM, replayed in
// rows_next=. The MCP edit_check verb takes the same fold (lane lean2b: its limit= argument is the --limit= rows_next= names);
// the preview keeps the full document (preview=true never folds).
struct EditCheckPage
{
    int              limit       = 0;
    int              offset      = 0;
    bool             verdictOnly = false;
    std::string_view selector;
    bool             mcpSpelling = false;   // lean2b fix 1 (B3): rows_next= names the MCP call (symbol=SYM limit=N), not the CLI flags
};

// idea #11: the facts the VERDICT-ONLY answer is decided on, gathered by editCheckBundleText once every verdict number is
// fixed. The answer is taken only when there ARE caller rows and every fact the full document could add beside them is
// absent — one definition, nothing flagged, no unproven or declined definition, no notes, no explicit window, not the
// preview — so the rows are the ONLY thing left out, and rows_next= is the call that prints them (an explicit --limit is the full document).
// Fix round 1 (rv-lean-trio item 1, owner: a fold must never hide an answer-bearing row): ALSO only when the tree IS its git
// HEAD — the at= stamp carries no +dirty (tracked changes or untracked files). On a dirty tree the contract check has floors it
// cannot see past (a TS `export` dropped from SYM is status="unchanged"; a C caller edited to the wrong arity beside an unchanged
// prototype is never flagged), so a caller row may be the one the edit breaks: every row rides. A non-git root has no HEAD to
// be at, so it prints the full document too.
struct EditCheckVerdictFacts
{
    EditCheckPage    page;
    bool             preview          = false;
    std::string_view status;
    std::size_t      incompatible     = 0;
    std::size_t      defs             = 0;
    std::size_t      unprovenDefs     = 0;
    std::size_t      declinedCalls    = 0;
    std::size_t      arityUnknown     = 0;      // EDIT-CHECK-ARITY: overloads whose arity was not read (arity_unknown=), plus withheld calls (calls_unread=)
    std::size_t      staleDecls       = 0;      // EDIT-CHECK-ARITY: declarations left at the old list (decl_pair=)
    bool             defsUnmeasured   = false;
    bool             defaultsFromDecl = false;
    bool             notesDegraded    = false;
    bool             noNotes          = true;
    std::size_t      callers          = 0;
};

// PAGE1-SITES (lane page1-editcheck, 2026-12-23): `page.offset` may be set. On the verdict posture every caller is unflagged, so
// an --offset with no --limit pages the SITE listing below (callers past the first `offset`) instead of the full document's rows.
inline bool editCheckVerdictOnlyTaken( const EditCheckVerdictFacts& f ) noexcept
{
    // callers > 0: with no caller there is no row to leave out, so the full document is owed (its payload is the same line)
    const bool cleanContract = f.status == "unchanged" && f.incompatible == 0 && f.defs == 1 && !f.defsUnmeasured && f.callers > 0;
    // PAGE1-SITES: declined calls ride the sites answer as its own declined_calls= (they are no caller row to leave out)
    const bool nothingBeside = f.unprovenDefs == 0 && f.arityUnknown == 0 && f.staleDecls == 0 && !f.defaultsFromDecl
                            && !f.notesDegraded && f.noNotes;
    const bool onTheList     = f.page.offset >= 0 && std::size_t( f.page.offset ) < f.callers;   // a page past the end is the full document's
    return f.page.verdictOnly && !f.preview && f.page.limit == 0 && onTheList && cleanContract && nothingBeside;
}

// ── PAGE1-SITES: the caller SITES on the verdict answer ─────────────────────────────────────────────────────────────────────────
// The verdict answer used to leave every caller row out behind rows_next=, so the agent's next call was always the listing of the
// places the edit must stay compatible with (PAGE1-AUDIT §1.2: 0 of 38 rows on page 1). It now carries those places: one <s> row per
// call site — its line, the calling function and the call line itself — grouped under <f p=FILE>, the --grep hit shape. The sites of
// whole callers ride until kEditCheckSiteRowsBytes; past it the page says "K of N callers shown" in words and names the --offset call
// that lists the next callers the same way. A caller whose call line the reference table did not record keeps its <c n= p=> row.
inline constexpr std::size_t kEditCheckSiteRowsBytes = 6000;   // the site rows of one page (PAGE1-AUDIT §3.3: "all-if-<=6K")
inline constexpr std::size_t kEditCheckSiteLineBytes = 160;    // one call line, trimmed

// One call line of `src`, without its surrounding blanks, at most kEditCheckSiteLineBytes. "" when the file or the line is unread.
inline std::string_view editCheckCallLine( const SourceLines& src, std::uint32_t line ) noexcept
{
    if( !src.ok || line == 0 || line > src.breaks.size() + 1 )
    {
        return {};
    }
    const std::size_t from = line == 1 ? 0 : std::size_t( src.breaks[ line - 2 ] ) + 1;
    const std::size_t to   = line - 1 < src.breaks.size() ? std::size_t( src.breaks[ line - 1 ] ) : src.bytes.size();
    std::string_view  text( src.bytes.data() + from, to - from );
    const std::size_t head = text.find_first_not_of( " \t\r\f\v" );
    text                   = head == std::string_view::npos ? std::string_view() : text.substr( head );
    const std::size_t tail = text.find_last_not_of( " \t\r\f\v" );
    return text.substr( 0, tail == std::string_view::npos ? 0 : std::min( tail + 1, kEditCheckSiteLineBytes ) );
}

struct EditCheckSitePage
{
    std::string rows;
    std::size_t end   = 0;   // one past the last caller listed
    std::size_t sites = 0;   // <s> rows
};

// The site rows of callers [begin, ...) in `callers` order, whole callers only, until the next caller would pass
// kEditCheckSiteRowsBytes (the first caller always rides). `sites` is callSitesAt's shape: sorted (caller, file, line), unique.
inline EditCheckSitePage editCheckSitePage( const IngestResult& ing, std::span<const NodeId> callers, std::size_t begin,
                                            std::span<const CallSiteAt> sites, const VrRender& rr )
{
    EditCheckSitePage           page{ {}, begin, 0 };
    std::vector<SourceLines>    text;
    std::vector<char>           esc;
    std::uint32_t               openFile = UINT32_MAX;   // the <f> the rows are inside, UINT32_MAX = none
    for( ; page.end < callers.size(); ++page.end )
    {
        const NodeId                    c    = callers[ page.end ];
        const std::span<const CallSiteAt> mine = callSitesOf( sites, c );
        std::string                     chunk;
        std::uint32_t                   file = openFile;
        const auto closeFile = [ & ] { if( file != UINT32_MAX ) { chunk += "</f>"; file = UINT32_MAX; } };
        if( mine.empty() )
        {
            closeFile();
            const Symbol& cs = ing.symbols[ c ];
            chunk += "<c n=\"" + std::string( escapeXml( cs.name, esc ) ) + "\" p=\"" + std::string( escapeXml( vrPath( ing, cs.fileId, rr ), esc ) ) + ":"
                   + std::to_string( cs.line ) + "\"/>";
        }
        for( const CallSiteAt& at : mine )
        {
            if( at.fileId != file )
            {
                closeFile();
                chunk += "<f p=\"" + std::string( escapeXml( vrPath( ing, at.fileId, rr ), esc ) ) + "\">";
                file = at.fileId;
            }
            chunk += "<s l=\"" + std::to_string( at.line ) + "\" in=\"" + std::string( escapeXml( ing.symbols[ c ].name, esc ) ) + "\"><![CDATA[";
            appendCdataSafe( editCheckCallLine( sourceLinesOf( text, ing, at.fileId ), at.line ), chunk );
            chunk += "]]></s>";
        }
        if( page.end > begin && page.rows.size() + chunk.size() > kEditCheckSiteRowsBytes )
        {
            break;
        }
        page.rows += chunk;
        page.sites += mine.size();
        openFile = file;
    }
    if( openFile != UINT32_MAX )
    {
        page.rows += "</f>";
    }
    return page;
}

// The verdict answer with the caller sites, or "" when the full document is owed (editCheckVerdictOnlyTaken). Its legend states what
// the full document's would about THESE attributes — the arity hedge (incompatible= is a fact about the tree, never a proof of
// binding), the floor tail every graph-count verb splices — and defines the site rows. It is the full dialect; the compact layer
// rewrites it like any other (L1: the payload is the same under both postures).
// AT-STAMP-REUSE: `stampRead` receives the stamp whenever this reads it, so the full document built beside this candidate
// carries the same value instead of starting the stamp's three git children again (test/editcheckstampcheck.sh).
struct EditCheckSitesIn
{
    const IngestResult&     ing;
    const Graph&            g;
    const std::string&      root;
    const Symbol&           fsym;
    std::string_view        relPath;
    VrRender                rr;
    std::span<const NodeId> callers;
    std::span<const NodeId> defs;   // the overload set callers= counts (one definition on this posture)
};

// The verdict answer's legend: the full document's statements about THESE attributes, and the site rows' definition.
inline constexpr std::string_view kEditCheckSitesLegend =
    "<!-- ripwire edit-check: SYM's contract (param count + publicness) NOW vs git HEAD: status=\"unchanged\" "
    "(nothing about the contract moved), and no 1-hop caller is flagged incompatible=\"1\" (flagged only when its "
    "argument count was reliably counted and every candidate definition's arity range excludes it). That arity "
    "check is one-sided and is NOT a proof that a call site binds to THIS definition: call edges are matched by NAME. "
    "root= is the crawl root every p= is relative to (single-root runs only). defs= is the one definition compared. callers= "
    "counts its 1-hop callers. Because none is flagged AND the tree is at HEAD (at= carries no +dirty and no tracked path "
    "is marked skip-worktree or assume-unchanged), the answer lists their CALL SITES, the lines an edit to SYM must stay "
    "compatible with (call sites worth OPENING, not a verdict): <f p=> a file, <s l= in=> one call site in it (l= its line, in= the calling function, the text the "
    "call line trimmed to 160 bytes; two calls on one line are one site); a <c n= p=> row is a caller whose call line was "
    "not recorded (p= where it is defined). sites= counts the s rows on this page. Callers are listed whole, in file order, "
    "while their sites fit 6000 bytes; callers_shown= is how many this page lists when that is not every caller, "
    "callers_from= the 1-based first one on a later page, the <more> line says in words how many are left, and rows_next= "
    "is the call that lists the next callers the same way. next= is the test gate on the definition's file. est_tokens= "
    "prices THIS document, through the tool's ONE emitted-bytes estimator. ";

// The at= stamp when the tree IS its HEAD, else "" (the full document is owed). ruling 1: a resolvable commit and no "+dirty"
// ("+shallow" may ride: it is about history, not the working tree). fix round 2 (rv-lean-trio2 nit b): a tracked path marked
// skip-worktree or assume-unchanged can differ from HEAD with `git status` silent, so the stamp reads clean over an edited caller;
// the SAME probe --quality-delta's identity basis refuses on (quality.h indexHidesTrackedContent) owes the rows too.
// AT-STAMP-REUSE: `stampRead` receives every stamp read, so the full document carries the same value.
inline std::string editCheckCleanStamp( const std::string& root, std::optional<std::string>& stampRead )
{
    std::string atStamp = gitstamp::stampAt( root );
    stampRead           = atStamp;
    if( atStamp.empty() || atStamp.find( "+dirty" ) != std::string::npos || quality::indexHidesTrackedContent( root ) )
    {
        return {};
    }
    return atStamp;
}

// The call that lists the callers after `end`, in the surface's own spelling; "" when `end` is the last caller.
inline std::string editCheckSitesNext( const EditCheckPage& page, std::string_view symName, std::size_t end, std::size_t callers )
{
    if( end >= callers )
    {
        return {};
    }
    const std::string_view sel = page.selector.empty() ? symName : page.selector;
    return page.mcpSpelling ? "edit_check " + nextFlag( "symbol=", sel ) + " offset=" + std::to_string( end )
                            : nextFlag( "--edit-check=", sel ) + " --offset=" + std::to_string( end );
}

// L3: the cut in words an agent acts on — "K of N callers shown (callers A-B); the remaining R: CMD" — or "" on a whole answer.
inline std::string editCheckMoreLine( std::size_t begin, std::size_t end, std::size_t callers, std::string_view rowsNext )
{
    if( begin == 0 && end == callers )
    {
        return {};
    }
    std::vector<char> esc;
    std::string       out = "<more>" + std::to_string( end - begin ) + " of " + std::to_string( callers ) + " callers shown (callers "
                          + std::to_string( begin + 1 ) + "-" + std::to_string( end ) + ")";
    out += rowsNext.empty() ? std::string( "; none remain" )
                            : "; the remaining " + std::to_string( callers - end ) + ": " + std::string( escapeXml( rowsNext, esc ) );
    return out + "</more>";
}

// The page's own attributes: sites=, and on a page that is not the whole answer callers_shown= (and callers_from= past page 1).
inline std::string editCheckSitesAttrs( const EditCheckSitePage& page, std::size_t begin, std::size_t callers )
{
    std::string out = " sites=\"" + std::to_string( page.sites ) + "\"";
    if( begin > 0 || page.end < callers )
    {
        out += " callers_shown=\"" + std::to_string( page.end - begin ) + "\"";
    }
    if( begin > 0 )
    {
        out += " callers_from=\"" + std::to_string( begin + 1 ) + "\"";
    }
    return out;
}

inline std::string editCheckVerdictOnlyText( const EditCheckVerdictFacts& f, const EditCheckSitesIn& in, std::optional<std::string>& stampRead )
{
    if( !editCheckVerdictOnlyTaken( f ) )
    {
        return {};
    }
    const std::string atStamp = editCheckCleanStamp( in.root, stampRead );   // the subprocess runs only once the in-memory facts chose
    if( atStamp.empty() )
    {
        return {};
    }
    const std::size_t begin = std::size_t( f.page.offset );
    // the CALLSITE-AT pass the callers verb's sites_at= reads (the --uses call-site filter), over the callers not yet listed
    const EditCheckSitePage page     = editCheckSitePage( in.ing, in.callers, begin, callSitesAt( in.ing, in.defs, in.callers.subspan( begin ), in.g ), in.rr );
    const std::string       rowsNext = editCheckSitesNext( f.page, in.fsym.name, page.end, in.callers.size() );
    std::vector<char>       esc;
    std::string out( kEditCheckSitesLegend );
    out += declinedCallsLegendWithGates( f.declinedCalls > 0, in.g.gateDeclinedCalls > 0, in.g.stdMemberDeclinedCalls > 0 );   // exactly when the root carries declined_calls=
    out += graphCountDisclosure( rw::graphGaugeClauses( in.g ) );
    out += "--><edit-check sym=\"" + std::string( escapeXml( in.fsym.name, esc ) ) + "\" t=\"" + symTag( in.fsym.kind ) + "\" p=\""
         + std::string( escapeXml( in.relPath, esc ) ) + ":" + std::to_string( in.fsym.line ) + "\" status=\"unchanged\" defs=\"1\" callers=\""
         + std::to_string( f.callers ) + "\" incompatible=\"0\"";
    out += declinedCallsAttrXml( f.declinedCalls );   // beside callers=, as on the full document; absent at zero
    out += " at=\"" + atStamp + "\"" + graphCountFloorAttrXml( in.g );   // gitstamp::atAttr's own spelling; M15: gauge + marker
    out += in.rr.singleRoot ? " root=\"" + std::string( escapeXml( in.root, esc ) ) + "\"" : std::string();
    out += editCheckSitesAttrs( page, begin, in.callers.size() ) + nextAttrXml( rowsNext, "rows_next" ) + nextAttrXml( nextFlag( "--test-gate=", in.relPath ) );
    out += ">" + page.rows + editCheckMoreLine( begin, page.end, in.callers.size(), rowsNext ) + "</edit-check>";
    editCheckPriceRoot( out );   // M11: unconditional, like the full document's
    return out;
}

inline std::string editCheckBundleText( const IngestResult& ing, const Graph& g, const std::string& root,
                                        std::size_t maxFileBytes, const std::vector<std::string>& excludes, NodeId focus,
                                        const notes::NoteIndex* ni = nullptr, bool preview = false,
                                        EditCheckPage page = {}, std::size_t unprovenDefs = 0,
                                        // L3 follow-up (CodeRabbit 4053600616): read BEFORE the caller nulls `ni`
                                        // for emptiness (main.cpp's MainDispatch::notesDegraded), so a sidecar
                                        // that left EVERY line unparsed still reaches this root. Defaults false,
                                        // matching `ni`'s own nullptr default (the MCP verb passes neither today).
                                        bool notesDegraded = false,
                                        // the pre-apply preview's spliced file: its spans index these bytes, not the disk
                                        const EditCheckSpliced& spliced = {} )
{
    const int     pageLimit  = page.limit;
    const int     pageOffset = page.offset;
    const Symbol& fsym = ing.symbols[ focus ];
    // R-E (2026-08-17 harvest): same single-root condition every other verb's root= uses (sarif.h) — the ONE
    // shared assembler for CLI --edit-check and the MCP edit_check verb, so the two dialects cannot diverge.
    const bool         ecSingleRoot = ing.realPaths.empty();
    const std::string  ecRootPrefix = ecSingleRoot ? rw::sarif::rootPrefixOf( root ) : std::string();
    const auto          ecPathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return ecSingleRoot ? rw::sarif::rootRelativeUri( ing.files[ fileId ], ecRootPrefix ) : std::string_view( ing.files[ fileId ] );
    };

    const std::vector<NodeId> overloadNodes = editCheckOwnerNarrowed( ing, editCheckOverloadSet( ing, g, focus ), focus, page.selector );
    const EditCheckContract   contract      = editCheckContractVsHead( ing, g, root, maxFileBytes, excludes, focus, overloadNodes );
    EditCheckCalleeTest       callee( ing, fsym, overloadNodes, g.provenSites );
    if( spliced.engaged )
    {
        callee.rereadFrom( spliced );   // the preview's spans index the spliced bytes
    }
    const auto [ callerIds, callerIncompatible ] = editCheckCallers( ing, g, overloadNodes, callee );

    // the flagged-caller COUNT, needed BEFORE the headline is written: the verdict joins it with the was/now
    // pair (see editCheckVerdict), so counting it after the status attribute was already emitted is what made
    // "unchanged" reachable beside a proven break.
    std::size_t incompatibleCount = 0;
    for( NodeId c : callerIds )
    {
        if( callerIncompatible[c] )
        {
            ++incompatibleCount;
        }
    }
    const EditCheckVerdict verdict = editCheckVerdict( contract, incompatibleCount );
    // Declined calls that could have meant this definition (graph.h declinedCallsNaming): callers= cannot count them, so
    // the root says how many there are — the same count and spelling as --callers' declined_calls=.
    const std::size_t declinedCalls = declinedCallsNaming( g, overloadNodes );
    // THE WINDOW, taken AFTER every verdict number above is already fixed and over the UNFLAGGED rows only.
    // Its position in this function is the guarantee: there is no path by which a window can reach a count.
    const EditCheckRowWindow rowWindow = editCheckRowWindow( callerIds.size(), incompatibleCount, pageLimit, pageOffset );
    // P3/M21: the call-site lines for the flagged rows. Paid for only when a row will carry them — an
    // unchanged contract with no flagged caller does not scan the reference table at all.
    const std::vector<std::pair<NodeId, std::uint32_t>> callSites =
        incompatibleCount > 0 ? editCheckCallSites( ing, callee, callerIncompatible, g.keptForwards )
                              : std::vector<std::pair<NodeId, std::uint32_t>>{};

    std::vector<char> esc;
    const auto ex = [ & ]( std::string_view s ) -> std::string { return std::string( escapeXml( s, esc ) ); };

    // idea #11: the VERDICT-ONLY answer (editCheckVerdictOnlyText). Placed after every verdict number is fixed, like the
    // window above: it cannot move a count. PAGE1-SITES: when it is taken it ships (it lists every caller's call sites, or K of N
    // callers with the call for the rest), so the full document is not built.
    const EditCheckArityFacts arityFacts = editCheckArityFacts( ing, callee, overloadNodes, ecPathRel, editCheckStaleProofFor( root, maxFileBytes, excludes ) );
    const EditCheckVerdictFacts verdictFacts{ page, preview, verdict.status, incompatibleCount, overloadNodes.size(), unprovenDefs, declinedCalls,
                                              arityFacts.unread + arityFacts.callsUnread, arityFacts.staleCount,
                                              contract.defsUnmeasured, callee.declDefaults.fromDecl, notesDegraded,
                                              renderNoteChildren( ni, symbolNoteTarget( ni, ing, fsym ), esc ).empty()
                                                  && renderNoteChildren( ni, fileNoteTarget( ni, ing.files[ fsym.fileId ] ), esc ).empty(),
                                              callerIds.size() };
    // AT-STAMP-REUSE: one stamp per answer. Nothing between the candidate and the document writes to the work tree (both are
    // strings built in this call), so a second read could only repeat the first, three git children later.
    std::optional<std::string> stampRead;
    const std::string verdictLine = editCheckVerdictOnlyText( verdictFacts,
                                                              EditCheckSitesIn{ ing, g, root, fsym, ecPathRel( fsym.fileId ), VrRender{ ecSingleRoot, ecRootPrefix }, callerIds, overloadNodes },
                                                              stampRead );
    if( !verdictLine.empty() )
    {
        return verdictLine;   // PAGE1-SITES: the sites answer carries every row the full document would, plus the call lines
    }

    // card A1 — the preview sentence, FIRST, because every number below it is about bytes that are not on
    // disk and a reader who meets that fact at the end has already read the document as a fact about the tree.
    std::string out = "<!-- ripwire edit-check: ";
    if( preview )
    {
        out += "PREVIEW — preview=\"1\" says this document was computed from an edit payload that has NOT been written "
               "(the dry run form of this verb; flag spellings are omitted because a double hyphen is illegal inside an "
               "XML comment). The payload was spliced over SYM's definition span in memory — exactly the bytes the "
               "replace-symbol-body write verb would have produced, same line-ending harmonisation — that ONE file was "
               "re-parsed, the call graph rebuilt over the re-derived tree, and everything below measured on it. So a "
               "caller listed here, or flagged incompatible=\"1\" here, is what an apply WOULD produce, not what the tree "
               "holds now. No byte of the working tree was written. Every other file, the git HEAD baseline, at= and any "
               "note child are the REAL tree's. A payload whose splice raises the file's ERROR/MISSING node count is "
               "refused rather than answered; a payload the grammar RECOVERS (a de-indented Python body) is not "
               "detectably invalid and is answered on its recovered parse. The overwrite child is the CURRENT span the "
               "apply would replace, as the bytes are on disk: l=/end= its lines, bytes= its size, the CDATA the bytes "
               "(over the budget the CDATA is the head — shown= its size, capped=\"1\", elided_lines= the rest) — so "
               "preview then apply needs no read of the region first. ";
    }
    out += "SYM's contract (param count + publicness) NOW vs git HEAD — unchanged/new-symbol/"
                       "contract-change, or no-baseline when the root has no git HEAD to compare against (not a repository, or "
                       "no commit yet): then NOTHING is claimed about the contract, and a symbol is never called new for want "
                       "of a baseline — plus its 1-hop callers. A caller is flagged incompatible=\"1\" when its argument count "
                       "was reliably counted and NO definition in the folded set could accept it: every one's accepted arity RANGE "
                       "excludes it. A variadic or defaulted definition accepts a range (read off the signature for C, C++, Rust and "
                       "Go; elsewhere a wildcard), and an implicit-receiver definition (a Python/Ruby method, whose params counts "
                       "the self/cls the call site never writes) is never flagged. That makes the ARITY half "
                       "one-sided — a call the compared definitions could accept is never flagged — but it is NOT a proof that the "
                       "call site binds to THIS definition. Call edges are matched by NAME, so a receiver-qualified call to a "
                       "same-named callee this tool does not index (a standard-library or third-party method) is measured against "
                       "the one definition it does index; a clean, compiling tree can therefore carry a nonzero incompatible= with "
                       "nothing edited at all, and on a widely-shared name it can be most of that name's callers. Read incompatible= "
                       "as a fact about the tree as it stands — call sites worth OPENING, not a verdict — and status= as a fact "
                       "about the edit. Warm path hits the qheadsnap/qsnap "
                       "cache — never a full quality-delta style recompute. "
                       // §B11.3 — the FOLD, and its consequence, stated where the numbers are read. Everything below is
                       // a disclosure of arithmetic that was already happening silently.
                       "defs= is how many DEFINITIONS at this site (same file, same scope, same name — the overload set) "
                       "are folded into this one contract; a selector matching more than one SITE is refused instead, so "
                       "defs= only ever counts overloads. params_was and params_now are the MAX over that set on each side "
                       "(the same MAX the baseline snapshot stores), and publicness is the OR. That MAX has TWO "
                       "consequences, in opposite directions. It can read like a break and not be one: adding a WIDER "
                       "overload beside an unchanged one raises params_now with no existing definition altered, so it "
                       "reports status=\"contract-change\" with incompatible=\"0\" and a def row still carrying the old "
                       "parameter count — no seen caller breaks. And it can read like safety and not be: REMOVING an "
                       "overload whose parameter count is BELOW the MAX moves neither number, because the MAX survives "
                       "on both sides, while the call site that used the removed definition no longer binds. "
                       "defs_was=/defs_now= is what closes that: the count of definitions sharing this symbol's "
                       "DEFINITION SITE — same file, same scope, same name — on each side. That is the population the "
                       "baseline snapshot buckets by, so the two numbers answer the same question and are equal on an "
                       "unedited tree. A same-named definition in ANOTHER FILE is a different contract and is counted "
                       "on neither side, so defs_now= agrees with the root's defs= by construction and only defs_was= "
                       "can move it. "
                       "status is therefore the join of THREE was-vs-now facts — the params MAX, publicness, and the "
                       "definition COUNT — and change= names which of them carried it. "
                       "change= adds broken-callers when a seen caller is also flagged, but never on its own — for the "
                       "reason stated at the top: incompatible= describes the TREE and status= describes the EDIT, so a "
                       "headline must not turn on it. RESIDUAL: an overload whose arity changes "
                       "BELOW the MAX while the COUNT stays the same moves none of the three. "
                       "The root's incompatible= is the COUNT of flagged callers (a c row's incompatible=\"1\" is the "
                       "per-caller flag). sites_l= rides on a flagged row only: a c row's p= is where that CALLER is "
                       "DEFINED, and sites_l= is the ascending LINE list of its call-role reference sites to this name — "
                       "the lines to open, the same rows the uses verb prints, including the ones whose argument count "
                       "could not be counted (so sites_l= can be wider than the evidence the flag rests on). Two calls "
                       "on one line are ONE site. "
                       "p= is the definition the selector resolved to; when defs is above 1 EVERY folded "
                       "definition is listed as its own def row (p=, t=, params=), which is what tells a widened single "
                       "definition apart from an added overload. At defs=\"1\" no def row is emitted: the root's own p=/t= "
                       "is that definition, and params_now is its parameter count. "
                       // P3 (L7): next= defined where the reader meets it
                       "next= is the one pasteable follow-up: on a contract-change the uses verb on SYM (the call sites), "
                       "otherwise the test gate on the definition's file. "
                       // M11/§H7: the priced root, defined where it is met. Unconditional, like the attribute.
                       "est_tokens= prices THIS document, through the tool's ONE emitted-bytes estimator. ";
    // 2026-09-10: the window clause, emitted only when a window is actually active — see kEditCheckWindowLegend
    // for why the answer half of the document is exempt from it, and editCheckRowWindow for where that is enforced.
    if( rowWindow.active )
    {
        out += kEditCheckWindowLegend;
    }
    if( callee.declDefaults.fromDecl )
    {
        out += kEditCheckDefaultsFromDeclLegend;
    }
    const bool defaultsUntied = incompatibleCount > 0 && callee.declDefaults.untied > 0;   // only beside flags it may qualify
    if( defaultsUntied )
    {
        out += kEditCheckDefaultsUntiedLegend;
    }
    if( contract.defsUnmeasured )
    {
        out += "defs_unmeasured=\"1\": the HEAD baseline carries no definition COUNT for this symbol (a cache defect), so that "
               "fact was not compared — status= rests on the params MAX and publicness alone and cannot see a removed overload. ";
    }
    // H1: what callers= and incompatible= did not read, addressed to incompatible= by name — ahead of the floor tail, and
    // emitted exactly when the root carries unproven_defs= (graphlegend.h unprovenDefsVerbLegend).
    out += unprovenDefsVerbLegend( UnprovenDefsVerb::EditCheck, unprovenDefs > 0 );
    out += declinedCallsLegendWithGates( declinedCalls > 0, g.gateDeclinedCalls > 0, g.stdMemberDeclinedCalls > 0 );   // exactly when the root carries declined_calls=
    out += arityFacts.legend();
    // §H4 §3.4: the shared floor + counting-unit tail, appended from the ONE constant every graph-count verb
    // splices. It is load-bearing HERE more than anywhere: callers="1" on a symbol with an unmodelled second
    // caller is the exact shape §H4 measured, and this legend's own "the tree as it stands" paragraph reads
    // as if the caller SET were complete.
    out += graphCountDisclosure( rw::graphGaugeClauses( g ) );
    out += modScopeLegend( editCheckShowsModuleScope( ing, callerIds, callerIncompatible, rowWindow ) );   // #60
    // L3 follow-up (CodeRabbit 4053600616): notes.h's ONE marker, spelled identically on every notes-surfacing
    // emitter — absent on a clean read (no sidecar, every line parsed, or `ni` itself null, as the MCP verb
    // passes today), so the L3 inertness contract holds.
    if( notesDegraded )
    {
        out += " ";  out += notes::kNotesDegradedReading;  out += ".";   // plain text: this whole block is ONE open comment
    }
    out += "-->";
    // §B14 — composed on std::string, NOT snprintf'd into a fixed buffer. `ex()` has already escaped the name
    // and the path, so a truncating snprintf here would cut the ESCAPED form: mid-entity, mid-attribute-name or
    // mid-UTF-8, i.e. a document xmllint rejects at exit 0 (measured: clean at a 456-byte path, broken at 458,
    // and as low as 228 RAW bytes once `&`/`'` expand 5:1/6:1 before the buffer). See serialize.h's
    // FIXED-BUFFER RULE for the escaper-side test that separates this shape from the safe one.
    out += "<edit-check sym=\"";  out += ex( fsym.name );
    out += "\" t=\"";             out += symTag( fsym.kind );
    out += "\" p=\"";             out += ex( ecPathRel( fsym.fileId ) );
    out += ":";                   out += std::to_string( fsym.line );
    out += "\" status=\"";        out += verdict.status;   // the JOINED verdict, never editCheckContractVsHead's metric half alone
    out += "\"";
    // §B11.3 — DISCLOSE THE FOLD. The was/now pair is a MAX over `overloadNodes`, and the reader had no way to
    // learn the set was bigger than one: `--callers` on the same name says defs="2" while this verb reported a
    // scalar and named ONE definition site in p=. defs= is emitted UNCONDITIONALLY (not "absent when 1", the
    // map's `overloads=` convention) precisely because the sibling it is read against, --callers, always emits
    // it — an attribute a reader has never seen present cannot warn them.
    char defsAttr[ 32 ];
    rw::formatTo( defsAttr, sizeof( defsAttr ), " defs=\"{}\"", overloadNodes.size() );
    out += defsAttr;
    if( contract.defsUnmeasured )
    {
        out += " defs_unmeasured=\"1\"";   // defined in the legend clause emitted only beside it
    }
    if( std::string_view( verdict.status ) == "contract-change" )
    {
        char cc[ 192 ];
        rw::formatTo( cc, sizeof( cc ), " params_was=\"{}\" params_now=\"{}\" public_was=\"{}\" public_now=\"{}\" defs_was=\"{}\" defs_now=\"{}\"",
                       contract.wasParams, contract.nowParams, contract.wasPublic ? 1 : 0, contract.nowPublic ? 1 : 0,
                       contract.wasDefs, contract.nowDefs );
        out += cc;
        // change= sits AFTER the was/now group, never between its members: those four attributes are read as
        // two adjacent pairs (here and in the gate), and an attribute inserted mid-group breaks that silently.
        // Composed from fixed tokens only — no corpus text reaches it, so it needs no escaping.
        out += " change=\"";  out += verdict.change;  out += "\"";
    }
    // the flagged-caller COUNT beside the caller count. A contract-change with every caller unflagged is the
    // additive-overload shape the legend names, and "zero rows carry incompatible=" was previously an ABSENCE
    // the reader had to notice rather than a number they could read. (Counted above — the headline needs it.)
    char callersOpen[ 64 ];
    rw::formatTo( callersOpen, sizeof( callersOpen ), " callers=\"{}\" incompatible=\"{}\"", callerIds.size(), incompatibleCount );
    out += callersOpen;
    if( callee.declDefaults.fromDecl )
    {
        out += " defaults_from=\"decl\"";   // beside the incompatible= it widened; defined by the clause emitted only with it
    }
    if( defaultsUntied )
    {
        out += " defaults_untied=\"" + std::to_string( callee.declDefaults.untied ) + "\"";   // beside the flags it may qualify
    }
    out += unprovenDefsAttrXml( unprovenDefs );   // H1: beside the incompatible= it qualifies; absent at zero
    out += declinedCallsAttrXml( declinedCalls ); // callers the resolver declined to bind that could have meant it; absent at zero
    out += arityFacts.attrs( ex );   // beside the incompatible= they qualify
    // r26-stamp Task A: the HEAD baseline this contract compares against is only meaningful pinned to a
    // commit (+dirty state) — omitted entirely on a non-git root. Appended LAST (after every pre-existing
    // attribute) so an existing substring-adjacency assertion elsewhere (e.g. "status=\"x\" callers=\"N\"")
    // never silently breaks the way test/prcontextcheck.sh's did until this same placement rule was applied
    // there too.
    out += stampRead ? gitstamp::atAttrOf( *stampRead ) : gitstamp::atAttr( root );   // the candidate's read, when it made one
    // §H4 §3.4: LAST, after at= — same placement rule, same reason (no existing attribute-adjacency
    // assertion in test/ can break on an attribute appended past the end of every group).
    out += graphCountFloorAttrXml( g );   // M15: gauge + marker
    // R-E (2026-08-17 harvest): root= — same placement rule as kGraphCountFloorAttrXml above (truly last,
    // after every pre-existing attribute, so no substring-adjacency assertion in test/ can break).
    if( ecSingleRoot ) { out += " root=\"";  out += ex( root );  out += "\""; }
    // card A1: TRULY last — same placement rule as root= and kGraphCountFloorAttrXml above, and for the same
    // reason (no attribute-adjacency assertion anywhere in test/ can break on an attribute appended past the
    // end of every group). Absent, not "0", when the document is the ordinary post-hoc answer.
    if( preview ) { out += " preview=\"1\""; }
    // P3 (L7, nextverb.h): the one follow-up — a contract-change wants the call SITES (--uses), anything else the
    // tests that reach the definition's file (--test-gate=FILE).
    out += nextAttrXml( std::string_view( verdict.status ) == "contract-change" ? nextFlag( "--uses=", fsym.name )
                                                                                : nextFlag( "--test-gate=", ecPathRel( fsym.fileId ) ) );
    // 2026-09-10 — the CONTEXT listing's disclosure, appended past the end of every pre-existing attribute
    // group for the placement reason stated at root=/preview= above. Rule 1's noun-prefixed pair plus rule 6's
    // paging half (pageview.h), describing the UNFLAGGED rows and only those. Silent on an answer that fits.
    out += editCheckWindowAttrs( rowWindow, pageLimit, pageOffset );
    if( notesDegraded ) { out += notes::kNotesDegradedAttr; }   // L3 follow-up (CodeRabbit 4053600616)
    out += ">";
    // L3/D5 note surfacing (paper-noteedit): a note targeting THIS symbol (its canonical id) or the FILE it
    // is defined in rides as a <note> child of <edit-check>, same shape/order/escaping renderNoteChildren
    // already gives --for/--expand — reused verbatim, never re-matched here. Symbol notes first (the more
    // specific target), then file notes. Both calls are null-safe and return "" when `ni` is nullptr, so a
    // no-notes run (or the MCP call site, which passes no index this round) emits zero new bytes.
    out += renderNoteChildren( ni, symbolNoteTarget( ni, ing, fsym ), esc );
    out += renderNoteChildren( ni, fileNoteTarget( ni, ing.files[ fsym.fileId ] ), esc );
    // §B11.3 — one row per FOLDED definition, so the set behind the scalar is nameable. Emitted only above
    // defs="1" (at 1 the row would restate the root's own p=/t=, and params_now already IS its parameter
    // count — a stated rule in the legend, not a silent omission). Order is `overloadNodes`' own ascending
    // node id, which editCheckOverloadSet builds by a forward walk of ing.symbols → deterministic, and the
    // first row is always the definition p= names.
    if( overloadNodes.size() > 1 )
    {
        for( NodeId ov : overloadNodes )
        {
            const Symbol& os = ing.symbols[ov];
            out += "<def p=\"";  out += ex( ecPathRel( os.fileId ) );          // §B14 — std::string, not char[512]
            out += ":";          out += std::to_string( os.line );
            out += "\" t=\"";    out += symTag( os.kind );
            out += "\" params=\""; out += std::to_string( std::uint32_t( os.params ) );
            out += "\"/>";
        }
    }
    // THE PARTITION-PRESERVING WINDOW. Document ORDER is untouched — the rows still come out in the
    // (file, line, name) order editCheckCallers sorted them into — because the window advances on UNFLAGGED
    // rows only: a flagged row is emitted wherever it sorts, on every page, and never counts against the
    // page. Hoisting the flagged rows to the front would have windowed just as safely and reordered a
    // document other gates read positionally; this way an uncapped answer is byte-identical to what it was.
    std::size_t unflaggedIndex = 0;
    for( NodeId c : callerIds )
    {
        if( !callerIncompatible[c] && !rowWindow.holds( unflaggedIndex++ ) )
        {
            continue;
        }
        const Symbol& cs = ing.symbols[c];
        out += "<c n=\"";   out += ex( cs.name );                        // §B14 — std::string, not char[512]
        out += "\" p=\"";   out += ex( ecPathRel( cs.fileId ) );
        out += ":";         out += std::to_string( cs.line );
        out += "\"";
        if( callerIncompatible[c] )
        {
            out += " incompatible=\"1\"";
            // P3/M21: the lines to OPEN, beside the caller p= that only says where the caller is DEFINED.
            if( const std::string siteList = editCheckSiteList( callSites, c ); !siteList.empty() )
            {
                out += " sites_l=\"";  out += siteList;  out += "\"";
            }
        }
        out += "/>";
    }
    out += "</edit-check>";
    editCheckPriceRoot( out );   // M11: the priced root, LAST — the price covers every byte above it
    return out;
}

}   // namespace rw
