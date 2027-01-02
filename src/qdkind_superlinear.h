#pragma once
#if !defined( RIPWIRE_QUALITY_TU )
#error "qdkind_superlinear.h is a SECTION of src/quality.h's translation unit - include it only from quality.h (see the kind-sections note there)"
#endif

// qdkind_superlinear.h — the super-linear kind of --quality-delta in its own header (QD-KINDS step 6b): its site reader, what it
// records into the snapshot, how it judges a delta, and its legend. One site per costed operation (or inner loop) whose order
// is N^2 or more inside one function: the engine is loopfacts.h (one token reader driven by looplang.h's per-language tables)
// and the order lattice order.h. Its own kind, ack namespace and snapshot records; report-only in stage 1, never gating.
// It reopens `namespace rw::quality` below Origin, sees every type quality.h declared above its include, and adds no API
// beyond `superlinear_kind`. Still in quality.h: the site record (Snapshot::superLinearSites + superLinearKnown, the blob and
// sidecar I/O), the kill-switch key (superLinearOffKey), the row key (superLinearRowKey) and the stale-ack rule
// (staleForSuperLinear), which reads it.

namespace rw
{
namespace quality
{
namespace superlinear_kind
{

inline constexpr std::string_view kName = "super-linear";

// A site's identity: the kind and its text (the order token, the operation, the loop heads that multiply it). Never one of
// the two reserved file-record values (0, 1).
inline std::uint64_t siteValue( std::string_view text )
{
    std::string id( kName );
    id.push_back( '\0' );
    id.append( text );
    const std::uint64_t h = fnv1a64( id );
    return h <= kDefectFileUnreadable ? h + 2 : h;
}

// One current-side site: the record and its listing key (order, tier, size band with the file path folded in, byte-op flag).
struct SiteAt
{
    DefectSiteAt    at;
    order::RankKey  listKey;
};

// One file the scan reads: its language's table, and whether its sites band Small.
struct ScanTarget
{
    std::uint32_t              file;
    const loopfacts::LoopLang* table;
    bool                       smallFile;   // SL-RANK: a test/bench file's sites band Small
};

// The files to read, in id order: the baseline ones that hold a definition and whose language has a table that is on.
inline std::vector<ScanTarget> scanTargets( const IngestResult& ing, std::string_view root, const std::vector<char>* fileInBaseline, const SymbolsByFile& byFile )
{
    std::vector<ScanTarget>             targets;
    std::array<std::int8_t, kLangCount> killed;
    killed.fill( -1 );   // per language: -1 not asked yet, 0 on, 1 the kill switch names its table
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        if( !fileIsInBaseline( fileInBaseline, f ) || f >= byFile.size() || byFile[f].empty() )
        {
            continue;
        }
        const std::string_view           rel   = relForHash( ing.files[f], root );
        const Lang                       lang  = langOfPath( rel );
        const loopfacts::LoopLang* const table = loopfacts::loopLangOf( lang );
        if( table == nullptr || table->status == loopfacts::Status::Off )
        {
            continue;
        }
        const std::size_t li = static_cast<std::size_t>( lang );
        if( li < killed.size() && killed[li] < 0 )
        {
            killed[li] = qualityOffNames( std::string( "super-linear:" ) + langTag( lang ) ) ? 1 : 0;   // once per language, not per file
        }
        if( li < killed.size() && killed[li] == 0 )
        {
            targets.push_back( { f, table, pathTierOf( rel ) == PathTier::TestOrBench } );
        }
    }
    return targets;
}

// One file's sites, in the scanner's order. An unreadable file holds no site on this side; the other side reads it the same way.
inline std::vector<SiteAt> sitesOfFile( const IngestResult& ing, std::string_view root, const ScanTarget& target, const SymbolsByFile& byFile, const DefSpansByFile& spans )
{
    const std::uint32_t              f = target.file;
    std::vector<SiteAt>              out;
    const std::optional<std::string> bytes = docparse::detail::readWholeFile( diskPath( ing, f ) );
    if( !bytes )
    {
        return out;
    }
    const std::string_view         src = *bytes;
    std::vector<defectshape::Span> fnSpans;
    for( NodeId i : byFile[f] )
    {
        const Symbol& s = ing.symbols[i];
        if( ( s.kind == SymKind::Function || s.kind == SymKind::Method ) && s.endByte <= src.size() )
        {
            fnSpans.push_back( { s.sigStartByte, s.endByte } );
        }
    }
    loopfacts::ScanStats                   stats;
    const std::vector<loopfacts::LoopSite> sites = loopfacts::scanFile( *target.table, src, fnSpans, stats );
    qscanAdd( qualityScanCounters().loopReads, stats.reads );
    std::vector<std::uint32_t> lineHeads;   // one table per file: a site's line is a binary search, not a count from byte 0
    for( const loopfacts::LoopSite& st : sites )
    {
        const NodeId owner = enclosingDefOf( spans, f, st.startByte );
        if( owner == kNoNode )
        {
            continue;   // a loop at file scope: no definition to anchor it on (stated miss)
        }
        if( lineHeads.empty() )
        {
            lineHeads.push_back( 0 );
            for( std::uint32_t b = 0; b < src.size(); ++b )
            {
                if( src[b] == '\n' )
                {
                    lineHeads.push_back( b + 1 );
                }
            }
        }
        const auto          lineIt = rw::sortutil::upperBound( lineHeads, st.startByte );
        const std::uint32_t line   = static_cast<std::uint32_t>( lineIt - lineHeads.begin() );
        SiteAt              rec;
        rec.at      = { { qualityKey( ing, owner, root ), siteValue( st.text ) }, owner, f, line, st.call, st.why, 0 };
        rec.listKey = st.rank;
        if( target.smallFile )
        {
            rec.listKey.band = order::SizeBand::Small;
        }
        out.push_back( std::move( rec ) );
    }
    return out;
}

// Every super-linear site of the baseline files (all files when null), sorted by (anchor, site). Files of a language with
// no table, or whose table is off, are not read. The files are scanned on the walk's workers and joined in id order.
inline std::vector<SiteAt> sitesOf( const IngestResult& ing, std::string_view root, const std::vector<char>* fileInBaseline )
{
    if( qualityOffNames( "super-linear" ) )
    {
        return {};
    }
    PROFILE_SCOPE_DESCRIBE( "qd: super-linear sites (one read per file, on the workers)" );
    const SymbolsByFile              byFile  = symbolsByFileInIdOrder( ing, []( const Symbol& s ) { return s.endByte > s.sigStartByte && s.kind != SymKind::ModuleScope; } );
    const DefSpansByFile             spans   = defSpansByFile( ing, byFile );   // the file's defs once, not once per site (defectSitesOf's row 3)
    const std::vector<ScanTarget>    targets = scanTargets( ing, root, fileInBaseline, byFile );
    std::vector<std::vector<SiteAt>> sitesPerFile( targets.size() );
    scanFilesOnWorkers( ing, targets.size(), fileWalkCounts().pooledLoops, [ & ]( std::size_t k ) { sitesPerFile[k] = sitesOfFile( ing, root, targets[k], byFile, spans ); } );
    std::vector<SiteAt> out = concatInFileOrder( sitesPerFile );
    std::stable_sort( out.begin(), out.end(), []( const SiteAt& a, const SiteAt& b ) { return a.at.key < b.at.key; } );
    return out;
}

// Record: the snapshot's part — every site of order N^2 or more in the baseline files, keyed like a defect site (anchor +
// identity), and whether the kind ran (a baseline written with the kill switch on records it did not, and judges no row).
inline void record( const IngestResult& ing, std::string_view root, const std::vector<char>* fileInBaseline, Snapshot& part )
{
    const std::vector<SiteAt> sites = sitesOf( ing, root, fileInBaseline );
    part.superLinearSites.resize( sites.size() );
    std::ranges::transform( sites, part.superLinearSites.begin(), &DefectSiteAt::key, &SiteAt::at );
    part.superLinearKnown = !qualityOffNames( "super-linear" );
}

// Judge: the kind's delta pass: per anchor, a site the baseline anchor does not hold as often (and the tree does not
// hold as often either: a site that moved between definitions is not new) makes ONE row, naming the highest-order new site
// (p= its line, call= its operation, why= its order, drivers and tier). A rise (2 -> 3) is a new site value (one more loop
// head in its identity), so it prints as a new site; the order the baseline held is not named (D16 case 2 is not done in
// stage 1). Report-only: never gating (isMinor).
inline void judge( const IngestResult& ing, const Graph& g, const Origin& origin, std::string_view root, std::vector<Regression>& rows )
{
    const Snapshot& base = origin.base();
    if( !base.superLinearKnown )
    {
        return;   // a baseline that did not record the kind (written before it, or with it off) judges no super-linear row
    }
    const std::vector<SiteAt> now = sitesOf( ing, root, nullptr );
    if( now.empty() )
    {
        return;
    }
    std::vector<std::uint64_t> baseVals, nowVals;
    for( const DefectSiteKey& d : base.superLinearSites )
    {
        baseVals.push_back( d.site );
    }
    for( const SiteAt& d : now )
    {
        nowVals.push_back( d.at.key.site );
    }
    std::sort( baseVals.begin(), baseVals.end() );
    std::sort( nowVals.begin(), nowVals.end() );
    const auto countIn = []( const auto& v, const auto& x )
    {
        const auto r = rw::sortutil::equalRange( v.begin(), v.end(), x );
        return static_cast<std::uint32_t>( r.second - r.first );
    };
    HashMap<std::uint64_t, std::uint32_t> excess;   // per identity: how many more the tree holds now than at the baseline
    excess.reserve( now.size() );
    for( std::size_t k = 0; k < nowVals.size(); )
    {
        const std::uint32_t nN = countIn( nowVals, nowVals[k] );
        const std::uint32_t nB = countIn( baseVals, nowVals[k] );
        if( nN > nB )
        {
            excess[ nowVals[k] ] = nN - nB;
        }
        k += nN;
    }
    std::vector<std::pair<std::size_t, order::RankKey>> listed;   // SL-RANK: each row's index in rows and its site's key
    for( std::size_t a = 0; a < now.size(); )
    {
        const std::uint64_t anchor = now[a].at.key.anchor;
        std::size_t         e      = a;
        while( e < now.size() && now[e].at.key.anchor == anchor )
        {
            ++e;
        }
        const SiteAt*            best   = nullptr;
        std::uint32_t            nNew   = 0;
        std::vector<std::uint64_t> vals;
        for( std::size_t k = a; k < e; )
        {
            const DefectSiteKey key = now[k].at.key;
            std::size_t         r   = k;
            while( r < e && now[r].at.key == key )
            {
                vals.push_back( key.site );
                ++r;
            }
            const std::uint32_t headA = static_cast<std::uint32_t>( r - k );
            const std::uint32_t baseA = countIn( base.superLinearSites, key );
            const auto          ex    = excess.find( key.site );
            if( headA > baseA && ex != excess.end() && ex->second > 0 )
            {
                ex->second -= std::min( ex->second, headA - baseA );
                ++nNew;
                for( std::size_t i = k; i < r; ++i )
                {
                    const SiteAt& c = now[i];
                    if( best == nullptr || std::tuple( order::orderIndex( c.listKey.order ), best->listKey.tier, best->at.line )
                                               > std::tuple( order::orderIndex( best->listKey.order ), c.listKey.tier, c.at.line ) )
                    {
                        best = &c;   // the highest order, then the stronger tier (T1 before T2), then the earliest line
                    }
                }
            }
            k = r;
        }
        a = e;
        if( best == nullptr )
        {
            continue;
        }
        std::uint32_t was = 0;
        const auto    lo  = rw::sortutil::lowerBound( base.superLinearSites.begin(), base.superLinearSites.end(), DefectSiteKey{ anchor, 0 } );
        for( auto it = lo; it != base.superLinearSites.end() && it->anchor == anchor; ++it )
        {
            ++was;
        }
        std::string why = best->at.why;
        if( nNew > 1 )
        {
            why.append( "; +" ).append( std::to_string( nNew - 1 ) ).append( " more new site" ).append( nNew > 2 ? "s" : "" ).append( " here" );
        }
        const NodeId      owner = best->at.owner;
        const std::string rel( relForHash( ing.files[ best->at.fileId ], root ) );
        const std::string sym = ( owner < g.canonId.size() && !g.canonId[owner].empty() ) ? g.canonId[owner] : rel;
        rows.push_back( { std::string( kName ), sym, was, static_cast<std::uint32_t>( vals.size() ), superLinearRowKey( anchor, vals ), /*isMinor=*/true, {},
                          !origin.existed( anchor ) } );
        rows.back().path = rel;
        rows.back().line = best->at.line;
        rows.back().call = std::string( best->at.call );
        rows.back().why  = std::move( why );
        listed.push_back( { rows.size() - 1, best->listKey } );
    }
    // SL-RANK: the kind lists by its sites' keys (byte op, tier, size band, order), then path and line. Reorder only.
    std::stable_sort( listed.begin(), listed.end(), [ &rows ]( const auto& x, const auto& y )
    {
        if( order::rankLess( x.second, y.second ) || order::rankLess( y.second, x.second ) )
        {
            return order::rankLess( x.second, y.second );
        }
        return std::tie( rows[x.first].path, rows[x.first].line ) < std::tie( rows[y.first].path, rows[y.first].line );
    } );
    for( std::size_t i = 0; i < listed.size(); ++i )
    {
        rows[ listed[i].first ].listOrder = static_cast<std::uint32_t>( i + 1 );
    }
}

// Emitted only when a super-linear row is in the document (the fifteenth kind, report-only in stage 1): what multiplies,
// the order alphabet, call=, and what stage 1 does not read. docs/SUPERLINEAR_IDIOMS.md holds the per-language idioms.
inline constexpr const char* kLegend =
    "super-linear (report-only, never gates): work inside a loop that grows faster than linearly in a container the code "
    "can grow - a scan (find, count, erase, contains, an insert at the front, a copy or a substring of the whole) or an inner "
    "loop, repeated on each trip of an enclosing loop over the same or a growing container. The order is N^k: k is the "
    "operation's own cost plus each enclosing loop whose trip does not hand it a fresh piece; one sort (N log N) is never a "
    "row. why= is the order token (N^2, N^2 log N, N^3, N^3 log N, N^4+), the containers outer to inner (\"grows in the "
    "loop\" when the loop appends to it), then what repeats; call= the repeated operation (loop: an inner loop, or the "
    "callback algorithm it names). A row names a shape, not a measured cost: a container that stays small keeps it cheap. "
    "Fix: hoist the invariant work out of the loop, index the container once before it (a hash set or map), or walk the "
    "smaller side; or ack the row with why the input stays small. Stage 1 reads one function's own loops in C and C++: a "
    "loop in a caller, a callee's own cost, and a site whose every container is a parameter (its size is the caller's) "
    "are not rows. ";

}   // namespace superlinear_kind
}   // namespace quality
}   // namespace rw
