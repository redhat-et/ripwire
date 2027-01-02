#!/usr/bin/env bash
# qdprecisioncheck.sh — QD-PRECISION: two places --quality-delta misfired on an L4 multi-file session (04-py-crg-multi, 0.7.1).
#
# (1) VERBOSITY-DOCSTRINGS. The verbosity kind counts CODE lines (quality.h codeLinesInBody), but a Python docstring read as code:
#     list_graph_stats gated at bar 60 and the agent cut its docstring 79 -> 62 lines to clear it. Documentation is now left out in
#     every language the kind measures. PARITY MATRIX (V): one function per language, its body holding a 12-line documentation
#     block in that language's own forms (a Python docstring and a nested def's; JSDoc / KDoc / PHPDoc / Doxygen `/** */`; rustdoc
#     `///` and `//!`; `///` in C++, CUDA, Metal, Swift, C# and Dart; Go `//`; Ruby `#` and `=begin`; Lua `---` and `--[[ ]]`;
#     GDScript `##`; Bash `#`; Clojure's docstring and `;;`), grown from 5 to 70 statements; the row's was=/now= must be the code
#     lines exactly. (VN) a string that is NOT a docstring (an assignment's value, a call argument, a string after a statement)
#     still counts as code. (VQ) a bracket inside a quoted default (`def f(x="(")`) does not hold the header open: the docstring
#     after it is left out, and a docstring-only edit makes no row.
# (2) WRAPPER-FAMILY. Adding one parameter to one `@mcp.tool()` forwarder made six GATING duplication rows against its sibling
#     forwarders (sim 80-93): the shared text was the signature, the forwarded arguments and two calls to existing helpers. A group
#     of DECORATED THIN FORWARDERS to different targets (cloneidiom.h) is now minor, why="thin forwarders, different targets":
#       (WP) Python `@mcp.tool()`, TS `@Get()` (NestJS), Java `@GetMapping` (Spring), C++ `UFUNCTION()` (a registration macro)
#            -> the new row is minor, does not gate, carries the why=
#       (WN1) two decorated forwarders to the SAME target (a copy that changed an argument) -> GATES
#       (WN2) the same forwarders with no decorator -> GATES
#       (WN3) decorated, but a body holds an `if` -> GATES
#       (WN4) decorated, but the forwarded call is a builtin / library function, not one this repo defines -> GATES
#       (WN5) decorated, one call whose closure argument holds statements (a loom-style test body) -> GATES
#       (WN6) decorated TS forwarders whose argument is `limit = 5` (an assignment there, not a keyword argument) -> GATES
#     (L) a document with the why= defines it (full legend); one without carries no forwarder sentence
# (C) PREMISE COUNT — every arm found its row; a missing row would pass a "gates"/"minor" arm vacuously.
# Red-before: on a binary without the change every (V) arm but the C family's FAILs (now= holds the doc lines) and every (WP) arm
# gates (FAIL). Guard-off: the callee-subset refusal removed -> WN1 FAILS; the decorator test removed -> WN2 FAILS; the control-word
# list emptied -> WN3 FAILS; the in-repo test removed -> WN4 FAILS; braces allowed in arguments -> WN5 FAILS;
# `name=value` read as a keyword argument in every language -> WN6 FAILS.
#
# Usage:  bash test/qdprecisioncheck.sh [BIN]

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
export HOME="$TMP/home" TMPDIR="$TMP"; mkdir -p "$HOME"
fail=0; seen=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qdprecisioncheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "git required"; exit 2; }

# ── fixtures (written here, never committed: the forwarder families are clones on purpose) ──────────────────────────────────────
rep(){ local n="$1" fmt="$2" i; for (( i = 1; i <= n; i++ )); do printf "$fmt" "$i"; done; }   # rep N FORMAT: FORMAT with %s = 1..N
DOC=12   # documentation lines in every (V) body

# vfile <lang> <statements>: one function per language; prints the file. Code lines = header + statements + footer (see vcode).
vfile()
{
    local n="$2"
    case $1 in
        py)  printf 'def grow(x):\n    """Grow x.\n\n'; rep 9 '    Doc line %s.\n'; printf '    """\n'; rep "$n" '    x = x + %s\n'; printf '    return x\n';;
        py2) printf 'def grow2(x):\n    # a comment line\n    """Grow x twice.\n'; rep 4 '    Doc %s.\n'; printf '    """\n'
             printf '    def inner(y):\n        """Inner doc.\n'; rep 4 '        Inner %s.\n'; printf '        """\n        return y\n'
             rep "$n" '    x = inner(x) + %s\n'; printf '    return x\n';;
        ts|js) printf 'function grow(x) {\n  /**\n'; rep 10 '   * Doc line %s.\n'; printf '   */\n'; rep "$n" '  x = x + %s;\n'; printf '  return x;\n}\n';;
        rs)  printf 'fn grow(mut x: i32) -> i32 {\n'; rep 6 '    //! Inner doc %s.\n'; rep 6 '    /// Doc %s.\n'; rep "$n" '    x = x + %s;\n'; printf '    x\n}\n';;
        cpp|cu|metal|c|m) printf 'int grow(int x)\n{\n    /**\n'; rep 5 '     * Doc %s.\n'; printf '     */\n'; rep 5 '    /// Doc %s.\n'; printf '    /*! one */\n'
             rep "$n" '    x = x + %s;\n'; printf '    return x;\n}\n';;
        go)  printf 'package g\n\nfunc grow(x int) int {\n'; rep 12 '\t// Doc %s.\n'; rep "$n" '\tx = x + %s\n'; printf '\treturn x\n}\n';;
        java) printf 'class G {\n    int grow(int x) {\n        /**\n'; rep 10 '         * Doc %s.\n'; printf '         */\n'; rep "$n" '        x = x + %s;\n'; printf '        return x;\n    }\n}\n';;
        kt)  printf 'fun grow(x0: Int): Int {\n    var x = x0\n    /**\n'; rep 10 '     * Doc %s.\n'; printf '     */\n'; rep "$n" '    x = x + %s\n'; printf '    return x\n}\n';;
        swift) printf 'func grow(_ x0: Int) -> Int {\n    var x = x0\n'; rep 12 '    /// Doc %s.\n'; rep "$n" '    x = x + %s\n'; printf '    return x\n}\n';;
        cs)  printf 'class G {\n    int Grow(int x) {\n'; rep 12 '        /// <para>Doc %s.</para>\n'; rep "$n" '        x = x + %s;\n'; printf '        return x;\n    }\n}\n';;
        dart) printf 'int grow(int x) {\n'; rep 12 '  /// Doc %s.\n'; rep "$n" '  x = x + %s;\n'; printf '  return x;\n}\n';;
        php) printf '<?php\nfunction grow($x) {\n    /**\n'; rep 10 '     * Doc %s.\n'; printf '     */\n'; rep "$n" '    $x = $x + %s;\n'; printf '    return $x;\n}\n';;
        rb)  printf 'def grow(x)\n'; rep 4 '  # Doc %s.\n'; printf '=begin\n'; rep 6 'Block doc %s.\n'; printf '=end\n'; rep "$n" '  x = x + %s\n'; printf '  x\nend\n';;
        lua) printf 'function grow(x)\n'; rep 4 '  --- Doc %s.\n'; printf '  --[[\n'; rep 6 '  Long doc %s.\n'; printf '  ]]\n'; rep "$n" '  x = x + %s\n'; printf '  return x\nend\n';;
        gd)  printf 'func grow(x):\n'; rep 12 '\t## Doc %s.\n'; rep "$n" '\tx = x + %s\n'; printf '\treturn x\n';;
        sh)  printf 'grow() {\n'; rep 12 '  # Doc %s.\n'; rep "$n" '  x=$(( x + %s ))\n'; printf '  echo "$x"\n}\n';;
        clj) printf '(ns g.core)\n\n(defn grow\n  "Grow x.\n'; rep 8 '  Doc %s.\n'; printf '  End."\n  [x]\n'; rep 2 '  ;; Comment %s.\n'; rep "$n" '  (println x %s)\n'; printf '  x)\n';;
        *)   echo "vfile: no fixture for language '$1'" >&2; return 1;;
    esac
}
# vcode <lang> <statements>: the code lines vfile's function holds (header + statements + footer), docs and comments left out
vcode()
{
    case $1 in
        py)  echo $(( 1 + $2 + 1 ));;
        py2) echo $(( 1 + 2 + $2 + 1 ));;                 # def, inner's def + return, statements, return
        ts|js|dart|php|kt|swift) echo $(( 1 + ${3:-0} + $2 + 2 ));;
        rs|go) echo $(( 1 + $2 + 2 ));;
        cpp|cu|metal|c|m) echo $(( 2 + $2 + 2 ));;
        java|cs) echo $(( 1 + $2 + 2 ));;                 # the method row: header, statements, return, }
        rb|lua) echo $(( 1 + $2 + 2 ));;
        gd)  echo $(( 1 + $2 + 1 ));;
        sh)  echo $(( 1 + $2 + 2 ));;
        clj) echo $(( 1 + 1 + $2 + 1 ));;                 # (defn grow, [x], statements, x)
        *)   echo "vcode: no expected count for language '$1'" >&2; return 1;;
    esac
}
VLANGS="py py2 ts js rs cpp cu metal c m go java kt swift cs dart php rb lua gd sh clj"
vext(){ case $1 in py2) echo py;; *) echo "$1";; esac; }

V="$TMP/v"; mkdir -p "$V"
( cd "$V" && git init -q . && git config user.email t@t && git config user.name t && git config commit.gpgsign false ) || { echo "git fixture setup failed"; exit 2; }
for l in $VLANGS; do vfile "$l" 5 >"$V/$l.$( vext "$l" )"; done
( cd "$V" && git add -A && git commit -qm base ) || { echo "git fixture setup failed"; exit 2; }
for l in $VLANGS; do vfile "$l" 70 >"$V/$l.$( vext "$l" )"; done
( cd "$V" && git add -A && git commit -qm head ) || { echo "git fixture setup failed"; exit 2; }
VOUT="$( "$BIN" "$V" --quality-delta=HEAD~1..HEAD --no-cache --quality-kinds=verbosity 2>/dev/null )"   # status: exits 0 or 2 by design; the rows are the verdict

echo "── (V) verbosity parity matrix: was=/now= are code lines, documentation left out"
for l in $VLANGS; do
    f="$l.$( vext "$l" )"
    extra=0; case $l in kt|swift) extra=1;; esac   # `var x = x0`
    was="$( vcode "$l" 5 "$extra" )"; now="$( vcode "$l" 70 "$extra" )"
    r="$( printf '%s' "$VOUT" | tr '<' '\n' | grep '^r kind="verbosity"' | grep "p=\"$f:" | grep -E 'sym="([^"]*[:.#])?(grow|Grow|grow2)"' | head -1 )"   # status: an empty r FAILs below
    [ -n "$r" ] || { no "(V) $l: no verbosity row for the grown function — the arm is vacuous"; continue; }
    seen=$(( seen + 1 ))
    gw="$( printf '%s' "$r" | grep -o ' was="[0-9]*"' | grep -o '[0-9]*' )"; gn="$( printf '%s' "$r" | grep -o ' now="[0-9]*"' | grep -o '[0-9]*' )"
    if [ "$gw" = "$was" ] && [ "$gn" = "$now" ]; then ok "(V) $l: was=$gw now=$gn (code lines only)"; else no "(V) $l: want was=$was now=$now, got was=${gw:-?} now=${gn:-?} (row: $r)"; fi
done

echo "── (VN) a string that is not a docstring stays code"
VN="$TMP/vn"; mkdir -p "$VN"
( cd "$VN" && git init -q . && git config user.email t@t && git config user.name t && git config commit.gpgsign false ) || { echo "git fixture setup failed"; exit 2; }
vn(){ printf 'def strings(x):\n    x = 1\n    """after a statement: code"""\n    y = """an assignment:\ncode too"""\n    call(\n        """an argument"""\n    )\n'; rep "$1" '    x = x + %s\n'; printf '    return x\n'; }
vn 5 >"$VN/s.py"; ( cd "$VN" && git add -A && git commit -qm base ) || exit 2
vn 70 >"$VN/s.py"; ( cd "$VN" && git add -A && git commit -qm head ) || exit 2
r="$( "$BIN" "$VN" --quality-delta=HEAD~1..HEAD --no-cache --quality-kinds=verbosity 2>/dev/null | tr '<' '\n' | grep '^r kind="verbosity"' | grep 'sym="strings"' )"   # status: an empty r FAILs below
if [ -z "$r" ]; then no "(VN) no verbosity row for strings() — the arm is vacuous"
else
    seen=$(( seen + 1 ))
    case "$r" in *' now="79"'*) ok "(VN) every non-docstring string line counted: now=79";; *) no "(VN) want now=79 (def, x = 1, 6 string and call lines, 70 statements, return), got: $r";; esac
fi

echo "── (VQ) a bracket inside a quoted default does not hold the header open (CodeRabbit #1018)"
# f's header holds "(" in a string default and grows 5 -> 70 statements: its row must count code lines only (now=72). g's header
# holds '[' and only its docstring grows: no verbosity row at all. Red on a quote-blind bracket count: the docstring reads as code.
VQ="$TMP/vq"; mkdir -p "$VQ"
( cd "$VQ" && git init -q . && git config user.email t@t && git config user.name t && git config commit.gpgsign false ) || { echo "git fixture setup failed"; exit 2; }
vq(){ printf 'def f(x="("):\n    """F doc.\n'; rep "$2" '    F line %s.\n'; printf '    """\n'; rep "$1" '    x = x + %s\n'; printf '    return x\n\n\n'
      printf "def g(y='['):\n    \"\"\"G doc.\n"; rep "$3" '    G line %s.\n'; printf '    """\n'; rep 20 '    y = y + %s\n'; printf '    return y\n'; }
vq 5 10 10 >"$VQ/q.py"; ( cd "$VQ" && git add -A && git commit -qm base ) || exit 2
vq 70 79 79 >"$VQ/q.py"; ( cd "$VQ" && git add -A && git commit -qm head ) || exit 2
VQOUT="$( "$BIN" "$VQ" --quality-delta=HEAD~1..HEAD --no-cache --quality-kinds=verbosity 2>/dev/null )"   # status: exits 0 or 2 by design; the rows are the verdict
r="$( printf '%s' "$VQOUT" | tr '<' '\n' | grep '^r kind="verbosity"' | grep 'sym="f"' )"   # status: an empty r FAILs below
if [ -z "$r" ]; then no "(VQ) no verbosity row for f() — the arm is vacuous"
else
    seen=$(( seen + 1 ))
    case "$r" in *' was="7"'*' now="72"'*) ok "(VQ) f(x=\"(\"): was=7 now=72, its docstring left out";; *) no "(VQ) f(x=\"(\"): want was=7 now=72 (def, statements, return), got: $r";; esac
fi
rg="$( printf '%s' "$VQOUT" | tr '<' '\n' | grep '^r kind="verbosity"' | grep 'sym="g"' )"   # status: an empty rg is the pass
if [ -z "$rg" ]; then ok "(VQ) g(y='['): a docstring-only edit makes no verbosity row"; else no "(VQ) g(y='['): a docstring-only edit made a verbosity row: $rg"; fi

# ── (W) the forwarder family ─────────────────────────────────────────────────────────────────────────────────────────────────
# Every (W) repo commits two forwarders at the base and adds a third at the head: a new member set beside existing members, so
# each new pair is a preexisting-worse duplication row that gates unless demoted. (WP0) instead reproduces the L4 session: the
# head only adds a parameter to a forwarder whose short base body matched nothing.
mkgit(){ mkdir -p "$1" && ( cd "$1" && git init -q . && git config user.email t@t && git config user.name t && git config commit.gpgsign false ); }
commit(){ ( cd "$1" && git add -A && git commit -qm "$2" ); }
# pyfwd <variant> <tool> <target> [short|extra]: one forwarder. Variants: dec (decorated), bare (no decorator), logic (an if),
# builtin (forwards to json.dumps). short: only repo_root; extra: one more forwarded parameter.
pyfwd()
{
    local v="$1" tool="$2" target="$3" shape="${4:-}"
    [ "$v" = bare ] || printf '@mcp.tool()\n'
    printf 'async def %s_tool(\n' "$tool"
    [ "$shape" = short ] || printf '    query: str,\n    limit: int = 50,\n    kind: Optional[str] = None,\n'
    [ "$shape" = extra ] && printf '    detail_level: str = "standard",\n'
    printf '    repo_root: Optional[str] = None,\n) -> dict:\n    """Run %s over the graph.\n\n    Args:\n        repo_root: the repository.\n    """\n' "$tool"
    printf '    root = _resolve_repo_root(repo_root)\n'
    [ "$v" = logic ] && printf '    if limit > 100:\n        limit = 100\n'
    local call="$target"; [ "$v" = builtin ] && call="json.dumps"
    printf '    return await _offload(\n        "%s_tool",\n        lambda: %s(\n' "$tool" "$call"
    [ "$shape" = short ] || printf '            query=query, limit=limit, kind=kind,\n'
    [ "$shape" = extra ] && printf '            detail_level=detail_level,\n'
    printf '            repo_root=root,\n        ),\n        root,\n    )\n\n\n'
}
pyhelpers(){ printf 'import json\nfrom typing import Optional\nfrom fastmcp import FastMCP\nmcp = FastMCP("t")\n\n\ndef _resolve_repo_root(r):\n    return r or "."\n\n\nasync def _offload(name, fn, root):\n    return fn()\n\n\n'
             for t in query_graph find_flows list_stats; do printf 'def %s(repo_root, query="", limit=0, kind=None, detail_level="standard"):\n    return {"q": query, "n": limit, "k": kind, "r": repo_root, "d": detail_level}\n\n\n' "$t"; done; }
# pyrepo <name> <variant> <targets of the three forwarders, comma-separated>
pyrepo()
{
    local R="$TMP/$1" v="$2" t1 t2 t3
    IFS=, read -r t1 t2 t3 <<<"$3"
    mkgit "$R" || return 1
    { pyhelpers; pyfwd "$v" query_graph "$t1"; pyfwd "$v" find_flows "$t2"; } >"$R/main.py"; commit "$R" base || return 1
    { pyhelpers; pyfwd "$v" query_graph "$t1"; pyfwd "$v" find_flows "$t2"; pyfwd "$v" list_stats "$t3"; } >"$R/main.py"; commit "$R" head
}
# pyparam <name>: the L4 shape — the head adds a forwarded parameter to a short forwarder
pyparam()
{
    local R="$TMP/$1"
    mkgit "$R" || return 1
    { pyhelpers; pyfwd dec query_graph query_graph extra; pyfwd dec find_flows find_flows extra; pyfwd dec list_stats list_stats short; } >"$R/main.py"; commit "$R" base || return 1
    { pyhelpers; pyfwd dec query_graph query_graph extra; pyfwd dec find_flows find_flows extra; pyfwd dec list_stats list_stats extra; } >"$R/main.py"; commit "$R" head
}
# tsrepo <name> <variant>: a NestJS-style controller over an in-repo service; dec | closure | assign (an argument `limit = 5`: an assignment in TS)
tsctl()
{
    local v="$1" k; shift
    printf 'import { GraphService } from "./service";\n\nexport class GraphController {\n  constructor(private readonly svc: GraphService) {}\n\n'
    for k in "$@"; do
        printf '  @Get("/%s")\n  async %sRoute(@Query("q") query: string, @Query("n") limit: number, @Query("k") kind: string, @Query("r") root: string): Promise<string[]> {\n' "$k" "$k"
        if [ "$v" = closure ]; then
            printf '    return await this.svc.%s(query, limit, kind, root, [1, 2, 3].map((v) => { const w = v * 2; return String(w + limit); }).join(","));\n' "$k"
        elif [ "$v" = assign ]; then
            printf '    return await this.svc.%s(query, limit = 5, kind, root, "standard");\n' "$k"
        else
            printf '    return await this.svc.%s(query, limit, kind, root, "standard");\n' "$k"
        fi
        printf '  }\n\n'
    done
    printf '}\n'
}
tsrepo()
{
    local R="$TMP/$1" v="$2" k
    mkgit "$R" && mkdir -p "$R/src" || return 1
    { printf 'export class GraphService {\n'; for k in findNodes findEdges findFlows; do printf '  %s(query: string, limit: number, kind: string, root: string, detail: string): string[] {\n    return [query, String(limit), kind, root, detail];\n  }\n' "$k"; done; printf '}\n'; } >"$R/src/service.ts"
    tsctl "$v" findNodes findEdges >"$R/src/controller.ts"; commit "$R" base || return 1
    tsctl "$v" findNodes findEdges findFlows >"$R/src/controller.ts"; commit "$R" head
}
# javarepo <name>: a Spring-style controller over an in-repo service
jctl()
{
    local k
    printf 'class GraphController {\n    private final GraphService service = new GraphService();\n\n'
    for k in "$@"; do
        printf '    @GetMapping("/%s")\n    public String %sRoute(@RequestParam String query, @RequestParam int limit, @RequestParam String kind, @RequestParam String root) {\n' "$k" "$k"
        printf '        return service.%s(query, limit, kind, root, "standard");\n    }\n\n' "$k"
    done
    printf '}\n'
}
javarepo()
{
    local R="$TMP/$1" k
    mkgit "$R" && mkdir -p "$R/src" || return 1
    { printf 'class GraphService {\n'; for k in nodes edges flows; do printf '    String %s(String query, int limit, String kind, String root, String detail) { return query + limit + kind + root + detail; }\n' "$k"; done; printf '}\n'; } >"$R/src/GraphService.java"
    jctl nodes edges >"$R/src/GraphController.java"; commit "$R" base || return 1
    jctl nodes edges flows >"$R/src/GraphController.java"; commit "$R" head
}
# csrepo <name>: C# [HttpGet] controller methods, a note after each attribute (#1031: decoratorrun.h's classifier reads past it)
csctl()
{
    local k
    printf 'public class GraphController {\n    GraphService service;\n\n'
    for k in "$@"; do
        printf '    [HttpGet("/%s")] // served to agents\n    public string %sRoute(string query, int limit, string kind, string root) {\n' "$k" "$k"
        printf '        return service.%s(query, limit, kind, root, "standard");\n    }\n\n' "$k"
    done
    printf '}\n'
}
csrepo()
{
    local R="$TMP/$1" k
    mkgit "$R" && mkdir -p "$R/src" || return 1
    { printf 'public class GraphService {\n'; for k in nodes edges flows; do printf '    public string %s(string query, int limit, string kind, string root, string detail) { return query + limit + kind + root + detail; }\n' "$k"; done; printf '}\n'; } >"$R/src/GraphService.cs"
    csctl nodes edges >"$R/src/GraphController.cs"; commit "$R" base || return 1
    csctl nodes edges flows >"$R/src/GraphController.cs"; commit "$R" head
}
# cpprepo <name>: Unreal-style UFUNCTION forwarders into an in-repo implementation
cctl()
{
    local k
    printf '#include "actor.h"\n\n'
    for k in "$@"; do
        printf 'UFUNCTION(BlueprintCallable, Category = "Actor")\nint AMyActor::%sActor(int Id, float X, float Y, float Z, int Flags, int Extra)\n{\n    return Impl::%s(Id, X, Y, Z, Flags, Extra);\n}\n\n' "$k" "$k"
    done
}
cpprepo()
{
    local R="$TMP/$1" k
    mkgit "$R" && mkdir -p "$R/src" || return 1
    { printf 'namespace Impl {\n'; for k in Spawn Despawn Teleport; do printf 'int %s(int Id, float X, float Y, float Z, int Flags, int Extra) { return Id + int(X + Y + Z) + Flags + Extra; }\n' "$k"; done; printf '}\n'; } >"$R/src/impl.cpp"
    cctl Spawn Despawn >"$R/src/actor.cpp"; commit "$R" base || return 1
    cctl Spawn Despawn Teleport >"$R/src/actor.cpp"; commit "$R" head
}

# dup <repo>: the clone rows of the head commit, one per line
dup(){ "$BIN" "$TMP/$1" --quality-delta=HEAD~1..HEAD --no-cache --quality-kinds=duplication,new-clone-of-reused-helper 2>/dev/null | tr '<' '\n' | grep -E '^r kind="(duplication|new-clone-of-reused-helper)"'; }   # status: exits 0 or 2 by design; an empty result FAILs the arm that reads it
WHY='why="thin forwarders, different targets"'
# fwdminor <label> <rows>: at least one row, and every row minor, not gating, with the forwarder why=
fwdminor()
{
    local label="$1" rs="$2" n
    n="$( printf '%s\n' "$rs" | grep -c '^r kind=' )"   # status: grep -c counts; 0 FAILs below
    [ "$n" -gt 0 ] || { no "$label: no clone row at all — the arm is vacuous"; return; }
    seen=$(( seen + 1 ))
    if printf '%s\n' "$rs" | grep -q 'gating="1"'; then no "$label: a row still gates: $( printf '%s\n' "$rs" | grep 'gating="1"' | head -1 )"; else ok "$label: $n row(s), none gating"; fi
    if [ "$( printf '%s\n' "$rs" | grep -c "$WHY" )" = "$n" ] && [ "$( printf '%s\n' "$rs" | grep -c 'sev="minor"' )" = "$n" ]; then ok "$label: every row minor with $WHY"
    else no "$label: a row lacks sev=minor or the forwarder why= (rows: $rs)"; fi
}
# fwdgates <label> <rows>: at least one row, and some row gates without the forwarder why=
fwdgates()
{
    local label="$1" rs="$2"
    [ -n "$rs" ] || { no "$label: no clone row at all — the negative proves nothing"; return; }
    seen=$(( seen + 1 ))
    if printf '%s\n' "$rs" | grep -q "$WHY"; then no "$label: demoted as a forwarder family (rows: $rs)"; else ok "$label: no forwarder why="; fi
    if printf '%s\n' "$rs" | grep -q 'gating="1"'; then ok "$label: gates"; else no "$label: does not gate (rows: $rs)"; fi
}

echo "── (WP) decorated thin forwarders to different targets: minor"
pyparam wp_param || { echo "git fixture setup failed"; exit 2; }
fwdminor "(WP0) Python @mcp.tool(): a forwarded parameter added (the L4 session's edit)" "$( dup wp_param )"
pyrepo wp_py dec query_graph,find_flows,list_stats || { echo "git fixture setup failed"; exit 2; }
fwdminor "(WP) Python @mcp.tool() forwarders" "$( dup wp_py )"
tsrepo wp_ts dec || { echo "git fixture setup failed"; exit 2; }
fwdminor "(WP) TS @Get() controller methods" "$( dup wp_ts )"
javarepo wp_java || { echo "git fixture setup failed"; exit 2; }
fwdminor "(WP) Java @GetMapping controller methods" "$( dup wp_java )"
cpprepo wp_cpp || { echo "git fixture setup failed"; exit 2; }
fwdminor "(WP) C++ UFUNCTION() registration-macro forwarders" "$( dup wp_cpp )"
csrepo wp_cs || { echo "git fixture setup failed"; exit 2; }
fwdminor "(WP) C# [HttpGet] controller methods, a note after the attribute" "$( dup wp_cs )"

echo "── (WN) negatives: still gating"
pyrepo wn1 dec query_graph,query_graph,query_graph || { echo "git fixture setup failed"; exit 2; }
fwdgates "(WN1) decorated forwarders to the SAME target" "$( dup wn1 )"
pyrepo wn2 bare query_graph,find_flows,list_stats || { echo "git fixture setup failed"; exit 2; }
fwdgates "(WN2) the same forwarders, undecorated" "$( dup wn2 )"
pyrepo wn3 logic query_graph,find_flows,list_stats || { echo "git fixture setup failed"; exit 2; }
fwdgates "(WN3) decorated, a body holds an if" "$( dup wn3 )"
pyrepo wn4 builtin query_graph,find_flows,list_stats || { echo "git fixture setup failed"; exit 2; }
fwdgates "(WN4) decorated, forwarding to a library function (json.dumps)" "$( dup wn4 )"
tsrepo wn5 closure || { echo "git fixture setup failed"; exit 2; }
fwdgates "(WN5) decorated, an argument closure holds statements" "$( dup wn5 )"
# (WN6) CodeRabbit #1018: `name = value` is a keyword argument only where the language spells one (Python, Kotlin); in TS it assigns
tsrepo wn6 assign || { echo "git fixture setup failed"; exit 2; }
fwdgates "(WN6) decorated TS forwarders whose argument is an assignment (limit = 5)" "$( dup wn6 )"

echo "── (L) legend"
FULL="$( "$BIN" "$TMP/wp_py" --quality-delta=HEAD~1..HEAD --no-cache --legend=full 2>/dev/null )"   # status: exits 0 or 2 by design; the legend text is the verdict
case "$FULL" in *'why="thin forwarders, different targets" on a clone row'*) ok "(L) a forwarder why= document defines it";; *) no "(L) a forwarder why= document never defines it";; esac
FULL1="$( "$BIN" "$TMP/wn2" --quality-delta=HEAD~1..HEAD --no-cache --legend=full 2>/dev/null )"   # status: exits 0 or 2 by design; the legend text is the verdict
case "$FULL1" in
    *'thin forwarders, different targets'*) no "(L) a document without the why= pays for the forwarder sentence";;
    *'"duplication"'*) ok "(L) a document with a plain duplication row carries no forwarder sentence";;
    *) no "(L) premise: the undecorated fixture's document has no duplication row (empty or broken run?)";;
esac

echo "── (C) premise count"
want=$(( $( echo $VLANGS | wc -w ) + 1 + 1 + 6 + 6 ))
if [ "$seen" -eq "$want" ]; then ok "(C) all $want arms found their rows"; else no "(C) $seen of $want arms found their rows"; fi

echo
[ "$fail" = 0 ] && { echo "ALL PASS"; exit 0; }
echo "FAILURES"; exit 1
