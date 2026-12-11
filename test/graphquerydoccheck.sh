#!/usr/bin/env bash
# graphquerydoccheck.sh — --graph-query doc( SET, "RE" ): keep the symbols whose DOC text matches RE.
#
# The question is "I am about to build a title bar: does the library have one?", asked by purpose and not by name:
#   ripwire <library> --graph-query='doc(kind(all,cls),"title bar|navigation")'
# The doc text is the comment block right above the definition, read past attribute and decorator lines
# (`#[derive(..)]`, `@Component({ .. })` over several lines, `@dataclass`), or a Python docstring. Arms:
#   (1) Rust: a /// doc above #[derive] matches; the match ignores case
#   (2) TypeScript: a /** */ doc above a decorator written over several lines matches
#   (3) Python: a class and a function docstring match
#   (4) the doc is matched, not the name: a type NAMED Navigation with another doc is not kept
#   (5) a type with no doc is never kept
#   (6) and( doc( all, .. ), kind( all, cls ) ) gives the same answer as doc( kind( all, cls ), .. )
#   (7) a regex the guard refuses fails by name, exit 1, no count
#   (8) deterministic and well-formed
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "graphquerydoccheck: no binary at $BIN"; exit 1; }
T="$( mktemp -d )"; trap 'rm -rf "$T"' EXIT
fails=0
ok()   { echo "  ok   $1"; }
bad()  { echo "  FAIL $1"; fails=$(( fails + 1 )); }
has()  { if grep -qE -- "$2" <<<"$3"; then ok "$1"; else bad "$1 (missing: $2)"; fi; }
hasnt(){ if grep -qE -- "$2" <<<"$3"; then bad "$1 (present: $2)"; else ok "$1"; fi; }

mkdir -p "$T/lib"
cat > "$T/lib/title_bar.rs" <<'EOF2'
/// TitleBar used to customize the appearance of the title bar.
///
/// We can put some elements inside the title bar.
#[derive(IntoElement)]
#[allow(dead_code)]
pub struct TitleBar {
    caption: String,
}

/// Holds the user settings.
pub struct Navigation {
    depth: u32,
}

pub struct Undocumented {
    depth: u32,
}
EOF2
cat > "$T/lib/crumbs.ts" <<'EOF2'
/**
 * A trail of navigation links to the current page.
 */
@Component({
  selector: 'nz-breadcrumb',
  template: '<ng-content></ng-content>',
})
export class NzBreadcrumbComponent {
  nzSeparator = '/';
}
EOF2
cat > "$T/lib/drawer.py" <<'EOF2'
class Drawer:
    """A side panel for app navigation."""

    def toggle(self):
        """Open or close the TITLE BAR menu."""
        return None
EOF2
q() { "$BIN" "$T/lib" --graph-query="$1" --no-cache --legend=compact 2>"$T/err"; }

out="$( q 'doc(kind(all,cls),"title bar|navigation")' )"
has   "(1) Rust doc above #[derive] matches"              'n="TitleBar"'              "$out"
has   "(2) TS doc above a multi-line decorator matches"   'n="NzBreadcrumbComponent"' "$out"
has   "(3) a Python class docstring matches"              'n="Drawer"'                "$out"
hasnt "(4) a name match alone is not a doc match"         'n="Navigation"'            "$out"
hasnt "(5) a type without a doc is never kept"            'n="Undocumented"'          "$out"
fn="$( q 'doc(all,"Title Bar Menu")' )"
has   "(1) the match ignores case"                        'n="TitleBar"'              "$( q 'doc(all,"TITLEBAR USED TO")' )"
has   "(3) a Python function docstring matches"           'n="toggle"'                "$fn"

a="$( q 'and(doc(all,"title bar|navigation"),kind(all,cls))' | grep -o ' n="[^"]*"' | sort )"
b="$( grep -o ' n="[^"]*"' <<<"$out" | sort )"
if [ -n "$a" ] && [ "$a" = "$b" ]; then ok "(6) and(doc(all,..),kind) = doc(kind(..),..)"; else bad "(6) the two forms differ: [$a] vs [$b]"; fi

"$BIN" "$T/lib" --graph-query='doc(all,"(a")' --no-cache >"$T/o" 2>"$T/e"; rc=$?
if [ "$rc" -eq 1 ]; then ok "(7) a refused regex exits 1"; else bad "(7) a refused regex exit $rc (expected 1)"; fi
grep -q 'doc(' "$T/e" && ok "(7) the refusal names doc()" || bad "(7) the refusal does not name doc(): $( head -c 200 "$T/e" )"
grep -q 'count=' "$T/o" && bad "(7) a refusal printed a count" || ok "(7) no count on the refusal"

q 'doc(kind(all,cls),"title bar|navigation")' > "$T/a.xml"; q 'doc(kind(all,cls),"title bar|navigation")' > "$T/b.xml"
if cmp -s "$T/a.xml" "$T/b.xml"; then ok "(8) deterministic"; else bad "(8) two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
  if xmllint --noout "$T/a.xml" 2>/dev/null; then ok "(8) well-formed"; else bad "(8) xmllint rejects the output"; fi
fi

if [ "$fails" -eq 0 ]; then echo "graphquerydoccheck: PASS"; else echo "graphquerydoccheck: FAIL ($fails)"; exit 1; fi
