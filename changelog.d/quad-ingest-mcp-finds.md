### Changed — two nested scans in ingest answer a membership question from a hash instead, and two audited sites measured cold

Four rows of the 2026-11-28 super-linear audit, which timed nothing. Two were hot on a real in-tree
driver and are fixed; two are COLD and were left exactly as they are. Every fraction below is retired
instructions (`/usr/bin/time -l`), measured by adding an env-gated SECOND pass over the audited loop so
the delta is one extra execution of that site and nothing else — this host carried a load average
between 5 and 31 while this work ran, so no wall-clock number decides anything here. Nothing about what
the index STORES changed in any of the four, only how a lookup is performed, so **`kCacheVersion` is
unchanged** and no corpus is re-indexed.

- **Row 12, JS/TS rebinding writes — HOT at 3.0%, fixed.** `captureJsRebindFacts` resolved every
  rebinding write by scanning ALL of a file's declarations for the innermost one enclosing it, then
  scanning them ALL AGAIN for whether that declaration already pinned a definition: writes x decls,
  twice. Both scans open on the same name test, so the declarations are now grouped by name once and
  each write reads its own name's bucket. The bucket is a LIST in the walk's order, never a set: the
  pick is the innermost enclosing declaration, an order-dependent choice whose ties are broken by node
  start byte. Driver: angular's in-tree 2.8 MB `.github/actions/deploy-docs-site/main.js`, a real
  minified bundle. Counter: 1,930 writes x 6,671 declarations = **20,388,891** inner iterations, 3.09%
  of the run; after, **286,280** (one hash per write, one bucket insert per declaration, and only the
  same-name declarations walked), and the corpus retires 2.98-3.00% fewer instructions
  (11.677 G vs 12.037 G, 3 interleaved reps).
- **Row 13, the L3 fn-pointer clobber sweep — HOT at 1.6%, fixed.** `bindsFinalize` asked "does this
  var have a recognizable fn binding anywhere in this file?" by scanning the whole positive list per
  candidate. Nothing reads WHICH positive answered, so the positives go into one `HashSet`. Driver:
  cpython's generated `Python/executor_cases.c.h`, 1.04 MB in tree — **not** the "C file with thousands
  of function-pointer assignments" the audit imagined, which exists nowhere in the 41 local corpora
  (the worst hand-written one, cpython `Modules/posixmodule.c`, reaches 842 x 48 = 39,306). Counter:
  1,890 x 2,613 = **3,898,185** inner iterations, 1.60% of the run; after, **4,503** (2,613 set inserts
  plus 1,890 lookups), and the corpus
  retires 1.58-1.62% fewer instructions (6.077 G vs 6.176 G, 3 interleaved reps).
- **Row 14, Rust `finishFn` — COLD at 0.20%, unchanged.** Two `std::ranges::count` calls over a
  function's bound names per pending row. The audit suggested a set. **A set would be wrong**: the first
  call is a membership test (`> 0`), but the second's value is read as 0, exactly 1, or more than 1 —
  a parameter *rebound* somewhere in the function is never a function value, which only a multiplicity
  can say. A `HashSet` loses precisely that. It is also not hot: the audit's "a 3K-line Rust fn is ~1e7"
  is realized nowhere in tree. The whole of zed (122 MB of Rust) totals 4,259,655 element visits against
  19.92 s of user CPU, nushell 1,491,519 against 4.34 s, and the single worst Rust file anywhere local,
  `zed/crates/editor/src/element.rs` (581 KB), 377,205 — which the doubling instrument priced at 0.196%
  of that file's own ingest, with the measurement deliberately over-counting (it runs the parameter
  `find` unconditionally, which the real loop does not).
- **Row 16, MCP `fetch_body` by name — COLD at 0.04%, unchanged.** The dedup of distinct handles across
  a name's matches is a linear `find` over a growing vector. On the audit's own driver, one warm
  `fetch_body` call for `print` over the whole 2.8 GB llvm-project, the name has 1,791 matches and the
  finds run **1,413,834** comparisons — 1.10 G of 2,743 G retired instructions, which is 0.040% of the
  call and an order of magnitude BELOW that run's own rep-to-rep variance (+-11 G). `llvm/lib` alone is
  0.025%, and the largest name there (`print`, 550 matches) is 127,232 comparisons. The quadratic is
  real and would matter at a far larger match count; at every count that exists it is noise.

`test/quadmembershipscalecheck.sh` is the new scaling gate for the two fixes. It pins the answers first
(including the innermost-declaration pick and, for row 13, the membership itself: `&fn` escaping into a
mutator with two vars that both bind `&alpha`, so the set must answer yes for one and no for the other),
then bounds each site's share of its fixture's ingest and its 4x step on the ISOLATED cost, from user CPU
only. Every arm was proven red on origin/main's binary (share 591% and 268% against a 160% cap; 16.1x
and 16.8x steps against an 8x cap) with the answer arms still passing there, and the two rules carry
self-tests on those measured pairs so a "must not exceed" bound is shown able to say no.

Byte identity, the whole bar for three ingest-side rows: the default map is byte-identical to
origin/main's binary on angular's bundle, cpython's `executor_cases.c.h`, eslint, koa, fastify, vscode,
tmux, libzmq and all of cpython, as are `--for` on eslint and vscode and `--lint` on tmux — twelve
comparisons, zero bytes moved.

One finding the audit did not list, reported and NOT fixed here: the same JS walk pays a second,
unrelated super-linear cost on a single `let a0,a1,...,aN;` — the shape real minified code actually uses.
The per-declarator const-ness test (`kinds.hasChild( statement, JsK::KwConst, ... )`) rescans that one
declaration's whole child list, so the walk costs O(declarators^2) per declaration. Measured on the
fixed binary with 8,000 names held constant and the declarators per `let` swept: 0.13 s at 1, 0.19 s at
100, 0.43 s at 500, 0.72 s at 1,000, 2.48 s at 4,000, 4.88 s at 8,000 — linear in the group size, so
N x G overall, and on that fixture 24x the cost of row 12 itself. It is a different mechanism (a
tree-child rescan, `test/childwalkscalecheck.sh`'s family), its share on a real bundle was NOT measured,
and this gate's fixture spells one `let` per name so that row 12's own cost is what it reads.
