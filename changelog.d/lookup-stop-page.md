### Added — an exact lookup answer says it is complete (`stop=`), and stops printing what reads as "keep looking"

When a `--callers`, `--defs` or `--grep` answer is graded `set="exact"` — the whole set in the indexed tree — its root now carries
`stop=` in words: `exact: every caller of NAME in the indexed tree; call lines listed.`, `exact: every definition of NAME in the
indexed tree, with its lines. Nothing more to find.`, or `complete: every occurrence in the indexed tree.` On those answers the
attributes that read as "this may be incomplete" are left out: on the callers verb the repo-wide resolver gauges, `counts_floor=`,
`hop_tested=`/`hop_untested=` and `next=`; on the defs verb `next=`; on the grep verb a `next=` that only continues the scan (one
naming another verb, such as `--uses=` of the constant holding the literal, stays). A `--for` question routed to the defs or grep verb
gets the same page, and a where-defined question served the tiny page gets its lookup form (no act line, no `<more>`, no
`confidence=`, no question-sites block). Nothing changes on a floor, a window cut or a row resolved by name alone; `--legend=full`
serves the same page with its full legend. `--lookup-stop=off` (or `RIPWIRE_LOOKUP_STOP=0`) serves every answer as before.
