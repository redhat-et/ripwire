#pragma once

#include "model.h"
#include "filter.h"             // hasDirSegment
#include "infra/sortutil.h"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace rw
{

// THE SELF OF AN RSPEC EXAMPLE GROUP (test/rubygroupselfcheck.sh; parser version 462 records it — model.h
// LocalBindKind::RubyGroupSelf / RubyGroupMixin, written by ingest_ruby.h captureRubyExampleGroups).
//
// Inside `RSpec.describe … do` the block is evaluated on a new example-group class, and `it`, `let` and `before` blocks
// run on an instance of it, so a receiver-less call there is sent to the group (or its example) and Ruby answers it from
// that object's lookup: the defs written in the group and its parents, the modules the groups mix in (`config.include M`,
// `include M` in a group), RSpec's own modules, then Object, where a top-level def lives. RSpec, FactoryBot and Capybara
// are outside the tree; an application class's method is in no example's lookup at all. graph.h RubyTopSelf asks this
// index two questions — is a call inside a group, and is a candidate a method the groups take from a module they mix in —
// and decides the rest beside main's and a view's self. Ruby-only (see captureRubyExampleGroups).
struct RubyGroupSelf
{
    using Span = std::pair<std::uint32_t, std::uint32_t>;   // [start, end) bytes of a block
    std::vector<std::vector<Span>> groups;                  // per file: the outermost group blocks, sorted, disjoint
    std::vector<std::vector<Span>> shared;                  // per file: the same for a shared group and a configure block
    std::vector<std::vector<Span>> holes;                   // per file: the outermost blocks inside them whose self is another
                                                            // object's, sorted, disjoint
    HashMap<std::string, std::vector<std::string>> mixins;  // the modules the groups take in and their ancestors: final segment,
                                                            // as the index names every Ruby owner → the paths they are written by
    HashSet<NodeId>                mixed;                   // the defs those modules hand an example or a group (noteMixedDefs)

    // The last span of `spans` that starts at or before `byte` contains it? (sorted and disjoint: one probe)
    static bool inside( const std::vector<Span>& spans, std::uint32_t byte ) noexcept
    {
        const auto after = sortutil::upperBound( spans, byte, std::less<> {}, &Span::first );
        return after != spans.begin() && byte < std::prev( after )->second;
    }

    // The self at `byte` of file `fileId`, as a key: the group's inside a group's block, an unknown object's inside a block there
    // that hands self elsewhere (kBlockKey), and nullptr outside every group.
    const std::string* keyAt( std::uint32_t fileId, std::uint32_t byte ) const noexcept
    {
        if( fileId >= groups.size() || !( inside( groups[ fileId ], byte ) || inside( shared[ fileId ], byte ) ) )
        {
            return nullptr;
        }
        return inside( holes[ fileId ], byte ) ? &blockKeys[ fileId ] : &keys[ fileId ];
    }

    // Is a def starting at `byte` of file `fileId` written inside a group that is not shared? Then it is that group's
    // method, which no other file's group reaches: the defs a group's lookup reaches with no class around them are its own
    // file's, a shared group's (`include_context` brings them in) and the true top-level ones (a spec/support helper).
    bool groupDef( std::uint32_t fileId, std::uint32_t byte ) const noexcept
    {
        return fileId < groups.size() && inside( groups[ fileId ], byte );
    }

    // Is candidate `s` a def written inside ANOTHER file's unshared group, seen from file `callerFile`? No object there has it.
    bool foreignGroupDef( const Symbol& s, std::uint32_t callerFile ) const noexcept
    {
        return s.lang == Lang::Ruby && s.scope.empty() && s.fileId != callerFile && groupDef( s.fileId, s.sigStartByte );
    }

    // Is candidate `s` out of every lookup a group in file `callerFile` makes, whoever owns it? A definition in another
    // language (an application's JavaScript `create`), and another file's group's def.
    bool outOfReach( const Symbol& s, std::uint32_t callerFile ) const noexcept
    {
        return s.lang != Lang::Ruby || foreignGroupDef( s, callerFile );
    }

    // Is `owner` a name the groups mix in? A name alone: two modules, or a module and a class, may share it (noteMixedDefs
    // tells them apart). Class and Module count as mixed in: at its own body a group is a class object, which answers both; an
    // example answers neither, and the candidate is kept there too (test/rubygroupselfcheck.sh floor (e)).
    bool mixes( const std::string& owner ) const { return owner == "Class" || owner == "Module" || mixins.find( owner ) != mixins.end(); }

    // Is the module nested at `path` (`Test::Helper::Formula`), whose name is `owner`, one the groups mix in? As far as both are
    // written: an include states a path relative to where it stands, so either may be the other's tail.
    bool mixesPath( const std::string& owner, std::string_view path ) const;

    // Does a module the groups mix in hand them candidate `c`?
    bool handedIn( NodeId c ) const { return mixed.find( c ) != mixed.end(); }

    // A group's self, as the key graph.h's Ruby lookups carry it: "<group>N" for file N, so the lookup knows its own file.
    // "<block>N" is the self of a block in file N's groups that another object runs: any object, so every candidate stays but a
    // def another file's group holds.
    static constexpr std::string_view kKey      = "<group>";
    static constexpr std::string_view kBlockKey = "<block>";
    static_assert( kKey.size() == kBlockKey.size(), "fileOf reads the file number behind either key" );
    static bool isKey( std::string_view self ) noexcept { return self.starts_with( kKey ); }
    static bool isBlockKey( std::string_view self ) noexcept { return self.starts_with( kBlockKey ); }
    static std::uint32_t fileOf( std::string_view self ) noexcept
    {
        std::uint32_t file = 0;
        std::from_chars( self.data() + kKey.size(), self.data() + self.size(), file );
        return file;
    }

    // Building, in this order: one span record and one mixin name at a time; the defs the mixins hand over; then,
    // with every hole known, the outermost ones and the per-file keys.
    void noteSpan( const Binding& b );
    void noteMixin( std::string_view name );
    bool sortGroups();   // the group and shared spans in order; false when the tree has none
    void noteMixedDefs( const IngestResult& ing, const HashSet<std::uint64_t>& singletons );
    void finish();
    std::vector<std::string> keys;        // per file: its groups' self key (empty for a file with none)
    std::vector<std::string> blockKeys;   // per file: the key of a block there another object runs
};

// RubyGroupSelf's builders, in the order buildRubyGroupSelf calls them.
inline void RubyGroupSelf::noteSpan( const Binding& b )
{
    auto& into = b.importedName == kRubyGroupHoleMark ? holes : b.importedName == kRubyGroupSharedMark ? shared : groups;
    into[ b.fileId ].emplace_back( b.spanStart, b.spanEnd );
}

// The final segment of a constant as written (`Test::Helper::Formula` → `Formula`).
inline std::string_view rubyFinalSegment( std::string_view name ) noexcept
{
    const std::size_t cut = name.rfind( "::" );
    return cut == std::string_view::npos ? name : name.substr( cut + 2 );
}

inline void RubyGroupSelf::noteMixin( std::string_view name )
{
    const std::string_view path  = name.starts_with( "::" ) ? name.substr( 2 ) : name;
    auto&                  paths = mixins[ std::string( rubyFinalSegment( path ) ) ];
    if( std::ranges::find( paths, path ) == paths.end() )
    {
        paths.emplace_back( path );
    }
}

// Is `tail` the last segments of `path`, or all of it?
inline bool rubyPathTail( std::string_view path, std::string_view tail ) noexcept
{
    return path.ends_with( tail ) && ( path.size() == tail.size() || path.substr( 0, path.size() - tail.size() ).ends_with( "::" ) );
}

inline bool RubyGroupSelf::mixesPath( const std::string& owner, std::string_view path ) const
{
    const auto at = mixins.find( owner );
    return at != mixins.end() && std::ranges::any_of( at->second, [ & ]( const std::string& written ) { return rubyPathTail( path, written ) || rubyPathTail( written, path ); } );
}

// A position in the tree, as one key: a def's own start (Symbol::sigStartByte) joins the binding recorded at it.
inline std::uint64_t rubySiteKey( std::uint32_t fileId, std::uint32_t startByte ) noexcept
{
    return ( std::uint64_t( fileId ) << 32 ) | startByte;
}

// The sites of the tree's singleton defs — `def self.m`, a def or an accessor in `class << self` — which a class or a module
// answers itself; a concern's class methods, marked as each includer's, are not among them.
inline HashSet<std::uint64_t> rubyOwnSingletonSites( const IngestResult& ing )
{
    HashSet<std::uint64_t> sites;
    for( const Binding& b : ing.bindings )
    {
        if( b.kind == LocalBindKind::RubySingletonDef && b.typeName.empty() && b.importedName.empty() )
        {
            sites.insert( rubySiteKey( b.fileId, b.startByte ) );
        }
    }
    return sites;
}

// The defs the mixed-in modules hand over. Ruby mixes in a MODULE's instance methods: a method of a class whose final segment
// a mixed-in module shares (`class Formula` beside `include Test::Helper::Formula`) is none, nor is one of another module of
// that name (`Debrew::Formula`), so a def counts when the innermost class or module around it is a `module` body nested where
// the include says (mixesPath), and a module's own singleton method (`def self.m`, a def in `class << self`)
// does not. A concern's class methods, which a binding marks as each includer's, do. One sweep over the Ruby symbols in
// source order, with the open class and module bodies on a stack.
inline void RubyGroupSelf::noteMixedDefs( const IngestResult& ing, const HashSet<std::uint64_t>& singletons )
{
    const auto opens = []( const Symbol& s ) { return s.kind == SymKind::Class || s.kind == SymKind::Other; };   // a class, a module
    std::vector<const Symbol*> order;
    for( const Symbol& s : ing.symbols )
    {
        if( s.lang == Lang::Ruby && ( opens( s ) || ( !s.scope.empty() && mixes( s.scope ) ) ) )
        {
            order.push_back( &s );
        }
    }
    std::sort( order.begin(), order.end(), []( const Symbol* a, const Symbol* b )
    {
        return std::tie( a->fileId, a->sigStartByte, b->endByte, a->id ) < std::tie( b->fileId, b->sigStartByte, a->endByte, b->id );
    } );
    std::vector<const Symbol*> open;
    std::string                path;
    const auto                 nested = [ & ]() -> const std::string&   // where the innermost open body sits: `Test::Helper::Formula`
    {
        path.clear();
        for( const Symbol* o : open )
        {
            path += ( path.empty() ? "" : "::" ) + o->name;
        }
        return path;
    };
    for( const Symbol* s : order )
    {
        while( !open.empty() && ( open.back()->fileId != s->fileId || open.back()->endByte <= s->sigStartByte ) )
        {
            open.pop_back();
        }
        if( opens( *s ) )
        {
            open.push_back( s );
        }
        else if( s->scope == std::string_view( "Class" ) || s->scope == std::string_view( "Module" )
                 || ( !open.empty() && open.back()->kind == SymKind::Other && singletons.find( rubySiteKey( s->fileId, s->sigStartByte ) ) == singletons.end()
                      && mixesPath( s->scope, nested() ) ) )
        {
            mixed.insert( s->id );
        }
    }
}

inline bool RubyGroupSelf::sortGroups()
{
    bool any = false;
    for( auto* perFile : { &groups, &shared } )
    {
        for( std::vector<Span>& spans : *perFile )
        {
            std::sort( spans.begin(), spans.end() );
            any = any || !spans.empty();
        }
    }
    return any;
}

inline void RubyGroupSelf::finish()
{
    for( std::vector<Span>& spans : holes )   // sorted, each one inside another dropped: `inside` probes one span
    {
        std::sort( spans.begin(), spans.end(), []( const Span& a, const Span& b ) { return a.first != b.first ? a.first < b.first : a.second > b.second; } );
        std::uint32_t end = 0;
        std::erase_if( spans, [ & ]( const Span& s ) { const bool nested = s.second <= end; end = std::max( end, s.second ); return nested; } );
    }
    keys.resize( groups.size() );
    blockKeys.resize( groups.size() );
    for( std::uint32_t f = 0; f < groups.size(); ++f )
    {
        if( !groups[ f ].empty() || !shared[ f ].empty() )
        {
            keys[ f ]      = std::string( kKey ) + std::to_string( f );
            blockKeys[ f ] = std::string( kBlockKey ) + std::to_string( f );
        }
    }
}

// Does a group's mixin record count? A described constant (kRubyGroupDescribedMark) only in a helper spec by rspec-rails'
// location rule (infer_spec_type_from_file_location!: a file under spec/helpers/); every other record always.
// A file's top-level `include M` (LocalBindKind::RubyMainMixin, ingest_ruby.h captureRubyMainMixins) counts as a group's: it
// mixes M into Object, so every example answers M's methods; a top-level `extend M` gives them to the main object alone.
inline bool rubyGroupMixinKept( const IngestResult& ing, const Binding& b ) noexcept
{
    if( b.typeName.empty() || b.kind != LocalBindKind::RubyGroupMixin )
    {
        return !b.typeName.empty() && b.kind == LocalBindKind::RubyMainMixin && b.importedName == std::string_view( "include" );
    }
    return b.importedName != kRubyGroupDescribedMark || ( b.fileId < ing.files.size() && hasDirSegment( ing.files[ b.fileId ], "spec/helpers/" ) );
}

// The module a kept mixin record names, and every name above it, into `out.mixins`.
template<class Ancestors>
inline void rubyNoteMixedModule( const std::string& written, const Ancestors& ancestorsOf, RubyGroupSelf& out )
{
    const std::string name( rubyFinalSegment( written ) );
    out.noteMixin( written );
    for( const std::string& a : ancestorsOf( name ) )   // the module itself first, which `written` states better
    {
        if( a != name )
        {
            out.noteMixin( a );
        }
    }
}

// THE BLOCKS AN IN-TREE OBJECT RUNS ON ITSELF. `CmdParser.new( … ) do switch "--a" end` and `formula do service do … end end`
// are written in an example, and their self is the parser and the new Formula class. A block handed to a call is read as
// another object's on evidence only: the class (or an ancestor) has an `initialize` that takes a block as a value, or the
// method — one the group reaches, or a class's own (`Steps.build do … end`) — hands its block to such a call, to
// `instance_eval` and its kin, or on to another such method. LocalBindKind::RubyBlockTaker states where each def's block goes.
// A constructor or a method that only yields leaves self alone, and so does one outside the tree (`Array.new( 3 ) { … }`,
// `travel_to t do … end`).
struct RubyBlockHands
{
    const RubyGroupSelf&                      groups;
    HashSet<std::string>                      constructors;   // the owners of an `initialize` that takes a block
    HashMap<std::string, std::vector<NodeId>> rebinders;      // the defs known to run their block on another object, by name;
                                                              // a class's own by `Const.m`

    // Does a block written in file `file` and handed to `name` — a method for kRubyBlockToMethod, a class's constructor for
    // kRubyBlockToNew — run on another object, by what is known so far?
    template<class Ancestors, class Rooted>
    bool rebinds( const IngestResult& ing, std::string_view mark, const std::string& name, std::uint32_t file, const Ancestors& ancestorsOf, const Rooted& rooted ) const
    {
        if( mark == kRubyBlockToNew )
        {
            return std::ranges::any_of( ancestorsOf( name ), [ & ]( const std::string& a ) { return constructors.find( a ) != constructors.end(); } );
        }
        if( const std::size_t dot = name.find( '.' ); dot != std::string::npos )
        {
            return std::ranges::any_of( ancestorsOf( name.substr( 0, dot ) ), [ & ]( const std::string& a ) { return rebinders.find( a + name.substr( dot ) ) != rebinders.end(); } );
        }
        const auto defs = mark == kRubyBlockToMethod ? rebinders.find( name ) : rebinders.end();
        return mark == kRubyGroupHoleMark || ( defs != rebinders.end() && std::ranges::any_of( defs->second, [ & ]( NodeId d )
        {
            const Symbol& s = ing.symbols[ d ];
            return ( rooted( s.scope ) || groups.handedIn( d ) ) && !groups.outOfReach( s, file );
        } ) );
    }
};

// A helper hands its block to a helper: how many such steps are followed (`service_formula` → `formula` → Class.new is two).
inline constexpr std::size_t kRubyBlockHandSteps = 8;

// The blocks of `handed` (RubyGroupSelf records marked kRubyBlockToMethod / kRubyBlockToNew) that another object runs, added to
// `out.holes`.
template<class Ancestors, class Rooted>
inline void rubyNoteHandedBlocks( const IngestResult& ing, const std::vector<const Binding*>& handed, const HashSet<std::uint64_t>& singletons,
                                  const Ancestors& ancestorsOf, const Rooted& rooted, RubyGroupSelf& out )
{
    RubyBlockHands hands { .groups = out, .constructors = {}, .rebinders = {} };
    std::vector<const Binding*> takers;
    HashMap<std::uint64_t, NodeId> defAt;   // a taker's site → its def
    for( const Binding& b : ing.bindings )
    {
        if( b.kind == LocalBindKind::RubyBlockTaker )
        {
            takers.push_back( &b );
            defAt.try_emplace( rubySiteKey( b.fileId, b.startByte ), kNoNode );
        }
    }
    for( const Symbol& s : ing.symbols )
    {
        const auto at = s.lang == Lang::Ruby && !handed.empty() ? defAt.find( rubySiteKey( s.fileId, s.sigStartByte ) ) : defAt.end();
        if( at != defAt.end() )
        {
            at->second = s.id;
            if( s.name == "initialize" )
            {
                hands.constructors.insert( s.scope );
            }
        }
    }
    HashSet<NodeId> known;
    bool            grew = !handed.empty();
    for( std::size_t step = 0; grew && step < kRubyBlockHandSteps; ++step )
    {
        grew = false;
        for( const Binding* t : takers )
        {
            const std::uint64_t site = rubySiteKey( t->fileId, t->startByte );
            const NodeId        d    = defAt.find( site )->second;
            if( d != kNoNode && known.find( d ) == known.end() && hands.rebinds( ing, t->importedName, t->typeName.str(), t->fileId, ancestorsOf, rooted ) )
            {
                known.insert( d );
                const Symbol& s = ing.symbols[ d ];
                hands.rebinders[ singletons.find( site ) != singletons.end() ? s.scope + "." + s.name : s.name ].push_back( d );
                grew = true;
            }
        }
    }
    for( const Binding* h : handed )
    {
        if( hands.rebinds( ing, h->importedName, h->typeName.str(), h->fileId, ancestorsOf, rooted ) )
        {
            out.holes[ h->fileId ].emplace_back( h->spanStart, h->spanEnd );
        }
    }
}

// RubyGroupSelf over one ingest. `ancestorsOf( name )` lists a module and every name above it (graph.h RubySelfReach's,
// over the Ruby inheritance graph with mixins), so a module the groups include brings its own mixins along; `rooted( owner )`
// says whether a def of that owner is every object's (none, or a reopened instance root).
template<class Ancestors, class Rooted>
inline RubyGroupSelf buildRubyGroupSelf( const IngestResult& ing, const Ancestors& ancestorsOf, const Rooted& rooted )
{
    RubyGroupSelf out;
    out.groups.resize( ing.files.size() );
    out.shared.resize( ing.files.size() );
    out.holes.resize( ing.files.size() );
    std::vector<const Binding*> handed;   // the blocks whose self what they are handed to decides
    for( const Binding& b : ing.bindings )
    {
        if( rubyGroupMixinKept( ing, b ) )
        {
            rubyNoteMixedModule( std::string( b.typeName.str() ), ancestorsOf, out );
        }
        else if( b.kind == LocalBindKind::RubyGroupSelf && b.fileId < ing.files.size() )
        {
            b.typeName.empty() ? out.noteSpan( b ) : handed.push_back( &b );
        }
    }
    if( out.sortGroups() )
    {
        const HashSet<std::uint64_t> singletons = rubyOwnSingletonSites( ing );
        out.noteMixedDefs( ing, singletons );
        rubyNoteHandedBlocks( ing, handed, singletons, ancestorsOf, rooted, out );
    }
    out.finish();
    return out;
}

} // namespace rw
