### Added — Lua essential complexity in `--metrics` (#972)

Lua now measures `ev`, treating `repeat … until` as a loop and `do … end` as a plain scope block.
Values above 1 carry `ev_floor="1"` and jump reasons; standalone Lua `goto` labels remain an unresolved floor.
