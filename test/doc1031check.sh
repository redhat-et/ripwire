#!/usr/bin/env bash
# doc1031check.sh — a doc comment above attribute or decorator lines is not lost (redhat-et/ripwire#1031).
#
# Rust puts `/// doc` above `#[derive(..)]`; TypeScript puts `/** doc */` above `@Component({ .. })`. The doc reader used to
# stop at the first line that is not a comment, so the doc was not shown (<doc>) and its words were not indexed: --for
# "message user" did not find the type at all. Which lines are attributes is LangFacts::decoratorForm. Arms:
#   (1) --for finds a Rust type and a fn by the words of a doc above one attribute, and shows the doc (the issue's repro)
#   (2) a doc above an attribute written over several lines, and above two attributes
#   (3) a doc between two attributes belongs to the item; the comment-first order still works
#   (4) TypeScript: a doc above a one-line and a multi-line @Component( { .. } ) decorator
#   (5) no false doc: an attribute under the closing brace of a documented fn, and a TS method under a decorated property,
#       get no doc from the item above them
#   (6) deterministic and well-formed
#   (7) two attributes on one line, an attribute with a trailing comment, and a plain comment between two attributes are
#       read past (CodeRabbit #1033); a doc comment between attributes still wins (arm 3)
#   (8) a run longer than the scan limit is disclosed by --comment-coherence as decorator_cut=, not counted in no_comment=
#   (9) C++, C#, Java and Kotlin, whose docs were never lost, show the docs they showed before: LangFacts::attributesAboveDef
#       is off there, so the run is not read at all; Dart and an exported JavaScript class, which did lose them, show them
#   (10) C and C++: a comment above a bare SOME_MACRO(x) line is not the doc of the definition below that line
#   (11) the attribute lines are not doc text: --for finds no type by a word only its attribute spells, doc above or not
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "doc1031check: no binary at $BIN"; exit 1; }
T="$( mktemp -d )"; trap 'rm -rf "$T"' EXIT
fails=0
ok()   { echo "  ok   $1"; }
bad()  { echo "  FAIL $1"; fails=$(( fails + 1 )); }
has()  { if grep -qE -- "$2" <<<"$3"; then ok "$1"; else bad "$1 (missing: $2)"; fi; }
hasnt(){ if grep -qE -- "$2" <<<"$3"; then bad "$1 (present: $2)"; else ok "$1"; fi; }

mkdir -p "$T/lib"
cat > "$T/lib/lib.rs" <<'EOF2'
/// Alpha shows a message to the user.
pub struct Alpha {
    pub text: String,
}

/// Beta shows a message to the user.
#[derive(Clone, Default)]
pub struct Beta {
    pub text: String,
}

/// Gamma shows a message to the user.
#[must_use]
pub fn gamma() -> u32 {
    1
}

#[derive(Clone)]
/// Delta shows a message to the user.
pub struct Delta {
    pub text: String,
}

/// Epsilon keeps the window layout.
#[derive(
    Clone,
    Debug,
)]
pub struct Epsilon {
    pub width: u32,
}

/// Eta keeps the window layout.
#[derive(Clone)]
#[allow(dead_code)]
pub struct Eta {
    pub width: u32,
}

#[derive(Clone)]
/// Theta keeps the window layout.
#[must_use]
pub struct Theta {
    pub width: u32,
}

/// Iota counts the window panes.
pub fn iota() -> u32 {
    2
}
#[derive(Clone)]
pub struct Omicron {
    pub panes: u32,
}

/// Rho keeps the window layout.
#[derive(Clone)] #[repr(C)]
pub struct Rho {
    pub width: u32,
}

/// Sigma keeps the window layout.
#[derive(Clone)] // the derive is needed by the pool
pub struct Sigma {
    pub width: u32,
}

/// Tau keeps the window layout.
#[derive(Clone)]
// implementation note
#[repr(C)]
pub struct Tau {
    pub width: u32,
}
EOF2
cat > "$T/lib/zeta.ts" <<'EOF2'
/** Zeta shows a message to the user. */
@Component({ selector: "z" })
export class Zeta {
  a = 1;
}

/**
 * Kappa shows a message to the user.
 */
@Component({
  selector: 'k-panel',
  template: '<ng-content></ng-content>',
})
export class Kappa {
  b = 2;
}

export class Lambda {
  /** The caption of the pane. */
  @Input() caption: string;
  renderPane() {
    return this.caption;
  }
}
EOF2
q()  { "$BIN" "$T/lib" --for="$1" --no-cache --legend=compact 2>"$T/err"; }

out="$( q 'message user' )"
for n in Alpha:Alpha Beta:Beta gamma:Gamma Delta:Delta Zeta:Zeta Kappa:Kappa; do
  name="${n%%:*}"; word="${n##*:}"
  has "(1,4) --for 'message user' finds $name with its doc" "n=\"$name\"[^>]*><doc>$word shows a message to the user" "$out"
done

sigs="$( "$BIN" "$T/lib" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' )"
has   "(2) a doc above a multi-line #[derive( .. )]"    'n="Epsilon"[^>]*><doc>Epsilon keeps the window layout' "$sigs"
has   "(2) a doc above two attributes"                   'n="Eta"[^>]*><doc>Eta keeps the window layout'         "$sigs"
has   "(3) a doc between two attributes"                 'n="Theta"[^>]*><doc>Theta keeps the window layout'     "$sigs"
has   "(3) the comment-first order still works"          'n="Delta"[^>]*><doc>Delta shows'                        "$sigs"
has   "(5) the documented fn keeps its doc"              'n="iota"[^>]*><doc>Iota counts the window panes'       "$sigs"
has   "(5) the undocumented struct is listed"            'n="Omicron"'                                            "$sigs"
hasnt "(5) an attribute under a closing brace takes no doc from the fn above" 'n="Omicron"[^>]*><doc>'           "$sigs"
has   "(5) the method under a decorated property is listed" 'n="renderPane"'                                      "$sigs"
hasnt "(5) a method under a decorated property takes no doc from it"         'n="renderPane"[^>]*><doc>'          "$sigs"

has   "(7) a doc above two attributes on one line"      'n="Rho"[^>]*><doc>Rho keeps the window layout'         "$sigs"
has   "(7) a doc above an attribute with a trailing comment" 'n="Sigma"[^>]*><doc>Sigma keeps the window layout' "$sigs"
has   "(7) a plain comment between attributes is read past" 'n="Tau"[^>]*><doc>Tau keeps the window layout'      "$sigs"

mkdir -p "$T/long"
{
  echo '/// Upsilon is documented above a long run.'
  for _ in $( seq 1 70 ); do echo '#[allow(dead_code)]'; done
  echo 'pub fn upsilon() -> u32 {'
  echo '    let width = 3;'
  echo '    width + 1'
  echo '}'
} > "$T/long/long.rs"
cc="$( "$BIN" "$T/long" --comment-coherence --no-cache --legend=compact 2>"$T/err" )"
has   "(8) a run past the scan limit is disclosed"      '<comment_coherence [^>]*decorator_cut="1"'              "$cc"
has   "(8) and not counted as no comment"               '<comment_coherence [^>]*no_comment="0"'                 "$cc"

mkdir -p "$T/langs"
cat > "$T/langs/a.cpp" <<'EOF2'
/// Doc of cppPlain.
int cppPlain( int b )
{
    return b;
}

/// Doc of cppNodiscard.
[[nodiscard]]
int cppNodiscard( int b )
{
    return b;
}

// Section note about the macros.
SOME_MACRO(x)
int cppAfterMacro( int b )
{
    return b;
}
EOF2
cat > "$T/langs/b.c" <<'EOF2'
/* Doc of cPlain. */
int cPlain( int b )
{
    return b;
}

/* Section note about the macros. */
SOME_MACRO(x)
#define C_AFTER_MACRO( b ) ( ( b ) + 1 )
EOF2
cat > "$T/langs/c.cs" <<'EOF2'
/// <summary>Doc of CsClass.</summary>
[Serializable]
public class CsClass {
    /// <summary>Doc of CsMethod.</summary>
    [HttpGet]
    [Route("x")]
    public int CsMethod( int a ) {
        return a;
    }
}
EOF2
cat > "$T/langs/JClass.java" <<'EOF2'
/** Doc of JClass. */
@Entity
@Table(name = "x")
public class JClass {
    /** Doc of jMethod. */
    @Override
    public int jMethod( int a ) {
        return a;
    }
}
EOF2
cat > "$T/langs/d.kt" <<'EOF2'
/** Doc of kTop. */
@Composable
fun kTop( a: Int ): Int {
    return a
}
EOF2
cat > "$T/langs/e.dart" <<'EOF2'
class DClass {
  /// Doc of dMethod.
  @override
  int dMethod( int a ) {
    return a;
  }
}
EOF2
cat > "$T/langs/f.js" <<'EOF2'
/** Doc of JsClass. */
@customElement("x")
export class JsClass {
  a = 1;
}
EOF2
langs="$( "$BIN" "$T/langs" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' )"
for n in cppPlain cppNodiscard cPlain CsClass CsMethod JClass jMethod kTop dMethod JsClass; do
  has "(9) $n shows its doc" "n=\"$n\"[^>]*><doc>[^/]*Doc of $n" "$langs"
done
for n in cppAfterMacro C_AFTER_MACRO; do
  has   "(10) $n is listed"                                        "n=\"$n\""             "$langs"
  hasnt "(10) $n takes no doc from above the bare macro line"       "n=\"$n\"[^>]*><doc>" "$langs"
done

mkdir -p "$T/attr"
cat > "$T/attr/attr.rs" <<'EOF2'
/// Phi keeps the window layout.
#[derive(Quokka, Wombat)]
pub struct Phi {
    pub width: u32,
}

#[derive(Quokka, Wombat)]
pub struct Chi {
    pub width: u32,
}
EOF2
rows() { "$BIN" "$T/attr" --for="$1" --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' | grep -E '^<d [^>]*n="(Phi|Chi)"'; }
has   "(11) the doc words find the type"                '<d [^>]*n="Phi"'            "$( rows 'window layout' )"
hasnt "(11) an attribute word finds neither type"       '<d [^>]*n="(Phi|Chi)"'      "$( rows 'quokka wombat' )"

q 'message user' > "$T/a.xml"; q 'message user' > "$T/b.xml"
if cmp -s "$T/a.xml" "$T/b.xml"; then ok "(6) deterministic"; else bad "(6) two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
  if xmllint --noout "$T/a.xml" 2>/dev/null; then ok "(6) well-formed"; else bad "(6) xmllint rejects the output"; fi
fi

if [ "$fails" -eq 0 ]; then echo "doc1031check: PASS"; else echo "doc1031check: FAIL ($fails)"; exit 1; fi
