#!/usr/bin/env bash
# noisetiercheck.sh — NOISE-TIERS (src/fornoisetier.h): three --for down-weights at the calibrated x0.35, disclosed with counts.
#   amalgam   a file whose bodied definitions restate several other files whole (a single-header build) — found by CONTENT
#   vendored  a nested subtree whose files' leading comments name a copyright holder other than the tree's own (FileHealth::copyrightHolder)
#   docs      code under docs/ doc/ demos/ demo/ examples/ example/ stories/ storybook/ __stories__/ or a *.stories.* file, unless the task
#             speaks of doc(s), documentation, demo(s), example(s), storybook, story or stories
#
# ARMS — [P] RED with RIPWIRE_NOISE_TIERS=0 (the pre-tier ranking, measured on the same binary), [G] holds either way and must keep holding:
#   A1 [P] C++: the original definition (src/escape.cpp) outranks its single_include/ copy; the copy's candidates row carries
#          noise="amalgam"; route= says "amalgamated copies 1 file"; the export root says noise_tiers="amalgam:1"
#   A2 [G] the originals and a declarations-only umbrella header (include/lib.h, prototypes of every function) are not flagged
#   A3 [G] a big file that shares only common names with others (each other file's keys mostly outside it) is not an amalgam
#   A6 [G] sibling files that restate one small template inside a bigger file are not its parts: the copies must cover kAmalgamMinCopiedPct
#          of the file's definitions as a UNION (vue-vben apps/*/adapter: four siblings, 15 shared keys summed, 4 distinct)
#   A5 [G] the same single-file build at the REPOSITORY ROOT (gun.js, chroma.js: the project's own entry, edited in the same
#          commits as its parts) is not the tier: no amalgam count, the file unflagged
#   V1 [P] C: the project's own implementation outranks every row of the nested vendored tree (src/decnum/, a foreign holder);
#          those rows carry noise="vendored"; route= counts "vendored 4 files"
#   V2 [G] a tree whose every file names ONE holder (the project's own) flags nothing: no noise_tiers=, route= unchanged
#   V3 [G] a task naming the vendored directory (decnum) keeps it at x1.0: its rows score as with the tiers off
#   V4 [G] two foreign-holder files at the ROOT directory are never a vendored root (the root is not a subtree)
#   V8 [G] a holder that signs code in two top-level directories is the project's own even when "no holder" is the plurality
#          (geany: "The Geany contributors" in src/ and plugins/, outnumbered by scintilla/ and ctags/): only the vendored tree is flagged
#   V5 [G] the holder survives the cache: a warm run (blob written by the cold run) answers byte-identically
#   D1 [P] TS: the component source (packages/core/src/Select.js) outranks its docs/ demo; the demo carries noise="docs";
#          route= counts "docs/demos" files; a *.stories.tsx file is flagged too
#   D2 [G] a task that says "docs" keeps the demo at x1.0 (no docs count on the root)
#   D5 [G] the singular cues count too: a task that says "the example" (or doc, demo, story) keeps the demos at x1.0
#   D3 [G] a tree whose code is nearly all under examples/ (>= 90%) is the tree, not noise: inert (no noise_tiers=); at 4 of 5 it fires
#   O1 [G] inert: a tree with no detection answers byte-identically on and off (default XML and candidates export)
#   X1 [G] determinism (two runs byte-identical)   X2 [G] xmllint well-formed (default answer and candidates export)
#
# Usage:  RIPWIRE_BIN=build/ripwire bash test/noisetiercheck.sh   |   bash test/noisetiercheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "noisetiercheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" noisetiercheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
command -v xmllint >/dev/null 2>&1 || { echo "xmllint required"; exit 2; }
unset RIPWIRE_NOISE_TIERS RIPWIRE_NO_VENDOR_TIER
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home"; mkdir -p "$HOME"

# cand TREE TASK OUT [off] — the candidates export (top 200), tiers on (default) or off
cand(){ if [ "${4:-}" = off ]; then RIPWIRE_NOISE_TIERS=0 "$BIN" "$1" --no-cache --for="$2" --format=candidates --top-k=200 >"$3" 2>/dev/null
        else "$BIN" "$1" --no-cache --for="$2" --format=candidates --top-k=200 >"$3" 2>/dev/null; fi; }
xmlfor(){ if [ "${3:-}" = off ]; then RIPWIRE_NOISE_TIERS=0 "$BIN" "$1" --no-cache --for="$2" 2>/dev/null; else "$BIN" "$1" --no-cache --for="$2" 2>/dev/null; fi; }
# q FILE EXPR — python over the export: rows = [(r, s, path, noise)], root = attribute dict
q(){ python3 - "$1" "$2" <<'EOF'
import sys, xml.etree.ElementTree as ET
t = ET.parse(sys.argv[1]).getroot()
rows = [(int(c.get('r')), float(c.get('s')), c.get('p'), c.get('noise', ''), c.get('n')) for c in t.findall('cand')]
root = dict(t.attrib)
def best(prefix): return min([r for r, s, p, z, n in rows if p.startswith(prefix)] or [10**9])
def flagged(prefix, tag): return [p for r, s, p, z, n in rows if p.startswith(prefix) and z == tag]
def unflagged(prefix): return all(z == '' for r, s, p, z, n in rows if p.startswith(prefix))
def score(prefix, name): return max([s for r, s, p, z, n in rows if p.startswith(prefix) and n == name] or [-1.0])
print(eval(sys.argv[2]))
EOF
}

# ── A: a C++ library and its single-header build ─────────────────────────────────────────────────────────────────────────
A="$TMP/amal"; mkdir -p "$A/src" "$A/include" "$A/single_include/lib"
for n in parser lexer writer reader escape number; do
  { echo "namespace lib {"; echo "class ${n}_impl {"
    for m in open close step flush; do echo "  int ${m}_$n(int x) { int y = x; for (int i = 0; i < 3; ++i) { y += i; } return y; }"; done
    echo "};"; echo "}"; } >"$A/src/$n.cpp"
done
cat >>"$A/src/escape.cpp" <<'EOF'
namespace lib {
// replace every control character of a text with its unicode sequence before it is written out
int dump_escaped(const char* s) { int n = 0; while (*s) { if (*s < 0x20) { n += 6; } ++s; } return n; }
}
EOF
{ echo "// generated single header"; for n in parser lexer writer reader escape number; do cat "$A/src/$n.cpp"; done; } >"$A/single_include/lib/lib.hpp"
{ echo "namespace lib {"; echo "int dump_escaped(const char* s);"; for n in parser lexer writer reader escape number; do echo "int open_$n(int x);"; done; echo "}"; } >"$A/include/lib.h"
# A3's near miss: a registry with many functions, two of them sharing a common name with each original (open_*), the rest its own
{ echo "namespace lib {"; echo "class registry {"
  for i in $(seq 1 24); do echo "  int entry_$i(int x) { int y = x * $i; return y; }"; done
  echo "};"; echo "}"; } >"$A/src/registry.cpp"
QA="dump_escaped should replace control characters with unicode sequences when the text is written out"
cand "$A" "$QA" "$TMP/a.on"; cand "$A" "$QA" "$TMP/a.off" off
if [ "$( q "$TMP/a.off" "best('src/escape.cpp') < best('single_include/')" )" = True ]; then
  no "A1 premise: with the tiers off the copy should outrank the original (the RED state) — fixture no longer exercises the tier"
fi
if [ "$( q "$TMP/a.on" "best('src/escape.cpp') < best('single_include/') and len(flagged('single_include/', 'amalgam')) > 0 and root.get('noise_tiers') == 'amalgam:1'" )" = True ]; then
  ok "A1 the original outranks its single-header copy; the copy is noise=\"amalgam\"; noise_tiers=\"amalgam:1\""
else no "A1 amalgam: original=$( q "$TMP/a.on" "best('src/escape.cpp')" ) copy=$( q "$TMP/a.on" "best('single_include/')" ) root=$( q "$TMP/a.on" "root" )"; fi
xa="$( xmlfor "$A" "$QA" )"
case "$xa" in *'route="subtoken+body; noise tiers x0.35: amalgamated copies 1 file"'*) ok "A1 route= discloses the count";; *) no "A1 route=: $( printf '%s' "$xa" | grep -oE 'route="[^"]*"' )";; esac
if [ "$( q "$TMP/a.on" "unflagged('src/') and unflagged('include/')" )" = True ]; then ok "A2 originals and the declarations-only header are not flagged"; else no "A2 an original or the umbrella header was flagged"; fi
if [ "$( q "$TMP/a.on" "unflagged('src/registry.cpp')" )" = True ]; then ok "A3 a file sharing only common names is not an amalgam"; else no "A3 registry.cpp flagged"; fi


# A4: sibling implementations of one interface (keras backend/{jax,numpy,torch,...}/ops/nn.py) each define the same functions:
# every one "contains" the others, but none is a copy — a copy is larger than each part it restates (kAmalgamPartMaxPct)
A4="$TMP/twins"; mkdir -p "$A4/ops"
for b in jax numpy torch tensorflow openvino; do
  mkdir -p "$A4/backend/$b"
  { for fn in relu sigmoid softmax gelu silu elu selu tanh conv pool dropout batch_norm layer_norm attention embedding one_hot top_k ctc_loss; do
      echo "def ${fn}(x, axis=-1):"; echo "    y = x  # $b"; echo "    return y"; echo; done; } >"$A4/backend/$b/nn.py"
done
echo "def relu(x):" >"$A4/ops/nn.py"; echo "    return x" >>"$A4/ops/nn.py"
for m in math linalg image core random fft io losses metrics optimizers; do   # the project's own modules: the cover cap must not hide the arm
  { echo "def ${m}_apply(x):"; echo "    return x"; } >"$A4/ops/$m.py"
done
cand "$A4" "the gelu activation returns the wrong value for negative inputs" "$TMP/a4.on"
if [ "$( q "$TMP/a4.on" "'amalgam' not in root.get('noise_tiers', '') and unflagged('backend/')" )" = True ]; then
  ok "A4 sibling backends defining the same functions are not amalgamated copies"
else no "A4 root=$( q "$TMP/a4.on" "root" )"; fi
# A6: sibling apps that each restate one small template (vue-vben apps/{web-antd,web-ele,web-naive,web-tdesign}/src/adapter): the
# bigger sibling "contains" four smaller ones, but the four restate the SAME four definitions — 16 summed, 4 distinct of its 20
A6="$TMP/siblings"; mkdir -p "$A6/apps/big" "$A6/lib"
for a in ele naive tdesign vant; do
  mkdir -p "$A6/apps/$a"
  { echo "namespace app {"; for fn in setup_form setup_table setup_modal setup_theme; do echo "int ${fn}(int x) { int y = x; return y + 1; }"; done; echo "}"; } >"$A6/apps/$a/adapter.cpp"
done
{ echo "namespace app {"; for fn in setup_form setup_table setup_modal setup_theme; do echo "int ${fn}(int x) { int y = x; return y + 1; }"; done
  for i in $( seq 1 16 ); do echo "int big_widget_$i(int x) { return x * $i; }"; done; echo "}"; } >"$A6/apps/big/adapter.cpp"
for m in math io net time; do echo "int ${m}_apply(int x) { return x; }" >"$A6/lib/$m.cpp"; done
cand "$A6" "the modal dialog theme does not follow the selected color scheme" "$TMP/a6.on"
if [ "$( q "$TMP/a6.on" "'amalgam' not in root.get('noise_tiers', '') and unflagged('apps/')" )" = True ]; then
  ok "A6 sibling files restating one template are not parts of an amalgamated copy"
else no "A6 root=$( q "$TMP/a6.on" "root" ) flagged=$( q "$TMP/a6.on" "flagged('apps/', 'amalgam')" )"; fi
# ── V: a C project with a nested vendored tree ───────────────────────────────────────────────────────────────────────────
V="$TMP/vend"; mkdir -p "$V/src/decnum" "$V/src/util"
cat >"$V/src/value.c" <<'EOF'
/* print a value, rounding the last digit */
int value_format_number(double d, char* out, int precision) { int n = 0; while (precision-- > 0) { out[n++] = '0' + (int)d % 10; d *= 10; } return n; }
EOF
cat >"$V/src/util/strbuf.c" <<'EOF'
int strbuf_append(char* b, const char* s) { int n = 0; while (s[n]) { b[n] = s[n]; ++n; } return n; }
EOF
# the project's own other modules: the vendored tree is a minority of the code (the cover cap, fornoisetier.h)
for n in lexer parser compiler bytecode jv_alloc jv_print main; do
  echo "int ${n}_init(int flags) { int state = flags; for (int i = 0; i < 4; ++i) { state ^= i; } return state; }" >"$V/src/$n.c"
done
for n in decnumber decctx decpacked decsingle; do
  cat >"$V/src/decnum/$n.c" <<EOF
/* ------------------------------------------------------------------ */
/* Copyright (c) Example Numerics Corporation, 2000, 2009.  All rights reserved. */
/* ------------------------------------------------------------------ */
int ${n}_number_to_text(const char* number, char* text, int precision) { int decimal = 0; while (number[decimal]) { text[decimal] = number[decimal]; ++decimal; } return decimal + precision; }
int ${n}_round(int decimal, int precision) { return decimal + precision; }
EOF
done
QV="number formatting loses precision when a decimal value is converted to text"
cand "$V" "$QV" "$TMP/v.on"; cand "$V" "$QV" "$TMP/v.off" off
if [ "$( q "$TMP/v.off" "best('src/value.c') < best('src/decnum/')" )" = True ]; then
  no "V1 premise: with the tiers off a vendored row should outrank the own implementation (the RED state)"
fi
if [ "$( q "$TMP/v.on" "best('src/value.c') < best('src/decnum/') and len(set(flagged('src/decnum/', 'vendored'))) == 4 and unflagged('src/value.c') and unflagged('src/util/') and root.get('noise_tiers') == 'vendored:4'" )" = True ]; then
  ok "V1 the own implementation outranks the nested vendored tree; its 4 files are noise=\"vendored\""
else no "V1 vendored: own=$( q "$TMP/v.on" "best('src/value.c')" ) vendored=$( q "$TMP/v.on" "best('src/decnum/')" ) root=$( q "$TMP/v.on" "root" )"; fi
xv="$( xmlfor "$V" "$QV" )"
case "$xv" in *'noise tiers x0.35: vendored 4 files"'*) ok "V1 route= discloses the count";; *) no "V1 route=: $( printf '%s' "$xv" | grep -oE 'route="[^"]*"' )";; esac
# V2: every file carries the project's own holder
V2="$TMP/own"; cp -R "$V" "$V2"
for f in $( find "$V2/src" -name '*.c' ! -path '*/decnum/*' ); do { echo "/* Copyright (c) Example Numerics Corporation, 2010. */"; cat "$f"; } >"$f.t" && mv "$f.t" "$f"; done
cand "$V2" "$QV" "$TMP/v2.on"
if [ "$( q "$TMP/v2.on" "'noise_tiers' not in root and unflagged('')" )" = True ]; then ok "V2 one holder everywhere flags nothing"; else no "V2 root=$( q "$TMP/v2.on" "root" )"; fi
# V3: the task names the vendored directory
QV3="decnum rounding loses precision when a decimal value is converted to text"
cand "$V" "$QV3" "$TMP/v3.on"; cand "$V" "$QV3" "$TMP/v3.off" off
if [ "$( q "$TMP/v3.on" "score('src/decnum/decnumber.c', 'decnumber_round')" )" = "$( q "$TMP/v3.off" "score('src/decnum/decnumber.c', 'decnumber_round')" )" ] \
   && [ "$( q "$TMP/v3.on" "'vendored' not in root.get('noise_tiers', '')" )" = True ]; then ok "V3 a task naming the vendored directory keeps it at x1.0"
else no "V3 on=$( q "$TMP/v3.on" "score('src/decnum/decnumber.c', 'decnumber_round')" ) off=$( q "$TMP/v3.off" "score('src/decnum/decnumber.c', 'decnumber_round')" ) root=$( q "$TMP/v3.on" "root" )"; fi
# V4: foreign-holder files at the root directory
V4="$TMP/rootfiles"; mkdir -p "$V4/src"; cp "$V/src/"*.c "$V4/src/"; cp "$V/src/decnum/decnumber.c" "$V/src/decnum/decctx.c" "$V4/"
cand "$V4" "$QV" "$TMP/v4.on"
if [ "$( q "$TMP/v4.on" "'noise_tiers' not in root" )" = True ]; then ok "V4 the root directory is never a vendored root"; else no "V4 root=$( q "$TMP/v4.on" "root" )"; fi
# V6: a foreign-holder subtree that CALLS the host's code is the host's own module with per-file copyright lines (a model
# directory in a framework: "Copyright The Qwen Team"), not a third-party tree — vendored code does not know its host
V6="$TMP/hostcalls"; cp -R "$V" "$V6"
for n in decnumber decctx decpacked decsingle; do
  cat >>"$V6/src/decnum/$n.c" <<EOF
int ${n}_setup(int flags) { return lexer_init(flags) + parser_init(flags) + compiler_init(flags) + bytecode_init(flags); }
int ${n}_emit(int flags) { return jv_print_init(flags) + jv_alloc_init(flags) + main_init(flags); }
EOF
done
cand "$V6" "$QV" "$TMP/v6.on"
if [ "$( q "$TMP/v6.on" "'vendored' not in root.get('noise_tiers', '') and unflagged('src/decnum/')" )" = True ]; then
  ok "V6 a foreign-holder subtree that calls into the host is not vendored"
else no "V6 root=$( q "$TMP/v6.on" "root" )"; fi
# V7: a holder-marked subtree holding MOST of the tree's definitions is the project itself whose headers only some files carry
# (meson: mesonbuild/ says "The Meson development team", the many small "test cases/" files say nothing) — never vendored
V7="$TMP/mostdefs"; cp -R "$V" "$V7"
for n in decnumber decctx decpacked decsingle; do
  for i in $( seq 1 12 ); do echo "int ${n}_digit_$i(int decimal) { return decimal * $i; }" >>"$V7/src/decnum/$n.c"; done
done
cand "$V7" "$QV" "$TMP/v7.on"
if [ "$( q "$TMP/v7.on" "'vendored' not in root.get('noise_tiers', '') and unflagged('src/decnum/')" )" = True ]; then
  ok "V7 a holder-marked subtree with most of the definitions is not vendored"
else no "V7 root=$( q "$TMP/v7.on" "root" )"; fi
# V8: the project's holder signs src/ AND plugins/, but unsigned test files make "no holder" the plurality (geany: the Geany
# contributors' 111 files are outnumbered by scintilla/'s and ctags/'s): a holder spread over two top-level directories is the
# project's own; the vendored tree, whose holder signs only its own subtree, is still flagged
V8="$TMP/spread"; mkdir -p "$V8/src" "$V8/plugins" "$V8/editlib/decnum" "$V8/tests"
for n in editor document keybindings sciwrappers; do
  { echo "/* Copyright 2005 The Example contributors */"; echo "int ${n}_update_cursor(int column) { int margin = column; return margin + 1; }"; } >"$V8/src/$n.c"
done
for n in splitwindow filebrowser; do
  { echo "/* Copyright 2005 The Example contributors */"; echo "int ${n}_init(int flags) { return flags; }"; } >"$V8/plugins/$n.c"
done
cp "$V/src/decnum/"*.c "$V8/editlib/decnum/"
for i in $( seq 1 12 ); do echo "int test_case_$i(int x) { return x - $i; }" >"$V8/tests/t$i.c"; done
cand "$V8" "the mouse cursor in the fold margin column does not update after a decimal number is converted to text" "$TMP/v8.on"
if [ "$( q "$TMP/v8.on" "unflagged('src/') and unflagged('plugins/') and len(set(flagged('editlib/decnum/', 'vendored'))) == 4 and root.get('noise_tiers') == 'vendored:4'" )" = True ]; then
  ok "V8 a holder signing two top-level directories is the project's own; only the vendored tree is flagged"
else no "V8 root=$( q "$TMP/v8.on" "root" ) src=$( q "$TMP/v8.on" "flagged('src/', 'vendored')" )"; fi
# V5: the holder survives the cache
cold="$( "$BIN" "$V" --cache="$TMP/v.blob" --for="$QV" --format=candidates --top-k=50 2>/dev/null )"
warm="$( "$BIN" "$V" --cache="$TMP/v.blob" --for="$QV" --format=candidates --top-k=50 2>/dev/null )"
if [ -n "$cold" ] && [ "$cold" = "$warm" ] && printf '%s' "$warm" | grep -q 'noise="vendored"'; then ok "V5 a warm run answers byte-identically, the vendored rows still flagged"
else no "V5 cold and warm differ, or the warm run lost the holder"; fi

# A5: the same build at the repository root is the project's own entry file (gun.js, sea.js, chroma.js are edited alongside
# their parts), not a copy tucked into single_include/ or dist/: the tier leaves it alone
A5="$TMP/rootamal"; cp -R "$A" "$A5"; mv "$A5/single_include/lib/lib.hpp" "$A5/lib.hpp"; rm -rf "$A5/single_include"
cand "$A5" "$QA" "$TMP/a5.on"
if [ "$( q "$TMP/a5.on" "'amalgam' not in root.get('noise_tiers', '') and unflagged('lib.hpp')" )" = True ]; then
  ok "A5 a single-file build at the repository root is not an amalgamated copy"
else no "A5 root=$( q "$TMP/a5.on" "root" ) lib.hpp=$( q "$TMP/a5.on" "flagged('lib.hpp', 'amalgam')" )"; fi
# ── D: a TS component library with docs/ demos and stories ──────────────────────────────────────────────────────────────
D="$TMP/docs"; mkdir -p "$D/packages/core/src/Select" "$D/docs/src/pages/select" "$D/packages/core/src/Button"
cat >"$D/packages/core/src/Select/Select.js" <<'EOF'
export function renderSelect(props) { const chosen = props.value; return props.open ? chosen : null; }
EOF
cat >"$D/packages/core/src/Button/Button.js" <<'EOF'
export function renderButton(props) { return props.label; }
EOF
for n in Checkbox Radio Slider Switch Tabs Tooltip Dialog Popover; do
  mkdir -p "$D/packages/core/src/$n"; echo "export function render$n(props) { return props.children; }" >"$D/packages/core/src/$n/$n.js"
done
for n in NativeSelectDemo MultipleSelectDemo SelectMenuDemo; do
cat >"$D/docs/src/pages/select/$n.js" <<EOF
export function ${n}SelectMenu(props) { const options = [ 'select', 'menu', 'options', 'chosen', 'value', 'opens' ]; return options.map((o) => o + props.select + props.menu + props.chosen); }
EOF
done
cat >"$D/packages/core/src/Select/Select.stories.tsx" <<'EOF'
export function SelectStoryMenuOptions(select: string, menu: string, options: string[]) { return options.map((o) => select + menu + o); }
EOF
QD="the select menu options do not report the chosen value when the menu opens"
cand "$D" "$QD" "$TMP/d.on"; cand "$D" "$QD" "$TMP/d.off" off
if [ "$( q "$TMP/d.off" "best('packages/core/src/Select/Select.js') < best('docs/')" )" = True ]; then
  no "D1 premise: with the tiers off a docs/ demo should outrank the component source (the RED state)"
fi
if [ "$( q "$TMP/d.on" "best('packages/core/src/Select/Select.js') < best('docs/') and len(set(flagged('docs/', 'docs'))) == 3 and flagged('packages/core/src/Select/Select.stories.tsx', 'docs') and root.get('noise_tiers') == 'docs:4'" )" = True ]; then
  ok "D1 the component outranks its docs/ demos; demos and the stories file are noise=\"docs\" (4 files)"
else no "D1 docs: src=$( q "$TMP/d.on" "best('packages/core/src/Select/Select.js')" ) docs=$( q "$TMP/d.on" "best('docs/')" ) root=$( q "$TMP/d.on" "root" )"; fi
QD2="the select menu options in the docs do not report the chosen value"
cand "$D" "$QD2" "$TMP/d2.on"
if [ "$( q "$TMP/d2.on" "'noise_tiers' not in root" )" = True ]; then ok "D2 a task that says docs keeps the demos at x1.0"; else no "D2 root=$( q "$TMP/d2.on" "root" )"; fi
cand "$D" "the select menu options in the example project do not report the chosen value" "$TMP/d5.on"
if [ "$( q "$TMP/d5.on" "'noise_tiers' not in root" )" = True ]; then ok "D5 a task that says \"the example\" keeps the demos at x1.0"; else no "D5 root=$( q "$TMP/d5.on" "root" )"; fi
# D4: docs/ nested inside a package is the package's code (impacket/examples/ntlmrelayx is imported library code): only a
# TOP-LEVEL docs/ demos/ examples/ stories/ directory is the tier; a *.stories.* file is, wherever it sits
D4="$TMP/nested"; cp -R "$D" "$D4"; mv "$D4/docs" "$D4/packages/core/src/docs"
cand "$D4" "$QD" "$TMP/d4.on"
if [ "$( q "$TMP/d4.on" "root.get('noise_tiers') == 'docs:1' and unflagged('packages/core/src/docs/') and bool(flagged('packages/core/src/Select/Select.stories.tsx', 'docs'))" )" = True ]; then
  ok "D4 a docs/ directory nested in a package is not the tier; the stories file still is"
else no "D4 root=$( q "$TMP/d4.on" "root" )"; fi
D3="$TMP/mostly"; mkdir -p "$D3/examples/a" "$D3/examples/b" "$D3/lib"
cp "$D/docs/src/pages/select/NativeSelectDemo.js" "$D3/examples/a/"; cp "$D/docs/src/pages/select/MultipleSelectDemo.js" "$D3/examples/b/"
cp "$D/packages/core/src/Select/Select.js" "$D3/lib/"
for i in $( seq 1 8 ); do mkdir -p "$D3/examples/x$i"; sed "s/NativeSelectDemo/Ex$i/" "$D/docs/src/pages/select/NativeSelectDemo.js" >"$D3/examples/x$i/Ex$i.js"; done
cand "$D3" "$QD" "$TMP/d3.on"   # 10 of 11 code files under examples/: 91%
if [ "$( q "$TMP/d3.on" "'noise_tiers' not in root" )" = True ]; then ok "D3 a tree nearly all under examples/ is inert"; else no "D3 root=$( q "$TMP/d3.on" "root" )"; fi
rm -rf "$D3/examples/x5" "$D3/examples/x6" "$D3/examples/x7" "$D3/examples/x8" "$D3/examples/b"
cand "$D3" "$QD" "$TMP/d3b.on"   # 5 of 6: 83%, under the docs cap
if [ "$( q "$TMP/d3b.on" "root.get('noise_tiers') == 'docs:5'" )" = True ]; then ok "D3 ...at 5 of 6 code files the docs tier still fires"; else no "D3b root=$( q "$TMP/d3b.on" "root" )"; fi

# ── O / X: inertness, determinism, well-formedness ───────────────────────────────────────────────────────────────────────
N="$TMP/none"; mkdir -p "$N/src"; cp "$V/src/value.c" "$N/src/"; cp "$V/src/util/strbuf.c" "$N/src/"
on="$( xmlfor "$N" "$QV" )"; off="$( xmlfor "$N" "$QV" off )"
cand "$N" "$QV" "$TMP/n.on"; cand "$N" "$QV" "$TMP/n.off" off
if [ -n "$on" ] && [ "$on" = "$off" ] && cmp -s "$TMP/n.on" "$TMP/n.off"; then ok "O1 inert: no detection, default answer and export byte-identical on and off"
else no "O1 a tree with no detection answered differently on and off"; fi
r1="$( xmlfor "$A" "$QA" )"; r2="$( xmlfor "$A" "$QA" )"
if [ "$r1" = "$r2" ]; then ok "X1 two runs byte-identical"; else no "X1 nondeterministic answer"; fi
for f in "$TMP/a.on" "$TMP/v.on" "$TMP/d.on"; do xmllint --noout "$f" 2>/dev/null || no "X2 export not well-formed: $f"; done
for t in "$A|$QA" "$V|$QV" "$D|$QD"; do printf '%s' "$( xmlfor "${t%%|*}" "${t#*|}" )" | xmllint --noout - 2>/dev/null || no "X2 answer not well-formed: ${t%%|*}"; done
[ "$fail" = 0 ] && ok "X2 well-formed (default answers and exports)"

[ "$fail" = 0 ] && echo "noisetiercheck: all arms passed" || echo "noisetiercheck: FAILED"
exit "$fail"
