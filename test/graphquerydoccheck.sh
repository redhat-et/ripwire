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
#   (9) the WHOLE comment is matched: a word past the first 200 bytes still matches (no cut prefix)
#  (10) a decorator whose arguments hold brackets and // inside strings, and a template literal with a blank line, is read past
#  (11) not docstrings: an f-string, a literal that starts an expression ("…".join); an escaped quote does not end one
#  (12) and( kind(all,cls), doc(all,..) ) — doc() written second — gives the same answer; a malformed doc( fails as a parse error
#  (13) one reader: doc() matches the doc every other answer shows (serialize.h symbolDocRead, decoratorrun.h), compared
#       with --pack-signatures' <doc>: a one-line `#[derive] pub struct A;` is not an attribute of the item below it, a plain
#       comment between two attributes is not the doc, and `@Input() caption: string;` is a property, not a decorator
#  (14) documents: a CSV beside the code does not fail doc( all, .. ) (its section's offsets are in extracted text, not in
#       its bytes), and a markdown bullet above a heading is not the heading's doc — a section has no doc comment
#  (15) the regex stack bound: a doc is a whole comment, not a grep line, so its match is bounded by the caller's stack
#       (regexguard.h maxEngineSubjectBytes, as --arch and #match? are); a doc too long to try refuses by name, never a
#       miss and never libstdc++'s per-byte recursion past the stack. RIPWIRE_FAULT_REGEX_LINE_BOUND=1 forces the bound to
#       (near) zero; it is compiled out under NDEBUG, so the switch is probed first (archcheck.sh's probe) and the arm runs
#       only where it is live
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
# hasnt: every negative arm here reads a --graph-query answer, so it first needs one — an answer that names its count — or
# it would pass on a binary that refused the query (or has no doc() at all)
hasnt(){ if ! grep -q 'count="[0-9]' <<<"$3"; then bad "$1 (premise: the query gave no answer)"; elif grep -qE -- "$2" <<<"$3"; then bad "$1 (present: $2)"; else ok "$1"; fi; }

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
if [ "$rc" -eq 1 ] && grep -q 'doc("(a") refused' "$T/e"; then ok "(7) a refused regex exits 1, refused by the guard"; else bad "(7) a refused regex: exit $rc (expected 1), $( head -c 200 "$T/e" )"; fi
grep -q 'doc(' "$T/e" && ok "(7) the refusal names doc()" || bad "(7) the refusal does not name doc(): $( head -c 200 "$T/e" )"
grep -q 'count=' "$T/o" && bad "(7) a refusal printed a count" || ok "(7) no count on the refusal"

mkdir -p "$T/lib2"
cat > "$T/lib2/long.rs" <<'EOF2'
/// This component draws the strip along the top edge of the window and takes care of the window buttons, the
/// application icon, the menu bar slot, the drag region, the double-click to maximize and the platform-specific
/// spacing, so that every app gets the same look; it is the breadcrumb host of the shell.
pub struct ShellTop {
    depth: u32,
}
EOF2
cat > "$T/lib2/panel.ts" <<'EOF2'
/**
 * A collapsible side panel for settings.
 */
@Component({
  selector: 'side-panel',
  styles: [') not a close', "] nor this"],
  template: `
    <div (click)="toggle()">

      // not a comment, a line of the template
      {{ title }}
    </div>`,
})
export class SidePanel {
  open = false;
}
EOF2
cat > "$T/lib2/py.py" <<'EOF2'
def fstring(x):
    f"""A title bar helper {x}."""
    return x

def joined(x):
    "title bar".join(x)
    return x

def escaped(x):
    "Says \"hi\" to the title bar"
    return x
EOF2
q2() { "$BIN" "$T/lib2" --graph-query="$1" --no-cache --legend=compact 2>"$T/err2"; }
has   "(9) a word past the first 200 bytes of the comment matches" 'n="ShellTop"'  "$( q2 'doc(all,"breadcrumb host")' )"
has   "(10) read past a decorator with brackets in strings and a blank template line" 'n="SidePanel"' "$( q2 'doc(all,"collapsible side panel")' )"
tb="$( q2 'doc(all,"title bar")' )"
hasnt "(11) an f-string is not a docstring"                     'n="fstring"' "$tb"
hasnt "(11) a literal that starts an expression is not a docstring" 'n="joined"' "$tb"
has   "(11) an escaped quote does not end the docstring"        'n="escaped"' "$tb"

c="$( q 'and(kind(all,cls),doc(all,"title bar|navigation"))' | grep -o ' n="[^"]*"' | sort )"
if [ -n "$c" ] && [ "$c" = "$b" ]; then ok "(12) and(kind,doc(all,..)) = doc(kind(..),..)"; else bad "(12) the two forms differ: [$c] vs [$b]"; fi
"$BIN" "$T/lib" --graph-query='doc(all,"title"' --no-cache >"$T/o" 2>"$T/e"; rc=$?
if [ "$rc" -eq 1 ] && grep -q "expected ')'" "$T/e"; then ok "(12) a malformed doc( fails as a parse error"; else bad "(12) malformed doc(: exit $rc, $( head -c 200 "$T/e" )"; fi

mkdir -p "$T/lib3"
cat > "$T/lib3/a.rs" <<'EOF2'
/// Doc for Alpha: draws the title bar.
#[derive(Clone)] pub struct Alpha;
pub struct Beta {
    x: u32,
}

/// Doc for Gamma: the navigation rail.
#[derive(Clone)]
// note: keep the order of the derives
#[repr(C)]
pub struct Gamma {
    x: u32,
}
EOF2
cat > "$T/lib3/b.ts" <<'EOF2'
export class Holder {
  /** The caption shown in the title bar. */
  @Input() caption: string;
  onClick(): void {
    return;
  }
}
EOF2
q3() { "$BIN" "$T/lib3" --graph-query="$1" --no-cache --legend=compact 2>"$T/err3"; }
sigs="$( "$BIN" "$T/lib3" --pack-signatures --no-cache --legend=compact 2>/dev/null )"
has   "(13) premise: --pack-signatures shows Gamma's doc above the run" 'n="Gamma"><doc>Doc for Gamma' "$sigs"
has   "(13) premise: --pack-signatures shows Beta with no doc"         'n="Beta">pub struct Beta'      "$sigs"
alpha="$( q3 'doc(all,"Doc for Alpha")' )"
has   "(13) Alpha keeps its own doc"                                   'n="Alpha"'  "$alpha"
hasnt "(13) Beta does not take Alpha's doc from a one-line attribute + item" 'n="Beta"' "$alpha"
has   "(13) Gamma's doc above a run with a plain comment inside matches" 'n="Gamma"' "$( q3 'doc(all,"navigation rail")' )"
note="$( q3 'doc(all,"keep the order")' )"
hasnt "(13) a plain comment between two attributes is not Gamma's doc"   'n="Gamma"' "$note"
cap="$( q3 'doc(all,"caption shown")' )"
hasnt "(13) a property's doc is not the method's below it"               'n="onClick"' "$cap"

mkdir -p "$T/lib4" "$T/lib4md"
printf '/// Draws the title bar.\npub struct TitleBar {\n    x: u32,\n}\n' | tee "$T/lib4md/a.rs" >"$T/lib4/a.rs"
printf 'module,owner,churn\nrenderer,alice,42\naudio,bob,7\n' >"$T/lib4/data.csv"
printf '# Notes\n\nThings to do:\n* fix the title bar\n## Widgets\n\nText.\n' >"$T/lib4md/NOTES.md"
has   "(14) premise: the CSV is indexed as a section"                 'p="data.csv:1"' "$( "$BIN" "$T/lib4" --graph-query='kind(all,sec)' --no-cache --legend=compact 2>/dev/null )"
has   "(14) premise: the markdown heading under the bullet is a section" 'n="Widgets"' "$( "$BIN" "$T/lib4md" --graph-query='kind(all,sec)' --no-cache --legend=compact 2>/dev/null )"
"$BIN" "$T/lib4" --graph-query='doc(all,"title bar")' --no-cache --legend=compact >"$T/o4" 2>"$T/e4"; rc=$?
if [ "$rc" -eq 0 ]; then ok "(14) a CSV in the tree does not fail doc(all,..)"; else bad "(14) doc(all,..) beside a CSV: exit $rc, $( head -c 200 "$T/e4" )"; fi
has   "(14) beside the CSV, the code symbol's doc matches"            'n="TitleBar"' "$( cat "$T/o4" )"
md="$( "$BIN" "$T/lib4md" --graph-query='doc(all,"title bar")' --no-cache --legend=compact 2>/dev/null )"
has   "(14) premise: beside the markdown file, the code symbol's doc matches" 'n="TitleBar"' "$md"
hasnt "(14) a markdown bullet above a heading is not the heading's doc" 'n="Widgets"'  "$md"

mkdir -p "$T/faultprobe"
{ head -c 100 /dev/zero | tr '\0' 'x'; printf ' aab\naab\n'; } >"$T/faultprobe/f.md"
if RIPWIRE_FAULT_REGEX_LINE_BOUND=1 "$BIN" "$T/faultprobe" --no-cache --regex='a+b' 2>/dev/null | grep -q 'regex_lines_skipped="[1-9]'; then
  has "(15) premise: unforced, an engine pattern keeps TitleBar" 'n="TitleBar"' "$( q 'doc(all,"titl.*bar")' )"
  has "(15) premise: forced, a literal pattern never meets the bound" 'n="TitleBar"' "$( RIPWIRE_FAULT_REGEX_LINE_BOUND=1 "$BIN" "$T/lib" --graph-query='doc(all,"title bar")' --no-cache --legend=compact 2>/dev/null )"
  RIPWIRE_FAULT_REGEX_LINE_BOUND=1 "$BIN" "$T/lib" --graph-query='doc(all,"titl.*bar")' --no-cache --legend=compact >"$T/o15" 2>"$T/e15"; rc=$?
  if [ "$rc" -eq 1 ] && grep -q 'doc(.*too long for the regex engine' "$T/e15"; then ok "(15) a doc past the stack bound refuses (exit 1), naming doc() and the length"
  else bad "(15) a doc past the stack bound: exit $rc (expected 1), $( head -c 300 "$T/e15" )"; fi
  grep -q 'count=' "$T/o15" && bad "(15) a skipped match printed a count" || ok "(15) no count on the refusal"
else
  echo "  skip (15): RIPWIRE_FAULT_REGEX_LINE_BOUND is compiled out (NDEBUG)"
fi

q 'doc(kind(all,cls),"title bar|navigation")' > "$T/a.xml"; q 'doc(kind(all,cls),"title bar|navigation")' > "$T/b.xml"
if grep -q 'count="[1-9]' "$T/a.xml" && cmp -s "$T/a.xml" "$T/b.xml"; then ok "(8) deterministic"; else bad "(8) two runs differ, or no rows to compare"; fi
if command -v xmllint >/dev/null 2>&1; then
  if xmllint --noout "$T/a.xml" 2>/dev/null; then ok "(8) well-formed"; else bad "(8) xmllint rejects the output"; fi
fi

if [ "$fails" -eq 0 ]; then echo "graphquerydoccheck: PASS"; else echo "graphquerydoccheck: FAIL ($fails)"; exit 1; fi
