// strict stage-0 site src/ingest_parsepool.h:612 (false): a reparse per file — the bytes parsed vary per file.
#include "common.h"

struct TSParser;
struct TSTree;
extern "C" TSTree* ts_parser_parse_string( TSParser* parser, const TSTree* old, const char* src, unsigned len );

struct MacroWork
{
    std::size_t reparsed = 0;
};
struct ParseGroup
{
    TSParser* p = nullptr;
};

TSTree* parseTree( TSParser* parser, const std::string& src )
{
    return ts_parser_parse_string( parser, nullptr, src.data(), static_cast<unsigned>( src.size() ) );
}

int measureHealthAdoptingMemberMacroReparse( TSParser* parser, int lang, const std::string& bytes, const TSTree* tree, MacroWork& macroWork )
{
    if( tree == nullptr || lang < 0 )
    {
        return 0;
    }
    TSTree* again = parseTree( parser, bytes );
    macroWork.reparsed += again != nullptr ? 1u : 0u;
    return again != nullptr ? 1 : 0;
}

int healthAll( const ParseGroup& pg, const std::vector<std::string>& texts, const std::vector<const TSTree*>& trees, MacroWork& macroWork )
{
    int health = 0;
    for( std::size_t fileId = 0; fileId < texts.size(); ++fileId )
    {
        health += measureHealthAdoptingMemberMacroReparse( pg.p, 1, texts[fileId], trees[fileId], macroWork );
    }
    return health;
}
