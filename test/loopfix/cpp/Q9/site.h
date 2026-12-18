#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <ranges>
#include <string>
#include <vector>

// Q9 (src/defattrib.h defGroupUntied + src/editcheckdecl.h editCheckSignatureOf at 1da6c315b, reduced): every
// (declaration, definition) pair reads the declaration's scope chain, and each read runs a FRESH lexer over the whole file
// (the chain at one offset needs the whole file's brace balance). Cost: pairs x file bytes; 107 copies of mongoose.c made
// one warm --defs call 235 s. The scan is the CALLEE's own loop (scopeChainAt), so stage 1 sees a call in a nested loop and
// nothing costed: stage 2's callee summary decides. Not flagged by the kind at 1da6c315b (its row there named the defSigs
// find_if, a cheap id search, not this). Reported, not scored. The fixed twin is L30.
struct FileText
{
    std::string body;
};
struct Decl
{
    unsigned    file   = 0;
    std::size_t nameAt = 0;
};
// the brace lexer's chainAt: walks the WHOLE text, because the final balance decides whether any answer stands
int scopeChainAt( const std::string& text, std::size_t offset )
{
    int depth    = 0;
    int atOffset = -1;
    for( std::size_t i = 0; i < text.size(); ++i )
    {
        if( i == offset )
        {
            atOffset = depth;
        }
        depth += text[i] == '{' ? 1 : ( text[i] == '}' ? -1 : 0 );
    }
    return depth == 0 ? atOffset : -1;
}
std::vector<char> untiedDecls( const std::vector<FileText>& files, const std::vector<Decl>& decls, const std::vector<int>& defChains )
{
    std::vector<char> untied( decls.size(), 0 );
    for( std::size_t i = 0; i < decls.size(); ++i )
    {
        for( std::size_t j = 0; j < defChains.size() && !untied[i]; ++j )
        {
            const int declChain = scopeChainAt( files[ decls[i].file ].body, decls[i].nameAt );   // SITE
            untied[i]           = declChain < 0 || declChain != defChains[j] ? 1 : 0;
        }
    }
    return untied;
}
