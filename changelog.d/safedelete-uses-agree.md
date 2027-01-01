### Fixed — `--safe-delete` counts the reads `--uses` lists

`--safe-delete` read the lean index, which records no read sites, so a function passed as `(void*)handler` or
`cudaLaunchKernel( (void*)kernel, … )`, or named in `(void)f;`, was a read on `--uses` and `uses="0"
risk="none-found"` on `--safe-delete`. It now reads the same index as `--uses` and counts the sites `--uses` counts,
including those written through a type alias or a function-like macro, except a definition's own row (its
initialising write, or a class's name on its own `class` line), which is not a use. So its `uses=` equals `--uses`'
`count=` less those rows (an interface or abstract method also counts its implementors' bodies, `impls=`), and a
definition named nowhere else never reads `risk="uses-exist"`. `--doctor`'s `rich_verbs=` lists `safe-delete`.
