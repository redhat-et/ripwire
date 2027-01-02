#!/usr/bin/env bash
# notestalecheck.sh — D7: a surfaced field note whose TARGET changed since the note's sha says so.
#
# A provenance-stamped note (.ripwire_notes 5-field shape) records the HEAD sha it was written at. notestale.h compares
# the target as it is now (the symbol's definition bytes, or the file) against the target at that sha and discloses
# `stale="1" changed_since="<sha7>"` on the <note> — on --for (XML and --json), --expand and --notes. The note is never
# dropped. Arms:
#   (A) unchanged targets — no stale=/changed_since= anywhere; the map, --for, --expand and --notes bytes are those of a
#       sidecar whose notes carry no sha at all, minus the provenance attributes (pinned the cheap way: no stale bytes,
#       and the same answer with and without a warm verdict record)
#   (B) edit + commit a symbol's body — its note says stale="1" changed_since=<sha7> on --for, --expand, --notes, --for
#       --json; a sibling symbol in the SAME file whose def did not change stays unmarked; the note count is unchanged
#   (C) an uncommitted edit to a file target — that file's note is stale
#   (D) a sha unknown to the repo — the note is served, unmarked (not checkable is not stale)
#   (E) every answer that carries stale= defines it in its own legend; xmllint-clean
#   (G) that warm run walks no symbols and asks git nothing (RIPWIRE_STATS=1 `stats notestale … symbol_scans=0 asked=0`)
#   (H) a "sha unknown here" verdict is keyed by the ref state: after `git fetch` brings the commit, the note is checked
#   every run's exit status is checked, so an absence arm cannot pass on a crash
#   (F) the warm path: with the verdict record warm and the target files unchanged, a --for run starts exactly as many
#       git children as the same run on a sidecar with no stamped notes (RIPWIRE_STATS=1 git_spawns=)
#   (I) a subdirectory analysis root: unchanged targets read unmarked, an edited one stale
#   (J) a FIFO at a noted path: the run exits 0 under an alarm and the note is served unchecked
#   (K) a directory note and a was-a-tree note (a non-blob git reply) leave a later unchanged file unmarked
#   (L) a path absent at the note's sha reads stale, with or without a space in it
#   (M) after a rename, the warm verdict record answers what --no-cache answers
#   (N)-(S) a BARE-NAME note's file is proven by a tree witness (CodeRabbit #1018 [15], notestale.h A BARE NAME'S FILE):
#   (N) unique-name control: an edited f reads stale="1" warm and --no-cache, and again once a second f is gone
#   (O) a second definition of f added in a new file: the warm run is NOT stale="1" (unchecked, as --no-cache); red on
#       aadf203d3, whose warm "where" record still named a.cpp (reproC/r5)
#   (Q) an unchanged tree walks no symbol (symbol_scans=0); an edit elsewhere walks once, the run after it does not
#   (R) no tree witness (RIPWIRE_NO_WARMSNAP=1, a fresh record): the bare note is served unchecked with symbol_scans=0,
#       never walked on every call (the MCP verbs take the same keyless path: notestale.h loadMarkedNoteIndex)
#   (T) a blobless clone (`--filter=blob:none`), whose old blobs are absent: a changed file's note reads stale, a symbol whose
#       definition did not change is NOT stale (red on git 2.45 and later, where the absent blob read as an absent path), a
#       path absent at the sha reads stale, an unchanged file and a symbol git cannot settle stay unmarked; git starts no
#       fetch (before 2.45 a refused fetch is the promisor pack scan), and the warm run asks git nothing (red on older git,
#       which died mid-batch on every run); the same from a subdirectory root, and a path that was a directory is unchecked
#   (S) a v2 record (no tree witness) is not trusted: a planted v2 row that would say stale="1" on the ambiguous tree
#       is ignored, and the note is checked afresh
#
# Operates on a private temp git repo. Usage: bash test/notestalecheck.sh [BIN]

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }

WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
REPO="$WORK/repo"; mkdir -p "$REPO/src" "$WORK/tmp"
export TMPDIR="$WORK/tmp"     # a private cache dir: the verdict record and every warm blob of this gate live and die here
cat > "$REPO/src/a.cpp" <<'EOF'
struct Widget {
    int compute( int x ) { return helper( x ); }
};
int helper( int x ) { return x + 1; }
int lonely( int y ) { return y * 2; }
EOF
cat > "$REPO/src/b.cpp" <<'EOF'
int other( int z ) { return z - 3; }
EOF
( cd "$REPO" && git init -q && git config user.email t@t && git config user.name t \
  && git add -A && git commit -qm init >/dev/null 2>&1 )
SHA="$( git -C "$REPO" rev-parse HEAD )"; SHA7="${SHA:0:7}"
UNKNOWN="0123456789abcdef0123456789abcdef01234567"

echo "notestalecheck: BIN=$BIN  (temp git repo, note sha $SHA7)"

# every run's exit status is checked: an absence arm ((A), (D)) must not pass on a crash's empty output
CRASH="$WORK/crashes"; : > "$CRASH"
run(){ ( cd "$REPO" && "$BIN" . --no-cache "$@" 2>/dev/null ); r=$?; [ "$r" = 0 ] || echo "rc=$r: $*" >> "$CRASH"; return 0; }
runc(){ ( cd "$REPO" && "$BIN" . "$@" 2>/dev/null ); r=$?; [ "$r" = 0 ] || echo "rc=$r (cached): $*" >> "$CRASH"; return 0; }

# the canonical id of Widget::compute exactly as this binary spells it (the notes gate's own discovery rule)
COMPUTE_ID="$( run --expand=compute | grep -oE 'id="[^"]*compute"' | head -1 | sed -E 's/id="([^"]*)"/\1/' )"
[ -n "$COMPUTE_ID" ] || COMPUTE_ID="src/a.cpp::Widget::compute"
printf '# ripwire field notes v1\n%s\t2026-12-01\tcompute note: returns helper(x)\t%s\tmain\nhelper\t2026-12-01\thelper note: adds one\t%s\tmain\nlonely\t2026-12-01\tlonely note from an unknown commit\t%s\tmain\nsrc/b.cpp\t2026-12-01\tb file note\t%s\tmain\n' \
    "$COMPUTE_ID" "$SHA" "$SHA" "$UNKNOWN" "$SHA" > "$REPO/.ripwire_notes"

# ── (A) unchanged ─────────────────────────────────────────────────────────────────────────────────────────────
A_FOR="$( run --for="compute helper lonely other" )"; A_EXP="$( run --expand=compute )"; A_NOTES="$( run --notes )"; A_MAP="$( run )"
nA="$( printf '%s' "$A_FOR" | grep -o '<note ' | wc -l | tr -d ' ' )"
if printf '%s%s%s%s' "$A_FOR" "$A_EXP" "$A_NOTES" "$A_MAP" | grep -qE 'stale="1"|changed_since'; then
    no "(A) an unchanged target carries stale=/changed_since="
else
    ok "(A) unchanged targets: no stale=/changed_since= on --for, --expand, --notes or the map"
fi
if [ "$nA" -ge 3 ]; then ok "(A) --for surfaced $nA notes"; else no "(A) --for surfaced only $nA notes (want >= 3: compute, helper, b.cpp)"; fi
if printf '%s' "$A_NOTES" | grep -q 'lonely note from an unknown commit'; then ok "(D) a note on an unknown sha is listed"; else no "(D) the unknown-sha note is missing from --notes"; fi

# ── (B) edit + commit compute's body (helper and lonely untouched) ───────────────────────────────────────────
sed -i.bak 's/return helper( x ); }/return helper( x ) * 2; }/' "$REPO/src/a.cpp" && rm -f "$REPO/src/a.cpp.bak"
( cd "$REPO" && git commit -qam "change compute" >/dev/null 2>&1 )
B_FOR="$( run --for="compute helper lonely other" --legend=last )";   # the default page-1 core legend points at legend=last for <note> attributes (sha=, branch=, stale=)
 B_EXP="$( run --expand=compute )"; B_NOTES="$( run --notes )"; B_JSON="$( run --for="compute helper" --json )"
want="stale=\"1\" changed_since=\"$SHA7\""
noteline(){ printf '%s' "$1" | grep -oE "<note [^>]*>(<!\[CDATA\[)?$2" | head -1; }
for pair in "for:$B_FOR" "expand:$B_EXP" "notes:$B_NOTES"; do
    verb="${pair%%:*}"; doc="${pair#*:}"
    if noteline "$doc" 'compute note' | grep -qF "$want"; then ok "(B) --$verb: the edited symbol's note carries $want"
    else no "(B) --$verb: the edited symbol's note lacks $want: $( noteline "$doc" 'compute note' )"; fi
done
if noteline "$B_FOR" 'helper note' | grep -q 'stale='; then no "(B) helper's def is unchanged but its note says stale"
else ok "(B) a sibling symbol in the same edited file whose def did not change stays unmarked"; fi
if noteline "$B_NOTES" 'lonely note' | grep -q 'stale='; then no "(D) a note on an unknown sha is marked stale (not checkable is not stale)"
else ok "(D) a note on an unknown sha is served unmarked"; fi
nB="$( printf '%s' "$B_FOR" | grep -o '<note ' | wc -l | tr -d ' ' )"
if [ "$nB" = "$nA" ]; then ok "(B) no note dropped ($nB before and after)"; else no "(B) note count moved $nA -> $nB"; fi
printf '%s' "$B_JSON" | grep -q "\"stale\":true,\"changed_since\":\"$SHA7\"" && ok "(B) --for --json carries \"stale\":true + changed_since" \
    || no "(B) --for --json lacks the stale pair"

# ── (C) an uncommitted edit to a file target ─────────────────────────────────────────────────────────────────
printf 'int other( int z ) { return z - 4; }\n' > "$REPO/src/b.cpp"
C_NOTES="$( run --notes )"
noteline "$C_NOTES" 'b file note' | grep -qF "$want" && ok "(C) an uncommitted edit to a file target marks its note stale" \
    || no "(C) the edited file's note lacks $want: $( noteline "$C_NOTES" 'b file note' )"

# ── (E) every answer that carries stale= defines it; well-formed ─────────────────────────────────────────────
for pair in "for:$B_FOR" "expand:$B_EXP" "notes:$B_NOTES"; do
    verb="${pair%%:*}"; doc="${pair#*:}"
    printf '%s' "$doc" | grep -qE 'stale=\\?"?1\\?"?[^>]{0,40}changed_since=SHA|stale=1 changed_since=SHA' \
        && ok "(E) --$verb defines stale=/changed_since= in its own legend" || no "(E) --$verb emits stale= with no legend reading"
    if command -v xmllint >/dev/null 2>&1; then
        if printf '%s' "$doc" | xmllint --noout - 2>/dev/null; then ok "(E) --$verb xmllint-clean"; else no "(E) --$verb is not well-formed"; fi
    fi
done

# ── (F) warm path: git spawns flat when the target files are unchanged ───────────────────────────────────────
git -C "$REPO" checkout -q -- src/b.cpp
spawns(){ ( cd "$REPO" && RIPWIRE_STATS=1 "$BIN" . --for="compute helper" 2>&1 >/dev/null ) | sed -nE 's/.*stats for git_spawns=([0-9]+).*/\1/p' | tail -1; }
mv "$REPO/.ripwire_notes" "$WORK/notes.keep"
sed -E 's/\t[0-9a-f]{40}\tmain$//' "$WORK/notes.keep" > "$REPO/.ripwire_notes"     # the same notes, unstamped: no comparison at all
spawns >/dev/null; base="$( spawns )"
cp "$WORK/notes.keep" "$REPO/.ripwire_notes"
spawns >/dev/null; warm="$( spawns )"
if [ -n "$base" ] && [ "$base" = "$warm" ]; then ok "(F) warm --for with stamped notes on unchanged files: git_spawns=$warm (unstamped baseline $base)"
else no "(F) warm --for git_spawns=${warm:-?} vs unstamped baseline ${base:-?}"; fi

# ── (G) the warm run's work: no symbol walk, no git question, when the record answers every note ─────────────────
stats="$( cd "$REPO" && RIPWIRE_STATS=1 "$BIN" . --for="compute helper" 2>&1 >/dev/null | grep 'stats notestale' | tail -1 )"
case "$stats" in
    *"symbol_scans=0 asked=0"*) ok "(G) warm: $stats" ;;
    *) no "(G) warm run still walks symbols or asks git: ${stats:-no stats notestale line}" ;;
esac

# ── (H) a "sha unknown here" verdict does not outlive the fetch that brings the commit ─────────────────────────
OTHER="$WORK/other"; mkdir -p "$OTHER/src"
printf 'int other( int z ) { return z + 100; }\n' > "$OTHER/src/b.cpp"
( cd "$OTHER" && git init -q && git config user.email t@t && git config user.name t && git add -A && git commit -qm other >/dev/null 2>&1 )
OSHA="$( git -C "$OTHER" rev-parse HEAD )"
printf 'src/b.cpp\t2026-12-02\tnote from a commit fetched later\t%s\tother\n' "$OSHA" >> "$REPO/.ripwire_notes"
H1="$( runc --notes )"
if noteline "$H1" 'note from a commit fetched later' | grep -q 'stale='; then no "(H) a note on a not-yet-fetched commit is marked stale"
else ok "(H) a note on a not-yet-fetched commit is served unmarked (verdict recorded)"; fi
git -C "$REPO" fetch -q "$OTHER" HEAD 2>/dev/null
H2="$( runc --notes )"
noteline "$H2" 'note from a commit fetched later' | grep -qF "stale=\"1\" changed_since=\"${OSHA:0:7}\"" \
    && ok "(H) after the fetch the recorded 'unknown' verdict is re-asked: the note is stale" \
    || no "(H) the recorded 'sha unknown' verdict survived the fetch: $( noteline "$H2" 'note from a commit fetched later' )"

# ── (I)-(M): CodeRabbit round 2 on #1018 — each arm counts the notes it judged and FAILS on zero ──────────────────────
# a fresh repo per arm; every run is bounded by an alarm (a blocking read must fail the arm, never hang the gate)
newrepo(){ d="$WORK/$1"; mkdir -p "$d"; ( cd "$d" && git init -q && git config user.email t@t && git config user.name t \
    && git config commit.gpgsign false ); printf '%s' "$d"; }
commit(){ ( cd "$1" && git add -A && git commit -qm "$2" >/dev/null 2>&1 ); git -C "$1" rev-parse HEAD; }
# rt DIR ARGS...: run the binary in DIR under a 30 s alarm; a non-zero exit is recorded (rc 142 = the alarm fired)
rt(){ d="$1"; shift; ( cd "$d" && perl -e 'alarm shift; exec @ARGV' 30 "$BIN" "$@" 2>/dev/null ); r=$?; [ "$r" = 0 ] || echo "rc=$r: ${d##*/} $*" >> "$CRASH"; return 0; }
notes_of(){ printf '%s' "$1" | grep -oE '<note [^>]*>(<!\[CDATA\[)?[^<]*' ; }
judged(){ notes_of "$1" | grep -c 'sha="' | tr -d ' '; }
note_text(){ notes_of "$1" | grep 'sha="' | grep -F "[$2"; }   # the stamped note whose text starts with $2 (CDATA)

# (I) a subdirectory analysis root: git must resolve the note's path from the root, not from the repository top
RI="$( newrepo subroot )"; mkdir -p "$RI/lib"
printf 'int f( int x ) { return x + 1; }\n' > "$RI/lib/a.cpp"; printf 'int g( int y ) { return y; }\n' > "$RI/lib/b.cpp"
SI="$( commit "$RI" init )"
printf '# ripwire field notes v1\na.cpp\t2026-12-08\tsubroot file note\t%s\tmain\nf\t2026-12-08\tsubroot symbol note\t%s\tmain\n' "$SI" "$SI" > "$RI/lib/.ripwire_notes"
I1="$( rt "$RI" lib --no-cache --notes )"; nI="$( judged "$I1" )"
if [ "$nI" -lt 2 ]; then no "(I) subdirectory root: judged $nI stamped notes (want 2)"
elif notes_of "$I1" | grep -q 'stale="1"'; then no "(I) subdirectory root: an unchanged target reads stale: $( notes_of "$I1" | grep 'stale="1"' | head -1 )"
else ok "(I) subdirectory root: $nI stamped notes on unchanged targets, none stale"; fi
printf 'int f( int x ) { return x + 2; }\n' > "$RI/lib/a.cpp"
I2="$( rt "$RI" lib --no-cache --notes )"
note_text "$I2" 'subroot file note' | grep -qF "stale=\"1\" changed_since=\"${SI:0:7}\"" \
    && ok "(I) subdirectory root: an edited target still reads stale (the check ran)" \
    || no "(I) subdirectory root: the edited file's note lacks stale=\"1\": $( note_text "$I2" 'subroot file note' )"

# (J) a FIFO at a noted path: the read never blocks, the note is served unchecked, and the run exits 0 in time
RJ="$( newrepo fifo )"
printf 'int fx( int x ) { return x; }\n' > "$RJ/x.cpp"; printf 'int k( int x ) { return x; }\n' > "$RJ/k.cpp"
SJ="$( commit "$RJ" init )"
rm -f "$RJ/x.cpp"; mkfifo "$RJ/x.cpp"
printf '# ripwire field notes v1\nx.cpp\t2026-12-08\tfifo note\t%s\tmain\n' "$SJ" > "$RJ/.ripwire_notes"
J1="$( cd "$RJ" && perl -e 'alarm shift; exec @ARGV' 30 "$BIN" . --no-cache --notes 2>/dev/null )"; rJ=$?
nJ="$( judged "$J1" )"
if [ "$rJ" != 0 ]; then no "(J) a FIFO at a noted path: --notes exited rc=$rJ (142 = blocked until the alarm)"
elif [ "$nJ" -lt 1 ]; then no "(J) a FIFO at a noted path: judged $nJ stamped notes (want 1)"
elif note_text "$J1" 'fifo note' | grep -q 'stale='; then no "(J) a FIFO at a noted path was judged: $( note_text "$J1" 'fifo note' )"
else ok "(J) a FIFO at a noted path: exit 0 in time, $nJ note served unchecked"; fi

# (K) a non-blob reply before an unchanged file: the batch must stay aligned. K1: a note on a path that is a directory now;
#     K2: a note on a path that was a directory at the note's sha and is a regular file now (git answers a tree)
RK="$( newrepo nonblob )"; mkdir -p "$RK/lib" "$RK/d.cpp"
printf 'int z( int x ) { return x; }\n' > "$RK/z.cpp"; printf 'int l( int x ) { return x; }\n' > "$RK/lib/l.cpp"; printf 'int dd;\n' > "$RK/d.cpp/in.cpp"
SK="$( commit "$RK" init )"
rm -rf "$RK/d.cpp"; printf 'int now( int x ) { return x; }\n' > "$RK/d.cpp"
printf '# ripwire field notes v1\nlib\t2026-12-08\tdirectory note\t%s\tmain\nd.cpp\t2026-12-08\twas-a-tree note\t%s\tmain\nz.cpp\t2026-12-08\tunchanged z note\t%s\tmain\n' "$SK" "$SK" "$SK" > "$RK/.ripwire_notes"
K1="$( rt "$RK" . --no-cache --notes )"; nK="$( judged "$K1" )"
if [ "$nK" -lt 3 ]; then no "(K) non-blob replies: judged $nK stamped notes (want 3)"
elif note_text "$K1" 'unchanged z note' | grep -q 'stale='; then no "(K) a non-blob reply misaligned the batch: the unchanged z.cpp reads $( note_text "$K1" 'unchanged z note' )"
else ok "(K) a directory note and a was-a-tree note leave the unchanged z.cpp unmarked ($nK notes judged)"; fi

# (L) a path with a space that did not exist at the note's sha: the missing reply is matched whole, so the note reads stale
RL="$( newrepo spacepath )"
printf 'int z( int x ) { return x; }\n' > "$RL/z.cpp"
SL="$( commit "$RL" init )"
printf 'int s( int x ) { return x; }\n' > "$RL/new file.cpp"; printf 'int n( int x ) { return x; }\n' > "$RL/newfile.cpp"
printf '# ripwire field notes v1\nnew file.cpp\t2026-12-08\tspace note\t%s\tmain\nnewfile.cpp\t2026-12-08\tnospace note\t%s\tmain\n' "$SL" "$SL" > "$RL/.ripwire_notes"
L1="$( rt "$RL" . --no-cache --notes )"; nL="$( judged "$L1" )"
if [ "$nL" -lt 2 ]; then no "(L) missing paths: judged $nL stamped notes (want 2)"
else
    for n in 'space note' 'nospace note'; do
        note_text "$L1" "$n" | grep -qF "stale=\"1\" changed_since=\"${SL:0:7}\"" && ok "(L) a path absent at the sha reads stale: $n" \
            || no "(L) a path absent at the sha lacks stale=\"1\" ($n): $( note_text "$L1" "$n" )"
    done
fi

# (M) a rename: the warm verdict record answers exactly what --no-cache answers (the verdict key carries the path)
RM="$( newrepo rename )"
printf 'int f( int x ) { return x + 1; }\n' > "$RM/a.cpp"; printf 'int h( int x ) { return x; }\n' > "$RM/c.cpp"
SM="$( commit "$RM" init )"
printf '# ripwire field notes v1\nf\t2026-12-08\tbare f note\t%s\tmain\n' "$SM" > "$RM/.ripwire_notes"
rt "$RM" . --notes >/dev/null                      # warm the verdict record on a.cpp
git -C "$RM" mv a.cpp b.cpp
M_WARM="$( rt "$RM" . --notes )"; M_COLD="$( rt "$RM" . --no-cache --notes )"
nM="$( judged "$M_COLD" )"; wM="$( note_text "$M_WARM" 'bare f note' )"; cM="$( note_text "$M_COLD" 'bare f note' )"
if [ "$nM" -lt 1 ] || [ -z "$wM" ]; then no "(M) rename: judged $nM stamped notes cold, warm note '${wM:-absent}' (want 1 each)"
elif [ "$wM" = "$cM" ]; then ok "(M) rename: the warm note equals --no-cache ($( printf '%s' "$cM" | grep -oE 'stale="[01]"' || echo unmarked ))"
else no "(M) rename: warm '$wM' != --no-cache '$cM'"; fi

# (N)-(S) a bare-name note's file and the tree witness
RN="$( newrepo barename )"
printf 'int f(){return 1;}\nint g(){return 0;}\n' > "$RN/a.cpp"; printf 'int h(){return 2;}\n' > "$RN/c.cpp"
SN="$( commit "$RN" init )"
printf 'int f(){return 7;}\nint g(){return 0;}\n' > "$RN/a.cpp"   # f's body changed since the note's sha: unique, stale
printf '# ripwire field notes v1\nf\t2026-12-09\tbare f witness note\t%s\tmain\n' "$SN" > "$RN/.ripwire_notes"
wantN="stale=\"1\" changed_since=\"${SN:0:7}\""
nstats(){ ( cd "$1" && shift && RIPWIRE_STATS=1 perl -e 'alarm shift; exec @ARGV' 30 "$BIN" . --notes "$@" 2>&1 >/dev/null ) | grep 'stats notestale' | tail -1; }
scans(){ printf '%s' "$1" | sed -nE 's/.*symbol_scans=([0-9]+).*/\1/p'; }
N_W1="$( rt "$RN" . --notes )"; N_W2="$( rt "$RN" . --notes )"; N_C="$( rt "$RN" . --no-cache --notes )"
nN="$( judged "$N_C" )"
if [ "$nN" -lt 1 ]; then no "(N) unique control: judged $nN stamped notes (want 1)"
elif note_text "$N_W1" 'bare f witness note' | grep -qF "$wantN" && note_text "$N_W2" 'bare f witness note' | grep -qF "$wantN" \
     && note_text "$N_C" 'bare f witness note' | grep -qF "$wantN"; then ok "(N) unique bare name: stale=\"1\" warm (twice) and --no-cache"
else no "(N) unique bare name lost its stale mark: warm '$( note_text "$N_W2" 'bare f witness note' )' cold '$( note_text "$N_C" 'bare f witness note' )'"; fi
# (Q) the unchanged tree: the record answers, no symbol walk
qs="$( nstats "$RN" )"
if [ -z "$qs" ]; then no "(Q) no stats notestale line on the unchanged tree"
elif [ "$( scans "$qs" )" = 0 ]; then ok "(Q) unchanged tree: $qs"
else no "(Q) unchanged tree still walks symbols: $qs"; fi
# (O) a second definition of f in a new file
printf 'int f(){return 9;}\n' > "$RN/b.cpp"
O_W1="$( rt "$RN" . --notes )"; O_W2="$( rt "$RN" . --notes )"; O_C="$( rt "$RN" . --no-cache --notes )"
nO="$( judged "$O_C" )"
if [ "$nO" -lt 1 ]; then no "(O) ambiguous bare name: judged $nO stamped notes (want 1)"
elif note_text "$O_C" 'bare f witness note' | grep -q 'stale='; then no "(O) premise: --no-cache marks the ambiguous name: $( note_text "$O_C" 'bare f witness note' )"
elif note_text "$O_W1" 'bare f witness note' | grep -q 'stale=' || note_text "$O_W2" 'bare f witness note' | grep -q 'stale='; then
    no "(O) a second definition of f: the warm run still says $( note_text "$O_W1" 'bare f witness note' | grep -oE 'stale="[0-9]"' ) (cold: unchecked)"
else ok "(O) a second definition of f: warm (twice) and --no-cache both leave the ambiguous name unchecked"; fi
qa="$( nstats "$RN" )"
if [ "$( scans "$qa" )" = 0 ]; then ok "(Q) the ambiguous name is recorded: the next run walks no symbol ($qa)"
else no "(Q) the ambiguous name walks on every run: ${qa:-no stats line}"; fi
# (Q) an edit elsewhere: exactly one walk, then none
printf 'int h(){return 3;}\n' > "$RN/c.cpp"
qe1="$( nstats "$RN" )"; qe2="$( nstats "$RN" )"
if [ "$( scans "$qe1" )" -gt 0 ] 2>/dev/null && [ "$( scans "$qe2" )" = 0 ]; then ok "(Q) an edit elsewhere walks once ($( scans "$qe1" ) symbols), then not again"
else no "(Q) after an edit elsewhere: first run '${qe1:-none}', second '${qe2:-none}' (want a walk, then symbol_scans=0)"; fi
rm -f "$RN/b.cpp"
N_W3="$( rt "$RN" . --notes )"
if note_text "$N_W3" 'bare f witness note' | grep -qF "$wantN"; then ok "(N) the second f removed: the warm run reads stale=\"1\" again"
else no "(N) the second f removed: warm '$( note_text "$N_W3" 'bare f witness note' )' (want $wantN)"; fi
# (R) no tree witness: unchecked, no walk
mkdir -p "$WORK/tmp-keyless"   # a fresh record: nothing recorded can answer for the walk
rs="$( TMPDIR="$WORK/tmp-keyless" RIPWIRE_NO_WARMSNAP=1 nstats "$RN" )"
R1="$( TMPDIR="$WORK/tmp-keyless" RIPWIRE_NO_WARMSNAP=1 rt "$RN" . --notes )"
nR="$( judged "$R1" )"
if [ "$nR" -lt 1 ] || [ -z "$rs" ]; then no "(R) keyless: judged $nR stamped notes, stats '${rs:-none}' (want 1 and a line)"
elif note_text "$R1" 'bare f witness note' | grep -q 'stale=' || [ "$( scans "$rs" )" != 0 ]; then
    no "(R) keyless: '$( note_text "$R1" 'bare f witness note' | grep -oE 'stale="[0-9]"' )' with $rs (want unchecked, symbol_scans=0)"
else ok "(R) no tree witness: the bare note is served unchecked, no symbol walked ($rs)"; fi
# (S) a planted v2 record is not trusted
printf 'int f(){return 9;}\n' > "$RN/b.cpp"
rt "$RN" . --notes >/dev/null
REC="$( find "$WORK/tmp" -name 'ripwire-notestale-*.tsv' -print0 2>/dev/null | xargs -0 grep -l "$SN" 2>/dev/null | head -1 )"   # this repo's record: it names SN
AOID="$( git -C "$RN" hash-object a.cpp )"
if [ -z "$REC" ]; then no "(S) no verdict record to plant over"
else
    { printf '%s\n' '# ripwire notestale v2: <sha>\t<target>\t<path>\t<current blob id>\t<0 fresh|1 stale|2 sha unknown here>'
      printf 'W\t%s\tf\ta.cpp\t0\n%s\tf\ta.cpp\t%s\t1\n' "$SN" "$SN" "$AOID"; } > "$REC"
    S1="$( rt "$RN" . --notes )"; nS="$( judged "$S1" )"
    if [ "$nS" -lt 1 ]; then no "(S) v2 record: judged $nS stamped notes (want 1)"
    elif note_text "$S1" 'bare f witness note' | grep -q 'stale='; then no "(S) a v2 record's row was trusted: $( note_text "$S1" 'bare f witness note' )"
    else ok "(S) a planted v2 record is not trusted: the ambiguous name reads unchecked"; fi
fi

# (T) a blobless clone: the old blob of a changed file is absent, and git must not be asked to read it
TS="$( newrepo partsrc )"; mkdir -p "$TS/d/e" "$TS/was.cpp"
printf 'int keep( int a ) { return a; }\nint edit( int a ) { return a; }\n' > "$TS/d/e/a.cpp"
printf 'int same( int a ) { return a; }\n' > "$TS/d/same.cpp"; printf 'int w0( int a ) { return a; }\n' > "$TS/was.cpp/w.cpp"
ST="$( commit "$TS" init )"
printf 'int keep( int a ) { return a; }\nint edit( int a ) { return a + 1; }\n' > "$TS/d/e/a.cpp"
printf 'int late( int a ) { return a; }\n' > "$TS/d/late.cpp"; rm -r "$TS/was.cpp"; printf 'int w( int a ) { return a; }\n' > "$TS/was.cpp"
# noteset PREFIX: the eight notes, with targets spelled from a root PREFIX deep in the tree
noteset(){ printf '# ripwire field notes v1\n'
    while IFS='|' read -r target text sha; do case "$target" in "$1"*) printf '%s\t2026-12-08\t%s\t%s\tmain\n' "${target#"$1"}" "$text" "$sha" ;; esac; done <<EOF
d/e/a.cpp|T changed file|$ST
d/e/a.cpp::::keep|T kept symbol|$ST
d/e/a.cpp::::edit|T edited symbol|$ST
keep|T kept bare symbol|$ST
edit|T edited bare symbol|$ST
d/same.cpp|T unchanged file|$ST
d/late.cpp|T later file|$ST
was.cpp|T was a directory|$ST
d/e/a.cpp|T unknown commit|$UNKNOWN
EOF
}
noteset "" > "$TS/.ripwire_notes"; noteset "d/" > "$TS/d/.ripwire_notes"; commit "$TS" edit >/dev/null
TB="$WORK/part.git"; git clone -q --bare "$TS" "$TB"; git -C "$TB" config uploadpack.allowFilter true; git -C "$TB" config uploadpack.allowAnySHA1InWant true
TP="$WORK/part"; git clone -q --filter=blob:none "file://$TB" "$TP" 2>/dev/null
absentT="$( git -C "$TP" rev-list --objects --all --missing=print 2>/dev/null | grep -c '^?' )"
if [ "$absentT" -lt 2 ]; then no "(T) the blobless clone lacks $absentT blobs (want 2 or more): the fixture is not live"
else
    # tcheck LABEL DIR ROOT WANTED-NOTES MODE...: who reads stale, and that no fetch was started
    tcheck(){ label="$1"; dir="$2"; root="$3"; want="$4"; shift 4
        rm -f "$WORK/trace"; doc="$( GIT_TRACE="$WORK/trace" rt "$dir" "$root" --notes "$@" )"; n="$( judged "$doc" )"; bad=""
        for t in 'T changed file' 'T later file'; do note_text "$doc" "$t" | grep -qF "stale=\"1\" changed_since=\"${ST:0:7}\"" || bad="$bad; '$t' is not stale"; done
        for t in 'T kept symbol' 'T kept bare symbol' 'T edited symbol' 'T edited bare symbol' 'T unchanged file' 'T was a directory' 'T unknown commit'; do
            note_text "$doc" "$t" | grep -q 'stale=' && bad="$bad; '$t' is marked stale"; done
        grep -qE 'git.* fetch ' "$WORK/trace" && bad="$bad; git started a fetch"
        [ -s "$WORK/trace" ] || bad="$bad; no git ran"
        if [ "$n" != "$want" ]; then no "(T) $label: judged $n stamped notes (want $want)"; elif [ -n "$bad" ]; then no "(T) $label$bad"
        else ok "(T) $label: $n notes, only the changed and the later file are stale, no fetch started"; fi; }
    tcheck "blobless clone, --no-cache" "$TP" . 9 --no-cache
    names(){ grep -c 'rev-list --objects --no-walk --missing=print' "$WORK/trace"; }
    tcheck "blobless clone, cold record" "$TP" . 9; cold="$( names )"
    tcheck "blobless clone, warm record" "$TP" . 9; warm="$( names )"
    if [ "$cold" -gt 0 ] && [ "$warm" -eq 0 ]; then ok "(T) blobless clone: the cold run asks $cold trees for a name, the warm run none"
    else no "(T) blobless clone: trees asked for a name: cold $cold (want 1 or more), warm $warm (want 0)"; fi
    tstats="$( nstats "$TP" )"
    case "$tstats" in *" asked=0"*) ok "(T) blobless clone, warm: $tstats" ;; *) no "(T) blobless clone: the warm run asks git again: ${tstats:-no stats line}" ;; esac
    tcheck "blobless clone, subdirectory root" "$TP" d 6 --no-cache
    # reading the old file downloads its blob and moves no ref: the recorded "not checkable" must not outlive that
    rt "$TP" d --notes >/dev/null   # the subdirectory root's own record, written before the download
    git -C "$TP" show "$ST:d/e/a.cpp" >/dev/null 2>&1
    for root in . d; do
        doc="$( rt "$TP" "$root" --notes )"
        if ! note_text "$doc" 'T edited symbol' | grep -qF "stale=\"1\""; then no "(T) root $root, the old blob has arrived: the edited symbol is still unmarked"
        elif note_text "$doc" 'T kept symbol' | grep -q 'stale='; then no "(T) root $root, the old blob has arrived: the kept symbol is marked stale"
        else ok "(T) root $root, the old blob has arrived: the edited symbol reads stale, the kept one does not"; fi
    done
fi

if [ -s "$CRASH" ]; then no "a run exited non-zero: $( tr '\n' ';' < "$CRASH" )"; else ok "every run exited 0"; fi

[ "$fail" = 0 ] && { echo "notestalecheck: PASS"; exit 0; }
echo "notestalecheck: FAIL"; exit 1
