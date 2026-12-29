#!/bin/bash
# The file the `source` / `.` / `builtin source` / `command source` words above run: it calls both functions, which is
# what makes a source site the position at which either one can run. Read on its own it defines nothing (both names
# are inert calls), so it contributes no gate.
f
g
