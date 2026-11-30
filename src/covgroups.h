#pragma once
#include "infra/emit.h"   // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings

// covgroups.h — COVERAGE-GROUPS: --pack-task's SUFFICIENCY, as a property of the SET rather than of the top-K.
//
// THE DEFECT THIS ANSWERS. --pack-task ranked symbols and then filled the token budget until it was full. "The
// budget ran out" was the only stopping rule, so a bundle could be handed to an agent carrying the edit site and
// nothing to wire it into — no caller, no test that reaches it, no sight of the constant it reads — and nothing in
// the answer said which of those were missing or why. A bundle is not complete because it is FULL; it is complete
// when it carries at least one row from each requirement group the task's shape implies.
//
// THE FOUR GROUPS, each of which ripwire already computes somewhere:
//   site     — the ranked subject itself: its signature row in the ranking, or its served body
//   callers  — its 1-hop callers (the <callers> section; the same walk --callers answers)
//   tests    — a test that transitively reaches it (the <tests> section; the --affected mining)
//   reads    — the non-local DATA definitions its body reads or writes: a file/namespace-scope variable, a
//              constant, a function-local static, a Python module global, a #define value (<reads>, mined from the
//              same read/write use-site index --uses serves role="read" rows from)
//
// THE HONESTY RULE, which is the whole reason this file is more than three lines (CONTRIBUTING #3: a zero means
// "none found", never "none exists"). A group that is not represented is in exactly ONE of three buckets, and they
// are not interchangeable:
//   NoneFound  ripwire looked and nothing qualified — a real, measured zero
//   Unindexed  ripwire CANNOT compute that group for this subject at all, so no zero was ever measured. For the
//              `reads` group this is a hard language ceiling and not a gap to be papered over: read/write use
//              sites are captured for C++, ObjC and Python ONLY (countfloor.h kValueUsesArmed, armed by
//              ingest_sidecap.h), so a Go `const` read, a Rust `static` read and a TypeScript module constant read
//              are in no index. `--uses` on such a definition already answers count="0" beside
//              unindexed_roles="read,write,type" for exactly this reason. Reporting "none found" there would be the
//              confident, wrong zero nonlocalstate.h's own coverage ceiling refuses to ship, one verb over.
//   BudgetCut  rows exist and the budget could not seat even one. Distinct from NoneFound because the follow-up is
//              different: raise --token-budget, not "there is nothing there".
// The four buckets PARTITION the four groups — every group is in exactly one — which is what makes the claim
// checkable from outside (test/coveragegroupscheck.sh arm 5) instead of a promise in prose.
//
// WHAT complete= MAY CLAIM. complete="1" iff all four groups are represented. An Unindexed group therefore holds
// complete= at 0 forever on a Go or Rust subject, and that is the correct answer rather than a defect: the bundle
// cannot claim sufficiency over a requirement group it never measured. coverage_unindexed= names which one, so the
// 0 is attributable and is never mistaken for "ripwire looked and this repo has no constants".
//
// DETERMINISM. Group order is the enum's order everywhere (the bucket strings, the JSON arrays, the legend);
// <reads> rows are fully sorted by (declaring path, line, name) before emission; nothing iterates a HashMap into
// output. The mining reads `ing` alone — no git, no AST query pass, no second parse.

#include "model.h"
#include "graph.h"
#include "countfloor.h"     // valueUsesArmedFor — THE per-language read/write-capture predicate (one copy)
#include "serialize.h"      // escapeXml
#include "sarif.h"          // rootRelativeUri / rootPrefixOf — the same root-relative p= every other section uses

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// The requirement groups, in the order every surface lists them: the edit site, then the three things that make it
// editable. Appending one is a build error away from being forgotten — kCovGroupNames' static_assert below.
enum class CovGroup : std::uint8_t { Site, Callers, Tests, Reads };
inline constexpr std::size_t kCovGroupCount = static_cast<std::size_t>( CovGroup::Reads ) + 1;
inline constexpr std::array<std::string_view, kCovGroupCount> kCovGroupNames = { "site", "callers", "tests", "reads" };
static_assert( kCovGroupNames.size() == kCovGroupCount, "kCovGroupNames: one spelling per CovGroup, in enum order" );

// A group's state. The three NOT-represented states are the honesty of this whole file — see the header comment.
enum class CovState : std::uint8_t { Present, NoneFound, Unindexed, BudgetCut };

// One group's verdict, as the bundle's own sections decided it.
struct CovGroupState { CovState state = CovState::NoneFound; };

// The four buckets, rendered. Every group lands in exactly one list, so `covered + none + unindexed + cut` names
// each of the four groups once — the invariant the gate reads.
struct CoverageVerdict
{
    std::string covered;      // coverage=       (may be empty: no group is represented)
    std::string noneFound;    // coverage_none=      present-only
    std::string unindexed;    // coverage_unindexed= present-only
    std::string budgetCut;    // coverage_cut=       present-only
    bool        complete = false;
};

inline void covAppendName( std::string& list, std::string_view name )
{
    if( !list.empty() )
    {
        list += ',';
    }
    list += name;
}

// The verdict from the per-group states. Pure, order-fixed, no allocation past the four strings.
inline CoverageVerdict coverageVerdict( const std::array<CovGroupState, kCovGroupCount>& st )
{
    CoverageVerdict v;
    std::size_t     presentCount = 0;
    for( std::size_t i = 0; i < kCovGroupCount; ++i )
    {
        switch( st[i].state )
        {
            case CovState::Present:   covAppendName( v.covered,   kCovGroupNames[i] );  ++presentCount;  break;
            case CovState::NoneFound: covAppendName( v.noneFound, kCovGroupNames[i] );  break;
            case CovState::Unindexed: covAppendName( v.unindexed, kCovGroupNames[i] );  break;
            case CovState::BudgetCut: covAppendName( v.budgetCut, kCovGroupNames[i] );  break;
        }
    }
    v.complete = presentCount == kCovGroupCount;
    return v;
}

// The root attributes, in one spelling both the CLI and the MCP twin splice (mcpattrparitycheck sees one name on
// every root). coverage= and complete= ALWAYS ride: a completeness verdict that a legend posture or a budget could
// make vanish is the exact shape of dishonesty METHODOLOGY §9 #4 puts in attributes rather than prose. The other
// three are present-only, the dropped_positive= precedent — a bundle with nothing missing pays nothing for them.
inline std::string coverageRootAttrs( const CoverageVerdict& v )
{
    std::string a = " coverage=\"" + v.covered + "\" complete=\"" + ( v.complete ? "1" : "0" ) + "\"";
    if( !v.noneFound.empty() ) { a += " coverage_none=\"" + v.noneFound + "\""; }
    if( !v.unindexed.empty() ) { a += " coverage_unindexed=\"" + v.unindexed + "\""; }
    if( !v.budgetCut.empty() ) { a += " coverage_cut=\"" + v.budgetCut + "\""; }
    return a;
}

// The --json twin of the same verdict: four arrays and a bool, same group order, same present-only rule for the
// three reason lists. One computation (coverageVerdict above), two serializations — the dialect discipline every
// other pack-task section follows, so the two can never report different completeness.
inline std::string coverageJsonKeys( const CoverageVerdict& v )
{
    const auto arr = []( std::string_view key, const std::string& csv ) -> std::string
    {
        std::string j = ",\"";  j += key;  j += "\":[";
        bool        first = true;
        std::size_t at = 0;
        while( at <= csv.size() && !csv.empty() )
        {
            const std::size_t comma = csv.find( ',', at );
            const std::string_view item( csv.data() + at, ( comma == std::string::npos ? csv.size() : comma ) - at );
            if( !item.empty() ) { if( !first ) { j += ','; }  j += '"';  j.append( item );  j += '"';  first = false; }
            if( comma == std::string::npos ) { break; }
            at = comma + 1;
        }
        j += ']';
        return j;
    };
    std::string j = arr( "coverage", v.covered );
    j += std::string( ",\"complete\":" ) + ( v.complete ? "true" : "false" );
    if( !v.noneFound.empty() ) { j += arr( "coverage_none", v.noneFound ); }
    if( !v.unindexed.empty() ) { j += arr( "coverage_unindexed", v.unindexed ); }
    if( !v.budgetCut.empty() ) { j += arr( "coverage_cut", v.budgetCut ); }
    return j;
}

// ── the `reads` group: the key body's non-local DATA dependencies ────────────────────────────────────────────

// The definition KINDS that are data a body reads, as opposed to something it calls or names as a type. Var is the
// file/namespace-scope variable, the constant and the function-local static; Macro is the #define value.
//
// SymKind::Section is DELIBERATELY NOT HERE, and the omission is a floor stated rather than a gap: a JSON or YAML
// config key is indexed as a definition with no reference edge at all (model.h symTag's own note — graph.h's byName
// skips Sections), so a C++ read ref that happened to share a key's name would bind to it by coincidence. A wrong
// row is worse than a missing one, so a config value reached through a config API is in no row here and the legend
// says so. SymKind::Field is absent for a different reason: a field is an INSTANCE member, lives in the ing.fields
// side table rather than ing.symbols, and is reached per-site by graph.h's resolveFieldSelector — `o.x` is not
// non-local state, and isMemberAccessSite already excludes those sites below.
// One reading per SymKind, in enum order — the kUseFormOfKind pattern (countfloor.h), not a `k == A || k == B`
// chain: the static_assert is the guard a -Werror=switch would be, so a NEW kind without a reading is a build
// error rather than a silent false. (It is also what --quality-delta's clone kind asked for: the two-term
// predicate was a 20 B clone of five other kind tests, isStructOrNamedType among them.)
inline constexpr bool kIsReadCellKind[] = {
    false,   // Function
    false,   // Method
    false,   // Class
    false,   // Struct
    false,   // Interface
    true,    // Var — a file/namespace-scope variable, a constant, a function-local static, a Python module binding
    false,   // Section — a JSON/YAML key or doc heading: a definition with NO reference edge (see the note above)
    true,    // Macro — a #define value
    false,   // Field — an instance member, and in ing.fields rather than ing.symbols (see the note above)
    false,   // Other
    false,   // ModuleScope
    false,   // NamedType
    false,   // Alias
    false,   // FuncType
};
static_assert( std::size( kIsReadCellKind ) == kSymKindCount, "kIsReadCellKind: one reading per SymKind, in enum order" );

inline bool isReadCellKind( SymKind k ) noexcept
{
    return enumTableAt( kIsReadCellKind, k, false );   // past the enum: not data (the conservative reading)
}

// One emitted <v> row: a data definition the key body touches, where it is declared, what the body's own sites do
// to it, and one such site.
struct ReadCell
{
    NodeId        def      = kNoNode;
    std::uint32_t siteFile = 0;
    std::uint32_t siteLine = 0;
    bool          read     = false;
    bool          write    = false;
    std::uint32_t defsOfName = 1;   // amb=: data definitions sharing the name; def is the first of them
};

// What the mining could and could not see — the honesty the group's state is read from.
struct ReadCellScan
{
    std::vector<ReadCell> cells;
    bool                  unindexed = false;   // no read/write site was captured at all (the language, or this run)
    // THE FLOOR THAT WOULD OTHERWISE BE A SILENT ZERO. Read sites this body HAS, whose name the symbol index mints
    // no data definition for, so the mining can see them and cannot name them. It is not a rare corner: the C++
    // extractor mints a namespace-scope `constexpr`/`const` constant as a definition but NOT a plain mutable
    // file-scope variable and NOT an object-like `#define` — MEASURED on a two-file fixture, `--uses` on either
    // answers defs="0" beside real role="read" rows. A body that reads only those has sites and no rows, and
    // "none found" there would be a measured zero the index never measured. So the count is carried
    // (reads_unnamed= on the root), and a scan with sites and no rows is UNINDEXED, not none-found.
    std::uint32_t         unnamedSites = 0;
};

// Mine the data definitions `subject`'s OWN body reads or writes, from the use-site index alone.
//
// WHY THE OWN BODY AND NOT THE CALLEE CLOSURE. The group's job is "the config value / constant the EDIT SITE
// reads" — the values a reader must know to understand the body in front of them. A transitive closure answers a
// different and much weaker question (--nonlocal-state answers that one, with its own bitset fixpoint and its own
// legend), and folding it in here would put a cell five hops away beside one on the line being edited with nothing
// distinguishing them.
//
// THE FLOORS, every one of them disclosed by counts_floor= and named in the legend: refs are name-resolved at the
// same heuristic level as the call graph, so an overloaded name contributes the union of its definitions (amb=
// says how many); a cell reached through a macro, a pointer or a reference with no textual mention of its name is
// in no row; a local that SHADOWS a cell name is dropped only where ingest recorded a binding for it.
inline ReadCellScan mineReadCells( const IngestResult& ing, NodeId subject, bool valueUsesCaptured )
{
    ReadCellScan out;
    if( subject == kNoNode || subject >= ing.symbols.size() )
    {
        return out;   // no subject: the group is NoneFound, decided by the caller, never "unindexed"
    }
    // THE TWO CEILINGS, asked FIRST, because everything below reads an index that may hold no read or write site
    // for any name at all — and an empty `cells` then says nothing about the code and must never reach a reader as
    // a measured zero. (1) THE LANGUAGE: read/write sites are captured for C++, ObjC and Python only
    // (kValueUsesArmed), so a Go, Rust or TypeScript subject is unindexed by construction. (2) THIS RUN: the CLI
    // chooses a lean or rich ingest per verb (main.cpp needsValueUses), and a lean one carries no such site for
    // any language. Both are the same answer to the reader — nothing was measured — so both set the same bit.
    if( !valueUsesCaptured || !valueUsesArmedFor( ing.symbols[ subject ].lang ) )
    {
        out.unindexed = true;
        return out;
    }

    // the data definitions, by name — built once, looked up per ref, never iterated into output.
    HashMap<std::string, std::vector<NodeId>> byName;
    for( NodeId i = 0; i < ing.symbols.size(); ++i )
    {
        if( isReadCellKind( ing.symbols[i].kind ) )
        {
            byName[ ing.symbols[i].name ].push_back( i );
        }
    }
    if( byName.empty() )
    {
        return out;
    }
    // the names the subject's own body BINDS — a read of one of those is a local, not a cell (nonlocalstate.h's
    // same shadow test, over the same records).
    HashMap<std::string, char> locallyBound;
    for( const Binding& b : ing.bindings )
    {
        if( b.fromSymbol == subject && !isReceiverEvidenceKind( b.kind ) )
        {
            locallyBound[ b.var ] = 1;
        }
    }

    // def -> index into `rows`, so the two roles of one name in one body fold into one row with dir="rw".
    HashMap<std::string, std::uint32_t> seenDef;
    for( const Reference& ref : ing.references )
    {
        if( ref.fromSymbol != subject )
        {
            continue;
        }
        if( ref.role != RefRole::Read && ref.role != RefRole::Write )
        {
            continue;
        }
        if( isMemberAccessSite( ref ) )
        {
            continue;   // `o.x` / `this->x` names a FIELD, which is never in ing.symbols
        }
        if( locallyBound.find( std::string( ref.calleeName ) ) != locallyBound.end() )
        {
            continue;   // the body declares this name itself — a shadow, not a cell
        }
        const auto it = byName.find( std::string( ref.calleeName ) );
        if( it == byName.end() )
        {
            ++out.unnamedSites;   // a real read site whose name the index mints no data definition for — see the field
            continue;
        }
        const NodeId      def = it->second.front();   // lowest id: deterministic; amb= discloses the rest
        const std::string key = std::to_string( def );
        if( const auto seen = seenDef.find( key ); seen != seenDef.end() )
        {
            ReadCell& row = out.cells[ seen->second ];
            row.read  = row.read  || ref.role == RefRole::Read;
            row.write = row.write || ref.role == RefRole::Write;
            continue;
        }
        seenDef[ key ] = static_cast<std::uint32_t>( out.cells.size() );
        out.cells.push_back( ReadCell{ def, ref.fileId, ref.line,
                                       ref.role == RefRole::Read, ref.role == RefRole::Write,
                                       static_cast<std::uint32_t>( it->second.size() ) } );
    }

    std::sort( out.cells.begin(), out.cells.end(), [ & ]( const ReadCell& a, const ReadCell& b )
    {
        const Symbol& sa = ing.symbols[a.def];
        const Symbol& sb = ing.symbols[b.def];
        const std::string_view pa = sa.fileId < ing.files.size() ? std::string_view( ing.files[sa.fileId] ) : std::string_view();
        const std::string_view pb = sb.fileId < ing.files.size() ? std::string_view( ing.files[sb.fileId] ) : std::string_view();
        if( pa != pb )         { return pa < pb; }
        if( sa.line != sb.line ) { return sa.line < sb.line; }
        if( sa.name != sb.name ) { return sa.name < sb.name; }
        return a.def < b.def;
    } );
    return out;
}

// ONE computation, two serializations. The first spelling of these two functions each resolved the symbol, the
// root prefix, the declaration path and the site path for itself, and --quality-delta measured 317 B of clone
// between them — the dialect-twin defect every other section here avoids by computing once and spelling twice
// (packtask.h's own §L2 note). The values a row carries, resolved once:
struct ReadCellRow
{
    std::string_view kind;      // t=
    std::string_view name;      // n=
    std::string      declAt;    // p= — "path:line", root-relative
    std::string      siteAt;    // at= — the same, for the use site in this body
    std::string_view dir;       // dir= — r | w | rw
    std::uint32_t    defsOfName = 1;   // amb= when > 1
};

inline ReadCellRow readCellRowOf( const IngestResult& ing, const ReadCell& c, std::string_view rootArg )
{
    const Symbol&     s      = ing.symbols[ c.def ];
    const std::string prefix = rootArg.empty() ? std::string() : rw::sarif::rootPrefixOf( rootArg );
    const auto        at     = [ & ]( std::uint32_t fileId, std::uint32_t line ) -> std::string
    {
        const std::string_view rel = fileId >= ing.files.size() ? std::string_view()
                                   : rootArg.empty()            ? std::string_view( ing.files[fileId] )
                                                                : rw::sarif::rootRelativeUri( ing.files[fileId], prefix );
        return std::string( rel ) + ":" + std::to_string( line );
    };
    return ReadCellRow{ symTag( s.kind ), s.name, at( s.fileId, s.line ), at( c.siteFile, c.siteLine ),
                        c.read && c.write ? "rw" : c.write ? "w" : "r", c.defsOfName };
}

// One <v> row, escaped and root-relative like every other row in the bundle.
inline std::string readCellRowXml( const IngestResult& ing, const ReadCell& c, std::string_view rootArg, std::vector<char>& esc )
{
    const ReadCellRow r = readCellRowOf( ing, c, rootArg );
    std::string row = "<v t=\"";
    row.append( r.kind );
    row += "\" n=\"";
    row.append( escapeXml( r.name, esc ) );
    row += "\" p=\"";
    row.append( escapeXml( r.declAt, esc ) );
    row += "\" dir=\"";
    row.append( r.dir );
    row += "\" at=\"";
    row.append( escapeXml( r.siteAt, esc ) );
    row += '"';
    if( r.defsOfName > 1 )
    {
        row += " amb=\"";  row += std::to_string( r.defsOfName );  row += '"';
    }
    row += "/>";
    return row;
}

// The --json twin of one row, off the same resolved values.
inline std::string readCellRowJson( const IngestResult& ing, const ReadCell& c, std::string_view rootArg )
{
    const ReadCellRow r = readCellRowOf( ing, c, rootArg );
    std::string j = "{\"t\":\"" + std::string( r.kind ) + "\",\"n\":\"" + jsonStr( r.name )
                  + "\",\"p\":\"" + jsonStr( r.declAt ) + "\",\"dir\":\"" + std::string( r.dir )
                  + "\",\"at\":\"" + jsonStr( r.siteAt ) + "\"";
    if( r.defsOfName > 1 )
    {
        j += ",\"amb\":" + std::to_string( r.defsOfName );
    }
    j += '}';
    return j;
}

// ── the legend, in three ROWS-GATED clauses ──────────────────────────────────────────────────────────────────
// ONE combined constant rode every bundle at first, at 1,226 B, and packtaskcheck caught it: at
// --token-budget=2000 the bundle came out 243 B past its ceiling, because kPackTaskHeaderReserve is sized for the
// header the ceiling ladder cannot trim and the clause had just outgrown it. Trap #8 again — this prose is charged
// against the very ceiling it describes — and the fix is the one every other conditional clause here already uses
// (testmap.h's runHintClauseIfRows, packTaskPartnersLegend): say only what THIS answer needs.
//
// The split is by what the answer carries, so each clause is present exactly when its attributes are (G4):
//   VERDICT  coverage= and complete= ride every bundle, so this rides every bundle.
//   REASONS  the three present-only lists; one sentence covering all three, because telling them apart is the
//            point and a reader who meets one of them needs the contrast with the other two.
//   READS    the <reads> row keys, the population a zero must be read against, and reads_unnamed=.
inline constexpr std::string_view kCoverageVerdictLegend =
    "coverage= the requirement groups a row rides for (site=the ranked subject, callers=its 1-hop callers, "
    "tests=a test reaching it, reads=the non-local data its body reads); complete=1 only when all four do, not "
    "merely a spent budget; a group absent from coverage= is named by one of coverage_none=/coverage_unindexed=/"
    "coverage_cut=, which partition the rest, each group once. ";
inline constexpr std::string_view kCoverageReasonLegend =
    "Those three do NOT mean the same thing: coverage_none= ripwire looked and nothing qualified (none found, "
    "never none exists); coverage_unindexed= it cannot be computed here, so no zero was measured (reads: "
    "read/write sites are captured for C++, ObjC and Python only); coverage_cut= rows exist and the share seated "
    "none (raise token-budget). ";
inline constexpr std::string_view kCoverageReadsLegend =
    "reads <v t= n= p= dir=r|w|rw at=>: the data definition, p= its declaration, dir= what THIS body's own sites "
    "do (never its callees'), at= one of them, amb=K K definitions share the name. The rows are the definitions "
    "the index mints: Python module-level bindings, C++/ObjC namespace-scope constants. A plain mutable C++ "
    "global, an object-like #define and a JSON key are minted as no definition, so reads of them are in no row "
    "and reads_unnamed=N counts those sites; a body with such sites and no row reads unindexed, never none. ";

// Every clause rides an XML comment, so none of them may contain "--" (the rule its siblings in packtask.h carry).
static_assert( kCoverageVerdictLegend.find( "--" ) == std::string_view::npos
             && kCoverageReasonLegend.find( "--" ) == std::string_view::npos
             && kCoverageReadsLegend.find( "--" ) == std::string_view::npos,
               "the coverage clauses ride an XML comment: no \"--\"" );

// What THIS answer owes: the verdict always, the reason sentence exactly when a reason list rides, the reads
// sentence exactly when a <reads> row or reads_unnamed= rides. Composed (not one of eight constants) for the same
// reason runHintClauseIfRows composes: the combinations are independent and the caller owns the resulting string.
inline std::string coverageLegendFor( const CoverageVerdict& v, bool readsRows, bool readsUnnamed )
{
    std::string c( kCoverageVerdictLegend );
    if( !v.noneFound.empty() || !v.unindexed.empty() || !v.budgetCut.empty() )
    {
        c.append( kCoverageReasonLegend );
    }
    if( readsRows || readsUnnamed )
    {
        c.append( kCoverageReadsLegend );
    }
    return c;
}

// A partitioned answer's outer legend states every clause ONCE for all N slices (partition.h), because the slices
// carry no legend of their own and the outer document cannot know which of them will need which sentence.
inline std::string coverageLegendAll()
{
    return std::string( kCoverageVerdictLegend ) + std::string( kCoverageReasonLegend ) + std::string( kCoverageReadsLegend );
}

}   // namespace rw
