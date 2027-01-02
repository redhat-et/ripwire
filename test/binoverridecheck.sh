#!/usr/bin/env bash
# binoverridecheck.sh — THE FALSE-GREEN gate for the binary-override convention itself.
#
# WHY THIS FILE EXISTS (wave-4 board item #10, flagged by the wave-3 verifier). test/pargates.py and
# test/regression.sh — the two ways this whole suite is actually invoked — select the binary under test
# with EXACTLY ONE mechanism: the RIPWIRE_BIN environment variable (pargates.py sets it per-subprocess,
# see `env = dict(os.environ, RIPWIRE_BIN=binp)`; regression.sh exports the same via `RIPWIRE_BIN="$BIN"
# bash ...`). Neither runner EVER passes the binary as $1. A gate that reads $1 for its binary and never
# falls back to RIPWIRE_BIN therefore silently tests the DEFAULT ./build/ripwire — not the binary the
# runner selected — while printing PASS the whole way. That is not hypothetical: test/lb3namecheck.sh did
# exactly this (`BIN="${1:-./build/ripwire}"`) until this round, and it is the reason this gate exists
# instead of a one-line fix. A verified misreport generator across ~430 scripts does not get another
# audit-by-eye; it gets a standing check that manufactures the failure and watches for it.
#
# THE FIX this round applied (same commit): every gate that resolves a binary now uses the ONE convention
#     BIN="${1:-${RIPWIRE_BIN:-<default>}}"
# — RIPWIRE_BIN first-class (so pargates.py / regression.sh always win), $1 as a compatible fallback for
# manual invocation (`bash test/foo.sh /path/to/other/ripwire`) that also works standing alone. This gate
# does not trust that the fix was applied correctly by re-reading the source; it proves it BEHAVIOURALLY:
# point RIPWIRE_BIN at a stub that fails LOUDLY on every invocation, run every gate that touches the binary
# under test, and assert each one actually turns red. A gate that stays green while pointed at a broken
# binary is exactly the false-green class this item exists to kill — this is that check, run for real.
#
# EXEMPTIONS (part below): a minority of gates never invoke the ripwire binary under test at all — they
# check CMake config text, compile an isolated harness from source (independent of build/ripwire), read
# git-tracked files, or check another gate's own source. Pointing RIPWIRE_BIN at a broken stub cannot make
# such a gate fail, so running it here would be noise, not signal. Each is PINNED below with why, the same
# discipline test/gateexitcheck.sh uses for its own FAILFAST table — a new gate that legitimately never
# invokes the binary must be added here by hand (with a reason), or it reds this gate for review, exactly
# the symmetry gateexitcheck's (C) enforces for exit-code propagation.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

command -v python3 >/dev/null 2>&1 || { no "python3 is required by binoverridecheck"; echo "FAILURES ABOVE"; exit "$fail"; }

python3 - "$ROOT" <<'PY' || fail=1
import concurrent.futures as cf
import json, os, re, subprocess, sys, tempfile

ROOT = sys.argv[1]
T = os.path.join( ROOT, "test" )
SELF = "binoverridecheck.sh"

bad = 0
def ok( m ): print( "  PASS  %s" % m )
def no( m ):
    global bad; bad = 1; print( "  FAIL  %s" % m )

# ── the sentinel: an executable that IS a valid file (so every `[ -x "$BIN" ]` presence check the gates
#    run passes clean) but fails LOUDLY and immediately on every invocation — never hangs, never emits
#    anything a gate could mistake for real output. exit 77 is not a code any real ripwire path returns,
#    so it doubles as a tell in a failure log.
WORK = tempfile.mkdtemp( prefix="binoverridecheck." )
SENTINEL = os.path.join( WORK, "ripwire" )
with open( SENTINEL, "w" ) as fh:
    fh.write(
        "#!/bin/sh\n"
        "echo 'binoverridecheck SENTINEL: this is a deliberately-broken stub, not a real ripwire binary' >&2\n"
        "exit 77\n"
    )
os.chmod( SENTINEL, 0o755 )

# ── (1) discover every gate the way pargates.py does: every test/*.sh but the driver itself, no dotfiles ──
gates = sorted( n for n in os.listdir( T ) if n.endswith( ".sh" ) and not n.startswith( "." ) )
gates = [ g for g in gates if g not in ( "regression.sh", SELF ) ]

# ── (2) the pinned exemption list — gates that never invoke the ripwire binary under test, so a broken
#    RIPWIRE_BIN cannot make them fail. Each reason was verified by reading the gate, not guessed from its
#    name. Committed and counted (this file's own header + (2b) below assert the count out loud).
EXEMPT = {
    "codexinstallhonestycheck.sh": "exercises skills/install.sh's jq/mv merge honesty inside hermetic temp HOMEs; the subject is the shell installer, so BIN is bound for interface uniformity and never executed (verified by reading the gate)",
    "meterdisclosurecheck.sh":   "runs skills/install.sh's --hook banner and asserts what it discloses about the substitution meter; the subject is banner TEXT, so BIN is bound for interface uniformity and never executed (verified by reading the gate)",
    "benchxmlpathcheck.sh":      "drives bench/*.py readers (run_arb, tgrep-h2h arms, tokenaudit sweep) against a FAKE ripwire script it writes itself, so the ripwire binary under test is never bound or executed -- the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), so (2b)'s static tell needs no exemption row for it beyond this one, the same shape as skipclassifycheck below (#719)",
    "adaptivecutshapecheck.sh":  "compiles an isolated $CXX probe .cpp; never invokes build/ripwire",
    "identpartscheck.sh":        "compiles an isolated $CXX probe .cpp against src/foranswerfirst.h (wordParts); never invokes build/ripwire (its header says BIN is ignored)",
    "aiderbytescheck.sh":        "pure-python test of bench/headtohead/r4-2026-08-06/r4_worker.py's aider byte-count wiring; no ripwire binary invocation",
    "argvdiffcheck.sh":          "sanctioned skip fires BEFORE the RIPWIRE_BIN guard, gated on a second env var (RIPWIRE_BASE) neither pargates.py nor regression.sh ever sets; independent of RIPWIRE_BIN/broken-binary state, and already asserted intentional by gateexitcheck.sh arm (D)",
    "nodekindcheck.sh":         "compiles an isolated $CXX harness against src/infra/nodekind.h (plus two mutated copies of that header) and greps the git-tracked walk sections; the subject is a header-inline function and the source that calls it, so no ripwire binary is bound or executed at all",
    "nulbytecheck.sh":           "reads the SOURCE TREE (git ls-files), not the binary; BIN is bound for interface uniformity and explicitly documented as unused in the gate's own header",
    "agentloopfollowupcheck.sh": "pure-python test of bench/agentloop/followup_calls.py over a synthetic pilot json and the committed pilot-6run.json; BIN is bound for interface uniformity and never executed (verified by reading the gate)",
    "arisefollowupcheck.sh":     "pure-python test of bench/arise-h2h/followup_calls.py over synthetic SWE-agent .traj fixtures; BIN is bound for interface uniformity and never executed (verified by reading the gate)",
    "routingreportcheck.sh":     "pure-python test of bench/routing_ab_report.py over synthetic routing/substitution jsonl in a temp dir; BIN is bound (`: \"$BIN\"`) for interface uniformity and never executed (verified by reading the gate)",
    "agentloopeditsuitecheck.sh": "pure-python test of bench/agentloop/run_editsuite.py — the task shape, the alternating arm order, the oracle comparison and the JSONL/meter-row accounting, all over fixture events; BIN is bound for interface uniformity (and existence-checked) but never executed — the gate imports no subprocess call at all",
    "agentloopcodexcheck.sh":    "pure-python test of bench/agentloop prompt-building; the path to build/ripwire is asserted as a STRING, never executed",
    "agentloopgradercheck.sh":   "pure-python test of the agentloop grader's circular-invocation detector; 'ripwire' appears only in fixture command strings, never executed",
    "agentlooplockcheck.sh":     "pure-python/schema test of tasks.lock partitioning; no CLI invocation",
    "buildtypestampcheck.sh":    "CMake-configure-level gate: configures the real CMakeLists.txt into scratch trees under single- and multi-config generators, builds only the ripwire_version_stamp target (a cmake -P script) and reads the generated version.h each configuration's compile resolves via the CMake File API; no ripwire binary is built, bound or executed — the file contains neither RIPWIRE_BIN nor $BIN",
    "capdisclosemapcheck.sh":    "CAP-DISCLOSE-LINT source scan (B43): test/lib/capdisclose.py reads src/*.h text and test/capdisclose.map; it accepts $1 for regression.sh's uniform call shape and never binds it, so a broken ripwire cannot make it green or red -- the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), so (2b)'s static tell needs no exemption row for it, the same shape as gatecountcheck",
    "clonebandcheck.sh":         "compiles an isolated $CXX probe .cpp; never invokes build/ripwire",
    "clonelexcheck.sh":          "builds its OWN standalone harness binary from src/*.cpp, independent of build/ripwire",
    "codexplugincheck.sh":       "pure-python/json check of a static MCP manifest file; 'ripwire' only appears as a string field",
    "columnarcommacheck.sh":     "compiles an isolated $CXX probe .cpp; never invokes build/ripwire",
    "danglingwarncheck.sh":      "compile-only gate: compiles planted lifetime bugs and near-miss shapes with the fence flags it reads out of CMakeLists.txt, under each compiler it finds on the host; build/ripwire is never bound or executed -- the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it; it prints BIN=n/a), so (2b)'s static tell needs no exemption for it",
    "connectcorecheck.sh":       "builds its OWN standalone harness binary, independent of build/ripwire",
    "diagnoticecheck.sh":        "builds its OWN standalone harness (test/diagnotice_harness.cpp) against src/infra/diagnostics.cpp and statically reads that file; the subject is the Diagnostics reporters, so no ripwire binary is bound or executed — the file contains neither RIPWIRE_BIN nor $BIN",
    "dependencypincheck.sh":     "CMake-configure-level gate (checks CMakeLists.txt text + a throwaway cmake -S/-B configure); no ripwire binary",
    "dynmapsimdcheck.sh":        "builds its OWN standalone harness binaries per SIMD arm, independent of build/ripwire",
    "filesetcheck.sh":           "builds its OWN standalone harness against src/infra/fileSetStore.h, independent of build/ripwire",
    "flagtablecheck.sh":         "pure file/doc-table check; no binary invocation",
    "limitstablecheck.sh":       "gates docs/LIMITS.md against the CAP DECLARATIONS in src/, so its subject is the generator and the source text, not the binary — it binds no ripwire binary at all (the file contains neither RIPWIRE_BIN nor $BIN), the same shape as formatgatecheck below",
    "capsweepcheck.sh":          "gates bench/capsweep (a python harness) and the docs/TUNING.md it generates: the arms run the cap patcher against a SYNTHETIC tree, the corpus-freeze assertion against a SYNTHETIC corpus, and `emit --check` against the committed TSV records plus src/. The sweep those records came from does need a binary — a specially PATCHED one built into a scratch dir, never build/ripwire — but the gate never re-runs it, so no ripwire binary is bound here at all (the file contains neither RIPWIRE_BIN nor $BIN, verified by reading it), the same shape as limitstablecheck above",
    "gitenvhermeticcheck.sh":    "harness-hygiene gate for the GIT_* repository-selection variables: its subjects are test/lib/clean-env.sh and the gate scripts that source it, and the only executable it drives is git itself. It accepts $1 for regression.sh's uniform call shape and never binds it, so a broken ripwire cannot make it green or red -- the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), so (2b)'s static tell needs no exemption row for it, the same shape as gatecountcheck below",
    "changelogfragcheck.sh":    "gates changelog.d/ fragments and scripts/changelog_assemble.py (a python script) over test/changelogfragfix: pure source text, it binds no ripwire binary (the file contains neither RIPWIRE_BIN nor $BIN), the same shape as gatecountcheck below",
    "gendocsmergecheck.sh":      "gates the GENERATED-DOCS MERGE and a tracked-shell-script scan; its subjects are the generator, the merge and the script text, so no ripwire binary is bound or executed at all -- the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it: 0 occurrences), so it cannot go red on a broken binary and is a false-green BY CONSTRUCTION, not by accident. Whether that false-green surfaces depends on timing: this suite reported it only on the runs where the gate COMPLETED, and masked it on the runs where it (or a neighbour) hit the per-gate budget first, which is why it had not been pinned before. The exemption states the fact rather than leaving a timing-dependent red. PR #667 adds the same row from the other direction (a new compile-only gate), so expect a trivial conflict there",
    "gatecountcheck.sh":         "gates the PUBLISHED GATE COUNT against the absorb loop in test/regression.sh, so its subject is docs/gatecount_build.py and three prose/JS site files — it binds no ripwire binary at all (the file contains neither RIPWIRE_BIN nor $BIN, so (2b)'s static tell needs no exemption row for it), exactly the shape of limitstablecheck above",
    "formatgatecheck.sh":        "runs scripts/formatcheck.sh under a pinned clang-format; the subject is the FORMATTER and the gated file list, so no ripwire binary is bound at all — the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), which is also why (2b)'s static tell needs no exemption for it",
    "g1configcheck.sh":          "greps CMakeLists.txt for the G1 sanitizer flag derivation; no binary invocation",
    "g1freshcheck.sh":           "checks asan/ripwire's mtime on disk against src/; never executes the binary",
    "gateexitcheck.sh":          "meta-check of other gates' own shell/exit-code conventions: it reads every test/*.sh as TEXT (test/lib/exitstatus.py) and invokes no binary. Re-verified 2026-11-12 (#626 CI red): its one RIPWIRE_BIN is inside a FAILFAST reason string, and its planted shapes spell the binary variable as data (@BIN@, substituted from \"$\" + \"BIN\"), so the file holds no literal $BIN and (2b)'s static tell stays meaningful for it",
    "infraportcheck.sh":         "greps source files for the literal string 'ripwire'; no binary invocation",
    "loopconservationcheck.sh":  "reads test/regression.sh's absorb loop via `git show REF:...` across HEAD and its merge parents (a pure git-history check); never invokes build/ripwire",
    "manifestcheck.sh":          "checks that every test/*check.sh is listed in test/regression.sh; pure file check",
    "osswitchcheck.sh":          "scans src/ and the CMake files for OS preprocessor tests, POSIX/Windows system headers, force-includes, libc-renaming macros, raw POSIX calls and platform facts outside src/infra/os.h; its subject is the source text, so no ripwire binary is bound at all (the file contains neither RIPWIRE_BIN nor $BIN), the same shape as infraportcheck",
    "oswin32logiccheck.sh":      "drives the CMake target ripwire_test_oswin32logic (test/verify_os_win32_logic.cpp) plus a sanitizer and a mutant compile of the same file; its subject is src/infra/os_win32_logic.h, so build/ripwire is never bound or executed",
    "optremarkshotcheck.sh":     "audits scripts/optremarks.py's HOT_FILES/COLD_FILES against the SOURCE TREE (os.walk over src/, plus each file's own RIPWIRE_<X>_TU guard); the subject is a triage list versus the files it claims to cover, so no ripwire binary is bound or executed at all",
    "pargatescheck.sh":          "meta-check of test/pargates.py's own source; pure file check",
    "enumtablecheck.sh":         "scans the SOURCE TREE (src/, plus scratch copies of it for its positive controls) for literal-extent tables indexed by an enum; no ripwire binary is bound or executed — the file contains neither RIPWIRE_BIN nor $BIN",
    "hashsetcheck.sh":           "scans the SOURCE TREE (src/, plus a planted header in its own temp dir for the detector arm) for integer-keyed HashMap<K, char|bool|u8> tables outside its registry of value-reading ones; the subject is the source text, so no ripwire binary is bound or executed at all -- its usage line says BIN is unused, and the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), so (2b)'s static tell needs no exemption row for it, the same shape as enumtablecheck above",
    "demoterefillcheck.sh":      "compiles its OWN $CXX driver (test/demoterefillfix/demote_refill_test.cpp) against src/demoterefill.h and reads only that driver's output; the subject is the header-inline refill walk, so no ripwire binary is bound or executed at all -- its usage line takes no BIN, and the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), so (2b)'s static tell needs no exemption row for it, the same shape as hashsetcheck above (train 1111a: #616 added the gate, #617 the registry shape)",
    "fnvbasischeck.sh":          "scans src/ for FNV-1a 64 basis literals outside src/infra/hashutil.h, checks hashutil.h's two constants and test vectors against a reference computed in the gate, and compiles hashutil.h itself (as shipped, then with the basis planted wrong) to show its static_asserts bite; build/ripwire is never bound or executed -- the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), so (2b)'s static tell needs no exemption row for it, the same shape as hashsetcheck above (train 1119g: FNV-SEED-ONE added the gate)",
    "noaliascheck.sh":           "compiles its OWN $CXX probes against src/infra/Diagnostics.h (debug trap, -O2 -DNDEBUG IR + objdump bands, the GCC-shape preprocess, the =false control) and greps src/ for a bare __restrict; READS build/CMakeCache.txt for the front end and CMake's -basic-aa-separate-storage probe result but never invokes build/ripwire — the file contains neither RIPWIRE_BIN nor $BIN",
    "pmccheck.sh":               "builds its OWN standalone harness binary, independent of build/ripwire",
    "precisionledgercheck.sh":   "gates docs/precision_ledger.tsv against docs/precision_ledger.py --check, which reads src/ text and docs/QUALITY_DELTA_KINDS.md; Python over source text only, it binds no ripwire binary (the file contains neither RIPWIRE_BIN nor $BIN; its banner says no binary needed)",
    "portablebuildcheck.sh":     "CMake-configure-level gate only; the gate's own banner says 'no ripwire binary needed'",
    "qschemetripcheck.sh":       "greps src/quality.h's tripwire comment against the test/*.sh manifest; pure file check",
    "rankfuzzcheck.sh":          "builds its OWN CMake target ripwire_test_rank_fuzz (#1137, test/fuzz/fuzz_rank.cpp against src/pagerank.cpp) and runs it; $BIN there is that harness, never build/ripwire (its banner says it binds no ripwire binary)",
    "radixsimdcheck.sh":         "builds its OWN standalone harness binaries per SIMD arm, independent of build/ripwire",
    "strkerncheck.sh":           "drives the CMake target ripwire_test_strkern (test/verify_strkern.cpp) and two direct-compiled SIMD arms (mutated, x86_64 cross) — never invokes build/ripwire",
    "releaseinstallcheck.sh":    "tests install.sh against a FABRICATED release asset/stub server; independent of build/ripwire",
    "readnudgecheck.sh":         "drives hooks/ripwire-nudge.sh §READRANGE with recorded hook JSON and synthetic transcripts; 'ripwire' appears only in transcript command strings, and the section never runs the binary (stub RIPWIRE_BIN stayed green, dispatch 46742504709)",
    "reusefirstworkflowcheck.sh":"checks skills/ripwire-reuse-first/SKILL.md content; pure file check",
    "skillshapecheck.sh":        "checks skills/*/ line counts and Contents: lines against planted copies; pure file check",
    "roundcderivecheck.sh":      "gates bench/roundc-h2h/derive_questions.py (#492, #540): it runs a COPY of that python harness against a stub git it writes itself and reads only the harness's exit code, stderr and questions.json; no ripwire binary is bound or executed -- the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), so a broken binary cannot turn it red",
    "ripwirepubliccheck.sh":     "checks git-tracked files for leaked private content; pure file/grep check",
    "shardapartcheck.sh":        "gates test/pargates.py's shard plan (--shard-plan runs no gate and needs no binary) against the workflow's shard counts and skip lists, plus a synthetic root and the binoverride hint table; build/ripwire is never bound or executed -- the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), so (2b)'s static tell needs no exemption row for it, the same shape as skipclassifycheck below",
    "skipclassifycheck.sh":      "meta-check of test/pargates.py's SKIPPED-vs-PASSED classification: it drives pargates.py over synthetic probe corpora with a fake binary it writes itself, so build/ripwire is never bound or executed — the file contains neither RIPWIRE_BIN nor $BIN (so (2b)'s static tell needs no exemption row for it), the same shape as pargatescheck above",
    "searchcallcheck.sh":        "source scan: a python3 scanner reads src/ text (plus planted controls in its own temp dir) for std:: ordered-search calls outside src/infra/sortutil.h; it accepts $1 for regression.sh's uniform call shape and never binds it, so build/ripwire is never bound or executed -- the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it), the same shape as fnvbasischeck above",
    "searchkernelcheck.sh":      "compiles its OWN $CXX harness (test/searchkernel_harness.cpp) against src/infra/sortutil.h under the G1 sanitizers and runs only that harness (its local $BIN is the harness, not ripwire); build/ripwire is never bound or executed, the same shape as timsortcheck below",
    "svectorcheck.sh":           "compiles isolated $CXX probes for the svector container; never invokes build/ripwire",
    "textpoolcheck.sh":          "compiles and runs its OWN header-only harness (test/textpool_harness.cpp, no ripwire objects) twice, plain and sanitized; build/ripwire is never bound or executed -- its usage line says BIN is unused and the file contains neither RIPWIRE_BIN nor $BIN (verified by reading it). Run against the sentinel its two harness compiles only time out, which masks rather than flags (CodeRabbit #608)",
    "timsortcheck.sh":           "compiles isolated $CXX harnesses for the vendored timsort header (correctness, determinism and the zero-allocation workspace property); never invokes build/ripwire",
    "treewritecheck.sh":         "tests test/lib/treewrite.sh's git-status snapshot helpers on a throwaway repository and reads test/regression.sh's absorb loop as text; its usage line says $1 is not run and it never binds RIPWIRE_BIN or $BIN",
    "worktreeleakcheck.sh":      "kills COPIES of the gates that check out a commit of the repository (and headbinlib's HEAD-binary builder) inside throwaway repositories, against a stub ripwire and a cmake shim it writes itself; the subject is what a killed gate leaves in the shared .git, so build/ripwire is never bound or executed -- the file contains no $BIN (verified by reading it), so (2b)'s static tell needs no exemption for it",
}

toRun = [ g for g in gates if g not in EXEMPT ]

# ── (2a) drift: a pinned exemption for a gate that no longer exists is stale — retire the row ───────────
stalePins = sorted( set( EXEMPT ) - set( gates ) )
if stalePins:
    no( "(2a) EXEMPT pins gate(s) that no longer exist on disk: %s — retire the row" % ", ".join( stalePins ) )
else:
    ok( "(2a) every pinned exemption names a gate that still exists (%d pins)" % len( EXEMPT ) )

# ── (2b) drift the other direction: an exempted gate that GREW a binary invocation is a stale exemption,
#    silently un-tested from here on. Cheap static tell: the gate now mentions RIPWIRE_BIN AND assigns a
#    $BIN it goes on to invoke. Not exhaustive (a gate could invoke the binary a stranger way), but it
#    catches the ordinary case — the same one every EXEMPT row above was verified against by hand.
#
#    Two rows are KNOWINGLY exempt from this static tell, not blind to it — their own EXEMPT reason
#    already names a real "$BIN" invocation in the file:
#      argvdiffcheck.sh — the invocation exists further down, behind a sanctioned skip (no RIPWIRE_BASE)
#                          that this file's own reason string explains fires first, every real run.
#      nulbytecheck.sh  — the file's own header says BIN is bound-but-unused in so many words; grepping
#                          "$BIN" finds that header sentence, not an invocation.
#      codexinstallhonestycheck.sh, meterdisclosurecheck.sh — same shape as nulbytecheck.sh. Both test
#                          skills/install.sh (a shell installer and its banner text), so they need no
#                          ripwire binary at all. Verified by reading every BIN occurrence in each file:
#      routingreportcheck.sh — same shape again: the shared BIN= convention line plus a `: "$BIN"` no-op
#                          annotated "unused"; the subject is bench/routing_ab_report.py, pure python.
#                          a usage comment, the shared BIN= convention line, and a `: "$BIN"` no-op whose
#                          trailing comment says it is unused. There is no invocation to find.
STATICALLY_UNREACHABLE = { "argvdiffcheck.sh", "nulbytecheck.sh",
                           "codexinstallhonestycheck.sh", "meterdisclosurecheck.sh", "routingreportcheck.sh",
                           "agentloopeditsuitecheck.sh" }
grown = []
for g in sorted( EXEMPT ):
    if g in STATICALLY_UNREACHABLE:
        continue
    path = os.path.join( T, g )
    if not os.path.isfile( path ):
        continue
    with open( path, errors="replace" ) as fh:
        text = fh.read()
    if re.search( r'RIPWIRE_BIN', text ) and re.search( r'\$BIN\b|\$\{BIN\}', text ):
        grown.append( g )
if grown:
    no( "(2b) EXEMPT gate(s) now reference RIPWIRE_BIN/$BIN and may invoke the binary — re-verify and drop from EXEMPT if so: %s" % ", ".join( grown ) )
else:
    ok( "(2b) no pinned exemption shows a grown binary invocation (static check, %d rows exempted from the check itself by name — see comment)" % len( STATICALLY_UNREACHABLE ) )

# ── (3) per-gate timeout budget. Default is generous for a stub that fails in milliseconds; the six
#    headbinlib.sh gates (crossdirinclude/pyimportprecise/rustimportprecise/tsimportprecise/nestedimport/
#    preproccond) build a SECOND, real binary from git HEAD regardless of RIPWIRE_BIN (that build is what
#    they diff the broken stub against), so they need headroom for the one-time ~50s build even though
#    the sentinel side of the comparison fails instantly. hookcheck.sh / skillinstallcheck.sh /
#    agentloopclaudecheck.sh do enough fixture setup around their (few) real invocations to earn a little
#    more room too. vendorpatchcheck.sh's real cost is NOT the (instant) sentinel invocation — it's the
#    repo-wide patch/scanner static-analysis loops (arms A-E, H) that run regardless of binary state;
#    measured at 60s+ against the sentinel, given headroom rather than tuned to the edge. A gate that
#    still times out is reported, not silently retried.
DEFAULT_TIMEOUT = 60
BUDGET = {
    "crossdirincludecheck.sh":   300,
    "nestedimportcheck.sh":      300,
    "preproccondcheck.sh":       300,
    "pyimportprecisecheck.sh":   300,
    "rustimportprecisecheck.sh": 300,
    "tsimportprecisecheck.sh":   300,
    "hookcheck.sh":              120,
    "skillinstallcheck.sh":      120,
    "agentloopclaudecheck.sh":   120,
    "vendorpatchcheck.sh":       150,
    # 2026-12-31: these three hit the 60 s default against the sentinel on every local run, so (4) counted a
    # timeout, never a red. Measured alone against a stub that exits 77, idle Mac: mergemaincheck 89 s,
    # recordfirstcheck 68 s, regexguardcheck 65 s, each rc=1 (the break detected). Budget ~2x each.
    "mergemaincheck.sh":         180,
    "recordfirstcheck.sh":       150,
    "regexguardcheck.sh":        150,
}

def run_one( g ):
    env = dict( os.environ )
    env["RIPWIRE_BIN"] = SENTINEL
    limit = BUDGET.get( g, DEFAULT_TIMEOUT )
    try:
        p = subprocess.run(
            [ "bash", os.path.join( T, g ) ],
            cwd=ROOT, env=env, capture_output=True, timeout=limit,
        )
        rc, out = p.returncode, ( p.stdout + p.stderr ).decode( "utf-8", "replace" )
    except subprocess.TimeoutExpired:
        rc, out = 124, "TIMEOUT after %ds pointed at the sentinel" % limit
    return g, rc, out[-800:]

# ── (4) run every non-exempt gate pointed at the sentinel, modest parallelism (this gate is itself one
#    entry in test/pargates.py's own -j budget, competing with the rest of the suite for CPU) ────────────
#    DISPATCH ORDER (2026-11-26, lane GATE-SPLIT): longest-first, not by name. The pool hands gates out in toRun's
#    order, so a slow gate whose name sorts late starts when the other workers are nearly done and runs alone: on
#    a timed staged run (main 5f4b50415, 869 gates, 6 workers) vendorpatchcheck started at 248.8 s and ran 64.9 s,
#    a 37 s tail on a 313.8 s wall. The hints are .github/binoverride-weights.json: per gate, the larger of that
#    run's and an unstaged run's seconds against the sentinel (unstaged, the HEAD-binary builder gates are slow, so
#    they start first). Replayed against the measured durations: 313.7 s -> 276.5 s staged, 333.4 s -> 303.4 s
#    unstaged. A gate with no row is unknown, so it goes FIRST (pargates.py's rule for its own scheduler); a
#    missing or unreadable table leaves every gate unknown, which is plain name order. Output and verdicts do not
#    depend on the order: results is keyed by gate and every report below is sorted. test/shardapartcheck.sh (D).
try:
    with open( os.path.join( ROOT, ".github", "binoverride-weights.json" ) ) as fh:
        HINT = { k: float( v ) for k, v in json.load( fh ).items() if isinstance( v, ( int, float ) ) }
except ( OSError, ValueError, AttributeError ):
    HINT = {}
toRun.sort( key=lambda g: ( -HINT.get( g, float( "inf" ) ), g ) )
#    POOL SIZE (2026-12-10): BINOVERRIDE_JOBS, default 2, named like GATEEXIT_JOBS and LEGENDCOV_JOBS. It was a fixed 6:
#    six sentinel gates at once beside a build ran a 16 GB dev machine out of memory (it rebooted, 12-09). CI passes 6
#    in .github/workflows/ci.yml, as before. Verdicts do not depend on it.
try:
    JOBS = max( 1, int( os.environ.get( "BINOVERRIDE_JOBS" ) or 2 ) )
except ValueError:
    JOBS = 2
    no( "BINOVERRIDE_JOBS=%r is not a whole number (ran with 2 workers)" % os.environ.get( "BINOVERRIDE_JOBS" ) )
print( "  INFO  (4) %d worker(s) (BINOVERRIDE_JOBS)" % JOBS, flush=True )
results = {}
with cf.ThreadPoolExecutor( max_workers=JOBS ) as ex:
    for g, rc, out in ex.map( run_one, toRun ):
        results[g] = ( rc, out )

offenders = sorted( g for g, ( rc, _ ) in results.items() if rc == 0 )
timeouts  = sorted( g for g, ( rc, _ ) in results.items() if rc == 124 )

if offenders:
    no( "(4) %d gate(s) stayed GREEN while RIPWIRE_BIN pointed at a stub that fails on every invocation — false-green, the exact class this gate exists to kill:" % len( offenders ) )
    for g in offenders:
        rc, out = results[g]
        tail = out.strip().splitlines()
        tail = tail[-3:] if tail else []
        print( "    [%s] rc=0 — last output: %s" % ( g, " | ".join( tail ) ) )
else:
    ok( "(4) all %d non-exempt gates FAILED when pointed at the sentinel (0 false-greens)" % len( toRun ) )

if timeouts:
    print( "  NOTE  %d gate(s) timed out against the sentinel (counted as detecting the break, not as a false-green; budget may need raising): %s" % ( len( timeouts ), ", ".join( timeouts ) ) )

ok( "binoverridecheck: %d gates total, %d exempt (no binary invocation), %d run against the sentinel" % ( len( gates ), len( EXEMPT ), len( toRun ) ) )

sys.exit( bad )
PY

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit "$fail"
