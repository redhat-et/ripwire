#!/usr/bin/env bash
# ackhintcheck.sh — ACK-ONLY-DISCOVERY (#1027; src/verbs_quality.h emitQdAckHintLine, src/cli.h --quality-ack help): bare
# --quality-ack accepts the WHOLE report, and a reporter acked 23 rows to accept one because --ack-only was easy to miss. Now
# the --quality-ack help line names --ack-only, and a --quality-delta that exits 2 on at most 3 canonical ids prints, on stderr
# after the gating line, the narrow ack ready to paste.
# ARMS (every positive arm is NEW: red on 1a12b711e)
#   (H1) --help: the --quality-ack line names --ack-only=ID.
#   (A1) one gating symbol (two gating rows, one id): exit 2, the hint line is exactly
#        `ripwire: to accept only these, not the whole report: --quality-ack="<reason>" --ack-only=gamma_fn`.
#   (A2) the hint works as printed: pasting it (a reason filled in) acks those rows, and the re-run exits 0 with no hint.
#   (A3) three gating symbols: one hint naming the three ids, comma-separated, in row order.
#   (N1) NEGATIVE: four gating symbols -> no hint (the whole-report case keeps its bytes); nothing gating -> no hint and no
#        gating line; the ack run itself prints no hint.
#   (A4) a C++ operator() id: the hint is single-quoted, and pasted through the shell as printed it acks the row.
#   (N2) NEGATIVE: an id that would also select another symbol's visible row (f0 selects f01) -> no hint.
#   (P)  PREMISE: each fixture's gating= is what the arm needs (counted from the XML), FAIL otherwise; arms seen, FAIL on zero.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${RIPWIRE_BIN:-${1:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN -- build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" ackhintcheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "ackhintcheck: git required"; exit 2; }
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "ackhintcheck: BIN=$BIN"
fail=0; seen=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; seen=$(( seen + 1 )); return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
HINT='ripwire: to accept only these, not the whole report: --quality-ack="<reason>" --ack-only='

# (H1)
if "$BIN" --help 2>&1 | grep -E '^    --quality-ack\[=REASON\] ' | grep -q -- '--ack-only=ID'; then ok "(H1) the --quality-ack help line names --ack-only=ID"
else no "(H1) the --quality-ack help line does not name --ack-only=ID: $( "$BIN" --help 2>&1 | grep -E '^    --quality-ack\[=REASON\] ' )"; fi

# A function per name, simple at baseline; `grow NAME` rewrites it markedly more complex and nested (complexity + nesting gate).
simple(){ printf 'inline int %s( int a )\n{\n    int t = 0;\n    for( int i = 0; i < a; ++i ) { if( i %% 2 == 0 ) t += i; else t -= i; }\n    return t;\n}\n' "$1"; }
grown(){ cat <<EOF
inline int $1( int a )
{
    int t = 0;
    for( int i = 0; i < a; ++i )
    {
        if( i % 2 == 0 )      { if( i % 3 == 0 ) t += i * 2; else t += i; }
        else if( i % 5 == 0 ) { if( i % 7 == 0 ) { if( i % 9 == 0 ) { if( i > 3 ) t -= i * 2; } } else t -= i; }
        else if( i % 11 == 0 ){ t += 1; }
        else                  { if( i > 100 ) { if( i > 200 ) { if( i > 300 ) t -= 1; } } else t += 3; }
    }
    return t;
}
EOF
}
# repo NAME GROWN-COUNT: four functions f0..f3 committed simple; the first GROWN-COUNT of them grown in the working tree
repo(){
    local d="$WORK/$1" n="$2" i
    mkdir -p "$d" && cd "$d" || exit 1
    git init -q . && git config user.email t@t && git config user.name t
    { echo '#pragma once'; for i in 0 1 2 3; do simple "f$i"; done; } > lib.h
    git add lib.h && git commit -qm base
    { echo '#pragma once'; for i in 0 1 2 3; do if [ "$i" -lt "$n" ]; then grown "f$i"; else simple "f$i"; fi; done; } > lib.h
}
qd(){ "$BIN" . --quality-delta --legend=compact "$@" >"$WORK/out.xml" 2>"$WORK/err.txt"; echo $?; }
gating(){ grep -oE '<quality-delta [^>]*' "$WORK/out.xml" | grep -oE ' gating="[0-9]+"' | grep -oE '[0-9]+'; }
hintline(){ grep -F -- 'ripwire: to accept only these' "$WORK/err.txt"; }

# (A1) one gating symbol
repo one 1; rc=$( qd ); g=$( gating )
if [ "$rc" = 2 ] && [ -n "$g" ] && [ "$g" -ge 1 ]; then
    h=$( hintline )
    if [ "$h" = "${HINT}f0" ]; then ok "(A1) one gating symbol (gating=$g): $h"; else no "(A1) hint line: '${h}'"; fi
else no "(A1) premise lost: rc=$rc gating=${g:-none}"; fi
# (A2) paste it
ack="$( hintline | sed 's/.*: --quality-ack="<reason>" //' )"
if [ -n "$ack" ]; then
    "$BIN" . --quality-delta --quality-ack="ackhintcheck probe" $ack >/dev/null 2>"$WORK/ackerr.txt"; arc=$?
    if grep -qF -- 'to accept only these' "$WORK/ackerr.txt"; then no "(N1) the ack run itself printed the hint"; else ok "(N1) the ack run prints no hint"; fi
    rc=$( qd )
    if [ "$arc" = 0 ] && [ "$rc" = 0 ] && [ -z "$( hintline )" ]; then ok "(A2) the pasted hint ($ack) acks them: re-run exits 0, no hint"
    else no "(A2) ack rc=$arc, re-run rc=$rc, hint='$( hintline )' ($( head -c 300 "$WORK/ackerr.txt" ))"; fi
else no "(A2) no hint to paste"; fi

# (A3) three gating symbols
repo three 3; rc=$( qd ); h=$( hintline )
if [ "$rc" = 2 ] && [ "$h" = "${HINT}f0,f1,f2" ]; then ok "(A3) three gating symbols: $h"
else no "(A3) rc=$rc hint='$h' gating=$( gating )"; fi

# (N1) four gating symbols, then nothing gating
repo four 4; rc=$( qd ); g=$( gating )
if [ "$rc" = 2 ] && [ -n "$g" ] && [ "$g" -ge 4 ] && [ -z "$( hintline )" ]; then ok "(N1) four gating symbols (gating=$g): no hint"
else no "(N1) four: rc=$rc gating=${g:-none} hint='$( hintline )'"; fi
repo none 0; rc=$( qd )
if [ "$rc" = 0 ] && [ "$( gating )" = 0 ] && [ -z "$( hintline )" ] && ! grep -q 'gating:' "$WORK/err.txt"; then ok "(N1) nothing gating: no hint, no gating line"
else no "(N1) none: rc=$rc gating=$( gating ) stderr=$( head -c 300 "$WORK/err.txt" )"; fi

# (N2) CR 4882519964 on #1030: an id is a SUBSTRING selector, so --ack-only=f0 also accepts a visible row of f01. f0 gates; f01 is a
# NEW flat function over the complexity bar (its new-symbol row prints but never gates: no ceiling, no tangle). A hint would accept f01's row too, against "only these": no hint.
# Premise: an f01 row is in the report, none of f01's rows gates, and f0 gates (else the arm judged nothing).
flat(){ printf 'inline int %s( int a )\n{\n    int t = 0;\n' "$1"; for i in $( seq 1 18 ); do printf '    if( a == %d ) { t += %d; }\n' "$i" "$i"; done; printf '    return t;\n}\n'; }
repo collide 1; flat f01 >> lib.h; rc=$( qd ); g=$( gating )
f01rows="$( tr '>' '\n' <"$WORK/out.xml" | grep '<r ' | grep 'sym="f01"' )"
if [ "$rc" = 2 ] && [ -n "$g" ] && [ "$g" -ge 1 ] && [ -n "$f01rows" ] && ! printf '%s' "$f01rows" | grep -q 'gating="1"'; then
    if [ -z "$( hintline )" ]; then ok "(N2) f0 gates and f01's row prints: --ack-only=f0 would accept both, so no hint"
    else no "(N2) the hint names an id that also selects another symbol's row: $( hintline )"; fi
else no "(N2) premise lost: rc=$rc gating=${g:-none} f01 rows: ${f01rows:-<none>}"; fi

# (A4) CR 4882519971 on #1030: a C++ call operator's id holds `()`, which a shell reads as syntax. The hint prints that list in
# single quotes, and the line pasted through the shell as printed acks the row (the re-run exits 0). A bare id list (A1) keeps
# its bytes.
mkdir -p "$WORK/callop" && cd "$WORK/callop" || exit 1
git init -q . && git config user.email t@t && git config user.name t
{ echo '#pragma once'; echo 'struct Op'; echo '{'; simple 'operator()' | sed 's/^inline //'; echo '};'; } > op.h
git add op.h && git commit -qm base
{ echo '#pragma once'; echo 'struct Op'; echo '{'; grown 'operator()' | sed 's/^inline //'; echo '};'; } > op.h
rc=$( qd ); h=$( hintline )
case "$h" in
    "${HINT}'"*"operator()'")
        ack="$( printf '%s' "$h" | sed 's/.*: --quality-ack="<reason>" //' )"
        sh -c "\"\$1\" . --quality-delta --quality-ack='ackhintcheck A4' $ack" sh "$BIN" >/dev/null 2>"$WORK/a4err.txt"; arc=$?
        rc2=$( qd )
        if [ "$arc" = 0 ] && [ "$rc2" = 0 ]; then ok "(A4) the operator() hint is single-quoted and works pasted through the shell: $h"
        else no "(A4) pasted '$ack': ack rc=$arc, re-run rc=$rc2 ($( head -c 300 "$WORK/a4err.txt" ))"; fi ;;
    *) no "(A4) rc=$rc: the operator() hint is not single-quoted: '${h}' gating=$( gating )" ;;
esac

# (P)
if [ "$seen" -lt 9 ]; then no "(P) only $seen arms passed of 9 (vacuous or lost premise)"; fi
if [ "$fail" -ne 0 ]; then echo "ackhintcheck: FAIL"; exit 1; fi
echo "ackhintcheck: PASS"
