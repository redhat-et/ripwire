### Fixed — a where-defined question about a namespace that does not exist is no longer graded exact

`--for='Where is `nope::tinyAnswer` defined?'` on a tree that defines only `real::tinyAnswer` printed `grade="exact"` on the full page. The grade counted every definition of the bare name `tinyAnswer`. The full page's definitions grade (`src/answergrade.h` `gradeNameExactDefs`) now binds a qualified subject as the resolver does, as the tiny page's grade already did. A qualifier that binds nothing gets no grade, on any page. Gate: `test/answergradecheck.sh` (G5n).
