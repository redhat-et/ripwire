# clean-env.sh — the ambient environment a gate must not inherit. SOURCED, not run. Source this FIRST,
# then set whatever homes, repos and variables the gate actually needs.
#
# TWO families, found the same way and fixed in the same place.
#
# (1) AGENT HOMES (#298, @s0undt3ch). CODEX_HOME/AGENTS_HOME/HERMES_HOME/CLAUDE_CONFIG_DIR/
#     RIPWIRE_DATA_HOME override the default an agent's tools derive from HOME, so a gate that only sets
#     HOME= per invocation is not sandboxed on a machine where any of these is already exported.
#
# (2) GIT REPOSITORY SELECTION (CodeRabbit on the train-13 branch). `git -C DIR` changes the working
#     DIRECTORY; it does NOT override the ENVIRONMENT, and every variable below outranks it. So a gate
#     that builds a throwaway repo and asks it a question — `git -C "$REPO" rev-parse HEAD`,
#     `git -C "$REPO" log` — gets an answer from SOMEBODY ELSE'S repository when any of these is set, and
#     then passes or fails on data it did not select. `git init` is affected too: with GIT_DIR set it
#     initialises there. The exposure is ordinary, not exotic — a git hook running the suite, a CI job
#     that exported GIT_DIR, `git rebase --exec`, a shell inside `git filter-branch`.
#
#     GIT_PREFIX is in the list for a different reason than the rest: git sets it for its own aliases and
#     subcommands, and a relative path inside a gate then resolves against it.
#
# Both families were first found as partial hand-rolled copies at the call sites — two for the git family
# (dispatchordercheck, pagingsweepcheck), each missing names the other had — which is why the clearing
# lives here and not there. test/gitenvhermeticcheck.sh pins the list and sweeps the tree for a gate that
# builds a repo without sourcing this file.
unset CODEX_HOME AGENTS_HOME HERMES_HOME CLAUDE_CONFIG_DIR RIPWIRE_DATA_HOME
# (3) THE MEMORY GUARD (#350): an exported limit or test trip changes what every gate's ripwire answers.
#     RIPWIRE_MEM_BUDGET_MB is the allocator line's own knob (memceiling.h) and belongs here for a stronger reason
#     than the others: an exported value that is not 0 or a whole MiB count of at least 64 refuses EVERY ordinary
#     invocation at exit 1, so a gate would fail before reaching whatever it meant to assert, and an exported small
#     value would refuse mid-run at exit 5. An arm that wants the line off still sets it per command.
#     RIPWIRE_TEST_SOFTLINES=0 (memguard.h) turns the guard's time-gated soft lines off: exported, it would silently turn
#     every arm that needs a REAL soft stop (memguardcheck B12, the B8se and memceilingcheck Ke premises) into a run the
#     hard line alone decides. The arms that want it set it per command.
#     RIPWIRE_TEST_MEM_AVAILABLE_MB (poolworkers.h) replaces the OS's available-memory reading the pools size their workers
#     from: exported, it would pin every gate's worker counts (never its answer) and turn memguardcheck (P1)/(P2) into
#     arms about the exported value. The arms that want it set it per command.
unset RIPWIRE_MAX_MEMORY RIPWIRE_TEST_MEMGUARD RIPWIRE_MEM_BUDGET_MB RIPWIRE_TEST_SOFTLINES RIPWIRE_TEST_MEM_AVAILABLE_MB
# (4) THE GIT BUDGETS (gitmine.h THE BUDGET / THE READ BUDGET): an exported RIPWIRE_GIT_WALK_SECONDS or
#     RIPWIRE_GIT_READ_SECONDS changes where every gate's history walk and diff reads get CUT, and `0` removes the
#     limit altogether. scripts/ci-xplat-outputs.sh exports the walk one deliberately, so a gate suite run from a
#     shell that sourced a CI environment would be measuring budgets it never chose. An arm that wants a budget
#     still sets it per command, which is how historywalkcheck, situnamecheck and gitreaddeadlinecheck use them. The walk's silence
#     limit and its slow-walk log threshold (gitmine.h THE BUDGET, WALK-CLOCK-SILENCE) belong to the same family.
unset RIPWIRE_GIT_WALK_SECONDS RIPWIRE_GIT_WALK_COMMITS RIPWIRE_GIT_READ_SECONDS RIPWIRE_GIT_WALK_SILENCE_SECONDS RIPWIRE_GIT_WALK_LOG_SECONDS
# (5) THE RUBY BASE-SCOPE SEAM (#325, resolve.h rubyBaseUnscopedTestSeam): forces every Ruby base onto the byName fallback.
unset RIPWIRE_TEST_RUBY_BASE_UNSCOPED
unset GIT_DIR GIT_WORK_TREE GIT_COMMON_DIR GIT_INDEX_FILE GIT_OBJECT_DIRECTORY GIT_ALTERNATE_OBJECT_DIRECTORIES GIT_PREFIX
# (6) INSTALLER OPT-OUTS. RIPWIRE_NO_WORKFLOW_HOOK skips the workflow hook a Claude install registers by default
#     (lane WORKFLOW-DEFAULT, 2026-12-02); exported in the caller's shell it would turn every gate that counts that
#     install's settings.json entries red, or green for the wrong reason.
unset RIPWIRE_NO_WORKFLOW_HOOK
# (7) CACHE OVERRIDES (#303): gates must control their cache directories and eviction limits.
unset RIPWIRE_CACHE_DIR RIPWIRE_CACHE_MAX_AGE_DAYS RIPWIRE_CACHE_MAX_BLOBS RIPWIRE_CACHE_MAX_BYTES
# (8) THE WORKING-TREE PRIOR (forworktreeprior.h RIPWIRE_WORKTREE_PRIOR=1): exported in the caller's shell it
#     switches the row dump to the v2/48 schema (forrowfeatures.h:153), so every gate that asserts the default
#     v1/47 columns fails against a correct binary. An arm that wants the prior on sets it per command.
unset RIPWIRE_WORKTREE_PRIOR
