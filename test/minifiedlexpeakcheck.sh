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
#   - a minified-suspect file (ingest.h isMinifiedHealth, which now also needs long lines) keeps only its top-level defs
#     (ingest_parsepool.h keepTopLevelFactsOnly; owner 12-07: "drop minified symbols but keep the file listed").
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
#   M  the bundle is minified-suspect (its --skipped h row) and keeps its top-level def only: `[mem] minified files=1` with
#      defs_dropped >= 620 and refs_dropped >= 1, and at most 3 symbols in all (bundleEntry, app.js's startApp).
#   L  still listed and searchable: --grep finds a token that only the bundle's nested text holds, in bundle.js.
#   I  its importer still resolves: --callers=bundleEntry names app.js's startApp.
# Fixture C (tree c/): real source whose leading 4 KB is import lines — a Kotlin controller (openclaw's ChatController.kt:
# 44 B per line) and a Go runner (llm-d's runner.go: 49 B per line), whitespace under 7 % in both. The whitespace rule alone
# flagged them (owner 12-07: "yes do not want to flag real source"); the long-line condition keeps them whole.
#   R  neither file is minified-suspect (no --skipped minified-suspect row, `[mem] minified files=0`), the Kotlin methods
#      nested in their class are indexed (--callers=persist names sendMessage) and the Go file's calls are kept (--callers=setup
#      names Run). Red on c4d1ee8a1, whose --skipped rows both files minified-suspect.
#
# Usage: RIPWIRE_BIN=build/ripwire bash test/minifiedlexpeakcheck.sh
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*"; }
no(){ fail=1; printf '  FAIL  %s\n' "$*"; }
info(){ printf '  INFO  %s\n' "$*"; }

if ! "$BIN" --version 2>/dev/null | grep -q '^ripwire '; then
    echo "  FAIL  $BIN does not run"; echo "FAIL minifiedlexpeakcheck"; exit 1
fi

# ---- the fixtures ----
mkdir -p "$TMP/a" "$TMP/b" "$TMP/c"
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
    local blob; blob="$( find "$TMP/cache" -name 'ripwire-*-c*p*.bin' -type f | head -1 )"
    rm -f "$TMP/$label.bin"; [ -n "$blob" ] && cp "$blob" "$TMP/$label.bin"
    return 0
}
field(){ grep -E "$1" "$2" | head -1 | grep -oE "(^| )$3=[0-9.]+" | head -1 | cut -d= -f2; }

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
    same="$( python3 - "$TMP/walk.bin" "$TMP/spans.bin" <<'EOF'
import sys
a = bytearray(open(sys.argv[1], 'rb').read()); b = bytearray(open(sys.argv[2], 'rb').read())
for x in (a, b):
    x[13:21] = bytes(8)          # header: the legacy wall-clock write stamp
    x[-8:] = bytes(8)            # trailer: the digest over header + table
print('same %d' % len(a) if a == b else 'differ %d %d' % (len(a), len(b)))
EOF
)"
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

if [ "$fail" = 0 ]; then echo "PASS minifiedlexpeakcheck"; else echo "FAIL minifiedlexpeakcheck"; exit 1; fi
