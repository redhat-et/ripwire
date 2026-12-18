#!/usr/bin/env bash
# walkdumps.sh — the queries walkbench times: the binary's own stage-2 feature dumps (RIPWIRE_STAGE2_FEATURES, schema v2) for three fixed
# tasks of 200+ characters (stage 2 runs only on those) over twelve repositories of the timing corpora (none of them a held-out set).
#   walkdumps.sh BINARY REPOS_DIR OUTDIR      -> OUTDIR/<repo>_<k>.tsv, 36 files
# Each run indexes from scratch (--no-cache) and never writes a shared cache. Only the feature rows matter: walk time depends on the rows'
# count and values, not on what the answer was.
set -u
BIN="$1"; REPOS="$2"; OUT="$3"
mkdir -p "$OUT"
T1="When the request handler parses the incoming body and the content type header is missing or malformed, the error is swallowed and the response is sent with a default status. The parser should raise a clear error, the middleware should propagate it, and the router should return a 400 with the message instead of silently continuing with an empty body and default headers."
T2="Configuration loading ignores environment overrides when the config file is present: values from the file always win, even though the documentation says environment variables take precedence. Please make the loader merge the environment after reading the file and add a test that sets a variable and checks the effective value."
T3="A memory leak appears when connections are closed by the remote peer during a pending write: the buffer allocated for the write is never released and the connection object stays in the pool. Over long runs memory grows until the process is killed. The close path should free pending buffers and remove the connection."
for repo in koa fastify starlette gson tmux axum sinatra Newtonsoft.Json libzmq hono flake8 jq; do
    for k in 1 2 3; do
        eval "task=\$T$k"
        env -i HOME="$HOME" PATH="$PATH" RIPWIRE_STAGE2_FEATURES="$OUT/${repo}_$k.tsv" "$BIN" "$REPOS/$repo" --for="$task" --no-cache >/dev/null 2>&1
    done
done
ls "$OUT"/*.tsv | wc -l
