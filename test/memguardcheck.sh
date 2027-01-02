#!/usr/bin/env bash
# memguardcheck.sh — #350 layers 1 + 3: a root nobody chose is refused, and memory is bounded on every root.
#
# The incident: an MCP server started in a home directory that is not a git repository crawled it for 7 hours
# and reached a 67 GB footprint. Two layers are pinned here (layer 2, the non-git crawl budget, is separate):
#
#   (A) layer 1 — an IMPLICIT root that is $HOME itself (git repo or not), "/" or a system directory is refused
#       with one honest line, on the CLI (no positional root, cwd there) and on the MCP server (launch cwd, no
#       path= in the request); the server stays up. An EXPLICIT path is honoured, the home directory included.
#   (B) layer 3 — the memory guard. A tiny --max-memory stops the crawl or the parse and the map answers from
#       what was built, DISCLOSED in its header (memory_stop=), well-formed and deterministic; a limit no partial
#       answer fits under is a clean exit 5 naming the limit and the override; a verb that cannot carry the
#       disclosure refuses rather than answering from a partial index.
#   (C) a default run is byte-identical to the same run with the guard's limit made huge (flag and env).
#   (D) bad --max-memory / RIPWIRE_MAX_MEMORY values are refused with a message.
#   (S) the readable size spelling (the narrowed line's default) on both sides of 1024 MiB: test/sizespelling_unit.cpp.
#
# Real footprints are machine-dependent, so the partial arms inject the trip instead: RIPWIRE_TEST_MEMGUARD=
# crawl:N makes the crawl's Nth guarded entry read as over its line, parse:N the Nth parsed file, request:N the
# Nth MCP tool call's pre-check; the 5 s time gate is off under it. The stop, the partial answer and the
# disclosure are the real code paths; only the footprint reading is replaced. Nothing here crawls a real home
# directory or a system tree: every home is a fake one under a temp dir, and the system-directory arms only
# ever reach the refusal (a regression that crawled instead would still be a tiny /dev walk).
#
#   bash test/memguardcheck.sh [path/to/ripwire]

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
. "$ROOT/test/lib/clean-env.sh"   # no inherited agent homes or GIT_* repository selection (the gate builds a repo)
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
TMP="$( cd "$TMP" && pwd -P )"
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" memguardcheck   # a binary that cannot run fails every arm: stop before them
echo "memguardcheck: BIN=$BIN"

# ── fixtures ────────────────────────────────────────────────────────────────────────────────────────────────
# FX: 72 C files in 4 directories, each function calling the previous one (a real call graph to rank).
FX="$TMP/fx"
for d in a b c d; do
    mkdir -p "$FX/$d"
    for i in $( seq -w 0 17 ); do
        printf 'int %s%s( int x );\nint %s_%s( int x ) { return x > 0 ? %s_%s( x - 1 ) : 0; }\n' \
            "p" "$i" "$d" "$i" "$d" "$i" >"$FX/$d/f$i.c"
    done
done

HOMEDIR="$TMP/home"; mkdir -p "$HOMEDIR/proj"
printf 'int hp( void ) { return 1; }\nint hq( void ) { return hp(); }\n' >"$HOMEDIR/proj/p.c"
printf 'int dot( void ) { return 0; }\n' >"$HOMEDIR/dot.c"
GITHOME="$TMP/githome"; mkdir -p "$GITHOME/proj"
cp "$HOMEDIR/proj/p.c" "$GITHOME/proj/p.c"
git -C "$GITHOME" init -q 2>/dev/null

mcp_call(){   # $1 = cwd, $2.. = extra argv; stdin = request lines (after initialize)
    local cwd="$1"; shift
    # S7 fence: a regression that let a server crawl "/" or a system tree stops at 2,000 entries and 120 s, never the disk
    { printf '%s\n' '{"jsonrpc":"2.0","id":1,"method":"initialize"}'; cat; } \
        | ( cd "$cwd" && RIPWIRE_TEST_MEMGUARD="${RIPWIRE_TEST_MEMGUARD:-crawl:2000}" perl -e 'alarm shift; exec @ARGV' 120 "$BIN" --mcp "$@" 2>/dev/null )
}
mcp_field(){  # $1 = response file, $2 = id, $3 = error|text|<envelope key>
    python3 - "$1" "$2" "$3" <<'PY'
import json, sys
path, want_id, what = sys.argv[1], int( sys.argv[2] ), sys.argv[3]
for line in open( path, encoding="utf-8", errors="replace" ):
    line = line.strip()
    if not line.startswith( "{" ):
        continue
    try:
        r = json.loads( line )
    except ValueError:
        continue
    if r.get( "id" ) != want_id:
        continue
    res = r.get( "result", {} )
    if what == "error":
        e = r.get( "error" )
        if e:
            print( e.get( "message", "" ) ); break
        if res.get( "isError" ):
            print( "".join( c.get( "text", "" ) for c in res.get( "content", [] ) ) ); break
        print( "" ); break
    if what == "text":
        print( "".join( c.get( "text", "" ) for c in res.get( "content", [] ) ) ); break
    print( res.get( what, "" ) ); break
PY
}

echo "=== (A) layer 1: an implicit home/system root is refused; an explicit one is honoured ==="

# (A1) CLI, no positional root, cwd = $HOME (not a git repo): one honest line, exit 1
( cd "$HOMEDIR" && HOME="$HOMEDIR" "$BIN" --grep=dot >"$TMP/a1.out" 2>"$TMP/a1.err" ); rc=$?
if [ "$rc" = 1 ] && grep -q "no project root: $HOMEDIR is a home/system directory; pass a project path" "$TMP/a1.err" && [ ! -s "$TMP/a1.out" ]; then
    ok "(A1) CLI with no root in \$HOME refuses with the no-project-root line (exit 1, empty stdout)"
else
    no "(A1) rc=$rc stderr: $( head -c 300 "$TMP/a1.err" )"
fi

# (A2) the same when $HOME is itself a git repository (a dotfiles repo is still nobody's project root)
( cd "$GITHOME" && HOME="$GITHOME" "$BIN" --grep=hp >"$TMP/a2.out" 2>"$TMP/a2.err" ); rc=$?
if [ "$rc" = 1 ] && grep -q "no project root: $GITHOME is a home/system directory" "$TMP/a2.err"; then
    ok "(A2) a git-repo \$HOME is refused as an implicit root too"
else
    no "(A2) rc=$rc stderr: $( head -c 300 "$TMP/a2.err" )"
fi

# (A3) CLI, no root, cwd = a directory that is neither home nor system: flags with no <dir> run on that directory
# (S5 DIR-DEFAULT, owner 2026-11-30; test/dirdefaultcheck.sh owns the equality with `.`), and bare `ripwire` there
# keeps the plain usage refusal. Both halves are the contrast to (A1): the guard is what refuses $HOME, not a
# missing positional.
( cd "$HOMEDIR/proj" && HOME="$HOMEDIR" "$BIN" --grep=hp --no-cache >"$TMP/a3.out" 2>"$TMP/a3.err" ); rc=$?
( cd "$HOMEDIR/proj" && HOME="$HOMEDIR" "$BIN" </dev/null >/dev/null 2>"$TMP/a3b.err" ); rcb=$?
if [ "$rc" = 0 ] && grep -q 'p\.c' "$TMP/a3.out" && ! grep -q "no project root" "$TMP/a3.err" \
   && [ "$rcb" = 1 ] && grep -qF 'no <dir> given' "$TMP/a3b.err" && ! grep -q "no project root" "$TMP/a3b.err"; then
    ok "(A3) in an ordinary directory a flag with no root runs on it, and bare \`ripwire\` keeps the plain usage refusal"
else
    no "(A3) rc=$rc stderr: $( head -c 200 "$TMP/a3.err" ) | bare rc=$rcb stderr: $( head -c 120 "$TMP/a3b.err" )"
fi

# (A4) MCP launched in $HOME, request omits path: the tool answers "no project root", the server stays up
printf '%s\n' \
    '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"find_symbol","arguments":{"symbol":"hp"}}}' \
    "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"$HOMEDIR/proj\",\"symbol\":\"hp\"}}}" \
    | HOME="$HOMEDIR" mcp_call "$HOMEDIR" >"$TMP/a4.out"
e2="$( mcp_field "$TMP/a4.out" 2 error )"; t3="$( mcp_field "$TMP/a4.out" 3 text )"
case "$e2" in *"no project root: $HOMEDIR is a home/system directory; pass a project path"*) a4=ok;; *) a4=no;; esac
if [ "$a4" = ok ]; then
    ok "(A4) MCP in \$HOME: a path-less request answers no-project-root"
else
    no "(A4) id=2 answered: ${e2:0:300}"
fi
case "$t3" in *hp*) ok "(A4b) the server stayed up: the next request (explicit subfolder) answers";; *) no "(A4b) id=3: ${t3:0:200}";; esac

# (A5) MCP launched in a git-repo $HOME: refused the same way
printf '%s\n' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"grep","arguments":{"pattern":"hp"}}}' \
    | HOME="$GITHOME" mcp_call "$GITHOME" >"$TMP/a5.out"
case "$( mcp_field "$TMP/a5.out" 2 error )" in *"no project root: $GITHOME is a home/system directory"*) ok "(A5) MCP in a git-repo \$HOME refuses too";;
    *) no "(A5) id=2: $( mcp_field "$TMP/a5.out" 2 error | head -c 300 )";; esac

# (A6) MCP launched in "/" and in a system directory (/dev): refused, naming the directory
for sysdir in / /dev; do
    printf '%s\n' '{"jsonrpc":"2.0","id":2,"method":"tools/call","params":{"name":"find_symbol","arguments":{"symbol":"hp"}}}' \
        | HOME="$HOMEDIR" mcp_call "$sysdir" >"$TMP/a6.out"
    case "$( mcp_field "$TMP/a6.out" 2 error )" in
        *"missing required field: path"*"no project root: $sysdir is a home/system directory"*) ok "(A6) MCP launched in $sysdir refuses with no-project-root";;
        *) no "(A6) MCP in $sysdir: $( mcp_field "$TMP/a6.out" 2 error | head -c 300 )";; esac
done

# (A7) an EXPLICIT path is honoured: the home directory itself on the CLI and over MCP, and a subfolder
HOME="$HOMEDIR" "$BIN" "$HOMEDIR" --no-cache >"$TMP/a7.out" 2>/dev/null; rc=$?
if [ "$rc" = 0 ] && grep -q 'n="dot"' "$TMP/a7.out"; then
    ok "(A7) CLI: an explicit path to \$HOME is honoured (map, exit 0)"
else
    no "(A7) rc=$rc"
fi
( cd "$HOMEDIR" && HOME="$HOMEDIR" "$BIN" proj --no-cache >"$TMP/a7b.out" 2>/dev/null ); rc=$?
if [ "$rc" = 0 ] && grep -q 'n="hq"' "$TMP/a7b.out"; then
    ok "(A7b) CLI: an explicit subfolder from inside \$HOME works"
else
    no "(A7b) rc=$rc"
fi
# (A8) MCP: an agent's path= IS the #350 incident (grep path=$HOME) — refused like the implicit case, server stays up;
#      a git-repo $HOME, "/", a system tree and a `paths` workspace holding $HOME are refused too
printf '%s\n' \
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$HOMEDIR\",\"pattern\":\"dot\"}}}" \
    "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"$HOMEDIR/proj\",\"symbol\":\"hp\"}}}" \
    "{\"jsonrpc\":\"2.0\",\"id\":4,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"/\",\"symbol\":\"hp\"}}}" \
    "{\"jsonrpc\":\"2.0\",\"id\":5,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"/dev\",\"symbol\":\"hp\"}}}" \
    "{\"jsonrpc\":\"2.0\",\"id\":6,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"paths\":[\"$HOMEDIR\",\"$FX\"],\"symbol\":\"hp\"}}}" \
    | HOME="$HOMEDIR" mcp_call "$HOMEDIR/proj" >"$TMP/a8.out"
case "$( mcp_field "$TMP/a8.out" 2 error )" in *"no project root: $HOMEDIR is a home/system directory; pass a project path"*) ok "(A8) MCP: an explicit path=\$HOME is refused with no-project-root";;
    *) no "(A8) id=2: $( mcp_field "$TMP/a8.out" 2 error | head -c 200 ) text: $( mcp_field "$TMP/a8.out" 2 text | head -c 120 )";; esac
case "$( mcp_field "$TMP/a8.out" 3 text )" in *hp*) ok "(A8b) the server stayed up: an explicit subfolder answers next";; *) no "(A8b) id=3: $( head -c 300 "$TMP/a8.out" )";; esac
for id in 4 5; do
    case "$( mcp_field "$TMP/a8.out" "$id" error )" in *"no project root: /"*) ok "(A8c) MCP: an explicit system/root path= is refused (id=$id)";;
        *) no "(A8c) id=$id: $( mcp_field "$TMP/a8.out" "$id" error | head -c 200 )";; esac
done
case "$( mcp_field "$TMP/a8.out" 6 error )" in *"no project root: $HOMEDIR"*) ok "(A8d) MCP: a paths workspace holding \$HOME is refused";;
    *) no "(A8d) id=6: $( mcp_field "$TMP/a8.out" 6 error | head -c 200 )";; esac
printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$GITHOME\",\"pattern\":\"hp\"}}}" \
    | HOME="$GITHOME" mcp_call "$GITHOME/proj" >"$TMP/a8e.out"
case "$( mcp_field "$TMP/a8e.out" 2 error )" in *"no project root: $GITHOME"*) ok "(A8e) MCP: an explicit path= to a git-repo \$HOME is refused";;
    *) no "(A8e) id=2: $( mcp_field "$TMP/a8e.out" 2 error | head -c 200 )";; esac

# (A9) the ONE exception: the root the server was started on (`ripwire <root> --mcp`) is a human's choice — honoured,
#      whether the request names it or omits path=
printf '%s\n' \
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"$HOMEDIR\",\"symbol\":\"dot\"}}}" \
    '{"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"find_symbol","arguments":{"symbol":"dot"}}}' \
    | HOME="$HOMEDIR" mcp_call "$TMP" "$HOMEDIR" >"$TMP/a9.out"
case "$( mcp_field "$TMP/a9.out" 2 text )" in *dot*) ok "(A9) MCP started as 'ripwire \$HOME --mcp': path=\$HOME is honoured";; *) no "(A9) id=2: $( head -c 300 "$TMP/a9.out" )";; esac
case "$( mcp_field "$TMP/a9.out" 3 text )" in *dot*) ok "(A9b) …and a path-less request answers about that startup root";; *) no "(A9b) id=3: $( mcp_field "$TMP/a9.out" 3 error | head -c 200 )";; esac

# (A10) the background hooks that pass the session cwd to ripwire exit silently in $HOME (a git-repo $HOME included)
#       and in "/", without running ripwire; the control — a project directory — does run it (the arm can fail)
if command -v jq >/dev/null 2>&1; then
    SHIM="$TMP/shim"; mkdir -p "$SHIM"
    printf '#!/usr/bin/env bash\nprintf "%%s\\n" "$*" >>"%s/shim.calls"\nexec "%s" "$@"\n' "$TMP" "$BIN" >"$SHIM/ripwire"; chmod +x "$SHIM/ripwire"
    git -C "$HOMEDIR/proj" init -q 2>/dev/null
    mkdir -p "$TMP/hooktmp"   # the toolroute hook's per-session hint cap lives in $TMPDIR: keep it inside this run
    hookrun(){   # hookrun HOOK CWD HOMEVAL JSON-EXTRA → stdout in $TMP/hook.out, calls counted
        rm -f "$TMP/shim.calls"
        jq -n --arg cwd "$2" --arg p "where is the parser defined" "{cwd:\$cwd, prompt:\$p, session_id:\"s1\"} + $4" \
            | ( cd "$2" && HOME="$3" PATH="$SHIM:$PATH" RIPWIRE_DATA_HOME="$TMP/data" TMPDIR="$TMP/hooktmp" bash "$ROOT/hooks/$1" ) >"$TMP/hook.out" 2>/dev/null
        hookrc=$?
        hookcalls="$( grep -c . "$TMP/shim.calls" 2>/dev/null )"; hookcalls="${hookcalls:-0}"   # a bare `ripwire` (the rule probe) logs an empty line: not a crawl
    }
    for h in ripwire-claude-route.sh ripwire-codex-route.sh; do
        for case_ in "$GITHOME:$GITHOME" "/:$HOMEDIR"; do
            hcwd="${case_%%:*}"; hhome="${case_#*:}"
            hookrun "$h" "$hcwd" "$hhome" '{}'
            if [ "$hookrc" = 0 ] && [ "$hookcalls" = 0 ] && [ ! -s "$TMP/hook.out" ]; then
                ok "(A10) $h in $hcwd (HOME=$( basename "$hhome" )): silent exit 0, ripwire never ran"
            else
                no "(A10) $h in $hcwd: rc=$hookrc ripwire calls=$hookcalls stdout=$( head -c 120 "$TMP/hook.out" )"
            fi
        done
        hookrun "$h" "$HOMEDIR/proj" "$HOMEDIR" '{}'
        if [ "$hookcalls" -gt 0 ]; then
            ok "(A10) control: $h in a project below \$HOME still runs ripwire ($hookcalls call(s))"
        else
            no "(A10) control: $h in $HOMEDIR/proj never ran ripwire — the skip arm above proves nothing"
        fi
    done
    hookrun ripwire-claude-toolroute.sh "$GITHOME" "$GITHOME" '{hook_event_name:"PreToolUse", tool_name:"Grep", tool_input:{pattern:"hp", path:"."}}'
    if [ "$hookrc" = 0 ] && [ "$hookcalls" = 0 ] && [ ! -s "$TMP/hook.out" ]; then
        ok "(A10) ripwire-claude-toolroute.sh in a git-repo \$HOME: silent exit 0, ripwire never ran"
    else
        no "(A10) ripwire-claude-toolroute.sh in \$HOME: rc=$hookrc calls=$hookcalls stdout=$( head -c 120 "$TMP/hook.out" )"
    fi
    # the toolroute hook needs no ripwire call to recommend one, so its control is the recommendation itself
    hookrun ripwire-claude-toolroute.sh "$HOMEDIR/proj" "$HOMEDIR" '{hook_event_name:"PreToolUse", tool_name:"Grep", tool_input:{pattern:"hp", path:"."}}'
    if [ -s "$TMP/hook.out" ] || [ "$hookcalls" -gt 0 ]; then
        ok "(A10) control: ripwire-claude-toolroute.sh in a project below \$HOME still answers"
    else
        no "(A10) control: ripwire-claude-toolroute.sh in $HOMEDIR/proj produced nothing — the skip arm above proves nothing"
    fi
else
    echo "  SKIP  (A10) jq is not installed — the hooks need it"
fi

echo "=== (B) layer 3: the memory guard stops cleanly and says so ==="

run_trip(){ RIPWIRE_TEST_MEMGUARD="$1" "$BIN" "${@:2}"; }

# (B1) crawl stop at the 30th entry: the map answers from what the crawl saw, and says so
run_trip crawl:30 "$FX" --max-memory=64M --no-cache >"$TMP/b1a.out" 2>"$TMP/b1a.err"; rc=$?
run_trip crawl:30 "$FX" --max-memory=64M --no-cache >"$TMP/b1b.out" 2>/dev/null
hdr="$( grep -oE '<!-- files=[^>]*-->' "$TMP/b1a.out" | head -1 )"
files="$( printf '%s' "$hdr" | grep -oE 'files=[0-9]+' | head -1 | grep -oE '[0-9]+' )"
if [ "$rc" = 0 ]; then
    ok "(B1) a crawl stop still answers (exit 0)"
else
    no "(B1) rc=$rc stderr: $( head -c 300 "$TMP/b1a.err" )"
fi
case "$hdr" in *"memory_stop=crawl"*"memory_limit=64M"*) ok "(B1b) the header discloses memory_stop=crawl and memory_limit=64M";; *) no "(B1b) header: $hdr";; esac
if [ -n "$files" ] && [ "$files" -gt 0 ] && [ "$files" -lt 30 ]; then
    ok "(B1c) files=$files: a partial corpus, not a total (72 in the tree)"
else
    no "(B1c) files=${files:-<none>}"
fi
if perl -ne 'print $1 if /^(<!-- ripwire map.*?-->)/' "$TMP/b1a.out" | grep -q 'memory_stop='; then
    ok "(B1d) the answer's own legend defines memory_stop="
else
    no "(B1d) the legend does not define memory_stop="
fi
if xmllint --noout "$TMP/b1a.out" 2>/dev/null; then
    ok "(B1e) the partial map is well-formed (xmllint)"
else
    no "(B1e) xmllint rejected the partial map"
fi
if cmp -s "$TMP/b1a.out" "$TMP/b1b.out"; then
    ok "(B1f) the partial map is byte-identical across two runs"
else
    no "(B1f) two runs differ"
fi
# a dev build (no NDEBUG) also traces each DISCLOSE site on stderr as "[math degraded] …"; the user-facing lines are "ripwire: …"
if [ "$( grep -c '^ripwire:' "$TMP/b1a.err" )" = 1 ] && grep '^ripwire:' "$TMP/b1a.err" | grep -q "memory guard"; then
    ok "(B1g) stderr carries the one-line note too"
else
    no "(B1g) stderr: $( head -c 300 "$TMP/b1a.err" )"
fi

# (B2) parse stop at the 10th parsed file: the crawl was whole, the parse was not
run_trip parse:10 "$FX" --max-memory=64M --no-cache >"$TMP/b2.out" 2>"$TMP/b2.err"; rc=$?
hdr="$( grep -oE '<!-- files=[^>]*-->' "$TMP/b2.out" | head -1 )"
parsed="$( printf '%s' "$hdr" | grep -oE 'memory_parsed=[0-9]+' | grep -oE '[0-9]+' )"
if [ "$rc" = 0 ] && case "$hdr" in *"files=72 "*"memory_stop=parse"*) true;; *) false;; esac; then
    ok "(B2) a parse stop: the crawl was whole (files=72), the header says memory_stop=parse"
else
    no "(B2) rc=$rc header: $hdr"
fi
if [ "$parsed" = 10 ]; then
    ok "(B2b) memory_parsed=10 of files=72: exactly the first 10 files of the parse order"
else
    no "(B2b) memory_parsed=${parsed:-<none>} (want exactly 10)"
fi
run_trip parse:10 "$FX" --max-memory=64M --no-cache >"$TMP/b2r.out" 2>/dev/null
for i in 2 3 4; do run_trip parse:10 "$FX" --max-memory=64M --no-cache >"$TMP/b2r$i.out" 2>/dev/null; done
if cmp -s "$TMP/b2.out" "$TMP/b2r.out" && cmp -s "$TMP/b2.out" "$TMP/b2r2.out" && cmp -s "$TMP/b2.out" "$TMP/b2r3.out" && cmp -s "$TMP/b2.out" "$TMP/b2r4.out"; then
    ok "(B2f) a parse-stopped map is byte-identical across five runs"
else
    no "(B2f) parse-stopped runs differ"
fi
if xmllint --noout "$TMP/b2.out" 2>/dev/null; then
    ok "(B2c) the parse-stopped map is well-formed"
else
    no "(B2c) xmllint rejected it"
fi
if perl -ne 'print $1 if /^(<!-- ripwire map.*?-->)/' "$TMP/b2.out" | grep -q 'memory_parsed='; then
    ok "(B2d) the legend defines memory_parsed="
else
    no "(B2d) the legend does not define memory_parsed="
fi
# (B2e) the WARM path: a full run fills the cache, half the files change, a parse stop runs on that cache — which must
#       not be written — and the next warm run equals a cold one (a cut warm run that saved would serve the gap)
FXW="$TMP/fxw"; cp -R "$FX" "$FXW"; mkdir -p "$TMP/cachedir"
TMPDIR="$TMP/cachedir" "$BIN" "$FXW" >/dev/null 2>&1
for f in "$FXW"/a/*.c "$FXW"/b/*.c; do printf 'int %s_extra( void ) { return 0; }\n' "$( basename "${f%.c}" )$( basename "$( dirname "$f" )" )" >>"$f"; done
TMPDIR="$TMP/cachedir" run_trip parse:5 "$FXW" --max-memory=64M >/dev/null 2>&1
TMPDIR="$TMP/cachedir" "$BIN" "$FXW" >"$TMP/b2e.out" 2>/dev/null
"$BIN" "$FXW" --no-cache >"$TMP/b2f.out" 2>/dev/null
if cmp -s "$TMP/b2e.out" "$TMP/b2f.out" && grep -q 'extra' "$TMP/b2e.out"; then
    ok "(B2e) a warm partial parse was never cached: the next warm run equals a cold one"
else
    no "(B2e) the warm run after a cut differs from a cold one (files= $( grep -oE 'files=[0-9]+ symbols=[0-9]+' "$TMP/b2e.out" | head -1 ) vs $( grep -oE 'files=[0-9]+ symbols=[0-9]+' "$TMP/b2f.out" | head -1 ))"
fi

# (B3) nothing built yet when the guard trips: exit 5, one line naming the limit and both overrides, no map
run_trip crawl:1 "$FX" --max-memory=64M --no-cache >"$TMP/b3.out" 2>"$TMP/b3.err"; rc=$?
if [ "$rc" = 5 ]; then
    ok "(B3) no partial answer possible: exit 5"
else
    no "(B3) rc=$rc"
fi
if [ ! -s "$TMP/b3.out" ]; then
    ok "(B3b) nothing on stdout"
else
    no "(B3b) stdout: $( head -c 200 "$TMP/b3.out" )"
fi
grep '^ripwire:' "$TMP/b3.err" >"$TMP/b3.line"
if [ "$( grep -c . "$TMP/b3.line" )" = 1 ] && grep -q 'at the crawl line' "$TMP/b3.line" && grep -q '64M' "$TMP/b3.line" && grep -q -- '--max-memory' "$TMP/b3.line" && grep -q 'RIPWIRE_MAX_MEMORY' "$TMP/b3.line"; then
    ok "(B3c) one stderr line naming the line crossed (the crawl line of the 64M limit) and both overrides"
else
    no "(B3c) stderr: $( cat "$TMP/b3.err" )"
fi

# (B4) a verb that cannot carry the disclosure refuses instead of answering from a partial index
run_trip crawl:30 "$FX" --max-memory=64M --no-cache --callers=a_03 >"$TMP/b4.out" 2>"$TMP/b4.err"; rc=$?
if [ "$rc" = 5 ] && [ ! -s "$TMP/b4.out" ] && grep -q -- '--callers' "$TMP/b4.err"; then
    ok "(B4) --callers under a crawl stop refuses (exit 5, names the verb)"
else
    no "(B4) rc=$rc stderr: $( head -c 300 "$TMP/b4.err" )"
fi

# (B5) the env var is the same knob; the flag wins over it
RIPWIRE_MAX_MEMORY=64M run_trip crawl:30 "$FX" --no-cache >"$TMP/b5.out" 2>/dev/null
if cmp -s "$TMP/b1a.out" "$TMP/b5.out"; then
    ok "(B5) RIPWIRE_MAX_MEMORY=64M == --max-memory=64M"
else
    no "(B5) env and flag differ"
fi
RIPWIRE_MAX_MEMORY=1G run_trip crawl:30 "$FX" --max-memory=64M --no-cache >"$TMP/b5b.out" 2>/dev/null
if cmp -s "$TMP/b1a.out" "$TMP/b5b.out"; then
    ok "(B5b) the flag wins over the env var"
else
    no "(B5b) the flag did not win"
fi

# (B6) MCP: a soft stop answers with the envelope disclosure, and every answer from that partial index keeps it
#      WHICH files survive crawl:30 used to be the filesystem's readdir order (recursive_directory_iterator, no sort
#      before the stop): APFS kept a/f02.c, ext4's hashed order could drop it (a simulation over random orders kept it
#      ~37 % of the time), and find_symbol of a name outside the kept files was a JSON-RPC ERROR with no
#      result._memory_stop at all (CI 40671724898 and #458 runs: B6b "_memory_stop=''" on ubuntu only). The crawl now
#      walks in byte order of file names (SortedDirWalk), so the kept set is the same on every filesystem, and EVERY
#      answer from a cut index — a result or a not-found/refusal error — carries the partial-index sentence.
#      Kept set at crawl:30 (pre-order; the 30th entry is the one the seam stops AT, so 29 are kept): a, a/f00..f17
#      (entries 1-19), b, b/f00..f08 (20-29).
cut_req(){   # $1 = id, $2 = tool, $3 = arguments JSON object
    printf '{"jsonrpc":"2.0","id":%s,"method":"tools/call","params":{"name":"%s","arguments":%s}}\n' "$1" "$2" "$3"
}
{ cut_req 2 grep "{\"path\":\"$FX\",\"pattern\":\"a_01\"}"
  cut_req 3 grep "{\"path\":\"$FX\",\"pattern\":\"a_02\"}"
  cut_req 4 find_symbol "{\"path\":\"$FX\",\"symbol\":\"a_02\"}"
  cut_req 5 grep "{\"path\":\"$FX\",\"pattern\":\"b_08\"}"
  cut_req 6 grep "{\"path\":\"$FX\",\"pattern\":\"b_09\"}"
  cut_req 7 find_symbol "{\"path\":\"$FX\",\"symbol\":\"d_17\"}"
  cut_req 8 find_referencing_symbols "{\"path\":\"$FX\",\"symbol\":\"d_17\"}"
  cut_req 9 impact "{\"path\":\"$FX\",\"symbol\":\"d_17\"}"
  cut_req 10 uses "{\"path\":\"$FX\",\"symbol\":\"d_17\"}"
  cut_req 11 mentions "{\"path\":\"$FX\",\"symbol\":\"d_17\"}"
  cut_req 12 owners "{\"path\":\"$FX\",\"symbol\":\"d_17\"}"
  cut_req 13 slice "{\"path\":\"$FX\",\"symbol\":\"d_17\"}"
  cut_req 14 path_between "{\"path\":\"$FX\",\"from\":\"d_17\",\"to\":\"a_00\"}"
  cut_req 15 connect "{\"path\":\"$FX\",\"symbols\":[\"d_17\",\"c_17\"]}"
  cut_req 16 find_symbol "{\"path\":\"$FX\",\"symbol\":\"zzz_nope\"}"
} | RIPWIRE_TEST_MEMGUARD=crawl:30 mcp_call "$TMP" --max-memory=64M >"$TMP/b6.out"
ms2="$( mcp_field "$TMP/b6.out" 2 _memory_stop )"; ms3="$( mcp_field "$TMP/b6.out" 3 _memory_stop )"
case "$ms2" in *"memory guard"*crawl*64M*) ok "(B6) MCP grep under a crawl stop carries _memory_stop";; *) no "(B6) id=2 _memory_stop='${ms2:0:200}' resp: $( head -c 300 "$TMP/b6.out" )";; esac
case "$ms3" in *"memory guard"*) ok "(B6b) the next answer from the same partial index still carries it";; *) no "(B6b) id=3 _memory_stop='${ms3:0:200}' resp: $( grep '"id":3' "$TMP/b6.out" | head -c 300 )";; esac
# (B6b2) a third verb on the same index. a_02 is inside the kept set on EVERY filesystem, so this is always a result
ms4="$( mcp_field "$TMP/b6.out" 4 _memory_stop )"
case "$ms4" in *"memory guard"*) ok "(B6b2) find_symbol a_02 (inside the kept files) is a result and carries _memory_stop";; *) no "(B6b2) id=4 error='$( mcp_field "$TMP/b6.out" 4 error )' _memory_stop='${ms4:0:200}'";; esac
# (B6d) the kept set is the SAME on every filesystem: b_08 (entry 29) is in, b_09 (entry 30, where the seam stops) is out
hits5="$( mcp_field "$TMP/b6.out" 5 text | grep -oE '"files":[0-9]+' | head -1 )"; hits6="$( mcp_field "$TMP/b6.out" 6 text | grep -oE '"files":[0-9]+' | head -1 )"
if [ "$hits5" = '"files":1' ] && [ "$hits6" = '"files":0' ]; then
    ok "(B6d) crawl:30 keeps the 29 entries before the stop in file-name order (b_08 in, b_09 out), whatever the readdir order"
else
    no "(B6d) b_08 $hits5 (want 1), b_09 $hits6 (want 0) — the crawl is not walking in name order"
fi
# (B6e) an ABSENCE answered from a cut index is never unqualified: d_17 is outside the kept files, so each verb answers
#       not-found (an error), and every one of those errors names the partial index, the count it covers and the override
nfbad=""
for id in 7 8 9 10 11 12 13 14 15 16; do
    em="$( mcp_field "$TMP/b6.out" $id error )"
    case "$em" in
        *"is partial"*"not proof of absence"*"memory guard stopped the crawl"*"covers "*" files"*"max-memory"*) ;;
        *) nfbad="$nfbad id=$id:'${em:0:160}'" ;;
    esac
done
if [ -z "$nfbad" ]; then
    ok "(B6e) 10 not-found / refusal errors from the cut index (find_symbol, refs, impact, uses, mentions, owners, slice, path_between, connect, an unknown name) each name the partial index, its file count and the override"
else
    no "(B6e) errors without the disclosure:$nfbad"
fi
# (B6e2) the error is still the not-found it was (the disclosure is appended, nothing replaced): the echo and the code survive
case "$( mcp_field "$TMP/b6.out" 7 error )" in "symbol not found: 'd_17'"*) ok "(B6e2) the not-found keeps its own wording ahead of the disclosure";; *) no "(B6e2) id=7: $( mcp_field "$TMP/b6.out" 7 error | head -c 200 )";; esac
# (B6e3) the words "memory guard" in ECHOED caller text are not a disclosure (CR 4419328423): a not-found for a symbol literally
#        named "memory guard" still takes the partial-index clause (the suppression keys on the shared override sentence, which
#        every guard sentence ends with, not on the two words)
{ cut_req 2 grep "{\"path\":\"$FX\",\"pattern\":\"a_01\"}"
  cut_req 3 find_symbol "{\"path\":\"$FX\",\"symbol\":\"memory guard\"}"
} | RIPWIRE_TEST_MEMGUARD=crawl:30 mcp_call "$TMP" --max-memory=64M >"$TMP/b6e3.out"
em="$( mcp_field "$TMP/b6e3.out" 3 error )"
case "$em" in
    "symbol not found: 'memory guard'"*"is partial"*"not proof of absence"*"covers "*" files"*"max-memory"*) ok "(B6e3) an echoed 'memory guard' in the not-found does not suppress the partial-index clause";;
    *) no "(B6e3) id=3 error='${em:0:240}'";;
esac
# (B6f) near miss: a request for ANOTHER, whole index must not inherit the earlier index's cut. $HOMEDIR/proj has 1 file, so
#       the same crawl:30 seam never fires there; its not-found carries no memory sentence
{ cut_req 2 grep "{\"path\":\"$FX\",\"pattern\":\"a_01\"}"
  cut_req 3 find_symbol "{\"path\":\"$HOMEDIR/proj\",\"symbol\":\"zzz_nope\"}"
} | RIPWIRE_TEST_MEMGUARD=crawl:30 mcp_call "$TMP" --max-memory=64M >"$TMP/b6f.out"
em="$( mcp_field "$TMP/b6f.out" 3 error )"
case "$em" in
    "") no "(B6f) the whole index answered a result, expected a not-found: $( grep '"id":3' "$TMP/b6f.out" | head -c 200 )";;
    *"memory guard"*|*"partial"*) no "(B6f) a whole index's not-found carries the other index's cut: '${em:0:200}'";;
    *) ok "(B6f) a not-found from a WHOLE index (another root, same server) carries no memory sentence";;
esac
# (B6f2) near miss: an error raised before ANY index is read, for a root that is not the cut one (an unknown field on a
#        request for $HOMEDIR/proj while the cut $FX is the resident index), says nothing about the guard
{ cut_req 2 grep "{\"path\":\"$FX\",\"pattern\":\"a_01\"}"
  cut_req 3 find_symbol "{\"path\":\"$HOMEDIR/proj\",\"symbol\":\"hp\",\"bogus_field\":1}"
} | RIPWIRE_TEST_MEMGUARD=crawl:30 mcp_call "$TMP" --max-memory=64M >"$TMP/b6f2.out"
em="$( mcp_field "$TMP/b6f2.out" 3 error )"
case "$em" in
    "unknown field"*) case "$em" in *"memory guard"*|*"partial"*) no "(B6f2) a usage error for another root carries the cut index's sentence: '${em:0:200}'";; *) ok "(B6f2) a usage error for a root that is not the cut one carries no memory sentence";; esac;;
    *) no "(B6f2) id=3 error='${em:0:200}'";;
esac
# (B6i) a multi-root `paths` workspace over one cut root and one whole root is a cut index (the merged stop): its not-found
#       carries the sentence; a LATER request for the whole root alone (a different index) does not
FX2="$TMP/fx2"; mkdir -p "$FX2"; printf 'int hp2( void ) { return 1; }\n' >"$FX2/p.c"
{ cut_req 2 grep "{\"paths\":[\"$FX\",\"$FX2\"],\"pattern\":\"a_01\"}"
  cut_req 3 find_symbol "{\"paths\":[\"$FX\",\"$FX2\"],\"symbol\":\"zzz_nope\"}"
  cut_req 4 find_symbol "{\"paths\":[\"$FX2\"],\"symbol\":\"zzz_nope\"}"
} | RIPWIRE_TEST_MEMGUARD=crawl:30 mcp_call "$TMP" --max-memory=64M >"$TMP/b6i.out"
em3="$( mcp_field "$TMP/b6i.out" 3 error )"; em4="$( mcp_field "$TMP/b6i.out" 4 error )"
case "$em3" in
    *"is partial"*"memory guard stopped the crawl"*) case "$em4" in "symbol not found"*) case "$em4" in *"memory guard"*|*"partial"*) no "(B6i) the whole root alone inherits the workspace's cut: '${em4:0:200}'";; *) ok "(B6i) a cut workspace's not-found carries the sentence; the whole root alone, asked next, does not";; esac;; *) no "(B6i) id=4 error='${em4:0:200}'";; esac;;
    *) no "(B6i) id=3 error='${em3:0:240}'";;
esac
# (B6j) a `batch` sub-query's not-found is an ok="0" err= INSIDE a result, not a JSON-RPC error — it is the same
#       absence from the same cut index, so it carries the same partial-index clause; the same batch on an uncut server does not
{ cut_req 2 grep "{\"path\":\"$FX\",\"pattern\":\"a_01\"}"
  cut_req 3 batch "{\"path\":\"$FX\",\"queries\":[\"callers: d_17\",\"callers: a_02\"]}"
} | RIPWIRE_TEST_MEMGUARD=crawl:30 mcp_call "$TMP" --max-memory=64M >"$TMP/b6j.out"
bt="$( mcp_field "$TMP/b6j.out" 3 text )"
case "$bt" in
    *'ok="0" err="symbol not found'*)
        case "$bt" in
            *'ok="0" err="symbol not found'*"is partial"*"not proof of absence"*"covers "*" files"*"max-memory"*) ok "(B6j) a batch sub-query's not-found from the cut index carries the partial-index clause";;
            *) no "(B6j) batch err= without the clause: $( printf '%s' "$bt" | grep -o '<q [^>]*ok="0"[^>]*>' | head -c 300 )";;
        esac;;
    *) no "(B6j) id=3 expected an ok=0 sub-query: $( printf '%s' "$bt" | head -c 300 )";;
esac
{ printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"batch\",\"arguments\":{\"path\":\"$FX\",\"queries\":[\"callers: zzz_nope\"]}}}"; } \
    | mcp_call "$TMP" >"$TMP/b6j2.out"
bt="$( mcp_field "$TMP/b6j2.out" 2 text )"
case "$bt" in
    *'ok="0" err="symbol not found'*) case "$bt" in *"memory guard"*|*"partial"*) no "(B6j2) an uncut batch not-found mentions the guard";; *) ok "(B6j2) near miss: an uncut server's batch not-found is plain";; esac;;
    *) no "(B6j2) id=2 expected an ok=0 sub-query: $( printf '%s' "$bt" | head -c 300 )";;
esac
# (B6k) the FIRST request, the one that builds the cut index, is not the exception: its not-found carries the same shared clause,
#       not only the older "the memory guard stopped an ingest this request ran" sentence (find_symbol, edit_check, quality_delta)
fkbad=""
for spec in 'find_symbol|{"path":"'"$FX"'","symbol":"d_17"}' 'edit_check|{"path":"'"$FX"'","symbol":"d_17"}' 'quality_delta|{"path":"'"$FX"'"}'; do
    tool="${spec%%|*}"; args="${spec#*|}"
    cut_req 2 "$tool" "$args" | RIPWIRE_TEST_MEMGUARD=crawl:30 mcp_call "$TMP" --max-memory=64M >"$TMP/b6k.out"
    em="$( mcp_field "$TMP/b6k.out" 2 error )"
    case "$em" in
        *"is partial"*"not proof of absence"*"covers "*" files"*"max-memory"*) ;;
        *) fkbad="$fkbad $tool:'${em:0:200}'" ;;
    esac
done
if [ -z "$fkbad" ]; then
    ok "(B6k) the first request's error (find_symbol, edit_check, quality_delta) carries the shared partial-index clause"
else
    no "(B6k) first-request errors without the clause:$fkbad"
fi
# (B6k2) near miss: edit_check's own cut ingest is one REQUEST's fact — the next request, for a whole root, is plain
{ cut_req 2 edit_check "{\"path\":\"$FX\",\"symbol\":\"d_17\"}"
  cut_req 3 find_symbol "{\"path\":\"$HOMEDIR/proj\",\"symbol\":\"zzz_nope\"}"
} | RIPWIRE_TEST_MEMGUARD=crawl:30 mcp_call "$TMP" --max-memory=64M >"$TMP/b6k2.out"
em2="$( mcp_field "$TMP/b6k2.out" 2 error )"; em3="$( mcp_field "$TMP/b6k2.out" 3 error )"
case "$em2" in
    *"is partial"*)
        case "$em3" in
            "symbol not found"*) case "$em3" in *"memory guard"*|*"partial"*) no "(B6k2) the next request inherits the edit_check ingest's cut: '${em3:0:200}'";; *) ok "(B6k2) near miss: the request after a cut edit_check, for a whole root, carries no memory sentence";; esac;;
            *) no "(B6k2) id=3 error='${em3:0:200}'";;
        esac;;
    *) no "(B6k2) id=2 error='${em2:0:200}'";;
esac
# (B6l) a grep from a cut index never says "complete":true in its payload — a hit absent from it may sit in the files that were
#       never read (a_01: inside the kept set; b_09: outside it); the uncut twin keeps the claim
cc="$( mcp_field "$TMP/b6.out" 2 text; mcp_field "$TMP/b6.out" 6 text )"
case "$cc" in
    *'"files"'*) case "$cc" in *'"complete":true'*) no "(B6l) a cut index's grep payload claims complete:true";; *) ok "(B6l) a grep payload from a cut index (a_01 inside the kept set, b_09 outside) never claims complete:true";; esac;;
    *) no "(B6l) no grep payload read: $( printf '%s' "$cc" | head -c 200 )";;
esac
printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$FX\",\"pattern\":\"a_01\"}}}" \
    | mcp_call "$TMP" >"$TMP/b6l.out"
case "$( mcp_field "$TMP/b6l.out" 2 text )" in
    *'"complete":true'*) ok "(B6l2) near miss: the same grep on an uncut index keeps complete:true";;
    *) no "(B6l2) an uncut grep lost complete:true: $( mcp_field "$TMP/b6l.out" 2 text | head -c 300 )";;
esac
# (B6g) near miss: an uncut server's not-found is the plain one
printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$FX\",\"pattern\":\"a_01\"}}}" \
    "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"find_symbol\",\"arguments\":{\"path\":\"$FX\",\"symbol\":\"zzz_nope\"}}}" \
    | mcp_call "$TMP" >"$TMP/b6g.out"
em="$( mcp_field "$TMP/b6g.out" 3 error )"
case "$em" in
    "symbol not found"*) case "$em" in *"memory guard"*|*"partial"*) no "(B6g) an uncut not-found mentions the guard: '${em:0:200}'";; *) ok "(B6g) an uncut index's not-found carries no memory sentence";; esac;;
    *) no "(B6g) id=3 error='${em:0:200}'";;
esac
# (B6h) the CLI twin: a not-found-shaped ask against a cut index REFUSES (exit 5, empty stdout, the guard named) instead of
#       printing a not-found — pinned for a name the cut lost (d_17) and one that never existed
for sym in d_17 zzz_nope; do
    run_trip crawl:30 "$FX" --callers=$sym --max-memory=64M --no-cache >"$TMP/b6h.out" 2>"$TMP/b6h.err"; rc=$?
    if [ "$rc" = 5 ] && [ ! -s "$TMP/b6h.out" ] && grep -q '^ripwire: the memory guard stopped the crawl' "$TMP/b6h.err"; then
        ok "(B6h) CLI --callers=$sym on a cut index refuses (exit 5, empty stdout) rather than answering not-found"
    else
        no "(B6h) $sym rc=$rc stdout=$( head -c 120 "$TMP/b6h.out" ) stderr: $( head -c 200 "$TMP/b6h.err" )"
    fi
done
# (B6h2) the CLI twin of the grep completeness claim: --grep on a cut index refuses too, so no complete="1" is ever printed from one
run_trip crawl:30 "$FX" --grep=a_01 --max-memory=64M --no-cache >"$TMP/b6h2.out" 2>"$TMP/b6h2.err"; rc=$?
if [ "$rc" = 5 ] && [ ! -s "$TMP/b6h2.out" ] && ! grep -q 'complete=' "$TMP/b6h2.out"; then
    ok "(B6h2) CLI --grep=a_01 on a cut index refuses (exit 5, empty stdout): no complete=\"1\" claim"
else
    no "(B6h2) rc=$rc stdout=$( head -c 160 "$TMP/b6h2.out" ) stderr: $( head -c 160 "$TMP/b6h2.err" )"
fi
printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$FX\",\"pattern\":\"a_01\"}}}" \
    | mcp_call "$TMP" >"$TMP/b6c.out"
if grep -q '_memory_stop' "$TMP/b6c.out"; then
    no "(B6c) a normal MCP answer carries _memory_stop"
else
    ok "(B6c) a normal MCP answer carries no _memory_stop"
fi

# (B7) MCP: over the hard limit a tool call is refused by name, and the server stays up
printf '%s\n' \
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$FX\",\"pattern\":\"a_01\"}}}" \
    "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$FX\",\"pattern\":\"a_01\"}}}" \
    '{"jsonrpc":"2.0","id":4,"method":"tools/list"}' \
    | RIPWIRE_TEST_MEMGUARD=request:2 mcp_call "$TMP" --max-memory=64M >"$TMP/b7.out"
if [ -z "$( mcp_field "$TMP/b7.out" 2 error )" ]; then
    ok "(B7) the first call is answered"
else
    no "(B7) id=2: $( mcp_field "$TMP/b7.out" 2 error | head -c 200 )"
fi
case "$( mcp_field "$TMP/b7.out" 3 error )" in *"memory limit"*64M*) ok "(B7b) over the hard limit the next tool call is refused by name";;
    *) no "(B7b) id=3: $( mcp_field "$TMP/b7.out" 3 error | head -c 300 )";; esac
if grep -q '"id":4' "$TMP/b7.out"; then
    ok "(B7c) the server stayed up (tools/list answered)"
else
    no "(B7c) no answer to id=4"
fi

# (B8) the REAL reading (no seam): a fixture whose parsed facts alone sit far over 64M (160 files x 1500 small functions),
#      so the hard line after the ingest fires on its own reading.
# (B8b) the seam is ADDITIVE: a trip that never fires (crawl:999999999) does not switch the real guard off — the same
#      run under that seam still ends on the real hard line.
#   0.6.6 (#364): both arms used to run on this repo's src/, whose footprint AT THE HARD LINE (not its peak: 72-93M on a
#   10-core host with the pool forced to 3/4 workers) straddles 64M, and whose ingest can outlast the five-second gate on
#   a slow host. Measured under `taskpolicy -b` at 4 workers, that gave three outcomes, none of them a disabled guard: the
#   hard line (rc 5), a time-gated soft parse stop (rc 0, memory_stop= disclosed), and a complete run whose phase readings
#   all fell under the limit (rc 0) — the last is what CI's macOS legs hit, and B8b read it as "the seam turned the guard
#   off". The run is not guarded per allocation: a sub-five-second transient over the limit between phase readings is the
#   documented contract, so this was the gate's assumption, not a product gap. On $EG both runs measured rc 5 with the
#   ingest line 40/40 (with and without the seam; 3/4/10/16 workers; foreground and taskpolicy -b; 0.7-4.7 s).
#   Since largealloc.cpp (macOS) the freed blocks no longer carry the reading: 80 big files peak at 134M and sat on the line
#   (6 of 12 graph-build line, 4 ingest line, 2 complete under `taskpolicy -b`), so the fixture doubled to 160, and any real
#   line counts: either hard line, or the time-gated parse stop on a slow host, which discloses itself.
EG="$TMP/eg"; mkdir -p "$EG"
python3 - "$EG" <<'PY2'
import os, sys
root = sys.argv[1]
for d in "abcdefgh":
    os.makedirs( os.path.join( root, d ), exist_ok=True )
    for f in range( 40 ):
        open( os.path.join( root, d, "f%02d.c" % f ), "w" ).write( "int %s_%d(int x){ return x; }\n" % ( d, f ) )
os.makedirs( os.path.join( root, "z" ), exist_ok=True )
for f in range( 160 ):
    open( os.path.join( root, "z", "big%03d.c" % f ), "w" ).write(
        "".join( "int z%d_%d(int x){ return x>0 ? z%d_%d(x-1)+%d : %d; }\n" % ( f, k, f, ( k + 1 ) % 1500, k, k ) for k in range( 1500 ) ) )
PY2
# Since the allocator line (memceiling.h, lane M2, on by default at the same limit) a real line includes its refusal: it reads
# inside the ingest, so on this fixture it usually fires before the phase line. B8s/B8bs below turn it off
# (RIPWIRE_MEM_BUDGET_MB=0) so the phase line itself is still asserted exactly.
b8real(){ # rc out err: a real line fired. A hard line, the allocator line, or on a slow host the time-gated parse stop, which discloses itself
    { [ "$1" = 5 ] && grep -Eq '^ripwire: (memory limit reached during the (ingest|graph build)|refused by the memory ceiling \(--max-memory=64M\))' "$3" && [ ! -s "$2" ]; } \
        || { [ "$1" = 0 ] && grep -q 'memory_stop=' "$2"; }
}
b8why(){ printf 'rc=%s memory_stop=%s stdout=%sB stderr: %s' "$1" "$( grep -oE 'memory_stop=[a-z]+' "$2" | head -1 | cut -d= -f2 )" "$( wc -c < "$2" | tr -d ' ' )" "$( grep '^ripwire:' "$3" | head -c 200 )"; }
"$BIN" "$EG" --no-cache --max-memory=64M >"$TMP/b8.out" 2>"$TMP/b8.err"; rc=$?
if b8real "$rc" "$TMP/b8.out" "$TMP/b8.err"; then
    ok "(B8) a real footprint over --max-memory=64M (no seam): a real line stopped the run"
else
    no "(B8) $( b8why "$rc" "$TMP/b8.out" "$TMP/b8.err" )"
fi
RIPWIRE_TEST_MEMGUARD=crawl:999999999 "$BIN" "$EG" --no-cache --max-memory=64M >"$TMP/b8b.out" 2>"$TMP/b8b.err"; rc=$?
# B8b asks one thing: is the REAL guard still on under a never-firing seam. A real line (ingest or graph build) passes; a
# time-gated soft stop is the real guard too (macOS CI leg, 2026-11-02: rc 0, memory_stop=crawl in the answer, "the memory
# guard stopped the parse" on stderr), so it passes when it says so on stderr; a run with no memory_stop and no guard line,
# the disabled-guard shape, still fails.
if b8real "$rc" "$TMP/b8b.out" "$TMP/b8b.err" && { [ "$rc" = 5 ] || grep -q '^ripwire: the memory guard stopped' "$TMP/b8b.err"; }; then
    ok "(B8b) RIPWIRE_TEST_MEMGUARD cannot disable the guard (crawl:999999999 still stops on a real line)"
else
    no "(B8b) the never-firing seam changed the real outcome: $( b8why "$rc" "$TMP/b8b.out" "$TMP/b8b.err" )"
fi
# (B8s, B8bs) the STRICT twins of the two arms above (PROCESS rule 4: a loosened arm keeps its old form). The macOS route
#      (largealloc.cpp) is what made B8/B8b accept a time-gated soft stop; with RIPWIRE_TEST_LARGEALLOC=off the allocator is
#      the base one on every OS (the variable is read only by that file), so the old assertion must hold exactly: exit 5,
#      the ingest line, an empty stdout. A hard line that stopped working would fail here even on a slow host. The allocator
#      line is off here (RIPWIRE_MEM_BUDGET_MB=0): with it on, it fires first and the phase line would go unasserted.
#      The time-gated soft lines are off here too (RIPWIRE_TEST_SOFTLINES=0, memguard.h): on a host where the ingest outlives
#      the five-second gate the parse line (half the limit) fired first and the strict arm lost a race it cannot control
#      (macOS 26 plain appleclang shard 1/4, #932 run 46660179610 and #940 run 46676699036, 12-01: rc=5, "the memory guard
#      stopped the parse at the parse line (half of the 64M limit) ... 27 of them parsed"). With the soft readings off only
#      the hard line can stop the run, so the assertion is as strict as before and no longer timed. (B8se) replays the slow
#      host on any host: eager:1 takes a real reading on every parsed file, which without the seam cuts the parse at the
#      parse line ((B8se) premise, and (B12) pins that stop's answer), and with it still exits 5 at the hard ingest line.
b8strict(){ # rc out err
    [ "$1" = 5 ] && grep -q '^ripwire: memory limit reached during the ingest' "$3" && [ ! -s "$2" ]
}
RIPWIRE_MEM_BUDGET_MB=0 RIPWIRE_TEST_LARGEALLOC=off RIPWIRE_TEST_SOFTLINES=0 "$BIN" "$EG" --no-cache --max-memory=64M >"$TMP/b8s.out" 2>"$TMP/b8s.err"; rc=$?
if b8strict "$rc" "$TMP/b8s.out" "$TMP/b8s.err"; then
    ok "(B8s) with the large-block route off: a real footprint over --max-memory=64M exits 5 with the ingest line"
else
    no "(B8s) $( b8why "$rc" "$TMP/b8s.out" "$TMP/b8s.err" )"
fi
RIPWIRE_MEM_BUDGET_MB=0 RIPWIRE_TEST_LARGEALLOC=off RIPWIRE_TEST_SOFTLINES=0 RIPWIRE_TEST_MEMGUARD=crawl:999999999 "$BIN" "$EG" --no-cache --max-memory=64M >"$TMP/b8bs.out" 2>"$TMP/b8bs.err"; rc=$?
if b8strict "$rc" "$TMP/b8bs.out" "$TMP/b8bs.err"; then
    ok "(B8bs) with the route off, crawl:999999999 still exits 5 with the ingest line"
else
    no "(B8bs) the never-firing seam changed the real outcome: $( b8why "$rc" "$TMP/b8bs.out" "$TMP/b8bs.err" )"
fi
RIPWIRE_MEM_BUDGET_MB=0 RIPWIRE_TEST_LARGEALLOC=off RIPWIRE_TEST_MEMGUARD=eager:1 "$BIN" "$EG" --no-cache --max-memory=64M >"$TMP/b8sp.out" 2>"$TMP/b8sp.err"; rc=$?
# PARSE-POOL-MEM (owner 12-06, option b): an explicit --max-memory below the machine's own limit is a TARGET at the parse
#   line — crossing it narrows the parse to one worker instead of stopping it — so the premise reads that line instead.
if grep -q '^ripwire: passed half the 64M limit at [0-9]*M; going on with one worker' "$TMP/b8sp.err"; then
    ok "(B8se) premise: eager readings (the slowest host) reach the parse line on this fixture without the seam (rc=$rc)"
else
    no "(B8se) premise: eager readings did not reach the parse line, so the arm below would prove nothing: $( b8why "$rc" "$TMP/b8sp.out" "$TMP/b8sp.err" )"
fi
RIPWIRE_MEM_BUDGET_MB=0 RIPWIRE_TEST_LARGEALLOC=off RIPWIRE_TEST_SOFTLINES=0 RIPWIRE_TEST_MEMGUARD=eager:1 "$BIN" "$EG" --no-cache --max-memory=64M >"$TMP/b8se.out" 2>"$TMP/b8se.err"; rc=$?
if b8strict "$rc" "$TMP/b8se.out" "$TMP/b8se.err" && ! grep -q '^ripwire: the memory guard stopped' "$TMP/b8se.err"; then
    ok "(B8se) RIPWIRE_TEST_SOFTLINES=0 under eager readings: no soft stop, exit 5 with the hard ingest line"
else
    no "(B8se) the soft lines were not off, or the hard line did not stop the run: $( b8why "$rc" "$TMP/b8se.out" "$TMP/b8se.err" )"
fi

# (B8c) THE OVERSHOOT is disclosed on every path the guard's other messages use (owner 2026-11-01: a run that finishes over
#       its cap is not stopped, it says so). peak:1 makes the post-run peak reading read over the limit on every OS; the
#       real band (macOS route) is largeallocpeakcheck.sh arm D. A normal run says nothing.
peakline='memory peak 65M went over the 64M limit (from --max-memory), and the run finished and answered'
peakwhy='rule of thumb that keeps the machine from running out of memory, not an exact line'
"$BIN" "$FX" --no-cache --max-memory=64M >"$TMP/b8c0.out" 2>"$TMP/b8c0.err"; rc0=$?
RIPWIRE_TEST_MEMGUARD=peak:1 "$BIN" "$FX" --no-cache --max-memory=64M >"$TMP/b8c.out" 2>"$TMP/b8c.err"; rc=$?
if [ "$rc0" = 0 ] && ! grep -q 'memory peak\|memory_peak' "$TMP/b8c0.out" "$TMP/b8c0.err"; then
    ok "(B8c) a run under its limit says nothing about a peak"
else
    no "(B8c) rc=$rc0 a normal run mentions a peak: $( grep -h 'memory peak\|memory_peak' "$TMP/b8c0.out" "$TMP/b8c0.err" | head -c 200 )"
fi
if [ "$rc" = 0 ] && grep -qF "ripwire: $peakline" "$TMP/b8c.err" && grep -qF "$peakwhy" "$TMP/b8c.err" \
   && grep -q 'raise it with --max-memory=' "$TMP/b8c.err" && [ "$( grep -c '^ripwire: memory peak' "$TMP/b8c.err" )" = 1 ]; then
    ok "(B8c) an overshoot: one stderr line with the peak, the limit, what the limit is for, and the override"
else
    no "(B8c) rc=$rc stderr: $( head -c 400 "$TMP/b8c.err" )"
fi
hdr="$( grep -oE '<!-- files=[^>]*-->' "$TMP/b8c.out" | head -1 )"
if case "$hdr" in *" memory_peak=65M memory_limit=64M"*) true;; *) false;; esac && [ "$( printf '%s' "$hdr" | grep -o 'memory_limit=' | wc -l | tr -d ' ' )" = 1 ] \
   && ! printf '%s' "$hdr" | grep -q 'memory_stop='; then
    ok "(B8c) the default map's header carries memory_peak= and memory_limit= once, and no memory_stop="
else
    no "(B8c) header: $hdr"
fi
if perl -ne 'print $1 if /^(<!-- ripwire map.*?-->)/' "$TMP/b8c.out" | grep -q 'memory_peak='; then
    ok "(B8c) the legend defines memory_peak= when it rides"
else
    no "(B8c) the legend lacks memory_peak="
fi
RIPWIRE_TEST_MEMGUARD=peak:1 "$BIN" "$FX" --no-cache --max-memory=64M --grep=a_01 >"$TMP/b8c2.out" 2>"$TMP/b8c2.err"; rc=$?
if [ "$rc" = 0 ] && grep -qF "ripwire: $peakline" "$TMP/b8c2.err" && ! grep -q 'memory_peak' "$TMP/b8c2.out"; then
    ok "(B8c) a verb with no header (--grep) says it on stderr only"
else
    no "(B8c) --grep rc=$rc stderr: $( head -c 300 "$TMP/b8c2.err" )"
fi
RIPWIRE_TEST_MEMGUARD=peak:1 "$BIN" "$FX" --no-cache --max-memory=64M --json >"$TMP/b8c3.out" 2>/dev/null; rc=$?
if [ "$rc" = 0 ] && grep -q '"memory_peak":"65M","memory_limit":"64M"' "$TMP/b8c3.out"; then
    ok "(B8c) the JSON map header carries memory_peak and memory_limit"
else
    no "(B8c) --json rc=$rc: $( head -c 300 "$TMP/b8c3.out" )"
fi
printf '%s\n' \
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$FX\",\"pattern\":\"a_01\"}}}" \
    "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$FX\",\"pattern\":\"a_01\"}}}" \
    | RIPWIRE_TEST_MEMGUARD=peak:1 mcp_call "$TMP" --max-memory=64M >"$TMP/b8c4.out"
mp="$( mcp_field "$TMP/b8c4.out" 2 _memory_peak )"
case "$mp" in "$peakline"*"$peakwhy"*) ok "(B8c) MCP: the first answer carries _memory_peak with the same sentence";;
    *) no "(B8c) MCP id=2 _memory_peak='${mp:0:300}'";; esac
if [ -z "$( mcp_field "$TMP/b8c4.out" 3 _memory_peak )" ]; then
    ok "(B8c) MCP: the next answer, at the same peak, does not repeat it"
else
    no "(B8c) MCP id=3 repeats _memory_peak"
fi
# an error built after the index (a not-found) may be a client's last call: it says the peak too, and the next answer does not
# repeat it (red on 19d60eaa: the error said nothing and only a later success carried it)
printf '%s\n' \
    "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"mentions\",\"arguments\":{\"path\":\"$FX\",\"symbol\":\"no_such_sym\"}}}" \
    "{\"jsonrpc\":\"2.0\",\"id\":3,\"method\":\"tools/call\",\"params\":{\"name\":\"grep\",\"arguments\":{\"path\":\"$FX\",\"pattern\":\"a_01\"}}}" \
    | RIPWIRE_TEST_MEMGUARD=peak:1 mcp_call "$TMP" --max-memory=64M >"$TMP/b8c5.out"
me="$( mcp_field "$TMP/b8c5.out" 2 error )"
case "$me" in *"symbol not found"*"; memory peak 65M went over the 64M limit (from --max-memory), and this request finished with the error above"*"$peakwhy"*)
    if [ -z "$( mcp_field "$TMP/b8c5.out" 3 _memory_peak )" ]; then
        ok "(B8c) MCP: an error after the index says the peak in its message, and the next answer does not repeat it"
    else
        no "(B8c) MCP: the answer after the error repeats _memory_peak"
    fi ;;
    *) no "(B8c) MCP error id=2 lacks the peak: '${me:0:300}'" ;; esac
# the JSON header reads the peak once for the size probe and the real write: at peak:2 (the second reading over) the header
# either lacks memory_peak or its est_tokens priced it (red on 19d60eaa: memory_peak written, est_tokens of the shorter probe)
RIPWIRE_TEST_MEMGUARD=peak:1 "$BIN" "$FX" --no-cache --max-memory=64M --json >"$TMP/b8c6a.out" 2>/dev/null
RIPWIRE_TEST_MEMGUARD=peak:2 "$BIN" "$FX" --no-cache --max-memory=64M --json >"$TMP/b8c6b.out" 2>/dev/null
"$BIN" "$FX" --no-cache --max-memory=64M --json >"$TMP/b8c6c.out" 2>/dev/null
est(){ grep -oE '"est_tokens":[0-9]+' "$1" | head -1; }
if grep -q '"memory_peak"' "$TMP/b8c6b.out"; then want="$( est "$TMP/b8c6a.out" )"; else want="$( est "$TMP/b8c6c.out" )"; fi
if [ -n "$want" ] && [ "$( est "$TMP/b8c6b.out" )" = "$want" ]; then
    ok "(B8c) --json at peak:2: est_tokens prices the header actually written ($want)"
else
    no "(B8c) --json at peak:2: $( est "$TMP/b8c6b.out" ) against $want, memory_peak $( grep -c '"memory_peak"' "$TMP/b8c6b.out" )"
fi

# (B9) the pressure path: a pressure stop is disclosed as such, and a pressure stop with nothing built says pressure
run_trip pressure:30 "$FX" --no-cache >"$TMP/b9.out" 2>"$TMP/b9.err"; rc=$?
hdr="$( grep -oE '<!-- files=[^>]*-->' "$TMP/b9.out" | head -1 )"
if [ "$rc" = 0 ] && case "$hdr" in *"memory_stop=crawl"*"memory_pressure=1"*) true;; *) false;; esac \
   && perl -ne 'print $1 if /^(<!-- ripwire map.*?-->)/' "$TMP/b9.out" | grep -q 'memory_pressure=' \
   && grep -q '^ripwire: .*critical system memory pressure' "$TMP/b9.err"; then
    ok "(B9) a pressure stop: memory_pressure=1 in the header, defined in the legend, named on stderr"
else
    no "(B9) rc=$rc header: $hdr stderr: $( grep '^ripwire:' "$TMP/b9.err" | head -c 200 )"
fi
run_trip pressure:1 "$FX" --no-cache >/dev/null 2>"$TMP/b9b.err"; rc=$?
if [ "$rc" = 5 ] && grep -q '^ripwire: the memory guard stopped the crawl under critical system memory pressure before anything was built' "$TMP/b9b.err"; then
    ok "(B9b) a pressure stop with nothing built: exit 5, the line names the pressure, not a limit"
else
    no "(B9b) rc=$rc stderr: $( grep '^ripwire:' "$TMP/b9b.err" | head -c 200 )"
fi

# (B10) nothing derived from a cut ingest is persisted (review B1): a --quality-delta whose HEAD ingest the guard cut
#       exits 5 with the line, and the NEXT run, with no trip, equals one on a fresh cache directory
QD="$TMP/qd"; cp -R "$FX" "$QD"
git -C "$QD" init -q && git -C "$QD" add -A && git -C "$QD" -c user.name=t -c user.email=t@example.com commit -qm base
rm -rf "$QD/c" "$QD/d"
mkdir -p "$TMP/qcache" "$TMP/qfresh" "$TMP/qfresh2"
( cd "$QD" && TMPDIR="$TMP/qcache" RIPWIRE_TEST_MEMGUARD=crawl:50 "$BIN" . --quality-delta >/dev/null 2>"$TMP/b10a.err" ); rc=$?
if [ "$rc" = 5 ] && grep -q '^ripwire: the memory guard stopped an ingest this answer depends on' "$TMP/b10a.err"; then
    ok "(B10) --quality-delta over a cut HEAD ingest: exit 5 with the memory line"
else
    no "(B10) rc=$rc stderr: $( grep '^ripwire:' "$TMP/b10a.err" | head -c 200 )"
fi
( cd "$QD" && TMPDIR="$TMP/qcache" "$BIN" . --quality-delta >"$TMP/b10b.out" 2>/dev/null ); rcb=$?
( cd "$QD" && TMPDIR="$TMP/qfresh" "$BIN" . --quality-delta >"$TMP/b10c.out" 2>/dev/null ); rcc=$?
if [ "$rcb" = "$rcc" ] && cmp -s "$TMP/b10b.out" "$TMP/b10c.out"; then
    ok "(B10b) the next --quality-delta equals a fresh-cache one: no partial snapshot was persisted"
else
    no "(B10b) rc=$rcb vs fresh rc=$rcc; the persisted snapshot differs ($( grep -oE 'regressions="[0-9]+"' "$TMP/b10b.out" ) vs $( grep -oE 'regressions="[0-9]+"' "$TMP/b10c.out" ))"
fi
# (B10c) MCP quality_baseline over a cut ingest refuses and writes nothing; MCP quality_delta discloses the cut HEAD ingest
printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"quality_baseline\",\"arguments\":{\"path\":\"$QD\"}}}" \
    | TMPDIR="$TMP/qcache" RIPWIRE_TEST_MEMGUARD=crawl:30 mcp_call "$TMP" >"$TMP/b10d.out"
if case "$( mcp_field "$TMP/b10d.out" 2 error )" in *"memory guard"*) true;; *) false;; esac && [ ! -e "$QD/.ripwire_quality_baseline" ]; then
    ok "(B10c) MCP quality_baseline over a cut ingest refuses and writes no sidecar"
else
    no "(B10c) id=2: $( head -c 300 "$TMP/b10d.out" ); sidecar present: $( [ -e "$QD/.ripwire_quality_baseline" ] && echo yes || echo no )"
fi
rm -f "$QD/.ripwire_quality_baseline"
printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"quality_delta\",\"arguments\":{\"path\":\"$QD\"}}}" \
    | TMPDIR="$TMP/qfresh2" RIPWIRE_TEST_MEMGUARD=crawl:50 mcp_call "$TMP" >"$TMP/b10e.out"
case "$( mcp_field "$TMP/b10e.out" 2 _memory_stop )$( mcp_field "$TMP/b10e.out" 2 error )" in *"memory guard"*) ok "(B10d) MCP quality_delta over a cut HEAD ingest discloses it (_memory_stop or a refusal)";;
    *) no "(B10d) id=2 carries no memory disclosure: $( head -c 300 "$TMP/b10e.out" )";; esac

# (B13) the selector-bearing map modifiers refuse a partial index (review CR1): d_17 lives in a file parse:10 never parsed,
#       so an answer would be a false "no match"
for mod in "--expand=d_17" "--outline=d_17"; do
    run_trip parse:10 "$FX" --no-cache "$mod" >"$TMP/b13.out" 2>"$TMP/b13.err"; rc=$?
    if [ "$rc" = 5 ] && [ ! -s "$TMP/b13.out" ] && grep -q "^ripwire: .*${mod%%=*} cannot answer from a partial index" "$TMP/b13.err"; then
        ok "(B13) $mod over a partial parse refuses (exit 5, names ${mod%%=*}), never a false no-match"
    else
        no "(B13) $mod rc=$rc stdout=$( wc -c <"$TMP/b13.out" | tr -d ' ' )B stderr: $( grep '^ripwire:' "$TMP/b13.err" | head -c 200 )"
    fi
done
# (B13b) --in=DIR resolves a directory against the crawl's files, so a crawl stop refuses it (a directory the crawl never
#        reached would read as "no indexed file"); a parse stop leaves the crawl whole and --in still answers
FXG="$TMP/fxg"; cp -R "$FX" "$FXG"
git -C "$FXG" init -q && git -C "$FXG" add -A && git -C "$FXG" -c user.name=t -c user.email=t@t commit -qm init
run_trip crawl:30 "$FXG" --no-cache --rank-by=churn-decay --in=d >"$TMP/b13b.out" 2>"$TMP/b13b.err"; rc=$?
if [ "$rc" = 5 ] && [ ! -s "$TMP/b13b.out" ] && grep -q '^ripwire: .*--in cannot answer from a partial index' "$TMP/b13b.err"; then
    ok "(B13b) --in=d over a crawl stop refuses (exit 5, names --in), never a false \"no indexed file\""
else
    no "(B13b) rc=$rc stdout=$( wc -c <"$TMP/b13b.out" | tr -d ' ' )B stderr: $( grep '^ripwire:' "$TMP/b13b.err" | head -c 250 )"
fi
run_trip parse:10 "$FXG" --no-cache --rank-by=churn-decay --in=d >"$TMP/b13c.out" 2>"$TMP/b13c.err"; rc=$?
if [ "$rc" = 0 ] && grep -q 'memory_stop=parse' "$TMP/b13c.out" && ! grep -q 'cannot answer from a partial index' "$TMP/b13c.err"; then
    ok "(B13c) --in=d over a parse stop (crawl whole) still answers, disclosed memory_stop=parse"
else
    no "(B13c) rc=$rc stderr: $( grep '^ripwire:' "$TMP/b13c.err" | head -c 250 )"
fi
# (B21) a refusal does not wait for the history walk (CodeRabbit on #383, main.cpp:3721). --for starts the 18-month git walk
#        beside the ingest; a memory-guard refusal used to join that walk's future before exiting, so the exit code waited for
#        the end of the log. With a git shim whose `log --name-only` (the walk's own stream; its sha-list probe and every other
#        git call reach the real git) streams one line every 0.1 s for 6 s, the refusal must return well before the stream ends:
#        the walker stops at its next line and the join ends there (measured 2 s plain and under ASan on a loaded 10-core host;
#        the pre-fix binary took 17-25 s). The verdict is NOT a wall-clock bound: a fixed 4 s failed at 5 s on a host at load
#        average 13-19, where the shim's own 60 spawned sleeps stretch the 6 s stream too. A join can only end when the stream
#        does, so the shim writes log-done after its last line and the refusal must have returned without it (the abandoned
#        walker gets SIGPIPE at its next echo and exits before reaching it); the elapsed seconds stay in the message. Fresh TMPDIR, so no cached stream from an earlier arm
#        stands in for the walk; the shim records that it served the walk.
SHIM="$TMP/shim"; mkdir -p "$SHIM" "$TMP/b21tmp"
REALGIT="$( command -v git )"
cat > "$SHIM/git" <<EOF
#!/bin/sh
for a in "\$@"; do
    if [ "\$a" = --raw ]; then   # the record walk's listing flag (--name-only before lane/history-honesty)
        : > "$SHIM/log-served"
        i=0
        while [ \$i -lt 60 ]; do echo "shim-line \$i" || exit 0; sleep 0.1; i=\$((i+1)); done
        : > "$SHIM/log-done"
        exit 0
    fi
done
exec "$REALGIT" "\$@"
EOF
chmod +x "$SHIM/git"
t0=$( date +%s )
PATH="$SHIM:$PATH" TMPDIR="$TMP/b21tmp" run_trip crawl:30 "$FXG" --no-cache --for=d --max-memory=64M >"$TMP/b21.out" 2>"$TMP/b21.err"; rc=$?
el=$(( $( date +%s ) - t0 ))
if [ ! -e "$SHIM/log-served" ]; then
    no "(B21) premise: the shim never served a git log --name-only — the history walk did not run against it (rc=$rc)"
elif [ "$rc" = 5 ] && grep -q '^ripwire: .*cannot answer from a partial index' "$TMP/b21.err" && [ ! -e "$SHIM/log-done" ]; then
    ok "(B21) --for over a crawl stop refuses in ${el}s while the shim's log still streams: the walk is abandoned, not joined"
else
    no "(B21) rc=$rc elapsed=${el}s stream-finished-before-return=$( [ -e "$SHIM/log-done" ] && echo yes || echo no ) (the shim's log streams for 6 s; a join waits it out) stderr: $( grep '^ripwire:' "$TMP/b21.err" | head -c 200 )"
fi
# (B21b) the same for a stopped include-closure fold: FileGraphStopped unwinds dispatchMainBody, whose historyWalks future joins
#        on the way, so the walk must be abandoned before that destructor runs, not in dispatchMain's catch after it.
#        Same shim, same verdict: the refusal returned while the stream had not finished. Neighbour: --metrics starts the walk too.
#        The fixture has include edges and is a git repo: a fold over no edge never reaches the seam, and an rc=0 here is a FAIL.
FXB="$TMP/b21bfx"; cp -R "$ROOT/test/filegraphstopfix" "$FXB"
( cd "$FXB" && git init -q && git add -A && git -c user.name=t -c user.email=t@example.com commit -qm init ) || no "(B21b) premise: the fixture repo did not build"
for b21verb in --for=helper --metrics; do
    rm -f "$SHIM/log-served" "$SHIM/log-done"; mkdir -p "$TMP/b21btmp$b21verb"
    t0=$( date +%s )
    PATH="$SHIM:$PATH" TMPDIR="$TMP/b21btmp$b21verb" run_trip fold:1 "$FXB" --no-cache "$b21verb" >"$TMP/b21b.out" 2>"$TMP/b21b.err"; rc=$?
    el=$(( $( date +%s ) - t0 ))
    if [ ! -e "$SHIM/log-served" ]; then
        no "(B21b) $b21verb premise: the shim never served a git log --name-only (rc=$rc)"
    elif [ "$rc" = 5 ] && [ ! -s "$TMP/b21b.out" ] && grep -q '^ripwire: .*include-closure fold' "$TMP/b21b.err" && [ ! -e "$SHIM/log-done" ]; then
        ok "(B21b) $b21verb over a stopped fold refuses in ${el}s while the shim's log still streams: the walk is abandoned, not joined"
    else
        no "(B21b) $b21verb rc=$rc elapsed=${el}s stream-finished-before-return=$( [ -e "$SHIM/log-done" ] && echo yes || echo no ) stderr: $( grep '^ripwire:' "$TMP/b21b.err" | head -c 200 )"
    fi
done
# (B16) --query --format=candidates is a report verb, so it refuses a partial index like the rest (pinned: its
#       <candidates> root has no header to carry the cut)
run_trip parse:10 "$FX" --no-cache --query=d_17 --format=candidates >"$TMP/b16.out" 2>"$TMP/b16.err"; rc=$?
if [ "$rc" = 5 ] && [ ! -s "$TMP/b16.out" ] && grep -q '^ripwire: .*--query cannot answer from a partial index' "$TMP/b16.err"; then
    ok "(B16) --query --format=candidates over a partial parse refuses (exit 5, names --query)"
else
    no "(B16) rc=$rc stdout=$( wc -c <"$TMP/b16.out" | tr -d ' ' )B stderr: $( grep '^ripwire:' "$TMP/b16.err" | head -c 250 )"
fi
# (B17) --batch sub-answers carry no memory disclosure, so a batch over a cut index refuses whole (callers:d_17 would
#       otherwise answer "symbol not found" for a symbol in a file the guard never parsed)
printf 'callers:d_17\ngrep:d_17\n' >"$TMP/b17.batch"
run_trip parse:10 "$FX" --no-cache --batch="$TMP/b17.batch" >"$TMP/b17.out" 2>"$TMP/b17.err"; rc=$?
if [ "$rc" = 5 ] && [ ! -s "$TMP/b17.out" ] && grep -q '^ripwire: .*--batch cannot answer from a partial index' "$TMP/b17.err"; then
    ok "(B17) --batch over a partial parse refuses whole (exit 5, empty stdout), never a false 'not found'"
else
    no "(B17) rc=$rc stdout=$( wc -c <"$TMP/b17.out" | tr -d ' ' )B stderr: $( grep '^ripwire:' "$TMP/b17.err" | head -c 250 )"
fi
# (B18) an edit resolves its target against the index: over a cut index it refuses and writes nothing (a same-named
#       definition in an unparsed file would make an ambiguous target read as unique). CLI verb, --edit-plan, MCP tool.
FXE="$TMP/fxe"; cp -R "$FX" "$FXE"; cp "$FXE/a/f00.c" "$TMP/b18.orig"
printf 'int a_00( int x ) { return x + 1; }\n' >"$TMP/b18.body"
run_trip parse:10 "$FXE" --no-cache --replace-symbol-body=a_00 --edit-payload="$TMP/b18.body" >"$TMP/b18.out" 2>"$TMP/b18.err"; rc=$?
if [ "$rc" = 5 ] && [ ! -s "$TMP/b18.out" ] && cmp -s "$FXE/a/f00.c" "$TMP/b18.orig" \
   && grep -q '^ripwire: --replace-symbol-body: .*cannot answer from a partial index' "$TMP/b18.err" && [ "$( grep -c '^ripwire' "$TMP/b18.err" )" = 1 ]; then
    ok "(B18) --replace-symbol-body over a partial parse refuses (exit 5, one line), file byte-unchanged"
else
    no "(B18) rc=$rc stdout=$( wc -c <"$TMP/b18.out" | tr -d ' ' )B unchanged=$( cmp -s "$FXE/a/f00.c" "$TMP/b18.orig" && echo 1 || echo 0 ) stderr: $( grep '^ripwire' "$TMP/b18.err" | head -c 250 )"
fi
mkdir -p "$TMP/b18plan"; cp "$TMP/b18.body" "$TMP/b18plan/body.c"
printf '{"version":1,"edits":[{"op":"replace_symbol_body","target":"a_00","payload":"body.c"}]}\n' >"$TMP/b18plan/plan.json"
run_trip parse:10 "$FXE" --no-cache --edit-plan="$TMP/b18plan/plan.json" --apply >"$TMP/b18b.out" 2>"$TMP/b18b.err"; rc=$?
if [ "$rc" = 5 ] && [ ! -s "$TMP/b18b.out" ] && cmp -s "$FXE/a/f00.c" "$TMP/b18.orig" && grep -q -- '--edit-plan cannot answer from a partial index' "$TMP/b18b.err"; then
    ok "(B18b) --edit-plan --apply over a partial parse refuses (exit 5), nothing written"
else
    no "(B18b) rc=$rc unchanged=$( cmp -s "$FXE/a/f00.c" "$TMP/b18.orig" && echo 1 || echo 0 ) stderr: $( grep '^ripwire' "$TMP/b18b.err" | head -c 250 )"
fi
printf '%s\n' "{\"jsonrpc\":\"2.0\",\"id\":2,\"method\":\"tools/call\",\"params\":{\"name\":\"replace_symbol_body\",\"arguments\":{\"path\":\"$FXE\",\"symbol\":\"a_00\",\"new_body\":\"int a_00( int x ) { return x + 1; }\"}}}" \
    | RIPWIRE_TEST_MEMGUARD=parse:10 mcp_call "$TMP" >"$TMP/b18c.out"
case "$( mcp_field "$TMP/b18c.out" 2 error )" in *"cannot answer from a partial index"*)
        if cmp -s "$FXE/a/f00.c" "$TMP/b18.orig"; then ok "(B18c) MCP replace_symbol_body over a cut index refuses, file byte-unchanged"
        else no "(B18c) refused but the file changed"; fi;;
    *) no "(B18c) id=2 no refusal: $( head -c 300 "$TMP/b18c.out" )";; esac
# (B19) --pin-census writes the resolver census to a file with no header to carry the cut: refused, nothing written
run_trip parse:10 "$FX" --no-cache --pin-census="$TMP/b19.census" >"$TMP/b19.out" 2>"$TMP/b19.err"; rc=$?
if [ "$rc" = 5 ] && [ ! -e "$TMP/b19.census" ] && grep -q '^ripwire: .*--pin-census cannot answer from a partial index' "$TMP/b19.err"; then
    ok "(B19) --pin-census over a partial parse refuses (exit 5), no census file"
else
    no "(B19) rc=$rc census=$( [ -e "$TMP/b19.census" ] && echo written || echo absent ) stderr: $( grep '^ripwire:' "$TMP/b19.err" | head -c 250 )"
fi
# (B20) memory_parsed=K counts the first K slots of the parse's work order, and the order is what the legend says
#       (review CR2): cold, cache misses largest first (z/big.c); every grammar file an ingest-cache hit, path order
#       (a/f00.c); one changed file makes it a miss again and it leads (a/f01.c)
FXO="$TMP/fxo"; mkdir -p "$FXO/a" "$FXO/z"
for i in 0 1 2; do printf 'int a_%s( int x ) { return x; }\n' "$i" >"$FXO/a/f0$i.c"; done
for i in $( seq 1 40 ); do printf 'int z_%s( int x ) { return x + %s; }\n' "$i" "$i"; done >"$FXO/z/big.c"
"$BIN" "$FXO" --cache="$TMP/b20.cache" >/dev/null 2>&1   # a whole run warms the cache (a cut run never writes it)
kept(){ grep -oE '<f p="[^"]*"' "$1" | tr '\n' ' '; }
run_trip parse:1 "$FXO" --no-cache >"$TMP/b20a.out" 2>/dev/null
run_trip parse:1 "$FXO" --cache="$TMP/b20.cache" >"$TMP/b20b.out" 2>/dev/null
printf 'int a_1( int x ) { return x * 2; }\n' >"$FXO/a/f01.c"
run_trip parse:1 "$FXO" --cache="$TMP/b20.cache" >"$TMP/b20c.out" 2>/dev/null
if [ "$( kept "$TMP/b20a.out" )" = '<f p="z/big.c" ' ] && [ "$( kept "$TMP/b20b.out" )" = '<f p="a/f00.c" ' ] \
   && [ "$( kept "$TMP/b20c.out" )" = '<f p="a/f01.c" ' ]; then
    ok "(B20) parse:1 keeps the largest miss cold, the first path when all hit, and the one changed file when it misses"
else
    no "(B20) cold='$( kept "$TMP/b20a.out" )' warm='$( kept "$TMP/b20b.out" )' one-miss='$( kept "$TMP/b20c.out" )'"
fi
# (B14) a workspace checks the hard line after EACH root (review CR3). hard:1 makes the FIRST hard-line reading of the
#       run read as over — a real footprint reading is timing-dependent (on a slow runner the 5 s soft line cuts root 1
#       first and the hard line is only crossed after the merge). With the per-root check that first reading is the
#       one after root 1; without it, it is the post-merge one, whose line names "the ingest" alone. Root 2 is never
#       ingested: each root's whole ingest writes its own cache blob under TMPDIR, so exactly one blob exists afterwards.
mkdir -p "$TMP/b14r1" "$TMP/b14r2" "$TMP/b14tmp"
printf 'int one( void ) { return 1; }\n' >"$TMP/b14r1/a.c"; printf 'int two( void ) { return 2; }\n' >"$TMP/b14r2/b.c"
TMPDIR="$TMP/b14tmp" RIPWIRE_TEST_MEMGUARD=hard:1 "$BIN" "$TMP/b14r1" "$TMP/b14r2" >"$TMP/b14.out" 2>"$TMP/b14.err"; rc=$?
blobs="$( find "$TMP/b14tmp" -type f -name 'ripwire-*.bin' | wc -l | tr -d ' ' )"
if [ "$rc" = 5 ] && [ ! -s "$TMP/b14.out" ] && grep -q '^ripwire: memory limit reached during the ingest of workspace root 1 of 2 (b14r1)' "$TMP/b14.err" \
   && [ "$( grep -c '^ripwire:' "$TMP/b14.err" )" = 1 ] && [ "$blobs" = 1 ]; then
    ok "(B14) a two-root workspace over the hard line stops after root 1 of 2 (exit 5, one line), root 2 never ingested"
else
    no "(B14) rc=$rc cache_blobs=$blobs (want 1) stderr: $( grep '^ripwire:' "$TMP/b14.err" | head -c 250 )"
fi
# (B15) the JSON map header of a cut ingest carries the floor marker (review CR4)
run_trip parse:10 "$FX" --no-cache --json >"$TMP/b15.out" 2>/dev/null; rc=$?
if [ "$rc" = 0 ] && grep -q '"counts_floor":true' "$TMP/b15.out" && grep -q '"memory_stop":"parse"' "$TMP/b15.out" \
   && python3 -c 'import json,sys; json.load(open(sys.argv[1]))' "$TMP/b15.out" 2>/dev/null; then
    ok "(B15) --json over a partial parse: counts_floor:true beside memory_stop, valid JSON"
else
    no "(B15) rc=$rc head: $( head -c 250 "$TMP/b15.out" )"
fi
"$BIN" "$FX" --no-cache --json >"$TMP/b15b.out" 2>/dev/null
if grep -q '"counts_floor"\|"memory_' "$TMP/b15b.out"; then
    no "(B15b) a normal --json map carries counts_floor/memory_"
else
    ok "(B15b) a normal --json map carries neither counts_floor nor memory_*"
fi

# (B22) #387: --quality-delta=A..B reads the hard line between its own phases. It dispatches before main()'s working-tree
#       ingest, so its only hard-line readings are its own, in order: after the base commit's ingest, before its graph
#       (hard:1); after the base graph (hard:2); after the base snapshot, before the base is released (hard:3); after the
#       release (hard:4); after the target commit's ingest (hard:5) and its graph (hard:6). Each stop is exit 5, no stdout,
#       one line naming the phase. RIPWIRE_CACHE_STATS prints one line per ingest, so the count says which commits were
#       ingested: hard:4 stopping with ONE ingest is the proof that the base is scored and released before the target is
#       extracted. hard:7 is past the last reading and must change nothing. RED on 0.6.7: its first reading is after the
#       working-tree ingest.
QR="$TMP/qr"; cp -R "$FX" "$QR"
git -C "$QR" init -q && git -C "$QR" add -A && git -C "$QR" -c user.name=t -c user.email=t@example.com commit -qm base
printf 'int a_extra( int x ) { return a_00( x ) + a_01( x ); }\n' >"$QR/a/extra.c"
git -C "$QR" add -A && git -C "$QR" -c user.name=t -c user.email=t@example.com commit -qm target
mkdir -p "$TMP/qrtmp"
# QD-PAIR-BASE-CACHE: the base side is cached by sha under $TMPDIR/ripwire. These arms pin the base-MISS ladder (the base is
# ingested, graphed, scored and released here), so every run first removes the qbase blobs the previous run wrote; the
# base-HIT ladder is pinned by (B22h)/(B23h) below.
qr_dropbase(){ find "$TMP/qrtmp" -type f -name 'ripwire-qbase-*' -exec rm -f {} + 2>/dev/null; return 0; }
qr_hit(){ ( cd "$QR" && TMPDIR="$TMP/qrtmp" RIPWIRE_CACHE_STATS=1 RIPWIRE_TEST_MEMGUARD="$1" "$BIN" . --quality-delta=HEAD~1..HEAD >"$TMP/b22.out" 2>"$TMP/b22.err" ); }
qr_run(){ qr_dropbase; qr_hit "$1"; }
qr_dropbase; ( cd "$QR" && TMPDIR="$TMP/qrtmp" "$BIN" . --quality-delta=HEAD~1..HEAD >"$TMP/b22ref.out" 2>/dev/null ); refRc=$?
for want in "1|ingest of the base commit|1" "2|graph of the base commit|1" "3|snapshot of the base commit|1" \
            "4|base commit's snapshot, with its index released|1" "5|ingest of the target commit|2" "6|graph of the target commit|2"; do
    n="${want%%|*}"; rest="${want#*|}"; phase="${rest%|*}"; ingests="${rest##*|}"
    qr_run "hard:$n"; rc=$?
    got="$( grep -c '^ripwire: cache-stats ' "$TMP/b22.err" )"
    if [ "$rc" = 5 ] && [ ! -s "$TMP/b22.out" ] && grep -q "^ripwire: memory limit reached during the $phase (limit " "$TMP/b22.err" \
       && [ "$( grep -c '^ripwire: [^c]' "$TMP/b22.err" )" = 1 ] && [ "$got" = "$ingests" ]; then
        ok "(B22) hard:$n stops the range form after the $phase (exit 5, one line, $got ingest(s))"
    else
        no "(B22) hard:$n rc=$rc stdout=$( wc -c <"$TMP/b22.out" | tr -d ' ' )B ingests=$got (want $ingests) stderr: $( grep '^ripwire: [^c]' "$TMP/b22.err" | head -c 250 )"
    fi
done
qr_run "hard:7"; rc=$?
if [ "$rc" = "$refRc" ] && [ -s "$TMP/b22ref.out" ] && cmp -s "$TMP/b22.out" "$TMP/b22ref.out" && [ "$( grep -c '^ripwire: cache-stats ' "$TMP/b22.err" )" = 2 ]; then
    ok "(B22) hard:7, past the range form's six readings, answers byte-identically to no seam (rc=$rc)"
else
    no "(B22) hard:7 rc=$rc (want $refRc) or its answer differs from the unseamed run"
fi
# (B23) #387: a commit ingest the memory guard cut is never scored. Until qd-memory-degrade the range form refused here
#       (exit 5, one line, no stdout). BY-DESIGN BREAK (qd-memory-degrade, owner decision 4, disclosed in CHANGELOG): the
#       cut tree is released unscored and BOTH commits' changed files answer the kinds that need only them — one cut
#       ingest + two changed-file ingests, a degraded header (ingest_scope="changed-files", memory_stop= naming the stop),
#       exit 2 if a row gates else 6, and no row names a file outside the diff (a/extra.c). test/qddegradecheck.sh pins
#       the degraded answer's contents; this arm pins that nothing of the cut full tree reaches it. Cache-stats lines: 2 —
#       the cut base ingest and the target's changed files; the base's changed-file set is EMPTY (a/extra.c is an add),
#       and an ingest that parses nothing prints no cache-stats line.
for trip in parse:3 crawl:20; do
    qr_run "$trip"; rc=$?
    gt="$( sed -n 's/.*<quality-delta [^>]* gating="\([0-9]*\)".*/\1/p' "$TMP/b22.out" | head -n 1 )"
    want=6; [ -n "$gt" ] && [ "$gt" -gt 0 ] && want=2
    outside="$( grep -o ' p="[^"]*"' "$TMP/b22.out" | grep -vc ' p="a/extra\.c:' )"
    if [ -n "$gt" ] && [ "$rc" = "$want" ] && grep -q '<quality-delta [^>]* ingest_scope="changed-files"' "$TMP/b22.out" \
       && grep -q "<quality-delta [^>]* memory_stop=\"${trip%%:*}\"" "$TMP/b22.out" && [ "$outside" = 0 ] \
       && [ "$( grep -c '^ripwire: cache-stats ' "$TMP/b22.err" )" = 2 ] && [ "$( grep -c '^ripwire: memory limit ' "$TMP/b22.err" )" = 1 ] \
       && grep -q "^ripwire: memory limit .*stopped the ${trip%%:*} of the base commit" "$TMP/b22.err"; then
        ok "(B23) $trip cuts the base commit's ingest: the cut tree is never scored — the changed files answer (exit $rc, degraded header naming the base's stop)"
    else
        no "(B23) $trip rc=$rc (want $want) gating=$gt rows-outside-the-diff=$outside ingests=$( grep -c '^ripwire: cache-stats ' "$TMP/b22.err" ) stderr: $( grep '^ripwire: [^c]' "$TMP/b22.err" | head -c 250 )"
    fi
done
# (B22h) QD-PAIR-BASE-CACHE: on a base-cache HIT there is no base ingest, graph or snapshot to read after, so the range form's
#       readings are: after the cached base is in hand (hard:1, the "released" reading, no ingest yet), after the target's
#       ingest (hard:2) and its graph (hard:3); hard:4 is past them and must change nothing. Every stop is still exit 5,
#       no stdout, one line. Premise: the unseamed run before the arms wrote exactly one qbase blob, and the arms read it
#       (a missing blob would make this a miss ladder again — counted, and zero FAILS).
qr_dropbase; qr_hit ""; hitRefRc=$?
hitblobs="$( find "$TMP/qrtmp" -type f -name 'ripwire-qbase-*' | grep -vc '\.tmp\.' )"
if [ "$hitblobs" = 1 ] && [ "$hitRefRc" = "$refRc" ] && cmp -s "$TMP/b22.out" "$TMP/b22ref.out"; then
    ok "(B22h) premise: the unseamed run wrote one qbase blob and answers as the miss run did"
    for want in "1|base commit's snapshot, with its index released|0" "2|ingest of the target commit|1" "3|graph of the target commit|1"; do
        n="${want%%|*}"; rest="${want#*|}"; phase="${rest%|*}"; ingests="${rest##*|}"
        qr_hit "hard:$n"; rc=$?
        got="$( grep -c '^ripwire: cache-stats ' "$TMP/b22.err" )"
        if [ "$rc" = 5 ] && [ ! -s "$TMP/b22.out" ] && grep -q "^ripwire: memory limit reached during the $phase (limit " "$TMP/b22.err" \
           && [ "$( grep -c '^ripwire: [^c]' "$TMP/b22.err" )" = 1 ] && [ "$got" = "$ingests" ]; then
            ok "(B22h) base-cache hit: hard:$n stops the range form after the $phase (exit 5, one line, $got ingest(s))"
        else
            no "(B22h) hard:$n rc=$rc stdout=$( wc -c <"$TMP/b22.out" | tr -d ' ' )B ingests=$got (want $ingests) stderr: $( grep '^ripwire: [^c]' "$TMP/b22.err" | head -c 250 )"
        fi
    done
    qr_hit "hard:4"; rc=$?
    if [ "$rc" = "$refRc" ] && cmp -s "$TMP/b22.out" "$TMP/b22ref.out" && [ "$( grep -c '^ripwire: cache-stats ' "$TMP/b22.err" )" = 1 ]; then
        ok "(B22h) base-cache hit: hard:4, past its three readings, answers byte-identically to the miss run (rc=$rc, one ingest)"
    else
        no "(B22h) hard:4 rc=$rc (want $refRc) ingests=$( grep -c '^ripwire: cache-stats ' "$TMP/b22.err" ) or its answer differs from the unseamed run"
    fi
    # (B23h) a guard stop in the TARGET's full tree on a base-cache hit still degrades to the changed files, naming the target's stop
    for trip in parse:3 crawl:20; do
        qr_hit "$trip"; rc=$?
        gt="$( sed -n 's/.*<quality-delta [^>]* gating="\([0-9]*\)".*/\1/p' "$TMP/b22.out" | head -n 1 )"
        want=6; [ -n "$gt" ] && [ "$gt" -gt 0 ] && want=2
        outside="$( grep -o ' p="[^"]*"' "$TMP/b22.out" | grep -vc ' p="a/extra\.c:' )"
        if [ -n "$gt" ] && [ "$rc" = "$want" ] && grep -q '<quality-delta [^>]* ingest_scope="changed-files"' "$TMP/b22.out" \
           && grep -q "<quality-delta [^>]* memory_stop=\"${trip%%:*}\"" "$TMP/b22.out" && [ "$outside" = 0 ] \
           && [ "$( grep -c '^ripwire: memory limit ' "$TMP/b22.err" )" = 1 ] \
           && grep -q "^ripwire: memory limit .*stopped the ${trip%%:*} of the target commit" "$TMP/b22.err"; then
            ok "(B23h) base-cache hit: $trip cuts the target's ingest: the changed files answer (exit $rc, degraded header naming the target's stop)"
        else
            no "(B23h) $trip rc=$rc (want $want) gating=$gt rows-outside-the-diff=$outside stderr: $( grep '^ripwire: [^c]' "$TMP/b22.err" | head -c 250 )"
        fi
    done
else
    no "(B22h) premise: qbase blobs after the unseamed run=$hitblobs (want 1), rc=$hitRefRc (want $refRc), or its answer differs from the miss run"
fi
# (B23 twin, rule 4) the refusal still holds when even the changed files are cut: crawl:1 trips every ingest at its first
#       crawl entry, so the target's changed-file ingest (a/, a/extra.c) is cut too — exit 5, no stdout, ONE line naming
#       the stop, that the verb cannot answer from a partial index, and that the changed files were tried.
qr_run "crawl:1"; rc=$?
if [ "$rc" = 5 ] && [ ! -s "$TMP/b22.out" ] && grep -q '^ripwire: the memory guard stopped the .*; --quality-delta=A..B cannot answer from a partial index' "$TMP/b22.err" \
   && grep -q 'changed files' "$TMP/b22.err" && [ "$( grep -c '^ripwire: [^c]' "$TMP/b22.err" )" = 1 ]; then
    ok "(B23) crawl:1 cuts the changed files too: the range form refuses (exit 5, one line naming the stop and the changed-files attempt)"
else
    no "(B23) crawl:1 rc=$rc stdout=$( wc -c <"$TMP/b22.out" | tr -d ' ' )B stderr: $( grep '^ripwire: [^c]' "$TMP/b22.err" | head -c 250 )"
fi

# (B11) a verb's non-zero verdict from a partial ingest still gets the line; --html and --index-out never pass silently
run_trip crawl:30 "$FX" --no-cache --html >/dev/null 2>"$TMP/b11.err"; rc=$?
if [ "$rc" = 5 ] && grep -q '^ripwire: .*--html cannot answer from a partial index' "$TMP/b11.err"; then
    ok "(B11) --html over a partial ingest refuses (exit 5, names --html)"
else
    no "(B11) rc=$rc stderr: $( grep '^ripwire:' "$TMP/b11.err" | head -c 200 )"
fi
run_trip parse:10 "$FX" --no-cache --index-out="$TMP/idx" >/dev/null 2>"$TMP/b11b.err"; rc=$?
if [ "$rc" = 5 ] && grep -q '^ripwire: the memory guard stopped an ingest this answer depends on' "$TMP/b11b.err"; then
    ok "(B11b) --index-out over a cut parse: rc=$rc and the memory line (not only 'failed to write')"
else
    no "(B11b) rc=$rc stderr: $( grep '^ripwire:' "$TMP/b11b.err" | head -c 250 )"
fi

# (B12) CONTRACT CHANGE (PARSE-POOL-MEM, owner 12-06, option b "soft target with one worker"): an explicit --max-memory
#       below the machine's own limit (65% of RAM or the cgroup's memory.max) is a TARGET at the parse line. A real reading
#       past it no longer stops the parse: the other workers finish the file they hold, one worker parses the rest, one
#       stderr line says so, and the answer is the unconstrained run's bytes. The machine's limit still stops a runaway
#       (B2/B26: the parse seam is that backstop). Until 12-06 this arm pinned the stop; the history below is that arm's.
# (B12, before) a REAL parse stop keeps what it parsed (review D1). eager:1 only drops the 5 s time gate — the footprint reading,
#       the parse line and the cut rule are the real ones. The big files sort LAST (z/), and the parse order is largest
#       first, so a rule that kept a prefix of the SORTED list would keep nothing here (rc 5, "nothing built"); the
#       claimed-prefix rule keeps the z/ files it parsed. The line crossed is named: the parse line, half the limit.
#   HEADROOM (0.6.6): a plain build runs at the 64M floor, not 128M. Measured on a 10-core macOS host, with the pool size forced to
#       3/4/10/16 workers and each run foreground and under `taskpolicy -b`: this fixture's footprint roughly DOUBLES
#       between the parse stop and the graph build (the parsed facts are merged, then graphed), so the post-stop peak is
#       about the limit minus what does not double (the process base and the trees in flight at the stop): a headroom
#       that does NOT scale with the limit. Raising limit and fixture together (256M + twice the z/ files) keeps
#       that ratio and measured WORSE (1/6 under taskpolicy -b at 10 workers, against 1/4 at 128M); the floor gives the
#       fixed headroom the largest share (10 workers 7/7 fg+bg; 3 and 16 workers 7/7 each). One shape stays marginal (4
#       workers under taskpolicy -b: 5 of 11 attempts), so an attempt that ends on the REAL hard line after its parse stop (rc 5,
#       "memory limit reached during the <phase>"), or that never reaches the parse line (rc 0, no memory_stop=), is an
#       ENVIRONMENT outcome, not the property: it is re-run, up to 6 attempts, and the arm passes only on an attempt that
#       shows the whole property. Anything else fails at once — the D1 shape (rc 5, "before anything was built"), a stop
#       that keeps no z/ file, a wrong line. Six environment outcomes in a row fail too: the arm never passes blind.
# FIXTURE, $EG12 (CI-FLAKES, 2026-10-27; this arm used to share $EG with B8). The headroom above was real but its margin
#       was thin and the arm's own attempt loop could not absorb a runner that moved it: on $EG (z/ functions that CALL
#       each other, 1500 per file) the OS peak footprint (`/usr/bin/time -l`, an upper bound on the hard-line reading, which
#       is taken between phases) was 62.9-66.7 MB of the 67.1 MB limit over 10 runs foreground and 10 under `taskpolicy -b`
#       (10-core macOS, plain build), and the arm stopped passing at ~1.6x the z/ function count (rc 5 at 2400 per file),
#       because the call edges are what grows between the parse stop and the graph build. PR #443 run 40408050413 attempt
#       1 (macOS plain shard 1) failed B12/B12b with "memory limit reached during the ingest (limit 64M, from
#       --max-memory)" even after the loop; that runner's shift was NOT reproduced here (20/20 passes on both fixtures
#       under 8 concurrent cold parses), so the fix widens the margin rather than naming the runner's cause. B12 does not
#       need call edges: it needs the parse line (half the limit) crossed by a REAL reading, big files sorting last and
#       parsing first, and an answer after the stop. $EG12 keeps the shape (320 small a-h files, 80 big z/ files of 1500
#       functions each) but the z/ functions CALL nothing: the same 10 files are parsed at the stop and the peak footprint
#       is 35.4-40.4 MB (53-60 % of the limit, 40 runs incl. loaded), and it still passes at 2400 functions per file.
#       $EG, and B8's need for an unguarded peak far over the limit, are unchanged.
# CI-FLAKES FIX1 (2026-10-27): the call-free $EG12 of the first fix was still shaped like $EG -- the stop is reached by what the
#       parse RETAINS (~26 MB of facts) -- and that shape depends on the worker count. Reproduced with the pool forced to W
#       workers (a DYLD_INTERPOSE shim on std::thread::hardware_concurrency, Release and plain builds, 10-core host): W=10/16
#       stop after 10-20 files and end under the hard line; W=3 (the macOS runner: CI run 40439389312, macos-26 Release shard
#       4/4, "34 of them parsed", the stop line and THEN rc 5 "memory limit reached during the graph build") needs 33-34 files
#       to reach the parse line, because three in-flight trees are a small share of 32 MB, so nearly all of it is facts, and
#       the graph build roughly doubles facts: 2/3 runs at W=3 and W=4 ended on the hard line (rc 5, "none" parsed), and
#       the six-attempt loop could not help because the runner repeats the outcome. The fixture's size is therefore not one
#       number: a few big files whose TREES carry the footprint (a function whose body is one C array of N elements is one
#       def and no calls, so it is almost all tree and almost no facts) reach the parse line from the workers in flight, W x tree, and leave little
#       to double. How much one tree weighs against 32 MB is the pool's business, so the arm walks a short ladder of element
#       counts by outcome (rc 0 with no stop = too light, go up; the hard line after the stop = too heavy, go down) and
#       passes on the first rung that shows the whole property. Measured, Release, workers forced to 3/4/6/10/16: 9000 elements
#       -> rc 0 with the stop at W=3,4,6,10,16 (2 of 2 each); 14000 -> the same; 20000 -> rc 5 at W=10 and 16 and
#       4000 -> no stop at W=3,4 (so the ladder is not decoration).
EG12="$TMP/eg12"
mkeg12(){   # mkeg12 ELEMENTS: 320 small a-h files + 40 z/ files of 4 array-holding functions each (no calls)
    rm -rf "$EG12"; mkdir -p "$EG12"
    python3 - "$EG12" "$1" <<'PY3'
import os, sys
root, n = sys.argv[1], int( sys.argv[2] )
for d in "abcdefgh":
    os.makedirs( os.path.join( root, d ), exist_ok=True )
    for f in range( 40 ):
        open( os.path.join( root, d, "f%02d.c" % f ), "w" ).write( "int %s_%d(int x){ return x; }\n" % ( d, f ) )
os.makedirs( os.path.join( root, "z" ), exist_ok=True )
for f in range( 40 ):
    open( os.path.join( root, "z", "big%02d.c" % f ), "w" ).write(
        "".join( "int z%d_%d(int x){ int a[] = {%s}; return x; }\n" % ( f, k, ",".join( [ "1" ] * n ) ) for k in range( 4 ) ) )
PY3
}
# ASan quarantine inflates the footprint past the hard line before the soft parse stop is visible (review G1:
#   peak 498 MB under ASan vs 82 MB plain); a plain binary ignores the option. A sanitizer build keeps 128M: its runtime
#   carries a fixed footprint of its own that does not double after the stop (measured with llvm@22 ASan: 64M ends on
#   the hard line during the ingest 3/3, 128M passes), which is the headroom the floor buys a plain build.
B12LIM=64M
LC_ALL=C grep -q -a '__asan_init' "$BIN" 2>/dev/null && B12LIM=128M
b12="" b12env="" b12lad=( 2500 4000 6000 9000 14000 ) b12i=3 b12lo=0 b12hi=4 b12trail=""
LC_ALL=C grep -q -a '__asan_init' "$BIN" 2>/dev/null && b12lad=( 5000 8000 12000 18000 28000 )
for attempt in 1 2 3 4 5 6 7 8; do
    mkeg12 "${b12lad[$b12i]}"
    # RIPWIRE_MEM_BUDGET_MB=0: this arm is the parse line's cut rule. The allocator line (memceiling.h, on by default at the same
    # limit) refuses the moment the trees in flight pass the limit, before any file completes, so it would decide the run instead.
    ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}quarantine_size_mb=0" RIPWIRE_MEM_BUDGET_MB=0 RIPWIRE_TEST_MEMGUARD=eager:1 "$BIN" "$EG12" --no-cache --max-memory=$B12LIM --top-k=3 >"$TMP/b12.out" 2>"$TMP/b12.err"; rc=$?
    hdr="$( grep -oE '<!-- files=[^>]*-->' "$TMP/b12.out" | head -1 )"
    b12passed=0; grep -q "^ripwire: passed half the $B12LIM limit at " "$TMP/b12.err" && b12passed=1
    b12trail="$b12trail [${b12lad[$b12i]} elems: rc=$rc passed_line=$b12passed]"
    if [ "$rc" = 0 ] && [ "$b12passed" = 1 ] && ! grep -q 'memory_stop=' "$TMP/b12.out"; then
        # the answer is the unconstrained one: same fixture, same readings, the machine's own limit (the overshoot's
        # memory_peak=/memory_limit= disclosure, when a real peak passed the target, is the one difference allowed)
        ASAN_OPTIONS="${ASAN_OPTIONS:+$ASAN_OPTIONS:}quarantine_size_mb=0" RIPWIRE_MEM_BUDGET_MB=0 RIPWIRE_TEST_MEMGUARD=eager:1 "$BIN" "$EG12" --no-cache --top-k=3 >"$TMP/b12u.out" 2>/dev/null
        if cmp -s <( sed 's/ memory_peak=[0-9]*M memory_limit=[0-9]*M//' "$TMP/b12.out" ) "$TMP/b12u.out"; then
            b12=pass; break
        fi
        break                    # finished but answered something else: the soft target changed the ANSWER — fails at once
    fi
    if [ "$rc" = 5 ] && grep -q '^ripwire: memory limit reached during the ' "$TMP/b12.err" && ! grep -q 'before anything was built' "$TMP/b12.err"; then
        b12hi=$(( b12i - 1 ))   # too heavy: past the parse line on one worker the run still reached the hard line; lighter trees
    elif [ "$rc" = 0 ] && [ "$b12passed" = 0 ] && ! grep -q 'memory_stop=' "$TMP/b12.out"; then
        b12lo=$(( b12i + 1 ))   # too light: the parse line was never crossed; heavier trees
    else
        break                    # anything else (a parse STOP under an explicit limit, a wrong line) fails at once
    fi
    if [ "$b12lo" -gt "$b12hi" ]; then b12lo=0; b12hi=4; fi   # the window closed on a noisy reading: walk the ladder again
    b12i=$(( ( b12lo + b12hi ) / 2 ))
done
[ "$b12" != pass ] && [ -n "$b12trail" ] && b12env="$b12trail"
[ -n "$b12env" ] && [ "$b12" = pass ] && printf '  ..    (B12) ladder:%s\n' "$b12trail"
# a red here must say WHAT the runner measured, in the FAIL line itself (CI run 40439389312 showed only failure-shaped lines,
# so a separate diagnostic line never reached the log): the rungs tried, and the unguarded OS peak of the last rung (macOS `time -l`)
b12diag=""
if [ "$b12" != pass ] && [ -x /usr/bin/time ]; then
    b12diag=" unguarded: $( RIPWIRE_TEST_MEMGUARD=eager:1 /usr/bin/time -l "$BIN" "$EG12" --no-cache --max-memory=4G --top-k=3 2>&1 >/dev/null | grep -E 'peak memory footprint|maximum resident' | tr -s ' ' | tr '\n' ';' )"
fi
if [ "$b12" = pass ]; then
    ok "(B12) a real crossing of the parse line under an explicit --max-memory=$B12LIM (eager readings) does not stop the parse: it finishes on one worker and answers the unconstrained run's bytes (attempt $attempt)"
else
    no "(B12) rc=$rc header: $hdr stderr: $( grep '^ripwire:' "$TMP/b12.err" | head -c 200 ) rungs:$b12trail$b12diag"
fi
if [ "$b12" = pass ] && [ "$( grep -c '^ripwire: passed half the ' "$TMP/b12.err" )" = 1 ] \
   && grep -qE "^ripwire: passed half the $B12LIM limit at [0-9]+M; going on with one worker, answer complete \(the ([0-9]+\.[0-9]G|[0-9]+M) default still stops a runaway\)$" "$TMP/b12.err" \
   && ! grep -q '^ripwire: the memory guard stopped' "$TMP/b12.err"; then
    ok "(B12b) one stderr line names the limit, the footprint that passed half of it, that the parse went on with one worker, and the default that still stops a runaway; no stop line"
else
    no "(B12b) stderr: $( grep '^ripwire:' "$TMP/b12.err" | head -c 250 )"
fi
# (B12c) owner 12-07: the default that still stops a runaway is spelled for reading — from 1024 MiB on in GiB with one
#        decimal ("10.4G" on a 16 GiB machine), below that in whole MiB. The default is machine-derived, so this host shows
#        one side of the switch; test/sizespelling_unit.cpp (arm S) pins both. RED on the build that printed "10650M".
b12def="$( sed -nE 's/^ripwire: passed half the .* \(the ([^ ]+) default still stops a runaway\)$/\1/p' "$TMP/b12.err" | head -1 )"
case "$b12def" in
    [1-9]*.[0-9]G) case "${b12def%G}" in *[!0-9.]*|*.*.*) b12ok=0;; *) b12ok=1;; esac;;
    [1-9]*M)       case "${b12def%M}" in *[!0-9]*) b12ok=0;; *) [ "${b12def%M}" -lt 1024 ] && b12ok=1 || b12ok=0;; esac;;
    *)             b12ok=0;;
esac
if [ "$b12ok" = 1 ]; then
    ok "(B12c) the default is spelled for reading: '$b12def' (1024 MiB and up as G with one decimal, below that whole MiB)"
else
    no "(B12c) the default read '${b12def:-<no narrowed line seen>}': want N.NG from 1024 MiB on, NNNM below it"
fi

# (B24) #387: in a cgroup v2 leaf with a finite memory.max, the guard reads the leaf's unreclaimable charge as well as this
#       process's resident set, because the OOM killer acts on the leaf. A sibling process in the same leaf holds 320 MiB
#       of anonymous memory, so the leaf is past a 256M limit while ripwire's own resident set is far under it: the hard
#       line stops the run (exit 5). Then the same leaf holds 320 MiB of page cache instead, which the kernel can drop:
#       the run answers (exit 0). RED on 0.6.7 for the first half (statm only: exit 0).
#   ISOLATION. The arm runs in a cgroup of its own, a 1 GiB leaf holding nothing but this arm's processes, so another
#       gate's charge cannot decide it and its 320 MiB cannot count against another gate's leaf. Two ways to get one:
#       a child of this shell's parent cgroup, when that parent is delegated to this user (cgroup.procs writable, the
#       memory controller in its cgroup.subtree_control), or a `systemd-run --user --scope` with MemoryMax. Anywhere
#       else (most CI runners, a container without a delegated cgroup, macOS) the arm SKIPs by name.
b24_body="$TMP/b24body.sh"
cat >"$b24_body" <<'B24'
set -u
BIN="$1"; FX="$2"; W="$3"; fail=0
ok(){ printf '  PASS  %s\n' "$*"; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
cg="/sys/fs/cgroup$( sed -n 's/^0:://p' /proc/self/cgroup | head -1 )"; cg="${cg%/}"
max="$( cat "$cg/memory.max" 2>/dev/null )"; cur0="$( cat "$cg/memory.current" 2>/dev/null )"
if ! printf '%s' "$max" | grep -qE '^[0-9]+$' || ! printf '%s' "$cur0" | grep -qE '^[0-9]+$' || [ "$cur0" -ge $(( 64 * 1024 * 1024 )) ]; then
    no "(B24) premise: the isolated leaf $cg has no finite memory.max ($max) or is not empty enough (memory.current=$cur0)"
    exit 1
fi
cg_stat(){ awk -v k="$1" '$1==k { print $2 }' "$cg/memory.stat"; }
python3 -c 'import sys, time
b = bytes( range( 256 ) ) * ( 320 * 4096 )
sys.stdout.write( "held\n" ); sys.stdout.flush(); time.sleep( 120 )' >"$W/b24.hold" &
holder=$!
trap 'kill "$holder" 2>/dev/null' EXIT
for _ in $( seq 1 100 ); do grep -q held "$W/b24.hold" 2>/dev/null && break; sleep 0.1; done
cur1="$( cat "$cg/memory.current" )"
"$BIN" "$FX" --no-cache --max-memory=256M >"$W/b24a.out" 2>"$W/b24a.err"; rc=$?
kill "$holder" 2>/dev/null; wait "$holder" 2>/dev/null
if [ $(( cur1 - cur0 )) -lt $(( 300 * 1024 * 1024 )) ]; then
    no "(B24) premise: the sibling's 320 MiB did not reach the leaf's memory.current (grew $(( ( cur1 - cur0 ) / 1048576 )) MiB) — the arm proves nothing"
elif [ "$rc" = 5 ] && [ ! -s "$W/b24a.out" ] && grep -q '^ripwire: memory limit reached during the ingest (limit 256M, from --max-memory)' "$W/b24a.err"; then
    ok "(B24) an isolated leaf holding 320 MiB of anonymous memory beside ripwire is over a 256M limit: exit 5 at the hard line"
else
    no "(B24) leaf +$(( ( cur1 - cur0 ) / 1048576 )) MiB anonymous, --max-memory=256M: rc=$rc stderr: $( grep '^ripwire:' "$W/b24a.err" | head -c 200 )"
fi
reclaim0=$(( $( cg_stat file ) - $( cg_stat shmem ) ))
dd if=/dev/zero of="$W/b24.cache" bs=1M count=320 2>/dev/null && cat "$W/b24.cache" >/dev/null
reclaim1=$(( $( cg_stat file ) - $( cg_stat shmem ) ))
cur2="$( cat "$cg/memory.current" )"
"$BIN" "$FX" --no-cache --max-memory=256M >"$W/b24b.out" 2>"$W/b24b.err"; rc=$?
rm -f "$W/b24.cache"
if [ $(( reclaim1 - reclaim0 )) -lt $(( 200 * 1024 * 1024 )) ]; then
    printf '  SKIP  (B24) the 320 MiB file did not stay in the leaf'"'"'s reclaimable page cache (file - shmem grew %s MiB): its filesystem is not charged here\n' "$(( ( reclaim1 - reclaim0 ) / 1048576 ))"
elif [ "$cur2" -le $(( 256 * 1024 * 1024 )) ]; then
    printf '  SKIP  (B24) the leaf charge with the page cache held is %s MiB, not above the 256M limit: a guard counting page cache would not be caught\n' "$(( cur2 / 1048576 ))"
elif [ "$rc" = 0 ] && [ -s "$W/b24b.out" ] && ! grep -q '^ripwire: memory' "$W/b24b.err"; then
    ok "(B24) the same leaf holding $(( ( reclaim1 - reclaim0 ) / 1048576 )) MiB of reclaimable page cache is not over the limit: the run answers"
else
    no "(B24) reclaimable page cache counted against the limit: rc=$rc stderr: $( grep '^ripwire:' "$W/b24b.err" | head -c 200 )"
fi
exit "$fail"
B24
b24_how="" b24_cg=""
b24_own="$( sed -n 's/^0:://p' /proc/self/cgroup 2>/dev/null | head -1 )"
if [ -n "$b24_own" ] && [ "$b24_own" != "/" ] && command -v python3 >/dev/null 2>&1; then
    b24_parent="/sys/fs/cgroup${b24_own%/*}"
    if [ -w "$b24_parent/cgroup.procs" ] && grep -qw memory "$b24_parent/cgroup.subtree_control" 2>/dev/null \
       && mkdir "$b24_parent/ripwire-memguardcheck-$$" 2>/dev/null; then
        b24_cg="$b24_parent/ripwire-memguardcheck-$$"
        if echo $(( 1024 * 1024 * 1024 )) >"$b24_cg/memory.max" 2>/dev/null; then
            b24_how="delegated child cgroup $b24_cg"
        else
            rmdir "$b24_cg" 2>/dev/null; b24_cg=""
        fi
    fi
    if [ -z "$b24_how" ] && command -v systemd-run >/dev/null 2>&1 && systemd-run --user --scope --quiet true >/dev/null 2>&1; then
        b24_how="systemd-run --user --scope"
    fi
fi
mkdir -p "$TMP/b24"
if [ -n "$b24_cg" ]; then
    ( echo "$BASHPID" >"$b24_cg/cgroup.procs" 2>/dev/null || { printf '  FAIL  (B24) could not move into %s\n' "$b24_cg"; exit 1; }
      exec bash "$b24_body" "$BIN" "$FX" "$TMP/b24" ) || fail=1
    rmdir "$b24_cg" 2>/dev/null || no "(B24) the arm's cgroup $b24_cg was left behind"
elif [ -n "$b24_how" ]; then
    systemd-run --user --scope --quiet -p MemoryMax=1G -p MemorySwapMax=0 -- bash "$b24_body" "$BIN" "$FX" "$TMP/b24" || fail=1
else
    printf '  SKIP  (B24) no isolated cgroup v2 leaf to run in: neither a delegated parent cgroup (cgroup.procs writable, memory in cgroup.subtree_control) nor systemd-run --user, or no python3 (own leaf=%s)\n' "${b24_own:-none}"
fi

echo "=== (P) the memory-aware parse pool: sized from the memory the machine has, never below one worker ==="
# PARSE-POOL-MEM (owner 12-06): the parse pool's worker count is min( cores, files, the ceiling, the knob, the workers whose
# parse trees fit ), the room being min( the parse line minus the footprint, the memory the OS has available now ). The
# available-memory reading has a test seam, RIPWIRE_TEST_MEM_AVAILABLE_MB=<MiB> (0 = unknown), so these arms drive it with
# no flag. `[mem] pool name=parse n= cap=` (RIPWIRE_STATS) names the count and the term that chose it.
pool_n(){ sed -n 's/^\[mem\] pool name=parse n=\([0-9]*\) cap=\([a-z]*\).*/\1 \2/p' "$1" | head -1; }
RIPWIRE_PARSE_THREADS=4 RIPWIRE_STATS=1 "$BIN" "$FX" --no-cache >"$TMP/p1a.out" 2>"$TMP/p1a.err"
RIPWIRE_TEST_MEM_AVAILABLE_MB=1 RIPWIRE_PARSE_THREADS=4 RIPWIRE_STATS=1 "$BIN" "$FX" --no-cache >"$TMP/p1b.out" 2>"$TMP/p1b.err"
RIPWIRE_TEST_MEM_AVAILABLE_MB=0 RIPWIRE_PARSE_THREADS=4 RIPWIRE_STATS=1 "$BIN" "$FX" --no-cache >"$TMP/p1c.out" 2>"$TMP/p1c.err"
p1a="$( pool_n "$TMP/p1a.err" )" p1b="$( pool_n "$TMP/p1b.err" )" p1c="$( pool_n "$TMP/p1c.err" )"
# premise: with memory to spare the knob's four workers run, so a cut below can only come from the memory term
if [ "${p1a%% *}" = 4 ]; then
    ok "(P1) premise: RIPWIRE_PARSE_THREADS=4 with memory to spare runs 4 parse workers ($p1a)"
else
    no "(P1) premise: want 4 parse workers with memory to spare, the stats line says '${p1a:-<no [mem] pool line>}'"
fi
if [ "$p1b" = "1 memory" ] && cmp -s "$TMP/p1a.out" "$TMP/p1b.out"; then
    ok "(P1) 1 MiB available (the seam, no flag) cuts the pool to one worker, cap=memory, and the answer is byte-identical"
else
    no "(P1) RIPWIRE_TEST_MEM_AVAILABLE_MB=1: want '1 memory' and the same bytes, got '${p1b:-<none>}' cmp=$( cmp -s "$TMP/p1a.out" "$TMP/p1b.out" && echo same || echo DIFF )"
fi
if [ "$p1c" = "$p1a" ] && cmp -s "$TMP/p1a.out" "$TMP/p1c.out"; then
    ok "(P2) available memory unknown (seam 0): the old count ($p1c), the same bytes"
else
    no "(P2) RIPWIRE_TEST_MEM_AVAILABLE_MB=0: want '$p1a' (the count without the reading), got '${p1c:-<none>}'"
fi
# (P3) the one-worker projection: a limit whose parse line (half of it) is below what ONE worker needs (the footprint now
#      plus the largest file's parse tree) is said up front, in ONE line naming the need and a --max-memory that fits; the
#      run then goes on with one worker (an explicit limit below the machine's own is a target) and answers in full.
PX="$TMP/px"; mkdir -p "$PX/s"
python3 - "$PX" <<'PYP'
import os, sys
root = sys.argv[1]
open( os.path.join( root, "dense.c" ), "w" ).write( "int dense[] = {" + ",".join( str( 100000 + i ) for i in range( 57000 ) ) + "};\nint use_dense(int i){ return dense[i]; }\n" )
for i in range( 24 ):
    open( os.path.join( root, "s", "f%02d.c" % i ), "w" ).write( "int s_%d(int x){ return use_dense(x) + %d; }\n" % ( i, i ) )
PYP
RIPWIRE_STATS=1 "$BIN" "$PX" --no-cache --max-memory=64M >"$TMP/p3.out" 2>"$TMP/p3.err"; rc=$?
"$BIN" "$PX" --no-cache >"$TMP/p3u.out" 2>/dev/null
p3n="$( grep -c '^ripwire: one parse worker needs ~' "$TMP/p3.err" )"
if [ "$p3n" = 1 ] && grep -q '^ripwire: one parse worker needs ~[0-9]*M, over half the 64M limit; --max-memory=[0-9]*M fits — parsing on one worker anyway$' "$TMP/p3.err"; then
    ok "(P3) a limit below one worker's need: the projection line was seen once, before the parse, with the need and a --max-memory that fits"
else
    no "(P3) projection lines seen: $p3n (want 1): $( grep '^ripwire:' "$TMP/p3.err" | head -c 300 )"
fi
if [ "$rc" = 0 ] && [ "$( pool_n "$TMP/p3.err" )" = "1 memory" ] && ! grep -q 'memory_stop=' "$TMP/p3.out" \
   && cmp -s <( sed 's/ memory_peak=[0-9]*M memory_limit=[0-9]*M//' "$TMP/p3.out" ) "$TMP/p3u.out"; then
    ok "(P3b) ... and the run goes on with one worker and answers the unconstrained run's bytes"
else
    no "(P3b) rc=$rc pool='$( pool_n "$TMP/p3.err" )' cmp=$( cmp -s "$TMP/p3.out" "$TMP/p3u.out" && echo same || echo DIFF ) stderr: $( grep '^ripwire:' "$TMP/p3.err" | head -c 200 )"
fi
"$BIN" "$PX" --no-cache --max-memory=1G >/dev/null 2>"$TMP/p3c.err"
if ! grep -q '^ripwire: one parse worker' "$TMP/p3c.err"; then
    ok "(P3c) a limit one worker fits under says nothing up front"
else
    no "(P3c) --max-memory=1G printed the projection line: $( grep '^ripwire:' "$TMP/p3c.err" | head -c 200 )"
fi
# (P3d) the --max-memory the projection line offers is pasted back by agents, so it must be a value the flag ACCEPTS
#       (whole MiB: a decimal G like the narrowed line's "10.4G" default is refused, arm D) and a FIXED POINT: run at it,
#       the projection must not fire again. The need's footprint term is read at run time and drifts between runs (CI saw
#       +1.5..3 MiB on the pasted-back run, TRAIN-072), so a value of exactly twice the need re-fired. Swept, not one value:
#       four parse-tree sizes x starting limits 64M (the flag's floor)..160M (the largest need is ~75M); every start that
#       offers a value is judged (FAIL on zero), each offered value must sit above twice the need the same line states
#       (headroom, so it cannot be the exact boundary), and its paste-back must exit 0 with no --max-memory line at all.
p3dj=0; p3dbad=0; p3dmsg=""
for p3dn in 57000 83000 109000 135000; do
    P3DX="$TMP/p3dx$p3dn"; mkdir -p "$P3DX/s"
    python3 - "$P3DX" "$p3dn" <<'PYP'
import os, sys
root, n = sys.argv[1], int( sys.argv[2] )
open( os.path.join( root, "dense.c" ), "w" ).write( "int dense[] = {" + ",".join( str( 100000 + i ) for i in range( n ) ) + "};\nint use_dense(int i){ return dense[i]; }\n" )
for i in range( 24 ):
    open( os.path.join( root, "s", "f%02d.c" % i ), "w" ).write( "int s_%d(int x){ return use_dense(x) + %d; }\n" % ( i, i ) )
PYP
    for p3dl in 64 80 96 112 128 144 160; do
        "$BIN" "$P3DX" --no-cache --max-memory="${p3dl}M" >/dev/null 2>"$TMP/p3ds.err"
        p3dline="$( grep '^ripwire: one parse worker needs ~' "$TMP/p3ds.err" | head -1 )"
        [ -n "$p3dline" ] || continue
        p3dj=$(( p3dj + 1 ))
        p3dneed="$( sed -nE 's/^ripwire: one parse worker needs ~([0-9]+)M, .*$/\1/p' <<<"$p3dline" )"
        p3dfit="$( sed -nE 's/^ripwire: one parse worker needs .*--max-memory=([0-9]+)M fits — .*$/\1/p' <<<"$p3dline" )"
        if [ -z "$p3dneed" ] || [ -z "$p3dfit" ] || [ "$p3dfit" -le $(( 2 * p3dneed )) ]; then
            p3dbad=$(( p3dbad + 1 )); p3dmsg="$p3dmsg [n=$p3dn start=${p3dl}M offered '${p3dfit:-?}M' for need ~${p3dneed:-?}M: no headroom over twice the need]"
            [ -n "$p3dfit" ] || continue
        fi
        "$BIN" "$P3DX" --no-cache --max-memory="${p3dfit}M" >/dev/null 2>"$TMP/p3d.err"; rc=$?
        if [ "$rc" != 0 ] || grep -q -- "--max-memory" "$TMP/p3d.err"; then
            p3dbad=$(( p3dbad + 1 )); p3dmsg="$p3dmsg [n=$p3dn start=${p3dl}M paste-back ${p3dfit}M rc=$rc: $( head -c 160 "$TMP/p3d.err" )]"
        fi
    done
done
if [ "$p3dj" -gt 0 ] && [ "$p3dbad" = 0 ]; then
    ok "(P3d) the projection's --max-memory, pasted back, is accepted and a fixed point: $p3dj offered values judged across 4 sizes x 64M..160M, each above twice the need, none re-fired"
else
    no "(P3d) judged $p3dj offered values (want > 0), $p3dbad bad:$( head -c 900 <<<"$p3dmsg" )"
fi
# (P4) the backstop: the machine's own limit still STOPS a parse. With no --max-memory the limit is the machine's, and the
#      parse seam (parse:N, the trip that stands for its parse line) cuts the parse exactly as before (memory_parsed=N).
RIPWIRE_TEST_MEMGUARD=parse:10 "$BIN" "$FX" --no-cache >"$TMP/p4.out" 2>"$TMP/p4.err"; rc=$?
hdr="$( grep -oE '<!-- files=[^>]*-->' "$TMP/p4.out" | head -1 )"
if [ "$rc" = 0 ] && case "$hdr" in *"memory_stop=parse"*) true;; *) false;; esac && case "$hdr" in *"memory_parsed=10"*) true;; *) false;; esac \
   && grep -q '^ripwire: the memory guard stopped the parse' "$TMP/p4.err"; then
    ok "(P4) no flag: the machine's limit still stops the parse (memory_stop=parse memory_parsed=10, the stop line)"
else
    no "(P4) rc=$rc header: $hdr stderr: $( grep '^ripwire:' "$TMP/p4.err" | head -c 200 )"
fi

# (P5) the diminishing-returns ceiling scales with the machine: min( 256, max( 8, two thirds of the cores ) )
#      (ingest_parsepool.h parseWorkerCeilingFor; its static_asserts pin 10, 18 and 512 cores). A fixed 8 held an 18-core
#      M5 to 8 parse workers on openclaw's cold index with 8-12 GiB of room (n=8 cap=ceiling): 0.7.1's one-per-core parse was faster. The stats line's ceiling= is the value the pool was sized under.
cores="$( getconf _NPROCESSORS_ONLN 2>/dev/null || echo 1 )"
want_ceiling=$(( cores * 2 / 3 )); [ "$want_ceiling" -lt 8 ] && want_ceiling=8
[ "$want_ceiling" -gt 256 ] && want_ceiling=256
RIPWIRE_STATS=1 "$BIN" "$FX" --no-cache >/dev/null 2>"$TMP/p5.err"
got_ceiling="$( sed -n 's/^\[mem\] pool name=parse .* ceiling=\([0-9]*\).*/\1/p' "$TMP/p5.err" | head -1 )"
if [ -n "$got_ceiling" ] && [ "$got_ceiling" = "$want_ceiling" ]; then
    ok "(P5) the parse ceiling is min( 256, max( 8, 2/3 of $cores cores ) ) = $got_ceiling"
else
    no "(P5) the parse ceiling: want min( 256, max( 8, 2/3 of $cores cores ) ) = $want_ceiling, the stats line says '${got_ceiling:-<no ceiling=>}'"
fi

echo "=== (C) a default run is byte-identical to the guard made huge ==="
for tree in "$FX" "$ROOT/test/fixture"; do
    "$BIN" "$tree" --no-cache >"$TMP/c_def.out" 2>&1
    "$BIN" "$tree" --no-cache --max-memory=1024G >"$TMP/c_big.out" 2>&1
    RIPWIRE_MAX_MEMORY=1024G "$BIN" "$tree" --no-cache >"$TMP/c_env.out" 2>&1
    if cmp -s "$TMP/c_def.out" "$TMP/c_big.out" && cmp -s "$TMP/c_def.out" "$TMP/c_env.out"; then
        ok "(C) $( basename "$tree" ): default == --max-memory=1024G == RIPWIRE_MAX_MEMORY=1024G"
    else
        no "(C) $( basename "$tree" ): the guard's limit changed a normal run's bytes"
    fi
    if grep -q 'memory_' "$TMP/c_def.out"; then
        no "(C) a default run mentions memory_"
    else
        ok "(C) no memory_ attribute on a normal run"
    fi
done

echo "=== (D) bad values are refused with a message ==="
for v in "" abc 0 10 64K -5 5X 1.5G 10.4G 99999999999999999999G; do
    "$BIN" "$FX" --max-memory="$v" >/dev/null 2>"$TMP/d.err"; rc=$?
    if [ "$rc" = 1 ] && grep -q -- '--max-memory' "$TMP/d.err"; then
        ok "(D) --max-memory='$v' refused (exit 1, names the flag)"
    else
        no "(D) --max-memory='$v' rc=$rc stderr: $( head -c 200 "$TMP/d.err" )"
    fi
done
RIPWIRE_MAX_MEMORY=abc "$BIN" "$FX" >/dev/null 2>"$TMP/d2.err"; rc=$?
if [ "$rc" = 1 ] && grep -q 'RIPWIRE_MAX_MEMORY' "$TMP/d2.err"; then
    ok "(D) RIPWIRE_MAX_MEMORY=abc refused (exit 1, names the variable)"
else
    no "(D) RIPWIRE_MAX_MEMORY=abc rc=$rc stderr: $( head -c 200 "$TMP/d2.err" )"
fi
"$BIN" "$FX" --max-memory=64M >/dev/null 2>&1; rc=$?
if [ "$rc" = 0 ]; then
    ok "(D) the floor itself (64M) is accepted"
else
    no "(D) --max-memory=64M rc=$rc"
fi

echo "=== (S) the readable size spelling on both sides of 1024 MiB (test/sizespelling_unit.cpp) ==="
# The narrowed line's default is machine-derived, so no single host reaches both sides of the G switch; the unit pins each
# side, the half-up tie and the carry. SIZESPELLING_UNIT_INCLUDE points at a mutant copy of src/infra/ to prove it goes red.
. "$ROOT/scripts/cxxstd.sh"
SCXX="${CXX:-$( command -v c++ || command -v clang++ )}"
SINC="${SIZESPELLING_UNIT_INCLUDE:-$ROOT/src}"
if "$SCXX" "$( ripwire_cxx_std_flag "$SCXX" )" -O1 -I"$SINC" -I"$ROOT/src" "$ROOT/test/sizespelling_unit.cpp" -o "$TMP/sizespelling_unit" 2>"$TMP/s_build.log"; then
    "$TMP/sizespelling_unit" >"$TMP/s_run.log" 2>&1; rc=$?
    sn="$( grep -c '^  PASS  ' "$TMP/s_run.log" )"
    if [ "$rc" = 0 ] && [ "$sn" -ge 11 ]; then
        ok "(S) sizespelling_unit: $sn case(s) hold (1023M / 1.0G / 10.4G / the 1.25G tie rounds up / 10.0G carry)"
    else
        no "(S) sizespelling_unit rc=$rc, $sn case(s) passed: $( grep -m3 'FAIL' "$TMP/s_run.log" | tr '\n' ';' )"
    fi
else
    no "(S) sizespelling_unit does not compile: $( grep -m3 'error' "$TMP/s_build.log" | tr '\n' ';' )"
fi

echo
[ "$fail" = 0 ] && echo "memguardcheck: PASS" || echo "memguardcheck: FAIL"
exit "$fail"
