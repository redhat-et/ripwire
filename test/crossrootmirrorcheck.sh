#!/usr/bin/env bash
# crossrootmirrorcheck.sh — `--clones --mirrors --cross-root`: re-implementations of installed dependencies.
#
# The question is "did this project rebuild something a package it already installs provides?", asked as
# `ripwire src/ node_modules/ --clones --mirrors --cross-root`. Arms:
#   (A) a pasted dependency helper is a cross-root clone even though the package ships it under dist/
#   (B) pairs inside one root, and package-to-package pairs, are not reported
#   (C) a component's props interface matches the package's .d.ts interface through `extends`
#   (D) a hook's destructured options match a package `type A = Base & { }`
#   (E) a rewritten module matches by the calls it makes, and its score does NOT move when unrelated
#       packages are installed (including one that defines a function with a shared callee's name)
#   (F) Markdown is never a module mirror
#   (G) dist/ is read only under --cross-root: the plain --clones run is unchanged
#   (H) the flags refuse loudly where they would silently do nothing
#   (I) the continuation command keeps both flags
#   (J) deterministic and well-formed
# Fixtures are generated here: a committed node_modules/ would be ignored by git and by the crawl.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
[ -x "$BIN" ] || { echo "crossrootmirrorcheck: no binary at $BIN"; exit 1; }
T="$( mktemp -d )"; trap 'rm -rf "$T"' EXIT
fails=0
ok()   { echo "  ok   $1"; }
bad()  { echo "  FAIL $1"; fails=$(( fails + 1 )); }
has()  { if grep -qE -- "$2" <<<"$3"; then ok "$1"; else bad "$1 (missing: $2)"; fi; }
hasnt(){ if grep -qE -- "$2" <<<"$3"; then bad "$1 (present: $2)"; else ok "$1"; fi; }

mkdir -p "$T/p/src" "$T/p/node_modules/widgets/dist"
cd "$T/p" || exit 1

helper() {   # $1 = function name
cat <<EOF
export function $1(value) {
  let last = 0
  const items = []
  let first = 0
  for (let i = 0, len = value.length; i < len; i++) {
    switch (value.charCodeAt(i)) {
      case 0x20:
        if (first === last) { first = last = i + 1 }
        break
      case 0x2c:
        if (first !== last) { items.push(value.substring(first, last)) }
        first = last = i + 1
        break
      default:
        last = i + 1
        break
    }
  }
  if (first !== last) { items.push(value.substring(first, last)) }
  return items
}
EOF
}
helper splitHeaderList > src/list.js
helper localTwinOne    > src/twin.js
helper parseTokenList  > node_modules/widgets/dist/tokens.js

cat > src/List.tsx <<'EOF'
export interface VirtualListProps {
  height: number
  width: number
  itemCount: number
  itemSize: number
  overscanCount?: number
}
EOF
cat > node_modules/widgets/dist/index.d.ts <<'EOF'
export interface BaseListProps<T = any> {
  height: number
  width: number
  itemCount: number
  innerRef?: T
  overscanCount?: number | undefined
}
export interface FixedListProps extends BaseListProps {
  itemSize: number
}
type Observed = { root?: Element; rootMargin?: string }
export type WatchOptions = Observed & {
  threshold?: number
  triggerOnce?: boolean
  skip?: boolean
  onChange?: (seen: boolean) => void
}
EOF
cat > src/useSeen.js <<'EOF'
export function useSeen({ threshold = 0, root = null, rootMargin = '0px', triggerOnce = false, skip: off, onChange } = {}) {
  return null
}
EOF
cat > src/serve.js <<'EOF'
export function serveAsset(req, res, full) {
  const info = statSync(full)
  if (info.isDirectory()) { res.end(); return }
  res.setHeader('Last-Modified', info.mtime.toUTCString())
  if (res.getHeader('ETag')) { decodeURIComponent(req.url) }
  createReadStream(full).pipe(res)
}
EOF
cat > node_modules/widgets/dist/send.js <<'EOF'
function deliver(request, response, target) {
  const meta = statSync(target)
  if (meta.isDirectory()) { return response.end() }
  response.setHeader('Last-Modified', meta.mtime.toUTCString())
  response.getHeader('ETag')
  decodeURIComponent(request.url)
  createReadStream(target).pipe(response)
}
module.exports = deliver
EOF
printf '# a\n```js\nstatSync(x); isDirectory(); toUTCString(); setHeader(); getHeader(); createReadStream()\n```\n' > src/NOTES.md
cp src/NOTES.md node_modules/widgets/README.md

run() { "$BIN" src node_modules --clones --mirrors --cross-root --no-cache --legend=compact 2>/dev/null; }
out="$( run )"
rows="${out#*-->}"

has   "(A) pasted dist/ helper is a cross-root clone"      'n="parseTokenList"'               "$rows"
has   "(A) ... paired with the project's copy"             'n="splitHeaderList"'              "$rows"
hasnt "(B) no group made only of project functions"        '<group [^>]*><f n="(splitHeaderList|localTwinOne)" [^>]*/><f n="(splitHeaderList|localTwinOne)" [^>]*/></group>' "$rows"
has   "(C) props match through extends"                    'b="[^"]*index.d.ts:[0-9]+::FixedListProps"' "$rows"
has   "(D) destructured options match an intersection type" 'a="[^"]*useSeen.js:[0-9]+::useSeen" b="[^"]*::WatchOptions"' "$rows"
has   "(E) rewritten module is a call mirror"              '<mirror a="[^"]*serve.js" b="[^"]*send.js"' "$rows"
hasnt "(F) markdown is not a module mirror"                '<mirror [^>]*\.md'                 "$rows"

mirrorRow() { grep -oE '<mirror a="[^"]*serve.js" b="[^"]*widgets/dist/send.js"[^>]*>' <<<"$1"; }
before="$( mirrorRow "$rows" )"
for i in $( seq 1 40 ); do
  mkdir -p "node_modules/noise$i/dist"
  printf 'export function statSync(a) { return a }\nexport function n%s(a) { a.setHeader(); a.getHeader(); a.isDirectory(); createReadStream(a); other%s(a) }\n' "$i" "$i" > "node_modules/noise$i/dist/i.js"
done
mkdir -p node_modules/other/dist; helper twinInOtherPackage > node_modules/other/dist/t.js
out2="$( run )"; rows2="${out2#*-->}"
if [ -n "$before" ] && [ "$( mirrorRow "$rows2" )" = "$before" ]; then ok "(E) mirror score is independent of unrelated packages"
else bad "(E) mirror row changed with unrelated packages: '$before' -> '$( mirrorRow "$rows2" )'"; fi
hasnt "(B) no package-to-package clone" '<group [^>]*><f n="(parseTokenList|twinInOtherPackage)" [^>]*/><f n="(parseTokenList|twinInOtherPackage)" [^>]*/></group>' "$rows2"
rm -rf node_modules/noise* node_modules/other

plain="$( "$BIN" src node_modules --clones --no-cache --legend=compact 2>/dev/null )"
hasnt "(G) without --cross-root, dist/ stays pruned"       'n="parseTokenList"'               "${plain#*-->}"
hasnt "(G) without --mirrors, no mirror element"           '<(struct-overlaps|module-mirrors)' "${plain#*-->}"

refuse() {   # $1 = label, rest = argv
  local label="$1"; shift
  if "$BIN" "$@" --no-cache >/dev/null 2>"$T/err"; then bad "$label exited 0"; elif grep -q 'ripwire:' "$T/err"; then ok "$label"; else bad "$label said nothing"; fi
}
refuse "(H) --cross-root without --clones" src node_modules --cross-root
refuse "(H) --mirrors without --clones"    src node_modules --mirrors
refuse "(H) --cross-root on one root"      src --clones --cross-root

for i in 1 2 3; do helper "copy$i" > "node_modules/widgets/dist/c$i.js"; sed -i "s/return items/return items.concat($i)/" "node_modules/widgets/dist/c$i.js"; done
paged="$( "$BIN" src node_modules --clones --mirrors --cross-root --limit=1 --no-cache --legend=compact 2>/dev/null )"
has "(I) next= keeps --mirrors and --cross-root" 'next="[^"]*--clones --mirrors --cross-root' "$paged"
rm -f node_modules/widgets/dist/c[123].js

run > "$T/a.xml"; run > "$T/b.xml"
if cmp -s "$T/a.xml" "$T/b.xml"; then ok "(J) deterministic"; else bad "(J) two runs differ"; fi
if command -v xmllint >/dev/null 2>&1; then
  if xmllint --noout "$T/a.xml" 2>/dev/null; then ok "(J) well-formed"; else bad "(J) xmllint rejects the output"; fi
fi

if [ "$fails" -eq 0 ]; then echo "crossrootmirrorcheck: PASS"; else echo "crossrootmirrorcheck: FAIL ($fails)"; exit 1; fi
