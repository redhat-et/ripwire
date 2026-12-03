// lookupgate.h — THE LOOKUP GATE: does a --for question ask a terminal lookup (where X is defined, who calls X, where a literal
// is raised, what is never called) about a subject its own words name? One function, keyed on the question TEXT only, so every
// page of one answer (page 1 and each next= page) reads the same class from the same words.
//
// WHY ONE PLACE. The per-class page budget (CLASS-BUDGET, forpagebudgetswitch.h: a lookup page 1 is capped shorter than an
// exploratory one) and the stop page's class= (card S4) key on the same reading; two copies of it would drift.
//
// THE RULE (TERMINAL-P1 stage 0, tmp/orch-1130/terminal-p1/gate.py `T:` branches, transcribed; nothing added): the cue rule's class
// (questionclass.h classifyV2, P0-4b rule2) AND a QSUBJECT v1 subject of the right form (questionsubject.h readSubject, stages A + B —
// the text, no index):
//   where-defined  a plain subject (not the import form) chosen after or before the where-defined cue, or the only name; at most one
//                  plain name in the question (two when one owns the other: "the `A` interface's `m` method")
//   who-calls      a plain subject, the who-calls cue, the same name count
//   find-literal   a quoted literal
//   dead-code      a file scope, a name pattern or a plain subject
// Everything else — the import-form where-defined (a re-export chain wants the medium page), a question that names nothing, how /
// path / change questions — is exploratory.
// MEASURED (CLASS-PAGE stage 0, 130 graded DEV rows): 9 fire, every one needs <= 8 KB of page 1 to keep its items (100 %); the cue
// alone fires 14 (93 %), and the one row the subject requirement rejects (an import-form where-defined) needs 14 KB.
#pragma once

#include <cstdint>
#include <string_view>

#include "questionclass.h"     // classifyV2 — the cue rule
#include "questionsubject.h"   // readSubject — the question's subject as its text says it

namespace rw::lookupgate
{

enum class Lookup : std::uint8_t
{
    None,           // exploratory: not a terminal lookup, or no subject of the right form
    WhereDefined,
    WhoCalls,
    FindLiteral,
    DeadCode,
};

namespace detail
{
// A plain subject: a name was chosen and not through the import form.
[[nodiscard]] inline bool plainSubject( const qsubject::TextSubject& t ) noexcept
{
    return !t.primary.empty() && t.why.find( "import" ) == std::string_view::npos;
}
// One plain name in the question, or two when one owns the other.
[[nodiscard]] inline bool oneName( const qsubject::TextSubject& t ) noexcept
{
    return t.plainCount <= ( t.owner.empty() ? 1u : 2u );
}
// The subject was chosen beside the where-defined cue, or is the question's only name.
[[nodiscard]] inline bool whereDefinedPick( const qsubject::TextSubject& t ) noexcept
{
    const bool besideCue = ( t.why == "first-after-cue" || t.why == "last-before-cue" ) && t.cue == "where-defined";
    return besideCue || t.why == "sole";
}
}   // namespace detail

// THE ONE CLASS FUNCTION: the lookup a question asks, or None (exploratory).
[[nodiscard]] inline Lookup lookupClass( std::string_view q )
{
    using qclass::QClass;
    const QClass cls = qclass::classifyV2( q );
    if( cls != QClass::WhereDefined && cls != QClass::WhoCalls && cls != QClass::FindLiteral && cls != QClass::DeadCode )
    {
        return Lookup::None;   // the cue rule alone decides these: skip the subject read
    }
    const qsubject::TextSubject t     = qsubject::readSubject( q );
    const bool                  plain = detail::plainSubject( t );
    switch( cls )
    {
    case QClass::WhereDefined:
        return plain && detail::whereDefinedPick( t ) && detail::oneName( t ) ? Lookup::WhereDefined : Lookup::None;
    case QClass::WhoCalls:
        return plain && t.cue == "who-calls" && detail::oneName( t ) ? Lookup::WhoCalls : Lookup::None;
    case QClass::FindLiteral:
        return !t.literal.empty() ? Lookup::FindLiteral : Lookup::None;
    case QClass::DeadCode:
        return !t.file.empty() || !t.glob.empty() || plain ? Lookup::DeadCode : Lookup::None;
    default:
        return Lookup::None;
    }
}

[[nodiscard]] inline bool isLookup( std::string_view q ) { return lookupClass( q ) != Lookup::None; }

}   // namespace rw::lookupgate
