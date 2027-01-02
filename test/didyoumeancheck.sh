#!/usr/bin/env bash
# didyoumeancheck.sh — gate for A3-F16a/b:
#
#   (a) every SYM-taking verb's "not found" stderr message ("ripwire: --X symbol not found: Y") now
#       appends a nearest-name suggestion ("(did you mean 'Z'?)") when a plausible near-miss exists in
#       the corpus. Covers --callers/--callees/--around/--expand/--lego/--path/--impact/--mentions/--owners.
#   (b) --graph-query parse errors append a one-line grammar reminder + worked example ("grammar: ...")
#       exactly once per error (not once per token consumed during the recursive-descent unwind).
#   (F) flags: a valued flag typed bare (`--callers`) gets its `--callers=` empty-value refusal, never "unknown flag"
#       (F1, every valued spelling); an unknown flag with a close spelling names it — `unknown flag 'X' — did you mean Y?`
#       (F2); nothing close gives the plain refusal (F3); a hint names only a flag src/cli.h lists in kSafeFlags, never one in
#       kActingFlags (writes, runs a command, fetches, listens, drops a safety check): F4 the named near misses, F5 every 1-char
#       deletion of every flag, bare and `=x`; a bare typo of a valued flag names its `--X=` (F6); `--callers target` (F7).
#   (H) `--help=FLAG` for a flag no row defines prints the rows that name it on their first line, else every row that names
#       it (H1, with byte bounds); a miss still misses (H2).
#   (P) the path near miss ("did you mean 'PATH'? a path SUFFIX is enough") prints PATH root-relative (P1).
#
# Reuses test/queryfix (functions d1..d4, hot/caller_a/caller_b/rec, struct Gadget — already hand-verified
# by querycheck.sh) so no new fixture is needed. Near-miss typos below are single/double-character edits
# of real symbol names in that fixture.
#
# Usage:
#   test/didyoumeancheck.sh
#   RIPWIRE_BIN=asan/ripwire test/didyoumeancheck.sh
#
# Exits non-zero on any failure; prints PASS/FAIL per check and ALL PASS on success.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
. "$ROOT/test/lib/cxxflags.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
FIX="$ROOT/test/queryfix"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0

ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
[ -d "$FIX" ] || { echo "no test/queryfix dir — fixture missing"; exit 2; }

echo "didyoumeancheck: BIN=$BIN  CORPUS=$FIX"

# ═══════════════════════════════════════════════════════════════════════════
echo
echo "=== A3-F16a: nearest-name suggestion on SYM-verb 'not found' errors ==="
# ═══════════════════════════════════════════════════════════════════════════

check_dym(){
    # $1 = human label, $2.. = ripwire args (after FIX); asserts stderr has "did you mean 'EXPECT'" where
    # EXPECT is $3 (the 3rd positional after label/expect is passed as the rest of the args array)
    local label="$1" expect="$2"; shift 2
    local out
    out="$( "$BIN" "$FIX" "$@" --no-cache 2>&1 1>/dev/null )"
    if printf '%s' "$out" | grep -qF "did you mean '$expect'"; then
        ok "$label: suggests '$expect' ($out)"
    else
        no "$label: no plausible 'did you mean $expect' in: $out"
    fi
}

# one-character-off typos of real fixture symbols, each on the not-found path of a different verb.
check_dym "--callers"  "hot"       --callers=hott
check_dym "--callees"  "d1"        --callees=d11
check_dym "--around"   "caller_a"  --around=caller_A
check_dym "--expand"   "rec"       --expand=recc
check_dym "--lego"     "Gadget"    --lego=Gadgett
check_dym "--path"     "d4"        --path=d44,d1
check_dym "--impact"   "caller_b"  --impact=caller_B
check_dym "--mentions" "hot"       --mentions=hott
check_dym "--owners"   "d2"        --owners=d22

# ═══════════════════════════════════════════════════════════════════════════
echo
echo "=== A3-F16b: --graph-query parse errors carry a grammar reminder ==="
# ═══════════════════════════════════════════════════════════════════════════

check_grammar(){
    local label="$1" expr="$2"
    local out
    out="$( "$BIN" "$FIX" --graph-query="$expr" --no-cache 2>&1 1>/dev/null )"
    if printf '%s' "$out" | grep -q 'grammar:'; then
        ok "$label: error carries a 'grammar:' reminder"
    else
        no "$label: missing 'grammar:' reminder in: $out"
    fi
    # exactly one "grammar:" line — not one per token during the recursive-descent unwind
    local n
    n="$( printf '%s' "$out" | grep -c 'grammar:' )"
    [ "$n" = 1 ] \
        && ok "$label: exactly one 'grammar:' line (not per-token)" \
        || no "$label: expected exactly 1 'grammar:' line, got $n"
    # the worked example is present too
    printf '%s' "$out" | grep -qF 'and(callers(name(' \
        && ok "$label: worked example present" \
        || no "$label: worked example missing"
}

check_grammar "unclosed-paren"  'callers(name("x")'
check_grammar "unknown-op"      'frobnicate(all)'
check_grammar "bad-kind"        'kind(all,bogus)'
check_grammar "nested-unclosed" 'and(callers(name("hot"),2),kind(all,fn)'

# ═══════════════════════════════════════════════════════════════════════════
echo
echo "=== §P12.1: true edit-distance suggester (self-corpus — needs a real decoy in-prefix) ==="
# ═══════════════════════════════════════════════════════════════════════════
# test/queryfix is too small to exercise the old bug (shared-prefix*4 - |lenDelta|): it needs a corpus with
# an unrelated symbol that shares a long prefix with the typo. ripwire's own src/ has exactly that —
# src/search.h's parseAlt() shares "pars"/"pare" with a typo'd parseArgs and used to outscore it. Run
# against ROOT itself so parseArgs/buildGraph/runEval (real ripwire symbols) are in the pool.
check_dym_self(){
    local label="$1" expect="$2"; shift 2
    local out
    out="$( "$BIN" "$ROOT" "$@" --no-cache 2>&1 1>/dev/null )"
    if printf '%s' "$out" | grep -qF "did you mean '$expect'"; then
        ok "$label: suggests '$expect' ($out)"
    else
        no "$label: no plausible 'did you mean $expect' in: $out"
    fi
}

check_dym_self "--callers=parsArgs (1-edit; parseAlt is the old false winner)"  "parseArgs"  --callers=parsArgs
check_dym_self "--callers=pareArgs (1-edit; parseAlt is the old false winner)"  "parseArgs"  --callers=pareArgs
check_dym_self "--callers=buildGrap (1-edit insert)"                           "buildGraph" --callers=buildGrap
check_dym_self "--callers=runEva (1-edit insert)"                              "runEval"    --callers=runEva

# §P10.2-era regression: a src/-prefixed unqualified typo on --uses must resolve to the REAL symbol, not
# the constant nonsense suggestion "srcmut_sigchange" (the old "file:" prefix poisoning the suggester bug).
out="$( "$BIN" "$ROOT" --uses=src/graph.h:buildGrap --no-cache 2>&1 1>/dev/null )"
if printf '%s' "$out" | grep -q 'srcmut_sigchange'; then
    no "src/-prefixed typo: constant nonsense suggestion srcmut_sigchange is back: $out"
else
    ok "src/-prefixed typo: no constant nonsense suggestion"
fi
printf '%s' "$out" | grep -qF "did you mean 'buildGraph'" \
    && ok "src/-prefixed typo: suggests real symbol 'buildGraph'" \
    || no "src/-prefixed typo: expected 'did you mean buildGraph' in: $out"

# ═══════════════════════════════════════════════════════════════════════════
echo
echo "=== sanity: a genuinely-missing symbol with NO plausible near-miss doesn't fabricate one ==="
# ═══════════════════════════════════════════════════════════════════════════

# a wildly different name should either get no suggestion or a low-quality one — we only assert the
# command still exits non-zero and prints the base "not found" message (never crashes/hangs).
out="$( perl -e 'alarm 8; exec @ARGV' "$BIN" "$FIX" --callers=zzzzzzzzzzzzzzzzzzzz --no-cache 2>&1 1>/dev/null )"
rc=$?
{ [ "$rc" = 1 ] && printf '%s' "$out" | grep -q 'symbol not found'; } \
    && ok "wildly-unmatched name: still exits 1 with a 'not found' message (no crash/hang)" \
    || no "wildly-unmatched name: unexpected exit/output ($rc: $out)"

# ═══════════════════════════════════════════════════════════════════════════
echo
echo "=== X9(e): did-you-mean must NEVER offer a markdown Section title for a code-symbol typo ==="
# ═══════════════════════════════════════════════════════════════════════════
# Isolated copy of queryfix + a markdown doc whose H1 heading ("hottt") scores HIGHER against the query
# "hott" than the real code symbol "hot" does under didYouMean's prefix+length-delta scoring: "hottt" vs
# "hott" = prefix 4, lenDelta 1 -> score 15; "hot" vs "hott" = prefix 3, lenDelta 1 -> score 11. "hottt" is
# deliberately NOT an exact match for the query (that would resolve as a real hit, never reaching
# did-you-mean at all) — it only needs to OUTSCORE "hot" in the candidate pool. Before the X9(e) fix,
# didYouMean's shared pool included Section symbols, so the suggestion would be the markdown heading
# "hottt", not the code symbol "hot": a nonsensical suggestion for a --callers/--impact/--around/etc.
# typo. The fix excludes SymKind::Section from the pool.
SECFIX="$TMP/secfix"; mkdir -p "$SECFIX/src"
cp "$FIX"/src/*.cpp "$SECFIX/src/" 2>/dev/null
cat > "$SECFIX/docs.md" <<'EOF'
# hottt

Unrelated documentation content — a markdown Section symbol whose title outscores the code symbol "hot"
against the query typo "hott" below, under the plain prefix+length-delta metric.
EOF

secout="$( "$BIN" "$SECFIX" --callers=hott --no-cache 2>&1 1>/dev/null )"
secrc=$?
[ "$secrc" = 1 ] || no "X9(e) setup: --callers=hott should still exit 1 (got $secrc)"
printf '%s' "$secout" | grep -q "did you mean 'hottt'" \
    && no "X9(e): did-you-mean suggested the markdown Section title 'hottt' (should be excluded)" \
    || ok "X9(e): markdown Section title 'hottt' NOT suggested"
printf '%s' "$secout" | grep -q "did you mean 'hot'" \
    && ok "X9(e): correctly falls back to the real code symbol 'hot' instead" \
    || { no "X9(e): expected a fallback suggestion of 'hot', got: $secout"; }

# ═══════════════════════════════════════════════════════════════════════════
echo
echo "=== M9: the EDIT verbs share the read verbs' near-miss policy (one suggester, not two) ==="
# ═══════════════════════════════════════════════════════════════════════════
# capture-audit 2026-09-04, lens 6 F8. The three edit verbs had their OWN candidate ranker — a
# case-folded shared-prefix score minus length delta — so they answered:
#     --replace-symbol-body=DoesNotExist  → "nearest: do_snake_one, do_snake_two, docDriftText, …"
#     --insert-before-symbol=<one-edit typo> → the right name, but buried in four prefix neighbours
# Prefix neighbours of a name that has no near-miss are noise dressed as help: an agent that acts on
# `do_snake_one` for `DoesNotExist` edits the wrong function. The read verbs' didYouMean has said for a
# long time that no plausible candidate is an honest answer. The property below is CONSISTENCY, not
# "always suggest something": on the SAME input, the read and edit surfaces agree.
#
# The other two halves of F8: the refusal names the FLAG (all three verbs said "ripwire edit:", so a log
# could not tell them apart), and a `--edit-target-file` that matches no indexed file blames the PATH half
# instead of the symbol ("'size' not found under path 'svectr.h'" for a path that was never indexed).
EDITFIX="$TMP/editfix"; mkdir -p "$EDITFIX"
printf 'int rankGraphTeleport( int x ) { return x + 1; }\nint helperTwo( int y ) { return y; }\n' > "$EDITFIX/one.cpp"
printf 'payload\n' > "$TMP/payload.txt"

for verb in --replace-symbol-body --insert-before-symbol --insert-after-symbol; do
    # (a) a one-edit typo names the SAME candidate the read verbs name
    out="$( "$BIN" "$EDITFIX" "$verb=rankGraphTeleporr" --edit-payload="$TMP/payload.txt" --no-cache 2>&1 1>/dev/null )"
    printf '%s' "$out" | grep -qF "rankGraphTeleport" \
        && ok "M9 $verb: a one-edit typo names rankGraphTeleport" \
        || no "M9 $verb: no near-miss for a one-edit typo: $out"
    # (b) a name with NO plausible near-miss gets NO candidate list (the read verbs' contract)
    out="$( "$BIN" "$EDITFIX" "$verb=DoesNotExist" --edit-payload="$TMP/payload.txt" --no-cache 2>&1 1>/dev/null )"
    printf '%s' "$out" | grep -qF "nearest:" \
        && no "M9 $verb=DoesNotExist: invented a candidate list from prefix neighbours: $out" \
        || ok "M9 $verb=DoesNotExist: no fabricated candidates (nothing is within edit distance)"
    # (c) the refusal names the verb's own flag
    printf '%s' "$out" | grep -qF -- "$verb" \
        && ok "M9 $verb: the refusal names the flag" \
        || no "M9 $verb: refusal does not name the flag (three verbs, one indistinguishable prefix): $out"
done

# (d) a --edit-target-file matching no indexed file diagnoses the PATH half
out="$( "$BIN" "$EDITFIX" --replace-symbol-body=rankGraphTeleport --edit-target-file=nosuchfile.h \
        --edit-payload="$TMP/payload.txt" --no-cache 2>&1 1>/dev/null )"
printf '%s' "$out" | grep -qiE "no indexed file|PATH half" \
    && ok "M9 --edit-target-file=<unindexed>: the PATH half is named as the fault" \
    || no "M9 --edit-target-file=<unindexed>: the refusal blames the symbol for a path fault: $out"

# (e) the read verbs are unchanged on the same two inputs (the consistency this arm is really pinning)
out="$( "$BIN" "$EDITFIX" --callers=DoesNotExist --no-cache 2>&1 1>/dev/null )"
printf '%s' "$out" | grep -qF "did you mean" \
    && no "M9 --callers=DoesNotExist: the read verb fabricated a candidate too" \
    || ok "M9 --callers=DoesNotExist: no candidate — the same answer the edit verbs now give"

OBJ="$(dirname "$BIN")/CMakeFiles/ripwire.dir"
if [ ! -f "$OBJ/flags.make" ] || [ ! -f "$OBJ/link.txt" ]; then
    no "(U) missing CMake flags or link command under $OBJ: the unit arm needs a Unix Makefiles build"
elif ! cxxflags_load "$OBJ/flags.make"; then
    no "(U) cannot parse $OBJ/flags.make without executing it"
else
    CXX="$( awk 'NR==1{ print $1; exit }' "$OBJ/link.txt" )"
    [ -n "$CXX" ] && command -v "$CXX" >/dev/null 2>&1 || CXX="$( command -v c++ || command -v clang++ )"
    diag="$OBJ/src/infra/diagnostics.cpp.o"
    [ -f "$diag" ] || diag=''
    if "$CXX" "${CXX_FLAGS[@]}" "${CXX_DEFINES[@]}" -D_LIBCPP_HARDENING_MODE=_LIBCPP_HARDENING_MODE_DEBUG -D_GLIBCXX_ASSERTIONS \
         "${CXX_INCLUDES[@]}" -I"$ROOT/src" "$ROOT/test/didyoumean_unit.cpp" ${diag:+"$diag"} -o "$TMP/didyoumean_unit" >"$TMP/u_build.log" 2>&1; then
        "$TMP/didyoumean_unit" >"$TMP/u_run.log" 2>&1
        urc=$?
        n="$( grep -c '^  PASS  ' "$TMP/u_run.log" )"
        { [ "$urc" = 0 ] && [ "$n" -ge 11 ]; } \
            && ok "(U) didyoumean_unit: $n case(s) hold" \
            || no "(U) didyoumean_unit rc=$urc, $n case(s) passed: $(grep -m6 -E 'FAIL|assert|Assertion|out of bounds' "$TMP/u_run.log")"
    else
        no "(U) didyoumean_unit does not compile: $(grep -m6 'error' "$TMP/u_build.log")"
    fi
fi

echo; echo "=== casing conventions (#1099) ==="
CONV="$TMP/convfix"
DUP="$TMP/dup"
mkdir -p "$CONV" "$DUP" "$TMP/tord1" "$TMP/tord2" || exit 2
check_callers_miss(){
    local dir="$1" typed="$2" expect="$3" out rc got
    out="$( "$BIN" "$dir" --callers="$typed" --no-cache 2>&1 >/dev/null )"
    rc=$?
    got="$( printf '%s' "$out" | sed -n "s/.*did you mean '\([^']*\)'.*/\1/p" )"
    [[ "$rc" = 1 && "$got" = "$expect" && "$out" == *"--callers symbol not found:"* ]] \
        && ok "${dir##*/} $typed -> '${got:-<none>}'" \
        || no "${dir##*/} $typed: expected '${expect:-<none>}' (rc=$rc): $out"
}
printf 'function %s(a) { return a; }\n' loadRemoteUserProfileCache flush_pending_write_ahead_log mergeGate merge_gates _ __init__ _init __add__ _add _____save ____save __run run__ perimeter \
    celsius_to_fahrenheit intToString str2int vec2_normalize atan2_fast bytes_per_second home_vs_away evictCache braceStart a_b_c_d_e_f alpha_beta_go >"$CONV/a.js"
for pair in "load_remote_user_profile_cache:loadRemoteUserProfileCache" "load-remote-user-profile-cache:loadRemoteUserProfileCache" "flushPendingWriteAheadLog:flush_pending_write_ahead_log" \
    "merge_gate:mergeGate" "load_remote_user_session_store:" "________:" "__:_" "perimeXYZ:perimeter" "perimWXYZ:" "init:_init" "_add__:__add__" "save:____save" "save_:____save" "run:run__" "saveFile:" \
    "load_remote_user_profle_cache:loadRemoteUserProfileCache" "load_remote_user_profile_cach:loadRemoteUserProfileCache" "flushPendngWriteAheadLg:flush_pending_write_ahead_log" \
    "remote_load_user_profile_cache:loadRemoteUserProfileCache" "pendingFlushWriteAheadLog:flush_pending_write_ahead_log" "remxte_load_user_profile_cache:loadRemoteUserProfileCache" \
    "fahrenheit_to_celsius:" "string_to_int:" "int2str:" "second_per_bytes:" "away_vs_home:" "normalize_vec2:vec2_normalize" "fast_atan2:atan2_fast" \
    "cache_evict:evictCache" "_start_trace:" "axcdxf:" "beta_alpha_no:"; do
    check_callers_miss "$CONV" "${pair%%:*}" "${pair#*:}"
done
# One edit beats a word swap in both definition orders.
printf 'function %s(a) { return a; }\n' cache_evicts evictCache >"$TMP/tord1/a.js"
printf 'function %s(a) { return a; }\n' evictCache cache_evicts >"$TMP/tord2/a.js"
check_callers_miss "$TMP/tord1" cache_evict cache_evicts
check_callers_miss "$TMP/tord2" cache_evict cache_evicts
"$BIN" "$CONV" --defs=load_remote_user_profile_cache --no-cache >"$TMP/defs.xml" 2>/dev/null
rc=$?
[ "$rc" = 1 ] && grep -q '<defs [^>]*found="0"[^>]* near="loadRemoteUserProfileCache"' "$TMP/defs.xml" \
    && ok "--defs suggests folded name without resolving" \
    || no "--defs miss/near failed (rc=$rc)"

printf 'function %s() {}\n' foo_bar foo__bar foo___bar foo____bar foo_____bar foo______bar >"$DUP/a.js"
printf 'function foo_bar() {}\n' >"$DUP/b.js"
cp -R "$CONV" "$CONV.before" && cp -R "$DUP" "$DUP.before" || exit 2
check_edit_miss(){
    local dir="$1" typed="$2" want="${3-}" out rc
    out="$( "$BIN" "$dir" --replace-symbol-body="$typed" --edit-payload="$TMP/payload.txt" --no-cache 2>&1 >/dev/null )"
    rc=$?
    local miss="symbol '$typed' not found"
    if [[ "$rc" = 1 && "$out" == *"$miss"* ]] && diff -r "$dir.before" "$dir" &&
        case "$dir:$want" in
            "$DUP":*) [[ "$out" == *"$miss; nearest: $want" ]] ;;
            *:) [[ "$out" != *"nearest:"* ]] ;;
            *) [[ "$out," == *"$miss; nearest: $want,"* ]] ;;
        esac
    then ok "edit refusal $typed -> ${want:-<none>}"
    else no "edit refusal $typed failed (rc=$rc): $out"
    fi
}
check_edit_miss "$CONV" load_remote_user_profile_cache loadRemoteUserProfileCache
check_edit_miss "$CONV" init '_init, __init__'
check_edit_miss "$CONV" _add__ '__add__, _add'
for inv in fahrenheit_to_celsius string_to_int int2str second_per_bytes away_vs_home; do
    check_edit_miss "$CONV" "$inv"
done
check_edit_miss "$DUP" foobar 'foo_bar, foo__bar, foo___bar, foo____bar, foo_____bar'

# ═══════════════════════════════════════════════════════════════════════════
echo
echo "=== flags: a valued flag typed bare, and the near miss of an unknown flag ==="
# ═══════════════════════════════════════════════════════════════════════════
# (F1) A valued flag typed BARE (`--callers`, no '=') is that flag with an empty value, so it gets the empty-value refusal
# its row carries, never "unknown flag". Every `--X=` spelling is harvested twice — from --help=all and from parseArgs'
# own `startsWith( a, "--X=" )` arms in src/cli.h — so a new hand-written arm missing from kHandWrittenValuePrefixes fails here.
FLAGDIR="$TMP/flagfix"; mkdir -p "$FLAGDIR/src" || exit 2
printf 'int parseArgs( int n ) { return n; }\n' > "$FLAGDIR/src/a.c"
runflag(){ # $1 = out prefix, $2.. = args; stdin closed, 60 s guard (macOS has no timeout)
    local o="$1"; shift
    perl -e 'alarm 60; exec @ARGV' "$BIN" "$FLAGDIR" "$@" --no-cache </dev/null >"$o.out" 2>"$o.err"
}
runflag "$TMP/f1" --callers; rc=$?
[ "$rc" = 1 ] && [ ! -s "$TMP/f1.out" ] \
    && [ "$( cat "$TMP/f1.err" )" = "ripwire: --callers= is empty — it needs a symbol name, e.g. --callers=parseArgs" ] \
    && ok "(F1) bare --callers is --callers= : the empty-value refusal, exit 1, stdout empty" \
    || no "(F1) bare --callers (rc=$rc): $( head -c 300 "$TMP/f1.err" )"
{ "$BIN" --help=all 2>/dev/null | grep -oE -- '--[a-z][a-z0-9-]*=' ; grep -oE 'startsWith\( a, "--[a-z][a-z0-9-]*="' "$ROOT/src/cli.h" | grep -oE -- '--[a-z][a-z0-9-]*='; } \
    | sort -u > "$TMP/valued.txt"
seen=0; bad=""
while IFS= read -r spelling; do
    bare="${spelling%=}"
    runflag "$TMP/fb" "$bare"
    seen=$(( seen + 1 ))
    grep -qF "unknown flag '$bare'" "$TMP/fb.err" && bad="$bad $bare"
done < "$TMP/valued.txt"
[ "$seen" -ge 100 ] && [ -z "$bad" ] \
    && ok "(F1) $seen valued spellings typed bare: none says 'unknown flag'" \
    || no "(F1) $seen valued spellings typed bare (need >= 100); 'unknown flag' for:$bad"

# (F2) an unknown flag with a close known spelling names it: `unknown flag 'X' — did you mean Y?`, stderr only, exit 1.
near_ok=0
check_flag_near(){ # $1 = typed, $2 = the spelling the hint must name
    runflag "$TMP/fn" "$1"; local rc=$?
    if [ "$rc" = 1 ] && [ ! -s "$TMP/fn.out" ] && [ "$( cat "$TMP/fn.err" )" = "ripwire: unknown flag '$1' — did you mean $2?" ]; then
        near_ok=$(( near_ok + 1 )); ok "(${NEARARM:-F2}) $1 -> did you mean $2?"
    else
        no "(${NEARARM:-F2}) $1 (rc=$rc): expected 'did you mean $2?', got: $( head -c 300 "$TMP/fn.err" )"
    fi
}
check_flag_near --calers=x    --callers=
check_flag_near --help-all    --help=all
check_flag_near --hotspot     --hotspots
check_flag_near --calees=x    --callees=
check_flag_near --Skipped     --skipped
[ "$near_ok" -ge 5 ] || no "(F2) only $near_ok near-miss hints held"

# (F3) no hint when nothing is close.
far_ok=0
check_flag_far(){ # $1 = typed
    runflag "$TMP/ff" "$1"; local rc=$?
    if [ "$rc" = 1 ] && [ ! -s "$TMP/ff.out" ] && [ "$( cat "$TMP/ff.err" )" = "ripwire: unknown flag '$1'" ]; then
        far_ok=$(( far_ok + 1 )); ok "(F3) $1 -> plain 'unknown flag', no hint"
    else
        no "(F3) $1 (rc=$rc): expected the plain refusal, got: $( head -c 300 "$TMP/ff.err" )"
    fi
}
check_flag_far --zzzzzzzz
check_flag_far --qqq=1
check_flag_far --no-such-long-flag-here
[ "$far_ok" -ge 3 ] || no "(F3) only $far_ok plain refusals held"

# The classification the hint obeys, read from src/cli.h: kSafeFlags is the hint's whole pool, kActingFlags what it must never
# name. The universe is test/flaguniverse.py's (the three tables and every hand-written arm), derived apart from both lists.
python3 - "$ROOT/src/cli.h" >"$TMP/flagclass.tsv" <<'PY'
import re, sys
src = open(sys.argv[1]).read()
for name, cls in (("kSafeFlags", "safe"), ("kActingFlags", "acts")):
    body = src[src.index("inline constexpr std::string_view %s[] =" % name):]
    body = re.sub(r'//[^\n]*', '', body[:body.index("};")])
    for lit in re.findall(r'"(--[^"]+)"', body):
        print(cls + "\t" + lit)
PY
python3 "$ROOT/test/flaguniverse.py" "$ROOT/src/cli.h" >"$TMP/universe.tsv" 2>/dev/null
nsafe="$( grep -c '^safe' "$TMP/flagclass.tsv" )"; nacts="$( grep -c '^acts' "$TMP/flagclass.tsv" )"
# (F4a) every table row and hand-written valued arm carries a class (the build's static_assert, re-derived here), and the flags
# the 12-27 review found suggested — they write, run a command line, fetch, or drop a safety check — are classed acting.
unclassified="$( awk -F'\t' 'NR==FNR { c[$2] = 1; next } ($2 ~ /^(bool|view|int|hand-value)$/) && !($1 in c) { printf " %s", $1 }' "$TMP/flagclass.tsv" "$TMP/universe.tsv" )"
nuni="$( awk -F'\t' '$2 ~ /^(bool|view|int|hand-value)$/' "$TMP/universe.tsv" | wc -l | tr -d ' ' )"
[ "$nuni" -ge 200 ] && [ "$nsafe" -ge 150 ] && [ "$nacts" -ge 20 ] && [ -z "$unclassified" ] \
    && ok "(F4a) all $nuni table/valued spellings are classed ($nsafe safe, $nacts acting)" \
    || no "(F4a) $nuni spellings, $nsafe safe, $nacts acting; unclassified:$unclassified"
pinned_ok=0
for f in --apply --baseline --baseline-update --quality-baseline --run-trace= --force --no-redact --refetch --html --html= --export= \
         --index-out= --cache= --listen= --allow-dirty --allow-remote-edits --replace-symbol-body= --edit-plan= --note-add= --quality-ack=; do
    if grep -qxF "acts	$f" "$TMP/flagclass.tsv"; then pinned_ok=$(( pinned_ok + 1 )); else no "(F4a) $f is not in kActingFlags"; fi
done
[ "$pinned_ok" = 20 ] && ok "(F4a) the 20 flags that write, run, fetch, listen or drop a check are all in kActingFlags" \
                      || no "(F4a) only $pinned_ok of 20 pinned acting flags are classed acting"

# (F4b) the near misses of acting flags the review typed: exit 1, stdout empty, and a hint (if any) names a safe flag only.
nm_ok=0
for typed in --baselin --baseline-updat --run-trac=true --forc --no-redac --refetc --htm=x --aply --alow-dirty \
             --replace-symbol-bdy=x --quality-baselin --edit-pla=x --note-ad=x --listn=x --allow-remote-edit; do
    runflag "$TMP/fa" "$typed"; rc=$?
    hint="$( sed -n "s/^ripwire: unknown flag '.*' — did you mean \(.*\)?\$/\1/p" "$TMP/fa.err" )"
    if [ "$rc" = 1 ] && [ ! -s "$TMP/fa.out" ] && grep -qF "ripwire: unknown flag '$typed'" "$TMP/fa.err" \
       && { [ -z "$hint" ] || grep -qxF "safe	$hint" "$TMP/flagclass.tsv"; }; then
        nm_ok=$(( nm_ok + 1 ))
    else
        no "(F4b) $typed (rc=$rc) named a flag outside kSafeFlags: $( head -c 300 "$TMP/fa.err" )"
    fi
done
if [ "$nm_ok" = 15 ]; then ok "(F4b) 15 near misses of acting flags: none is answered with an acting flag"; else no "(F4b) only $nm_ok of 15 held"; fi

# (F5) every flag, every 1-char deletion of its name, bare and `=x`: no hint ever names a flag outside kSafeFlags. A typo that
# is itself an accepted spelling is not a typo and is skipped. Counts what it tried and what hinted, and fails on zero.
python3 - "$BIN" "$FLAGDIR" "$TMP/universe.tsv" "$TMP/flagclass.tsv" "$TMP/f5" <<'PY'
import os, re, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
binp, root, uni, cls, work = sys.argv[1:6]
os.makedirs(work, exist_ok=True)
flags = [l.split("\t")[0] for l in open(uni) if l.strip()]
safe = {l.split("\t")[1].strip() for l in open(cls) if l.startswith("safe")}
acts = {l.split("\t")[1].strip() for l in open(cls) if l.startswith("acts")}
accepted = set(flags) | safe | acts
typos = set()
for f in flags:
    name = f[2:-1] if f.endswith("=") else f[2:]
    if "=" in name:
        continue   # an alias row that carries its value (--eval=knownitem) is reached through its own name's typos
    for i in range(len(name)):
        t = name[:i] + name[i + 1:]
        for typed in ("--" + t, "--" + t + "=x"):
            key = typed[:typed.index("=") + 1] if "=" in typed else typed
            if t and key not in accepted and key + "=" not in accepted:
                typos.add(typed)
def run(typed):
    p = subprocess.run([binp, root, typed, "--no-cache"], stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=60)
    return typed, p.returncode, p.stdout, p.stderr
tried = hinted = 0
bad, other = [], []
with ThreadPoolExecutor(4) as ex:
    for typed, rc, out, err in ex.map(run, sorted(typos)):
        tried += 1
        m = re.search(r" — did you mean (.*)\?$", err.strip())
        if m:
            hinted += 1
            if m.group(1) not in safe or m.group(1) in acts:
                bad.append(f"{typed} -> {m.group(1)}")
        elif err.strip() != f"ripwire: unknown flag '{typed}'" or rc != 1 or out:
            other.append(f"{typed} rc={rc}: {err.strip()[:120]}")
with open(os.path.join(work, "summary.txt"), "w") as fh:
    fh.write(f"{tried}\t{hinted}\n" + "".join(f"BAD {b}\n" for b in bad) + "".join(f"OTHER {o}\n" for o in other))
PY
read -r f5tried f5hinted < "$TMP/f5/summary.txt"
f5bad="$( grep -c '^BAD ' "$TMP/f5/summary.txt" )"; f5other="$( grep -c '^OTHER ' "$TMP/f5/summary.txt" )"
[ "${f5tried:-0}" -ge 3000 ] && [ "${f5hinted:-0}" -ge 500 ] && [ "$f5bad" = 0 ] && [ "$f5other" = 0 ] \
    && ok "(F5) $f5tried deletion typos of every flag: $f5hinted hinted, every hint a safe flag, the rest the plain refusal" \
    || no "(F5) tried=${f5tried:-0} hinted=${f5hinted:-0} bad=$f5bad other=$f5other: $( grep -E '^(BAD|OTHER) ' "$TMP/f5/summary.txt" | head -8 | tr '\n' ';' )"

# (F6) a valued flag typed bare AND mistyped gets the hint too, naming the valued spelling.
NEARARM=F6
check_flag_near --calers      --callers=
check_flag_near --calees      --callees=
check_flag_near --exemplr     --exemplar=
[ "$near_ok" -ge 8 ] || no "(F6) only $near_ok near-miss hints held (F2 + F6)"

# (F7) the value as a separate token is the empty-value refusal (the flag takes its value after '='), never a run.
runflag "$TMP/f7" --callers parseArgs; rc=$?
[ "$rc" = 1 ] && [ ! -s "$TMP/f7.out" ] && [ "$( cat "$TMP/f7.err" )" = "ripwire: --callers= is empty — it needs a symbol name, e.g. --callers=parseArgs" ] \
    && ok "(F7) --callers parseArgs (value as its own token): the --callers= empty-value refusal, exit 1" \
    || no "(F7) --callers parseArgs (rc=$rc): $( head -c 300 "$TMP/f7.err" )"

# ═══════════════════════════════════════════════════════════════════════════
echo
echo "=== --help=FLAG for a flag documented inside another row ==="
# ═══════════════════════════════════════════════════════════════════════════
# (H1) `--around-depth` has no row of its own: the --around row carries it as `[--around-depth=N, default 1]`. --help= on
# it prints that row — every row that names the flag as a whole token, in catalog order — exit 0, nothing on stderr.
help_ok=0
check_help_carrier(){ # $1 = the sub-flag, $2 = the entry the output must start with
    "$BIN" --help="$1" >"$TMP/h.out" 2>"$TMP/h.err"; local rc=$?
    if [ "$rc" = 0 ] && [ ! -s "$TMP/h.err" ] && head -1 "$TMP/h.out" | grep -qE "^    $2" && grep -qF -- "[$1=" "$TMP/h.out"; then
        help_ok=$(( help_ok + 1 )); ok "(H1) --help=$1 prints the row that carries it ($( head -1 "$TMP/h.out" | cut -c1-60 )…)"
    else
        no "(H1) --help=$1 (rc=$rc): $( head -c 200 "$TMP/h.err" ) / $( head -1 "$TMP/h.out" | cut -c1-80 )"
    fi
}
check_help_carrier --around-depth   '--around='
check_help_carrier --around-fanout  '--around='
check_help_carrier --connect-radius '--connect='
[ "$help_ok" -ge 3 ] || no "(H1) only $help_ok carrier rows served"
# several rows name --pack-budget-bytes and none is its own row: only the entry naming it on its FIRST line prints (the
# --pack-top-n entry that defines it), not --expand or --page-bytes, which mention it in passing (12,798 B before the rule)
"$BIN" --help=--pack-budget-bytes >"$TMP/h4.out" 2>"$TMP/h4.err"; rc=$?
n="$( grep -cE '^    [^ ]' "$TMP/h4.out" )"; b="$( wc -c <"$TMP/h4.out" | tr -d ' ' )"
[ "$rc" = 0 ] && [ "$n" = 1 ] && [ "$b" -gt 0 ] && [ "$b" -le 400 ] && grep -qE '^    --pack-top-n=N ' "$TMP/h4.out" && [ ! -s "$TMP/h4.err" ] \
    && ok "(H1) --help=--pack-budget-bytes prints its defining entry only ($n entry, $b B <= 400)" \
    || no "(H1) --help=--pack-budget-bytes (rc=$rc) printed $n entries, $b B (want 1 entry, <= 400 B)"
"$BIN" --help=--ignore-tests >"$TMP/h5.out" 2>"$TMP/h5.err"; rc=$?
n="$( grep -cE '^    [^ ]' "$TMP/h5.out" )"; b="$( wc -c <"$TMP/h5.out" | tr -d ' ' )"
[ "$rc" = 0 ] && [ "$n" = 1 ] && [ "$b" -gt 0 ] && [ "$b" -le 200 ] && grep -qE '^    --exclude' "$TMP/h5.out" && [ ! -s "$TMP/h5.err" ] \
    && ok "(H1) --help=--ignore-tests prints its defining --exclude entry only ($n entry, $b B <= 200)" \
    || no "(H1) --help=--ignore-tests (rc=$rc) printed $n entries, $b B (want 1 entry, <= 200 B)"
# (H2) the negatives: a flag no row carries still misses (exit 2, the same sentence); a flag with its own row prints only that.
"$BIN" --help=--nosuchflagzz >"$TMP/h2.out" 2>"$TMP/h2.err"; rc=$?
[ "$rc" = 2 ] && [ ! -s "$TMP/h2.out" ] && grep -qF 'ripwire: --help=--nosuchflagzz matched no flag or section' "$TMP/h2.err" \
    && ok "(H2) --help=--nosuchflagzz still misses (exit 2)" \
    || no "(H2) --help=--nosuchflagzz (rc=$rc): $( head -c 200 "$TMP/h2.err" )"
"$BIN" --help=--around >"$TMP/h3.out" 2>/dev/null; rc=$?
n="$( grep -cE '^    -' "$TMP/h3.out" )"
[ "$rc" = 0 ] && [ "$n" = 1 ] && head -1 "$TMP/h3.out" | grep -qE '^    --around=' \
    && ok "(H2) --help=--around prints its own row only ($n entry)" \
    || no "(H2) --help=--around (rc=$rc) printed $n entries"

# ═══════════════════════════════════════════════════════════════════════════
echo
echo "=== the path near miss prints the path root-relative, like every p= ==="
# ═══════════════════════════════════════════════════════════════════════════
# (P1) `--affected=src/cor.c` on a root spelled `pfix` (relative) and on the same root spelled absolute: the hint names
# 'src/core.c', never 'pfix/src/core.c' or '/…/pfix/src/core.c'.
mkdir -p "$TMP/pwd/pfix/src" || exit 2
printf 'int target( int x ) { return x; }\n' > "$TMP/pwd/pfix/src/core.c"
( cd "$TMP/pwd/pfix" && git init -q . && git add -A && git -c user.email=t@t -c user.name=t commit -qm init ) >/dev/null 2>&1
path_ok=0
for spelled in pfix "$TMP/pwd/pfix" ./pfix/ ; do
    err="$( cd "$TMP/pwd" && "$BIN" "$spelled" --affected=src/cor.c --no-cache 2>&1 >/dev/null )"
    if printf '%s' "$err" | grep -qF "(did you mean 'src/core.c'? a path SUFFIX is enough)"; then
        path_ok=$(( path_ok + 1 )); ok "(P1) root '$spelled': the hint is root-relative"
    else
        no "(P1) root '$spelled': $err"
    fi
done
[ "$path_ok" -ge 3 ] || no "(P1) only $path_ok root spellings gave a root-relative hint"

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
