### Changed — Shorter `--callers` legends (#1064)

The compact legend saves 68 bytes when it explains both `set="exact"` and the caller's end line `e=`. It still names the calls the index cannot see and explains what a missing end line means. For repeated lookups, `--help=legend` and the error for `--legend=none` now point to `--legend=dict`, which replaces shared definitions with a dictionary lookup. `--legend=full` is unchanged.
