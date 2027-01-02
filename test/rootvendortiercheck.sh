#!/usr/bin/env bash
# rootvendortiercheck.sh — the ROOT-LEVEL VENDORED tier (src/filter.h kRootVendoredDirs / isRootVendoredPath, priced by
# rankTierMultiplierOf at the calibrated 0.35 of the demo/generated family).
#
# A C/C++ tree carries its third-party libraries as source under one conventional ROOT directory (extlibs/, external/,
# extern/, 3rdparty/, thirdparty/, deps/). The crawl prunes only vendor/ and third_party/, so these are indexed, and a
# single-file library's short, vocabulary-dense rows out-score the project's own long, explaining body. The tier scores every
# row of such a file x0.35 in the shared ranking fold (filter.h rankTierSymbolMultipliersShaped): --for (CLI, --json, MCP
# `for`), --query, and the path-gap router's "not through a de-prioritized symbol" rule.
#
# ARMS — [P] RED on the pre-tier binary (b5d50157b, measured), [G] holds on both and must keep holding:
#   V1 [P] the project's own implementation (src/audio/Mixer.cpp) outranks every row of the root-level vendored library
#          (extlibs/headers/soundkit.h) on a task whose words the library recites densely
#   V2 [P] every table name is demoted, and only the first component: per row, score(on) / score(RIPWIRE_NO_VENDOR_TIER=1) is
#          0.35 (band 0.30..0.40) for a byte-identical twin under each of extlibs/ external/ extern/ 3rdparty/ ThirdParty/
#          (the table's thirdparty, in another case: one directory name on a case-insensitive file system) and deps/, and 1.0 (band 0.97..1.03) for the NEAR MISSES — a nested pkg/external/ and
#          src/deps/, a root externals/ and dependencies/ (a different word), and the project's own file
#   V3 [G] dead-row witness: a root vendor/ file is never indexed (the crawl prunes it), which is why the table omits vendor/
#          and third_party/; if this goes red, those names belong in the table
#   M1 [G] a task NAMING the vendored path (extlibs/headers/soundkit.h) still gets a row of that file at r<=2 (the mention
#          anchor runs after the tier)
#   M2 [G] a task NAMING a vendored identifier (`sk_playback_buffer_frames()`) still gets that row at r<=2
#   M3 [G] a task naming the bare file STEM (soundkit) seats the file at r<=2, the same place as with the switch off
#   E1 [P] the TASK-NAMED exemption (filter.h taskNamesFileStem): a task naming the stem `soundkit`, on a tree where three code
#          files fold to it (so the stem-token lift stays out), keeps soundkit.h and soundkit.c at x1.0 while the unnamed vendored
#          tonegen.h in the same answer is x0.35 (RED on the pre-tier binary, and on a tier with no exemption)
#   S1 [P] --query (the other ranking lens on the fold): the own implementation outranks the vendored rows
#   S2 [P] MCP `for`: the own implementation outranks the vendored rows (one fold, CLI/MCP parity)
#   L1 [P] the named-file page labels the vendored file tier="vendored" (the legend's existing value), and does not with the
#          switch off
#   O1 [G] RIPWIRE_NO_VENDOR_TIER=1 restores the pre-tier order (the vendored row above the own implementation again)
#   O2 [G] inert: on a tree with no root-level vendored directory the default --for answer is byte-identical on and off
#   X1 [G] determinism (two runs, byte-identical)   X2 [G] xmllint well-formed (default answer and candidates export)
#
# Usage:  RIPWIRE_BIN=build/ripwire bash test/rootvendortiercheck.sh   |   bash test/rootvendortiercheck.sh [BIN]
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "rootvendortiercheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" rootvendortiercheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
unset RIPWIRE_NO_VENDOR_TIER RIPWIRE_NO_MENTION
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"

# ── the corpus ──────────────────────────────────────────────────────────────────────────────────────────────────────────
# R: the own implementation (a long, explaining body), the vendored library at the root, and the dead-row witness.
# T: R plus a byte-identical twin of the library under every table name and every near miss (V2).
# N: R without any root-level vendored directory (O2).
R="$TMP/r"; T="$TMP/t"; N="$TMP/n"
mkdir -p "$R/src/audio" "$R/extlibs/headers" "$R/vendor"
{
  echo '// Decode frames from each voice, resample them to the device rate and fill the playback buffer.'
  echo 'int mixVoices(int* out, int frames) {'
  i=0; while [ $i -lt 8 ]; do
    echo "  // step $i: the voice owns its cursor, the mixer only reads it, and the bookkeeping stays local"
    echo "  out[$i] += frames;"
    i=$(( i + 1 ))
  done
  echo '  return frames;'
  echo '}'
} >"$R/src/audio/Mixer.cpp"
lib(){   # $1 file, $2 symbol prefix — the same two short, dense rows under another name
  {
    echo "// $2 decode frames resample playback buffer"
    echo "int ${2}_decode_frames_resample(int n) { return n; }"
    echo "// $2 playback buffer resample frames"
    echo "int ${2}_playback_buffer_frames(int n) { return n; }"
  } >"$1"
}
lib "$R/extlibs/headers/soundkit.h" sk
lib "$R/vendor/pruned.h" vp
cp -R "$R" "$T"
mkdir -p "$T/external" "$T/extern" "$T/3rdparty" "$T/ThirdParty" "$T/deps" \
         "$T/pkg/external" "$T/src/deps" "$T/externals" "$T/dependencies"
lib "$T/external/a.h" ea;  lib "$T/extern/b.h" eb;   lib "$T/3rdparty/c.h" ec;     lib "$T/ThirdParty/d.h" ed
lib "$T/deps/e.h" ee
lib "$T/pkg/external/g.h" ng; lib "$T/src/deps/h.h" nh; lib "$T/externals/i.h" ni; lib "$T/dependencies/j.h" nj
mkdir -p "$N/src/audio" "$N/pkg/external"
cp "$R/src/audio/Mixer.cpp" "$N/src/audio/Mixer.cpp"; lib "$N/pkg/external/resampler.h" rs

Q='decode frames resample playback buffer'

# one candidates export → "rank score name path" lines
cands(){   # $1 out, $2 tree, $3 off(0|1), rest: extra args
  local out="$1" tree="$2" off="$3"; shift 3
  if [ "$off" = 1 ]; then RIPWIRE_NO_VENDOR_TIER=1 "$BIN" "$tree" --no-cache "$@" --format=candidates --top-k=200 >"$out.xml" 2>"$out.err"
  else "$BIN" "$tree" --no-cache "$@" --format=candidates --top-k=200 >"$out.xml" 2>"$out.err"; fi
  local rc=$?
  echo "$rc" >"$out.rc"
  # a refused export would read as "no rows": name the refusal instead of letting a presence guard guess at it
  [ "$rc" -eq 0 ] || no "candidates export of $tree (vendor tier off=$off) exited $rc: $( head -c 200 "$out.err" )"
  tr '>' '\n' <"$out.xml" | grep -o 'r="[0-9]*" s="[0-9.e+-]*" n="[^"]*" id="[^"]*" k="[^"]*" p="[^"]*"' \
    | sed -E 's/r="([0-9]*)" s="([^"]*)" n="([^"]*)" id="[^"]*" k="[^"]*" p="([^"]*)"/\1 \2 \3 \4/' >"$out"
}
rankOf(){ awk -v n="$2" '$3==n {print $1; f=1; exit} END{ if(!f) print "" }' "$1"; }
bestOfFile(){ awk -v p="$2" '$4==p {print $1; f=1; exit} END{ if(!f) print "" }' "$1"; }

# ── V1: the own implementation outranks the root-level vendored library ────────────────────────────────────────────────
cands "$TMP/v1" "$R" 0 --for="$Q"
own="$( rankOf "$TMP/v1" mixVoices )"; v1a="$( rankOf "$TMP/v1" sk_decode_frames_resample )"; v1b="$( rankOf "$TMP/v1" sk_playback_buffer_frames )"
if [ -z "$own" ] || [ -z "$v1a" ] || [ -z "$v1b" ]; then
  no "V1 presence guard: mixVoices='$own' sk_decode_frames_resample='$v1a' sk_playback_buffer_frames='$v1b' (rc $(cat "$TMP/v1.rc"))"
elif [ "$own" -lt "$v1a" ] && [ "$own" -lt "$v1b" ]; then
  ok "V1 the own implementation (r=$own) outranks both vendored rows (r=$v1a, r=$v1b)"
else
  no "V1 a root-level vendored row outranks the own implementation: mixVoices r=$own, sk rows r=$v1a/r=$v1b"
fi

# ── O1: the switch restores the pre-tier order ──────────────────────────────────────────────────────────────────────────
cands "$TMP/o1" "$R" 1 --for="$Q"
own0="$( rankOf "$TMP/o1" mixVoices )"; v0="$( rankOf "$TMP/o1" sk_decode_frames_resample )"
if [ -n "$own0" ] && [ -n "$v0" ] && [ "$v0" -lt "$own0" ]; then
  ok "O1 RIPWIRE_NO_VENDOR_TIER=1: the vendored row (r=$v0) is above the own implementation (r=$own0) again — the fixture is the RED state"
else
  no "O1 with the switch off the vendored row (r='$v0') is not above the own implementation (r='$own0') — the switch is dead or the fixture lost its contrast"
fi

# ── V2: every table name, first component only, factor 0.35; near misses untouched ─────────────────────────────────────
cands "$TMP/v2on" "$T" 0 --for="$Q"; cands "$TMP/v2off" "$T" 1 --for="$Q"
python3 - "$TMP/v2on" "$TMP/v2off" >"$TMP/v2.out" 2>&1 <<'PY'
import sys
def load(f):
    d = {}
    for line in open(f):
        r, s, n, p = line.split()
        d[(p, n)] = float(s)
    return d
on, off = load(sys.argv[1]), load(sys.argv[2])
demoted = ["extlibs/headers/soundkit.h:sk", "external/a.h:ea", "extern/b.h:eb", "3rdparty/c.h:ec", "ThirdParty/d.h:ed", "deps/e.h:ee"]
kept    = ["pkg/external/g.h:ng", "src/deps/h.h:nh", "externals/i.h:ni", "dependencies/j.h:nj"]
bad = []
def ratio(p, n):
    if (p, n) not in on or (p, n) not in off or off[(p, n)] <= 0: bad.append("missing or zero row %s %s" % (p, n)); return None
    return on[(p, n)] / off[(p, n)]
seen = 0
for spec in demoted + kept:
    p, pre = spec.split(":")
    for n in (pre + "_decode_frames_resample", pre + "_playback_buffer_frames"):
        r = ratio(p, n)
        if r is None: continue
        seen += 1
        want = (0.30, 0.40) if spec in demoted else (0.97, 1.03)
        if not (want[0] <= r <= want[1]): bad.append("%s %s ratio %.3f outside %s" % (p, n, r, want))
r = ratio("src/audio/Mixer.cpp", "mixVoices")
if r is not None and not (0.97 <= r <= 1.03): bad.append("own mixVoices ratio %.3f" % r)
if seen != 2 * (len(demoted) + len(kept)): bad.append("saw %d of %d probe rows" % (seen, 2 * (len(demoted) + len(kept))))
if bad: print("; ".join(bad)); sys.exit(1)
print("%d rows: 6 root vendored dirs x0.35, 4 near misses and the own file x1.0" % seen)
PY
if [ $? -eq 0 ]; then ok "V2 $(cat "$TMP/v2.out")"; else no "V2 $(cat "$TMP/v2.out")"; fi

# ── V3: the dead-row witness ────────────────────────────────────────────────────────────────────────────────────────────
if grep -q ' vendor/pruned.h$' "$TMP/v1" "$TMP/v2off"; then
  no "V3 a root vendor/ file IS now indexed — the crawl stopped pruning it, so vendor/ belongs in kRootVendoredDirs"
elif [ -s "$TMP/v1" ]; then
  ok "V3 a root vendor/ file is never indexed (crawl-pruned) — the table rightly omits vendor/ and third_party/"
else
  no "V3 presence guard: the V1 export is empty, so the witness proves nothing"
fi

# ── M1 / M2: a task that NAMES the vendored file or identifier still gets it ───────────────────────────────────────────
cands "$TMP/m1" "$R" 0 --for="$Q in extlibs/headers/soundkit.h"
m1="$( bestOfFile "$TMP/m1" extlibs/headers/soundkit.h )"
if [ -n "$m1" ] && [ "$m1" -le 2 ]; then ok "M1 a task naming extlibs/headers/soundkit.h gets its row at r=$m1"
else no "M1 a task naming extlibs/headers/soundkit.h: best row of the file at r='$m1' (want <=2)"; fi
cands "$TMP/m2" "$R" 0 --for='fix the buffer size check in `sk_playback_buffer_frames()`'
m2="$( rankOf "$TMP/m2" sk_playback_buffer_frames )"
if [ -n "$m2" ] && [ "$m2" -le 2 ]; then ok "M2 a task naming sk_playback_buffer_frames() gets it at r=$m2"
else no "M2 a task naming sk_playback_buffer_frames(): r='$m2' (want <=2)"; fi
# M3: the bare file STEM (the stem-token lift, mention.h applyStemTokenLift) seats the file at the same place on and off
cands "$TMP/m3on" "$R" 0 --for='Update soundkit to the latest release'; cands "$TMP/m3off" "$R" 1 --for='Update soundkit to the latest release'
m3="$( bestOfFile "$TMP/m3on" extlibs/headers/soundkit.h )"; m3o="$( bestOfFile "$TMP/m3off" extlibs/headers/soundkit.h )"
if [ -n "$m3" ] && [ "$m3" -le 2 ] && [ "$m3" = "$m3o" ]; then ok "M3 a task naming the stem soundkit gets the file at r=$m3, as with the switch off"
else no "M3 a task naming the stem soundkit: best row r='$m3' on, r='$m3o' off (want <=2 and equal)"; fi

# ── E1: a task naming the vendored file's STEM exempts that file (and only it) from the tier ─────────────────────────────
# E: R plus an own Soundkit.cpp and a vendored soundkit.c, so three code files fold to the stem and the stem-token lift
# (kStemTokMaxShare) stays out of it — only the exemption can keep soundkit.h up — plus a second vendored library the task
# does not name.
E="$TMP/e"; cp -R "$R" "$E"
echo 'int soundkitBridgeOpen(int n) { return n; }' >"$E/src/audio/Soundkit.cpp"
lib "$E/extlibs/headers/soundkit.c" sc
lib "$E/extlibs/headers/tonegen.h" tg
ET='Update soundkit to the latest release: decode frames resample playback buffer'
cands "$TMP/e1on" "$E" 0 --for="$ET"; cands "$TMP/e1off" "$E" 1 --for="$ET"
python3 - "$TMP/e1on" "$TMP/e1off" >"$TMP/e1.out" 2>&1 <<'PY'
import sys
def load(f):
    d = {}
    for line in open(f):
        r, s, n, p = line.split()
        d[(p, n)] = float(s)
    return d
on, off = load(sys.argv[1]), load(sys.argv[2])
bad, seen = [], 0
for p, pre, want in (("extlibs/headers/soundkit.h", "sk", (0.97, 1.03)), ("extlibs/headers/soundkit.c", "sc", (0.97, 1.03)),
                     ("extlibs/headers/tonegen.h", "tg", (0.30, 0.40))):
    for n in (pre + "_decode_frames_resample", pre + "_playback_buffer_frames"):
        if (p, n) not in on or (p, n) not in off or off[(p, n)] <= 0: bad.append("missing row %s %s" % (p, n)); continue
        seen += 1
        r = on[(p, n)] / off[(p, n)]
        if not (want[0] <= r <= want[1]): bad.append("%s %s ratio %.3f outside %s" % (p, n, r, want))
if bad: print("; ".join(bad)); sys.exit(1)
print("%d rows: the stem-named soundkit.h/.c x1.0, the unnamed tonegen.h x0.35" % seen)
PY
if [ $? -eq 0 ]; then ok "E1 $(cat "$TMP/e1.out")"; else no "E1 $(cat "$TMP/e1.out")"; fi

# ── S1: --query, the other lens on the fold ─────────────────────────────────────────────────────────────────────────────
"$BIN" "$R" --no-cache --query="$Q" >"$TMP/s1.xml" 2>"$TMP/s1.err"
python3 - "$TMP/s1.xml" >"$TMP/s1.out" 2>&1 <<'PY'
import re, sys
t = open(sys.argv[1]).read()
names = re.findall(r'\bn="([A-Za-z_][A-Za-z0-9_]*)"', t)
order = [n for n in names if n in ("mixVoices", "sk_decode_frames_resample", "sk_playback_buffer_frames")]
seen = []
for n in order:
    if n not in seen: seen.append(n)
if len(seen) != 3: print("presence guard: saw %s" % seen); sys.exit(1)
if seen[0] != "mixVoices": print("order %s" % seen); sys.exit(1)
print("order %s" % seen)
PY
if [ $? -eq 0 ]; then ok "S1 --query: the own implementation first: $(cat "$TMP/s1.out")"; else no "S1 --query: $(cat "$TMP/s1.out")"; fi

# ── S2: MCP for ─────────────────────────────────────────────────────────────────────────────────────────────────────────
mkdir -p "$TMP/mcphome"
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
              '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"for","arguments":{"path":"'"$R"'","task":"'"$Q"'"}}}' \
    | ( cd "$R" || exit 97; TMPDIR="$TMP/mcphome" "$BIN" --mcp ) >"$TMP/s2.mcp" 2>/dev/null
python3 - "$TMP/s2.mcp" >"$TMP/s2.out" 2>&1 <<'PY'
import json, re, sys
body = ""
for line in open(sys.argv[1]).read().splitlines():
    try: o = json.loads(line)
    except ValueError: continue
    if o.get("id") == 2:
        for c in o.get("result", {}).get("content", []): body += c.get("text", "")
if not body: print("presence guard: no MCP answer"); sys.exit(1)
pos = {n: body.find(n) for n in ("mixVoices", "sk_decode_frames_resample", "sk_playback_buffer_frames")}
if min(pos.values()) < 0: print("presence guard: %s" % pos); sys.exit(1)
if not (pos["mixVoices"] < pos["sk_decode_frames_resample"] and pos["mixVoices"] < pos["sk_playback_buffer_frames"]):
    print("order by offset %s" % pos); sys.exit(1)
print("own row first (offsets %s)" % pos)
PY
if [ $? -eq 0 ]; then ok "S2 MCP for: $(cat "$TMP/s2.out")"; else no "S2 MCP for: $(cat "$TMP/s2.out")"; fi

# ── L1: the named-file page says tier="vendored" ────────────────────────────────────────────────────────────────────────
"$BIN" "$R" --no-cache --for='extlibs/headers/soundkit.h' >"$TMP/l1.on" 2>/dev/null
RIPWIRE_NO_VENDOR_TIER=1 "$BIN" "$R" --no-cache --for='extlibs/headers/soundkit.h' >"$TMP/l1.off" 2>/dev/null
if ! grep -q '<named-file p="extlibs/headers/soundkit.h"' "$TMP/l1.on"; then
  no "L1 presence guard: no <named-file> page for extlibs/headers/soundkit.h"
elif grep -q '<named-file p="extlibs/headers/soundkit.h"[^>]* tier="vendored"' "$TMP/l1.on" \
  && ! grep -q '<named-file p="extlibs/headers/soundkit.h"[^>]* tier=' "$TMP/l1.off"; then
  ok "L1 the named-file page labels the vendored file tier=\"vendored\" (and not with the switch off)"
else
  no "L1 the named-file page tier label: on='$(grep -o '<named-file [^>]*>' "$TMP/l1.on" | head -1)' off='$(grep -o '<named-file [^>]*>' "$TMP/l1.off" | head -1)'"
fi

# ── O2: inert on a tree without a root-level vendored directory ────────────────────────────────────────────────────────
"$BIN" "$N" --no-cache --for="$Q" >"$TMP/o2.on" 2>/dev/null
RIPWIRE_NO_VENDOR_TIER=1 "$BIN" "$N" --no-cache --for="$Q" >"$TMP/o2.off" 2>/dev/null
if [ -s "$TMP/o2.on" ] && cmp -s "$TMP/o2.on" "$TMP/o2.off"; then ok "O2 no root-level vendored directory: the default answer is byte-identical on and off"
else no "O2 the answer on a tree with no root-level vendored directory moved with the switch (or is empty)"; fi

# ── X1 / X2 ────────────────────────────────────────────────────────────────────────────────────────────────────────────
"$BIN" "$R" --no-cache --for="$Q" >"$TMP/x1.a" 2>/dev/null; "$BIN" "$R" --no-cache --for="$Q" >"$TMP/x1.b" 2>/dev/null
if [ -s "$TMP/x1.a" ] && cmp -s "$TMP/x1.a" "$TMP/x1.b"; then ok "X1 determinism: two default answers byte-identical"; else no "X1 two default answers differ (or are empty)"; fi
if command -v xmllint >/dev/null 2>&1; then
  if xmllint --noout "$TMP/x1.a" 2>/dev/null && xmllint --noout "$TMP/v1.xml" 2>/dev/null; then ok "X2 xmllint: the default answer and the candidates export are well formed"
  else no "X2 xmllint rejected the default answer or the candidates export"; fi
else
  ok "X2 skipped: no xmllint on PATH"
fi

[ "$fail" -eq 0 ] && echo "rootvendortiercheck: ALL PASS" || echo "rootvendortiercheck: FAILURES"
exit "$fail"
