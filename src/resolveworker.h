#pragma once
#if !defined( RIPWIRE_GRAPH_TU )
#error "resolveworker.h is a SECTION of src/graph.h's translation unit - include it only from graph.h (see the resolve-worker note there)"
#endif

// resolveworker.h - the reference-resolution loop's own state and rules, carved VERBATIM out of
// buildGraph (src/graph.h) on 2026-11-30. Same contract as every ingest_*.h / verbs_*.h section: it
// reopens `namespace rw`, sees every #include and every type graph.h declared above it, is included
// exactly once, and adds no API surface. RIPWIRE_GRAPH_TU is the enforcement.
//
// WHAT MOVED, AND WHY. buildGraph used to declare, between its table build and its loop, 13 stateful
// objects and 33 `[&]`-capturing lambdas, then run a 2,000-line loop over `ing.references` through
// them. Nothing named that set: which of buildGraph's ~160 locals the loop could reach was whatever
// `[&]` happened to capture, and the resolver's per-call scratch, its cross-reference memos and its
// census counters sat on `mutable` members behind `const` methods - so the loop's non-reentrancy was
// real and invisible. ResolveWorker is that set, named: ResolveRefs is the loop's INPUTS, the worker
// OWNS the per-reference scratch and the memos, and the 33 lambdas are its member functions.
//
// ONE worker is constructed and the loop runs through it (ResolveWorker::resolveAll), so this change
// resolves every reference exactly as before - byte-identical output is the contract. Running N
// workers over ranges of ing.references is a separate change; what this file buys it is that the state
// to replicate is now enumerated in one place instead of inferred from a capture list.
//
// The bodies are byte-identical to the lambdas they came from (resolveAll's is re-indented by four,
// nothing else), so `git diff -M --color-moved --color-moved-ws=allow-indentation-change` reads the
// whole carve as a move.

namespace rw
{

// accumulate per (from,to): summed per-ref confidence + an integer ref count (key = from<<32|to).
// weight = (confSum/nref)·√nref = confidence·√num_refs — diminishing returns on repeat refs.
struct EdgeAcc { float confSum = 0.f; std::uint32_t nref = 0; std::uint8_t marks = 0; };   // marks: resolve.h EdgeMark (EDGE-FLAGS)
using KeyedBinding = std::pair<std::uint64_t, std::uint32_t>;

// MULTI-ROOT: name-based resolution NEVER crosses workspace roots, and ONE statement of that rule serves
// both readers - buildGraph's own `sameRoot` lambda (its later phases) and ResolveWorker::sameRoot (the
// loop). fileRoot is EMPTY on a single-root run, so this is constant-true there.
inline bool sameWorkspaceRoot( const IngestResult& ing, bool multiRoot, NodeId candSym, std::uint32_t refFileId ) noexcept
{
    return !multiRoot || ing.fileRoot[ ing.symbols[ candSym ].fileId ] == ing.fileRoot[ refFileId ];
}


// ResolveOut — everything the resolve loop APPENDS TO or COUNTS, one per worker. The loop used to write these
// straight into the Graph; a parallel loop cannot, so each worker fills its own and `mergeResolveOut` folds the
// set into the Graph afterwards.
//
// WHAT MAKES THE MERGED ORDER FIXED BY CONSTRUCTION, independently of which worker finished when:
//   * every worker resolves ONE ascending range of ing.references (resolveRanges below cuts the ranges on FILE
//     boundaries), so worker w's rows are in reference order and worker w's last reference precedes worker w+1's
//     first. Concatenating the buffers in WORKER-INDEX order is therefore the serial loop's row order, exactly —
//     not "the order that happened to come out", and not a sort that has to break ties;
//   * the counters are integers, so their sum does not depend on the order they are added in;
//   * `declinedCand` carries each decline's candidate list VERBATIM instead of an interned list number, and
//     mergeResolveOut interns the lists itself, in reference order, into the one Graph pool. The numbering is
//     the serial loop's numbering, so declinedListCallCount and the uint32-offset ceiling behave identically;
//   * the edge accumulator is NOT in here. Its key is ( r.fromSymbol, target ) and `fromSymbol` is a symbol of
//     the reference's own FILE, so no two workers ever touch one key: each worker's `acc` entries are moved into
//     the shared table at the merge and no float is ever summed across a worker boundary (float addition is not
//     associative, and a reduction that leaned on it would be exactly the thread-timing dependence CLAUDE.md's
//     non-negotiable 2 forbids — byte-identity on five corpora would be evidence about schedules, not a property).
// The RIPWIRE_STATS `[mem]` counters a worker's own objects carry, copied out of them when its range ends so the
// report does not need the worker alive. Every field is a COUNT, so the report's totals are plain sums.
struct ResolveStats
{
    std::size_t elementCalls = 0, elementPushes = 0, elements = 0, depthCut = 0, arrowCalls = 0, arrowVisits = 0;
    std::size_t gwCalls = 0, gwWalks = 0, gwCones = 0, gwMeant = 0, gwAnswered = 0, meantAsks = 0;
    std::size_t ownedAsks = 0, plausibleReads = 0, baseEdgePairs = 0, chainAsks = 0, chainPasses = 0;
    std::size_t coneAsks = 0, coneBuilds = 0, methodAsks = 0, methodWalks = 0, methodKept = 0;
    std::size_t globAsks = 0, globAnswers = 0, globReads = 0, globVerdicts = 0;
    std::size_t canonAsks = 0, canonKeyed = 0, inheritedAsks = 0, inheritedWalks = 0;
    std::size_t clauseAsks = 0, clauseReads = 0, levelsQueued = 0, reachAsks = 0, reachKept = 0;
    std::size_t ladderSites = 0, ladderCands = 0, ladderGrouped = 0, ladderScopeAsks = 0, ladderScopeReads = 0, ladderByFile = 0;
    std::size_t memoNames = 0, memoLists = 0, memoBytes = 0, memoMaxBytes = 0;   // langCandMemo's size when a worker's range ends

    void add( const ResolveStats& o ) noexcept
    {
        elementCalls += o.elementCalls; elementPushes += o.elementPushes; elements += o.elements; depthCut += o.depthCut;
        arrowCalls += o.arrowCalls;     arrowVisits += o.arrowVisits;
        gwCalls += o.gwCalls;           gwWalks += o.gwWalks;       gwCones += o.gwCones;   gwMeant += o.gwMeant;
        gwAnswered += o.gwAnswered;     meantAsks += o.meantAsks;
        ownedAsks += o.ownedAsks;       plausibleReads += o.plausibleReads;                 baseEdgePairs += o.baseEdgePairs;
        chainAsks += o.chainAsks;       chainPasses += o.chainPasses;
        coneAsks += o.coneAsks;         coneBuilds += o.coneBuilds; methodAsks += o.methodAsks;
        methodWalks += o.methodWalks;   methodKept += o.methodKept;
        globAsks += o.globAsks;         globAnswers += o.globAnswers;   globReads += o.globReads;   globVerdicts += o.globVerdicts;
        canonAsks += o.canonAsks;       canonKeyed += o.canonKeyed; inheritedAsks += o.inheritedAsks; inheritedWalks += o.inheritedWalks;
        clauseAsks += o.clauseAsks;     clauseReads += o.clauseReads;   levelsQueued += o.levelsQueued;
        reachAsks += o.reachAsks;       reachKept += o.reachKept;
        ladderSites += o.ladderSites;   ladderCands += o.ladderCands;   ladderGrouped += o.ladderGrouped;
        ladderScopeAsks += o.ladderScopeAsks;                           ladderScopeReads += o.ladderScopeReads;
        ladderByFile += o.ladderByFile;
        memoNames += o.memoNames;       memoLists += o.memoLists;       memoBytes += o.memoBytes;
        memoMaxBytes = std::max( memoMaxBytes, o.memoMaxBytes );
    }
};

// A per-symbol counter array over the ONE symbol-id span a worker's references name. A worker owns whole FILES
// and symbol ids are assigned in file order (the crawl is sorted before ids are assigned), so the spans are
// tight and nearly disjoint: the whole SET then costs about one array over the symbols rather than one array
// per worker — on llvm-project the difference between ~25 MiB and ~430 MiB of zero-filled counters. Dense
// inside the span and unaskable outside it: the span is derived from the very references the worker resolves,
// so a symbol it counts is in it by construction.
struct SymSpanCounts
{
    std::uint32_t              base = 0;
    std::vector<std::uint32_t> count;

    void cover( std::uint32_t lo, std::uint32_t hi )   // inclusive; lo > hi is an empty span
    {
        base = lo;
        count.assign( hi >= lo ? std::size_t( hi - lo ) + 1 : std::size_t( 0 ), 0u );
    }
    bool holds( std::uint32_t id ) const noexcept { return id >= base && std::size_t( id - base ) < count.size(); }
    std::uint32_t& operator[]( std::uint32_t id ) noexcept
    {
        EXPECTS( holds( id ), "a worker counts only the symbols its own references name" );
        return count[ id - base ];
    }
};

// RESOLVER-LADDER stage 0: what one callee spelling's calls had in common, under RIPWIRE_STATS only (reportNameHist prints
// `[mem] name_hist amb_top` / `amb_total` / `unres_top` / `cands_top`). Every field is a count or a language bit set, so the
// merge is a plain sum / OR and the report is the same at any worker count.
struct NameResolveHist
{
    // split calls (the ambOut sites): how many had a target in the caller's own file, in a file it includes, in its
    // directory; were member calls; were member calls the ladder PROVED (a receiver it could read); bound by name only
    std::uint32_t amb = 0, ambSameFile = 0, ambImported = 0, ambSameDir = 0, ambMember = 0, ambRecvKnown = 0, ambNameOnly = 0;
    std::uint64_t ambTargets = 0;                        // the split's non-self targets, summed
    std::uint32_t unres = 0, unresFromLangs = 0, unresDefLangs = 0;   // unresolved sites; bit per Lang of the callers / of the defs
    std::uint32_t ladderSites = 0;
    std::uint64_t ladderCands = 0;                       // ladderProves asks those sites cost

    void add( const NameResolveHist& o ) noexcept
    {
        amb += o.amb;                 ambSameFile += o.ambSameFile;   ambImported += o.ambImported;   ambSameDir += o.ambSameDir;
        ambMember += o.ambMember;     ambRecvKnown += o.ambRecvKnown; ambNameOnly += o.ambNameOnly;   ambTargets += o.ambTargets;
        unres += o.unres;             unresFromLangs |= o.unresFromLangs;                            unresDefLangs |= o.unresDefLangs;
        ladderSites += o.ladderSites; ladderCands += o.ladderCands;
    }
};

struct ResolveOut
{
    // ── per-symbol counters over this worker's symbol span; integer, so the sum is order-independent ────────
    SymSpanCounts              unresolvedOut, declinedOut, ambOut, locPinOut;
    CallDispositionCounts      callDispositions {};
    CallDispositionCounts      subscriptDispositions {};   // a proven subscript's tally: outside the census's call population
    std::size_t                externalCalls = 0, inertDeclinedCalls = 0, gateDeclinedCalls = 0, stdMemberDeclinedCalls = 0;
    // ── rows in reference order ─────────────────────────────────────────────────────────────────────────────
    std::vector<NodeId>                          inertDeclinedCaller;
    std::vector<std::pair<NodeId, std::uint32_t>> unresolvedSites;     // re-sorted after the merge, as before
    std::vector<std::pair<NodeId, std::uint32_t>> stdMemberDeclines;   // the same
    std::vector<std::uint32_t>                   keptForwards;         // ascending: the loop walks the references in order
    std::vector<std::uint32_t>                   externalCallSites;    // the same order: Graph::externalCallSites (USES-EXTERNAL-CREDIT)
    std::vector<ProvenSite>                      provenSites;
    // ── the tier-3 / gate declines: one record each, naming a list in this worker's OWN interned pool ───────
    //    The pool is deduplicated exactly as the Graph's is (internCandidateList, which Graph::internDeclinedList
    //    also uses), because a corpus like llvm-project declines 1.48 M calls over far fewer distinct lists and
    //    18 verbatim copies of every one of them is a gigabyte the worker never reads. The MERGE still interns
    //    each decline's list into the Graph in reference order, so the Graph's numbering is the serial loop's.
    struct Decline
    {
        std::uint32_t    list   = 0;         // this worker's pool index
        NodeId           caller = kNoNode;
        std::uint32_t    ref    = 0;         // the site's index in ing.references
        DeclinedSiteKind kind   = DeclinedSiteKind::Ladder;
    };
    std::vector<NodeId>                               declinedCand;        // the distinct lists, back to back
    std::vector<std::uint32_t>                        declinedListOff{ 0 };   // list k = declinedCand[ off[k], off[k+1] )
    HashMap<std::uint64_t, rw::SmallVec<std::uint32_t, 1>> declinedListsByHash;   // this worker's dedup index
    std::vector<Decline>                              declines;
    std::vector<std::pair<std::uint32_t, std::string>> declinedBound;   // ( index into `declines`, the generic bound's text )

    std::span<const NodeId> candidatesOf( const Decline& d ) const noexcept
    {
        const std::uint32_t lo = declinedListOff[ d.list ];
        return std::span<const NodeId>( declinedCand.data() + lo, declinedListOff[ d.list + 1 ] - lo );
    }
    // ── the gate's "a definition a declined call could have meant": the ids, listed here and SET at the merge.
    //    A list, not a bitmap: a per-worker bitmap over every symbol is N bytes the worker itself never reads.
    std::vector<NodeId>       gateDeclinedTargets;
    PinCensus                 census;   // S6-C rows, appended with their name-pool and target-CSR offsets rebased
    bool                      anyImplSite = false;   // lane L6: some site committed an edge by one-implementor dispatch
    HashMap<std::uint64_t, EdgeAcc> acc;             // this range's edges; keys are disjoint across workers (see above)
    ResolveStats              stats;                 // RIPWIRE_STATS, copied off the worker's objects when its range ends
    HashMap<std::string_view, NameResolveHist> nameHist;   // RIPWIRE_STATS only (empty otherwise): keyed by the call's spelling

    // the symbol-id span the references [first, last) name, so the four counter arrays cover exactly it
    void coverSymbols( const IngestResult& ing, std::size_t first, std::size_t last )
    {
        std::uint32_t lo = 0xFFFFFFFFu, hi = 0;
        for( std::size_t i = first; i < last; ++i )
        {
            const NodeId from = ing.references[ i ].fromSymbol;
            if( from == kNoNode )
            {
                continue;   // a file-scope reference: no caller node, so no counter
            }
            lo = std::min( lo, from );
            hi = std::max( hi, from );
        }
        unresolvedOut.cover( lo, hi );
        declinedOut.cover( lo, hi );
        ambOut.cover( lo, hi );
        locPinOut.cover( lo, hi );
    }
};

// PY-PROPERTY-READ: one byte per symbol, set on a Python def that a property-getter decorator (`@property`,
// `@cached_property`) sits on — the only defs an attribute read can run. The decorator's value reference
// (ingest_valuerefs.h) carries the def's name and the decorator's line; the def is that name's first definition
// in the same file at or below that line, so the getter is marked and its `@x.setter` / `@x.deleter` twin is not.
// Empty when the tree holds no getter: the loop then reads no byte (every read site was erased at ingest).
inline std::vector<char> pyPropertyGetterBits( const IngestResult& ing, const HashMap<std::string, rw::SmallVec<NodeId, 2>>& byName )
{
    std::vector<char> getter;
    for( const Reference& r : ing.references )
    {
        if( r.role != RefRole::Value || !langFacts( r.lang ).isPropertyGetterDecorator( r.fieldName() ) )
        {
            continue;
        }
        const auto it = byName.find( r.calleeName.str() );
        if( it == byName.end() )
        {
            continue;
        }
        NodeId def = kNoNode;
        for( const NodeId c : it->second )
        {
            const Symbol& s = ing.symbols[ c ];
            if( s.fileId == r.fileId && s.line >= r.line && ( def == kNoNode || s.line < ing.symbols[ def ].line ) )
            {
                def = c;
            }
        }
        if( def != kNoNode )
        {
            getter.resize( ing.symbols.size(), 0 );
            getter[ def ] = 1;
        }
    }
    return getter;
}

// ResolveRefs — the resolve loop's INPUTS, named. Every member is a buildGraph local that the loop, or
// one of the rules below, reads. Before this struct they were implicit `[&]` captures spread over 33
// lambdas, and nothing anywhere said which of buildGraph's ~160 locals the loop could reach.
//
// An aggregate of references, brace-initialized at the one call site with designated initializers — the
// same shape CallScopeLookup and FreeDeclReach::Lookup already use in graph.h. Const-ness is the loop's
// own use, not buildGraph's declaration: the FOUR non-const members below are the only ones it writes.
struct ResolveRefs
{
    // ── the model, the answer under construction, and this worker's output buffers ───────────────────
    const IngestResult&              ing;
    const Graph&                     g;          // READ ONLY from here on: the implementors map and localityKeyAt
    ResolveOut&                      out;        // every append and every count the loop makes (mergeResolveOut folds them in)
    const ScipOverlay*               scip;
    bool                             census;
    std::size_t                      N;

    // ── the name tables (buildGraph step 1) ─────────────────────────────────────────────────────────
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>& byName;
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>& canonByName;
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>& canonFamilyByName;
    const HashMap<std::string, char>&                    classNames;
    const HashMap<std::string, char>&                    memberFields;
    HashMap<std::string, FlatRecvType>&                  varType;   // written: (L) call-result typing types an `auto` declaration
    const std::vector<std::uint16_t>&                    paramsMinOf;
    const std::vector<std::uint32_t>&                    symFileId;
    const std::vector<std::uint32_t>&                    fileDir;
    const std::vector<Lang>&                             symLang;
    const std::vector<SymKind>&                          symKind;
    const ReachOutside&                                  reachOutside;

    // ── multi-root, include reach and the C/C++ declaration rules ───────────────────────────────────
    bool                      multiRoot;
    const rw::FileSetStore&   fileIncludes;
    const rw::FileSetStore&   rule3Includes;
    const CppQualifierScopes& cppQualScopes;
    FreeDeclReach&            freeDeclReach;   // written: keepDeclared fills its own per-call scratch
    const std::vector<bool>&  rule3AltBody;
    bool                      rule3AltAny;
    bool                      anyCppDefinition;
    const rw::SmallVec<NodeId, 2>*                              arrowOperators;
    const HashMap<std::string, rw::SmallVec<std::uint32_t, 1>>& typeAliasTargets;
    const HashMap<std::string, rw::SmallVec<std::uint32_t, 1>>& stdQualifiedDecls;
    const HashMap<std::string, rw::SmallVec<std::uint32_t, 1>>& stdNamespaceDecls;
    const HashMap<std::string, rw::SmallVec<std::uint32_t, 1>>& stdElemFields;

    // ── the receiver rules' tables ──────────────────────────────────────────────────────────────────
    const Narrower&          narrower;
    ScopedRecvDecls&         scopedRecvDecls;   // written: (L) call-result typing fills an `auto` declaration's type
    // (L) call-result typing's own overlay on the shared flat varType table — written here, read through
    // Narrower::flatRecvTypeOf. It belongs to the CALLER because this worker's Narrowers are built before the worker
    // is and already hold its address (see buildGraph's per-worker block).
    HashMap<std::string, FlatRecvType>& varTypeAdds;
    ReceiverEvidence&        recvEv;            // written: the typed-receiver facts the loop's own decisions feed back
    const FieldNarrowTables& fieldNarrow;
    const ClassIdentity&     classIds;
    const HashMap<std::string, std::vector<std::string>>& chaUp;
    const HashMap<std::string, std::vector<std::string>>& chaDown;
    const HashMap<std::string, std::vector<std::string>>& chaUpDeclared;
    const std::vector<std::string>&                      specializationsWithBases;
    const HashMap<std::string, std::vector<std::string>>& usingReexports;
    const std::vector<char>&                             implementorsOpen;
    const std::vector<KeyedBinding>&                     callResultAt;
    const std::vector<KeyedBinding>&                     returnTypesAt;

    // ── the veto and gate tables (Phase 5, FE-A, FE-B) ──────────────────────────────────────────────
    const ExternalVeto&       externalVeto;
    const ExternalVetoTables& extVeto;
    const BuiltinMethodGate&  builtinGate;
    const FalseEdgeRules&     falseEdges;

    // ── the per-language binding tables ─────────────────────────────────────────────────────────────
    const JsImportTables&                                jsImports;
    const PythonImportPins&                              pyImportPins;
    const RenamedImportPins&                             renamedPins;
    const PythonLexicalScopes&                           pyScopes;
    const FnPtrBindTables&                               fnBinds;
    bool                                                 fnBindActive;
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>& pybindAlias;
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>& externCAlias;
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>& torchOpAlias;   // TORCH-OP-BRIDGE "ns::op" → its registered C/C++ defs
    const HashMap<std::string, char>&                    ctypesHandle;
    bool                                                 ffiActive;

    // ── markdown cross-file links: a pure function of `ing`, so built ONCE and shared by every worker ──
    const MdLinkPins&         mdLinks;           // empty unless the tree holds a cross-file markdown link
    bool                      anyMarkdownLink;   // does any reference of a link-section language want them

    // ── Ruby's own lookup (resolve.h RubyBaseScope and friends) ─────────────────────────────────────
    const ChaUpNames&         rubyUp;
    const RubySelfReach&      rubyReach;
    const RubyTypedReceivers& rubyTypes;
    const RubyClassObjects&   rubyClasses;
    const RubyTopSelf&        rubyTop;

    // ── RESOLVE-SHARED-MEMOS: whole-table memos built ONCE by buildGraph, read by every worker ──────
    // Issue #74: Java's containment-derived `Class::method` map (graph.h buildJavaTypeMembers) — the table javaNarrower
    // narrows over. A separate table rather than extra keys in canonByName: merging Java members into the shared map would
    // put them in reach of the Kotlin↔Java bridge's Rule-1 lookups, which is a resolution change #74 does not ask for.
    // Empty on a Java-free corpus ⇒ never hits.
    const HashMap<std::string, rw::SmallVec<NodeId, 2>>& javaTypeMembers;
    CanonSplitIndex&                  javaCanonSplit;   // CANON-SPLIT over javaTypeMembers (built on the first ask, once)
    // LADDER-HOIST: "c's owner is a class" is read per candidate (84 M ladder asks on vscode); one byte per symbol replaces a
    // string-keyed probe per ask
    const std::vector<std::uint8_t>&  ownerClassBit;
    const std::vector<char>&          pyPropertyGetter;   // PY-PROPERTY-READ: pyPropertyGetterBits, built once
};

// ── Issue #74: the one taxonomy both JavaTypeCandidate give-up exits use ────────────────────────────
// A `Type::method` site that fails its receiver proof, and a proven receiver whose type declares no such
// member, are the same kind of refusal — and the vocabulary is the resolver's own (see the Elixir note in
// the resolve loop): a spelling some in-repo definition carries is `unresolved=` (an in-tree def was found
// and dropped); a spelling NO definition carries at all is undefined, which has no header surface because
// it is dominated by genuine externals. `String::valueOf` and `System.out::println` are that second case,
// and counting them into `unresolved=` would claim ripwire missed an internal definition of `valueOf`.
inline CallDisposition javaCandidateRefused( SymSpanCounts& unresolvedOut, const Reference& r, bool nameHasInRepoDef )
{
    if( !nameHasInRepoDef )
    {
        return CallDisposition::Undefined;
    }
    ++unresolvedOut[ r.fromSymbol ];   // RESOLVE-WORKERS: this worker's own counter array, summed at the merge
    return CallDisposition::Unresolved;
}

// A CANDIDATE-LIST POOL, in the two halves its two callers need separately. ( pool, off, byHash ) holds each
// DISTINCT list once; findCandidateList answers "which index, if any, already holds this list" and
// appendCandidateList adds one. Split rather than fused because Graph::internDeclinedList asks the first question,
// then checks its uint32-offset ceiling, then does the second — a ceiling check BEFORE the lookup would refuse a
// repeat of a list already stored, which is a different answer. Each resolve worker keeps its own pool of the same
// shape (ResolveOut), so eighteen copies of one declined list are one, and the one body is stated here once.
//
// The hash is the flat containers' own byte hash and a bucket hit is CONFIRMED with memcmp, so two unequal lists
// never share an index.
// TORCH-OP-BRIDGE: the BindKind::TorchOp alias key "ns::op" a Python `torch.ops.<ns>.<op>( … )` call names (model.h kTorchOpPathMark,
// its memberPath "torch.ops.<ns>.<op>"), built in `key`; false for every other reference.
inline bool torchOpKeyOf( const Reference& r, std::string& key )
{
    if( !langFacts( r.lang ).torchOpCalls || r.memberCall )
    {
        return false;
    }
    std::string_view path = r.memberPath();
    if( !path.starts_with( kTorchOpPathMark ) )
    {
        return false;
    }
    path.remove_prefix( kTorchOpPathMark.size() );
    const std::size_t dot = path.find( '.' );
    if( dot == std::string_view::npos )
    {
        return false;
    }
    key.assign( path.substr( 0, dot ) ).append( "::" ).append( path.substr( dot + 1 ) );
    return true;
}

inline constexpr std::uint32_t kNoCandidateList = 0xFFFFFFFFu;
inline std::uint64_t candidateListHash( std::span<const NodeId> cand ) noexcept
{
    return ankerl::unordered_dense::detail::wyhash::hash( cand.data(), cand.size_bytes() );
}
// the index of the stored list equal to `cand`, or kNoCandidateList when none is
inline std::uint32_t findCandidateList( const std::vector<NodeId>& pool, const std::vector<std::uint32_t>& off,
                                        const rw::SmallVec<std::uint32_t, 1>& bucket, std::span<const NodeId> cand ) noexcept
{
    for( const std::uint32_t listIndex : bucket )
    {
        const std::uint32_t at = off[ listIndex ];
        if( off[ listIndex + 1 ] - at == cand.size() && std::memcmp( pool.data() + at, cand.data(), cand.size_bytes() ) == 0 )
        {
            return listIndex;
        }
    }
    return kNoCandidateList;
}
// `cand` appended as a new list; its index, recorded in `bucket` so the next equal list finds it
inline std::uint32_t appendCandidateList( std::vector<NodeId>& pool, std::vector<std::uint32_t>& off,
                                          rw::SmallVec<std::uint32_t, 1>& bucket, std::span<const NodeId> cand )
{
    EXPECTS( !off.empty(), "the offsets carry their leading zero" );
    const auto fresh = std::uint32_t( off.size() - 1 );
    bucket.push_back( fresh );
    pool.insert( pool.end(), cand.begin(), cand.end() );
    off.push_back( std::uint32_t( pool.size() ) );
    return fresh;
}
// both halves, for a pool with no ceiling and no per-list call count of its own: a resolve worker's
inline std::uint32_t internCandidateList( std::vector<NodeId>& pool, std::vector<std::uint32_t>& off,
                                          HashMap<std::uint64_t, rw::SmallVec<std::uint32_t, 1>>& byHash,
                                          std::span<const NodeId> cand )
{
    rw::SmallVec<std::uint32_t, 1>& bucket = byHash[ candidateListHash( cand ) ];
    const std::uint32_t             found  = findCandidateList( pool, off, bucket, cand );
    return found != kNoCandidateList ? found : appendCandidateList( pool, off, bucket, cand );
}

struct ResolveWorker;

// The three rules StdWrittenReceiverRule holds BY REFERENCE (its own template contract). Named function
// objects rather than lambdas: the rule keeps the reference, so what it points at must outlive the
// mem-initializer list that hands it over.
struct RwFieldTypeIn
{
    ResolveWorker*      w;
    const FlatRecvType* operator()( const std::string& className, std::string_view member ) const;
};
struct RwAddNamed
{
    ResolveWorker* w;
    void           operator()( StdMemberGate::Receiver& out, const Reference& ref, const std::string& callerScope, bool viaArrow ) const;
};
struct RwOwnerIsClass
{
    ResolveWorker*   w;
    std::string_view operator()( NodeId c ) const;
};


// ResolveWorker - one reference-resolution worker: ResolveRefs' inputs, plus every piece of state the
// loop writes. Construct one, call resolveAll(). The construction ORDER below is the order buildGraph
// built these objects in, which several of them depend on (stdWritten reads narrower and recvEv;
// ifaceTier reads the implementor map the inheritance pass just built).
struct ResolveWorker : ResolveRefs
{
    explicit ResolveWorker( const ResolveRefs& refs )
        : ResolveRefs( refs ),
          javaNarrower( javaTypeMembers, varType, scopedRecvDecls, fileIncludes, symFileId, usingReexports, nullptr, &varTypeAdds ),
          elixirResolver( ing ),
          chaCones( chaUp, chaDown ),
          argTypePick( ing, scopedRecvDecls ),
          stdWritten( ing, narrower, fieldNarrow.localNameSet, stdQualifiedDecls, recvEv, fieldTypeInFn, addNamedFn, ownerIsClassFn, anyCppDefinition ),
          ifaceTier( ing, recvEv, g.implementors, g.implementorBound, implementorsOpen )
    {
        javaNarrower.identity.canonIndex = &javaCanonSplit;
        langCandMemo.reserve( 1024 );
    }

    // MULTI-ROOT (sameWorkspaceRoot above): is a candidate in the same workspace root as the reference?
    bool sameRoot( NodeId candSym, std::uint32_t refFileId ) const noexcept { return sameWorkspaceRoot( ing, multiRoot, candSym, refFileId ); }

    // Swift (LangFacts::localHidesBareCall): does a parameter, closure parameter or local spelled like bare call `r` hide it — visible
    // at the call in the caller or a function enclosing it (FE-B's spanned evidence), with no function of that name `namesakes` declares
    // in a nearer scope (`func outer(send:) { func inner() { func send() {}; send() } }` calls the local function: candidates decide)
    bool swiftLocalHidesCall( const Reference& r, const rw::SmallVec<NodeId, 2>* namesakes ) const
    {
        std::array<NodeId, 8> nearer{};   // the scopes the walk passed before the one that binds the name (walkScopes visits at most 8)
        std::size_t           passed = 0;
        const NodeId binder = recvEv.walkScopes( r.fromSymbol, [ & ]( NodeId scope )
        {
            if( recvEv.seenLocal( scope, r.calleeName, r.startByte ).has_value() )
            {
                return true;
            }
            nearer[ passed++ ] = scope;
            return false;
        } );
        if( binder == kNoNode || passed == 0 || namesakes == nullptr )
        {
            return binder != kNoNode;
        }
        const std::span<const NodeId> scopes( nearer.data(), passed );
        return std::ranges::none_of( *namesakes, [ & ]( NodeId c )
        {
            return ing.symbols[ c ].fileId == r.fileId && std::ranges::find( scopes, recvEv.enclosingFn( c ) ) != scopes.end();
        } );
    }

    // Issue #74: the same Narrower over Java's containment-derived `Class::method` map (ResolveRefs::javaTypeMembers), so a
    // proven `Type::method` receiver resolves through the ONE type-side probe (methodOnTypeOrBases) instead of a second
    // copy of its base walk.
    const Narrower javaNarrower;
    const ElixirResolver elixirResolver;
    // PY-PROTOCOL (#386): `cand` is the one method a receiver rule bound `r` to. When the receiver is typed as an interface whose
    // method-set rule (IfaceDispatch::methodSetAnswer) lists that method beside its implementors', `cand` becomes the whole list: true.
    bool widenToMethodSet( const Reference& r, std::vector<NodeId>& cand ) const
    {
        if( langFacts( r.lang ).methodSetDispatch == MethodSetRule::None || cand.size() != 1 )
        {
            return false;
        }
        const NodeId        type = recvEv.dispatchReceiverOf( r ).type;
        const NodeId        stub = cand.front();
        IfaceDispatchAnswer ans;
        if( type == kNoNode || !ifaceTier.methodSetAnswer( type, r.calleeName, r, ans ) || !std::ranges::contains( ans.cand, stub ) )
        {
            return false;
        }
        std::erase_if( ans.cand, [ & ]( NodeId c ) { return !langCompatible( ing.symbols[ c ].lang, r.lang ) || !sameRoot( c, r.fileId ); } );
        cand = std::move( ans.cand );
        return true;
    }

    // ONE apply step for every receiver rule (1 / 2 / 2c / 2b): keep the rule's definition ids that are
    // language-compatible with the call and inside the same root, and say whether anything survived. The
    // four rules used to carry four copies of this loop; the filter is stated once so it cannot drift.
    auto narrowTo( const rw::SmallVec<NodeId, 2>* hit, const Reference& ref, std::vector<NodeId>& out ) noexcept -> bool
    {
        if( hit != nullptr )
        {
            for( NodeId c : *hit )
            {
                if( langCompatible( ing.symbols[c].lang, ref.lang ) && sameRoot( c, ref.fileId ) )
                {
                    out.push_back( c );
                }
            }
        }
        return !out.empty();
    }
    rw::SmallVec<NodeId, 2> feKept;                                                                        // its narrowed candidates, reused
    std::vector<NodeId>     gateRefused;   // reused: a gated call's targets refused for want of evidence (the list a decline records)
    auto vetoExternal( const Reference& ref ) -> CallDisposition
    {
        ++out.externalCalls;
        if( census )
        {
            out.census.addRow( ref.fromSymbol, ref.calleeName, PinMech::External, 0, 0, 0, ref.line );   // no target: a refusal
        }
        return CallDisposition::External;   // the site's disposition, named by the one function that counts external=
    }
    std::vector<NodeId>      cand, tier;
    std::vector<NodeId>      modAttrNamesakes;   // PY-MOD-CALL-SITES: an unproven module attribute's candidates, reused
    // Every decline site goes through here: the caller's count (declinedOut, the header's declined=), the candidate list
    // (internDeclinedList, the callers answers' declined_calls=) and ONE site record (Graph::declinedSite*) — so the rows a
    // callers or callees answer prints are exactly the calls its declined_calls= counts.
    // `siteIndex` is the site's index in ing.references, carried by the resolve loop: a proven subscript runs the ladder on a
    // COPY of its site (subscriptCall, role Call), so the address of `r` is not an element of ing.references there.
    std::size_t siteIndex = 0;
    // A4-R5 / TORCH-OP-BRIDGE: the C/C++ defs one FFI alias table's `key` row names, the caller itself and ids past the graph
    // left out, appended to `out`; true when it appended any.
    bool appendAliasTargets( const HashMap<std::string, rw::SmallVec<NodeId, 2>>& table, const std::string& key, NodeId from, std::vector<NodeId>& out ) const
    {
        const auto it = table.find( key );
        if( it == table.end() )
        {
            return false;
        }
        const std::size_t before = out.size();
        for( NodeId c : it->second )
        {
            if( c != from && c < N )
            {
                out.push_back( c );
            }
        }
        return out.size() > before;
    }
    // TORCH-OP-BRIDGE, MULTI-ROOT: buildFfiAliasTables merges every root's (ns, op) registrations under one key, so two checkouts that
    // both register `demo::step` would pin each caller to both kernels. Keep the caller's own root's targets when it has any; a root
    // that registers none (a Python frontend checkout beside a separate csrc root) keeps every root's, as one workspace.
    void keepSameRootTargetsIfAny( std::vector<NodeId>& targets, std::uint32_t refFileId ) const
    {
        if( multiRoot && std::ranges::any_of( targets, [ & ]( NodeId c ) { return sameRoot( c, refFileId ); } ) )
        {
            std::erase_if( targets, [ & ]( NodeId c ) { return !sameRoot( c, refFileId ); } );
        }
    }
    auto recordDecline( const Reference& r, std::span<const NodeId> declinedCand, DeclinedSiteKind kind )
    {
        EXPECTS( siteIndex < ing.references.size(), "the resolve loop's own reference" );
        EXPECTS( out.declinedOut.holds( r.fromSymbol ), "a declined call has a caller this worker counts" );
        ++out.declinedOut[ r.fromSymbol ];
        // the candidate list into this worker's own pool, not an interned GRAPH number: mergeResolveOut interns into
        // the Graph in reference order, so the Graph's numbering is the serial loop's whatever the worker count.
        const std::uint32_t list = internCandidateList( out.declinedCand, out.declinedListOff, out.declinedListsByHash, declinedCand );
        out.declines.push_back( { list, r.fromSymbol, std::uint32_t( siteIndex ), kind } );
    }
    std::vector<NodeId>      bindingTier;   // A4-R5 reused FFI-alias fallback candidate buffer
    std::string              bindKey;       // A4-R5 reused "<fileId>#var" key buffer for the ctypes-handle gate (and TORCH-OP-BRIDGE's "ns::op")
    std::vector<NodeId>      rule3Out;   // reused Rule-3 output buffer (candidates from the single included file)
    Rule3FileMemo            rule3Memo;  // Rule 3's answer per (caller file, byName entry): one walk per name per file, not per call
    Rule3FileMemo            rule3MemoMember;   // the same for a member call, which reads the includer-directory closure (EXTQUAL-FIX1)
    std::string              qkey;       // reused "qualifier::name" buffer for the E#4 canonical lookup (no per-ref alloc)
    std::vector<std::size_t> locShare;   // reused per-candidate localityRank memo (computed once per tier, below)
    ChaConeMemo              chaCones;   // one cone per receiver type, computed on first use (see the type)
    std::vector<NodeId>      filtScratch;  // reused per-call survivor buffer for CHA-lite / arity filtering
    ArgTypeOverloadPick      argTypePick;   // B2.3: a C++ call's same-arity overloads, by its arguments' declared types
    const ImportProvedClass  importClass{ jsImports, ing, pyImportPins, extVeto, externalVeto, byName };   // IMPORT-PROVED-SPLITS: recvEv.pathOwners' per-language resolver
    static auto recordsAt( const std::vector<KeyedBinding>& list, std::uint64_t key )
    {
        return rw::sortutil::equalRange( list.begin(), list.end(), KeyedBinding{ key, 0u }, []( const KeyedBinding& a, const KeyedBinding& b ) { return a.first < b.first; } );
    }
    // C++ (Rule 2's tables are its receiver evidence): an `auto` declaration's type — the lexical table's declaration at the
    // record's own declaration point when the name has one there and it is untyped, else the flat table's entry when it still
    // holds this declaration's constructor-shaped guess (the callee's name, which no class carries) or nothing. A tombstoned
    // entry (two declarations disagree) stays tombstoned. `arrowOnly`: a std smart pointer's pointee, reached by `->` alone.
    // The class is the ONLY in-tree class of its name (resultClassOf), so Rule 2's name-keyed members are that class's.
    std::string crKey;
    // the lexical table's declaration at `cr`'s own declaration point, retyped to the call's result when it is untyped
    // or still holds this declaration's constructor-shaped guess. True when the lexical table owns the name at all, in
    // which case the flat table below is not consulted (ScopedRecvDecls' contract, resolve.h).
    auto typeScopedCallResult( const Binding& cr, std::uint32_t rtIndex, bool arrowOnly ) -> bool
    {
        const auto sit = scopedRecvDecls.byName.find( crKey );
        if( sit == scopedRecvDecls.byName.end() )
        {
            return false;
        }
        for( ScopedRecvDecl& d : sit->second )
        {
            const bool guess = d.typeBinding < ing.bindings.size() && ing.bindings[ d.typeBinding ].typeName == cr.typeName
                            && !classNames.contains( cr.typeName );   // the declaration's own constructor-shaped guess
            if( d.spanStart == cr.spanStart && ( d.typeBinding == kRecvDeclUntyped || guess ) && !arrowOnly )
            {
                d.typeBinding = rtIndex;   // its typeName is the class (resolve.h recvVarType reads a ReturnType as resolved)
            }
        }
        return true;
    }
    // the flat table's entry for `crKey`, or nullptr when nothing held it — in which case `fresh` was INSERTED for it.
    // RESOLVE-WORKERS: the flat table is shared, so an insert goes to this worker's own overlay (Narrower reads
    // base-then-overlay through flatRecvTypeOf, and a key lives in exactly one of them), while an update of a key the
    // base already holds stays in the base: an in-place write to one value whose key names a symbol of this worker's
    // own file, so no other worker reads or writes that slot.
    auto heldOrInsertedRecvType( const FlatRecvType& fresh ) -> FlatRecvType*
    {
        if( const auto vit = varType.find( crKey ); vit != varType.end() )
        {
            return &vit->second;
        }
        const auto [ oit, inserted ] = varTypeAdds.try_emplace( crKey, fresh );
        return inserted ? nullptr : &oit->second;
    }
    auto typeRule2CallResult( const Binding& cr, std::uint32_t rtIndex, bool arrowOnly )
    {
        if( cr.fromSymbol == kNoNode )
        {
            return;
        }
        buildShadowKey( crKey, cr.fromSymbol, cr.var );
        if( typeScopedCallResult( cr, rtIndex, arrowOnly ) )
        {
            return;
        }
        const FlatRecvType  result = FlatRecvType{ ing.bindings[ rtIndex ].typeName, false, arrowOnly };
        FlatRecvType* const held   = heldOrInsertedRecvType( result );
        // one PLACE either way, so the rule — replace this declaration's own constructor-shaped guess, keep
        // anything else, and a tombstone stays tombstoned — is stated once
        if( held != nullptr && held->type == cr.typeName && !classNames.contains( cr.typeName ) )
        {
            *held = result;
        }
    }
    // is the call at `site` one of two nested same-named calls sharing its start byte (`h.get().get()`, review B1)? Then its
    // record cannot say which call it is: the inner and outer Reference share (file, start, name), so nothing is typed.
    auto sharesCallKey( std::size_t site ) -> bool
    {
        const Reference& r = ing.references[ site ];
        const auto same = [ & ]( std::size_t j )
        {
            const Reference& o = ing.references[ j ];
            return o.fileId == r.fileId && o.startByte == r.startByte && o.calleeName == r.calleeName;
        };
        std::size_t calls = 0;
        for( std::size_t j = site; j > 0 && same( j - 1 ); --j )
        {
            calls += isResolvableCallReference( ing.references[ j - 1 ] ) ? 1u : 0u;
        }
        for( std::size_t j = site + 1; j < ing.references.size() && same( j ); ++j )
        {
            calls += isResolvableCallReference( ing.references[ j ] ) ? 1u : 0u;
        }
        return calls > 0;
    }
    // a C++ member call Rule 2 decided by a QUALIFIED written receiver type's last name (prov="final-segment"): is that
    // qualifier the scope of the class `to` belongs to (`cfg::Factory f; f.make()` — yes; `ext::Factory f` beside an in-tree
    // cfg::Factory — no)? Only then is the commit evidence enough to type the result.
    auto qualifiedReceiverResolves( const Reference& r, NodeId to ) -> bool
    {
        const RecvVarType t = narrower.recvVarType( r );
        if( !t.writtenQualified || t.name.empty() )
        {
            return false;
        }
        const auto [ known, written ] = narrower.writtenQualifier( t, classIds );   // the lexical record's text, else the flat table's
        const NodeId cls = known && !written.empty() ? recvEv.types.cppResultClass( written, t.name ) : kNoNode;
        return cls != kNoNode && ing.symbols[ to ].scope == ing.symbols[ cls ].name;
    }
    // PY-RETURN-RECEIVERS: the class a Python callee's ONE declared whole result names (its ReturnType, resolved in its own file), for a
    // member call written directly on the call (`f().m()`); kNoNode for none, two records, or an `async def` (its call is a coroutine)
    auto pythonWholeResultClass( NodeId callee ) -> NodeId
    {
        const Symbol& cs             = ing.symbols[ callee ];
        const auto    [ rtLo, rtHi ] = recordsAt( returnTypesAt, ( std::uint64_t( cs.fileId ) << 32 ) | cs.sigStartByte );
        if( rtHi - rtLo != 1 )
        {
            return kNoNode;
        }
        const Binding& rt = ing.bindings[ rtLo->second ];
        return rt.resultIndex == kWholeResult && rt.unwrapDepth == 0 ? recvEv.types.resultClassOf( rt, cs.lang ) : kNoNode;
    }
    // the call `r` (reference `site`) committed ONE proven edge to `callee`: type every local its result binds (by position
    // and unwrap depth) with the class the callee's declared type resolves to
    auto typeCallResults( const Reference& r, NodeId callee, std::size_t site )
    {
        if( langFacts( r.lang ).returnAnnotatedReceivers && recvEv.pythonChainInner( r ) && !sharesCallKey( site ) )
        {
            recvEv.notePythonCallValue( r, pythonWholeResultClass( callee ) );   // PY-RETURN-RECEIVERS: `f().m()` reads it next
        }
        const auto [ crLo, crHi ] = recordsAt( callResultAt, ( std::uint64_t( r.fileId ) << 32 ) | r.startByte );
        if( crLo == crHi )
        {
            return;
        }
        const Symbol& cs             = ing.symbols[ callee ];
        const auto    [ rtLo, rtHi ] = recordsAt( returnTypesAt, ( std::uint64_t( cs.fileId ) << 32 ) | cs.sigStartByte );
        if( rtLo == rtHi || sharesCallKey( site ) )
        {
            return;
        }
        const bool rule2Sink = callResultFamilyOf( r.lang ) == CallResultFamily::Cpp;
        for( auto crIt = crLo; crIt != crHi; ++crIt )
        {
            const Binding& cr = ing.bindings[ crIt->second ];
            if( cr.typeName != r.calleeName )
            {
                continue;   // another call starting at the same byte
            }
            for( auto rtIt = rtLo; rtIt != rtHi; ++rtIt )
            {
                const std::uint32_t ri = rtIt->second;
                const Binding&      rt = ing.bindings[ ri ];
                if( ( rt.unwrapDepth & kDispatchResultBit ) != 0 )
                {
                    // lane iface-peel: `-> &dyn T` — the local is SOME implementor of T (the dispatch tier reads it); same
                    // position, no unwrap at the call, and the Rust path qualifier check as for a class result
                    if( langFacts( cs.lang ).returnTypedDispatchLet && rt.resultIndex == cr.resultIndex && cr.unwrapDepth == ( rt.unwrapDepth & ~kDispatchResultBit )
                        && recvEv.rustQualifierTypes( r, cr.importedName, callee, rt.isFromAssignment ) )   // an `async fn`'s only when awaited
                    {
                        recvEv.typeCallResultDispatch( cr, rt );
                        break;
                    }
                    continue;
                }
                const auto [ match, cls ] = recvEv.matchCallResult( r, cr, rt, callee, rule2Sink );
                if( !match )
                {
                    continue;
                }
                if( cls != kNoNode && rule2Sink )
                {
                    typeRule2CallResult( cr, ri, rt.unwrapDepth == 1 );
                }
                else
                {
                    recvEv.typeCallResultOf( cr, rt, cls, cs.lang );   // GO-CALLRESULT-LOCAL: or a type the tree has only methods of
                }
                break;
            }
        }
    }
    std::vector<NodeId>      provedScratch;   // reused: the name-ladder candidates the language's own lookup proves
    std::vector<std::uint32_t> ladderOpenScratch;   // reused: ladderOpenPositions' answer
    std::vector<NodeId>      declaredScratch; // reused: FreeDeclReach::keepDeclared's survivors
    const FreeDeclReach::Lookup freeDeclLookup{ .ing = ing, .types = recvEv.types, .qualScopes = cppQualScopes, .closure = rule3Includes };
    std::vector<NodeId>      memberRule3;     // reused: Rule 3's included-file candidates for a MEMBER call — a hedge tier, never a proof
    // FE-B: which of a call's name-ladder candidates the language's own lookup PROVES (receiverevidence.h, point 2). A
    // member call's receiver must name the candidate's class (this/self/cls and the class's bases, super and the bases,
    // a class-name receiver) or its module (a JS/TS/Go/Python module alias); a bare call is an implicit receiver's own
    // class or a free function in scope where the receiver is implicit, and elsewhere a definition the caller's scope
    // sees — its own file, a file it imports, Go's package directory — reached by a name that is not a local or a
    // parameter of the caller (a call THROUGH one holds whatever was passed in).
    // LADDER-HOIST: ownerClassBit (ResolveRefs) answers "c's owner is a class" from one byte per symbol
    auto ownerIsClass( NodeId c ) -> std::string_view
    {
        return ownerClassBit[ c ] != 0 ? std::string_view( recvEv.ownerClass[ c ] ) : std::string_view{};
    }
    // A Swift definition with a scope that is no type is an EXTENSION member (DefScopeWalker::SwiftTypes scopes no other member,
    // audit S1): a member of its type even where the tree defines no class of that name (`extension Array { func m() }`).
    auto swiftExtensionMember( NodeId c ) const noexcept -> bool
    {
        const Symbol& s = ing.symbols[ c ];
        return !s.scope.empty() && langFacts( s.lang ).defScopeWalker == DefScopeWalker::SwiftTypes
            && ( s.kind == SymKind::Function || s.kind == SymKind::Method || s.kind == SymKind::Var );
    }
    // LADDER-GROUPS: Narrower::scopeNamesClass's answer for a symbol's written scope (a string assign and a string-keyed probe
    // per ask), kept per symbol in this worker's own byte and read on the first ask: the class table it reads is final before
    // the resolve loop. Its own table, not ownerClassBit's spare bits: that byte is read as != 0 and may be shared read-only.
    static constexpr std::uint8_t kScopeRead = 1, kScopeIsClass = 2;
    std::vector<std::uint8_t> scopeClassBit;   // one byte per symbol, sized on the first ask (most runs never ask)
    auto scopeIsClass( NodeId c ) -> bool
    {
        ++ladderScopeAsks;
        if( scopeClassBit.empty() )
        {
            scopeClassBit.assign( ing.symbols.size(), 0 );
        }
        std::uint8_t& bits = scopeClassBit[ c ];
        if( ( bits & kScopeRead ) == 0 )
        {
            ++ladderScopeReads;
            bits |= narrower.scopeNamesClass( ing.symbols[ c ].scope ) ? std::uint8_t( kScopeRead | kScopeIsClass ) : kScopeRead;
        }
        return ( bits & kScopeIsClass ) != 0;
    }
    // LADDER-HOIST: what ladderProves reads of the CALL alone, filled on first need and kept for all of that call's candidates
    // (35-93 per call on envoy, cockroach, vscode). Each fact is a pure function of the call and of tables that are final
    // before the resolve loop, so every candidate gets the answer the per-candidate reads gave. A fresh one per call.
    struct LadderRefFacts
    {
        enum class Root : std::uint8_t
        {
            Unread,    // not classified yet
            Unproven,  // a written root, or a chained / constructed receiver the resolve rule could not type: proves nothing
            This,      // this / self / Python cls
            Super,
            Hidden,    // a parameter or local spelled like the root hides any module alias or class it names
            Named,     // a module alias or a class name, decided per candidate
        };
        explicit LadderRefFacts( const Reference& r ) : ref( r ) {}
        const Reference&                              ref;
        Root                                          root = Root::Unread;
        ReceiverEvidence::Chain                       chain;
        bool                                          callerRead   = false;
        bool                                          callerStatic = false;
        std::string_view                              callerCls;
        bool                                          moduleRead = false;
        std::optional<ReceiverEvidence::ModuleRoot>   module;
        bool                                          pyBindRead = false;
        std::optional<std::uint32_t>                  pyBindFile;   // the one file a Python `import` binding of the receiver names
        std::int8_t                                   namesCls = -1;   // -1 unread; the class the root names, when it does
        std::int8_t                                   memberDeclared = -1;   // -1 unread; the caller's class or a base declares the callee bodiless (C family)
        std::string_view                              cls;
    };
    auto ladderCaller( LadderRefFacts& f )
    {
        if( !f.callerRead )
        {
            f.callerCls    = recvEv.callerClass( f.ref.fromSymbol );
            f.callerStatic = recvEv.callerIsStatic( f.ref.fromSymbol );
            f.callerRead   = true;
        }
    }
    auto ladderRoot( LadderRefFacts& f )
    {
        using Root = LadderRefFacts::Root;
        const Reference& ref = f.ref;
        if( jsMemberRootWritten( jsImports, ref ) != JsWrittenRoot::None )
        {
            return Root::Unproven;   // a written root names no class by its spelling
        }
        f.chain = ReceiverEvidence::chainOf( ref );
        if( !f.chain.valid || !f.chain.path.empty() || !f.chain.ctor.empty() )
        {
            return Root::Unproven;
        }
        if( isThisRoot( f.chain.root ) || ( ref.lang == Lang::Python && f.chain.root == "cls" ) )
        {
            return Root::This;
        }
        if( isSuperRoot( ref, f.chain.root ) )
        {
            return Root::Super;
        }
        if( recvEv.isLocalName( ref.fromSymbol, f.chain.root ) || externalVeto.hasLocal( ref, f.chain.root ) )
        {
            return Root::Hidden;   // a parameter or local spelled like the module alias hides it (`alias = make(); alias.run()`)
        }
        return Root::Named;
    }
    // a member call's receiver root that is a module alias or a class name: does it name candidate c
    auto ladderNamedProves( LadderRefFacts& f, NodeId c, std::string_view owner ) -> bool
    {
        const Reference& ref = f.ref;
        const Symbol&    cs  = ing.symbols[ c ];
        if( !f.moduleRead )
        {
            f.module     = recvEv.moduleRootOf( ref, f.chain.root );
            f.moduleRead = true;
        }
        if( f.module.has_value() && recvEv.moduleRootNames( *f.module, ref, c ) )
        {
            return !( langFacts( ref.lang ).moduleCallReachesFunctionsOnly && cs.kind == SymKind::Method );   // Go `pkg.F()`: never a method
        }
        if( pyNamedVarRecv( ref ) )
        {
            if( !f.pyBindRead )
            {
                Narrower::appendSymVarKey( bindKey, ref.fileId, ref.recvVar );
                if( const auto ait = extVeto.importBindFile.find( bindKey ); ait != extVeto.importBindFile.end() )
                {
                    f.pyBindFile = ait->second;
                }
                f.pyBindRead = true;
            }
            // the module the receiver names IS the candidate's file, or re-exports the called name from it (`from .sub import f` in the
            // package's __init__.py, issue #935: pythonModuleReexports, the same per-hop plain-import chain the name gate uses)
            if( f.pyBindFile == cs.fileId || ( f.pyBindFile && pythonModuleReexports( extVeto, *f.pyBindFile, ref.calleeName, cs.fileId, bindKey ) ) )
            {
                return true;
            }
        }
        if( owner.empty() )
        {
            return false;
        }
        if( f.namesCls < 0 )
        {
            f.cls      = recvEv.unalias( ref.fileId, f.chain.root );
            f.namesCls = recvEv.namesClass( ref, f.chain.root, f.cls ) ? 1 : 0;
        }
        return f.namesCls != 0 && recvEv.inCone( f.cls, owner )   // a class-name receiver: the class or a base,
            && recvEv.onSide( ref, c, /*classSide=*/true );          // its CLASS side
    }
    // RIPWIRE_STATS `[mem] ladder sites= cands= grouped= scope_asks= scope_reads=` (test/laddergroupscheck.sh): calls that entered
    // the hedge ladder, the candidates ladderProves was asked about, the calls answered through their list's groups
    // (ladderOpenPositions), and scopeIsClass's asks and the scope lookups they cost
    std::size_t ladderSites = 0, ladderCands = 0, ladderGrouped = 0, ladderScopeAsks = 0, ladderScopeReads = 0;
    std::size_t ladderByFile = 0;   // RESOLVER-LADDER: the calls answered by file run (ladderProvedByFile), `[mem] ladder by_file=`
    // RESOLVER-LADDER stage 0: the per-name histogram is kept only under RIPWIRE_STATS (out.nameHist; reportNameHist)
    const bool nameHistOn = memstats::enabled();
    // the ladder asks since `candsBefore` (a ladderCands reading taken when this call reached the ladder)
    void noteLadderCost( const Reference& r, std::size_t candsBefore )
    {
        if( !nameHistOn )
        {
            return;
        }
        NameResolveHist& h = out.nameHist[ std::string_view( r.calleeName ) ];
        ++h.ladderSites;
        h.ladderCands += ladderCands - candsBefore;
    }
    void noteSplit( const Reference& r, std::span<const NodeId> tier, bool nameOnly, std::uint32_t targets )
    {
        if( !nameHistOn )
        {
            return;
        }
        NameResolveHist& h = out.nameHist[ std::string_view( r.calleeName ) ];
        bool same = false, imported = false, dir = false;
        for( const NodeId c : tier )
        {
            if( c == r.fromSymbol )
            {
                continue;
            }
            const std::uint32_t f = symFileId[ c ];
            same     = same || f == r.fileId;
            imported = imported || fileIncludes.contains( r.fileId, f );
            dir      = dir || ( f != r.fileId && fileDir[ f ] == fileDir[ r.fileId ] );
        }
        const bool member = isMemberCallRef( r );
        ++h.amb;
        h.ambSameFile += same ? 1u : 0u;
        h.ambImported += imported ? 1u : 0u;
        h.ambSameDir += dir ? 1u : 0u;
        h.ambMember += member ? 1u : 0u;
        h.ambRecvKnown += member && !nameOnly ? 1u : 0u;
        h.ambNameOnly += nameOnly ? 1u : 0u;
        h.ambTargets += targets;
    }
    // LADDER-GROUPS (test/laddergroupscheck.sh): a memoized list's candidates by what the hedge ladder asks of them — the ones no
    // class owns, and the class-owned ones by owner name — as positions in `ids`. Built on the first call that reaches the
    // ladder with the list whole; every later call of the name reads it (ladderOpenPositions).
    // Only for lists of kLadderGroupMin or more: a narrower list is asked candidate by candidate, a bounded cost per call, and
    // keeps no groups. The groups are 4 bytes per candidate of such a list, in this worker, and die with it (with langCandMemo).
    static constexpr std::size_t kLadderGroupMin = 16;
    struct LadderGroups
    {
        std::vector<std::uint32_t> freeAt;    // ascending
        std::vector<std::uint32_t> ownedAt;   // by ( owner class name, position ): one owner's candidates are one run, ascending
    };
    // RESOLVER-LADDER (test/ladderlocalcheck.sh): a memoized file-sorted list's runs, one per file — the file, where its run starts
    // (start has one more entry: the end), and whether the file is a .d.ts declaration. Built on the first file-decided bare call
    // that reaches the ladder with the list whole (ladderProvedByFile); 9 bytes per FILE of such a list, in this worker.
    struct FileRuns
    {
        std::vector<std::uint32_t> files;   // ascending
        std::vector<std::uint32_t> start;
        std::vector<std::uint8_t>  dts;
    };
    struct LangCandidates;   // defined with langCandMemo, below
    auto ladderGroupsOf( LangCandidates& memo ) -> const LadderGroups&
    {
        if( memo.ladder == nullptr )
        {
            memo.ladder = std::make_unique<LadderGroups>();
            for( std::uint32_t at = 0; at < memo.ids.size(); ++at )
            {
                const std::string_view owner = ownerIsClass( memo.ids[ at ] );
                if( owner.empty() )
                {
                    memo.ladder->freeAt.push_back( at );
                }
                else
                {
                    memo.ladder->ownedAt.push_back( at );
                }
            }
            // a total order (the position breaks ties), so the unstable sort has one answer
            std::sort( memo.ladder->ownedAt.begin(), memo.ladder->ownedAt.end(), [ & ]( std::uint32_t a, std::uint32_t b )
            {
                const std::string_view oa = recvEv.ownerClass[ memo.ids[ a ] ], ob = recvEv.ownerClass[ memo.ids[ b ] ];
                return oa != ob ? oa < ob : a < b;
            } );
        }
        return *memo.ladder;
    }
    // LADDER-GROUPS: which candidates of a whole memoized list can ladderProves answer true for, by the call's facts alone?
    // Their positions go to `open`, ascending, and the caller asks ladderProves of those only; false when the call's facts
    // leave every candidate open (a module-alias or class-name receiver, a receiverless call the caller's scope decides).
    // Each case below is ladderProves' own, read for what it needs of the candidate before it can return true:
    //   a member call through an unproven or hidden root          nothing proves any candidate
    //   this / self, super, a bare call in an implicit-receiver   a class-owned candidate needs its owner in the caller class's
    //     language                                                by-name cone (ReceiverEvidence::inCone: the class, then coneAbove)
    //   this / self outside any class, a bare call                a candidate no class owns
    //   a receiverless call through a local or parameter          nothing proves any candidate
    // A candidate left out is one ladderProves returns false for having read only the owner byte and the cone (inCone counts
    // each ask it is not asked here: `[mem] recv_cone asks=` is lower by exactly those).
    auto ladderOpenPositions( LadderRefFacts& f, LangCandidates& memo, std::vector<std::uint32_t>& open ) -> bool
    {
        using Root = LadderRefFacts::Root;
        const Reference& ref = f.ref;
        open.clear();
        bool freeOpen = false, coneOpen = false;
        if( isMemberCallRef( ref ) )
        {
            if( f.root == Root::Unread )
            {
                f.root = ladderRoot( f );
            }
            if( f.root == Root::Named )
            {
                return ladderNamedOpen( f, memo, open );
            }
            if( f.root == Root::This || f.root == Root::Super )
            {
                ladderCaller( f );
                coneOpen = !f.callerCls.empty();
                freeOpen = f.callerCls.empty() && f.root == Root::This;   // an object literal's own member
            }
        }
        else if( langFacts( ref.lang ).implicitReceiver )
        {
            ladderCaller( f );
            freeOpen = true;
            coneOpen = !f.callerCls.empty();
        }
        else if( langFacts( ref.lang ).scopeDecidesBareCalls || !falseEdges.isLocalOfCaller( ref ) )
        {
            return false;
        }
        if( !freeOpen && !coneOpen )
        {
            return true;
        }
        const LadderGroups& groups = ladderGroupsOf( memo );
        if( freeOpen )
        {
            open.assign( groups.freeAt.begin(), groups.freeAt.end() );
        }
        if( coneOpen )
        {
            openConeGroups( memo, f.callerCls, open );
        }
        return true;
    }
    // LADDER-GROUPS: append the positions of `memo`'s candidates owned by `cls` or a class in its by-name cone (coneAbove) to
    // `open`, keeping it ascending — the candidates a cone question (ReceiverEvidence::inCone) can answer true for
    void openConeGroups( LangCandidates& memo, std::string_view cls, std::vector<std::uint32_t>& open )
    {
        const LadderGroups& groups = ladderGroupsOf( memo );
        if( groups.ownedAt.empty() )
        {
            return;
        }
        const auto ownerAt   = [ & ]( std::uint32_t at ) { return std::string_view( recvEv.ownerClass[ memo.ids[ at ] ] ); };
        const auto openOwner = [ & ]( std::string_view owner )
        {
            for( const std::uint32_t at : rw::sortutil::equalRange( groups.ownedAt, owner, std::less<>{}, ownerAt ) )
            {
                open.push_back( at );
            }
        };
        const std::size_t before = open.size();
        openOwner( cls );
        for( const std::string_view base : recvEv.coneAbove( cls ) )
        {
            openOwner( base );
        }
        if( open.size() > before )
        {
            std::sort( open.begin(), open.end() );
        }
    }
    // RESOLVER-LADDER (test/ladderlocalcheck.sh, arm C on the `member` shape): a member call through a root that may be a module
    // alias or a class name (Root::Named — openclaw's `params.assertCurrent()`, the receiver read as no local). ladderNamedProves
    // can return true for a candidate the module root names, the file a Python import binding of the receiver names, or, when the
    // root names a class, a candidate owned by that class or one in its cone. With no module root and no Python binding to read,
    // only that cone's groups are open — none when the root names no class. A module root or a Python NamedVar receiver leaves
    // every candidate open (false: asked one by one, as before). The module root and the class are read once, as
    // ladderNamedProves itself caches them in `f`.
    auto ladderNamedOpen( LadderRefFacts& f, LangCandidates& memo, std::vector<std::uint32_t>& open ) -> bool
    {
        const Reference& ref = f.ref;
        if( !f.moduleRead )
        {
            f.module     = recvEv.moduleRootOf( ref, f.chain.root );
            f.moduleRead = true;
        }
        if( f.module.has_value() || pyNamedVarRecv( ref ) )
        {
            return false;
        }
        if( f.namesCls < 0 )
        {
            f.cls      = recvEv.unalias( ref.fileId, f.chain.root );
            f.namesCls = recvEv.namesClass( ref, f.chain.root, f.cls ) ? 1 : 0;
        }
        if( f.namesCls != 0 )
        {
            openConeGroups( memo, f.cls, open );
        }
        return true;
    }
    // the ladder's three language tests, each named once (ladderProves, ladderNamedProves and the by-group / by-file reads
    // ask them): Go's package is its directory; a JS / TS call is also proven by a .d.ts declaration; a Python call on a
    // plain variable reads that variable's binding, candidate by candidate
    static auto packageIsDirectory( Lang lang ) -> bool { return lang == Lang::Go; }
    static auto readsDtsDeclarations( Lang lang ) -> bool { return lang == Lang::TypeScript || lang == Lang::JavaScript; }
    static auto pyNamedVarRecv( const Reference& ref ) -> bool { return ref.lang == Lang::Python && ref.recv == RecvKind::NamedVar; }
    // RESOLVER-LADDER (test/ladderlocalcheck.sh): ladderProves' last arm. A receiverless call in a language with no implicit
    // receiver and no scope rule of its own (JS, TS, Python, Lua, ...; Go keeps its directory rule per candidate) is proven by
    // facts about each candidate's FILE: the caller's own file (each candidate there still asked localDefOutOfReach), a file the
    // caller includes, a .d.ts declaration (JS / TS). A file-local helper re-declared in N files made each call ask N times.
    auto fileDecidesBareCall( const Reference& ref ) const -> bool
    {
        return !isMemberCallRef( ref ) && !langFacts( ref.lang ).implicitReceiver && !langFacts( ref.lang ).scopeDecidesBareCalls && !packageIsDirectory( ref.lang );
    }
    // ladderProvedByFile (with langCandMemo, below) reads such a call's whole memoized list by file run.
    auto ladderProves( LadderRefFacts& f, NodeId c ) -> bool
    {
        using Root = LadderRefFacts::Root;
        ++ladderCands;
        const Reference& ref = f.ref;
        const Symbol&    cs  = ing.symbols[ c ];
        if( isMemberCallRef( ref ) )
        {
            if( f.root == Root::Unread )
            {
                f.root = ladderRoot( f );
            }
            switch( f.root )
            {
                case Root::Unread:
                case Root::Unproven:
                case Root::Hidden:
                    return false;
                case Root::This:
                {
                    const std::string_view owner = ownerIsClass( c );
                    ladderCaller( f );
                    if( !f.callerCls.empty() )
                    {
                        return !owner.empty() && narrower.coneProves( recvEv.inCone( f.callerCls, owner ), ref.lang, f.callerCls, owner, c ) && recvEv.onSide( ref, c, f.callerStatic );
                    }
                    return owner.empty() && cs.fileId == ref.fileId && cs.kind == SymKind::Method;   // an object literal's own member
                }
                case Root::Super:
                {
                    const std::string_view owner = ownerIsClass( c );
                    ladderCaller( f );
                    return !f.callerCls.empty() && !owner.empty() && owner != f.callerCls && narrower.coneProves( recvEv.inCone( f.callerCls, owner ), ref.lang, f.callerCls, owner, c )
                        && recvEv.onSide( ref, c, f.callerStatic );
                }
                case Root::Named:
                    return ladderNamedProves( f, c, ownerIsClass( c ) );
            }
            return false;
        }
        if( langFacts( ref.lang ).implicitReceiver )
        {
            const std::string_view owner = ownerIsClass( c );
            ladderCaller( f );
            if( owner.empty() && swiftExtensionMember( c ) )
            {
                // every Swift extension member lands here (a Swift member never has an owner class, whether or not the tree defines
                // its type: `extension UIView { func m() }`, `extension Cap { … }`): it is no free function, so a bare call reaches it
                // only from its type's cone — that type's own members and extensions, or a subclass's (audit S1)
                return recvEv.inCone( f.callerCls, ing.symbols[ c ].scope );
            }
            if( owner.empty() )
            {
                // a free / top-level function (CPP-BASE-BY-NAME: unless a member hides it — then only a member of a class the owner table could not name)
                return !narrower.bareCallMemberDeclared( f.memberDeclared, ref, f.callerCls ) || scopeIsClass( c );
            }
            return !f.callerCls.empty() && narrower.coneProves( recvEv.inCone( f.callerCls, owner ), ref.lang, f.callerCls, owner, c );
        }
        if( langFacts( ref.lang ).scopeDecidesBareCalls )
        {
            // FE-A's rules already keep a receiverless call to what its scope reaches; RUST-USE-PRINT-NAMESPACE: unless an outside glob
            // may bind the name instead (rustOutsideGlobHedges), when only Rule 3's proof keeps the candidate
            return !rustOutsideGlobHedges( ref, cs.fileId, recvEv.types ) || recvEv.types.rustRule3Proves( ref, c, ownerIsClass( c ) );
        }
        if( falseEdges.isLocalOfCaller( ref ) )
        {
            return false;
        }
        if( cs.fileId == ref.fileId )
        {
            return !localDefOutOfReach( ing, c, ref );
        }
        if( fileIncludes.contains( ref.fileId, symFileId[ c ] ) )
        {
            return true;
        }
        if( packageIsDirectory( ref.lang ) )
        {
            return fileDir[ cs.fileId ] == fileDir[ ref.fileId ];   // one package is one directory
        }
        return readsDtsDeclarations( ref.lang ) && rootRelPath( ing, cs.fileId ).ends_with( ".d.ts" );
    }
    // StdMemberGate's receiver exception. A C++ receiver may carry a WRITTEN type the rules above could not map to a class — a
    // local or parameter declared `SmallVec<NodeId, 2>` (an alias), a member field Rule 2b has a type for (`items_`,
    // `this->items_`), one field hop off a typed root (`b.items_` with `Box& b`), a namespace-scope, file-static or extern
    // variable (`ns::List g_list;`), or a `->` through a standard smart pointer or optional whose argument is a class
    // (`std::unique_ptr<ns::List> up; up->size()`). When such a type's inheritance cone (its alias targets and bases included,
    // chaUp) holds one of the candidates the ladder reached, the call keeps the ladder's hedge: the type may be that in-tree
    // class. A `->` through a type whose `->` the declaration does not resolve — an in-tree class with its own `operator->`
    // (`SP<ns::List>& p; p->size()`), or a class the tree does not define (`QSharedPointer<ns::List>`, a raw pointer cannot be
    // told from such a wrapper by the type's text) — keeps it too. A written type whose cone holds none of them (`HashMap<K, V>
    // m; m.find( k )` reaching UnionFind::find by name, `std::unique_ptr<std::string> p; p->size()`) is no evidence for them,
    // and the gate applies. Every type is one the parser recorded for the declaration (Binding::typeName, and importedName, the
    // whole qualified text with its template arguments); a declared local hides a same-named field, and a field hides a
    // namespace-scope variable, as C++'s own lookup orders them.
    std::string stdRecvKey;   // reused "<fromSymbol>#<recvVar>" buffer
    auto fieldTypeIn( const std::string& className, std::string_view member ) -> const FlatRecvType*
    {
        return narrower.fieldEntryOf( member, className, { fieldNarrow.fieldTypeByClass, memberFields, chaUp } );
    }
    AliasNameWalk aliasWalk{ typeAliasTargets, ing.references };
    // a `->` through a written non-std type: may it reach a class the declaration does not name? An ALIAS answers by its
    // recorded target (one rule for typedef and using): a std target is opaque when it is a smart pointer or optional
    // (kCppStdArrowTemplates — the record keeps no template argument, so the pointee is unrecorded) and is a raw pointer to a
    // std type otherwise (`typedef std::vector<int> IntVec; IntVec* p; p->size()`); a non-std target answers as that class
    // does (an in-tree class with its own `operator->`, a class the tree does not define). Any target that is opaque makes
    // the alias opaque. Aliases of aliases follow to a fixed depth.
    // aliases are read by aliasWalk (AliasNameWalk: one evaluation per name per level); a name's own test is here
    std::string arrowKey;   // reused
    auto  arrowIsOpaque( std::string_view type ) -> bool
    {
        return aliasWalk.anyOpaque( type, [ & ]( std::string_view name, bool aliased )
        {
            arrowKey.assign( name );
            if( !aliased && !classNames.contains( arrowKey ) && !chaUp.contains( arrowKey ) )
            {
                return true;   // a class the tree does not define: its `->` is unknown
            }
            if( arrowOperators == nullptr )
            {
                return false;
            }
            const ChaConeMemo::Cone cone = chaCones.coneFor( name );
            return std::any_of( arrowOperators->begin(), arrowOperators->end(), [ & ]( NodeId c ) { return chaCones.contains( cone, name, ing.symbols[ c ].scope ); } );
        } );
    }
    // one written type into the receiver facts: the type itself, and for a `->` call its pointee or its opacity
    auto addWritten( StdMemberGate::Receiver& out, std::string_view typeName, std::string_view qualified, bool viaArrow )
    {
        if( !qualified.empty() && namesStdType( qualified ) )
        {
            const std::string_view pointee = viaArrow ? StdMemberGate::stdArrowPointee( qualified ) : std::string_view{};
            if( !pointee.empty() )
            {
                out.types.push_back( pointee );
            }
            return;   // a std type's own members are never in-tree
        }
        if( typeName.empty() )
        {
            return;
        }
        out.types.push_back( typeName );
        const bool opaque = viaArrow && arrowIsOpaque( typeName );   // every admitted declaration tested: arrow_walk counts the set, not its order
        out.opaqueArrow   = out.opaqueArrow || opaque;
    }
    // a field's recorded type: a std smart pointer's pointee is reached through `->` alone (`w_.reset()` on
    // `std::unique_ptr<W> w_;` is the pointer's own member), and a pointee is the class itself, never a wrapper of it
    auto addField( StdMemberGate::Receiver& out, const FlatRecvType* t, bool viaArrow )
    {
        if( t == nullptr || t->type.empty() || ( t->arrowOnly && !viaArrow ) )
        {
            return;
        }
        out.types.push_back( t->type );
        const bool opaque = viaArrow && !t->arrowOnly && arrowIsOpaque( t->type );   // as addWritten: tested per declaration
        out.opaqueArrow   = out.opaqueArrow || opaque;
    }
    auto namedKey( NodeId from, std::string_view var ) -> const std::string& { return Narrower::appendSymVarKey( stdRecvKey, from, var ); }
    StdMemberGate::Receiver stdRecvRoot;   // reused: a FieldOfVar root's written classes
    // a named receiver's declarations, in C++'s lookup order: its in-scope local or parameter declaration (Rule 2's own answer,
    // and every qualified declaration of the name in the definition), else the caller's class's field, else a namespace-scope
    // variable of that name — declared in the caller's file or a file it includes, else anywhere in the tree. onWritten( type
    // name, qualified text ) takes each declaration's recorded type; onField( class, member ) takes the field and answers whether
    // the class declares that member typed (a typed field hides the namespace-scope variable).
    auto forNamedDecls( const Reference& ref, const std::string& callerScope, const auto& onWritten, const auto& onField )
    {
        const std::string_view var = ref.recvVar;   // a NamedVar's name, or a FieldOfVar's root
        onWritten( narrower.recvVarTypeName( ref ), std::string_view{} );
        if( const auto qit = stdQualifiedDecls.find( namedKey( ref.fromSymbol, var ) ); qit != stdQualifiedDecls.end() )
        {
            for( const std::uint32_t i : qit->second )
            {
                onWritten( std::string_view{}, std::string_view( ing.bindings[ i ].importedName ) );   // a non-std qualified one is Rule 2's answer above
            }
        }
        if( const auto lit = fieldNarrow.localNameSet.find( namedKey( ref.fromSymbol, var ) ); lit != fieldNarrow.localNameSet.end() && ( lit->second & kLocalNameDeclared ) != 0 )
        {
            return;   // a declared local hides a field and a namespace-scope variable
        }
        if( onField( callerScope, var ) )
        {
            return;
        }
        stdRecvKey.assign( callerScope ).push_back( '#' );
        stdRecvKey.append( var );
        const auto nit = memberFields.contains( stdRecvKey ) ? stdNamespaceDecls.end() : stdNamespaceDecls.find( std::string( var ) );
        if( nit == stdNamespaceDecls.end() )
        {
            return;   // no namespace-scope declaration, or a field of the caller's class hides it
        }
        const auto visible = [ & ]( std::uint32_t i )
        {
            const std::uint32_t f = ing.bindings[ i ].fileId;
            return f == ref.fileId || fileIncludes.contains( ref.fileId, f );
        };
        const bool anyVisible = std::any_of( nit->second.begin(), nit->second.end(), visible );
        for( const std::uint32_t i : nit->second )
        {
            if( !anyVisible || visible( i ) )
            {
                onWritten( std::string_view( ing.bindings[ i ].typeName ), std::string_view( ing.bindings[ i ].importedName ) );
            }
        }
    }
    auto addNamed( StdMemberGate::Receiver& out, const Reference& ref, const std::string& callerScope, bool viaArrow )
    {
        forNamedDecls( ref, callerScope, [ & ]( std::string_view typeName, std::string_view qualified ) { addWritten( out, typeName, qualified, viaArrow ); },
                       [ & ]( const std::string& cls, std::string_view member )
                       {
                           const FlatRecvType* field = fieldTypeIn( cls, member );
                           addField( out, field, viaArrow );
                           return field != nullptr;
                       } );
    }
    auto addElementOfText( StdMemberGate::Receiver& out, std::string_view written )
    {
        if( const std::string_view element = stdElementType( written ); !element.empty() )
        {
            out.types.push_back( element );
        }
    }
    // a written type's element types through its alias records, alias to alias up to 8 steps (AliasNameWalk)
    auto addElementOfAlias( StdMemberGate::Receiver& out, std::string_view type )
    {
        aliasWalk.elementTexts( type, [ & ]( std::string_view written ) { addElementOfText( out, written ); } );
    }
    // a field of `cls` (final segment, as Rule 2b keys it) as a container: its "elem" record, else its recorded type as an alias.
    // true ⇒ the class declares that member with a record of either kind
    auto addElementOfField( StdMemberGate::Receiver& out, std::string_view cls, std::string_view member ) -> bool
    {
        const std::size_t cut = cls.rfind( "::" );
        stdRecvKey.assign( cut == std::string_view::npos ? cls : cls.substr( cut + 2 ) ).push_back( '#' );
        stdRecvKey.append( member );
        const auto eit = stdElemFields.find( stdRecvKey );
        if( eit != stdElemFields.end() )
        {
            for( const std::uint32_t i : eit->second )
            {
                addElementOfText( out, ing.references[ i ].memberPath() );
            }
        }
        const FlatRecvType* field = fieldTypeIn( std::string( cls ), member );
        if( field != nullptr && !field->arrowOnly )
        {
            addElementOfAlias( out, field->type );
        }
        return field != nullptr || eit != stdElemFields.end();
    }
    Reference stdElemProbe;   // reused: the container root of an element receiver, as a NamedVar receiver of the same call
    auto addElementReceiver( StdMemberGate::Receiver& out, const Reference& ref, const std::string& callerScope )
    {
        const std::string_view shape = std::string_view( ref.memberPath() ).substr( kCppElementMark.size() );
        const std::size_t      dot   = shape.find( '.' );
        if( shape.starts_with( "this." ) )
        {
            addElementOfField( out, callerScope, shape.substr( 5 ) );   // `this->items_[ i ].size()`
            return;
        }
        stdElemProbe.fileId     = ref.fileId;
        stdElemProbe.fromSymbol = ref.fromSymbol;
        stdElemProbe.lang       = ref.lang;
        stdElemProbe.line       = ref.line;
        stdElemProbe.startByte  = ref.startByte;
        stdElemProbe.role       = ref.role;
        stdElemProbe.recv       = RecvKind::NamedVar;
        stdElemProbe.recvVar.assign( shape.substr( 0, dot ) );
        if( dot == std::string_view::npos )
        {
            // `m[ k ].empty()` / `bindings_[ k ].empty()`: the named container's declarations, as a named receiver's
            forNamedDecls( stdElemProbe, callerScope,
                           [ & ]( std::string_view typeName, std::string_view qualified )
                           {
                               addElementOfAlias( out, typeName );
                               addElementOfText( out, qualified );
                           },
                           [ & ]( const std::string& cls, std::string_view member ) { return addElementOfField( out, cls, member ); } );
            return;
        }
        // `rule->bindings_[ k ].empty()` / `r.vec_[ 0 ].empty()`: the root's written classes (a smart pointer's pointee
        // included, as a FieldOfVar root), then each one's field as a container
        stdRecvRoot.clear();
        addNamed( stdRecvRoot, stdElemProbe, callerScope, /*viaArrow=*/true );
        for( const std::string_view r : stdRecvRoot.types )
        {
            addElementOfField( out, r, shape.substr( dot + 1 ) );
        }
    }
    auto stdReceiverOf( const Reference& ref, StdMemberGate::Receiver& out )
    {
        out.clear();
        if( ref.lang != Lang::Cpp || ref.fromSymbol == kNoNode )
        {
            return;
        }
        const std::string& callerScope = ing.symbols[ ref.fromSymbol ].scope;
        if( ref.recv == RecvKind::NamedVar && !ref.recvVar.empty() )
        {
            addNamed( out, ref, callerScope, ref.viaArrow );
        }
        else if( ref.recv == RecvKind::FieldOfThis && !ref.fieldName().empty() )
        {
            addField( out, fieldTypeIn( callerScope, ref.fieldName() ), ref.viaArrow );   // `this->items_.m()`
        }
        else if( ref.recv == RecvKind::FieldOfVar && ref.recvVar.empty() && !ref.memberCall && ref.memberPath().size() > kCppElementMark.size()
                 && ref.memberPath().starts_with( kCppElementMark ) )
        {
            addElementReceiver( out, ref, callerScope );   // `m[ k ].empty()`: the container's element type
        }
        else if( ref.recv == RecvKind::FieldOfVar && !ref.recvVar.empty() && !ref.fieldName().empty() )
        {
            // one hop off a typed root (`b.items_.m()`, `up->items_.m()`): the root's written classes, then each one's field.
            // A root written as a std smart pointer or optional reaches its fields through `->` alone, so its pointee is read.
            stdRecvRoot.clear();
            addNamed( stdRecvRoot, ref, callerScope, /*viaArrow=*/true );
            for( const std::string_view r : stdRecvRoot.types )
            {
                addField( out, fieldTypeIn( std::string( r ), ref.fieldName() ), ref.viaArrow );
            }
        }
    }
    StdMemberGate::Receiver stdRecv;   // reused per call: the receiver facts of a call the gate is about
    auto writtenTypeReaches( std::string_view type, NodeId from, std::span<const NodeId> ids ) -> bool
    {
        if( type.empty() )
        {
            return false;
        }
        const ChaConeMemo::Cone cone = chaCones.coneFor( type );
        return std::any_of( ids.begin(), ids.end(), [ & ]( NodeId c ) { return c != from && chaCones.contains( cone, type, ing.symbols[ c ].scope ); } );
    }
    // the exception's answer for one id list: keep the ladder's hedge?
    auto stdReceiverKeeps( const StdMemberGate::Receiver& recv, NodeId from, std::span<const NodeId> ids ) -> bool
    {
        return recv.opaqueArrow || std::any_of( recv.types.begin(), recv.types.end(), [ & ]( std::string_view t ) { return writtenTypeReaches( t, from, ids ); } );
    }
    // the three rules StdWrittenReceiverRule holds by reference (RwFieldTypeIn / RwAddNamed / RwOwnerIsClass above)
    RwFieldTypeIn  fieldTypeInFn { this };
    RwAddNamed     addNamedFn { this };
    RwOwnerIsClass ownerIsClassFn { this };
    // lane std-namesake: a member call on a receiver WRITTEN as a standard type binds no in-tree namesake (StdWrittenReceiverRule)
    StdWrittenReceiverRule<RwFieldTypeIn, RwAddNamed, RwOwnerIsClass> stdWritten;
    rw::SmallVec<NodeId, 2>  rubyReachable; // reused per-call buffer: the candidates a Ruby call to self can reach (RubySelfReach)
    // ---- the per-(name, language) candidate memo: work that is invariant across the calls to one name ---------------
    // For a name with many definitions, three walks over its list decide the same thing for every call written in the
    // same language: which candidates survive the language filter (the name-based fallback's admission loop), whether
    // the namespace gate removes any of them for the call's role, and how the survivors fall by file. The resolve loop
    // used to redo all three per call — 650 candidates for every one of ~28k module-scope `ok` / `no` calls in this
    // repository's test scripts (the cand-build stage alone was the loop's largest). This memo computes them ONCE per
    // (byName entry, caller language), on the first call that needs them, and every later call copies the survivors and
    // finds its same-file tier by binary search over the file-sorted list. Only the unnarrowed whole-name path reads it
    // (the list handed in IS the byName entry, single root, nothing in cand yet), only for lists of kLangCandMemoMin or
    // more, and `candMemo` is dropped the moment anything but a removal could have touched cand (the Ruby side cut), or
    // any removal did (its size no longer matches). Same survivors, same order, same tiers: the answer is unchanged.
    struct LangCandidates
    {
        std::vector<NodeId> ids;                  // the name's candidates the language filter admits, in list order
        std::uint32_t       nsPassRoles  = 0;     // bit k: every one passes namespaceCompatible( RefRole( k ), … )
        bool                sortedByFile = false; // ids is non-decreasing in symFileId, so one file's ids are one run
        std::unique_ptr<LadderGroups> ladder;     // null until a call reaches the ladder with this list
        std::unique_ptr<FileRuns>     runs;       // null until a file-decided bare call reaches the ladder with this list whole
    };
    struct NameLangCandidates
    {
        std::uint32_t                            filledLangs = 0;   // bit k: byLang[ k ] is computed
        std::array<LangCandidates, kLangCount>   byLang;
    };
    static_assert( kLangCount <= 32 && kRefRoleCount <= 32, "the memo's language and role sets are 32-bit masks" );
    static constexpr std::size_t kLangCandMemoMin = 16;   // below this the walks are cheaper than the memo lookup
    HashMap<const rw::SmallVec<NodeId, 2>*, NameLangCandidates> langCandMemo;
    // the whole-name path for a name with many definitions: the language filter's survivors, memoized per (name,
    // language) — on a single root only (sameRoot is then constant-true), for the name's whole list. RESOLVER-LADDER: also
    // the name's list minus its function-local definitions (ReachOutside's `outside`, one list per name for the worker's
    // life), which a call no local holds names instead — openclaw's object-literal `assertCurrent()` methods made that the
    // path of most member calls, every one asked per candidate. The per-call answers (reachOutside.scratch, rubyReachable)
    // are not lists a memo can key: their address is constant while their contents change per call.
    auto langCandMemoKeys( bool multiRoot, bool localsYield, const rw::SmallVec<NodeId, 2>& nameIds, const rw::SmallVec<NodeId, 2>& baseIds,
                           const rw::SmallVec<NodeId, 2>& wholeName ) const -> bool
    {
        const bool keyable = &nameIds == &baseIds || ( localsYield && &nameIds != &reachOutside.scratch && &nameIds != &rubyReachable );
        return !multiRoot && &baseIds == &wholeName && keyable && nameIds.size() >= kLangCandMemoMin;
    }
    // fills the empty `cand` from the memo of (nameIds, r.lang) and returns that memo; when the list minus the locals
    // left no candidate, the per-call path admits from the whole list, and its loop stops at the FIRST compatible
    // candidate (its condition re-reads cand.empty()): the same here, returning nullptr (cand is then no memoized list)
    auto memoizedCandidates( const Reference& r, const rw::SmallVec<NodeId, 2>& nameIds, const rw::SmallVec<NodeId, 2>& baseIds,
                             std::vector<NodeId>& cand ) -> LangCandidates*
    {
        NameLangCandidates& memo    = langCandMemo[ &nameIds ];
        const std::size_t   langIdx = static_cast<std::size_t>( r.lang );
        ASSUME( langIdx < kLangCount, "a reference's language is a Lang enumerator" );
        if( ( memo.filledLangs >> langIdx & 1u ) == 0 )
        {
            fillLangCandidates( nameIds, r.lang, memo.byLang[ langIdx ] );
            memo.filledLangs |= 1u << langIdx;
        }
        LangCandidates& lists = memo.byLang[ langIdx ];
        cand.assign( lists.ids.begin(), lists.ids.end() );
        if( !cand.empty() || &nameIds == &baseIds )
        {
            return &lists;
        }
        const auto first = std::ranges::find_if( baseIds, [ & ]( NodeId c ) { return langCompatible( symLang[ c ], r.lang ); } );
        if( first != baseIds.end() )
        {
            cand.push_back( *first );   // sameRoot is constant-true on a single root
        }
        return nullptr;
    }
    // the candidates of `cand` the ladder proves, in cand's order, appended to `proved`.
    // LADDER-GROUPS: a whole memoized list is asked by group (cand only ever loses candidates while candMemo is set, so the
    // same size is the same list); any other list candidate by candidate, as before
    void ladderProvedOf( LadderRefFacts& f, const std::vector<NodeId>& cand, LangCandidates* candMemo, std::vector<NodeId>& proved )
    {
        if( candMemo != nullptr && cand.size() == candMemo->ids.size() && cand.size() >= kLadderGroupMin && candMemo->sortedByFile && fileDecidesBareCall( f.ref ) )
        {
            DASSERT( std::ranges::equal( cand, candMemo->ids ), "the memoized list is cand, position for position" );
            ++ladderByFile;
            ladderProvedByFile( f, *candMemo, proved );
            return;
        }
        if( candMemo != nullptr && cand.size() == candMemo->ids.size() && cand.size() >= kLadderGroupMin && ladderOpenPositions( f, *candMemo, ladderOpenScratch ) )
        {
            DASSERT( std::ranges::equal( cand, candMemo->ids ), "the memoized list is cand, position for position" );
            ++ladderGrouped;
            for( const std::uint32_t at : ladderOpenScratch )
            {
                if( ladderProves( f, cand[ at ] ) )
                {
                    proved.push_back( cand[ at ] );
                }
            }
            return;
        }
        for( NodeId c : cand )
        {
            if( ladderProves( f, c ) )
            {
                proved.push_back( c );
            }
        }
    }
    auto fileRunsOf( LangCandidates& memo ) -> const FileRuns&
    {
        if( memo.runs == nullptr )
        {
            memo.runs = std::make_unique<FileRuns>();
            FileRuns& runs = *memo.runs;
            for( std::uint32_t at = 0; at < memo.ids.size(); ++at )
            {
                const std::uint32_t file = symFileId[ memo.ids[ at ] ];
                if( runs.files.empty() || runs.files.back() != file )
                {
                    runs.files.push_back( file );
                    runs.start.push_back( at );
                    runs.dts.push_back( rootRelPath( ing, file ).ends_with( ".d.ts" ) ? 1u : 0u );
                }
            }
            runs.start.push_back( std::uint32_t( memo.ids.size() ) );
        }
        return *memo.runs;
    }
    // RESOLVER-LADDER: on a whole memoized list sorted by file, a file-decided bare call (fileDecidesBareCall) reads RUNS: the
    // included files' (walking whichever is smaller, the caller's include set or the list's files), the .d.ts ones and its own,
    // ascending — the candidates ladderProves would prove, in cand's order, appended to `proved`. ladderCands counts the
    // candidates read, not the namesakes skipped.
    void ladderProvedByFile( LadderRefFacts& f, LangCandidates& memo, std::vector<NodeId>& proved )
    {
        const Reference& ref = f.ref;
        if( falseEdges.isLocalOfCaller( ref ) )
        {
            return;   // a local or parameter of the caller spelled like the callee proves no candidate (ladderProves)
        }
        const FileRuns&                   runs = fileRunsOf( memo );
        const std::vector<std::uint32_t>& hit  = fileRunsRead( ref, runs );
        const std::uint32_t               own  = fileRunOf( runs, ref.fileId );
        for( const std::uint32_t k : hit )
        {
            for( std::uint32_t at = runs.start[ k ]; at < runs.start[ k + 1 ]; ++at )
            {
                const NodeId c = memo.ids[ at ];
                ++ladderCands;
                if( k != own || !localDefOutOfReach( ing, c, ref ) )   // the caller's own file first, as ladderProves asks it
                {
                    proved.push_back( c );
                }
            }
        }
    }
    static constexpr std::uint32_t kNoFileRun = 0xFFFFFFFFu;
    static auto fileRunOf( const FileRuns& runs, std::uint32_t file ) -> std::uint32_t
    {
        const auto at = rw::sortutil::lowerBound( runs.files.begin(), runs.files.end(), file );
        return at != runs.files.end() && *at == file ? std::uint32_t( at - runs.files.begin() ) : kNoFileRun;
    }
    // the runs a file-decided bare call reads, ascending and unique: the included files' (walking whichever is smaller,
    // the caller's include set or the list's files), the .d.ts ones (JS / TS) and its own
    auto fileRunsRead( const Reference& ref, const FileRuns& runs ) -> const std::vector<std::uint32_t>&
    {
        std::vector<std::uint32_t>& hit = ladderOpenScratch;   // the runs read, by index
        hit.clear();
        if( fileIncludes.setSize( ref.fileId ) < runs.files.size() )
        {
            fileIncludes.forEach( ref.fileId, [ & ]( std::uint32_t file )
            {
                if( const std::uint32_t k = fileRunOf( runs, file ); k != kNoFileRun )
                {
                    hit.push_back( k );
                }
            } );
        }
        else
        {
            for( std::uint32_t k = 0; k < runs.files.size(); ++k )
            {
                if( fileIncludes.contains( ref.fileId, runs.files[ k ] ) )
                {
                    hit.push_back( k );
                }
            }
        }
        if( readsDtsDeclarations( ref.lang ) )
        {
            for( std::uint32_t k = 0; k < runs.files.size(); ++k )
            {
                if( runs.dts[ k ] != 0 )
                {
                    hit.push_back( k );
                }
            }
        }
        const std::uint32_t own = fileRunOf( runs, ref.fileId );
        if( own != kNoFileRun )
        {
            hit.push_back( own );
        }
        std::sort( hit.begin(), hit.end() );
        hit.erase( std::unique( hit.begin(), hit.end() ), hit.end() );
        return hit;
    }
    void fillLangCandidates( const rw::SmallVec<NodeId, 2>& ids, Lang lang, LangCandidates& out )
    {
        for( NodeId c : ids )
        {
            if( langCompatible( symLang[ c ], lang ) )
            {
                out.ids.push_back( c );
            }
        }
        for( std::size_t roleIndex = 0; roleIndex < kRefRoleCount; ++roleIndex )
        {
            const RefRole role = static_cast<RefRole>( roleIndex );
            if( std::all_of( out.ids.begin(), out.ids.end(), [ & ]( NodeId c ) { return siteNamespaceCompatible( role, lang, symKind[ c ] ); } ) )
            {
                out.nsPassRoles |= 1u << roleIndex;
            }
        }
        out.sortedByFile = std::is_sorted( out.ids.begin(), out.ids.end(), [ & ]( NodeId a, NodeId b ) { return symFileId[ a ] < symFileId[ b ]; } );
    }
    // SUBSCRIPT = OPERATOR-METHOD CALL (RefRole::Subscript; ingest_binds.h subscriptOperatorRef; test/subscriptopcheck.sh).
    // An element access `recv[ k ]` runs the receiver class's subscript operator method (Ruby `[]`/`[]=`, Python
    // `__getitem__`/`__setitem__`) — but only a class the tree defines can make it a call into the tree, and the receiver
    // of nearly every element access is a builtin Hash/Array/dict/list whose own operator runs. So the site is taken up
    // as a call ONLY where a receiver rule PROVES the class: Ruby's lookup on self in a def (RubyClassObjects::selfCall,
    // then RubySelfReach through the class's include/extend/superclass ancestry), a receiver the code builds
    // (RubyTypedReceivers), a class constant's closed lookup (`Registry[ :x ]` reaching its `def self.[]`); Python's
    // receiver evidence (`self` in a class and its bases, a typed parameter or local, a constructed receiver); and Rule 1
    // with its base walk for `self`. Anything else — an untyped local, a literal, a parameter, an instance variable —
    // is dropped HERE, before any tally: no edge, no hedge, no unresolved=/external=/declined= count, so an answer that
    // holds no proven subscript is byte-identical to one built before this rule. The decision is never by name: no `[]`
    // or `__getitem__` definition anywhere in the tree makes a site a call unless its receiver's class reaches it.
    // A proven site then runs the ladder below as the call `recv.[]( k )` would (role Call on a copy): the same rules
    // decide its candidates, so it lands where that call lands; the census leaves it out (pincensus.h's population).
    Reference                subscriptCall;            // the site as the call it runs (role Call), reused per proven subscript
    std::vector<NodeId>      subscriptCand;            // scratch: what the proof found (the ladder recomputes it)
    CallDispositionCounts    subscriptDispositions {}; // a proven subscript's tally: outside the census's call population
    // Python: `Registry[ k ]` / `cls[ k ]` subscripts the CLASS object, which runs its metaclass's `__getitem__` (or the
    // class's `__class_getitem__`), never the instance method receiver evidence would read a class-name receiver's call as.
    auto subscriptOnClassObject( const Reference& r ) -> bool
    {
        const ReceiverEvidence::Chain ch = ReceiverEvidence::chainOf( r );
        bool isStatic = false, superOnly = false;
        return ch.valid && ch.path.empty() && ch.ctor.empty() && ( ch.root == "cls" || ( !recvEv.rootClass( r, ch, isStatic, superOnly ).empty() && isStatic ) );
    }
    // PY-PROPERTY-READ (test/propertyreadcheck.sh): an attribute read runs a property GETTER of the proven class and nothing
    // else — not a plain method of that name, not the property's setter, never a by-name guess. Narrows `tier` to the getters;
    // false when none is left (the site makes no edge). Any other subscript site keeps its tier.
    auto keepsPropertyGetter( const Reference& site, bool nameOnly ) -> bool
    {
        if( !isPropertyReadSite( site.lang, site.role, site.calleeName ) )
        {
            return true;
        }
        if( nameOnly || pyPropertyGetter.empty() )
        {
            tier.clear();
        }
        std::erase_if( tier, [ & ]( NodeId c ) { return pyPropertyGetter[ c ] == 0; } );
        return !tier.empty();
    }
    auto subscriptOperatorProven( const Reference& r ) -> bool
    {
        EXPECTS( r.role == RefRole::Call, "the proof reads the site as the call it runs" );
        if( r.fromSymbol == kNoNode || !byName.contains( r.calleeName ) )
        {
            return false;   // no caller node, or no definition of the operator method anywhere: nothing to prove
        }
        subscriptCand.clear();
        const std::string& scope           = callerSelfScope( ing, r );
        bool               rubySelfDecided = false;
        if( langFacts( r.lang ).classObjectLookup )
        {
            const RubySideAnswer self = rubyClasses.selfCall( r );
            rubySelfDecided           = self.side.has_value();
            if( rubySelfDecided && narrowTo( self.hit, r, subscriptCand ) )
            {
                return true;
            }
            if( const std::string* typed = rubyTypes.classOf( r ); typed != nullptr )
            {
                const RubySideAnswer built = rubyClasses.typedLookup( r, *typed );
                return ( built.side && narrowTo( built.hit, r, subscriptCand ) )
                    || narrowTo( built.side ? rubyClasses.onSide( rubyTypes.lookup( r, *typed ), *built.side ) : rubyTypes.lookup( r, *typed ), r, subscriptCand );
            }
            if( const RubyClosedLookup closed = rubyClosedLookup( r, rubyTypes, rubyClasses ); closed.closed )
            {
                return narrowTo( closed.hit, r, subscriptCand );
            }
            if( r.recv == RecvKind::ThisObj && RubySelfReach::judges( r, scope ) )
            {
                const std::string& key = rubyReach.selfOf( ing, r );
                for( NodeId c : byName.find( r.calleeName )->second )
                {
                    if( langCompatible( ing.symbols[ c ].lang, r.lang ) && sameRoot( c, r.fileId ) && rubyTop.proves( key, c ) )
                    {
                        return true;   // Ruby's own lookup on self reaches it (an included module's `def []`)
                    }
                }
            }
        }
        else if( !subscriptOnClassObject( r ) && recvEv.narrow( r ) )
        {
            return true;   // a stated class: `self` in a class or its bases, a typed parameter or local, a constructed receiver
        }
        if( r.recv != RecvKind::ThisObj || rubySelfDecided )
        {
            return false;
        }
        return narrowTo( narrower.rule1ClassMember( r, scope ), r, subscriptCand )
            || narrowTo( narrower.rule1BaseWalk( r, scope, langFacts( r.lang ).mixinAncestry ? rubyUp : chaUp, chaUpDeclared ), r, subscriptCand );
    }
    // lane L6: the interface-typed dispatch tier (ifacedispatch.h) over the map just built, and the edges its one-implementor
    // answer committed (outProv=6, rendered via="impl"); the arity rule it shares with the name tiers' B2.2 filter below.
    const IfaceDispatch          ifaceTier;   // reads ing.bindings' ImplBlock spans too
    std::vector<NodeId>          ifaceCand;   // reused: one call's dispatch candidates
    auto arityCannotTake( const Reference& ref, NodeId c ) noexcept { return callArityCannotTake( ref, ing.symbols[ c ], paramsMinOf[ c ] ); }

    // The EDGE-PRELUDE-VETO memos: declared HERE rather than inside resolveAll because they are per-WORKER
    // state, one set per reference range, not per call. C1 named these four as the memos a parallel loop has
    // to replicate; with one worker they have the lifetime they had as the loop's own locals.
    RustMacroScopeCache macroScopes;   // a non-exported Rust macro file's textual scope, read once when a site asks
    HashMap<std::uint32_t, std::string> rustUseText;   // a caller file's `use` statements (rustUseStatements), read once
    HashMap<NodeId, bool> procMacroMemo;   // does a Rust function candidate of a `name!(..)` site carry #[proc_macro]
    HashMap<NodeId, bool> preludeBindMemo;   // can a bare call name this namesake of a prelude name (preludeSite)

    // -- THE RESOLVE LOOP --------------------------------------------------------------------------------
    // The references [first, last) of ing.references, in index order, through the rules above. Carved verbatim out
    // of buildGraph; the body is unchanged but for the range the `for` walks. One worker over [0, references) is
    // the serial loop; N workers over the ranges resolveRanges() cuts is the same work, and the same ORDER, split.
    void resolveRange( std::size_t first, std::size_t last )
    {
        PROFILE_SCOPE_DESCRIBE( "buildGraph/3: resolve loop (per reference)" );
        const CanonicalScopes canonScopes { canonByName, canonFamilyByName, specializationsWithBases, narrower, chaUp, ing.symbols };
        const CallScopeLookup callScopes { recvEv.types, ing.symbols, canonScopes, classIds, falseEdges, byName, {} };   // QUAL-NS-CALL-BIND
        const std::vector<NodeId>&     mdLinkPin  = mdLinks.pin;
        const std::vector<char>&       mdSlugMiss = mdLinks.slugMiss;
        for( siteIndex = first; siteIndex < last; ++siteIndex )
        {
            const Reference& site = ing.references[ siteIndex ];
            // An element access is a call only where its receiver's class is proven (subscriptOperatorProven above); the
            // rest of the loop reads it as that call.
            const bool subscript = site.role == RefRole::Subscript;
            if( subscript )
            {
                subscriptCall      = site;
                subscriptCall.role = RefRole::Call;
                if( !subscriptOperatorProven( subscriptCall ) )
                {
                    continue;
                }
            }
            const Reference& r = subscript ? subscriptCall : site;
            // inheritance / doc-mention / HAS-A → not a call. ABS-3: read/write/import use-sites are ALSO excluded
            // here — they live only in the use-site index, NEVER in the call graph CSR, so PageRank and the default
            // ranked map are unchanged by them (G5). Role Macro (the macro-edges round) IS admitted beside Call: an
            // invocation of an indexed function-like #define is a real control-flow edge once expanded — the honest
            // difference is its label, not its existence. The predicate lives in pincensus.h because the census
            // writer re-derives this same population to check the dispositions against.
            if( !isResolvableCallReference( r ) )
            {
                continue;
            }
            // From here on every exit names its disposition and the tally counts it when the iteration ends,
            // whichever `continue` ends it. An exit that names nothing is counted Unaccounted (DispositionTally).
            CallDisposition        disposition = CallDisposition::Unaccounted;
            const DispositionTally tally{ disposition, subscript ? out.subscriptDispositions : out.callDispositions, out.unresolvedSites, r.fromSymbol, siteIndex };
            if( r.fromSymbol == kNoNode )
            {
                disposition = CallDisposition::FileScope;   // no caller node for an edge; the use-site index still lists the site
                continue;
            }
            if( r.role == RefRole::Inert )
            {
                // The syntax is a call candidate, but quoted AST cannot execute it. Count the declined
                // site on its caller; do not intern target candidates, since it could reach none of them.
                ++out.declinedOut[ r.fromSymbol ];
                ++out.inertDeclinedCalls;
                out.inertDeclinedCaller.push_back( r.fromSymbol );   // no declinedSite* record: no candidate list, no decline site
                disposition = CallDisposition::Declined;
                continue;
            }
            const auto                     it          = byName.find( r.calleeName );
            const rw::SmallVec<NodeId, 2>* namesakeIds = it != byName.end() ? &it->second : nullptr;   // the name's in-tree candidates (null: none)
            // EDGE-PRELUDE-VETO: a macro invocation binds to a macro, never to a function, module or type by name alone. Its targets: an indexed
            // macro of the name, or a function the language's written binding proves (a Rust procedural macro, `#[proc_macro] pub fn sql`, reached
            // through `use sqlez_macros::sql;`). A C-family Macro site names a #define by construction (retagMacroCallReferences); a Rust `assert!`
            // or `json!` with neither is a std or outside crate's macro: external=, whatever same-named definitions the tree holds. A macro name
            // with NO in-tree definition at all takes the Undefined disposition below, as a call of an undefined name does (site A's honesty note:
            // a name the tree never defines is not counted as a refused in-tree candidate).
            // A Rust `macro_rules!` without #[macro_export] (internalLinkage) is textual: it binds a site in its own file, a child module of it
            // or, through `#[macro_use] mod`, its parent's (rustMacroScopeOf), or one a `use` names (a `pub(crate) use m;` re-export).
            // RUST-MACRO-PATH (pathMacro): `crate::m!`, `$crate::m!`, `axum_core::m!` or a `use … as` alias (ingest_model.h retargetRustMacroAliases) binds
            // only a macro its written path proves (rustRule3Proves), whatever its export or scope: `serde_json::json!` never reaches an in-tree `json`.
            const bool pathMacro = r.role == RefRole::Macro && langFacts( r.lang ).rule3NameProof == Rule3NameProof::RustUse && !std::string_view( r.qualifier ).empty();
            const auto macroDef = [ & ]( NodeId c )
            {
                return symKind[ c ] == SymKind::Macro && langCompatible( symLang[ c ], r.lang )
                    && ( pathMacro ? recvEv.types.rustRule3Proves( r, c, {} ) : ( ing.symbols[ c ].internalLinkage == 0 || langFacts( symLang[ c ] ).preprocessorDefine || symFileId[ c ] == r.fileId
                         || rustMacroScopeOf( ing, symFileId[ c ], macroScopes ).holds( ing.files[ r.fileId ] )
                         || ( langFacts( r.lang ).rule3NameProof == Rule3NameProof::RustUse && recvEv.types.rustRule3Proves( r, c, ownerIsClass( c ) ) ) ) );
            };
            // A procedural macro is a function that carries #[proc_macro] (a nested `fn assert` a glob `use` reaches is no macro: zed +110 before
            // this test), read once per candidate (procMacroMemo).
            const auto isProcMacro = [ & ]( NodeId c )
            {
                auto [ at, fresh ] = procMacroMemo.try_emplace( c, false );
                if( fresh )
                {
                    const Symbol& s = ing.symbols[ c ];
                    if( const std::optional<std::string> text = s.fnLocal == 0 ? docparse::detail::readWholeFile( diskPath( ing, s.fileId ) ) : std::nullopt )
                    {
                        at->second = rustFnIsProcMacro( *text, s.sigStartByte );
                    }
                }
                return at->second;
            };
            const auto useNames = [ & ]()
            {
                auto [ at, fresh ] = rustUseText.try_emplace( r.fileId );
                if( const std::optional<std::string> text = fresh ? docparse::detail::readWholeFile( diskPath( ing, r.fileId ) ) : std::nullopt )
                {
                    at->second = rustUseStatements( *text );
                }
                return rustUseTextNames( at->second, r.calleeName );
            };
            const auto procMacroDef = [ & ]( NodeId c )
            {
                return symKind[ c ] == SymKind::Function && langCompatible( symLang[ c ], r.lang ) && langFacts( r.lang ).rule3NameProof == Rule3NameProof::RustUse
                    && ownerIsClass( c ).empty() && isProcMacro( c ) && ( recvEv.types.rustRule3Proves( r, c, ownerIsClass( c ) ) || useNames() );
            };
            const bool macroSite     = r.role == RefRole::Macro && it != byName.end();
            const bool anyMacroDef   = macroSite && std::any_of( it->second.begin(), it->second.end(), macroDef );
            const bool anyProcMacro  = macroSite && !anyMacroDef && std::any_of( it->second.begin(), it->second.end(), procMacroDef );
            if( macroSite && !anyMacroDef && !anyProcMacro )
            {
                disposition = vetoExternal( r );
                continue;
            }

            cand.clear();
            tier.clear();
            LangCandidates* candMemo = nullptr;                    // set when cand is exactly a memoized list (see langCandMemo)
            float tierConf = 1.0f;                                 // tier 1: same file (default; overridden below)
            // census bookkeeping (inert unless armed): which narrowing stages actually FIRED on this site, and
            // how wide the tier was when it reached the locality tie-break. Read only at the emission point.
            std::size_t censusPreS6c   = 0;
            bool        censusCone     = false;
            bool        censusArity    = false;
            bool        censusLocality = false;

            // SCIP overlay: if the index resolved THIS (fromSymbol, calleeName) call-site, its precise
            // target(s) REPLACE the name-based candidate set. The call is pinned (full confidence, NOT counted
            // ambiguous) and the whole name-based-fallback ladder / narrowing / locality below is skipped for this ref. Name-based
            // call-sites elsewhere are untouched. Deterministic: coveredFrom is sorted, targetsOf is a bounded scan.
            bool scipPinned = false;
            if( scip )
            {
                const auto [ cb, ce ] = scip->targetsOf( r.fromSymbol, r.calleeName );
                for( std::size_t i = cb; i < ce; ++i )
                {
                    const NodeId to = scip->coveredFrom[ i ].to;
                    // a schema definition (.proto) is linked to the code that uses it by name only, never a call edge: an index that
                    // resolves a call to one leaves the site pinned with no edge (PROTO-INDEX; the shortkey gen rung is the link)
                    if( to != r.fromSymbol && to < N && !langFacts( ing.symbols[ to ].lang ).generatedSchema )
                    {
                        tier.push_back( to ); // precise target (self-loops dropped, as the fallback ladder below does)
                    }
                }
                scipPinned = !tier.empty();
                // a covered site whose precise targets are all self / out-of-range / schema yields no edge — treat as pinned
                // (the index HAS resolved it) so we do NOT fall back to a name-based guess for a site SCIP resolved.
                if( cb != ce )
                {
                    scipPinned = true;
                }
            }

            // A cross-file markdown link whose file is in the tree: pinned to the exact heading (or file) bindMarkdownLinks
            // found, like a SCIP site — the name ladder (same-dir stem, same-file heading) must not re-choose it.
            if( !mdLinkPin.empty() && mdLinkPin[ siteIndex ] != kNoNode )
            {
                const NodeId to = mdLinkPin[ siteIndex ];
                tier.clear();
                if( to != r.fromSymbol )
                {
                    tier.push_back( to );
                }
                scipPinned = true;
            }

            // Java issue #74: the grammar labels both `Widget::makeFn` and `widget::makeFn`
            // with an identifier receiver. A method-reference capture is therefore admitted only when
            // repository evidence proves the receiver is a type at this site. Every other receiver is
            // a known callback expression: stop before the bare-name ladder, which would otherwise
            // manufacture an ordinary call edge by member spelling. The proven TYPE is carried to the
            // resolution step below — `Widget::makeFn` must land on Widget's member, not on whichever
            // same-named definition the locality tie-break finds nearest the caller.
            std::string_view javaProvenType;
            if( !scipPinned && r.recv == RecvKind::JavaTypeCandidate )
            {
                javaProvenType = javaProvenTypeReceiver( r, classNames, fieldNarrow, qkey );
                // (L) fix round 2 / 3 (D3, D6): `import ext.Util; … Util::open` (or `import ext.*;` alone) names the outside Util
                if( javaProvenType.empty() || recvEv.types.jvmHides( r.fileId, r.startByte, r.recvVar.substr( 0, std::min( r.recvVar.str().find( '.' ), r.recvVar.size() ) ) ) )
                {
                    disposition = javaCandidateRefused( out.unresolvedOut, r, it != byName.end() );
                    continue;
                }
            }

            // ---- A4-R5 FFI binding fallback: compute cross-language alias candidates UP FRONT. Applied below ONLY
            // if the normal ladder finds no compatible local def (so a same-language local def always wins). Two
            // sound gates keep it silent on binding-free corpora: pybind fires only for a foreign-language caller of
            // a registered Python-visible name; ctypes fires only for a `lib.foo()` whose receiver `lib` is a known
            // ctypes CDLL handle in this file. Both are name-pattern crossings → tagged (amb + prov="binding").
            bindingTier.clear();
            bool bindingPinned  = false;
            bool bindingLowConf = false;
            if( ffiActive && !scipPinned )
            {
                if( !pybindAlias.empty()
                    && ( r.lang == Lang::Python || r.lang == Lang::JavaScript || r.lang == Lang::TypeScript ) )
                {
                    appendAliasTargets( pybindAlias, r.calleeName, r.fromSymbol, bindingTier );
                }
                if( bindingTier.empty() && !externCAlias.empty()
                    && r.lang == Lang::Python && r.recv == RecvKind::NamedVar && !r.recvVar.empty() )
                {
                    Narrower::appendSymVarKey( bindKey, r.fileId, r.recvVar );
                    if( ctypesHandle.find( bindKey ) != ctypesHandle.end() )
                    {
                        bindingLowConf = appendAliasTargets( externCAlias, r.calleeName, r.fromSymbol, bindingTier );
                    }
                }
            }

            // ---- TORCH-OP-BRIDGE: `torch.ops.<ns>.<op>( … )` dispatches to the op registered as (ns, op) — never to a same-named
            // Python def, which the name ladder would pick — so the registration's C/C++ targets PIN the site, as a SCIP site is
            // pinned (the ladder is skipped), with the FFI provenance and the pybind fallback's confidence. An (ns, op) no in-tree
            // TORCH_LIBRARY block registers (`torch.ops.aten.add`, another namespace) pins nothing and takes the ladder as before.
            // Only the module pins (CodeRabbit #1023): a `torch` the caller or a def enclosing it binds other than by `import torch`
            // (`def run( torch ):`, `torch = load()`) may be any object, so the call takes the ladder, and the registration is the
            // FFI fallback the ladder falls to when it finds no def (A4-R5 above): the same hedged edge, never a pin.
            const bool torchOpCall   = ffiActive && !scipPinned && !torchOpAlias.empty() && torchOpKeyOf( r, bindKey );
            const bool torchShadowed = torchOpCall && localHidesImport( falseEdges.localEvidenceOf( r, kTorchOpRoot ) );
            const bool torchOpPinned = torchOpCall && !torchShadowed && appendAliasTargets( torchOpAlias, bindKey, r.fromSymbol, tier );
            if( torchOpPinned )
            {
                keepSameRootTargetsIfAny( tier, r.fileId );
                scipPinned    = true;
                bindingPinned = true;   // amb= honesty mark + prov="binding", like every FFI edge
                tierConf      = 0.2f;
            }
            else if( torchShadowed && bindingTier.empty() && appendAliasTargets( torchOpAlias, bindKey, r.fromSymbol, bindingTier ) )
            {
                keepSameRootTargetsIfAny( bindingTier, r.fileId );
            }

            // ---- name-based resolution (the fallback ladder below + P2-D narrowing) — SKIPPED when the SCIP overlay pinned this site.
            bool canonical = false;
            if( !scipPinned && r.lang == Lang::Elixir )
            {
                elixirResolver.resolve( r, cand );
                std::erase_if( cand, [ & ]( NodeId c ) { return !sameRoot( c, r.fileId ); } );
                if( cand.empty() )
                {
                    // No lexical fact answers this call: no alias, import or receiver names a definition of its
                    // module/name/arity. The commonest reason is a `use` — `__using__` injects imports the tool
                    // does not expand (docs/ARCHITECTURE.md, Elixir extraction) — and the next is a wrong arity or
                    // an excluded import. Decided 2026-09-12 (PR #81 review item 2): NO edge is minted from the
                    // name ladder, because a same-spelled function in an unrelated module is exactly the false
                    // edge this resolver exists to refuse (on one framework corpus the ladder gave `text/2` 55
                    // callers where 3 were real); and the drop is COUNTED, never silent. Same vocabulary as the
                    // ladder's own refusal below: a spelling some in-repo definition carries is unresolved= (the
                    // header gauge, and the caller's own unresolvedOut); a spelling no definition carries at all is
                    // undefined, which has no header surface by design (pincensus.h); and in a multi-root run a
                    // name defined only in ANOTHER root is that root's, counted OtherRoot, as the solo run would
                    // say. Modelling what `__using__` injects stays open (test/elixirnamearitycheck.sh arm A).
                    if( it == byName.end() )
                    {
                        disposition = CallDisposition::Undefined;
                        continue;
                    }
                    bool anySameRootDef = !multiRoot;
                    for( NodeId c : it->second )
                    {
                        if( multiRoot && sameRoot( c, r.fileId ) ) { anySameRootDef = true; break; }
                    }
                    if( anySameRootDef )
                    {
                        ++out.unresolvedOut[ r.fromSymbol ];
                        disposition = CallDisposition::Unresolved;
                    }
                    else
                    {
                        disposition = CallDisposition::OtherRoot;
                    }
                    continue;
                }
                canonical = true;
            }
            // E#4 canonical tier (resolve.h appendCanonicalCandidates): the defs keyed "qualifier::name", built in the reused
            // qkey buffer and admitted by language and root. An exact template-id keys exactly its specialization
            // (`Traits<int>::encode`), which is what keeps a delegation between specializations an edge. A C++ template-id
            // qualifier that keys nothing is answered from its template's FAMILY only when that answer cannot be missing
            // a body the call may reach:
            //   * the id names a specialization that exists but does not define the name → what IT inherits (chaUp holds
            //     specialization headers' base clauses), or no answer;
            //   * otherwise what the PRIMARY supplies, itself or through its bases — `CastInfo` defines no `isPossible` but
            //     inherits `CastIsPossible::isPossible` — joined by every specialization's own or inherited member; more
            //     than one candidate is a disclosed split;
            //   * with nothing visible from the primary, only a split of two or more specializations answers.
            // No answer leaves `cand` empty, so the bare-name ladder decides exactly as it did before the family fallback,
            // and no family answer ever reaches a same-named definition outside the template.
            // QUAL-NS-CALL-BIND: a C++ declaration in force may name the call's scope (canonicalCallQualifier)
            const std::string_view canonQualifier = scipPinned ? std::string_view( r.qualifier ) : canonicalCallQualifier( r, callScopes );
            bool                   templateFamily = false;   // F4: the tier answered from a template family, its primary included
            if( !scipPinned && r.lang != Lang::Elixir && !canonQualifier.empty() )
            {
                templateFamily = appendCanonicalCandidates( cand, qkey, canonQualifier, r, canonScopes,
                                                            [ & ]( NodeId c ) { return langCompatible( symLang[ c ], r.lang ) && sameRoot( c, r.fileId ); } );
                canonical = !cand.empty();
            }
            // RUST-PATH-OWNER (receiverevidence.h pathOwners, the Rust arm rustPathOwners): the tier matched a Rust path's scope NAME; the type the path resolves to
            // where it is written decides among same-named types — the one it names, external=, a decline, a hedge over every candidate
            // (nameOnly below), or the ladder's own split that no locality tie-break narrows
            const ReceiverEvidence::PathOwners rustPath = recvEv.pathOwners( r, cand, canonical, importClass );
            if( rustPath == ReceiverEvidence::PathOwners::External )
            {
                disposition = vetoExternal( r );
                continue;
            }
            if( rustPath == ReceiverEvidence::PathOwners::Decline )
            {
                recordDecline( r, cand, DeclinedSiteKind::Ladder );
                disposition = CallDisposition::Declined;
                continue;
            }
            const bool rustPathHedge = rustPath == ReceiverEvidence::PathOwners::Hedge;
            // ── L3 fn-pointer/callback binding resolve — BEFORE Rule 1, because a local variable shadows a
            // same-named class member or global in real C++ name lookup. A bare call `fn()` whose name has ANY
            // var→function binding visible at this call site is a call THROUGH THE VARIABLE: it resolves via
            // the binding alone (Narrower::fnPtrBindingTarget) and NEVER falls back to the bare-name ladder —
            // a same-named global function would be a FALSE edge. A tombstoned/lambda-bound/clobbered/ESCAPED
            // var (address taken or reference-bound — A5 guard, see buildFnPtrBindTables above), or a
            // target with no in-corpus FUNCTION def (`fn = &someGlobalVar` must never mint a call edge),
            // resolves to NOTHING (counted into unresolvedOut — the call is KNOWN-indirect). The resulting edge
            // keeps role="call": it IS a real call; only the RESOLUTION came from the binding — the same trust
            // level as Rule 2 receiver narrowing.
            bool narrowed = false;
            // TS/JS literal receivers (issue #163): only names that really are members of the literal's
            // built-in type leave the ladder. Bind a scope-matched polyfill first (JS `Foo.prototype.NAME`,
            // TS has no protomethod capture); else External if the name exists in-repo, Undefined if it
            // does not. A name that is NOT a member of that type (`shout`, named-function proto, Object.assign)
            // falls through to today's path. !ctor.empty() stays: a future Lit* kind without a ctor must not
            // match every unscoped method.
            if( !scipPinned && r.role == RefRole::Call && isJsTsLitRecv( r.recv ) )
            {
                const std::string_view ctor = jsLitCtorName( r.recv );
                if( !ctor.empty() && isJsTsBuiltinMember( ctor, r.calleeName ) )
                {
                    if( it == byName.end() )
                    {
                        disposition = CallDisposition::Undefined;   // no in-repo def of this builtin name — not external=
                        continue;
                    }
                    for( NodeId c : it->second )
                    {
                        if( isJsTsLitPolyfillCandidate( ing, c, ctor, r ) )
                        {
                            cand.push_back( c );
                        }
                    }
                    if( cand.empty() )
                    {
                        disposition = vetoExternal( r );
                        continue;
                    }
                    narrowed = true;
                }
            }
            // EDGE-PRELUDE-VETO: a macro invocation the grammar spells as one (Rust `name!(..)`, role Macro outside the C family's #define retag)
            // binds to the indexed macros of its name, every one: a `macro_rules!` is in scope textually or crate-wide by #[macro_export], which
            // the function-name rules below (FE-A reach, Rule 3's import closure) do not model, so they would drop it for a same-named function.
            bool macroBound = false;
            if( !scipPinned && !canonical && r.role == RefRole::Macro && it != byName.end() && !langFacts( r.lang ).preprocessorDefine )
            {
                for( NodeId c : it->second )
                {
                    if( anyMacroDef ? macroDef( c ) : procMacroDef( c ) )   // the indexed macros when there are any, else the procedural ones a `use` names
                    {
                        cand.push_back( c );
                    }
                }
                ASSUME( !cand.empty(), "a Macro site with no macro target of its name left above, counted external=" );
                narrowed   = true;
                macroBound = true;   // the namespace gate below would drop a procedural macro (a Function): macroDef / procMacroDef already chose the kinds
            }
            // ── ES named-import binding resolve — the JS/TS twin of the L3 block above, and BEFORE every
            // receiver rule for the same reason: `import { f } from './m.js'` is a name-lookup FACT, so a
            // bound ES name never falls through to the global spelling ladder. SCIP remains authoritative.
            // The four outcomes are the taxonomy documented at JsImportOutcome; each lands on the gauge that
            // MEANS what happened, which is the whole reason the enum exists rather than one kNoNode:
            //   shadowed  a local declaration hides the import at this byte — a known-local call the tool
            //             refuses to guess at, exactly like L3's `unresolvedOut` above.
            //   External  the module is outside the tree: the Phase-5 VETO's own population, so it goes
            //             through vetoExternal — `external=`, one `C external` census row, no edge. Counting
            //             this into `unresolved=` would claim an in-repo def was found and then dropped.
            //   Refused   contradictory in-tree evidence → unresolvedOut, no edge.
            //   Unlisted  the module resolved, the name is not in our PARTIAL export table → fall THROUGH to
            //             the unchanged ladder (a refusal here deletes edges the ladder resolved correctly),
            //             unless the import renamed the binding, in which case the local spelling is private
            //             to this file and any same-name ladder hit is a coincidence.
            bool importPinned = false;   // an ES named import or a Python renamed import decided the site: prov="import"
            bool overloadSetPinned = false;   // RENAMED-IMPORT-PIN (#487): the import named a whole overload set, which locality must not cut
            // FC3 (T1 class 14): a call through a name WRITTEN in this scope (`Eng = Foo; new Eng()`) is undecided — no edge
            // (unresolved=), like a shadowed import below (jsCallThroughWrittenBinding).
            if( !scipPinned && !jsImports.rebinds.empty() && langFacts( r.lang ).writtenBindingUndecided && jsCallThroughWrittenBinding( jsImports, r ) )
            {
                ++out.unresolvedOut[ r.fromSymbol ];
                disposition = CallDisposition::Unresolved;
                continue;
            }
            // Swift: a bare call by a name a parameter, closure parameter or local declares at this byte calls that value (FE-B's spanned
            // local evidence), never a same-spelled definition: no edge — unresolved= when a definition carries the spelling, as for the
            // written binding above, else undefined as before
            if( !scipPinned && langFacts( r.lang ).localHidesBareCall && r.role == RefRole::Call && r.recv == RecvKind::None && r.qualifier.empty()
                && !r.memberCall && swiftLocalHidesCall( r, namesakeIds ) )
            {
                if( it == byName.end() )
                {
                    disposition = CallDisposition::Undefined;
                    continue;
                }
                if( multiRoot && std::ranges::none_of( it->second, [ & ]( NodeId c ) { return sameRoot( c, r.fileId ); } ) )
                {
                    disposition = CallDisposition::OtherRoot;   // only another root defines the name: a solo run of this root counts no unresolved=
                    continue;
                }
                ++out.unresolvedOut[ r.fromSymbol ];
                disposition = CallDisposition::Unresolved;
                continue;
            }
            // …and a MEMBER call through a written root is not receiver-typed by its spelling (jsMemberRootWritten): it goes on to the by-name ladder
            const JsWrittenRoot writtenRoot = !scipPinned && !jsImports.rebinds.empty() && langFacts( r.lang ).writtenBindingUndecided
                                                  ? jsMemberRootWritten( jsImports, r ) : JsWrittenRoot::None;
            // PY-IMPORT-ALIAS-CALL: `from m import x as y; y()` — the Python twin for a RENAMED member import (pythonRenamedImportPin
            // states when it decides). A plain `from m import x` keeps the ladder (the call's own spelling already names x), unless x is a
            // class or function other files define too (IMPORT-PROVED-SPLITS, PY-IMPORT-PINS: `Timer( .. )` binds the imported Timer, not
            // every Timer), at module scope or inside the caller's own def.
            if( !scipPinned && !canonical && !narrowed && ( !pyImportPins.empty() || !extVeto.scopedMemberImport.empty() ) && r.role == RefRole::Call && r.recv == RecvKind::None
                && r.qualifier.empty() && !r.memberCall && langFacts( r.lang ).renamedImport == RenamedImport::Python )
            {
                if( const NodeId pin = pythonRenamedImportPin( ing, pyImportPins, extVeto, externalVeto, byName, r, r.calleeName ); pin != kNoNode )
                {
                    cand.push_back( pin );
                    narrowed     = true;
                    importPinned = true;
                }
            }
            // RENAMED-IMPORT-PIN (#487): `import a.build as make; make()` — the twin for a renamed import whose path names a container the
            // tree declares (renamedImportPin says when it decides). A local or parameter of the alias in the caller binds the call first.
            if( !scipPinned && !canonical && !narrowed && !renamedPins.empty() && r.role == RefRole::Call && r.recv == RecvKind::None
                && r.qualifier.empty() && !r.memberCall && langFacts( r.lang ).renamedImport == RenamedImport::DeclaredContainer
                && langFacts( r.lang ).renamedImportCallee && !recvEv.isLocalName( r.fromSymbol, r.calleeName ) && !externalVeto.hasLocal( r, r.calleeName )
                && renamedImportPin( ing, renamedPins, recvEv.types, byName, r, [ & ]( NodeId c ) { return sameRoot( c, r.fileId ); }, cand ) )
            {
                narrowed          = true;
                importPinned      = true;
                overloadSetPinned = true;
            }
            // …and in the receiver position (#552): `use Lib\Real as R; R::build()` (renamedReceiverPin). A refused call is declined, one candidate
            // or many: the import names its class, and none of them is that class's.
            if( !scipPinned && !canonical && !narrowed && !renamedPins.empty() && r.role == RefRole::Call && r.recv == RecvKind::None && !r.memberRoot.empty()
                && r.memberPath().empty() && langFacts( r.lang ).renamedImportReceiver )
            {
                const auto admits = [ & ]( NodeId c ) { return langCompatible( symLang[ c ], r.lang ) && sameRoot( c, r.fileId ); };
                const RenamedReceiver pin = renamedReceiverPin( ing, renamedPins, recvEv.types, byName, chaUp, r, admits, cand );
                if( pin == RenamedReceiver::Refused )
                {
                    recordDecline( r, cand, DeclinedSiteKind::Ladder );
                    disposition = CallDisposition::Declined;
                    continue;
                }
                narrowed = importPinned = overloadSetPinned = pin == RenamedReceiver::Pinned;
            }
            // PY-CLASS-SPRAY: a bare Python call binds what the first binding scope of its chain (LEGB) binds by def / class (pythonScopePinAt)
            if( !scipPinned && !canonical && !narrowed )
            {
                narrowed = pythonScopePinAt( pyScopes, ing, extVeto, r, cand );
            }
            if( !scipPinned && r.role == RefRole::Call && r.recv == RecvKind::None && r.qualifier.empty()
                && ( r.lang == Lang::TypeScript || r.lang == Lang::JavaScript ) )
            {
                const std::string key = jsImportKey( r.fileId, r.calleeName );
                if( const auto imported = jsImports.targets.find( key ); imported != jsImports.targets.end() )
                {
                    bool shadowed = false;
                    if( const auto spans = jsImports.shadows.find( key ); spans != jsImports.shadows.end() )
                    {
                        for( const VarSpan& span : spans->second )
                        {
                            if( r.startByte >= span.startByte && r.startByte < span.endByte ) { shadowed = true; break; }
                        }
                    }
                    const JsImportTarget& bound = imported->second;
                    // `Panel.render()` beside `import { render } from "pkg"` is not the imported `render` (OUTSIDE-VETO): a member call's
                    // receiver decides it, and FE-A rule (3) reads an outside receiver root (graph.h collectOutsideImportAliases)
                    if( !shadowed && bound.outcome == JsImportOutcome::External && !r.memberCall )
                    {
                        disposition = vetoExternal( r );
                        continue;
                    }
                    // TS-EXPORT-PINS: an import of a const bound to a member read or a call result (`export const t = translation.t`)
                    // is pinned to no definition — a bare call through it is unresolved, never matched by name to another `t`
                    if( shadowed || bound.outcome == JsImportOutcome::Refused
                        || ( bound.outcome == JsImportOutcome::Unlisted && bound.renamed ) || ( bound.noncallable && !r.memberCall ) )
                    {
                        ++out.unresolvedOut[ r.fromSymbol ];
                        disposition = CallDisposition::Unresolved;
                        continue;
                    }
                    if( bound.outcome == JsImportOutcome::Pinned && !r.memberCall )   // `reply.header()` is not the imported `header`: the ladder reads it
                    {
                        cand.push_back( bound.node );
                        narrowed       = true;   // the LATCH that stops the ladder below; see the census call site
                        importPinned = true;
                    }
                }
            }
            if( !scipPinned && !canonical && fnBindActive && r.role == RefRole::Call
                && r.recv == RecvKind::None && r.qualifier.empty()
                && ( r.lang == Lang::Cpp || r.lang == Lang::C || r.lang == Lang::ObjC ) )
            {
                const auto [ bindingExists, fnTarget ] = narrower.fnPtrBindingTarget( r, fnBinds.varFn, fnBinds.varFnFile );
                if( bindingExists )
                {
                    if( fnTarget != nullptr )
                    {
                        if( const auto* hit = fnBindTargetIds( canonByName, byName, *fnTarget, qkey ) )
                        {
                            for( NodeId c : *hit )
                            {
                                const Symbol& cs = ing.symbols[c];
                                if( ( cs.kind == SymKind::Function || cs.kind == SymKind::Method )
                                    && langCompatible( cs.lang, r.lang ) && sameRoot( c, r.fileId ) )
                                {
                                    cand.push_back( c );
                                }
                            }
                        }
                        narrowed = !cand.empty();
                    }
                    if( cand.empty() )
                    {
                        ++out.unresolvedOut[r.fromSymbol];   // a KNOWN-indirect call the tool refuses to guess at
                        disposition = CallDisposition::Unresolved;
                        continue;
                    }
                }
            }
            // Issue #74: the receiver is PROVEN to name an indexed Java type, so the target is that type's
            // member — `Narrower::methodOnTypeOrBases` against the receiver's last segment, the same type-side
            // probe Rule 2c uses for `Cls.m()`, walking the type's bases on a miss of its own method set.
            // Driven through `javaNarrower` because Java definitions carry no `Symbol::scope` and therefore no
            // canonByName key; see buildJavaTypeMembers.
            //
            // A MISS IS A REFUSAL, not a fallback. Reaching the bare-name ladder from here is exactly the bug
            // this closes: `Widget::makeFn` resolved to the caller's own file's `A::makeFn` and `Base::makeFn`,
            // because the ladder sprays the member spelling and the S6-C locality tie-break then hands the site
            // to whichever candidate sits nearest. The receiver is the whole evidence a method reference has; a
            // member the proven type does not declare is a call to something outside the indexed tree.
            if( !scipPinned && !canonical && !narrowed && r.recv == RecvKind::JavaTypeCandidate )
            {
                narrowed = narrowTo( javaNarrower.methodOnTypeOrBases( javaProvenType, r, chaUp ), r, cand );
                if( !narrowed )
                {
                    disposition = javaCandidateRefused( out.unresolvedOut, r, it != byName.end() );
                    continue;
                }
            }
            // P2-D Rule 1 (class membership): a `this->m()` / `self.m()` call resolves to the caller's enclosing
            // class's own `m`, BEFORE the bare-name spray — the deterministic [TYPE] cut to method ambiguity. Only
            // when the receiver is this/self AND the enclosing class actually defines `m` (canonByName, defs only);
            // otherwise narrowed stays false and we fall through to the unchanged name-based-fallback ladder. Skipped when the call
            // was already pinned by an explicit `A::` qualifier (canonical) — that is the more specific signal.
            // (`narrowed` is declared above the L3 fn-binding block, which fires ahead of Rule 1.)
            // Ruby: a call to self inside a def answers from what self is there — the class object in a singleton method, an
            // instance in a class's other defs (RubyClassObjects::selfCall; parser version 145). Rule 1 and its base walk, which
            // read a class's defs of both sides alike, step aside for it.
            const RubySideAnswer rubySelfCall     = !scipPinned && !canonical && !narrowed ? rubyClasses.selfCall( r ) : RubySideAnswer {};
            bool                 rubySideNarrowed = false;   // the side-aware lookup chose the candidates: right by construction
            if( rubySelfCall.side )
            {
                narrowed         = narrowTo( rubySelfCall.hit, r, cand );
                rubySideNarrowed = narrowed;
            }
            // A bare `new` in a class method is Class#new: it runs the first initialize self's instances find, and self may be a
            // class below this one. None in the class's lookup and none in reach below it — Ruby's is outside the tree, as for
            // `C.new`; one below it — the call declines. Never another class's `def self.new` by name.
            if( rubySelfCall.side == RubySide::ClassObject && rubySelfCall.hit == nullptr && !rubySelfCall.open && r.calleeName == kRubyNew )
            {
                const auto inits = byName.find( std::string( kRubyInitialize ) );
                rubyReachable.clear();
                if( inits != byName.end() )
                {
                    rubyTop.reachableOf( rubyReach.selfOf( ing, r ), inits->second, rubyReachable );
                }
                if( rubyReachable.empty() )
                {
                    disposition = vetoExternal( r );
                    continue;
                }
                recordDecline( r, std::span<const NodeId>( rubyReachable.data(), rubyReachable.size() ), DeclinedSiteKind::RubyNew );
                disposition = CallDisposition::Declined;
                continue;
            }
            if( !scipPinned && !canonical && !narrowed && !rubySelfCall.side )
            {
                narrowed = narrowTo( narrower.rule1ClassMember( r, callerSelfScope( ing, r ) ), r, cand );
            }
            // Phase 5 (docs/EVALS.md "Phase 5", mechanism 2): Rule 1's shapes walk the enclosing class's BASES when the
            // class itself defines no `m` — and `super().m()` (RecvKind::SuperObj) walks the bases ONLY. See
            // Narrower::rule1BaseWalk. A `super()` miss is a VETO: the MRO left the indexed tree, and the spray below
            // would hand the site to the caller's own class — the one class `super()` skips by definition.
            if( !scipPinned && !canonical && !narrowed && !rubySelfCall.side )
            {
                narrowed = narrowTo( narrower.rule1BaseWalk( r, callerSelfScope( ing, r ), langFacts( r.lang ).mixinAncestry ? rubyUp : chaUp, chaUpDeclared ), r, cand );
            }
            if( !scipPinned && !canonical && !narrowed && r.recv == RecvKind::SuperObj && bindingTier.empty() )
            {
                disposition = vetoExternal( r );
                continue;
            }
            // Ruby: a receiver the code builds is an instance, and answers from its class's instances' lookup — by
            // fully-qualified constant where the tree keeps an index (RubyClassObjects::typedLookup) and that finds the method;
            // else by name (RubyTypedReceivers), only its instance methods when the class is known: a type written as its final
            // segment alone (`described_class`'s, which ingest keeps so) may name another class from the call site. When that
            // defines nothing too, from what the class's instances reach (the RubySelfReach cut below, read with the class as
            // self).
            const std::string* const rubyTyped = !scipPinned && !canonical && !narrowed ? rubyTypes.classOf( r ) : nullptr;
            RubySideAnswer           rubyBuilt;
            if( rubyTyped != nullptr )
            {
                rubyBuilt        = rubyClasses.typedLookup( r, *rubyTyped );
                rubySideNarrowed = rubyBuilt.side && narrowTo( rubyBuilt.hit, r, cand );
                narrowed         = rubySideNarrowed
                                || narrowTo( rubyBuilt.side ? rubyClasses.onSide( rubyTypes.lookup( r, *rubyTyped ), *rubyBuilt.side ) : rubyTypes.lookup( r, *rubyTyped ), r, cand );
            }
            else if( const RubyClosedLookup closed = !scipPinned && !canonical && !narrowed ? rubyClosedLookup( r, rubyTypes, rubyClasses ) : RubyClosedLookup {}; closed.closed )
            {
                if( !narrowTo( closed.hit, r, cand ) )
                {
                    disposition = vetoExternal( r );   // RSpec's own target, a class whose lookup leaves the tree: the method Ruby runs is outside it
                    continue;
                }
                narrowed = true;
            }
            // the side self stands on, for the RubySelfReach cuts below: a built instance's, or the call to self's, wherever the
            // side-aware lookup could be walked. None once that lookup chose the candidates (C.new's initialize and a forwarding
            // base's instance method are right there, on the other side), nor where a method_missing may answer what it misses.
            const RubySideAnswer&         rubyAsked = rubyTyped != nullptr ? rubyBuilt : rubySelfCall;
            const std::optional<RubySide> rubySide  = rubySideNarrowed || rubyAsked.open ? std::nullopt : rubyAsked.side;
            const std::string* const rubySelf = rubyTyped != nullptr ? rubyTyped
                                              : r.lang == Lang::Ruby && r.fromSymbol != kNoNode && RubySelfReach::judges( r, callerSelfScope( ing, r ) )
                                                    ? &rubyReach.selfOf( ing, r )
                                                    : rubyTop.selfOf( r );
            // P2-D Rule 2 (receiver-variable type): a named-receiver call `x.m()` / `x->m()` resolves to the method on the VARIABLE's type (`Foo::m`
            // for `Foo x;`), BEFORE the bare-name spray — the other half of the [TYPE] cut — read through class identity (resolve.h identityNarrow:
            // nested namesakes dropped, an inherited body, an interface's dispatch split); otherwise narrowed stays false and the name-based fallback
            // runs. Skipped when the call was already pinned canonically or by Rule 1 (the more specific / already-resolved signals).
            const bool narrowedBeforeReceiverRules = narrowed;
            // #155: a Kotlin trailing-lambda scope call is the stdlib function unless its receiver's type proves a Kotlin member; FE-A decides the rest.
            const bool kotlinScopeCall = langFacts( r.lang ).trailingLambdaScopeFns && r.role == RefRole::Call && r.trailingLambda
                                         && externalnames::isKotlinScopeFunction( r.calleeName );
            // #155: a receiver rule still decides such a call when every candidate it picks is a Kotlin definition (`t.run { }` on a
            // `t: Task` whose class defines run, beside another class's run); a pick holding a Java (non-Kotlin) method is undone, and
            // FE-A below decides the call (kotlincheck §15 tree f).
            const auto kotlinScopeUndo = [ & ]() noexcept -> bool
            {
                if( !kotlinScopeCall
                    || std::all_of( cand.begin(), cand.end(), [ & ]( NodeId c ) noexcept { return langFacts( ing.symbols[ c ].lang ).trailingLambdaScopeFns; } ) )
                {
                    return false;
                }
                cand.clear();
                return true;
            };
            if( !scipPinned && !canonical && !narrowed && writtenRoot != JsWrittenRoot::Pinned )
            {
                narrowed = narrowTo( narrower.rule2RecvVarType( r, classIds, chaUp ), r, cand ) || narrower.forgetClaim();
                if( narrowed && kotlinScopeUndo() )
                {
                    narrowed = narrower.forgetClaim();
                }
            }
            // P2-D Rule 2c (CLASS-NAME receiver, Phase 4b): `Cls.m()` resolves to `Cls::m` (or the shallowest base defining `m`) when Cls is an in-repo class that no
            // local and no C++ member of the caller's class or its bases hides (then 2b reads the member). After Rule 2, before 2b. See Narrower::rule2cClassNameRecv.
            // (L) fix round 2 / 3 (D3, D6): a JVM receiver the caller does not SEE in the tree (`import ext.Util;`, `import ext.*;`
            // alone) is an outside class, never an in-tree namesake — the call falls to the ladder, which hedges it.
            if( !scipPinned && !canonical && !narrowed && writtenRoot == JsWrittenRoot::None
                && !( callResultFamilyOf( r.lang ) == CallResultFamily::Jvm
                      && recvEv.types.jvmHides( r.fileId, r.startByte, std::string_view( r.recvVar ).substr( 0, std::min( r.recvVar.str().find( '.' ), r.recvVar.size() ) ) ) ) )
            {
                narrowed = narrowTo( narrower.rule2cClassNameRecv( r, ing.symbols[ r.fromSymbol ].scope, { classNames, fieldNarrow.localNameSet, memberFields }, chaUp ), r, cand );
                recvEv.pathOwners( r, cand, canonical, importClass );   // IMPORT-PROVED-SPLITS: `C.m()` over same-named classes keeps the one C's import proves
            }
            // P2-D Rule 2b (receiver-FIELD type, W1-P1-12): a named-receiver call `f.m()` / `f->m()` whose receiver names a FIELD of the caller's
            // enclosing class — or of the one base declaring it, when the class declares none — resolves to the method on the field's DECLARED
            // type (walking direct bases when the type itself doesn't define it), BEFORE the bare-name spray: the bare-field member call is the
            // idiomatic C++ shape Rule 2's local-binding table can never see. Fires only when NO local binding shadows the name, the
            // class#field→type fact is unambiguous corpus-wide (tombstoned otherwise), and the type (or exactly one base) defines the method —
            // every other shape degrades to the unchanged honest ladder. Skipped when already pinned canonically / by Rule 1 / Rule 2
            // (Rule 2 first: a typed LOCAL beats a same-named field in real C++ lookup, and the veto inside 2b
            // refuses any locally-declared name outright).
            bool fieldTypeNarrowed = false;   // Rule 2b decided the site: its prov="final-segment" question reads the field entry
            if( !scipPinned && !canonical && !narrowed )
            {
                narrowed          = narrowTo( narrower.rule2bFieldRecvType( r, ing.symbols[ r.fromSymbol ].scope, { fieldNarrow.fieldTypeByClass, memberFields, chaUp }, fieldNarrow.localNameSet ), r, cand );
                fieldTypeNarrowed = narrowed;
            }
            const bool receiverTypeNarrowed = narrowed && !narrowedBeforeReceiverRules;   // Rule 2, 2c or 2b chose the candidates (S6-C reads it)
            // FE-B receiver evidence (receiverevidence.h, point 1): a receiver whose class the source states — `this`/`super`
            // in a class, a typed parameter or local, a constructed receiver, a class-name receiver, a chain of stated field
            // classes, Python's `feed = parser.feed` — resolves to that class's member or the shallowest base defining it.
            if( !scipPinned && !canonical && !narrowed && writtenRoot != JsWrittenRoot::Pinned && recvEv.narrow( r, writtenRoot == JsWrittenRoot::None ) )
            {
                for( NodeId c : recvEv.found )
                {
                    if( langCompatible( ing.symbols[ c ].lang, r.lang ) && sameRoot( c, r.fileId ) )
                    {
                        cand.push_back( c );
                    }
                }
                recvEv.pathOwners( r, cand, canonical, importClass );   // IMPORT-PROVED-SPLITS, as after Rule 2c
                narrowed = !cand.empty() && !kotlinScopeUndo();
            }
            // lane L6 (ifacedispatch.h): the receiver's recorded type is an interface, a trait or a class declaring the callee with
            // no body — C++ through class identity's dispatch split (Rule 2 on a local or parameter, Rule 2b's field), every other
            // language through ReceiverEvidence::dispatchReceiverOf — and the types implementing it own the callee's bodies: one,
            // reached through proven edges only, is the edge (via="impl"); otherwise the call declines with exactly that list
            // (gate="iface"). A Rust standard-member name (`clone`, `iter`) on a trait object stays with the std gate below.
            bool ifaceImpl   = false;
            // GO-DISPATCH: Go's method-set rule listed the targets, every one an edge (no split, no ladder). PY-PROTOCOL: a Python Protocol's
            // methods have bodies (`...`), so the receiver rules above bound the call to the Protocol's own one: the rule widens that answer
            bool methodSetAll = !scipPinned && narrowed && widenToMethodSet( r, cand );
            if( !scipPinned && !canonical && !methodSetAll && ( !narrowed || narrower.identityDispatchClaimFor( r ) ) )
            {
                ifaceCand.clear();
                bool                   proven = true;
                bool                   statedField = false;   // TS-FIELD-SELF: the receiver is `this.f` with f stated as another type
                bool                   openList    = false;   // RUST-DYN-NAMESAKE: the candidates are the open trait's visible impl bodies
                bool                   fieldSplit  = false;   // CPP-PTR-ALIAS: a C++ member's dispatch split (Rule 2b) that must decline
                bool                   methodSet   = false;   // GO-DISPATCH, PY-PROTOCOL: the answer is a method-set rule's (IfaceDispatchAnswer::methodSet)
                std::string_view       bound;
                const bool             cppSplit = narrowed;
                if( cppSplit )
                {
                    ifaceCand.assign( cand.begin(), cand.end() );   // class identity's real subclasses: proven inheritance
                }
                else if( const rw::SmallVec<NodeId, 2>* split = narrower.rule2bDispatchSplit( r, ing.symbols[ r.fromSymbol ].scope, { fieldNarrow.fieldTypeByClass, memberFields, chaUp },
                                                                                              fieldNarrow.localNameSet, classIds, chaUp ) )
                {
                    narrowTo( split, r, ifaceCand );
                    proven     = false;   // a field's dispatch split: one candidate is no proof here (a mock's macro-made override is unseen)
                    fieldSplit = memberSplitDeclines( ifaceCand, namesakeIds, r.lang, ing.symbols );
                }
                else if( const ReceiverEvidence::DispatchReceiver recv = recvEv.dispatchReceiverOf( r );
                         recv.type != kNoNode && !( langFacts( r.lang ).contractSignaturesUnindexed && StdMemberGate::tableIndexOf( r ) != StdMemberGate::kNotStd ) )
                {
                    IfaceDispatchAnswer ans = ifaceTier.answer( recv.type, r.calleeName, r );
                    for( NodeId c : ans.cand )
                    {
                        if( langCompatible( ing.symbols[ c ].lang, r.lang ) && sameRoot( c, r.fileId ) )
                        {
                            ifaceCand.push_back( c );
                        }
                    }
                    proven      = ans.proven;
                    bound       = recv.bound;
                    statedField = !ifaceCand.empty() && recvEv.foreignFieldOwner( r ) != kNoNode;
                    openList    = !ifaceCand.empty() && ans.open;
                    methodSet   = !ifaceCand.empty() && ans.methodSet;
                }
                if( ifaceCand.size() > 1 && std::any_of( ifaceCand.begin(), ifaceCand.end(), [ & ]( NodeId c ) { return !arityCannotTake( r, c ); } ) )
                {
                    std::erase_if( ifaceCand, [ & ]( NodeId c ) { return arityCannotTake( r, c ); } );   // an arity the call cannot pass is no candidate
                }
                if( methodSet )   // GO-DISPATCH, PY-PROTOCOL: the interface's method and every implementor's, each proven by the language's own rule
                {
                    cand.assign( ifaceCand.begin(), ifaceCand.end() );
                    narrowed     = true;
                    methodSetAll = true;
                }
                else if( ifaceCand.size() == 1 && proven && !cppSplit )   // C++ one subclass: class identity's own proven edge, as before
                {
                    cand.assign( 1, ifaceCand.front() );
                    narrowed  = true;
                    ifaceImpl = true;
                }
                // TS-FIELD-SELF: one unproven candidate (a structural language's floor) behind a stated field declines too — the name tiers
                // would bind whatever else shares the name in the caller's directory (kysely `this.#compiler.compileQuery` → a sibling
                // executor's own compileQuery); the row says cands="1" and names it, never an edge. The same for an OPEN Rust trait list
                // with one candidate (the trait's default): an implementor the tree cannot list may override it, and the name tiers would
                // bind an unrelated inherent `name` (RUST-DYN-NAMESAKE)
                // CPP-PTR-ALIAS: the same for a C++ member typed as an interface whose split holds one body while another definition shares
                // the name (`Status* status_; status_->Error()` → StatusPrinter::Error alone): unproven, and the name tiers would list
                // Lexer::Error beside it (memberSplitDeclines; a lone definition of the name stays the name tiers' one by-name row)
                else if( ifaceCand.size() > 1 || ( ( statedField || openList || fieldSplit ) && !proven && !cppSplit ) )
                {
                    recordDecline( r, std::span<const NodeId>( ifaceCand.data(), ifaceCand.size() ), DeclinedSiteKind::Iface );
                    if( !bound.empty() )
                    {
                        out.declinedBound.emplace_back( std::uint32_t( out.declines.size() - 1 ), std::string( bound ) );
                    }
                    disposition = CallDisposition::Declined;
                    continue;
                }
                else if( cppSplit && ifaceCand.empty() )
                {
                    cand.clear();   // the split's every definition is of another language or root: nothing narrowed, as narrowTo answers
                    narrowed = narrower.forgetClaim();
                }
            }
            // Python Rule 2d (module-ALIAS receiver narrow, issue #287): `alias.m(...)` where `alias` is bound in
            // the caller's file by `import X as alias` / `import X` / `from pkg import X as alias` to a module X
            // that resolves to EXACTLY ONE indexed file (ExternalVetoTables::importBindFile — Step-A, plus the
            // whole-path-component-suffix fallback for an absolute spec Step-A alone can't place; resolve.h).
            // Restricts the bare-name candidates to that ONE file's def(s) — a strictly finer cut than Rule 3
            // below, which narrows by the caller's FILE-level import set rather than by which specific alias
            // named which specific module. Fires only when the alias resolves to one file AND that file defines
            // EXACTLY ONE `r.calleeName` among the bare-name candidates; 0 or ≥2 on either axis leaves `narrowed`
            // false and the ladder falls through unchanged — it can only PICK among candidates the bare ladder
            // would also reach, never invent one. Before Rule 3 (more specific: a named alias beats a file-level
            // import-set narrow). Skipped when already pinned canonically / by an earlier, more specific rule, or
            // when a LOCAL (parameter/assignment) in the caller shadows the alias name — same veto-side guard
            // `ExternalVeto::isExternalBound` already applies before trusting an import binding (a shadowed name
            // is not the module import any more; the ladder below decides it on its own terms). The lookup is
            // inlined against `extVeto.importBindFile` directly (the `bindKey` buffer the A4-R5 ctypes-handle
            // gate above already reuses) rather than a THIRD `ExternalVeto` accessor beside hasLocal/importVerdict
            // — that shape read as a clone of both (--quality-delta), being the same two lines a third time.
            bool modAttrUnproven = false;   // PY-MOD-CALL-SITES: `y.f()` through a from-imported submodule y that Rule 2d could not prove
            if( !scipPinned && !canonical && !narrowed && it != byName.end()
                && r.lang == Lang::Python && r.recv == RecvKind::NamedVar && !r.recvVar.empty() )
            {
                // PY-LOCAL-BIND: a local y (hasLocal) is a module only through an import inside the caller's own def, in the scoped tables
                // keyed by that def (a parameter or assignment of y there poisoned the entry); a module-level y uses the file's tables
                const PythonRecvBindTables tabs     = pythonRecvBindTables( ing, extVeto, externalVeto, r, bindKey );
                const auto&                aliasTab = tabs.alias;
                const auto&                subTab   = tabs.sub;
                // PY-MOD-CALL-SITES: else `from p import y` naming p's submodule y (ExternalVetoTables::submoduleBindFile) — the same narrow.
                // A site it cannot prove (unproven binding, a dynamic namespace in the submodule, none or two module-scope defs there) keeps
                // the ladder; only where the ladder would read the module attribute as no in-tree def (external=) is it declined instead
                const auto ait = aliasTab.find( bindKey );
                const auto sit = ait == aliasTab.end() || ait->second == kNoFile ? subTab.find( bindKey ) : subTab.end();
                const bool fromSub = sit != subTab.end();
                if( fromSub && !narrowed && pythonSubmoduleAttrProven( extVeto, sit->second, r.calleeName, bindKey ) )
                {
                    NodeId      only  = kNoNode;
                    std::size_t found = 0;
                    for( NodeId c : it->second )
                    {
                        // module scope only (no enclosing def or class by span): a method or nested def named f is no attribute of the module
                        if( langCompatible( symLang[ c ], r.lang ) && symFileId[ c ] == sit->second
                            && ( ing.symbols[ c ].kind == SymKind::Function || ing.symbols[ c ].kind == SymKind::Class ) && pythonClassScopeChain( ing, extVeto, c ).empty() )
                        {
                            only = c;
                            if( ++found > 1 )
                            {
                                break;   // two module-scope defs of f: which one binds last is not read here
                            }
                        }
                    }
                    if( found == 1 )
                    {
                        cand.push_back( only );
                        narrowed = true;
                    }
                }
                modAttrUnproven = fromSub && !narrowed;
                if( ait != aliasTab.end() && ait->second != kNoFile )
                {
                    const std::uint32_t aliasFile = ait->second;
                    NodeId              only      = kNoNode;
                    std::size_t         found     = 0;
                    for( NodeId c : it->second )
                    {
                        if( langCompatible( symLang[ c ], r.lang ) && symFileId[c] == aliasFile )
                        {
                            only = c;
                            if( ++found > 1 )
                            {
                                break;
                            }
                        }
                    }
                    ASSUME( found <= 2, "the loop above breaks the instant a SECOND match is found" );
                    if( found == 1 )
                    {
                        cand.push_back( only );
                        narrowed = true;
                    }
                }
            }
            // P2-D Rule 3 (import/include-based file narrow): when the name is ambiguous (K same-name defs) but the
            // caller's file #includes / imports EXACTLY ONE file that defines it, resolve to that file's def(s) and
            // DROP the rest — BEFORE the bare-name spray. Sound with no type info: it consumes only the file→file
            // include graph and keeps a SUBSET of the bare `byName` candidates, so it can never invent an edge. Fires
            // only on an unambiguous single-included-file match with NO same-file candidate (that is the name-based fallback's job);
            // otherwise degrades to the name-based fallback. Skipped when already pinned canonically / by Rule 1 / Rule 2 (more specific).
            // The builtin-method name gate (BuiltinMethodGate): a call whose name is a builtin type's method and that nothing
            // above resolved is FLAGGED here, before Rule 3 (whose transitive-import evidence says nothing about a receiver),
            // and filtered after the whole ladder has decided — see the post-filter just before the edge is committed.
            // FE-A (FalseEdgeRules above): a candidate the language's own name lookup cannot reach leaves the list here, before
            // Rule 3 and the ladder pick from it; a call left with none — or bound to a global or an outside package — is external=.
            const rw::SmallVec<NodeId, 2>* baseIds = namesakeIds;
            const rw::SmallVec<NodeId, 2>* reachIds = nullptr;   // the list the call can reach by name, when its locals yield
            if( !scipPinned && !canonical && !narrowed && baseIds != nullptr && bindingTier.empty() )
            {
                switch( recvEv.types.rustBareNarrow( r, falseEdges.decide( r, *baseIds, feKept ), *baseIds, feKept, [ & ] { return falseEdges.isLocalOfCaller( r ); } ) )   // + a Rust bare call's `use`
                {
                    case FalseEdgeRules::Verdict::External:
                        // USES-EXTERNAL-CREDIT: no use-site of an in-tree namesake. Not when a binding of the qualifier is visible at the call —
                        // a parameter, `:=`, `var`, range variable, receiver or result of the caller (or of a function enclosing it) spelled like
                        // the package makes `strings.Fields( s )` a call on that value, which the import proves nothing about: its name-matched
                        // --uses row stays (test/usesexternalcheck.sh arm H). decide()'s verdict, and so --callers, is unchanged.
                        if( falseEdges.goImportProvesOutside( r ) && !recvEv.localSeenAt( r.fromSymbol, r.memberRoot, r.startByte ).has_value() )
                        {
                            out.externalCallSites.push_back( std::uint32_t( siteIndex ) );
                        }
                        disposition = vetoExternal( r );
                        continue;
                    case FalseEdgeRules::Verdict::Local:    ++out.unresolvedOut[ r.fromSymbol ]; disposition = CallDisposition::Unresolved; continue;
                    case FalseEdgeRules::Verdict::Narrow:
                        ASSUME( !feKept.empty(), "Narrow is returned only while a candidate of the call's language survives" );
                        baseIds = &feKept;
                        break;
                    case FalseEdgeRules::Verdict::Keep:     break;
                }
            }
            const bool builtinGated = !scipPinned && !canonical && !narrowed && it != byName.end() && builtinGate.appliesTo( r );
            // A function-local def out of this call's reach YIELDS (reachableByName, above): `nameIds` is the set the call
            // can name, and the whole list is consulted only when that set does not decide. Not on a call the builtin-method
            // gate flagged or the external-name veto below refuses (`d.get()`, `re.sub()`): their answer is "outside the tree"
            // whichever same-named def competes, and yielding would move them from external= into declined=, so such a call
            // resolves exactly as it did before local defs had bodies.
            const bool localsYield = !scipPinned && !canonical && !narrowed && !builtinGated && it != byName.end() && !ing.fnLocalScopes.empty()
                                     && ( reachIds = reachOutside.answer( it->second, *baseIds, r ) ) != nullptr
                                     && !( r.role == RefRole::Call && r.qualifier.empty() && bindingTier.empty() && externalVeto.isExternalBound( r ) );
            const rw::SmallVec<NodeId, 2>* nameIds = localsYield ? reachIds : baseIds;
            // FE-B: for a MEMBER call the include graph says which file the caller imports, never what its receiver is — the
            // included file's definitions join the name-only tier below instead of deciding the call.
            // a QUALIFIED call (`A::m()`, `Storage<D, S>::reset()`) names its scope: that is the canonical tier's evidence axis,
            // not a receiver's, so a qualifier the canonical tier could not place keeps the ladder exactly as before
            const bool hedgeEligible = !scipPinned && !canonical && receiverHedgeLang( r.lang ) && r.role == RefRole::Call && r.qualifier.empty();
            // A language's OWN method lookup that cut the candidates to what the receiver can reach (Ruby's RubySelfReach, PR #373)
            // sets this: its survivors are proven by that lookup, never name-only. No language sets it on this branch yet.
            bool languageLookupProved = false;
            memberRule3.clear();
            // Ruby: Rule 3 and the ladder choose only among what self's method lookup can reach (RubySelfReach), on the side
            // self stands on when that is known — a narrow to an unreachable namesake must not hide a reachable one.
            const RubyCut rubyCut = !scipPinned && !canonical && !narrowed && nameIds != nullptr && rubySelf != nullptr
                                        ? rubyClasses.reachableOnSide( rubyTop, *rubySelf, rubySide, *nameIds, rubyReachable )
                                        : RubyCut::Unchanged;
            if( rubyCut == RubyCut::Declined )
            {
                // in reach, but on the other side of self: no edge, and no claim it is outside
                recordDecline( r, std::span<const NodeId>( rubyReachable.data(), rubyReachable.size() ), DeclinedSiteKind::RubySide );
                disposition = CallDisposition::Declined;
                continue;
            }
            if( rubyCut == RubyCut::Cut )
            {
                if( rubyReachable.empty() )
                {
                    disposition = vetoExternal( r );   // every namesake is out of reach: the method Ruby runs is outside the tree
                    continue;
                }
                nameIds = &rubyReachable;
            }
            // Python (LangFacts::externalVetoBeforeRule3): Rule 3 is a name-only narrowing to the caller's imported closure, so it must not
            // decide a call the Phase 5 veto below refuses: a bare builtin (`dict(...)`, `type(...)`) or an imported stdlib or third-party
            // name is bound outside the tree whatever namesake an imported file defines. The veto's own conditions, and not in a file with
            // a star import of an indexed module: that module's names bind nothing the veto can see, so there Rule 3 keeps deciding.
            // EDGE-PRELUDE-VETO (LangFacts::preludeCalls): a bare call to a prelude name (Rust `Ok(x)`, `Some(x)`, `drop(x)`) is the prelude's
            // unless a binding of the name is written: a definition in the caller's file, or one the language's rule3NameProof proves (a Rust
            // `use` of it or a glob of its module). Then it joins the Phase-5 veto exactly as a Python builtin does: decided before Rule 3,
            // counted external=. A user's own `Ok` type used through a `use` keeps its edge.
            // Only a namesake a bare call can NAME is such a binding (preludeBinding): no associated item (an impl's `type Ok = ();`, a trait's
            // `type Err`: ownerIsClass), no function local to another fn (arena.rs's nested `unsafe fn drop<T>`, reached by `use super::*;`:
            // localDefOutOfReach), and a function or a tuple struct, never a type alias, enum or braced struct (rustItemIsTupleStruct).
            const LangFacts& callerFacts = langFacts( r.lang );
            const auto       preludeBinding = [ & ]( NodeId c )
            {
                auto [ at, fresh ] = preludeBindMemo.try_emplace( c, false );
                if( fresh && ownerIsClass( c ).empty() )
                {
                    const Symbol& s = ing.symbols[ c ];
                    if( s.kind == SymKind::Function )
                    {
                        at->second = true;
                    }
                    else if( isStructOrNamedType( s.kind ) || s.kind == SymKind::Class )
                    {
                        if( const std::optional<std::string> text = docparse::detail::readWholeFile( diskPath( ing, s.fileId ) ) )
                        {
                            at->second = rustItemIsTupleStruct( *text, s.sigStartByte, s.endByte, s.name );
                        }
                    }
                }
                return at->second && !localDefOutOfReach( ing, c, r );   // a nested fn binds only inside the fn that holds it
            };
            const bool preludeSite = !callerFacts.preludeCalls.empty() && !scipPinned && !canonical && !narrowed && r.role == RefRole::Call && r.qualifier.empty()
                                     && r.recv == RecvKind::None && !isMemberCallRef( r ) && bindingTier.empty() && it != byName.end() && callerFacts.isPreludeCall( r.calleeName )
                                     && !falseEdges.isLocalOfCaller( r )
                                     && std::none_of( it->second.begin(), it->second.end(), [ & ]( NodeId c )
                                        {
                                            if( !langCompatible( symLang[ c ], r.lang ) )
                                            {
                                                return false;
                                            }
                                            switch( callerFacts.rule3NameProof )
                                            {
                                                case Rule3NameProof::RustUse:
                                                    return preludeBinding( c ) && ( symFileId[ c ] == r.fileId || recvEv.types.rustRule3Proves( r, c, ownerIsClass( c ) ) );
                                                case Rule3NameProof::PythonImport: return symFileId[ c ] == r.fileId || externalVeto.importVerdict( r, r.calleeName ) != '\0';
                                                case Rule3NameProof::None:         return true;   // no written-binding reading: any namesake may be the binding
                                            }
                                            return true;
                                        } );
            // RUST-USE-PRINT-NAMESPACE: a bare call whose name every `use` in force there leads out of the tree (rustUseLeavesTree) names that outside
            // item, whatever in-tree namesake shares its spelling: decided before Rule 3, counted external=. A namesake in the caller's own file (a
            // nested fn item: in scope over any `use`) or a local of the caller keeps the ladder.
            const bool rustUseOutsideSite = callerFacts.rule3NameProof == Rule3NameProof::RustUse && !scipPinned && !canonical && !narrowed && bindingTier.empty()
                                            && it != byName.end()
                                            && rustUseOutsideBareCall( r, { .namesakes = std::span<const NodeId>( it->second.data(), it->second.size() ), .symLang = symLang,
                                                                            .symFileId = symFileId, .falseEdges = falseEdges, .types = recvEv.types } );
            const bool vetoFirstSite = preludeSite || rustUseOutsideSite
                                       || ( callerFacts.externalVetoBeforeRule3 && !scipPinned && !canonical && !narrowed && r.role == RefRole::Call && r.qualifier.empty()
                                            && bindingTier.empty() && it != byName.end() && !externalVeto.pythonStarImports( r ) && externalVeto.isExternalBound( r ) );
            bool rule3NoProof = false;   // RULE3-MEMBER-GUARD: Rule 3 fired, and nothing the language writes proves its answer
            bool rule3Local   = false;   // ... and the call goes through a local or parameter of the caller: the value held is no definition of the name
            bool rule3Foreign = false;   // ... and CPP-EXTQUAL-VETO (a) took the proof away: the call's qualifier is no name the tree defines
            if( !scipPinned && !canonical && !narrowed && it != byName.end() && !vetoFirstSite )
            {
                // memoized when the list asked about IS the byName entry (no per-call survivor list in play): same answer, asked once
                // EXTQUAL-FIX1: a member call's Rule 3 reads the includer-directory closure (rule3IncludeFile's includerDirOnly), and a
                // pick that lands on one preprocessor alternative of a free function the tree defines elsewhere decides nothing (rule3AltBody)
                const bool memberCall = isMemberCallRef( r );
                const auto rule3      = [ & ]( const rw::SmallVec<NodeId, 2>& ids, std::size_t minCands )
                {
                    const bool fired = ( &ids == &it->second && minCands == 2 ) ? ( memberCall ? rule3MemoMember : rule3Memo ).narrow( narrower, ids, r.fileId, rule3Out, memberCall )
                                                                                : narrower.rule3IncludeFile( ids, r.fileId, rule3Out, minCands, memberCall );
                    return fired && !( rule3AltAny && rule3PicksPreprocessorAlternative( ing, rule3AltBody, fileIncludes, r.fileId, rule3Out, ids ) );
                };
                if( rule3( *nameIds, localsYield ? 1u : 2u ) || ( localsYield && rule3( *baseIds, 2u ) ) )
                {
                    // an implicit receiver's bare call is the same question: the included file's definition must be one the
                    // language's lookup reaches (a free function, the class's own cone) — decided with the ladder's proof below
                    // ... unless the caller's file declared `using Q::name;` with Q foreign: then the bare call names Q's, never a member
                    const bool usingForeign = cppQualScopes.foreignByUsing( r );
                    const bool memberSide   = hedgeEligible && ( isMemberCallRef( r ) || langFacts( r.lang ).implicitReceiver ) && !usingForeign;
                    // RULE3-MEMBER-GUARD: where the language writes what a name is bound to, Rule 3 is no proof without that writing (langfacts.h
                    // rule3NameProof): the candidates it proves decide the call; with none the call takes the ladder's name-only path, hedged.
                    const Rule3NameProof nameProof = ( !memberSide && r.role == RefRole::Call && !scipPinned ) ? langFacts( r.lang ).rule3NameProof : Rule3NameProof::None;
                    // CPP-EXTQUAL-VETO (a): a qualifier the tree never defines (`absl::`, `fmt::` in a tree that reopens fmt only to
                    // specialize) makes Rule 3's included-file pick no proof: it is taken hedged, never bound unhedged (CppQualifierScopes)
                    const bool foreignQualifier = !memberSide && ( cppQualScopes.foreign( r ) || usingForeign );
                    rule3Foreign                = foreignQualifier;
                    const auto           nameProves = [ & ]( NodeId c )
                    {
                        switch( nameProof )
                        {
                            // a local or parameter of the caller hides any `use` of the name: the call holds whatever was assigned. Only where the extractor records locals: it
                            // records none for Rust, so there this reads false and a `let f = ..; f()` over `use a::f` stays proven (RUST-LOCALS card)
                            case Rule3NameProof::RustUse:      return !falseEdges.isLocalOfCaller( r ) && recvEv.types.rustRule3Proves( r, c, ownerIsClass( c ) );
                            // a local or parameter of the caller or a def enclosing it hides the module's import (u4: `from a import view` over `def deco(view)`);
                            // a def-scoped import of the name is that scope's binding, read like the file's. A star import proves only a candidate its chain reaches.
                            case Rule3NameProof::PythonImport:
                            {
                                if( localHidesImport( falseEdges.localEvidenceOfCaller( r ) ) )
                                {
                                    return false;
                                }
                                return externalVeto.importVerdict( r, r.calleeName ) != '\0' || pythonStarChainReaches( externalVeto.tables.pythonScopes.starTargets, r.fileId, ing.symbols[ c ].fileId );
                            }
                            case Rule3NameProof::None:         return true;
                        }
                        return true;
                    };
                    for( NodeId c : rule3Out )
                    {
                        if( langCompatible( symLang[ c ], r.lang ) )
                        {
                            if( memberSide )
                            {
                                memberRule3.push_back( c );
                            }
                            else if( !foreignQualifier && nameProves( c ) )
                            {
                                cand.push_back( c );
                            }
                            else
                            {
                                memberRule3.push_back( c );
                                rule3NoProof = true;
                            }
                        }
                    }
                    rule3NoProof = rule3NoProof && cand.empty();   // a proven candidate decides the call, and the unproven ones leave with Rule 3's other files
                    if( !rule3NoProof && !memberSide )
                    {
                        memberRule3.clear();
                    }
                    narrowed = !cand.empty();
                }
            }
            // ── Phase 5: the external-name veto — every evidence rule above has missed; refuse the spray when the
            // name or receiver is provably bound outside the tree (isExternalBound above). Role Call only: a Macro
            // site names an indexed #define, which IS in-repo evidence by construction.
            if( preludeSite || rustUseOutsideSite
                || ( !scipPinned && !canonical && !narrowed && r.role == RefRole::Call && r.qualifier.empty() && bindingTier.empty()
                     && it != byName.end() && externalVeto.isExternalBound( r ) ) )
            {
                disposition = vetoExternal( r );
                continue;
            }
            if( !scipPinned && !canonical && !narrowed )
            {
                // Honesty lever #2 — site A: the name has NO in-repo def at all. This is dominated by genuine
                // externals (stdlib / third-party), so it is NOT counted into `unresolved=N`: no cheap, sound gate
                // separates a missed-internal def from a real external here, and a gauge that flagged `printf` /
                // `std::vector` as "missed internal" would be silently WRONG — the exact failure this lever kills. The
                // high-signal cross-language miss is counted at the `cand.empty()` site below instead.
                // A4-R5: keep going when an FFI alias offers a cross-language target (cand stays empty → the
                // binding fallback is taken in the tier block below). Otherwise unresolved-but-external → drop.
                if( it == byName.end() )
                {
                    if( bindingTier.empty() )
                    {
                        disposition = CallDisposition::Undefined;
                        continue;
                    }
                }
                else if( cand.empty() && langCandMemoKeys( multiRoot, localsYield, *nameIds, *baseIds, it->second ) )
                {
                    candMemo = memoizedCandidates( r, *nameIds, *baseIds, cand );
                }
                else
                {
                    for( NodeId c : *nameIds )
                    {
                        if( langCompatible( symLang[ c ], r.lang ) && sameRoot( c, r.fileId ) )
                        {
                            cand.push_back( c ); // same lang, or ObjC↔C++ bridge; same ROOT (A10)
                        }
                    }
                    for( std::size_t i = 0; localsYield && cand.empty() && i < baseIds->size(); ++i )   // nothing reachable survived: the whole list
                    {
                        const NodeId c = ( *baseIds )[ i ];
                        if( langCompatible( symLang[ c ], r.lang ) && sameRoot( c, r.fileId ) )
                        {
                            cand.push_back( c );
                        }
                    }
                    // §3.1 cross-root EVIDENCE channel for a name with NO same-root def: admit another root's
                    // def ONLY when the caller's file has a path-resolved (transitive) include/import reaching
                    // that def's file — the SameInclude evidence tier, never a bare-name guess. (K≥2 mixed-root
                    // names take the Rule-3 path above instead; this covers the unique-cross-root case Rule 3's
                    // K≥2 gate cannot reach.) The tier ladder below still applies its unique-or-drop gate.
                    if( multiRoot && cand.empty() )
                    {
                        for( NodeId c : *baseIds )
                        {
                            if( !langCompatible( symLang[ c ], r.lang ) || sameRoot( c, r.fileId ) )
                            {
                                continue;
                            }
                            if( fileIncludes.contains( r.fileId, symFileId[c] ) )
                            {
                                cand.push_back( c );
                            }
                        }
                    }
                }
            }

            // ---- Ruby: the same cut over the assembled set, for the paths above that re-read the whole name list ----------
            if( const RubyCut cut = !scipPinned && !canonical && !cand.empty() && rubySelf != nullptr
                                        ? rubyClasses.reachableOnSide( rubyTop, *rubySelf, rubySide, cand, filtScratch )
                                        : RubyCut::Unchanged;
                cut != RubyCut::Unchanged )
            {
                candMemo = nullptr;   // cand is the side cut's list now, not the memoized one
                cand.swap( filtScratch );
                if( cut == RubyCut::Declined )
                {
                    recordDecline( r, cand, DeclinedSiteKind::RubySide );
                    disposition = CallDisposition::Declined;
                    continue;
                }
                if( cand.empty() )
                {
                    disposition = vetoExternal( r );
                    continue;
                }
            }

            // ---- lane receiver-fixes (TS-FIELD-SELF): `this.f.m()` on a field the class states as another type T never means the
            // caller's own-class `m` (ReceiverEvidence::foreignFieldOwner). The cut is over the assembled name set, so the ladder below
            // weighs what is left: before, the own definition was the one same-file candidate, bound by name, and a self-loop then
            // dropped the call without a trace. Nothing left: the callee T runs is not in the tree.
            if( !scipPinned && !canonical && !narrowed && !cand.empty() )
            {
                const NodeId own     = recvEv.foreignFieldOwner( r );
                const auto   ownsOne = [ & ]( NodeId c ) { return c < recvEv.ownerClass.size() && recvEv.ownerClass[ c ] == ing.symbols[ own ].name && recvEv.ownedBy( c, own ); };
                if( own != kNoNode && std::any_of( cand.begin(), cand.end(), ownsOne ) )
                {
                    candMemo = nullptr;   // cand is the cut list now, not the memoized one
                    std::erase_if( cand, ownsOne );
                    if( cand.empty() )
                    {
                        disposition = vetoExternal( r );
                        continue;
                    }
                }
            }

            // ---- namespace gate: drop any candidate whose KIND the reference's ROLE cannot mean --------------
            // Applied ONCE over the assembled candidate set rather than `&&`-ed into each of the six admission
            // sites above: it is a stable in-place filter that preserves candidate order and can only remove, so
            // one pass here is equivalent to six copies and leaves one seam to reason about. It is a PROVABLE
            // NO-OP on this loop today — the loop admits only Call (un-narrowed by doctrine) and Macro (already
            // uniquely a macro by construction); see namespaceCompatible's comment for the derivation and
            // test/nsfiltercheck.sh for the gate that keeps it that way. It is here because it is the seam a
            // future round would edit, and a silent edit is the failure mode the gate exists to catch.
            if( !cand.empty() && !macroBound && !( candMemo != nullptr && ( candMemo->nsPassRoles >> static_cast<std::uint32_t>( r.role ) & 1u ) != 0 ) )
            {
                std::size_t keepCount = 0;
                for( std::size_t ci = 0; ci < cand.size(); ++ci )
                {
                    if( siteNamespaceCompatible( r.role, r.lang, symKind[ cand[ci] ] ) )
                    {
                        cand[ keepCount++ ] = cand[ci];
                    }
                }
                cand.resize( keepCount );
            }

            // ---- JVM own-language-first — see keepOwnJvmLanguageCandidates (no-op unless a Java/Kotlin set holds both) --
            if( !scipPinned )
            {
                keepOwnJvmLanguageCandidates( ing, r, cand );
            }

            // ---- H4 W3: RUST qualified-call scope guard — see keepRustQualifiedCandidates ------------------
            // RULE3-MEMBER-GUARD: an unproven Rule 3 answer on a qualified call. A qualifier that provably leaves the tree (`oneshot::channel()`, `String::new()`)
            // reads as outside it, counted external=; any other keeps its hedge, since the scope guard below reads type scopes and cannot place a re-exported
            // module item or a trait's method (`gpui::black()`, `AgentSettings::override_global()`).
            bool rule3QualifiedHedge = false;
            if( rule3NoProof && !r.qualifier.empty() )
            {
                // the path as written from its root (`crate::far::helper`, never `far::helper`): a module named by a longer path is no unknown root.
                // A call CPP-EXTQUAL-VETO (a) sent here has a foreign C++ qualifier, and the hedge is its whole answer.
                if( !rule3Foreign )
                {
                    std::string path = std::string( rustWrittenQualifierOf( r ) ) + "::" + r.calleeName;
                    if( recvEv.types.rustPathProvablyOutside( r.fileId, r.startByte, path ) && !recvEv.types.rustRootNamesTreePackage( r.fileId, r.startByte, path ) )
                    {
                        disposition = vetoExternal( r );
                        continue;
                    }
                }
                rule3QualifiedHedge = true;
                keepRustTraitImplementors( chaCones, ing, r, cand, memberRule3 );
            }
            const bool alreadyPinned = scipPinned || canonical || narrowed || rule3QualifiedHedge;
            if( !keepRustQualifiedCandidates( recvEv.types, chaCones, r, alreadyPinned, cand ) && bindingTier.empty() )
            {
                disposition = CallDisposition::QualifiedExternal;                   // qualified-external → no edge
                // CALLEE-GAP: a path the layout cannot place outside the tree (an in-tree module or package whose `pub use` re-export
                // the guard does not read: zed's `language_model::read_credentials`) is an in-tree call with no edge — the callees
                // answer's <unres> line names it. `HashSet::new()` through `use std::…`, `env_logger::try_init()` stay unrecorded.
                if( !recvEv.types.rustPathProvablyOutside( r.fileId, r.startByte, std::string( rustWrittenQualifierOf( r ) ) + "::" + r.calleeName ) )
                {
                    out.unresolvedSites.emplace_back( r.fromSymbol, std::uint32_t( siteIndex ) );
                }
                continue;
            }

            // ---- std::-qualified C++ call scope guard — see keepStdQualifiedCandidates -------------------------
            if( !keepStdQualifiedCandidates( ing, r, cand ) )
            {
                disposition = vetoExternal( r );                                    // nothing inside std answers → external=, counted External
                continue;
            }
            if( candMemo != nullptr && cand.size() != candMemo->ids.size() )
            {
                candMemo = nullptr;   // a gate or guard above removed a candidate: cand is no longer the memoized list
            }

            // ---- FE-B: PROVEN or NAME-ONLY (receiverevidence.h, point 2). A call no rule above answered binds by name; the
            // candidates the language's own lookup proves are its answer (the rest never were candidates of that lookup), and
            // with none proven the call is NAME-ONLY: the tier below keeps every same-file and same-directory candidate (and a
            // member call's included-file ones) instead of one locality pick, each edge marked via="name" — D1 holds a single
            // candidate to the same rule, because one candidate is not evidence.
            bool nameOnly = rustPathHedge;   // RUST-PATH-OWNER: a hedged path call lists every candidate (the tier below)
            bool nameOnlyAnyFile = false, nameOnlyAnyDir = false;   // which rung the classic ladder would have stopped at (rank weight)
            // TRIAL (#373): the candidates Ruby's own lookup PROVES are the call's answer, like any other proof
            if( hedgeEligible && !narrowed && rubySelf != nullptr && !cand.empty() )
            {
                provedScratch.clear();
                for( NodeId c : cand )
                {
                    if( rubyTop.proves( *rubySelf, c ) )
                    {
                        provedScratch.push_back( c );
                    }
                }
                if( !provedScratch.empty() )
                {
                    cand.swap( provedScratch );
                    languageLookupProved = true;
                }
            }
            if( rule3NoProof && !narrowed && !languageLookupProved )
            {
                rule3Local = r.qualifier.empty() && falseEdges.isLocalOfCaller( r );
                nameOnly = !cand.empty() || !memberRule3.empty();
                if( cand.empty() )
                {
                    cand = memberRule3;   // the whole-name path above filtered them out: Rule 3's own file still answers, hedged
                    candMemo = nullptr;
                }
            }
            if( hedgeEligible && !rule3NoProof && !narrowed && !languageLookupProved && !cand.empty() && r.lang != Lang::Elixir )
            {
                PROFILE_SCOPE_DESCRIBE( "buildGraph/3a: hedge ladder (ladderProves over one call's candidates)" );
                provedScratch.clear();
                LadderRefFacts ladderFacts( r );   // the call's own facts, read once for all its candidates
                ++ladderSites;
                const std::size_t ladderCandsBefore = ladderCands;
                if( !memberRule3.empty() && !isMemberCallRef( r ) )
                {
                    // an implicit receiver's Rule 3 answer, kept where the lookup proves it — Rule 3's own decision, as before
                    narrower.coneUnbound = false;
                    for( NodeId c : memberRule3 )
                    {
                        if( ladderProves( ladderFacts, c ) )
                        {
                            provedScratch.push_back( c );
                        }
                    }
                    narrower.dropProvedIfUnbound( provedScratch );   // CPP-BASE-BY-NAME: a candidate behind a base nothing could bind
                    if( !provedScratch.empty() )
                    {
                        cand.swap( provedScratch );
                        candMemo = nullptr;   // cand is Rule 3's proven list now, not the memoized one: the ladder may not read it as that file-sorted run
                        narrowed = true;
                    }
                }
                if( !narrowed )
                {
                    provedScratch.clear();
                    narrower.coneUnbound = false;
                    ladderProvedOf( ladderFacts, cand, candMemo, provedScratch );
                    narrower.dropProvedIfUnbound( provedScratch );   // CPP-BASE-BY-NAME: the call may mean the member behind the unbound base — every candidate stays, hedged
                    if( provedScratch.empty() )
                    {
                        nameOnly = true;
                    }
                    else if( provedScratch.size() < cand.size() )
                    {
                        cand.swap( provedScratch );
                    }
                    // CPP-FREE-VS-MEMBER: of several free functions, the ones the caller's translation unit declares. provedScratch holds
                    // the whole proven list here, swapped or not; empty (a name-only call: nameOnly enters this block false) it cuts nothing
                    freeDeclReach.keepDeclared( freeDeclLookup, r, provedScratch, cand, ownerIsClassFn, declaredScratch );
                }
                noteLadderCost( r, ladderCandsBefore );
                // a name-only MEMBER call never reaches a free function where the language has no way to (Python, Go, C++,
                // Rust, Ruby, Java, C#, Swift: a function is reached through a member only as a method, or through a module
                // alias, which proves itself above) — JS/TS object properties, Kotlin extensions and C function-pointer fields
                // can hold one, so those keep it. Nothing left: no in-repo definition can answer the call (external=).
                if( nameOnly && isMemberCallRef( r ) && langFacts( r.lang ).memberNeverReachesFreeFunction )
                {
                    if( modAttrUnproven )
                    {
                        modAttrNamesakes.assign( cand.begin(), cand.end() );   // the module attribute's namesakes, kept for the decline below
                    }
                    // GO-KIND-VETO: nor, in Go, a TYPE. A selector reaches a type only as `pkg.T( v )` (a conversion through a module alias, proven
                    // above); `local.Type()` is a method of the local's type or a func-typed field, never a conversion to an in-tree `type Type`
                    const bool goTypes      = std::ranges::find( kSelectorTypeOnlyByModule, r.lang ) != kSelectorTypeOnlyByModule.end();
                    const auto unreachable = [ & ]( NodeId c )
                    {
                        const SymKind k = ing.symbols[ c ].kind;
                        return ownerIsClass( c ).empty() && !swiftExtensionMember( c )
                            && ( k == SymKind::Function || ( goTypes && namespaceCompatible( RefRole::Type, k ) ) );
                    };
                    std::erase_if( cand, unreachable );
                    std::erase_if( memberRule3, unreachable );
                    if( cand.empty() && modAttrUnproven && !modAttrNamesakes.empty() )
                    {
                        // PY-MOD-CALL-SITES: `y.f()` through a from-imported submodule y is a module attribute, which a free function
                        // can be: not provably outside the tree, only unproven, so it is declined and counted (declined=)
                        recordDecline( r, std::span<const NodeId>( modAttrNamesakes.data(), modAttrNamesakes.size() ), DeclinedSiteKind::Ladder );
                        disposition = CallDisposition::Declined;
                        continue;
                    }
                    if( cand.empty() )
                    {
                        disposition = vetoExternal( r );
                        continue;
                    }
                }
            }
            // StdMemberGate: a NAME-ONLY member call named in its language's standard-member row — its flat table index, else
            // kNotStd — and what its receiver's written types say (stdReceiverOf). Decided once here: the ladder's own
            // tier-3 decline and the post-filter below both read them.
            const std::uint16_t    stdIndex    = nameOnly ? StdMemberGate::tableIndexOf( r ) : StdMemberGate::kNotStd;
            stdRecv.clear();
            if( stdIndex != StdMemberGate::kNotStd )
            {
                stdReceiverOf( r, stdRecv );
            }
            // std-namesake (StdWrittenReceiverRule): a name-only member call on a receiver WRITTEN as a standard type that no
            // candidate may run is the standard library's own member — external, not declined
            if( stdWritten.runsOnlyStd( r, nameOnly, stdIndex != StdMemberGate::kNotStd, cand, memberRule3 ) )
            {
                disposition = vetoExternal( r );
                continue;
            }
            // ---- tier ladder (the name-based fallback) — SKIPPED when SCIP pinned this site, and for Rule 2's class-identity CLAIM (a type fact, not a locality guess)
            const bool identityClaim = narrowed && narrower.identityClaimFor( r );
            if( !scipPinned && ( r.lang == Lang::Elixir || identityClaim || methodSetAll ) ) { tier = cand; }
            if( !scipPinned && r.lang != Lang::Elixir && !identityClaim && !methodSetAll )
            {
                if( cand.empty() )
                {
                    // A4-R5: no compatible LOCAL def resolved. If an FFI alias offered a cross-language target, take
                    // it now (pinned like SCIP, low confidence, provenance-tagged below). This is the ONLY place a
                    // Python↔C++ / ctypes edge is admitted, and only because the same-language ladder produced nothing.
                    if( !bindingTier.empty() ) { tier = bindingTier; bindingPinned = true; tierConf = bindingLowConf ? 0.1f : 0.2f; }
                    else
                    {
                        // Honesty lever #2 (the HIGH-signal unresolved bucket): reaching here with an empty candidate set
                        // means canonical/Rule-1/2/3 all found nothing AND the name-based fallback (above) ran. Since site A
                        // (`it == byName.end()`) already `continue`d, `it != byName.end()` here is guaranteed: the name IS
                        // defined in-repo, but EVERY def was filtered by langCompatible — a same-name def in another
                        // language. That is a call the tool would otherwise SILENTLY drop as "external" while a plausibly-
                        // internal (cross-language-filtered / mis-classified) def exists. Count it so `unresolved=N` sees
                        // it. The guard is defensive/self-documenting (it is invariant-true at this site).
                        disposition = CallDisposition::Undefined;   // `it == end` cannot reach here (site A continued); named anyway
                        if( it != byName.end() )
                        {
                            // multi-root: the per-root semantics of this gauge is "defined in THIS root but
                            // lang-filtered". A name whose defs all live in OTHER roots (no evidence) is an
                            // external for this root — counting it would RAISE unresolved vs the solo runs.
                            bool anySameRootDef = !multiRoot;
                            if( multiRoot )
                            {
                                for( NodeId c : it->second )
                                {
                                    if( sameRoot( c, r.fileId ) ) { anySameRootDef = true; break; }
                                }
                            }
                            if( anySameRootDef )
                            {
                                ++out.unresolvedOut[r.fromSymbol];
                                disposition = CallDisposition::Unresolved;
                            }
                            else
                            {
                                disposition = CallDisposition::OtherRoot;
                            }
                        }
                        continue;
                    }
                }
                else if( nameOnly )
                {
                    // FE-B: every local candidate, hedged — the same file, the same directory, a member call's included file
                    bool anyFile = false, anyDir = false;
                    const std::uint32_t rdir = fileDir[ r.fileId ];
                    for( NodeId c : cand )
                    {
                        const bool file = ing.symbols[ c ].fileId == r.fileId;
                        const bool dir  = fileDir[ ing.symbols[ c ].fileId ] == rdir;
                        const bool rule3File = std::find( memberRule3.begin(), memberRule3.end(), c ) != memberRule3.end();
                        // RULE3-MEMBER-GUARD: a call no written binding reaches names this file's own definition or Rule 3's file (hedged), never a directory
                        // namesake; through a local or parameter Rule 3's file is no better a guess than the namesakes, so there only this file's own stay.
                        // A hedged Rust path call (RUST-PATH-OWNER) keeps every candidate: each is a member of a type the path's name may mean
                        if( rule3NoProof ? ( file || ( rule3File && !rule3Local ) ) : ( file || dir || rule3File || rustPathHedge ) )
                        {
                            tier.push_back( c );
                            anyFile = anyFile || file;
                            anyDir  = anyDir || dir;
                        }
                    }
                    for( NodeId c : memberRule3 )   // the included file's candidates, even where reachableByName set them aside
                    {
                        if( !rule3Local && std::find( tier.begin(), tier.end(), c ) == tier.end() )
                        {
                            tier.push_back( c );
                        }
                    }
                    tierConf        = anyFile ? 1.0f : anyDir ? 0.5f : 0.2f;
                    nameOnlyAnyFile = anyFile;
                    nameOnlyAnyDir  = anyDir;
                    if( tier.empty() )
                    {
                        if( cand.size() == 1 && !localsYield && !rule3Local )
                        {
                            tier = cand;   // a unique global, hedged
                        }
                        else
                        {
                            recordDecline( r, stdWritten.declineList( cand ), DeclinedSiteKind::Ladder );
                            if( stdIndex != StdMemberGate::kNotStd && !stdReceiverKeeps( stdRecv, r.fromSymbol, cand ) )
                            {
                                out.stdMemberDeclines.emplace_back( r.fromSymbol, stdIndex );   // the <stdm> line names it too
                            }
                            disposition = CallDisposition::Declined;
                            continue;
                        }
                    }
                }
                else if( overloadSetPinned && cand.size() > 1 )
                {
                    // RENAMED-IMPORT-PIN (#487): the import named the whole overload set (renamedImportPin), so where the caller sits
                    // decides none of it: the same-file and same-directory tiers below would keep only the nearer overloads.
                    const std::uint32_t rdir    = fileDir[ r.fileId ];
                    const bool          anyFile = std::ranges::any_of( cand, [ & ]( NodeId c ) { return symFileId[ c ] == r.fileId; } );
                    const bool          anyDir  = std::ranges::any_of( cand, [ & ]( NodeId c ) { return fileDir[ symFileId[ c ] ] == rdir; } );
                    tier     = cand;
                    tierConf = anyFile ? 1.0f : anyDir ? 0.5f : 0.2f;
                }
                else
                {
                    if( candMemo != nullptr && candMemo->sortedByFile )
                    {
                        // the memoized list is file-sorted, so this file's candidates are one run, in list order
                        const auto fileLess = [ & ]( NodeId c, std::uint32_t fileId ) noexcept { return symFileId[ c ] < fileId; };
                        const auto lessFile = [ & ]( std::uint32_t fileId, NodeId c ) noexcept { return fileId < symFileId[ c ]; };
                        const auto runBegin = rw::sortutil::lowerBound( cand.begin(), cand.end(), r.fileId, fileLess );
                        const auto runEnd   = rw::sortutil::upperBound( runBegin, cand.end(), r.fileId, lessFile );
                        tier.insert( tier.end(), runBegin, runEnd );
                    }
                    else
                    {
                        for( NodeId c : cand )
                        {
                            if( symFileId[ c ] == r.fileId )
                            {
                                tier.push_back( c ); // tier 1: same file
                            }
                        }
                    }
                if( tier.empty() )                                     // tier 2: same directory
                {
                    tierConf = 0.5f;
                    const std::uint32_t rdir = fileDir[ r.fileId ];
                    for( NodeId c : cand )
                    {
                        if( fileDir[ symFileId[ c ] ] == rdir )
                        {
                            tier.push_back( c );
                        }
                    }
                }
                if( tier.empty() )                                     // tier 3: a UNIQUE global, else DROP
                {
                    // A Rule-1 narrowed call is already pinned to ONE scope (callerScope::name) — it is resolved, not a
                    // global guess, so it must produce an edge even when the class's method lives cross-dir and is
                    // overloaded (cand.size()>1). Without this, the tier-3 uniqueness gate would silently DROP a
                    // correctly-narrowed edge — a regression. Bare-name (non-narrowed) calls keep the strict name-based-fallback gate.
                    //
                    // H4 V3 M-3: `canonical` belongs in the same rescue, for the same reason — see the note above
                    // buildGraph ("the tier-3 canonical rescue").
                    // A lone survivor is a unique global only when the NAME is: a function-local def set aside by
                    // reachableByName still shares it, so that call declines like any other shared name (a bare `render()`
                    // of a destructured import must not fall to the one class method left once the closures step aside).
                    if( ( cand.size() == 1 && !localsYield ) || narrowed || canonical ) { tier = cand; tierConf = 0.2f; }
                    else
                    {
                        // DECLINED. Still no edge and still no guess — that precision rule is the ladder's point. What is gone is the silence: the decline counts on the
                        // caller (declinedOut → the header's declined=, the callees answer's declined_calls=) and records the candidate list it could equally have meant
                        // (internDeclinedList → the callers and impact answers' declined_calls=), so a count="0" there says a call was declined. test/declinecheck.sh (A), (B).
                        recordDecline( r, cand, DeclinedSiteKind::Ladder );
                        disposition = CallDisposition::Declined;
                        continue;
                    }
                }
                }
            }
            if( tier.empty() )
            {
                disposition = CallDisposition::Self;   // a covered-but-empty SCIP site (all self/out-of-range) yields no edge
                continue;
            }

            // ── B2.1 CHA-lite + B2.2 arity filter — two SOUND, deterministic prunes of a STILL-ambiguous tier, run
            // BEFORE the locality tie-break. Both only ever DROP candidates the true target is provably not among,
            // and both DEGRADE (leave the tier untouched) rather than empty it — so a wrong narrow is impossible.
            // Never on a SCIP-/binding-pinned site (already precise). ---------------------------------------------
            if( !scipPinned && !bindingPinned )
            {
                // B2.1 CHA-lite: when the receiver STATIC type is known (this/self ⇒ enclosing class; a named var ⇒
                // its single in-scope type binding) and the tier is still ambiguous, keep only candidates whose
                // enclosing class is in the receiver type's inheritance CONE — {type} ∪ transitive ancestors ∪
                // transitive descendants. A virtual call on static type T can only dispatch to T, a subtype (an
                // override), or the definition T inherits from an ancestor — so the cone NEVER excludes the true
                // target; it drops only same-name methods of UNRELATED classes. Empty intersection ⇒ degrade.
                if( tier.size() > 1 && !identityClaim )   // a class-identity claim is type-verified; the cone cannot name `TBase<T, true>`
                {
                    const std::string_view recvType = narrower.receiverStaticType( r, callerSelfScope( ing, r ) );
                    if( !recvType.empty() )
                    {
                        // The strict cone = {recvType} ∪ ANCESTORS ∪ DESCENDANTS, two fully-independent directional
                        // walks each seeded ONLY at recvType (never chaDown out of an ancestor, so a sibling's method —
                        // which a T can never BE — is excluded while a true target never is). Computed once per receiver
                        // type by ChaConeMemo (its header carries the measurement that moved it out of this loop) and
                        // answered here by membership: keep only candidates whose enclosing class name is in the cone (a
                        // scope-less free function is not a member-call target ⇒ correctly excluded). Degrade if empty.
                        const ChaConeMemo::Cone cone = chaCones.coneFor( recvType );
                        filtScratch.clear();
                        for( NodeId c : tier )
                        {
                            if( chaCones.contains( cone, recvType, ing.symbols[ c ].scope ) )
                            {
                                filtScratch.push_back( c );
                            }
                        }
                        if( !filtScratch.empty() && filtScratch.size() < tier.size() )
                        {
                            tier.swap( filtScratch );
                            censusCone = true;
                        }
                    }
                }

                // B2.2 arity filter: when the call site has a reliably-counted positional-argument list, drop any
                // same-name candidate that provably cannot accept that many args — a provably-wrong overload — in
                // either direction:
                //   * TOO MANY: `argCount > params` on a FIXED, call-comparable arity (arityExact). No default can
                //     rescue a call with more args than the def declares, so this is sound in every language. A
                //     variadic / default-argument / implicit-self candidate (arityExact==0) is never dropped this way.
                //   * TOO FEW: `argCount < paramsMinOf[c]` — the fewest arguments the candidate can take, the minimum
                //     over its definition AND every declaration of it (paramsMinAcrossDeclarations: a C++ default
                //     written only on the header PROTOTYPE still makes the shorter call legal and keeps the def).
                //     paramsMin is 0 — no lower bound — for a variadic, implicit-self, receiver-parameter or
                //     decorated def and for every language without a kParamMinLangs row (JavaScript, where a call
                //     may pass fewer arguments; Kotlin; …), so those are never dropped for too few arguments.
                //     Residual floors (disclosed, not handled): a C/C++ argument that is a macro expanding to several
                //     arguments (`f( PAIR )`) is counted as one, so it reads as a shorter call than it is; and a default
                //     written only on a declaration ripwire does not index (a `.inl`/`.ipp` header, a header outside the
                //     tree) is invisible, so the definition is judged on its own minimum.
                // Strictly conservative otherwise: no candidate is filtered when the call-site count is unknown, and
                // each stage degrades (leaves the tier untouched) rather than empty it. The stages run IN ORDER — too
                // many first, exactly as before the minimum existed, then too few on what survives — so a tier that the
                // too-few stage would empty keeps the too-many stage's result: a candidate dropped for too many
                // arguments never comes back (one combined pass restored the whole tier and re-added it).
                if( r.argCountKnown && tier.size() > 1 )
                {
                    for( const bool fewStage : { false, true } )
                    {
                        filtScratch.clear();
                        for( NodeId c : tier )
                        {
                            const Symbol& cs = ing.symbols[ c ];
                            const bool provablyWrong = fewStage ? r.argCount < paramsMinOf[ c ]
                                                                : ( cs.arityExact != 0 ) && ( r.argCount > cs.params );
                            if( !provablyWrong )
                            {
                                filtScratch.push_back( c );
                            }
                        }
                        if( !filtScratch.empty() && filtScratch.size() < tier.size() )
                        {
                            tier.swap( filtScratch );
                            censusArity = true;
                        }
                    }
                }

                // B2.3 argument-type pick (argtypepick.h, test/aritycheck.sh section 3d): a C++ tier still holding one class's
                // same-arity overloads binds the ONE overload every bare-identifier argument reaches by the identity conversion
                // (its declared type, nothing added) — the overload C++ itself selects. Any doubt leaves the tier whole (the split
                // stands; so does a NAME-ONLY site, whose candidates no lookup tied to the receiver). Counted in the census as an
                // arity-stage narrow: both stages read the call's argument list.
                if( const NodeId picked = argTypePick.pick( r, tier, !nameOnly ); picked != kNoNode )
                {
                    tier.assign( 1, picked );
                    censusArity = true;
                }
            }
            censusPreS6c = tier.size();   // the tier width the locality tie-break is handed (census only)

            // S6-C locality tie-break: a still-ambiguous call (>1 candidate left in the tier) prefers the candidate(s)
            // whose canonical id shares the LONGEST whole-SEGMENT prefix with the CALLER's canonical id — same file >
            // same class/scope > same dir. `sharedLocality` compares on the `/`/`::` SEGMENTS (NOT raw bytes), so a
            // partial overlap *inside* a scope component (`Xenon` caller vs unrelated class `Xtra`) counts as ZERO and
            // can NOT manufacture a win (adversarial HIGH-1). This only re-WEIGHTS among already-resolved, tier-survivor
            // candidates (it never adds one the name-based-fallback ladder didn't reach, and never empties the tier), so it stays
            // conservative and deterministic. Skipped when the caller has no canonical scope (callerCanon == bare name)
            // — no locality to compare — leaving the honest split intact. When every survivor ties at the same locality
            // (e.g. all share only the path, none the scope), NO candidate is strictly more local → the tier is left
            // FULL → the call stays correctly ambiguous below.
            // A depth-2 chained-receiver call takes NO locality tie-break: the explicit receiver redirects the
            // call AWAY from the enclosing scope, so the caller's own class winning the scope-segment credit is
            // anti-evidence — it re-mints exactly the wrong pin Rule 1's bareCish guard stopped making when the
            // receiver capture widened (the sixth `recv`-ignorant site, found RED by chainguardcheck arm (a):
            // `this->m_pool.run()` pinned to App::run through THIS block after Rule 1 refused). The honest split
            // stands instead. `this->` keeps the tie-break (it IS the enclosing class); a NamedVar: resolve.h receiverLocalityCap.
            // Phase 5: a `super()` receiver is excluded for the same reason — the enclosing class winning the scope
            // credit is exactly the class `super()` skips; a multi-base tie stays an honest split.
            // Issue #74: a proven `Type::method` receiver is excluded on the same ground — the type receiver
            // names the target outright, so the caller's own scope is anti-evidence. Two same-named classes both
            // declaring the member is a genuine split (the shape Rule 2c also keeps whole), not a locality race.
            // A Swift extension member's scope names its type while a member of that type's body keeps none (its owner is its container),
            // so the shared-scope credit would rank an extension overload above the body member `self.run(a:)` means: such a caller, the
            // only Swift caller with a scope, keeps the tie as before it had one (audit S1).
            if( !scipPinned && !bindingPinned && !overloadSetPinned && r.lang != Lang::Elixir && tier.size() > 1 && !ing.symbols[ r.fromSymbol ].scope.empty()
             && !swiftExtensionMember( r.fromSymbol )
             && r.recv != RecvKind::FieldOfThis && r.recv != RecvKind::FieldOfVar && r.recv != RecvKind::SuperObj && !identityClaim
             && !methodSetAll   // GO-DISPATCH: every implementor runs for some receiver, the caller's neighbour no likelier than another
             && !isJsTsLitRecv( r.recv ) && r.recv != RecvKind::JavaTypeCandidate && !nameOnly   // FE-B: a name-only call keeps every candidate
             && rustPath != ReceiverEvidence::PathOwners::Split   // RUST-PATH-OWNER: same-named types the path cannot tell apart are a genuine split (#74)
             && !templateFamily )   // QUAL-NS-CALL-BIND F4: which member of a template family a dependent `Traits<T>::f()` reaches is T's to say, not locality's
            {
                const std::string& callerCanon = g.localityKeyAt( r.fromSymbol );   // == canonId here (the caller is scoped)
                const std::size_t localityCap = receiverLocalityCap( r, receiverTypeNarrowed, ing.files[ ing.symbols[ r.fromSymbol ].fileId ] );
                // memoize each survivor's shared-locality ONCE (was computed twice: once for bestShare, once inside the
                // stable_partition predicate). locShare[i] parallels tier[i]; the compaction below reads the memo.
                locShare.clear();
                std::size_t bestShare = 0;
                for( NodeId c : tier )
                {
                    // The caller's OWN def scores a full match against itself (its localityKey IS callerCanon) and
                    // would win alone — and emission then drops it as a self-loop, leaving NOTHING. Ruby found it
                    // (test/rubyscopecheck.sh, facade arm): `def publish_event; notifier.publish_event(e); end`
                    // lost every real target the moment Ruby defs gained a scope. Score it ZERO so it can never be
                    // the strict winner; the survivors decide.
                    //
                    // NOT Ruby-specific, and measured that way: the same shape in Python went 0 edges → an honest
                    // 2-way split (test/lpincheck.sh arm (I), which is the language-agnostic pin — revert this
                    // line and that arm goes red before any Ruby gate does). Across eight Ruby-FREE corpora the
                    // line is provably edge-ADDITIVE — 0 edges lost, symbols/unresolved/external unchanged, edges
                    // +0.03%..+0.4% and locality_pinned up (rocksdb 141→587, cpython 556→709). The numbers and the
                    // method are in CHANGELOG.md's entry for this change.
                    //
                    // STATED FLOOR, deliberately NOT closed here (test/lpincheck.sh arm (I) pins it so it stays a
                    // decision): this fixes the tie-break only. One layer UP, tier 1 admits SAME-FILE candidates
                    // and stops if any exist — so when the caller is the ONLY same-file candidate, tier 1 selects
                    // it alone, the ladder never widens to tier 2, and emission still drops the self-loop to
                    // nothing (`def prerelease=; set.prerelease = v; end` in one file, the real `prerelease=` in
                    // another — rubygems' composed_set.rb). Widening tier 1 past the caller would invent a
                    // cross-file edge the SAME-FILE tier already outranked, and `other.each` on a second instance
                    // of the caller's own class is a genuine self-loop, so the honest nothing stands.
                    // FE-B narrows that floor to calls WITH receiver evidence: a NAME-ONLY call never reaches this
                    // block (its tier keeps every same-file and same-directory candidate, receiverevidence.h), so
                    // there the cross-file candidate IS listed — hedged via="name", never as a confident edge.
                    const std::size_t sh = ( c == r.fromSymbol ) ? 0 : localityRank( callerCanon, g.localityKeyAt( c ), ( r.recv == RecvKind::None && r.qualifier.empty() ) || r.recv == RecvKind::ThisObj, localityCap );   // path-scoped even for a free function
                    locShare.push_back( sh );
                    if( sh > bestShare )
                    {
                        bestShare = sh;
                    }
                }
                if( bestShare > 0 )                                // keep only the maximal-locality candidates (id order preserved)
                {
                    // stable in-place keep of the maximal-locality survivors — identical result to the old
                    // stable_partition(winner) + erase(mid,end): the winners stay in their original relative order and the
                    // strictly-less-local ones are dropped. The `kept != 0 && kept != tier.size()` guard reproduces the old
                    // `mid != begin && mid != end` (a full tie — every survivor maximal — leaves the tier untouched).
                    std::size_t kept = 0;
                    for( std::size_t sh : locShare )
                    {
                        if( sh == bestShare )
                        {
                            ++kept;
                        }
                    }
                    if( kept != 0 && kept != tier.size() )
                    {
                        std::size_t w = 0;
                        for( std::size_t i = 0; i < tier.size(); ++i )
                        {
                            if( locShare[i] == bestShare )
                            {
                                tier[w++] = tier[i];
                            }
                        }
                        tier.resize( w );
                        censusLocality = true;   // S6-C committed on this site (census only)
                    }
                }
            }

            // ---- the builtin-method name gate's POST-FILTER (BuiltinMethodGate) — it only ever removes an edge ------------
            // The ladder above decided exactly as it does for every other call. When the gate admits at least one of its
            // non-self targets the decision stands untouched (a split stays a split); when it admits none, the call loses its
            // edge: DECLINED when some target was refused only for want of evidence (those are what it could have meant),
            // EXTERNAL when every target is one the call provably cannot reach. A self-only tier is left to the Self exit.
            if( builtinGated && !bindingPinned && !identityClaim )
            {
                gateRefused.clear();
                bool anyReal     = false;
                bool anyAdmitted = false;
                for( const NodeId c : tier )
                {
                    if( c == r.fromSymbol )
                    {
                        continue;
                    }
                    anyReal = true;
                    const BuiltinMethodGate::Verdict v = builtinGate.judge( r, c, chaCones );
                    if( v == BuiltinMethodGate::Verdict::Admit )
                    {
                        anyAdmitted = true;
                        break;
                    }
                    if( v == BuiltinMethodGate::Verdict::NoEvidence )
                    {
                        gateRefused.push_back( c );
                    }
                }
                if( anyReal && anyAdmitted && nameOnly && BuiltinMethodGate::builtinNamed( r ) )
                {
                    // FE-B: a name-only call's tier is WIDER than the ladder's pick (every same-file and same-directory candidate),
                    // so "the decision stands" would hand a builtin-named call every class's method in reach. A CLASS-owned
                    // target still needs the gate's evidence; a module or object-literal member (no class to look for) stays.
                    // Not for a name only a framework row holds (FRAMEWORK ROWS): its evidenced arm is as often the file's own
                    // class beside a receiver of the framework's type (`column.name` in a file naming Migration bound
                    // Migration#name, 4 of 5 sampled on ActiveRecord's own tree), so that split stays a split, as floor (3) keeps one.
                    std::erase_if( tier, [ & ]( NodeId c )
                    {
                        if( c == r.fromSymbol )
                        {
                            return false;
                        }
                        const std::uint32_t owner = builtinGate.ownerOf( c );
                        return owner != BuiltinMethodGate::kNoClass && owner != BuiltinMethodGate::kNested
                            && builtinGate.judge( r, c, chaCones ) != BuiltinMethodGate::Verdict::Admit;
                    } );
                }
                if( anyReal && !anyAdmitted )
                {
                    if( gateRefused.empty() )
                    {
                        disposition = vetoExternal( r );   // every target is one this call cannot reach: not a decline of any of them
                        continue;
                    }
                    std::sort( gateRefused.begin(), gateRefused.end() );   // one sequence per set, as internDeclinedList keys it
                    ++out.gateDeclinedCalls;
                    recordDecline( r, gateRefused, DeclinedSiteKind::Builtin );
                    out.gateDeclinedTargets.insert( out.gateDeclinedTargets.end(), gateRefused.begin(), gateRefused.end() );   // set at the merge
                    disposition = CallDisposition::Declined;
                    continue;
                }
            }

            // ---- the standard-member gate (StdMemberGate above) — it only ever removes an edge -----------------------------
            // The ladder decided this name-only call as it decides every other; when the name is a standard container or string
            // member and no written non-std type of the receiver reaches them, the in-tree definitions it reached by NAME are declined
            // instead of bound: the standard library's own member is the call's other candidate. A self-only tier is left to the
            // Self exit, exactly as the builtin-method gate leaves it.
            if( stdIndex != StdMemberGate::kNotStd && !bindingPinned && !identityClaim && !stdReceiverKeeps( stdRecv, r.fromSymbol, tier ) )
            {
                ASSUME( stdIndex < kStdMemberRowStart[ kLangCount ], "tableIndexOf returns a flat table index or kNotStd" );
                gateRefused.clear();
                for( const NodeId c : tier )
                {
                    if( c != r.fromSymbol )
                    {
                        gateRefused.push_back( c );   // what the edge loop below would bind: what the call could have meant
                    }
                }
                std::size_t byName = 0;   // the name's in-tree candidates the ladder chose among (cand and the included file's), the caller excluded
                for( const NodeId c : cand )
                {
                    byName += ( c != r.fromSymbol ) ? 1u : 0u;
                }
                for( const NodeId c : memberRule3 )
                {
                    byName += ( c != r.fromSymbol && std::find( cand.begin(), cand.end(), c ) == cand.end() ) ? 1u : 0u;
                }
                if( !gateRefused.empty() && byName >= StdMemberGate::kMinInTreeCandidates )
                {
                    std::sort( gateRefused.begin(), gateRefused.end() );   // one sequence per set, as internDeclinedList keys it
                    ++out.stdMemberDeclinedCalls;
                    recordDecline( r, gateRefused, DeclinedSiteKind::Std );
                    out.gateDeclinedTargets.insert( out.gateDeclinedTargets.end(), gateRefused.begin(), gateRefused.end() );   // a definition a declined call could have meant is not dead
                    out.stdMemberDeclines.emplace_back( r.fromSymbol, stdIndex );
                    disposition = CallDisposition::Declined;
                    continue;
                }
            }

            // std-namesake, the tier's half: the candidates a proven standard receiver may not run leave what the ladder bound; with
            // nothing left the call is declined on those it may still run (a far trait method): counted, no row
            if( stdWritten.pruneTier( tier, bindingPinned ) )
            {
                recordDecline( r, stdWritten.declineList( cand ), DeclinedSiteKind::Ladder );
                disposition = CallDisposition::Declined;
                continue;
            }

            // lane fcall-forward fix 1 (B1, test/fcallforwardcheck.sh N7 N8 N10 N11 H): a FORWARDED call — `f.call( … )` standing
            // for the bare `f( … )` the source never writes (model.h Reference::forwarded) — is kept only where the tiers above
            // PROVE a function or method. An import proves a binding, not a function: a by-name-only answer, or a proven class,
            // const or object target, adds nothing, and the site keeps only its own member reference, as before the forwarders.
            // Undefined, not a gauge bucket, HERE: a forward this filter drops moves no gauge. A forward that leaves the loop
            // EARLIER (an unresolved, declined or external exit above) is counted in that bucket as the bare call `f( … )`
            // would be — a floor (train 30, fcall-forward nit N2): honest when f is a function, a phantom count when the
            // receiver is an object, const or class. No call-site reader counts such a forward (model.h forwardCounts).
            if( r.forwarded )
            {
                if( nameOnly )
                {
                    tier.clear();
                }
                std::erase_if( tier, [ & ]( NodeId c ) { return ing.symbols[ c ].kind != SymKind::Function && ing.symbols[ c ].kind != SymKind::Method; } );
                if( tier.empty() )
                {
                    disposition = CallDisposition::Undefined;
                    continue;
                }
            }

            // ambiguity clue (S6-C): count when, AFTER all narrowing (canonical / Rule-1 / locality), the call STILL
            // resolves to >1 in-repo target — every one of which receives a 1/k-split edge below — excluding a
            // self-loop. HONESTY INVARIANT: the amb count must reflect EXACTLY the multi-way pick the edge emission
            // makes (the non-self tier survivors), never a SUBSET of it — else a genuine k-way guess reads as a
            // confident edge (a silent pick). byName collapses a header decl + its .cpp def already (defs kept, decls
            // dropped) whenever the name has ANY body, so for a name-with-bodies these survivors are all real
            // DEFINITIONS and this matches the historical `body-present` count. A name with NO body anywhere (extern /
            // pure-virtual only) legitimately keeps its DECLS as best-available targets; a call landing on ≥2 such
            // decls is ALSO a real multi-candidate pick and MUST carry amb — the old `endByte > sigEndByte` gate
            // SILENTLY excluded it (0 body-targets ⇒ no amb) while still emitting both edges (the resolver-honesty
            // audit's found silent-pick bug). A call pinned to ONE target — by a qualifier, `this->`, Rule 3's file
            // narrow, or the locality tie-break — is NOT flagged. Low-noise "resolver can't be sure which; read
            // source". This is where canonical resolution SUPPRESSES amb that the old pre-tier count raised.
            //
            // C1 (Round C lane B): `splitPick` is set by the SAME predicate, and is read by the edge-emission loop
            // below to set the edge's kEdgeMarkSplit. One predicate, two granularities — the per-symbol count and the per-edge
            // marks are derived from one decision, so the biconditional the gate asserts (a symbol carries amb= iff
            // at least one of its edges carries prov="split") holds by construction rather than by agreement.
            if( subscript && !keepsPropertyGetter( site, nameOnly ) )
            {
                disposition = CallDisposition::Undefined;
                continue;
            }

            bool splitPick = false;
            // a SCIP-pinned call is PRECISE — never an ambiguity clue (that is the whole point); nor is a Go method-set dispatch: every
            // target runs for some receiver, by the language's own rule (GO-DISPATCH)
            if( !scipPinned && !bindingPinned && !methodSetAll )
            {
                std::uint32_t pickTargets = 0;   // non-self tier survivors = EXACTLY the targets the 1/k edge split spans
                for( NodeId c : tier )
                {
                    if( c != r.fromSymbol )
                    {
                        ++pickTargets;
                    }
                }
                if( pickTargets > 1 )
                {
                    ++out.ambOut[r.fromSymbol];
                    splitPick = true;
                    noteSplit( r, tier, nameOnly, pickTargets );
                }
            }
            // A4-R5 provenance (visible today, no serialize change): a cross-language binding edge is resolved via a
            // name-pattern binding table, not direct name resolution — so it carries the existing amb= "verify in
            // source" honesty mark (and feeds the header `ambiguous=N`). Conservative: an FFI edge is NEVER a silent
            // confident edge. The precise prov="binding" label rides outProv=2 below (serialize.h emits it).
            if( bindingPinned )
            {
                ++out.ambOut[r.fromSymbol];
            }

            // aider-style per-ref confidence: tier × deboosts. overcommon = name defined in ≥16 places
            // (definition fan-out proxy for "appears everywhere"); private = leading-underscore convention.
            float conf = tierConf;
            if( !scipPinned && !bindingPinned )   // a SCIP-pinned / FFI-binding edge keeps its own confidence (no name-quality deboost).
            {
                if( it != byName.end() && it->second.size() >= 16 )
                {
                    conf *= 0.1f; // overcommon
                }
                if( !r.calleeName.empty() && r.calleeName.front() == '_' )
                {
                    conf *= 0.1f; // private name
                }
            }

            // drop self-loops BEFORE the split so the confidence mass is conserved over real targets.
            // A markdown link whose target is the section that contains the link is dropped here on purpose.
            const std::size_t nReal = std::size_t( std::ranges::count_if( tier, [ & ]( NodeId c ) { return c != r.fromSymbol; } ) );
            if( nReal == 0 )
            {
                // a recursion, not an edge — but a PROVEN one is still a site of the caller alone, never of its namesakes
                noteProvenSite( out.provenSites, !nameOnly, it == byName.end() ? 0u : it->second.size(), std::uint32_t( siteIndex ), tier );
                disposition = CallDisposition::Self;   // the tier held only the caller itself: a recursion, not an edge
                continue;
            }
            // ---- the Phase-4 disclosure marker (shipped): the census's `locality` label, by the same predicate ---
            if( isLocalityPin( scipPinned, bindingPinned, nReal, censusLocality ) )
            {
                ++out.locPinOut[ r.fromSymbol ];
            }
            // ---- the census row (eval-only; costs one branch on every other run) ---------------------------
            // Recorded HERE and nowhere else: this is the exact point where the resolver has finished deciding
            // and is about to commit the edge, so the row states what was committed and what committed it.
            // pincensus.h::classifyPin owns the precedence rule; this site only reports the stage outcomes.
            if( census && !subscript )
            {
                // `narrowed` is passed WITHOUT the import pin: it is a latch this loop sets so the receiver
                // rules below cannot append more candidates, and on the ES-import path it says nothing about
                // which stage decided. Reporting `receiver-rule` for a module binding — no receiver, no type,
                // no include graph — is exactly the mislabel this census exists to prevent.
                PinDecision d = classifyPin( scipPinned && !torchOpPinned, bindingPinned, importPinned, nReal, canonical,
                                             narrowed && !importPinned, censusCone, censusArity, censusLocality );
                if( methodSetAll && d.mech == PinMech::Split )
                {
                    d.mech = PinMech::Dispatch;   // GO-DISPATCH: every target proven by the method-set rule, never a split
                }
                out.census.addRow( r.fromSymbol, r.calleeName, d.mech, d.flags, censusPreS6c, nReal, r.line );
                for( NodeId to : tier )
                {
                    if( to != r.fromSymbol )
                    {
                        out.census.tgtIds.push_back( to );
                    }
                }
            }
            // FE-B: a name-only tier LISTS every candidate in reach, but RANK keeps the classic ladder's pick — the rung it would
            // have stopped at (same file, else same directory) shares the call's weight as before, and the extra hedged
            // candidates ride at weight ZERO: a guess is listed, not let to move PageRank. Zero, not a fraction: PageRank divides
            // by each caller's weighted out-degree, so a caller whose ONLY out-edges are extras would push its whole mass through
            // any positive weight — measured on this repository, where each `empty()` member forwarding to a container's
            // `.empty()` became a clique of same-directory `empty` methods and their rank rose ~6x. At zero such a caller stays
            // dangling, exactly as the classic ladder left it (its rung held only the caller: a recursion, no edge).
            const std::uint32_t rdirE   = fileDir[ r.fileId ];
            const auto          classic = [ & ]( NodeId to ) -> bool
            {
                if( !nameOnly || ( !nameOnlyAnyFile && !nameOnlyAnyDir ) )
                {
                    return true;
                }
                return nameOnlyAnyFile ? ing.symbols[ to ].fileId == r.fileId : fileDir[ ing.symbols[ to ].fileId ] == rdirE;
            };
            std::size_t nClassic = 0;
            for( NodeId c : tier )
            {
                nClassic += ( c != r.fromSymbol && classic( c ) ) ? 1u : 0u;
            }
            const float base = nClassic > 0 ? conf / float( nClassic ) : 0.f;   // split over the classic rung's real (non-self) targets
            // a qualified written type decided this site by its last name — Rule 2 or 2b narrowed on it, or CHA-lite pruned by it — so every edge it
            // commits is prov="final-segment" (resolve.h finalSegmentTypeAt, fieldFinalSegmentAt); never a class-identity CLAIM, whose one class was verified
            const bool  finalSegmentType = ( ( receiverTypeNarrowed || censusCone ) && !identityClaim && narrower.finalSegmentTypeAt( r ) )
                                        || ( fieldTypeNarrowed && narrower.fieldFinalSegmentAt( r, ing.symbols[ r.fromSymbol ].scope, { fieldNarrow.fieldTypeByClass, memberFields, chaUp } ) );
            for( NodeId to : tier )
            {
                if( to == r.fromSymbol )
                {
                    continue;
                }
                EdgeAcc&   e     = out.acc[ hashutil::packPair( r.fromSymbol, to ) ];
                const bool fresh = e.nref == 0;
                e.confSum += classic( to ) ? base : 0.f;
                e.nref    += 1;
                // EDGE-FLAGS: what this site says about the edge, ORed into the row (resolve.h EdgeMark). split: C1, every arm of the split,
                // never a subset; binding: A4-R5; import: an ES named import; final-segment; proven: FE-B, a proven site wins the merged
                // row (Graph::outNameOnly); link / anchor-miss: a markdown link and its missed slug.
                std::uint8_t marks = ( splitPick ? kEdgeMarkSplit : 0u ) | ( bindingPinned ? kEdgeMarkBinding : 0u ) | ( importPinned ? kEdgeMarkImport : 0u )
                                   | ( finalSegmentType ? kEdgeMarkFinalSegment : 0u ) | ( nameOnly ? 0u : kEdgeMarkProven );
                if( anyMarkdownLink )
                {
                    marks |= isMarkdownLinkSite( r ) ? kEdgeMarkLink : 0u;
                    if( siteIndex < mdSlugMiss.size() && mdSlugMiss[ siteIndex ] != 0 && siteIndex < mdLinkPin.size() && to == mdLinkPin[ siteIndex ] )
                    {
                        marks |= kEdgeMarkAnchorMiss;
                    }
                }
                // lane L6 via="impl": the first site sets ImplOnly when it is a one-implementor dispatch; a site of any other kind, before
                // or after, leaves it clear for good
                out.anyImplSite = out.anyImplSite || ifaceImpl;
                const std::uint8_t implOnly = ( fresh && ifaceImpl ) ? kEdgeMarkImplOnly : 0u;
                e.marks = std::uint8_t( ( ( e.marks | marks ) & ( ifaceImpl ? 0xFFu : std::uint8_t( ~kEdgeMarkImplOnly ) ) ) | implOnly );
            }
            // (L) the call committed exactly ONE unsplit target WITH evidence — a receiver rule, a resolved qualifier, the language's
            // own lookup, an import or SCIP pin, or the ladder's unhedged pick of the one definition a hedge-eligible call reaches by
            // name (the tool's usual standard for an unhedged edge; a qualified call the canonical tier could not place falls to the
            // ladder unhedged but is not hedge-eligible: C++ `ext::onlyOne()`), and never a qualified written type's final segment
            // (prov="final-segment") — so the locals its result binds take the target's declared type. A recursive call (the only
            // target is the caller) types nothing: a floor.
            // A Rust module path (`model::load()`) is a qualifier the canonical tier cannot place but the crate layout can.
            const bool evidenced = scipPinned || canonical || narrowed || importPinned || languageLookupProved || ( hedgeEligible && !nameOnly );
            if( ( !callResultAt.empty() || recvEv.pythonChainsAny() ) && nReal == 1 && !nameOnly && !splitPick && !bindingPinned && !subscript && !ifaceImpl )   // L6: one implementor in the tree types nothing
            {
                for( NodeId to : tier )
                {
                    if( to != r.fromSymbol && ( evidenced || recvEv.types.rustQualifierReaches( r, to ) ) && ( !finalSegmentType || qualifiedReceiverResolves( r, to ) ) )
                    {
                        typeCallResults( r, to, siteIndex );
                    }
                }
            }
            noteProvenSite( out.provenSites, !nameOnly, it == byName.end() ? 0u : it->second.size(), std::uint32_t( siteIndex ), tier );
            if( r.forwarded )
            {
                out.keptForwards.push_back( std::uint32_t( siteIndex ) );   // ascending: the loop walks the references in order
            }
            disposition = CallDisposition::Bound;
        }
    }
    // RIPWIRE_STATS: copy this worker's counters off its own objects into its output buffer, so the report can sum
    // them after the workers are gone. Called once, when the range ends.
    void collectStats()
    {
        if( nameHistOn )
        {
            for( const auto& [ caller, site ] : out.unresolvedSites )
            {
                const Reference& r = ing.references[ site ];
                NameResolveHist& h = out.nameHist[ std::string_view( r.calleeName ) ];
                ++h.unres;
                h.unresFromLangs |= 1u << static_cast<std::uint32_t>( r.lang );
                if( const auto it = byName.find( r.calleeName.str() ); it != byName.end() )
                {
                    for( const NodeId c : it->second )
                    {
                        h.unresDefLangs |= 1u << static_cast<std::uint32_t>( symLang[ c ] );
                    }
                }
            }
        }
        ResolveStats& t = out.stats;
        t.elementCalls = aliasWalk.elementCalls;  t.elementPushes = aliasWalk.elementPushes;
        t.elements     = aliasWalk.elements;      t.depthCut      = aliasWalk.depthCut.walks;
        t.arrowCalls   = aliasWalk.arrowCalls;    t.arrowVisits   = aliasWalk.arrowVisits;
        const Narrower::GuardedWalkStats& gw = narrower.guardedWalkStats;
        t.gwCalls = gw.calls;  t.gwWalks = gw.walks;  t.gwCones = gw.cones;  t.gwMeant = gw.meant;  t.gwAnswered = gw.answered;
        t.meantAsks      = narrower.meantAsks;
        t.ownedAsks      = narrower.identity.ownedAsks;
        t.plausibleReads = narrower.identity.plausibleReads;
        t.baseEdgePairs  = narrower.baseEdgePairs;
        t.chainAsks      = argTypePick.chainAsks;   t.chainPasses = argTypePick.chainPasses;
        t.coneAsks       = recvEv.coneAsks;         t.coneBuilds  = recvEv.coneBuilds;
        t.methodAsks     = recvEv.methodAsks;       t.methodWalks = recvEv.methodWalks;  t.methodKept = recvEv.methodAnswers.size();
        t.globAsks       = recvEv.types.rustGlobAsks;    t.globAnswers  = recvEv.types.rustGlobAnswers;
        t.globReads      = recvEv.types.rustGlobReads;   t.globVerdicts = recvEv.types.rustGlobVerdicts;
        t.canonAsks      = narrower.identity.canonSplit.asks;   t.canonKeyed = narrower.identity.canonSplit.keyed;
        t.inheritedAsks  = narrower.identity.inheritedAsks;     t.inheritedWalks = narrower.identity.inheritedWalks;
        t.clauseAsks     = narrower.identity.clauseAsks;        t.clauseReads = narrower.identity.clauseReads;
        t.levelsQueued   = narrower.identity.levelsQueued;
        t.reachAsks      = reachOutside.asks;       t.reachKept = reachOutside.kept;
        t.ladderSites    = ladderSites;             t.ladderCands = ladderCands;         t.ladderGrouped = ladderGrouped;
        t.ladderScopeAsks = ladderScopeAsks;        t.ladderScopeReads = ladderScopeReads;
        t.ladderByFile    = ladderByFile;
        if( nameHistOn )
        {
            langCandMemoSize( t );   // a walk over the memo: RIPWIRE_STATS only
        }
    }
    // RESOLVER-LADDER: what langCandMemo holds when the range ends (its peak: it only grows) — entries, filled lists, and
    // bytes: the entries plus each list's ids, groups and file runs, by capacity
    void langCandMemoSize( ResolveStats& t ) const
    {
        std::size_t bytes = langCandMemo.size() * ( sizeof( const void* ) + sizeof( NameLangCandidates ) );
        std::size_t lists = 0;
        for( const auto& [ key, memo ] : langCandMemo )
        {
            for( const LangCandidates& c : memo.byLang )
            {
                lists += c.ids.capacity() > 0 ? 1u : 0u;
                bytes += c.ids.capacity() * sizeof( NodeId );
                if( c.ladder != nullptr )
                {
                    bytes += sizeof( LadderGroups ) + ( c.ladder->freeAt.capacity() + c.ladder->ownedAt.capacity() ) * sizeof( std::uint32_t );
                }
                if( c.runs != nullptr )
                {
                    bytes += sizeof( FileRuns ) + ( c.runs->files.capacity() + c.runs->start.capacity() ) * sizeof( std::uint32_t ) + c.runs->dts.capacity();
                }
            }
        }
        t.memoNames = langCandMemo.size();
        t.memoLists = lists;
        t.memoBytes = bytes;
        t.memoMaxBytes = bytes;
    }
};

inline const FlatRecvType* RwFieldTypeIn::operator()( const std::string& className, std::string_view member ) const { return w->fieldTypeIn( className, member ); }
inline void RwAddNamed::operator()( StdMemberGate::Receiver& out, const Reference& ref, const std::string& callerScope, bool viaArrow ) const
{
    w->addNamed( out, ref, callerScope, viaArrow );
}
inline std::string_view RwOwnerIsClass::operator()( NodeId c ) const { return w->ownerIsClass( c ); }


// ── THE RESOLVE WORKERS: how the reference range is cut, and how the pieces come back together ─────────────────────
//
// resolveRanges cuts [0, references) into `workers` ranges. TWO properties, both load-bearing:
//
//  1. NO FILE STRADDLES A CUT. ing.references is in ( fileId, startByte, name, role, isInherit ) order, so each
//     file's references are one contiguous ascending run (ingest_model.h states that rule for its own reason —
//     editpreview.h splices a re-parsed file at the fileId seam — and it is what makes this cut legal). The loop's
//     only loop-carried state is (L) call-result typing: a resolved call types a local, and a later call ON that
//     local reads the type. Every one of those writes is keyed by a symbol of the reference's OWN FILE —
//     ReceiverEvidence::localType by factScope( binding ), scopedRecvDecls and varType by "<fromSymbol>#var", and
//     the binding itself is found at ( r.fileId, r.startByte ) — so a whole-file range keeps every such write and
//     every matching read inside ONE worker. The writes are in-place rewrites of facts that already exist, and the
//     one INSERT (varType, a C++ `auto` declaration) goes to the worker's own overlay, so no two workers write one
//     container slot. Cut a file in half and that stops being true, which is why the cut is on files, not on a
//     round number of references.
//  2. THE RANGES ARE ASCENDING AND CONTIGUOUS, and assigned statically. So worker w's rows precede worker w+1's,
//     and concatenating the ResolveOut buffers in worker-index order reproduces the serial loop's row order by
//     construction — no sort, no tie-break, and nothing that depends on which worker finished first. A dynamic
//     work queue would balance better and would make the merge order depend on the schedule; this does not.
//
// The cut aims for an equal number of REFERENCES per worker (the best per-file cost proxy available before the
// loop runs), so a skewed corpus leaves some imbalance — that is a throughput question, never a correctness one.
inline std::vector<std::size_t> resolveRanges( const IngestResult& ing, std::size_t workers )
{
    EXPECTS( workers >= 1, "at least one resolve worker" );
    const std::size_t refCount = ing.references.size();
    std::vector<std::size_t> cuts;
    cuts.reserve( workers + 1 );
    cuts.push_back( 0 );
    std::size_t placed = 0;
    for( std::size_t w = 1; w < workers; ++w )
    {
        const std::size_t want = refCount * w / workers;
        std::size_t       at   = std::max( want, placed );
        // walk forward to the next FILE boundary, so the file `want` lands inside stays whole
        while( at < refCount && at > 0 && ing.references[ at ].fileId == ing.references[ at - 1 ].fileId )
        {
            ++at;
        }
        if( at > placed && at < refCount )
        {
            cuts.push_back( at );
            placed = at;
        }
    }
    cuts.push_back( refCount );
    ENSURES( std::ranges::is_sorted( cuts ) && cuts.front() == 0 && cuts.back() == refCount, "the ranges tile [0, references) in order" );
    return cuts;
}

// The resolve pool's worker count: one per core, or RIPWIRE_RESOLVE_THREADS=<n> workers (1 <= n <=
// kMaxResolveWorkers), through the ONE knob reader both pools share (src/poolworkers.h). The knob exists for the
// determinism gate (test/resolveworkercheck.sh): a one-worker run and a many-worker run of one tree must write the
// same bytes, and only a run that picks its worker count can show it.
inline constexpr unsigned kMaxResolveWorkers = 256;
inline unsigned resolveThreadsRequested() { return rw::poolWorkersFromEnv( "RIPWIRE_RESOLVE_THREADS", kMaxResolveWorkers ); }

// … capped by the work there is to split. A worker costs a Narrower, a ReceiverEvidence shell, a stamp set sized by
// the symbol count and a counter array per symbol, so a tree with a handful of references pays for them and gains
// nothing. kMinRefsPerResolveWorker is a floor on the work, not a tuned threshold: below it the ONE-worker path is
// the serial loop with no thread created at all.
inline constexpr std::size_t kMinRefsPerResolveWorker = 20000;

// ── THE DIMINISHING-RETURNS CEILING ────────────────────────────────────────────────────────────────────────
// One worker per core is NOT the right default, measured on llvm-project (PLAN_PROFILE_AUDIT_2026-11-30 15.1,
// 30 runs, Release+LTO+PGO, every output byte-identical):
//
//     workers   wall      peak RSS        marginal step
//     1         29.55 s   3.71 GiB
//     2         24.76 s   3.681 GiB       -16.2% wall for -0.8% memory
//     4         21.02 s   4.12 GiB        -12.6% wall for +11.9% memory
//     8         18.55 s   4.65 GiB        -8.4%  wall for +14.3% memory
//     18        17.56 s   5.99 GiB        -3.4%  wall for +36.0% memory   <- the bad step
//
// TWO independent reasons land on 8. (1) The marginal trade above: the last step buys ~1 s on a 17 s index for
// a third more peak memory. (2) The published table (15.1e): README's memory row is "the larger of its cold
// index (3.7 GB) and its first question", so the cold index has headroom under the figure we publish — at 8 it
// stays inside it, at 18 it passes it and ripwire stops being the lowest-memory tool in its own table. The
// speed row's margin is enormous and the memory row's is the narrowest we have, so spending the narrow lead to
// widen the wide one is the wrong trade either way. RIPWIRE_RESOLVE_THREADS still overrides, which is what the
// determinism gate needs.
inline constexpr std::size_t kResolveWorkerDiminishing = 8;

// A worker's own resident cost, per INDEXED SYMBOL. Measured on two corpora from the RSS slope of the same
// sweep: envoy 171,803 symbols at 16.5 MiB/worker = 100.6 B/symbol; llvm-project 1,399,403 symbols at
// 143.4 MiB/worker = 107.5 B/symbol. Within 7%, so the cost is LINEAR in the symbol count and this is a
// calibration rather than a guess. Rounded UP to the larger of the two: under-estimating it is what spends
// memory the machine does not have. (The stamp set in resolve.h is only ~4 B/symbol of it; the rest is the
// Narrower, the ReceiverEvidence shell and the four counter arrays.)
// LADDER-GROUPS adds, NOT measured, as upper bounds: 1 B/symbol (scopeClassBit, once a bare call's free candidate is asked
// under a declared member) and 4 B per candidate of a (name, language) list of kLadderGroupMin or more that reached the ladder.
inline constexpr std::size_t kResolveWorkerBytesPerSymbol = 113;

// The resolve pool's worker count through the ONE sizing function every pool shares (src/poolworkers.h
// choosePoolWorkers): the knob or one per core, the work floor, the ceiling above, and the workers whose state fits the
// room — memguard's HARD limit less the footprint ingest has already spent, and never more than the OS has available now.
// RIPWIRE_RESOLVE_MEMORY_MB=<MiB> replaces that room for one run and =0 turns the memory cap off; it exists so
// resolveworkercheck arms (H) and (I) can exercise the cap on a machine with memory to spare, exactly as
// RIPWIRE_RESOLVE_THREADS exists for arm (D). A worker's cost is linear in the symbol count (kResolveWorkerBytesPerSymbol).
using ResolvePoolChoice = rw::PoolChoice;

inline ResolvePoolChoice resolvePoolChoice( const IngestResult& ing )
{
    const std::uint64_t perWorker = std::max<std::uint64_t>( 1, std::uint64_t( kResolveWorkerBytesPerSymbol ) * ing.symbols.size() );
    return rw::choosePoolWorkers( resolveThreadsRequested(), ing.references.size() / kMinRefsPerResolveWorker, kResolveWorkerDiminishing,
                                  rw::poolBudget( rw::PoolLine::Hard, "RIPWIRE_RESOLVE_MEMORY_MB" ),
                                  [ perWorker ]( std::size_t workers ) noexcept { return std::uint64_t( workers ) * perWorker; } );
}


// Run `body( w )` for every worker index. ONE worker runs inline — no thread is created, so a small tree and a
// --no-graph verb behave exactly as before. N workers run on N-1 threads plus this one; a throw escaping a worker
// would be std::terminate (CONTRIBUTING §3), so each body is wrapped and the FIRST escaping exception in worker
// order is rethrown after the join — deterministic, and the same failure the serial loop would have raised.
template <class Fn>
inline void runResolvePool( std::size_t workers, Fn&& body )
{
    EXPECTS( workers >= 1, "at least one resolve worker" );
    if( workers == 1 )
    {
        body( std::size_t( 0 ) );
        return;
    }
    PROFILE_SCOPE_DESCRIBE( "buildGraph/3: resolve pool (workers run + join)" );
    std::vector<std::exception_ptr> failed( workers );
    std::vector<std::thread>        pool;
    pool.reserve( workers - 1 );
    const auto guarded = [ & ]( std::size_t w ) noexcept
    {
        try
        {
            body( w );
        }
        catch( ... )
        {
            failed[ w ] = std::current_exception();   // rethrown below, in worker order
        }
    };
    // A thread this platform refuses is a DEGRADE, not a failure: the range runs on this thread instead, and the
    // answer is the same bytes either way — which is the whole claim of this lane, so it is `answerUnchanged` and
    // not a sink. Guarded because a throw out of emplace_back would leave the threads already in `pool` joinable,
    // and destroying a joinable thread is std::terminate.
    std::size_t spawned = 1;
    for( ; spawned < workers; ++spawned )
    {
        try
        {
            pool.emplace_back( [ &guarded, w = spawned ]() noexcept { guarded( w ); } );
        }
        catch( ... )
        {
            DISCLOSE( Diagnostics::answerUnchanged, "a resolve range runs on this thread instead of its own: only slower",
                      "resolve pool: a worker thread could not be created — the ranges no thread took run on this thread" );
            break;
        }
    }
    for( std::size_t w = spawned; w < workers; ++w )
    {
        guarded( w );   // the ranges no thread took
    }
    guarded( 0 );
    for( std::thread& th : pool )
    {
        th.join();
    }
    for( const std::exception_ptr& e : failed )
    {
        if( e )
        {
            std::rethrow_exception( e );
        }
    }
}

// PinCensus rows of `src` appended to `dst`, with the name-pool offsets and the target CSR rebased. The rows keep
// their order, so the merged census is the serial census (test/pincensuscheck.sh reads the rows, not their origin).
inline void appendCensusRows( PinCensus& dst, const PinCensus& src )
{
    const auto nameBase = std::uint32_t( dst.namePool.size() );
    const auto tgtBase  = std::uint32_t( dst.tgtIds.size() );
    for( std::size_t i = 0; i < src.rows(); ++i )
    {
        dst.fromSym.push_back( src.fromSym[ i ] );
        dst.nameOff.push_back( nameBase + src.nameOff[ i ] );
        dst.tgtStart.push_back( tgtBase + src.tgtStart[ i ] );
        dst.mech.push_back( src.mech[ i ] );
        dst.flags.push_back( src.flags[ i ] );
        dst.preTier.push_back( src.preTier[ i ] );
        dst.postReal.push_back( src.postReal[ i ] );
        dst.line.push_back( src.line[ i ] );
    }
    for( std::size_t i = 0; i < src.oraRows(); ++i )
    {
        dst.oraFrom.push_back( src.oraFrom[ i ] );
        dst.oraNameOff.push_back( nameBase + src.oraNameOff[ i ] );
        dst.oraStart.push_back( std::uint32_t( dst.oraTo.size() ) + src.oraStart[ i ] );
        dst.oraSentinel.push_back( src.oraSentinel[ i ] );
    }
    dst.tgtIds.insert( dst.tgtIds.end(), src.tgtIds.begin(), src.tgtIds.end() );
    dst.oraTo.insert( dst.oraTo.end(), src.oraTo.begin(), src.oraTo.end() );
    dst.namePool.append( src.namePool );
}

// Fold the workers' ResolveOut buffers into the Graph and the edge accumulator — IN WORKER-INDEX ORDER, which is
// reference order (see resolveRanges). Byte-for-byte what the serial loop wrote, for any worker count.
inline void mergeResolveOut( Graph& g, HashMap<std::uint64_t, EdgeAcc>& acc, std::span<ResolveOut> outs, std::size_t N, bool census, bool& anyImplSite )
{
    PROFILE_SCOPE_DESCRIBE( "buildGraph/3m: merge the workers' output" );
    HashMap<std::uint64_t, rw::SmallVec<std::uint32_t, 1>> declinedListsByHash;   // internDeclinedList's bucket index
    declinedListsByHash.reserve( 4096 );
    std::size_t edgeKeys = 0, declineRows = 0, censusRows = 0;
    for( const ResolveOut& o : outs )
    {
        edgeKeys += o.acc.size();
        declineRows += o.declines.size();
        censusRows += o.census.rows();
    }
    g.declinedSiteList.reserve( declineRows );
    g.declinedSiteCaller.reserve( declineRows );
    g.declinedSiteRef.reserve( declineRows );
    g.declinedSiteKind.reserve( declineRows );
    for( ResolveOut& o : outs )
    {
        // counters: integer sums, so the order they are added in cannot change the total
        for( std::size_t i = 0; i < o.unresolvedOut.count.size(); ++i )
        {
            const std::size_t s = o.unresolvedOut.base + i;
            g.unresolvedOut[ s ] += o.unresolvedOut.count[ i ];
            g.declinedOut[ s ]   += o.declinedOut.count[ i ];
            g.ambOut[ s ]        += o.ambOut.count[ i ];
            g.locPinOut[ s ]     += o.locPinOut.count[ i ];
        }
        for( std::size_t d = 0; d < g.callDispositions.size(); ++d )
        {
            g.callDispositions[ d ] += o.callDispositions[ d ];
        }
        g.externalCalls          += o.externalCalls;
        g.inertDeclinedCalls     += o.inertDeclinedCalls;
        g.gateDeclinedCalls      += o.gateDeclinedCalls;
        g.stdMemberDeclinedCalls += o.stdMemberDeclinedCalls;
        anyImplSite = anyImplSite || o.anyImplSite;
        // rows, in reference order
        g.inertDeclinedCaller.insert( g.inertDeclinedCaller.end(), o.inertDeclinedCaller.begin(), o.inertDeclinedCaller.end() );
        g.unresolvedSites.insert( g.unresolvedSites.end(), o.unresolvedSites.begin(), o.unresolvedSites.end() );
        g.stdMemberDeclines.insert( g.stdMemberDeclines.end(), o.stdMemberDeclines.begin(), o.stdMemberDeclines.end() );
        g.keptForwards.insert( g.keptForwards.end(), o.keptForwards.begin(), o.keptForwards.end() );
        g.externalCallSites.insert( g.externalCallSites.end(), o.externalCallSites.begin(), o.externalCallSites.end() );
        g.provenSites.insert( g.provenSites.end(), o.provenSites.begin(), o.provenSites.end() );
        // the declines: interned HERE, in reference order, so the list numbering is the serial loop's
        const auto boundBase = std::uint32_t( g.declinedSiteRef.size() );
        for( const ResolveOut::Decline& d : o.declines )
        {
            g.declinedSiteList.push_back( internDeclinedList( g, declinedListsByHash, o.candidatesOf( d ) ) );
            g.declinedSiteCaller.push_back( d.caller );
            g.declinedSiteRef.push_back( d.ref );
            g.declinedSiteKind.push_back( d.kind );
        }
        for( auto& [ localIndex, bound ] : o.declinedBound )
        {
            g.declinedSiteBound.emplace_back( boundBase + localIndex, std::move( bound ) );
        }
        if( !o.gateDeclinedTargets.empty() )
        {
            g.gateDeclinedTarget.resize( N, 0 );   // no-op after the first worker that declined one
            for( const NodeId c : o.gateDeclinedTargets )
            {
                g.gateDeclinedTarget[ c ] = 1;
            }
        }
        if( census )
        {
            appendCensusRows( g.pinCensus, o.census );
        }
        // G1c, per worker: this buffer is merged, so release it NOW rather than at the end of the loop. Every
        // worker's rows are alive at once otherwise, on top of the Graph copy they were just inserted into.
        releaseStorage( o.inertDeclinedCaller );
        releaseStorage( o.unresolvedSites );
        releaseStorage( o.stdMemberDeclines );
        releaseStorage( o.keptForwards );
        releaseStorage( o.externalCallSites );
        releaseStorage( o.provenSites );
        releaseStorage( o.declinedCand );
        releaseStorage( o.declinedListOff );
        releaseStorage( o.declinedListsByHash );
        releaseStorage( o.declines );
        releaseStorage( o.declinedBound );
        releaseStorage( o.gateDeclinedTargets );
        releaseStorage( o.census );
        releaseStorage( o.unresolvedOut.count );
        releaseStorage( o.declinedOut.count );
        releaseStorage( o.ambOut.count );
        releaseStorage( o.locPinOut.count );
        // the edges: one worker owns every key whose `from` is a symbol of its files, so this is a move, never a sum.
        // The FIRST worker's table becomes the destination outright — at one worker that is the serial accumulator
        // itself, bucket count included, and at N it saves re-hashing the largest single share of the keys.
        if( acc.empty() )
        {
            acc   = std::move( o.acc );
            o.acc = {};
            if( outs.size() > 1 )
            {
                acc.reserve( edgeKeys );   // grown ONCE to hold every worker's share. Skipped at one worker, where this
            }                              // table IS the serial accumulator and its bucket count is the serial one.
            continue;
        }
        for( auto& [ key, edge ] : o.acc )
        {
            const auto [ at, fresh ] = acc.try_emplace( key, edge );
            // `fresh` always: the key's `from` is a symbol of this worker's own file (resolveRanges, property 1), so no
            // second worker holds it. DASSERT, not ASSUME: an ASSUME would let the optimizer delete the fold below, and
            // a dropped edge is a wrong answer. The fold is in worker order, so even the impossible path is ordered.
            DASSERT( fresh, "no (from, to) key is written by two resolve workers" );
            if( !fresh )
            {
                at->second.confSum += edge.confSum;
                at->second.nref    += edge.nref;
                at->second.marks    = std::uint8_t( at->second.marks | edge.marks );
            }
        }
        releaseStorage( o.acc );
    }
    ENSURES( g.pinCensus.rows() == ( census ? censusRows : std::size_t( 0 ) ), "every census row the workers recorded is merged" );
    if( memstats::enabled() )
    {
        rw::emitTo( stderr, "[mem] resolve_merge edge_keys={} declines={} census_rows={}\n", edgeKeys, declineRows, censusRows );
    }
    std::sort( g.stdMemberDeclines.begin(), g.stdMemberDeclines.end() );   // grouped by caller: stdMemberCallsMadeBy's equal_range
    std::sort( g.unresolvedSites.begin(), g.unresolvedSites.end() );       // grouped by caller, then site: unresolvedCallsMadeBy's equal_range
    // A reference that left the loop naming no disposition is a resolver bug behind a correct-looking map: the
    // edges are right and the census's conservation line is not. Every plain build says so, census or not.
    if( g.callDispositions[ std::size_t( CallDisposition::Unaccounted ) ] > 0 )
    {
        DISCLOSE( "buildGraph: a call reference left the resolve loop without a disposition (pincensus.h CallDisposition)" );
    }
    if( census )
    {
        g.pinCensus.dispositions = g.callDispositions;   // the census writes the conservation line from its own copy
    }
}

// RIPWIRE_STATS `[mem]` for the resolve loop. Every number is a SUM over the workers, so a one-worker and an
// N-worker run report the same ASKS; the work counters (builds, walks, reads) rise with the worker count exactly
// as a split memo must — §11.1 of the profile audit measured that cost before this was written, and
// test/resolveworkercheck.sh pins the ask totals as equal and the build totals as the same or higher.
struct ResolveMemoBuilds   // `[mem] memo_builds`: times each shared whole-table memo was built (RESOLVE-SHARED-MEMOS)
{
    std::size_t canonSplit = 0, javaCanonSplit = 0, baseEdges = 0, javaMembers = 0, ownerClassBit = 0;
};
// RESOLVER-LADDER stage 0: the per-name histogram, top kNameHistTop names by split calls, by unresolved calls and by ladder
// asks, plus the split totals. Ties break by name, so the lines are the same at any worker count. The lines ride the `[mem]`
// family with the other resolve-phase counters: they print only on a call that resolved, and a call served from the cache
// resolves nothing, so the stats lines outside `[mem]` stay the same cold and warm (qdtype3oncecheck D, ladderlocalcheck W).
inline void reportNameHist( std::span<const ResolveOut> outs )
{
    constexpr std::size_t kNameHistTop = 15;
    HashMap<std::string_view, NameResolveHist> all;
    for( const ResolveOut& o : outs )
    {
        for( const auto& [ name, h ] : o.nameHist )
        {
            all[ name ].add( h );
        }
    }
    std::vector<std::pair<std::string_view, const NameResolveHist*>> rows;
    rows.reserve( all.size() );
    NameResolveHist total;
    for( const auto& [ name, h ] : all )
    {
        rows.emplace_back( name, &h );
        total.add( h );
    }
    const auto langList = []( std::uint32_t bits )
    {
        std::string s;
        for( std::uint32_t k = 0; k < 32; ++k )
        {
            if( ( bits >> k & 1u ) != 0 )
            {
                s.append( s.empty() ? "" : "," ).append( langTag( Lang( k ) ) );
            }
        }
        return s.empty() ? std::string( "-" ) : s;
    };
    const auto top = [ & ]( auto key, auto print )
    {
        std::sort( rows.begin(), rows.end(), [ & ]( const auto& a, const auto& b )
        {
            const auto ka = key( *a.second ), kb = key( *b.second );
            return ka != kb ? ka > kb : a.first < b.first;
        } );
        for( std::size_t i = 0; i < rows.size() && i < kNameHistTop && key( *rows[ i ].second ) > 0; ++i )
        {
            print( i + 1, rows[ i ].first, *rows[ i ].second );
        }
    };
    rw::emitTo( stderr, "[mem] name_hist amb_total sites={} same_file={} imported={} same_dir={} member={} receiver_known={} name_only={} targets={} names={}\n", total.amb,
                total.ambSameFile, total.ambImported, total.ambSameDir, total.ambMember, total.ambRecvKnown, total.ambNameOnly, total.ambTargets,
                std::ranges::count_if( rows, []( const auto& r ) { return r.second->amb > 0; } ) );
    top( []( const NameResolveHist& h ) { return std::uint64_t( h.amb ); }, [ & ]( std::size_t k, std::string_view n, const NameResolveHist& h )
    {
        rw::emitTo( stderr, "[mem] name_hist amb_top rank={} name={} sites={} same_file={} imported={} same_dir={} member={} receiver_known={} name_only={} targets={}\n", k, n, h.amb,
                    h.ambSameFile, h.ambImported, h.ambSameDir, h.ambMember, h.ambRecvKnown, h.ambNameOnly, h.ambTargets );
    } );
    rw::emitTo( stderr, "[mem] name_hist unres_total sites={}\n", total.unres );
    top( []( const NameResolveHist& h ) { return std::uint64_t( h.unres ); }, [ & ]( std::size_t k, std::string_view n, const NameResolveHist& h )
    {
        rw::emitTo( stderr, "[mem] name_hist unres_top rank={} name={} sites={} from={} defs_in={}\n", k, n, h.unres, langList( h.unresFromLangs ), langList( h.unresDefLangs ) );
    } );
    top( []( const NameResolveHist& h ) { return h.ladderCands; }, [ & ]( std::size_t k, std::string_view n, const NameResolveHist& h )
    {
        rw::emitTo( stderr, "[mem] name_hist cands_top rank={} name={} sites={} cands={}\n", k, n, h.ladderSites, h.ladderCands );
    } );
}

inline void reportResolveStats( std::span<const ResolveOut> outs, const ResolveMemoBuilds& memo )
{
    if( !memstats::enabled() )
    {
        return;
    }
    ResolveStats t;
    for( const ResolveOut& o : outs )
    {
        t.add( o.stats );
    }
    rw::emitTo( stderr, "[mem] alias_walk calls={} pushes={} elements={} depth_cut={}\n", t.elementCalls, t.elementPushes, t.elements, t.depthCut );
    rw::emitTo( stderr, "[mem] arrow_walk calls={} visits={}\n", t.arrowCalls, t.arrowVisits );
    rw::emitTo( stderr, "[mem] py_scope_chain calls={} visits={}\n", gPyScopeChainCalls.load( std::memory_order_relaxed ),
                gPyScopeChainVisits.load( std::memory_order_relaxed ) );
    rw::emitTo( stderr, "[mem] guarded_walk calls={} walks={} cones={} meant_asks={} meant={}\n", t.gwCalls, t.gwWalks, t.gwCones, t.meantAsks, t.gwMeant );
    rw::emitTo( stderr, "[mem] guarded_answer asks={} kept={}\n", t.gwCalls, t.gwAnswered );
    rw::emitTo( stderr, "[mem] plausible owned_asks={} reads={}\n", t.ownedAsks, t.plausibleReads );
    rw::emitTo( stderr, "[mem] base_edges pairs={}\n", t.baseEdgePairs );
    rw::emitTo( stderr, "[mem] arg_type_chain asks={} passes={}\n", t.chainAsks, t.chainPasses );
    rw::emitTo( stderr, "[mem] recv_cone asks={} builds={}\n", t.coneAsks, t.coneBuilds );
    rw::emitTo( stderr, "[mem] recv_method asks={} walks={} kept={}\n", t.methodAsks, t.methodWalks, t.methodKept );
    rw::emitTo( stderr, "[mem] rust_glob asks={} answers={} reads={} verdicts={}\n", t.globAsks, t.globAnswers, t.globReads, t.globVerdicts );
    rw::emitTo( stderr, "[mem] reach_by_name asks={} kept={}\n", t.reachAsks, t.reachKept );
    rw::emitTo( stderr, "[mem] canon_split asks={} keyed={}\n", t.canonAsks, t.canonKeyed );
    rw::emitTo( stderr, "[mem] inherited asks={} walks={}\n", t.inheritedAsks, t.inheritedWalks );
    rw::emitTo( stderr, "[mem] subclass_walk clause_asks={} clause_reads={} levels={}\n", t.clauseAsks, t.clauseReads, t.levelsQueued );
    rw::emitTo( stderr, "[mem] memo_builds canon_split={} java_canon_split={} base_edges={} java_members={} owner_class_bit={}\n", memo.canonSplit,
                memo.javaCanonSplit, memo.baseEdges, memo.javaMembers, memo.ownerClassBit );
    rw::emitTo( stderr, "[mem] ladder sites={} cands={} grouped={} scope_asks={} scope_reads={} by_file={}\n", t.ladderSites, t.ladderCands, t.ladderGrouped,
                t.ladderScopeAsks, t.ladderScopeReads, t.ladderByFile );
    rw::emitTo( stderr, "[mem] lang_cand_memo names={} lists={} kib={} worker_max_kib={} workers={}\n", t.memoNames, t.memoLists, t.memoBytes / 1024,
                t.memoMaxBytes / 1024, outs.size() );
    reportNameHist( outs );
}

// RESOLVE-SHARED-MEMOS (r1204 finding M-1): the whole-table memos every resolve worker reads, owned by buildGraph so they
// exist ONCE whatever the pool's width (resolve.h BuiltOnce; test/resolveworkercheck.sh arm (K) counts the builds). The
// two eager ones are built on buildGraph's thread before the pool; the lazy ones (both CANON-SPLIT indexes, and the base
// guard's CSR, which lives in the guard) by the first worker that asks. Each counter is incremented where its memo is
// built, so a build that moves back into a worker, or runs twice, shows in `[mem] memo_builds`.
struct ResolveSharedMemos
{
    CanonSplitIndex                               canonSplit, javaCanonSplit;   // over canonByName / over javaTypeMembers
    HashMap<std::string, rw::SmallVec<NodeId, 2>> javaTypeMembers;
    std::vector<std::uint8_t>                     ownerClassBit;   // per symbol: its owner is an in-repo class. Written here only
    std::size_t                                   javaMemberBuilds = 0, ownerClassBitBuilds = 0;

    void buildEager( const IngestResult& ing, const std::vector<std::string>& ownerClass, const HashMap<std::string, char>& classNames )
    {
        javaTypeMembers = buildJavaTypeMembers( ing );
        ++javaMemberBuilds;
        ownerClassBit.assign( ownerClass.size(), 0 );
        for( std::size_t at = 0; at < ownerClassBit.size(); ++at )
        {
            const std::string& owner = ownerClass[ at ];
            ownerClassBit[ at ]      = static_cast<std::uint8_t>( !owner.empty() && classNames.contains( owner ) );
        }
        ++ownerClassBitBuilds;
    }
    // every memo's storage back, once the pool has joined; the build counts are read first and returned
    ResolveMemoBuilds release( const Narrower::BaseWalkGuard& guard ) noexcept
    {
        const ResolveMemoBuilds builds{ .canonSplit = canonSplit.built.builds, .javaCanonSplit = javaCanonSplit.built.builds,
                                        .baseEdges = guard.byDerived.built.builds, .javaMembers = javaMemberBuilds, .ownerClassBit = ownerClassBitBuilds };
        for( CanonSplitIndex* index : { &canonSplit, &javaCanonSplit } )   // views into canonByName / javaTypeMembers
        {
            releaseStorage( index->scopeIds );
            releaseStorage( index->nameIds );
            releaseStorage( index->byIds );
            releaseStorage( index->ownScope );
            releaseStorage( index->nestedScope );
        }
        releaseStorage( guard.byDerived.start );
        releaseStorage( guard.byDerived.edge );
        releaseStorage( javaTypeMembers );
        releaseStorage( ownerClassBit );
        return builds;
    }
};

}   // namespace rw
