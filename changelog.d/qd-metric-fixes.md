### Fixed — seven places where a complexity number or a `--quality-delta` row said something the code did not do

- **A braceless nested `if` now nests.** `if (a) if (b) if (c) x;` was read as an else-if chain: ccx 3 and nest 1, where the braced form (and SonarSource) gives ccx 6 and nest 3. Only an `if` that is its parent's `alternative` is an else-if now; one that is the parent's body nests, in C, C++, Objective-C, CUDA, Java, JavaScript, TypeScript, C#, PHP and Dart. Bash had the same miss for an `if` inside a `then` body (12 functions in this repo gain 1 ccx, 11 gain 1 nest). Kotlin already scored it right. ccx, nest and deep= rise on functions written this way.
- **`default:` is no cyclomatic decision.** McCabe counts decisions, and a switch with N cases and a default has N of them. C/C++/Objective-C/CUDA `default:` and a C# default section counted one; cx (and ev, which stays within cx) now drops by one per switch with a default. The code comment always said it did not count.
- **placeholder rows tell the truth about origin.** A TODO added to a function that already existed carried `origin="new-symbol"`. It now carries no origin and is `sev="minor"`; a placeholder row still never gates, and one in a new function keeps `origin="new-symbol"`.
- **One clone, one row.** A `new-clone-of-reused-helper` row always co-fired a `duplication` row on the same group. The reuse row is kept and carries the group's `tokens=`; the duplication row is not printed beside it.
- **One line, one row.** `cmp … && ok … || no …` was both a zero-evidence and a borrowed-verdict row. A borrowed-verdict chain on a line that a zero-evidence or vacuous-assert row names is that row only.
- **Disclosed:** the unhandled-arm legend says a chain of range tests (`score >= 90 … elif score >= 80`) is not checked. `--help` and docs/COMMANDS.md say the complexity kind's ccx is SonarSource-style cognitive complexity and that cyclomatic cx is not a quality-delta kind.

Gate: `test/qdmetricfixcheck.sh`.
