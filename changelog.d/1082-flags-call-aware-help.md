### Documented — the `--flags` help entry states both halves of the call rule (#1082)

The `--flags` entry described only the #1015 half: "every call of that function follows one top-level write
still in effect". That sentence read as "hidden" for a function with no call at all, which is exactly the
case #1082 fixes, so the entry now also says that a write inside a function body hides a later top-level read
only when that function can have run first (its earliest entry over its own calls and their callers), and
which shapes keep today's silence: a name the scan cannot follow plainly, and an `eval` or unreadable `source`
that may run earlier.
`docs/COMMANDS.md` is regenerated from that help, so the reference and `./build/ripwire --help=--flags` agree
again. Gate: `test/docscommandscheck.sh` (regeneration parity).
