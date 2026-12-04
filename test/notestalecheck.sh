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
#   (F) the warm path: with the verdict record warm and the target files unchanged, a --for run starts exactly as many
#       git children as the same run on a sidecar with no stamped notes (RIPWIRE_STATS=1 git_spawns=)
#
# Operates on a private temp git repo. Usage: bash test/notestalecheck.sh [BIN]

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*"; }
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

run(){ ( cd "$REPO" && "$BIN" . --no-cache "$@" 2>/dev/null ); }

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
[ "$nA" -ge 3 ] && ok "(A) --for surfaced $nA notes" || no "(A) --for surfaced only $nA notes (want >= 3: compute, helper, b.cpp)"
printf '%s' "$A_NOTES" | grep -q 'lonely note from an unknown commit' && ok "(D) a note on an unknown sha is listed" || no "(D) the unknown-sha note is missing from --notes"

# ── (B) edit + commit compute's body (helper and lonely untouched) ───────────────────────────────────────────
sed -i.bak 's/return helper( x ); }/return helper( x ) * 2; }/' "$REPO/src/a.cpp" && rm -f "$REPO/src/a.cpp.bak"
( cd "$REPO" && git commit -qam "change compute" >/dev/null 2>&1 )
B_FOR="$( run --for="compute helper lonely other" )"; B_EXP="$( run --expand=compute )"; B_NOTES="$( run --notes )"; B_JSON="$( run --for="compute helper" --json )"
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
[ "$nB" = "$nA" ] && ok "(B) no note dropped ($nB before and after)" || no "(B) note count moved $nA -> $nB"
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
        printf '%s' "$doc" | xmllint --noout - 2>/dev/null && ok "(E) --$verb xmllint-clean" || no "(E) --$verb is not well-formed"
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

[ "$fail" = 0 ] && { echo "notestalecheck: PASS"; exit 0; }
echo "notestalecheck: FAIL"; exit 1
