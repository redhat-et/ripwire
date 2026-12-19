#!/usr/bin/env python3
# Writes test/loopfix/{TEMPLATE,cpp,c}/<id>/{site.h|site.c,expect.tsv}. Each fixture: one function (plus the types it
# needs), a header naming the shape and where it came from, and `// SITE` on the line a row must point at.
# expect.tsv: one line `order<TAB>class<TAB>note`; order is an order token (a row with that token at the SITE line),
# `-` (no super-linear row in the file), or `?` (stage 2 decides; reported, not scored).
import os, sys, textwrap
root = sys.argv[1]
F = {}
def fx(lang, ident, order, cls, note, body, ext=None):
    F[(lang, ident)] = (order, cls, note, textwrap.dedent(body).lstrip('\n'), ext or ('c' if lang == 'c' else 'h'))

HDR = '#include <algorithm>\n#include <array>\n#include <cstddef>\n#include <map>\n#include <ranges>\n#include <string>\n#include <vector>\n\n'

# ---------------------------------------------------------------- C++ positives (design 7.1 table, reduced; source cited)
fx('cpp','P1','N^2','growing-membership','src/handlerrule.h:618 contains( rule.readers, fn ), reduced', '''
// P1 growing membership: a list the loop appends to is searched on every trip (src/handlerrule.h:618 at 9c53d4283, reduced).
struct Rule
{
    std::vector<std::string> readers;
};
std::vector<std::string> callsOf();
Rule buildRule()
{
    Rule                     rule;
    std::vector<std::string> calls = callsOf();
    for( const std::string& fn : calls )
    {
        if( std::find( rule.readers.begin(), rule.readers.end(), fn ) == rule.readers.end() )   // SITE
        {
            rule.readers.push_back( fn );
        }
    }
    return rule;
}
''')
fx('cpp','P2','N^2','prefix-count','src/handlerrule.h:622 count( t.substr( 0, at ), newline ), reduced', '''
// P2 prefix count from 0: each trip counts newlines from the start of the text (src/handlerrule.h:622 at 9c53d4283, reduced).
std::string              readText();
std::vector<std::size_t> offsetsIn( const std::string& t );
std::vector<int> linesOfOffsets()
{
    const std::string              t    = readText();
    const std::vector<std::size_t> offs = offsetsIn( t );
    std::vector<int>               out;
    for( const std::size_t at : offs )
    {
        out.push_back( int( std::count( t.begin(), t.begin() + at, '\\n' ) ) );   // SITE
    }
    return out;
}
''')
fx('cpp','P3','N^2','growing-membership','src/foronesidereach.h:394 contains( next, v ) in a worklist, reduced', '''
// P3 a worklist searched for membership on each push (src/foronesidereach.h:394 at 9c53d4283, reduced). The inner loop walks
// the item's own edges (an item-of pair), so it does not multiply: N^2, not N^3.
struct Graph
{
    std::vector<std::vector<int>> out;
};
std::vector<int> reachFrom( const Graph& g, int root )
{
    std::vector<int> next{ root };
    for( std::size_t i = 0; i < next.size(); ++i )
    {
        for( const int v : g.out[next[i]] )
        {
            if( !std::ranges::contains( next, v ) )   // SITE
            {
                next.push_back( v );
            }
        }
    }
    return next;
}
''')
fx('cpp','P4','N^2','loops-as-ops','src/fordispatchhop.h:227-264 a loop over every symbol per candidate, reduced', '''
// P4 loops as operations: for each candidate, an inner loop walks every symbol of the index (src/fordispatchhop.h:227 at
// 9c53d4283, reduced). The inner loop's container is a member, so it does not shrink with the candidate.
struct Sym
{
    std::string name;
    int         kind = 0;
};
class Hopper
{
public:
    std::vector<int> hop();

private:
    std::vector<Sym>         symbols_;
    std::vector<std::string> candidates_;
};
std::vector<int> Hopper::hop()
{
    std::vector<int> hits;
    for( const std::string& c : candidates_ )
    {
        for( std::size_t s = 0; s < symbols_.size(); ++s )   // SITE
        {
            if( symbols_[s].name == c )
            {
                hits.push_back( int( s ) );
            }
        }
    }
    return hits;
}
''')
fx('cpp','P5','N^2','prefix-count','src/quality.h:7076 defectSitesOf std::count from byte 0 per site (the pre-#868 text; red on base)', '''
// P5 the pre-fix text of a site this tree fixed (src/quality.h:7076 defectSitesOf at 9c53d4283, before #868): every site
// counts newlines from byte 0 of its file. RED ON BASE: the fixed form is L13 (a line-start table).
struct Site
{
    std::size_t startByte = 0;
    unsigned    line      = 0;
};
std::string       loadFileBytes( const char* path );
std::vector<Site> scanSites( const std::string& src );
std::vector<Site> defectSitesOf( const char* path )
{
    const std::string src   = loadFileBytes( path );
    std::vector<Site> sites = scanSites( src );
    for( Site& st : sites )
    {
        st.line = static_cast<unsigned>( 1 + std::count( src.begin(), src.begin() + st.startByte, '\\n' ) );   // SITE
    }
    return sites;
}
''')
fx('cpp','P6','N^2','loops-as-ops','src/quality.h:2496 for x in ing.symbols per drop method, reduced', '''
// P6 loops as operations over a whole-index member (src/quality.h:2496 at 9c53d4283, audit-2 row 5, reduced).
struct Method
{
    std::string owner;
};
class DropPass
{
public:
    int run();

private:
    std::vector<Method>      symbols_;
    std::vector<std::string> dropped_;
};
int DropPass::run()
{
    int hits = 0;
    for( const std::string& d : dropped_ )
    {
        for( const Method& m : symbols_ )   // SITE
        {
            hits += m.owner == d ? 1 : 0;
        }
    }
    return hits;
}
''')
fx('cpp','P7','N^2','growing-membership','src/quality.h:11589 find_if( credited, ... ) per new site, reduced', '''
// P7 a credited list searched with find_if on each new site, then appended (src/quality.h:11589 at 9c53d4283, row 8, reduced).
struct Key
{
    unsigned long long anchor = 0, site = 0;
};
std::vector<Key> newSites();
std::vector<Key> creditOnce()
{
    std::vector<Key>       credited;
    const std::vector<Key> fresh = newSites();
    for( const Key& k : fresh )
    {
        const auto it = std::find_if( credited.begin(), credited.end(), [ & ]( const Key& c ) { return c.site == k.site; } );   // SITE
        if( it == credited.end() )
        {
            credited.push_back( k );
        }
    }
    return credited;
}
''')
fx('cpp','P8','N^2','growing-membership','src/quality.h:10128 find( filledTo, to ) per alias, reduced', '''
// P8 a filled-to list searched per alias and appended (src/quality.h:10128 at 9c53d4283, row 10, reduced).
std::vector<int> aliasTargets();
std::vector<int> fillAliases()
{
    std::vector<int>       filledTo;
    const std::vector<int> targets = aliasTargets();
    for( const int to : targets )
    {
        if( std::find( filledTo.begin(), filledTo.end(), to ) != filledTo.end() )   // SITE
        {
            continue;
        }
        filledTo.push_back( to );
    }
    return filledTo;
}
''')
fx('cpp','P9','N^2','growing-membership','src/serialize.h:9551 find( fileOrder, f ) per node, reduced', '''
// P9 the order of first appearance kept by a linear find per node (src/serialize.h:9551 at 9c53d4283, row 17, reduced).
struct Node
{
    unsigned file = 0;
};
class WholeFiles
{
public:
    std::vector<unsigned> order();

private:
    std::vector<Node> nodes_;
};
std::vector<unsigned> WholeFiles::order()
{
    std::vector<unsigned> fileOrder;
    for( const Node& n : nodes_ )
    {
        if( std::find( fileOrder.begin(), fileOrder.end(), n.file ) == fileOrder.end() )   // SITE
        {
            fileOrder.push_back( n.file );
        }
    }
    return fileOrder;
}
''')
fx('cpp','P10','N^2','growing-membership','src/mcpverbs.h:6020 distinctHandles, reduced', '''
// P10 distinct handles kept in a vector searched per handle (src/mcpverbs.h:6020 at 9c53d4283, row 16, reduced).
std::vector<std::string> allHandles();
std::vector<std::string> distinctHandles()
{
    std::vector<std::string>       out;
    const std::vector<std::string> hs = allHandles();
    for( const std::string& h : hs )
    {
        if( std::ranges::find( out, h ) == out.end() )   // SITE
        {
            out.push_back( h );
        }
    }
    return out;
}
''')
fx('cpp','P11','N^2','loops-as-ops','src/ingest_docs.h:513-526 headings per anchor, reduced', '''
// P11 every heading walked for each anchor (src/ingest_docs.h:513 at 9c53d4283, row 7, reduced).
struct Heading
{
    std::size_t at = 0;
};
std::vector<Heading>     headingsOf( const std::string& doc );
std::vector<std::size_t> anchorsOf( const std::string& doc );
std::vector<int> owners( const std::string& doc )
{
    const std::vector<Heading>     headings = headingsOf( doc );
    const std::vector<std::size_t> anchors  = anchorsOf( doc );
    std::vector<int>               out;
    for( const std::size_t a : anchors )
    {
        int owner = -1;
        for( std::size_t h = 0; h < headings.size(); ++h )   // SITE
        {
            if( headings[h].at <= a )
            {
                owner = int( h );
            }
        }
        out.push_back( owner );
    }
    return out;
}
''')
fx('cpp','P12','N^2 log N','sort-in-loop','synthetic: a sort of the whole work list on every trip of a loop that drains it', '''
// P12 synthetic: the work list is re-sorted on every trip of the loop that drains it (a priority queue spelled as a sort).
std::vector<int> seeds();
int drain()
{
    std::vector<int> todo = seeds();
    int              sum  = 0;
    while( !todo.empty() )
    {
        std::sort( todo.begin(), todo.end() );   // SITE
        sum += todo.back();
        todo.pop_back();
    }
    return sum;
}
''')
fx('cpp','P13','N^3','growing-membership','synthetic: a membership search inside two loops over the same member list', '''
// P13 synthetic: a pair loop over a member list with a membership search of a list it grows: N^3.
class Pairs
{
public:
    std::vector<int> joined();

private:
    std::vector<int> xs_;
};
std::vector<int> Pairs::joined()
{
    std::vector<int> seen;
    for( const int a : xs_ )
    {
        for( const int b : xs_ )
        {
            if( std::find( seen.begin(), seen.end(), a + b ) == seen.end() )   // SITE
            {
                seen.push_back( a + b );
            }
        }
    }
    return seen;
}
''')
fx('cpp','P14','N^2','prefix-count','the M5 FP shape 2 (a concatenated site list): the row is right; the order-independent fix is the only legal one (S1 prints no fix=)', '''
// FP shape 2 (sl-seeds/FP_SHAPES.md): sites is a CONCATENATION, so it is not sorted; the quadratic is real and the row is
// right, but a running-counter fix would be wrong. S1 prints no fix= text at all.
struct Site
{
    std::size_t start = 0;
    unsigned    line  = 0;
};
std::vector<Site> scanA( const std::string& src );
std::vector<Site> driftPass( const std::string& src );
std::string       loadSource();
std::vector<Site> numbered()
{
    const std::string src   = loadSource();
    std::vector<Site> sites = scanA( src );
    std::vector<Site> more  = driftPass( src );
    sites.insert( sites.end(), more.begin(), more.end() );
    for( Site& s : sites )
    {
        s.line = unsigned( 1 + std::count( src.begin(), src.begin() + s.start, '\\n' ) );   // SITE
    }
    return sites;
}
''')
fx('cpp','P15','N^2','lookup-deref','the M5 FP shape 1 (a find whose result is dereferenced): a row is allowed, a set fix is not (S1 prints no fix=)', '''
// FP shape 1: a linear find whose RESULT is read is a lookup, not a membership test. The loop is still N x structs, so a
// row is allowed; S1 never prints fix=, so no set idiom can be claimed.
struct StructFields
{
    std::string      key;
    std::vector<int> fields;
};
struct Node
{
    std::string key;
    int         idx = 0;
};
void use( int f );
class Walker
{
public:
    void walk();

private:
    std::vector<StructFields> structs_;
    std::vector<Node>         nodes_;
};
void Walker::walk()
{
    for( const Node& n : nodes_ )
    {
        const auto it = std::find_if( structs_.begin(), structs_.end(), [ & ]( const StructFields& s ) { return s.key == n.key; } );   // SITE
        if( it != structs_.end() )
        {
            use( it->fields[n.idx] );
        }
    }
}
''')
fx('cpp','P16','N^2','multiplicity','the M5 FP shape 4 (count read as a multiplicity): a row is allowed, a set fix is not', '''
// FP shape 4: count whose value distinguishes 0, 1 and more is a multiplicity, not membership. The scan is still per item.
struct Pending
{
    int id = 0;
};
void emitOne( const Pending& p );
void bindOne( const Pending& p );
void ambiguous( const Pending& p );
class Finisher
{
public:
    void finish();

private:
    std::vector<Pending> pending_;
    std::vector<int>     bound_;
};
void Finisher::finish()
{
    for( const Pending& p : pending_ )
    {
        const auto n = std::ranges::count( bound_, p.id );   // SITE
        if( n == 0 )
        {
            emitOne( p );
        }
        else if( n == 1 )
        {
            bindOne( p );
        }
        else
        {
            ambiguous( p );
        }
    }
}
''')
fx('cpp','P17','N^2','driver-unproven','the M5 FP shape 3 (bindsFinalize): the order is real, why= names no input size or corpus', '''
// FP shape 3 (src/ingest_binds.h:8071 bindsFinalize, reduced): the nested loop's order is real, but no realistic driver is
// known; why= may state the order and the containers, never a size or a corpus.
struct Clobber
{
    int var = 0;
};
std::vector<Clobber> unknowns();
std::vector<Clobber> positions();
int finalizeBinds()
{
    const std::vector<Clobber> fnUnk = unknowns();
    const std::vector<Clobber> fnPos = positions();
    int                        hits  = 0;
    for( const Clobber& u : fnUnk )
    {
        for( std::size_t p = 0; p < fnPos.size(); ++p )   // SITE
        {
            if( fnPos[p].var == u.var )
            {
                ++hits;
                break;
            }
        }
    }
    return hits;
}
''')
fx('cpp','P18','N^2','ambiguity','the M5 FP shape 7 (two scans keyed on the first match): a row is allowed, a one-map fix is not', '''
// FP shape 7 (src/serialize.h:6581 sameAsSourceOf, reduced): a second scan reads the first match's field.
struct Printed
{
    std::string text;
    int         n = 0;
};
class Renderer
{
public:
    int ambiguousRows();

private:
    std::vector<Printed>     printed_;
    std::vector<std::string> wanted_;
};
int Renderer::ambiguousRows()
{
    int amb = 0;
    for( const std::string& t : wanted_ )
    {
        const auto first = std::ranges::find_if( printed_, [ & ]( const Printed& r ) { return r.text == t; } );   // SITE
        if( first == printed_.end() )
        {
            continue;
        }
        amb += std::ranges::any_of( printed_, [ & ]( const Printed& r ) { return r.n == first->n && r.text != t; } ) ? 1 : 0;
    }
    return amb;
}
''')
fx('cpp','Q5','?','literal-bounded','the M5 FP shape 5 (packLego): every caller passes a literal; stage 2 reads the callers (reported, not scored)', '''
// FP shape 5 (src/serialize.h:10964 packLego, reduced): keep = min( topN, ifaces.size() ) and every caller passes 1 or 12, so
// the outer loop is a constant. Only the callers say so: stage 2. Reported, not scored.
struct S
{
    int v = 0;
};
struct I
{
    int v = 0;
};
void touch( const S& m );
void pack( int topN, const std::vector<S>& syms, const std::vector<I>& ifaces )
{
    const std::size_t keep = std::min<std::size_t>( std::size_t( topN ), ifaces.size() );
    for( std::size_t k = 0; k < keep; ++k )
    {
        for( const S& m : syms )   // SITE
        {
            touch( m );
        }
    }
}
void packOne( const std::vector<S>& syms, const std::vector<I>& ifaces )
{
    pack( 1, syms, ifaces );
}
void packTwelve( const std::vector<S>& syms, const std::vector<I>& ifaces )
{
    pack( 12, syms, ifaces );
}
''')
fx('cpp','Q6','?','conditional-reach','the M5 FP shape 6 (renderWholeFiles): reached only behind a budget guard; stage 2 reads the reach (reported, not scored)', '''
// FP shape 6 (src/serialize.h:9531 renderWholeFiles, reduced): the one caller sits behind a budget guard, so the site is
// COLD at the default budget. Reach is stage 2's. Reported, not scored.
struct Node
{
    unsigned file = 0;
};
std::vector<Node> selected();
std::vector<unsigned> renderOrder()
{
    std::vector<unsigned>   order;
    const std::vector<Node> nodes = selected();
    for( const Node& n : nodes )
    {
        if( std::find( order.begin(), order.end(), n.file ) == order.end() )   // SITE
        {
            order.push_back( n.file );
        }
    }
    return order;
}
int render( long packBudget )
{
    return packBudget > 2000000 ? int( renderOrder().size() ) : 0;
}
''')
fx('cpp','Q8','?','fresh-buffer','the M5 FP shape 8 (a fresh scan object per function zero-fills a file-sized buffer): real cost; S1 does not read assign( n, v )', '''
// FP shape 8 (src/silentcap.h:312 markAngles, reduced): a FnScan built per function zero-fills a file-sized vector, so the
// cost is tokens x functions. S1 does not read assign( n, v ) as a whole pass; reported, not scored.
struct FnScan
{
    std::vector<unsigned char> angle;
};
struct Fn
{
    int begin = 0;
};
std::vector<Fn> functionsOf();
std::size_t     tokenCount();
int markAll()
{
    const std::vector<Fn> fns  = functionsOf();
    const std::size_t     n    = tokenCount();
    int                   sum  = 0;
    for( const Fn& fn : fns )
    {
        FnScan scan;
        scan.angle.assign( n, 0 );   // SITE
        sum += fn.begin + int( scan.angle.size() );
    }
    return sum;
}
''')

fx('cpp','Q9','?','callee-whole-scan','src/defattrib.h defGroupUntied x src/editcheckdecl.h editCheckSignatureOf at 1da6c315b: a fresh whole-file lex per (declaration, definition) pair; the scan is the callee loop, so stage 2 decides (fixed twin L30)', '''
// Q9 (src/defattrib.h defGroupUntied + src/editcheckdecl.h editCheckSignatureOf at 1da6c315b, reduced): every
// (declaration, definition) pair reads the declaration's scope chain, and each read runs a FRESH lexer over the whole file
// (the chain at one offset needs the whole file's brace balance). Cost: pairs x file bytes; 107 copies of mongoose.c made
// one warm --defs call 235 s. The scan is the CALLEE's own loop (scopeChainAt), so stage 1 sees a call in a nested loop and
// nothing costed: stage 2's callee summary decides. Not flagged by the kind at 1da6c315b (its row there named the defSigs
// find_if, a cheap id search, not this). Reported, not scored. The fixed twin is L30.
struct FileText
{
    std::string body;
};
struct Decl
{
    unsigned    file   = 0;
    std::size_t nameAt = 0;
};
// the brace lexer's chainAt: walks the WHOLE text, because the final balance decides whether any answer stands
int scopeChainAt( const std::string& text, std::size_t offset )
{
    int depth    = 0;
    int atOffset = -1;
    for( std::size_t i = 0; i < text.size(); ++i )
    {
        if( i == offset )
        {
            atOffset = depth;
        }
        depth += text[i] == '{' ? 1 : ( text[i] == '}' ? -1 : 0 );
    }
    return depth == 0 ? atOffset : -1;
}
std::vector<char> untiedDecls( const std::vector<FileText>& files, const std::vector<Decl>& decls, const std::vector<int>& defChains )
{
    std::vector<char> untied( decls.size(), 0 );
    for( std::size_t i = 0; i < decls.size(); ++i )
    {
        for( std::size_t j = 0; j < defChains.size() && !untied[i]; ++j )
        {
            const int declChain = scopeChainAt( files[ decls[i].file ].body, decls[i].nameAt );   // SITE
            untied[i]           = declChain < 0 || declChain != defChains[j] ? 1 : 0;
        }
    }
    return untied;
}
''')

# ---------------------------------------------------------------- C++ look-alikes
fx('cpp','L1','-','carried-start','src/crossref.h:2722 count( begin + counted, begin + pos ): the start is carried', '''
// L1 a count whose start is carried from the last trip: linear in total (src/crossref.h:2722 at 9c53d4283, reduced).
std::string              loadText();
std::vector<std::size_t> positionsIn( const std::string& text );
std::vector<int> lineNumbers()
{
    const std::string              text = loadText();
    const std::vector<std::size_t> ps   = positionsIn( text );
    std::vector<int>               out;
    std::size_t                    counted = 0;
    int                            line    = 1;
    for( const std::size_t pos : ps )
    {
        line += int( std::count( text.begin() + counted, text.begin() + pos, '\\n' ) );
        counted = pos;
        out.push_back( line );
    }
    return out;
}
''')
fx('cpp','L2','-','capped','src/serialize.h:5784 headRoundRobinOrder: capped by a named constant', '''
// L2 a scan inside a loop capped by a named constant (src/serialize.h:5784 headRoundRobinOrder at 9c53d4283, reduced).
inline constexpr std::size_t kHeadRoundRobinRows = 8;
std::vector<int> candidates();
std::vector<int> roundRobin()
{
    const std::vector<int> cs = candidates();
    std::vector<int>       picked;
    for( std::size_t i = 0; i < cs.size() && i < kHeadRoundRobinRows; ++i )
    {
        if( std::find( picked.begin(), picked.end(), cs[i] ) == picked.end() )
        {
            picked.push_back( cs[i] );
        }
    }
    return picked;
}
''')
fx('cpp','L3','-','capped','src/mcpverbs.h:7026 batch dedup: a break at a limit', '''
// L3 a dedup whose loop stops at a limit (src/mcpverbs.h:7026 at 9c53d4283, reduced).
std::vector<std::string> requests();
std::vector<std::string> batchDedup( std::size_t cap )
{
    const std::vector<std::string> rs = requests();
    std::vector<std::string>       out;
    for( const std::string& r : rs )
    {
        if( out.size() >= cap )
        {
            break;
        }
        if( std::ranges::find( out, r ) == out.end() )
        {
            out.push_back( r );
        }
    }
    return out;
}
''')
fx('cpp','L4','-','constant-bound','src/quality.h:2906 rename chain bounded by kRenameMaxChain', '''
// L4 a chain walk bounded by a named constant (src/quality.h:2906 at 9c53d4283, reduced): one scaling search, not two.
inline constexpr int kRenameMaxChain = 16;
struct Rename
{
    std::string from, to;
};
std::vector<Rename> renames();
std::string resolveRename( std::string name )
{
    const std::vector<Rename> rs = renames();
    for( int hop = 0; hop < kRenameMaxChain; ++hop )
    {
        const auto it = std::find_if( rs.begin(), rs.end(), [ & ]( const Rename& r ) { return r.from == name; } );
        if( it == rs.end() )
        {
            break;
        }
        name = it->to;
    }
    return name;
}
''')
fx('cpp','L5','-','constant-driver','src/ingest_rest.h:471 TitleStyles: a constant-size list', '''
// L5 a loop over a constant-size list (src/ingest_rest.h:471 at 9c53d4283, reduced).
inline constexpr std::array<const char*, 3> kTitleStyles = { "=", "-", "~" };
std::vector<std::string> linesOf();
int titleLines()
{
    const std::vector<std::string> lines = linesOf();
    int                            n     = 0;
    for( const char* style : kTitleStyles )
    {
        n += int( std::count( lines.begin(), lines.end(), std::string( style ) ) );
    }
    return n;
}
''')
fx('cpp','L6','-','constant-driver','src/layout.h:3327 for( kw : kKeywords ): a constexpr driver over each line (the item)', '''
// L6 a constexpr keyword list per line: the search is over the line (the item), not the whole text (src/layout.h:3327).
inline constexpr std::array<std::string_view, 4> kKeywords = { "if", "for", "while", "return" };
std::vector<std::string> sourceLines();
int keywordHits()
{
    const std::vector<std::string> lines = sourceLines();
    int                            n     = 0;
    for( const std::string& line : lines )
    {
        for( const std::string_view kw : kKeywords )
        {
            n += line.find( kw ) != std::string::npos ? 1 : 0;
        }
    }
    return n;
}
''')
fx('cpp','L7','-','exit-coupled','src/fielduses.h:352 a count in a return: it runs once', '''
// L7 a count in a return statement runs once per call, not once per trip (src/fielduses.h:352 at 9c53d4283, reduced).
std::vector<int> uses();
std::vector<int> fields();
long firstUseCount()
{
    const std::vector<int> us = uses();
    const std::vector<int> fs = fields();
    for( const int f : fs )
    {
        if( f > 0 )
        {
            return std::count( us.begin(), us.end(), f );
        }
    }
    return 0;
}
''')
fx('cpp','L8','-','capped','src/quality.h:6726 everyIndexPair: capped by kClonePairExpandCap', '''
// L8 a pair loop stopped at a named cap (src/quality.h:6726 at 9c53d4283, reduced).
inline constexpr std::size_t kClonePairExpandCap = 64;
std::vector<int> members();
std::vector<int> everyIndexPair()
{
    const std::vector<int> ms = members();
    std::vector<int>       pairs;
    for( std::size_t i = 0; i < ms.size(); ++i )
    {
        if( pairs.size() > kClonePairExpandCap )
        {
            break;
        }
        for( std::size_t j = i + 1; j < ms.size(); ++j )
        {
            pairs.push_back( ms[i] ^ ms[j] );
        }
    }
    return pairs;
}
''')
fx('cpp','L9','-','csr-pair','src/ingest_cache.h:3874 plan loops: a CSR offset pair walks each edge once', '''
// L9 a CSR walk: the inner range is the outer item's own slice, so the pair is linear in the edges (src/ingest_cache.h:3874).
std::vector<unsigned> offsets();
std::vector<unsigned> targets();
unsigned edgeSum()
{
    const std::vector<unsigned> off = offsets();
    const std::vector<unsigned> tgt = targets();
    unsigned                    sum = 0;
    for( std::size_t u = 0; u + 1 < off.size(); ++u )
    {
        for( unsigned e = off[u]; e < off[u + 1]; ++e )
        {
            sum += tgt[e];
        }
    }
    return sum;
}
''')
fx('cpp','L10','-','constant-operand','src/ingest_binds.h:354 std::find over a static constexpr table', '''
// L10 a find over a named constant table per name: the operand is a constant (src/ingest_binds.h:354 at 9c53d4283, reduced).
inline constexpr std::array<std::string_view, 5> kReserved = { "self", "this", "super", "cls", "new" };
std::vector<std::string_view> names();
int reservedCount()
{
    const std::vector<std::string_view> ns = names();
    int                                 n  = 0;
    for( const std::string_view name : ns )
    {
        n += std::find( kReserved.begin(), kReserved.end(), name ) != kReserved.end() ? 1 : 0;
    }
    return n;
}
''')
fx('cpp','L11','-','capped','src/pathgaps.h:1382 a layer loop capped by kBridgeSlotCrossings', '''
// L11 a layer loop bounded by a named constant around one scan (src/pathgaps.h:1382 at 9c53d4283, reduced).
inline constexpr int kBridgeSlotCrossings = 3;
std::vector<int> slots();
int crossings( int target )
{
    const std::vector<int> ss = slots();
    int                    n  = 0;
    for( int layer = 0; layer < kBridgeSlotCrossings; ++layer )
    {
        n += int( std::count( ss.begin(), ss.end(), target + layer ) );
    }
    return n;
}
''')
fx('cpp','L12','-','tree-lookup','synthetic (D6): a map.find in a loop is N log N, not a row', '''
// L12 a tree lookup per key: N log N, never a row.
std::vector<std::string> keys();
std::map<std::string, int> table();
int lookups()
{
    const std::vector<std::string>   ks = keys();
    const std::map<std::string, int> m  = table();
    int                              n  = 0;
    for( const std::string& k : ks )
    {
        n += m.find( k ) != m.end() ? 1 : 0;
    }
    return n;
}
''')
fx('cpp','L13','-','line-table','the #868 fix of P5: a line-start table and a binary search (the fixed twin)', '''
// L13 the fixed twin of P5 (#868): one line-start table per file, a binary search per site: N log N, not a row.
struct Site
{
    std::size_t startByte = 0;
    unsigned    line      = 0;
};
std::string       loadFileBytes( const char* path );
std::vector<Site> scanSites( const std::string& src );
std::vector<Site> defectSitesOf( const char* path )
{
    const std::string        src   = loadFileBytes( path );
    std::vector<Site>        sites = scanSites( src );
    std::vector<std::size_t> starts{ 0 };
    for( std::size_t i = 0; i < src.size(); ++i )
    {
        if( src[i] == '\\n' )
        {
            starts.push_back( i + 1 );
        }
    }
    for( Site& st : sites )
    {
        st.line = static_cast<unsigned>( std::upper_bound( starts.begin(), starts.end(), st.startByte ) - starts.begin() );
    }
    return sites;
}
''')
fx('cpp','L14','-','hash-lookup','synthetic: a hash set membership per item is linear', '''
// L14 hash membership per item: O(1) each, linear in total.
#include <unordered_set>
std::vector<int> items();
std::vector<int> distinct()
{
    const std::vector<int>  xs = items();
    std::unordered_set<int> seen;
    std::vector<int>        out;
    for( const int x : xs )
    {
        if( !seen.contains( x ) )
        {
            seen.insert( x );
            out.push_back( x );
        }
    }
    return out;
}
''')
fx('cpp','L15','-','item','synthetic: a search over each item (a string of its own) is linear in total', '''
// L15 a search inside each item: every trip scans a different piece, so the total is the sum of the pieces.
std::vector<std::string> words();
int dotted()
{
    const std::vector<std::string> ws = words();
    int                            n  = 0;
    for( const std::string& w : ws )
    {
        n += w.find( '.' ) != std::string::npos ? 1 : 0;
    }
    return n;
}
''')
fx('cpp','L16','-','reused-buffer','the M5 FP shape 8 look-alike: a by-reference scratch buffer reused across trips (src/clones.h:1014)', '''
// L16 the reuse case of FP shape 8 (src/clones.h:1014, reduced): the scratch row is a by-reference parameter.
std::vector<int> lengths();
int editRows( std::vector<int>& prevRow )
{
    const std::vector<int> ls  = lengths();
    int                    sum = 0;
    for( const int nb : ls )
    {
        prevRow.assign( std::size_t( nb ) + 1, 0 );
        sum += int( prevRow.size() );
    }
    return sum;
}
''')


# ---------------------------------------------------------------- C++ look-alikes from the blind read (lessons, c)
fx('cpp','L17','-','carried-cursor','blind read row 7 (src/cppscopechain.h:420 headLabels): the inner loop starts at the outer cursor, which jumps past it', '''
// L17 a cursor carried between two loops: the inner walk starts at the outer counter and the outer counter jumps to its end.
std::vector<std::string> words( const std::string& text )
{
    std::vector<std::string> out;
    for( std::size_t i = 0; i < text.size(); )
    {
        std::size_t end = i;
        while( end < text.size() && text[end] != ' ' )
        {
            ++end;
        }
        out.push_back( text.substr( i, end - i ) );
        i = end + 1;
    }
    return out;
}
''')
fx('cpp','L18','-','item-subscript','blind read row 12 (src/defectshape.h:5113 seal): the inner bound is the outer element subscripted by the outer counter', '''
// L18 the inner loop walks the outer element's own members: defs_[d].all is the item of the d loop.
struct EnumDef
{
    std::vector<std::string> all;
};
class Enums
{
public:
    void seal();

private:
    std::vector<EnumDef>                          defs_;
    std::vector<std::pair<unsigned, unsigned>>    byMember_;
};
void Enums::seal()
{
    byMember_.clear();
    for( unsigned d = 0; d < defs_.size(); ++d )
    {
        for( unsigned m = 0; m < defs_[d].all.size(); ++m )
        {
            byMember_.push_back( { d, m } );
        }
    }
}
''')
fx('cpp','L19','-','csr-derived','blind read row 21 (src/forrowfeatures.h:286): CSR offsets subscripted by a local read from the outer item', '''
// L19 a CSR walk whose offsets are subscripted by a local derived from the outer item.
struct Declined
{
    std::vector<unsigned> siteList, listOff, listCand;
};
Declined declined();
unsigned candidatePairs()
{
    const Declined g   = declined();
    unsigned       sum = 0;
    for( std::size_t site = 0; site < g.siteList.size(); ++site )
    {
        const unsigned list = g.siteList[site];
        for( unsigned k = g.listOff[list]; k < g.listOff[list + 1] && k < g.listCand.size(); ++k )
        {
            sum += g.listCand[k];
        }
    }
    return sum;
}
''')
fx('cpp','L20','-','equal-run','blind read row 29 (src/ingest_binds.h:1483 sendTargets): a walk from lower_bound that stops when the key changes', '''
// L20 a walk from a binary search over one key's run.
struct SendSite
{
    unsigned callStart = 0;
    unsigned hits      = 0;
};
class Walk
{
public:
    void count();

private:
    std::vector<SendSite> sites_;
    std::vector<unsigned> refs_;
};
void Walk::count()
{
    const auto byStart = []( const SendSite& s, unsigned at ) { return s.callStart < at; };
    for( const unsigned r : refs_ )
    {
        for( auto it = std::lower_bound( sites_.begin(), sites_.end(), r, byStart ); it != sites_.end() && it->callStart == r; ++it )
        {
            ++it->hits;
        }
    }
}
''')
fx('cpp','L21','-','reset-per-trip','blind read row 3 (src/clones.h:1365): a list cleared at the top of every trip, then filled and sorted', '''
// L21 the partner list is cleared on every trip: each trip sorts its own piece.
std::vector<std::vector<unsigned>> buckets();
unsigned partnerSum()
{
    const std::vector<std::vector<unsigned>> bs = buckets();
    std::vector<unsigned>                    partners;
    unsigned                                 sum = 0;
    for( const std::vector<unsigned>& b : bs )
    {
        partners.clear();
        for( const unsigned x : b )
        {
            partners.push_back( x );
        }
        std::sort( partners.begin(), partners.end() );
        sum += partners.empty() ? 0 : partners.front();
    }
    return sum;
}
''')
fx('cpp','L22','-','amortized-drain','blind read row 4 (src/argtypepick.h:496 buildTypeTables): an inner loop pops a stack the outer loop pushes', '''
// L22 a stack popped by an inner loop and pushed by the outer one: pops never exceed pushes.
struct Span
{
    unsigned begin = 0, end = 0;
};
std::vector<Span> spans();
unsigned nestedCount()
{
    const std::vector<Span> ss = spans();
    std::vector<Span>       open;
    unsigned                nested = 0;
    for( const Span& s : ss )
    {
        while( !open.empty() && open.back().end <= s.begin )
        {
            open.pop_back();
        }
        nested += open.empty() ? 0 : 1;
        open.push_back( s );
    }
    return nested;
}
''')
fx('cpp','L23','-','reset-per-trip','blind read row 26 (src/ifacedispatch.h:293): a key buffer refilled from the item each trip', '''
// L23 a scratch key assigned from the item on every trip: the copy is the item's size.
struct KeyBind
{
    std::string var, typeName;
};
class Keys
{
public:
    unsigned build();

private:
    std::vector<KeyBind> bindings_;
    std::string          key_;
};
unsigned Keys::build()
{
    unsigned n = 0;
    for( const KeyBind& b : bindings_ )
    {
        key_.assign( b.var ).push_back( '|' );
        key_.append( b.typeName );
        n += unsigned( key_.size() );
    }
    return n;
}
''')

# ---------------------------------------------------------------- C++ callback and exit-coupled loops (CR-PREVIEW findings 1, 3, 10)
fx('cpp','P19','N^2','callback-predicate','CR-PREVIEW 3: a find inside an any_of predicate whose lambda returns it (the usual predicate shape)', '''
// P19 a search in a callback's predicate: the lambda's return leaves the lambda, once per trip of the any_of.
class Matcher
{
public:
    bool anyShared();

private:
    std::vector<int> xs_, ys_;
};
bool Matcher::anyShared()
{
    return std::any_of( xs_.begin(), xs_.end(), [ & ]( int x ) { return std::find( ys_.begin(), ys_.end(), x ) != ys_.end(); } );   // SITE
}
''')
fx('cpp','P20','N^2','callback-loop','a for_each over a member list with a count over another member list in its body', '''
// P20 a callback loop as the multiplying loop: the count runs on every element the for_each visits.
class Tally
{
public:
    long total();

private:
    std::vector<int> xs_, ys_;
};
long Tally::total()
{
    long n = 0;
    std::for_each( xs_.begin(), xs_.end(), [ & ]( int x ) { n += std::count( ys_.begin(), ys_.end(), x ); } );   // SITE
    return n;
}
''')
fx('cpp','L24','-','exit-coupled-loop','CR-PREVIEW 1: an inner loop followed by break runs once', '''
// L24 an inner loop followed by break: it runs on one trip of the outer loop only, O(N + M).
class Once
{
public:
    int sumFor( int id );

private:
    std::vector<int> xs_, ys_;
};
int Once::sumFor( int id )
{
    int s = 0;
    for( const int x : xs_ )
    {
        if( x == id )
        {
            for( const int y : ys_ )
            {
                s += y;
            }
            break;
        }
    }
    return s;
}
''')
fx('cpp','L25','-','exit-coupled-loop','CR-PREVIEW 1: a callback count in a return runs once', '''
// L25 a count_if in a return: it runs once, O(N + M).
class First
{
public:
    long countFor( int id );

private:
    std::vector<int> xs_, ys_;
};
long First::countFor( int id )
{
    for( const int x : xs_ )
    {
        if( x == id )
        {
            return std::count_if( ys_.begin(), ys_.end(), [ & ]( int y ) { return y > x; } );
        }
    }
    return 0;
}
''')
fx('cpp','L26','-','nested-stop','CR-PREVIEW 12 (the twin): a stop inside the INNER loop caps only that loop; the outer stays scaling (see P21)', '''
// L26 an inner loop capped at a named constant around a per-item search: the outer loop's own rows are unaffected.
inline constexpr std::size_t kPeek = 4;
std::vector<std::string> lines();
int peeks()
{
    const std::vector<std::string> ls = lines();
    int                            n  = 0;
    for( const std::string& l : ls )
    {
        for( std::size_t i = 0; i < l.size(); ++i )
        {
            if( i >= kPeek )
            {
                break;
            }
            n += l[i] == ' ' ? 1 : 0;
        }
    }
    return n;
}
''')
fx('cpp','L27','-','merge-cursor','loopcheck (F) self-check, src/loopfacts.h collectFields: a cursor declared before the walk, only moved forward', '''
// L27 a merge walk: the span cursor is declared before the token loop and only moves forward, so its trips total the spans.
struct Span
{
    unsigned begin = 0, end = 0;
};
std::vector<unsigned> starts();
std::vector<Span>     spans();
int outside()
{
    const std::vector<unsigned> at = starts();
    const std::vector<Span>     sp = spans();
    std::size_t                 b  = 0;
    int                         n  = 0;
    for( const unsigned a : at )
    {
        while( b < sp.size() && sp[b].end <= a )
        {
            ++b;
        }
        n += b < sp.size() && sp[b].begin <= a ? 0 : 1;
    }
    return n;
}
''')
fx('cpp','P22','N^2','reset-cursor','the L27 twin: the cursor is reset on every outer trip, so the inner walk repeats', '''
// P22 the cursor starts over on every trip: the inner while rescans the spans for each start.
struct Span
{
    unsigned begin = 0, end = 0;
};
std::vector<unsigned> starts();
std::vector<Span>     spans();
int outsideAgain()
{
    const std::vector<unsigned> at = starts();
    const std::vector<Span>     sp = spans();
    std::size_t                 b  = 0;
    int                         n  = 0;
    for( const unsigned a : at )
    {
        b = 0;
        while( b < sp.size() && sp[b].end <= a )   // SITE
        {
            ++b;
        }
        n += b < sp.size() && sp[b].begin <= a ? 0 : 1;
    }
    return n;
}
''')
fx('cpp','L28','-','equal-run-local','dogfood (lane range), src/quality.h appendSuperLinearRows: the run walk starts from a local holding lower_bound', '''
// L28 one key's run: the walk starts at a binary search held in a local and stops when the key changes.
struct Key
{
    unsigned anchor = 0, site = 0;
    bool operator<( const Key& o ) const { return anchor != o.anchor ? anchor < o.anchor : site < o.site; }
};
std::vector<unsigned> anchors();
std::vector<Key>      keys();
int runs()
{
    const std::vector<unsigned> as = anchors();
    const std::vector<Key>      ks = keys();
    int                         n  = 0;
    for( const unsigned a : as )
    {
        const auto lo = std::lower_bound( ks.begin(), ks.end(), Key{ a, 0 } );
        for( auto it = lo; it != ks.end() && it->anchor == a; ++it )
        {
            ++n;
        }
    }
    return n;
}
''')
fx('cpp','L29','-','filled-once','dogfood (lane range), src/quality.h superLinearSitesOf: a line table filled under `if( t.empty() )` inside the site loop', '''
// L29 a lazy fill: the table is built on the first trip only, under its own emptiness guard.
std::vector<unsigned> sites();
std::string           text();
unsigned lines()
{
    const std::vector<unsigned> ss = sites();
    const std::string           src = text();
    std::vector<unsigned>       starts;
    unsigned                    n = 0;
    for( const unsigned s : ss )
    {
        if( starts.empty() )
        {
            for( unsigned b = 0; b < src.size(); ++b )
            {
                if( src[b] == '\\n' )
                {
                    starts.push_back( b + 1 );
                }
            }
        }
        n += s < starts.size() ? starts[s] : 0;
    }
    return n;
}
''')
fx('cpp','P23','N^2','fill-unguarded','the L29 twin: the same table rebuilt on every trip (no emptiness guard)', '''
// P23 the table is rebuilt for every site: the inner loop walks the whole text each trip.
std::vector<unsigned> sites();
std::string           text();
unsigned linesAgain()
{
    const std::vector<unsigned> ss = sites();
    const std::string           src = text();
    unsigned                    n = 0;
    for( const unsigned s : ss )
    {
        std::vector<unsigned> starts;
        for( unsigned b = 0; b < src.size(); ++b )   // SITE
        {
            if( src[b] == '\\n' )
            {
                starts.push_back( b + 1 );
            }
        }
        n += s < starts.size() ? starts[s] : 0;
    }
    return n;
}
''')
fx('cpp','P21','N^2','nested-stop','CR-PREVIEW 12: a capped inner loop must not hide the scan of the outer loop', '''
// P21 the inner loop stops at a constant; the outer loop still scans a list it grows on every trip.
inline constexpr std::size_t kPeek = 4;
std::vector<std::string> names();
std::vector<std::string> firstSeen()
{
    const std::vector<std::string> ns = names();
    std::vector<std::string>       seen;
    for( const std::string& n : ns )
    {
        int spaces = 0;
        for( std::size_t i = 0; i < n.size(); ++i )
        {
            if( i >= kPeek )
            {
                break;
            }
            spaces += n[i] == ' ' ? 1 : 0;
        }
        if( spaces == 0 && std::find( seen.begin(), seen.end(), n ) == seen.end() )   // SITE
        {
            seen.push_back( n );
        }
    }
    return seen;
}
''')
fx('cpp','L30','-','scope-index','the 0d180e0f6 fix of Q9: each file\'s scope changes indexed once, a binary search per pair (the fixed twin)', '''
// L30 the fix of Q9 (0d180e0f6, src/editcheckdecl.h EditCheckSources::scopes): each file's brace changes are indexed ONCE
// (EditCheckScopeIndex: ascending change offsets and the depth after each), and a pair reads its chain with a binary
// search. Cost: files x bytes + pairs x log. No row.
struct FileText
{
    std::string body;
};
struct Decl
{
    unsigned    file   = 0;
    std::size_t nameAt = 0;
};
struct ScopeIndex
{
    std::vector<std::size_t> changeAt;
    std::vector<int>         depthAfter;
    bool                     ok = false;
};
ScopeIndex scopeIndexOf( const std::string& text )
{
    ScopeIndex index;
    int        depth = 0;
    for( std::size_t i = 0; i < text.size(); ++i )
    {
        if( text[i] == '{' || text[i] == '}' )
        {
            depth += text[i] == '{' ? 1 : -1;
            index.changeAt.push_back( i );
            index.depthAfter.push_back( depth );
        }
    }
    index.ok = depth == 0;
    return index;
}
int chainAt( const ScopeIndex& index, std::size_t offset )
{
    if( !index.ok )
    {
        return -1;
    }
    const auto        at     = std::lower_bound( index.changeAt.begin(), index.changeAt.end(), offset );
    const std::size_t before = std::size_t( at - index.changeAt.begin() );
    return before == 0 ? 0 : index.depthAfter[ before - 1 ];
}
std::vector<char> untiedDecls( const std::vector<FileText>& files, const std::vector<Decl>& decls, const std::vector<int>& defChains )
{
    std::vector<ScopeIndex> scopes;
    scopes.reserve( files.size() );
    for( const FileText& f : files )
    {
        scopes.push_back( scopeIndexOf( f.body ) );
    }
    std::vector<char> untied( decls.size(), 0 );
    for( std::size_t i = 0; i < decls.size(); ++i )
    {
        for( std::size_t j = 0; j < defChains.size() && !untied[i]; ++j )
        {
            const int declChain = chainAt( scopes[ decls[i].file ], decls[i].nameAt );   // SITE
            untied[i]           = declChain < 0 || declChain != defChains[j] ? 1 : 0;
        }
    }
    return untied;
}
''')
# ---------------------------------------------------------------- C
fx('c','P1','N^2','prefix-scan','synthetic C: strlen of the growing buffer on every append', '''
/* P1 C: strcat appends to a buffer whose length is re-measured on every trip (the classic Schlemiel). */
#include <string.h>
void joinAll( char* buf, const char* const* parts, size_t n )
{
    char local[4096];
    local[0] = 0;
    for( size_t i = 0; i < n; ++i )
    {
        strcat( local, parts[i] );   /* SITE */
    }
    strcpy( buf, local );
}
''')
fx('c','Q2','?','head-condition','synthetic C: strlen of a loaded string in the loop condition is N^2; S1 reads the operations of a loop body, not of its own condition (later rule)', '''
/* Q2 C: strlen( s ) in the loop condition is re-run on every trip; s is a whole file's text. */
#include <string.h>
char* loadText( const char* path );
int upperCount( const char* path )
{
    char* s = loadText( path );
    int   n = 0;
    for( size_t i = 0; i < strlen( s ); ++i )   /* SITE */
    {
        n += s[i] >= 'A' && s[i] <= 'Z';
    }
    return n;
}
''')
fx('c','L3','-','constant','synthetic C: strlen of a fixed 256-byte buffer in the loop condition', '''
/* L3 C: strlen( s ) re-run each trip, but s is a fixed 256-byte array: bounded by a constant. */
#include <string.h>
int upperCountFixed( void )
{
    char s[256] = "a fixed buffer the loop reads";
    int  n      = 0;
    for( size_t i = 0; i < strlen( s ); ++i )
    {
        n += s[i] >= 'A' && s[i] <= 'Z';
    }
    return n;
}
''')
fx('c','L1','-','item','synthetic C: strchr inside each item string', '''
/* L1 C: strchr over each item string: linear in total. */
#include <string.h>
int slashed( const char* const* names, size_t n )
{
    int hits = 0;
    for( size_t i = 0; i < n; ++i )
    {
        hits += strchr( names[i], '/' ) != 0;
    }
    return hits;
}
''')
fx('c','L2','-','hoisted','synthetic C: the length measured once before the loop', '''
/* L2 C: the strlen is hoisted out of the loop. */
#include <string.h>
int lowerCount( void )
{
    char         s[256] = "a fixed buffer the loop reads";
    const size_t len    = strlen( s );
    int          n      = 0;
    for( size_t i = 0; i < len; ++i )
    {
        n += s[i] >= 'a' && s[i] <= 'z';
    }
    return n;
}
''')

for (lang, ident), (order, cls, note, body, ext) in sorted(F.items()):
    d = os.path.join(root, lang, ident)
    os.makedirs(d, exist_ok=True)
    src = body if lang == 'c' else HDR + body
    with open(os.path.join(d, 'site.' + ext), 'w') as f:
        f.write(src)
    with open(os.path.join(d, 'expect.tsv'), 'w') as f:
        f.write('order\tclass\tnote\n%s\t%s\t%s\n' % (order, cls, note))
print(len(F), 'fixtures')
