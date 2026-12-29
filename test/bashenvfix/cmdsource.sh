#!/bin/bash
# #1163 review, finding 3, the `command` spelling: `command source FILE` runs the builtin past any user function, the
# same shape as builtinsrc.sh. Fix C records the source site at the wrapped word; srclib.sh calls `f`, so the write can
# land before the read. `command -v source` (lookupsrc.sh) is a LOOKUP and must never become a site.
f() { CR_COMMAND_SOURCE=1; }
command source ./srclib.sh
echo "$CR_COMMAND_SOURCE"
