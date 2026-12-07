#pragma once

#if !defined( RIPWIRE_INGEST_TU )
#error "ingest_smali.h is a section of ingest.cpp; include it only there"
#endif

// ingest_smali.h — Smali's (#596, .smali) name and body readers for captureTagsFacts (ingest_sidecap.h). The language is chosen
// there by its LangFacts columns (classArrowSignatureKeys, statementsAfterSignature); these read the tree-sitter-smali nodes.

namespace rw
{
namespace
{

// A smali method_signature does not repeat its class. The indexed name is the enclosing class_identifier
// text, "->", and the signature. An invoke is the same three tokens (class or array, "->", signature);
// whitespace and comments between them are extras and are not part of the key. Empty when the method is
// not inside a class_definition: the caller discloses that and drops it rather than indexing the bare
// signature, which would collide with every other method of that short name.
std::string smaliQualifiedMethodName( TSNode methodDef, std::string_view signature, std::string_view src )
{
    TSNode parent = ts_node_parent( methodDef );
    for( int guard = 0; guard < 8 && !ts_node_is_null( parent ); ++guard )
    {
        if( kindIs( ts_node_type( parent ), "class_definition" ) )
        {
            const std::uint32_t childCount = ts_node_child_count( parent );
            for( std::uint32_t childIndex = 0; childIndex < childCount; ++childIndex )
            {
                const TSNode directive = ts_node_child( parent, childIndex );
                if( !kindIs( ts_node_type( directive ), "class_directive" ) )
                {
                    continue;
                }
                const std::uint32_t directiveChildCount = ts_node_child_count( directive );
                for( std::uint32_t idIndex = 0; idIndex < directiveChildCount; ++idIndex )
                {
                    const TSNode identifier = ts_node_child( directive, idIndex );
                    if( !kindIs( ts_node_type( identifier ), "class_identifier" ) )
                    {
                        continue;
                    }
                    const std::string_view className = nodeTextOf( identifier, src );
                    std::string qualified;
                    qualified.reserve( className.size() + 2u + signature.size() );
                    qualified.append( className );
                    qualified.append( "->" );
                    qualified.append( signature );
                    return qualified;
                }
            }
            return {};
        }
        parent = ts_node_parent( parent );
    }
    return {};
}

// The invoke key, built from the full_method_signature's class (or array) token and its method_signature
// token. Extras between them — a space or a comment around "->" — stay out, so the key matches
// smaliQualifiedMethodName. Empty when either token is missing; the caller keeps the raw capture then.
std::string smaliCallKey( TSNode fullSignature, std::string_view src )
{
    std::string_view owner;
    std::string_view signature;
    const std::uint32_t childCount = ts_node_named_child_count( fullSignature );
    for( std::uint32_t childIndex = 0; childIndex < childCount; ++childIndex )
    {
        const TSNode child = ts_node_named_child( fullSignature, childIndex );
        const char*  kind  = ts_node_type( child );
        if( kindIs( kind, "class_identifier" ) || kindIs( kind, "array_type" ) )
        {
            owner = nodeTextOf( child, src );
        }
        else if( kindIs( kind, "method_signature" ) )
        {
            signature = nodeTextOf( child, src );
        }
    }
    if( owner.empty() || signature.empty() )
    {
        return {};
    }
    std::string key;
    key.reserve( owner.size() + 2u + signature.size() );
    key.append( owner );
    key.append( "->" );
    key.append( signature );
    return key;
}

// method_definition is `.method`, modifiers, method_signature, statements, `.end method`, and the
// statements are not a `body` field. The first named node after the signature is the body start; a
// method with none (signature then `.end method`) returns null and stays bodyless.
TSNode smaliFirstStatement( TSNode methodDef )
{
    bool seenSignature = false;
    const std::uint32_t childCount = ts_node_named_child_count( methodDef );
    for( std::uint32_t childIndex = 0; childIndex < childCount; ++childIndex )
    {
        const TSNode child = ts_node_named_child( methodDef, childIndex );
        if( !seenSignature )
        {
            if( kindIs( ts_node_type( child ), "method_signature" ) )
            {
                seenSignature = true;
            }
            continue;
        }
        return child;
    }
    return {};
}

} // namespace
} // namespace rw
