#!/usr/bin/env bash
# stemtokcheck.sh — the STEM-TOKEN ANCHOR, rule (f) of the query-mention anchor (src/mention.h applyStemTokenLift).
#
# THE CONTRACT THIS PINS ([P] arms are RED with the lift off, RIPWIRE_STEMTOK=0, which is the pre-change behavior; [G] arms
# are negatives that must hold either way):
#
#   TRIGGER  --for text holding a word that, case-folded and with '_' / '-' removed, IS the basename stem of at most two code
#            files — a bare word (`[GoPlay]`), a CamelCase or snake_case spelling (`CloudFlareStream`, `cloud_flare_stream`)
#            or two or three adjacent words (`Cloud Flare Stream`).
#   WHAT     that file's best symbols enter the head of the candidate rows at a bounded FILE-rank slot, below the #1 file —
#            also when the lexical stage never scored the file.
#   NOT      a stem three or more code files share; a word whose folded spelling sits in symbol names all over the tree
#            (`config`); a prose/config file's stem; never the #1 row; nothing at all (byte-identical) when no word qualifies.
#
# Arms (fixture created at runtime in a temp dir):
#   A1 [P] `[GoPlay] broken`            -> extractor/goplay.py's first row moves up into the head
#   A2 [P] `CloudFlareStream`, `cloud_flare_stream`, `Cloud Flare Stream` -> extractor/cloudflarestream.py likewise
#   B1 [G] the lifted file never takes row 1 from the file the text is about
#   C1 [G] a stem shared by three code files (`common`) lifts none: byte-identical to the lift off
#   C2 [G] a common word (`config`: symbol names in every file) lifts nothing into the top 3
#   C3 [G] a text with no stem word is byte-identical to the lift off
#   X1 [G] determinism   X2 [G] xmllint well-formed (when xmllint exists)
#
# Usage:  bash test/stemtokcheck.sh [BIN]   |   RIPWIRE_BIN=asan/ripwire bash test/stemtokcheck.sh

set -u
export RIPWIRE_NO_CORE_LEGEND=1
export RIPWIRE_NO_ROWLINES=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" stemtokcheck   # a binary that cannot run fails every arm: stop before them
echo "stemtokcheck: BIN=$BIN"

FIX="$TMP/fix"
mkdir -p "$FIX/extractor" "$FIX/a" "$FIX/b" "$FIX/c"
cat > "$FIX/extractor/goplay.py" <<'PY'
class StationFeedIE:
    def _real_extract(self, url):
        """Resolve one episode page into its media formats."""
        return url

    def _refresh_token(self):
        return 1
PY
cat > "$FIX/extractor/cloudflarestream.py" <<'PY'
class EdgeVideoIE:
    def _real_extract(self, url):
        """Resolve a hosted clip into its manifest."""
        return url
PY
for d in a b c; do
cat > "$FIX/$d/common.py" <<PY
def shared_helper_$d(value):
    """Shared helper number $d."""
    return value
PY
done
cat > "$FIX/config.py" <<'PY'
def load_config(path):
    """Read the config file."""
    return path
PY
cat > "$FIX/downloader.py" <<'PY'
def download_broken_video(url, config=None):
    """Download a video; the extractor reported it broken. Uses get_config()."""
    return url

def get_config():
    """The downloader config."""
    return {}

def retry_config_download(url):
    """Retry a broken download with a fresh config."""
    return url
PY
cat > "$FIX/player.py" <<'PY'
def play_video_config(stream):
    """Play the downloaded video with the player config."""
    return stream

def apply_config(player_config):
    return player_config
PY

cands(){ "$BIN" "$FIX" --for="$1" --format=candidates --top-k=20 --no-cache 2>/dev/null; }
off(){ RIPWIRE_STEMTOK=0 "$BIN" "$FIX" --for="$1" --format=candidates --top-k=20 --no-cache 2>/dev/null; }
hasFile(){ printf '%s' "$1" | grep -q "$2"; }

# the export lists unscored symbols too, so presence proves nothing: read the RANK of the file's first row
firstRow(){ printf '%s' "$1" | grep -o "<cand r=\"[0-9]*\" s=\"[^\"]*\" [^>]*p=\"$2\"" | head -1; }
rankOfRow(){ printf '%s' "$1" | grep -o 'r="[0-9]*"' | grep -o '[0-9]*'; }
lifted(){ # $1=label $2=query $3=file
    ON="$( firstRow "$( cands "$2" )" "$3" )"; OFF="$( firstRow "$( off "$2" )" "$3" )"
    rOn="$( rankOfRow "$ON" )"; rOff="$( rankOfRow "$OFF" )"
    if [ -n "$rOn" ] && [ -n "$rOff" ] && [ "$rOn" -lt "$rOff" ] && [ "$rOn" -le 6 ]; then
        ok "$1: $3 lifted to row $rOn (row $rOff with the lift off)"
    else no "$1: expected $3 lifted into the head (on=${rOn:-absent} off=${rOff:-absent})"; fi
}
lifted "A1 bare word"      "[GoPlay] download of a broken video fails"                  "extractor/goplay.py"
lifted "A2 CamelCase"      "CloudFlareStream download of a broken video fails"          "extractor/cloudflarestream.py"
lifted "A2 snake_case"     "cloud_flare_stream download of a broken video fails"        "extractor/cloudflarestream.py"
lifted "A2 adjacent words" "Cloud Flare Stream download of a broken video fails"        "extractor/cloudflarestream.py"

ON="$( cands "[GoPlay] download of a broken video fails" )"
first="$( printf '%s' "$ON" | grep -o '<cand r="1" [^>]*>' | head -1 )"
if [ -n "$first" ] && ! printf '%s' "$first" | grep -q "goplay.py"; then ok "B1: row 1 is not the lifted file's"
else no "B1: the lifted file took row 1 ($first)"; fi

same(){ # $1=label $2=query
    if [ "$( cands "$2" )" = "$( off "$2" )" ]; then ok "$1: byte-identical to the lift off"
    else no "$1: the answer moved"; fi
}
same "C1 stem shared by three files" "common download of a broken video fails"
same "C3 no stem word"               "retry a broken video fetch"

ON="$( cands "player video config is applied twice" )"
top3="$( printf '%s' "$ON" | grep -o '<cand r="[123]" [^>]*>' )"
OFFTOP="$( off "player video config is applied twice" | grep -o '<cand r="[123]" [^>]*>' )"
if printf '%s' "$top3" | grep -q 'p="config.py"' && ! printf '%s' "$OFFTOP" | grep -q 'p="config.py"'; then
    no "C2: the common word config lifted config.py into the top 3"
else ok "C2: a common word does not lift its file into the top 3"; fi

A="$( cands "[GoPlay] download of a broken video fails" )"; B="$( cands "[GoPlay] download of a broken video fails" )"
if [ -n "$A" ] && [ "$A" = "$B" ]; then ok "X1: deterministic"; else no "X1: two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$A" | xmllint --noout - 2>/dev/null; then ok "X2: well-formed XML"; else no "X2: not well-formed"; fi
fi

[ "$fail" = 0 ] && echo "stemtokcheck: ALL PASS" || echo "stemtokcheck: FAILURES"
exit "$fail"
