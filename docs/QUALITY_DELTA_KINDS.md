# The `--quality-delta` kinds

`--quality-delta` reports only what a change made worse, in sixteen kinds. `--help` and the answer's own legend define
every kind and attribute in full; this page is the index, one line per kind, plus a section for a kind whose rules need
more room than a legend sentence. A row gates (exit 2) only when it is unacked, in scope, major and on a symbol that existed
at the baseline; new-symbol rows never gate, except defect-shape format-arity/npos-wrap/unsigned-wrap, a new function at the
ceiling and a tangled new function. `placeholder`, `super-linear` and `perf-shape` rows never gate.

| Kind | What a row says |
| --- | --- |
| `complexity` | a function's cognitive complexity crossed or grew over the bar |
| `verbosity` | a function's lines crossed or grew over the bar |
| `nesting` | a function's nesting depth crossed or grew over the bar |
| `params` | a function's parameter count crossed or grew over the bar |
| `duplication` | a new clone of existing code |
| `dead-code` | a symbol the change left with no caller |
| `api-surface` | new public contract drift |
| `error-masking` | an error swallowed or logged without its error |
| `short-horizon-churn` | code rewritten again within two weeks |
| `new-clone-of-reused-helper` | a new body that copies a well-reused helper |
| `placeholder` | an added stub or TODO |
| `defect-shape` | a defect review kept finding by hand (`defect=` names the shape) |
| `tangle` | a long function's nesting, deep share and steering locals |
| `coupling` | a new import cycle between two areas of the tree (report-only); classes, files and directories that gained couplings as a root count |
| `super-linear` | work a loop repeats over a container that can grow |
| `perf-shape` | a hint: the change added a shape inside a symbol it wrote (`rule=` names it: `deprecated-call`) |

## `super-linear`

The fifteenth kind names work inside a loop that grows faster than linearly: a search, a count, a whole pass or an inner
loop repeated on each trip of an enclosing loop over the same or a growing container. `why=` gives the order (`N^2` …
`N^4+`), the containers outer to inner, and what repeats; `call=` names the repeated operation. Stage 1 reads one
function's own loops in C and C++ and is report-only: a row never gates and never moves the exit code.

What counts as a scan, a bound, an item and a constant, per language, and what a row never claims:
[`SUPERLINEAR_IDIOMS.md`](SUPERLINEAR_IDIOMS.md). The kill switch is `--quality-off=super-linear` (or
`super-linear:<lang>`), also `RIPWIRE_QUALITY_OFF`.
