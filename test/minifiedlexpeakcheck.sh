#!/usr/bin/env bash
# minifiedlexpeakcheck.sh — nested definitions and minified bundles must not multiply a cold run's peak or wall (MINIFIED-LEX).
# vllm's 1.5 MB swagger-ui-bundle.js (one line, ~6.8 K nested function scopes) took vllm's cold lean map from 771 MiB to
# 2,110 MiB and kept one parse worker busy ~25 s. Three changes, each with its arms; the fixtures are GENERATED here, never
# committed:
#   - saveCache built each file's subtoken dictionary by concatenating EVERY (hash, row) pair of the file into one buffer and
#     merge-sorting it through a second (36 B per pair live at once); nested spans grow the pairs with depth x size. Now
#     LexDictUnion (ingest_cache.h) unions the rows as a binary counter of distinct sets, bounded by the dictionary.
#   - buildDefLexStats walked each def's own spans, so every enclosing def re-tokenized the inner text, and docCommentStart
#     scanned back to the line start per def (O(file) on one line). Now FileDefLexStats (lexindex.h) walks the file once.
#   - a MINIFIED LINE (ingest_crawl.h minifiedLineSpans: 1000 B+ of packed code under 7 % whitespace, its string literals and
#     comments set aside) loses the nested defs that start on it and the references, binds and route uses on it
#     (ingest_parsepool.h pruneMinifiedLineFacts; owner 12-07: "drop minified symbols but keep the file listed", 12-08: "yes,
#     switch it to per-line"). Every other line of the file is indexed in full.
#
# Fixture A (tree a/): one MULTI-LINE nested JS file (150 chains of 40 nested functions) — every function on its own line, so it is not minified-suspect and keeps
# every def. It carries the dictionary and file-walk arms.
#   N  the premise: phase=pool-join, phase=save-cache, save_cache_lex and def_lex each appear exactly once, and the file is
#      nested enough to matter: at least 1 M pairs and 20 pairs per dictionary entry. It counts what it saw and FAILS on zero.
#   S  the save lift (macOS phys_footprint): save-cache peak_mib minus pool-join peak_mib is at most 1.5 x the blob plus
#      8 MiB. One record is written whole (no record straddles a save window), so ~1 x the record is the floor; the pair
#      buffers lifted it by several times the blob (red on c4d1ee8a1). Linux prints INFO.
#   W  one walk: every def took the file walk (def_lex served >= the symbols family's count, fallback=0).
#   B  bytes: the cold blob with the file walk equals, byte for byte (the header's wall-clock stamp [13:21) and the trailer
#      digest over it aside), the blob of a run with RIPWIRE_TEST_DEF_LEX_SPANS=1, which sends every def through
#      buildDefLexStats's own spans (the builder FileDefLexStats replaced); the stdout maps match too.
# Fixture B (tree b/): a ONE-LINE bundle whose top-level `export function bundleEntry` nests 600 functions, followed by an
# anonymous arrow holding 10 more chains (webpack wraps its modules so: the functions are no def's children, but they are not
# top-level), plus app.js, which imports and calls bundleEntry.
#   M  the bundle's line is minified (its --skipped h row says minified-suspect) and it keeps its top-level def only: `[mem] minified files=1` with
#      defs_dropped >= 620 and refs_dropped >= 1, and at most 3 symbols in all (bundleEntry, app.js's startApp).
#   L  still listed and searchable: --grep finds a token that only the bundle's nested text holds, in bundle.js.
#   I  its importer still resolves: --callers=bundleEntry names app.js's startApp.
# Fixture C (tree c/): real source whose leading 4 KB is import lines — a Kotlin controller (openclaw's ChatController.kt:
# 44 B per line) and a Go runner (llm-d's runner.go: 49 B per line), whitespace under 7 % in both. The whitespace rule alone
# flagged them (owner 12-07: "yes do not want to flag real source"); no line of either reaches 1000 B, so they stay whole.
#   R  neither file is minified-suspect (no --skipped minified-suspect row, `[mem] minified files=0`), the Kotlin methods
#      nested in their class are indexed (--callers=persist names sendMessage) and the Go file's calls are kept (--callers=setup
#      names Run). Red on c4d1ee8a1, whose --skipped rows both files minified-suspect.
# Fixture D (tree d/): hand-written TypeScript whose long lines are DATA — base64 string literals (openclaw's
# test/fixtures/media-playback.ts: an object of 751-12,039 B base64 strings, then a type and a 3-line function; its
# extensions/qa-lab/src/voice-preflight.fixture.ts: one 72 KB base64 const, then a 3-line function). The whole-sample rule
# (e98921ba0) flagged both and dropped their calls; a literal is data, so neither has a minified line. route-patterns.ts carries
# one 1.5 KB regex literal line (openclaw's escalation.ts and ci-changed-scope.mjs: 1.3-2.5 KB route and phrase patterns, which
# per-line HEAD 39673759e still rowed minified-suspect): a regex literal is data too.
#   D  premise: the whole-sample rule would flag both (ws under 70 per mille, 1000 B+ per line). Neither is rowed
#      minified-suspect, `[mem] minified files=0`, RIPWIRE_TEST_MINIFIED_DROPS=1 lists no drop, the calls are kept
#      (--callers=normalizeClip names playbackFixture, --callers=decodeVoice names voicePreflightFixture), and the blob and the
#      map are byte-identical to a run with RIPWIRE_TEST_MINIFIED_DROPS=keep (the rule lists but drops nothing: a
#      no-minified-rule parse). Red on e98921ba0.
# Fixture P (tree p/): real JavaScript with ONE embedded minified line — line 1 is 9 KB of packed code (150 functions nested
#   in an IIFE, each calling minHelper, plus one string literal), then a class, a function with a nested function, and the
#   callee, one statement per line.
#   P  the file has a minified line (--skipped rows it minified-suspect, `[mem] minified files=1`, defs_dropped >= 150), every
#      def RIPWIRE_TEST_MINIFIED_DROPS=1 lists is on line 1, and the normal lines are indexed: --callers=persistRecord names
#      the method save and the nested function innerNormal. Red on e98921ba0 (whole-file prune: no caller) and on the
#      revert-to-per-file mutant.
# RECALL: a cold lean map of each root with RIPWIRE_TEST_MINIFIED_DROPS=1 lists, per file, every def the rule dropped
#   (RIPWIRE_RECALL_OUT=file keeps the full list). The roots are a PLANTED bundle (P's mixed.js as mixed.bundle.js: >= 150
#   drops, the premise) and, opt-in, RIPWIRE_RECALL_ROOTS=dir[:dir...] (the orchestrator runs vllm, vllm-omni, the llm-d
#   scheduler, openclaw and ripwire). FAILS on a drop in a hand-written file (no bundle / generated / vendored mark in the
#   path: .min. bundle iife .generated. .generated/ generated/ dist/ vendor/ third_party/ static/), on a drop whose line, read back from
#   disk, is not 1000 B+ under 70 per mille whitespace (taken from a normal line: red on the revert-to-per-file mutant, even
#   on the planted bundle), and on a root that is not a directory. A data file (JSON, YAML, TOML, Markdown) has no minified
#   line at all, so it never drops.
#
# Usage: RIPWIRE_BIN=build/ripwire bash test/minifiedlexpeakcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ fail=1; printf '  FAIL  %s\n' "$*"; }
info(){ printf '  INFO  %s\n' "$*"; }

if ! "$BIN" --version 2>/dev/null | grep -q '^ripwire '; then
    echo "  FAIL  $BIN does not run"; echo "FAIL minifiedlexpeakcheck"; exit 1
fi

# ---- the fixtures ----
mkdir -p "$TMP/a" "$TMP/b" "$TMP/c" "$TMP/d" "$TMP/p"
python3 - "$TMP" <<'EOF'
import sys, os
t = sys.argv[1]
def chains(n, depth, perLevel, vocab, sep, call=''):
    out, k = [], 0
    for c in range(n):
        for i in range(depth):
            reads = []
            for r in range(perLevel):
                reads.append('e.w%d' % ((k * 13) % vocab)); k += 1   # 13 is coprime to the vocabularies: every word recurs
            out.append('function f%d_%d(e,t){var n=%s;%s' % (c, i, '+'.join(reads), call) + sep)
        out.append('}' * depth + sep)
    return out
# A: 150 chains of 40 nested functions, one function per line (not minified). Shallow on purpose: cc_walk's per-def subtree
# walk is quadratic in depth, and this fixture is about the lex rows, which grow with depth x distinct words.
open(os.path.join(t, 'a', 'nested.js'), 'w').write('!function(){\n' + ''.join(chains(150, 40, 40, 5000, '\n')) + '}();\n')
# B: one line; ONE top-level exported function holding 10 chains of 60
open(os.path.join(t, 'b', 'bundle.js'), 'w').write('export function bundleEntry(e){var q=e.bundleOnlyToken;' + ''.join(chains(10, 60, 20, 2000, '', 'n=bundleHelper(n);')) + 'return q};'
    + '(()=>{' + ''.join(chains(10, 3, 20, 2000, '', 'n=bundleHelper(n);')) + '})();\n')   # webpack's shape: module functions inside an anonymous arrow
open(os.path.join(t, 'b', 'app.js'), 'w').write('import { bundleEntry } from "./bundle.js";\n\nexport function startApp(state) {\n  return bundleEntry(state);\n}\n')
# C: import-heavy real source, ~45-50 B per line in the leading 4 KB, whitespace under 7 %
kt = ['package ai.openclaw.app.chat', '']
kt += ['import ai.openclaw.app.chat.model.ChatMessageRenderModelFactory%02d' % i for i in range(90)]
kt += ['', 'class ChatController(private val store: ChatStore) {',
       '    fun sendMessage(text: String): Boolean {', '        return persist(text)', '    }',
       '    private fun persist(text: String): Boolean {', '        return store.append(text)', '    }', '}', '']
open(os.path.join(t, 'c', 'ChatController.kt'), 'w').write('\n'.join(kt))
go = ['package runner', '', 'import (', '\t"context"']
go += ['\t"github.com/llm-d/llm-d-inference-scheduler/pkg/plugins/scorer%02d"' % i for i in range(80)]
go += [')', '', 'type Runner struct{ name string }', '', 'func (r *Runner) Run(ctx context.Context) error {', '\treturn r.setup(ctx)', '}', '',
       'func (r *Runner) setup(ctx context.Context) error {', '\treturn nil', '}', '']
open(os.path.join(t, 'c', 'runner.go'), 'w').write('\n'.join(go))
# D: hand-written TS whose long lines are base64 literals (a deterministic base64 alphabet walk, no whitespace)
def b64(n, seed):
    a = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/'
    return ''.join(a[(seed + i * 7) % 64] for i in range(n))
media = ['export const MEDIA_FIXTURES = {']
media += ['  clip%d: "%s",' % (i, b64(n, i)) for i, n in enumerate((3000, 3000, 751, 12039, 2048, 1500))]
media += ['} as const;', '', 'export type MediaFixtureName = keyof typeof MEDIA_FIXTURES;', '',
          'export function normalizeClip(data: string): string {', '  return data.trim();', '}', '',
          'export function playbackFixture(name: MediaFixtureName): string {', '  return normalizeClip(MEDIA_FIXTURES[name]);', '}', '']
open(os.path.join(t, 'd', 'media-playback.ts'), 'w').write('\n'.join(media))
voice = ['export const VOICE_PREFLIGHT_WAV = "%s";' % b64(72000, 3), '',
         'export function decodeVoice(data: string): string {', '  return data.slice(0, 16);', '}', '',
         'export function voicePreflightFixture(): string {', '  return decodeVoice(VOICE_PREFLIGHT_WAV);', '}', '']
open(os.path.join(t, 'd', 'voice-preflight.fixture.ts'), 'w').write('\n'.join(voice))
route = ['export const ROUTE_PATTERN = /^(?:scripts\\/(?:%s))\\.ts$/;' % '|'.join('build-step-%03d' % i for i in range(100)), '',
         'export function isRoutedPath(p: string): boolean {', '  return ROUTE_PATTERN.test(p);', '}', '',
         'export function routeFixture(p: string): boolean {', '  return isRoutedPath(p);', '}', '']
open(os.path.join(t, 'd', 'route-patterns.ts'), 'w').write('\n'.join(route))
# P: line 1 packed code (150 nested functions calling minHelper, one string literal), then ordinary source
packed = '!function(){var s="packed-module-name";' + ''.join('function m%d(e,t){var n=e.w%d+t.v%d;return minHelper(n,%d)}' % (i, i % 37, i % 41, i) for i in range(150)) + 'return s}();'
mixed = [packed, '', 'export class RecordStore {', '  save(record) {', '    return persistRecord(record);', '  }', '}', '',
         'export function outerNormal(x) {', '  function innerNormal(y) {', '    return persistRecord(y);', '  }', '  return innerNormal(x);', '}', '',
         'export function persistRecord(r) {', '  return r;', '}', '']
open(os.path.join(t, 'p', 'mixed.js'), 'w').write('\n'.join(mixed))
EOF

# cold run with a private cache: run TREE LABEL [env...] [-- ARGS...] -> $TMP/LABEL.{out,err}, blob copied to $TMP/LABEL.bin
run(){
    local tree=$1 label=$2; shift 2
    local envs=() args=()
    while [ $# -gt 0 ] && [ "$1" != -- ]; do envs+=( "$1" ); shift; done
    [ "${1:-}" = -- ] && shift
    args=( "$@" )
    rm -rf "$TMP/cache"; mkdir -p "$TMP/cache"
    ( cd "$TMP/$tree" && env TMPDIR="$TMP/cache" RIPWIRE_HOME="$TMP/home" RIPWIRE_STATS=1 ${envs[@]+"${envs[@]}"} "$BIN" . ${args[@]+"${args[@]}"} >"$TMP/$label.out" 2>"$TMP/$label.err" )
    local blob; blob="$( find "$TMP/cache" -name 'ripwire-????????????????-c*p*.bin' -type f | head -1 )"
    rm -f "$TMP/$label.bin"; [ -n "$blob" ] && cp "$blob" "$TMP/$label.bin"
    return 0
}
field(){ grep -E "$1" "$2" | head -1 | grep -oE "(^| )$3=[0-9.]+" | head -1 | cut -d= -f2; }
# two cold blobs equal byte for byte but the header's wall-clock stamp [13:21) and the trailer digest over it: "same N" / "differ ..."
BLOBSAME="$TMP/blobsame.py"
cat >"$BLOBSAME" <<'EOF'
import os, sys
if not all(os.path.isfile(p) for p in sys.argv[1:3]):
    print('missing'); sys.exit(0)
a = bytearray(open(sys.argv[1], 'rb').read()); b = bytearray(open(sys.argv[2], 'rb').read())
for x in (a, b):
    x[13:21] = bytes(8)          # header: the legacy wall-clock write stamp
    x[-8:] = bytes(8)            # trailer: the digest over header + table
print('same %d' % len(a) if a == b else 'differ %d %d' % (len(a), len(b)))
EOF

run a walk
run a spans RIPWIRE_TEST_DEF_LEX_SPANS=1
E="$TMP/walk.err"

# ---- N ----
seen=0
for pat in '^\[mem\] phase=pool-join ' '^\[mem\] phase=save-cache ' '^\[mem\] save_cache_lex ' '^\[mem\] def_lex '; do
    n="$( grep -cE "$pat" "$E" )"
    if [ "$n" = 1 ]; then seen=$(( seen + 1 )); else no "N: '$pat' seen $n times (want 1)"; fi
done
pairs="$( field 'save_cache_lex' "$E" widest_file_pairs )"; dict="$( field 'save_cache_lex' "$E" widest_file_dict )"
if [ "$seen" = 0 ]; then
    no "N: none of the four stats lines was seen — nothing below measured anything"
elif [ -z "$pairs" ] || [ -z "$dict" ] || [ "$dict" = 0 ]; then
    no "N: save_cache_lex carries no widest_file_pairs/widest_file_dict"
elif [ "$pairs" -ge 1000000 ] && [ "$pairs" -ge $(( dict * 20 )) ]; then
    ok "N: $seen/4 stats lines; the nested file holds $pairs pairs over a $dict-entry dictionary"
else
    no "N: the fixture is not nested enough to measure ($pairs pairs, $dict dictionary entries)"
fi

# ---- S ----
joinPeak="$( field 'phase=pool-join ' "$E" peak_mib )"; savePeak="$( field 'phase=save-cache ' "$E" peak_mib )"
blobB=""; [ -f "$TMP/walk.bin" ] && blobB="$( wc -c <"$TMP/walk.bin" | tr -d ' ' )"
if [ -z "$joinPeak" ] || [ -z "$savePeak" ] || [ -z "$blobB" ]; then
    if [ "$( uname -s )" = Darwin ]; then no "S: no reading (pool-join='$joinPeak' save-cache='$savePeak' blob='$blobB')"; else info "S: no reading on $( uname -s )"; fi
else
    verdict="$( awk -v j="$joinPeak" -v s="$savePeak" -v b="$blobB" 'BEGIN { lift = s - j; if( lift < 0 ) lift = 0; bm = b / 1048576; cap = 1.5 * bm + 8;
        printf "%s lift=%.1f MiB, cap %.1f MiB (blob %.1f MiB; pool-join %.1f, save-cache %.1f)", ( lift <= cap ? "ok" : "over" ), lift, cap, bm, j, s }' )"
    case "$verdict" in
        ok*) ok "S: the cache write's ${verdict#ok }" ;;
        *)   if [ "$( uname -s )" = Darwin ]; then no "S: the cache write's ${verdict#over }"; else info "S: ${verdict#over }"; fi ;;
    esac
fi

# ---- W ----
served="$( field '^\[mem\] def_lex ' "$E" served )"; fallback="$( field '^\[mem\] def_lex ' "$E" fallback )"
syms="$( field '^\[mem\] family symbols ' "$E" size )"
if [ -z "$served" ] || [ -z "$syms" ] || [ "$syms" -lt 5000 ]; then
    no "W: premise: def_lex served='$served', symbols='$syms' (want >= 5000 defs)"
elif [ "$served" -ge "$syms" ] && [ "$fallback" = 0 ]; then
    ok "W: all $served defs summed from one file walk ($syms symbols, fallback=0)"
else
    no "W: served=$served fallback=$fallback for $syms symbols — defs re-walked their own spans"
fi

# ---- B ----
sv="$( field '^\[mem\] def_lex ' "$TMP/spans.err" served )"
if [ ! -f "$TMP/walk.bin" ] || [ ! -f "$TMP/spans.bin" ]; then
    no "B: a run wrote no cache blob (walk: $( [ -f "$TMP/walk.bin" ] && echo yes || echo no ), spans: $( [ -f "$TMP/spans.bin" ] && echo yes || echo no ))"
elif [ "$sv" != 0 ]; then
    no "B: premise: RIPWIRE_TEST_DEF_LEX_SPANS=1 still served '$sv' defs from the file walk"
else
    same="$( python3 "$BLOBSAME" "$TMP/walk.bin" "$TMP/spans.bin" )"
    if [ "${same%% *}" = same ] && cmp -s "$TMP/walk.out" "$TMP/spans.out"; then
        ok "B: the blob (${same#same } B) and the map are byte-identical to the per-def span walk's"
    else
        no "B: file walk vs per-def spans: blob $same; map $( cmp -s "$TMP/walk.out" "$TMP/spans.out" && echo same || echo differs )"
    fi
fi

# ---- M, L, I (fixture B) ----
run b bmap
run b bskip -- --skipped
run b bgrep -- --grep=bundleOnlyToken
run b bcall -- --callers=bundleEntry
mfiles="$( field '^\[mem\] minified ' "$TMP/bmap.err" files )"; mdefs="$( field '^\[mem\] minified ' "$TMP/bmap.err" defs_dropped )"
mrefs="$( field '^\[mem\] minified ' "$TMP/bmap.err" refs_dropped )"; bsyms="$( field '^\[mem\] family symbols ' "$TMP/bmap.err" size )"
brow="$( grep -o '<h [^>]*p="bundle.js"[^>]*/>' "$TMP/bskip.out" | head -1 )"
if [ -z "$mfiles" ]; then
    no "M: no \`[mem] minified\` line"
elif [ "$mfiles" = 1 ] && [ "${mdefs:-0}" -ge 620 ] && [ "${mrefs:-0}" -ge 1 ] && [ -n "$bsyms" ] && [ "$bsyms" -le 3 ] \
     && printf '%s' "$brow" | grep -q 'minified-suspect'; then
    ok "M: bundle.js is minified-suspect and kept its top-level def only (files=$mfiles defs_dropped=$mdefs refs_dropped=$mrefs symbols=$bsyms)"
else
    no "M: files=$mfiles defs_dropped=$mdefs refs_dropped=$mrefs symbols=$bsyms row='$brow'"
fi
# H: every <h> row states min_bytes= (the bytes on minified lines), and the bundle's is positive and within the file
hrows="$( grep -c '<h ' "$TMP/bskip.out" )"; hmin="$( grep -o '<h [^>]*min_bytes="[0-9]*"[^>]*/>' "$TMP/bskip.out" | grep -c . )"
bmin="$( printf '%s' "$brow" | sed -n 's/.* min_bytes="\([0-9]*\)".*/\1/p' )"; bbytes="$( printf '%s' "$brow" | sed -n 's/.* bytes="\([0-9]*\)".*/\1/p' )"
if [ -n "$bmin" ] && [ -n "$bbytes" ] && [ "$hrows" -ge 1 ] && [ "$hmin" = "$hrows" ] && [ "$bmin" -ge 1000 ] && [ "$bmin" -le "$bbytes" ]; then
    ok "H: all $hrows <h> rows carry min_bytes=; bundle.js min_bytes=$bmin of bytes=$bbytes"
else
    no "H: <h> rows=$hrows with min_bytes=$hmin; bundle.js min_bytes='$bmin' bytes='$bbytes' row='$brow'"
fi
if grep -q 'bundle.js' "$TMP/bgrep.out"; then ok "L: --grep finds the bundle's nested text in bundle.js"; else no "L: --grep=bundleOnlyToken missed bundle.js: $( head -c 300 "$TMP/bgrep.out" )"; fi
if grep -q 'startApp' "$TMP/bcall.out"; then ok "I: --callers=bundleEntry still names app.js's startApp"; else no "I: --callers=bundleEntry: $( head -c 300 "$TMP/bcall.out" )"; fi

# ---- R (fixture C) ----
run c cmap
run c cskip -- --skipped
run c ckt -- --callers=persist
run c cgo -- --callers=setup
cfiles="$( field '^\[mem\] minified ' "$TMP/cmap.err" files )"
wsOf(){ python3 -c 'import sys; b=open(sys.argv[1],"rb").read(4096); print(sum(c in b" \t\n\r" for c in b)*1000//len(b), len(b)//(b.count(b"\n")+1))' "$1"; }
read -r ktWs ktLine <<<"$( wsOf "$TMP/c/ChatController.kt" )"; read -r goWs goLine <<<"$( wsOf "$TMP/c/runner.go" )"
rows="$( grep -o '<h [^>]*minified-suspect[^>]*/>' "$TMP/cskip.out" )"
if [ "${ktWs:-999}" -ge 70 ] || [ "${goWs:-999}" -ge 70 ] || [ ! -s "$TMP/cskip.out" ]; then
    no "R: premise: whitespace per mille kt=$ktWs go=$goWs (want both under 70, so the whitespace rule alone flags them), --skipped answered $( wc -c <"$TMP/cskip.out" | tr -d ' ' ) B"
elif [ -n "$rows" ]; then
    no "R: real source flagged minified-suspect: $rows"
elif [ "$cfiles" = 0 ] && grep -q 'sendMessage' "$TMP/ckt.out" && grep -q 'Run' "$TMP/cgo.out"; then
    ok "R: ChatController.kt (ws $ktWs per mille, $ktLine B/line) and runner.go (ws $goWs, $goLine B/line) are not minified-suspect; persist's caller sendMessage and setup's caller Run are indexed"
else
    no "R: \`[mem] minified\` files='$cfiles'; --callers=persist: $( grep -c sendMessage "$TMP/ckt.out" ) sendMessage; --callers=setup: $( grep -c Run "$TMP/cgo.out" ) Run"
fi

# ---- D (fixture D) ----
run d dmap RIPWIRE_TEST_MINIFIED_DROPS=1
run d dkeep RIPWIRE_TEST_MINIFIED_DROPS=keep
run d dskip -- --skipped
run d dmedia -- --callers=normalizeClip
run d dvoice -- --callers=decodeVoice
run d droute -- --callers=isRoutedPath
dfiles="$( field '^\[mem\] minified ' "$TMP/dmap.err" files )"
ddrops="$( grep -c '^\[minified-drop\] ' "$TMP/dmap.err" )"
read -r mdWs mdLine <<<"$( wsOf "$TMP/d/media-playback.ts" )"; read -r vcWs vcLine <<<"$( wsOf "$TMP/d/voice-preflight.fixture.ts" )"
read -r rtLen rtWs <<<"$( python3 -c 'import sys; l=open(sys.argv[1],"rb").read().split(b"\n")[0]; print(len(l), sum(c in b" \t" for c in l)*1000//len(l))' "$TMP/d/route-patterns.ts" )"
drows="$( grep -o '<h [^>]*minified-suspect[^>]*/>' "$TMP/dskip.out" )"
dsame="$( python3 "$BLOBSAME" "$TMP/dmap.bin" "$TMP/dkeep.bin" )"
if [ "${mdWs:-999}" -ge 70 ] || [ "${vcWs:-999}" -ge 70 ] || [ "${mdLine:-0}" -lt 1000 ] || [ "${vcLine:-0}" -lt 1000 ] || [ "${rtLen:-0}" -lt 1000 ] || [ "${rtWs:-999}" -ge 70 ] || [ ! -s "$TMP/dskip.out" ]; then
    no "D: premise: media ws $mdWs per mille at $mdLine B/line, voice ws $vcWs at $vcLine B/line, route regex line $rtLen B at ws $rtWs (want all under 70 at 1000+, so a rule that counts literals flags them); --skipped answered $( wc -c <"$TMP/dskip.out" | tr -d ' ' ) B"
elif [ -n "$drows" ]; then
    no "D: data-literal fixture source flagged minified-suspect: $drows"
elif [ "$dfiles" = 0 ] && [ "$ddrops" = 0 ] && [ "${dsame%% *}" = same ] && cmp -s "$TMP/dmap.out" "$TMP/dkeep.out" \
     && grep -q 'playbackFixture' "$TMP/dmedia.out" && grep -q 'voicePreflightFixture' "$TMP/dvoice.out" && grep -q 'routeFixture' "$TMP/droute.out"; then
    ok "D: media-playback.ts (ws $mdWs per mille, $mdLine B/line), voice-preflight.fixture.ts (ws $vcWs, $vcLine B/line) and route-patterns.ts (a $rtLen B regex line, ws $rtWs) have no minified line; blob (${dsame#same } B) and map byte-identical to the no-drop parse; playbackFixture, voicePreflightFixture and routeFixture are callers"
else
    no "D: \`[mem] minified\` files='$dfiles', drops listed $ddrops, blob vs no-drop parse: $dsame, map $( cmp -s "$TMP/dmap.out" "$TMP/dkeep.out" && echo same || echo differs ); --callers=normalizeClip: $( grep -c playbackFixture "$TMP/dmedia.out" ) playbackFixture; --callers=decodeVoice: $( grep -c voicePreflightFixture "$TMP/dvoice.out" ) voicePreflightFixture; --callers=isRoutedPath: $( grep -c routeFixture "$TMP/droute.out" ) routeFixture"
fi

# ---- P (fixture P) ----
run p pmap RIPWIRE_TEST_MINIFIED_DROPS=1
run p pskip -- --skipped
run p pcall -- --callers=persistRecord
pfiles="$( field '^\[mem\] minified ' "$TMP/pmap.err" files )"; pdefs="$( field '^\[mem\] minified ' "$TMP/pmap.err" defs_dropped )"
plisted="$( grep -c '^\[minified-drop\] ' "$TMP/pmap.err" )"; poff="$( grep '^\[minified-drop\] ' "$TMP/pmap.err" | grep -vc '^\[minified-drop\] [^ ]*mixed\.js:1 ' )"
prow="$( grep -o '<h [^>]*p="mixed.js"[^>]*/>' "$TMP/pskip.out" | head -1 )"
pline="$( head -1 "$TMP/p/mixed.js" | wc -c | tr -d ' ' )"
if [ "${pline:-0}" -lt 4096 ] || [ -z "$pfiles" ]; then
    no "P: premise: line 1 is $pline B (want 4096+, so the leading sample is all packed code); \`[mem] minified\` files='$pfiles'"
elif [ "$pfiles" = 1 ] && [ "${pdefs:-0}" -ge 150 ] && [ "$plisted" = "$pdefs" ] && [ "$poff" = 0 ] && printf '%s' "$prow" | grep -q 'minified-suspect' \
     && grep -q 'save' "$TMP/pcall.out" && grep -q 'innerNormal' "$TMP/pcall.out"; then
    ok "P: line 1 ($pline B) dropped $pdefs nested defs, all on line 1; the normal lines are indexed (--callers=persistRecord names save and innerNormal)"
else
    no "P: files=$pfiles defs_dropped=$pdefs listed=$plisted off-line-1=$poff row='$prow'; --callers=persistRecord: $( grep -c 'save' "$TMP/pcall.out" ) save, $( grep -c innerNormal "$TMP/pcall.out" ) innerNormal"
fi

# ---- RECALL (a planted bundle always; real repos opt-in) ----
mkdir -p "$TMP/planted"; cp "$TMP/p/mixed.js" "$TMP/planted/mixed.bundle.js"   # P's file under a bundle name: its drops are legal
recallOut="${RIPWIRE_RECALL_OUT:-$TMP/recall.txt}"; : >"$recallOut"
recallRoots=( "$TMP/planted" )
if [ -n "${RIPWIRE_RECALL_ROOTS:-}" ]; then IFS=: read -r -a moreRoots <<<"$RIPWIRE_RECALL_ROOTS"; recallRoots+=( "${moreRoots[@]}" ); fi
for root in "${recallRoots[@]}"; do
    if [ ! -d "$root" ]; then no "RECALL: $root is not a directory — nothing measured"; continue; fi
    rm -rf "$TMP/cache"; mkdir -p "$TMP/cache"
    ( cd "$root" && env TMPDIR="$TMP/cache" RIPWIRE_HOME="$TMP/home" RIPWIRE_STATS=1 RIPWIRE_TEST_MINIFIED_DROPS=1 "$BIN" . >/dev/null 2>"$TMP/recall.err" )
    rfiles="$( field '^\[mem\] minified ' "$TMP/recall.err" files )"
    printf '== %s files=%s defs_dropped=%s\n' "$root" "${rfiles:-?}" "$( field '^\[mem\] minified ' "$TMP/recall.err" defs_dropped )" >>"$recallOut"
    grep '^\[minified-drop\] ' "$TMP/recall.err" | sed 's/^\[minified-drop\] //' | sort -t: -k1,1 -k2,2n >>"$recallOut"
    [ -n "$rfiles" ] || no "RECALL: $root: no \`[mem] minified\` line (stats missing — nothing measured)"
done
# Each drop is judged twice, independently of the rule's own code: its FILE must carry a bundle / generated / vendored mark in
# its path (hand-written = none), and its LINE, read back from disk, must be one the rule may judge minified at all (1000 B+
# under 70 per mille whitespace). A drop on a short line is a fact taken from a normal line (the per-file rule's failure).
verdict="$( python3 - "$recallOut" "$TMP/planted" <<'EOF'
import os, re, sys
row = re.compile(r'^(.*):(\d+) (.*)$')   # path:line name; the path may hold spaces
mark = re.compile(r'(\.min\.|bundle|iife|\.generated[./]|(^|/)generated/|(^|/)(dist|vendor|third_party|static)/)')
lines_of = {}
def packed(root, path, n):
    key = os.path.join(root, path)
    if key not in lines_of:
        try: lines_of[key] = open(key, 'rb').read().split(b'\n')
        except OSError: lines_of[key] = []
    ls = lines_of[key]
    if n < 1 or n > len(ls): return False
    t = ls[n - 1]
    return len(t) >= 1000 and sum(c in b' \t\r\f\v' for c in t) * 1000 < 70 * len(t)
files, root, bad, offline, planted = {}, '', 0, 0, 0
for line in open(sys.argv[1]):
    if line.startswith('== '):
        root = line[3:].rsplit(' files=', 1)[0]; print('  ' + line.rstrip()); continue
    m = row.match(line.rstrip('\n'))
    if not m:
        print('  UNPARSED ' + line.rstrip()); bad += 1; continue
    path, n, name = m.group(1), int(m.group(2)), m.group(3)
    on = packed(root, path, n)
    offline += not on
    planted += root == sys.argv[2]
    files.setdefault((root, path), []).append(name if on else name + '@L%d!' % n)
for (root, path), names in sorted(files.items()):
    hand = not mark.search(path)
    bad += hand
    short = sum(x.endswith('!') for x in names)
    print('  %s %s: %d dropped%s (%s%s)' % ('HAND' if hand else 'gen ', path, len(names), ', %d on a short line' % short if short else '',
                                           ' '.join(names[:12]), ' ...' if len(names) > 12 else ''))
print('BAD %d OFFLINE %d PLANTED %d FILES %d' % (bad, offline, planted, len(files)))
EOF
)"
printf '%s\n' "$verdict" | grep -v '^BAD '
set -- $( printf '%s\n' "$verdict" | grep '^BAD ' )
if [ "${6:-0}" -lt 150 ]; then
    no "RECALL: premise: the planted bundle dropped ${6:-?} defs (want >= 150) — the drop list is not being read"
elif [ "${2:-x}" = 0 ] && [ "${4:-x}" = 0 ]; then
    ok "RECALL: ${8:-0} files lost defs, none hand-written, every drop on a long packed line (planted ${6}; full list: $recallOut)"
else
    no "RECALL: ${2:-?} hand-written files lost defs, ${4:-?} drops on a short line (full list: $recallOut)"
fi
[ -n "${RIPWIRE_RECALL_ROOTS:-}" ] || info "RECALL: RIPWIRE_RECALL_ROOTS unset (dir[:dir...]): the planted bundle only"

if [ "$fail" = 0 ]; then echo "PASS minifiedlexpeakcheck"; else echo "FAIL minifiedlexpeakcheck"; exit 1; fi
