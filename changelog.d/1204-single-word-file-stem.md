### Fixed — a single-word file stem resolves on `--for`'s file page (#1204)

The `--for` file page legend promises "a basename, a file stem, a path, or a file of a named-dir", but
`extractStemTokens` only ever emitted a token with an interior `-` or `_`, so a single-word stem answered
nothing: `--for=cachelint` (this repository) found no `src/cachelint.h`, and `--for=cachelint.h` did. The
stem words now include the subject's plain words, resolved under the conditions `resolveStemFile` already
states — exactly one code file carries the stem, and no indexed symbol is named that — plus two a plain word
needs: it must be 8 characters or longer, and that one file must be SOURCE tier (read through `pathTierOf`,
so `bench/`, `fixture/` and `testdata/` count as test). A plain word never takes the many-file stem shape
that a hyphen/snake stem token keeps. `cachelint`, `didyoumean` and `compactlegend` get their page while
`graph`, `main`, `quality`, `geometry` and `scheduler` stay a name or a ranked list. Gate:
`test/forfileanchorcheck.sh` arms S1/S2/S3/S4/S5/S6.

What it does NOT mean: the 8-character floor is a heuristic, not a rule. It keeps the short common words
(`quality`, `version`, `writes`, `lists`, `check`) off the file page, and it cannot separate a LONGER English
word that is the unique source stem — `--for=platform`, `--for=ensemble`, `--for=readability` and
`--for=columnar` open a file page now where main answered the ranked list.
