#!/usr/bin/env bash
# reftransientcheck.sh — REF-TRANSIENTS: a rich (--for) model's 64 B reference rows are never alive twice at once.
#
# Before: a warm --for spliced MODEL-RICH into the lean model through two more arrays (warmsnap_model.h readRich: every rich
# row decoded into `rich`, then all of them moved into `merged`), so lean + rich + merged were alive together; a cold one
# converted the parse's RawRef rows into Reference rows while every RawRef was still alive (ingest_model.h emitReferences).
# Each transient was about one reference array (1.0-1.4 x `family references` cap_mib) and set the run's peak: on vllm,
# warm --for 1,068 MiB against 723 MiB at rest. Now readRich splices in place inside the array readModel reserved, and
# emitReferences takes the rows from the back of a reversed RawRef array, handing its emptied tail back to the OS.
#
# The fixture is GENERATED (never committed): Python modules full of attribute reads, so the value-use references (the
# rows only a rich model holds) are most of the array. XDG_CACHE_HOME is redirected (TMPDIR unset) so the auto-cache and
# the snapshot land in a directory this gate owns.
#
# ARMS (each counts what it parsed and FAILs on zero)
#   (P) premise: the rich model holds at least kMinRefs references (RIPWIRE_STATS `[mem] family references`), its rows are
#       64 B, and the warm run was served whole from the snapshot (`model=loaded ... rich=loaded`).
#   (I) byte identity: --for, --callers and --uses answer the same bytes warm (MODEL + MODEL-RICH spliced), cold (built and
#       recorded) and --no-cache. With RIPWIRE_BASE_BIN set, also the same bytes as that binary's --no-cache and warm runs.
#   (W) warm transient: on the served --for, the transient — peak_mib minus cur_mib on the `[mem] phase=model` line, the model
#       at rest — stays under kTransientShare x the reference array (cap_mib). Red before: the splice held about one array
#       extra (lean + rich + merged), a share near 1.0.
#   (C) cold transient: on a --no-cache --for, the same proxy at the `phase=model` line. Red before: the RawRef rows and the
#       Reference rows were whole together, a share above 1.0.
#   (N) the report-only readings: the served --for prints one `[mem] phase=rich-splice` line and the cold one one
#       `[mem] phase=emit-refs` line, each with numeric cur_mib and peak_mib (macOS and Linux readers always answer).
#   W and C judge macOS phys_footprint (memstats.h); on Linux glibc's RSS moves with its own thresholds, so they print INFO.
#
# Usage:
#   bash test/reftransientcheck.sh [BIN]
#   RIPWIRE_BASE_BIN=/path/to/base/ripwire bash test/reftransientcheck.sh build/ripwire
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
BASE="${RIPWIRE_BASE_BIN:-}"
TMP="$( mktemp -d )" && [ -n "$TMP" ] && [ -d "$TMP" ] || { echo "reftransientcheck: mktemp -d failed"; exit 2; }
trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ fail=1; printf '  FAIL  %s\n' "$*"; return 0; }
info(){ printf '  INFO  %s\n' "$*" || fail=1; return 0; }
kMinRefs=300000        # ~18 MiB of rows: far above the footprint's other movers at the model phase
kTransientShare=0.5    # M2 12-08, this fixture: tip 0.06 warm / 0.26 cold; base c4d1ee8a1 1.06 / 1.16 (the rows held twice)

if ! "$BIN" --version 2>/dev/null | grep -q '^ripwire '; then
    echo "  FAIL  $BIN does not run"; echo "FAIL reftransientcheck"; exit 1
fi
if ! command -v python3 >/dev/null 2>&1; then
    echo "  SKIP  python3 not found (the fixture generator)"; echo "PASS reftransientcheck"; exit 0
fi
judged=0; [ "$( uname -s )" = Darwin ] && judged=1

# ---- the fixture: 1500 Python modules, each a class and two functions of attribute reads ----
W="$TMP/w"; mkdir -p "$W/pkg"
python3 - "$W/pkg" <<'PY'
import os, sys
root = sys.argv[1]
M, R = 1500, 60
for m in range( M ):
    nxt = ( m + 1 ) % M
    out = [ f"from pkg.mod{nxt} import Widget{nxt}, build_{nxt}", "", f"class Widget{m}:", "    def __init__( self ):" ]
    out += [ f"        self.f{k} = {k}" for k in range( 8 ) ]
    out += [ "", f"def build_{m}( w, other ):", "    total = 0" ]
    out += [ f"    total += w.f{k % 8} + other.f{( k + 1 ) % 8} + total * w.f{( k + 2 ) % 8}" for k in range( R ) ]
    out += [ "    return total", "", f"def drive_{m}():", f"    w = Widget{m}()", f"    o = Widget{nxt}()", f"    return build_{m}( w, o ) + build_{nxt}( o, w )", "" ]
    open( os.path.join( root, f"mod{m}.py" ), "w" ).write( "\n".join( out ) )
open( os.path.join( root, "__init__.py" ), "w" ).write( "" )
PY
sleep 3   # a file younger than the snapshot's racy slack (warmsnap.h kRacySlackNs, 2 s) is not pinned, and nothing is recorded
FOR='where does build total the widget fields'
SYM=build_7

# runs: XDG BIN NAME ARGS... — stdout to $TMP/NAME.out, stderr to $TMP/NAME.err, under the auto-cache at XDG
runx(){ local xdg="$1" bin="$2" name="$3"; shift 3; ( cd "$W" && env -u TMPDIR XDG_CACHE_HOME="$xdg" RIPWIRE_STATS=1 RIPWIRE_SNAPSHOT_STATS=1 "$bin" . "$@" >"$TMP/$name.out" 2>"$TMP/$name.err" </dev/null ); }
# field NAME PHASE KEY: KEY's value on the `[mem] phase=PHASE` line of NAME's stderr
field(){ grep -m1 "^\[mem\] phase=$2 " "$TMP/$1.err" | sed -E "s/.* $3=([^ ]+).*/\1/"; }
fam(){ grep -m1 "^\[mem\] family references " "$TMP/$1.err" | sed -E "s/.* $2=([^ ]+).*/\1/"; }

# ---- runs: cold, settle (the snapshot recorded whole), warm (served), --no-cache; the same three verbs on each ----
X="$TMP/xdg"; mkdir -p "$X"
runx "$X" "$BIN" cold --for="$FOR"     # status: (P)/(I) read what it printed
runx "$X" "$BIN" settle --for="$FOR"   # status: records MODEL + MODEL-RICH over the graph the cold run left; (P) reads the next run
runx "$X" "$BIN" warm --for="$FOR"     # status: as above
runx "$TMP/nc" "$BIN" nocache --no-cache --for="$FOR"   # status: as above
for v in "callers=$SYM" "uses=$SYM"; do
    n="${v%%=*}"
    runx "$X" "$BIN" "warm-$n" --for="$FOR" >/dev/null   # status: re-serves the rich model before the verb (its class switch)
    runx "$X" "$BIN" "warm-$n" "--$v"                     # status: (I) compares the bytes
    runx "$TMP/nc" "$BIN" "nocache-$n" --no-cache "--$v"  # status: as above
done

# ---- (P) ----
refs="$( fam warm size )"; rowb="$( fam warm row_b )"; capmib="$( fam warm cap_mib )"
stat="$( grep -m1 '^ripwire: snapshot-stats ' "$TMP/warm.err" )"
if [ -z "$refs" ] || [ -z "$stat" ]; then
    no "(P) premise: the warm --for printed no references family line (${refs:-none}) or no snapshot-stats line"
elif [ "$refs" -lt "$kMinRefs" ] || [ "$rowb" != 64 ]; then
    no "(P) premise: $refs references of ${rowb:-?} B (want >= $kMinRefs of 64 B)"
elif ! printf '%s\n' "$stat" | grep -q ' model=loaded ' || ! printf '%s\n' "$stat" | grep -q ' rich=loaded '; then
    no "(P) premise: the warm --for was not served whole: $stat"
else
    ok "(P) premise: $refs references of 64 B ($capmib MiB), the warm --for served whole (model=loaded rich=loaded)"
fi

# ---- (I) ----
compared=0; same=0
cmpout(){ compared=$(( compared + 1 )); if cmp -s "$TMP/$1.out" "$TMP/$2.out"; then same=$(( same + 1 )); else no "(I) $1 and $2 differ: $( cmp "$TMP/$1.out" "$TMP/$2.out" 2>&1 | head -1 )"; fi; }
for pair in "warm cold" "warm nocache" "warm-callers nocache-callers" "warm-uses nocache-uses"; do cmpout $pair; done
if [ -n "$BASE" ]; then
    if ! "$BASE" --version 2>/dev/null | grep -q '^ripwire '; then
        no "(I) RIPWIRE_BASE_BIN=$BASE does not run"
    else
        XB="$TMP/xdgb"; mkdir -p "$XB"
        runx "$XB" "$BASE" bcold --for="$FOR"   # status: compared below
        runx "$XB" "$BASE" bwarm --for="$FOR"   # status: as above
        runx "$TMP/nc" "$BASE" bnocache --no-cache --for="$FOR"   # status: as above
        for pair in "warm bwarm" "cold bcold" "nocache bnocache"; do cmpout $pair; done
    fi
fi
for o in warm cold nocache warm-callers warm-uses; do
    [ -s "$TMP/$o.out" ] || no "(I) $o printed nothing: a byte identity of two empty answers proves nothing"
done
if [ "$compared" -ge 4 ] && [ "$same" -eq "$compared" ]; then
    ok "(I) $same of $compared answer pairs byte-identical (warm, cold, --no-cache${BASE:+, base})"
fi

# ---- W and C: the transient at the model at rest ----
# share NAME: (peak_mib - cur_mib) at phase=model over the reference array's cap_mib, printed with 2 decimals; empty if unread
share(){
    local cur peak cap
    cur="$( field "$1" model cur_mib )"; peak="$( field "$1" model peak_mib )"; cap="$( fam "$1" cap_mib )"
    python3 -c 'import sys
try: c, p, a = map( float, sys.argv[1:] )
except ValueError: sys.exit( 0 )
print( "%.2f %.1f" % ( ( p - c ) / a, p - c ) if a > 0 else "" )' "$cur" "$peak" "$cap"
}
judge(){   # judge ARM NAME WHAT
    local s; s="$( share "$2" )"
    if [ -z "$s" ]; then
        if [ "$judged" -eq 1 ]; then no "($1) $3: no numeric phase=model / references line to read"; else info "($1) $3: unread on $( uname -s )"; fi
        return 0
    fi
    set -- "$1" "$2" "$3" ${s}
    if [ "$judged" -eq 0 ]; then
        info "($1) $3: transient $5 MiB = $4 x the reference array (not judged on $( uname -s ))"
    elif python3 -c 'import sys; sys.exit( 0 if float( sys.argv[1] ) < float( sys.argv[2] ) else 1 )' "$4" "$kTransientShare"; then
        ok "($1) $3: transient $5 MiB = $4 x the reference array (< $kTransientShare)"
    else
        no "($1) $3: transient $5 MiB = $4 x the reference array (want < $kTransientShare: the rows are held twice)"
    fi
}
judge W warm "warm --for (MODEL-RICH splice)"
judge C nocache "cold --for (RawRef to Reference)"

# ---- (N) ----
seen=0
for pair in "warm rich-splice" "nocache emit-refs"; do
    set -- $pair
    n="$( grep -c "^\[mem\] phase=$2 " "$TMP/$1.err" )"
    if [ "$n" -eq 1 ] && grep -qE "^\[mem\] phase=$2 cur_mib=[0-9.]+ peak_mib=[0-9.]+$" "$TMP/$1.err"; then
        seen=$(( seen + 1 ))
    else
        no "(N) $1: phase=$2 printed $n times, or without numeric readings"
    fi
done
[ "$seen" -eq 2 ] && ok "(N) one rich-splice and one emit-refs reading, both numeric"

if [ "$fail" -eq 0 ]; then echo "PASS reftransientcheck"; else echo "FAIL reftransientcheck"; exit 1; fi
