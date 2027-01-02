#!/usr/bin/env bash
# #1016: a read that a pass-through write reaches says so. after= that write's line, or= the other names its default
# reads, or_literal="1" when that default is never empty. Append only: bashenvcheck checks exact lines.
PT_NESTED="${PT_NESTED:-${PT_NESTED_ALT:-}}"
: "${PT_NESTED:?must be set}"
PT_LIT="${PT_LIT:-main}"
: "${PT_LIT:?}"
echo "$PT_LIT"
PT_EMPTY="${PT_EMPTY:-}"
: "${PT_EMPTY:?}"
echo "${PT_EMPTY:-later}"
PT_REAL="${PT_REAL:-$PT_REAL_ALT}"
PT_REAL=fixed
: "${PT_REAL:?}"
PT_TWO="${PT_TWO:-$PT_TWO_B}"
PT_TWO="${PT_TWO:-${PT_TWO_C:-x}}"
: "${PT_TWO:?}"
PT_UNSET="${PT_UNSET-main}"
: "${PT_UNSET:?}"
( PT_SUBSH="${PT_SUBSH:-$PT_SUBSH_ALT}" )
: "${PT_SUBSH:?}"
pt_fn() { local PT_LOC="${PT_LOC:-$PT_LOC_ALT}"; : "${PT_LOC:?}"; }
: "${PT_LOC:?}"
: "${PT_BEFORE:?}"
PT_BEFORE="${PT_BEFORE:-}"
: "${PT_ASG:=$PT_ASG_ALT}"
: "${PT_ASG:?}"
PT_CMD="${PT_CMD:-$(hostname)}"
: "${PT_CMD:?}"
PT_QUOTED="${PT_QUOTED:-"$PT_QUOTED_ALT"}"
: "${PT_QUOTED:?}"
PT_SELF="${PT_SELF:-$PT_SELF}"
: "${PT_SELF:?}"
PT_ARG="${PT_ARG:-$1}"
: "${PT_ARG:?}"
PT_SAME="${PT_SAME:-a}"; : "${PT_SAME:?}"
PT_SUFFIX="${PT_SUFFIX:-}/sub"
: "${PT_SUFFIX:?}"
PT_ELEM[1]="${PT_ELEM[1]:-}"
: "${PT_ELEM:?}"
PT_ESC="${PT_ESC:-\$}"
: "${PT_ESC:?}"
# #1098 review (joyful, CodeRabbit): or_literal="1" only where the default SUPPLIES the value and is fully read.
PT_INNER="${PT_INNER:+${PT_INNER:-fallback}}"
: "${PT_INNER:?}"
PT_OPEN="${PT_OPEN:-\
}"
: "${PT_OPEN:?}"
PT_GONE="${PT_GONE:-x}"; unset PT_GONE; : "${PT_GONE:?}"
pt_body() { PT_BODY="${PT_BODY:-x}"; }; : "${PT_BODY:?}"
PT_TRANS="$( pick "${PT_TRANS:-g++}" )"
: "${PT_TRANS:?}"
# #1098 review (pt-act): or_literal="1" only for a write that runs whenever the read does; a function's reaches a top-level read
if [ -n "${1:-}" ]; then PT_IFW="${PT_IFW:-lit}"; fi
: "${PT_IFW:?}"
[ -n "${1:-}" ] && PT_ANDW="${PT_ANDW:-lit}"
: "${PT_ANDW:?}"
pt_fnw() { PT_FN="${PT_FN:-lit}"; }
pt_fnw
: "${PT_FN:?}"
pt_fng() { declare -g PT_FNG="${PT_FNG:-lit}"; }
pt_fng
: "${PT_FNG:?}"
pt_fnc() { PT_FNC="${PT_FNC:-lit}"; }
if [ -n "${1:-}" ]; then pt_fnc; fi
: "${PT_FNC:?}"
pt_fnr() { [ -n "${1:-}" ] || return 0; PT_FNR="${PT_FNR:-lit}"; }
pt_fnr
: "${PT_FNR:?}"
pt_fnp() { PT_FNP="${PT_FNP:-lit}"; }
pt_fnp | cat
: "${PT_FNP:?}"
pt_fni() { if [ -n "${1:-}" ]; then PT_FNI="${PT_FNI:-lit}"; fi; }
pt_fni
: "${PT_FNI:?}"
