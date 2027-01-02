#!/usr/bin/env bash
# qschemetripcheck.sh — the F2/X4 SCHEME-BUMP TRIPWIRE. B10.1a (ffcc618) changed the SEMANTICS of a
# cached quality Snapshot's dead set (added `isTestScriptPath` to `isDeadCandidate`) WITHOUT bumping
# `kQSnapCacheScheme` — the exact determinism hole that constant's own comment exists to prevent (a pre-fix
# blob served to a post-fix binary answers with the OLD, narrower dead-set semantics). This gate is a
# deliberately noisy CHANGE-DETECTOR, not a correctness check: it hashes the concatenated source text of the
# small manifest of "what a cached Snapshot means" functions listed in the comment block right above
# `kQSnapCacheScheme` in src/quality.h, and compares against a pinned hash committed beside it
# (test/qschemetrip.hash). The manifest is read straight out of that comment (one place, no drift between the
# doc and this gate) — see quality.h's "TRIPWIRE (test/qschemetripcheck.sh)" paragraph to grow/shrink it.
#
# A mismatch means the concatenated text of isDeadCandidate / isFixturePath / isTestScriptPath /
# serializeSnapshot / deserializeSnapshot / computeSnapshot changed since the hash was last pinned. Answer,
# in the SAME diff that touched one of those functions:
#   - did the SEMANTICS of what a cached Snapshot represents change (what counts as dead, what a clone
#     group's identity is, the on-disk blob shape)? → bump kQSnapCacheScheme in src/quality.h, THEN re-pin.
#   - refactor-only (rename/reflow/comment edit, no behavior change)? → just re-pin.
# Re-pin:  UPDATE_GOLDEN=1 test/qschemetripcheck.sh
#
#
# r27 P0.2 — THE EXTRACTION SIDE. Until now this gate hashed six quality.h functions and NEVER looked at
# ingest.cpp, and that blind spot is exactly why the qsnap cache shipped un-keyed on the parser version:
# 28c7d32 bumped `kParserVer` 28 -> 30 (correcting 80 wrong canonical ids) and nothing here noticed, because
# nothing here was watching the file where a cached Snapshot's MEANING actually comes from. A Snapshot's whole
# contents are a function of tree-sitter extraction, so ingest.cpp's `kCacheVersion`/`kParserVer` declarations
# are now part of the hashed manifest: bumping either trips this gate, whose answer is "update quality.h's
# kIngest*Mirror constants in the SAME diff, then re-pin". `test/qextractionkeycheck.sh` asserts the resulting
# equality; this gate is what makes you look.
#
# This is a pure source-text check — it does not build or run the ripwire binary.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
SRC="$ROOT/src/quality.h"
ING="$ROOT/src/ingest_cache.h"   # extraction-identity constants moved here (2026-08-29 ingest.cpp section split); the hashed CONCAT label keeps its historical spelling so the pin holds
PIN="$ROOT/test/qschemetrip.hash"
# RE-PIN LOG (the pin is a bare hash, so its justification has to live here).
# 2027-01-01, fix/sv-super-and-decisions (#1225 CodeRabbit round; rebased on main 9d58de0dc above #1224 on train/gpuhw-0102): RE-PINNED with UPDATE_GOLDEN=1.
#   Watched text: computeSnapshot fills Snapshot::locBarExempt (built by locBarExemptKeys), which is never serialized, so no
#   persisted field changes meaning: kQSnapCacheScheme unchanged. kParserVer and kIngestParserVerMirror stay at #1224's 500 and
#   kCacheVersion 66 (the branch bumps only the SV-only kSvExtractionRev to 2). Hash 951d1710ae…9b9c3d1502.
# 2027-01-01, lane gpu-hw CU-1 (fix/cuda-template-id-uses, C++/CUDA template-id / qualified / template-argument values; rebased on main
#   9d58de0dc): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 498 -> 500 (PLACEHOLDER above main's 498
#   and its rich 499; rich 501; the landing renumbers) with their history comments. kCacheVersion 66 and kQSnapCacheScheme unchanged.
#   Nothing else moved. Hash 91860aea02…d5aac69218.
# 2026-12-31, lane/qd-kinds-8, rebased on main ef90f654e (QD-KINDS step 8, refactor only): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: computeSnapshot's
#   per-symbol tangle call, recordTangleOf( snap, key, ing, s ) -> tangle_kind::record( ing, s, key, snap ). The recorder (and the
#   recordTangle / tangleRecorded it calls) moved word for word into src/qdkind_tangle.h; the packed record and its I/O stay in
#   quality.h. The tangle record means what it meant: kQSnapCacheScheme, kCacheVersion and kParserVer unchanged. Hash ae884e7959…fdbeeed47f.
# 2026-12-31, lane/qd-kinds-7, rebased on main ef90f654e (QD-KINDS step 7, refactor only): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: computeSnapshot's
#   dead-code call, addDeadSet( snap, ..., macroIds, facts.deadEvidence( ing ) ) -> deadcode_kind::record( ..., facts, snap ). The builder's
#   body moved word for word into src/qdkind_deadcode.h (the same predicate, keys and order; it reads Facts::macroIds and
#   Facts::deadEvidence itself). The dead set means what it meant: kQSnapCacheScheme, kCacheVersion and kParserVer unchanged.
#   addDeadSet was never in the manifest, and the record body still is not (it lives outside quality.h). Hash 1ecfe463dd…34a590e564.
# 2026-12-31, #552 PHP `use .. as`: RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror
#   496 -> 498 (placeholder above main's 496, whose rich tag is 497; rich 499) with their history comments: a PHP file now records its aliased
#   class imports, its namespaces and the class a static call names. kCacheVersion 66 and kQSnapCacheScheme unchanged. Hash 5ea4d8caa1…cd405e8f73.
# 2026-12-31, lane SWIFT-EXT (audit S1, Swift extension members owned by the extended type; rebased on main 20d77f9b1): RE-PINNED with
#   UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 484 -> 496 (PLACEHOLDER, rich 497; the landing renumbers).
#   kCacheVersion 66 and kQSnapCacheScheme unchanged. Nothing else moved. Hash e4c819fd51…05e814c188.
# 2026-12-31, fix/swift-params (S4, port of lane swift-params-073, rebased on main cff13912c): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text:
#   kParserVer and kIngestParserVerMirror 480 -> 484 (PLACEHOLDER above main's 480 and the open PR's 482 (#1190); rich 485; the landing
#   renumbers): a Swift callable's params= counts the def's own `parameter` children (ingest_metrics.h countDefChildParams).
#   kCacheVersion 66 and kQSnapCacheScheme unchanged. Nothing else moved. Hash e5002f80b5…3467c54598.
# 2026-12-31, train/community-1230 (#1168 landed after #1166 on main 597bca6ca): RE-PINNED with UPDATE_GOLDEN=1. Watched text:
#   kParserVer and kIngestParserVerMirror 478 -> 480 (rich 481), the landing number above #1166's 478; the PR's 474 placeholder
#   (entry below) sat above 464. kCacheVersion 66 and kQSnapCacheScheme unchanged. Nothing else moved. Hash 00f4e97ce3…33071cd4f1.
# 2026-12-30, train/community-1230 (#1166 landed after #1174 on main 597bca6ca): RE-PINNED with UPDATE_GOLDEN=1. Watched text:
#   kParserVer and kIngestParserVerMirror 476 -> 478 (rich 479), the landing number above #1174's 476; the PR's 466 placeholder
#   (entry below) sat above 464. kCacheVersion 66 and kQSnapCacheScheme unchanged. Nothing else moved. Hash 68a99a8b60…cb85b03585.
# 2026-12-30, train/community-1230 (#1174 landed on main 597bca6ca, which holds #1176): RE-PINNED with UPDATE_GOLDEN=1.
#   Watched text: kParserVer and kIngestParserVerMirror 474 -> 476 (rich 477), the landing number above main's 474 (#1176);
#   the PR's 476 placeholder sat above 472. kCacheVersion 66 and kQSnapCacheScheme unchanged. Nothing else moved. The regenerated
#   hash equals the PR's own pin below. Hash 805b46a12f…f8cdde2c1b.
# 2026-12-30, #1176 (#1124, PHP bases as @reference.base captures; merged as 597bca6ca without a log entry, added by train/community-1230):
#   RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 472 -> 474 (rich 475) with their history
#   comments. kCacheVersion 66 and kQSnapCacheScheme unchanged. Nothing else moved. Hash d931c249df…e7d95fad22.
# 2026-12-29, #1125: re-pinned with UPDATE_GOLDEN=1. kParserVer and kIngestParserVerMirror 472 -> 476
#   (placeholder) for the Ruby superclass query. kCacheVersion 66 and kQSnapCacheScheme unchanged. Hash 805b46a12f…f8cdde2c1b.
# 2026-12-29, #873 Swift follow-up, on main 9732d8ddd: RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 464 -> 466 (placeholder above main's 464 and its rich 465; rich 467; the landing renumbers): the Swift
#   steering walk reads guard and repeat-while conditions, and switch-arm names hide the outer local. kCacheVersion 66 and
#   kQSnapCacheScheme unchanged. Nothing else moved. Hash cd9bc47f14…71c2532ed0.
# 2026-12-29, fix/kotlin-base-captures-1122, rebased on main 9732d8ddd: RE-PINNED with UPDATE_GOLDEN=1. Watched text:
#   kParserVer and kIngestParserVerMirror 464 -> 474 (above the open PRs' 472, rich 473; this branch's rich tag is 475):
#   Kotlin base captures exclude function-type return types. kCacheVersion 66 and kQSnapCacheScheme unchanged.
#   No manifest function moved. Hash d931c249df…e7d95fad22.
# 2026-12-27, fix/query-depth-overflow (audit F8): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 470 -> 472 (placeholder above main's 470 (#1164, the Swift train); rich 473): vendored
#   tree_sitter/002 captures calls past tree depth 65 535, so a 470 record of such a file is stale.
#   kCacheVersion 66 and kQSnapCacheScheme unchanged. Nothing else moved. Hash fe31e1e515…6c8311a0b5.
# 2026-12-28, #1164 CodeRabbit round (train/swift-1153): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 469 -> 470 (placeholder) with their history comments: Swift closure-local and recovery-nested type scopes and
#   adopted-span inherit references move. kCacheVersion 66 and kQSnapCacheScheme unchanged. Hash 51b43dde28…5cf860e5f6.
# 2026-12-28, #1164 review fix round (train/swift-1153): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 468 -> 469 (placeholder above main's 464 (#1145) and the open branches' 464/465) with their history comments, so no
#   cache an earlier 468 binary of this train wrote is served. kCacheVersion 66 and kQSnapCacheScheme unchanged. Hash 15d50d4aeb…fb8f7ca777.
# 2026-12-28, #1126 Swift extension conformance (train/swift-1153, on main 9732d8ddd): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer and kIngestParserVerMirror 464 -> 468 (placeholder above main's 464 (#1145) and the open branches' 464/465;
#   the PR's 460; rich 469) with their history comments. kCacheVersion 66 and kQSnapCacheScheme unchanged. Nothing else moved. Hash 84ade3a681…0932a5e410.
# 2026-12-28, fix/cpp-std-receiver-edges (lane ATOMIC-EDGE, #1117), rebased on main f21ec11af: RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 463 -> 464 (placeholder above main's 463, train #1120; rich 465; the landing renumbers): a C++ std-template member
#   field records its std type (ingest_relations.h captureStdTemplateField). kCacheVersion 66 and kQSnapCacheScheme unchanged.
#   Nothing else moved. Hash bad5d7eaeb…4820c53b4e.
# 2026-12-28, community train 1227 (#1111, #1090, #1087) rebased onto main 7483d2d26: RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer and kIngestParserVerMirror 462 -> 463 (rich 464), the train's one landing number (the PRs'
#   placeholders: #1111 456 then 460, #1090 452 then 460, #1087 450; the train first landed as 460 on f5c5bb7bc). kCacheVersion 66
#   and kQSnapCacheScheme unchanged. Hash 782da1f2a5…8593954f8e.
# 2026-12-27, feat/ruby-example-group-self, review round: RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 460 -> 462 (rich 463) and the history comments of kCacheVersion 66 (LocalBindKind RubyBlockTaker is
#   the third kind it appends). PLACEHOLDERS: the landing renumbers. kQSnapCacheScheme unchanged. Hash 49647420b1…afdeb9b011.
# 2026-12-24, feat/ruby-example-group-self (on main 36028d41d): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 458 -> 460 (rich 461) and kCacheVersion and kIngestCacheVersionMirror 65 -> 66 (LocalBindKind
#   RubyGroupSelf and RubyGroupMixin appended), with their history comments. PLACEHOLDERS: the landing renumbers.
#   kQSnapCacheScheme unchanged; no manifest function moved. Hash 911bd5397a…17f8656856.
# 2026-12-21, #873 Dart steer walk (tangle-steer-dart-873): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 448 -> 458 (placeholder above #1055's 450, the Swift PR's 452 and #551's 456; rich 459).
#   kCacheVersion 65 and kQSnapCacheScheme unchanged. Nothing else moved. Hash d4ff1786b7…dbee1dd756.
# 2026-12-21, #551 Dart import capture (deps-dart-imports-551, the PR as written; superseded by the 2026-12-25 landing pin above):
#   RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 448 -> 456 (placeholder; rich 457).
#   kCacheVersion 65 and kQSnapCacheScheme unchanged. Nothing else moved. Hash 457884c51f…cdebcaf823.
# 2026-12-21, integration/train-073-final (the combined 0.7.3 train rebased onto main 8b38ad7c4, which holds #1075, #1073, #1074): RE-PINNED
#   ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 438 -> 448 (rich 449) with one history entry
#   per member in landing order (Zig #1079 440, Train E #1080 442, tangle lanes 0+1 444, #1078 446, community train 073c 448 for
#   #1049); the members' own pins (Zig 4d3fd2a060…, Train E 3f64c9f373…, tangle ce3c541237…, #1078's, community 073c's) are
#   superseded by this one, their log entries below kept as written. kQSnapCacheScheme 56 (#1036); kCacheVersion (65) unchanged. Hash d25062d4a4…9dbed0b7af.
# 2026-12-20, fix/go-grouped-params-937 (#937, maintainer round on PR #1078, rebased onto main 0b2b0acc9): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer and kIngestParserVerMirror 438 -> 446 (rich 447; the landing number above main's 438; the
#   PR's 438 before it) with their history comments; an EXTRACTION change (Go grouped parameters count
#   names, not declarations: `a, b int` is params=2). kCacheVersion 65 (#1071, main) and kQSnapCacheScheme unchanged;
#   no manifest function moved. Hash 202c6fd4a3…4e133d16.
# 2026-12-18, lane/tangle-dispatch-data-073 (on integration/train-073e 0ac7b5a5e): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched
#   text: kParserVer and kIngestParserVerMirror 442 -> 444 (rich 445) with their history comments: the tangle walk's steer
#   condition fix (lane 0) and lane 1's switch / match arms and Lua statement clock. kCacheVersion (64) and kQSnapCacheScheme
#   unchanged; no manifest function moved. Hash ce3c541237…3ceab6fed8d4.
# 2026-12-18, integration/train-073e (on main e2f4614af): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 436 -> 442 (rich 443; 438-441 held by Verilog and ZIG-LEXICAL-BIND), ONE bump for rs-macro-items
#   (the lane's 390, pin 5161a8ea76…), lostfix-gpu (390, pin 5161a8ea76…), go-receiver-params (396, pin c8603fc164…) and
#   coupling-narrow-a (392, pin ebba8e51b6…); the members' own pins and log entries are folded into this one. kCacheVersion
#   (64) and kQSnapCacheScheme unchanged; no manifest function moved. Hash 3f64c9f373…dc13357b0de.
# 2026-12-18, lane/zig-lexical-bind-073 (ZIG-LEXICAL-BIND, CR 4970999385 on #1070, rebased onto main e2f4614af): RE-PINNED ONCE with
#   UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 436 -> 440 (rich 441; above main's 436,
#   438-439 held by Verilog) with their history comments; an EXTRACTION change (a Zig `@"name"` whose quotes are needless is keyed `name`).
#   kCacheVersion (64) and kQSnapCacheScheme unchanged; no manifest function moved. Hash 4d3fd2a060…277a52e38.
# 2026-12-20, lane/verilog-step1-073 rebased onto main 0b2b0acc9 (#1072): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text:
#   main's kParserVer and kIngestParserVerMirror 438 (#1072) with this branch's kBuildParserVer / kBuildParserVerMirror, now
#   derived (kParserVer in a default build, kParserVer + kSvIdentityOffset = 55438 in an ON build). kCacheVersion 65 and
#   kQSnapCacheScheme unchanged. Nothing else moved. Hash 77d417b689…d7eaabbcc9.
# 2026-12-19, claude/quality-context-1219 (#1072) merging #1071 366170ae9: RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text:
#   kParserVer and kIngestParserVerMirror 436 -> 438 (rich 439): both sides held 436 for different extraction changes (lane3's
#   clone key, #1031's doc reading), so the merge takes one above both; kCacheVersion 65 unchanged. Hash e95349b317…9a7a45d629.
# 2026-12-18, claude/quality-context-1219 (lane3's clone-key change landed above main's Zig): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer and kIngestParserVerMirror 434 -> 436 (rich 437; lane3's placeholder 410 renumbered) with their
#   history comments. kCacheVersion (65) and kQSnapCacheScheme unchanged; no manifest function moved. Hash 4f6b8b382cc6.
# 2026-12-19, claude/localization-round-1218 (#1071) merging main e2f4614af (#1068 / #1031): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kCacheVersion and kIngestCacheVersionMirror 65 (noise tiers, this branch) with kParserVer and
#   kIngestParserVerMirror 436 (#1031, main) and its history comment. Nothing else moved. Hash d0421b6ec8…5d7190c0a8.
# 2026-12-18, claude/integration-1218-land (main 370e9c61f, with Zig, merged into integration-1218): RE-PINNED ONCE with
#   UPDATE_GOLDEN=1. Watched text: kCacheVersion and kIngestCacheVersionMirror 65 (noise tiers, this branch) with kParserVer
#   and kIngestParserVerMirror 434 (Zig, main). Nothing else moved. Hash f4a0452117…a150a2c02d.
# 2026-12-18, lane/verilog-step1-073 (optional SystemVerilog grammar, RIPWIRE_GRAMMAR_SYSTEMVERILOG, rebased onto main 73e68ea38
#   after Zig and #1068): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: new kBuildParserVer (ingest_cache.h) and kBuildParserVerMirror
#   (quality.h), = kParserVer (436) in a default build and 438 in an ON build (rich 439 unused; 436/437 are #1068's), now carried
#   by the cache header, auto-cache tail, qsnap and warm-snapshot keys. kParserVer, kIngestParserVerMirror (436), kCacheVersion (64)
#   and kQSnapCacheScheme unchanged; no manifest function moved. Hash 9ac372dec1…f25794e013.
# 2026-12-17, lane/community-1033-073r (#1031 / #1033 @muayyad-alsadi, rebased on main 370e9c61f): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer and kIngestParserVerMirror 434 -> 436 (rich 437; landing number above Zig's 434; the PR's 396, then 402 at its 12-16 rebase): a def's
#   indexed doc field reads the comment above its attribute and decorator lines. kCacheVersion (64) and kQSnapCacheScheme
#   unchanged. Hash 27c9ff63bb…966c577a5f.
# 2026-12-17, lane/zig-1058-073 (#1058 @csy20, Zig STEP 1 for #166, rebased onto main 24e1fcbc8): RE-PINNED ONCE with
#   UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 408 -> 434 (rich 435; the PR's 400, a placeholder
#   above main's 398 then) with their history comments; an EXTRACTION change (.zig files indexed via Lang::Zig,
#   queries/zig/tags.scm, vendored tree-sitter-zig 6479aa13). kCacheVersion 65 (#1071, main) and kQSnapCacheScheme unchanged;
#   no manifest function moved. Hash 2a76179baa…a97f8b428.
# 2026-12-18, claude/lane3-quality-b-1218 (per-language clone keywords + the `\\` continuation, test/clonerobustcheck.sh): RE-PINNED
#   ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 408 -> 410 (rich 411; a lane placeholder the
#   landing renumbers) with their history comments: the persisted clone key reads the body's language. kCacheVersion (65) and
#   kQSnapCacheScheme unchanged (the qsnap key carries the parser mirror); no manifest function moved. Hash b7a7f82aca…48a687db52f.
# 2026-12-18, claude/integration-1218 (noise tiers merged onto main ca1a2b426 + the pooled first pass): RE-PINNED ONCE with
#   UPDATE_GOLDEN=1. Watched text: both entries below meet. kCacheVersion and kIngestCacheVersionMirror 65 (noise tiers) with
#   kParserVer and kIngestParserVerMirror 408 (#1060). Nothing else moved. Hash 352ce10dce…556b1033900.
# 2026-12-16, lane/community-1060-073 (#1060 @thebrownhuman, Python class bases as @reference.base captures, on main 939ac80fb):
#   RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 398 -> 408 (rich 409; the PR's 390, a
#   placeholder above the 400-406 held by #1049, #1033, Train E and swift-params; the landing renumbers) with their history comments.
#   kCacheVersion 65 (#1071, main) and kQSnapCacheScheme unchanged; no manifest function moved. Hash 8f8c5e8787…c9897b14316.
# 2026-12-16, noise tiers (src/fornoisetier.h; FileHealth::copyrightHolder): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text:
#   kCacheVersion and kIngestCacheVersionMirror 64 -> 65 (the FILE record's eighth FileHealth u32, copyrightHolder). kParserVer
#   and kQSnapCacheScheme unchanged; no manifest function moved. Hash 38cd344a08…b27b782.
# 2026-12-14, integration/train-073a (#1025 + #1019 + #1024 on main 0531c7431): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer and kIngestParserVerMirror 388 -> 398 (rich 399; 390-397 are held by other open PRs), ONE bump
#   for #1019 (JS/TS/TSX generator function expressions, the PR's 373 and pin 72d0b7c92e…) and #1024 (Kotlin steering
#   locals, the PR's 376 and pin 0bc3019b7d…); the members' own pins and log entries are folded into this one. kCacheVersion
#   (64) and kQSnapCacheScheme unchanged; no manifest function moved. Hash 847de6d7b9…2b270b2b4581.
# 2026-12-12, lane sprint073r3/exportmacro (class-head export-macro blank, src/classheadmacro.h; test/exportmacrocheck.sh):
#   RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 386 -> 388 (rich 389, a lane
#   placeholder the landing renumbers) with their history comments; an EXTRACTION change (a `class LIB_API Name {` head is
#   re-parsed with the macro blanked), mirrored in the same diff. kCacheVersion 65 (#1071, main) and kQSnapCacheScheme unchanged; no
#   manifest function moved. Hash 4a0e841e6f…a3384513.
# 2026-12-10, integration/train-072c (assembled: lane/cr12-16 + lane/parked-ours + lane/npos-072 + lane/community-072c on
#   5e4fb2283): RE-PIN CHECKED ONCE with UPDATE_GOLDEN=1 on the combined tip; the hash did not move (14c7a799aa…73475c68be,
#   the parked-ours pin). The combined tree carries kParserVer and kIngestParserVerMirror 386 (rich 387): ONE bump above 384
#   for both the Clojure binding heads (parked-ours) and #596 Smali (community-072c), and kQSnapCacheScheme 54 (npos-072;
#   the constant itself is not in the hashed text). kCacheVersion unchanged (64). community-072c's own tip re-pin
#   (dce156dd3, the same 14c7a799 hash) is not taken: its entry is folded into this one.
# 2026-12-10, lane/parked-ours (cr-fix-072 on Train C, CodeRabbit #1009 #27/#28): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer and kIngestParserVerMirror 384 -> 386 (rich 387): a Clojure `clojure.core/let`-style or
#   `when-first` scope binds its names, so Clojure cx/ccx/nest move at ingest. kCacheVersion (64) and kQSnapCacheScheme (53)
#   unchanged. (The lane's own 372 -> 374 pin 56a0829085… on d0d7aabfa is not taken.) Hash 14c7a799aa…73475c68be.
# 2026-12-10, lane/npos-072 (npos-wrap / npos-stored / unsigned-wrap defect shapes, on integration/train-072c 44f8a75dc):
#   RE-PINNED ONCE with UPDATE_GOLDEN=1; the hash did not move (8fa10eb1d0…452437ed). kQSnapCacheScheme 53 -> 54 (three new
#   defect-shape facets in the cached site values; the constant itself is not in the hashed text) and none of the manifest
#   functions changed. kParserVer (384) and kCacheVersion unchanged.
# 2026-12-09, integration/train-072c (Train C + M5 items 6 and 35, on 8e794ddb2): RE-PINNED ONCE with UPDATE_GOLDEN=1 on the
#   final tree. Watched text, both moves kept: kParserVer and kIngestParserVerMirror 382 -> 384 (Train C, CR #1023 property
#   store) and kQSnapCacheScheme 52 -> 53 (BLOCK-HELD Snapshot::blockGroups, c32f69873). The two side pins (e6cd2738… and
#   82b2d20e…) each describe one move only and are not taken.
# 2026-12-09, lane/train-c (CodeRabbit #1023, PY-PROPERTY-READ `with ... as o.p` store): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer and kIngestParserVerMirror 382 -> 384 (rich 385; above train 072b's rich 383). Nothing else moved.
# 2026-12-09, train integration/train-072b (23 lanes incl. GO-DISPATCH, PRECR fixes, on main 13b5d56ff): RE-PINNED ONCE with
#   UPDATE_GOLDEN=1 on the train tip (re-verified after the last src commit); the members' own pins (torch-op-bridge,
#   resolver-gaps-r, qd-kinds-land-r, minified-lex/-neutral) are not taken.
#   Watched text: kCacheVersion and kIngestCacheVersionMirror 60 -> 64 (one bump above the lanes' 61-63: leaner-blob row
#   codec, minified-lex FileHealth, minified-neutral pruned-lex family, py-receivers rows); kParserVer and
#   kIngestParserVerMirror 372 -> 382 (rich 383; above the lanes' 374-380); the QD-KINDS refactor of computeSnapshot
#   (refactor only, as its own entries below say). kQSnapCacheScheme unchanged (52). Hash ebce2370e4…eff2aa45.
# 2026-12-08, lane/torch-op-bridge (TORCH-OP-BRIDGE): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 372 -> 378 (rich 379; TorchOp aliases + the Python torch.ops chain are an extraction change).
#   Nothing else moved: the same tree with kParserVer set back to 372 matches the train-072 pin 01dcce221b… exactly.
#   kQSnapCacheScheme and kCacheVersion unchanged.
# 2026-12-07, lane resolver-gaps-r (lane/resolver-gaps rebased onto integration/train-072 7828c4fa4): RE-PINNED with
#   UPDATE_GOLDEN=1 on the rebased sources. The rebase kept the train's pin (01dcce221b…), which describes the train's kParserVer
#   372; this branch carries the two resolver-gaps bumps below (kParserVer and kIngestParserVerMirror 372 -> 376, rich 377).
#   kCacheVersion (60) and kQSnapCacheScheme (52) are the train's, unchanged. Hash 0bc3019b7d…9401374af.
# 2026-12-07, lane/qd-kinds-migrate step 4 (QD-KINDS: coupling kind module): RE-PINNED ONCE with UPDATE_GOLDEN=1. REFACTOR ONLY:
#   computeSnapshot's coupling record is written by coupling_kind::record (qdkind_coupling.h: the same Facts::coupling value into
#   Snapshot::coupling). Proof no byte moved: a ripwire tracked-edit qsnap blob from the step-3 binary and from this one differ
#   in 16 of 5 494 539 bytes, offsets 17-24 (the header's producer identity) and the last 8 (the trailer checksum).
#   kQSnapCacheScheme unchanged. Hash 1f6141df24…7a240efec5.
#   QD-KINDS-LAND: rebased onto integration/train-072 7828c4fa4 and re-pinned there; the proof above is the pre-rebase one.
# 2026-12-06, lane/qd-kinds-migrate step 2 (QD-KINDS H7 + H8): RE-PINNED ONCE with UPDATE_GOLDEN=1. REFACTOR ONLY: computeSnapshot
#   hands addDeadSet the dead-kind evidence from Facts::deadEvidence (DeadEvidence: the same four builders in the same order, now
#   built once for both sides). Proof no byte moved: this repo's HEAD qsnap blob from the step-1 binary and from this one differ
#   in 16 of 5 503 487 bytes, the header's producer identity and the trailer checksum. kQSnapCacheScheme unchanged. Hash e9762407e4…a95d83ab2c.
#   QD-KINDS-LAND: rebased onto integration/train-072 7828c4fa4 and re-pinned there; the proof above is the pre-rebase one.
# 2026-12-06, lane/qd-kinds-migrate step 1 (QD-KINDS: Facts): RE-PINNED ONCE with UPDATE_GOLDEN=1. REFACTOR ONLY: computeSnapshot
#   reads its facts from quality::Facts (QdPassMemo and TreePasses merged into one object, gathered once per ingest:
#   recordNeeds | judgeNeeds replaces snapshotWalkWants' shared flag), the same derivations in the same order. Proof no byte
#   moved: a zulip tracked-edit qsnap blob from the step-0 base and from this binary differ in 16 of 15 971 356 bytes, offsets
#   17-24 (the header's producer identity) and the last 8 (the trailer checksum). kQSnapCacheScheme unchanged. Hash 9c5ed96649…e2a1a46c16.
#   QD-KINDS-LAND: rebased onto integration/train-072 7828c4fa4 and re-pinned there; the proof above is the pre-rebase one.
# 2026-12-08, lane minified-neutral (MINIFIED-NEUTRAL, owner option B): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kCacheVersion
#   and kIngestCacheVersionMirror 62 -> 63 (the FILE record ends with the pruned-def statistics family: per file, the dropped
#   minified-line defs' count, weighted length and per-subtoken df, model.h PrunedLexStats). kParserVer and kQSnapCacheScheme
#   unchanged: no extracted fact and no Snapshot record moves; the rows feed --for's BM25 corpus statistics only.
# 2026-12-08, lane minified-lex per line: RE-PINNED with UPDATE_GOLDEN=1. Watched text: kCacheVersion and kIngestCacheVersionMirror
#   61 -> 62 (the seventh FileHealth u32 now holds minifiedLineBytes); kParserVer and kIngestParserVerMirror 374 -> 376 (rich 377: only a
#   minified LINE of a code file loses facts, ingest_parsepool.h pruneMinifiedLineFacts). kQSnapCacheScheme unchanged (keyed on the
#   parser version through the mirrors; blob shape unmoved).
# 2026-12-07, lane minified-lex: RE-PINNED with UPDATE_GOLDEN=1. Watched text: kCacheVersion and kIngestCacheVersionMirror 60 -> 61
#   (the FILE record gains FileHealth::nlBytes); kParserVer and kIngestParserVerMirror 372 -> 374 (rich 375: a minified-suspect file
#   keeps its top-level defs only, ingest_parsepool.h keepTopLevelFactsOnly). kQSnapCacheScheme unchanged: the snapshot is already
#   keyed on the parser version through the mirrors, and its blob shape did not move.
# 2026-12-07, train integration/train-072 (train-072-s1 + #1008's train-072-qd + QD-SPEED-2 + QD-READ-POOL + QD-PRECISION on main
#   de39d3c84): RE-PINNED ONCE with UPDATE_GOLDEN=1 on the train tip. Watched text: kQSnapCacheScheme 49 (S1) -> 50 (perf-shape's
#   perfShapeBySym) -> 51 (debug-leftover's debugBySym + known byte; on disk placeholderBySym, debugBySym + known byte, perfShapeBySym,
#   as test/lib/qsnapblob.py walks them) -> 52 (QD-PRECISION: locBySym values leave documentation blocks out); kCacheVersion and
#   kIngestCacheVersionMirror 59 -> 60 (debug-leftover); kQualityKindNames 16. The members' own pins (older bases) are not taken.
#   Hash 01dcce221b…dc480bbc36a.
# 2026-12-06, lane resolver-gaps R2 (PY-RAISE-CTOR): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 374 -> 376 (rich 377): a bare `raise X` / `raise m.X` records the call X() when the file binds X
#   at module scope. kCacheVersion (59) and kQSnapCacheScheme (47) unchanged. Hash 01391967e2…770ce73.
# 2026-12-06, lane resolver-gaps R1 (PY-PROPERTY-READ): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 372 -> 374 (rich 375): Python attribute reads record RefRole::Subscript sites named after the attribute.
#   kCacheVersion (59) and kQSnapCacheScheme (47) unchanged. Hash 56a0829085…c3c3fcc.
# 2026-12-06, lane/qd-speed-2 (QD-SPEED round 2, serial one-read walk): RE-PINNED ONCE with UPDATE_GOLDEN=1. REFACTOR ONLY:
#   codeLocByNode's per-body loop moved into codeLocOfBody + codeLocSeed (the walk and the serial pass share them); computeSnapshot
#   first asks QdPassMemo::walkFiles to fill its per-file values in one read per file, and addDeadSet takes the register-macro ids
#   from the memo (the same registeredMacroSymbolIds value it computed itself). Proof no byte moved: a zulip tracked-edit qsnap blob
#   from the round-1 binary and from this one differ in 16 of 15 971 356 bytes, the header's producer identity and the trailer
#   checksum only; 72/72 identity stdout+rc on cpython/zulip/ccxt. kQSnapCacheScheme unchanged. Hash c2bb64cf86…d9769439.
# 2026-12-05, lane/qd-speed-1 (QD-SPEED round 1: lane/qd-snapshot-cost ac25c4ca8 + f26ca4fb2 cherry-picked onto the train tip
#   3cb1c47d5): RE-PINNED ONCE with UPDATE_GOLDEN=1. REFACTOR ONLY: computeSnapshot reads its quality keys, code lines, move
#   identities, public surface and coupling facts from QdPassMemo (QD-PASS-ONCE: the same derivations, kept so computeDelta does
#   not repeat them); the memo's one bodyHashSetsBySym pass now serves both bodyHashBySym (the folds) and v47 bodySetBySym (the
#   keys with two or more definitions), as the train's addKindPasses built them; the manifest functions that are whole-tree passes
#   gain a PROFILE_SCOPE_DESCRIBE line (compiled out unless -DRIPWIRE_PROFILE=ON). No record, key or blob byte changes, so
#   kQSnapCacheScheme stays the train's 49 (the lane's own pin e38dd1618d… on 89c597dd4 is not taken). Hash c6892e0059…f4f806c9.
# 2026-12-06, train-072-s1 quality-delta follow-up: RE-PINNED with UPDATE_GOLDEN=1. REFACTOR ONLY: the v49 super-linear record is
#   written and read by appendSuperLinearBlob / readSuperLinearBlob (both join the manifest, beside the body-set pair) instead
#   of inline code and two lambdas in serializeSnapshot / deserializeSnapshot. Same bytes; kQSnapCacheScheme stays 49.
#   Hash 5183f66794…0c294ec565.
# 2026-12-06, train-072-s1 (#758 silent-cap + QD-SUPERLINEAR S1 on main d0d7aabfa): RE-PINNED with UPDATE_GOLDEN=1 on the train
#   tip, ONE re-pin for both members (their own pins, 42/43 on older bases, are not taken). kQSnapCacheScheme 47 -> 48 (#758: the
#   defect-shape site SET grew by silent-cap; defectSitesOf reads its sites through defectSiteAtOf + FileLineTable, the same
#   newline table #868 built, now lazy) and 48 -> 49 (S1: the blob gains the super-linear site records and superLinearKnown after
#   the body-set record; the key folds loopLangsSchemeFold() + superLinearOffKey()). kParserVer and kCacheVersion unchanged. Hash b078105470…5fcabcdb87.
# 2026-12-04, lane qd-debug-leftover (rebased onto main 12-05: its 47 is 49; train-072 on train-072-s1's 49: 51): Watched text: kCacheVersion and kIngestCacheVersionMirror
#   59 -> 60 (the construct hits gain the debug-print shape tag); kQSnapCacheScheme 50 -> 51 (debugBySym + its known byte after
#   placeholderBySym). Re-pinned once at the train tip (see the train entry above when present).
# 2026-12-04, lane qd-perf-shape (rebased onto main 12-05: its 47 is 48; train-072 on train-072-s1's 49: 50): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kQSnapCacheScheme 49 -> 50 (a BLOB SHAPE change: the
#   Snapshot gains perfShapeBySym after placeholderBySym, the perf-shape kind's packed per-rule counts), serializeSnapshot and
#   deserializeSnapshot write and read that map, and computeSnapshot's addKindPasses fills it. kParserVer stays: no extraction change.
# 2026-12-04, int-071 round 2: RE-PINNED with UPDATE_GOLDEN=1, ONE re-pin for round 2 naming both reasons the watched text moved:
#   (1) lane CLONE-ROW-AT part 2 (#996 follow-up; its own re-pin folded in here): kQSnapCacheScheme 46 -> 47, a BLOB SHAPE change:
#   serializeSnapshot / deserializeSnapshot gain bodySetBySym (each overloaded key's sorted raw-body hashes: key, u32 count, the
#   hashes) and its known byte after the coupling record, written and read by appendBodySetBlob / readBodySetBlob (both now in
#   the manifest, with bodyHashSetsBySym; test/lib/qsnapblob.py walks the record); the reader VALIDATEs the count bound, key order
#   and sort. computeSnapshot's kind passes record the sets (and the folds) also when only the duplication kind is selected;
#   bodyHashesBySym is now foldBodyHashSets( bodyHashSetsBySym ), the same values. (2) kParserVer and kIngestParserVerMirror
#   370 -> 372 (rich 373) for the CX-PARITY review fixes. kCacheVersion unchanged (59). Hash 7e8d96d2b5…af28c64c51.
# 2026-12-04, int-071 (first 0.7.1 integration): RE-PINNED with UPDATE_GOLDEN=1, ONE re-pin for the integration. Watched text:
#   kParserVer and kIngestParserVerMirror 368 -> 370 (rich 371), one bump above every lane number for #997 Clojure control
#   metrics (367 on the train; its own re-pin 12328af3d dropped), ride-071 CUDA-CONST-DEFS (368) and CX-PARITY. kCacheVersion (59)
#   and kQSnapCacheScheme unchanged. Hash 6dc9329d8e…46a49f48.
# 2026-12-04, ride-071 CUDA-CONST-DEFS: RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror
#   366 -> 368 (rich 369; 367 is 366's rich tag): a module-scope CUDA memory-space variable with no `extern` takes its `;` as
#   bodyByte, so --defs reads it as a definition. kCacheVersion and kQSnapCacheScheme unchanged. Hash 25b0a34fc2…792c98a7.
# 2026-12-04, train-072 (cherry-pick of lane/no-arch-file c9e4136ba, #995 CYCLE-TYPECHECK-EXCLUDE): RE-PINNED with UPDATE_GOLDEN=1
#   on the train tip, ONE re-pin naming both reasons the watched text moved: (1) kCacheVersion and kIngestCacheVersionMirror 58 -> 59
#   (an include record gains the isDeferred u8: a Python import under `if TYPE_CHECKING:` or in a function body; the train was
#   still at 58, so the lane's 59 stands), and (2) kQSnapCacheScheme 45 -> 46 (the coupling blob gains CouplingSnap::deferred,
#   which new-cycle leaves out of its cycles; the lane's placeholder 45 is taken on the train by API-ARITY-PUBLIC-SET, so it
#   becomes 46). kParserVer stays 366 (the kCacheVersion bump already rejects every older blob). The lane's own pin is not taken.
#   Hash 6940677174…1d101f3d.
# 2026-12-03, train-072 r3-fixes quality-delta follow-up: RE-PINNED with UPDATE_GOLDEN=1. REFACTOR ONLY: computeSnapshot records a
#   public definition through recordPublicDef (publicApi + the public arity + its known flag, set by the first public definition),
#   deserializeSnapshot reads its three known bytes through one getKnown lambda, writeBaseline's arity lines moved to
#   writePublicArityLines. Same bytes, except that a snapshot with no public definition now records known 0 (it has no arity to
#   compare either way); kQSnapCacheScheme stays 45. Hash 416dee00e9…4716d871.
# 2026-12-03, train-072 r3-fixes API-ARITY-PUBLIC-SET: RE-PINNED with UPDATE_GOLDEN=1. Watched text: kQSnapCacheScheme 44 -> 45, and
#   serializeSnapshot / deserializeSnapshot / computeSnapshot gain publicParamsBySym + its known byte (a BLOB SHAPE change after
#   the publicApi set; test/lib/qsnapblob.py walks it). kParserVer and kCacheVersion unchanged. Hash ed035afd55…7eb7f7bb.
# 2026-12-03, train-072 r3-fixes: RE-DERIVED with UPDATE_GOLDEN=1 on the train tip. kParserVer and kIngestParserVerMirror
#   364 -> 366 (rich 367), ONE bump for the cherry-picked #993 (Java enhanced_for_statement, @inverteum) and #965 (Ruby
#   block nesting, @rdxrahul12); each re-pinned for 359 on its own branch, and that pin is not taken. Hash 165fea1c0a…63d43cdd.
# 2026-12-03, train-072 (integration/train-072 on main f75c4b4b7 + train-071): RE-DERIVED ONCE on the train tip with UPDATE_GOLDEN=1,
#   not taken from any member. ONE bump of each number above main: kParserVer and kIngestParserVerMirror 362 -> 364 (rich 365)
#   for #985 QD-METRIC-FIXES, #972 (#875 Lua ev, @HelloItsJustin) and #960 (#873 Lua steering locals, @thebrownhuman), each 364
#   on its own branch; kQSnapCacheScheme 43 -> 44 for #987/#991 (publicApi set) and #990 (coupling blob), which were 44, 45 and
#   45/46 on their branches (the entries below keep the branch numbers they were written with). kCacheVersion 58 unchanged.
#   #868's watched-text move (defectSitesOf's newline table, a counter) is instrument/refactor only, and the train's std:: ->
#   rw::sortutil ordered searches (searchcallcheck) answer the same (searchkernelcheck). Hash 69074b042f…61e1404eaa.
# 2026-12-02, #873 Lua steering locals (PLACEHOLDER numbers, the landing renumbers if a lane lands first): RE-PINNED with
#   UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 362 -> 364 (rich file tag 365): the QD-TANGLE steer walk
#   reads Lua (langfacts.h SteerDecl::Lua), so a Lua function's steer= and block facts move. kCacheVersion and kQSnapCacheScheme
#   stay: no record changes shape and no watched quality.h function moved.
#   The hash was RE-DERIVED on main 44a174986 (over #486's 362): 76d04c407a…099cfca5.
# 2026-12-03, #875 (PR #972), rebased onto upstream/main f75c4b4b7: RE-DERIVED with UPDATE_GOLDEN=1 on the final sources.
#   kParserVer and kIngestParserVerMirror 362 -> 364 (above historical rich 363; reserved rich 365): Lua ev coverage,
#   repeat loops and transparent do blocks. ONE-PARSE stamps both lean and rich blobs with 364.
#   kCacheVersion 58 and kQSnapCacheScheme 43 are unchanged from upstream: record shapes are unchanged.
# 2026-12-02, lane qd-coupling (#845 PR1, on main f75c4b4b7): RE-PINNED with UPDATE_GOLDEN=1. Watched text: serializeSnapshot /
#   deserializeSnapshot gain the coupling blob (Snapshot::coupling, src/qcoupling.h) and computeSnapshot's kind passes compute it;
#   the blob shape changed, so kQSnapCacheScheme 43 -> 45 (44 is api-surface-langs's);
#   then (owner: class level in PR1) the at="class" type facts joined the blob, 45 -> 46. train-072 lands both
#   as the train's one 43 -> 44 (see the 2026-12-03 train-072 entry above).
# 2026-11-30, lane quad-quality-rescans merged with origin/main 6cbc5cec5: RE-PINNED with UPDATE_GOLDEN=1. Only ONE
#   side had moved the pin since the merge base 40425ccea — main, 65f64fca68 -> 91316a50c4 — and this lane still carried the
#   base value while having already moved watched text, which is why qschemetripcheck was red on #868 before this merge. The
#   merge therefore keeps main's side and the re-derivation is this lane's own debt, not a merge resolution. Exactly TWO of
#   the 35 manifest functions differ from main, both from this lane and both INSTRUMENT-OR-REFACTOR ONLY:
#   defectSitesOf — a site's line number was `std::count( src.begin(), src.begin() + st.startByte, '\n' )` per site and is
#   now one pass collecting the file's newline offsets plus a `lower_bound` per site, which is the same number by definition
#   (the count of newline offsets strictly below the offset IS lower_bound's distance), plus the defect_line_bytes counter;
#   rustDropImplMethodIds — one `++qualityScanCounters().rustDropDefs` line and nothing else. Neither changes what a cached
#   Snapshot represents: no dead-set, clone-identity or blob-shape move, so kQSnapCacheScheme is UNTOUCHED at main's 42
#   (lane borrowed-verdict's), kDefectFacetMask still 15 and kLegacyFacetMasks still { 3, 7 }. kCacheVersion 57, kParserVer
#   354 and their quality.h mirrors are main's, untouched here. Hash 7554eb3b37…5307c9120.
# 2026-12-02, lane api-surface-more (stacked on lane/api-surface-langs 3ab4b3965): kQSnapCacheScheme 44 -> 45, no re-pin needed (the
#   watched text did not move). Ruby, PHP, Lua, Elixir, Dart, GDScript and Clojure rows of LangFacts::api now read a surface, so a
#   v44 blob's publicApi set lacks their definitions. Hash unchanged.
# 2026-12-02, lane api-surface-langs (on main 44a174986): RE-PINNED with UPDATE_GOLDEN=1. Watched text: computeSnapshot's
#   publicApi set reads publicapi::apiByNode (one public-API decision for every language) instead of the C/C++-header-only
#   isPublicApi, so a cached Snapshot's publicApi set means something new: kQSnapCacheScheme 43 -> 44. Blob shape unchanged.
#   Hash 833624d205…b15c6755. Rebased onto main f75c4b4b7 (main still at 43, so 44 is free): the watched text did not move, same hash.
# 2026-12-02, lane/qd-metric-fixes (QD-METRIC-FIXES): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 362 -> 364 (rich file tag 365): a braceless nested if nests (cc_isElseIfLink) and a C-family /
#   C# default: arm is no cyclomatic decision (cc_isDefaultArm), so cached ccx/nest/cx/ev values are stale.
#   kCacheVersion 58 and kQSnapCacheScheme 43 unchanged (no record shape moved).
# 2026-12-02, train 0.7.1 (integration/train-071, on main 44a174986 + #968): RE-PIN ONLY, kQSnapCacheScheme unchanged. #979
#   (SEARCH-KERNEL) re-pinned on its older base (kCacheVersion 57 / kParserVer 358); on this tip the watched text is main's
#   58/362 plus #979's std:: -> rw::sortutil ordered searches in pythonDispatchedMethodIds, isDeadCandidate, uncalledBody and
#   measureCallableNotItsContainer (the same order and results; searchkernelcheck's differential arm). No snapshot meaning moved.
#   The hash was RE-DERIVED on the train tip, not taken from either side: 736c6681c0…3087dd43.
# 2026-12-02, #486 rebase-landed onto #516's stacked branch (maint/land-516-r3, on main d46e04e80; r2 was on maint/land-516-r2) (#452, Swift @main entry type; @SeddonShen): RE-PINNED with
#   UPDATE_GOLDEN=1. Watched text: kCacheVersion and kIngestCacheVersionMirror 57 -> 58 (a def
#   record gains the entryDecl u8), kParserVer and kIngestParserVerMirror 360 -> 362 (rich file tag 363; 356/358/360 are
#   #889/#747/#516). kQSnapCacheScheme 43 unchanged.
#   The hash was RE-DERIVED on the rebased sources, not taken from either side: 7d18b619ab…7cfdfac.
# 2026-12-02, #516 rebase-landed onto main d46e04e80 (r3; r2 was on #747's branch maint/land-747 fb53f4eeb) (#448, route registrations read as `@route.def` tags captures;
#   @SeddonShen): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and
#   kIngestParserVerMirror 358 -> 360 (rich file tag 361; 356 is #889's and 358 #747's reservation). kCacheVersion 57 and
#   kQSnapCacheScheme 43 (#939's, below) stay: RouteDef records keep their shape and no watched quality.h function moved.
#   The hash was RE-DERIVED on the rebased sources, not taken from either side: 4a8b1d8cd1…8d435ea.
# 2026-12-01, lane qd-filescope-family (#939; written on ace637eed, rebased onto main 158aaa959 over #747's parser-358 pin):
#   RE-DERIVED with UPDATE_GOLDEN=1 on the rebased sources. kQSnapCacheScheme 42 -> 43:
#   the dead kind's file-scope call evidence (topLevelCalleeNameHashes, read by uncalledBody) is keyed by language family through
#   the new fileScopeCalleeKey, which joins the manifest, so a top-level call in one family no longer keeps a same-named function
#   of another family alive and a v42 blob's dead set means something else. kCacheVersion, kParserVer and their mirrors are
#   main's (kParserVer 358): no extraction change here. Hash 7acb72339c…58f50138.
# 2026-12-01, #747 rebase-landed onto main 4499bc210 (#548 arm 2, Clojure `#(f %)`: an anonymous function literal's symbol
#   head is a call; @IG-ABHINAV): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer and kIngestParserVerMirror 354 -> 358
#   (rich file tag 359; 356/357 are #889's reservation): queries/clojure/tags.scm gains an anon_fn_lit call pattern and
#   src/ingest_clojure.h clojureListHead accepts anon_fn_lit. kCacheVersion 57 and kQSnapCacheScheme 42 stay: no record changes
#   shape and no watched quality.h function moved. (The contributor's branch carried 344 and its own pin.)
# 2026-11-30, lane borrowed-verdict merged with origin/main a83ce6783: RE-DERIVED with UPDATE_GOLDEN=1 on the MERGED
#   sources, again for the reason the 11-28 entry gives: both sides had moved the pin since the merge base 028f02458a
#   (this lane -> 32501a484c, main -> 65f64fca68), so neither value describes the merged tree and a picked side would be
#   a stale pin wearing a resolution's clothes. Nothing in THIS lane changed since 11-28: kQSnapCacheScheme is still 42,
#   kDefectFacetMask still 15, kLegacyFacetMasks still { 3, 7 }. main is at scheme 41 / mask 7, so the 42 this lane
#   claims is still unique and the merge carries no second meaning for it. kCacheVersion, kParserVer and their quality.h
#   mirrors are main's (kParserVer 354), untouched here; the watched text moved only by main's own landings in the
#   61 commits this merge brings. Hash 91316a50c4…3b8903fd44a49a.
# 2026-11-28, lane borrowed-verdict merged with origin/main 763fb6cf9: RE-DERIVED with UPDATE_GOLDEN=1 on the MERGED
#   sources rather than taken from either side, because both sides had re-pinned (this lane 406ec22c68...aec80ce7a9, main
#   c3b283c28c...028f02458a) and a picked side can describe neither tree. This lane's own change:
#   kQSnapCacheScheme 41 -> 42: a NINTH defect-shape facet (borrowed-verdict, defectshape.h) takes the site value's facet
#   bits from three to four, so every site value in a v41 blob carries the old spelling and a head scan would read every
#   existing site as added. The manifest text moved in serializeSnapshot's neighbourhood only through DefectSiteAt (its
#   legacySite scalar became a legacySites array, one value per RETIRED facet mask, so a released defect-shape ack re-files
#   to its current key instead of re-reporting) and through the scheme constant and its comment. kCacheVersion and
#   kParserVer are UNTOUCHED, and so are their quality.h mirrors: nothing about extraction changed, only what a cached
#   Snapshot's defect-shape records mean. kParserVer and kIngestParserVerMirror are main's 354 (lane gskip-1), untouched
#   here. Hash 32501a484c…f3bfbbb0d4.
# 2026-11-27, lane gskip-1 (on main c42aca029): RE-PINNED with UPDATE_GOLDEN=1. kParserVer and kIngestParserVerMirror 352 -> 354
#   (PLACEHOLDER, rich 355): a C# generic member call keeps its receiver (ingest_binds.h csharpThroughGenericName) and a C/C++ macro
#   body's `name<..>(` is a call (ingest_relations.h macroTemplateArgsEnd). kCacheVersion and kQSnapCacheScheme unchanged. Hash 028f02458a…e7474d406a.
# 2026-11-27, lane rust-turbofish-callers (CR follow-up to #811, on main 17543d674): RE-PINNED with UPDATE_GOLDEN=1. kParserVer and
#   kIngestParserVerMirror 350 -> 352 (PLACEHOLDER, rich 353): the turbofish scan skips comments and takes an array type
#   (ingest_names.h pastGenericArgs). kCacheVersion and kQSnapCacheScheme unchanged. Hash c3b283c28c…77bc80f2.
# 2026-11-27, train m5-1126-4 merged with origin/main e00a29bfc (#819 ONE-PARSE merged): RE-DERIVED with UPDATE_GOLDEN=1 on
#   the MERGED sources rather than taken from either side, because both sides had already re-pinned (the train
#   406ec22c68...f091e15a6, main 232a5bc864...b818ce3b) and a picked side can describe neither tree. The derivation came back
#   EQUAL TO THE TRAIN'S value, and that is a result, not a shortcut that was available in advance: this pin covers the 35
#   manifest functions plus the extraction identity (kCacheVersion + kParserVer), the merged tree carries the train's 57/350,
#   and #819 moved none of the 35 bodies — so main's value differed only by its 56/342. kCacheVersion stays 57 and is now
#   above main's 56 (lane c1-one-parse), whose one-blob record shape — the subtoken dictionary before the defs and the
#   valueUse u8 on every ref — this merged tree also carries, so 57 describes BOTH changes. kParserVer and its mirror stay
#   350 (train m5-1126-5's landing renumber; main never moved off 342). kQSnapCacheScheme is UNTOUCHED: the extraction key
#   moves, the snapshot blob shape does not, and the qsnap key carries the producer identity.
# 2026-11-27, lane c1-one-parse (#819 ONE-PARSE) merged with origin/main fe284b2af: RE-PINNED ONCE with UPDATE_GOLDEN=1 on the
#   MERGED sources. Both sides had already re-pinned, so NEITHER value was correct: #819 carried 4410144026…e77d5831 and main
#   carried e640115f3e…ccbd8342 (the 11-26 cr-qd3 entry below). A merge that picks a side here ships a pin that describes
#   neither tree. #819 takes kCacheVersion 55 -> 56 and its kIngestCacheVersionMirror for the one-blob record shape (a
#   valueUse byte, 61 -> 62 B per ref record); kQSnapCacheScheme is UNTOUCHED, and the qsnap key carries the producer
#   identity, so no blob from another build is read. Hash 232a5bc864…b818ce3b.
# 2026-11-26, train m5-1126-5 (#769 + #778 on train m5-1126-3): RE-PINNED with UPDATE_GOLDEN=1. The landing renumber:
#   kParserVer and kIngestParserVerMirror take ONE number above both lanes' placeholders, 344 (#769, Rust turbofish calls,
#   rich 345) and 348 (#778, ObjC++ std::-qualified calls, rich 349) -> 350, rich file tag 351. kCacheVersion stays 57
#   (lane asserted-signal) and kQSnapCacheScheme is unchanged: the extraction key moves, and the snapshot blob shape does not.
#   Hash 0a151a98c9…87783b12.
# 2026-11-26, lane objcxx-std-qualified (on origin/main f7cfcec7a): RE-PINNED with UPDATE_GOLDEN=1. kParserVer and
#   kIngestParserVerMirror 342 -> 348 (PLACEHOLDER above drafts #769's 344 and the RESOLVER lane's possible 346, rich 349): an
#   ObjC++ (.mm) call written `std::X()` carries its std-rooted qualifier (ingest_names.h objcxxStdQualifierBefore). kCacheVersion
#   55 and kQSnapCacheScheme unchanged: the extraction key moves, the snapshot blob shape does not. Hash 7cacf91040…caef25.
# 2026-11-26, lane rust-turbofish-callers (on main 5f4b50415): RE-PINNED with UPDATE_GOLDEN=1. kParserVer and
#   kIngestParserVerMirror 342 -> 344 (PLACEHOLDER, rich 345): a Rust turbofish on a path function or a method is a call
#   (queries/rust/tags.scm), and a transcriber's `f::<T>(` is read as a call (ingest_names.h readCallPath). kCacheVersion and
#   kQSnapCacheScheme unchanged: the extraction key moves, the snapshot blob shape does not. Hash 366b3fa9c3…9030201c.
# 2026-11-26, lane asserted-signal (stacked on #770, 790ff59b5): RE-PINNED with UPDATE_GOLDEN=1. kCacheVersion and
#   kIngestCacheVersionMirror 54 -> 57 (the M5's ingest slot): queries/python/tags.scm records the `assert` statement as a call
#   reference named `assert`, so a v54 .py blob lacks those references. No record shape change; kParserVer 342 and
#   kQSnapCacheScheme 38 unchanged (the qsnap key carries the producer identity). Hash 159a79d30b…bd8253dc on the lane's
#   own base. RE-PINNED AGAIN on the merge with origin/main f18bba967 (#756 merged; main had moved kCacheVersion to 55, lane
#   tangle-rule, pin e4355917b4…b71344719): 57 stays above it, and both histories ride the mirror comment. Hash de4fefdaf4…5339dcdc.
# 2026-11-26, lane cr-qd3 (#750) rebased onto main f7cfcec7a (#743 TANGLE-RULE took kQSnapCacheScheme 40): RE-PINNED ONCE with
#   UPDATE_GOLDEN=1 from the rebased build. #750's scheme moves 39 -> 41 (one above main's 40; v39 never shipped). Watched text
#   is main's tangle-cap snapshot fields plus #750's defectSitesOf scans. kCacheVersion and kParserVer unchanged. Hash
#   e640115f3e…ccbd8342.
# 2026-11-25, lane cr-qd3 (rebased onto main fec2ab27c): RE-PINNED with UPDATE_GOLDEN=1. defectSitesOf (a manifest function) now also
#   scans Markdown and C/C++ string literals for the count-drift facet, and Bash tests for zero-evidence, so a cached snapshot
#   gains defect-shape sites of two new facets: kQSnapCacheScheme 38 -> 39 in the same diff (41 after the rebase above). kCacheVersion and kParserVer
#   unchanged (no extraction change). Hash 804f175a7e…b4c2507.
# 2026-11-26, lane silent-cap2 (on lane/cr-qd3 65289fd62): RE-PINNED with UPDATE_GOLDEN=1. defectSitesOf now also runs the
#   silent-cap scan over C++ files and resolves its pending sites against the tree's name sets, and defectSiteValue spells
#   facets 7 and 8 with the extension mark (count-drift's site values move), so a cached snapshot gains sites of a ninth
#   facet and holds stale count-drift values: kQSnapCacheScheme moves to 42 in the same diff (40 is #743's, 41 #750's). kCacheVersion and
#   kParserVer unchanged (no extraction change). Hash 60b6637b9d…329c15a6.
# 2026-11-28, lane silent-cap2 CodeRabbit round 1 (#758, on main 6d8d11fb9): RE-PINNED with UPDATE_GOLDEN=1. The silent-cap
#   scan's reads moved (a cut site's text is the whole cut expression, a static_assert ties by namespace, std::size of a
#   runtime container is no limit), all inside the still-unreleased v42 facet, so kQSnapCacheScheme stays 42 (main is at 41;
#   no v42 blob shipped). kCacheVersion and kParserVer unchanged (kParserVer 354 is main's, #842). Hash 1321c155a1…af7c8b4e.
# 2026-11-28, lane silent-cap2 CodeRabbit round 2 (#758, on main 6d8d11fb9): RE-PINNED with UPDATE_GOLDEN=1. deserializeSnapshot's
#   getDefectSites now VALIDATEs each site's facet (a record on an undeclared facet fails the blob as corrupt, so it is recomputed);
#   the blob shape and what a site means are unchanged, so kQSnapCacheScheme stays 42 (still unreleased). Hash ea304be1bf…5769f963.
# 2026-11-23, train ge3 rebased onto main 326dec9f4 (#721, lane GE721): RE-PINNED ONCE with UPDATE_GOLDEN=1 from the
#   rebased build (hash 4e92d58b18…50535f5b). Watched text moved by the train's qd-lessons-2 members (defectSitesOf's shell-cut
#   counter + legacySite, as on the 11-22 composed tip) on top of main's pin a606e48d5b…2f4e02ec, and by the CR721 fix
#   that a cut shell tree yields no unhandled-arm site (only a tree the nesting budget cut). No kParserVer,
#   kCacheVersion (54) or kQSnapCacheScheme (38) bump: the qsnap key carries the producer identity, so no blob from
#   another build is read.
# 2026-11-22, IN9 (the 0.7.0 train integration/070-cut-1121 merged with origin/main b576a95e3, which carries #715): RE-PINNED
#   ONCE with UPDATE_GOLDEN=1 on the merged sources. kParserVer and kIngestParserVerMirror 340/337 -> 342 (rich 343): ONE
#   number above BOTH sides' bumps (the train's 340, rich 341; main's 337, rich 338). kCacheVersion 54 and kQSnapCacheScheme 38
#   unchanged. Both sides' entries are kept below, the train's first, then main's. Neither side's hash (448c91aa07…d311066,
#   a57b75c512…5350ee08a9) can be right once kParserVer moves to 342. Hash a606e48d5b…2f4e02ec.
# 2026-11-22, lane m1b-tracked-dirs (on the train 0e32486b5): RE-PINNED with UPDATE_GOLDEN=1. kParserVer and
#   kIngestParserVerMirror 338 -> 340 (PLACEHOLDER, rich 341): the crawl admits a build/ dist/ out/ target/ directory git tracks
#   files under, and every materialized-tree ingest (computeHeadSnapshot among them) goes through ingest.h ingestTrackedTree so
#   the HEAD side crawls the same directories. kCacheVersion 54 and kQSnapCacheScheme unchanged: the extraction key moves, the
#   snapshot blob shape does not. Hash 448c91aa07…d311066.
# 2026-11-21, lane fx1-two-reds (on integration/070-1120 64b85a6b5): RE-PINNED with UPDATE_GOLDEN=1. kParserVer and
#   kIngestParserVerMirror 336 -> 338 (rich 339, above the train's rich 337): a Rust macro invocation's re-read drops a bare call
#   its own file's macro_rules! matcher spells as a literal word (ingest_rustmacroargs.h). kCacheVersion 54 and kQSnapCacheScheme
#   38 unchanged: the extraction key moves, the snapshot blob shape does not. Hash abdd393688…5a5182b.
# 2026-11-21, IN8 (owner ruling 135: train 1118a, #717 = the rebase of #716 onto main 5df5a26be, folded into the 0.7.0 train at
#   4b1f4516e): RE-PINNED ONCE with UPDATE_GOLDEN=1 on the merged sources. kParserVer and kIngestParserVerMirror 334/335 -> 336
#   (rich 337): ONE number above BOTH sides' bumps. kCacheVersion 54 and kQSnapCacheScheme 38 unchanged. Both sides' entries are
#   kept below, the 0.7.0 train's first, then train 1118a's. Hash 8ac0bab2fe…a32b9bd.
# 2026-11-21, IN8 (owner rulings 129/135: the 0.7.0 train integration/070-1121-local merged with main 8861b0d4d, which carries
#   #709): RE-PINNED ONCE with UPDATE_GOLDEN=1 on the merged build. kParserVer and kIngestParserVerMirror 332/333 -> 334 (rich
#   335): ONE number above BOTH sides' bumps. kCacheVersion 54 and kQSnapCacheScheme 38 are main's (the 0.7.0 line moved
#   neither). Both sides' entries are kept below, the 0.7.0 line's first, then main's. Neither side's hash (0.7.0's
#   0a4ba8ec92…6dc0274, main's 843630e84b…616ba25) can be right once kParserVer moves to 334. Hash 80e4bc57b7…8bd13d4.
# 2026-11-20, IN3 (owner ruling 92: the 0.7.0 integration branch integration/070-1120 = integration/070-candidate
#   + lane/r1b-priority + main ee8d1a50e): RE-PINNED ONCE with UPDATE_GOLDEN=1 on the merged tree. kParserVer and
#   kIngestParserVerMirror 317/331 -> 332 (rich 333): ONE number above BOTH sides' bumps, so a cache either side's
#   binary wrote is refused. kCacheVersion and kQSnapCacheScheme unchanged: the extraction key moves, the snapshot
#   blob shape does not. Both merged sides' entries are kept below, newest first (INT1's 2026-11-19, then main's
#   2026-11-18 train 1117d1 block). Hash 0a4ba8ec92…6dc0274, re-pinned from the merged build: neither side's
#   value (main's c1fefa06b4…f246ff2, INT1's 52505b79f1…2dd4dcbf) can be right once kParserVer moves to 332.
# 2026-11-19, INT1 (the 0.7.0 candidate, integration/070-candidate: lane/rt2-route + main d65f60c6d + lane BX2 minus FIX 2):
#   RE-PINNED ONCE with UPDATE_GOLDEN=1 on the merged tree. kParserVer and kIngestParserVerMirror 313 -> 317 (rich 318): ONE
#   number for BX2's two parser members, above main's 313/314 (TRAIN-1117b, below) and above both BX2 placeholders (313 and
#   315, its own entries below), so a cache a lane binary wrote under a placeholder is refused. kCacheVersion and
#   kQSnapCacheScheme unchanged: the extraction key moves, the snapshot blob shape does not (hash 52505b79f1…2dd4dcbf).
# 2026-11-21, lane land-715 (#715 by @himanchalkaushale, #548 arm 1: Clojure calls whose list head carries metadata; stacked on
#   train 1118a 4b1f4516e): RE-PINNED with UPDATE_GOLDEN=1 (hash a57b75c512…5350ee08a9). Watched text: kParserVer 335 -> 337
#   (rich file tag 338; the PR's 311/312 renumbered above the train's 335/336): queries/clojure/tags.scm accepts a meta_lit before a
#   list head and src/ingest_clojure.h clojureListHead skips it. quality.h's kIngestParserVerMirror moves with it. kCacheVersion 54
#   and kQSnapCacheScheme 38 stay: no record changes shape and no watched quality.h function moved.
# 2026-11-21, train 1118a (import-proved-splits, qual-ns-call-bind, cr705-edges, #711 ts paths alias; rebased onto main 5df5a26be,
#   #714 = train ge2): RE-PINNED ONCE with UPDATE_GOLDEN=1 from the rebased build (hash ffa77d0632…ae8d5cc3). kParserVer 335
#   (rich 336) is the train's number for qual-ns-call-bind, above main's 333/334; the other members change no extraction.
#   kCacheVersion 54 and kQSnapCacheScheme 38 stay main's (train ge2).
# 2026-11-19, lane qual-ns-call-bind (stacked on lane/import-proved-splits 4787d1ed0): RE-PINNED with UPDATE_GOLDEN=1. kParserVer
#   335 PLACEHOLDER (C++ using-declarations + namespace aliases recorded, ingest_binds.h kCppCallScopeFacts; mirrored in quality.h);
#   the train renumbers and re-pins. kCacheVersion and kQSnapCacheScheme unchanged.
# 2026-11-21, lane QD-LESSONS-2a (on main 8861b0d4d): RE-PINNED with UPDATE_GOLDEN=1 (hash 269831ba67…15a52a). defectSitesOf moved:
#   it takes an optional shell-cut counter (CR712-SHSTATUS-DEPTH) and each site record also carries its two-bit value
#   (legacySite, CR712-ACK-KEY-MASK), which computeSnapshot does not store. The blob shape is unchanged; the Bash scanners
#   now stop at the one nesting budget (64) instead of crashing (subshell/group/if) or cutting $( ) at 40, which changes
#   the site set only for a script nested that deep, and the producer identity keeps this build's blobs apart, so
#   kQSnapCacheScheme stays 38 (the cr-qd-kinds-068 fix-round-1 precedent below).
# 2026-11-20, train 1117d2-s (std-namesake, rust-reexport, rust-modalias-glob, rust-self-chain, rust-macro-args,
#   rust-path-unhedged, redact-touch, qd-swap, qd-similar-default, py-class-spray; rebased onto main ee8d1a50e, #705 = train 1117d1):
#   RE-PINNED ONCE with UPDATE_GOLDEN=1 from the rebased build (hash 14b63d9888…d246329). kParserVer 333 (rich 334) replaces the
#   members' placeholders 315/317/319 (each lane's hash was that lane alone), above main's 331/332 (train 1117d1). kCacheVersion
#   53 (rust-self-chain's RecvCall, its placeholder kept: no other member moves it; main 52). kQSnapCacheScheme stays 34.
# 2026-11-20, train ge2 (rebase of qd-false-rows, qd-tangle, qd-lessons-1, qd-shrink-pair / qd-va-forms, qd-unchecked-status,
#   qd-unhandled-arm / sort-unique onto main ee8d1a50e): RE-PINNED ONCE with UPDATE_GOLDEN=1 from the composed build (hash
#   77be420969…d95b8ba). kQSnapCacheScheme 38 (the members' 35/36/37/38, each that lane alone; the highest is the one value);
#   kCacheVersion 54 (qd-tangle); kParserVer 331 stays (main's). The members' entries below are their lane-alone pins.
# 2026-11-20, lane QD-UNHANDLED-ARM (over lane/qd-unchecked-status ebf7240f3): RE-PINNED with UPDATE_GOLDEN=1. kQSnapCacheScheme
#   37 -> 38: a sixth defect-shape facet (unhandled-arm) adds sites, defectSitesOf builds a tree-wide C/C++ enum table, scans
#   C files holding a switch and every Bash file (not test scripts only). No blob shape change; kParserVer / kCacheVersion
#   unchanged. The train may renumber the scheme.
# 2026-11-19, lane QD-UNCHECKED-STATUS (E3b, over lane/qd-va-forms 7f98c7ab4): RE-PINNED with UPDATE_GOLDEN=1. kQSnapCacheScheme
#   35 -> 37 (36 is qd-tangle's reservation): a defect-shape site value carries its facet in three low bits, not two (a fifth facet,
#   unchecked-status), so every stored site value moves; defectSitesOf now scans C files and every Python file. No blob shape
#   change; kParserVer / kCacheVersion unchanged. The train may renumber the scheme.
# 2026-11-19, lane QD-VA-FORMS (E0, over main 33f7a1eac): RE-PINNED with UPDATE_GOLDEN=1. kQSnapCacheScheme 34 -> 35: defectSitesOf
#   drops its `grep` prefilter for Bash (every test script is read) and the vacuous-assert facet it calls (defectshape.h, outside
#   the manifest) now walks exit-status dataflow, so the stored site set moves; a v34 blob would read every new-form site as added.
#   No blob shape change; kParserVer / kCacheVersion unchanged. The train may renumber the scheme.
# 2026-11-19, lane QD-TANGLE (stacked on lane/qd-false-rows): RE-PINNED with UPDATE_GOLDEN=1. kQSnapCacheScheme 34 -> 36 (35 is
#   lane qd-va-forms'): the snapshot gains the tangle map (tangleBySym) and its known byte; computeSnapshot records it
#   (recordTangleOf), serialize/deserializeSnapshot carry it, and kCacheVersion 54 carries RawDef::steer/deepDispatch/nestArmCut.
# 2026-11-18, train 1117d1-r (the 1117d1 stack rebased onto main 7f461e33b, #687): RE-PINNED ONCE with UPDATE_GOLDEN=1 from the
#   rebased build (hash c1fefa06b4…f246ff2). kParserVer 331 (rich 332) stays, above main's 313/314 (#688): the 331 note now sits
#   above main's 313 note in ingest_cache.h and the quality.h mirror. kQSnapCacheScheme stays 34.
# 2026-11-18, train 1117d1 (rebase-stack on main c565a3fad: cpp-base-by-name, go-cpp-edges, cpp-ptr-alias, overload-split,
#   small-edges-1118, edge-strays-1118): RE-PINNED ONCE with UPDATE_GOLDEN=1 from the composed build (hash c1fefa06b4…f246ff2).
#   kParserVer 331 (rich 332) replaces the members' placeholders 317/321/323/327/329 (entries below; each lane's hash was that
#   lane alone), above main's 311/312 and #688's 313/314. kQSnapCacheScheme stays 34.
# 2026-11-18, lane edge-strays-1118 (base main 9087eb59c): RE-PINNED with UPDATE_GOLDEN=1. kParserVer 309 -> 327 (placeholder above
#   the open lanes; the train renumbers) with quality.h's kIngestParserVerMirror: a Rust call written through a bracketed type
#   (`<Where as Command>::run`) is qualified by the type it names (ingest_names.h rustBracketedQualifier). kQSnapCacheScheme stays
#   34: no quality function on the manifest changed, and a cached Snapshot is keyed on the parser version already.
# 2026-11-18, lane small-edges-1118 (base main 9087eb59c): RE-PINNED with UPDATE_GOLDEN=1. kParserVer 309 -> 323 (PLACEHOLDER, the train
#   renumbers; mirrored in quality.h): a Go method expression `(*T).m` is a Value row (ingest_valuerefs.h methodValueAt). kQSnapCacheScheme
#   stays: the parser key already keys the qsnap cache on extraction.
# 2026-11-18, lane overload-split (base main 9087eb59c; PLACEHOLDER, the train renumbers): RE-PINNED with UPDATE_GOLDEN=1.
#   Watched text: kParserVer 309 -> 329 (mirrored in quality.h's kIngestParserVerMirror): ingest_binds.h goQualifiedWhole unwraps a Go
#   generic_type, so a field `addrs.Set[addrs.Module]` records its qualified class. kQSnapCacheScheme stays: the parser key already
#   keys the qsnap cache on extraction.
# 2026-11-17, lane go-cpp-edges (base main 9087eb59c): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer 309 -> 317
#   (placeholder, mirrored in quality.h): a Go result written as a generic instantiation records its ReturnType. kQSnapCacheScheme
#   stays: the parser key already keys the qsnap cache on extraction, and no watched function moved.
# 2026-11-17, TRAIN-1117b (lanes land-426 + land-606 stacked over main c565a3fad): RE-PINNED with UPDATE_GOLDEN=1 in the train's
#   re-pin commit. kParserVer and kIngestParserVerMirror 311 -> 313 (rich 314): ONE number for both members, above main's 311/312
#   (#420, landed by TRAIN-1117a-r #686). kQSnapCacheScheme unchanged: the extraction key moves, the snapshot blob shape does not.
#   - land-606 (#446 round 2, @SeddonShen; its placeholder 316): Java base clauses are read as @reference.base captures.
#   - land-426 (#355, PR #426 by @conka8; its placeholders 216, then 311): the tags pass evaluates tags.scm's string
#     predicates, and Elixir's keyword tables move into queries/elixir/tags.scm.
# 2026-11-18, lane BX2 FIX 8 (C-family parameter slot facts): parser tag 313 -> 315 (rich 316) and mirror move together
#   (a placeholder the train renumbers). kCacheVersion and kQSnapCacheScheme stay unchanged. Re-derived ONCE with UPDATE_GOLDEN=1
#   (hash ddac96863e…ed98cff).
# 2026-11-18, lane BX2 FIX 5 (Rust transcriber calls, base integration/0.6.11-batch 259352fc0): parser tag 311 -> 313 (rich 314)
#   and mirror move together (a placeholder the train renumbers). kCacheVersion and kQSnapCacheScheme stay unchanged. Re-derived
#   ONCE with UPDATE_GOLDEN=1 (hash 29a3c7f42e…5c4f976).
# 2026-11-17, train 1117a-r (rebase-stack on main 9087eb59c: naming-wordy prefix, tidy-681, #420, #473, #540, ROW-MANIFEST): RE-PINNED ONCE
#   with UPDATE_GOLDEN=1 from the composed build (hash d208bb4995…e892919). It carries the two entries below together: #420's parser tag
#   311 (rich 312) and tidy-681's codeLocByNode text; each lane's own hash named below was that lane alone. No constant moves; #682 leaves it.
# 2026-11-17, C# import captures (#358 1a, @LaimaWu; lands #420 rebased onto main 5139f7840): parser tag 309 -> 311 (rich 312)
#   and mirror move together (the PR's 196 -> 198, renumbered above main). Import-free deep containers cease to be partial;
#   kCacheVersion and kQSnapCacheScheme stay unchanged. Re-derived ONCE with UPDATE_GOLDEN=1 from the rebased build (hash
#   1aec99a6d9…4083c76); extraction identity remains part of the quality snapshot key.
# 2026-11-17, lane tidy-681 (clang-tidy #681, base main 5fb68b71a): RE-PINNED with UPDATE_GOLDEN=1. kQSnapCacheScheme stays 34:
#   codeLocByNode's move-cid store moved out of an if condition (bugprone-assignment-in-if-condition); the same slot is written
#   and the same early return taken, so no cached Snapshot means anything new.
# 2026-11-17, lane std-namesake (base main 9087eb59c; PLACEHOLDER, the train renumbers): RE-PINNED with UPDATE_GOLDEN=1.
#   Watched text: kParserVer 309 -> 317 (above rust-macro-args' 315/316), mirrored in quality.h: a Rust binding written as a
#   standard type keeps its spine on the tombstone. kQSnapCacheScheme stays: no watched function moved, and the parser key
#   already keys the qsnap cache on extraction.
# 2026-11-18, lane rust-self-chain (base main 9087eb59c): RE-PINNED ONCE with UPDATE_GOLDEN=1 (ab701560… -> 7e577375…). Watched text:
#   kParserVer 309 -> 319 (rich 320) and kCacheVersion 52 -> 53 (LocalBindKind RecvCall appended), both PLACEHOLDERS the train
#   renumbers, with quality.h's two mirrors in the same commit. kQSnapCacheScheme stays: no watched quality.h function moved.
# 2026-11-17, lane rust-macro-args (base main 5139f7840): RE-PINNED with UPDATE_GOLDEN=1. kParserVer 309 -> 315 (placeholder above the
#   open lanes; the train renumbers) with quality.h's kIngestParserVerMirror: the calls written inside a Rust macro invocation's
#   arguments are references (ingest_rustmacroargs.h). kQSnapCacheScheme stays 34: no quality function on the manifest changed, and
#   a cached Snapshot is keyed on the parser version already.
# 2026-11-15, lane land-499-500 fix 1 (CodeRabbit on #668, merged over main d68b57456): RE-PINNED with UPDATE_GOLDEN=1,
#   kQSnapCacheScheme 33 -> 34 (quality.h's v34 note). rustTestAttributed reads each top-level attribute on a line
#   (classifyRustAttributeLine, rustAttributeClose: both join the manifest), so the Rust dead set moves; registeredMacroSymbolIds
#   takes a RegisterRule so inertRegisterMacroNames asks the macro-call half alone (a config warning, not a dead-set input).
# 2026-11-15, lane land-499-500 (qd fix): RE-PINNED with UPDATE_GOLDEN=1. kQSnapCacheScheme stays 33: isDeadCandidate is split
#   into uncalledBody (the structural half, now on the manifest) and the invoked half, with the same answers and the same
#   exemptedByRegisterMacro; forEachSymbolBody passes the whole file to a four-argument visitor (forEachSymbolFile folded in).
# 2026-11-15, lane land-499-500 (review fix over both merges): RE-PINNED with UPDATE_GOLDEN=1. kQSnapCacheScheme stays 33:
#   isDeadCandidate also sets exemptedByRegisterMacro for a Rust test the test-runner rule exempts first when registersItself holds
#   it (a delta-time COUNT, register-macro-excluded=; the dead set is the same).
# 2026-11-15, lane land-499-500 (+ #500 merged over #499): RE-PINNED with UPDATE_GOLDEN=1 on the merged tree. #500's
#   kQSnapCacheScheme bump lands as #499's 32 + 1 = 33 (quality.h's v33 note). Its 2026-11-02 entry is kept below.
# 2026-11-15, lane land-499-500 (main 0217049f2 + #499 merged): RE-PINNED with UPDATE_GOLDEN=1 on the merged tree. #499's
#   kQSnapCacheScheme bump lands as main's number + 1 = 32 (quality.h's v32 note). Its 2026-11-02 entry is kept below.
# 2026-11-14, TRAIN-1111h, member 5 (lane failure-default): RE-PINNED with UPDATE_GOLDEN=1 on the merged tree. The lane bumped
#   kQSnapCacheScheme 29 -> 30 against main; qd-rename-identity already took 30 in this train, so failure-default lands as 30 -> 31
#   (main's number + 1 after the earlier member). kCacheVersion 51 -> 52 is kept as the lane made it (main is 51). Both lanes' log entries
#   are kept below.
# 2026-11-14, TRAIN-1111h (main 67b08d46b + lane qd-rename-identity): RE-PINNED with UPDATE_GOLDEN=1 on the merged tree. Main's
#   kQSnapCacheScheme was 29 (#650 qd-constructs and #649 macro-p0 kept it), so the lane's bump lands as main's number + 1 = 30; both
#   log entries below are kept (the lane's bodyCidBySym blob change and the 1111g kCacheVersion/kParserVer entries watch different text).
# 2026-11-14, lane qd-rename-identity (base main 44f7d3326): RE-PINNED with UPDATE_GOLDEN=1, kQSnapCacheScheme 29 -> 30. A BLOB SHAPE
#   change: the Snapshot gained bodyCidBySym (computeSnapshot records moveCidOf of every callable; serialize/deserialize carry it), and
#   codeLocByNode returns that identity for every callable beside the over-bar one. The manifest gains recordMoveIdentity (the per-key MAX
#   both identity maps record).
# 2026-11-18, lane cpp-ptr-alias (base main 9087eb59c): RE-PINNED with UPDATE_GOLDEN=1. Watched text: kParserVer 309 -> 321 (PLACEHOLDER,
#   mirrored in quality.h): a C++ Type / ParamType record carries kDirectDeclaratorBit (an EXTRACTION change); kQSnapCacheScheme stays:
#   the parser key already keys the qsnap cache on extraction.
# 2026-11-14, lane failure-default (merged with main be84a97de): RE-PINNED with UPDATE_GOLDEN=1 on the merged tree, kQSnapCacheScheme 29 -> 30 (landed as 30 -> 31 in TRAIN-1111h). A BLOB SHAPE change: the Snapshot
#   gained failureDefaultBySym (serialize/deserialize carry it after maskReportBySym), and maskBySym / maskReportBySym now count the
#   error-masking failure-default facet (constructCountsBySym through tallyMaskHit).
#   Also kCacheVersion 51 -> 52 (with quality.h's mirror): the ingest record's construct hits gain the failure-default shape tag
#   (lintrules.h kConstructShapeTags), so a record an older build wrote, which lacks those hits, is a miss.
# 2026-11-14, TRAIN-1111g (main d624cff5f + lane qd-constructs): RE-PINNED with UPDATE_GOLDEN=1 on the merged tree; both log entries
#   below are kept (main's entry-ceiling 27 -> 29 and the lane's kCacheVersion 50 -> 51 touch different watched text).
#   Re-pinned again after lane macro-p0 (kParserVer 307 -> 309, mirrored in quality.h; kQSnapCacheScheme stays: the parser key already
#   keys the qsnap cache on extraction).
# 2026-11-13, lane qd-constructs (base main cd04d477e): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kCacheVersion 50 -> 51: a file record carries the --quality-delta construct hits (u32 count + 9-byte rows, ingest_cache.h),
#   found in the parse worker (ingest_astquery.h collectConstructHits); quality.h's kIngestCacheVersionMirror with it. kQSnapCacheScheme stays:
#   no watched function moved and findQualityConstructs returns the same hits (test/qdconstructscheck.sh compares carried against re-parsed).
# 2026-11-13, lane entry-ceiling MOVES (after the main merge e57136074): RE-PINNED with UPDATE_GOLDEN=1, kQSnapCacheScheme 28 -> 29. A
#   BLOB SHAPE change: the Snapshot gained moveSketchBySym (recordMoveSketches fills it beside moveCidBySym; serialize/deserialize carry
#   it), and codeLocByNode now returns the sketch with the identity. The manifest gains moveSketchOf and recordMoveSketches.
# 2026-11-12, lane entry-ceiling MOVED-BODY (same lane, next commit): RE-PINNED with UPDATE_GOLDEN=1, kQSnapCacheScheme 27 -> 28. A BLOB
#   SHAPE change: the Snapshot gained moveCidBySym (computeSnapshot fills it, serialize/deserializeSnapshot carry it); the manifest
#   gains moveCidOf, the identity it stores.
# 2026-11-12, lane entry-ceiling EXTENT-CTOR (base main 0b8f0bf8d; PLACEHOLDER, the train renumbers): RE-PINNED with UPDATE_GOLDEN=1,
#   kQSnapCacheScheme 26 -> 27. The manifest gains codeLocByNode and measureCallableNotItsContainer. Watched text: computeSnapshot
#   zeroes the code lines of a container that shares its canonical id with a callable (C++ Foo and Foo::Foo), so the locBySym VALUES
#   a v26 blob holds moved for every such class.
# 2026-11-10, lane qd-fixes-1 (base main b8032471f): RE-PINNED ONCE with UPDATE_GOLDEN=1, kQSnapCacheScheme 25 -> 26.
#   Watched text: isDeadCandidate exempts Go/Rust test-runner entry points (testRunnerInvokedSymbol, QD-TEST-DEAD), and the clone
#   set computeSnapshot stores also holds every pair the baseline's clone relation implies (pushExactGroupPairs / pushTwinWidenedPairs,
#   QD-CLONE-FALSE-GATE): both record SETS a v25 blob holds moved, so the scheme moved with them.
#   Re-pinned again in the same lane after a qd-driven split of isDeadCandidate's two runner clauses into one (no behaviour change).
# 2026-11-10, #538 (#446 round 1, C++ base clauses as @reference.base captures) merged with main 45caf6a00: RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer 305 (above main's 303 and the PR head's 304); quality.h carries kIngestParserVerMirror 305. kQSnapCacheScheme stays: no watched function moved.
# 2026-11-08, merge of main 45c2deb24 (#572 docs-units, #577 clones-persist) into lane proto-index: RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: both sides' bumps together, kParserVer 303 (this lane, .proto indexed) and kCacheVersion 50 (#577, def record clone key);
#   quality.h carries kIngestParserVerMirror 303 and kIngestCacheVersionMirror 50. kQSnapCacheScheme stays: neither side moved a watched function.
# 2026-11-07, lane clones-persist (base main e4432b48; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kCacheVersion 49 -> 50: a def record ends with a clone-key presence u8 and, for a keyed Function/Method, its u64 clone key (src/ingest_parsepool.h rawDefCloneKey), so a warm
#   findClones keys bodies with no file I/O; quality.h's kIngestCacheVersionMirror with it. kParserVer and kQSnapCacheScheme stay: no
#   extraction changes and findClones returns the same groups (it re-reads and compares the real strings of every shared key).
# 2026-11-06, lane proto-index (merged over main bb1806df1 at 301/49; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer 301 -> 303 (rich 304; above #538's 302): .proto files are indexed (Lang::Proto, queries/proto/tags.scm);
#   quality.h's kIngestParserVerMirror with it. kCacheVersion stays 49 (no record changes shape) and kQSnapCacheScheme stays as main has
#   it: no watched quality.h function moved.
# 2026-11-05, lane warm-direct (base lane/warm-rewrite 630a90e3d, merged over main at kParserVer 301; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kCacheVersion 48 -> 49: the FILE record's head gains the eight family counts (a warm run plans from heads and decodes in
#   the parse worker); quality.h's kIngestCacheVersionMirror with it. kParserVer and kQSnapCacheScheme stay: no extraction or watched
#   quality.h function moved.
# 2026-11-04, #478 gap 2 (rebased onto main 50bc05e8 at 299/300; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer 299 -> 301 (rich 302): an aliased Python `import a.b as c` records the Include target `a.b`, not `a.b as c`;
#   quality.h's kIngestParserVerMirror with it. kCacheVersion stays 48 and kQSnapCacheScheme stays as main has it: no record changes shape
#   and no watched quality.h function moved. Supersedes the branch's 2026-11-01 entry (base b0f7e2fc, 283 -> 285).
# 2026-11-03, lane index-alias-const (base main 824847bd, merged over main 6bae81c6 at 291/292; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer 289 -> 293 (rich 294; above 285-292 taken by #504 #506 #512 #513): C++ alias forms are definitions
#   (src/aliasdef.h); quality.h's kIngestParserVerMirror with it. kCacheVersion stays 48 (no record changes shape) and kQSnapCacheScheme
#   stays 25: no watched quality.h function moved.
# 2026-11-03, lane docs-rest re-bump (#506, base main dfd26fc1): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer 289 -> 291
#   (rich 292): both sides bumped (the lane's reST tier 287/288, main's namespace re-export 289/290), so the merged value goes above both and
#   a cache built on main at 289 re-indexes the reST .txt docs. quality.h's kIngestParserVerMirror with it. kCacheVersion 48 and
#   kQSnapCacheScheme stay: no record changes shape and no watched quality.h function moved. Supersedes the 2026-11-03 NOT-re-pinned entry below.
# 2026-11-02, PR fix/rust-test-harness-dead-code (#493, maintainer review of #499): RE-PINNED with UPDATE_GOLDEN=1 after merging main
#   (main then held kQSnapCacheScheme 25). Watched text: registeredMacroSymbolIds now reads registersItself (a Rust #[test] / #[tokio::test]
#   attribute above a definition exempts it); rustTestAttributed reads an attribute line only when it starts with `#[`; the manifest
#   now lists registersItself, rustTestAttributed, isRustTestAttribute and rustCodeOfAttributeLine. kQSnapCacheScheme 25 -> 26 (v26)
#   (landed as 31 -> 32 in lane land-499-500; quality.h's v32 note). kParserVer and kCacheVersion stay: no extraction change, no record shape change.
# 2026-11-02, PR fix/rust-drop-dead-code (#494, maintainer review): RE-PINNED ONCE with UPDATE_GOLDEN=1 (ab16162e... -> 3bb8ea86...).
#   Watched text: rustDropImplMethodIds joins the manifest (the Rust Drop impl block set isDeadCandidate reads) and isDeadCandidate takes
#   that set. languageInvokedSymbol is NOT in the manifest here: its text is main's again (the name-only Rust drop rule is gone), and main
#   does not list it either. kQSnapCacheScheme 25 -> 27 (landed as 32 -> 33 in lane land-499-500). kParserVer and kCacheVersion stay (289, 48):
#   no extraction change, no record shape change.
# 2026-11-02, lane rule3-member-guard fix 4 (base main 00a16550; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1.
#   Watched text: kParserVer 283 -> 285 (rich 286; 284 is 283's rich tag): a Rust path call whose qualifier has more than one segment keeps
#   it whole in Reference::fieldName; quality.h's kIngestParserVerMirror with it. kCacheVersion stays 48 and kQSnapCacheScheme stays 24:
#   no record changes shape and no watched quality.h function moved.
# 2026-11-02, lane barrel-short-key (base main 02aebc91; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text:
#   kParserVer 285 -> 289 (rich 290; above RULE3's 285/286 and DOCS-REST's 287/288): the TS/TSX/JS tags queries capture `export * as ns from`
#   as a namespace re-export. quality.h's kIngestParserVerMirror with it. kCacheVersion stays 48 and kQSnapCacheScheme stays 24: no record
#   changes shape and no watched quality.h function moved.
# 2026-11-02, lane docs-rest fix2 (merged over #504): RE-PINNED with UPDATE_GOLDEN=1. kParserVer 285 -> 287 (rich 288): the reST/Sphinx
#   tier and the declared .txt crawl; quality.h's kIngestParserVerMirror with it. kCacheVersion 48 and kQSnapCacheScheme 24 stay: no record
#   changes shape, and a document unit is no input to dead sets or clone groups.
# 2026-11-03, lane docs-rest merged over main dfd26fc1 (barrel-short-key's 289): NOT re-pinned; main's pin holds. kParserVer keeps the higher
#   value 289 for both the reST tier (287) and the namespace re-export (289), so the watched text equals main's; quality.h's mirror with it.
#   kCacheVersion 48, kQSnapCacheScheme 24 stay.
# 2026-10-31, train 43b (lanes registrar, string-import, self-hook, decl-row merged onto main 65210e86): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the
#   composed tree (main's pin and the registrar / string-import branch pins conflicted). Watched text: kParserVer 271 -> 283 (rich 284; above the
#   lane placeholders up to 281, rich 282), quality.h's kIngestParserVerMirror with it. kCacheVersion stays 48 and kQSnapCacheScheme stays 24:
#   no record changes shape and no watched quality.h function moved.
# 2026-10-30, lane registrar fix round 4 (same base; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1 (the fix-3 pin
#   -> the pin above). Watched text: kParserVer 279 -> 281 (rich 282; 280 is 279's rich tag): a TS/JS provider-record literal is marked only
#   when it is an element of an array (call argument / const / `providers` property) and holds only plain unique pairs; quality.h's
#   kIngestParserVerMirror with it. kCacheVersion stays 46 and kQSnapCacheScheme stays 24: no record changes shape.
# 2026-10-30, lane registrar fix round 3 (same base; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1 (the fix-2 pin
#   -> the pin above). Watched text: kParserVer 277 -> 279 (rich 280; 278 is 277's rich tag): a TS/JS provider-record Value row carries its
#   object literal's start byte (qualifier "<scope><shadow>@<byte>") when the literal is a direct call argument or a `const` initialiser,
#   and a Python registrar fact is refused unless the method's other parameters are provably beside the point; quality.h's
#   kIngestParserVerMirror with it. kCacheVersion stays 46 and kQSnapCacheScheme stays 24: no record changes shape.
# 2026-10-30, lane registrar fix round 2 (same base; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1 (the fix-1 pin
#   -> the pin above). Watched text: kParserVer 275 -> 277 (rich 278; 276 is 275's rich tag): a Python lambda parameter / comprehension
#   target files a VarDecl `~name` (kPythonLocalScopePrefix, with the span it is local to), and a method whose body also uses another
#   parameter written without a default records no registrar fact; quality.h's kIngestParserVerMirror with it. kCacheVersion stays 46
#   and kQSnapCacheScheme stays 24: no record changes shape and no watched quality.h function moved.
# 2026-10-30, lane registrar fix round 1 (base main 26e0fefc; PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1 (the
#   lane's 269 -> 273 bump had not re-pinned). Watched text: kParserVer 269 -> 275 (rich 276; 274 is 273's rich tag): Python files record
#   registrar facts (a method parameter stored into a container a field of self holds; a parameter written with a default records none),
#   quality.h's kIngestParserVerMirror with it. kCacheVersion stays 46 and kQSnapCacheScheme stays 24: no record changes shape and no
#   watched quality.h function moved.
# 2026-10-30, train 42b (lanes iface-peel, alias-import, mf1-lit, claude-edit-route merged onto main 3cb89d54): RE-DERIVED ONCE
#   with UPDATE_GOLDEN=1 on the composed tree (main's pin and the iface-peel / alias-import branch pins conflicted). Watched text:
#   kParserVer 269 -> 271 (rich 272; above the lane placeholders 259, 260, 261 and the live 263, 265, 267) and kCacheVersion 46 -> 48
#   (alias-import's LocalBindKind ReExport appended; its placeholder 47), quality.h's two kIngest*Mirror constants with them.
#   kQSnapCacheScheme stays 24: no watched quality.h function moved.
# 2026-10-30, lane string-import fix round 1 (PLACEHOLDER, the train renumbers): RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer
#   269 -> 275 (rich 276; c434dc34 had a 274 placeholder), quality.h's kIngestParserVerMirror with it: the dotted-string fact's scope char is now
#   a non-identifier byte and an import sink's fact carries the flow tokens of its argument. kCacheVersion stays 46 and kQSnapCacheScheme
#   stays 24: no record changes shape and no watched quality.h function moved.
# 2026-10-29, train 41b (lane fn-slot-s2 merged onto main 52896f51): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the composed tree
#   (main's pin 7273ed82… and the fn-slot-s2 branch pin b9174e46… conflicted). Watched text: kParserVer 259 -> 269 (rich 270; above
#   the lane placeholders 257/259/260 and the live placeholders 259, 261, 263, 265, 267), quality.h's kIngestParserVerMirror with it.
#   kCacheVersion stays 46 and kQSnapCacheScheme stays 24: no record changes shape and no watched quality.h function moved.
# 2026-10-28, train 41 (lanes ci-flakes-3, defs-lookup, py-split-marker, fn-slot-2, path-hop-body-fix1, upward-2hop merged onto main
#   12056c16): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the composed tree (main's pin f4d5b120… and the py-split-marker and fn-slot-2
#   (127443d5…) branch pins conflicted). Watched text: kParserVer 251 -> 259 (rich 260; above the placeholders 249, 255 and fn-slot-s2's
#   257), quality.h's kIngestParserVerMirror with it. kCacheVersion stays 46 and kQSnapCacheScheme stays 24: no record changes shape
#   and no watched quality.h function moved.
# 2026-10-27, lane py-split-marker (PY-ALIAS-SPLIT-MARKER, base integration/train-40 1318069a; PLACEHOLDER, the train renumbers):
#   RE-PINNED ONCE with UPDATE_GOLDEN=1. Watched text: kParserVer 251 -> 255 (rich 256; above fn-slot-2's 249 and train 40's 251/252:
#   a Python module-scope def/class inside an if/try/with/loop files a second VarDecl `?name`), quality.h's kIngestParserVerMirror with it.
#   kCacheVersion stays 46 (no record changes shape) and kQSnapCacheScheme stays 24: no watched quality.h function moved.
# 2026-10-27, train 40 (lanes ci-flakes-2, r1-followup, js-def-naming, testonly-dead, string-keyed, alias-channel, fn-slot, for-route
#   merged onto main aba4d28e): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the composed tree (main's pin b4eb6e92… and the js-def-naming, string-keyed and
#   fn-slot (18dfbcac…) branch pins conflicted -> f4d5b120…). Watched text: kParserVer 239 -> 251 (rich 252; above the placeholders 238, 241, 247 and
#   fn-slot-2's 249) and kCacheVersion 44 -> 46 (js-def-naming's JsObjectLiteral bind record; its placeholder 45), quality.h's two
#   kIngest*Mirror constants with them. kQSnapCacheScheme stays 24: no watched quality.h function moved (testonly-dead's
#   symbolHasStaticLinkage / underscorePrivateDef are view-side, outside the manifest).
# 2026-10-27, lane string-keyed fix round 1 (placeholder 241 / rich 242; the train renumbers and re-pins again): RE-PINNED ONCE with
#   UPDATE_GOLDEN=1 (b4eb6e92… -> the pin above). The only watched text that moved is kParserVer 239 -> 241 (rich file tag 242; quality.h's
#   kIngestParserVerMirror with it): an IX-3 Pattern reference at a Python hasattr test or a JS/TS subscript store records qualifier "t".
#   kCacheVersion stays 44 and kQSnapCacheScheme stays 24: no record layout and no watched quality.h function moved.
# 2026-10-28, lane fn-slot-s2 fix round 1: RE-PINNED ONCE with UPDATE_GOLDEN=1 (c39e21bb… -> b9174e46…).
#   Watched text: kParserVer 257 -> 259 (258 is 257's rich tag; a PLACEHOLDER, the train renumbers; a C++ `&Cls::m` row records where it was
#   written and a class body fact its scope path), its quality.h mirror with it. kCacheVersion stays 44 (no record changes shape).
# 2026-10-28, lane fn-slot-s2 (C/C++ slots, base lane/fn-slot-2 7c1b7db5): RE-PINNED ONCE with UPDATE_GOLDEN=1 (127443d5… -> c39e21bb…).
#   Watched text: kParserVer 249 -> 257, a PLACEHOLDER (the train renumbers; C++ member-pointer values and C nested / macro-cast
#   slot rows are new extraction), its quality.h mirror with it. kCacheVersion stays 44 (no record changes shape).
# 2026-10-27, lane fn-slot-2 (part 2: Rust slots, base lane/fn-slot f2e6ef1f): RE-PINNED ONCE with UPDATE_GOLDEN=1 (18dfbcac… -> 127443d5…).
#   Watched text: kParserVer 247 -> 249, a PLACEHOLDER (train 41 renumbers; Rust files now record slot-join value rows, so the dead
#   set is extraction-dependent), its quality.h mirror with it. kCacheVersion stays 44 (no record changes shape).
#   kQSnapCacheScheme stays 24: no watched quality.h function moved.
# 2026-10-27, lane fn-slot (IX1-V2, base integration/train-39 3d03da53): RE-PINNED ONCE with UPDATE_GOLDEN=1 (b4eb6e92… -> 18dfbcac…).
#   Watched text: kParserVer 239 -> 247, a PLACEHOLDER (train 40 renumbers; Go value refs now include field assignments, method
#   values and registrar-parameter slot facts, so the dead set is extraction-dependent), its quality.h mirror with it.
#   kCacheVersion stays 44 (no record changes shape). kQSnapCacheScheme stays 24: no watched quality.h function moved.
# 2026-10-27, train 39 (lanes ci-flakes, for-small, path-order, receiver-fixes merged onto integration/train-38 aaadc628): RE-DERIVED
#   ONCE with UPDATE_GOLDEN=1 on the composed tree (the two branch pins f9ffa1bf… / dc0d4c67… conflicted -> b4eb6e92…). Watched text: kParserVer
#   235 -> 239 (rich 240; receiver-fixes' typing, its placeholder 237) and quality.h's kIngestParserVerMirror with it.
#   kCacheVersion stays 44 and kQSnapCacheScheme stays 24: no record layout and no watched quality.h function moved.
# 2026-10-27, lane js-def-naming (PLACEHOLDERS; train 39 renumbers): watched text kParserVer 235 -> 238 (above lane receiver-fixes'
#   237: a JS bare `module.exports = <anonymous fn>` is a function named by its file's stem; a module-scope `NAME = { … }` literal
#   records LocalBindKind::JsObjectLiteral) and kCacheVersion 44 -> 45 (that appended bind kind), quality.h's two kIngest*Mirror
#   constants with them. No watched quality.h function changed, so kQSnapCacheScheme stays. Re-pinned with UPDATE_GOLDEN=1.
# 2026-10-27, train 38 (lanes composed-hops, queue-hop, trace-ep merged onto integration/train-37b c585f48b): RE-DERIVED ONCE
#   with UPDATE_GOLDEN=1 on the composed tree (the two branch pins 2a76ac24… / f428b9f4… conflicted -> f9ffa1bf…). Watched text:
#   kParserVer 233 -> 235 (rich 236; queue-hop's keyword tag on a Python queue call, its placeholder 228) and quality.h's
#   kIngestParserVerMirror with it. kCacheVersion stays 44 and kQSnapCacheScheme stays 24: no record layout and no watched
#   quality.h function moved.
# 2026-10-27, lane receiver-fixes (base integration/train-37b c585f48b): RE-PINNED ONCE with UPDATE_GOLDEN=1 (2a76ac24… -> dc0d4c67…).
#   Watched text: kParserVer 233 -> 237 (rich 238), a PLACEHOLDER above train 38's 235 / 236 (the train renumbers), its quality.h
#   mirror with it. kCacheVersion stays 44 (no record changes shape). kQSnapCacheScheme stays 24: no watched quality.h function moved.
# 2026-10-26, train 37b (lane rust-degraded merged onto integration/train-37a 8ed64e64): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the
#   composed tree (the two branch pins f7bd2b61… / e7026b6b… conflicted -> 2a76ac24…). Watched text: kParserVer 231 -> 233 (rich 234)
#   and kCacheVersion 43 -> 44 (above train 36's 231 / 43 and the lane's placeholders 229 / 42), both mirrors with them.
#   kQSnapCacheScheme stays 24: no watched quality.h function moved (the snapshot is keyed on kParserVer, which moved).
# 2026-10-25, train 36 (#431, #438, #437 merged onto integration/train-35 5b7924e0): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the
#   composed tree (the two branch pins 89afd39c… / 957e1fb2… conflicted -> f7bd2b61…). Watched text: kParserVer 228 -> 231 (rich 232)
#   and kCacheVersion 41 -> 43 (above main / train 35 226 / 40, #438's placeholders 228 / 41, lane rust-degraded's 229 / 42), both
#   mirrors with them; kQSnapCacheScheme 23 -> 24 (above #437's placeholder 23); #437's quality.h functions and #438's langfacts column.
# 2026-10-25, #155 (Kotlin scope functions, fix/155-kotlin-scope-fns): RE-DERIVED ONCE with UPDATE_GOLDEN=1 (ec5455c6c9…ca188
#   -> the pin above). Watched text: kParserVer 226 -> 228 and kCacheVersion 40 -> 41 — both PLACEHOLDERS
#   above every live value (the train renumbers them), with quality.h's two mirrors moved in the feature commit. The
#   kMinRefRecordBytes 60 -> 61 change rode with them. kQSnapCacheScheme stays 22: no watched quality.h function moved.
# 2026-10-29, lane iface-peel fix round 1: RE-PINNED ONCE with UPDATE_GOLDEN=1 after kParserVer 259 -> 260 (the same PLACEHOLDER lane, a second step: the
#   template-parameter member mark) with quality.h's kIngestParserVerMirror in the same commit. kQSnapCacheScheme stays: no watched quality.h function moved.
# 2026-10-28, lane iface-peel: RE-PINNED ONCE with UPDATE_GOLDEN=1 after kParserVer 251 -> 259 (a PLACEHOLDER; the train renumbers it and
#   re-pins again) with quality.h's kIngestParserVerMirror in the same commit. kQSnapCacheScheme stays: no watched quality.h function moved.
# 2026-10-25, #437 maintainer finish (#228): RE-PINNED ONCE with UPDATE_GOLDEN=1 (e0519551… -> 957e1fb2…) after pythonFrameworkInvokedSymbol
#   gained the pytest xunit hooks (kXunitHooks, shared with pythonRunnerRoot) and pythonReceiverParameters / pythonDispatchRequests moved
#   from the frameworkEntryHooks fact to its own closureReceiverDispatch fact (no behavior change). kQSnapCacheScheme stays 23, the
#   PR's placeholder: the train renumbers it and re-pins again.
# 2026-10-24, #228 (Django/unittest hooks, closure self-dispatch): RE-PINNED with UPDATE_GOLDEN=1 after isDeadCandidate gained
#   pythonFrameworkInvokedSymbol and pythonMethodOwners / pythonDispatchRequests gained the closure host. kQSnapCacheScheme 22 -> 23.
# 2026-10-26, lane queue-hop fix round 2 (the train renumbers; expect another re-pin then): RE-PINNED with UPDATE_GOLDEN=1
#   (ec5455c6c9…ca188 -> f428b9f401…14915). The only watched text that moved is kParserVer 226 -> 228 (its rich file
#   tag 227 with it; quality.h's kIngestParserVerMirror with it): the queue calls' keywords are a new ingest record.
#   kCacheVersion stays 40 and kQSnapCacheScheme stays 22: no record format and no watched quality.h function moved.
# 2026-10-24, train 34 (lean2b, fc2-lego-extparent, honest-lex, ind4b-k5-tighten-k5c, hop1, fc3-js-rebind merged onto main
#   7abad955): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the merged tree (3e88ca157f…36842 -> ec5455c6c9…ca188). Watched text:
#   kParserVer 224 -> 226 (rich file tag 227; above main / #432 224 / 225, lane ind4b's placeholder 224, lane ind5-glob-imports
#   222 / 223, lane fc3-js-rebind 218 / 219) and kCacheVersion 39 -> 40 (fc3-js-rebind's appended LocalBindKind::JsRebind; above
#   every live 39), quality.h's two mirrors with them. kQSnapCacheScheme stays 22: no watched quality.h function moved (lean2b's
#   staleByKindValue is new and unwatched). The ind4b and fc3-js-rebind lane pins below are superseded by this one.
# 2026-10-23, train 33 (ls2-size-targets, fc1-std-qualified-name, ix5-classnew, mf1-nx, qn1-qualname, l6-iface,
#   changelog-fragments merged onto main 004b4c6b): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the merged tree (08e348d9d8…5b208 ->
#   3e88ca157f…36842). Watched text: kParserVer 220 -> 224 (rich file tag 225; above main 220 / 221, lane ind5-glob-imports
#   222 / 223, #420 214 / 215, #426 and lane fc1 216 / 217, lane ind4b 218 / 219, lane l6-iface and #429 212 / 213) and
#   kCacheVersion 36 -> 39 (l6-iface's DispatchType / ImplBlock records; above every live 38), quality.h's two mirrors with them.
#   kQSnapCacheScheme stays 22: no watched quality.h function moved. The l6-iface lane's pin is superseded by this one.
# 2026-10-22, train 32b (ix1-slot 907e7297 merged onto main 320f8d8f; cppqual-alarm is test-only): RE-DERIVED ONCE with
#   UPDATE_GOLDEN=1 on the merged tree (c4422a58e4…2d607 -> 08e348d9d8…5b208). Watched text: kParserVer 212 -> 220 (rich file
#   tag 221; above main 212 / 213, lane ix1-slot 204 / 205, #420 214 / 215, #426 and lane fc1 216 / 217, lane ind4b 218 / 219,
#   lane l6-iface 212 / 213) and quality.h's kIngestParserVerMirror with it. kCacheVersion stays 36 and kQSnapCacheScheme
#   stays 22: IX-1 writes struct-field slots in memberPath / memberCtor of the existing value / through records. The ix1-slot
#   lane entry below is kept as written; its hash is superseded by this one.
# 2026-10-23, lane ind4b-k5-tighten-k5c fix round 5: RE-PINNED with UPDATE_GOLDEN=1. Fix round 4 moved kParserVer 212 -> 224 (rich file tag
#   225; quality.h's kIngestParserVerMirror with it) and left the pin; the manifest hashes that line and the comment under it, which this
#   round also grew. kParserVer 224 is a PLACEHOLDER the train renumbers, and the train re-pins again then. kCacheVersion stays 36 and
#   kQSnapCacheScheme stays 22: no record format and no watched quality.h function moved (importedName gains a value, same field).
# 2026-10-22, lane fc3-js-rebind (reservation 218/219; the train renumbers): RE-PINNED with UPDATE_GOLDEN=1. Watched text:
#   kParserVer 212 -> 218 (LocalBindKind::JsRebind records; above #420 214 / 215 and fc1 216 / 217) and quality.h's
#   kIngestParserVerMirror with it. kCacheVersion stays 36 (the kind byte is appended) and kQSnapCacheScheme stays 22.
# 2026-10-21, train 32a (member-names 781a22fb, rust-receivers dd378171 merged onto main f156be85): RE-DERIVED ONCE with
#   UPDATE_GOLDEN=1 on the merged tree (a667ffc55e…8a05 -> c4422a58e4…2d607). Watched text: kParserVer 206 -> 212 (rich file tag
#   213; above main 206 / 207, lane rust-receivers 202 / 203, ix1-slot 204 / 205, l6-iface 210 / 211; #420 reserves 214 / 215) and
#   quality.h's kIngestParserVerMirror with it. kCacheVersion stays 36 and kQSnapCacheScheme stays 22: rust-receivers writes a
#   ReturnType's isFromAssignment in an existing byte and member-names is output only; no watched quality.h function moved.
# 2026-10-19, PR #414 (#409 markdown section links) merged with main 90f6fae6 (train 31): RE-PINNED with UPDATE_GOLDEN=1 (hash
#   a667ffc55e…8a05, unchanged from the PR's own earlier pin: main moved its hash with 198, the watched text here is 206 again). The only watched text that moved is the kParserVer line and quality.h's mirror: renumbered again at
#   merge to 206 (rich file tag 207), above main 198 / 199 (train 31), 196 / 197 and the live branch builds 202 and 204.
#   kCacheVersion stays 36 and kQSnapCacheScheme stays 22: the PR keeps a markdown link's written path in an existing field,
#   no record format moved. The train 31 entry below is kept as written; its hash is superseded by this one.
# 2026-10-18, train 31 (body-fold, hrr, h1-annot, callers-band2, dangling-warnings, ix2-slice merged onto main 939dbb69):
#   RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the merged tree (hash b3bb57d4aa…a02a21a4). Watched text: kParserVer -> 198 (main
#   196 / rich 197, lane h1-annot 194 / 195; the other five lanes kept their base 184; 198 / rich file tag 199 is above every
#   live build), quality.h's kIngestParserVerMirror with it. kCacheVersion stays 36 (no lane touched a cache serializer) and
#   kQSnapCacheScheme stays 22: what a cached Snapshot represents is the same, and the qsnap key folds the extraction identity.
#   The h1-annot lane entry below is kept as written; its hash is superseded by this one.
# 2026-10-18, train 32 lane ix1-slot (IX-1 slot-type join): RE-DERIVED with UPDATE_GOLDEN=1. Watched text: kParserVer -> 204
#   (rich file tag 205; reserved for this lane, the train renumbers) and quality.h's parser-version mirror with it. kCacheVersion
#   stays 36 (same record layout: struct-field slots ride memberPath/memberCtor of the existing value/through records), and
#   kQSnapCacheScheme stays 22.
# 2026-10-18, train 30 (call-result-typing, go-local-var, fcall-forward, name-template-dispatch, tail-sym, path-owners merged
#   onto main b59b0824): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the merged tree (hash 5af7514356…3726b4). Watched text:
#   kParserVer -> 196 (lanes call-result-typing 180 / rich 181, fcall-forward 188 / 189, go-local-var 190 / 191,
#   name-template-dispatch 192 / 193, and a train-31 lane's 194 / 195; 196 / rich file tag 197 is above every live build),
#   kCacheVersion -> 36 (lane values 33, 33, 35; main 34), quality.h's two mirrors with them. kQSnapCacheScheme stays 22: what
#   a cached Snapshot represents is the same, and the qsnap key folds the extraction identity, so no lane blob is named.
#   The lane entries below are kept as written; their hashes are superseded by this one.
# 2026-10-17, train 29 (langfacts-fold, go-scope, rust-std-rows, arity-min, callers-band, type-use-impact merged onto main
#   7e589352): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the merged tree (hash 2d60557b1f…bbe560). Watched text: kParserVer
#   -> 184 (lane arity-min 178 / rich 179, lane go-scope 182 / rich 183, a receiver-typing lane 180 / rich 181 not in this train;
#   184 / rich file tag 185 is above every live build), kCacheVersion -> 34 (arity-min's paramsMin def field; two lanes used 33),
#   quality.h's two mirrors with them; kQSnapCacheScheme 22 is rust-std-rows' value (its Rust standard-member decline changes
#   the dead set; the qsnap key also folds the extraction identity, so a lane-written 22 blob under kParserVer 176 is never named).
#   The two lane entries below are kept as written; their hashes are superseded by this one.
# 2026-10-16, lane/go-scope (#403, train 29 L5): RE-PINNED with UPDATE_GOLDEN=1 (hash 66a8ed1842…222a47). The only watched
#   text that moved is the kParserVer declaration (and its quality.h mirror): 176 -> 182 (Go methods scope to their receiver
#   type, interface members to their interface, so the cached def facts change; 182 / rich 183 is train 29's L5 reservation,
#   the train renumbers). kCacheVersion 32 and kQSnapCacheScheme 21 are unchanged.
# 2026-10-16, lane/arity-min (train 29): RE-PINNED with UPDATE_GOLDEN=1. The only watched text that moved is the kParserVer
#   declaration 176 -> 178 (reservation 178 / rich 179; the train renumbers) and kCacheVersion 32 -> 33 (a def record gains
#   paramsMin, the fewest arguments a call can pass), quality.h's two mirrors with them. kQSnapCacheScheme 21 is unchanged: what a
#   cached Snapshot represents is the same, and the two versions already key every extraction fact it holds.
# 2026-10-18, train 31 lane h1-annot (the train renumbers): RE-DERIVED with UPDATE_GOLDEN=1. Watched text: kParserVer 180 -> 194
#   (reservation 194/195; Python/TS qualified annotations keep their qualifier, two appended LocalBindKinds), with quality.h's
#   kIngestParserVerMirror moved in the same diff; kCacheVersion stays 33. What a cached Snapshot means is unchanged: kQSnapCacheScheme stays.
# 2026-10-16, train 29 lane call-result-typing (the train renumbers): RE-DERIVED with UPDATE_GOLDEN=1. Watched text: kParserVer
#   176 -> 180 (reservation 180/181) and kCacheVersion 32 -> 33 (RawBind gains resultIndex + unwrapDepth), with quality.h's
#   kIngest*Mirror moved in the same diff. What a cached Snapshot means is unchanged: kQSnapCacheScheme stays.
# 2026-10-17, lane/go-local-var (train 30): RE-PINNED with UPDATE_GOLDEN=1. The only watched text that moved is the kParserVer
#   declaration (and its mirror): 176 -> 190 (Go/Rust/GDScript var and const captures anchored to item/package scope; the
#   train-30 reservation 190 / rich 191; the train renumbers). kCacheVersion 32 and kQSnapCacheScheme are unchanged.
# 2026-10-17, lane/fcall-forward (train 30) fix round 1: RE-PINNED with UPDATE_GOLDEN=1. The only watched text that moved is
#   the version constants and their quality.h mirrors: kParserVer 176 -> 188 (rich file tag 189; JS/TS call forwarders add
#   call and value references) and kCacheVersion 32 -> 33 (a RawRef record appends the `forwarded` byte); the train
#   renumbers both. kQSnapCacheScheme 21 is unchanged: what a cached Snapshot represents is the same, and the parser and
#   cache versions already key every extraction fact it holds.
# 2026-10-17, lane/name-template-dispatch (IX-3, train 30; the train renumbers): RE-PINNED with UPDATE_GOLDEN=1 (hash
#   a99b270ea1…0fe680). The only watched text that moved is the kParserVer 176 -> 192 (rich 193) and kCacheVersion
#   32 -> 35 declarations and quality.h's two mirrors: RefRole gained Pattern (11, appended) for name-template lookups.
#   Pattern refs are never read by the quality Snapshot (dead set, clones, metrics), so kQSnapCacheScheme stays.
# 2026-10-15, train 28 (grep-carrier, ruby-pair, qd-memory-degrade, githarden-speed, git-child-hardening, PR #380, forbudget-soft,
#   for-body-slot, attrib-multidef, declined-sites merged onto main 1bcb6540): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the merged
#   tree (hash 279718355d…5ba2db). Watched text: kParserVer 173 -> 176 (main's slice 4a 173 / rich 174, lane grep-carrier 173,
#   lane ruby-pair 174 / rich 175, PR #380 145; 176 / rich file tag 177 is above every live build), kCacheVersion 31 -> 32
#   (RefRole gained Subscript 9 and Inert 10; see the kCacheVersion note), quality.h's two mirrors with them, kQSnapCacheScheme
#   20 -> 21 (the dead set's call inputs moved; see the v21 note), and the lanes' own watched-text moves logged below
#   (qd-memory-degrade's computeSnapshot / defectSitesOf).
# 2026-10-15, slice 4a (#400, Ruby mixins onto the shared base-relations path): RE-DERIVED with UPDATE_GOLDEN=1.
#   The only watched text that moved is the kParserVer declaration (and its mirror): 171 -> 173. Ruby's
#   `include`/`extend`/`prepend` are captured by queries/ruby/tags.scm as @reference.mixin and read by
#   captureTagsFacts instead of the retired captureRubyMixinBases; output is byte-identical, but the extraction
#   path changed, so the number moves. 173, not 172: 172 is 171's rich file tag.
#   kCacheVersion 31 and kQSnapCacheScheme 20 are unchanged.
# 2026-10-14, lane/ruby-pair (train 28): RE-PINNED with UPDATE_GOLDEN=1. The only watched text that moved is the kParserVer
#   declaration (and its mirror): 171 -> 174 (Ruby/Python subscript references and the Ruby main-object mixin binding; 172 is
#   171's rich file tag; the train renumbers). kCacheVersion 31 and kQSnapCacheScheme 20 are unchanged: what a cached Snapshot
#   represents is the same, and the parser version already keys every extraction fact it holds.
# 2026-10-14, lane/qd-memory-degrade: RE-DERIVED with UPDATE_GOLDEN=1. Manifest text moved in computeSnapshot (a KindScope
#   parameter: the dead set and the clone/construct/defect/body passes run only for the kinds asked; the dead set moved to
#   addDeadSet, same keys, sorted as before) and defectSitesOf (cFamilyMacroNames factored out; an optional macro override).
#   Every Snapshot a qsnap/qheadsnap blob holds is computed with the default scope (all kinds, no override), which builds
#   the same records in the same sorted order, so what a cached Snapshot means is unchanged: kQSnapCacheScheme 20,
#   kCacheVersion 31 and kParserVer stay. The forward declaration's default is spelled KindScope() — braces there read as a
#   body to extract_fn.
# 2026-10-13, PR #349 lands (maintainer renumber commit on the contributor's branch): RE-DERIVED with UPDATE_GOLDEN=1.
#   The only watched text that moved is the kParserVer declaration (and its mirror): provisional 158 -> 171. The branch
#   built 156, 158 and 169 (rich file tag 170); main is 167 (rich file tag 168); 171 / rich file tag 172 is above all of
#   them. The 10-11 entry below records the branch's merge with release 0.6.7, not a merge into main.
#   kCacheVersion 31 and kQSnapCacheScheme 20 are unchanged.
# 2026-10-12, PR #349 maintainer reply: RE-DERIVED with UPDATE_GOLDEN=1.
#   kParserVer / quality mirror 169 -> provisional 158 as requested; the integration train assigns the
#   final version on landing. Extraction behaviour is unchanged; kCacheVersion 31 and kQSnapCacheScheme 20 stay.
# 2026-10-11, PR #349 merged with release 0.6.7: RE-DERIVED with UPDATE_GOLDEN=1.
#   kParserVer / quality mirror 167 -> provisional 169 for Clojure extraction and qualified-call namespace;
#   main's rich tag is 168. kCacheVersion stays main's 31; kQSnapCacheScheme stays main's 20.
#   The maintainer must confirm or renumber the landing value; regenerate this pin if renumbered.
# 2026-10-11, release 0.6.7 (fix27-cpp-subscript and fix27-impact-multidef merged onto train 27): RE-DERIVED ONCE with UPDATE_GOLDEN=1
#   (hash 52d9f8e52c…c52a66). The only watched text that moved is the kParserVer declaration (and its mirror): 164 -> 167. The lane
#   built 166 (rich file tag 167); the release renumbers above it, rich file tag 168. kCacheVersion and kQSnapCacheScheme are unchanged.
# 2026-10-11, train 27 (seams-doc-links, cpp-builtin-member-gate, callers-sites-first-call, lean-trio and lego-transitive merged onto
#   train 26c; whereis-lean touches no watched text): RE-DERIVED ONCE with UPDATE_GOLDEN=1 on the merged tree (hash e55bd63f7e…efaac9).
#   Watched text: kParserVer 158 -> 164 (lego-transitive's base-clause and class-factory extraction, 157, 160 then 162 on its branch;
#   164 / rich file tag 165 is above every live build, up to 162 / 163), kCacheVersion 29 -> 31 (the lane's inherit-ref
#   baseBind record, numbered 30 on its branch), quality.h's two mirrors with them, kQSnapCacheScheme 19 -> 20 (the dead set's
#   Python inheritance input moved; see the v20 note), and pythonDispatchClasses reading implementorClosure (the lane's refactor).
# 2026-10-09, train 26c: PR #339 (Rails db/schema.rb columns) merged: RE-DERIVED with UPDATE_GOLDEN=1 (hash ea842c12a0…eb5a779).
#   kParserVer 156 -> 158 (the schema columns are new extraction facts; 157 is 156's rich file tag; the branch had carried
#   149 with its own pin), quality.h's mirror with it. kCacheVersion 29 and kQSnapCacheScheme 19 unchanged.
# 2026-10-10, lane/lego-transitive: RE-PINNED with UPDATE_GOLDEN=1 (hash 3b716e04ee…745391b). kParserVer 156 -> 160
#   (JS/TS class factory extraction; 157 is 156's rich tag, train 26c holds 158/159), quality.h's mirror with it.
#   pythonDispatchClasses now reads graph.h implementorClosure: the same breadth-first, visit-once walk over
#   g.implementors (refactor, same class set and order), so kQSnapCacheScheme and kCacheVersion stay. The train renumbers.
# 2026-10-08, train 26b final regeneration (all thirteen lanes merged, the path-gap name fix on top): RE-DERIVED ONCE with
#   UPDATE_GOLDEN=1 on the merged tree (hash a1e54fc30b…9141af3). Watched text: kParserVer 156 (rich file tag 157; above
#   FE-B's 154/155, honesty-small's and the cr2 follow-up's 145, cr-qd's 148), kCacheVersion 29 (FE-B's ref record),
#   kQSnapCacheScheme 19 (the cr2 follow-up's dead-set move took 18 and cr-qd-kinds' defect-shape records also took 18 for a
#   different scheme: renumbered 19, both quality.h notes kept), quality.h's mirrors 156/29, and cr-qd's defectSitesOf
#   in the manifest. Replaces the PENDING line that stood here since the FE-B merge; the lane entries below are history.
# 2026-10-08, lane FE-B fix round 2 (review B4): RE-DERIVED with UPDATE_GOLDEN=1 (hash 34d7ef2e81…a5bd559d). kParserVer
#   152 -> 154 (binding spans and tombstones, type parameters; 153 is 152's rich tag); quality.h's mirror with it.
#   kCacheVersion and kQSnapCacheScheme unchanged. The train renumbers if needed.
# 2026-10-07, lane FE-B fix round 1 (review B3): RE-DERIVED with UPDATE_GOLDEN=1 (hash e6abc48760…048773). kParserVer
#   150 -> 152 (Java/C#/Kotlin/Swift declarations record RecvType/MemberType; 151 is 150's rich tag), the quality.h
#   mirror with it. kCacheVersion and kQSnapCacheScheme unchanged. The train renumbers if needed.
# 2026-10-07, lane FE-B merged onto train 26a (cd87e30e): RE-DERIVED with UPDATE_GOLDEN=1 (hash abf245ceff…678aeb).
#   kParserVer 148 -> 150 (FE-B's receiver chain + bind kinds on top of #373; 149 is 148's rich tag), kCacheVersion
#   28 -> 29 (FE-B's ref record), quality.h mirrors with them. kQSnapCacheScheme stays 17. The train renumbers if needed.
# 2026-10-04, lane/fe-b-receiver-evidence: RE-DERIVED with UPDATE_GOLDEN=1 (hash 9e06e28ba5…36253dbb). kParserVer 141 -> 146
#   (above train 25's 143/144; the ref record gains the receiver chain memberPath/memberCtor and the receiver-evidence
#   binding kinds), kCacheVersion 28 -> 29; quality.h's mirrors move with them. kQSnapCacheScheme stays 17: a snapshot's meaning is unchanged, and the
#   edges it reads are re-derived under the new kParserVer. The train renumbers and re-derives.
# 2026-10-08, lane/cr-qd-kinds-068 fix round 1: RE-PINNED with UPDATE_GOLDEN=1. defectSitesOf collects the tree's
#   macro names for the C++ scanner (format-arity's F1 skip) and the scanners record fewer sites; the blob shape is
#   unchanged and 18 never shipped, so kQSnapCacheScheme stays 18 (its v18 note says so); the producer identity keeps
#   this build's blobs apart from the phase-2 build's.
# 2026-10-08, lane/cr-qd-kinds-068 cleanup: RE-PINNED with UPDATE_GOLDEN=1 (hash 2fdb42dc0a…3c1b8d). Refactor only:
#   computeSnapshot projects defectSitesOf's records with std::ranges::transform instead of a helper loop (the same
#   records in the same order); kQSnapCacheScheme stays 18.
# 2026-10-07, lane/cr-qd-kinds-068 (the defect-shape kind): RE-DERIVED with UPDATE_GOLDEN=1 (hash 2244e7390c…a55ef7).
#   kQSnapCacheScheme 17 -> 18: the blob gained the defect-shape (anchor, site) records after publicApi (serializeSnapshot,
#   deserializeSnapshot and computeSnapshot all moved), a BLOB SHAPE change. The manifest gains defectSitesOf (the site
#   identity the baseline stores); the scanners it calls live in defectshape.h, outside the manifest — disclosed in the
#   quality.h comment. kParserVer / kCacheVersion unchanged. The train may renumber the scheme.
# 2026-10-04, train 26a (PR #373, Ruby method lookup, merged onto main 255dc199): RE-DERIVED ONCE on the merged tree with
#   UPDATE_GOLDEN=1 (hash 9fe75d7e33…283213). The only watched text that moved is the kParserVer declaration: 143 -> 148,
#   above the branch's 145 and the 145–147 other branch builds have used (148's full-use file tag is 149); quality.h's
#   kIngestParserVerMirror moves with it. kCacheVersion stays main's 28 (the branch side said 27). kQSnapCacheScheme
#   stays 17: what a Snapshot means is unchanged — with kParserVer set back to 143, the merged tree hashes to main's pin
#   32240f4552…2dafcc. The two feat/ruby-method-lookup entries below are the branch's own history.
# 2026-10-04, lane honesty-small-068: RE-DERIVED with UPDATE_GOLDEN=1 (hash a4e37a094b…735858). kParserVer 143 -> 145 (Go named
#   types get their kind from the type_spec form and `type A = B` is indexed; 145 because 143's full-use file tag is 144)
#   with quality.h's mirror; one hashed quality.h predicate reads isStructOrNamedType (behaviour-identical: the new kinds
#   admit exactly what Struct did). kQSnapCacheScheme stays 17. A lane-local number: the train renumbers.
# 2026-10-04, train 25 re-review fixes: RE-DERIVED with UPDATE_GOLDEN=1 (hash a4e37a094b…735858). kParserVer 143 -> 145
#   (a prototype's / func type's parameter declares nothing in the enclosing scope; a file's value walk cut at
#   kVrMaxDepth gains a depth-cut record; the remaining written key slots are capped) with quality.h's mirror; 145
#   because 143's full-use file tag is 144. kQSnapCacheScheme 17 -> 18: the dead set moved (a function that only
#   stores itself is no longer value-referenced). No assertion changed.
# 2026-10-05, issue #357 lane: RE-DERIVED with UPDATE_GOLDEN=1. kParserVer 143 -> 145 for
#   Elixir quote live holes and counted inert call candidates (144 is main's rich-family tag;
#   train renumbers). quality.h's parser mirror moved with it. kQSnapCacheScheme stays 17:
#   Snapshot meaning is unchanged and its key carries the extraction identity.
# 2026-10-04, train 25 review fixes: RE-DERIVED with UPDATE_GOLDEN=1 (hash 32240f4552…2dafcc). kParserVer 141 -> 143 (two
#   extraction changes: a declaration named like the JS global object is a JsShadow binding; value-reference slot text
#   is cut on a UTF-8 boundary and JS string keys are capped) with quality.h's mirror; 143 because 141's full-use file
#   tag was 142. kQSnapCacheScheme stays 17: what a Snapshot means is unchanged, and every key carries the parser mirror.
# 2026-10-04, train 25, extractor fix: RE-DERIVED with UPDATE_GOLDEN=1 (hash d1a2878ce0…44e6c8). No source or scheme
#   change: extract_fn now reads a candidate's whole signature before deciding it is a prototype, so computeSnapshot's
#   two-line forward declaration is skipped and its REAL definition is hashed for the first time since the import
#   (the old capture started at the prototype and ran into computeHeadSnapshot). The other 16 manifest captures are
#   byte-identical under both extractors. kQSnapCacheScheme stays 17: the real computeSnapshot differs from main's
#   (2720d1c5) only by refval-edges' value-referenced exclusion, which that lane's 16 -> 17 bump covers; earlier
#   scheme decisions on it were made by hand (the entries below).
# 2026-10-04, train 25 (lane/fe-a-false-edges, lane/refval-edges, lane/train24-cr2-followup merged): RE-DERIVED ONCE on
#   the merged tree with UPDATE_GOLDEN=1 (hash 723c71a3de…36d288). kParserVer 140 -> 141: above FE-A's 134/135 and
#   refval-edges' 140 (both extraction changes) and train 24's 133; kCacheVersion 28 (FE-A's ref-record change, the max);
#   kQSnapCacheScheme 17 (refval-edges' dead-kind change, the max); quality.h's mirrors move with them.
# 2026-10-04, feat/ruby-method-lookup (PR #373 review: include and extend sides): RE-PINNED with UPDATE_GOLDEN=1 (hash
#   2aaf4390cb…4f692eeb). kParserVer 142 -> 145: a Ruby extraction change (RubyClassMixin bindings, the includer mark), above
#   main's 143 and 144; kCacheVersion stays 27, kQSnapCacheScheme stays 16; quality.h's kIngestParserVerMirror moves with
#   it. The train may renumber.
# 2026-10-04, feat/ruby-method-lookup rebased onto main 2720d1c5: RE-DERIVED ONCE with UPDATE_GOLDEN=1 (hash
#   494bccc1ca…be6c147e). kParserVer 133 -> 142: the branch's eight Ruby extraction steps carried 130–137, and 142 is
#   above those, main's 133 and train 25's 141; kCacheVersion stays 27, kQSnapCacheScheme stays 16; quality.h's
#   kIngestParserVerMirror moves with it. The train may renumber.
# 2026-10-02, train 24 (recall, answer-honesty, #368, contrib-checklist, hygiene-orphans, readme-terminality merged):
#   RE-DERIVED ONCE on the merged tree with UPDATE_GOLDEN=1 (hash a7f2ec25d4…9388db). kParserVer 132 -> 133: above the two
#   merged lanes' extraction changes (130 body-less C/C++ type specifier span; 131 TS/TSX await/unary type-argument
#   calls) and train 23's 132; kCacheVersion stays 27, kQSnapCacheScheme stays 16; quality.h's kIngestParserVerMirror
#   moves with it.
# 2026-10-03, lane/fe-a-false-edges fix round: RE-DERIVED with UPDATE_GOLDEN=1 (hash 41dd4678dd…3e069f). kParserVer 134 -> 135 (the
#   lane's Rust path-call extraction change; its earlier binaries ran 134 with the old extraction). kCacheVersion stays 28.
# 2026-10-03, lane/fe-a-false-edges: RE-DERIVED with UPDATE_GOLDEN=1 (hash 30b29982af…87fa82). kParserVer 132 -> 134 (FE-A
#   extraction: member-call shape, ModuleAlias bindings, global-name shadows; 133 is train 24's), kCacheVersion 27 -> 28
#   (the ref record gains memberCall/memberRoot); quality.h's mirrors move with them; kQSnapCacheScheme stays 16. The
#   train renumbers and re-derives.
# 2026-10-03, lane/refval-edges fix round (R2 of its final review): kQSnapCacheScheme 16 -> 17. A function a value
#   holds (a struct/dict/object table entry, a callback argument; valuerefindex.h isValueReferenced) leaves the
#   Snapshot's dead set, so a v16 blob would carry the old, wider set. The pinned hash does NOT move, and that is a
#   gap in this gate, not a refactor: extract_fn's forward-declaration skip tests only the FIRST signature line.
#   computeSnapshot's two-line forward declaration therefore starts the capture, which then runs on into
#   computeHeadSnapshot, so the hashed "computeSnapshot" text is computeHeadSnapshot's body and the real
#   dead-set builder is not watched. The scheme moved anyway. The extractor fix is left to its own change,
#   since it re-pins for every lane.
# 2026-10-02, lane/refval-edges (a3ef443a): RE-DERIVED with UPDATE_GOLDEN=1 (hash 6ffa0ec399…ee4815). kParserVer
#   132 -> 140 (lane-local; a train renumbers it): RefRole::Value / RefRole::Through references are extracted for
#   C/C++, JS/TS, Python and Go. quality.h's kIngestParserVerMirror moves with it (qextractionkeycheck).
#   kCacheVersion stays 27; no hashed quality.h function changed in that commit.
# 2026-10-02, train 23 (map data sections + edit-check pairing merged): RE-DERIVED ONCE on the merged tree with
#   UPDATE_GOLDEN=1 (hash e355d7b821…1518a2). kParserVer 129 -> 132 for cache-key hygiene only (branch builds already ran
#   at 129, 130 and 131; no extraction change); kCacheVersion stays 27, kQSnapCacheScheme stays 16; quality.h's
#   kIngestParserVerMirror moves with it.
# 2026-10-01, lane/answer-honesty-067: RE-DERIVED with UPDATE_GOLDEN=1 (hash ef157dad82…be6849a). kParserVer 129 -> 130 (a
#   body-less C/C++ type specifier keeps its own span; record VALUES change, layout does not: kCacheVersion stays 27,
#   kQSnapCacheScheme unchanged); quality.h's mirror moves with it. The train may renumber.
# 2026-10-01, lane recall (await-with-type-arguments calls): RE-DERIVED with UPDATE_GOLDEN=1 (hash 05a1ead450…a9cf36).
#   kParserVer 129 -> 131 (130 is reserved by a language lane): queries/typescript and queries/tsx capture
#   `await f<T>(x)`, parsed as `(await f)<T>(x)`, as a call. Only the extraction-identity declaration moves —
#   kCacheVersion stays 27, kQSnapCacheScheme stays 16; quality.h's kIngestParserVerMirror moves with it.
# 2026-09-30, train 22 (qd-masking-stubs, fn-literal-bodies, #338 and #325 merged): RE-DERIVED ONCE on the merged tree
#   with UPDATE_GOLDEN=1 (hash 5d82542872…4b49c3d3e). kParserVer 124 -> 129 (fn-literal's 128, then ONE bump for #338 and
#   #325, whose PRs carried 125 and 98/99), kCacheVersion 25 -> 27 (fn-literal), kQSnapCacheScheme 15 -> 16 (qd-masking);
#   quality.h's mirrors move with them. The lane entries below record each lane's own pin.
# 2026-09-30, lane/fn-literal-bodies-066 fix round 2: RE-DERIVED with UPDATE_GOLDEN=1 (hash c120c79284…1a5038). kCacheVersion
#   26 -> 27, same record layout: the fnScopeStart/End VALUES changed (the scope search descends to the outer def node;
#   globally-binding nested functions stay out), so a 26 blob written by the first fix round must be refused.
# 2026-09-30, lane/fn-literal-bodies-066 fix round: RE-DERIVED with UPDATE_GOLDEN=1 (hash e2e9c3b65f…c14823). kCacheVersion
#   25 -> 26: RawDef gains fnScopeStart/fnScopeEnd (a function-local def's binding-function span, two u32 — the def
#   record's LAYOUT changes, 80 -> 88 bytes lean). kParserVer stays 128, kQSnapCacheScheme stays 15; quality.h's
#   kIngestCacheVersionMirror moves with it (qextractionkeycheck).
# 2026-09-29, lane/fn-literal-bodies-066: RE-DERIVED with UPDATE_GOLDEN=1 (hash 6105b18fb8…b20fd5). kParserVer 124 -> 128
#   (a name bound to a function literal owns the literal's body; 125/126/127 and 123 stay reserved for community PRs).
#   Only the extraction-identity declaration moves — kCacheVersion stays 25, kQSnapCacheScheme stays 15.
# 2026-09-27, feat/ruby-described-class (#338) rebased onto upstream/main 3fcd515f: RE-DERIVED with UPDATE_GOLDEN=1 —
#   kParserVer 124 -> 125 (RSpec's described_class receiver takes the group's constant; recv/recvVar change value,
#   same layout; carried as 121 on the PR, 123 stays reserved for #325). kCacheVersion stays 25, kQSnapCacheScheme
#   is untouched, so no cached Snapshot MEANING changes.
# 2026-09-27, train 21 (#220 part 2 + builtin-bind merged): RE-DERIVED on the merged tree with UPDATE_GOLDEN=1 — the
#   hash is c451a79f1c…40c2cf, unchanged from #220's entry below: builtin-bind's kQSnapCacheScheme 14 -> 15 and its
#   declinedCallMayReach exemption move no hashed declaration, and #220's kParserVer 124 is already in the pin.
# 2026-09-26 (#220 part 2): RE-DERIVED with UPDATE_GOLDEN=1 (hash c451a79f1c…40c2cf). kParserVer 122 -> 124 (a
#   TS/JS re-export `export … from` is now an Include; 123 stays reserved for #325). Only the extraction-identity
#   declaration moves — kCacheVersion stays 25, kQSnapCacheScheme stays 14 — so no cached Snapshot MEANING changes.
# 2026-09-26, lane/builtin-bind-065 fix round: RE-DERIVED with UPDATE_GOLDEN=1. isDeadCandidate is back to its base text;
#   the declined-call exemption moved into quality::declinedCallMayReach, applied by both dead-set readers after it (and
#   counted by computeDelta as declined-call-excluded=). The exemption is the same v15 meaning, never released at 15
#   before this, so no second scheme bump.
# 2026-09-26, lane/builtin-bind-065: RE-DERIVED with UPDATE_GOLDEN=1. isDeadCandidate gains one exemption — a
#   definition some call the builtin-method name gate declined could have meant (graph.h BuiltinMethodGate) is
#   not dead, as it was not before the gate, when that call bound to it by name. The dead SET's meaning moved, so
#   kQSnapCacheScheme 14 -> 15 in the same commit. kParserVer stays 122 and kCacheVersion stays 25.
# 2026-09-25 (PR #320/#67, Astro frontmatter, merged in train 20 after #310): RE-DERIVED with UPDATE_GOLDEN=1
#   (hash 98afcd66a2…c2123ebfc64). kParserVer 121 -> 122 (.astro joins kLangTable, parsed through one included
#   range over its `---` frontmatter; the PR carried 120, which #150 took first, and #310 took 121). Only the
#   extraction-identity declaration moves — kCacheVersion stays 25, kQSnapCacheScheme stays 14 — so no cached
#   Snapshot MEANING changes.
# 2026-09-24 (PR #310, Ruby attr DSL, merged in train 19 after #150): RE-DERIVED with UPDATE_GOLDEN=1
#   (hash acd95b16fc…1ac9a7d). kParserVer 120 -> 121 (indexes the Ruby attr-family's names AND the
#   inline-visibility lift; the PR carried 120, which #150 took first). Only the extraction-identity
#   declaration moves — kQSnapCacheScheme stays 14, kCacheVersion stays 25 — so no cached Snapshot MEANING
#   changes. It matches #150's brief 121/25 intermediate below, whose manifest inputs were the same.
# 2026-09-24, lane/std-nested-binding-150 (#150 delta review): RE-DERIVED with UPDATE_GOLDEN=1 — hash
#   COLLAPSES BACK to 82d60238f7…08e7e9b (identical to the 2026-09-23 entry below). kParserVer 121 -> 120: the
#   prior entry's 121 bump is undone, not superseded — 121 never reached main or a release (this whole
#   sequence happened inside one lane before merge) and this codebase's caches are per-worktree, so no reader
#   anywhere could hold a cache written under that brief-lived intermediate value. The F1/F2 correctness fix
#   itself is NOT reverted, only its separate version bump; kParserVer 120 now covers both the original #150
#   extraction facts and the F1/F2 fix to how one of them is computed, folded into one history entry in
#   ingest_cache.h. kCacheVersion stays 25. Mirrored in quality.h's kIngestParserVerMirror in the same commit.
# 2026-09-23 (later same day), lane/std-nested-binding-150 (#150 adversarial review, F1/F2): RE-DERIVED with
#   UPDATE_GOLDEN=1 (hash acd95b16fc…1ac9a7d — SUPERSEDED the same day by the 2026-09-24 entry above). ONE
#   manifest input moved again: kParserVer 120 -> 121 — the VALUE RawDef::scopeRootsStd computes changed (a
#   3+-segment out-of-line std definition's chain root was read from the wrong node; a std-rooted variable's
#   "has a body" test was fixed to skip non-function kinds), not the record shape, so kCacheVersion stayed 25
#   and kQSnapCacheScheme was untouched. Mirrored in quality.h's kIngestParserVerMirror in the same commit.
# 2026-09-23, lane/std-nested-binding-150 (#150) on origin/main 60b65f02: RE-DERIVED with UPDATE_GOLDEN=1
#   (new hash 82d60238f7…08e7e9b). ONE manifest input moves: ingest_cache.h's kParserVer 119 -> 120 and
#   kCacheVersion 24 -> 25 (RawRef gains `qualifierRootsStd`, RawDef gains `scopeRootsStd` — the two facts
#   graph.h::keepStdQualifiedCandidates needs to tell a NESTED std:: call (`std::ranges::move`) from a
#   same-shaped user namespace), mirrored in quality.h's kIngestParserVerMirror/kIngestCacheVersionMirror in
#   the same commit (static_assert). This is an EXTRACTION-IDENTITY change only — no Snapshot dead-set/
#   clone-group/blob-shape semantics moved, so kQSnapCacheScheme is untouched.
# 2026-09-20, TRAIN 13 (integration/train-13 on main ae6e3e7a: lane/t13-contrib-finish a7281dea,
#   lane/t13-honesty-fixes 0cf97744): RE-DERIVED ON THE FINAL MERGED TREE with UPDATE_GOLDEN=1.
#   TWO manifest inputs move, both from the honesty lane:
#     (a) ingest_cache.h's kParserVer 118 -> 119 (fix 3 re-captures a Java/Kotlin `import` as
#         @reference.import instead of @reference.call — an extraction-shape change, so the bump is
#         mandatory), mirrored in quality.h's kIngestParserVerMirror in the same commit (static_assert).
#     (b) computeDelta gains reportReusedClones's two clone-group demotions (fix 2): the all-test-script
#         skip and the idiom -> minor demotion, both copied verbatim from its sibling reportNewClones.
#   NO kQSnapCacheScheme BUMP (stays 14). Neither input changes what a cached Snapshot MEANS: (b) is a
#   report-time demotion inside computeDelta — the clone groups it reads, their identity, the dead set and
#   the serialized fields are all untouched, and a blob written before it holds exactly the same entries.
#   (a) changes extraction, which is precisely what kParserVer exists to invalidate, and it does so at a
#   coarser grain than the scheme would: MEASURED on test/kotlinfix with RIPWIRE_DATA_HOME pointed at a
#   scratch dir, a blob written by ae6e3e7a is REFUSED by this build, cold and warm alike --
#     ripwire: cache .../ripwire-85882b163b917aea-lean.bin: parser-version — not used; this run parses
#              from source and rewrites it
#     [math degraded] ingest: cache blob parserVer mismatch (older binary ...) — rejected and rebuilt
#   and both runs answer files=3 symbols=31 edges=14, against ae6e3e7a's 32/15. So no stale blob survives
#   to be believed, and the scheme number would add nothing the parser version has not already refused.
# 2026-09-20, TRAIN 12 (integration/train-12 on main 755f9026: lane/t12-filescope-calls 31d96f40,
#   lane/t12-qd-noop-diff d54ce3da, lane/t12-lineage-graft 9a756bb6): RE-DERIVED ON THE FINAL MERGED TREE with
#   UPDATE_GOLDEN=1. TWO members move manifest text, not one. The qd-noop lane's own entry is below; the
#   file-scope lane (issue #60) ALSO edits two manifest functions and never ran this gate, because the gate
#   invokes no verb and its selection rule is by verb used — it is red on that lane's own head 31d96f40
#   (current=179278fe…, pinned=a8b6c050…), which is a lane gap this train closes, not a merge defect.
#   WHAT #60 CHANGES: isDeadCandidate returns false for the new SymKind::ModuleScope (a minted per-file owner
#   with an empty extent, so there is no body to call dead), and topLevelCalleeNameHashes — the file-scope
#   call-site evidence the dead set consults — widens `fromSymbol == kNoNode` to ALSO accept a reference owned
#   BY a module-scope owner. The mint is what made the old predicate select nothing, so the widening RESTORES
#   the pre-mint evidence set rather than changing it.
#   NO kQSnapCacheScheme BUMP, on measured evidence rather than on the argument alone. Same nine-byte Python
#   fixture (a `helper()` defined in lib.py, called at module scope from run.py), --no-cache, sidecar written
#   by each binary:
#     755f9026 (base): ccx/loc/nest/params/defs/bodyq for ONE key, 6841194625556899 → loc 2, bodyq d0491b0e0f47637c
#     this tree      : the SAME key with the SAME values, PLUS one all-zero key (53bcd7ef7da4e2d4) — the owner
#   So no entry an older blob can hold means anything different here: what counts as dead, a clone group's
#   identity and the serialized fields are untouched. The population grows by one zero-valued key per file that
#   holds a top-level call, and that growth is INERT — a commit that ADDS such a file reports regressions="0"
#   api-new-surface="0" (measured), because an owner is excluded from the public-API decision, isDeadCandidate, codeLocByNode
#   and computeDelta's churn arm, and its metrics are all 0, which is under every bar. Independently, the v14
#   producer identity (a SHA-256 over every file under src/ and queries/) is folded into qsnapExclHex AND the
#   sidecar header, so a blob or baseline written by 755f9026 (producer 819ef2bf…) is never named or believed by
#   this build (producer 8c8b43cb…) in the first place. kParserVer and its mirror stay 118 (the mint runs in
#   ingest.cpp's build-model tail, AFTER the parse cache is released, so no cached RawDef/RawRef record format
#   moves and the new enumerator is never written to a cache; qextractionkeycheck rc=0), kCacheVersion stays 24,
#   kQSnapCacheScheme stays 14, kHeadSnapCacheScheme stays 1.
# 2026-09-20, lane/t12-qd-noop-diff (issue #228 part 1, on main 755f9026): computeSnapshot gained an OPTIONAL
#   per-fileId membership filter (`fileInBaseline`) for the new IDENTITY BASIS (computeHeadBasis, same file).
#   NO kQSnapCacheScheme BUMP, and the reason is that the filter never reaches a cached blob: computeHeadSnapshot
#   — the only function that writes or reads a qsnap/qheadsnap Snapshot — still calls computeSnapshot with the
#   parameter defaulted to nullptr, in which case every branch the filter guards is the branch that ran before
#   (membership always true, no key erasure, every clone group kept). The identity basis itself never probes and
#   never writes those caches (it has no archived tree to key them to), so a blob written by ANY binary still
#   means exactly what it meant. What a cached Snapshot represents is therefore unchanged: the manifest text
#   moved, the semantics did not. kParserVer and its mirror stay 118, kCacheVersion stays 24,
#   kQSnapCacheScheme stays 14, kHeadSnapCacheScheme stays 1.
# 2026-09-19, TRAIN 10 (integration/train-10 on main 59b241d7: lane/t10-mcp-coverage 12970e48):
#   RE-DERIVED ON THE FINAL MERGED TREE with UPDATE_GOLDEN=1 — the hash is UNCHANGED at a8b6c050….
#   The member adds two MCP tools (src/mcpverbs.h, src/mcp.h, src/mcprefusal.h) and lifts --affected's
#   renderer into src/testmap.h; none of the 17 functions the tripwire comment names moved, and nothing
#   on the extraction path was touched. kParserVer and its mirror stay 118, kCacheVersion stays 24,
#   kQSnapCacheScheme stays 14.
# 2026-09-19, TRAIN 9 (integration/train-9 on main 56163633: lane/r1-compact-default a02931a0,
#   lane/t9-mergescout-empty 2480bc5c): RE-DERIVED ON THE FINAL MERGED TREE with UPDATE_GOLDEN=1 — the hash is
#   UNCHANGED at a8b6c050…. t9-mergescout-empty rewrites materializeCommitTree (src/quality.h), but that
#   function is not one of the 17 the tripwire comment names, so no manifest input moved. kParserVer and its
#   mirror stay 118, kCacheVersion stays 24, kQSnapCacheScheme stays 14: neither member touches extraction.
# 2026-09-19, TRAIN 8 (integration/train-8 on main 92bc055e: lane/r2-answer-first 9637d1a3,
#   lane/r2-sections-stub-priced 632ad12f, lane/t8-cr-followups 3085d8ca, lane/t8-notes-degrade 9d90f1d2):
#   RE-DERIVED ON THE FINAL MERGED TREE with UPDATE_GOLDEN=1 — the hash is unchanged at t8-cr's a8b6c050…
#   (kParserVer 118 is t8-cr's; no other member touches a manifest function or kParserVer/kCacheVersion).
# 2026-09-19, lane/t8-cr-followups (CodeRabbit follow-up, thread 4053600599, on main 92bc055e):
#   kParserVer and its mirror 117 -> 118 — isJsxIntrinsicTagIdentifier (src/ingest_names.h) now tests
#   ASCII-lowercase directly instead of `!isUppercase`, so `<_Widget/>`/`<$Widget/>` are kept as
#   components instead of being wrongly dropped as intrinsic tags. No manifest FUNCTION changed (the
#   fixed function lives in ingest_names.h, outside the hashed manifest); the kParserVer declaration
#   text is the only manifest input that moved. kCacheVersion stays 24, kQSnapCacheScheme stays 14.
# 2026-09-19, TRAIN 7 (integration/train-7 on main 21547208: lane/disclose-sink-form 6998265d, lane/jsx-element-calls
#   86bc0151): RE-DERIVED ON THE FINAL MERGED TREE. Both lanes bumped kParserVer 114 -> 115 over main e54b688e; main is
#   116 after train 6, so the train sets ONE value past all, 117, and its mirror with it (extract-partial re-extraction;
#   #285 JSX element calls + the .tsx query). No member changes a manifest function (git diff -W shows no hunk inside
#   one); the kParserVer declaration text is the only manifest input that moved. kCacheVersion stays 24,
#   kQSnapCacheScheme stays 14. The two member entries below record their lane-local 115.
# 2026-09-18, TRAIN 6 (integration/train-6 on main e54b688e: 14 members, lane/py-module-alias-ambiguous e7ee52c0 the only
#   extraction change): RE-DERIVED ON THE FINAL MERGED TREE. kParserVer and its mirror 114 -> 116 as that lane declared
#   (115 = the RawBind "module" marker on a Python `import a.b [as c]` bind, 116 = the rebinding-form VarDecl binds that
#   veto a rebound alias); no other member changes extraction, so no second bump. The lane left this pin at main's value
#   (the gate was red on its head). kCacheVersion stays 24, kQSnapCacheScheme stays 14 (no member changes a manifest
#   function; the ingest_cache.h declaration text is the only manifest input that moved).
# 2026-09-19, DEGRADE DISCLOSURE (test/skipreasoncheck.sh arm 10, lane/disclose-sink-form): kParserVer and its mirror
#   114 -> 115 over main e54b688e (the landing train re-derives the number) — a partially extracted file is written to the
#   cache as UNKNOWN and itemized why="extract-partial"; a cache written before stored its partial facts under the real
#   hash, which a warm run would serve as whole. kCacheVersion stays 24, kQSnapCacheScheme stays 14.
# 2026-09-17, TRAIN 5 (integration/train-5 on main a6868f75: #282 ad7a9d56, lane/rule2b-assignment-veto 626810b3,
#   lane/field-base-member 6b8f539e): RE-DERIVED ON THE FINAL MERGED TREE, carried from no side. kParserVer and its
#   mirror in merge order over main's 112: #282 = 113, the veto lane = 114 (its ingest fix records a reference-returning
#   definition's parameters); field-base-member is resolve-side and changes no extraction. kCacheVersion is #282's 24
#   (the ref record gained viaArrow) and its mirror moves with it; kQSnapCacheScheme stays 14 (no member changes a
#   manifest function). The member entries below are renumbered to the train's numbers.
# 2026-09-17, REFERENCE-RETURNING DEFINITIONS (test/narrowcheck.sh arms 61-63, test/shadowcheck.sh arms am and q8,
#   lane/rule2b-assignment-veto): kParserVer and its mirror -> 114 on integration/train-5 after #282's 113 (the lane
#   declared 112 over its own base) — a C++/ObjC definition returning `T&`/`T&&` records its parameters, and an
#   attributed declarator its VarDecl, so Rule 2b's declaration-only veto has the records it reads. The extracted bind
#   SET changes; kCacheVersion stays 24, kQSnapCacheScheme stays 14.
# 2026-09-17, SMART-POINTER MEMBERS (test/fieldnarrowcheck.sh arm p, PR #282): kParserVer and its mirror -> 113 and
#   kCacheVersion and its mirror -> 24 on integration/train-5 (the PR declared 103 -> 104 and 22 -> 23 over its base; main
#   had spent 112 and 23). A member written `std::unique_ptr<T>` / `std::shared_ptr<T>` records T, reached through `->`
#   alone, and every call reference records whether its member access was `->`: the ref record grows one u8, a FORMAT
#   change. The qsnap scheme does not move — the snapshot LAYOUT is unchanged, and the producer identity already keys every
#   blob to the build whose resolution made it.
# 2026-09-17, TRAIN 4 (integration/train-4 on main a2b3cd6e: lane/rule2-irbuilder-local 217544bc, lane/using-base-reexport
#   2ca5fe7a, lane/followups-scan-0917 fee1516b, lane/skillscan-unscanned-file 116ad012, #279 b2514bd2, #280 e5f9a50a,
#   #231 via lane/finish-231 9eacccc6, #224 e9c5f283): RE-DERIVED ON THE FINAL MERGED TREE, carried from no side. kParserVer
#   and its mirror over main's 110 in merge order: the vexing-parse locals lane = 111 (it claimed 111), #280 = 112 (it
#   claimed 111); every other member is resolve-, verb- or test-side and changes no extraction. kCacheVersion stays 23;
#   kQSnapCacheScheme stays 14 (no member changes a manifest function). #280's entry below is renumbered; the
#   vexing-parse lane carried no entry of its own.
# 2026-09-17, BLOCK-SCOPE DIRECT-INITIALIZED LOCALS (test/narrowcheck.sh arms 52-60, lane/rule2-irbuilder-local):
#   kParserVer and its mirror 110 -> 111 on integration/train-4 — a body-local `IRBuilder<> Builder(Rem);` no longer
#   mints a function symbol, so its type binding attributes to the enclosing function. Symbols and fact attribution
#   change; kCacheVersion stays 23, kQSnapCacheScheme stays 14.
# 2026-09-17, TYPE ALIASES (test/fieldnarrowcheck.sh arm t, PR #280): kParserVer and its quality.h mirror -> 112 on
#   integration/train-4 after the vexing-parse locals lane's 111 (the PR declared 99 -> 105, then 111 on its merge of main
#   a2b3cd6e) — a C/C++/ObjC typedef / using
#   alias of a named class records its target on the compose record shape (format unchanged, kCacheVersion stays 23).
#   kQSnapCacheScheme stays 14: the extraction identity (the mirrors) keys every blob. Re-pinned on the merged tree; the
#   landing train assigns the number and re-derives this pin.
# 2026-09-17, JAVA CATCH / ENHANCED-FOR / RESOURCE SHADOWS (test/javamethodrefcheck.sh, PR #281's CodeRabbit round on
#   #235's code): kParserVer and its mirror 109 -> 110 on integration/train-3 — three Java declaration forms now emit
#   VarDecl shadow binds, an extraction change. kCacheVersion stays 23; kQSnapCacheScheme stays 14 (no manifest function
#   changed). Re-pinned on the train tree.
# 2026-09-17, TRAIN 3 (integration/train-3 on integration/train-1b a9549214, then 1b's fix push 30f6893c: #268 e5ca33b5,
#   #276 50b97b7b + 97b499f0, lane/small-fixes-0917 d33e4522, #278 379d9faa, #235 caaf84e2, #233 1ca964b8, #267 b3270335):
#   RE-DERIVED ON THE FINAL MERGED TREE, carried from no side. kParserVer and its mirror are assigned in merge order over
#   train 1b's 103: #268 changes no extraction, #276 = 104, small-fixes = 105, #278 = 106, #235 = 107 (two PR steps land as
#   one), #233 = 108, #267 = 109. The members declared 103, 100, 104, 98, 98 and 97 over their own bases and pinned their
#   own hashes; none hashed 109. kCacheVersion is #278's 23 and its mirror moves with it; kQSnapCacheScheme stays train 1's
#   14 (no member changes a manifest function). The member entries below are renumbered to the train's numbers.
# 2026-09-15, JAVA TYPE::METHOD REVIEW (test/javamethodrefcheck.sh, issue #74, PR #235): parserVer and its quality mirror
#   move to 107 on integration/train-3 after #278's 106 (the PR declared two steps, 96 -> 97 -> 98, over main) — Java
#   shadow binds gain lexical spans and inferred lambda parameters are captured. Extracted bind facts change; kCacheVersion
#   stays #278's 23 and kQSnapCacheScheme stays train 1's 14 (Binding already has spans).
# 2026-09-15, JAVA TYPE::METHOD (test/javamethodrefcheck.sh, issue #74, PR #235): the PR's first step (declared 96 -> 97;
#   107 with the review step on the train) — method_reference member names after `::` plus declaration-aware resolver
#   gating. #216 had already spent 96 on internalLinkage, so the PR re-bumped (never-reuse). RecvKind::JavaTypeCandidate
#   is appended (after train 2b's literal kinds), record shapes and snapshot semantics are unchanged. Old extraction facts
#   must be re-parsed.
# 2026-09-17, ASSIGNMENT TYPES (test/narrowcheck.sh arms 44-51, PR #278): kCacheVersion 22 -> 23 and kParserVer -> 106 on
#   integration/train-3 after small-fixes' 105 (the PR declared 99 -> 104 over main), with both quality.h mirrors — a C++
#   assignment's bind record gains the isFromAssignment u8, and buildGraph keeps its callee-read type only when a class of
#   that name exists. kQSnapCacheScheme stays train 1's 14: the extraction identity (the two mirrors) and the producer
#   identity already key every blob, and no snapshot semantics changed.
# 2026-09-17, A4 (lane/small-fixes-0917, found-items 2026-09-17): kParserVer -> 105 on integration/train-3 after
#   #276's 104 (the lane declared 99 -> 100 over main), mirrored in
#   src/quality.h's kIngestParserVerMirror in the same diff (test/qextractionkeycheck.sh asserts the
#   equality) — `.hxx` gained a src/ingest_crawl.h kLangTable row (Lang::Cpp, same as .hpp/.hh); the crawl
#   previously skipped every `.hxx` file outright, so a tree that spells its headers `.hxx` now yields NEW
#   files/symbols/edges a pre-bump cache never saw. kQSnapCacheScheme stays 14: no cache KEY or blob-shape
#   semantics changed, only the extraction identity (old extraction facts must be re-parsed, not re-keyed).
# 2026-09-17, TEMPLATE ARGUMENTS IN A RECEIVER'S TYPE (test/narrowcheck.sh arms 39-43, PR #276): parserVer and its quality
#   mirror move to 104 on integration/train-3 (the PR declared 99 -> 103 over main; train 1b's 103 is ahead of it) — a C++
#   declaration's Type/ParamType record takes its type's last name through the grammar's fields, so an unqualified
#   template-id records a type at last and `Outer<int>::Inner` records `Inner`, not `Outer`. Record layouts are unchanged,
#   so kCacheVersion stays 22; kQSnapCacheScheme stays train 1's 14: no key or snapshot semantics changed, only the
#   extraction identity. Old extraction facts must be re-parsed. The train re-derives this pin on the merged tree.
# 2026-09-17, TRAIN 1b (#277, integration/train-1b, built on train 2b): kParserVer and its mirror 102 -> 103 for the
#   maintainer fix on #244's JS/TS literal receivers (a signed numeric literal, (-1).toFixed(), is a number receiver;
#   CodeRabbit on #277). An extraction change, so the parser version moves and the mirror moves with it; the qsnap
#   scheme does not (the snapshot LAYOUT is unchanged, only which extraction produced it). Re-pinned on the train tree.
# 2026-09-17, TRAIN 2b (integration/train-2b: #244 a948bf46, #243 6b234717, #256 8464f3be, lane/field-final-segment
#   a23f4ec3, built on main bcd3b016, then merged with main ea03af88 and b09b53a9 = train 1): RE-DERIVED ON THE FINAL
#   MERGED TREE, carried from no side. kParserVer and its mirror are assigned in merge order over trains 1 and 2's 99:
#   #244 = 100, #243 = 101, #256 = 102 (the lanes declared 97, 99 and 100); the field lane does not bump.
#   kCacheVersion stays 22; kQSnapCacheScheme is train 1's 14 (this train changes no snapshot semantics). Every lane pin hashed its
#   own number over its own base, so none hashed the merged declaration lines; the three lane entries below are
#   renumbered to the train's numbers.
# 2026-09-16, C++ TEMPLATE SCOPES (test/cpptmplscopecheck.sh, PR #256): parserVer and its quality mirror move to 102 on
#   integration/train-2b (the PR declared 100) — a primary template's out-of-line member keys the bare template name,
#   a specialization keeps its canonical template-id, a reference keeps the template-id it writes, and a class
#   specialization header's base clause is captured as inherit refs. No record layout changes: kCacheVersion stays 22. kQSnapCacheScheme stays
#   12: no manifest function changed, only extraction identity. Old extraction facts must be re-parsed.
# 2026-09-16, MEMBER TEMPLATE CALLS (lane/template-call-edges; test/cppqualcheck.sh §12): RE-PIN ONLY, kQSnapCacheScheme STAYS 12.
#   kParserVer and kIngestParserVerMirror -> 101 on integration/train-2b (the PR declared 96 -> 99); kCacheVersion STAYS 22. A C++ member call with explicit
#   template arguments (`r.f<T>()`, `p->f<T>()`, `x.template f<T>()`) now mints a call reference, and the `template`
#   disambiguator no longer leaks into a qualified call's name or qualifier, so the extracted SET and names change and
#   only the parser version can reject a v96 blob; no record changes shape. No manifest function changed.
# 2026-09-16, TS/JS LITERAL RECEIVERS (issue #163, PR #244): kParserVer and its quality mirror move to 100 on
#   integration/train-2b (the PR declared 96 -> 97; renumbered in merge order over train 2's 99).
#   RecvKind gains LitString/LitArray/LitRegex/LitNumber/LitBoolean (appended u8). Cache format unchanged
#   (kCacheVersion stays 22). A `"x".replace()` call no longer takes the bare-name ladder. Extraction
#   identity moved; snapshot scheme unchanged. Old extraction facts must be re-parsed.
# 2026-09-17, TRAIN 1 x TRAIN 2 (integration/train-1 merging main bcd3b016 = #265): RE-DERIVED ON THE MERGED TREE,
#   carried from neither side. Train 1 pinned a37d1539 over kQSnapCacheScheme 14 (#253 13, #255 14) with parserVer 96;
#   train 2 pinned 95818fe5 over parserVer 99 (#248 97, #254 98, #257 99) with the scheme at 12. Neither hashed the
#   other's lines. The merged manifest carries scheme 14 and parserVer/mirror 99, and qextractionkeycheck proves the
#   mirror. No new bump: train 2 moved extraction only, and train 1's producer identity already keys every blob per build.
# 2026-09-17, TRAIN 2 (integration/train-2 on main 9f44a363: #248 186fcb84, #254 0585b2f3, #257 50129f8c): RE-DERIVED ON
#   THE MERGED TREE, carried from no side. kParserVer is assigned in merge order from main's 96: #248 = 97, #254 = 98,
#   #257 = 99, the numbers each lane already declared. kCacheVersion stays 22; kQSnapCacheScheme stays 12. Main's pin
#   (37dac79a, #249's qsnapCountFits) hashed parserVer 96 over the new deserializeSnapshot; the lanes' pins (#248
#   db0e8cce at 97, #254 8ca11f67 at 98, #257 01ea4c63 at 99) hashed their numbers over the manifest before #249,
#   so none of them hashed the merged declaration lines. #243 also declares 99 and carries #257's pin 01ea4c63: a
#   clean merge of a wrong population, so it re-bumps over this train's number when it lands.
# 2026-09-16, STD-TYPED MEMBER FIELDS (test/fieldnarrowcheck.sh arm q): parserVer and its quality mirror move 98 -> 99 —
#   a C++ field's compose record carries the namespace its type was written in as its qualifier (`std` for
#   `std::string name_;`). Record layouts are unchanged, so kCacheVersion stays 22; kQSnapCacheScheme stays 12: no key
#   or snapshot semantics changed, only the extraction identity. Old extraction facts must be re-parsed.
# 2026-09-16, RECEIVER QUALIFIERS (test/narrowcheck.sh arms 17-24): parserVer and its quality mirror move 97 -> 98 — a
#   C++ assignment from a constructor (`x = std::map<K, V>()`) records the constructor's qualified text, as a
#   declaration's record already did at 97 (parameter receivers, lane/param-receiver-binding, re-pinned there).
#   Record layouts are unchanged, so kCacheVersion stays 22; kQSnapCacheScheme stays 12: no key or snapshot semantics
#   changed, only the extraction identity. Old extraction facts must be re-parsed.
# 2026-09-16, PRODUCER IDENTITY (test/qsnapproducercheck.sh): serializeSnapshot/deserializeSnapshot write and refuse
#   a new header field — fnv1a64 of the build's source identity (cmake/source_identity.cmake) — and qsnapExclHex /
#   qbodyExclHex fold it into the key, because a dead set is a function of call RESOLUTION and nothing in the key
#   moved with it: two builds that resolve differently served each other's dead set. HEADER SHAPE change →
#   kQSnapCacheScheme 13 -> 14 (13 is the root-spelling bump below; the two landed in one integration train) and
#   kQBodyCacheScheme 3 -> 4, then re-pinned. Extraction unchanged: parserVer 96.
#   Since this pin a missed bump no longer serves a wrong answer across builds (any source change renames the
#   blob); this gate still asks the question, and its log still records the answer.
# 2026-09-16, ROOT-SPELLING INVARIANCE (#228, test/rootspellingcheck.sh): isDeadCandidate reads the fixture and
#   test-script exemptions off model.h::rootRelPath instead of the path as the root was typed, and the call graph
#   a Snapshot is built from now resolves root-relative imports under every root spelling (resolve.h, graph.h —
#   files this manifest cannot hash, which is why the bump is argued here rather than detected). A v12 blob for an
#   unchanged sha can carry the pre-fix dead set: kQSnapCacheScheme moves 12 -> 13. Extraction identity unchanged.
# 2026-09-16, CRASH LANE (#249; test/cachefuzzcheck.sh Parts 2 and 5): RE-PIN ONLY, kQSnapCacheScheme STAYS 12.
#   deserializeSnapshot now checks each vector count against the bytes left (qsnapCountFits) before it reserves.
#   The check only refuses a count no blob of that length can hold, and every blob serializeSnapshot writes
#   passes it. It refuses a corrupt blob earlier, on the path that already refused it, so nothing about what a
#   cached Snapshot means or how it is laid out changed. Extraction identity is unchanged.
# 2026-09-16, PYTHON DISPATCH (#228): inherited self/cls calls make overrides possible live targets.
#   kQSnapCacheScheme moves 11 -> 12; pythonDispatchedMethodIds joins the semantic manifest.
#   Both snapshot and delta consult the same set; extraction identity is unchanged.
# 2026-09-13, INTERNAL LINKAGE (test/decltodefcheck.sh arm B2, CodeRabbit on #139): parserVer and its quality mirror
#   move 95 -> 96 — every C/C++ def carries a syntactic `internalLinkage` bit (anonymous namespace at any depth, or
#   a namespace-scope `static`), and the decl-to-def widening drops such a definition for another file's declaration.
#   The def record grows by one u8, so kCacheVersion and its mirror move 21 -> 22 as well. kQSnapCacheScheme stays 11:
#   no key or snapshot semantics changed, only the extraction identity. Old extraction facts must be re-parsed.
# 2026-09-12, ELIXIR SEMANTICS (test/elixirsemanticcheck.sh, PR #81), merged onto main: parserVer and its quality
#   mirror move 94 -> 95 for module/name/arity identities, lexical imports, defaults, captures, delegates,
#   attributes and protocol/behaviour relationships. Binding/Reference record layouts are unchanged:
#   kCacheVersion stays #139's 21 and kQSnapCacheScheme stays 10. Old extraction facts must be re-parsed.
# 2026-09-12, ELIXIR ARITY FOLD (PR #81 review item 4, test/elixirnamearitycheck.sh arm C): pathQualifiedKey
#   gained a Symbol overload that folds an Elixir `name/N` arity out of the KEY (run/1 and run/2 are one piece
#   of source, as C++ overloads are); computeSnapshot and bodyHashesBySym key through it. SEMANTICS changed
#   for one language's keys → kQSnapCacheScheme 10 -> 11, then re-pinned. Extraction unchanged: parserVer 95.
#   Landed at 95, not the 87 the branch carried — main spent 87..92 while it was open and the 0.6.1 round
#   takes 93 (#139) and 94 (#172): RE-BUMPED to the next free number over the merged tip, per the collision
#   rule in ingest_cache.h's kParserVer note. RE-DERIVED ON THE MERGE (the branch's pin hashed 87 over 18).
#   RE-DERIVED AGAIN on the merges with main 558a2e03 (#139: 93 over 21) and #172 208433b2 (94 over 21): neither
#   side hashed 95 over 21. The value equals the branch's pre-merge ce851b68 — neither #139 nor #172 changed a
#   manifest function or kMergeDiffArgs, and the branch already declared 95 over 21.
# 2026-09-12, `#if 0` ALL ROLES + DEFINITIONS (fix/ppdead-all-roles, PR #172; test/ppdeadrolescheck.sh): RE-PIN ONLY, kQSnapCacheScheme STAYS 10.
#   kParserVer 93 -> 94 and kIngestParserVerMirror -> 94; kCacheVersion STAYS #139's 21. The decided-dead filter now
#   drops every fact a C-family file captures inside a decided-dead range (every --uses role, the Include record, and a
#   definition sited at its name), so the extracted SET shrinks and only the parser version can reject a v93 blob; no
#   record gains or loses a field. The branch was written as 92 -> 93 over cache 20 and RENUMBERED on the merge with
#   main 558a2e03, where #139 had already spent 93: its pre-merge pin hashed 93 over 20 and main's hashed 93 over 21, so
#   neither side hashed the merged 94/21 declaration lines. This lane changes no Snapshot-side function.
# 2026-09-11, RUBY ARGUMENT + RESCUE CONSTANTS (feat/ruby-argument-rescue-constants, PR #139): RE-PIN ONLY, kQSnapCacheScheme STAYS 10.
#   Both extraction-identity lines moved: kParserVer 92 -> 93 (a constant argument of a call/super/yield and a rescue
#   class are symbolic Include records; an older blob lacks them, so the parser version is what rejects it) and
#   kCacheVersion 20 -> 21 (Include gains `bool isValueUse`, a fourth u8 in the record — the origin bit the call
#   narrow skips; a FORMAT change). kIngestParserVerMirror 93 and kIngestCacheVersionMirror 21 in the same diff,
#   test/qextractionkeycheck.sh green. RE-DERIVED ON THE MERGE with main 40a1895b (the branch's pre-merge pin
#   hashed 89 over 18). The twelve manifest functions are byte-identical; no snapshot field changed shape.
# 2026-09-11, YAML UNSIGNED CHAR (fix/yaml-scanner-unsigned-char-2026-09-11, PR #140; test/vendorpatchcheck.sh arm K):
#   kParserVer 91 -> 92 and kIngestParserVerMirror -> 92, kCacheVersion STAYS 20 and kQSnapCacheScheme STAYS 10.
#   EXTRACTION identity, and the only kind this repo cannot see from its own CI: vendor patch
#   yaml/003-scan-status-enum gives tree-sitter-yaml's scan status a real enum type instead of returning SCN_FAIL
#   (-1) through plain `char`. Where `char` is UNSIGNED — aarch64 Linux, which is where the linux-arm64 release
#   asset is built — that -1 came back as 255 and no `case SCN_FAIL:` matched it, so a malformed %-escape in a tag
#   parsed as a clean tagged scalar there and as ERROR everywhere else. The patch makes the unsigned-`char` build
#   agree with the signed one, which is byte-identical HERE and a changed parse THERE; kArtifactArch cannot tell an
#   aarch64 blob from an x86-64 one, so only this version can reject a blob the pre-patch unsigned-`char` binary
#   wrote. No Snapshot-side function changed and record SHAPES are untouched. RE-DERIVED ON THE MERGE with main
#   1ad9184a, not carried: the lane's pre-merge tree hashed 88 over kCacheVersion 18 and main's pin hashes 91 over
#   20, so neither side hashed the merged 92/20 declaration lines.
# 2026-09-11, KOTLIN (test/kotlincheck.sh, PR #126): kParserVer 90 -> 91 and kIngestParserVerMirror -> 91, as the
#   contributor's head 1e21943a carries them. Main stands at 90 since #135, so 91 is also the land-time
#   value. A 24th grammar joins kLangTable (.kt), so the crawl admits files it previously refused and only the
#   header version can reject a v90 blob. The port also widens ingest_sidecap.h's positional body fallback and adds
#   Kotlin's scope walker, countParams and complexity arms; its vendor patch kotlin/002 changes a real parse; and the
#   maintainer round refuses a .kt file whose string templates nest past kMaxKotlinStringNestDepth before the parse.
#   All of that is extraction identity for .kt only. Record SHAPES are unchanged (a refused file's record is written
#   UNKNOWN with the existing encoding), so this lane leaves kCacheVersion at #135's 20. No Snapshot-side function changed and
#   kQSnapCacheScheme stays 10. RE-PINNED ON THE MERGED TREE, carried from neither side: main's #132 pin predates
#   this lane's constants, and the PR's pin predates #132's readRegisterMacrosConfig move. RE-DERIVED AGAIN on the
#   merge with main 1187b7f3 (#135): the lane's pin (957701449b76...) hashed 91 over kCacheVersion 18 and #135's
#   (d8dcd5c0b3f9...) hashed 90 over 20, so neither hashed the merged 91/20 declaration lines.
# 2026-09-11, EXTENT HONESTY + MEMBER-MACRO RE-PARSE (fix/cpp-macro-member-reparse-2026-09-11; test/extentcheck.sh,
#   test/macroreparsecheck.sh): kParserVer 88 -> 89 -> 90 and kCacheVersion 18 -> 19 -> 20, with
#   kIngestParserVerMirror / kIngestCacheVersionMirror moved in the same commits. Both are EXTRACTION identity:
#   89 gives every def record the RawDef::recovered u8; 90 extracts a C-family file whose first parse holds error
#   bytes from a re-parse with its semicolon-less member macro invocations blanked, and the FILE record grows
#   FileHealth::macroBlanked. Only the hashed ingest_cache.h declaration lines moved; quality.h's one hunk is the
#   mirror block, outside every manifest function. kQSnapCacheScheme STAYS 10: the mirrors already key each qsnap
#   blob on the extraction behind it, and what a cached Snapshot MEANS is untouched. RE-DERIVED ON THE MERGE with
#   main 096e3544, not carried: the lane's pin (e1e921ca, over 5afadeca) lacked #132's readRegisterMacrosConfig
#   read below, and #132's pin (e005aacc) lacked these version lines, so neither side hashed the merged manifest.
# 2026-09-11, OUT-PARAM RETURNS (lane/outparam-returns-2026-09-11, PR #132): RE-PIN ONLY, kQSnapCacheScheme STAYS 10.
#   One manifest function's SOURCE moved, and only its read. Because readWholeFile returns
#   std::optional<std::string> now, readRegisterMacrosConfig went from
#     if( !docparse::detail::readWholeFile( configPath( root ), text ) || text.empty() )
#   to
#     const std::string text = docparse::detail::readWholeFile( configPath( root ) ).value_or( std::string() );
#     if( text.empty() )
#   Absent, unreadable and empty still all return the inert config. The other eleven manifest functions, and
#   the ingest_cache.h / gitmine.h identity lines, are byte-identical, checked function by function with this
#   gate's own extract_fn. End to end, as the entries below settle it: --quality-baseline written by the
#   pre-change binary (5afadeca) and by this one, on the same corpus, is BYTE-IDENTICAL, 2,454 B on
#   test/fixture and 969,627 B on the real src/ tree. Refactor-only arm: re-pin, do not bump the scheme.
# 2026-09-10, DART (test/dartcheck.sh): kParserVer 87 -> 88 and kIngestParserVerMirror -> 88. A 23rd
#   grammar joins kLangTable, so the CRAWL ADMITS FILES IT PREVIOUSLY REFUSED: a v87 blob's file list has
#   no record for the `.dart` it never saw, the file is ABSENT rather than stale, and only the header
#   version can reject the blob — the same class as the plain-text prose tier below. The commit also
#   extends the definition SPAN for Dart only (dartFollowingBody, adopted in ingest_sidecap.h) and adds
#   formal_parameter_list to cc_isParamList; both are extraction identity, which is exactly what parserVer
#   covers, and every other language is byte-identical (verified against the pre-change binary on src/ and
#   on a 1 406-file multi-language corpus). Record SHAPES are unchanged, so kCacheVersion stays 18. No
#   Snapshot-side function changed and kQSnapCacheScheme stays 8: what a cached Snapshot MEANS is
#   untouched — the corpus it is computed over is what grew. RE-ANSWERED TWICE on the landing rebase: the
#   branch was written against 81 -> 82, and 87 (below) was taken by the markdown-saturation lane while
#   this PR was open — the kParserVer DECLARATION auto-merged clean at that same wrong 87 and only the
#   comment conflicted, which is why the number is re-derived from main rather than carried.
# 2026-09-10, MARKDOWN COUNTER SATURATION (test/vendorpatchcheck.sh arm I,
#   third_party/patches/markdown/002-counter-saturate): kParserVer 86 -> 87 and
#   kIngestParserVerMirror -> 87. A uint8_t counter in four vendored external scanners overflowed past 255 —
#   a hard abort under G1's -fno-sanitize-recover=all (rc=134), found on rails/guides/source/
#   getting_started.md, a pipe-table row padded to 301 columns; 64 tabs also suffice, since advance()
#   charges a tab at tab stop 4. Only ONE of the two remedies in that lane moves extraction. markdown's
#   indentation counters AND its fence `level` SATURATE, because both are read by ordering tests against a
#   FIXED threshold (`>= 4` indented chunk, `< 4` thematic break, `< list_item_indentation` max 17; `>= 3`
#   before a fence may open) and 255 answers each exactly as any larger true value would. Wrapping inverted
#   those predicates inside a narrow window: measured N=255 correct, N=256/257 WRONG at exit 0, N=300 correct
#   again by luck — at 256 an indented code block parsed as a heading and a fence never opened, leaking its
#   body out as live markdown, both minting phantom symbols. The rust/lua/csharp siblings take an explicit
#   CAST instead: those counters close a token by matching the opening count, saturation is not more correct
#   there, and measurement found no extraction difference at any width (255/256/257/300), so the cast half
#   contributes NOTHING to this bump. Measured both ways rather than assumed: map output is byte-identical
#   over 3 538 real files, and a constructed 256-column ATX line changes from n="BuriedHeading" emitted to
#   absent. Record shapes unchanged, kCacheVersion stays 18. No Snapshot-side function changed and
#   kQSnapCacheScheme stays 8: what a cached Snapshot MEANS is untouched.
#   RE-DERIVED OVER main's OWN RE-PIN, not carried over: this lane landed on top of the printf-family
#   -> std::print conversion, which had itself re-pinned this hash for a source-text move in
#   bodyHashesBySym. Both sides of that conflict were stale — main's value predates kParserVer 87 and
#   this lane's predates the conversion — so the correct hash exists only on the MERGED tree and was
#   regenerated there with UPDATE_GOLDEN=1. Taking either side would have pinned a hash no tree has.
# 2026-09-09, REBASED onto main c38d3eea (parser 85, text-docs tier): the entry below is RE-ANSWERED
#   against THAT tree rather than carried over — --quality-baseline written by main's own binary and by
#   this lane's, on the same corpus, is BYTE-IDENTICAL at 930,546 B. So the conversion is still the
#   refactor-only arm on the new base and kQSnapCacheScheme still stays 8.
# 2026-09-09, PRINTF-FAMILY -> std::print (lane/stdprint-conversion): RE-PIN ONLY, kQSnapCacheScheme STAYS 8.
#   One manifest function's SOURCE moved: bodyHashesBySym's hex fold went
#     std::snprintf( b, sizeof( b ), "%016llx", ... )  ->  rw::formatTo( b, sizeof( b ), "{:016x}", ... )
#   That string is concatenated into `joined` and fed to fnv1a64, so it IS the body hash a snapshot stores,
#   and a byte moving there would silently repartition clone groups and the dead set. It does not move:
#   %016llx and {:016x} were proven byte-identical over 0, 1, 255, 4886718345 and UINT64_MAX before the
#   conversion, and the END-TO-END check is what settles it — --quality-baseline written by the
#   pre-conversion binary and by this one, on the same corpus, is BYTE-IDENTICAL: 2,388 B on test/fixture
#   and 924,402 B on the real src/ tree. Nothing a Snapshot means has changed, so this is the
#   refactor-only arm of this gate's own instructions: re-pin, do not bump the scheme.
#   RE-PINNED AGAIN in the same lane (the whitespace pass): the converter had left a double space before
#   the closing paren, and collapsing it touched bodyHashesBySym's line a second time. Same answer, re-run
#   rather than assumed — the --quality-baseline blobs are byte-identical again (924,394 B on src/), so it
#   is still the refactor-only arm and the scheme still stays 8. Lesson for the next conversion: re-pin a
#   source-text tripwire ONCE, at the end of the lane, after formatting has settled.
#   (Note for the next reader: the manifest is TWELVE functions, not the six the family is often described
#   by — topLevelCalleeNameHashes, bodyHashesBySym, readRegisterMacrosConfig, registeredMacroNames,
#   startsWithRegisteredMacro and registeredMacroSymbolIds are in it too, and bodyHashesBySym is the one a
#   formatting change can reach.)
# 2026-09-09, PLAIN-TEXT PROSE TIER (test/textdocscheck.sh): kParserVer 84 -> 85 and
#   kIngestParserVerMirror -> 85. `.rst`/`.adoc`/`.org`/`.mdx` join kLangTable on Lang::Markdown and the
#   markdown BLOCK grammar, so the CRAWL ADMITS FILES IT PREVIOUSLY REFUSED. That is the one class of
#   extraction change a per-file stat gate cannot self-heal — a v84 blob's file list has no record for the
#   `.rst` it never saw, so the file is ABSENT rather than stale and only the header version can reject the
#   blob. Record shapes are unchanged (a markdown file's records already existed), so kCacheVersion stays
#   18. No Snapshot-side function changed and kQSnapCacheScheme stays 8: what a cached Snapshot MEANS is
#   untouched — the corpus it is computed over is what grew.
# 2026-09-07, ES DEFAULT IMPORTS (test/lib/jsdefaultimport.sh): kParserVer and its quality mirror
#   move 81 -> 82 for default import/export facts. Record layouts and Snapshot-side functions are
#   unchanged: kCacheVersion stays 16 and kQSnapCacheScheme stays 8.
# 2026-09-07, FOUR-LANGUAGE IMPORTS (test/bashsourcecheck.sh, test/luarequirecheck.sh,
#   test/rubyrequirecheck.sh, test/eliximportcheck.sh, test/deplangscheck.sh): kParserVer 80 -> 81 and
#   kIngestParserVerMirror -> 81. Bash `source`/`.`, Lua `require`, Ruby `require`/`require_relative`/
#   `load` and Elixir `alias`/`import`/`require`/`use` become Include records — four languages that
#   emitted NO Include record on ANY tree now emit one per directive, so a v80 blob on a tree holding any
#   of them carries an EMPTY include list where a real one exists and must be rejected. Include's RECORD
#   SHAPE is unchanged (same four fields), so kCacheVersion stays 16 — the 38/39 precedent, where the
#   extracted SET grew and only parserVer moved. No Snapshot-side function changed, kQSnapCacheScheme
#   stays 8. The same commit flips lintrules.h::dependencyCapable (since folded into depdialect.h::dependencyDialect, #490) for those four languages, which moves
#   dep_files=/ccd/acd/nccd and --arch's propagation_cost on any corpus holding them; that is disclosed in
#   the output itself as <health dep_langs=> rather than only here.
# 2026-09-09, RUBY RECEIVER DEDUPE + DEEP CHAIN (test/rubyrecvcheck.sh): kParserVer 85 -> 86 and
#   kIngestParserVerMirror -> 86. A receiver's lazy bit is now the AND over its occurrences (a method-body site
#   above a class-body site used to leave the directive lazy, and the structure lost the load-time edge), and
#   the constant-chain check is a loop (a 5000-segment chain overflowed a worker stack). Record shape and
#   kCacheVersion (18) unchanged — cached Ruby files re-parse; no serialize/deserialize/computeSnapshot change.
#   RE-BUMPED from 85 on landing: main had already spent 85 on the plain-text prose tier (test/textdocscheck.sh),
#   per the collision rule in ingest_cache.h's kParserVer note.
# 2026-09-08, RUBY CONSTANT RECEIVERS (test/rubyrecvcheck.sh): kParserVer 82 -> 83 and kIngestParserVerMirror
#   -> 83. A constant RECEIVER (`User.find`, `App::Mailer.deliver`) is a symbolic Include, one per (file,
#   innermost open, written name), lazy inside a closure; the Ruby walk descends every node. The record shape
#   and kCacheVersion (17) are unchanged — only the extraction identity moved, so cached Ruby files re-parse.
#   No serialize/deserialize/computeSnapshot function changed.
# 2026-09-07, RUBY SCOPE + SETTERS (PR #47 rebased onto the langs integration branch,
#   test/rubyscopecheck.sh, test/rubysettercheck.sh): kParserVer 79 -> 80 and kIngestParserVerMirror -> 80,
#   landing ON TOP of the Elixir (78) and ES-import (79) bumps above. Two Ruby extraction FACTS moved:
#   (a) every Ruby def now records its enclosing class/module as `scope` (rubyEnclosingScopeOf), so Ruby
#   rows gain id= and same-named methods in different classes stop folding into one overloads= row;
#   (b) queries/ruby/tags.scm accepts the (setter) node, so `def name=` is indexed, and a call captured as
#   the `left:` of an (assignment) is renamed `name=` so a WRITE stops edging the getter. The fork branch
#   carried 79 with the usual "skip the rich family" rationale refuted above; on the merged tree 79 was
#   already taken by the ES-import bump, so the next free number over the tip is 80 — the RE-BUMP rule in
#   ingest_cache.h's kParserVer note, applied for the third time this day. Record shapes unchanged, so
#   kCacheVersion stays 16; no Snapshot-side function changed, kQSnapCacheScheme stays 8.
# 2026-09-07, ELIXIR (test/elixircheck.sh): kParserVer 77 -> 78 and kIngestParserVerMirror -> 78 for the
#   new grammar (.ex/.exs), its definition/call capture filters and its metrics. The fork proposed 83,
#   reasoning that 78 must be skipped as "77's rich value"; it must not be. parserVerFor() derives the rich
#   family as kParserVer+1, but the two families live in SEPARATE cache FILES (main.cpp A4-P4 suffixes the
#   blob name with the class), so a lean-78 blob can never be served to a rich-77 reader. The project's own
#   history is the proof: 74 -> 75 -> 76 -> 77 are four consecutive +1 bumps, each logged below. Rebasing a
#   fork's parser version onto main means RE-BUMPING to the next free number over main's (the rule in
#   ingest_cache.h's kParserVer note), which is 78 — never keeping the fork's development value.
#   Extraction identity invalidates snapshots; no Snapshot-side semantics changed, scheme stays 8.
# 2026-09-07, ES NAMED IMPORTS (PR #45 + its review fixes, test/lib/jsimportalias.sh, test/lib/jsimportfacts.sh):
#   kParserVer 78 -> 79 and kCacheVersion 15 -> 16, landing ON TOP of the Elixir bump above. The change adds
#   three JS/TS ingest FACTS — a named ES import records local name + module + exported name
#   (LocalBindKind::JsImport, RawBind gains `importedName`, so the cache RECORD FORMAT moved and
#   kCacheVersion had to move with it), a direct exported declaration records JsExport, and a declaration
#   shadowing an import records JsShadow — and widens JsExport to the CLAUSE forms `export { f }` /
#   `export { f as g }` (JsExport's `importedName` carries the local name the exported spelling binds);
#   re-export and default clauses are deliberately still not recorded. The fork branch carried 79 -> 80 with
#   the same "skip the rich family" rationale refuted above; on the merged tree the next free number over
#   Elixir's 78 is 79, so that is what landed. quality.h's kIngestCacheVersionMirror / kIngestParserVerMirror
#   were bumped to 16 / 79 in the same diff (qextractionkeycheck), no Snapshot-side function changed,
#   kQSnapCacheScheme stays 8.
# 2026-09-03, PHASE 5 — the external-name veto + the receiver MRO walk (test/externalvetocheck.sh, test/mrowalkcheck.sh,
#   docs/EVALS.md "Phase 5"): kParserVer 76 -> 77 — three Python ingest FACTS moved: a `super()` call receiver
#   classifies the new RecvKind::SuperObj (appended) instead of None; every import statement records the NAMES it
#   binds as file-scope LocalBindKind::Import RawBinds (appended kind, ingest_relations.h::capturePythonImportBinds);
#   and a member access whose receiver is too rich to classify stamps FieldOfVar with an empty recvVar on CALL refs
#   (was None — read as a bare call by every bare-name guard). quality.h's kIngestParserVerMirror was bumped to 77
#   in the same diff (qextractionkeycheck), no Snapshot-side function changed, kQSnapCacheScheme stays 8.
# 2026-09-03, PHASE 4b — Rule 2c, the class-name receiver route (test/clsrecvcheck.sh, docs/EVALS.md "Phase 4b"):
#   kParserVer 75 -> 76 — a Python function DEFINITION's parameter NAMES are now recorded as EMPTY-SPAN VarDecl
#   bindings (ingest_binds.h::capturePythonParamShadowDecls), the shadow-veto evidence Rules 2b/2c share; every
#   Python file's binding FACTS change, so the ingest.cpp-side extraction-identity line moved. quality.h's
#   kIngestParserVerMirror was bumped to 76 in the same diff (qextractionkeycheck), no Snapshot-side function
#   changed, kQSnapCacheScheme stays 8.
# 2026-09-02, THE MEMBER-VARIABLE ROUND (card A3, test/fieldusescheck.sh): kParserVer 74 -> 75 — a new
#   SymKind::Field (C/C++ non-static field_declaration, Python self.x / annotated class attribute) plus the
#   value-use visitor's member-access capture change every C-family and Python file's def and ref FACTS. The
#   ingest.cpp-side extraction-identity line moved, quality.h's kIngestParserVerMirror was bumped to 75 in the
#   same diff (qextractionkeycheck), no Snapshot-side function changed, kQSnapCacheScheme stays 8.
# 2026-08-25, THE SCOPE-LESS QUALITY-KEY FOLD (test/qualitykeycheck.sh, scopeless-fold lane): the KEY
#   SPACE of every per-symbol map in a Snapshot moved. ccx/loc/nest/params/defs/mask/dead/api were keyed
#   by `fnv1a64( baselineCanonId(...) )`, which inherits resolve.h::canonicalId's bare-name degrade and
#   therefore folded every scope-less symbol across files into ONE identity (measured on this repo:
#   6,418 scope-less rows collapsing to 3,845 identities, and a ccx 1->18 regression reported as
#   nothing). They key on pathQualifiedKey now, via the new quality.h::qualityKey. This IS a
#   Snapshot-SEMANTICS change of the purest kind — a v6 blob's keys are computed from a different byte
#   string, so serving one to this binary makes every symbol read as absent from the baseline and the
#   whole tree report as new debt — so kQSnapCacheScheme DID move, 6 -> 7, in the same diff, and the
#   .ripwire_quality_baseline header moved v3 -> v4 with a READ-SIDE REFUSAL of anything older.
#   computeSnapshot's text changed (one line, the key derivation); errorMaskCountsBySym moved above
#   pathQualifiedKey's new position so it can call it. No extraction change: kParserVer and the
#   quality.h mirrors deliberately did NOT move.
# 2026-08-25, NESTED QUALIFIED CLASS/STRUCT EXTRACTION (test/nestedqualcheck.sh, candhead-ugrep lane,
#   N11/N12): kParserVer 72 -> 73 and the quality.h mirror with it, in the same diff. queries/cpp/
#   tags.scm gains a class_specifier/struct_specifier `name: (qualified_identifier)` pattern — the
#   class-level twin of the out-of-line METHOD pattern already there — so an out-of-line, qualified
#   nested class definition (`class Outer::Inner : Base { ... };`) now mints its own symbol instead of
#   being silently dropped at extraction. The extracted SET grows on any C++ tree using the Pimpl
#   idiom, so v72 blobs must be rejected. An EXTRACTION change, not a Snapshot-SEMANTICS change (none
#   of isDeadCandidate/isFixturePath/isTestScriptPath/serializeSnapshot/deserializeSnapshot/
#   computeSnapshot's logic moved), so kQSnapCacheScheme deliberately did NOT move.
# 2026-08-12, MARKDOWN SECTION TIER (test/mdsectioncheck.sh): kParserVer 62 -> 63 and the quality.h
#   mirror with it, in the same diff. .md/.markdown now parse with the vendored tree-sitter-markdown
#   block grammar: headings (ATX + setext) become sections with REAL SPANS (heading -> next same-or-
#   higher heading), parent-heading scopes, and link/mention edges; html-block phantom headings vanish
#   and .markdown joins the extension table. The extracted SET and every section's span/bodyByte
#   change on any md-bearing tree, so v62 blobs must be rejected. An EXTRACTION change, not a
#   Snapshot-SEMANTICS change, so kQSnapCacheScheme deliberately did NOT move.
# 2026-08-12, MODULE-CONSTANT ROUND (test/moduleconstcheck.sh): kParserVer 61 -> 62 and the quality.h
#   mirror with it, in the same diff. C/C++ const-qualified module constants (and class-static
#   constants via the new field_declaration capture) now index CASE-BLIND — the const/constexpr/
#   constinit keyword is the evidence, closing the gap where the repo's own `constexpr std::uint32_t
#   kParserVer` was invisible to `--for`/`--uses` (the 2026-08-12 census's 21.4% constant-shaped
#   lookup family). The extracted SET grows on any C/C++ tree, so v61 blobs must be rejected. An
#   EXTRACTION change, not a Snapshot-SEMANTICS change, so kQSnapCacheScheme deliberately did NOT move.
# 2026-08-11, W1-S2 CROSS-FILE CHURN FIX: kQSnapCacheScheme 5 -> 6 (and kQBodyCacheScheme 2 -> 3, the
#   sidecar body-record tag body -> bodyq). bodyHashBySym's KEYS changed meaning — pathQualifiedKey
#   (path\0scope\0name) replaces hash(canonicalId), whose bare-name degrade folded every scope-less
#   same-named symbol ACROSS FILES into one churn-join identity (a new rows() in one file flagged
#   short-horizon-churn against the rows() in an untouched file; gate: qualitysignalcheck.sh §1d).
#   A Snapshot-SEMANTICS change (what the serialized body map's keys MEAN), so the scheme moved; and
#   bodyHashesBySym joined the hashed manifest so the next keying change trips this gate by itself.
# 2026-08-11, W1-S2 dead-code top-level fix: `isDeadCandidate` gained the top-level-invocation exemption
#   (new manifest member `topLevelCalleeNameHashes` — a symbol invoked from a FILE-SCOPE call site, e.g. a
#   bash top-level statement, is alive; buildGraph drops those refs from the CSR so zero in-edges alone was
#   false evidence). A Snapshot-SEMANTICS change (the dead set narrows) → kQSnapCacheScheme 5 -> 6 in the
#   same diff. NOT an extraction change (the refs were always captured), so kParserVer/mirrors unmoved.
# 2026-08-10/11, LANGUAGE-PORT ROUND (three stranded branches hand-ported onto main): kParserVer
#   59 -> 60 and the quality.h mirror with it. ONE shared bump covers all of it, because the four
#   extraction changes land in the same wave and no released version ever keyed a cache on a subset:
#     - PYTHON shapes (54d4507): annotated class attributes, gated enum-family members, class lambda
#       attrs, one-guard-deep + tuple-unpack module bindings, and .pyi routing.
#     - SWIFT shapes (bb78f97): enum_entry/typealias_declaration/associatedtype_declaration/
#       protocol_property_declaration + the builtin-operator-token alternation.
#     - TYPESCRIPT #private: the method/field-arrow/call-ref coverage JS already had.
#     - CUDA memory-space module bindings (5ca4a7e, cudacheck 7b close-out): the uninitialized
#       qualified-declaration patterns + cudaMemorySpaceQualifierOf.
#   Shared finalSegment() also gains the leading-'<' carve-out (a Swift operator-function name is not
#   a generic type-argument list). All EXTRACTION changes (new definition SHAPES + a shared-path fix),
#   not a Snapshot-SEMANTICS change, so kQSnapCacheScheme deliberately did NOT move.
# 2026-08-08, L3 audit (locals= per-declarator counting): kParserVer 46 -> 47 and the quality.h mirror with
#   it, because cc_countLocalDeclarators (ingest.cpp) now sums every `declarator`-fielded child of a
#   countable `declaration` node instead of the fused DFS incrementing by one per statement — a
#   comma-separated local (`int a,b,c;`) moves from locals=1 to locals=3. A VALUE change on the existing
#   `locals` u32 field (no def-record FORMAT change), so a v46 blob's locals= is provably wrong and must
#   not be re-served. An EXTRACTION change, not a Snapshot-SEMANTICS change, so kQSnapCacheScheme
#   deliberately did NOT move.
# 2026-08-07, integration/quality-fleet, third renumbering: kParserVer 45/45 -> 46. The integration line
#   had taken 45 (entry below); ev(G) independently took 45 on feat/nest-profile (its entry below — it
#   skipped 44 to dodge this exact trap, but the integration line had already spent 45). The merged
#   extraction (ppalt + nestcal clause semantics + ev/evWhy + Swift guard decision counting) matches
#   neither, fresh number, mirror moved. kQSnapCacheScheme unmoved (extraction-side only).
# 2026-08-07, integration/quality-fleet again: kParserVer 43/44 -> 45. The integration line had taken 43
#   (ppalt renumbering, entry below); nestcal r1's own lineage had reached 44 (entry below). The merged
#   extraction (ppalt + nestcal else-clause semantics) matches neither, so the merge takes a fresh number,
#   same convention as nestcal's own same-day merge. Mirror moved with it; kQSnapCacheScheme unmoved.
# 2026-08-07, integration/quality-fleet renumbering: kParserVer 42/42 -> 43 and the quality.h mirror with
#   it. Two branches independently claimed 42 (nested-closure span attribution; ppalt disclosure); the
#   integration resolves the collision to max+1 = 43 so blobs written by EITHER 42-binary are rejected —
#   the two 42s describe different def-record formats, so re-serving either under one number would be
#   wrong. EXTRACTION-side renumbering only; kQSnapCacheScheme deliberately did NOT move.
# 2026-08-07, ppalt disclosure: kParserVer 41 -> 42 and the quality.h mirror with it, because RawDef/Symbol
#   gained a `ppAlt` u16 (preproc alternative branches counted in the fused cc_walk DFS) and the def cache
#   record a u32 between locals and params — a v41 blob's records misalign, so it must not be re-served.
#   This is an EXTRACTION change, not a Snapshot-SEMANTICS change: what a cached Snapshot MEANS (dead set,
#   clone-group identity, blob shape) is untouched, so kQSnapCacheScheme deliberately did NOT move — the
#   same split as the 2026-07-31 entry below.
# 2026-08-07, nestcal r1 (bench/nestcal/r1-2026-08-07): kParserVer 42 -> 43 (cc_walk's clause branch no
#   longer double-deepens else/elif bodies; nest/humps/deep/ccx in a v42 blob are provably wrong), then
#   43 -> 44 at the same-day MERGE with the parallel deep=-clamp fix, which had independently taken 43 —
#   two DIFFERENT 43-extractions existed, so neither's caches may be served and the merge takes a fresh
#   number. Mirror moved both times. EXTRACTION changes only: what a cached Snapshot MEANS is untouched,
#   so kQSnapCacheScheme deliberately did NOT move.
# 2026-08-07, essential complexity: kParserVer 43 -> 45 (44 was taken by the sibling nesting-quirk round;
#   see ingest.cpp's own note) and the quality.h mirror with it — RawDef/Symbol gained ev/evWhy (a def-record
#   FORMAT change) and Swift guard_statement joined isDecisionType (a Swift cx VALUE change). An EXTRACTION
#   change, not a Snapshot-SEMANTICS change, so kQSnapCacheScheme deliberately did NOT move.
# 2026-07-31, H4 W2b FIXUP: kParserVer 33 -> 34 and the
#   quality.h mirror with it, because a qualified call to a `>`-family OPERATOR now re-splits on the operator
#   tail — the per-ref qualifier changes, so a v33 blob's edges are provably wrong and must not be re-served.
#   This is an EXTRACTION change, not a Snapshot-SEMANTICS change: what a cached Snapshot MEANS (dead set,
#   clone-group identity, blob shape) is untouched, so kQSnapCacheScheme deliberately did NOT move.
fail=0
ok(){ printf '  PASS  %s\n' "$*" || { fail=1; printf '  FAIL  could not write the PASS line for: %s\n' "$*"; }; return 0; }
no(){ printf '  FAIL  %s\n' "$*"; fail=1; }

[ -f "$SRC" ] || { echo "no $SRC — run from the repo"; exit 2; }
[ -f "$ING" ] || { echo "no $ING — run from the repo"; exit 2; }

sha256(){
    if command -v sha256sum >/dev/null 2>&1; then sha256sum | awk '{print $1}'
    elif command -v shasum   >/dev/null 2>&1; then shasum -a 256 | awk '{print $1}'
    else echo "no sha256sum/shasum available" >&2; exit 2
    fi
}

# ── manifest: read straight out of the comment block above kQSnapCacheScheme (one place, no drift) ─────────
# lines shaped "//   <fnName>            (quality.h) — ..." between the "TRIPWIRE (...)" marker and the
# constant's own declaration.
MANIFEST="$( awk '
    /TRIPWIRE \(test\/qschemetripcheck\.sh\)/ { intrip=1; next }
    intrip && /^constexpr[ \t]+std::uint32_t[ \t]+kQSnapCacheScheme/ { exit }
    intrip && /^\/\/[ \t]+[A-Za-z_][A-Za-z0-9_]*[ \t]+\(quality\.h\)/ {
        line=$0
        sub( /^\/\/[ \t]+/, "", line )
        n=split( line, a, /[ \t]/ )
        print a[1]
    }
' "$SRC" )"

[ -n "$MANIFEST" ] && ok "manifest read from src/quality.h's tripwire comment ($( printf '%s\n' "$MANIFEST" | grep -c . ) functions)" \
    || { no "manifest extraction found ZERO functions — the comment shape near kQSnapCacheScheme moved; fix the awk pattern or the comment"; }

# ── extract one function's full Allman-style source ( signature line(s) .. matching closing brace ) ────────
# Depth-counting starts only once a line whose TRIMMED content is exactly "{" is seen (the true Allman body
# open) — this deliberately ignores any brace pairs on the signature line itself (e.g. a `= {}` default
# argument), which would otherwise terminate the extraction after one line.
# A candidate's SIGNATURE is read up to its first line that ends in ";" (comment stripped) or holds a "{",
# whichever comes first: ";" first means a forward declaration/prototype — dropped, and scanning continues for
# the real, brace-bodied definition. Until train 25 only the FIRST signature line was tested for ";", so a
# prototype whose parameter list wraps (computeSnapshot's own two-line fwd decl above computeHeadSnapshot) was
# taken as the definition: the capture ran into the next function's body and computeSnapshot itself was never
# hashed. Arm "two-line prototype" below is red on that extractor.
extract_fn(){
    local file="$1" fn="$2"
    awk -v fn="$fn" '
        BEGIN { capturing=0; pending=0; bodyStarted=0; depth=0; buf="" }
        !capturing && !pending && $0 ~ ( "^inline[ \t].*[^A-Za-z0-9_]" fn "\\(" ) { pending=1; buf="" }
        pending {
            probe=$0; sub( /\/\/.*/, "", probe ); gsub( /[ \t]+$/, "", probe )
            if( probe ~ /;$/ && probe !~ /\{/ ) { pending=0; buf=""; next }   # prototype (one line or wrapped) — keep scanning
            if( probe !~ /\{/ ) { buf=buf $0 "\n"; next }                     # signature continues on the next line
            pending=0; capturing=1; printf "%s", buf; buf=""
        }
        capturing {
            print
            if( !bodyStarted )
            {
                t=$0; gsub( /^[ \t]+|[ \t]+$/, "", t )
                if( t == "{" ) { bodyStarted=1; depth=1 }
            }
            else
            {
                line=$0; o=gsub( /\{/, "{", line )
                line=$0; c=gsub( /\}/, "}", line )
                depth+=o-c
                if( depth<=0 ) { capturing=0; exit }
            }
        }
    ' "$file"
}

# ── the extractor's own arms (train 25): a wrapped prototype is skipped, and every manifest capture is ONE function ──
XT="$( mktemp -d )"; trap 'rm -rf "$XT"' EXIT
cat > "$XT/proto.h" <<'CPP'
inline int tripFixture( int a,
                        int b );   // fwd — defined below
inline int otherFixture( int a )
{
    return a;   // OTHER-BODY
}
inline int tripFixture( int a,
                        int b )
{
    return a + b;   // TRIP-BODY
}
CPP
xbody="$( extract_fn "$XT/proto.h" tripFixture )"
if printf '%s\n' "$xbody" | grep -q 'TRIP-BODY' && ! printf '%s\n' "$xbody" | grep -q 'otherFixture\|OTHER-BODY'; then
    ok "two-line prototype: extract_fn skips a wrapped forward declaration and captures the real definition"
else
    no "two-line prototype: extract_fn captured [$( printf '%s' "$xbody" | tr '\n' '|' | cut -c1-200 )] — a wrapped prototype was taken as the definition"
fi
for fn in $MANIFEST; do
    nsig="$( extract_fn "$SRC" "$fn" | grep -c '^inline[ \t]' )"
    nbody="$( extract_fn "$SRC" "$fn" | grep -c '^[ \t]*{[ \t]*$' )"
    if [ "$nsig" != 1 ] || [ "$nbody" -lt 1 ]; then
        no "manifest capture of '$fn' is not one brace-bodied function (inline lines=$nsig, body-open lines=$nbody) — extract_fn took a prototype or ran into a neighbour"
        xbad=1
    fi
done
[ "${xbad:-0}" = 0 ] && ok "every manifest capture is exactly one brace-bodied function (no prototype, no neighbour)"
CONCAT=""
missing=0
for fn in $MANIFEST; do
    body="$( extract_fn "$SRC" "$fn" )"
    if [ -z "$body" ]; then
        no "manifest function '$fn' not found in src/quality.h (renamed/removed? update the manifest comment)"
        missing=1
        continue
    fi
    CONCAT="$CONCAT### $fn
$body
"
done
[ "$missing" -eq 0 ] && ok "every manifest function's source text extracted"

# ── r27 P0.2: the EXTRACTION-side manifest — ingest.cpp's two cache-identity DECLARATION LINES ─────────────
# Only the `constexpr ... = N;` line itself (comments and the long rationale blocks around them are excluded),
# so the hash moves when a VALUE moves and stays put when someone edits the prose. A trip here means: a cached
# Snapshot's meaning may have changed under you — mirror the new value into src/quality.h's
# kIngestCacheVersionMirror / kIngestParserVerMirror, then re-pin.
# (BSD sed has no BRE alternation — one pass per constant, in a fixed order so the hash is stable.)
extract_decl(){ sed -n "s/^\(constexpr[ \t][^=]*[ \t]$1[ \t]*=[ \t]*[0-9][0-9]*;\).*/\1/p" "$ING" | head -1; }
EXTRACT_DECLS="$( extract_decl kCacheVersion; extract_decl kParserVer )"
EXTRACT_N="$( printf '%s\n' "$EXTRACT_DECLS" | grep -c . )"
if [ "$EXTRACT_N" -eq 2 ]; then
    ok "ingest_cache.h extraction-identity declarations extracted (kCacheVersion + kParserVer)"
else
    no "expected 2 extraction-identity declarations in src/ingest_cache.h, found $EXTRACT_N — the constant shape moved; fix the sed pattern"
fi
CONCAT="$CONCAT### ingest.cpp extraction identity
$EXTRACT_DECLS
"

# ── H4 V1-L6: the CHURN-side identity — gitmine.h's merge-diff mode line ───────────────────────────────────
# The qchurn memo caches the OUTPUT of the git-log walks, and kMergeDiffArgs changes that stream's content
# for every merge commit — exactly the hole this gate exists to close, one file over (the H4 round shipped
# the -c change WITH a kQChurnCacheScheme bump; this arm makes forgetting that bump impossible next time).
# Declaration line only (value-sensitive, prose-insensitive), same policy as the ingest.cpp arm above.
GITM="$ROOT/src/gitmine.h"
MERGE_DECL="$( sed -n 's/^\(inline[ \t]constexpr[ \t][^=]*kMergeDiffArgs[ \t]*=[ \t]*"[^"]*";\).*/\1/p' "$GITM" | head -1 )"
if [ -n "$MERGE_DECL" ]; then
    ok "gitmine.h churn-identity declaration extracted (kMergeDiffArgs)"
else
    no "kMergeDiffArgs declaration not found in src/gitmine.h — the constant shape moved; fix the sed pattern"
fi
CONCAT="$CONCAT### gitmine.h churn identity
$MERGE_DECL
"

CURHASH="$( printf '%s' "$CONCAT" | sha256 )"

if [ ! -f "$PIN" ]; then
    if [ "${UPDATE_GOLDEN:-0}" = "1" ]; then
        printf '%s\n' "$CURHASH" > "$PIN"
        ok "pinned initial hash to test/qschemetrip.hash ($CURHASH)"
    else
        no "no pinned hash at test/qschemetrip.hash — create with UPDATE_GOLDEN=1 test/qschemetripcheck.sh"
    fi
else
    PINNED="$( tr -d ' \t\r\n' < "$PIN" )"
    if [ "$CURHASH" = "$PINNED" ]; then
        ok "manifest source hash matches the pinned hash (scheme=kQSnapCacheScheme unchanged meaning)"
    elif [ "${UPDATE_GOLDEN:-0}" = "1" ]; then
        printf '%s\n' "$CURHASH" > "$PIN"
        ok "re-pinned test/qschemetrip.hash to $CURHASH (UPDATE_GOLDEN=1)"
    else
        no "manifest source text changed — pinned=$PINNED current=$CURHASH"
        cat <<'EOF'
        Did the SEMANTICS of what a cached Snapshot represents change (what counts as dead, a clone group's
        identity, the on-disk blob shape)?
          -> bump kQSnapCacheScheme in src/quality.h, THEN re-pin: UPDATE_GOLDEN=1 test/qschemetripcheck.sh
        Did ingest_cache.h's kCacheVersion / kParserVer move (an EXTRACTION change — every cached canonId, metric,
        body hash, clone group and dead-set entry is a function of it)?
          -> mirror the new value into src/quality.h's kIngestCacheVersionMirror / kIngestParserVerMirror in
             the SAME diff (test/qextractionkeycheck.sh asserts the equality), THEN re-pin.
        Refactor-only (rename/reflow/comment edit, no behavior change)?
          -> just re-pin:            UPDATE_GOLDEN=1 test/qschemetripcheck.sh
EOF
    fi
fi

[ "$fail" = 0 ] && echo "ALL PASS" || echo "FAILURES ABOVE"
exit $fail
