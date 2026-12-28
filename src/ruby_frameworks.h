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
// Ruby-only: the evidence is Ruby's constant spelling and Ruby's constant index (resolve.h RubyBaseScope::opened, empty in a
// tree with no Ruby superclass or mixin — the home test then finds nothing and only the uses test decides).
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

// What the framework rows give the gate in one tree: the method tables in use, and the in-tree defs of those names that the
// framework's own classes, or every object, answer.
struct RubyFrameworks
{
    std::vector<std::span<const std::string_view>> tables;   // each strictly sorted
    HashSet<NodeId>                                ownDefs;  // see rubyFrameworkOwnDefs

    // Is `r` a Ruby call spelled like a method of a framework in use?
    bool names( const Reference& r ) const
    {
        const auto holds = [ & ]( std::span<const std::string_view> table )
        { return sortutil::binarySearch( table.begin(), table.end(), std::string_view( r.calleeName ), sortutil::svLess ); };
        return r.lang == Lang::Ruby && std::ranges::any_of( tables, holds );
    }
};

// Does call `r` leave what follows it handed to a framework's class? `ActiveRecord::Relation.prepend( M )`, `ActiveRecord::Base
// .send( :include, M )` and `ActiveSupport.on_load( … ) do`, whose block runs as the class's body, start it; a receiver-less
// mixin (`prepend M`, a statement of that block) keeps what `before` says; any other call ends it.
inline bool rubyPatchesFramework( const Reference& r, bool before )
{
    static constexpr std::string_view kVerbs[] = { "extend", "include", "prepend", "on_load", "public_send", "send" };
    const auto        verb  = std::ranges::find( kVerbs, std::string_view( r.calleeName ) );
    const bool        mixin = verb < std::begin( kVerbs ) + 3;
    if( r.recv != RecvKind::NamedVar )
    {
        return before && mixin && r.recv == RecvKind::None;
    }
    const std::string_view path = r.fieldName();   // the receiver's constant as written; a one-segment constant is recvVar's
    return verb != std::end( kVerbs ) && rubyConstantUnder( path.empty() ? std::string_view( r.recvVar ) : path, externalnames::kRailsNamespaces );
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
        if( isCall( r ) && rubyPatchesFramework( r, false ) )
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
// in source order (rubyPatchesFramework). Floor: a file's constants are indexed at their first mention in a scope, so a module
// passed to something else first is not seen here, and its methods ask for evidence like any other.
inline HashSet<std::string> rubyFrameworkPatches( const IngestResult& ing, const RubyBaseScope& bases )
{
    HashSet<std::string> out;
    std::uint32_t        fileId = kNoFile;
    bool                 handed = false;
    for( const RubyPatchEvent& e : rubyPatchEvents( ing, bases.ix.opensByFile.size() ) )
    {
        handed = handed && e.fileId == fileId;
        fileId = e.fileId;
        if( e.call != nullptr )
        {
            handed = rubyPatchesFramework( *e.call, handed );
        }
        else if( std::string module = handed ? rubyModuleNamedBy( ing, bases, *e.constant ) : std::string {}; !module.empty() )
        {
            out.insert( std::move( module ) );
        }
    }
    return out;
}

// The in-tree defs, named in a table in use, that need no mention in the caller's file: Ruby runs them on the framework's own
// objects. A def counts when the innermost class or module around it is one of `everyObject` (a reopened Object, Kernel,
// BasicObject), a constant of a used framework's own namespace (`class ActiveRecord::Relation; def pluck` — reopened, not
// defined, or the row were off), or a module the tree hands to one (rubyFrameworkPatches).
inline HashSet<NodeId> rubyFrameworkOwnDefs( const IngestResult& ing, const RubyBaseScope& bases, std::span<const RubyFrameworkRow* const> used,
                                             std::span<const std::string_view> everyObject )
{
    const HashSet<std::string> patches = rubyFrameworkPatches( ing, bases );
    HashSet<NodeId>            out;
    for( const Symbol& s : ing.symbols )
    {
        if( s.lang != Lang::Ruby || ( s.kind != SymKind::Function && s.kind != SymKind::Method ) || s.fileId >= bases.ix.opensByFile.size() )
        {
            continue;
        }
        const std::vector<RubyOpenRec>& opens = bases.ix.opensByFile[ s.fileId ];
        const std::uint32_t             at    = rubyInnermostOpen( opens, s.sigStartByte );
        if( at == kNoFile )
        {
            continue;
        }
        const std::string& owner = opens[ at ].fqn;
        const bool         every = std::ranges::find( everyObject, owner ) != everyObject.end() || patches.find( owner ) != patches.end();
        if( std::ranges::any_of( used, [ & ]( const RubyFrameworkRow* row )
            {
                const std::string_view own = row->home.substr( 0, row->home.find( "::" ) );
                return ( every || rubyConstantUnder( owner, { &own, 1 } ) )
                    && sortutil::binarySearch( row->names, row->names + row->namesCount, std::string_view( s.name ), sortutil::svLess );
            } ) )
        {
            out.insert( s.id );
        }
    }
    return out;
}

// The rows whose framework the tree uses and does not define, in row order, and the defs they keep.
inline RubyFrameworks rubyFrameworksInUse( const IngestResult& ing, const RubyBaseScope& bases, std::span<const std::string_view> everyObject )
{
    RubyFrameworks                       out;
    std::vector<const RubyFrameworkRow*> used;
    for( const RubyFrameworkRow& row : kRubyFrameworkRows )
    {
        const std::span<const std::string_view> uses( row.uses, row.usesCount );
        if( bases.opened.find( std::string( row.home ) ) == bases.opened.end()
            && std::ranges::any_of( ing.includes, [ & ]( const Include& inc ) { return inc.isSymbolic && rubyConstantUnder( inc.target, uses ); } ) )
        {
            used.push_back( &row );
            out.tables.emplace_back( row.names, row.namesCount );
        }
    }
    if( !used.empty() )
    {
        out.ownDefs = rubyFrameworkOwnDefs( ing, bases, used, everyObject );
    }
    return out;
}

} // namespace rw
