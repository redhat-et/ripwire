#!/bin/bash
# #1163 sign-off (joyful) / #1082: the same wrapped eval as wrapeval-builtin.sh through the `command` wrapper. ONE
# spelling per file: a sibling site in this file would lower this function's entry to that site's position, so this arm
# would stay silent with the `command` wrapper's recording disabled (#1218 review, the exact probe: CR_WE_COMMAND
# absent while command-wrapper recording was off). The argument is split-quoted so the target name never appears as one
# word — the eval site is the only way in.
foo_we_command() { CR_WE_COMMAND=1; }
command eval 'foo_we_com''mand'
: "${CR_WE_COMMAND:?}"
