### Changed — flags with no `<dir>` run on the current directory

`ripwire --defs=X` now answers exactly as `ripwire . --defs=X` does, where it used to refuse with "no <dir> given". Bare `ripwire` with no argument still prints the short usage; an explicit `<dir>`, several roots or a git URL behave as before; a home or system directory is still refused as an implicit root; and `--listen` still needs its root on the command line.
