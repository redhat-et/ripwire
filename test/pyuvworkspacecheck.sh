#!/usr/bin/env bash
# pyuvworkspacecheck.sh — #998: a uv workspace's member packages are import roots. The root pyproject.toml's [tool.uv.workspace]
# names its members by glob (`members`, minus `exclude`), uv installs each member's package, so `from shared import MyModel`
# written in apps/api/ imports libs/shared/shared/__init__.py. Fixture: test/pyuvworkspacefix.
#   (W1) FLAT LAYOUT: apps/api/api/main.py `from shared import MyModel` → libs/shared/shared/__init__.py.
#   (W2) SRC LAYOUT: apps/api/api/use_core.py `import core.util` → libs/core/src/core/util.py.
#   (W3) EXCLUDED: libs/legacy is a member glob's match but `exclude`d: `import legacy` draws no edge.
#   (W4) AMBIGUOUS: two members (libs/dupa, libs/dupb) both hold a `dup` package: `import dup` draws no edge (unique-or-degrade).
#   (W5) STDLIB: a member package named `email` (libs/mail) does not answer `import email`.
#   (W6) NOT A MEMBER: other/thing has a pyproject.toml no member glob admits: `import thing` draws no edge.
#   (W7) CONTROL: the package's own `from shared.schemas import MyModel` keeps its edge (the importer's own chain root, D1).
#   (W8) WITHOUT A WORKSPACE: the same tree with the [tool.uv.workspace] table removed draws neither W1's nor W2's edge.
#   (W9) CALL NARROW: handler()'s `MyModel()` is import-proven through that edge, so --callers drops via="name" on its row.
#   (W10) AN ARRAY THAT NEVER CLOSES (`members = ["libs/*"`) names no member: no edge.
#   (W11) A MULTI-LINE STRING that quotes the table is text, not a declaration: no edge.
#   (W12) TWO WORKSPACES IN ONE TREE: one/'s importer reaches one/'s member and never two/'s, though both hold the package.
#   (W13) NAMESPACE PACKAGE: `from ns import schemas` with no ns/__init__.py → libs/ns/src/ns/schemas.py.
#   (W14) SEVERAL ROOTS: a pyproject.toml above the given roots is outside the tree and is never read: no edge.
#   (W15) SRC LAYOUT, THE MEMBER ITSELF IS NO ROOT: `from tests.helpers import h` draws no edge into libs/core/tests/, which uv does
#        not install; a flat member's src/ of Rust alone leaves the member its root.
# Red on main (8b38ad7c): W1, W2, W9 (no tier read a uv workspace).
# Usage: test/pyuvworkspacecheck.sh [BIN]
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export TMPDIR="$TMP/cache"; mkdir -p "$TMPDIR"
export HOME="$TMP/home"; mkdir -p "$HOME"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
echo "pyuvworkspacecheck: BIN=$BIN"

FX="$TMP/fx"; cp -R "$ROOT/test/pyuvworkspacefix" "$FX"
# The importers of FILE, sorted, as "p1 p2|importers=": a root that is not a file --impact answer is a FAIL, never an empty list.
importers(){ local out; out="$( cd "$1" && "$BIN" . --no-cache --impact="$2" 2>/dev/null )" || { echo "ERROR"; return; }
    printf '%s' "$out" | python3 -c '
import sys, re
s = re.sub(r"<!--.*?-->", "", sys.stdin.read(), flags=re.S)
m = re.search(r"<impact [^>]*>", s)
if not m or "selector=\"file\"" not in m.group(0):
    print("ERROR"); sys.exit()
n = re.search(r" importers=\"(\d+)\"", m.group(0))
print(" ".join(sorted(re.findall(r"<f p=\"([^\"]+)\"", s))) + "|" + (n.group(1) if n else "?"))'; }
check(){ local label="$1" dir="$2" file="$3" want="$4" got; got="$( importers "$dir" "$file" )"
    if [ "$got" = "$want" ]; then ok "($label) $file: [$want]"; else no "($label) $file: got [$got], want [$want]"; fi; }

check W1 "$FX" libs/shared/shared/__init__.py "apps/api/api/main.py|1"
check W2 "$FX" libs/core/src/core/util.py "apps/api/api/use_core.py|1"
check W3 "$FX" libs/legacy/legacy/__init__.py "|0"
check W4a "$FX" libs/dupa/dup/__init__.py "|0"
check W4b "$FX" libs/dupb/dup/__init__.py "|0"
check W5 "$FX" libs/mail/email/__init__.py "|0"
check W6 "$FX" other/thing/thing/__init__.py "|0"
check W7 "$FX" libs/shared/shared/schemas.py "libs/shared/shared/__init__.py|1"

# (W9) CALL NARROW: the same edge proves handler()'s `MyModel()` through shared/__init__.py's re-export, so its --callers row
# carries no via="name" (on main the row is by name alone).
callers_row="$( cd "$FX" && "$BIN" . --no-cache --callers=MyModel 2>/dev/null | sed 's/<!--.*-->//' | grep -oE '<s t="fn" n="handler"[^>]*>' )"
case "$callers_row" in
    *'p="apps/api/api/main.py:4"'*via=*) no "(W9) --callers=MyModel: handler is still matched by name: [$callers_row]" ;;
    *'p="apps/api/api/main.py:4"'*)      ok "(W9) --callers=MyModel: handler's call is import-proven, no via=\"name\"" ;;
    *)                                   no "(W9) --callers=MyModel: no handler row: [$callers_row]" ;;
esac

NW="$TMP/noworkspace"; cp -R "$ROOT/test/pyuvworkspacefix" "$NW"
python3 - "$NW/pyproject.toml" <<'PY'
import sys
p = sys.argv[1]
text = open(p).read()
cut = text.index("[tool.uv.workspace]")
end = text.index("[tool.uv.sources]")
open(p, "w").write(text[:cut] + text[end:])
PY
grep -q 'tool.uv.workspace' "$NW/pyproject.toml" && no "(W8) PREMISE: the workspace table is still in the copy"
check W8a "$NW" libs/shared/shared/__init__.py "|0"
check W8b "$NW" libs/core/src/core/util.py "|0"

# (W10) - (W13): one app and one member, written per arm. tree DIR writes DIR/apps/api/main.py and DIR/libs/shared/shared/__init__.py.
tree(){ mkdir -p "$1/apps/api" "$1/libs/shared/shared"; printf 'from shared import MyModel\n' > "$1/apps/api/main.py"
    printf 'class MyModel:\n    pass\n' > "$1/libs/shared/shared/__init__.py"
    printf '[project]\nname = "api"\n' > "$1/apps/api/pyproject.toml"; printf '[project]\nname = "shared"\n' > "$1/libs/shared/pyproject.toml"; }
TABLE='[tool.uv.workspace]
members = ["apps/*", "libs/*"]'

OA="$TMP/openarray"; tree "$OA"; printf '[tool.uv.workspace]\nmembers = ["apps/*", "libs/*"\n' > "$OA/pyproject.toml"
check W10 "$OA" libs/shared/shared/__init__.py "|0"
printf '%s\n' "$TABLE" > "$OA/pyproject.toml"
check "W10 control, the array closed" "$OA" libs/shared/shared/__init__.py "apps/api/main.py|1"

ML="$TMP/multiline"; tree "$ML"; printf '[project]\nname = "x"\ndescription = """\n%s\n"""\n' "$TABLE" > "$ML/pyproject.toml"
check W11 "$ML" libs/shared/shared/__init__.py "|0"

TWO="$TMP/two"; tree "$TWO/one"; tree "$TWO/two"; printf '%s\n' "$TABLE" | tee "$TWO/one/pyproject.toml" > "$TWO/two/pyproject.toml"
check W12a "$TWO" one/libs/shared/shared/__init__.py "one/apps/api/main.py|1"
check W12b "$TWO" two/libs/shared/shared/__init__.py "two/apps/api/main.py|1"
rm -r "$TWO/one/libs/shared"
check W12c "$TWO" two/libs/shared/shared/__init__.py "two/apps/api/main.py|1"

NS="$TMP/namespace"; tree "$NS"; printf '%s\n' "$TABLE" > "$NS/pyproject.toml"
mkdir -p "$NS/libs/ns/src/ns"; printf '[project]\nname = "ns"\n' > "$NS/libs/ns/pyproject.toml"; printf 'X = 1\n' > "$NS/libs/ns/src/ns/schemas.py"
printf 'from ns import schemas\n' > "$NS/apps/api/use_ns.py"
check W13 "$NS" libs/ns/src/ns/schemas.py "apps/api/use_ns.py|1"

MR="$TMP/multiroot"; tree "$MR/one"; mkdir -p "$MR/other"; printf 'x = 1\n' > "$MR/other/x.py"
printf '[tool.uv.workspace]\nmembers = ["one/apps/*", "one/libs/*"]\n' > "$MR/pyproject.toml"
mr="$( cd "$MR" && "$BIN" one other --no-cache --impact=one/libs/shared/shared/__init__.py 2>/dev/null | sed 's/<!--.*-->//' | grep -oE '<impact [^>]*>' )"
case "$mr" in
    *'importers="0"'*) ok "(W14) two roots: the pyproject.toml above them declares nothing" ;;
    *)                 no "(W14) two roots: want importers=\"0\", got [$mr]" ;;
esac

SL="$TMP/srclayout"; tree "$SL"; printf '%s\n' "$TABLE" > "$SL/pyproject.toml"
mkdir -p "$SL/libs/core/src/core" "$SL/libs/core/tests" "$SL/libs/shared/src"; printf '[project]\nname = "core"\n' > "$SL/libs/core/pyproject.toml"
printf 'X = 1\n' > "$SL/libs/core/src/core/util.py"; printf 'def h():\n    pass\n' > "$SL/libs/core/tests/helpers.py"
printf 'from tests.helpers import h\nfrom core import util\n' > "$SL/apps/api/use_tests.py"
printf 'pub fn f() {}\n' > "$SL/libs/shared/src/lib.rs"
check W15a "$SL" libs/core/tests/helpers.py "|0"
check "W15b control, its src/ is the root" "$SL" libs/core/src/core/util.py "apps/api/use_tests.py|1"
check "W15c a flat member beside a Rust src/" "$SL" libs/shared/shared/__init__.py "apps/api/main.py|1"

if [ "$fail" = 0 ]; then echo "pyuvworkspacecheck: PASS"; else echo "pyuvworkspacecheck: FAIL"; fi
exit "$fail"
