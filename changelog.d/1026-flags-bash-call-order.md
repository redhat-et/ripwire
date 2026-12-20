### Fixed — `--flags` no longer reports a Bash env read inside a function that only runs after the variable is set (#1015, #1026, thanks @jflowers)

A read inside a top-level Bash function is no longer an env read (`kind="env"`) when every call of that function in
the file comes after one top-level write of the variable that is still in effect across all of those calls. Calls
through other functions count when those callers are themselves only called that way; the rule follows only a
function it can prove. The read is kept when the write ends first (`unset X`, or an empty `X=`), when a call runs in a
child shell (`<( … )`, `>( … )`), when the function body is not a `{ … }` block, and when a command word the scan
cannot name (`"$1"`, `$cmd`, `eval`, a function that runs `"$@"`) could call it earlier. Gate: test/bashenvcheck.sh.
