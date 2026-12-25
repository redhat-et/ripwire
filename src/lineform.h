// lineform.h — `--format=lines` (lane FORMAT-LINES, owner 12-06): ONE line grammar for the answers of the ten row verbs
// (--for, --callers/--callees, --defs, --impact, --uses, --grep, --exemplar, --quality-delta, --test-gate, --expand), for a
// caller that reads ripwire from a script rather than as a page.
//
// WHY. Each verb spells the same facts its own way: a location is p="f:l", p= plus l=, <f p> plus <hit l>, or p= l= e=; a name is
// n=, sym=, in_id= or in= (which also means fan-in). --json covers six of the ten and is a per-verb twin of the XML attributes, so a
// script still meets ten shapes. Stage 0 (ORCH script-output RESULT.md) converted all ten verbs on three repos by hand into one
// grammar at a median 0.35x of the page's bytes.
//
// THE FORM. Every line is one of
//   #VERB k=v ...                    line 1: the answer's root facts (counts, paging state, set=, stop=WORD); VERB from schema=
//   #NAME k=v ...                    a section's facts (<sigs shown= total=>, <name q= set=>, <act read=> ...), where it opens
//   LOC SYM ROLE [k=v ...] [| TEXT]  one record per result row
//   <TAB>line                        the body text of the record above (a served body, a hit's further lines)
//   #also NAME ARGV                  a follow-up other than the root's next= (rows_next, all_next, sigs_next, a section's next=)
//   #next ARGV                       the root's next=, always the last line when the page has one
// LOC is path:L-E for a definition, path:L for a site (a call, a use, a hit) and path for a file. Where the page has no end line
// the index's span is looked up (noteSpans); when none is known the record says path:L, never an invented end. SYM is the leaf name
// (a file row: the comma list of its names), or `-`. ROLE is one of def caller callee reach file importer use:KIND hit declined test
// untested exemplar body skip reg:KIND imp:KIND, or row:NAME for any other located row. A value holding a space, a tab, a quote
// or nothing is "quoted" with \" \\ \n \t escapes. An ARGV whose verb takes --format=lines keeps it.
//
// WHERE IT RUNS. Last, on the finished bytes of the page (main.cpp finishMainRun captures stdout around the whole run, the compact
// legend, the stop page and every other post-pass included), so the default page is the same page byte for byte and the records
// are read off exactly what the page served: the same rows, the same caps, the same paging. Dropped: the legend comments, the
// resolver gauges and the per-row decoration (kDropped); the page and --json keep them.
#pragma once

#include "infra/jsonesc.h"   // jsonesc::appendUtf8 — a numeric character reference's bytes
#include "infra/namesplit.h" // namesplit::afterLast / trimTrailing
#include "infra/sortutil.h"  // sortutil::lowerBound / equalRange — the house ordered search (searchcallcheck)
#include "forrowlines.h"   // rowsAsElements — a --for page's line-form <sigs>/<tail> back as elements
#include "model.h"         // IngestResult / Symbol — the definition spans
#include "sarif.h"         // rootRelativeUri / rootPrefixOf — a span's path as the page prints it
#include "docparse.h"      // docparse::detail::readWholeFile — the canonical whole-file read (lexical.h lexicalScanText says why)
#include "serialize.h"     // mayCarryEndLine — which definitions carry a trusted end (defEndLine's rule)
#include "infra/strkern.h"   // isAscii* — the C-locale byte classes

#include <algorithm>
#include <array>
#include <charconv>
#include <climits>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rw::lineform
{

// ── THE SPANS: every definition's first line and end byte by its path as the page prints it, recorded while the index is alive (the
// encoder runs after the verb returned and its ingest is gone). The end LINE is the one --defs and --for print as e= (serialize.h
// defEndLine: the line of the definition's last byte, read from the file), computed for the files a record names only. Sorted
// vectors, the house idiom.
struct Span
{
    std::uint32_t pathIx = 0, line = 0, endByte = 0;
    std::string   name;
};
struct SpanTable
{
    std::vector<std::string> paths;       // sorted, unique: as the page prints them
    std::vector<std::string> diskPaths;   // parallel to paths: where the index read them (model.h diskPath)
    std::vector<Span>        spans;       // sorted by (pathIx, line)
    std::uint32_t            textIx = UINT32_MAX;   // the file `text` holds
    std::string              text;
    bool                     textRead = false;
};
inline SpanTable& spanTable()
{
    static SpanTable table;
    return table;
}

// `roots`: the run's root arguments. A path is spelled as the row verbs spell p= (verbs_navigate.h chRootPrefix): relative to the one
// root of a single-root run, the indexed path otherwise.
inline void noteSpans( const IngestResult& ing, const std::vector<std::string_view>& roots )
{
    SpanTable&        t          = spanTable();
    const bool        singleRoot = ing.realPaths.empty() && roots.size() == 1;
    const std::string prefix     = singleRoot ? sarif::rootPrefixOf( roots[ 0 ] ) : std::string();
    std::vector<std::pair<std::string, std::string>> shown( ing.files.size() );   // (as printed, as read)
    for( std::size_t f = 0; f < ing.files.size(); ++f )
    {
        shown[ f ] = { std::string( singleRoot ? sarif::rootRelativeUri( ing.files[ f ], prefix ) : std::string_view( ing.files[ f ] ) ),
                       diskPath( ing, std::uint32_t( f ) ) };
    }
    std::vector<std::pair<std::string, std::string>> sorted = shown;
    std::ranges::sort( sorted );
    sorted.erase( std::ranges::unique( sorted, {}, &std::pair<std::string, std::string>::first ).begin(), sorted.end() );
    t.paths.clear();
    t.diskPaths.clear();
    for( auto& [ printed, read ] : sorted ) { t.paths.push_back( std::move( printed ) ); t.diskPaths.push_back( std::move( read ) ); }
    t.spans.clear();
    t.spans.reserve( ing.symbols.size() );
    for( const Symbol& s : ing.symbols )
    {
        if( !mayCarryEndLine( s ) || s.fileId >= shown.size() ) { continue; }   // no trusted span: the record keeps path:L
        const auto at = rw::sortutil::lowerBound( t.paths, shown[ s.fileId ].first );
        t.spans.push_back( { std::uint32_t( at - t.paths.begin() ), s.line, s.endByte, s.name } );
    }
    std::ranges::sort( t.spans, []( const Span& a, const Span& b ) { return a.pathIx != b.pathIx ? a.pathIx < b.pathIx : a.line < b.line; } );
}

// The line of `s`'s last byte in its file as it is on disk now (defEndLine's rule), or 0: unknown.
inline std::uint32_t endLineOf( const Span& s )
{
    SpanTable& t = spanTable();
    if( t.textIx != s.pathIx )
    {
        t.textIx   = s.pathIx;
        std::optional<std::string> bytes = docparse::detail::readWholeFile( t.diskPaths[ s.pathIx ] );
        t.textRead = bytes.has_value();
        t.text     = bytes ? std::move( *bytes ) : std::string();
    }
    if( !t.textRead || s.endByte == 0 || s.endByte > t.text.size() ) { return 0; }
    const auto end = std::uint32_t( std::count( t.text.begin(), t.text.begin() + ( s.endByte - 1 ), '\n' ) + 1 );
    return end >= s.line ? end : 0;
}

// The spans recorded for `path` (empty when the path or the table is unknown).
inline std::span<const Span> spansOf( std::string_view path )
{
    const SpanTable& t  = spanTable();
    const auto       at = rw::sortutil::lowerBound( t.paths, path );
    if( at == t.paths.end() || *at != path ) { return {}; }
    const auto ix    = std::uint32_t( at - t.paths.begin() );
    const auto range = rw::sortutil::equalRange( t.spans, ix, {}, &Span::pathIx );
    return { range.begin(), range.end() };
}

// The one end every candidate agrees on, else 0. Only the candidates called `name` count when any is.
inline std::uint32_t agreedEnd( std::span<const Span> candidates, std::string_view name )
{
    const bool    anyNamed = std::ranges::any_of( candidates, [ & ]( const Span& s ) { return s.name == name; } );
    std::uint32_t end      = 0;
    for( const Span& s : candidates )
    {
        if( anyNamed && s.name != name ) { continue; }
        const std::uint32_t e = endLineOf( s );
        if( e == 0 || ( end != 0 && e != end ) ) { return 0; }   // unknown, or two spans start on this line and disagree
        end = e;
    }
    return end;
}

// The end line of the definition starting at path:line (named `name` when several start there), or 0: unknown.
inline std::uint32_t endOf( std::string_view path, std::uint32_t line, std::string_view name )
{
    const std::span<const Span> file  = spansOf( path );
    const auto                  range = rw::sortutil::equalRange( file, line, {}, &Span::line );
    return agreedEnd( { range.begin(), range.end() }, name );
}

// The [line, end] of the ONE definition of `name` in `path`, or nullopt (none, several, or no known end).
inline std::optional<std::pair<std::uint32_t, std::uint32_t>> spanByName( std::string_view path, std::string_view name )
{
    const Span* found = nullptr;
    for( const Span& s : spansOf( path ) )
    {
        if( s.name != name ) { continue; }
        if( found != nullptr ) { return std::nullopt; }
        found = &s;
    }
    const std::uint32_t end = found != nullptr ? endLineOf( *found ) : 0;
    return end != 0 ? std::optional( std::pair{ found->line, end } ) : std::nullopt;
}

// ── THE READER: the page's elements as a small tree (comments dropped, CDATA and text joined and unescaped). The page is
// well-formed XML (G4), so a document this cannot read is passed through unchanged by encode().
struct Node
{
    std::string                                      name;
    std::vector<std::pair<std::string, std::string>> attrs;
    std::string                                      text;   // the element's own text, its children's excluded
    std::vector<Node>                                kids;
    [[nodiscard]] const std::string* attr( std::string_view k ) const
    {
        const auto it = std::ranges::find( attrs, k, &std::pair<std::string, std::string>::first );
        return it == attrs.end() ? nullptr : &it->second;
    }
};

// One entity at the start of `v` (which begins with '&'): its bytes onto `out` and its length, or 0 when it is not one.
inline std::size_t readEntity( std::string_view v, std::string& out )
{
    static constexpr std::array<std::pair<std::string_view, char>, 5> kNamed{ { { "&amp;", '&' }, { "&lt;", '<' }, { "&gt;", '>' }, { "&quot;", '"' }, { "&apos;", '\'' } } };
    for( const auto& [ spelled, raw ] : kNamed )
    {
        if( v.starts_with( spelled ) ) { out += raw; return spelled.size(); }
    }
    const std::size_t semi = v.find( ';' );
    if( !v.starts_with( "&#" ) || semi == std::string_view::npos || semi < 3 ) { return 0; }
    const bool          hex = v[ 2 ] == 'x' || v[ 2 ] == 'X';
    std::uint32_t       cp  = 0;
    const char* const   b   = v.data() + ( hex ? 3 : 2 );
    const auto [ e, ec ]    = std::from_chars( b, v.data() + semi, cp, hex ? 16 : 10 );
    if( ec != std::errc() || e != v.data() + semi ) { return 0; }
    jsonesc::appendUtf8( out, cp );
    return semi + 1;
}

inline std::string unescape( std::string_view v )
{
    std::string out;
    out.reserve( v.size() );
    for( std::size_t i = 0; i < v.size(); )
    {
        const std::size_t used = v[ i ] == '&' ? readEntity( v.substr( i ), out ) : 0;
        if( used == 0 ) { out += v[ i ]; }
        i += used == 0 ? 1 : used;
    }
    return out;
}

class Reader
{
public:
    explicit Reader( std::string_view doc ) : doc_( doc ) {}

    // The top-level elements, or nullopt when the bytes are not the XML this reads.
    std::optional<std::vector<Node>> roots()
    {
        std::vector<Node> out;
        while( skipInert() )
        {
            if( at_ >= doc_.size() ) { return out; }
            if( doc_[ at_ ] != '<' ) { return std::nullopt; }   // text outside an element: not a page
            std::optional<Node> n = element();
            if( !n ) { return std::nullopt; }
            out.push_back( std::move( *n ) );
        }
        return std::nullopt;
    }

private:
    // Past whitespace, comments and processing instructions; false on an unterminated one.
    bool skipInert()
    {
        for( ;; )
        {
            while( at_ < doc_.size() && rowlines::isSpaceByte( doc_[ at_ ] ) ) { ++at_; }
            const std::string_view rest  = doc_.substr( at_ );
            const std::string_view close = rest.starts_with( "<!--" ) ? "-->" : rest.starts_with( "<?" ) ? "?>" : "";
            if( close.empty() ) { return true; }
            const std::size_t e = doc_.find( close, at_ );
            if( e == std::string_view::npos ) { return false; }
            at_ = e + close.size();
        }
    }

    bool readAttrs( Node& n )
    {
        for( ;; )
        {
            while( at_ < doc_.size() && rowlines::isSpaceByte( doc_[ at_ ] ) ) { ++at_; }
            const std::size_t ne = rowlines::nameEnd( doc_, at_ );
            if( ne == at_ ) { return true; }
            if( doc_.compare( ne, 2, "=\"" ) != 0 ) { return false; }
            const std::size_t q = doc_.find( '"', ne + 2 );
            if( q == std::string_view::npos ) { return false; }
            n.attrs.emplace_back( std::string( doc_.substr( at_, ne - at_ ) ), unescape( doc_.substr( ne + 2, q - ne - 2 ) ) );
            at_ = q + 1;
        }
    }

    // The content up to `</name>`: text, CDATA, comments and child elements.
    bool readContent( Node& n )
    {
        for( ;; )
        {
            const std::size_t lt = doc_.find( '<', at_ );
            if( lt == std::string_view::npos ) { return false; }
            n.text += unescape( doc_.substr( at_, lt - at_ ) );
            at_ = lt;
            const std::string_view rest = doc_.substr( at_ );
            if( rest.starts_with( "</" ) )
            {
                const std::size_t gt = doc_.find( '>', at_ );
                if( gt == std::string_view::npos ) { return false; }
                at_ = gt + 1;
                return true;
            }
            if( !readNonText( n, rest ) ) { return false; }
        }
    }

    bool readNonText( Node& n, std::string_view rest )
    {
        if( rest.starts_with( "<![CDATA[" ) )
        {
            const std::size_t e = doc_.find( "]]>", at_ + 9 );
            if( e == std::string_view::npos ) { return false; }
            n.text.append( doc_.substr( at_ + 9, e - at_ - 9 ) );
            at_ = e + 3;
            return true;
        }
        if( rest.starts_with( "<!--" ) || rest.starts_with( "<?" ) ) { return skipInert(); }
        std::optional<Node> kid = element();
        if( !kid ) { return false; }
        n.kids.push_back( std::move( *kid ) );
        return true;
    }

    std::optional<Node> element()
    {
        const std::size_t ne = rowlines::nameEnd( doc_, at_ + 1 );
        if( ne == at_ + 1 ) { return std::nullopt; }
        Node n;
        n.name = std::string( doc_.substr( at_ + 1, ne - at_ - 1 ) );
        at_    = ne;
        if( !readAttrs( n ) ) { return std::nullopt; }
        if( doc_.compare( at_, 2, "/>" ) == 0 ) { at_ += 2; return n; }
        if( at_ >= doc_.size() || doc_[ at_ ] != '>' ) { return std::nullopt; }
        ++at_;
        return readContent( n ) ? std::optional<Node>( std::move( n ) ) : std::nullopt;
    }

    std::string_view doc_;
    std::size_t      at_ = 0;
};

// ── THE WRITER.
// The attributes no record or # line carries: the schema and root, the resolver gauges, pricing and route decoration, the row
// decoration a script reads from the page or --json (cx/churn/amp/sc/doc), and the ones a record spells in LOC/SYM/TEXT instead.
inline constexpr std::array<std::string_view, 32> kDropped{ "schema", "root", "graph_ambiguous", "graph_unresolved", "graph_unindexed",
    "pr_iters", "est_tokens", "budget_bytes", "bundle", "route", "margin_pct", "body_form", "reason", "topk_default",
    "mode", "rseq", "p", "l", "e", "n", "sym", "in_id", "sig", "cx", "churn", "amp", "sc", "sel", "lang", "pure", "ix", "parse_degraded" };
inline constexpr std::array<std::string_view, 3> kRootRowFacts{ "in", "ccx", "tested" };   // an exemplar root's own row facts

inline constexpr std::string_view kBlanks = " \t\r\n\f\v";

// A bare token, or the value "quoted" when it holds a space, a tab, a newline or a quote, or is empty.
inline void appendToken( std::string& out, std::string_view v )
{
    if( !v.empty() && v.find_first_of( " \t\n\r\"" ) == std::string_view::npos ) { out.append( v ); return; }
    out += '"';
    for( const char c : v )
    {
        if( c == '"' || c == '\\' ) { out += '\\'; out += c; }
        else if( c == '\n' ) { out.append( "\\n" ); }
        else if( c == '\t' ) { out.append( "\\t" ); }
        else if( c != '\r' ) { out += c; }
    }
    out += '"';
}

inline bool isNextAttr( std::string_view k ) { return k == "next" || k.ends_with( "_next" ); }

// The verbs --format=lines serves, as their flags start an ARGV.
inline constexpr std::array<std::string_view, 12> kLineVerbs{ "--for=", "--callers=", "--callees=", "--defs=", "--impact=", "--uses=",
    "--grep=", "--regex=", "--exemplar=", "--quality-delta", "--test-gate", "--expand=" };

// A follow-up ARGV that keeps the form: a columnar ask becomes a lines ask; a verb the form serves gains --format=lines and loses
// any --legend= the page spelled (a cut grep page's next= asks --legend=compact; the form serves no legend and refuses one).
inline std::string lineArgv( std::string_view argv )
{
    std::string out( argv );
    for( std::size_t at = out.find( " --legend=" ); at != std::string::npos; at = out.find( " --legend=", at ) )
    {
        out.erase( at, std::min( out.find( ' ', at + 1 ), out.size() ) - at );
    }
    constexpr std::string_view kColumnar = " --format=columnar";
    if( const std::size_t at = out.find( kColumnar ); at != std::string::npos ) { return out.replace( at, kColumnar.size(), " --format=lines" ); }
    const bool served = std::ranges::any_of( kLineVerbs, [ & ]( std::string_view v ) { return argv.starts_with( v ); } );
    return served && out.find( "--format=lines" ) == std::string::npos ? out + " --format=lines" : out;
}

// A line number as the page spells it, or 0.
inline std::uint32_t lineNumber( std::string_view v ) noexcept
{
    std::uint32_t n = 0;
    const auto [ end, ec ] = std::from_chars( v.data(), v.data() + v.size(), n );
    return ec == std::errc() && end == v.data() + v.size() ? n : 0;
}

// A --for file-page row (`<f p= n="26" sym="a,b,c"/>`): n= is its symbol COUNT and sym= its names, where elsewhere n= is a name.
inline bool symbolCount( const Node& n )
{
    const std::string* const count = n.attr( "n" );
    return count != nullptr && n.attr( "sym" ) != nullptr && !count->empty() && std::ranges::all_of( *count, []( char c ) { return strkern::isAsciiDigit( c ); } );
}

// The leaf of a scoped id (`file::scope::name` → name).
inline std::string_view leafOf( std::string_view id ) { return namesplit::afterLast( id, "::" ); }

// The verb a root names: schema="ripwire.X/v1" → X, else the element's name.
inline std::string verbOf( const Node& root )
{
    const std::string* const schema = root.attr( "schema" );
    if( schema == nullptr || !schema->starts_with( "ripwire." ) ) { return root.name; }
    const std::string_view s( *schema );
    return std::string( s.substr( 8, std::min( s.find( '/' ), s.size() ) - 8 ) );
}

struct RoleRule
{
    std::string_view verb, element, role;   // verb "*": any verb
};
// What a located element is in each answer. A role ending in ':' takes the row's own kind (role=/kind=) after it.
inline constexpr std::array<RoleRule, 29> kRoles{ {
    { "callers", "s", "caller" }, { "callees", "s", "callee" }, { "*", "def", "def" }, { "defs", "d", "def" },
    { "impact", "s", "reach" }, { "impact", "rf", "file" }, { "impact", "f", "importer" }, { "impact", "t", "reach" },
    { "uses", "u", "use:" }, { "grep", "hit", "hit" }, { "*", "dc", "declined" }, { "exemplar", "exemplar", "exemplar" },
    { "*", "b", "body" }, { "*", "c", "callee" }, { "quality-delta", "r", "reg:" }, { "quality-delta", "i", "imp:" },
    { "test-gate", "u", "untested" }, { "test-gate", "t", "test" }, { "for", "d", "def" }, { "for", "t", "file" },
    { "for", "skip", "skip" }, { "grep", "f", "" }, { "callers", "dc", "declined" }, { "callees", "dc", "declined" },
    { "uses", "dc", "declined" }, { "impact", "dc", "declined" },
    { "for", "h", "hop" }, { "for", "y", "sym" }, { "quality-delta", "sa", "stale:" },
} };

// The role of `n` in a `verb` answer: "" for a section (no location of its own), else its role.
inline std::string roleOf( std::string_view verb, const Node& n )
{
    for( const RoleRule& r : kRoles )
    {
        if( ( r.verb != verb && r.verb != "*" ) || r.element != n.name ) { continue; }
        if( !r.role.ends_with( ':' ) ) { return std::string( r.role ); }
        const std::string* const kind = n.attr( r.role == "use:" ? "role" : "kind" );
        return std::string( r.role ) + ( kind != nullptr ? *kind : std::string( "-" ) );
    }
    return n.attr( "p" ) != nullptr ? "row:" + n.name : std::string();
}

// ── one row's parts: its location, its text. Free functions over the page's Node, so the Encoder below is the walk alone.
inline std::string factValue( std::string_view k, std::string_view v )
{
    std::string out( v );
    if( k == "stop" ) { out = out.substr( 0, std::min( out.find( ':' ), out.size() ) ); }   // the word; its sentence is the page's
    if( k == "sites_at" ) { std::ranges::replace( out, ' ', ',' ); }
    return out;
}

// What a LOC is built from: the row's path, its L and E as the page spells them (either may be empty), its name, and whether it
// is a definition (whose E the index may supply) or a site.
struct LocAsk
{
    std::string_view path, line, end, name;
    bool             definition = true;
};

// path[:L[-E]]: E from the page, else the index's span of the definition `name` starting at L (sites have none).
inline void appendLoc( std::string& out, const LocAsk& ask )
{
    const auto [ path, line, end, name, definition ] = ask;
    std::string   loc( path );
    std::uint32_t l = lineNumber( line ), e = lineNumber( end );
    if( l != 0 && e == 0 && definition ) { e = endOf( path, l, name ); }
    if( l == 0 && definition && !name.empty() && name != "-" )
    {
        if( const auto span = spanByName( path, name ) ) { l = span->first; e = span->second; }
    }
    if( l != 0 ) { loc += ":" + std::to_string( l ); }
    if( l != 0 && e >= l ) { loc += "-" + std::to_string( e ); }
    appendToken( out, loc.empty() ? std::string( "-" ) : loc );   // a row with no location of its own (a stale ack the tree no longer names)
}

// Where a row is: its p= ("f:l" or "f" with l=/e=), else the enclosing file and its l=.
struct Where
{
    std::string path, line, end;
};

inline Where whereOf( const Node& n, std::string_view enclosing )
{
    const std::string* const p = n.attr( "p" );
    const std::string* const l = n.attr( "l" );
    const std::string* const e = n.attr( "e" );
    const std::string* const at  = n.attr( "at" );
    const std::string* const sym = n.attr( "sym" );
    const bool fileRow = p == nullptr && at != nullptr && *at == "file" && sym != nullptr;   // a quality-delta file-scope row: sym= is the file
    Where w{ p != nullptr ? *p : fileRow ? *sym : std::string( enclosing ), l != nullptr ? *l : std::string(), e != nullptr ? *e : std::string() };
    const std::size_t colon = w.path.rfind( ':' );
    const bool lineSuffix = l == nullptr && colon != std::string::npos && colon + 1 < w.path.size()
                         && std::ranges::all_of( w.path.substr( colon + 1 ), []( char c ) { return strkern::isAsciiDigit( c ); } );
    if( lineSuffix ) { w.line = w.path.substr( colon + 1 ); w.path.resize( colon ); }
    return w;
}

// A site row (a call, a use, a hit, a declined call): its LOC is path:L, never a span.
inline bool isSite( std::string_view role ) { return role.starts_with( "use:" ) || role == "hit" || role == "declined"; }

// A --for pointer row whose sym= spells its span, `L-E NAME` (the whole answer's sigs rows): the span moves into the location.
inline void spannedPointer( Where& w, std::string& sym )
{
    const std::size_t dash = sym.find( '-' ), space = sym.find( ' ' );
    if( dash == std::string::npos || space == std::string::npos || dash > space || !w.line.empty() ) { return; }
    const std::string_view first( sym.data(), dash ), last( sym.data() + dash + 1, space - dash - 1 );
    if( lineNumber( first ) == 0 || lineNumber( last ) == 0 ) { return; }
    w.line = std::string( first );
    w.end  = std::string( last );
    sym    = sym.substr( space + 1 );
}

// A served body's last line: its first line plus the lines it spans.
inline std::string bodyEnd( std::string_view line, std::string_view body )
{
    const std::uint32_t l = lineNumber( line );
    std::string_view b = body;
    while( b.ends_with( '\n' ) ) { b.remove_suffix( 1 ); }
    return l == 0 ? std::string() : std::to_string( l + std::uint32_t( std::ranges::count( b, '\n' ) ) );
}

// `| TEXT` (a signature, a hit's line), or a body's lines TAB-prefixed; the newline that ends the record.
inline void appendText( std::string& rec, const Node& n )
{
    const std::string* const sig  = n.attr( "sig" );
    std::string_view         text = sig != nullptr ? std::string_view( *sig ) : std::string_view( n.text );
    if( n.name == "hit" )   // a hit's line without its indentation and trailing blanks
    {
        text = namesplit::trimTrailing( text, kBlanks );
        text.remove_prefix( std::min( text.find_first_not_of( kBlanks ), text.size() ) );
    }
    if( n.name != "b" && !text.empty() )
    {
        const std::size_t nl = std::min( text.find( '\n' ), text.size() );
        rec.append( " | " ).append( text.substr( 0, nl ) );
        text.remove_prefix( std::min( nl + 1, text.size() ) );
    }
    rec += '\n';
    while( text.ends_with( '\n' ) ) { text.remove_suffix( 1 ); }
    for( std::string_view rest = text; !rest.empty(); )
    {
        const std::size_t nl = std::min( rest.find( '\n' ), rest.size() );
        rec.append( "\t" ).append( rest.substr( 0, nl ) ).append( "\n" );
        rest.remove_prefix( std::min( nl + 1, rest.size() ) );
    }
}

class Encoder
{
public:
    // The lines for one top-level element.
    void root( const Node& r )
    {
        verb_        = verbOf( r );
        const std::string* const of = r.attr( "of" );
        subject_     = of != nullptr ? *of : std::string();
        depth_.clear();
        isRootLevel_ = true;
        std::string head  = "#" + verb_;
        const bool  isRow = roleOf( verb_, r ) == "exemplar";
        appendFacts( head, r, isRow ? Facts::RootOfRow : Facts::Section );
        isRootLevel_ = false;
        out_.append( head ).append( "\n" );
        if( isRow ) { record( r, "exemplar", {} ); }
        for( const Node& k : r.kids ) { walk( k, {} ); }
        for( const std::string& a : also_ ) { out_.append( a ).append( "\n" ); }
        if( const std::string* const next = r.attr( "next" ) ) { out_.append( "#next " ).append( lineArgv( *next ) ).append( "\n" ); }
        also_.clear();
    }
    [[nodiscard]] std::string& text() { return out_; }
    [[nodiscard]] std::size_t  records() const { return records_; }

private:
    enum class Facts { Section, RootOfRow, Row };

    // The kept k=v of `n` onto `line`; each next= / *_next= goes to the #also list (a root's own next= is #next, written last).
    void appendFacts( std::string& line, const Node& n, Facts facts )
    {
        for( const auto& [ k, v ] : n.attrs )
        {
            if( !keepFact( n, k, v, facts ) ) { continue; }
            if( isNextAttr( k ) && facts != Facts::Row )
            {
                if( k != "next" || !isRootLevel_ ) { also_.push_back( "#also " + alsoName( n, k ) + " " + lineArgv( v ) ); }
                continue;
            }
            line += ' ';
            line.append( k == "sites_at" ? "at" : k ).append( "=" );
            appendToken( line, factValue( k, v ) );
        }
    }

    bool keepFact( const Node& n, std::string_view k, std::string_view v, Facts facts ) const
    {
        if( k == "n" && symbolCount( n ) ) { return true; }   // a --for file row's n= counts its symbols; its names are SYM
        const bool rootRowFact = std::ranges::find( kRootRowFacts, k ) != kRootRowFacts.end();
        if( facts == Facts::RootOfRow && rootRowFact ) { return false; }       // on the exemplar record instead
        if( facts == Facts::Row && n.name == verb_ ) { return rootRowFact; }   // the exemplar record: its row facts only
        if( std::ranges::find( kDropped, k ) != kDropped.end() ) { return false; }
        if( k == "class" && v == "source" ) { return false; }
        if( ( k == "role" && verb_ == "uses" ) || ( k == "kind" && verb_ == "quality-delta" && facts == Facts::Row ) ) { return false; }   // in ROLE
        return !( k == "in" && ( n.name == "hit" || n.name == "dc" ) );   // the enclosing symbol, written as SYM
    }

    std::string alsoName( const Node& n, std::string_view k ) const
    {
        return isRootLevel_ || k != "next" ? std::string( k ) : n.name;   // a section's own next= is named after the section
    }

    // `n` and its subtree. `path`: the nearest enclosing located file (a hit's <f p=>, a callee's <b p=>).
    void walk( const Node& n, std::string_view path )
    {
        const std::string role = roleOf( verb_, n );
        if( role.empty() ) { section( n ); }
        else if( n.name == "t" && verb_ == "impact" ) { reachTail( n ); }
        else { record( n, role, path ); }
        const std::string kidPath = n.attr( "p" ) != nullptr ? whereOf( n, path ).path : std::string( path );
        for( const Node& k : n.kids ) { walk( k, kidPath ); }
    }

    void section( const Node& n )
    {
        std::string line = "#" + n.name;
        appendFacts( line, n, Facts::Section );
        if( line.size() > n.name.size() + 1 ) { out_.append( line ).append( "\n" ); }
    }

    // An impact <t p= sym="name:L,…"> row: one reach record per name it lists.
    void reachTail( const Node& n )
    {
        const std::string* const p = n.attr( "p" );
        const std::string* const syms = n.attr( "sym" );
        if( p == nullptr || syms == nullptr ) { return; }
        for( std::string_view rest( *syms ); !rest.empty(); )
        {
            const std::size_t      comma = std::min( rest.find( ',' ), rest.size() );
            const std::string_view item  = rest.substr( 0, comma );
            const std::size_t      colon = item.rfind( ':' );
            const std::string_view name  = colon == std::string_view::npos ? item : item.substr( 0, colon );
            const std::string_view line  = colon == std::string_view::npos ? std::string_view() : item.substr( colon + 1 );
            std::string            rec;
            appendLoc( rec, { *p, line, {}, name, true } );
            rec += ' ';
            appendToken( rec, name );
            rec.append( " reach\n" );
            out_.append( rec );
            ++records_;
            rest.remove_prefix( std::min( comma + 1, rest.size() ) );
        }
    }

    // The row's name; a <def> group row names the answer's subject (of=), which it defines.
    std::string symOf( const Node& n ) const
    {
        const std::string* const at = n.attr( "at" );
        if( n.attr( "p" ) == nullptr && at != nullptr && *at == "file" ) { return "-"; }   // its sym= is its LOC
        if( symbolCount( n ) ) { return *n.attr( "sym" ); }                                // a --for file row: sym= names, n= counts
        for( const std::string_view k : { "n", "sym", "in_id", "in" } )
        {
            if( k == "in" && n.name != "hit" && n.name != "dc" ) { continue; }
            if( const std::string* const v = n.attr( k ) ) { return std::string( k == "n" ? std::string_view( *v ) : leafOf( *v ) ); }
        }
        return n.name == "def" && !subject_.empty() ? std::string( leafOf( subject_ ) ) : std::string( "-" );
    }

    void record( const Node& n, std::string_view role, std::string_view enclosing )
    {
        Where       w   = whereOf( n, enclosing );
        std::string sym = symOf( n );
        if( n.name == "t" ) { spannedPointer( w, sym ); }
        if( role == "file" && n.name == "t" && sym.find( ',' ) == std::string::npos ) { role = "def"; }   // a one-name pointer row: a definition
        std::string rec;
        std::string end = w.end;
        if( n.name == "b" && end.empty() && endOf( w.path, lineNumber( w.line ), sym ) == 0 )
        {
            end = bodyEnd( w.line, n.text );   // no definition starts there (a NAME:START-END slice): the lines the body spans
        }
        appendLoc( rec, { w.path, w.line, end, sym, !isSite( role ) && role != "file" && role != "importer" && role != "test" } );
        rec += ' ';
        appendToken( rec, sym );
        rec += ' ';
        rec.append( role );
        appendFacts( rec, n, Facts::Row );
        if( w.line.find( ',' ) != std::string::npos ) { rec.append( " lines=" ).append( w.line ); }   // several candidate definitions: no one L
        appendDepth( rec, n );
        appendText( rec, n );
        out_.append( rec );
        ++records_;
    }

    // An impact reach row's d=: the page spells it where it changes (graph.h depthRunAttrXml), every record carries it.
    void appendDepth( std::string& rec, const Node& n )
    {
        if( verb_ != "impact" || n.name != "s" ) { return; }
        if( const std::string* const d = n.attr( "d" ) ) { depth_ = *d; return; }
        if( !depth_.empty() ) { rec.append( " d=" ).append( depth_ ); }
    }

    std::string              out_;
    std::string              verb_;
    std::string              subject_;   // the root's of=
    std::string              depth_;     // the last impact d= seen
    std::vector<std::string> also_;
    std::size_t              records_     = 0;
    bool                     isRootLevel_ = true;
};

// What encode() made of a page.
struct Encoded
{
    std::string text;
    bool        encoded = false;   // false: the bytes were not a page this reads, and `text` is them unchanged
    std::size_t records = 0;
};

// The finished page `doc` in the line form. A --for page's line-form rows are read back as elements first (rowsAsElements), so
// one reader serves every verb.
inline Encoded encode( std::string_view doc )
{
    std::string_view head = doc;
    while( !head.empty() && rowlines::isSpaceByte( head.front() ) ) { head.remove_prefix( 1 ); }
    const std::string asElements = head.starts_with( "<ctx" ) ? rowlines::rowsAsElements( head ) : std::string( doc );
    std::optional<std::vector<Node>> roots = Reader( asElements ).roots();
    if( !roots || roots->empty() ) { return { std::string( doc ), false, 0 }; }
    Encoder enc;
    for( const Node& r : *roots ) { enc.root( r ); }
    return { std::move( enc.text() ), true, enc.records() };
}

}   // namespace rw::lineform
