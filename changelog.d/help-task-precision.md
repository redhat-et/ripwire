### Fixed — `--help-task` no longer builds a command from a pronoun, a refused intent or half of a scoped name

`does anything downstream depend …` no longer recommends `--edit-check='anything'`, `do not show me the callers of X - I just
want its body` recommends `--expand=X` instead of `--callers=X`, and `Who calls (*Server).ServeHTTP?` reads the selector whole
(`--callers='Server.ServeHTTP'` when both halves are indexed, an abstention otherwise) instead of recommending `--callers='Server'`.
