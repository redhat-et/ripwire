#!/bin/bash
# #1015 review: a function whose body is not a { … } group (if/fi, ( … ), while, …) is a body the scanner does not
# track, so a write inside it could pass for a top-level write. Any such body turns the call-order rule off for the
# whole file: every read below stays.
co_needs() { : "${CO_BODY:?}"; }
co_set() if true; then CO_BODY=1; fi
co_needs
co_sub() ( CO_SUB=1 )
co_after() { : "${CO_SUB:?}"; }
co_top() { : "${CO_TOP:?}"; }
CO_TOP=1
co_top
