### Changed — `--for` ranks prose tasks better: file and function hits up on fresh issues it was never tuned on

On a prose task (an issue, a bug report, a sentence), `--for` now runs these extra ranking passes after its lexical scoring:

- **Query cleanup:** issue boilerplate is stripped from the query.
- **Name-prose fusion:** name and prose evidence are combined.
- **Text-anchor lifts:** literals, `file:line` and trace frames named in the task lift their symbols.
- **Graph pull:** symbols the leading rows call can rise.
- **Ladders:** an in-file ladder and a class-member ladder place a top row's neighbours just below it. The class-member ladder lifts out-of-line definitions only in languages that write them (C++, Objective-C, Go, Rust), and never a header declaration or a constructor.
- **File-evidence prior:** a bounded file-level term, so a file with several moderate hits is not out-ranked by one sharp hit elsewhere. A symbol the task names exactly (`Type.method`, or a bare identifier such as `parse_args()` that is the only symbol of that name) never sinks below a row it led.
- **Multi-gold:** when the top file holds several close definitions, they lead together.
- **Row signal and class rows:** a class row that would take a top-10 slot yields it to a function row. The class row stays in the answer just below the top 10.

All of this runs locally and deterministically, with no model. Each pass has an off-switch:

- `RIPWIRE_NO_FILE_PRIOR=1`
- `RIPWIRE_NO_GRAPH_PULL=1`
- `RIPWIRE_INFILE=0`, `RIPWIRE_CLSMEM=0`
- `RIPWIRE_MULTIGOLD=0`, `RIPWIRE_ROWSIGNAL=0`, `RIPWIRE_CLASSROWS=0`
- `RIPWIRE_STEMTOK=0`
- `RIPWIRE_NO_LITERAL_LIFT=1`, `RIPWIRE_NO_LINE_ANCHOR_LIFT=1`, `RIPWIRE_NO_TRACE_FRAME_LIFT=1`

A name-exact query (`--for=SymbolName`) still takes the name-exact route and is unaffected; the stem-token lift (`RIPWIRE_STEMTOK`) is a prose-route pass too, so `--for=utils.formatDate` never reads `utils` as a file-name word. The MCP `for` and `explore` verbs rank through the same code (see the MCP entry).

**Measured** with LocAgent's scoring convention (gold from `edit_functions`; a hit means min(k, |gold|) gold entries are in the top k). Comparisons are paired, with a 95% CI from a repository-clustered bootstrap.

| Set | Metric | 0.7.1 | This release | Difference [95% CI] |
|---|---|---|---|---|
| Fresh: 253 issues from 128 repositories, mined after the tuning was frozen | file@10 | 76.7% | 81.0% | +4.4 points [+0.8, +7.9] |
| | fn@10 | 39.5% | 45.1% | +5.5 points [+0.4, +10.8] |
| Loc-Bench V1 (560 issues) | file@10 | 72.9% | 81.3% | |
| | fn@10 | 33.4% | 48.8% | |
| SFML, 120 mined fix commits, strict file@10 | file@10 | not compared | 50 hits | +10 / −1 issues vs the round-2 build |

The Loc-Bench numbers are optimistic: every pass was tuned on Loc-Bench. The fresh set is the number to quote.

**What this does not mean:** it is not a comparison with embedding retrievers. That measurement is still in progress, and none is claimed here.

- Query cleanup strips an HTML comment only when `-->` closes it and it sits outside inline backticks; an unclosed `<!--` in prose no longer drops the rest of the task.
- `file:line` anchor scanning is linear on colon-dense tasks (a 120 KB log-like task: 4.2 s to 0.3 s).
- When class rows or row signal reorder the top rows, rows tied with the last reordered row stay below it, so a moved class row lands just below the top 10 and file order is unchanged.
- Row signal and class rows never move a class the task names (a backticked `Truncator` that is the only symbol of that name, or a written `Type.method`) out of its top-10 slot.
