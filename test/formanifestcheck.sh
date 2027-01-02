#!/usr/bin/env bash
# formanifestcheck.sh — MANIFEST-ROW (src/formanifest.h): a --for task that names a package, dependency, script, binary, build target
# or cargo feature a manifest defines carries <manifest_rows>, the manifests' defining lines, just before </ctx>; every other task is
# unchanged.
#
# ARMS (readers, one fixture per manifest format, created at runtime)
#   (n1) package.json: the sub-package the task names ranks first (its name and peer-dependency lines), the root manifest that only
#        lists the same libraries as dev-dependencies after it; matched= holds the task words as spelled
#   (n2) a script fires only when the task says script / npm: `lint` alone is silent, "the lint npm script" prints kind="script"
#   (n3) a generic name (`core`) never fires; (n4) the repo's own name never fires, with or without a kind word ("the acme package"), and adds its row only beside a real anchor
#   (n5) the main row needs a main / entry cue: "brokers" prints no kind="main" row, "the main entry of brokers" does
#   (c1) Cargo.toml: a [features] key fires; <feature_touch> lists the file naming at least half of the features (default and
#        _-private ones out), not one naming a single feature; (c2) a [dependencies.X] header is a dep row on the header line;
#   (c3) a [[bin]] name (`ferris-cli`, a hyphenated task word folded); (c4) a task naming only the crate itself is silent
#   (p1) pyproject.toml [project] name and an optional-dependencies extra; (s1) setup.cfg [metadata] name (an UNINDEXED file, found
#        in an indexed directory); (g1) go.mod module, a require-block dep by its dotted name (`nats.go`), an `// indirect` one silent;
#   (k1) CMakeLists.txt add_executable / add_library (any case), a ${VAR} name not read
# ARMS (1b entry points: pyproject / setup.cfg, through epmanifest.h's readers)
#   (e1) an in-repo example's [project.entry-points.<host>] entry fires on a plugin task even though the group is the repo's own name:
#        kind="entry-point" group="hostlib", the example's manifest first; (e2) the same names without a plugin / entry-point /
#        extension word are silent; (e3) a setup.cfg [options.entry_points] group matches by a dot segment (`hostlib.ext`);
#   (e4) a [project.scripts] key is an installed command: kind="bin", no group=
# ARMS (caps, dialects, placement)
#   (cap1) four manifests naming the word: files="4" shown="3" capped="1"; (cap2) four matching lines: rows="4" shown="3" capped="1"
#   (j1) --json carries no block; (b1) a token budget holds it (held="budget", no rows); (x1) MCP `for`: the same element bytes
#   (l1) --legend=full prints the long legend, the default the short one, the rows the same
#   (a1) the answer is well-formed XML, the block closes right before </ctx>, its legend defines every attribute it prints
# ARMS (CodeRabbit round on #565)
#   (cr1) a package.json name with a JSON escape (`pub\u006cish`) matches decoded (publish); the printed line stays the file's own text
#   (cr2) Cargo dependency tables only in the scopes Cargo reads: [package.metadata.dependencies] keys and a
#         [package.metadata.dependencies.X] header are silent; [target.'cfg(..)'.dependencies] and [workspace.dependencies] keys fire
#   (cr3) a CMake call longer than kCMakeMaxCallLines before its `)` still names its target
#   (cr4) CMake bracket comments inline (`add_library(#[[note]] inlinelib ..)`) and closing mid-line (`]] spanexe ..`): the text after
#         the closer is read; a `#` inside a quoted argument is no comment
#   (cr5) a manifest over 4 MiB is not read and makes files= a floor: floor="1" unread="1" (legend-defined, a1), the block still prints
#   (cr6) a probed go.mod that is a link: inside the root it is read, out of the root it is not (its module never prints) and is counted
#         in unread=
#   (cr7) an UNINDEXED setup.cfg's extras give a <feature_touch> (the indexed file naming them); n= the definition holding the line
#         (main's TOUCH-SYM). Merge of main 2026-11-17: an unindexed manifest's family has no typical directory (was a crash)
# ARMS (merge of main 2026-11-17)
#   (b2) a budget the block fits prints it whole; (b3) the budget fit prices <manifest_rows> (kForHeldBlocks) and holds it at 1400
#   (f4a) a retargeted touch row carries its own line's offset: no n= of the cfg line's holder
#   (fx1) a file name's extension (`book.toml`) is no task word: the `toml` dependency stays silent; "a dependency like toml" fires
# ARMS (CodeRabbit round on train #686)
#   (rd1) a defining line is source text: a package.json script's token literals print redacted, also one past the raw 120-byte
#         cut (redacted before the cut), and stderr counts every marker; (rd2) --no-redact prints them raw
#   (b4) the fit prices the block's legend (heldLegendAt reads `<!-- ripwire for manifest_rows:`): one token under the whole
#        price holds the block, the whole price prints the answer byte for byte
#   (x2) MCP `for` with budget_tokens=4000 (the CLI's b2): the block the answer and it fit prints whole, the CLI's bytes;
#   (x3) budget_tokens=100 still holds it
set -u
# θ5 (src/forpages.h): this gate reads the FULL page-1 legend of a default --for answer (or pins its bytes/rows); the default's
# core legend is pinned by test/corelegendcheck.sh, so the full legend is switched back on here.
export RIPWIRE_NO_CORE_LEGEND=1
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
export RIPWIRE_THETA11=0   # THETA11-FLIP (θ11 question-sites block on by default): (a1)(b1)(b3)(b4) read <manifest_rows> as the last element before the trailing legend / </ctx>; the question-sites block is pinned by test/forqsitescheck.sh
# sprint073r2 gate triage (isolation): SIGX (forsigx.h, default on) puts its <sigx> block after the LAST row block, so whenever a sigs
# row past r=10 carries attributes (a ranking fact: the file-evidence prior made cap2's r=11..13 such rows) it follows <manifest_rows>
# and (a1) reads the block as misplaced. (a1) is about the manifest block, not SIGX (pinned by test/forsigxcheck.sh), so SIGX is off.
export RIPWIRE_NO_SIGX=1
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
echo "formanifestcheck: BIN=$BIN"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" formanifestcheck   # a binary that cannot run fails every arm: stop before them
command -v python3 >/dev/null 2>&1 || { echo "python3 required"; exit 2; }
TMP="$( mktemp -d )"; trap 'rc=$?; rm -rf "$TMP"; exit $rc' EXIT   # keep the status: a set -u abort must not exit 0 (binoverridecheck)
export HOME="$TMP/home"; mkdir -p "$HOME"
F="$TMP/fx"

# ── fixtures ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
# npm: the repo dir is named acme and so is the root package
mkdir -p "$F/acme/packages/brokers" "$F/acme/packages/core" "$F/acme/src"
for p in alpha beta gamma delta; do
    mkdir -p "$F/acme/plugins/$p"
    printf '{\n  "name": "@acme/plugin-%s",\n  "peerDependencies": {\n    "kafkajs": "*"\n  }\n}\n' "$p" >"$F/acme/plugins/$p/package.json"
    printf 'export const %s = 1;\n' "$p" >"$F/acme/plugins/$p/index.js"
done
cat >"$F/acme/package.json" <<'J'
{
  "name": "acme",
  "scripts": {
    "test": "jest",
    "lint": "eslint ."
  },
  "devDependencies": {
    "mqtt": "5.0.0",
    "nats": "2.0.0"
  }
}
J
cat >"$F/acme/packages/brokers/package.json" <<'J'
{
  "name": "@acme/brokers",
  "main": "./index.js",
  "peerDependencies": {
    "@nats-io/transport-node": "*",
    "kafkajs": "*",
    "mqtt": "*"
  },
  "peerDependenciesMeta": {
    "mqtt": {
      "optional": true
    }
  }
}
J
printf '{\n  "name": "@acme/core"\n}\n' >"$F/acme/packages/core/package.json"
printf 'export function connect() { return 1; }\n' >"$F/acme/packages/brokers/index.js"
printf 'export function boot() { return 2; }\n' >"$F/acme/packages/core/index.js"
printf 'export function main() { return 3; }\n' >"$F/acme/src/app.js"

# Cargo: the repo dir and the crate are both ferris
mkdir -p "$F/ferris/ferris/src"
printf '[workspace]\nmembers = ["ferris"]\n' >"$F/ferris/Cargo.toml"
cat >"$F/ferris/ferris/Cargo.toml" <<'T'
[package]
name = "ferris"
version = "0.1.0"

[[bin]]
name = "ferris-cli"
path = "src/main.rs"

[features]
default = [
    "json",
]
json = ["dep:serde_json"]
multipart = ["dep:multer"]
form = []
tokio = []
__private = []

[dependencies]
serde_json = { version = "1", optional = true }
multer = { version = "2", optional = true }

[dependencies.tokio]
version = "1"
T
cat >"$F/ferris/ferris/src/lib.rs" <<'R'
//! Name | Description
//! `json` | JSON bodies
//! `multipart` | multipart forms
//! `form` | url-encoded forms
//! `tokio` | the runtime
pub fn route() -> u32 { 1 }
R
printf '// json helpers\npub fn parse() -> u32 { 2 }\n' >"$F/ferris/ferris/src/other.rs"
printf 'fn main() { }\n' >"$F/ferris/ferris/src/main.rs"

# Python: pyproject at the root, setup.cfg (not an indexed file) in a sub-package
mkdir -p "$F/pyrepo/widgetkit" "$F/pyrepo/sub"
cat >"$F/pyrepo/pyproject.toml" <<'T'
[project]
name = "widgetkit"
description = """
name = "notakey"
"""

[project.optional-dependencies]
msgpack = ["msgpack>=1"]
yaml = ["pyyaml"]
T
printf 'def make():\n    return 1\n' >"$F/pyrepo/widgetkit/__init__.py"
printf '[metadata]\nname = gadgets\n\n[options.extras_require]\nfast =\n    ujson\n' >"$F/pyrepo/sub/setup.cfg"
printf 'def gadget():\n    return 2\n' >"$F/pyrepo/sub/gadgets.py"

# Python entry points: the repo dir and its package are both hostlib; an example plugin package under tests/
mkdir -p "$F/hostlib/hostlib" "$F/hostlib/tests/plugin" "$F/hostlib/contrib"
cat >"$F/hostlib/pyproject.toml" <<'T'
[project]
name = "hostlib"

[project.scripts]
hostctl = "hostlib.cli:main"
T
printf 'def main():\n    return 0\n' >"$F/hostlib/hostlib/cli.py"
cat >"$F/hostlib/tests/plugin/pyproject.toml" <<'T'
[project]
name = "example_plugin"

[project.entry-points.hostlib]
my_plugin = "example_plugin:plugin"
T
printf 'plugin = object()\n' >"$F/hostlib/tests/plugin/example_plugin.py"
printf '[metadata]\nname = fancy\n\n[options.entry_points]\nhostlib.ext =\n    fancy = fancy.mod:Fancy\n' >"$F/hostlib/contrib/setup.cfg"
printf 'class Fancy:\n    pass\n' >"$F/hostlib/contrib/mod.py"

# Go
mkdir -p "$F/gorepo"
cat >"$F/gorepo/go.mod" <<'G'
module example.com/acme/gizmo/v2

go 1.22

require (
	github.com/nats-io/nats.go v1.31.0
	golang.org/x/sync v0.5.0 // indirect
)
G
printf 'package main\n\nfunc main() {}\n' >"$F/gorepo/main.go"

# CMake
mkdir -p "$F/cmrepo/src"
cat >"$F/cmrepo/CMakeLists.txt" <<'C'
cmake_minimum_required(VERSION 3.20)
project(cmdemo C)
add_executable(meterd src/main.c)
ADD_LIBRARY(meterlib STATIC src/lib.c)
add_library(${PROJECT_NAME}_extra src/lib.c)
C
printf 'int main(void) { return 0; }\n' >"$F/cmrepo/src/main.c"
printf 'int lib(void) { return 1; }\n' >"$F/cmrepo/src/lib.c"

# Noise shapes (review R1): a common word of a task matches a third-party dependency, a feature or a bin with a generic name, in a
# manifest that is not about what the task asks. `shop`: a crate feature `handler`, a fuzz bin `path`, an npm dependency `http-server`,
# a benchmarks/ package depending on `koa-router`, and a real package depending on `find-my-way`.
mkdir -p "$F/shop/crates/shop-extra/src" "$F/shop/fuzz" "$F/shop/benchmarks/routers" "$F/shop/packages/web"
printf '[workspace]\nmembers = ["crates/shop-extra"]\n' >"$F/shop/Cargo.toml"
printf '[package]\nname = "shop-extra"\n\n[features]\nhandler = ["dep:shop"]\nmacros = []\n' >"$F/shop/crates/shop-extra/Cargo.toml"
printf 'pub fn extra() -> u32 { 1 }\n' >"$F/shop/crates/shop-extra/src/lib.rs"
printf '[package]\nname = "shop-fuzz"\n\n[[bin]]\nname = "path"\npath = "fuzz_targets/path.rs"\n' >"$F/shop/fuzz/Cargo.toml"
printf '{\n  "name": "shop-test-page",\n  "devDependencies": {\n    "http-server": "14.0.0"\n  }\n}\n' >"$F/shop/packages/web/package.json"
printf 'export const page = 1;\n' >"$F/shop/packages/web/index.js"
printf '{\n  "name": "bench-routers",\n  "dependencies": {\n    "koa-router": "12.0.0"\n  }\n}\n' >"$F/shop/benchmarks/routers/package.json"
mkdir -p "$F/shop/packages/router"
printf '{\n  "name": "shop-router",\n  "dependencies": {\n    "find-my-way": "8.0.0"\n  }\n}\n' >"$F/shop/packages/router/package.json"
printf 'export const route = 1;\n' >"$F/shop/packages/router/index.js"

# Parser shapes (review F3): a Poetry multi-line constraint array, Poetry groups and the interpreter key; a Cargo feature array with a
# trailing comment that holds `=`; CMake bracket comments, IMPORTED / ALIAS targets and a call that spans lines.
mkdir -p "$F/poet/poet" "$F/cg/src" "$F/cmk/src"
cat >"$F/poet/pyproject.toml" <<'T'
[tool.poetry]
name = "poetdemo"

[tool.poetry.dependencies]
python = "^3.9"
numpy = [
    {version = "^1.24", python = ">=3.9"},
    {version = "^1.21", python = "<3.9"},
]
requests = "^2"

[tool.poetry.group.dev.dependencies]
pytest-cov = "^4"
T
printf 'def run():\n    return 1\n' >"$F/poet/poet/__init__.py"
cat >"$F/cg/Cargo.toml" <<'T'
[package]
name = "cgdemo"

[features]
full = [
    "dep:serde",  # level = high
    "dep:rand",   # see docs = none
]
std = []
extra = []
T
printf '//! Name | Description\n//! `full` | everything\n//! `std` | the standard library\n//! `extra` | more\npub fn run() -> u32 { 1 }\n' >"$F/cg/src/lib.rs"
cat >"$F/cmk/CMakeLists.txt" <<'C'
cmake_minimum_required(VERSION 3.20)
project(cmkdemo C)
#[[ old
add_executable(ghostexe old.c)
]]
#[==[ add_executable(ghostlevel old.c) ]==]
add_library(zlibstatic STATIC IMPORTED)
add_library(aliaslib ALIAS meterlib)
add_library(
  turbine STATIC
  src/lib.c)
add_executable(realexe src/main.c)
C
printf 'int main(void) { return 0; }\n' >"$F/cmk/src/main.c"
printf 'int lib(void) { return 1; }\n' >"$F/cmk/src/lib.c"

# Rank: the crate that DEFINES a named thing comes before the crates that only depend on it, even with more anchors of their own
mkdir -p "$F/ws/crates/editor/src" "$F/ws/crates/ui_a/src" "$F/ws/crates/ui_b/src"
printf '[workspace]\nmembers = ["crates/*"]\n' >"$F/ws/Cargo.toml"
printf '[package]\nname = "editor"\n' >"$F/ws/crates/editor/Cargo.toml"
for c in ui_a ui_b; do
    printf '[package]\nname = "%s"\n\n[dependencies]\neditor.workspace = true\n\n[dev-dependencies]\neditor = { workspace = true, features = ["test"] }\n' "$c" >"$F/ws/crates/$c/Cargo.toml"
    printf 'pub fn %s() -> u32 { 1 }\n' "$c" >"$F/ws/crates/$c/src/lib.rs"
done
printf 'pub fn edit() -> u32 { 1 }\n' >"$F/ws/crates/editor/src/lib.rs"

# feature_touch line: the file's first line that defines or documents the anchored feature, not a #[cfg(feature = ..)] use of another
mkdir -p "$F/cfgf/src"
printf '[package]\nname = "cfgf"\n\n[features]\njson = []\nmultipart = []\nform = []\ntokio = []\n' >"$F/cfgf/Cargo.toml"
printf '#[cfg(feature = "form")]\nmod form;\n#[cfg(feature = "json")]\nmod json;\n//! `multipart` | multipart forms\n//! `json` | JSON\n//! `form` | forms\n//! `tokio` | rt\npub fn r() {}\n' >"$F/cfgf/src/lib.rs"

# CodeRabbit round fixtures (cr1-cr7)
mkdir -p "$F/jesc/src" "$F/cmeta/src" "$F/cmk2/src" "$F/big/sub" "$F/lnk/mods" "$F/lnk/sub" "$F/xtra/sub" "$TMP/outside"
printf '{\n  "name": "pub\\u006cish",\n  "version": "1.0.0"\n}\n' >"$F/jesc/package.json"
printf 'export const p = 1;\n' >"$F/jesc/src/index.js"
cat >"$F/cmeta/Cargo.toml" <<'T'
[package]
name = "cmetademo"

[package.metadata.dependencies]
serde = "1"

[package.metadata.dependencies.metaonly]
version = "1"

[target.'cfg(unix)'.dependencies]
libc = "0.2"

[workspace.dependencies]
anyhow = "1"
T
printf 'pub fn m() -> u32 { 1 }\n' >"$F/cmeta/src/lib.rs"
{ printf 'cmake_minimum_required(VERSION 3.20)\nadd_library(\n  longlib STATIC\n'
  for i in $( seq 1 24 ); do printf '  src/f%s.c\n' "$i"; done
  printf ')\nadd_library(#[[note]] inlinelib STATIC src/lib.c)\nadd_executable( #[[ spans\n  two lines ]] spanexe src/main.c)\nadd_executable(hashexe "src/a#b.c")\n'; } >"$F/cmk2/CMakeLists.txt"
printf 'int main(void) { return 0; }\n' >"$F/cmk2/src/main.c"
printf '[metadata]\nname = bigdemo\n' >"$F/big/setup.cfg"
printf 'x = 1\n' >"$F/big/sub/x.py"
python3 -c 'import sys; open( sys.argv[1], "w" ).write( "module example.com/huge\n" + "// pad\n" * ( 4 * 1024 * 1024 // 7 + 2 ) )' "$F/big/sub/go.mod"
printf 'module example.com/innermod\n\ngo 1.22\n' >"$F/lnk/mods/inner.mod"
ln -s mods/inner.mod "$F/lnk/go.mod"
printf 'module example.com/secretmod\n\ngo 1.22\n' >"$TMP/outside/go.mod"
ln -s "$TMP/outside/go.mod" "$F/lnk/sub/go.mod"
printf 'package main\n\nfunc main() {}\n' >"$F/lnk/main.go"
printf 'package sub\n' >"$F/lnk/sub/x.go"
printf '[metadata]\nname = xtrademo\n\n[options.extras_require]\nalpha = a\nbeta = b\ngamma = c\n' >"$F/xtra/sub/setup.cfg"
printf 'EXTRAS = ["alpha", "beta", "gamma"]\n' >"$F/xtra/sub/use.py"
printf 'x = 1\n' >"$F/xtra/sub/other.py"

run(){ local fx="$1"; shift; ( cd "$F/$fx" || exit 1; "$BIN" "$F/$fx" --no-cache "$@" 2>/dev/null </dev/null ); }
block(){ grep -o '<manifest_rows .*</manifest_rows>' "$1" | head -1; }
# AF1 (2026-11-18): LITERAL is the last ROW element before </ctx>; the answer-first DOCUMENT legend (comments only) may sit between them
lastrow(){ python3 -c 'import re,sys; s=open(sys.argv[2],encoding="utf8").read(); sys.exit(0 if re.search(re.escape(sys.argv[1])+r"(?:<!--(?:(?!-->).)*-->)*</ctx>$", s, re.S) else 1)' "$1" "$2"; }
# has ARM FIXTURE TASK PATTERN... — the block fires and holds every (python regex) pattern, in order
has(){
    local arm="$1" fx="$2" task="$3"; shift 3
    if ! run "$fx" "--for=$task" >"$TMP/o.xml"; then no "($arm) $fx: ripwire failed on: $task"; return; fi
    cp "$TMP/o.xml" "$TMP/$arm.xml"
    if python3 - "$TMP/o.xml" "$@" <<'PY'
import re, sys
s = open( sys.argv[1], encoding="utf8" ).read()
m = re.search( r'<manifest_rows .*</manifest_rows>', s )
if not m: sys.exit( "no block" )
b, at = m.group( 0 ), 0
for pat in sys.argv[2:]:
    f = re.compile( pat ).search( b, at )
    if not f: sys.exit( "missing %r after byte %d" % ( pat, at ) )
    at = f.end()
PY
    then ok "($arm) $fx: $task"; else no "($arm) $fx: $task -> $( block "$TMP/o.xml" | head -c 400 )"; fi
}
# lacks ARM FIXTURE TASK PATTERN — the block holds no match of the pattern ('' : no block at all)
lacks(){
    local arm="$1" fx="$2" task="$3" pat="$4"
    if ! run "$fx" "--for=$task" >"$TMP/o.xml" || [ ! -s "$TMP/o.xml" ] || ! grep -q '</ctx>$' "$TMP/o.xml"; then no "($arm) $fx: ripwire failed or printed no answer on: $task"; return; fi
    local b; b="$( block "$TMP/o.xml" )"
    if [ -z "$pat" ]; then
        if [ -z "$b" ] && ! grep -q 'manifest_rows' "$TMP/o.xml"; then ok "($arm) $fx: silent on: $task"; else no "($arm) $fx: fired on: $task -> $( printf '%s' "$b" | head -c 300 )"; fi
    elif [ -n "$b" ] && ! printf '%s' "$b" | grep -qE -- "$pat"; then ok "($arm) $fx: $task: no $pat"
    else no "($arm) $fx: $task: $pat present or no block -> $( printf '%s' "$b" | head -c 300 )"; fi
}

# ── readers ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────
has n1 acme "add a new broker transport like NATS or MQTT to brokers" \
    '<mf p="packages/brokers/package.json" matched="[^"]*nats[^"]*mqtt' '<r l="2" kind="package">&quot;name&quot;: &quot;@acme/brokers&quot;,</r>' \
    'kind="peer-dep">&quot;mqtt&quot;: &quot;\*&quot;</r>' '<mf p="package.json" matched="nats mqtt"' 'kind="dev-dep">&quot;mqtt&quot;'
lacks n2 acme "make lint pass on the app" ''
has n2 acme "run the lint npm script on the app" '<mf p="package.json"' '<r l="5" kind="script">&quot;lint&quot;: &quot;eslint .&quot;</r>'
lacks n3 acme "change core logging" ''
lacks n4 acme "speed up acme startup" ''
lacks n4 acme "rename the acme package" ''
has n4 acme "rename the acme package and its mqtt dependency" '<mf p="package.json" matched="acme mqtt"' 'kind="dev-dep">&quot;mqtt&quot;'
lacks n5 acme "connect the brokers package faster" 'kind="main"'
has n5 acme "the main entry of brokers" '<mf p="packages/brokers/package.json"' 'kind="main">&quot;main&quot;'
has c1 ferris "add a new extractor behind its own cargo feature like multipart" \
    '<mf p="ferris/Cargo.toml" matched="multipart"' '<r l="14" kind="feature">multipart = \[&quot;dep:multer&quot;\]</r>' \
    '<feature_touch n="4"><touch_list total="1"><touch p="ferris/src/lib.rs:2" share="4/4">'
lacks c1 ferris "add a new extractor behind its own cargo feature like multipart" 'other\.rs'
has c2 ferris "upgrade the tokio dependency" '<r l="23" kind="dep">\[dependencies\.tokio\]</r>'
has c3 ferris "ship the ferris-cli binary" '<r l="6" kind="bin">name = &quot;ferris-cli&quot;</r>'
lacks c4 ferris "speed up ferris routing" ''
lacks c4 ferris "rename the ferris crate" ''
has p1 pyrepo "the msgpack extra of the widgetkit package" '<mf p="pyproject.toml" matched="msgpack widgetkit"' \
    '<r l="2" kind="package">name = &quot;widgetkit&quot;</r>' '<r l="8" kind="extra">msgpack = '
lacks p1 pyrepo "rename notakey" ''
has s1 pyrepo "the gadgets package" '<mf p="sub/setup.cfg" matched="gadgets"' '<r l="2" kind="package">name = gadgets</r>'
has g1 gorepo "the gizmo module" '<mf p="go.mod"' '<r l="1" kind="module">module example.com/acme/gizmo/v2</r>'
has g1 gorepo "replace the nats.go dependency" '<r l="6" kind="dep">github.com/nats-io/nats.go v1.31.0</r>'
lacks g1 gorepo "use errgroup from sync" ''
has k1 cmrepo "start the meterd executable" '<mf p="CMakeLists.txt"' '<r l="3" kind="executable">add_executable\(meterd src/main.c\)</r>'
has k1 cmrepo "link the meterlib library statically" '<r l="4" kind="library">ADD_LIBRARY\(meterlib STATIC src/lib.c\)</r>'
lacks k1 cmrepo "the extra library" ''

has e1 hostlib "write and register a hostlib plugin that observes calls" '<mf p="tests/plugin/pyproject.toml" matched="hostlib plugin"' \
    '<r l="5" kind="entry-point" group="hostlib">my_plugin = &quot;example_plugin:plugin&quot;</r>'
lacks e2 hostlib "make hostlib calls faster" ''
has e3 hostlib "ship a hostlib extension" '<mf p="contrib/setup.cfg"' '<r l="6" kind="entry-point" group="hostlib.ext">fancy = fancy.mod:Fancy</r>'
has e4 hostlib "rename the hostctl command" '<mf p="pyproject.toml" matched="hostctl"' '<r l="5" kind="bin">hostctl = &quot;hostlib.cli:main&quot;</r>'

# ── noise: a common task word is not a request for a same-named dependency, feature or bin ───────────────────────────────────
lacks r1a shop "what enables debug_handler" ''
has r1a shop "add the handler feature" '<mf p="crates/shop-extra/Cargo.toml"' 'kind="feature">handler = '
lacks r1b shop "find the path from parse to render" ''
has r1b shop "build the path binary" '<mf p="fuzz/Cargo.toml"' 'kind="bin">name = &quot;path&quot;'
lacks r1c shop "serve it with python -m http.server" ''
has r1c shop "upgrade the http-server dependency" '<mf p="packages/web/package.json"' 'kind="dev-dep">&quot;http-server&quot;'
lacks r1d shop "upgrade the koa-router dependency" ''
has r1d shop "upgrade the find-my-way dependency" '<mf p="packages/router/package.json"' 'kind="dep">&quot;find-my-way&quot;'
lacks r1e shop "which find-my-way routes are slow" ''
has r1e shop "add a new route matcher like find-my-way" '<mf p="packages/router/package.json"'

# ── feature_touch line ───────────────────────────────────────────────────────────────────────────────────────────────────────
has f4a cfgf "add a new cargo feature like multipart" '<touch p="src/lib.rs:5" share="4/4">//! `multipart` \| multipart forms</touch>'
lacks f4a cfgf "add a new cargo feature like multipart" 'cfg\(feature'

# ── rank ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────────
has f2a ws "add a new action to the editor package" '<manifest_rows files="3"><mf p="crates/editor/Cargo.toml"' '<mf p="crates/ui_a/Cargo.toml"' '<mf p="crates/ui_b/Cargo.toml"'

# ── parser shapes ────────────────────────────────────────────────────────────────────────────────────────────────────────────
lacks f3a poet "the version dependency" ''
has f3a poet "the numpy dependency" '<r l="6" kind="dep">numpy = \['
has f3a poet "the requests dependency" '<r l="10" kind="dep">requests = '
lacks f3g poet "the python dependency" ''
has f3g poet "the pytest-cov dependency" '<r l="13" kind="dep">pytest-cov = '
has f3b cg "add a new cargo feature like std" '<feature_touch n="3"><touch_list total="1"><touch p="src/lib.rs:2" share="[0-9]/3">'
lacks f3b cg "the level feature" ''
has f3c cmk "the realexe executable" '<mf p="CMakeLists.txt"' '<r l="12" kind="executable">add_executable\(realexe src/main.c\)</r>'
lacks f3c cmk "the ghostexe executable" ''
lacks f3c cmk "the ghostlevel executable" ''
lacks f3d cmk "the zlibstatic library" ''
lacks f3d cmk "the aliaslib library" ''
has f3e cmk "the turbine library" '<r l="10" kind="library">turbine STATIC</r>'

# ── CodeRabbit round (cr1-cr7) ───────────────────────────────────────────────────────────────────────────────────────────────
has cr1 jesc "rename the publish package" '<mf p="package.json" matched="publish"' '<r l="2" kind="package">&quot;name&quot;: &quot;pub\\u006cish&quot;,</r>'
lacks cr2 cmeta "upgrade the serde dependency" ''
lacks cr2 cmeta "upgrade the metaonly dependency" ''
has cr2 cmeta "upgrade the libc dependency" '<r l="11" kind="dep">libc = '
has cr2 cmeta "upgrade the anyhow dependency" '<r l="14" kind="dep">anyhow = '
has cr3 cmk2 "the longlib library" '<r l="3" kind="library">longlib STATIC</r>'
has cr4 cmk2 "the inlinelib library" '<r l="29" kind="library">add_library\(#\[\[note\]\] inlinelib STATIC src/lib.c\)</r>'
has cr4 cmk2 "the spanexe executable" '<r l="31" kind="executable">two lines \]\] spanexe src/main.c\)</r>'
has cr4 cmk2 "the hashexe executable" '<r l="32" kind="executable">add_executable\(hashexe '
has cr5 big "rename the bigdemo package" '<manifest_rows files="1" floor="1" unread="1">' '<r l="2" kind="package">name = bigdemo</r>'
lacks cr5 big "the huge module" ''
has cr6 lnk "the innermod module" '<manifest_rows files="1" floor="1" unread="1">' '<r l="1" kind="module">module example.com/innermod</r>'
lacks cr6 lnk "the secretmod module" ''
has cr7 xtra "add a new extra like beta" '<mf p="sub/setup.cfg"' '<feature_touch n="3"><touch_list total="1"><touch p="sub/use.py:1" n="EXTRAS" share="3/3">'

# (fx1) a file name the task spells (`book.toml`) names a format, not the `toml` dependency (mdbook-02); the bare word still fires
mkdir -p "$F/bk/src"
printf '[package]\nname = "bk"\n\n[dependencies]\ntoml = "0.8"\nserde = "1"\n' >"$F/bk/Cargo.toml"
printf 'pub fn render() -> u32 { 1 }\n' >"$F/bk/src/lib.rs"
lacks fx1 bk "add a new renderer; renderers are selected from book.toml" ''
has fx1 bk "add a new dependency like toml" '<mf p="Cargo.toml" matched="toml"' '<r l="5" kind="dep">toml = &quot;0.8&quot;</r>'

# ── caps, dialects, placement ────────────────────────────────────────────────────────────────────────────────────────────────
has cap1 acme "use the kafkajs dependency in a plugin" '<manifest_rows files="5" shown="3" capped="1">'
has cap2 acme "add the kafkajs, nats and mqtt dependencies to brokers" '<mf p="packages/brokers/package.json" matched="[^"]*" rows="4" shown="3" capped="1">'
run acme "--for=add a new broker transport like NATS or MQTT to brokers" --json >"$TMP/j1.json" || no "(j1) the run exited $?"
if [ -s "$TMP/j1.json" ] && ! grep -q 'manifest_rows' "$TMP/j1.json"; then ok "(j1) --json carries no block"; else no "(j1) --json"; fi
# TOKEN-BUDGET-MONOTONE (main 2026-11-14): a budget holds the block only when the answer plus the block does not fit it; 100 forces the hold
run acme "--for=add a new broker transport like NATS or MQTT to brokers" --token-budget=100 >"$TMP/b1.xml" || no "(b1) the run exited $?"
if lastrow '<manifest_rows files="2" held="budget"/>' "$TMP/b1.xml" && ! grep -q '<r l=' "$TMP/b1.xml"; then ok "(b1) a token budget holds the block"
else no "(b1) budget: $( grep -o '<manifest_rows.*' "$TMP/b1.xml" | head -c 300 )"; fi
# (b2) a budget the answer and the block fit whole: the block comes back byte for byte
run acme "--for=add a new broker transport like NATS or MQTT to brokers" >"$TMP/b2u.xml" || no "(b2) the run exited $?"
run acme "--for=add a new broker transport like NATS or MQTT to brokers" --token-budget=4000 >"$TMP/b2.xml" || no "(b2) the run exited $?"
if [ -n "$( block "$TMP/b2u.xml" )" ] && [ "$( block "$TMP/b2.xml" )" = "$( block "$TMP/b2u.xml" )" ]; then ok "(b2) a budget that fits the block prints it whole"
else no "(b2) budget 4000: $( grep -o '<manifest_rows.*' "$TMP/b2.xml" | head -c 300 )"; fi
# (b3) the fit prices <manifest_rows> (forbudgetfit.h kForHeldBlocks): at 1400 the answer alone fits but not with the block, so the
# re-render holds it; unpriced, the whole answer printed over the budget (red on the merge before manifest_rows joined the list)
run acme "--for=add a new broker transport like NATS or MQTT to brokers" --token-budget=1400 >"$TMP/b3.xml" || no "(b3) the run exited $?"
if lastrow '<manifest_rows files="2" held="budget"/>' "$TMP/b3.xml" && ! grep -q '<r l=' "$TMP/b3.xml"; then ok "(b3) the fit prices the block: held at 1400"
else no "(b3) budget 1400: $( grep -o '<manifest_rows.*' "$TMP/b3.xml" | head -c 300 )"; fi
# (b4) CodeRabbit 4609415543: the held price carries the block's own legend (softbudget.py whole_price, the gate's twin of
# heldBlocksPrice). Red before: heldLegendAt read only `<!-- manifest_rows`, so a budget one token under the whole price
# still printed the whole answer, the legend over the budget.
W="$( python3 -c 'import sys; sys.path.insert( 0, sys.argv[1] ); import softbudget; print( softbudget.whole_price( sys.argv[2] ) )' "$ROOT/test/lib" "$TMP/b2u.xml" )"
case "$W" in ''|*[!0-9]*) no "(b4) no whole price from the unbudgeted answer (got '$W')"; W=1 ;; esac
run acme "--for=add a new broker transport like NATS or MQTT to brokers" --token-budget="$W" >"$TMP/b4w.xml" || no "(b4) the run exited $?"
run acme "--for=add a new broker transport like NATS or MQTT to brokers" --token-budget="$(( W - 1 ))" >"$TMP/b4.xml" || no "(b4) the run exited $?"
if cmp -s "$TMP/b4w.xml" "$TMP/b2u.xml" && lastrow '<manifest_rows files="2" held="budget"/>' "$TMP/b4.xml" && ! grep -q '<r l=' "$TMP/b4.xml"; then
    ok "(b4) the fit prices the legend: whole at $W, held at $(( W - 1 ))"
else no "(b4) whole price $W: at W $( cmp -s "$TMP/b4w.xml" "$TMP/b2u.xml" && echo whole || echo changed ), at W-1 $( grep -o '<manifest_rows[^>]*>' "$TMP/b4.xml" | head -1 )"; fi
# (rd1)/(rd2) CodeRabbit 4609415549: a defining line is source text, redacted like every served body (redact.h). The release line
# is 147 bytes raw; its second token starts at byte 105: cut first, only `ghp_` and 11 bytes of it print, too short for the GitHub
# rule, and leak. Redacted first, the first token's marker frees 34 bytes and both markers fit under the 120-byte cut.
mkdir -p "$F/vault/tools"
TOK1="ghp_$( printf 'A%.0s' $( seq 1 30 ) )"; TOKL="ghp_$( printf 'C%.0s' $( seq 1 60 ) )"; TOK2="ghp_$( printf 'B%.0s' $( seq 1 30 ) )"
printf '{\n  "name": "@vault/tools",\n  "scripts": {\n    "deploy": "GITHUB_TOKEN=%s node deploy.js",\n    "release": "node release.js --a %s --b %s --tail"\n  }\n}\n' "$TOK1" "$TOKL" "$TOK2" >"$F/vault/tools/package.json"
printf 'export function deploy() { return 1; }\n' >"$F/vault/tools/deploy.js"
( cd "$F/vault" || exit 1; "$BIN" "$F/vault" --no-cache "--for=fix the deploy and release npm scripts" 2>"$TMP/rd1.err" </dev/null ) >"$TMP/rd1.xml" || no "(rd1) the run exited $?"
run vault "--for=fix the deploy and release npm scripts" --no-redact >"$TMP/rd2.xml" || no "(rd2) the run exited $?"
RDN="$( grep -o '\[REDACTED:' "$TMP/rd1.xml" | wc -l | tr -d ' ' )"   # every marker the answer prints (other blocks show the lines too)
if [ "$( block "$TMP/rd1.xml" | grep -o '\[REDACTED:' | wc -l | tr -d ' ' )" = 3 ] && ! grep -q 'AAAAAAAAAA\|BBBBBBB\|CCCCCCCCCC' "$TMP/rd1.xml" \
   && grep -q "redacted $RDN secrets" "$TMP/rd1.err"; then ok "(rd1) the three tokens redacted in the defining lines (one past the raw cut); stderr counts all $RDN markers"
else no "(rd1) redaction: $( block "$TMP/rd1.xml" | head -c 600 ) | stderr: $( grep -o 'redacted[^(]*' "$TMP/rd1.err" )"; fi
if block "$TMP/rd2.xml" | grep -q "$TOK1" && ! grep -q 'REDACTED' "$TMP/rd2.xml"; then ok "(rd2) --no-redact prints the defining line raw"
else no "(rd2) --no-redact: $( block "$TMP/rd2.xml" | head -c 400 )"; fi
run ferris "--for=add a new extractor behind its own cargo feature like multipart" >"$TMP/a1.xml" || no "(a1) the run exited $?"
printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"for","arguments":{"path":"%s","task":"add a new extractor behind its own cargo feature like multipart"}}}\n' "$F/ferris" \
  | ( cd "$F/ferris" || exit 1; "$BIN" --mcp 2>/dev/null ) >"$TMP/x1.jsonl" || no "(x1) the MCP run exited $?"
python3 -c '
import json, sys
for line in sys.stdin:
    d = json.loads( line )
    if d.get( "id" ) == 1:
        print( d["result"]["content"][0]["text"], end="" )
' <"$TMP/x1.jsonl" >"$TMP/x1.xml"
if [ -n "$( block "$TMP/a1.xml" )" ] && [ "$( block "$TMP/x1.xml" )" = "$( block "$TMP/a1.xml" )" ]; then ok "(x1) MCP for: the same element bytes"
else no "(x1) MCP: $( block "$TMP/x1.xml" | head -c 300 )"; fi
# (x2)/(x3) CodeRabbit 4609415554: MCP holds the block from the fit (the answer plus the block against budget_tokens), as the CLI's
# b2 / b1. Red before: any budget_tokens printed the empty held="budget" element.
mcpfor(){   # mcpfor OUT FIXTURE TASK BUDGET (pipefail: a failed MCP run fails the arm)
    set -o pipefail
    printf '{"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"for","arguments":{"path":"%s","task":"%s","budget_tokens":%s}}}\n' "$F/$2" "$3" "$4" \
      | ( cd "$F/$2" || exit 1; "$BIN" --mcp 2>/dev/null ) \
      | python3 -c '
import json, sys
for line in sys.stdin:
    d = json.loads( line )
    if d.get( "id" ) == 1:
        print( d["result"]["content"][0]["text"], end="" )
' >"$1"
    local rc=$?; set +o pipefail; return $rc
}
mcpfor "$TMP/x2.xml" acme "add a new broker transport like NATS or MQTT to brokers" 4000 || no "(x2) the MCP run failed"
if [ -n "$( block "$TMP/b2u.xml" )" ] && [ "$( block "$TMP/x2.xml" )" = "$( block "$TMP/b2u.xml" )" ]; then ok "(x2) MCP budget_tokens=4000: the block fits and prints whole, the CLI's bytes"
else no "(x2) MCP budget 4000: $( grep -o '<manifest_rows[^>]*>' "$TMP/x2.xml" | head -1 )"; fi
mcpfor "$TMP/x3.xml" acme "add a new broker transport like NATS or MQTT to brokers" 100 || no "(x3) the MCP run failed"
if grep -q '<manifest_rows files="2" held="budget"/>' "$TMP/x3.xml" && ! grep -q '<r l=' "$TMP/x3.xml"; then ok "(x3) MCP budget_tokens=100 holds the block"
else no "(x3) MCP budget 100: $( grep -o '<manifest_rows[^>]*>' "$TMP/x3.xml" | head -1 )"; fi
run ferris "--for=add a new extractor behind its own cargo feature like multipart" --legend=full >"$TMP/l1.xml" || no "(l1) the run exited $?"
if python3 - "$TMP/a1.xml" "$TMP/l1.xml" <<'PY'
import re, sys
def legend( path ):
    s = open( path, encoding="utf8" ).read()
    i = s.index( "<!-- ripwire for manifest_rows:" )
    return s[ i: s.index( "-->", i ) ], s[ s.index( "-->", i ): ]
a, ra = legend( sys.argv[1] ); b, rb = legend( sys.argv[2] )
if not len( a ) < len( b ): sys.exit( "compact legend %d B is not shorter than full %d B" % ( len( a ), len( b ) ) )
# AF1 (2026-11-18): the default answer is answer-first, so its DOCUMENT legend trails the block (the full posture is legend-first): the
# rows compared are the element itself, open tag to close, in each answer
el = lambda r: ( re.search( r'<manifest_rows [^>]*/>|<manifest_rows .*?</manifest_rows>', r, re.S ) or re.search( r'', '' ) ).group( 0 )
if el( ra ) != el( rb ): sys.exit( "the block rows differ between legends" )
PY
then ok "(l1) default legend is shorter than --legend=full; the block rows are the same"; else no "(l1) legend posture"; fi
for f in a1 l1 b1 n1 cap1 cap2 g1 k1 s1 e1 e3 cr5 cr6 cr7; do
    if python3 - "$TMP/$f.xml" <<'PY'
import re, sys, xml.dom.minidom as M
s = open( sys.argv[1], encoding="utf8" ).read()
M.parseString( s )
i = s.index( "<!-- ripwire for manifest_rows:" )
legend = s[ i: s.index( "-->", i ) ]
if "--" in legend[ 4: ]: sys.exit( "double hyphen in the legend" )
# AF1 (2026-11-18): answer-first — the block is the last ROW element; only the trailing DOCUMENT legend (comments) may follow it
m = re.search( r'(<manifest_rows .*?(?:/>|</manifest_rows>))(?:<!--(?:(?!-->).)*-->)*</ctx>$', s, re.S )
if not m: sys.exit( "the block does not close right before </ctx>" )
for tag, attrs in re.findall( r'<(manifest_rows|mf|r|feature_touch|touch_list|touch) ([^>]*?)/?>', m.group( 1 ) ):
    for a in re.findall( r'(\w+)="', attrs ):
        if not re.search( r'(?<![\w])' + a + r'=', legend ): sys.exit( "attribute %s= on <%s> is not in the legend" % ( a, tag ) )
PY
    then ok "(a1) $f: well formed, the block closes before </ctx>, its legend defines every attribute"; else no "(a1) $f: legend / placement"; fi
done
[ "$fail" = 0 ] && echo "formanifestcheck: PASS" || echo "formanifestcheck: FAIL"
[ "$fail" = 0 ]
