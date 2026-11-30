#!/usr/bin/env bash
# capdecaycheck.sh — gate for CAP-DECAY CD-1a (src/capdecay.h, src/capdecay_cpp.h, src/caplang.h; design of record
# tmp/orch-1129/cap-decay/DESIGN.md). The detector has no rows, no facet and no flag: --quality-delta builds it only when
# RW_CAPDECAY_DUMP names a file and appends one text dump per snapshot. This gate reads that dump.
#
#   gold arm (red on base) — the #867 readers at 9c53d4283: frozen lexical.h + forqsites.h (test/capdecayfixtures/cpp/
#                    gold-base) beside gold-chain.cpp, the verbs_for.h / subjectanchor.h call chain reduced to the calls the
#                    lineage walks. G1 (buildLowerNameIndex) and G2 (qsites::detail::candidates) must print as rows under
#                    kMaxUniqueQueryTerms. On #867's head text (gold-head, 16c6a9937) neither may print, while the cap is
#                    still found and still walked (the premise: the arm is not passing because the cap vanished).
#   shape arm      — the C++ positives and look-alikes of cpp/shapes, one expectation per line of expect.tsv.
#   language arm   — the Python, TypeScript and Rust shapes (synthetic, DESIGN §8.4): their CapLang rows are status Off,
#                    so the dump says py=off ts=off rs=off and holds no cap and no reader for them.
#   determinism    — two runs over one tree dump the same lines (cost and root= aside).
#   OFF arm        — the switch is the environment variable (no argv switch in CD-1a by design). Unset: no dump is
#                    written and stdout is byte-identical to the run with it set.
#   premise arm    — counts P seen, L seen, gold rows seen and fixtures per language, and FAILs on zero of any.
#
# Fixture sources are stored as NAME.EXT.in so the tree's own index never reads them; prep() copies them under their real
# names into a temporary git repo.
#
# Usage:  bash test/capdecaycheck.sh "$PWD/build/ripwire"
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/capdecayfixtures"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "  SKIP  capdecaycheck (git not available)"; exit 0; }
[ -f "$FIX/cpp/shapes/expect.tsv" ] || { echo "  FAIL  capdecaycheck: no fixtures at $FIX"; exit 1; }
unset RW_CAPDECAY_DUMP RW_REACH_DUMP

WORK="$( mktemp -d )" || { echo "  FAIL  capdecaycheck: mktemp -d failed"; exit 1; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "  FAIL  capdecaycheck: no temp dir"; exit 1; }
trap 'rm -rf "$WORK"' EXIT
echo "capdecaycheck: BIN=$BIN  (temp corpora)"

# ── harness ─────────────────────────────────────────────────────────────────────────────────────────────────────────
prep(){   # NAME SRC... → $WORK/NAME holds every SRC file (a *.in loses its suffix), committed; echoes the file count
    local name="$1" d="$WORK/$1" f n=0
    shift
    mkdir -p "$d" || return 1
    for f in "$@"; do
        [ -f "$f" ] || continue
        cp "$f" "$d/$( basename "${f%.in}" )" || return 1
        n=$(( n + 1 ))
    done
    ( cd "$d" && git init -q && git config user.email t@t && git config user.name t && git add -A && git commit -qm base ) >/dev/null 2>&1 || return 1
    echo "$n" >"$WORK/$name.files"
}
run_on(){   # NAME → $WORK/NAME.dump (every snapshot's dump), .first (the first), .out, .rc
    local d="$WORK/$1"
    ( cd "$d" && RW_CAPDECAY_DUMP="$WORK/$1.dump" "$BIN" . --quality-delta --no-cache >"$WORK/$1.out" 2>"$WORK/$1.err"; echo $? >"$WORK/$1.rc" )
    awk '/^capdecay v1 /{ n++ } n == 1' "$WORK/$1.dump" >"$WORK/$1.first" 2>/dev/null
}
ran_ok(){   # NAME: the delta run succeeded and wrote a dump (else no assertion below can read it)
    local rc
    rc="$( cat "$WORK/$1.rc" 2>/dev/null )"
    if { [ "$( cat "$WORK/$1.rc" 2>/dev/null )" = 0 ] || [ "$( cat "$WORK/$1.rc" 2>/dev/null )" = 2 ]; } && grep -q '<quality-delta ' "$WORK/$1.out" \
        && grep -q '^capdecay v1 ' "$WORK/$1.first"; then
        return 0
    fi
    no "$1: the delta run failed or wrote no dump (rc=$rc): $( head -c 300 "$WORK/$1.err" 2>/dev/null )"
    return 1
}
# The delta's stdout without its git-history budget comments: history walks are time-budgeted, so under load one run may cut
# a walk (history_cut=) that another finished (history_policy=). That comment moves with load, not with RW_CAPDECAY_DUMP.
stdout_norm(){ perl -pe 's/<!--history_.*?-->//g' "$1"; }
same_stdout(){ cmp -s <( stdout_norm "$1" ) <( stdout_norm "$2" ); }
# has_line FILE PREFIX FN WANT...: a line of FILE starting with PREFIX (after indent) whose in= is FN (or ends in ::FN) and
# carries every key=value of WANT
has_line(){
    local file="$1" prefix="$2" fn="$3"
    shift 3
    awk -v prefix="$prefix" -v fn="$fn" -v want="$*" '
        BEGIN { nw = split( want, w, " " ) }
        {
            line = $0 " "; sub( /^ +/, "", line )
            if( index( line, prefix " " ) != 1 ) next
            if( !( index( line, " in=" fn " " ) || index( line, "::" fn " " ) ) ) next
            okl = 1
            for( i = 1; i <= nw; i++ ) { if( w[i] != "-" && index( line, " " w[i] " " ) == 0 ) { okl = 0 } }
            if( okl ) { found = 1 }
        }
        END { exit found ? 0 : 1 }' "$file"
}

G="$FIX/cpp"
prep goldbase "$G/gold-base/"*.in "$G/gold-chain.cpp.in" >/dev/null || no "gold-base: fixture repo could not be created"
prep goldhead "$G/gold-head/"*.in "$G/gold-chain.cpp.in" >/dev/null || no "gold-head: fixture repo could not be created"
prep shapes "$G/shapes/"*.in >/dev/null || no "shapes: fixture repo could not be created"
for l in py ts rs; do
    prep "lang-$l" "$FIX/$l/"*.in >/dev/null || no "lang-$l: fixture repo could not be created"
done
for r in goldbase goldhead shapes lang-py lang-ts lang-rs; do
    run_on "$r" &
done
# The determinism reruns and the OFF run go in the same batch (each run is read-only: --no-cache, git --no-optional-locks):
# a run spends most of its wall time in git subprocesses, so a serial tail would double the gate's time.
for r in goldbase shapes; do
    ( cd "$WORK/$r" && RW_CAPDECAY_DUMP="$WORK/$r.again" "$BIN" . --quality-delta --no-cache >/dev/null 2>&1 ) &
done
( cd "$WORK/goldbase" && env -u RW_CAPDECAY_DUMP "$BIN" . --quality-delta --no-cache >"$WORK/off.out" 2>/dev/null; echo $? >"$WORK/off.rc" ) &
( cd "$WORK/goldbase" && RW_CAPDECAY_DUMP= "$BIN" . --quality-delta --no-cache >"$WORK/offempty.out" 2>"$WORK/offempty.err"; echo $? >"$WORK/offempty.rc" ) &
wait

# ── gold arm: G1 / G2 red on base, gone on #867's head ─────────────────────────────────────────────────────────────────
echo "── gold arm (#867 at 9c53d4283 vs head 16c6a9937)"
gold_seen=0
if ran_ok goldbase; then
    for fn in buildLowerNameIndex candidates; do
        if has_line "$WORK/goldbase.first" reader "$fn" row=1 class=d7 order=N^2 cap=kMaxUniqueQueryTerms; then
            ok "base: $fn prints as a d7 row under kMaxUniqueQueryTerms"
            gold_seen=$(( gold_seen + 1 ))
        else
            no "base: $fn is not a d7 row under kMaxUniqueQueryTerms — the recall floor (DESIGN §8.5) is broken"
            grep -E "(in=|::)$fn " "$WORK/goldbase.first" | head -3 | sed 's/^/        /'
        fi
    done
fi
if ran_ok goldhead; then
    capline="$( grep -E '^cap .* const=kMaxUniqueQueryTerms .* class=input ' "$WORK/goldhead.first" | head -1 )"
    hreaders="$( printf '%s\n' "$capline" | sed -n 's/.* readers=\([0-9]*\) .*/\1/p' )"
    if [ -n "$capline" ] && [ "${hreaders:-0}" -gt 0 ]; then
        ok "head premise: the cap is still an input cap and its walk found $hreaders reader(s)"
    else
        no "head premise: no input cap kMaxUniqueQueryTerms with readers on #867's head — the negative arm below would be vacuous"
    fi
    for fn in buildLowerNameIndex candidates; do
        if has_line "$WORK/goldhead.first" reader "$fn" row=1; then
            no "head: $fn still prints a row after #867's fix"
        elif has_line "$WORK/goldhead.first" reader "$fn" - || has_line "$WORK/goldhead.first" through "$fn" -; then
            ok "head: $fn is reached and prints no row"
        else
            no "head: the walk never reached $fn on #867's head — the negative arm would be vacuous"
        fi
    done
fi

# ── shape arm: cpp/shapes/expect.tsv ───────────────────────────────────────────────────────────────────────────────────
echo "── shape arm (cpp/shapes/expect.tsv)"
p_seen=0
l_seen=0
if ran_ok shapes; then
    S="$WORK/shapes.first"
    while IFS="$( printf '\t' )" read -r id kind fn want; do
        case "$id" in ''|'#'*) continue ;; esac
        # shellcheck disable=SC2086
        case "$kind" in
            row)    has_line "$S" reader "$fn" row=1 $want && r=0 || r=1 ;;
            reader) has_line "$S" reader "$fn" $want && r=0 || r=1 ;;
            cap)    has_line "$S" cap "$fn" $want && r=0 || r=1 ;;
            limit)  has_line "$S" limit "$fn" $want && r=0 || r=1 ;;
            nocap)  has_line "$S" cap "$fn" - && r=1 || r=0 ;;
            norow)  if has_line "$S" reader "$fn" row=1; then r=1
                    elif has_line "$S" reader "$fn" - || has_line "$S" through "$fn" -; then r=0
                    else r=2; fi ;;
            *)      no "$id: unknown expectation kind '$kind'"; continue ;;
        esac
        case "$r" in
            0) ok "$id $kind $fn ${want#-}"
               # A nocap pass proves no reach (the function may be unmodelled), and a P? row is no P: neither counts.
               case "$kind:$id" in nocap:*|*'?') ;; *:P*) p_seen=$(( p_seen + 1 )) ;; *) l_seen=$(( l_seen + 1 )) ;; esac ;;
            2) no "$id $kind $fn: the walk never reached it (no reader or through line names it) — the look-alike is vacuous" ;;
            *) no "$id $kind $fn $want"; grep -E "(in=|::)$fn " "$S" | head -3 | sed 's/^/        /' ;;
        esac
    done <"$G/shapes/expect.tsv"
fi

# ── language arm: Python / TypeScript / Rust are status Off ───────────────────────────────────────────────────────────
echo "── language arm (py, ts, rs: CapLang status Off)"
lang_seen=0
for l in py ts rs; do
    ran_ok "lang-$l" || continue
    n="$( cat "$WORK/lang-$l.files" 2>/dev/null || echo 0 )"
    head1="$( head -1 "$WORK/lang-$l.first" )"
    caps="$( sed -n 's/^capdecay-counts caps=\([0-9]*\) .*/\1/p' "$WORK/lang-$l.first" )"
    off="$( printf '%s' "$head1" | sed -n 's/.* off_files=\([0-9]*\) .*/\1/p' )"
    files="$( printf '%s' "$head1" | sed -n 's/.* files=\([0-9]*\) .*/\1/p' )"
    # off_files= counts the indexed files of an Off language: it moves with the input, so a run that never saw the fixture fails.
    if [ "${n:-0}" -gt 0 ] && [ "${off:-0}" = "$n" ] && [ "${files:-x}" = 0 ] && printf '%s' "$head1" | grep -q " $l=off " && [ "${caps:-x}" = 0 ] \
        && ! grep -q '^  reader ' "$WORK/lang-$l.first"; then
        ok "$l: off_files=$off of $n fixture file(s), files=0 read; the dump says $l=off with caps=0 and no reader"
        lang_seen=$(( lang_seen + 1 ))
    else
        no "$l: expected off_files=$n, files=0, $l=off, caps=0 and no reader; header: $head1 caps=$caps"
    fi
done

# ── determinism: a second run over the same tree dumps the same lines ───────────────────────────────────────────────────
# (A clean tree compares the working tree with HEAD, which --quality-delta answers from one snapshot, so the check is two runs.)
echo "── determinism"
for r in goldbase shapes; do
    [ -s "$WORK/$r.first" ] || continue
    awk '/^capdecay v1 /{ n++ } n == 1' "$WORK/$r.again" >"$WORK/$r.second" 2>/dev/null
    if [ ! -s "$WORK/$r.second" ]; then
        no "$r: the second run wrote no dump"
    elif diff -q <( grep -v '^capdecay-cost ' "$WORK/$r.first" | sed '/^capdecay v1 /s/ root=[^ ]*//' ) <( grep -v '^capdecay-cost ' "$WORK/$r.second" | sed '/^capdecay v1 /s/ root=[^ ]*//' ) >/dev/null; then
        ok "$r: two runs dump $( wc -l <"$WORK/$r.first" | tr -d ' ' ) identical lines"
    else
        no "$r: two runs' dumps differ"
    fi
done

# ── OFF arm: unset = no dump, stdout byte-identical either way ─────────────────────────────────────────────────────────
echo "── OFF arm (switch: RW_CAPDECAY_DUMP; CD-1a has no argv switch)"
offrc="$( cat "$WORK/off.rc" 2>/dev/null )"
echo "  effective switch: ON RW_CAPDECAY_DUMP=$WORK/goldbase.dump (rc=$( cat "$WORK/goldbase.rc" )), OFF unset (rc=$offrc)"
if { [ "$( cat "$WORK/off.rc" 2>/dev/null )" = 0 ] || [ "$( cat "$WORK/off.rc" 2>/dev/null )" = 2 ]; } && grep -q '<quality-delta ' "$WORK/off.out" && same_stdout "$WORK/off.out" "$WORK/goldbase.out"; then
    ok "OFF: stdout byte-identical to the ON run, history-budget comments aside ($( wc -c <"$WORK/off.out" | tr -d ' ' ) B)"
else
    no "OFF: stdout differs from the ON run, or the OFF run failed (rc=$offrc)"
fi
erc="$( cat "$WORK/offempty.rc" 2>/dev/null )"
if { [ "$( cat "$WORK/offempty.rc" 2>/dev/null )" = 0 ] || [ "$( cat "$WORK/offempty.rc" 2>/dev/null )" = 2 ]; } && same_stdout "$WORK/offempty.out" "$WORK/goldbase.out" && ! grep -q 'RW_CAPDECAY_DUMP' "$WORK/offempty.err"; then
    ok "OFF: RW_CAPDECAY_DUMP= (empty) is off too: stdout byte-identical, no dump error (rc=$erc)"
else
    no "OFF: the empty RW_CAPDECAY_DUMP= run differs from the ON run's stdout or tried to write a dump (rc=$erc)"
    cmp <( stdout_norm "$WORK/offempty.out" ) <( stdout_norm "$WORK/goldbase.out" ) 2>&1 | head -2 | sed 's/^/        /'
    grep 'RW_CAPDECAY_DUMP' "$WORK/offempty.err" | head -2 | sed 's/^/        /'
fi
if ls "$WORK"/goldbase/*.dump >/dev/null 2>&1; then
    no "OFF: a dump was written inside the repo"
elif [ -s "$WORK/goldbase.dump" ]; then
    ok "OFF: no dump with the switch unset; the ON dump holds $( grep -c '^cap ' "$WORK/goldbase.first" ) cap line(s) (ON and OFF differ)"
else
    no "OFF: the ON dump is empty, so ON and OFF do not differ (GATE-CONTRACT 1)"
fi

# ── premise arm ────────────────────────────────────────────────────────────────────────────────────────────────────────
echo "── premise (gold=$gold_seen of 2, P seen=$p_seen, L seen=$l_seen, languages Off-checked=$lang_seen of 3)"
[ "$gold_seen" -gt 0 ] || no "premise: no gold row seen"
[ "$p_seen" -gt 0 ] || no "premise: zero C++ positives seen"
[ "$l_seen" -gt 0 ] || no "premise: zero C++ look-alikes seen"
[ "$lang_seen" -gt 0 ] || no "premise: zero Off-language fixtures checked"

if [ "$fail" = 0 ]; then
    echo "capdecaycheck: PASS"
    exit 0
fi
echo "capdecaycheck: FAIL"
exit 1
