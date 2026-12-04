### Fixed — Count Clojure control forms in complexity metrics

Clojure functions now count supported control forms and simple `cond`, `condp`, and scalar `case` arms in cyclomatic complexity, nesting, and cognitive complexity. Quoted data and locally shadowed call heads remain excluded. Fixes issue #874.

`cond :else`, `condp :>>`, trailing defaults, and composite `case` labels remain documented known gaps for arm counting; container nesting is retained.

(#997, thanks @HelloItsJustin)
