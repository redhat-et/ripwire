#pragma once
// packescalate.h — R11 (PLAN_RESEARCH_AGENT_CODING_2026-12-18): --pack-task serves the FILE when its head concentrates in one.
//
// THE EVIDENCE. Yang et al., "Skip the Compressor" (arXiv 2610.21073): budget-matched, coding agents fixed +6.3 more issues from
// ~1.7 whole files than from the best intra-line compressor, through the patch apply rate (98.0% vs 70.7%); deleting 20% of the
// tokens INSIDE lines cost ~9.7 points while cutting whole lines cost about nothing. VITAL-RAG (ICLR 2027 submission Hm8hHTDcyZ):
// allocate by code object, ordered by relevance per token. So: whole units, a whole file when the head is in one, never a cut
// inside a line.
//
// THE RULE, fixed before any measurement (docs/METHODOLOGY.md §1: the gate before the code it measures).
//   * CONCENTRATED: of the first kConcHeadRows body candidates (packTaskBodyCandidates' order: the key body, then the top
//     positive-score heads), at least kConcMinRows sit in the KEY BODY'S file. The key body must be one of them: a view that
//     dropped the row the bundle ranks first would trade the head for a guess.
//   * ESCALATED: the bundle keeps today's key body <b> (whole, with its <calls>, byte for byte) and, after it, serves the REST of
//     that file in an <fv> element, the key body's own lines marked in place as <kb l= e=/>:
//       - whole="1": every other line verbatim as <v l= e=> runs, when they fit what the budget leaves;
//       - else whole symbols of that file, chosen head rows first (rank order), then the file's other positive-score symbols by
//         relevance per token (rank / bytes), each whole or not at all; served in line order as <b … lines=FIRST-LAST> runs of
//         whole lines, every elided run between them marked <gap l= e=/>. Never a partial line.
//     It fires only when the key body was served whole and the rest holds something (whole="1") or at least one more whole symbol
//     fits (kMinViewSymbols counts the key); otherwise the bundle keeps today's one key body, byte for byte.
//   * DISCLOSED: <bodies … file_view="1"> and <fv p= lines=S/N conc=H/K whole= [shown_syms= syms_total= syms_capped=]> — conc= is the
//     trigger's count, lines= the line ranges the view itself serves of the file's N, syms_total= the file's other positive-score
//     symbols considered, syms_capped=1 when one of them is neither served nor inside a served run; every elided run is a
//     <gap l= e=/> naming its exact lines. Its reading rides the legend present-only (compactlegend.h `conc`).
//
// THE KNOB. RIPWIRE_PACK_FILE_VIEW=0 turns it off (the opt-out), =1 on; unset takes kPackFileViewDefaultOn (ON since 2026-12-18). It is read per answer, so an
// A/B arm is one environment variable (bench/packview/run_packview.py).
#include "declwrap.h"   // declStartByte — a view span starts where the served body does (a decorator, `export`, `template<…>`)
#include "filetext.h"
#include "infra/blanktext.h"   // hasVisibleContent — the one "renders nothing" test
#include "infra/envnumber.h"
#include "infra/sortutil.h"
#include "model.h"
#include "serialize.h"   // appendCdataSafe / xmlScrubIsLossy / redactBodyDisclosed / appendBodyFidelityAttrs / defEndLine / lensRowPath

#include <algorithm>
#include <iterator>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw::packescalate
{

inline constexpr std::size_t kConcHeadRows   = 5;   // the head the concentration test reads
inline constexpr std::size_t kConcMinRows    = 3;   // ... and how many of it must share the key body's file
inline constexpr std::size_t kMinViewSymbols = 2;   // a view of one symbol is the key body again: keep today's bytes
inline constexpr bool        kPackFileViewDefaultOn = true;    // ON (owner 2026-12-18, lane5 memo: +14 pts strict at 16K); =0 opts out

inline bool fileViewOn() noexcept
{
    const EnvNumber e = readEnvNumber( "RIPWIRE_PACK_FILE_VIEW" );
    if( e.isZero() )
    {
        return false;
    }
    return e.parsed ? true : kPackFileViewDefaultOn;
}

struct Concentration
{
    std::uint32_t fileId = UINT32_MAX;
    std::uint32_t hits   = 0;   // head rows in fileId
    std::uint32_t of     = 0;   // head rows read
    bool isSet() const noexcept { return fileId != UINT32_MAX; }
};

// `head` is packTaskBodyCandidates' order: the key body first.
inline Concentration findConcentration( const IngestResult& ing, std::span<const NodeId> head ) noexcept
{
    Concentration c;
    if( head.empty() || head.front() >= ing.symbols.size() )
    {
        return c;
    }
    const std::size_t   n   = std::min( head.size(), kConcHeadRows );
    const std::uint32_t fid = ing.symbols[ head.front() ].fileId;
    std::uint32_t       hits = 0;
    for( std::size_t k = 0; k < n; ++k )
    {
        hits += ( head[ k ] < ing.symbols.size() && ing.symbols[ head[ k ] ].fileId == fid ) ? 1u : 0u;
    }
    if( hits >= kConcMinRows && fid < ing.files.size() && !isDocLang( ing.symbols[ head.front() ].lang ) )
    {
        c.fileId = fid;
        c.hits   = hits;
        c.of     = std::uint32_t( n );
    }
    return c;
}

// One whole-line span of the file: lines [first, last], 1-based inclusive, and the bytes [byteBegin, byteEnd) they are; the
// definition itself is [defBegin, defEnd) inside them (the served body's bytes: declaration start to end).
struct LineSpan
{
    std::uint32_t first = 0, last = 0;
    std::size_t   byteBegin = 0, byteEnd = 0;
    NodeId        id = kNoNode;
    std::size_t   defBegin = 0, defEnd = 0;
};

// A file's bytes and their line starts (filetext.h: no entry past a final newline), which every span is cut from.
struct ViewText
{
    std::string_view               src;
    std::span<const std::uint32_t> starts;
};

// The whole-line span a symbol's definition covers: the line of its DECLARATION's first byte (declwrap.h — a decorator, `export`,
// `template<…>`: where packBodies' served body starts, so a view never repeats a decorator outside <kb/> nor serves a run without
// it) to its last byte's line. first=0 when the index's span does not fit the bytes on disk (a stale or spanless symbol is never
// served from a view).
inline LineSpan symbolLines( const IngestResult& ing, const Symbol& s, const ViewText& text )
{
    const std::string_view               src        = text.src;
    const std::span<const std::uint32_t> lineStarts = text.starts;
    if( lineStarts.empty() || s.endByte <= s.sigStartByte || s.endByte > src.size() )
    {
        return {};
    }
    const auto lineOf = [ & ]( std::size_t byte ) -> std::uint32_t
    {
        return std::uint32_t( rw::sortutil::upperBound( lineStarts.begin(), lineStarts.end(), std::uint32_t( byte ) ) - lineStarts.begin() );
    };
    const std::size_t   declBegin = std::min<std::size_t>( declStartByte( ing, s, src ), s.sigStartByte );
    const std::uint32_t first     = lineOf( declBegin );
    const std::uint32_t last      = lineOf( s.endByte - 1 );
    return LineSpan{ first, last, lineStarts[ first - 1 ], last < lineStarts.size() ? lineStarts[ last ] : src.size(), kNoNode, declBegin, s.endByte };
}

// The key body's <kb/> stands for whole lines, but the bundle's <b> holds only [defBegin, defEnd): the rest of its first and last
// lines must be whitespace, or the mark would drop source that neither the <b> nor the view serves (`int key(){…} int other(){…}`
// on one line). False keeps today's one key body.
inline bool ownsBoundaryLines( const LineSpan& sp, std::string_view src ) noexcept
{
    return !hasVisibleContent( src.substr( sp.byteBegin, sp.defBegin - sp.byteBegin ) ) && !hasVisibleContent( src.substr( sp.defEnd, sp.byteEnd - sp.defEnd ) );
}

// Everything a view is rendered from: the file, its ranking, the head, the byte budget, the escaped p= and the redaction tally.
struct ViewRequest
{
    const IngestResult&            ing;
    FileTextCache&                 texts;
    const Concentration&           conc;
    const std::vector<float>&      rank;
    std::span<const NodeId>        head;
    std::size_t                    budgetBytes = 0;
    std::string_view               pathAttr;
    RedactCounts*                  redact = nullptr;   // nullptr = --no-redact
    bool                           keyCapped = false;   // the caller's key <b> was line-capped: the view serves the key's whole lines too
};

// A view is PRICED by rendering it: every render tallies its redactions into a scratch copy, and only the view the bundle keeps
// commits its tally (a candidate priced and dropped redacted nothing the reader sees).
struct RedactScratch
{
    RedactCounts  counts;
    RedactCounts* tally = nullptr;
    explicit RedactScratch( const RedactCounts* real ) : counts( real != nullptr ? *real : RedactCounts{} ), tally( real != nullptr ? &counts : nullptr ) {}
    RedactScratch( const RedactScratch& )            = delete;   // `tally` points into this object
    RedactScratch& operator=( const RedactScratch& ) = delete;
    // `r`, its redactions tallied here
    ViewRequest request( const ViewRequest& r ) const
    {
        ViewRequest priced = r;
        priced.redact      = tally;
        return priced;
    }
};

struct FileView
{
    std::string         xml;          // the <fv …>…</fv> element; empty when the view does not fire
    std::vector<NodeId> servedSyms;   // the symbols served whole (sorted by id)
    bool                whole = false;
};

// A served run's CDATA, redacted then made CDATA-safe; the fidelity bits accumulate across runs.
inline std::string safeRun( std::string_view raw, RedactCounts* redact, bool& scrubbed, bool& redacted )
{
    std::string body( raw );
    redacted = redactBodyDisclosed( body, redact ) || redacted;
    std::string safe;
    safe.reserve( body.size() );
    appendCdataSafe( body, safe );
    scrubbed = scrubbed || safe.size() != body.size() || xmlScrubIsLossy( body );
    return safe;
}

// The file's other positive-rank symbols, best relevance per byte first (rank / definition bytes; id breaks ties).
inline std::vector<NodeId> byRelevancePerByte( const IngestResult& ing, const std::vector<float>& rank, std::uint32_t fid )
{
    struct Cand { NodeId id; double perByte; };
    std::vector<Cand> cands;
    for( NodeId id = 0; id < ing.symbols.size(); ++id )
    {
        const Symbol& s = ing.symbols[ id ];
        if( s.fileId == fid && rank[ id ] > 0.0f && s.endByte > s.sigStartByte )
        {
            cands.push_back( Cand{ id, double( rank[ id ] ) / double( s.endByte - s.sigStartByte ) } );
        }
    }
    std::ranges::sort( cands, []( const Cand& a, const Cand& b ) { return a.perByte != b.perByte ? a.perByte > b.perByte : a.id < b.id; } );
    std::vector<NodeId> out;
    out.reserve( cands.size() );
    std::ranges::transform( cands, std::back_inserter( out ), &Cand::id );
    return out;
}

// Choose the view's symbols around the key body (served above as the bundle's own <b>, so its span is taken first at no cost): the
// head rows in the file (rank order), then the file's other positive-rank symbols by relevance per byte; each whole or skipped;
// overlapping spans are one unit (the first chosen wins, so the key body's enclosing class or its own methods are never re-served).
struct ViewChoice
{
    std::vector<LineSpan> spans;            // chosen, in choice order: the key body's span first
    std::vector<LineSpan> considered;       // every OTHER candidate with a span, chosen or not
};

// The key body's span (r.head.front(), served whole by the caller as the bundle's own <b>): the view marks it <kb/> and serves around it.
inline LineSpan keySpan( const ViewRequest& r, std::span<const std::uint32_t> lineStarts, std::string_view src )
{
    LineSpan key = symbolLines( r.ing, r.ing.symbols[ r.head.front() ], ViewText{ src, lineStarts } );
    key.id       = r.head.front();
    return key;
}

inline std::string lineRange( std::uint32_t l, std::uint32_t e )
{
    return std::to_string( l ) + "-" + std::to_string( e );
}

// One served symbol run of a partial view, as emitted: <b t= l= p= n= lines=FIRST-LAST><![CDATA[…]]></b>.
inline std::string symbolRun( const ViewRequest& r, const LineSpan& s, std::string_view src, bool& scrubbed, bool& redacted )
{
    std::vector<char> esc;
    const Symbol&     sym = r.ing.symbols[ s.id ];
    return std::string( "<b t=\"" ) + symTag( sym.kind ) + "\" l=\"" + std::to_string( sym.line ) + "\" p=\"" + std::string( r.pathAttr )
         + "\" n=\"" + std::string( escapeXml( sym.name, esc ) ) + "\" lines=\"" + lineRange( s.first, s.last )
         + "\"><![CDATA[" + safeRun( src.substr( s.byteBegin, s.byteEnd - s.byteBegin ), r.redact, scrubbed, redacted ) + "]]></b>";
}

// A capped key's whole lines are a run of its view, priced as SERIALIZED like any other run (runExtra: its gap and lines= share); an
// uncut key is the caller's <b>, free in the view (0). A capped key that alone outgrows the budget leaves no room for another run,
// and renderFileView then refuses the rendered view it measures.
inline std::size_t keyRunBytes( const ViewRequest& r, const LineSpan& key, std::string_view src, std::size_t runExtra )
{
    if( !r.keyCapped )
    {
        return 0;
    }
    RedactScratch scratch( r.redact );
    bool          scrubbed = false, redacted = false;
    return symbolRun( scratch.request( r ), key, src, scrubbed, redacted ).size() + runExtra;
}

inline ViewChoice chooseViewSpans( const ViewRequest& r, std::span<const std::uint32_t> lineStarts, std::string_view src, std::size_t budget )
{
    const LineSpan        key = keySpan( r, lineStarts, src );
    ViewChoice            out;
    std::vector<LineSpan>& chosen = out.spans;
    chosen.push_back( key );
    // each run also adds at most one <gap l= e=/> and one ",L-E" to the open tag's lines=: their bytes at the file's widest line number
    const std::size_t digits   = std::to_string( lineStarts.size() ).size();
    const std::size_t runExtra = 18 + 4 * digits;
    std::size_t           used = keyRunBytes( r, key, src, runExtra );
    const auto tryTake = [ & ]( NodeId id ) -> void
    {
        LineSpan sp = symbolLines( r.ing, r.ing.symbols[ id ], ViewText{ src, lineStarts } );
        if( id == key.id || sp.first == 0 )
        {
            return;
        }
        sp.id = id;
        if( std::ranges::none_of( out.considered, [ & ]( const LineSpan& c ) { return c.id == id; } ) )
        {
            out.considered.push_back( sp );
        }
        const bool overlaps = std::ranges::any_of( chosen, [ & ]( const LineSpan& c ) { return sp.first <= c.last && c.first <= sp.last; } );
        if( overlaps || used + ( sp.byteEnd - sp.byteBegin ) > budget )
        {
            return;   // the raw lines alone do not fit: never rendered to be priced
        }
        // priced as SERIALIZED: appendCdataSafe splits each "]]>" (+12 B), and the wrapper carries the escaped p= and n=
        RedactScratch     scratch( r.redact );
        bool              scrubbed = false, redacted = false;
        const std::size_t cost     = symbolRun( scratch.request( r ), sp, src, scrubbed, redacted ).size() + runExtra;
        if( used + cost <= budget )
        {
            used += cost;
            chosen.push_back( sp );
        }
    };
    for( const NodeId id : r.head.first( std::min( r.head.size(), kConcHeadRows ) ) )
    {
        if( r.ing.symbols[ id ].fileId == r.conc.fileId )
        {
            tryTake( id );
        }
    }
    for( const NodeId id : byRelevancePerByte( r.ing, r.rank, r.conc.fileId ) )
    {
        tryTake( id );
    }
    return out;
}

inline constexpr std::size_t kViewWrapBytes = 160;   // the <fv …></fv> tag pair and its attributes, reserved while choosing; the
                                                     // rendered view is then priced whole against the budget

inline std::string viewOpen( const ViewRequest& r, std::string_view lines, std::uint32_t nLines )
{
    return "<fv p=\"" + std::string( r.pathAttr ) + "\" lines=\"" + std::string( lines ) + "/" + std::to_string( nLines ) + "\" conc=\""
         + std::to_string( r.conc.hits ) + "/" + std::to_string( r.conc.of ) + "\"";
}

// <kb l= e=/>: the key body's lines, at their place in the file; the bundle serves them whole as its <b> just before the view
inline std::string keyMark( const LineSpan& key )
{
    return "<kb l=\"" + std::to_string( key.first ) + "\" e=\"" + std::to_string( key.last ) + "\"/>";
}

// whole="1": every line of the file but the key body's, verbatim, as <v l= e=> runs on either side of the <kb/> mark. The head rows
// in the file are inside it.
inline FileView wholeFileView( const ViewRequest& r, const std::string& src, std::span<const std::uint32_t> starts )
{
    const LineSpan      key    = keySpan( r, starts, src );
    const std::uint32_t nLines = std::uint32_t( starts.size() );
    FileView    v;
    bool        scrubbed = false;
    bool        redacted = false;
    std::string inner, served;
    const auto  piece = [ & ]( std::uint32_t l, std::uint32_t e, std::size_t b0, std::size_t b1 )
    {
        if( l <= e )
        {
            inner += "<v l=\"" + std::to_string( l ) + "\" e=\"" + std::to_string( e ) + "\"><![CDATA["
                   + safeRun( std::string_view( src ).substr( b0, b1 - b0 ), r.redact, scrubbed, redacted ) + "]]></v>";
            served += ( served.empty() ? "" : "," ) + lineRange( l, e );
        }
    };
    if( r.keyCapped )
    {
        piece( 1, nLines, 0, src.size() );   // the key's <b> was cut: its whole lines are served here, with the rest
    }
    else
    {
        piece( 1, key.first - 1, 0, key.byteBegin );
        inner += keyMark( key );
        piece( key.last + 1, nLines, key.byteEnd, src.size() );
    }
    v.whole = true;
    v.xml   = viewOpen( r, served, nLines ) + " whole=\"1\"";
    appendBodyFidelityAttrs( v.xml, scrubbed, redacted );
    v.xml += ">" + inner + "</fv>";
    std::ranges::copy_if( r.head, std::back_inserter( v.servedSyms ), [ & ]( NodeId id ) { return r.ing.symbols[ id ].fileId == r.conc.fileId; } );
    std::ranges::sort( v.servedSyms );
    return v;
}

// whole="0": the chosen spans in line order, each a served body row <b t= l= p= n= lines=FIRST-LAST> (l= the name's line, as on
// every <b>; lines= the whole lines the run is), the key body's place a <kb/>, every elided run between, before and after them a <gap>.
inline FileView partialFileView( const ViewRequest& r, const std::string& src, std::span<const std::uint32_t> starts, ViewChoice choice )
{
    const LineSpan         key = keySpan( r, starts, src );
    FileView               v;
    std::vector<LineSpan>& spans = choice.spans;
    // syms_capped=1: a considered symbol is neither served as a run nor inside one (a method of a served class is inside it)
    const bool capped = std::ranges::any_of( choice.considered, [ & ]( const LineSpan& c )
    {
        return std::ranges::none_of( spans, [ & ]( const LineSpan& s ) { return s.first <= c.first && c.last <= s.last; } );
    } );
    bool scrubbed = false;
    bool redacted = false;
    std::ranges::sort( spans, []( const LineSpan& a, const LineSpan& b ) { return a.first < b.first; } );
    const auto gap = []( std::uint32_t l, std::uint32_t e ) { return "<gap l=\"" + std::to_string( l ) + "\" e=\"" + std::to_string( e ) + "\"/>"; };
    std::string       inner, served;
    std::uint32_t     next = 1;   // the first line not yet accounted for
    for( const LineSpan& s : spans )
    {
        inner += s.first > next ? gap( next, s.first - 1 ) : std::string();
        next = s.last + 1;
        v.servedSyms.push_back( s.id );
        if( s.id == key.id && !r.keyCapped )
        {
            inner += keyMark( key );
            continue;
        }
        inner += symbolRun( r, s, src, scrubbed, redacted );
        served += ( served.empty() ? "" : "," ) + lineRange( s.first, s.last );
    }
    inner += next <= starts.size() ? gap( next, std::uint32_t( starts.size() ) ) : std::string();
    v.xml = viewOpen( r, served, std::uint32_t( starts.size() ) ) + " whole=\"0\" shown_syms=\"" + std::to_string( spans.size() - ( r.keyCapped ? 0 : 1 ) )
          + "\" syms_total=\"" + std::to_string( choice.considered.size() + ( r.keyCapped ? 1 : 0 ) ) + "\" syms_capped=\"" + ( capped ? "1" : "0" ) + "\"";
    appendBodyFidelityAttrs( v.xml, scrubbed, redacted );
    v.xml += ">" + inner + "</fv>";
    std::ranges::sort( v.servedSyms );
    return v;
}

// The rest of r.conc's file around the key body (r.head.front(), served whole by the caller) under r.budgetBytes, or an empty view
// when it does not fire (unreadable, stale, nothing outside the key body, the key's first or last line shared with other source,
// or no other whole symbol fits). Every view is priced as RENDERED — CDATA splits, escaped attributes, the open tag's lines= list —
// before it is admitted: the bundle's later budget pass trims tail rows, never the view. Its elided runs carry their exact l= e=
// (a deterministic line read); its unserved head rows keep their <bn next=> pointers.
inline FileView renderFileView( const ViewRequest& r )
{
    const std::string* src = r.texts.text( r.conc.fileId );
    if( src == nullptr || src->empty() || r.head.empty() || r.texts.stale( r.conc.fileId ) || r.budgetBytes <= kViewWrapBytes )
    {
        return {};
    }
    const std::span<const std::uint32_t> starts = r.texts.lineStarts( r.conc.fileId );   // filetext.h: no entry past a final newline
    const LineSpan    key  = keySpan( r, starts, *src );
    const std::size_t rest = r.keyCapped ? src->size() : src->size() - ( key.byteEnd - key.byteBegin );
    // a capped key's whole lines are served inside the view, so a line it shares loses nothing; an uncut key must own them
    if( key.first == 0 || rest == 0 || ( !r.keyCapped && !ownsBoundaryLines( key, *src ) ) )
    {
        return {};
    }
    const auto admit = [ & ]( FileView v, const RedactScratch& scratch ) -> FileView
    {
        if( r.redact != nullptr )
        {
            *r.redact = scratch.counts;   // the kept view's redactions, tallied once
        }
        return v;
    };
    if( rest + kViewWrapBytes <= r.budgetBytes )
    {
        RedactScratch scratch( r.redact );
        FileView      whole = wholeFileView( scratch.request( r ), *src, starts );
        if( whole.xml.size() <= r.budgetBytes )
        {
            return admit( std::move( whole ), scratch );
        }
    }
    ViewChoice choice = chooseViewSpans( r, starts, *src, r.budgetBytes - kViewWrapBytes );
    // the choice reserved kViewWrapBytes for the open tag; a long p= or lines= list can outgrow it: drop the last-chosen run until
    // the rendered view fits (or too few symbols remain to be a view)
    // a capped key alone is worth a view (its whole lines); an uncut key alone is the caller's <b> again
    const std::size_t minSyms = r.keyCapped ? 1 : kMinViewSymbols;
    while( choice.spans.size() >= minSyms )
    {
        RedactScratch scratch( r.redact );
        FileView      part = partialFileView( scratch.request( r ), *src, starts, choice );
        if( part.xml.size() <= r.budgetBytes )
        {
            return admit( std::move( part ), scratch );
        }
        choice.spans.pop_back();
    }
    return {};
}

}   // namespace rw::packescalate
