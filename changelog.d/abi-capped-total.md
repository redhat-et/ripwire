### Fixed — `--abi`'s truncated answer now says what the cut was against

A `--abi` run whose per-ref display cap fired answered `<abi capped="1" dropped="142">` and
`<ref … shown="12" capped="1">` with no total on either element. The root's total was recoverable only
by adding `shown=` and `dropped=` — a spelling no other verb uses — and the ref's was not on the
element at all: the kind counters beside it count every parsed row, the kinds the view does not list
included, so on one real branch they summed to 620 over a listed total of 154. Both elements now carry
`total=`, rule 2's primary spelling (`src/pageview.h`, THE TRUNCATION VOCABULARY), so `shown=` plus
`capped=` read the same on `--abi` as on every other verb.

This was `test/truncvocabcheck.sh` arm (F) going red, and the reason it survived is worth more than the
fix: the arm only judges elements that actually capped, `--abi`'s cap needs a branch that authored 13
differing structs, and no fresh clone has one — so CI had only ever seen the untruncated shape, and the
red appeared only on a long-lived checkout. Arm (F2) now BUILDS the capped state (a two-commit
fixture repository, the way `test/historywalkcheck.sh` builds a history) and asserts the truncated
shape on every run, with the pre-fix shape as its mutation control.
