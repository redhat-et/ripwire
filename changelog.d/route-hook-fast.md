### Fixed — the Claude Code prompt route hook answers in about 1-2 s, cold or warm, instead of timing out

The prompt route hook has an 8 s limit. It ran out in 20 of 48 sessions of one measured agent study and 72 of 74 of another, because it took 4-11 s cold and 3-7 s warm. About half of that was the shell script around the classifier, which ran about 40 external commands, and the rest was the binary. Three changes:

- The hook now runs a few commands where it ran about 40, and its deadline is 1,500 ms. The text it injects is byte-identical.
- On macOS, when the `git` on PATH is `/usr/bin/git` (the Xcode shim, 0.3-0.7 s a call), ripwire runs the developer directory's git directly.
- `--help-task` saves the warm snapshot. A root with no parse cache abstains at once (`cause=cold`) while its index builds in the background.

On 17 repositories (3 cold runs, 1 snapshot miss and 5 warm runs each), the p95 went from 3.4-10.7 s to 0.8-1.8 s cold, and from 3.2-7.3 s to 0.7-2.2 s warm. Gate: `test/helptaskdeadlinecheck.sh`.
