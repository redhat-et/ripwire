### Fixed — Go: no proven call through an embedded type a namesake shares

A Go struct that embeds a type (`fwksched.Scorer`, or a same-package `Helper`) promotes that type's methods. ripwire read the
embedded type by its bare name, so when another package also declared a type of that name, a call through the embedding struct
was an edge to the other package's method: proven when one namesake existed, split across them when several did. On
llm-d-inference-scheduler, `WeightedScorer` embeds the interface `fwksched.Scorer`, and `ws.Score()` was split across four
unrelated plugin structs named `Scorer`. An embedded type now promotes only the
methods of the one type the embed names: the qualified spelling's package, or the embedding struct's own package. This holds
at every embedding depth: a struct that embeds `a.Mid`, which embeds `a.Base`, no longer reaches another package's `b.Base`.
A call it does not answer goes to the other tiers (split or name-only, never proven).
