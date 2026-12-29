### Fixed — `skills/install.sh --opencode` works with opencode 2.x: the legend-seen plugin loads, and the skills are installed

Two gaps, found by running opencode 2.0.29 against the shipped recipe (2026-12-28):

- **The legend-seen plugin did not load on opencode 2.x.** opencode 2.x refuses a plugin module without a default
  export carrying an `id` and a `setup` function ("Plugin must export a default definition with an id and an effect or
  setup function", logged as a warning only). Its hooks also changed: they are registered through
  `api.tool.hook("execute.before" | "execute.after", …)` instead of `tool.execute.before/after`, and the shell tool is
  named `shell` instead of `bash`. So `--opencode` installed a plugin that never ran. opencode 2.x refuses a function
  default, and opencode 1.x calls every exported function, so no single value serves both. The plugin therefore picks
  its default once, at load, from the host's own `--version`, which costs about 0.13 s. On an opencode 2.x host it
  exports the `{ id, setup }` object. On anything else, including opencode 1.x and any host the check does not
  recognize, it exports the 1.x factory. `RIPWIRE_OPENCODE_API=1|2` pins the choice. Either tool name is accepted, and
  the loader the installer writes re-exports only that default, so opencode 1.x does not register the plugin twice.
- **`--opencode` installed no skills,** although opencode 2.x has a native `skill` tool that reads
  `${XDG_CONFIG_HOME:-~/.config}/opencode/skills`. It now links the ripwire skills there. It uses the same
  link-verify-copy and manifest rules as every other target: a skill a symlink cannot hold is copied and marked, and a
  `ripwire-*` directory of the user's own is kept. The legend-seen plugin is still installed by default.
  `--opencode --no-hook-legend-seen` now installs the skills alone (it used to refuse with status 2), and
  `--opencode --hook-legend-seen` still installs the plugin alone. The INSTALL.md uninstall block now also clears
  that skill root.

Verified end to end with opencode 2.0.29 in a sandboxed `HOME`/`XDG_CONFIG_HOME`: the plugin loads, the second
ripwire call in a session carries `--legend-seen=<session file>`, and opencode's skill tool lists the ripwire skills.
Gates: `test/legendseenportcheck.sh` (B), (C), (H): both plugin APIs through the loader. `test/skillinstallcheck.sh`
(2c), (J), (U): the opencode skill root, relative `XDG_CONFIG_HOME`, uninstall. The 2.x arms are red on the tree
before. opencode itself does not run in CI: the 2.x arms drive the plugin through the `setup(api)` shape that
opencode 2.0.29's own adapter passes in.
