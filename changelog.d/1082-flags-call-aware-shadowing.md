### Fixed — `--flags` stops hiding an env read a function body only might have written (#1082)

A write made inside a Bash function body shadowed a later top-level read whenever the lexical pass saw the
write first, whatever the call order. An uncalled function, one called only after the read, or one reachable
only through an uncalled caller still hid the read, and the read left the answer. The rule now compares the
read with the earliest position the writing function can be entered — its own call sites, followed through
their callers, min over the file — so a function that never ran cannot shadow anything. A function the scan
cannot follow plainly (a redefinition, a nested or non-plain name) keeps today's behavior, and so does a call
it cannot place that may run earlier (an `eval`, an unreadable `source`): "not called" is not provable there.
An `eval` inside a function that itself never runs is the same rule from the other side — the eval cannot have
run either, so the read still reports. `--flags` only ever
gains reads: against this repository's tip the diff is +17 gates (nine call-aware positives, seven non-brace
positives, one uncalled-function negative), with no row removed and none changed.
Gate: `test/bashenvcheck.sh` §18 over the new `test/bashenvfix/callaware.sh`.

Two false-positive classes are accepted and pinned, not fixed. A file that is both `source`d and run
standalone reads as if the sourced copy ran in place, because the scan has no per-file entry point. A read in
one arm of a loop whose write sits in another arm reports when the read's arm comes first — positions, not
control flow, the same limit #1015 has. Child-shell calls (`( f )`, `f &`, `f | cat`, `$( f )`), a `trap`-only
call, and a redefinition stay pinned absences until a later lane follows them.
