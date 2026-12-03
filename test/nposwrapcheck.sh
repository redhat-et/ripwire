#!/usr/bin/env bash
# nposwrapcheck.sh — gate for the --quality-delta defect-shape facets npos-wrap (GATES on any origin) and npos-stored
# (report-only): C++ string arithmetic on a find result that can be npos.
#
# THE DEFECT. std::string / std::string_view find, rfind and find_*_of return npos on a miss, and npos + 1 wraps to 0.
# The arithmetic is defined for an unsigned type, so a Release build silently reads a miss as "from the start", but
# -fsanitize=integer (CLAUDE.md G1) traps it. #987 (6c84098e1) read a base name as `rel.substr( rel.rfind( '/' ) + 1 )`
# in a NEW function; every sanitizer run over a root-level file aborted (fixed in ec123a404 with an explicit npos branch).
# §1 copies that pre-fix line VERBATIM, inside a new function, and requires it to GATE.
#
#   npos-wrap    `x.find…( … ) + K` inline, with no npos test of that value earlier in the function. GATES on any origin,
#                like format-arity: there is no reading under which an untested inline npos + K handles the miss.
#   npos-stored  `p = x.find…( … ); … p + K` with no comparison of p earlier in the function. REPORT-ONLY: the scan
#                cannot prove that a test it does see dominates the use.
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
#   §4 ENUMERATIONS — the two facet names in --help (the defect-shape list and the --ack-only list) and in the compact
#                   legend's defect= row; --ack-only=NAME selects each; the full legend carries each facet's reading.
#   §5 GATING     — npos-wrap rows carry gating="1" whatever their origin and are counted in the header's gating=;
#                   npos-stored rows carry sev="minor" and no gating=; a corpus whose only shape is npos-stored exits 0.
#   §6 MOVED      — an untouched site is not new: a corpus whose baseline already holds the shape, edited elsewhere,
#                   prints no row (qd reports only what got worse).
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
command -v git >/dev/null 2>&1 || { echo "  SKIP  nposwrapcheck (git not available)"; exit 0; }

WRAP=npos-wrap        # §4: the ONE spelling of each facet every arm below reads
STORED=npos-stored

WORK="$( mktemp -d )" || { echo "  FAIL  nposwrapcheck: mktemp -d failed"; exit 1; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "  FAIL  nposwrapcheck: no temp dir"; exit 1; }
trap 'rm -rf "$WORK"' EXIT
echo "nposwrapcheck: BIN=$BIN  facets=$WRAP,$STORED  (temp corpora)"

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
nw_any(){  nw_rows | grep -e "defect=\"$WRAP\"" -e "defect=\"$STORED\"" | grep " p=\"src/$1.cpp:"; }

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
int unrelated( int a )
{
    return a + 1;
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
# §6: old.cpp's baseline site is untouched; only its OTHER function changes
cat >"$WORK/nw/src/old.cpp" <<'EOF'
#include <string_view>
std::string_view afterHash( std::string_view key )
{
    return key.substr( key.find( '#' ) + 1 );
}
int unrelated( int a )
{
    return a + 2;
}
EOF

nw_run nw --legend=compact
COMPACT_OUT="$QD_OUT"

# §0 PREMISE — the run saw sites at all
NWRAP="$( nw_rows | grep -c "defect=\"$WRAP\"" )"
NSTORED="$( nw_rows | grep -c "defect=\"$STORED\"" )"
if [ "$NWRAP" -ge 14 ]; then ok "§0 the run printed $NWRAP $WRAP rows (want >= 14: 5 positives + 9 twins)"
else no "§0 the run printed $NWRAP $WRAP rows, want >= 14 — the scan judged (almost) nothing"; fi
if [ "$NSTORED" -ge 3 ]; then ok "§0 the run printed $NSTORED $STORED rows (want >= 3: 1 positive + 2 twins)"
else no "§0 the run printed $NSTORED $STORED rows, want >= 3"; fi

# §1
nw_has "§1 #987's pre-fix line, verbatim, in a new function" "$WRAP" p_987
nw_has "§1 added to a function that existed at the baseline" "$WRAP" kept
nw_has "§1 + K, K != 1" "$WRAP" p_plusk
nw_has "§1 ->find" "$WRAP" p_arrow
nw_has "§1 the stored form" "$STORED" p_stored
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
if [ "$PAIRS" = 12 ]; then ok "§3 all 12 negatives silent beside a firing twin"
else no "§3 $PAIRS of 12 negatives silent beside a firing twin (zero means nothing was judged)"; fi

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
NOGATE="$( nw_rows | grep "defect=\"$WRAP\"" | grep -vc 'gating="1"' )"
if [ "$NOGATE" = 0 ]; then ok "§5 every $WRAP row gates ($NWRAP of $NWRAP)"
else no "§5 $NOGATE $WRAP rows do not gate: $( nw_rows | grep "defect=\"$WRAP\"" | grep -v 'gating="1"' | head -2 )"; fi
SGATE="$( nw_rows | grep "defect=\"$STORED\"" | grep -c 'gating=' )"
SMINOR="$( nw_rows | grep "defect=\"$STORED\"" | grep -c 'sev="minor"' )"
if [ "$SGATE" = 0 ] && [ "$SMINOR" = "$NSTORED" ] && [ "$NSTORED" -ge 1 ]; then ok "§5 every $STORED row is sev=\"minor\" and none carries gating= ($NSTORED rows)"
else no "§5 $STORED: $SGATE rows carry gating=, $SMINOR of $NSTORED are sev=\"minor\""; fi
HG="$( printf '%s' "$QD_OUT" | grep -o '<quality-delta [^>]*' | grep -o ' gating="[0-9]*"' | grep -o '[0-9]*' )"
ALLG="$( printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<r ' | grep -c 'gating="1"' )"
if [ -n "$HG" ] && [ "$HG" = "$ALLG" ] && [ "$HG" -ge "$NWRAP" ] && [ "$QD_RC" = 2 ]; then ok "§5 header gating=$HG counts every gating row and the run exits 2"
else no "§5 header gating=${HG:-<none>}, $ALLG gating rows, $NWRAP $WRAP rows, exit $QD_RC (want equal counts and exit 2)"; fi

# §6 MOVED/UNTOUCHED — the baseline's own site in old.cpp is not new
if [ "$QD_OK" = 1 ] && [ "$NWRAP" -ge 1 ]; then
    if [ -z "$( nw_any old )" ]; then ok "§6 the baseline's untouched site in src/old.cpp prints no row (its file changed elsewhere)"
    else no "§6 an untouched baseline site was reported: $( nw_any old )"; fi
fi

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
for name in "$WRAP" "$STORED"; do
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
for reading in "$WRAP: " "$STORED: "; do
    if printf '%s' "$FULL" | grep -q -- "$reading"; then ok "§4 the full legend carries the '$reading' reading"
    else no "§4 the full legend of a run that holds the row has no '$reading' reading"; fi
done
for name in "$WRAP" "$STORED"; do
    rm -rf "$WORK/ack" && cp -R "$WORK/nw" "$WORK/ack" || no "§4 ack copy failed"
    ACKOUT="$( cd "$WORK/ack" && "$BIN" . --quality-delta --no-cache --quality-ack="nposwrapcheck §4" --ack-only="$name" 2>&1 )"
    ACKRC=$?
    if [ "$ACKRC" = 1 ]; then
        no "§4 --ack-only=$name was refused (exit 1): $( printf '%s' "$ACKOUT" | tail -2 )"
        continue
    fi
    QD_OUT="$( cd "$WORK/ack" && "$BIN" . --quality-delta --no-cache --legend=compact 2>/dev/null )"
    LEFT="$( nw_rows | grep -c "defect=\"$name\"" )"
    OTHER="$( if [ "$name" = "$WRAP" ]; then nw_rows | grep -c "defect=\"$STORED\""; else nw_rows | grep -c "defect=\"$WRAP\""; fi )"
    if [ "$LEFT" = 0 ] && [ "$OTHER" -ge 1 ]; then ok "§4 --ack-only=$name acks that shape alone (0 left, the other facet's $OTHER rows stay)"
    else no "§4 --ack-only=$name left $LEFT of its rows and $OTHER of the other facet's (want 0 and >= 1)"; fi
done

if [ "$fail" = 0 ]; then echo "ALL PASS"; else echo "FAILURES ABOVE"; fi
exit "$fail"
