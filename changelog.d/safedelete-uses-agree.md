### Fixed — `--safe-delete` counts the reads `--uses` lists

`--safe-delete` read the lean index, which records no read sites, so a function passed as `(void*)handler` or
`cudaLaunchKernel( (void*)kernel, … )`, or named in `(void)f;`, was a read on `--uses` and `uses="0"
risk="none-found"` on `--safe-delete`. It now reads the same index as `--uses`, its `uses=` equals `--uses`'
`count=`, and `--doctor`'s `rich_verbs=` lists `safe-delete`.
