# source this: the inputs-from-misses study's paths, all derived from LEARNED_FN073 (the fn073 work root) and LEARNED_TUNE_ROWS
: "${LEARNED_FN073:?set LEARNED_FN073 to the fn073 work root}"
export LEARNED_MULTILANG=$LEARNED_FN073/multilang LEARNED_MULTILANG_R2=$LEARNED_FN073/multilang_r2 LEARNED_MULTILANG_PY=$LEARNED_FN073/multilang_py
export IFM_REDUMP=$LEARNED_FN073/pooled/ltr/redump/out      # the combined re-dump (read only)
export IFM_WORK=$LEARNED_FN073/inputs_misses                # this study's own work root
