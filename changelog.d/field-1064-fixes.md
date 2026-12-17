### Fixed — four paper cuts from the py2apk field reports (#1064, thanks @muayyad-alsadi)

- `--quality-delta=BASE..` (no right side) now compares the WORKING TREE, uncommitted edits included, against BASE, so a multi-commit branch is checked before its next commit instead of commit, check, amend. The root says `baseline="worktree-range"` and `worktree_base=` (the full sha of BASE) and keeps `at=`; `A..B` stays commit-to-commit, `..B` stays `HEAD..B`, and `--dmm=BASE..` reads the same way. `--scope=diff` is refused beside it.
- `naming-confusable` no longer pairs two Python protocol dunders (`__init__` ~ `__exit__`): the language fixes both names. Any other pair, a real confusable pair beside them included, is unchanged.
- The `--page-bytes` refusal beside `--expand`, `--lint`, `--grep`, `--clones` and `--batch` names the value given and says only `--page-bytes=0` (the whole answer) is accepted there, with the verb's own way to page or size it. It used to read as if the verb were missing.
- A literal `--grep` whose pattern reads as regex syntax (`pattern_meta=`) and matches nothing now says `hint="0 hits as a literal; did you mean --regex?"` and no longer carries `stop=` (it told the caller a further search finds nothing more). The MCP `grep` tool carries the same `hint`. A pattern with hits, or a plain literal, is unchanged; a zero-hit regex-shaped answer grows by 35 bytes under the compact legend.

Versions: the session legend dictionary gains `hint=` (grep) and `worktree_base=` (quality-delta).
