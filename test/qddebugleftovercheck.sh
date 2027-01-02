#!/usr/bin/env bash
# qddebugleftovercheck.sh — gate for placeholder's debug-leftover facet (lane qd-debug-leftover, r1204; arXiv:2610.11041):
# a native debug print the change ADDED as a code line is a placeholder row carrying facet="debug-leftover", report-only,
# in every language family the rule spells, and the precision guard keeps the prints that ARE the product out.
#
#   (F) FIRES, one arm per language family: an existing function gains its language's ad-hoc print — Python print(,
#       JavaScript console.log(, TypeScript console.debug(, Go fmt.Println(, Rust dbg!(, Java System.out.println(,
#       Kotlin println(, Swift print(, C# Console.WriteLine(, PHP var_dump(, Ruby p, Elixir IO.inspect(, C printf( with
#       "DEBUG" in the line, C++ std::cerr << "debug ...". Each row is kind="placeholder" facet="debug-leftover",
#       sev="minor" (the symbol existed), with no origin and no gating=.
#   (N) a NEW function holding a print keeps origin="new-symbol" and does not gate either; the whole run exits 0, gating="0".
#   (G) the precision GUARD, each read off the same successful run that produced every (F) row:
#       a CLI print in main.go and under cmd/ (a program's output is its product), a test file, a vendor/ file,
#       a function whose name says it prints (printUsage), print(..., file=sys.stderr), a C printf with no debug word,
#       Ruby `p = 3` (an assignment) and `pp << x` (a local named pp), a print inside a Python docstring (not a code line),
#       a print under `if verbose:` (output the code asks for) — none is a row.
#   (L) the facet's legend sentence is present when a row is, and --quality-kinds=placeholder carries the facet rows.
#   (S) the --json and MCP quality_delta surfaces carry "facet": "debug-leftover" on the same rows.
#
# Red on the pre-facet binary: (F), (N) and (L) find no debug-leftover row. Operates in temp dirs; the repo is never touched.
#
# Usage:  bash test/qddebugleftovercheck.sh "$PWD/build/ripwire"
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # absolutize BEFORE we cd away
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" qddebugleftovercheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "  SKIP  qddebugleftovercheck (git not available)"; exit 0; }

WORK="$( mktemp -d )" || { echo "  FAIL  qddebugleftovercheck: mktemp -d failed"; exit 1; }
[ -n "$WORK" ] && [ -d "$WORK" ] || { echo "  FAIL  qddebugleftovercheck: no temp dir"; exit 1; }
trap '[ -n "${KEEP:-}" ] || rm -rf "$WORK"' EXIT
echo "qddebugleftovercheck: BIN=$BIN  (temp corpus)"

B="$WORK/base"; A="$WORK/after"; R="$WORK/repo"
mkdir -p "$B/app" "$B/web" "$B/pkg/core" "$B/cmd/tool" "$B/src" "$B/lib" "$B/tests" "$B/vendor/lib"
# write FILE BODY-BEFORE BODY-AFTER: the base and the after tree differ only where the arm adds its line
pair(){ mkdir -p "$( dirname "$B/$1" )" "$( dirname "$A/$1" )"; printf '%s\n' "$2" > "$B/$1"; printf '%s\n' "$3" > "$A/$1"; }

pair app/service.py 'import sys

def py_handle(x):
    y = x + 1
    return y

def py_warn(x):
    y = x * 2
    return y

def py_doc(x):
    """Return x.
    """
    return x

def report_status(x):
    return x

def py_verbose(x, verbose):
    y = x - 1
    return y' 'import sys

def py_handle(x):
    y = x + 1
    print(y)
    return y

def py_warn(x):
    y = x * 2
    print("bad input", y, file=sys.stderr)
    return y

def py_doc(x):
    """Return x.
    print(x)
    """
    return x

def report_status(x):
    print(x)
    return x

def py_verbose(x, verbose):
    y = x - 1
    if verbose:
        print("y is", y)
    return y

def py_fresh(x):
    print("fresh", x)
    return x'
pair web/view.js 'function jsRender(a) {
  const b = a * 2;
  return b;
}
module.exports = { jsRender };' 'function jsRender(a) {
  const b = a * 2;
  console.log(b);
  return b;
}
module.exports = { jsRender };'
pair web/model.ts 'export function tsLoad(a: number): number {
  const b = a + 1;
  return b;
}' 'export function tsLoad(a: number): number {
  const b = a + 1;
  console.debug("b", b);
  return b;
}'
pair pkg/core/core.go 'package core

func GoCompute(a int) int {
	b := a + 1
	return b
}' 'package core

import "fmt"

func GoCompute(a int) int {
	b := a + 1
	fmt.Println("b =", b)
	return b
}'
pair main.go 'package main

func serve() int {
	return 1
}

func main() { serve() }' 'package main

import "fmt"

func serve() int {
	fmt.Println("listening on :8080")
	return 1
}

func main() { serve() }'
pair cmd/tool/run.go 'package tool

func Run() int {
	return 0
}' 'package tool

import "fmt"

func Run() int {
	fmt.Println("done")
	return 0
}'
pair vendor/lib/v.go 'package lib

func Vendored(a int) int {
	return a
}' 'package lib

import "fmt"

func Vendored(a int) int {
	fmt.Println(a)
	return a
}'
pair src/lib.rs 'pub fn rs_sum(a: i32, b: i32) -> i32 {
    let c = a + b;
    c
}' 'pub fn rs_sum(a: i32, b: i32) -> i32 {
    let c = a + b;
    dbg!(c);
    c
}'
pair src/Calc.java 'public class Calc {
    public int javaAdd(int a) {
        int b = a + 1;
        return b;
    }
    public void printUsage() {
        int x = 0;
    }
}' 'public class Calc {
    public int javaAdd(int a) {
        int b = a + 1;
        System.out.println("b=" + b);
        return b;
    }
    public void printUsage() {
        int x = 0;
        System.out.println("usage: calc N");
    }
}'
pair src/Run.kt 'fun ktRun(a: Int): Int {
    val b = a + 1
    return b
}' 'fun ktRun(a: Int): Int {
    val b = a + 1
    println(b)
    return b
}'
pair src/Run.swift 'func swRun(a: Int) -> Int {
    let b = a + 1
    return b
}' 'func swRun(a: Int) -> Int {
    let b = a + 1
    print(b)
    return b
}'
pair src/Run.cs 'public class Runner {
    public int CsRun(int a) {
        int b = a + 1;
        return b;
    }
}' 'public class Runner {
    public int CsRun(int a) {
        int b = a + 1;
        Console.WriteLine(b);
        return b;
    }
}'
pair src/run.php '<?php
function php_run($a) {
    $b = $a + 1;
    return $b;
}' '<?php
function php_run($a) {
    $b = $a + 1;
    var_dump($b);
    return $b;
}'
pair lib/widget.rb 'def rb_build(x)
  y = x + 1
  y
end

def rb_assign(x)
  y = x
  y
end

def rb_rows(x)
  pp = []
  pp
end' 'def rb_build(x)
  y = x + 1
  p y
  y
end

def rb_assign(x)
  p = 3
  y = x + p
  y
end

def rb_rows(x)
  pp = []
  pp << x
  pp
end'
pair lib/thing.ex 'defmodule Thing do
  def ex_go(x) do
    y = x + 1
    y
  end
end' 'defmodule Thing do
  def ex_go(x) do
    y = x + 1
    IO.inspect(y)
    y
  end
end'
pair src/engine.c 'int c_step(int a)
{
    int b = a + 1;
    return b;
}

int c_emit(int a, int z)
{
    int q = a * z;
    if (q > 3) { q = q - z; }
    return q;
}' '#include <stdio.h>
int c_step(int a)
{
    int b = a + 1;
    printf("DEBUG b=%d\n", b);
    return b;
}

int c_emit(int a, int z)
{
    int q = a * z;
    if (q > 3) { q = q - z; }
    printf("%d\n", q);
    return q;
}'
pair src/engine2.cpp 'int cppStep(int a)
{
    int b = a + 1;
    return b;
}' '#include <iostream>
int cppStep(int a)
{
    int b = a + 1;
    std::cerr << "debug b=" << b << "\n";
    return b;
}'
pair tests/test_service.py 'def helper_check(x):
    y = x
    return y' 'def helper_check(x):
    y = x
    print(y)
    return y'

mkdir -p "$R" && cp -R "$B/." "$R/" \
    && git -C "$R" init -q && git -C "$R" -c user.email=t@t -c user.name=t add -A \
    && git -C "$R" -c user.email=t@t -c user.name=t commit -qm base \
    && cp -R "$A/." "$R/" || no "could not build the fixture repo"

OUT="$( cd "$R" && "$BIN" . --quality-delta --no-cache --legend=full 2>"$WORK/err" )"; RC=$?
if { [ "$RC" = 0 ] || [ "$RC" = 2 ]; } && printf '%s' "$OUT" | grep -q '<quality-delta '; then
    RUN_OK=1
else
    RUN_OK=0; no "the delta run failed (rc=$RC): $( head -c 300 "$WORK/err" )"
fi
rows(){ printf '%s' "$OUT" | tr '>' '\n' | grep '<r kind="placeholder"' | grep 'facet="debug-leftover"'; }
row(){ rows | grep -E "sym=\"([^\"]*::)?$1(/[0-9]+)?\""; }   # the bare name, or a canonical id ending ::NAME (Elixir adds /ARITY)

# ── (F) one arm per language family ─────────────────────────────────────────────────────────────────────
fired=0
for arm in py:py_handle js:jsRender ts:tsLoad go:GoCompute rs:rs_sum java:javaAdd kt:ktRun swift:swRun cs:CsRun php:php_run \
           rb:rb_build ex:ex_go c:c_step cpp:cppStep; do
    lang="${arm%%:*}"; sym="${arm#*:}"
    r="$( row "$sym" )"
    if [ -n "$r" ] && printf '%s' "$r" | grep -q 'sev="minor"' && ! printf '%s' "$r" | grep -q 'origin=' && ! printf '%s' "$r" | grep -q 'gating='; then
        ok "(F) $lang: the print added to $sym is a minor, non-gating placeholder facet=\"debug-leftover\" row"; fired=$(( fired + 1 ))
    else
        no "(F) $lang: no minor debug-leftover row for $sym: '${r:-none}'"
    fi
done

# ── (N) a new function; the run never gates on the kind ─────────────────────────────────────────────────
r="$( row py_fresh )"
if [ -n "$r" ] && printf '%s' "$r" | grep -q 'origin="new-symbol"' && ! printf '%s' "$r" | grep -q 'gating='; then
    ok "(N) a print in a new function: origin=\"new-symbol\", not gating"
else
    no "(N) new-symbol debug-leftover row wrong: '${r:-none}'"
fi
if [ "$RC" = 0 ] && printf '%s' "$OUT" | grep -q 'gating="0"' && [ "$fired" -gt 0 ]; then
    ok "(N) debug-leftover facet rows never gate (rc 0, gating=0, $fired rows fired)"
else
    no "(N) the run gated or fired nothing: rc=$RC fired=$fired"
fi

# ── (G) the precision guard: every absence read off the run that fired the rows above ────────────────────
if [ "$RUN_OK" = 1 ] && [ "$fired" -gt 0 ]; then
    for neg in "serve:a CLI print in main.go" "Run:a print under cmd/" "Vendored:a print under vendor/" "helper_check:a print in a test file" \
               "printUsage:a function named for printing" "report_status:a function named for reporting" "py_warn:print(..., file=sys.stderr)" \
               "c_emit:a C printf with no debug word" "rb_assign:Ruby p = 3, an assignment" "py_doc:a print inside a docstring" \
               "py_verbose:a print under if verbose" "rb_rows:Ruby pp << x, a local named pp"; do
        sym="${neg%%:*}"; why="${neg#*:}"
        r="$( row "$sym" )"
        if [ -z "$r" ]; then ok "(G) $why ($sym): no row"; else no "(G) $why ($sym) fired: '$r'"; fi
    done
else
    no "(G) not judged: the run fired no debug-leftover row, so an absence proves nothing"
fi

# ── (L) the legend sentence and the kind selector ───────────────────────────────────────────────────────
if [ "$fired" -gt 0 ] && printf '%s' "$OUT" | grep -q "the row's growth includes a native debug print"; then
    ok "(L) the debug-leftover facet's legend sentence rides the rows"
else
    no "(L) no debug-leftover legend sentence (fired=$fired)"
fi
SEL="$( cd "$R" && "$BIN" . --quality-delta --quality-kinds=placeholder --no-cache --legend=compact 2>/dev/null )"; SRC=$?
nsel=$( printf '%s' "$SEL" | tr '>' '\n' | grep '<r kind="placeholder"' | grep -c 'facet="debug-leftover"' )
nother=$( printf '%s' "$SEL" | tr '>' '\n' | grep '<r kind="' | grep -vc '<r kind="placeholder"' )
if [ "$SRC" = 0 ] && [ "$nsel" = "$(( fired + 1 ))" ] && [ "$fired" -gt 0 ] && [ "$nother" = 0 ]; then
    ok "(L) --quality-kinds=placeholder carries the same $nsel facet rows and nothing else (rc=$SRC)"
else
    no "(L) --quality-kinds=placeholder: $nsel facet rows (want the full run's $fired + the new one), $nother other rows, rc=$SRC"
fi

# ── (S) every row surface carries the facet: --json and the MCP quality_delta tool ──────────────────────
if command -v python3 >/dev/null 2>&1; then
    PROBE='
import json, sys
try:
    d = json.loads( sys.stdin.read() )
    if "result" in d:
        if d["result"].get( "isError" ): print( "ISERROR %s" % d["result"]["content"][0]["text"][:200] ); raise SystemExit
        d = json.loads( d["result"]["content"][0]["text"] )
except Exception as e: print( "BROKEN %s" % e ); raise SystemExit
rs = d.get( "r", [] )
print( "FACET %d" % sum( 1 for r in rs if r.get( "kind" ) == "placeholder" and r.get( "facet" ) == "debug-leftover" ) )'
    JS="$( cd "$R" && "$BIN" . --quality-delta --no-cache --json 2>/dev/null )"
    MC="$( printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}' \
        '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"quality_delta","arguments":{"path":"'"$R"'"}}}' \
        | "$BIN" --mcp 2>/dev/null | tail -1 )"
    for surf in json mcp; do
        if [ "$surf" = json ]; then V="$( printf '%s' "$JS" | python3 -c "$PROBE" )"; else V="$( printf '%s' "$MC" | python3 -c "$PROBE" )"; fi
        n="${V#FACET }"
        if [ "${V%% *}" = FACET ] && [ "$n" = "$(( fired + 1 ))" ] && [ "$fired" -gt 0 ]; then
            ok "(S) $surf: $n placeholder rows carry \"facet\": \"debug-leftover\" (the XML's $fired existing-symbol rows + the new one)"
        else
            no "(S) $surf: '$V' facet rows, want $(( fired + 1 )) (XML fired $fired)"
        fi
    done
else
    echo "  SKIP  (S) --json and MCP facet checks (python3 not installed)"
fi

[ "$fail" = 0 ] && echo "qddebugleftovercheck: OK" || echo "qddebugleftovercheck: FAIL"
exit "$fail"
