#!/usr/bin/env bash
# qddepdeltacheck.sh — gate for DEP-DELTA (src/qddepdelta.h): --quality-delta states a change's dependency additions, removals,
# downgrades and loosenings as <deps> facts, one <dep> per change, never a row and never gating.
#
#   (P)  per manifest type (package.json, Cargo.toml, pyproject.toml PEP 621 + Poetry, requirements.txt, go.mod, CMakeLists.txt):
#        the planted add / remove / downgrade / loosen each prints exactly one <dep> with its p= line; the expected set is the WHOLE
#        set (an extra row fails too); zero rows FAILS;
#   (U)  an upgrade, a tightening, an unchanged dependency, a reorder, an in-tree (path, npm workspace: / file:) dependency, a go
#        `// indirect` toggle and a go module replaced by a local directory print nothing;
#   (I)  the pointer: an add another manifest already declares carries declared_in=, an add naming this tree's own package in_tree=;
#   (E)  exit code and regressions= / gating= are what they are without the section (a manifest-only change exits 0);
#   (J)  --json carries the same facts ("deps"); (M) the MCP quality_delta answer carries them too;
#   (R)  the range form A..B over the committed change prints the same <dep> rows;
#   (T)  an untracked new manifest is read (its deps are adds); an unstaged move of a manifest prints nothing;
#   (C)  the cut: past 20 facts the first 20 print in path and line order, n= counts all, more= the rest;
#   (L)  the compact reading (default) and the full sentence (--legend=full) ride only with the section;
#   (N)  a change that touches no manifest prints no <deps> and no deps legend, and (with BASE_BIN) is byte-identical to the base
#        binary; its positive twin is a regression row the same run must print;
#   (X)  well-formed XML (xmllint; SKIP when missing).
#   (O)  an oversized manifest blob (16x the 4 MB size ceiling) deleted in the change: the touch is disclosed (unread=) and the
#        run's peak memory footprint (macOS; SKIP elsewhere) stays within a quarter of the blob of a twin tree that deletes a
#        small manifest (the batch drains the payload, never holds it); the twin must print its removal and both peaks must be
#        measured, or the arm FAILS.
#
# Usage:  bash test/qddepdeltacheck.sh          (BIN=build/ripwire; BASE_BIN=<a binary without DEP-DELTA> adds the byte-identity arm)
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # the fixture is a git repo: no inherited GIT_DIR / GIT_* may leak into it
BIN="${RIPWIRE_BIN:-$ROOT/build/ripwire}"
case "$BIN" in /*) ;; *) BIN="$PWD/$BIN" ;; esac
BASE_BIN="${BASE_BIN:-}"
WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "qddepdeltacheck: BIN=$BIN"
[ -x "$BIN" ] || { echo "  FAIL  no binary at $BIN"; exit 1; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qddepdeltacheck   # a binary that cannot run fails every arm: stop before them
g(){ git -C "$1" -c user.email=t@t -c user.name=t "${@:2}"; }

# ── the fixture: every manifest type at its base, then the change ────────────────────────────────────────────────────────────
FX="$WORK/fx"; mkdir -p "$FX/src" "$FX/web" "$FX/crates/core" "$FX/py" "$FX/gomod" "$FX/native" "$FX/other"
cat > "$FX/src/a.py" <<'EOF'
def f(x):
    return x
EOF
cat > "$FX/web/package.json" <<'EOF'
{
  "name": "web",
  "dependencies": {
    "react": "^18.2.0",
    "left-pad": "^1.3.0",
    "lodash": "4.17.21",
    "chalk": "^4.1.0",
    "moment": "^2.29.0",
    "local-ui": "workspace:*"
  },
  "devDependencies": {
    "jest": "^29.0.0",
    "eslint": "^8.0.0"
  }
}
EOF
cat > "$FX/other/package.json" <<'EOF'
{
  "name": "other",
  "dependencies": {
    "axios": "^1.6.0"
  }
}
EOF
cat > "$FX/crates/core/Cargo.toml" <<'EOF'
[package]
name = "fx-core"
version = "0.1.0"

[dependencies]
serde = { version = "1.0", features = ["derive"] }
anyhow = "1.0.80"
rand = "=0.8.5"
regex = "1.10"
helper = { path = "../helper" }
thiserror = "1.0"

[dependencies.tokio]
version = "1.35"
features = ["full"]

[dev-dependencies]
proptest = "1.4"
EOF
cat > "$FX/py/pyproject.toml" <<'EOF'
[build-system]
requires = ["setuptools>=61.0"]

[project]
name = "fx-py"
dependencies = [
    "requests>=2.31.0",
    "numpy>=1.26,<2",
    "click==8.1.7",
    "rich>=13.0",
]

[project.optional-dependencies]
dev = ["pytest>=7.4"]

[tool.poetry.dependencies]
python = "^3.10"
attrs = "^23.1"
EOF
cat > "$FX/py/requirements.txt" <<'EOF'
# pinned
flask==3.0.0
gunicorn>=21.2
pyyaml>=6.0  # config
EOF
cat > "$FX/gomod/go.mod" <<'EOF'
module example.com/fx

go 1.22

replace example.com/fx/lib => ./lib

require (
	github.com/spf13/cobra v1.8.0
	github.com/stretchr/testify v1.9.0
	example.com/fx/lib v0.0.0-00010101000000-000000000000
	golang.org/x/text v0.14.0 // indirect
)
EOF
cat > "$FX/native/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.20)
project(native)
find_package(ZLIB 1.2.11 REQUIRED)
find_package(Threads REQUIRED)
include(FetchContent)
FetchContent_Declare(
  fmt
  GIT_REPOSITORY https://github.com/fmtlib/fmt.git
  GIT_TAG 10.2.1
)
add_executable(native main.cpp)
EOF
g "$FX" init -q && g "$FX" add -A && g "$FX" commit -qm base || { echo "  FAIL  fixture commit"; exit 1; }
BASE_SHA="$( g "$FX" rev-parse HEAD )"

# (N) first, on the clean base + a code-only change: no manifest touched
cat > "$FX/src/a.py" <<'EOF'
def f(x):
    try:
        return x
    except Exception:
        pass
EOF
( cd "$FX" && "$BIN" . --quality-delta > "$WORK/n.out" 2> "$WORK/n.err" ); nrc=$?
if grep -q 'kind="error-masking"' "$WORK/n.out"; then ok "(N) twin: the code-only change prints its regression row (rc=$nrc)"; else no "(N) twin: no error-masking row on the code-only change (rc=$nrc) — the run proves nothing"; fi
if ! grep -q '<quality-delta ' "$WORK/n.out"; then no "(N) the code-only run printed no answer (rc=$nrc)"
elif grep -q '<deps' "$WORK/n.out" || grep -q 'deps lists\|deps n= more=' "$WORK/n.out"; then no "(N) a code-only change printed a <deps> section or its legend"; else ok "(N) a code-only change prints no <deps> and no deps legend"; fi
if [ -n "$BASE_BIN" ]; then
    ( cd "$FX" && "$BASE_BIN" . --quality-delta > "$WORK/nb.out" 2> "$WORK/nb.err" ); nbrc=$?
    if cmp -s "$WORK/n.out" "$WORK/nb.out" && [ "$nrc" = "$nbrc" ] && [ -s "$WORK/n.out" ]; then ok "(N) byte-identical to BASE_BIN ($( wc -c < "$WORK/n.out" ) B, rc=$nrc)"; else no "(N) differs from BASE_BIN (rc $nrc vs $nbrc)"; fi
else
    echo "  SKIP  (N) byte identity: BASE_BIN not set"
fi
g "$FX" checkout -q -- src/a.py

# ── the change ───────────────────────────────────────────────────────────────────────────────────────────────────────────────
cat > "$FX/web/package.json" <<'EOF'
{
  "name": "web",
  "dependencies": {
    "left-pad": "^1.0.0",
    "react": "^18.3.0",
    "lodash": "^4.17.21",
    "chalk": "~4.1.0",
    "axios": "^1.6.0",
    "other": "^1.0.0",
    "local-ui": "workspace:*",
    "local-two": "file:../two"
  },
  "devDependencies": {
    "jest": "^29.0.0",
    "eslint": "^8.0.0"
  }
}
EOF
cat > "$FX/crates/core/Cargo.toml" <<'EOF'
[package]
name = "fx-core"
version = "0.2.0"

[dependencies]
serde = { version = "1.0", features = ["derive", "rc"] }
anyhow = "1.0.70"
rand = "0.8.5"
regex = "1.10"
helper = { path = "../helper" }
thiserror = "1.0"
log = { workspace = true }
multi = { package = "multi-core", version = "2",
          features = ["x"] }

[dependencies.tokio]
version = "1.36"
features = ["full"]

[dev-dependencies]
EOF
cat > "$FX/py/pyproject.toml" <<'EOF'
[build-system]
requires = ["setuptools>=61.0"]

[project]
name = "fx-py"
dependencies = [
    "requests>=2.20.0",
    "numpy>=1.26",
    "click==8.1.7",
    "rich>=13.5",
    "httpx>=0.27",
]

[project.optional-dependencies]
dev = ["pytest>=7.4"]

[tool.poetry.dependencies]
python = "^3.10"
attrs = "*"
EOF
cat > "$FX/py/requirements.txt" <<'EOF'
# pinned
flask==3.0.0
gunicorn>=21.2
EOF
cat > "$FX/gomod/go.mod" <<'EOF'
module example.com/fx

go 1.22

replace example.com/fx/lib => ./lib

require (
	github.com/spf13/cobra v1.7.0
	golang.org/x/text v0.14.0
	example.com/fx/lib v0.0.0-00010101000000-000000000000
	github.com/stretchr/testify v1.9.0 // indirect
)
EOF
cat > "$FX/native/CMakeLists.txt" <<'EOF'
cmake_minimum_required(VERSION 3.20)
project(native)
find_package(ZLIB REQUIRED)
find_package(Threads REQUIRED)
find_package(OpenSSL 3.0 REQUIRED)
include(FetchContent)
FetchContent_Declare(
  fmt
  GIT_REPOSITORY https://github.com/fmtlib/fmt.git
  GIT_TAG 9.1.0
)
add_executable(native main.cpp)
EOF
mkdir -p "$FX/svc"
cat > "$FX/svc/package.json" <<'EOF'
{
  "name": "svc",
  "dependencies": {
    "express": "^4.19.0"
  }
}
EOF

# The expected WHOLE set: change pkg p (sorted as the section sorts: path, line).
cat > "$WORK/want.txt" <<'EOF'
add axios web/package.json:8
add express svc/package.json:4
add httpx py/pyproject.toml:11
add openssl native/CMakeLists.txt:5
add other web/package.json:9
add log crates/core/Cargo.toml:12
add multi-core crates/core/Cargo.toml:13
downgrade anyhow crates/core/Cargo.toml:7
downgrade cobra gomod/go.mod:8
downgrade fmt native/CMakeLists.txt:8
downgrade left-pad web/package.json:4
downgrade requests py/pyproject.toml:7
loosen attrs py/pyproject.toml:19
loosen lodash web/package.json:6
loosen numpy py/pyproject.toml:8
loosen rand crates/core/Cargo.toml:8
loosen zlib native/CMakeLists.txt:3
remove moment web/package.json:8
remove proptest crates/core/Cargo.toml:18
remove pyyaml py/requirements.txt:4
EOF
# the CMake and go names as written (the section prints them so); the lines above lowercase only for this list's sort
sed -i.bak -e 's/^add openssl /add OpenSSL /' -e 's/^loosen zlib /loosen ZLIB /' -e 's#^downgrade cobra #downgrade github.com/spf13/cobra #' "$WORK/want.txt"

facts(){ grep -o '<dep [^>]*/>' "$1" | sed -E 's/.*change="([^"]*)" pkg="([^"]*)".* p="([^"]*)".*/\1 \2 \3/' | sort; }
( cd "$FX" && "$BIN" . --quality-delta > "$WORK/c.out" 2> "$WORK/c.err" ); crc=$?
sort "$WORK/want.txt" > "$WORK/want.sorted"; facts "$WORK/c.out" > "$WORK/got.sorted"
nwant=$( wc -l < "$WORK/want.sorted" | tr -d ' ' ); ngot=$( wc -l < "$WORK/got.sorted" | tr -d ' ' )
if [ "$ngot" -eq 0 ]; then no "(P) no <dep> fact printed at all (rc=$crc) — zero FAILS"; head -c 600 "$WORK/c.err"
elif diff "$WORK/want.sorted" "$WORK/got.sorted" > "$WORK/pdiff.txt"; then ok "(P) the $ngot facts are exactly the planted set ($nwant)"
else no "(P) facts differ from the planted set (want $nwant, got $ngot):"; sed 's/^/        /' "$WORK/pdiff.txt"; fi
for t in package.json Cargo.toml pyproject.toml requirements.txt go.mod CMakeLists.txt; do
    c=$( grep -c " [^ ]*$t:" "$WORK/got.sorted" ); if [ "$c" -gt 0 ]; then ok "(P) $t: $c fact(s)"; else no "(P) $t: no fact"; fi
done
for k in add remove downgrade loosen; do c=$( grep -c "^$k " "$WORK/got.sorted" ); if [ "$c" -gt 0 ]; then ok "(P) change=$k: $c"; else no "(P) change=$k: none"; fi; done
# (U) what must not print
uquiet=0
for pkg in react chalk serde regex tokio helper thiserror version features local-ui local-two click rich pytest setuptools flask gunicorn golang.org/x/text github.com/stretchr/testify example.com/fx/lib Threads jest eslint; do
    if grep -q " $pkg " "$WORK/got.sorted"; then no "(U) $pkg printed a fact (an upgrade, tightening, unchanged, in-tree or go indirect dependency)"; else uquiet=$(( uquiet + 1 )); fi
done
if [ "$ngot" -gt 0 ] && [ "$uquiet" -eq 23 ]; then ok "(U) no fact for the 23 upgrade / tightening / unchanged / in-tree / indirect / local-replace dependencies"; else no "(U) $uquiet of 23 quiet beside $ngot facts"; fi
# (I) the pointers
if grep -q '<dep change="add" pkg="axios"[^>]* declared_in="other/package.json:4"' "$WORK/c.out"; then ok "(I) axios declared_in=other/package.json:4"; else no "(I) axios carries no declared_in=other/package.json:4"; fi
if grep -q '<dep change="add" pkg="other"[^>]* in_tree="other/package.json:2"' "$WORK/c.out"; then ok "(I) other in_tree=other/package.json:2"; else no "(I) other carries no in_tree=other/package.json:2"; fi
if ! grep -q '<dep change="add" pkg="express"' "$WORK/c.out"; then no "(I) no express add to read a pointer off"
elif grep -q 'pkg="express"[^>]* \(in_tree\|declared_in\)=' "$WORK/c.out"; then no "(I) express names a pointer it has no source for"; else ok "(I) express (declared nowhere else) carries no pointer"; fi
if grep -q '<dep change="downgrade" pkg="left-pad" was="\^1.3.0" now="\^1.0.0" p="web/package.json:4" table="dependencies"/>' "$WORK/c.out"; then ok "(P) a whole row reads as planted (left-pad was/now/p/table)"; else no "(P) the left-pad row is not the planted one"; fi
if grep -q '<dep change="add" pkg="multi-core" now="2" p="crates/core/Cargo.toml:13"' "$WORK/c.out"; then ok "(P) a multi-line inline table reads its version and its package = rename"; else no "(P) the multi-line inline table's version is not now=2"; fi
if grep -q '<dep change="add" pkg="log" now="workspace" p="crates/core/Cargo.toml:12"' "$WORK/c.out"; then ok "(P) a workspace-inherited dependency is an add with now=workspace"; else no "(P) log (workspace = true) is not an add with now=workspace"; fi
if grep -q 'change="remove" pkg="moment" was="\^2.29.0" p="web/package.json:8"' "$WORK/c.out"; then ok "(P) a removal's p= is the base version's line"; else no "(P) the moment removal does not point at the base line"; fi
# (E) exit code and counters: a manifest-only change
if grep -q 'regressions="0"' "$WORK/c.out" && grep -q 'gating="0"' "$WORK/c.out" && [ "$crc" -eq 0 ]; then ok "(E) facts are not rows: regressions=0 gating=0 rc=0"; else no "(E) the facts moved regressions= / gating= / rc ($crc)"; fi
if grep -q 'deps n= more= unread=: ' "$WORK/c.out"; then ok "(L) the compact deps reading rides with the section"; else no "(L) the section printed without its compact reading"; fi
if ( cd "$FX" && "$BIN" . --quality-delta --legend=full 2> /dev/null ) | grep -q 'deps lists the dependency changes'; then ok "(L) --legend=full carries the deps sentence"; else no "(L) --legend=full has no deps sentence"; fi
if grep -q "<deps n=\"$ngot\">" "$WORK/c.out"; then ok "(L) n= counts the facts ($ngot)"; else no "(L) n= is not $ngot"; fi
# (J) json
( cd "$FX" && "$BIN" . --quality-delta --json > "$WORK/j.out" 2> /dev/null ); jrc=$?
jn=$( python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); print(len(d.get("deps",[])))' "$WORK/j.out" 2>/dev/null || echo ERR )
if [ "$jn" = "$ngot" ] && [ "$jrc" -eq 0 ]; then ok "(J) --json carries $jn deps (rc=$jrc)"; else no "(J) --json deps=$jn (rc=$jrc), XML $ngot"; fi
# (M) MCP
printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"quality_delta","arguments":{"path":"'"$FX"'"}}}' \
    | "$BIN" --mcp > "$WORK/m.out" 2> /dev/null
mn=$( grep -o '\\"change\\":\\"[a-z]*\\"' "$WORK/m.out" | wc -l | tr -d ' ' )
merr=$( python3 -c 'import json,sys
seen = [ json.loads( l ) for l in open( sys.argv[1] ) if l.startswith( "{" ) ]
ans = [ d for d in seen if d.get( "id" ) == 2 ]
print( 1 if not ans or "error" in ans[0] or ans[0].get( "result", {} ).get( "isError" ) else 0 )' "$WORK/m.out" 2>/dev/null || echo ERR )
if [ "$merr" = "0" ] && [ "$mn" = "$ngot" ] && [ "$mn" -gt 0 ]; then ok "(M) MCP quality_delta carries $mn deps (isError absent)"; else no "(M) MCP deps=$mn isError=$merr, CLI $ngot"; fi
# (X)
if ! command -v xmllint > /dev/null; then echo "  SKIP  (X) xmllint missing"
elif xmllint --noout "$WORK/c.out" 2> /dev/null; then ok "(X) well-formed"; else no "(X) not well-formed"; fi
# (R) the range form over the committed change (the untracked svc/ is committed too)
g "$FX" add -A && g "$FX" commit -qm change
( cd "$FX" && "$BIN" . --quality-delta="$BASE_SHA..HEAD" > "$WORK/r.out" 2> "$WORK/r.err" ); rrc=$?
facts "$WORK/r.out" > "$WORK/r.sorted"
if [ -s "$WORK/r.sorted" ] && cmp -s "$WORK/r.sorted" "$WORK/got.sorted" && [ "$rrc" -eq 0 ]; then ok "(R) the range form prints the same $( wc -l < "$WORK/r.sorted" | tr -d ' ' ) facts (rc=$rrc)"; else no "(R) the range form's facts differ (rc=$rrc)"; diff "$WORK/got.sorted" "$WORK/r.sorted" | head -10; fi
# (T) an unstaged move of a manifest: deleted + untracked, same name, same deps — nothing to say; the twin: a new untracked one
mkdir -p "$FX/web2" && mv "$FX/web/package.json" "$FX/web2/package.json"
( cd "$FX" && "$BIN" . --quality-delta > "$WORK/t.out" 2> /dev/null )
if ! grep -q '<quality-delta ' "$WORK/t.out"; then no "(T) the unstaged-move run printed no answer"
elif grep -q '<deps' "$WORK/t.out"; then no "(T) an unstaged move printed facts: $( grep -o '<dep [^>]*/>' "$WORK/t.out" | head -3 )"; else ok "(T) an unstaged move of a manifest prints nothing"; fi
mv "$FX/web2/package.json" "$FX/web/package.json"
mkdir -p "$FX/svc2" && printf '{\n  "name": "svc2",\n  "dependencies": {\n    "koa": "^2.15.0"\n  }\n}\n' > "$FX/svc2/package.json"
( cd "$FX" && "$BIN" . --quality-delta > "$WORK/t2.out" 2> /dev/null )
if grep -q '<dep change="add" pkg="koa" now="\^2.15.0" p="svc2/package.json:4"' "$WORK/t2.out"; then ok "(T) an untracked new manifest's dependency is an add"; else no "(T) the untracked svc2/package.json printed no add"; fi
# (C) the cut: 22 adds print the first 20 (path and line order), n= counts all 22 and more= the 2 past the cut
{ printf '{\n  "name": "svc2",\n  "dependencies": {\n    "koa": "^2.15.0"'; for i in $( seq 10 30 ); do printf ',\n    "pkg%s": "^1.0.0"' "$i"; done; printf '\n  }\n}\n'; } > "$FX/svc2/package.json"
( cd "$FX" && "$BIN" . --quality-delta > "$WORK/c2.out" 2> /dev/null )
cn=$( grep -o '<dep [^>]*/>' "$WORK/c2.out" | wc -l | tr -d ' ' )
if grep -q '<deps n="22" more="2">' "$WORK/c2.out" && [ "$cn" -eq 20 ] && grep -q 'pkg="pkg28" now="\^1.0.0" p="svc2/package.json:23"' "$WORK/c2.out" && ! grep -q 'pkg="pkg29"' "$WORK/c2.out"; then ok "(C) 22 adds: 20 shown in line order, n=22 more=2"; else no "(C) the cut: $cn shown, header $( grep -o '<deps [^>]*>' "$WORK/c2.out" )"; fi

# (O) an oversized manifest: the cat-file batch drains a blob past the size ceiling instead of holding it (CodeRabbit #1017)
OX="$WORK/ox"; OS="$WORK/os"; mkdir -p "$OX/big" "$OS/small"
OBIG=$(( 64 * 1024 * 1024 ))   # 16x kDefaultMaxFileBytes (4 MB): big enough that a held blob outgrows the heap the run already freed
{ printf '{\n  "name": "big",\n  "dependencies": {\n    "left-pad": "1.0.0"\n  },\n  "description": "'; head -c "$OBIG" /dev/zero | tr '\0' x; printf '"\n}\n'; } > "$OX/big/package.json"
printf '{\n  "name": "small",\n  "dependencies": {\n    "right-pad": "1.0.0"\n  }\n}\n' > "$OS/small/package.json"
printf 'int main() { return 0; }\n' | tee "$OS/main.c" > "$OX/main.c"
for o in "$OX" "$OS"; do g "$o" init -q && g "$o" add -A && g "$o" commit -qm base || no "(O) fixture commit"; done
opeak(){ # fixture outfile -> peak memory footprint in KB of one --quality-delta run there (macOS; "" elsewhere). The footprint, not
    # max RSS: a cold run's file-backed pages (the trees it reads) count in RSS at the blob's size whatever the batch holds.
    local d="$1"; shift
    ( cd "$d" && /usr/bin/time -l "$BIN" . --quality-delta > "$1" 2> "$1.err" )
    awk '/peak memory footprint/ { printf "%d", $1 / 1024 }' "$1.err"
}
rm "$OS/small/package.json" "$OX/big/package.json"
if /usr/bin/time -l true > /dev/null 2>&1; then
    okb_small="$( opeak "$OS" "$WORK/os.out" )"
    okb_big="$( opeak "$OX" "$WORK/ob.out" )"
else
    ( cd "$OS" && "$BIN" . --quality-delta > "$WORK/os.out" 2> /dev/null ); ( cd "$OX" && "$BIN" . --quality-delta > "$WORK/ob.out" 2> /dev/null )
    okb_small=skip; okb_big=skip
fi
osaw=$( grep -c '<dep change="remove" pkg="right-pad"' "$WORK/os.out" )
ounread=$( grep -o '<deps [^>]*unread="[0-9]*"' "$WORK/ob.out" | sed -E 's/.*unread="([0-9]*)"/\1/' )
echo "  (O) peak footprint: small-manifest twin ${okb_small:-?} KB, ${OBIG}-byte manifest ${okb_big:-?} KB; twin removals seen=$osaw; big unread=${ounread:-none}"
if [ "${osaw:-0}" -eq 0 ]; then no "(O) the small-manifest twin printed no removal — zero FAILS"
elif [ "${ounread:-0}" -lt 1 ]; then no "(O) the oversized manifest's touch was not disclosed (no unread= on <deps>)"; head -c 400 "$WORK/ob.out"
elif [ "$okb_big" = skip ]; then ok "(O) oversized manifest disclosed unread=$ounread"; echo "  SKIP  (O) peak footprint: /usr/bin/time -l unavailable (macOS form expected)"
elif [ -z "$okb_small" ] || [ -z "$okb_big" ] || [ "$okb_small" -eq 0 ] || [ "$okb_big" -eq 0 ]; then no "(O) a peak footprint was not measured"
elif [ "$okb_big" -ge $(( okb_small + OBIG / 4096 )) ]; then no "(O) the oversized blob was held: peak $okb_big KB >= twin $okb_small KB + a quarter of the blob ($(( OBIG / 4096 )) KB)"
else ok "(O) oversized manifest disclosed unread=$ounread; peak $okb_big KB < twin $okb_small KB + $(( OBIG / 4096 )) KB"; fi

[ "$fail" -eq 0 ] && echo "qddepdeltacheck: PASS" || echo "qddepdeltacheck: FAIL"
exit "$fail"
