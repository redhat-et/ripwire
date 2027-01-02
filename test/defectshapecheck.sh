#!/usr/bin/env bash
# defectshapecheck.sh — gate for the twelfth --quality-delta kind, defect-shape: four shapes of a REAL defect
# that review keeps finding by hand and that a deterministic syntactic check finds at write time. Each row is
# <r kind="defect-shape" ... defect="FACET" ...>, one kind with four facets so the kind list grows once and
# --ack-only=FACET selects one shape:
#   format-arity   — a literal std::format-family / rw::emitTo / rw::formatTo / fmt:: format string, or a Python
#                    "literal".format(...), whose replacement fields do not match its arguments. GATES (a dropped
#                    argument is a defect, not debt — so it gates whatever the origin; see §1 freshbad).
#                    std::format_string rejects too FEW arguments at compile time and accepts too MANY silently;
#                    Python raises on too few at run time and ignores too many.
#   utf8-cut       — C++: a byte cap on display text (a cut plus an appended ellipsis) with no UTF-8 boundary
#                    back-off, or an ellipsis appended at a byte cap reached by pushing bytes. REPORT-ONLY.
#   dedup-first    — C++: std::unique / std::ranges::unique with a predicate over a type that carries a
#                    severity-like field, where neither the predicate nor the sort before it reads that field,
#                    so the FIRST row of a run survives, not the most severe. REPORT-ONLY.
#   vacuous-assert — Bash, test-script paths only: an assertion that PASSES on an empty text (an absence grep,
#                    [ -z ], a cmp/diff/= parity of two texts) read off a run whose failure is never checked —
#                    through a capture, a pipe without pipefail, a file it redirected into or a wrapper whose
#                    status is dropped — so a crash reads as PASS; and three status shapes: a FAIL reporter
#                    called inside $( ) (its flag dies with the subshell), an rc=$? no test reads, and a
#                    `| head || fallback` (the || reads head's status). REPORT-ONLY.
#   status-unread  — Bash, test-script paths only (§4h, §4h2): a capture x=$( cmd ) of a command under test whose exit status nothing
#                    reads, then an arm that fails on the empty text (a grep -q, a [ "$x" = LITERAL ], a case with a *) fail
#                    arm), so a run that printed the expected line and crashed still passes. Also the file form (§4h2):
#                    cmd >"$out" then grep -q X "$out" / cmp "$out" GOLDEN. REPORT-ONLY.
# Like every kind, a row fires only on what THIS change introduced, never on pre-existing debt: a site is new
# when its normalized text occurs more often than among the baseline's sites of that facet (repo-wide), so an untouched,
# MOVED or RENAMED mismatch gives no row and a swap (one fixed, one added in the same function) still does.
# was/now count the anchor's offending sites. Each facet has near-miss negatives the new code could plausibly
# mis-handle.
#
# format-arity is the ONE exception to "new-symbol rows never gate": new-symbol rows never gate, except
# defect-shape format-arity (§1 freshbad, §5 legend/help/MCP/skill/docs arms). Every surface that applies the
# exit predicate (XML gating=, --json and MCP "gating", --ack-only=gating) must agree on it (§1 ackgating, §5).
#
# Stated floors (no row is not a verdict on these): Python %-formatting and f-strings; a format held in a
# named constant, a macro, a pack expansion or a runtime/vformat wrapper; an argument that may be a macro (this file's
# #defines, a FUNCTION-LIKE macro the tree defines, an ALL_CAPS name called — an object-like macro defined only in another
# file is not seen), a call with a directive inside it or under a literal #if 0 (#if false / #if (0) / #if 0 && … / the
# #else of #if 1 read as live), an escape that spells a brace (§1d); an unqualified format()/print();
# the std::print ostream overload; a dedup whose sort reads severity in the MILD-first direction, or whose
# predicate/comparator is a named function (skipped, never guessed); a utf8 cut with no ellipsis; a
# vacuous-assert comparison of COUNTS (a failed run counts 0 rows), a text read off stderr, or a sentinel a helper
# prints on failure (§4b). And the
# utf8/dedup fixtures cannot see an exit-only bug on their own (their clone near-misses gate duplication) —
# §4 vac and §5 both carry the exit judgment for the report-only facets.
#
# Every absence assertion in this gate is read off a delta run that SUCCEEDED (rc 0 or 2 and a
# <quality-delta root) — the very shape §4 detects. Operates in temp dirs; the repo is never touched.
#
# Usage:  bash test/defectshapecheck.sh "$PWD/build/ripwire"
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # absolutize BEFORE we cd away
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" defectshapecheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "  SKIP  defectshapecheck (git not available)"; exit 0; }

WORK="$( mktemp -d )" || { echo "  FAIL  defectshapecheck: mktemp -d failed"; exit 1; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "  FAIL  defectshapecheck: no temp dir"; exit 1; }
trap 'rm -rf "$WORK"' EXIT
echo "defectshapecheck: BIN=$BIN  (temp corpora)"

# ── harness ─────────────────────────────────────────────────────────────────────────────────────────────
fx_init(){   # NAME → a fresh git repo at $WORK/NAME
    local d="$WORK/$1"
    mkdir -p "$d" && ( cd "$d" && git init -q && git config user.email t@t && git config user.name t ) \
        || { no "$1: fixture repo could not be created"; return 1; }
}
fx_commit(){ ( cd "$WORK/$1" && git add -A >/dev/null 2>&1 && git commit -qm base >/dev/null 2>&1 ) || no "$1: baseline commit failed"; }
QD_OUT=""; QD_RC=99; QD_OK=0
fx_run(){    # NAME [extra args] → QD_OUT, QD_RC, QD_OK (1 only when the run succeeded and produced its root)
    local d="$WORK/$1"; shift
    QD_OUT="$( cd "$d" && "$BIN" . --quality-delta --no-cache "$@" 2>/dev/null )"
    QD_RC=$?
    QD_OK=0
    if { [ "$QD_RC" = 0 ] || [ "$QD_RC" = 2 ]; } && printf '%s' "$QD_OUT" | grep -q '<quality-delta '; then
        QD_OK=1
    else
        no "$( basename "$d" ): the delta run failed (rc=$QD_RC) — no assertion below reads an absence off it"
    fi
}
fx_run_ref(){  # NAME RANGE [extra args] → the same as fx_run, in ref-pair mode (--quality-delta=A..B)
    local d="$WORK/$1" range="$2"; shift 2
    QD_OUT="$( cd "$d" && "$BIN" . --quality-delta="$range" --no-cache "$@" 2>/dev/null )"
    QD_RC=$?
    QD_OK=0
    if { [ "$QD_RC" = 0 ] || [ "$QD_RC" = 2 ]; } && printf '%s' "$QD_OUT" | grep -q '<quality-delta '; then
        QD_OK=1
    else
        no "$( basename "$d" ) $range: the delta run failed (rc=$QD_RC) — no assertion below reads an absence off it"
    fi
}
fx_copy(){   # SRC DST → a fresh copy of a fixture (its working-tree edit included), so an ack run cannot leak into later arms
    rm -rf "$WORK/$2" && cp -R "$WORK/$1" "$WORK/$2" || no "$2: fixture copy failed"
}
ds_rows(){ printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<r kind="defect-shape" '; }                       # every defect-shape row
ds_row(){  ds_rows | grep "defect=\"$1\"" | grep " sym=\"$2\""; }                                           # FACET SYM
ds_row_p(){ ds_rows | grep "defect=\"$1\"" | grep " p=\"$2:"; }                                             # FACET PATH (a file-anchored row)
# DS_NONE_SKIP="FACET [FACET...]" (set by a section, empty by default): the "any facet" absences below leave those facets'
# rows out. The vacuous-assert sections name two. zero-evidence: their negatives read the run's status, and a twinless
# absence on a checked run is a zero-evidence row by design (§4e judges that facet with its own arms). borrowed-verdict:
# those fixtures report through `… && ok "…" || no "…"` on one line, which is that facet's whole shape, so its row there is
# a sibling doing its job (test/borrowedverdictcheck.sh judges it with its own arms, positives and mutation twins).
# status-unread: those fixtures capture a run, read nothing of its status on purpose (that IS vacuous-assert's premise) and
# often judge a presence arm beside the absence arm, so its row there is a sibling doing its job (§4h judges it with its own
# arms: positives, twin-checked negatives, the fix and the ack).
DS_NONE_SKIP=""
ds_skip(){
    if [ -z "$DS_NONE_SKIP" ]; then cat; return; fi
    local pats=() f
    for f in $DS_NONE_SKIP; do pats+=( -e "defect=\"$f\"" ); done
    grep -v "${pats[@]}"
}
ds_any_sym(){ ds_rows | grep " sym=\"$1\"" | ds_skip; }
ds_any_p(){ ds_rows | grep " p=\"$1:" | ds_skip; }
ds_judge(){  # LABEL ROW WANT
    local label="$1" row="$2"
    case "$3" in
        gating)     printf '%s' "$row" | grep -q 'gating="1"' && ! printf '%s' "$row" | grep -q 'sev="minor"' \
                        && ! printf '%s' "$row" | grep -q 'origin="new-symbol"' \
                        && ok "$label: gating (preexisting)" || no "$label: should gate as preexisting-worse: $row" ;;
        gating-new) printf '%s' "$row" | grep -q 'gating="1"' && printf '%s' "$row" | grep -q 'origin="new-symbol"' \
                        && ok "$label: origin=new-symbol AND gating (a defect, not debt)" || no "$label: a new-symbol format-arity row should still gate: $row" ;;
        minor)      printf '%s' "$row" | grep -q 'sev="minor"' && ! printf '%s' "$row" | grep -q 'gating=' \
                        && ! printf '%s' "$row" | grep -q 'origin="new-symbol"' \
                        && ok "$label: sev=minor (report-only)" || no "$label: should be report-only sev=minor: $row" ;;
        new-symbol) printf '%s' "$row" | grep -q 'origin="new-symbol"' && ! printf '%s' "$row" | grep -q 'gating=' \
                        && ok "$label: origin=new-symbol, never gating" || no "$label: should be new-symbol and non-gating: $row" ;;
        *)          no "$label: harness: unknown WANT '$3'" ;;
    esac
}
ds_has(){    # LABEL FACET SYM WANT
    local row; row="$( ds_row "$2" "$3" )"
    if [ -z "$row" ]; then no "$1: no defect=\"$2\" row on $3"; ds_rows | head -20; return; fi
    [ "$( printf '%s\n' "$row" | wc -l | tr -d ' ' )" = 1 ] || { no "$1: more than one defect=\"$2\" row on $3: $row"; return; }
    ds_judge "$1: defect=\"$2\" on $3" "$row" "$4"
}
ds_has_p(){  # LABEL FACET PATH WANT
    local row; row="$( ds_row_p "$2" "$3" )"
    if [ -z "$row" ]; then no "$1: no defect=\"$2\" row anchored in $3"; ds_rows | head -20; return; fi
    [ "$( printf '%s\n' "$row" | wc -l | tr -d ' ' )" = 1 ] || { no "$1: more than one defect=\"$2\" row in $3: $row"; return; }
    ds_judge "$1: defect=\"$2\" in $3" "$row" "$4"
}
ds_none(){   # LABEL SYM WHY — no defect-shape row of ANY facet on SYM
    [ "$QD_OK" = 1 ] || { no "$1: cannot read an absence on $2 off a failed run"; return; }
    local row; row="$( ds_any_sym "$2" )"
    if [ -z "$row" ]; then ok "$1: no defect-shape row on $2 ($3)"; else no "$1: false positive on $2 ($3): $row"; fi
}
ds_none_p(){ # LABEL PATH WHY — no defect-shape row anchored in PATH
    [ "$QD_OK" = 1 ] || { no "$1: cannot read an absence in $2 off a failed run"; return; }
    local row; row="$( ds_any_p "$2" )"
    if [ -z "$row" ]; then ok "$1: no defect-shape row in $2 ($3)"; else no "$1: false positive in $2 ($3): $row"; fi
}
ds_wasnow(){ # LABEL FACET SYM WAS NOW — the count is distinct offending sites, not a double count
    local row; row="$( ds_row "$2" "$3" )"
    printf '%s' "$row" | grep -q "was=\"$4\"" && printf '%s' "$row" | grep -q "now=\"$5\"" \
        && ok "$1: $3 counts was=$4 now=$5" || no "$1: $3 should count was=$4 now=$5: ${row:-<no row>}"
}
hdr_attr(){ printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<quality-delta ' | head -1 | grep -o " $1=\"[0-9]*\"" | grep -o '[0-9][0-9]*'; }
gating_split(){  # LABEL MIN_FORMAT_ARITY_GATING — who gates. The near-miss functions are clones of each other on purpose, so the
                 # duplication kind gates in these fixtures too; the exit is judged by attribution, not by a bare 0/2:
                 # header gating= equals the gating rows, no REPORT-ONLY facet carries gating=, format-arity carries >= MIN,
                 # and the exit is 2 exactly when some row gates.
    [ "$QD_OK" = 1 ] || { no "$1: cannot judge gating off a failed run"; return; }
    local hg all fa other
    hg="$( hdr_attr gating )"
    case "$hg" in ''|*[!0-9]*) no "$1: header gating= is missing or not numeric ('$hg')"; return ;; esac
    all="$( printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<r ' | grep -c 'gating="1"' )"
    fa="$( ds_rows | grep 'defect="format-arity"' | grep -c 'gating="1"' )"
    other="$( ds_rows | grep 'gating=' | grep -vc 'defect="format-arity"' )"
    if [ "$hg" = "$all" ]; then ok "$1: header gating=$hg counts every gating row"; else no "$1: header gating=$hg but $all rows carry gating=\"1\""; fi
    [ "$other" = 0 ] && ok "$1: no report-only facet (utf8-cut, dedup-first, vacuous-assert) carries gating=" \
        || no "$1: $other report-only defect-shape rows carry gating=: $( ds_rows | grep 'gating=' | grep -v 'defect="format-arity"' | head -3 )"
    if [ "$fa" -ge "$2" ]; then ok "$1: $fa format-arity rows gate (want >= $2)"; else no "$1: $fa format-arity rows gate, want >= $2"; fi
    if [ "$all" -gt 0 ]; then
        if [ "$QD_RC" = 2 ]; then ok "$1: exit 2 with $all gating rows"; else no "$1: $all gating rows but exit $QD_RC"; fi
    else
        if [ "$QD_RC" = 0 ]; then ok "$1: exit 0 with no gating row"; else no "$1: no gating row but exit $QD_RC"; fi
    fi
}

# ── 1) FORMAT-ARITY, C++ ────────────────────────────────────────────────────────────────────────────────
#   Every function exists at the baseline with a CORRECT call. The edit turns some into a mismatch (the
#   positives) and the rest into correct-but-tricky spellings the counter must get right (the near-misses):
#   {{ }} escapes, format specs, positional {0}, nested dynamic width {:>{}} (it consumes an argument), a
#   non-literal or macro format (skipped, never guessed), a "{}" inside an ARGUMENT, a raw string, a wide
#   literal, a member function that happens to be called format, a commented-out call, a char argument '{'.
fx_init fmt_cpp
mkdir -p "$WORK/fmt_cpp/src"
FMT_HDR='#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <format>
#include <iostream>
#include <iterator>
#include <locale>
#include <print>
#include <string>
#include <utility>
#include <fmt/format.h>

namespace rw
{
template<class... A> void emitTo( std::FILE* stream, std::format_string<A...> f, A&&... a );
template<class... A> std::size_t formatTo( char* buf, std::size_t cap, std::format_string<A...> f, A&&... a );
template<class S> void emitRaw( std::FILE* stream, const S& text );
}

#define FMT_PAIR "{} {}"
#define PAIR a, b
constexpr const char* kFmt = "{} and {}";
std::string format( const char* f, int a );

struct Log
{
    std::string format( const char* f, int a ) const;
};
'
{ printf '%s' "$FMT_HDR"; cat <<'EOF'
std::string extra( int a, int b ) { return std::format( "a={} b={}", a, b ); }
std::string fewer( int a, int b ) { return std::format( "a={} b={}", a, b ); }
void concat( int a, int b )
{
    rw::emitTo( stdout, "<legend a=\"{}\" "
                        "b=\"{}\"/>\n",
                a, b );
}
std::size_t formatto( int a, int b ) { char buf[64]; return rw::formatTo( buf, sizeof( buf ), "<x a=\"{}\" b=\"{}\"/>", a, b ); }
std::string formattostd( int a, int b ) { std::string out; std::format_to( std::back_inserter( out ), "{}-{}", a, b ); return out; }
std::string positional( int a, int b ) { return std::format( "{0} {1}", a, b ); }
std::string dynwidthbad( const std::string& s, int w ) { return std::format( "{:>{}}", s, w ); }
void printstream( int a, int b ) { std::print( stderr, "{} {}\n", a, b ); }
std::string fmtns( int a, int b ) { return fmt::format( "{} {}", a, b ); }
std::string escaped( int a ) { return std::format( "{}", a ); }
std::string spec( int a, double d, int b, std::chrono::sys_days t, const std::string& s ) { return std::format( "{} {} {} {} {}", a, d, b, t, s ); }
std::string posok( int a, int b ) { return std::format( "{} {}", a, b ); }
std::string dynwidth( const std::string& s, int w, double d, int p ) { return std::format( "{} {} {} {}", s, w, d, p ); }
std::string nonliteral( int a, int b ) { return std::format( "{} {}", a, b ); }
std::string fmtconstarg( int a ) { return std::format( "{}", a ); }
std::string macro( int a, int b ) { return std::format( "{} {}", a, b ); }
std::string inarg( int a ) { return std::format( "{}", a ); }
std::string rawstr( int a ) { return std::format( "{}", a ); }
std::wstring wide( int a, int b ) { return std::format( L"{}", a + b ); }
std::string member( const Log& log, int a ) { return log.format( "{}", a ); }
std::string commented( int a ) { return std::format( "{}", a ); }
std::string charlit( int a ) { return std::format( "{}", a ); }
void printok( int a ) { std::println( "{}", a ); }
void raw() { rw::emitRaw( stdout, "plain" ); }
std::string localebad( int a, int b ) { return std::format( std::locale( "C" ), "{} {}", a, b ); }
std::string unrefpos( int a, int b ) { return std::format( "{0} {1}", a, b ); }
template<class... A> std::string packexp( A&&... a ) { return std::format( "{}", std::forward<A>( a )... ); }
std::string runtimefmt( int a ) { return std::format( std::runtime_format( "{}" ), a ) + fmt::format( fmt::runtime( "{}" ), a ); }
std::string pairmacro( int a, int b ) { return std::format( "{}", a + b ); }
std::string pricat( std::uint64_t a ) { return std::format( "{}", a ); }
std::string unqualified( int a ) { return format( "{}", a ); }
void ostreamprint( int a ) { std::print( std::cout, "{}", a ); }
std::string formattonok( int a, int b ) { char out[16]; std::format_to_n( out, 10, "{}", a + b ); return out; }
std::string posnested( const std::string& s, int w ) { return std::format( "{}", s ); }
std::string swapped( int a, int b ) { return std::format( "{} {}", a, b, b ) + std::format( "{}", a ); }
std::string moved( int a ) { return std::format( "m={}", a, a ); }
std::string cmpinarg( int a, int b ) { return std::format( "{}", a > b ); }
std::string tmplarg( int a, int b ) { return std::format( "{}", b ); }
std::string legacy( int a ) { return std::format( "{} {}", a, a, a ); }
int drive() { return 0; }
EOF
} >"$WORK/fmt_cpp/src/fmt.cpp"
printf '#include <format>\n#define LOGF( ... ) std::format( "{}", __VA_ARGS__ )\n' >"$WORK/fmt_cpp/src/vamacro.h"
fx_commit fmt_cpp
{ printf '%s' "$FMT_HDR"; cat <<'EOF'
std::string extra( int a, int b ) { return std::format( "a={} b={}", a, b, a + b ); }
std::string fewer( int a, int b ) { return std::format( "a={} b={} c={}", a, b ); }
void concat( int a, int b )
{
    rw::emitTo( stdout, "<legend a=\"{}\" "
                        "b=\"{}\" c=\"{}\"/>\n",
                a, b, a, b );
}
std::size_t formatto( int a, int b ) { char buf[64]; return rw::formatTo( buf, sizeof( buf ), "<x a=\"{}\"/>", a, b ); }
std::string formattostd( int a, int b ) { std::string out; std::format_to( std::back_inserter( out ), "{}-{}", a, b, a ); return out; }
std::string positional( int a, int b ) { return std::format( "{0} {1}", a, b, a ); }
std::string dynwidthbad( const std::string& s, int w ) { return std::format( "{:>{}}", s ); }
void printstream( int a, int b ) { std::print( stderr, "{} {}\n", a ); }
std::string fmtns( int a, int b ) { return fmt::format( "{} {}", a ); }
std::string escaped( int a ) { return std::format( "{{literal}} {} }}{{", a ); }
std::string spec( int a, double d, int b, std::chrono::sys_days t, const std::string& s ) { return std::format( "{:>8} {:.2f} {:#x} {:%Y-%m-%d} {:*^10}", a, d, b, t, s ); }
std::string posok( int a, int b ) { return std::format( "{0} and {0} and {1}", a, b ); }
std::string dynwidth( const std::string& s, int w, double d, int p ) { return std::format( "{:>{}} {:{}.{}f}", s, w, d, w, p ); }
std::string nonliteral( int a, int b ) { return std::format( kFmt, a, b, a ) + std::vformat( kFmt, std::make_format_args( a, b, a ) ); }
std::string fmtconstarg( int a ) { return std::format( kFmt, "{}" ); }
std::string macro( int a, int b ) { return std::format( FMT_PAIR, a, b, a ); }
std::string inarg( int a ) { return std::format( "{}", "{} {}" ); }
std::string rawstr( int a ) { return std::format( R"x(<a x="{}" y="{{}}" q=")"/>)x", a ); }
std::wstring wide( int a, int b ) { return std::format( L"{} {}", a, b ); }
std::string member( const Log& log, int a ) { return log.format( "{} {} {}", a ); }
std::string commented( int a )
{
    // return std::format( "{} {}", a );
    return std::format( "{}", a );
}
std::string charlit( int a ) { return std::format( "{}{}", '{', a ); }
void printok( int a ) { std::println( "{} {}", a, a ); }
void raw() { rw::emitRaw( stdout, "{} {} {}" ); }
std::string localebad( int a, int b ) { return std::format( std::locale( "C" ), "{} {}", a, b, a ); }
std::string unrefpos( int a, int b ) { return std::format( "{1}", a, b ); }
template<class... A> std::string packexp( A&&... a ) { return std::format( "{} {}", std::forward<A>( a )... ); }
std::string runtimefmt( int a ) { return std::format( std::runtime_format( "{} {}" ), a ) + fmt::format( fmt::runtime( "{} {}" ), a ); }
std::string pairmacro( int a, int b ) { return std::format( "{} {}", PAIR ); }
std::string pricat( std::uint64_t a ) { return std::format( "{} " PRIu64, a ); }
std::string unqualified( int a ) { return format( "{} {}", a ); }
void ostreamprint( int a ) { std::print( std::cout, "{} {}", a ); }
std::string formattonok( int a, int b ) { char out[16]; std::format_to_n( out, 10, "{} {}", a, b ); return out; }
std::string posnested( const std::string& s, int w ) { return std::format( "{0:>{1}}", s, w ); }
std::string swapped( int a, int b ) { return std::format( "{} {}", a, b ) + std::format( "{}", a, b ); }
std::string cmpinarg( int a, int b ) { return std::format( "{}", a > b, a ); }
std::string tmplarg( int a, int b ) { return std::format( "{} {}", std::pair<int, int>{ a, b }.first, b ); }
std::string legacy( int a ) { return std::format( "{} {}", a, a, a ); }
std::string freshbad( int a ) { return std::format( "{}", a, a ); }
std::string freshok( int a ) { return std::format( "{} {}", a, a ); }
int drive() { return 1; }
EOF
} >"$WORK/fmt_cpp/src/fmt.cpp"
printf '#include <format>\n#define LOGF( ... ) std::format( "{} {}", __VA_ARGS__ )\n' >"$WORK/fmt_cpp/src/vamacro.h"
printf '#include <format>\n#include <string>\nstd::string movedRenamed( int a ) { return std::format( "m={}", a, a ); }\n' >"$WORK/fmt_cpp/src/moved.cpp"
fx_run fmt_cpp
L="format-arity (c++)"
ds_has  "$L" format-arity extra       gating
ds_has  "$L" format-arity fewer       gating
ds_has  "$L" format-arity concat      gating
ds_has  "$L" format-arity formatto    gating
ds_has  "$L" format-arity formattostd gating
ds_has  "$L" format-arity positional  gating
ds_has  "$L" format-arity dynwidthbad gating
ds_has  "$L" format-arity printstream gating
ds_has  "$L" format-arity fmtns       gating
ds_has  "$L" format-arity localebad   gating
ds_has  "$L" format-arity unrefpos    gating
ds_has  "$L" format-arity swapped     gating
ds_has  "$L" format-arity cmpinarg    gating
ds_has  "$L" format-arity freshbad    gating-new
ds_wasnow "$L" format-arity extra 0 1
ds_wasnow "$L" format-arity concat 0 1
ds_wasnow "$L" format-arity swapped 1 1
ds_none "$L" escaped     "{{ and }} are escapes, not fields"
ds_none "$L" spec        "a format spec is part of its field"
ds_none "$L" posok       "{0} twice and {1} need two arguments"
ds_none "$L" dynwidth    "a nested {} width/precision consumes an argument"
ds_none "$L" nonliteral  "a named format constant or vformat is skipped, never guessed"
ds_none "$L" fmtconstarg "the literal is an ARGUMENT, not the format"
ds_none "$L" macro       "a macro format is skipped, never guessed"
ds_none "$L" inarg       "a {} inside an argument string is not a field"
ds_none "$L" rawstr      "a raw string with a custom delimiter and a )\" inside, one field"
ds_none "$L" wide        "an L-prefixed literal counts like any other"
ds_none "$L" member      "Log::format is not the format family"
ds_none "$L" commented   "a commented-out call is not code"
ds_none "$L" charlit     "a '{' char argument is an argument"
ds_none "$L" printok     "std::println with matching arguments"
ds_none "$L" raw         "emitRaw prints bytes, it does not format"
ds_none "$L" legacy      "a mismatch the change did not introduce (untouched function)"
ds_none "$L" freshok     "a new function with a matching call"
ds_none "$L" packexp     "a pack expansion makes the argument count unknowable (skipped)"
ds_none "$L" runtimefmt  "std::runtime_format / fmt::runtime wrap a non-literal format (skipped)"
ds_none "$L" pairmacro   "an object-like macro argument may expand to a comma list (skipped)"
ds_none "$L" pricat      "an adjacent-literal concat with a macro piece is not a whole literal (skipped)"
ds_none "$L" unqualified "an unqualified in-repo format() is not the format family"
ds_none "$L" ostreamprint "the std::print ostream overload is skipped, never guessed (stated floor)"
ds_none "$L" formattonok "std::format_to_n puts the format at index 2: two fields, two arguments"
ds_none "$L" posnested   "a positional nested width {0:>{1}} references both arguments"
ds_none "$L" tmplarg     "a template argument list (std::pair<int, int>) the comma split would cut makes the count unknowable (skipped)"
ds_none_p "$L" src/vamacro.h "a format inside a macro body (__VA_ARGS__) is skipped"
ds_none "$L" moved        "a mismatch moved out of this file is not new"
ds_none "$L" movedRenamed "a mismatch moved to a new file and renamed is not new (its call text was already in the baseline)"
ds_none_p "$L" src/moved.cpp "the moved mismatch's new file carries no row"
gating_split "$L" 14
OFMT="$QD_OUT"
fx_run fmt_cpp
if [ "$QD_OK" = 1 ] && [ "$OFMT" = "$QD_OUT" ]; then ok "$L: delta byte-identical run-to-run"; else no "$L: non-deterministic delta"; fi
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$OFMT" | xmllint --noout - 2>/dev/null; then ok "$L: xml well-formed"; else no "$L: xml malformed"; fi
else
    echo "  SKIP  $L: xml well-formedness (xmllint not installed)"
fi
#   The exit predicate's own ack token: --ack-only=gating selects whatever would exit 2, and a new-symbol
#   format-arity row (freshbad) DOES exit 2, so the ack must take it too — the ack token and the XML gating=
#   must read one predicate. On a fresh copy, so the later arms see the unacked fixture.
L="format-arity ack gating"
if printf '%s' "$OFMT" | tr '>' '\n' | grep '<r kind="defect-shape" ' | grep 'defect="format-arity"' | grep -q ' sym="freshbad"'; then
    fx_copy fmt_cpp fmt_ackg
    ( cd "$WORK/fmt_ackg" && "$BIN" . --quality-delta --no-cache --ack-only=gating --quality-ack="ack every gating row in this fixture" >/dev/null 2>&1 )
    ARC=$?
    if [ "$ARC" = 0 ]; then ok "$L: --ack-only=gating wrote its acks (exit 0)"; else no "$L: --ack-only=gating exited $ARC"; fi
    fx_run fmt_ackg
    if [ "$QD_OK" = 1 ]; then
        left="$( ds_rows | grep -c 'defect="format-arity"' )"
        if [ "$left" = 0 ]; then ok "$L: no format-arity row survives --ack-only=gating (freshbad included)"
        else no "$L: $left format-arity rows survived --ack-only=gating: $( ds_rows | grep 'defect="format-arity"' | head -3 )"; fi
        gating_split "$L" 0
    fi
else
    no "$L: premise: the unacked fixture has no format-arity row on freshbad, so there is nothing for the ack to select"
fi

# ── 1c) FORMAT-ARITY across a CLEAN MERGE (ref-pair mode) — the train-25 incident ───────────────────────
#   Each side adds the same field literal and one argument; git merges the two cleanly into 5 fields and 6
#   arguments, which compiles. Each side alone matches. --quality-delta=BASE..HEAD takes the ref-pair snapshot
#   path, which no other arm here exercises.
fx_init merge
mkdir -p "$WORK/merge/src"
MERGE_BASE_SRC='#include <cstdio>
namespace rw { template<class... A> void emitTo( std::FILE* stream, const char* f, A&&... a ); }
void legend( int a, int b, int c, int d, int e, int f )
{
    rw::emitTo( stdout, "<l a=\"{}\" "
                        "x=\"\" "
                        "e=\"{}\" f=\"{}\" d=\"{}\"/>\n",
                a,
                e,
                f,
                d );
}
int drive() { return 0; }
'
printf '%s' "$MERGE_BASE_SRC" >"$WORK/merge/src/legend.cpp"
fx_commit merge
MB="$( cd "$WORK/merge" && git rev-parse HEAD )"
( cd "$WORK/merge" && git checkout -q -b side_x \
    && sed -i.bak -e 's|^                        "x=\\"\\" "$|&\
                        "n=\\"{}\\" "|' -e 's|^                a,$|&\
                b,|' src/legend.cpp && rm -f src/legend.cpp.bak && git commit -qam x \
    && git checkout -q "$MB" && git checkout -q -b side_y \
    && sed -i.bak -e 's|^                        "x=\\"\\" "$|&\
                        "n=\\"{}\\" "|' -e 's|^                f,$|&\
                c,|' src/legend.cpp && rm -f src/legend.cpp.bak && git commit -qam y \
    && git checkout -q -b merged side_x && git merge -q --no-edit side_y >/dev/null 2>&1 ) \
    || no "merge: building the two sides and their clean merge failed"
MF="$( grep -c '{}' "$WORK/merge/src/legend.cpp" )"
MA="$( grep -cE '^                [a-f],$|^                d \);$' "$WORK/merge/src/legend.cpp" )"
if [ "$MF" = 3 ] && [ "$MA" = 6 ]; then ok "merge: the clean merge holds the duplicated literal once and both arguments (premise)"
else no "merge: premise: expected 3 field lines and 6 argument lines after the merge, got $MF / $MA"; cat "$WORK/merge/src/legend.cpp"; fi
L="format-arity (merge, ref-pair)"
fx_run_ref merge "$MB..HEAD"
ds_has "$L" format-arity legend gating
gating_split "$L" 1
fx_run_ref merge "$MB..side_x"
ds_none "$L side x" legend "one side alone: five fields, five arguments"
fx_run_ref merge "$MB..side_y"
ds_none "$L side y" legend "the other side alone: five fields, five arguments"

# ── 1b) FORMAT-ARITY, Python "literal".format(...) ──────────────────────────────────────────────────────
#   Too few raises IndexError/KeyError at run time; too many is ignored silently. Named fields count against
#   keyword arguments, auto/positional fields against positional ones; *args / **kwargs make the count
#   unknowable (skipped). f-strings, %-formatting and a non-literal receiver are out of the shape. An explicit
#   keyword the format never names is ignored silently (a row); a raw r"" literal and an unparenthesised
#   implicit concat ("a" "b".format) are one literal like any other.
fx_init fmt_py
printf 'VERSION = "1"\nBANNER = "v{}".format(VERSION)\n' >"$WORK/fmt_py/banner.py"
cat >"$WORK/fmt_py/fmt.py" <<'EOF'


def extra(a, b):
    return "a={} b={}".format(a, b)


def fewer(a, b):
    return "a={} b={}".format(a, b)


def namedmissing(x, y):
    return "{x} {y}".format(x=x, y=y)


def concat(a, b):
    return ("a={} " "b={}").format(a, b)


def escaped(a):
    return "{}".format(a)


def star(pair):
    return "{} {}".format(pair[0], pair[1])


def kwstar(d):
    return "{a} {b}".format(a=d["a"], b=d["b"])


def attr(f):
    return "{}".format(f.name)


def index(d):
    return "{}".format(d["k"])


def nested(a):
    return "{}".format(a)


def mixed(a, b):
    return "{} {}".format(a, b)


def fstring(a, b):
    return "{} {}".format(a, b)


def nonliteral(tmpl, a, b):
    return tmpl.format(a, b)


def percent(a):
    return "%s" % (a,)


def triple(a, b):
    return """{} {}""".format(a, b)


def kwunused(x, y):
    return "{x}".format(x=x)


def rawbad(a):
    return r"{}".format(a)


def concatbare(a, b):
    return "a={} " "b={}".format(a, b)


def nestedauto(s, w):
    return "{}".format(s)


def fmtmap(d):
    return "{a}".format_map(d)


def legacy(a):
    return "{} {}".format(a, a, a)
EOF
fx_commit fmt_py
printf 'VERSION = "1"\nBANNER = "v{} build {}".format(VERSION)\n' >"$WORK/fmt_py/banner.py"
cat >"$WORK/fmt_py/fmt.py" <<'EOF'


def extra(a, b):
    return "a={} b={}".format(a, b, a + b)


def fewer(a, b):
    return "a={} b={} c={}".format(a, b)


def namedmissing(x, y):
    return "{x} {y}".format(x=x)


def concat(a, b):
    return ("a={} " "b={} " "c={}").format(a, b)


def escaped(a):
    return "{{}} {} {{x}}".format(a)


def star(pair):
    return "{} {} {}".format(*pair)


def kwstar(d):
    return "{a} {b} {c}".format(**d)


def attr(f):
    return "{0.name} {0.size}".format(f)


def index(d):
    return "{0[k]} {0[j]}".format(d)


def nested(a):
    return "{!r:>{w}}".format(a, w=3)


def mixed(a, b):
    return "{0} {name}".format(a, name=b)


def fstring(a, b):
    return f"{a} {b} {{}}"


def nonliteral(tmpl, a, b):
    return tmpl.format(a, b, a)


def percent(a):
    return "%s %s" % (a,)


def triple(a, b):
    return """{}
{}""".format(a, b)


def kwunused(x, y):
    return "{x}".format(x=x, y=y)


def rawbad(a):
    return r"{} {}".format(a)


def concatbare(a, b):
    return "a={} " "b={}".format(a)


def nestedauto(s, w):
    return "{:>{}}".format(s, w)


def fmtmap(d):
    return "{a} {b}".format_map(d)


def legacy(a):
    return "{} {}".format(a, a, a)


def freshbad(a):
    return "{}".format(a, a)
EOF
fx_run fmt_py
L="format-arity (python)"
ds_has   "$L" format-arity extra        gating
ds_has   "$L" format-arity fewer        gating
ds_has   "$L" format-arity namedmissing gating
ds_has   "$L" format-arity concat       gating
ds_has   "$L" format-arity freshbad     gating-new
ds_has_p "$L" format-arity banner.py    gating
ds_has   "$L" format-arity kwunused     gating
ds_has   "$L" format-arity rawbad       gating
ds_has   "$L" format-arity concatbare   gating
ds_none  "$L" escaped    "{{ }} are escapes"
ds_none  "$L" star       "*args makes the count unknowable"
ds_none  "$L" kwstar     "**kwargs makes the names unknowable"
ds_none  "$L" attr       "{0.name} {0.size} need one positional argument"
ds_none  "$L" index      "{0[k]} {0[j]} need one positional argument"
ds_none  "$L" nested     "a nested named width {w} is a keyword argument"
ds_none  "$L" mixed      "one positional, one named, both given"
ds_none  "$L" fstring    "an f-string has no argument list"
ds_none  "$L" nonliteral "a non-literal receiver is skipped, never guessed"
ds_none  "$L" percent    "%-formatting is not this shape"
ds_none  "$L" triple     "a triple-quoted literal with two fields and two arguments"
ds_none  "$L" legacy     "a mismatch the change did not introduce"
ds_none  "$L" nestedauto "an auto nested width {:>{}} consumes a positional argument"
ds_none  "$L" fmtmap     ".format_map takes a mapping, not an argument list (skipped)"
gating_split "$L" 9

# ── 1d) FORMAT-ARITY precision: macros, directives, dead code (rv-cr-qd-kinds-068 §1b F1/F2/F3) ─────────
#   The rule that lets format-arity gate: when the argument count cannot be known, SKIP, never guess. The
#   reviewer's adversarial shapes (fixtures p2/fp/repo, repo2) as negatives, each beside a near-miss POSITIVE the
#   skip must not swallow:
#   F1 an argument that may be a macro expanding to an argument list: an identifier this file or the tree
#      #defines (SRC_LOC(), a lower-case pq( p ) here, xy( p ) defined in ANOTHER file), or an ALL_CAPS name
#      followed by '(' whose definition is not visible (PAIR_OF( a ), and OUT_IT( s ) BEFORE the format, which
#      may shift its index). A real function call (twice( a )) and a qualified Foo::BAR( 1 ) are still counted.
#   F2 a preprocessor directive inside the call's parentheses (#ifdef arms in the argument list, or around the
#      format itself): every arm's tokens would be concatenated. A directive OUTSIDE the call does not skip it.
#   F3 a call inside #if 0 … #endif (nested conditionals inside it too) is dead code; the #else arm is live.
#   And the low-realism edges: other::std::format is not the family (::std::format is); "\x7b\x7d" spells "{}"
#   by escapes (skipped), "\x1b[1m{}" does not (counted).
fx_init fmt_pp
mkdir -p "$WORK/fmt_pp/src"
printf '#pragma once\n#define xy( p ) p.x, p.y\n#define INNER2() a, b\n' >"$WORK/fmt_pp/src/macros.h"
printf '#include "macros.h"\nint drive() { return 0; }\n' >"$WORK/fmt_pp/src/pp.cpp"
fx_commit fmt_pp
cat >"$WORK/fmt_pp/src/pp.cpp" <<'EOF'
#include <format>
#include <print>
#include <string>
#include "macros.h"
#define SRC_LOC() __FILE__, __LINE__
#define VEC3( v ) ( v ).x, ( v ).y, ( v ).z
#define pq( p ) p.first, p.second
#define ARGS( ... ) __VA_ARGS__
#define LOGV( fmt, ... ) std::print( fmt, __VA_ARGS__ )
#define FMTOF( x ) "{} " x
#define outer2() INNER2()
struct Foo { static int BAR( int x ); };
int twice( int a );
std::string n_srcloc( const char* m ) { return std::format( "{}:{} {}", SRC_LOC(), m ); }
std::string n_vec3( auto v ) { return std::format( "({}, {}, {})", VEC3( v ) ); }
std::string n_lowersame( auto p ) { return std::format( "{} {}", pq( p ) ); }
std::string n_lowertree( auto p ) { return std::format( "{} {}", xy( p ) ); }
std::string n_capsundef( int a ) { return std::format( "{} {}", PAIR_OF( a ) ); }
std::string n_beforefmt( std::string& s, int a, int b ) { std::format_to( OUT_IT( s ), "{}", a, b ); return s; }
std::string n_variadic( int a, int b ) { return std::format( "{} {}", ARGS( a, b ) ); }
void n_vawrapper( int a ) { LOGV( "{} {}\n", a ); }
std::string n_fmtmacro( int a ) { return std::format( FMTOF( "{}" ), a ); }
std::string n_nested( int a, int b ) { return std::format( "{} {}", outer2() ); }
std::string n_ifdefargs( int a, int b, int c )
{
    return std::format( "{} {}", a
#ifdef _WIN32
                        , b
#else
                        , c
#endif
    );
}
void n_ifdeffmt( int a, int b, int c )
{
    std::print(
#ifdef VERBOSE
        "{} {} {}\n", a, b, c
#else
        "{}\n", a
#endif
    );
}
std::string n_ifzero( int a )
{
#if 0
    return std::format( "{} {}", a );
#ifdef NESTED
    return std::format( "{}", a, a );
#endif
    return std::format( "{} {} {}", a );
#endif
    return {};
}
std::string n_qualified( int a, int b ) { return other::std::format( "{}", a, b ); }
std::string n_hexesc( int a ) { return std::format( "\x7b\x7d", a ); }
std::string p_lowerfn( int a ) { return std::format( "{} {}", twice( a ) ); }
std::string p_qualcaps( int a ) { return std::format( "{}", a, Foo::BAR( 1 ) ); }
#ifdef OUTSIDE
int outsideDirective = 1;
#endif
std::string p_afterdirective( int a ) { return std::format( "{}", a, a ); }
std::string p_ifzeroelse( int a )
{
#if 0
    return {};
#else
    return std::format( "{}", a, a );
#endif
}
std::string p_globalns( int a ) { return ::std::format( "{}", a, a ); }
std::string p_hexother( int a ) { return std::format( "\x1b[1m{}\x1b[0m", a, a ); }
int drive() { return 1; }
EOF
fx_run fmt_pp
L="format-arity precision (c++)"
for f in n_srcloc n_vec3 n_lowersame n_lowertree n_capsundef n_beforefmt n_variadic n_vawrapper n_fmtmacro n_nested; do
    ds_none "$L" "$f" "F1: a macro that may expand to an argument list makes the count unknowable (skipped)"
done
ds_none "$L" n_ifdefargs "F2: #ifdef arms inside the argument list (skipped)"
ds_none "$L" n_ifdeffmt  "F2: #ifdef arms around the format itself (skipped)"
ds_none "$L" n_ifzero    "F3: calls inside #if 0 … #endif, nested conditionals included, are dead code"
ds_none "$L" n_qualified "other::std::format is not the format family"
ds_none "$L" n_hexesc    "a literal whose escapes spell a brace is skipped, never guessed"
ds_none_p "$L" src/macros.h "a macro definition is not a call"
ds_has "$L" format-arity p_lowerfn        gating-new
ds_has "$L" format-arity p_qualcaps       gating-new
ds_has "$L" format-arity p_afterdirective gating-new
ds_has "$L" format-arity p_ifzeroelse     gating-new
ds_has "$L" format-arity p_globalns       gating-new
ds_has "$L" format-arity p_hexother       gating-new
FA="$( ds_rows | grep -c 'defect="format-arity"' )"
if [ "$QD_OK" = 1 ] && [ "$FA" = 6 ]; then ok "$L: exactly the 6 near-miss positives carry a format-arity row"
else no "$L: $FA format-arity rows, want exactly the 6 positives: $( ds_rows | grep 'defect="format-arity"' | head -10 )"; fi

#   Python: a raw literal has no escapes (r"\N{a}" holds the field {a}); "\x7b\x7d" spells "{}" (skipped); a
#   newline outside brackets ends a statement, so X = "a {}" and a next-line "{}".format( 1 ) are not one concat.
fx_init fmt_py2
printf 'def drive():\n    return 0\n' >"$WORK/fmt_py2/p.py"
fx_commit fmt_py2
cat >"$WORK/fmt_py2/p.py" <<'EOF'
def n_rawN(a):
    return r"\N{a}".format(a=a)


def n_hexesc(a):
    return "\x7b\x7d".format(a)


def n_namedesc(a):
    return "\N{LEFT CURLY BRACKET}\N{RIGHT CURLY BRACKET}".format(a)


def p_rawextra(a, b):
    return r"\d {}".format(a, b)


def p_escother(a, b):
    return "\x1b[1m{}".format(a, b)


def drive():
    return 1
EOF
printf 'X = "a {}"\n"{}".format(1)\n' >"$WORK/fmt_py2/m.py"
printf 'Y = 1\n"{} {}".format(1)\n' >"$WORK/fmt_py2/q.py"
fx_run fmt_py2
L="format-arity precision (python)"
ds_none   "$L" n_rawN    "a raw literal's \\N is a backslash and an N; {a} is a field and a=a gives it"
ds_none   "$L" n_hexesc  "a literal whose escapes spell a brace is skipped, never guessed"
ds_none   "$L" n_namedesc "\\N{LEFT CURLY BRACKET} spells a brace: skipped"
ds_none_p "$L" m.py      "a module-level statement's literal is not concatenated with the next line's receiver"
ds_has    "$L" format-arity p_rawextra gating-new
ds_has    "$L" format-arity p_escother gating-new
ds_has_p  "$L" format-arity q.py       gating-new
#   next= hands a gating row's body to open; a FILE-anchored row has no symbol to expand (rv N2), a function's row does
if [ "$QD_OK" = 1 ]; then
    if ds_row_p format-arity q.py | grep -q ' next='; then no "$L: the file-anchored q.py row carries a next= that matches no symbol: $( ds_row_p format-arity q.py )"
    else ok "$L: the file-anchored q.py row carries no next="; fi
    if ds_row format-arity p_rawextra | grep -q ' next="--expand=p.py:p_rawextra"'; then ok "$L: a function-anchored row keeps next=--expand=FILE:NAME"
    else no "$L: the p_rawextra row lost its next=: $( ds_row format-arity p_rawextra )"; fi
fi

# ── 2) UTF8-CUT, C++ (report-only) ──────────────────────────────────────────────────────────────────────
#   The corpus shapes: a cut (resize / substr(0,N) / erase(N)) plus an appended ellipsis on the SAME string
#   with no UTF-8 back-off in the function, and an ellipsis appended once a byte-pushing loop reaches the
#   cap (the cut lands mid-sequence and the ellipsis can fire with nothing dropped). Near-misses: a
#   continuation-byte back-off (0xC0/0x80), a utf8-named helper, a cut with no ellipsis (a buffer, not text —
#   a stated floor), an ellipsis on a different variable, an ellipsis that replaces the value, a u32string,
#   a cut at a parsed delimiter (the cut length must be the bound of a size comparison on the same string, or
#   a cap-named constant/parameter), and a loop that appends whole words. A back-off guard anywhere in the
#   function exempts it: a precision choice, stated in the legend.
fx_init utf8
mkdir -p "$WORK/utf8/src"
U8_HDR='#include <string>
#include <string_view>
#include <vector>

constexpr std::size_t kCap = 80;
std::string truncateUtf8WithEllipsis( std::string_view s, std::size_t cap );
'
{ printf '%s' "$U8_HDR"; cat <<'EOF'
std::string excerpt( std::string s ) { return s; }
std::string clip( const std::string& s, std::size_t n ) { return s; }
std::string build( std::string_view s )
{
    std::string out;
    for( char c : s )
    {
        out.push_back( c );
    }
    return out;
}
std::string erasecut( std::string s, std::size_t n ) { return s; }
std::string guarded( std::string s ) { return s; }
std::string helper( const std::string& s ) { return s; }
std::string noellipsis( std::string s, std::size_t n ) { return s; }
std::string othervar( std::string buf, std::string label, std::size_t n ) { return buf + label; }
std::string replaced( const std::string& s, std::size_t n ) { return s; }
std::string packname( const std::string& text, bool pack ) { return text; }
std::string wordloop( const std::vector<std::string>& words ) { std::string out; return out; }
std::string capminus( std::string s ) { return s; }
std::string guardanywhere( std::string s ) { return s; }
std::u32string wide( std::u32string s, std::size_t n ) { return s; }
std::string legacy( std::string s ) { if( s.size() > 40 ) { s.resize( 40 ); s += "..."; } return s; }
int drive() { return 0; }
EOF
} >"$WORK/utf8/src/text.cpp"
fx_commit utf8
{ printf '%s' "$U8_HDR"; cat <<'EOF'
std::string excerpt( std::string s )
{
    if( s.size() > 117 )
    {
        s.resize( 117 );
        s += "...";
    }
    return s;
}
std::string clip( const std::string& s, std::size_t n ) { return s.size() > n ? s.substr( 0, n ) + "\xE2\x80\xA6" : s; }
std::string build( std::string_view s )
{
    std::string out;
    for( char c : s )
    {
        out.push_back( c );
        if( out.size() >= kCap )
        {
            out += "\xE2\x80\xA6";
            break;
        }
    }
    return out;
}
std::string erasecut( std::string s, std::size_t n )
{
    if( s.size() > n )
    {
        s.erase( n );
        s.append( "..." );
    }
    return s;
}
std::string guarded( std::string s )
{
    if( s.size() > 117 )
    {
        std::size_t n = 117;
        while( n > 0 && ( static_cast<unsigned char>( s[n] ) & 0xC0 ) == 0x80 )
        {
            --n;
        }
        s.resize( n );
        s += "...";
    }
    return s;
}
std::string helper( const std::string& s ) { return truncateUtf8WithEllipsis( s, 117 ); }
std::string noellipsis( std::string s, std::size_t n )
{
    if( s.size() > n )
    {
        s.resize( n );
    }
    return s;
}
std::string othervar( std::string buf, std::string label, std::size_t n )
{
    buf.resize( n );
    label += "...";
    return buf + label;
}
std::string replaced( const std::string& s, std::size_t n ) { return s.size() > n ? std::string( "..." ) : s; }
std::string packname( const std::string& text, bool pack )
{
    std::string n = text.substr( 0, text.find( '=' ) );
    if( pack )
    {
        n += "...";
    }
    return n;
}
std::string wordloop( const std::vector<std::string>& words )
{
    std::string out;
    for( const std::string& w : words )
    {
        out += w;
        if( out.size() >= kCap )
        {
            out += "\xE2\x80\xA6";
            break;
        }
    }
    return out;
}
std::u32string wide( std::u32string s, std::size_t n )
{
    if( s.size() > n )
    {
        s.resize( n );
        s += U"…";
    }
    return s;
}
std::string guardanywhere( std::string s )
{
    if( s.size() > 117 )
    {
        std::size_t n = 117;
        while( n > 0 && ( static_cast<unsigned char>( s[n] ) & 0xC0 ) == 0x80 )
        {
            --n;
        }
        s.resize( 117 );
        s += "...";
    }
    return s;
}
std::string capminus( std::string s )
{
    if( s.size() > 120 )
    {
        s.resize( 117 );
        s += "...";
    }
    return s;
}
std::string legacy( std::string s ) { if( s.size() > 40 ) { s.resize( 40 ); s += "..."; } return s; }
std::string freshcut( std::string s ) { if( s.size() > 60 ) { s = s.substr( 0, 60 ) + "..."; } return s; }
int drive() { return 1; }
EOF
} >"$WORK/utf8/src/text.cpp"
fx_run utf8
L="utf8-cut (c++)"
ds_has  "$L" utf8-cut excerpt  minor
ds_has  "$L" utf8-cut clip     minor
ds_has  "$L" utf8-cut build    minor
ds_has  "$L" utf8-cut erasecut minor
ds_has  "$L" utf8-cut capminus minor
ds_has  "$L" utf8-cut freshcut new-symbol
ds_wasnow "$L" utf8-cut excerpt 0 1
ds_none "$L" guarded    "the cut backs off continuation bytes (0xC0/0x80)"
ds_none "$L" helper     "a utf8 truncation helper does the cut"
ds_none "$L" guardanywhere "a back-off anywhere in the function exempts it, even one that does not cover the cut (a precision choice, stated in the legend)"
ds_none "$L" noellipsis "a cut with no ellipsis is not judged display text (stated floor)"
ds_none "$L" othervar   "the ellipsis goes on a different string than the one cut"
ds_none "$L" replaced   "the ellipsis replaces the value, nothing is cut"
ds_none "$L" packname   "the cut is at a parsed ASCII delimiter, not a size cap, and ... is pack syntax (src/ingest_names.h cppTemplateParameterName)"
ds_none "$L" wordloop   "whole strings are appended, so no byte sequence is split (the byte-push rule needs a single-char push)"
ds_none "$L" wide       "a u32string holds code points, a cut cannot split one"
ds_none "$L" legacy     "a cut the change did not introduce"
gating_split "$L" 0

# ── 3) DEDUP-FIRST, C++ (report-only) ───────────────────────────────────────────────────────────────────
#   The corpus shape (a two-pass merge, sorted on (line, rule), uniqued keeping the first) plus its ranges and
#   unsorted siblings. Near-misses: the sort orders on severity (worst first), the predicate compares severity,
#   a type with no severity-like field, a field whose name only CONTAINS a severity word (indentLevel — a
#   bounded token match), a predicate-less unique, a unique over ints, a heading level (bare level is not a
#   severity token: severity-like = sev / severity / priority / prio), and a NAMED predicate (skipped).
#   Stated floor: a sort that reads severity in the mild-first direction is not caught.
fx_init dedup
mkdir -p "$WORK/dedup/src"
DD_HDR='#include <algorithm>
#include <string>
#include <vector>

enum class Severity { Info, Warn, Critical };
struct Finding
{
    int line = 0;
    std::string rule;
    Severity sev = Severity::Info;
};
struct Row
{
    int line = 0;
    std::string rule;
    std::string text;
};
struct Node
{
    int line = 0;
    std::string rule;
    int indentLevel = 0;
};
struct Heading
{
    int line = 0;
    int level = 0;
};
bool sameLineSev( const Finding& a, const Finding& b );
'
{ printf '%s' "$DD_HDR"; cat <<'EOF'
void mergeFirst( std::vector<Finding>& v ) { (void)v; }
void rangesFirst( std::vector<Finding>& v ) { (void)v; }
void unsortedFirst( std::vector<Finding>& v ) { (void)v; }
void worstFirst( std::vector<Finding>& v ) { (void)v; }
void predSev( std::vector<Finding>& v ) { (void)v; }
void noSev( std::vector<Row>& v ) { (void)v; }
void indent( std::vector<Node>& v ) { (void)v; }
void defaultEq( std::vector<int>& v ) { (void)v; }
void ints( std::vector<int>& v ) { (void)v; }
void headings( std::vector<Heading>& v ) { (void)v; }
void namedPred( std::vector<Finding>& v ) { (void)v; }
void legacy( std::vector<Finding>& v )
{
    v.erase( std::unique( v.begin(), v.end(), []( const Finding& a, const Finding& b ) { return a.line == b.line; } ), v.end() );
}
int drive() { return 0; }
EOF
} >"$WORK/dedup/src/merge.cpp"
fx_commit dedup
{ printf '%s' "$DD_HDR"; cat <<'EOF'
void mergeFirst( std::vector<Finding>& v )
{
    std::stable_sort( v.begin(), v.end(), []( const Finding& a, const Finding& b )
                      { return a.line != b.line ? a.line < b.line : a.rule < b.rule; } );
    v.erase( std::unique( v.begin(), v.end(), []( const Finding& a, const Finding& b )
                          { return a.line == b.line && a.rule == b.rule; } ),
             v.end() );
}
void rangesFirst( std::vector<Finding>& v )
{
    std::ranges::sort( v, []( const Finding& a, const Finding& b ) { return a.line < b.line; } );
    v.erase( std::ranges::unique( v, []( const Finding& a, const Finding& b ) { return a.line == b.line; } ).begin(), v.end() );
}
void unsortedFirst( std::vector<Finding>& v )
{
    v.erase( std::unique( v.begin(), v.end(), []( const Finding& a, const Finding& b ) { return a.rule == b.rule; } ), v.end() );
}
void worstFirst( std::vector<Finding>& v )
{
    std::stable_sort( v.begin(), v.end(), []( const Finding& a, const Finding& b )
                      { return a.line != b.line ? a.line < b.line : a.sev > b.sev; } );
    v.erase( std::unique( v.begin(), v.end(), []( const Finding& a, const Finding& b ) { return a.line == b.line; } ), v.end() );
}
void predSev( std::vector<Finding>& v )
{
    v.erase( std::unique( v.begin(), v.end(), []( const Finding& a, const Finding& b )
                          { return a.line == b.line && a.sev == b.sev; } ),
             v.end() );
}
void noSev( std::vector<Row>& v )
{
    v.erase( std::unique( v.begin(), v.end(), []( const Row& a, const Row& b ) { return a.line == b.line; } ), v.end() );
}
void indent( std::vector<Node>& v )
{
    v.erase( std::unique( v.begin(), v.end(), []( const Node& a, const Node& b ) { return a.line == b.line; } ), v.end() );
}
void defaultEq( std::vector<int>& v )
{
    std::sort( v.begin(), v.end() );
    v.erase( std::unique( v.begin(), v.end() ), v.end() );
}
void ints( std::vector<int>& v )
{
    v.erase( std::unique( v.begin(), v.end(), []( int a, int b ) { return a / 10 == b / 10; } ), v.end() );
}
void headings( std::vector<Heading>& v )
{
    v.erase( std::unique( v.begin(), v.end(), []( const Heading& a, const Heading& b ) { return a.line == b.line; } ), v.end() );
}
bool sameLineSev( const Finding& a, const Finding& b ) { return a.line == b.line && a.sev == b.sev; }
void namedPred( std::vector<Finding>& v )
{
    v.erase( std::unique( v.begin(), v.end(), sameLineSev ), v.end() );
}
void legacy( std::vector<Finding>& v )
{
    v.erase( std::unique( v.begin(), v.end(), []( const Finding& a, const Finding& b ) { return a.line == b.line; } ), v.end() );
}
void freshFirst( std::vector<Finding>& v )
{
    v.erase( std::unique( v.begin(), v.end(), []( const Finding& a, const Finding& b ) { return a.line == b.line; } ), v.end() );
}
int drive() { return 1; }
EOF
} >"$WORK/dedup/src/merge.cpp"
fx_run dedup
L="dedup-first (c++)"
ds_has  "$L" dedup-first mergeFirst    minor
ds_has  "$L" dedup-first rangesFirst   minor
ds_has  "$L" dedup-first unsortedFirst minor
ds_has  "$L" dedup-first freshFirst    new-symbol
ds_none "$L" worstFirst "the sort before the unique orders on severity, worst first"
ds_none "$L" predSev    "the predicate keeps rows of different severity apart"
ds_none "$L" noSev      "the element type has no severity-like field"
ds_none "$L" indent     "indentLevel only contains a severity word (bounded token match)"
ds_none "$L" defaultEq  "a predicate-less unique compares whole values"
ds_none "$L" ints       "a unique over ints carries no severity"
ds_none "$L" headings   "a heading/nesting level is not a severity (bare level, risk and grade are not severity tokens)"
ds_none "$L" namedPred  "a named predicate function is skipped, never guessed"
ds_none "$L" legacy     "a keep-first the change did not introduce"
gating_split "$L" 0

# ── 4) VACUOUS-ASSERT, Bash gate scripts (report-only) ──────────────────────────────────────────────────
#   One script per arm (top-level code has no enclosing symbol, so its row anchors on the file and a file
#   per arm keeps the arms apart). Baseline: each script has its reporters and one sound assertion; the edit
#   appends the arm. Positives: an absence assertion read off an unchecked $( ) capture, off a direct pipe
#   (with or without pipefail — under pipefail a crash makes the pipeline false, which takes the same PASS
#   branch), the if/else spelling, backslash continuations, the !-negated pass spelling, other reporter
#   names, inside a function, and a brand-new script; under set -e a `local x="$( )"` capture (local masks the
#   rc) and a direct pipe (left of &&, where errexit is suspended) stay positive. Near-misses: the capture's rc
#   checked, `|| no` on the capture, a presence check, a positive assertion on the same output before OR after
#   the absence, an enclosing if/case that requires content of the same capture, a plain capture under set -e
#   (errexit aborts on its failure), the match-is-pass polarity, a literal producer, a commented-out shape, a
#   pre-existing vacuous line, a sound if, a new function with a handled capture, the same shape in a script
#   outside a test path, a presence test on a variable derived from the capture, a requirement inside a
#   { …; } group, and an elif chain. A capture
#   derived from another capture (TAG="$( printf '%s' "$OUT" | grep -o … )") is followed back to its run.
DS_NONE_SKIP="zero-evidence borrowed-verdict status-unread"   # §4 and §4b: their negatives claim a read status, not a twin, and report on one line; a status-unread row is the presence arm beside the absence they judge (§4h owns it; see the harness)
fx_init vac
mkdir -p "$WORK/vac/test" "$WORK/vac/scripts"
VHDR="$( cat <<'EOF'
#!/usr/bin/env bash
BIN="${1:?}"
fail=0
ok(){ printf '  PASS  %s\n' "$*"; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
V0="$( "$BIN" --version 2>&1 )"; RC0=$?
[ "$RC0" = 0 ] && ok "version runs" || no "version failed: $V0"
EOF
)"
VHDR="$VHDR
"
for f in t_var t_pipe t_pipefail t_if t_cont t_neg t_names t_fn t_setelocal t_setepipe t_derived n_rc n_orno n_presence n_positive n_polarity n_literal n_comment n_legacy n_ifok n_posafter n_nestif n_case n_casealone n_sete n_seteuo t_filepipe t_wrapper n_derivedguard n_bracegroup n_elif n_ifand n_elifpos n_helper t_fileredirect t_orcond t_undefhelper t_reassign; do
    printf '%s' "$VHDR" >"$WORK/vac/test/$f.sh"
done
for f in t_setepipe n_sete; do printf 'set -e\n' >>"$WORK/vac/test/$f.sh"; done
printf 'set -euo pipefail\n' >>"$WORK/vac/test/n_seteuo.sh"
cat >>"$WORK/vac/test/t_setelocal.sh" <<'EOF'
set -e
chk_local(){
    ok "placeholder"
}
chk_local
EOF
printf '%s' "$VHDR" >"$WORK/vac/scripts/build.sh"
cat >>"$WORK/vac/test/n_legacy.sh" <<'EOF'
OLD="$( "$BIN" --old 2>/dev/null )"
printf '%s' "$OLD" | grep -q 'stale' && no "stale present" || ok "stale absent"
EOF
cat >"$WORK/vac/test/t_names.sh" <<'EOF'
#!/usr/bin/env bash
BIN="${1:?}"
status=0
report_pass(){ echo "PASS $*"; }
report_fail(){ echo "FAIL $*"; status=1; }
"$BIN" --version >/dev/null 2>&1 && report_pass "runs" || report_fail "does not run"
EOF
cat >>"$WORK/vac/test/t_fn.sh" <<'EOF'
absent(){
    local out
    out="$( "$BIN" --version 2>&1 )" || { no "version failed"; return; }
    printf '%s' "$out" | grep -q "$1" && no "$1 present" || ok "$1 absent"
}
absent zzz
EOF
fx_commit vac
cat >>"$WORK/vac/test/t_var.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/t_pipe.sh" <<'EOF'
"$BIN" --list 2>/dev/null | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
{ printf 'set -o pipefail\n'; cat <<'EOF'
"$BIN" --list 2>/dev/null | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
} >>"$WORK/vac/test/t_pipefail.sh"
cat >>"$WORK/vac/test/t_if.sh" <<'EOF'
OUT2="$( "$BIN" --list 2>/dev/null )"
if printf '%s' "$OUT2" | grep -q 'bad'; then
    no "bad present"
else
    ok "bad absent"
fi
EOF
cat >>"$WORK/vac/test/t_cont.sh" <<'EOF'
MAP="$( "$BIN" --map 2>/dev/null )"
printf '%s' "$MAP" | grep -q 'suspect=' \
    && no "(f) a clean file carries suspect=" \
    || ok "(f) no suspect= on the clean file"
EOF
cat >>"$WORK/vac/test/t_neg.sh" <<'EOF'
NOUT="$( "$BIN" --list 2>/dev/null )"
! printf '%s' "$NOUT" | grep -q 'bad' && ok "bad absent" || no "bad present"
EOF
cat >>"$WORK/vac/test/t_names.sh" <<'EOF'
R="$( "$BIN" --list 2>/dev/null )"
echo "$R" | grep -q 'bad' && report_fail "bad present" || report_pass "bad absent"
EOF
cat >>"$WORK/vac/test/t_fn.sh" <<'EOF'
absent_unchecked(){
    local out
    out="$( "$BIN" --list 2>/dev/null )"
    printf '%s' "$out" | grep -q "$1" && no "$1 present" || ok "$1 absent"
}
absent_unchecked yyy
EOF
{ printf '%s' "$VHDR"; cat <<'EOF'
FRESH="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$FRESH" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
} >"$WORK/vac/test/t_new.sh"
cat >>"$WORK/vac/test/n_rc.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"; RC=$?
[ "$RC" = 0 ] || no "the list run failed (rc=$RC)"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/n_orno.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )" || no "the list run failed"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/n_presence.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
[ -n "$OUT" ] || no "the list run printed nothing"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/n_positive.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q '<list ' && ok "the list root is there" || no "no list root"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/n_polarity.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q 'good' && ok "good present" || no "good missing"
EOF
cat >>"$WORK/vac/test/n_literal.sh" <<'EOF'
X="fixed text"
printf '%s' "$X" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/n_comment.sh" <<'EOF'
# OUT="$( "$BIN" --list 2>/dev/null )"
# printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
echo done
EOF
cat >>"$WORK/vac/test/n_legacy.sh" <<'EOF'
echo "an unrelated line after the pre-existing assertion"
EOF
cat >>"$WORK/vac/test/n_ifok.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"; RC=$?
if [ "$RC" = 0 ] && ! printf '%s' "$OUT" | grep -q 'bad'; then ok "bad absent"; else no "bad present or the run failed (rc=$RC)"; fi
EOF
cat >>"$WORK/vac/scripts/build.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/t_fn.sh" <<'EOF'
absent_checked(){
    local out
    out="$( "$BIN" --list 2>/dev/null )" || { no "the list run failed"; return; }
    printf '%s' "$out" | grep -q "$1" && no "$1 present" || ok "$1 absent"
}
absent_checked xxx
EOF
{ printf '%s' "$VHDR"; cat <<'EOF'
set -e
chk_local(){
    local x="$( "$BIN" --list 2>/dev/null )"
    printf '%s' "$x" | grep -q 'bad' && no "bad present" || ok "bad absent"
}
chk_local
EOF
} >"$WORK/vac/test/t_setelocal.sh"
cat >>"$WORK/vac/test/t_setepipe.sh" <<'EOF'
"$BIN" --list 2>/dev/null | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/n_posafter.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
printf '%s' "$OUT" | grep -q '<list ' && ok "the list root is there" || no "no list root"
EOF
cat >>"$WORK/vac/test/n_nestif.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s' "$OUT" | grep -q '<list '; then
    if printf '%s' "$OUT" | grep -q 'bad'; then
        no "bad present"
    else
        ok "bad absent"
    fi
else
    no "no list root"
fi
EOF
cat >>"$WORK/vac/test/n_case.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
case "$OUT" in
    '<list '*) printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent" ;;
    *) no "no list root" ;;
esac
EOF
cat >>"$WORK/vac/test/n_casealone.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
case "$OUT" in
    '<list '*)
        printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent" ;;
    *)
        no "no list root" ;;
esac
EOF
for f in n_sete n_seteuo; do
    cat >>"$WORK/vac/test/$f.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
done
cat >>"$WORK/vac/test/t_derived.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
TAG="$( printf '%s' "$OUT" | grep -o '<list[^>]*>' )"
printf '%s' "$TAG" | grep -q 'bad=' && no "bad= present" || ok "bad= absent"
EOF
cat >>"$WORK/vac/test/t_filepipe.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/out.txt" 2>/dev/null
grep -v '^#' "$TMPDIR/out.txt" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/t_wrapper.sh" <<'EOF'
runit(){ "$BIN" "$@" 2>/dev/null; }
W="$( runit --list )"
printf '%s' "$W" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/n_derivedguard.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
ROWS="$( printf '%s' "$OUT" | grep -o '<r [^>]*>' )"
[ -n "$ROWS" ] || no "the list has no rows"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/n_bracegroup.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
{ printf '%s' "$OUT" | grep -q '<list ' && printf '%s' "$OUT" | grep -q '</list>'; } && ok "the list is whole" || no "the list is cut"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/n_elif.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s' "$OUT" | grep -q 'bad'; then
    no "bad present"
elif printf '%s' "$OUT" | grep -q '<list '; then
    ok "bad absent and the list is there"
else
    no "no list root"
fi
EOF
#   Fix round 1 (rv-cr-qd-kinds-068 §1c): a positive on the SAME capture guards the absence beside it, also when it is
#   spelled as an if condition of &&-joined greps (wrapverbscheck:266), as an elif condition (ensemblecheck:366) or
#   through a function the script defines (qddialscheck:320). Near-miss positives: a || condition (a crash can take
#   the other branch's pass), a helper the script does not define, and a positive on an EARLIER capture of a
#   reassigned variable.
cat >>"$WORK/vac/test/n_ifand.sh" <<'EOF'
C_OUT="$( "$BIN" --list 2>/dev/null )"
if echo "$C_OUT" | grep -q '<list ' && echo "$C_OUT" | grep -qF '</list>'; then
    ok "the list is whole"
else
    no "the list is cut"
fi
if echo "$C_OUT" | grep -q 'bad'; then
    no "bad present"
else
    ok "bad absent"
fi
EOF
cat >>"$WORK/vac/test/n_elifpos.sh" <<'EOF'
page="$( "$BIN" --list 2>/dev/null | head -1 )"
rows="$( "$BIN" --list 2>/dev/null | grep -c '<r ' )"
if [ "$rows" != "1" ]; then
    no "want one row"
elif printf '%s' "$page" | grep -q 'total="1"'; then
    ok "one row disclosed"
else
    no "no total"
fi
if printf '%s' "$page" | grep -qE ' shown="'; then
    no "a bare shown="
else
    ok "no bare shown="
fi
EOF
cat >>"$WORK/vac/test/n_helper.sh" <<'EOF'
rows(){ printf '%s' "$1" | tr '>' '\n' | grep '<r ' ; }
ODP2="$( "$BIN" --list 2>/dev/null )"
rows "$ODP2" | grep 'kind="dup"' | grep -q 'alpha' \
    && ok "the unrelated group survives" \
    || no "the unrelated group is gone"
printf '%s' "$ODP2" | grep -q 'config-warnings=' && no "a config warning" || ok "no config warning"
EOF
cat >>"$WORK/vac/test/t_orcond.sh" <<'EOF'
OR_OUT="$( "$BIN" --list 2>/dev/null )"
if echo "$OR_OUT" | grep -q '<list ' || echo "$OR_OUT" | grep -q '<empty'; then
    ok "a root"
fi
printf '%s' "$OR_OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/t_undefhelper.sh" <<'EOF'
UH="$( "$BIN" --list 2>/dev/null )"
rowsx "$UH" | grep -q 'alpha' && ok "alpha" || no "no alpha"
printf '%s' "$UH" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/t_reassign.sh" <<'EOF'
RA="$( "$BIN" --list 2>/dev/null )"
if echo "$RA" | grep -q '<list ' && echo "$RA" | grep -q '</list>'; then
    ok "the first list is whole"
fi
RA="$( "$BIN" --list --other 2>/dev/null )"
printf '%s' "$RA" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vac/test/t_fileredirect.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/exp.xml" 2>/dev/null
grep -q 'secret' "$TMPDIR/exp.xml" && no "the secret leaked" || ok "no secret"
EOF
fx_run vac
L="vacuous-assert (bash)"
for f in t_var t_pipe t_pipefail t_if t_cont t_neg t_names t_setepipe t_derived; do
    ds_has_p "$L" vacuous-assert "test/$f.sh" minor
done
ds_has   "$L" vacuous-assert chk_local minor
ds_has   "$L" vacuous-assert absent_unchecked new-symbol
ds_has_p "$L" vacuous-assert test/t_new.sh new-symbol
ds_none  "$L" absent "the capture's failure is handled (|| { no; return; }) — and the function is untouched"
ds_none_p "$L" test/n_rc.sh       "the capture's rc is checked before the absence"
ds_none_p "$L" test/n_orno.sh     "|| no on the capture"
ds_none_p "$L" test/n_presence.sh "a presence check before the absence"
ds_none_p "$L" test/n_positive.sh "a positive assertion on the same output first"
ds_none_p "$L" test/n_polarity.sh "a match is the PASS branch: a crash fails"
ds_none_p "$L" test/n_literal.sh  "the producer is a literal, not a command"
ds_none_p "$L" test/n_comment.sh  "a commented-out shape is not code"
ds_none_p "$L" test/n_legacy.sh   "a vacuous line the change did not introduce"
ds_none_p "$L" test/n_ifok.sh     "the if checks the rc in its condition"
ds_none_p "$L" scripts/build.sh   "not a test-script path: the kind is scoped to gate scripts"
ds_none  "$L" absent_checked      "a NEW function whose capture failure is handled (|| { no; return; })"
ds_none_p "$L" test/n_posafter.sh "a positive assertion on the same capture AFTER the absence fails on a crash"
ds_none_p "$L" test/n_nestif.sh   "the absence is nested in an if that requires content of the same capture"
ds_none_p "$L" test/n_case.sh     "the absence is nested in a case arm that requires content of the same capture"
ds_none_p "$L" test/n_casealone.sh "a case pattern alone on its line (the scanner must not read past it), the absence on the next line"
ds_none_p "$L" test/n_sete.sh     "set -e: a failed plain capture aborts the script"
ds_none_p "$L" test/n_seteuo.sh   "set -euo pipefail: a failed plain capture aborts the script"
ds_none_p "$L" test/n_derivedguard.sh "a presence test on a variable DERIVED from the capture requires the capture's text"
ds_none_p "$L" test/n_bracegroup.sh "a requirement inside a { …; } group on the same capture"
ds_none_p "$L" test/n_elif.sh     "an elif chain: a crash takes the final else (a failure), not a pass"
ds_none_p "$L" test/n_ifand.sh    "a positive on the same capture in an if condition of &&-joined greps guards it (rv §1c, wrapverbscheck:271)"
ds_none_p "$L" test/n_elifpos.sh  "a positive on the same capture in an elif condition guards it (rv §1c, ensemblecheck:371)"
ds_none_p "$L" test/n_helper.sh   "a positive on the same capture through a script-defined function guards it (rv §1c, qddialscheck:323)"
#   QD-VA-FORMS (2026-11-19): the three former floors are positives now — a filter over a file the run wrote
#   (t_filepipe), a capture through a script-defined wrapper (t_wrapper), an absence read off a FILE a run
#   redirected into (t_fileredirect; redactcheck:81 was the shape).
for f in t_orcond t_undefhelper t_reassign t_filepipe t_wrapper t_fileredirect; do
    ds_has_p "$L" vacuous-assert "test/$f.sh" minor
done
gating_split "$L" 0

# ── 4b) VACUOUS-ASSERT FORMS (QD-VA-FORMS): the status-dataflow walk on the B43 matcher's port ──────────────────
#   One status model (src/shstatus.h = test/lib/exitstatus.py, held equal by gateexitcheck H4): a run whose status
#   nothing reads may fail silently, and its text is then EMPTY. Positives, one per form: an absence read off a file
#   the run redirected into; `|| no` after a pipe without pipefail (it reads the last stage); a wrapper whose status
#   is dropped; a cmp parity of two failed runs' files; a FAIL reporter inside $( ) (the flag dies with the
#   subshell); rc=$? only echoed; `| head -1 || fallback`; a text kept in a loop; a capture of a wrapper call. Each
#   negative is a positive twin with the status read or the text guarded; the twin's row is the premise that the
#   form is read, so the arm counts its pairs and fails short of all. The last five are census false positives
#   fixed in this lane (the site in parentheses).
fx_init vaf
mkdir -p "$WORK/vaf/test"
for f in t_redir t_nopipefail t_wrapdrop t_parity t_lostflag t_rcunread t_headfallback t_ungated t_callnorc n_pipefail n_redirrc n_redirorfail n_wrapchecked n_parityguard n_rcread n_rccondreassign n_rcbranches n_headtrue n_presencegated n_callrc n_sqsub; do
    printf '%s' "$VHDR" >"$WORK/vaf/test/$f.sh"
done
fx_commit vaf
cat >>"$WORK/vaf/test/t_redir.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/o.txt" 2>/dev/null
grep -q 'bad' "$TMPDIR/o.txt" && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vaf/test/t_nopipefail.sh" <<'EOF'
"$BIN" --list 2>/dev/null | sed 's/x/y/' >"$TMPDIR/o.txt" || no "the list run failed"
grep -q 'bad' "$TMPDIR/o.txt" && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vaf/test/t_wrapdrop.sh" <<'EOF'
runit(){ "$BIN" "$@" 2>/dev/null; }
runit --list >"$TMPDIR/o.txt"
grep -q 'bad' "$TMPDIR/o.txt" && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vaf/test/t_parity.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/a.txt" 2>/dev/null
"$BIN" --list >"$TMPDIR/b.txt" 2>/dev/null
cmp -s "$TMPDIR/a.txt" "$TMPDIR/b.txt" && ok "deterministic" || no "nondeterministic"
EOF
cat >>"$WORK/vaf/test/t_lostflag.sh" <<'EOF'
ask(){ local o; o="$( "$BIN" --list 2>/dev/null )" || { no "the list run failed"; return 0; }; printf '%s' "$o"; }
A="$( ask )"
printf '%s' "$A" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vaf/test/t_rcunread.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"; rc=$?
echo "the list run exited $rc"
printf '%s' "$OUT" | grep -q '<list' && ok "a list" || no "no list"
EOF
cat >>"$WORK/vaf/test/t_headfallback.sh" <<'EOF'
FIRST="$( "$BIN" --list 2>/dev/null | head -1 || echo 'no output' )"
case "$FIRST" in '<list'*) ok "a list first" ;; *) no "first line: $FIRST" ;; esac
EOF
cat >>"$WORK/vaf/test/t_ungated.sh" <<'EOF'
KEEP=""; HIT=""
for n in 1 2 3; do
    o="$( "$BIN" --list --n=$n 2>/dev/null )"
    HIT="$n"; KEEP="$o"
done
if [ -z "$HIT" ]; then
    no "no run"
else
    printf '%s' "$KEEP" | grep -q 'bad' && no "bad present" || ok "bad absent"
fi
EOF
cat >>"$WORK/vaf/test/t_callnorc.sh" <<'EOF'
run_hook(){ printf '%s' "$1" | bash "$HOOK"; }
OUT="$( run_hook '{}' )"
if [ -z "$OUT" ]; then ok "silent"; else no "fired: $OUT"; fi
EOF
cat >>"$WORK/vaf/test/n_pipefail.sh" <<'EOF'
set -o pipefail
"$BIN" --list 2>/dev/null | sed 's/x/y/' >"$TMPDIR/o.txt" || no "the list run failed"
grep -q 'bad' "$TMPDIR/o.txt" && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vaf/test/n_redirrc.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/o.txt" 2>/dev/null; rc=$?
[ "$rc" = 0 ] || no "the list run failed (rc=$rc)"
grep -q 'bad' "$TMPDIR/o.txt" && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vaf/test/n_redirorfail.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/o.txt" 2>/dev/null || no "the list run failed"
grep -q 'bad' "$TMPDIR/o.txt" && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vaf/test/n_wrapchecked.sh" <<'EOF'
runit(){ "$BIN" "$@" 2>/dev/null; }
runit --list >"$TMPDIR/o.txt" || no "the list run failed"
grep -q 'bad' "$TMPDIR/o.txt" && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/vaf/test/n_parityguard.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/a.txt" 2>/dev/null
"$BIN" --list >"$TMPDIR/b.txt" 2>/dev/null
[ -s "$TMPDIR/a.txt" ] && [ -s "$TMPDIR/b.txt" ] || no "a run printed nothing"
cmp -s "$TMPDIR/a.txt" "$TMPDIR/b.txt" && ok "deterministic" || no "nondeterministic"
EOF
cat >>"$WORK/vaf/test/n_rcread.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"; rc=$?
[ "$rc" = 0 ] || no "the list run exited $rc"
printf '%s' "$OUT" | grep -q '<list' && ok "a list" || no "no list"
EOF
cat >>"$WORK/vaf/test/n_rccondreassign.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/v" 2>&1; prc=$?
"$BIN" --other >>"$TMPDIR/v" 2>&1 || prc=1
[ "$prc" = 0 ] && ok "both ran" || no "a run failed"
EOF
cat >>"$WORK/vaf/test/n_rcbranches.sh" <<'EOF'
if [ -n "${WIDE:-}" ]; then
    OUT="$( "$BIN" --list --wide 2>/dev/null )"; rc=$?
else
    OUT="$( "$BIN" --list 2>/dev/null )"; rc=$?
fi
[ "$rc" = 0 ] && printf '%s' "$OUT" | grep -q '<list' && ok "a list" || no "rc=$rc or no list"
EOF
cat >>"$WORK/vaf/test/n_headtrue.sh" <<'EOF'
FIRST="$( "$BIN" --list 2>/dev/null | head -1 || true )"
case "$FIRST" in '<list'*) ok "a list first" ;; *) no "first line: $FIRST" ;; esac
EOF
cat >>"$WORK/vaf/test/n_presencegated.sh" <<'EOF'
KEEP=""; HIT=""
for n in 1 2 3; do
    o="$( "$BIN" --list --n=$n 2>/dev/null )"
    if printf '%s' "$o" | grep -q '<list'; then HIT="$n"; KEEP="$o"; break; fi
done
if [ -z "$HIT" ]; then
    no "no run printed a list"
else
    printf '%s' "$KEEP" | grep -q 'bad' && no "bad present" || ok "bad absent"
fi
EOF
cat >>"$WORK/vaf/test/n_callrc.sh" <<'EOF'
run_hook(){ printf '%s' "$1" | bash "$HOOK"; }
OUT="$( run_hook '{}' )"; RC=$?
if [ "$RC" -eq 0 ]; then ok "exit 0"; else no "exit was $RC"; fi
if [ -z "$OUT" ]; then ok "silent"; else no "fired: $OUT"; fi
EOF
cat >>"$WORK/vaf/test/n_sqsub.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/u.xml" 2>/dev/null
OFF="$( grep -bo '<r ' "$TMPDIR/u.xml" | head -1 | cut -d: -f1 )"
if [ -z "$OFF" ]; then no "no row"; fi
grep -q 'note=' "$TMPDIR/u.xml" && no "note present" || ok "no note"
EOF
fx_run vaf
L="vacuous-assert forms"
for f in t_redir t_nopipefail t_wrapdrop t_parity t_lostflag t_rcunread t_headfallback t_ungated t_callnorc; do
    ds_has_p "$L" vacuous-assert "test/$f.sh" minor
done
vpairs=0
vpair(){  # NEG TWIN WHY — the negative prints no row, and its positive twin's row proves the form was read
    [ "$QD_OK" = 1 ] || { no "$L: cannot read an absence in $1 off a failed run"; return; }
    if [ -z "$( ds_any_p "test/$2.sh" )" ]; then no "$L: $1: the premise twin $2 printed no row, so its absence proves nothing"; return; fi
    ds_none_p "$L" "test/$1.sh" "$3; twin $2 fires"
    [ -z "$( ds_any_p "test/$1.sh" )" ] && vpairs=$(( vpairs + 1 ))
}
vpair n_pipefail t_nopipefail "set -o pipefail: the || after the pipe reads the run's status"
vpair n_redirrc t_redir "rc=\$? after the redirected run is compared"
vpair n_redirorfail t_redir "|| no on the redirected run"
vpair n_wrapchecked t_wrapdrop "the wrapper call's status is read (|| no)"
vpair n_parityguard t_parity "[ -s ] on both files guards the parity"
vpair n_rcread t_rcunread "the captured rc is compared"
vpair n_rccondreassign t_rcunread "a conditional \`|| prc=1\` keeps the capture live until its test (pincensuscheck:414)"
vpair n_rcbranches t_rcunread "rc=\$? captured in both arms of an if, tested after fi: the else arm never overwrites the then arm (qualitycheck:231)"
vpair n_headtrue t_headfallback "\`|| true\` is no fallback"
vpair n_presencegated t_ungated "the text is assigned only behind a presence check on it (prcontextcheck:226)"
vpair n_callrc t_callnorc "rc=\$? of the wrapper call is compared (hookcheck:345)"
vpair n_sqsub t_redir "a single-quoted pattern inside \"\$( )\" is a word, not a < redirect (expandbodyfirstcheck:122)"
[ "$vpairs" = 12 ] && ok "$L: all $vpairs negative arms print 0 rows beside a firing twin" \
    || no "$L: $vpairs of 12 negative arms passed beside a firing twin (want all; zero means nothing was judged)"
gating_split "$L" 0

DS_NONE_SKIP=""

# ── 4c) UNCHECKED-STATUS (QD-UNCHECKED-STATUS): a dropped I/O or child status, C/C++ and Python ─────────────────
#   A call whose return IS the status (pclose, rename, write, system, fflush; fclose / close of a stream or descriptor
#   the function wrote; waitpid with the child's status dropped too; Python subprocess.run with no check=,
#   subprocess.call, os.system) made where the value reaches nothing. Every function exists at the baseline with an
#   empty body and the edit adds the call, so a row is preexisting-worse and must STILL be sev="minor" (report-only).
#   p= is the SITE's line (not the definition's) and call= names the call. Each negative is a positive's twin with
#   the status read, cast to (void), returned, tested, or the stream/descriptor not written; the arm counts the twins
#   whose positive fired and fails short of all of them (an arm whose premise did not fire proves nothing).
fx_init ucs
UC_FNS_C="p_pclose p_rename p_write p_system p_fflush p_fclose p_close p_waitpid p_label p_append n_void n_assign n_return n_cond n_fclose_read n_close_unwritten n_waitpid_read n_fflush_stderr n_member n_helper n_fclose_failed n_fflush_stdout"
UC_FNS_PY="p_run p_call p_system p_stdout p_bound p_bare p_alias n_check n_check_false n_rc n_return n_cond n_kwargs n_underscore n_rc_attr n_bound_returned"
{ printf '#include <stdio.h>\n'; for f in $UC_FNS_C; do printf 'void %s( int fd, FILE* p ) { }\n' "$f"; done; } >"$WORK/ucs/a.c"
{ printf 'import os\nimport subprocess\n'; for f in $UC_FNS_PY; do printf 'def %s(cmd):\n    return None\n' "$f"; done; } >"$WORK/ucs/t.py"
printf 'void cpp_base( int fd ) { }\nvoid cpp_os( int fd ) { }\nvoid cpp_multi( int fd ) { }\n' >"$WORK/ucs/b.cpp"
fx_commit ucs
cat >"$WORK/ucs/a.c" <<'EOF'
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/wait.h>
void p_pclose( int fd, FILE* p ) { pclose( p ); }
void p_rename( int fd, FILE* p ) { rename( "a", "b" ); }
void p_write( int fd, FILE* p ) { write( fd, "x", 1 ); }
void p_system( int fd, FILE* p ) { if( fd ) system( "ls" ); }
void p_fflush( int fd, FILE* p ) { fflush( p ); }
void p_fclose( int fd, FILE* p ) { FILE* f = fopen( "o", "w" ); fputs( "x", f ); fclose( f ); }
void p_close( int fd, FILE* p ) { if( write( fd, "x", 1 ) < 0 ) { return; } close( fd ); }
void p_waitpid( int fd, FILE* p ) { waitpid( fd, NULL, 0 ); }
void p_label( int fd, FILE* p ) { if( !p ) goto out; out: pclose( p ); }
void p_append( int fd, FILE* p ) { FILE* f = fopen( "o", "a" ); fclose( f ); }
void n_void( int fd, FILE* p ) { (void)pclose( p ); }
void n_assign( int fd, FILE* p ) { int rc = rename( "a", "b" ); if( rc ) { return; } }
int n_return( int fd, FILE* p ) { return write( fd, "x", 1 ); }
void n_cond( int fd, FILE* p ) { if( system( "ls" ) != 0 ) { return; } }
void n_fclose_read( int fd, FILE* p ) { FILE* f = fopen( "o", "r" ); fclose( f ); }
void n_close_unwritten( int fd, FILE* p ) { int w = open( "/dev/null", O_RDWR ); close( w ); }
void n_waitpid_read( int fd, FILE* p ) { int st; waitpid( fd, &st, 0 ); if( WIFEXITED( st ) ) { return; } }
void n_fflush_stderr( int fd, FILE* p ) { fflush( stderr ); }
void n_member( int fd, FILE* p ) { struct { void ( *pclose )( FILE* ); } s; s.pclose( p ); }
static int xclose( FILE* p ) { return pclose( p ); }
void n_helper( int fd, FILE* p ) { if( xclose( p ) ) { return; } }
void n_fclose_failed( int fd, FILE* p ) { if( fwrite( "x", 1, 1, p ) != 1 ) { fclose( p ); return; } if( fclose( p ) ) { return; } }
void n_fflush_stdout( int fd, FILE* p ) { fflush( stdout ); }
EOF
cat >"$WORK/ucs/b.cpp" <<'EOF'
#include <cstdio>
#include <cstdlib>
namespace pool { int close( int ); }
void cpp_base( int fd ) { std::system( "ls" ); }
void cpp_ns( int fd ) { pool::close( fd ); }
void cpp_cast( int fd ) { static_cast<void>( std::system( "ls" ) ); }
namespace rw::os { int pclose( FILE* ); }
void cpp_os( int fd ) { rw::os::pclose( nullptr ); }
void cpp_multi( int fd )
{
    std::system( "a" );
    std::system( "b" );
    std::system( "c" );
    std::system( "d" );
}
EOF
cat >"$WORK/ucs/t.py" <<'EOF'
import os
import subprocess
import subprocess as sp
from subprocess import call as pcall
def p_run(cmd):
    subprocess.run(cmd)
def p_call(cmd):
    subprocess.call(cmd)
def p_system(cmd):
    os.system(cmd)
def p_stdout(cmd):
    return subprocess.run(cmd, capture_output=True, text=True).stdout
def p_bound(cmd):
    r = subprocess.run(cmd, capture_output=True)
    print(r.stdout)
def p_bare(cmd):
    pcall(cmd)
def p_alias(cmd):
    if cmd: sp.run(cmd)
def n_check(cmd):
    subprocess.run(cmd, check=True)
def n_check_false(cmd):
    subprocess.run(cmd, check=False)
def n_rc(cmd):
    r = subprocess.run(cmd)
    if r.returncode != 0:
        raise SystemExit(1)
def n_return(cmd):
    return subprocess.run(cmd)
def n_cond(cmd):
    if subprocess.call(cmd) != 0:
        raise SystemExit(1)
def n_kwargs(cmd, **kw):
    subprocess.run(cmd, **kw)
def n_underscore(cmd):
    _ = os.system(cmd)
def n_rc_attr(cmd):
    return subprocess.run(cmd).returncode
def n_bound_returned(cmd):
    r = subprocess.run(cmd, capture_output=True)
    print(r.stdout)
    return r
EOF
L="unchecked-status"
fx_run ucs
uc_row(){ ds_rows | grep 'defect="unchecked-status"' | grep " sym=\"$1\"" | grep " p=\"$2:"; }   # SYM PATH
uc_has(){    # SYM PATH LINE CALL — one minor row, p= at the SITE's line, call= the call
    local row; row="$( uc_row "$1" "$2" )"
    if [ -z "$row" ]; then no "$L: no unchecked-status row on $1 ($2)"; return 1; fi
    [ "$( printf '%s\n' "$row" | wc -l | tr -d ' ' )" = 1 ] || { no "$L: more than one unchecked-status row on $1 ($2): $row"; return 1; }
    ds_judge "$L: $1 ($2)" "$row" minor
    if printf '%s' "$row" | grep -q " p=\"$2:$3\""; then ok "$L: $1 p=$2:$3 (the site's line)"; else no "$L: $1 p= should be the site $2:$3: $row"; fi
    if printf '%s' "$row" | grep -q " call=\"$4\""; then ok "$L: $1 call=$4"; else no "$L: $1 call= should be $4: $row"; fi
    return 0
}
uc_none(){   # SYM PATH WHY
    [ "$QD_OK" = 1 ] || { no "$L: cannot read an absence on $1 off a failed run"; return; }
    local row; row="$( uc_row "$1" "$2" )"
    if [ -z "$row" ]; then ok "$L: no unchecked-status row on $1 ($3)"; else no "$L: false positive on $1 ($3): $row"; fi
}
if [ "$QD_OK" = 1 ]; then
    uc_has p_pclose a.c 5 pclose; uc_has p_rename a.c 6 rename; uc_has p_write a.c 7 write; uc_has p_system a.c 8 system
    uc_has p_fflush a.c 9 fflush; uc_has p_fclose a.c 10 fclose; uc_has p_close a.c 11 close; uc_has p_waitpid a.c 12 waitpid
    uc_has p_label a.c 13 pclose; uc_has p_append a.c 14 fclose; uc_has cpp_base b.cpp 4 system; uc_has cpp_os b.cpp 8 pclose
    uc_has cpp_multi b.cpp 11 system   # four sites: p= is the EARLIEST line, not the first in site-identity order
    ds_wasnow "$L" unchecked-status cpp_multi 0 4
    uc_has p_run t.py 6 subprocess.run; uc_has p_call t.py 8 subprocess.call; uc_has p_system t.py 10 os.system
    uc_has p_stdout t.py 12 subprocess.run; uc_has p_bound t.py 14 subprocess.run; uc_has p_bare t.py 17 subprocess.call
    uc_has p_alias t.py 19 subprocess.run
    #   the twins: NEGATIVE [premise POSITIVE] — the positive's row above is what makes the negative's silence mean something
    seen=0; pairs=0
    for pair in "n_void:p_pclose:a.c:(void) is a stated decision" "n_assign:p_rename:a.c:assigned and compared" \
                "n_return:p_write:a.c:the value is returned" "n_cond:p_system:a.c:used in a condition" \
                "n_fclose_read:p_fclose:a.c:a read stream's close loses nothing" "n_close_unwritten:p_close:a.c:opened for writing (/dev/null), never written" \
                "n_fclose_failed:p_fclose:a.c:the cleanup close in a failed-write branch" "n_fflush_stdout:p_fflush:a.c:a flush of stdout is not judged" \
                "n_waitpid_read:p_waitpid:a.c:the child's status is read" "n_fflush_stderr:p_fflush:a.c:a failed flush of stderr has nowhere to go" \
                "n_member:p_pclose:a.c:a member named pclose is not libc's" "xclose:p_pclose:a.c:a helper that returns the status" \
                "n_helper:p_pclose:a.c:a helper call whose status is read" \
                "cpp_ns:cpp_base:b.cpp:another namespace's close" "cpp_cast:cpp_base:b.cpp:static_cast<void> is a stated decision" \
                "n_check:p_run:t.py:check=True" "n_check_false:p_run:t.py:check=False is a stated decision" \
                "n_rc:p_bound:t.py:returncode is read" "n_return:p_run:t.py:the result is returned" \
                "n_cond:p_call:t.py:used in a condition" "n_kwargs:p_run:t.py:**kwargs may carry check=" \
                "n_underscore:p_system:t.py:bound to _" "n_rc_attr:p_stdout:t.py:.returncode read off the call" \
                "n_bound_returned:p_bound:t.py:the bound result is returned"; do
        neg="${pair%%:*}"; rest="${pair#*:}"; pos="${rest%%:*}"; rest="${rest#*:}"; path="${rest%%:*}"; why="${rest#*:}"
        pairs=$(( pairs + 1 ))
        [ -n "$( uc_row "$pos" "$path" )" ] && seen=$(( seen + 1 ))
        uc_none "$neg" "$path" "$why"
    done
    if [ "$seen" = "$pairs" ] && [ "$pairs" -gt 0 ]; then ok "$L: every negative's positive twin fired ($seen/$pairs): each silence is read off a shape the scanner sees"
    else no "$L: only $seen/$pairs negatives' positive twins fired — a silent negative proves nothing without its twin"; fi
    #   never gating: the report-only facet carries no gating= even on a preexisting symbol
    if ds_rows | grep 'defect="unchecked-status"' | grep -q 'gating='; then no "$L: an unchecked-status row gates: $( ds_rows | grep 'defect="unchecked-status"' | grep 'gating=' | head -1 )"
    else ok "$L: no unchecked-status row gates ($( ds_rows | grep -c 'defect="unchecked-status"' ) rows)"; fi
fi
#   the legend: unchecked-status and call= are defined on an answer that carries the row, and only there
ULEG="$( cd "$WORK/ucs" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"; xrc=$?   # 0 or 2: the run completed
if [ "$xrc" -le 2 ] && printf '%s' "$ULEG" | grep -q 'unchecked-status: a call whose return' && printf '%s' "$ULEG" | grep -q 'call= the call'; then ok "$L: the full legend defines unchecked-status and call="
else no "$L: the full legend does not define unchecked-status / call="; fi
UCLEG="$( cd "$WORK/ucs" && "$BIN" . --quality-delta --no-cache --legend=compact 2>/dev/null )"; xrc=$?
if [ "$xrc" -le 2 ] && printf '%s' "$UCLEG" | grep -q 'r call=: the call an unchecked-status row'; then ok "$L: the compact legend defines r call="; else no "$L: the compact legend does not define r call="; fi
FLEG="$( cd "$WORK/fmt_cpp" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"; xrc=$?
if [ "$xrc" -le 2 ] && printf '%s' "$FLEG" | grep -q '<quality-delta ' && ! printf '%s' "$FLEG" | grep -q 'unchecked-status: a call whose return'; then ok "$L: an answer with no unchecked-status row carries no unchecked-status legend"
else no "$L: the unchecked-status legend rides on an answer without the row (or the run failed)"; fi
#   the JSON twin carries call= too
UJ="$( cd "$WORK/ucs" && "$BIN" . --quality-delta --no-cache --json 2>/dev/null )"; xrc=$?
if [ "$xrc" -le 2 ] && printf '%s' "$UJ" | grep -q '"defect":"unchecked-status"' && printf '%s' "$UJ" | grep -q '"call":"pclose"'; then ok "$L: --json rows carry defect=unchecked-status and call"
else no "$L: --json rows do not carry the unchecked-status facet and call"; fi
#   recall replay, reversed: a fix that checked the status, read backwards (FIX..FIX^), adds the discard back
fx_init ucfix
printf '#include <stdio.h>\nint run( FILE* p ) { return pclose( p ) != 0; }\n' >"$WORK/ucfix/r.c"
printf 'import subprocess\ndef run(cmd):\n    subprocess.run(cmd, check=True)\n' >"$WORK/ucfix/r.py"
fx_commit ucfix
( cd "$WORK/ucfix" && printf '#include <stdio.h>\nint run( FILE* p ) { pclose( p ); return 0; }\n' >r.c \
  && printf 'import subprocess\ndef run(cmd):\n    subprocess.run(cmd)\n' >r.py && git add -A >/dev/null 2>&1 && git commit -qm "drop the checks" >/dev/null 2>&1 ) || no "$L: the recall fixture's second commit failed"
fx_run_ref ucfix HEAD^..HEAD
if [ "$QD_OK" = 1 ]; then
    n="$( ds_rows | grep 'defect="unchecked-status"' | grep -c ' sym="run"' )"
    if [ "$n" = 2 ]; then ok "$L: the range that dropped both checks prints both rows (C and Python)"; else no "$L: the range that dropped both checks printed $n unchecked-status rows, want 2"; fi
fi
fx_run_ref ucfix HEAD..HEAD^
if [ "$QD_OK" = 1 ]; then
    n="$( ds_rows | grep -c 'defect="unchecked-status"' )"
    if [ "$n" = 0 ]; then ok "$L: the fixing direction prints no unchecked-status row"; else no "$L: the fixing direction printed $n unchecked-status rows"; fi
fi

# ── 4d) UNHANDLED-ARM (QD-UNHANDLED-ARM): a classifier over a closed set with no outcome for a value it does not name ──
#   C/C++: a switch with no default: over an in-tree enum that decides a value and leaves an owed enumerator out (the
#   enum lives in a header the switch's file does not define); shell: a case with no *) arm ending its function with
#   return/echo arms, or setting one name read after esac; Python: an if/elif chain or a match ending a value-returning
#   function with no else. Every function exists at the baseline with an empty body and the edit adds the classifier,
#   so a row is preexisting-worse and must STILL be sev="minor". p= is the SITE's line, why= what is left out. Each
#   negative is a positive's twin with a default / *) / else, full coverage, a stated omission, nothing decided, an
#   undecidable set (an int switch, an #if, a foreign enum) or generated code; the arm counts the twins whose positive
#   fired and fails short of all of them.
fx_init uas
mkdir -p "$WORK/uas/tools"
cat >"$WORK/uas/k.h" <<'EOF'
#pragma once
enum class Kind : unsigned char { Fn, Var, Type, Macro, kKindCount };
enum Color { RED, GREEN, BLUE, COLOR_DEFAULT = BLUE };
typedef enum { M_A, M_B, M_C } Mode;
enum class Cond {
    A,
#ifdef X
    B,
#endif
    C };
EOF
UA_CPP="p_missing p_assign p_full_alias n_default n_full n_void n_comment n_named n_int n_cond n_ifdef"
{ printf '#include "k.h"\nvoid f(); void g();\n'; for f in $UA_CPP; do printf 'int %s( int k ) { return 0; }\n' "$f"; done; } >"$WORK/uas/a.cpp"
printf '#include "k.h"\nint p_typedef( int m ) { return 0; }\n' >"$WORK/uas/m.c"
printf '// Code generated by mkswitch. DO NOT EDIT.\n#include "k.h"\nint n_generated( int k ) { return 0; }\n' >"$WORK/uas/gen.cpp"
UA_PY="p_literal p_enum p_match p_in n_else n_wild n_trailing n_full_enum n_none n_optional n_void n_mixed n_foreign"
{ printf 'import enum\nfrom typing import Optional\nclass Shade(enum.Enum):\n    LIGHT = 1\n    DARK = 2\n    DIM = 3\n    GLOOM = DARK\n'
  for f in $UA_PY; do printf 'def %s(kind, other=None):\n    return 0\n' "$f"; done; } >"$WORK/uas/t.py"
UA_SH="p_ret p_echo p_assign n_star n_trailing n_default n_unread n_dispatch"
{ printf '#!/bin/bash\n'; for f in $UA_SH; do printf '%s() {\n    :\n}\n' "$f"; done; } >"$WORK/uas/tools/s.sh"
fx_commit uas
cat >"$WORK/uas/a.cpp" <<'EOF'
#include "k.h"
void f(); void g();
const char* p_missing( Kind k ) { switch( k ) { case Kind::Fn: return "fn"; case Kind::Var: return "var"; } return "?"; }
int p_assign( Color c ) { int v = 0; switch( c ) { case RED: v = 1; break; case GREEN: v = 2; break; } return v; }
int p_full_alias( Color c ) { switch( c ) { case RED: return 1; case GREEN: return 2; } return 0; }
const char* n_default( Kind k ) { switch( k ) { case Kind::Fn: return "fn"; case Kind::Var: return "var"; default: return "?"; } }
const char* n_full( Kind k ) { switch( k ) { case Kind::Fn: return "a"; case Kind::Var: return "b"; case Kind::Type: return "c"; case Kind::Macro: return "d"; } return "?"; }
void n_void( Kind k ) { switch( k ) { case Kind::Fn: f(); break; case Kind::Var: g(); break; } }
const char* n_comment( Kind k ) { switch( k ) { case Kind::Fn: return "fn"; case Kind::Var: return "var"; /* the rest fall through to the generic tag */ } return "?"; }
const char* n_named( Kind k ) { switch( k ) { case Kind::Fn: return "fn"; case Kind::Var: return "var"; // Type and Macro carry no tag
  } return "?"; }
int n_int( int x ) { switch( x ) { case 1: return 2; case 3: return 4; } return 0; }
int n_cond( Cond c ) { switch( c ) { case Cond::A: return 1; } return 0; }
int n_ifdef( Kind k ) { switch( k ) { case Kind::Fn: return 1;
#ifdef Y
  case Kind::Var: return 2;
#endif
  } return 0; }
EOF
# p_full_alias names RED and GREEN only: BLUE is owed (COLOR_DEFAULT is an alias of it); its twin n_alias below covers BLUE
cat >>"$WORK/uas/a.cpp" <<'EOF'
int n_alias( Color c ) { switch( c ) { case RED: return 1; case GREEN: return 2; case BLUE: return 3; } return 0; }
EOF
printf '#include "k.h"\nint p_typedef( Mode m ) { switch( m ) { case M_A: return 1; case M_B: return 2; } return 0; }\n' >"$WORK/uas/m.c"
printf '// Code generated by mkswitch. DO NOT EDIT.\n#include "k.h"\nconst char* n_generated( Kind k ) { switch( k ) { case Kind::Fn: return "fn"; case Kind::Var: return "var"; } return "?"; }\n' >"$WORK/uas/gen.cpp"
cat >"$WORK/uas/t.py" <<'EOF'
import enum
from typing import Optional
class Shade(enum.Enum):
    LIGHT = 1
    DARK = 2
    DIM = 3
    GLOOM = DARK
def p_literal(kind, other=None):
    if kind == "a":
        return 1
    elif kind == "b":
        return 2
def p_enum(kind, other=None):
    if kind == Shade.LIGHT:
        return "l"
    elif kind is Shade.DARK:
        return "d"
def p_match(kind, other=None):
    match kind:
        case "x" | "y":
            return 1
        case "z":
            return 2
def p_in(kind, other=None):
    if kind in ("a", "b"):
        return 1
    elif kind == "c": return 2
def n_else(kind, other=None):
    if kind == "a":
        return 1
    elif kind == "b":
        return 2
    else:
        return 3
def n_wild(kind, other=None):
    match kind:
        case "x":
            return 1
        case "y":
            return 2
        case _:
            return 3
def n_trailing(kind, other=None):
    if kind == "a":
        return 1
    elif kind == "b":
        return 2
    return 0
def n_full_enum(kind, other=None):
    if kind == Shade.LIGHT:
        return "l"
    elif kind == Shade.DARK:
        return "d"
    elif kind == Shade.DIM:
        return "m"
def n_none(kind, other=None):
    if kind == "x":
        return None
    if kind == "a":
        return 1
    elif kind == "b":
        return 2
def n_optional(kind, other=None) -> Optional[int]:
    if kind == "a":
        return 1
    elif kind == "b":
        return 2
def n_void(kind, other=None):
    if kind == "a":
        print(1)
    elif kind == "b":
        print(2)
def n_mixed(kind, other=None):
    if kind == "a":
        return 1
    elif other == "b":
        return 2
def n_foreign(kind, other=None):
    if kind == Other.A:
        return 1
    elif kind == Other.B:
        return 2
EOF
cat >"$WORK/uas/tools/s.sh" <<'EOF'
#!/bin/bash
p_ret() {
    case "$1" in
        y|yes) return 0 ;;
        n|no) return 1 ;;
    esac
}
p_echo() {
    case "$1" in
        a) echo alpha ;;
        b) echo beta ;;
    esac
}
p_assign() {
    case "$1" in
        a) mode=fast ;;
        b) mode=slow ;;
    esac
    run "$mode"
}
n_star() {
    case "$1" in
        y) return 0 ;;
        *) return 1 ;;
    esac
}
n_trailing() {
    case "$1" in
        y) return 0 ;;
        n) return 1 ;;
    esac
    return 2
}
n_default() {
    level=info
    case "$1" in
        -v) level=debug ;;
        -q) level=warn ;;
    esac
    echo "$level"
}
n_unread() {
    case "$1" in
        a) tmpx=1 ;;
        b) tmpx=2 ;;
    esac
}
n_dispatch() {
    case "$1" in
        start) do_start ;;
        stop) do_stop ;;
    esac
}
EOF
L="unhandled-arm"
fx_run uas
ua_row(){ ds_rows | grep 'defect="unhandled-arm"' | grep " sym=\"$1\"" | grep " p=\"$2:"; }   # SYM PATH
ua_has(){    # SYM PATH LINE WHY-SUBSTRING — one minor row, p= at the SITE's line, why= naming what is left out
    local row; row="$( ua_row "$1" "$2" )"
    if [ -z "$row" ]; then no "$L: no unhandled-arm row on $1 ($2)"; return 1; fi
    [ "$( printf '%s\n' "$row" | wc -l | tr -d ' ' )" = 1 ] || { no "$L: more than one unhandled-arm row on $1 ($2): $row"; return 1; }
    ds_judge "$L: $1 ($2)" "$row" minor
    if printf '%s' "$row" | grep -q " p=\"$2:$3\""; then ok "$L: $1 p=$2:$3 (the site's line)"; else no "$L: $1 p= should be the site $2:$3: $row"; fi
    if printf '%s' "$row" | grep -qF " why=\"$4"; then ok "$L: $1 why=$4…"; else no "$L: $1 why= should start '$4': $row"; fi
    return 0
}
ua_none(){   # SYM PATH WHY
    [ "$QD_OK" = 1 ] || { no "$L: cannot read an absence on $1 off a failed run"; return; }
    local row; row="$( ua_row "$1" "$2" )"
    if [ -z "$row" ]; then ok "$L: no unhandled-arm row on $1 ($3)"; else no "$L: false positive on $1 ($3): $row"; fi
}
if [ "$QD_OK" = 1 ]; then
    ua_has p_missing a.cpp 3 'no default: Kind::Macro, Kind::Type not handled'
    ua_has p_assign a.cpp 4 'no default: BLUE not handled'
    ua_has p_full_alias a.cpp 5 'no default: BLUE not handled'
    ua_has p_typedef m.c 2 'no default: M_C not handled'
    ua_has p_literal t.py 9 'no else: returns None for a value other than &quot;a&quot;, &quot;b&quot;'
    ua_has p_enum t.py 14 'no else: returns None for Shade.DIM'
    ua_has p_match t.py 19 'no else: returns None for a value other than &quot;x&quot;, &quot;y&quot;, &quot;z&quot;'
    ua_has p_in t.py 25 'no else: returns None for a value other than &quot;a&quot;, &quot;b&quot;, &quot;c&quot;'
    ua_has p_ret tools/s.sh 3 'no *) arm: an unmatched &quot;$1&quot; returns 0 and prints nothing'
    ua_has p_echo tools/s.sh 9 'no *) arm: an unmatched &quot;$1&quot; returns 0'
    ua_has p_assign tools/s.sh 15 'no *) arm: an unmatched &quot;$1&quot; leaves mode unset'
    #   the twins: NEGATIVE [premise POSITIVE] — the positive's row above is what makes the negative's silence mean something
    seen=0; pairs=0
    for pair in "n_default:p_missing:a.cpp:a default: arm" "n_full:p_missing:a.cpp:every owed enumerator has an arm (kKindCount is a sentinel)" \
                "n_void:p_missing:a.cpp:a void dispatcher decides nothing" "n_comment:p_missing:a.cpp:a comment states the omission" \
                "n_named:p_missing:a.cpp:a comment names the omitted enumerators" "n_int:p_missing:a.cpp:an int switch is no closed set" \
                "n_cond:p_missing:a.cpp:an enum under #ifdef: its enumerators depend on the build" \
                "n_ifdef:p_missing:a.cpp:an #if inside the switch" "n_alias:p_full_alias:a.cpp:COLOR_DEFAULT is an alias, owed no arm" \
                "n_generated:p_missing:gen.cpp:generated code" \
                "n_else:p_literal:t.py:an else" "n_wild:p_match:t.py:case _" "n_trailing:p_literal:t.py:a trailing return" \
                "n_full_enum:p_enum:t.py:every member has an arm (GLOOM is an alias)" "n_none:p_literal:t.py:return None elsewhere states None" \
                "n_optional:p_literal:t.py:an Optional annotation" "n_void:p_literal:t.py:no arm returns a value" \
                "n_mixed:p_literal:t.py:two subjects: no closed set" "n_foreign:p_enum:t.py:an enum this file does not define" \
                "n_star:p_ret:tools/s.sh:a *) arm" "n_trailing:p_ret:tools/s.sh:a command after esac" \
                "n_default:p_assign:tools/s.sh:the name has a default before the case" "n_unread:p_assign:tools/s.sh:nothing reads the name" \
                "n_dispatch:p_echo:tools/s.sh:the arms run commands: no result"; do
        neg="${pair%%:*}"; rest="${pair#*:}"; pos="${rest%%:*}"; rest="${rest#*:}"; path="${rest%%:*}"; why="${rest#*:}"
        pairs=$(( pairs + 1 ))
        twin_path="$path"; [ "$path" = gen.cpp ] && twin_path=a.cpp   # the generated negative's twin is the hand-written a.cpp
        [ -n "$( ua_row "$pos" "$twin_path" )" ] && seen=$(( seen + 1 ))
        ua_none "$neg" "$path" "$why"
    done
    if [ "$seen" = "$pairs" ] && [ "$pairs" -gt 0 ]; then ok "$L: every negative's positive twin fired ($seen/$pairs): each silence is read off a shape the scanner sees"
    else no "$L: only $seen/$pairs negatives' positive twins fired — a silent negative proves nothing without its twin"; fi
    if ds_rows | grep 'defect="unhandled-arm"' | grep -q 'gating='; then no "$L: an unhandled-arm row gates: $( ds_rows | grep 'defect="unhandled-arm"' | grep 'gating=' | head -1 )"
    else ok "$L: no unhandled-arm row gates ($( ds_rows | grep -c 'defect="unhandled-arm"' ) rows)"; fi
fi
#   the legend: unhandled-arm and why= are defined on an answer that carries the row, and only there
ULEG="$( cd "$WORK/uas" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"; xrc=$?
if [ "$xrc" -le 2 ] && printf '%s' "$ULEG" | grep -q 'unhandled-arm: a classifier over a closed set' && printf '%s' "$ULEG" | grep -q 'why= what is left without an outcome'; then ok "$L: the full legend defines unhandled-arm and why="
else no "$L: the full legend does not define unhandled-arm / why="; fi
UCLEG="$( cd "$WORK/uas" && "$BIN" . --quality-delta --no-cache --legend=compact 2>/dev/null )"; xrc=$?
if [ "$xrc" -le 2 ] && printf '%s' "$UCLEG" | grep -q "an unhandled-arm row's values with no outcome"; then ok "$L: the compact legend defines r why="; else no "$L: the compact legend does not define r why="; fi
FLEG="$( cd "$WORK/fmt_cpp" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"; xrc=$?
if [ "$xrc" -le 2 ] && printf '%s' "$FLEG" | grep -q '<quality-delta ' && ! printf '%s' "$FLEG" | grep -q 'unhandled-arm: a classifier'; then ok "$L: an answer with no unhandled-arm row carries no unhandled-arm legend"
else no "$L: the unhandled-arm legend rides on an answer without the row (or the run failed)"; fi
UJ="$( cd "$WORK/uas" && "$BIN" . --quality-delta --no-cache --json 2>/dev/null )"; xrc=$?
if [ "$xrc" -le 2 ] && printf '%s' "$UJ" | grep -q '"defect":"unhandled-arm"' && printf '%s' "$UJ" | grep -q '"why":"no default: Kind::Macro, Kind::Type not handled"'; then ok "$L: --json rows carry defect=unhandled-arm and why"
else no "$L: --json rows do not carry the unhandled-arm facet and why"; fi
#   appending an enumerator: the header edit alone makes an untouched, once-complete switch incomplete — that switch gets the
#   row (its site text names the missing enumerator, so it is a new site); a twin switch with a default: does not
fx_init uaenum
printf 'enum class Tok { A, B };\n' >"$WORK/uaenum/t.h"
printf '#include "t.h"\nint full( Tok t ) { switch( t ) { case Tok::A: return 1; case Tok::B: return 2; } return 0; }\nint dflt( Tok t ) { switch( t ) { case Tok::A: return 1; default: return 2; } }\n' >"$WORK/uaenum/u.cpp"
fx_commit uaenum
printf 'enum class Tok { A, B, C };\n' >"$WORK/uaenum/t.h"
fx_run uaenum
if [ "$QD_OK" = 1 ]; then
    row="$( ds_rows | grep 'defect="unhandled-arm"' | grep ' sym="full"' )"
    if printf '%s' "$row" | grep -q 'why="no default: Tok::C not handled"' && printf '%s' "$row" | grep -q ' p="u.cpp:2"'; then ok "$L: an appended enumerator gives the untouched switch its row (p=u.cpp:2, why= Tok::C)"
    else no "$L: the switch the appended enumerator left incomplete has no row: ${row:-<none>}"; fi
    if [ -n "$row" ] && [ -z "$( ds_rows | grep 'defect="unhandled-arm"' | grep ' sym="dflt"' )" ]; then ok "$L: its twin with a default: has none"; else no "$L: dflt (default:) has a row, or its premise did not fire"; fi
fi
#   recall replay, reversed: a fix that added the arm / else / *), read backwards (FIX..FIX^), takes it away again
fx_init uafix
printf 'enum class E { X, Y, Z };\n' >"$WORK/uafix/e.h"
printf '#include "e.h"\nint cls( E e ) { switch( e ) { case E::X: return 1; case E::Y: return 2; case E::Z: return 3; } return 0; }\n' >"$WORK/uafix/c.cpp"
printf 'def cls(k):\n    if k == "x":\n        return 1\n    elif k == "y":\n        return 2\n    else:\n        raise ValueError(k)\n' >"$WORK/uafix/c.py"
printf 'cls() {\n    case "$1" in\n        x) return 0 ;;\n        y) return 1 ;;\n        *) return 2 ;;\n    esac\n}\n' >"$WORK/uafix/c.sh"
fx_commit uafix
( cd "$WORK/uafix" && printf '#include "e.h"\nint cls( E e ) { switch( e ) { case E::X: return 1; case E::Y: return 2; } return 0; }\n' >c.cpp \
  && printf 'def cls(k):\n    if k == "x":\n        return 1\n    elif k == "y":\n        return 2\n' >c.py \
  && printf 'cls() {\n    case "$1" in\n        x) return 0 ;;\n        y) return 1 ;;\n    esac\n}\n' >c.sh && git add -A >/dev/null 2>&1 && git commit -qm "drop the arms" >/dev/null 2>&1 ) || no "$L: the recall fixture's second commit failed"
fx_run_ref uafix HEAD^..HEAD
if [ "$QD_OK" = 1 ]; then
    n="$( ds_rows | grep 'defect="unhandled-arm"' | grep -c ' sym="cls"' )"
    if [ "$n" = 3 ]; then ok "$L: the range that dropped the three arms prints three rows (C++, Python, shell)"; else no "$L: the range that dropped the arms printed $n unhandled-arm rows, want 3"; fi
fi
fx_run_ref uafix HEAD..HEAD^
if [ "$QD_OK" = 1 ]; then
    n="$( ds_rows | grep -c 'defect="unhandled-arm"' )"
    if [ "$n" = 0 ]; then ok "$L: the fixing direction prints no unhandled-arm row"; else no "$L: the fixing direction printed $n unhandled-arm rows"; fi
fi

# ── 4e) ZERO-EVIDENCE (CR-QD-3): an arm that passes on a successful run's empty answer, with no twin ──────────
#   vacuous-assert asks whether a FAILED run can read as PASS; zero-evidence asks the same of a run that exits 0 and
#   prints nothing (a broken verb, an empty page): its status is read, so only the text can catch it. Positives: an
#   absence grep on a checked capture; a cmp of two checked runs' files (a determinism arm); the same cmp whose one presence grep reads a 2< input. Negatives, each a positive
#   with what makes it sound: a presence twin on the same capture; a presence twin on one of the cmp'd files; an arm
#   whose claim IS emptiness ([ -z ]); a statement a vacuous-assert shape already names (one row, not two). The
#   positives' rows are the premise of every negative, and the arm counts its pairs and fails short of all.
#   #750 CR round 3 (taken in #758): a presence grep on "$TMPDIR/out.meta" is no twin of an absence on "$TMPDIR/out"
#   (t_zmeta: the file is matched as a whole path, not a substring); a case whose only passing arm is `"")` claims
#   emptiness (n_zcase), while a classifier whose `*)` arm passes still has no evidence (t_zcasewild). CR758 round 2: a
#   function's writer bound to `.` (`>"$1/out"` called as `emit .`) is the file a `./out` check reads (t_zbind).
#   CR758 round 3: the call's argument keeps its `./` until it is bound, so `emit ./out` into `>"prefix$1"` writes
#   prefix./out (t_zbindpre), while `emit .` into `>"$1/out"` still writes the `out` a bare check reads (t_zbindout).
fx_init zev
mkdir -p "$WORK/zev/test"
for f in t_zabs t_zcmp t_zredir t_zmeta t_zcasewild t_zbind t_zbindpre t_zbindout n_ztwin n_ztwinfile n_zempty n_zva n_zcase n_zdot; do
    printf '%s' "$VHDR" >"$WORK/zev/test/$f.sh"
done
fx_commit zev
cat >>"$WORK/zev/test/t_zabs.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )" || no "the list run failed"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/zev/test/t_zcmp.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/a.txt" 2>/dev/null || no "run a failed"
"$BIN" --list >"$TMPDIR/b.txt" 2>/dev/null || no "run b failed"
cmp -s "$TMPDIR/a.txt" "$TMPDIR/b.txt" && ok "deterministic" || no "nondeterministic"
EOF
# 2< reads cfg.txt: a presence grep on an input is no evidence of run a's output, so the cmp still has none.
cat >>"$WORK/zev/test/t_zredir.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/a.txt" 2<"$TMPDIR/cfg.txt" || no "run a failed"
"$BIN" --list >"$TMPDIR/b.txt" 2>/dev/null || no "run b failed"
grep -q 'mode' "$TMPDIR/cfg.txt" && ok "the config names a mode" || no "the config names no mode"
cmp -s "$TMPDIR/a.txt" "$TMPDIR/b.txt" && ok "deterministic" || no "nondeterministic"
EOF
cat >>"$WORK/zev/test/n_ztwin.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )" || no "the list run failed"
printf '%s' "$OUT" | grep -q '<list' && ok "the list has its root" || no "no list root"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/zev/test/n_ztwinfile.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/a.txt" 2>/dev/null || no "run a failed"
"$BIN" --list >"$TMPDIR/b.txt" 2>/dev/null || no "run b failed"
grep -q '<list' "$TMPDIR/a.txt" && ok "run a has its root" || no "run a has no root"
cmp -s "$TMPDIR/a.txt" "$TMPDIR/b.txt" && ok "deterministic" || no "nondeterministic"
EOF
cat >>"$WORK/zev/test/n_zempty.sh" <<'EOF'
OUT="$( "$BIN" --quiet 2>/dev/null )" || no "the quiet run failed"
[ -z "$OUT" ] && ok "quiet prints nothing" || no "quiet printed: $OUT"
EOF
cat >>"$WORK/zev/test/n_zva.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/zev/test/t_zmeta.sh" <<'EOF'
"$BIN" --list >"$TMPDIR/out" 2>/dev/null || no "the list run failed"
grep -q 'v1' "$TMPDIR/out.meta" && ok "the meta names v1" || no "the meta names no v1"
grep -q 'bad' "$TMPDIR/out" && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/zev/test/t_zcasewild.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )" || no "the list run failed"
case "$OUT" in
    *bad*) no "bad present" ;;
    *)     ok "bad absent" ;;
esac
EOF
cat >>"$WORK/zev/test/n_zcase.sh" <<'EOF'
OUT="$( "$BIN" --quiet 2>/dev/null )" || no "the quiet run failed"
case "$OUT" in
    "") ok "quiet prints nothing" ;;
    *)  no "quiet printed: $OUT" ;;
esac
EOF
# CR758 round 2 (defectshape.h 2020): the function writes "$1/out", bound to `.` that is ./out, the file the check reads as
# ./out. One form on both sides, or the writer is never matched and the absence reads as opaque (red on e6858bc38).
cat >>"$WORK/zev/test/t_zbind.sh" <<'EOF'
emit() { "$BIN" --list >"$1/out" 2>/dev/null || no "the list run failed"; }
emit .
grep -q 'bad' ./out && no "bad present" || ok "bad absent"
EOF
# CR758 round 3 (defectshape.h 3082): the shell writes prefix./out, so the argument keeps `./` until it is bound; normalising
# it first looked for prefixout and lost the writer (red on 39c162490).
cat >>"$WORK/zev/test/t_zbindpre.sh" <<'EOF'
emit() { "$BIN" --list >"prefix$1" 2>/dev/null || no "the list run failed"; }
emit ./out
grep -q 'bad' prefix./out && no "bad present" || ok "bad absent"
EOF
# CR758 round 3: normalised after binding, `emit .` into "$1/out" is `out`, the file a bare check reads.
cat >>"$WORK/zev/test/t_zbindout.sh" <<'EOF'
emit() { "$BIN" --list >"$1/out" 2>/dev/null || no "the list run failed"; }
emit .
grep -q 'bad' out && no "bad present" || ok "bad absent"
EOF
# CR758: the run writes `out`, the twin reads `./out`: one file, so the presence grep is the absence grep's twin
cat >>"$WORK/zev/test/n_zdot.sh" <<'EOF'
"$BIN" --list >out 2>/dev/null || no "the list run failed"
grep -q '<list' ./out && ok "the list has its root" || no "no list root"
grep -q 'bad' out && no "bad present" || ok "bad absent"
EOF
fx_run zev
L="zero-evidence"
for f in t_zabs t_zcmp t_zredir t_zmeta t_zcasewild t_zbind t_zbindpre t_zbindout; do
    ds_has_p "$L" zero-evidence "test/$f.sh" minor
done
zpairs=0
zpair(){  # NEG TWIN WHY — the negative prints no zero-evidence row, and its positive twin's row proves the form was read
    [ "$QD_OK" = 1 ] || { no "$L: cannot read an absence in $1 off a failed run"; return; }
    if [ -z "$( ds_row_p zero-evidence "test/$2.sh" )" ]; then no "$L: $1: the premise twin $2 printed no row, so its absence proves nothing"; return; fi
    local row; row="$( ds_row_p zero-evidence "test/$1.sh" )"
    if [ -z "$row" ]; then ok "$L: no zero-evidence row in test/$1.sh ($3; twin $2 fires)"; zpairs=$(( zpairs + 1 )); else no "$L: false positive in test/$1.sh ($3): $row"; fi
}
zpair n_ztwin t_zabs "a presence grep on the same capture is the twin"
zpair n_ztwinfile t_zcmp "a presence grep on a cmp'd file is the twin"
zpair n_zempty t_zabs "[ -z ] claims emptiness: an empty answer IS the pass"
zpair n_zva t_zabs "the unchecked capture is vacuous-assert's site: one row, not two"
zpair n_zcase t_zcasewild "a case whose only passing arm is the empty pattern claims emptiness"
zpair n_zdot t_zabs "the twin reads ./out, the file the run wrote as out (CR758 normTarget)"
[ "$zpairs" = 6 ] && ok "$L: all $zpairs negative arms print 0 zero-evidence rows beside a firing twin" \
    || no "$L: $zpairs of 6 negative arms passed beside a firing twin (want all; zero means nothing was judged)"
[ -n "$( ds_row_p vacuous-assert test/n_zva.sh )" ] && ok "$L: n_zva keeps its vacuous-assert row" \
    || no "$L: n_zva should keep its vacuous-assert row (the premise that the statement was va's)"
gating_split "$L" 0

# ── 4f) COUNT-DRIFT (CR-QD-3): a count word whose list disagrees with itself or with the tree's name array ──────────
#   Baseline: a C++ name array kShapeNames (circle, square, triangle), a doc and a help string that say "three shapes"
#   and list them. The edit adds hexagon to the array, so the unchanged doc and help string now drift (the 712 case: a
#   kind added, the docs' count not); a new doc says "two modes" and lists three (self), another wraps its list before a
#   backticked name. Negatives: a correct new list, prose after a count, a gloss that itself lists, a count with no
#   list, a list that matches a struct aggregate's four strings (not an array, so no name set), a list that one array
#   holds exactly while a bigger array (declared first) also holds it, a list inside a fenced code block. Round-2 rows:
#   adjacent literals in a name array are ONE member ("plat" "inum"), and a comma between two string values ends the
#   text run (kRows). Then the fix (every text says its true count) prints no count-drift row.
fx_init cdr
mkdir -p "$WORK/cdr/src" "$WORK/cdr/docs"
cat >"$WORK/cdr/src/shapes.h" <<'EOF'
#pragma once
inline constexpr const char* kShapeNames[] = { "circle", "square", "triangle" };
inline constexpr const char* kHelp = "--shape=NAME   one of the three shapes: circle, square and triangle\n";
inline int shapeCount() { return 3; }
EOF
cat >"$WORK/cdr/docs/shapes.md" <<'EOF'
# Shapes

The three shapes: circle, square and triangle.
EOF
cat >"$WORK/cdr/src/labels.h" <<'EOF'
#pragma once
struct Labels { const char* a; const char* b; const char* c; const char* d; };
inline constexpr Labels kLabels = { "alpha", "beta", "gamma", "delta" };
EOF
# A brace list that opens the file (no `;`, `{` or `}` before it): the array-type look-back ran out at token 0, and its
# `b-- > 0` wrapped the unsigned (G1 -fsanitize=integer abort; editcheckcheck (g) hit it on this repo's own
# test/falseedgefix/c/copy.c). No name set. The asan CI job runs this gate on the instrumented binary.
printf '#pragma once\nauto kCompass = { "north", "south", "east" };\n' >"$WORK/cdr/src/first.h"
# kAllModes first: the covering set must be the exact one (kSafeModes), not the first superset ("holds 4; missing debug").
printf '#pragma once\ninline constexpr const char* kAllModes[] = { "fast", "slow", "safe", "debug" };\ninline constexpr const char* kSafeModes[] = { "fast", "slow", "safe" };\n' >"$WORK/cdr/src/modesets.h"
# Adjacent literals are one array element: "sil" "ver" is silver. The edit adds "plat" "inum", so tiers.md drifts.
printf '#pragma once\ninline constexpr const char* kTiers[] = { "gold", "sil" "ver", "bronze" };\n' >"$WORK/cdr/src/tiers.h"
printf '# Tiers\n\nThe three tiers: gold, silver and bronze.\n' >"$WORK/cdr/docs/tiers.md"
for f in modes wrap ok prose gloss bare agg exact fence upper indent; do printf '# %s\n\n' "$f" >"$WORK/cdr/docs/$f.md"; done
# A list whose last item is "an", shorter than the "and " separator it is tested against and a prefix of it: libstdc++'s
# string_view compare( pos, n, s ) subtracted the lengths as unsigned there (G1 abort on the Linux asan leg only; libc++
# does not). Also a negative: "two" and two items, no row.
printf '# tail\n\n' >"$WORK/cdr/docs/tail.md"
fx_commit cdr
printf 'The two modes: fast, an\n' >>"$WORK/cdr/docs/tail.md"   # after the commit: a false positive would be new
sed -i.bak 's/"bronze" }/"bronze", "plat" "inum" }/' "$WORK/cdr/src/tiers.h" && rm -f "$WORK/cdr/src/tiers.h.bak"
printf 'The three safe modes: fast, slow and safe.\n' >>"$WORK/cdr/docs/exact.md"
printf '```\nThe two modes: fast, slow and safe.\n```\n' >>"$WORK/cdr/docs/fence.md"
printf '#pragma once\ninline constexpr const char* kRows[] = { "The two modes: fast, slow and safe", "Details" };\n' >"$WORK/cdr/src/rows.h"
sed -i.bak 's/"triangle" }/"triangle", "hexagon" }/' "$WORK/cdr/src/shapes.h" && rm -f "$WORK/cdr/src/shapes.h.bak"
printf 'The two modes: fast, slow and safe.\n' >>"$WORK/cdr/docs/modes.md"
printf 'The four shapes: circle, square, triangle and hexagon.\n' >>"$WORK/cdr/docs/ok.md"
printf 'Three changes carry it: the walk, the cap and the legend.\n' >>"$WORK/cdr/docs/prose.md"
printf 'The three flaky arms: memguard (B6b, B21) and pargates.\n' >>"$WORK/cdr/docs/gloss.md"
printf 'Two passes run before the scan.\n' >>"$WORK/cdr/docs/bare.md"
printf 'The four kinds: alpha,\n`beta`, gamma.\n' >>"$WORK/cdr/docs/wrap.md"
printf 'The three options: alpha, beta, gamma.\n' >>"$WORK/cdr/docs/agg.md"
printf 'THREE modes: alpha, beta, gamma and delta.\n' >>"$WORK/cdr/docs/upper.md"   # #750 CR round 3: an uppercase count word
printf 'The four modes: alpha,\n beta, gamma.\n' >>"$WORK/cdr/docs/indent.md"      # #750 CR round 3: an indented continuation line
fx_run cdr
L="count-drift"
ds_has_p "$L" count-drift docs/shapes.md minor
ds_has_p "$L" count-drift src/shapes.h minor
ds_has_p "$L" count-drift docs/modes.md minor
ds_has_p "$L" count-drift docs/wrap.md minor   # a soft line break before a backticked name is not a fence
ds_has_p "$L" count-drift docs/tiers.md minor
ds_has_p "$L" count-drift docs/upper.md minor
ds_has_p "$L" count-drift docs/indent.md minor
ds_has_p "$L" count-drift src/rows.h new-symbol   # a comma ends the run: "safe" is not joined to "Details" (kRows is new code)
row="$( ds_row_p count-drift docs/tiers.md )"
printf '%s' "$row" | grep -q 'why="says 3, kTiers holds 4; missing platinum"' && ok "$L: adjacent literals are one name-array member (sil+ver, plat+inum)" \
    || no "$L: the tiers row should carry why=\"says 3, kTiers holds 4; missing platinum\": ${row:-<no row>}"
row="$( ds_row_p count-drift docs/shapes.md )"
printf '%s' "$row" | grep -q 'why="says 3, kShapeNames holds 4; missing hexagon"' && ok "$L: the name-set row says which array and names the missing member" \
    || no "$L: the name-set row should carry why=\"says 3, kShapeNames holds 4; missing hexagon\": ${row:-<no row>}"
row="$( ds_row_p count-drift docs/modes.md )"
printf '%s' "$row" | grep -q 'why="says 2, lists 3"' && ok "$L: the self row says the count and the list's length" \
    || no "$L: the self row should carry why=\"says 2, lists 3\": ${row:-<no row>}"
row="$( ds_row_p count-drift docs/upper.md )"
printf '%s' "$row" | grep -q 'why="says 3, lists 4"' && ok "$L: an uppercase count word (THREE) is read" \
    || no "$L: the upper row should carry why=\"says 3, lists 4\": ${row:-<no row>}"
row="$( ds_row_p count-drift docs/indent.md )"
printf '%s' "$row" | grep -q 'why="says 4, lists 3"' && ok "$L: an indented continuation line joins its paragraph" \
    || no "$L: the indent row should carry why=\"says 4, lists 3\": ${row:-<no row>}"
cpairs=0
for nf in ok prose gloss bare agg tail exact fence; do
    if [ "$QD_OK" = 1 ] && [ -n "$( ds_row_p count-drift docs/modes.md )" ]; then
        row="$( ds_row_p count-drift "docs/$nf.md" )"
        if [ -z "$row" ]; then ok "$L: no count-drift row in docs/$nf.md (twin docs/modes.md fires)"; cpairs=$(( cpairs + 1 )); else no "$L: false positive in docs/$nf.md: $row"; fi
    fi
done
[ "$cpairs" = 8 ] && ok "$L: all $cpairs negative docs print 0 count-drift rows beside a firing twin (agg: a struct aggregate is no name set; exact: the exact array covers; fence: code is not prose)" \
    || no "$L: $cpairs of 8 negative docs passed beside a firing twin (want all; zero means nothing was judged)"
gating_split "$L" 0
sed -i.bak 's/the three shapes: circle, square and triangle/the four shapes: circle, square, triangle and hexagon/' "$WORK/cdr/src/shapes.h" && rm -f "$WORK/cdr/src/shapes.h.bak"
printf '# Shapes\n\nThe four shapes: circle, square, triangle and hexagon.\n' >"$WORK/cdr/docs/shapes.md"
printf '# modes\n\nThe three modes: fast, slow and safe.\n' >"$WORK/cdr/docs/modes.md"
printf '# wrap\n\nThe three kinds: alpha,\n`beta`, gamma.\n' >"$WORK/cdr/docs/wrap.md"
printf '# Tiers\n\nThe four tiers: gold, silver, bronze and platinum.\n' >"$WORK/cdr/docs/tiers.md"
printf '# upper\n\nFOUR modes: alpha, beta, gamma and delta.\n' >"$WORK/cdr/docs/upper.md"
printf '# indent\n\nThe three modes: alpha,\n beta, gamma.\n' >"$WORK/cdr/docs/indent.md"
sed -i.bak 's/The two modes/The three modes/' "$WORK/cdr/src/rows.h" && rm -f "$WORK/cdr/src/rows.h.bak"
fx_run cdr
if [ "$QD_OK" = 1 ]; then
    n="$( ds_rows | grep -c 'defect="count-drift"' )"
    if [ "$n" = 0 ]; then ok "$L: the fixed texts print no count-drift row"; else no "$L: the fixed texts printed $n count-drift rows: $( ds_rows | grep 'defect="count-drift"' | head -3 )"; fi
fi

# ── 4g) SILENT-CAP (SILENT-CAP-2): a stop at a constant limit that leaves no trace ───────────────────────────────
#   Baseline: every function as a stub. The edit gives each its body. Three positives, one per reported shape (a bare stop,
#   a loop condition beside another one, a substr cut), each on a constant nothing else names. Thirteen negatives, each
#   judged only beside the firing positive and counted (zero judged = FAIL): a flag the stop branch sets and the caller
#   that prints it, a caller that names the limit, a total counted beside the keep, a static_assert that ties the limit, a
#   limit that is the caller's parameter, a bare number (a stated miss: 0 real in 81 on this project's tree), a stop
#   that returns a value the function returns nowhere else; and the five shapes the first hand read found false (owner
#   11-26): a loop that only rewrites scalars, a list that grows again after the capped loop, a keep whose caller counts
#   beside the call, a total kept beside the list, a list whose last element is compared after the walk. Then the fix (a caller names the limit) quiets that row alone.
#   CR758 round 1 (each red on the pre-fix rule 20a0ccc9f unless marked kept): std::size of a caller's vector is no fixed
#   extent (sizeStop; a `T x[ N ]` array still is: fixedKeep, kept); a cap under a top-level || ends nothing (orLoop); a
#   one-argument DISCLOSE( msg ) discloses nothing (traceStop; the two-argument sinkStop does, kept); a cap that returns
#   before the walk's back() test is not retested by it (backReturn); a ++ in a nested block counts nothing beside a call
#   (nestRow, kept); a static_assert of a same-named constant in a sibling namespace ties nothing (a::nsStop; one in its
#   own namespace does: nsTiedStop, kept). CR758 round 2 (each red on e6858bc38): parentheses around the whole loop
#   condition hide no conjunction (wrapLoop); `( i < kEqCap ) == false` is no conjunct (eqLoop, negative); a count after a
#   stop's break counts only the kept rows (skipStop); a count beside b::bindKeep excuses no a::bindKeep (bindKeep).
#   CR758 round 3 (red on 39c162490): a comma after the cap comparison discards it (commaLoop, negative); the same loop
#   with && in place of the comma still stops at the cap (noCommaLoop, kept).
#   Then scut (a cut's identity is the whole cut expression) and sack (--ack-only with a facet name selects that facet exactly).
fx_init scap
mkdir -p "$WORK/scap/src"
SCAP_HDR='#include <cstddef>
#include <cstdio>
#include <string>
#include <vector>
inline constexpr std::size_t kStopCap = 3;
inline constexpr std::size_t kLoopCap = 3;
inline constexpr std::size_t kCutCap = 8;
inline constexpr std::size_t kFlagCap = 3;
inline constexpr std::size_t kCallerCap = 3;
inline constexpr std::size_t kTotalCap = 3;
inline constexpr std::size_t kLegendCap = 3;
inline constexpr std::size_t kStatusCap = 3;
inline constexpr std::size_t kBoostCap = 3;
inline constexpr std::size_t kSeedCap = 3;
inline constexpr std::size_t kNoteCap = 3;
inline constexpr std::size_t kDirCap = 3;
inline constexpr std::size_t kChainCap = 3;
inline constexpr std::size_t kOrCap = 3;
inline constexpr std::size_t kTraceCap = 3;
inline constexpr std::size_t kSinkCap = 3;
inline constexpr std::size_t kBackCap = 3;
inline constexpr std::size_t kNestCap = 3;
inline constexpr std::size_t kWrapCap = 3;
inline constexpr std::size_t kEqCap = 3;
inline constexpr std::size_t kSkipCap = 3;
inline constexpr std::size_t kBindCap = 3;
inline constexpr std::size_t kCommaCap = 3;
inline constexpr std::size_t kNoCommaCap = 3;
namespace a { inline constexpr std::size_t kNsCap = 3; }
namespace b { inline constexpr std::size_t kNsCap = 4; static_assert( kNsCap > 0, "the b cap" ); }
namespace c { inline constexpr std::size_t kNsTied = 3; static_assert( kNsTied == 3, "the legend says three" ); }
static_assert( kLegendCap == 3, "the legend says three rows" );
struct Out { std::vector<int> rows; bool capped = false; std::size_t total = 0; };
'
{ printf '%s' "$SCAP_HDR"; cat <<'EOF'
std::vector<int> silentStop( const std::vector<int>& in ) { return in; }
std::vector<int> silentLoop( const std::vector<int>& in ) { return in; }
std::string silentCut( const std::string& line ) { return line; }
Out flagStop( const std::vector<int>& in ) { return Out{ in }; }
void flagCaller( const std::vector<int>& in ) { (void)in; }
std::vector<int> callerStop( const std::vector<int>& in ) { return in; }
bool callerSays( const std::vector<int>& in ) { return in.empty(); }
Out totalKeep( const std::vector<int>& in ) { return Out{ in }; }
std::vector<int> legendStop( const std::vector<int>& in ) { return in; }
std::vector<int> requestedStop( const std::vector<int>& in, std::size_t limit ) { (void)limit; return in; }
std::vector<int> numberStop( const std::vector<int>& in ) { return in; }
int statusStop( const std::vector<int>& in ) { return int( in.size() ); }
void boostLoop( std::vector<int>& rank, const std::vector<std::size_t>& order ) { (void)rank; (void)order; }
std::vector<int> seedLoop( const std::vector<int>& in, const std::vector<int>& named ) { (void)named; return in; }
void noteRow( std::vector<int>& rows, int v ) { (void)rows; (void)v; }
Out noteCaller( const std::vector<int>& in ) { return Out{ in }; }
std::vector<int> dirKeep( const std::vector<int>& in ) { return in; }
bool chainKeep( const std::vector<int>& in ) { return in.empty(); }
std::vector<int> sizeStop( const std::vector<int>& in, const std::vector<int>& requested ) { (void)requested; return in; }
int fixedKeep( const std::vector<int>& in ) { return int( in.size() ); }
std::vector<int> orLoop( const std::vector<int>& in ) { return in; }
std::vector<int> traceStop( const std::vector<int>& in ) { return in; }
std::vector<int> sinkStop( const std::vector<int>& in ) { return in; }
std::vector<int> backReturn( const std::vector<int>& in ) { return in; }
void nestRow( std::vector<int>& rows, int v ) { (void)rows; (void)v; }
Out nestCaller( const std::vector<int>& in ) { return Out{ in }; }
namespace a { std::vector<int> nsStop( const std::vector<int>& in ) { return in; } }
namespace c { std::vector<int> nsTiedStop( const std::vector<int>& in ) { return in; } }
std::vector<int> wrapLoop( const std::vector<int>& in ) { return in; }
std::vector<int> eqLoop( const std::vector<int>& in ) { return in; }
std::vector<int> skipStop( const std::vector<int>& in, std::size_t& seen ) { (void)seen; return in; }
namespace a { void bindKeep( std::vector<int>& rows, int v ) { (void)rows; (void)v; } }
namespace b { void bindKeep( std::vector<int>& rows, int v ); void bindCaller( std::vector<int>& rows, int v, std::size_t& seen ) { (void)rows; (void)v; (void)seen; } }
std::vector<int> commaLoop( const std::vector<int>& in, bool enabled ) { (void)enabled; return in; }
std::vector<int> noCommaLoop( const std::vector<int>& in, bool enabled ) { (void)enabled; return in; }
EOF
} >"$WORK/scap/src/caps.cpp"
fx_commit scap
{ printf '%s' "$SCAP_HDR"; cat <<'EOF'
std::vector<int> silentStop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= kStopCap )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
std::vector<int> silentLoop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( std::size_t i = 0; i < in.size() && i < kLoopCap; ++i )
    {
        out.push_back( in[i] );
    }
    return out;
}
std::string silentCut( const std::string& line )
{
    std::string text = line.substr( 0, kCutCap );
    return text;
}
Out flagStop( const std::vector<int>& in )
{
    Out out;
    for( const int v : in )
    {
        if( out.rows.size() >= kFlagCap )
        {
            out.capped = true;
            break;
        }
        out.rows.push_back( v );
    }
    return out;
}
void flagCaller( const std::vector<int>& in )
{
    const Out o = flagStop( in );
    std::fputs( o.capped ? "capped=\"1\"" : "", stdout );
}
std::vector<int> callerStop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= kCallerCap )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
bool callerSays( const std::vector<int>& in )
{
    return callerStop( in ).size() >= kCallerCap;
}
Out totalKeep( const std::vector<int>& in )
{
    Out out;
    for( const int v : in )
    {
        ++out.total;
        if( out.rows.size() < kTotalCap )
        {
            out.rows.push_back( v );
        }
    }
    return out;
}
std::vector<int> legendStop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= kLegendCap )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
std::vector<int> requestedStop( const std::vector<int>& in, std::size_t limit )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= limit )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
std::vector<int> numberStop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= 3 )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
int statusStop( const std::vector<int>& in )
{
    std::size_t kept = 0;
    for( const int v : in )
    {
        if( kept >= kStatusCap )
        {
            return -1;
        }
        kept += v != 0 ? 1 : 1;
    }
    return int( kept );
}
void boostLoop( std::vector<int>& rank, const std::vector<std::size_t>& order )
{
    for( std::size_t i = 0; i < order.size() && i < kBoostCap; ++i )
    {
        const std::size_t id = order[i];
        if( rank[id] < 100 )
        {
            rank[id] = rank[id] * 2;
        }
    }
}
std::vector<int> seedLoop( const std::vector<int>& in, const std::vector<int>& named )
{
    std::vector<int> seeds;
    for( std::size_t k = 0; k < in.size() && seeds.size() < kSeedCap; ++k )
    {
        seeds.push_back( in[k] );
    }
    for( const int v : named )
    {
        seeds.push_back( v );
    }
    return seeds;
}
void noteRow( std::vector<int>& rows, int v )
{
    if( rows.size() < kNoteCap )
    {
        rows.push_back( v );
    }
}
Out noteCaller( const std::vector<int>& in )
{
    Out out;
    std::size_t seen = 0;
    for( const int v : in )
    {
        ++seen;
        noteRow( out.rows, v );
    }
    out.capped = seen > out.rows.size();
    return out;
}
std::vector<int> dirKeep( const std::vector<int>& in )
{
    const std::size_t dirTotal = in.size();
    std::vector<int> files;
    for( const int v : in )
    {
        if( files.size() < kDirCap )
        {
            files.push_back( v );
        }
    }
    std::fputs( dirTotal > 9 ? "many" : "few", stdout );
    return files;
}
bool chainKeep( const std::vector<int>& in )
{
    std::vector<int> chain;
    for( const int v : in )
    {
        if( chain.size() < kChainCap )
        {
            chain.push_back( v );
        }
    }
    return !in.empty() && chain.back() == in.back();
}
std::vector<int> sizeStop( const std::vector<int>& in, const std::vector<int>& requested )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= std::size( requested ) )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
int fixedKeep( const std::vector<int>& in )
{
    int slots[4] = {};
    std::size_t n = 0;
    for( const int v : in )
    {
        if( n < std::size( slots ) )
        {
            slots[n++] = v;
        }
    }
    return slots[0];
}
std::vector<int> orLoop( const std::vector<int>& in )
{
    std::vector<int> out;
    std::size_t i = 0;
    while( i < kOrCap || i < in.size() && in[i] != 0 )
    {
        out.push_back( in[i] );
        ++i;
    }
    return out;
}
std::vector<int> traceStop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        DISCLOSE( "starting a row" );
        if( out.size() >= kTraceCap )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
std::vector<int> sinkStop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        DISCLOSE( g_capped, "the row cap was reached" );
        if( out.size() >= kSinkCap )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
std::vector<int> backReturn( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= kBackCap )
        {
            return out;
        }
        out.push_back( v );
    }
    if( !out.empty() && out.back() == 0 )
    {
        out.pop_back();
    }
    return out;
}
void nestRow( std::vector<int>& rows, int v )
{
    if( rows.size() < kNestCap )
    {
        rows.push_back( v );
    }
}
Out nestCaller( const std::vector<int>& in )
{
    Out out;
    std::size_t odd = 0;
    for( const int v : in )
    {
        if( v % 2 != 0 )
        {
            ++odd;
        }
        const int w = v;
        nestRow( out.rows, w );
    }
    out.capped = odd > 0;
    return out;
}
namespace a
{
std::vector<int> nsStop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= kNsCap )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
}
namespace c
{
std::vector<int> nsTiedStop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= kNsTied )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
}
std::vector<int> wrapLoop( const std::vector<int>& in )
{
    std::vector<int> out;
    std::size_t      i = 0;
    while( ( i < in.size() && i < kWrapCap ) )
    {
        out.push_back( in[i] );
        ++i;
    }
    return out;
}
std::vector<int> eqLoop( const std::vector<int>& in )
{
    std::vector<int> out;
    std::size_t      i = 0;
    while( i < in.size() && ( i < kEqCap ) == false )
    {
        out.push_back( in[i] );
        ++i;
    }
    return out;
}
std::vector<int> skipStop( const std::vector<int>& in, std::size_t& seen )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= kSkipCap )
        {
            break;
        }
        ++seen;
        out.push_back( v );
    }
    return out;
}
namespace a
{
void bindKeep( std::vector<int>& rows, int v )
{
    if( rows.size() < kBindCap )
    {
        rows.push_back( v );
    }
}
}
namespace b
{
void bindKeep( std::vector<int>& rows, int v );
void bindCaller( std::vector<int>& rows, int v, std::size_t& seen )
{
    ++seen;
    bindKeep( rows, v );
}
}
std::vector<int> commaLoop( const std::vector<int>& in, bool enabled )
{
    std::vector<int> out;
    std::size_t      i = 0;
    while( ( i < kCommaCap, i < in.size() && enabled ) )
    {
        out.push_back( in[i] );
        ++i;
    }
    return out;
}
std::vector<int> noCommaLoop( const std::vector<int>& in, bool enabled )
{
    std::vector<int> out;
    std::size_t      i = 0;
    while( ( i < kNoCommaCap && i < in.size() && enabled ) )
    {
        out.push_back( in[i] );
        ++i;
    }
    return out;
}
EOF
} >"$WORK/scap/src/caps.cpp"
fx_run scap
L="silent-cap"
ds_has "$L" silent-cap silentStop minor
ds_has "$L" silent-cap silentLoop minor
ds_has "$L" silent-cap silentCut  minor
row="$( ds_row silent-cap silentStop )"
printf '%s' "$row" | grep -q 'why="the stop at kStopCap leaves no trace' && ok "$L: why= names the limit" \
    || no "$L: the row should carry why=\"the stop at kStopCap leaves no trace ...\": ${row:-<no row>}"
spairs=0
spair(){  # NEGATIVE WHY — judged only when the bare-stop positive fired in this same run
    [ "$QD_OK" = 1 ] && [ -n "$( ds_row silent-cap silentStop )" ] || return 0
    local r; r="$( ds_row silent-cap "$1" )"
    if [ -z "$r" ]; then ok "$L: no silent-cap row on $1 ($2; twin silentStop fires)"; spairs=$(( spairs + 1 )); else no "$L: false positive on $1 ($2): $r"; fi
}
spair flagStop      "the stop branch sets out.capped, which flagCaller prints"
spair flagCaller    "it only reads the flag"
spair callerStop    "callerSays calls it and names kCallerCap"
spair totalKeep     "++out.total counts beside the keep"
spair legendStop    "a static_assert ties kLegendCap"
spair requestedStop "the limit is the caller's parameter"
spair numberStop    "a bare number is not reported (a stated miss)"
spair statusStop    "the stop returns -1, which the function returns nowhere else"
spair boostLoop     "the loop appends nothing and calls nothing: it only rewrites values that exist either way"
spair seedLoop      "the list grows again after the loop: the limit bounded one source, not the list"
spair noteRow       "noteCaller counts (++seen) beside the call"
spair dirKeep       "dirTotal is kept beside the list"
spair chainKeep     "chain.back() is compared once the walk is over"
# CR758 round 1: four more negatives; sizeStop and orLoop are red on the pre-fix rule (20a0ccc9f)
spair sizeStop      "std::size of the caller's vector is the caller's size, not a fixed extent (CR758 402)"
spair orLoop        "under a top-level || the loop goes on past kOrCap: the comparison is no conjunct of the condition (CR758 660)"
spair sinkStop      "a two-argument DISCLOSE( sink, why ) beside the stop sets the field the reader sees"
spair nsTiedStop    "a static_assert in its own namespace ties kNsTied"
# CR758 round 2: red on the round-1 rule (e6858bc38)
spair eqLoop        "( i < kEqCap ) == false is no conjunct: the loop runs on at i == kEqCap (CR758 849)"
# CR758 round 3: red on the round-2 rule (39c162490)
spair commaLoop     "the comma discards i < kCommaCap: the loop tests only i < in.size() && enabled (CR758 837)"
[ "$spairs" = 19 ] && ok "$L: all $spairs negative functions print 0 silent-cap rows beside a firing twin" \
    || no "$L: $spairs of 19 negative functions passed beside a firing twin (want all; zero means nothing was judged)"
# CR758 round 1 positives: each a stop the pre-fix rule called disclosed (red on 20a0ccc9f) or one the fix must keep
ds_has "$L" silent-cap fixedKeep  minor    # a `T x[ N ]` array stays a fixed extent (402 keeps it)
ds_has "$L" silent-cap traceStop  minor    # a one-argument DISCLOSE( msg ) is a debug trace that ships nothing (1078)
ds_has "$L" silent-cap backReturn minor    # the cap returns before the walk's out.back() test, so that test never sees it (1353)
ds_has "$L" silent-cap nestRow    minor    # ++odd sits in a nested block: it counts nothing beside the call (1400 keeps it)
# CR758 round 2 positives, each red on the round-1 rule (e6858bc38)
ds_has "$L" silent-cap wrapLoop   minor    # parentheses around the whole condition hide no conjunction (799)
ds_has "$L" silent-cap skipStop   minor    # ++seen runs after the break: it counts the kept rows, not the skipped ones (1352)
ds_has "$L" silent-cap noCommaLoop minor   # CR758 round 3: with no comma the cap is still a conjunct of the loop (837 keeps it)
bindrow="$( ds_rows | grep 'defect="silent-cap"' | grep -E ' sym="[^"]*bindKeep"' )"
if [ "$QD_OK" = 1 ] && [ -n "$bindrow" ] && printf '%s' "$bindrow" | grep -q 'kBindCap'; then ok "$L: a::bindKeep keeps its row: b::bindCaller's count is for b's bindKeep, not a's (1758)"
else no "$L: a::bindKeep printed no silent-cap row on kBindCap, so a count beside b::bindKeep excused a::bindKeep: ${bindrow:-<no row>}"; fi
nsrow="$( ds_rows | grep 'defect="silent-cap"' | grep -E ' sym="[^"]*nsStop"' )"
if [ "$QD_OK" = 1 ] && [ -n "$nsrow" ] && printf '%s' "$nsrow" | grep -q 'kNsCap'; then ok "$L: a::nsStop keeps its row: b's static_assert names another kNsCap (1537)"
else no "$L: a::nsStop printed no silent-cap row on kNsCap, so b's same-named static_assert tied a stop it does not name: ${nsrow:-<no row>}"; fi
gating_split "$L" 0
printf 'bool stopSays( const std::vector<int>& in )\n{\n    return silentStop( in ).size() >= kStopCap;\n}\n' >>"$WORK/scap/src/caps.cpp"
fx_run scap
if [ "$QD_OK" = 1 ]; then
    if [ -z "$( ds_row silent-cap silentStop )" ]; then ok "$L: once a caller names kStopCap, silentStop prints no silent-cap row"
    else no "$L: the disclosed stop still prints: $( ds_row silent-cap silentStop )"; fi
    if [ -n "$( ds_row silent-cap silentLoop )" ]; then ok "$L: the undisclosed loop keeps its row beside the fix (the quiet is the fix's)"
    else no "$L: silentLoop lost its row, so the fix arm's quiet proves nothing"; fi
fi

#   CR758 1375: a cut's site identity is the whole cut expression, receiver to limit. The cut below sits after 70 tokens of
#   one statement: the pre-fix identity was the statement's first 61 tokens, so moving the cut from kOldCut to kNewCut kept
#   the key and printed nothing. CR758 round 2 (2851): the old cut is first proven reportable against a no-cut baseline,
#   then committed, then only the substr call's limit changes; the premise reads that call, not the constant's declaration.
#   Last, CR758 round 2 (1028): a grouped receiver `( pick ? a : b ).substr` is part of the identity, so swapping b for c
#   is a new cut (red on e6858bc38, whose identity started at substr).
fx_init scut
mkdir -p "$WORK/scut/src"
cat >"$WORK/scut/src/cut.cpp" <<'EOF'
#include <cstddef>
#include <string>
inline constexpr std::size_t kOldCut = 8;
inline constexpr std::size_t kNewCut = 6;
inline constexpr std::size_t kGroupCut = 5;
std::string join( int a1, int a2, int a3, int a4, int a5, int a6, int a7, int a8, int a9, int a10, int a11, int a12, int a13, int a14, int a15, int a16, int a17, int a18, int a19, int a20, int a21, int a22, int a23, int a24, int a25, int a26, int a27, int a28, int a29, int a30, int a31, int a32, int a33, int a34, int a35, const std::string& tail );
std::string longCut( const std::string& line, int a1, int a2, int a3, int a4, int a5, int a6, int a7, int a8, int a9, int a10, int a11, int a12, int a13, int a14, int a15, int a16, int a17, int a18, int a19, int a20, int a21, int a22, int a23, int a24, int a25, int a26, int a27, int a28, int a29, int a30, int a31, int a32, int a33, int a34, int a35 )
{
    std::string text = join( a1, a2, a3, a4, a5, a6, a7, a8, a9, a10, a11, a12, a13, a14, a15, a16, a17, a18, a19, a20, a21, a22, a23, a24, a25, a26, a27, a28, a29, a30, a31, a32, a33, a34, a35, line );
    return text;
}
std::string groupCut( bool pick, const std::string& a, const std::string& b, const std::string& c )
{
    (void)c;
    auto x = ( pick ? a : b ).substr( 0, kGroupCut );
    return x;
}
EOF
fx_commit scut
L="silent-cap cut identity"
sed -i.bak 's/a35, line )/a35, line.substr( 0, kOldCut ) )/' "$WORK/scut/src/cut.cpp" && rm -f "$WORK/scut/src/cut.cpp.bak"
if grep -q 'a35, line.substr( 0, kOldCut ) )' "$WORK/scut/src/cut.cpp"; then ok "$L: premise: the edit gave the no-cut statement its kOldCut cut"
else no "$L: premise: the kOldCut cut did not land in the call"; fi
fx_run scut
ds_has "$L" silent-cap longCut minor
row="$( ds_row silent-cap longCut )"
if printf '%s' "$row" | grep -q 'kOldCut'; then ok "$L: the old cut is reportable: its row names kOldCut against the no-cut baseline"; else no "$L: the old cut printed no kOldCut row, so the replacement below compares nothing: ${row:-<no row>}"; fi
fx_commit scut
sed -i.bak 's/line.substr( 0, kOldCut )/line.substr( 0, kNewCut )/' "$WORK/scut/src/cut.cpp" && rm -f "$WORK/scut/src/cut.cpp.bak"
head_toks="$( grep 'std::string text = join(' "$WORK/scut/src/cut.cpp" | sed 's/line.substr.*//' | tr -s ' ' '\n' | grep -c . )"
if [ "${head_toks:-0}" -gt 35 ] && grep -q 'line.substr( 0, kNewCut )' "$WORK/scut/src/cut.cpp" && ! grep -q 'line.substr( 0, kOldCut )' "$WORK/scut/src/cut.cpp"; then
    ok "$L: premise: the cut sits after $head_toks words of its statement (over 60 tokens), and only the call's limit moved to kNewCut"
else no "$L: premise: the fixture's statement head is $head_toks words, or the substr call does not read kNewCut alone"; fi
fx_run scut
ds_has "$L" silent-cap longCut minor
row="$( ds_row silent-cap longCut )"
if printf '%s' "$row" | grep -q 'kNewCut'; then ok "$L: the new cut's row names kNewCut"; else no "$L: the row should name kNewCut: ${row:-<no row>}"; fi
fx_commit scut
sed -i.bak 's/( pick ? a : b ).substr/( pick ? a : c ).substr/' "$WORK/scut/src/cut.cpp" && rm -f "$WORK/scut/src/cut.cpp.bak"
if grep -q '( pick ? a : c ).substr( 0, kGroupCut )' "$WORK/scut/src/cut.cpp"; then ok "$L: premise: the edit swapped the grouped receiver's b for c"
else no "$L: premise: the grouped receiver's swap did not land"; fi
fx_run scut
ds_has "$L" silent-cap groupCut minor

#   CR758 2010: a token that IS a facet name selects that facet alone. src/silent-cap.cpp holds a silent-cap stop and a
#   gating format-arity row; --ack-only=silent-cap must ack the first and leave the second, whose canonical id holds the
#   word. The premise: both rows print before the ack, and the ack wrote something.
fx_init sack
mkdir -p "$WORK/sack/src"
SACK_HDR='#include <cstddef>
#include <format>
#include <string>
#include <vector>
inline constexpr std::size_t kAckCap = 3;
'
{ printf '%s' "$SACK_HDR"; cat <<'EOF'
namespace sk
{
std::vector<int> ackStop( const std::vector<int>& in ) { return in; }
std::string ackFmt( int a, int b ) { (void)a; (void)b; return {}; }
}
EOF
} >"$WORK/sack/src/silent-cap.cpp"
fx_commit sack
{ printf '%s' "$SACK_HDR"; cat <<'EOF'
namespace sk
{
std::vector<int> ackStop( const std::vector<int>& in )
{
    std::vector<int> out;
    for( const int v : in )
    {
        if( out.size() >= kAckCap )
        {
            break;
        }
        out.push_back( v );
    }
    return out;
}
std::string ackFmt( int a, int b )
{
    return std::format( "{}", a, b );
}
}
EOF
} >"$WORK/sack/src/silent-cap.cpp"
L="silent-cap ack-only"
fx_run sack
pre_cap="$( ds_rows | grep 'defect="silent-cap"' | grep -c 'ackStop' )"
pre_fmt="$( ds_rows | grep 'defect="format-arity"' | grep 'ackFmt' | grep -c 'silent-cap' )"
if [ "$QD_OK" = 1 ] && [ "$pre_cap" = 1 ] && [ "$pre_fmt" = 1 ]; then ok "$L: premise: a silent-cap row and a format-arity row whose id holds 'silent-cap' print before the ack"
else no "$L: premise: want 1 silent-cap row and 1 format-arity row naming src/silent-cap.cpp before the ack, got $pre_cap and $pre_fmt"; fi
( cd "$WORK/sack" && "$BIN" . --quality-delta --no-cache --ack-only=silent-cap --quality-ack="the cap is deliberate in this fixture" >/dev/null 2>"$WORK/sack.ack.err" )
ARC=$?
if [ "$ARC" = 0 ]; then ok "$L: --ack-only=silent-cap wrote its acks (exit 0)"; else no "$L: --ack-only=silent-cap exited $ARC: $( head -2 "$WORK/sack.ack.err" )"; fi
fx_run sack
post_cap="$( ds_rows | grep 'defect="silent-cap"' | grep -c 'ackStop' )"
post_fmt="$( ds_rows | grep 'defect="format-arity"' | grep 'ackFmt' | grep -c 'gating="1"' )"
if [ "$QD_OK" = 1 ] && [ "$post_cap" = 0 ] && [ "$post_fmt" = 1 ] && [ "$QD_RC" = 2 ]; then ok "$L: the silent-cap row is acked; the format-arity row in src/silent-cap.cpp still gates (exit 2)"
else no "$L: after --ack-only=silent-cap want the silent-cap row gone and the format-arity row gating (rc 2), got $post_cap silent-cap, $post_fmt gating format-arity, rc=$QD_RC"; fi

# ── 4h) STATUS-UNREAD (#876): a presence arm read off a capture whose run's exit status nothing reads ─────────────────
#   vacuous-assert asks what a run that FAILED leaves behind (nothing, which an absence arm passes). status-unread asks the
#   other half of the same dropped status: a run that printed the line the arm wants and THEN crashed, which a presence arm
#   passes. The shape: a capture x=$( cmd ) of a command under test (the exit-status matcher decides, src/shstatus.h), its
#   status read nowhere in scope (no rc=$? that is tested, no ||, no if around it, no set -e), and a later arm that fails on
#   the empty text, so it NEEDS text: a grep -q without -v, a [ "$x" = LITERAL ], a case with a *) fail arm. Report-only.
#   Positives (one script each, so one file-anchored row each): the if/else, the = literal, the case, the one-line
#   `&& ok || no` (two defects on one line, so two rows: borrowed-verdict keeps its own), a `local` capture in a function (bare and
#   with an initializer), a capture derived from another capture, a capture through a pipe to a filter, a script-defined
#   wrapper of the binary, the `|| { no; exit 1; }` spelling of the arm, a here-string, and a capture that discards its
#   status on purpose (`|| true`: the matcher reads that as unread, and the arm still passes on a crash).
#   Negatives, each judged only beside the firing twin and counted (zero judged = FAIL): the capture's status read (`|| exit 1`,
#   rc=$? then a test of rc before AND after the arm, an if around the capture, an && chain, set -e); a negative arm (grep -qv,
#   [ -z ], a != literal, an absence); an arm that only asks for ANY text ([ -n ], the premise zero-evidence wants); a command
#   not under test (ls, jq, a python3 script path: isRun's wider net would take the last two, the matcher's kinds do not); a
#   judgment that also reads a producer whose status IS read; an inline $( ) in the test, a [[ ]] test and a pipe straight
#   into the arm (stated floors, no row); a statement vacuous-assert already names (one row, not two) and an rc=$? that is
#   captured and never compared (unread-rc's site: one defect, one row); the same shape outside a test path; and a site the
#   baseline already had. Then the fix: reading the status quiets the row.
#   THE ADDED LINE (#1036 review, round 2): printf '%s\n' and echo put a newline of their own after the capture, so a grep that
#   matches ANY line (^ $ ^$ '' .*) passes on an empty capture and is no row (n_pf_*, n_echo_caret, n_printfdd_caret). Each
#   t_pf_* / t_echon_* / t_printfb_caret positive keeps the row where the claim is real (a literal, -F, -x, no added line, a
#   filter that can drop the line, a $( ) that strips it, a line printed only behind && in a function, a second arm that is a literal); t_printfdd / t_printfb are the two spellings that used to be opaque.
DS_SAVE="$DS_NONE_SKIP"
DS_NONE_SKIP="zero-evidence borrowed-verdict status-unread"   # this section judges status-unread by name; the others are its neighbours' rows
fx_init sur
mkdir -p "$WORK/sur/test" "$WORK/sur/scripts"
for f in t_grepq t_eq t_case t_oneline t_local t_localinit t_derived t_pipe t_wrapper t_exitform t_herestr t_ortrue t_printfnl t_echopipe \
         t_printfdd t_printfb t_pf_dot t_pf_nonl_caret t_echon_caret t_pf_fixed_caret t_pf_x_caret t_pf_tailplus t_pf_sed t_pf_subst t_pf_esc t_printfb_caret t_pf_condfn t_pf_and_lit \
         n_pf_caret n_pf_caret_bare n_pf_dollar n_pf_caretdollar n_pf_dotstar n_echo_caret n_pf_empty n_pf_e n_pf_ere n_pf_tail n_pf_cat n_pf_fn n_printfdd_caret \
         n_printfnl_exit n_printfnl_grepv n_echo_exit n_exit n_rc n_rclate n_rcafter n_ifcap n_andchain n_sete n_grepv n_zlit n_neq n_absence n_premise n_ls n_jq n_pyscript n_mixed n_inline \
         n_dblbracket n_pipearm n_rcunread n_legacy; do
    printf '%s' "$VHDR" >"$WORK/sur/test/$f.sh"
done
printf '%s' "$VHDR" >"$WORK/sur/scripts/t_grepq.sh"
cat >>"$WORK/sur/test/n_legacy.sh" <<'EOF'
OLD="$( "$BIN" --old 2>/dev/null )"
if printf '%s' "$OLD" | grep -q 'fn_old'; then ok "old listed"; else no "old not listed"; fi
EOF
fx_commit sur
cat >>"$WORK/sur/test/t_grepq.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s' "$OUT" | grep -q 'fn_main'; then
    ok "main listed"
else
    no "main not listed"
fi
EOF
cat >>"$WORK/sur/test/t_eq.sh" <<'EOF'
VER="$( "$BIN" --version 2>/dev/null )"
if [ "$VER" = "ripwire 1" ]; then ok "version is 1"; else no "version is not 1"; fi
EOF
cat >>"$WORK/sur/test/t_case.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
case "$OUT" in
    *fn_main*) ok "main listed" ;;
    *)         no "main not listed" ;;
esac
EOF
cat >>"$WORK/sur/test/t_oneline.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q 'fn_main' && ok "main listed" || no "main not listed"
EOF
cat >>"$WORK/sur/test/t_local.sh" <<'EOF'
check_list(){
    local out
    out="$( "$BIN" --list 2>/dev/null )"
    printf '%s' "$out" | grep -q 'fn_main' && ok "main listed" || no "main not listed"
}
check_list
EOF
cat >>"$WORK/sur/test/t_localinit.sh" <<'EOF'
check_list(){
    local out="$( "$BIN" --list 2>/dev/null )"
    if printf '%s' "$out" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
}
check_list
EOF
cat >>"$WORK/sur/test/t_derived.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
TAG="$( printf '%s' "$OUT" | grep -o 'fn_[a-z]*' | head -1 )"
if [ "$TAG" = "fn_main" ]; then ok "first is main"; else no "first is not main"; fi
EOF
cat >>"$WORK/sur/test/t_pipe.sh" <<'EOF'
FIRST="$( "$BIN" --list 2>/dev/null | head -1 )"
if printf '%s' "$FIRST" | grep -q 'fn_main'; then ok "main is first"; else no "main is not first"; fi
EOF
cat >>"$WORK/sur/test/t_wrapper.sh" <<'EOF'
run(){ "$BIN" "$@" 2>/dev/null; }
OUT="$( run --list )"
if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/t_exitform.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q 'fn_main' || { no "main not listed"; exit 1; }
ok "main listed"
EOF
cat >>"$WORK/sur/test/t_herestr.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if grep -q 'fn_main' <<<"$OUT"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/t_ortrue.sh" <<'EOF'
OUT="$( "$BIN" --list 2>&1 || true )"
if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
# the one-pipe-hop spellings of the same judgment: a word that writes the capture (printf '%s\n', echo) feeding a positive grep -q.
# t_printfnl / t_echopipe and their negatives pin what the provenance reading (provFilter) already does with echo and printf '%s' / '%s\n'.
cat >>"$WORK/sur/test/t_printfnl.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -q "fn_main"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/t_echopipe.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if echo "$x" | grep -q "fn_main"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_printfnl_exit.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )" || exit 1
if printf '%s\n' "$x" | grep -q "fn_main"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_printfnl_grepv.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -qv "fn_main"; then ok "something besides main listed"; else no "only main listed"; fi
EOF
cat >>"$WORK/sur/test/n_echo_exit.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )" || exit 1
if echo "$x" | grep -q "fn_main"; then ok "main listed"; else no "main not listed"; fi
EOF
# THE ADDED LINE (#1036 CodeRabbit, round 2). printf '%s\n' and echo (no -n) put a newline of their own after the capture, so a
# grep that matches ANY line (^, $, ^$, '', .*) passes on an EMPTY capture: it claims nothing about what the run printed.
# The t_pf_* / t_echon_* arms beside them keep the row where the claim is real: a literal (fn_main, \^, a dot, a -F caret), a
# producer that adds no line (printf '%s', echo -n, %b), a -x grep (the whole line must be empty, so a printed line fails it), a
# filter that can drop the line (tail -n +2, sed 1d) and a $( ) that strips the newline.
cat >>"$WORK/sur/test/t_printfdd.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf -- "%s\n" "$x" | grep -q "fn_main"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/t_printfb.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf "%b" "$x" | grep -q "fn_main"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_dot.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -q "."; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_nonl_caret.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s' "$x" | grep -q "^"; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/sur/test/t_echon_caret.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if echo -n "$x" | grep -q "^"; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_fixed_caret.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -qF "^"; then ok "a caret listed"; else no "no caret listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_x_caret.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -qx "^"; then ok "an empty line listed"; else no "no empty line listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_tailplus.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | tail -n +2 | grep -q "^"; then ok "a second line listed"; else no "no second line listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_sed.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | sed 1d | grep -q "^"; then ok "a second line listed"; else no "no second line listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_subst.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
y="$( printf '%s\n' "$x" )"
if printf '%s' "$y" | grep -q "^"; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_esc.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -q '\^'; then ok "a caret listed"; else no "no caret listed"; fi
EOF
cat >>"$WORK/sur/test/t_printfb_caret.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf "%b" "$x" | grep -q "^"; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_condfn.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
emit(){ [ -n "$1" ] && printf '%s\n' "$1"; }
if emit "$x" | grep -q "^"; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/sur/test/t_pf_and_lit.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -q "^" && printf '%s\n' "$x" | grep -q "fn_main"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_pf_caret.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf "%s\n" "$OUT" | grep -q "^"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_caret_bare.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$OUT" | grep -q ^; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_dollar.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$OUT" | grep -q "$"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_caretdollar.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$OUT" | grep -q "^$"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_dotstar.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$OUT" | grep -q ".*"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_echo_caret.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if echo "$x" | grep -q "^"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_empty.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -q ''; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_e.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -q -e "^"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_ere.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | grep -Eq "^.*$"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_tail.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | tail -1 | grep -q "^"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_cat.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf '%s\n' "$x" | cat | grep -q "^"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_pf_fn.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
emit(){ printf '%s\n' "$1"; }
if emit "$x" | grep -q "^"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/sur/test/n_printfdd_caret.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
if printf -- "%s\n" "$x" | grep -q "^"; then ok "output"; else no "missing"; fi
EOF
cp "$WORK/sur/test/t_grepq.sh" "$WORK/sur/scripts/t_grepq.sh"
cat >>"$WORK/sur/test/n_exit.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )" || { no "the list run failed"; exit 1; }
if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_rc.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"; rc=$?
[ "$rc" = 0 ] || no "the list run exited $rc"
if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_rclate.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"; rc=$?
if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
[ "$rc" = 0 ] || no "the list run exited $rc"
EOF
cat >>"$WORK/sur/test/n_rcafter.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
rc=$?
if [ "$rc" = 0 ] && printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed or the run failed"; fi
EOF
cat >>"$WORK/sur/test/n_ifcap.sh" <<'EOF'
if OUT="$( "$BIN" --list 2>/dev/null )"; then
    if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
else
    no "the list run failed"
fi
EOF
cat >>"$WORK/sur/test/n_andchain.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )" && { if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi; }
EOF
cat >>"$WORK/sur/test/n_sete.sh" <<'EOF'
set -e
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_grepv.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s' "$OUT" | grep -qv 'fn_main'; then ok "something besides main listed"; else no "only main listed"; fi
EOF
cat >>"$WORK/sur/test/n_zlit.sh" <<'EOF'
OUT="$( "$BIN" --quiet 2>/dev/null )"
if [ -z "$OUT" ]; then ok "quiet prints nothing"; else no "quiet printed: $OUT"; fi
EOF
cat >>"$WORK/sur/test/n_neq.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if [ "$OUT" != "bad" ]; then ok "not bad"; else no "bad"; fi
EOF
cat >>"$WORK/sur/test/n_absence.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
printf '%s' "$OUT" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/sur/test/n_premise.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if [ -n "$OUT" ]; then ok "the list prints"; else no "the list is empty"; fi
EOF
cat >>"$WORK/sur/test/n_ls.sh" <<'EOF'
OUT="$( ls /tmp 2>/dev/null )"
if printf '%s' "$OUT" | grep -q 'x'; then ok "x listed"; else no "x not listed"; fi
EOF
cat >>"$WORK/sur/test/n_jq.sh" <<'EOF'
JQ="$( command -v jq )" || exit 2
J="$( printf '{"a":1}' | "$JQ" -r .a )"
if [ "$J" = "1" ]; then ok "jq reads a"; else no "jq did not read a"; fi
EOF
cat >>"$WORK/sur/test/n_pyscript.sh" <<'EOF'
R="$( python3 "$BIN/../check.py" )"
if printf '%s' "$R" | grep -q 'PASS'; then ok "checker passes"; else no "checker fails"; fi
EOF
cat >>"$WORK/sur/test/n_mixed.sh" <<'EOF'
A="$( "$BIN" --list 2>/dev/null )" || no "the list run failed"
B="$( "$BIN" --map 2>/dev/null )"
if printf '%s%s' "$A" "$B" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_inline.sh" <<'EOF'
if [ "$( "$BIN" --version 2>/dev/null )" = "ripwire 1" ]; then ok "version is 1"; else no "version is not 1"; fi
EOF
cat >>"$WORK/sur/test/n_dblbracket.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if [[ "$OUT" == *fn_main* ]]; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_pipearm.sh" <<'EOF'
if "$BIN" --list 2>/dev/null | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_rcunread.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"; rc=$?
if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/sur/test/n_legacy.sh" <<'EOF'
echo "an unrelated line after the pre-existing arm"
EOF
fx_run sur
L="status-unread"
for f in t_grepq t_eq t_case t_oneline t_derived t_pipe t_wrapper t_exitform t_herestr t_ortrue t_printfnl t_echopipe; do
    ds_has_p "$L" status-unread "test/$f.sh" minor
done
# the recall spellings (printf -- FMT, %b) and the guards of the added-line rule: every one must still fire
for f in t_printfdd t_printfb t_pf_dot t_pf_nonl_caret t_echon_caret t_pf_fixed_caret t_pf_x_caret t_pf_tailplus t_pf_sed t_pf_subst t_pf_esc t_printfb_caret t_pf_condfn t_pf_and_lit; do
    ds_has_p "$L" status-unread "test/$f.sh" minor
done
# a NEW function holds the capture and the arm (t_local, t_localinit): its row is origin=new-symbol, still report-only
for f in t_local t_localinit; do
    ds_has_p "$L" status-unread "test/$f.sh" new-symbol
done
supairs=0
supair(){  # NEG TWIN WHY — the negative prints no status-unread row, and its positive twin's row proves the form was read
    [ "$QD_OK" = 1 ] || { no "$L: cannot read an absence in $1 off a failed run"; return; }
    if [ -z "$( ds_row_p status-unread "test/$2.sh" )" ]; then no "$L: $1: the premise twin $2 printed no row, so its absence proves nothing"; return; fi
    local row; row="$( ds_row_p status-unread "test/$1.sh" )"
    if [ -z "$row" ]; then ok "$L: no status-unread row in test/$1.sh ($3; twin $2 fires)"; supairs=$(( supairs + 1 )); else no "$L: false positive in test/$1.sh ($3): $row"; fi
}
supair n_exit      t_grepq   "the capture's status is read: || exit 1"
supair n_rc        t_grepq   "rc=\$? tested before the arm"
supair n_rclate    t_grepq   "rc=\$? tested after the arm: the capture's status is read in scope"
supair n_rcafter   t_grepq   "rc=\$? on the next line, tested in the arm's own condition"
supair n_ifcap     t_grepq   "an if around the capture reads its status"
supair n_andchain  t_grepq   "the arm runs only behind the capture's &&"
supair n_sete      t_grepq   "set -e: errexit stops the script on the run's failure"
supair n_grepv     t_grepq   "grep -qv is no claim about the answer (it passes on any line without the pattern)"
supair n_zlit      t_grepq   "[ -z ] claims emptiness: that is vacuous-assert's reading, not a presence arm"
supair n_neq       t_eq      "a != literal passes on the empty text"
supair n_absence   t_grepq   "an absence arm is vacuous-assert's: one row, not two"
supair n_premise   t_grepq   "[ -n ] asks for ANY text: the premise zero-evidence asks the author to add"
supair n_ls        t_grepq   "ls is no command under test"
supair n_jq        t_grepq   "jq reads the answer, it is not under test (isRun's wide net would take \"\$JQ\")"
supair n_pyscript  t_grepq   "a python3 script path is a tool the test runs, not the binary (isRun's wide net takes it)"
supair n_mixed     t_grepq   "the arm also reads a producer whose status IS read: not every producer is unread"
supair n_inline    t_eq      "STATED FLOOR: an inline \$( ) in the test is not an x=\$( ) capture"
supair n_dblbracket t_grepq  "STATED FLOOR: a [[ ]] test is not read"
supair n_pipearm   t_grepq   "STATED FLOOR: a pipe straight into the arm is not a capture"
supair n_rcunread  t_grepq   "rc=\$? captured and never compared is unread-rc's site: one defect, one row"
supair n_legacy    t_grepq   "a site the baseline already had is not new"
supair n_printfnl_exit  t_printfnl "printf '%s\\n' \"\$x\" | grep -q: the capture's status is read (|| exit 1)"
supair n_printfnl_grepv t_printfnl "printf '%s\\n' \"\$x\" | grep -qv is no claim about the answer"
supair n_echo_exit      t_echopipe "echo \"\$x\" | grep -q: the capture's status is read (|| exit 1)"
supair n_pf_caret       t_printfnl "printf '%s\\n' \"\$OUT\" | grep -q \"^\" (#1036 CodeRabbit): the newline is printf's, so an empty capture passes it"
supair n_pf_caret_bare  t_printfnl "the unquoted grep -q ^ spelling of the same arm"
supair n_pf_dollar      t_printfnl "grep -q \"\$\" matches the empty line printf adds"
supair n_pf_caretdollar t_printfnl "grep -q \"^\$\" matches the empty line printf adds"
supair n_pf_dotstar     t_printfnl "grep -q \".*\" matches the empty line printf adds"
supair n_echo_caret     t_echopipe "echo \"\$x\" | grep -q \"^\": echo's own newline is the line"
supair n_pf_empty       t_printfnl "grep -q '' (the empty pattern) matches the empty line printf adds"
supair n_pf_e           t_printfnl "grep -q -e \"^\": -e is regex semantics, the same match-any-line"
supair n_pf_ere           t_printfnl "grep -Eq \"^.*\$\" is a match-any-line spelling"
supair n_pf_tail        t_printfnl "tail -1 keeps the added line, so the guarantee survives the stage"
supair n_pf_cat         t_printfnl "cat keeps the added line, so the guarantee survives the stage"
supair n_pf_fn          t_printfnl "a function that prints the line (emit(){ printf '%s\\n' \"\$1\"; }) hands it on"
supair n_printfdd_caret t_printfdd "printf -- \"%s\\n\" is read as printf \"%s\\n\": the added line, so ^ claims nothing"
supairs_want=37
[ "$supairs" = "$supairs_want" ] && ok "$L: all $supairs negative arms print 0 status-unread rows beside a firing twin" \
    || no "$L: $supairs of $supairs_want negative arms passed beside a firing twin (want all; zero means nothing was judged)"
# the neighbours keep what is theirs: the absence stays vacuous-assert's, an unread rc=$? stays the unread-rc shape's
if [ -n "$( ds_row_p vacuous-assert test/n_absence.sh )" ]; then ok "$L: n_absence keeps its vacuous-assert row"; else no "$L: n_absence should keep its vacuous-assert row (the premise that the statement was va's)"; fi
if [ -n "$( ds_row_p vacuous-assert test/n_rcunread.sh )" ]; then ok "$L: n_rcunread keeps its vacuous-assert row (the rc=\$? no test reads)"; else no "$L: n_rcunread should keep its vacuous-assert row"; fi
# a one-line `&& ok || no` over an unread capture is TWO defects (a crash passes the arm; a failed PASS write prints FAIL), so it keeps
# its borrowed-verdict row beside the status-unread one: the borrowed-verdict site set does not move for this facet
if [ -n "$( ds_row_p borrowed-verdict test/t_oneline.sh )" ]; then ok "$L: t_oneline keeps its borrowed-verdict row beside its status-unread row"
else no "$L: t_oneline lost its borrowed-verdict row to status-unread (the facet must not move another facet's sites)"; fi
# the same shape outside a test path is not read (a build script's capture is not an assertion)
if [ -z "$( ds_rows | grep ' p="scripts/t_grepq.sh:' )" ]; then ok "$L: no row in scripts/t_grepq.sh (outside a test path)"; else no "$L: a row in scripts/t_grepq.sh: $( ds_rows | grep ' p="scripts/t_grepq.sh:' )"; fi
# a facet's own count: a row counts its distinct sites (one capture, one arm: one site)
row="$( ds_row_p status-unread test/t_grepq.sh )"
if printf '%s' "$row" | grep -q 'was="0"' && printf '%s' "$row" | grep -q 'now="1"'; then ok "$L: t_grepq counts was=0 now=1"; else no "$L: t_grepq should count was=0 now=1: ${row:-<no row>}"; fi
gating_split "$L" 0
# the fix quiets the row, and only that row: read the status on one capture
fx_copy sur sur_fix
sed -i.bak 's|^OUT="\$( "\$BIN" --list 2>/dev/null )"$|OUT="$( "$BIN" --list 2>/dev/null )" \|\| exit 1|' "$WORK/sur_fix/test/t_grepq.sh" && rm -f "$WORK/sur_fix/test/t_grepq.sh.bak"
fx_run sur_fix
if [ "$QD_OK" = 1 ]; then
    if [ -z "$( ds_row_p status-unread test/t_grepq.sh )" ]; then ok "$L fix: reading the capture's status (|| exit 1) quiets the row"; else no "$L fix: the row stands after the status is read: $( ds_row_p status-unread test/t_grepq.sh )"; fi
    if [ -n "$( ds_row_p status-unread test/t_eq.sh )" ]; then ok "$L fix: the other scripts' rows are untouched"; else no "$L fix: t_eq lost its row to an edit of t_grepq"; fi
fi
# --ack-only=status-unread selects the facet alone: a script with a status-unread arm AND a vacuous-assert arm keeps the second
fx_init sur_ack
mkdir -p "$WORK/sur_ack/test"
printf '%s' "$VHDR" >"$WORK/sur_ack/test/both.sh"
fx_commit sur_ack
cat >>"$WORK/sur_ack/test/both.sh" <<'EOF'
OUT="$( "$BIN" --list 2>/dev/null )"
if printf '%s' "$OUT" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
ABS="$( "$BIN" --map 2>/dev/null )"
printf '%s' "$ABS" | grep -q 'bad' && no "bad present" || ok "bad absent"
EOF
fx_run sur_ack
ds_has_p "$L ack premise" status-unread test/both.sh minor
ds_has_p "$L ack premise" vacuous-assert test/both.sh minor
( cd "$WORK/sur_ack" && "$BIN" . --quality-delta --no-cache --ack-only=status-unread --quality-ack="the run's status is read by the harness in this fixture" >/dev/null 2>&1 )
ARC=$?
if [ "$ARC" = 0 ]; then ok "$L ack: --ack-only=status-unread selects the facet (exit 0)"; else no "$L ack: --ack-only=status-unread exited $ARC"; fi
fx_run sur_ack
if [ "$QD_OK" = 1 ]; then
    if [ -z "$( ds_row_p status-unread test/both.sh )" ]; then ok "$L ack: the acked status-unread row is suppressed"; else no "$L ack: the status-unread row survived its ack"; fi
    if [ -n "$( ds_row_p vacuous-assert test/both.sh )" ]; then ok "$L ack: the vacuous-assert row on the same script still prints (a facet is part of a finding's identity)"; else no "$L ack: the vacuous-assert row was acked with it"; fi
fi
# the facet is named wherever the facets are enumerated: kFacetNames, both --help lists, the compact legend's defect= row, its own legend
# beside a row, the generated command reference and the two skill pages. One name string, so none can drift unnoticed.
FACET="status-unread"
fx_run sur --legend=full
if printf '%s' "$QD_OUT" | grep -q "$FACET: a Bash test script that captures a command under test"; then ok "$L legend: the full legend defines $FACET beside a row"; else no "$L legend: the full legend has no $FACET definition beside a row"; fi
fx_run sur --legend=compact
if printf '%s' "$QD_OUT" | grep -q "unhandled-arm / zero-evidence / count-drift / borrowed-verdict / silent-cap / npos-stored / $FACET"; then ok "$L legend: the compact legend's defect= row names $FACET"; else no "$L legend: the compact legend's defect= row does not name $FACET"; fi
HELPQ="$( "$BIN" --help=quality-delta 2>&1 )" || no "$L help: --help=quality-delta exited non-zero"
HELPA="$( "$BIN" --help=ack-only 2>&1 )" || no "$L help: --help=ack-only exited non-zero"
if printf '%s' "$HELPQ" | grep -q -- "$FACET"; then ok "$L help: --help=quality-delta names $FACET in its shape list"; else no "$L help: --help=quality-delta does not name $FACET"; fi
if printf '%s' "$HELPA" | grep -q -- "$FACET"; then ok "$L help: --help=ack-only names $FACET among the facets it selects"; else no "$L help: --help=ack-only does not name $FACET"; fi
for doc in docs/COMMANDS.md skills/ripwire-quality-bar/drill-down.md skills/ripwire-quality-bar/quality-metrics.md; do
    if grep -q -- "$FACET" "$ROOT/$doc"; then ok "$L docs: $doc names $FACET"; else no "$L docs: $doc does not name $FACET"; fi
done
DS_NONE_SKIP="$DS_SAVE"

# ── 4h2) STATUS-UNREAD, FILE EVIDENCE (#1036 follow-up, item 5): the run writes a FILE, a later arm reads the FILE ─────
#   #1036 found 0 of the three CodeRabbit cases it cites (#808, #819, #825): all three send the run's output to a FILE
#   (`"$BIN" ... >"$out" 2>"$out.err"`), never read the run's exit status, and then judge the file positively (a grep -q on it,
#   a cmp / diff against a golden file), so a run that wrote the expected text and crashed still passes. The cr_* scripts
#   below model those three SHAPES (the redirect + a literal grep, the redirect + a cmp, a function that writes the file for
#   its caller). Red first: on the binary before this rule none of the cr_* positives has a row.
#   The provenance walk always followed a file to its writer (provFile). Two things stopped it: the LEAF test (a leaf had to be
#   the host of a `x=$( )` capture, which a redirected run is not) and the Fn verdict (a run that is the LAST command of a
#   function has the FUNCTION's status, so the matcher says Fn, and `run(){ ( cd "$1" && "$BIN" . >"$2" ); }` is never a
#   proven wrapper: its stdout goes to the file, so the call was not a run). The rule: a file's writer is a leaf when the
#   matcher says its status is Unchecked; an Fn writer stands for its CALL at the call site (the capture rule's throughCall),
#   and the call must be Unchecked, so `run … || exit 1` and a call that is itself the last command of a function are silent.
#   The added line COMPOSES: `printf '%s\n' "$x" >"$out"` puts the newline in the file, so `grep -q '^' "$out"` claims nothing
#   about the capture (the same vacuous class as round 2), and a cat / head / tail keeps that line while a sed / sort does not.
#   Floors (silent, pinned): a `>>` append (the text is more than the last writer's), an inline `$( "$BIN" … )` run read
#   without a file (the old rule), a redirect on a COMPOUND (`( cd d && "$BIN" ) >"$out"`, `{ …; } >"$out"`: the matcher's
#   verdicts are the inside commands', so a `|| exit` or an `rc=$?` after the redirect would read as unread; the redirect
#   on the command inside the subshell is followed), a copy (`cp "$out" "$warm"` is no writer), a helper that compares its
#   own parameters (`same(){ cmp -s "$1" "$2"; }`), the stderr file, a run in the background (`… >"$out" &`, also with a
#   statement or a comment after the `&` on its line: the parser's `&`, not the line's last byte; its status is `wait`'s, which
#   the matcher does not follow), a golden that is itself empty (cmp / diff assume a golden holds text), a
#   writer in a function called from another function (its status is the outer function's). A text
#   DERIVED from the file (`x="$( cat "$out" )"`, `sed … "$out" >"$out.head"`, an inline `[ "$( cat "$out" )" = LIT ]`)
#   reaches the same writer, so it fires.
DS_SAVE="$DS_NONE_SKIP"
DS_NONE_SKIP="zero-evidence borrowed-verdict status-unread vacuous-assert"
fx_init suf
mkdir -p "$WORK/suf/test"
for f in cr_a_grep cr_b_cmp cr_c_fn \
         t_f_diff t_f_fn_arg t_f_fn_scoped t_f_oneline t_f_case t_f_redirin t_f_pipecat t_f_stderr t_f_both t_f_inner_subshell t_f_pipe t_f_catcap \
         t_f_inline_cat t_f_herestr_cap t_f_derived \
         t_f_caret_run t_f_pf_lit t_f_pf_nonl t_f_echon t_f_pf_fixed t_f_pf_x t_f_pf_sed t_f_pf_tailplus t_f_pf_redirin t_f_pf_fn \
         n_f_pf_caret n_f_pf_caret_in n_f_echo_caret n_f_pf_head n_f_case_inline n_f_pf_cat n_f_pf_dotstar n_f_pf_e n_f_pf_dd \
         n_f_exit n_f_rc n_f_if n_f_sete n_f_andchain n_f_grepv n_f_absence n_f_premise n_f_ls n_f_jq n_f_append n_f_cmp_pair n_f_cmp_exit n_f_cmp_null \
         n_f_cp_copy n_f_helper_param n_f_stderr_file n_f_group_redirect n_f_subshell_redirect n_f_subshell_rc n_f_inner_or n_f_inner_if n_f_bg_wait \
         n_f_fn_exit n_f_fn_outer n_f_fn_status n_f_inline_run n_f_pipearm n_f_unread_rc n_f_legacy \
         n_f_bg_pid n_f_bg_wait_or n_f_bg_comment t_f_fg_then_bg t_f_fg_comment_amp; do
    printf '%s' "$VHDR" >"$WORK/suf/test/$f.sh"
done
cat >>"$WORK/suf/test/n_f_legacy.sh" <<'EOF'
"$BIN" --old >"$out"
if grep -q 'fn_old' "$out"; then ok "old listed"; else no "old not listed"; fi
EOF
fx_commit suf
# the three CodeRabbit shapes: a redirect and a literal grep; a redirect and a cmp against a golden; a function that writes the file
cat >>"$WORK/suf/test/cr_a_grep.sh" <<'EOF'
D="${TMPDIR:-/tmp}/cr"
out="$D/list.out"
"$BIN" --list >"$out" 2>"$out.err"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/cr_b_cmp.sh" <<'EOF'
D="${TMPDIR:-/tmp}/cr"
out="$D/list.out"
GOLD="$D/golden/list.txt"
"$BIN" --list >"$out" 2>"$out.err"
if cmp -s "$out" "$GOLD"; then ok "matches the golden"; else no "differs from the golden"; fi
EOF
cat >>"$WORK/suf/test/cr_c_fn.sh" <<'EOF'
D="${TMPDIR:-/tmp}/cr"
out="$D/list.out"
run(){ ( cd "$1" && "$BIN" . >"$2" ); }
run "$D/proj" "$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
# the other spellings of the same judgment and of the same write
cat >>"$WORK/suf/test/t_f_diff.sh" <<'EOF'
out="$TMPDIR/list.out"
GOLD="$TMPDIR/golden/list.txt"
"$BIN" --list >"$out"
diff "$out" "$GOLD" >/dev/null && ok "matches the golden" || no "differs from the golden"
EOF
cat >>"$WORK/suf/test/t_f_fn_arg.sh" <<'EOF'
out="$TMPDIR/list.out"
emit(){ "$BIN" --list >"$1" 2>/dev/null; }
emit "$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_fn_scoped.sh" <<'EOF'
check_list(){
    local out="$TMPDIR/list.out"
    run(){ ( cd "$1" && "$BIN" . >"$2" ); }
    run "$TMPDIR/proj" "$out"
    if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
}
check_list
EOF
cat >>"$WORK/suf/test/t_f_oneline.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
grep -q 'fn_main' "$out" && ok "main listed" || no "main not listed"
EOF
cat >>"$WORK/suf/test/t_f_case.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
x="$( cat "$out" )"
case "$x" in
    *fn_main*) ok "main listed" ;;
    *)         no "main not listed" ;;
esac
EOF
cat >>"$WORK/suf/test/n_f_case_inline.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
case "$( cat "$out" )" in
    *fn_main*) ok "main listed" ;;
    *)         no "main not listed" ;;
esac
EOF
cat >>"$WORK/suf/test/t_f_redirin.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
if grep -q 'fn_main' <"$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_pipecat.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
if cat "$out" | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_stderr.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out" 2>&1
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_both.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list &>"$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_group_redirect.sh" <<'EOF'
out="$TMPDIR/list.out"
{ "$BIN" --list; } >"$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_subshell_redirect.sh" <<'EOF'
out="$TMPDIR/list.out"
( cd "$TMPDIR/proj" && "$BIN" . ) >"$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_subshell_rc.sh" <<'EOF'
out="$TMPDIR/list.out"
( cd "$TMPDIR/proj" && "$BIN" . ) >"$out" 2>"$out.err"; rc=$?
{ [ "$rc" = 0 ] && grep -q 'fn_main' "$out"; } && ok "main listed" || no "main not listed or the run failed"
EOF
cat >>"$WORK/suf/test/n_f_bg_wait.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out" 2>"$out.err" &
pid=$!
wait "$pid"; rc=$?
if [ "$rc" -eq 0 ]; then ok "the run exited 0"; else no "the run exited $rc"; fi
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_inner_subshell.sh" <<'EOF'
out="$TMPDIR/list.out"
( cd "$TMPDIR/proj" && "$BIN" . >"$out" )
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_inner_or.sh" <<'EOF'
out="$TMPDIR/list.out"
( cd "$TMPDIR/proj" && "$BIN" . >"$out" ) || exit 1
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_inner_if.sh" <<'EOF'
out="$TMPDIR/list.out"
if ( cd "$TMPDIR/proj" && "$BIN" . >"$out" ); then
    if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
fi
EOF
cat >>"$WORK/suf/test/t_f_pipe.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list | head -5 >"$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_catcap.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
x="$( cat "$out" )"
if [ "$x" = "fn_main" ]; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_inline_cat.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
if [ "$( cat "$out" )" = "fn_main" ]; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_herestr_cap.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
x="$( cat "$out" )"
if grep -q 'fn_main' <<<"$x"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_derived.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
sed -n '1,3p' "$out" >"$out.head"
if grep -q 'fn_main' "$out.head"; then ok "main listed"; else no "main not listed"; fi
EOF
# the added line composes: a file the producer's own newline is IN
cat >>"$WORK/suf/test/t_f_caret_run.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
if grep -q '^' "$out"; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_pf_lit.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_pf_nonl.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s' "$x" >"$out"
if grep -q '^' "$out"; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_echon.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
echo -n "$x" >"$out"
if grep -q '^' "$out"; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_pf_fixed.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if grep -qF '^' "$out"; then ok "a caret listed"; else no "no caret listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_pf_x.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if grep -qx '^' "$out"; then ok "an empty line listed"; else no "no empty line listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_pf_sed.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if sed 1d "$out" | grep -q '^'; then ok "a second line listed"; else no "no second line listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_pf_tailplus.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if tail -n +2 "$out" | grep -q '^'; then ok "a second line listed"; else no "no second line listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_pf_head.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if head "$out" | grep -q '^'; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_pf_redirin.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if grep -q 'fn_main' <"$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_pf_fn.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
emit(){ [ -n "$1" ] && printf '%s\n' "$1" >"$2"; }
emit "$x" "$out"
if grep -q '^' "$out"; then ok "something listed"; else no "nothing listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_pf_caret.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if grep -q '^' "$out"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/suf/test/n_f_pf_caret_in.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if grep -q '^' <"$out"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/suf/test/n_f_echo_caret.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
echo "$x" >"$out"
if grep -q "^" "$out"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/suf/test/n_f_pf_cat.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if cat "$out" | grep -q '^'; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/suf/test/n_f_pf_dotstar.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if grep -q '.*' "$out"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/suf/test/n_f_pf_e.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf '%s\n' "$x" >"$out"
if grep -q -e '^' "$out"; then ok "output"; else no "missing"; fi
EOF
cat >>"$WORK/suf/test/n_f_pf_dd.sh" <<'EOF'
x="$( "$BIN" --list 2>/dev/null )"
out="$TMPDIR/list.out"
printf -- "%s\n" "$x" >"$out"
if grep -q "^" "$out"; then ok "output"; else no "missing"; fi
EOF
# the run's status IS read, or the arm is no claim about the text, or the producer is not under test
cat >>"$WORK/suf/test/n_f_exit.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out" || exit 1
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_rc.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"; rc=$?
[ "$rc" = 0 ] || no "the list run exited $rc"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_if.sh" <<'EOF'
out="$TMPDIR/list.out"
if "$BIN" --list >"$out"; then
    if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
else
    no "the list run failed"
fi
EOF
cat >>"$WORK/suf/test/n_f_sete.sh" <<'EOF'
set -e
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_andchain.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out" && { if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi; }
EOF
cat >>"$WORK/suf/test/n_f_grepv.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
if grep -qv 'fn_main' "$out"; then ok "something besides main listed"; else no "only main listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_absence.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
grep -q 'bad' "$out" && no "bad present" || ok "bad absent"
EOF
cat >>"$WORK/suf/test/n_f_premise.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
if [ -s "$out" ]; then ok "the list prints"; else no "the list is empty"; fi
EOF
cat >>"$WORK/suf/test/n_f_ls.sh" <<'EOF'
out="$TMPDIR/list.out"
ls /tmp >"$out"
if grep -q 'x' "$out"; then ok "x listed"; else no "x not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_jq.sh" <<'EOF'
out="$TMPDIR/a.out"
JQ="$( command -v jq )" || exit 2
"$JQ" -r .a "$TMPDIR/in.json" >"$out"
if grep -q '1' "$out"; then ok "jq reads a"; else no "jq did not read a"; fi
EOF
cat >>"$WORK/suf/test/n_f_append.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --map >"$out"
"$BIN" --list >>"$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_cmp_pair.sh" <<'EOF'
a="$TMPDIR/a.out"
b="$TMPDIR/b.out"
"$BIN" --list >"$a"
"$BIN" --list >"$b"
if cmp -s "$a" "$b"; then ok "the two runs agree"; else no "the two runs differ"; fi
EOF
cat >>"$WORK/suf/test/n_f_cmp_exit.sh" <<'EOF'
out="$TMPDIR/list.out"
GOLD="$TMPDIR/golden/list.txt"
"$BIN" --list >"$out" || exit 1
if cmp -s "$out" "$GOLD"; then ok "matches the golden"; else no "differs from the golden"; fi
EOF
cat >>"$WORK/suf/test/n_f_cp_copy.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"
cp "$out" "$TMPDIR/warm"
if grep -q 'fn_main' "$TMPDIR/warm"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_helper_param.sh" <<'EOF'
out="$TMPDIR/list.out"
GOLD="$TMPDIR/golden/list.txt"
same(){ cmp -s "$1" "$2"; }
"$BIN" --list >"$out"
if same "$out" "$GOLD"; then ok "matches the golden"; else no "differs from the golden"; fi
EOF
cat >>"$WORK/suf/test/n_f_stderr_file.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out" 2>"$out.err"
if grep -q 'warning' "$out.err"; then ok "a warning printed"; else no "no warning printed"; fi
EOF
cat >>"$WORK/suf/test/n_f_cmp_null.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --quiet >"$out"
if cmp -s "$out" /dev/null; then ok "quiet prints nothing"; else no "quiet printed something"; fi
EOF
cat >>"$WORK/suf/test/n_f_fn_exit.sh" <<'EOF'
out="$TMPDIR/list.out"
run(){ ( cd "$1" && "$BIN" . >"$2" ); }
run "$TMPDIR/proj" "$out" || exit 1
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_fn_outer.sh" <<'EOF'
out="$TMPDIR/list.out"
run(){ ( cd "$1" && "$BIN" . >"$2" ); }
build_list(){ run "$TMPDIR/proj" "$out"; }
build_list
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_fn_status.sh" <<'EOF'
out="$TMPDIR/list.out"
run(){ ( cd "$1" && "$BIN" . >"$2" ) || return 1; }
run "$TMPDIR/proj" "$out"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_inline_run.sh" <<'EOF'
if [ "$( "$BIN" --list 2>/dev/null )" = "fn_main" ]; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_pipearm.sh" <<'EOF'
if "$BIN" --list 2>/dev/null | grep -q 'fn_main'; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_unread_rc.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"; rc=$?
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_legacy.sh" <<'EOF'
echo "an unrelated line after the pre-existing arm"
EOF
# the background floor is the PARSER's `&`, not the line's last character: a statement after the `&` on the same line, a comment
# after it, and (the positives) a foreground run on a line that a LATER statement, or a comment, ends with `&`
cat >>"$WORK/suf/test/n_f_bg_pid.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out" 2>"$out.err" & pid=$!
wait "$pid" || no "the list run failed"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_bg_wait_or.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out" & wait $! || no "the list run failed"
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/n_f_bg_comment.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out" & # in the background
wait
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_fg_then_bg.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"; sleep 0 &
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
cat >>"$WORK/suf/test/t_f_fg_comment_amp.sh" <<'EOF'
out="$TMPDIR/list.out"
"$BIN" --list >"$out"   # list, then grep &
if grep -q 'fn_main' "$out"; then ok "main listed"; else no "main not listed"; fi
EOF
fx_run suf
L="status-unread file evidence"
for f in cr_a_grep cr_b_cmp cr_c_fn; do
    ds_has_p "$L (CodeRabbit shape $f)" status-unread "test/$f.sh" minor
done
for f in t_f_diff t_f_fn_arg t_f_oneline t_f_case t_f_redirin t_f_pipecat t_f_stderr t_f_both t_f_inner_subshell t_f_pipe t_f_catcap t_f_inline_cat t_f_herestr_cap t_f_derived \
         t_f_fg_then_bg t_f_fg_comment_amp; do
    ds_has_p "$L" status-unread "test/$f.sh" minor
done
ds_has_p "$L" status-unread test/t_f_fn_scoped.sh new-symbol    # a NEW function holds the write and the arm
ds_has_p "$L" status-unread test/t_f_pf_fn.sh minor
for f in t_f_caret_run t_f_pf_lit t_f_pf_nonl t_f_echon t_f_pf_fixed t_f_pf_x t_f_pf_sed t_f_pf_tailplus t_f_pf_redirin; do
    ds_has_p "$L (the added line composes: a claim that is real keeps its row)" status-unread "test/$f.sh" minor
done
supairs=0
supair n_f_pf_caret    t_f_pf_lit    "printf '%s\\n' \"\$x\" >\"\$out\" then grep -q '^' \"\$out\": the newline is IN the file, so an empty capture passes it"
supair n_f_pf_caret_in t_f_pf_lit    "the same through grep -q '^' <\"\$out\""
supair n_f_echo_caret  t_f_pf_lit    "echo \"\$x\" >\"\$out\": echo's own newline is the line"
supair n_f_pf_head     t_f_pf_lit    "head \"\$out\" | grep -q '^': head keeps the added line (the default count)"
supair n_f_case_inline t_f_case      "STATED FLOOR: case \"\$( cat \"\$out\" )\" in: the subject's substitution is not read (the capture rule's floor)"
supair n_f_pf_cat      t_f_pf_lit    "cat \"\$out\" | grep -q '^': cat keeps the added line"
supair n_f_pf_dotstar  t_f_pf_lit    "grep -q '.*' \"\$out\" is a match-any-line spelling"
supair n_f_pf_e        t_f_pf_lit    "grep -q -e '^' \"\$out\" is regex semantics, the same match-any-line"
supair n_f_pf_dd       t_f_pf_lit    "printf -- \"%s\\n\" is the added line too"
supair n_f_exit        cr_a_grep     "the write's status is read: || exit 1"
supair n_f_rc          cr_a_grep     "rc=\$? tested after the write"
supair n_f_if          cr_a_grep     "an if around the write reads its status"
supair n_f_sete        cr_a_grep     "set -e: errexit stops the script on the run's failure"
supair n_f_andchain    cr_a_grep     "the arm runs only behind the write's &&"
supair n_f_grepv       cr_a_grep     "grep -qv \"\$out\" is no claim about the answer"
supair n_f_absence     cr_a_grep     "an absence arm is vacuous-assert's"
supair n_f_premise     cr_a_grep     "[ -s \"\$out\" ] asks for ANY text: the premise zero-evidence asks the author to add"
supair n_f_ls          cr_a_grep     "ls is no command under test"
supair n_f_jq          cr_a_grep     "jq reads an input, it is not under test (isRun's wide net would take \"\$JQ\")"
supair n_f_append      cr_a_grep     "FLOOR: a >> append: the file holds more than the last writer's text"
supair n_f_cmp_pair    cr_b_cmp      "two runs' files compared to each other: both empty on a crash is parity, vacuous-assert's reading"
supair n_f_cmp_exit    cr_b_cmp      "the write's status is read: || exit 1, then a cmp"
supair n_f_cmp_null    cr_b_cmp      "cmp -s \"\$out\" /dev/null claims emptiness: not a presence arm"
supair n_f_cp_copy     cr_a_grep     "STATED FLOOR: a copy (cp \"\$out\" \"\$warm\") is no writer, so the text read off the copy is not followed (#819's warm side)"
supair n_f_helper_param cr_b_cmp     "STATED FLOOR: a helper that compares its own parameters (same(){ cmp -s \"\$1\" \"\$2\"; }) is not bound to the call's files (#825's shape)"
supair n_f_stderr_file cr_a_grep     "STATED FLOOR: a text read off the stderr file (2>\"\$out.err\") is not followed: only a stdout writer is one"
supair n_f_group_redirect cr_a_grep  "STATED FLOOR: { …; } >\"\$out\": the matcher's verdicts are the inside commands', not the compound's status"
supair n_f_subshell_redirect cr_a_grep "STATED FLOOR: ( cd d && \"\$BIN\" ) >\"\$out\", the same"
supair n_f_subshell_rc cr_a_grep     "( … ) >\"\$out\"; rc=\$? tested in the arm: the compound's status is read (the same floor, and the false positive it prevents)"
supair n_f_inner_or    t_f_inner_subshell "( cd d && \"\$BIN\" . >\"\$out\" ) || exit 1: the subshell's status is read"
supair n_f_bg_wait     cr_a_grep     "FLOOR: a run in the background (… >\"\$out\" &) whose status is read by wait \"\$pid\"; rc=\$? (the matcher does not follow wait)"
supair n_f_inner_if    t_f_inner_subshell "if ( cd d && \"\$BIN\" . >\"\$out\" ); then: the subshell's status is read"
supair n_f_fn_exit     cr_c_fn       "the function call's status is read: run … || exit 1"
supair n_f_fn_outer    cr_c_fn       "FLOOR: the writer function is called from another function (its status is the outer one's)"
supair n_f_fn_status   cr_c_fn       "the function reads the write's status itself: ( … >\"\$2\" ) || return 1"
supair n_f_inline_run  cr_a_grep     "STATED FLOOR: an inline \$( \"\$BIN\" … ) in the test keeps the old rule (no file)"
supair n_f_pipearm     cr_a_grep     "STATED FLOOR: a pipe straight into the arm (no file) keeps the old rule"
supair n_f_unread_rc   cr_a_grep     "rc=\$? captured and never compared is unread-rc's site: one defect, one row"
supair n_f_legacy      cr_a_grep     "a site the baseline already had is not new"
supair n_f_bg_pid      cr_a_grep     "FLOOR: a run in the background though a statement follows its & on the line (… >\"\$out\" & pid=\$!)"
supair n_f_bg_wait_or  cr_a_grep     "FLOOR: the same with wait's status read on the line (… >\"\$out\" & wait \$! || no)"
supair n_f_bg_comment  cr_a_grep     "FLOOR: a comment after the & does not hide it (… >\"\$out\" & # note)"
supairs_want=42
[ "$supairs" = "$supairs_want" ] && ok "$L: all $supairs negative arms print 0 status-unread rows beside a firing twin" \
    || no "$L: $supairs of $supairs_want negative arms passed beside a firing twin (want all; zero means nothing was judged)"
gating_split "$L" 0
# the fix: read the write's status on one script, and only that row goes
fx_copy suf suf_fix
sed -i.bak 's|^"\$BIN" --list >"\$out" 2>"\$out.err"$|"$BIN" --list >"$out" 2>"$out.err" \|\| exit 1|' "$WORK/suf_fix/test/cr_a_grep.sh" && rm -f "$WORK/suf_fix/test/cr_a_grep.sh.bak"
fx_run suf_fix
if [ "$QD_OK" = 1 ]; then
    if [ -z "$( ds_row_p status-unread test/cr_a_grep.sh )" ]; then ok "$L fix: reading the write's status (|| exit 1) quiets the row"; else no "$L fix: the row stands after the status is read: $( ds_row_p status-unread test/cr_a_grep.sh )"; fi
    if [ -n "$( ds_row_p status-unread test/cr_b_cmp.sh )" ]; then ok "$L fix: the other scripts' rows are untouched"; else no "$L fix: cr_b_cmp lost its row to an edit of cr_a_grep"; fi
fi
DS_NONE_SKIP="$DS_SAVE"

# ── 5) SURFACES: legend, help, MCP, skill and docs; JSON twin; MCP; the ack identity of a facet ───────────
#   D2: format-arity is the one exception to "new-symbol rows never gate", and every surface that states the
#   rule states the exception in ONE fixed phrase (PHRASE below), so no surface still reads unqualified.
L="surfaces"
PHRASE='new-symbol rows never gate, except defect-shape format-arity/npos-wrap/unsigned-wrap'
#   npos-072 (owner 12-04 / 12-10): npos-wrap and unsigned-wrap gate in a changed function, an added one included, so the long
#   form names them; owner ruling 2026-12-10 (PUBLIC_TEXT §4a alternative ii): the COMPACT legend, which has a 940 B prose target,
#   says "except a gating defect= shape" instead, and its defect= row says which shapes gate. PHRASE_ERE accepts either form.
PHRASE_ERE='new-symbol rows never gate, except (defect-shape format-arity/npos-wrap/unsigned-wrap|a gating defect= shape)'
#   QD-ENTRY-CEILING (2026-11-13) adds the second exception, a NEW function at 4x the bar, and TANGLE-GATE-B (2026-11-21)
#   the third, a new function at tangle 6 or more: every statement of the rule names both, in the long form (legend,
#   help, MCP, docs) or the compact legend's ceiling= row and tangle row.
CEILX='(, a new function at the ceiling[^.;]* (and a tangled (new )?(function|one)|and a new one at tangle 6 or more)|, ceiling=, tangle)'
phrase_ok(){  # LABEL TEXT — the text states the exception, and every "new-symbol rows never gate" in it carries it
    local all qual flat   # whitespace-normalized first: a sentence may wrap anywhere in a document
    flat="$( printf '%s' "$2" | tr '\n' ' ' | tr -s ' ' )"
    all="$( printf '%s' "$flat" | grep -o 'new-symbol rows never gate' | wc -l | tr -d ' ' )"
    qual="$( printf '%s' "$flat" | grep -oE "$PHRASE_ERE$CEILX" | wc -l | tr -d ' ' )"
    if [ "$qual" -ge 1 ] && [ "$all" = "$qual" ]; then ok "$1: states '$PHRASE' + the ceiling exception ($qual), no unqualified 'new-symbol rows never gate'"
    else no "$1: '$PHRASE' + the ceiling exception x$qual, 'new-symbol rows never gate' x$all — an exception is missing or a sentence still reads unqualified"; fi
}
LEG="$( cd "$WORK/fmt_cpp" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"
if printf '%s' "$LEG" | grep -q '<quality-delta '; then
    miss=""
    for w in defect-shape format-arity utf8-cut dedup-first vacuous-assert 'defect='; do
        printf '%s' "$LEG" | grep -q -- "$w" || miss="$miss $w"
    done
    if [ -z "$miss" ]; then ok "$L: the full legend names defect-shape, its four facets and the defect= facet attribute"; else no "$L: the full legend does not name:$miss"; fi
    if printf '%s' "$LEG" | grep -q 'ELEVEN KINDS'; then no "$L: the legend still says ELEVEN KINDS (stale count)"; else ok "$L: the legend's kind count is not the stale ELEVEN"; fi
    phrase_ok "$L full legend" "$LEG"
    EX="$( printf '%s' "$LEG" | grep -o 'EXIT 2 fires only on[^.]*' )"
    if [ -n "$EX" ] && ! printf '%s\n' "$EX" | grep -vq 'format-arity'; then ok "$L: every 'EXIT 2 fires only on' sentence names the format-arity exception"
    else no "$L: an 'EXIT 2 fires only on' sentence omits format-arity (or none found): ${EX:-<none>}"; fi
    # CR721: the exit-2 sentence states the whole predicate. A new function at the ceiling or tangle 6 can be the only gating
    # row, with preexisting-worse=0, so "fires only on preexisting-worse" is false. RED before (43be39fcd): that wording.
    # CR721 r2: checked on the extracted sentence itself (EX), so "only on major preexisting-worse rows" cannot pass on a
    # format-arity mention elsewhere: it must name the gating-row predicate and all three new-symbol exceptions.
    if [ -z "$EX" ]; then no "$L: no 'EXIT 2 fires only on' sentence to check the predicate of"
    elif printf '%s\n' "$EX" | grep -qE 'only on (major |unacked |in-scope |, )*preexisting-worse'; then no "$L: the exit-2 sentence limits gating to preexisting-worse rows: $EX"
    else
        pmiss=""
        for w in 'gating row' unacked in-scope major format-arity 'at the ceiling' 'tangled new function'; do
            printf '%s\n' "$EX" | grep -q -- "$w" || pmiss="$pmiss '$w'"
        done
        if [ -z "$pmiss" ]; then ok "$L: the exit-2 sentence states the gating-row predicate and its three new-symbol exceptions"
        else no "$L: the exit-2 sentence does not name:$pmiss ($EX)"; fi
    fi
    if printf '%s' "$LEG" | grep -q 'report-only by facet, not by size'; then ok "$L: the legend says the report-only facets are sev=minor by facet, not by size (D3)"
    else no "$L: the legend does not say 'report-only by facet, not by size' — sev=minor is otherwise defined as a small numeric delta"; fi
    if printf '%s' "$LEG" | grep -q 'f-strings are not checked'; then ok "$L: the legend names the Python formats it does not check"
    else no "$L: the legend does not say '%-formatting and f-strings are not checked' (no row is not a verdict on them)"; fi
    # CHECK-DEFAULTS (audit U6): format-arity reads the std::/fmt::/rw:: format family, not printf (defectshape.h header)
    if printf '%s' "$LEG" | grep -q 'nor the C printf family (printf, fprintf, snprintf)'; then ok "$L: the legend names the C printf family as not checked"
    else no "$L: the legend does not name the C printf family among the formats it does not check"; fi
else
    no "$L: the --legend=full delta run produced no <quality-delta root"
fi
CLEG="$( cd "$WORK/fmt_cpp" && "$BIN" . --quality-delta --no-cache --legend=compact 2>/dev/null )"
if printf '%s' "$CLEG" | grep -q '<quality-delta '; then
    phrase_ok "$L compact legend" "$CLEG"
    if printf '%s' "$CLEG" | grep -q -e 'NEW code; never gate' -e 'NEW code, never gating'; then no "$L: the compact legend still says new-symbol rows never gate, unqualified"
    else ok "$L: the compact legend has no unqualified new-symbol never-gate entry"; fi
else
    no "$L: the --legend=compact delta run produced no <quality-delta root"
fi
#   --help prints each flag's first line (the kind count); --help=quality-delta prints the flag's whole text.
HELP="$( "$BIN" --help 2>&1 )"; HRC=$?
if [ "$HRC" = 0 ] && printf '%s' "$HELP" | grep -q -- '--quality-delta'; then
    if printf '%s' "$HELP" | grep -qE '(across )?11[ -]kind'; then no "$L: --help still says 11 kinds: $( printf '%s' "$HELP" | grep -E '11[ -]kind' | head -2 )"; else ok "$L: --help no longer says 11 kinds"; fi
else
    no "$L: --help failed (rc=$HRC) or does not list --quality-delta"
fi
HELPQ="$( "$BIN" --help=quality-delta 2>&1 )"; HQRC=$?
if [ "$HQRC" = 0 ] && printf '%s' "$HELPQ" | grep -q -- '--quality-delta'; then
    if printf '%s' "$HELPQ" | grep -q 'defect-shape'; then ok "$L: --help=quality-delta names defect-shape"; else no "$L: --help=quality-delta does not name defect-shape"; fi
    phrase_ok "$L --help=quality-delta" "$HELPQ"
else
    no "$L: --help=quality-delta failed (rc=$HQRC) or does not print the flag"
fi
if command -v python3 >/dev/null 2>&1; then
    TL="$( printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/list"}' \
        | "$BIN" --mcp 2>/dev/null | tail -1 )"
    QDD="$( printf '%s' "$TL" | python3 -c '
import json, sys
try: r = json.load(sys.stdin)
except Exception as e: print("BROKEN %s" % e); raise SystemExit
d = [t.get("description", "") for t in r.get("result", {}).get("tools", []) if t.get("name") == "quality_delta"]
print(d[0] if d else "MISSING")' )"
    case "$QDD" in
        BROKEN*|MISSING) no "$L: MCP tools/list has no quality_delta description: $QDD" ;;
        *)  if printf '%s' "$QDD" | grep -q '11 measured failure modes'; then no "$L: the MCP quality_delta description still says '11 measured failure modes'"
            else ok "$L: the MCP quality_delta description has no stale kind count"; fi
            if printf '%s' "$QDD" | grep -q 'defect-shape'; then ok "$L: the MCP quality_delta description names defect-shape"; else no "$L: the MCP quality_delta description does not name defect-shape"; fi
            phrase_ok "$L MCP description" "$QDD" ;;
    esac
else
    echo "  SKIP  $L: MCP tools/list description (python3 not installed)"
fi
#   docs/COMMANDS.md is generated from --help plus a DATED showcase capture: its ``` sample blocks are the recorded
#   output of the binary that made the capture and change only when the capture is re-recorded (a train step),
#   so the arms read the generated prose and skip the sample blocks.
SKILL="$ROOT/skills/ripwire-quality-bar/SKILL.md"
for doc in "$SKILL" "$ROOT/docs/COMMANDS.md" "$ROOT/README.md"; do
    rel="${doc#"$ROOT"/}"
    if [ ! -f "$doc" ]; then no "$L: $rel is missing"; continue; fi
    if [ "$rel" = docs/COMMANDS.md ]; then DTEXT="$( awk '/^```/ { f = !f; next } !f' "$doc" )"; else DTEXT="$( cat "$doc" )"; fi
    if [ -z "$DTEXT" ]; then no "$L: $rel read empty"; continue; fi
    if printf '%s' "$DTEXT" | grep -qiE '(^|[^0-9])11 kinds|eleven kinds|eleven quality kinds|ELEVEN KINDS'; then
        no "$L: $rel still says 11/eleven kinds: $( printf '%s' "$DTEXT" | grep -iE '(^|[^0-9])11 kinds|eleven kinds|eleven quality kinds' | head -2 | cut -c1-160 )"
    else ok "$L: $rel has no stale 11/eleven-kinds count"; fi
    phrase_ok "$L $rel" "$DTEXT"
done
if [ -f "$SKILL" ]; then
    #   WORKFLOW-TEXT-DIET (owner 12-06): the description is the short listing text; the exception lives in the body.
    SBODY="$( awk 'NR==1 && /^---$/ {f=1; next} f==1 && /^---$/ {f=2; next} f==2' "$SKILL" )"
    if printf '%s' "$SBODY" | tr '\n' ' ' | tr -s ' ' | grep -q "$PHRASE"; then ok "$L: the quality-bar skill's body states the format-arity exception"
    else no "$L: the quality-bar skill's body (below the frontmatter) does not state '$PHRASE'"; fi
fi
if command -v python3 >/dev/null 2>&1; then
    #   D2 at every exit-predicate site: the new-symbol freshbad row carries "gating": true, and the top-level
    #   "gating" equals the rows that carry it (the same predicate as the XML gating= and the exit code).
    JPROBE='
import json, sys
try:
    raw = sys.stdin.read()
    d = json.loads(raw)
    if "result" in d: d = json.loads(d["result"]["content"][0]["text"])
except Exception as e: print("BROKEN %s" % e); raise SystemExit
rs = d.get("r", [])
rows = [r for r in rs if r.get("kind") == "defect-shape" and r.get("defect") == "format-arity"]
fresh = [r for r in rows if r.get("sym") == "freshbad"]
ng = sum(1 for r in rs if r.get("gating") is True)
print("ROWS %d FRESH %d FRESHGATE %d TOP %s NG %d" % (len(rows), len(fresh), sum(1 for r in fresh if r.get("gating") is True), d.get("gating"), ng))'
    JS="$( cd "$WORK/fmt_cpp" && "$BIN" . --quality-delta --no-cache --json 2>/dev/null )"
    MC="$( printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
        '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"quality_delta","arguments":{"path":"'"$WORK/fmt_cpp"'"}}}' \
        | "$BIN" --mcp 2>/dev/null | tail -1 )"
    for surf in json mcp; do
        if [ "$surf" = json ]; then V="$( printf '%s' "$JS" | python3 -c "$JPROBE" )"; else V="$( printf '%s' "$MC" | python3 -c "$JPROBE" )"; fi
        set -- $V
        if [ "${1:-}" != ROWS ]; then no "$L $surf: probe: $V"; continue; fi
        n="$2"; fr="$4"; frg="$6"; top="$8"; ng="${10}"
        case "$n$fr$frg$ng" in *[!0-9]*) no "$L $surf: probe printed non-numbers: $V"; continue ;; esac
        if [ "$n" -ge 14 ]; then ok "$L $surf: carries the $n format-arity rows (kind + defect keys)"; else no "$L $surf: carries $n format-arity rows, want >= 14"; fi
        if [ "$fr" = 1 ] && [ "$frg" = 1 ]; then ok "$L $surf: the new-symbol freshbad format-arity row carries \"gating\": true"
        else no "$L $surf: freshbad rows=$fr gating=$frg (want 1 and 1)"; fi
        if [ "$top" = "$ng" ]; then ok "$L $surf: top-level \"gating\" ($top) equals the rows that carry \"gating\": true"
        else no "$L $surf: top-level \"gating\" is $top but $ng rows carry \"gating\": true"; fi
    done
else
    echo "  SKIP  $L: --json and MCP row checks (python3 not installed)"
fi

#   Ack identity (checklist 16): one symbol with BOTH a format-arity and a utf8-cut row. Acking only the
#   format-arity facet must leave the utf8-cut row on the same symbol standing — a facet is part of the
#   finding's identity, not a label on one shared per-symbol key. --ack-only=defect-shape (the kind) takes
#   both facets; each on a fresh copy.
fx_init both
mkdir -p "$WORK/both/src"
cat >"$WORK/both/src/b.cpp" <<'EOF'
#include <format>
#include <string>
std::string label( std::string s, int a ) { return std::format( "{}", a ) + s; }
int drive() { return 0; }
EOF
fx_commit both
cat >"$WORK/both/src/b.cpp" <<'EOF'
#include <format>
#include <string>
std::string label( std::string s, int a )
{
    if( s.size() > 50 )
    {
        s.resize( 50 );
        s += "...";
    }
    return std::format( "{}", a, a ) + s;
}
int drive() { return 1; }
EOF
fx_run both
ds_has "$L ack" format-arity label gating
ds_has "$L ack" utf8-cut     label minor
fx_copy both both_kind
( cd "$WORK/both" && "$BIN" . --quality-delta --no-cache --ack-only=format-arity --quality-ack="deliberate in this fixture" >/dev/null 2>&1 )
ARC=$?
if [ "$ARC" = 0 ]; then ok "$L ack: --ack-only=format-arity selects the facet (exit 0)"; else no "$L ack: --ack-only=format-arity exited $ARC"; fi
fx_run both
if [ "$QD_OK" = 1 ]; then
    if [ -z "$( ds_row format-arity label )" ]; then ok "$L ack: the acked format-arity row is suppressed"; else no "$L ack: the format-arity row survived its ack: $( ds_row format-arity label )"; fi
    if [ -z "$( ds_rows | grep 'gating=' )" ]; then ok "$L ack: no defect-shape row carries gating= after the ack"; else no "$L ack: a defect-shape row still gates: $( ds_rows | grep 'gating=' | head -2 )"; fi
fi
ds_has "$L ack" utf8-cut label minor
gating_split "$L ack" 0
( cd "$WORK/both_kind" && "$BIN" . --quality-delta --no-cache --ack-only=defect-shape --quality-ack="deliberate in this fixture" >/dev/null 2>&1 )
ARC=$?
if [ "$ARC" = 0 ]; then ok "$L ack kind: --ack-only=defect-shape selects the kind (exit 0)"; else no "$L ack kind: --ack-only=defect-shape exited $ARC"; fi
fx_run both_kind
if [ "$QD_OK" = 1 ]; then
    left="$( ds_rows | wc -l | tr -d ' ' )"
    if [ "$left" = 0 ]; then ok "$L ack kind: both facets are suppressed by the kind token"; else no "$L ack kind: $left defect-shape rows survived --ack-only=defect-shape: $( ds_rows | head -2 )"; fi
fi
gating_split "$L ack kind" 0

#   Ack identity, the next layer (checklist 16; rv-cr-qd-kinds-068 §3, fixture p2/ack): the ack key is the anchor,
#   the facet AND the anchor's site set of that facet, so an ack covers exactly the defect it named. (a) swap: defect
#   A is acked and committed with the ledger, then A is fixed and a DIFFERENT defect B lands in the same function →
#   B's row stands and gates, and A's ack is listed stale (finding-gone). (b) beside: A is acked, then B is added
#   NEXT to the untouched A → the row re-reports (now=2). (c) unchanged: A acked and left alone stays suppressed,
#   and its ack is not stale.
L="ack swap"
fx_init swap
cat >"$WORK/swap/a.cpp" <<'EOF'
#include <format>
#include <string>
std::string legend( int a, int b, int c )
{
    std::string s = std::format( "a={} b={}", a, b );
    return s + std::format( "c={}", c );
}
EOF
fx_commit swap
sed -i.bak 's|"a={} b={}", a, b )|"a={} b={}", a, b, c )|' "$WORK/swap/a.cpp" && rm -f "$WORK/swap/a.cpp.bak"
fx_run swap
ds_has "$L premise" format-arity legend gating
( cd "$WORK/swap" && "$BIN" . --quality-delta --no-cache --ack-only=format-arity --quality-ack="defect A, accepted for this fixture" >/dev/null 2>&1 )
ARC=$?
if [ "$ARC" = 0 ]; then ok "$L: --ack-only=format-arity acked defect A (exit 0)"; else no "$L: --ack-only=format-arity exited $ARC"; fi
fx_copy swap swap_beside
fx_run swap
if [ "$QD_OK" = 1 ]; then
    if [ -z "$( ds_row format-arity legend )" ]; then ok "$L unchanged: the acked, unchanged defect A stays suppressed"; else no "$L unchanged: acked A re-reported: $( ds_row format-arity legend )"; fi
    st="$( hdr_attr stale )"
    if [ "$st" = 0 ]; then ok "$L unchanged: the ack of A is not stale while A stands"; else no "$L unchanged: stale=${st:-<none>} while the acked A stands"; fi
fi
( cd "$WORK/swap" && git add -A >/dev/null 2>&1 && git commit -qm "defect A + its ack" >/dev/null 2>&1 ) || no "$L: committing A and its ack failed"
cat >"$WORK/swap/a.cpp" <<'EOF'
#include <format>
#include <string>
std::string legend( int a, int b, int c )
{
    std::string s = std::format( "a={} b={}", a, b );
    return s + std::format( "c={}", c, a );
}
EOF
fx_run swap
ds_has "$L swapped" format-arity legend gating
if [ "$QD_OK" = 1 ]; then
    # STALE-ACK-FOLD (owner 12-06, "always fold stale acks"): the default answer folds the stale row to stale= +
    # stale_by_kind= beside B's gating row; --show-stale prints it. RED on d0d7aabfa for the fold half (the row was inline).
    if [ "$( hdr_attr stale )" = 1 ] && printf '%s' "$QD_OUT" | grep -q 'stale_by_kind="defect-shape:1"' \
       && ! printf '%s' "$QD_OUT" | grep -q '<sa '; then ok "$L swapped: the ack of the fixed A is counted stale (stale=1, stale_by_kind=defect-shape:1), its row folded"
    else no "$L swapped: the stale ack of the fixed A is not folded into stale=1 + stale_by_kind=defect-shape:1 (stale=$( hdr_attr stale ))"; fi
    if [ "$( hdr_attr acked )" = 0 ]; then ok "$L swapped: nothing is acked (A's ack does not cover B)"; else no "$L swapped: acked=$( hdr_attr acked ) — A's ack covered B"; fi
fi
fx_run swap --show-stale
ds_has "$L swapped --show-stale" format-arity legend gating
if [ "$QD_OK" = 1 ]; then
    if printf '%s' "$QD_OUT" | tr '>' '\n' | grep '<sa ' | grep 'kind="defect-shape"' | grep -q 'why="finding-gone"'; then ok "$L swapped --show-stale: the ack of the fixed A is listed stale (finding-gone)"
    else no "$L swapped --show-stale: no finding-gone sa row for the ack of the fixed A"; fi
fi
sed -i.bak 's|"c={}", c )|"c={}", c, a )|' "$WORK/swap_beside/a.cpp" && rm -f "$WORK/swap_beside/a.cpp.bak"
fx_run swap_beside
ds_has "$L beside" format-arity legend gating
ds_wasnow "$L beside" format-arity legend 0 2

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
