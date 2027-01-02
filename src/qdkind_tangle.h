#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_tangle.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_tangle.h — the tangle kind of --quality-delta in its own header (QD-KINDS step 8): what it records into the snapshot (a
// callable's tangle inputs, the highest-scoring overload's), how it judges a delta (the rise rule, why=/fix=/locals=, the gate, the
// credits and the D4 ratchet facet), and its legends. The inputs are the index's (model.h tangleInputsOf, tangleScore10; the detail
// reader re-walks one function per row). It reopens `namespace rw::quality` below Origin, sees every type quality.h declared above
// its include, and adds no API beyond `tangle_kind`. Still in quality.h: the snapshot record (tangleBySym / tangleCapBySym and their
// Known flags, packTangle / packTangleCap and their unpacking, recordedTangle, tangleOutranks: the blob and sidecar I/O, the stale-ack
// rule and qdbestsince.h read them too), the D4 history fold (TangleBest, foldTangleBest), the identity-alias fill
// (fillTangleAliasHoles), the stale-ack rule (staleForTangle), the row attributes (tangleRowAttrs) and the repeated-decision
// decorator, which reads this kind's rows through kName.

namespace rw
{
namespace quality
{
namespace tangle_kind
{

inline constexpr std::string_view kName = "tangle";

// Worth a record: anything that can score, or that a row's why= would name as the was= side of a rise. A key with no record has
// inputs nest < kNestBar, deep 0, steer 0, and 50 lines or fewer — S 0.
inline bool tangleRecorded( const TangleInputs& in ) noexcept
{
    return in.loc > kTangleAmpLoc || in.nest >= kNestBar || in.steer > 0;
}
inline void recordTangle( Snapshot& snap, std::uint64_t key, const TangleInputs& in )
{
    if( !tangleRecorded( in ) )
    {
        return;
    }
    const auto [ it, fresh ] = snap.tangleBySym.try_emplace( key, packTangle( in ) );
    if( fresh || tangleOutranks( in, recordedTangle( snap.tangleBySym, snap.tangleCapBySym, key ) ) )
    {
        it->second = packTangle( in );
        if( in.capped() )
        {
            snap.tangleCapBySym[ key ] = packTangleCap( in );   // the block facts of the overload the record keeps
        }
        else
        {
            snap.tangleCapBySym.erase( key );
        }
    }
}

// Record: a callable's inputs into the snapshot's part (recordTangle: the highest-scoring overload of the key); any other kind has no
// tangle. computeSnapshot calls it for each symbol of its one per-symbol walk, with the key that walk computed.
inline void record( const IngestResult& ing, const Symbol& s, std::uint64_t key, Snapshot& part )
{
    // Test code is never judged (judge), so it never wins a key's record either: a `#[cfg(test)]` overload outranking its
    // `#[cfg(not(test))]` twin would hide the source body's rise (CodeRabbit #743). tangleNowByKey skips it the same way.
    if( ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && !isTestSymbol( ing, s.id ) )
    {
        recordTangle( part, key, tangleInputsOf( ing, s ) );
    }
}

// ─── QD-TANGLE — the thirteenth kind (STAGE0 2; owner 11-19: length amplifies tangle, never stands alone; 11-21: rule (b) gates) ─
//
// A row when a function's tangle score (model.h tangleScore10) is at or over the bar (S >= 6) AND the change made it so: the function
// is new, it crossed the bar, its score grew against the range base while over the bar (the RATCHET, QD-RATCHET-BASE), or an input
// rose — nesting +1, deep lines +kTangleDeepRise, or a new steering local. Rows on the score's growth catch a monster growing by a
// tenth per change (12 deep lines in a 4000-line function), which a size floor would let grow forever (QD-MONSTER-GROWTH's lesson).
// A new function, a crossing and a ratchet row GATE (owner 11-21: tangleCauseGates); every other row is sev="minor". why= names the
// inputs that changed, fix= the shape the rise calls for (with its lines, from a re-walk of the ONE function: tangleDetailOf),
// locals= the steering locals. A long orchestrator of named steps or a long flat body scores 0 and never rows.
inline constexpr std::uint32_t kTangleDeepRise = 5;   // deep lines that count as a rise (STAGE0 2.5's "worse" tier)

struct TangleRise
{
    bool nest  = false;
    bool deep  = false;
    bool steer = false;
    bool cross = false;   // TANGLE-RULE: one more local threaded across top-level blocks (both sides measured the block facts)
    bool any() const noexcept { return nest || deep || steer || cross; }
};
inline TangleRise tangleRise( const TangleInputs& was, const TangleInputs& now ) noexcept
{
    return { now.nest > was.nest && now.nest > kTangleNestFree, now.deep >= was.deep + kTangleDeepRise, now.steer > was.steer,
             was.capped() && now.capped() && now.cross > was.cross };
}

// "nest 3->6, deep 0->39 lines, steer 1->2, 120->180 lines": each input that changed (all of them on a new function, single values).
inline std::string tangleWhy( const TangleInputs& was, const TangleInputs& now, bool isNew )
{
    std::string out;
    const auto add = [ & ]( std::string_view label, std::uint32_t w, std::uint32_t n, std::string_view unit )
    {
        if( isNew ? n == 0 : w == n )
        {
            return;
        }
        out += out.empty() ? "" : ", ";
        out += label;
        out += isNew ? std::to_string( n ) : std::to_string( w ) + "->" + std::to_string( n );
        out += unit;
    };
    add( "nest ", was.nest, now.nest, "" );
    add( "deep ", was.deep, now.deep, " lines" );
    add( "steer ", was.steer, now.steer, "" );
    add( "cross ", was.cross, now.cross, "" );   // TANGLE-RULE: locals threaded across top-level blocks (0 on a side that did not measure them)
    out += out.empty() ? "" : ", ";
    out += ( isNew || was.loc == 0 || was.loc == now.loc ) ? std::to_string( now.loc ) + " lines" : std::to_string( was.loc ) + "->" + std::to_string( now.loc ) + " lines";
    return out;
}

// The fix each rise calls for, with its lines: a new steering local → split the step that sets it from the branch that reads it; a
// deep rise → extract the largest deep region; a crossing by length alone → split into named phases. At most two, most specific first.
inline std::string tangleFix( const TangleRise& rise, bool isNew, const TangleInputs& now, const TangleDetailFacts& d )
{
    std::vector<std::string> fixes;
    if( ( rise.steer || ( isNew && now.steer > 0 ) ) && !d.steer.empty() )
    {
        const TangleSteerHit& h = d.steer.back();
        fixes.push_back( "split the step that sets " + h.name + " (L" + std::to_string( h.setLine ) + ") from the branch that reads it (L"
                         + std::to_string( h.readLine ) + "), or pass " + h.name + " to a named step" );
    }
    if( ( rise.nest || rise.deep || ( isNew && now.deep > 0 ) ) && !d.humps.empty() )
    {
        const auto widest = std::max_element( d.humps.begin(), d.humps.end(), []( const TangleHumpSpan& a, const TangleHumpSpan& b )
                                              { return a.endLine - a.startLine < b.endLine - b.startLine; } );
        fixes.push_back( "extract the " + std::to_string( widest->endLine - widest->startLine + 1u ) + "-line deep region at L"
                         + std::to_string( widest->startLine ) + "..L" + std::to_string( widest->endLine )
                         + " into a named function, or invert it into guard clauses" );
    }
    if( fixes.empty() )
    {
        fixes.push_back( "split into named phases, an orchestrator of steps that each read locally" );
    }
    std::string out = fixes[0];
    if( fixes.size() > 1 )
    {
        out += "; " + fixes[1];
    }
    return out;
}

// locals= — the steering locals by name, first-read order, at most six then +N.
inline std::string tangleLocals( const TangleDetailFacts& d )
{
    std::string out;
    std::size_t shown = 0;
    for( const TangleSteerHit& h : d.steer )
    {
        if( shown == 6 )
        {
            out += ",+" + std::to_string( d.steer.size() - shown );
            break;
        }
        out += out.empty() ? "" : ",";
        out += h.name;
        ++shown;
    }
    return out;
}

// Each callable key's current inputs: the highest-scoring overload, as computeSnapshot records it.
struct TangleNow
{
    TangleInputs  in;
    NodeId        at   = kNoNode;
    std::uint32_t defs = 0;   // the key's definitions (an overload set shares one key)
};
// capKnown: the baseline recorded block facts. Against one that did not, the overloads are ranked uncapped, as tangleSidesOf compares.
inline gtl::btree_map<std::uint64_t, TangleNow> tangleNowByKey( const IngestResult& ing, const Graph& g, const std::vector<std::uint64_t>& keyByNode,
                                                                bool capKnown )
{
    gtl::btree_map<std::uint64_t, TangleNow> nowByKey;
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        const Symbol& s = ing.symbols[i];
        if( i >= g.canonId.size() || g.canonId[i].empty() || ( s.kind != SymKind::Function && s.kind != SymKind::Method ) )
        {
            continue;
        }
        TangleNow& slot = nowByKey[ keyByNode[i] ];
        ++slot.defs;   // every overload: the body guard's "one definition" reads the baseline's defsBySym, which counts them all
        if( isTestSymbol( ing, i ) )
        {
            continue;   // test code never supplies a key's inputs (record)
        }
        const TangleInputs in = tangleInputsOf( ing, s );
        if( slot.at == kNoNode || ( capKnown ? tangleOutranks( in, slot.in ) : tangleOutranks( tangleWithoutCap( in ), tangleWithoutCap( slot.in ) ) ) )
        {
            slot.in = in;
            slot.at = i;
        }
    }
    gtl::erase_if( nowByKey, []( const auto& kv ) { return kv.second.at == kNoNode; } );   // keys with test overloads only
    return nowByKey;
}

// A key's baseline inputs: its record, else (under every recording bar) only its nesting is known.
inline TangleInputs tangleBaseInputs( const Snapshot& base, std::uint64_t key )
{
    TangleInputs was;
    if( base.tangleBySym.contains( key ) )
    {
        was = recordedTangle( base.tangleBySym, base.tangleCapBySym, key );
    }
    else if( const auto nest = base.nestBySym.find( key ); nest != base.nestBySym.end() )
    {
        was.nest = nest->second;   // no record: under the nesting bar, 50 lines or fewer, no deep line, no steering local
    }
    return was;
}

// The re-walk of ONE function for its row's fix= and locals= (ingest.h tangleDetailOf), reading each file once across a key-ordered pass.
struct TangleDetailReader
{
    const IngestResult& ing;
    std::string         fileBytes;
    std::uint32_t       fileOf = 0xFFFFFFFFu;
    TangleDetailFacts   of( const Symbol& s )
    {
        if( s.fileId != fileOf )
        {
            fileOf    = s.fileId;
            fileBytes = docparse::detail::readWholeFile( diskPath( ing, s.fileId ) ).value_or( std::string() );
        }
        return tangleDetailOf( fileBytes, diskPath( ing, s.fileId ), s.sigStartByte, s.endByte );
    }
};

// What made a row over the bar (QD-LESSONS-2, owner 11-21): the function is new or crossed the bar (rule (b)); already over it,
// its score grew against the range base (the RATCHET, QD-RATCHET-BASE); or an input rose by the rise rule while the score did
// not grow. The caller has already left out a function under the bar now.
enum class TangleCause : std::uint8_t
{
    None,      // over the bar before and after, the score did not grow and nothing rose: no row
    New,       // a new function at or over the bar
    Crossed,   // under the bar at the baseline, at or over it now
    Grew,      // over the bar at the baseline and the score is higher now (a tenth is enough: log-length scaling keeps steps small)
    Rose,      // over the bar at the baseline, the score not higher, an input rose (nest +1, deep +kTangleDeepRise, a steering local)
};
inline TangleCause tangleCauseOf( bool isNew, std::uint32_t was10, std::uint32_t now10, const TangleRise& rise ) noexcept
{
    if( isNew )
    {
        return TangleCause::New;
    }
    if( was10 < kTangleBar10 )
    {
        return TangleCause::Crossed;
    }
    if( now10 > was10 )
    {
        return TangleCause::Grew;
    }
    return rise.any() ? TangleCause::Rose : TangleCause::None;
}

// The inputs that grew at all (the fix= reading of a ratchet row, whose growth can be under the rise rule's steps).
inline TangleRise tangleGrowth( const TangleInputs& was, const TangleInputs& now ) noexcept
{
    return { now.nest > was.nest, now.deep > was.deep, now.steer > was.steer, now.cross > was.cross };
}

// What gates (owner 11-21): rule (b), a new function at or over the bar or one that crossed it, and the ratchet, a function over the
// bar whose score grew against the range base — except a moved body (its code is not new; the re-census found no such row). Test
// code is never judged at all (judge; the census's test-harness mains were its false class, and QD-ENTRY-CEILING exempts
// test drivers the same way). A row of a rising input whose score did not grow stays sev="minor". Expected effect (replay 11-21): a
// change that grows buildGraph, serialize or captureTagsFacts by a tenth blocks until it is acked or the function is split.
inline bool tangleCauseGates( TangleCause cause, bool moved ) noexcept
{
    return ( cause == TangleCause::New || cause == TangleCause::Crossed || cause == TangleCause::Grew ) && !moved;
}

// A row's gate after its language's TangleLang::gate (tanglelang.h; owner 12-15): a row the cause would gate, in a Minor language, is reported
// minor with the reason as a why= tail — the walk does not yet tell flat dispatch and independent pockets from tangle there.
struct TangleGateCall
{
    bool        gates = false;
    std::string minorWhy;   // "" unless the language demoted a gating row
};
inline TangleGateCall tangleGateOf( TangleCause cause, bool moved, Lang lang )
{
    if( !tangleCauseGates( cause, moved ) )
    {
        return {};
    }
    const TangleLang& row = tangleLang( lang );
    if( row.gate != TangleGate::Minor )
    {
        return { true, {} };
    }
    return { false, std::string( "; minor: tangle does not gate for lang=" ) + langTag( lang ) + " yet, " + std::string( row.minorWhy ) };
}

// QD-CREDIT-ROW for tangle (STAGE0 2.5): over the bar at the baseline, an input fell by the rise rule (tangleRise read backwards) and none rose, and the score is lower.
inline bool tangleCredited( const TangleInputs& was, const TangleInputs& now ) noexcept
{
    // The rise rule read backwards (a level past the free ones, kTangleDeepRise deep lines, a steering local): a credit is as big a
    // step as a row. Replay 11-19: "an input fell" alone credited buildGraph 56.9 -> 56.8 for one deep line.
    return tangleScore10( was ) >= kTangleBar10 && tangleRise( now, was ).any() && !tangleRise( was, now ).any() && tangleScore10( now ) < tangleScore10( was );
}

// D4 (QD-RATCHET-BASE: a facet, never a row of its own): each tangle row on a function that existed at the baseline, against its best
// since the reference point (`bestSince` over those rows' files only). When the score is above that best AND an input rose over
// its minimum by the rise rule, the row gets ratchet="<ref>" and why= adds "best since <ref>: ...": the context of a function that
// crept up across merges. Whether a function is judged at all is the range base's question (tangleCauseOf); replay 11-21: four of the
// nine rows the tag-best compare made on its own were functions this change did not grow (buildGraph twice, serialize, and a
// captureTagsFacts that fell 29.2 -> 29.1). A key the history never held (created after the tag) is not judged.
inline void appendTangleRatchet( std::vector<Regression>& regs, const IngestResult& ing,
                                 const std::vector<std::pair<std::uint64_t, const TangleNow*>>& rowed, const gtl::btree_map<std::uint64_t, std::size_t>& rowOfKey,
                                 std::string_view root, const BestSinceSource& bestSince, DeltaNotes::Ratchet& ratchet )
{
    std::vector<std::string> paths;
    paths.reserve( rowed.size() );
    for( const auto& [ key, nowOfKey ] : rowed )
    {
        paths.emplace_back( relForHash( ing.files[ ing.symbols[ nowOfKey->at ].fileId ], root ) );
    }
    rw::sortutil::sortUnique( paths );
    const BestSinceStore store = bestSince( paths );
    ratchet.ref                = store.ref;
    ratchet.unread             = store.unread;
    ratchet.cut                = store.cut;
    if( store.ref.empty() )
    {
        return;
    }
    for( const auto& [ key, nowOfKey ] : rowed )
    {
        const BestSinceRow* row = store.find( key );
        const auto          at  = rowOfKey.find( key );
        if( row == nullptr || at == rowOfKey.end() )
        {
            continue;
        }
        ++ratchet.judged;
        const TangleBest best = unpackTangleBest( row->value );
        if( tangleScore10( nowOfKey->in ) <= best.score10 || !tangleRise( best.minima, nowOfKey->in ).any() )
        {
            continue;
        }
        Regression& r = regs[ at->second ];
        r.facet       = store.ref;
        r.why        += "; best since " + store.ref + ": " + tangleWhy( best.minima, nowOfKey->in, /*isNew=*/false );
    }
}

// Judge: the rows, appended to `rows`. `origin` is computeDelta's own (existed, moved, the locator), so a tangle row's origin= reads exactly
// as every other per-symbol kind's. Also the tangle credits (`improved`) and, with a `bestSince` source, the D4 facet on the rows
// (appendTangleRatchet, its disclosure in `ratchet`).
// Judged only when the kind is selected (computeDelta asks) and against a floor that recorded the tangle inputs — an older sidecar or blob has none, and
// reading every function as new would bury the answer in rows that are not about this change.
// QD-RATCHET-BASE — a score moves only when the code does. Both sides are scored by ONE rule: against a floor recorded without the
// block facts (an older sidecar or blob: tangleCapKnown false) the head's inputs are taken without them too. And a function whose body
// is the very body the floor recorded (QD-RENAME-IDENTITY's identity, one definition on each side) is not judged at all: whatever
// moved its reading was the measurement, not the code, so it earns no row and no credit.
inline bool tangleBodyUnchanged( const Snapshot& base, std::uint64_t key, const TangleNow& now, const std::vector<std::uint64_t>& nowBody ) noexcept
{
    if( now.defs != 1 || now.at >= nowBody.size() || nowBody[ now.at ] == 0 )
    {
        return false;
    }
    const auto defs = base.defsBySym.find( key );
    const auto cid  = base.bodyCidBySym.find( key );
    return defs != base.defsBySym.end() && defs->second == 1 && cid != base.bodyCidBySym.end() && cid->second == nowBody[ now.at ];
}

// The two sides of a key's compare, scored by one rule (QD-RATCHET-BASE): uncapped both when the floor has no block facts.
struct TangleSides
{
    TangleInputs  was, now;
    std::uint32_t was10 = 0, now10 = 0;
};
inline TangleSides tangleSidesOf( const Snapshot& base, std::uint64_t key, const TangleInputs& head )
{
    TangleSides out{ tangleBaseInputs( base, key ), head };
    if( !base.tangleCapKnown )
    {
        out.was = tangleWithoutCap( out.was );
        out.now = tangleWithoutCap( out.now );
    }
    out.was10 = tangleScore10( out.was );
    out.now10 = tangleScore10( out.now );
    return out;
}
// Whether a key is judged at all: not when no row and no credit can come of it (under the bar now and new or under it then), not test
// code (filter.h isTestSymbol: a test path — test/, tests/, __tests__/, test_*, *_test.*, … — or an in-file test scope; TANGLE-RULE F5:
// the labelled census's test-harness mains and integration helpers were its false class; bench/ is not test code), and not the body
// the floor recorded (`nowBody`: the head's body identity per node, MoveIdentities::body).
inline bool tangleJudged( const IngestResult& ing, const Snapshot& base, std::uint64_t key, const TangleNow& now, const TangleSides& sides, bool isNew,
                          const std::vector<std::uint64_t>& nowBody )
{
    if( sides.now10 < kTangleBar10 && ( isNew || sides.was10 < kTangleBar10 ) )
    {
        return false;
    }
    if( isTestSymbol( ing, now.at ) )
    {
        return false;
    }
    return isNew || !tangleBodyUnchanged( base, key, now, nowBody );
}

inline void judge( const IngestResult& ing, const Graph& g, const Origin& origin, std::string_view root, const BestSinceSource& bestSince,
                   std::vector<Improvement>& improved, DeltaNotes::Ratchet& ratchet, std::vector<Regression>& rows )
{
    PROFILE_SCOPE_DESCRIBE( "qd delta: tangle_kind::judge" );
    const Snapshot&                   base    = origin.base();
    const std::vector<std::uint64_t>& nowBody = origin.moveIds().body;
    if( !base.tangleKnown )
    {
        return;
    }
    const gtl::btree_map<std::uint64_t, TangleNow> nowByKey = tangleNowByKey( ing, g, origin.keys(), base.tangleCapKnown );
    TangleDetailReader                             detailOf{ ing };
    gtl::btree_map<std::uint64_t, std::size_t>     rowOfKey;     // the row this pass emitted for a key (the ratchet adds its facet there)
    std::vector<std::pair<std::uint64_t, const TangleNow*>> rowed;   // the rows on functions that existed at the baseline (D4 reads their history)
    for( const auto& [ key, best ] : nowByKey )
    {
        const bool        isNew = !origin.existed( key );
        const TangleSides sides = tangleSidesOf( base, key, best.in );
        if( !tangleJudged( ing, base, key, best, sides, isNew, nowBody ) )
        {
            continue;
        }
        const auto& [ was, now, was10, now10 ] = sides;
        if( !isNew && tangleCredited( was, now ) )
        {
            improved.push_back( improvementAt( kName, g.canonId[ best.at ], was10, now10, ing, best.at, root ) );
        }
        if( now10 < kTangleBar10 )
        {
            continue;   // under the bar now: no row, whatever it was
        }
        const TangleRise  rise  = tangleRise( was, now );
        const TangleCause cause = tangleCauseOf( isNew, was10, now10, rise );
        if( cause == TangleCause::None )
        {
            continue;   // already over the bar and nothing rose: the change did not make it so
        }
        const bool              moved  = isNew && origin.isMoved( best.at );
        const TangleGateCall    gate   = tangleGateOf( cause, moved, ing.symbols[ best.at ].lang );
        const TangleDetailFacts detail = detailOf.of( ing.symbols[ best.at ] );
        Regression r{ std::string( kName ), g.canonId[ best.at ], isNew ? 0u : was10, now10, key, /*isMinor=*/!gate.gates, {}, isNew, moved };
        r.why    = tangleWhy( was, now, isNew ) + gate.minorWhy;
        r.fix    = tangleFix( cause == TangleCause::Grew ? tangleGrowth( was, now ) : rise, isNew, now, detail );
        r.locals = tangleLocals( detail );
        rowOfKey[ key ] = rows.size();
        rows.push_back( std::move( r ) );
        origin.stamp( rows, best.at );
        if( !isNew )
        {
            rowed.emplace_back( key, &best );
        }
    }
    if( bestSince && !rowed.empty() )
    {
        appendTangleRatchet( rows, ing, rowed, rowOfKey, root, bestSince, ratchet );
    }
}

// QD-TANGLE — emitted only when a tangle row is in the document.
inline constexpr const char* kLegend =
    "a tangle row GATES when the function is new, crossed the bar or its score grew while over it (not a moved body, not test "
    "code); a row an input rose on while the score did not grow is sev=\"minor\". was= and now= are the score S = T x log2(loc/50), "
    "T = nesting levels past 3 + deep%/5 + steering locals per 100 lines (deep%: the share of lines inside regions at nesting 4+, "
    "short arms of a flat switch or else-if chain of 4+ arms left out); bar= 6. Length only AMPLIFIES: a function of 50 lines or "
    "fewer, a long flat body and an orchestrator of named steps all score 0. A row means the change made it so: the function is "
    "new, crossed the bar, its score grew against the baseline while over the bar (the ratchet: a tenth counts), or an input rose "
    "(nesting +1, deep lines +5, a new steering local); why= names the inputs that changed, fix= the "
    "shape the rise calls for with its lines, locals= the steering locals: a primitive local written again after its "
    "declaration and read by a branch condition 10 or more statements after that write. "
    "In Swift, Kotlin, Dart, PHP, Ruby, Bash, GDScript, Elixir, Clojure, Lua and Zig a tangle row that would gate is sev=\"minor\" "
    "instead and never exits 2 (why= ends \"minor: tangle does not gate for lang=... yet\"): there a flat switch or else-if "
    "dispatch and independent top-level loops can still rate over the bar. ";

// D4 — present when the ratchet read its reference point (ratchet_ref= on the root). A ratchet= facet needs that read, so this one
// sentence defines both.
inline constexpr const char* kRatchetLegend =
    "ratchet_ref= is the reference point the tangle rows' history read, the last tag reachable from HEAD: each tangle row on a function "
    "that existed at the baseline is compared with its BEST since that tag (the lowest of each input and of the score over every first-parent "
    "version since it, or since the function's creation); ratchet_judged= counts those that had history, ratchet_unread= versions "
    "that could not be measured, ratchet_cut=\"1\" that only the 512 newest versions were read. ratchet=\"TAG\" on a tangle row: "
    "the score is above its best since TAG and an input rose over its minimum by the rise rule, so a function that crept up across "
    "changes says so; why= then adds \"best since TAG: ...\". A facet only: it makes no row and changes no severity. ";

}   // namespace tangle_kind
}   // namespace quality
}   // namespace rw
