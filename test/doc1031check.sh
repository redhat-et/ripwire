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
#   (12) an attribute is read as code: a blank line in it, a bracket in a string, a template string or a comment, and a note
#        after its last line do not hide the doc above it
#   (13) and a longer look up takes no doc from another item: a blank line outside the brackets ends the run, a call that
#        ends in `)` is no attribute, nor is a decorated property initialized over several lines
#   (14) a long call above a def is code, so the limit hides no doc there: it counts in no_comment=, not decorator_cut=
#   (15) CodeRabbit round 2: nested Rust block comments, Rust raw strings, `@$name`, Dart `@A<T>()`, a code line between block
#        comments, and --clones over a line of 200000 decorators (a loop, not a recursion: no stack overflow)
#   (16) CodeRabbit #1062: `@(expr)`, blanks before a decorator's arguments, code after a `*/` (a Rust nested close is not), an
#        oversized attribute line is a cut scan, and a cut scan reaches --pack-signatures, --for, --for json and the LSP hover
#   (17) CodeRabbit #1068: a raw string's brackets settle nothing (the cut is still said), an ordinary block comment over
#        several lines between attributes is read past, a cut scan takes no comment from inside the run, a code line ending
#        in `*/` is no doc, code after a Rust nested comment's outer close is code, and --from-trace says why docs_dropped=
#   (18) CodeRabbit #1068 round 3: an oversized line inside a block comment between attributes is a cut scan, a block
#        comment whose closing line does not start with `*` is read past, and a raw string closed by `"b"#` keeps the cut
#   (19) CodeRabbit #1068 round 4: a `*`-led code line above a decorator (a generator method `*previous() { .. }`) is code,
#        so the doc above it is not given to the decorated method below; a `/** .. */` doc ending ` */` above one still is
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "doc1031check: no binary at $BIN"; exit 1; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" doc1031check   # a binary that cannot run fails every arm: stop before them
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
# the search's exit status is kept: a failed run (empty output) must not pass the negative arm; a completed one with no rows does
rows() { "$BIN" "$T/attr" --for="$1" --no-cache --legend=compact >"$T/rows.out" 2>"$T/err"; echo "$?" >"$T/rows.rc"; sed 's/<d /\n<d /g' "$T/rows.out" | grep -E '^<d [^>]*n="(Phi|Chi)"'; }
rowsRan() { if [ "$( cat "$T/rows.rc" )" = 0 ]; then ok "(11) premise: the '$1' search completed"; else bad "(11) the '$1' search failed (exit $( cat "$T/rows.rc" ))"; fi; }
r11="$( rows 'window layout' )"; rowsRan 'window layout'
has   "(11) the doc words find the type"                '<d [^>]*n="Phi"'            "$r11"
r11="$( rows 'quokka wombat' )"; rowsRan 'quokka wombat'
hasnt "(11) an attribute word finds neither type"       '<d [^>]*n="(Phi|Chi)"'      "$r11"

mkdir -p "$T/lexed"
cat > "$T/lexed/a.rs" <<'EOF2'
/// Doc of BlankInside.
#[derive(
    Clone,

    Debug,
)]
pub struct BlankInside { pub a: u32 }

/// Doc of CloseInString.
#[cfg(feature = "a)b")]
pub struct CloseInString { pub a: u32 }

/// Doc of OpenInString.
#[doc = "see [x"]
pub struct OpenInString { pub a: u32 }

/// Doc of NoteAfterLast.
#[derive(
    Clone, // a note with a bracket (
)] // note
pub struct NoteAfterLast { pub a: u32 }

/// Doc of CharAndLifetime.
#[rule(
    '(', '\\'', &'a str,
)]
pub struct CharAndLifetime { pub a: u32 }

/// Not the doc of BlankOutside.

#[derive(Clone)]
pub struct BlankOutside { pub a: u32 }
EOF2
cat > "$T/lexed/b.ts" <<'EOF2'
/** Doc of BlankStyles. */
@Component({
  selector: 'app-card',
  styles: [`
    .card { color: red; }

    @media (max-width: 10px) {
      .title { color: blue; }
    }
  `],
})
export class BlankStyles { a = 1; }

/** Doc of Smiley. */
@Component({
  selector: 'app-smile',
  template: '<p>Hello :)</p>',
})
export class Smiley { a = 1; }

/** Doc of Template. */
@Component({
  template: `
    <p>1) don't link //here</p>
  `,
})
export class Template { a = 1; }

/** Not the doc of afterCall. */
register({
  a: 1,

})
function afterCall() { return 1; }

export class Holder {
  /** Not the doc of afterProperty. */
  @Output() change = make(
    1,
  )
  afterProperty() { return 1; }
}
EOF2
lexed="$( "$BIN" "$T/lexed" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' )"
for n in BlankInside CloseInString OpenInString NoteAfterLast CharAndLifetime BlankStyles Smiley Template; do
  has "(12) $n shows its doc" "n=\"$n\"[^>]*><doc>Doc of $n" "$lexed"
done
for n in BlankOutside afterCall afterProperty; do
  has   "(13) $n is listed"                          "n=\"([^\"]*\\.)?$n\""             "$lexed"
  hasnt "(13) $n takes no doc from the item above"   "n=\"([^\"]*\\.)?$n\"[^>]*><doc>" "$lexed"
done

mkdir -p "$T/call"
{
  for i in $( seq 1 70 ); do echo "const before$i = $i;"; done
  echo 'register({'
  for i in $( seq 1 30 ); do echo "  key$i: [$i],"; done
  echo '})'
  echo 'function afterCallInLongFile() {'
  echo '  const width = 3;'
  echo '  return width + 1;'
  echo '}'
} > "$T/call/call.ts"
cl="$( "$BIN" "$T/call" --comment-coherence --no-cache --legend=compact 2>"$T/err" )"
has   "(14) a def under a call counts as no comment"  '<comment_coherence [^>]*no_comment="1"'   "$cl"
hasnt "(14) and not as a cut scan"                    '<comment_coherence [^>]*decorator_cut='   "$cl"

# (15) CodeRabbit #1033, round 2. Read past, doc shown: a nested Rust block comment inside an attribute, a Rust raw string
# ending in a backslash, a `$`-led TS decorator name, a Dart annotation with type arguments. No doc taken from another item:
# a line holding code between two block comments ends the run (its comment is that item's). Many attributes on one line
# are read in a loop, not a recursion: a long line of them does not exhaust the stack.
mkdir -p "$T/cr2"
cat > "$T/cr2/cr2.rs" <<'EOF2'
/// Doc of NestedCfg.
#[cfg(any(/* outer /* inner */ ) */ unix))]
pub struct NestedCfg {
    pub width: u32,
}

/// Doc of RawDoc.
#[doc = r"C:\"]
pub struct RawDoc {
    pub width: u32,
}

/// Doc of RawHash.
#[doc = r#"a "quoted" ) word"#]
pub struct RawHash {
    pub width: u32,
}

/// The quota setting.
#[allow(dead_code)]
/* before */ const LIMIT: u32 = 1; /* after */
#[inline]
pub fn quota_reader() -> u32 {
    LIMIT
}
EOF2
cat > "$T/cr2/cr2.ts" <<'EOF2'
/** Doc of DollarHost. */
@$memo()
export class DollarHost {
  width = 1;
}
EOF2
cat > "$T/cr2/cr2.dart" <<'EOF2'
/// Doc of GenericNote.
@Annotation<String>()
class GenericNote {
  int width = 1;
}
EOF2
{
  echo '/// Doc of ManyAttrs.'
  printf '#[a] %.0s' $( seq 1 100 ); echo
  echo 'pub struct ManyAttrs {'
  echo '    pub width: u32,'
  echo '}'
} > "$T/cr2/many.rs"
cr2="$( "$BIN" "$T/cr2" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' )"
for n in NestedCfg RawDoc RawHash DollarHost GenericNote ManyAttrs; do
  has "(15) $n shows its doc" "n=\"([^\"]*\\.)?$n\"[^>]*><doc>Doc of $n" "$cr2"
done
has   "(15) the def under a code-holding comment line is listed"   'n="quota_reader"'            "$cr2"
hasnt "(15) and takes no doc from the item above that line"        'n="quota_reader"[^>]*><doc>' "$cr2"
has   "(15) the code-holding line's own item keeps its doc"        'n="LIMIT"[^>]*><doc>The quota setting' "$cr2"
# Two cloned functions, each under a line of 200000 decorators: --clones reads each member's decorator line (cloneidiom.h
# decoratedDefinition, no length cap). Read recursively, two frames an attribute, that overflowed the stack (exit 139 on the
# PR's first form); read in a loop it finds the one clone group main finds.
mkdir -p "$T/deep"
for f in a b; do
  { yes '@a' | head -n 200000 | tr '\n' ' '; echo
    echo "export function fn_$f(v: number, w: string): number {"
    for i in $( seq 1 25 ); do echo "  const v$i = (v + $i) * 3 - Math.floor(v / $(( i + 1 ))) + w.length;"; done
    echo '  return v25;'; echo '}'; } > "$T/deep/deep_$f.ts"
done
deep="$( "$BIN" "$T/deep" --clones --no-cache 2>"$T/err" )"; deeprc=$?
if [ "$deeprc" -eq 0 ]; then ok "(15) --clones over a line of 200000 decorators: exit 0"; else bad "(15) --clones exit $deeprc over a line of 200000 decorators"; fi
has   "(15) and it finds the clone pair under those lines"          '<clones [^>]* groups="1"'   "$deep"

# (16) CodeRabbit #1062, round 3. `@(expr)` is a TypeScript decorator; blanks may separate a decorator's name (or Dart type
# arguments) from its argument list; a line that closes a block comment and then holds code is code (its comment is that
# item's), while a standalone `*/` and a Rust nested comment's inner close are not; an oversized attribute line directly above
# a def is a cut scan (decorator_cut=), an oversized code line is not; a scan cut reaches the surfaces that print docs as
# docs_dropped= (a shown row whose doc was not printed). Premise: every row the arms look for must be listed.
mkdir -p "$T/cr3"
cat > "$T/cr3/cr3.ts" <<'EOF3'
/** Doc of ParenDec. */
@(memo)
export class ParenDec {
  width = 1;
}

/** Doc of SpacedDec. */
@Component ({ selector: 'x' })
export class SpacedDec {
  width = 1;
}

export class SpacedHolder {
  /** Not the doc of afterSpacedProperty. */
  @Input () caption: string;
  afterSpacedProperty() { return 1; }
}
EOF3
cat > "$T/cr3/cr3.dart" <<'EOF3'
class SpacedHost {
  /// Doc of spacedGeneric.
  @Annotation<String> ('x')
  int spacedGeneric( int a ) {
    return a;
  }
}
EOF3
cat > "$T/cr3/cr3.rs" <<'EOF3'
/* Documentation for CLOSE_X
 */ const CLOSE_X: u32 = 1;
#[inline]
pub fn close_target() -> u32 {
    CLOSE_X
}

/* outer note /* inner
 */ still the outer note */
#[inline]
pub fn nested_close_target() -> u32 {
    2
}
EOF3
cr3="$( "$BIN" "$T/cr3" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' )"
for n in ParenDec SpacedDec spacedGeneric; do
  has "(16) $n shows its doc" "n=\"([^\"]*\\.)?$n\"[^>]*><doc>Doc of $n" "$cr3"
done
for n in afterSpacedProperty close_target nested_close_target; do
  has "(16) $n is listed" "n=\"([^\"]*\\.)?$n\"" "$cr3"
done
hasnt "(16) a decorated property with a spaced argument list gives no doc to the method below" 'n="([^"]*\.)?afterSpacedProperty"[^>]*><doc>' "$cr3"
hasnt "(16) code after a block-comment close ends the run: no doc from CLOSE_X"                   'n="close_target"[^>]*><doc>'                     "$cr3"
has   "(16) a nested comment's inner close is still comment: the outer comment is read"          'n="nested_close_target"[^>]*><doc>[^<]*still the outer note' "$cr3"

wide="$( printf 'w%.0s' $( seq 1 600 ) )"
mkdir -p "$T/bigattr" "$T/bigcode"
printf '/// Doc of big_attr.\n#[doc = "%s"]\npub fn big_attr() -> u32 {\n    let width = 3;\n    width + 1\n}\n' "$wide" > "$T/bigattr/a.rs"
printf '/// Doc of the wide constant.\nconst WIDE: &str = "%s";\npub fn big_code() -> u32 {\n    let width = 3;\n    width + 1\n}\n' "$wide" > "$T/bigcode/a.rs"
ba="$( "$BIN" "$T/bigattr" --comment-coherence --no-cache --legend=compact 2>"$T/err" )"
bc="$( "$BIN" "$T/bigcode" --comment-coherence --no-cache --legend=compact 2>"$T/err" )"
has   "(16) premise: the oversized-attribute fixture is scanned"          '<comment_coherence '                       "$ba"
has   "(16) an oversized attribute line above a def is a cut scan"         '<comment_coherence [^>]*decorator_cut="1"' "$ba"
has   "(16) and not counted as no comment"                                 '<comment_coherence [^>]*no_comment="0"'   "$ba"
has   "(16) an oversized code line above a def still counts as no comment" '<comment_coherence [^>]*no_comment="1"'   "$bc"
hasnt "(16) and not as a cut scan"                                         '<comment_coherence [^>]*decorator_cut='   "$bc"

# the 70-attribute fixture of arm (8): its doc was not looked for, and every surface that prints docs says so
ps="$( "$BIN" "$T/long" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" )"
fx="$( "$BIN" "$T/long" --for='upsilon width' --no-cache --legend=compact 2>"$T/err" )"
fj="$( "$BIN" "$T/long" --for='upsilon width' --json --no-cache 2>"$T/err" )"
has   "(16) premise: --pack-signatures lists upsilon"                  'n="upsilon"'                 "$ps"
has   "(16) --pack-signatures discloses the scan cut as docs_dropped=" '<sigs[^>]* docs_dropped="1"' "$ps"
has   "(16) premise: --for lists upsilon"                              'n="upsilon"'                 "$fx"
has   "(16) --for discloses the scan cut as docs_dropped="             '<sigs[^>]* docs_dropped="1"' "$fx"
has   "(16) premise: --for json lists upsilon"                         '"upsilon"'                   "$fj"
has   "(16) --for json discloses the scan cut as docs_dropped"         '"docs_dropped":1'            "$fj"
# LSP hover: the same scan cut is said in the hover text, not left as a def without a doc
msg(){ printf 'Content-Length: %d\r\n\r\n%s' "${#1}" "$1"; }
uriLong="file://$T/long/long.rs"
{
  msg "{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"initialize\",\"params\":{\"rootUri\":\"file://$T/long\",\"capabilities\":{}}}"
  msg "{\"jsonrpc\":\"2.0\",\"method\":\"initialized\",\"params\":{}}"
  msg "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/didOpen\",\"params\":{\"textDocument\":{\"uri\":\"$uriLong\",\"languageId\":\"rust\",\"version\":1,\"text\":\"\"}}}"
  msg "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"textDocument/hover\",\"params\":{\"textDocument\":{\"uri\":\"$uriLong\"},\"position\":{\"line\":71,\"character\":8}}}"
  msg "{\"jsonrpc\":\"2.0\",\"id\":99,\"method\":\"shutdown\"}"
  msg "{\"jsonrpc\":\"2.0\",\"method\":\"exit\"}"
} > "$T/dialog"
hov="$( cd "$T/long" && "$BIN" --lsp < "$T/dialog" 2>"$T/err" )"
has   "(16) premise: the hover answers for upsilon"         '"id":5,"result":\{[^}]*upsilon'   "$hov"
has   "(16) the hover says the attribute run was not read past" 'attribute run above is longer than the scan limit' "$hov"

# (17) CodeRabbit #1068. A raw string over several lines may hold brackets: they are no evidence the lines above are code, so
# a limit reached inside it is still a cut scan. A block comment over several lines between two attributes is read past
# like a one-line one (a doc comment there still wins, arm 3). A cut scan reads no comment from inside the run. A code
# line that ends in `*/` is that code's, not the doc of the item below the attributes. In Rust, code after the outer
# close of a nested comment is code. --from-trace says docs_dropped= also counts a doc that was not looked for.
mkdir -p "$T/cr4raw" "$T/cr4cut" "$T/cr4"
{
  echo '/// Doc of raw_paren.'
  echo '#[custom(r#"'
  for i in $( seq 1 62 ); do echo "payload line $i"; done
  echo 'payload ((( line'
  echo '"#)]'
  echo 'pub fn raw_paren() -> u32 {'
  echo '    let width = 3;'
  echo '    width + 1'
  echo '}'
} > "$T/cr4raw/raw.rs"
{
  echo '/// Doc of cut_inner.'
  echo '#[derive(Clone)]'
  echo '// innernote between the attributes'
  for _ in $( seq 1 64 ); do echo '#[allow(dead_code)]'; done
  echo 'pub fn cut_inner() -> u32 {'
  echo '    let width = 3;'
  echo '    width + 1'
  echo '}'
} > "$T/cr4cut/cut.rs"
cat > "$T/cr4/cr4.rs" <<'EOF4'
/// Doc of MultiNote.
#[derive(Clone)]
/* explanation
 * continued
 */
#[repr(C)]
pub struct MultiNote {
    pub width: u32,
}

const BELONGS: u8 = 1; /* belongs to BELONGS */
#[derive(Clone)]
pub struct AfterCodeComment {
    pub width: u32,
}

/* Alpha docs /* inner
 */ still outer */ const NESTED_X: u32 = 1;
#[inline]
pub fn after_nested_code() -> u32 {
    NESTED_X
}
EOF4
rw4="$( "$BIN" "$T/cr4raw" --comment-coherence --no-cache --legend=compact 2>"$T/err" )"
has   "(17) premise: the raw-string fixture is scanned"                           '<comment_coherence '                       "$rw4"
has   "(17) a limit inside a raw string holding brackets is a cut scan"           '<comment_coherence [^>]*decorator_cut="1"' "$rw4"
has   "(17) and not counted as no comment"                                        '<comment_coherence [^>]*no_comment="0"'   "$rw4"
cu4="$( "$BIN" "$T/cr4cut" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' )"
cc4="$( "$BIN" "$T/cr4cut" --comment-coherence --no-cache --legend=compact 2>"$T/err" )"
has   "(17) premise: cut_inner is listed"                                         'n="cut_inner"'                             "$cu4"
hasnt "(17) a cut scan takes no comment from inside the run as the doc"           'n="cut_inner"[^>]*><doc>'                  "$cu4"
has   "(17) and says the scan was cut (docs_dropped=)"                            '<sigs[^>]* docs_dropped="1"'               "$cu4"
has   "(17) --comment-coherence counts it as a cut scan"                          '<comment_coherence [^>]*decorator_cut="1"' "$cc4"
c4="$( "$BIN" "$T/cr4" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' )"
for n in MultiNote AfterCodeComment after_nested_code; do
  has "(17) premise: $n is listed" "n=\"$n\"" "$c4"
done
has   "(17) a block comment over several lines between attributes is read past"  'n="MultiNote"[^>]*><doc>Doc of MultiNote' "$c4"
hasnt "(17) a code line ending in a block comment is no doc"                      'n="AfterCodeComment"[^>]*><doc>'           "$c4"
hasnt "(17) code after a nested comment's outer close ends the run"               'n="after_nested_code"[^>]*><doc>'          "$c4"
mf4="$( printf 'thread main panicked at src/x\n  at upsilon (long.rs:72)\n' > "$T/trace.txt"; "$BIN" "$T/long" --from-trace="$T/trace.txt" --no-cache --legend=compact 2>"$T/err" )"
has   "(17) premise: --from-trace lists upsilon with docs_dropped="               '<sigs[^>]* docs_dropped="1"'               "$mf4"
has   "(17) --from-trace says docs_dropped= also counts a doc not looked for"     'docs_dropped also counts rows whose attribute run' "$mf4"

# (18) CodeRabbit #1068 round 3. The byte limit holds inside a block comment between attributes too: a line over it ends the
# scan as a cut, as it does outside one. A block comment whose closing line is `   continued */` (no leading `*`) is read past
# like one whose closing line is ` */`; a one-line `/** doc */` between attributes is still a doc. A raw string's closing line
# `a "b"#)]` pairs its quotes on the line, but the `"#` closes the raw string: its brackets settle nothing either.
mkdir -p "$T/cr5wide" "$T/cr5raw" "$T/cr5"
printf '/// Doc of wide_note.\n#[inline]\n/* explanation\n%s\n */\n#[must_use]\npub fn wide_note() -> u32 {\n    let width = 3;\n    width + 1\n}\n' "$wide" > "$T/cr5wide/w.rs"
{
  echo '/// Doc of raw_quoted.'
  echo '#[custom(r#"'
  for i in $( seq 1 62 ); do echo "payload line $i"; done
  echo 'payload ((( line'
  echo 'a "b"#)]'
  echo 'pub fn raw_quoted() -> u32 {'
  echo '    let width = 3;'
  echo '    width + 1'
  echo '}'
} > "$T/cr5raw/raw.rs"
{
  echo '/// Doc of ClosingNote.'
  echo '#[derive(Clone)]'
  echo '/* explanation'
  echo '   continued */'
  echo '#[repr(C)]'
  echo 'pub struct ClosingNote {'
  echo '    pub width: u32,'
  echo '}'
} > "$T/cr5/cr5.rs"
{
  for i in $( seq 1 70 ); do echo "// filler line $i"; done
  echo ''
  echo '#[derive(Clone)]'
  echo '/** Doc of LateDoc. */'
  echo '#[repr(C)]'
  echo 'pub struct LateDoc {'
  echo '    pub width: u32,'
  echo '}'
} > "$T/cr5/late.rs"
cw5="$( "$BIN" "$T/cr5wide" --comment-coherence --no-cache --legend=compact 2>"$T/err" )"
has   "(18) premise: the wide-comment fixture is scanned"                         '<comment_coherence '                       "$cw5"
has   "(18) an oversized line inside a block comment between attributes is a cut" '<comment_coherence [^>]*decorator_cut="1"' "$cw5"
rw5="$( "$BIN" "$T/cr5raw" --comment-coherence --no-cache --legend=compact 2>"$T/err" )"
has   "(18) premise: the quoted raw-string fixture is scanned"                    '<comment_coherence '                       "$rw5"
has   "(18) a raw string closed by \"b\"# with brackets inside is a cut scan"     '<comment_coherence [^>]*decorator_cut="1"' "$rw5"
has   "(18) and not counted as no comment"                                        '<comment_coherence [^>]*no_comment="0"'   "$rw5"
c5="$( "$BIN" "$T/cr5" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' )"
for n in ClosingNote LateDoc; do
  has "(18) premise: $n is listed" "n=\"$n\"" "$c5"
done
has   "(18) a block comment whose closing line has no leading * is read past"    'n="ClosingNote"[^>]*><doc>Doc of ClosingNote' "$c5"
has   "(18) a one-line /** doc */ between attributes is still the doc"            'n="LateDoc"[^>]*><doc>Doc of LateDoc'         "$c5"

# (19) CodeRabbit #1068 round 4. A line that starts with `*` above a decorator is the end of a doc comment only when a `/*`
# above it closes exactly at its `*/`. A TypeScript generator method `*previous() { yield 1; }` is code: the doc above it is
# previous's, and the method under `@memo` below it has none. A `/** .. */` over several lines above `@memo` is still its doc.
mkdir -p "$T/cr6"
cat > "$T/cr6/walker.ts" <<'EOF6'
export class Walker {
  /** Source method documentation. */
  *previous() { yield 1; }
  @memo
  next() { return 2; }
}

export class Stepper {
  /**
   * Doc of advance.
   */
  @memo
  advance() { return 3; }
}
EOF6
c6="$( "$BIN" "$T/cr6" --pack-signatures --top-k=200 --no-cache --legend=compact 2>"$T/err" | sed 's/<d /\n<d /g' )"
for n in Walker.previous Walker.next Stepper.advance; do
  has "(19) premise: $n is listed" "n=\"$n\"" "$c6"
done
has   "(19) the generator method keeps its own doc"                         'n="Walker.previous"[^>]*><doc>Source method documentation' "$c6"
hasnt "(19) a generator method line above a decorator is code: next has no doc" 'n="Walker.next"[^>]*><doc>'                          "$c6"
has   "(19) a /** .. */ doc over several lines above a decorator is still read" 'n="Stepper.advance"[^>]*><doc>Doc of advance'       "$c6"

q 'message user' > "$T/a.xml"; q 'message user' > "$T/b.xml"
if cmp -s "$T/a.xml" "$T/b.xml"; then ok "(6) deterministic"; else bad "(6) two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
  if xmllint --noout "$T/a.xml" 2>/dev/null; then ok "(6) well-formed"; else bad "(6) xmllint rejects the output"; fi
else
  echo "  SKIP (6) no xmllint on this host: well-formedness not checked"
fi

if [ "$fails" -eq 0 ]; then echo "doc1031check: PASS"; else echo "doc1031check: FAIL ($fails)"; exit 1; fi
