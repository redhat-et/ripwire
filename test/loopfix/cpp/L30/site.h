#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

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
