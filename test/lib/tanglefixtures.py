#!/usr/bin/env python3
"""tanglefixtures.py STAGE DIR — write the tanglecheck.sh fixture tree for one history stage.

STAGE: v1 (the tagged release), wip then c2 (two commits of a side branch merged --no-ff after it), wt (the working tree the gate
judges). lua: the four steer shapes below in Lua, alone (steerluacheck.sh, #873). kotlin and swift: their twins in steerkotlincheck.sh and steerswiftcheck.sh.
dart: the same in Dart (steerdartcheck.sh).
Each function lives in its own file so a row's p= names it alone. Shapes (C++):
  tangled   — new in wt: a depth-6 region, a steering flag set inside it and read 60 statements later (a row).
  sequential — new in wt: 150 flat statements (score 0, no row).
  orchestrator — new in wt: 120 calls to named steps (score 0, no row).
  dispatcher — new in wt: a 30-arm switch, each short arm nesting to depth 4 (flat dispatch: no row).
  shorthelper — new in wt: 30 lines at depth 6 (50 lines or fewer: no row).
  steerfar / steernear — new in wt: a flag set then tested 12 statements later (counted) vs in the next statement (not).
  steercursor — new in wt: a cursor advanced, then read 12 statements later only as a bound (`pos < limit`) and an index
          (`xs[ pos ]`): a position, not a decision (census 11-19, lexCpp's `j`): no steer.
  steerscope — new in wt: a counter `a` rewritten inside a block that then closes; 12 statements later a for head declares a new
          `a` and the loop tests it: the closed block's `a` is out of scope (census 11-19, genPathOf): no steer.
  armnest — new in wt: a 6-arm else-if chain whose short arms nest to depth 7, beside one depth-4 region outside it: the
          arms' nesting is theirs (census 11-19, parseArgs): no row.
  creep — tangled at v1 (depth 4, 40 deep lines); +3 deep lines at c2 and +3 more in wt: each step under the rise rule
          (+5), together over it — the ratchet's row.
  shrink — tangled at v1/c2; wt removes its deep region: credited in <improved> (tangle), no row.
  simplify — ccx 21 at v1/c2, ccx 11 in wt: credited in <improved> (complexity).
  nudge — tangled at v1/c2 (40 deep lines); wt drops 2 of them: under the rise step, so no <improved> entry (and no row).
  crossing — 100 flat lines at v1/c2 (score 0); wt gives it tangled's body: it crossed the bar, a GATING row (rule (b), 11-21).
  harnessmain — new in wt under test/: tangled's body, a row that stays sev="minor" (test code never gates by tangle).
  The RATCHET against the range base (QD-RATCHET-BASE, replay 11-21), three over-bar functions (v1 40 deep lines):
  grow1 — 40 at c2, 42 in wt: the score grew a little, under the rise step and under its best since v1's rise: a ratchet row.
  reflow — 46 at c2 (+6 over v1), wt adds one flat line: its inputs moved but the score is the same tenth: no row (the replay's
          buildGraph in #706, +28 lines at 56.9 -> 56.9, that the tag-best compare flagged).
  settle — 48 at c2 (+8 over v1), 47 in wt: the score fell: no row (the replay's captureTagsFacts 29.2 -> 29.1 in #714).
  The wip stage cuts creep to 5 deep lines on the side branch, whose next commit (c2) grows it back: a version the first-parent
  line never stood at, so it must not become creep's best (r1 would read deep 8->49).
"""
import os
import sys


def write(d, name, text):
    with open(os.path.join(d, "src", name), "w") as f:
        f.write(text)


def deep_block(n, depth_indent):
    pad = " " * depth_indent
    return "".join(f"{pad}total += {k};\n" for k in range(n))


def creep(extra):
    # depth: for(1) if(2) for(3) if(4) -> the deep region is the body of the 4th level
    return overbar("creep", 40 + extra, mult=3, gt=0, mod=2)


def shrink(deep):
    if deep:
        inner = ("            for( int y = 0; y < x; ++y )\n            {\n"
                 "                if( y % 3 )\n                {\n"
                 "                    while( total < y )\n                    {\n"
                 + deep_block(40, 24) +
                 "                    }\n                }\n            }\n")
    else:
        inner = "            total += x;\n"
    tail = "".join(f"        total = total * 5 + {k};\n" for k in range(70))
    return ("int shrink( const std::vector<int>& xs )\n{\n    int total = 0;\n"
            "    for( int x : xs )\n    {\n        if( x > 1 )\n        {\n" + inner +
            "        }\n" + tail + "    }\n    return total;\n}\n")


def simplify(branches):
    arms = "".join(f"    if( x == {k} )\n    {{\n        y += {k};\n    }}\n" for k in range(branches))
    return "int simplify( int x )\n{\n    int y = 0;\n" + arms + "    return y;\n}\n"


def nudge(deep):
    return overbar("nudge", deep, mult=11)


def overbar(name, deep, extra=0, mult=13, gt=2, mod=5):
    # nudge's shape under another name: for(1) if(2) for(3) if(4), `deep` lines at depth 4, a flat tail of 70 + extra lines
    inner = deep_block(deep, 20)
    tail = "".join(f"        total = total * {mult} + {k};\n" for k in range(70 + extra))
    return (f"int {name}( const std::vector<int>& xs )\n{{\n    int total = 0;\n"
            f"    for( int x : xs )\n    {{\n        if( x > {gt} )\n        {{\n"
            "            for( int y = 0; y < x; ++y )\n            {\n"
            f"                if( y % {mod} )\n                {{\n" + inner +
            "                }\n            }\n        }\n" + tail + "    }\n    return total;\n}\n")


def tangled(name="tangled"):
    deep = deep_block(25, 28)
    seq = "".join(f"        total = total + {k};\n" for k in range(60))
    return (f"int {name}( const std::vector<int>& xs )\n{{\n    int total = 0;\n    bool found = false;\n"
            "    for( int x : xs )\n    {\n        if( x > 0 )\n        {\n"
            "            for( int y = 0; y < x; ++y )\n            {\n"
            "                if( y % 2 )\n                {\n"
            "                    while( total < y )\n                    {\n"
            "                        if( total == 7 )\n                        {\n"
            "                            found = true;\n" + deep +
            "                        }\n                        total += 1;\n"
            "                    }\n                }\n            }\n        }\n"
            + seq + "    }\n    if( found )\n    {\n        total *= 2;\n    }\n    return total;\n}\n")


def sequential(name="sequential", n=150):
    return (f"int {name}( int x )\n{{\n    int total = x;\n"
            + "".join(f"    total = total * 7 + {k};\n" for k in range(n)) + "    return total;\n}\n")


def orchestrator():
    steps = "".join(f"int step{k}( int );\n" for k in range(120))
    calls = "".join(f"    x = step{k}( x );\n" for k in range(120))
    return steps + "int orchestrator( int x )\n{\n" + calls + "    return x;\n}\n"


def dispatcher():
    arms = ""
    for k in range(30):
        arms += (f"    case {k}:\n"
                 f"        if( x > {k} )\n        {{\n"
                 f"            for( int i = 0; i < x; ++i )\n            {{\n"
                 f"                if( i == {k} )\n                {{\n"
                 f"                    total += {k};\n                    total *= 2;\n"
                 f"                }}\n            }}\n        }}\n        break;\n")
    return "int dispatcher( int op, int x )\n{\n    int total = 0;\n    switch( op )\n    {\n" + arms + "    }\n    return total;\n}\n"


def shorthelper():
    return ("int shorthelper( const std::vector<int>& xs )\n{\n    int t = 0;\n"
            "    for( int x : xs )\n    {\n        if( x )\n        {\n            for( int y = 0; y < x; ++y )\n            {\n"
            "                if( y )\n                {\n                    while( t < y )\n                    {\n"
            "                        if( t == 3 )\n                        {\n"
            + deep_block(8, 28) +
            "                        }\n                        t += 1;\n                    }\n                }\n            }\n        }\n    }\n"
            "    return t;\n}\n")


def steer(name, gap):
    before = "".join(f"    total = total + {k};\n" for k in range(30))
    between = "".join(f"    total = total * 2 + {k};\n" for k in range(gap))
    after = "".join(f"    total = total - {k};\n" for k in range(30))
    return (f"int {name}( const std::vector<int>& xs )\n{{\n    int total = 0;\n    bool seen = false;\n" + before +
            "    for( int x : xs )\n    {\n        if( x == 3 )\n        {\n            seen = true;\n        }\n    }\n"
            + between + "    if( seen )\n    {\n        total += 1;\n    }\n" + after + "    return total;\n}\n")


def steercursor():
    before = "".join(f"    total = total + {k};\n" for k in range(30))
    between = "".join(f"    total = total * 2 + {k};\n" for k in range(12))
    after = "".join(f"    total = total - {k};\n" for k in range(30))
    return ("int steercursor( const std::vector<int>& xs, int limit )\n{\n    int total = 0;\n    int pos = 0;\n" + before +
            "    for( int x : xs )\n    {\n        if( x == 3 )\n        {\n            pos += 2;\n        }\n    }\n"
            + between + "    if( pos < limit && xs[ pos ] == 3 )\n    {\n        total += 1;\n    }\n" + after + "    return total;\n}\n")


def steerscope():
    before = "".join(f"    total = total + {k};\n" for k in range(30))
    between = "".join(f"    total = total * 2 + {k};\n" for k in range(12))
    after = "".join(f"    total = total - {k};\n" for k in range(30))
    return ("int steerscope( const std::vector<int>& xs )\n{\n    int total = 0;\n" + before +
            "    {\n        int a = 0;\n        for( int x : xs )\n        {\n            if( x == 3 )\n            {\n                a += 1;\n"
            "            }\n        }\n        total += a;\n    }\n"
            + between + "    for( int a = 0;; )\n    {\n        if( a == 5 )\n        {\n            break;\n        }\n        a = a + 1;\n    }\n"
            + after + "    return total;\n}\n")


# A steer body for a language whose statements need no terminator: its head (signature and declarations), then 30 statements,
# the loop that writes, `gap` statements, the test, 30 more, then its tail.
def steer_body(head, loop, gap, test, tail, end=""):
    def pad(op, n):
        return "".join(f"    total = total {op} {k}{end}\n" for k in range(n))
    return head + pad("+", 30) + loop + pad("* 2 +", gap) + test + pad("-", 30) + tail


# The steer shapes in Lua (#873, steerluacheck.sh): the same bodies, `local` for the declarations and `t[i]` for the index.
def lua_fn(sig, decls, loop, gap, test):
    return steer_body(f"local function {sig}\n    local total = 0\n{decls}", loop, gap, test, "    return total\nend\n")


def lua_steer(name, gap):
    return lua_fn(f"{name}(xs)", "    local seen = false\n",
                  "    for _, x in ipairs(xs) do\n        if x == 3 then\n            seen = true\n        end\n    end\n", gap,
                  "    if seen then\n        total = total + 1\n    end\n")


def lua_steer_gap(name, line, n):
    """steernear's body with n lines `line.format(k)` between the write and the test."""
    return lua_steer(name, 0).replace("    if seen then", "".join("    " + line.format(k) + "\n" for k in range(n)) + "    if seen then")


def lua_steerlocals():
    # six `local` declarations as the gap: six statements, too near (a `local v = 1` is one, not its inner assignment too)
    return lua_steer_gap("steerlocals", "local v{0} = {0}", 6)


def lua_steerelseif():
    # steerfar's flag tested by an `elseif` (Lua's own statement, not a nested if): counted
    return lua_steer("steerelseif", 12).replace("    if seen then", "    if total == 0 then\n        total = 1\n    elseif seen then")


def lua_steercalls():
    # twelve bare call statements as the gap: Lua wraps no call in a statement node, so each is a step only through the row's
    # statement clock (a member of a block): twelve steps, far, steer=1
    return lua_steer_gap("steercalls", "print({0})", 12)


def lua_steercomments():
    # twelve comment lines as the gap: a comment is no step, so still near, no steer=
    return lua_steer_gap("steercomments", "-- note {0}", 12)


def lua_steerelseifgap():
    # a six-arm if / elseif chain as the gap, one assignment per arm: the `if`, its five `elseif` clauses and the six assignments
    # are twelve steps, far, steer=1 -- an elseif link counts as one step, as C's linked `else if` and Kotlin's else-if do
    chain = "    if total == 0 then\n        total = 1\n" + "".join(
        f"    elseif total == {k} then\n        total = {k + 1}\n" for k in range(1, 6)) + "    end\n"
    return lua_steer("steerelseifgap", 0).replace("    if seen then", chain + "    if seen then")


def lua_steercursor():
    return lua_fn("steercursor(xs, limit)", "    local pos = 1\n",
                  "    for _, x in ipairs(xs) do\n        if x == 3 then\n            pos = pos + 2\n        end\n    end\n", 12,
                  "    if pos < limit and xs[pos] == 3 then\n        total = total + 1\n    end\n")


def lua_steerscope():
    return lua_fn("steerscope(xs)", "",
                  "    do\n        local a = 0\n        for _, x in ipairs(xs) do\n            if x == 3 then\n                a = a + 1\n"
                  "            end\n        end\n        total = total + a\n    end\n", 12,
                  "    for a = 0, 10 do\n        if a == 5 then\n            break\n        end\n        total = total + a\n    end\n")


# The steer shapes in Kotlin (#873, steerkotlincheck.sh): the same bodies, `var` for the declarations and `xs[i]` for the index.
def kt_fn(sig, decls, loop, gap, test):
    return steer_body(f"fun {sig}: Int {{\n    var total = 0\n{decls}", loop, gap, test, "    return total\n}\n")


def kt_steer(name, gap):
    return kt_fn(f"{name}(xs: List<Int>)", "    var seen = false\n",
                 "    for (x in xs) {\n        if (x == 3) {\n            seen = true\n        }\n    }\n", gap,
                 "    if (seen) {\n        total += 1\n    }\n")


def kt_steerval():
    # steerfar with the flag a `val` the loop never writes: a val cannot be rewritten, so it never steers
    return (kt_steer("steerval", 12).replace("    var seen = false\n", "    val seen = false\n")
            .replace("            seen = true\n", "            total += 1\n"))


def kt_steercomment():
    # steerfar's flag tested 4 statements after its loop, with 12 comment lines and a jump label between: neither is a step
    comments = "".join(f"    // note {k}\n" if k % 2 == 0 else f"    /* note {k} */\n" for k in range(12))
    return kt_fn("steercomment(xs: List<Int>)", "    var seen = false\n",
                 "    for (x in xs) {\n        if (x == 3) {\n            seen = true\n        }\n    }\n", 4,
                 comments + "    checked@\n    if (seen) {\n        total += 1\n    }\n")


def kt_steercursor():
    return kt_fn("steercursor(xs: List<Int>, limit: Int)", "    var pos = 0\n",
                 "    for (x in xs) {\n        if (x == 3) {\n            pos += 2\n        }\n    }\n", 12,
                 "    if (pos < limit && xs[pos] == 3) {\n        total += 1\n    }\n")


def kt_steerscope():
    return kt_fn("steerscope(xs: List<Int>)", "",
                 "    run {\n        var a = 0\n        for (x in xs) {\n            if (x == 3) {\n                a += 1\n"
                 "            }\n        }\n        total += a\n    }\n", 12,
                 "    for (a in 0..10) {\n        if (a == 5) {\n            break\n        }\n        total += a\n    }\n")


KT_SCOPE_RUN = ("    run {\n        var a = 0\n        for (x in xs) {\n            if (x == 3) {\n                a += 1\n"
                "            }\n        }\n")
KT_SCOPE_TEST = "    if (a == 5) {\n        total += 1\n    }\n"


def kt_steerscopeif():
    # steerscope's twin with no for head: the closed lambda's `a` read by a plain `if`, 12 statements later, is out of scope
    return kt_fn("steerscopeif(xs: List<Int>)", "", KT_SCOPE_RUN + "        total += a\n    }\n", 12, KT_SCOPE_TEST)


def kt_steerscopein():
    # the same read inside the `run { … }`, before it closes: in scope, so it steers
    return kt_fn("steerscopein(xs: List<Int>)", "", KT_SCOPE_RUN, 12, KT_SCOPE_TEST + "    }\n")


def kt_steerinner(name, opener):
    # steerfar's rewritten flag, then `opener` opens a scope holding the 12 statements and the test (it may name a new `seen`)
    return kt_fn(f"{name}(xs: List<Int>)", "    var seen = false\n",
                 "    for (x in xs) {\n        if (x == 3) {\n            seen = true\n        }\n    }\n" + opener, 12,
                 "    if (seen) {\n        total += 1\n    }\n    }\n")


def kt_steerafter(name, test):
    # steerfar's rewritten flag, then 12 statements, then `test`
    return kt_fn(f"{name}(xs: List<Int>)", "    var seen = false\n",
                 "    for (x in xs) {\n        if (x == 3) {\n            seen = true\n        }\n    }\n", 12, test)


def kt_steermember():
    # a never-written outer `val seen`, then a local class whose own `seen` member its init rewrites, 12 statements, the test
    return kt_fn("steermember(xs: List<Int>)", "    val seen = xs.isEmpty()\n",
                 "    class Holder {\n        var seen = false\n        init {\n            seen = true\n        }\n    }\n", 12,
                 "    if (seen) {\n        total += 1\n    }\n")


def kt_steerwhenbind():
    # steerfar's rewritten flag, then `when (val seen = …)` whose `else` arm holds the 12 statements and the test: the subject's
    # binding hides the outer flag
    return kt_fn("steerwhenbind(xs: List<Int>)", "    var seen = false\n",
                 "    for (x in xs) {\n        if (x == 3) {\n            seen = true\n        }\n    }\n"
                 "    when (val seen = xs.isEmpty()) {\n        else -> {\n", 12,
                 "    if (seen) {\n        total += 1\n    }\n        }\n    }\n")


def armnest():
    arms = ""
    for k in range(6):
        kw = "if" if k == 0 else "else if"
        arms += (f"    {kw}( op == {k} )\n    {{\n"
                 f"        for( int a = 0; a < x; ++a )\n        {{\n"
                 f"            if( a > {k} )\n            {{\n"
                 f"                while( total < a )\n                {{\n"
                 f"                    if( total == {k} )\n                    {{\n"
                 f"                        for( int b = 0; b < a; ++b )\n                        {{\n"
                 f"                            if( b == {k} )\n                            {{\n"
                 f"                                total += {k};\n"
                 f"                            }}\n                        }}\n                    }}\n"
                 f"                    total += 1;\n                }}\n            }}\n        }}\n    }}\n")
    outside = ("    for( int a = 0; a < x; ++a )\n    {\n        if( a > 2 )\n        {\n"
               "            for( int b = 0; b < a; ++b )\n            {\n                if( b == 1 )\n                {\n"
               "                    total += a;\n                    total *= 3;\n"
               "                }\n            }\n        }\n    }\n")
    tail = "".join(f"    total = total * 3 + {k};\n" for k in range(30))
    return "int armnest( int op, int x )\n{\n    int total = 0;\n" + arms + outside + tail + "    return total;\n}\n"


def write_swift_branches(fixture, flag, maybe):
    # Guard and repeat-while conditions are reads; a name a switch arm binds hides the flag in that arm.
    leave = "    guard {} else {{ return total }}\n"
    fixture("steerguardread", flag, "", test=leave.format("!seen"))
    fixture("steerguardnear", flag, "", gap=0, test=leave.format("!seen"))
    fixture("steerguardsecond", flag, "", test=leave.format("flag, !seen"))
    fixture("steerguardfirst", maybe, "", test=leave.format("!seen, let seen = maybe, seen"))
    fixture("steerguardbound", maybe, "", test=leave.format("let seen = maybe, seen"))
    again = "    repeat {{\n        total += 1\n{}    }} while !seen\n"
    fixture("steerrepeat", flag, "", test=again.format(""))
    fixture("steerrepeatnear", flag, "", gap=0, test=again.format(""))
    fixture("steerrepeatwrite", flag, "", test=again.format("        seen = total > 3\n"))
    fixture("steerrepeatlocal", flag, "", test=again.format("        let seen = flag\n        print(seen)\n"))
    arm = "    switch maybe {{\n    case {}:\n"
    rest = "    default: break\n    }\n"
    fixture("steerarm", maybe + arm.format("let .some(seen)"), "seen", close=rest)
    fixture("steerarminner", maybe + arm.format(".some(let seen)"), "seen", close=rest)
    fixture("steerarmoptional", maybe + arm.format("let seen?"), "seen", close=rest)
    fixture("steerarmtuple", flag + "    switch (flag, 1) {\n    case let (seen, n):\n        print(n)\n", "seen", close="    }\n")
    fixture("steerarmafter", maybe + arm.format("let .some(seen)") + "        print(seen)\n" + rest, "seen")
    fixture("steerarmother", maybe + arm.format("let .some(seen)") + "        print(seen)\n    default:\n", "seen", close="    }\n")
    fixture("steerarmplain", maybe + arm.format(".some(true)"), "seen", close=rest)
    fixture("steerarmvalue", maybe + arm.format(".some(seen)"), "seen", close=rest)
    # The value a clause binds is read before the clause's name hides the flag; the next clause already sees the new name.
    fixture("steerinitguard", flag, "", test=leave.format("let seen = Optional(seen), seen"))
    fixture("steerinitif", flag, "let seen = Optional(seen), seen")
    fixture("steerinitwhile", flag, "", test="    while let seen = Optional(seen), seen {\n        total += 1\n        break\n    }\n")
    fixture("steerinittuple", flag, "case let (seen, n) = (seen, 1), seen, n > 0")
    fixture("steerinitnext", maybe, "let seen = maybe, let other = Optional(seen), other")


def write_swift_comparisons(fixture, flag):
    # #1182. The grammar hands an order comparison the rest of the condition: the flag there is a read, a bound still is not.
    fixture("steerafterless", flag, "total < 9 && !seen")
    fixture("steerbeforeless", flag, "!seen && total < 9")
    fixture("steerafterlessor", flag, "total < 9 || seen")
    fixture("steerafterlesschain", flag, "total < 9 && total > 3 && flag && seen")
    fixture("steerafterlessdefault", flag + "    let most: Int? = nil\n", "total < most ?? 9 && !seen")
    fixture("steerafterlesswhile", flag, "", test="    while total < 9 && !seen {\n        total += 1\n    }\n")
    fixture("steerafterlessrepeat", flag, "", test="    repeat {\n        total += 1\n    } while total < 9 && !seen\n")
    fixture("steerafterlessguard", flag, "", test="    guard total < 9 && !seen else { return total }\n")
    cursor = "    var pos = 0\n    pos += 1\n"
    fixture("steerboundleft", cursor, "pos < 9 && flag")
    fixture("steerboundright", cursor, "total < pos && flag")
    fixture("steerboundlater", cursor, "total < 9 && flag && total < pos")


def write_swift(d):
    # Keep each function above the tangle length floor even when its flag is read immediately.
    def fixture(name, setup, condition, gap=12, close="", test=None):
        line = "    total += 1\n"
        test = test if test is not None else f"    if {condition} {{ total += 1 }}\n"
        body = (f"func {name}(_ xs: [Int], _ flag: Bool) -> Int {{\n    var total = 0\n"
                + line * 26 + setup + line * gap
                + test + close + line * 26 + "    return total\n}\n")
        write(d, name + ".swift", body)

    loop = "    for x in xs {\n        if x == 0 { seen = true }\n    }\n"
    flag = "    var seen = false\n" + loop
    fixture("steerfar", flag, "seen")
    fixture("steernear", flag, "seen", gap=0)
    fixture("steercomment", flag + "    // not a step\n" * 12, "seen", gap=2)
    fixture("steercursor", "    var pos = 0\n    pos += 1\n", "pos < xs.count && xs[pos] == 0")
    fixture("steerindex", "    var pos = 0\n    pos += 1\n", "xs[pos] == 0")
    inner = "    do {\n        var flag = false\n        flag = true\n"
    fixture("steerscope", inner + "    }\n", "flag")
    fixture("steerscopein", inner, "flag", close="    }\n")
    fixture("steerlet", flag + "    do {\n        let seen = flag\n", "seen", close="    }\n")
    fixture("steerfor", flag + "    for seen in [flag] {\n", "seen", close="    }\n")
    closure = "    let check = { (seen: Bool) in\n"
    fixture("steerparam", flag + closure, "seen", close="    }\n    check(flag)\n")
    fixture("steerafter", flag + closure + "        print(seen)\n    }\n    check(flag)\n", "seen")
    fixture("steertyped", "    var seen: Bool = flag\n" + loop, "seen")
    fixture("steercount", "    var n = 0\n    n += 1\n", "n == 1")
    write(d, "accept.swift", "func accept(seen: Bool) -> Bool { seen }\n")
    fixture("steerlabel", flag, "accept(seen: flag)")
    fixture("steerarg", flag, "accept(seen: seen)")
    # An optional binding or a closure capture named like the flag: the inner name hides it, only while it is in scope.
    maybe = flag + "    let maybe: Bool? = flag\n"
    fixture("steeriflet", maybe + "    if let seen = maybe {\n", "seen", close="    }\n")
    fixture("steerwhilelet", maybe + "    while let seen = maybe {\n", "seen", close="    }\n")
    fixture("steerifafter", maybe + "    if let seen = maybe { print(seen) }\n", "seen")
    fixture("steerifelse", maybe + "    if let seen = maybe { print(seen) } else {\n", "seen", close="    }\n")
    fixture("steeriffirst", maybe, "seen, let seen = maybe, seen")
    guard = "    do {\n        guard let seen = maybe else { return total }\n"
    fixture("steerguard", maybe + guard, "seen", close="    }\n")
    fixture("steerguardafter", maybe + guard + "        print(seen)\n    }\n", "seen")
    capture = "    let check = { [seen = maybe ?? false] in\n"
    fixture("steercapture", maybe + capture, "seen", close="    }\n    check()\n")
    fixture("steercaptureafter", maybe + capture + "        print(seen)\n    }\n    check()\n", "seen")
    # CodeRabbit on #1120. A catch binding hides the flag in its handler; a guard name does not reach its own else body.
    catch = "    do {\n        try work()\n    } catch let seen"
    fixture("steercatch", flag + catch + " {\n", "seen", close="    }\n")
    fixture("steercatchas", flag + catch + " as MyError {\n", "seen", close="    }\n")
    fixture("steercatchafter", flag + catch + " {\n        print(seen)\n    }\n", "seen")
    fixture("steerguardelse", maybe + "    do {\n        guard let seen = maybe else {\n", "seen",
            close="            return total\n        }\n        print(seen)\n    }\n")
    # A nested function's own parameter name hides the flag in that function; an external label alone does not.
    fixture("steerfuncparam", flag + "    func inner(_ seen: Bool) -> Int {\n", "seen", close="        return 0\n    }\n    total += inner(flag)\n")
    fixture("steerfunclabel", flag + "    func inner(seen other: Bool) -> Int {\n", "seen",
            close="        return 0\n    }\n    total += inner(seen: flag)\n")
    fixture("steerfuncafter", flag + "    func inner(_ seen: Bool) -> Int {\n        return seen ? 1 : 0\n    }\n    total += inner(flag)\n", "seen")
    # Each name of a tuple pattern hides the flag.
    fixture("steertuple", flag + "    do {\n        let (seen, other) = (flag, flag)\n        print(other)\n", "seen", close="    }\n")
    fixture("steerfortuple", flag + "    for (seen, n) in [(flag, 1)] {\n        print(n)\n", "seen", close="    }\n")
    fixture("steertupleafter", flag + "    do {\n        let (seen, other) = (flag, flag)\n        print(seen, other)\n    }\n", "seen")
    # A switch subject and every condition clause are reads; a name an earlier clause binds is not the flag.
    fixture("steerswitch", flag, "", test="    switch seen {\n    case true: total += 1\n    default: break\n    }\n")
    fixture("steerclause", flag, "flag, seen")
    fixture("steerwhileclause", flag, "", test="    while flag, seen {\n        total += 1\n        break\n    }\n")
    fixture("steerclausebound", maybe, "flag, let seen = maybe, seen")
    fixture("steerclausetuple", maybe + "    let pair = (flag, 1)\n", "case let (seen, n) = pair, seen, n > 0")
    write_swift_branches(fixture, flag, maybe)
    write_swift_comparisons(fixture, flag)


def write_kotlin(d):
    # the Kotlin steer shapes (steerkotlincheck.sh)
    write(d, "steerfar.kt", kt_steer("steerfar", 12))
    write(d, "steernear.kt", kt_steer("steernear", 0))
    write(d, "steerval.kt", kt_steerval())
    write(d, "steercursor.kt", kt_steercursor())
    write(d, "steercomment.kt", kt_steercomment())
    write(d, "steerscope.kt", kt_steerscope())
    write(d, "steerscopeif.kt", kt_steerscopeif())
    write(d, "steerscopein.kt", kt_steerscopein())
    write(d, "steerdestructure.kt", kt_steerinner("steerdestructure", "    run {\n        val (seen, n) = Pair(xs.size > 3, xs.size)\n"))
    write(d, "steerforpair.kt", kt_steerinner("steerforpair", "    for ((seen, n) in xs.map { (it == 3) to it }) {\n"))
    write(d, "steernested.kt", kt_steerinner("steernested", "    run {\n"))
    write(d, "steermember.kt", kt_steermember())
    write(d, "steerlambdaparam.kt", kt_steerinner("steerlambdaparam", "    listOf(false).forEach { seen ->\n"))
    write(d, "steerlambdapair.kt", kt_steerinner("steerlambdapair", "    xs.map { (it == 3) to it }.forEach { (seen, n) ->\n"))
    write(d, "steerlambdaitem.kt", kt_steerinner("steerlambdaitem", "    listOf(false).forEach { item ->\n"))
    write(d, "steercatch.kt", kt_steerinner("steercatch", "    try {\n        total += 1\n    } catch (seen: Exception) {\n"))
    write(d, "steerwhenbind.kt", kt_steerwhenbind())
    write(d, "steerwhensubject.kt", kt_steerafter("steerwhensubject", "    when (val seen = xs.isEmpty()) {\n        else -> total += 1\n    }\n"))
    write(d, "steerdowhile.kt", kt_steerafter("steerdowhile", "    do {\n        seen = false\n    } while (seen)\n"))
    write(d, "steerdowhilefar.kt", kt_steerafter("steerdowhilefar", "    do {\n        total += 1\n    } while (seen)\n"))
    write(d, "steernamedarg.kt", kt_steerafter("steernamedarg", "    if (accept(seen = false)) {\n        total += 1\n    }\n"))
    write(d, "steerargread.kt", kt_steerafter("steerargread", "    if (accept(seen)) {\n        total += 1\n    }\n"))


# The steer shapes in Dart (#873, steerdartcheck.sh): the same bodies with semicolons, `var` for the declarations.
def dt_fn(sig, decls, loop, gap, test):
    return steer_body(f"int {sig} {{\n  var total = 0;\n{decls}", loop, gap, test, "  return total;\n}\n", ";")


DT_LOOP = "  for (final x in xs) {\n    if (x == 3) {\n      seen = true;\n    }\n  }\n"
DT_TEST = "  if (seen) {\n    total += 1;\n  }\n"
DT_FLAG = "  var seen = false;\n"


def dt_steer(name, gap, decl=DT_FLAG):
    return dt_fn(f"{name}(List<int> xs)", decl, DT_LOOP, gap, DT_TEST)


def dt_steerinner(name, opener):
    # steerfar's rewritten flag, then `opener` opens a scope holding the 12 statements and the test (it may name a new `seen`)
    end = "  return total;\n  }\n" if " inner(" in opener else "  });\n" if "((" in opener else "  }\n"
    return dt_fn(f"{name}(List<int> xs)", DT_FLAG, DT_LOOP + opener, 12, DT_TEST + end)


def dt_steerafter(name, test, gap=12, decl=DT_FLAG, loop=DT_LOOP):
    # a rewritten local, then `gap` statements, then `test`
    return dt_fn(f"{name}(List<int> xs)", decl, loop, gap, test)


DT_SCOPE = "  {\n    var a = 0;\n    for (final x in xs) {\n      if (x == 3) {\n        a += 1;\n      }\n    }\n"


def write_dart(d):
    # the Dart steer shapes (steerdartcheck.sh)
    write(d, "steerfar.dart", dt_steer("steerfar", 12))
    write(d, "steernear.dart", dt_steer("steernear", 0))
    write(d, "steerfinal.dart", dt_steer("steerfinal", 12, "  final seen = xs.isEmpty;\n").replace("      seen = true;\n", "      total += 1;\n"))
    write(d, "steertyped.dart", dt_steer("steertyped", 12, "  bool seen = false;\n"))
    write(d, "steernullable.dart", dt_steer("steernullable", 12, "  bool? seen = false;\n").replace("  if (seen) {", "  if (seen == true) {"))
    write(d, "steercursor.dart", dt_fn("steercursor(List<int> xs, int limit)", "  var pos = 0;\n",
                                         "  for (final x in xs) {\n    if (x == 3) {\n      pos += 2;\n    }\n  }\n", 12,
                                         "  if (pos < limit) {\n    total += 1;\n  }\n  if (xs[pos] == 3) {\n    total += 1;\n  }\n"))
    comments = "".join(f"  // note {k}\n" if k % 2 == 0 else f"  /* note {k} */\n" for k in range(12))
    write(d, "steercomment.dart", dt_fn("steercomment(List<int> xs)", DT_FLAG, DT_LOOP, 4,
                                          comments + "  checked:\n  if (seen) {\n    total += 1;\n  }\n"))
    write(d, "steerscope.dart", dt_fn("steerscope(List<int> xs)", "", DT_SCOPE + "    total += a;\n  }\n", 12,
                                        "  for (var a = 0; a < 10; a++) {\n    if (a == 5) {\n      break;\n    }\n    total += a;\n  }\n"))
    write(d, "steerscopeif.dart", dt_fn("steerscopeif(List<int> xs)", "", DT_SCOPE + "    total += a;\n  }\n", 12, "  if (a == 5) {\n    total += 1;\n  }\n"))
    write(d, "steerscopein.dart", dt_fn("steerscopein(List<int> xs)", "", DT_SCOPE, 12, "  if (a == 5) {\n    total += 1;\n  }\n  }\n"))
    write(d, "steerdestructure.dart", dt_steerinner("steerdestructure", "  {\n    var (seen, n) = (xs.length > 3, xs.length);\n"))
    write(d, "steerforin.dart", dt_steerinner("steerforin", "  for (final seen in [false]) {\n"))
    write(d, "steerforpattern.dart", dt_steerinner("steerforpattern", "  for (final (seen, n) in [(false, 1)]) {\n"))
    write(d, "steerdeeppattern.dart", dt_steerinner("steerdeeppattern", "  {\n    var [[[[[[[[[[seen]]]]]]]]]] = deep;\n"))
    write(d, "steerforhead.dart", dt_fn("steerforhead(List<int> xs)", "", "  for (var i = 0; i < 20; i++) {\n", 12, "  if (i == 5) {\n    total += 1;\n  }\n  }\n"))
    write(d, "steermember.dart", dt_steer("steermember", 12, "  var seen = ''.codeUnits;\n"))
    write(d, "steermembers.dart", dt_steer("steermembers", 12, "  var k = 0, seen = ''.codeUnits;\n"))
    write(d, "steerinitcomment.dart", dt_steer("steerinitcomment", 12, "  var k = 0, seen /* flag */ = false;\n"))
    write(d, "steernested.dart", dt_steerinner("steernested", "  {\n"))
    write(d, "steerclosureparam.dart", dt_steerinner("steerclosureparam", "  [false].forEach((seen) {\n"))
    write(d, "steerclosureitem.dart", dt_steerinner("steerclosureitem", "  [false].forEach((item) {\n"))
    write(d, "steerlocalfn.dart", dt_steerinner("steerlocalfn", "  int inner(bool seen) {\n"))
    write(d, "steeroptional.dart", dt_steerinner("steeroptional", "  int inner([bool seen = false]) {\n"))
    write(d, "steerfnparam.dart", dt_steerinner("steerfnparam", "  int inner(bool seen(int q)) {\n"))
    write(d, "steerfnparamitem.dart", dt_steerinner("steerfnparamitem", "  int inner(bool item(int seen)) {\n"))
    write(d, "steercatchnote.dart", dt_steerinner("steercatchnote", "  try {\n    total += 1;\n  } catch (seen) /* note */ {\n"))
    write(d, "steercatch.dart", dt_steerinner("steercatch", "  try {\n    total += 1;\n  } catch (seen) {\n"))
    write(d, "steernamedarg.dart", dt_steerafter("steernamedarg", "  if (accept(seen: false)) {\n    total += 1;\n  }\n"))
    write(d, "steerargread.dart", dt_steerafter("steerargread", "  if (accept(seen)) {\n    total += 1;\n  }\n"))
    write(d, "steernamedvalue.dart", dt_steerafter("steernamedvalue", "  if (accept(value: seen.hashCode)) {\n    total += 1;\n  }\n"))
    write(d, "steerswitch.dart", dt_steerafter("steerswitch", "  switch (seen) {\n    case true:\n      total += 1;\n    default:\n      break;\n  }\n"))
    write(d, "steerprefix.dart", dt_steerafter("steerprefix", "  if (hits == 3) {\n    total += 1;\n  }\n", decl="  var hits = 0;\n",
                                                loop="  for (final x in xs) {\n    if (x == 3) {\n      ++hits;\n    }\n  }\n"))
    write(d, "steermembername.dart", dt_steerafter("steermembername", "  if (xs.isEmpty) {\n    total += 1;\n  }\n", decl="  var isEmpty = false;\n",
                                                    loop="  for (final x in xs) {\n    if (x == 3) {\n      isEmpty = true;\n    }\n  }\n"))
    write(d, "steermemberobject.dart", dt_steerafter("steermemberobject", "  if (isEmpty.hashCode == 1) {\n    total += 1;\n  }\n", decl="  var isEmpty = false;\n",
                                                      loop="  for (final x in xs) {\n    if (x == 3) {\n      isEmpty = true;\n    }\n  }\n"))


def main():
    stage, d = sys.argv[1], sys.argv[2]
    os.makedirs(os.path.join(d, "src"), exist_ok=True)
    if stage == "lua":
        write(d, "steerfar.lua", lua_steer("steerfar", 12))
        write(d, "steernear.lua", lua_steer("steernear", 0))
        write(d, "steerlocals.lua", lua_steerlocals())
        write(d, "steerelseif.lua", lua_steerelseif())
        write(d, "steercursor.lua", lua_steercursor())
        write(d, "steerscope.lua", lua_steerscope())
        write(d, "steercalls.lua", lua_steercalls())
        write(d, "steercomments.lua", lua_steercomments())
        write(d, "steerelseifgap.lua", lua_steerelseifgap())
        return
    if stage == "swift":
        write_swift(d)
        return
    if stage == "kotlin":
        write_kotlin(d)
        return
    if stage == "dart":
        write_dart(d)
        return
    hdr = "#include <vector>\n"
    extra = {"v1": 0, "wip": -35, "c2": 3, "wt": 6}[stage]
    write(d, "creep.cpp", hdr + creep(extra))
    write(d, "shrink.cpp", hdr + shrink(stage != "wt"))
    write(d, "simplify.cpp", simplify(20 if stage != "wt" else 10))
    write(d, "nudge.cpp", hdr + nudge(40 if stage != "wt" else 38))
    if stage != "wt":
        write(d, "crossing.cpp", sequential("crossing", 100))
    write(d, "grow1.cpp", hdr + overbar("grow1", 42 if stage == "wt" else 40, mult=17))
    write(d, "reflow.cpp", hdr + overbar("reflow", 40 if stage == "v1" else 46, extra=1 if stage == "wt" else 0, mult=19))
    write(d, "settle.cpp", hdr + overbar("settle", {"v1": 40, "wt": 47}.get(stage, 48), mult=23))
    if stage == "wt":
        write(d, "crossing.cpp", hdr + tangled("crossing"))
        os.makedirs(os.path.join(d, "test"), exist_ok=True)
        with open(os.path.join(d, "test", "harness.cpp"), "w") as f:
            f.write(hdr + tangled("harnessmain"))
        write(d, "tangled.cpp", hdr + tangled())
        write(d, "sequential.cpp", sequential())
        write(d, "orchestrator.cpp", orchestrator())
        write(d, "dispatcher.cpp", dispatcher())
        write(d, "shorthelper.cpp", hdr + shorthelper())
        write(d, "steerfar.cpp", hdr + steer("steerfar", 12))
        write(d, "steernear.cpp", hdr + steer("steernear", 0))
        write(d, "steercursor.cpp", hdr + steercursor())
        write(d, "armnest.cpp", armnest())
        write(d, "steerscope.cpp", hdr + steerscope())


if __name__ == "__main__":
    main()
