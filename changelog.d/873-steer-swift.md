### Added — Swift steering locals in the tangle score (#873, thanks @Tanay1677)

A Swift function can now report `steer=` for a scalar `var` rewritten and tested ten or more statements later. For example, a flag set in a loop and checked twelve statements later counts once. A flag checked immediately, a counter used only as an array index or bound, and a local whose block has ended do not count. The walk recognizes built-in scalar annotations and literal initializers. It does not infer types from function calls. The regression cases live in `test/steerswiftcheck.sh`.
