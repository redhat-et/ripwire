# sweeproot.sh — the root a gate asks the git-SWEEP verbs (--whereis, --stray-content, their MCP twins) from.
#
# Those verbs read every local branch of the repository enclosing the crawl root; past crossref kMaxRefs (512) they read the
# newest 512 and count the rest (refs_omitted=; they refused there before CROSSREF-MAXREFS). That window is a product answer,
# pinned on its own fixture (substrfiltercheck E); it is not the property a gate that runs them on this checkout reads. A CI
# checkout has no local branch; a long-lived developer clone can carry hundreds (the one where this was found had 518 lane
# branches), and every linked worktree of it shares them — so every gate that asked a sweep verb on this checkout read a
# different answer there than in CI. Each caller says so at its call site.
#
# sweepRoot ROOT DEST prints ROOT when its repository is under the cap. Past it, it builds DEST: a --shared clone (no object
# copy) checked out DETACHED at ROOT's HEAD with every local branch deleted — CI's ref shape over the same committed tree
# — and prints DEST. Uncommitted edits in ROOT are not in DEST; the arms that use it read legends and paging, not those.
# If DEST cannot be built it prints ROOT, and the arms read the windowed answer. Its git runs under
# test/lib/clean-env.sh (in a subshell, so the caller's environment is untouched): an exported GIT_DIR must not choose the
# repository it counts or clones.
SWEEPROOT_LIB="$( cd "$( dirname "${BASH_SOURCE[0]}" )" && pwd )"
# frozenRoot ROOT DEST builds the stand-in described above whatever the branch count and prints DEST (ROOT if it cannot be built). A gate that
# runs a sweep verb TWICE and compares the answers uses it: in a shared clone that parallel lanes commit to, the branches move
# between the two runs and the answers differ for a reason the comparison is not about (legendhavecheck (C1), 2026-12-15).
# DEST's refs are its own, so nothing outside the gate can move them. Optional PATTERNs make the checkout sparse (non-cone
# gitignore patterns): the sweep verbs read HEAD from the files on disk (a clone with no checkout answers on-head="0" hits="0"),
# but a gate rarely needs the 250 MB of third_party/deps to read a legend.
frozenRoot()
(
    . "$SWEEPROOT_LIB/clean-env.sh"
    root="$1" dest="$2"; shift 2
    sha="$( git -C "$root" rev-parse --verify -q HEAD )" || { printf '%s' "$root"; return 0; }
    if git clone -q --shared --no-checkout "$root" "$dest" >/dev/null 2>&1 \
        && { [ "$#" -eq 0 ] || git -C "$dest" sparse-checkout set --no-cone "$@" >/dev/null 2>&1; } \
        && git -C "$dest" checkout -q --detach "$sha" >/dev/null 2>&1 \
        && git -C "$dest" for-each-ref refs/heads --format='delete %(refname)' | git -C "$dest" update-ref --stdin >/dev/null 2>&1
    then
        printf '%s' "$dest"
        return 0
    fi
    printf '%s' "$root"
)

sweepRoot()
(
    . "$SWEEPROOT_LIB/clean-env.sh"
    root="$1" dest="$2"
    heads="$( git -C "$root" for-each-ref refs/heads --format='%(refname)' 2>/dev/null | wc -l | tr -d ' ' )"
    if [ "${heads:-0}" -le 512 ]; then
        printf '%s' "$root"
        return 0
    fi
    frozenRoot "$root" "$dest"
)
