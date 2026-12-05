#pragma once

// usesgroup.h — the FILE-GROUPED form of the --uses use-site rows (lane/uses-filegroup, 2026-12-04).
//
// A flat row spells its file twice: `<u role= p="FILE:LINE" in_id="FILE::scope::name"/>`. On a page of sites the
// file strings were 29.9% of the row bytes (ripwire . --uses=emitTo). The rows already arrive clustered by file, so a
// run of CONSECUTIVE rows in one file is written once under `<f p="FILE">`, the shape --grep ships:
//
//     <f p="FILE"><u role= l="LINE,LINE,.." in="scope::name"/>...</f>
//
// LOSSLESS, and the row ORDER never moves (so a page cuts at the same rows it always did):
//   - l= lists the lines of consecutive rows that are equal but for the line; one flat row per listed line.
//   - in= is in_id= with its `FILE::` prefix dropped: in_id = p::in. An in_id= that does not start with the row's
//     own file (a scope-less symbol's bare name) stays in_id=, whole, inside the group.
//   - a run is grouped only when the grouped bytes are strictly fewer; otherwise its rows stay flat, so a grouped
//     answer is never larger than the flat one (a lone site in a short path is the case that stays flat).
//   - the legend clause that defines <f p=>, l= and in= rides only an answer that carries a group (grouped()).
// OPT-IN for now: RIPWIRE_USES_GROUP=1 turns the grouping on. Unset, or any other value, the answer is the flat rows
// with no clause — byte for byte what it was before this file. Some 38 gates read the flat <u p= in_id=> rows, and a
// grouped row's bare in= needs an owner ruling against the in= collision test/attrvocabcheck.sh guards, so the default
// does not move until both are settled (lanes/USES_FILEGROUP.md, 2026-12-04).
// test/usesgroupcheck.sh inverts the grouped answer and compares it with the columnar form's row list.

#include <cstdint>
#include <string>
#include <string_view>

#include "infra/envnumber.h"   // readEnvNumber: the RIPWIRE_USES_GROUP=0 kill switch

namespace rw
{

// RIPWIRE_USES_GROUP=1: grouped rows. Unset, or any other value: flat (test/usesgroupcheck.sh K).
inline bool usesGroupOn() noexcept
{
    const EnvNumber n = readEnvNumber( "RIPWIRE_USES_GROUP" );
    return n.parsed && n.value == 1;
}

// One use-site row as its emitter spells it. Every text field is ALREADY XML-escaped.
struct UseRowFields
{
    std::string_view role;       // refRoleTag
    std::string_view path;       // the file part of p=
    std::uint32_t    line = 0;
    std::string_view in;         // the in_id= value; empty = the row carries none
    std::string_view tail;       // every further attribute, each with its leading space
};

// Feed rows in answer order, then finish(). Appends to `out`.
class UseRowGrouper
{
public:
    explicit UseRowGrouper( std::string& out, bool group = usesGroupOn() ) : out_( out ), group_( group ) {}

    // true once a run was written in the grouped form: exactly when the answer needs the <f p=> legend clause
    [[nodiscard]] bool grouped() const noexcept { return groupedAny_; }

    void add( const UseRowFields& row )
    {
        // a new file closes the run in flight
        if( runOpen_ && row.path != path_ )
        {
            flushRun();
        }
        if( !runOpen_ )
        {
            runOpen_ = true;
            path_.assign( row.path );
            grouped_.assign( "<f p=\"" ).append( row.path ).append( "\">" );
        }

        // the flat spelling of this row, kept beside the grouped one until the run's sizes are known
        const std::string lineText = std::to_string( row.line );
        flat_.append( "<u role=\"" ).append( row.role ).append( "\" p=\"" ).append( row.path ).append( ":" ).append( lineText ).append( "\"" );
        if( !row.in.empty() )
        {
            flat_.append( " in_id=\"" ).append( row.in ).append( "\"" );
        }
        flat_.append( row.tail ).append( "/>" );

        // the grouped spelling: a row equal to the pending one but for its line extends that row's l= list
        if( rowOpen_ && row.role == role_ && row.in == in_ && row.tail == tail_ )
        {
            lines_.append( "," ).append( lineText );
            return;
        }
        flushRow();
        rowOpen_ = true;
        role_.assign( row.role );
        in_.assign( row.in );
        tail_.assign( row.tail );
        lines_ = lineText;
    }

    void finish()
    {
        if( runOpen_ )
        {
            flushRun();
        }
    }

private:
    void flushRow()
    {
        if( !rowOpen_ )
        {
            return;
        }
        grouped_.append( "<u role=\"" ).append( role_ ).append( "\" l=\"" ).append( lines_ ).append( "\"" );
        if( !in_.empty() )
        {
            const std::string_view in       = in_;
            const bool             ownsFile = in.size() > path_.size() + 2 && in.starts_with( path_ ) && in.substr( path_.size(), 2 ) == "::";
            if( ownsFile )
            {
                grouped_.append( " in=\"" ).append( in.substr( path_.size() + 2 ) ).append( "\"" );
            }
            else
            {
                grouped_.append( " in_id=\"" ).append( in ).append( "\"" );
            }
        }
        grouped_.append( tail_ ).append( "/>" );
        rowOpen_ = false;
    }

    void flushRun()
    {
        flushRow();
        grouped_.append( "</f>" );
        const bool useGrouped = group_ && grouped_.size() < flat_.size();
        groupedAny_ = groupedAny_ || useGrouped;
        out_.append( useGrouped ? grouped_ : flat_ );
        flat_.clear();
        grouped_.clear();
        runOpen_ = false;
    }

    std::string& out_;
    std::string  path_, flat_, grouped_;       // the run in flight: its file, and both spellings of its rows
    std::string  role_, in_, tail_, lines_;    // the grouped row in flight
    bool         group_      = false;      // false: every run stays flat (RIPWIRE_USES_GROUP unset)
    bool         groupedAny_ = false;
    bool         runOpen_    = false;
    bool         rowOpen_    = false;
};

} // namespace rw
