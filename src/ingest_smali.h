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

// "<owner>-><signature>": the one spelling a Smali method definition and an invoke of it share.
std::string smaliArrowKey( std::string_view owner, std::string_view signature )
{
    std::string key;
    key.reserve( owner.size() + 2u + signature.size() );
    key.append( owner ).append( "->" ).append( signature );
    return key;
}

// The class_definition a method_definition sits in, a few levels up at most; null when there is none.
TSNode smaliEnclosingClass( TSNode methodDef )
{
    TSNode parent = ts_node_parent( methodDef );
    for( int guard = 0; guard < 8 && !ts_node_is_null( parent ); ++guard )
    {
        if( kindIs( ts_node_type( parent ), "class_definition" ) )
        {
            return parent;
        }
        parent = ts_node_parent( parent );
    }
    return {};
}

// A smali method_signature does not repeat its class. The indexed name is the enclosing class_identifier
// text, "->", and the signature. An invoke is the same three tokens (class or array, "->", signature);
// whitespace and comments between them are extras and are not part of the key. Empty when the method is
// not inside a class_definition: the caller discloses that and drops it rather than indexing the bare
// signature, which would collide with every other method of that short name.
std::string smaliQualifiedMethodName( TSNode methodDef, std::string_view signature, std::string_view src )
{
    const TSNode classDef   = smaliEnclosingClass( methodDef );
    const TSNode directive  = ts_node_is_null( classDef ) ? TSNode{} : firstChildOfKind( classDef, /*namedOnly=*/false, { "class_directive" } );
    const TSNode identifier = ts_node_is_null( directive ) ? TSNode{} : firstChildOfKind( directive, /*namedOnly=*/false, { "class_identifier" } );
    return ts_node_is_null( identifier ) ? std::string{} : smaliArrowKey( nodeTextOf( identifier, src ), signature );
}

// The invoke key, built from the full_method_signature's class (or array) token and its method_signature
// token. Extras between them — a space or a comment around "->" — stay out, so the key matches
// smaliQualifiedMethodName. Empty when either token is missing; the caller keeps the raw capture then.
std::string smaliCallKey( TSNode fullSignature, std::string_view src )
{
    const TSNode owner     = firstChildOfKind( fullSignature, /*namedOnly=*/true, { "class_identifier", "array_type" } );
    const TSNode signature = firstChildOfKind( fullSignature, /*namedOnly=*/true, { "method_signature" } );
    if( ts_node_is_null( owner ) || ts_node_is_null( signature ) )
    {
        return {};
    }
    return smaliArrowKey( nodeTextOf( owner, src ), nodeTextOf( signature, src ) );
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
