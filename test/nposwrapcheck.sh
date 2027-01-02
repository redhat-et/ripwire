#!/usr/bin/env bash
# nposwrapcheck.sh — gate for the --quality-delta defect-shape facets npos-wrap and unsigned-wrap (GATE in a changed
# function) and npos-stored (report-only): C++ unsigned arithmetic that wraps, which -fsanitize=integer traps.
#
# THE DEFECT. std::string / std::string_view find, rfind and find_*_of return npos on a miss, and npos + 1 wraps to 0.
# The arithmetic is defined for an unsigned type, so a Release build silently reads a miss as "from the start", but
# -fsanitize=integer (CLAUDE.md G1) traps it. #987 (6c84098e1) read a base name as `rel.substr( rel.rfind( '/' ) + 1 )`
# in a NEW function; every sanitizer run over a root-level file aborted (fixed in ec123a404 with an explicit npos branch).
# §1 copies that pre-fix line VERBATIM, inside a new function, and requires it to GATE.
#
#   npos-wrap      `x.find…( … ) + K` inline, with no npos test of that value earlier in the function. GATES in a CHANGED
#                  function (owner 12-04: one the change added or edited), never on an existing site the change left alone.
#   npos-stored    `p = x.find…( … ); … p + K` with no comparison of p earlier in the function. REPORT-ONLY: the scan
#                  cannot prove that a test it does see dominates the use.
#   unsigned-wrap  `n-- > 0` / `n-- == 0` on a counter the function declares unsigned (owner 12-10): the final test still
#                  decrements, so 0 wraps to the maximum. GATES in a changed function, like npos-wrap. 05f62f5cf's parent
#                  (`for( std::size_t i = fit.taken; i-- > 0; )`, writeSites) aborted CI's UBSan leg; §1 copies it.
# Train C's two npos fixes are §1 positives too, their pre-fix lines verbatim: a277afba1 (receiverTypeArgs,
# `named.substr( named.find_last_of( '.' ) + 1 )`) and 911b11448 (whereNoteKey, `whereRow.find( '\t', whereRow.find( '\t', 2 ) + 1 )`).
#
# WHAT THIS GATE ASSERTS
#   §0 PREMISE    — every count below is of rows the run SAW: an arm that judges zero sites FAILs.
#   §1 POSITIVES  — the #987 line verbatim in a NEW function (gates, origin="new-symbol"), the same shape added to a
#                   function that EXISTED at the baseline (gates, preexisting-worse), `+ K` with K != 1, `->find`, a
#                   find_last_of, and the stored form (npos-stored, sev="minor", never gating). Each row names its site (p=).
#   §2 NEGATIVES  — every guarded form the NPOS-WRAP-SWEEP site table (tmp/orch-1203/npos-wrap-sweep/SITES.md) found
#                   in ripwire's own src/: the ?: guard (`== npos ? 0 : … + 1`), the enclosing if (`!= npos`), the early
#                   return on a WIDER needle (`find( "::" ) == npos` return, then `rfind( ':' ) + 1`), the starts_with /
#                   ends_with / contains short-circuit, the value found and tested on the line above, a guard in the
#                   enclosing function of a lambda or of a local class's method (judged in the OUTERMOST span), the std::min clamp, and, for npos-stored, a tested and a clamped name.
#   §3 MUTATION   — every §2 negative has a TWIN, the same text with only its guard removed, judged in the SAME run: the
#                   negative is silent AND its twin fires (an absence off a blind scan proves nothing).
#   §1U UNSIGNED  — 05f62f5cf's loop verbatim in a new function; `n-- == 0` on an unsigned parameter; `unsigned long long`
#                   with `0u`; added to a function that existed (gates, preexisting-worse). Negatives with twins: a signed
#                   counter, the 1-based cursor fix, a nearer signed declaration shadowing an unsigned one.
#   §3b CR ROUND 1 (#1030), negatives with twins: `+ 0` (npos + 0 is npos; twin `+ 1`); an npos test of p made BEFORE p was
#                   rebound clears the first find, one made AFTER `p = s.find( '/' )` does not (twin); a guard with a start
#                   position clears a default-bounds rfind, a default-bounds guard does not clear find( ':', 1 ) (twin);
#                   `n && n-- > 0` (twin unguarded; `!n &&` is a positive); an unsigned declaration in a block or a for-init
#                   that ENDED before the decrement (twins decrement inside it).
#   §3c FLOORS 0.7.3 (the three limits #1030's CR replies stated), each with negatives + twins and near-miss positives:
#                   (1) unsigned-wrap reads an earlier zero guard that leaves (`if( n == 0 ) { return; }`, `if( !n ) continue;`,
#                   a block ending in throw); still reported: the counter reassigned between, a guard on another variable, one
#                   in a sibling block, one before a loop condition, a zero branch that does not leave. (2) npos-wrap compares
#                   start positions: find( ':', a ) clears find( ':', a ), not find( ':', b ). (3) unsigned-wrap's scope walk
#                   skips a lambda head with mutable / noexcept( … ) / an attribute / a trailing `-> T`; the outer unsigned
#                   parameter past such a lambda still reports.
#   §3d FIX ROUND 1   positives the floor-1 clearance must not hide (braceless loop bodies incl. a macro loop, compound
#                   assignments, #ifdef arms, aliases made before the guard, goto, Duff's case label, braced loop / lambda /
#                   local class after the guard, a case label or &n between) and npos-wrap start positions searched in opposite
#                   directions; one negative with twin keeps `while( c ) ;` and a do-while between guard and decrement cleared.
#   §3e FIX ROUND 2 positives: a macro loop after an if's `)` or else, or with a body starting `++` / `(`; a braceless body
#                   behind [[likely]]; aliases through std::ref / std::addressof / an init-capture, `auto& r = ( n )`,
#                   `T& r = c ? n : m`, `decltype( auto ) r = ( n )`.
#   §3f CR ROUND (#1057) positives: a bounded rfind guard whose needle holds the site's past offset 0, a decrement in a loop
#                   macro's argument, a reference counter, and_eq, `( n ) =`, `&( n )`, a labeled guard under an outer if, a
#                   form-feed #endif, an npos-stored binding through `|=`; one negative with twin: rfind( "ab", 0 ) clears rfind( 'a', 0 ).
#   §4 ENUMERATIONS — the three facet names in --help (the defect-shape list and the --ack-only list) and in the compact
#                   legend's defect= row; --ack-only=NAME selects each; the full legend carries each facet's reading.
#   §5 GATING     — npos-wrap and unsigned-wrap rows in a changed function carry gating="1" whatever their origin and are
#                   counted in the header's gating=;
#                   npos-stored rows carry sev="minor" and no gating=; a corpus whose only shape is npos-stored exits 0.
#   §6 MOVED      — an untouched site is not new: a corpus whose baseline already holds the shape, edited elsewhere,
#                   prints no row (qd reports only what got worse); and an existing site inside a function the change
#                   edited elsewhere prints no row either (the site itself was not touched).
#   §6c INITIALIZER — the unsigned-wrap identity leaves the declaration's initializer out: `= 0` edited to `= 0u` leaves the
#                   untouched decrement the baseline's site (no row); a second decrement alike counts 1 -> 2 and gates (twin).
#   §7 UNTOUCHED FUNCTION — a site that reads as new in a function whose own body did not change (its guard was deleted in
#                   the ENCLOSING function, the site sits in a local class's method) prints, but sev="minor", never gating:
#                   gating is for changed functions only.
#
#   §8 KINDS-SCOPED RANGE — `--quality-delta=A..B --quality-kinds=defect-shape` reads an edited function as changed (the
#                   one-kind base snapshot records the body hashes): its row gates, the untouched function's stays minor.
#
# STATED FLOORS (no row is not a verdict on these): a find whose receiver is not a plain postfix expression (a literal,
# a braced temporary); a value parenthesized before the `+`; `K + x.find( c )` (the find on the right); a guard the
# scan cannot spell (a helper that proves the byte, an invariant of the producer); a guard AFTER the site. A guard
# anywhere earlier in the outermost function clears a site — the scan does not prove dominance (precision first).
#
# Every absence below is read off a delta run that SUCCEEDED (rc 0 or 2 and a <quality-delta root).
# Operates in temp dirs; the repo is never touched.
#
# Usage:  bash test/nposwrapcheck.sh "$PWD/build/ripwire"
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # absolutize BEFORE we cd away
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" nposwrapcheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "  SKIP  nposwrapcheck (git not available)"; exit 0; }

WRAP=npos-wrap        # §4: the ONE spelling of each facet every arm below reads
STORED=npos-stored
UWRAP=unsigned-wrap

WORK="$( mktemp -d )" || { echo "  FAIL  nposwrapcheck: mktemp -d failed"; exit 1; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "  FAIL  nposwrapcheck: no temp dir"; exit 1; }
trap 'rm -rf "$WORK"' EXIT
echo "nposwrapcheck: BIN=$BIN  facets=$WRAP,$STORED,$UWRAP  (temp corpora)"

# ── harness ─────────────────────────────────────────────────────────────────────────────────────────────
QD_OUT=""; QD_RC=99; QD_OK=0
nw_run(){    # DIR [extra args] → QD_OUT, QD_RC, QD_OK (1 only when the run succeeded and produced its root)
    local d="$WORK/$1"; shift
    QD_OUT="$( cd "$d" && "$BIN" . --quality-delta --no-cache "$@" 2>/dev/null )"
    QD_RC=$?
    QD_OK=0
    if { [ "$QD_RC" = 0 ] || [ "$QD_RC" = 2 ]; } && printf '%s' "$QD_OUT" | grep -q '<quality-delta '; then
        QD_OK=1
    else
        no "the delta run in $1 failed (rc=$QD_RC) — no assertion below reads an absence off it"
    fi
}
nw_rows(){ printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<r kind="defect-shape" '; }
nw_row(){  nw_rows | grep "defect=\"$1\"" | grep " p=\"src/$2.cpp:"; }    # FACET FIXTURE → that facet's row in src/FIXTURE.cpp
nw_any(){  nw_rows | grep -e "defect=\"$WRAP\"" -e "defect=\"$STORED\"" -e "defect=\"$UWRAP\"" | grep " p=\"src/$1.cpp:"; }

nw_has(){    # LABEL FACET FIXTURE — exactly one row of FACET in src/FIXTURE.cpp
    local row; row="$( nw_row "$2" "$3" )"
    if [ -z "$row" ]; then
        no "$1: no defect=\"$2\" row in src/$3.cpp"
        nw_rows | head -20
        return 1
    fi
    if [ "$( printf '%s\n' "$row" | wc -l | tr -d ' ' )" != 1 ]; then
        no "$1: more than one defect=\"$2\" row in src/$3.cpp: $row"
        return 1
    fi
    ok "$1: defect=\"$2\" in src/$3.cpp"
    return 0
}
# §2 + §3: NEG is silent (no npos row of either facet) and TWIN — the same text with its guard removed — fires FACET.
PAIRS=0
nw_pair(){   # NEG TWIN FACET WHY
    if [ "$QD_OK" != 1 ]; then
        no "§2 $1: cannot read an absence off a failed run"
        return 1
    fi
    if [ -z "$( nw_row "$3" "$2" )" ]; then
        no "§3 $1: the mutation twin src/$2.cpp printed no $3 row, so the absence in src/$1.cpp proves nothing"
        return 1
    fi
    local row; row="$( nw_any "$1" )"
    if [ -n "$row" ]; then
        no "§2 $1: false positive ($4): $row"
        return 1
    fi
    ok "§2 $1: silent ($4); its twin $2 fires $3"
    PAIRS=$(( PAIRS + 1 ))
    return 0
}

# ── the corpus ──────────────────────────────────────────────────────────────────────────────────────────
# Every fixture is its own file. The baseline commit holds src/kept.cpp (a function the §1 "existing" arm edits) and
# src/old.cpp (a site the baseline already has, for §6); every other fixture is ADDED after the commit, so each of its
# functions is new code. The twins (t_*) are their negatives with ONLY the guard deleted.
mkdir -p "$WORK/nw/src" || { echo "  FAIL  nposwrapcheck: mkdir failed"; exit 1; }
( cd "$WORK/nw" && git init -q && git config user.email t@t && git config user.name t ) \
    || { echo "  FAIL  nposwrapcheck: fixture repo could not be created"; exit 1; }
cat >"$WORK/nw/src/kept.cpp" <<'EOF'
#include <string_view>
std::string_view tailOf( std::string_view spec )
{
    const std::size_t dot = spec.size();
    return spec.substr( 0, dot );
}
EOF
cat >"$WORK/nw/src/old.cpp" <<'EOF'
#include <string_view>
std::string_view afterHash( std::string_view key )
{
    return key.substr( key.find( '#' ) + 1 );
}
std::size_t countDown( std::size_t n )
{
    std::size_t steps = 0;
    while( n-- > 0 )
    {
        ++steps;
    }
    return steps;
}
int unrelated( int a )
{
    return a + 1;
}
EOF
# §6b: a function holding an existing site of each gating facet; the change edits ANOTHER line of it
cat >"$WORK/nw/src/edited.cpp" <<'EOF'
#include <string_view>
std::size_t editedElsewhere( std::string_view key, std::size_t n )
{
    std::size_t total = key.substr( key.find( '#' ) + 1 ).size();
    while( n-- > 0 )
    {
        ++total;
    }
    return total;
}
EOF
cat >"$WORK/nw/src/keptu.cpp" <<'EOF'
#include <cstdint>
std::uint32_t sumDown( std::uint32_t n )
{
    std::uint32_t sum = 0;
    return sum + n;
}
EOF
# §7: the guard lives in the enclosing function; the change deletes it there and leaves the local class's method alone
cat >"$WORK/nw/src/local7.cpp" <<'EOF'
#include <string_view>
std::string_view viaLocal7( std::string_view v )
{
    if( v.find( '>' ) == std::string_view::npos )
    {
        return v;
    }
    struct Cut7
    {
        std::string_view v;
        std::string_view head() const
        {
            return v.substr( 0, v.find( '>' ) + 1 );
        }
    };
    return Cut7{ v }.head();
}
EOF
# §6c (CR 4882511075): an unsigned-wrap decrement whose declaration's INITIALIZER the change edits; and its twin, which also
# gains a second decrement alike (the identity is counted, so the added one is new)
cat >"$WORK/nw/src/initedit.cpp" <<'EOF'
#include <cstddef>
std::size_t initEdit( std::size_t extra )
{
    std::size_t n = 0;
    std::size_t steps = extra;
    while( n-- > 0 )
    {
        ++steps;
    }
    return steps;
}
EOF
cat >"$WORK/nw/src/initedit2.cpp" <<'EOF'
#include <cstddef>
std::size_t initEditT( std::size_t extra )
{
    std::size_t n = 0;
    std::size_t steps = extra;
    while( n-- > 0 )
    {
        ++steps;
    }
    return steps;
}
EOF
( cd "$WORK/nw" && git add -A >/dev/null 2>&1 && git commit -qm base >/dev/null 2>&1 ) \
    || { echo "  FAIL  nposwrapcheck: baseline commit failed"; exit 1; }

# §1 POSITIVES
# #987's pre-fix line, verbatim (6c84098e1 src/publicapi.h:397), in a NEW function
cat >"$WORK/nw/src/p_987.cpp" <<'EOF'
#include <string_view>
bool isProgramFile( std::string_view rel )
{
    const std::string_view base = rel.substr( rel.rfind( '/' ) + 1 );   // npos + 1 == 0: the whole path
    return base == "main.cpp";
}
EOF
# the same shape added to a function that EXISTED at the baseline (preexisting-worse)
cat >"$WORK/nw/src/kept.cpp" <<'EOF'
#include <string_view>
std::string_view tailOf( std::string_view spec )
{
    const std::size_t dot = spec.find_last_of( ".#" ) + 1;
    return spec.substr( 0, dot );
}
EOF
cat >"$WORK/nw/src/p_plusk.cpp" <<'EOF'
#include <string_view>
std::string_view lastSegment( std::string_view path )
{
    return path.substr( path.rfind( "::" ) + 2 );
}
EOF
cat >"$WORK/nw/src/p_arrow.cpp" <<'EOF'
#include <string>
std::string valueOf( const std::string* line )
{
    return line->substr( line->find( '=' ) + 1 );
}
EOF
cat >"$WORK/nw/src/p_stored.cpp" <<'EOF'
#include <string_view>
std::string_view afterColon( std::string_view s )
{
    const std::size_t colon = s.find( ':' );
    return s.substr( colon + 1 );
}
EOF

# Train C's two npos fixes, their pre-fix lines verbatim, in new functions
# a277afba1^ src/gomethodset.h receiverTypeArgs
cat >"$WORK/nw/src/p_a277.cpp" <<'EOF'
#include <string_view>
bool receiverNamed( std::string_view written, std::size_t open, std::string_view iface )
{
    const std::string_view named = written.substr( 0, open );
    if( named.substr( named.find_last_of( '.' ) + 1 ) != iface )   // npos + 1 == 0: the whole name
    {
        return false;
    }
    return true;
}
EOF
# 911b11448^ src/notestale.h whereNoteKey (the inner find wraps inline; targetEnd + 1 is the stored form)
cat >"$WORK/nw/src/p_911.cpp" <<'EOF'
#include <string>
struct StaleCacheRows
{
    // `W <sha> <target>\t` of a where row: the note it answers, whatever the witness
    static std::string whereNoteKey( const std::string& whereRow )
    {
        const std::size_t targetEnd = whereRow.find( '\t', whereRow.find( '\t', 2 ) + 1 );
        return whereRow.substr( 0, targetEnd + 1 );
    }
};
EOF

# §1U unsigned-wrap POSITIVES
# 05f62f5cf^ src/forreadnarrow.h writeSites, the loop verbatim
cat >"$WORK/nw/src/p_05f.cpp" <<'EOF'
#include <string>
#include <vector>
struct Site { std::size_t at; std::string text; };
struct Fit { std::size_t taken; };
inline void writeSites( std::string& doc, const std::vector<Site>& sites, const Fit& fit )
{
    for( std::size_t i = fit.taken; i-- > 0; ) { doc.insert( sites[ i ].at, sites[ i ].text ); }
}
EOF
cat >"$WORK/nw/src/p_ueq.cpp" <<'EOF'
#include <cstddef>
bool spendAll( std::size_t left )
{
    for( ;; )
    {
        if( left-- == 0 )
        {
            return false;
        }
    }
}
EOF
cat >"$WORK/nw/src/p_ull.cpp" <<'EOF'
unsigned long long countBack( unsigned long long n )
{
    unsigned long long seen = 0;
    while( n-- > 0u )
    {
        ++seen;
    }
    return seen;
}
EOF
# the same shape added to a function that EXISTED at the baseline (preexisting-worse)
cat >"$WORK/nw/src/keptu.cpp" <<'EOF'
#include <cstdint>
std::uint32_t sumDown( std::uint32_t n )
{
    std::uint32_t sum = 0;
    for( std::uint32_t k = n; k-- > 0; )
    {
        sum += k;
    }
    return sum + n;
}
EOF

# §2 NEGATIVES and their §3 TWINS (the twin deletes the guard and nothing else)
cat >"$WORK/nw/src/n_ternary.cpp" <<'EOF'
#include <string_view>
std::string_view baseOf( std::string_view rel )
{
    return rel.substr( rel.rfind( '/' ) == std::string_view::npos ? 0 : rel.rfind( '/' ) + 1 );
}
EOF
cat >"$WORK/nw/src/t_ternary.cpp" <<'EOF'
#include <string_view>
std::string_view baseOfT( std::string_view rel )
{
    return rel.substr( rel.rfind( '/' ) + 1 );
}
EOF
cat >"$WORK/nw/src/n_if.cpp" <<'EOF'
#include <string>
std::string afterBracket( const std::string& line )
{
    if( line.find( ']' ) != std::string::npos )
    {
        return line.substr( line.find( ']' ) + 1 );
    }
    return line;
}
EOF
cat >"$WORK/nw/src/t_if.cpp" <<'EOF'
#include <string>
std::string afterBracketT( const std::string& line )
{
    {
        return line.substr( line.find( ']' ) + 1 );
    }
    return line;
}
EOF
cat >"$WORK/nw/src/n_return.cpp" <<'EOF'
#include <string_view>
std::string_view memberName( std::string_view symbol )
{
    if( symbol.find( "::" ) == std::string_view::npos )
    {
        return symbol;
    }
    return symbol.substr( symbol.rfind( ':' ) + 1 );
}
EOF
cat >"$WORK/nw/src/t_return.cpp" <<'EOF'
#include <string_view>
std::string_view memberNameT( std::string_view symbol )
{
    return symbol.substr( symbol.rfind( ':' ) + 1 );
}
EOF
cat >"$WORK/nw/src/n_starts.cpp" <<'EOF'
#include <string_view>
std::string_view excludesValue( std::string_view entry )
{
    if( entry.starts_with( "core.excludesfile\n" ) )
    {
        return entry.substr( entry.find( '\n' ) + 1 );
    }
    return {};
}
EOF
cat >"$WORK/nw/src/t_starts.cpp" <<'EOF'
#include <string_view>
std::string_view excludesValueT( std::string_view entry )
{
    {
        return entry.substr( entry.find( '\n' ) + 1 );
    }
    return {};
}
EOF
cat >"$WORK/nw/src/n_ends.cpp" <<'EOF'
#include <string_view>
std::string_view selfClosing( std::string_view text )
{
    return text.ends_with( "/>" ) ? text.substr( 0, text.find( '>' ) + 1 ) : text;
}
EOF
cat >"$WORK/nw/src/t_ends.cpp" <<'EOF'
#include <string_view>
std::string_view selfClosingT( std::string_view text )
{
    return text.substr( 0, text.find( '>' ) + 1 );
}
EOF
cat >"$WORK/nw/src/n_contains.cpp" <<'EOF'
#include <string_view>
std::string_view hashTail( std::string_view k )
{
    if( !k.contains( '#' ) )
    {
        return k;
    }
    return k.substr( k.find( '#' ) + 1 );
}
EOF
cat >"$WORK/nw/src/t_contains.cpp" <<'EOF'
#include <string_view>
std::string_view hashTailT( std::string_view k )
{
    return k.substr( k.find( '#' ) + 1 );
}
EOF
cat >"$WORK/nw/src/n_above.cpp" <<'EOF'
#include <string>
std::string rhs( const std::string& s )
{
    const std::size_t at = s.find( '=' );
    if( at == std::string::npos )
    {
        return {};
    }
    return s.substr( s.find( '=' ) + 1 );
}
EOF
cat >"$WORK/nw/src/t_above.cpp" <<'EOF'
#include <string>
std::string rhsT( const std::string& s )
{
    return s.substr( s.find( '=' ) + 1 );
}
EOF
cat >"$WORK/nw/src/n_lambda.cpp" <<'EOF'
#include <string_view>
std::string_view viaLambda( std::string_view v )
{
    if( v.find( '>' ) == std::string_view::npos )
    {
        return v;
    }
    auto open = [ v ]() { return v.substr( 0, v.find( '>' ) + 1 ); };
    return open();
}
EOF
cat >"$WORK/nw/src/t_lambda.cpp" <<'EOF'
#include <string_view>
std::string_view viaLambdaT( std::string_view v )
{
    auto open = [ v ]() { return v.substr( 0, v.find( '>' ) + 1 ); };
    return open();
}
EOF
# a method of a LOCAL class is its own function span, nested in the enclosing function's: the guard sits in the enclosing
# function, so the site is judged inside the OUTERMOST span (a nested span is never judged on its own)
cat >"$WORK/nw/src/n_local.cpp" <<'EOF'
#include <string_view>
std::string_view viaLocal( std::string_view v )
{
    if( v.find( '>' ) == std::string_view::npos )
    {
        return v;
    }
    struct Cut
    {
        std::string_view v;
        std::string_view head() const
        {
            return v.substr( 0, v.find( '>' ) + 1 );
        }
    };
    return Cut{ v }.head();
}
EOF
cat >"$WORK/nw/src/t_local.cpp" <<'EOF'
#include <string_view>
std::string_view viaLocalT( std::string_view v )
{
    struct Cut
    {
        std::string_view v;
        std::string_view head() const
        {
            return v.substr( 0, v.find( '>' ) + 1 );
        }
    };
    return Cut{ v }.head();
}
EOF
cat >"$WORK/nw/src/n_clamp.cpp" <<'EOF'
#include <algorithm>
#include <string_view>
std::size_t endOf( std::string_view s )
{
    return std::min( s.find( ';' ), s.size() ) + 1;
}
EOF
cat >"$WORK/nw/src/t_clamp.cpp" <<'EOF'
#include <algorithm>
#include <string_view>
std::size_t endOfT( std::string_view s )
{
    return s.find( ';' ) + 1;
}
EOF
cat >"$WORK/nw/src/n_stested.cpp" <<'EOF'
#include <string_view>
std::string_view afterTab( std::string_view s )
{
    const std::size_t tab = s.find( '\t' );
    if( tab == std::string_view::npos )
    {
        return s;
    }
    return s.substr( tab + 1 );
}
EOF
cat >"$WORK/nw/src/t_stested.cpp" <<'EOF'
#include <string_view>
std::string_view afterTabT( std::string_view s )
{
    const std::size_t tab = s.find( '\t' );
    return s.substr( tab + 1 );
}
EOF
cat >"$WORK/nw/src/n_sbound.cpp" <<'EOF'
#include <string_view>
std::string_view afterSemi( std::string_view s, std::size_t end )
{
    const std::size_t semi = s.find( ';' );
    return semi < end ? s.substr( semi + 1 ) : s;
}
EOF
cat >"$WORK/nw/src/t_sbound.cpp" <<'EOF'
#include <string_view>
std::string_view afterSemiT( std::string_view s, std::size_t end )
{
    const std::size_t semi = s.find( ';' );
    return end > 0 ? s.substr( semi + 1 ) : s;
}
EOF
# unsigned-wrap: a signed counter does not wrap (the twin declares it std::size_t)
cat >"$WORK/nw/src/n_usigned.cpp" <<'EOF'
int signedDown( int n )
{
    int seen = 0;
    for( int i = n; i-- > 0; )
    {
        ++seen;
    }
    return seen;
}
EOF
cat >"$WORK/nw/src/t_usigned.cpp" <<'EOF'
#include <cstddef>
int signedDownT( int n )
{
    int seen = 0;
    for( std::size_t i = n; i-- > 0; )
    {
        ++seen;
    }
    return seen;
}
EOF
# unsigned-wrap: the house fix, a 1-based cursor counted down (the twin is the idiom it replaced)
cat >"$WORK/nw/src/n_ucursor.cpp" <<'EOF'
#include <cstddef>
std::size_t cursorDown( std::size_t n )
{
    std::size_t seen = 0;
    for( std::size_t c = n; c > 0; --c )
    {
        seen += c - 1;
    }
    return seen;
}
EOF
cat >"$WORK/nw/src/t_ucursor.cpp" <<'EOF'
#include <cstddef>
std::size_t cursorDownT( std::size_t n )
{
    std::size_t seen = 0;
    for( std::size_t c = n; c-- > 0; )
    {
        seen += c;
    }
    return seen;
}
EOF
# unsigned-wrap: the NEAREST declaration decides — a lambda's int parameter shadows the function's size_t
cat >"$WORK/nw/src/n_ushadow.cpp" <<'EOF'
#include <cstddef>
std::size_t shadowed( std::size_t i )
{
    auto f = []( int i ) { int n = 0; while( i-- > 0 ) { ++n; } return n; };
    return f( 3 ) + i;
}
EOF
cat >"$WORK/nw/src/t_ushadow.cpp" <<'EOF'
#include <cstddef>
std::size_t shadowedT( std::size_t i )
{
    auto f = []( std::size_t i ) { int n = 0; while( i-- > 0 ) { ++n; } return n; };
    return f( 3 ) + i;
}
EOF
# CR round 1 on #1030 — each a negative with its twin, judged in the same run (§2/§3 reading):
# npos-wrap: `+ 0` adds nothing, so npos + 0 is npos (CR 4882511048); the twin adds 1
cat >"$WORK/nw/src/n_pluszero.cpp" <<'EOF'
#include <string>
std::size_t plusZero( const std::string& s )
{
    return s.find( ':' ) + 0;
}
EOF
cat >"$WORK/nw/src/t_pluszero.cpp" <<'EOF'
#include <string>
std::size_t plusZeroT( const std::string& s )
{
    return s.find( ':' ) + 1;
}
EOF
# npos-wrap: a test of p before p is rebound still proves the first find (the negative); a test AFTER `p = s.find( '/' )`
# tests the '/' search, so `s.find( ':' ) + 1` is unguarded (the twin; CR on defectshape.h 6577-6581: the stale binding cleared it)
cat >"$WORK/nw/src/n_rebind.cpp" <<'EOF'
#include <string>
std::size_t reboundBefore( const std::string& s )
{
    auto p = s.find( ':' );
    if( p == std::string::npos )
    {
        return 0;
    }
    p = s.find( '/' );
    return s.find( ':' ) + 1 + p;
}
EOF
cat >"$WORK/nw/src/t_rebind.cpp" <<'EOF'
#include <string>
std::size_t reboundAfter( const std::string& s )
{
    auto p = s.find( ':' );
    p = s.find( '/' );
    if( p == std::string::npos )
    {
        return 0;
    }
    return s.find( ':' ) + 1 + p;
}
EOF
# npos-wrap: a guard WITH a start position proves the byte present, so it clears a default-bounds rfind (the negative); a
# default-bounds guard does not clear a search that starts past it, find( ':', 1 ) (the twin; CR on defectshape.h 6515-6520)
cat >"$WORK/nw/src/n_bounds.cpp" <<'EOF'
#include <string>
std::size_t boundedGuard( const std::string& s )
{
    if( s.find( ':', 1 ) == std::string::npos )
    {
        return 0;
    }
    return s.rfind( ':' ) + 1;
}
EOF
cat >"$WORK/nw/src/t_bounds.cpp" <<'EOF'
#include <string>
std::size_t boundedSite( const std::string& s )
{
    if( s.find( ':' ) == std::string::npos )
    {
        return 0;
    }
    return s.find( ':', 1 ) + 1;
}
EOF
# unsigned-wrap: `n &&` keeps zero from reaching the decrement (CR 4882511066); the twin drops the guard
cat >"$WORK/nw/src/n_uand.cpp" <<'EOF'
bool andGuard( unsigned n )
{
    return n && n-- > 0;
}
EOF
cat >"$WORK/nw/src/t_uand.cpp" <<'EOF'
bool andGuardT( unsigned n )
{
    return n-- > 0;
}
EOF
# unsigned-wrap: `!n &&` lets ONLY zero through, so it is no guard (a positive)
cat >"$WORK/nw/src/p_unot.cpp" <<'EOF'
bool notGuard( unsigned n )
{
    return !n && n-- == 0;
}
EOF
# unsigned-wrap: an unsigned declaration in a block that ENDED before the decrement does not name the counter (CR 4882511055);
# the twin decrements inside that block, which still encloses it
cat >"$WORK/nw/src/n_ublock.cpp" <<'EOF'
bool blockShadow()
{
    int n = 0;
    {
        unsigned n = 1;
        (void)n;
    }
    return n-- == 0;
}
EOF
cat >"$WORK/nw/src/t_ublock.cpp" <<'EOF'
bool blockShadowT()
{
    int n = 0;
    {
        unsigned n = 1;
        return n-- == 0;
    }
}
EOF
# unsigned-wrap: a for-init's unsigned counter is out of scope after its loop, where the int parameter is decremented; the
# twin decrements the for-init's own counter
cat >"$WORK/nw/src/n_ufor.cpp" <<'EOF'
int forShadow( int n )
{
    for( unsigned n = 3; n > 0; --n )
    {
    }
    return n-- == 0 ? 1 : 0;
}
EOF
cat >"$WORK/nw/src/t_ufor.cpp" <<'EOF'
int forShadowT( int n )
{
    for( unsigned n = 3; n-- > 0; )
    {
    }
    return n;
}
EOF
# ── §3c FLOORS 0.7.3 (NPOS-SCANNER-FLOORS-073): the three limits #1030's CR replies stated, each closed with arms ──────────────
# unsigned-wrap, floor 1: an earlier zero guard that LEAVES clears the decrement — a braced `if( n == 0 ) { return; }` (n_uguard),
# a braceless `if( !n ) continue;` in a loop body (n_unot), `if( 0 == n ) { …; throw …; }` (n_uthrow); each twin drops the guard
cat >"$WORK/nw/src/n_uguard.cpp" <<'EOF'
#include <cstddef>
bool takeOne( std::size_t n )
{
    if( n == 0 )
    {
        return false;
    }
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/t_uguard.cpp" <<'EOF'
#include <cstddef>
bool takeOneT( std::size_t n )
{
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/n_unot.cpp" <<'EOF'
unsigned countOnes( const unsigned* v, unsigned count )
{
    unsigned ones = 0;
    for( unsigned i = 0; i < count; ++i )
    {
        unsigned n = v[i];
        if( !n )
            continue;
        if( n-- == 0 )
        {
            ++ones;
        }
    }
    return ones;
}
EOF
cat >"$WORK/nw/src/t_unot.cpp" <<'EOF'
unsigned countOnesT( const unsigned* v, unsigned count )
{
    unsigned ones = 0;
    for( unsigned i = 0; i < count; ++i )
    {
        unsigned n = v[i];
        if( n-- == 0 )
        {
            ++ones;
        }
    }
    return ones;
}
EOF
cat >"$WORK/nw/src/n_uthrow.cpp" <<'EOF'
#include <cstdint>
#include <stdexcept>
std::uint32_t lastSlot( std::uint32_t n, int& misses )
{
    if( 0 == n )
    {
        ++misses;
        throw std::out_of_range( "empty" );
    }
    return n-- == 0 ? 0u : n;
}
EOF
cat >"$WORK/nw/src/t_uthrow.cpp" <<'EOF'
#include <cstdint>
#include <stdexcept>
std::uint32_t lastSlotT( std::uint32_t n, int& misses )
{
    return n-- == 0 ? 0u : n;
}
EOF
# unsigned-wrap, floor 1 near-misses that must STILL report: the counter reassigned between guard and decrement, a guard on a
# different variable, a guard in a sibling block, a guard before a loop condition (the loop decrements again past zero), and a
# zero branch that does not leave
cat >"$WORK/nw/src/p_ureassign.cpp" <<'EOF'
#include <cstddef>
bool reassigned( std::size_t n, std::size_t m )
{
    if( n == 0 )
    {
        return false;
    }
    n = m;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_uother.cpp" <<'EOF'
#include <cstddef>
bool otherGuard( std::size_t n, std::size_t m )
{
    if( m == 0 )
    {
        return false;
    }
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_usibling.cpp" <<'EOF'
#include <cstddef>
bool siblingGuard( std::size_t n, bool strict )
{
    if( strict )
    {
        if( n == 0 )
        {
            return false;
        }
    }
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_uloop.cpp" <<'EOF'
#include <cstddef>
std::size_t drainAll( std::size_t n )
{
    std::size_t steps = 0;
    if( n == 0 )
    {
        return 0;
    }
    while( n-- > 0 )
    {
        ++steps;
    }
    return steps;
}
EOF
cat >"$WORK/nw/src/p_unoleave.cpp" <<'EOF'
#include <cstddef>
bool noLeave( std::size_t n, int& misses )
{
    if( n == 0 )
    {
        ++misses;
    }
    return n-- > 0;
}
EOF
# npos-wrap, floor 2: a guard clears a site with a start position only when the two starts are the same expression. The negative
# tests find( ':', a ) and adds to find( ':', a ); its twin drops the guard; the near-miss tests find( ':', a ) and adds to
# find( ':', b ), which must report
cat >"$WORK/nw/src/n_startpos.cpp" <<'EOF'
#include <string>
std::size_t sameStart( const std::string& s, std::size_t a )
{
    if( s.find( ':', a ) == std::string::npos )
    {
        return 0;
    }
    return s.find( ':', a ) + 1;
}
EOF
cat >"$WORK/nw/src/t_startpos.cpp" <<'EOF'
#include <string>
std::size_t sameStartT( const std::string& s, std::size_t a )
{
    return s.find( ':', a ) + 1;
}
EOF
cat >"$WORK/nw/src/p_startpos.cpp" <<'EOF'
#include <string>
std::size_t otherStart( const std::string& s, std::size_t a, std::size_t b )
{
    if( s.find( ':', a ) == std::string::npos )
    {
        return 0;
    }
    return s.find( ':', b ) + 1;
}
EOF
# unsigned-wrap, floor 3: a lambda whose head carries `mutable`, `noexcept( … )` with an attribute, or a trailing `-> T` ended
# before the decrement, so its unsigned parameter does not name the int counter; each twin decrements inside that lambda. The
# near-miss keeps the outer unsigned parameter in scope past such a lambda (the skip stops at the lambda's own parameters)
cat >"$WORK/nw/src/n_ulmut.cpp" <<'EOF'
int lambdaMutable( int n )
{
    auto f = [ & ]( unsigned n ) mutable { return n; };
    (void)f;
    return n-- == 0 ? 1 : 0;
}
EOF
cat >"$WORK/nw/src/t_ulmut.cpp" <<'EOF'
int lambdaMutableT( int n )
{
    auto f = [ & ]( unsigned n ) mutable { return n-- == 0; };
    (void)f;
    return n;
}
EOF
cat >"$WORK/nw/src/n_ulnoex.cpp" <<'EOF'
int lambdaNoexcept( int n )
{
    auto f = []( unsigned n ) noexcept( true ) [[nodiscard]] { return n; };
    (void)f;
    return n-- == 0 ? 1 : 0;
}
EOF
cat >"$WORK/nw/src/t_ulnoex.cpp" <<'EOF'
int lambdaNoexceptT( int n )
{
    auto f = []( unsigned n ) noexcept( true ) [[nodiscard]] { return n-- == 0; };
    (void)f;
    return n;
}
EOF
cat >"$WORK/nw/src/n_ulret.cpp" <<'EOF'
#include <vector>
int lambdaReturns( int n )
{
    auto f = []( unsigned n ) -> std::vector<int>::size_type { return n; };
    (void)f;
    return n-- == 0 ? 1 : 0;
}
EOF
cat >"$WORK/nw/src/t_ulret.cpp" <<'EOF'
#include <vector>
int lambdaReturnsT( int n )
{
    auto f = []( unsigned n ) -> std::vector<int>::size_type { return n-- == 0; };
    (void)f;
    return n;
}
EOF
cat >"$WORK/nw/src/p_ulouter.cpp" <<'EOF'
#include <cstddef>
std::size_t outerKept( std::size_t n )
{
    auto f = [ & ]( int k ) mutable noexcept -> decltype( k ) { return k; };
    (void)f;
    return n-- == 0 ? 1u : 0u;
}
EOF
# ── §3d FIX ROUND 1 (adversarial review of §3c floor 1, fixtures in tmp/orch-1212/npos-review): real wraps the zero-guard
# clearance must NOT hide. Each is a positive that must report (the 0.7.2 scan reports it; the first floor-1 draft did not):
# a braceless loop body opened after the guard (for, while, do, else-while, a macro loop REPEAT( k )), a compound assignment
# between (>>=, %=, &=), a guard or its leave inside an #ifdef arm, an alias made before the guard (&n into a pointer, a
# reference bound to n, a [&] lambda), a goto in the function (forward and backward), a case label in a nested block of the
# switch that holds the guard (Duff), a braced loop body / a lambda / a local class opened after the guard, a case label
# between, &n taken between, a structured binding of the name between, and npos-wrap start positions searched in opposite directions (find vs rfind and back,
# find_first_of vs find_last_of). The negative n_rloopshape keeps `while( busy() ) ;` and `do { … } while( … );` cleared.
cat >"$WORK/nw/src/p_rbfor.cpp" <<'EOF'
#include <cstddef>
#include <vector>
int rbFor( const std::vector<int>& v, std::size_t n )
{
    if( n == 0 )
        return -1;
    for( int e : v )
        if( n-- == 0 )
            return e;
    return -2;
}
EOF
cat >"$WORK/nw/src/p_rbwhile.cpp" <<'EOF'
#include <cstddef>
int rbWhile( std::size_t n, bool c )
{
    int hits = 0;
    if( n == 0 )
        return 0;
    while( c )
        if( n-- > 0 )
            ++hits;
        else
            break;
    return hits;
}
EOF
cat >"$WORK/nw/src/p_rbdo.cpp" <<'EOF'
#include <cstddef>
int rbDo( std::size_t n )
{
    int hits = 0;
    if( n == 0 )
        return 0;
    do
        hits += n-- > 0;
    while( hits < 4 );
    return hits;
}
EOF
cat >"$WORK/nw/src/p_relsewhile.cpp" <<'EOF'
#include <cstddef>
int rElseWhile( std::size_t n, bool c )
{
    int k = 0;
    if( n == 0 )
        return 0;
    else
        while( c )
            k += n-- > 0;
    return k;
}
EOF
cat >"$WORK/nw/src/p_rmacro.cpp" <<'EOF'
#include <cstddef>
#define REPEAT( k ) for( int i_ = 0; i_ < ( k ); ++i_ )
int rMacro( std::size_t n )
{
    int hits = 0;
    if( n == 0 )
        return 0;
    REPEAT( 4 )
        hits += n-- > 0;
    return hits;
}
EOF
cat >"$WORK/nw/src/p_rshift.cpp" <<'EOF'
#include <cstddef>
bool rShift( std::size_t n )
{
    if( n == 0 )
        return false;
    n >>= 1;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rmod.cpp" <<'EOF'
#include <cstddef>
bool rMod( std::size_t n, std::size_t m )
{
    if( n == 0 )
        return false;
    n %= m;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rand.cpp" <<'EOF'
#include <cstddef>
bool rAnd( std::size_t n )
{
    if( !n )
        return false;
    n &= 0xF0;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rifdefguard.cpp" <<'EOF'
#include <cstddef>
bool rIfdefGuard( std::size_t n )
{
#ifdef CHECKED
    if( n == 0 )
        return false;
#endif
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rifdefbranch.cpp" <<'EOF'
#include <cstddef>
void log();
bool rIfdefBranch( std::size_t n )
{
    if( n == 0 )
#ifdef STRICT
        return false;
#else
        log();
#endif
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rptr.cpp" <<'EOF'
#include <cstddef>
void zero( std::size_t* p );
bool rPtr( std::size_t n )
{
    std::size_t* p = &n;
    if( n == 0 )
        return false;
    zero( p );
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rref.cpp" <<'EOF'
#include <cstddef>
bool rRef( std::size_t n )
{
    std::size_t& r = n;
    if( n == 0 )
        return false;
    r = 0;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rlamref.cpp" <<'EOF'
#include <cstddef>
bool rLamRef( std::size_t n )
{
    auto reset = [ & ] { n = 0; };
    if( n == 0 )
        return false;
    reset();
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rgoto.cpp" <<'EOF'
#include <cstddef>
bool rGoto( std::size_t n, bool skip )
{
    if( skip )
        goto past;
    if( n == 0 )
        return false;
past:
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rgotoback.cpp" <<'EOF'
#include <cstddef>
int rGotoBack( std::size_t n )
{
    int k = 0;
    if( n == 0 )
        return 0;
again:
    if( n-- > 0 )
    {
        ++k;
        goto again;
    }
    return k;
}
EOF
cat >"$WORK/nw/src/p_rduff.cpp" <<'EOF'
#include <cstddef>
bool rDuff( std::size_t n, int x )
{
    switch( x )
    {
    case 0:
        if( n == 0 )
            return false;
        {
        case 1:
            ;
        }
        return n-- > 0;
    }
    return true;
}
EOF
cat >"$WORK/nw/src/p_rcase.cpp" <<'EOF'
#include <cstddef>
int rCase( std::size_t n, int x )
{
    switch( x )
    {
    case 1:
        if( n == 0 )
            return 0;
    case 2:
        return n-- > 0;
    }
    return 1;
}
EOF
cat >"$WORK/nw/src/p_rlamafter.cpp" <<'EOF'
#include <cstddef>
bool rLamAfter( std::size_t n )
{
    if( n == 0 )
        return false;
    auto f = [ n ]() mutable { return n-- > 0; };
    return f() && f();
}
EOF
cat >"$WORK/nw/src/p_rfindrfind.cpp" <<'EOF'
#include <string>
std::size_t rFindRfind( const std::string& s, std::size_t a )
{
    if( s.find( ':', a ) == std::string::npos )
        return 0;
    return s.rfind( ':', a ) + 1;
}
EOF
cat >"$WORK/nw/src/p_rrfindfind.cpp" <<'EOF'
#include <string>
std::size_t rRfindFind( const std::string& s, std::size_t a )
{
    if( s.rfind( ':', a ) == std::string::npos )
        return 0;
    return s.find( ':', a ) + 1;
}
EOF
cat >"$WORK/nw/src/p_rfirstlast.cpp" <<'EOF'
#include <string>
std::size_t rFirstLast( const std::string& s, std::size_t a )
{
    if( s.find_first_of( ":;", a ) == std::string::npos )
        return 0;
    return s.find_last_of( ":;", a ) + 1;
}
EOF
cat >"$WORK/nw/src/p_rbracedloop.cpp" <<'EOF'
#include <cstddef>
int rBracedLoop( std::size_t n )
{
    int hits = 0;
    if( n == 0 )
    {
        return 0;
    }
    for( int i = 0; i < 3; ++i )
    {
        hits += n-- > 0;
    }
    return hits;
}
EOF
cat >"$WORK/nw/src/p_rlocal.cpp" <<'EOF'
#include <cstddef>
bool rLocal( std::size_t n )
{
    if( n == 0 )
    {
        return false;
    }
    struct Step
    {
        bool take( std::size_t n ) { return n-- > 0; }
    };
    return Step{}.take( n - 1 );
}
EOF
cat >"$WORK/nw/src/p_raddr.cpp" <<'EOF'
#include <cstddef>
void zeroIt( std::size_t* p );
bool rAddr( std::size_t n )
{
    if( n == 0 )
    {
        return false;
    }
    zeroIt( &n );
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_rstructured.cpp" <<'EOF'
#include <cstddef>
#include <utility>
bool rStructured( std::size_t n, std::pair<std::size_t, std::size_t> p )
{
    if( n == 0 )
        return false;
    {
        auto [ n, m ] = p;
        (void)m;
        return n-- > 0;
    }
}
EOF
cat >"$WORK/nw/src/n_rloopshape.cpp" <<'EOF'
#include <cstddef>
int rLoopShape( std::size_t n, bool (*busy)() )
{
    int k = 0;
    if( n == 0 )
    {
        return 0;
    }
    while( busy() )
        ;
    do
    {
        ++k;
    } while( k < 3 );
    return n-- > 0 ? k : 0;
}
EOF
cat >"$WORK/nw/src/t_rloopshape.cpp" <<'EOF'
#include <cstddef>
int rLoopShapeT( std::size_t n, bool (*busy)() )
{
    int k = 0;
    while( busy() )
        ;
    do
    {
        ++k;
    } while( k < 3 );
    return n-- > 0 ? k : 0;
}
EOF
# §3e FIX ROUND 2 (review2): more macro-loop positions, an attributed braceless body, and aliases spelled through
# std::ref / std::cref / std::addressof, a parenthesized or ?: initializer, or decltype( auto ). Each must report.
cat >"$WORK/nw/src/p_smacroif.cpp" <<'EOF'
#include <cstddef>
#define REPEAT( k ) for( int i_ = 0; i_ < ( k ); ++i_ )
int sMacroIf( std::size_t n, bool c )
{
    int hits = 0;
    if( n == 0 )
        return 0;
    if( c )
        REPEAT( 4 ) hits += n-- > 0;
    return hits;
}
EOF
cat >"$WORK/nw/src/p_smacroelse.cpp" <<'EOF'
#include <cstddef>
#define REPEAT( k ) for( int i_ = 0; i_ < ( k ); ++i_ )
int sMacroElse( std::size_t n, bool c )
{
    int hits = 0;
    if( n == 0 )
        return 0;
    if( c )
        hits = 1;
    else
        REPEAT( 4 ) hits += n-- > 0;
    return hits;
}
EOF
cat >"$WORK/nw/src/p_smacroinc.cpp" <<'EOF'
#include <cstddef>
#define REPEAT( k ) for( int i_ = 0; i_ < ( k ); ++i_ )
int sMacroInc( std::size_t n )
{
    int hits = 0;
    if( n == 0 )
        return 0;
    REPEAT( 4 ) ++hits, hits += n-- > 0;
    return hits;
}
EOF
cat >"$WORK/nw/src/p_smacroparen.cpp" <<'EOF'
#include <cstddef>
#define REPEAT( k ) for( int i_ = 0; i_ < ( k ); ++i_ )
void use( bool );
int sMacroParen( std::size_t n )
{
    if( n == 0 )
        return 0;
    REPEAT( 4 ) ( use )( n-- > 0 );
    return 1;
}
EOF
cat >"$WORK/nw/src/p_sattrbody.cpp" <<'EOF'
#include <cstddef>
int sAttrBody( std::size_t n, bool c )
{
    int k = 0;
    if( n == 0 )
        return 0;
    while( c )
        [[likely]] if( c ) k = 1; else k += n-- > 0;
    return k;
}
EOF
cat >"$WORK/nw/src/p_sstdref.cpp" <<'EOF'
#include <cstddef>
#include <functional>
void zero( std::reference_wrapper<std::size_t> r );
bool sStdRef( std::size_t n )
{
    auto r = std::ref( n );
    if( n == 0 )
        return false;
    zero( r );
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_sdeclauto.cpp" <<'EOF'
#include <cstddef>
bool sDeclAuto( std::size_t n )
{
    decltype( auto ) r = ( n );
    if( n == 0 )
        return false;
    r = 0;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_sautoparen.cpp" <<'EOF'
#include <cstddef>
bool sAutoParen( std::size_t n )
{
    auto& r = ( n );
    if( n == 0 )
        return false;
    r = 0;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_sternref.cpp" <<'EOF'
#include <cstddef>
bool sTernRef( std::size_t n, std::size_t m, bool c )
{
    std::size_t& r = c ? n : m;
    if( n == 0 )
        return false;
    r = 0;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_saddressof.cpp" <<'EOF'
#include <cstddef>
#include <memory>
bool sAddressof( std::size_t n )
{
    std::size_t* p = std::addressof( n );
    if( n == 0 )
        return false;
    *p = 0;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_sinitcap.cpp" <<'EOF'
#include <cstddef>
#include <functional>
bool sInitCap( std::size_t n )
{
    auto f = [ r = std::ref( n ) ]() { r.get() = 0; };
    if( n == 0 )
        return false;
    f();
    return n-- > 0;
}
EOF
# §6c: the initializer edit (initedit.cpp keeps its one decrement; initedit2.cpp gains a second one alike)
cat >"$WORK/nw/src/initedit.cpp" <<'EOF'
#include <cstddef>
std::size_t initEdit( std::size_t extra )
{
    std::size_t n = 0u;
    std::size_t steps = extra;
    while( n-- > 0 )
    {
        ++steps;
    }
    return steps;
}
EOF
cat >"$WORK/nw/src/initedit2.cpp" <<'EOF'
#include <cstddef>
std::size_t initEditT( std::size_t extra )
{
    std::size_t n = 0u;
    std::size_t steps = extra;
    while( n-- > 0 )
    {
        ++steps;
    }
    while( n-- > 0 )
    {
        ++steps;
    }
    return steps;
}
EOF
# §6: old.cpp's baseline sites are untouched; only its OTHER function changes
cat >"$WORK/nw/src/old.cpp" <<'EOF'
#include <string_view>
std::string_view afterHash( std::string_view key )
{
    return key.substr( key.find( '#' ) + 1 );
}
std::size_t countDown( std::size_t n )
{
    std::size_t steps = 0;
    while( n-- > 0 )
    {
        ++steps;
    }
    return steps;
}
int unrelated( int a )
{
    return a + 2;
}
EOF
# §6b: the function is edited (its last line), its two existing sites are not
cat >"$WORK/nw/src/edited.cpp" <<'EOF'
#include <string_view>
std::size_t editedElsewhere( std::string_view key, std::size_t n )
{
    std::size_t total = key.substr( key.find( '#' ) + 1 ).size();
    while( n-- > 0 )
    {
        ++total;
    }
    return total + 1;
}
EOF
# §7: the enclosing function loses its guard; the local class's method is byte-for-byte the baseline's
cat >"$WORK/nw/src/local7.cpp" <<'EOF'
#include <string_view>
std::string_view viaLocal7( std::string_view v )
{
    struct Cut7
    {
        std::string_view v;
        std::string_view head() const
        {
            return v.substr( 0, v.find( '>' ) + 1 );
        }
    };
    return Cut7{ v }.head();
}
EOF

# §3f CR ROUND (#1057): positives the floor clearances must not hide — a bounded rfind guard whose needle holds the site's
# needle past offset 0, a decrement inside a loop macro's argument, a reference counter (a caller's alias may write it), the
# alternative token and_eq, a parenthesized write `( n ) =`, an address taken as &( n ), a guard that is a labeled statement's
# body under an outer if, a form-feed-indented #endif between, and an npos-stored binding carried through `|=` (npos | x is npos).
# One negative with its twin: a bounded rfind guard whose needle STARTS with the site's needle still clears it.
cat >"$WORK/nw/src/p_rbackab.cpp" <<'EOF'
#include <string>
std::size_t backAb( const std::string& s )
{
    if( s.rfind( "ab", 0 ) == std::string::npos )
    {
        return 0;
    }
    return s.rfind( 'b', 0 ) + 1;
}
EOF
cat >"$WORK/nw/src/n_rbackprefix.cpp" <<'EOF'
#include <string>
std::size_t backPrefix( const std::string& s )
{
    if( s.rfind( "ab", 0 ) == std::string::npos )
    {
        return 0;
    }
    return s.rfind( 'a', 0 ) + 1;
}
EOF
cat >"$WORK/nw/src/t_rbackprefix.cpp" <<'EOF'
#include <string>
std::size_t backPrefixT( const std::string& s )
{
    return s.rfind( 'a', 0 ) + 1;
}
EOF
cat >"$WORK/nw/src/p_fmacrocond.cpp" <<'EOF'
#include <cstddef>
#define LOOP( test ) while( test )
int fMacroCond( std::size_t n )
{
    int k = 0;
    if( !n )
        return 0;
    LOOP( n-- > 0 ) { ++k; }
    return k;
}
EOF
cat >"$WORK/nw/src/p_frefalias.cpp" <<'EOF'
bool fRefAlias( unsigned& n, unsigned& m )
{
    if( !n )
        return false;
    m = 0;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_fandeq.cpp" <<'EOF'
#include <cstddef>
bool fAndEq( std::size_t n )
{
    if( !n )
        return false;
    n and_eq 0u;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_fparenwrite.cpp" <<'EOF'
#include <cstddef>
bool fParenWrite( std::size_t n )
{
    if( !n )
        return false;
    ( n ) = 0;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_faddrparen.cpp" <<'EOF'
#include <cstddef>
bool fAddrParen( std::size_t n )
{
    std::size_t* p = &( n );
    if( !n )
        return false;
    *p = 0;
    return n-- > 0;
}
EOF
cat >"$WORK/nw/src/p_flabel.cpp" <<'EOF'
#include <cstddef>
bool fLabel( std::size_t n, bool c )
{
    if( c )
    skipped:
        if( !n )
            return false;
    return n-- > 0;
}
EOF
printf '#include <cstddef>\nbool fFormFeed( std::size_t n )\n{\n#if FLAG\n    if( n == 0 )\n    {\n        return false;\n    }\n\f#endif\n    return n-- > 0;\n}\n' >"$WORK/nw/src/p_fformfeed.cpp"
cat >"$WORK/nw/src/p_fstoredor.cpp" <<'EOF'
#include <string>
std::size_t fStoredOr( const std::string& s )
{
    auto p = s.find( ':' );
    p |= 1u;
    return p + 1;
}
EOF

nw_run nw --legend=compact
COMPACT_OUT="$QD_OUT"

# §0 PREMISE — the run saw sites at all
NWRAP="$( nw_rows | grep -c "defect=\"$WRAP\"" )"
NSTORED="$( nw_rows | grep -c "defect=\"$STORED\"" )"
NUWRAP="$( nw_rows | grep -c "defect=\"$UWRAP\"" )"
if [ "$NWRAP" -ge 24 ]; then ok "§0 the run printed $NWRAP $WRAP rows (want >= 24: 11 positives + 13 twins)"
else no "§0 the run printed $NWRAP $WRAP rows, want >= 24 — the scan judged (almost) nothing"; fi
if [ "$NSTORED" -ge 4 ]; then ok "§0 the run printed $NSTORED $STORED rows (want >= 4: 2 positives + 2 twins)"
else no "§0 the run printed $NSTORED $STORED rows, want >= 4"; fi
if [ "$NUWRAP" -ge 58 ]; then ok "§0 the run printed $NUWRAP $UWRAP rows (want >= 58: 44 positives + 13 twins + §6c's twin)"
else no "§0 the run printed $NUWRAP $UWRAP rows, want >= 58 — the scan judged (almost) nothing"; fi

# §1
nw_has "§1 #987's pre-fix line, verbatim, in a new function" "$WRAP" p_987
nw_has "§1 added to a function that existed at the baseline" "$WRAP" kept
nw_has "§1 + K, K != 1" "$WRAP" p_plusk
nw_has "§1 ->find" "$WRAP" p_arrow
nw_has "§1 the stored form" "$STORED" p_stored
nw_has "§1 a277afba1's pre-fix line (receiverTypeArgs)" "$WRAP" p_a277
nw_has "§1 911b11448's pre-fix line (whereNoteKey): the inner find" "$WRAP" p_911
nw_has "§1 911b11448's pre-fix line (whereNoteKey): targetEnd + 1" "$STORED" p_911
nw_has "§1U 05f62f5cf's pre-fix loop (writeSites)" "$UWRAP" p_05f
nw_has "§1U n-- == 0 on an unsigned parameter" "$UWRAP" p_ueq
nw_has "§1U unsigned long long, 0u" "$UWRAP" p_ull
nw_has "§1U added to a function that existed at the baseline" "$UWRAP" keptu
nw_has "§1U !n && n-- == 0: a test that lets only zero through is no guard" "$UWRAP" p_unot
nw_has "§3c floor 1: the counter reassigned between the zero guard and the decrement" "$UWRAP" p_ureassign
nw_has "§3c floor 1: the zero guard tests a different variable" "$UWRAP" p_uother
nw_has "§3c floor 1: the zero guard sits in a sibling block" "$UWRAP" p_usibling
nw_has "§3c floor 1: a zero guard before a loop condition (the loop decrements past zero again)" "$UWRAP" p_uloop
nw_has "§3c floor 1: the zero branch does not leave" "$UWRAP" p_unoleave
nw_has "§3c floor 2: the guard's start position (a) is not the site's (b)" "$WRAP" p_startpos
nw_has "§3c floor 3: the outer unsigned parameter stays in scope past a lambda with specifiers" "$UWRAP" p_ulouter
nw_has "§3d a braceless range-for body opened after the guard" "$UWRAP" p_rbfor
nw_has "§3d a braceless while body opened after the guard" "$UWRAP" p_rbwhile
nw_has "§3d a braceless do body opened after the guard" "$UWRAP" p_rbdo
nw_has "§3d a braceless while under the guard's else" "$UWRAP" p_relsewhile
nw_has "§3d a macro loop REPEAT( 4 ) with a braceless body (read as a loop)" "$UWRAP" p_rmacro
nw_has "§3d n >>= 1 between the guard and the decrement" "$UWRAP" p_rshift
nw_has "§3d n %= m between the guard and the decrement" "$UWRAP" p_rmod
nw_has "§3d n &= 0xF0 between the guard and the decrement" "$UWRAP" p_rand
nw_has "§3d the guard only inside an #ifdef arm" "$UWRAP" p_rifdefguard
nw_has "§3d the guard's leave only inside an #ifdef arm" "$UWRAP" p_rifdefbranch
nw_has "§3d &n stored in a pointer before the guard, written through after" "$UWRAP" p_rptr
nw_has "§3d a reference bound to n before the guard, written after" "$UWRAP" p_rref
nw_has "§3d a [&] lambda defined before the guard, called after" "$UWRAP" p_rlamref
nw_has "§3d a goto jumps past the guard" "$UWRAP" p_rgoto
nw_has "§3d a goto loops back to the decrement" "$UWRAP" p_rgotoback
nw_has "§3d a case label in a nested block of the switch that holds the guard (Duff)" "$UWRAP" p_rduff
nw_has "§3d a case label between the guard and the decrement" "$UWRAP" p_rcase
nw_has "§3d a lambda opened after the guard" "$UWRAP" p_rlamafter
nw_has "§3d a braced loop body opened after the guard" "$UWRAP" p_rbracedloop
nw_has "§3d a local class's method opened after the guard (its own n)" "$UWRAP" p_rlocal
nw_has "§3d &n taken between the guard and the decrement" "$UWRAP" p_raddr
nw_has "§3d a structured binding auto [ n, m ] between declares another n" "$UWRAP" p_rstructured
nw_has "§3e a macro loop after an if's )" "$UWRAP" p_smacroif
nw_has "§3e a macro loop after else" "$UWRAP" p_smacroelse
nw_has "§3e a macro loop whose body starts with ++" "$UWRAP" p_smacroinc
nw_has "§3e a macro loop whose body starts with (" "$UWRAP" p_smacroparen
nw_has "§3e a while body behind [[likely]] holding if / else" "$UWRAP" p_sattrbody
nw_has "§3e std::ref( n ) taken before the guard" "$UWRAP" p_sstdref
nw_has "§3e decltype( auto ) r = ( n ) before the guard" "$UWRAP" p_sdeclauto
nw_has "§3e auto& r = ( n ) before the guard" "$UWRAP" p_sautoparen
nw_has "§3e T& r = c ? n : m before the guard" "$UWRAP" p_sternref
nw_has "§3e std::addressof( n ) before the guard" "$UWRAP" p_saddressof
nw_has "§3e an init-capture r = std::ref( n ) before the guard" "$UWRAP" p_sinitcap
nw_has "§3d npos-wrap: find( ':', a ) does not clear rfind( ':', a )" "$WRAP" p_rfindrfind
nw_has "§3d npos-wrap: rfind( ':', a ) does not clear find( ':', a )" "$WRAP" p_rrfindfind
nw_has "§3d npos-wrap: find_first_of( s, a ) does not clear find_last_of( s, a )" "$WRAP" p_rfirstlast
nw_has "§3f npos-wrap: rfind( \"ab\", 0 ) does not clear rfind( 'b', 0 ) (its b may lie past 0)" "$WRAP" p_rbackab
nw_has "§3f a decrement inside a loop macro's argument LOOP( n-- > 0 )" "$UWRAP" p_fmacrocond
nw_has "§3f a reference counter written through a caller's alias" "$UWRAP" p_frefalias
nw_has "§3f n and_eq 0u between the guard and the decrement" "$UWRAP" p_fandeq
nw_has "§3f ( n ) = 0 between the guard and the decrement" "$UWRAP" p_fparenwrite
nw_has "§3f &( n ) stored in a pointer before the guard, written through after" "$UWRAP" p_faddrparen
nw_has "§3f the guard is a labeled statement's body under an outer if" "$UWRAP" p_flabel
nw_has "§3f a form-feed-indented #endif between the guard and the decrement" "$UWRAP" p_fformfeed
nw_has "§3f npos-stored: the find binding carried through p |= 1u" "$STORED" p_fstoredor
R05F="$( nw_row "$UWRAP" p_05f )"
if printf '%s' "$R05F" | grep -q 'p="src/p_05f.cpp:7"'; then ok "§1U the row names the site's line (p=src/p_05f.cpp:7)"
else no "§1U the row does not name the site's line: ${R05F:-<no row>}"; fi
R987="$( nw_row "$WRAP" p_987 )"
if printf '%s' "$R987" | grep -q 'p="src/p_987.cpp:4"'; then ok "§1 the row names the site's line (p=src/p_987.cpp:4)"
else no "§1 the row does not name the site's line: ${R987:-<no row>}"; fi
if [ -z "$( nw_row "$STORED" p_987 )" ]; then ok "§1 the inline site is not also an npos-stored row"
else no "§1 the inline site is reported twice: $( nw_row "$STORED" p_987 )"; fi

# §2 + §3
nw_pair n_ternary  t_ternary  "$WRAP"   "the ?: guard: == npos ? 0 : … + 1"
nw_pair n_if       t_if       "$WRAP"   "the enclosing if: != npos"
nw_pair n_return   t_return   "$WRAP"   "an early return on a wider needle: find( \"::\" ) == npos proves rfind( ':' )"
nw_pair n_starts   t_starts   "$WRAP"   "the starts_with short-circuit"
nw_pair n_ends     t_ends     "$WRAP"   "the ends_with ?: short-circuit"
nw_pair n_contains t_contains "$WRAP"   "the !contains early return"
nw_pair n_above    t_above    "$WRAP"   "the same value found and tested on the line above"
nw_pair n_lambda   t_lambda   "$WRAP"   "a guard in the lambda's enclosing function"
nw_pair n_clamp    t_clamp    "$WRAP"   "the std::min clamp: the + is not on the find"
nw_pair n_local    t_local    "$WRAP"   "a local class's method guarded in its enclosing function (the outermost span)"
nw_pair n_stested  t_stested  "$STORED" "the stored name tested against npos"
nw_pair n_sbound   t_sbound   "$STORED" "the stored name bounded by a comparison"
nw_pair n_usigned  t_usigned  "$UWRAP"  "a signed counter does not wrap"
nw_pair n_ucursor  t_ucursor  "$UWRAP"  "the 1-based cursor fix (c > 0; --c)"
nw_pair n_ushadow  t_ushadow  "$UWRAP"  "the nearest declaration (a lambda's int parameter) decides"
nw_pair n_pluszero t_pluszero "$WRAP"   "+ 0 adds nothing: npos + 0 is npos"
nw_pair n_rebind   t_rebind   "$WRAP"   "the npos test of p came before p was rebound to another find"
nw_pair n_bounds   t_bounds   "$WRAP"   "a guard with a start position proves the byte; a default-bounds guard does not clear find( ':', 1 )"
nw_pair n_uand     t_uand     "$UWRAP"  "n && keeps zero from the decrement"
nw_pair n_ublock   t_ublock   "$UWRAP"  "the unsigned declaration's block ended before the decrement"
nw_pair n_ufor     t_ufor     "$UWRAP"  "the for-init's unsigned counter is out of scope after its loop"
nw_pair n_uguard   t_uguard   "$UWRAP"  "an earlier if( n == 0 ) { return …; } leaves on zero"
nw_pair n_unot     t_unot     "$UWRAP"  "an earlier braceless if( !n ) continue; in the same loop body"
nw_pair n_uthrow   t_uthrow   "$UWRAP"  "an earlier if( 0 == n ) block that ends in throw"
nw_pair n_startpos t_startpos "$WRAP"   "the guard's start position is the site's, token for token"
nw_pair n_ulmut    t_ulmut    "$UWRAP"  "a mutable lambda's unsigned parameter is out of scope after its body"
nw_pair n_ulnoex   t_ulnoex   "$UWRAP"  "a noexcept( true ) [[nodiscard]] lambda's unsigned parameter is out of scope after its body"
nw_pair n_ulret    t_ulret    "$UWRAP"  "a lambda with a trailing -> T: its unsigned parameter is out of scope after its body"
nw_pair n_rloopshape t_rloopshape "$UWRAP" "while( busy() ) ; and do { … } while( … ); between the guard and the decrement run nothing again"
nw_pair n_rbackprefix t_rbackprefix "$WRAP" "rfind( \"ab\", 0 ) proves rfind( 'a', 0 ): the a starts the match, at or before 0"
if [ "$PAIRS" = 30 ]; then ok "§3 all 30 negatives silent beside a firing twin"
else no "§3 $PAIRS of 30 negatives silent beside a firing twin (zero means nothing was judged)"; fi

# §5 GATING
G987="$( nw_row "$WRAP" p_987 )"
if printf '%s' "$G987" | grep -q 'gating="1"' && printf '%s' "$G987" | grep -q 'origin="new-symbol"'; then
    ok "§5 the #987 row gates on NEW code (gating=\"1\", origin=\"new-symbol\")"
else
    no "§5 the #987 row does not gate as new code: ${G987:-<no row>}"
fi
GKEPT="$( nw_row "$WRAP" kept )"
if printf '%s' "$GKEPT" | grep -q 'gating="1"' && ! printf '%s' "$GKEPT" | grep -q 'origin='; then
    ok "§5 the row on an existing function gates (preexisting-worse)"
else
    no "§5 the row on an existing function does not gate as preexisting-worse: ${GKEPT:-<no row>}"
fi
GKEPTU="$( nw_row "$UWRAP" keptu )"
if printf '%s' "$GKEPTU" | grep -q 'gating="1"' && ! printf '%s' "$GKEPTU" | grep -q 'origin='; then
    ok "§5 the $UWRAP row on an existing function gates (preexisting-worse)"
else
    no "§5 the $UWRAP row on an existing function does not gate as preexisting-worse: ${GKEPTU:-<no row>}"
fi
G05F="$( nw_row "$UWRAP" p_05f )"
if printf '%s' "$G05F" | grep -q 'gating="1"' && printf '%s' "$G05F" | grep -q 'origin="new-symbol"'; then
    ok "§5 the 05f62f5cf row gates on NEW code (gating=\"1\", origin=\"new-symbol\")"
else
    no "§5 the 05f62f5cf row does not gate as new code: ${G05F:-<no row>}"
fi
for fac in "$WRAP" "$UWRAP"; do
    NF="$( nw_rows | grep "defect=\"$fac\"" | grep -vc ' p="src/local7.cpp:' )"
    NOGATE="$( nw_rows | grep "defect=\"$fac\"" | grep -v ' p="src/local7.cpp:' | grep -vc 'gating="1"' )"
    if [ "$NOGATE" = 0 ] && [ "$NF" -ge 1 ]; then ok "§5 every $fac row in a changed function gates ($NF rows)"
    else no "§5 $NOGATE of $NF $fac rows in changed functions do not gate: $( nw_rows | grep "defect=\"$fac\"" | grep -v 'gating="1"' | head -2 )"; fi
done
SGATE="$( nw_rows | grep "defect=\"$STORED\"" | grep -c 'gating=' )"
SMINOR="$( nw_rows | grep "defect=\"$STORED\"" | grep -c 'sev="minor"' )"
if [ "$SGATE" = 0 ] && [ "$SMINOR" = "$NSTORED" ] && [ "$NSTORED" -ge 1 ]; then ok "§5 every $STORED row is sev=\"minor\" and none carries gating= ($NSTORED rows)"
else no "§5 $STORED: $SGATE rows carry gating=, $SMINOR of $NSTORED are sev=\"minor\""; fi
HG="$( printf '%s' "$QD_OUT" | grep -o '<quality-delta [^>]*' | grep -o ' gating="[0-9]*"' | grep -o '[0-9]*' )"
ALLG="$( printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<r ' | grep -c 'gating="1"' )"
if [ -n "$HG" ] && [ "$HG" = "$ALLG" ] && [ "$HG" -ge $(( NWRAP + NUWRAP - 1 )) ] && [ "$QD_RC" = 2 ]; then ok "§5 header gating=$HG counts every gating row and the run exits 2"
else no "§5 header gating=${HG:-<none>}, $ALLG gating rows, $NWRAP $WRAP + $NUWRAP $UWRAP rows, exit $QD_RC (want equal counts and exit 2)"; fi

# §6 MOVED/UNTOUCHED — the baseline's own sites in old.cpp and edited.cpp are not new
if [ "$QD_OK" = 1 ] && [ "$NWRAP" -ge 1 ] && [ "$NUWRAP" -ge 1 ]; then
    if [ -z "$( nw_any old )" ]; then ok "§6 the baseline's untouched sites in src/old.cpp print no row (its file changed elsewhere)"
    else no "§6 an untouched baseline site was reported: $( nw_any old )"; fi
    if [ -z "$( nw_any edited )" ]; then ok "§6b the existing sites of a function edited elsewhere print no row (src/edited.cpp)"
    else no "§6b an existing site in an edited function was reported: $( nw_any edited )"; fi
    # §6c: the identity leaves the initializer out, and counts: the edit alone is no row, a second decrement alike is one
    R6C="$( nw_row "$UWRAP" initedit2 )"
    if [ -z "$R6C" ]; then no "§6c the twin (src/initedit2.cpp gained a second decrement) printed no $UWRAP row, so the absence below proves nothing"
    elif ! printf '%s' "$R6C" | grep -q 'was="1" now="2"' || ! printf '%s' "$R6C" | grep -q 'gating="1"'; then no "§6c the twin's row does not count 1 -> 2 and gate: $R6C"
    elif [ -n "$( nw_any initedit )" ]; then no "§6c an edit to the declaration's initializer made the untouched decrement new: $( nw_any initedit )"
    else ok "§6c an initializer edit leaves the decrement the baseline's site (no row); a second decrement alike counts 1 -> 2 and gates"; fi
else
    no "§6 the run saw no $WRAP or no $UWRAP row, so the absence in src/old.cpp proves nothing"
fi

# §7 UNTOUCHED FUNCTION — the site reads as new (its guard went), but its own function did not change: sev="minor", no gating
R7="$( nw_row "$WRAP" local7 )"
if [ -z "$R7" ]; then
    no "§7 the guard deleted in viaLocal7 left no $WRAP row in src/local7.cpp, so the minor reading is unjudged"
elif printf '%s' "$R7" | grep -q 'sev="minor"' && ! printf '%s' "$R7" | grep -q 'gating='; then
    ok "§7 a site in a function whose body did not change prints sev=\"minor\" and never gates"
else
    no "§7 the site in the untouched local method gates or is major: $R7"
fi

# §8 (CR 4882511125) — the range form with --quality-kinds=defect-shape judges a changed function as changed: the base snapshot
# of that one kind records the body hashes too, so kept.cpp's new site in an EXISTING, edited function gates, while §7's site
# in a function whose own body did not change stays sev="minor" (the two readings are told apart, not both minor)
rm -rf "$WORK/nwr" && cp -R "$WORK/nw" "$WORK/nwr" && ( cd "$WORK/nwr" && git add -A >/dev/null 2>&1 && git commit -qm change >/dev/null 2>&1 ) \
    || no "§8: the range copy could not be committed"
nw_run nwr --legend=compact --quality-delta=HEAD~1..HEAD --quality-kinds=defect-shape
R8="$( nw_row "$WRAP" kept )"
R8M="$( nw_row "$WRAP" local7 )"
if [ -z "$R8" ] || [ -z "$R8M" ]; then no "§8 the kinds-scoped range run lost a row (kept: ${R8:-<none>}; local7: ${R8M:-<none>})"
elif printf '%s' "$R8" | grep -q 'gating="1"' && printf '%s' "$R8M" | grep -q 'sev="minor"'; then ok "§8 --quality-kinds=defect-shape, range form: the edited function's row gates, the untouched one's is minor"
else no "§8 --quality-kinds=defect-shape, range form: kept=$R8 local7=$R8M (want gating=\"1\" and sev=\"minor\")"; fi

# §5b a corpus whose only shape is npos-stored exits 0
mkdir -p "$WORK/st/src" && ( cd "$WORK/st" && git init -q && git config user.email t@t && git config user.name t ) \
    || no "§5b: fixture repo could not be created"
printf 'int seed( int a )\n{\n    return a;\n}\n' >"$WORK/st/src/seed.cpp"
( cd "$WORK/st" && git add -A >/dev/null 2>&1 && git commit -qm base >/dev/null 2>&1 ) || no "§5b: baseline commit failed"
cp "$WORK/nw/src/p_stored.cpp" "$WORK/st/src/p_stored.cpp"
nw_run st --legend=compact
if [ "$QD_OK" = 1 ] && [ -n "$( nw_row "$STORED" p_stored )" ]; then
    if [ "$QD_RC" = 0 ]; then ok "§5b exit 0: a report-only npos-stored row is the whole report"
    else no "§5b the only finding is npos-stored but the run exited $QD_RC"; fi
else
    no "§5b the npos-stored-only corpus printed no $STORED row (rc=$QD_RC), so its exit proves nothing"
fi

# §4 ENUMERATIONS — --help (both lists), the compact legend, the full legend's readings, --ack-only
for name in "$WRAP" "$STORED" "$UWRAP"; do
    for hflag in --quality-delta --ack-only; do
        HN="$( "$BIN" "--help=$hflag" 2>/dev/null | grep -c -- "$name" )"
        if [ "${HN:-0}" -ge 1 ]; then ok "§4 --help=$hflag names $name"
        else no "§4 --help=$hflag does not name $name — its shape list and the scanner's facets have drifted apart"; fi
    done
    LEGROW="$( printf '%s' "$COMPACT_OUT" | tr '>' '\n' | grep 'defect=: a defect-shape' | head -1 )"
    if [ -n "$LEGROW" ] && printf '%s' "$LEGROW" | grep -q -- "$name"; then ok "§4 the compact legend's defect= row names $name"
    else no "§4 the compact legend's defect= row does not name $name: ${LEGROW:-<no defect= row>}"; fi
done
FULL="$( cd "$WORK/nw" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"
# §4 the full legend holding all three readings is well-formed XML: it is emitted inside the answer's <!-- --> comment, where
# a double hyphen is not allowed (CR 4882511135 on #1030: the unsigned-wrap reading spelled `n--`)
if ! command -v xmllint >/dev/null 2>&1; then echo "  SKIP  §4 xml well-formedness of the full legend (xmllint not installed)"
elif printf '%s' "$FULL" | grep -q "$UWRAP: " && printf '%s' "$FULL" | xmllint --noout - 2>/dev/null; then ok "§4 the full-legend answer with all three readings is well-formed XML"
else no "§4 the full-legend answer is not well-formed XML: $( printf '%s' "$FULL" | xmllint --noout - 2>&1 | head -2 )"; fi
for reading in "$WRAP: " "$STORED: " "$UWRAP: "; do
    if printf '%s' "$FULL" | grep -q -- "$reading"; then ok "§4 the full legend carries the '$reading' reading"
    else no "§4 the full legend of a run that holds the row has no '$reading' reading"; fi
done
for name in "$WRAP" "$STORED" "$UWRAP"; do
    rm -rf "$WORK/ack" && cp -R "$WORK/nw" "$WORK/ack" || no "§4 ack copy failed"
    ACKOUT="$( cd "$WORK/ack" && "$BIN" . --quality-delta --no-cache --quality-ack="nposwrapcheck §4" --ack-only="$name" 2>&1 )"
    ACKRC=$?
    if [ "$ACKRC" = 1 ]; then
        no "§4 --ack-only=$name was refused (exit 1): $( printf '%s' "$ACKOUT" | tail -2 )"
        continue
    fi
    QD_OUT="$( cd "$WORK/ack" && "$BIN" . --quality-delta --no-cache --legend=compact 2>/dev/null )"
    LEFT="$( nw_rows | grep -c "defect=\"$name\"" )"
    OTHER="$( nw_rows | grep -e "defect=\"$WRAP\"" -e "defect=\"$STORED\"" -e "defect=\"$UWRAP\"" | grep -vc "defect=\"$name\"" )"
    if [ "$LEFT" = 0 ] && [ "$OTHER" -ge 1 ]; then ok "§4 --ack-only=$name acks that shape alone (0 left, the other facets' $OTHER rows stay)"
    else no "§4 --ack-only=$name left $LEFT of its rows and $OTHER of the other facet's (want 0 and >= 1)"; fi
done

if [ "$fail" = 0 ]; then echo "ALL PASS"; else echo "FAILURES ABOVE"; fi
exit "$fail"
