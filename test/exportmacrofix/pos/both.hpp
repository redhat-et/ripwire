// exportmacrofix/pos/both.hpp — a class-head export macro AND a semicolon-less member macro in one file: the member-macro
// re-parse (src/macroreparse.h) must still run, on top of the class-head blank.
#pragma once

class REG_API Registry
{
public:
    void addEntry( int entry );
    DECLARE_REGISTRY_TYPE( Registry )
};

class REG_API Catalog
{
public:
    int entryCount() const;
    DECLARE_REGISTRY_TYPE( Catalog )
};

int registryProbe();
