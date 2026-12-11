#pragma once

// notfoundexternal.h — NOTFOUND-EXTERNAL: a selector that matched no indexed definition, and that the tree IMPORTS from a module
// no indexed root holds, is answered "external, imported from M" (test/notfoundexternalcheck.sh).
//
// WHY. vllm-omni's 624 files `from vllm.logger import init_logger`; the definition lives in the HOST repo. `--callers=init_logger`
// waited 3-12 s on the working-tree rename probe's three git children (crossref.h worktreeRenameOf) and then offered the spelling
// near-miss `init_worker` — a wrong lead (repo-study BRIEF-notfound-external.md). The import bindings already say where the name
// comes from, and an exact binding beats an edit-distance guess, so notFoundNear asks this first and skips both.
//
// WHAT COUNTS. The selector is a bare identifier; no indexed symbol carries that name; no degraded or C-family file holds a
// definition-shaped line of it (degradedscan.h lexicalDefHit); and at least one import binding of the name names a module outside
// the tree:
//   * Python `from M import name [as alias]` / `import M as alias` (LocalBindKind::Import): M is absolute and its TOP-LEVEL package
//     names no directory and no file stem of any indexed file — a module path is anchored at its top package, so `vllm.logger` is
//     outside a tree with no `vllm` directory and no `vllm.py`, whatever deeper `logger.py` files the tree holds;
//   * ES named imports and module aliases (JsImport, ModuleAlias not read off an assignment; Go's `import c "x/y"` too): the
//     specifier is foreign by graph.h jsModuleIsForeign, the rule the ES import tables already read.
// A binding that names an in-tree module (a re-export, `from vllm_omni.logger import init_logger`) is no evidence against: the
// name has no indexed definition, so an in-tree import of it can only hand on the outside one. Over-claiming stays impossible in
// the other direction — every check above refuses toward "no external verdict", which keeps today's answer.
//
// Test hook: RIPWIRE_TEST_NOTFOUND_MUTANT=noexternal makes this answer nothing (the gate's [M-noexternal] control).

#include "model.h"
#include "graph.h"                // jsModuleIsForeign / jsModuleVocabulary — the ES import tables' externality rule
#include "degradedscan.h"         // lexicalDefHit — a definition the parser missed is not an external name
#include "crossref.h"             // isIdentByte — the identifier bytes a bare selector is spelled with
#include "infra/sortutil.h"
#include "notfoundmutant.h"      // notFoundMutant — the gate's mutation controls

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// The answer: `from` the module most importing files name (ties: byte order), `importFiles` the files whose import of the name
// names an outside module (any of them), `modules` how many distinct outside modules those imports name. modules == 0: no verdict.
struct NotFoundExternal
{
    std::string from;
    std::size_t importFiles = 0;
    std::size_t modules     = 0;
    bool        defScanCapped = false;   // lexicalDefHit stopped at its budget: "no definition in the bytes" is a floor (said on stderr)
};

namespace notfoundexternal_detail
{
// a selector with no qualifier at all: the identifier bytes crossref.h reads names by, plus the `$` JS allows
inline bool isBareIdentifier( std::string_view s ) noexcept
{
    for( const char c : s )
    {
        if( c != '$' && !crossref::isIdentByte( static_cast<unsigned char>( c ) ) )
        {
            return false;
        }
    }
    return !s.empty();
}

// Every directory segment and every file stem (the name before its last dot) of the indexed files: the names a Python top-level
// package could be spelled by in this tree (a package directory, a module file, a compiled extension's stem).
inline HashMap<std::string, char> pythonTopVocabulary( const IngestResult& ing )
{
    HashMap<std::string, char> names;
    names.reserve( ing.files.size() * 2 );
    for( std::uint32_t f = 0; f < ing.files.size(); ++f )
    {
        const std::string_view path = rootRelPath( ing, f );
        std::size_t            seg  = 0;
        for( std::size_t slash = path.find( '/' ); slash != std::string_view::npos; slash = path.find( '/', seg ) )
        {
            if( slash > seg )
            {
                names.try_emplace( std::string( path.substr( seg, slash - seg ) ), '\0' );
            }
            seg = slash + 1;
        }
        const std::string_view base = path.substr( seg );
        names.try_emplace( std::string( base.substr( 0, base.find( '.' ) ) ), '\0' );
    }
    return names;
}

// One import binding's module when it is provably outside the tree, else "" (in-tree, relative, or not a module binding).
struct OutsideProbe
{
    const IngestResult&        ing;
    HashMap<std::string, char> pyVocab, jsVocab;
    bool                       pyBuilt = false, jsBuilt = false;

    std::string_view outsideModuleOf( const Binding& b )
    {
        const std::string_view module = b.typeName;
        if( module.empty() || b.fileId >= ing.files.size() )
        {
            return {};
        }
        if( b.kind == LocalBindKind::Import )
        {
            if( module.front() == '.' )
            {
                return {};   // relative: this package, in the tree by construction
            }
            if( !pyBuilt )
            {
                pyVocab = pythonTopVocabulary( ing );
                pyBuilt = true;
            }
            return pyVocab.contains( std::string( module.substr( 0, module.find( '.' ) ) ) ) ? std::string_view() : module;
        }
        const bool esModule = b.kind == LocalBindKind::JsImport || ( b.kind == LocalBindKind::ModuleAlias && !b.isFromAssignment );
        if( !esModule )
        {
            return {};
        }
        if( !jsBuilt )
        {
            jsVocab = jsModuleVocabulary( ing );
            jsBuilt = true;
        }
        return jsModuleIsForeign( module, jsVocab ) ? module : std::string_view();
    }
};

// The verdict's counts from one (outside module, importing file) row per binding: module= the module most files import (a tie
// keeps the byte-smaller one), how many distinct modules, and how many distinct importing files across all of them.
inline NotFoundExternal tallyOutsideImports( std::vector<std::pair<std::string, std::uint32_t>> moduleFile )
{
    sortutil::sortUnique( moduleFile, []( const auto& a, const auto& b )
                          { return a.first != b.first ? sortutil::svLess( a.first, b.first ) : a.second < b.second; } );
    NotFoundExternal           out;
    std::vector<std::uint32_t> files;
    files.reserve( moduleFile.size() );
    std::size_t best = 0;
    for( std::size_t first = 0; first < moduleFile.size(); )
    {
        std::size_t last = first;
        for( ; last < moduleFile.size() && moduleFile[ last ].first == moduleFile[ first ].first; ++last )
        {
            files.push_back( moduleFile[ last ].second );
        }
        ++out.modules;
        if( last - first > best )   // strictly more files: the earlier (byte-smaller) module keeps a tie
        {
            best     = last - first;
            out.from = moduleFile[ first ].first;
        }
        first = last;
    }
    sortutil::sortUnique( files );
    out.importFiles = files.size();
    return out;
}

// One row per import binding of `want` that names an outside module.
inline std::vector<std::pair<std::string, std::uint32_t>> outsideImportRows( const IngestResult& ing, const InternedText& want )
{
    OutsideProbe                                       probe{ ing, {}, {}, false, false };
    std::vector<std::pair<std::string, std::uint32_t>> moduleFile;
    for( const Binding& b : ing.bindings )
    {
        if( b.var != want )
        {
            continue;
        }
        if( const std::string_view module = probe.outsideModuleOf( b ); !module.empty() )
        {
            moduleFile.emplace_back( std::string( module ), b.fileId );
        }
    }
    return moduleFile;
}
}   // namespace notfoundexternal_detail

// The external verdict for a selector that matched nothing (modules == 0: none). Cost: one pass over the bindings with an
// interned-id compare, and only when some binding names the selector, one pass over the files and the degraded-file scan.
inline NotFoundExternal notFoundExternalOf( const IngestResult& ing, std::string_view spec )
{
    using namespace notfoundexternal_detail;
    if( notFoundMutant() == NotFoundMutant::NoExternal || !isBareIdentifier( spec ) )
    {
        return {};
    }
    const std::optional<InternedText> want = InternedText::ifInterned( spec );
    if( !want || std::ranges::any_of( ing.symbols, [ & ]( const Symbol& s ) { return s.name == spec; } ) )
    {
        return {};   // no binding can name a text nobody interned; an indexed symbol of the name is a refusal, not an absence
    }
    std::vector<std::pair<std::string, std::uint32_t>> moduleFile = outsideImportRows( ing, *want );   // (outside module, importing file)
    if( moduleFile.empty() )
    {
        return {};
    }
    const LexicalDefHit defHit = lexicalDefHit( ing, spec );
    if( defHit.found )
    {
        return {};   // the bytes define it where the parser did not look: today's answer, which names that line
    }
    NotFoundExternal out = tallyOutsideImports( std::move( moduleFile ) );
    out.defScanCapped    = defHit.capped;
    return out;
}

}   // namespace rw
