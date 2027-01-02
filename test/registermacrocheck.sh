#!/usr/bin/env bash
# registermacrocheck.sh — P2.2 (agent-friction round, 2026-08-29) gate: self-registering test/benchmark
# macros must never surface as dead-code.
#
# THE DEFECT THIS PINS. A doctest/Catch2 TEST_CASE (and a GoogleTest TEST/TEST_F/TEST_P, and a Google
# Benchmark BENCHMARK) registers itself through a STATIC INITIALIZER at file scope — invisible to the
# name-based call graph. Before this fix, isDeadCandidate's zero-in-edges evidence flagged every one of
# them, so --quality-delta reported the whole file as `dead-code origin="new-symbol"` rows the moment an
# agent added a test (an orchestrated multi-agent authorship wave: the single most repeated
# --quality-delta false positive, three separate task gates). A SECOND, independently found bug: the
# --dead-code verb's own
# `static`-token precondition scans the SIGNATURE TEXT, which for a doctest/Catch2 title INCLUDES the
# title string — a TEST_CASE titled "...static..." was reported as high-confidence dead-code even before
# any quality-delta involvement (arm 3 below).
#
# THE FIX. quality.h's isDeadCandidate now also excludes a symbol whose OWN signature text (read at
# sigStartByte — the same byte for both extraction shapes, see quality.h's P2.2 comment block) begins
# with a REGISTERED macro name immediately followed by '(': a built-in list (doctest/Catch2's TEST_CASE
# family, GoogleTest's TEST/TEST_F/TEST_P, Google Benchmark's BENCHMARK family) plus whatever a repo's
# OWN `.ripwire_config` adds via `register_macros = NAME[, NAME...]` (a brand-new sidecar — no config
# parser existed in this codebase before this round). The exemption is DISCLOSED, never silent: both
# --dead-code and --quality-delta always print `register-macro-excluded="N"` (0 included, never omitted)
# and both header comments define the attribute in `name=` form (legendcoveragecheck.sh's convention).
#
# ARMS:
#   1. FULL MACRO FAMILY (--quality-delta) — doctest TEST_CASE/TEST_CASE_FIXTURE/SCENARIO + GoogleTest
#      TEST/TEST_F/TEST_P + Google Benchmark BENCHMARK, added uncommitted against a baseline that has
#      none of them: ZERO dead-code rows for any of the seven, register-macro-excluded="7", and a
#      genuinely-dead static helper added in the SAME diff still flags (the true-positive control).
#   2. STATIC-TITLE PRECISION BUG (--dead-code, no git needed) — a TEST_CASE titled with the literal word
#      "static" must not appear; a genuinely-dead static function in the same file still does.
#   3. CONFIG EXTENSION, negative control (--quality-delta, NO .ripwire_config) — a custom identifier-arg
#      macro NOT in the built-in list is NOT exempt: it flags as dead-code exactly like ordinary code,
#      proving the built-in list alone does not cover it (so arm 4's rescue is the config, not a fluke).
#   4. CONFIG EXTENSION, positive (--quality-delta, WITH .ripwire_config) — the SAME custom macro,
#      registered via `register_macros=`, is exempt; a SECOND, still-unregistered custom macro in the
#      same diff still flags — the config adds exactly the one name it lists, not "any macro-shaped call".
#   5. DISCLOSURE — both verbs' header comments define register-macro-excluded= (legendcoveragecheck's
#      `name=` convention), and neither ever OMITS the attribute (0 is printed, not absent).
#   6. HYGIENE — determinism (two runs byte-identical) and well-formed XML.
#   7. F-13a — an UNRECOGNIZED .ripwire_config key (`register_macrs = …`, a typo of the one real key) used
#      to be a silent forward-compat skip: no stderr, no header attribute, the config read as live when it
#      was actually inert. Now: a stderr warning naming the bad key, plus config-warnings="N" on --dead-code
#      (0/absent when clean) — and the run still succeeds (exit 0), never a refusal.
#   8. F-13b — a register_macros= name that matches NO indexed symbol (typo, or simply unused) was equally
#      silent. Same disclosure shape; a name that DOES match stays quiet (the negative control).
#
# Usage:
#   bash test/registermacrocheck.sh
#   RIPWIRE_BIN=build/ripwire bash test/registermacrocheck.sh
#
# Exits non-zero on any failure.

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"          # absolutize BEFORE we cd away
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" registermacrocheck   # a binary that cannot run fails every arm: stop before them
command -v git >/dev/null 2>&1 || { echo "  SKIP  registermacrocheck (git not available)"; exit 0; }

WORK="$( mktemp -d )"; trap 'rm -rf "$WORK"' EXIT
echo "registermacrocheck: BIN=$BIN  (temp corpora)"

newrepo(){ mkdir -p "$1" && ( cd "$1" && git init -q && git config user.email t@t && git config user.name t ); }
commit(){ ( cd "$1" && git add -A >/dev/null 2>&1 && git commit -qm "$2" >/dev/null 2>&1 ); }

# ── ARM 1: the full macro family, via --quality-delta ──────────────────────────────────────────────────
A1="$WORK/a1"; newrepo "$A1"
cat > "$A1/sample.cpp" <<'EOF'
#include <cstdio>

static void liveHelper()
{
    std::printf( "called from tests\n" );
}

int main()
{
    liveHelper();
    return 0;
}
EOF
commit "$A1" "baseline: no tests yet"
cat > "$A1/sample.cpp" <<'EOF'
#include <cstdio>

static void trulyDeadHelper()
{
    std::printf( "never called\n" );
}

static void liveHelper()
{
    std::printf( "called from tests\n" );
}

TEST_CASE( "doctest handles the basic contract" )
{
    liveHelper();
}

TEST_CASE_FIXTURE( MyFixture, "fixture-scoped case" )
{
    liveHelper();
}

SCENARIO( "a bdd-style scenario" )
{
    liveHelper();
}

TEST( MySuite, MyGtestCase )
{
    liveHelper();
}

TEST_F( MyFixtureSuite, AnotherCase )
{
    liveHelper();
}

TEST_P( MyParamSuite, ParamCase )
{
    liveHelper();
}

BENCHMARK( MyBenchmark )
{
    liveHelper();
}

int main()
{
    liveHelper();
    return 0;
}
EOF
QD1="$( cd "$A1" && "$BIN" . --quality-delta --no-cache 2>/dev/null )"
for sym in "doctest handles the basic contract" "fixture-scoped case" "a bdd-style scenario" TEST TEST_F TEST_P BENCHMARK; do
    printf '%s' "$QD1" | grep -q "kind=\"dead-code\" sym=\"$sym\"" \
        && no "arm1: '$sym' wrongly reported as dead-code" \
        || ok "arm1: '$sym' correctly excluded from dead-code"
done
printf '%s' "$QD1" | grep -q 'kind="dead-code" sym="trulyDeadHelper"' \
    && ok "arm1: trulyDeadHelper still flagged (true positive preserved)" \
    || { no "arm1: trulyDeadHelper missing — true-positive detection regressed"; printf '%s\n' "$QD1"; }
printf '%s' "$QD1" | grep -q 'register-macro-excluded="7"' \
    && ok "arm1: register-macro-excluded=\"7\" (all seven macro bodies counted)" \
    || { no "arm1: register-macro-excluded count wrong"; printf '%s\n' "$QD1" | grep -oE 'register-macro-excluded="[0-9]*"'; }
printf '%s' "$QD1" | grep -q 'regressions="1"' \
    && ok "arm1: regressions=\"1\" (only the genuine dead helper)" \
    || { no "arm1: regressions count wrong (macro bodies leaked into the count)"; printf '%s\n' "$QD1" | grep -oE 'regressions="[0-9]*"'; }

# ── ARM 2: the static-title precision bug, via --dead-code (no git needed) ─────────────────────────────
A2="$WORK/a2"; mkdir -p "$A2"
cat > "$A2/sample.cpp" <<'EOF'
#include <cstdio>

TEST_CASE( "verifies the static analyzer stays quiet" )
{
    std::printf( "uncalled\n" );
}

static void trulyDeadHelper()
{
    std::printf( "also uncalled\n" );
}

int main()
{
    return 0;
}
EOF
DC2="$( "$BIN" "$A2" --dead-code --no-cache 2>/dev/null )"
printf '%s' "$DC2" | grep -q 'n="verifies the static analyzer stays quiet"' \
    && no "arm2: the static-titled TEST_CASE wrongly appears in --dead-code" \
    || ok "arm2: the static-titled TEST_CASE is excluded (the precision bug this pins)"
printf '%s' "$DC2" | grep -q 'n="trulyDeadHelper"' \
    && ok "arm2: trulyDeadHelper still flagged (true positive preserved)" \
    || { no "arm2: trulyDeadHelper missing from --dead-code"; printf '%s\n' "$DC2"; }
printf '%s' "$DC2" | grep -q 'count="1"' \
    && ok "arm2: --dead-code count=\"1\" (only the genuine candidate)" \
    || { no "arm2: --dead-code count wrong"; printf '%s\n' "$DC2" | grep -oE 'count="[0-9]*"'; }
printf '%s' "$DC2" | grep -q 'register-macro-excluded="1"' \
    && ok "arm2: register-macro-excluded=\"1\"" \
    || { no "arm2: register-macro-excluded count wrong"; printf '%s\n' "$DC2" | grep -oE 'register-macro-excluded="[0-9]*"'; }

# ── ARM 3: config extension, NEGATIVE control (no .ripwire_config) ─────────────────────────────────────
A3="$WORK/a3"; newrepo "$A3"
cat > "$A3/sample.cpp" <<'EOF'
#include <cstdio>

static void liveHelper()
{
    std::printf( "x\n" );
}

int main()
{
    liveHelper();
    return 0;
}
EOF
commit "$A3" "baseline"
cat > "$A3/sample.cpp" <<'EOF'
#include <cstdio>

static void liveHelper()
{
    std::printf( "x\n" );
}

MY_CUSTOM_TEST( MySuite, MyCase )
{
    liveHelper();
}

int main()
{
    liveHelper();
    return 0;
}
EOF
QD3="$( cd "$A3" && "$BIN" . --quality-delta --no-cache 2>/dev/null )"
printf '%s' "$QD3" | grep -q 'kind="dead-code" sym="MY_CUSTOM_TEST"' \
    && ok "arm3: unregistered custom macro MY_CUSTOM_TEST correctly flags as dead-code (control)" \
    || { no "arm3: MY_CUSTOM_TEST should flag without a .ripwire_config entry"; printf '%s\n' "$QD3"; }

# ── ARM 4: config extension, POSITIVE (.ripwire_config registers ONLY MY_CUSTOM_TEST) ──────────────────
A4="$WORK/a4"; newrepo "$A4"
cat > "$A4/sample.cpp" <<'EOF'
#include <cstdio>

static void liveHelper()
{
    std::printf( "x\n" );
}

int main()
{
    liveHelper();
    return 0;
}
EOF
printf 'register_macros = MY_CUSTOM_TEST\n' > "$A4/.ripwire_config"
commit "$A4" "baseline + .ripwire_config"
cat > "$A4/sample.cpp" <<'EOF'
#include <cstdio>

static void liveHelper()
{
    std::printf( "x\n" );
}

MY_CUSTOM_TEST( MySuite, MyCase )
{
    liveHelper();
}

OTHER_CUSTOM_TEST( OtherSuite, OtherCase )
{
    liveHelper();
}

int main()
{
    liveHelper();
    return 0;
}
EOF
QD4="$( cd "$A4" && "$BIN" . --quality-delta --no-cache 2>/dev/null )"
printf '%s' "$QD4" | grep -q 'kind="dead-code" sym="MY_CUSTOM_TEST"' \
    && no "arm4: registered MY_CUSTOM_TEST wrongly still flags as dead-code" \
    || ok "arm4: .ripwire_config's register_macros= exempts MY_CUSTOM_TEST"
printf '%s' "$QD4" | grep -q 'kind="dead-code" sym="OTHER_CUSTOM_TEST"' \
    && ok "arm4: unregistered OTHER_CUSTOM_TEST still flags (config is narrow, not a blanket heuristic)" \
    || { no "arm4: OTHER_CUSTOM_TEST should still flag — config over-exempted"; printf '%s\n' "$QD4"; }
printf '%s' "$QD4" | grep -q 'register-macro-excluded="1"' \
    && ok "arm4: register-macro-excluded=\"1\" (only the registered name)" \
    || { no "arm4: register-macro-excluded count wrong"; printf '%s\n' "$QD4" | grep -oE 'register-macro-excluded="[0-9]*"'; }

# ── ARM 5: disclosure — legend defines the attribute (legendcoveragecheck's name= convention) ──────────
printf '%s' "$QD1" | grep -q 'register-macro-excluded=' \
    && ok "arm5: --quality-delta legend defines register-macro-excluded=" \
    || no "arm5: --quality-delta legend never defines register-macro-excluded="
printf '%s' "$DC2" | grep -q 'register-macro-excluded=' \
    && ok "arm5: --dead-code legend defines register-macro-excluded=" \
    || no "arm5: --dead-code legend never defines register-macro-excluded="

# ── ARM 6: hygiene — determinism + well-formed XML ──────────────────────────────────────────────────────
QD1b="$( cd "$A1" && "$BIN" . --quality-delta --no-cache 2>/dev/null )"
[ "$QD1" = "$QD1b" ] && ok "arm6: --quality-delta deterministic (byte-identical run-to-run)" \
    || no "arm6: --quality-delta non-deterministic output"
if command -v xmllint >/dev/null 2>&1; then
    if printf '%s' "$QD1" | xmllint --noout - 2>/dev/null; then ok "arm6: --quality-delta xml well-formed"; else no "arm6: --quality-delta xml malformed"; fi
    if printf '%s' "$DC2" | xmllint --noout - 2>/dev/null; then ok "arm6: --dead-code xml well-formed"; else no "arm6: --dead-code xml malformed"; fi
else
    ok "arm6: xml well-formed (xmllint absent — skipped)"
fi

# ── ARM 7: F-13a — an unrecognized .ripwire_config key is DISCLOSED, not silently skipped ────────────────
A7="$WORK/a7"; mkdir -p "$A7"
cat > "$A7/s.cpp" <<'EOF'
static void deadHelper() { }
int main() { return 0; }
EOF
printf 'register_macrs = MYFRAMEWORK_TEST\n' > "$A7/.ripwire_config"
DC7_ERR="$( "$BIN" "$A7" --dead-code --no-cache 2>&1 >/dev/null )"
DC7="$( "$BIN" "$A7" --dead-code --no-cache 2>/dev/null )"
printf '%s' "$DC7_ERR" | grep -q 'register_macrs' \
    && ok "arm7: the typo'd key is named on stderr" \
    || { no "arm7: no stderr warning for the unrecognized key 'register_macrs'"; printf '%s\n' "$DC7_ERR"; }
# CHECK-DEFAULTS (audit D7): the refusal lists the keys the file reads, and it reads TWO (quality.h readRegisterMacrosConfig)
printf '%s' "$DC7_ERR" | grep -q 'the keys this file reads are register_macros and vendored_paths' \
    && ok "arm7: the unrecognized-key line names both keys the file reads (register_macros, vendored_paths)" \
    || { no "arm7: the unrecognized-key line does not name both keys the file reads"; printf '%s\n' "$DC7_ERR"; }
A7Q="$WORK/a7q"; newrepo "$A7Q"
cp "$A7/s.cpp" "$A7/.ripwire_config" "$A7Q/"
commit "$A7Q" "a typo'd config key"
QD7_COMMENT="$( "$BIN" "$A7Q" --quality-delta --no-cache --legend=full 2>/dev/null | sed -n 's/-->.*$//p' )"   # status: the presence arm below needs config-warnings= in this legend
printf '%s' "$QD7_COMMENT" | grep -q 'config-warnings=' \
    && ok "arm7: presence - the --quality-delta legend defines config-warnings= on a typo'd key" \
    || no "arm7: presence - the --quality-delta legend never defines config-warnings= on a typo'd key"
printf '%s' "$QD7_COMMENT" | grep -q 'the keys this file reads are register_macros and vendored_paths' \
    && ok "arm7: the config-warnings= legend names both keys the file reads" \
    || no "arm7: the config-warnings= legend does not name both keys the file reads"
printf '%s' "$DC7" | grep -q 'config-warnings="1"' \
    && ok "arm7: --dead-code root carries config-warnings=\"1\"" \
    || { no "arm7: no config-warnings= disclosure on the root"; printf '%s\n' "$DC7" | grep -oE '<dead-code[^>]*>'; }
# L1 (2026-09-19): the CLI default legend is compact; this arm reads the FULL legend's definition of config-warnings=, so it asks for it.
DC7_COMMENT="$( "$BIN" "$A7" --dead-code --no-cache --legend=full 2>/dev/null | sed -n 's/-->.*$//p' )"
printf '%s' "$DC7_COMMENT" | grep -q 'config-warnings=' \
    && ok "arm7: the leading comment defines config-warnings=" \
    || no "arm7: the leading comment never defines config-warnings="
printf '%s' "$DC7" | grep -q 'n="deadHelper"' \
    && ok "arm7: the typo'd key does not stop the run — deadHelper still reported (inertness contract, never a refusal)" \
    || { no "arm7: the run's own output regressed under a merely-misspelled key"; printf '%s\n' "$DC7"; }

# ── ARM 8: F-13b — a register_macros= name matching NO indexed symbol is DISCLOSED too ────────────────────
A8="$WORK/a8"; mkdir -p "$A8"
cat > "$A8/s.cpp" <<'EOF'
static void deadHelper() { }
int main() { return 0; }
EOF
printf 'register_macros = NOPE_NEVER_USED\n' > "$A8/.ripwire_config"
DC8_ERR="$( "$BIN" "$A8" --dead-code --no-cache 2>&1 >/dev/null )"
DC8="$( "$BIN" "$A8" --dead-code --no-cache 2>/dev/null )"
printf '%s' "$DC8_ERR" | grep -q 'NOPE_NEVER_USED' \
    && ok "arm8: the inert macro name is named on stderr" \
    || { no "arm8: no stderr warning for the inert name 'NOPE_NEVER_USED'"; printf '%s\n' "$DC8_ERR"; }
printf '%s' "$DC8" | grep -q 'config-warnings="1"' \
    && ok "arm8: --dead-code root carries config-warnings=\"1\"" \
    || { no "arm8: no config-warnings= disclosure for the inert name"; printf '%s\n' "$DC8" | grep -oE '<dead-code[^>]*>'; }
# negative control: a name that DOES match stays quiet — arm4's MY_CUSTOM_TEST fixture already proves the
# exemption itself works; this proves it does not ALSO warn about the name it just used correctly.
A8B="$WORK/a8b"; newrepo "$A8B"
cat > "$A8B/sample.cpp" <<'EOF'
static void liveHelper() { }
MY_CUSTOM_TEST( MySuite, MyCase ) { liveHelper(); }
int main() { liveHelper(); return 0; }
EOF
printf 'register_macros = MY_CUSTOM_TEST\n' > "$A8B/.ripwire_config"
commit "$A8B" "config + a genuinely-used custom macro"
DC8B="$( "$BIN" "$A8B" --dead-code --no-cache 2>/dev/null )"
DC8B_TAG="$( printf '%s' "$DC8B" | grep -oE '<dead-code[^>]*>' )"
printf '%s' "$DC8B_TAG" | grep -q 'config-warnings=' \
    && { no "arm8: a genuinely-used register_macros= name still warned as inert"; printf '%s\n' "$DC8B_TAG"; } \
    || ok "arm8: a genuinely-used config name draws no warning (negative control)"

# ── ARM 9: Rust test-harness registration, via --quality-delta (issue #493) ──────────────────────────────
# A #[test] (or #[tokio::test…]) function is called by the test harness, and no line in the tree names it, so the
# name-based call graph sees zero callers. The attribute sits ABOVE the item, outside the signature text the macro
# check reads, so it needed its own rule (quality.h rustTestAttributed). Positive shapes must be exempt; each
# negative lookalike must still be flagged: an attribute inside a comment, '#[testing]', '#[tested]', a `#[test]` that only
# sits in a trailing // comment (`static X: u32 = 1; // used to be #[test]`), a dead fn placed directly after a #[test] item,
# and an ordinary dead fn. A one-line `#[test] fn ...` and a #[test] indented inside `#[cfg(test)] mod tests { }` are positives.
# A test attribute written after code on the same line (`const A: u32 = 1; #[test]`) is a positive too (lane land-499-500):
# Rust's grammar attaches an outer attribute to the next item whatever precedes it on the line, so that fn IS a harness
# test. The ingest's syntactic testScope bit (quality.h testRunnerInvokedSymbol, QD-TEST-DEAD) exempts it; the text scan
# (rustTestAttributed) does not read it, so it is not in register-macro-excluded= (the count stays the eight it reads).
A9="$WORK/a9"; newrepo "$A9"
cat > "$A9/lib.rs" <<'EOF'
fn live_helper() -> u32 { 1 }
EOF
commit "$A9" "baseline: no tests yet"
cat > "$A9/lib.rs" <<'EOF'
fn live_helper() -> u32 { 1 }

#[test]
fn plain_case() { assert_eq!(live_helper(), 1); }

#[tokio::test(flavor = "current_thread")]
async fn flavored_case() { assert_eq!(live_helper(), 1); }

#[inline]
#[test]
fn stacked_case() { assert_eq!(live_helper(), 1); }

#[test]

fn blank_line_case() { assert_eq!(live_helper(), 1); }

#[test]
/// A documented harness case: the doc line sits between the attribute and the item.
fn doc_comment_case() { assert_eq!(live_helper(), 1); }

#[test] fn one_line_case() { assert_eq!(live_helper(), 1); }

#[cfg(test)] mod tests {
    #[test]
    fn indented_in_test_mod() { assert_eq!(live_helper(), 1); }
}

#[testing]
fn testing_attribute_is_not_a_test() { }

// #[test]
fn commented_attribute_is_not_a_test() { }

#[tested]
fn tested_attribute_is_not_a_test() { }

const A: u32 = 1; #[test]
fn attribute_after_code_case() { }

static X: u32 = 1; // used to be #[test]
fn really_dead() { }

#[test]
fn test_is_here() { assert_eq!(live_helper(), 1); }
fn dead_after_test_attribute() { }

fn dead_plain() { }
EOF
QD9="$( cd "$A9" && "$BIN" . --quality-delta --no-cache 2>/dev/null )"
rc_qd9=$?
if [ "$rc_qd9" = 0 ]; then ok "arm9: --quality-delta exits 0 (no row on this fixture gates)"; else no "arm9: --quality-delta exited $rc_qd9, not 0"; fi
for sym in plain_case flavored_case stacked_case blank_line_case doc_comment_case one_line_case indented_in_test_mod test_is_here attribute_after_code_case; do
    printf '%s' "$QD9" | grep -q "kind=\"dead-code\" sym=\"$sym\"" \
        && no "arm9: '$sym' is a #[test] function but was reported as dead-code" \
        || ok "arm9: '$sym' (#[test] shape) excluded from dead-code"
done
for sym in testing_attribute_is_not_a_test commented_attribute_is_not_a_test tested_attribute_is_not_a_test really_dead dead_after_test_attribute dead_plain; do
    printf '%s' "$QD9" | grep -q "kind=\"dead-code\" sym=\"$sym\"" \
        && ok "arm9: '$sym' (negative lookalike) still flagged" \
        || { no "arm9: '$sym' should still be flagged — the test-attribute exemption leaked"; printf '%s\n' "$QD9" | grep -oE 'sym="[^"]*"' | head -12; }
done
printf '%s' "$QD9" | grep -q 'kind="dead-code" sym="live_helper"' \
    && no "arm9: live_helper (called from tests) wrongly reported" \
    || ok "arm9: live_helper (called from the tests) not reported"
printf '%s' "$QD9" | grep -q 'register-macro-excluded="8"' \
    && ok "arm9: register-macro-excluded=\"8\" (the eight #[test] functions the text scan reads)" \
    || { no "arm9: register-macro-excluded count wrong"; printf '%s\n' "$QD9" | grep -oE 'register-macro-excluded="[0-9]*"'; }

# ── ARM 10: a test attribute with no item after it must not break the scan ─────────────────────────────
A10="$WORK/a10"; newrepo "$A10"
printf 'fn live() -> u32 { 1 }\n\n#[test]\n' > "$A10/lib.rs"
commit "$A10" "a dangling test attribute at end of file"
"$BIN" "$A10" --quality-delta --no-cache >/dev/null 2>&1; RC10=$?
# 0 = clean, 2 = a gating finding; anything else (a signal, an abort) is the crash this arm guards against.
if [ "$RC10" -eq 0 ] || [ "$RC10" -eq 2 ]; then ok "arm10: a dangling #[test] at end of file does not crash the scan (exit $RC10)"
else no "arm10: a dangling #[test] at end of file made ripwire exit $RC10"; fi

# ── ARM 11: a trailing // comment after a test attribute (issue #499 review) ───────────────────────────────
# Rust reads `#[test] // case` as `#[test]` followed by a comment, so the harness still registers the fn and the
# exemption must hold. A `//` inside an attribute's string argument is text, not a comment: the
# `#[tokio::test(flavor = "http://x")]` shape stays exempt with no trailing comment at all. A trailing comment on a
# NON-test attribute changes nothing: `#[testing] // note` stays flagged, and so does an ordinary dead fn.
A11="$WORK/a11"; newrepo "$A11"
printf 'fn live_helper() -> u32 { 1 }\n' > "$A11/lib.rs"
commit "$A11" "baseline for the trailing-comment arms"
cat >> "$A11/lib.rs" <<'EOF'

#[test] // regression case
fn trailing_comment_case() { assert_eq!(live_helper(), 1); }

#[tokio::test(flavor = "current_thread")] // harness case
fn flavored_trailing_case() { assert_eq!(live_helper(), 1); }

#[tokio::test(flavor = "http://x")]
fn slashes_in_string_case() { assert_eq!(live_helper(), 1); }

#[testing] // not a test attribute
fn testing_attr_with_comment() { }

fn dead_plain() { }
EOF
QD11="$( cd "$A11" && "$BIN" . --quality-delta --no-cache 2>/dev/null )"
rc_qd11=$?
if [ "$rc_qd11" = 0 ]; then ok "arm11: --quality-delta exits 0 (no row on this fixture gates)"; else no "arm11: --quality-delta exited $rc_qd11, not 0"; fi
for sym in trailing_comment_case flavored_trailing_case slashes_in_string_case; do
    printf '%s' "$QD11" | grep -q "kind=\"dead-code\" sym=\"$sym\"" \
        && no "arm11: '$sym' is a #[test] function but was reported as dead-code" \
        || ok "arm11: '$sym' (#[test] shape with trailing comment or // in its string) excluded from dead-code"
done
for sym in testing_attr_with_comment dead_plain; do
    printf '%s' "$QD11" | grep -q "kind=\"dead-code\" sym=\"$sym\"" \
        && ok "arm11: '$sym' (negative lookalike) still flagged" \
        || no "arm11: '$sym' should still be flagged — the trailing comment leaked into the exemption"
done

# ── ARM 12: a name alone exempts nothing (lane land-499-500, landing #499 + #500) ─────────────────────────────────
# The two Rust exemptions read an ATTRIBUTE (#[test], #[tokio::test]) and an IMPL BLOCK (impl Drop for T), never a name.
# A truly unused fn named like a test with no attribute (`test_parse_input`, a bare `test`) and a method named drop outside
# any impl Drop (an inherent impl, another trait's impl) must stay dead-code rows. Each case is judged on its own line by
# the row's p= attribute (two `drop` rows cannot be told apart by sym=). PREMISE: the same file holds one real #[test] fn
# and one real Drop::drop, and both must be exempt, so both rules ran on this file; and the arm counts the negatives it
# found reported and FAILS when that count is not the four it planted (zero included).
A12="$WORK/a12"; newrepo "$A12"
printf 'pub fn api() -> u32 { 1 }\n' > "$A12/lib.rs"
commit "$A12" "baseline for the name-only negatives"
cat > "$A12/lib.rs" <<'EOF'
pub fn api() -> u32 { 1 }

#[test]
fn real_harness_case() { assert_eq!(api(), 1); } // P-test

struct Guard;
impl Drop for Guard {
    fn drop(&mut self) { } // P-drop
}

fn test_parse_input() { } // N-test-name

fn test() { } // N-bare-test

struct Cache;
impl Cache {
    fn drop(&mut self) { } // N-inherent-drop
}

trait Closer { fn close(&mut self); }
struct Conn;
impl Closer for Conn {
    fn close(&mut self) { }
    fn drop(&mut self) { } // N-other-trait-drop
}
EOF
QD12="$( cd "$A12" && "$BIN" . --quality-delta --no-cache 2>/dev/null )"
rc_qd12=$?
if [ "$rc_qd12" = 0 ]; then ok "arm12: --quality-delta exits 0 (no row on this fixture gates)"; else no "arm12: --quality-delta exited $rc_qd12, not 0"; fi
line12(){ [ "$( grep -c -F -- "$1" "$A12/lib.rs" )" = 1 ] && grep -n -F -- "$1" "$A12/lib.rs" | cut -d: -f1; }
dead12(){ printf '%s' "$QD12" | tr '>' '\n' | grep -F 'kind="dead-code"' | grep -q -F "p=\"lib.rs:$1\""; }
for m in '// P-test' '// P-drop'; do
    l="$( line12 "$m" )" || { no "arm12 premise: marker '$m' is not on exactly one line"; continue; }
    dead12 "$l" && no "arm12 premise: '$m' (lib.rs:$l) was reported, so its exemption did not run on this file" \
                || ok "arm12 premise: '$m' (lib.rs:$l) is exempt"
done
seen12=0
for m in '// N-test-name' '// N-bare-test' '// N-inherent-drop' '// N-other-trait-drop'; do
    l="$( line12 "$m" )" || { no "arm12: marker '$m' is not on exactly one line"; continue; }
    if dead12 "$l"; then seen12=$(( seen12 + 1 )); ok "arm12: '$m' (lib.rs:$l) is still reported (a name, no attribute or Drop impl)"
    else no "arm12: '$m' (lib.rs:$l) was exempt by its name alone"; fi
done
[ "$seen12" = 4 ] && ok "arm12: all 4 planted name-only negatives reported" \
                  || no "arm12: $seen12 of the 4 planted name-only negatives reported (0 means the arm judged nothing)"

# ── ARM 13: every attribute on a line is read, and a `#[` inside a string is text (CodeRabbit on #668) ─────────────────
# rustTestAttributed used to test only the LAST `#[` on an attribute line, found by rfind. Two shapes broke it:
#   * `#[tokio::test(flavor = "current_thread")] #[allow(unused)]`: the test attribute is not the last one, so the harness's
#     function was reported (the ingest's testScope rule does not read tokio::test with an argument list either);
#   * `#[doc = "#[tokio::test(x)]"]`: the last `#[` sits inside the doc string, so an unused function was exempt.
# Positives must be exempt, the doc-string lookalikes must be reported, and the controls hold: `#[inline] #[test]` (the test
# attribute last) and `#[tokio::test(flavor = "x")]` alone stay exempt. The full legend carries the Rust sentence here
# (a Rust test was excluded); donelegendcheck (c) holds it absent on a tree with no Rust test.
A13="$WORK/a13"; newrepo "$A13"
printf 'fn live_helper() -> u32 { 1 }\n' > "$A13/lib.rs"
commit "$A13" "baseline for the per-attribute arms"
cat >> "$A13/lib.rs" <<'EOF'

#[tokio::test(flavor = "current_thread")] #[allow(unused)]
fn stacked_first_case() { assert_eq!(live_helper(), 1); }

#[inline] #[test]
fn stacked_last_case() { assert_eq!(live_helper(), 1); }

#[tokio::test(flavor = "x")]
fn flavored_control_case() { assert_eq!(live_helper(), 1); }

#[doc = "#[tokio::test(x)]"]
fn doc_string_lookalike() { }

#[doc = "a ] then #[tokio::test]"] #[inline]
fn doc_bracket_lookalike() { }
EOF
QD13="$( cd "$A13" && "$BIN" . --quality-delta --no-cache --legend=full 2>/dev/null )"
rc_qd13=$?
if [ "$rc_qd13" = 0 ]; then ok "arm13: --quality-delta exits 0 (no row on this fixture gates)"; else no "arm13: --quality-delta exited $rc_qd13, not 0"; fi
for sym in stacked_first_case stacked_last_case flavored_control_case; do
    printf '%s' "$QD13" | grep -q "kind=\"dead-code\" sym=\"$sym\"" \
        && no "arm13: '$sym' carries a test attribute on its line but was reported as dead-code" \
        || ok "arm13: '$sym' (a test attribute among others on one line) excluded from dead-code"
done
seen13=0
for sym in doc_string_lookalike doc_bracket_lookalike; do
    if printf '%s' "$QD13" | grep -q "kind=\"dead-code\" sym=\"$sym\""; then seen13=$(( seen13 + 1 )); ok "arm13: '$sym' (a test attribute only inside a doc string) still flagged"
    else no "arm13: '$sym' was exempt by a #[ inside a string"; fi
done
[ "$seen13" = 2 ] && ok "arm13: both planted doc-string lookalikes reported" \
                  || no "arm13: $seen13 of the 2 planted doc-string lookalikes reported (0 means the arm judged nothing)"
case "$QD13" in *'Rust #[test] and #[tokio::test] functions count too'*) ok "arm13: the full legend states the Rust sentence (a Rust test was excluded)";;
                 *) no "arm13: the full legend is missing the Rust sentence on a tree whose excluded set holds Rust tests";; esac

# ── ARM 14: a configured name is inert unless a MACRO CALL matches it, Rust tests or not (CodeRabbit on #668) ─────────
# inertRegisterMacroNames asked registeredMacroSymbolIds, which also holds every Rust #[test] fn, so in a tree with one Rust
# test a typo'd register_macros= name looked live and drew no warning. PREMISE: the Rust test is exempt (register-macro-
# excluded= is non-zero), so the Rust half really ran on this tree.
A14="$WORK/a14"; newrepo "$A14"
cat > "$A14/lib.rs" <<'EOF'
pub fn api() -> u32 { 1 }

#[test]
fn real_harness_case() { assert_eq!(api(), 1); }
EOF
printf 'register_macros = TYPO_NEVER_USED\n' > "$A14/.ripwire_config"
commit "$A14" "a Rust test and a typo'd register_macros= name"
( cd "$A14" && "$BIN" . --quality-delta --no-cache >"$WORK/a14.out" 2>"$WORK/a14.err" )
rc_qd14=$?
if [ "$rc_qd14" = 0 ]; then ok "arm14: --quality-delta exits 0 (no row on this fixture gates)"; else no "arm14: --quality-delta exited $rc_qd14, not 0"; fi
QD14_ERR="$( cat "$WORK/a14.err" )"
QD14_TAG="$( grep -oE '<quality-delta[^>]*>' "$WORK/a14.out" )"
printf '%s' "$QD14_TAG" | grep -qE 'register-macro-excluded="[1-9]' \
    && ok "arm14 premise: the Rust test is counted in register-macro-excluded=" \
    || { no "arm14 premise: register-macro-excluded= is zero, so the Rust half did not run"; printf '%s\n' "$QD14_TAG"; }
printf '%s' "$QD14_ERR" | grep -q 'TYPO_NEVER_USED' \
    && ok "arm14: the inert name is named on stderr beside a Rust test" \
    || { no "arm14: no stderr warning for the inert name 'TYPO_NEVER_USED' (a Rust test made it look live)"; printf '%s\n' "$QD14_ERR"; }
printf '%s' "$QD14_TAG" | grep -q 'config-warnings="1"' \
    && ok "arm14: --quality-delta root carries config-warnings=\"1\"" \
    || { no "arm14: no config-warnings= disclosure for the inert name"; printf '%s\n' "$QD14_TAG"; }

[ "$fail" -eq 0 ] && echo "ALL PASS" || echo "SOME FAILED"
exit "$fail"
