### Fixed — a doc-heavy crawl no longer pays quadratic time in markdown headings and anchors

Two super-linear sites in the markdown section tier are gone, and markdown is in ripwire's default index, so
this is an ordinary crawl getting cheaper, not a verb. The primary evidence is a count, not a clock:
`RIPWIRE_STATS=1` now prints one `[mem] md_docs stem= headings= anchors= slug_builds= scope_steps=` line per
markdown file on stderr (nothing when the variable is unset), and both counts are exact and load-independent.

- Intra-page `[text](#slug)` anchors were resolved by rebuilding every heading's GitHub slug — a fresh
  `std::string` allocation each time — once per (anchor, heading) pair. A generated 3,000-heading API
  reference with a 1,000-link table of contents built **501,500 slugs to answer 1,000 anchors**, and the count
  grew 15.9x for every 4x of input. It now builds 3,001, one per heading, and 4x the input costs 4x the count.
- A heading's parent was found by walking backward until a shallower heading turned up, which on a flat run of
  N same-level siblings costs N^2/2 compares. A changelog of 10,000 `###` entries under one `#` made
  **50,005,000 of them**; a level stack — the shape the HTML unit pass already used — makes 20,000.

The share of a run those sites held, measured as user CPU (median of 7, round-robin) with the noise floor
measured rather than assumed — the same pre-fix binary run as two independent arms agreed to 0.0 and 0.3 ms at
the median — at load average 10.2 on 18 cores: 10.7 ms of 43.2 ms (24.8%) for the anchor pass on the reference
above, and 17.3 ms of 74.9 ms (23.1%) for the parent search on the 10,000-entry changelog, rising to 74.1 ms
of 181.8 ms (40.8%) at 20,000 entries, which is the quadratic term showing itself.

Answers are unchanged, not merely similar: 17 artefacts / 458,037 bytes over this repo's own docs, 246 `.md`
files from three external repositories and five fixtures are byte-identical to the previous binary across the
default map, `--order=stable`, `--skipped`, `--recall`, `--for` and `--html`. In particular the collision rule
is the same rule: when two headings slugify alike, an anchor still binds whichever comes FIRST in the file.

This does NOT mean a doc-heavy crawl is a quarter faster in general. Each figure is the cost of ONE construct
on an input built to carry a lot of it; a document with few headings or no intra-page links never paid either
price, and neither site was ever the whole of a run.
