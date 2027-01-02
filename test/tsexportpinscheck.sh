#!/usr/bin/env bash
# tsexportpinscheck.sh — TS-EXPORT-PINS: an ES named import pins through the exporting module's CHAIN (src/graph.h
# buildJsExportTablesSized / jsExportChainEnd / pinJsImport), and a const alias whose value is not a callable is a pin with no
# callable target (resolveworker.h: the bare call is unresolved, never matched by name to other definitions of the word).
#
# Before the lane the export table held only a module's OWN declarations, so `import { x } from "./barrel"` through
# `export { a as x } from "./m"`, `export { x } from "./m"` or `export * from "./m"` fell to the name ladder (declined over
# namesakes, or split), and `export const t = translation.t` split over every other `t`. Measured on openclaw (BRIEF-1).
#
# The fixture is built at runtime. Each caller also imports a helper from the file holding the namesake, so the include narrow
# (resolve.h rule3IncludeFile) sees both files and cannot decide the call: only the export chain can. Every arm prints what it judged (the def count the query matched and the row it read) and
# FAILs when the query matched no definition (a premise of zero is a FAIL, never a vacuous PASS).
#   POSITIVE (the base binary FAILs each):
#     P1  renamed export-from   `export { createDeferredCore as createDeferred } from` → createDeferredCore, proven; the
#         namesake src/other/deferred2.ts:createDeferred loses the caller.
#     P2  same-name export-from `export { resolveStateDir } from` → src/state/dir.ts, proven; the namesake loses it.
#     P3  export-star → a function, where exactly ONE of two star targets exports the name → lib/flags.ts, proven.
#     P4  export-star → an arrow const (ui/index.ts `export *` → translate.ts `export const t = (…) =>`): proven, and the
#         method I18nManager.t loses render2.
#     P5  const alias `export const t = translation.t` (ui/reactive.ts): render() has NO edge to translate.ts's t nor to
#         I18nManager.t (both false: the value is a member read, not a definition named t).
#     P6  `export { default as makeThing } from "./impl.ts"` → the default-exported function impl, proven.
#     P7  a chain AT the hop bound (four re-export hops) still pins.
#   GUARD (today's answer must hold):
#     G1  two star targets both export `pick`: never proven to either.
#     G2  a BARE package specifier `import { helper } from "@fx/lib"` is not chased: core() never gains the caller.
#     G3  a chain one hop BEYOND the bound (five hops) is not followed.
#     G4  a type-only re-export `export type { mk } from` pins no call.
#     G5  a const bound to a call that wraps a same-named function (`withParams( impl.wrapped, 1 )`) keeps its edge (not noncallable).
#     G6  a const bound to `mocks.Pinger` in a module that itself defines a bodied Pinger keeps its edge (not noncallable).
#     G7  a const bound to a call in a module that itself declares the name (`export const OwnerError = resolveGlobalSingleton(
#         key, () => class … )` beside `export type OwnerError = …`) keeps its edge (not noncallable).
#   MULTI-ROOT (two roots, `app` = mr/work/app and `lib` = mr/else/lib; CR #1023): a re-export hop resolves through the workspace
#   context the import pin reads (resolve.h joinNormalizeLookup), never by the labelled path alone.
#     M1  app/barrel.ts `export { run } from "../lib/api"` names /work/lib/api.ts, which does not exist: go() is no proven caller of
#         root lib's lib/api.ts:run, though the labelled join `lib/api.ts` spells it (the base binary FAILs).
#     M2  a same-root hop (app/barrel2.ts -> app/impl2.ts) still pins run2, over the namesake in app/other.ts.
#     M3  a genuine cross-root path on disk (`../../else/lib/api3`) pins run3 in root lib (the base binary FAILs: the labelled
#         join escapes, so the hop was unknown).
#   CACHE: warm == cold (the export-value records round-trip through the ingest cache).
#
# Usage: RIPWIRE_BIN=build/ripwire bash test/tsexportpinscheck.sh

set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
TMP="$( mktemp -d )"; trap 'rm -rf "$TMP"' EXIT
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }
[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" tsexportpinscheck   # a binary that cannot run fails every arm: stop before them
echo "tsexportpinscheck: BIN=$BIN"

FX="$TMP/fx"
w(){ mkdir -p "$( dirname "$FX/$1" )"; cat >"$FX/$1"; }
w package.json <<'EOF'
{"name":"fx","type":"module"}
EOF
# P1
w src/shared/deferred.ts <<'EOF'
export function createDeferredCore() {
  return 1;
}
EOF
w src/other/deferred2.ts <<'EOF'
export function createDeferred() {
  return 2;
}
EOF
w test/helpers/promise.ts <<'EOF'
export { createDeferredCore as createDeferred } from "../../src/shared/deferred.js";
EOF
w test/a.test.ts <<'EOF'
import { createDeferred } from "./helpers/promise.js";

export function useRenamed() {
  return createDeferred();
}
EOF
# P2
w src/state/dir.ts <<'EOF'
export function resolveStateDir() {
  return "a";
}
EOF
w src/other/dir2.ts <<'EOF'
export function resolveStateDir() {
  return "b";
}
export function dirHelper() {
  return "h";
}
EOF
w src/barrel.ts <<'EOF'
export { resolveStateDir } from "./state/dir.ts";
EOF
w src/useSame.ts <<'EOF'
import { resolveStateDir } from "./barrel.ts";
import { dirHelper } from "./other/dir2.ts";

export function useSame() {
  return resolveStateDir();
}
EOF
# P3
w lib/flags.ts <<'EOF'
export function stringFlag() {
  return "f";
}
EOF
w lib/misc.ts <<'EOF'
export function otherFlag() {
  return "o";
}
EOF
w lib/index.ts <<'EOF'
export * from "./flags.ts";
export * from "./misc.ts";
EOF
w other/flags2.ts <<'EOF'
export function stringFlag() {
  return "g";
}
export function flagHelper() {
  return "h";
}
EOF
w useStar.ts <<'EOF'
import { stringFlag } from "./lib/index.ts";
import { flagHelper } from "./other/flags2.ts";

export function useStarFn() {
  return stringFlag();
}
EOF
# P4 + P5 (the study's ui/ shapes)
w ui/translate.ts <<'EOF'
class I18nManager {
  t(key: string): string {
    return key;
  }
}
export const i18n = new I18nManager();
export const t = (key: string) => i18n.t(key);
EOF
w ui/index.ts <<'EOF'
export * from "./translate.ts";
EOF
w ui/view2.ts <<'EOF'
import { t } from "./index.ts";

export function render2() {
  return t("b");
}
EOF
w ui/reactive.ts <<'EOF'
import { i18n } from "./translate.ts";

export function projectI18n(source: { t(k: string): string }) {
  return {
    t: (key: string) => source.t(key),
  };
}
const translation = projectI18n(i18n);
export const t = translation.t;
EOF
w ui/view.ts <<'EOF'
import { t } from "./reactive.ts";

export function render() {
  return t("a");
}
EOF
# P6
w dflt/impl.ts <<'EOF'
export default function impl() {
  return 3;
}
EOF
w dflt/index.ts <<'EOF'
export { default as makeThing } from "./impl.ts";
EOF
w other/thing.ts <<'EOF'
export function makeThing() {
  return 4;
}
EOF
w useDefault.ts <<'EOF'
import { makeThing } from "./dflt/index.ts";

export function useDefault() {
  return makeThing();
}
EOF
# P7 / G3: deep/d.ts ← h1 ← h2 ← h3 ← h4 ← h5 (each a same-name export-from); a namesake elsewhere
w deep/d.ts <<'EOF'
export function deepFn() {
  return 5;
}
EOF
w deep/h1.ts <<'EOF'
export { deepFn } from "./d.ts";
EOF
for k in 2 3 4 5; do
    printf 'export { deepFn } from "./h%s.ts";\n' "$(( k - 1 ))" | w "deep/h$k.ts"
done
w other/deep2.ts <<'EOF'
export function deepFn() {
  return 6;
}
export function deepHelper() {
  return 7;
}
EOF
w useDeep4.ts <<'EOF'
import { deepFn } from "./deep/h4.ts";
import { deepHelper } from "./other/deep2.ts";

export function useDeep4() {
  return deepFn();
}
EOF
w useDeep5.ts <<'EOF'
import { deepFn } from "./deep/h5.ts";
import { deepHelper } from "./other/deep2.ts";

export function useDeep5() {
  return deepFn();
}
EOF
# G1
w dup/a.ts <<'EOF'
export function pick() {
  return "a";
}
EOF
w dup/b.ts <<'EOF'
export function pick() {
  return "b";
}
EOF
w dup/index.ts <<'EOF'
export * from "./a.ts";
export * from "./b.ts";
EOF
w usePick.ts <<'EOF'
import { pick } from "./dup/index.ts";

export function usePick() {
  return pick();
}
EOF
# G2
w packages/lib/package.json <<'EOF'
{"name":"@fx/lib","type":"module","main":"index.ts"}
EOF
w packages/lib/core.ts <<'EOF'
export function core() {
  return 7;
}
EOF
w packages/lib/index.ts <<'EOF'
export { core as helper } from "./core.ts";
EOF
w src/helper.ts <<'EOF'
export function helper() {
  return 8;
}
EOF
w useBare.ts <<'EOF'
import { helper } from "@fx/lib";

export function useBare() {
  return helper();
}
EOF
# G4
w types/mkimpl.ts <<'EOF'
export function mk() {
  return 9;
}
EOF
w types/index.ts <<'EOF'
export type { mk } from "./mkimpl.ts";
EOF
w other/mk2.ts <<'EOF'
export function mk() {
  return 10;
}
export function mkHelper() {
  return 11;
}
EOF
w useTypeOnly.ts <<'EOF'
import { mk } from "./types/index.ts";
import { mkHelper } from "./other/mk2.ts";

export function useTypeOnly() {
  return mk();
}
EOF

# G5: a call that WRAPS a same-named function (`withParams( impl.wrapped, 1 )`) is not a noncallable pin: today's edge stays
w wrap/impl.ts <<'EOF'
export function wrapped() {
  return 12;
}
EOF
w wrap/index.ts <<'EOF'
import * as impl from "./impl.ts";

function withParams<T>(f: T, n: number): T {
  return n > 0 ? f : f;
}
export const wrapped = withParams(impl.wrapped, 1);
EOF
w useWrapped.ts <<'EOF'
import { wrapped } from "./wrap/index.ts";

export function useWrapped() {
  return wrapped();
}
EOF
# G6: a member read in a module that defines a bodied namesake (`mocks.Pinger` over a class declared inside a hoisted callback)
w hoist/support.ts <<'EOF'
function hoisted<T>(f: () => T): T {
  return f();
}
const mocks = hoisted(() => {
  class Pinger {
    run() {
      return 13;
    }
  }
  return { Pinger };
});
export const Pinger = mocks.Pinger;
EOF
w useHoist.ts <<'EOF'
import { Pinger } from "./hoist/support.ts";

export function useHoist() {
  return new Pinger();
}
EOF
# G7: a call result in a module that declares the exported name itself (a global-singleton error class)
w errs/owner.ts <<'EOF'
function resolveGlobalSingleton<T>(key: symbol, make: () => T): T {
  return make();
}
export const OwnerError = resolveGlobalSingleton(
  Symbol.for("fx.ownerError"),
  () =>
    class StateOwnerError extends Error {
      constructor(public readonly path: string) {
        super(`busy at ${path}`);
        this.name = "OwnerError";
      }
    },
);
export type OwnerError = InstanceType<typeof OwnerError>;
EOF
w useOwner.ts <<'EOF'
import { OwnerError } from "./errs/owner.ts";

export function useOwner() {
  return new OwnerError("/x");
}
EOF

callers(){ "$BIN" "$FX" --no-cache --callers="$1" 2>/dev/null; }
row(){ grep -o "<s [^>]*n=\"$1\"[^>]*>" <<<"$2" | head -1; }
defs(){ grep -o ' defs="[0-9]*"' <<<"$1" | head -1 | grep -o '[0-9]*'; }
hedged(){ grep -qE 'via="name"|prov="split"|~s|~n' <<<"$1"; }

# want: has (a proven row) | lacks (no row) | unproven (no row, or a hedged one) | present (a row, any provenance)
arm(){ # ARM TEXT SYM ROWNAME WANT
    local out r d good=
    out="$( callers "$3" )"; r="$( row "$4" "$out" )"; d="$( defs "$out" )"
    case $5 in
        has)      [ -n "$r" ] && ! hedged "$r" && good=1 ;;
        lacks)    [ -z "$r" ] && good=1 ;;
        unproven) { [ -z "$r" ] || hedged "$r"; } && good=1 ;;
        present)  [ -n "$r" ] && good=1 ;;
    esac
    if [ "${d:-0}" -lt 1 ]; then no "$1 $2  (premise: --callers=$3 matched no definition)"; return; fi
    if [ -n "$good" ]; then ok "$1 $2  (defs=$d; row: ${r:-none})"; else no "$1 $2  (defs=$d; row: ${r:-none})"; fi
}

arm P1a "renamed export-from pins createDeferred to createDeferredCore" src/shared/deferred.ts:createDeferredCore useRenamed has
arm P1b "...and the namesake createDeferred loses the caller" src/other/deferred2.ts:createDeferred useRenamed lacks
arm P2a "same-name export-from pins resolveStateDir" src/state/dir.ts:resolveStateDir useSame has
arm P2b "...and the namesake loses the caller" src/other/dir2.ts:resolveStateDir useSame lacks
arm P3a "export-star with ONE exporting target pins stringFlag" lib/flags.ts:stringFlag useStarFn has
arm P3b "...and the namesake loses the caller" other/flags2.ts:stringFlag useStarFn lacks
arm P4a "export-star pins t to the arrow const" ui/translate.ts:t render2 has
arm P4b "...and I18nManager.t loses render2" ui/translate.ts:I18nManager.t render2 lacks
arm P5a "const alias (translation.t): no edge to the arrow const t" ui/translate.ts:t render lacks
arm P5b "const alias (translation.t): no edge to I18nManager.t" ui/translate.ts:I18nManager.t render lacks
arm P6a "export { default as makeThing } from pins the default export" dflt/impl.ts:impl useDefault has
arm P6b "...and the namesake makeThing loses the caller" other/thing.ts:makeThing useDefault lacks
arm P7 "a chain at the hop bound (4 hops) pins" deep/d.ts:deepFn useDeep4 has
arm G1a "two star targets export pick: never proven to dup/a.ts" dup/a.ts:pick usePick unproven
arm G1b "two star targets export pick: never proven to dup/b.ts" dup/b.ts:pick usePick unproven
arm G2 "a bare package specifier is not chased" packages/lib/core.ts:core useBare lacks
arm G3 "a chain beyond the hop bound (5 hops) is not followed" deep/d.ts:deepFn useDeep5 unproven
arm G4 "a type-only re-export pins no call" types/mkimpl.ts:mk useTypeOnly unproven
arm G5 "a wrapper of a same-named function keeps today's edge" wrap/impl.ts:wrapped useWrapped present
arm G6 "a member read over a bodied namesake in its own module keeps today's edge" hoist/support.ts:Pinger useHoist present
arm G7 "a call result whose module declares the name itself keeps today's edge" errs/owner.ts:OwnerError useOwner present

# P5 premise: render's one call is counted (not dropped) — the call reaches the census as unresolved, never as a name match.
ce="$( "$BIN" "$FX" --no-cache --callees=ui/view.ts:render 2>/dev/null )"
if ! grep -q 'count="[0-9]*"' <<<"$ce"; then no "P5c premise: --callees=ui/view.ts:render returned no answer"
elif grep -q 'translate.ts' <<<"$ce"; then no "P5c render has a callee in translate.ts ($( grep -o 'count="[0-9]*"' <<<"$ce" | head -1 ))"
else ok "P5c render's t() binds nothing in translate.ts ($( grep -o 'count="[0-9]*"' <<<"$ce" | head -1 ))"; fi

# MULTI-ROOT: re-export hops through the workspace context (M1-M3).
MR="$TMP/mr"
m(){ mkdir -p "$( dirname "$MR/$1" )"; cat >"$MR/$1"; }
m else/lib/api.ts <<'TS'
export function run(): number {
  return 1;
}
TS
m else/lib/api3.ts <<'TS'
export function run3(): number {
  return 3;
}
TS
m work/app/other.ts <<'TS'
export function run(): number {
  return 2;
}
export function run2(): number {
  return 22;
}
export function run3(): number {
  return 33;
}
TS
m work/app/impl2.ts <<'TS'
export function run2(): number {
  return 20;
}
TS
m work/app/barrel.ts <<'TS'
export { run } from "../lib/api";
TS
m work/app/barrel2.ts <<'TS'
export { run2 } from "./impl2";
TS
m work/app/barrel3.ts <<'TS'
export { run3 } from "../../else/lib/api3";
TS
m work/app/main.ts <<'TS'
import { run } from "./barrel";
import { run2 } from "./barrel2";
import { run3 } from "./barrel3";
import { run as other, run2 as other2, run3 as other3 } from "./other";
export function go(): void {
  run();
  other();
}
export function go2(): void {
  run2();
  other2();
}
export function go3(): void {
  run3();
  other3();
}
TS
# marm ARM TEXT CALLER FILE WANT: the --callees answer of CALLER over both roots; WANT has (a proven row in FILE) | unproven (none,
# or a hedged one). Premise: the caller matched a definition and the answer judged at least one call site (count= + declined_calls=).
marm(){
    local out r d c k good=
    out="$( "$BIN" "$MR/work/app" "$MR/else/lib" --no-cache --callees="$3" 2>/dev/null | perl -pe 's/<!--.*?-->//g' )"
    r="$( grep -o "<s [^>]*p=\"$4:[0-9]*\"[^>]*>" <<<"$out" | head -1 )"; d="$( defs "$out" )"
    c="$( grep -o ' count="[0-9]*"' <<<"$out" | head -1 | tr -dc 0-9 )"; k="$( grep -o 'declined_calls="[0-9]*"' <<<"$out" | head -1 | tr -dc 0-9 )"
    case $5 in
        has)      [ -n "$r" ] && ! hedged "$r" && good=1 ;;
        unproven) { [ -z "$r" ] || hedged "$r"; } && good=1 ;;
    esac
    if [ "${d:-0}" -lt 1 ] || [ $(( ${c:-0} + ${k:-0} )) -lt 1 ]; then no "$1 $2  (premise: --callees=$3 matched defs=${d:-0} and judged $(( ${c:-0} + ${k:-0} )) call sites)"; return; fi
    if [ -n "$good" ]; then ok "$1 $2  (defs=$d, sites=$(( ${c:-0} + ${k:-0} )); row: ${r:-none})"; else no "$1 $2  (defs=$d; row: ${r:-none})"; fi
}
marm M1 "a labelled-only cross-root hop pins nothing: go is no proven caller of lib/api.ts:run" go lib/api.ts unproven
marm M2 "a same-root hop in a multi-root run pins run2 to app/impl2.ts" go2 app/impl2.ts has
marm M3 "a genuine on-disk cross-root hop pins run3 to lib/api3.ts" go3 lib/api3.ts has

# CACHE: the new export-value records survive the ingest cache (warm == cold).
"$BIN" "$FX" --cache="$TMP/c" --callers=ui/translate.ts:I18nManager.t >/dev/null 2>&1
"$BIN" "$FX" --cache="$TMP/c" --callers=ui/translate.ts:I18nManager.t >"$TMP/warm" 2>/dev/null
"$BIN" "$FX" --no-cache --callers=ui/translate.ts:I18nManager.t >"$TMP/cold" 2>/dev/null
if [ -s "$TMP/cold" ] && diff -q "$TMP/warm" "$TMP/cold" >/dev/null; then ok "CACHE warm == cold ($( wc -c <"$TMP/cold" | tr -d ' ' ) B)"
else no "CACHE warm != cold"; diff "$TMP/cold" "$TMP/warm" | head -6; fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
