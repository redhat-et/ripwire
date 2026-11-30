#!/usr/bin/env bash
# qdkindcountcheck.sh — every skill doc that counts the --quality-delta kinds says the binary's own count, and a kind list
# written beside the count names exactly the binary's kinds (lesson item 5, TRAIN V).
#
#   test/qdkindcountcheck.sh
#   RIPWIRE_BIN=asan/ripwire test/qdkindcountcheck.sh
#
# WHY THIS EXISTS. ge2 (11-21) added the thirteenth kind, tangle. The quality-bar and router SKILL.md files moved to "13 kinds",
# but skills/ripwire-router/primer.md (the always-loaded primer) kept "across 12 kinds (...)" with a twelve-name list, so an
# agent reading the primer never heard of tangle. A hand-kept count drifts; this gate derives it.
#
# THE CONTRACT THIS GATE PINS.
#   (P) the kind set comes from the binary: an unknown --quality-kinds value is refused (exit 1, nothing on stdout) naming
#       every kind. The set must be non-empty, or the gate FAILS (a binary that crashed or printed nothing proves nothing).
#   (C) every "<N> kinds" in skills/ripwire-*/**/*.md (the skills an agent loads; skills/CONSOLIDATION.md is a dated history
#       that quotes the counts of its day) says the binary's count. Zero such phrases FAILS (the glob or the regex broke).
#   (L) where "(" follows "<N> kinds", the parenthesised comma list names exactly the binary's kinds, order free.
#       Zero lists FAILS (the primer and SKILL.md files each carry one).
#
# Exit 0 = ALL PASS, non-zero = SOME FAILED.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )" || { echo "mktemp failed"; exit 2; }
[ -n "$TMP" ] && [ -d "$TMP" ] || { echo "mktemp gave no directory"; exit 2; }
trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }

# ── (P) the binary's kind set ──────────────────────────────────────────────────────────────────────────────────
mkdir -p "$TMP/empty"
( cd "$TMP/empty" && TMPDIR="$TMP/" "$BIN" . --quality-delta=A..B --quality-kinds=__no_such_kind__ --no-cache \
    > "$TMP/o" 2> "$TMP/e" < /dev/null ); rc=$?
sed -n 's/.*name one or more of: //p' "$TMP/e" | tr ',' '\n' | sed 's/^ *//; s/ *$//' | grep -v '^$' | sort -u > "$TMP/kinds"
nk=$( wc -l < "$TMP/kinds" | tr -d ' ' )
if [ "$rc" = 1 ] && [ ! -s "$TMP/o" ] && [ "$nk" -gt 0 ]; then ok "(P) the binary refuses an unknown kind naming $nk kinds: $( paste -sd, "$TMP/kinds" )"
else no "(P) no kind set from the binary: rc=$rc stdout=$( wc -c < "$TMP/o" | tr -d ' ' ) B kinds=$nk stderr: $( head -c 300 "$TMP/e" )"; fi

# ── (C) counts and (L) lists in the skill docs ─────────────────────────────────────────────────────────────────
if [ "$nk" -gt 0 ]; then
    python3 - "$ROOT/skills" "$TMP/kinds" > "$TMP/scan" 2>&1 <<'PY'; prc=$?
import os, re, sys
root, kinds = sys.argv[1], set( open( sys.argv[2] ).read().split() )
counts = lists = bad = 0
for d, _, fs in sorted( os.walk( root ) ):
    if not os.path.relpath( d, root ).startswith( 'ripwire-' ): continue   # the skills; skills/CONSOLIDATION.md is history
    for f in sorted( fs ):
        if not f.endswith( '.md' ): continue
        p = os.path.join( d, f ); rel = os.path.relpath( p, os.path.dirname( root ) ); t = open( p, encoding = 'utf-8' ).read()
        for m in re.finditer( r'\b(\d+)\s+kinds\b(\s*\(([^)]*)\))?', t ):
            line = t.count( '\n', 0, m.start() ) + 1; counts += 1
            if int( m.group( 1 ) ) != len( kinds ):
                bad += 1; print( f'COUNT {rel}:{line} says {m.group(1)} kinds, the binary has {len(kinds)}' )
            if m.group( 3 ) is None: continue
            lists += 1; named = { re.sub( r'\s+', '', x ) for x in m.group( 3 ).split( ',' ) if x.strip() }
            if named != kinds:
                bad += 1; print( f'LIST {rel}:{line} missing={sorted(kinds - named)} extra={sorted(named - kinds)}' )
print( f'SUMMARY counts={counts} lists={lists} bad={bad}' )
PY
    sed 's/^/        /' "$TMP/scan"
    sum=$( grep '^SUMMARY' "$TMP/scan" )
    nc=$( printf '%s' "$sum" | sed -n 's/.*counts=\([0-9]*\).*/\1/p' ); nl=$( printf '%s' "$sum" | sed -n 's/.*lists=\([0-9]*\).*/\1/p' )
    if [ "$prc" != 0 ] || [ -z "$sum" ]; then no "(C) the doc scan did not run (python rc=$prc)"
    elif [ "${nc:-0}" -eq 0 ]; then no "(C) no '<N> kinds' phrase found under skills/ripwire-*/ (the scan saw nothing)"
    elif grep -q '^COUNT ' "$TMP/scan"; then no "(C) $( grep -c '^COUNT ' "$TMP/scan" ) of $nc '<N> kinds' phrases disagree with the binary's $nk"
    else ok "(C) all $nc '<N> kinds' phrases under skills/ripwire-*/ say $nk"; fi
    if [ "$prc" != 0 ] || [ -z "$sum" ]; then no "(L) the doc scan did not run"
    elif [ "${nl:-0}" -eq 0 ]; then no "(L) no '<N> kinds (...)' list found under skills/ripwire-*/ (the scan saw nothing)"
    elif grep -q '^LIST ' "$TMP/scan"; then no "(L) $( grep -c '^LIST ' "$TMP/scan" ) of $nl kind lists differ from the binary's set"
    else ok "(L) all $nl kind lists name exactly the binary's $nk kinds"; fi
else
    no "(C) skipped: no kind set (see P)"; no "(L) skipped: no kind set (see P)"
fi

if [ "$fail" -eq 0 ]; then echo "qdkindcountcheck: ALL PASS"; else echo "qdkindcountcheck: SOME FAILED"; fi
exit "$fail"
