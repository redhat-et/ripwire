#!/usr/bin/env python3
"""tanglelangfixtures.py OUTDIR [LANG ...] — one equivalent tangle fixture set per language (test/tanglelangcheck.sh; the 12-15
tangle coverage audit's generator). With LANG names, only those languages (the directory names below: Cpp, Go, Php, ...; Smali and Variants too).

Eight functions per language, the same logical shape everywhere (one statement per line):
  tangled        — POSITIVE: flag/count declared, flag rewritten, 12 step calls, then ONE top-level loop whose body nests
                   for > if > if > if (depth 4) for 80 lines (count incremented inside), 3 calls, `if flag` (read 90+ statements
                   after its write: a steering local), count read there (a cross-block local). Should row in every language.
  dispatchIf     — NEGATIVE: a 6-arm if / else-if chain on cmd, each short arm nesting for > if > if (depth 4 inside the chain)
                   over 6 calls. Flat dispatch: should score 0.
  dispatchSwitch — NEGATIVE: the same 6 arms as a switch / match / when / case. Should score 0.
  pockets        — NEGATIVE (block cap): 4 independent top-level loops, each nesting to depth 4 over 14 calls, no shared state.
                   Each pocket alone is under 50 lines: capped score 0.
  steerFar       — STEER PAIR: flag rewritten, 55 step calls, then `if flag`: a steering local (steer=1).
  steerNear      — the same body with the rewrite moved next to the `if`: no steering local.
  crossFar       — CROSS PAIR: the pockets, with a top-level count rewritten in the first pocket and read in the third: one
                   local crosses blocks, so the capped score is 2 (2 per crossing local over a worst block of 0).
  crossNear      — the same with the read in the first pocket: nothing crosses, capped score 0.
  scopeFar       — SCOPE (the languages in SCOPED only): crossFar, with a second `count` declared inside the first pocket's
                   innermost block. That inner local dies with its block, so the write in the second pocket and the read in the
                   fourth are the OUTER count's: one local crosses, capped score 2. A reader that never closes the inner scope
                   binds both to the inner local and scores 0.
  wideFirst      — WIDE CONDITION (the languages in WIDE only): steerFar's body, its `if` testing a call of 70 arguments with the
                   flag as the FIRST one. Every argument of a condition is read, however many: steer=1.
  wideLast       — the same with the flag as the last argument (the control: it was read before the pending list could grow).
  andFirst       — the same body, its `if` an `and` chain of 65 operands with the flag FIRST: ordinary code, no call. A
                   left-leaning chain stacks one pending node per level, so a 64-slot reader dropped the first operand.

A language whose blocks close without a line of their own (Python, GDScript, Clojure) ends each if / loop body with a no-op
statement (`pass`, `nil`), so its functions are as long as the brace languages' and a negative does not pass by being short.
"""
import os
import sys

ARMS = 6
POS_DEEP = 80
ARM_DEEP = 6
POCKETS = 4
POCKET_DEEP = 14
STEER_PAD = 55
WIDE_ARGS = 70
WIDE = ("Cpp", "Python", "TypeScript", "Go", "Java", "Kotlin")
SCOPED = ("Cpp", "C", "ObjC", "TypeScript", "JavaScript", "Java", "CSharp", "Go", "Rust", "Kotlin")   # a block closes its locals


def ir_tangled():
    ops = [("fn", "tangled"), ("declb", "flag"), ("decli", "count"), ("setcall", "flag", "check", "a")]
    ops += [("call", k) for k in range(12)]
    ops += [("for", "x"), ("if", ("gt", "x", "a")), ("if", ("gt", "x", "b")), ("if", ("ne", "x", 7)), ("inc", "count")]
    ops += [("call", 100 + k) for k in range(POS_DEEP)]
    ops += [("endif",), ("endif",), ("endif",), ("endfor",)]
    ops += [("call", 200 + k) for k in range(3)]
    ops += [("if", ("var", "flag")), ("callv", "count"), ("endif",), ("ret", "count"), ("endfn",)]
    return ops


def arm_body(k):
    ops = [("for", "x"), ("if", ("gt", "x", "a")), ("if", ("gt", "x", "b"))]
    ops += [("call", 10 * k + j) for j in range(ARM_DEEP)]
    ops += [("endif",), ("endif",), ("endfor",)]
    return ops


def ir_dispatch_if():
    ops = [("fn", "dispatchIf"), ("decli", "count")]
    for k in range(1, ARMS + 1):
        ops.append(("if", ("eq", "cmd", k)) if k == 1 else ("elif", ("eq", "cmd", k)))
        ops += arm_body(k)
    ops += [("endif",), ("ret", "count"), ("endfn",)]
    return ops


def ir_dispatch_switch():
    ops = [("fn", "dispatchSwitch"), ("decli", "count"), ("switch", "cmd")]
    for k in range(1, ARMS + 1):
        ops.append(("case", k))
        ops += arm_body(k)
        ops.append(("endcase",))
    ops += [("endswitch",), ("ret", "count"), ("endfn",)]
    return ops


def pocket_ops(extra):
    """The four independent pockets; extra(p) gives the ops a variant adds at the top of pocket p's innermost block."""
    ops = []
    for p in range(POCKETS):
        ops += [("for", "x"), ("if", ("gt", "x", "a")), ("if", ("gt", "x", "b")), ("if", ("ne", "x", 7))]
        ops += extra(p)
        ops += [("call", 100 * p + j) for j in range(POCKET_DEEP)]
        ops += [("endif",), ("endif",), ("endif",), ("endfor",)]
    return ops + [("ret", "0"), ("endfn",)]


def ir_pockets():
    return [("fn", "pockets")] + pocket_ops(lambda p: [])


def ir_steer(far):
    ops = [("fn", "steerFar" if far else "steerNear"), ("declb", "flag"), ("decli", "count")]
    pad = [("call", k) for k in range(STEER_PAD)]
    write = [("setcall", "flag", "check", "a")]
    ops += write + pad if far else pad + write
    ops += [("if", ("var", "flag")), ("callv", "count"), ("endif",), ("ret", "count"), ("endfn",)]
    return ops


def far_condition(name, cond):
    """steerFar's body under another condition: the flag rewritten, STEER_PAD steps, then `if cond`."""
    ops = [("fn", name), ("declb", "flag"), ("decli", "count"), ("setcall", "flag", "check", "a")]
    ops += [("call", k) for k in range(STEER_PAD)]
    return ops + [("if", cond), ("callv", "count"), ("endif",), ("ret", "count"), ("endfn",)]


def ir_wide(first):
    args = ["0"] * (WIDE_ARGS - 1)
    args.insert(0 if first else len(args), "flag")
    return far_condition("wideFirst" if first else "wideLast", ("wide", args))


def ir_and():
    return far_condition("andFirst", ("and", ["flag"] + ["b"] * (WIDE_ARGS - 6)))


def ir_scope():
    # pocket 0 holds the inner local (declared, used and closed in its block); 1 writes the outer one; 3 reads it
    extra = {0: [("decli", "count"), ("callv", "count")], 1: [("inc", "count")], 3: [("callv", "count")]}
    return [("fn", "scopeFar"), ("decli", "count")] + pocket_ops(lambda p: extra.get(p, []))


def ir_cross(far):
    read = 2 if far else 0
    extra = lambda p: ([("inc", "count")] if p == 0 else []) + ([("callv", "count")] if p == read else [])
    return [("fn", "crossFar" if far else "crossNear"), ("decli", "count")] + pocket_ops(extra)


class Lang:
    and_op = "&&"
    ind = "    "
    ext = ""
    header = ""
    footer = ""
    has_switch = True
    base_indent = 0

    def v(self, n):
        return n

    def cond(self, c):
        k = c[0]
        if k == "gt":
            return f"{self.v(c[1])} > {self.v(c[2])}"
        if k == "ne":
            return f"{self.v(c[1])} != {c[2]}"
        if k == "eq":
            return f"{self.v(c[1])} == {c[2]}"
        if k == "and":
            return f" {self.and_op} ".join(self.v(a) for a in c[1])
        if k == "wide":
            return "any(" + ", ".join(a if a.isdigit() else self.v(a) for a in c[1]) + ")"
        return self.v(c[1])

    def render(self, ops):
        out = []
        d = [self.base_indent]
        stack = []

        def emit(s, delta=0):
            out.append(self.ind * d[0] + s if s else s)

        for op in ops:
            self.op(op, emit, d, stack)
        return "\n".join(out) + "\n"


class Brace(Lang):
    semi = ";"
    true_ = "true"
    false_ = "false"

    def fn_head(self, name):
        raise NotImplementedError

    def decl_b(self, n):
        return f"bool {n} = {self.false_}{self.semi}"

    def decl_i(self, n):
        return f"int {n} = 0{self.semi}"

    def for_head(self, x):
        return f"for (int {x} = 0; {x} < n; ++{x}) {{"

    def if_head(self, c):
        return f"if ({self.cond(c)}) {{"

    def elif_head(self, c):
        return f"}} else if ({self.cond(c)}) {{"

    def switch_head(self, s):
        return f"switch ({self.v(s)}) {{"

    def case_head(self, k):
        return f"case {k}:"

    def case_end(self):
        return f"break{self.semi}"

    def call(self, k):
        return f"step({k}){self.semi}"

    def op(self, op, emit, d, stack):
        k = op[0]
        if k == "fn":
            emit(self.fn_head(op[1])); d[0] += 1
        elif k == "endfn":
            d[0] -= 1; emit("}")
        elif k == "declb":
            emit(self.decl_b(self.v(op[1])))
        elif k == "decli":
            emit(self.decl_i(self.v(op[1])))
        elif k == "setcall":
            emit(f"{self.v(op[1])} = {op[2]}({self.v(op[3])}){self.semi}")
        elif k == "inc":
            n = self.v(op[1]); emit(f"{n} = {n} + 1{self.semi}")
        elif k == "call":
            emit(self.call(op[1]))
        elif k == "callv":
            emit(self.call(self.v(op[1])))
        elif k == "for":
            emit(self.for_head(self.v(op[1]))); d[0] += 1
        elif k == "if":
            emit(self.if_head(op[1])); d[0] += 1
        elif k == "elif":
            d[0] -= 1; emit(self.elif_head(op[1])); d[0] += 1
        elif k in ("endif", "endfor"):
            d[0] -= 1; emit("}")
        elif k == "switch":
            emit(self.switch_head(op[1])); d[0] += 1
        elif k == "case":
            emit(self.case_head(op[1])); d[0] += 1
        elif k == "endcase":
            e = self.case_end()
            if e:
                emit(e)
            d[0] -= 1
        elif k == "endswitch":
            self.switch_tail(emit, d)
            d[0] -= 1; emit("}")
        elif k == "ret":
            emit(f"return {self.v(op[1])}{self.semi}")

    def switch_tail(self, emit, d):
        pass


class Cpp(Brace):
    ext = "cpp"

    def fn_head(self, name):
        return f"int {name}(int cmd, int a, int b, int n) {{"


class C(Cpp):
    ext = "c"

    def decl_b(self, n):
        return f"int {n} = 0;"


class ObjC(C):
    ext = "m"


class Java(Brace):
    ext = "java"
    header = "class T {\n"
    footer = "}\n"
    base_indent = 1

    def fn_head(self, name):
        return f"static int {name}(int cmd, int a, int b, int[] xs) {{"

    def decl_b(self, n):
        return f"boolean {n} = false;"

    def for_head(self, x):
        return f"for (int {x} : xs) {{"


class CSharp(Java):
    ext = "cs"

    def decl_b(self, n):
        return f"bool {n} = false;"

    def for_head(self, x):
        return f"foreach (var {x} in xs) {{"


class TS(Brace):
    ext = "ts"

    def fn_head(self, name):
        return f"function {name}(cmd: number, a: number, b: number, xs: number[]): number {{"

    def decl_b(self, n):
        return f"let {n}: boolean = false;"

    def decl_i(self, n):
        return f"let {n}: number = 0;"

    def for_head(self, x):
        return f"for (const {x} of xs) {{"


class JS(TS):
    ext = "js"

    def fn_head(self, name):
        return f"function {name}(cmd, a, b, xs) {{"

    def decl_b(self, n):
        return f"let {n} = false;"

    def decl_i(self, n):
        return f"let {n} = 0;"


class Dart(Brace):
    ext = "dart"

    def fn_head(self, name):
        return f"int {name}(int cmd, int a, int b, List<int> xs) {{"

    def for_head(self, x):
        return f"for (final {x} in xs) {{"


class Php(Brace):
    ext = "php"
    header = "<?php\n"

    def v(self, n):
        return n if n.isdigit() else "$" + n

    def fn_head(self, name):
        return f"function {name}($cmd, $a, $b, $xs) {{"

    def decl_b(self, n):
        return f"{n} = false;"

    def decl_i(self, n):
        return f"{n} = 0;"

    def for_head(self, x):
        return f"foreach ($xs as {x}) {{"

    def elif_head(self, c):
        return f"}} elseif ({self.cond(c)}) {{"


class Go(Brace):
    ext = "go"
    header = "package p\n\n"
    semi = ""

    def fn_head(self, name):
        return f"func {name}(cmd int, a int, b int, xs []int) int {{"

    def decl_b(self, n):
        return f"{n} := false"

    def decl_i(self, n):
        return f"{n} := 0"

    def for_head(self, x):
        return f"for _, {x} := range xs {{"

    def if_head(self, c):
        return f"if {self.cond(c)} {{"

    def elif_head(self, c):
        return f"}} else if {self.cond(c)} {{"

    def switch_head(self, s):
        return f"switch {s} {{"

    def case_end(self):
        return ""


class Rust(Go):
    ext = "rs"
    header = ""
    semi = ";"

    def fn_head(self, name):
        return f"fn {name}(cmd: i32, a: i32, b: i32, xs: &[i32]) -> i32 {{"

    def decl_b(self, n):
        return f"let mut {n} = false;"

    def decl_i(self, n):
        return f"let mut {n} = 0;"

    def for_head(self, x):
        return f"for &{x} in xs {{"

    def switch_head(self, s):
        return f"match {s} {{"

    def case_head(self, k):
        return f"{k} => {{"

    def case_end(self):
        return None

    def op(self, op, emit, d, stack):
        if op[0] == "endcase":
            d[0] -= 1; emit("}"); return
        super().op(op, emit, d, stack)

    def switch_tail(self, emit, d):
        emit("_ => {}")


class Zig(Rust):
    ext = "zig"
    and_op = "and"

    def fn_head(self, name):
        return f"fn {name}(cmd: i32, a: i32, b: i32, xs: []const i32) i32 {{"

    def decl_b(self, n):
        return f"var {n} = false;"

    def decl_i(self, n):
        return f"var {n}: i32 = 0;"

    def for_head(self, x):
        return f"for (xs) |{x}| {{"

    def if_head(self, c):
        return f"if ({self.cond(c)}) {{"

    def elif_head(self, c):
        return f"}} else if ({self.cond(c)}) {{"

    def switch_head(self, s):
        return f"switch ({s}) {{"

    def op(self, op, emit, d, stack):
        if op[0] == "endcase":
            d[0] -= 1; emit("},"); return
        super().op(op, emit, d, stack)

    def switch_tail(self, emit, d):
        emit("else => {},")


class Swift(Go):
    ext = "swift"
    header = ""

    def fn_head(self, name):
        return f"func {name}(cmd: Int, a: Int, b: Int, xs: [Int]) -> Int {{"

    def decl_b(self, n):
        return f"var {n} = false"

    def decl_i(self, n):
        return f"var {n} = 0"

    def for_head(self, x):
        return f"for {x} in xs {{"

    def switch_tail(self, emit, d):
        emit("default:"); emit(self.ind + "break")


class Kotlin(Brace):
    ext = "kt"
    semi = ""

    def fn_head(self, name):
        return f"fun {name}(cmd: Int, a: Int, b: Int, xs: List<Int>): Int {{"

    def decl_b(self, n):
        return f"var {n} = false"

    def decl_i(self, n):
        return f"var {n} = 0"

    def for_head(self, x):
        return f"for ({x} in xs) {{"

    def switch_head(self, s):
        return f"when ({s}) {{"

    def case_head(self, k):
        return f"{k} -> {{"

    def op(self, op, emit, d, stack):
        if op[0] == "endcase":
            d[0] -= 1; emit("}"); return
        super().op(op, emit, d, stack)

    def switch_tail(self, emit, d):
        emit("else -> {}")


class Indent(Lang):
    """Python / GDScript."""
    true_ = "True"
    false_ = "False"
    var_kw = ""
    and_op = "and"

    def fn_head(self, name):
        return f"def {name}(cmd, a, b, xs):"

    def op(self, op, emit, d, stack):
        k = op[0]
        kw = self.var_kw
        if k == "fn":
            emit(self.fn_head(op[1])); d[0] += 1
        elif k == "endfn":
            d[0] -= 1
        elif k == "declb":
            emit(f"{kw}{op[1]} = {self.false_}")
        elif k == "decli":
            emit(f"{kw}{op[1]} = 0")
        elif k == "setcall":
            emit(f"{op[1]} = {op[2]}({op[3]})")
        elif k == "inc":
            emit(f"{op[1]} = {op[1]} + 1")
        elif k == "call":
            emit(f"step({op[1]})")
        elif k == "callv":
            emit(f"step({op[1]})")
        elif k == "for":
            emit(f"for {op[1]} in xs:"); d[0] += 1
        elif k == "if":
            emit(f"if {self.cond(op[1])}:"); d[0] += 1
        elif k == "elif":
            d[0] -= 1; emit(f"elif {self.cond(op[1])}:"); d[0] += 1
        elif k in ("endif", "endfor"):
            emit("pass"); d[0] -= 1   # the line a brace language spends on `}`
        elif k == "endcase":
            d[0] -= 1
        elif k == "switch":
            emit(self.switch_head(op[1])); d[0] += 1
        elif k == "case":
            emit(self.case_head(op[1])); d[0] += 1
        elif k == "endswitch":
            d[0] -= 1
        elif k == "ret":
            emit(f"return {op[1]}")

    def switch_head(self, s):
        return f"match {s}:"

    def case_head(self, k):
        return f"case {k}:"


class Python(Indent):
    ext = "py"


class GDScript(Indent):
    ext = "gd"
    ind = "\t"
    true_ = "true"
    false_ = "false"
    var_kw = "var "

    def fn_head(self, name):
        return f"func {name}(cmd, a, b, xs):"

    def case_head(self, k):
        return f"{k}:"


class EndLang(Lang):
    """Ruby / Lua / Bash / Elixir: keyword-closed blocks."""
    ind = "  "


class Ruby(EndLang):
    ext = "rb"

    def op(self, op, emit, d, stack):
        k = op[0]
        if k == "fn":
            emit(f"def {op[1]}(cmd, a, b, xs)"); d[0] += 1
        elif k in ("endfn", "endif", "endfor", "endswitch"):
            d[0] -= 1; emit("end")
        elif k == "declb":
            emit(f"{op[1]} = false")
        elif k == "decli":
            emit(f"{op[1]} = 0")
        elif k == "setcall":
            emit(f"{op[1]} = {op[2]}({op[3]})")
        elif k == "inc":
            emit(f"{op[1]} = {op[1]} + 1")
        elif k in ("call", "callv"):
            emit(f"step({op[1]})")
        elif k == "for":
            emit(f"for {op[1]} in xs"); d[0] += 1
        elif k == "if":
            emit(f"if {self.cond(op[1])}"); d[0] += 1
        elif k == "elif":
            d[0] -= 1; emit(f"elsif {self.cond(op[1])}"); d[0] += 1
        elif k == "switch":
            emit(f"case {op[1]}")
        elif k == "case":
            emit(f"when {op[1]}"); d[0] += 1
        elif k == "endcase":
            d[0] -= 1
        elif k == "ret":
            emit(f"return {op[1]}")


class Lua(EndLang):
    ext = "lua"
    has_switch = False

    def cond(self, c):
        if c[0] == "ne":
            return f"{c[1]} ~= {c[2]}"
        return super().cond(c)

    def op(self, op, emit, d, stack):
        k = op[0]
        if k == "fn":
            emit(f"function {op[1]}(cmd, a, b, xs)"); d[0] += 1
        elif k in ("endfn", "endif", "endfor"):
            d[0] -= 1; emit("end")
        elif k == "declb":
            emit(f"local {op[1]} = false")
        elif k == "decli":
            emit(f"local {op[1]} = 0")
        elif k == "setcall":
            emit(f"{op[1]} = {op[2]}({op[3]})")
        elif k == "inc":
            emit(f"{op[1]} = {op[1]} + 1")
        elif k in ("call", "callv"):
            emit(f"step({op[1]})")
        elif k == "for":
            emit(f"for _, {op[1]} in ipairs(xs) do"); d[0] += 1
        elif k == "if":
            emit(f"if {self.cond(op[1])} then"); d[0] += 1
        elif k == "elif":
            d[0] -= 1; emit(f"elseif {self.cond(op[1])} then"); d[0] += 1
        elif k == "ret":
            emit(f"return {op[1]}")


class Bash(EndLang):
    ext = "sh"
    header = "#!/usr/bin/env bash\n"

    def cond(self, c):
        k = c[0]
        if k == "gt":
            return f'[ "${c[1]}" -gt "${c[2]}" ]'
        if k == "ne":
            return f'[ "${c[1]}" -ne {c[2]} ]'
        if k == "eq":
            return f'[ "${c[1]}" -eq {c[2]} ]'
        return f'[ "${c[1]}" -eq 1 ]'

    def op(self, op, emit, d, stack):
        k = op[0]
        if k == "fn":
            emit(f"{op[1]}() {{"); d[0] += 1
            emit('local cmd="$1" a="$2" b="$3"')
        elif k == "endfn":
            d[0] -= 1; emit("}")
        elif k == "declb":
            emit(f"local {op[1]}=0")
        elif k == "decli":
            emit(f"local {op[1]}=0")
        elif k == "setcall":
            emit(f'{op[1]}=$({op[2]} "${op[3]}")')
        elif k == "inc":
            emit(f"{op[1]}=$(({op[1]} + 1))")
        elif k == "call":
            emit(f"step {op[1]}")
        elif k == "callv":
            emit(f'step "${op[1]}"')
        elif k == "for":
            emit(f'for {op[1]} in "$@"; do'); d[0] += 1
        elif k == "endfor":
            d[0] -= 1; emit("done")
        elif k == "if":
            emit(f"if {self.cond(op[1])}; then"); d[0] += 1
        elif k == "elif":
            d[0] -= 1; emit(f"elif {self.cond(op[1])}; then"); d[0] += 1
        elif k == "endif":
            d[0] -= 1; emit("fi")
        elif k == "switch":
            emit(f'case "${op[1]}" in'); d[0] += 1
        elif k == "case":
            emit(f"{op[1]})"); d[0] += 1
        elif k == "endcase":
            emit(";;"); d[0] -= 1
        elif k == "endswitch":
            d[0] -= 1; emit("esac")
        elif k == "ret":
            emit(f'echo "${op[1]}"' if not op[1].isdigit() else "return 0")


class Elixir(EndLang):
    ext = "ex"
    header = "defmodule T do\n"
    footer = "end\n"
    base_indent = 1

    def op(self, op, emit, d, stack):
        k = op[0]
        if k == "fn":
            emit(f"def {op[1]}(cmd, a, b, xs) do"); d[0] += 1
            stack.clear()
        elif k in ("endfn", "endfor"):
            d[0] -= 1; emit("end")
        elif k == "endif":
            if stack and stack[-1] == "cond":
                stack.pop(); d[0] -= 1; emit("true -> nil"); d[0] -= 1; emit("end")
            else:
                d[0] -= 1; emit("end")
        elif k == "declb":
            emit(f"{op[1]} = false")
        elif k == "decli":
            emit(f"{op[1]} = 0")
        elif k == "setcall":
            emit(f"{op[1]} = {op[2]}({op[3]})")
        elif k == "inc":
            emit(f"{op[1]} = {op[1]} + 1")
        elif k in ("call", "callv"):
            emit(f"step({op[1]})")
        elif k == "for":
            emit(f"for {op[1]} <- xs do"); d[0] += 1
            stack.append("for")
        elif k == "if":
            if op[1][0] == "eq":   # first arm of the dispatch chain: a cond
                emit("cond do"); d[0] += 1
                emit(f"{self.cond(op[1])} ->"); d[0] += 1
                stack.append("cond")
            else:
                emit(f"if {self.cond(op[1])} do"); d[0] += 1
                stack.append("if")
        elif k == "elif":
            d[0] -= 1; emit(f"{self.cond(op[1])} ->"); d[0] += 1
        elif k == "switch":
            emit(f"case {op[1]} do"); d[0] += 1
        elif k == "case":
            emit(f"{op[1]} ->"); d[0] += 1
        elif k == "endcase":
            d[0] -= 1
        elif k == "endswitch":
            emit("_ -> nil"); d[0] -= 1; emit("end")
        elif k == "ret":
            emit(f"{op[1]}")

    def render(self, ops):
        # the for/if closers pop the shape stack the opener pushed
        out = []
        d = [self.base_indent]
        stack = []

        def emit(s):
            out.append(self.ind * d[0] + s)

        for op in ops:
            if op[0] in ("endfor",) and stack and stack[-1] == "for":
                stack.pop()
            elif op[0] == "endif" and stack and stack[-1] == "if":
                stack.pop(); d[0] -= 1; emit("end"); continue
            self.op(op, emit, d, stack)
        return "\n".join(out) + "\n"


class Clojure(Lang):
    ext = "clj"
    ind = "  "
    header = "(ns t)\n\n"

    def cond(self, c):
        k = c[0]
        if k == "gt":
            return f"(> {c[1]} {c[2]})"
        if k == "ne":
            return f"(not= {c[1]} {c[2]})"
        if k == "eq":
            return f"(= {c[1]} {c[2]})"
        return c[1]

    def render(self, ops):
        out = []
        d = [0]
        stack = []
        pending_close = []

        def emit(s):
            out.append(self.ind * d[0] + s)

        def close():
            out[-1] += ")"

        for op in ops:
            k = op[0]
            if k == "fn":
                emit(f"(defn {op[1]} [cmd a b xs]"); d[0] += 1
                emit("(let [flag false"); emit("      count 0"); emit("      flag (check a)]")
                d[0] += 1
                stack = ["let"]
            elif k in ("declb", "decli", "setcall"):
                continue
            elif k == "inc":
                emit("(swap! counter inc)")
            elif k in ("call", "callv"):
                emit(f"(step {op[1]})")
            elif k == "for":
                emit(f"(doseq [{op[1]} xs]"); d[0] += 1; stack.append("for")
            elif k == "if":
                if op[1][0] == "eq":
                    emit("(cond"); d[0] += 1
                    emit(f"{self.cond(op[1])}"); emit("(do"); d[0] += 1
                    stack.append("cond")
                else:
                    emit(f"(when {self.cond(op[1])}"); d[0] += 1; stack.append("when")
            elif k == "elif":
                close(); d[0] -= 1
                emit(f"{self.cond(op[1])}"); emit("(do"); d[0] += 1
            elif k in ("endif", "endfor"):
                s = stack.pop()
                if s != "cond":
                    emit("nil")   # the line a brace language spends on `}`
                close(); d[0] -= 1
                if s == "cond":
                    close(); d[0] -= 1
            elif k == "switch":
                emit(f"(case {op[1]}"); d[0] += 1; stack.append("case")
            elif k == "case":
                emit(f"{op[1]}"); emit("(do"); d[0] += 1
            elif k == "endcase":
                close(); d[0] -= 1
            elif k == "endswitch":
                emit("nil"); stack.pop(); close(); d[0] -= 1
            elif k == "ret":
                emit(f"{op[1]}")
            elif k == "endfn":
                close(); close(); d[0] -= 2
        return "\n".join(out) + "\n"


LANGS = {
    "Cpp": Cpp(), "C": C(), "Python": Python(), "TypeScript": TS(), "JavaScript": JS(), "Go": Go(), "Rust": Rust(),
    "Swift": Swift(), "ObjC": ObjC(), "Bash": Bash(), "Java": Java(), "Ruby": Ruby(), "CSharp": CSharp(), "Php": Php(),
    "Lua": Lua(), "Elixir": Elixir(), "Dart": Dart(), "Kotlin": Kotlin(), "GDScript": GDScript(), "Clojure": Clojure(),
    "Zig": Zig(),
}

# Dispatch shapes beyond each language's first switch (test/tanglelangcheck.sh arm (v)): dispatchSwitch's six arms under another
# construct the row lists. Written to Variants/ (a directory the matrix does not read); judged by `tanglelangmatrix.py variants`.
class GoTypeSwitch(Go):
    def switch_head(self, s):
        return f"switch v := any({s}).(type) {{"

    def case_head(self, k):
        return f"case T{k}:"


class GoSelect(Go):
    def switch_head(self, s):
        return "select {"

    def case_head(self, k):
        return f"case <-ch{k}:"


class RubyCaseIn(Ruby):
    def op(self, op, emit, d, stack):
        if op[0] == "case":
            emit(f"in {op[1]}"); d[0] += 1; return
        super().op(op, emit, d, stack)


VARIANTS = {   # file: (language, function name)
    "go_typeswitch.go": (GoTypeSwitch(), "dispatchTypeSwitch"),
    "go_select.go": (GoSelect(), "dispatchSelect"),
    "rb_casein.rb": (RubyCaseIn(), "dispatchCaseIn"),
}


def write_variants(out):
    d = os.path.join(out, "Variants")
    os.makedirs(d, exist_ok=True)
    for name, (L, fn) in VARIANTS.items():
        ops = [(op[0], fn) if op[0] == "fn" else op for op in ir_dispatch_switch()]
        with open(os.path.join(d, name), "w") as f:
            f.write(L.header + L.render(ops) + L.footer)


SMALI = """.class public LT;
.super Ljava/lang/Object;

.method public static tangled(IIII)I
    .registers 8
    const/4 v0, 0x0
""" + "".join(f"    invoke-static {{v0}}, LT;->step(I)V\n    if-lez p1, :skip{k}\n    add-int/lit8 v0, v0, 0x1\n    :skip{k}\n" for k in range(30)) + """    return v0
.end method
"""


def main():
    out = sys.argv[1]
    only = set(sys.argv[2:])
    unknown = only - set(LANGS) - {"Smali", "Variants"}
    if unknown:
        sys.exit("tanglelangfixtures.py: unknown language(s): " + ", ".join(sorted(unknown)))
    for name, L in LANGS.items():
        if only and name not in only:
            continue
        fns = [ir_tangled(), ir_dispatch_if()] + ([ir_dispatch_switch()] if L.has_switch else []) + [ir_pockets()]
        fns += [ir_steer(True), ir_steer(False), ir_cross(True), ir_cross(False)]
        if name in SCOPED:
            fns.append(ir_scope())
        if name in WIDE:
            fns += [ir_wide(True), ir_wide(False), ir_and()]
        body = "\n".join(L.render(f) for f in fns)
        d = os.path.join(out, name)
        os.makedirs(d, exist_ok=True)
        with open(os.path.join(d, f"t.{L.ext}"), "w") as f:
            f.write(L.header + body + L.footer)
    if not only or "Variants" in only:
        write_variants(out)
    if only and "Smali" not in only:
        return
    d = os.path.join(out, "Smali")
    os.makedirs(d, exist_ok=True)
    with open(os.path.join(d, "T.smali"), "w") as f:
        f.write(SMALI)


if __name__ == "__main__":
    main()
