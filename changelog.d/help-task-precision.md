### Fixed — `--help-task` no longer builds a command from a pronoun, a refused intent or half of a scoped name

`does anything downstream depend …` no longer recommends `--edit-check='anything'`, `do not show me the callers of X - I just
want its body` recommends `--expand=X` instead of `--callers=X`, and `Who calls (*Server).ServeHTTP?` recommends
`--callers='Server.ServeHTTP'` only when `Server` and `ServeHTTP` resolve as an owner-member pair (an abstention otherwise) instead
of `--callers='Server'`.
