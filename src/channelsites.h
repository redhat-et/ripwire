#pragma once

// WHICH STRUCT HOLDS THE CHANNEL (#547; backhops.h QueueHops, kind `channel`). A Go channel operation on a field, `p.queue <- w` or
// `<-p.queue`, is recorded with the variable and the field it names (RefRole::Channel, ingest_binds.h channelFieldRef). Two of them are the
// two ends of one hand-off only when both variables hold the SAME struct: most trees have several structs with a `done` or a
// `queue`, and a field name alone would join them all. So each site is placed at the struct its variable is declared with:
//
//   the variable   the receiver-type bindings Go code records anyway (LocalBindKind::RecvType: a method receiver, a parameter, a named
//                  result, `var x T`, `x := T{}`, `x := &T{}`). The innermost one whose span holds the site speaks. A declaration that
//                  states no type (`x := next()`, a range variable) is recorded too, with an empty type: it hides the outer variable
//                  of the name, and the site stays unplaced.
//   the type       a package-level struct of the site's own directory: a Go package is a directory, and an unqualified type name is of
//                  the package. Several declarations of one name (build-tagged files) are one type to a reader, so the site's own file is
//                  asked first and then the first of them; a `_test.go` declaration is never seen from a file that is no test.
//
// No struct (kNoNode, no hop): a qualified type (`pkg.T`), a type declared inside a function, a package-level variable, a type parameter, a
// named type that is no struct. Each is a known floor: a hop is a hedge the reader follows, so an end that is not proven to belong to
// the struct is left out, never guessed.

#include "graph.h"      // jsImportKey — "<fileId>#<name>"
#include "model.h"
#include "resolve.h"    // includerDir

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

class ChannelOwners
{
public:
    // `sites`: indexes of RefRole::Channel references.
    ChannelOwners( const IngestResult& ing, std::span<const std::uint32_t> sites ) : m_ing( ing )
    {
        for( const std::uint32_t s : sites )
        {
            const Reference& r = ing.references[ s ];
            m_decls.try_emplace( jsImportKey( r.fileId, r.recvVar ) );
        }
        for( std::uint32_t b = 0; b < ing.bindings.size(); ++b )
        {
            const Binding& decl = ing.bindings[ b ];
            if( decl.kind == LocalBindKind::RecvType )
            {
                if( const auto it = m_decls.find( jsImportKey( decl.fileId, decl.var ) ); it != m_decls.end() )
                {
                    it->second.push_back( b );
                }
            }
        }
        collectStructs();
    }

    // The struct the site's variable holds, kNoNode when no declaration states one.
    NodeId structOf( const Reference& site ) const
    {
        const Binding* decl = declarationAt( site );
        const auto     it   = decl != nullptr && decl->importedName.empty() ? m_structs.find( decl->typeName ) : m_structs.end();
        if( it == m_structs.end() )
        {
            return kNoNode;
        }
        std::array<NodeId, std::size_t( Seen::Test ) + 1> first;   // by Seen: the first such declaration, in index order
        first.fill( kNoNode );
        for( const StructDecl& d : it->second )
        {
            NodeId& slot = first[ std::size_t( seenFrom( site, d ) ) ];
            slot         = slot == kNoNode ? d.id : slot;
        }
        const auto [ unseen, shadow, sameFile, code, test ] = first;
        if( shadow != kNoNode )
        {
            return kNoNode;
        }
        if( sameFile != kNoNode )
        {
            return sameFile;
        }
        if( code != kNoNode && test != kNoNode )
        {
            return kNoNode;   // `package p` beside `package p_test`: the two are not one type
        }
        return code != kNoNode ? code : test;
    }

private:
    struct StructDecl
    {
        NodeId id     = kNoNode;
        NodeId holder = kNoNode;   // the function (or the variable set to a function literal) it is declared in; kNoNode at package level
    };

    // What one declaration of the type's name is to a site: out of its sight, the site's function's own type, or a package-level one in
    // the site's file, in another file of the package, in a test of the package.
    enum class Seen : std::uint8_t { No, Shadow, SameFile, Code, Test };
    Seen seenFrom( const Reference& site, const StructDecl& d ) const
    {
        const std::uint32_t file = m_ing.symbols[ d.id ].fileId;
        if( d.holder != kNoNode )
        {
            return d.holder == site.fromSymbol ? Seen::Shadow : Seen::No;
        }
        if( file == site.fileId )
        {
            return Seen::SameFile;
        }
        if( includerDir( m_ing.files[ file ] ) != includerDir( m_ing.files[ site.fileId ] ) )
        {
            return Seen::No;
        }
        if( !isTestFile( file ) )
        {
            return Seen::Code;
        }
        return isTestFile( site.fileId ) ? Seen::Test : Seen::No;
    }
    bool isTestFile( std::uint32_t file ) const { return m_ing.files[ file ].ends_with( "_test.go" ); }

    // The innermost declaration of the site's variable in scope at the site: the last one opened, then the narrowest.
    const Binding* declarationAt( const Reference& site ) const
    {
        const Binding* best = nullptr;
        const auto     it   = m_decls.find( jsImportKey( site.fileId, site.recvVar ) );
        if( it == m_decls.end() )
        {
            return nullptr;
        }
        for( const std::uint32_t b : it->second )
        {
            const Binding& d = m_ing.bindings[ b ];
            if( site.startByte < d.spanStart || site.startByte >= d.spanEnd )
            {
                continue;
            }
            if( best == nullptr || d.spanStart > best->spanStart || ( d.spanStart == best->spanStart && d.spanEnd < best->spanEnd ) )
            {
                best = &d;
            }
        }
        return best;
    }

    // The Go structs of the tree by name, each with the function that declares it, if one does; and the other types a function declares,
    // which hide a package's struct of the name there as well (`type Queue Other`).
    void collectStructs()
    {
        std::vector<StructDecl>                            all;
        HashMap<std::uint32_t, std::vector<std::uint32_t>> inFile;   // file → its rows of `all`
        for( NodeId id = 0; id < m_ing.symbols.size(); ++id )
        {
            const Symbol& s = m_ing.symbols[ id ];
            if( ( isStructOrNamedType( s.kind ) || s.kind == SymKind::Interface ) && slotTypeKeyOf( s.lang ) == VrSlotTypeKey::PackageDir )
            {
                inFile[ s.fileId ].push_back( std::uint32_t( all.size() ) );
                all.push_back( StructDecl{ id, kNoNode } );
            }
        }
        for( NodeId id = 0; id < m_ing.symbols.size(); ++id )
        {
            const SymKind kind = m_ing.symbols[ id ].kind;
            if( kind == SymKind::Function || kind == SymKind::Method || kind == SymKind::Var )
            {
                if( const auto it = inFile.find( m_ing.symbols[ id ].fileId ); it != inFile.end() )
                {
                    markHeld( id, it->second, all );
                }
            }
        }
        for( const StructDecl& d : all )
        {
            const Symbol& s = m_ing.symbols[ d.id ];
            if( s.kind == SymKind::Struct || d.holder != kNoNode )
            {
                m_structs[ s.name ].push_back( d );
            }
        }
    }
    void markHeld( NodeId fn, const std::vector<std::uint32_t>& rows, std::vector<StructDecl>& all ) const
    {
        const Symbol& f = m_ing.symbols[ fn ];
        for( const std::uint32_t row : rows )
        {
            const std::uint32_t at = m_ing.symbols[ all[ row ].id ].sigStartByte;
            all[ row ].holder      = f.sigStartByte <= at && at < f.endByte ? fn : all[ row ].holder;
        }
    }

    const IngestResult&                                m_ing;
    HashMap<std::string, std::vector<std::uint32_t>>   m_decls;     // "fileId#variable" of a site → the variable's declarations in the file
    HashMap<std::string, std::vector<StructDecl>>      m_structs;   // name → the structs declared with it, in index order
};

}  // namespace rw
