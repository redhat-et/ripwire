### Added — `--for=TASK --given=SYM`: once one site of a fix is found, the functions that change with it follow it (MCP `for`: `given`)

An agent that has confirmed one function of a change now asks where the rest of the change is. `--given=SYM[,SYM]` puts the named
site(s) first. The next 20 rows are the best function rows of the answer's top 10 files, plus each site's own file. They are scored
by one fixed blend:

- the plain `--for` place;
- body-word cosine to the site;
- a call edge or shared neighbour;
- the same class;
- line distance within the file.

The rerank is a permutation of the answer's own rows: no row is added or dropped. An unresolved or too-ambiguous selector is named
in the answer's note and leaves the order untouched. A `file:name` whose many definitions sit in the named file (`typing.overload`
stubs, `singledispatch` registrations) uses the longest one, the implementation, and the note says so. With sites the answer's head keeps that order: the round-robin that otherwise moves ranks 1-8 to distinct files stands down (CLI and MCP `for`). Without `--given` every answer is byte-identical: 70 CLI and 10 MCP answers
were compared against the previous build.

Measured in the binary on 742 multi-function LocBench tune issues (2,504 queries, one per confirmed gold function; CIs are
repo-clustered, 118 repos). Strict complete@10 means every remaining gold function is in the top 10, with the given site excluded.

| | strict complete@10 | fn@5 | fn@1 |
| --- | --- | --- | --- |
| `--for` alone | 39.0 | 48.7 | 22.8 |
| `--for --given` | 52.9 | 63.5 | 26.7 |
| gain | +13.9 [+11.7, +16.3] | +14.8 [+12.6, +17.1] | +4.0 [+2.7, +5.3] |

The task text carries the gain. With only the symbol as the task (`--for="<path> <Name>" --given=…`), complete@10 is 39.5, no
better than `--for` alone.

What it does NOT mean:

- These are tune issues. The blend was chosen on them, by a repo-grouped 5-fold CV in which every fold chose the same weights.
  Tune gains have overstated LocBench before.
- The gain is mostly within the site's own file. Per pair, offline, same-file recall@10 gains +31 points and other files only
  +4 [+0.5, +7.1].
