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
    return std::string( owner ) + "->" + std::string( signature );
}

// A smali method_signature does not repeat its class. The indexed name is the enclosing class_identifier
// text, "->", and the signature. An invoke is the same three tokens (class or array, "->", signature);
// whitespace and comments between them are extras and are not part of the key. Empty when the method is
// not inside a class_definition: the caller discloses that and drops it rather than indexing the bare
// signature, which would collide with every other method of that short name.
std::string smaliQualifiedMethodName( TSNode methodDef, std::string_view signature, std::string_view src )
{
    const TSNode classDef = ancestorOfKind( methodDef, { "class_definition" } );
    if( ts_node_is_null( classDef ) )
    {
        return {};
    }
    // the class's own name is the class_identifier in its `.class` directive
    const TSNode directive = firstChildOfKind( classDef, /*namedOnly=*/false, { "class_directive" } );
    const TSNode className = ts_node_is_null( directive ) ? TSNode{} : firstChildOfKind( directive, /*namedOnly=*/false, { "class_identifier" } );
    return ts_node_is_null( className ) ? std::string{} : smaliArrowKey( nodeTextOf( className, src ), signature );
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
// statements are not a `body` field. The first named node after the signature that is not method
// metadata (an `.annotation`, `.param` or `.parameter` block) is the body start; a method with none
// (an abstract or native one: signature, perhaps metadata, then `.end method`) returns null and stays bodyless.
// A comment is no body (CR #1030: `.method public abstract f()V`, a comment, `.end method` was bodied); one
// before the first statement still starts the body, as before. One cursor pass: a run of comments before the
// signature is not rescanned per child (CR #1030: 32 000 comments took 5.4 s).
TSNode smaliFirstStatement( TSNode methodDef )
{
    bool        seenSignature = false;
    TSNode      start{};
    bool        bodied = false;
    ChildCursor cursor( methodDef );
    forEachNamedChild( methodDef, cursor.cur, [ & ]( TSNode child )
    {
        const char* const kind = ts_node_type( child );
        if( !seenSignature )
        {
            seenSignature = kindIs( kind, "method_signature" );
            return true;
        }
        if( kindIs( kind, "annotation_directive" ) || kindIs( kind, "param_directive" ) || kindIs( kind, "parameter_directive" ) )
        {
            return true;
        }
        start  = ts_node_is_null( start ) ? child : start;
        bodied = !kindIs( kind, "comment" );
        return !bodied;
    } );
    return bodied ? start : TSNode{};
}

} // namespace
} // namespace rw
