### Fixed — a quoted message in a `--for` task lifts the function that raises it again

When a `--for` task quotes an error message ("connection could not initialize the worker pool"), the function holding that string is lifted toward the top of the answer. A dedup step added in this cycle moved each kept message onto itself, which leaves the string empty, so the lift never fired. Each kept message now keeps its text. Three smaller fixes come from the same review:

- A ``` ``double-backtick`` ``` code span is closed only by a matching two-backtick run, so a lone backtick inside it no longer ends the span. Before the fix, a `<!-- … -->` quoted after that backtick was stripped as a template comment.
- A task with many unclosed `<!--` openers no longer rescans its tail once per opener.
- A colon-dense task (`x:1x:1…`) no longer rescans the growing path prefix once per colon when it looks for `path:line` marks.

Gates: `test/literalliftcheck.sh` (new), `test/querytemplatecheck.sh` (C2).
