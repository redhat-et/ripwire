#pragma once
// mergescoutcontract.h — the CONTRACT lane of --merge-scout (r1204 E8 / X8): a merge break that is cross-symbol.
//
// mergescout.h's two pair classes are both about the SAME place: a symbol two arms both changed (conflict), or two
// symbols in one file (risk). The break this lane names sits in two DIFFERENT places that merge textually clean: arm A
// changes a callee's parameter list (and refits the callers it knows), arm B adds or edits a caller that still passes the
// old list. Measured on three fixtures (Python, TypeScript, C++): the pair row read conflicts="0" risks="0" on every
// one, while --edit-check on the merged tree proved the break. This lane answers it before the merge exists.
//
// THE RULE, per ordered pair (the changing arm, the site arm) — both directions of every pair are asked:
//   1. the changing arm moved a definition site's parameter count against its own merge base (ChangedSym::contractMoved,
//      read at index time from the two trees mergescout.h already diffs: no tree is opened for an arm that moved none);
//   2. the site arm's tree holds a call to that NAME inside a symbol the site arm changed and the changing arm did not
//      (a symbol both changed is already the pair's same-symbol conflict, and its resolution decides the call);
//   3. that call is VALID on its own arm's tree — some definition of the name there admits its argument count — and
//   4. PROVEN incompatible with EVERY definition of the name the MERGED tree would hold: every one on the changing
//      arm's tree, and every one the site arm itself added or changed (its own work survives the merge too — a site arm
//      that brings its own same-named function and calls THAT is a clean merge, the M6 false row of the pre-push
//      review). The test is --edit-check's own arity test (editcheck.h editCheckProvenIncompatible over
//      editCheckArities: declaration defaults, variadics, implicit receivers and unreadable lists are all wildcards
//      that withhold the row).
// 3 and 4 together are one-sided: a row is a call that worked where it was written and cannot bind anywhere on the other
// arm. The binding itself is by NAME (the same limit --edit-check states), so a row is evidence, and the count a floor:
// a call at file scope, a call whose argument list is not countable, a name with any definition that still admits the
// call, an Elixir name/arity key and a publicness-only change draw no row. amb_defs= says when the name has more than
// one definition site in that merged set.
//
// COST: nothing unless some arm moved a parameter count. Then the changing arm's tree and each other arm's tree are
// re-read (git-archive + the per-sha ingest cache mergescout.h's index pass already filled, so the parse is a cache
// load), two trees alive at a time. A tree that cannot be re-read is disclosed on the pair (contracts_ok="0"), never
// read as "no break".

#include "mergescout.h"
#include "editcheck.h"          // EditCheckCalleeTest / editCheckProvenIncompatible — the arity test, shared with --edit-check
#include "graph.h"              // langCompatible

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>          // std::tie — the candidate and row orders
#include <utility>
#include <vector>

namespace rw
{
namespace mergescout
{

// One arm's tree as the contract lane reads it: the ingest (references and symbols) plus the root its paths hang off,
// which the arity test re-reads source text from. The working-tree arm borrows the caller's own ingest; a named arm
// owns a git-archive temp copy, removed when this goes out of scope.
struct ContractTree
{
    IngestResult          owned;
    const IngestResult*   ing = nullptr;   // null: the tree could not be re-read
    std::string           root;
    quality::TmpTreeGuard guard;
};

struct ContractTreeSource
{
    const std::string&              root;
    const IngestResult&             workingIng;
    const std::vector<std::string>& excludes;
    std::size_t                     maxFileBytes;
    std::string                     repoHex;
    std::string                     exclHex;
};

inline std::unique_ptr<ContractTree> loadContractTree( const ContractTreeSource& src, const Arm& arm )
{
    auto tree = std::make_unique<ContractTree>();
    if( arm.ref == kWorkingTreeRef )
    {
        tree->ing  = &src.workingIng;
        tree->root = src.root;
        return tree;
    }
    if( arm.tipSha.empty() )
    {
        return tree;
    }
    const std::string tmpRoot = quality::materializeCommitTree( src.root, arm.tipSha, "qms", /*pruneCrawlSkipDirs=*/true );
    if( tmpRoot.empty() )
    {
        return tree;
    }
    tree->guard.p = tmpRoot;
    tree->root    = tmpRoot;
    const std::string cachePath = msCachePath( src.repoHex, src.exclHex, arm.tipSha );
    tree->owned = ingestTrackedTree( tmpRoot.c_str(), src.excludes, std::string_view( cachePath ), src.maxFileBytes, /*captureValueUses=*/false );
    tree->ing   = &tree->owned;
    return tree;
}

inline const ChangedSym* changedSymByKey( const std::vector<ChangedSym>& changed, std::uint64_t key )
{
    const auto at = rw::sortutil::lowerBound( changed.begin(), changed.end(), key, []( const ChangedSym& s, std::uint64_t k ) { return s.key < k; } );
    return ( at != changed.end() && at->key == key ) ? &*at : nullptr;
}

inline std::uint64_t contractSymKey( const ContractTree& tree, const Symbol& s )
{
    return quality::pathQualifiedKey( relForHash( tree.ing->files[ s.fileId ], tree.root ), s );
}

// A definition site whose parameter count the arm moved, under the name a call site would spell.
struct ContractCandidate
{
    std::string       name;
    Lang              lang;
    const ChangedSym* sym;
};

// The arm's moved contracts, named: one pass over its tree's symbols, keyed the way the arm's changed list is.
// Sorted by (name, file, id) so the row a name draws is the same one every run.
inline std::vector<ContractCandidate> contractCandidates( const Arm& arm, const ContractTree& tree )
{
    std::vector<ContractCandidate> cands;
    for( const Symbol& s : tree.ing->symbols )
    {
        if( s.fileId >= tree.ing->files.size() || s.endByte <= s.sigStartByte )
        {
            continue;
        }
        const ChangedSym* moved = changedSymByKey( arm.changed, contractSymKey( tree, s ) );
        if( moved != nullptr && moved->contractMoved && !moved->fileLevel )
        {
            cands.push_back( ContractCandidate{ s.name, s.lang, moved } );
        }
    }
    std::sort( cands.begin(), cands.end(), []( const ContractCandidate& x, const ContractCandidate& y )
               { return std::tie( x.name, x.sym->file, x.sym->id, x.sym->key ) < std::tie( y.name, y.sym->file, y.sym->id, y.sym->key ); } );
    cands.erase( std::unique( cands.begin(), cands.end(), []( const ContractCandidate& x, const ContractCandidate& y )
                              { return x.name == y.name && x.sym == y.sym; } ), cands.end() );
    return cands;
}

// Every symbol of `tree` spelled `name` in a language the call's own can bind across (graph.h langCompatible).
inline std::vector<NodeId> contractNamesakes( const ContractTree& tree, std::string_view name, Lang callLang )
{
    std::vector<NodeId> nodes;
    for( NodeId i = 0; i < tree.ing->symbols.size(); ++i )
    {
        const Symbol& s = tree.ing->symbols[i];
        if( s.name == name && s.fileId < tree.ing->files.size() && langCompatible( s.lang, callLang ) )
        {
            nodes.push_back( i );
        }
    }
    return nodes;
}

// How many definition SITES the name has there (a C-family declaration is its definition's contract, not a second one).
inline std::uint32_t contractDefinitionSites( const ContractTree& tree, std::span<const NodeId> namesakes )
{
    std::vector<std::uint64_t> keys;
    for( NodeId n : namesakes )
    {
        const Symbol& s = tree.ing->symbols[n];
        if( !langCompatible( s.lang, Lang::C ) || isDefinitionNotDeclaration( s ) )
        {
            keys.push_back( contractSymKey( tree, s ) );
        }
    }
    rw::sortutil::sortUnique( keys );
    return std::uint32_t( keys.size() );
}

// Is this reference a call the lane can judge: a counted call, written inside a symbol, not one a forwarder stands for
// (no graph here, so a forwarded reference stays out — model.h forwardCounts' rule for a reader without one).
inline bool contractJudgeableCall( const IngestResult& ing, const Reference& r ) noexcept
{
    return r.role == RefRole::Call && !r.isInherit && !r.isDocLink && !r.isCompose && !r.forwarded && r.argCountKnown
        && r.fromSymbol < ing.symbols.size() && ing.symbols[ r.fromSymbol ].fileId < ing.files.size();
}

struct ContractPairTrees
{
    std::size_t         byArm;
    std::size_t         siteArm;
    const Arm&          armBy;
    const Arm&          armSite;
    const ContractTree& byTree;
    const ContractTree& siteTree;
};

// One candidate name against the site arm's calls to it: rules 2-4 of this file's header.
inline void contractBreaksForName( std::vector<ContractBreak>& out, const ContractPairTrees& p, const ContractCandidate& cand )
{
    const IngestResult& siteIng = *p.siteTree.ing;
    const IngestResult& byIng   = *p.byTree.ing;
    const std::vector<NodeId> byNodes   = contractNamesakes( p.byTree, cand.name, cand.lang );
    const std::vector<NodeId> siteNodes = contractNamesakes( p.siteTree, cand.name, cand.lang );
    if( byNodes.empty() || siteNodes.empty() )
    {
        return;   // the name is gone from one side: a deletion is the changed-symbol rows' story, not an arity one
    }
    EditCheckCalleeTest byTest( byIng, byIng.symbols[ byNodes.front() ], byNodes, {} );
    EditCheckCalleeTest siteTest( siteIng, siteIng.symbols[ siteNodes.front() ], siteNodes, {} );
    EditCheckSources    sources( siteIng, EditCheckSpliced{} );
    // rule 4's second half: the definitions of the name the site arm authored, which the merge keeps beside the changing arm's
    std::vector<NodeId> ownNodes;
    for( NodeId n : siteNodes )
    {
        const std::uint64_t key = contractSymKey( p.siteTree, siteIng.symbols[n] );
        if( changedSymByKey( p.armSite.changed, key ) != nullptr && changedSymByKey( p.armBy.changed, key ) == nullptr )
        {
            ownNodes.push_back( n );
        }
    }
    std::optional<EditCheckCalleeTest> ownTest;
    if( !ownNodes.empty() )
    {
        ownTest.emplace( siteIng, siteIng.symbols[ ownNodes.front() ], ownNodes, std::span<const ProvenSite>{} );
    }
    const std::uint32_t defSites = contractDefinitionSites( p.byTree, byNodes ) + contractDefinitionSites( p.siteTree, ownNodes );
    for( const Reference& r : siteIng.references )
    {
        if( !contractJudgeableCall( siteIng, r ) || r.calleeName.str() != cand.name || !langCompatible( r.lang, cand.lang ) )
        {
            continue;
        }
        const Symbol&       caller    = siteIng.symbols[ r.fromSymbol ];
        const std::uint64_t callerKey = contractSymKey( p.siteTree, caller );
        if( changedSymByKey( p.armSite.changed, callerKey ) == nullptr || changedSymByKey( p.armBy.changed, callerKey ) != nullptr )
        {
            continue;   // rule 2: the site arm's own work, and not a symbol the pair already fights over
        }
        if( editCheckProvenIncompatible( siteTest, sources, r ) || !editCheckProvenIncompatible( byTest, sources, r ) )
        {
            continue;   // rules 3 and 4
        }
        if( ownTest && !editCheckProvenIncompatible( *ownTest, sources, r ) )
        {
            continue;   // rule 4: a definition the site arm brings with it admits the call
        }
        const std::string siteFile( relForHash( siteIng.files[ r.fileId < siteIng.files.size() ? r.fileId : caller.fileId ], p.siteTree.root ) );
        ContractBreak row;
        row.byArm     = p.byArm;
        row.siteArm   = p.siteArm;
        row.file      = cand.sym->file;
        row.id        = cand.sym->id;
        row.paramsWas = cand.sym->paramsWas;
        row.paramsNow = cand.sym->params;
        row.callerId  = canonicalId( relForHash( siteIng.files[ caller.fileId ], p.siteTree.root ), caller.scope, caller.name );
        row.siteFile  = siteFile;
        row.siteLine  = r.line;
        row.args      = r.argCount;
        row.ambDefs   = defSites > 1 ? defSites : 0;
        out.push_back( std::move( row ) );
    }
}

// One ordered pair. A name with several moved definition sites (a declaration beside its definition, two files) is
// asked once, under its first candidate: the test reads every definition of the name either way.
inline void contractBreaksForPair( std::vector<ContractBreak>& out, const ContractPairTrees& p, const std::vector<ContractCandidate>& cands )
{
    for( std::size_t k = 0; k < cands.size(); ++k )
    {
        if( k > 0 && cands[k].name == cands[ k - 1 ].name && langCompatible( cands[k].lang, cands[ k - 1 ].lang ) )
        {
            continue;
        }
        contractBreaksForName( out, p, cands[k] );
    }
}

inline bool armMovedAContract( const Arm& arm ) noexcept
{
    return std::any_of( arm.changed.begin(), arm.changed.end(), []( const ChangedSym& s ) { return s.contractMoved && !s.fileLevel; } );
}

// The lane. Fills result.contracts (sorted: changing arm, callee, site) and result.contractPairsUnread.
inline void attachContractBreaks( ScoutResult& result, const std::string& root, const IngestResult& workingIng,
                                  const std::vector<std::string>& excludes, std::size_t maxFileBytes )
{
    if( !result.ok || std::none_of( result.arms.begin(), result.arms.end(), armMovedAContract ) )
    {
        return;   // the common case: no arm moved a parameter count, no tree is opened, the answer is byte-identical
    }
    const ContractTreeSource src{ root, workingIng, excludes, maxFileBytes, quality::cacheRootKeyHex( root ), msExclHex( excludes ) };
    for( std::size_t by = 0; by < result.arms.size(); ++by )
    {
        const Arm& armBy = result.arms[by];
        if( !armMovedAContract( armBy ) )
        {
            continue;
        }
        const std::unique_ptr<ContractTree>  byTree = loadContractTree( src, armBy );
        const std::vector<ContractCandidate> cands  = byTree->ing != nullptr ? contractCandidates( armBy, *byTree ) : std::vector<ContractCandidate>{};
        for( std::size_t site = 0; site < result.arms.size(); ++site )
        {
            const Arm& armSite = result.arms[site];
            if( site == by || armSite.changed.empty() )
            {
                continue;
            }
            const std::unique_ptr<ContractTree> siteTree = byTree->ing != nullptr ? loadContractTree( src, armSite ) : nullptr;
            if( siteTree == nullptr || siteTree->ing == nullptr )
            {
                // a tree the index pass read could not be read again: the pair's contract count is unknown, not zero
                DISCLOSE( result, ScoutResult::DisclosureWhy::ContractTreeUnavailable, "merge-scout: an arm's tree could not be re-read for the contract lane — contracts unknown for the pair" );
                result.contractPairsUnread.emplace_back( std::min( by, site ), std::max( by, site ) );
                continue;
            }
            contractBreaksForPair( result.contracts, ContractPairTrees{ by, site, armBy, armSite, *byTree, *siteTree }, cands );
        }
    }
    std::sort( result.contracts.begin(), result.contracts.end(), []( const ContractBreak& x, const ContractBreak& y )
               {
                   return std::tie( x.byArm, x.file, x.id, x.siteArm, x.siteFile, x.siteLine, x.callerId, x.args )
                        < std::tie( y.byArm, y.file, y.id, y.siteArm, y.siteFile, y.siteLine, y.callerId, y.args );
               } );
    rw::sortutil::sortUnique( result.contractPairsUnread );
}

}}   // namespace rw::mergescout
