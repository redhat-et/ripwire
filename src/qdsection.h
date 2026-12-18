#pragma once
// The report-only sections of --quality-delta (<namesakes>, <asserts>): each is DESCRIBED once, as data (a head and rows of named
// fields), and rendered by one function per dialect. XML: <tag HEAD [more=N]><row FIELDS/>...</tag>; JSON: ,"tag":{HEAD,"rows":[{FIELDS}
// ...][,"more":N]}. At most `shown` rows; more= counts the rest. An optional field left empty is absent on both surfaces, so the JSON
// keys are the XML attributes. Never a row, never gating.
#include "infra/jsonesc.h"   // escapeMcp

#include <cstddef>
#include <format>
#include <string>
#include <string_view>
#include <vector>

namespace rw::quality
{

struct SectionField
{
    std::string_view name;
    std::string      value;
    bool             text     = false;   // a string: quoted in JSON (a number is bare)
    bool             optional = false;   // absent on both surfaces when value is ""
};
using SectionFields = std::vector<SectionField>;

struct Section
{
    std::string_view           tag;
    std::string_view           rowTag;
    SectionFields              head;
    std::vector<SectionFields> rows;    // the shown rows
    std::size_t                total = 0;   // every row, shown or not
};

template<class Escape>
inline std::string sectionFieldsXml( const SectionFields& fields, Escape& ex )
{
    std::string out;
    for( const SectionField& f : fields )
    {
        out += f.optional && f.value.empty() ? std::string() : std::format( " {}=\"{}\"", f.name, ex( f.value ) );
    }
    return out;
}

inline std::string sectionFieldsJson( const SectionFields& fields )
{
    std::string out;
    for( const SectionField& f : fields )
    {
        if( f.optional && f.value.empty() )
        {
            continue;
        }
        out += std::format( "{}\"{}\":", out.empty() ? "" : ",", f.name );
        out += f.text ? "\"" + rw::jsonesc::escapeMcp( f.value ) + "\"" : f.value;
    }
    return out;
}

template<class Escape>
inline std::string sectionXml( const Section& s, Escape&& ex )
{
    std::string out = std::format( "<{}{}", s.tag, sectionFieldsXml( s.head, ex ) );
    out += s.total > s.rows.size() ? std::format( " more=\"{}\">", s.total - s.rows.size() ) : std::string( ">" );
    for( const SectionFields& r : s.rows )
    {
        out += std::format( "<{}{}/>", s.rowTag, sectionFieldsXml( r, ex ) );
    }
    return out + std::format( "</{}>", s.tag );
}

inline std::string sectionJson( const Section& s )
{
    std::string out = std::format( ",\"{}\":{{{},\"rows\":[", s.tag, sectionFieldsJson( s.head ) );
    for( std::size_t i = 0; i < s.rows.size(); ++i )
    {
        out += std::format( "{}{{{}}}", i == 0 ? "" : ",", sectionFieldsJson( s.rows[i] ) );
    }
    out += s.total > s.rows.size() ? std::format( "],\"more\":{}}}", s.total - s.rows.size() ) : std::string( "]}" );
    return out;
}

// A section's two surfaces from its notes: `sectionShown( notes )` and `sectionOf( notes )` are the notes type's own overloads (found by
// argument-dependent lookup), "" when the section is not in the document.
template<class Notes, class Escape>
inline std::string sectionXmlOf( const Notes& notes, Escape&& ex )
{
    return sectionShown( notes ) ? sectionXml( sectionOf( notes ), ex ) : std::string();
}

template<class Notes>
inline std::string sectionJsonOf( const Notes& notes )
{
    return sectionShown( notes ) ? sectionJson( sectionOf( notes ) ) : std::string();
}

}   // namespace rw::quality
