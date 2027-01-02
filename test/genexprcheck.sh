#!/usr/bin/env bash
# genexprcheck.sh -- generator function expressions bound to a declarator are definitions.
#
# RED-FIRST: before the tags.scm fix, f and g are missing from the map and
# --defs=f/g are not found; the four controls pass.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/genexprfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write PASS: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
body(){ perl -0pe 's/<!--.*?-->//gs' "$1"; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" genexprcheck   # a binary that cannot run fails every arm: stop before them
[ -d "$FIX" ] || { echo "no fixture at $FIX"; exit 2; }

echo "genexprcheck: BIN=$BIN FIX=$FIX"

for lang in ts tsx js; do
    ext="$lang"
    D="$FIX/$lang"
    "$BIN" "$D" --no-cache --top-k=500 >"$TMP/$lang.map" 2>/dev/null
    MAP="$( body "$TMP/$lang.map" )"
    count(){ printf '%s' "$MAP" | grep -o "n=\"$1\"" | wc -l | tr -d ' '; }

    for sym in aFnExpr asyncArrow genDecl asyncGenDecl f g; do
        c="$( count "$sym" )"
        if [ "$c" = 1 ]; then
            ok "$lang: map has $sym exactly once"
        else
            no "$lang: map $sym count=$c"
        fi
    done

    for sym in f g; do
        "$BIN" "$D" --no-cache --defs="$sym" >"$TMP/$lang.$sym.xml" 2>"$TMP/$lang.$sym.err"
        rc=$?
        XML="$( body "$TMP/$lang.$sym.xml" )"
        NAME="$( printf '%s' "$XML" | grep -o '<name [^>]*>' | head -1 )"

        if [ "$rc" -eq 0 ] \
           && printf '%s' "$NAME" | grep -q "q=\"$sym\"" \
           && printf '%s' "$NAME" | grep -q ' defs="1"'; then
            ok "$lang: --defs=$sym is one definition"
        else
            no "$lang: --defs=$sym rc=$rc name=$NAME err=$(tr '\n' ' ' <"$TMP/$lang.$sym.err")"
        fi

        if printf '%s' "$XML" | grep -q "p=\"[^\"]*forms\\.$ext:"; then
            ok "$lang: $sym definition is in forms.$ext"
        else
            no "$lang: $sym definition not in forms.$ext"
        fi
    done
    for target in helperA helperB; do
        "$BIN" "$D" --no-cache --callers="$target" \
            >"$TMP/$lang.callers.$target.xml" 2>"$TMP/$lang.callers.$target.err"
        rc=$?
        XML="$( body "$TMP/$lang.callers.$target.xml" )"

        if [ "$target" = helperA ]; then
            good=f
            bad=g
        else
            good=g
            bad=f
        fi

        if [ "$rc" -eq 0 ] \
           && printf '%s' "$XML" | grep -q "n=\"$good\"" \
           && ! printf '%s' "$XML" | grep -q "n=\"$bad\""; then
            ok "$lang: --callers=$target attributes to $good only"
        else
            no "$lang: --callers=$target wrong attribution: $(printf '%s' "$XML" | grep -o 'n="[^"]*"' | tr '\n' ' ')"
        fi
    done
done

exit "$fail"