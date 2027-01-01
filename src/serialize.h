#pragma once

// serialize.h — minified, escaped XML serialization. Streamed through a 64 KB
// buffer (no whole-document string), terse schema, every name/path XML-escaped.

#include "infra/emit.h"  // rw::formatTo — snprintf's shape kept (stack buffer, snprintf's return)
#include "infra/os.h"   // rw::os::open_memstream — the est_tokens charge buffers
#include <format>          // std::format_to_n — the appendf lambdas append through it directly
#include "model.h"
#include "declwrap.h"   // declStartByte — a served body starts at its declaration, wrapper prefix included
#include "expandwindow.h"   // EXPAND-WINDOW: windowLongBody — the default window on a long --expand body
#include "memguard.h"   // #350: memguard::limitSpelling — memory_limit= is spelled as the --max-memory value that raises it
#include "extentsuspect.h"   // extent honesty: extent_suspect= reason spellings (extent::extentSuspectReasons)
#include "nextverb.h"   // P3 (L7): next= on the top-ranked <d> row
#include "countfloor.h"   // count-floor: implementorFloors — the <iface> implementors_floor= evidence
#include "arch.h"        // P3: builtinLayer() — the file-node layer= tag
#include "memberowner.h"   // QUALNAME-1: MemberOwners — the <d> row folds a member's sc= into n="Owner.name"
#include "graph.h"     // H6/F2: definitionCountOfName — the ONE resolver behind --lego's defs= single-pick disclosure
#include "langfacts.h"   // #404: langFacts(l).legoContract — which type definitions' --lego <m> contract is read
#include "decoratorrun.h"   // #1031: decoratorRunVia — docCommentBefore( src, Symbol ) reads past attribute lines
#include "graphlegend.h"   // R-E fix (2026-08-19): rw::rootRelPathsLegend — the ONE root= definition
#include "lintrules.h"   // §P9.4: langOfPath / dependencyCapableMask — packDeps' dep_files= denominator
#include "langfacts.h"   // index-alias-const: LangFacts::aliasTargetDefs picks the C++ alias clause over the Go named-type one
#include "resolve.h"     // S6-C: canonicalId() — the `id=` canonical symbol string (shared with the resolver)
#include "redact.h"      // deterministic secret redaction of emitted body content (opt-out --no-redact)
#include "density.h"      // computeDensity / densityAttr — --metrics' dens= lens
#include "docparse.h"     // docparse::detail::readWholeFile — --pack-top-n reads each served file through the one whole-file reader
#include "infra/sortutil.h"    // numeric-key radix helpers for rank/file score order
#include "infra/jsonesc.h"     // F9: jsonesc::utf8SeqLen — the canonical UTF-8-sequence-length core (was duplicated here)
#include "infra/strkern.h"     // S5: appendCleanRun — the run-copy skip that replaces escapeXml's per-byte switch
#include "notes.h"       // L3: field-notes NoteIndex — the retrieval-time surfacing lookup (INERT when null)
#include "pageview.h"    // §P8: pageWindow / pageDisclosure — the shared --limit/--offset contract (packDeps)
#include "sarif.h"       // R-E (2026-08-17): rootRelativeUri/rootPrefixOf — the same root= single-root-only
                          // strip --grep's emitGrepReport uses, reused here so the two verbs cannot diverge
#include "prconverge.h" // W2-F: RankDisclosure + the pr_iters= / pr_converged= spellings (CLI and MCP share them)
#include "historyread.h" // K51: history_unread= on every root that prints churn=/amp=
#include "gitmine.h"    // F3 (H2H-Graft): RecentFile — the map's <recent> rows are the churn-decay miner's own product
#include "lexical.h"       // MAP-STEM: rw::subtokens — the one subtoken rule (lexLowerByte rides with it)
#include "mapinventory.h"   // D7: the map scope's <inv> tier — computeMapInventory, kMapInventoryLegend

#include <algorithm>
#include <numeric>     // std::iota — codeFirstKeep
#include <cstdint>
#include <cstdio>
#include <cstdlib>    // §H7 degrade seam: std::getenv for the non-release fault switch
#include <cstring>
#include <optional>
#include <string_view>
#include <iterator>   // back_inserter (reorderDocsAfterCode)
#include <utility>
#include <vector>

namespace rw
{

// xmlSafeByte (a C0 byte other than \t \n \r -> a space) and appendXmlSafeChar (the one invalid-byte rule) live in
// infra/jsonesc.h beside utf8SeqLen and xmlNoncharLen, so the dependency-light emitters (nextverb.h, skillscan.h) share them.

// ── §B12.7 + CA4 verifier F-MED-1 — THE C0 DIALECT DIVERGENCE, AND ITS TELL ─────────────────────────────
// The XML and JSON dialects do not agree about C0 controls and invalid UTF-8, and they CANNOT: XML 1.0
// forbids the C0 set even escaped (only \t \n \r are legal Chars) so xmlSafeByte must substitute a space,
// and an invalid sequence must become '?', while JSON has \u00XX for every control byte. jsonesc.h's own
// header records the decision from the other side: the JSON escaper is the FAITHFUL one and stays faithful,
// because normalizing there would make the two dialects agree by making BOTH lossy.
//
// What was wrong was not the divergence — it was that the lossy side said nothing. `<ctx task=…>`, whose
// entire §B1.7 point is being the VERBATIM copy of the user's task, silently was not; and `EmittedBody::text`
// is recorded at packBodies' push_back BEFORE appendCdataSafe, so a def holding ESC + Latin-1 reached XML at
// 140 B scrubbed and JSON at 148 B raw with nothing anywhere saying so.
//
// So the lossy side now DISCLOSES: `scrubbed="1"` on the XML surface that lost bytes, and its JSON twin
// beside the same field — the JSON is byte-faithful and does not need the warning for itself, but a consumer
// diffing the two dialects is owed the fact from either one. THE MARKERS ARE A CLOSED SET, and each XML one
// has exactly one JSON counterpart: `task_scrubbed=`/`route_scrubbed=` on the root (ctxRootOpen) twin
// `"task_xml_scrubbed"`/`"route_xml_scrubbed"` (ctxRootJsonScrubKeys, right below it — one function, so a
// call site cannot emit the field and skip the question), and `<b scrubbed="1">` twins `"xml_scrubbed"` on
// the JSON body object. test/bodydialectcheck.sh arm (H) sweeps that table in BOTH directions rather than
// the one marker that already worked. The single decision behind all six is xmlScrubIsLossy, in
// infra/jsonesc.h beside appendXmlSafeChar, the per-byte rule it predicts (nextverb.h nextFlag asks it too).

// W3FIX M2 — the three LEGAL control chars (\t \n \r) still cannot be written LITERALLY by escapeXml, for two
// independent reasons that both bite the §B1.7 verbatim task attribute:
//   (a) G4 forbids a '\n' anywhere outside CDATA, and `--for=$'a\nb'` put one straight into `<ctx task="a?b">`
//       — a two-line document out of a serializer whose contract is one line;
//   (b) XML ATTRIBUTE-VALUE NORMALIZATION (XML 1.0 §3.3.3) replaces a literal \t/\n/\r in an attribute with a
//       SPACE at parse time, so even where the raw byte was tolerated the parser handed back a DIFFERENT
//       string than the user typed — §B1.7's whole point is that the attribute is the verbatim copy.
// A numeric character reference survives normalization exactly (the parser un-escapes it AFTER normalizing),
// so `&#10;` round-trips to '\n' while emitting no literal newline. Emitted for element text too: there a
// char reference parses back to the identical character, so one rule serves both seams and no call site has
// to know which kind of node it is writing into. Near-golden-neutral, not fully: a plain --whereis over a
// .tsv file (bench/recalleval labels) legitimately carries real tabs into t= attributes, where the old code
// emitted a literal tab an XML parser silently normalized to a space — the reference there is a FIX, not a
// hostile-input path (seam-verifier NIT, 2026-07-29). Everywhere else on this repo the references appear
// only on hostile input.
inline const char* xmlControlCharRef( char c ) noexcept
{
    switch( c )
    {
        case '\t': return "&#9;";
        case '\n': return "&#10;";
        case '\r': return "&#13;";
        default:   return nullptr;
    }
}

// F9: utf8SeqLen used to be duplicated here (byte-identical logic to jsonesc.h's copy, just re-commented) —
// now forwards to the one canonical core in jsonesc.h (zero project includes, so pulling it in here adds no
// cycle risk). Kept as a `using` so every call site below (escapeXml, appendCdataSafe) is unchanged.
using jsonesc::utf8SeqLen;


// escape & < > " ' (ampersand FIRST) into `out`; returns a view into it. Reused per call. Byte < 0x20 is
// scrubbed to a space (xmlSafeByte) or, for the three legal control chars, written as a numeric character
// reference (xmlControlCharRef — see M2 above: G4 + attribute-value normalization); an invalid UTF-8 sequence
// (A4-F20) is scrubbed to '?' so the emitted name/path/doc-comment/sig text is always well-formed XML AND
// valid UTF-8 regardless of source bytes.
// SIZE-1 (size-trim): a legend clause is present-only on the FINAL payload, not on a bit decided before the rows were
// rendered. A header built ahead of its sections over-approximates on purpose (an undefined attribute costs the meaning);
// once the rows are final, the clause whose attribute no emitted row carries is erased here, before the document is priced.
// `clause` must be spelled exactly as the legend appended it; a clause that is not there is a no-op (the other dialect).
inline void eraseAbsentClause( std::string& legend, std::string_view clause, bool present )
{
    if( present || clause.empty() )
    {
        return;
    }
    if( const std::size_t at = legend.find( clause ); at != std::string::npos )
    {
        legend.erase( at, clause.size() );
    }
}

// The present-only clause of an attribute a late fold added (SIZE-2 folded=, SIZE-3a same_as=): spliced after `anchor` (the
// clause it qualifies), or before the first comment's " -->" when the anchor is empty or absent (the other dialect, a dropped clause).
inline void spliceClauseAfter( std::string& legend, std::string_view anchor, std::string_view clause )
{
    std::size_t at = anchor.empty() ? std::string::npos : legend.find( anchor );
    at             = at == std::string::npos ? legend.find( " -->" ) : at + anchor.size();
    if( at != std::string::npos )
    {
        legend.insert( at, clause );
    }
}

// S5 — THE BYTE SET IS THE CONTRACT. Everything below that is NOT in this set is copied through
// unchanged by the switch's `default:` arm, so the run loop may memcpy it in bulk without looking at it;
// everything that IS in the set still goes through the SAME switch, one byte at a time, unchanged. The
// set is therefore derivable from the switch and must be re-derived with it: the five entity bytes, the
// whole C0 range (\t \n \r become character references, every other C0 is scrubbed to a space by
// xmlSafeByte), and every byte >= 0x80 (utf8SeqLen decides whether the sequence is copied or scrubbed
// to '?'). 0x7F is deliberately absent — xmlSafeByte passes DEL through, so it is a clean-run byte.
// test/emitescapecheck.sh's MUT arm exists because a set one member short is otherwise silent.
inline constexpr strkern::Byteset256 kXmlEscapeByteset = []
{
    strkern::Byteset256 set;
    set.addRange( 0x00, 0x1F );
    set.add( '&' );  set.add( '<' );  set.add( '>' );  set.add( '"' );  set.add( '\'' );
    set.addRange( 0x80, 0xFF );
    return set;
}();

inline std::string_view escapeXml( std::string_view s, std::vector<char>& out )
{
    out.clear();
    out.reserve( s.size() + 16 );

    const auto put  = [ & ]( const char* lit ) { while( *lit ) { out.push_back( *lit++ ); } };
    const char*       d = s.data();
    const std::size_t n = s.size();
    // Init and increment skip to the next byte the switch actually has an opinion about, copying
    // everything before it in one insert. On ordinary source text — names, paths, signatures,
    // doc-comments — that run is the whole string: one scan and one memcpy for the whole call.
    for( std::size_t i = strkern::appendCleanRun( d, 0, n, kXmlEscapeByteset, out ); i < n;
         i = strkern::appendCleanRun( d, i, n, kXmlEscapeByteset, out ) )
    {
        const char c = d[i];
        switch( c )
        {
            case '&':  put( "&amp;" );  ++i; break;
            case '<':  put( "&lt;" );   ++i; break;
            case '>':  put( "&gt;" );   ++i; break;
            case '"':  put( "&quot;" ); ++i; break;
            case '\'': put( "&apos;" ); ++i; break;
            case '\t':
            case '\n':
            case '\r': put( xmlControlCharRef( c ) );  ++i; break;   // M2: verbatim round-trip, no literal control byte
            default:
                i += appendXmlSafeChar( d, i, n, out );
        }
    }
    return std::string_view( out.data(), out.size() );
}

// The legend clause defining the table above — appended ONLY when it actually rides (multiRoot), the same
// presence-matches-emission discipline every other conditional clause in this file follows (and the same
// SEPARATE-comment shape kRootRelPathsLegend uses — graphlegend.h — so a caller just concatenates it).
inline constexpr const char* kMultiRootTableLegend =
    "<!-- root rows: label=this workspace root's short identity, the prefix every p=/id= below carries; "
    "p=the root's own path as passed. -->";

inline const char* multiRootTableLegend( bool multiRoot ) noexcept
{
    return multiRoot ? kMultiRootTableLegend : "";
}

// ── THE FIXED-BUFFER RULE (CA4 §B14) — the one place it is written down ───────────────────────────────────
// **Never `snprintf` ALREADY-ESCAPED or already-markup text into a fixed `char[]`.** Compose it on
// `std::string`.
//
// The test that separates a breaching site from a safe one is WHICH SIDE OF THE BUFFER THE ESCAPER SITS ON:
//   escape-then-snprintf  → the cut lands in the ESCAPED form: mid-entity (`&am`), mid-attribute-name,
//                           mid-UTF-8 sequence, or before the element's own `/>`. The document is broken and
//                           the process still exits 0 — a G4 breach a caller cannot detect.
//   snprintf-then-escape  → the cut only shortens PROSE, and the escaper then runs over the shortened text.
//                           Ugly, never malformed. `lanes.h:698`/`:723` are safe for exactly this reason.
// The escaping is what makes truncation dangerous, not the length: a 512-byte buffer breaks at 228 RAW bytes
// once `&` expands 5:1 and `'` 6:1 before the buffer is written.
//
// A CLAMP IS THE WRONG REMEDY (§H1's recorded reason): it trades a visible breach for a silently wrong path.
// Truncation that must happen belongs to the budget layer, which emits a marker; a buffer must never decide it.
//
// Three occurrences before the rule was swept — `tracelocus.h`'s `char row[640]` (gated, tracelocus only),
// `gitmine.h`'s input-side twin (gated, gitmine only), then §B14's six emitters. `test/fixedbufsweep.sh` is
// the sweep: it re-derives EVERY `snprintf` call in `src/` that interpolates a `%s`, classifies each against
// a committed table, and FAILS on any call the table does not know about — so the next one is a red gate on
// the commit that introduces it, not a finding three rounds later.
//
// W3FIX M3 — THE ONE COMMENT-ECHO SCRUB. Every task-shaped verb echoes the user's own query inside an XML
// COMMENT, and each site hand-rolled the SAME '--'-collapse (main.cpp --for, packtask.h, mcpverbs.h, exemplar,
// tracelocus.h) while none of them scrubbed the bytes an XML comment cannot carry. So `--for=$'a\001b'` and
// `--pack-task=$'a\377b'` both made xmllint reject the whole document (G4), and `$'a\nb'` put a raw newline
// outside CDATA — the ATTRIBUTE half of §B1.7 was hardened by escapeXml and the comment half was not.
//
// The comment is the READABLE echo (the attribute beside it is the verbatim one), so the scrub is lossy on
// purpose and states its three rules in one place:
//   1. '--' runs collapse to a single '-'   — "--" is ill-formed inside a comment and "-->" would close it;
//   2. every control byte becomes a space   — C0 is illegal XML even escaped (xmlSafeByte), and \t\n\r are
//      legal XML but forbidden outside CDATA by G4; a character reference is NOT expanded inside a comment,
//      so `&#10;` there would be literal text pretending to be an escape — a space is the honest scrub;
//   3. an invalid UTF-8 sequence becomes '?' — same rule appendCdataSafe applies to bodies.
// Byte-identical to the hand-rolled std::unique collapse for every input that carried no control byte and no
// invalid sequence, which is what makes it a drop-in everywhere the old collapse stood. A trailing '-' is
// deliberately KEPT: no site ends its comment with user text (fixed legend prose always follows), so "a-"
// cannot become "--->" and dropping it would silently lose a character the reader typed. Pure text in, pure
// text out.
//
// CA4 §B4 — THE ENUMERATION, RE-DERIVED FROM SOURCE (this header used to claim "a drop-in at all six echo
// sites", and that count had rotted: `main.cpp`'s queryRouteNote was never converted, so the true figure was
// never six, and a reader auditing from the comment alone would have stopped one site short — trap #5/#12).
// The honest form is a LIST, not a number, and it is machine-checked: `test/fixedbufsweep.sh` re-derives
// `git grep -c 'xmlCommentText(' -- src/` (excluding this definition) and FAILS if it disagrees with the
// count on the CALL-SITES line below, so the next divergence is a red gate rather than a stale sentence.
//
//   CALL-SITES: 23
//     main.cpp     --query route note                                                    (1)
//                  · the history-signal verbs' policy sentence (discloseHistoryPolicy)  (1)
//     verbs_for.h  --for task echo · --exemplar request note (moved out of main.cpp)     (2)
//     verbs_change.h --run-trace command echo (runTraceLegendComment)                    (1)
//     forgiven.h   the --given note: a site's name · the narrowed-to-one-file sentence  (4)
//                  · an unresolved selector · an ambiguous selector (fn074/for-given)
//     packtask.h   task · mention · co-change-boost · doc-mention notes                 (4)
//                  · path-from upstream-callers note (PATH-FROM-UPSTREAM)                (1)
//                  · the learned rerank's and stage 2's reorder note (reorderNote)        (1)
//                  · siblift · expand lift notes (2026-09-10 lift disclosure)             (2)
//     mcpverbs.h   for/pack-task task · exemplar request note                           (2)
//     tracelocus.h --from-trace src note · the frameless log-line answer's src note       (2)
//                  (logLiteralBundle, lane fromtrace-logline 2026-12-04)
//     serialize.h  the <b>/<o> per-symbol name echo inside a comment: packBodies'        (2)
//                  over-budget marker and spentTailComment (lane/cutfix-bodies, 2026-09-23)
// 2026-08-08 (final-sweep): 14 -> 11. L1 (density audit) dropped the comment-echoed `route note` from THREE
// of the fourteen sites — main.cpp's --for route note, packtask.h's route note, and mcpverbs.h's route
// reason — because the route= attribute (ctxRootOpen, attribute-escaped) is now the ONE copy of that text
// (test/routeoncecheck.sh pins the single-copy contract); the comment echo was a duplicated ~230-260 B per
// routed call that a scrub still had to run over. The 14th (`main.cpp`'s queryRouteNote, --query) landed in
// the wave-3 merge, and the mechanism worked as designed: this line still read 13, (S4) went red naming the
// true figure, and the fix was one line. That is the whole point — the count is now load-bearing rather
// than decorative.
// 2026-12-16 (fn074/pack-given): 18 -> 22. The line had drifted: --for's task echo and --exemplar's note moved to
// verbs_for.h, --run-trace's echo to verbs_change.h, and fn074/for-given added forgiven.h's four selector scrubs without
// moving it. (S4) named the true figure; the enumeration above is re-derived, not edited by difference.
// 2026-12-18 (claude/integration-1218): 22 -> 23. The merge brought packtask.h's learned-rerank / stage-2 reorder note (already in
// the list above, from the pooled-retrain line) together with fn074's four forgiven.h scrubs; the enumeration was right, the number one short.
inline std::string xmlCommentText( std::string_view raw )
{
    std::string out;
    out.reserve( raw.size() );

    const char*       d = raw.data();
    const std::size_t n = raw.size();
    for( std::size_t i = 0; i < n; )
    {
        const unsigned char c = static_cast<unsigned char>( d[i] );
        if( c < 0x20 )                                                          // rule 2 — every control byte, \t\n\r included
        { out += ' ';  ++i;  continue; }
        if( c == '-' && !out.empty() && out.back() == '-' )                      // rule 1 — collapse the run, don't drop content
        { ++i;  continue; }
        if( c < 0x80 ) { out += d[i];  ++i;  continue; }
        if( const std::size_t nc = jsonesc::xmlNoncharLen( d, i, n ); nc > 0 ) { out += '?';  i += nc;  continue; }   // rule 3: U+FFFE/U+FFFF
        if( const int len = utf8SeqLen( d, i, n ); len == 0 ) { out += '?';  ++i; }   // rule 3
        else { out.append( d + i, std::size_t( len ) );  i += std::size_t( len ); }
    }
    return out;
}

// §B1.7 — THE VERBATIM TASK ECHO. Every task-shaped verb prints its header prose inside an XML COMMENT,
// where "--" is ill-formed and "-->" would close the comment early, so the echo of the user's own query is
// dash-COLLAPSED before it goes in ("--for's default" → "-for's default"). That scrub is correct and stays;
// what was wrong is that the collapsed text was the ONLY copy in XML, so the two dialects disagreed about
// the string the user typed (--json echoes it raw). An ATTRIBUTE has no such restriction — this renders the
// root element's opening tag carrying the VERBATIM task and route note, beside the comment's readable
// scrubbed echo. Empty task AND empty route ⇒ a bare "<ctx>", so every other verb's bytes are untouched.
//
// W3FIX M2 — the LIMIT of "verbatim", stated because a caller comparing the two dialects will find it: \t \n \r
// round-trip EXACTLY (escapeXml writes them as character references, which survive attribute-value
// normalization), but the rest of the C0 set becomes a space, because XML 1.0 forbids those bytes in a document
// even as a character reference — there is no encoding of them for this format to choose. The --json dialect,
// which has no such rule, stays byte-verbatim for all of them. XML scrubs one class of byte; it no longer
// silently rewrites the whitespace a user actually typed.
inline std::string ctxRootOpen( std::string_view task, std::string_view routeNote, std::string_view rootArg = {} )
{
    std::vector<char> esc;
    std::string       out = "<ctx";
    if( !task.empty() )      { out += " task=\"";   out += escapeXml( taskinput::echoSpelling( task ), esc );       out += "\""; }   // @FILE echoes its spelling
    if( !routeNote.empty() ) { out += " route=\"";  out += escapeXml( routeNote, esc );  out += "\""; }
    // R-E (2026-08-17 harvest): the same root= every other verb's document root carries — single-root runs
    // only. Shared by --for/--pack-task/--from-trace (every ctxRootOpen caller), so the three cannot diverge.
    if( !rootArg.empty() )   { out += " root=\"";   out += escapeXml( rootArg, esc );    out += "\""; }
    // §B12.7's TELL. Emitted ONLY when the scrub actually lost bytes, so it is absent on every ordinary
    // document (same silence-means-nothing-happened convention route=/over_ceiling use) and the goldens do
    // not move. Present, it says: this attribute is NOT the verbatim copy its contract promises, and the
    // --json dialect of the same field is. Named per-field because a task can be lossy while its route note
    // is not — a single root-level bit would make the reader guess which one.
    if( !task.empty() && xmlScrubIsLossy( task ) )
    {
        out += " task_scrubbed=\"1\"";
    }
    if( !routeNote.empty() && xmlScrubIsLossy( routeNote ) )
    {
        out += " route_scrubbed=\"1\"";
    }
    out += renderHistoryUnread( DiscloseAs::XmlAttrs );   // K51: absent unless the amp=/churn= walk could not be read; shared by --for/--pack-task/--from-trace
    out += ">";
    out += renderHistoryUnread( DiscloseAs::LegendComment );   // its own definition (historyread.h)
    return out;
}

// ctxRootOpen's output, split where a caller that RE-TAGS or extends the root needs it: { the attributes between "<ctx" and the
// open tag's own '>', whatever follows that '>' } — the second is history_unread's definition comment when the walk was cut, ""
// otherwise. The tag ends at its FIRST '>' (every attribute value above is escapeXml'd, so none holds one); splicing at the
// string's LAST '>' lands inside that comment. Anything that is not a <ctx …> open tag splits to { "", "" }.
inline std::pair<std::string_view, std::string_view> ctxRootOpenParts( std::string_view rootOpen ) noexcept
{
    const std::size_t tagEnd = rootOpen.starts_with( "<ctx" ) ? rootOpen.find( '>' ) : std::string_view::npos;
    if( tagEnd == std::string_view::npos )
    {
        return {};
    }
    return { rootOpen.substr( 4, tagEnd - 4 ), rootOpen.substr( tagEnd + 1 ) };
}

// ── ctxRootOpen's JSON TWIN, and the reason it is one function rather than a rule ─────────────────────────
// The header above promises the scrub fact is legible "from either one" of the two dialects. It was not: the
// tree had ONE emitter of the JSON twin (the body writer's "xml_scrubbed") against THREE XML markers, so for
// the task echo — the header's own headline example — VT/FF/ESC/invalid-UTF-8 all produced task_scrubbed="1"
// in XML and nothing whatsoever in JSON, on --for and --pack-task alike. The machinery was right and the
// coverage was one call site short, which is what a promise phrased as a RULE gets you.
//
// So the JSON side is a function, taking the same two strings ctxRootOpen takes and reading the same single
// predicate. A call site that emits the "task" key emits this beside it and cannot answer the question
// differently, because it does not answer it at all. The keys are absent on clean input (the
// silence-means-nothing-happened convention route=/over_ceiling use), so no ordinary document moves a byte.
// Named with the xml_ prefix like the body twin: JSON is the FAITHFUL dialect, and what it is disclosing is
// something the OTHER dialect lost.
inline std::string ctxRootJsonScrubKeys( std::string_view task, std::string_view routeNote )
{
    std::string keys;
    if( !task.empty() && xmlScrubIsLossy( task ) )
    {
        keys += ",\"task_xml_scrubbed\":true";
    }
    if( !routeNote.empty() && xmlScrubIsLossy( routeNote ) )
    {
        keys += ",\"route_xml_scrubbed\":true";
    }
    keys += renderHistoryUnread( DiscloseAs::JsonKeys );   // K51: this is the one JSON root writer every ctx-family document shares (--for, --pack-task, --from-trace)
    return keys;
}

// ROOT-SPLICE-SIZE-1: append `attrs` to a ctxRootOpen-built root at its OWN '>' (ctxRootOpenParts), never at the string's last
// byte. Under a cut history walk the string ends with history_unread's definition comment, so `insert( size() - 1, … )` put
// --pack-task's root extras and --from-trace's notes_degraded=/next= inside that comment (`.-- notes_degraded="1">`: ill-formed).
// `rootOpen` is left untouched when it is not a <ctx …> open tag.
inline void ctxRootOpenAppendAttrs( std::string& rootOpen, std::string_view attrs )
{
    const std::size_t tagEnd = 4 + ctxRootOpenParts( rootOpen ).first.size();   // "<ctx" + its attributes
    if( rootOpen.starts_with( "<ctx" ) && tagEnd < rootOpen.size() && rootOpen[ tagEnd ] == '>' )
    {
        rootOpen.insert( tagEnd, attrs );
    }
}

// The scrub loop the three non-attribute emitters share: at each byte the dialect's own `markup` step runs first (it
// appends what it owns and returns the bytes it consumed, or 0 for a byte it does not own); everything else goes through
// appendXmlSafeChar, so the invalid-byte rule is written once.
template<class Markup> inline void appendScrubbed( std::string_view text, std::string& out, Markup&& markup )
{
    const char*       d = text.data();
    const std::size_t n = text.size();
    for( std::size_t i = 0; i < n; )
    {
        const std::size_t own = markup( d, i, n, out );
        i += own != 0 ? own : appendXmlSafeChar( d, i, n, out );
    }
}

// CDATA-body scrub shared by packSource / packBodies / packOutline: split any "]]>" so the CDATA section
// stays valid, scrub forbidden C0 control bytes (xmlSafeByte, G4), AND replace invalid UTF-8 sequences with
// '?' (A4-F20 — a stray Latin-1 byte in a source body otherwise makes xmllint reject the whole document).
// Single pass, appends into caller-owned `safe`; deterministic + locale-independent. On all-valid input the
// output is byte-identical to the prior inline loops (golden-neutral).
inline void appendCdataSafe( std::string_view body, std::string& safe )
{
    appendScrubbed( body, safe, []( const char* d, std::size_t i, std::size_t n, std::string& out ) -> std::size_t
    {
        if( i + 2 < n && d[i] == ']' && d[i + 1] == ']' && d[i + 2] == '>' )
        {
            out += "]]]]><![CDATA[>";
            return 3;
        }
        return 0;
    } );
}

// Element TEXT, never an attribute value (--match/--pattern <m> rows, --lint <f> rows): & < > are escaped, quotes and
// \t \n \r stay literal (all legal in text, so valid input prints exactly as before), every other byte through
// appendXmlSafeChar — the same invalid-byte rule as escapeXml and appendCdataSafe.
inline void appendXmlText( std::string_view text, std::string& out )
{
    appendScrubbed( text, out, []( const char* d, std::size_t i, std::size_t, std::string& o ) -> std::size_t
    {
        switch( d[i] )
        {
            case '&': o += "&amp;"; return 1;
            case '<': o += "&lt;";  return 1;
            case '>': o += "&gt;";  return 1;
            case '\t':
            case '\n':
            case '\r': o += d[i];   return 1;
            default:   return 0;
        }
    } );
}

// A name or path printed on one line of a MARKDOWN document (--report). Markdown is not XML: only what breaks the line or
// the UTF-8 is mapped — \n \r and the other C0 bytes become a space, an invalid UTF-8 byte becomes '?'. A tab and every
// valid code point (U+FFFE/U+FFFF included: legal markdown, only XML forbids them) are copied, so on valid input the
// printed path is the path on disk (FIX1 F2: a tab used to print as a space, and the printed path did not exist).
inline std::string mdInlineSafe( std::string_view text )
{
    std::string out;
    out.reserve( text.size() );
    appendScrubbed( text, out, []( const char* d, std::size_t i, std::size_t n, std::string& o ) -> std::size_t
    {
        if( d[i] == '\t' )
        {
            o += '\t';
            return 1;
        }
        if( d[i] == '\n' || d[i] == '\r' )
        {
            o += ' ';
            return 1;
        }
        const std::size_t nonchar = jsonesc::xmlNoncharLen( d, i, n );
        o.append( d + i, nonchar );   // U+FFFE/U+FFFF copied; 0 bytes (the shared rule decides) for anything else
        return nonchar;
    } );
    return out;
}

// streamed writer: fwrite on fill + on flush; one syscall per 64 KB, never per token.
class XmlWriter
{
public:
    explicit XmlWriter( std::FILE* out ) noexcept : m_out( out ) {}
    ~XmlWriter() { flush(); }
    XmlWriter( const XmlWriter& )            = delete;
    XmlWriter& operator=( const XmlWriter& ) = delete;

    void write( std::string_view s ) noexcept
    {
        const char* p = s.data();
        std::size_t  n = s.size();
        while( n )
        {
            const std::size_t room = kCap - m_used;
            const std::size_t take = n < room ? n : room;
            std::memcpy( m_buf + m_used, p, take );
            m_used += take;  p += take;  n -= take;
            if( m_used == kCap )
            {
                flush();
            }
        }
    }

    void flush() noexcept
    {
        if( m_used )
        {
            // A4-F18: a short fwrite (disk full, broken pipe, quota) previously went UNNOTICED — the map was
            // silently truncated and ripwire still exited 0. Latch the failure so the caller can turn it into a
            // nonzero exit + one stderr line (the failed fwrite also sets ferror(m_out), the seam main reads).
            const std::size_t wrote = std::fwrite( m_buf, 1, m_used, m_out );
            if( wrote != m_used )
            {
                m_writeError = true;
            }
            m_used = 0;
        }
    }

    // A4-F18: true once any fwrite in this writer's lifetime failed to write every byte. main can also observe
    // the same condition via ferror(stdout) after the final flush (the failing fwrite sets the stream's error
    // indicator), which is how the exit-code wiring reaches it without threading a bool through every emitter.
    bool hadWriteError() const noexcept { return m_writeError; }

private:
    static constexpr std::size_t kCap = 65536;
    std::FILE*  m_out;
    std::size_t m_used = 0;
    bool        m_writeError = false;
    char        m_buf[ kCap ];
};

// The multi-root label → root path table, canonical order: `<root label= p=/>` per root, nothing under single-root. §P8
// collision: this prologue spelled its LABEL `l=`, the two characters 22 other sites use for a LINE NUMBER — including the
// map's <f p= …> rows. Renamed to label=. ONE walk for both writers below: `row( label, path )` gets each root's two values
// XML-escaped (the label copied out of `esc`, since escaping the path reuses that buffer).
template<class Row>
inline void forEachRootLabelRow( const IngestResult& ing, std::vector<char>& esc, Row&& row )
{
    if( ing.rootLabels.size() < 2 )
    {
        return;
    }
    for( std::size_t r = 0; r < ing.rootLabels.size(); ++r )
    {
        const std::string label( escapeXml( ing.rootLabels[r], esc ) );
        row( std::string_view( label ), escapeXml( r < ing.rootPaths.size() ? ing.rootPaths[r] : std::string(), esc ) );
    }
}

// The default map's prologue rows (serialize()'s writeMapChildren): the map is one XmlWriter byte stream.
inline void writeRootLabelRows( XmlWriter& w, const IngestResult& ing, std::vector<char>& esc )
{
    forEachRootLabelRow( ing, esc, [ & ]( std::string_view label, std::string_view path )
    {
        w.write( "<root label=\"" );  w.write( label );
        w.write( "\" p=\"" );         w.write( path );
        w.write( "\"/>" );
    } );
}

// M12 (capture-audit-2026-09-04, lane L9): under multi-root, every one of the graph-count verbs
// (--callers/--callees/--uses) drops root= (correctly — there IS no single root=) but discloses NOTHING in
// its place, so a reader of `ripwire src test --callers=SYM` has no way to learn what the `<label>/` prefix
// on every p=/id= MEANS. The default map's own prologue prints exactly this table for exactly this reason, and
// these are the same rows. They go through rw::emitTo, the console-aware path (std::print where the library has
// it), as on main before this train, not XmlWriter's fwrite: a root PATH can be non-ASCII on a console (CR721 r4).
// Lives here (not graphlegend.h, which is included from ABOVE this point in this very file) because it needs
// escapeXml, and emits nothing at all under single-root (rootLabels.size() < 2) — this must never move a single
// byte of single-root output.
inline void writeMultiRootTable( std::FILE* out, const IngestResult& ing )
{
    std::vector<char> esc;
    forEachRootLabelRow( ing, esc, [ & ]( std::string_view label, std::string_view path )
    {
        rw::emitTo( out, "<root label=\"{}\" p=\"{}\"/>", label, path );
    } );
}

// L3 field-notes surfacing: attach `<note d="ISO-date"><![CDATA[text]]></note>` children for a symbol or file
// `target` (a canonical id, or a path). INERT when `ni == nullptr` (no/empty notes file) → it writes ZERO
// bytes, so the whole pipeline stays byte-identical to the pre-feature output on every verb (the L3 inertness
// contract, gated by cmp). Notes are DATA, never instructions: the date rides an XML-escaped attribute, the
// text a CDATA section that the shared appendCdataSafe splits on any "]]>" — so hostile note text (XML
// metachars, an embedded CDATA-close) can never break the G4 well-formedness gate. `esc` is the caller's
// reusable escape scratch. Emits in the note file's sorted order (deterministic). Additive: it only ever
// appends new child elements, never touches the element it decorates.
// Emit ONE `<note>` element, shared by renderNoteChildren (the retrieval-time surfacing below) and the CLI's
// --notes listing handler (main.cpp) — one place spells the sha/branch attribute shape, so the two can never
// drift apart. `d=` is always present; `sha=`/`branch=` are OMITTED entirely on a legacy (unstamped) note
// rather than emitted empty — an absent attribute is unambiguously "no provenance recorded", never confused
// with a resolvable-but-empty one. The sha is shown ABBREVIATED (notes::shortSha, 7 hex — terse, matching
// git's own --abbrev default); the full sha lives only in .ripwire_notes on disk.
// P7 (terminality round A, lane R, 2026-09-05): `onPath` names the note's TARGET FILE when the note rides a
// <d> row rather than an <f> wrapper — the lens serving is flat now (rank order, no wrapper), so a file
// note sits on the file's best-ranked live row and p= is what keeps it from reading as that symbol's own
// note. Empty (every symbol note, every non-lens caller) ⇒ absent, byte-identical.
inline void appendOneNote( std::string& out, const notes::Note& n, std::vector<char>& esc, std::string_view onPath = {} )
{
    out += "<note d=\"";  out += escapeXml( n.date, esc );  out += "\"";
    if( !n.sha.empty() )
    {
        out += " sha=\"";  out += escapeXml( notes::shortSha( n.sha ), esc );  out += "\"";
        if( !n.branch.empty() ) { out += " branch=\"";  out += escapeXml( n.branch, esc );  out += "\""; }
    }
    // D7 (notestale.h): present ONLY on a note whose target changed since its sha — an unchanged target's note keeps its
    // bytes exactly. The note itself is never dropped: staleness is a reading aid, the code decides.
    if( n.stale )
    {
        out += " stale=\"1\" changed_since=\"";  out += escapeXml( n.changedSince, esc );  out += "\"";
    }
    if( !onPath.empty() )
    {
        out += " p=\"";  out += escapeXml( onPath, esc );  out += "\"";
    }
    out += ">";
    std::string safe;  safe.reserve( n.text.size() );
    appendCdataSafe( n.text, safe );
    out += "<![CDATA[";  out += safe;  out += "]]></note>";
}

// The writer-sink form: one wrapper over the string form, so the element's shape is spelled exactly once.
inline void appendOneNote( XmlWriter& w, const notes::Note& n, std::vector<char>& esc )
{
    std::string out;  appendOneNote( out, n, esc );  w.write( out );
}

// W3-N2: RENDER the auto-surfaced note children instead of streaming them straight out, so a BUDGETED
// emitter can charge their exact emitted size. The JSON sibling has done this since §B1.3 (the notes are
// pre-rendered and jsonSigEntryCost adds `e.notes.size()`); the XML side emitted them for free, which put
// a note-heavy tree measurably over a tight --token-budget while JSON honored the same ceiling. Returns ""
// for a null index / no hits, so the wrapper below stays byte-identical on a tree with no notes.
inline std::string renderNoteChildren( const notes::NoteIndex* ni, const std::string& target, std::vector<char>& esc,
                                       std::string_view onPath = {} )   // P7: the file-note target, see appendOneNote
{
    std::string out;
    if( !ni )
    {
        return out;
    }
    const std::vector<std::uint32_t>* hits = ni->find( target );
    if( !hits )
    {
        return out;
    }
    for( std::uint32_t i : *hits )
    {
        appendOneNote( out, ni->notes[i], esc, onPath );
    }
    return out;
}


// D5 — THE TWO NOTE LOOKUP KEYS. A raw CRAWL-ROOT-PREFIXED path (ing.files[...], spelled `<root>/<relative>`
// verbatim, arch.h §S2) is root-relativized against the NoteIndex's OWN root so it matches the ROOT-RELATIVE
// keys notes are stored under (notes.h::normalizeNoteTarget); `rawPath` itself is never mutated, only the
// lookup key (never anything emitted as `p=`). The symbol key adds canonicalId, which degrades to the bare
// name when scope is empty, so a free function's SYM target is unaffected.
//
// §B1.3: these are the ONLY spellings of both rules — the JSON note emitter needs byte-identical keys, and a
// second spelling down there is exactly how two serializations of one note set drift apart. Both are
// NULL-SAFE and return "" for a null index, which is what lets every caller (XML or JSON) hand the result
// straight to an emitter that already no-ops on a target with no hits: no `if( ni )` guard per call site,
// and no pair of two-line wrappers whose bodies differ only in which key they build.
inline std::string fileNoteTarget( const notes::NoteIndex* ni, const std::string& rawPath )
{
    return ni ? std::string( relForHash( rawPath, ni->root ) ) : std::string{};
}

inline std::string symbolNoteTarget( const notes::NoteIndex* ni, const IngestResult& ing, const Symbol& s )
{
    return ni ? canonicalIdRelTo( ing, s, ni->root ) : std::string{};
}

// ── T1: per-language token calibration ──────────────────────────────────────────────────────────────
// est_tokens is ONE number over a heterogeneous XML map. A single chars/N divisor is ±20-35% wrong
// because (a) the map is majority terse MARKUP, not raw code, and (b) the per-language BPE spread
// still moves the content bytes. We DELIBERATELY do NOT vendor a BPE table — Claude's tokenizer is
// not public (§2f: a vendored blob buys exactness for the WRONG tokenizer). Instead a declarative
// constexpr table of MEASURED bytes/token, calibrated against tiktoken o200k_base over per-language
// ripwire map outputs (test/tokenbudgetcheck.sh records the corpus + MAPE). o200k↔cl100k spread on
// our minified output is ≤4% (measured), well inside the headroom margin, so one family suffices.
//
// The estimate = (accurate envelope + content byte model) / (symbol-language-weighted bytes/token).
// Bytes are attributed to the MARKUP ENVELOPE (near-constant density) vs per-symbol CONTENT (names/
// paths, whose language sets the divisor), then divided by the weighted rate — never a flat /4.
struct TokenCalib
{
    Lang        lang;
    double      bytesPerToken;   // measured B/tok of ripwire map output in this language (o200k_base)
};

// MEASURED B/tok of the whole minified map per dominant language (o200k_base; see the check's corpus).
// Markup dominates the stream so the spread is compressed to ~2.36-2.59; the table keeps the honest
// per-language differences rather than pretending they vanish. Unknown/absent → kBytesPerTokenDefault.
inline constexpr TokenCalib kTokenCalib[] =
{
    { Lang::Cpp,        2.46 },   // C++/ObjC++ identifiers + terse tags
    { Lang::ObjC,       2.46 },
    { Lang::Python,     2.36 },   // snake_case + shorter names → denser tokens
    { Lang::TypeScript, 2.59 },
    { Lang::Go,         2.53 },
    { Lang::Rust,       2.59 },
    { Lang::Swift,      2.55 },
    { Lang::JavaScript, 2.59 },   // same identifier shape as TypeScript
    { Lang::Bash,       2.50 },   // short command names + $VARs; mid-band
    { Lang::Java,       2.55 },   // verbose CamelCase identifiers; upper-mid band
    { Lang::Ruby,       2.40 },   // snake_case + short method names, prose-like; denser
    { Lang::Markdown,   2.56 },   // heading text tokenizes like prose
    { Lang::Json,       3.10 },   // measured 2026-07 (n=108): package.json/tsconfig.json, o200k_base
    { Lang::CSharp,     2.55 },   // B6.2: REASONED, not yet measured (no corpus run) — verbose PascalCase
                                   // identifiers put it in Java's band; recalibrate once tokenbudgetcheck
                                   // gets a C# corpus sample. Unlike Json, `s.lang==CSharp` never reaches
                                   // this table via estimateTokens's contentBytesByLang[13] index (it
                                   // clamps into the Unknown bucket, model.h's documented headroom) — this
                                   // entry only feeds bytesPerTokenFor's OTHER direct callers (serialize.h).
    { Lang::C,          2.46 },   // L3: REASONED, not measured — same short snake_case/terse identifier
                                   // convention as C++ (they share a lexicon; a C corpus is not meaningfully
                                   // denser/sparser than the C++ one this rate was measured on), so C
                                   // borrows Cpp's exact rate rather than guessing a new one. Same headroom
                                   // clamp as CSharp above: `s.lang==C` never reaches contentBytesByLang[13].
    { Lang::Toml,       3.10 },   // REASONED, not measured — TOML borrows Json's exact rate rather than
                                   // guessing a new one: both lanes emit t="sec" symbols whose names ARE the
                                   // config keys, so the emitted stream has the same shape (short dotted/
                                   // snake-case key text inside dense markup) that made Json the sparse
                                   // outlier at 3.10. Recalibrate together with Json when tokenbudgetcheck
                                   // next gets a config-file corpus sample. Same headroom clamp as CSharp/C
                                   // above: `s.lang==Toml` (16) never reaches contentBytesByLang[13].
    { Lang::Yaml,       3.10 },   // REASONED, not measured — the third data-config lane borrows the same
                                   // Json rate for the same reason as Toml directly above: identical emitted
                                   // shape (t="sec" rows whose names ARE the config keys). Recalibrate with
                                   // Json/Toml together. Same headroom clamp: `s.lang==Yaml` (17) never
                                   // reaches contentBytesByLang[13].
    { Lang::Php,        2.55 },   // REASONED, not measured — PHP's emitted stream is dominated by verbose
                                   // PascalCase class names and camelCase methods (PSR-1/PSR-12 make that a
                                   // near-universal convention, and the laravel/framework shape-recall run in
                                   // the port round confirmed the shape), which is Java's and C#'s band, so
                                   // PHP borrows their 2.55 rather than guessing a new rate. Recalibrate with
                                   // Java/CSharp when tokenbudgetcheck next gets a PHP corpus sample. Same
                                   // headroom clamp as CSharp/C/Toml/Yaml above: `s.lang==Php` (18) never
                                   // reaches contentBytesByLang[13].
    { Lang::GDScript,   2.36 },   // REASONED, not measured — GDScript is Python's shape (indentation, snake_case
                                   // members, `func`/`var`), so it borrows Python's MEASURED 2.36 rather than
                                   // guessing a new rate. It is deliberately the DENSE end of the plausible band:
                                   // Godot's PascalCase API names (CharacterBody2D, get_tree) push the true rate
                                   // up toward the 2.55 Java/CSharp band, and under-stating bytes/token OVER-states
                                   // the token count, which shrinks a budget rather than overrunning it — the safe
                                   // direction. Recalibrate with Python when tokenbudgetcheck gets a .gd corpus.
                                   // Same headroom clamp as every append since CSharp: `s.lang==GDScript` (23)
                                   // never reaches contentBytesByLang[13].
    { Lang::Lua,        2.40 },   // REASONED, not measured — Lua's convention is short lower-case and
                                   // snake_case names over a very small keyword set, the same identifier shape
                                   // that put Ruby at the dense end of the band, so Lua borrows Ruby's exact
                                   // 2.40 rather than guessing. Recalibrate with Ruby. Same headroom clamp:
                                   // `s.lang==Lua` (19) never reaches contentBytesByLang[13].
};
inline constexpr double kBytesPerTokenDefault = 2.50;   // Unknown-language / empty-map fallback (mid-band)

// Full DEF BODY text (packBodies / --expand) tokenizes far LEANER than the map's signature-dense content:
// method bodies carry indentation, braces, and repeated whitespace that BPE merges aggressively — MEASURED
// ~3.8 B/tok on real o200k (vs ~2.46 for C++ SIGNATURE markup). Using the signature rate on body bytes
// over-reads ~24% (buildGraph body is ~8.8K real tokens, not ~11K). So the
// --expand body estimate scales body text at THIS rate, keeping markup/callee-sigs at their own (denser) rates.
inline constexpr double kBytesPerTokenBody = 3.80;

// The DENSEST (smallest B/tok) rate across the table = the most tokens a byte can cost. --max-tokens
// converts its byte-fit budget with THIS conservative rate so the real token count of the packed map
// never exceeds the requested ceiling regardless of the corpus's language mix. (Python is densest.)
inline constexpr double kMinBytesPerToken = 2.36;

// --max-tokens fits to a fraction of the requested budget so the number is a CEILING, not a target
// (§2f: a 90%-of-budget headroom factor beats chasing exactness against a tokenizer we can't see).
inline constexpr double kBudgetHeadroom = 0.90;

// W3FIX H2/M1 — THE SINGLE-ENTRY OVERSHOOT TOLERANCE. The task lenses (--for, --pack-task) state a hard byte
// ceiling in their own header (budgetTokens x kMinBytesPerToken), but their ranking section emits its FIRST
// entry WHOLE — a symbol's signature is not divisible, so a bundle whose first row is large lands a little
// over the ceiling with nothing left to trim. The design has always accepted that overshoot; it was written
// down twice as a bare 1.15 in test/bundleidcheck.sh and test/partitioncheck.sh and NOWHERE in the code, so
// the emitters could not consult the tolerance they are judged against and instead compared against the bare
// ceiling. That mismatch is what made the ceiling disclosure fire on a 1.8%-over document and then push it to
// 15% over with the disclosure's own bytes. This is the ONE number: at or under it, the bundle is conformant
// and says nothing; past it, the lens has provably failed to trim to fit and labels itself over_ceiling.
inline constexpr double kCeilingFirstEntryTolerance = 1.15;

// The delivered-byte allowance a lens is judged against for a given token budget — ceiling x the tolerance
// above, in ONE expression so --for and --pack-task cannot drift apart on the arithmetic.
inline constexpr std::size_t ceilingAllowanceBytes( std::size_t budgetTokens ) noexcept
{
    return std::size_t( double( budgetTokens ) * kMinBytesPerToken * kCeilingFirstEntryTolerance );
}

// WHY THERE IS NO SECOND CEILING ANY MORE (PB1, 2026-11-19). A `ceilingBytes()` lived here, budgetTokens x
// kBytesPerTokenDefault (2.50), because the task lenses used to price est_tokens= at 2.50 while converting the
// budget at 2.36 — so the largest document that kept a root silent was a different number from the one the
// bundle published. That 6% disagreement is the defect PT1 measured from the other end: a --pack-task answer
// that had spent 91% of its bytes read est_tokens="3975" against budget_tokens="6000". --pack-task now prices
// every delivered byte at the rate its budget is converted at, so the ceiling it is judged against and the
// ceiling it declares are ONE number, the one below, and ceilingBytes had no caller left.

// The conservative hard byte ceiling a token target implies at the DENSEST language rate — a different number
// from ceilingBytes above, with a different job: --pack-task PUBLISHES it (`budget_ceiling_bytes` in the JSON
// dialect, "ceiling C" in the ledger line) so a consumer can check a bundle without re-deriving a rate. It was
// open-coded at three sites in packtask.h; one expression now, so the published number and the ledger's number
// cannot drift. Deliberately NOT repointed at ceilingBytes: this one is what the lens declares to a caller, and
// changing its rate would change a published contract that no defect asks to move.
inline constexpr std::size_t declaredByteCeiling( std::size_t budgetTokens ) noexcept
{
    return std::size_t( double( budgetTokens ) * kMinBytesPerToken );
}

// The SHAPING budget the same token count buys — tokens x the densest-language byte rate x the headroom.
// Distinct from the allowance above (which spends kCeilingFirstEntryTolerance, an OVERSHOOT bar) and
// deliberately adjacent to it, so the two are read together and never confused.
//
// P11/H9 (capture-audit 2026-09-04): this expression was open-coded at SIX sites — --for, --pack-task,
// --from-trace, --recall and both of their MCP twins — which is how --recall's front doors came to hand the
// builder a byte count and lose the token number its own header had to disclose (H9). One expression now,
// so a budget flag's unit cannot mean two things depending on which verb read it. 0 = no ceiling.
inline constexpr std::size_t budgetBytesForTokens( std::size_t budgetTokens ) noexcept
{
    return budgetTokens == 0 ? 0 : std::size_t( double( budgetTokens ) * kMinBytesPerToken * kBudgetHeadroom );
}

// CA4 §B3 — the SAME bar, for a lens whose caller resolved the token budget into BYTES before the call.
// --from-trace's FromTraceInputs carries `bundleBudgetBytes` (already tokens x kMinBytesPerToken x
// kBudgetHeadroom), so it cannot call the sibling above without a `budgetTokens` field its two call sites do
// not have. Algebraically identical, which is the point of expressing it here rather than open-coding a
// second constant: bytes x (tolerance / headroom) == tokens x rate x headroom x tolerance / headroom
// == tokens x rate x tolerance == ceilingAllowanceBytes( tokens ). One expression, so the three task lenses
// cannot drift apart on the arithmetic.
inline constexpr std::size_t ceilingAllowanceFromBudgetBytes( std::size_t budgetBytes ) noexcept
{
    return std::size_t( double( budgetBytes ) * ( kCeilingFirstEntryTolerance / kBudgetHeadroom ) );
}

// The three sentences a ceiling ladder splices into a header. Supplied by the caller because each lens writes
// its comment in its own punctuation (--for uses [bracket notes], --pack-task a | pipe-separated report).
struct CeilingLadderNotes { std::string_view echoDropped, echoAndRouteDropped, overCeiling; };

// THE CEILING LADDER, one implementation for both task lenses — --for and --pack-task climbed identical rungs
// in identical order, and a duplicated ladder is a ladder that will diverge. `build( withRouteAttr,
// withTaskEcho, extraNotes )` returns the header for that shape; this PRICES shapes and returns the one to
// emit, so a caller can never price a shape it then fails to build (the failure mode of the string-surgery
// version this replaced). Rungs, cheapest information loss first:
//   (a) as built — returned untouched when it already fits, which is the overwhelmingly common case;
//   (b) the comment's task echo dropped: a byte-for-byte DUPLICATE, since the verbatim copy stays in task=;
//   (c) that plus the verbatim route= attribute — the first rung that costs unique information;
//   (d) nothing reaches the allowance: the header AS BUILT plus an over_ceiling sentence, because a caller who
//       hit the wall is owed the complete bundle and an honest label, not a mutilated bundle.
// Every candidate is measured WITH its own disclosure bytes included. Pure function of its inputs — no clock,
// no map order — so the chosen shape is deterministic.
//
// THE FIT TEST IS THE CALLER'S when what rides a header depends on the header. --for prices its root AFTER the
// ladder picks a shape: est_tokens=, plus over_ceiling="1" and the legend clause defining it whenever that price
// exceeds budget_tokens. Those bytes change with the shape, so no fixed payload can stand in for them, and pricing
// the BUILT header let a bundle ship 70 B past the allowance with no rung fired (PR #135, estchargecheck #11 A7).
// climbCeilingLadderBy climbs the same rungs against `fits( candidateHeader )`. climbCeilingLadder is its
// fixed-payload form, so the two cannot climb different ladders — and it returns the same CeilingLadderChoice,
// because a caller that needs the rung must not have to go looking for it in the string (see below).
//
// M3 — THE RUNG IS RETURNED, NOT LEFT TO BE GUESSED. A caller needs the verdict (--for puts over_ceiling="1" on
// its root when the last rung fires) and the only other place to read it from is the finished document, by
// searching it for the rung's own note. That is FORGEABLE: the header carries the caller's task echoed verbatim
// by contract (routeoncecheck), so a task containing the note text is indistinguishable from a rung that really
// fired — --for shipped `budget_tokens="100000" est_tokens="3932" over_ceiling="1"` on a 9.8 KB document for
// exactly that reason, a root contradicting itself in one unit, and --pack-task shipped the same label off the
// 13-character substring `over_ceiling:` typed into a task. The branch that BUILDS a candidate is the branch
// that knows its rung, so carrying that value OUT is what makes the forgery impossible rather than merely
// unlikely. Gate: test/ceilingverdictcheck.sh, both lenses.
//
// `fits` is NOT told the rung, and the first version of M3 was wrong to pass it one. The terminal rung (d) is
// the branch that never asks — it is what the ladder lands on when nothing fit — so `fits` can only ever be
// called with (a), (b) or (c), and a predicate that tested for (d) was testing a value it could not receive.
// --for had one, pricing over_ceiling="1"'s 70 B "onto the candidate that will actually carry them": invariantly
// false, and harmless only because the caller's real predicate (est_tokens > budget_tokens) prices those bytes
// on every candidate anyway. A branch that cannot fire is deleted here rather than documented.
enum class CeilingRung : std::uint8_t
{
    AsBuilt = 0,           // (a) it already fitted — the overwhelmingly common case
    EchoDropped,           // (b) the comment's task echo dropped — a byte-for-byte duplicate of task=
    EchoAndRouteDropped,   // (c) that plus the verbatim route= attribute — the first unique-information loss
    OverCeiling            // (d) nothing reached the allowance: the complete bundle, honestly labelled
};

struct CeilingLadderChoice
{
    std::string header;
    CeilingRung rung = CeilingRung::AsBuilt;
};

// TWO CEILINGS, ONE LADDER (2026-09-13, PR #215 review item 1). `fitsExact` is the ceiling the root PROMISES
// (est_tokens <= budget_tokens); `fitsAllowance` is that ceiling plus the first-entry tolerance. Each caller
// decides how to SPELL them: the fixed-payload wrapper below has one rate and compares bytes, while --for's
// lens prices markup and bodies at different rates and so asks its exact question in TOKENS, on the finished
// document (verbs_for.h fitsExactCeiling). This template never assumes bytes — it only asks "does it fit".
// Which rung is judged by which is the whole design:
//   (a) as built is judged by fitsExact — a document that already fits what its root PROMISES keeps everything,
//       and rung zero (the caller's droppable legend clauses, above this function in --for) is entered on the
//       same ceiling for the same reason: both are free, so they are tried at the tighter number.
//   (b) echo dropped is TRIED because (a) failed the exact ceiling, and ACCEPTED at the allowance. The two are
//       not the same question and the asymmetry is deliberate: the echo is a byte-for-byte duplicate of task=,
//       so DROPPING it costs the reader nothing and is worth doing at the tighter number; but REFUSING it for a
//       residual inside the tolerance would send the ladder on to (c), which throws route= away — real, unique
//       information — to buy bytes the tolerance already grants. Accepting (b) at the allowance is what keeps
//       (c) from firing on an overshoot (c) exists to tolerate. A bundle can therefore stop at (b), keep route=,
//       and still be labelled over_ceiling="1" by the verdict: that is the tolerance working, not a missed rung.
//   (c) route= dropped and (d) the honest label are judged by fitsAllowance — (c) is the first UNIQUE-information
//       loss and (d) is the verdict, and the tolerance exists precisely so neither fires on a residual a lens
//       cannot trim. Trimming real content, or calling a lens failed, at the exact ceiling would spend the
//       tolerance the design has always granted.
// Passing the same predicate twice reproduces the pre-#215 single-ceiling ladder exactly, which is what
// climbCeilingLadder's byte-ceiling pair does when a caller gives it one number.
template<typename BuildFn, typename FitsExactFn, typename FitsAllowanceFn>
inline CeilingLadderChoice climbCeilingLadderBy( BuildFn&& build, std::string_view builtHeader, FitsExactFn&& fitsExact,
                                                 FitsAllowanceFn&& fitsAllowance, bool hasRouteAttr, const CeilingLadderNotes& notes )
{
    if( fitsExact( builtHeader ) )
    {
        return { std::string( builtHeader ), CeilingRung::AsBuilt };
    }

    // ONE fit test per candidate. The rung-(b) shape used to be priced twice — harmless when `fits` is the
    // fixed-payload comparison below, but --for's predicate rebuilds and re-prices a whole header through
    // finishForLensHeader, so the second call was a duplicated fixpoint on every budgeted run.
    CeilingLadderChoice choice{ build( /*withRouteAttr=*/true, /*withTaskEcho=*/false, notes.echoDropped ), CeilingRung::EchoDropped };
    // (b) is enough when it reaches the exact ceiling, and ALSO when it merely lands inside the allowance: the
    // residual past the exact ceiling is what the tolerance is for, and nothing a reader would miss buys it back.
    bool candidateFits = fitsAllowance( std::string_view( choice.header ) );
    if( !candidateFits && hasRouteAttr )
    {
        choice        = { build( /*withRouteAttr=*/false, /*withTaskEcho=*/false, notes.echoAndRouteDropped ), CeilingRung::EchoAndRouteDropped };
        candidateFits = fitsAllowance( std::string_view( choice.header ) );
    }
    if( !candidateFits )
    {
        choice = { build( /*withRouteAttr=*/true, /*withTaskEcho=*/true, notes.overCeiling ), CeilingRung::OverCeiling };
    }
    return choice;
}

// The fixed-payload form — same rungs, same return. It hands back the CHOICE and not the header alone because
// both of its callers need the rung: --pack-task labels its root from it, and reading that label back out of
// the chosen string is the forgery above (`chosen.find( "over_ceiling:" )`, live until 0.6.1).
template<typename BuildFn>
inline CeilingLadderChoice climbCeilingLadder( BuildFn&& build, std::string_view builtHeader, std::size_t payloadBytes,
                                               std::size_t exactCeiling, std::size_t allowanceCeiling, bool hasRouteAttr,
                                               const CeilingLadderNotes& notes )
{
    const auto fitsWithin = [ & ]( std::size_t ceiling )
    {
        return [ &, ceiling ]( std::string_view header ) { return header.size() + payloadBytes <= ceiling; };
    };
    return climbCeilingLadderBy( build, builtHeader, fitsWithin( exactCeiling ), fitsWithin( allowanceCeiling ),
                                 hasRouteAttr, notes );
}

// ── B0.3 rank-adaptive --for payload budget (R1 hypothesis #4) ────────────────────────────────────────
// The --for lens spends the same per-result payload on rank 40 as on rank 1, and long conceptual queries
// (the A7 token blocker: production ceiling p95 +62.9%) surface doc-heavy winners. Downstream-LLM accuracy
// measurably DEGRADES with context length (R1's context-rot evidence), so the tail is trimmed by a rule
// that is a PURE function of (global rank, these fixed byte limits) — deterministic, query-independent:
//   rank 1..kForDocFullRankCount        → untouched (full doc excerpt + full signature);
//   rank ..kForDocExcerptRankCount      → doc excerpt truncated to kForDocExcerptBytes (UTF-8-safe + "…");
//   rank beyond kForDocExcerptRankCount → signature-only (no doc), signature capped at kForTailSigBytes.
// Applied ONLY when the caller opts in (the --for lens and the MCP `for` verb) — --pack-signatures, the
// default map, --format=candidates, and the golden are untouched by construction (default param off).
inline constexpr std::size_t kForDocFullRankCount    = 12;
inline constexpr std::size_t kForDocExcerptRankCount = 24;
inline constexpr std::size_t kForDocExcerptBytes     = 96;
inline constexpr std::size_t kForTailSigBytes        = 160;

// ── THE TWO <sigs> CUT READINGS (cut-fix lane A, 2026-09-23) — present-only legend clauses, one spelling for both dialects
// and every surface that splices them (the CLI --for header, the MCP `for` twin), like kForBudgetBytesNote. Each rides
// only on an answer whose <sigs> tag carries the case it defines (SigsCutReport), so a bundle nothing cut pays nothing.
//   • docs_dropped=N: the tier above removes the doc of every row past kForDocExcerptRankCount, ALWAYS (not budget-
//     driven), and the ladder's steps B/D remove more on a capped block. That used to leave no trace: a row without
//     <doc> read as a symbol without a doc comment. The clause names both tiers' thresholds (the static_assert pins them).
//   • capped="1" with shown == total: every row survived but was shrunk (ladder steps A..E); the reader-facing legends
//     said only "capped=1 if cut", so a shrunk-not-dropped block could not be told from a dropped one.
// No "--" in either: they ride inside an XML comment (G4).
inline constexpr std::string_view kForDocsDroppedNote =
    " [docs_dropped=N: N shown rows have a doc comment not printed (r>24 always, r5..24 if capped)]";
// #1031: a row whose attribute run is longer than decoratorrun.h's scan limit had its doc not looked for; docs_dropped= counts it.
inline constexpr std::string_view kForDocScanCutNote =
    " [docs_dropped also counts rows whose attribute run is longer than the scan limit: a doc above it was not looked for]";
inline constexpr std::string_view kForSigsShrunkNote =
    " [sigs capped=1 with shown=total: rows shrunk, none dropped]";
static_assert( kForDocExcerptRankCount == 24 && kForDocFullRankCount == 12,
               "kForDocsDroppedNote spells the tier thresholds (r>24; the ladder's r5..24): re-word it with these constants" );

// The docs reorder's reading (reorderDocsAfterCode), present-only on a tag that carries docs_after_code=. Says what it is
// NOT: no row was added or removed. No "--" (it rides inside an XML comment, G4).
inline constexpr std::string_view kForDocsAfterCodeNote =
    " [docs_after_code=N: N doc rows of the shown set moved below its code rows; same rows, reordered, none added or removed; "
    "a question naming docs keeps score order]";

// The head round-robin's reading (reorderHeadRoundRobin), present-only on a tag that carries files_first=. No "--" (G4).
inline constexpr std::string_view kForFilesFirstNote =
    " [files_first=N: N rows moved so r=1..8 are distinct files' best rows, score order, a repeated name once; same rows; "
    "fold, hops keep score order]";

//   • next= on <sigs> (knob-honesty-068): the call that serves the block uncut (sigsCutNextInvocation). Not the r=1 row's
//     next= (a body or the widening page), so it says which rows it serves.
inline constexpr std::string_view kForSigsNextNote = " [sigs next=: one call serving all total= rows uncut]";
inline constexpr std::string_view kForSigsNextBudgetNote =
    " [sigs next_budget_tokens=: call this tool again with that budget_tokens to get all total= rows uncut]";
// next_offset= is the resume index #362's budgeted candidate page will consume; NOTHING consumes it today — the for lens's own
// offset= pages the FILE-grain widening list, a different list — so the clause says so rather than implying a resume exists
// (rv-knob-honesty-068 N2). No consumer is added in this lane.
inline constexpr std::string_view kForSigsNextOffsetNote =
    " [sigs next_offset=: the candidate index the cut starts at; no consumer yet (the for offset pages files; next= re-runs the list)]";
// The clauses a <sigs> cut report owes, concatenated in a fixed order ("" when it owes none) — defined below SigsCutReport
// (sigsCutReportLegend), because the continuation's clauses read the report itself.

// ── B0 round 2 (H1): GLOBAL deterministic payload budget for the ranked --for bundle ─────────────────
// The rank tiers above cut only ~1% of the measured LocBench payload: the worst bundles are dominated by
// the TOP-12 full entries with long doc comments (payload p50 12,776 B / p95 18,793 B), and the paired
// token budget holds iff the whole response is capped at ≤ ~8,000 B (measured; 7,500 B ⇒ paired p95 ratio
// 1.000). So the --for lens (CLI --for + MCP `for` verb ONLY — never --pack-signatures, the default map,
// or the candidates export) enforces a fixed default budget over the whole bundle; the <sigs> block is
// where trimming happens, via a LADDER that is a pure function of (global rank, these constants), applied
// from the tail upward AFTER the rank tiers:
//   A. tail (rank > kForDocExcerptRankCount)  : signature shrinks 160 → kForCapTailSigBytes;
//   B. rank 13..24                            : doc excerpt dropped;
//   C. rank 1..12                             : doc capped at kForDocExcerptBytes;
//   D. rank 5..12                             : doc dropped, signature capped at kForTailSigBytes;
//   E. rank 1..4                              : signature capped at kForTailSigBytes (doc keeps its
//                                               kForDocExcerptBytes floor — never below sig 160 + doc 96);
//   F. entries of rank ≥ 5 dropped whole, tail-first (rank 1..4 always survive at the floor).
// Each single-entry action re-checks the budget, so the ladder stops at the first fitting state —
// deterministic, query-independent, and self-announcing (capped="1" on <sigs>). An EXPLICIT
// --token-budget=N overrides the default (N tokens × the conservative byte rate), so a caller who asks
// for a bigger (or smaller) bundle beats the default — but in AUTO-BUNDLE mode the sig side's claim on
// that wider ceiling is capped at THIS default budget (main.cpp sigSideCeiling, retired by forbudget-soft; classb-bytes-memo §2's
// N=8000 trap: an uncapped claim re-inflated the trimmed tail and crowded the auto bodies out), so the
// excess buys bodies, not sig tail. An explicit --pack-top-n keeps the whole-ceiling sig claim, and
// --signatures-only / --detail=N / --json (no auto bodies to reserve for) are likewise uncapped.
//
// STOP WHEN COMPLETE (forbudget-soft, owner decisions 2026-10-14; PROCESS rule 5). The default bundle's ranked head (<sigs
// total=>: the relevance floor intersected with kForLensDefaultTopN or --pack-top-n) IS the answer, so this budget is a
// STAIR-STEP TARGET, not a ceiling: steps A..E above still shrink row TEXT against it (an answer that fit before is
// byte-identical), but step F — the only step that removes a row — runs against kForRunawayGuardBytes below. The rows served
// past the target are disclosed on the block (<sigs past_target="K">: K shown rows, the K lowest in score order, are the ones F
// would have dropped here; the reorders give them any r=) and the budget_bytes= clause calls this number a target on such an answer. An EXPLICIT --token-budget is a SOFT
// target over the rows alone (forSigsBudgets below); the text above about its frozen sig share describes the
// legacy hard-ceiling regime it replaced.
inline constexpr std::size_t kForPayloadBudgetBytes = 7500;
inline constexpr std::size_t kForCapTailSigBytes    = 96;

// ── THE RUNAWAY GUARD (forbudget-soft; PROCESS rule 5's role (a)) ────────────────────────────────────────────────
// The one default-regime row cut. Measured on the same quantity the 7.5 KB target measures (the charged header + the charged
// sections + <sigs>), far above a typical answer: hitting it is a BUG SIGNAL (a recursion, a dump, a head far wider than any
// question needs), never a budget. A default answer that hits it discloses over_ceiling="1" on the root, <sigs capped="1"
// next=…> (the continuation serves every row: an explicit target is never cut by this guard, see max(guard, T)) and
// forRunawayGuardNote(). The value is set by the lane's pre-registered guard rule (forbudget-soft, frozen before the code): roundup_1000( max( 4 x the
// target, 2 x the largest complete default payload on the round-2 --for argv ) ) = max( 30,000, 2 x 12,519 ) = 30,000 B (44
// default-regime round-2 answers, measured on the provisional 32,000 build); verified with zero hits on the round-4-only (max
// 13,005 B) and capsweep (max 12,094 B) argv. Gate: test/forsoftbudgetcheck.sh (D4, D4b, NX2).
inline constexpr std::size_t kForRunawayGuardBytes = 30000;
static_assert( kForRunawayGuardBytes >= 4 * kForPayloadBudgetBytes, "the runaway guard sits far above the default target" );
// The reading spliced on an answer that hit the guard (and only there). It names the value so a reader (and the gate) reads the
// guard from the answer itself. "A bug signal" is true of a default-size head; an explicitly wide --pack-top-n head is named
// as the other way to reach it. No "--" (it rides inside an XML comment, G4).
inline std::string forRunawayGuardNote()
{
    return " [over_ceiling=1: the ranked head passed the runaway guard of " + std::to_string( kForRunawayGuardBytes )
         + " B (header plus ranked payload), so the rows past it are cut and sigs next= serves them all; on a default-size head"
           " this is a bug signal, not a budget (a wide pack-top-n head can reach it too)]";
}

// ── THE TWO <sigs> BUDGETS (forbudget-soft, owner decisions 2026-10-14; gate: forsoftbudgetcheck) ──────────────────────
// `target`: what the ladder's text-shrink steps A..E aim at (serialize.h trimSigLadder's effectiveBudget). `rowDrop`: where
// its row-drop step F aims (SigsCutReport::rowDropBudgetBytes). Both in the block's own bytes.
//   • DEFAULT (no --token-budget, softRowBytes == 0): the target is kForPayloadBudgetBytes' sig share (the bundle's charged
//     header + sections subtracted), exactly as before, so an answer that fit is byte-identical; rows drop only past the
//     runaway guard's share (kForRunawayGuardBytes, the same quantity) — the whole ranked head is the answer.
//   • SOFT TARGET (an explicit --token-budget / MCP budget_tokens: T = softRowBytes): T is charged against the ROWS inside
//     <sigs> only — never the header or a disclosure — so the compact and full dialects serve the same rows. Rows drop,
//     tail-first, until they fit the row budget (+ the "<sigs></sigs>" wrapper); rank 1..4 always ship. Rows are therefore a
//     rank prefix, monotone in T. RESERVE SECTIONS FIRST (round C, owner decision 2026-10-14): the text tier and the TARGET
//     CUT (what A..E aim at, and where the default regime's past_target= would start) is the retired hard ceiling's sig
//     claim — T less the charged header and sections as the full dialect prices them (`fullFixedBytes`), and on the default
//     auto bundle (`tierAtDefault`: bodies or hops ride after the rows and no --pack-top-n names a sig posture) no more than
//     the DEFAULT target's share (classb-bytes-memo §2's N=8000 trap: a wider target must not re-inflate row text at the
//     bodies' expense). The trailing sections (lego/compose scope, hops, bodies, the tail) are funded as if the rows stopped
//     at that cut, so each keeps at least the share the hard ceiling gave it; the rows past the cut then fill what the
//     sections leave of T (the caller's second rowDrop, runForLens) — and never fall below the cut.
struct ForSigsBudgets
{
    std::size_t target  = 1;   // >= 1: 0 means "no budget" to packSignatures
    std::size_t rowDrop = 0;   // > target whenever a soft target or the guard is in force
};
inline ForSigsBudgets forSigsBudgets( std::size_t softRowBytes, std::size_t fixedBytes, std::size_t fullFixedBytes, bool tierAtDefault ) noexcept
{
    constexpr std::size_t kSigsWrapperBytes = 13;   // "<sigs>" + "</sigs>": the block's own frame, not a row
    const auto share = []( std::size_t budget, std::size_t fixed ) { return budget > fixed ? budget - fixed : std::size_t( 1 ); };
    ForSigsBudgets b;
    if( softRowBytes > 0 )
    {
        // round C (owner decision 2026-10-14, RESERVE SECTIONS FIRST): the target is the retired hard ceiling's sig claim at this
        // N — T less the bundle's charged header and sections as the FULL dialect prices them (one cut for both dialects), and
        // on the default auto bundle no more than the default target's share — so the rows at the target are the rows that
        // ceiling served, the trailing sections are funded as if the rows stopped there (the default regime's own rule), and
        // the rows past it fill what the sections leave of T (the caller narrows rowDrop to that once they are rendered).
        const std::size_t cut = share( softRowBytes, fullFixedBytes );
        b.target  = tierAtDefault ? std::min( cut, share( kForPayloadBudgetBytes, fullFixedBytes ) ) : cut;
        b.rowDrop = softRowBytes + kSigsWrapperBytes;
    }
    else
    {
        b.target  = share( kForPayloadBudgetBytes, fixedBytes );
        b.rowDrop = std::max( share( kForRunawayGuardBytes, fixedBytes ), b.target + 1 );
    }
    ENSURES( b.target >= 1 && b.rowDrop > b.target, "forSigsBudgets: the row-drop budget sits above the text target" );
    return b;
}

// ── ROUND C (owner decision 2026-10-14, RESERVE SECTIONS FIRST): the shared arithmetic of the soft target's row refill ──────
// The rows past a soft target's cut fill what the trailing sections served before them left of T: this is the row-drop budget
// a refill render passes (SigsCutReport::rowDropBudgetBytes, the "<sigs></sigs>" frame added as forSigsBudgets adds it). At or
// under the ladder's target it IS the cut (sigsRowDropEffective), so the rows never fall below it. CLI XML, JSON and MCP `for`.
inline std::size_t forSoftRowDropFill( std::size_t targetBytes, std::size_t sectionsServedBytes ) noexcept
{
    constexpr std::size_t kSigsWrapperBytes = 13;   // "<sigs>" + "</sigs>", as forSigsBudgets
    return ( targetBytes > sectionsServedBytes ? targetBytes - sectionsServedBytes : 0u ) + kSigsWrapperBytes;
}
// What a soft target's bundle budget leaves the trailing sections once `spentBytes` (the rows at the cut and the fixed
// sections) are paid — the share forSoftSectionsOptIn and the tail fill read.
inline std::size_t forSoftSectionsShare( std::size_t budgetBytes, std::size_t spentBytes ) noexcept
{
    return budgetBytes > spentBytes ? budgetBytes - spentBytes : 0u;
}
// A refill render replaces the first render's redaction count rather than adding to it: take the first render's own
// contribution (`after` less `before`, snapshotted around it) back out of the run's tally before rendering again.
inline void redactTakeBack( RedactCounts* tally, const std::optional<RedactCounts>& before, const std::optional<RedactCounts>& after ) noexcept
{
    if( tally == nullptr || !before || !after )
    {
        return;
    }
    for( std::size_t k = 0; k < tally->byKind.size(); ++k )
    {
        tally->byKind[k] -= after->byKind[k] - before->byKind[k];
    }
}

// ── THE --for LENS'S RANKED-HEAD CAP, OWNED ONCE (round-4 finding F-03) ──────────────────────────────
// How many ranked symbols the --for lens considers before the relevance floor narrows it and the ladder
// above trims it. The CLI lens (`--pack-top-n`, else this) and the MCP `for` verb MUST read the same
// number. They spelled it as two independent literals, and the MCP side was additionally handed the
// SERVER-WIDE `--top-k` — default 200, the ranked MAP's row cap, a knob `--for` is documented to ignore
// (cli.h honorsTopK). Since the `for` tool schema exposes no cap of its own, EVERY MCP `for` call an agent
// could make ran a 5x wider candidate pool than the CLI's: on `parse arguments` over this repo,
// dropped_positive="169" against the CLI's "11", and a substantially different served symbol set, with no
// argument able to reach the CLI's behavior. Accepted-and-ignored is a named failure family here; silently
// honoring a knob the twin surface ignores is its mirror image, and it moved what an agent was served.
// Gate: test/mcpforparitycheck.sh compares the two dialects' served symbol SET and dropped_positive= value.
inline constexpr int kForLensDefaultTopN = 40;

// ── T3 terminal-by-default --for (pre-registered: docs/EVALS.md §4, T3 round) ────────────────────────
// The default --for bundle serves the top-ranked symbols' FULL bodies inline after the signatures — the
// month-scale transcript mine measured map-then-read as the single biggest non-terminal chain, and the
// terminal verb that already carried bodies (--pack-task) was called zero times in the same month, so
// the DEFAULT gets richer rather than a richer verb staying unreachable. This allowance is the body
// budget the DEFAULT bundle gains ON TOP of kForPayloadBudgetBytes (~1.6K tokens at kBytesPerTokenBody):
// the signature budget above is untouched, so the ranked map is byte-identical to the signatures-only
// run and the bodies ride only on this disclosed extra. An EXPLICIT --token-budget=N is a soft target over
// the rows (forbudget-soft) — no allowance; bodies take what the <sigs> rows left of N, the rows shrunk at
// the default's tier on this bundle (forSigsBudgets tierAtDefault), so a wide N never re-inflates row text at
// the bodies' expense (the forbudgetmonotoncheck invariant: a wider target never serves less decisive
// content). Disclosure is on
// the <ctx> root (bundle="auto" bodies="N", reason="budget" when none fit) plus a legend sentence;
// --signatures-only opts out byte-identically; --detail=N (the explicit knob) supersedes the automatic
// selection. Candidate cap: kPackTaskBodyCandidates — the default --for converges on the pack-task shape.
// This is the SIX-CANDIDATE pool; when the route's anchor restriction leaves exactly one candidate it is
// superseded by kForAnchorBodyBudgetBytes just below. Nothing else supersedes it.
inline constexpr std::size_t kForAutoBodyBudgetBytes = 6000;

// ── THE ANCHOR-RESOLVED BODY ALLOWANCE (pre-registered: docs/EVALS.md, the T3 body-budget round) ──────
// The allowance above is a POOL sized for up to kPackTaskBodyCandidates = 6 bodies. But on a name-exact
// route restrictBodiesToRouteAnchor (main.cpp) runs first and frequently collapses the candidate set to
// EXACTLY ONE — the anchor's own definition — and the bundle then rations a six-body pool against a
// one-body answer. On a large class it refuses: default bundleBudget is kForPayloadBudgetBytes, so the
// allowance cannot exceed 7500 + 6000 = 13,500 B even with a zero-byte signature side, while duckdb's
// `class Deserializer` body is 14,875 B. Measured: the anchor-body round moved six golds to the right
// anchor and two of them (ClientContext, Deserializer) then emitted bodies="0" reason="budget" —
// the right answer not fitting where the WRONG one-line forward declaration always had.
//
// So when the route is at its MOST certain about what the caller wants — a name-exact query whose anchor
// resolved to a definition, and a candidate set of exactly one — that one body is funded at a one-body
// rate instead of a six-body pool's share. The three conditions are all checked at the one call site
// (main.cpp buildForAutoBodies); this constant is only the rate.
//
// THE NUMBER IS DERIVED FROM THIS TOOL'S OWN REGISTERED CONSTANTS, not from the probe set that measured
// the defect: it is what kForAnchorBodyBudgetTokens (6000, the --pack-task default when T3 registered it; the
// default rose to 16000 on 2026-12-21 and this did not follow — packtask.h says why) buys at kBytesPerTokenBody, i.e.
// ONE ANCHOR-RESOLVED BODY MAY COST AT MOST WHAT ONE WHOLE (6000-token) --pack-task BUNDLE COSTS. That identity is machine-checked by a
// tolerance-band static_assert in packtask.h (where both terms are visible) rather than left as a comment,
// so the value cannot drift away from its own rationale. Cost stays disclosed where it is incurred:
// est_tokens already charges bodies at kBytesPerTokenBody.
//
// WHAT IT IS NOT, and the three bounds that keep it that way (gate: anchorbodycheck arms 7c/7d/7e):
//   • not a general budget increase — kForAutoBodyBudgetBytes above is untouched, packBodies is untouched,
//     and every other verb (--pack-task, --expand, --detail=N, --exemplar, --from-trace, MCP, the compact
//     <hops> builder) is byte-identical by construction;
//   • not a licence to serve a SET — the candidate set must be exactly 1, so "funds at most one body" is a
//     fact about the input rather than an accounting argument; an anchored bundle with 2+ same-named
//     definitions in the anchor's file keeps the fixed pool;
//   • not a repeal of whole-body-or-nothing — truncateOversizedFirst stays false, so a definition larger
//     than THIS ceiling is still dropped and disclosed. The honest zero does not go away; it moves.
// An explicit --token-budget=N stays a hard ceiling and never sees this constant, exactly as T3 registered.
inline constexpr std::size_t kForAnchorBodyBudgetBytes = 22800;

// ── DEEP-TAIL d2: the FILE-GRAIN TAIL of the --for bundle (registered: docs/EVALS.md, deep-tail round) ──
// The lens serves ranked SYMBOL heads concentrated in few files; a consumer that needs file-grain recall
// 20+ deep (external re-measure: the pre-registered retrieval lanes score exactly that) runs out of files
// long before that depth — measured externally as the ENTIRE recall gap on the one task family where the
// head's MRR already wins. Zero-score files are NOT served (the LB-A relevance-floor reasoning at file grain).
// The REMAINING candidate files (a positive lens score, not among the shown head's files), in the deterministic
// best-symbol projection of the same (score desc, id asc) order the head selected with — the rank rows; each names the
// file's top lens symbols in sym= (tail-sym, train 30: the file page's own top[] for that file, paths-only before).
// FOLD C (forbudget-soft round C, owner decision 2026-10-14): page 0 of the --for file page (forpage.h computeForFilePage:
// one row per positive-score file, file-first by the IDF share its top symbols cover) follows them, each row with sym=
// naming its top symbols, so the answer carries its file grain and a capped tail's next= is the page itself. Measured
// before the fold (arm M4, the page appended to the answer): 6 of 6 predicted rows reached an R0-missing item, none lost
// one. The model and its renderers live in forpage.h (they need the page's ranking and its next= composer); the constants
// and the legend stay here, where the --for header reads them.
//   • DEFAULT regime: kForFileTailShownCap rank rows + the page rows among the file page's first kForFileTailPageWalk
//     (FOR-TAIL-WIDE, 2026-11-04: 4 pages, not 1; R-ladder: 6 of 7 items the raised page recovered sat at file-page rank
//     57-177), sym= on the rank rows and page rows 1..kForFileTailPageRows only; the bytes ride ON TOP of the
//     sig/body budgets and are measured into est_tokens.
//   • EXPLICIT --token-budget (a soft target): the tail is a trailing section funded first at its share — the
//     bytes left once the rows at the target cut and the sections before it are paid (runForLens) — and fills
//     that share (its last row may cross it); every cut carries next=. kForFileTailShellReserve sizes the
//     empty shell `<tail total="NNNNN" shown="0" capped="1"></tail>`.
inline constexpr std::size_t kForFileTailShownCap     = 24;   // the rank rows (deep-tail d2): files outside the shown head
inline constexpr std::size_t kForFileTailPageRows     = 40;   // FOLD C: page 0 of the file page (forpage.h kForPageRowsDefault)
inline constexpr std::size_t kForFileTailPageWalk     = 160;  // FOR-TAIL-WIDE: page rows the tail walks (4 pages)
// TAIL-SYM-WIDE (2026-11-10, the parked FTW-SYM follow-on of #536): the widened rows (past page 0, listed after every page 0 row)
// that carry sym= too, in their listed order — the same pick as a page 0 row (forpage.h tailPageRowSym: the file's top
// kForPageSymNameCount symbols by lens rank, names the ranker already scored for that file). 120 = every widened row a plain walk
// lists (arm B of s0-unnamed-concept-1110 M1; arm A was 40); a code-first walk may list more (its doc rows ride beside 160 code
// rows), and those print p= only, counted by p_only=. The legend clauses below spell this number: move them with it.
inline constexpr std::size_t kForFileTailSymWideRows  = 120;  // TAIL-SYM-WIDE: widened rows (past page 0) that carry sym=; the rest p= only
static_assert( kForFileTailSymWideRows <= kForFileTailPageWalk && kForFileTailSymWideRows == 120,
               "kForFileTailWideLegend, its compact twin and kForFileTailPathOnlyWhy spell 120: move them with the constant" );
inline constexpr std::size_t kForFileTailShellReserve = 48;
inline constexpr std::size_t kForFileTailSphinxTxtRows = 24;  // code-first tail: Sphinx .txt pages listed beside the window's docs (forpage.h)

// The legend clause defining BOTH deep-tail surfaces (the r= rank fact and the <tail> element) — a named
// constant, shared by the CLI --for header and the MCP `for` twin, so the sigs-budget exemption in each
// dialect subtracts EXACTLY the bytes the clause adds (the kForAutoBundleLegend pattern). No "--" anywhere:
// it rides inside an XML comment where "--" is ill-formed (G4).
inline constexpr std::string_view kForFileTailLegend =
    "; tail: file-grain rows, WEAKER evidence than the ranked rows: first the positive-score files NOT among the "
    "shown sigs rows, the files of trimmed rows first, best-symbol rank order; then the file page's first 40 rows "
    "not listed above, file-first (the IDF share of the query's subtokens its top 8 symbols cover); "
    "sym= its top symbols by lens rank, minus names a sigs row or the syms block shows (a pointer, not the answer); "
    "total=every positive-score file, shown=printed, capped=1 when they differ, next= the page from its first unprinted row. "
    "r= on a ranked row is its 1-based rank in this lens ranking, rows in r= order, p= the file (a gap = a budget-trimmed row)";
// docs-rest CI fix 2: the order the tail really uses on a CODE question (filter.h taskAsksForDocText false; forpage.h
// computeFileTail): every code row of both parts, then the doc rows. Present-only beside kForFileTailLegend, where that order
// applies (forpage.h tailOrdersCodeFirst: a code question over an index holding a doc unit); a question asking for doc text keeps
// the plain interleaved walk, and an index with no doc unit has no doc row to move, so neither carries it.
// Sigs-charge-exempt with the clause it qualifies. No "--" (it rides inside an XML comment).
inline constexpr std::string_view kForFileTailCodeFirstLegend =
    "; tail order on this code question: every code file of both parts first, each part in the order above, then the doc "
    "files (.md, .rst, a Sphinx .txt page) in that order";
// FOR-TAIL-WIDE (2026-11-04): the page rows go on past page 0 to the file page's first kForFileTailPageWalk rows, p= only past the
// old cut. Present-only: rides beside kForFileTailLegend when the file page holds more rows than page 0 (forpage.h
// fileTailWalksPastPage0), so an answer whose tail ends inside page 0 keeps its bytes. Sigs-charge-exempt with the clause it
// qualifies. No "--" (it rides inside an XML comment).
// Fix round 1 (review F2-F5, CodeRabbit 4476426219): a code question walks 160 CODE rows (doc rows within the first 160 ride
// beside them), the p=-only rows come after every row with sym=, a file the head shows is not listed past the old cut, and
// p_only= counts the shown p=-only rows.
inline constexpr std::string_view kForFileTailWideLegend =
    "; tail walk: the page rows go on to the file page's first 160 rows (a code question: its first 160 code rows, plus the "
    "doc rows within its first 160 rows); a row past page 0 (a code question: past its first 40 code rows, a doc past row 40) "
    "comes after every page 0 row, skips files the head shows and carries sym= too; past 120 such rows p= only, p_only= counts them";
// SIZE-2 (size-trim): present-only beside a tail that folded widened rows (forpage.h FileTail::folded); after the walk clause.
inline constexpr std::string_view kForFileTailFoldedLegend =
    "; tail folded=class=N: on a code question, N rows past page 0 of that file class (doc, config, script, testdata, other) "
    "are not listed, unless the task names the class (adding a new X, or a quoted message, keeps doc and config); next= pages from the first one";
inline constexpr std::string_view kForCompactFileTailFoldedLegend =
    "; t folded=class=N: N p= only rows of that class (doc|config|script|testdata|other) not listed, next= pages to them";
inline constexpr std::string_view kForFileTailFoldedWhy = "rows past page 0 of these non-code file classes are counted, not listed; next pages to them";
// SIZE-3a (size-trim): present-only beside a <d same_as=> row (packSignatures SigRowSpelling::foldRepeatedText)
inline constexpr std::string_view kForSameAsLegend =
    "; d same_as=N: this row's doc and signature text equal the earlier row n=N's, so they are not repeated (every other attribute is its own)";
inline constexpr std::string_view kForCompactSameAsLegend = "; d same_as=N: doc+sig text as row n=N (not repeated)";
// The JSON twin of that clause's p_only= (the JSON answer carries no legend): "p_only_why" beside "p_only" (forpage.h)
inline constexpr std::string_view kForFileTailPathOnlyWhy = "rows past the first 120 rows after page 0 of the file page print the path only (sym empty)";

// R2-AF (round 2, S4): the legend clause defining `<hdr p= of=/>` — verbatim, round-2 amendment §R7. A
// named constant, shared by the CLI --for header and the MCP `for` twin (rw::forNamedHeaderRows,
// mention.h, is the ONE resolver both surfaces call), present-only: appended only on an answer that
// actually carries a row. 198 B, priced and pinned (test/forhdrshapecheck.sh).
inline constexpr std::string_view kForHdrLegend =
    "; hdr p= of=: the file the task names (of=) has exactly one same-directory, same-stem declaration/"
    "implementation partner (p=), listed first by name alone: a lookup, not a ranked or graph-derived row";

// ── COMPACT CONCEPTUAL SERVING (pre-registered: docs/EVALS.md, the T3 route-narrowing round) ──────────
// On the CONCEPTUAL route — the subtoken+body ranker, the route that names no anchor — the allowance
// above is where this tool's bytes actually go and where they cost it the standing head-to-head: class B
// runs 2.39x the competitor's bytes, bodies (CDATA plus their <calls> lists) are 52.7% of every class-B
// byte, and the competitor answers the same neighbourhood question in 0.7-1.0 KB. That is the case for
// this shape on its own. So the route serves the ranked map plus one-hop edge context and no body text.
//
// A transcript pass supports it — 17 of 17 body-serving episodes re-read the file before editing, zero
// clean body-use — and that support is SCOPED: one mechanism behind it is that Claude Code 2.1.209's
// Edit tool requires a prior Read, which other harnesses are not known to share and which any release
// may change. Nothing here detects or conditions on a harness, and nothing here may be changed to: the
// only condition this serving reads is the tool's own route tag. See docs/EVALS.md for the registered
// re-measure trigger if that harness contract moves.
//
// THE CONSTANT IS DERIVED, NOT TUNED, and TWO independent derivations agree on it inside 11%, which is
// why it is one number rather than a range:
//   • the edge-context SHARE of what the body allowance buys — across the 15-query class-B set the
//     <calls> lists are 14,602 B of the 97,470 B bodies section, 15.0%, and 15.0% of
//     kForAutoBodyBudgetBytes is 900 B;
//   • the competitor's own recorded one-hop `context` answer, the shape this mode copies, measured at
//     0.7–1.0 KB per query in the same head-to-head round.
//
// IT BUDGETS THE WHOLE COMPACT SURFACE, not just the rows. The first registration draft priced the hops
// alone and left the legend, the root attribute and the section wrapper riding free — the same "a
// disclosure has BYTES" trap the --for root legend already recorded once. Corrected before any compact
// byte was measured: the caller subtracts its own fixed disclosure from this number and passes the
// remainder to packHops, so a longer legend buys fewer edges rather than a bigger bundle. Same regimes
// as the body allowance otherwise: it is what the DEFAULT bundle gains on top of kForPayloadBudgetBytes,
// and an EXPLICIT --token-budget=N stays a hard ceiling (the hops take only genuine leftover).
inline constexpr std::size_t kForCompactSurfaceBudgetBytes = 1000;

// deterministic UTF-8-safe prefix cut + a visible ellipsis (the honest "there was more" marker); the
// boundary back-off mirrors docCommentBefore's cap cut. No-op when the text already fits.
inline void truncateUtf8WithEllipsis( std::string& s, std::size_t maxBytes )
{
    if( s.size() <= maxBytes )
    {
        return;
    }
    std::size_t cut = maxBytes;
    while( cut > 0 && ( static_cast<unsigned char>( s[cut] ) & 0xC0 ) == 0x80 )
    {
        --cut;
    }
    s.resize( cut );
    s += "\xE2\x80\xA6";   // U+2026 ellipsis
}

inline constexpr double bytesPerTokenFor( Lang l ) noexcept
{
    for( const TokenCalib& c : kTokenCalib )
    {
        if( c.lang == l )
        {
            return c.bytesPerToken;
        }
    }
    return kBytesPerTokenDefault;
}

// ── §H7: THE one conversion from EMITTED BYTES to reported tokens ──────────────────────────────────
// est_tokens used to be a per-PAYLOAD formula, and the formulas did not keep up with the emitters:
// estimateTokens() below models the map's kept symbol SET, --expand grew a second estimator of its own
// (estimateExpandBodyTokens), and the remaining payloads were never charged at all — one measured number
// covered four different documents (MEASURED on src/, --top-k=10: bare map 1435 B, --metrics 2129 B,
// --pack-signatures 12850 B, --pack-top-n=3 67143 B, --outline 2668 B, all reporting est_tokens=507, up
// to ~52x under). A formula per payload is exactly how that recurs, so no emitter estimates its own size
// any more: each one MEASURES the bytes it actually wrote and converts them HERE, at the calibrated rate
// for what those bytes ARE (a kTokenCalib / model-weighted rate for markup+signatures,
// kBytesPerTokenBody for def bodies and raw source). Rounds to nearest so the number never systematically
// under-reads. ASSUME, not a clamp: a non-positive rate is a corrupt caller, never a runtime condition.
inline std::size_t tokensForEmittedBytes( std::size_t emittedBytes, double bytesPerToken ) noexcept
{
    ASSUME( bytesPerToken > 0.0 );
    return std::size_t( double( emittedBytes ) / bytesPerToken + 0.5 );
}

// M11 (capture-audit 2026-09-04, lens 7 F-EST-1): THE PRICED ROOT. Every --token-budget consumer prices the
// document it delivers ON ITS ROOT ELEMENT, in tokens — the unit budget_tokens=/budget= are in — so a parser
// that discards comments still reads the number (attrvocabcheck §3 gave the map that; --pack-task/--from-trace/
// --handoff/--expand --top-k=0 priced nothing, or only in prose). The attribute is part of the document it
// prices, so the digits are converged the way --for's header splice converges them (≤4 passes). `markupBytes`
// are priced at `markupRate`, `bodyBytes` at kBytesPerTokenBody. Returns the attribute string; `outTokens`
// receives the number, so the caller's own --token-budget gate reads the SAME value the root shows.
// The body-rate sections may come already priced (`bodyTokens`, --for's per-section charge): pricedRootAttrTokens is the
// same fixpoint over them, and pricedRootAttr its byte-count reader.
inline std::string pricedRootAttrTokens( std::size_t markupBytes, double markupRate, std::size_t bodyTokens, std::size_t* outTokens )
{
    std::size_t estTokens = tokensForEmittedBytes( markupBytes, markupRate ) + bodyTokens;
    std::string attr      = " est_tokens=\"" + std::to_string( estTokens ) + "\"";
    for( int pass = 0; pass < 4; ++pass )
    {
        const std::size_t next = tokensForEmittedBytes( markupBytes + attr.size(), markupRate ) + bodyTokens;
        if( next == estTokens ) { break; }
        estTokens = next;
        attr      = " est_tokens=\"" + std::to_string( estTokens ) + "\"";
    }
    if( outTokens ) { *outTokens = estTokens; }
    return attr;
}
inline std::string pricedRootAttr( std::size_t markupBytes, double markupRate, std::size_t bodyBytes, std::size_t* outTokens )
{
    return pricedRootAttrTokens( markupBytes, markupRate, bodyBytes > 0 ? tokensForEmittedBytes( bodyBytes, kBytesPerTokenBody ) : 0, outTokens );
}

// What a --for root's number was converged from, at kBytesPerTokenDefault: kept so a pass that later rewrites markup inside the
// priced span re-prices the root through the same fixpoint (repriceRootAfterCut) — no second estimator, no second pass.
struct PricedRootInputs
{
    std::size_t markupBytes = 0; // every markup byte the number priced, its own est_tokens= attribute excluded
    std::size_t bodyTokens = 0; // the body-rate sections, already priced
};

// ONE-SIDE-REACH (foronesidereach.h) and SIBLING-DEMOTE (forsiblingdemote.h) rewrite printed <sigs>/<callers> rows as tail pointers,
// and R-DEDUP's <syms> (forfilesyms.h tailRowsWithoutPicks) cuts names from the head files' tail rows, after the root was priced. `doc` is the
// answer after that markup rewrite and `pricedBytes` the size of the answer the root was priced on (the same est_tokens= digits in
// both), so the priced markup is now in.markupBytes + doc.size() - pricedBytes. The difference is SIGNED: the legend comment plus
// short pointers can outweigh the short rows they replace. The root's est_tokens= value is replaced with the fixpoint over the
// rewritten markup. Only the number moves; every other byte stays.
inline void repriceRootAfterCut( std::string& doc, const PricedRootInputs& in, std::size_t pricedBytes )
{
    constexpr std::string_view kKey = " est_tokens=\"";
    const std::size_t lt = doc.find( '<' );
    const std::size_t gt = lt == std::string::npos ? std::string::npos : doc.find( '>', lt );
    const std::size_t at = gt == std::string::npos ? std::string::npos : doc.find( kKey, lt );
    const std::size_t end = at == std::string::npos ? std::string::npos : doc.find( '"', at + kKey.size() );
    // the caller priced this root itself (CLI finishForLensHeaderPriced, MCP priceForTaskRoot) and rewrote only what it priced
    EXPECTS( end != std::string::npos && end < gt, "repriceRootAfterCut: the root carries the est_tokens= its caller priced" );
    EXPECTS( pricedBytes <= in.markupBytes + doc.size(), "repriceRootAfterCut: the cut removed only priced markup" );
    doc.replace( at, end + 1 - at, pricedRootAttrTokens( in.markupBytes + doc.size() - pricedBytes, kBytesPerTokenDefault, in.bodyTokens, nullptr ) );
}
// R1 (terminality round A 2026-09-05): the ONE definition of over_ceiling=, hoisted to sit beside the
// estimator whose number it qualifies. It was a function-local constant in verbs_for.h, which is why the
// MCP `for` twin — priced at the same wave-2 merge (mcpverbs.h F5) — could serve est_tokens past a stated
// budget_tokens with no attribute and no legend clause: the wording was not reachable from there, so the
// rule was not either. Both --for dialects and the MCP twin splice THIS string, so the sentence a reader is
// given and the predicate the surfaces apply cannot drift apart. No "--" in it: it rides inside an XML
// comment, where a double hyphen is ill-formed (G4).
inline constexpr std::string_view kOverCeilingLegend = " over_ceiling=1 says est_tokens exceeds budget_tokens";

// #61 (2026-09-09): the same sentence for the OTHER ceiling a task lens can be handed. `--for --detail=N`
// reads --max-tokens (cli.h's kShapingVerbs carve-out) and prints max_tokens= on its root, so a root can
// name budget_tokens=, max_tokens=, or BOTH — and METHODOLOGY §9 #6 requires the definition to name the
// ceiling actually on the document carrying it. Keyed on which ceilings the ROOT CARRIES rather than on
// which one was exceeded: that keeps the choice independent of the est_tokens fixpoint the label rides
// inside (the fixpoint only ever RAISES the number, so a which-one-fired spelling could be made stale by
// the very bytes it costs), and it leaves a budget-only document byte-identical to what it was before.
inline constexpr std::string_view kOverCeilingMaxTokensLegend = " over_ceiling=1 says est_tokens exceeds max_tokens";
inline constexpr std::string_view kOverCeilingBothLegend      = " over_ceiling=1 says est_tokens exceeds budget_tokens or max_tokens";

// The selector, so no surface picks the wording by hand. One sentence, one predicate, per document.
inline constexpr std::string_view overCeilingLegendFor( bool namesBudgetTokens, bool namesMaxTokens ) noexcept
{
    if( namesBudgetTokens && namesMaxTokens )
    {
        return kOverCeilingBothLegend;
    }
    return namesMaxTokens ? kOverCeilingMaxTokensLegend : kOverCeilingLegend;
}

// Splices `attrs` into the FIRST start-tag of `doc` (the root — its own attribute values are XML-escaped, so
// the first '>' closes it).
inline void spliceRootAttrs( std::string& doc, std::string_view attrs, std::size_t rootTagAt = 0 )
{
    const std::size_t lt = doc.find( '<', rootTagAt );
    const std::size_t gt = lt == std::string::npos ? std::string::npos : doc.find( '>', lt );
    // Every caller composed `doc` itself around its own root start tag (main.cpp's <ctx>, packtask/tracelocus's bundle,
    // handoff's packet, the MCP for bundle — traced 2026-09-19), so a document without one is a caller bug.
    EXPECTS( gt != std::string::npos, "spliceRootAttrs: the caller built a document with a root start tag" );
    const bool selfClosing = gt > 0 && doc[ gt - 1 ] == '/';
    doc.insert( selfClosing ? gt - 1 : gt, attrs );
}


// A header that PRINTS est_tokens is part of the document est_tokens describes, so its own digit count feeds
// back into the number. Emitters whose header is a plain string iterate that to a fixpoint (serialize(), and
// recall.h's buildRecall before it); emitters whose header can only be produced by writing to a stream price
// the digit string with this reserve instead — 8 digits covers any document up to ~100M tokens, i.e. ≈3
// tokens of slack, far inside the estimate's own accuracy band.
inline constexpr std::size_t kEstTokensFieldReserve = 8;

// §H7 — a payload SECTION appended after the map (<sigs>, <src>, <bodies>, <outline>), rendered and charged
// in ONE step: the bytes it will actually contribute, and what those bytes cost at the rate appropriate to
// what they ARE. Every such block goes through here, which is the point — a new appended section cannot be
// added without naming its rate, and cannot be added without being charged. That replaces the previous
// arrangement, where --expand grew a bespoke estimator (estimateExpandBodyTokens: ~90 lines, a second read
// of every file, mirroring packBodies' accounting closely enough to be "honest ±15%") and the other three
// sections were simply never counted.
//
// DEGRADE: an open_memstream failure leaves isRendered false — the caller streams that section directly and
// est_tokens then does not cover it, which is exactly the pre-§H7 behaviour for that one run, never a
// fabricated number. Callers with a cheaper fallback estimate (--expand has one) may use it instead.
struct ChargedSection
{
    std::string xml;                 // the rendered bytes — empty when the section emits nothing, or on degrade
    std::size_t tokens     = 0;      // tokensForEmittedBytes( xml.size(), the section's own rate )
    bool        isRendered = false;  // false ⇒ open_memstream failed; the caller must emit this section directly
    // The DISCLOSE sink for the section's own charge failure: it leaves isRendered false, which every caller reads —
    // it streams the section directly, and labels (or, the --for lens, omits) the est_tokens that left it out.
    enum class DisclosureWhy : std::uint8_t
    {
        BufferOpenFailed,
        BufferLostWrite,
    };
    void disclose( DisclosureWhy ) noexcept   // every reason records the same fact
    {
        isRendered = false;
        xml.clear();
        tokens = 0;
    }
};

// ── THE est_tokens FAMILY'S ONE BUFFER SEAM, and the fault switch that makes its degrade path REACHABLE ──
// The wave-1 verifier's declared coverage debt: these `open_memstream` failure paths were NEVER exercised,
// so trap #3 ("a gate arm that asserts a degrade path must FAIL, not skip, on a build that cannot observe
// alerts") was unanswered for §H7. `open_memstream` fails on ALLOCATION, not on fd exhaustion, so no
// `ulimit -n` harness comes near it — the failure has to be injected.
//
// One seam for two reasons. (1) The family's degrade CONTRACT is one contract — the section/document still
// emits complete, correct bytes; est_tokens falls back to the MODELLED number; a DISCLOSE says
// which — and a contract restated at five call sites is a contract that diverges at one of them.
// (2) A single switch then exercises the whole family, which is what test/estchargecheck.sh's degrade arm
// asserts against.
//
// THE SWITCH EXISTS ONLY ON THE NON-NDEBUG FLAVOUR — the same flavour `DISCLOSE` itself exists
// on. The hook and the observation it enables therefore appear and disappear TOGETHER: a release build has
// neither, and `isChargeBufferFaultInjected()` is `constexpr false` there, so the branch and the getenv are
// both deleted (G2/G3: zero release cost, no behaviour to diverge). Read ONCE per process, so the answer
// cannot change mid-document and determinism holds.
//
// REJECTED ALTERNATIVE (the brief asks for a hook-free route if one is cleaner): interposing
// `open_memstream` itself — macOS `__DATA,__interpose` + DYLD_INSERT_LIBRARIES, Linux LD_PRELOAD. It needs a
// per-platform shim compiled inside the gate; it fails EVERY memstream in the process, including the cache
// and sidecar paths, which confounds the very assertion that matters ("the bytes are still complete and
// correct"); and it fights the ASan runtime, which this gate must also run under. Scoping the fault to the
// est_tokens family is what keeps the assertions clean, so the in-source switch wins on honesty, not effort.
// CA4 w1fix2-verifier G4: this once read `value[0] == '1'`, so `=10`, `=1x` and `=1000000` all injected the
// fault — a prefix test where the contract is a switch. That rule now lives in ONE place, rw::faultSwitchOn
// (infra/emit.h), which every fault switch reads through, so the next one cannot get it wrong again; the
// once-per-process read is likewise rw::faultSwitchOnOnce there, whose per-tag `static` is where determinism
// needs it.
struct ChargeBufferFaultTag {};   // this switch's own faultSwitchOnOnce cache (infra/emit.h)
inline bool isChargeBufferFaultInjected() noexcept
{
    return rw::faultSwitchOnOnce<ChargeBufferFaultTag>( "RIPWIRE_FAULT_CHARGE_BUFFER" );
}

// Drop-in for `open_memstream` at every est_tokens-family measurement buffer. nullptr ⇒ the caller takes its
// own documented degrade path; this function never reports a failure it did not have.
inline std::FILE* openChargeBuffer( char** bufOut, std::size_t* sizeOut ) noexcept
{
    if( isChargeBufferFaultInjected() )
    {
        return nullptr; // ENOMEM-class, on demand, non-release only
    }
    return os::open_memstream( bufOut, sizeOut );
}

// Open a MemoryStream through openChargeBuffer: the one way an est_tokens-family measurement opens its buffer, so the
// fault switch above reaches every one of them, and no site calls the opener by hand (test/estchargecheck.sh #14g).
inline std::FILE* openChargeStream( rw::MemoryStream& stream ) noexcept
{
    return stream.openWith( []( char** bufOut, std::size_t* sizeOut ) noexcept { return openChargeBuffer( bufOut, sizeOut ); } );
}

// ── §B4b: the <ctx> WRAPPER RULE for a verb that appends a section beside serialize()'s root ─────────────
// serialize() OWNS a root element — it writes `<r …>` and it writes `</r>` — so anything a caller emits after
// it is a SECOND top-level element and the document is not XML. G4 ("output | xmllint --noout clean") is one
// of the four hard guardrails, and `--around` breached it at exit 0: `--around=buildRecall` tailed
// `…</f></r><compose>…</compose>`, xmllint said "Extra content at the end of the document", ripwire said 0.
// MEASURED 5 of 135 sampled symbols on this repo — every focus symbol whose ego-graph carries compose or
// route edges — and the pre-wave binary breaches byte-identically, so it was pre-existing, not wave damage.
//
// The other two serialize() call sites already had the answer: runDefaultMap wraps <r> plus its four appended
// sections in <ctx>…</ctx> whenever `hasExtension`, and the --for lens roots everything in ctxRootOpen().
// This is that wrapper, expressed once, for the call site that never got it.
//
// The predicate is what will ACTUALLY BE EMITTED, not what edges exist: packCompose/packRoutes write nothing
// when no edge touches the relevant node set, and a bare <ctx></ctx> around <r> would be 11 bytes of wrapper
// disclosing nothing. A section whose charge DEGRADED (isRendered=false) is re-rendered straight to the sink
// by emitChargedSection, so its byte count is unknown here — assume it emits and wrap, which is well-formed
// either way.
inline constexpr std::size_t kCtxWrapBytes = 11;   // "<ctx>" (5) + "</ctx>" (6) — charged, per trap #8

struct CtxWrap
{
    bool        isNeeded = false;
    std::size_t tokens   = 0;   // the wrapper's own charge, 0 when it is not emitted
};

inline bool sectionWillEmit( const ChargedSection& section, bool hasEdges ) noexcept
{
    return hasEdges && ( !section.isRendered || !section.xml.empty() );
}

// The whole decision — wrap or not, and what it costs — as ONE value, so the calling verb carries no boolean
// algebra and no rate arithmetic of its own.
inline CtxWrap ctxWrapFor( const ChargedSection& a, bool aHasEdges, const ChargedSection& b, bool bHasEdges ) noexcept
{
    if( !sectionWillEmit( a, aHasEdges ) && !sectionWillEmit( b, bHasEdges ) )
    {
        return {};
    }
    return { true, tokensForEmittedBytes( kCtxWrapBytes, kBytesPerTokenDefault ) };
}

template<typename RenderFn>
inline ChargedSection chargeSection( RenderFn&& render, double bytesPerToken )
{
    ChargedSection   sec;
    rw::MemoryStream stream;
    std::FILE* const mem = openChargeStream( stream );
    if( !mem )
    {
        DISCLOSE( sec, ChargedSection::DisclosureWhy::BufferOpenFailed, "chargeSection: open_memstream failed — this payload section streams uncharged" );
        return sec;
    }
    render( mem );
    const rw::MemoryStreamBytes rendered = stream.finish();
    if( !rendered.isWhole )
    {
        // the same answer as a failed open: isRendered stays false, so emitChargedSection renders the section straight
        // to the sink, whole and uncharged, instead of writing bytes a lost write left a hole in
        DISCLOSE( sec, ChargedSection::DisclosureWhy::BufferLostWrite, "chargeSection: the charge buffer did not finish whole — this payload section streams uncharged" );
        return sec;
    }
    sec.xml.assign( rendered.bytes );
    sec.tokens     = tokensForEmittedBytes( sec.xml.size(), bytesPerToken );
    sec.isRendered = true;
    return sec;
}

// The other half of the contract, and the ONLY correct way to spend a ChargedSection: write the bytes that
// were charged, or — when the charge degraded — render the section directly at the same inputs, so the
// document is complete either way. It is a named seam rather than an if/else at each site because §F1 added
// four more emission points to the one runDefaultMap already had as a local lambda, and "charged bytes if
// rendered, else re-render" copied five times is the shape that eventually gets copied WRONG (emitting the
// empty xml of a degraded section, which loses the section silently — the failure this whole item is about).
template<typename RenderFn>
inline void emitChargedSection( std::FILE* out, const ChargedSection& sec, RenderFn&& renderDirect )
{
    if( sec.isRendered )
    {
        std::fwrite( sec.xml.data(), 1, sec.xml.size(), out );
    }
    else
    {
        renderDirect();
    }
}

// estimateTokens' answer: the modelled token count AND the modelled byte total it was derived from.
// Publishing the byte total is what makes the model's language-weighted RATE reusable by a caller that
// has MEASURED bytes — and that split is deliberate, because the two halves of the model have very
// different accuracy. The per-language mix (kTokenCalib) is measured and good; the byte counting is a
// handful of fixed per-element constants that know nothing about --metrics decoration, id=, overloads=,
// bind=, prov= or the multi-root prologue, which is why the modelled byte total ran ~13% under the real
// document even on the bare map. So serialize() takes the RATE from here and the BYTES from the document
// it actually emitted.
struct TokenEstimate
{
    std::size_t tokens     = 0;   // modelled tokens for the kept symbol set
    std::size_t modelBytes = 0;   // the byte total that model priced (markup envelope + per-language content)

    // this symbol set's own language-weighted bytes/token; the mid-band default for an empty/degenerate map
    double bytesPerToken() const noexcept
    {
        return tokens > 0 ? double( modelBytes ) / double( tokens ) : kBytesPerTokenDefault;
    }
};

// The near-constant markup ENVELOPE the map always carries, in bytes: the leading schema comment +
// the <r>…</r> root + the stats preamble comment. Measured on the default (non-scip) header; the
// estimate is informational (a ceiling for --max-tokens headroom), so a few bytes of drift between
// header variants is immaterial. Content (file/symbol/edge markup + names) is added per-element below.
inline constexpr std::size_t kEnvelopeBytes = 320;

// Per-element MARKUP byte costs (default map), measured against real output:
//   <f p="…">…</f>            = 12 + path            (+9 when a builtin layer= tag is present)
//   <s t="…" n="…" …></s>     = 19 + name            (+11 for k=, +6+scope when scoped; metrics adds more)
//   <c n="…"/>                = 9  + callee-name
inline constexpr std::size_t kFileMarkupBytes   = 12;
inline constexpr std::size_t kSymMarkupBytes    = 19 + 11;   // base tags + the default k="0.XXXX" attr
inline constexpr std::size_t kEdgeMarkupBytes   = 9;

// ── T3: fill-aware auto-ordering ────────────────────────────────────────────────────────────────────
// MEASURED (Anthropic): query/actionable content at the END of a long input = up to +30%. §2f/§2g
// refine WHEN it matters: the U-curve (primacy+recency both fine) holds while the window is <50%
// full; beyond ~50% fill, recency dominates monotonically, so --most-important-last is the right
// default ONLY for large outputs — for a small map, order is free (no measured effect either way),
// so we do NOT disturb it (golden-neutral). kNominalWindowTokens follows the smaller point measured
// in §2a's dose-response study (32K, LongCodeBench); the fill threshold is half of it.
//
// NOT SHIPPED (T7 §2g, measured-and-declined): bimodal emission (rank #1 top + #2 bottom) is a free
// reorder but --eval structurally cannot score it (ranking-recovery is order-invariant) — it needs an
// LLM-in-the-loop harness ripwire deliberately avoids, so it stays a documented open question, not a
// T3 dependency. Markdown-KV/table sub-encoding was also measured (T7): a per-symbol Markdown-KV
// block is +17% tokens (never amortizes); a Markdown TABLE only wins at >=4 rows on a tabular slice
// (~7% on a whole --metrics map) — marginal with format-contract risk, evaluated and DEFERRED, not
// built here.
inline constexpr std::size_t kNominalWindowTokens  = 32000;                       // §2a's smaller measured dose-response point
inline constexpr std::size_t kFillOrderThreshold   = kNominalWindowTokens / 2;    // ~16000: the measured "recency dominates" crossover

// Extracted T1 byte-model (was inline in serialize()) so the auto-order decision (T3) and the actual
// emission use the IDENTICAL estimate — one implementation, no drift between "decided" and "reported".
// Pure function of the kept symbol set; independent of emit ORDER (bytes are the same regardless of
// which end a symbol lands on), so it is safe to call BEFORE the ordering decision it feeds.
//
// §H7: this model is now the RATE SOURCE and the fill-order oracle, no longer the reported est_tokens.
// The T3 auto-order decision has to be made before a byte of the map exists (the decision picks the emit
// ORDER, so it cannot wait for the emitted bytes), which is precisely what a pure function of the symbol
// set is for; the REPORTED size describes the finished document and is measured. Both are documented at
// their use sites in serialize().
// The sc= presence rule, declared here and defined beside writeScopeAttr below: the byte MODEL must charge a
// scope attribute on exactly the rows the emitter prints one on, so it asks the same question the emitters do
// rather than re-deriving it — that re-derivation is how the model came to charge a shape the row stopped
// printing (PR #215 review).
inline bool hasScopeAttr( const Symbol& s ) noexcept;

inline TokenEstimate estimateTokens( const IngestResult& ing, const std::vector<NodeId>& order, std::size_t keep,
                                     const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets )
{
    std::size_t                      markupBytes = kEnvelopeBytes;
    // indexed by Lang, through Unknown: every later language clamps into Unknown's bucket (model.h's Lang note). The extent
    // is spelled from the enumerator rather than as a literal 13, so the bound and the clamp below name the same value.
    double                           contentBytesByLang[ std::size_t( Lang::Unknown ) + 1 ] = { 0 };
    static_assert( int( Lang::Unknown ) == 12, "contentBytesByLang sized for the 13-value Lang enum" );
    std::vector<char>                seen( ing.files.size(), 0 );
    for( std::size_t k = 0; k < keep; ++k )
    {
        const NodeId        id = order[k];
        const Symbol&       s  = ing.symbols[id];
        const std::uint32_t f  = s.fileId;
        const int           li = s.lang < Lang::Unknown ? int( s.lang ) : int( Lang::Unknown );
        if( !seen[f] )
        {
            seen[f] = 1;
            markupBytes += kFileMarkupBytes;
            contentBytesByLang[ li ] += double( rootRelPath( ing, f ).size() );   // the file PATH is content, at this file's language — as p= PRINTS it,
                                                                              // root-relative (#228: charging the typed root flipped the fill order)
        }
        markupBytes += kSymMarkupBytes;
        contentBytesByLang[ li ] += double( s.name.size() );
        if( hasScopeAttr( s ) )
        {
            // ROW 6, AND THE MODEL FOLLOWED IT LAST (PR #215 review, CodeRabbit 5191303552). The row used to
            // print id="PATH::SCOPE::NAME", and this charged exactly that: the file path, the scope, the name
            // and the two "::" separators. The row prints ` sc="SCOPE"` now — the path once per <f p=> (charged
            // above, at `seen[f]`) and the name once on the row (charged just above) — so the path and the name
            // were being billed a SECOND time on every scoped symbol. Over-charging is not the safe direction:
            // mapEstTokens is what `--token-budget` withholds a map on (main.cpp, `withheld_est_tokens=`), what
            // the open_memstream degrade path reports as est_tokens=, and what the T3 fill-order auto-flip
            // compares against kFillOrderThreshold — so an inflated model withholds maps that fit and flips an
            // order that should not have flipped. Charged at what the row prints: 6 B of markup for ` sc=""`
            // and the scope segment as content, nothing else.
            markupBytes += 6;
            contentBytesByLang[ li ] += double( s.scope.size() );
        }
        for( std::uint32_t e = outOff[id]; e < outOff[id + 1]; ++e )
        {
            markupBytes += kEdgeMarkupBytes;
            contentBytesByLang[ li ] += double( ing.symbols[ outTargets[e] ].name.size() );
        }
    }

    // Weighted token estimate: envelope+markup at the mid-band rate, each language's content at its own
    // measured B/tok. Rounds to nearest (0.5 up) so the reported number never systematically under-reads.
    double estTokensF   = double( markupBytes ) / kBytesPerTokenDefault;
    double modelBytesF  = double( markupBytes );
    for( int l = 0; l <= int( Lang::Unknown ); ++l )
    {
        if( contentBytesByLang[ l ] > 0.0 )
        {
            estTokensF  += contentBytesByLang[ l ] / bytesPerTokenFor( Lang( l ) );
            modelBytesF += contentBytesByLang[ l ];
        }
    }
    return TokenEstimate{ std::size_t( estTokensF + 0.5 ), std::size_t( modelBytesF + 0.5 ) };
}

// §P6.3: const/non-const overloads (svector.h's buf()/buf() const, begin()/begin() const, end()/end()
// const) canonicalize to the SAME id= — canonicalId() is path::scope::name, it has no notion of signature
// or const-qualification — so a per-file bucket built straight from `order` carries one row per NodeId and
// two rows print byte-identical name/id/rank, telling a reader nothing extra. collapseOverloadRows()
// pre-filters a bucket down to one representative NodeId per (kind,id) BEFORE serialize()'s print loop
// ever sees it, so that loop keeps iterating a plain vector with NO added branch — every decision this
// collapse needs (first-occurrence tracking, counting) lives here instead of inflating the cognitive
// complexity of the already-large function that loop lives in.
struct OverloadRows
{
    std::vector<NodeId>        id;          // one representative NodeId per printed row, original order
    std::vector<std::uint32_t> overloads;    // parallel: 1 = no collision, N>1 = N rows collapsed into this one
    std::vector<std::uint8_t>  split;       // parallel, --metrics only: 1 = one DEFINITION of a same-name group, row carries l=
};

inline OverloadRows collapseOverloadRows( const IngestResult& ing, const std::vector<NodeId>& bucket )
{
    OverloadRows out;
    rw::HashMap<std::string, std::size_t> rowOf;   // (kind,id) key -> index into out.id/out.overloads
    for( NodeId nodeId : bucket )
    {
        const Symbol&     s   = ing.symbols[nodeId];
        const std::string key = std::string( symTag( s.kind ) ) + '\x1f' + canonicalId( ing.files[ s.fileId ], s.scope, s.name );
        const auto         it  = rowOf.find( key );
        if( it == rowOf.end() ) { rowOf[key] = out.id.size();  out.id.push_back( nodeId );  out.overloads.push_back( 1 ); }
        else
        {
            ++out.overloads[ it->second ];
            // Deterministic representative choice, independent of traversal order: --most-important-last
            // / T3 auto-flip walk this SAME bucket reversed, and if the min-id NodeId weren't pinned here
            // the "first occurrence" would flip between the two overloads — printing a very-slightly
            // different k= (each overload NodeId carries its own independently-computed PageRank) and
            // breaking the set-equality a reader (and fillordercheck's #9) expects between two orderings
            // of the identical symbol set. The lower NodeId always wins, so content is order-invariant.
            if( nodeId < out.id[it->second] )
            {
                out.id[it->second] = nodeId;
            }
        }
    }
    out.split.assign( out.id.size(), 0 );
    return out;
}

// A declaration with no body (a C/C++ prototype, an abstract or interface method): its signature end IS its end —
// the same test callhierarchy.h (bodylessDefs), readability.h and quality.h apply.
inline bool isBodylessDecl( const Symbol& s ) noexcept
{
    return s.endByte <= s.sigEndByte;
}

// --metrics: ONE ROW PER DEFINITION (M1 pilot finding P11). collapseOverloadRows() folds every same (kind,id) group
// into one row and prints ONE member's cx/ccx/loc — so a Java/C++/C# overload set hid all but one body's metrics and a
// consumer joining by function lost the rest. Under --metrics a group with 2+ BODIED members instead prints one row per
// body, each with l= (its start line, the only field that tells the rows apart); the group's bodyless declarations add
// no row and fold into overloads= of its lowest-NodeId body, so rows+sum(overloads-1)=shown still holds. A group with at
// most one body keeps the collapse, except that its representative is that body (a prototype+definition pair used to
// print the prototype's loc/cx). Groups with one member — every row of overload-free code — are untouched byte for byte.
struct DefGroupStat
{
    std::uint32_t members = 0;
    std::uint32_t bodied  = 0;
    NodeId        anchor  = kNoNode;   // lowest-NodeId bodied member (the row bodyless decls fold into)
};

// Pass 1 of perDefinitionRows: each bucket member's (kind,id) group, and per group its member/body counts and anchor.
inline void tallyDefGroups( const IngestResult& ing, const std::vector<NodeId>& bucket,
                            std::vector<DefGroupStat>& groups, std::vector<std::size_t>& memberGroup )
{
    rw::HashMap<std::string, std::size_t> groupOf;
    memberGroup.reserve( bucket.size() );
    for( NodeId nodeId : bucket )
    {
        const Symbol&     s   = ing.symbols[nodeId];
        const std::string key = std::string( symTag( s.kind ) ) + '\x1f' + canonicalId( ing.files[ s.fileId ], s.scope, s.name );
        const auto [it, fresh] = groupOf.try_emplace( key, groups.size() );
        if( fresh ) { groups.emplace_back(); }
        DefGroupStat& g = groups[ it->second ];
        ++g.members;
        if( !isBodylessDecl( s ) )
        {
            ++g.bodied;
            g.anchor = std::min( g.anchor, nodeId );
        }
        memberGroup.push_back( it->second );
    }
}

inline OverloadRows perDefinitionRows( const IngestResult& ing, const std::vector<NodeId>& bucket )
{
    std::vector<DefGroupStat> groups;
    std::vector<std::size_t>  memberGroup;
    tallyDefGroups( ing, bucket, groups, memberGroup );
    OverloadRows                    out;
    std::vector<std::size_t>        rowOfGroup( groups.size(), SIZE_MAX );
    for( std::size_t i = 0; i < bucket.size(); ++i )
    {
        const NodeId        nodeId = bucket[i];
        const DefGroupStat& g      = groups[ memberGroup[i] ];
        const bool          body   = !isBodylessDecl( ing.symbols[nodeId] );
        if( g.bodied >= 2 )
        {
            if( body )
            {
                out.id.push_back( nodeId );
                out.overloads.push_back( nodeId == g.anchor ? 1 + ( g.members - g.bodied ) : 1 );
                out.split.push_back( 1 );
            }
            continue;
        }
        std::size_t& row = rowOfGroup[ memberGroup[i] ];
        if( row == SIZE_MAX )
        {
            row = out.id.size();
            out.id.push_back( g.bodied == 1 ? g.anchor : nodeId );
            out.overloads.push_back( 0 );
            out.split.push_back( 0 );
        }
        ++out.overloads[row];
        if( g.bodied == 0 && nodeId < out.id[row] )   // same order-invariant min-id pin collapseOverloadRows uses
        {
            out.id[row] = nodeId;
        }
    }
    std::uint64_t counted = 0;
    for( std::uint32_t n : out.overloads ) { counted += n; }
    ENSURES( counted == bucket.size(), "perDefinitionRows: rows+sum(overloads-1) must equal the bucket's definition count" );
    return out;
}

inline OverloadRows overloadRowsFor( const IngestResult& ing, const std::vector<NodeId>& bucket, bool metrics )
{
    return metrics ? perDefinitionRows( ing, bucket ) : collapseOverloadRows( ing, bucket );
}

// " l=\"N\"" on a --metrics row split out of a same-name group (OverloadRows::split); empty otherwise, so rows of
// overload-free code stay byte-identical.
inline std::string splitLineAttr( const OverloadRows& rows, std::size_t i, const Symbol& s )
{
    return rows.split[i] ? " l=\"" + std::to_string( s.line ) + "\"" : std::string();
}

inline std::string splitLineJson( const OverloadRows& rows, std::size_t i, const Symbol& s )
{
    return rows.split[i] ? ",\"l\":" + std::to_string( s.line ) : std::string();
}

// the shared "n > floor ? PREFIX+n+SUFFIX : empty" idiom behind every economy-of-attributes disclosure in
// this tool (a count shown only when it says something the default value doesn't already imply) — one
// primitive so a second dialect needing the same shape (e.g. packtask.h's JSON callers[].shared, the twin
// of its own XML attribute) composes it instead of re-deriving an equivalent ternary.
inline std::string countFieldIfAbove( std::uint32_t n, std::uint32_t floor, std::string_view prefix, std::string_view suffix = {} )
{
    return n > floor ? std::string( prefix ) + std::to_string( n ) + std::string( suffix ) : std::string();
}

// Row 6 (2026-09-12): the SHORT id on a symbol row — ` sc="<scope>"`, the one segment of the canonical
// `path::scope::name` that neither the row's own p= nor its enclosing <f p=> already carries. Absent when the
// symbol has no enclosing scope, which is exactly the case where the canonical id degrades to the bare name
// (resolve.h canonicalId) and the old id= was skipped too — so the SET of rows carrying an identity attribute
// is unchanged, only its spelling shrinks. The legend spells the composition (id = p::sc::n) and every
// selector keeps accepting the composed form: test/scroundtripcheck.sh. ONE writer for the map <s> row and
// the signature <d> row, so the two can never drift on when sc= appears.
// THE PRESENCE RULE ITSELF, in one place. Four emitters spell sc= — this writer (the map <s> row), sigRowHead's
// string form (the signature <d> row) and the two JSON twins — and each of them re-derived `!s.scope.empty()`.
// A presence rule open-coded at four sites has three chances to be changed in two, and the legend clause that
// DEFINES sc= is now gated on the same question (verbs_for.h, both dialects), which makes it five. One predicate.
inline bool hasScopeAttr( const Symbol& s ) noexcept
{
    return !s.scope.empty();
}

template <typename W>
inline void writeScopeAttr( W& w, const Symbol& s, std::vector<char>& esc )
{
    if( hasScopeAttr( s ) )
    {
        w.write( " sc=\"" );  w.write( escapeXml( s.scope, esc ) );  w.write( "\"" );
    }
}

// " overloads=\"N\"" when N>1 rows collapsed into this one; empty (writes nothing) in the overwhelming
// common case (every id unique) — the golden map stays byte-identical wherever no collision exists.
inline std::string overloadsAttr( std::uint32_t n )
{
    return countFieldIfAbove( n, 1, " overloads=\"", "\"" );
}

// ── how THIS map was produced: the three OPTIONAL annotations, as one value ──────────────────────────
// Each is a fact about the RUN rather than about the corpus, each is absent on the default path, and each
// used to arrive as its own trailing defaulted pointer — the signature had reached 24 positional arguments
// and a 25th would have been indistinguishable from the 24th at the call site. Defaulted ⇒ every field
// null ⇒ `<r>` stays exactly `<r>`, zero token cost, byte-identical golden map, and — the house rule this
// exists to protect — NO git subprocess is ever added to the bare default path.
// H2H-Graft F3 (2026-09-07): the map's <recent> rows are gitmine.h's RecentFile — the file-level "what changed
// recently" answer that rank_by=churn-decay computes and, until now, threw away behind a 200-symbol map.
// Head-to-head vs Graft on rocksdb, the six "what changed recently in <dir>" questions: the verb emitted 35 KB
// of symbols on every one and a random path list at the same budget named more of the gold. A file with the
// newest decayed weight is the answer's natural grain; the symbol map stays, this rides in front of it.
// The DISCLOSE sink for the map's own est_tokens measurement. When a charge buffer fails, the map keeps printing the
// MODELLED number (the pre-§H7 estimate — no worse than before, never a fabricated one) and says so: est_measured="0"
// on the root (and est_measured=0 in the header comment, "est_measured":false in JSON), defined in the same document.
// The model prices neither decoration nor payload, so the number is typically BELOW the emitted size.
struct MapEstimate
{
    enum class DisclosureWhy : std::uint8_t
    {
        ChargeBufferFailed,    // the map's own children/rows buffer did not open or did not finish whole
        HeaderProbeFailed,     // JSON: the header size probe failed; the header is charged at the modelled envelope
        PayloadUncharged,      // an appended payload section streamed uncharged (its chargeSection degraded)
    };
    bool isModelled = false;
    void disclose( DisclosureWhy ) noexcept   // every reason records the same fact
    {
        isModelled = true;
    }
};

// est_measured= is defined only in a document that carries it.
inline constexpr const char* kEstModelledLegend =
    "<!-- est_measured=0: a charge buffer failed, so est_tokens is the MODELLED estimate, not the emitted bytes (typically BELOW the "
    "document's real size); a token-budget verdict on this run rests on that model -->";

struct MapAnnotations
{
    // NOTE — the three fields below are initialized POSITIONALLY at the call site (main.cpp's mapAnn), so any
    // new annotation goes at the END of this struct, never in front of them.
    const std::size_t* changedCount = nullptr;   // D6: --map-diff's teleport-seed file count → `changed=N` in the
                                                 // header comment. Non-null even at 0 (a clean tree), so a caller can tell a
                                                 // clean-tree map-diff — teleport degrades to uniform, i.e. byte-identical to
                                                 // the default map — from a real diff without shelling out to git itself.
    const std::string* atStamp      = nullptr;   // r26-stamp Task A: gitstamp::stampAt → ` at="<sha>[+dirty]"` on `<r>`, for the
                                                 // maps whose caller ALREADY ran git (--map-diff's diff, --rank-by=churn's mining).
    const std::string* churnWindow  = nullptr;   // §A9.6: --rank-by=churn's effective window label ("18mo", or the --since value
                                                 // when it resolved) → ` rank_by="churn" window="…"`, so a ranking mined entirely
                                                 // from git history is not byte-shaped like a PageRank map.
    // P0-4: WHICH churn ranker filled churnWindow. Defaulted to "churn" so every pre-existing caller keeps
    // its exact bytes; --rank-by=churn-decay passes "churn-decay". A separate field rather than reusing
    // rankByLabel because the serializer's `else if` states an exclusivity the caller guarantees — a
    // windowed ranker and a windowless one must never both stamp rank_by=.
    const char*        churnRankLabel = "churn";

    // §B13.4: `--max-tokens=N` fits the map against a BYTE ceiling — N x kMinBytesPerToken x kBudgetHeadroom —
    // while the map REPORTS est_tokens in the language-weighted currency, so a caller who asked for 1500
    // received a document reporting 1216 (81% of the budget) with the shortfall disclosed NOWHERE, and a
    // --help that invites composing --max-tokens with --token-budget as if the two Ns were the same unit.
    // Both numbers now travel with the map they shaped. Null for every caller that did not pass
    // --max-tokens ⇒ zero token cost, byte-identical default map.
    //
    // §F5 (CA4 wave-1 verifier): isOverCeiling is the label that keeps the cap a cap. The DISCLOSURE this item
    // added costs 185-312 B, and at small N the map's fixed floor (envelope + legend + this clause + these two
    // attributes) exceeds ceilingBytes with ZERO symbols of content — MEASURED at N=400: ceiling 849 B, emitted
    // 975 B, 15% over, rc=0, stderr empty, the 849 stated inside the 975-byte document. Three more members of
    // the same class ride in the same way, all of them "the probe priced a shape the emission did not build":
    // --map-diff's changed=/at= (+31 B), --rank-by=churn's rank_by=/window= plus kChurnRankLegend (+~200 B) and
    // the T3 auto-flip's longer order= spelling (+11 B). The fit is now priced with the SAME MapAnnotations and
    // the same autoOrder the emission uses (main.cpp), and where the floor still cannot fit, the map SAYS so
    // rather than overshooting in silence — the over_ceiling treatment --for/--pack-task/--recall already have.
    // Monotone by construction: the label only ADDS bytes, and a document already past the ceiling cannot come
    // back under by growing, so there is no oscillation to iterate out.
    struct MaxTokensFit
    {
        std::size_t askedTokens   = 0;
        std::size_t ceilingBytes  = 0;
        bool        isOverCeiling = false;   // ⇒ ` over_ceiling="1"`; absent means the cap was honoured (measured, not assumed)
        // A fit probe could not MEASURE the map (its buffer failed to open or lost a write): the cap is unverified, so
        // over_ceiling=1 rides fail-closed beside fit_unmeasured=1 — "absent = cap held" would otherwise be a claim no
        // measurement backs. This struct is the DISCLOSE sink for both probes in main.cpp's runDefaultMap.
        bool        isUnmeasured  = false;
        enum class DisclosureWhy : std::uint8_t
        {
            ProbeUnmeasured,
        };
        void disclose( DisclosureWhy ) noexcept   // every reason records the same fact
        {
            isUnmeasured = true;
        }
    };
    const MaxTokensFit* maxTokensFit = nullptr;

    // §B2.1 (CA4): the SAME defect §B1.2 fixed for churn, on the three rankers nobody swept in with it.
    // --rank-by=authority / hub / rrf emitted a header keyset-identical to pagerank's in BOTH dialects while
    // k= underneath meant something else entirely — MEASURED on src/, top row: pagerank 0.0957, authority
    // 0.8254, hub 0.1679, rrf 0.0338, four different quantities under one attribute name and no tell. Churn
    // could not use this field because its stamp also carries a window; these three have no window, so the
    // annotation is the bare ranker LABEL and `churnWindow` stays the churn-only path. Static storage
    // (kRankByLabel below) ⇒ safe to hold as a bare pointer, same rule as `marker`.
    const char* rankByLabel = nullptr;

    // W2-F: what the PageRank power iteration behind this map DID → ` pr_iters="N"` and, only on the
    // truncating exit, ` pr_converged="0"` (src/prconverge.h owns both dialect spellings and the legend).
    // Held BY VALUE, unlike every pointer above, because it is a POD with a meaningful default:
    // `isPageRank == false` renders as the empty string, so a caller that ran no power iteration (a lexical
    // query score, a HITS hub/authority map) keeps a byte-identical header by doing nothing. A pointer would
    // make "no PageRank ran" and "the caller forgot to pass it" the same null — the silence this removes.
    RankDisclosure prDisclosure{};

    // M20 (capture-audit 2026-09-04, lens 6 F12, lens 2 L8) — the SEED disclosure, for a map a SEEDED verb
    // produced. `--around=SYM` renders through this same serializer and came out under the PLAIN map root,
    // `<r root="." est_tokens="10788">`: the seed was recoverable only by spotting the k="1.0000" row, and
    // the two BOUNDS that decide what the neighbourhood even contains — --around-depth (default 2) and
    // --around-fanout (default 32) — were not recoverable at all, from the output or from --help. A reader
    // handed 189 rows could not tell a 1-hop from a 3-hop answer. defs= is the same single-pick disclosure
    // --callers/--uses/--impact/--path already carry: resolveFocus takes ONE definition (graph.h states which), so a name
    // with several says so on the root instead of silently answering about one of them.
    // Held by value with a default that renders NOTHING (empty `of`), so every unseeded map is byte-identical.
    struct SeedDisclosure
    {
        std::string of;             // the RESOLVED seed name (of= — the family's "what this is about" attribute)
        int         depth  = 0;     // of the ego walk (depth=)
        int         fanout = 0;     // per-hop neighbour cap (fanout=)
        std::size_t defs   = 0;     // definitions the seed NAME has; >1 means a pick was made
        // harvest B card C2: the bound that BIT, not only the bound that was SET. Stating depth=/fanout= made
        // the boundary readable; it did not tell the reader whether either one CUT — and "fanout=32" alone
        // cannot distinguish a ceiling that never bound from a knife. Both render ONLY when non-zero, so a
        // neighbourhood the bounds did not clip is byte-identical to before (presence has to mean something).
        std::uint32_t fanoutCut      = 0;       // symbols the fanout cap dropped that are absent from the whole answer (exact)
        bool          depthTruncated = false;   // ≥1 symbol one hop past the last emitted hop is absent
        // Task D4: the language the seed answer ANCHORED to, and where that language came from. Null pair on every
        // map and every un-anchored seed (byte-free); arms A1/A6 pin the row, (28)/A5 pin the fallback sentence.
        const char*   reflang        = nullptr;   // langTag of the anchor (a static string — never freed, never escaped)
        const char*   reflangOrigin  = nullptr;   // anchorOriginName: explicit / context / corpus
        // The adopted rule (#440) has a disclosure half: an anchor that DECIDED NOTHING says nothing — a corpus
        // majority that never moved a row renders neither attribute above. When its tie-break DID move a row,
        // the reader deserves the disagree-here step: the pasteable --defs=NAME listing every definition the
        // name has and the spellings that pick one. Emits ONLY beside a disclosed corpus tie (presence means).
        std::string   nextDefs;                   // the seed name to quote in next="--defs=NAME"; empty ⇒ absent
        // H1: the decl→def residue of a file:name seed — same-named definitions the selector found and could not tie to the
        // file it named, so the walk never started from them. unproven_defs= beside defs= and its clause in the legend,
        // both absent at zero (graphlegend.h unprovenDefsAttrXml / unprovenDefsVerbComment).
        std::size_t   unprovenDefs   = 0;
    };
    // F3 (H2H-Graft): rank_by=churn-decay's file-level <recent> rows; null/empty ⇒ absent, byte-free. Positional
    // slots 8 and 9 at main.cpp's mapAnn (seed below is filled by assignment, never positionally).
    const std::vector<RecentFile>* recent   = nullptr;
    std::size_t                    recentOf = 0;
    // WAS HISTORY MINED, as a fact and not as a reading of the rows (CodeRabbit, review 5195637558). The block
    // used to ride on `!recent->empty() || recentMergeBombsSkipped > 0`, which cannot tell a window that read
    // no commit from one whose commits touched no indexed file: the first has no answer, the second answers
    // n="0". main.cpp fills this from DecayedChurnMined::anyHistory. Filled by assignment, like seed.
    bool                           recentMinedHistory = false;
    SeedDisclosure seed{};
    // merge_bombs_skipped= on <recent> (2026-09-12): commits in the mined window the >kChurnMergeBombMaxFiles rule
    // skipped, uncounted. Filled by assignment (after the positional slots), always emitted with the block.
    std::uint32_t                  recentMergeBombsSkipped = 0;
    // C1-b (2026-09-12): in=DIR. scopedRecent != nullptr ⇒ a SECOND <recent scope=> block follows the global one (even with
    // zero rows: of="0" is "none found"); stubSymbols ⇒ the <f> groups collapse to <symbols total= shown="0" next=/>. Views
    // point into main.cpp runDefaultMap locals that outlive every serialize() call. Filled by assignment, like seed.
    const std::vector<RecentFile>* scopedRecent   = nullptr;
    std::string_view               scopeDir;            // DIR as typed, trailing '/' stripped — the scope= value
    std::size_t                    scopedRecentOf = 0;  // DIR's files any counted commit touched — the block's of=
    std::size_t                    scopedOffset   = 0;  // the row this page starts at — the window's offset
    int                            scopedLimit    = 0;  // the run's own --limit (0 = none), for the paging half's limit=
    std::string_view               scopedNext;          // the next page's invocation; empty ⇒ no next page fits or exists
    bool                           stubSymbols    = false;
    std::string_view               stubNext;            // the same run without in= — the map the stub stands for

    // An appended payload section the caller could not charge (its chargeSection degraded): the map's est_tokens then
    // leaves those bytes out, so serialize labels it est_measured="0". Set by the caller's DISCLOSE, never guessed.
    bool payloadUncharged = false;

    // L3 follow-up (CodeRabbit 4053600616): the .ripwire_notes read that fed this map's NoteIndex left something
    // out (a skipped line, or the sidecar refused) — notes::NoteIndex::degraded, read BEFORE the caller nulls its
    // pointer for emptiness (main.cpp), so a fully-degraded read still reaches this root. Absent on a clean read,
    // the L3 inertness contract's only permitted exception. Filled by assignment, like the trailing fields above.
    bool notesDegraded = false;

    // The map scope (main.cpp's plain map, MCP analyze on a clean working set, MCP rank_by=pagerank): pick the kept rows
    // code-first (codeFirstKeep below) and disclose the Sections that pick swapped out — data_sections_cut="N" plus the
    // next= that pages them. Every other map keeps the plain rank-order cut, and a map-scope map whose cut swapped
    // nothing carries neither attribute (byte-identical). Filled by assignment, like the trailing fields above.
    bool codeFirstRows = false;
    // FE-B: the compact posture strips the map's via="name" comment (compactlegend.h, the via/x rows restate it), so the
    // map does not write it at all — and the --max-tokens fit, which measures this render, prices the delivered bytes.
    bool               viaLegendStripped = false;
    // D7 MAP-INVENTORY (mapinventory.h): the map scope's inventory tier — <inv> after the ranked rows, naming or counting
    // every indexed file they did not show, plus the program entries. Set where codeFirstRows is (the plain CLI map, MCP
    // analyze on a clean working set, MCP rank_by=pagerank) except under --max-tokens (mapInventoryWanted). Filled by
    // assignment, like the trailing fields above.
    bool               inventoryTier = false;
    // --around only: its map states declined=N without the builtin-method gate and standard-member breakdown clauses. --around
    // predates both counters and passed their defaulted 0 positionally (cb044ec94). serialize() now reads them from the Graph,
    // so this keeps --around byte-identical. Every other map, including the inert-quote clause on this one, states the full
    // breakdown. Filled by assignment, like the trailing fields above.
    bool               declineBreakdownUnstated = false;
};

// ── the code-first row pick: data_sections_cut= / next= (docs/EVALS.md "Map data Sections never crowd code out of the
// default map") ─────────────────────────────────────────────────────────────────────────────────────────────────────────
// A data Section (a markdown heading, a YAML/JSON key, a schema column) with no call edge is ranked by its teleport share
// alone, and priorwt's x1.7 specific-name boost fires on data names, so a data file of a few hundred keys outranked called
// code and pushed it out of the top-K the map emits (#339's schema columns: 196 of 200 rows). The rank vector stays as it
// is; the map's ROW PICK changes: while the rank-ordered top-K keeps a Section and leaves a non-Section row out, the
// lowest-ranked kept Section is swapped for the highest-ranked excluded non-Section row. Survivors keep rank order. So
// a Section is shown only when every non-Section row is, and a map whose top-K cut no non-Section row is unchanged.
// The swapped Sections are disclosed: N = the swaps, and next= is the kind(all,sec) graph-query past the M Sections still
// shown, K rows a page. That listing orders Sections by the same rank, so its first N rows are exactly the swapped ones.
struct DataSectionsCut
{
    std::size_t cut   = 0;   // N: Sections swapped out of the top-K for lower-ranked code rows
    std::size_t shown = 0;   // M: Section definitions still among the kept rows
    std::size_t topK  = 0;   // K: the rows this map keeps (its effective top-k)
};
// `order` is the full (rank desc, id asc) order; its first `keep` entries are rewritten to the code-first pick (rank order
// among the survivors) and the rest to the remaining ids in rank order. Returns the disclosure counts.
inline DataSectionsCut codeFirstKeep( const IngestResult& ing, std::vector<NodeId>& order, std::size_t keep )
{
    EXPECTS( keep <= order.size(), "the kept prefix lies inside the order" );
    const auto isSection = [ & ]( NodeId id ) { return id < ing.symbols.size() && ing.symbols[ id ].kind == SymKind::Section; };
    std::vector<std::size_t> keptSections;      // positions in `order`, rank order
    std::vector<std::size_t> excludedCode;      // positions in `order`, rank order
    for( std::size_t pos = 0; pos < order.size(); ++pos )
    {
        if( pos < keep && isSection( order[ pos ] ) )
        {
            keptSections.push_back( pos );
        }
        else if( pos >= keep && !isSection( order[ pos ] ) )
        {
            excludedCode.push_back( pos );
        }
    }
    DataSectionsCut c;
    c.cut   = std::min( keptSections.size(), excludedCode.size() );
    c.shown = keptSections.size() - c.cut;
    c.topK  = keep;
    if( c.cut == 0 )
    {
        return c;   // nothing crowded: the rank-order cut stands, byte-identical
    }
    std::vector<char> isKept( order.size(), 0 );
    for( std::size_t pos = 0; pos < keep; ++pos )
    {
        isKept[ pos ] = 1;
    }
    for( std::size_t s = 0; s < c.cut; ++s )
    {
        isKept[ keptSections[ keptSections.size() - 1 - s ] ] = 0;   // the lowest-ranked kept Sections leave
        isKept[ excludedCode[ s ] ]                         = 1;   // the highest-ranked excluded code rows come in
    }
    // the kept positions first, then the rest, each group in rank order (a stable partition of the positions)
    std::vector<std::size_t> positions( order.size() );
    std::iota( positions.begin(), positions.end(), std::size_t( 0 ) );
    std::stable_partition( positions.begin(), positions.end(), [ & ]( std::size_t pos ) { return isKept[ pos ] != 0; } );
    std::vector<NodeId> picked( order.size() );
    std::transform( positions.begin(), positions.end(), picked.begin(), [ & ]( std::size_t pos ) { return order[ pos ]; } );
    order = std::move( picked );
    return c;
}

// ── MAP-STEM (lane peer-s; mechanism learned from graphify's report communities, Apache-2.0, no code taken) ─────────────────
// A file row of the map lists the file's kept rows in rank order, so a file named for a type (starlette's formparsers.py:
// FormParser, MultiPartParser) could show only its exception and data classes, which outrank the type the file is named for.
// The map scope now reserves one row per shown file for its STEM-NAMESAKE type when the rank cut left it out: a class, struct
// or interface defined in that file with the most name subtokens (3+ bytes, lowercased) found inside the file's lowercased stem
// (`formparsers` holds `form` and `parser`: FormParser 2, MultiPartParser 1); ties go to the larger definition, then the earlier line.
// TIGHT (lane map-stem-tight; the loose rule cost +16.9 KB over 14 maps for one needed row): only a COMPLETE namesake is a candidate,
// at least 2 subtokens and EVERY one of the name's 3+ byte subtokens inside the stem (FormParser in formparsers.py; not
// BaseHTTPMiddleware in base.py, not WidgetRegistryStore in widgetstore.py). The filter is applied per candidate, so an incomplete
// class never shadows a complete one. RIPWIRE_NO_MAP_STEM_TIGHT (any value) restores the loose rule. It is ADDED
// after the file's kept rows (no kept row is dropped), marked stem="1", and counted in the root's shown=. A file whose kept
// rows already hold a COMPLETE namesake with as many shared subtokens gets none (a kept FormParserError does not hold off FormParser), and so does a test file (layer="test"). UNDER --max-tokens none is
// printed (a stem row is extra bytes: it would displace ranked rows from the budgeted cut) and the root says how many it left out, stem_cut=N.
// RIPWIRE_NO_MAP_STEM (any value) turns it off.
namespace map_stem_detail
{
// The tight rule (lane map-stem-tight): a stem row must be a COMPLETE namesake, at least kMapStemMinShared subtokens and every one of them in the stem.
inline constexpr std::size_t kMapStemMinShared = 2;
struct StemShare
{
    std::size_t shared = 0;   // the >= 3-byte subtokens of the name found inside the stem
    std::size_t total  = 0;   // all the name's >= 3-byte subtokens
    [[nodiscard]] bool complete() const noexcept { return shared >= kMapStemMinShared && shared == total; }
};
// How many of a type name's subtokens (rw::subtokens: the lexical rule, lowercased; the >= 3-byte ones, since a shorter one such
// as `id` or `io` matches inside too many stems) occur inside the lowercased file stem: a stem is written run together as often
// as not (`formparsers` holds `form` and `parser` of FormParser; `body_limit` holds `body` and `limit`).
inline StemShare stemShare( std::string_view stemLower, std::string_view name, std::vector<std::string>& scratch )
{
    scratch.clear();
    subtokens( name, scratch );
    StemShare r;
    for( const std::string& t : scratch )
    {
        if( t.size() >= 3 )
        {
            ++r.total;
            r.shared += stemLower.find( t ) != std::string_view::npos ? 1 : 0;
        }
    }
    return r;
}
// Does a KEPT class already stand for the file's namesake? Loose: it shares as many subtokens as the pick. Tight: it must also be a
// COMPLETE namesake itself, so a kept FormParserError (form+parser of form+parser+error) does not hold off the complete FormParser.
inline bool holdsStemSlot( const StemShare& kept, std::size_t pickShared, bool tight ) noexcept
{
    return kept.shared >= pickShared && ( !tight || kept.complete() );
}
inline std::string_view fileStem( std::string_view path ) noexcept
{
    if( const std::size_t slash = path.find_last_of( "/\\" ); slash != std::string_view::npos )
    {
        path.remove_prefix( slash + 1 );
    }
    if( const std::size_t dot = path.find( '.' ); dot != std::string_view::npos && dot > 0 )
    {
        path = path.substr( 0, dot );
    }
    return path;
}
}   // namespace map_stem_detail

// The XML legend clause for stem_cut=, charged only to a --max-tokens map that carries it. No double hyphen inside a comment (G4).
inline constexpr std::string_view kMapStemCutLegend =
    "<!-- stem_cut=N: N file-name rows (stem=1) left out to fit max_tokens -->";

// The XML legend clause, charged only to a map that carries the attribute. No double hyphen inside a comment (G4).
inline constexpr std::string_view kMapStemLegend =
    "<!-- stem=\"1\": the class/struct/interface a file is named for (2+ name words, all in the file name), "
    "added after the file's top-K rows because the rank cut left it out (no kept row dropped; counted in shown=) -->";

// The same clause under RIPWIRE_NO_MAP_STEM_TIGHT (CodeRabbit 4381174514): the loose rule needs ONE shared name word, so the tight
// clause's "2+ name words, all in the file name" would be false. (compactlegend.h's stem reading is never printed beside a map: this comment is spelled in both dialects.)
inline constexpr std::string_view kMapStemLooseLegend =
    "<!-- stem=\"1\" (loose rule, RIPWIRE_NO_MAP_STEM_TIGHT): the class/struct/interface a file is named for (1+ name word in the file name), "
    "added after the file's top-K rows because the rank cut left it out (no kept row dropped; counted in shown=) -->";

inline bool mapStemOn()
{
    return std::getenv( "RIPWIRE_NO_MAP_STEM" ) == nullptr;
}

// RIPWIRE_NO_MAP_STEM_TIGHT (any value) restores the loose rule: any one shared subtoken makes a candidate (the pre-tight map, +16.9 KB over the 14 -01 rows).
inline bool mapStemTightOn()
{
    return std::getenv( "RIPWIRE_NO_MAP_STEM_TIGHT" ) == nullptr;
}

// Appends each shown file's ranked-out stem-namesake type to its bucket; returns the added ids, sorted (the stem="1" lookup).
inline std::vector<NodeId> addMapStemRows( const IngestResult& ing, std::vector<std::vector<NodeId>>& buckets, const std::vector<std::uint32_t>& fileOrder )
{
    using namespace map_stem_detail;
    const bool tight = mapStemTightOn();
    std::vector<NodeId> added;
    if( fileOrder.empty() )
    {
        return added;
    }
    std::vector<std::uint32_t> slotOf( ing.files.size(), UINT32_MAX );   // shown file -> its index in fileOrder
    for( std::uint32_t i = 0; i < fileOrder.size(); ++i )
    {
        if( std::string_view( builtinLayer( rootRelPath( ing, fileOrder[i] ) ) ) != "test" )
        {
            slotOf[ fileOrder[i] ] = i;   // a test file's row reserves nothing: its namesake is a fixture class, not the file's subject
        }
    }
    std::vector<std::string>              stems( fileOrder.size() );
    std::vector<char>                     stemDone( fileOrder.size(), 0 );
    std::vector<NodeId>                   best( fileOrder.size(), kNoNode );
    std::vector<std::size_t>              bestShared( fileOrder.size(), 0 );
    std::vector<std::string>              scratch;
    const auto stemOf = [ & ]( std::uint32_t slot ) -> std::string_view
    {
        if( !stemDone[slot] )
        {
            for( const char ch : fileStem( ing.files[ fileOrder[slot] ] ) )
            {
                stems[slot].push_back( char( lexLowerByte( static_cast<unsigned char>( ch ) ) ) );
            }
            stemDone[slot] = 1;
        }
        return stems[slot];
    };
    const auto spanOf = [ & ]( NodeId id ) { return ing.symbols[id].endByte - std::min( ing.symbols[id].endByte, ing.symbols[id].sigStartByte ); };
    for( NodeId id = 0; id < ing.symbols.size(); ++id )
    {
        const Symbol& s = ing.symbols[id];
        if( !ReceiverEvidence::classLike( s.kind ) || s.fileId >= slotOf.size() || slotOf[ s.fileId ] == UINT32_MAX || s.name.empty() )
        {
            continue;
        }
        const std::uint32_t slot   = slotOf[ s.fileId ];
        const StemShare     share  = stemShare( stemOf( slot ), s.name, scratch );
        const std::size_t   shared = share.shared;
        if( shared == 0 || ( tight && !share.complete() ) )
        {
            continue;
        }
        const NodeId b = best[slot];
        if( b == kNoNode || shared > bestShared[slot] || ( shared == bestShared[slot] && ( spanOf( id ) > spanOf( b ) || ( spanOf( id ) == spanOf( b ) && s.line < ing.symbols[b].line ) ) ) )
        {
            best[slot]       = id;
            bestShared[slot] = shared;
        }
    }
    for( std::uint32_t slot = 0; slot < fileOrder.size(); ++slot )
    {
        const NodeId pick = best[slot];
        if( pick == kNoNode )
        {
            continue;
        }
        std::vector<NodeId>& rows = buckets[ fileOrder[slot] ];
        const bool held = std::ranges::any_of( rows, [ & ]( NodeId r )
        {
            return r == pick || ( ReceiverEvidence::classLike( ing.symbols[r].kind ) && holdsStemSlot( stemShare( stemOf( slot ), ing.symbols[r].name, scratch ), bestShared[slot], tight ) );
        } );
        if( !held )
        {
            rows.push_back( pick );
            added.push_back( pick );
        }
    }
    std::ranges::sort( added );
    return added;
}

// What the map scope does with the stem rows. Under a --max-tokens fit (the budget's top-K search prices the whole emitted map)
// a stem row is EXTRA bytes that would crowd a ranked row out of the cut, so there it is the first to go: none is printed, and the
// count the unbudgeted map would have added is disclosed as stem_cut=N (`cut`). Unbudgeted, `rows` are added to the buckets.
struct MapStemPick
{
    std::vector<NodeId> rows;      // the stem="1" ids, sorted
    std::size_t         cut = 0;   // stem rows a --max-tokens fit left out
};
inline MapStemPick pickMapStemRows( const IngestResult& ing, const MapAnnotations& ann, std::vector<std::vector<NodeId>>& buckets, const std::vector<std::uint32_t>& fileOrder )
{
    MapStemPick pick;
    if( !ann.codeFirstRows || !mapStemOn() )
    {
        return pick;
    }
    if( ann.maxTokensFit == nullptr )
    {
        pick.rows = addMapStemRows( ing, buckets, fileOrder );
        return pick;
    }
    std::vector<std::vector<NodeId>> scratch = buckets;   // priced, not printed
    pick.cut = addMapStemRows( ing, scratch, fileOrder ).size();
    return pick;
}
inline std::string dataSectionsNext( const DataSectionsCut& c )
{
    // The registered spelling, offset before limit (so nextverb.h pagedNext, which writes limit first, is not it).
    std::string invocation( "--graph-query='kind(all,sec)'" );
    for( const auto& [ flag, value ] : { std::pair<std::string_view, std::size_t>{ " --offset=", c.shown }, { " --limit=", c.topK } } )
    {
        invocation.append( flag ).append( std::to_string( value ) );
    }
    return invocation;
}
// The XML legend clause, charged only to a map that carries the attribute. No double hyphen inside a comment (G4).
inline constexpr std::string_view kDataSectionsCutLegend =
    "<!-- data_sections_cut=N: N data Sections (doc headings, data and config keys, schema columns) that ranked inside this "
    "top-K were swapped out for the code rows ranked just below it, so a Section is shown only when every code row is. "
    "next= is the graph-query call that pages the Sections past those shown, the N swapped ones first, K rows a page -->";

// F3: the <recent> element — rank_by=churn-decay's file-level answer FIRST, paths + age in days at HEAD's clock +
// decayed weight — written before the first <f> group so "what changed recently" is answered before the symbol
// map, not buried behind it. Absent (byte-free) on every other map and under multi-root.
template <typename PathRel>
inline void writeRcRows( XmlWriter& w, const std::vector<RecentFile>& rows, const PathRel& pathRel, std::vector<char>& esc )
{
    char rc[ 64 ];
    for( const RecentFile& r : rows )
    {
        rw::formatTo( rc, sizeof rc, "\" age_d=\"{}\" w=\"{:.3g}\"/>", r.ageDays, r.weight );
        w.write( "<rc p=\"" );  w.write( escapeXml( pathRel( r.fileId ), esc ) );  w.write( rc );
    }
}

// ONE emitter for BOTH <recent> blocks — the global one and in=DIR's scoped twin. They differ only in the
// attributes around the shared n=/of= count spelling, so they take them as parameters rather than as a second
// copy of the tag: `pre` is the tag's subject (scope="DIR"), `post` the disclosure that follows the counts
// (the global block's merge_bombs_skipped=, the scoped block's cap + paging half + next=). Composed on
// std::string, never a fixed char[] — the rule above escapeXml (fixedbufsweep): `pre` carries ESCAPED text
// and `post` carries already-markup, and a cut in either's escaped form is the defect that rule forbids.
template <typename PathRel>
inline void writeRecentBlock( XmlWriter& w, std::string_view pre, const std::vector<RecentFile>& rows, std::size_t of,
                              std::string_view post, const PathRel& pathRel, std::vector<char>& esc )
{
    std::string open = "<recent";
    open += pre;
    open += " n=\"";   open += std::to_string( rows.size() );
    open += "\" of=\""; open += std::to_string( of );
    open += "\"";
    open += post;
    open += ">";
    w.write( open );
    writeRcRows( w, rows, pathRel, esc );
    w.write( "</recent>" );
}

template <typename PathRel>
inline void writeRecentRows( XmlWriter& w, const MapAnnotations& ann, const PathRel& pathRel, std::vector<char>& esc )
{
    // The global block: absent only when there is NOTHING to say — no rows and no skipped commit. A window whose every
    // commit was a merge bomb prints <recent n="0" of="0" merge_bombs_skipped="N"></recent>: zero rows and the reason,
    // rather than an absent block a reader would take for "no history mined" (churndecaycheck arm 7h).
    // `recent` says the rows exist to be written; `recentMinedHistory` says a commit was READ. Both, and
    // NEITHER inferred from the other: a mined window with no indexed path touched prints n="0" of="0" (an
    // answer), and a window that mined nothing prints no block at all (no answer to give).
    const bool hasGlobal = ann.recent != nullptr && ann.recentMinedHistory;
    if( hasGlobal )
    {
        std::string post = " merge_bombs_skipped=\"";
        post += std::to_string( ann.recentMergeBombsSkipped );
        post += "\"";
        writeRecentBlock( w, {}, *ann.recent, ann.recentOf, post, pathRel, esc );
    }
    // C1-b: the directory-scoped block, AFTER the global one and additive to it (three of the six reference questions have
    // their gold outside the named directory). n=/of= are this element's own count spelling (pageview.h, THE TRUNCATION
    // VOCABULARY rule 2), so the paging half rides WITHOUT total= — of= already is it (pagingDisclosure's emitTotal=false).
    //
    // ABSENCE MATCHES THE GLOBAL BLOCK'S, deliberately. The legend promises "a SECOND recent block, after the unchanged
    // global one", and a run that mined nothing (an unreachable --since) printed no global block and a scoped
    // n="0" of="0" anyway — a block claiming to have looked under DIR when no commit was read at all. Now the scoped
    // block rides exactly when the global one does: absent ⇒ no history was mined; n="0" ⇒ history was mined and
    // nothing under DIR was touched. Those are different answers and they now look different.
    //
    // merge_bombs_skipped= is deliberately NOT repeated here. It counts the WINDOW's skipped commits, not DIR's, and
    // stamping the window's number on a directory-scoped element reads as "N commits under DIR were skipped" — a
    // wrong answer for any DIR smaller than the repository. It stays on the global block, which is the window's own.
    if( ann.scopedRecent && hasGlobal )
    {
        const std::size_t windowEnd = ann.scopedOffset + ann.scopedRecent->size();
        char              pd[ kPageDisclosureCap ];
        rw::pagingDisclosure( pd, sizeof pd, ann.scopedRecentOf, windowEnd, ann.scopedLimit, int( ann.scopedOffset ),
                              rw::kXmlPageSyntax, /*emitTotal=*/false );

        std::string pre = " scope=\"";
        pre += escapeXml( ann.scopeDir, esc );
        pre += "\"";

        // Rule 3: capped= is ALWAYS emitted beside the shown= it qualifies (here n=), never left absent for
        // "nothing was cut" — a reader must not have to read a missing attribute as a guarantee.
        std::string post = ann.scopedRecent->size() < ann.scopedRecentOf ? std::string( " capped=\"1\"" ) : std::string( " capped=\"0\"" );
        post += pd;
        post += nextAttrXml( ann.scopedNext );
        writeRecentBlock( w, pre, *ann.scopedRecent, ann.scopedRecentOf, post, pathRel, esc );
    }
}

// ---- C2 (harvest B): the seeded map's BITE disclosure, attribute half and legend half -------------------
// Kept beside each other and out of serialize() so the pair can never drift: an attribute this tool emits
// with no legend clause is exactly what legendcoveragecheck exists to catch, and the two conditions below
// are the SAME condition written once each.
inline std::string seedBiteAttrs( const MapAnnotations::SeedDisclosure& s )
{
    // countFieldIfAbove IS the "shown only when it says something the default doesn't already imply" idiom
    // (see its comment above) — exactly this attribute's rule, so it composes rather than re-derives it.
    std::string a = s.depthTruncated ? std::string( " depth_truncated=\"1\"" ) : std::string();
    return a += countFieldIfAbove( s.fanoutCut, 0, " fanout_cut=\"", "\"" );
}

// "" on a walk neither bound clipped — absent attributes, absent clause, zero bytes, byte-identical output.
inline const char* seedBiteLegend( const MapAnnotations::SeedDisclosure& s ) noexcept
{
    if( !s.depthTruncated && s.fanoutCut == 0 )
    {
        return "";
    }
    return "<!-- a bound BIT this walk, so raising it would return more: depth_truncated=1 means at least one symbol one hop past "
           "depth= is absent; fanout_cut=N means N distinct symbols were dropped by the fanout= cap and appear NOWHERE here (exact, "
           "not a floor: a neighbour another hub re-admitted is not counted). Neither attribute is emitted when its bound cut "
           "nothing, so absent means that bound did not bind and raising it returns nothing new. The knobs are around-depth=N and "
           "around-fanout=K. -->";
}

// §B2.1 — the ranker-specific legend clause, one per non-default ranker, emitted ONLY on that ranker's map
// for the same reason kChurnRankLegend is: a flag-only fact does not belong in the string every other run
// shares. Each names WHAT k= is on that map and says the scores are not comparable across rankers, which is
// the actual hazard — the numbers all look like ranks and only one of them is PageRank.
// G4: no "--" anywhere inside an XML comment ⇒ flag names written bare.
struct RankByDisclosure { const char* label; const char* legend; };
inline constexpr RankByDisclosure kRankByDisclosure[] = {
    { "authority",
      "<!-- rank_by=authority: k= is a HITS AUTHORITY score (how much the graph's hub code points at this symbol), not PageRank importance; "
      "the scale differs from every other ranker's, so a k= here is not comparable with a k= from another rank_by -->" },
    { "hub",
      "<!-- rank_by=hub: k= is a HITS HUB score (how much this symbol points at high-authority code), not PageRank importance; "
      "the scale differs from every other ranker's, so a k= here is not comparable with a k= from another rank_by -->" },
    { "rrf",
      "<!-- rank_by=rrf: k= is a RECIPROCAL-RANK-FUSION score over pagerank plus the two HITS axes — a fused rank position, not an importance mass; "
      "the scale differs from every other ranker's, so a k= here is not comparable with a k= from another rank_by -->" },
};

// The label → clause lookup. Returns nullptr for an unstamped map (the default pagerank path) so the caller's
// null check is the same one it makes for churn. Table-driven per the house rule: a new ranker adds a ROW.
inline const char* rankByLegendFor( const char* label ) noexcept
{
    if( label == nullptr )
    {
        return nullptr;
    }
    for( const RankByDisclosure& d : kRankByDisclosure )
    {
        if( std::string_view( d.label ) == label )
        {
            return d.legend;
        }
    }
    return nullptr;
}

// The `at=` stamp's definition, in ONE place for every verb that prints the stamp. Found by the CA4
// legend-coverage sweep: the identical `at="<sha>[+dirty]"` attribute is emitted by the map, --hotspots,
// --owners, --cochange, --test-gate, --edit-check, --whereis and --quality-delta, and was defined by TWO of
// them — the §B7 shape, spread over eight surfaces. A shared constant rather than eight sentences, so the
// definition cannot drift into eight wordings the way the truncation vocabulary did before §P8.
inline constexpr const char* kAtStampLegend =
    "<!-- at= is the git commit these numbers were computed at; a trailing +shallow means the clone's history is truncated (a depth-limited clone: churn counts only the commits present), and a trailing +dirty means the working tree "
    "differed from that commit, so the numbers describe the tree, not the commit -->";

// §A9.6 — the churn-ranked map's own legend clause, emitted ONLY on that path. The v1 legend is a fixed
// string every other run shares byte-for-byte, and a churn-only fact does not belong inside it.
// The ev_why= value ("guard-return:2,loop-escape:1"): tags in kEvWhyTagTable's fixed declaration order,
// only non-zero counts, comma-separated — one formatter shared by BOTH dialects so the XML and JSON
// spellings can never drift (jsonparitycheck's standing posture). The charset is closed (tag literals,
// ':', ',', digits), so the value needs no XML or JSON escaping. Composed on std::string, never through
// a fixed char buffer — test/fixedbufsweep.sh's own rule for variable-length markup-bound text.
inline std::string evWhyString( const Symbol& s )
{
    std::string why;
    for( std::size_t tagIndex = 0; tagIndex < kEvWhyTagCount; ++tagIndex )
    {
        if( s.evWhy[ tagIndex ] == 0 )
        {
            continue;
        }
        if( !why.empty() )
        {
            why += ',';
        }
        why += kEvWhyTagTable[ tagIndex ];
        why += ':';
        why += std::to_string( unsigned( s.evWhy[ tagIndex ] ) );
    }
    return why;
}

// §L10 (2026-09-04): the old wording claimed "the same corpus ranked by pagerank orders differently" as a
// blanket fact. It is not one — churn ranking IS PageRank, power-iterated over a teleport BIASED by git
// change-frequency instead of the uniform one; call-graph structure still shapes k=, so on a corpus where
// structure and churn point the same way the two orders coincide (measured on this repo's own top ranks,
// 2026-09-04: --rank-by=churn and the default pagerank ranking agreed on the top 4 symbols, in order, with
// only the k= values differing). What is always true, and what the mechanism actually guarantees, is stated
// instead: it is a teleport swap, not a wholesale re-ranking, and the two provably diverge exactly where the
// teleport differs from uniform enough to matter — a heavily-churned symbol with little call-graph support.
inline constexpr const char* kChurnRankLegend =
    "<!-- rank_by=churn: k= is PageRank re-run with the teleport BIASED by git CHANGE-FREQUENCY over window= "
    "(a churn-weighted PageRank, not a raw frequency count), so call-graph structure still shapes k=; top "
    "ranks can coincide with rank_by=pagerank when structure and churn agree, and diverge where a "
    "heavily-churned symbol has little call-graph support -->";

// P0-4 — the decayed sibling. It has MORE to disclose than plain churn, not less: the half-life is a chosen
// constant (a conventional 90-day default, not a measurement on this corpus), and the age clock is HEAD's own
// commit timestamp rather than the wall clock, which is the property that makes the default run reproducible
// on a different day. Both facts change how a k= here should be read, so both are stated where k= is read.
// G4: no "--" anywhere inside an XML comment ⇒ flag names written bare.
// §L10: same correction as kChurnRankLegend — "orders differently" is not a fact this ranker can promise
// either, for the same reason (it is still PageRank, still shaped by structure).
inline constexpr const char* kChurnDecayRankLegend =
    "<!-- rank_by=churn-decay: k= is a TIME-DECAYED git change-frequency prior, not call-graph importance. Each commit is "
    "weighted 0.5^(age_days/half_life) with the half-life in window= (90d default, a conventional choice, not a measurement "
    "on this corpus); age is measured from HEAD commit timestamp, never the system clock, so the same tree at the same HEAD "
    "ranks identically on any day or machine. window= names the mined span (all-history by default: the decay is the window). "
    "k= is PageRank re-run with the teleport biased by this decayed prior instead of the uniform one "
    "rank_by=pagerank uses, or the undecayed one rank_by=churn uses; top ranks can coincide with either "
    "sibling when structure and recent churn agree, and diverge where a stale-but-central symbol meets a "
    "fresh, sparsely-called one. recent: the file-level answer to what changed recently, FIRST — the n= files the "
    "NEWEST commits touched, of the of= files any commit touched, as rc p= age_d= (days since the file's newest "
    "commit, at HEAD's clock) w= (its decayed weight), age_d asc then w desc then path; absent under multi-root. "
    "merge_bombs_skipped= counts the commits in the mined window that touched more than 100 INDEXED files (files this "
    "crawl holds, never the commit's raw file count) and were SKIPPED, uncounted (bulk sweeps, wide merges): a file only "
    "such a commit touched is absent from these rows and from the prior, so a 0 means no commit was skipped, never that "
    "none could be. It counts the WINDOW's commits, so it rides this block only -->";
static_assert( kChurnMergeBombMaxFiles == 100, "kChurnDecayRankLegend spells the merge-bomb threshold as 100 — move both together" );

// C1-b (2026-09-12): the in=DIR clause, spliced only when the scoped block is present (zero bytes elsewhere). Two halves around
// kNextLegendClause, the ONE definition of next= every legend that meets it splices. No "--" inside a comment (G4).
inline constexpr const char* kRecentScopeLegendOpen =
    "<!-- in=DIR: recent scope=DIR is a SECOND recent block, riding exactly when the unchanged global one does, with DIR's "
    "files only — p= root-relative exactly as the global block spells them, same order; n= rows on this page of of= files "
    "under DIR any counted commit touched (of= IS this element's total, so the paging half below carries none); capped=1 "
    "means DIR has more rows than this page; has_more=1 that a next page exists, at next_offset=; offset=/limit= the window "
    "this page was cut by (limit=0 means no explicit limit was given). An absent block means no history was mined at all; "
    "n=0 means history was mined and no file under DIR was touched. merge_bombs_skipped= is NOT repeated here: it counts "
    "the window's skipped commits, not DIR's. ";
inline constexpr const char* kRecentScopeLegendClose =
    "symbols stubbed=1 would_show= next=: the symbol map this run did NOT ask for and did not render — would_show= is that "
    "run's own shown=: DEFINITIONS, counted individually exactly as shown= counts them, so that run's <s> row count follows "
    "from rows+sum(overloads-1)=shown; never the corpus total, which is this document's symbols=. next= fetches them -->";

// Which churn legend belongs to which churn ranker — the table-driven form the sibling rankBy lookup uses,
// so a third churn variant adds a row and not a branch.
inline const char* churnRankLegendFor( const char* label ) noexcept
{
    return ( label != nullptr && std::string_view( label ) == "churn-decay" ) ? kChurnDecayRankLegend : kChurnRankLegend;
}

// §B7.3 (CA4) — the --metrics row vocabulary, emitted ONLY on a map that carries it, for the same reason
// kChurnRankLegend is. The flag decorates every <s> row with up to thirteen attributes and shipped with NO
// legend at all: the v1 legend defines t/p/n/id/k/c/amb/overloads and stops, so a reader met in= out= cx=
// ccx= role= loc= params= nest= locals= cbo= lcom4= amp= tested= with nothing to read them against. role= is
// the one that can actively mislead — here it is a fan-in THRESHOLD with a single value, while the same
// attribute name on the use-site verb carries call|read|write|import|extends, and that verb discloses its
// own vocabulary in-legend. Absence is meaningful for five of these (locals= joined the group at Phase 1,
// local-variable-indexing, docs/LOCALS_INDEXING.md: absent for every non-C/C++ def, model.h
// LangFacts::localsCounted) and is stated rather than left to be inferred from a missing attribute.
// G4: no "--" anywhere inside an XML comment ⇒ flag names written bare.
// Kept TERSE for kMaxTokensFitLegend's reason — it rides on every --metrics map and is charged. A 715 B
// first draft made estchargecheck #9 red: that arm allows the two dialects' est_tokens to differ by the
// ENCODING overhead but not by a factor, and 715 B of XML-only comment is content, not encoding (XML 1145
// vs JSON 719 tokens, past the 25% bar). The long form of these definitions belongs in --help, which is not
// charged against anyone's budget; what a reader needs IN BAND is the key-to-meaning map itself.
// §N6-C — the ignore disclosure defines itself where the reader meets it, but ONLY on a map that carries
// the attributes. Unconditional it would grow the map's FIXED FLOOR, which test/tokenbudgetcheck.sh arm #3
// measures at SEVEN bytes of headroom on `src` at --max-tokens=500 — see buildUnindexedAttr's note below
// for the measurement that settled the identical question for unindexed=.
inline constexpr const char* kIgnoredLegend =
    "<!-- hdr:ignored_files=files-git's-own-ignore-rules-covered(exact;would-otherwise-be-indexed;the-no-ignore-flag-restores-them)"
    " hdr:ignored_dirs=SUBTREES-those-rules-pruned(walk-stopped-there:contents-UNKNOWN-not-zero;the-skipped-verb-rows-both) -->";

// Tier 3's declines, and the builtin-method name gate's (graph.h BuiltinMethodGate): the header's declined= and the
// answers' declined_calls=. Charged to the map that carries
// declined= (kIgnoredLegend's rule), because an always-on entry measured +177 B and +70 est_tokens on
// test/fixture, a map that cannot carry the attribute. No '>' anywhere: gates read these comments with a
// [^>]* pattern, and one '>' inside the text silently empties what they read (lpincheck arm F found it).
inline constexpr const char* kDeclinedMapLegend =
    "<!-- hdr:declined=calls-tier-3-declined(two-or-more-same-language-defs,none-in-the-callers-file-or-dir,"
    "none-pinned-by-a-qualifier/receiver/include;no-edge,no-guess;absent-if-0;callers/callees/impact-answers-carry-declined_calls=) -->";
// The builtin-method name gate's declines (graph.h BuiltinMethodGate) ride the same declined= count; this clause is charged
// only to a map where the gate declined at least one call, so a map the gate never touched keeps its bytes.
inline constexpr const char* kDeclinedGateMapLegend =
    "<!-- hdr:declined=also-counts-builtin-or-framework-method-calls(dict.get,list.append,rel.where)whose-bound-targets-classes-the-callers-file-never-names -->";
// The standard-member gate's declines (graph.h StdMemberGate) ride the same declined= count; charged only to a map where
// that gate declined at least one call, so a map it never touched keeps its bytes. No '>' and no double hyphen inside.
// The Rust floor is the clause's own "on-a-receiver-no-rule-tied-to-an-in-tree-class" (a Rust receiver no rule typed is one);
// the itemised floor rides the callers / callees legends (graphlegend.h). Train 32a dropped a 43-B Rust clause that restated it.
inline constexpr const char* kDeclinedStdMapLegend =
    "<!-- hdr:declined=also-counts-calls-named-like-a-standard-type-member-of-their-language(C++-v.push_back,s.size;Rust-v.push,xs.iter)-on-a-receiver-no-rule-tied-to-an-in-tree-class;"
    "the-std-member-may-be-the-one-called;not-a-claim-the-receiver-is-a-std-type -->";
inline constexpr const char* kInertDeclinedMapLegend =
    "<!-- hdr:declined=also-counts-ordinary-Elixir-call-sites-inside-inert-quote-AST-after-unquote/unquote_splicing-re-entry;no-edge;not-a-possible-callee -->";

// #157: the default map's own nest-refused disclosure — before this, a refused file's absence carried no signal
// on the map's own header at all, only in the skipped verb's own report (if a reader thought to ask). Charged
// to the map that carries nest_refused=, same rule as kDeclinedMapLegend two lines up.
inline constexpr const char* kNestRefusedMapLegend =
    "<!-- hdr:nest_refused=indexed-files-a-pre-parse-nesting-guard-refused(json/yaml/markdown/kotlin;memory-safety-or-"
    "runaway-parse;contributes-no-symbols;absent-if-0;the-skipped-verb's-why=nest-refused-rows-name-them) -->";

// §L10: sibs=/inc=/<calls> on an --expand <b> body (withFileContext=true — --expand's own two call sites,
// never packBodies' other callers) had NO in-band definition anywhere — only in --help prose, which a
// reader of the XML never sees. Printed once, right inside <bodies ...>, before the first <b> child, on
// EVERY packBodies call that turns withFileContext on — including --top-k=0's payload-only "lean" mode,
// which used to carry no legend at all (no ranked map ⇒ no kMapLegend either, and this one is independent
// of that map legend by design for exactly that reason). Flowing through packBodies (not a separate
// main.cpp fwrite) means it is priced by the SAME rw::chargeSection call that already charges every other
// byte packBodies emits — no separate byte-accounting to keep in sync with the M6 cheapest-answer pricing.
// NOTE for future edits: never spell a literal "<calls" (or any other real element name right after "<")
// inside this string. A tag-scoped extractor elsewhere (grep -oE '<calls[^>]*>' | head -1, in
// test/expandcallscheck.sh) matches the FIRST such substring in the document, comment or not, and this
// legend is written before the real <calls ...> child — a bare "<calls...>" example here would shadow it.
// E1 (terminality round A, 2026-09-05): redactInPlace, plus the answer to "did THIS body change?" read off the
// tally delta — an agent about to paste the body back needs that on the element (<b redacted="1">), not in the
// stderr summary it never sees. Its own function so packBodies' complexity does not carry the bookkeeping.
inline bool redactBodyDisclosed( std::string& body, RedactCounts* redact )
{
    const std::uint32_t before = redact ? redact->total() : 0u;
    redactInPlace( body, redact );
    return redact != nullptr && redact->total() != before;
}

// the two "this CDATA is not the bytes on disk" markers a <b> can carry — absent means paste-back is byte-exact.
// scrubbed="1": appendCdataSafe split a ]]> or replaced a C0/invalid-UTF-8 byte; redacted="1": a credential shape
// was rewritten (kBodiesLegend defines both where the reader meets them).
inline void appendBodyFidelityAttrs( std::string& children, bool bodyScrubbed, bool bodyRedacted )
{
    if( bodyScrubbed )
    {
        children += " scrubbed=\"1\"";
    }
    if( bodyRedacted )
    {
        children += " redacted=\"1\"";
    }
}

// #60: the reading of <bodies bodyless=N>, written only into a document that carries the attribute — the
// same "a legend that defines an attribute the document did not emit is the mirror-image false claim" rule
// kExtentSuspectRowLegend follows. It exists so the reader is never told a body was CUT when there was no
// body: capped="1" means "cut", and a module-scope owner has no span to cut.
inline constexpr const char* kBodylessBodiesLegend =
    "<!-- bodyless=N of total= are requested symbols that have NO BODY BY CONSTRUCTION, not a body this "
    "answer dropped: today that is t=\"modscope\" (a file's module scope, n=<file-scope>). They are counted "
    "in total=, never in shown=, and they do NOT raise capped= — absent when 0. -->";

inline constexpr const char* kBodiesLegend =
    "<!-- a body's sibs=\"a,b,...\" sibs_total=N are the file's OTHER indexed symbols (this body's own name "
    "excluded), source order, capped at 100 (sibs_capped=\"1\" when the cap fired); inc=\"x.h,...\" inc_total=N "
    "are the file's own #include/import targets, source order, capped at 24 (inc_capped=\"1\" when the cap "
    "fired) — both absent when the count is 0 (a documented zero, not a degrade). Each body's own calls "
    "child (1-hop callee signatures) carries total=/shown=/capped=\"1\" the usual way: capped=\"1\" only "
    "when shown is below total. A body's CDATA is the bytes on disk unless the element says otherwise: "
    "scrubbed=\"1\" = a ]]> was split (]]]]><![CDATA[>, rejoin it) or a C0/invalid-UTF-8 byte was replaced; "
    "redacted=\"1\" = a credential shape was rewritten to a [REDACTED:kind] marker (the no-redact flag serves the "
    "bytes; the edit verbs refuse a payload carrying MORE such markers than the bytes it would replace already "
    "do, so source that spells one round-trips). Absent = paste-back is byte-exact. -->";

// MODULE-SCOPE OWNERS (issue #60, ingest_model.h mintModuleScopeOwners) — the reading of the t="modscope" kind,
// written only into a map whose corpus HAS one, by the same rule the extent clause below follows: a corpus with
// no file-scope call stays byte-identical. Its own comment node rather than a widening of the t= list in the
// opener, because that list is unconditional and this kind is not.
inline constexpr std::string_view kModScopeMapLegend =
    "<!-- t=modscope=a-file's-MODULE-SCOPE(n=<file-scope>):the-statements-outside-every-named-definition,where-a-top-level-call"
    "-and-an-anonymous-callback-body's-calls-live;a-CALLER-never-a-callee(nothing-in-the-source-can-name-it)-with-no-body-to-expand;"
    "a-file-with-no-such-call-has-no-such-row -->";

// honesty-small-068: the three Go named-type kinds' reading, appended ONLY when the corpus has one (the modscope clause's
// byte-identity rule: a corpus without such a row keeps every byte of this legend). What it does NOT mean: t=type is not
// "a struct" by what it IS: the kind says how the type is WRITTEN, so `type W Pair` and `type H pkg.HandlerFunc` are t=type
// even when the type underneath is a struct or a func (the parse cannot see into another named type),
// and only Go is split — another language's typedef/alias/enum still reads t=struct (said in model.h and the gate's
// arm F, not in every Go answer: the clause rides each Go map, so it carries only what a Go row needs).
inline constexpr std::string_view kNamedTypeMapLegend =
    "<!-- t=type|alias|functype=a-Go-named-type-by-its-written-form:type=a-defined-type-whose-WRITTEN-form-is-not-a-struct/iface/func-literal"
    "(type-N-string;type-W-Pair-too,whatever-Pair-is-underneath),"
    "alias=type-A=B,functype=type-F-func(...) -->";

// lane index-alias-const: the C++ reading of the same two kinds (LangFacts::aliasTargetDefs), appended ONLY when the corpus has
// such a row, under the same byte-identity rule; a Go-only corpus keeps the Go clause above byte for byte. Every other C++
// typedef (struct, enum, scalar) still reads t=struct. A `.h` reads as C++, so a C header's typedefs take this clause; a `.c`
// file reads with the C grammar, whose query this lane leaves alone (card C-FUNCTYPE-QUERY). The text sits inside an XML
// comment, which may not hold two hyphens in a row: the flag is spelled defs=X (aliasdefcheck parses the map as XML).
inline constexpr std::string_view kCppAliasMapLegend =
    "<!-- t=alias|functype-in-C++-and-.h:alias=using-X=Y(also-templated-or-class-scope)or-namespace-L=lib(defs=X-prints-its-written-target-as-to=),"
    "functype=a-typedef-of-a-function-or-function-pointer-type(typedef-void(*F)(int));other-typedefs-read-t=struct -->";

// EXTENT HONESTY (src/extentsuspect.h, gate test/extentcheck.sh) — the ONE reading of extent_suspect= on every ROW
// surface: the map's <s>, a bundle's <d> and <b>. Written only into a document that carries the attribute, right
// where the reader meets it, so a corpus with nothing flagged stays byte-identical. The map adds the header count
// as its own `hdr:` comment (the compact dialect already treats that opener as prose), so the row reading exists
// once and cannot drift into two.
inline constexpr std::string_view kExtentSuspectRowLegend =
    "<!-- extent_suspect=containment-checks-this-definition-FAILED(its-span,id=-scope-and-t=-kind-may-be-parse-recovery-artifacts;"
    "loc/cx/ccx/nest-summed-over-that-span-too;read-source;the-row-stays):name(its-own-name-lies-outside-its-own-signature)"
    "|head(a-definition-sits-in-another's-return-type-position,before-its-name;C-family;marks-the-whole-top-level-definition-tree)"
    "|scope(filed-under-C::-while-inside-a-different-class;C++)"
    "|error(the-parse-recovered-its-class-or-kind;and-every-definition-inside-that-class)"
    "(comma-joined-in-this-order;absent=every-check-held,not-a-proof-the-extent-is-right) -->";
inline constexpr std::string_view kExtentSuspectHdrLegend =
    "<!-- hdr:extent_suspect_syms=definitions-carrying-extent_suspect-corpus-wide(not-only-the-shown-rows;absent-if-0) -->";

// MEMBER-MACRO RE-PARSE (src/macroreparse.h, gate test/macroreparsecheck.sh) — the map header's reading of
// macro_blanked_files=, written only into a map that carries it (so a corpus with no re-parsed file keeps every byte).
inline constexpr std::string_view kMacroBlankedHdrLegend =
    "<!-- hdr:macro_blanked_files=files-whose-symbols-come-from-a-RE-PARSE(their-first-parse-held-error-bytes;"
    "semicolon-less-ALL-CAPS-member-macro-invocations-blanked-to-spaces,or-in-a-Metal-source-its-stage/address-space-qualifiers-masked,"
    "offsets-unchanged;adopted-only-with-strictly-fewer-error-bytes;"
    "the-skipped-verb-rows-each-with-macro_blanked=N;absent-if-0) -->";

// The row attribute itself, on a std::string row (bundles). Absent when every check held.
inline void appendExtentSuspectAttr( std::string& row, const Symbol& s )
{
    if( s.extentSuspect != 0 )
    {
        row += " extent_suspect=\"";
        row += extent::extentSuspectReasons( s.extentSuspect );
        row += "\"";
    }
}

// QD-TANGLE (model.h tangleScore10): steer= the steering locals and tangle= the score --quality-delta's tangle kind judges (bar 6),
// each ABSENT at 0 — both are 0 at 50 lines or fewer, where the score has no length to amplify. XML attributes, or JSON members.
// TANGLE-RULE: tangle_raw= the score before the block cap, present only when the cap lowered a score at or over the bar — the
// rows a reader would otherwise expect --quality-delta to flag, and the only ones where the legend's formula alone is not the
// number shown.
inline std::string tangleMetricAttrs( const Symbol& s, const std::vector<TangleBlockFacts>& blocks, bool json )
{
    std::string         out;
    const TangleInputs  in       = tangleInputsOf( blocks, s );
    const std::uint32_t tangle10 = tangleScore10( in );   // the block cap applied where the walk measured it (model.h)
    const std::uint32_t raw10    = in.capped() ? tangleScore10( tangleWithoutCap( in ) ) : tangle10;
    if( s.steer > 0 )
    {
        out += json ? std::format( ",\"steer\":{}", unsigned( s.steer ) ) : std::format( " steer=\"{}\"", unsigned( s.steer ) );
    }
    if( tangle10 > 0 )
    {
        out += json ? std::format( ",\"tangle\":{}.{}", tangle10 / 10u, tangle10 % 10u ) : std::format( " tangle=\"{}.{}\"", tangle10 / 10u, tangle10 % 10u );
    }
    if( raw10 != tangle10 && raw10 >= kTangleBar10 )
    {
        out += json ? std::format( ",\"tangle_raw\":{}.{}", raw10 / 10u, raw10 % 10u ) : std::format( " tangle_raw=\"{}.{}\"", raw10 / 10u, raw10 % 10u );
    }
    return out;
}

inline constexpr const char* kMetricsLegend =
    "<!-- metrics: in=fan-in out=fan-out cx=cyclomatic ccx=cognitive loc=lines params=count nest=MAX-depth "
    "humps=regions-reaching-the-nesting-bar deep=lines-inside-them(floor,see deep_floor) "
    "steer=steering-locals(a primitive local rewritten, then read in a branch condition 10+ statements later) "
    "tangle=S, the quality-delta tangle score (bar 6): (nest past 3 + deep%/5 + steer per 100 lines) x log2(loc/50), short "
    "flat-dispatch arms' depth left out, capped at the worst top-level block's own S + 2 per local written in one block and read "
    "in a later one (tangle_raw=S before that cap, present only when it lowered a score at or over the bar); steer and tangle "
    "are absent at 0 and 0 at 50 lines or fewer "
    "(humps/deep are the PROFILE nest= cannot give: nest= is a max, so one deep line and a body that is deep "
    "throughout report the same number; deep/loc is the fraction. Both absent exactly when nest<bar — "
    "not-deep, never a hidden 0. deep counts LINES and humps counts REGIONS, and two regions can share a "
    "line, so deep BELOW humps is legal: a one-line if/else at the bar is 2 regions on 1 line) "
    "locals=local-var-decl-count(floor,C/C++-only,see locals_floor) "
    "ppalt=preproc-alternative-branches-in-body(#else/#elif; metrics sum ALL branches, no single build "
    "compiles them all) "
    "ev=essential-cx(McCabe: 1=fully structured, 2+=jumps block extract-method; absent on a cx row means "
    "exactly 1; floor per ev_floor — noreturn calls/macro-hidden exits unseen; not counted: &&/||, Rust ? "
    "and yield/await/defer, hence Bash carries no ev) ev_why=which-jumps-raised-it tag:count "
    "cbo=coupling lcom4=cohesion "
    "dens=O/D/L/W a density lens, never a gate: per code line (a line with a token beyond ( ) [ ] { } , ;) O operators, "
    "D decisions (cx-1), L the share bearing a literal; W the longest line in characters (dens_unread=1: the file could not be re-read) "
    "amp=change-amplification tested=1 role=hub(fan-in 8+; uses spells role "
    "call|macro|read|write|import|extends). Absence is PER-KEY: N/A for params/nest/locals/cbo/lcom4/amp "
    "(wrong kind, or a language the metric is not counted for); a MEASURED value for loc/tested/ppalt/humps/deep "
    "(0), ev (1) and role (fan-in below 8). -->";

// §B13.4 — the --max-tokens fit's own legend clause, emitted ONLY on a map --max-tokens shaped, for the same
// reason kChurnRankLegend is: a flag-only fact does not belong in the string every other run shares. It names
// the two currencies explicitly, because the whole defect was that they were never named: the CEILING is
// bytes (the DENSEST calibrated language rate x a 90% headroom, so N is a cap that holds for any language
// mix and any tokenizer drift), while est_tokens is this corpus's own language-weighted estimate — so a
// conformant fit lands BELOW the N you asked for, by design, and fit_bytes= is the number actually honoured.
// Kept DELIBERATELY terse — it is charged against the very ceiling it describes (--max-tokens=500 buys only
// ~1062 bytes in total), so the full statement of the consequence lives in --help, not here.
// G4: no "--" ANYWHERE inside an XML comment. The flag names this clause has to talk about are therefore
// written bare ("token-budget", not "--token-budget"); spelling one with its dashes made xmllint reject the
// whole document ("Double hyphen within comment"), caught by tokenbudgetcheck #5.
// §F5: the clause also has to define over_ceiling, because THIS clause is part of the very floor that makes it
// fire — at a small max_tokens the legend plus the envelope exceed fit_bytes with zero symbols emitted, and a
// marker no legend defines is the §B7 class this round is already closing. Kept to one hyphenated phrase for
// that reason, and spelled WITHOUT the `=1` the attribute carries so that the literal `over_ceiling=1` occurs
// in a document only where the map actually asserts it (a gate greping the marker cannot match its own gloss).
inline constexpr const char* kMaxTokensUnmeasuredLegend =
    "<!-- fit_unmeasured=1: the fit probe could not measure this map, so the cap is UNVERIFIED and over_ceiling=1 is set fail-closed -->";
inline constexpr const char* kMaxTokensFitLegend =
    "<!-- max_tokens=asked fit_bytes=honoured: fit_bytes = max_tokens x 2.36 (densest-language B/tok) x 0.90 "
    "headroom, a CONSERVATIVE cap, so est_tokens (this corpus's own rate) lands ~10-20% BELOW max_tokens by "
    "design; the token-budget gate compares against est_tokens, not fit_bytes; "
    "over_ceiling=floor-alone-exceeded-fit_bytes(absent=cap-held) -->";

// Serialize the top-K symbols (by rank, ties by id) grouped by file, to `out`.
//   rank[i]      = PageRank of symbol i               (size = symbols.size())
//   outOff/outTargets = resolved out-edges per symbol (CSR: targets of i are
//                       outTargets[outOff[i] .. outOff[i+1]) )  → the <c> children
//   mostImportantLast: EXPLICIT --most-important-last (hard force-on; unchanged behaviour).
//   autoOrder: T3 — when true AND mostImportantLast/stable are NOT explicitly set, the emit order
//              auto-flips to important-last once est_tokens crosses kFillOrderThreshold. Callers that
//              want the pre-T3 behaviour (e.g. --around's ego-graph, or the --max-tokens probe pass)
//              pass autoOrder=false and keep the prior explicit-only semantics.
// §L1 — how many extensions the map header's `unindexed=` list may name before it is capped. ONE
// definition: the XML and JSON header lanes must cap identically or the two surfaces disagree about what
// "capped" means, and a consumer joining them would see a phantom difference.
constexpr std::size_t kUnindexedHeaderExts = 6;

// §L1 — `unindexed=` for the map header: the LANGUAGES this build could not read at all.
// skipped_oversize= disclosed the files a ceiling dropped; nothing disclosed the files whose EXTENSION has
// no grammar, and that is how a whole language disappears silently. On facebook/infer (11 923 files, ~60%
// OCaml) the header gave no hint that the repo's primary language contributed nothing and the top-ranked
// symbols were test fixtures.
//
// Top extensions by file count, `ext:count`. THE CAP IS ALWAYS DISCLOSED: the list stops at
// kUnindexedHeaderExts and `unindexed_exts=N` rides alongside it exactly when the cap bit, naming how many
// DISTINCT extensions exist — so the list is either complete or labelled, never a top-6 mistakable for a
// total. Absent when nothing was cut, the same absent-means-nothing-happened rule skipped_oversize= and
// overloads= already use, AND what keeps the disclosure inside the map's fixed envelope: at the smallest
// --max-tokens budgets the floor has ~24 bytes of headroom (test/tokenbudgetcheck.sh arm #3), so a 17-byte
// counter whose only message is "nothing was capped" is a counter that pushes the floor past a ceiling it
// never needed to.
//
// Only source/text-looking extensions are counted (ingest.h::isNonTextExtension names the rule); an
// unindexed .png is a picture, not a language ripwire failed to read. Returns "" when there are none, so a
// fully-indexable tree's map stays byte-identical.
//
// WHERE THE DEFINITION LIVES, AND THE MEASUREMENT THAT KEEPS IT THERE. Both attributes are defined in the
// --skipped verb's legend and docs/COMMANDS.md, NOT in the map legend the reader meets them on. That is a
// real disclosure gap and it is recorded here rather than fixed, because it was attempted and MEASURED:
// even the conditional form (append the clause only to a map that carries the attribute, the way
// kMetricsLegend / kAtStampLegend / kMaxTokensFitLegend are charged) breaks test/tokenbudgetcheck.sh arm
// #3. On `src` at --max-tokens=500 the map's fixed floor is 1173 B against a 1180 B allowance — SEVEN bytes
// of headroom, so no clause of any wording fits, and the shortest honest one is ~150 B. Growing the floor
// there would make --max-tokens overshoot its own ceiling (disclosed as over_ceiling=1, but overshooting
// nonetheless) to define an attribute that IS defined one verb away. If that headroom is ever reclaimed,
// this is the clause to add back.
inline std::string buildUnindexedAttr( const CrawlSkips& skips )
{
    if( skips.unindexedExts.empty() )
    {
        return {};
    }
    const std::size_t shown = skips.unindexedExts.size() < kUnindexedHeaderExts
                            ? skips.unindexedExts.size() : kUnindexedHeaderExts;
    std::string attr = " unindexed=\"";
    for( std::size_t i = 0; i < shown; ++i )
    {
        const UnindexedExt& ue = skips.unindexedExts[ i ];
        if( i != 0 )
        {
            attr += ',';
        }
        // the leading '.' is dropped — `ml:7231` reads as a language, `.ml:7231` reads as a path
        attr += ue.ext.size() > 1 && ue.ext[ 0 ] == '.' ? ue.ext.substr( 1 ) : ue.ext;
        attr += ':';
        attr += std::to_string( ue.files );
    }
    attr += '"';
    if( skips.unindexedExts.size() > shown )
    {
        attr += " unindexed_exts=";
        attr += std::to_string( skips.unindexedExts.size() );
    }
    return attr;
}

// §N6-C — what honouring the repository's own .gitignore removed from this corpus. TWO numbers because
// they answer two different questions and one of them is a floor on a fact rather than the fact: an
// ignored FILE is an exact drop the walk saw, an ignored SUBTREE stopped the walk at its directory, so how
// many files sat under it is UNKNOWN, not zero — the contract excluded_dirs=/pruned_dirs= already carry.
// Returns "" when the rule dropped nothing, so a tree with nothing ignored (and every non-git root, and
// every --no-ignore run) stays byte-identical to the pre-lane map. That absence is what test/golden.xml
// and every argvdiff vector ride on.
inline std::string buildIgnoredAttr( const CrawlSkips& skips )
{
    std::string attr;
    if( skips.ignoredFiles > 0 )
    {
        attr += " ignored_files=";  attr += std::to_string( skips.ignoredFiles );
    }
    if( skips.ignoredDirs > 0 )
    {
        attr += " ignored_dirs=";   attr += std::to_string( skips.ignoredDirs );
    }
    return attr;
}

// #478 gap 3: --arch and --deps report on modules, and a real package the crawl denylist removed reads there as if it did not exist
// (pip's operations/build). Names them, present only when one was pruned; the rows are capped and count= with next= carry the rest.
inline constexpr std::size_t kMaxPrunedPackagesShown = 8;
inline std::string buildPrunedPackagesBlock( const CrawlSkips& skips, std::string_view rootArg )
{
    if( skips.prunedPackages == 0 )
    {
        return {};
    }
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const std::size_t shown      = std::min( skips.prunedPackageRows.size(), kMaxPrunedPackagesShown );
    std::string       out = "<pruned_packages count=\"" + std::to_string( skips.prunedPackages ) + "\" shown=\"" + std::to_string( shown )
                          + "\" next=\"--skipped\" note=\"packages the crawl denylist removed by name: not indexed, so edges to and from them are missing here\">";
    std::vector<char> esc;
    for( std::size_t i = 0; i < shown; ++i )
    {
        const std::string& p = skips.prunedPackageRows[ i ].path;
        out += "<p path=\"";
        out += escapeXml( rootArg.empty() ? std::string_view( p ) : rw::sarif::rootRelativeUri( p, rootPrefix ), esc );
        out += "\"/>";
    }
    out += "</pruned_packages>";
    return out;
}

// §SEC1 — how many files the crawl REFUSED because a symlink took them out of the root (ingest.h carries the
// rule). On the DEFAULT map, not only on --skipped, because the default map is the surface an agent actually
// reads and a corpus that quietly shrank is precisely what the honesty contract forbids: files= would
// otherwise present the survivors as the tree. Same absent-when-zero rule as skipped_oversize= / ignored_files=
// — a repository with no escaping symlink (every repository, until one is hostile) keeps a byte-identical map,
// which is what test/golden.xml and every argvdiff vector ride on. The DEFINITION lives in the --skipped
// legend and --help, not here, for the reason buildUnindexedAttr's note measured: the map's fixed floor has
// seven bytes of headroom at the smallest --max-tokens budgets, and no clause of any wording fits.
// ` key=N`, or nothing at zero: the absent-when-zero header count escaped_root= and untracked_build= share.
inline std::string presentCountAttr( std::string_view key, std::uint64_t n )
{
    return n == 0 ? std::string() : " " + std::string( key ) + "=" + std::to_string( n );
}

inline std::string buildEscapedRootAttr( const CrawlSkips& skips )
{
    return presentCountAttr( "escaped_root", skips.escapedFiles );
}

// #350 layer 3 — the memory guard stopped this ingest (MemoryStop): memory_stop= names where it first stopped (crawl:
// files= is what the crawl saw, a floor of the tree; parse: the crawl was whole), memory_parsed= how many work-order
// slots the parse claimed before it stopped (uncached files, then cached, then grammarless, each largest first — or
// fileId order when no grammar-bearing file needed a fresh parse, every one an ingest-cache hit; a slot may reuse cached
// facts or fail to read), memory_limit= the limit as the --max-memory value that would raise it, memory_pressure=1 when
// the OS pressure signal (not a line) stopped it. The JSON spelling adds counts_floor:true. Absent on every run the
// guard did not stop — i.e. every normal run, byte-identical — like every corpus-cut attribute beside it. XML header-comment and JSON spellings, one source.
inline std::string buildMemoryStopAttr( const IngestResult& ing, bool json )
{
    const MemoryStop& m = ing.memoryStop;
    if( !m.isSet() )
    {
        return {};
    }
    const std::string phase( memguard::phaseName( m.phase ) );
    const std::string limit = memguard::limitSpelling( m.limitBytes );
    if( json )
    {
        // counts_floor (the JSON dialect's floor marker, graphlegend.h kGraphCountFloorAttrJson) rides a cut ingest:
        // every count beside it is a floor of the tree
        return "\"counts_floor\":true,\"memory_stop\":\"" + phase + "\","
             + ( m.parseCut ? "\"memory_parsed\":" + std::to_string( m.parsedFiles ) + "," : std::string() )
             + "\"memory_limit\":\"" + limit + "\","
             + ( m.byPressure ? "\"memory_pressure\":1," : "" );
    }
    return " memory_stop=" + phase
         + ( m.parseCut ? " memory_parsed=" + std::to_string( m.parsedFiles ) : std::string() )
         + " memory_limit=" + limit
         + ( m.byPressure ? " memory_pressure=1" : "" );
}

// The overshoot (memguard.h "the overshoot"): the run's memory peak went over the limit between two of the guard's readings,
// and the run finished and answered. memory_peak= is the peak, memory_limit= the limit it passed, spelled as the max-memory
// value that raises it (left to buildMemoryStopAttr when a stop already carries it). Absent on every run that stayed under
// its limit, so every normal run is byte-identical. XML header-comment and JSON spellings.
inline std::string buildMemoryPeakAttr( const IngestResult& ing, bool json )
{
    const std::uint64_t peak = memguard::runPeakOverLimit();
    if( peak == 0 )
    {
        return {};
    }
    const std::string peakText  = memguard::limitSpelling( peak );
    const std::string limitText = ing.memoryStop.isSet() ? std::string() : memguard::limitSpelling( memguard::limits().hardBytes );
    if( json )
    {
        return "\"memory_peak\":\"" + peakText + "\"," + ( limitText.empty() ? std::string() : "\"memory_limit\":\"" + limitText + "\"," );
    }
    return " memory_peak=" + peakText + ( limitText.empty() ? std::string() : " memory_limit=" + limitText );
}

// The per-symbol honesty counters (graph.h ambOut / unresolvedOut / locPinOut) reach both map dialects as
// NULLABLE vectors — nullptr ⇒ never measured (a pure sizing pass). These two are the only ways the emitters
// read them, so "an absent counter reads as zero" is stated once instead of in six hand-rolled chains.
inline std::size_t counterTotal( const std::vector<std::uint32_t>* v ) noexcept
{
    std::size_t total = 0;
    if( v )
    {
        for( std::uint32_t k : *v )
        {
            total += k;
        }
    }
    return total;
}
inline std::uint32_t counterAt( const std::vector<std::uint32_t>* v, NodeId id ) noexcept
{
    return ( v && id < v->size() ) ? ( *v )[ id ] : 0u;
}

// The <c> row's prov= (or via="impl"), via=, x= and anchor="missing" tail. One writer so the row loop stays a scan.
inline void writeMapCalleeAttrs( XmlWriter& w, std::uint8_t prov, bool link, bool nameOnly, std::size_t repeats, bool miss, std::string_view conf = {} )
{
    if( prov != 0 )
    {
        w.write( "\" " );
        w.write( provAttrName( prov ) );   // lane L6: via="impl" (the one implementor in the tree), prov= otherwise
        w.write( "=\"" );
        w.write( provLabel( prov ) );
    }
    if( !conf.empty() )   // #672: a split arm's mean confidence, right after prov="split"
    {
        w.write( "\" conf=\"" );
        w.write( conf );
    }
    if( link )
    {
        w.write( "\" via=\"link" );
    }
    else if( nameOnly )
    {
        w.write( "\" via=\"name" );
    }
    if( repeats > 1 )
    {
        w.write( "\" x=\"" );
        w.write( std::to_string( repeats ) );
    }
    if( miss )
    {
        w.write( "\" anchor=\"missing" );
    }
}

// The JSON twin of the <c> row's via= and anchor="missing" pair, from the stored kind byte (Graph::outNameOnly): the map rows
// and the inventory entries' callees read it here, so --json spells a markdown link "link", never "name", and keeps its mark.
inline void writeMapCalleeJsonKind( XmlWriter& w, std::uint8_t stored )
{
    const std::uint8_t kind = edgeKindByte( stored );
    if( kind == kEdgeLink )
    {
        w.write( ",\"via\":\"link\"" );
    }
    else if( kind == kEdgeName )
    {
        w.write( ",\"via\":\"name\"" );   // FE-B: the XML via="name", 1:1
    }
    if( ( stored & 0x80 ) != 0 )   // the writer's anchor="missing" mark on a link (graph.h kEdgeKindMask)
    {
        w.write( ",\"anchor\":\"missing\"" );
    }
}

// #672: the conf= text of a map <c> row: edge e's mean, or on a merged via="name" row (`merged` non-empty) the lowest of its
// edges'. Empty on a graph that kept no means, and where that lowest is 0 (an arm listed by name, never weighted).
inline std::string mapRowSplitConf( const std::vector<float>* outConf, std::uint32_t e, std::span<const std::uint32_t> merged )
{
    if( outConf == nullptr || e >= outConf->size() )
    {
        return {};
    }
    float lowest = ( *outConf )[ e ];
    for( const std::uint32_t m : merged )
    {
        lowest = m < outConf->size() ? std::min( lowest, ( *outConf )[ m ] ) : lowest;
    }
    return splitConfText( lowest );
}

// #1101 review (joyful): when a budget binds, optional attributes go before answer rows. conf= is a ranking hint and the rows are
// the answer, so a --max-tokens map drops every conf= (and its legend clause) and says so on the root, the way --for
// --token-budget names what it shed. Only a graph that kept split means has anything to shed: a corpus with no split says nothing.
inline bool mapShedsConf( const Graph& g, const MapAnnotations& ann ) noexcept
{
    return ann.maxTokensFit != nullptr && !g.outConf.empty();
}
inline constexpr std::string_view kMapShedConfAttr   = " shed=\"conf\"";
inline constexpr std::string_view kMapShedConfLegend = "<!-- shed=conf: the split arms' confidence left off to fit max_tokens -->";

// FE-B: one map <s>'s <c> rows over out-edges [from, to). A via="name" row (matched by name alone) that the symbol would
// print several times byte for byte — N same-named by-name candidates, one row each, carrying only n=/prov=/via= — is
// written ONCE, at its first edge, with x="N": the count, and --callees on the <s> lists each candidate with its file
// (graphlegend.h kMapViaNameLegend / compactlegend.h's x row). Every other row, prov="split" arms included, is written as
// before. `scratch` is reused across symbols.
inline void writeMapCalleeRows( XmlWriter& w, const IngestResult& ing, std::uint32_t from, std::uint32_t to, const std::vector<NodeId>& outTargets,
                                const std::vector<std::uint8_t>* outProv, const std::vector<float>* outConf, const std::vector<std::uint8_t>* outNameOnly,
                                std::vector<char>& esc, std::vector<std::uint32_t>& scratch )
{
    const auto provOf    = [ & ]( std::uint32_t e ) -> std::uint8_t { return ( outProv && e < outProv->size() ) ? ( *outProv )[ e ] : 0; };
    const auto stored    = [ & ]( std::uint32_t e ) -> std::uint8_t { return outNameOnly && e < outNameOnly->size() ? ( *outNameOnly )[ e ] : 0; };
    const auto nameOnly  = [ & ]( std::uint32_t e ) { return edgeKindByte( stored( e ) ) == kEdgeName; };
    const auto link      = [ & ]( std::uint32_t e ) { return edgeKindByte( stored( e ) ) == kEdgeLink; };
    // the row's bytes among via="name" rows: name, prov=
    const auto rowLess = [ & ]( std::uint32_t x, std::uint32_t y )
    {
        const std::string& nx = ing.symbols[ outTargets[ x ] ].name;
        const std::string& ny = ing.symbols[ outTargets[ y ] ].name;
        return nx != ny ? nx < ny : provOf( x ) < provOf( y );
    };
    scratch.clear();
    for( std::uint32_t e = from; e < to; ++e )
    {
        if( nameOnly( e ) )
        {
            scratch.push_back( e );
        }
    }
    std::stable_sort( scratch.begin(), scratch.end(), rowLess );   // each group of equal rows stays in edge order
    for( std::uint32_t e = from; e < to; ++e )
    {
        std::size_t repeats = 1;
        auto        group   = std::pair( scratch.end(), scratch.end() );   // a via="name" row's merged edges (#672: conf= reads them)
        if( nameOnly( e ) )
        {
            group = rw::sortutil::equalRange( scratch.begin(), scratch.end(), e, rowLess );
            ASSUME( group.first != group.second, "every via=\"name\" edge of [from, to) was collected into scratch" );
            if( *group.first != e )
            {
                continue;   // a repeat of an earlier row: counted in that row's x=
            }
            repeats = std::size_t( group.second - group.first );
        }
        w.write( "<c n=\"" );
        w.write( escapeXml( ing.symbols[ outTargets[ e ] ].name, esc ) );
        // A4-R5: prov="scip" on a SCIP-pinned (precise) edge, prov="binding" on an FFI binding-table edge
        // (pybind/extern-C/JNI), prov="import" on an ES named-import edge whose module AND export the source named. C1:
        // prov="split" on one arm of a k-way split the resolver could not choose between. Absent = name-based AND
        // uniquely resolved (the common case → zero token cost). outProv parallels outTargets exactly. C1, and this is the
        // whole point of the marker: `amb="K"` on the enclosing <s> says K of this symbol's CALLS were guesses and cannot
        // say WHICH edges; prov="split" names the arms, and the suspect set becomes the guessed edges and nothing else.
        const std::string conf = provOf( e ) == kProvSplit ? mapRowSplitConf( outConf, e, { group.first, group.second } ) : std::string();
        writeMapCalleeAttrs( w, provOf( e ), link( e ), nameOnly( e ), repeats, ( stored( e ) & 0x80 ) != 0, conf );
        w.write( "\"/>" );
    }
}

// A <c> row under one of `nodes` may carry the bit when any of their out-edges has it. Asked before the rows are written
// so the map's first-screen legend can define the attribute. outLink and outNameOnly share this scan.
// want 0: any nonzero byte. want 0x80: the anchor-missing high bit. Otherwise the kind byte equals want.
inline bool markedOutAny( const std::vector<std::uint32_t>& outOff, const std::vector<std::uint8_t>& bits,
                          std::span<const NodeId> nodes, std::uint8_t want = 0 ) noexcept
{
    for( const NodeId n : nodes )
    {
        if( std::size_t( n ) + 1 >= outOff.size() )
        {
            continue;
        }
        for( std::uint32_t e = outOff[ n ]; e < outOff[ n + 1 ] && e < bits.size(); ++e )
        {
            const bool hit = want == 0 ? bits[ e ] != 0 : ( want == 0x80 ? ( bits[ e ] & 0x80 ) != 0 : edgeKindByte( bits[ e ] ) == want );
            if( hit )
            {
                return true;
            }
        }
    }
    return false;
}
// FE-B: may a <c> row under one of `nodes` carry via="name"? True when any of their out-edges is name-only — an
// over-approximation of what a section renders (a <calls> block's 16-per-symbol cap may cut that row; a merged overload
// row prints one representative's edges), asked BEFORE the rows are written by a surface whose first-screen legend must
// define every attribute its payload can carry (the map, --for, --exemplar).
inline bool namesOnlyOutAny( const std::vector<std::uint32_t>& outOff, const std::vector<std::uint8_t>& outNameOnly,
                             std::span<const NodeId> nodes ) noexcept
{
    return markedOutAny( outOff, outNameOnly, nodes, kEdgeName );
}

// attrib-multidef Q1: may a <c> row under one of `nodes` carry prov="split"? True when any of their out-edges is one arm of a
// resolver split and not by name alone (a by-name row carries via="name" instead) — namesOnlyOutAny's twin question, over
// the same nodes, for the same first-screen legend.
inline bool splitArmsOutAny( const std::vector<std::uint32_t>& outOff, const std::vector<std::uint8_t>& outNameOnly,
                             const std::vector<std::uint8_t>& outProv, std::span<const NodeId> nodes ) noexcept
{
    for( const NodeId n : nodes )
    {
        for( std::uint32_t e = ( std::size_t( n ) + 1 < outOff.size() ) ? outOff[ n ] : 0u;
             std::size_t( n ) + 1 < outOff.size() && e < outOff[ n + 1 ] && e < outProv.size(); ++e )
        {
            if( outProv[ e ] == 3u && !( e < outNameOnly.size() && edgeKindByte( outNameOnly[ e ] ) == kEdgeName ) )
            {
                return true;
            }
        }
    }
    return false;
}

// THE HOP-SLOT RULE as one predicate (gate test/forsigspancheck.sh (H)): a candidate earns a packHops <h> slot only with
// at least one callee edge that is NOT name-only (empty bits: a graph with no name-only edge, so every edge is proven).
// packHops' slot test and --for's header question "may a hop row carry via=name?" (verbs_for.h) both read it, so a hop
// the rule drops can no longer make the header define an attribute no row carries (test/docdemotecheck.sh (f)).
inline bool hopSlotHasProvenEdge( const std::vector<std::uint32_t>& outOff, const std::vector<std::uint8_t>& outNameOnly,
                                  NodeId id ) noexcept
{
    const std::uint32_t outDeg = ( std::size_t( id ) + 1 < outOff.size() ) ? outOff[ id + 1 ] - outOff[ id ] : 0u;
    if( outDeg == 0 )
    {
        return false;
    }
    if( outNameOnly.empty() )
    {
        return true;
    }
    ASSUME( outOff[ id + 1 ] <= outNameOnly.size(), "the hedge bits are one per flattened edge (graph.h buildGraph)" );
    return !std::all_of( outNameOnly.begin() + outOff[ id ], outNameOnly.begin() + outOff[ id + 1 ],
                         []( std::uint8_t bit ) { return edgeKindByte( bit ) == kEdgeName; } );
}

// D7 MAP-INVENTORY: whether THIS map carries the inventory tier (mapinventory.h), decided once for both dialects. The
// default map scope only (MapAnnotations::inventoryTier); never under in=DIR's stub (no ranked rows to complement),
// multi-root (the roots table already partitions the paths, and a per-root inventory is a different answer), or
// --max-tokens (its fit binary-searches top-k over the rendered bytes; an inventory that GROWS as top-k shrinks would
// make that search non-monotone).
inline bool mapInventoryWanted( const IngestResult& ing, const MapAnnotations& ann ) noexcept
{
    return ann.inventoryTier && !ann.stubSymbols && ing.rootLabels.size() < 2 && ann.maxTokensFit == nullptr;
}

// #452: an attribute-style entry's own static main(), the callee its convention promises — no edge carries it (the type
// does not call its own main), so it is appended to that entry's row only. The callees MAIN itself resolves (#486
// point 3: `run` in the slice's fixture) ride the same row through the ranked writer, so the entry reads
// "Tool — main — run", never a dead-end main. Writes nothing for any other entry.
inline void writeEntryMainCalleeRows( XmlWriter& w, const IngestResult& ing, NodeId entryId, const std::vector<std::uint32_t>& outOff,
                                      const std::vector<NodeId>& outTargets, const std::vector<std::uint8_t>* outProv, const std::vector<float>* outConf,
                                      const std::vector<std::uint8_t>* outNameOnly, std::vector<char>& esc, std::vector<std::uint32_t>& scratch )
{
    const NodeId mainId = inventoryAttrTypeMainCallee( ing, entryId );
    if( mainId == kNoNode )
    {
        return;
    }
    w.write( "<c n=\"" );  w.write( escapeXml( ing.symbols[ mainId ].name, esc ) );  w.write( "\"/>" );
    writeMapCalleeRows( w, ing, outOff[ mainId ], outOff[ mainId + 1 ], outTargets, outProv, outConf, outNameOnly, esc, scratch );
}

// The XML <inv> element: `<inv listed= unlisted=><entry p= n=><c …/></entry>…<ls p= n= f=/>…</inv>`. Entry callees go
// through writeMapCalleeRows, the ranked rows' own writer, so prov=/via="name"/x= read exactly as they do above.
template <class PathRel>
inline void writeMapInventoryXml( XmlWriter& w, const IngestResult& ing, const MapInventory& inv, const PathRel& pathRel,
                                  const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets,
                                  const std::vector<std::uint8_t>* outProv, const std::vector<float>* outConf, const std::vector<std::uint8_t>* outNameOnly,
                                  std::vector<char>& esc, std::vector<std::uint32_t>& scratch )
{
    EXPECTS( inv.active, "the caller emits the tier only when it has a cut to inventory" );
    w.write( "<inv listed=\"" );  w.write( std::to_string( inv.listed ) );
    w.write( "\" unlisted=\"" );  w.write( std::to_string( inv.unlisted ) );  w.write( "\"" );
    if( inv.entryTotal > inv.entries.size() )
    {
        w.write( " entries_capped=\"1\" entries_total=\"" );  w.write( std::to_string( inv.entryTotal ) );  w.write( "\"" );
        w.write( nextAttrXml( inv.entriesNext, "entries_next" ) );   // rule 5: the cut is recoverable
    }
    if( inv.namesCapped )
    {
        w.write( " names_capped=\"1\" names_total=\"" );  w.write( std::to_string( inv.namesTotal ) );  w.write( "\"" );
        w.write( nextAttrXml( inv.namesNext, "names_next" ) );
    }
    if( inv.dirsCapped )   // the ROW ceiling: rows cut, never files from listed=/unlisted= (mapinventory.h)
    {
        w.write( " dirs_capped=\"1\" dirs_total=\"" );  w.write( std::to_string( inv.dirTotal ) );  w.write( "\"" );
        w.write( nextAttrXml( inv.dirsNext, "dirs_next" ) );   // rule 5: the cut is recoverable
    }
    w.write( ">" );
    for( NodeId id : inv.entries )
    {
        const Symbol& s = ing.symbols[ id ];
        w.write( "<entry p=\"" );  w.write( escapeXml( pathRel( s.fileId ), esc ) );
        w.write( "\" n=\"" );      w.write( escapeXml( s.name, esc ) );  w.write( "\">" );
        writeMapCalleeRows( w, ing, outOff[ id ], outOff[ id + 1 ], outTargets, outProv, outConf, outNameOnly, esc, scratch );
        writeEntryMainCalleeRows( w, ing, id, outOff, outTargets, outProv, outConf, outNameOnly, esc, scratch );
        w.write( "</entry>" );
    }
    for( const MapInventoryDir& d : inv.dirs )
    {
        w.write( "<ls p=\"" );  w.write( escapeXml( d.dir, esc ) );
        w.write( "\" n=\"" );   w.write( std::to_string( d.total ) );  w.write( "\"" );
        if( !d.named.empty() )
        {
            std::string names;
            for( std::uint32_t f : d.named )
            {
                if( !names.empty() ) { names += ','; }
                names += namesplit::afterLast( pathRel( f ), "/" );
            }
            w.write( " f=\"" );  w.write( escapeXml( names, esc ) );  w.write( "\"" );
        }
        w.write( "/>" );
    }
    w.write( "</inv>" );
}

// The map's symbols=: the symbols it ranks. A kRankFlagNotNamed unit (model.h; an HTML section, which --recall reads) has no PageRank
// prior and no edge, so the map never ranks it and does not count it (DOCS-UNITS-FIX).
inline std::size_t mapSymbolCount( const IngestResult& ing ) noexcept
{
    return ing.symbols.size() - symbolsWithRankFlag( ing, kRankFlagNotNamed );
}

// ...and the rows it may print: the rank order less every kRankFlagNotNamed unit, so a --top-k past the ranked symbols never
// reaches an HTML section and shown= never exceeds symbols=. Order-preserving; a no-op on an index without such units.
inline void dropUnmappedRows( const IngestResult& ing, std::vector<NodeId>& order )
{
    if( symbolsWithRankFlag( ing, kRankFlagNotNamed ) == 0 )
    {
        return;
    }
    std::erase_if( order, [ &ing ]( NodeId id ) noexcept { return ( ing.symbols[ id ].rankFlags & kRankFlagNotNamed ) != 0; } );
}

// ── the map, as named steps ──────────────────────────────────────────────────────────────────────────────────
// serialize() (XML) and serializeJson() share the decisions about WHAT a map prints — the row cap, the rank order, the emit
// order, the file groups and the honesty gauges — so the two dialects cannot drift on them; each dialect then writes the
// same groups in its own spelling. Every step below is decided once and handed on as a const value.

// C1-b: the row count the map WOULD print. It depends on topK and the printable rows alone (`mapSymbols`, mapSymbolCount: the
// rows dropUnmappedRows leaves) — never on the ranking — so under in=DIR's stub it is still the honest would_show=.
inline std::size_t mapKeepCount( std::size_t mapSymbols, int topK ) noexcept
{
    return std::min<std::size_t>( topK > 0 ? std::size_t( topK ) : mapSymbols, mapSymbols );
}

// The rank order the map's rows are drawn from: (rank desc, id asc) — the id tie-break makes the top-K deterministic — less
// the rows the map never prints, with the map scope's code-first pick (MapAnnotations::codeFirstRows) applied to the kept
// prefix; `dataSecCut` is that pick's disclosure.
struct RankedMapRows
{
    std::vector<NodeId> order;
    DataSectionsCut     dataSecCut;

    // the rows inside the top-K cut: the first `keep` of the order, none under the stub (whose order is empty)
    std::span<const NodeId> kept( std::size_t keep ) const noexcept
    {
        return { order.data(), std::min( keep, order.size() ) };
    }
};

// Not run under in=DIR's stub (planMap): the stub prints no symbol row, so the radix sort over every symbol would order rows
// nobody prints, and the stub's order stays empty.
inline RankedMapRows rankMapRows( const IngestResult& ing, const std::vector<float>& rank, const MapAnnotations& ann, std::size_t keep )
{
    RankedMapRows ranked;
    ranked.order.resize( ing.symbols.size() );
    for( NodeId i = 0; i < ranked.order.size(); ++i )
    {
        ranked.order[ i ] = i;
    }
    sortutil::radixSortByScoreDescId( ranked.order, rank );
    dropUnmappedRows( ing, ranked.order );
    ASSUME( keep <= ranked.order.size(), "mapKeepCount caps keep at mapSymbolCount, the rows dropUnmappedRows leaves" );
    if( ann.codeFirstRows )
    {
        ranked.dataSecCut = codeFirstKeep( ing, ranked.order, keep );   // rewrites the kept prefix; the size is unchanged
    }
    return ranked;
}

// The order a map's rows are WRITTEN in. Selection is always rank-based (the top-K membership never changes); only the emit
// order moves. Decided once, and every order-dependent choice downstream — the bucket order, order=, where the inventory
// tier sits — reads this one value.
enum class MapEmitOrder : std::uint8_t
{
    ImportantFirst,      // rank order (the default)
    Stable,              // --stable: PATH / symbol-id order, so re-running on a slowly-changing repo keeps a byte-identical
                         // PREFIX → free provider KV-cache hits. Takes precedence over --most-important-last.
    ImportantLast,       // --most-important-last: the highest-rank file/symbol LAST (some models weight end-of-context more)
    ImportantLastAuto,   // T3: the fill-aware auto flip to important-last
};

// T3: fill-aware auto important-last. A PURE function of the map's modelled tokens (itself a pure function of the kept symbol
// set) → deterministic, byte-identical run-to-run. Only engages when the caller opted in (autoOrder) AND neither --stable nor
// an explicit --most-important-last already decided the order — an explicit flag always wins, auto-order never overrides a
// user's stated intent. Does NOT trigger on the small default map (test/fixture est_tokens=619, src/ ~10.6K — both far under
// the ~16K threshold) so the golden output is unchanged.
// T3 note: the decision keys off the MAP's own estimate, NOT the payload — the fill-order heuristic reasons about the map that
// gets reordered; the appended <bodies>/<sigs>/<src> blocks are emitted after and cannot be reordered, so they must not shift
// the map's primacy/recency decision.
// The caller's order flags, as asked; decideMapEmitOrder turns them into the one MapEmitOrder everything downstream reads.
struct MapOrderRequest
{
    bool stable            = false;   // --stable
    bool mostImportantLast = false;   // --most-important-last
    bool autoOrder         = false;   // T3: the caller opted into the fill-aware flip
};

inline MapEmitOrder decideMapEmitOrder( const MapOrderRequest& asked, std::size_t mapEstTokens ) noexcept
{
    if( asked.stable )
    {
        return MapEmitOrder::Stable;
    }
    if( asked.mostImportantLast )
    {
        return MapEmitOrder::ImportantLast;
    }
    return ( asked.autoOrder && mapEstTokens > kFillOrderThreshold ) ? MapEmitOrder::ImportantLastAuto : MapEmitOrder::ImportantFirst;
}

// What each emit order means downstream, as data: its order= spelling, whether the rank order is REVERSED (important-last),
// and whether the map is --stable's byte-stable PREFIX — path/id order, no k= on a row, lens= in place of est_tokens= on <r>,
// and the volatile stats moved to a trailing comment. Every one of those choices reads this trait, never the --stable flag.
// order= marker: T3's auto-flip must be OBSERVABLE, not a silent behaviour change — "important-last(auto:fill)" is distinct
// from the explicit "important-last" so a reader (or a diff) can tell the ordering was the fill-aware heuristic, not a
// requested flag.
struct MapEmitOrderTraits
{
    const char* orderAttr;
    bool        importantLast;
    bool        stablePrefix;
};

// A switch with no default: -Werror=switch makes a new MapEmitOrder a compile error until it has its traits here.
inline MapEmitOrderTraits emitOrderTraits( MapEmitOrder emitOrder ) noexcept
{
    switch( emitOrder )
    {
        case MapEmitOrder::ImportantFirst:    return { .orderAttr = "important-first", .importantLast = false, .stablePrefix = false };
        case MapEmitOrder::Stable:            return { .orderAttr = "stable", .importantLast = false, .stablePrefix = true };
        case MapEmitOrder::ImportantLast:     return { .orderAttr = "important-last", .importantLast = true, .stablePrefix = false };
        case MapEmitOrder::ImportantLastAuto: return { .orderAttr = "important-last(auto:fill)", .importantLast = true, .stablePrefix = false };
    }
    UNREACHABLE( "a MapEmitOrder outside its four enumerators" );
}

// Puts the rank-ordered file groups in the emit order: --stable sorts files by path and rows by symbol id (== file+line
// order); important-last reverses both. Order-only; the det-gate still holds.
inline void putMapGroupsInEmitOrder( const IngestResult& ing, MapEmitOrder emitOrder, std::vector<std::vector<NodeId>>& buckets,
                                     std::vector<std::uint32_t>& fileOrder )
{
    const MapEmitOrderTraits traits = emitOrderTraits( emitOrder );
    if( traits.stablePrefix )
    {
        std::sort( fileOrder.begin(), fileOrder.end(), [ & ]( std::uint32_t a, std::uint32_t b ) { return ing.files[ a ] < ing.files[ b ]; } );
        for( std::vector<NodeId>& b : buckets )
        {
            std::sort( b.begin(), b.end() );
        }
    }
    else if( traits.importantLast )
    {
        std::reverse( fileOrder.begin(), fileOrder.end() );
        for( std::vector<NodeId>& b : buckets )
        {
            std::reverse( b.begin(), b.end() );
        }
    }
}

// The printed rows grouped by file. Files are ordered by their best (first-seen) rank, and two row sets are decided over that
// rank-ordered grouping BEFORE it is put in the emit order: MAP-STEM's one reserved stem-namesake row per shown file (added
// to the buckets, after the kept rows) and the D7 inventory over the files the kept rows did NOT reach. Not run under the stub
// (planMap), whose groups stay empty: no files-sized bucket allocation, no fill loop.
struct MapFileGroups
{
    std::vector<std::vector<NodeId>> buckets;     // per file id: its printed rows, in emit order
    std::vector<std::uint32_t>       fileOrder;   // the printed <f> groups, in emit order
    MapStemPick                      stemPick;
    MapInventory                     inventory;
};

template <class PathRel>
inline MapFileGroups groupMapRowsByFile( const IngestResult& ing, const MapAnnotations& ann, std::span<const NodeId> kept, MapEmitOrder emitOrder,
                                         const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets, const PathRel& pathRel )
{
    MapFileGroups groups;
    groups.buckets.resize( ing.files.size() );
    std::vector<char> shownFile( ing.files.size(), 0 );   // exactly the printed <f> groups
    for( const NodeId id : kept )
    {
        const std::uint32_t f = ing.symbols[ id ].fileId;
        if( !shownFile[ f ] )
        {
            shownFile[ f ] = 1;
            groups.fileOrder.push_back( f );
        }
        groups.buckets[ f ].push_back( id );
    }
    groups.stemPick = pickMapStemRows( ing, ann, groups.buckets, groups.fileOrder );
    if( mapInventoryWanted( ing, ann ) )
    {
        groups.inventory = computeMapInventory( ing, outOff, outTargets, shownFile, pathRel );
    }
    putMapGroupsInEmitOrder( ing, emitOrder, groups.buckets, groups.fileOrder );
    return groups;
}

// The header's honesty gauges, counted once. Each one decides BOTH its header attribute (absent at 0) and, on the XML map,
// the legend clause that defines it — the two can no longer disagree on whether the gauge fired.
// ambiguous = the resolver guessed among >1 in-repo def (read source); unresolved = the callee name IS defined in-repo but
// EVERY def was language-filtered — a plausibly-internal, cross-language-filtered edge (NOT counted for genuine externals like
// stdlib/third-party, whose name has no in-repo def at all).
struct MapHonestyGauges
{
    std::size_t ambiguous           = 0;   // calls the resolver could not pin to one target
    std::size_t unresolved          = 0;   // calls to an in-repo name, all defs lang-filtered
    std::size_t localityPinned      = 0;   // Phase 4: calls the locality prior ALONE pinned
    std::size_t external            = 0;   // Phase 5: calls refused as bound outside the tree
    std::size_t declined            = 0;   // calls tier 3 declined: no edge, and no guess
    std::size_t declinedByGate      = 0;   // of declined, the builtin-method name gate's
    std::size_t declinedByStdMember = 0;   // of declined, the standard-member gate's
    std::size_t declinedInert       = 0;   // of declined, the Elixir call candidates inside inert quote AST (#380)
    std::size_t extentSuspectSyms   = 0;   // definitions carrying extent_suspect= (src/extentsuspect.h)
    std::size_t macroBlankedFiles   = 0;   // files whose symbols come from a member-macro re-parse (src/macroreparse.h)
    std::size_t nestRefusedFiles    = 0;   // #157: files the nesting guard refused
};

// The graph's resolver counters as an emitter receives them (graph.h g.ambOut / unresolvedOut / locPinOut / declinedOut and
// the call totals); nullptr ⇒ never measured, which reads as zero (counterTotal).
struct MapResolverCounters
{
    const std::vector<std::uint32_t>* ambOut              = nullptr;
    const std::vector<std::uint32_t>* unresolvedOut       = nullptr;
    const std::vector<std::uint32_t>* locPinOut           = nullptr;
    const std::vector<std::uint32_t>* declinedOut         = nullptr;
    std::size_t                       externalCalls       = 0;
    std::size_t                       gateDeclinedCalls   = 0;
    std::size_t                       stdMemberDeclined   = 0;
    std::size_t                       inertDeclinedCalls  = 0;
};

inline MapHonestyGauges countMapHonestyGauges( const IngestResult& ing, const MapResolverCounters& c )
{
    std::size_t extentSuspect = 0;
    for( const Symbol& sym : ing.symbols )
    {
        extentSuspect += sym.extentSuspect != 0 ? 1u : 0u;
    }
    return MapHonestyGauges{ .ambiguous           = counterTotal( c.ambOut ),
                             .unresolved          = counterTotal( c.unresolvedOut ),
                             .localityPinned      = counterTotal( c.locPinOut ),
                             .external            = c.externalCalls,
                             .declined            = counterTotal( c.declinedOut ),
                             .declinedByGate      = c.gateDeclinedCalls,
                             .declinedByStdMember = c.stdMemberDeclined,
                             .declinedInert       = c.inertDeclinedCalls,
                             .extentSuspectSyms   = extentSuspect,
                             .macroBlankedFiles   = macroBlankedFileCount( ing ),
                             .nestRefusedFiles    = ing.crawlSkips.nestRefusedFiles };
}

// Whether in=DIR's stub (MapAnnotations::stubSymbols) replaces the symbol rows. The XML map honours it; the JSON map has no
// stub spelling and always prints its rows. Named once, at the planMap call, so neither dialect re-reads the flag.
enum class MapStubPolicy : std::uint8_t
{
    HonourAnnotation,
    AlwaysPrintRows,
};

// WHAT a map prints, decided once for both dialects (planMap): the row cap, the rank order, the byte model, the emit order,
// the file groups, the honesty gauges and the shown= count. Each dialect then only spells the plan.
struct MapPlan
{
    bool             stubbed     = false;   // C1-b: in=DIR's stub prints no symbol row (MapStubPolicy)
    std::size_t      symbolCount = 0;       // symbols=: the symbols the map ranks (mapSymbolCount), counted once per map
    std::size_t      keep        = 0;       // the top-K cut; under the stub, the would_show= it would have printed
    RankedMapRows    ranked;                // empty under the stub
    TokenEstimate    mapEst;                // the byte MODEL: the T3 order oracle and the bytes/token rate (§H7)
    MapEmitOrder     emitOrder   = MapEmitOrder::ImportantFirst;
    MapFileGroups    groups;                // empty under the stub
    MapHonestyGauges gauges;
    std::size_t      shown       = 0;       // shown=: the kept rows plus the stem rows; 0 under the stub

    // the rows inside the top-K cut (none under the stub)
    std::span<const NodeId> kept() const noexcept { return ranked.kept( keep ); }
};

template <class PathRel>
inline MapPlan planMap( const IngestResult& ing, const std::vector<float>& rank, const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets,
                        const MapAnnotations& ann, int topK, const MapOrderRequest& asked, const MapResolverCounters& counters, MapStubPolicy stubPolicy,
                        const PathRel& pathRel )
{
    MapPlan plan;
    plan.stubbed     = stubPolicy == MapStubPolicy::HonourAnnotation && ann.stubSymbols;
    plan.symbolCount = mapSymbolCount( ing );
    plan.keep        = mapKeepCount( plan.symbolCount, topK );
    if( !plan.stubbed )
    {
        plan.ranked = rankMapRows( ing, rank, ann, plan.keep );
    }
    // T1/§H7: the byte MODEL. It decides the T3 emit order (which has to be decided before any byte exists — see §H7 at
    // estimateTokens) and supplies the language-weighted bytes/token RATE, the half of it that is actually measured. It no
    // longer REPORTS the size: each dialect measures est_tokens from its emitted bytes, because a model of the symbol set cannot
    // see --metrics decoration or an appended payload. C1-b: under the stub the estimate is taken over no rows.
    plan.mapEst    = estimateTokens( ing, plan.ranked.order, plan.kept().size(), outOff, outTargets );
    plan.emitOrder = decideMapEmitOrder( asked, plan.mapEst.tokens );
    // Stable is the one order whose traits carry stablePrefix (emitOrderTraits), so every downstream --stable choice that reads
    // the trait reads exactly the flag the caller passed.
    ASSUME( ( plan.emitOrder == MapEmitOrder::Stable ) == asked.stable, "decideMapEmitOrder returns Stable exactly when --stable was asked" );
    if( !plan.stubbed )
    {
        plan.groups = groupMapRowsByFile( ing, ann, plan.kept(), plan.emitOrder, outOff, outTargets, pathRel );
    }
    plan.gauges = countMapHonestyGauges( ing, counters );
    plan.shown  = plan.stubbed ? 0 : plan.keep + plan.groups.stemPick.rows.size();
    ASSUME( !plan.stubbed || ( plan.ranked.order.empty() && plan.groups.fileOrder.empty() && plan.groups.inventory.entries.empty() ),
            "the stub ranks and groups no row, so no kept-row legend clause and no <f> group can fire under it" );
    return plan;
}

// The per-symbol facts a map row may print, gathered once from the emitter's parameters. Read-only; a nullptr source means
// that attribute is never printed.
struct MapRowSources
{
    const std::vector<float>&         rank;
    const std::vector<std::uint32_t>& outOff;
    const std::vector<NodeId>&        outTargets;
    const std::vector<std::uint8_t>*  outProv;
    const std::vector<float>*         outConf;     // #672: Graph::outConf, conf= beside prov="split"; nullptr ⇒ none
    const std::vector<std::uint8_t>*  outNameOnly;
    const std::vector<std::uint32_t>* ambOut;
    const std::vector<std::uint32_t>* locPinOut;
    const SparseLabels*               bind;
    MapEmitOrder                      emitOrder;   // k= is absent on --stable's byte-stable prefix (emitOrderTraits().stablePrefix)
    bool                              metrics;     // --metrics: the descriptive Q-compute attributes
    const std::vector<std::uint32_t>* fanIn;
    const std::vector<std::uint32_t>* cbo;
    const std::vector<std::uint8_t>*  tested;
    const std::vector<std::uint32_t>* lcom4;
    const std::vector<std::uint32_t>* amp;
    const std::vector<TangleBlockFacts>* tangleBlocks;   // IngestResult::tangleBlocks: the tangle= score's block cap
    const DensityTable*               density = nullptr;   // --metrics: dens= for the printed rows (density.h)
};

// ── the XML map's legend, as its ordered clause groups ───────────────────────────────────────────────────────────────
// §H7: the legend is COMPOSED into a string rather than streamed, because est_tokens can only be written once the document it
// describes has been measured (PHASE 2 in serialize()) and the legend's own bytes are part of what it describes. Every clause
// after the opening dictionary follows one rule: it is appended ONLY when the document carries what it defines, so a map with
// nothing to disclose keeps every byte of the legend.

// The opening dictionary. The prov= clause is appended ONLY under --scip (outProv present) so the default header stays
// byte-identical to the pre-overlay output (no golden churn); prov="scip" marks a SCIP-pinned precise edge.
// §A8.7: shown= (in the stats comment) counts overload-MERGED rows individually — rows + Σ(overloads-1) == shown — and
// overloads= (overloadsAttr()) is defined here, the one clause that closes that arithmetic for a reader who has only the map.
// #672: the conf= reading rides inside the prov= clause, and only on a graph that kept a split arm's mean (Graph::outConf).
inline constexpr std::string_view kMapConfLegendToken =
    " conf=split-arm's-mean-site-confidence(tier*deboosts/arms;an-x=-row:the-lowest;compare-splits,NOT-a-probability;none:listed-by-name,never-weighted)";
inline std::string mapOpeningLegend( bool withProv, bool withConf = false )
{
    std::string legend = withProv
        ? "<!-- ripwire v1 t=fn|method|cls|struct|iface|var|sec|macro(#define;degraded:body-is-replacement-text,edges-cross-expansion) p=path layer=arch-layer(opt) n=name sc=enclosing-scope(absent-if-unscoped;the-full-id-is-p::sc::n-with-p=-from-the-enclosing-f,and-expand/callers/impact/uses-accept-it) k=rank c=call amb=ambiguous-calls(read-source) lpin=calls-pinned-by-locality-prior-alone(a-disclosed-guess;read-source;absent-if-0) overloads=N-same-name-defs-merged-into-this-row(absent-if-1;shown=counts-them-individually,so-rows+sum(overloads-1)=shown) prov=per-EDGE-confidence(orthogonal-to-k):scip(index-pinned;precise)|binding(cross-lang-FFI)|import(ES-named-import;module+export-named)|split(one-arm-of-a-k-way-pick;read-source;these-are-the-edges-amb=-counts)|final-segment(last-name-match;namespace-unchecked)(absent=uniquely-resolved-name-based)@CONF@ hdr:unresolved=calls-with-no-edge-and-no-proof-of-an-outside-target(every-same-named-def-lang-incompatible-or-out-of-the-language-lookup) (edges heuristic) hdr:locality_pinned=sum-of-lpin(absent-if-0) hdr:external=calls-refused-as-bound-outside-the-tree-ON-PROOF(builtin/global/predeclared/C-library-name-without-in-repo-evidence,outside-import/use,super-past-the-tree;no-edge;absent-if-0) r:est_tokens=hdr-copy(none-if-stable) -->"
        : "<!-- ripwire v1 t=fn|method|cls|struct|iface|var|sec|macro(#define;degraded:body-is-replacement-text,edges-cross-expansion) p=path layer=arch-layer(opt) n=name sc=enclosing-scope(absent-if-unscoped;the-full-id-is-p::sc::n-with-p=-from-the-enclosing-f,and-expand/callers/impact/uses-accept-it) k=rank c=call amb=ambiguous-calls(read-source) lpin=calls-pinned-by-locality-prior-alone(a-disclosed-guess;read-source;absent-if-0) overloads=N-same-name-defs-merged-into-this-row(absent-if-1;shown=counts-them-individually,so-rows+sum(overloads-1)=shown) hdr:unresolved=calls-with-no-edge-and-no-proof-of-an-outside-target(every-same-named-def-lang-incompatible-or-out-of-the-language-lookup) (edges heuristic) hdr:locality_pinned=sum-of-lpin(absent-if-0) hdr:external=calls-refused-as-bound-outside-the-tree-ON-PROOF(builtin/global/predeclared/C-library-name-without-in-repo-evidence,outside-import/use,super-past-the-tree;no-edge;absent-if-0) r:est_tokens=hdr-copy(none-if-stable) -->";
    if( const std::size_t at = legend.find( "@CONF@" ); at != std::string::npos )
    {
        legend.replace( at, 6, withConf ? kMapConfLegendToken : std::string_view() );
    }
    return legend;
}

// MODULE-SCOPE OWNERS (issue #60): the t="modscope" kind's reading, ONLY when the corpus actually has one — a corpus with no
// file-scope call keeps every byte of this legend, which is what kept test/printf_parity.manifest's --pack-signatures and
// --around hashes and every est_tokens ceiling where they were.
inline std::string_view moduleScopeLegend( const IngestResult& ing ) noexcept
{
    for( const Symbol& sym : ing.symbols )
    {
        if( sym.kind == SymKind::ModuleScope )
        {
            return kModScopeMapLegend;
        }
    }
    return {};
}

// lane L6: a <c via="impl"> edge's reading, over the rows WRITTEN (fix round 1, N1): only when a kept row or an inventory entry
// has a one-implementor edge — never because one exists elsewhere in the graph.
inline std::string keptImplEdgeLegend( const std::vector<std::uint32_t>& outOff, const std::vector<std::uint8_t>* outProv,
                                       std::span<const NodeId> kept, std::span<const NodeId> inventoryEntries )
{
    if( outProv == nullptr )
    {
        return {};
    }
    if( markedOutAny( outOff, *outProv, kept, kProvImpl ) || markedOutAny( outOff, *outProv, inventoryEntries, kProvImpl ) )
    {
        return "<!-- c:via=impl:the-one-implementor-in-the-tree-of-the-receiver's-interface/trait/abstract-type-owns-the-callee(an-outside-or-macro-made-one-may-exist) -->";
    }
    return {};
}

// honesty-small-068: the Go named-type kinds' clause; index-alias-const: a C++ (and .h) alias or function-type row
// (LangFacts::aliasTargetDefs) reads its own clause, so neither language's row is explained by the other's. Each only when
// the corpus has such a row.
inline std::string typeKindLegend( const IngestResult& ing )
{
    const auto namedTypeKind = []( const Symbol& sym ) { return sym.kind == SymKind::NamedType || sym.kind == SymKind::Alias || sym.kind == SymKind::FuncType; };
    std::string clauses;
    if( std::any_of( ing.symbols.begin(), ing.symbols.end(), [ & ]( const Symbol& sym ) { return namedTypeKind( sym ) && !langFacts( sym.lang ).aliasTargetDefs; } ) )
    {
        clauses += kNamedTypeMapLegend;
    }
    if( std::any_of( ing.symbols.begin(), ing.symbols.end(), [ & ]( const Symbol& sym ) { return namedTypeKind( sym ) && langFacts( sym.lang ).aliasTargetDefs; } ) )
    {
        clauses += kCppAliasMapLegend;
    }
    return clauses;
}

// Which legend clause defines which gauge, as data: a clause is charged only to the map whose header carries its gauge (> 0).
struct GaugeClause
{
    std::size_t MapHonestyGauges::* gauge;
    std::string_view                clause;
};

inline std::string gaugeLegend( const MapHonestyGauges& gauges, std::span<const GaugeClause> table )
{
    std::string clauses;
    for( const GaugeClause& row : table )
    {
        if( gauges.*row.gauge > 0 )
        {
            clauses += row.clause;
        }
    }
    return clauses;
}

// The parse-honesty gauges' clauses: EXTENT HONESTY (src/extentsuspect.h; the row and the header reading), MEMBER-MACRO
// RE-PARSE (src/macroreparse.h) and #157's nest_refused=.
inline constexpr GaugeClause kParseHonestyClauses[] = {
    { &MapHonestyGauges::extentSuspectSyms, kExtentSuspectRowLegend },
    { &MapHonestyGauges::extentSuspectSyms, kExtentSuspectHdrLegend },
    { &MapHonestyGauges::macroBlankedFiles, kMacroBlankedHdrLegend },
    { &MapHonestyGauges::nestRefusedFiles, kNestRefusedMapLegend },
};

// The tier-3 decline clauses: declined=, then the builtin-method gate's, the standard-member gate's and the Elixir quote's share.
inline constexpr GaugeClause kDeclineClauses[] = {
    { &MapHonestyGauges::declined, kDeclinedMapLegend },
    { &MapHonestyGauges::declinedByGate, kDeclinedGateMapLegend },
    { &MapHonestyGauges::declinedByStdMember, kDeclinedStdMapLegend },
    { &MapHonestyGauges::declinedInert, kInertDeclinedMapLegend },
};

// M20: the seeded-verb clause, emitted only on a seeded map (see MapAnnotations::SeedDisclosure).
inline std::string seedLegend( const MapAnnotations::SeedDisclosure& seed )
{
    if( seed.of.empty() )
    {
        return {};
    }
    std::string clauses = "<!-- of= is the resolved SEED this neighbourhood is centred on; depth= call hops walked and fanout= "
                          "neighbours kept per hop are its whole boundary, so a row's absence means outside them, not nonexistent. "
                          "defs= (only when >1) = that NAME has N definitions and the most specific one was walked (a stated language first, else kind, the "
                          "repo's majority language on a kind tie, then path order: a CODE definition before a doc heading or config key, and a C/C++ declaration without a body yields to "
                          "the first bodied definition of its scope in that order); qualify with "
                          "file:name or @FILE:LINE to pick another. -->";
    if( seed.reflang != nullptr )   // D4: the FULL dialect's definition for the anchor pair — legendcoveragecheck (A) flags the --legend=full row when the seed stanza is silent,
    {
        clauses += std::string( "<!-- reflang=" ) + seed.reflang + ": the language this answer anchored to; reflang-origin=" + seed.reflangOrigin
            + ": explicit (the @lang typed), context (the file asked from), client (the editor's languageId) or corpus (the repo's majority language "
              "broke a same-kind tie for the front; next= lists every definition). -->";   // charged only when the row carries the attributes (seedBiteLegend's rule); kept short, the verb dict defines the pair in full
    }
    clauses += seedBiteLegend( seed );   // C2: charged only on a run whose root carries a bite attribute (the at= rule)
    // H1: charged only on a run whose root carries unproven_defs= — the same rule, and part of the head est_tokens prices.
    clauses += unprovenDefsVerbComment( UnprovenDefsVerb::Around, seed.unprovenDefs > 0, "<!-- ripwire around: " );
    return clauses;
}

// How THIS map was produced (MapAnnotations and the run's flags), one clause per annotation the root or header carries.
inline std::string runAnnotationLegend( const IngestResult& ing, const MapAnnotations& ann, std::string_view rootArg, bool metrics )
{
    std::string clauses;
    // R-E fix (2026-08-19): root= was added to <r> with nothing defining it — legendcoveragecheck's arm (A) named it on nine
    // roster verbs at once (the default map, --around, and every map-* variant share this legend). Spelled in THIS legend's
    // own key=meaning dialect rather than as the prose sentence graphlegend.h's kRootRelPathsLegend carries: the map legend is
    // the one first screen every run pays for, and its whole style is one compact token per attribute. Conditional, so a
    // multi-root map — which emits no root= — stays byte-identical and no golden moves for a document the clause would not describe.
    if( !rootArg.empty() )
    {
        clauses += "<!-- r:root=crawl-root-every-p=-is-relative-to(single-root-only;absent=>p=is-the-raw-ingest-path) -->";
    }
    if( ann.churnWindow != nullptr )
    {
        clauses += churnRankLegendFor( ann.churnRankLabel ); // §A9.6 / P0-4, churn-only (see the constants)
        if( ann.scopedRecent != nullptr )
        {
            clauses += kRecentScopeLegendOpen;   // C1-b: in=DIR — the scoped block, its page, and the map stub (present-only)
            clauses += kNextLegendClause;
            clauses += kRecentScopeLegendClose;
        }
    }
    // §B2.1: the same treatment for authority/hub/rrf. Mutually exclusive with the churn arm by construction (main.cpp fills
    // exactly one of the two fields), and null on the default pagerank map ⇒ zero bytes there.
    if( const char* rbLegend = rankByLegendFor( ann.rankByLabel ) )
    {
        clauses += rbLegend;
    }
    clauses += seedLegend( ann.seed );
    if( metrics )
    {
        clauses += kMetricsLegend; // §B7.3, metrics-only (ditto)
    }
    // Beyond the brief, found by the CA4 legend-coverage sweep: `at=` is the ONE root attribute the map can emit that no map
    // legend ever defined — §B7.1 fixed exactly this on the quality-delta screen and the map is the other surface that prints
    // it. Emitted only on the runs that carry the stamp (map-diff / churn), so the default map is untouched and the clause is
    // charged where the attribute is.
    if( ann.atStamp != nullptr && !ann.atStamp->empty() )
    {
        clauses += kAtStampLegend;
    }
    if( ann.maxTokensFit != nullptr )
    {
        clauses += kMaxTokensFitLegend; // §B13.4, --max-tokens-only (ditto)
        if( ann.maxTokensFit->isUnmeasured )
        {
            clauses += kMaxTokensUnmeasuredLegend;   // only on the degrade that sets it
        }
    }
    if( ing.crawlSkips.ignoredFiles > 0 || ing.crawlSkips.ignoredDirs > 0 )
    {
        clauses += kIgnoredLegend;   // §N6-C — charged to the map that carries it; see kIgnoredLegend
    }
    // L3 follow-up (CodeRabbit 4053600616): notes.h's ONE marker, spelled identically on every notes-surfacing emitter — absent
    // on a clean read (no sidecar, or every line parsed), so a map with nothing to disclose stays byte-identical to before this lane.
    if( ann.notesDegraded )
    {
        clauses += std::string( notes::kNotesDegradedComment );
    }
    return clauses;
}

// The row-selection steps' clauses, each charged to the map whose root or rows carry the attribute: the code-first pick's
// data_sections_cut=, MAP-STEM's stem="1" (the rule the run selected) and stem_cut=, and D7's <inv>.
inline std::string rowSelectionLegend( const DataSectionsCut& dataSecCut, const MapFileGroups& groups )
{
    std::string clauses;
    if( dataSecCut.cut > 0 )
    {
        clauses += kDataSectionsCutLegend;
    }
    if( !groups.stemPick.rows.empty() )
    {
        clauses += mapStemTightOn() ? kMapStemLegend : kMapStemLooseLegend;
    }
    if( groups.stemPick.cut > 0 )
    {
        clauses += kMapStemCutLegend;
    }
    if( groups.inventory.active )
    {
        clauses += kMapInventoryLegend;
    }
    return clauses;
}

// FE-B: the readings of a <c> row's via="name", via="link" and anchor="missing", in the map's short spelling (graphlegend.h
// kViaNameLegend carries the long one) — each exactly when a kept row may print it (over-approximated by merged overloads,
// which print one member's edges). via="name"'s clause also defines a merged row's x=. None is written under the compact
// posture (viaLegendStripped), whose rewrite strips them (compactlegend.h) and whose element-qualified via/x rows restate
// them: the --max-tokens fit then prices what is delivered.
inline std::string keptNameEdgeLegend( const std::vector<std::uint32_t>& outOff, const std::vector<std::uint8_t>* outNameOnly,
                                       std::span<const NodeId> kept, bool viaLegendStripped )
{
    std::string clauses;
    if( outNameOnly == nullptr || viaLegendStripped )
    {
        return clauses;
    }
    if( namesOnlyOutAny( outOff, *outNameOnly, kept ) )
    {
        clauses += kMapViaNameLegend;
    }
    if( markedOutAny( outOff, *outNameOnly, kept, kEdgeLink ) )
    {
        clauses += kMapViaLinkLegend;
    }
    if( markedOutAny( outOff, *outNameOnly, kept, 0x80 ) )
    {
        clauses += kMapAnchorMissLegend;
    }
    return clauses;
}

// ── the XML map's header comment and root tag ────────────────────────────────────────────────────────────────────

// C1 DRIFT FIX (Round C lane B, found by re-reading this header's own output). `precise=` means "how many out-edges a SCIP
// index PINNED", emitted ONLY under --scip. Both were true when outProv held only {0, 1}. A4-R5 then added value 2 (an FFI
// binding edge) and a `v ? 1 : 0` counter silently began reporting binding edges as SCIP-precise: ripwire's own default map,
// with no --scip anywhere, printed `precise=3` for 3 FFI binding edges, which is the exact "a surface that quietly guesses"
// shape docs/ARCHITECTURE.md §4 forbids. It is load-bearing because C1 adds value 3, which would have inflated the same number
// by every split edge in the corpus. The counter names ONE value, and the attribute is absent at zero (the tool-wide
// absent-if-0 convention lpin=/external=/locality_pinned= follow) so a run with no overlay says nothing rather than saying
// `precise=0` about a measurement it never made.
inline std::size_t scipPinnedEdgeCount( const std::vector<std::uint8_t>* outProv ) noexcept
{
    return outProv ? std::size_t( std::count( outProv->begin(), outProv->end(), std::uint8_t( 1 ) ) ) : 0;
}

// What the run covered and what it left out, as the counts both dialects' headers state. Every one is ABSENT at 0 in both
// spellings, so a default run over a tree with nothing to disclose stays byte-identical; each count's presence rule is decided
// here, once, and the renderers only test > 0.
struct MapCoverageFacts
{
    std::size_t scipPinnedEdges = 0;   // precise=: the out-edges a SCIP overlay pinned (scipPinnedEdgeCount)
    std::size_t multiRootCount  = 0;   // roots=: the workspace's roots — 0 on a single root (A13: only N≥2 is stated)
    std::size_t skippedOversize = 0;   // skipped_oversize=: files the crawl dropped for a per-file size ceiling (§P0.5d)
};

inline MapCoverageFacts mapCoverageFacts( const IngestResult& ing, const std::vector<std::uint8_t>* outProv ) noexcept
{
    return MapCoverageFacts{ .scipPinnedEdges = scipPinnedEdgeCount( outProv ),
                             .multiRootCount  = ing.rootLabels.size() >= 2 ? ing.rootLabels.size() : 0,
                             .skippedOversize = ing.skippedOversize.size() };
}

// The XML header's coverage attributes after the parse-honesty gauges, composed once per map.
inline std::string renderMapCoverageAttrs( const IngestResult& ing, const MapCoverageFacts& c, const MapAnnotations& ann )
{
    std::string attrs;
    if( c.scipPinnedEdges > 0 )
    {
        attrs += " precise=" + std::to_string( c.scipPinnedEdges );   // only when a SCIP overlay pinned something
    }
    // Multi-root workspace (A13): `roots=N` joins the header gauges and a `<root label= p=/>` prologue opens <r>.
    if( c.multiRootCount > 0 )
    {
        attrs += " roots=" + std::to_string( c.multiRootCount );
    }
    // D6: --map-diff's teleport-seed file count, ONLY when the caller passes changedCount (nullptr for every non-map-diff
    // caller ⇒ zero token cost, byte-identical golden map). A clean tree reports "changed=0" so the caller can see the
    // teleport degraded to uniform without shelling out to git a second time — that map is otherwise byte-identical to the
    // plain default map.
    if( ann.changedCount )
    {
        attrs += " changed=" + std::to_string( *ann.changedCount );
    }
    // §P0.5d: how many otherwise-indexable files the crawl dropped for exceeding a per-file size ceiling — --max-file-size, or
    // (§B13.1) the .json lane's fixed 256 KB config ceiling that --max-file-size does not raise. `--max-file-size=8K` dropped
    // ~296 of ~759 files on this repo and files= reported the survivors as if they WERE the corpus.
    if( c.skippedOversize > 0 )
    {
        attrs += " skipped_oversize=" + std::to_string( c.skippedOversize );
    }
    attrs += buildMemoryStopAttr( ing, false ) + buildMemoryPeakAttr( ing, false );   // #350, empty unless the memory guard stopped the ingest or the peak passed the limit
    attrs += buildUnindexedAttr( ing.crawlSkips );    // §L1: the LANGUAGES this build could not read at all
    attrs += buildIgnoredAttr( ing.crawlSkips );      // §N6-C, empty unless the ignore rules cut something
    attrs += buildEscapedRootAttr( ing.crawlSkips );  // §SEC1, empty unless a symlink left the root
    // M1 — the UNTRACKED files left out of a build/ the crawl entered because git tracks files under it (model.h
    // CrawlSkips::untrackedBuild): absent at zero; defined in the --skipped legend (kUntrackedBuildLegend) and the compact legend.
    attrs += presentCountAttr( "untracked_build", ing.crawlSkips.untrackedBuildFiles );
    return attrs;
}

// The XML header's budget attributes, right after the coverage ones: --max-tokens' asked count and the byte ceiling it became.
inline std::string mapFitAttrs( const MapAnnotations& ann )
{
    std::string attrs;
    // §B13.4: --max-tokens=N asked for a TOKEN count and got a BYTE ceiling. Both numbers, on the map that was shaped by them,
    // so the ~10% the headroom leaves unused is a disclosed fact rather than a silent one. §F5: over_ceiling=1 rides the same
    // attr — a cap that can be overshot is not a cap, so where the map's fixed floor cannot fit inside fit_bytes the map states
    // that instead of quietly exceeding it. See MapAnnotations::MaxTokensFit for the four ways the cap was breached and why
    // the label is monotone.
    if( const MapAnnotations::MaxTokensFit* fit = ann.maxTokensFit )
    {
        attrs += " max_tokens=" + std::to_string( fit->askedTokens ) + " fit_bytes=" + std::to_string( fit->ceilingBytes );
        if( fit->isOverCeiling || fit->isUnmeasured )
        {
            attrs += " over_ceiling=1";
        }
        if( fit->isUnmeasured )
        {
            attrs += " fit_unmeasured=1";
        }
    }
    return attrs;
}

// The summary preamble: counts so the agent knows the map's scope + est size. §B14 — was `char stats[480]`, one new header
// attribute away from truncating (and a cut here deletes the trailing ` -->`, which turns the ENTIRE document into one
// unterminated comment). Composed on std::string, the margin question disappears.
struct MapStatsFacts
{
    const MapPlan&   plan;            // symbols=, shown=, the honesty gauges and order=
    std::size_t      files;
    std::size_t      edges;
    std::string_view coverageAttrs;   // renderMapCoverageAttrs + mapFitAttrs
};

inline std::string renderMapStats( const MapStatsFacts& f, std::size_t estTokens, bool estModelled )
{
    const auto gauge = []( std::string& out, std::string_view key, std::size_t value )
    {
        if( value > 0 )   // absent when 0 — zero bytes on a corpus where the gauge never fired
        {
            out += key;  out += std::to_string( value );
        }
    };
    const MapHonestyGauges& g = f.plan.gauges;
    std::string stats = "<!-- files=";
    stats += std::to_string( f.files );
    stats += " symbols=";    stats += std::to_string( f.plan.symbolCount );
    stats += " edges=";      stats += std::to_string( f.edges );
    stats += " shown=";      stats += std::to_string( f.plan.shown );
    stats += " est_tokens="; stats += std::to_string( estTokens );
    if( estModelled )
    {
        stats += " est_measured=0";   // the number beside it is the model (MapEstimate); absent ⇒ measured
    }
    stats += " ambiguous=";  stats += std::to_string( g.ambiguous );
    stats += " unresolved="; stats += std::to_string( g.unresolved );
    gauge( stats, " locality_pinned=", g.localityPinned );
    gauge( stats, " external=", g.external );                 // Phase 5
    gauge( stats, " declined=", g.declined );                 // tier-3 declines, after external= so no adjacency moves
    // The parse-honesty gauges follow the call-resolution family (ambiguous= .. declined=), in this order, so declined= stays
    // adjacent to external= and the resolver's gauges read as one contiguous run.
    gauge( stats, " extent_suspect_syms=", g.extentSuspectSyms );
    gauge( stats, " macro_blanked_files=", g.macroBlankedFiles );
    gauge( stats, " nest_refused=", g.nestRefusedFiles );     // #157: last of the parse-honesty gauges
    stats += f.coverageAttrs;
    stats += " order=";      stats += emitOrderTraits( f.plan.emitOrder ).orderAttr;
    stats += " -->";
    return stats;
}

// M20: the seeded-verb stanza on <r>, after root= and before the ranker attributes. Absent (and therefore byte-free) on every
// map that had no seed.
inline std::string seedRootAttrs( const MapAnnotations::SeedDisclosure& seed, std::vector<char>& esc )
{
    if( seed.of.empty() )
    {
        return {};
    }
    std::string h;
    h += " of=\"";      h += escapeXml( seed.of, esc );        h += "\"";
    h += " depth=\"";   h += std::to_string( seed.depth );     h += "\"";
    h += " fanout=\"";  h += std::to_string( seed.fanout );    h += "\"";
    if( seed.defs > 1 ) { h += " defs=\"";  h += std::to_string( seed.defs );  h += "\""; }
    h += unprovenDefsAttrXml( seed.unprovenDefs );   // H1: beside defs=, the rest of what the seed name resolved to
    h += seedBiteAttrs( seed );   // C2: each bound's BITE, right after the bound it qualifies (empty when neither bit)
    if( seed.reflang != nullptr )   // D4: after the bite pair, same slot logic — the anchor qualifies the whole seed stanza
    {
        h += " reflang=\""; h += seed.reflang;
        h += "\" reflang-origin=\""; h += seed.reflangOrigin; h += "\"";
        if( !seed.nextDefs.empty() )   // the corpus tie's pasteable follow-up, beside the disclosure it belongs to —
        {                              // the ONE next= builder the house keeps (nextverb.h, darkflags/docdrift precedents)
            h += nextAttrXml( nextFlag( "--defs=", seed.nextDefs ) );
        }
    }
    return h;
}

// What the <r> root tag states besides est_tokens: the provenance stamp in front, the row-selection disclosures behind.
struct MapRootFacts
{
    const MapAnnotations& ann;
    std::string_view      rootArg;
    const MapPlan&        plan;   // the byte-stable prefix (emit order), data_sections_cut= and stem_cut=
    bool                  isConfShed = false;   // #1101 review: shed="conf", a --max-tokens map that dropped conf= (mapShedsConf)
};

inline std::string renderMapRootTag( const MapRootFacts& r, std::size_t estTokens, bool estModelled, std::vector<char>& esc )
{
    const MapAnnotations& ann          = r.ann;
    const bool            stablePrefix = emitOrderTraits( r.plan.emitOrder ).stablePrefix;
    // r26-stamp Task A: ` at="..."` ONLY when the caller passed a non-empty stamp (--map-diff); every other caller passes
    // nullptr, so the hot default-map path pays a pointer compare, not a git call. at= stays FIRST — the `<r at="<sha>` byte
    // sequence gitstampcheck.sh pins is unchanged.
    std::string h = "<r";
    if( ann.atStamp != nullptr && !ann.atStamp->empty() ) { h += " at=\"";  h += *ann.atStamp;  h += "\""; }
    // R-E: after at= (so gitstampcheck's `<r at="<sha>` byte sequence is unmoved), same slot --grep uses right after its own
    // identifying attributes — the crawl root every <f p=…> below is now RELATIVE to.
    if( !r.rootArg.empty() ) { h += " root=\"";  h += escapeXml( r.rootArg, esc );  h += "\""; }
    h += seedRootAttrs( ann.seed, esc );
    // §A9.6: after at= (so gitstampcheck's `<r at="<sha>` byte sequence is unmoved) — see MapAnnotations.
    if( ann.churnWindow != nullptr ) { h += " rank_by=\"";  h += ann.churnRankLabel;  h += "\" window=\"";  h += escapeXml( *ann.churnWindow, esc );  h += "\""; }
    // §B2.1: the windowless rankers stamp the same attribute in the same slot. `else if` states the exclusivity the caller
    // guarantees, so a future edit that fills both cannot emit rank_by= twice.
    else if( ann.rankByLabel != nullptr ) { h += " rank_by=\"";  h += ann.rankByLabel;  h += "\""; }
    // §P8: est_tokens as a MACHINE-READABLE root attribute — a conformant parser may discard comments, so the number a
    // budget-aware caller most needs was unreachable from the comment alone. The SAME `estTokens` value (one estimator).
    // --stable omits it on the precedent of the k= rank attribute: --stable buys a byte-stable PREFIX, the root element is
    // that prefix, and est_tokens is globally volatile.
    if( !stablePrefix ) { char estAttr[ 40 ];  rw::formatTo( estAttr, sizeof( estAttr ), " est_tokens=\"{}\"", estTokens );  h += estAttr; }
    if( !stablePrefix && estModelled ) { h += " est_measured=\"0\""; }   // beside the number it qualifies (MapEstimate)
    // W2-F: LAST on the root, after est_tokens — the same placement rule counts_floor= follows, so no existing
    // attribute-ADJACENCY assertion in test/ can break on it. NOT suppressed under --stable: the iteration count is a property
    // of the CORPUS and the ranker, not of the run's size, and a byte-stable prefix that hides "this ranking is unfinished"
    // would be a cache optimisation buying silence.
    h += renderDisclosure( ann.prDisclosure, DiscloseAs::XmlAttrs );
    // H14 (capture-audit 2026-09-04): --stable's omissions, DECLARED. An agent reading a --stable map (which is what every MCP
    // `analyze` call gets) saw rows with no rank attribute and nothing saying the score exists elsewhere. lens= names what is
    // missing, so "absent" reads as "not served here", never as "not computed". Gate: test/mcpattrparitycheck.sh, whose lens=
    // arm also fails on a stale name.
    if( stablePrefix ) { h += " lens=\"k,est_tokens\""; }
    // L3 follow-up (CodeRabbit 4053600616): TRULY last, past every pre-existing attribute — same placement rule as lens= just
    // above, so no attribute-adjacency assertion in test/ can break on it.
    if( ann.notesDegraded ) { h += notes::kNotesDegradedAttr; }
    h += renderHistoryUnread( DiscloseAs::XmlAttrs );   // K51: absent unless the amp=/churn= walk could not be read
    // The code-first pick's swaps, last of all (the same placement rule as the two above): absent when nothing was swapped.
    if( const DataSectionsCut& cut = r.plan.ranked.dataSecCut; cut.cut > 0 )
    {
        h += " data_sections_cut=\"";  h += std::to_string( cut.cut );  h += "\"";
        h += nextAttrXml( dataSectionsNext( cut ) );
    }
    if( const std::size_t stemCut = r.plan.groups.stemPick.cut; stemCut > 0 )
    {
        h += " stem_cut=\"";  h += std::to_string( stemCut );  h += "\"";   // MAP-STEM: absent unless a --max-tokens fit left stem rows out
    }
    h += r.isConfShed ? kMapShedConfAttr : std::string_view();   // #1101 review: beside stem_cut=, the other thing a --max-tokens fit left out
    h += ">";   // K51: history_unread='s definition rides the leading legend (HISTORY-UNREAD-LEGEND), not behind this tag
    return h;
}

// ── the XML map's rows ───────────────────────────────────────────────────────────────────────────────────────────

// amb= (≤ 17 B) then lpin= (≤ 18 B), each absent when 0: "fast guessed K of this symbol's call targets — read source", then
// the disclosed locality pin (Phase 4). The cursor is the OUT POINTER, never a would-have-written length: lpin= is written AT
// the offset the first write ended, so a count an implementation computed rather than wrote would place it inside the
// half-written amb= attribute. Same defect class as BoundedAttrRun below.
inline std::string rowResolverGuessAttrs( const MapRowSources& src, NodeId id )
{
    char        ambs[ 48 ];  ambs[ 0 ] = '\0';
    char*       ap = ambs;
    char* const ae = ambs + sizeof( ambs );
    if( const std::uint32_t ambK = counterAt( src.ambOut, id ); ambK > 0 )
    {
        ap  = std::format_to_n( ap, ( ae - ap ) - 1, " amb=\"{}\"", ambK ).out;
        *ap = '\0';
    }
    if( const std::uint32_t lpinK = counterAt( src.locPinOut, id ); lpinK > 0 )
    {
        ap  = std::format_to_n( ap, ( ae - ap ) - 1, " lpin=\"{}\"", lpinK ).out;
        *ap = '\0';
    }
    return ambs;
}

// PageRank k= is GLOBALLY volatile (any edit perturbs every rank) → omitted on --stable's byte-stable prefix so the prefix stays
// byte-identical for unedited files (provider KV-cache hits). Default keeps k=.
inline std::string rowRankAttr( const MapRowSources& src, NodeId id )
{
    char kbuf[ 24 ];  kbuf[ 0 ] = '\0';
    if( !emitOrderTraits( src.emitOrder ).stablePrefix )
    {
        rw::formatTo( kbuf, sizeof( kbuf ), " k=\"{:.4f}\"", double( src.rank[ id ] ) );
    }
    return kbuf;
}

// A fixed attribute buffer that truncates the way snprintf did, byte for byte. A4-F8: snprintf returns the WOULD-HAVE-written
// length; on truncation `qp += ret` pushed qp PAST the end, then the next size_t(qe-qp) underflowed to a huge size → unbounded
// stack write. So every append is bound by the OUT POINTER, never by a would-have-written length: std::format_to_n's `out` is
// clamped to the n it was given on any implementation; its `size` is a would-have-written count an implementation can get
// wrong. n is (end-qp)-1 so the NUL always lands in bounds — snprintf's "at most S-1 characters plus a terminator".
//
// The obvious-looking rewrite — `qp = std::format_to_n( qp, qe - qp, ... ).out` — is WRONG, and wrong in a way no fixture
// catches: format_to_n( p, S, ... ) writes up to S and terminates nothing. It buys one extra byte of room and drops the
// terminator. Measured 2026-09-09: that version emitted a row carrying amp="1" where every previous release truncated it away,
// on test/ as the corpus — only a differential run against the pre-conversion binary on a REAL tree exposed it.
// std::format_string keeps -Wformat-security's compile-time checking through the member template.
//
// 96 -> 160 (Phase 1, local-variable-indexing, docs/LOCALS_INDEXING.md): the fn/method worst case grew by locals="4294967295"
// locals_floor="1" (38 B) on top of the pre-existing loc+params+nest+cbo+amp+tested run (~88 B) — 96 would silently TRUNCATE
// (safe from a buffer-overrun standpoint, but a truncated attr run is malformed XML, not a degrade worth shipping quietly).
// 160 -> 192 (ppalt disclosure): ppalt="65535" (+14 B) put the summed fn/method worst case within a rounding error of 160; 192
// restores the same real headroom. The fn/method group and lcom4 are mutually exclusive, so the size covers ONE group's worst case.
// 192 -> 256 (TANGLE-RULE, CodeRabbit #743): the fn/method group at every field's maximum — loc/cbo/amp 10 digits, params and its
// floor, nest, humps/deep and their floor, steer=, tangle= and tangle_raw= (7 characters each), locals and its floor, ppalt, tested — is
// 248 B, past 191 since steer=/tangle= joined it; 255 covers it. rowMetricsAttrs' attr[352] then holds 26 + 40 + 11 + 255 = 332 B.
class BoundedAttrRun
{
public:
    BoundedAttrRun() noexcept { buf_[ 0 ] = '\0'; }
    BoundedAttrRun( const BoundedAttrRun& )            = delete;
    BoundedAttrRun& operator=( const BoundedAttrRun& ) = delete;

    template <class... A>
    void append( std::format_string<A...> fmt, A&&... args )
    {
        char* const end = buf_ + sizeof( buf_ );
        if( at_ < end )
        {
            at_  = std::format_to_n( at_, ( end - at_ ) - 1, fmt, std::forward<A>( args )... ).out;
            *at_ = '\0';
        }
    }
    const char* c_str() const noexcept { return buf_; }

private:
    char  buf_[ 256 ];
    char* at_ = buf_;
};

// A function or method row's SHAPE attributes, --metrics only: params= (a floor when countParams saturated), nest= and its
// profile, steer=/tangle=, locals=, ppalt=. Only fns/methods carry them, so a class/sec never carries a 0 it can't have.
inline void appendFnShapeAttrs( BoundedAttrRun& run, const Symbol& s, const std::vector<TangleBlockFacts>& tangleBlocks )
{
    run.append( " params=\"{}\"", unsigned( s.params ) );
    if( s.params == std::numeric_limits<decltype( s.params )>::max() )
    {
        run.append( " params_floor=\"1\"" );   // CR #586: countParams saturates at the field width, so this count is a floor
    }
    run.append( " nest=\"{}\"", unsigned( s.maxNest ) );
    // The nesting PROFILE beside the max (model.h Symbol::humps/deepLoc). nest= alone cannot distinguish a long run of shallow
    // scoped steps from a body that sustains depth. Omitted, never a bare 0, when no region reached quality::kNestBar: that is
    // exactly nest < kNestBar, which the row already carries, so absence is lossless rather than a truncation
    // (test/nestprofilecheck.sh arm 5 pins the equivalence in both directions).
    if( s.humps > 0 )
    {
        run.append( " humps=\"{}\" deep=\"{}\" deep_floor=\"1\"", unsigned( s.humps ), unsigned( s.deepLoc ) );
    }
    run.append( "{}", tangleMetricAttrs( s, tangleBlocks, /*json=*/false ) );   // QD-TANGLE: steer= / tangle=, each absent at 0
    // Phase 1 (local-variable-indexing, docs/LOCALS_INDEXING.md): locals= is ABSENT — never a bare "0" — for every def outside
    // LangFacts::localsCounted (MVP: C/C++ only), so a reader never mistakes "not counted for this language" for "counted,
    // and there are none". locals_floor="1" always rides alongside a present locals=: `int a,b;` counts as ONE
    // declaration-statement, not two names (see cc_isCountableLocalDecl's own comment).
    if( langFacts( s.lang ).localsCounted )
    {
        run.append( " locals=\"{}\" locals_floor=\"1\"", unsigned( s.locals ) );
    }
    // ppalt disclosure: the body carries preproc branches that never coexist at compile time, so this row's structural metrics
    // are sums over ALL of them (model.h Symbol::ppAlt). ABSENT when 0 — presence itself is the signal.
    if( s.ppAlt > 0 )
    {
        run.append( " ppalt=\"{}\"", unsigned( s.ppAlt ) );
    }
}

// The Q-compute descriptive attributes (loc/params/nest/locals/cbo/lcom4/amp/tested), --metrics only — facts, never gates.
// loc first (SIZE is the master variable); lcom4 only for class-kinds with methods (kLcom4NA = 0xFFFFFFFF omits); tested only
// when 1 (lean output).
inline void appendQMetricAttrs( BoundedAttrRun& run, const Symbol& s, NodeId id, const MapRowSources& src )
{
    if( s.loc > 0 )
    {
        run.append( " loc=\"{}\"", s.loc );
    }
    if( s.kind == SymKind::Function || s.kind == SymKind::Method )
    {
        appendFnShapeAttrs( run, s, *src.tangleBlocks );
    }
    if( src.cbo && id < src.cbo->size() )
    {
        run.append( " cbo=\"{}\"", ( *src.cbo )[ id ] );
    }
    if( src.lcom4 && id < src.lcom4->size() && ( *src.lcom4 )[ id ] != 0xFFFFFFFFu )
    {
        run.append( " lcom4=\"{}\"", ( *src.lcom4 )[ id ] );
    }
    if( src.amp && id < src.amp->size() )
    {
        run.append( " amp=\"{}\"", ( *src.amp )[ id ] );
    }
    if( src.tested && id < src.tested->size() && ( *src.tested )[ id ] )
    {
        run.append( " tested=\"1\"" );
    }
}

// The row's --metrics run (only with fan-in): in=/out=/cx=/ccx=, role="hub" at fan-in ≥ 8, then the Q-compute run.
// EQUIVALENCE (GE-SERIALIZE round 2): this run, amb=/lpin= and k= used to share one attr[352] buffer, so a run past its width
// would have truncated across all three. None ever did: the widest is 26 B of literal + 4 × 10 digits + 11 B role + the
// BoundedAttrRun's 191 + amb=/lpin=' 35 + k=' 23 = 326 B < 351 (test/fixedbufsweep.sh's attr row), so writing the three as
// separate writes is byte-identical. With the run at 255 (TANGLE-RULE) this buffer alone holds 26 + 40 + 11 + 255 = 332 B < 351.
inline std::string rowMetricsAttrs( const Symbol& s, NodeId id, const MapRowSources& src )
{
    if( !src.metrics || !src.fanIn )
    {
        return {};
    }
    BoundedAttrRun qmetrics;
    appendQMetricAttrs( qmetrics, s, id, src );
    const std::uint32_t in        = ( id < src.fanIn->size() ) ? ( *src.fanIn )[ id ] : 0u;
    const std::uint32_t outDegree = src.outOff[ id + 1 ] - src.outOff[ id ];
    char                attr[ 352 ];
    rw::formatTo( attr, sizeof( attr ), " in=\"{}\" out=\"{}\" cx=\"{}\" ccx=\"{}\"{}{}",
                  in, outDegree, s.cx, s.ccx, ( in >= 8 ? " role=\"hub\"" : "" ), qmetrics.c_str() );
    return attr;
}

// Essential complexity (model.h Symbol::ev), --metrics only. Emitted iff ev >= 2: ev >= 1 for any walked fn/method body, so on
// a row carrying cx= ABSENT means exactly ev == 1 — lossless, and never a bare ev="1" (G4 + the honesty contract point the
// same way). Routed through LangFacts::evCounted so an uncovered language (Bash) reads as "not counted", never "counted, 1".
// ev_floor="1" always rides along: noreturn calls, macro-hidden returns and unresolvable gotos are invisible to the syntactic
// walk and can only RAISE the true value. ev_why= is the reason breakdown that keeps §10.1-Option-A honest (a guard-heavy row
// is visibly not a knot). Composed on std::string: ev_why= is variable-length text (fixedbufsweep's rule).
inline std::string rowEssentialComplexityAttrs( const Symbol& s, bool metrics )
{
    if( !metrics || !( s.kind == SymKind::Function || s.kind == SymKind::Method ) || !langFacts( s.lang ).evCounted || s.ev < 2u )
    {
        return {};
    }
    return " ev=\"" + std::to_string( s.ev ) + "\" ev_floor=\"1\" ev_why=\"" + evWhyString( s ) + "\"";
}

// One <s> row and its <c> callee rows.
inline void writeMapSymbolRow( XmlWriter& w, const IngestResult& ing, const OverloadRows& rows, std::size_t i, const std::vector<NodeId>& stemRows,
                               const MapRowSources& src, std::vector<char>& esc, std::vector<std::uint32_t>& scratch )
{
    const NodeId  id = rows.id[ i ];
    const Symbol& s  = ing.symbols[ id ];
    w.write( "<s t=\"" );  w.write( symTag( s.kind ) );
    w.write( "\" n=\"" );  w.write( escapeXml( s.name, esc ) );  w.write( "\"" );   // close n="…" here so sc= can follow
    // S6-C / row 6 (2026-09-12): the SHORT id. The canonical SCIP-style id is `path::scope::name`, and on a map row the path is
    // the enclosing <f p=> verbatim. The row prints ONLY the segment the wrapper does not carry: sc= the enclosing scope. The
    // legend states the composition (id = p::sc::n) and test/scroundtripcheck.sh proves the composed multiset is byte-identical
    // to the id= multiset this row used to print. Emitted ONLY when a scope exists.
    writeScopeAttr( w, s, esc );
    if( !stemRows.empty() && rw::sortutil::binarySearch( stemRows, id ) )
    {
        w.write( " stem=\"1\"" );   // MAP-STEM: the file's stem-namesake type, added below the top-K cut
    }
    w.write( overloadsAttr( rows.overloads[ i ] ) );   // see overloadsAttr() above — empty in the common case
    w.write( splitLineAttr( rows, i, s ) );            // --metrics per-definition rows only
    // A4-R5: bind="pkg.Cls.method" — the decoded JNI binding label (graph.h g.bindLabel), when this symbol has one. Not
    // --metrics-gated: it is an identity fact like id=, not a descriptive stat. Omitted whenever bind is nullptr or the label is
    // empty (the overwhelming common case) → zero token cost, byte-identical golden map on non-JNI corpora.
    if( const std::string_view label = src.bind ? src.bind->labelOf( id ) : std::string_view{}; !label.empty() )
    {
        w.write( " bind=\"" );  w.write( escapeXml( label, esc ) );  w.write( "\"" );
    }
    w.write( rowMetricsAttrs( s, id, src ) );          // --metrics: in=/out=/cx=/ccx=/role= and the Q-compute run
    w.write( rowResolverGuessAttrs( src, id ) );       // amb= / lpin=, each absent at 0
    w.write( rowRankAttr( src, id ) );                 // k=, absent on --stable's byte-stable prefix
    // EXTENT HONESTY (kExtentSuspectRowLegend): the containment checks this row's extent/scope/kind failed. After k= so every
    // pre-existing adjacency holds; absent when every check held (clean corpora unchanged).
    if( s.extentSuspect != 0 )
    {
        w.write( " extent_suspect=\"" );
        w.write( extent::extentSuspectReasons( s.extentSuspect ) );
        w.write( "\"" );
    }
    w.write( rowEssentialComplexityAttrs( s, src.metrics ) );
    if( src.metrics && src.density )
    {
        w.write( densityAttr( *src.density, s, id, /*json=*/false ) );   // Q7: dens= / dens_unread=, absent on an unmeasured row
    }
    w.write( ">" );
    writeMapCalleeRows( w, ing, src.outOff[ id ], src.outOff[ id + 1 ], src.outTargets, src.outProv, src.outConf, src.outNameOnly, esc, scratch );
    w.write( "</s>" );
}

// One <f> group: the file's path and arch layer (P3), then its rows. §P6.3: const/non-const overload pairs are folded to one
// representative row per (kind,id) by overloadRowsFor() before the rows are written (--metrics: one row per definition).
template <class PathRel>
inline void writeMapFileGroup( XmlWriter& w, const IngestResult& ing, std::uint32_t f, const MapFileGroups& groups, const MapRowSources& src,
                               const PathRel& pathRel, std::vector<char>& esc, std::vector<std::uint32_t>& scratch )
{
    w.write( "<f p=\"" );  w.write( escapeXml( pathRel( f ), esc ) );  w.write( "\"" );
    if( const char* fl = builtinLayer( rootRelPath( ing, f ) ); *fl ) { w.write( " layer=\"" );  w.write( fl );  w.write( "\"" ); }   // P3
    w.write( ">" );
    const OverloadRows rows = overloadRowsFor( ing, groups.buckets[ f ], src.metrics );
    for( std::size_t i = 0; i < rows.id.size(); ++i )
    {
        writeMapSymbolRow( w, ing, rows, i, groups.stemPick.rows, src, esc, scratch );
    }
    w.write( "</f>" );
}

// C1-b: under in=DIR the symbol map is a DISCLOSED stub (docs/METHODOLOGY.md §9.3) — the caller asked for DIR's recent files,
// not the map.
//
// NOT total=/shown=, which is what this first shipped as. Under pageview.h's vocabulary total= is THE TOTAL (rule 2) and
// capped= always rides beside a shown= (rule 3), and the stub had neither property: it printed total="200" — the --top-k PAGE
// SIZE — on a document whose own header says symbols="18457", with no capped=, so the one number it carried was the one
// number it was not allowed to mean. The stub is not a page of the map and it must not borrow the page vocabulary to say so.
// It says what it IS instead:
//   stubbed="1"     the symbol map was not rendered at all (the stub ranks and groups no row)
//   would_show="N"  `keep` — the un-stubbed header's own shown=, and shown= counts symbol DEFINITIONS individually, not
//                   printed rows: the print loop runs collapseOverloadRows() per file bucket, so a const/non-const pair that
//                   both make the top-K cut prints ONE row carrying overloads=2. The row count therefore FOLLOWS from the
//                   identity the map legend already publishes for shown= — rows+sum(overloads-1)=shown — rather than being
//                   reported here. Measured on this repo 2026-09-14: shown=200, 193 <s> rows, 7 at overloads=2, 193+7=200.
//                   IT IS A DEFINITION COUNT AND NOT A CEILING, by owner decision 2026-09-14, and the reason is vocabulary:
//                   in this tool a floor/ceiling marker means "we could not see everything" (counts_floor=, _capped, the
//                   truncation disclosures). would_show is EXACT; what differs from a reader's guess is the UNIT. Naming the
//                   quantity is also the stronger claim: a ceiling cannot be inverted, while a definition count plus the
//                   published identity yields the rows. Reporting post-collapse rows instead is not available at this site
//                   for any price worth paying: which definitions survive the cut is a fact about the RANKING, and not
//                   ranking is the whole point of the stub (no pr_iters= rides its header). Not the corpus total either
//                   (that is symbols=), so the three cannot be read as each other.
//                   test/recentscopecheck.sh arms 14a/14b pin the arithmetic.
// Rule 3's own sentence sanctions the shape: "If a verb emits no shown=, it emits no capped= either."
inline void writeSymbolMapStub( XmlWriter& w, std::size_t keep, std::string_view stubNext )
{
    std::string stub = "<symbols stubbed=\"1\" would_show=\"";   // std::string, not a char[]: next= is already-markup (fixedbufsweep's rule)
    stub += std::to_string( keep );   // `keep` depends on topK and the printable rows alone — the count with no ranking behind it
    stub += "\"";
    stub += nextAttrXml( stubNext );
    stub += "/>";
    w.write( stub );
}

// <r>'s children, as ONE renderer serialize()'s measured path and its degrade path both call: the multi-root prologue, F3's
// recent files (rank_by=churn-decay's file-level answer, before the symbol map), the stub or the <f> groups, and the D7
// inventory tier. The inventory rides the LOW-importance end of the document — after the rows, or before them when the map
// is emitted important-last, so the top-ranked rows keep the end position that order promises. That placement is the XML
// document's own: <r>'s children are a sequence a reader meets in order, while the JSON map's "inv" is a key of one object,
// where a position carries nothing — so it stays here rather than in MapPlan (moving it would also move JSON bytes).
template <class PathRel>
inline void writeMapChildren( XmlWriter& w, const IngestResult& ing, const MapAnnotations& ann, const MapPlan& plan, const MapRowSources& src,
                              const PathRel& pathRel, std::vector<char>& esc, std::vector<std::uint32_t>& scratch )
{
    const MapFileGroups& groups = plan.groups;
    writeRootLabelRows( w, ing, esc );   // A13: the multi-root prologue
    writeRecentRows( w, ann, pathRel, esc );
    if( plan.stubbed )
    {
        writeSymbolMapStub( w, plan.keep, ann.stubNext );
    }
    const auto writeInventory = [ & ]()
    {
        if( groups.inventory.active )
        {
            writeMapInventoryXml( w, ing, groups.inventory, pathRel, src.outOff, src.outTargets, src.outProv, src.outConf, src.outNameOnly, esc, scratch );
        }
    };
    const bool inventoryFirst = emitOrderTraits( plan.emitOrder ).importantLast;   // --stable's path order wins, as it does for the rows
    if( inventoryFirst )
    {
        writeInventory();
    }
    for( const std::uint32_t f : groups.fileOrder )
    {
        writeMapFileGroup( w, ing, f, groups, src, pathRel, esc, scratch );
    }
    if( !inventoryFirst )
    {
        writeInventory();
    }
    w.write( "</r>" );
}

// The fixpoint: est_tokens covers head + children + tail, and head/tail both PRINT est_tokens, so the digit count feeds back.
// Converges in ≤2 passes in practice (each extra digit moves the estimate by <1 token); the bound is 4, matching recall.h's.
//
// WHAT THE LOOP GUARANTEES (CA4 verifier L4): the LAST built pair is always the pair returned, and ON CONVERGENCE — the number
// stopped moving — that pair's own bytes are exactly the bytes `estTokens` was measured over, so the document's stated number
// describes the document. On the BOUND (4 passes without convergence, not observed on any measured corpus) the head/tail were
// rebuilt from the last `next` while `next` was measured over the PREVIOUS pair's widths, which differ only in the digit count
// of one field: at most a few bytes, i.e. a residual well under one token, and never a fabricated number. The honest statement
// is "converged ⇒ exact; bounded ⇒ within a digit's worth of bytes", not "always exact".
struct SettledHeadTail
{
    std::size_t estTokens = 0;
    std::string head;
    std::string tail;
};

template <class BuildHead, class BuildTail>
inline SettledHeadTail settleEstTokens( std::size_t modelledTokens, std::size_t childBytes, double bytesPerToken, std::size_t extraPayloadTokens,
                                        const BuildHead& buildHead, const BuildTail& buildTail )
{
    SettledHeadTail s{ modelledTokens, buildHead( modelledTokens ), buildTail( modelledTokens ) };
    for( int pass = 0; pass < 4; ++pass )
    {
        const std::size_t next = tokensForEmittedBytes( s.head.size() + childBytes + s.tail.size(), bytesPerToken ) + extraPayloadTokens;
        if( next == s.estTokens )
        {
            break;
        }
        s.estTokens = next;
        s.head      = buildHead( next );
        s.tail      = buildTail( next );
    }
    return s;
}

// Returns est_tokens: the SAME number the header prints, which --token-budget gates on (no second counter).
//
// THE RESOLVER'S COLUMNS COME FROM THE GRAPH THAT OWNS THEM. `g` is where every per-edge and per-symbol resolver column the
// map prints is computed and kept (graph.h): the CSR adjacency (outOff/outTargets), outProv, outNameOnly, ambOut,
// unresolvedOut, locPinOut, declinedOut and bindLabel, plus the corpus-wide decline gauges. Every caller used to pass each
// of them by pointer from the same `g`, repeating "empty ⇒ nullptr" at each call site; that conversion now lives here once.
// The --metrics columns are NOT on Graph (main.cpp computes fanIn/amp as locals beside QMetrics), so they stay pointers.
inline std::size_t serialize( std::FILE* out, const IngestResult& ing, const Graph& g, const std::vector<float>& rank,
                              int topK, bool mostImportantLast = false,
                              bool metrics = false, const std::vector<std::uint32_t>* fanIn = nullptr, bool stable = false,
                              // Q-compute per-symbol metrics — surfaced on --metrics ONLY (descriptive facts, never gates).
                              // All optional (nullptr ⇒ that attribute is omitted); loc/params/nest live on Symbol itself.
                              const std::vector<std::uint32_t>* cbo    = nullptr,   // Q5a distinct in-repo dependency targets
                              const std::vector<std::uint8_t>*  tested = nullptr,   // Q2   referenced from a test-path file
                              const std::vector<std::uint32_t>* lcom4  = nullptr,   // Q4   class cohesion (kLcom4NA ⇒ omit)
                              const std::vector<std::uint32_t>* amp    = nullptr,   // Q2   change-amplification (callers + co-change partners)
                              bool autoOrder = false,                               // T3: fill-aware auto important-last (see above)
                              std::size_t extraPayloadTokens = 0,                   // §H7 (was extraBodyTokens): tokens of
                                                                                     // EVERY block the caller appends after this map —
                                                                                     // <sigs>, <src>, <bodies>, <outline> — each MEASURED
                                                                                     // from its rendered bytes by the caller (main.cpp's
                                                                                     // renderMapPayload) and converted through
                                                                                     // tokensForEmittedBytes. The old name said "body"
                                                                                     // and only --expand ever filled it, which is
                                                                                     // precisely why the four siblings went uncharged.
                              const MapAnnotations& ann = {},                       // how THIS map was produced (see MapAnnotations
                                                                                     // above); defaulted ⇒ byte-identical golden map.
                              // §B6 M10: keep the files=/symbols=/shown=/order= stanza on the FIRST SCREEN even under
                              // `stable`. --stable moves it to a TRAILING comment to protect the cacheable prefix, which is
                              // right for a CLI map a provider KV-caches and wrong for the MCP `analyze` verb, whose result
                              // is ONE tool payload an agent reads top-down: there the reader met 197 of 6368 symbols with
                              // no denominator and no order marker until the last line. The stanza is emitted ONCE either
                              // way (never both places), so no count is stated twice. Only the MCP analyze front door
                              // passes true; every CLI caller keeps the default and stays byte-identical.
                              bool statsFirstScreen = false,
                              // R-E (2026-08-17 harvest, report-memgraph §F6 seconded): the run's OWN root argument,
                              // single-root callers only (empty ⇒ multi-root — already carries the roots=/<root
                              // label=…> disclosure above and stays untouched — or a caller that never passes one, e.g.
                              // a pure sizing pass, where a root= attribute would add bytes nothing reads). Same fact
                              // --grep's root= states, same helper (sarif.h's rootPrefixOf/rootRelativeUri) — the two
                              // verbs must not diverge on what "root-relative" means.
                              std::string_view rootArg = {} )
{
    // Read from `g` (graph.h documents each one). An empty column means "not computed on this run" and reads as absent:
    // outProv/outNameOnly/bindLabel ⇒ nullptr, so a corpus without them is byte-identical. What each one prints:
    //   ambOut / unresolvedOut / locPinOut (lpin="K", locality_pinned=N) / declinedOut (declined=N) — per-symbol counters;
    //   outNameOnly — via="name" on a <c> row and the via legend comment; bindLabel — bind="…" (A4-R5, JNI-decoded);
    //   externalCalls (external=N) and, of declined=, the builtin-method gate / standard-member gate / inert-quote
    //   counts — each a legend clause, absent when zero.
    const std::vector<std::uint32_t>& outOff        = g.outOff;
    const std::vector<NodeId>&        outTargets    = g.outTargets;
    const std::vector<std::uint8_t>*  outProv       = g.outProv.empty() ? nullptr : &g.outProv;
    const bool                        shedsConf     = mapShedsConf( g, ann );   // #1101 review: --max-tokens sheds conf=
    const std::vector<float>*         outConf       = g.outConf.empty() || shedsConf ? nullptr : &g.outConf;   // #672
    const std::vector<std::uint8_t>*  outNameOnly   = g.outNameOnly.empty() ? nullptr : &g.outNameOnly;
    const SparseLabels*               bind          = g.bindLabel.empty() ? nullptr : &g.bindLabel;
    const std::vector<std::uint32_t>* ambOut        = &g.ambOut;
    const std::vector<std::uint32_t>* unresolvedOut = &g.unresolvedOut;
    const std::vector<std::uint32_t>* locPinOut     = &g.locPinOut;
    const std::vector<std::uint32_t>* declinedOut   = &g.declinedOut;
    // ann.declineBreakdownUnstated (--around only): see its comment on MapAnnotations.
    const std::size_t gateDeclinedCalls      = ann.declineBreakdownUnstated ? 0 : g.gateDeclinedCalls;
    const std::size_t stdMemberDeclinedCalls = ann.declineBreakdownUnstated ? 0 : g.stdMemberDeclinedCalls;
    // R-E: normalize once, reuse at every <f p=…> row — rootPrefixOf just strips a trailing '/'.
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto         pathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };

    // ── WHICH rows, in WHICH order: the plan both dialects share; the XML map honours in=DIR's stub ─────────────────────
    const MapPlan plan = planMap( ing, rank, outOff, outTargets, ann, topK,
                                  MapOrderRequest{ .stable = stable, .mostImportantLast = mostImportantLast, .autoOrder = autoOrder },
                                  MapResolverCounters{ .ambOut = ambOut, .unresolvedOut = unresolvedOut, .locPinOut = locPinOut,
                                                       .declinedOut = declinedOut, .externalCalls = g.externalCalls,
                                                       .gateDeclinedCalls = gateDeclinedCalls, .stdMemberDeclined = stdMemberDeclinedCalls,
                                                       .inertDeclinedCalls = g.inertDeclinedCalls },
                                  MapStubPolicy::HonourAnnotation, pathRel );
    std::vector<char> esc;

    // ── the legend, clause group by clause group, in the order the reader meets them ──────────────────────────────
    std::string legend = mapOpeningLegend( outProv != nullptr, outConf != nullptr );   // #672: conf= rides with a split
    legend += shedsConf ? kMapShedConfLegend : std::string_view();                     // #1101 review: and says when it was shed
    legend += moduleScopeLegend( ing );
    legend += keptImplEdgeLegend( outOff, outProv, plan.kept(), plan.groups.inventory.entries );
    legend += typeKindLegend( ing );
    legend += gaugeLegend( plan.gauges, kParseHonestyClauses );
    legend += runAnnotationLegend( ing, ann, rootArg, metrics );
    legend += rowSelectionLegend( plan.ranked.dataSecCut, plan.groups );
    // W2-F: the pr_iters= / pr_converged= definition, charged to the maps that carry the attributes — empty for a lexical or
    // HITS ordering, and the prose half only on the map whose iteration stopped short.
    legend += renderDisclosure( ann.prDisclosure, DiscloseAs::LegendComment );
    legend += gaugeLegend( plan.gauges, kDeclineClauses );
    legend += keptNameEdgeLegend( outOff, outNameOnly, plan.kept(), ann.viaLegendStripped );
    // K51: history_unread='s definition, the LAST leading clause, so it stands right before the <r> root it marks and inside the
    // leading block every reader (and legendcoveragecheck's full rows) meets first; absent unless the amp=/churn= walk was unread.
    legend += renderHistoryUnread( DiscloseAs::LegendComment );

    // ── the HEAD and the TAIL, as BUILDERS ─────────────────────────────────────────────────────────────────────────
    // Both state est_tokens, and est_tokens describes the whole document including them, so the digit count feeds back into
    // the number: PHASE 2 iterates these to a fixpoint (settleEstTokens). buildRecall (recall.h) has the identical fixpoint for
    // the identical reason. Pure functions of estTokens, the values decided above and the estimate sink's state.
    // --stable: the volatile counts move to a TRAILING comment (out of the cacheable prefix) — unless the caller asked for the
    // first-screen placement (§B6 M10, the MCP analyze verb). Exactly one of the two builders emits the stats.
    const bool          statsTrail    = emitOrderTraits( plan.emitOrder ).stablePrefix && !statsFirstScreen;
    const std::string   coverageAttrs = renderMapCoverageAttrs( ing, mapCoverageFacts( ing, outProv ), ann ) + mapFitAttrs( ann );
    const MapStatsFacts statsFacts{ .plan = plan, .files = ing.files.size(), .edges = outTargets.size(), .coverageAttrs = coverageAttrs };
    const MapRootFacts  rootFacts{ .ann = ann, .rootArg = rootArg, .plan = plan, .isConfShed = shedsConf };
    MapEstimate         estimate{ ann.payloadUncharged };   // the est_tokens measurement's DISCLOSE sink — read by the builders
    const auto buildHead = [ & ]( std::size_t estTokens ) -> std::string
    {
        std::string h = legend;
        if( estimate.isModelled )
        {
            h += kEstModelledLegend;
        }
        if( !statsTrail )
        {
            h += renderMapStats( statsFacts, estTokens, estimate.isModelled );
        }
        h += renderMapRootTag( rootFacts, estTokens, estimate.isModelled, esc );
        return h;
    };
    const auto buildTail = [ & ]( std::size_t estTokens ) -> std::string
    {
        return statsTrail ? renderMapStats( statsFacts, estTokens, estimate.isModelled ) : std::string{};
    };

    // ── PHASE 1: render <r>'s CHILDREN into a buffer ───────────────────────────────────────────────────────────────
    // §H7: est_tokens must charge the bytes the document actually carries, not a model of the symbol set — the model prices
    // neither --metrics decoration nor an appended payload, which is how one number came to stand for five documents. So:
    // measure, decide, then write (the order --recall's emitRecallBudgeted and the --for lens's pre-rendered sigs block
    // already impose on themselves).
    const DensityTable  density = metrics ? computeDensity( ing, plan.kept() ) : DensityTable{};   // only the printed rows' files are read
    const MapRowSources rowSources{ .rank = rank, .outOff = outOff, .outTargets = outTargets, .outProv = outProv, .outConf = outConf, .outNameOnly = outNameOnly,
                                    .ambOut = ambOut, .locPinOut = locPinOut, .bind = bind, .emitOrder = plan.emitOrder, .metrics = metrics,
                                    .fanIn = fanIn, .cbo = cbo, .tested = tested, .lcom4 = lcom4, .amp = amp, .tangleBlocks = &ing.tangleBlocks,
                                    .density = &density };
    std::vector<std::uint32_t> hedgedScratch;   // FE-B: writeMapCalleeRows' reused buffer
    const auto writeChildren = [ & ]( XmlWriter& w )
    {
        writeMapChildren( w, ing, ann, plan, rowSources, pathRel, esc, hedgedScratch );
    };
    // DEGRADE, one path for both failures (a buffer that did not open, or one that opened and then lost a write — by then the
    // children were already spent into it, so they are rendered again): the head goes out FIRST carrying the MODELLED estimate
    // (the pre-§H7 number, so no worse than the old behaviour and never a fabricated one), the children stream straight to
    // `out` behind it, then the trailing summary. The whole map, uncharged.
    const std::size_t modelledTokens = plan.mapEst.tokens + extraPayloadTokens;
    const auto emitModelled = [ & ]()
    {
        XmlWriter direct( out );
        direct.write( buildHead( modelledTokens ) );
        writeChildren( direct );
        direct.write( buildTail( modelledTokens ) );   // trailing volatile summary — kept out of the byte-stable prefix
        direct.flush();
        return modelledTokens;
    };
    rw::MemoryStream childStream;
    std::FILE* const childMem = openChargeStream( childStream );
    if( !childMem )
    {
        DISCLOSE( estimate, MapEstimate::DisclosureWhy::ChargeBufferFailed, "serialize: open_memstream failed — est_tokens reports the MODELLED bytes, not the emitted ones" );
        return emitModelled();
    }

    // ── PHASE 2: measure, decide, then write ───────────────────────────────────────────────────────────────────────
    // The children go into the buffer, and the writer flushes BEFORE the memstream is finished (its destructor flushes again at
    // the end of the block, with nothing left to write). A buffer that did not finish whole means a write was lost INSIDE the
    // children (rw::MemoryStream::finish), so those bytes are never printed: the map is rendered again on the modelled path.
    {
        XmlWriter w( childMem );
        writeChildren( w );
        w.flush();
    }
    const rw::MemoryStreamBytes children = childStream.finish();
    if( !children.isWhole )
    {
        DISCLOSE( estimate, MapEstimate::DisclosureWhy::ChargeBufferFailed,
                  "serialize: the charge buffer did not finish whole — the map is rendered again, est_tokens reports the MODELLED bytes" );
        return emitModelled();
    }
    const std::string_view childrenStr = children.bytes;   // owned by childStream, alive to the end of this function
    const SettledHeadTail  settled     = settleEstTokens( modelledTokens, childrenStr.size(), plan.mapEst.bytesPerToken(), extraPayloadTokens, buildHead, buildTail );
    std::fwrite( settled.head.data(), 1, settled.head.size(), out );
    std::fwrite( childrenStr.data(), 1, childrenStr.size(), out );
    if( !settled.tail.empty() )
    {
        std::fwrite( settled.tail.data(), 1, settled.tail.size(), out );
    }
    return settled.estTokens;   // --token-budget reads THIS value — never a second counter
}

// --pack-top-n: append raw source of the top-N files (by aggregate symbol rank),
// as CDATA, capped at budgetBytes. Emitted AFTER </r> — a hybrid graph+source bundle (intentionally not a single XML doc).
//
// §B10.1 (W3-N1's discipline, extended): `redact` is REQUIRED — no default. Raw file source is the widest
// credential seam this binary has, so a caller must state which run it belongs to; nullptr = --no-redact,
// spelled deliberately. Both call sites already passed it, so this costs nothing and buys the compile error.
//
// THE CUT, STATED (lane honesty-cuts-066). The budget used to end the answer with a bare `<!-- truncated -->` inside the
// last file's CDATA — bytes a paste-back carries, no counts — and the files the budget never reached vanished: on a public
// Python repository --pack-top-n=5 served 2 of 5 files, the second one line long, and nothing said 3 were missing. On
// this one the loop kept serving 20-32 B fragments (`#pragma on`) of three more files after the budget was effectively
// spent, because a cut at a line end leaves a few bytes of slack. Now:
//   * the first file that does not fit is cut at a line end and CLOSES the answer — no fragments after it — and says so
//     on its own element: <src p= truncated="1" lines="1-K/T">, K of its T lines shown (a file of which not one whole
//     line fits is not served at all: it is omitted, not served empty);
//   * when a requested file was not served, one element before the first <src> counts them in the shared truncation
//     vocabulary: <src_cut shown= total= capped="1" budget_bytes=>, plus unreadable=N when a file could not be read
//     (it used to be skipped silently);
//   * both readings ride one comment written only into a document that carries them (the kTruncatedBodyLegend rule).
// An answer the budget did not cut is byte-identical to before.
inline constexpr std::string_view kPackSourceCutLegend =
    "<!-- src_cut: shown= of the total= top-ranked files requested were served, capped=\"1\" (the rest did not fit "
    "budget_bytes=, the byte ceiling); unreadable=N: files that could not be read. src truncated=\"1\": that file was "
    "cut at a line end, lines=\"1-K/T\" (K of its T lines shown) -->";

// Lines in `text`, a last line without its newline included.
inline std::size_t packLineCount( std::string_view text ) noexcept
{
    const std::size_t newlines = static_cast<std::size_t>( std::count( text.begin(), text.end(), '\n' ) );
    return newlines + ( ( !text.empty() && text.back() != '\n' ) ? 1u : 0u );
}

// Cut `body` to the whole lines that fit in `room` bytes, never mid-codepoint (a UTF-8 continuation byte is backed
// off, so the CDATA stays valid UTF-8 and xmllint / the G4 guardrail accept it). Returns the <src> attributes that
// state the cut — truncated="1" lines="1-K/T" — or "" when not one whole line fits (the caller omits the file).
inline std::string cutPackBodyAtLineEnd( std::string& body, std::size_t room )
{
    std::size_t cut = body.rfind( '\n', room );
    cut = ( cut == std::string::npos ) ? 0 : cut;
    while( cut > 0 && ( static_cast<unsigned char>( body[cut] ) & 0xC0 ) == 0x80 )
    {
        --cut;
    }
    if( cut == 0 )
    {
        return std::string();
    }
    const std::size_t totalLines = packLineCount( body );
    body.resize( cut );
    return " truncated=\"1\" lines=\"1-" + std::to_string( packLineCount( body ) ) + "/" + std::to_string( totalLines ) + "\"";
}

// What --pack-top-n writes before its first <src>: nothing when the budget cut nothing; the cut's reading when it cut
// a file; and <src_cut shown= total= capped="1" budget_bytes= [unreadable=]> when a requested file was not served.
inline std::string packSourceCutHead( bool cutOne, std::size_t shown, std::size_t keep, std::size_t unreadable, std::size_t budgetBytes )
{
    if( !cutOne && shown >= keep )
    {
        return std::string();
    }
    std::string head( kPackSourceCutLegend );
    if( shown < keep )
    {
        head += "<src_cut shown=\"" + std::to_string( shown ) + "\" total=\"" + std::to_string( keep ) + "\" capped=\"1\" budget_bytes=\""
              + std::to_string( budgetBytes ) + "\"" + ( unreadable > 0 ? " unreadable=\"" + std::to_string( unreadable ) + "\"" : std::string() ) + "/>";
    }
    return head;
}

inline void packSource( std::FILE* out, const IngestResult& ing, const std::vector<float>& rank,
                        int topN, std::size_t budgetBytes, RedactCounts* redact )
{
    const std::size_t F = ing.files.size();
    std::vector<float> fileRank( F, 0.f );
    for( const Symbol& s : ing.symbols )
    {
        fileRank[s.fileId] += rank[s.id];
    }

    std::vector<std::uint32_t> order( F );
    for( std::uint32_t i = 0; i < F; ++i )
    {
        order[i] = i;
    }
    sortutil::radixSortByScoreDescId( order, fileRank );

    std::vector<char> esc;
    std::string       served;                 // the <src> elements, held until the cut is known: its reading goes FIRST
    std::size_t       used       = 0;
    std::size_t       shown      = 0;
    std::size_t       unreadable = 0;
    bool              cutOne     = false;
    const std::size_t keep = std::min<std::size_t>( topN > 0 ? std::size_t( topN ) : 0, F );

    for( std::size_t k = 0; k < keep && used < budgetBytes && !cutOne; ++k )
    {
        std::optional<std::string> read = docparse::detail::readWholeFile( diskPath( ing, order[k] ) );   // nullopt: gone since the crawl
        if( !read )
        {
            ++unreadable;   // graceful (file gone since the crawl), and counted: it is one of the files asked for
            continue;
        }
        std::string& body = *read;

        std::string linesAttr;
        if( used + body.size() > budgetBytes )
        {
            cutOne = true;   // the first file that does not fit closes the answer, served in part or not at all
            linesAttr = cutPackBodyAtLineEnd( body, budgetBytes - used );
            if( linesAttr.empty() )
            {
                break;       // not one whole line fits: omitted (counted by <src_cut>), never served as a fragment
            }
        }

        // Redact credential shapes from the raw file body BEFORE CDATA-encoding — this is a
        // body-emission seam (whole source files pasted into an LLM). Applied post-truncation (redaction
        // only ever shrinks/relabels, never grows past the budget in a way that matters). No-op under --no-redact.
        redactInPlace( body, redact );

        std::string safe;  safe.reserve( body.size() );        // split ]]>; scrub C0 controls (G4) + invalid UTF-8 (A4-F20)
        appendCdataSafe( body, safe );

        served += "<src p=\"";  served += escapeXml( ing.files[ order[k] ], esc );  served += '"';  served += linesAttr;  served += "><![CDATA[";
        served += safe;
        served += "]]></src>";
        used += safe.size();   // charge EMITTED CDATA bytes (post ]]> expansion), not raw body
        ++shown;
    }

    XmlWriter w( out );
    w.write( packSourceCutHead( cutOne, shown, keep, unreadable, budgetBytes ) );
    w.write( served );
    w.flush();
}

// clean a signature slice [a,b): stop at the body '{' or the prototype-terminating ';', collapse
// whitespace runs to single spaces, cap length. Shared by --pack-signatures and the Lego contract.
//
// §B0 family (W3-N1): a SIGNATURE is emitted text too — a default argument carries whatever literal the
// author wrote (`int f( const char* key = "AKIA…" )`), so this is a credential seam exactly like a doc
// comment or a body. `redact` is REQUIRED (no default): every present and future call site must state
// which run it belongs to, so a new sig-emitting clone cannot silently opt out. nullptr = --no-redact,
// the same convention redactInPlace already has.
//
// Order matters twice: redaction runs on the EMITTED extent (the prefix before '{' / ';') so a secret
// inside a body we never print is not counted, and it runs BEFORE the kMaxSig cap so a secret straddling
// the cap cannot survive as a half-visible prefix.
//
// cleanSigText is the rendering alone, for a span that is all signature (a Go interface's method_elem, whose `{` opens a
// type literal, not a body); cleanSig below cuts at the body first and renders what is left.
inline std::string cleanSigText( std::string_view raw, RedactCounts* redact )
{
    std::string redacted;
    if( redact != nullptr && redactSecrets( raw, redacted, *redact ) )
    {
        raw = redacted;
    }

    constexpr std::size_t  kMaxSig = 240;
    std::string            sig;  sig.reserve( raw.size() < kMaxSig ? raw.size() : kMaxSig );
    bool                   inSpace   = false;
    bool                   truncated = false;
    for( char c : raw )
    {
        if( c == ' ' || c == '\t' || c == '\n' || c == '\r' )
        { if( !sig.empty() && !inSpace ) { sig.push_back( ' ' ); inSpace = true; } }
        else
        {
            // The hard cap. Collect ONE byte past it rather than stopping AT it: truncateUtf8WithEllipsis
            // below does the codepoint back-off itself, and it can only see that a cut is owed when the
            // string it is handed is longer than the cap. `truncated` carries the fact separately because
            // the trailing-space trim below can pull a cut string back to exactly kMaxSig (a signature of
            // exactly 240 bytes followed by a space, then more) — and a cut that trims back under the cap
            // is still a cut. This is the cap that used to `break` here and return the prefix with NO
            // marker at all, on EVERY emitted signature: --pack-signatures, --for's <sigs>, the <calls>
            // callee rows, --lego's contract and impl rows. METHODOLOGY §9 #3, "never cut silently".
            if( sig.size() > kMaxSig )
            {
                truncated = true;
                break;
            }
            sig.push_back( c ); inSpace = false;
        }
    }
    while( !sig.empty() && sig.back() == ' ' )
    {
        sig.pop_back();
    }
    // NO COUNT ATTRIBUTE for this cut (cut-fix lane A, 2026-09-23, decided): the in-band U+2026 already marks
    // EACH cut signature, on the row it cut, at 3 B — so a reader sees exactly which rows were shortened, which a
    // block-level count could only restate for more bytes. The full signature is one deterministic call away on
    // every row (--expand=p:n, the row's own p= and n=), so the cut is disclosed AND recoverable (METHODOLOGY §9 #3).
    // ONE truncator, the one the three OTHER signature cuts already call (kForTailSigBytes,
    // kForCapTailSigBytes, packtask.h's tail sig): UTF-8-safe prefix + a visible U+2026. A signature is
    // already a RENDERING rather than raw file bytes — the body is stripped, whitespace runs collapse — so
    // the in-band marker is the house spelling here, and it costs 3 bytes only on a signature that was cut.
    if( sig.size() > kMaxSig )
    {
        truncateUtf8WithEllipsis( sig, kMaxSig );
    }
    else if( truncated )
    {
        sig += "\xE2\x80\xA6";
    }
    return sig;
}

inline std::string cleanSig( const char* data, std::size_t a, std::size_t b, RedactCounts* redact )
{
    const std::string_view span( data + a, b - a );
    return cleanSigText( span.substr( 0, span.find_first_of( "{;" ) ), redact );   // npos: no body, the whole span
}

// purity hint from the signature alone (no ingest/cache change): `constexpr`/`consteval` (≈ provably
// pure) or a trailing `const` qualifier after the parameter list (a const method — reads, doesn't
// mutate `this`). A descriptive "safe to depend on" fact, not a proof. (constexpr never appears in a
// parameter list, so the substring test is collision-free; the trailing-const test looks only past
// the last ')', avoiding const-ref parameters like `const vector3f&`.)
inline bool pureFromSig( const std::string& sig, Lang lang = Lang::Cpp )
{
    if( sig.find( "constexpr" ) != std::string::npos || sig.find( "consteval" ) != std::string::npos )
    {
        return true;
    }
    if( lang == Lang::Swift )
    { // a non-`mutating` func doesn't mutate its value-type receiver (the const-equivalent);
        return sig.find( "func " ) != std::string::npos && sig.find( "mutating" ) == std::string::npos;   // a hint — imprecise for class (reference-type) methods
    }
    const std::size_t rp = sig.rfind( ')' );   // C/C++/ObjC: a trailing `const` after the parameter list
    return rp != std::string::npos && sig.find( "const", rp ) != std::string::npos;
}

// L2: the doc comment immediately above a definition — consecutive // /// //! //< lines, or a /* … */
// (Doxygen /** */) block sitting directly above (only whitespace between). Flattened + capped. "" if none.
// Lexical back-scan over the already-read source — no AST, no cache change. Human intent is the highest-
// signal context per token (the whole reason for L2). maxBytes/maxLines: the cap; docCommentBefore below is every
// answer's 200 B over at most 12 lines, and --graph-query doc() passes no cap, since it matches the whole comment.
inline std::string docCommentText( const std::string& src, std::size_t defStart, std::size_t maxBytes, int maxLines )
{
    if( defStart == 0 || defStart > src.size() )
    {
        return {};
    }
    std::size_t lineStart = defStart;                                          // back up to the def's line start
    while( lineStart > 0 && src[lineStart - 1] != '\n' )
    {
        --lineStart;
    }
    if( lineStart == 0 )
    {
        return {};
    }

    const auto strip = []( std::string_view l ) -> std::string_view           // drop leading ws + //,/// markers + a space
    {
        std::size_t t = 0;
        while( t < l.size() && ( l[t] == ' ' || l[t] == '\t' || l[t] == '*' ) )
        {
            ++t;
        }
        while( t < l.size() && l[t] == '/' )
        {
            ++t;
        }
        while( t < l.size() && ( l[t] == '!' || l[t] == '<' || l[t] == '*' ) )
        {
            ++t;
        }
        if( t < l.size() && l[t] == ' ' )
        {
            ++t;
        }
        std::string_view r = l.substr( t );
        while( !r.empty() && ( r.back() == ' ' || r.back() == '\t' || r.back() == '\r' ) )
        {
            r.remove_suffix( 1 );
        }
        if( r.size() >= 2 && r.back() == '/' && r[r.size() - 2] == '*' )
        {
            r.remove_suffix( 2 ); // trailing */
        }
        while( !r.empty() && ( r.back() == ' ' || r.back() == '\t' || r.back() == '*' ) )
        {
            r.remove_suffix( 1 );
        }
        return r;
    };

    std::vector<std::string_view> rev;                                        // comment lines, bottom-up
    std::size_t cur = lineStart;
    for( int guard = 0; cur > 0 && guard < maxLines; ++guard )
    {
        const std::size_t le = cur - 1;                                       // the '\n' ending the line above
        std::size_t ls = le;
        while( ls > 0 && src[ls - 1] != '\n' )
        {
            --ls;
        }
        std::string_view line( src.data() + ls, le > ls ? le - ls : 0 );
        std::size_t tt = 0;
        while( tt < line.size() && ( line[tt] == ' ' || line[tt] == '\t' ) )
        {
            ++tt;
        }
        const std::string_view tl = line.substr( tt );
        const bool isLineComment  = tl.size() >= 2 && tl[0] == '/' && tl[1] == '/';
        const bool isBlockPiece   = !tl.empty() && ( tl[0] == '*' || ( tl.size() >= 2 && tl[0] == '/' && tl[1] == '*' )
                                                     || ( tl.size() >= 2 && tl[ tl.size() - 1 ] == '/' && tl[ tl.size() - 2 ] == '*' ) );
        if( isLineComment || isBlockPiece )
        {
            rev.push_back( tl );
            cur = ls;
            if( tl.size() >= 2 && tl[0] == '/' && tl[1] == '*' )
            {
                break;
            }
        }
        else
        {
            break; // first non-comment line → stop
        }
    }
    if( rev.empty() )
    {
        return {};
    }

    std::string doc;
    for( auto it = rev.rbegin(); it != rev.rend(); ++it )
    {
        const std::string_view piece = strip( *it );
        if( piece.empty() )
        {
            continue;
        }
        if( !doc.empty() )
        {
            doc += ' ';
        }
        doc += std::string( piece );
        if( doc.size() >= maxBytes )
        {
            // never cut mid-codepoint (G4): back off any UTF-8 continuation bytes at the cap, same rule
            // as the packSource budget cut. (The decorative trailing-strip below happens to eat partial
            // sequences too — its alnum test is ASCII-only — but make the guarantee explicit here.)
            std::size_t cut = maxBytes;
            while( cut > 0 && ( static_cast<unsigned char>( doc[cut] ) & 0xC0 ) == 0x80 )
            {
                --cut;
            }
            doc.resize( cut );
            break;
        }
    }
    // strip decorative leading/trailing non-alphanumeric runs (── box dividers, ===, ***), keep the label
    const auto alnum = []( char c ) { return ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) || ( c >= '0' && c <= '9' ); };
    std::size_t b0 = 0, b1 = doc.size();
    while( b0 < b1 && !alnum( doc[b0] ) )
    {
        ++b0;
    }
    while( b1 > b0 && !alnum( doc[b1 - 1] ) )
    {
        --b1;
    }
    return doc.substr( b0, b1 - b0 );
}

// The comment as every answer shows it: flattened, capped at 200 bytes over at most 12 lines.
inline std::string docCommentBefore( const std::string& src, std::size_t defStart )
{
    return docCommentText( src, defStart, 200, 12 );
}

// #1031: the doc comment of a definition, read past the attribute and decorator lines between it and the definition (Rust
// `/// doc` above `#[derive( .. )]`, TypeScript `/** doc */` above `@Component({ .. })` over several lines). The comment
// directly above wins; else the comment above the run of attributes (decoratorrun.h, in the language's docAttributeForm). Every
// surface that shows a doc reads it here, so they all show the same one.
// `scanCut` is true when no doc was found because the attribute scan hit its limit (decoratorrun.h DecoratorRun::cut): the
// doc may exist above the run, so a caller that counts "no doc" must count this apart and disclose it.
// It is the DISCLOSE sink of that cut: every surface that prints a doc reads it here and says so (docs_dropped=, the hover).
// symbolDocReadVia takes the comment reader: every answer's is docCommentBefore (200 B over 12 lines); --graph-query doc()
// (symboldoc.h) passes an uncapped docCommentText, since it matches the whole comment.
struct SymbolDocRead
{
    std::string text;
    bool        scanCut = false;

    enum class DisclosureWhy : std::uint8_t
    {
        AttributeScanCut,
    };
    void disclose( DisclosureWhy ) noexcept
    {
        scanCut = true;
    }
};

inline SymbolDocRead symbolDocReadVia( const std::string& src, const Symbol& s, std::string ( *commentAt )( const std::string&, std::size_t ) )
{
    SymbolDocRead read{ commentAt( src, s.sigStartByte ) };
    if( read.text.empty() )
    {
        const DecoratorRun run = decoratorRunVia( src, s.sigStartByte, docAttributeForm( s.lang ), LineStartScan{ src } );
        // a cut scan did not reach the run's boundary, so the comment above `top` may sit between attributes; and the line
        // above a finished run is its doc only when it starts as a comment: `const X: u8 = 1; /* c */` is X's line, not a doc
        const std::size_t above        = run.top > 0 ? lineStartAt( src, run.top - 1 ) : run.top;
        const bool        commentAbove = run.top > 0 && decoratorrun::startsComment( lintdetail::trim( std::string_view( src ).substr( above, run.top - 1 - above ) ) );
        if( !run.cut && commentAbove && run.top < lineStartAt( src, s.sigStartByte ) )
        {
            read.text = commentAt( src, run.top );
        }
        if( read.text.empty() && run.cut )
        {
            DISCLOSE( read, SymbolDocRead::DisclosureWhy::AttributeScanCut, "symbolDocRead: the attribute run above a definition is longer than the scan limit — a doc above it was not looked for" );
        }
    }
    return read;
}

inline SymbolDocRead symbolDocRead( const std::string& src, const Symbol& s )
{
    return symbolDocReadVia( src, s, &docCommentBefore );
}

// --compress (P2-B): strip block comments /* … */ and line comments // … from a body string, while
// preserving comment-like text that appears INSIDE string or char literals.  Also collapses runs of
// 3+ blank (whitespace-only) lines down to a single blank line, and drops leading-whitespace-only lines
// that follow stripping (i.e. lines that contained only a comment and are now empty).
//
// Correctness guarantee: a "//" or "/*" that appears inside a "…" or '…' literal is NEVER treated as
// a comment. The lexer below has one step per token kind it can start on:
//   copyStringLiteral   "…" (ends at an unescaped "), or a C++ raw string R"delim(…)delim" (ends at )delim")
//   copyQuotedLiteral   '…' (ends at an unescaped ')
//   skipLineComment     // … (ends at the next \n, which is kept so the line count is preserved)
//   skipBlockComment    /* … */ (the entire span including markers is consumed; its newlines are kept)
// and every other character is copied as-is.
//
// NOTE: does NOT strip the <doc> doc-comment field — that is emitted separately by the call site and
// is never passed into this function (only the raw body bytes [sigStartByte, endByte) are compressed).

// Copies a `quote`-delimited literal starting at src[i] (the opening quote) through its closing quote; a backslash escapes
// the next character. Returns the index just past the closing quote (N + 1 when the literal runs off the end, which ends the
// caller's scan the same way).
inline std::size_t copyQuotedLiteral( std::string_view src, std::size_t i, char quote, std::string& out )
{
    const std::size_t N = src.size();
    out += src[ i ];   // the opening quote
    ++i;
    while( i < N )
    {
        const char sc = src[ i ];
        out += sc;
        if( sc == '\\' && i + 1 < N )
        {
            out += src[ ++i ];   // escape: copy the next char too
        }
        else if( sc == quote )
        {
            break;
        }
        ++i;
    }
    return i + 1;   // step past the closing quote
}

// A `"` at src[i] opens a C++ raw string when an unescaped `R` precedes it.
inline bool opensRawString( std::string_view src, std::size_t i ) noexcept
{
    return i >= 1 && src[ i - 1 ] == 'R' && ( i < 2 || src[ i - 2 ] != '\\' );
}

// Copies a raw string R"delim(…)delim" verbatim from its `"` at src[i]; the `R` was already copied. Returns the index past
// the terminator (or N when it never comes), or nullopt — copying nothing — when no `(` follows the delimiter on its line,
// which is a malformed R"… the caller reads as a regular string literal.
inline std::optional<std::size_t> copyRawStringLiteral( std::string_view src, std::size_t i, std::string& out )
{
    const std::size_t N = src.size();
    std::size_t       j = i + 1;
    while( j < N && src[ j ] != '(' && src[ j ] != '\n' )
    {
        ++j;
    }
    if( j >= N || src[ j ] != '(' )
    {
        return std::nullopt;
    }
    const std::string terminator = ")" + std::string( src.substr( i + 1, j - i - 1 ) ) + "\"";
    out += src.substr( i, j - i + 1 );   // "delim(
    for( i = j + 1; i < N; ++i )
    {
        if( src.substr( i, terminator.size() ) == terminator )
        {
            out += terminator;
            return i + terminator.size();
        }
        out += src[ i ];
    }
    return N;
}

// A "…" literal from its opening quote: a raw string when it opens one, else a regular escaped string.
inline std::size_t copyStringLiteral( std::string_view src, std::size_t i, std::string& out )
{
    if( opensRawString( src, i ) )
    {
        if( const std::optional<std::size_t> end = copyRawStringLiteral( src, i, out ) )
        {
            return *end;
        }
    }
    return copyQuotedLiteral( src, i, '"', out );
}

// A // comment from its first slash: consumed up to (not including) the \n, which the caller then copies so the line count
// is preserved.
inline std::size_t skipLineComment( std::string_view src, std::size_t i ) noexcept
{
    while( i < src.size() && src[ i ] != '\n' )
    {
        ++i;
    }
    return i;
}

// A /* … */ comment from its first slash: consumed entirely, markers included, but its newlines are kept so line numbers
// survive (the blank-line pass handles the gap). An unterminated comment runs to the last character.
inline std::size_t skipBlockComment( std::string_view src, std::size_t i, std::string& out )
{
    const std::size_t N = src.size();
    i += 2;   // skip /*
    while( i + 1 < N && !( src[ i ] == '*' && src[ i + 1 ] == '/' ) )
    {
        if( src[ i ] == '\n' )
        {
            out += '\n';
        }
        ++i;
    }
    return i + 1 < N ? i + 2 : i;   // skip */
}

// Phase 1: the source with all comment content removed and literal content intact.
inline std::string stripCommentsKeepLiterals( std::string_view src )
{
    std::string out;
    out.reserve( src.size() );
    const std::size_t N = src.size();
    std::size_t       i = 0;
    while( i < N )
    {
        const char c = src[ i ];
        const char d = i + 1 < N ? src[ i + 1 ] : '\0';   // the comment openers are read only OUTSIDE string/char literals
        if( c == '"' )
        {
            i = copyStringLiteral( src, i, out );
        }
        else if( c == '\'' )
        {
            i = copyQuotedLiteral( src, i, '\'', out );
        }
        else if( c == '/' && d == '/' )
        {
            i = skipLineComment( src, i );
        }
        else if( c == '/' && d == '*' )
        {
            i = skipBlockComment( src, i, out );
        }
        else
        {
            out += c;
            ++i;
        }
    }
    return out;
}

// Phase 2: the comment-stripped text's line layout. Lines that are now whitespace-only and come before the first content line
// are dropped (an artifact of stripping the opening comment of a body); after it, at most two consecutive blank lines are
// kept and the rest of a run is dropped. Every line with ANY non-whitespace content is kept, so intentional blank lines between
// logical blocks survive and only the excess is collapsed. Trailing newlines are trimmed (cosmetic).
inline std::string collapseBlankLineRuns( std::string_view text )
{
    std::string result;
    result.reserve( text.size() );
    std::size_t blanks = 0;   // consecutive blank lines since the last content line
    std::size_t pos    = 0;
    while( pos < text.size() )
    {
        const std::size_t      eol  = std::min( text.find( '\n', pos ), text.size() );
        const std::string_view line = text.substr( pos, eol - pos );
        if( line.find_first_not_of( " \t\r" ) != std::string_view::npos )   // the line has content
        {
            blanks = 0;
            result.append( line );
            if( eol < text.size() )
            {
                result += '\n';
            }
        }
        // `result` is empty exactly until the first content line is copied: a blank line is only ever written after one.
        else if( !result.empty() && ++blanks <= 2 )
        {
            result += '\n';   // the blank line itself (the \n that terminated the previous line)
        }
        pos = eol + 1;
    }
    while( !result.empty() && result.back() == '\n' )
    {
        result.pop_back();
    }
    return result;
}

inline std::string compressBody( std::string_view src )
{
    return collapseBlankLineRuns( stripCommentsKeepLiterals( src ) );
}

// --pack-signatures: emit each top-N ranked definition's SIGNATURE (declaration up to
// the body), bodies elided — ~70% fewer tokens than raw source while keeping the structural shape.
// Grouped by file, capped at budgetBytes. Emitted AFTER </r>, like packSource. With L2: a <doc> child.
// Q3 QUALITY LENS (--for only): the quality facts for the symbols the agent is about to touch, folded
// onto the <d> blocks so a single read-time bundle carries steering signal (facts fed at read time
// measurably change output). ALL optional (nullptr ⇒ that attribute is omitted) so the plain
// --pack-signatures call-site — which passes none of them — stays byte-identical to its golden/gates.
// churn is PER-FILE (indexed by fileId); clone/tested/amp are PER-SYMBOL (indexed by symbol id). ccx is
// already emitted under metrics=true, so the lens = ccx (there) + churn/clone/tested/amp (here).
// append one `,"key":"escaped-value"` field to a JSON object under construction, IN PLACE — jsonesc::escapeInto
// appends, so no per-field scratch string is needed (the reused-buffer posture jsonesc documents).
inline void appendJsonStrField( std::string& out, const char* keyWithComma, std::string_view value )
{
    out += keyWithComma;  out += '"';
    jsonesc::escapeInto( value, out, false, true, false );
    out += '"';
}

// P2.4 — the `,"cx":…,"ccx":…[,"in":…]` metrics run of a JSON signature row. "in" is emitted ONLY when a
// fan-in vector was actually supplied: an absent key means "not measured", never a fabricated 0 (which reads
// as "nobody calls this"). Mirrors sigRowHead's rule for the XML sibling.
inline void appendJsonMetricFields( std::string& out, const Symbol& s, NodeId id, const std::vector<std::uint32_t>* fanIn )
{
    char num[ 64 ];
    rw::formatTo( num, sizeof( num ), ",\"cx\":{},\"ccx\":{}", s.cx, s.ccx );
    out += num;
    if( fanIn && id < fanIn->size() )
    { rw::formatTo( num, sizeof( num ), ",\"in\":{}", ( *fanIn )[ id ] );  out += num; }
}


// P2.3/P2.4 — the per-row descriptive facts sigRowHead() folds in, grouped (not individual params) so the
// helper stays well under the params-regression bar. `lens` is the pre-rendered churn/amp/clone/tested attr
// run; `pure` is " pure=\"1\"" or "". Both are borrowed views onto the caller's stack buffers.
struct SigRowFacts
{
    bool                              metrics = false;
    const std::vector<std::uint32_t>* fanIn   = nullptr;   // nullptr / short ⇒ in= is OMITTED, never printed as 0
    const char*                       lens    = "";
    const char*                       pure    = "";
    std::uint32_t                     rank    = 0;         // deep-tail d1: 1-based GLOBAL rank in the lens ranking (the
                                                           //   (score desc, id asc) order this section selected with);
                                                           //   0 ⇒ attribute absent (non-lens serving stays byte-
                                                           //   identical). Emitted LAST in the attribute run so the
                                                           //   "<d l=" opening and every existing attribute adjacency
                                                           //   stay byte-stable. Same r= spelling AND meaning as the
                                                           //   <cand r=> flat export — one rank vocabulary, two shapes.
    std::string_view                  topNext = {};         // L-W (forpage.h): the r=1 row's next= when the caller decided
                                                           //   the answer is THIN — the file-grain widening page. Empty ⇒
                                                           //   the body follow-up (--expand=FILE:NAME) exactly as before.
    bool                              elideZero = false;    // lean-answers lane: the --for lens (CLI and MCP) omits cx=/ccx=/in=
                                                           //   when "0" — its legend says an absent one IS 0. Only where in=
                                                           //   is measured on every row (fanIn supplied): without fanIn an
                                                           //   absent in= means "not measured" (P2.4), so nothing is elided.
    const MemberOwners*               owners = nullptr;    // QUALNAME-1: a member row prints n="Owner.name" and no sc= (memberowner.h);
                                                           //   nullptr ⇒ n= bare and sc= as before.
};

// Whether this row's zero cx=/ccx=/in= are omitted (SigRowFacts::elideZero): the lens asked AND in= is measured here.
inline bool sigRowElidesZero( const SigRowFacts& facts, NodeId id ) noexcept
{
    return facts.elideZero && facts.metrics && facts.fanIn != nullptr && id < facts.fanIn->size();
}

// The bytes the zero elision removed from one row: what the row would have spelled as ` cx="0"` / ` ccx="0"` /
// ` in="0"`. The --for ladder still CHARGES them (SigEntry::elidedBytes), so the rows the budget keeps are exactly the
// rows it kept before the elision — the change is a format change, never a different selection.
inline std::size_t sigRowZeroElidedBytes( const Symbol& s, const SigRowFacts& facts, NodeId id ) noexcept
{
    if( !sigRowElidesZero( facts, id ) )
    {
        return 0;
    }
    return ( s.cx == 0 ? sizeof( " cx=\"0\"" ) - 1 : 0u ) + ( s.ccx == 0 ? sizeof( " ccx=\"0\"" ) - 1 : 0u )
         + ( ( *facts.fanIn )[ id ] == 0 ? sizeof( " in=\"0\"" ) - 1 : 0u );
}

// A late --for splice (regindex.h <reg>, forbindhop.h <bind>): rows go just inside the end of a rendered <sigs> block, after the
// ranked rows, so no ranked row moves. Returns the bytes added (0, and sigs untouched, when the block is not closed by </sigs>).
inline std::size_t spliceBeforeSigsClose( std::string& sigs, std::string_view rows )
{
    constexpr std::string_view kClose = "</sigs>";
    if( rows.empty() || !sigs.ends_with( kClose ) )
    {
        return 0;
    }
    sigs.insert( sigs.size() - kClose.size(), rows );
    return rows.size();
}

// P7 (terminality round A, lane R, 2026-09-05): a lens row's own file, spelled root-relative exactly as the
// <f p=> wrapper it replaced was — the ONE spelling both dialects' rows (p= / "p") and the r=1 next= use.
inline std::string lensRowPath( const IngestResult& ing, std::uint32_t fileId, std::string_view rootArg )
{
    return rootArg.empty() ? std::string( ing.files[ fileId ] )
                           : std::string( rw::sarif::rootRelativeUri( ing.files[ fileId ], rw::sarif::rootPrefixOf( rootArg ) ) );
}

// The descriptive tail of one "<d …>" row, after p=/layer= and through the closing '>': cx=/ccx=/in= under facts.metrics
// (each omitted at 0 where sigRowElidesZero), the Q3 lens + pure, then r=. Split out of sigRowHead so the head stays a head.
inline void sigRowTail( char* tail, std::size_t cap, const Symbol& s, const SigRowFacts& facts, NodeId id, const char* rankAttr )
{
    if( facts.metrics && sigRowElidesZero( facts, id ) )
    {
        // lean-answers lane: the same three facts, each omitted at 0 (the lens legend: absent = 0)
        char cxAttr[ 24 ];  cxAttr[ 0 ] = '\0';
        char ccxAttr[ 24 ]; ccxAttr[ 0 ] = '\0';
        char inAttr[ 24 ];  inAttr[ 0 ] = '\0';
        if( s.cx != 0 )                    { rw::formatTo( cxAttr, sizeof( cxAttr ), " cx=\"{}\"", s.cx ); }
        if( s.ccx != 0 )                   { rw::formatTo( ccxAttr, sizeof( ccxAttr ), " ccx=\"{}\"", s.ccx ); }
        if( ( *facts.fanIn )[ id ] != 0 )  { rw::formatTo( inAttr, sizeof( inAttr ), " in=\"{}\"", ( *facts.fanIn )[ id ] ); }
        rw::formatTo( tail, cap, "{}{}{}{}{}{}>", rw::cstr( cxAttr ), rw::cstr( ccxAttr ), rw::cstr( inAttr ), facts.lens, facts.pure, rankAttr );
    }
    else if( facts.metrics )
    {
        char inAttr[ 24 ];  inAttr[ 0 ] = '\0';
        if( facts.fanIn && id < facts.fanIn->size() )
        {
            rw::formatTo( inAttr, sizeof( inAttr ), " in=\"{}\"", ( *facts.fanIn )[ id ] );
        }
        rw::formatTo( tail, cap, " cx=\"{}\" ccx=\"{}\"{}{}{}{}>", s.cx, s.ccx, rw::cstr( inAttr ), facts.lens, facts.pure, rankAttr );
    }
    else
    {
        rw::formatTo( tail, cap, "{}{}{}>", facts.lens, facts.pure, rankAttr );
    }
}

// P2.3/P2.4 — the exact "<d …>" opening tag of ONE signature row, defined once so the two-phase (globally
// budgeted) emitter and the streaming emitter can never drift by a byte: the budget ledger measures exactly
// the string this returns.
// P2.3 — n= (and sc= when the symbol has an enclosing scope; a free function's canonical id IS its bare
// name, so it costs zero bytes there) is the CHAIN KEY: without it a reader had to parse a C++ declarator
// out of the signature text to chain into --expand/--callers. Row 6: the id composes as p::sc::n — the same
// rule the default map's <s sc="…"> rows follow, so an id composed from a bundle row addresses the same
// symbol in either lens.
// The `l=` prefix is DELIBERATELY kept first — existing consumers key on the "<d l=" opening.
// P2.4 — in= is emitted ONLY when a fan-in vector was actually supplied. A bundle assembled without one used
// to print in="0", which reads as "nobody calls this" — a FALSE ZERO. An absent attribute means "not
// measured"; in="0" now means, and only means, a measured zero.
inline std::string sigRowHead( const IngestResult& ing, NodeId id, const SigRowFacts& facts, std::vector<char>& esc,
                               std::string_view rootArg )   // R-R: the root this row's id= is relative to
{
    ASSUME( id < ing.symbols.size() );
    const Symbol& s = ing.symbols[ id ];
    ASSUME( s.fileId < ing.files.size() );

    // declaration line, then identity (the chain key)
    char lineAttr[ 32 ];
    rw::formatTo( lineAttr, sizeof( lineAttr ), "<d l=\"{}\" n=\"", s.line );
    std::string head = lineAttr;
    // QUALNAME-1: a member's scope FOLDS into n= (n="Owner.name", the language's separator; memberowner.h says when) — the id is
    // then p::Owner::name, the scope still spelled once; every other scoped row keeps n= bare and sc= (row 6).
    const std::string_view owner = facts.owners != nullptr ? facts.owners->ownerOf( s ) : std::string_view();
    head += escapeXml( qualifiedMemberName( owner, s ), esc );          // escapeXml returns a view INTO esc — copy before the next call
    head += "\"";
    if( owner.empty() && hasScopeAttr( s ) )   // row 6: the short id — the scope segment only; p= (this row's, or its <f>'s) supplies the rest
    { head += " sc=\"";  head += escapeXml( s.scope, esc );  head += "\""; }
    // P7 (terminality round A, lane R, 2026-09-05): p= (and layer= when the file sits in a builtin layer) ride
    // EVERY row that carries r= — the lens serving is FLAT now (rows in rank order, no <f p=> wrapper), so the
    // row itself names its file; the non-lens serving (rank 0: --pack-signatures) keeps the wrapper and no p=.
    // Same root-relative spelling the wrapper used and the r=1 next= below uses.
    if( facts.rank > 0 )
    {
        head += " p=\"";  head += escapeXml( lensRowPath( ing, s.fileId, rootArg ), esc );  head += "\"";
        if( const char* fl = builtinLayer( rootRelPath( ing, s.fileId ) ); *fl ) { head += " layer=\"";  head += fl;  head += "\""; }
    }

    // descriptive facts — cx/ccx/in only under metrics; the Q3 lens + pure ride along either way.
    // deep-tail d1: r= (the row's 1-based global lens rank) closes the run — see SigRowFacts::rank.
    char rankAttr[ 24 ];  rankAttr[ 0 ] = '\0';
    if( facts.rank > 0 )
    {
        rw::formatTo( rankAttr, sizeof( rankAttr ), " r=\"{}\"", facts.rank );
    }
    char tail[ 224 ];
    sigRowTail( tail, sizeof( tail ), s, facts, id, rw::cstr( rankAttr ) );
    head += tail;
    // extent honesty (kExtentSuspectRowLegend): after r=, before next=, absent when every check held — so every
    // pre-existing adjacency on an unflagged row is byte-stable and the budget ledger still measures this string.
    if( s.extentSuspect != 0 )
    {
        head.pop_back();   // the '>'
        appendExtentSuspectAttr( head, s );
        head += '>';
    }
    // P3 (L7, nextverb.h): the TOP-ranked row hands the agent the body to read — --expand=FILE:NAME, the
    // file-qualified selector (a same-named def elsewhere cannot answer), spelled with the same root-relative
    // path the row's own p= carries. Only r=1: one next per document, the one that ends the search.
    if( facts.rank == 1 )
    {
        head.pop_back();   // the '>'
        // L-W (forpage.h): a THIN answer hands over the file-grain widening page instead of the body — the follow-up
        // most likely to COMPLETE the answer, not the one most likely to be a body (L-N).
        head += facts.topNext.empty() ? nextAttrXml( nextFlag( "--expand=", lensRowPath( ing, s.fileId, rootArg ) + ":" + s.name ) )
                                      : nextAttrXml( facts.topNext );
        head += '>';
    }
    return head;
}

// ── e= — WHERE A DEFINITION ENDS (the --for lens rows; gate test/forsigspancheck.sh) ──────────────────
// l= is the line of a definition's NAME. A reader asking "which body holds line N" also needs the LAST line, and a
// graded answer lost credit for an item inside a function because its row carried only l=. e= is that last line:
// the parser's body-inclusive span end (Symbol::endByte), counted in the file's current bytes.
//
// It is printed ONLY when the extent is known. Unknown — e= absent, never 0 and never a guess — for:
//   * a row that is not a code definition: a markdown heading, a config key (isCodeLang), a module-scope owner
//     (synthetic: no body by construction);
//   * a row extent_suspect= flags (its span may be a parse-recovery artifact: kExtentSuspectRowLegend);
//   * a span the file's bytes cannot hold, or one that ends above its own name line.
// What e= does NOT mean: that every line in l..e belongs to this definition alone (a nested definition shares
// them), or that the definition starts at l= (a return type or decorator can sit above the name).
//
// The file's line breaks, built once per file by the caller and only when a row asks for e=.
inline std::vector<std::uint32_t> lineBreaksOf( std::string_view src )
{
    std::vector<std::uint32_t> breaks;
    for( std::size_t at = src.find( '\n' ); at != std::string_view::npos; at = src.find( '\n', at + 1 ) )
    {
        breaks.push_back( std::uint32_t( at ) );
    }
    return breaks;
}

// The symbol-table half of defEndLine's rule (no file bytes): may this row carry e= at all? The legend's present-only bit.
inline bool mayCarryEndLine( const Symbol& s ) noexcept
{
    return isCodeLang( s.lang ) && s.kind != SymKind::Section && s.kind != SymKind::ModuleScope && s.extentSuspect == 0
        && s.endByte > s.sigStartByte;
}

// The 1-based e= value of `s` against its file (`breaks` from lineBreaksOf over `srcSize` bytes), or 0 = unknown.
inline std::uint32_t defEndLine( const Symbol& s, const std::vector<std::uint32_t>& breaks, std::size_t srcSize ) noexcept
{
    if( !mayCarryEndLine( s ) || s.endByte > srcSize )
    {
        return 0;   // not a code definition with a trusted span, or a span the current bytes cannot hold
    }
    const std::uint32_t lastByte = s.endByte - 1;   // the definition's own last byte; a '\n' there ends ITS line
    const std::size_t   before   = std::size_t( rw::sortutil::lowerBound( breaks.begin(), breaks.end(), lastByte ) - breaks.begin() );
    const std::uint32_t endLine  = std::uint32_t( before ) + 1u;
    ENSURES( endLine >= 1u, "a line number is 1-based" );
    return endLine >= s.line ? endLine : 0u;
}

// The legend clauses defining e=, present-only (a document whose rows can carry one), in both --for dialects and the MCP
// twin; gate test/forsigspancheck.sh (L). Each says what the attribute does NOT mean: absent is unknown (never a 0), and
// l= stays the NAME's line.
inline constexpr std::string_view kForCompactEndLineLegend =
    "; d e= its last line (absent=unknown, never 0; l= the name's line)";
// The parenthesis is a list of examples, not the full set (a module-scope row has no e= either; CHANGELOG says so). Listing it
// would move every full-legend golden (docdemote, route, anchor, relevancefloor, compactlegend pins) for a cosmetic gain: deferred.
inline constexpr std::string_view kForEndLineLegend =
    "; e= on a d row: the 1-based line where that definition ends, body-inclusive; absent when the extent is not known "
    "(extent_suspect, docs, config), never 0; l= is the line of the definition's name, so a definition can start above l=";

// The " e=\"N\"" run, spliced into a rendered <d …> head right after its l= value (the head always opens `<d l="N"`,
// sigRowHead). Kept OUT of the head the budget ledger measures, so the ranked set a row budget admits is the one it
// admitted before e= existed (owner ruling: exempt from the signature-row budget; its bytes are reported,
// explain-or-fail, never traded for a row). Only where endLinesFitCeiling says e= rides (forLensRules).
inline void writeSigHeadWithEnd( XmlWriter& w, std::string_view head, std::uint32_t endLine )
{
    if( endLine == 0 )
    {
        w.write( head );
        return;
    }
    ASSUME( head.starts_with( "<d l=\"" ) );
    const std::size_t lClose = head.find( '"', 6 );   // the closing quote of l="N"
    ASSUME( lClose != std::string_view::npos );
    char eAttr[ 24 ];
    rw::formatTo( eAttr, sizeof( eAttr ), " e=\"{}\"", endLine );
    w.write( head.substr( 0, lClose + 1 ) );
    w.write( eAttr );
    w.write( head.substr( lClose + 1 ) );
}

// The --for lens's own serving rules on the rank-adaptive path, one flags value so a caller states which it wants:
// LB-A's relevance floor, e= on every row, and the code-above-docs reorder (reorderDocsAfterCode). --for (CLI) and MCP
// `for` pass ForLens, plus DocsAfterCode when the question does not ask about docs (forLensRules); --pack-task and
// --from-trace pass None (their rows keep their bytes).
enum class SigLensRules : std::uint8_t
{
    None           = 0,
    RelevanceFloor = 1,
    EndLine        = 2,
    ForLens        = 3,
    DocsAfterCode  = 4,
    HeadRoundRobin = 8,   // ranks 1..8 take each distinct file's best shown row first (reorderHeadRoundRobin)
};
inline constexpr bool hasSigLensRule( SigLensRules set, SigLensRules rule ) noexcept
{
    return ( std::uint8_t( set ) & std::uint8_t( rule ) ) != 0;
}
// The --for lens's rules: the relevance floor always; the docs reorder when `docsAfterCode` (the caller's verdict: routed,
// and the question does not ask about docs — filter.h taskAsksAboutDocs); e= when `endLines` (endLinesFitCeiling).
// The head round-robin when `headRoundRobin` (the caller's verdict: forHeadRoundRobinOn).
inline constexpr SigLensRules forLensRules( bool docsAfterCode, bool endLines, bool headRoundRobin = false ) noexcept
{
    return SigLensRules( std::uint8_t( SigLensRules::RelevanceFloor ) | ( endLines ? std::uint8_t( SigLensRules::EndLine ) : 0u )
                         | ( docsAfterCode ? std::uint8_t( SigLensRules::DocsAfterCode ) : 0u )
                         | ( headRoundRobin ? std::uint8_t( SigLensRules::HeadRoundRobin ) : 0u ) );
}
// WHEN e= RIDES. e= is exempt from the row budget (owner ruling: the ranked set is the one it was without it; its bytes are
// explain-or-fail), and the rest of the bundle (hops, bodies, tail) is funded from the RENDERED <sigs> bytes, so the
// exemption costs nothing but its bytes wherever the sig side holds its DEFAULT share: no explicit ceiling, or one at or
// above kForPayloadBudgetBytes (the sig side is then frozen at the default regime's bytes — forbudgetmonotoncheck #1).
// A TIGHTER explicit ceiling (--token-budget below that share, MCP budget_tokens likewise) or a body ceiling promises
// est_tokens <= the budget: exempt, e= broke that promise; charged, it cost rows (the compact dialect's header leaves no
// slack — compactlegendcheck (P4)). There the answer carries no e= at all — no row and no legend clause — and is the
// answer it was before e= existed: a row is worth more than the end line of the rows around it.
//
// RIPWIRE_FOR_ENDLINES — an EXPERIMENTAL measurement switch, not a feature (owner, 2026-10-07: answer fully first, then
// measure with adjustable knobs). It moves only this one decision, so CLI --for (XML and JSON) and MCP `for` follow it alike:
//   unset or "auto" — the rule above (the default; byte-identical to the switch not existing);
//   "always"        — e= under EVERY ceiling, a tighter explicit one and a body ceiling included. The shown row set does
//                     not change (e= is never charged to rows), so est_tokens <= the budget may NOT hold there — the very
//                     reason auto is the default; the round-2 knob arm reports it rather than hiding it;
//   "never"         — no e= anywhere, the default regime included.
// Any other value (case, spaces and the empty string included) is a recoverable config problem: it falls back to auto and
// says so once per process on stderr (siblift.h's shape) — never read as never. No flag and no legend change: the legend
// clause follows the rows. Gate: test/forsigspancheck.sh (N).
enum class ForEndLinesMode : std::uint8_t
{
    Auto,
    Always,
    Never,
};
struct ForEndLinesSetting
{
    ForEndLinesMode mode    = ForEndLinesMode::Auto;
    bool            unknown = false;   // set to a value that is none of auto|always|never — mode is then Auto
};
inline constexpr ForEndLinesSetting forEndLinesSettingParse( const char* env ) noexcept
{
    if( env == nullptr )
    {
        return {};
    }
    const std::string_view v( env );
    if( v == "auto" )
    {
        return {};
    }
    if( v == "always" )
    {
        return { ForEndLinesMode::Always, false };
    }
    if( v == "never" )
    {
        return { ForEndLinesMode::Never, false };
    }
    return { ForEndLinesMode::Auto, true };
}
static_assert( forEndLinesSettingParse( nullptr ).mode == ForEndLinesMode::Auto && !forEndLinesSettingParse( nullptr ).unknown );
static_assert( forEndLinesSettingParse( "never" ).mode == ForEndLinesMode::Never );
static_assert( forEndLinesSettingParse( "Never" ).mode == ForEndLinesMode::Auto && forEndLinesSettingParse( "Never" ).unknown );
static_assert( forEndLinesSettingParse( "" ).unknown );
// Read once per process: the environment does not change under a run, and an MCP server asks per call.
inline ForEndLinesMode forEndLinesMode()
{
    static const ForEndLinesMode mode = []
    {
        const ForEndLinesSetting s = forEndLinesSettingParse( std::getenv( "RIPWIRE_FOR_ENDLINES" ) );
        if( s.unknown )
        {
            // the value itself is not echoed: environment bytes are not ours to print unescaped
            rw::emitTo( stderr, "ripwire: RIPWIRE_FOR_ENDLINES is set to a value other than always|auto|never — --for e= follows the default rule (auto)\n" );
        }
        ENSURES( !s.unknown || s.mode == ForEndLinesMode::Auto, "an unknown RIPWIRE_FOR_ENDLINES value falls back to auto, never to never" );
        return s.mode;
    }();
    return mode;
}
// THE tight-explicit-ceiling predicate: the answer carries an explicit ceiling it promises (est_tokens <= it) and that ceiling is
// tighter than the default signature share — --token-budget / MCP budget_tokens set and below kForPayloadBudgetBytes, OR a body
// ceiling (--max-tokens with --detail; `bodyCeiling`, which has no default share to compare with). One definition for the two
// decisions that must not add an uncharged byte there: e= (below) and the code-above-docs reorder with its reading
// (docsAfterCodeFitsCeiling). budgetTokens 0 = no token budget; MCP has no body ceiling and passes false.
inline constexpr bool explicitCeilingTighterThanDefault( std::size_t budgetTokens, bool bodyCeiling ) noexcept
{
    return bodyCeiling || ( budgetTokens != 0 && budgetBytesForTokens( budgetTokens ) < kForPayloadBudgetBytes );
}
// May the code-above-docs reorder (reorderDocsAfterCode) apply? Its `docs_after_code=` attribute and reading are UNCHARGED
// (a disclosure never costs a row), so under a tight explicit ceiling — where the answer promises est_tokens <= the ceiling
// and every row — neither the reorder nor its note applies: the answer is the one it was before the reorder existed. At or
// above the default share, or with no explicit ceiling, it applies. Independent of RIPWIRE_FOR_ENDLINES (that switch moves e= only).
// The CLI XML --for no longer reaches this with its budget: TOKEN-BUDGET-MONOTONE renders the unbudgeted answer (budget 0, so
// the reorder applies) and sheds it (forbudgetfit.h, which recounts docs_after_code= over the rows it keeps). JSON and MCP `for`
// still decide here (forsigspancheck (T)).
inline constexpr bool docsAfterCodeFitsCeiling( std::size_t budgetTokens, bool bodyCeiling ) noexcept
{
    return !explicitCeilingTighterThanDefault( budgetTokens, bodyCeiling );
}
// May the head round-robin apply? The routed subtoken+body ranking only (`conceptualRoute`): the name-exact route answers
// the identifier the question named and --no-route keeps score order, and a question that NAMES an indexed file
// (`namesAFile`, mention.h taskNamesIndexedFile) asked about that file, so its rows keep their places. An explicit token
// budget or a body ceiling keeps score order too: its files_first= reading is uncharged, and an answer that names its own
// size promises est_tokens <= it (ownerhopcheck (B1) measured +41 tokens over a 4,500 budget) — the body fold's rule.
// The A/B handle: RIPWIRE_NO_HEAD_RR set ⇒ off (score order, byte-identical to the answer before the rule).
inline bool forHeadRoundRobinOn( bool conceptualRoute, bool namesAFile, std::size_t budgetTokens, bool bodyCeiling )
{
    return conceptualRoute && !namesAFile && budgetTokens == 0 && !bodyCeiling && std::getenv( "RIPWIRE_NO_HEAD_RR" ) == nullptr;
}
inline constexpr bool endLinesFitCeilingFor( ForEndLinesMode mode, std::size_t budgetTokens, bool bodyCeiling ) noexcept
{
    switch( mode )
    {
    case ForEndLinesMode::Always: return true;
    case ForEndLinesMode::Never:  return false;
    case ForEndLinesMode::Auto:   break;
    }
    return !explicitCeilingTighterThanDefault( budgetTokens, bodyCeiling );
}
static_assert( endLinesFitCeilingFor( ForEndLinesMode::Auto, 0, false ) && !endLinesFitCeilingFor( ForEndLinesMode::Auto, 0, true ) );
static_assert( docsAfterCodeFitsCeiling( 0, false ) && !docsAfterCodeFitsCeiling( 1200, false ) && docsAfterCodeFitsCeiling( 8000, false ) );
static_assert( !docsAfterCodeFitsCeiling( 0, true ) && !docsAfterCodeFitsCeiling( 8000, true ) );   // a body ceiling is tight at any (or no) token budget
static_assert( endLinesFitCeilingFor( ForEndLinesMode::Always, 1, true ) && !endLinesFitCeilingFor( ForEndLinesMode::Never, 0, false ) );
inline bool endLinesFitCeiling( std::size_t budgetTokens, bool bodyCeiling )
{
    return endLinesFitCeilingFor( forEndLinesMode(), budgetTokens, bodyCeiling );
}

// ── CODE ABOVE DOCS, AS A REORDER OF THE SHOWN SET (filter.h CODE ABOVE DOCS; gate test/forsigspancheck.sh (R)) ─────────
// Runs AFTER the score order and the byte ladder have chosen which rows are shown, so it can never evict a row: the shown
// set is exactly the one plain score order shows, and only its order changes — every code row first, every doc row
// after, each group in its own score order. The rank numbers are the shown rows' OWN r= values, reassigned in the new
// order, so a gap still marks a budget-trimmed row and r=1 (with its next=) goes to the first row shown. `entries` is in
// globalRank order; EntryT has globalRank (kept: it maps the row back to its symbol), displayRank (the r= it is shown
// with) and dropped. `isDoc(e)` says which rows are docs; `rehead(e, newRank)` re-renders a row whose r= changed.
// Returns how many doc rows moved below a code row (0 ⇒ nothing changed; the caller discloses a non-zero count).
// The shown (not dropped) rows' indices in `entries` order, and how many doc rows among them sit above the LAST code row
// (the rows reorderDocsAfterCode moves; 0 ⇒ nothing to move).
template< class EntryT, class IsDoc >
inline std::pair<std::vector<std::size_t>, std::size_t> shownDocsAboveCode( const std::vector<EntryT>& entries, IsDoc&& isDoc )
{
    std::vector<std::size_t> live;
    std::size_t              docsSoFar = 0, docsAboveLastCode = 0;
    for( std::size_t i = 0; i < entries.size(); ++i )
    {
        if( entries[i].dropped )
        {
            continue;
        }
        live.push_back( i );
        if( isDoc( entries[i] ) )
        {
            ++docsSoFar;
        }
        else
        {
            docsAboveLastCode = docsSoFar;   // every doc row seen so far sits above this code row
        }
    }
    return { std::move( live ), docsAboveLastCode };
}

// The shared step of the shown-set reorders (reorderDocsAfterCode, reorderHeadRoundRobin): `newOrder` is a permutation of
// `live` (the shown rows' indices, in entries order = rank order); the k-th row of newOrder takes the k-th smallest r= the
// shown rows held, a row whose r= changed is re-rendered (`rehead`), and entries is re-sorted by the shown r=. Dropped rows
// keep their globalRank as displayRank and the shown rows hold a permutation of their own ranks, so the display ranks stay
// unique and the sort is total (deterministic).
template< class EntryT, class Rehead >
inline void applyShownOrder( std::vector<EntryT>& entries, const std::vector<std::size_t>& live, const std::vector<std::size_t>& newOrder,
                             Rehead&& rehead )
{
    EXPECTS( newOrder.size() == live.size(), "a permutation of the shown rows" );
    std::vector<std::uint32_t> ranks;   // the shown rows' own r= values, ascending (entries is in display order)
    ranks.reserve( live.size() );
    for( const std::size_t i : live )
    {
        ranks.push_back( entries[i].displayRank );
    }
    for( std::size_t k = 0; k < newOrder.size(); ++k )
    {
        EntryT& e = entries[ newOrder[k] ];
        if( e.displayRank != ranks[k] )
        {
            rehead( e, ranks[k] );
            e.displayRank = ranks[k];
        }
    }
    std::stable_sort( entries.begin(), entries.end(), []( const EntryT& a, const EntryT& b ) { return a.displayRank < b.displayRank; } );
}

// The ONE doc test of the docs-after-code reorder: a Markdown row moves below the code rows. Both reorders (XML, JSON) and the
// route's printed head (subjectanchor.h routeEmittedHead) read it, so the r=1 row they name is the row printed first.
inline bool isDocsAfterCodeRow( const IngestResult& ing, NodeId id )
{
    return ing.symbols[ id ].lang == Lang::Markdown;
}

// `movedRanks` (optional, OUT): the r= each MOVED doc row is shown with after the reorder, ascending — the rows docs_after_code=
// counts. A later shed of the rendered answer (forbudgetfit.h, rows:N) recounts the attribute over the rows it keeps by these
// ranks: the shed cuts the worst r= first, and the reorder hands the doc rows the worst r= of the shown set (lane DA1).
template< class EntryT, class IsDoc, class Rehead >
inline std::size_t reorderDocsAfterCode( std::vector<EntryT>& entries, IsDoc&& isDoc, Rehead&& rehead, std::vector<std::uint32_t>* movedRanks = nullptr )
{
    const auto [ live, moved ] = shownDocsAboveCode( entries, isDoc );
    if( moved == 0 )
    {
        return 0;   // no doc row above a code row (or no code row shown at all): byte-identical
    }
    std::vector<std::size_t> newOrder;
    std::copy_if( live.begin(), live.end(), std::back_inserter( newOrder ), [ & ]( std::size_t i ) { return !isDoc( entries[i] ); } );
    const std::size_t codeRows = newOrder.size();
    std::copy_if( live.begin(), live.end(), std::back_inserter( newOrder ), [ & ]( std::size_t i ) { return isDoc( entries[i] ); } );
    if( movedRanks != nullptr )
    {
        // the moved rows are the first `moved` doc rows of `live` (shownDocsAboveCode), so they follow the code rows in newOrder,
        // and the k-th row of newOrder takes the k-th shown r= (applyShownOrder: `live` is in display order)
        movedRanks->clear();
        for( std::size_t k = codeRows; k < codeRows + moved; ++k )
        {
            movedRanks->push_back( entries[ live[k] ].displayRank );
        }
    }
    applyShownOrder( entries, live, newOrder, rehead );
    ENSURES( moved > 0, "a moved count is only returned when the order changed" );
    return moved;
}

// ── HEAD ROUND-ROBIN (improvement plan 2026-10-17 #3; lane hrr, train 31) ─────────────────────────────────────────────
// The ranked head is a READING LIST: max-pooled lexical scores let one file take every head slot (the --for ✓ rows of
// round 5 named 3.96 distinct files in their first 8 rows). Within the SHOWN rows — none added, none removed, the same
// row text — ranks 1..kHeadRoundRobinRows take each distinct file's best row first, in score order; the rows they displace
// keep score order after them. A row whose NAME a head row already holds does not open a new file (overloads, a C
// typedef/struct pair, a vendored copy are one answer, not two files). Fewer distinct files than slots: the free slots
// take the remaining rows in score order. Rank 1 never moves (the first row is its own file's best) unless it may not open a
// file (a doc row while the docs reorder runs: that reorder moves it below the code rows anyway).
inline constexpr std::size_t kHeadRoundRobinRows = 8;

// The new order of a score-ordered sequence of n rows (indices into it): `fileOf(i)` / `nameOf(i)` read row i. One selection
// for both dialects' rendered rows (reorderHeadRoundRobin in packSignatures and packSignaturesJson). The --for body-tail fold
// and the compact hops do NOT follow it: they walk the surface in score order (verbs_for.h, measured there).
// `mayOpen(i)`: may row i open a file in the head? (false for a doc row when the docs reorder runs after: it would move that row
// back below the code rows, so lifting it would only spend a head slot and add a second reading.)
template< class FileOf, class NameOf, class MayOpen >
inline std::vector<std::size_t> headRoundRobinOrder( std::size_t n, FileOf&& fileOf, NameOf&& nameOf, MayOpen&& mayOpen )
{
    std::vector<std::size_t>      order;
    std::vector<char>             taken( n, 0 );
    std::vector<std::uint32_t>    headFiles;   // at most kHeadRoundRobinRows entries: a linear scan is the cheap lookup
    std::vector<std::string_view> headNames;
    order.reserve( n );
    const bool rank1Opens = n > 0 && mayOpen( std::size_t{ 0 } );   // read once, outside the contract (contracts call no functors)
    for( std::size_t i = 0; i < n && order.size() < kHeadRoundRobinRows; ++i )
    {
        const std::uint32_t    f  = fileOf( i );
        const std::string_view nm = nameOf( i );
        if( !mayOpen( i ) || std::ranges::find( headFiles, f ) != headFiles.end() || std::ranges::find( headNames, nm ) != headNames.end() )
        {
            continue;
        }
        order.push_back( i );
        taken[i] = 1;
        headFiles.push_back( f );
        headNames.push_back( nm );
    }
    for( std::size_t i = 0; i < n; ++i )   // the free head slots, then everything after the head, in score order
    {
        if( !taken[i] )
        {
            order.push_back( i );
        }
    }
    ENSURES( order.size() == n, "a reorder: every row once, none added or removed" );
    ENSURES( !rank1Opens || order.front() == 0, "rank 1 moves only when it may not open a file (a doc row the docs reorder moves anyway)" );
    return order;
}

// The rendered rows' reorder, after the ladder (the shown set is final): returns how many shown rows changed rank (0 ⇒ the
// head already named distinct files — byte-identical). Runs BEFORE reorderDocsAfterCode, which then moves any doc row below
// the code rows and keeps the code rows' round-robin order. `movedGlobalRanks` (optional, OUT): the globalRank of each row
// whose rank changed, ascending — the rows files_first= counts, by a key the docs reorder does not renumber
// (sigsCutRecordFilesFirstRanks turns them into the r= they are finally shown with; lane HN1).
template< class EntryT, class FileOf, class NameOf, class MayOpen, class Rehead >
inline std::size_t reorderHeadRoundRobin( std::vector<EntryT>& entries, FileOf&& fileOf, NameOf&& nameOf, MayOpen&& mayOpen, Rehead&& rehead,
                                          std::vector<std::uint32_t>* movedGlobalRanks = nullptr )
{
    std::vector<std::size_t> live;
    for( std::size_t i = 0; i < entries.size(); ++i )
    {
        if( !entries[i].dropped )
        {
            live.push_back( i );
        }
    }
    const std::vector<std::size_t> pos = headRoundRobinOrder( live.size(), [ & ]( std::size_t k ) { return fileOf( entries[ live[k] ] ); },
                                                              [ & ]( std::size_t k ) { return nameOf( entries[ live[k] ] ); },
                                                              [ & ]( std::size_t k ) { return mayOpen( entries[ live[k] ] ); } );
    std::size_t              moved = 0;
    std::vector<std::size_t> newOrder;
    newOrder.reserve( pos.size() );
    if( movedGlobalRanks != nullptr )
    {
        movedGlobalRanks->clear();
    }
    for( std::size_t k = 0; k < pos.size(); ++k )
    {
        moved += pos[k] != k ? 1u : 0u;
        newOrder.push_back( live[ pos[k] ] );
        if( movedGlobalRanks != nullptr && pos[k] != k )
        {
            movedGlobalRanks->push_back( entries[ live[ pos[k] ] ].globalRank );
        }
    }
    if( movedGlobalRanks != nullptr )
    {
        std::sort( movedGlobalRanks->begin(), movedGlobalRanks->end() );
    }
    if( moved > 0 )
    {
        applyShownOrder( entries, live, newOrder, rehead );
    }
    return moved;
}

// ── LB-A (r10 GitNexus round) — THE RELEVANCE FLOOR ──────────────────────────────────────────────────
// `order` is already sorted by (score desc, id asc), so every row that scored ZERO forms one contiguous
// TAIL. This walks that tail off the kept head and returns the shortened count.
//
// It is an ADMISSION rule, not a ranking one: no score is touched and no row moves, so the emitted set
// stays exactly the (score desc, id asc) head — only where the head STOPS changes. That distinction is
// what keeps this out of the pre-registered-band regime: a row with score 0 matched no query term at all,
// so there is no recall hypothesis to be wrong about. (r10 §5 LB-A measured such rows at 64-84% of a
// class-A bundle's bytes on all 12/12 of that round's symbol-lookup queries — mean ~73%, and 17.5% of
// everything the tool emitted over the whole 48-query sweep.)
//
// Shared by packSignatures and packSignaturesJson for the §A4a reason the trim ladder above is shared: two
// copies of a selection rule are how the two dialects silently diverge one round from now.
//
// The `topN == 0 ⇒ all` convention below makes an empty kept set unrepresentable through topN alone, which
// is why this is a floor applied AFTER `keep` rather than a caller-side clamp: a query nothing scores on
// must emit ZERO rows, not the whole corpus.
inline std::size_t relevanceFlooredKeep( const std::vector<NodeId>& order, const std::vector<float>& rank, std::size_t keep ) noexcept
{
    while( keep > 0 && order[ keep - 1 ] < rank.size() && !( rank[ order[ keep - 1 ] ] > 0.0f ) )
    {
        --keep;
    }
    return keep;
}

// WHY THE FLOOR EXISTS (measured, r10 §5 LB-A). --for's --pack-top-n was read as a TARGET rather than a
// ceiling: once the name-exact route resolved its anchor, the remaining slots were filled from the
// (score desc, id asc) tail — which, for a wall of zeros, is crawl/path order, and dot-directories sort
// first. Over that round's twelve symbol-lookup queries those rows were 64-84% of a class-A bundle's bytes
// (mean ~73%), and 17.5% of everything the tool emitted across the whole 48-query sweep. It is NOT those
// directories: excluding them refilled with the next files in path order and the bundle got BIGGER.
//
// WHERE THE CALLER APPLIES IT. On the FINAL lens rank — after route, anchor, mention, co-change and
// doc-mention have all landed — so a row still at zero matched no query term under any of them. --for's
// forTopN is the one knob every consumer reads (the sigs quota, lensSurfaceIds, the lego/compose scope,
// the JSON dialect, the auto-bodies set), so narrowing it there floors all of them at once. The emitters
// take the floor as a flag TOO, and that is not belt-and-braces: their `topN == 0 ⇒ all` convention makes
// an empty kept set unrepresentable through the count alone, and a query nothing scores on must emit zero
// rows, not the corpus.
//
// The caller-side half of the floor: how many slots of the quota survive it, and the note that says so.
// ONE spelling for both --for dialects (CLI runForLens, MCP forTaskText) — a bundle-composition rule with
// two implementations is a rule with two behaviours, which is the drift class the §B4 echo-site rule and
// this file's own shared trim ladder both exist to stop. Structured-binding return (CONTRIBUTING §3) rather
// than an in/out `int&` so the caller cannot forget the note.
//
// `note` is empty EXACTLY when the floor did not fire, so an inert call is byte-identical. The note's
// wording is the --adaptive cut's idiom, because it reports the same kind of fact: this quota is smaller
// than you asked for, here is by how much and why.
struct RelevanceFloorCut
{
    int         topN;   // the narrowed quota (never above the requested one)
    std::string note;
};
inline RelevanceFloorCut relevanceFloorCut( const std::vector<float>& rank, int topN )
{
    std::size_t positiveCount = 0;
    for( const float s : rank )
    {
        if( s > 0.0f ) { ++positiveCount; }
    }
    if( topN <= 0 || positiveCount >= std::size_t( topN ) )
    {
        return { topN, {} };
    }
    char nb[ 200 ];
    rw::formatTo( nb, sizeof( nb ), " [relevance floor: kept {} of {} - the other {} scored zero on this query, so the bundle shrank instead of padding]",
                   positiveCount, topN, std::size_t( topN ) - positiveCount );
    return { int( positiveCount ), std::string( nb ) };
}

// ── A2 (survey card, 2026-09-03) — THE dropped_positive ARITHMETIC, shared by packSignatures (XML) and
// packSignaturesJson so the two dialects cannot report two different counts for the same query.
//
// WHAT IT COUNTS. `candidatePositives` is how many symbols in the ladder's kept head scored ABOVE the
// relevance floor (rank>0) — positives by the ranker's OWN cut, independent of whether relevanceFloorCut
// was applied to narrow topN first (LB-A already guarantees every --for kept symbol is positive; --pack-task
// never applies that narrowing, so its eligible set can still mix positive and zero-score members — this
// arithmetic works either way because it re-checks rank>0 per symbol rather than assuming the caller floored
// first). Of those, `positivesContentSkipped` never became a <sigs> row for a CONTENT reason (an unreadable
// file, an out-of-range sig span, an empty cleaned signature) — not a budget reason, so THE DISCLOSURE (a
// count of what the PAYLOAD CEILING removed) must not blame the ceiling for it. `positivesSurvived` is how
// many actually reached the final emitted set (collected AND not later dropped by the H1 ladder's step F).
// Every candidate positive falls into exactly one of three buckets — content-skipped, budget-dropped (never
// collected because the collection-phase byte gate broke first, or collected then step-F dropped), or
// survived — so subtracting the first and third from the total leaves exactly the second, with no need to
// track "never visited due to budget" as its own running counter. (Cut-fix lane A: the "never collected" half is now
// "cut by the rank-first row gate" — gateSigRowsRankFirst removes those rows after collection, so they are not
// survivors, and the arithmetic is unchanged.)
//
// BAND (docs/EVALS.md, A2 registration): this count must be EXACTLY correct on every one of the standing
// --for-gate sweep's serving shapes — a floor label (`_floor`/`_capped`) is for a count that admits it might
// be short; this one has no such hedge, so getting it wrong is worse than not shipping it at all.
inline std::size_t droppedPositiveCount( std::size_t candidatePositives, std::size_t positivesContentSkipped, std::size_t positivesSurvived ) noexcept
{
    ASSUME( candidatePositives >= positivesContentSkipped + positivesSurvived );   // see the three-bucket partition above
    return candidatePositives - positivesContentSkipped - positivesSurvived;
}

// ── §A4a — THE ONE SIGNATURE-PAYLOAD TRIM LADDER (steps A..F, kForPayloadBudgetBytes above) ──────────
// Extracted from packSignatures so the JSON sibling runs the SAME ladder rather than a second copy of it:
// §A4a found `--for --json` byte-identical at --token-budget=1000 and 20000 because the
// JSON emitter had no budget at all, and the honest fix is one ladder with two serializations — a cloned
// ladder is exactly the "new clone of a reused helper" --quality-delta gates on, and two copies is how the
// XML and JSON trims would silently diverge one round from now.
//
// Format-agnostic by construction: every decision it makes reads only (globalRank, doc, sig, dropped, fileSlot)
// on an entry and (wrapBytes, liveCount) on its file — never a tag, brace, or quote. The
// FORMAT lives entirely in the caller's `entryCost`, which reports the exact emitted byte cost of one entry
// in that caller's own serialization (0 for a dropped entry). Templated on the caller's own row structs
// (duck-typed on those member names) so neither emitter has to reshape its rows to call this.
//
// `total` is the running exact byte total of the whole block and is updated in place. NOTE on the delta
// order: an action can GROW an entry by a couple of bytes (the appended ellipsis on a barely-over string),
// so subtract the old cost first and add the new one — never form `before - after` (it can be negative,
// i.e. unsigned-overflow UB under G1's -fsanitize=integer). `total >= before` always holds (before is a
// summand of total).
// Ladder step F's walk, LOWEST RANK first (P7, terminality round A, lane R, 2026-09-05: `entries` is in rank order — both callers
// sort it before the ladder runs — so the tail walk IS the rank walk; the old file-major form could drop a rank-5 row in the
// last file while a rank-39 row in the first file survived). A file's wrapBytes (its notes) go with the file's last live row.
// Rank 1..4 always survive (the floor). Returns the rows it dropped.
template<class EntryT, class FileT, class CostFn>
inline std::size_t sigLadderDropRows( std::vector<EntryT>& entries, std::vector<FileT>& files, std::size_t& total,
                                      std::size_t budget, CostFn entryCost )
{
    std::size_t dropped = 0;
    for( std::size_t k = entries.size(); k > 0 && total > budget; )
    {
        EntryT& e = entries[ --k ];
        if( e.dropped || e.globalRank <= 4 )
        {
            continue;
        }
        total -= entryCost( e );
        e.dropped = true;
        ++dropped;
        FileT& sf = files[ e.fileSlot ];
        if( --sf.liveCount == 0 )
        {
            total -= sf.wrapBytes;
        }
    }
    return dropped;
}
// forbudget-soft: the same walk as a DRY RUN on a copy of the live counts — how many rows step F would drop at `budget` and the
// block total it would leave, mutating nothing.
template<class EntryT, class FileT, class CostFn>
inline std::pair<std::size_t, std::size_t> sigLadderDryDrop( const std::vector<EntryT>& entries, const std::vector<FileT>& files,
                                                             std::size_t total, std::size_t budget, CostFn entryCost )
{
    std::vector<std::size_t> live( files.size() );
    for( std::size_t i = 0; i < files.size(); ++i )
    {
        live[ i ] = files[ i ].liveCount;
    }
    std::size_t wouldDrop = 0;
    for( std::size_t k = entries.size(); k > 0 && total > budget; )
    {
        const EntryT& e = entries[ --k ];
        if( e.dropped || e.globalRank <= 4 )
        {
            continue;
        }
        total -= entryCost( e );
        ++wouldDrop;
        if( --live[ e.fileSlot ] == 0 )
        {
            total -= files[ e.fileSlot ].wrapBytes;
        }
    }
    return { wouldDrop, total };
}

//
// THE TARGET AND THE ROW-DROP BUDGET (forbudget-soft). Steps A..E aim at `effectiveBudget` (the TARGET: they shorten row text,
// no row goes). Step F — the only step that removes a row — runs against `dropBudget` (>= the target; equal to it in the
// classic hard-ceiling call below). When it is wider, the rows F WOULD have dropped at the target but keeps are counted
// (a dry run over the same tail walk, so they are exactly the last rows kept: pastTargetRows) and `targetCutTotal` is the
// block total that cut would have left — the caller's trailing sections are funded as if the block stopped there.
struct SigLadderOutcome
{
    std::size_t pastTargetRows = 0;   // rows F would have dropped at the target and kept (the --for default's past_target=)
    std::size_t droppedRows    = 0;   // rows F dropped against dropBudget
    std::size_t targetCutTotal = 0;   // the block total after F at the target (== total when nothing ran past it)
};
template<class EntryT, class FileT, class CostFn>
inline SigLadderOutcome trimSigLadder( std::vector<EntryT>& entries, std::vector<FileT>& files,
                                       std::size_t& total, std::size_t effectiveBudget, CostFn entryCost, std::size_t dropBudget )
{
    EXPECTS( dropBudget >= effectiveBudget );   // the row-drop budget is never tighter than the target the shrink steps aim at
    SigLadderOutcome out;
    const auto fits      = [ & ] { return total <= effectiveBudget; };
    const auto shrinkSig = [ & ]( EntryT& e, std::size_t cap )
    { total -= entryCost( e ); truncateUtf8WithEllipsis( e.sig, cap ); total += entryCost( e ); };
    const auto dropDoc   = [ & ]( EntryT& e )
    { total -= entryCost( e ); e.doc.clear(); total += entryCost( e ); };
    const auto capDoc    = [ & ]( EntryT& e, std::size_t cap )
    { total -= entryCost( e ); truncateUtf8WithEllipsis( e.doc, cap ); total += entryCost( e ); };

    // ladder steps A..F (see kForPayloadBudgetBytes above); entries walk tail → head. Plain
    // pre-decrement countdown loops — `k-- > 0` wraps at 0, which G1's -fsanitize=integer traps.
    for( std::size_t k = entries.size(); k > 0 && !fits(); )
    { // A: tail sigs 160 → 96
        if( --k; entries[k].globalRank > kForDocExcerptRankCount )
        {
            shrinkSig( entries[k], kForCapTailSigBytes );
        }
    }
    for( std::size_t k = entries.size(); k > 0 && !fits(); )
    { // B: rank 13..24 lose the excerpt
        if( --k; entries[k].globalRank > kForDocFullRankCount && entries[k].globalRank <= kForDocExcerptRankCount )
        {
            dropDoc( entries[k] );
        }
    }
    for( std::size_t k = entries.size(); k > 0 && !fits(); )
    { // C: rank 1..12 doc capped at 96
        if( --k; entries[k].globalRank <= kForDocFullRankCount )
        {
            capDoc( entries[k], kForDocExcerptBytes );
        }
    }
    for( std::size_t k = entries.size(); k > 0 && !fits(); )
    { // D: rank 5..12 doc dropped + sig capped
        if( --k; entries[k].globalRank > 4 && entries[k].globalRank <= kForDocFullRankCount ) { dropDoc( entries[k] ); shrinkSig( entries[k], kForTailSigBytes ); }
    }
    for( std::size_t k = entries.size(); k > 0 && !fits(); )
    { // E: rank 1..4 sig capped (doc floor stays)
        if( --k; entries[k].globalRank <= 4 )
        {
            shrinkSig( entries[k], kForTailSigBytes );
        }
    }
    // F: drop whole entries, lowest rank first (sigLadderDropRows), against the row-drop budget.
    // F's dry run at the TARGET (only when the row-drop budget is wider) names exactly the tail rows the real walk keeps past it
    std::size_t wouldDrop = 0;
    out.targetCutTotal    = total;
    if( dropBudget > effectiveBudget && !fits() )
    {
        const auto [ rows, cutTotal ] = sigLadderDryDrop( entries, files, total, effectiveBudget, entryCost );
        wouldDrop          = rows;
        out.targetCutTotal = cutTotal;
    }
    out.droppedRows = sigLadderDropRows( entries, files, total, dropBudget, entryCost );
    if( dropBudget == effectiveBudget )
    {
        out.targetCutTotal = total;
    }
    // the guard's cut is a tail of the target's (same walk, wider stop), so it never drops a row the target kept
    ASSUME( out.droppedRows <= wouldDrop || dropBudget == effectiveBudget );
    out.pastTargetRows = wouldDrop > out.droppedRows ? wouldDrop - out.droppedRows : 0u;
    return out;
}

// ── THE ROW GATE (`budgetBytes`, --pack-budget-bytes), RANK FIRST (cut-fix lane A, 2026-09-23) ─────────────
// The collection loop reads the kept head FILE-MAJOR (files by best rank, rows in source order inside each one) so each
// file is read once. The gate used to run INSIDE that loop, so it cut in reading order: at --pack-budget-bytes=64 the one
// row that shipped was the first row IN SOURCE ORDER of the rank-1 row's file (on this repo a rank-7 row), and a rank-2
// row in a second file could be lost while a rank-30 row in the first survived. METHODOLOGY §9 #2: the ceiling bounds the
// tail, never the head. So the loop now collects every row and this gate runs on the rows in their EMISSION order (rank
// order on the lens path, where both callers sort before calling it): it keeps rows while the running cost is under the
// budget (the row that crosses still ships, so the first row always does) and cuts the rest, which is therefore always
// the rank TAIL. The cost is the streaming path's own accounting (doc + 12, sig + 16), unchanged.
//
// Cut rows are REMOVED (the ladder, the note totals and the A2 arithmetic then see exactly the set the old gate handed
// them) and COUNTED: the return value is added to the block's total= so the cut is disclosed (§9 #3). A file whose every
// collected row was cut renders nothing, so its notes are neither charged nor counted, as when the old gate never
// reached it; a file that had no collected row BEFORE the gate (every row a content skip) is left exactly as it was.
// Templated on the callers' own row structs, like trimSigLadder (duck-typed on doc/sig/fileSlot, liveCount/wrapBytes/notes).
template<class EntryT, class FileT>
inline std::size_t gateSigRowsRankFirst( std::vector<EntryT>& entries, std::vector<FileT>& files, std::size_t budgetBytes )
{
    std::vector<std::size_t> liveBefore( files.size(), 0 );
    for( std::size_t i = 0; i < files.size(); ++i )
    {
        liveBefore[i] = files[i].liveCount;
    }
    std::size_t used = 0;
    std::size_t kept = 0;
    for( std::size_t k = 0; k < entries.size(); ++k )
    {
        EntryT& e = entries[k];
        ASSUME( e.fileSlot < files.size() );   // every entry was collected under the file slot it names
        if( used >= budgetBytes )
        {
            ASSUME( files[ e.fileSlot ].liveCount > 0 );   // this entry is one of the file's live rows
            --files[ e.fileSlot ].liveCount;
            continue;
        }
        used += ( e.doc.empty() ? 0u : e.doc.size() + 12 ) + e.sig.size() + 16;   // the streaming path's accounting
        if( kept != k )
        {
            entries[ kept ] = std::move( e );
        }
        ++kept;
    }
    const std::size_t cut = entries.size() - kept;
    entries.resize( kept );
    for( std::size_t i = 0; i < files.size(); ++i )
    {
        if( liveBefore[i] > 0 && files[i].liveCount == 0 )
        {
            files[i].notes.clear();
            files[i].wrapBytes = 0;
            if constexpr( requires { files[i].noteCount; } )
            {
                files[i].noteCount = 0;
            }
        }
    }
    ENSURES( cut == 0 || used >= budgetBytes );   // a row is cut only once the budget is spent
    return cut;
}

// What the <sigs> block cut, for the callers that splice its legend clauses (the block's own tag carries the numbers).
// shown/total are the tag's shown=/total= (total = rows handed to the gate); docsDropped counts SHOWN rows whose doc
// comment the rank tiers or the ladder removed (the tag's docs_dropped=). isCapped mirrors the tag's capped="1".
struct SigsCutContinuation;   // below: the caller's request for a cut's continuation (knob-honesty-068)
struct SigsCutReport
{
    // IN (knob-honesty-068): the caller's continuation request, read by packSignatures / packSignaturesJson BEFORE they reset
    // the report — carried here rather than as one more defaulted trailing parameter, so a train merge that adds another
    // defaulted parameter to these 20+-parameter signatures cannot silently bind a value to the wrong one. nullptr ⇒ none.
    const SigsCutContinuation* continuationRequest = nullptr;
    // IN (forbudget-soft): where the ladder's row-drop step F aims. 0 = at the payload budget, the steps A..E target (the hard
    // ceiling every caller had before). Nonzero = F runs against THIS budget (>= the payload budget; same units, the block's
    // own bytes): the payload budget stays the TARGET the text-shrink steps aim at, and rows past it are kept until this one.
    // The --for default passes the runaway guard's share here; an explicit soft target passes its row bytes T.
    std::size_t rowDropBudgetBytes  = 0;
    bool        pastTargetDisclosed = false;   // IN: print past_target= (the default regime's target); the soft regime does not
    std::size_t pastTarget      = 0;       // OUT: rows step F would have dropped at the payload budget and kept (past_target=)
    std::size_t pastTargetBytes = 0;       // OUT: the block bytes those rows add over the target cut (rows, their file notes,
                                           //   the tag's attribute bytes) — what the caller's trailing sections must not pay for
    bool        rowDropCut      = false;   // OUT: step F dropped rows against rowDropBudgetBytes (the guard / the soft target)
    std::vector<std::uint32_t> pastTargetRanks;   // OUT: the r= values the past_target rows are SHOWN with, ascending — the K
                                                  //   lowest-ranked shown rows by their global rank, read after the docs reorder
                                                  //   renumbered them (sigsRowsAtTarget scopes the default's sections by it)
    std::size_t shown       = 0;
    std::size_t total       = 0;
    std::size_t docsDropped = 0;
    std::size_t docsScanCut = 0;       // of docsDropped: rows whose attribute scan stopped before a doc (#1031; kForDocScanCutNote)
    bool        isCapped    = false;
    std::size_t docsAfterCode = 0;     // reorderDocsAfterCode's moved count: docs_after_code= (0 ⇒ absent)
    std::vector<std::uint32_t> docsAfterCodeRanks;   // OUT: the r= those moved doc rows are shown with, ascending (the --for budget
                                                     //   fitter recounts docs_after_code= over the rows it keeps: forbudgetfit.h)
    std::size_t filesFirst    = 0;     // reorderHeadRoundRobin's moved count: files_first= (0 ⇒ absent)
    std::vector<std::uint32_t> filesFirstRanks;   // OUT: the r= those moved rows are shown with after BOTH reorders, ascending (the
                                                  //   --for budget fitter recounts files_first= over the rows it keeps: lane HN1)
    std::string next;                  // knob-honesty-068: the cut's continuation (sigsCutNextInvocation), set only on a capped
                                       //   block whose caller asked for a PASTEABLE one; the tag's next= / the JSON "sigs_next"
    std::size_t nextBudgetTokens = 0;  // …or, on a surface with no pasteable argv (MCP), the budget_tokens a re-call needs:
                                       //   the tag's next_budget_tokens=; 0 ⇒ none
    std::size_t lastShownRank    = 0;  // the 1-based candidate rank of the last row printed (rows are a rank PREFIX: the ladder
                                       //   drops tail-first) — the resume index; next_offset= when rows were dropped
    bool        hasContinuation  = false;   // the caller asked for the continuation (next=/next_budget_tokens=/next_offset=)
};

// ── THE <sigs> CUT'S CONTINUATION (knob-honesty-068; PROCESS rule 5: every cut disclosed AND recoverable via next=) ──────────
// A capped <sigs> said shown=/total= and named no call that serves the rows it cut: the only next= in the bundle was the
// r=1 row's (a body, or the file-grain widening page), so the trimmed tail was a dead end. The block now carries its own
// next= — the SAME ranked lens re-run with the sig side widened until nothing is cut:
//     --for=TASK --signatures-only [RANKING FLAGS] [--pack-top-n=N] --token-budget=T [--json]
// --signatures-only serves the rows uncut at a wide soft target (forSigsBudgets: the text tier is the target itself off the
// default auto bundle), and T is sized from THIS block's untrimmed bytes plus the bytes the caller says ride beside it
// (`fixedBytes`), at the budget conversion's own rate, rounded up to a 100-token step — a soft target, so over-sizing it costs
// nothing (the re-run is as big as its content, bounded by the same candidate pool). --pack-top-n rides only when the caller
// set it (it sets total=). The value depends on the task and the untrimmed rows only — never on the target that cut them.
// WHO PAYS FOR ITS BYTES: nobody — the continuation is EXEMPT (the e= / docs_after_code convention: a disclosure never costs
// a row). forbudget-soft retired the CHARGED regime (knob-honesty-068: a hard explicit ceiling paid the handle from rows,
// terse, and re-rendered up to three times under ruling C3): an explicit budget is a soft target over the rows now, with no
// byte promise for a handle to be paid into.
// THE RESUME INDEX, next_offset= (present when rows were DROPPED, not only shrunk): the candidate index the cut starts at —
// the last printed row's 1-based rank in the (score desc, id asc) candidate order, so a pseudo-symbol slot that prints no
// row cannot skew it the way a printed-row count would. The root's at= stamps the index it was cut from; a continuation
// whose at= differs was served by a different index (re-run from the start).
// MCP: the client continues by re-calling the TOOL, so the continuation is that tool's own argument, not a CLI argv — the
// tag carries the machine form: next_budget_tokens=T, the budget_tokens a re-call of the same tool needs.
// COMPATIBLE WITH #362 (the budgeted-bundle candidate page, issue #294): when that page lands, the resumable form is
// `--for=TASK --token-budget=N --limit=L --offset=<next_offset>`, which serves ONLY the cut rows (walking pages until
// has_more="0"); it replaces the VALUE of next= built here, not the attributes — next_offset= is already that page's
// resume index, and #362's page root carries the same next=/next_offset= pair on <sigs>.
struct SigsCutContinuation
{
    std::string_view task;               // the --for task, echoed verbatim (nextFlag quotes it for a shell)
    int              packTopN   = 0;     // the caller's explicit --pack-top-n (0 = the default pool): it sets total=, so it is echoed
    std::string_view rankFlags  = {};    // the caller's RANKING flags, pre-spelled (" --no-route --adaptive"…): the re-run must rank
                                         //   the same set, or "the rows this block cut" are rows of a different list
    std::size_t      fixedBytes = 0;     // what the re-run's target must carry besides the block: the charged header + sibling blocks
    bool             json       = false; // the --json dialect: the re-run is --json too
    bool             pasteHandle = true; // false on MCP: the client re-calls the tool, so no CLI argv — the machine form,
                                         //   next_budget_tokens=, is the argument a re-call of the same tool needs
};

inline std::size_t sigsCutNextTokens( std::size_t blockBytes, std::size_t fixedBytes ) noexcept
{
    constexpr std::size_t kSlackBytes = 512;   // the re-run's own spliced attributes (est_tokens=, budget_tokens=, over-reserves)
    constexpr std::size_t kTokenStep  = 100;
    const std::size_t     needBytes   = blockBytes + fixedBytes + kSlackBytes;
    std::size_t tokens = std::size_t( double( needBytes ) / ( kMinBytesPerToken * kBudgetHeadroom ) ) + 1;
    tokens = ( tokens + kTokenStep - 1 ) / kTokenStep * kTokenStep;
    std::size_t grantedBytes = budgetBytesForTokens( tokens );
    while( grantedBytes < needBytes )   // the conversion floors; never hand back a ceiling below the need
    {
        tokens      += kTokenStep;
        grantedBytes = budgetBytesForTokens( tokens );
    }
    ENSURES( grantedBytes >= needBytes, "the re-run's ceiling covers the untrimmed block plus what rides beside it" );
    return tokens;
}

inline std::string sigsCutNextInvocation( const SigsCutContinuation& c, std::size_t blockBytes )
{
    std::string inv = nextFlag( "--for=", c.task );
    inv += " --signatures-only";
    inv += c.rankFlags;
    if( c.packTopN > 0 )
    {
        inv += " --pack-top-n=" + std::to_string( c.packTopN );
    }
    inv += " --token-budget=" + std::to_string( sigsCutNextTokens( blockBytes, c.fixedBytes ) );
    if( c.json )
    {
        inv += " --json";
    }
    return inv;
}

inline std::size_t sigsDecimalDigits( std::size_t n ) noexcept
{
    std::size_t d = 1;
    for( ; n >= 10; n /= 10 )
    {
        ++d;
    }
    return d;
}

// ONE plan for the ladder and the tag's own bytes, shared by both dialects (the XML attributes and the JSON root keys
// are the same facts, spelled `markerFixed` / `docsKeyFixed` bytes without their digits). The tag's disclosure costs
// bytes, so it is budgeted INSIDE the block: shown=/total= at T's digit count (S <= T), docs_dropped= at its upper
// bound — the rows with a doc comment outside the rank 1..4 floor (the tiers leave rank 1..12 whole and the ladder only
// CAPS a floor row's doc, step C), charged only when such a row exists and over-reserved by at most its digits when
// fewer lose theirs (the extent-reading precedent). The ladder runs when the block plus what the tag must carry
// exceeds the budget; the block is capped when the ladder runs OR the row gate cut rows.
struct SigsTrimPlan
{
    bool        ladderFires     = false;
    bool        capped          = false;
    std::size_t effectiveBudget = 0;   // the ladder's target: the budget minus the tag's reserved bytes
    std::size_t docsDroppable   = 0;   // the docs_dropped= upper bound
    std::size_t reserveBytes    = 0;   // the tag's reserved bytes (forbudget-soft: the row-drop budget subtracts them too)
};
template<class EntryT>
inline SigsTrimPlan planSigsTrim( const std::vector<EntryT>& entries, std::size_t totalRows, std::size_t gateCut,
                                  std::size_t blockBytes, std::size_t payloadBudgetBytes,
                                  std::size_t markerFixed, std::size_t docsKeyFixed )
{
    SigsTrimPlan plan;
    plan.docsDroppable = std::size_t( std::count_if( entries.begin(), entries.end(),
                                                     []( const EntryT& e ) { return e.hadDoc && ( e.globalRank > 4 || e.docScanCut ); } ) );
    const std::size_t markerBytes = markerFixed + 2 * sigsDecimalDigits( totalRows );
    const std::size_t docsReserve = plan.docsDroppable > 0 ? docsKeyFixed + sigsDecimalDigits( plan.docsDroppable ) : 0u;
    const std::size_t reserve     = markerBytes + docsReserve;
    plan.ladderFires     = payloadBudgetBytes > 0   // 0 = no ladder (MCP's unbudgeted twin)
                        && blockBytes + docsReserve + ( gateCut > 0 ? markerBytes : 0u ) > payloadBudgetBytes;
    plan.capped          = plan.ladderFires || gateCut > 0;
    plan.effectiveBudget = payloadBudgetBytes > reserve ? payloadBudgetBytes - reserve : 0u;
    plan.reserveBytes    = reserve;
    return plan;
}

// forbudget-soft: step F's effective budget for a caller that asked for a wider row-drop budget (SigsCutReport::
// rowDropBudgetBytes): that budget less the tag's reserve and the past_target= attribute the block may then carry — never
// below the target's own effective budget (0 asked, or one at or under the payload budget = the classic hard ceiling).
inline std::size_t sigsRowDropEffective( const SigsTrimPlan& plan, std::size_t payloadBudgetBytes, std::size_t rowDropBudgetBytes,
                                         std::size_t totalRows ) noexcept
{
    if( rowDropBudgetBytes <= payloadBudgetBytes )
    {
        return plan.effectiveBudget;
    }
    const std::size_t reserve = plan.reserveBytes + sizeof( " past_target=\"\"" ) - 1 + sigsDecimalDigits( totalRows );
    return std::max( plan.effectiveBudget, rowDropBudgetBytes > reserve ? rowDropBudgetBytes - reserve : 0u );
}

// forbudget-soft: what the ladder's two budgets left on the report — the rows past the target, the bytes they add over the
// target cut (rows, file notes and, when it is printed, the attribute), and whether the wider budget itself cut rows.
inline void sigsCutRecordLadder( SigsCutReport& cut, const SigLadderOutcome& ladder, std::size_t totalAfterLadder,
                                 std::size_t rowDropBudgetBytes, bool pastTargetDisclosed )
{
    cut.rowDropBudgetBytes  = rowDropBudgetBytes;
    cut.pastTargetDisclosed = pastTargetDisclosed;
    cut.pastTarget          = ladder.pastTargetRows;
    cut.rowDropCut          = rowDropBudgetBytes > 0 && ladder.droppedRows > 0;
    if( ladder.pastTargetRows > 0 )
    {
        ASSUME( totalAfterLadder >= ladder.targetCutTotal );   // the target cut is a superset of the guard's: fewer bytes
        cut.pastTargetBytes = totalAfterLadder - ladder.targetCutTotal
                            + ( pastTargetDisclosed ? sizeof( " past_target=\"\"" ) - 1 + sigsDecimalDigits( ladder.pastTargetRows ) : 0u );
    }
    ENSURES( cut.pastTarget <= cut.shown, "sigsCutRecordLadder: more rows past the target than rows shown" );   // they are shown rows
}

// forbudget-soft: which shown rows are the past_target= ones, by the r= they are shown with. The ladder's past-target rows are
// the rank TAIL of the shown set (the K highest global ranks); the docs reorder (reorderDocsAfterCode) then renumbers the shown
// rows, so the tail cannot be read back off the rendered r= (a doc row of global rank 28 is shown as r="35"). Recorded from the
// entries after the reorder, before the block renders. EntryT: the XML SigEntry or the JSON sibling (dropped, globalRank, displayRank).
template< class EntryT >
inline void sigsCutRecordPastTargetRanks( SigsCutReport& cut, const std::vector<EntryT>& entries )
{
    cut.pastTargetRanks.clear();
    if( cut.pastTarget == 0 )
    {
        return;
    }
    std::vector<std::pair<std::uint32_t, std::uint32_t>> live;   // (globalRank, displayRank) of the shown rows
    for( const EntryT& e : entries )
    {
        if( !e.dropped )
        {
            live.emplace_back( e.globalRank, e.displayRank );
        }
    }
    std::sort( live.begin(), live.end(), []( const auto& a, const auto& b ) { return a.first > b.first; } );
    for( std::size_t k = 0; k < live.size() && k < cut.pastTarget; ++k )
    {
        cut.pastTargetRanks.push_back( live[ k ].second );
    }
    std::sort( cut.pastTargetRanks.begin(), cut.pastTargetRanks.end() );
    ENSURES( cut.pastTargetRanks.size() == cut.pastTarget, "sigsCutRecordPastTargetRanks: a past_target row is not a shown row" );
}

// files_first=: which shown rows the head round-robin moved, by the r= they are FINALLY shown with. reorderHeadRoundRobin names
// them by globalRank (`movedGlobal`, ascending), because the docs reorder renumbers the shown rows after it; read after both.
template< class EntryT >
inline void sigsCutRecordFilesFirstRanks( SigsCutReport& cut, const std::vector<EntryT>& entries, const std::vector<std::uint32_t>& movedGlobal )
{
    cut.filesFirstRanks.clear();
    for( const EntryT& e : entries )
    {
        if( !e.dropped && rw::sortutil::binarySearch( movedGlobal.begin(), movedGlobal.end(), e.globalRank ) )
        {
            cut.filesFirstRanks.push_back( e.displayRank );
        }
    }
    std::sort( cut.filesFirstRanks.begin(), cut.filesFirstRanks.end() );
    ENSURES( cut.filesFirstRanks.size() == cut.filesFirst, "sigsCutRecordFilesFirstRanks: a files_first row is not a shown row" );
}

// What the finished block shows, from its rows after the gate and the ladder: shown rows, and the shown rows whose doc
// comment was removed (hadDoc, and no doc at emission) — the docs_dropped= value.
template<class EntryT>
inline SigsCutReport sigsCutReportOf( const std::vector<EntryT>& entries, std::size_t totalRows, const SigsTrimPlan& plan )
{
    SigsCutReport cut;
    cut.total    = totalRows;
    cut.isCapped = plan.capped;
    for( const EntryT& e : entries )
    {
        cut.shown       += e.dropped ? 0u : 1u;
        cut.docsDropped += ( !e.dropped && e.hadDoc && e.doc.empty() ) ? 1u : 0u;
        cut.docsScanCut += ( !e.dropped && e.docScanCut ) ? 1u : 0u;
        cut.lastShownRank = e.dropped ? cut.lastShownRank : std::max<std::size_t>( cut.lastShownRank, e.globalRank );
    }
    ASSUME( cut.docsDropped <= plan.docsDroppable );   // the reservation is an upper bound (the floor keeps its doc, unless its scan was cut)
    ENSURES( cut.shown <= cut.total );
    return cut;
}

// knob-honesty-068: the cut's continuation, filled from the caller's request once the cut is known. Rows dropped (not only
// shrunk) ⇒ next_offset= too (the resume index). `tokens` sizes the re-run (sigsCutNextTokens).
inline void sigsCutAttachContinuation( SigsCutReport& cut, const SigsCutContinuation* req, const std::string& invocation, std::size_t tokens )
{
    if( req == nullptr || !cut.isCapped )
    {
        return;
    }
    cut.hasContinuation = true;
    if( req->pasteHandle )
    {
        cut.next = invocation;
    }
    else
    {
        cut.nextBudgetTokens = tokens;
    }
}
inline bool sigsCutHasNextOffset( const SigsCutReport& cut ) noexcept
{
    return cut.hasContinuation && cut.isCapped && cut.shown < cut.total && cut.lastShownRank > 0;
}
// the legend clauses a cut report owes, in a fixed order: shrunk-not-dropped, the continuation's (knob-honesty-068), docs_dropped,
// docs_after_code (train 26b: lean's reorder reading joins the knob's report legend)
inline std::string sigsCutReportLegend( const SigsCutReport& cut )
{
    std::string notes;
    if( cut.isCapped && cut.shown == cut.total )
    {
        notes += kForSigsShrunkNote;
    }
    if( cut.pastTargetDisclosed && cut.pastTarget > 0 )
    {
        notes += kForPastTargetNote;
    }
    if( cut.isCapped && !cut.next.empty() )
    {
        notes += kForSigsNextNote;
    }
    if( cut.isCapped && cut.nextBudgetTokens > 0 )
    {
        notes += kForSigsNextBudgetNote;
    }
    if( sigsCutHasNextOffset( cut ) )
    {
        notes += kForSigsNextOffsetNote;
    }
    if( cut.docsDropped > 0 )
    {
        notes += kForDocsDroppedNote;
    }
    if( cut.docsScanCut > 0 )
    {
        notes += kForDocScanCutNote;
    }
    if( cut.docsAfterCode > 0 )   // the docs reorder's reading (reorderDocsAfterCode; the --for and MCP `for` splices)
    {
        notes += kForDocsAfterCodeNote;
    }
    if( cut.filesFirst > 0 )   // the head round-robin's reading (reorderHeadRoundRobin)
    {
        notes += kForFilesFirstNote;
    }
    return notes;
}
// the same clauses from the five numbers of `from` a caller without a continuation reads (--from-trace): the rows and their
// cap, docs_dropped=, and the attribute-scan clause (docs_dropped= also counts a doc not looked for, #1031)
inline std::string sigsCutLegendNotesOf( const SigsCutReport& from )
{
    SigsCutReport cut;
    cut.isCapped    = from.isCapped;
    cut.shown       = from.shown;
    cut.total       = from.total;
    cut.docsDropped = from.docsDropped;
    cut.docsScanCut = from.docsScanCut;
    return sigsCutReportLegend( cut );
}
// The <sigs> open tag: `<sigs>` untrimmed; ` shown= total= capped="1"` when rows were cut or shrunk; ` docs_dropped=`
// when a shown row lost its doc comment. The bytes it adds are the ones planSigsTrim reserved.
inline std::string sigsOpenTag( const SigsCutReport& cut )
{
    std::string tag = "<sigs";
    char        nb[ 96 ];   // worst case ' shown="{}" total="{}" capped="1"' = 31 B + two 20-digit size_t = 71 B + NUL
    if( cut.isCapped )
    {
        rw::formatTo( nb, sizeof( nb ), " shown=\"{}\" total=\"{}\" capped=\"1\"", cut.shown, cut.total );
        tag += nb;
    }
    if( cut.pastTargetDisclosed && cut.pastTarget > 0 )   // forbudget-soft: the rows served past the default target
    {
        rw::formatTo( nb, sizeof( nb ), " past_target=\"{}\"", cut.pastTarget );
        tag += nb;
    }
    if( cut.docsDropped > 0 )
    {
        rw::formatTo( nb, sizeof( nb ), " docs_dropped=\"{}\"", cut.docsDropped );
        tag += nb;
    }
    if( cut.docsAfterCode > 0 )   // the docs reorder (reorderDocsAfterCode): uncharged, like e= — a disclosure never costs a row
    {
        rw::formatTo( nb, sizeof( nb ), " docs_after_code=\"{}\"", cut.docsAfterCode );
        tag += nb;
    }
    if( cut.filesFirst > 0 )   // the head round-robin (reorderHeadRoundRobin): uncharged, like docs_after_code=
    {
        rw::formatTo( nb, sizeof( nb ), " files_first=\"{}\"", cut.filesFirst );
        tag += nb;
    }
    // knob-honesty-068: the cut's continuation — the resume index, then the call (pasteable, or the MCP machine form)
    if( sigsCutHasNextOffset( cut ) )
    {
        rw::formatTo( nb, sizeof( nb ), " next_offset=\"{}\"", cut.lastShownRank );
        tag += nb;
    }
    tag += nextAttrXml( cut.next );
    if( cut.nextBudgetTokens > 0 )
    {
        rw::formatTo( nb, sizeof( nb ), " next_budget_tokens=\"{}\"", cut.nextBudgetTokens );
        tag += nb;
    }
    tag += ">";
    return tag;
}

// §B10.1 — WHY `redact` KEEPS ITS DEFAULT HERE, and it is not an oversight. W3-N1's rule is "REQUIRED, no
// default, so a new emitting clone cannot silently opt out", and packSource / packOutline / buildRecall have
// now all taken it (their `redact` is the LAST parameter, so dropping the default costs nothing). Here it is
// a MIDDLE parameter with six more defaulted parameters behind it, and C++ requires defaults to be trailing:
// removing this one is ill-formed unless churnPerFile/cloneMember/tested/amp/rankAdaptivePayload/
// payloadBudgetBytes/noteIndex all lose theirs too, which rewrites every call site across main.cpp,
// mcpverbs.h, packtask.h and tracelocus.h — four files, three concurrent lanes. packBodies is the same shape
// (four trailing defaults). So the compile net is 8 of 10, and the two the compiler cannot hold are held by
// test/fixedbufsweep.sh's population sweep instead: a new sig/body emitter shows up there as an
// unclassified site. Reordering the parameter list is the real fix and belongs to a round that owns all four
// files at once.
// H2H-Graft lane 2 (2026-09-07): the ids of the sigs rows a packer actually EMITTED, in emitted order — ONE
// mapping for both dialects (globalRank is 1-based into the packer's (score desc, id asc) `order`). The file-grain
// tail used to exclude every file of the 40-candidate SURFACE, so a row the byte ladder trimmed (rank 5..40)
// appeared in neither section: on rocksdb three single-file answers at candidate rank 5/10/5 were served
// nowhere. The tail now excludes only the files of these rows (computeFileTail's headIds).
inline void resetShownSigIds( std::vector<NodeId>* shownIdsOut )
{
    if( shownIdsOut )
    {
        shownIdsOut->clear();
    }
}
inline void pushShownSigId( std::vector<NodeId>* shownIdsOut, const std::vector<NodeId>& order, std::uint32_t globalRank )
{
    if( shownIdsOut && globalRank >= 1 && globalRank <= order.size() )
    {
        shownIdsOut->push_back( order[ globalRank - 1 ] );
    }
}

// lean-answers lane: packSignatures' row spelling, passed as a NAMED type rather than a trailing bool, so a parameter
// another change appends after it cannot bind to it positionally (a bool argument does not convert to this aggregate).
struct SigRowSpelling
{
    bool elideZeroMetrics = false;   // omit a zero cx=/ccx=/in= on a row (SigRowFacts::elideZero); the legend says absent = 0
    bool foldRepeatedText = false;   // SIZE-3a: a row whose doc+signature text repeats an earlier row's prints same_as= instead of it
};
// SIZE-3a (size-trim): the shortest doc+signature text a row folds (shorter text costs less than the attribute naming its twin)
inline constexpr std::size_t kSigFoldTextMinBytes = 40;
// SIZE-3a: the n= a repeat of `text` names, or "" to print the text: the first earlier row that printed it, unless another earlier
// row with that n= printed a different text (an overload, or a same-named function in another file: same_as= names its source by
// n=, so the reader could take the wrong signature; CodeRabbit 4505000660). `printed` is every row that printed its text, in order.
// SUPER-LINEAR AUDIT ROW 18 — MEASURED COLD, 2026-11-29 (lane/quad-serialize-finds). Both walks are linear in `printed` and the caller
// below runs one per row, so the shape is rows^2 string compares. `printed` is the budgeted sig rows: 40 by default, 137 at the widest
// reachable (llvm-project --for --pack-top-n=200 --token-budget=20000000 — forTopN does read --pack-top-n, but adaptiveCut and
// relevanceFloorCut clamp it back), which is 14,478 compares, MEASURED at 1.6e6 instructions retired, 0.0079% of that verb. A hash from
// text to its first n= would serve the find_if, but NOT the any_of: the ambiguity test keys on src->second, the n= of the FIRST earlier
// row carrying this text, so `printed` stays the ordered truth and any index would need a second side-table from n= to "did a different
// text print under it". Not worth either at 137 rows.
inline std::string_view sameAsSourceOf( const std::vector<std::pair<std::string, std::string_view>>& printed, std::string_view text )
{
    const auto src = std::ranges::find_if( printed, [ & ]( const auto& row ) { return row.first == text; } );
    if( src == printed.end() )
    {
        return {};
    }
    const bool ambiguous = std::ranges::any_of( printed, [ & ]( const auto& row ) { return row.second == src->second && row.first != text; } );
    return ambiguous ? std::string_view() : src->second;
}
// The value of ` name="…"` inside one tag's attribute text, or "" (SIZE-3a moved it here from forfilesyms.h: the <d> head too; the answer's own markup: no attribute holds a raw quote).
inline std::string_view attrOf( std::string_view tag, std::string_view name )
{
    for( std::size_t at = tag.find( name ); at != std::string_view::npos; at = tag.find( name, at + 1 ) )
    {
        const std::size_t eq = at + name.size();
        if( at > 0 && tag[at - 1] == ' ' && eq + 1 < tag.size() && tag[eq] == '=' && tag[eq + 1] == '"' )
        {
            const std::size_t close = tag.find( '"', eq + 2 );
            return close == std::string_view::npos ? std::string_view() : tag.substr( eq + 2, close - eq - 2 );
        }
    }
    return {};
}


// WHERE AN ELEMENT'S OPEN TAG STARTS AND ENDS — by structure, never by punctuation: skip leading comment nodes (a legend can
// carry a tag-like NAME in prose, e.g. `n=<file-scope>`), then take the '>' that closes the element found. Moved here from
// packtask.h (PB1) so the headers that read it (handoffwindow.h, forgraphverb.h) no longer include the bundle assembler, which
// now includes forpage.h — a chain that reaches back to them.
struct SectionOpenTag
{
    std::size_t start = std::string::npos;   // offset of the element's '<'
    std::size_t end   = std::string::npos;   // offset of the '>' that closes THAT tag
};
inline SectionOpenTag findSectionOpenTag( std::string_view xml, std::string_view element ) noexcept
{
    SectionOpenTag t;
    std::size_t    i = 0;
    while( i < xml.size() )
    {
        if( xml.compare( i, 4, "<!--" ) == 0 )
        {
            const std::size_t close = xml.find( "-->", i );
            if( close == std::string_view::npos )
            {
                return t;   // an unterminated comment: refuse rather than guess where the element begins
            }
            i = close + 3;
            continue;
        }
        if( xml.compare( i, element.size(), element ) == 0 )
        {
            const std::size_t close = xml.find( '>', i );
            if( close != std::string_view::npos )
            {
                t.start = i;
                t.end   = close;
            }
            return t;
        }
        return t;   // something other than a comment or the element we restate — refuse
    }
    return t;
}

// Does `element`'s open tag (findSectionOpenTag: leading comments skipped) carry ` attr=<quoted>`? Read off the tag alone, so a match
// inside the element's own content (a served body's CDATA) never counts. False when the element is not there.
inline bool sectionOpenTagHas( std::string_view xml, std::string_view element, std::string_view attr, std::string_view quoted ) noexcept
{
    const SectionOpenTag tag = findSectionOpenTag( xml, element );
    if( tag.start == std::string::npos )
    {
        return false;
    }
    const std::string_view open = xml.substr( tag.start, tag.end - tag.start );
    for( std::size_t at = open.find( attr ); at != std::string_view::npos; at = open.find( attr, at + 1 ) )
    {
        if( open[ at - 1 ] == ' ' && open.substr( at + attr.size() ).starts_with( '=' ) && open.substr( at + attr.size() + 1 ).starts_with( quoted ) )
        {
            return true;
        }
    }
    return false;
}


inline void packSignatures( std::FILE* out, const IngestResult& ing, const std::vector<float>& rank,
                            int topN, std::size_t budgetBytes,
                            bool metrics = false, const std::vector<std::uint32_t>* fanIn = nullptr,
                            const std::vector<char>* impure = nullptr, RedactCounts* redact = nullptr,
                            const std::vector<std::uint32_t>* churnPerFile = nullptr,   // Q3 per-FILE recent-commit count (git; omit w/o git)
                            const std::vector<std::uint8_t>*  cloneMember  = nullptr,   // Q3 per-symbol: 1 = a member of a duplicate-clone group
                            const std::vector<std::uint8_t>*  tested       = nullptr,   // Q3 per-symbol: 1 = referenced from a test-path file
                            const std::vector<std::uint32_t>* amp          = nullptr,   // Q3 per-symbol change-amplification (callers + co-change partners)
                            bool rankAdaptivePayload = false,    // B0.3: rank-adaptive doc/sig budget (--for lens only; see the constants above)
                            std::size_t payloadBudgetBytes = 0,  // H1 (B0 r2): GLOBAL byte budget for this <sigs> block — 0 = no global
                                                                 //   budget (the pre-H1 path, byte-identical); only the --for lens and the
                                                                 //   MCP `for` verb pass one (kForPayloadBudgetBytes minus the sibling blocks)
                            const notes::NoteIndex* noteIndex = nullptr,   // L3: field notes — surfaces <note> children on each <f>
                                                                            //   (path target) and <d> (canonical-id target). nullptr ⇒ INERT
                                                                            //   (byte-identical). W3-N2: note bytes are CHARGED to the budget
                                                                            //   (as the JSON sibling charges them) but the ladder never TRIMS a
                                                                            //   note — user-attached memory always survives; the payload around
                                                                            //   it shrinks to make room. Charging nothing put a note-heavy tree
                                                                            //   56% over a tight --token-budget the JSON mode honored.
                            std::string_view rootArg = {},   // R-E (2026-08-17): same single-root-only root
                                                             // argument serialize() takes — see its comment.
                            SigLensRules lensRules = SigLensRules::None,   // the --for lens's rules (SigLensRules): RelevanceFloor =
                                                             //   LB-A, drop the zero-score TAIL of the kept head rather than
                                                             //   padding the quota with it (relevanceFlooredKeep above);
                                                             //   EndLine = e= on every rank-adaptive row (defEndLine). None ⇒
                                                             //   byte-identical to the path before either rule.
                            std::size_t* droppedPositiveOut = nullptr,   // A2 (survey card, 2026-09-03): how many
                                                             //   POSITIVE-scored candidates (rank>0) within the kept
                                                             //   head never reached the emitted <sigs> — cut either
                                                             //   by the collection-phase byte budget or by the H1
                                                             //   ladder's step F. nullptr ⇒ caller does not want it
                                                             //   (no extra cost). Only meaningful on the rank-adaptive
                                                             //   ladder path below; left at 0 on every other path —
                                                             //   see droppedPositiveCount above for the shared arithmetic.
                            std::vector<NodeId>* shownIdsOut = nullptr,   // lane 2 (2026-09-07): the ids of the rows this call
                                                             //   EMITTED, emitted order — see pushShownSigId. nullptr ⇒ not
                                                             //   wanted. Filled on the flat lens path only.
                            bool* cappedOut = nullptr,       // did the H1 ladder TRIM this block? The JSON twin
                                                             //   (packSignaturesJson outCapped) has always reported it;
                                                             //   this side made the caller re-read the rendered bytes for
                                                             //   the same fact. A caller needs it to splice the legend
                                                             //   clause defining the budget_bytes= the capped open tag
                                                             //   carries — a clause that must cost nothing when the
                                                             //   ladder did not fire.
                            std::string_view topRowNext = {},    // L-W (forpage.h): the r=1 row's next= when the caller
                                                             //   judged the answer THIN (the widening page); "" ⇒ the
                                                             //   --expand body follow-up, byte-identical to before.
                            SigsCutReport* cutOut = nullptr,   // cut-fix lane A: the tag's shown/total/docs_dropped/capped,
                                                             //   for the caller's legend splices. Lens path only; zeroed
                                                             //   (nothing cut) on every other path. knob-honesty-068: its
                                                             //   continuationRequest is an INPUT, read before the reset.
                            SigRowSpelling spelling = {},    // lean-answers lane: the --for lens's zero cx=/ccx=/in= omitted
                                                             //   (SigRowFacts::elideZero); its legend says absent = 0. Default ⇒
                                                             //   byte-identical (pack-task, from-trace and the map stay as they were).
                            std::uint32_t rankBase = 0 )       // d1/paging (#294): 1-based GLOBAL candidate-rank base for the windowed
                                                             //   serving (0 = the un-windowed default, byte-identical) — a continuation
                                                             //   page's rows carry their GLOBAL r= (page 2's first row is r=201, not
                                                             //   r=1: the rank-adaptive doc/sig tiers and the r=1 row's next= hint key
                                                             //   on GLOBAL rank), so pages merge without duplicate r=
{
    const MemberOwners sigOwners( ing );   // QUALNAME-1: one owner pass per <sigs> block, a binary search per row
    const SigsCutContinuation* const cutNext = cutOut != nullptr ? cutOut->continuationRequest : nullptr;
    // forbudget-soft: the two other INPUTS the report carries (the row-drop budget and whether past_target= is printed), read
    // before the reset like the continuation request
    const std::size_t rowDropBudgetIn     = cutOut != nullptr ? cutOut->rowDropBudgetBytes : 0u;
    const bool        pastTargetDisclosed = cutOut != nullptr && cutOut->pastTargetDisclosed;
    if( cutOut )
    {
        *cutOut = SigsCutReport {};
        cutOut->continuationRequest = cutNext;
        cutOut->rowDropBudgetBytes  = rowDropBudgetIn;
        cutOut->pastTargetDisclosed = pastTargetDisclosed;
    }
    if( droppedPositiveOut )
    {
        *droppedPositiveOut = 0;   // default: unset until the ladder path (below) computes the real count
    }
    if( cappedOut )
    {
        *cappedOut = false;   // default: no ladder ran, or it ran and trimmed nothing
    }
    resetShownSigIds( shownIdsOut );
    // budgetBytes == 0 ⇒ UNLIMITED (A3-F1): the MCP `for` verb has no byte budget, and 0 must never mean
    // "cap at zero bytes" (the cap fired before the first signature and emitted a bare <sigs></sigs>).
    // Matches buildRecall's "0 = no cap" convention; the CLI always passes a real budget (default 64 KB).
    if( budgetBytes == 0 )
    {
        budgetBytes = SIZE_MAX;
    }

    const std::size_t S = ing.symbols.size();
    // R-E: same convention serialize()'s pathRel uses — fileNoteTarget() below is UNAFFECTED (D5: it takes
    // the raw ing.files[] spelling and relativizes it against the NoteIndex's OWN root for the LOOKUP key,
    // never the displayed p=), so only the two `<f p=…>` sites and their byte-length estimate use this.
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto         pathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };

    // top-N symbols by (rank desc, id asc)
    std::vector<NodeId> order( S );
    for( NodeId i = 0; i < S; ++i )
    {
        order[i] = i;
    }
    sortutil::radixSortByScoreDescId( order, rank );
    std::size_t keep = std::min<std::size_t>( topN > 0 ? std::size_t( topN ) : S, S );
    if( hasSigLensRule( lensRules, SigLensRules::RelevanceFloor ) )
    {
        keep = relevanceFlooredKeep( order, rank, keep );   // LB-A: shrink, never pad
    }

    // bucket kept symbols by file; files ordered by first-seen (best) rank
    std::vector<std::vector<NodeId>> buckets( ing.files.size() );
    std::vector<std::uint32_t>       fileOrder;
    std::vector<char>                seen( ing.files.size(), 0 );
    for( std::size_t k = 0; k < keep; ++k )
    {
        const std::uint32_t f = ing.symbols[ order[k] ].fileId;
        if( !seen[f] ) { seen[f] = 1; fileOrder.push_back( f ); }
        buckets[f].push_back( order[k] );
    }

    // B0.3: the payload rule keys on each kept symbol's GLOBAL rank (collection below is file-major and
    // source-ordered inside a file, so the rank must be recorded before the per-file re-sort; P7 then sorts
    // the collected rows back into this order for emission). 1-based; 0 = not kept.
    std::vector<std::uint32_t> globalRankOf;
    if( rankAdaptivePayload )
    {
        globalRankOf.assign( S, 0 );
        for( std::size_t k = 0; k < keep; ++k )
        {
            globalRankOf[order[k]] = rankBase + std::uint32_t( k + 1 );   // + rankBase: the WINDOWED serving's global base
        }
    }

    XmlWriter         w( out );
    std::vector<char> esc;
    std::size_t       used = 0;

    // ── H1 (B0 round 2): two-phase GLOBALLY-BUDGETED emission for the lens serving ───────────────────
    // Derive every entry exactly as the streaming loop below would (same gates, same rank tiers, same
    // budgetBytes accounting, same redaction order) but into memory; then, if the exact emitted byte
    // count exceeds payloadBudgetBytes (0 = no ladder), walk the deterministic trim LADDER
    // (kForPayloadBudgetBytes doc above) until it fits; then emit.
    //
    // P7 (terminality round A, lane R, 2026-09-05): EVERY rank-adaptive caller (--for, --for --json's XML
    // twin, MCP for, --pack-task's ranking, --from-trace) takes this path now, budgeted or not, and the
    // emission is FLAT IN RANK ORDER — `<d l= n= [id=] p= … r=>` rows with r= strictly increasing, no
    // <f p=> wrapper. The old shape bucketed the kept head by file (files in first-seen-rank order, rows in
    // SOURCE order inside each wrapper), so this repo's `--for="rank graph teleport"` read `r= 15 8 5 2 7 1
    // …` — the r=1 row sixth, under a file whose best row was r=15 — and the legend told the reader to
    // "sort by r=", i.e. to do the tool's job. An agent reads a bundle top-down; the first row is the one
    // it opens, so rank order is what makes the first row the terminating one (METHODOLOGY §9 #1). The
    // collection loop below is still file-major (a file is read once, its rows cut from one buffer); only
    // the emission order and the ladder's drop order (trimSigLadder step F) changed. Each row's p= (and
    // layer=) is rendered by sigRowHead; a FILE note rides the file's best-ranked live row as a
    // <note … p="FILE"> child (appendOneNote), charged once as the file's wrapBytes and released with its
    // last live row — the wrapper's old accounting, minus the wrapper. Gate: test/forrankordercheck.sh.
    if( rankAdaptivePayload )
    {
        struct SigFile
        {
            std::uint32_t fileId     = 0;
            std::size_t   wrapBytes  = 0;   // exact emitted bytes of the file's note children (nothing else is per-file now)
            std::string   notes;            // W3-N2: file notes, PRE-RENDERED so wrapBytes is exact (P7: each carries p="FILE")
            std::size_t   liveCount  = 0;   // non-dropped entries (the notes are dropped when this hits 0)
        };
        struct SigEntry
        {
            std::uint32_t globalRank = 0;   // 1-based global rank — the ladder's only rank input
            std::size_t   fileSlot   = 0;   // index into sigFiles (P7: the ladder releases the file's notes at liveCount 0)
            std::string   head;             // the exact "<d …>" opening tag
            std::size_t   elidedBytes = 0;  // lean-answers lane: the zero cx=/ccx=/in= bytes `head` omits, still CHARGED by
                                            //   entryCost so the ladder keeps exactly the rows it kept before the elision
            std::string   doc;              // RAW doc text after the rank tiers ("" ⇒ no <doc> child)
            std::string   sig;              // RAW one-line signature after the rank tiers
            std::string   notes;            // W3-N2: this symbol's note children, PRE-RENDERED (the JSON sibling's shape)
            bool          dropped    = false;
            bool          positive   = false;   // A2: rank[id] > 0 at collection time (the disclosure's own definition of "positive")
            bool          hadDoc     = false;   // the source HAS a doc comment here (before the rank tiers) — docs_dropped= counts
                                                //   the shown rows where this is true and `doc` is empty at emission
            bool          docScanCut = false;   // #1031: the attribute scan stopped before a doc (SymbolDocRead::scanCut); hadDoc too
            std::uint32_t endLine    = 0;       // e= (defEndLine), 0 = not printed; spliced at emission, OUTSIDE `head` and so
                                                //   outside every byte the gate and the ladder charge (writeSigHeadWithEnd)
            std::uint32_t displayRank = 0;      // the r= this row is SHOWN with: globalRank, unless reorderDocsAfterCode moved it
            NodeId        id          = 0;      // the row's symbol, and the head's other inputs — re-rendered when displayRank moves
            std::string   lensRun;              //   the churn/amp/clone/tested attribute run (qbuf)
            bool          pureSig     = false;
        };
        std::vector<SigFile>  sigFiles;
        std::vector<SigEntry> entries;

        // A2: the kept head's own positive-score population (LB-A's floor already narrows --for's `keep` to
        // exactly this set; --pack-task's eligibleIds does not, so this is computed fresh rather than assumed).
        std::size_t candidatePositives = 0;
        for( std::size_t k = 0; k < keep; ++k )
        {
            if( rank[ order[k] ] > 0.0f ) { ++candidatePositives; }
        }
        std::size_t positivesContentSkipped = 0;   // A2: positives lost to a CONTENT reason, never the budget

        // phase 1 — collect every kept row (same skip gates and rank tiers as the streaming loop). The budgetBytes gate is
        // NOT applied here: this walk is file-major, so a gate inside it cut in reading order, not rank order. It runs on
        // the rank-sorted rows below (gateSigRowsRankFirst).
        for( std::uint32_t f : fileOrder )
        {
            std::FILE* in = std::fopen( diskPath( ing, std::uint32_t( f ) ).c_str(), "rb" );
            if( !in )
            {
                // A2: this file's whole bucket never gets a content-skip OR a collection attempt below — it is
                // a content reason (the file is gone), not a budget one, so tally it here before the `continue`.
                for( NodeId missed : buckets[f] )
                {
                    if( rank[missed] > 0.0f ) { ++positivesContentSkipped; }
                }
                continue; // graceful: file gone
            }
            std::string src;
            char        buf[ 4096 ];
            std::size_t n;
            while( ( n = std::fread( buf, 1, sizeof( buf ), in ) ) > 0 )
            {
                src.append( buf, n );
            }
            std::fclose( in );

            std::vector<NodeId>& syms = buckets[f];
            std::sort( syms.begin(), syms.end(), [ & ]( NodeId a, NodeId b )
            { return ing.symbols[a].sigStartByte < ing.symbols[b].sigStartByte; } );
            const std::vector<std::uint32_t> lineBreaks = hasSigLensRule( lensRules, SigLensRules::EndLine ) ? lineBreaksOf( src )
                                                                                                            : std::vector<std::uint32_t>{};

            SigFile sf;
            sf.fileId    = f;
            sf.notes     = renderNoteChildren( noteIndex, fileNoteTarget( noteIndex, ing.files[f] ), esc, pathRel( f ) );   // W3-N2 + P7 (p="FILE")
            sf.wrapBytes = sf.notes.size();                                                                              //   charged, never trimmed
            const std::size_t fileSlot = sigFiles.size();
            for( NodeId id : syms )
            {
                const Symbol&     s = ing.symbols[id];
                const std::size_t a = s.sigStartByte, b = s.sigEndByte;
                if( a >= src.size() || b > src.size() || a >= b )
                {
                    if( rank[id] > 0.0f ) { ++positivesContentSkipped; }   // A2: a content reason, not the budget
                    continue;
                }

                std::string sig = cleanSig( src.data(), a, b, redact );
                if( sig.empty() )
                {
                    if( rank[id] > 0.0f ) { ++positivesContentSkipped; }   // A2: ditto — an empty cleaned signature
                    continue;
                }

                const std::uint32_t globalRank = globalRankOf[ id ];
                if( globalRank > kForDocExcerptRankCount )
                {
                    truncateUtf8WithEllipsis( sig, kForTailSigBytes );
                }

                const bool  pureSig = pureFromSig( sig, s.lang ) && !( impure && id < impure->size() && (*impure)[id] );
                const char* pure    = pureSig ? " pure=\"1\"" : "";

                char qbuf[ 80 ];  qbuf[ 0 ] = '\0';
                {
                    char* qp = qbuf; char* const qe = qbuf + sizeof( qbuf );
                    // see the sibling appendf above — including why the clamp is kept rather than replaced
                    // by format_to_n's .out, which silently widens the buffer by one byte.
                    const auto appendf = [ & ]< class... A >( std::format_string<A...> fmt, A&&... args )
                    {
                        // see the sibling appendf: clamp by out-pointer, never by would-have-written size.
                        if( qp < qe )
                        {
                            const auto r = std::format_to_n( qp, ( qe - qp ) - 1, fmt, std::forward<A>( args )... );
                            qp  = r.out;
                            *qp = '\0';
                        }
                    };
                    if( churnPerFile && f < churnPerFile->size() && (*churnPerFile)[f] > 0 )
                    {
                        appendf( " churn=\"{}\"", (*churnPerFile)[f] );
                    }
                    if( amp && id < amp->size() && (*amp)[id] > 0 )
                    {
                        appendf( " amp=\"{}\"", (*amp)[id] );
                    }
                    if( cloneMember && id < cloneMember->size() && (*cloneMember)[id] )
                    {
                        appendf( " clone=\"1\"" );
                    }
                    if( tested && id < tested->size() && (*tested)[id] )
                    {
                        appendf( " tested=\"1\"" );
                    }
                }

                const SigRowFacts rowFacts{ metrics, fanIn, qbuf, pure, globalRank, topRowNext, spelling.elideZeroMetrics, &sigOwners };
                std::string head = sigRowHead( ing, id, rowFacts, esc, rootArg );   // d1: rank fact (ladder path)

                SymbolDocRead docRead = symbolDocRead( src, s );
                std::string   doc     = std::move( docRead.text );
                redactInPlace( doc, redact );
                const bool hadDoc = !doc.empty() || docRead.scanCut;   // a cut scan: a doc may be above, not printed (docs_dropped=)
                if( globalRank > kForDocExcerptRankCount )
                {
                    doc.clear();   // the rank tier — disclosed as docs_dropped= on the tag, never silent
                }
                else if( globalRank > kForDocFullRankCount )
                {
                    truncateUtf8WithEllipsis( doc, kForDocExcerptBytes );
                }

                SigEntry e;
                e.globalRank = globalRank;
                e.fileSlot   = fileSlot;
                e.head       = std::move( head );
                e.elidedBytes = sigRowZeroElidedBytes( ing.symbols[ id ], rowFacts, id );
                e.doc        = std::move( doc );
                e.sig        = std::move( sig );
                e.notes      = renderNoteChildren( noteIndex, symbolNoteTarget( noteIndex, ing, s ), esc );   // L3/D5 key + W3-N2 pre-render
                e.positive   = rank[id] > 0.0f;   // A2: this symbol's own score, at collection time
                e.hadDoc     = hadDoc;
                e.docScanCut = docRead.scanCut;
                e.endLine    = hasSigLensRule( lensRules, SigLensRules::EndLine ) ? defEndLine( s, lineBreaks, src.size() ) : 0u;
                e.displayRank = globalRank;
                e.id          = id;
                e.lensRun     = qbuf;
                e.pureSig     = pureSig;
                entries.push_back( std::move( e ) );
                ++sf.liveCount;
            }
            sigFiles.push_back( std::move( sf ) );
        }
        // P7: rank order — the emission order AND the ladder's drop order (globalRank is unique per entry,
        // so the sort is a total order and the output stays deterministic)
        std::stable_sort( entries.begin(), entries.end(), []( const SigEntry& a, const SigEntry& b ) { return a.globalRank < b.globalRank; } );
        // the budgetBytes gate, RANK FIRST: it cuts the rank tail, and the cut rows stay in total= (gateSigRowsRankFirst)
        const std::size_t gateCut   = gateSigRowsRankFirst( entries, sigFiles, budgetBytes );
        const std::size_t totalRows = entries.size() + gateCut;

        // exact emitted byte count of the block as collected
        const auto entryCost = [ & ]( const SigEntry& e ) -> std::size_t
        {
            if( e.dropped )
            {
                return 0;
            }
            std::size_t c = e.head.size() + e.elidedBytes + 4;                       // "<d …>" + "</d>" (+ the elided zeros, see SigEntry)
            if( !e.doc.empty() )
            {
                c += 11 + escapeXml( e.doc, esc ).size(); // "<doc>" + "</doc>"
            }
            c += escapeXml( e.sig, esc ).size();
            return c + e.notes.size();                                               // W3-N2: notes are pre-rendered, so their
            //   EXACT emitted size is known (jsonSigEntryCost)
        };
        // extent honesty: a flagged row carries extent_suspect=, and its reading rides this same block — CHARGED here,
        // so the ladder budgets it like every other byte it writes. Over-reserved only when the ladder later drops every
        // flagged row; then the reading is not written and those bytes simply go unused.
        const auto isFlaggedEntry  = [ & ]( const SigEntry& e ) { return ing.symbols[ order[ e.globalRank - 1 ] ].extentSuspect != 0; };   // globalRank is 1-based
        const bool anyFlaggedEntry = std::any_of( entries.begin(), entries.end(), isFlaggedEntry );
        std::size_t total = 6 + 7 + ( anyFlaggedEntry ? kExtentSuspectRowLegend.size() : 0u );   // "<sigs>" + "</sigs>" (+ the reading)
        for( const SigFile& sf : sigFiles )
        {
            total += sf.wrapBytes;
        }
        for( const SigEntry& e : entries )
        {
            total += entryCost( e );
        }

        // the tag's own attributes cost bytes — budget the trimmed state INCLUDING them (planSigsTrim; capture-audit
        // 2026-09-04 for the shown=/total= marker, cut-fix lane A for docs_dropped=).
        // knob-honesty-068: the continuation a capped tag carries — sized from the UNTRIMMED block; exempt (a disclosure never
        // costs a row), so the plan reserves nothing for it
        const std::string cutNextInv    = cutNext != nullptr ? sigsCutNextInvocation( *cutNext, total ) : std::string();
        const std::size_t cutNextTokens = cutNext != nullptr ? sigsCutNextTokens( total, cutNext->fixedBytes ) : 0u;
        const SigsTrimPlan plan = planSigsTrim( entries, totalRows, gateCut, total, payloadBudgetBytes,
                                                sizeof( " shown=\"\" total=\"\" capped=\"1\"" ) - 1,
                                                sizeof( " docs_dropped=\"\"" ) - 1 );
        SigLadderOutcome ladder;
        if( plan.ladderFires )
        {
            // one ladder ACTION on one entry, tail-first; every action re-checks the budget so the ladder
            // stops at the first fitting state. Pure function of (global rank, the kFor* constants) — the
            // ladder itself is trimSigLadder() above, shared verbatim with the JSON sibling (§A4a).
            // forbudget-soft: step F aims at the caller's row-drop budget when it asked for a wider one (the --for default's
            // runaway guard, an explicit soft target); the shrink steps keep aiming at payloadBudgetBytes
            ladder = trimSigLadder( entries, sigFiles, total, plan.effectiveBudget, entryCost,
                                    sigsRowDropEffective( plan, payloadBudgetBytes, rowDropBudgetIn, totalRows ) );
        }
        const std::size_t totalAfterLadder = total;

        // A2: the exact count, computed AFTER the ladder has made its final drop decisions (droppedPositiveCount
        // above — the shared arithmetic with the JSON sibling). Pure bookkeeping, no output bytes either way.
        if( droppedPositiveOut )
        {
            std::size_t positivesSurvived = 0;
            for( const SigEntry& e : entries )
            {
                if( e.positive && !e.dropped ) { ++positivesSurvived; }
            }
            *droppedPositiveOut = droppedPositiveCount( candidatePositives, positivesContentSkipped, positivesSurvived );
        }

        // phase 2 — emit (identical write shapes to the streaming path)
        //
        // §P8 vocabulary (see src/pageview.h, THE TRUNCATION VOCABULARY, rule 5): this marker used to be
        // payload="capped" — a STRING ENUM, the tool's only one, readable solely by string-matching the
        // literal (packtask.h did exactly that). It is now the same boolean capped= every other truncating
        // element spells, so one parser reads them all.
        // capture-audit 2026-09-04 (lens 4 / lens 1 F7 / lens 2 L5): it carries shown=/total= too. The
        // earlier "no honest S<T pair" argument was half right — a ladder step that shrinks a signature drops
        // no row — but the ladder's LAST steps drop whole entries, and on the audited binary 11 of 40
        // adaptive-kept rows vanished behind a bare capped="1" while every sibling section (<tail>, <hops>,
        // <calls>, <bodies>) said how many it was handed. shown= = rows printed, total= = rows handed to the
        // ladder; capped="1" with shown == total means every row survived but was SHRUNK (doc excerpts /
        // signature tails cut). Absent = untrimmed. Gate: truncvocabcheck.sh arms (C) + (F).
        // cut-fix lane A (2026-09-23): total= counts the rows the budgetBytes gate cut too (they used to vanish from it,
        // disclosed only through dropped_positive=), and capped="1" rides a gate-only cut. docs_dropped="N": N SHOWN rows
        // whose doc comment the rank tiers (past kForDocExcerptRankCount, always) or the ladder (steps B/D, when capped)
        // removed — the tier used to do it with no trace, so a row without <doc> read as a symbol without a doc comment.
        // cappedOut stays the LADDER's verdict: it decides the budget_bytes= splice naming the payload ceiling, and a
        // gate-only cut was not made by that ceiling.
        if( cappedOut )
        {
            *cappedOut = plan.ladderFires;
        }
        SigsCutReport cut = sigsCutReportOf( entries, totalRows, plan );
        // HEAD ROUND-ROBIN, then CODE ABOVE DOCS: the shown set is final here (the ladder ran on score order); only its order
        // may change. The moved row keeps the row spelling it was charged and shown with (both reorders).
        const auto reheadXml = [ & ]( SigEntry& e, std::uint32_t newRank )
        { e.head = sigRowHead( ing, e.id, SigRowFacts{ metrics, fanIn, e.lensRun.c_str(), e.pureSig ? " pure=\"1\"" : "", newRank, topRowNext,
                                                       spelling.elideZeroMetrics, &sigOwners }, esc, rootArg ); };
        const auto isDocRow = [ & ]( const SigEntry& e ) { return isDocsAfterCodeRow( ing, e.id ); };   // both reorders' one doc test
        std::vector<std::uint32_t> filesFirstGlobal;   // the round-robin's moved rows by globalRank (sigsCutRecordFilesFirstRanks)
        if( hasSigLensRule( lensRules, SigLensRules::HeadRoundRobin ) )
        {
            const bool docsLast = hasSigLensRule( lensRules, SigLensRules::DocsAfterCode );
            cut.filesFirst = reorderHeadRoundRobin( entries, [ & ]( const SigEntry& e ) { return ing.symbols[ e.id ].fileId; },
                                                    [ & ]( const SigEntry& e ) { return std::string_view( ing.symbols[ e.id ].name ); },
                                                    [ & ]( const SigEntry& e ) { return !docsLast || !isDocRow( e ); }, reheadXml, &filesFirstGlobal );
        }
        if( hasSigLensRule( lensRules, SigLensRules::DocsAfterCode ) )
        {
            cut.docsAfterCode = reorderDocsAfterCode( entries, isDocRow, reheadXml, &cut.docsAfterCodeRanks );   // lean-answers' zero elision included
        }
        cut.continuationRequest = cutNext;
        sigsCutRecordLadder( cut, ladder, totalAfterLadder, rowDropBudgetIn, pastTargetDisclosed );   // forbudget-soft
        sigsCutRecordPastTargetRanks( cut, entries );   // forbudget-soft: after the docs reorder renumbered them
        sigsCutRecordFilesFirstRanks( cut, entries, filesFirstGlobal );   // lane HN1: likewise
        sigsCutAttachContinuation( cut, cutNext, cutNextInv, cutNextTokens );   // nothing unless capped and asked for
        if( cutOut )
        {
            *cutOut = cut;
        }
        {
            // NOTE for anyone adding an attribute here: this open tag is BYTE-PINNED by
            // forbudgetmonotoncheck, whose invariant is that the sig section renders byte-identically at
            // the default ceiling and at any explicit ceiling above it. An attribute whose VALUE depends on
            // the run (the operative byte budget, say) breaks that identity even when every served row is
            // the same. The --for lens names its ceiling on the <ctx> root instead, spliced after this
            // render (verbs_for.h, budget_bytes=), which is why cappedOut above exists. docs_dropped= is a
            // function of the ladder's result, which that invariant already holds fixed.
            w.write( sigsOpenTag( cut ) );
        }
        // extent honesty: the row reading, charged into `total` above, written only when a flagged row survived the ladder
        if( std::any_of( entries.begin(), entries.end(), [ & ]( const SigEntry& e ) { return !e.dropped && isFlaggedEntry( e ); } ) )
        {
            w.write( kExtentSuspectRowLegend );
        }
        std::vector<char> fileNotesPending( sigFiles.size(), 1 );   // P7: a file's notes ride its FIRST live row
        std::vector<std::pair<std::string, std::string_view>> printedText;   // SIZE-3a: (doc+sig text, n=) of each row that printed its text
        for( const SigEntry& e : entries )
        {
            if( e.dropped )
            {
                continue;
            }
            // lane 2 — the LOCAL rank under rankBase: globalRank carries the WINDOWED serving's
            // global offset (#294 review), and order[] holds the WINDOW's rows in its head, so the
            // id mapping must subtract rankBase or it reads past the window into the masked tail
            // (the #362 review round's next_offset=2^32 seam).
            pushShownSigId( shownIdsOut, order, std::uint32_t( e.globalRank - rankBase ) );
            // SIZE-3a: a repeat of an earlier row's text keeps every attribute (n= l= p= r= …) and names that row instead of the text
            std::string      key = spelling.foldRepeatedText ? e.doc + '\0' + e.sig : std::string();   // tens of rows: linear scans
            std::string_view sameAs;
            if( spelling.foldRepeatedText && e.doc.size() + e.sig.size() >= kSigFoldTextMinBytes )
            {
                sameAs = sameAsSourceOf( printedText, key );
            }
            if( sameAs.empty() )
            {
                writeSigHeadWithEnd( w, e.head, e.endLine );            // e= after l=, when the lens asked and the extent is known
                if( !e.doc.empty() ) { w.write( "<doc>" );  w.write( escapeXml( e.doc, esc ) );  w.write( "</doc>" ); }
                w.write( escapeXml( e.sig, esc ) );
                if( spelling.foldRepeatedText )
                {
                    printedText.emplace_back( std::move( key ), attrOf( e.head, "n" ) );   // e.head outlives the loop (entries is not touched)
                }
            }
            else
            {
                std::string head = e.head;
                head.pop_back();   // the '>'
                head += " same_as=\"" + std::string( sameAs ) + "\">";
                writeSigHeadWithEnd( w, head, e.endLine );
            }
            w.write( e.notes );                                                // L3: symbol notes on this <d> (inert when null)
            if( fileNotesPending[ e.fileSlot ] )
            {
                fileNotesPending[ e.fileSlot ] = 0;
                w.write( sigFiles[ e.fileSlot ].notes );                       // L3/D5 + P7: the file's notes, <note p="FILE"> (rendered in phase 1)
            }
            w.write( "</d>" );
        }
        w.write( "</sigs>" );
        w.flush();
        return;
    }

    // ── the NON-lens serving (--pack-signatures on the map): file-grouped <f p=> wrappers, source order inside,
    // no r= — P7 left this shape alone (nothing here carries a rank to order by); every rank-adaptive caller
    // returned from the flat path above, so the tiers this loop used to apply under rankAdaptivePayload are gone.
    //
    // RANK FIRST, THEN GROUPED, NEVER SILENT (lane/cutfix-bodies, 2026-09-23). The byte budget used to be walked
    // FILE-MAJOR — every row of the best file, in source order, before any row of the next — so a budget that
    // ran out dropped the higher-ranked rows of later files while lower-ranked rows of earlier files shipped,
    // and the element said nothing: a bare <sigs> over a cut. The budget now walks the kept head in RANK order
    // (the same (score desc, id asc) `order` the head was chosen by) and stops at the rank tail; the rows it
    // admits are then emitted in the shape this path always had — files in first-seen-rank order, rows in
    // source order inside each — so an uncut answer is byte-identical. The cut is disclosed with the pageview.h
    // triple on the element: <sigs shown= total= capped="1">, total= being the rows handed to the byte gate.
    struct SigRowText
    {
        std::uint32_t sigStart = 0;   // the emitted (source) order inside a file; id breaks a tie
        NodeId        id       = 0;
        std::string   xml;            // "<d …>…</d>"
    };
    struct SigFileBlock
    {
        std::string             head;   // "<f p= [layer=]>" + the file's notes
        std::vector<SigRowText> rows;
    };
    std::vector<SigFileBlock>                 fileBlocks;   // first-visit (rank) order — the old fileOrder, by construction
    HashMap<std::uint32_t, std::uint32_t>     blockOf;      // fileId → index in fileBlocks
    HashMap<std::uint32_t, std::string>       srcOf;        // each file read once; "" ⇒ unreadable (its rows are skipped)
    blockOf.reserve( keep );
    srcOf.reserve( keep );
    std::size_t shownRows = 0, visitedRows = 0;
    std::size_t docsScanCut = 0;   // shown rows whose attribute scan stopped before a doc (#1031): docs_dropped= on the tag
    for( std::size_t k = 0; k < keep; ++k )
    {
        if( used >= budgetBytes )
        {
            break;   // the budget is spent: rows k.. are the rank TAIL — not shown, and counted in total= below
        }
        ++visitedRows;
        const NodeId        id = order[k];
        const Symbol&       s  = ing.symbols[id];
        const std::uint32_t f  = s.fileId;
        auto srcIt = srcOf.find( f );
        if( srcIt == srcOf.end() )
        {
            std::string text;
            if( std::FILE* in = std::fopen( diskPath( ing, std::uint32_t( f ) ).c_str(), "rb" ) )
            {
                char        buf[ 4096 ];
                std::size_t n;
                while( ( n = std::fread( buf, 1, sizeof( buf ), in ) ) > 0 )
                {
                    text.append( buf, n );
                }
                std::fclose( in );
                // the file's wrapper opens at its first visit, as it did when it led its own file-major block
                SigFileBlock blk;
                blk.head = "<f p=\"";  blk.head += escapeXml( pathRel( f ), esc );  blk.head += "\"";
                if( const char* fl = builtinLayer( rootRelPath( ing, f ) ); *fl ) { blk.head += " layer=\"";  blk.head += fl;  blk.head += "\""; }   // P3
                blk.head += ">";
                const std::string fileNotes = renderNoteChildren( noteIndex, fileNoteTarget( noteIndex, ing.files[f] ), esc );   // L3/D5
                blk.head += fileNotes;
                used += fileNotes.size();                                                                   // W3-N2: charged like the JSON wrapBytes
                blockOf.emplace( f, std::uint32_t( fileBlocks.size() ) );
                fileBlocks.push_back( std::move( blk ) );
            }
            srcIt = srcOf.emplace( f, std::move( text ) ).first;   // an unopenable file stays "" and gets no wrapper (graceful: file gone)
        }
        const std::string& src = srcIt->second;
        const auto         blk = blockOf.find( f );
        if( blk == blockOf.end() )
        {
            continue; // graceful: file gone
        }
        {
            const std::size_t a = s.sigStartByte, b = s.sigEndByte;
            if( a >= src.size() || b > src.size() || a >= b )
            {
                continue;
            }

            // compact one-line declaration (shared cleaner: stop at '{' or ';', collapse whitespace)
            std::string sig = cleanSig( src.data(), a, b, redact );
            if( sig.empty() )
            {
                continue;
            }

            const bool  pureSig = pureFromSig( sig, s.lang ) && !( impure && id < impure->size() && (*impure)[id] );   // const/non-mutating AND no transitive side-effects
            const char* pure    = pureSig ? " pure=\"1\"" : "";

            // Q3 quality lens — the steering facts folded onto the <d> block (built into a side buffer,
            // appended before pure). Each attr is emitted only when its vector is present AND the value is
            // worth a token (lean output: churn/amp only when >0; clone/tested only when the flag is set).
            // ccx already rides the metrics attrs below — the lens completes it with churn/clone/tested/amp.
            char qbuf[ 80 ];  qbuf[ 0 ] = '\0';
            {
                char* qp = qbuf; char* const qe = qbuf + sizeof( qbuf );
                // A4-F8: clamp qp to qe after each append — an un-clamped `qp += snprintf(...)` overruns on
                // truncation (the next size_t(qe-qp) underflows into an unbounded stack write). See site #1.
                // fmt is always a string literal at every call site below — the non-literal warning is
                // an artifact of routing it through the lambda parameter
                // rw::formatTo reproduces snprintf's contract EXACTLY, so the A4-F8 clamp below is kept
                // verbatim: it is applied to the same would-have-written length, and truncation therefore
                // happens at the same byte it always did.
                //
                // The obvious-looking rewrite — `qp = std::format_to_n( qp, qe - qp, ... ).out` — is WRONG,
                // and wrong in a way no fixture catches. snprintf( p, S, ... ) writes at most S-1 characters
                // PLUS a NUL; format_to_n( p, S, ... ) writes up to S and terminates nothing. It buys one
                // extra byte of room and drops the terminator. Measured 2026-09-09: that version emitted a
                // row carrying amp="1" where every previous release truncated it away, on test/ as the
                // corpus. The byte fence was green throughout — the fixture's attribute strings never reach
                // this 80-byte buffer, so only a differential run against the pre-conversion binary on a
                // REAL tree exposed it.
                //
                // What the conversion does keep: -Wformat-security is gone, because std::format_string
                // preserves compile-time checking THROUGH the lambda parameter where a const char* fmt
                // could not.
                const auto appendf = [ & ]< class... A >( std::format_string<A...> fmt, A&&... args )
                {
                    // Bound by the OUT POINTER, never by a would-have-written length. std::format_to_n's
                    // `out` is clamped to the n it was given on any implementation; its `size` is a
                    // would-have-written count that an implementation can get wrong, and this clamp used
                    // to depend on it. n is (qe-qp)-1 so the NUL below always lands in bounds, which is
                    // snprintf's "at most S-1 characters plus a terminator", byte for byte.
                    if( qp < qe )
                    {
                        const auto r = std::format_to_n( qp, ( qe - qp ) - 1, fmt, std::forward<A>( args )... );
                        qp  = r.out;
                        *qp = '\0';
                    }
                };
                if( churnPerFile && f < churnPerFile->size() && (*churnPerFile)[f] > 0 )
                {
                    appendf( " churn=\"{}\"", (*churnPerFile)[f] );
                }
                if( amp && id < amp->size() && (*amp)[id] > 0 )
                {
                    appendf( " amp=\"{}\"", (*amp)[id] );
                }
                if( cloneMember && id < cloneMember->size() && (*cloneMember)[id] )
                {
                    appendf( " clone=\"1\"" );
                }
                if( tested && id < tested->size() && (*tested)[id] )
                {
                    appendf( " tested=\"1\"" );
                }
            }

            // identity (n=/id=) + descriptive facts (cx=complexity, ccx=cognitive, in=reuse-count, Q3 lens, pure)
            // d1: rank 0 = non-lens serving — r= (and P7's p=) absent by contract.
            std::string row = sigRowHead( ing, id, SigRowFacts{ metrics, fanIn, qbuf, pure, /*rank=*/0u, {}, false, &sigOwners }, esc, rootArg );
            SymbolDocRead docRead = symbolDocRead( src, s );   // L2: the human-written intent, if any
            std::string   doc     = std::move( docRead.text );
            docsScanCut += docRead.scanCut ? 1u : 0u;
            redactInPlace( doc, redact );                    // a doc-comment body can hold a pasted secret
            if( !doc.empty() ) { row += "<doc>";  row += escapeXml( doc, esc );  row += "</doc>";  used += doc.size() + 12; }
            row += escapeXml( sig, esc );
            const std::string symNotes = renderNoteChildren( noteIndex, symbolNoteTarget( noteIndex, ing, s ), esc );   // L3/D5
            row += symNotes;
            row += "</d>";
            used += sig.size() + 16 + symNotes.size();                                                  // W3-N2: notes are charged, never trimmed
            fileBlocks[ blk->second ].rows.push_back( SigRowText{ s.sigStartByte, id, std::move( row ) } );
            ++shownRows;
        }
    }

    // pageview.h THE TRUNCATION VOCABULARY: the triple rides only a cut listing, so an uncut <sigs> stays bare.
    // total= = the rows handed to the byte gate (pageview.h THE TRUNCATION VOCABULARY rule 5, the lens <sigs>'s own
    // definition): the --pack-top-n window `keep`, less the visited rows that have no signature to print (an
    // unreadable span or an empty declaration is nothing cut, the packBodies bodyless rule). So capped="1" ⇔ the
    // BYTE BUDGET dropped rows of the window. The window itself is the request (the map's top-k is the same
    // shape and carries no total=); counting the whole ranking here made capped="1" ride every default call.
    ASSUME( shownRows <= visitedRows && visitedRows <= keep );
    const std::size_t totalRows = keep - ( visitedRows - shownRows );
    if( shownRows < totalRows )
    {
        char open[ 96 ];
        rw::formatTo( open, sizeof( open ), "<sigs shown=\"{}\" total=\"{}\" capped=\"1\"", shownRows, totalRows );
        w.write( open );
    }
    else
    {
        w.write( "<sigs" );
    }
    if( docsScanCut > 0 )
    {
        w.write( " docs_dropped=\"" + std::to_string( docsScanCut ) + "\"><!--" + std::string( kForDocScanCutNote ) + " -->" );   // the clause defines it here
    }
    else
    {
        w.write( ">" );
    }
    // extent honesty: the reading rides whenever the corpus holds a flagged definition — a superset of what these
    // rows can carry (defining an absent attribute costs bytes, never truth).
    if( std::any_of( ing.symbols.begin(), ing.symbols.end(), []( const Symbol& sym ) { return sym.extentSuspect != 0; } ) )
    {
        w.write( kExtentSuspectRowLegend );
    }
    for( SigFileBlock& blk : fileBlocks )
    {
        // signatures in source order for readability (id breaks a tie, so the order is total)
        std::sort( blk.rows.begin(), blk.rows.end(), []( const SigRowText& x, const SigRowText& y )
        { return x.sigStart != y.sigStart ? x.sigStart < y.sigStart : x.id < y.id; } );
        w.write( blk.head );
        for( const SigRowText& r : blk.rows )
        {
            w.write( r.xml );
        }
        w.write( "</f>" );
    }
    w.write( "</sigs>" );
    w.flush();
}

// R6 (A4-R6) — --format=candidates: a FLAT, machine-readable top-K export for an EXTERNAL reranker. One
// <cand> row per candidate carrying exactly (rank, score, name, canonical id, kind, file, line, one-line
// signature) — NO lens/quality attrs, NO doc bodies, NO nesting. The research doc's division-of-labor thesis:
// ripwire stays deterministic and offline and hands a reranker precisely the identity + score + signature it
// needs, nothing to strip. Still XML so the G4 xmllint gate holds; the flatness is what makes it cheap.
// Deterministic: (score desc, id asc) — the SAME total order packSignatures/serialize select with. `cap`
// bounds the row count (wired to --top-k); cap<=0 = every symbol. Emits exactly `keep` rows (a symbol whose
// signature span is unreadable still gets a row with an empty <sig/>) so a consumer can trust row-count==cap.
//
// §A4e/§A4f — the RANKING PROVENANCE this export used to carry none of. An external reranker was handed a
// score column with no way to know which ranker produced it (name-exact and subtoken+body BM25 live on
// different score scales — 6.66 vs 29.95 on the same corpus), whether the query's literal mentions were
// anchor-lifted, how much of the corpus the top-k cut away, or that the whole ranking rested on no textual
// evidence at all (the §P5 weak signal was string-spliced into the XML lens header, structurally out of
// reach here — for a nonsense query this exported 200 rows of s="0" as a straight-faced candidate set).
struct CandidateProvenance
{
    const char*   route    = nullptr;   // which ranker ran ("name-exact" / "subtoken+body" / "no-route" / "query"); nullptr ⇒ attribute absent
    std::uint32_t anchored = 0;         // §B8 mention-anchor lifts folded into this rank (0 is a real, emitted value)
    bool          weak     = false;     // §P5: the top raw lexical score is below the confidence threshold
    const char*   docTier  = nullptr;   // the QUERY-SHAPE document demotion (filter.h shapeDocTierTag); nullptr ⇒ absent
    const std::vector<std::uint8_t>* noiseKindOfFile = nullptr;   // NOISE-TIERS (fornoisetier.h NoiseKind per file); null/empty ⇒ no noise= column
    enum class WorktreePriorTag : std::uint8_t { None, Applied, Unavailable };
    std::string_view noiseTiers;        // NOISE-TIERS: "amalgam:2,vendored:31" — what the tiers lowered; empty ⇒ noise_tiers= absent
    WorktreePriorTag worktreePrior = WorktreePriorTag::None;
};

// The root element's opening tag. §A4f — what each attribute means, once:
//   count=/total=/capped=  the §P8 shown/total pair: `keep` rows exported out of `corpusCount` ranked
//             candidates, capped="1" ⇔ the top-k cut dropped some. The §P17 path-tier penalty is
//             query-independent and needs no per-run attribute.
//   doc_tier= the one tier that is NOT query-independent, which is exactly why it earns an attribute the
//             §P17 penalty does not: the query's own shape (a pasted trace, a pasted bug-report form)
//             scored the DOCUMENT tier down for this run only. Absent ⇒ no demotion happened.
//   route=    which ranker produced these scores. name-exact and subtoken+body BM25 do NOT share a score
//             scale (6.66 vs 29.95 on the same corpus), so comparing s= is only meaningful within one route.
//   anchored= how many query-mention anchor lifts (§B8) reshaped this rank. 0 is EMITTED, not omitted:
//             "the anchor ran and moved nothing" and "no anchor at all" must not look alike.
//   weak="1"  §P5: the top raw lexical score is below the confidence threshold — these rows rest on
//             thin-to-no textual evidence. Absent ⇒ the query cleared it (never a fabricated weak="0").
inline std::string candidatesRootTag( std::size_t keep, std::size_t corpusCount, const CandidateProvenance& prov )
{
    std::string tag = "<candidates count=\"" + std::to_string( keep )
                    + "\" total=\"" + std::to_string( corpusCount )
                    + "\" capped=\"" + ( keep < corpusCount ? "1" : "0" ) + "\"";
    if( prov.route ) { tag += " route=\"";  tag += prov.route;  tag += "\""; }
    tag += " anchored=\"" + std::to_string( prov.anchored ) + "\"";
    if( prov.weak )
    {
        tag += " weak=\"1\"";
    }
    if( prov.docTier ) { tag += " doc_tier=\"";  tag += prov.docTier;  tag += "\""; }
    if( !prov.noiseTiers.empty() ) { tag += " noise_tiers=\"";  tag += prov.noiseTiers;  tag += "\""; }
    if( prov.worktreePrior == CandidateProvenance::WorktreePriorTag::Applied ) { tag += " worktree_prior=\"applied\""; }
    else if( prov.worktreePrior == CandidateProvenance::WorktreePriorTag::Unavailable ) { tag += " worktree_prior=\"unavailable\""; }
    return tag + ">";
}

// A recall-only unit (kRankFlagNotNamed: an HTML heading or section id, ingest_docpass.h) has its offsets in the page's EXTRACTED
// text (ing.docText), not in its bytes: --expand=page.html:Heading slices it from there. nullptr for every other symbol, which
// keeps the bytes it has always been served from (a page's file node included: test/docsunitscheck.sh arm H).
inline const std::string* extractedTextOfUnit( const IngestResult& ing, const Symbol& s )
{
    if( !notNamed( s ) )
    {
        return nullptr;
    }
    const auto doc = ing.docText.find( s.fileId );
    return doc != ing.docText.end() ? &doc->second : nullptr;
}

// Where the body a verb serves for `s` starts in `src`, the text extractedTextOfUnit chose: the declaration's first byte
// (declwrap.h) in a file's own bytes, the unit's own start in an extracted doc unit (no grammar parses that text).
inline std::size_t servedBodyStart( const IngestResult& ing, const Symbol& s, std::string_view src, bool srcIsDocUnit )
{
    return srcIsDocUnit ? std::size_t( s.sigStartByte ) : declStartByte( ing, s, src );
}

// NOISE-TIERS (fornoisetier.h): the export's feature column. Its definition rides only where the tree has a detection, so every
// other export is byte-identical; a row carries noise= only when its file was detected.
inline void writeNoiseColumnLegend( XmlWriter& w, const CandidateProvenance& prov )
{
    if( prov.noiseKindOfFile != nullptr && !prov.noiseKindOfFile->empty() )
    {
        w.write( "<!-- noise=amalgam|vendored|docs on a row: its file is an amalgamated copy, a nested vendored tree or docs/demo code "
                 "(fornoisetier.h), scored x0.35 unless the task names it; noise_tiers= on the root counts, per tier, the files it lowered. -->" );
    }
}
inline void writeNoiseColumn( XmlWriter& w, const CandidateProvenance& prov, std::uint32_t fileId )
{
    static constexpr const char* kNoiseTags[4] = { "", "amalgam", "vendored", "docs" };
    if( prov.noiseKindOfFile != nullptr && fileId < prov.noiseKindOfFile->size() && ( *prov.noiseKindOfFile )[fileId] != 0 )
    {
        w.write( " noise=\"" );  w.write( kNoiseTags[( *prov.noiseKindOfFile )[fileId] & 3u] );  w.write( "\"" );
    }
}

inline void packCandidates( std::FILE* out, const IngestResult& ing, const std::vector<float>& rank, int cap,
                            RedactCounts* redact,                 // §B0/W3-N1: REQUIRED — <sig> is emitted text (nullptr = --no-redact)
                            CandidateProvenance prov = {},
                            std::string_view rootArg = {} )       // R-R (2026-08-24): same single-root-only root
                                                                  // argument serialize() takes — see its comment.
                                                                  // This lens emitted BOTH a raw p= and a raw id=
                                                                  // and was the densest absolute-path surface of
                                                                  // any verb (17 occurrences on the 6-file fixture).
{
    const std::size_t S = ing.symbols.size();
    // R-R: same convention serialize()'s pathRel uses.
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto        pathRel    = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };

    std::vector<NodeId> order( S );
    for( NodeId i = 0; i < S; ++i )
    {
        order[i] = i;
    }
    sortutil::radixSortByScoreDescId( order, rank );
    const std::size_t keep = std::min<std::size_t>( cap > 0 ? std::size_t( cap ) : S, S );

    // Per-file content cache: emit in RANK order (r=1..K) but read each needed file at most once. A top-K
    // spanning F files does F file reads, not K.
    HashMap<std::uint32_t, std::string> contents;
    const auto contentOf = [ & ]( std::uint32_t fid ) -> const std::string&
    {
        const auto it = contents.find( fid );
        if( it != contents.end() )
        {
            return it->second;
        }
        std::string s;
        if( fid < ing.files.size() )
        {
            if( std::FILE* in = std::fopen( diskPath( ing, fid ).c_str(), "rb" ) )
            {
                char b[4096];
                std::size_t n;
                while( ( n = std::fread( b, 1, sizeof( b ), in ) ) > 0 )
                {
                    s.append( b, n );
                }
                std::fclose( in );
            }
        }
        return contents.emplace( fid, std::move( s ) ).first->second;
    };

    XmlWriter         w( out );
    std::vector<char> esc;

    // §P8 collision, documented not renamed: on a <cand> row s= is the SCORE and k= the KIND tag — the exact
    // inverse of the ranked map. Neither can move (golden.xml pins one, postingscheck.sh's positional
    // regex pins the other), so the legend states it. G4: no double hyphen inside an XML comment.
    w.write( "<!-- ripwire candidates: flat top K export for an external reranker. r=rank(1 based) s=SCORE "
             "n=name id=canonical k=KIND-tag p=path l=line. Note k= is the kind here and the PageRank score in "
             "the ranked map; on this row the score is s=. Root: count= rows exported of total= RANKED CORPUS "
             "symbols (total is the corpus size, never a match count), capped=\"1\" means the top-k cut dropped "
             "some; route= names the ranker (s= is comparable only within one route); anchored= counts "
             "query-mention lifts (0 = the anchor ran and moved nothing); weak=\"1\" means the top raw lexical "
             "score is below the confidence bar, so these rows rest on thin textual evidence; doc_tier= names "
             "the query SHAPE (a pasted trace, a pasted bug-report form) that scored documents down for this "
             "run, absent when none did. -->" );
    writeNoiseColumnLegend( w, prov );
    w.write( candidatesRootTag( keep, S, prov ) );
    for( std::size_t r = 0; r < keep; ++r )
    {
        const NodeId       id  = order[r];
        const Symbol&      s   = ing.symbols[id];
        const std::string& src = contentOf( s.fileId );

        std::string sig;
        if( s.sigStartByte < s.sigEndByte && s.sigEndByte <= src.size() )
        {
            sig = cleanSig( src.data(), s.sigStartByte, s.sigEndByte, redact );
        }
        const std::string canon = canonicalIdForEmit( ing, s, rootArg );   // R-R

        char hb[ 96 ];  rw::formatTo( hb, sizeof( hb ), "<cand r=\"{}\" s=\"{:.6g}\" n=\"", r + 1, double( rank[id] ) );
        w.write( hb );  w.write( escapeXml( s.name, esc ) );
        w.write( "\" id=\"" );  w.write( escapeXml( canon, esc ) );
        w.write( "\" k=\"" );   w.write( symTag( s.kind ) );
        w.write( "\" p=\"" );   w.write( escapeXml( pathRel( s.fileId ), esc ) );   // R-R
        char lb[ 24 ];  rw::formatTo( lb, sizeof( lb ), "\" l=\"{}\"", s.line );
        w.write( lb );
        writeNoiseColumn( w, prov, s.fileId );
        w.write( ">" );
        w.write( "<sig>" );  w.write( escapeXml( sig, esc ) );  w.write( "</sig></cand>" );
    }
    w.write( "</candidates>" );
    w.flush();
}

// --expand=SYM:START-END (octocode's partial-file idea): pull a SLICE
// of a large def's body instead of the whole thing. Lines are 1-based, relative to the symbol's OWN
// first line (Symbol::line), matching what an agent already sees in --outline/--pack-signatures l=
// output — never a whole-file line number. hasRange=false ⇒ the pre-existing whole-body path (byte-
// identical; this struct's default is inert).
struct LineRange
{
    std::uint32_t startLine = 0;       // 1-based, relative to the symbol's first line; 0 ⇒ unset
    std::uint32_t endLine   = 0;       // 1-based, inclusive; 0 ⇒ unset
    bool          hasRange  = false;   // true ⇒ a --expand=SYM:START-END slice was requested for this node
};

// Slice `body` (the def's full text, [sigStartByte,endByte)) down to 1-based lines [startLine,endLine]
// relative to its own first line. Clamps out-of-range bounds to the def's actual span (never OOB, never
// throws) and UTF-8-safe (never splits a codepoint — same back-off rule as packSource/cleanSig). Returns
// the sliced text plus the CLAMPED [loLine,hiLine] (1-based) and the def's total line count, so the
// caller can emit an honest lines="lo-hi/total" marker. A reversed/malformed range (caught by the CLI
// parse below) never reaches here — but startLine>endLine is still handled defensively by swapping.
struct SlicedBody
{
    std::string   text;
    std::uint32_t loLine = 1;
    std::uint32_t hiLine = 1;
    std::uint32_t total  = 1;
};

inline SlicedBody sliceBodyLines( std::string_view body, std::uint32_t startLine, std::uint32_t endLine )
{
    // split into line spans [begin,end) (end excludes the trailing '\n', if any) — one pass, no copies yet.
    std::vector<std::pair<std::size_t, std::size_t>> lines;
    std::size_t                                      lineStart = 0;
    for( std::size_t i = 0; i < body.size(); ++i )
    {
        if( body[i] == '\n' ) { lines.emplace_back( lineStart, i ); lineStart = i + 1; }
    }
    lines.emplace_back( lineStart, body.size() );   // final line (no trailing '\n', or the text after the last one)

    const std::uint32_t total = std::uint32_t( lines.size() );
    if( startLine > endLine )
    {
        std::swap( startLine, endLine ); // defensive: never emit an inverted slice
    }
    std::uint32_t lo = startLine < 1 ? 1 : startLine;
    std::uint32_t hi = endLine   < 1 ? 1 : endLine;
    if( lo > total )
    {
        lo = total; // clamp — never index past the def's span
    }
    if( hi > total )
    {
        hi = total;
    }
    if( lo > hi )
    {
        lo = hi; // degenerate (empty def) — 1 line, both ends equal
    }

    const std::size_t byteStart = lines[ lo - 1 ].first;
    std::size_t       byteEnd   = lines[ hi - 1 ].second;

    // UTF-8-safe: neither cut point may land mid-codepoint (a continuation byte is 10xxxxxx). Line splits
    // are on '\n' (always a codepoint boundary) so this is normally a no-op; kept as the same defensive
    // back-off used elsewhere (packSource/cleanSig/docCommentBefore) in case of a corrupt/binary body.
    std::size_t bs = byteStart;
    while( bs < body.size() && ( static_cast<unsigned char>( body[bs] ) & 0xC0 ) == 0x80 )
    {
        ++bs;
    }
    while( byteEnd > bs && byteEnd < body.size() && ( static_cast<unsigned char>( body[byteEnd] ) & 0xC0 ) == 0x80 )
    {
        --byteEnd;
    }

    SlicedBody out;
    out.text   = std::string( body.substr( bs, byteEnd - bs ) );
    out.loLine = lo;
    out.hiLine = hi;
    out.total  = total;
    return out;
}

// ── §H5: THE RECORD OF WHAT packBodies ACTUALLY EMITTED ─────────────────────────────────────────────────
// `--pack-task --json` used to answer "which bodies?" a SECOND time, in a second place, from the same inputs:
// the XML pass handed every candidate to packBodies (which groups by FILE and stops on a BYTE budget), counted
// the resulting <b> elements as bodies_kept, and the JSON tail then re-sliced the first bodies_kept ids in
// RANK order and emitted each one WHOLE. Two answers, one number over both: MEASURED on this repo at
// --token-budget=8000, XML kept {redactInPlace, redactSecrets} while JSON emitted {redactInPlace,
// loadRecallBody} under bodies_kept=2; on `--pack-task="serializeJson runDefaultMap" --token-budget=5000` the
// XML truncated its single body to fit 11 800 B while the JSON shipped 42 200 B against the SAME stated
// ceiling — packBodiesJson had no budgetBytes parameter, no `used`, and no truncation vocabulary at all.
//
// The fix is not a second budget in the JSON emitter (that is how the divergence was born). packBodies is the
// ONE place the decisions live, and it now REPORTS them: which ids it emitted, the exact post-slice /
// post-compress / post-redact bytes it emitted for each, whether it truncated, and the callee rows it showed.
// The JSON dialect renders that record. Same SET, same SELECTION, same TRUNCATION, by construction — a future
// third dialect gets those for free, because there is nothing to keep in step.
//
// NOT the same BYTES, and this comment said otherwise until the wave-2 verifier caught it (F-MED-1). The
// record is taken at the push_back below, i.e. BEFORE `appendCdataSafe`, and that is not an escape — it is a
// LOSSY SCRUB: `xmlSafeByte` maps every C0 byte except \t \n \r to a space, and invalid UTF-8 becomes '?'.
// So a body containing ESC or Latin-1 bytes reaches XML scrubbed and JSON raw (measured: 140 B vs 148 B on a
// fixture whose def holds ESC + Latin-1, at every budget and under --compress/--no-redact). The divergence is
// PRE-EXISTING and base-byte-identical — the wave regressed nothing — but it is real, it is the §B12.7 C0
// dialect divergence appearing in the body payload rather than the task echo, and `bodydialectcheck` cannot
// see it because that gate asserts sets, truncations and omissions, never body bytes. Routed to the wave-3
// lane that owns this file together with §B12.7. Do not restore the unqualified claim without closing it.
//
// The record also removes a latent counting bug: bodies_kept was `countSub( bodiesStr, "<b " )`, and body text
// rides in CDATA verbatim, so any corpus body containing the literal `<b ` (HTML, a markdown table, this
// comment) inflated the count.
struct EmittedBodyCall
{
    std::string   name;
    std::uint32_t line = 0;
    std::string   sig;    // already cleaned + redacted; NOT yet XML/JSON-escaped (each dialect escapes its own way)
};

struct EmittedBody
{
    NodeId                       id          = 0;
    std::string                  text;         // post-slice/compress/redact bytes, taken BEFORE appendCdataSafe's
                                               // xmlSafeByte scrub — so NOT byte-equal to the XML CDATA when the
                                               // body carries C0 or invalid UTF-8 (see the header note, §B12.7)
    std::string                  lineSpan;     // octocode partial-fetch marker value "lo-hi/total"; empty ⇒ whole body
    bool                         isTruncated = false;
    bool                         isXmlScrubbed = false;   // §B12.7/F-MED-1: `text` (this dialect's bytes) differs from
                                                          // the XML CDATA's. Decided from the two byte strings at the
                                                          // emission, carried here so BOTH dialects can disclose it.
    std::vector<EmittedBodyCall> calls;
    std::uint32_t                callsTotal  = 0;   // outOff[id+1]-outOff[id] — the denominator behind calls.size()
    std::string                  next;              // isTruncated or isWindowed ⇒ the --expand call that serves the rest (bodyNextCall); else empty
    bool                         isOverCeiling = false;   // served past the budget: its first line alone exceeds it (BodyCut)
    bool                         isWindowed    = false;   // EXPAND-WINDOW: `text` is the body's window (expandwindow.h); `next` the rest
};

struct EmittedBodies
{
    std::vector<EmittedBody> kept;
    std::vector<NodeId>      omitted;      // exactly the ids the XML named in a `<!-- body omitted (over budget) -->`
                                           // marker, so the JSON dialect can name the SAME set and no more. Since
                                           // lane/cutfix-bodies that is EVERY body the budget dropped, including the
                                           // ones met after it was fully spent (they used to be silent in both).
    std::size_t              requested = 0; // valid ids handed in: the denominator for total=/capped=
};

// §H5: record an over-budget skip. A free function rather than an inline `if( outEmitted )`, because the one
// call site is packBodies' DEEPEST block (inside for/for/if/else) and a null-check there is the single
// statement that pushed that function's nesting metric over the bar — measured by bisection, not guessed.
inline void noteOmittedBody( EmittedBodies* out, NodeId id )
{
    if( out )
    {
        out->omitted.push_back( id );
    }
}

// The two sinks emitCalleeCallsBlock writes through. A struct rather than two more parameters: the function
// already carries nine, and W3-N1's "REQUIRED redact, no default" discipline survives because this aggregate
// has NO default member initialisers — a caller must spell both fields, including a deliberate `nullptr`.
struct CalleeCallsSink
{
    RedactCounts*                 redact;     // §B0/W3-N1: REQUIRED — the <c> callee sigs are emitted text
    std::vector<EmittedBodyCall>* recorded;   // §H5: nullptr ⇒ do not record (every caller that wants XML only)
    // COMPACT conceptual serving (docs/EVALS.md, the T3 route-narrowing round): render each callee as
    // `<c n= l=/>` — the NAME and the line, no signature text. Defaulted false, so every pre-existing
    // caller is byte-identical; only packHops passes true.
    //
    // WHY A NAMES-ONLY RENDERING EXISTS AT ALL, since a signature is strictly more information: it is 3-4x
    // cheaper (~30 B against ~110 B), and the compact bundle's whole allowance is smaller than one body's.
    // Measured on the 15-query class-B set: at the registered allowance the signature form bought 32 callee
    // rows across all 15 queries and lost the one marker the section exists to keep (`build_filter`, which
    // is reachable in the whole corpus only through another symbol's callee list); the names-only form buys
    // several times that at the same bytes. A name plus a line is also exactly what the continuation needs —
    // you expand a NAME — so the denser form is not a lesser answer for this section's actual job.
    //
    // It also reads no files: a name and a line come from the symbol table, where the signature has to be
    // sliced out of the callee's own source. Nothing is silently dropped for an unreadable span here.
    bool                          namesOnly = false;
    // Optional relevance for ORDERING a callee listing that has to be CUT. nullptr ⇒ the CSR's own node-id
    // order, which --around and --exemplar keep. --expand has no query; since lane/cutfix-bodies it passes the
    // callee NAME SPECIFICITY (calleeNameSpecificity, below: fewest same-named definitions first — measured
    // against node-id order and against PageRank, which lost to both), so its sixteen-row cut keeps the
    // bindings the resolver is surest of instead of the lowest node ids.
    //
    // A callee listing was node-id order everywhere because it is OFTEN complete, and the order of a
    // complete listing carries no claim. But both routes that render one cut it routinely — the compact
    // bundle's whole allowance is smaller than one body, and a body's own listing stops at kCalleeRowCap
    // — and an arbitrary cut of a listing is a real defect however it is disclosed: `shown="4"
    // capped="1"` is honest about the fact and silent about the choice. Every other listing in this tool
    // that can be cut is ordered by something (the ranked map by score, the caller list
    // source-before-test); this one had nothing. With a rank vector it keeps the callees the QUERY is
    // about, which is the only ordering a task lens can defend.
    //
    // Found by measurement, and worth saying so: on the class-B query about turning a filter call into
    // SQL, `split_exclude`'s nine callees were cut to the first four by node id and dropped
    // `build_filter` — the one callee the query was actually about.
    //
    // 2026-09-10: that fix reached the compact route ONLY. It was conditioned on `namesOnly && rank`, and
    // the one caller passing a rank was packHops — so packBodies' <calls> under every emitted body kept
    // the sixteen LOWEST node ids on --for, --pack-task and --from-trace, the three verbs that always
    // have a query. The ordering is a property of a CUT listing, not of a rendering, so the condition is
    // now the rank alone and packBodies threads one in (`calleeRank`); gate test/callsrankordercheck.sh.
    const std::vector<float>*     rank = nullptr;
    // FE-B: Graph::outNameOnly (parallel to outTargets), so a callee row whose edge is name-only carries via="name" — the
    // same bit --callees prints. nullptr / empty ⇒ no row is marked.
    const std::vector<std::uint8_t>* nameOnly = nullptr;
    // FE-B: set once the block's caller has been charged the via="name" legend comment it will write (packBodies/packHops
    // write it ahead of the rows, after the walk) — so the budget the walk honours already holds those bytes
    bool*                            viaLegendCharged = nullptr;
    // owner-hop (verbs_for.h THE QUESTION'S OWNER): an owner row lists its callees up to a RUNAWAY GUARD instead of the
    // sixteen a ranked row shows, and a cut listing carries the pasteable full list. Defaulted to the ranked shape, so
    // every pre-existing caller is byte-identical. `cappedNext` is already XML-escaped and written only when cut.
    std::uint32_t                    rowCap     = 16;
    std::string_view                 cappedNext;
    // attrib-multidef Q1: Graph::outProv (parallel to outTargets), so a callee row whose edge is a split arm carries prov="split";
    // nullptr / empty ⇒ no row is marked. `splitLegendCharged`: as viaLegendCharged, for its comment (kForSplitClause).
    const std::vector<std::uint8_t>* prov       = nullptr;
    bool*                            splitLegendCharged = nullptr;
    const std::vector<float>*        conf = nullptr;   // #672: Graph::outConf — conf= beside a row's prov="split". nullptr ⇒ none
    const std::vector<std::uint8_t>* link = nullptr;   // Graph::outLink: via="link" on a callee row. nullptr ⇒ none
    const std::vector<std::uint8_t>* anchor = nullptr;   // Graph::outAnchorMiss: anchor="missing" on that row. nullptr ⇒ none
    // BAND CF: the root prefix a names-only row's p= is made relative to (the <h> row's own pathRel rule); nullptr ⇒ the
    // indexed path as it stands. Read by the names-only rendering alone.
    const std::string*               rootPrefix = nullptr;
};

// The <calls> wrapper, written in front of the rows it describes (they have to be walked before `shown`
// is known). pageview.h THE TRUNCATION VOCABULARY rule 3: shown=/capped= are added ONLY when the 16-row
// cap or the byte budget actually cut the list, and they are added TOGETHER — never shown="T" capped="0"
// on a complete listing.
// `nextEscaped` (owner rows only): the continuation that lists the whole set, written beside capped="1" and only then.
inline void appendCallsBlock( std::string& out, std::uint32_t total, int shown, const std::string& rows, std::string_view nextEscaped = {} )
{
    char callsHdr[ 64 ];
    const bool cut = static_cast<std::uint32_t>( shown ) < total;
    if( cut )
    {
        rw::formatTo( callsHdr, sizeof( callsHdr ), "<calls total=\"{}\" shown=\"{}\" capped=\"1\"", total, shown );
    }
    else
    {
        rw::formatTo( callsHdr, sizeof( callsHdr ), "<calls total=\"{}\"", total );
    }
    out += callsHdr;
    if( cut && !nextEscaped.empty() )
    {
        out += " next=\"";
        out += nextEscaped;
        out += "\"";
    }
    out += ">";
    out += rows;
    out += "</calls>";
}

// The walk order for one symbol's callee listing: the CSR's own (node-id ascending) by default, or query
// relevance whenever the caller supplied a rank — see CalleeCallsSink::rank for why an arbitrarily-ordered
// CUT listing is a defect worth a sort, and for why the rendering (names-only vs signature) has no say in
// it. The tie-break is node id, so the order is TOTAL and the output stays deterministic whatever the
// scores do — a partial order here would make the bytes depend on the sort implementation, which
// CONTRIBUTING #2 rules out even when the ranking still "looks right".
//
// Extracted rather than inlined because emitCalleeCallsBlock is a budget walk with a disclosure contract
// and this is a comparator — two different things, and folding them together is what pushed that
// function's complexity from 15 to 33 in one edit. It MATERIALIZES the CSR's own order too, rather than
// signalling "walk in place" with an empty return: that saves a bounded copy (out-degree, and the listing
// is capped at 16 rows anyway) and pays for it with a branch on every emitted row.
inline std::vector<NodeId> calleeWalkOrder( NodeId id, const std::vector<std::uint32_t>& outOff,
                                            const std::vector<NodeId>& outTargets, const CalleeCallsSink& sink )
{
    std::vector<NodeId> walk( outTargets.begin() + outOff[id], outTargets.begin() + outOff[id + 1] );
    if( sink.rank == nullptr )
    {
        return walk;                                   // the CSR's own order, materialized (see below)
    }
    const std::vector<float>& rk = *sink.rank;
    std::sort( walk.begin(), walk.end(), [ & ]( NodeId a, NodeId b )
    {
        const float ra = a < rk.size() ? rk[a] : 0.0f;
        const float rb = b < rk.size() ? rk[b] : 0.0f;
        if( ra != rb )
        {
            return ra > rb;
        }
        return a < b;
    } );
    return walk;
}

// THE --expand CALLEE ORDER (lane/cutfix-bodies, 2026-09-23): FEWEST SAME-NAMED CALLABLE DEFINITIONS FIRST, node id
// breaking ties. --expand has no query to rank a cut <calls> listing by, and it used to keep the sixteen lowest node
// ids. A callee whose name has ONE callable definition in the index is a binding the name-based resolver could not
// have got wrong; one of twelve same-named defs is the likeliest mis-bind. Only CALLABLE kinds are counted — function,
// method, class/struct (a constructor call) and macro — because a variable, field or markdown heading sharing the
// name is no rival binding (review S1). Measured, that restriction moved none of the four corpora below: the
// namesakes that matter are callable ones.
//
// MEASURED, real binaries (first 60 cut listings = map fn/method rows with out>16; sqlglot has 35), node-id -> this
// order. same_file = share of the kept sixteen defined in the body's own file; reachable = own file or a file it
// directly imports (a binding-precision proxy, NOT the key): ripwire 11.5 -> 16.2 / 34.8 -> 38.8, scrapy 3.9 -> 9.4 /
// 26.6 -> 29.5, sqlglot 23.6 -> 31.4 / 50.7 -> 59.8, mypy 8.9 -> 9.5 / 75.1 -> 69.8 — reachable FALLS on mypy (cause not
// established; not the non-callable namesakes, see above), so the gain is not universal. The map's PageRank, simulated over
// --callees' full listing, is corpus-dependent: same_file 6.4 / 9.3 / 24.5 / 6.1 on the same four — below node-id
// order on ripwire and mypy, above it on scrapy and sqlglot, below this order on all four but scrapy's reachable
// (31.0 vs 29.5). The score is 1/count, so equal counts compare equal and calleeWalkOrder's node-id tie-break decides —
// a total order, byte-stable.
// the callable kinds as one declarative bit table over SymKind (the house's table-over-switch rule)
inline constexpr std::uint32_t kCallableKindBits = ( 1u << unsigned( SymKind::Function ) ) | ( 1u << unsigned( SymKind::Method ) )
                                                 | ( 1u << unsigned( SymKind::Class ) ) | ( 1u << unsigned( SymKind::Struct ) )
                                                 | ( 1u << unsigned( SymKind::NamedType ) ) | ( 1u << unsigned( SymKind::Alias ) )   // a Go conversion
                                                 | ( 1u << unsigned( SymKind::FuncType ) )                                            // `N( x )`, as Struct
                                                 | ( 1u << unsigned( SymKind::Macro ) );
static_assert( kSymKindCount <= 32, "kCallableKindBits holds one bit per SymKind" );
inline bool isCallableKind( SymKind k ) noexcept
{
    return ( ( kCallableKindBits >> unsigned( k ) ) & 1u ) != 0u;
}

inline std::vector<float> calleeNameSpecificity( const IngestResult& ing )
{
    HashMap<std::string_view, std::uint32_t> callableDefsOfName;
    callableDefsOfName.reserve( ing.symbols.size() );
    for( const Symbol& s : ing.symbols )
    {
        if( isCallableKind( s.kind ) )
        {
            ++callableDefsOfName[ std::string_view( s.name ) ];
        }
    }
    std::vector<float> score( ing.symbols.size(), 0.0f );
    for( std::size_t i = 0; i < ing.symbols.size(); ++i )
    {
        const Symbol&       s  = ing.symbols[i];
        const auto          it = callableDefsOfName.find( std::string_view( s.name ) );
        // a non-callable callee (a mis-bind to a variable, say) counts itself on top of its callable namesakes
        const std::uint32_t n  = ( it == callableDefsOfName.end() ? 0u : it->second ) + ( isCallableKind( s.kind ) ? 0u : 1u );
        ASSUME( n >= 1, "a callable symbol was counted above; a non-callable one counts itself" );
        score[i] = 1.0f / float( n );
    }
    return score;
}

// One callee of the names-only rendering (`<c n= l=/>`), COLLECTED rather than written: row 6 (2026-09-12)
// merges the same-named callees of ONE block into one row whose l= comma-joins their definition lines
// (`<c n="pick" l="203,206"/>` — two overloads, or a declaration and its definition, that used to cost a
// full row each: 716 B over the twelve --for answers of the 2026-09-12 re-measure). Walk order is kept:
// a merged row sits where its FIRST callee sat. shown= still counts callees, never rows — the legend says
// so. No file read, no signature slice, and no redaction seam: a bare identifier is not a credential shape,
// which is why this path does not take a RedactCounts the way the signature row below does.
//
// CHARGED AT WHAT IT PRINTS (PR #215 review item 8). This used to charge every callee `name + 16` whether it
// opened a row or merged into one, on the reasoning that "the merge only ever saves bytes past that charge".
// It does not: the charge is what the BLOCK'S CAP spends, so a block of overloads was billed a full row for
// each `,203` it actually printed — about 4 B charged as 20-30 — and the cap then fired early and wrote
// `capped="1"` over a listing that would have fit whole. A cap that cuts an answer it did not need to cut is
// the class METHODOLOGY §9 forbids outright: the disclosure is honest about a cut that should never have
// happened. A merge is charged the comma and the digits it appends, and nothing else.
//
// l= IS ASCENDING (same item). The list was appended in WALK order, which is the lens's RANK order, so the two
// definition lines of one overloaded name came out `l="70,69"` on one query and `l="69,70"` on another — the
// same fact in two spellings, from a document that promises determinism. Line numbers have a natural order and
// it is not the ranker's; they are sorted ascending, so a row's content depends on the row and not on how the
// walk reached it. Row ORDER is unchanged: a merged row still sits where its first callee sat.
//
// THE ROW NAMES ITS FILE (BAND CF, docs/EVALS.md amendment 11b). `l=` is a definition line, and a line with no file cannot
// be opened: 15 required gold items of the 2026-11-17 retrieval-gap partition were present in an answer as exactly this row,
// line exact, and lost. The row now prints p= when the callee is NOT in the file of the <h> row it sits under; a row with
// no p= is in that <h> row's file, and the legend says so. The path is the callee SYMBOL's own indexed file — the same
// record l= is read from — never one derived from a name, an import or the owner, so a via="name" row's p= is exactly as
// hedged as its l= already was and no more.
//
// THE FILE IS PART OF THE MERGE KEY, and that is the half that was already wrong. Same-named callees used to merge by name
// alone, so `h.render()` (html.ts:3) and `t.render()` (text.ts:9) came out as `<c n="render" l="3,9"/>`: two files' lines
// under one row. Printing one file beside that list would turn an unlocatable row into a FALSE one (gate
// test/calleerowfilecheck.sh arm (W), whose first mutation is that naive fix). Every line of one l= is now a line of one file.
struct MergedCalleeNameRow
{
    std::string_view           name;    // a view into ing.symbols — stable for the emitter's lifetime
    std::uint32_t              fileId = 0;   // the file every line below is in: part of the merge key
    std::string_view           path;    // p=: that file, when it is not the <h> row's own; empty ⇒ none printed (a view into ing.files)
    std::vector<std::uint32_t> lines;   // every definition line of that name IN THAT FILE; joined ascending at append time
    bool                       via = false;   // FE-B: these edges are name-only — merged only with rows of the same bit
    bool                       split = false;   // attrib-multidef Q1: these edges are split arms — likewise
    std::string                conf;            // #672: the split arms' ` conf="X"` — merged only with rows that print the same
    bool                       link = false;    // a markdown link — merged only with other link rows of the same name
    bool                       miss = false;    // that link named no heading — merged only with other miss rows of the same name
};

struct CalleeRowMarks
{
    bool via   = false;
    bool split = false;
    bool link  = false;
    bool miss  = false;
    std::string_view path;   // BAND CF: the callee's file when it is not its <h> row's own (calleeRowPath); empty ⇒ the row prints no p=
    std::string_view conf;   // #672: the row's ` conf="X"` (empty off a split arm, at a zero mean, or on a graph that kept no means)
};
// The path a names-only row prints for the callee `cs` of the symbol `owner`: empty when both are in one file (the row then
// reads as "in the <h> row's file"), else the callee's own indexed file, root-relative under the caller's root= as the <h>
// row's p= is. Never derived from anything but the callee symbol's own record.
inline std::string_view calleeRowPath( const IngestResult& ing, const CalleeCallsSink& sink, const Symbol& owner, const Symbol& cs )
{
    if( cs.fileId == owner.fileId || cs.fileId >= ing.files.size() )
    {
        return {};
    }
    return sink.rootPrefix == nullptr ? std::string_view( ing.files[ cs.fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ cs.fileId ], *sink.rootPrefix );
}

inline void collectCalleeNameRow( std::vector<MergedCalleeNameRow>& rows, const Symbol& cs,
                                  std::size_t& used, const CalleeCallsSink& sink, CalleeRowMarks mark = {} )
{
    const bool via = mark.via;
    const bool split = mark.split;
    const bool link = mark.link;
    const bool miss = mark.miss;
    char lb[ 16 ];
    rw::formatTo( lb, sizeof( lb ), "{}", cs.line );
    bool merged = false;
    for( MergedCalleeNameRow& r : rows )
    {
        if( r.name == cs.name && r.fileId == cs.fileId && r.via == via && r.split == split && r.conf == mark.conf && r.link == link && r.miss == miss )
        {
            r.lines.push_back( cs.line );  merged = true;
            break;
        }
    }
    if( !merged )
    {
        rows.push_back( MergedCalleeNameRow { cs.name, cs.fileId, mark.path, { cs.line }, via, split, std::string( mark.conf ), link, miss } );
    }
    // the comma and the digits a merge appends, or the whole row it opens (FE-B: plus its 11-byte via="name"; Q1: its 13-byte
    // prov="split" and #672's conf= beside it; a link row's via="link" is the same 11 bytes; BAND CF: plus ` p=""` and the path,
    // on a row that prints one)
    const std::size_t pathBytes = mark.path.empty() ? 0u : mark.path.size() + 5u;
    used += merged ? std::strlen( lb ) + 1
                   : cs.name.size() + 16 + pathBytes + ( ( via || link ) ? 11u : 0u ) + ( split ? 13u + mark.conf.size() : 0u ) + ( miss ? 17u : 0u );
    if( sink.recorded )
    {
        sink.recorded->push_back( EmittedBodyCall { cs.name, cs.line, std::string() } );   // §H5: no sig to record
    }
}

// ` p="<file>"` after a callee row's l=, when calleeRowPath named one (BAND CF's hop row and BAND BC's body row print it alike).
inline void appendCalleePathAttr( std::string& out, std::string_view path, std::vector<char>& esc )
{
    if( path.empty() )
    {
        return;
    }
    out += " p=\"";
    out += escapeXml( path, esc );
    out += "\"";
}

// …and the rows written out, once the block's walk is complete.
inline void appendMergedCalleeNameRows( std::string& callsBody, std::vector<MergedCalleeNameRow>& rows, std::vector<char>& esc )
{
    for( MergedCalleeNameRow& r : rows )
    {
        std::sort( r.lines.begin(), r.lines.end() );   // ascending, so the row reads the same whatever the walk order was
        callsBody += "<c n=\"";
        callsBody += escapeXml( r.name, esc );
        callsBody += "\" l=\"";
        for( std::size_t i = 0; i < r.lines.size(); ++i )
        {
            if( i > 0 )
            {
                callsBody += ',';
            }
            char lb[ 16 ];
            rw::formatTo( lb, sizeof( lb ), "{}", r.lines[i] );
            callsBody += lb;
        }
        callsBody += "\"";
        appendCalleePathAttr( callsBody, r.path, esc );   // after l=, so a reader keyed on `<c n= l=` still finds both
        callsBody += viaEdgeAttr( r.via, r.link );
        callsBody += anchorMissAttr( r.miss );
        callsBody += r.split ? " prov=\"split\"" : "";   // attrib-multidef Q1
        callsBody += r.split ? r.conf : std::string();   // #672
        callsBody += "/>";
    }
}

// FE-B: is the <calls> row id → cid name-only (the walk reorders, so the hedge bit is found by the target). The first
// hedged row of an answer charges the via legend it pulls in to `used`, before the row.
inline bool calleeRowVia( const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets, NodeId id, NodeId cid,
                          std::size_t& used, const CalleeCallsSink& sink )
{
    const bool via = sink.nameOnly != nullptr && edgeNameOnlyInCsr( outOff, outTargets, *sink.nameOnly, id, cid );
    if( via && sink.viaLegendCharged != nullptr && !*sink.viaLegendCharged )
    {
        used += viaNameLegendComment().size();
        *sink.viaLegendCharged = true;
    }
    return via;
}

// attrib-multidef Q1: the per-edge bytes a section's <calls> rows read — Graph::outNameOnly (via="name") and, where the caller
// asks for it, Graph::outProv (prov="split"), with the flag its prov comment's one-time charge sets (packHops passes its own to
// the owner rows). Built implicitly from outNameOnly alone, so every caller that marks no split arm passes what it always did.
struct CalleeEdgeBytes
{
    const std::vector<std::uint8_t>& nameOnly;
    const std::vector<std::uint8_t>* prov               = nullptr;
    bool*                            splitLegendCharged = nullptr;
    const std::vector<std::uint8_t>* link               = nullptr;
    const std::vector<std::uint8_t>* anchor             = nullptr;
    const std::vector<float>*        conf               = nullptr;   // #672: Graph::outConf, conf= beside prov="split"
    CalleeEdgeBytes( const std::vector<std::uint8_t>& nameOnlyBytes, const std::vector<std::uint8_t>* provBytes = nullptr,   // NOLINT: implicit
                     bool* charged = nullptr ) noexcept
        : nameOnly( nameOnlyBytes ), prov( provBytes ), splitLegendCharged( charged ) {}
};
inline CalleeEdgeBytes withAnchorEdge( CalleeEdgeBytes edges, const std::vector<std::uint8_t>* anchor ) noexcept
{
    edges.anchor = anchor;
    return edges;
}
// #672: …and the split arms' means, so a row that prints prov="split" prints conf= beside it
inline CalleeEdgeBytes withSplitConf( CalleeEdgeBytes edges, const std::vector<float>* conf ) noexcept
{
    edges.conf = conf;
    return edges;
}
// …and which of their readings the caller's own first-screen legend already carries (FE-B's via="name", Q1's prov="split"), so
// the section neither repeats nor charges them. Built implicitly from the via bit alone, as every pre-Q1 caller passes it.
struct CalleeLegendsInHead
{
    bool via   = false;
    bool split = false;
    CalleeLegendsInHead( bool viaInHead = false, bool splitInHead = false ) noexcept : via( viaInHead ), split( splitInHead ) {}   // NOLINT: implicit
};

// attrib-multidef Q1: the sink a section passes, with the split-arm bytes it reads and the flag its comment charge sets
inline CalleeCallsSink withSplitArms( CalleeCallsSink sink, const std::vector<std::uint8_t>* prov, bool* splitLegendCharged ) noexcept
{
    sink.prov               = prov;
    sink.splitLegendCharged = splitLegendCharged;
    return sink;
}
// #672: …and the arms' means, so a split row prints conf= beside prov="split"
inline CalleeCallsSink withSplitConf( CalleeCallsSink sink, const std::vector<float>* conf ) noexcept
{
    sink.conf = conf;
    return sink;
}
inline CalleeCallsSink withLinkBits( CalleeCallsSink sink, const std::vector<std::uint8_t>* link,
                                     const std::vector<std::uint8_t>* anchor = nullptr ) noexcept
{
    sink.link   = link;
    sink.anchor = anchor;
    return sink;
}

// BAND CF: the sink a hop section passes, with the root prefix its rows' p= is relative to. No root= ⇒ the indexed path as it
// stands, exactly the choice the section's own pathRel makes for its <h> rows.
inline CalleeCallsSink withRowRoot( CalleeCallsSink sink, std::string_view rootArg, const std::string& rootPrefix ) noexcept
{
    sink.rootPrefix = rootArg.empty() ? nullptr : &rootPrefix;
    return sink;
}
inline std::string calleeRowRootPrefix( std::string_view rootArg )
{
    return rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
}

// attrib-multidef Q1: is the <calls> row id → cid a split arm (and not by name alone: that row says via="name")? The first
// such row of an answer charges the comment that defines it to `used`, before the row, when the head did not define it.
inline std::string calleeRowSplitAttr( const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets, NodeId id, NodeId cid,
                                      bool via, std::size_t& used, const CalleeCallsSink& sink )
{
    if( via || sink.prov == nullptr || sink.prov->empty() || std::size_t( id ) + 1 >= outOff.size() )
    {
        return {};
    }
    const auto b  = outTargets.begin() + outOff[ id ];
    const auto e  = outTargets.begin() + outOff[ std::size_t( id ) + 1 ];
    const auto it = rw::sortutil::lowerBound( b, e, cid );   // ascending within a source (buildGraph sorts by (from, to))
    const std::size_t edge  = std::size_t( it - outTargets.begin() );
    const bool        split = it != e && *it == cid && ( *sink.prov )[ edge ] == 3u;
    if( split && sink.splitLegendCharged != nullptr && !*sink.splitLegendCharged )
    {
        used += splitArmCallsLegendComment().size();
        *sink.splitLegendCharged = true;
    }
    return split ? " prov=\"split\"" + edgeSplitConfAttrXml( sink.prov, sink.conf, edge ) : std::string();   // #672: conf= rides beside it
}

// Is the <calls> row id → cid a markdown link whose slug names no heading? Read by the names-only path BEFORE it collects the row, so
// the miss bit is part of the merge key (a good link and a missing one that share a name stay two rows).
inline bool calleeRowAnchorMiss( const CalleeCallsSink& sink, const std::vector<std::uint32_t>& outOff,
                                 const std::vector<NodeId>& outTargets, NodeId id, NodeId cid ) noexcept
{
    return sink.anchor != nullptr && edgeNameOnlyInCsr( outOff, outTargets, *sink.anchor, id, cid );
}

// A markdown link whose slug names no heading. Charges the legend once and, when `callsBody` is given, inserts the attribute
// into a signature row that already ends at `>`.
inline void applyCalleeAnchorMiss( const CalleeCallsSink& sink, const std::vector<std::uint32_t>& outOff,
                                   const std::vector<NodeId>& outTargets, NodeId id, NodeId cid, bool& legendCharged,
                                   std::size_t& used, std::string* callsBody )
{
    if( !calleeRowAnchorMiss( sink, outOff, outTargets, id, cid ) )
    {
        return;
    }
    if( !legendCharged )
    {
        used += anchorMissLegendComment().size();
        legendCharged = true;
    }
    if( callsBody == nullptr )
    {
        return;
    }
    const std::size_t cut = callsBody->rfind( '>' );
    if( cut != std::string::npos )
    {
        callsBody->insert( cut, " anchor=\"missing\"" );
        used += 17;
    }
}

// One <c> of a body's callee block. True when the row counts toward shown=.
template <typename ContentOfFn>
inline bool appendOneCalleeCall( std::string& callsBody, std::vector<MergedCalleeNameRow>& nameRows, NodeId cid, NodeId id,
                                 const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets,
                                 const IngestResult& ing, ContentOfFn&& contentOf, std::vector<char>& esc, std::size_t& used,
                                 const CalleeCallsSink& sink, bool& linkLegendCharged, bool& anchorLegendCharged )
{
    if( cid >= ing.symbols.size() )
    {
        return false;
    }
    const Symbol& cs = ing.symbols[cid];
    const bool linkRow = sink.nameOnly != nullptr && edgeNameOnlyInCsr( outOff, outTargets, *sink.nameOnly, id, cid, kEdgeLink );
    if( linkRow && !linkLegendCharged )
    {
        used += viaLinkLegendComment().size();
        linkLegendCharged = true;
    }
    const bool missRow = calleeRowAnchorMiss( sink, outOff, outTargets, id, cid );
    applyCalleeAnchorMiss( sink, outOff, outTargets, id, cid, anchorLegendCharged, used, nullptr );
    const bool nameRow = !linkRow && calleeRowVia( outOff, outTargets, id, cid, used, sink );
    const std::string_view viaAttr = viaEdgeAttr( nameRow, linkRow );
    const std::string splitAttr = calleeRowSplitAttr( outOff, outTargets, id, cid, !viaAttr.empty(), used, sink );
    if( sink.namesOnly )
    {
        const std::string_view confAttr = std::string_view( splitAttr ).substr( std::min<std::size_t>( splitAttr.size(), std::string_view( " prov=\"split\"" ).size() ) );
        collectCalleeNameRow( nameRows, cs, used, sink,
                              CalleeRowMarks{ nameRow, !splitAttr.empty(), linkRow, missRow, calleeRowPath( ing, sink, ing.symbols[ id ], cs ), confAttr } );
        return true;
    }
    const std::string& csrc = contentOf( cs.fileId );
    if( cs.sigStartByte >= cs.sigEndByte || cs.sigEndByte > csrc.size() )
    {
        return false;
    }
    const std::string sig = cleanSig( csrc.data(), cs.sigStartByte, cs.sigEndByte, sink.redact );
    if( sig.empty() )
    {
        return false;
    }
    // BAND BC: a body's callee row names its file exactly as a hop row does — the helper, the rule and the "no p= = the owner's
    // file" reading are BAND CF's (calleeRowPath); a signature row never merges, so each row's one l= is one file's line.
    const std::string_view calleePath = calleeRowPath( ing, sink, ing.symbols[ id ], cs );
    char hb[ 64 ];
    rw::formatTo( hb, sizeof( hb ), "\" l=\"{}\"", cs.line );
    callsBody += "<c n=\"";
    callsBody += escapeXml( cs.name, esc );
    callsBody += hb;
    appendCalleePathAttr( callsBody, calleePath, esc );   // after l=, as the hop row's is
    callsBody += viaAttr;
    callsBody += splitAttr;
    callsBody += ">";
    applyCalleeAnchorMiss( sink, outOff, outTargets, id, cid, anchorLegendCharged, used, &callsBody );
    callsBody += escapeXml( sig, esc );
    callsBody += "</c>";
    used += sig.size() + 24 + viaAttr.size() + splitAttr.size() + ( calleePath.empty() ? 0u : calleePath.size() + 5u );
    if( sink.recorded )
    {
        sink.recorded->push_back( EmittedBodyCall { cs.name, cs.line, sig } );
    }
    return true;
}

// §P10.1: the disclosed <calls total=... [shown=... capped="1"]> block
// for one body's 1-hop callee signatures — extracted out of packBodies so the disclosure logic doesn't
// inflate packBodies' own complexity/LOC. `total` is outOff[id+1]-outOff[id] — outTargets is deduped-per-
// source (graph.h:37), so this is exactly what a standalone `--callees=SYM` reports as count= for an
// unambiguous symbol. shown=/capped="1" are added ONLY when the 16-per-body cap or the byte budget
// actually cuts the list (pageview.h THE TRUNCATION VOCABULARY rule 3: capped= always accompanies
// shown=, and both are omitted — never shown="T" capped="0" — when the listing is complete).
template <typename ContentOfFn>
inline void emitCalleeCallsBlock( std::string& out, NodeId id, const std::vector<std::uint32_t>& outOff,
                                  const std::vector<NodeId>& outTargets, const IngestResult& ing,
                                  ContentOfFn&& contentOf, std::vector<char>& esc, std::size_t& used, std::size_t budgetBytes,
                                  const CalleeCallsSink& sink )
{
    if( id + 1 >= outOff.size() )
    {
        return;
    }
    const std::uint32_t total = outOff[id + 1] - outOff[id];
    if( total == 0 )
    {
        return;
    }

    const std::vector<NodeId> walk = calleeWalkOrder( id, outOff, outTargets, sink );   // see it for the order

    std::string                      callsBody;
    std::vector<MergedCalleeNameRow> nameRows;   // names-only rendering: collected, merged by name, written after the walk
    int                              shown = 0;
    bool                             linkLegendCharged = false;
    bool                             anchorLegendCharged = false;
    for( std::uint32_t k = outOff[id]; k < outOff[id + 1] && shown < int( sink.rowCap ) && used < budgetBytes; ++k )
    {
        const NodeId cid = walk[ k - outOff[id] ];
        if( appendOneCalleeCall( callsBody, nameRows, cid, id, outOff, outTargets, ing, contentOf, esc, used, sink,
                                 linkLegendCharged, anchorLegendCharged ) )
        {
            ++shown;
        }
    }
    appendMergedCalleeNameRows( callsBody, nameRows, esc );   // no-op on the signature rendering (nameRows stays empty)
    appendCallsBlock( out, total, shown, callsBody, sink.cappedNext );
}

// THE <bodies> DISCLOSURE (§B8.3). This was the one budgeted section element carrying NO attributes at all:
// "kept N of M" lived in the --pack-task header's comment prose while the JSON twin emitted
// bodies_total/bodies_kept, so the two dialects disclosed different amounts of one fact — and
// `truncvocabcheck`'s universal sweep could not even see the element, because every rule it applies is of the
// form "if shown= then …". It now carries the pageview.h rule-1/2/3 triple. `shown` is a RESULT of the budget
// walk rather than an input to it, so the open tag cannot be written until the walk has finished: the children
// are composed into a buffer and the tag is written in front of them. A second, non-emitting decision pass to
// pre-count `shown` was rejected — it would re-run redactInPlace over every body and double the redaction
// tally, which is §B10.2 recreated one file over.
//
// THE BUDGET WALK (§H5 sub-finding, RE-DIAGNOSED BY MEASUREMENT). The audit reported bodies_kept as
// non-monotonic in the budget and named the cause: "packBodies `break`s rather than skipping". It does not.
// The loops already skip-and-continue for a body that does not fit while budget REMAINS (the marker path
// below); the `break` fires only once `used` has reached the budget, when nothing further can fit anyway.
// Converting both breaks to skips and sweeping 8 tasks x 27 budgets (3000..16000 step 500) gives the
// IDENTICAL 5 descending steps at the IDENTICAL budgets — exactly count-neutral.
// CA4 verifier F-LOW-2: count-neutral is NOT marker-neutral, and the sentence above used to stop one word
// short. The two forms disagree on how many `<!-- body omitted (over budget): NAME -->` markers are printed
// for the SAME set of dropped bodies, because a `break` stops writing them while a skip keeps going:
// measured `--token-budget=7000` -> shown=2/6 with ZERO markers, `=8000` -> shown=2/6 with FOUR markers for
// the same four bodies. Nothing is hidden by it — the aggregate `capped="1"` plus shown=/total= carry the
// fact either way, and the JSON `bodies_omitted` key is built from the same set — but a reader diffing two
// budgets sees a marker count move without the body count moving, and is owed the reason here.
// lane/cutfix-bodies (2026-09-23) closed it rather than explaining it: the walk no longer `break`s at all.
// Every body the budget drops is named, spent budget or not, so the marker count is the omitted count.
//
// The real cause is RANK PRIORITY, and it is not a defect: bodies fill top-rank-first (and since
// lane/cutfix-bodies they really do — the walk used to run in FILE order, see THE SELECTION ORDER in the
// body), so a larger budget can
// newly admit a large high-rank body that then consumes the room several smaller low-rank ones had. MEASURED
// `--pack-task="redact secrets from emitted text"`: 5 bodies at --token-budget=6500, 2 at 7000, while the
// delivered bytes went UP (8 687 -> 11 461). Making the count monotone means filling smallest-first, i.e.
// handing an agent four small bodies it did not ask for instead of the one it did. Rank priority is the
// retrieval contract; the count is not a quality measure, and the --pack-task header now SAYS so rather than
// leaving a reader to infer a regression from a falling number.
//
// What the re-diagnosis DID fix: `budgetBytes - used` underflows a size_t whenever `used` has passed the
// budget (appendCdataSafe grows on a `]]>` split, and the callee block and notes are charged after the fit
// test), turning the fit test into "everything fits". The guard happens to mask it today, so the floored form
// is a latent trap defused, not an output change.
//
// ── V1 (octocode F2, 2026-08-15): per-file context for a --expand body ─────────────────────────────────
// The gap: --expand's body bundle carried no import list or sibling-symbol summary, so an agent reading
// one body had to spend a SECOND call (--outline on the same file, or a re-run with a bigger --top-k) just
// to learn what else lives there. ripwire already indexes both facts (ing.symbols grouped by fileId,
// ing.includes filtered by fileId) — this is a lookup, not a new extraction pass.
// A NEW per-file table, not a corpus-wide persistent index (the owner's multiple-views latitude for this
// round): an --expand call only ever touches the handful of files its requested symbols live in, so
// building a table for EVERY file in the corpus up front would price a scan `--expand` never needs. Built
// ONCE per packBodies call — one pass over ing.symbols, one over ing.includes, both filtered to just the
// files in `fileOrder` — not once per body, so a two-body file and a two-hundred-body file pay the same.
// Deterministic (source/definition order, the same order ing.symbols/ing.includes already hold); G2:
// HashMap<>, never std::map, reserved to fileOrder.size().
struct FileExpandContext
{
    // (id, name) pairs for EVERY symbol in the file, in ing.symbols order, self NOT pre-excluded (which
    // entry is "self" differs per body when a file contributes more than one requested symbol, so exclusion
    // happens at emission time, per body, against a table built once).
    std::vector<std::pair<NodeId, std::string_view>> siblings;
    std::vector<std::string_view>                     includes;   // this file's #include/import targets, source order
};

inline constexpr std::size_t kMaxExpandSibs     = 100;  // sibs= cap — a BLOW-UP GUARD, set above the tail, not a trim of the
                                                       // typical case. Symbols-per-file on this repo: median 4, p90 18, p99 85,
                                                       // max 562, so 100 clears p99 and fires on 15.8% of bodies. The previous 8
                                                       // fired on 68.5% of them and hid 89.3% of all sibling names — and its stated
                                                       // cost, "~3.5 KB per --pack-task bundle", is not reproducible: --pack-task
                                                       // emits NO sibs= at all, before P16 or after (measured 2026-09-09 against the
                                                       // pre-P16 binary). sibs= reaches exactly one verb, --expand, where 100 costs
                                                       // +36% on a single-symbol answer; --for and --pack-task are byte-identical.
                                                       // sibs_total= keeps the true count either way.
inline constexpr std::size_t kMaxExpandIncludes = 24;   // inc= cap

inline HashMap<std::uint32_t, FileExpandContext> buildFileExpandContexts(
    const IngestResult& ing, const std::vector<std::uint32_t>& fileOrder )
{
    HashMap<std::uint32_t, FileExpandContext> table;
    table.reserve( fileOrder.size() );
    for( std::uint32_t f : fileOrder )
    {
        table[f];   // ensure an entry exists even for a file with zero includes (still worth an inc-total="0" fact)
    }
    for( const Symbol& s : ing.symbols )
    {
        if( const auto it = table.find( s.fileId ); it != table.end() )
        {
            it->second.siblings.emplace_back( s.id, std::string_view( s.name ) );
        }
    }
    for( const Include& inc : ing.includes )
    {
        if( const auto it = table.find( inc.fileId ); it != table.end() )
        {
            it->second.includes.emplace_back( inc.target );
        }
    }
    return table;
}

// sibs=/inc= for ONE body — extracted out of packBodies for the SAME reason emitCalleeCallsBlock was
// (its own comment above): the disclosure logic must not inflate packBodies' own complexity/LOC. Appends
// directly to `children` (the same accumulator packBodies streams the rest of the tag through), mirroring
// emitCalleeCallsBlock's own append-to-caller-buffer shape rather than returning a string to splice.
inline void appendFileExpandContextAttrs( std::string& children, const FileExpandContext& fc, NodeId id, std::vector<char>& esc )
{
    // sibs="..." — every OTHER symbol defined in this file (this body's own id excluded), source order,
    // capped at kMaxExpandSibs; sibs_total= is the count EXCLUDING self (never affected by the cap) so a
    // truncated list still says how much was left out — the same disclosure spirit as
    // <calls total=/shown=/capped=> above, flattened onto attributes since sibs/inc describe the FILE, not
    // a child listing of their own.
    std::string sibsList;
    std::size_t sibsShown = 0, sibsTotal = 0;
    for( const auto& [ sibId, sibName ] : fc.siblings )
    {
        if( sibId == id )
        {
            continue; // this body's own definition is not its own sibling
        }
        ++sibsTotal;
        if( sibsShown < kMaxExpandSibs )
        {
            if( !sibsList.empty() )
            {
                sibsList += ",";
            }
            sibsList += escapeXml( sibName, esc );
            ++sibsShown;
        }
    }
    if( sibsTotal > 0 )
    {
        children += " sibs=\"" + sibsList + "\" sibs_total=\"" + std::to_string( sibsTotal ) + "\"";
        if( sibsShown < sibsTotal )
        {
            children += " sibs_capped=\"1\"";
        }
    }

    // inc="..." — this file's own #include/import targets, source order, capped at kMaxExpandIncludes;
    // inc_total= is the TRUE count. Absent when the file has none (a documented zero, not a degrade — see
    // buildFileExpandContexts).
    if( !fc.includes.empty() )
    {
        std::string incList;
        const std::size_t incShown = std::min( fc.includes.size(), kMaxExpandIncludes );
        for( std::size_t k = 0; k < incShown; ++k )
        {
            if( k > 0 )
            {
                incList += ",";
            }
            incList += escapeXml( fc.includes[k], esc );
        }
        children += " inc=\"" + incList + "\" inc_total=\"" + std::to_string( fc.includes.size() ) + "\"";
        if( incShown < fc.includes.size() )
        {
            children += " inc_capped=\"1\"";
        }
    }
}

// ── THE OVERSIZED-FIRST CUT, STATED ON THE BODY (lane/cutfix-bodies, 2026-09-23) ─────────────────────────
// A first body larger than the WHOLE budget is cut at a line boundary (truncateOversizedFirst). Until this
// round the only trace of the cut was `\n<!-- truncated -->` appended INSIDE the CDATA — invisible to a
// reader of the element, and bytes a paste-back would carry into the file — while the body still counted in
// shown= and the wrapper said capped="0": a cut answer claiming completeness (METHODOLOGY §9 #3). The cut
// is now stated where every other cut is, in attributes outside the CDATA:
//     <bodies … capped="1"><b … lines="lo-hi/T" truncated="1" next="--expand=P:L:N:A-B">
// lines= is the partial-fetch vocabulary (the def lines shown, of its T); next= is the one pasteable call
// that serves the rest — the file:line:name selector names exactly this definition, overloads included,
// and A-B runs from the first line not shown to the last line the request covered.
//
// WHOLE LINES ONLY, AND next= ALWAYS ADVANCES (review of lane/cutfix-bodies, M1). The cut used to fall back to
// the budget's byte offset when no line ended inside the budget: a first line longer than the budget was served
// as a fragment (one BYTE on a nearly spent --detail budget), lines= counted that fragment as a shown line, and
// next= asked for the very range it had just served — at the same budget the same cut, forever (a 70 KB line
// did this at the default 64 KB budget). Now the cut is always at a line end. When not even the FIRST line fits,
// that line is served WHOLE and the body says over_ceiling="1" (METHODOLOGY §9's order: the ceiling bounds the
// tail, never the head — exceed and say so rather than serve a fragment or drop the row). So every call shows at
// least one whole line and next= starts past it: a chain of next= calls strictly advances and ends.
struct BodyCut
{
    std::uint32_t hiLine      = 0;       // the last def line (1-based, def-relative) shown — always WHOLE
    std::uint32_t nextStart   = 0;       // the first def line next= serves: hiLine + 1, always
    bool          isComplete  = false;   // nothing after the cut but an empty last line: the body is served whole
    bool          overCeiling = false;   // the first line alone exceeds the budget, and is served whole anyway
};

// Cut `body` to at most `budgetBytes` at the last line end and say which lines survived — or, when no line end
// lies inside the budget, keep the first whole line (overCeiling). A cut always lands on a '\n', so it can never
// split a UTF-8 sequence. `loLine` is the def-relative number of body's first line (1, or a slice's start).
inline BodyCut cutOversizedBody( std::string& body, std::size_t budgetBytes, std::uint32_t loLine )
{
    EXPECTS( body.size() > budgetBytes, "only a body larger than the whole budget is cut" );
    BodyCut     out;
    std::size_t cut = body.rfind( '\n', budgetBytes );
    if( cut == std::string::npos )
    {
        out.overCeiling = true;              // not even the first line fits: it is the head, served whole
        cut             = body.find( '\n' );
    }
    // nothing left after the cut (a one-line body, or only an empty line after the last '\n'): serve it whole
    if( cut == std::string::npos || cut + 1 >= body.size() )
    {
        out.isComplete = true;
        // lane B review N5 (cut-fix E): a body exactly one byte over whose last byte is its closing '\n' fits once
        // that terminator goes — every line of it fits, so the over_ceiling reading ("its first line alone exceeds
        // the byte budget") would be false. Serve it without the terminator, inside the budget, and say nothing.
        if( body.size() == budgetBytes + 1 && body.back() == '\n' )
        {
            body.pop_back();
            ENSURES( body.size() <= budgetBytes, "the served body fits the budget" );
            return out;
        }
        out.overCeiling = true;              // it is larger than the budget by construction (EXPECTS)
        return out;
    }
    body.resize( cut );
    out.hiLine    = loLine + std::uint32_t( std::count( body.begin(), body.end(), '\n' ) );   // lines lo..hi, every one whole
    out.nextStart = out.hiLine + 1;
    ENSURES( out.nextStart > loLine && ( body.size() <= budgetBytes || out.overCeiling ), "a cut shows whole lines and advances" );
    return out;
}

// ── THE MONOTONE BODY LINE CAP (lane CB1, 2026-11-19) ────────────────────────────────────────────────────
// A body of at most kCappedBodyLines lines rides WHOLE; past that only its first kCappedBodyLines lines ride.
// `min( span, 120 )` — monotone, no discontinuity. The owner RULED this shape over SR1's "whole <=120, else a
// 15-line head" on the cliff: that shape saves more (CB1 §3d MEASURED -42.3% of candidate body lines against
// this one's -21.7%) but an answer whose size jumps 8x on a property the caller cannot see is the wrong trade,
// and it is worst in the fan-out shape where N subagents each budget alone with nothing to normalise them.
//
// WHY A LINE CAP AND NOT THE BYTE CAP THAT ALREADY EXISTS. kHopBodyCapBytes (4,000 B) already cuts large
// bodies -- but CB1 §4 MEASURED that in LINES that cut is 73 on dense code and 150 on sparse, a 2.1x spread
// over ten repos decided by nothing but how wide a repo's lines happen to be. Lines are also the denominator
// every cost model here is written in (SR1 READOUT §2). So the line cap's claim is PREDICTABILITY, not
// savings, and it is a blow-up guard in the owner's standing sense, not a token knob.
//
// WHAT IT CANNOT DO, measured and stated so no reader infers otherwise. On GA1's DEV half (191 gold bodies,
// 28 of them over 120 lines) a monotone head cap graded EDIT-COVERING reaches 50.0% of capped bodies at zero
// context and 42.9% at the registered 3-line floor, against 100% for whole bodies by construction -- because
// the last changed line of a large body sits a median 123 lines in. So this cap cannot GAIN at the body rung;
// it can only cost there. Its purpose is to make MORE bodies affordable at all, and 6 of those 28 have an
// edit hull wider than 120 lines, so no 120-line contiguous run can ever cover them.
inline constexpr std::uint32_t kCappedBodyLines = 120;

// Cut `body` to its first `maxLines` whole lines, in the BodyCut vocabulary cutOversizedBody already speaks.
// Returns isComplete when the body is at most maxLines lines and nothing was removed -- the caller then emits
// exactly what it emitted before, which is what keeps every uncapped body byte-identical.
inline BodyCut capBodyAtLines( std::string& body, std::uint32_t maxLines, std::uint32_t loLine )
{
    EXPECTS( maxLines > 0, "a zero line cap would serve nothing; 0 means INERT at the call site, not here" );
    BodyCut       out;
    std::size_t   at   = 0;
    std::uint32_t seen = 0;
    while( seen < maxLines )
    {
        const std::size_t nl = body.find( '\n', at );
        if( nl == std::string::npos )
        {
            out.isComplete = true;      // fewer than maxLines lines, no terminator: nothing to cut
            return out;
        }
        at = nl + 1;
        ++seen;
    }
    // `at` is one past the maxLines'th '\n'. Nothing but an empty last line after it => the body already fits.
    if( at >= body.size() )
    {
        out.isComplete = true;
        return out;
    }
    body.resize( at - 1 );              // drop the trailing '\n' too: the served text ends on its last line
    out.hiLine    = loLine + maxLines - 1;
    out.nextStart = out.hiLine + 1;
    ENSURES( out.nextStart > loLine && !out.isComplete, "a line cap that cut shows whole lines and advances" );
    return out;
}

// The --expand call that serves lines [fromLine, toLine] of this definition: the partial-fetch selector
// P:L:N:A-B (main.cpp parseExpandToken splits the range at the LAST ':', and file:line:name resolves one
// definition). Unescaped — each dialect escapes its own way.
inline std::string bodyNextCall( std::string_view path, const Symbol& s, std::uint32_t fromLine, std::uint32_t toLine )
{
    std::string next( path );
    next += ':';
    next += std::to_string( s.line );
    next += ':';
    next += s.name;
    next += ':';
    next += std::to_string( fromLine );
    next += '-';
    next += std::to_string( std::max( fromLine, toLine ) );
    return nextFlag( "--expand=", next );   // quoted where a shell would split it (a path with a space or a quote), as every next= is
}

// the reading of <b truncated="1">, written only into a document that carries it (the kBodylessBodiesLegend rule).
// CB1: the cause clause. truncated= used to mean one thing because only one thing cut a body; the line cap is a
// second cause, so the reading names which one fired rather than letting the old wording stand and be false.
inline constexpr const char* kTruncatedBodyLegend =
    "<!-- b truncated=\"1\": cut at the byte budget, or at cap_lines=N when that attribute is present (bodies capped=\"1\"); "
    "lines=\"lo-hi/T\": the def lines shown, of T; next=: the call serving the rest -->";
// …and of <b over_ceiling="1">, written only into a document that carries it.
inline constexpr const char* kOverCeilingBodyLegend =
    "<!-- b over_ceiling=\"1\": its first line alone exceeds the byte budget, served whole -->";
// …and of <b win="K/T">, written only into a document that carries it (EXPAND-WINDOW, expandwindow.h). No double hyphen: it is a comment.
inline constexpr const char* kWindowedBodyLegend =
    "<!-- b win=\"K/T\" truncated=\"1\": a long body served as its WINDOW, K of its T lines: lines 1-40, then its branch/loop/return/throw lines and "
    "nested definition heads, up to 80, shallowest first, the last always kept; each elided run is one '... lines A-B elided' line (A-B "
    "within the def, the NAME:A-B slice serves them); next=: lines 41-T as a slice, paged like any slice; the root's full_next=: every "
    "body whole -->";

// EXPAND-WINDOW: `body` becomes its window (expandwindow.h) when it is long and the window fits `remainingBytes`; the result is then the
// <b> attributes saying so — win="K/T", truncated="1" and next= the call printing lines 41-T (the NAME:A-B slice, which is never windowed) — and
// `next` holds that call. A short body, one with nothing to elide, and a window still over the budget ride on unchanged and the result
// is "": packBodies' byte path then runs exactly as it did before the window existed.
// The 0-based lines of `body` (the def `s`, served from byte `bodyStart` of its file) that the INDEX's child definitions start on — a
// method, a member function, a nested def, whatever the grammar indexed, keyword or not (expandwindow.h keeps them as structure).
inline std::vector<std::uint32_t> nestedDefinitionLines( const IngestResult& ing, const Symbol& s, std::string_view body, std::size_t bodyStart )
{
    std::vector<std::uint32_t> heads;
    if( std::size_t( std::count( body.begin(), body.end(), '\n' ) ) < kExpandWindowOverLines )
    {
        return heads;   // a body that rides whole needs none (and the scan below is over every symbol)
    }
    for( const Symbol& c : ing.symbols )
    {
        if( c.fileId == s.fileId && c.id != s.id && c.sigStartByte > bodyStart && c.sigStartByte < bodyStart + body.size() )
        {
            heads.push_back( std::uint32_t( std::count( body.begin(), body.begin() + std::ptrdiff_t( c.sigStartByte - bodyStart ), '\n' ) ) );
        }
    }
    return heads;
}

inline std::string windowBodyInPlace( std::string& body, std::size_t remainingBytes, std::string_view path, const Symbol& s, std::string& next,
                                      std::span<const std::uint32_t> nestedHeads )
{
    WindowedBody w = windowLongBody( body, nestedHeads );
    if( !w.isWindowed || w.text.size() > remainingBytes )
    {
        return {};
    }
    body = std::move( w.text );
    next = bodyNextCall( path, s, kExpandWindowHeadLines + 1, w.totalLines );
    // truncated="1": a window IS a cut (lines are elided), so it speaks the one cut vocabulary — <b truncated="1" next=> plus the
    // <bodies capped="1"> that rule (METHODOLOGY §9 #3) — and every reader that walks a cut body's next= walks this one too.
    std::string attrs = " win=\"" + std::to_string( w.shownLines ) + "/" + std::to_string( w.totalLines ) + "\" truncated=\"1\" next=\"";
    appendNextValueXml( attrs, next );
    attrs += "\"";
    return attrs;
}

// THE SPENT-BUDGET TAIL, named in ONE comment, walk (rank) order: `<!-- bodies omitted (budget spent): a, b, c -->`.
// Every request met after the byte budget was spent is named — the old walk `break`s named none of them — but in
// one comment rather than one marker each: the tail can be most of the request (--detail=30 under a small
// --token-budget drops 29), and the per-body marker's 37 B of frame would then be most of the answer. The ceiling
// bounds the tail, so it bounds the tail's disclosure too; a body skipped because it did not fit while budget
// REMAINED keeps its own `<!-- body omitted (over budget): NAME -->`, where it sits. "" when the tail is empty.
// The names of `ids`, each rendered by the caller's dialect (`render` escapes it), joined by `sep`. ONE loop for
// every list of omitted names — this comment's and the JSON bodies_omitted array (packtask.h) — so the two
// dialects cannot drift apart on which names a list holds or in what order.
template <typename RenderFn>
inline void appendJoinedSymbolNames( std::string& out, const IngestResult& ing, const std::vector<NodeId>& ids, std::string_view sep,
                                     RenderFn&& render )
{
    for( std::size_t i = 0; i < ids.size(); ++i )
    {
        if( i > 0 )
        {
            out += sep;
        }
        render( out, std::string_view( ing.symbols[ ids[i] ].name ) );
    }
}

inline std::string spentTailComment( const IngestResult& ing, const std::vector<NodeId>& tail, std::vector<char>& esc, std::string_view noun )
{
    if( tail.empty() )
    {
        return {};
    }
    std::string c = "<!-- ";
    c += noun;
    c += " omitted (budget spent): ";
    appendJoinedSymbolNames( c, ing, tail, ", ", [ & ]( std::string& o, std::string_view name )
    {
        o += escapeXml( xmlCommentText( name ), esc );   // A4-F9 / W3FIX M3: a name inside a comment
    } );
    c += " -->";
    return c;
}

// One rendered <b> (or its omission marker) of packBodies' rank-order walk, before the file grouping.
struct PackedBodyPiece
{
    std::uint32_t fileSlot  = 0;          // the file's first-appearance slot: the emitted grouping key
    NodeId        id        = 0;
    std::size_t   keptIndex = SIZE_MAX;   // this body's index in EmittedBodies::kept; SIZE_MAX ⇒ a marker, or no record
    bool          isMarker  = false;
    std::string   xml;
    bool          isWindowed = false;     // EXPAND-WINDOW: a body served as its window (windowBodyInPlace)
};

// §H5: the record is appended in WALK (rank) order, and the XML is emitted grouped by file. Re-lay the
// record in the emitted order, so a dialect rendering `kept` and `omitted` reads the bodies in the order the
// XML prints them — the order they always had, when walk order and emitted order were the same thing — and
// append the spent-budget tail (spentTailComment), which the XML names last.
inline void regroupEmittedRecord( EmittedBodies* out, const std::vector<PackedBodyPiece>& emittedOrder, const std::vector<NodeId>& spentTail )
{
    if( out == nullptr )
    {
        return;
    }
    std::vector<EmittedBody> kept;
    kept.reserve( out->kept.size() );
    std::vector<NodeId> omitted;
    for( const PackedBodyPiece& p : emittedOrder )
    {
        if( p.isMarker )
        {
            omitted.push_back( p.id );
        }
        else if( p.keptIndex < out->kept.size() )
        {
            kept.push_back( std::move( out->kept[p.keptIndex] ) );
        }
    }
    ENSURES( kept.size() == out->kept.size() && omitted.size() == out->omitted.size(), "a permutation, not a filter" );
    omitted.insert( omitted.end(), spentTail.begin(), spentTail.end() );   // the spent-budget tail, after the markers, as emitted
    out->kept    = std::move( kept );
    out->omitted = std::move( omitted );
}

// --expand (L4 middle ground): emit the FULL definition source [sigStartByte, endByte) for each
// requested symbol — "give me this def's body, not the whole file" (Agentless rung-3 / Serena
// include_body). Grouped under <bodies>, CDATA-safe, budget-capped (rank-first, then grouped by file),
// self-describing (<b truncated="1" next=>, omission markers). Reads each file once. Emitted AFTER </r>.
// compress=true → strip comments and collapse blank runs (P2-B) before CDATA encoding.
// ranges: optional NodeId→LineRange map (octocode partial-fetch). A node absent from `ranges`, or
// present with hasRange=false, takes the ORIGINAL whole-body path byte-for-byte — no ranges map at
// all (nullptr, the default) is the pre-existing call signature, unchanged.
// withFileContext (V1, default false — every existing caller stays byte-identical): adds sibs=/inc= to
// each <b> — see FileExpandContext above. Opt-in because most packBodies callers (--for auto-body,
// --pack-task, --detail, --around, MCP `exemplar`) already answer a DIFFERENT question ("show me this
// symbol") where a file-context summary is not what was asked; --expand's contract IS "orient me on this
// symbol", so it turns this on (main.cpp's two --expand call sites).
inline void packBodies( std::FILE* out, const IngestResult& ing, const std::vector<NodeId>& nodes,
                        std::size_t budgetBytes,
                        const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets,
                        const CalleeEdgeBytes& outEdges,   // FE-B: Graph::outNameOnly — the <c> rows' via="name" (+ Q1's outProv)
                        bool compress = false, RedactCounts* redact = nullptr,
                        const HashMap<NodeId, LineRange>* ranges = nullptr,
                        const notes::NoteIndex* noteIndex = nullptr,    // L3: field notes — surfaces <note> children on each
                                                                        //   <b> body (canonical-id target). nullptr ⇒ INERT (byte-identical).
                        EmittedBodies* outEmitted = nullptr,            // §H5: what this call actually emitted — see EmittedBodies.
                                                                        //   nullptr ⇒ not recorded (every XML-only caller).
                        bool truncateOversizedFirst = true,            // T3: false ⇒ whole-body-or-not-at-all — a first body larger
                                                                        //   than the WHOLE budget takes the omission-marker path instead
                                                                        //   of the head-truncation below. The auto --for bundle passes
                                                                        //   false (its contract is "the FULL body if it fits, else
                                                                        //   dropped and disclosed"); every pre-existing caller keeps the
                                                                        //   default and is byte-identical.
                        bool withFileContext = false,                  // V1: sibs=/inc= on each <b> — see FileExpandContext above.
                                                                        //   false (every caller but --expand) ⇒ byte-identical.
                        std::string_view rootArg = {},   // R-E (2026-08-17): same single-root-only root
                                                          // argument serialize() takes — see its comment.
                        const std::vector<float>* calleeRank = nullptr,   // orders each body's CUT <calls> listing: the query relevance
                                                                            //   on --for/--pack-task/--from-trace, calleeNameSpecificity on
                                                                            //   --expand; nullptr (--around/--exemplar) ⇒ node-id order.
                                                                            //   See CalleeCallsSink::rank.
                        CalleeLegendsInHead legendsInHead = {},   // FE-B: the caller's own first-screen legend already defines via="name"
                                                                    //   (namesOnlyOutAny above), so this section neither repeats nor charges
                                                                    //   it; Q1: likewise prov="split" (splitArmsOutAny)
                        std::uint32_t bodyLineCap = 0,    // CB1: the monotone body line cap (kCappedBodyLines). 0 => INERT, and
                                                           //   every pre-existing caller keeps that default, so their answers are
                                                           //   byte-identical by construction rather than by inspection. A body at
                                                           //   or under the cap is emitted exactly as before; only a body PAST it
                                                           //   changes, and it then carries cap_lines= naming the cause.
                        bool windowLongBodies = false )   // EXPAND-WINDOW: an unsliced body over kExpandWindowOverLines lines rides as
                                                           //   its window (windowBodyInPlace, <b win= next=>). false => INERT: only a
                                                           //   one-definition --expand passes true (main.cpp expandWindowApplies).
{
    EXPECTS( !windowLongBodies || bodyLineCap == 0, "the window and the line cap cut different answers, never one body" );
    const std::vector<std::uint8_t>& outNameOnly     = outEdges.nameOnly;
    const bool                       viaLegendInHead = legendsInHead.via;
    bool viaLegendCharged = viaLegendInHead;   // FE-B: the via="name" legend has been charged against the budget (CalleeCallsSink)
    bool splitLegendCharged = legendsInHead.split;   // attrib-multidef Q1: likewise for the prov="split" comment
    // budgetBytes == 0 ⇒ UNLIMITED (A3-F2): the MCP `exemplar` verb has no byte budget, and 0 must never
    // mean "cap at zero bytes" (the cap fired before the first body and emitted a bare <bodies></bodies>).
    // Matches buildRecall's "0 = no cap" convention; the CLI always passes a real budget (default 64 KB).
    if( budgetBytes == 0 )
    {
        budgetBytes = SIZE_MAX;
    }

    XmlWriter         w( out );
    std::vector<char> esc;
    std::size_t       used = 0;
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto         pathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };

    // file content cache: each file read once, reused for both the bodies and their callees' signatures.
    HashMap<std::uint32_t, std::string> contents;
    const auto contentOf = [ & ]( std::uint32_t fid ) -> const std::string&
    {
        const auto it = contents.find( fid );
        if( it != contents.end() )
        {
            return it->second;
        }
        std::string s;
        if( fid < ing.files.size() )
        {
            if( std::FILE* in = std::fopen( diskPath( ing, fid ).c_str(), "rb" ) )
            {
                char b[4096];
                std::size_t n;
                while( ( n = std::fread( b, 1, sizeof( b ), in ) ) > 0 )
                {
                    s.append( b, n );
                }
                std::fclose( in );
            }
        }
        return contents.emplace( fid, std::move( s ) ).first->second;
    };

    // THE SELECTION ORDER (lane/cutfix-bodies, 2026-09-23): RANK FIRST, then grouped by file for emission.
    // Every caller hands `nodes` in its own priority order — --for and --pack-task in rank order, --expand in
    // the order its tokens were typed — and the byte budget below is walked in THAT order.
    // Until this round the walk ran over the ids regrouped BY FILE, so the order of the cut was file order: a
    // low-ranked body that shared a file with the top one was admitted ahead of the second-ranked body in the
    // next file, and a budget that ran out dropped the higher-ranked one. The grouping itself is kept (it is
    // the emitted shape every packBodies caller documents: files in first-appearance order, each file's bodies
    // in walk order); it is applied to the SURVIVORS, after the budget has chosen them. Each file is still read
    // once — contentOf caches it — so walking in rank order costs no extra read.
    // A first-appearance slot per file, computed up front because V1's per-file context table needs the file
    // list before the first body is rendered.
    HashMap<std::uint32_t, std::uint32_t> fileSlotOf;
    std::vector<std::uint32_t>            fileOrder;
    std::size_t                           requestedCount = 0;
    // #60: a module-scope owner is BODYLESS BY CONSTRUCTION — its Symbol extent is empty, which is what
    // every legend naming the kind promises. It is not a body the budget cut, so it must not raise
    // capped="1" ("1 = cut" is that attribute's whole definition, and a false _capped is a wrong answer).
    // It is counted and named instead, the same shape --callees' bodyless_defs= already uses.
    std::size_t                           bodylessCount  = 0;
    fileSlotOf.reserve( nodes.size() );
    for( NodeId id : nodes )
    {
        if( id >= ing.symbols.size() )
        {
            continue;
        }
        ++requestedCount;
        if( ing.symbols[id].kind == SymKind::ModuleScope )
        {
            ++bodylessCount;
            continue;   // never reaches a file read: there is no span to slice
        }
        const std::uint32_t f = ing.symbols[id].fileId;
        if( fileSlotOf.find( f ) == fileSlotOf.end() )
        {
            fileSlotOf.emplace( f, std::uint32_t( fileOrder.size() ) );
            fileOrder.push_back( f );
        }
    }
    if( outEmitted )
    {
        outEmitted->requested = requestedCount;
    }

    // V1: built ONCE here (not per body) — see FileExpandContext's own comment for why this is a per-call
    // table over fileOrder rather than a corpus-wide index. Empty map, zero extra passes, when the caller
    // did not ask (the common case for every packBodies caller except --expand).
    const HashMap<std::uint32_t, FileExpandContext> fileCtx =
        withFileContext ? buildFileExpandContexts( ing, fileOrder ) : HashMap<std::uint32_t, FileExpandContext>{};

    // The walk renders each body (or its omission marker) into its own piece (PackedBodyPiece, above); the pieces
    // are concatenated in file-grouped order after the walk.
    std::vector<PackedBodyPiece> pieces;
    pieces.reserve( requestedCount );
    std::vector<NodeId>          spentTail;   // met after the budget was spent: named once, last (spentTailComment)
    std::size_t shownCount     = 0;       // counted at the emission, never by substring-matching the pieces
    bool        anyTruncated   = false;   // a body cut by the oversized-first floor: capped="1" + its legend
    bool        anyOverCeiling = false;   // a body served past the budget because its first line alone exceeds it
    // NEVER CUT SILENTLY: every body the budget drops is named — too big for what was left (a marker where it
    // sits, below) or met after the budget was spent (spentTail, one comment). The `break`s this replaces named
    // only the first kind (see THE BUDGET WALK in the header: a marker count that moved with the budget while
    // the body count did not).
    const auto omit = [ & ]( NodeId id, std::uint32_t slot )
    {
        std::string marker = "<!-- body omitted (over budget): ";
        // A4-F9: the name rides inside an XML COMMENT, where "--" is ill-formed (and "-->" would
        // terminate it early). A `--`-bearing name (C++ operator--, a markdown "-- heading") would
        // break the G4 xmllint gate. W3FIX M3: xmlCommentText above is that collapse plus the two
        // scrubs a comment also needs (control bytes, invalid UTF-8) — a name is corpus-derived, so
        // a mis-parse can hand this site any byte sequence at all. Byte-identical on clean names.
        marker += escapeXml( xmlCommentText( ing.symbols[id].name ), esc );
        marker += " -->";
        pieces.push_back( PackedBodyPiece{ slot, id, SIZE_MAX, true, std::move( marker ) } );
    };
    for( NodeId id : nodes )
    {
        if( id >= ing.symbols.size() || ing.symbols[id].kind == SymKind::ModuleScope )
        {
            continue;   // counted in the pre-pass above: an invalid id is no request, a module scope has no body
        }
        const Symbol&       s    = ing.symbols[id];
        const std::uint32_t f    = s.fileId;
        const std::uint32_t slot = fileSlotOf.find( f )->second;
        ASSUME( slot < fileOrder.size(), "the pre-pass registered every non-module-scope request's file" );

        // re-fetch the content EVERY iteration: `contents` is a flat HashMap (values stored
        // contiguously), so the cross-file callee-signature contentOf() below can reallocate the
        // table and dangle any reference held across it — never cache `src` past an insert.
        const std::string* unitText = extractedTextOfUnit( ing, s );
        const std::string& src      = unitText ? *unitText : contentOf( f );
        // The span test reads sigStartByte: the served start (below) is at or before it, and equal to it whenever it is not
        // inside [0, endByte), so `a >= b` and `sigStartByte >= b` are the same verdict — taken before any re-parse.
        const std::size_t b = s.endByte;
        if( src.empty() || s.sigStartByte >= b || b > src.size() )
        {
            continue; // graceful: file gone / empty, or an unreadable span — covered by total=/capped=
        }
        if( used >= budgetBytes )
        {
            spentTail.push_back( id );   // the budget is spent: the rest of the rank order is the tail, named below
            continue;
        }
        // L2 (test/declwrapparsecheck.sh): a body the budget omits on its size alone is never re-parsed for its start.
        // [sigStartByte, endByte) is a floor on the served body (its start is at or before sigStartByte), so once a body
        // is shown (used > 0, where the oversized-first cut below cannot apply) one whose floor exceeds what is left takes
        // the omission marker whatever its prefix: the decision the fit test below makes. Not for a sliced body
        // (--expand=SYM:A-B cuts it before that test) nor under a line cap (CB1 cuts it there too).
        const bool sliceAsked = ranges != nullptr && [ & ] { const auto it = ranges->find( id ); return it != ranges->end() && it->second.hasRange; }();
        if( used > 0 && bodyLineCap == 0 && !sliceAsked && b - s.sigStartByte > budgetBytes - used )
        {
            omit( id, slot );
            noteOmittedBody( outEmitted, id );   // §H5: the JSON dialect names the same ones
            continue;
        }
        // WRAPPER PREFIX (declwrap.h): the body starts at the declaration — `export`, a decorator, `template<…>`, an
        // attribute run — not at the inner node the symbol's span starts at. An extracted doc unit keeps its own start.
        const std::size_t a = servedBodyStart( ing, s, src, unitText != nullptr );

        std::string body( src.data() + a, b - a );

        // octocode partial-fetch (--expand=SYM:START-END): slice to the requested 1-based lines,
        // relative to the def's own first line, BEFORE the budget/compress/redact pipeline below —
        // everything downstream (truncation, compress, redact, CDATA-escape) then operates on the
        // already-sliced text exactly as it would on a whole small body, so no other code path needs
        // to know a slice happened. A node absent from `ranges` (or hasRange=false) is untouched:
        // `body` is exactly what the pre-range code produced — the whole-body path is byte-identical.
        // §B14: the lines="lo-hi/total" attribute is composed on std::string, never a fixed buffer.
        bool          isSliced = false;
        std::uint32_t loLine = 1, hiLine = 0, lineTotal = 0;
        if( ranges )
        {
            if( const auto it = ranges->find( id ); it != ranges->end() && it->second.hasRange )
            {
                const SlicedBody sliced = sliceBodyLines( body, it->second.startLine, it->second.endLine );
                body      = sliced.text;
                isSliced  = true;
                loLine    = sliced.loLine;
                hiLine    = sliced.hiLine;
                lineTotal = sliced.total;
            }
        }

        // the floored remaining budget — see THE BUDGET WALK in this function's header for why it is not
        // `budgetBytes - used`, and for the re-diagnosed non-monotonicity the walk is NOT the cause of.
        const std::size_t remainingBytes = used < budgetBytes ? budgetBytes - used : 0;
        bool              truncated      = false;
        bool              overCeiling    = false;   // the first whole line alone exceeds the budget (cutOversizedBody)
        bool              lineCapped     = false;   // CB1: this body was cut by the LINE cap, not by the byte budget
        std::string       nextCall;   // the call that serves what a truncation cut; empty on a whole body
        // EXPAND-WINDOW (expandwindow.h): a long --expand body rides as its window when that fits; a SLICED body is the caller's range.
        const std::string windowAttrs = windowLongBodies && !isSliced ? windowBodyInPlace( body, remainingBytes, pathRel( f ), s, nextCall, nestedDefinitionLines( ing, s, body, a ) )
                                                                      : std::string();

        // CB1 — THE LINE CAP RUNS FIRST, AND IT IS THE REASON A LARGE BODY STOPS BEING DROPPED.
        // Before this, `--pack-task` was whole-body-or-nothing: a body that did not fit the REMAINING budget
        // took the omission marker below, because the cut just under it fires only for a body larger than the
        // WHOLE budget that is also first. CB1 §2 MEASURED the consequence on a fixture — a 202-line, 6,050 B
        // body dropped entirely while 5,189 B of a 12,744 B budget stood unused. Capping it to 120 lines makes
        // it ~3,600 B, so it FITS and rides as a head. That is the whole gain, and it is why the cap belongs
        // ahead of the byte check rather than after it.
        // The byte budget still has the last word: a capped head that still does not fit is still omitted and
        // still named in the marker. The cap makes a body affordable; it does not make it mandatory.
        if( bodyLineCap > 0 )
        {
            if( !isSliced )
            {
                lineTotal = std::uint32_t( std::count( body.begin(), body.end(), '\n' ) ) + 1;
                hiLine    = lineTotal;
            }
            const std::uint32_t askedHi = hiLine;
            std::string         probe   = body;   // cap a copy: an uncut body must keep the byte-identical path
            const BodyCut       capCut  = capBodyAtLines( probe, bodyLineCap, loLine );
            if( !capCut.isComplete )
            {
                body       = std::move( probe );
                hiLine     = capCut.hiLine;
                truncated  = true;
                lineCapped = true;
                nextCall   = bodyNextCall( pathRel( f ), s, capCut.nextStart, askedHi );
            }
        }

        if( body.size() > remainingBytes )                     // doesn't fit the remaining budget
        {
            // a single def larger than the WHOLE budget → truncate it (UTF-8 safe) — unless the caller
            // asked for whole-body-or-not-at-all (T3 auto bundle), in which case it takes the marker path.
            if( !( used == 0 && body.size() > budgetBytes && truncateOversizedFirst ) )
            {
                omit( id, slot );                // never cut mid-def: skip whole, leave a visible marker
                noteOmittedBody( outEmitted, id );   // §H5: the JSON dialect names the same ones
                continue;
            }
            // CB1: NOT when the line cap already cut — `body` is then the capped HEAD, so counting its lines
            // here would report lineTotal as the cap (120) instead of the definition's real length, and askedHi
            // would stop next= at 120 instead of the def's last line. The line cap recorded both already.
            if( !isSliced && !lineCapped )
            {
                lineTotal = std::uint32_t( std::count( body.begin(), body.end(), '\n' ) ) + 1;   // sliceBodyLines' own line count
                hiLine    = lineTotal;
            }
            const std::uint32_t askedHi = lineCapped ? lineTotal : hiLine;   // the last line the request covered
            const BodyCut       cut     = cutOversizedBody( body, budgetBytes, loLine );
            overCeiling = cut.overCeiling;
            if( !cut.isComplete )
            {
                hiLine    = cut.hiLine;
                truncated = true;
                nextCall  = bodyNextCall( pathRel( f ), s, cut.nextStart, askedHi );
            }
        }
        anyTruncated   = anyTruncated || truncated;
        anyOverCeiling = anyOverCeiling || overCeiling;

        // lines="lo-hi/total" — an explicit marker so the agent knows this is a SLICE, not the whole def
        // (octocode's ask: never let a partial fetch masquerade as the complete body). A truncated body
        // carries it too: the lines it actually shows, of the def's total.
        std::string lineSpanValue;   // §H5: the same "lo-hi/total" the XML attribute carries, for the record
        if( isSliced || truncated )
        {
            lineSpanValue = std::to_string( loLine ) + "-" + std::to_string( hiLine ) + "/" + std::to_string( lineTotal );
        }

        // --compress (P2-B): strip comments + collapse blank runs from the body text.
        // Applied AFTER truncation so the budget check above sees the un-compressed size
        // (conservative — compression only makes the output smaller, never larger).
        //
        // anti-growth guard (octocode's rule, Wave 4 #3): compressBody only ever REMOVES bytes
        // (comment spans, excess blank lines), so it cannot grow the payload — but the guard is kept
        // here anyway as the general contract's enforcement point: compare the reduced payload against
        // the pre-compress original (not the wrapper tags) and never emit a "reduction" that lost.
        // Deterministic pure size comparison; compression must never cost tokens.
        if( compress )
        {
            std::string compressed = compressBody( body );
            if( compressed.size() < body.size() )
            {
                body = std::move( compressed );
            }
        }

        // Redact credential shapes from the def body (a full-body emission seam). After compress /
        // truncation so those size-based decisions see the un-redacted bytes; no-op under --no-redact.
        const bool bodyRedacted = redactBodyDisclosed( body, redact );

        std::string safe;  safe.reserve( body.size() );        // split ]]>; scrub C0 controls (G4) + invalid UTF-8 (A4-F20)
        appendCdataSafe( body, safe );

        // §B12.7 / F-MED-1: appendCdataSafe is not an escape, it is a LOSSY SCRUB — C0 (bar \t\n\r) to a
        // space, invalid UTF-8 to '?'. `body` is what the JSON twin carries, `safe` is what this CDATA
        // carries, and until now nothing said when they differed. Decided from the bytes, not from a
        // predicate re-derivation, so the flag cannot disagree with the scrub that produced them.
        const bool bodyScrubbed = ( safe.size() != body.size() ) || xmlScrubIsLossy( body );

        std::string piece;
        char hdr[ 64 ];  rw::formatTo( hdr, sizeof( hdr ), "<b t=\"{}\" l=\"{}\" p=\"", symTag( s.kind ), s.line );
        piece += hdr;  piece += escapeXml( pathRel( f ), esc );
        piece += "\" n=\"";  piece += escapeXml( s.name, esc );  piece += "\"";
        if( !lineSpanValue.empty() )
        {
            piece += " lines=\"" + lineSpanValue + "\"";      // octocode partial-fetch, or the lines a truncation kept
        }
        if( truncated )
        {
            // OUTSIDE the CDATA, where every other cut is stated: the body is cut, and next= serves the rest.
            piece += " truncated=\"1\" next=\"";  appendNextValueXml( piece, nextCall );  piece += "\"";
        }
        if( overCeiling )
        {
            piece += " over_ceiling=\"1\"";   // this body's first line alone exceeds the budget: served whole, never a fragment
        }
        piece += windowAttrs;   // EXPAND-WINDOW: win= next= on a windowed body, nothing on any other
        if( lineCapped )
        {
            // CB1 -- THE CAUSE, not just the extent. truncated=/lines=/next= already say HOW MUCH was cut, and
            // src/compactlegend.h registers truncated= as "cut at the byte budget". A line cap is a different
            // fact, so reusing truncated= alone would make that registered reading FALSE on this row
            // (non-negotiable 3). cap_lines= names the cap that did it; a byte cut carries no cap_lines=, so
            // the two causes are distinguishable from the row alone. head_only= was rejected for this: it
            // belongs to src/abicheck.h on <ref>, where "head" means git HEAD.
            piece += " cap_lines=\"" + std::to_string( bodyLineCap ) + "\"";
        }
        appendBodyFidelityAttrs( piece, bodyScrubbed, bodyRedacted );
        appendExtentSuspectAttr( piece, s );   // extent honesty: this body's span may be a recovery artifact
        // V1 (octocode F2): sibs=/inc= — the file-context lookup an --expand caller used to need a
        // second --outline call for. `fileCtx` is empty when withFileContext is false, so this is a
        // single failed HashMap::find per body (no-op) on every other packBodies caller. The actual
        // attribute-building lives in appendFileExpandContextAttrs above, out of this function's own
        // complexity count — same rationale as emitCalleeCallsBlock's own extraction.
        if( withFileContext )
        {
            if( const auto fcIt = fileCtx.find( f ); fcIt != fileCtx.end() )
            {
                appendFileExpandContextAttrs( piece, fcIt->second, id, esc );
            }
        }
        piece += "><![CDATA[";
        piece += safe;   // the bytes on disk (or their scrub): a truncation appends nothing inside the CDATA
        piece += "]]>";
        used += safe.size();

        ++shownCount;

        // §H5: the record IS the emission — same id, same post-pipeline bytes, same truncation bit, and
        // (filled by emitCalleeCallsBlock below) the same callee rows this body actually showed.
        EmittedBody* record    = nullptr;
        std::size_t  keptIndex = SIZE_MAX;
        if( outEmitted )
        {
            keptIndex = outEmitted->kept.size();
            outEmitted->kept.push_back( EmittedBody{ id, body, lineSpanValue, truncated, bodyScrubbed, {},
                                                     ( id + 1 < outOff.size() ) ? outOff[id + 1] - outOff[id] : 0u, nextCall, overCeiling } );
            record = &outEmitted->kept.back();
            record->isWindowed = !windowAttrs.empty();
        }

        // L4+: the 1-hop callee signatures — a body in isolation is the worst context unit (cAST);
        // its callees' shapes make it a self-contained, composable bundle. §P10.1: the disclosed
        // total=/shown=/capped= block — see emitCalleeCallsBlock above; `calleeRank` decides which
        // rows survive when it CUTS one, which is far from rare here (CalleeCallsSink::rank).
        emitCalleeCallsBlock( piece, id, outOff, outTargets, ing, contentOf, esc, used, budgetBytes,
                              withRowRoot( withLinkBits( withSplitConf( withSplitArms( CalleeCallsSink{ redact, record ? &record->calls : nullptr, /*namesOnly=*/false, calleeRank, &outNameOnly,
                                                              &viaLegendCharged }, outEdges.prov, &splitLegendCharged ), outEdges.conf ), outEdges.link, outEdges.anchor ),
                                           rootArg, rootPrefix ) );
        const std::string bodyNotes = renderNoteChildren( noteIndex, symbolNoteTarget( noteIndex, ing, s ), esc );   // L3/D5
        piece += bodyNotes;
        used += bodyNotes.size();                                                                   // W3-N2: same charge-never-trim rule
        piece += "</b>";
        pieces.push_back( PackedBodyPiece{ slot, id, keptIndex, false, std::move( piece ), !windowAttrs.empty() } );
    }
    // EXPAND-WINDOW: a windowed body is a cut (capped="1") and carries its legend
    const bool anyWindowed = std::any_of( pieces.begin(), pieces.end(), []( const PackedBodyPiece& p ) { return p.isWindowed; } );

    // …and the survivors (with the markers naming what the budget dropped) grouped by file: the emitted shape.
    // stable_sort keeps walk order inside a file, so the grouping is total and the bytes deterministic.
    std::stable_sort( pieces.begin(), pieces.end(), []( const PackedBodyPiece& x, const PackedBodyPiece& y ) { return x.fileSlot < y.fileSlot; } );
    std::string children;         // see THE <bodies> DISCLOSURE in the header for why this is buffered, not streamed
    for( const PackedBodyPiece& p : pieces )
    {
        children += p.xml;
    }
    children += spentTailComment( ing, spentTail, esc, "bodies" );
    regroupEmittedRecord( outEmitted, pieces, spentTail );   // §H5: the JSON dialect in the SAME order as the XML

    // §B8.3 / pageview.h THE TRUNCATION VOCABULARY rules 1+2+3: shown= rows printed, total= rows requested,
    // capped= the bit that always rides with shown=. `total` counts the ids the CALLER handed in (invalid ids
    // excluded — they were never a request this function could answer), so capped="1" covers every reason a
    // requested body is absent: the byte budget, an unreadable span, a file that vanished.
    // compress="1" (paper-shape lane): the per-bundle disclosure that the bodies above went through the
    // compressBody pass — a MODE fact, so it rides the flag on every emitter (shown="0" included), and its
    // absence is the flagless byte-identity contract (test/forcompresscheck.sh arm 6). The two hand-formatted
    // <bodies> wrappers in packtask.h restate it for the same reason they restate shown=/total=.
    // 40, not 32: ' bodyless="' + '"' is 12 B and bodylessCount is a std::size_t, 20 digits at absolute most,
    // so 32 B of text needs 33 with the NUL. formatTo truncates rather than overruns, but a cut here drops
    // the closing quote and the document stops being well-formed — 39 usable leaves 7 B of margin and no
    // arithmetic to re-check (test/fixedbufsweep.sh's TABLE states it, for this site and its packtask.h twin).
    char bodylessAttr[ 40 ] = { 0 };
    if( bodylessCount > 0 )
    {
        rw::formatTo( bodylessAttr, sizeof( bodylessAttr ), " bodyless=\"{}\"", bodylessCount );   // #60, absent at zero
    }
    // capped="1" also when every requested body is present but one was TRUNCATED: "1 = cut", and a cut body is
    // a cut (METHODOLOGY §9 #3 — never capped="0" on a truncated item). Its own <b truncated="1"> says which.
    // composed on std::string like its packtask.h twin, so a future optional attribute cannot cut the tag (H2 EMIT-WELLFORMED)
    const std::string open = std::format( "<bodies shown=\"{}\" total=\"{}\" capped=\"{}\"{}{}>", shownCount, requestedCount,
                                          ( shownCount + bodylessCount < requestedCount || anyTruncated || anyWindowed ) ? 1 : 0,
                                          rw::cstr( bodylessAttr ), compress ? " compress=\"1\"" : "" );
    // §L10: sibs=/inc=/<calls> are only ever emitted when withFileContext is on (--expand's own call sites),
    // so the legend that defines them rides the SAME gate — every other packBodies caller (--for auto-body,
    // --pack-task, --detail, --around, MCP exemplar) stays byte-identical, as withFileContext's own contract
    // already promises. Written through the same XmlWriter as everything else here, so it is priced by the
    // one rw::chargeSection call the caller already makes — no separate byte count to keep in sync.
    if( withFileContext )
    {
        w.write( kBodiesLegend );
    }
    if( bodylessCount > 0 )
    {
        w.write( kBodylessBodiesLegend );   // #60: exactly when the attribute is emitted, on every caller
    }
    // extent honesty: the row reading rides whenever a requested body is flagged — a superset of the rows written
    // (defining an absent attribute costs bytes, never truth) — and is priced by the caller's one chargeSection.
    if( std::any_of( nodes.begin(), nodes.end(), [ & ]( NodeId n ) { return n < ing.symbols.size() && ing.symbols[ n ].extentSuspect != 0; } ) )
    {
        w.write( kExtentSuspectRowLegend );
    }
    w.write( open );
    if( anyTruncated )
    {
        // the same rule: exactly when a <b truncated="1"> is emitted, on every caller. INSIDE <bodies>, so the one
        // chargeSection that prices this element prices the reading at the rate the element is read at.
        w.write( kTruncatedBodyLegend );
    }
    if( anyOverCeiling )
    {
        w.write( kOverCeilingBodyLegend );   // the same rule, for <b over_ceiling="1">
    }
    if( anyWindowed )
    {
        w.write( kWindowedBodyLegend );   // …and for <b win=>
    }
    if( !viaLegendInHead && children.find( " via=\"name\"" ) != std::string::npos )
    {
        w.write( viaNameLegendComment() );   // FE-B: the same rule, for a <calls> row's via="name"
    }
    if( children.find( " via=\"link\"" ) != std::string::npos )
    {
        w.write( viaLinkLegendComment() );
    }
    if( children.find( " anchor=\"missing\"" ) != std::string::npos )
    {
        w.write( anchorMissLegendComment() );
    }
    if( !legendsInHead.split && children.find( " prov=\"split\"" ) != std::string::npos )
    {
        w.write( splitArmCallsLegendComment() );   // attrib-multidef Q1: the same rule, for a <calls> row's prov="split"
    }
    w.write( children );
    w.write( "</bodies>" );
    w.flush();
}

// ── THE QUESTION'S OWNER ROWS (lane owner-hop-068; the selection is verbs_for.h forOwnerHopPlan) ──────────────────
// The first `rows` nodes handed to packHops are OWNER rows: a ranked callable definition whose whole name equals a word
// of the question. Each prints `qword="<word>"`, lists its callees up to kForOwnerHopNameGuard (a runaway guard, the
// kMaxExpandSibs precedent — never a target) and, when that listing is cut, says where the whole of it is
// (`<calls … capped="1" next=>`). Owners the plan could not seat (the row cap) or the budget could not fund are counted
// in `<hops qword_cut="N" next=>`, the continuation naming the first of them.
inline constexpr std::uint32_t kForOwnerHopNameGuard = 100;
struct HopOwners
{
    std::size_t                   rows = 0;            // the first `rows` nodes are owner rows, in slot order
    std::vector<std::string_view> words;               // the folded question word of each owner row (one per row)
    std::size_t                   budgetBytes = 0;     // 0: ride ON TOP of the hop budget (default regime, guard only)
    bool                          fundFirst   = false; // explicit ceiling: owners are funded first and the ranked rows get
                                                       //   what they leave of budgetBytes (never more than their own budget)
    std::size_t                   capCut      = 0;     // owners with a proven edge past the row cap (never seated)
    NodeId                        firstCapCut = kNoNode;
};

// The continuation that lists one owner's callees: the canonical id when the symbol has a scope (two same-named methods
// of one file are two entities, and FILE:NAME would merge them), else FILE:NAME. Escaped for an attribute value.
inline std::string ownerCalleesNext( const IngestResult& ing, const Symbol& s, std::string_view pathRel, std::string_view rootArg )
{
    std::string target = s.scope.empty() ? std::string( pathRel ) + ":" + std::string( s.name ) : canonicalIdForEmit( ing, s, rootArg );
    std::string next;
    appendNextValueXml( next, nextFlag( "--callees=", target ) );   // quoted only where a shell would split it (checklist 34); the one next= escaper
    return next;
}

// A hop row's value-use fact. `counts` is the caller's (verbs_for.h): the function-valued symbols among the hop nodes with at
// least one value use, sorted by id, each with the number of uses (what --callers prints as value_refs=). A row writer adds
// ` value_refs="N"` to a row whose symbol is in it, and, once the row is PRINTED, notes into `unread` its language when that
// language reads no value use at all (model.h valueRefFamily): there the absence of value_refs= is unknown, not zero.
struct HopValueRefs
{
    std::vector<std::pair<NodeId, std::uint32_t>> counts;
    std::vector<std::string_view>                 unread;   // language tags of printed rows, sorted unique at read time
    bool                                          anyRow = false;   // a printed row carried value_refs=
};
inline bool hopRowIsFunction( const IngestResult& ing, NodeId id )
{
    // a value use targets a function or a method only (valuerefs.h): nothing is said of a class row
    return id < ing.symbols.size() && ( ing.symbols[ id ].kind == SymKind::Function || ing.symbols[ id ].kind == SymKind::Method );
}
inline std::string hopValueRefsAttr( const HopValueRefs* vals, const IngestResult& ing, NodeId id )
{
    if( vals == nullptr || !hopRowIsFunction( ing, id ) )
    {
        return {};
    }
    const auto at = rw::sortutil::lowerBound( vals->counts, id, {}, &std::pair<NodeId, std::uint32_t>::first );
    if( at == vals->counts.end() || at->first != id || at->second == 0 )
    {
        return {};
    }
    return " value_refs=\"" + std::to_string( at->second ) + "\"";
}
// A row has been printed: record what it makes the section say.
inline void hopRowPrinted( HopValueRefs* vals, const IngestResult& ing, NodeId id, bool carriedAttr )
{
    if( vals == nullptr || !hopRowIsFunction( ing, id ) )
    {
        return;
    }
    vals->anyRow = vals->anyRow || carriedAttr;
    if( valueRefFamily( ing.symbols[ id ].lang ) == ValueRefFamily::None )
    {
        vals->unread.push_back( langTag( ing.symbols[ id ].lang ) );
    }
}
// ` value_refs_unread_for_lang="a,b"` (sorted unique), or nothing when every printed function row is in a language that reads value uses.
inline std::string hopUnreadAttr( HopValueRefs* vals )
{
    if( vals == nullptr || vals->unread.empty() )
    {
        return {};
    }
    sortutil::sortUnique( vals->unread, sortutil::svLess );
    std::string out = " value_refs_unread_for_lang=\"";
    for( std::size_t i = 0; i < vals->unread.size(); ++i )
    {
        out += i == 0 ? "" : ",";
        out += vals->unread[ i ];
    }
    return out + "\"";
}

// What the owner walk hands back to packHops: the rows, how many nodes they consumed, and the budget and via-legend charge
// the RANKED rows then run on, plus the cut disclosure (`cutNext` already escaped; empty when nothing was cut).
struct OwnerHopRows
{
    std::string xml;
    std::size_t rows         = 0;          // leading nodes that were owner rows (served or budget-cut)
    std::size_t shown        = 0;
    std::size_t rankedBudget = SIZE_MAX;   // the ranked rows' budget: unchanged, or (explicit ceiling) what the owners left
    bool        rankedVia    = false;      // the ranked rows' via-legend charge state
    std::size_t cut          = 0;          // qword_cut=: cap cuts + budget cuts
    std::string cutNext;
};

// The owner walk (packHops' first rows). Default regime: their own byte room, unlimited, the name guard the only stop, and
// their own via-legend charge — so the ranked rows are charged exactly what they were charged without owners. Explicit
// ceiling (fundFirst): funded first; the ranked rows get the rest. A row that cannot pay for its identity and its next= is
// not started: it is counted as cut, so an owner row never drops its names without saying where the rest are.
template <typename PathRelFn, typename ContentOfFn>
inline OwnerHopRows packOwnerHopRows( const IngestResult& ing, const std::vector<NodeId>& nodes, const HopOwners* owners,
                                      const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets,
                                      const CalleeEdgeBytes& outEdges, RedactCounts* redact, const std::vector<float>* rank,
                                      std::string_view rootArg, std::size_t rankedBudget, bool rankedVia,
                                      PathRelFn&& pathRel, ContentOfFn&& contentOf, std::vector<char>& esc, HopValueRefs* vals = nullptr )
{
    const std::vector<std::uint8_t>& outNameOnly = outEdges.nameOnly;
    OwnerHopRows out;
    out.rankedBudget = rankedBudget;
    out.rankedVia    = rankedVia;
    if( owners == nullptr )
    {
        return out;
    }
    const std::string rowRootPrefix = calleeRowRootPrefix( rootArg );   // BAND CF: the <c p=> rows' root
    EXPECTS( owners->words.size() == owners->rows, "one question word per owner row" );
    out.rows = std::min( owners->rows, nodes.size() );
    out.cut  = owners->capCut;
    std::size_t used     = 0;
    const std::size_t budget = owners->budgetBytes > 0 ? owners->budgetBytes : SIZE_MAX;
    bool        via      = rankedVia;
    NodeId      firstCut = kNoNode;                       // the first owner the BUDGET cut (it ranks before every cap cut)
    for( std::size_t i = 0; i < out.rows; ++i )
    {
        const NodeId id = nodes[ i ];
        // forOwnerHopPlan seats only indexed symbols, each with a proven callee edge (hopSlotHasProvenEdge, read there)
        ASSUME( id < ing.symbols.size(), "the owner plan seats only indexed symbols (forOwnerHopPlan)" );
        const Symbol&     s    = ing.symbols[ id ];
        const std::string next = ownerCalleesNext( ing, s, pathRel( s.fileId ), rootArg );
        std::string       row  = "<h l=\"" + std::to_string( s.line ) + "\" p=\"";   // composed on std::string: no fixed buffer
        row += escapeXml( pathRel( s.fileId ), esc );
        row += "\" n=\"";
        row += escapeXml( s.name, esc );
        row += "\" qword=\"";
        row += escapeXml( owners->words[ i ], esc );
        row += "\"";
        const std::string valueAttr = hopValueRefsAttr( vals, ing, id );
        row += valueAttr;   // charged with the row's identity, like qword=
        row += ">";
        const std::size_t rowFixed = row.size() + next.size() + 8 + 16;   // + ' next=""' + '</calls></h>'
        if( used + rowFixed >= budget )
        {
            firstCut = firstCut == kNoNode ? id : firstCut;
            ++out.cut;
            continue;
        }
        used += rowFixed;
        emitCalleeCallsBlock( row, id, outOff, outTargets, ing, contentOf, esc, used, budget,
                              withRowRoot( withLinkBits( withSplitConf( withSplitArms( CalleeCallsSink{ redact, /*recorded=*/nullptr, /*namesOnly=*/true, rank, &outNameOnly, &via,
                                                              kForOwnerHopNameGuard, next }, outEdges.prov, outEdges.splitLegendCharged ), outEdges.conf ), outEdges.link, outEdges.anchor ),
                                           rootArg, rowRootPrefix ) );
        out.xml += row;
        out.xml += "</h>";
        ++out.shown;
        hopRowPrinted( vals, ing, id, !valueAttr.empty() );
    }
    if( owners->fundFirst )
    {
        out.rankedBudget = std::min( rankedBudget, owners->budgetBytes > used ? owners->budgetBytes - used : 0 );
        out.rankedVia    = rankedVia || via;
    }
    const NodeId first = firstCut != kNoNode ? firstCut : owners->firstCapCut;
    if( out.cut > 0 )
    {
        ASSUME( first < ing.symbols.size(), "a counted owner cut names an indexed symbol (forOwnerHopPlan / the walk above)" );
        out.cutNext = ownerCalleesNext( ing, ing.symbols[ first ], pathRel( ing.symbols[ first ].fileId ), rootArg );
    }
    return out;
}

// The <hops> open tag: the truncation triple, noedge= when non-zero, and the owner cut disclosure when there is one.
inline std::string hopsOpenTag( std::size_t shown, std::size_t requested, std::size_t noEdge, const OwnerHopRows& own, std::string_view unreadAttr = {} )
{
    char open[ 128 ];
    if( noEdge > 0 )
    {
        rw::formatTo( open, sizeof( open ), "<hops shown=\"{}\" total=\"{}\" capped=\"{}\" noedge=\"{}\"",
                       shown, requested, shown + noEdge < requested ? 1 : 0, noEdge );
    }
    else
    {
        rw::formatTo( open, sizeof( open ), "<hops shown=\"{}\" total=\"{}\" capped=\"{}\"",
                       shown, requested, shown < requested ? 1 : 0 );
    }
    std::string tag( open );
    tag += unreadAttr;   // value_refs_unread_for_lang=: the languages of printed rows whose value uses this build does not read
    if( own.cut > 0 )
    {
        tag += " qword_cut=\"" + std::to_string( own.cut ) + "\" next=\"" + own.cutNext + "\"";   // DISCLOSE the owners not served
    }
    tag += ">";
    return tag;
}

// ── THE <hops> SECTION: one-hop edge context without the body text ────────────────────────────────────
// (pre-registered: docs/EVALS.md, the T3 route-narrowing round; the allowance is
// kForCompactHopBudgetBytes above, with its derivation.)
//
// The compact --for bundle's answer to "what does this reach", WITHOUT paying for the source. Each
// requested node gets one <h> row carrying the SAME t=/l=/p=/n= identity <b> carries — a reader who can
// read one row shape can read the other — and that row's only child is the <calls> block packBodies
// already attaches to every body: emitCalleeCallsBlock, the same 16-per-symbol cap, the same
// total=/shown=/capped= disclosure, in its NAMES-ONLY rendering (`<c n= l=/>`; see CalleeCallsSink for the
// measurement that chose it over the signature form). Nothing else rides along. No CDATA, and no notes: the <d> signature
// row that ranked this symbol already surfaced its field notes, which is the same reason the auto body
// walk passes noteIndex=nullptr rather than duplicating them.
//
// RANK ORDER, not file order, and that is a real difference from packBodies rather than an oversight.
// packBodies groups its requests by file so each file is read exactly once for the body text; an <h>
// row needs no file bytes at all (a name and a line come from the symbol table) — so there is nothing to
// group for, and walking `nodes` in the order the caller ranked them spends the budget on the
// best-ranked symbols first.
//
// A candidate with no resolved out-edges gets NO row and is counted in `noedge=` instead — and so does an OWNER of the
// question (THE QUESTION'S OWNER ROWS above) with none, exactly once whether or not it was also a ranked candidate — see
// the loop for why that is the honest form rather than the cheap one. Call edges are name-based, so dynamic
// dispatch, callbacks and macros can be missing: `noedge=` means none FOUND, never none exists
// (CONTRIBUTING #3), and it is deliberately a separate number from `capped=`, which says only that the
// byte budget stopped before the remaining candidates.
inline void packHops( std::FILE* out, const IngestResult& ing, const std::vector<NodeId>& nodes,
                      std::size_t budgetBytes,
                      const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets,
                      const CalleeEdgeBytes& outEdges,   // FE-B: Graph::outNameOnly — the <c> rows' via="name" (+ Q1's outProv)
                      RedactCounts* redact = nullptr,
                      const std::vector<float>* rank = nullptr, // query relevance, for ordering a CUT callee listing
                      std::string_view rootArg = {},            // R-E: same single-root-only root= every verb takes
                      CalleeLegendsInHead legendsInHead = {},   // FE-B (+ Q1): packBodies' parameter of the same name
                      const HopOwners* owners = nullptr,       // owner-hop: the leading owner rows; nullptr ⇒ none (byte-identical)
                      HopValueRefs* vals = nullptr )        // value_refs= on a row, value_refs_unread_for_lang= on the section; nullptr ⇒ none (byte-identical)
{
    const std::vector<std::uint8_t>& outNameOnly     = outEdges.nameOnly;
    const bool                       viaLegendInHead = legendsInHead.via;
    bool viaLegendCharged = viaLegendInHead;   // FE-B: the via="name" legend has been charged against the budget (CalleeCallsSink)
    bool splitLegendCharged = legendsInHead.split;   // attrib-multidef Q1: likewise for the prov="split" comment
    if( budgetBytes == 0 )                                      // 0 ⇒ UNLIMITED, packBodies' own convention
    {
        budgetBytes = SIZE_MAX;
    }

    XmlWriter         w( out );
    std::vector<char> esc;
    std::size_t       used = 0;
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto        pathRel    = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };

    // callee-signature file cache: each callee's file read once, shared across every row (the <h> rows'
    // own files are never read — there is no body to take from them).
    HashMap<std::uint32_t, std::string> contents;
    const auto contentOf = [ & ]( std::uint32_t fid ) -> const std::string&
    {
        const auto it = contents.find( fid );
        if( it != contents.end() )
        {
            return it->second;
        }
        std::string s;
        if( fid < ing.files.size() )
        {
            if( std::FILE* in = std::fopen( diskPath( ing, fid ).c_str(), "rb" ) )
            {
                char        b[ 4096 ];
                std::size_t n;
                while( ( n = std::fread( b, 1, sizeof( b ), in ) ) > 0 )
                {
                    s.append( b, n );
                }
                std::fclose( in );
            }
        }
        return contents.emplace( fid, std::move( s ) ).first->second;
    };

    // owner-hop: the leading owner rows first (THE QUESTION'S OWNER ROWS above; nothing when `owners` is null), then the
    // ranked rows exactly as before, from the node the owners end at, on the budget and via charge the owners leave them
    const OwnerHopRows own = packOwnerHopRows( ing, nodes, owners, outOff, outTargets, withSplitConf( withAnchorEdge( CalleeEdgeBytes( outNameOnly, outEdges.prov, &splitLegendCharged ), outEdges.anchor ), outEdges.conf ),
                                               redact, rank, rootArg, budgetBytes, viaLegendCharged, pathRel, contentOf, esc, vals );
    std::string children       = own.xml;
    std::size_t requestedCount = own.shown;
    std::size_t shownCount     = own.shown;
    std::size_t noEdgeCount    = 0;
    budgetBytes      = own.rankedBudget;
    viaLegendCharged = own.rankedVia;
    for( auto it = nodes.begin() + std::ptrdiff_t( own.rows ); it != nodes.end(); ++it )
    {
        const NodeId id = *it;
        if( id >= ing.symbols.size() )
        {
            continue;                                           // never a request this function could answer
        }
        ++requestedCount;

        // NO RESOLVED CALLEES: counted, not printed, and told apart from the budget cut by its own
        // attribute. A row for such a candidate costs ~90 B to carry nothing — up to six of them would
        // spend the whole allowance saying "none" before a single real edge is served, which is exactly
        // what the first measurement of this section showed happening. So the row goes and `noedge="N"`
        // stays, and that is the HONEST trade rather than the cheap one: `capped="1"` alone cannot say
        // WHY a candidate has no row, and folding "has no edges" into "the budget stopped" would make
        // a fact about the graph look like a fact about the budget.
        // THE HOP-SLOT RULE (gate test/forsigspancheck.sh (H)): a slot needs at least one PROVEN callee edge. A candidate
        // whose every out-edge was bound by name alone (an off-topic getter whose one callee row was `bag.lookup()` on an
        // untyped local, measured on a graded answer) spent the slot on a hedged edge; it now counts with noedge=, whose
        // reading is "no RESOLVED callee found" — a name-only binding is a hedge, not a resolution. No out-edge at all
        // counts the same way (hopSlotHasProvenEdge).
        if( !hopSlotHasProvenEdge( outOff, outNameOnly, id ) )
        {
            ++noEdgeCount;
            continue;
        }
        if( used >= budgetBytes )
        {
            continue;                                           // counted as requested → capped="1" says so
        }

        const Symbol& s = ing.symbols[ id ];
        // body-fold rider (forbudget-soft N3, rule 5): a cut listing names the call that lists every callee, as an owner row's does —
        // written only beside capped="1", and outside the budget walk (a disclosure never costs a callee row)
        const std::string next = ownerCalleesNext( ing, s, pathRel( s.fileId ), rootArg );
        std::string   row;
        char          hdr[ 64 ];
        rw::formatTo( hdr, sizeof( hdr ), "<h l=\"{}\" p=\"", s.line );
        row += hdr;
        row += escapeXml( pathRel( s.fileId ), esc );
        row += "\" n=\"";
        row += escapeXml( s.name, esc );
        row += "\"";
        const std::string valueAttr = hopValueRefsAttr( vals, ing, id );
        row += valueAttr;
        row += ">";
        used += row.size();
        // the 1-hop callee signatures — the identical block a body carries, charged against the same
        // running `used` so the row identity bytes and the edge bytes share one budget.
        emitCalleeCallsBlock( row, id, outOff, outTargets, ing, contentOf, esc, used, budgetBytes,
                              withRowRoot( withLinkBits( withSplitConf( withSplitArms( CalleeCallsSink{ redact, /*recorded=*/nullptr, /*namesOnly=*/true, rank, &outNameOnly, &viaLegendCharged,
                                                                                           CalleeCallsSink{}.rowCap, next },
                                                          outEdges.prov, &splitLegendCharged ), outEdges.conf ), outEdges.link, outEdges.anchor ),
                                           rootArg, rootPrefix ) );
        row += "</h>";
        children += row;
        ++shownCount;
        hopRowPrinted( vals, ing, id, !valueAttr.empty() );
    }

    // pageview.h THE TRUNCATION VOCABULARY rules 1+2+3, the same triple <bodies> carries: shown= rows
    // printed, total= rows requested, capped= the bit that always rides with shown=.
    // capped= is the BUDGET bit only: the candidates neither printed nor accounted by noedge=. Emitted
    // as the 0|1 boolean the vocabulary requires either way; noedge= follows the house silence rule and
    // appears only when it is non-zero.
    const std::string unreadAttr = hopUnreadAttr( vals );
    const std::string openTag    = hopsOpenTag( shownCount, requestedCount, noEdgeCount, own, unreadAttr );
    if( !viaLegendInHead && children.find( " via=\"name\"" ) != std::string::npos )
    {
        w.write( viaNameLegendComment() );   // FE-B: exactly when a hop's <calls> row carries via="name"
    }
    if( children.find( " via=\"link\"" ) != std::string::npos )
    {
        w.write( viaLinkLegendComment() );
    }
    if( children.find( " anchor=\"missing\"" ) != std::string::npos )
    {
        w.write( anchorMissLegendComment() );
    }
    if( !legendsInHead.split && children.find( " prov=\"split\"" ) != std::string::npos )
    {
        w.write( splitArmCallsLegendComment() );   // attrib-multidef Q1: exactly when a hop's <calls> row carries prov="split"
    }
    if( vals != nullptr && vals->anyRow )
    {
        w.write( hopValueRefsLegendComment() );
    }
    if( !unreadAttr.empty() )
    {
        w.write( hopValueRefsUnreadLegendComment() );
    }
    w.write( openTag );
    w.write( children );
    w.write( "</hops>" );
    w.flush();
}

// ── M6 (density audit 2026-08-08): the WHOLE-FILE form a bare --expand can serve ─────────────────────
// When every requested symbol's own FILE is byte-cheaper than the default bundle (ranked map + <bodies>),
// the cheapest COMPLETE answer is the file itself — measured live at 5.65x bundle-over-file on a small
// file (--expand=pageRankDouble: 27,890 B bundle vs 4,936 B src/pagerank.cpp). This renders that form:
// one <src p= sym=> block per DISTINCT file of the requested nodes (first-appearance order — nodes is
// already deterministic), the file body CDATA-wrapped through the same redact + scrub pipeline
// packSource uses, sym= carrying every requested symbol's name:line anchor, and each symbol's field
// notes still surfaced (L3 — the notes must not vanish just because the serving form changed).
// D2 (audit regressions, 2026-08-08): body-shaping modifiers COMPOSE with this form instead of being
// silently dropped when the serving mode flips —
//   * compress=true strips comments through the SAME compressBody + anti-growth guard packBodies uses,
//     so a --compress caller gets a compressed file, not a silently-uncompressed one (compresscheck);
//   * each requested symbol whose canonical id ADDS an enclosing scope (the S6-C rule — canon != bare
//     name) gets an <s n= id= l=/> anchor row before the CDATA, so the canonical-id surface downstream
//     tooling reads off --expand output (usesselectorcheck resolves NoteIndex::empty through it) does
//     not vanish with the ranked map.
// rawBytes is the Σ of the SERVED body bytes — post-compress when compress is on, the raw on-disk
// bytes otherwise — the number the caller's reason= attribute discloses and compares, so the auto
// choice always weighs SHAPED candidate against SHAPED candidate. The rendered form differs from it
// only by the envelope, anchors and CDATA-safety expansion.
// complete=false (any file unreadable or empty) means this form is NOT a candidate: the caller serves
// the bundle instead — a degraded read must never masquerade as the complete answer.
struct WholeFileRender
{
    std::string xml;              // the <src ...>...</src> blocks, ready to splice inside <ctx>
    std::size_t rawBytes = 0;     // Σ raw file bytes of the distinct files (what reason= compares)
    bool        complete = false; // every file read whole; false => caller falls back to the bundle
};

inline WholeFileRender renderWholeFiles( const IngestResult& ing, const std::vector<NodeId>& nodes,
                                         RedactCounts* redact, const notes::NoteIndex* noteIndex,
                                         bool compress,
                                         std::string_view rootArg = {} )   // R-R: the <src p=…> + anchor id= root
{
    WholeFileRender r;
    // R-R: same convention serialize()'s pathRel uses.
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto        pathRel    = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };
    // SUPER-LINEAR AUDIT ROW 17 — MEASURED COLD, 2026-11-29 (lane/quad-serialize-finds). The find below is linear in fileOrder per
    // node, so nodes x distinct files. The audit doubted this function was reachable at all ("no caller in the .h files"); it is —
    // `--uses=renderWholeFiles` names exactly one call site, main.cpp's runDefaultMap, where the --expand serving-mode chooser prices
    // the whole-file candidate, so this is live code and not a dead-code row. `nodes` is the resolved --expand set, and the widest one
    // that still reaches here is 406 nodes over 249 distinct files (llvm-project, --expand=getName --pack-budget-bytes=2000000; at the
    // default budget <bodies> is dropped and expandAutoServeScope never calls this) = 49,555 uint32 comparisons, MEASURED at 270e3
    // instructions retired, 0.0013% of that verb. The loop right after reads each of those 249 files whole off disk, so a membership
    // side-table could not pay for its own line here.
    std::vector<std::uint32_t> fileOrder;
    for( NodeId id : nodes )
    {
        if( id >= ing.symbols.size() )
        {
            continue;
        }
        const std::uint32_t f = ing.symbols[id].fileId;
        if( std::find( fileOrder.begin(), fileOrder.end(), f ) == fileOrder.end() )
        {
            fileOrder.push_back( f );
        }
    }
    if( fileOrder.empty() )
    {
        return r;
    }

    std::vector<char> esc;
    for( std::uint32_t f : fileOrder )
    {
        std::FILE* in = std::fopen( diskPath( ing, f ).c_str(), "rb" );
        if( !in )
        {
            return WholeFileRender{};   // unreadable => not a candidate, never a partial "complete" answer
        }
        std::string body;
        char        buf[ 4096 ];
        std::size_t n = 0;
        while( ( n = std::fread( buf, 1, sizeof( buf ), in ) ) > 0 )
        {
            body.append( buf, n );
        }
        std::fclose( in );
        if( body.empty() )
        {
            return WholeFileRender{};   // vanished/empty since ingest => same fallback
        }

        // D2: --compress composes with whole-file serving — the same compressBody + anti-growth guard
        // packBodies applies to a bundle body (never grows, deterministic), applied BEFORE rawBytes is
        // counted so the caller's auto choice compares the compressed file against the compressed bundle.
        if( compress )
        {
            std::string compressed = compressBody( body );
            if( compressed.size() < body.size() )
            {
                body = std::move( compressed );
            }
        }
        r.rawBytes += body.size();

        // sym= anchors (name:line per requested node in this file, request order) + their field notes,
        // plus (D2) an <s n= sc= l=/> row per symbol whose canonical id adds an enclosing scope — the
        // exact S6-C emit-only-when-disambiguating rule the map rows follow, so the canonical-id surface
        // survives the serving-mode flip at zero cost for scope-less symbols.
        //
        // ROW 6 REACHED HERE LAST (PR #215 review item 9). These rows kept the full `id="PATH::SCOPE::NAME"`
        // on the argument that "their path does not repeat on the row" — but it does: the row sits inside
        // <src p="PATH">, which has just printed it, exactly like the <f p=> wrapper the map dropped id= for.
        // And this document carried NO LEGEND AT ALL, so id= was an undefined first-screen attribute on top of
        // being a repetition. sc= here, one presence rule (hasScopeAttr) with every other emitter, and the
        // whole-file root now states the composition. Gate: test/scroundtripcheck.sh (E).
        std::string anchors;
        std::string anchorRows;
        std::string noteStr;
        for( NodeId id : nodes )
        {
            if( id >= ing.symbols.size() || ing.symbols[id].fileId != f )
            {
                continue;
            }
            const Symbol& s = ing.symbols[id];
            if( !anchors.empty() )
            {
                anchors += ',';
            }
            anchors += s.name;
            anchors += ':';
            anchors += std::to_string( s.line );
            if( hasScopeAttr( s ) )
            {
                anchorRows += "<s n=\"";
                anchorRows += escapeXml( s.name, esc );
                anchorRows += "\" sc=\"";
                anchorRows += escapeXml( s.scope, esc );
                anchorRows += "\" l=\"";
                anchorRows += std::to_string( s.line );
                anchorRows += "\"/>";
            }
            noteStr += renderNoteChildren( noteIndex, symbolNoteTarget( noteIndex, ing, s ), esc );
        }

        redactInPlace( body, redact );          // §B10.1: raw file text is the widest credential seam
        std::string safe;
        safe.reserve( body.size() );
        appendCdataSafe( body, safe );          // split ]]>, scrub C0 controls (G4) + invalid UTF-8

        r.xml += "<src p=\"";
        r.xml += escapeXml( pathRel( f ), esc );   // R-R
        r.xml += "\" sym=\"";
        r.xml += escapeXml( anchors, esc );
        r.xml += "\">";
        r.xml += anchorRows;
        r.xml += noteStr;
        r.xml += "<![CDATA[";
        r.xml += safe;
        r.xml += "]]></src>";
    }
    r.complete = true;
    return r;
}

// --expand est_tokens bugfix: estimate the token cost of the <bodies> block packBodies
// will emit for `nodes`, so serialize()'s header can report header+body (not map-only). Mirrors the
// packBodies byte accounting closely enough for an honest ±15% estimate: per node it reads the def span
// [sigStartByte,endByte), applies the same range slice + optional compress, and adds the 1-hop callee
// signature bytes, all converted to tokens at each symbol's own language B/tok rate (the same calibration
// table the map estimate uses). Deterministic (pure function of the corpus + request). Not the hot path
// (--expand payloads are small vs a warm map), so a second file read here is acceptable.
inline std::size_t estimateExpandBodyTokens( const IngestResult& ing, const std::vector<NodeId>& nodes,
                                             std::size_t budgetBytes,
                                             const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets,
                                             bool compress = false,
                                             const HashMap<NodeId, LineRange>* ranges = nullptr )
{
    if( budgetBytes == 0 )
    {
        budgetBytes = SIZE_MAX;
    }

    // per-file content cache (each def's file read once), mirroring packBodies' contentOf.
    HashMap<std::uint32_t, std::string> contents;
    const auto contentOf = [ & ]( std::uint32_t fid ) -> const std::string&
    {
        const auto it = contents.find( fid );
        if( it != contents.end() )
        {
            return it->second;
        }
        std::string s;
        if( fid < ing.files.size() )
        {
            if( std::FILE* in = std::fopen( diskPath( ing, fid ).c_str(), "rb" ) )
            {
                char b[4096];
                std::size_t n;
                while( ( n = std::fread( b, 1, sizeof( b ), in ) ) > 0 )
                {
                    s.append( b, n );
                }
                std::fclose( in );
            }
        }
        return contents.emplace( fid, std::move( s ) ).first->second;
    };

    // <bodies>…</bodies> envelope + a small per-body markup allowance (<b t= l= p= n=>…</b>), at the
    // mid-band markup rate — informational, so a few bytes of drift between body variants is immaterial.
    double tokensF   = double( 17 ) / kBytesPerTokenDefault;   // "<bodies></bodies>"
    std::size_t used = 0;

    for( NodeId id : nodes )
    {
        if( used >= budgetBytes )
        {
            break;
        }
        if( id >= ing.symbols.size() )
        {
            continue;
        }
        const Symbol&      s        = ing.symbols[id];
        const std::string* unitText = extractedTextOfUnit( ing, s );   // packBodies' own choice of text
        const std::string& src      = unitText ? *unitText : contentOf( s.fileId );
        const std::size_t  a = servedBodyStart( ing, s, src, unitText != nullptr ), b = s.endByte;   // packBodies' own start
        if( a >= b || b > src.size() )
        {
            continue;
        }

        std::string body( src.data() + a, b - a );
        if( ranges )
        {
            if( const auto it = ranges->find( id ); it != ranges->end() && it->second.hasRange )
            {
                body = sliceBodyLines( body, it->second.startLine, it->second.endLine ).text;
            }
        }
        if( compress )
        {
            std::string compressed = compressBody( body );
            if( compressed.size() < body.size() )
            {
                body = std::move( compressed );
            }
        }
        if( body.size() > budgetBytes - used )
        {
            body.resize( budgetBytes - used ); // budget cap (conservative)
        }
        used += body.size();

        // per-body markup (~40 B for the <b …> tag + CDATA wrapper + name/path) at markup rate; body TEXT at
        // the leaner code-body rate (whitespace/braces merge; measured ~3.8 B/tok, not the ~2.46 signature rate).
        tokensF += double( 40 + s.name.size() + rootRelPath( ing, s.fileId ).size() ) / kBytesPerTokenDefault;   // p= prints root-relative (#228)
        tokensF += double( body.size() ) / kBytesPerTokenBody;

        // 1-hop callee signatures packBodies appends (capped 16), estimated from their sig span bytes at
        // each callee's own language rate + ~24 B markup per <c …> tag — the same cap/markup packBodies uses.
        if( id + 1 < outOff.size() )
        {
            int shown = 0;
            for( std::uint32_t k = outOff[id]; k < outOff[id + 1] && shown < 16 && used < budgetBytes; ++k )
            {
                const NodeId cid = outTargets[k];
                if( cid >= ing.symbols.size() )
                {
                    continue;
                }
                const Symbol&      cs   = ing.symbols[cid];
                const std::string& csrc = contentOf( cs.fileId );
                if( cs.sigStartByte >= cs.sigEndByte || cs.sigEndByte > csrc.size() )
                {
                    continue;
                }
                const std::size_t sigBytes = cs.sigEndByte - cs.sigStartByte;
                tokensF += double( 24 + cs.name.size() ) / kBytesPerTokenDefault + double( sigBytes ) / bytesPerTokenFor( cs.lang );
                used += sigBytes + 24;
                ++shown;
            }
        }
    }
    return std::size_t( tokensF + 0.5 );
}

// --outline (L3 scoped snippet): the def's control-flow SHAPE — signature + top-level body
// statements + control headers (brace depth ≤ 1), with nested block bodies (depth ≥ 2) collapsed to
// "...". Between a signature (L1) and the full body (L4): you see the logic structure, not the leaf
// code. Depth-based (no AST needed); brace-in-string is a rare, accepted imprecision for a sketch.
// compress=true → strip comments and collapse blank runs (P2-B) before CDATA encoding.
// Returns the redacted skeleton of [sigStartByte, endByte) in `src`, or "" when there is nothing to show.
inline std::string outlineSkeleton( const std::string& src, const Symbol& s, bool compress, RedactCounts* redact )
{
    const std::size_t a = s.sigStartByte, b = s.endByte;
    if( a >= b || b > src.size() )
    {
        return {};
    }
    std::string sk;                                            // build the depth-collapsed skeleton
    int         depth     = 0;
    bool        collapsed = false;
    std::size_t i = a;
    while( i < b )
    {
        std::size_t eol = src.find( '\n', i );
        if( eol == std::string::npos || eol > b )
        {
            eol = b;
        }
        const int startD = depth;
        for( std::size_t k = i; k < eol; ++k )
        {
            const char c = src[k];
            if( c == '{' ) { ++depth; }
            else if( c == '}' )
            {
                --depth;
            }
        }
        if( std::min( startD, depth ) <= 1 ) { sk.append( src, i, eol - i ); sk.push_back( '\n' ); collapsed = false; }
        else if( !collapsed ) { sk += "  ...\n"; collapsed = true; }
        i = ( eol < b ) ? eol + 1 : b;
    }
    if( sk.empty() )
    {
        return {};
    }

    // --compress (P2-B): strip comments + collapse blank runs from the skeleton text.
    if( compress )
    {
        sk = compressBody( sk );
    }
    if( sk.empty() )
    {
        return {};
    }

    // anti-growth guard (octocode's rule, Wave 4 #3): the whole POINT of an outline is fewer
    // bytes than the real definition — a "..."-collapse can occasionally cost MORE than the few
    // short lines it replaces (e.g. a 4-byte "  ;\n" collapsed to a 6-byte "  ...\n"). Compare
    // the PAYLOAD only (skeleton text vs the original [a,b) def span), never the wrapper tags —
    // if the reduced form is not strictly smaller, emit the original bytes instead. Deterministic,
    // pure size comparison: compression must never cost tokens.
    if( sk.size() >= ( b - a ) )
    {
        sk.assign( src, a, b - a );
    }

    // Redact credential shapes from the control-flow skeleton (a body-emission seam — the
    // skeleton keeps depth≤1 source lines verbatim, which can include a secret literal). --no-redact = no-op.
    redactInPlace( sk, redact );
    return sk;
}

// §B10.1: `redact` is REQUIRED — no default (see packSource). `compress` loses its default with it, because
// C++ defaults must be trailing; both call sites already spell both.
//
// RANK FIRST, THEN GROUPED, NEVER SILENT (lane/cutfix-bodies, 2026-09-23) — packBodies' own rule (THE
// SELECTION ORDER there). `nodes` arrives in the caller's priority order (the --outline tokens as typed, each
// token's matches in the resolver's order); the byte budget is walked in that order and each skeleton is admitted
// while budget remains, the survivors are then emitted grouped by file (first-appearance order, walk order
// inside a file) — the shape this element always had. It used to walk file-major and stop at the budget with
// a bare <outline>, so a later file's higher-ranked skeleton could be dropped for an earlier file's lesser
// one, and nothing said so. Now every skeleton the budget drops is named, in one
// `<!-- outlines omitted (budget spent): a, b -->` comment (spentTailComment), and a cut wrapper says
// <outline shown= total= capped="1"> (pageview.h THE TRUNCATION VOCABULARY; a complete one stays a bare
// <outline>, byte-identical). total= counts the valid requests with a body to outline (a module scope has
// none, the packBodies bodyless rule); a skeleton whose span is unreadable is not shown and so also cuts.
inline void packOutline( std::FILE* out, const IngestResult& ing, const std::vector<NodeId>& nodes, std::size_t budgetBytes, bool compress, RedactCounts* redact,
                         std::string_view rootArg = {},    // R-E (2026-08-17): same single-root-only root
                                                           // argument serialize() takes — see its comment.
                         std::vector<NodeId>* shownIdsOut = nullptr )   // expand-lean-k64: the ids this call EMITTED an <o> for
                                                           // (nullptr ⇒ not recorded; output unchanged either way)
{
    XmlWriter         w( out );
    std::vector<char> esc;
    std::size_t       used = 0;
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto         pathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };

    // each file read once, on first use (the walk is in rank order, so a file can be met more than once)
    HashMap<std::uint32_t, std::string> contents;
    HashMap<std::uint32_t, std::uint32_t> fileSlotOf;
    contents.reserve( nodes.size() );
    fileSlotOf.reserve( nodes.size() );

    std::vector<PackedBodyPiece> pieces;   // packBodies' piece type: one <o>, before the grouping
    std::vector<NodeId>          spentTail;   // met after the budget was spent: named once, last (spentTailComment)
    std::size_t                  requestedCount = 0, shownCount = 0;
    for( NodeId id : nodes )
    {
        if( id >= ing.symbols.size() || ing.symbols[id].kind == SymKind::ModuleScope )
        {
            continue;   // no request (an invalid id), or no body to outline by construction (#60)
        }
        ++requestedCount;
        const Symbol&       s    = ing.symbols[id];
        const std::uint32_t f    = s.fileId;
        const std::uint32_t slot = fileSlotOf.emplace( f, std::uint32_t( fileSlotOf.size() ) ).first->second;
        if( used >= budgetBytes )
        {
            spentTail.push_back( id );   // the budget is spent: the rest of the rank order is the tail, named below
            continue;
        }
        auto it = contents.find( f );
        if( it == contents.end() )
        {
            std::string src;
            if( std::FILE* in = std::fopen( diskPath( ing, std::uint32_t( f ) ).c_str(), "rb" ) )
            {
                char buf[ 4096 ];  std::size_t n;
                while( ( n = std::fread( buf, 1, sizeof( buf ), in ) ) > 0 )
                {
                    src.append( buf, n );
                }
                std::fclose( in );
            }
            it = contents.emplace( f, std::move( src ) ).first;
        }
        const std::string sk = outlineSkeleton( it->second, s, compress, redact );
        if( sk.empty() )
        {
            continue;   // graceful: file gone, unreadable span, or nothing left — shown < total says so
        }

        std::string safe;  safe.reserve( sk.size() );              // split ]]>; scrub C0 controls (G4) + invalid UTF-8 (A4-F20)
        appendCdataSafe( sk, safe );
        std::string piece;
        char hdr[ 64 ];  rw::formatTo( hdr, sizeof( hdr ), "<o t=\"{}\" l=\"{}\" p=\"", symTag( s.kind ), s.line );
        piece += hdr;  piece += escapeXml( pathRel( f ), esc );
        piece += "\" n=\"";  piece += escapeXml( s.name, esc );  piece += "\"><![CDATA[";
        piece += safe;  piece += "]]></o>";
        used += safe.size();
        ++shownCount;
        if( shownIdsOut != nullptr )
        {
            shownIdsOut->push_back( id );
        }
        pieces.push_back( PackedBodyPiece{ slot, id, SIZE_MAX, false, std::move( piece ) } );
    }
    std::stable_sort( pieces.begin(), pieces.end(), []( const PackedBodyPiece& x, const PackedBodyPiece& y ) { return x.fileSlot < y.fileSlot; } );

    if( shownCount < requestedCount )
    {
        char open[ 96 ];
        rw::formatTo( open, sizeof( open ), "<outline shown=\"{}\" total=\"{}\" capped=\"1\">", shownCount, requestedCount );
        w.write( open );
    }
    else
    {
        w.write( "<outline>" );
    }
    for( const PackedBodyPiece& p : pieces )
    {
        w.write( p.xml );
    }
    w.write( spentTailComment( ing, spentTail, esc, "outlines" ) );
    w.write( "</outline>" );
    w.flush();
}

// S5-E HAS-A composition view: for a set of relevant symbols, emit the member-variable type edges
// (owner → member-type, rel="creates"|"uses") as a <compose> block. ONLY called from --for and
// --around (NOT from the default map). composeEdges are OUTSIDE the call graph (PageRank unchanged).
// relevantIds: the set of symbol ids in scope (from --for lens or --around ego-graph); we emit
// compose edges where the ownerSym is in the relevant set OR the typeSym is in the relevant set.
inline void packCompose( std::FILE* out, const IngestResult& ing,
                         const std::vector<ComposeEdge>& composeEdges,
                         const std::vector<NodeId>& relevantIds,
                         std::size_t* outFieldCount = nullptr )   // L2 (round-1 lever B1): the STUB's total= — the
                                                        // exact <field> row count this function itself emits (no
                                                        // cap exists here, so "pre-cap" and "emitted" are the same
                                                        // count; written whenever non-null)
{
    if( outFieldCount != nullptr ) { *outFieldCount = 0; }
    if( composeEdges.empty() || relevantIds.empty() )
    {
        return;
    }

    // build a quick membership set for O(log N) lookup
    std::vector<NodeId> relevant( relevantIds );
    std::sort( relevant.begin(), relevant.end() );

    const auto inSet = [ &relevant ]( NodeId id ) noexcept -> bool
    {
        const auto it = rw::sortutil::lowerBound( relevant.begin(), relevant.end(), id );
        return it != relevant.end() && *it == id;
    };

    XmlWriter         w( out );
    std::vector<char> esc;
    bool              open = false;

    for( const ComposeEdge& ce : composeEdges )
    {
        if( !inSet( ce.ownerSym ) && !inSet( ce.typeSym ) )
        {
            continue;
        }
        if( ce.ownerSym >= ing.symbols.size() )
        {
            continue;
        }
        if( outFieldCount != nullptr ) { ++*outFieldCount; }
        if( !open ) { w.write( "<compose>" );  open = true; }
        w.write( "<field name=\"" );  w.write( escapeXml( ce.fieldName, esc ) );
        w.write( "\" type=\"" );      w.write( escapeXml( ce.typeName, esc ) );
        w.write( "\" owner=\"" );     w.write( escapeXml( ce.ownerName, esc ) );
        w.write( "\" rel=\"" );       w.write( ce.rel );  w.write( "\"/>" );
    }
    if( open ) { w.write( "</compose>" );  w.flush(); }
}

// L2 (round-1 lever B1, §9.3 disclosed cut): does a comma-separated --sections=/`sections` value name this
// section? Closed set {lego, compose}; validated upstream (cli.h validateSectionsModifier, mcp.h's sections
// arm) — this reader is permissive on purpose (an already-validated value only), so it never has to refuse.
inline bool sectionsWant( std::string_view sections, std::string_view name ) noexcept
{
    std::string_view rest = sections;
    while( !rest.empty() )
    {
        const std::size_t comma = rest.find( ',' );
        const std::string_view tok = comma == std::string_view::npos ? rest : rest.substr( 0, comma );
        if( tok == name )
        {
            return true;
        }
        rest = comma == std::string_view::npos ? std::string_view() : rest.substr( comma + 1 );
    }
    return false;
}

// L2 (round-1 lever B1): the COUNTED STUB `<lego total="N" shown="0" capped="1" next="…"/>` (or `<compose …/>`) that
// replaces a ranked --for/`for` section by DEFAULT — a §9.3 disclosed cut, not a silent one: total= is the
// section's own pre-cap row count (packLego's post-dedup ifaces.size(), or packCompose's matched-edge
// count — the SAME tally each renderer already computes for its real body, never a second guess), shown="0"
// discloses that nothing was rendered here, and next= (E41 rule b: nextverb.h's ONE capped composer) carries
// the restoring spelling that returns BOTH sections byte-identically to the un-stubbed render in ONE call —
// named once, beside cli.h's --sections= flag: `--sections=lego,compose`. Called only when the section would
// have been non-empty (an absent section stays absent — no stub invents a row that was never going to exist).
// The legend clause defining the stub's own attributes, present-only (spliced in only on a run that actually
// emitted one) so a run with nothing to stub pays nothing — the D2/confidence/tail-legend precedent this file
// already follows for every other post-render disclosure. Deliberate rather than left to "total="/"shown="
// happening to already appear elsewhere in the document (legendcoveragecheck arm F's "sole closure" warning,
// the defect this clause was added to close): a reader meets `<lego total= shown= next=>` or `<compose …>`
// and this sentence, in the SAME document, whichever dialect it is. No "--" anywhere (G4: a double hyphen is
// ill-formed inside an XML comment) — named without its dashes, the kForCompactBundleLegend precedent
// ("the auto-bodies flag", never "--auto-bodies") for exactly the same reason.
inline constexpr std::string_view kForSectionStubLegend =
    "; lego/compose collapse to a counted stub by default (a disclosed cut): total= that section's own "
    "pre-cap row count, shown=\"0\" capped=\"1\" (nothing rendered here), next= names the sections=lego,compose flag "
    "that restores both sections byte-identically in one call";

// count-floor: the ranked <lego> block's count attributes (packLego's graphImplementors mode), defined present-only by the
// same post-render splice as the stub clause above, in both --for dialects and the MCP twin. No "--" (G4).
inline constexpr std::string_view kForLegoCountLegend =
    "; iface implementors=N counts every type an extends/implements clause binds to it (the lego verb's count), never the rows "
    "listed: shown_implementors=K only K impl rows here (implementors_capped=1), implementors_next= lists all; implementors_floor=1 an extends clause "
    "spelled like it bound nowhere, so N may be short (not proof of another), floor_next= lists every extends site";

// The prefix every attribute kForLegoCountLegend defines starts with (shown_implementors=/_next=/_floor=): a rendered
// ranked <lego> block holding it needs the clause. Attribute values are escaped, so ` implementors_` can only open one.
inline constexpr std::string_view kLegoCountAttrPrefix = " implementors_";

// L2 fault-injection fix (independent review, 2026-09-19): packLego/packCompose's out-params give the stub
// its total= on the buffered (memstream) path, but the ranked --for lens's OPEN_MEMSTREAM DEGRADE PATH
// (verbs_for.h, legoPreRendered/composePreRendered==false — RIPWIRE_FAULT_CHARGE_BUFFER=1 forces it) never
// buffers either section at all, so it had no count to build a stub from and fell back to emitting the FULL
// section regardless of --sections= — a silent bypass of the default cut. These two functions compute the
// SAME total= WITHOUT rendering or buffering anything (no FILE*, no allocation beyond one HashMap/sort), so
// the degrade path can build a correct stub even when open_memstream itself is the thing that is failing.
//
// legoPreCapRowCount mirrors packLego's own RANKED-mode selection (has a non-empty implementors list, deduped
// by name) exactly, and is provably interchangeable with it: packLego's dedup keeps the highest-RANKED
// survivor per name, but the COUNT of distinct names is independent of which survivor is kept or what order
// they are visited in, so this order-free walk yields the identical total= packLego's own render would have.
// Focused mode (--lego=TYPE, focusId != kNoNode) is a different shape (exactly one row, even at
// implementors=0) and is never routed through the ranked degrade path this exists for, so it is out of scope
// here — callers only reach this from the ranked (--for) lens.
inline std::size_t legoPreCapRowCount( const IngestResult& ing, const std::vector<std::vector<NodeId>>& implementors ) noexcept
{
    HashMap<std::string, char> seenName;
    std::size_t                count = 0;
    for( NodeId i = 0; i < implementors.size(); ++i )
    {
        if( i < ing.symbols.size() && !implementors[i].empty() && seenName.emplace( ing.symbols[i].name, char( 1 ) ).second )
        {
            ++count;
        }
    }
    return count;
}

// composePreCapRowCount mirrors packCompose's own inSet/ownerSym membership test verbatim (no cap exists on
// this section, so "pre-cap" and "emitted" are the same count, exactly as packCompose's own out-param
// documents) — the degrade-path twin of legoPreCapRowCount above, for the same reason.
inline std::size_t composePreCapRowCount( const IngestResult& ing, const std::vector<ComposeEdge>& composeEdges,
                                          const std::vector<NodeId>& relevantIds )
{
    if( composeEdges.empty() || relevantIds.empty() )
    {
        return 0;
    }
    std::vector<NodeId> relevant( relevantIds );
    std::sort( relevant.begin(), relevant.end() );
    const auto inSet = [ &relevant ]( NodeId id ) noexcept -> bool
    {
        const auto it = rw::sortutil::lowerBound( relevant.begin(), relevant.end(), id );
        return it != relevant.end() && *it == id;
    };
    std::size_t count = 0;
    for( const ComposeEdge& ce : composeEdges )
    {
        if( ( inSet( ce.ownerSym ) || inSet( ce.typeSym ) ) && ce.ownerSym < ing.symbols.size() )
        {
            ++count;
        }
    }
    return count;
}

inline std::string sectionStubXml( const char* tag, std::size_t total, std::string_view nextInvocation )
{
    // true by construction at every call site: a stub is only ever built in place of a section that just
    // rendered non-empty (packLego/packCompose return early, with *outPreCapCount == 0, on a genuinely
    // empty section) — total=0 here would mean the caller is about to assert a stub the section never had.
    ASSUME( total > 0, "sectionStubXml: called for a section whose own pre-cap count is 0 — the caller should have left it absent instead" );
    std::string s;
    s.reserve( 40 + std::string_view( tag ).size() * 2 + nextInvocation.size() );
    s += '<';  s += tag;
    s += " total=\"";  s += std::to_string( total );  s += "\" shown=\"0\" capped=\"1\"";
    s += rw::nextAttrXml( nextInvocation );
    s += "/>";
    return s;
}

// R2-L2' (round-2, priced re-registration of L2/B1): the ONE size-gate decision both call sites (the CLI
// --for lens, verbs_for.h; its MCP twin, mcpverbs.h) share — pulled out to a standalone function so the
// price rule lives in exactly one place and neither caller's own (already long) function carries its
// branching. Builds the candidate stub itself (the caller reuses it verbatim on a collapse, never a second,
// differently-priced build) and decides: collapse iff the section is SMALLER than what would replace it —
// stub bytes PLUS the unshared, whole charge for kForSectionStubLegend (never split between lego and
// compose, even when both collapse in the same answer and the clause itself is spliced once) — the
// pre-registered simplification (rv-prereg2 Amendment 1, R4). Posture-independent by construction:
// kForSectionStubLegend is the one string both --legend=full and --legend=compact splice.
//
// hasRenderedBytes=false is the open_memstream DEGRADE PATH: no buffered render exists to measure, only a
// row count (the caller's preCapTotal, computed by legoPreCapRowCount/composePreCapRowCount WITHOUT
// rendering). Sizing a section this function never measured would be the undisclosed guess §9.3 forbids, and
// the rule is "collapse ONLY WHEN CHEAPER" — so an unmeasured section never collapses: the caller streams the
// full section directly, exactly what --sections= would restore (CodeRabbit 4054594306). Collapsing it anyway
// (round 1's unconditional rule, which this path kept until then) replaced a section like test/hasafix's
// two-row <compose> with a LARGER stub plus its legend clause, so the section's shape depended on whether an
// allocation succeeded. That path already omits est_tokens= and says so (ForLensBlockCharge), so a full
// section there is disclosed as unmeasured, never priced wrong.
struct SectionStubPricing
{
    bool        collapse;
    std::string stubXml;   // always built for a real candidate, whether or not collapse ends up true —
                           // the caller's ENSURES prices it either way, and a collapse reuses it as-is.
};

inline SectionStubPricing priceSectionStub( const char* tag, std::size_t preCapTotal, std::string_view nextInvocation,
                                            bool hasRenderedBytes, std::size_t renderedBytes )
{
    SectionStubPricing p{ .collapse = false, .stubXml = sectionStubXml( tag, preCapTotal, nextInvocation ) };
    p.collapse = hasRenderedBytes && renderedBytes > p.stubXml.size() + kForSectionStubLegend.size();
    ENSURES( !p.collapse || ( hasRenderedBytes && p.stubXml.size() < renderedBytes ),
             "priceSectionStub: a collapse was decided without measured bytes, or the stub is not smaller than the section" );
    return p;
}

// One stubbable --for section (<lego> or <compose>) as the stub plan reads it.
struct ForStubbableSection
{
    bool        hasContent;      // the section would render non-empty
    std::size_t preCapTotal;     // its own pre-cap row count: the stub's total=
    bool        rendered;        // its bytes were measured (false = the open_memstream degrade path, never collapsed)
    std::size_t renderedBytes;   // the measured full render (0 when !rendered)
};

// The <lego>/<compose> stub decision of a ranked --for answer: which section collapses (L2 / R2-L2', priceSectionStub) and
// the ONE restoring spelling. One function for the CLI lens (verbs_for.h runForLens) and its MCP twin (mcpverbs.h
// forTaskText), for both the final decision and the <sigs> charge (forSectionsSigCharge below).
struct ForSectionStubPlan
{
    std::string        nextInvocation;   // empty when neither section is a candidate
    SectionStubPricing lego{};
    SectionStubPricing compose{};
    bool               legoWillStub    = false;
    bool               composeWillStub = false;

    // the bytes the two sections occupy as served: a collapsing section at its stub, any other at its measured render.
    // kForSectionStubLegend is not in it: a disclosure clause, exempt from the <sigs> charge like the e=/owner/tail clauses.
    [[nodiscard]] std::size_t servedBytes( const ForStubbableSection& legoIn, const ForStubbableSection& composeIn ) const noexcept
    {
        return ( legoWillStub ? lego.stubXml.size() : legoIn.renderedBytes ) + ( composeWillStub ? compose.stubXml.size() : composeIn.renderedBytes );
    }
};

inline ForSectionStubPlan planForSectionStubs( std::string_view sections, std::string_view forTask, const ForStubbableSection& legoIn,
                                               const ForStubbableSection& composeIn )
{
    ForSectionStubPlan p;
    // a CANDIDATE has content and was not opted back in by --sections=; it collapses only when its stub is cheaper
    const bool legoCandidate    = legoIn.hasContent && !sectionsWant( sections, "lego" );
    const bool composeCandidate = composeIn.hasContent && !sectionsWant( sections, "compose" );
    if( legoCandidate || composeCandidate )
    {
        p.nextInvocation = nextFlag( "--for=", forTask );
        p.nextInvocation += ' ';
        p.nextInvocation += nextFlag( "--sections=", "lego,compose" );
    }
    if( legoCandidate )
    {
        p.lego = priceSectionStub( "lego", legoIn.preCapTotal, p.nextInvocation, legoIn.rendered, legoIn.renderedBytes );
    }
    if( composeCandidate )
    {
        p.compose = priceSectionStub( "compose", composeIn.preCapTotal, p.nextInvocation, composeIn.rendered, composeIn.renderedBytes );
    }
    p.legoWillStub    = legoCandidate && p.lego.collapse;
    p.composeWillStub = composeCandidate && p.compose.collapse;
    const std::size_t served = p.servedBytes( legoIn, composeIn );
    ENSURES( served <= legoIn.renderedBytes + composeIn.renderedBytes,
             "planForSectionStubs: a collapse made the two sections bigger than their measured renders" );
    return p;
}

// round C (forbudget-soft, owner decision 2026-10-14: RESERVE SECTIONS FIRST): under a soft target a stubbable section is
// served whole when the two sections' measured renders fit what the rows at the target cut left of the bundle budget
// (`shareBytes`). The collapse exists to save bytes a hard ceiling could not spare; a section that fits its share keeps it,
// because a stub there serves less than the retired ceiling did (forbudget-soft §B5: s078/s083, a 1-interface <lego> became a
// stub once the soft target's wider rows widened its scope). Otherwise the caller's --sections= stands and the priced
// collapse (planForSectionStubs) decides. The default regime never calls this: its stub posture is unchanged.
// `shareBytes` is net of what the sections after them serve at a spent share: the CLI passes its share less the <tail> shell
// and compact <hops> first row (verbs_for.h forSoftTrailingFloorBytes), because the rows at the cut never give way and a whole
// section plus those floors would serve past the target (forsoftbudgetcheck (ST-L), 2026-11-08).
inline std::string_view forSoftSectionsOptIn( std::string_view sections, std::size_t legoBytes, std::size_t composeBytes,
                                              std::size_t shareBytes ) noexcept
{
    return legoBytes + composeBytes <= shareBytes ? std::string_view( "lego,compose" ) : sections;
}

// lego-charge (K18 root cause): what <lego>/<compose> cost the <sigs> budget, computed BEFORE the sigs render. It used to be
// the full pre-rendered bytes, while the default answer serves a collapsing section as a ~120 B stub: textual's 6.5 KB lego
// left 71 B for <sigs> (4 rows shipped in a 4.6 KB answer under a 7.5 KB ceiling). Now a section is charged as it is SERVED.
// Two rules decide what "served" means here:
//  * Without an explicit ceiling, the charge is the DEFAULT answer's, also under --sections=: the stub's next= promises the
//    sections back "byte-identically in one call" (kForSectionStubLegend), and only a call whose <sigs> match the stubbed
//    answer's renders them so (the lego is narrowed to the rendered sigs' files, §P3×§P4). The restored sections then ride
//    on top of that answer, priced in est_tokens=; charging them in full would serve FEWER rows than the stub promised.
//  * Under an explicit ceiling (--token-budget / MCP budget_tokens), a section --sections= opts into is
//    charged at its full render: the ceiling is a hard bound, and the stub's next= never carries one.
// The charge is taken before the §P3×§P4 narrow, on the pre-narrow render and count. The narrow only empties implementor
// lists, so a served stub's total= can only shrink (runForLens ENSURES it). A section served whole was charged at its
// pre-narrow render, as it was before this change.
inline ForSectionStubPlan forSectionsSigChargePlan( std::string_view sections, bool explicitCeiling, std::string_view forTask,
                                                    const ForStubbableSection& legoIn, const ForStubbableSection& composeIn )
{
    return planForSectionStubs( explicitCeiling ? sections : std::string_view(), forTask, legoIn, composeIn );
}

// B6.3 HTTP-route cross-service view: for a set of relevant symbols, emit the synthesized route USE→DEF
// edges (client call → server handler) as a <routes> block. ONLY called from --for and --around (NOT the
// default map) — see model.h RouteEdge / graph.h buildGraph's B6.3 section for how these are matched.
// relevantIds: the set of symbol ids in scope; we emit a route where fromSym is in the set OR toSym is.
inline void packRoutes( std::FILE* out, const IngestResult& ing,
                        const std::vector<RouteEdge>& routeEdges,
                        const std::vector<NodeId>& relevantIds )
{
    if( routeEdges.empty() || relevantIds.empty() )
    {
        return;
    }

    std::vector<NodeId> relevant( relevantIds );
    std::sort( relevant.begin(), relevant.end() );

    const auto inSet = [ &relevant ]( NodeId id ) noexcept -> bool
    {
        const auto it = rw::sortutil::lowerBound( relevant.begin(), relevant.end(), id );
        return it != relevant.end() && *it == id;
    };

    XmlWriter         w( out );
    std::vector<char> esc;
    bool              open = false;

    for( const RouteEdge& re : routeEdges )
    {
        if( !inSet( re.fromSym ) && !inSet( re.toSym ) )
        {
            continue;
        }
        if( !open ) { w.write( "<routes>" );  open = true; }
        w.write( "<route method=\"" );  w.write( httpMethodTag( re.method ) );
        w.write( "\" path=\"" );        w.write( escapeXml( re.path, esc ) );
        w.write( "\" from=\"" );        w.write( escapeXml( re.fromName, esc ) );
        w.write( "\" to=\"" );          w.write( escapeXml( re.toName, esc ) );  w.write( "\"/>" );
    }
    if( open ) { w.write( "</routes>" );  w.flush(); }
}

// R8: --with-graph — a compact MERMAID flowchart of the bundle's anchor
// neighborhood, appended right before </ctx> when passed alongside --for/--pack-task. Reuses the SAME
// mermaid syntax the --mermaid module-dependency view emits (flowchart direction, quoted labels, `"`→`'`
// safety) instead of inventing a second emitter. Nodes = the top-N (N<=kWithGraphNodeCap) ranked symbols,
// labelled "name (file:line)"; edges = 1-hop call edges where BOTH ends are in that same top-N set (the
// neighborhood, not the whole graph). Deterministic ordering: rank order (rank desc, id asc — the same
// key every other pack* view sorts by) for nodes, then ascending target id (CSR order) for edges. Callers
// opt in explicitly (G5: additive) — a rendered diagram costs more tokens than the sigs it sits beside,
// worth it only when the reading agent renders mermaid natively.
inline constexpr std::size_t kWithGraphNodeCap = 8;

inline void packGraphBlock( std::FILE* out, const IngestResult& ing, const std::vector<float>& rank,
                            const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets )
{
    const std::size_t S = ing.symbols.size();
    if( S == 0 )
    {
        return;
    }

    std::vector<NodeId> order( S );
    for( NodeId i = 0; i < S; ++i )
    {
        order[i] = i;
    }
    sortutil::radixSortByScoreDescId( order, rank );
    const std::size_t keep = std::min( kWithGraphNodeCap, S );
    const std::vector<NodeId> nodes( order.begin(), order.begin() + keep );   // rank order, id 0..keep-1 index

    const auto indexOf = [ & ]( NodeId id ) -> std::size_t   // linear scan is fine at keep<=8
    {
        for( std::size_t j = 0; j < nodes.size(); ++j )
        {
            if( nodes[j] == id )
            {
                return j;
            }
        }
        return std::size_t( -1 );
    };
    const auto sanitize = []( std::string s ) -> std::string
    {
        for( char& ch : s )
        {
            if( ch == '"' )
            {
                ch = '\''; // mermaid label safety (same rule as --mermaid)
            }
        }
        return s;
    };

    std::string body = "flowchart LR\n";
    for( std::size_t i = 0; i < keep; ++i )
    {
        const Symbol& s = ing.symbols[ nodes[i] ];
        const std::string file = s.fileId < ing.files.size() ? ing.files[ s.fileId ] : std::string();
        // §B14 site 6 — composed on std::string. This one lives inside appendCdataSafe so it never breached
        // G4; a char[512] instead produced a WELL-FORMED document that says something FALSE: the truncation
        // deleted the closing `"]` AND the trailing '\n', gluing the next node declaration onto the cut label
        // (measured on base at a 600-byte path: 8 node lines collapsed into ONE 4097-byte line that also
        // swallowed the first edge). "sanitize" only swaps '"' for '\'' — a same-width scrub, so the cut still
        // landed inside markup. See the FIXED-BUFFER RULE above escapeXml.
        body += "n";  body += std::to_string( i );
        body += "[\"";
        body += sanitize( s.name );
        body += " (";  body += sanitize( file );
        body += ":";   body += std::to_string( s.line );
        body += ")\"]\n";
    }
    for( std::size_t i = 0; i < keep; ++i )
    {
        const NodeId u = nodes[i];
        if( outOff.empty() || u + 1 >= outOff.size() )
        {
            continue;
        }
        for( std::uint32_t k = outOff[u]; k < outOff[u + 1]; ++k )     // outTargets is deduped, ascending per source (CSR order)
        {
            const std::size_t j = indexOf( outTargets[k] );
            if( j == std::size_t( -1 ) )
            {
                continue; // 1-hop among the top-N only — not the whole graph
            }
            char eb[ 32 ];
            rw::formatTo( eb, sizeof( eb ), "n{} --> n{}\n", i, j );
            body += eb;
        }
    }

    std::string safe;  safe.reserve( body.size() );
    appendCdataSafe( body, safe );   // splits any "]]>" so hostile names/paths can't break the CDATA (G4)

    XmlWriter w( out );
    w.write( "<graph fmt=\"mermaid\"><![CDATA[" );
    w.write( safe );
    w.write( "]]></graph>" );
    w.flush();
}

// The interface method-CONTRACT (<m>) is only emitted where the language captures interface members
// as real method symbols with a signature span the tags query pins correctly. Measured: C++/ObjC in-class
// methods are captured soundly (SymKind::Method, correct sigStartByte/sigEndByte). For TS/Java/Rust the
// interface's OWN members are NOT captured as method symbols the same way — scanning the iface span there
// grabs the interface's own declaration line and emits garbage (`<m>interface Animal</m>`). Go (#404): an
// interface's method_elem rows are methods scoped to the interface (ingest_names.h kScopeOwners type_spec),
// so its contract is sound; a Go struct's methods are declared by receiver OUTSIDE its body, so a struct keeps
// the caveat. Declarative (langfacts.h legoContract, not a scattered if): emit <m> only where the surface is
// correct; suppress it (emit the <impl> list alone) elsewhere. A correct empty contract beats a broad wrong one.
inline bool legoMethodContractSound( const Symbol& type ) noexcept
{
    const LegoContract reach = langFacts( type.lang ).legoContract;
    return reach == LegoContract::EveryType || ( reach == LegoContract::InterfacesOnly && type.kind == SymKind::Interface );
}

// §A9.4 — the suppression above, SAID OUT LOUD on the targeted verb. A Rust `trait Vehicle` with two
// methods emitted nothing while the C++ `Shape` beside it emitted its contract, so a caller who named ONE
// type read the silence as "this interface declares no methods" — a false zero. Suppression stays (a
// correct empty contract beats a broad wrong one); it now carries a tell. RANKED (--for) mode is left
// byte-identical: it emits a taste of many interfaces rather than an answer about one, so there is no
// single absence for a reader to misread.
//
// The returned literal is spliced INSIDE the <iface> attribute list, between the still-open n=/p= quote and
// the `" implementors="` tail — hence the leading quote and the missing trailing one.
inline const char* legoContractCaveat( bool isContractExtracted, bool isTargeted ) noexcept
{
    return ( isTargeted && !isContractExtracted ) ? "\" methods=\"0\" caveat=\"not-extracted-for-lang" : "";
}

// #404 + #947 CodeRabbit: the Go interface clause of the NAMED verb's legend, its own comment beside kLegoLegend (which stays
// one closed literal, byte-identical on every other language's answer), present exactly when the target is a Go interface
// whose contract is read. No double hyphen: it rides an XML comment. CLI and MCP share it.
inline constexpr const char* kLegoGoInterfaceLegendComment =
    "<!-- ripwire lego: a Go interface's <m> rows ARE read, off its own body: the methods it declares there. A Go interface's "
    "embedded interfaces and type-set terms (~T constraints) are not read, so its <m> rows are a floor on its method set; "
    "unread_elems=N counts those N elements when present. -->";

inline const char* legoGoInterfaceLegendComment( const Symbol& focus ) noexcept
{
    return langFacts( focus.lang ).legoContract == LegoContract::InterfacesOnly && legoMethodContractSound( focus )
               ? kLegoGoInterfaceLegendComment
               : "";
}

// lane lego-unread-for-lang — the SIBLING of the caveat above, for the other half of the answer. The method
// contract is "not extracted for this language"; the implementor relation can be NOT READ AT ALL for it, and the
// two are independent facts about one row (a Go interface has both; an ObjC one has only this).
//
// WHY. `implementors=` is built from the derived → base extends/implements edges captureBases reads
// (src/ingest_relations.h), and the clause it walks does not exist in every language: Go states conformance
// structurally and writes no clause at all, and ObjC / GDScript / Clojure / C write theirs in a shape that chain
// does not read (LangFacts::implementorEdges, src/langfacts.h — measured per language by
// test/legounreadlangcheck.sh (D), not asserted here). The targeted verb printed that as `implementors="0"`, so
// `--lego=Packager` on nfpm answered a confident zero about an interface six packagers implement: the reader was
// told to write from scratch with the template it asked for sitting in the tree. This repository's rule is that a
// zero means "none found", never "none exists", and a count that cannot be a total is labelled a floor — and
// neither reading is available here, because nothing was measured to be short OF.
//
// So the count is OMITTED and this attribute rides instead: unknown, not zero. That is exactly the shape the
// arch-honest lane already uses for the same class of gap (`no_file_edges=LANGS`, src/graphlegend.h: "A <f> row
// with no_file_edges= and no edge observed has no afferent=/instab=/transitive=: unknown, not zero"), and the
// value names the language for the same reason that one does — the reader of a mixed tree needs to know WHICH
// row's silence is unmeasured. RANKED (--for) mode cannot reach this: it selects interfaces by having a non-empty
// implementor list, so it never prints a zero for a reader to misread (packLego's ranked branch below).
//
// A count that exists ANYWAY keeps its number beside the disclosure (the caller's own count, a floor over whatever
// evidence did reach the graph) rather than being hidden — the same decision archhonestcheck's arm (K) pins for a
// no-edge language that does have an observed edge.
/// Whether this language's implementor relation is read at all — the ONE spelling of the question, so the emitter and
/// anything that later reasons about an <iface> row cannot drift apart.
inline bool legoImplementorEdgesUnread( Lang lang ) noexcept
{
    return langFacts( lang ).implementorEdges == ImplementorEdges::Unread;
}

/// The TARGETED <iface> row's count attributes: ` implementors="N"` where the relation is read, the disclosure alone
/// where it is not and nothing was found (absent is the only honest reading), and BOTH where it is not read and an
/// edge reached the graph anyway — the count is then a floor over that evidence, which hiding it would lose.
inline std::string legoTargetedImplementorsAttrs( Lang lang, std::size_t directCount )
{
    const bool  unread = legoImplementorEdgesUnread( lang );
    std::string out    = unread && directCount == 0 ? std::string() : " implementors=\"" + std::to_string( directCount ) + "\"";
    return unread ? out + " implementors_unread_for_lang=\"" + langTag( lang ) + "\"" : out;
}

// Go's lexical units the --lego body scans below must step over whole (#947 CodeRabbit). A comment at `i` moves `i` past it and
// returns true; `sawNewline` is set when a /* */ comment held a newline (the spec reads such a comment as one). Go block
// comments do not nest. A line comment stops AT its newline, left to the caller.
inline bool goSkipComment( std::string_view src, std::size_t& i, bool& sawNewline ) noexcept
{
    const char next = i + 1 < src.size() ? src[ i + 1 ] : '\0';
    if( src[ i ] != '/' || ( next != '/' && next != '*' ) )
    {
        return false;
    }
    const std::string_view closer = next == '/' ? "\n" : "*/";
    const std::size_t      close  = src.find( closer, i + 2 );
    const std::size_t      stop   = close == std::string_view::npos ? src.size() : close + ( next == '/' ? 0 : closer.size() );
    sawNewline                    = next == '*' && src.substr( i, stop - i ).find( '\n' ) != std::string_view::npos;
    i                             = stop;
    return true;
}

// A Go string, raw string or rune literal at `i`: moves `i` past it and returns true (an unterminated interpreted literal
// stops at its line's end). False, `i` unmoved, when none starts there.
inline bool goSkipLiteral( std::string_view src, std::size_t& i ) noexcept
{
    const char quote = src[ i ];
    if( quote != '"' && quote != '\'' && quote != '`' )
    {
        return false;
    }
    const bool raw = quote == '`';
    for( ++i; i < src.size() && src[ i ] != quote && ( raw || src[ i ] != '\n' ); i += !raw && src[ i ] == '\\' && i + 1 < src.size() ? 2u : 1u )
    {
    }
    i += i < src.size() && src[ i ] == quote ? 1u : 0u;
    return true;
}

// The byte offset of the `{` that opens a Go type's body inside its span, or type.endByte when there is none: searched from
// the declaration's start (a Go type_spec has no body field, so its sigEndByte is its endByte), stepping over comments and
// literals (`type I /* { } */ interface { … }`) and a type parameter list (`[T interface{ ~int }]`), so neither a comment's
// brace nor a constraint's is read as the body's.
inline std::size_t legoBodyOpenBrace( std::string_view src, const Symbol& type )
{
    const std::string_view span = src.substr( 0, std::min<std::size_t>( type.endByte, src.size() ) );
    std::size_t            i    = type.sigEndByte < type.endByte ? type.sigEndByte : type.sigStartByte;
    int bracketDepth = 0;
    bool sawNewline  = false;
    while( i < span.size() )
    {
        if( goSkipComment( span, i, sawNewline ) || goSkipLiteral( span, i ) )
        {
            continue;
        }
        if( span[ i ] == '{' && bracketDepth == 0 )
        {
            return i;
        }
        bracketDepth += span[ i ] == '[' ? 1 : ( span[ i ] == ']' && bracketDepth > 0 ? -1 : 0 );
        ++i;
    }
    return type.endByte;
}

// The members --lego lists as a type's method contract (<m>), in symbol order: a method in the type's file whose signature
// starts inside the type's span, whose OWN nearest class-like scope is the type, and whose signature span reads in the file.
// FIX #2 (nested-class over-list): span-containment alone lists a method of a class NESTED inside the iface (that method's
// span sits within the iface's span too), so the scope must BE the iface — Symbol::scope carries exactly that (the nearest
// enclosing class/struct name; enclosingScopeOf in ingest). Outer::Nested::nestedMethod (scope "Nested") is excluded.
// #404 (Go): the scope walker stops at the type_spec, so two kinds of method are scoped to a named Go interface without
// being its own: one of an interface LITERAL written in a member's signature (`Visit(n interface{ Pos() int })`), which sits
// inside a strictly wider member signature, and one a type parameter's constraint declares (`type Box[T interface{ Key()
// string }] interface { … }`, #947 CodeRabbit), which starts before the body's `{`. Neither is listed.
inline std::vector<const Symbol*> legoContractMembers( const IngestResult& ing, const Symbol& type, std::string_view src )
{
    const std::size_t firstByte = langFacts( type.lang ).legoContract == LegoContract::InterfacesOnly
                                      ? legoBodyOpenBrace( src, type ) + 1
                                      : type.sigStartByte;
    std::vector<const Symbol*> members;
    for( const Symbol& m : ing.symbols )
    {
        if( m.kind != SymKind::Method || m.fileId != type.fileId || m.id == type.id || m.scope != type.name )
        {
            continue;
        }
        if( m.sigStartByte < firstByte || m.sigStartByte >= type.endByte || m.sigEndByte <= m.sigStartByte || m.sigEndByte > src.size() )
        {
            continue;
        }
        members.push_back( &m );
    }
    const auto insideAnotherMember = [ & ]( const Symbol* m ) noexcept
    {
        return std::any_of( members.begin(), members.end(), [ m ]( const Symbol* o )
                            { return o->sigStartByte <= m->sigStartByte && m->sigEndByte <= o->sigEndByte
                                  && o->sigEndByte - o->sigStartByte > m->sigEndByte - m->sigStartByte; } );
    };
    std::vector<const Symbol*> own;
    own.reserve( members.size() );
    std::copy_if( members.begin(), members.end(), std::back_inserter( own ), [ & ]( const Symbol* m ) { return !insideAnotherMember( m ); } );
    return own;
}

// A contract member's <m> text. A Go interface's member is a method_elem: it has no body, so its whole span is the signature
// and a `{` or `;` in it belongs to a type literal (`Walk(n interface{ Pos() int }) bool`, #947 CodeRabbit), never a body's.
inline std::string legoMemberSig( std::string_view src, const Symbol& type, const Symbol& member, RedactCounts* redact )
{
    return langFacts( type.lang ).legoContract == LegoContract::InterfacesOnly
               ? cleanSigText( src.substr( member.sigStartByte, member.sigEndByte - member.sigStartByte ), redact )
               : cleanSig( src.data(), member.sigStartByte, member.sigEndByte, redact );
}

// One flag per byte of [bodyStart, bodyEnd): 1 where a listed member's signature span covers it. A span wholly outside the
// body covers none of it (and must not be subtracted from: an unsigned wrap there wrote far past the mask, #947 CodeRabbit).
inline std::vector<char> legoMemberCoveredBytes( const std::vector<const Symbol*>& members, std::size_t bodyStart, std::size_t bodyEnd )
{
    std::vector<char> covered( bodyEnd - bodyStart, 0 );
    for( const Symbol* m : members )
    {
        if( m->sigEndByte <= bodyStart || m->sigStartByte >= bodyEnd )
        {
            continue;
        }
        const std::size_t lo = m->sigStartByte < bodyStart ? 0 : m->sigStartByte - bodyStart;
        const std::size_t hi = m->sigEndByte   > bodyEnd   ? covered.size() : m->sigEndByte - bodyStart;
        std::fill( covered.begin() + static_cast<std::ptrdiff_t>( lo ), covered.begin() + static_cast<std::ptrdiff_t>( hi ), char( 1 ) );
    }
    return covered;
}

// Count the Go interface elements in `body` (the bytes after the opening `{`) that no listed member covers. An element ends
// where Go's own grammar ends it: at a `;`, or at a newline that follows a token able to end one (the spec's semicolon
// insertion: an identifier, a literal, `)`, `]` or `}`), so `~int |` wrapped onto a second line stays one union. Only the
// body's own depth counts: a nested `{…}` (`~struct{ X int }`) is part of its element, and the walk ends at the body's own
// closing `}`. Comments and literals are stepped over whole (goSkipComment, goSkipLiteral).
inline int legoCountUncoveredElems( std::string_view body, const std::vector<char>& covered )
{
    int  count    = 0;
    int  depth    = 0;
    bool pending  = false;   // uncovered element text seen since the last boundary
    bool endsElem = false;   // the last token read could end an element at a newline
    const auto boundary = [ & ]() noexcept { count += pending ? 1 : 0; pending = false; endsElem = false; };
    for( std::size_t i = 0; i < body.size(); )
    {
        if( covered[ i ] )
        {
            boundary();   // a listed member is an element of its own
            ++i;
            continue;
        }
        bool sawNewline = false;
        if( goSkipLiteral( body, i ) )
        {
            pending  = true;   // a literal is a token, and one that can end an element
            endsElem = true;
            continue;
        }
        if( goSkipComment( body, i, sawNewline ) )
        {
            if( sawNewline && depth == 0 && endsElem )
            {
                boundary();
            }
            continue;
        }
        const char c = body[ i++ ];
        if( c == ' ' || c == '\t' || c == '\r' )
        {
            continue;
        }
        if( depth == 0 && ( c == '\n' || c == ';' || c == '}' ) )
        {
            if( c == ';' || c == '}' || endsElem )
            {
                boundary();
            }
            if( c == '}' )
            {
                return count;
            }
            continue;
        }
        if( c == '\n' )
        {
            continue;
        }
        depth   += ( c == '(' || c == '[' || c == '{' ) ? 1 : ( ( c == ')' || c == ']' || c == '}' ) && depth > 0 ? -1 : 0 );
        pending  = true;
        endsElem = namesplit::isIdentChar( c ) || c == ')' || c == ']' || c == '}' || static_cast<unsigned char>( c ) >= 0x80;
    }
    boundary();
    return count;
}

// Count the interface body elements that legoContractMembers does NOT list: embedded interfaces and type-set terms
// (e.g. `~int | ~float64`). Returns 0 when every body element is listed. The source must already be loaded.
inline int legoUnreadElems( std::string_view src, const Symbol& type, const std::vector<const Symbol*>& members )
{
    if( src.empty() || type.endByte <= type.sigStartByte )
    {
        return 0;
    }
    const std::size_t bodyOpen = legoBodyOpenBrace( src, type );
    // The body is (bodyOpen, bodyEnd) exclusive of the opening brace.
    const std::size_t bodyStart = bodyOpen + 1;
    const std::size_t bodyEnd   = std::min<std::size_t>( type.endByte, src.size() );
    if( bodyOpen >= type.endByte || bodyStart >= bodyEnd )
    {
        return 0;
    }
    return legoCountUncoveredElems( src.substr( bodyStart, bodyEnd - bodyStart ), legoMemberCoveredBytes( members, bodyStart, bodyEnd ) );
}

// --lego's ROLE order over the tower (graph.h applyNameTower), view-local: the answer to "--lego=NAME" is a TYPE with
// something to show, so every type kind (Class/Struct/Interface/named type) shares ONE rung, and on it the keys are,
// in order: at least one implementor (the <impl> rows); a method contract that is extracted (legoMethodContractSound —
// no not-extracted caveat, its <m> rows are read; today a C++ / Objective-C definition or a Go interface, decided by the language and kind,
// so it must NOT outrank an implementor: a data-only C++ class would beat a Rust trait that has implementors,
// rv-pr432-delta B1); then the tower's own key — kind rank (an Interface above a
// Class), the leading symbol's language (the tower's own front among the tied, CodeRabbit #440), then the tower's incoming
// order. Every other rung keeps the tower rank (a Method above the types, a
// constructor just below them). Measured (diagnosis @mpapis, #432): `--lego=Shape` on this repository answered an
// Elixir `shape.ex` (Interface, methods="0" caveat) over the C++ `Shape` whose contract is extracted
// (a9disclosurecheck §A9.4); `--lego=Marker` answered the Java `interface Marker` (no implementor) over the Kotlin
// one the grammar tags as a class, which `Tagged` implements (kotlincheck §13). A Rust trait still leads a same-named
// struct (nushell FromValue, PluginCommand): its implementors keep it ahead, and so does the kind rank.
// Where every candidate has implementors (§A9.4 Shape: C++ 4, Elixir 2, Rust 2) the extracted contract settles it.
inline std::vector<NodeId> legoRoleOrder( const IngestResult& ing, const std::vector<std::vector<NodeId>>& implementors, std::vector<NodeId> ids )
{
    if( ids.size() < 2 )
    {
        return ids;
    }
    struct RoleKey
    {
        int         rung;
        bool        hasImplementor;
        bool        isContractExtracted;
        int         towerRank;
        std::size_t towerPos;   // the candidate's place in the incoming tower order: the tie reference and the last key (CodeRabbit #440)
        NodeId      id;
    };
    const std::vector<int> towerRanks = nameTowerRanks( ing, ids );
    const int              typeRung   = 2 * kindSpecificity( SymKind::Interface );
    std::vector<RoleKey>   keys;
    keys.reserve( ids.size() );
    for( std::size_t i = 0; i < ids.size(); ++i )
    {
        const NodeId  id     = ids[ i ];
        const Symbol& s      = ing.symbols[ id ];
        const bool    isType = namespaceCompatible( RefRole::Type, s.kind );   // graph.h's one statement of "a type definition"
        keys.push_back( RoleKey{ isType ? typeRung : towerRanks[ i ], isType && id < implementors.size() && !implementors[ id ].empty(),
                                 isType && legoMethodContractSound( s ), towerRanks[ i ], i, id } );
    }
    const auto ahead = []( const RoleKey& a, const RoleKey& b ) noexcept
    {
        return std::tuple( a.rung, a.hasImplementor, a.isContractExtracted, a.towerRank )
             > std::tuple( b.rung, b.hasImplementor, b.isContractExtracted, b.towerRank );
    };
    const RoleKey reference = *std::min_element( keys.begin(), keys.end(), [ & ]( const RoleKey& a, const RoleKey& b )
                                                 { return ahead( a, b ) || ( !ahead( b, a ) && a.towerPos < b.towerPos ); } );   // the tower's own front among the tied
    const Lang referenceLang = ing.symbols[ reference.id ].lang;
    std::sort( keys.begin(), keys.end(), [ & ]( const RoleKey& a, const RoleKey& b ) noexcept
               {
                   if( ahead( a, b ) || ahead( b, a ) )
                   {
                       return ahead( a, b );
                   }
                   const bool refA = ing.symbols[ a.id ].lang == referenceLang, refB = ing.symbols[ b.id ].lang == referenceLang;
                   if( refA != refB )
                   {
                       return refA;
                   }
                   return a.towerPos < b.towerPos;   // the tower already ordered these (stated language, kind, majority tie, content key)
               } );
    for( std::size_t i = 0; i < ids.size(); ++i )
    {
        ids[ i ] = keys[ i ].id;
    }
    return ids;
}

// --lego's single pick (CLI --lego=TYPE and the MCP lego verb): resolveFocus's pick (graph.h focusOfOrderedMatches:
// code first, a bodyless C/C++ front yields to its same-scope body) over legoRoleOrder instead of the bare tower.
inline NodeId resolveLegoFocus( const IngestResult& ing, const std::vector<std::vector<NodeId>>& implementors, std::string_view spec,
                                std::size_t* unprovenDefCountOut )
{
    std::vector<NodeId> matches = resolveAllByNameQualified( ing, spec, unprovenDefCountOut );   // the tower order, every tier
    return focusOfOrderedMatches( ing, legoRoleOrder( ing, implementors, std::move( matches ) ) );
}

// §P3 SCOPE (bundle embeddings only). packLego's ranked mode treats "has implementors" as "is an interface",
// so scoping THAT map is the filter: this returns a view of `implementors` in which every interface the task
// did not reach has an EMPTY implementor list — packLego then ranks and emits only what is left, and emits no
// <lego> element at all when nothing is (its own ifaces.empty() early return). Reached = the interface, or one
// of its implementors, is on the caller's RESOLVED SURFACE: the top-N ranked ids the bundle already selected,
// plus the files those ids live in (an interface declared in a file the task actually opened is on-topic even
// when the interface symbol itself missed the cut).
//
// Why it exists: ranking alone never REMOVED anything, so `--for="cache invalidation"` answered with ten
// unrelated test-fixture interfaces (Shape, Animal, IGreeter, …). Ten irrelevant interfaces are worse than
// none, and absence is the honest shape — there is nothing to disclose. The standalone --lego=TYPE verb is
// never scoped: the caller named the type.
inline std::vector<std::vector<NodeId>> legoImplementorsOnSurface( const IngestResult& ing,
                                                                   const std::vector<std::vector<NodeId>>& implementors,
                                                                   const std::vector<NodeId>& surfaceIds )
{
    std::vector<char>            onSurface( ing.symbols.size(), 0 );
    HashSet<std::uint32_t>       surfaceFiles;
    for( NodeId s : surfaceIds )
    {
        if( s < onSurface.size() ) { onSurface[s] = 1;  surfaceFiles.insert( ing.symbols[s].fileId ); }
    }

    const auto isOnSurface = [ & ]( NodeId n ) { return n < onSurface.size() && ( onSurface[n] || surfaceFiles.find( ing.symbols[n].fileId ) != surfaceFiles.end() ); };

    std::vector<std::vector<NodeId>> scoped( implementors.size() );          // empty lists = "not an interface" to packLego
    for( NodeId id = 0; id < implementors.size(); ++id )
    {
        if( implementors[id].empty() )
        {
            continue;
        }
        bool isReached = isOnSurface( id );
        for( NodeId im : implementors[id] )
        {
            isReached = isReached || isOnSurface( im );
        }
        if( isReached )
        {
            scoped[id] = implementors[id];
        }
    }
    return scoped;
}

// §P3 follow-through, exposed by §P4's tier down-weight: <sigs> is budget-TRIMMED after the lego scope was
// computed from the cap-N lens surface, so a lego row could carry a p= the rendered sigs no longer shows —
// an identity the reader cannot tie back to the bundle's own surface (legobundlecheck rule 2; latent before
// §P4 because the fixture files that host most interfaces also used to dominate the sigs head). Narrow
// `legoScoped` to files literally present in the RENDERED sigs (its rows' ` p="…"`, compared in escaped
// form exactly as serialized — the same naive scan the gate applies, so the two always agree): an interface
// whose own file was trimmed is dropped (packLego's name-dedup then falls to the next-ranked same-named
// interface, if any survives), and an implementor row in a trimmed file leaves its list. Returns true when
// anything narrowed — the caller re-renders the lego block, a byte-SUBSET of what the sigs budget already
// accounted for, so the bundle can only shrink.
// R-E (2026-08-17 harvest) fix: `rootPrefix` MUST match what packSignatures() rendered `sigsRendered`'s own
// <f p=…> rows with (empty ⇒ ing.files[] unchanged, same convention every other pathRel uses) — this scan
// compares its OWN escaped ing.files[f] spelling against what it scraped out of sigsRendered's TEXT, and
// those two must be the SAME relativization or every comparison silently fails: before this parameter
// existed, sigsRendered's rows were already root-relative (packSignatures' own pathRel fix) while this
// function's `escaped` was still the raw absolute ing.files[f] — nothing ever matched, isRenderedFile()
// returned false for every file including ones that WERE rendered, and legoScoped narrowed to nothing on
// every --for run whose rendered sigs happened to hit this path at all. Caught by legobundlecheck.sh going
// red for the wrong reason (an empty lego, not a mis-narrowed one) rather than by a dedicated assertion —
// worth a gate of its own if this class recurs.
// forbudget-soft: the <sigs> rows a DEFAULT answer's sections are scoped by — the rows at the target cut, without the
// past_target= rows (the K highest ranks: the rows are a rank prefix), so <lego>/<compose> narrow as they did when the target
// was a ceiling and keep the shape they had (§1.3's section invariant: no section loses rows because the head was kept whole).
// Selected by the r= values the ladder recorded for the past-target rows (cut.pastTargetRanks), not by emission position nor
// by an r= threshold: the docs reorder (docs_after_code=) moves doc rows below the code rows AND renumbers them.
// A soft target scopes them the same way at ITS target cut (round C, reserve first: the rows the retired ceiling served).
// The whole block on an answer with nothing past its target. Only <d …>…</d> rows are kept (a file's
// notes ride its rows and are scanned for p= the same way).
inline std::string sigsRowsAtTarget( std::string_view sigsRendered, const SigsCutReport& cut )
{
    if( cut.pastTargetRanks.empty() || cut.pastTarget >= cut.shown )
    {
        return std::string( sigsRendered );
    }
    std::string kept;
    for( std::size_t at = sigsRendered.find( "<d " ); at != std::string_view::npos; at = sigsRendered.find( "<d ", at + 3 ) )
    {
        const std::size_t end = sigsRendered.find( "</d>", at );
        if( end == std::string_view::npos )
        {
            break;
        }
        const std::string_view text = sigsRendered.substr( at, end + 4 - at );
        const std::size_t      rAt  = text.find( " r=\"" );
        std::uint32_t          rank = 0;
        for( std::size_t i = rAt == std::string_view::npos ? text.size() : rAt + 4; i < text.size() && text[ i ] >= '0' && text[ i ] <= '9'; ++i )
        {
            rank = rank * 10 + std::uint32_t( text[ i ] - '0' );
        }
        if( !rw::sortutil::binarySearch( cut.pastTargetRanks.begin(), cut.pastTargetRanks.end(), rank ) )
        {
            kept.append( text );
        }
    }
    return kept;
}
inline bool narrowLegoToRenderedSigs( const IngestResult& ing, std::vector<std::vector<NodeId>>& legoScoped,
                                      std::string_view sigsRendered, std::string_view rootPrefix = {} )
{
    // P7 (terminality round A, lane R, 2026-09-05): the lens <sigs> is flat — every <d> row (and a file note's
    // <note p=>) carries its own ` p="…"`; there is no <f p=> wrapper to scan. Attribute values are entity-
    // escaped, so ` p="` can only open an attribute (and " amp=\"" does not match: it is preceded by 'm').
    HashMap<std::string, char> renderedFilePaths;
    for( std::size_t at = sigsRendered.find( " p=\"" ); at != std::string_view::npos; at = sigsRendered.find( " p=\"", at + 4 ) )
    {
        const std::size_t open  = at + 4;
        const std::size_t close = sigsRendered.find( '"', open );
        if( close == std::string_view::npos )
        {
            break; // torn attribute at end-of-buffer → stop scanning
        }
        renderedFilePaths.emplace( std::string( sigsRendered.substr( open, close - open ) ), char( 1 ) );
        at = close;
    }

    // per-file verdict memo: escape each candidate file once, not once per row
    std::vector<signed char> fileVerdict( ing.files.size(), -1 );        // -1 unknown, 0 trimmed, 1 rendered
    std::vector<char>        esc;
    const auto isRenderedFile = [ & ]( std::uint32_t f ) -> bool
    {
        if( f >= ing.files.size() )
        {
            return false;
        }
        if( fileVerdict[f] < 0 )
        {
            const std::string_view rel     = rootPrefix.empty() ? std::string_view( ing.files[f] ) : rw::sarif::rootRelativeUri( ing.files[f], rootPrefix );
            const std::string_view escaped = escapeXml( rel, esc );
            fileVerdict[f] = renderedFilePaths.find( std::string( escaped ) ) != renderedFilePaths.end() ? 1 : 0;
        }
        return fileVerdict[f] == 1;
    };

    bool narrowed = false;
    for( NodeId id = 0; id < legoScoped.size(); ++id )
    {
        if( legoScoped[id].empty() )
        {
            continue;
        }
        if( !isRenderedFile( ing.symbols[id].fileId ) ) { legoScoped[id].clear();  narrowed = true;  continue; }

        std::vector<NodeId> kept;
        kept.reserve( legoScoped[id].size() );
        for( NodeId im : legoScoped[id] )
        {
            if( im < ing.symbols.size() && isRenderedFile( ing.symbols[im].fileId ) )
            {
                kept.push_back( im );
            }
            else
            {
                narrowed = true;
            }
        }
        if( kept.size() != legoScoped[id].size() )
        {
            legoScoped[id] = std::move( kept ); // empty ⇒ packLego drops the iface
        }
    }
    return narrowed;
}

// lane lego-transitive: the TARGETED --lego answer also lists the DEEPER implementors — the types below a direct one
// (`class Default( SimpleFormatter )` under `BaseFormatter`), each with via= (the type it extends that put it in the
// closure) and depth= (hops below the interface; the direct rows are depth 1 and carry neither). The direct rows stay
// uncapped as before; the deeper rows are one page of at most kLegoClosureRowCap, a RUNAWAY guard: the measured
// closures of a library base class are 1-78 rows, while a framework root (a UI toolkit's node or widget class, 1.4-1.6 K
// classes below it) would print ~170-190 KB, so it pages. A cut discloses shown_transitive= + has_more="1" + a next= that replays
// the verb with --offset.
// --limit/--offset (MCP limit/offset) window these deeper rows; the direct rows repeat on every page.
inline constexpr std::size_t kLegoClosureRowCap = 200;

struct LegoClosurePage
{
    std::vector<ImplementorRow> deeper;               // every depth >= 2 row of the closure, in walk order
    PageWindow                  window{ 0, 0 };       // the slice of `deeper` this answer prints
    std::size_t                 otherBase = 0;        // fix 1: types left out — their clause names a DIFFERENT same-named type
    std::vector<NodeId>         unwalked;             // fix 2: direct rows the walk stops below (their own base unproven)
};

// fix 1: the closure is graph.h legoImplementorClosure — walked through PROVEN extends edges only, a name-only edge's row
// hedged (base_by="name") and not walked, a name collision's row left out and counted (transitive_other_base=).
inline LegoClosurePage legoClosurePage( const std::vector<std::vector<NodeId>>& implementors, const std::vector<std::vector<std::uint8_t>>& bound,
                                        NodeId iface, int pageLimit, int pageOffset )
{
    LegoClosurePage   page;
    const LegoClosure closure = legoImplementorClosure( implementors, bound, iface );
    page.otherBase            = closure.otherBase;
    page.unwalked             = closure.unwalked;
    for( const ImplementorRow& row : closure.rows )
    {
        if( row.depth >= 2 )
        {
            page.deeper.push_back( row );
        }
    }
    page.window = pageWindow( page.deeper.size(), effectiveRowCap( pageLimit, int( kLegoClosureRowCap ) ), pageOffset );
    ENSURES( page.window.begin <= page.window.end && page.window.end <= page.deeper.size() );
    return page;
}

// The <iface> attributes of that page. EMPTY when the closure has no deeper row, no left-out row and no unwalked direct
// row, so an answer without one is byte-identical to the direct-only answer. `selector` is the iface's own file:name, the
// same handle implementors_next= names, so the next page resolves the same definition whatever the reader typed.
// `unwalkedSelector` (fix 2) is the file:name of the FIRST direct row the walk stopped below: transitive_unwalked=N counts
// those rows (each also carries unwalked="1") and unwalked_next= is that first row's own --lego, which walks below it.
inline std::string legoClosureAttrs( const LegoClosurePage& page, std::string_view selector, std::string_view unwalkedSelector, int pageLimit )
{
    const std::size_t total = page.deeper.size();
    std::string       other = page.otherBase == 0 ? std::string() : " transitive_other_base=\"" + std::to_string( page.otherBase ) + "\"";
    if( !page.unwalked.empty() )
    {
        other += " transitive_unwalked=\"" + std::to_string( page.unwalked.size() ) + "\"";
        other += rw::nextAttrXml( nextFlag( "--lego=", unwalkedSelector ), "unwalked_next" );
    }
    if( total == 0 )
    {
        return other;
    }
    std::string       out   = " transitive=\"" + std::to_string( total ) + "\"" + other;
    const std::size_t shown = page.window.end - page.window.begin;
    if( shown < total )
    {
        out += " shown_transitive=\"" + std::to_string( shown ) + "\" transitive_capped=\"1\"";
    }
    if( page.window.begin > 0 )
    {
        out += " transitive_offset=\"" + std::to_string( page.window.begin ) + "\"";
    }
    if( page.window.end < total )
    {
        out += " has_more=\"1\"";
        out += rw::nextAttrXml( pagedNext( nextFlag( "--lego=", selector ), pageLimit, page.window.end ) );
    }
    return out;
}

// The TARGETED verb's own inputs to packLego, one parameter: the root's gauge + marker (M15) and the deeper-row page
// (lane lego-transitive). The ranked --for bundle passes `{}` — no gauge on its section, no page to window.
struct LegoTargetedArgs
{
    std::string_view graphCountFloorAttr;   // graphCountFloorAttrXml( g ) — the caller owns the graph
    int              pageLimit  = 0;        // --limit / MCP limit over the deeper implementor rows (0 = the default page)
    int              pageOffset = 0;        // --offset / MCP offset
    const std::vector<std::vector<std::uint8_t>>* implementorBound = nullptr;   // fix 1: Graph::implementorBound (null: nothing proven)
    std::span<const RubyMainMixinRow> mainMixins;   // lane ruby-pair: Graph::rubyMainMixins (sorted by base) — the main-object rows (withMainRows)
    std::span<const std::uint32_t> decidedOutside;   // lane fc2-lego-extparent: Graph::baseOutsideClauses — clauses implementors_floor must not count
    LegoTargetedArgs() = default;
    LegoTargetedArgs( std::string_view floorAttr, int limit = 0, int offset = 0, const std::vector<std::vector<std::uint8_t>>* bound = nullptr )
        : graphCountFloorAttr( floorAttr ), pageLimit( limit ), pageOffset( offset ), implementorBound( bound ) {}
    LegoTargetedArgs&& withMainRows( std::span<const RubyMainMixinRow> rows ) && noexcept
    {
        mainMixins = rows;
        return std::move( *this );
    }
    LegoTargetedArgs&& withDecidedOutside( std::span<const std::uint32_t> clauses ) && noexcept
    {
        decidedOutside = clauses;
        return std::move( *this );
    }
};

// lane ruby-pair: the main-object implementor rows of base `id` (LegoTargetedArgs::mainMixins), in (file, line) order.
inline std::span<const RubyMainMixinRow> legoMainRowsOf( std::span<const RubyMainMixinRow> rows, NodeId id ) noexcept
{
    const auto [ first, last ] = rw::sortutil::equalRange( rows, id, {}, &RubyMainMixinRow::base );
    return { first, last };
}

// The present-only legend clause of a main-object row (no `--` inside: it rides in an XML comment).
inline constexpr std::string_view kLegoMainRowClause =
    "<!-- impl t=\"object\" n=\"main\": Ruby's main object, the self of a file's top level, which that file's top-level include or extend of this module makes answer its methods; p= the directive's constant, one row per directive. Counted once in implementors= however many directives list it (there is one main object); no class is behind it, so no deeper row walks below it. -->";
inline const std::vector<std::vector<std::uint8_t>> kNoImplementorBound{};   // the empty bound map: every edge reads ByName

// One <impl> row. `line` (S2): the TARGETED answer puts the definition's line on p= (p="file:LINE", the --uses and
// --callers spelling) so the reader can open the class itself; the ranked bundle rows keep p="file". `deep` is the
// closure row of a depth >= 2 implementor (via= names the type it extends, depth= its hops), null for a direct one.
// `unwalked` (fix 2): a direct row the closure walk stopped below — its own extends clause is not proven — rides unwalked="1".
inline void writeLegoImplRow( XmlWriter& w, const IngestResult& ing, NodeId id, std::string_view relPath, bool withPaths, bool line,
                              const ImplementorRow* deep, bool unwalked, std::vector<char>& esc )
{
    const Symbol& im = ing.symbols[ id ];
    w.write( "<impl n=\"" );  w.write( escapeXml( im.name, esc ) );
    if( withPaths )
    {
        w.write( "\" p=\"" );  w.write( escapeXml( relPath, esc ) );
        if( line && im.line > 0 )
        {
            w.write( ":" );  w.write( std::to_string( im.line ) );
        }
    }
    if( deep != nullptr )
    {
        w.write( "\" via=\"" );  w.write( escapeXml( ing.symbols[ deep->via ].name, esc ) );
        w.write( "\" depth=\"" );  w.write( std::to_string( deep->depth ) );
        if( deep->byName )
        {
            w.write( "\" base_by=\"name" );   // fix 1: the extends clause names via= by spelling alone — hedged, not walked below
        }
    }
    if( unwalked )
    {
        w.write( "\" unwalked=\"1" );
    }
    w.write( "\"/>" );
}

// the Lego view: for the top relevant interfaces/base-classes (those with implementors), emit the
// concrete implementations — the socket → interchangeable bricks. Descriptive (no pattern labels);
// steers an agent to snap a new brick into the socket instead of reimplementing. Emitted in --for.
//
// Two modes, one schema (<lego><iface><m><impl>): the RANKED set (--for) caps interfaces at topN, impls
// at 16, and omits paths for brevity; the TARGETED variant (--lego=TYPE) passes focusId != kNoNode to emit
// exactly that ONE interface, uncapped impls, the full contract, and withPaths=true so p= file paths ride
// along on <iface>/<impl> (the agent can open them). Reuses the same writer + contract logic for both.
//
// §P3: the bundle embeddings pass withPaths=true as well — the bundle form of a verb must never carry less
// identity than its standalone form, and without p= this repo's two different `Circle`s render as one
// duplicated row. They also pass an implementors map pre-scoped to the task (legoImplementorsOnSurface).
//
// SUPER-LINEAR AUDIT ROW 15 — MEASURED COLD, 2026-11-29 (lane/quad-serialize-finds). The contract scan in the per-iface loop below
// (`for( const Symbol& m : ing.symbols )`, under isContractExtracted) walks the WHOLE corpus once per KEPT row, so its shape is
// keep x ing.symbols.size(). The audit named "a --lego with a large --top" as the driver; there is no such driver — topN is a LITERAL
// at every call site (1 for the targeted --lego=TYPE, 12 for the ranked --for bundle: verbs_for.h, mcpverbs.h), no flag reaches it,
// so the product is capped at 12 scans per packLego call. MEASURED on llvm-project (377,399 symbols; one answer makes 24 of these
// scans = 12 ifaces x the two renders a --for does, and the same 24 under the MCP `for` verb): one set of 24 costs 76.8e6
// instructions retired on the CLI and 78.7e6 under the MCP server, which is 0.38% of a warm CLI --for and 0.85% (0.76-0.92% over the
// sample envelope) of a warm MCP `for` with the index already resident — the tightest denominator there is. Under the 1% bar, so the
// scan is left alone rather than indexed. Should that cap ever rise, the fix is to bucket the Method symbols by fileId ONCE per call
// and walk this file's bucket only; buckets filled in ascending id keep the emit order the `++shown > maxMethods` cut depends on, so
// the answer stays byte-identical. This note lives here and not at the scan because the tangle kind reads Symbol::loc, which counts
// PHYSICAL lines: ten comment lines inside the body move this function's tangle score and gate qd-range.
inline void packLego( std::FILE* out, const IngestResult& ing, const std::vector<std::vector<NodeId>>& implementors,
                      const std::vector<float>& rank, int topN,
                      RedactCounts* redact,                       // §B0/W3-N1: REQUIRED — the <m> contract sigs are emitted text
                      const std::vector<char>* impure = nullptr,
                      NodeId focusId = kNoNode, bool withPaths = false,
                      std::string_view rootArg = {},    // R-E (2026-08-17): same single-root-only root
                                                        // argument serialize() takes — see its comment.
                      const LegoTargetedArgs& targeted = {},   // M15: the TARGETED root's gauge + marker; lane lego-transitive: its page
                                                        // (graphCountFloorAttrXml( g ) — the caller owns the graph);
                                                        // the ranked --for section passes nothing and keeps its shape
                      std::size_t* outPreCapCount = nullptr,    // L2 (round-1 lever B1): the STUB's total= — this
                                                        // function's OWN post-dedup ifaces.size(), before the topN
                                                        // cut below. Written whenever non-null (both modes), so the
                                                        // stub can never assert a count this function did not itself
                                                        // compute (no second, drifting tally — the notes_total
                                                        // precedent this repo already avoids: legoTotal at the JSON
                                                        // call site is a DIFFERENT, pre-dedup count, on purpose).
                      const std::vector<std::vector<NodeId>>* graphImplementors = nullptr )
                                                        // count-floor: RANKED mode only — the UNSCOPED graph map. The bundle's
                                                        // `implementors` is scoped and then narrowed to the rendered sigs' files
                                                        // (legoImplementorsOnSurface, narrowLegoToRenderedSigs), so its row count
                                                        // is what is LISTED, not how many there are: `<iface n="Router"
                                                        // implementors="1">` answered a tree with six. With this map the count is
                                                        // the targeted --lego=TYPE's own and a short list says so
                                                        // (shown_implementors= + implementors_next=). Null keeps the old shape.
{
    EXPECTS( graphImplementors == nullptr || focusId == kNoNode );   // the targeted verb's map IS the graph's
    EXPECTS( focusId != kNoNode || ( targeted.pageLimit == 0 && targeted.pageOffset == 0 ) );   // the ranked bundle has no page to window
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto         pathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };
    std::vector<NodeId> ifaces;
    if( focusId != kNoNode )
    {
        // targeted: ALWAYS emit the requested interface, even with ZERO implementors (D8 fix). The caller
        // already resolved a real symbol (resolveFocus succeeded) — a bare `<lego></lego>` here is
        // indistinguishable from the "type not found" case, so emit the contract with implementors="0"
        // instead of silently nothing. The RANKED (--for) path below keeps the has-implementors gate: it
        // exists to select which interfaces are worth surfacing, not to detect "not found".
        ifaces.push_back( focusId );
    }
    else
    {
        for( NodeId i = 0; i < ing.symbols.size(); ++i )
        {
            if( i < implementors.size() && !implementors[i].empty() )
            {
                ifaces.push_back( i );
            }
        }
    }
    if( ifaces.empty() )
    {
        if( outPreCapCount != nullptr ) { *outPreCapCount = 0; }
        return;
    }

    sortutil::radixSortByScoreDescId( ifaces, rank );

    // dedup same-named interfaces (fwd-decl + definition collisions), keeping the highest-ranked. In the
    // targeted (focusId) path there is exactly one entry, so the dedup is a no-op that keeps it.
    HashMap<std::string, char> seenName;
    std::vector<NodeId>        uniq;
    for( NodeId id : ifaces )
    {
        if( seenName.emplace( ing.symbols[id].name, char( 1 ) ).second )
        {
            uniq.push_back( id );
        }
    }
    ifaces.swap( uniq );
    if( outPreCapCount != nullptr ) { *outPreCapCount = ifaces.size(); }   // L2: post-dedup, PRE-topN — the stub's total=

    const std::size_t keep = std::min<std::size_t>( topN > 0 ? std::size_t( topN ) : ifaces.size(), ifaces.size() );
    // count-floor (countfloor.h implementorFloors): an extends/implements clause spelled like a kept interface that the graph
    // bound to no definition of that name — implementors= cannot count it. Both modes: absent unless such a clause exists.
    const std::vector<std::vector<NodeId>>& countMap = graphImplementors != nullptr ? *graphImplementors : implementors;
    const std::vector<char> implFloor = implementorFloors( ing, countMap, std::span<const NodeId>( ifaces.data(), keep ), targeted.decidedOutside );

    XmlWriter         w( out );
    std::vector<char> esc;
    std::string       src;
    std::uint32_t     loadedFile = 0xFFFFFFFFu;
    // H5 (capture-audit 2026-09-04): implementors= is read off the name-based extends/implements edges — a
    // floor. The marker rides on the TARGETED verb root (--lego=TYPE and its MCP twin); the --for bundle's
    // ranked <lego> section is described by the bundle's own legend and keeps its byte shape.
    w.write( "<lego" );
    if( focusId != kNoNode ) { w.write( targeted.graphCountFloorAttr ); }   // graphCountFloorAttrXml( g ): gauge + kGraphCountFloorAttrXml
    w.write( ">" );
    for( std::size_t k = 0; k < keep; ++k )
    {
        const NodeId  id   = ifaces[k];
        const Symbol& isym = ing.symbols[id];

        const bool  isContractExtracted = legoMethodContractSound( isym );
        const char* caveatAttr          = legoContractCaveat( isContractExtracted, focusId != kNoNode );   // §A9.4
        // H6/F2 (capture-audit 2026-09-04): the TARGETED form resolves a bare name through resolveFocus,
        // which then picked the LOWEST-ID definition. `--lego=size` (6 definitions in 4 files) therefore answered
        // implementors="0" about ONE of them with nothing on the row to say a pick had happened, so a
        // genuine "this interface has no implementors" and a wrong-definition zero rendered identically.
        // defs= is that fact on the row — the same disclosure --owners and --layout already carry for the
        // same resolver, and the branch the family gate (singledefcheck.sh) accepts in place of a refusal.
        // Ranked mode (--for) has no selector to be ambiguous ABOUT, so it stays byte-identical.
        const std::vector<NodeId>& impls = implementors[id];
        const std::size_t          cap   = ( focusId != kNoNode ) ? impls.size()               // targeted: uncapped
                                                                  : ( impls.size() < 16 ? impls.size() : 16 );
        const std::size_t          implementorTotal = id < countMap.size() ? std::max( countMap[id].size(), impls.size() ) : impls.size();
        std::string hdr;
        const std::span<const RubyMainMixinRow> mainRows = focusId != kNoNode ? legoMainRowsOf( targeted.mainMixins, id ) : std::span<const RubyMainMixinRow> {};
        const LegoClosurePage deep = focusId != kNoNode ? legoClosurePage( implementors, targeted.implementorBound != nullptr ? *targeted.implementorBound : kNoImplementorBound, id, targeted.pageLimit, targeted.pageOffset ) : LegoClosurePage{};
        if( focusId != kNoNode )
        {
            // lane lego-unread-for-lang: the count attributes are one decision, taken in legoTargetedImplementorsAttrs —
            // a language whose implementor relation is not read at all prints NO count, because a zero there would be a
            // claim about evidence that was never looked at.
            hdr = "\" defs=\"" + std::to_string( definitionCountOfName( ing, id ) ) + "\""
                + legoTargetedImplementorsAttrs( isym.lang, impls.size() + ( mainRows.empty() ? 0u : 1u ) )
                + legoClosureAttrs( deep, std::string( pathRel( isym.fileId ) ) + ":" + isym.name,
                                    deep.unwalked.empty() ? std::string() : std::string( pathRel( ing.symbols[ deep.unwalked.front() ].fileId ) ) + ":" + ing.symbols[ deep.unwalked.front() ].name,
                                    targeted.pageLimit );
        }
        else
        {
            hdr = "\" implementors=\"" + std::to_string( implementorTotal ) + "\"";
            if( cap < implementorTotal )
            {
                // a cut, not a floor: the rest exist and the named verb lists every one of them
                const std::string selector = std::string( pathRel( isym.fileId ) ) + ":" + isym.name;
                hdr += " shown_implementors=\"" + std::to_string( cap ) + "\" implementors_capped=\"1\"";
                hdr += rw::nextAttrXml( nextFlag( "--lego=", selector ), "implementors_next" );
            }
        }
        if( implFloor[k] )
        {
            hdr += " implementors_floor=\"1\"";
            hdr += rw::nextAttrXml( nextFlag( "--uses=", isym.name ), "floor_next" );
        }
        // Load the file and compute the member list BEFORE writing <iface> so unread_elems can ride on it.
        std::vector<const Symbol*> contractMembers;
        if( isContractExtracted )
        {
            if( isym.fileId != loadedFile )
            {
                src.clear();  loadedFile = isym.fileId;
                std::FILE* in = std::fopen( diskPath( ing, isym.fileId ).c_str(), "rb" );
                if( in )
                {
                    char buf[4096];
                    std::size_t n;
                    while( ( n = std::fread( buf, 1, sizeof( buf ), in ) ) > 0 )
                    {
                        src.append( buf, n );
                    }
                    std::fclose( in );
                }
            }
            contractMembers = legoContractMembers( ing, isym, src );
            // a Go interface (InterfacesOnly) only: C++/ObjC access labels and `= 0` tails are not elements <m> leaves out.
            // NAMED target only, as caveat= is: the ranked (--for) taste stays byte-identical (#947 CodeRabbit).
            const int unread = focusId != kNoNode && langFacts( isym.lang ).legoContract == LegoContract::InterfacesOnly
                                   ? legoUnreadElems( src, isym, contractMembers )
                                   : 0;
            if( unread > 0 )
            {
                hdr += " unread_elems=\"" + std::to_string( unread ) + "\"";
            }
        }
        hdr += ">";
        w.write( "<iface n=\"" );  w.write( escapeXml( isym.name, esc ) );
        if( withPaths ) { w.write( "\" p=\"" );  w.write( escapeXml( pathRel( isym.fileId ), esc ) ); }
        w.write( caveatAttr );
        w.write( hdr );

        // contract: the interface's own method signatures (what a brick must implement) — only where the
        // language captures them soundly (see legoMethodContractSound). Read the iface's file once; emit
        // up to a few method sigs whose span sits inside the class span (or ALL of them for --lego=TYPE).
        if( isContractExtracted )
        {
            const int maxMethods = ( focusId != kNoNode ) ? 64 : 6;   // targeted verb = full contract; --for = a taste
            int shown = 0;
            for( const Symbol* member : contractMembers )
            {
                const Symbol& m = *member;
                if( ++shown > maxMethods ) { w.write( "<!-- +more methods -->" ); break; }
                const std::string sig = legoMemberSig( src, isym, m, redact );
                if( !sig.empty() )
                {
                    const bool mp = pureFromSig( sig, m.lang ) && !( impure && m.id < impure->size() && (*impure)[m.id] );
                    w.write( mp ? "<m pure=\"1\">" : "<m>" );  w.write( escapeXml( sig, esc ) );  w.write( "</m>" );
                }
            }
        }

        std::size_t nextUnwalked = 0;   // deep.unwalked is a subsequence of impls (the walk lists the direct rows in map order)
        for( std::size_t j = 0; j < cap; ++j )
        {
            const bool unwalked = nextUnwalked < deep.unwalked.size() && deep.unwalked[ nextUnwalked ] == impls[j];
            nextUnwalked += unwalked ? 1u : 0u;
            writeLegoImplRow( w, ing, impls[j], pathRel( ing.symbols[ impls[j] ].fileId ), withPaths, focusId != kNoNode, nullptr, unwalked, esc );
        }
        ENSURES( focusId == kNoNode || nextUnwalked == deep.unwalked.size() );   // targeted: every unwalked row was marked
        if( impls.size() > cap )
        {
            w.write( "<!-- +more -->" );
        }
        // train 28 (ruby-pair review): one row per directive (each p= a site), but ONE implementor — every top-level directive
        // mixes into the same main object, so implementors= above counts it once however many rows list it
        for( const RubyMainMixinRow& m : mainRows )   // targeted only (empty otherwise): after the class rows, before the deeper ones
        {
            w.write( "<impl t=\"object\" n=\"main\" p=\"" );  w.write( escapeXml( pathRel( m.fileId ), esc ) );
            w.write( ":" );  w.write( std::to_string( m.line ) );  w.write( "\"/>" );
        }
        if( !mainRows.empty() )
        {
            w.write( kLegoMainRowClause );
        }
        for( std::size_t j = deep.window.begin; j < deep.window.end; ++j )   // empty unless TARGETED with a deeper row
        {
            writeLegoImplRow( w, ing, deep.deeper[j].id, pathRel( ing.symbols[ deep.deeper[j].id ].fileId ), withPaths, true, &deep.deeper[j], false, esc );
        }
        w.write( "</iface>" );
    }
    w.write( "</lego>" );
    w.flush();
}

// --deps: the file→file physical dependency view. Files ranked by include count (heaviest first =
// the "pulls in 100 headers to do something simple" detector); each lists its #include/import
// targets. Descriptive — names the number so the agent can choose a lighter path.
// --report / --deps godfiles: the layer=test group. A file joins it only when its built-in layer is "test" (a
// directory name: test/, tests/, bench/) AND every file that depends on it is a test path (isTestPath) — both
// by path, nothing is parsed. A production file under test/ (src/*.cpp includes ../test/lib/hooks.h) therefore
// stays ranked. `adj` is the same file→file graph the afferent counts come from; the result is indexed by file id.
inline std::vector<std::uint8_t> testLayerGroup( const IngestResult& ing, const rw::FileAdjacency& adj )
{
    const std::uint32_t       F = std::uint32_t( ing.files.size() );
    std::vector<std::uint8_t> prodDependent( F, 0 );
    for( std::uint32_t a = 0; a < std::uint32_t( adj.size() ) && a < F; ++a )
    {
        if( isTestPath( rootRelPath( ing, a ) ) )
        {
            continue;
        }
        for( std::uint32_t b : adj[a] )
        {
            if( b < F )
            {
                prodDependent[b] = 1;
            }
        }
    }
    std::vector<std::uint8_t> group( F, 0 );
    for( std::uint32_t f = 0; f < F; ++f )
    {
        group[f] = !prodDependent[f] && std::string_view( builtinLayer( rootRelPath( ing, f ) ) ) == "test";
    }
    ENSURES( group.size() == ing.files.size(), "indexed by file id" );
    return group;
}

// --deps godfiles row layer=: the built-in arch layer from a dir name, except that "test" is spelled only for a
// file in the testLayerGroup (every dependent a test path); a test-dir file with a production dependent has none.
inline const char* godfileLayer( const IngestResult& ing, std::uint32_t f, const std::vector<std::uint8_t>& testGroup ) noexcept
{
    const char* fl = builtinLayer( rootRelPath( ing, f ) );
    return std::string_view( fl ) == "test" && !( f < testGroup.size() && testGroup[f] ) ? "" : fl;
}

// --deps <godfiles>: the most depended-on files (afferent > 0), most first with a path tie-break, at most 12;
// `total` receives how many files have any dependent (the listing's total=).
inline std::vector<std::uint32_t> depsGodfileRows( const IngestResult& ing, const std::vector<std::uint32_t>& afferent, std::size_t& total )
{
    std::vector<std::uint32_t> byAff;
    for( std::uint32_t f = 0; f < std::uint32_t( ing.files.size() ); ++f )
    {
        if( f < afferent.size() && afferent[f] > 0 )
        {
            byAff.push_back( f );
        }
    }
    std::sort( byAff.begin(), byAff.end(), [ & ]( std::uint32_t a, std::uint32_t b )
               { return afferent[a] != afferent[b] ? afferent[a] > afferent[b] : ing.files[a] < ing.files[b]; } );
    total = byAff.size();
    byAff.resize( std::min<std::size_t>( byAff.size(), 12 ) );
    return byAff;
}

// RUST-MOD-DECL (graph.h ContainmentCut): --deps' cycle list with the graph it and `transitive` were measured on (nullptr:
// packDeps' own `adj`) and how many containment pairs that graph leaves out (<health containment_edges=>, absent at 0).
// The list arrives sorted largest first (graph.h sortCyclesLargestFirst), so the 20-row cap keeps the largest.
struct DepsCycleView
{
    const std::vector<std::vector<std::uint32_t>>& cycles;
    const rw::FileAdjacency*                       adj              = nullptr;
    std::uint64_t                                  containmentEdges = 0;
};

inline void packDeps( std::FILE* out, const IngestResult& ing, int topN,
                      const DepsCycleView& cycleView,
                      const std::vector<std::uint32_t>& transitive, const std::vector<std::uint32_t>& afferent,
                      const rw::FileAdjacency& adj,
                      std::uint64_t ccd, double acd, double nccd,
                      // parser version 83: the lazy pairs the load-time structure leaves out — per file (a row's
                      // lazy_edges=, written only when > 0) and in total (<health lazy_edges=>, same rule). See
                      // graph.h::resolveStructuralIncludeAdj for the cut and test/rubyrecvcheck.sh §5 for the rule.
                      const std::vector<std::uint32_t>& lazyEdgesByFile, std::uint64_t lazyEdges,
                      // T2: pagination of the per-file dependency LIST (the high-cardinality tail). limit<=0 =
                      // unbounded (the historic topN cap still applies); >0 overrides topN. offset skips the first
                      // M files of the sorted order. The health/godfiles/stabledeps/cycles PREAMBLE is unpaginated
                      // (it's a small fixed summary). Default args keep every existing caller byte-identical.
                      int pageLimit = 0, int pageOffset = 0,
                      std::string_view rootArg = {},    // R-E (2026-08-17): same single-root-only root
                                                        // argument serialize() takes — see its comment.
                      // #220: in-repo TS/JS imports that drew no edge, edges only to a .d.ts, unread tsconfig bases
                      // (graph.h StructuralIncludeAdj). unresolved or unread > 0 ⇒ the root carries its attribute and
                      // graph_partial="1", and the legend defines them (graphlegend.h tsImportRootAttrXml); all 0 ⇒
                      // byte-identical.
                      const rw::TsImportRootCounts& tsImports = {} )
{
    const std::size_t F = ing.files.size();
    const std::vector<std::vector<std::uint32_t>>& cycles           = cycleView.cycles;
    const rw::FileAdjacency&                       cutAdj           = cycleView.adj != nullptr ? *cycleView.adj : adj;
    const std::uint64_t                            containmentEdges = cycleView.containmentEdges;
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto         pathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };
    // §P9.4: dep_files= denominator (see graph.h::restrictDependencyHealth) — derived from `ing` and the graph; arch-honest: a
    // no-edge file nothing touches is left out of it (lintrules.h dependencyMeasure), and masked_files= says how many.
    const rw::DependencyMeasure measure  = rw::dependencyMeasure( ing, adj );
    const std::size_t           depFiles = measure.depFiles;
    std::vector<std::vector<std::uint32_t>> byFile( F );   // file → indices into ing.includes
    for( std::uint32_t i = 0; i < ing.includes.size(); ++i )
    {
        if( ing.includes[i].fileId < F )
        {
            byFile[ing.includes[i].fileId].push_back( i );
        }
    }

    std::vector<std::uint32_t> order;
    for( std::uint32_t f = 0; f < F; ++f )
    {
        if( !byFile[f].empty() )
        {
            order.push_back( f );
        }
    }
    const auto trans = [ & ]( std::uint32_t f ) { return f < transitive.size() ? transitive[f] : std::uint32_t( byFile[f].size() ); };
    std::sort( order.begin(), order.end(), [ & ]( std::uint32_t a, std::uint32_t b )   // heaviest TRANSITIVE cone first
    { return trans( a ) != trans( b ) ? trans( a ) > trans( b ) : a < b; } );
    // T2 + §P8 G1: window the sorted per-file list. --limit overrides the historic topN cap; --offset skips
    // files; both default to the pre-T2 behavior (offset 0, cap = topN). This block used to hand-roll its own
    // ` offset= limit=` pair — the SECOND paging vocabulary main.cpp's pageAttr() also spoke, and the reason
    // a loop over --deps could cut rows correctly and still never terminate (no total=, no has_more=). It
    // uses pageview's window + disclosure now, like every other paging verb.
    const int         depLimit = rw::effectiveRowCap( pageLimit, topN > 0 ? topN : int( order.size() ) );
    const rw::PageWindow depPage = rw::pageWindow( order.size(), depLimit, pageOffset );
    const std::size_t begin    = depPage.begin;
    const std::size_t end      = depPage.end;

    XmlWriter         w( out );
    std::vector<char> esc;
    // §A10.11: three files=-family counts, one legend (the DEPTH-collision --owners already discloses for
    // its own files=, same idea here across an element and its child instead of a fold).
    w.write( "<!-- ripwire deps: file-to-file #include/import view, heaviest transitive cone first. files= (root) = files with "
             "at least one dependency edge (this listing's own denominator); health files= = the whole indexed corpus; "
             "health dep_files= = the dependency-CAPABLE subset of it (the ccd/acd/nccd denominator), and health dep_langs= "
             "names EXACTLY which languages that subset counts — a dep_files=/ccd/acd/nccd number recorded against an "
             "older build is comparable only when dep_langs= matches, and sh, rb, lua and ex joined the set at parser "
             "version 81. a per-file target row (inc t=) with no edge behind it is a directive that did not resolve to an indexed file "
             "(external package, or a specifier this tool declines to guess at, e.g. a shell path built from a variable) "
             "— it is shown, never silently dropped. a LAZY edge — a pair every one of whose directives is written inside a "
             "closure (a Ruby method/lambda/block, a TS/JS function body) or is a Ruby autoload or rescue class — is a USE, not a load-time "
             "dependency: it is in the impact verb's importer tier (lazy=1) and in this row's inc t= list, and it is NOT in "
             "afferent=/instab=/transitive=/godfiles/stabledeps/cycles/ccd/acd/nccd/shape=; health lazy_edges= counts the "
             "pairs left out and a row's lazy_edges= its own — both absent when 0. " );
    // present-only: the layer= reading rides exactly when a shown godfiles row carries layer=
    std::size_t                      godTotal   = 0;
    const std::vector<std::uint32_t> godRows    = depsGodfileRows( ing, afferent, godTotal );
    const std::vector<std::uint8_t>  testGroup  = testLayerGroup( ing, adj );
    const bool                       godLayered = std::any_of( godRows.begin(), godRows.end(),
                                                               [ & ]( std::uint32_t f ) { return *godfileLayer( ing, f, testGroup ) != '\0'; } );
    if( godLayered )
    {
        w.write( "a godfiles row's layer= is its built-in arch layer from a dir name (absent if none); layer=test only for a file under a test directory whose dependents are all test paths, by path. " );
    }
    w.write( rw::depsImportsUnresolvedLegend( tsImports.unresolved > 0 ) );   // #220: exactly when the root carries the pair
    w.write( rw::depsTsImportExtrasLegend( tsImports.dts, tsImports.unread ) );
    w.write( rw::prunedPackagesLegend( ing.crawlSkips.prunedPackages > 0, /*leadingSpace=*/ false ) );   // #478 gap 3: exactly when the block below is printed
    // arch-honest: files in a language with no file edges (lintrules.h noFileEdgeFiles); every attribute below is absent at files == 0
    const rw::NoFileEdgeFiles noEdge       = rw::noFileEdgeFiles( ing );
    const bool                healthUnknown = rw::systemNumbersUnknown( noEdge, measure );   // no measured edge left: every cone is one file, nothing behind ccd/nccd/shape but the missing data
    w.write( rw::depsNoFileEdgesLegend( noEdge.files != 0 ) );
    w.write( rw::depsMaskedFilesLegend( measure.masked != 0 ) );
    // #479 item 2: at most kCycleMemberCap member rows per shown <cycle>; the legend defines members_capped= exactly when
    // a shown cycle's member list is cut (the row loop below uses these same two numbers).
    constexpr std::size_t kCycleMemberCap = 12;
    static_assert( kCycleMemberCap == 12, "the members_capped= legend texts here and in compactlegend.h say 12: change them with the cap" );
    const std::size_t     cyclesShown     = std::min( cycles.size(), std::max<std::size_t>( 20, pageLimit > 0 ? std::size_t( pageLimit ) : 0 ) );
    if( std::any_of( cycles.begin(), cycles.begin() + std::ptrdiff_t( cyclesShown ),
                     []( const std::vector<std::uint32_t>& members ) { return members.size() > kCycleMemberCap; } ) )
    {
        w.write( "cycle members_capped=1: the cycle has more files than the 12 f rows listed (the first in SCC order, not a "
                 "ranking); size= is the whole count. " );
    }
    if( containmentEdges > 0 )   // RUST-MOD-DECL: exactly when <health containment_edges=> is printed
    {
        w.write( "health containment_edges=N: Rust `mod x;` parent-to-child pairs whose only directive is the declaration (a parent "
                 "that also uses or calls its child keeps the edge, and a cycle through it stays), left out of "
                 "transitive=/cycles/ccd/acd/nccd/shape= as containment and kept in afferent=/instab=/godfiles/stabledeps. " );
    }
    w.write( "raise the default cap with limit=N (offset=M pages; a cut listing carries total=/has_more=/next_offset= so a paging loop can continue from it). -->" );

    // discloseCap=TRUE, and this is the one un-paginated byte-shape change here: --deps caps the listing at
    // --pack-top-n (default 40) while files= counted every file with an include — 40 rows under files="179"
    // with nothing saying so is bug 2 verbatim (src/pageview.h, THE TRUNCATION VOCABULARY, rules 1-3). The
    // paging half still appears only when --limit/--offset is active.
    {
        char db[ 64 + rw::kPageDisclosureCap ], pd[ rw::kPageDisclosureCap ];
        rw::formatTo( db, sizeof( db ), "<deps files=\"{}\"{}", order.size(),
                       rw::pageDisclosure( pd, sizeof( pd ), end - begin, order.size(), end, pageLimit, pageOffset, true ) );
        w.write( db );
        // R-E: root= is unbounded (a deep absolute path), so it is NOT folded into the fixed `db` buffer above
        // (the V1-1 truncation class main.cpp's own history warns about) — written separately.
        if( !rootArg.empty() ) { w.write( " root=\"" );  w.write( escapeXml( rootArg, esc ) );  w.write( "\"" ); }
        w.write( rw::tsImportRootAttrXml( tsImports.unresolved, tsImports.dts, tsImports.unread ) );   // #220: absent at 0; partial, not a floor — see graphlegend.h
        w.write( rw::noFileEdgesRootAttrXml( rw::noFileEdgeLangTags( noEdge.langs ), noEdge.files, tsImports.unresolved > 0 || tsImports.unread > 0 ) );
        w.write( ">" );
    }
    w.write( buildPrunedPackagesBlock( ing.crawlSkips, rootArg ) );   // #478 gap 3: absent when no real package was pruned

    // whole-codebase dependency health (Lakos): NCCD<1 horizontal/flat/good, >=1 vertical; tangled from the cycles, not
    // NCCD (DEPS-SHAPE-HONEST, rw::depsShape).
    // §P9.4: files=corpus size, dep_files=the ccd/acd/nccd/shape denominator (dependency-capable only).
    //
    // dep_langs= (kParserVer 81) is the DENOMINATOR'S OWN DISCLOSURE, and the reason it exists is that
    // this line's numbers moved on the day four languages joined the capable set. `dep_files="750"` is
    // not a comparable quantity across builds unless the set behind it is stated, and until now it was
    // stated only in a source comment. It is derived from dependencyDialect() + langTag() in one loop
    // (lintrules.h::dependencyCapableLangTags), so it cannot drift from the predicate it describes, and
    // it is the SAME predicate --arch's propagation_cost N and --cochange's dep_capable= are built on.
    const std::string depLangs = rw::dependencyCapableLangTags();
    const std::size_t cyclicFiles = rw::filesInCycles( cycles, measure.mask );
    char hb[ 176 ];
    if( healthUnknown )
    {
        rw::formatTo( hb, sizeof( hb ), "<health files=\"{}\" dep_files=\"{}\"", ing.files.size(), depFiles );
    }
    else
    {
        rw::formatTo( hb, sizeof( hb ), "<health files=\"{}\" dep_files=\"{}\" ccd=\"{}\" acd=\"{:.1f}\" nccd=\"{:.2f}\" shape=\"{}\"",
                       ing.files.size(), depFiles, static_cast<unsigned long long>( ccd ), acd, nccd, rw::depsShape( nccd, cyclicFiles, depFiles ) );
    }
    w.write( hb );
    if( !healthUnknown )
    {
        w.write( rw::countAttrXmlOrEmpty( "cyclic_files", cyclicFiles ) );   // DEPS-SHAPE-HONEST: the number behind tangled; absent at 0
    }
    w.write( rw::countAttrXmlOrEmpty( "masked_files", measure.masked ) );   // arch-honest: absent at 0, so a tree without a no-edge file is byte-identical
    if( lazyEdges > 0 )   // absent exactly when nothing was left out — never a hidden 0, and byte-identical for every corpus without a lazy directive
    {
        char lb[ 40 ];  rw::formatTo( lb, sizeof( lb ), " lazy_edges=\"{}\"", static_cast<unsigned long long>( lazyEdges ) );
        w.write( lb );
    }
    w.write( rw::countAttrXmlOrEmpty( "containment_edges", std::size_t( containmentEdges ) ) );   // RUST-MOD-DECL: absent at 0
    w.write( " dep_langs=\"" );  w.write( escapeXml( depLangs, esc ) );  w.write( "\"/>" );

    // most depended-ON (afferent coupling Ca) = highest blast radius: changing these recompiles the most.
    // The complement of the transitive-cone ranking below (efferent, "pulls in 100 headers").
    {
        const std::size_t capG = godRows.size();
        if( capG )
        {
            // §P9 N6: this listing used to emit exactly 12 rows with no total/cap disclosure while
            // --report's own god-files section (main.cpp) says "showing N of M" for the SAME population —
            // src/pageview.h, THE TRUNCATION VOCABULARY, rules 1-3, applied here too.
            char gfb[ 64 ];
            rw::formatTo( gfb, sizeof( gfb ), "<godfiles total=\"{}\" shown=\"{}\" capped=\"{}\">",
                           godTotal, capG, capG < godTotal ? 1 : 0 );
            w.write( gfb );   // ranked by afferent = # files that #include this one
            for( std::size_t i = 0; i < capG; ++i )
            {
                char gb[ 48 ];  rw::formatTo( gb, sizeof( gb ), "\" afferent=\"{}\"", afferent[ godRows[i] ] );
                w.write( "<f p=\"" );  w.write( escapeXml( pathRel( godRows[i] ), esc ) );  w.write( gb );
                // the built-in layer (P3), present-only and AFTER afferent= so the row's existing prefix is unchanged:
                // layer=test only for a file in testLayerGroup (every dependent a test path, by path)
                if( const char* fl = godfileLayer( ing, godRows[i], testGroup ); *fl ) { w.write( " layer=\"" );  w.write( fl );  w.write( "\"" ); }
                w.write( "/>" );
            }
            w.write( "</godfiles>" );
        }
    }

    // Stable-Dependencies Principle (Martin): instability I = Ce/(Ca+Ce) must only DECREASE along an edge.
    // Ce = efferent (# files this one includes), Ca = afferent. An edge f→g with I(f) < I(g) means you
    // depend on something MORE volatile than yourself — flag the worst (ranked by the instability gap).
    {
        const auto instab = [ & ]( std::uint32_t f ) -> double
        {
            const double ce = f < adj.size() ? double( adj[f].size() ) : 0.0;
            const double ca = f < afferent.size() ? double( afferent[f] ) : 0.0;
            return ( ca + ce ) > 0.0 ? ce / ( ca + ce ) : 0.0;
        };
        struct SV { std::uint32_t from, to; double gap; };
        std::vector<SV> sv;
        for( std::uint32_t f = 0; f < adj.size(); ++f )
        {
            for( std::uint32_t g : adj[f] )
            {
                if( const double gap = instab( g ) - instab( f ); gap > 0.05 )
                {
                    sv.push_back( { f, g, gap } );
                }
            }
        }
        std::sort( sv.begin(), sv.end(), [ & ]( const SV& a, const SV& b )
                   { return a.gap != b.gap ? a.gap > b.gap
                            : ( ing.files[a.from] != ing.files[b.from] ? ing.files[a.from] < ing.files[b.from] : ing.files[a.to] < ing.files[b.to] ); } );
        const std::size_t capS = sv.size() < 12 ? sv.size() : 12;
        if( capS )
        {
            char sh[ 56 ];  rw::formatTo( sh, sizeof( sh ), "<stabledeps violations=\"{}\">", sv.size() );
            w.write( sh );
            for( std::size_t i = 0; i < capS; ++i )
            {
                char vb[ 32 ];  rw::formatTo( vb, sizeof( vb ), "\" gap=\"{:.2f}\"/>", sv[i].gap );
                w.write( "<v from=\"" );  w.write( escapeXml( pathRel( sv[i].from ), esc ) );
                w.write( "\" to=\"" );    w.write( escapeXml( pathRel( sv[i].to ), esc ) );  w.write( vb );
            }
            w.write( "</stabledeps>" );
        }
    }

    if( !cycles.empty() )   // Lakos's cardinal sin: cyclic physical dependencies (must build/test as one unit)
    {
        // S1: the 20 largest (the list is sorted largest first); --limit above 20 lists more, as the legend's limit=N says
        const std::size_t capC = cyclesShown;
        if( capC < cycles.size() )   // DEPS-SHAPE-HONEST: a cut list says so (pageview.h rules 1-3); an uncut one is unchanged
        {
            w.write( "<cycles total=\"" + std::to_string( cycles.size() ) + "\" shown=\"" + std::to_string( capC ) + "\" capped=\"1\">" );
        }
        else
        {
            w.write( "<cycles>" );
        }
        for( std::size_t c = 0; c < capC; ++c )
        {
            char cb[ 56 ];   // cost = k² = this cycle's contribution to CCD (Lakos: a k-cycle costs k²)
            rw::formatTo( cb, sizeof( cb ), "<cycle size=\"{}\" cost=\"{}\"", cycles[c].size(), cycles[c].size() * cycles[c].size() );
            w.write( cb );

            // weakest-link cut suggestion: among the cycle's INTERNAL edges (both endpoints members of
            // this SCC), pick the one with the fewest crossings — weight = how many times src includes
            // dst (adj is un-deduped: a repeated #include pushes a duplicate entry, so occurrence count
            // is an honest, already-available proxy for "how load-bearing is this one dependency"). Any
            // single edge removed breaks a strongly-connected component's cyclicality along that walk, so
            // the min-weight edge is the cheapest cut. Ties broken lexicographically by (srcPath,dstPath)
            // for determinism (adj traversal order is file-id order, not necessarily path order).
            {
                HashMap<std::uint64_t, std::uint32_t> weight;                 // (srcIdx<<32|dstIdx) → occurrence count
                std::vector<std::uint32_t>            memberOf( cycles[c].begin(), cycles[c].end() );
                std::sort( memberOf.begin(), memberOf.end() );
                const auto isMember = [ & ]( std::uint32_t f )
                { return rw::sortutil::binarySearch( memberOf.begin(), memberOf.end(), f ); };
                for( std::uint32_t src : cycles[c] )
                {
                    if( src >= cutAdj.size() )
                    {
                        continue;
                    }
                    for( std::uint32_t dst : cutAdj[src] )   // the graph the cycle was found in: a containment pair is never the cut
                    {
                        if( dst != src && isMember( dst ) )
                        {
                            ++weight[ ( std::uint64_t( src ) << 32 ) | dst ];
                        }
                    }
                }
                bool haveCut = false;  std::uint32_t bestSrc = 0, bestDst = 0, bestW = 0;
                for( const auto& [ key, w_ ] : weight )
                {
                    const std::uint32_t s = std::uint32_t( key >> 32 ), d = std::uint32_t( key );
                    const bool better = !haveCut || w_ < bestW
                        || ( w_ == bestW && ( ing.files[s] != ing.files[bestSrc] ? ing.files[s] < ing.files[bestSrc]
                                                                                  : ing.files[d] < ing.files[bestDst] ) );
                    if( better ) { haveCut = true;  bestSrc = s;  bestDst = d;  bestW = w_; }
                }
                if( haveCut )   // degrade path: an SCC always has >=1 internal edge, but never assert it — just skip the attr
                {
                    w.write( " cut=\"" );  w.write( escapeXml( pathRel( bestSrc ), esc ) );
                    w.write( " -&gt; " );  w.write( escapeXml( pathRel( bestDst ), esc ) );
                    // §B14 — was `char rb[24]`, correct by EXACTLY one byte (`" cutrefs=""` is 12 literal bytes
                    // + 10 digits at UINT32_MAX = 22, +NUL = 23 ≤ 24). A one-byte margin on a buffer nobody
                    // re-derives is the class's own precondition, so it is composed instead.
                    w.write( "\" cutrefs=\"" );  w.write( std::to_string( bestW ) );  w.write( "\"" );
                }
            }
            // #479 item 2: at most kCycleMemberCap member rows; a cut member list says so (size= stays the whole count), an
            // uncut one is unchanged. The rows kept are the first in SCC order — deterministic, not a ranking.
            const std::size_t     capN            = std::min( cycles[c].size(), kCycleMemberCap );
            if( capN < cycles[c].size() )
            {
                w.write( " members_capped=\"1\"" );
            }
            w.write( ">" );

            for( std::size_t j = 0; j < capN; ++j )
            { w.write( "<f p=\"" );  w.write( escapeXml( pathRel( cycles[c][j] ), esc ) );  w.write( "\"/>" ); }
            w.write( "</cycle>" );
        }
        w.write( "</cycles>" );
    }

    for( std::size_t k = begin; k < end; ++k )
    {
        const std::uint32_t f = order[k];
        // §P9.2: Ce here MUST be the same project-only resolved graph (adj) the <stabledeps> violation
        // scan above uses (its own `instab` lambda, line ~2405) — not byFile[f].size(), which counts every
        // #include STATEMENT textually found (system/third-party headers included). Martin's I is defined
        // over component (project) dependencies; using the raw statement count here produced a SECOND,
        // different number under the same `instab=` name, so recomputing a printed <stabledeps gap=> from
        // the printed <f instab=> failed (0.52ish claimed vs 0.25ish from project-only Ce). `includes=`
        // below stays the raw statement count on purpose — that is a corpus fact, not an instability input.
        const double ce_ = f < adj.size() ? double( adj[f].size() ) : 0.0, ca_ = f < afferent.size() ? double( afferent[f] ) : 0.0;
        const double inst = ( ce_ + ca_ ) > 0.0 ? ce_ / ( ce_ + ca_ ) : 0.0;   // instability I = Ce/(Ca+Ce), project-only
        const std::uint32_t lazyHere = f < lazyEdgesByFile.size() ? lazyEdgesByFile[f] : 0u;
        char hdr[ 144 ];
        const Lang rowLang = langOfPath( ing.files[f] );
        if( langHasNoFileEdges( rowLang ) && ce_ == 0.0 && ca_ == 0.0 )   // arch-honest: its imports were captured, none could resolve: unknown, not zero
        {
            rw::formatTo( hdr, sizeof( hdr ), "\" includes=\"{}\" no_file_edges=\"{}\">", byFile[f].size(), langTag( rowLang ) );
        }
        else if( lazyHere > 0 )   // the resolved pairs this row's directives make that the structure leaves out (parser version 83)
        {
            rw::formatTo( hdr, sizeof( hdr ), "\" includes=\"{}\" lazy_edges=\"{}\" afferent=\"{}\" instab=\"{:.2f}\" transitive=\"{}\">",
                           byFile[f].size(), lazyHere, f < afferent.size() ? afferent[f] : 0u, inst, trans( f ) );
        }
        else
        {
            rw::formatTo( hdr, sizeof( hdr ), "\" includes=\"{}\" afferent=\"{}\" instab=\"{:.2f}\" transitive=\"{}\">",
                           byFile[f].size(), f < afferent.size() ? afferent[f] : 0u, inst, trans( f ) );
        }
        w.write( "<f p=\"" );  w.write( escapeXml( pathRel( f ), esc ) );  w.write( hdr );
        const std::size_t cap = byFile[f].size() < 40 ? byFile[f].size() : 40;
        for( std::size_t j = 0; j < cap; ++j )
        { w.write( "<inc t=\"" );  w.write( escapeXml( ing.includes[ byFile[f][j] ].target, esc ) );  w.write( "\"/>" ); }
        if( byFile[f].size() > cap )
        {
            w.write( "<!-- +more -->" );
        }
        w.write( "</f>" );
    }
    w.write( "</deps>" );
    w.flush();
}

// ── L2: --json output mode ──────────────────────────────────────────────────────────────────────────
// A sibling JSON emitter for the CORE/CI verbs (default map, --for, --pack-task, --callers/--callees/
// --impact, --quality-delta, --test-gate) — NOT a string-replace over the XML. Keys mirror the XML attr
// names 1:1 so the two docs (README/--help) transfer without a second vocabulary. Determinism contract
// is identical to the XML: stable key EMISSION order (== the XML attr order), the same float-formatting
// path (bytesPerTokenFor / "%.4f" / estimateTokens — never a second counter), 2-run byte-diff clean.
// Escaping reuses the ONE canonical JSON core (jsonesc.h) at the same posture as mcp.h's stdio JSON-RPC
// output (escapeMcp): no <>& hardening (this is a CLI stdout stream, never re-embedded in HTML/markup),
// UTF-8-validated with raw U+FFFD bytes on an invalid sequence — see jsonesc.h's posture rationale.
//
// Scope note (cut-fix lane A, 2026-09-23 — this note used to say the JSON ranking skips the ladder, which §A4a made
// false): the --for JSON ranking runs the SAME rank tiers, the SAME rank-first row gate (gateSigRowsRankFirst) and the
// SAME trim ladder (trimSigLadder) as the XML, each against this dialect's own exact byte model (jsonSigEntryCost), and
// discloses the same facts: `"capped"` is the XML tag's capped="1", `"sigs_shown"`/`"sigs_total"` its shown=/total=
// (present when capped), `"docs_dropped"` its docs_dropped= (packSignaturesJson's SigsCutReport). The two dialects serve
// the same ROW ORDER and the same cut rule; they can differ in how many tail rows fit, because a JSON row and an XML row
// of the same symbol are not the same size. --pack-task's JSON ranking is unbudgeted (it passes no ladder budget) and
// reports the XML section's verdict under its own ranking key; its callers/notes/tests sections reuse the XML path's OWN
// kept-count (the packTaskListSection budget decision) so the two outputs report the same truncation, just re-shaped.

// Reused JSON writer: XmlWriter is a generic 64 KB streaming byte buffer (no XML-specific behaviour
// beyond flush-on-cap) — safe to reuse verbatim for a JSON stream.
using JsonWriter = XmlWriter;

// Escape `s` into `scratch` (jsonesc.h's canonical core, mcp posture) and write it as a quoted JSON
// string literal, INCLUDING the surrounding quotes. `scratch` is caller-owned/reused (same pattern as
// escapeXml's `esc` scratch vector) so a hot loop over many symbols allocates once, not per string.
inline void writeJsonStr( JsonWriter& w, std::string_view s, std::string& scratch )
{
    scratch.clear();
    jsonesc::escapeInto( s, scratch, /*escapeAngleAmp=*/false, /*validateUtf8=*/true, /*replacementAsTextEscape=*/false );
    w.write( "\"" );
    w.write( scratch );
    w.write( "\"" );
}

// Same escape, allocating — for the small flat-list verbs (--callers/--callees/--impact/--quality-delta/
// --test-gate) that already build their rows with std::printf rather than an XmlWriter; returns the
// escaped text WITHOUT the surrounding quotes (call sites printf `"%s"` around it, mirroring how those
// verbs already call ex()/escapeXml today). A --quality-delta pass flagged the hand-rolled body this used
// to have as a clone of jsonesc::escapeMcp (same core, same flags — it IS that posture); delegates now
// instead of carrying a second copy.
inline std::string jsonStr( std::string_view s )
{
    return jsonesc::escapeMcp( s );
}

// ── LB-H (r10 GitNexus round) — --impact's IMPORT-TIER rows, one emitter per dialect ─────────────────────
// The tier itself is MEASURED in graph.h (impactImportTier); these two only RENDER it, which is why they
// live here and take a plain file-id span rather than the ImportTier struct: serialize.h deliberately
// never includes graph.h, and rendering is the half three call sites share (the CLI's XML and JSON
// branches, and the MCP twin's XML). Left at those sites, each carried its own relativize + escape + loop
// — the clone shape --quality-delta names, and the §B4 drift shape where three copies of one row format
// end up spelling it two ways.
//
// `rootPrefix` empty ⇒ paths stay the raw ing.files spelling (multi-root, or no single root to strip),
// the same convention every other row emitter in this file follows.
//
// `lazy` (kParserVer 72, fnbody-require lane): parallel to `files` (same index, same size) — 1 ⇒ every
// edge this importer has into the def set is a TS/JS function-body require/import (graph.h::ImportTier),
// never a top-level one. Disclosed per row; see graphlegend.h::kImpactImportTierLegend for the definition a reader meets first.
//
// IMPORT-ROW-SHORT (2026-11-18): the row is `<f p="…"/>`, and `<f p="…" lazy="1"/>` when lazy. It was
// `<f via="import" p="…" lazy="0|1"/>`: via="import" was a literal of this one emitter, so it could not differ between two rows
// (the <f> tag under <impact> already says "importer"), and lazy="0" was the default arm of a two-valued flag. Both are put back
// by a rule that reads one row and nothing else — test/importrowshortcheck.sh rebuilds every row and compares the whole <impact>
// element with the pre-change binary's. The --json twin below still spells via and lazy on every entry: it is that gate's second
// reference, and a JSON reader has no tag to read the kind from.
inline void emitImportRowsXml( std::FILE* out, const IngestResult& ing,
                               std::span<const std::uint32_t> files, std::string_view rootPrefix, std::span<const char> lazy = {} )
{
    std::vector<char> esc;
    for( std::size_t i = 0; i < files.size(); ++i )
    {
        const std::string_view raw = ing.files[ files[i] ];
        const std::string_view rel = rootPrefix.empty() ? raw : rw::sarif::rootRelativeUri( raw, rootPrefix );
        const bool              isLazy = i < lazy.size() && lazy[i] != 0;
        rw::emitTo( out, "<f p=\"{}\"{}/>", std::string( escapeXml( rel, esc ) ).c_str(), isLazy ? " lazy=\"1\"" : "" );
    }
}

// fix27: an rf row's hedge on a multi-definition selector (graph.h impactFileRollup counts nameOnly only there): via="name"
// when every reached symbol in the file is a via="name" row, by_name=K when K of its syms= are; nothing when none is.
// L7 (typeuse.h): on a TYPE impact, via="type" when the file is reached only through the type tier — every reached symbol
// there names the type or reaches one that does (or, syms="0", the file names it outside every indexed definition) — and
// by_type=K when K of its syms= are. The d="0" row (the defining file) never says via="type": it is the definition, not a
// dependant; it says by_type=K when it also holds type users. One via= per row: a via="name" row says its type count as
// by_type=K. A non-type rollup has typeOnly 0 and typeScope false on every row, so it prints exactly what it did.
template<class RowT>
inline bool impactRollupAllType( const RowT& row ) noexcept
{
    return row.minDepth > 0 && ( row.syms == 0 ? row.typeScope : row.typeOnly == row.syms );
}
template<class RowT>
inline std::string impactRollupHedgeXml( const RowT& row )
{
    const bool  viaName = row.nameOnly > 0 && row.nameOnly == row.syms;
    std::string out     = row.nameOnly == 0 ? std::string() : viaName ? std::string( " via=\"name\"" ) : " by_name=\"" + std::to_string( row.nameOnly ) + "\"";
    if( impactRollupAllType( row ) && !viaName ) { out += " via=\"type\""; }
    else if( row.typeOnly > 0 ) { out += " by_type=\"" + std::to_string( row.typeOnly ) + "\""; }
    return out;
}
template<class RowT>
inline std::string impactRollupHedgeJson( const RowT& row )
{
    const bool  viaName = row.nameOnly > 0 && row.nameOnly == row.syms;
    std::string out     = row.nameOnly == 0 ? std::string() : viaName ? std::string( ",\"via\":\"name\"" ) : ",\"by_name\":" + std::to_string( row.nameOnly );
    if( impactRollupAllType( row ) && !viaName ) { out += ",\"via\":\"type\""; }
    else if( row.typeOnly > 0 ) { out += ",\"by_type\":" + std::to_string( row.typeOnly ); }
    return out;
}

// L7: the <files> element's type-tier counts — type_users= on every type impact, type_defs= when several indexed type
// definitions share the spelled name, type_capped="1" when the mention walk hit its budget. Nothing on a non-type rollup.
template<class RollupT>
inline std::string impactRollupTypeAttrs( const RollupT& r, bool json )
{
    if( !r.typed ) { return std::string(); }
    std::string out = json ? ",\"type_users\":" + std::to_string( r.typeUsers ) : " type_users=\"" + std::to_string( r.typeUsers ) + "\"";
    if( r.typeDefs > 1 ) { out += json ? ",\"type_defs\":" + std::to_string( r.typeDefs ) : " type_defs=\"" + std::to_string( r.typeDefs ) + "\""; }
    if( r.typeCapped )   { out += json ? std::string( ",\"type_capped\":true" ) : std::string( " type_capped=\"1\"" ); }
    return out;
}

// idea #6: the reach set's per-file rollup (graph.h impactFileRollup), BEFORE the symbol window: <files files=
// shown_files= files_capped= [files_next=]> holding one <rf p= syms= d=/> per file. Its own tag (rf), so a reader or gate
// counting the import tier's <f> rows never picks it up, and noun-prefixed counts (the import tier's importers=/
// shown_importers=/importers_capped= shape), so the root's own shown=/capped= stay the only bare ones in the answer.
// Emitted only when the rollup has rows (it rides beside a cut symbol window only).
template<class RollupT>
inline void emitImpactFileRollupXml( std::FILE* out, const IngestResult& ing, const RollupT& r, std::string_view rootPrefix )
{
    if( r.rows.empty() )
    {
        return;
    }
    std::vector<char> esc;
    rw::emitTo( out, "<files files=\"{}\" shown_files=\"{}\" files_capped=\"{}\"{}{}{}>", r.rows.size(), r.shown, r.capped ? "1" : "0",
                rw::nextAttrXml( r.next, "files_next" ), impactRollupTypeAttrs( r, /*json=*/false ),   // L7
                r.coveredDepth == 0 ? std::string() : " covered_d=\"" + std::to_string( r.coveredDepth ) + "\"" );   // EXPLORATORY-STOP
    for( std::size_t i = 0; i < r.shown; ++i )
    {
        const std::string_view raw = ing.files[ r.rows[i].fileId ];
        const std::string_view rel = rootPrefix.empty() ? raw : rw::sarif::rootRelativeUri( raw, rootPrefix );
        rw::emitTo( out, "<rf p=\"{}\" syms=\"{}\" d=\"{}\"{}{}/>", std::string( escapeXml( rel, esc ) ).c_str(), r.rows[i].syms, r.rows[i].minDepth,
                    impactRollupHedgeXml( r.rows[i] ), r.rows[i].ofDefXml );   // fix27: the symbol rows' via="name", kept through the fold; attrib-multidef
    }
    rw::emitRaw( out, "</files>" );
}

// idea #6: the JSON form of the rollup above — `,"files":{files,shown_files,files_capped[,files_next],rows:[{p,syms,d}]}`,
// the XML element's own noun-prefixed names. Emits nothing when the rollup has no rows, exactly when the element is absent.
template<class RollupT>
inline void emitImpactFileRollupJson( std::FILE* out, const IngestResult& ing, const RollupT& r, std::string_view rootPrefix )
{
    if( r.rows.empty() )
    {
        return;
    }
    rw::emitTo( out, ",\"files\":{{\"files\":{},\"shown_files\":{},\"files_capped\":{}{}{},\"rows\":[", r.rows.size(), r.shown,
                r.capped ? "true" : "false", r.next.empty() ? std::string() : ",\"files_next\":\"" + jsonStr( r.next ) + "\"",
                impactRollupTypeAttrs( r, /*json=*/true ) );   // L7
    for( std::size_t i = 0; i < r.shown; ++i )
    {
        const std::string_view raw = ing.files[ r.rows[i].fileId ];
        const std::string_view rel = rootPrefix.empty() ? raw : rw::sarif::rootRelativeUri( raw, rootPrefix );
        rw::emitTo( out, "{}{{\"p\":\"{}\",\"syms\":{},\"d\":{}{}{}}}", i ? "," : "", jsonStr( rel ).c_str(), r.rows[i].syms, r.rows[i].minDepth,
                    impactRollupHedgeJson( r.rows[i] ), r.rows[i].ofDefJson );   // fix27: as the XML row; attrib-multidef
    }
    rw::emitRaw( out, "]}" );
}

inline void emitImportRowsJson( std::FILE* out, const IngestResult& ing,
                                std::span<const std::uint32_t> files, std::string_view rootPrefix, std::span<const char> lazy = {} )
{
    for( std::size_t i = 0; i < files.size(); ++i )
    {
        const std::string_view raw = ing.files[ files[i] ];
        const std::string_view rel = rootPrefix.empty() ? raw : rw::sarif::rootRelativeUri( raw, rootPrefix );
        const bool              isLazy = i < lazy.size() && lazy[i] != 0;
        rw::emitTo( out, "{}{{\"via\":\"import\",\"p\":\"{}\",\"lazy\":{}}}", i ? "," : "", jsonStr( rel ).c_str(), isLazy ? "true" : "false" );
    }
}

// The `--metrics` run on one JSON map row (loc/params/nest/cbo/lcom4/amp/tested/in/out/cx/ccx/role). Every
// member is absent-unless-measured — an omitted key means "not measured", NEVER a fabricated 0 that would
// read as "nobody calls this". Its own function so serializeJson's row loop stays a list of facts rather
// than a nest of optional-metric branches.
struct JsonQMetrics
{
    const Symbol&                     sym;
    NodeId                            id;
    std::uint32_t                     outDegree;
    const std::vector<std::uint32_t>* fanIn;
    const std::vector<std::uint32_t>* cbo;
    const std::vector<std::uint8_t>*  tested;
    const std::vector<std::uint32_t>* lcom4;
    const std::vector<std::uint32_t>* amp;
    const std::vector<TangleBlockFacts>* tangleBlocks;
};

inline void writeJsonQMetrics( JsonWriter& w, const JsonQMetrics& q )
{
    const Symbol& s = q.sym;
    char          num[ 96 ];

    if( s.loc > 0 ) { rw::formatTo( num, sizeof( num ), ",\"loc\":{}", s.loc );  w.write( num ); }
    if( s.kind == SymKind::Function || s.kind == SymKind::Method )
    {
        rw::formatTo( num, sizeof( num ), ",\"params\":{},\"nest\":{}", unsigned( s.params ), unsigned( s.maxNest ) );
        w.write( num );
        if( s.params == std::numeric_limits<decltype( s.params )>::max() )
        {
            w.write( ",\"params_floor\":true" );   // CR #586: the JSON sibling of XML params_floor="1" (a saturated count)
        }
        // Phase 1 (local-variable-indexing, docs/LOCALS_INDEXING.md): the JSON sibling of the XML
        // locals=/locals_floor= pair — omitted key (never a fabricated 0) outside model.h's
        // LangFacts::localsCounted (MVP: C/C++ only). "locals_floor" mirrors the XML boolean-flag convention
        // as JSON `true`, matching how `tested` is spelled two lines below.
        if( langFacts( s.lang ).localsCounted )
        {
            rw::formatTo( num, sizeof( num ), ",\"locals\":{},\"locals_floor\":true", s.locals );
            w.write( num );
        }
        // ppalt disclosure — the JSON sibling of the XML ppalt= attribute (model.h Symbol::ppAlt):
        // omitted key when 0, mirroring locals/tested (absent-unless-measured).
        if( s.ppAlt > 0 )
        {
            rw::formatTo( num, sizeof( num ), ",\"ppalt\":{}", unsigned( s.ppAlt ) );
            w.write( num );
        }
        // The JSON sibling of the XML humps=/deep=/deep_floor= triple — same omission rule (absent exactly
        // when nest < quality::kNestBar), same floor flag spelled as JSON `true`. Unlike locals, this is
        // NOT language-gated: cc_walk computes nesting for every grammar.
        if( s.humps > 0 )
        {
            rw::formatTo( num, sizeof( num ), ",\"humps\":{},\"deep\":{},\"deep_floor\":true", unsigned( s.humps ), unsigned( s.deepLoc ) );
            w.write( num );
        }
        w.write( tangleMetricAttrs( s, *q.tangleBlocks, /*json=*/true ) );   // QD-TANGLE: the JSON siblings of the XML steer= / tangle= (same omission rule)
        // The JSON sibling of the XML ev=/ev_floor=/ev_why= triple — same omission rule (absent means
        // exactly 1 on a cx row; LangFacts::evCounted keeps an uncovered language absent, never a fabricated
        // number), floor spelled as JSON true like deep_floor/locals_floor. Composed on std::string via
        // the shared evWhyString formatter — no fixed buffer and no new format call for fixedbufsweep to classify.
        if( langFacts( s.lang ).evCounted && s.ev >= 2u )
        {
            w.write( ",\"ev\":" );
            w.write( std::to_string( s.ev ) );
            w.write( ",\"ev_floor\":true,\"ev_why\":\"" );
            w.write( evWhyString( s ) );
            w.write( "\"" );
        }
    }
    if( q.cbo && q.id < q.cbo->size() ) { rw::formatTo( num, sizeof( num ), ",\"cbo\":{}", (*q.cbo)[q.id] );  w.write( num ); }
    if( q.lcom4 && q.id < q.lcom4->size() && (*q.lcom4)[q.id] != 0xFFFFFFFFu )   // 0xFFFFFFFF = kLcom4NA (graph.h) ⇒ omit
    { rw::formatTo( num, sizeof( num ), ",\"lcom4\":{}", (*q.lcom4)[q.id] );  w.write( num ); }
    if( q.amp && q.id < q.amp->size() ) { rw::formatTo( num, sizeof( num ), ",\"amp\":{}", (*q.amp)[q.id] );  w.write( num ); }
    if( q.tested && q.id < q.tested->size() && ( *q.tested )[q.id] )
    {
        w.write( ",\"tested\":true" );
    }
    if( !q.fanIn )
    {
        return;
    }

    const std::uint32_t in = ( q.id < q.fanIn->size() ) ? (*q.fanIn)[q.id] : 0u;
    rw::formatTo( num, sizeof( num ), ",\"in\":{},\"out\":{},\"cx\":{},\"ccx\":{}", in, q.outDegree, s.cx, s.ccx );
    w.write( num );
    if( in >= 8 )
    {
        w.write( ",\"role\":\"hub\"" );
    }
}

// The default map's JSON header — the gauge block plus the two prologues that ride on it, in one place so
// "which gauge, in which order, on which condition" is stated once rather than smeared through the emitter. Its counts are the
// plan's and the coverage facts' — the same values the XML header spells (renderMapStats, renderMapCoverageAttrs,
// renderMapRootTag), never a second count.
struct JsonMapHeader
{
    const IngestResult&     ing;
    const MapPlan&          plan;            // symbols, shown, the honesty gauges, order, data_sections_cut, stem_cut
    const MapCoverageFacts& coverage;        // precise, skipped_oversize, roots_count
    std::size_t             edgeCount;
    std::size_t             estTokens;
    bool                    isEstModelled;   // MapEstimate: "est_measured":false, absent when measured
    const MapAnnotations&   ann;             // §B1.2: how THIS map was produced — the same at/rank_by/window stamp the XML `<r>`
                                             // element carries
    std::string_view        rootArg;         // R-E: the JSON twin of the XML `<r root="…">` — empty for multi-root (its own
                                             // roots_count/roots table below already names every root) or a caller that never
                                             // passes one.
    std::string_view        memoryPeakJson;  // buildMemoryPeakAttr( ing, true ), read ONCE per serializeJson call (the peak
                                             // reading only rises and the seam counts calls)
    bool                    isConfShed = false;   // #1101 review: the twin of the XML root's shed="conf" (mapShedsConf)
};

// §B1.2: the PROVENANCE stamp — the JSON half of the XML `<r at= rank_by= window=>` attributes. Without it
// `--rank-by=churn --json` and `--rank-by=pagerank --json` emitted keyset-identical headers while every `k`
// underneath meant something different (a git change-frequency prior vs call-graph importance), against
// --help's explicit promise that churn "stamps its own map … so it cannot pass for the structural one".
// Same absent-unless-produced rule as the XML: a default map passes no annotations ⇒ zero bytes, byte-
// identical output. `changed` (--map-diff) has no arm here on purpose — see the coverage note above
// serializeJson: jsonUnsupportedVerb refuses --map-diff before this emitter is ever reached.
inline void writeJsonMapStamp( JsonWriter& w, std::string& esc, const MapAnnotations& ann )
{
    // §B12.6 (CA4): `at`'s ABSENCE had two meanings inside one dialect. Five JSON emitters (quality-delta,
    // test-gate, cochange, plan-lanes, the MCP quality_delta twin) write `"at":null` when the root has no
    // HEAD to anchor to — "we tried, there is nothing" — while this one OMITTED the key in the same state,
    // so `--rank-by=churn --json` on a non-git root produced a stamped map (rank_by=, window=) with no `at`
    // key at all. A schema-holding consumer breaks on one form; a presence-keying consumer gets opposite
    // answers from two JSON surfaces of the SAME binary in the SAME state.
    //
    // The rule, now uniform across the dialect: the key is PRESENT exactly when the run attempted an anchor,
    // and `null` means the attempt found no HEAD. A run that anchors nothing (the plain map — no map-diff,
    // no churn ranking) emits no key, which is also what the XML does, so the 1:1 attr/key correspondence
    // holds in every state. The windowless rank_by= stamps (authority/hub/rrf) attempt no anchor and are
    // deliberately outside the predicate, exactly as they are on the XML side.
    const bool didAttemptAtStamp = ( ann.changedCount != nullptr ) || ( ann.churnWindow != nullptr );
    if( didAttemptAtStamp )
    {
        w.write( ",\"at\":" );
        if( ann.atStamp != nullptr && !ann.atStamp->empty() )
        {
            writeJsonStr( w, *ann.atStamp, esc );
        }
        else
        {
            w.write( "null" );
        }
    }
    if( ann.churnWindow != nullptr )
    {
        w.write( ",\"rank_by\":" );                            // P0-4: which churn ranker — "churn" or "churn-decay"
        writeJsonStr( w, ann.churnRankLabel, esc );
        w.write( ",\"window\":" );
        writeJsonStr( w, *ann.churnWindow, esc );
    }
    // §B2.1: authority/hub/rrf carry no window, so they stamp rank_by alone — the JSON half of the XML arm
    // above, symmetric with it, so the two dialects still cannot disagree about how a map was produced.
    else if( ann.rankByLabel != nullptr )
    {
        w.write( ",\"rank_by\":" );
        writeJsonStr( w, std::string_view( ann.rankByLabel ), esc );
    }

    // §C4 — the --max-tokens fit, in the dialect that was missing it. `--max-tokens=N --json` shaped the map and
    // then said NOTHING about the shaping: no max_tokens=, no fit_bytes=, no over_ceiling — the XML sibling's
    // three attributes, on a surface whose whole audience is machines. `--help` already described this state
    // accurately ("XML only: the --json map carries no max_tokens=/fit_bytes= keys yet"), so the choice here was
    // between a precise description of a gap and closing the gap; the data was already in this function's own
    // `ann` parameter, so the gap closes.
    //
    // fit_measured_in= is the one key with no XML twin, and it is required rather than decorative: the top-K
    // binary search that chose this map measures the XML rendering (main.cpp's measureMapBytes calls
    // serialize()), and the JSON encoding of the same map is materially smaller — MEASURED on src/
    // --max-tokens=1200: fit_bytes=2548, XML 2464 B, JSON 1775 B. Emitting fit_bytes into a JSON document
    // without naming the dialect it was measured against would replace one silence with a false implication.
    // The XML needs no such key because the XML is the measured dialect. Fixing the SEARCH to measure the
    // emitted dialect is a main.cpp change and is recorded as a residual, not smuggled in here.
    if( ann.maxTokensFit != nullptr )
    {
        char fit[ 160 ];
        rw::formatTo( fit, sizeof( fit ), ",\"max_tokens\":{},\"fit_bytes\":{},\"fit_measured_in\":\"xml\"{}{}",
                       ann.maxTokensFit->askedTokens, ann.maxTokensFit->ceilingBytes,
                       ann.maxTokensFit->isOverCeiling || ann.maxTokensFit->isUnmeasured ? ",\"over_ceiling\":true" : "",
                       ann.maxTokensFit->isUnmeasured ? ",\"fit_unmeasured\":true" : "" );
        w.write( fit );
    }
}

// §L1, JSON lane: the same reasoning as the XML header's buildUnindexedAttr — an MCP client is the
// audience LEAST able to notice on its own that the repo's primary language has no grammar in this build.
// Object form ("ml":7231) rather than the XML lane's packed string, because a JSON consumer should not have
// to re-parse a comma list; `unindexed_exts` appears exactly when the list was capped, so its ABSENCE means
// the object is complete — the same rule, and the same cap (kUnindexedHeaderExts), as the XML lane.
// Writes nothing at all when there is nothing unindexed.
inline void writeJsonUnindexed( JsonWriter& w, std::string& esc, const CrawlSkips& skips )
{
    if( skips.unindexedExts.empty() )
    {
        return;
    }
    char num[ 64 ];
    w.write( "\"unindexed\":{" );
    const std::size_t shown = skips.unindexedExts.size() < kUnindexedHeaderExts
                            ? skips.unindexedExts.size() : kUnindexedHeaderExts;
    for( std::size_t i = 0; i < shown; ++i )
    {
        const UnindexedExt& ue   = skips.unindexedExts[ i ];
        const std::string   bare = ue.ext.size() > 1 && ue.ext[ 0 ] == '.' ? ue.ext.substr( 1 ) : ue.ext;
        if( i != 0 )
        {
            w.write( "," );
        }
        writeJsonStr( w, bare, esc );
        rw::formatTo( num, sizeof( num ), ":{}", ( unsigned long long ) ue.files );
        w.write( num );
    }
    if( skips.unindexedExts.size() > shown )
    {
        rw::formatTo( num, sizeof( num ), "}},\"unindexed_exts\":{},", skips.unindexedExts.size() );
    }
    else
    {
        rw::formatTo( num, sizeof( num ), "}}," );   // complete list ⇒ no cap to disclose
    }
    w.write( num );
}

inline void writeJsonMapHeader( JsonWriter& w, std::string& esc, const JsonMapHeader& h )
{
    const MapHonestyGauges& g = h.plan.gauges;
    char hdr[ 256 ];   // the gauge line has 7 size_t fields — wider than the per-symbol scratch
    rw::formatTo( hdr, sizeof( hdr ), "{{\"files\":{},\"symbols\":{},\"edges\":{},\"shown\":{},\"est_tokens\":{},\"ambiguous\":{},\"unresolved\":{},",
                   h.ing.files.size(), h.plan.symbolCount, h.edgeCount, h.plan.shown, h.estTokens, g.ambiguous, g.unresolved );
    w.write( hdr );
    if( h.isEstModelled )
    {
        w.write( "\"est_measured\":false," );   // the XML est_measured="0" twin: est_tokens above is the model
    }
    // Phase 4: the S6-C locality-pin gauge — same absent-when-zero rule as the XML `locality_pinned=`.
    if( g.localityPinned > 0 )
    {
        rw::formatTo( hdr, sizeof( hdr ), "\"locality_pinned\":{},", g.localityPinned );
        w.write( hdr );
    }
    // Phase 5: the external-name veto gauge — the JSON twin of the XML `external=`, same absent-when-zero rule.
    if( g.external > 0 )
    {
        rw::formatTo( hdr, sizeof( hdr ), "\"external\":{},", g.external );
        w.write( hdr );
    }
    // tier 3's declines — the JSON twin of the XML `declined=`, same absent-when-zero rule.
    if( g.declined > 0 )
    {
        rw::formatTo( hdr, sizeof( hdr ), "\"declined\":{},", g.declined );
        w.write( hdr );
    }
    // extent honesty: the JSON twin of the XML header's extent_suspect_syms=, same absent-when-zero rule and the
    // XML header's order (after the call-resolution family, declined included).
    if( g.extentSuspectSyms > 0 )
    {
        w.write( "\"extent_suspect_syms\":" + std::to_string( g.extentSuspectSyms ) + "," );   // composed, not a fixed buffer
    }
    // member-macro re-parse: the JSON twin of the XML header's macro_blanked_files=, same absent-when-zero rule.
    if( g.macroBlankedFiles > 0 )
    {
        w.write( "\"macro_blanked_files\":" + std::to_string( g.macroBlankedFiles ) + "," );
    }
    // #157: the JSON twin of the XML header's nest_refused=, same absent-when-zero rule.
    if( g.nestRefusedFiles > 0 )
    {
        w.write( "\"nest_refused\":" + std::to_string( g.nestRefusedFiles ) + "," );
    }

    // §P0.5d, JSON lane: the size-ceiling disclosure must reach --json consumers too — the XML header
    // gained skipped_oversize= and a JSON reader (MCP clients most of all) must not be the one audience
    // still shown the survivors as if they were the corpus. Same absent-when-zero rule as the XML side.
    if( h.coverage.skippedOversize > 0 )
    {
        rw::formatTo( hdr, sizeof( hdr ), "\"skipped_oversize\":{},", h.coverage.skippedOversize );
        w.write( hdr );
    }
    w.write( buildMemoryStopAttr( h.ing, true ) );   // #350, JSON lane: empty unless the memory guard stopped the ingest
    w.write( h.memoryPeakJson );   // the overshoot: empty unless the peak went over the limit (read once by the caller)

    // §SEC1, JSON lane: the crawl-boundary refusal must reach --json/MCP consumers too, by the same argument
    // skipped_oversize= makes one paragraph up — the audience most likely to be a model is the one least able
    // to notice a corpus that shrank. Same absent-when-zero rule as the XML side.
    if( h.ing.crawlSkips.escapedFiles > 0 )
    {
        rw::formatTo( hdr, sizeof( hdr ), "\"escaped_root\":{},", ( unsigned long long ) h.ing.crawlSkips.escapedFiles );
        w.write( hdr );
    }
    if( h.ing.crawlSkips.untrackedBuildFiles > 0 )   // M1, JSON lane: the same drop, by the same argument, absent at zero
    {
        rw::formatTo( hdr, sizeof( hdr ), "\"untracked_build\":{},", ( unsigned long long ) h.ing.crawlSkips.untrackedBuildFiles );
        w.write( hdr );
    }

    writeJsonUnindexed( w, esc, h.ing.crawlSkips );   // §L1, JSON lane — see its own header
    // §A4d: `precise=N` — how many out-edges the SCIP overlay actually pinned: the ONE count both dialects state
    // (scipPinnedEdgeCount, whose C1 drift note says why it names value 1 alone). Absent at 0 — nothing was pinned, never a
    // fabricated 0 nor a borrowed one.
    if( h.coverage.scipPinnedEdges > 0 )
    {
        rw::formatTo( hdr, sizeof( hdr ), "\"precise\":{},", h.coverage.scipPinnedEdges );
        w.write( hdr );
    }
    w.write( "\"order\":" );
    writeJsonStr( w, emitOrderTraits( h.plan.emitOrder ).orderAttr, esc );

    // R-E (2026-08-17 harvest): the JSON twin of the XML `<r root="…">` — same condition (single-root only,
    // multi-root's own roots_count/roots table below already names every root), right after order= like the
    // XML sibling places root= right after its own leading attributes.
    if( !h.rootArg.empty() )
    {
        w.write( ",\"root\":" );
        writeJsonStr( w, h.rootArg, esc );
    }

    writeJsonMapStamp( w, esc, h.ann );   // §B1.2 — see its header
    if( h.isConfShed )
    {
        w.write( ",\"shed\":\"conf\"" );   // #1101 review: the XML root's shed="conf"
    }

    // W2-F: the convergence disclosure, in the dialect's own spelling. §B1.2's rule is that the two dialects'
    // headers carry the SAME KEYSET for the same run, so this is not an XML-side courtesy — a JSON consumer
    // (every MCP client) reading a truncated ranking with no key to tell it so is the exact defect the XML
    // side just closed. Same slot, same absent-means-converged rule.
    w.write( renderDisclosure( h.ann.prDisclosure, DiscloseAs::JsonKeys ) );
    w.write( renderHistoryUnread( DiscloseAs::JsonKeys ) );   // K51: the JSON twin of the root's history_unread= (absent unless the amp= walk was unread)

    // The JSON twin of the XML root's data_sections_cut= / next= (codeFirstKeep): same keys, same absent-at-zero rule.
    if( const DataSectionsCut& cut = h.plan.ranked.dataSecCut; cut.cut > 0 )
    {
        w.write( ",\"data_sections_cut\":" + std::to_string( cut.cut ) + ",\"next\":" );   // composed, not a fixed buffer
        writeJsonStr( w, dataSectionsNext( cut ), esc );
    }
    if( const std::size_t stemCut = h.plan.groups.stemPick.cut; stemCut > 0 )
    {
        w.write( ",\"stem_cut\":" + std::to_string( stemCut ) );   // the JSON twin of the XML root's stem_cut=
    }

    // §A4b: the multi-root prologue (A13) — `roots_count` joins the header gauges and a
    // `roots` table maps each label to its root path, ONLY when N≥2 (single-root output byte-unchanged).
    // Without it every `"p"` in the payload is an unresolvable root-relative fragment.
    if( h.coverage.multiRootCount == 0 )
    {
        return;
    }

    rw::formatTo( hdr, sizeof( hdr ), ",\"roots_count\":{},\"roots\":[", h.coverage.multiRootCount );
    w.write( hdr );
    for( std::size_t r = 0; r < h.ing.rootLabels.size(); ++r )
    {
        if( r )
        {
            w.write( "," );
        }
        w.write( "{\"label\":" );  writeJsonStr( w, h.ing.rootLabels[r], esc );
        // V1-6: "p", not "path" — the XML sibling is <root label= p=/> and --help promises keys mirror attrs 1:1.
        w.write( ",\"p\":" );      writeJsonStr( w, r < h.ing.rootPaths.size() ? h.ing.rootPaths[r] : std::string(), esc );
        w.write( "}" );
    }
    w.write( "]" );
}

// One JSON row's "c" array members: the callee objects over out-edges [from, to), comma-separated. §A4d: prov mirrors the XML
// attribute 1:1 — "scip" for a SCIP-pinned edge, "binding" for a decoded FFI binding, "import" for an ES named-import edge,
// "split" (C1) for one arm of a k-way split the resolver could not choose between, "via":"impl" (L6) for the one implementor.
// outProv parallels outTargets exactly, so index `e` is the same edge. The two dialects MUST spell the same vocabulary:
// test/mcpclidiffcheck.sh is the gate that says so. The "r" rows and the inventory entries share this writer.
inline void writeJsonCalleeObjects( JsonWriter& w, const IngestResult& ing, std::uint32_t from, std::uint32_t to, const std::vector<NodeId>& outTargets,
                                    const std::vector<std::uint8_t>* outProv, const std::vector<float>* outConf, const std::vector<std::uint8_t>* outNameOnly,
                                    std::string& esc )
{
    for( std::uint32_t e = from; e < to; ++e )
    {
        w.write( e > from ? ",{\"n\":" : "{\"n\":" );  writeJsonStr( w, ing.symbols[ outTargets[ e ] ].name, esc );
        if( outProv && e < outProv->size() && ( *outProv )[ e ] )
        {
            w.write( ",\"" );  w.write( provAttrName( ( *outProv )[ e ] ) );  w.write( "\":" );  writeJsonStr( w, provLabel( ( *outProv )[ e ] ), esc );
        }
        if( outConf && e < outConf->size() && outProv && e < outProv->size() && ( *outProv )[ e ] == kProvSplit )
        {
            const std::string conf = splitConfText( ( *outConf )[ e ] );   // #672: the XML conf=, a JSON number; none at weight 0
            if( !conf.empty() )
            {
                w.write( ",\"conf\":" );  w.write( conf );
            }
        }
        if( outNameOnly && e < outNameOnly->size() )
        {
            writeMapCalleeJsonKind( w, ( *outNameOnly )[ e ] );
        }
        w.write( "}" );
    }
}


// The JSON twin of writeEntryMainCalleeRows (#452): the attribute-style entry's own static main() and the callees MAIN
// resolves (#486 point 3), appended to the entry's "c" array after its own callee objects. Writes nothing for any other
// entry.
inline void writeEntryMainCalleeObjects( JsonWriter& w, const IngestResult& ing, NodeId entryId, const std::vector<std::uint32_t>& outOff,
                                         const std::vector<NodeId>& outTargets, const std::vector<std::uint8_t>* outProv, const std::vector<float>* outConf,
                                         const std::vector<std::uint8_t>* outNameOnly, std::string& esc )
{
    const NodeId mainId = inventoryAttrTypeMainCallee( ing, entryId );
    if( mainId == kNoNode )
    {
        return;
    }
    // no leading comma when the entry's own callee list is empty (the main object then opens the array)
    w.write( outOff[ entryId + 1 ] > outOff[ entryId ] ? ",{\"n\":" : "{\"n\":" );  writeJsonStr( w, ing.symbols[ mainId ].name, esc );
    w.write( "}" );
    if( outOff[ mainId + 1 ] > outOff[ mainId ] )
    {
        w.write( "," );
        writeJsonCalleeObjects( w, ing, outOff[ mainId ], outOff[ mainId + 1 ], outTargets, outProv, outConf, outNameOnly, esc );
    }
}

// D7: the JSON twin of writeMapInventoryXml — `,"inv":{"listed":L,"unlisted":U,"entry":[{"p":…,"n":…,"c":[…]}],
// "ls":[{"p":…,"n":N,"f":[…]}]}` after the "r" array. The callee objects spell exactly what a "r" row's "c" array does.
template <class PathRel>
inline void writeMapInventoryJson( JsonWriter& w, const IngestResult& ing, const MapInventory& inv, const PathRel& pathRel,
                                   const std::vector<std::uint32_t>& outOff, const std::vector<NodeId>& outTargets,
                                   const std::vector<std::uint8_t>* outProv, const std::vector<float>* outConf, const std::vector<std::uint8_t>* outNameOnly,
                                   std::string& esc )
{
    EXPECTS( inv.active, "the caller emits the tier only when it has a cut to inventory" );
    w.write( ",\"inv\":{\"listed\":" );  w.write( std::to_string( inv.listed ) );
    w.write( ",\"unlisted\":" );         w.write( std::to_string( inv.unlisted ) );
    // each guard with its recovery argv (rule 5), as the XML twin prints them
    if( inv.entryTotal > inv.entries.size() ) { w.write( ",\"entries_capped\":true,\"entries_total\":" + std::to_string( inv.entryTotal ) + ",\"entries_next\":" );  writeJsonStr( w, inv.entriesNext, esc ); }
    if( inv.namesCapped )                     { w.write( ",\"names_capped\":true,\"names_total\":" + std::to_string( inv.namesTotal ) + ",\"names_next\":" );  writeJsonStr( w, inv.namesNext, esc ); }
    if( inv.dirsCapped )                      { w.write( ",\"dirs_capped\":true,\"dirs_total\":" + std::to_string( inv.dirTotal ) + ",\"dirs_next\":" );  writeJsonStr( w, inv.dirsNext, esc ); }
    w.write( ",\"entry\":[" );
    for( std::size_t i = 0; i < inv.entries.size(); ++i )
    {
        const NodeId  id = inv.entries[ i ];
        const Symbol& s  = ing.symbols[ id ];
        w.write( i ? ",{\"p\":" : "{\"p\":" );  writeJsonStr( w, pathRel( s.fileId ), esc );
        w.write( ",\"n\":" );                    writeJsonStr( w, s.name, esc );
        w.write( ",\"c\":[" );
        writeJsonCalleeObjects( w, ing, outOff[ id ], outOff[ id + 1 ], outTargets, outProv, outConf, outNameOnly, esc );
        writeEntryMainCalleeObjects( w, ing, id, outOff, outTargets, outProv, outConf, outNameOnly, esc );
        w.write( "]}" );
    }
    w.write( "],\"ls\":[" );
    for( std::size_t i = 0; i < inv.dirs.size(); ++i )
    {
        const MapInventoryDir& d = inv.dirs[ i ];
        w.write( i ? ",{\"p\":" : "{\"p\":" );  writeJsonStr( w, d.dir, esc );
        w.write( ",\"n\":" );  w.write( std::to_string( d.total ) );
        if( !d.named.empty() )
        {
            w.write( ",\"f\":[" );
            for( std::size_t j = 0; j < d.named.size(); ++j )
            {
                if( j ) { w.write( "," ); }
                writeJsonStr( w, namesplit::afterLast( pathRel( d.named[ j ] ), "/" ), esc );
            }
            w.write( "]" );
        }
        w.write( "}" );
    }
    w.write( "]}" );
}

// One "s" row object: the XML <s> row's facts, key for attribute — the same presence rules (hasScopeAttr, stem rows, the
// overload collapse, absent-at-0 counters), then the "c" callee array.
inline void writeJsonMapRow( JsonWriter& w, const IngestResult& ing, const OverloadRows& rows, std::size_t rowIndex, const std::vector<NodeId>& stemRows,
                             const MapRowSources& src, std::string& esc )
{
    char          num[ 64 ];
    const NodeId  id = rows.id[ rowIndex ];
    const Symbol& s  = ing.symbols[ id ];
    w.write( "{\"t\":" );  writeJsonStr( w, symTag( s.kind ), esc );
    w.write( ",\"n\":" );  writeJsonStr( w, s.name, esc );
    if( hasScopeAttr( s ) ) { w.write( ",\"sc\":" );  writeJsonStr( w, s.scope, esc ); }   // row 6: the XML sibling's sc=, one presence rule (hasScopeAttr)
    if( !stemRows.empty() && rw::sortutil::binarySearch( stemRows, id ) ) { w.write( ",\"stem\":1" ); }   // MAP-STEM: the XML sibling's stem="1"
    if( rows.overloads[ rowIndex ] > 1 )
    {
        rw::formatTo( num, sizeof( num ), ",\"overloads\":{}", rows.overloads[ rowIndex ] );  w.write( num );
    }
    w.write( splitLineJson( rows, rowIndex, s ) );   // the XML l= twin: a --metrics row split out of a same-name group
    if( const std::string_view label = src.bind ? src.bind->labelOf( id ) : std::string_view{}; !label.empty() )
    {
        w.write( ",\"bind\":" );  writeJsonStr( w, label, esc );
    }
    if( const std::uint32_t ambK = counterAt( src.ambOut, id ); ambK > 0 )
    {
        rw::formatTo( num, sizeof( num ), ",\"amb\":{}", ambK );  w.write( num );
    }
    if( const std::uint32_t lpinK = counterAt( src.locPinOut, id ); lpinK > 0 )   // Phase 4: the XML lpin= twin
    {
        rw::formatTo( num, sizeof( num ), ",\"lpin\":{}", lpinK );  w.write( num );
    }
    if( s.extentSuspect != 0 )   // extent honesty: the XML extent_suspect= twin, same reason spelling
    {
        w.write( ",\"extent_suspect\":" );  writeJsonStr( w, extent::extentSuspectReasons( s.extentSuspect ), esc );
    }
    if( !emitOrderTraits( src.emitOrder ).stablePrefix )
    {
        rw::formatTo( num, sizeof( num ), ",\"k\":{:.4f}", double( src.rank[ id ] ) );  w.write( num );
    }
    if( src.metrics )
    {
        const std::uint32_t outDegree = src.outOff[ id + 1 ] - src.outOff[ id ];
        writeJsonQMetrics( w, JsonQMetrics{ s, id, outDegree, src.fanIn, src.cbo, src.tested, src.lcom4, src.amp, src.tangleBlocks } );
        if( src.density )
        {
            w.write( densityAttr( *src.density, s, id, /*json=*/true ) );   // Q7: the JSON sibling of the XML dens= (same omission rule)
        }
    }
    w.write( ",\"c\":[" );
    writeJsonCalleeObjects( w, ing, src.outOff[ id ], src.outOff[ id + 1 ], src.outTargets, src.outProv, src.outConf, src.outNameOnly, esc );
    w.write( "]}" );
}

// One "r" file object: its path and arch layer, then its rows. §P6.3 / §A4d: const/non-const overloads canonicalize to the
// SAME id, so a bucket straight from the rank order printed two byte-identical JSON objects and a consumer keying on "id"
// silently dropped one. Same collapse the XML path runs (overloadRowsFor), same "overloads" count.
template <class PathRel>
inline void writeJsonMapFileGroup( JsonWriter& w, const IngestResult& ing, std::uint32_t f, const MapFileGroups& groups, const MapRowSources& src,
                                   const PathRel& pathRel, std::string& esc )
{
    w.write( "{\"p\":" );  writeJsonStr( w, pathRel( f ), esc );
    if( const char* fl = builtinLayer( rootRelPath( ing, f ) ); *fl ) { w.write( ",\"layer\":" );  writeJsonStr( w, fl, esc ); }
    w.write( ",\"s\":[" );
    const OverloadRows rows = overloadRowsFor( ing, groups.buckets[ f ], src.metrics );
    for( std::size_t rowIndex = 0; rowIndex < rows.id.size(); ++rowIndex )
    {
        if( rowIndex > 0 )
        {
            w.write( "," );
        }
        writeJsonMapRow( w, ing, rows, rowIndex, groups.stemPick.rows, src, esc );
    }
    w.write( "]}" );
}

// The default-map JSON sibling of serialize(). It shares serialize()'s decisions about WHAT the map prints — one MapPlan
// (planMap) and the same MapCoverageFacts — and writes the same groups in its own
// spelling, so a defect fixed in one dialect's selection cannot survive in the other's. Scope: the common single-root
// invocation (metrics, fan-in, ambiguity, cbo/tested/lcom4/amp Q-metrics, stable/most-important-last/auto-order, bind labels,
// est_tokens, per-edge provenance, the multi-root prologue, and — §B1.2 — the at/rank_by/window PROVENANCE STAMP a
// churn-ranked map carries. NOT covered (documented gap, refused upstream by jsonUnsupportedVerb before this is ever reached
// in those combinations): --map-diff (changed=), --expand's appended <bodies> token math (extraBodyTokens).
//
// §B1.2 — churn was the third XML-only honesty fact this sibling dropped, and the enumeration above used to omit it entirely:
// it read as a complete coverage statement while `--rank-by=churn --json` and `--rank-by=pagerank --json` emitted
// keyset-identical headers. serializeJson now takes the same `MapAnnotations` the XML path takes and emits
// `at`/`rank_by`/`window` from it (writeJsonMapHeader).
//
// §A4b/§A4d closed three XML-only honesty attributes that this sibling used to drop SILENTLY:
//   * multi-root: the header comment above claimed the combination was "refused upstream by jsonUnsupportedVerb" — it never
//     was (no roots-count arm exists there), so a JSON consumer got `"p":"src/./svector.h"` with no label→path table and no
//     signal the graph spanned several roots. `"roots"`/`"roots_count"` now mirror the XML `roots=` + `<root label= p=/>`
//     prologue exactly.
//   * overloads: this emitter never called collapseOverloadRows(), so a const/non-const pair printed TWO byte-identical rows
//     and a consumer keying on "id" silently lost one. Collapsed here as in the XML, with the same `"overloads":N` (>1 only)
//     discriminator.
//   * prov/precise: an edge the SCIP overlay or an FFI binding actually PINNED read identical to a name-guessed one. Same
//     absent-unless-present rule as the XML attribute.
// Returns est_tokens, as serialize() does. The resolver's columns come from `g`, the Graph that owns them (see serialize()).
// JSON carries no legend, so the decline breakdown (gate / standard-member / inert counts) is not read here.
inline std::size_t serializeJson( std::FILE* out, const IngestResult& ing, const Graph& g, const std::vector<float>& rank,
                                  int topK, bool mostImportantLast, bool metrics,
                                  const std::vector<std::uint32_t>* fanIn, bool stable,
                                  const std::vector<std::uint32_t>* cbo, const std::vector<std::uint8_t>* tested,
                                  const std::vector<std::uint32_t>* lcom4, const std::vector<std::uint32_t>* amp,
                                  bool autoOrder,
                                  const MapAnnotations& ann = {},      // §B1.2: same value the XML serialize() takes;
                                                                       // defaulted ⇒ every field null ⇒ no stamp keys.
                                  std::string_view rootArg = {} )      // R-E: same single-root-only root argument the
                                                                       // XML serialize() takes (see its own comment)
{
    const std::vector<std::uint32_t>& outOff        = g.outOff;
    const std::vector<NodeId>&        outTargets    = g.outTargets;
    const std::vector<std::uint8_t>*  outProv       = g.outProv.empty() ? nullptr : &g.outProv;
    const bool                        shedsConf     = mapShedsConf( g, ann );   // #1101 review: --max-tokens sheds conf=
    const std::vector<float>*         outConf       = g.outConf.empty() || shedsConf ? nullptr : &g.outConf;   // #672
    const std::vector<std::uint8_t>*  outNameOnly   = g.outNameOnly.empty() ? nullptr : &g.outNameOnly;   // FE-B → "via":"name"
    const SparseLabels*               bind          = g.bindLabel.empty() ? nullptr : &g.bindLabel;
    const std::vector<std::uint32_t>* ambOut        = &g.ambOut;
    const std::vector<std::uint32_t>* unresolvedOut = &g.unresolvedOut;
    const std::vector<std::uint32_t>* locPinOut     = &g.locPinOut;
    const std::vector<std::uint32_t>* declinedOut   = &g.declinedOut;
    const std::size_t                 externalCalls = g.externalCalls;
    const std::string rootPrefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto         pathRel   = [ & ]( std::uint32_t fileId ) -> std::string_view
    {
        return rootArg.empty() ? std::string_view( ing.files[ fileId ] ) : rw::sarif::rootRelativeUri( ing.files[ fileId ], rootPrefix );
    };

    // ── WHICH rows, in WHICH order: serialize()'s plan. This dialect has no in=DIR stub spelling; it always prints its rows. ────
    // The byte model in the plan plays the same two roles as in serialize() — the fill-order oracle and the rate source; the
    // REPORTED est_tokens is measured from the emitted bytes in PHASE 2 below (this emitter had the identical --metrics
    // under-report: MEASURED 1780 B reported as est_tokens=507, 3.51 B/tok).
    const MapPlan plan = planMap( ing, rank, outOff, outTargets, ann, topK,
                                  MapOrderRequest{ .stable = stable, .mostImportantLast = mostImportantLast, .autoOrder = autoOrder },
                                  MapResolverCounters{ .ambOut = ambOut, .unresolvedOut = unresolvedOut, .locPinOut = locPinOut,
                                                       .declinedOut = declinedOut, .externalCalls = externalCalls },
                                  MapStubPolicy::AlwaysPrintRows, pathRel );
    const MapCoverageFacts coverage = mapCoverageFacts( ing, outProv );

    // ── PHASE 1: render the "r" array into a buffer (§H7 — see serialize()'s PHASE 1 for the full reasoning: measure, decide,
    // then write). DEGRADE: an open_memstream failure emits the header FIRST with the MODELLED estimate (the pre-§H7 number,
    // never a fabricated one) and streams the array behind it.
    rw::MemoryStream rowsStream;
    std::FILE* const rowsMem = openChargeStream( rowsStream );
    MapEstimate      estimate{ ann.payloadUncharged };
    if( !rowsMem )
    {
        DISCLOSE( estimate, MapEstimate::DisclosureWhy::ChargeBufferFailed, "serializeJson: open_memstream failed — est_tokens reports the MODELLED bytes, not the emitted ones" );
    }

    // ONE header emitter, used by the degrade write, the size probe and the real write, so the three can never disagree on the
    // header's shape. The peak attribute is read here once for all three: a second reading may pass the limit the first did
    // not, and the probe would then have priced a shorter header than the one written.
    const std::string memoryPeakJson = buildMemoryPeakAttr( ing, true );
    std::string esc;
    const auto  emitHeader = [ & ]( std::FILE* dst, std::size_t estTokens )
    {
        JsonWriter hw( dst );
        writeJsonMapHeader( hw, esc, JsonMapHeader{ .ing = ing, .plan = plan, .coverage = coverage, .edgeCount = outTargets.size(), .estTokens = estTokens,
                                                    .isEstModelled = estimate.isModelled, .ann = ann, .rootArg = rootArg, .memoryPeakJson = memoryPeakJson,
                                                    .isConfShed = shedsConf } );
        hw.write( ",\"r\":[" );
    };

    // The "r" array, as ONE renderer both paths call — serialize()'s writeChildren, for the same reason: a buffer that opened and
    // then lost a write has already spent the rows, so the fallback must be able to write them again.
    const DensityTable  density = metrics ? computeDensity( ing, plan.kept() ) : DensityTable{};   // only the printed rows' files are read
    const MapRowSources rowSources{ .rank = rank, .outOff = outOff, .outTargets = outTargets, .outProv = outProv, .outConf = outConf, .outNameOnly = outNameOnly,
                                    .ambOut = ambOut, .locPinOut = locPinOut, .bind = bind, .emitOrder = plan.emitOrder, .metrics = metrics,
                                    .fanIn = fanIn, .cbo = cbo, .tested = tested, .lcom4 = lcom4, .amp = amp, .tangleBlocks = &ing.tangleBlocks,
                                    .density = &density };
    const auto writeRows = [ & ]( JsonWriter& w )
    {
        for( std::size_t i = 0; i < plan.groups.fileOrder.size(); ++i )
        {
            if( i > 0 )
            {
                w.write( "," );
            }
            writeJsonMapFileGroup( w, ing, plan.groups.fileOrder[ i ], plan.groups, rowSources, pathRel, esc );
        }
        w.write( "]" );
        if( plan.groups.inventory.active )   // after "r", always: a key of one object (see writeMapChildren on the XML placement)
        {
            writeMapInventoryJson( w, ing, plan.groups.inventory, pathRel, outOff, outTargets, outProv, outConf, outNameOnly, esc );
        }
        w.write( "}" );
    };
    // DEGRADE, one path for both failures: the header FIRST with the MODELLED estimate, the array streamed behind it.
    const auto emitModelled = [ & ]()
    {
        emitHeader( out, plan.mapEst.tokens );
        JsonWriter direct( out );
        writeRows( direct );
        direct.flush();
        return plan.mapEst.tokens;
    };
    if( !rowsMem )
    {
        return emitModelled();
    }
    {
        JsonWriter w( rowsMem );
        writeRows( w );
        w.flush();
    }

    // ── PHASE 2: measure, decide, then write ────────────────────────────────────────────────────────────
    const rw::MemoryStreamBytes rows = rowsStream.finish();
    if( !rows.isWhole )
    {
        // a write was lost inside the rows: never print them — write the whole document again, on the modelled path
        DISCLOSE( estimate, MapEstimate::DisclosureWhy::ChargeBufferFailed,
                  "serializeJson: the charge buffer did not finish whole — the map is rendered again, est_tokens reports the MODELLED bytes" );
        return emitModelled();
    }
    const std::string_view rowsStr = rows.bytes;   // owned by rowsStream, alive to the end of this function

    // The header STATES est_tokens and its own bytes are part of what est_tokens covers, so its size is
    // probed with the modelled number first. Unlike the XML sibling — whose head is a plain std::string and
    // can therefore be rebuilt free of charge inside a fixpoint — this header is written through a
    // JsonWriter to a FILE*, so iterating it would mean a memstream per pass. The ONLY thing a pass changes
    // is the width of one digit string, so that is priced by a fixed reserve instead (the same technique the
    // --for lens uses for its own est_tokens attribute): kEstTokensFieldReserve bytes ≈ 3 tokens, well
    // inside the estimate's own band. A probe failure falls back to the model's envelope allowance rather
    // than dropping the header's bytes from the charge.
    std::size_t headerBytes = kEnvelopeBytes;
    {
        rw::MemoryStream probe;
        if( std::FILE* const pm = openChargeStream( probe ) )
        {
            emitHeader( pm, plan.mapEst.tokens );
            if( const rw::MemoryStreamBytes header = probe.finish(); header.isWhole )
            {
                headerBytes = header.bytes.size();
            }
            else
            {
                DISCLOSE( estimate, MapEstimate::DisclosureWhy::HeaderProbeFailed,
                          "serializeJson: the header size probe's buffer did not finish whole — est_tokens charges the modelled envelope instead" );
            }
        }
        else
        {
            DISCLOSE( estimate, MapEstimate::DisclosureWhy::HeaderProbeFailed,
                      "serializeJson: open_memstream failed for the header size probe — est_tokens charges the modelled envelope instead" );
        }
    }

    const std::size_t estTokens = tokensForEmittedBytes( headerBytes + kEstTokensFieldReserve + rowsStr.size(),
                                                         plan.mapEst.bytesPerToken() );
    emitHeader( out, estTokens );
    std::fwrite( rowsStr.data(), 1, rowsStr.size(), out );
    return estTokens;
}

// ── §A4a: the JSON signature bundle's collected form ────────────────────────────────────────────────────
// The JSON <sigs> sibling now runs the SAME two-phase collect-then-trim emission the XML path runs, over the
// SAME ladder (trimSigLadder above — one ladder, two serializations). These are its row structs; the member
// NAMES are the ladder's duck-typed contract (globalRank/doc/sig/dropped and wrapBytes/entryBegin/entryEnd/
// liveCount), so they deliberately match the XML path's local structs field for field.
// P7 (terminality round A, lane R, 2026-09-05): the array is FLAT now — one `{"l":…,"n":…,"p":…,…,"r":N}` object
// per row in rank order, no `{"p":…,"symbols":[…]}` wrapper (the XML twin's own change; test/forrankordercheck.sh).
// A file's notes ride its first live row as that row's `"file_notes":[…]` (a key of its own, so they can never be
// mistaken for the row's `"notes"`), charged once as the file's wrapBytes and released with its last live row.
struct JsonSigFile
{
    std::uint32_t fileId     = 0;
    std::size_t   wrapBytes  = 0;   // exact emitted bytes of the file's `,"file_notes":[…]` (nothing else is per-file now)
    std::size_t   liveCount  = 0;   // non-dropped entries (the file notes are dropped when this hits 0)
    std::string   notes;            // §B1.3: the rendered `,"file_notes":[…]` for FILE-level notes ("" ⇒ none)
    std::size_t   noteCount = 0;    //         how many notes that array holds (the countable fact)
};
struct JsonSigEntry
{
    std::uint32_t globalRank = 0;   // 1-based global rank — the ladder's only rank input
    std::size_t   fileSlot   = 0;   // index into the files vector (P7: the ladder releases the file's notes at liveCount 0)
    std::string   head;             // the exact `{"l":…,"n":…` prefix through the flag fields
    std::string   doc;              // RAW doc text after the rank tiers ("" ⇒ no "doc" key)
    std::string   sig;              // RAW one-line signature after the rank tiers
    std::string   notes;            // §B1.3: the rendered `,"notes":[…]` for SYMBOL-level notes ("" ⇒ none)
    std::size_t   noteCount = 0;    //         how many notes that array holds
    bool          dropped    = false;
    bool          positive   = false;   // A2: rank[id] > 0 at collection time — the XML sibling's own field
    bool          hadDoc     = false;   // the source has a doc comment here (before the rank tiers) — the XML sibling's field
    bool          docScanCut = false;   // the XML sibling's field (#1031)
    std::uint32_t endLine    = 0;       // "e" (defEndLine), 0 = no key; spliced at emission, outside `head` and every charged
                                        //   byte (the XML sibling's SigEntry::endLine, same exemption)
    std::uint32_t displayRank = 0;      // the XML sibling's fields for the docs reorder: the "r" this row is shown with,
    NodeId        id          = 0;      //   its symbol, and the head inputs a moved row is re-rendered from
    bool          pureSig     = false;
};

// §B1.3: how many notes this array-emitter matched, and how many survived the ladder — the caller pairs
// them into the `notes_total`/`notes_kept` keys --pack-task --json already established. Kept as ONE value
// rather than two out-params so the pair can never be filled in half.
struct JsonSigNoteCounts
{
    std::size_t total = 0;   // notes matching any COLLECTED file/symbol (before the byte ladder)
    std::size_t kept  = 0;   // notes actually EMITTED (after it)
};

// §B1.3: the JSON rendering of a note list — the sibling of appendOneNote/renderNoteChildren on the XML
// side, and shaped like --pack-task --json's note objects (`d` + `text`), with the same absent-unless-
// recorded rule for the provenance pair (`sha`/`branch` omitted entirely on a legacy unstamped note, never
// emitted empty). Returns the number of notes rendered; appends NOTHING when there are none, so a tree
// with no NoteIndex keeps the pre-feature bytes exactly (the L3 inertness contract).
inline std::size_t appendJsonNoteArray( std::string& out, const notes::NoteIndex* ni, const std::string& target,
                                        const char* key = ",\"notes\":[" )   // P7: `,"file_notes":[` for a file's notes
{
    if( !ni )
    {
        return 0;
    }
    const std::vector<std::uint32_t>* hits = ni->find( target );
    if( !hits || hits->empty() )
    {
        return 0;
    }

    out += key;
    for( std::size_t i = 0; i < hits->size(); ++i )
    {
        const notes::Note& n = ni->notes[ (*hits)[i] ];
        if( i )
        {
            out += ",";
        }
        appendJsonStrField( out, "{\"d\":", n.date );
        if( !n.sha.empty() )
        {
            appendJsonStrField( out, ",\"sha\":", notes::shortSha( n.sha ) );
            if( !n.branch.empty() )
            {
                appendJsonStrField( out, ",\"branch\":", n.branch );
            }
        }
        if( n.stale )   // D7: the XML stale="1" changed_since= pair, present-only on both serializations
        {
            out += ",\"stale\":true";
            appendJsonStrField( out, ",\"changed_since\":", n.changedSince );
        }
        appendJsonStrField( out, ",\"text\":", n.text );
        out += "}";
    }
    out += "]";
    return hits->size();
}

// The per-symbol quality/identity lens, gathered once so both the collector's signature and its body stay
// readable (the XML sibling spells the same set as SigRowFacts + the qbuf lens string).
struct JsonSigLens
{
    bool                              metrics             = false;
    const std::vector<std::uint32_t>* fanIn               = nullptr;
    const std::vector<char>*          impure              = nullptr;
    const std::vector<std::uint32_t>* churnPerFile        = nullptr;
    const std::vector<std::uint8_t>*  cloneMember         = nullptr;
    const std::vector<std::uint8_t>*  tested              = nullptr;
    const std::vector<std::uint32_t>* amp                 = nullptr;
    bool                              rankAdaptivePayload = false;
    const notes::NoteIndex*           noteIndex           = nullptr;   // §B1.3: L3 field notes — surfaces a
                                                                       // `notes` array on the row/file the XML
                                                                       // sibling hangs <note> children on.
                                                                       // nullptr ⇒ INERT (byte-identical).
    bool                              endLines            = false;     // the XML sibling's SigLensRules::EndLine: an "e"
                                                                       // key (defEndLine) on every row whose extent is
                                                                       // known — --for only; off ⇒ byte-identical.
    bool                              docsAfterCode       = false;     // the XML sibling's SigLensRules::DocsAfterCode
    bool                              headRoundRobin      = false;     // the XML sibling's SigLensRules::HeadRoundRobin
                                                                       // (reorderDocsAfterCode) — --for only.
};

// "e" right after "l" in a JSON row head (the XML sibling's writeSigHeadWithEnd; the head always opens {"l":N). 0 ⇒ untouched.
inline void spliceJsonEndLine( std::string& head, std::uint32_t endLine )
{
    if( endLine == 0 )
    {
        return;
    }
    ASSUME( head.starts_with( "{\"l\":" ) );
    const std::size_t lEnd = head.find( ',' );
    ASSUME( lEnd != std::string::npos );
    char eKey[ 24 ];
    rw::formatTo( eKey, sizeof( eKey ), ",\"e\":{}", endLine );
    head.insert( lEnd, eKey );
}

// One row's `{"l":…` opening through its flag fields — everything EXCEPT doc/sig, which the ladder mutates
// and phase 2 appends. Mirrors sigRowHead()'s role on the XML side.
inline std::string jsonSigRowHead( const IngestResult& ing, NodeId id, std::uint32_t fileId,
                                   const JsonSigLens& lens, bool pureSig,
                                   std::string_view rootArg,      // R-R: same root the XML sibling relativizes against
                                   std::uint32_t globalRank = 0 ) // d1: 1-based lens rank; 0 ⇒ key absent (the XML
                                                                  //   sibling's SigRowFacts::rank contract, verbatim)
{
    const Symbol& s = ing.symbols[id];
    char          num[ 64 ];
    std::string   head;

    rw::formatTo( num, sizeof( num ), "{{\"l\":{}", s.line );
    head += num;
    // P2.3: the chain key — "n" always, "id" only when the canonical form adds an enclosing scope
    // (the XML sibling's rule, sigRowHead above), so a JSON consumer can chain onward too.
    appendJsonStrField( head, ",\"n\":", s.name );
    if( hasScopeAttr( s ) )   // row 6: the XML sibling's sc=, ONE presence rule — keys mirror attribute names one to one
    {
        appendJsonStrField( head, ",\"sc\":", s.scope );
    }
    // P7: the row names its file (and its builtin layer) — the XML sibling's p=/layer=, same root-relative spelling
    appendJsonStrField( head, ",\"p\":", lensRowPath( ing, fileId, rootArg ) );
    if( const char* fl = builtinLayer( rootRelPath( ing, fileId ) ); *fl )
    {
        appendJsonStrField( head, ",\"layer\":", fl );
    }
    if( lens.metrics )
    {
        appendJsonMetricFields( head, s, id, lens.fanIn );
    }
    if( lens.churnPerFile && fileId < lens.churnPerFile->size() && (*lens.churnPerFile)[fileId] > 0 )
    { rw::formatTo( num, sizeof( num ), ",\"churn\":{}", (*lens.churnPerFile)[fileId] );  head += num; }
    if( lens.amp && id < lens.amp->size() && (*lens.amp)[id] > 0 )
    { rw::formatTo( num, sizeof( num ), ",\"amp\":{}", (*lens.amp)[id] );  head += num; }
    if( lens.cloneMember && id < lens.cloneMember->size() && ( *lens.cloneMember )[id] )
    {
        head += ",\"clone\":true";
    }
    if( lens.tested && id < lens.tested->size() && ( *lens.tested )[id] )
    {
        head += ",\"tested\":true";
    }
    if( pureSig )
    {
        head += ",\"pure\":true";
    }
    // d1: the rank fact closes the head (after pure), mirroring the XML row where r= closes the attribute
    // run — appended last so every existing key adjacency a text-grep consumer relies on stays byte-stable.
    if( globalRank > 0 )
    {
        rw::formatTo( num, sizeof( num ), ",\"r\":{}", globalRank );
        head += num;
    }
    return head;
}

// The exact emitted byte cost of one collected row. `,"doc":"` + closing quote = 9 bytes of key framing,
// likewise `,"sig":"`; +1 for the row's own separating comma (charged to EVERY row, so a file's first row
// over-reports by one byte — the budget stays conservative, never optimistic).
inline std::size_t jsonSigEntryCost( const JsonSigEntry& e )
{
    if( e.dropped )
    {
        return 0;
    }
    std::size_t c = 1 + e.head.size() + 1;                                   // `,` … `}`
    if( !e.doc.empty() )
    {
        c += 9 + jsonStr( e.doc ).size();
    }
    return c + 9 + jsonStr( e.sig ).size() + e.notes.size();                 // §B1.3: notes are pre-rendered, so
                                                                             // their EXACT emitted size is known
}

// §B1.3: the note DENOMINATOR — everything the collector matched, counted BEFORE the ladder runs, so
// `notes_total` stays a fact about the tree while `notes_kept` is a fact about this budget.
inline std::size_t collectedJsonNoteTotal( const std::vector<JsonSigFile>& files, const std::vector<JsonSigEntry>& entries )
{
    std::size_t total = 0;
    for( const JsonSigFile& sf : files )
    {
        total += sf.noteCount;
    }
    for( const JsonSigEntry& e : entries )
    {
        total += e.noteCount;
    }
    return total;
}

// Phase 1 — derive every row exactly as the pre-§A4a streaming loop did (same skip gates, same rank tiers), into
// memory, then apply the budgetBytes gate RANK FIRST on the sorted rows (gateSigRowsRankFirst — the XML twin's own
// call; it returns how many rows it cut, which the caller adds to the array's total). Per-file emission is a variable-skip loop (an unreadable span
// or an empty cleaned signature drops a symbol entirely), so whether a file contributes anything is only
// known AFTER walking its symbols — collecting first is what lets phase 2 keep every comma unconditionally
// correct AND gives the ladder an exact byte total to trim against.
//
// §B0: `redact` carries NO default here (nor on packSignaturesJson / packBodiesJson below), unlike the XML
// siblings — that is the whole lesson of the finding. This emitter and packBodiesJson were written as the
// JSON twins of packSignatures/packBodies and simply never passed one, so `--for --json` / `--pack-task
// --json` shipped the raw credentials their XML siblings redact, on the surface most likely to be piped
// into logs/CI/model context. A REQUIRED parameter turns the next twin's omission into a compile error
// instead of a silent leak. Pass nullptr for --no-redact (the same convention redactInPlace already has).
inline std::size_t collectJsonSigEntries( const IngestResult& ing, const std::vector<std::uint32_t>& fileOrder,
                                   std::vector<std::vector<NodeId>>& buckets,
                                   const std::vector<std::uint32_t>& globalRankOf,
                                   const JsonSigLens& lens, RedactCounts* redact, std::size_t budgetBytes,
                                   std::vector<JsonSigFile>& outFiles, std::vector<JsonSigEntry>& outEntries,
                                   std::string_view rootArg = {},   // R-E (2026-08-17): same single-root-only
                                                                     // root argument serialize() takes.
                                   const std::vector<float>* rank = nullptr,          // A2: the score vector, for
                                                                                       //   the positive/content-skip
                                                                                       //   split below. nullptr ⇒
                                                                                       //   the tracking is skipped
                                                                                       //   (every caller that does
                                                                                       //   not want droppedPositive).
                                   std::size_t* positivesContentSkippedOut = nullptr ) // A2: accumulates alongside
                                                                                       //   `rank` (both null together)
{
    for( std::uint32_t f : fileOrder )
    {
        std::FILE* in = std::fopen( diskPath( ing, f ).c_str(), "rb" );
        if( !in )
        {
            if( rank && positivesContentSkippedOut )   // A2: content reason (the file is gone), not the budget
            {
                for( NodeId missed : buckets[f] )
                {
                    if( (*rank)[missed] > 0.0f ) { ++*positivesContentSkippedOut; }
                }
            }
            continue; // graceful: file gone
        }
        std::string src;
        char        buf[ 4096 ];
        std::size_t n;
        while( ( n = std::fread( buf, 1, sizeof( buf ), in ) ) > 0 )
        {
            src.append( buf, n );
        }
        std::fclose( in );

        std::vector<NodeId>& syms = buckets[f];
        std::sort( syms.begin(), syms.end(), [ & ]( NodeId a, NodeId b )
        { return ing.symbols[a].sigStartByte < ing.symbols[b].sigStartByte; } );
        const std::vector<std::uint32_t> lineBreaks = lens.endLines ? lineBreaksOf( src ) : std::vector<std::uint32_t>{};

        JsonSigFile sf;
        sf.fileId     = f;
        // §B1.3 + P7: FILE-level notes ride the file's first live row as its `file_notes` — rendered here so the
        // byte cost stays EXACT (the ladder trims against these numbers); the file has no wrapper of its own now.
        sf.noteCount  = appendJsonNoteArray( sf.notes, lens.noteIndex, fileNoteTarget( lens.noteIndex, ing.files[f] ), ",\"file_notes\":[" );
        sf.wrapBytes  = sf.notes.size();
        const std::size_t fileSlot = outFiles.size();

        for( NodeId id : syms )
        {
            const Symbol&     s = ing.symbols[id];
            const std::size_t a = s.sigStartByte, b = s.sigEndByte;
            if( a >= src.size() || b > src.size() || a >= b )
            {
                if( rank && positivesContentSkippedOut && (*rank)[id] > 0.0f ) { ++*positivesContentSkippedOut; }
                continue;
            }
            std::string sig = cleanSig( src.data(), a, b, redact );
            if( sig.empty() )
            {
                if( rank && positivesContentSkippedOut && (*rank)[id] > 0.0f ) { ++*positivesContentSkippedOut; }
                continue;
            }

            const std::uint32_t globalRank = lens.rankAdaptivePayload ? globalRankOf[ id ] : 0u;
            if( lens.rankAdaptivePayload && globalRank > kForDocExcerptRankCount )
            {
                truncateUtf8WithEllipsis( sig, kForTailSigBytes );
            }
            const bool pureSig = pureFromSig( sig, s.lang ) && !( lens.impure && id < lens.impure->size() && (*lens.impure)[id] );

            SymbolDocRead docRead = symbolDocRead( src, s );
            std::string   doc     = std::move( docRead.text );
            redactInPlace( doc, redact );                   // §B0: same seam, same order as the XML sibling (:1586)
            const bool hadDoc = !doc.empty() || docRead.scanCut;   // the XML sibling's reading of a cut scan
            if( lens.rankAdaptivePayload )
            {
                if( globalRank > kForDocExcerptRankCount )
                {
                    doc.clear();
                }
                else if( globalRank > kForDocFullRankCount )
                {
                    truncateUtf8WithEllipsis( doc, kForDocExcerptBytes );
                }
            }

            JsonSigEntry e;
            e.globalRank = globalRank;
            e.fileSlot   = fileSlot;
            e.head       = jsonSigRowHead( ing, id, f, lens, pureSig, rootArg, globalRank );   // d1: rank fact rides the row
            e.doc        = std::move( doc );
            e.sig        = std::move( sig );
            e.noteCount  = appendJsonNoteArray( e.notes, lens.noteIndex, symbolNoteTarget( lens.noteIndex, ing, s ) );   // §B1.3
            e.positive   = rank && (*rank)[id] > 0.0f;   // A2: the XML sibling's own field, same definition
            e.hadDoc     = hadDoc;
            e.docScanCut = docRead.scanCut;
            e.endLine    = lens.endLines ? defEndLine( s, lineBreaks, src.size() ) : 0u;
            e.displayRank = globalRank;
            e.id          = id;
            e.pureSig     = pureSig;
            outEntries.push_back( std::move( e ) );
            ++sf.liveCount;
        }
        outFiles.push_back( std::move( sf ) );
    }
    // P7: rank order — the emission order AND the ladder's drop order (the XML twin's own sort). Without the rank-adaptive
    // payload every globalRank is 0, the stable sort keeps the file-major order, and the gate below cuts in that order,
    // exactly as the in-loop gate did.
    std::stable_sort( outEntries.begin(), outEntries.end(), []( const JsonSigEntry& a, const JsonSigEntry& b ) { return a.globalRank < b.globalRank; } );
    return gateSigRowsRankFirst( outEntries, outFiles, budgetBytes );
}

// The --for/--pack-task JSON ranking sibling of packSignatures. Writes JUST the array value
// `[ {...}, ... ]` (the caller supplies the key name, e.g. `"sigs":` or `"ranking":`, so the same array
// shape composes into either bundle).
//
// §A4a: it used to run NO budget at all — `--for --json` was byte-identical at --token-budget=1000 and
// 20000 while the XML sibling shrank 12,780 → 2,707 bytes, so the audience that most needs a size control
// (MCP/JSON consumers) had none, and the old comment here ("never claims capped, since it never runs the
// ladder") documented the hole instead of closing it. It reports the outcome through `outCapped` so the
// caller can emit the `"capped"` key next to its own `"est_tokens"`. budgetBytes/payloadBudgetBytes are 0
// (⇒ unlimited / no ladder) for callers that supply no budget, which keeps their bytes identical.
// The eight per-symbol lens pointers travel as ONE `JsonSigLens` rather than eight positional parameters:
// they are one cohesive thing (the quality lens the row carries), the old flat form was a 12-parameter
// signature where three adjacent `const std::vector<std::uint8_t>*` arguments could be transposed with no
// diagnostic, and adding the budget as three more would have made it fifteen.
inline void packSignaturesJson( std::FILE* out, const IngestResult& ing, const std::vector<float>& rank,
                                int topN, const JsonSigLens& lens,
                                RedactCounts* redact,                      // §B0: REQUIRED (no default) — see collectJsonSigEntries; nullptr = --no-redact
                                std::size_t budgetBytes        = 0,        // per-entry streaming budget (cfg.packBudgetBytes); 0 = unlimited
                                std::size_t payloadBudgetBytes = 0,        // H1 global payload budget for this array; 0 = no ladder
                                bool*       outCapped          = nullptr,  // set true iff the ladder trimmed something
                                JsonSigNoteCounts* outNotes    = nullptr,  // §B1.3: matched vs emitted note counts
                                std::string_view rootArg       = {},       // R-E (2026-08-17): same single-root-only
                                                                           // root argument serialize() takes.
                                bool hasRelevanceFloor = false,            // LB-A: the XML sibling's own admission rule,
                                                                           //   shared through relevanceFlooredKeep so the
                                                                           //   two dialects cannot select differently.
                                std::size_t* droppedPositiveOut = nullptr, // A2: the XML sibling's own out-param —
                                                                           //   see packSignatures for the full contract.
                                std::vector<NodeId>* shownIdsOut = nullptr, // lane 2: the emitted rows' ids — see packSignatures
                                SigsCutReport* cutOut = nullptr )          // cut-fix lane A: the XML tag's shown/total/docs_dropped/
                                                                           //   capped, for the caller's root keys (sigs_shown/
                                                                           //   sigs_total/docs_dropped); see packSignatures.
                                                                           //   knob-honesty-068: continuationRequest is an INPUT
{
    const SigsCutContinuation* const cutNext = cutOut != nullptr ? cutOut->continuationRequest : nullptr;
    const std::size_t rowDropBudgetIn     = cutOut != nullptr ? cutOut->rowDropBudgetBytes : 0u;   // forbudget-soft: the XML twin's inputs
    const bool        pastTargetDisclosed = cutOut != nullptr && cutOut->pastTargetDisclosed;
    const bool rankAdaptivePayload = lens.rankAdaptivePayload;
    if( outCapped )
    {
        *outCapped = false;
    }
    if( cutOut )
    {
        *cutOut = SigsCutReport {};
        cutOut->continuationRequest = cutNext;   // knob-honesty-068: the request survives the reset
        cutOut->rowDropBudgetBytes  = rowDropBudgetIn;
        cutOut->pastTargetDisclosed = pastTargetDisclosed;
    }
    if( droppedPositiveOut )
    {
        *droppedPositiveOut = 0;
    }
    resetShownSigIds( shownIdsOut );
    if( outNotes )
    {
        *outNotes = JsonSigNoteCounts {};
    }
    if( budgetBytes == 0 )
    {
        budgetBytes = SIZE_MAX; // A3-F1 convention, same as packSignatures
    }

    const std::size_t S = ing.symbols.size();
    std::vector<NodeId> order( S );
    for( NodeId i = 0; i < S; ++i )
    {
        order[i] = i;
    }
    sortutil::radixSortByScoreDescId( order, rank );
    std::size_t keep = std::min<std::size_t>( topN > 0 ? std::size_t( topN ) : S, S );
    if( hasRelevanceFloor )
    {
        keep = relevanceFlooredKeep( order, rank, keep );   // LB-A: the XML sibling's rule, verbatim
    }

    std::vector<std::vector<NodeId>> buckets( ing.files.size() );
    std::vector<std::uint32_t>       fileOrder;
    std::vector<char>                seen( ing.files.size(), 0 );
    std::vector<std::uint32_t>       globalRankOf;
    if( rankAdaptivePayload )
    {
        globalRankOf.assign( S, 0 );
    }
    for( std::size_t k = 0; k < keep; ++k )
    {
        const std::uint32_t f = ing.symbols[ order[k] ].fileId;
        if( !seen[f] ) { seen[f] = 1; fileOrder.push_back( f ); }
        buckets[f].push_back( order[k] );
        if( rankAdaptivePayload )
        {
            globalRankOf[order[k]] = std::uint32_t( k + 1 );
        }
    }

    // A2: the kept head's own positive-score population — see droppedPositiveCount's comment for why this is
    // computed fresh rather than assumed equal to `keep` (this dialect's callers do not all pre-floor topN).
    std::size_t candidatePositives = 0;
    if( droppedPositiveOut )
    {
        for( std::size_t k = 0; k < keep; ++k )
        {
            if( rank[ order[k] ] > 0.0f ) { ++candidatePositives; }
        }
    }
    std::size_t positivesContentSkipped = 0;

    // phase 1 — collect (collectJsonSigEntries above), then the exact emitted byte total of the array as
    // collected, then the ladder. Phase 2 splices a file wrapper only when that file still has a live entry.
    std::vector<JsonSigFile>  sigFiles;
    std::vector<JsonSigEntry> entries;
    const std::size_t gateCut = collectJsonSigEntries( ing, fileOrder, buckets, globalRankOf, lens, redact, budgetBytes, sigFiles, entries, rootArg,
                                                       droppedPositiveOut ? &rank : nullptr, droppedPositiveOut ? &positivesContentSkipped : nullptr );
    const std::size_t totalRows = entries.size() + gateCut;

    std::size_t total = 2;                                                       // "[" + "]"
    for( const JsonSigFile& sf : sigFiles )
    {
        total += sf.wrapBytes;
    }
    for( const JsonSigEntry& e : entries )
    {
        total += jsonSigEntryCost( e );
    }

    // cut-fix lane A: the XML twin's reservation, in this dialect's spelling. The caller writes the disclosure as root keys
    // (`,"sigs_shown":S,"sigs_total":T` when cut, `,"docs_dropped":N` when a shown row lost its doc), so their bytes are
    // reserved INSIDE this array's budget exactly as the XML tag's attributes are inside its block's — they used to be
    // absent, and a JSON consumer could not tell 24 rows of 40 from 24 of 24.
    // (Without the rank-adaptive payload every globalRank is 0: no row is droppable and no doc is ever removed.)
    // knob-honesty-068: the "sigs_next" key, exempt by the XML twin's rule (SigsCutContinuation; no legend here)
    const std::string cutNextInv    = cutNext != nullptr ? sigsCutNextInvocation( *cutNext, total ) : std::string();
    const std::size_t cutNextTokens = cutNext != nullptr ? sigsCutNextTokens( total, cutNext->fixedBytes ) : 0u;
    const SigsTrimPlan plan = planSigsTrim( entries, totalRows, gateCut, total, payloadBudgetBytes,
                                            sizeof( ",\"sigs_shown\":,\"sigs_total\":" ) - 1,
                                            sizeof( ",\"docs_dropped\":" ) - 1 );
    SigLadderOutcome ladder;
    if( plan.ladderFires )
    {
        ladder = trimSigLadder( entries, sigFiles, total, plan.effectiveBudget, jsonSigEntryCost,
                                sigsRowDropEffective( plan, payloadBudgetBytes, rowDropBudgetIn, totalRows ) );   // forbudget-soft: the XML twin's split
    }
    const std::size_t totalAfterLadder = total;
    if( outCapped )
    {
        *outCapped = plan.ladderFires;   // the LADDER's verdict (the budget_bytes= stanza names its ceiling); cutOut carries capped
    }
    {
        SigsCutReport cut = sigsCutReportOf( entries, totalRows, plan );
        // the XML twin's reorders, after the ladder and in its order: the shown set is final, only its order changes
        const auto reheadJson = [ & ]( JsonSigEntry& e, std::uint32_t newRank )
        { e.head = jsonSigRowHead( ing, e.id, ing.symbols[ e.id ].fileId, lens, e.pureSig, rootArg, newRank ); };
        const auto isDocRow = [ & ]( const JsonSigEntry& e ) { return isDocsAfterCodeRow( ing, e.id ); };   // both reorders' one doc test
        std::vector<std::uint32_t> filesFirstGlobal;   // the round-robin's moved rows by globalRank (sigsCutRecordFilesFirstRanks)
        if( lens.headRoundRobin )
        {
            cut.filesFirst = reorderHeadRoundRobin( entries, [ & ]( const JsonSigEntry& e ) { return ing.symbols[ e.id ].fileId; },
                                                    [ & ]( const JsonSigEntry& e ) { return std::string_view( ing.symbols[ e.id ].name ); },
                                                    [ & ]( const JsonSigEntry& e ) { return !lens.docsAfterCode || !isDocRow( e ); }, reheadJson,
                                                    &filesFirstGlobal );
        }
        if( lens.docsAfterCode )
        {
            cut.docsAfterCode = reorderDocsAfterCode( entries, isDocRow, reheadJson, &cut.docsAfterCodeRanks );
        }
        cut.continuationRequest = cutNext;
        sigsCutRecordLadder( cut, ladder, totalAfterLadder, rowDropBudgetIn, pastTargetDisclosed );   // forbudget-soft
        sigsCutRecordPastTargetRanks( cut, entries );   // forbudget-soft: after the docs reorder renumbered them
        sigsCutRecordFilesFirstRanks( cut, entries, filesFirstGlobal );   // lane HN1: likewise
        sigsCutAttachContinuation( cut, cutNext, cutNextInv, cutNextTokens );   // knob-honesty-068: nothing unless capped and asked for
        if( cutOut )
        {
            *cutOut = cut;
        }
    }
    if( droppedPositiveOut )
    {
        std::size_t positivesSurvived = 0;
        for( const JsonSigEntry& e : entries )
        {
            if( e.positive && !e.dropped ) { ++positivesSurvived; }
        }
        *droppedPositiveOut = droppedPositiveCount( candidatePositives, positivesContentSkipped, positivesSurvived );
    }

    if( outNotes )
    {
        outNotes->total = collectedJsonNoteTotal( sigFiles, entries ); // §B1.3 — see its header
    }

    // phase 2 — emit: P7, one flat array of rows in rank order (the XML twin's own shape)
    JsonWriter  w( out );
    w.write( "[" );
    bool              first = true;
    std::vector<char> fileNotesPending( sigFiles.size(), 1 );   // a file's notes ride its FIRST live row
    for( const JsonSigEntry& e : entries )
    {
        if( e.dropped )
        {
            continue;
        }
        pushShownSigId( shownIdsOut, order, e.globalRank );   // lane 2: same mapping as the XML twin
        if( !first )
        {
            w.write( "," );
        }
        first = false;
        std::string row = e.head;
        spliceJsonEndLine( row, e.endLine );   // "e" after "l", outside every charged byte (0 ⇒ untouched)
        if( !e.doc.empty() )
        {
            appendJsonStrField( row, ",\"doc\":", e.doc );
        }
        appendJsonStrField( row, ",\"sig\":", e.sig );
        row += e.notes;      // §B1.3: pre-rendered, after `sig` — the XML order of <d>'s children
        std::size_t kept = e.noteCount;
        if( fileNotesPending[ e.fileSlot ] )
        {
            fileNotesPending[ e.fileSlot ] = 0;
            row  += sigFiles[ e.fileSlot ].notes;       // P7: `"file_notes":[…]`, the XML <note p="FILE"> children
            kept += sigFiles[ e.fileSlot ].noteCount;
        }
        row += "}";
        w.write( row );
        if( outNotes )
        {
            outNotes->kept += kept;
        }
    }
    w.write( "]" );
    w.flush();
}

// The --pack-task JSON sibling of packBodies — now a pure RE-SERIALIZATION of what packBodies emitted, not a
// second selection pass (§H5). It takes the EmittedBodies record and writes JUST the array value.
//
// What this deletes, deliberately: the old form took `nodes` + `outOff`/`outTargets` + `redact` and re-derived
// everything — it re-read every file, re-sliced every body from source, re-ran redactInPlace (double-charging
// the shared tally, §B10.2), re-walked the callee edges, and applied NO byte budget of any kind, because it
// had no budgetBytes parameter to apply. Every one of those was a chance to disagree with the XML, and all of
// them took it. There is nothing left here that can decide differently, because there is nothing left here
// that decides.
//
// §B0 note: there is no `redact` parameter and that is not an opt-out — `record` holds text packBodies ALREADY
// redacted, at the one seam packBodies already defines. Adding a second redaction pass here is what created the over-count.
inline void packBodiesJson( std::FILE* out, const IngestResult& ing, const EmittedBodies& record,
                            std::string_view rootArg = {} )
{
    JsonWriter  w( out );
    std::string esc;
    char        num[ 64 ];

    w.write( "[" );
    bool first = true;
    for( const EmittedBody& e : record.kept )
    {
        if( e.id >= ing.symbols.size() )
        {
            continue;
        }
        const Symbol& s = ing.symbols[ e.id ];

        if( !first )
        {
            w.write( "," );
        }
        first = false;

        w.write( "{\"t\":" );  writeJsonStr( w, symTag( s.kind ), esc );
        rw::formatTo( num, sizeof( num ), ",\"l\":{},", s.line );
        w.write( num );
        // R-E follow-up (2026-08-19): the LAST `p` in the pack-task bundle that was still absolute. Every
        // other row of both dialects had been relativized; this one was invisible because the gate row that
        // would have caught it was passing on an empty document (see test/rootrelcheck.sh's VERBS header).
        w.write( "\"p\":" );  writeJsonStr( w, rootArg.empty() ? std::string_view( ing.files[ s.fileId ] )
                                                                : sarif::rootRelativeUri( ing.files[ s.fileId ], sarif::rootPrefixOf( rootArg ) ), esc );
        w.write( ",\"n\":" );  writeJsonStr( w, s.name, esc );
        // the octocode partial-fetch marker, where the XML writes lines="lo-hi/total" — absent on a whole body,
        // exactly as the attribute is.
        if( !e.lineSpan.empty() ) { w.write( ",\"lines\":" );  writeJsonStr( w, e.lineSpan, esc ); }
        w.write( ",\"body\":" );  writeJsonStr( w, e.text, esc );
        // §H5: the per-body truncation vocabulary, the same three facts the XML <b truncated="1" lines= next=>
        // carries (lines rides above, from the same lineSpan): a boolean a JSON consumer can branch on, and the
        // call that serves the rest. Emitted only when true, matching the tool's silence-means-nothing-happened
        // convention.
        if( e.isTruncated )
        {
            w.write( ",\"truncated\":true,\"next\":" );
            writeJsonStr( w, e.next, esc );
        }
        if( e.isOverCeiling )
        {
            w.write( ",\"over_ceiling\":true" );   // the XML <b over_ceiling="1">, the same fact
        }
        // §B12.7/F-MED-1: THIS dialect's `body` is the faithful one, and the XML CDATA for the same def is
        // NOT byte-equal to it — appendCdataSafe's scrub mapped a C0 byte to a space or an invalid UTF-8
        // sequence to '?'. Emitted here as well as on the XML <b scrubbed="1"> because a consumer diffing the
        // two dialects must be able to learn it from whichever one it happens to hold. Absent = byte-equal.
        if( e.isXmlScrubbed )
        {
            w.write( ",\"xml_scrubbed\":true" );
        }

        // calls: the rows the XML <calls> block actually printed, with its own total= as the denominator.
        // calls_capped is pageview.h rule 3 in this dialect — the bit that always rides with a shown count.
        rw::formatTo( num, sizeof( num ), ",\"calls_total\":{},\"calls_capped\":{},\"calls\":[",
                       e.callsTotal, ( e.calls.size() < std::size_t( e.callsTotal ) ) ? "true" : "false" );
        w.write( num );
        bool firstC = true;
        for( const EmittedBodyCall& c : e.calls )
        {
            if( !firstC )
            {
                w.write( "," );
            }
            firstC = false;
            w.write( "{\"n\":" );  writeJsonStr( w, c.name, esc );
            rw::formatTo( num, sizeof( num ), ",\"l\":{}", c.line );
            w.write( num );
            w.write( ",\"sig\":" );  writeJsonStr( w, c.sig, esc );
            w.write( "}" );
        }
        w.write( "]}" );
    }
    w.write( "]" );
    w.flush();
}

}   // namespace rw
