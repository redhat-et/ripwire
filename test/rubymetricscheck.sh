#!/usr/bin/env bash
# rubymetricscheck.sh — gate for Ruby structural-metrics recognition (src/ingest.cpp predicate tables:
# cc_isParamList / isDecisionType / cc_isNestingControl). Ruby parses for symbols, but before the fix the
# cognitive-complexity / params / nesting node-type tables only knew C-family (+ a little Python) node
# kinds, so for Ruby source params/ccx/nest were SILENTLY ALWAYS ZERO. This asserts they are now non-zero
# for a branchy Ruby method, and that a branch-free method scores strictly LESS (guarding against a
# hardcoded constant). Ruby's tree-sitter node kinds are confirmed empirically (method_parameters /
# block_parameters / lambda_parameters for params; if/elsif/unless/while/until/for/when/rescue/conditional
# + the trailing modifier forms for decisions; if/unless/while/until/for/case/case_match/rescue/conditional
# for nesting).
# Usage:  test/rubymetricscheck.sh   |   RIPWIRE_BIN=asan/ripwire test/rubymetricscheck.sh
# Exits non-zero on any failure. Does NOT edit test/regression.sh. Self-contained via mktemp.
set -u
BIN="${1:-${RIPWIRE_BIN:-./build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$PWD/$BIN"
fail=0
ok(){ echo "  PASS  $1" || { fail=1; echo "  FAIL  could not write the PASS line for: $1"; }; return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

DIR="$(mktemp -d)"; trap 'rm -rf "$DIR"' EXIT

# a Ruby method with: 3 params, nested if/while, boolean-operator branches, elsif, case/when, ternary,
# for, begin/rescue, until, and a trailing `unless` modifier — plus a branch-FREE method for the ordering
# assertion.
cat > "$DIR/probe.rb" <<'RUBY'
class Widget
  def branchy(a, b, c)
    if a > 0
      while b > 0
        if a && b || c
          b -= 1
        end
      end
    elsif c
      puts "c"
    end
    case a
    when 1 then 1
    when 2 then 2
    end
    x = a > 0 ? 1 : 2
    for i in 0..a
      puts i
    end
    begin
      puts "x"
    rescue => e
      puts e
    end
    until c
      c = true
    end
    puts "hi" unless a
    x
  end

  def flat(a, b)
    a + b
  end

  def keyword_loops(xs, ys)
    hits = 0
    for x in xs
      for y in ys
        if x == y
          hits += 1
        end
      end
    end
    hits
  end

  def block_loops(xs, ys)
    hits = 0
    xs.each do |x|
      ys.each do |y|
        if x == y
          hits += 1
        end
      end
    end
    hits
  end

  def brace_blocks(xs, ys)
    hits = 0
    xs.each { |x| ys.each { |y| hits += 1 if x == y } }
    hits
  end

  def via_lambda(xs, ys)
    hits = 0
    check = ->(x) {
      if x == 1
        hits += 1
      end
    }
    xs.each { |x| check.call(x) }
    hits
  end

  # Near-miss: `&:save` is a block-argument parameter, not a `block` node, so it must
  # not deepen nesting.
  def near_miss_send(xs)
    xs.each(&:save)
  end

  # Near-miss: a hash literal `{ a: 1 }` must not be mistaken for a brace block.
  def near_miss_hash
    { a: 1 }
  end
end
RUBY

# grab an integer attribute (attr="123") from the <s ...> line of a named symbol.
metric(){ # $1=method name  $2=attr
  "$BIN" "$DIR" --metrics --no-cache 2>/dev/null \
    | grep -oE "n=\"$1\"[^>]*" | grep -oE "$2=\"[0-9]+\"" | grep -oE '[0-9]+' | head -1
}

bp="$(metric branchy params)"; bx="$(metric branchy ccx)"; bn="$(metric branchy nest)"; bc="$(metric branchy cx)"
fx="$(metric flat ccx)"; fp="$(metric flat params)"

# defaults if a metric is absent (would otherwise blank-compare)
bp="${bp:-0}"; bx="${bx:-0}"; bn="${bn:-0}"; bc="${bc:-0}"; fx="${fx:-0}"; fp="${fp:-0}"

[ "$bp" -gt 0 ] && ok "Ruby method params counted (branchy params=$bp)" \
                || no "Ruby method params should be > 0 (got $bp) — cc_isParamList missing method_parameters?"

[ "$bx" -gt 0 ] && ok "Ruby cognitive complexity counted (branchy ccx=$bx)" \
                || no "Ruby ccx should be > 0 (got $bx) — isDecisionType/cc_isNestingControl missing Ruby nodes?"

[ "$bn" -gt 0 ] && ok "Ruby control nesting counted (branchy nest=$bn)" \
                || no "Ruby nest should be > 0 (got $bn) — cc_isNestingControl missing Ruby nodes?"

# not a hardcoded constant: the branch-FREE method must score strictly less than the branchy one.
if [ "$fx" -lt "$bx" ]; then
  ok "branch-free method scores strictly less (flat ccx=$fx < branchy ccx=$bx)"
else
  no "branch-free flat ccx ($fx) should be < branchy ccx ($bx) — metric may be a constant"
fi
if [ "$fx" -eq 0 ]; then ok "branch-free method ccx == 0 (flat)"; else no "branch-free flat ccx should be 0 (got $fx)"; fi
[ "$fp" -gt 0 ] && ok "branch-free method still counts its params (flat params=$fp)" \
                || no "branch-free flat params should be > 0 (got $fp)"

# Ruby block nesting (issue #872): a block deepens nesting like a lambda,
# so block_loops has the same nest as keyword_loops, brace_blocks has nest=2,
# and cx is unchanged on all of them (a block is not a decision).
kl_n="$(metric keyword_loops nest)"; bl_n="$(metric block_loops nest)"; bb_n="$(metric brace_blocks nest)"
kl_c="$(metric keyword_loops cx)"; bl_c="$(metric block_loops cx)"; bb_c="$(metric brace_blocks cx)"
kl_n="${kl_n:-0}"; bl_n="${bl_n:-0}"; bb_n="${bb_n:-0}"
kl_c="${kl_c:-0}"; bl_c="${bl_c:-0}"; bb_c="${bb_c:-0}"

[ "$bl_n" -eq "$kl_n" ] && ok "block_loops nest == keyword_loops nest ($bl_n)" \
                      || no "block_loops nest ($bl_n) should equal keyword_loops nest ($kl_n)"

[ "$bb_n" -eq 2 ] && ok "brace_blocks nest == 2 (got $bb_n)" \
                  || no "brace_blocks nest should be 2 (got $bb_n)"

[ "$bl_c" -eq "$kl_c" ] && ok "block_loops cx unchanged vs keyword_loops ($bl_c)" \
                        || no "block_loops cx ($bl_c) should equal keyword_loops cx ($kl_c)"

[ "$bb_c" -eq "$kl_c" ] && ok "brace_blocks cx unchanged vs keyword_loops ($bb_c)" \
                        || no "brace_blocks cx ($bb_c) should equal keyword_loops cx ($kl_c)"

# Ruby arrow lambda (issue #872 follow-up): `->(x) { }` parses as a `lambda` node whose body is a
# `block`; counting both the lambda and that inner block double-counts nesting. Count the lambda once,
# so via_lambda's nest reflects a single deepening for the lambda (not two).
vl_n="$(metric via_lambda nest)"; vl_n="${vl_n:-0}"
[ "$vl_n" -eq 3 ] && ok "via_lambda nest == 3 (lambda counted once, got $vl_n)" \
                  || no "via_lambda nest should be 3 (lambda counted once, got $vl_n)"

# Near-miss cases: `xs.each(&:save)` and a hash literal must not deepen nesting, so
# their nest must match the branch-free `flat` method.
fn_n="$(metric flat nest)"; nm_send_n="$(metric near_miss_send nest)"; nm_hash_n="$(metric near_miss_hash nest)"
fn_n="${fn_n:-0}"; nm_send_n="${nm_send_n:-0}"; nm_hash_n="${nm_hash_n:-0}"

[ "$nm_send_n" -eq "$fn_n" ] && ok "near_miss_send nest == flat nest ($nm_send_n, &:block-arg not a block)" \
                            || no "near_miss_send nest ($nm_send_n) should equal flat nest ($fn_n)"

[ "$nm_hash_n" -eq "$fn_n" ] && ok "near_miss_hash nest == flat nest ($nm_hash_n, hash literal not a block)" \
                            || no "near_miss_hash nest ($nm_hash_n) should equal flat nest ($fn_n)"

# determinism: two full runs byte-identical.
r1="$("$BIN" "$DIR" --metrics --no-cache 2>/dev/null)"
r2="$("$BIN" "$DIR" --metrics --no-cache 2>/dev/null)"
if [ "$r1" = "$r2" ]; then ok "Ruby --metrics deterministic run-to-run"; else no "Ruby --metrics not deterministic"; fi

[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }
