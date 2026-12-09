### Added — `--merge-scout` reports a contract break between two branches that merge textually clean

`--merge-scout` compared two branches by place: the same symbol changed on both (`conflicts=`), or two symbols in
one file (`risks=`). A merge can break with neither: branch A adds a required parameter to a function and refits
the callers it knows, branch B adds a new caller, in a new file, that passes the old argument list. On three
fixtures built that way (Python, TypeScript, C++) the pair row read `conflicts="0" risks="0"`, while
`--edit-check` on the merged tree reported `incompatible="1"`.

A pair now carries `contracts="N"` and one `<contract>` row per such call:

```
<pair a="A" b="B" conflicts="0" risks="0" contracts="1"><contract p="pkg/core.py" id="compute_total" by="A"
params_was="1" params_now="2" in="invoice_line" site="pkg/invoice.py:4" args="1"/></pair>
<landing order="A,B" contract_fix="B"/>
```

`by=` is the arm that moved the parameter count against its own merge base; `in=` and `site=` are the other arm's
changed symbol and the call inside it; `args=` is what the call passes. A row is a call that is valid on the tree
it was written on and that `--edit-check`'s arity test proves incompatible with every definition of the name on
the `by=` arm's tree and every one the site arm itself added (a branch that brings its own same-named function and
calls that one draws no row). Both directions of every pair are checked. `contract_fix=` on the landing row lists the arms
that must refit a call site: no landing order removes the break, so the order only changes on a conflict-count
tie, where the arm that moved the contract now lands first.

What it does not mean. Calls bind by name, so `contracts=` is a floor and a row is evidence to open, not proof;
`amb_defs=K` says the name has K definition sites the merge would hold. A call at file scope, a call whose
argument list is not countable, a variadic or defaulted parameter list, a name that keeps any definition admitting
the call, and a publicness-only change draw no row. `contracts_ok="0"` on a pair says an arm's tree could not be
re-read, so its count is unknown.

Every answer with no such row is byte-identical to before, legend included, and costs nothing extra: the check
opens a tree only when some arm changed a parameter count. `--stray-content --plan` and `--plan-lanes` do not run
it yet.
