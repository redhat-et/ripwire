#pragma once

#include "externalnames.h"
#include "infra/sortutil.h"
#include "model.h"
#include "resolve.h"            // RubyBaseScope, rubyInnermostOpen, rubyResolveMixinConstant

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace rw
{

// THE RAILS FRAMEWORK ROWS of the builtin-method gate (test/rubyframeworknamescheck.sh; graph.h BuiltinMethodGate, which
// reads the tables this returns beside the language's builtin table; the names and their generator commands are in
// externalnames.h). A framework's table joins when the tree USES the framework and does not DEFINE it:
//   * uses: a constant the tree writes as a superclass, a mixin, a receiver, an argument or a rescued class
//     (Include::isSymbolic, the constant as written) has one of the row's namespaces as its first segment —
//     `< ActiveRecord::Base`, `extend ActiveSupport::Concern`, `Rails.logger`, `rescue ActiveRecord::RecordNotFound`;
//   * defines: the tree opens the row's home constant. The Rails gems' own trees open it (lib/active_record/relation/
//     query_methods.rb opens ActiveRecord::QueryMethods), and their methods are in-tree definitions the gate has no reason
//     to doubt, so those trees keep their maps.
// Ruby-only: the evidence is Ruby's constant spelling and Ruby's constant index (resolve.h RubyBaseScope::opened; a tree with
// no Ruby superclass or mixin has no base scope, and rubyFrameworksInUse then builds the constants alone).
struct RubyFrameworkRow
{
    std::string_view        home;         // a constant whose open shows the tree defines the framework: the row stays off
    const std::string_view* uses;         // the namespaces whose constants show the tree uses it (sorted)
    std::size_t             usesCount;
    const std::string_view* names;        // the framework's method names (sorted)
    std::size_t             namesCount;
};
inline constexpr RubyFrameworkRow kRubyFrameworkRows[] = {
    { "ActiveSupport::Concern", externalnames::kRailsNamespaces, std::size( externalnames::kRailsNamespaces ),
      externalnames::kRubyActiveSupportMethodNames, std::size( externalnames::kRubyActiveSupportMethodNames ) },
    { "ActiveRecord::QueryMethods", externalnames::kActiveRecordNamespaces, std::size( externalnames::kActiveRecordNamespaces ),
      externalnames::kRubyActiveRecordMethodNames, std::size( externalnames::kRubyActiveRecordMethodNames ) },
};

// Does the constant as written (`::ActiveRecord::Base`, `Rails`) start with one of `namespaces` as its first segment?
inline bool rubyConstantUnder( std::string_view written, std::span<const std::string_view> namespaces ) noexcept
{
    written                     = written.starts_with( "::" ) ? written.substr( 2 ) : written;
    const std::string_view head = written.substr( 0, written.find( "::" ) );
    return sortutil::binarySearch( namespaces.begin(), namespaces.end(), head, sortutil::svLess );
}

// Ruby's own classes and modules of values, whose objects reach a call with no constant written: `args.second` runs the tree's
// `class Array; def second`. A Rails tree loads every one, so a top-level open is a reopen, never the application's own
// class; `Billing::Array` is another constant. Data is left out: an application on an older Ruby may define its own. Sorted.
inline constexpr std::string_view kRubyCoreClasses[] = {
    "Array", "BigDecimal", "Class", "Comparable", "Complex", "Date", "DateTime", "Enumerable", "Enumerator", "Exception", "FalseClass", "File", "Float",
    "Hash", "IO", "Integer", "MatchData", "Method", "Module", "NilClass", "Numeric", "Pathname", "Proc", "Range", "Rational", "Regexp", "Set",
    "StandardError", "String", "Struct", "Symbol", "Time", "TrueClass"
};
static_assert( std::ranges::is_sorted( kRubyCoreClasses ), "kRubyCoreClasses must be sorted (binary search)" );

inline bool rubyCoreClass( std::string_view constant ) noexcept
{
    return sortutil::binarySearch( std::begin( kRubyCoreClasses ), std::end( kRubyCoreClasses ), constant, sortutil::svLess );
}

// What the framework rows give the gate in one tree: the method tables in use, and the in-tree defs of those names that the
// framework's own classes, or every object, answer.
struct RubyFrameworks
{
    std::vector<std::span<const std::string_view>> tables;   // each strictly sorted
    HashSet<NodeId>                                ownDefs;  // see rubyFrameworkOwnDefs

    // Is `name`, a call or a def written in `lang`, a Ruby one spelled like a method of a framework in use?
    bool names( Lang lang, std::string_view name ) const
    {
        const auto holds = [ & ]( std::span<const std::string_view> table ) { return sortutil::binarySearch( table.begin(), table.end(), name, sortutil::svLess ); };
        return lang == Lang::Ruby && std::ranges::any_of( tables, holds );
    }
};

// Does call `r` patch a framework: a call on one of its constants that hands its arguments over (`ActiveRecord::Relation.prepend(
// M )`, `ActiveRecord::Base.send( :include, M )`), or `ActiveSupport.on_load( … ) do`, whose block runs as the class's body?
// A core class takes a mixin the same way (`String.include( M )`), by the two verbs that reach its objects alone: `extend`
// reaches the class only, and `Object.send( :remove_const, … )` is no mixin.
inline bool rubyPatchesFramework( const Reference& r )
{
    static constexpr std::string_view kVerbs[] = { "extend", "include", "on_load", "prepend", "public_send", "send" };
    if( r.recv != RecvKind::NamedVar || std::ranges::find( kVerbs, std::string_view( r.calleeName ) ) == std::end( kVerbs ) )
    {
        return false;
    }
    const std::string_view path = r.fieldName();   // the receiver's constant as written; a one-segment constant is recvVar's
    const std::string_view on   = path.empty() ? std::string_view( r.recvVar ) : path;
    return rubyConstantUnder( on, externalnames::kRailsNamespaces )
        || ( ( r.calleeName == "include" || r.calleeName == "prepend" ) && rubyCoreClass( on.starts_with( "::" ) ? on.substr( 2 ) : on ) );
}

// Is `r` a mixin with no receiver (`prepend M`): the class body's, or an on_load block's?
inline bool rubyBareMixin( const Reference& r )
{
    return r.recv == RecvKind::None && ( r.calleeName == "extend" || r.calleeName == "include" || r.calleeName == "prepend" );
}

// The in-tree module a written constant names where `inc` writes it; empty for a class, which is never mixed in, and for a
// constant the tree never opens.
inline std::string rubyModuleNamedBy( const IngestResult& ing, const RubyBaseScope& bases, const Include& inc )
{
    const std::vector<RubyOpenRec>& opens    = bases.ix.opensByFile[ inc.fileId ];
    const std::uint32_t             at       = rubyInnermostOpen( opens, inc.byte );
    const std::string_view          written  = inc.target;
    std::string                     constant = at != kNoFile ? rubyResolveMixinConstant( bases.opened, opens, at, written )
                                                             : std::string( written.starts_with( "::" ) ? written.substr( 2 ) : written );
    const auto                      symbols  = bases.classesByFqn.find( constant );
    const bool                      module   = symbols != bases.classesByFqn.end() && ing.symbols[ symbols->second.front() ].kind == SymKind::Other;
    return module ? constant : std::string {};
}

// One call or one written constant of a file that patches a framework.
struct RubyPatchEvent
{
    std::uint32_t    fileId;
    std::uint32_t    byte;
    const Reference* call;       // null for a constant
    const Include*   constant;   // null for a call
};

// The calls and constants of every file that patches a framework, in source order.
inline std::vector<RubyPatchEvent> rubyPatchEvents( const IngestResult& ing, std::size_t fileCount )
{
    std::vector<char>           patching( fileCount, 0 );
    std::vector<RubyPatchEvent> events;
    const auto isCall = [ & ]( const Reference& r ) { return r.lang == Lang::Ruby && r.role == RefRole::Call && !r.isInherit && r.fileId < fileCount; };
    for( const Reference& r : ing.references )
    {
        if( isCall( r ) && rubyPatchesFramework( r ) )
        {
            patching[ r.fileId ] = 1;
        }
    }
    for( const Reference& r : ing.references )
    {
        if( isCall( r ) && patching[ r.fileId ] != 0 )
        {
            events.push_back( { r.fileId, r.startByte, &r, nullptr } );
        }
    }
    for( const Include& inc : ing.includes )
    {
        if( inc.isSymbolic && inc.fileId < fileCount && patching[ inc.fileId ] != 0 )
        {
            events.push_back( { inc.fileId, inc.byte, nullptr, &inc } );
        }
    }
    // a bare `prepend M` states its constant at the call's own byte: the call goes first
    std::ranges::stable_sort( events, {}, []( const RubyPatchEvent& e ) { return std::tuple( e.fileId, e.byte, e.call == nullptr ); } );
    return events;
}

// The modules the tree hands to a framework's classes, by constant: one sweep over each patching file's calls and constants
// in source order. A patching call hands over the constants up to the next call; after an on_load, so does each bare mixin
// written in the class or module body the on_load is written in, whatever the block calls in between. Two floors: a file's
// constants are indexed at their first mention in a scope, so a module passed to something else first is not seen here, and
// its methods ask for evidence like any other; and no block's end is recorded, so a bare mixin of that body written after
// the block reads as the block's.
inline HashSet<std::string> rubyFrameworkPatches( const IngestResult& ing, const RubyBaseScope& bases )
{
    HashSet<std::string> out;
    std::uint32_t        fileId = kNoFile;
    bool                 handed = false;
    bool                 loaded = false;     // an on_load is behind us in this file, written in body `body`
    std::uint32_t        body   = kNoFile;
    for( const RubyPatchEvent& e : rubyPatchEvents( ing, bases.ix.opensByFile.size() ) )
    {
        loaded = loaded && e.fileId == fileId;
        handed = handed && e.fileId == fileId;
        fileId = e.fileId;
        if( e.call != nullptr )
        {
            const std::uint32_t at     = rubyInnermostOpen( bases.ix.opensByFile[ fileId ], e.byte );
            const bool          onLoad = e.call->calleeName == "on_load" && rubyPatchesFramework( *e.call );
            handed = rubyBareMixin( *e.call ) ? loaded && at == body : !onLoad && rubyPatchesFramework( *e.call );
            loaded = loaded || onLoad;
            body   = onLoad ? at : body;
        }
        else if( std::string module = handed ? rubyModuleNamedBy( ing, bases, *e.constant ) : std::string {}; !module.empty() )
        {
            out.insert( std::move( module ) );
        }
    }
    return out;
}

// Every module whose methods a framework's objects answer: the ones the tree hands them (rubyFrameworkPatches), the ones a
// framework class it reopens (one under `own`), a class every object descends from (`everyObject`) or a core class mixes in,
// and what all of those include in turn. `constants` is graph.h RubyConstantAncestry.
template<class Constants>
inline HashSet<std::string> rubyHandedModules( const IngestResult& ing, const RubyBaseScope& bases, const Constants& constants,
                                               std::span<const std::string_view> own, std::span<const std::string_view> everyObject )
{
    HashSet<std::string>     handed = rubyFrameworkPatches( ing, bases );
    std::vector<std::string> open( everyObject.begin(), everyObject.end() );
    open.insert( open.end(), std::begin( kRubyCoreClasses ), std::end( kRubyCoreClasses ) );
    for( const auto& [ constant, edges ] : constants.sides )
    {
        for( const auto& e : edges )
        {
            if( Constants::mixesIn( e ) && rubyConstantUnder( constant, own ) )
            {
                handed.insert( e.fqn );
            }
        }
    }
    open.insert( open.end(), handed.begin(), handed.end() );
    constants.handOn( std::move( open ), handed, []( const std::string& ) {} );
    return handed;
}

// The in-tree defs, named in one of `tables`, that need no mention in the caller's file: Ruby runs them on the framework's own
// objects. A def counts when the innermost class or module around it is one of `everyObject` (a reopened Object, Kernel,
// BasicObject), a constant under `own`, the namespaces of the frameworks the tree does not define (`class ActiveRecord::
// Relation; def pluck` is a reopen there, and a definition in ActiveRecord's own tree), or a module one of those answers
// (rubyHandedModules). Any table's name counts on any of them: `Relation#present?` is ActiveSupport's name on
// ActiveRecord's class. So does an instance method of a core class (kRubyCoreClasses); a singleton one (`singleton`, by symbol)
// answers only the class itself, which its caller writes.
template<class Singleton>
inline HashSet<NodeId> rubyFrameworkOwnDefs( const IngestResult& ing, const RubyBaseScope& bases, const HashSet<std::string>& handed,
                                             const RubyFrameworks& frameworks, std::span<const std::string_view> own, std::span<const std::string_view> everyObject,
                                             const Singleton& singleton )
{
    HashSet<NodeId> out;
    for( const Symbol& s : ing.symbols )
    {
        if( ( s.kind != SymKind::Function && s.kind != SymKind::Method ) || s.fileId >= bases.ix.opensByFile.size() || !frameworks.names( s.lang, s.name ) )
        {
            continue;
        }
        const std::vector<RubyOpenRec>& opens = bases.ix.opensByFile[ s.fileId ];
        const std::uint32_t             at    = rubyInnermostOpen( opens, s.sigStartByte );
        const std::string_view          owner = at != kNoFile ? std::string_view( opens[ at ].fqn ) : std::string_view {};
        if( at != kNoFile && ( std::ranges::find( everyObject, owner ) != everyObject.end() || rubyConstantUnder( owner, own ) || handed.find( opens[ at ].fqn ) != handed.end()
                               || ( rubyCoreClass( owner ) && !singleton( s.id ) ) ) )
        {
            out.insert( s.id );
        }
    }
    return out;
}

// The rows whose framework the tree uses and does not define, in row order, and the defs they keep. `bases` holds no constant
// in a tree with no Ruby superclass or mixin: the constants are then indexed here, once a row is in use.
template<class Constants, class Singleton>
inline RubyFrameworks rubyFrameworksInUse( const IngestResult& ing, const RubyBaseScope& bases, const Constants& constants, std::span<const std::string_view> everyObject,
                                           const Singleton& singleton )
{
    const auto uses = [ & ]( const RubyFrameworkRow& row )
    {
        return std::ranges::any_of( ing.includes, [ & ]( const Include& inc ) { return inc.isSymbolic && rubyConstantUnder( inc.target, { row.uses, row.usesCount } ); } );
    };
    RubyFrameworks out;
    if( std::ranges::none_of( kRubyFrameworkRows, uses ) )
    {
        return out;
    }
    const RubyBaseScope           alone = bases.ix.opensByFile.empty() ? rubyConstantScope( ing ) : RubyBaseScope {};
    const RubyBaseScope&          scope = bases.ix.opensByFile.empty() ? alone : bases;
    std::vector<std::string_view> own;   // the namespaces of the frameworks the tree does not define
    for( const RubyFrameworkRow& row : kRubyFrameworkRows )
    {
        if( scope.opened.find( std::string( row.home ) ) != scope.opened.end() )
        {
            continue;
        }
        own.push_back( row.home.substr( 0, row.home.find( "::" ) ) );
        if( uses( row ) )
        {
            out.tables.emplace_back( row.names, row.namesCount );
        }
    }
    std::ranges::sort( own );
    if( !out.tables.empty() )
    {
        out.ownDefs = rubyFrameworkOwnDefs( ing, scope, rubyHandedModules( ing, scope, constants, own, everyObject ), out, own, everyObject, singleton );
    }
    return out;
}

} // namespace rw
