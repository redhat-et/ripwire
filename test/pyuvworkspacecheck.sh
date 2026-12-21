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

if [ "$fail" = 0 ]; then echo "pyuvworkspacecheck: PASS"; else echo "pyuvworkspacecheck: FAIL"; fi
exit "$fail"
