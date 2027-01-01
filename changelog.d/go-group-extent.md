### Fixed — a constant, struct or interface in a Go `const ( … )` or `type ( … )` group spans its own lines (#1141, thanks @thebrownhuman)

Each one used to span the whole group. `--at` on a line of the first struct named the last type of the group, and every name stored the words of all the others, so cache size and memory grew with the square of the group: one file with 4,000 grouped constants (75 KB) took a 128 MB cache and 647 MB of memory. A declaration without parentheses keeps its span. Gate: `test/gogroupextentcheck.sh`.
