#pragma once
#if !defined( RIPWIRE_GRAPH_TU )
#error "selfhookbases.h is a SECTION of src/graph.h's translation unit - include it only from graph.h (see the resolve-worker note there)"
#endif

// selfhookbases.h - the self hook's renamed-import base edges (src/forselfhook.h BASES), derived ONCE by buildGraph from the
// resolver's own Phase-5 tables and kept on the graph (Graph::renamedImportBases), so the warm snapshot's GRAPH section
// carries them. Until PY-SELFHOOK-VETO (2026-12-08) the self hook rebuilt buildExternalVetoTables + buildPythonImportPins on
// every run that served a Python method, only to read these few edges: on a warm run, whose graph comes from the snapshot,
// that was 19 % (vllm) to 25 % (vllm-omni) of the main thread. The rule and its family rows moved here VERBATIM from
// forselfhook.h; the one change is that the tables are buildGraph's, passed in, instead of built again.
// Same section contract as resolveworker.h: it reopens `namespace rw`, sees every type graph.h declared above it, and is
// included exactly once.

namespace rw::selfhook_detail
{
// The mechanism's family rows (CONTRIBUTING "Family rows"): the languages whose methods call their overrides through a receiver spelled
// in the source, and how that spelling reads. A language without a row carries no element.
struct FamilyRow
{
    Lang             lang;
    std::string_view memberImportMark;   // a Binding's importedName prefix for a member import; the member follows it
    std::string_view selfRecv;    // the instance receiver, recorded as RecvKind::ThisObj
    std::string_view classRecv;   // the class receiver, a plain name: it counts only as the first parameter of a class method
    std::string_view probe;       // true when the object has the attribute, the name in a string
    std::string_view fetch;       // the attribute by string
    std::string_view abstractRaise;
    std::string_view abstractMark;
    std::string_view staticMark;   // the decorators that take no instance receiver
    std::string_view classMark;
};
inline constexpr FamilyRow kFamilyRows[] = {
    { Lang::Python, kPythonFromMemberMark, "self", "cls", "hasattr", "getattr", "NotImplementedError", "abstractmethod", "staticmethod", "classmethod" },
};
inline const FamilyRow* familyRow( Lang l ) noexcept
{
    switch( l )   // a switch, not a language-equality predicate: the language-identity ratchet counts those in shared files
    {
        case Lang::Python: return &kFamilyRows[0];
        default:           return nullptr;
    }
}

// `a.b.c` from `dir/x.py` (a leading dot climbs from the file's directory) to the ONE indexed file it names, kNoFile for none or several.
// An absolute module names its whole path from the indexed root (or under one `src/`): a suffix match would bind `logging` to a
// vendored `compat/logging.py`, and the standard library's module is not in the tree.
inline std::uint32_t moduleFileOf( const IngestResult& ing, std::string_view module, std::uint32_t fromFile )
{
    std::string stem;
    bool        relative = false;
    if( module.starts_with( '.' ) )
    {
        relative = true;
        stem     = rootRelPath( ing, fromFile );
        for( ; module.starts_with( '.' ); module.remove_prefix( 1 ) )
        {
            const std::size_t slash = stem.rfind( '/' );
            stem.resize( slash == std::string::npos ? 0 : slash );
        }
        if( !stem.empty() )
        {
            stem += '/';
        }
    }
    for( const char c : module )
    {
        stem += c == '.' ? '/' : c;
    }
    std::uint32_t found = kNoFile;
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view path = rootRelPath( ing, f );
        for( const std::string_view tail : { std::string_view( ".py" ), std::string_view( "/__init__.py" ) } )
        {
            const std::size_t whole = stem.size() + tail.size();
            const bool        hit   = path.size() == whole ? path.starts_with( stem ) && path.ends_with( tail )
                                                           : !relative && path.size() == whole + 4 && path.starts_with( "src/" ) && path.substr( 4 ).starts_with( stem )
                                                                 && path.ends_with( tail );
            if( !hit )
            {
                continue;
            }
            if( found != kNoFile && found != f )
            {
                return kNoFile;
            }
            found = f;
        }
    }
    return found;
}
// The (derived, base) edges a renamed import states (forselfhook.h BASES). The resolver's rule for the written name decides whether it means the
// import: every import of it in the file is that one module-scope rename, nothing at module scope binds it again (an assignment, a class or
// def, a for/with/except target, a global), no star import or dynamic namespace write may bind it, and the derived class sits at module scope
// (a base clause evaluates where the class is written). The import names ONE module file by its full path that the graph's own table agrees on,
// whose module scope binds the member only by its one module-level class. Anything else leaves the edge out: a floor.
inline std::vector<std::pair<NodeId, NodeId>> renamedImportBases( const IngestResult& ing, const ExternalVetoTables& veto, const PythonImportPins& imports )
{
    std::vector<std::pair<NodeId, NodeId>> edges;
    struct Renamed
    {
        std::uint32_t    file;
        std::string_view var;
        std::string_view member;
        std::string_view module;
    };
    std::vector<Renamed> renamed;
    for( const Binding& b : ing.bindings )
    {
        if( b.kind != LocalBindKind::Import || b.fromSymbol != kNoNode || b.importedName == "module" )
        {
            continue;
        }
        const std::string_view imported = b.importedName;
        for( const FamilyRow& row : kFamilyRows )
        {
            if( imported.starts_with( row.memberImportMark ) && imported.substr( row.memberImportMark.size() ) != b.var )
            {
                renamed.push_back( Renamed{ b.fileId, b.var, imported.substr( row.memberImportMark.size() ), b.typeName } );
            }
        }
    }
    if( renamed.empty() )
    {
        return edges;
    }
    const auto key = []( const Renamed& r ) { return std::pair( r.file, r.var ); };
    const auto keyLess = []( const auto& a, const auto& b ) { return a.first != b.first ? a.first < b.first : sortutil::svLess( a.second, b.second ); };
    std::ranges::sort( renamed, [ & ]( const Renamed& a, const Renamed& b ) { return keyLess( key( a ), key( b ) ); } );
    struct Clause
    {
        const Reference* ref;
        const Renamed*   entry;
    };
    std::vector<Clause> clauses;
    for( const Reference& r : ing.references )
    {
        if( !r.isInherit || !r.memberRoot.empty() || r.fromSymbol >= ing.symbols.size() || familyRow( r.lang ) == nullptr )
        {
            continue;
        }
        const std::pair written( r.fileId, std::string_view( r.calleeName ) );
        const auto      hit = rw::sortutil::equalRange( renamed, written, keyLess, key );
        if( hit.size() == 1 )
        {
            clauses.push_back( Clause{ &r, &hit.front() } );
        }
    }
    if( clauses.empty() )
    {
        return edges;
    }
    // the module-level classes by (name, file), to find the one a member names
    std::vector<std::tuple<std::string_view, std::uint32_t, NodeId>> classes;
    for( NodeId c = 0; c < ing.symbols.size(); ++c )
    {
        const Symbol& s = ing.symbols[c];
        if( familyRow( s.lang ) != nullptr && ReceiverEvidence::classLike( s.kind ) )
        {
            classes.emplace_back( s.name, s.fileId, c );
        }
    }
    const auto classKeyLess = []( const auto& a, const auto& b ) { return a.first != b.first ? sortutil::svLess( a.first, b.first ) : a.second < b.second; };
    const auto classLess = []( const auto& a, const auto& b )
    {
        return std::get<0>( a ) != std::get<0>( b ) ? sortutil::svLess( std::get<0>( a ), std::get<0>( b ) ) : std::pair( std::get<1>( a ), std::get<2>( a ) ) < std::pair( std::get<1>( b ), std::get<2>( b ) );
    };
    std::ranges::sort( classes, classLess );
    std::string       buf;
    const auto        rebound = [ & ]( std::uint32_t file, std::string_view name ) { return veto.pythonModuleRebind.contains( fileNameKey( buf, file, name ) ); };
    for( const Clause& c : clauses )
    {
        const Reference& r  = *c.ref;
        const auto       it = imports.renamed.find( fileNameKey( buf, r.fileId, r.calleeName ) );
        if( it == imports.renamed.end() || it->second != c.entry->member || rebound( r.fileId, r.calleeName ) || rebound( r.fileId, kPythonDynamicWrite )
            || ( r.fileId < veto.pythonScopes.starTargets.size() && !veto.pythonScopes.starTargets[ r.fileId ].empty() )
            || !pythonClassScopeChain( ing, veto, r.fromSymbol ).empty() )
        {
            continue;
        }
        const std::uint32_t file = moduleFileOf( ing, c.entry->module, r.fileId );
        const auto          mf   = veto.memberImportFile.find( fileNameKey( buf, r.fileId, r.calleeName ) );
        if( file == kNoFile || mf == veto.memberImportFile.end() || mf->second != file || rebound( file, kPythonDynamicWrite ) || !pythonEndpointBindsOnlyByClass( veto, file, c.entry->member ) )
        {
            continue;
        }
        const auto named = rw::sortutil::equalRange( classes, std::pair( c.entry->member, file ), classKeyLess,
                                                     []( const auto& t ) { return std::pair( std::get<0>( t ), std::get<1>( t ) ); } );
        if( named.size() == 1 && pythonClassScopeChain( ing, veto, std::get<2>( named.front() ) ).empty() )
        {
            edges.emplace_back( r.fromSymbol, std::get<2>( named.front() ) );
        }
    }
    return edges;
}

}   // namespace rw::selfhook_detail
