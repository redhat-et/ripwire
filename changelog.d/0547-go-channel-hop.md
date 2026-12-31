### Added — a Go send on a struct's channel field reaches the function that receives from it (#547, thanks @thebrownhuman)

`Submit` sends on `p.jobs`, `worker` ranges over `p.jobs` and calls `process`: nothing joined the two halves, so
`--path=Submit,process` had no answer and `--impact=process` never named `Submit`. A send `x.f <- v` is now paired with every
receive on the same field of the same struct (`<-x.f`, a `select` case, `for v := range x.f`). It is a hedged hop, kind `channel`:
`--impact` lists it (`<rh via="channel" d="1" cands=K>`) and counts it in `reaches_hedged=`, for the receiving function and for
what that one calls itself (`process`, `calls="worker"`), `--path` crosses it in a `<bridge proven="0">`; `reaches=`,
`reachable=` and the call graph do not move. Both `x` have to be variables declared with the
struct in the source (a method receiver, a parameter, `var x T`, `x := T{}`, `x := &T{}`); a namesake field of another struct
never joins. Not followed: a channel that is passed on, returned, copied to a local or reached through an embedding struct, and
a struct of another package. Gate: `test/channelhopcheck.sh`.
