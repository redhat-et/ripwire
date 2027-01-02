// deck5_ripwire_build.js — the ripwire public showcase deck.
// Every number is pinned by an instrument in the ripwire repo (docs/EVALS.md is the source of
// truth; §8's refused claims are absent by construction). Every --flag named exists in
// `ripwire --help` — enforced by test/deckcheck.sh, which scans THIS FILE as its `present` family;
// the slide count and the flag count are derived from this file and the binary by
// test/deckclaimcheck.sh. Design: dark, two-tone on the name's own halves — cyan = ripgrep/speed,
// amber = tripwire/honesty.
// Speaker notes: every slide added for 0.6.0 carries its sources in its notes — the PR body, commit,
// doc or web page each figure was read from, quoted. A claim about a change that has not merged yet
// says "pending merge: #N" in those notes and lives in a commit of its own, so it can be kept or dropped
// when that PR lands; once it lands the note says "merged: #N (<merge commit>)" instead, and the figure
// is re-checked against the merged tree. As of main cd04d477e (the 2026-11-13 refresh: 27 grammars; answers and memory
// release by release; 0.6.9 and 0.6.10; main since 0.6.10; quality delta; the community; the 0.7.0 axes, with no number;
// the three August "what was added" slides, the sprint slide and the panel-calibration slide dropped) the only note that may
// be pending is the consumer slide's (#641), which lives in a commit of its own. The 2026-09-30 refresh was main a5229aca.
// The 2026-12-22 refresh (main b9ee05807, tag v0.7.3) adds 0.7.3's ranking and at-a-glance slides, 0.7.1 and 0.7.2 at a glance and
// the 0.7.0 comparison table (which replaces the "coming in 0.7.0" slide); it drops "since 0.6.10, on main" (released in 0.7.0) and
// "0.6.2 to 0.6.5" (oldest window; its contributors move to the community slide). Round 2 of that refresh presents the tool as of 0.7.3:
// a speed and memory slide (0.7.1), three quality-delta slides read from the source, a release timeline, and dated titles
// on older measurements; release-history and superseded slides move to an "Earlier results" appendix. The 2026-12-31 addition puts
// three complexity slides after the quality panel (cx / ccx / tangle side by side, long vs tangled, the case only tangle sees): 48 slides in all.
// Machine-specific memory figures are PERCENT changes only: absolute megabytes are published only from the 0.7.0 run. A double-braced MEASURE placeholder is a figure that moves with the tree and
// is re-measured on the merged binary before the deck is rendered; the deck is never rendered with one left in it.
const pptxgen = require("pptxgenjs");

const p = new pptxgen();
p.layout = "LAYOUT_WIDE"; // 13.33 x 7.5

// palette
const BG    = "0D1117";
const CARD  = "161D28";
const CARD2 = "1B2432";
const TEXT  = "E6EDF3";
const MUTED = "8B95A5";
const CYAN  = "56D6E8";
const AMBER = "F2B84B";
const GREEN = "4AC26B";
const RED   = "E5534B";
const MONO  = "Courier New";
const SANS  = "Arial";

const W = 13.33, H = 7.5, MX = 0.62;

function bg(s){ s.background = { color: BG }; }
function kicker(s, txt, color){ s.addText(txt, { x: MX, y: 0.42, w: 9, h: 0.32, fontFace: MONO, fontSize: 13, color, margin: 0 }); }
function title(s, txt, opts={}){ s.addText(txt, { x: MX, y: 0.72, w: W-2*MX, h: 0.9, fontFace: SANS, fontSize: opts.size||34, bold: true, color: TEXT, margin: 0 }); }
function foot(s, txt){ s.addText(txt, { x: MX, y: 7.02, w: W-2*MX, h: 0.3, fontFace: MONO, fontSize: 10.5, color: MUTED, margin: 0 }); }
function chip(s, txt, x, y, w, color, opts={}){
  s.addShape("roundRect", { x, y, w, h: opts.h||0.42, fill: { color: opts.fill||CARD2 }, rectRadius: 0.06, line: { color: opts.line||"2A3547", width: 0.75 } });
  s.addText(txt, { x: x+0.06, y, w: w-0.12, h: opts.h||0.42, fontFace: MONO, fontSize: opts.size||12.5, color: color||CYAN, valign: "middle", margin: 0.04 });
}
function card(s, x, y, w, h, fill){ s.addShape("roundRect", { x, y, w, h, fill: { color: fill||CARD }, rectRadius: 0.09, line: { color: "232D3D", width: 0.75 } }); }
function stat(s, big, label, x, y, w, color, opts={}){
  s.addText(big,   { x, y,        w, h: opts.bh||0.95, fontFace: SANS, fontSize: opts.bsize||44, bold: true, color, align: "center", margin: 0 });
  s.addText(label, { x, y: y+(opts.bh||0.95)-0.06, w, h: 0.75, fontFace: SANS, fontSize: opts.lsize||12.5, color: opts.lcolor||MUTED, align: "center", margin: 0 });
}
// a compact N-column row band: used by the table-shaped slides (r4, the ten moments, the ledger).
// opts.w NARROWS the band. It defaults to the full text column, which is what every full-width table
// wants — but a slide with cards beside its table needs the band to stop short of them, or the last
// column renders underneath the card and is clipped. That is one parameter, not a second copy of
// this function.
function row(s, y, h, cols, opts={}){
  const w = opts.w || (W - 2*MX);
  card(s, MX, y, w, h, opts.fill);
  let x = MX + 0.18;
  for (const c of cols){
    s.addText(c.t, { x, y: y+0.03, w: c.w, h: h-0.06, fontFace: c.mono ? MONO : SANS, fontSize: c.size||11.5,
                     bold: !!c.bold, italic: !!c.italic, color: c.color||TEXT, valign: "middle", align: c.align||"left", margin: 0 });
    x += c.w + (c.gap === undefined ? 0.12 : c.gap);
  }
}
// Speaker notes, one line per sourced fact. The notes are where a figure's quote and origin live.
function notes(s, lines){ s.addNotes(lines.join("\n")); }
// A card of [big, label, color] rows under a mono heading: the 0.6.0 overview's four quadrants. Row height
// is shared out of the card, so a quadrant with two rows and one with three keep the same outer frame.
function listCard(s, x, y, w, h, head, headColor, items, opts={}){
  card(s, x, y, w, h, opts.fill);
  s.addText(head, { x: x+0.2, y: y+0.12, w: w-0.4, h: 0.36, fontFace: MONO, fontSize: 14, bold: true, color: headColor, margin: 0 });
  const bigW = opts.bigW || 1.85, top = y + 0.56, rowH = (h - 0.56 - 0.1) / items.length;
  items.forEach(([big, label, c], i) => {
    const ry = top + i * rowH;
    s.addText(big,   { x: x+0.2, y: ry, w: bigW, h: rowH, fontFace: MONO, fontSize: opts.bigSize || 13, bold: true, color: c || TEXT, valign: "middle", margin: 0 });
    s.addText(label, { x: x+0.3+bigW, y: ry, w: w-0.5-bigW, h: rowH, fontFace: SANS, fontSize: opts.lsize || 9.5, color: MUTED, valign: "middle", margin: 0 });
  });
}
// Three story cards in a row: what went confidently wrong, the number, and what catches it now. Each story is
// { tag, headline, what, stat, statLabel, now, gate }. Sized for about 320 characters of `what` and 250 of
// `now` at this width; the honesty slides pass exactly three. The CALLER adds the slide: test/deckclaimcheck.sh
// derives the slide count from the literal addSlide calls in this file, so a helper that added its own slide
// would be counted once however many times it ran.
function storyCards(s, { kick, head, stories, footText }){
  kicker(s, kick, AMBER);
  title(s, head, { size: 32 });
  const GAP = 0.14, cw = (W - 2*MX - 2*GAP) / 3, y = 1.72, h = 5.14;
  stories.forEach((st, i) => {
    const x = MX + i * (cw + GAP), tw = cw - 0.4;
    card(s, x, y, cw, h);
    s.addText(st.tag,       { x: x+0.2, y: y+0.14, w: tw, h: 0.26, fontFace: MONO, fontSize: 10, color: AMBER, margin: 0 });
    s.addText(st.headline,  { x: x+0.2, y: y+0.42, w: tw, h: 0.62, fontFace: SANS, fontSize: 16, bold: true, color: TEXT, valign: "top", margin: 0 });
    s.addText(st.what,      { x: x+0.2, y: y+1.06, w: tw, h: 1.42, fontFace: SANS, fontSize: 10, color: MUTED, valign: "top", margin: 0 });
    s.addText(st.stat,      { x: x+0.2, y: y+2.52, w: tw, h: 0.46, fontFace: MONO, fontSize: 20, bold: true, color: st.statColor || GREEN, valign: "middle", margin: 0 });
    s.addText(st.statLabel, { x: x+0.2, y: y+2.98, w: tw, h: 0.44, fontFace: SANS, fontSize: 9, color: MUTED, valign: "top", margin: 0 });
    s.addText("what catches it now", { x: x+0.2, y: y+3.48, w: tw, h: 0.22, fontFace: MONO, fontSize: 9, color: CYAN, margin: 0 });
    s.addText(st.now,       { x: x+0.2, y: y+3.72, w: tw, h: 1.06, fontFace: SANS, fontSize: 10, color: TEXT, valign: "top", margin: 0 });
    s.addText(st.gate,      { x: x+0.2, y: y+4.8,  w: tw, h: 0.26, fontFace: MONO, fontSize: 8.5, color: MUTED, valign: "middle", margin: 0 });
  });
  if (footText){ foot(s, footText); }
  return s;
}
/* ── S1 · title ─────────────────────────────────────────────────────────── */
{
  // The cover echoes the README hero (docs/assets/banner.svg): a terminal card, the two-tone name, and the
  // wave (present/assets/paddle-out.png: docs/assets/paddle-out.svg rendered at 4x on the card colour with Arial,
  // so it blends into the card in every viewer — a PNG because pptxgenjs writes an SVG's bytes into the PNG
  // fallback slot, which older viewers cannot draw). Below
  // it the two halves, weighted on purpose: speed is the hook, honesty is the half that earns the trust.
  const s = p.addSlide(); bg(s);
  const cw = W - 2*MX;
  s.addShape("roundRect", { x: MX, y: 0.55, w: cw, h: 3.75, fill: { color: CARD }, rectRadius: 0.12, line: { color: "232D3D", width: 0.75 } });
  for (const dx of [0.28, 0.52, 0.76]){
    s.addShape("ellipse", { x: MX+dx, y: 0.74, w: 0.14, h: 0.14, fill: { color: "2A3547" }, line: { color: "2A3547", width: 0 } });
  }
  // Left column: the name, the one-line claim, and the wave under it. Right column: what it is, in one sentence.
  s.addText([{ text: "rip", options: { color: CYAN } }, { text: "wire", options: { color: AMBER } }],
    { x: MX+0.4, y: 0.95, w: 6.0, h: 1.3, fontFace: MONO, fontSize: 72, bold: true, margin: 0 });
  s.addText("The ripgrep of AI context.", { x: MX+0.42, y: 2.25, w: 6.0, h: 0.55, fontFace: SANS, fontSize: 26, bold: true, color: TEXT, margin: 0 });
  // altText is not decoration here: pptxgenjs writes the image's own path into <p:cNvPr descr="…">, and this file
  // builds that path from __dirname, so the default ships whatever directory the deck was generated in inside the
  // pptx — a home path that test/ripwirepubliccheck.sh arm 2b reads out of ppt/slides/*.xml and fails on.
  s.addImage({ path: require("path").join(__dirname, "assets", "paddle-out.png"), altText: "paddle-out wave",
               x: MX+0.36, y: 2.98, w: 4.6, h: 0.94 });
  s.addText("A zero-runtime-dependency C++23 CLI that maps any codebase into a ranked, deterministic call graph for coding agents — and puts a tripwire on every claim it emits.",
    { x: MX+6.7, y: 1.2, w: 5.0, h: 2.6, fontFace: SANS, fontSize: 18, color: MUTED, valign: "middle", margin: 0 });

  const ripW = 4.3, gapH = 0.3, wireX = MX + ripW + gapH, wireW = cw - ripW - gapH;
  card(s, MX, 4.6, ripW, 1.95);
  s.addText([{ text: "rip", options: { color: CYAN, bold: true } }, { text: " — the speed half", options: { color: TEXT, bold: true } }],
    { x: MX+0.25, y: 4.8, w: ripW-0.5, h: 0.4, fontFace: SANS, fontSize: 15, margin: 0 });
  s.addText("Structural answers in tens of milliseconds, from a call graph it built itself.",
    { x: MX+0.25, y: 5.3, w: ripW-0.5, h: 0.95, fontFace: SANS, fontSize: 12.5, color: MUTED, valign: "top", margin: 0 });
  s.addShape("roundRect", { x: wireX, y: 4.6, w: wireW, h: 1.95, fill: { color: "1F1B13" }, rectRadius: 0.09, line: { color: AMBER, width: 1.5 } });
  s.addText([{ text: "wire", options: { color: AMBER, bold: true } }, { text: " — the other half: honesty", options: { color: TEXT, bold: true } }],
    { x: wireX+0.3, y: 4.76, w: wireW-0.6, h: 0.5, fontFace: SANS, fontSize: 20, margin: 0 });
  s.addText("Unprovable totals ship labelled as floors. A zero means none found — never none exists.",
    { x: wireX+0.3, y: 5.3, w: wireW-0.6, h: 0.62, fontFace: SANS, fontSize: 15, color: TEXT, valign: "top", margin: 0 });
  s.addText("Every truncation is disclosed, and every guess says how many it chose from.",
    { x: wireX+0.3, y: 5.98, w: wireW-0.6, h: 0.42, fontFace: SANS, fontSize: 12.5, color: MUTED, valign: "top", margin: 0 });
  foot(s, "Apache-2.0  ·  single binary  ·  hermetic build (proven with the network off)  ·  29 vendored tree-sitter grammars");
  notes(s, [
    "SOURCES (cover)",
    "- \"29 vendored tree-sitter grammars\" (refreshed 2026-12-22, main b9ee05807): `ripwire --doctor` grammars row on the 0.7.3 binary, loaded=\"29\" expected=\"29\"; README.md Languages, \"29 vendored grammars\". Smali joined in CHANGELOG.md [0.7.2] (#596), Zig in [0.7.3] (#1058, @csy20). SystemVerilog/Verilog is an opt-in grammar (-DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON) and is not in the 29.",
    "- \"27 vendored tree-sitter grammars\" (refreshed 2026-11-13, main cd04d477e): CHANGELOG.md [0.6.8] \"Added — Clojure\" (#349, thanks @tag-und-nacht) made 26; changelog.d/proto-index.md (on main, unreleased) vendors coder3101/tree-sitter-proto v0.6.0 for Protocol Buffers, the 27th. third_party/deps/ holds 26 grammar projects (clojure/ and proto/ among them), tree-sitter-typescript supplying two. README.md on main still says 26: it predates proto. The lines below are the history of the count.",
    "- \"25 vendored tree-sitter grammars\" — CHANGELOG.md [0.6.2], \"### Added — GDScript (`.gd`), the 25th vendored grammar (parser version 108)\", PR #233 (\"Thanks to @sclyde.\"). README.md on main a5229aca: \"25 vendored grammars\"; third_party/deps/ holds 24 grammar projects, tree-sitter-typescript supplying two (typescript and tsx). Astro (#320) adds no grammar: it rides the TypeScript one.",
    "- Before GDScript: 24 — merged: #126 (merge commit 1ad9184a, 2026-09-11), which vendors the Kotlin grammar (PR #126 body: \"vendored fwcd/tree-sitter-kotlin grammar\"). Before #126 the count was 23. On main 40a1895b: README.md, \"24 vendored grammars\", and third_party/deps/ holds a kotlin/ directory.",
    "- The 23 it builds on: commit 680a0a3d,\"It is 23: 22 upstream projects under third_party/deps/, with tree-sitter-typescript supplying both typescript and tsx\"; PR #106's title, \"Dart: a 23rd grammar …\"; README.md, \"23 vendored grammars\".",
    "- The wave under \"The ripgrep of AI context.\": present/assets/paddle-out.png, rendered from docs/assets/paddle-out.svg (commit 680a0a3d; PR #133 moved the wave from the README hero to this deck).",
  ]);
}

/* ── S2 · the problem ───────────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// the problem", CYAN);
  title(s, "Your agent reads the whole library to answer one question", { size: 30 });
  s.addText([
    { text: "Blind grep, then whole-file reads. Most of what enters the context window is never used — it is paid for anyway, on every step of every task.\n\n", options: {} },
    { text: "And bigger context is not better context: irrelevant text actively degrades the answer. The job is selection — a small, ranked, structural map beats a pile of open files.", options: {} },
  ], { x: MX, y: 1.95, w: 6.1, h: 3.2, fontFace: SANS, fontSize: 16.5, color: TEXT, margin: 0 });

  card(s, 7.25, 1.95, 5.35, 2.15);
  stat(s, "126 of 213", "held-out questions answered completely in one call; the best of five other tools, 68 (the 0.7.0 table)", 7.35, 2.2, 5.15, CYAN, { bsize: 40 });
  card(s, 7.25, 4.3, 5.35, 2.15);
  stat(s, "1–2 KB", "the answer to a one-symbol question since 0.7.1; lookup page 1 −50.8 % bytes, every graded item kept", 7.35, 4.55, 5.15, GREEN, {});
  s.addText("Caveats travel with the numbers: the 0.7.0 table is held out but its harness lives outside the repo, so it is reported, not yet reproducible from a checkout; the byte figure is 0.7.1's, on its 130-question dev set.",
    { x: MX, y: 5.5, w: 6.1, h: 1.2, fontFace: SANS, fontSize: 11.5, color: MUTED, margin: 0 });
  foot(s, "README \"How ripwire compares\" · docs/EVALS.md §2b · CHANGELOG.md [0.7.1] — every figure on this deck names its instrument");
  notes(s, [
    "SOURCES (the problem) — refreshed 2026-12-22.",
    "- 126 of 213: README \"How ripwire compares\" (ripwire 0.7.0; complete 126 / 68 / 66 / 55 / 34 / 53 of 213 held-out questions); docs/EVALS.md §2b provenance: \"reported, not yet reproducible from this checkout\".",
    "- 1-2 KB and -50.8 %: CHANGELOG.md [0.7.1], \"A question that names one symbol gets a named-location answer of about 1-2 KB\"; \"page-1 bytes -50.8 % on the dev-130 set, every graded item kept\".",
    "- Until this refresh the cards read 0.108 s (round 4, 2026-08-06) and -39.4 % (LocBench cost ledger, August 2026); both remain on their own dated slides.",
  ]);
}

/* ── S3 · what it is ────────────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// one binary, the whole pipeline", CYAN);
  notes(s, [
    "SOURCES (grammar count and language row)",
    "- 2026-12-22 refresh: 29 grammars — `ripwire --doctor` on the 0.7.3 binary (grammars loaded=29 expected=29); Smali, CHANGELOG.md [0.7.2] \"Smali (.smali) is indexed (#596)\"; Zig, [0.7.3] \"Zig (.zig) is indexed in the default build\" (#1058); SystemVerilog, [0.7.3] \"SystemVerilog/Verilog is an opt-in grammar (-DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON …); the default binaries do not include it\". 215 long flags: `ripwire --help=all` on the 0.7.3 binary, re-derived by test/deckclaimcheck.sh.",
    "- 2026-11-13 refresh: 27 grammars — Clojure (CHANGELOG.md [0.6.8], #349, thanks @tag-und-nacht) and Protocol Buffers (changelog.d/proto-index.md on main cd04d477e: messages, enums, services and rpcs are definitions; a schema has no call edges). reST and Sphinx documents: CHANGELOG.md [0.6.10] \"Added — reST and Sphinx documents become real units (#409, thanks @muayyad-alsadi)\" — sections, like markdown headings; no new grammar. The language row wraps to three lines at 12 pt; check it is not clipped in the render.",
    "- \"25 vendored grammars\", GDScript and Astro in the language row — CHANGELOG.md [0.6.2] \"### Added — GDScript (`.gd`), the 25th vendored grammar (parser version 108)\" (#233, @sclyde); CHANGELOG.md [0.6.4] \"### Added — Astro (`.astro`) frontmatter is indexed on the TypeScript grammar (#320, #67)\". The language row wraps to three lines at 12 pt; check it is not clipped in the render.",
    "- Before GDScript: \"24 vendored grammars\" and Kotlin in the language row — merged: #126 (merge commit 1ad9184a, 2026-09-11); PR body, \"Adds Kotlin (.kt) language support: vendored fwcd/tree-sitter-kotlin grammar\". Before #126: 23 (commit 680a0a3d) and no Kotlin. README.md on main 40a1895b says \"24 vendored grammars\".",
  ]);
  title(s, "Crawl → parse → resolve → rank → emit. Deterministic, end to end.", { size: 28 });
  const stages = [
    ["crawl",   "the tree, no VCS needed"],
    ["parse",   "tree-sitter, 29 vendored grammars"],   // Clojure: CHANGELOG [0.6.8] (#349); Protocol Buffers: changelog.d/proto-index.md
    ["resolve", "references → call graph"],
    ["rank",    "Personalized PageRank"],
    ["emit",    "minified XML, one line"],
  ];
  const bw = 2.25, gap = 0.22; let x = MX;
  for (const [name, sub] of stages){
    card(s, x, 2.2, bw, 1.5, CARD2);
    s.addText(name, { x: x+0.12, y: 2.38, w: bw-0.24, h: 0.45, fontFace: MONO, fontSize: 17, bold: true, color: CYAN, margin: 0 });
    s.addText(sub,  { x: x+0.12, y: 2.86, w: bw-0.24, h: 0.75, fontFace: SANS, fontSize: 11.5, color: MUTED, margin: 0 });
    if (name !== "emit") s.addText("→", { x: x+bw-0.04, y: 2.62, w: 0.32, h: 0.5, fontFace: SANS, fontSize: 20, color: MUTED, margin: 0 });
    x += bw + gap;
  }
  const props = [
    ["byte-identical", "two runs, same bytes — a gate on every push, not a tendency; warm equals cold"],
    ["zero runtime deps", "CMake + a C++23 compiler; builds with the network off — vendored everything"],
    ["the languages", "Rust · C++ · ObjC/C++ · C · Metal · CUDA · Python · Go · Swift · TypeScript · JavaScript · Java · Kotlin · Ruby · PHP · Lua · Elixir · Dart · GDScript · Clojure · Smali · Zig · Bash · C# · Protocol Buffers · JSON · TOML · YAML · Markdown — 29 vendored grammars (SystemVerilog opt-in), Astro on the TypeScript one; markdown and reST headings are symbols"],   // GDScript: CHANGELOG [0.6.2] (#233); Astro: [0.6.4] (#320); Clojure: [0.6.8] (#349); reST: [0.6.10] (#409); proto: changelog.d/proto-index.md
    ["agent-native", "an MCP server and 215 long flags behind one `--help` that is always the authority"],
  ];
  // Row height carries the LONGEST body (the language line, which wraps to three at this width),
  // not the shortest — a fixed 0.68 clipped its last line off the bottom of the card.
  let y = 3.98;
  for (const [h2, b] of props){
    card(s, MX, y, 12.09, 0.78);
    s.addText(h2, { x: MX+0.2, y: y+0.05, w: 2.9, h: 0.68, fontFace: MONO, fontSize: 13.5, bold: true, color: AMBER, valign: "middle", margin: 0 });
    s.addText(b,  { x: MX+3.2, y: y+0.05, w: 8.7, h: 0.68, fontFace: SANS, fontSize: h2 === "the languages" ? 11 : 12, color: TEXT, valign: "middle", margin: 0 });
    y += 0.86;
  }
}

/* ── S4 · seven families ────────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// every feature, one screen", CYAN);
  title(s, "Seven families of questions it answers");
  const fams = [
    ["understand cold",  "What is this repo, and what matters in it?",          "--for  --given  --tree  --lego  --exemplar  --recall  --pack-task  --token-budget"],
    ["navigate",         "Who calls this? Safe to change or delete? Which tests?", "--callers  --callees  --uses  --defs  --impact  --path  --connect  --affected  --situ  --test-gate  --from-trace  --pattern  --safe-delete"],
    ["detail ladder",    "Show me more — but only where it pays.",              "--detail  --pack-signatures  --outline  --expand  --compress"],
    ["quality & risk",   "Where is the risk, and did I just add some?",         "--quality-panel  --quality-delta  --dmm  --biggest-first  --ensemble  --context-ratio  --nonlocal-state  --field-affinity  --hotspots  --lint  --clones"],
    ["self-diagnosis",   "Is my setup actually working?",                       "--doctor  --skipped"],
    ["security",         "Is this agent skill file safe to install?",           "--scan-skill  --scan-skills"],
    ["knobs & modes",    "Shape, format, cache, budget.",                       "--json  --format  --mcp  --lsp  --max-memory"],   // --lsp: CHANGELOG [0.6.2] "`--lsp` — a read-only navigation LSP server over stdio (Phase 1)"; --max-memory: CHANGELOG [Unreleased] "### Added — a memory guard on every root" (#350, merged #363)
  ];
  let y = 1.85;
  for (const [fam, q, flags] of fams){
    card(s, MX, y, 12.09, 0.66, CARD);
    s.addText(fam,   { x: MX+0.18, y: y+0.04, w: 2.35, h: 0.58, fontFace: SANS, fontSize: 12.5, bold: true, color: TEXT, valign: "middle", margin: 0 });
    s.addText(q,     { x: MX+2.65, y: y+0.04, w: 3.55, h: 0.58, fontFace: SANS, fontSize: 11,  italic: true, color: MUTED, valign: "middle", margin: 0 });
    s.addText(flags, { x: MX+6.3,  y: y+0.04, w: 5.65, h: 0.58, fontFace: MONO, fontSize: 9, color: CYAN, valign: "middle", margin: 0 });
    y += 0.74;
  }
  foot(s, "--help is generated from the binary's own flag table — 215 long flags; docs/COMMANDS.md carries an entry for every one of them, 191 with a recorded invocation and its output");   // docs/COMMANDS.md on this branch: 191 "Try it" samples (190 blocks + the preamble line)
}

/* ── S5 · the moments ───────────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// reach for it at the moment, not the manual", CYAN);
  title(s, "The reflexes: which verb fires when");
  const moments = [
    ["Landing cold on a task",        "--for=\"<task>\"  ·  --pack-task  ·  --given", "ranked, budgeted context in one call; --given once a site is confirmed"],
    ["Stack trace in hand",           "--from-trace",                     "frames mapped to symbols, innermost body included"],
    ["“Is it safe to change X?”", "--impact  ·  --uses",         "the whole blast radius, not just 1-hop callers"],
    ["Just edited a symbol",          "--edit-check",                     "did the contract change, who breaks — ~ms, warm"],
    ["About to write a helper",       "--exemplar  ·  --grep",            "imitate the house pattern; catch the duplicate early"],
    ["Landing several branches",      "--merge-scout",                    "pairwise conflict sites + a landing order"],
    ["Before you call it done",       "--quality-delta  ·  --test-gate",  "only what you made worse; exactly which tests to run"],
    ["Handing the area on",           "--handoff  ·  --note-add",         "the verified-vs-heuristic packet the next agent needs"],
  ];
  const cw = 5.95, ch = 1.08; let i = 0;
  for (const [when, flags, what] of moments){
    const x = MX + (i % 2) * (cw + 0.19), y = 1.9 + Math.floor(i / 2) * (ch + 0.16);
    card(s, x, y, cw, ch);
    s.addText(when,  { x: x+0.18, y: y+0.08, w: cw-0.36, h: 0.34, fontFace: SANS, fontSize: 13, bold: true, color: TEXT, margin: 0 });
    s.addText(flags, { x: x+0.18, y: y+0.42, w: cw-0.36, h: 0.3,  fontFace: MONO, fontSize: 11.5, color: CYAN, margin: 0 });
    s.addText(what,  { x: x+0.18, y: y+0.72, w: cw-0.36, h: 0.32, fontFace: SANS, fontSize: 10.5, color: MUTED, margin: 0 });
    i++;
  }
  foot(s, "and --pr-context when you are reviewing someone else's diff — per-file blast radius, tests-to-run, hotspot flags");
}

/* ── S5r4 · the 0.7.0 comparison table ─────────────────────────────────── */
{
  // README.md "How ripwire compares" and docs/EVALS.md §2b-§2c. Replaces the 2026-11-13 "0.7.0: four axes" slide, which promised
  // this table with no number. The provenance caveat is EVALS §2b's own: the harness is not in this repository yet.
  const s = p.addSlide(); bg(s);
  kicker(s, "// 0.7.0: six tools, one machine, 213 held-out tasks — reported", AMBER);
  title(s, "How it compares: the 0.7.0 table", { size: 32 });
  const CWs = [3.3, 1.18, 1.18, 1.18, 1.18, 1.18, 1.18];
  const head = ["", "ripwire", "codegraph 1.6.2", "cbm 0.12.1", "graphify 0.9.108", "graft 0.29.0", "crg 2.4.0"];
  row(s, 1.66, 0.4, head.map((t, i) => ({ t, w: CWs[i], color: i === 1 ? CYAN : MUTED, size: 9, bold: true, align: i ? "right" : "left", gap: 0.1 })), { fill: BG });
  const rows = [
    ["Complete, of 213 tasks",               "126", "68", "66", "55", "34", "53"],
    ["Missed: none found, or the call failed", "4", "47", "30", "35", "42", "46"],
    ["Complete, of the 135 multi-file tasks", "57", "16", "14", "12", "4", "5"],
    ["Cold index, vscode",                    "4.7 s", "173.9 s", "61.1 s", "257.5 s", "54.6 s", "184.5 s"],
    ["Cold index, llvm-project (1 h limit)",  "21 s", "509 s", "291 s", "stopped", "failed", "stopped"],
    ["Peak memory, indexing vscode",          "1.2 GB", "12.0 GB", "4.5 GB", "4.0 GB", "5.5 GB", "3.2 GB"],
  ];
  let y = 2.1;
  for (const r of rows){
    row(s, y, 0.44, r.map((t, i) => ({ t, w: CWs[i], color: i === 0 ? TEXT : (i === 1 ? CYAN : TEXT), bold: i === 1, mono: i > 0, size: i === 0 ? 10.5 : 11, align: i ? "right" : "left", gap: 0.1 })));
    y += 0.5;
  }
  const HW = (W - 2*MX - 0.14) / 2, X2 = MX + HW + 0.14;
  card(s, MX, 5.2, HW, 1.7, CARD2);
  s.addText([
    { text: "What a task is\n", options: { color: CYAN, bold: true, fontSize: 12 } },
    { text: "A real commit from one of 37 open-source repositories in 11 languages, none used to build or tune any tool here. The question is its message, the tool answers from the code before it, and the right answer is every file it edited and every function it changed. One call per task, each tool's documented free-text entry, one grader frozen before any tool ran.", options: { color: MUTED, fontSize: 10.5 } },
  ], { x: MX+0.2, y: 5.28, w: HW-0.4, h: 1.56, fontFace: SANS, valign: "top", margin: 0 });
  s.addShape("roundRect", { x: X2, y: 5.2, w: HW, h: 1.7, fill: { color: "1F1B13" }, rectRadius: 0.09, line: { color: AMBER, width: 1.25 } });
  s.addText([
    { text: "Read it with its caveats\n", options: { color: AMBER, bold: true, fontSize: 12 } },
    { text: "Answers are ripwire 0.7.0's; its speed and memory column was re-measured on 0.7.1 (2026-12-05), the other tools on 2026-11-22; Apple M5 Pro, one tool at a time. The harness, grader and frozen tasks live outside this repository for now: reported, not yet reproducible from this checkout. The questions stay unpublished, so the set stays an untouched check.", options: { color: MUTED, fontSize: 10.5 } },
  ], { x: X2+0.2, y: 5.28, w: HW-0.4, h: 1.56, fontFace: SANS, valign: "top", margin: 0 });
  foot(s, "README.md, \"How ripwire compares\" · docs/EVALS.md §2b-§2c · \"stopped\" = our 1-hour limit, not a tool failure");
  notes(s, [
    "SOURCES (the 0.7.0 table). README.md \"How ripwire compares\" on main b9ee05807; docs/EVALS.md §2b \"The 0.7.0 comparison tables (measured 2026-11-22)\" and §2c \"ripwire 0.7.1 against 0.7.0 (measured 2026-12-05)\". Replaces the 2026-11-13 slide \"0.7.0: four axes, measured in the open\", which carried no number.",
    "- Answers rows, README \"Answers\" table: Complete 126 / 68 / 66 / 55 / 34 / 53; Missed 4 / 47 / 30 / 35 / 42 / 46; \"Complete, of the 135 tasks that touch two or more files\" 57 / 16 / 14 / 12 / 4 / 5 (ripwire, codegraph, cbm, graphify, graft, crg). CHANGELOG.md [0.7.0]: \"on 213 held-out tasks, one call each, ripwire's answer was complete on 126, against 68 for the next tool\". EVALS §2c covers only the speed and memory tables, so the answers column is 0.7.0's.",
    "- Speed and memory, README \"Speed\" and \"Memory\": cold index vscode 4.7 / 173.9 / 61.1 / 257.5 / 54.6 / 184.5 s; llvm-project 21 / 509 / 291 s, graphify and crg \"stopped at 1 h\", graft \"failed\"; peak memory indexing vscode 1.2 / 12.0 / 4.5 / 4.0 / 5.5 / 3.2 GB. ripwire's column is 0.7.1 (EVALS §2c: vscode cold index 4.67 s, llvm-project 20.8 s, vscode peak 1.21 GB).",
    "- Task definition and versions: EVALS §2b \"213 tasks from 37 open-source repositories in 11 languages. None of them was used while building or tuning any tool compared\"; \"Each task is a real commit …\"; \"One call per task, through each tool's documented free-text entry. Every tool is scored by the same grader, whose rules and code were frozen … before any tool ran\". Machine: \"Apple M5 Pro, 18 cores, 48 GB. One tool at a time, each at its default settings.\"",
    "- Caveat, EVALS §2b verbatim in substance: \"The harness, the grader and the frozen task set behind these tables live outside this repository for now. … Treat them as reported, not yet reproducible from this checkout, until the harness is committed.\" \"The questions are not published, so the set stays usable as an untouched check for later releases.\"",
    "- \"stopped at 1 h\" is the README's \"our limit, not the tool failing\"; graft \"failed: its parser aborted on 59,479 of 73,559 files and the process exited with an error after 42 s\".",
  ]);
}

/* ── S5s · speed and memory, as of 0.7.1 ───────────────────────────────── */
{
  // docs/EVALS.md §2c "README rows, both versions on 2026-12-05" (Apple M5 Pro, Release + LTO + PGO, median of 5, llvm-project 3);
  // CHANGELOG.md [0.7.2] summary (openclaw / vllm, CPU medians, one run, M2); [0.7.3] "--defs on a name defined in 107 copies";
  // [0.7.3] "No session-level measurement and no release-against-release timing table was run for 0.7.3".
  const s = p.addSlide(); bg(s);
  kicker(s, "// 2026-12-05, 0.7.0 → 0.7.1, one Apple M5 Pro, median of 5 (llvm 3)", CYAN);
  title(s, "Speed and memory as of 0.7.1: llvm-project in 21 s and 4.6 GB", { size: 28 });
  const CW = [3.45, 2.7, 2.7, 2.7];
  row(s, 1.72, 0.42, [
    { t: "0.7.0 → 0.7.1", w: CW[0], color: MUTED, size: 10.5, mono: true },
    { t: "envoy", w: CW[1], color: CYAN, bold: true, size: 12, align: "center" },
    { t: "vscode", w: CW[2], color: CYAN, bold: true, size: 12, align: "center" },
    { t: "llvm-project", w: CW[3], color: CYAN, bold: true, size: 12, align: "center" },
  ], { fill: CARD2 });
  const rows = [
    ["Cold index (cache written)",   "2.26 → 2.28 s", "5.22 → 4.67 s", "28.9 → 20.8 s"],
    ["First question after it",      "3.16 → 1.61 s", "6.20 → 2.55 s", "35.6 → 16.6 s"],
    ["The same question again",      "0.72 → 0.43 s", "1.05 → 0.66 s", "26.6 → 2.50 s"],
    ["Peak memory, cold index",      "0.65 → 0.74 GB", "1.06 → 1.21 GB", "3.79 → 4.50 GB"],
    ["Peak memory, first question",  "0.83 → 0.60 GB", "1.26 → 0.87 GB", "5.08 → 4.61 GB"],
  ];
  let y = 2.2;
  for (const r of rows){
    const worse = r[0] === "Peak memory, cold index";
    row(s, y, 0.42, [
      { t: r[0], w: CW[0], color: TEXT, size: 11.5 },
      { t: r[1], w: CW[1], color: worse ? AMBER : GREEN, size: 12, mono: true, align: "center" },
      { t: r[2], w: CW[2], color: worse ? AMBER : GREEN, size: 12, mono: true, align: "center" },
      { t: r[3], w: CW[3], color: worse ? AMBER : GREEN, size: 12, mono: true, align: "center" },
    ]);
    y += 0.47;
  }
  // y = 4.55
  const GAP = 0.19, cw = (W - 2*MX - GAP) / 2;
  listCard(s, MX, 4.7, cw, 1.95, "0.7.2 — large repositories (CPU, one run, M2)", CYAN, [
    ["34.4 → 5.8 s", "openclaw (66k files): --callers right after --for reuses the warm snapshot (−83 %)", GREEN],
    ["28.8 → 4.6 s", "openclaw --html; the parse cache 974.0 → 343.7 MB (−64.7 %), answers byte-identical", GREEN],
    ["7.8 → 0.7 s", "vllm: --callers right after --for", GREEN],
  ], { bigW: 1.65, lsize: 10 });
  listCard(s, MX + cw + GAP, 4.7, cw, 1.95, "the costs, and what was not timed", AMBER, [
    ["+14 % / +14 %", "peak memory of a cold index on envoy and vscode rose in 0.7.1 (amber row above)", AMBER],
    ["0.7.3", "no release-against-release timing table was run for 0.7.3 — these are 0.7.1's figures", AMBER],
    ["235 → 2.2 s", "0.7.3: --defs on a name defined in 107 copies of one C file, byte-identical", GREEN],
  ], { bigW: 1.65, lsize: 10 });
  foot(s, "docs/EVALS.md §2c (0.7.1 vs 0.7.0, 2026-12-05) · CHANGELOG.md [0.7.2] and [0.7.3] · README \"How ripwire compares\"");
  notes(s, [
    "SOURCES (speed and memory as of 0.7.1)",
    "- Table: docs/EVALS.md §2c \"README rows, both versions on 2026-12-05\" — Cold index (cache written) 2.26/2.28, 5.22/4.67, 28.9/20.8 s; First question right after the index 3.16/1.61, 6.20/2.55, 35.6/16.6 s; The same question asked again 0.72/0.43, 1.05/0.66, 26.6/2.50 s; Peak memory, cold index 0.65/0.74, 1.06/1.21, 3.79/4.50 GB; Peak memory, first question 0.83/0.60, 1.26/0.87, 5.08/4.61 GB. Same machine as §2b (Apple M5 Pro, 18 cores, 48 GB), Release + LTO + PGO.",
    "- +14 %: 0.65 → 0.74 GB is +13.8 %, 1.06 → 1.21 GB is +14.2 % (cold-index peak, the process tree summed). CHANGELOG [0.7.1] states index peak memory +15-19 % on envoy/vscode in its per-verb table; the README rows are the ones quoted here.",
    "- 0.7.2: CHANGELOG.md [0.7.2] summary — openclaw (66k files) `--callers` right after `--for` 5.8 s of CPU instead of 34.4 s (-83 %); `--html` 28.8 s to 4.6 s; parse cache openclaw 974.0 MB to 343.7 MB (-64.7 %); vllm `--callers` right after `--for` 0.7 s instead of 7.8 s. CPU medians from one run on an M2 Mac.",
    "- 0.7.3: CHANGELOG.md [0.7.3] \"`--defs` on a name defined in 107 copies of one C file: 235-241 s to 2.2 s, byte-identical\"; and \"No session-level measurement and no release-against-release timing table was run for 0.7.3\".",
    "- This slide replaces, in the main flow, \"Fast enough to call on reflex\" (August 2026) and \"Warm peak memory\" (0.6.9 → 11-13), which move to the Earlier results appendix.",
  ]);
}

/* ── S5r1 · 0.7.3: the learned --for ranking ───────────────────────────── */
{
  // CHANGELOG.md [0.7.3] summary and its "--for ranking", "Following a fix" and "The context an agent reads" entries. Every
  // figure names its set and whether it is held out, as the CHANGELOG does; the losses sit on the slide beside the gains.
  const s = p.addSlide(); bg(s);
  kicker(s, "// 0.7.3 (2026-12-22): finding the code a task needs — each figure names its set", CYAN);
  title(s, "0.7.3: a learned --for ranking, measured held out", { size: 32 });
  s.addText("349 held-out Multi-SWE-bench instances (C, C++, Go, Java, JS, Rust, TS) · paired vs main before the change · repository-clustered 95 % CI",
    { x: MX, y: 1.6, w: W-2*MX, h: 0.3, fontFace: MONO, fontSize: 10, color: MUTED, margin: 0 });
  const stats = [
    ["+7.81", "function top-1, points\n95 % CI +1.61 to +14.68", GREEN],
    ["+5.00", "function top-5, points\n95 % CI +1.69 to +8.31", GREEN],
    ["+6.25", "function top-10, points\n95 % CI +2.09 to +10.15; up in all seven languages", GREEN],
    ["0.00", "file top-10, points\nit did not move", MUTED],
  ];
  const SG = 0.14, SW = (W - 2*MX - 3*SG) / 4;
  stats.forEach(([big, lbl, c], i) => {
    const x = MX + i * (SW + SG);
    card(s, x, 1.96, SW, 1.42);
    stat(s, big, lbl, x+0.1, 2.02, SW-0.2, c, { bsize: 32, bh: 0.62, lsize: 9.5 });
  });
  const HW = (W - 2*MX - 0.14) / 2, X2 = MX + HW + 0.14;
  card(s, MX, 3.5, HW, 1.5, CARD2);
  s.addText([
    { text: "Where it runs\n", options: { color: CYAN, bold: true, fontSize: 12.5 } },
    { text: "On a --for task of 200 bytes or more after template stripping, such as an issue: one first-pass table trained over all languages, then a learned second stage, on by default, that re-picks the head by the task's words in function bodies and by its first line. ", options: { color: MUTED, fontSize: 9.5 } },
    { text: "Shorter questions skip both and rank as before. ", options: { color: TEXT, bold: true, fontSize: 9.5 } },
    { text: "The new noise tiers (vendored, amalgamated and example copies rank lower, never dropped) apply to every query. Wall-clock speed is unchanged.", options: { color: MUTED, fontSize: 9.5 } },
  ], { x: MX+0.2, y: 3.58, w: HW-0.4, h: 1.36, fontFace: SANS, valign: "top", margin: 0 });
  s.addShape("roundRect", { x: X2, y: 3.5, w: HW, h: 1.5, fill: { color: "1F1B13" }, rectRadius: 0.09, line: { color: AMBER, width: 1.25 } });
  s.addText([
    { text: "What did not improve, on the same slide\n", options: { color: AMBER, bold: true, fontSize: 12.5 } },
    { text: "File top-10 did not move, and JavaScript function top-1 fell 6.25 points. LocBench 560 was tuned on and is not held out: function top-10 +2.68 [+0.67, +4.74], strict file top-10 −1.25. Two opt-in switches missed their pre-registered bars and stay off. No session-level measurement was run for 0.7.3.", options: { color: MUTED, fontSize: 9.5 } },
  ], { x: X2+0.2, y: 3.58, w: HW-0.4, h: 1.36, fontFace: SANS, valign: "top", margin: 0 });
  const bottom = [
    ["--given: follow a fix from one confirmed site", "39.0 → 52.9 %",
     "of queries with every remaining gold function in the top 10, the site first (742 LocBench tune issues, not held out). With --pack-task it serves the next body instead of the site's: 24.4 → 34.8 % (691 dev-B issues, held out, read once)."],
    ["--pack-task: 16K tokens by default, up from 6K", "8.3 → 18.2 %",
     "of tasks with every gold function served whole (121 dev-A tasks, not held out; +9.9 [+5.0, +15.7], 12 won, 0 lost), at about 12.7K estimated tokens per call instead of 4.5K. --for output is byte-identical; --partition keeps 6,000 per agent."],
  ];
  bottom.forEach(([h2, big, b], i) => {
    const x = i === 0 ? MX : X2;
    card(s, x, 5.12, HW, 1.8);
    s.addText(h2,  { x: x+0.2, y: 5.2, w: HW-0.4, h: 0.3, fontFace: MONO, fontSize: 11, bold: true, color: CYAN, margin: 0 });
    s.addText(big, { x: x+0.2, y: 5.5, w: HW-0.4, h: 0.42, fontFace: MONO, fontSize: 18, bold: true, color: GREEN, valign: "middle", margin: 0 });
    s.addText(b,   { x: x+0.2, y: 5.94, w: HW-0.4, h: 0.92, fontFace: SANS, fontSize: 9.5, color: MUTED, valign: "top", margin: 0 });
  });
  foot(s, "CHANGELOG.md [0.7.3]: each figure with its set and whether it is held out · bench/learned/ retrains and re-measures the learned tables");
  notes(s, [
    "SOURCES (0.7.3 ranking). CHANGELOG.md [0.7.3] on main b9ee05807 (tag v0.7.3).",
    "- Summary: \"the learned passes run on --for tasks of 200 or more bytes after template stripping, such as an issue; shorter questions skip them, though the new noise tiers, which demote vendored, amalgamated and example copies, apply to every query\"; \"a learned second stage, now on by default, re-picks the head of an issue-sized answer by the task's words in function bodies and by its first line\".",
    "- Held out: \"Held out, Multi-SWE-bench (349 instances; C, C++, Go, Java, JavaScript, Rust, TypeScript; paired against main before the change): function top-1 +7.81 [+1.61, +14.68], top-5 +5.00 [+1.69, +8.31], top-10 +6.25 [+2.09, +10.15], file top-10 0.00. Function top-10 rose in all seven languages; JavaScript function top-1 fell 6.25 points.\" Summary: \"repository-clustered 95 % CI\".",
    "- Not held out: \"LocBench 560 was tuned on and is not held out: function top-10 +2.68 [+0.67, +4.74], strict file top-10 −1.25. Wall-clock speed is unchanged.\" \"Two opt-in switches missed their pre-registered bars and stay off: RIPWIRE_STAGE2_TOPFILE … and RIPWIRE_FOR_TRACE …\". \"No session-level measurement and no release-against-release timing table was run for 0.7.3\".",
    "- Noise tiers: \"Vendored trees, amalgamated copies and docs or example code rank lower in a routed --for, never dropped\".",
    "- --given: \"--for=TASK --given=SYM puts the site first and reranks the rows after it. On 742 LocBench tune issues, not held out, every remaining gold function is in the top 10 for 52.9 % of queries instead of 39.0 %.\" \"--pack-task --given serves the next body instead of the site's (691 dev-B issues, held out and read once: a remaining gold function's full body in 34.8 % of queries instead of 24.4 %).\"",
    "- 16K: \"--pack-task and MCP explore/pack_task default to a 16,000-token budget instead of 6,000 (#1086). On 121 dev-A tasks, not held out, every gold function was served whole for 18.2 % of tasks instead of 8.3 % (+9.9 [+5.0, +15.7]; 12 won, 0 lost), at about 12.7K estimated tokens per call instead of 4.5K. --for output is byte-identical, and --partition keeps 6,000 per agent.\"",
    "- bench/learned/: \"bench/learned/ retrains and re-measures the learned tables from this repository.\" The Multi-SWE-bench held-out figures are quoted from the CHANGELOG; docs/EVALS.md carries no section for them yet.",
  ]);
}

/* ── S5r2 · 0.7.3 at a glance ──────────────────────────────────────────── */
{
  // Same four-quadrant listCard shape as the 0.6.x slides. Every row is from CHANGELOG.md [0.7.3]'s summary bullets.
  const s = p.addSlide(); bg(s);
  kicker(s, "// 0.7.3 (2026-12-22), the rest of it; each row from the release notes", CYAN);
  title(s, "0.7.3: two more languages, and quality verbs that report first", { size: 30 });
  const CW = (W - 2*MX - 0.14) / 2, CH = 2.43, X2 = MX + CW + 0.14, Y2 = 1.72 + CH + 0.12;
  listCard(s, MX, 1.72, CW, CH, "more of the code graph", CYAN, [
    ["Zig", "indexed in the default build, a bare Zig name binding lexically (@csy20, #1058); its parse rate is the contributor's measurement, not re-run", CYAN],
    ["SystemVerilog", "opt-in, in a build configured with -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON (a 62 MB generated parser); the default binaries do not include it", CYAN],
    ["25,316 → 27,973", "call edges on tokio: Rust items inside an item-position name! { … } block are indexed. Also Kotlin renamed imports, CUDA launches in headers", CYAN],
  ], { bigW: 1.85 });
  listCard(s, X2, 1.72, CW, CH, "quality verbs, report-only first", AMBER, [
    ["<asserts>", "grades new and rewritten tests by their strongest assertion; never gates", AMBER],
    ["<namesakes>", "new functions named after an existing one, listed beside a chance control; never gates", AMBER],
    ["coupling", "one report-only row: a new import cycle between two areas. Its old rows, 998 over 342 merged pull requests, led to no change", AMBER],
  ], { bigW: 1.75 });
  listCard(s, MX, Y2, CW, CH, "clones, ranges, tangle", CYAN, [
    ["--clones", "lists the exact duplicates from the same 18-token floor --quality-delta gates on, with co-change counts", CYAN],
    ["BASE..", "--quality-delta=BASE.. compares the working tree against BASE (#1064, from @muayyad-alsadi's report)", CYAN],
    ["tangle", "reads switch, match, when and case dispatch in nine more languages; minor in eleven until their flat dispatch is told apart", CYAN],
  ], { bigW: 1.85 });
  listCard(s, X2, Y2, CW, CH, "lighter and safer", GREEN, [
    ["once a session", "on the MCP ref posture a body already served whole becomes a one-line note: 1.7-1.8 % fewer bytes over 121 three-call sessions, the same gold bodies", GREEN],
    ["235 s → 2.2 s", "--defs on a name defined in 107 copies of one C file (235-241 s before), byte-identical", GREEN],
    ["inside, or said", "a pinned MCP server admits an edit given paths only when every member is inside the workspace; bare stdio applies it and says so (#1025)", GREEN],
  ], { bigW: 1.75 });
  foot(s, "CHANGELOG.md [0.7.3] · each entry states its own measurement and floors · an older cache re-indexes once (parser 448)");
  notes(s, [
    "SOURCES (0.7.3 at a glance). CHANGELOG.md [0.7.3] on main b9ee05807.",
    "- Zig / SystemVerilog: \"Zig (.zig) is indexed in the default build, and a bare Zig name binds lexically. SystemVerilog/Verilog is an opt-in grammar (-DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON; the generated parser is 62 MB of source); the default binaries do not include it.\" \"The Zig parse rate (2,175 of 2,293 files with no ERROR node) is the contributor's measurement and was not re-run independently.\" Thanks: \"@csy20 (Zig: #1058)\".",
    "- tokio: \"Rust items inside an item-position name! { … } block are indexed (tokio: call edges 25,316 to 27,973).\" Kotlin renamed imports (#1059), \"CUDA launches in .h/.hpp headers and in macro bodies\".",
    "- Quality verbs: \"Report-only, never gating: <asserts> grades new and rewritten tests by their strongest assertion; <namesakes> lists new functions named after an existing one, beside a chance control\". Coupling: \"coupling prints one report-only row, a new import cycle between two areas\"; the Changed entry: \"none of the 998 such rows in 342 merged pull requests led to a change\".",
    "- \"--quality-delta=BASE.. compares the working tree against BASE (#1064). --clones lists exact duplicates from the same 18-token floor --quality-delta gates on, with co-change counts.\" Tangle: \"A tangle row that would gate is sev=\\\"minor\\\" in eleven languages … until their flat dispatch is told apart; tangle reads switch, match, when and case dispatch in nine more languages.\" #1064 is @muayyad-alsadi's field report (Thanks line).",
    "- \"On the MCP ref posture a body is sent once per session … (121 three-call pack_task sessions: 1.7-1.8 % fewer bytes, the same gold bodies; RIPWIRE_MCP_BODY_DEDUP=0 turns it off).\" \"--defs on a name defined in 107 copies of one C file: 235-241 s to 2.2 s, byte-identical.\" #1025: \"On a pinned MCP server, an edit given paths is admitted only when every member is inside the workspace … A bare-stdio server does not refuse: it applies an edit outside the assumed workspace and says so (_out_of_workspace)\".",
    "- Footer: kParserVer 448 (src/ingest_cache.h on b9ee05807; the [0.7.3] entries \"kParserVer 438 → 448: a warm cache re-indexes once\").",
  ]);
}

/* ── S5r3 · 0.7.1 and 0.7.2 at a glance ────────────────────────────────── */
{
  // One slide for two releases, every row from the CHANGELOG.md [0.7.1] and [0.7.2] summaries.
  const s = p.addSlide(); bg(s);
  kicker(s, "// 0.7.1 (2026-12-05) and 0.7.2 (2026-12-14); each row from the release notes", CYAN);
  title(s, "0.7.1 and 0.7.2: answers that settle it, and large repos at speed", { size: 28 });
  const CW = (W - 2*MX - 0.14) / 2, CH = 2.43, X2 = MX + CW + 0.14, Y2 = 1.72 + CH + 0.12;
  listCard(s, MX, 1.72, CW, CH, "0.7.1: answers that settle the question", CYAN, [
    ["routed", "\"where is X defined\" goes to --defs, a quoted text to --grep; an exact answer says set=\"exact\" and stop=", CYAN],
    ["−50.8 %", "page-1 bytes on the lookup questions of the 130-question development set, every graded item kept: per answer, not per session", CYAN],
    ["1-2 KB", "for a question that names one symbol; a whole-repo orient question about 4.5 KB instead of about 15 KB", CYAN],
  ], { bigW: 1.75 });
  listCard(s, X2, 1.72, CW, CH, "0.7.1: release against release", GREEN, [
    ["28.9 → 20.8 s", "llvm-project cold index (−28 %), Release + LTO + PGO, one machine", GREEN],
    ["35.6 → 16.6 s", "the first question after an index on llvm-project; a warm --for 39-49 % faster", GREEN],
    ["+6 to +23 %", "--quality-delta warm is slower: it checks more (coupling, api-surface, tangle). Index-time peak memory +15-19 % on envoy and vscode", AMBER],
  ], { bigW: 1.85 });
  listCard(s, MX, Y2, CW, CH, "0.7.2: large repositories", GREEN, [
    ["34.4 → 5.8 s", "CPU for a --callers right after a --for on openclaw (66k files): the warm snapshot is reused, −83 %", GREEN],
    ["974 → 344 MB", "openclaw's parse cache (−64.7 %): one compact row encoding for every language, answers byte-identical", GREEN],
    ["21.1 MB", "--html maps every directory, file and symbol; all 2.01 M call edges of openclaw, every symbol searchable", GREEN],
  ], { bigW: 1.85 });
  listCard(s, X2, Y2, CW, CH, "0.7.2: prose ranking, and \"done\"", CYAN, [
    ["54.2 % file@1", "on 253 fresh issues from 128 repositories never tuned on, from 47.0 %; fn@10 39.5 → 45.1 %; clustered 95 % CIs above zero", CYAN],
    ["<verdict>", "a dirty-tree --quality-delta opens with block, warn or pass, and the one follow-up call to make", CYAN],
    ["0.84x", "cost per solved task with shorter session-start text: 12-task slice, 2 runs each, 90 % CI 0.72-0.95, 24 of 24 solved; the release's one session-level figure", AMBER],
  ], { bigW: 1.85 });
  foot(s, "CHANGELOG.md [0.7.1], [0.7.2] · per answer or per run · 0.7.1 timing: EVALS §2c · 0.7.2: CPU medians, one run, an M2 Mac");
  notes(s, [
    "SOURCES (0.7.1 and 0.7.2). CHANGELOG.md [0.7.1] and [0.7.2] release summaries on main b9ee05807.",
    "- [0.7.1] \"--for routes a lookup question by its subject: 'where is X defined' to --defs …, a quoted text to --grep\"; \"--callers, --defs and --grep … grade whether they hold the whole set (set=\\\"exact\\\", or set=\\\"floor\\\" with why=); an exact answer says so in words (stop=)\".",
    "- [0.7.1] \"a lookup's page 1 is about half the size (-50.8 % on the lookup questions of our 130-question development set, every graded item kept), a question that names one symbol gets about 1-2 KB, and a whole-repo orient question about 4.5 KB instead of about 15 KB. These are per-answer numbers, not session savings\".",
    "- [0.7.1] \"Release against release on llvm-project (Release + LTO + PGO, one machine), a cold index takes 20.8 s instead of 28.9 s (-28 %; -38 % without writing the cache)\"; \"the first question after an index about twice as fast (llvm-project 35.6 s to 16.6 s); a warm --for 39-49 % faster; --quality-delta 6-23 % slower warm because it is doing more (coupling, api-surface in every language, tangle); index-time peak memory 15-19 % higher on envoy and vscode\". Tables: docs/EVALS.md §2c (runner outside the repo: \"reported, not yet reproducible from this checkout\").",
    "- [0.7.2] \"On openclaw (66k files), a --callers right after a --for now reuses the warm snapshot instead of rebuilding it: 5.8 s of CPU instead of 34.4 s (-83 %)\"; \"The parse cache uses a compact row encoding, the same for every language: openclaw 974.0 MB to 343.7 MB (-64.7 %), answers byte-identical\"; \"--html maps every directory, file and symbol of the repository, and every symbol is searchable: all 2.01 M call edges of openclaw fit in 21.1 MB\". \"Times are CPU medians (user+sys) from one 0.7.1-against-0.7.2 run on an M2 Mac\".",
    "- [0.7.2] \"On 253 fresh issues from 128 repositories it was never tuned on, file@1 rose from 47.0 % to 54.2 %, file@10 from 76.7 % to 81.0 % and fn@10 from 39.5 % to 45.1 % over 0.7.1 (paired, repository-clustered 95 % CIs above zero)\"; \"A dirty-tree --quality-delta opens with one <verdict> row (block, warn or pass) and the one follow-up call to make\"; \"Claude Code sessions start with less ripwire text … On a 12-task L4 slice (2 runs each), the cost per solved task was 0.84x of 0.7.1's (90 % CI 0.72-0.95), with the same success (24 of 24)\"; \"The one session-level measurement in this release is the session-start entry below, a 12-task slice.\"",
  ]);
}

/* ── SQ1 · quality delta: the sixteen kinds ─────────────────────────────── */
{
  // The list is read from the source, not a summary: src/quality.h kQualityKindNames (static_assert == 16) and kFacetAttrs (the
  // facet each kind publishes); src/defectshape.h kFacetNames (14 shapes); the gate from `ripwire --help=all`, --quality-delta,
  // on the 0.7.3 binary. Every kind and facet name below appears in that binary's --help or --quality-delta output.
  const s = p.addSlide(); bg(s);
  kicker(s, "// --quality-delta: what YOUR change made worse, and only that — 0.7.3", CYAN);
  title(s, "--quality-delta: 16 kinds, and a gate aimed at old code", { size: 28 });
  const areas = [
    ["size and shape", CYAN, [
      ["complexity", "cognitive complexity; monster= when growth makes it major"],
      ["verbosity · nesting", "lines and depth against the bar"],
      ["params", "count; similar= the run of same-typed params"],
      ["tangle", "nest past 3 + deep % + steer= (steering locals) × length; ratchet= a tag's best"],
    ]],
    ["reuse and dead code", CYAN, [
      ["duplication", "exact copies from 18 tokens; idiom= a recognized shape"],
      ["new-clone-of-reused-helper", "a new copy of a helper the tree already reuses"],
      ["dead-code", "unreferenced symbols, against the baseline"],
    ]],
    ["contracts and structure", CYAN, [
      ["api-surface", "the public contract: new-symbol / contract-change"],
      ["coupling", "one row per new import cycle between two areas (report-only)"],
    ]],
    ["honest code", AMBER, [
      ["error-masking", "a new empty, log-only or rethrow-only handler; failure-default facet"],
      ["placeholder", "stubs and TODOs added; debug-leftover facet"],
      ["short-horizon-churn", "rewritten across recent commits and again by this diff (self / ambient)"],
    ]],
    ["defects", RED, [
      ["defect-shape", "14 shapes of a real bug, each in the languages it reads — next slide"],
    ]],
    ["performance", GREEN, [
      ["super-linear", "a loop that goes quadratic; C and C++, report-only"],
      ["perf-shape", "a hint row; rule= deprecated-call"],
    ]],
  ];
  const GX = 0.14, cw = (W - 2*MX - 2*GX) / 3, ch = 1.62;
  areas.forEach(([head, color, items], i) => {
    const x = MX + (i % 3) * (cw + GX), y = 1.62 + Math.floor(i / 3) * (ch + 0.12);
    card(s, x, y, cw, ch);
    s.addText(head, { x: x+0.16, y: y+0.08, w: cw-0.32, h: 0.28, fontFace: MONO, fontSize: 11.5, bold: true, color, margin: 0 });
    const runs = [];
    items.forEach(([k, what], j) => {
      runs.push({ text: k, options: { fontFace: MONO, bold: true, color: TEXT, fontSize: 9.5 } });
      runs.push({ text: "  " + what + (j < items.length - 1 ? "\n" : ""), options: { color: MUTED, fontSize: 9 } });
    });
    s.addText(runs, { x: x+0.16, y: y+0.38, w: cw-0.32, h: ch-0.46, fontFace: SANS, valign: "top", margin: 0, paraSpaceAfter: 2 });
  });
  const rules = [
    ["exit 2", "only a major, unacked row on code that EXISTED at the baseline and got worse — the regression you put into old code", RED],
    ["new code", "printed, to read; gates only at the ceiling (4× the bar: ccx 60 or 240 lines) or when tangled (6 or more); a moved body never", AMBER],
    ["any origin", "defect-shape format-arity always gates; npos-wrap and unsigned-wrap gate in a function the change touched", AMBER],
    ["first row", "on a dirty tree the answer opens with one <verdict>: block, warn or pass, and the next call to make", MUTED],
  ];
  let y = 5.12;
  for (const [h2, b, c] of rules){
    card(s, MX, y, 12.09, 0.4);
    s.addText(h2, { x: MX+0.18, y, w: 1.5, h: 0.4, fontFace: MONO, fontSize: 11.5, bold: true, color: c, valign: "middle", margin: 0 });
    s.addText(b,  { x: MX+1.75, y, w: 10.2, h: 0.4, fontFace: SANS, fontSize: 10, color: MUTED, valign: "middle", margin: 0 });
    y += 0.45;
  }
  foot(s, "src/quality.h kQualityKindNames (16), kFacetAttrs · --help=all, --quality-delta · not --quality-panel's six families");
  notes(s, [
    "SOURCES (quality delta, the sixteen kinds) — read from the source at main b9ee05807 and checked against the 0.7.3 binary (8dd5aee9a).",
    "- The kinds: src/quality.h kQualityKindNames, \"api-surface, complexity, coupling, dead-code, defect-shape, duplication, error-masking, nesting, new-clone-of-reused-helper, params, perf-shape, placeholder, short-horizon-churn, super-linear, tangle, verbosity\", with static_assert( size == 16 ). --help=all, --quality-kinds: \"run ONLY the named kinds, comma-separated, of the sixteen\".",
    "- The facets: src/quality.h kFacetAttrs — short-horizon-churn churn= (self / ambient); api-surface surface= (new-symbol / contract-change); duplication idiom=; defect-shape defect= (14 shapes); coupling facet= (new-cycle / coupling-change); error-masking facet= failure-default; placeholder facet= debug-leftover; params similar=; complexity monster=; perf-shape rule= (src/perfshape.h kPerfRuleNames = deprecated-call); tangle ratchet=; new-clone-of-reused-helper idiom=.",
    "- tangle: the binary's legend, \"quality-delta's tangle score, (nest past 3 + deep%/5 + steer/100 lines) x log2(loc/50)\"; steer= steering locals. Duplication's 18-token floor: CHANGELOG [0.7.3] (src/clones.h kCloneExactMinTokens = 18).",
    "- The areas are this slide's grouping for reading, not a ripwire concept; the tool reports kinds.",
    "- The gate: --help, \"EXIT 2 ONLY on a major AND unacked row that is preexisting-worse, defect-shape format-arity (any origin) or npos-wrap/unsigned-wrap (in a changed function), a new function at the ceiling or a tangled new one\". <verdict>: CHANGELOG [0.7.2]; seen on the 0.7.3 binary as <verdict v=\"warn\" … next=\"--test-gate\"/>.",
    "- super-linear: CHANGELOG [0.7.3] \"super-linear stays C and C++\"; src/looplang_cpp.h status ReportOnly, the Python, TypeScript and Rust tables Off. Loop hoisting (a perf-shape loop-invariant row) \"missed its bar and ships nothing\" in 0.7.3.",
    "- format-arity: EVALS §6, 0 false positives over 1,330 literal-format calls on this tree and 405 in the Python 3.13 standard library (2026-10-07).",
  ]);
}

/* ── SQ2 · inside defect-shape: fourteen shapes ─────────────────────────── */
{
  // src/defectshape.h: the header comment (one paragraph per shape) and kFacetNames (kFacetCount = 14); which shapes gate:
  // --help, --quality-delta, and the compactlegend "defect" row ("format-arity (gates, any origin) or npos-wrap / unsigned-wrap
  // (gate in a changed function) or … (always sev=minor)").
  const s = p.addSlide(); bg(s);
  kicker(s, "// --quality-delta's defect-shape kind: bugs review kept finding by hand", CYAN);
  title(s, "Inside defect-shape: 14 bug shapes, each where it can be read", { size: 28 });
  const shapes = [
    ["format-arity",     "C++, Python",        "a format string whose fields do not match its arguments",                  "gates, any origin", RED],
    ["npos-wrap",        "C++",                "find(…) + K with no npos test first: npos + K wraps",                        "gates in a changed function", RED],
    ["unsigned-wrap",    "C++",                "n-- > 0 on an unsigned counter: the last test wraps it",                     "gates in a changed function", RED],
    ["npos-stored",      "C++",                "p = find(…); … p + K with no comparison of p",                              "report-only", MUTED],
    ["utf8-cut",         "C++",                "a byte cap plus an ellipsis on display text, no UTF-8 back-off",            "sev=minor", MUTED],
    ["dedup-first",      "C++",                "std::unique keeps the FIRST of a run, not the most severe",                 "sev=minor", MUTED],
    ["silent-cap",       "C++",                "a loop that stops at a constant limit and leaves no trace",                 "sev=minor", MUTED],
    ["unchecked-status", "C/C++, Python",      "an I/O or child-process status dropped on the floor",                        "sev=minor", MUTED],
    ["unhandled-arm",    "C/C++, shell, Python", "a classifier over a closed set that leaves a value out",                  "sev=minor", MUTED],
    ["count-drift",      "Markdown, C/C++ strings", "a count word wrong against the list it introduces",                   "sev=minor", MUTED],
    ["vacuous-assert",   "Bash tests",         "an assertion that passes on the empty text a crashed run leaves",           "sev=minor", MUTED],
    ["status-unread",    "Bash tests",         "a capture whose exit status nothing reads, judged positively",              "sev=minor", MUTED],
    ["zero-evidence",    "Bash tests",         "an arm that passes when every run exits 0 and prints nothing",              "sev=minor", MUTED],
    ["borrowed-verdict", "Bash tests",         "cmd && ok … || no … on one line: FAIL fires when PASS fails",               "sev=minor", MUTED],
  ];
  let y = 1.66;
  for (const [n, lang, what, gate, c] of shapes){
    row(s, y, 0.335, [
      { t: n,    w: 1.95, color: c === RED ? RED : CYAN, bold: true, mono: true, size: 10 },
      { t: lang, w: 2.1,  color: TEXT, size: 9.5 },
      { t: what, w: 5.15, color: MUTED, size: 9.5 },
      { t: gate, w: 2.35, color: c === RED ? AMBER : MUTED, size: 9, mono: true },
    ]);
    y += 0.365;
  }
  foot(s, "src/defectshape.h (kFacetNames, 14) · --quality-kinds=defect-shape:<shape> runs one · sev=minor rows are printed, never gating");
  notes(s, [
    "SOURCES (defect-shape) — src/defectshape.h at main b9ee05807: \"the scanners behind --quality-delta's defect-shape kind: fourteen shapes of a REAL defect that review keeps finding by hand\"; enum Facet and kFacetNames list the fourteen in this order: format-arity, utf8-cut, dedup-first, vacuous-assert, unchecked-status, unhandled-arm, zero-evidence, count-drift, borrowed-verdict, silent-cap, npos-wrap, npos-stored, unsigned-wrap, status-unread.",
    "- Languages: the same header, one paragraph per shape (format-arity C++ and Python; unchecked-status C/C++ and Python; unhandled-arm C/C++ switch, shell case, Python if/elif or match; count-drift Markdown and C/C++ string literals; vacuous-assert, zero-evidence, borrowed-verdict, status-unread Bash test scripts; the rest C++).",
    "- Gate: the 0.7.3 binary's --help, --quality-kinds, \"a defect-shape facet (format-arity, utf8-cut, dedup-first, vacuous-assert, unchecked-status, unhandled-arm, zero-evidence, count-drift, borrowed-verdict, silent-cap, npos-wrap, npos-stored, unsigned-wrap, status-unread) selects that shape alone\"; src/compactlegend.h \"defect\" row: format-arity gates (any origin); npos-wrap / unsigned-wrap gate in a changed function; the others always sev=minor; npos-stored \"Report-only\" (defectshape.h).",
    "- status-unread is new in 0.7.3 (#1036, CHANGELOG [0.7.3]); npos-wrap / unsigned-wrap arrived in 0.7.2.",
  ]);
}

/* ── SQ3 · around the rows: report-only sections, languages, companion verbs ── */
{
  // src/qdassertladder.h (<asserts>), src/qdnamesake.h (<namesakes>), src/tanglelang.h kTangleLangs (gate / minor / off per
  // language), src/looplang.h kLoopLangs; the verbs from `ripwire --help=all` on the 0.7.3 binary.
  const s = p.addSlide(); bg(s);
  kicker(s, "// --quality-delta beyond its rows, 0.7.3", CYAN);
  title(s, "Around the rows: report-only sections, languages, companion verbs", { size: 26 });
  const GAP = 0.16, cw = (W - 2*MX - 2*GAP) / 3, y0 = 1.62, ch = 5.2;
  const col = (i, head, color, items) => {
    const x = MX + i * (cw + GAP);
    card(s, x, y0, cw, ch);
    s.addText(head, { x: x+0.18, y: y0+0.1, w: cw-0.36, h: 0.32, fontFace: MONO, fontSize: 12, bold: true, color, margin: 0 });
    const runs = [];
    items.forEach(([k, what], j) => {
      runs.push({ text: k, options: { fontFace: MONO, bold: true, color: TEXT, fontSize: 11, breakLine: true } });
      runs.push({ text: what, options: { fontFace: SANS, bold: false, color: MUTED, fontSize: 10.5, breakLine: j < items.length - 1, paraSpaceAfter: 6 } });
    });
    s.addText(runs, { x: x+0.18, y: y0+0.5, w: cw-0.36, h: ch-0.6, fontFace: SANS, valign: "top", margin: 0, paraSpaceAfter: 3 });
  };
  col(0, "report-only, never gating", AMBER, [
    ["<verdict>", "the first row on a dirty tree: block, warn or pass, and the next call"],
    ["<asserts>", "new and rewritten tests graded by their strongest assertion: strong, weak, mock-only, trivial, none — beside the tree's own share (base_below=)"],
    ["<namesakes>", "new functions named after an existing one in another file, beside a chance control (expected=)"],
    ["coupling", "one row per new import cycle between two areas (998 rows over 342 PRs changed nothing, so it no longer gates)"],
    ["super-linear · perf-shape", "loop cost and hint rows; sev=minor defect shapes"],
  ]);
  col(1, "where each check runs", CYAN, [
    ["size, shape, clones, dead code", "every language with functions in the index"],
    ["tangle gates in 10", "C, C++, Objective-C, C#, Java, Go, Rust, Python, TypeScript, JavaScript"],
    ["tangle is sev=minor in 11", "Swift, Kotlin, Dart, PHP, Ruby, Bash, GDScript, Elixir, Clojure, Lua, Zig — until their flat dispatch is told apart"],
    ["super-linear", "C and C++ (Python, TypeScript and Rust tables exist, off)"],
    ["defect shapes · <asserts>", "C/C++, Python, Bash, Markdown · test frameworks with a table (gtest, unittest, Go testing, XCTest, JUnit, .NET, Rust); JS/TS it() blocks are not graded"],
  ]);
  col(2, "companion verbs", GREEN, [
    ["--quality-delta=BASE..", "the working tree, uncommitted edits included, against BASE"],
    ["--quality-kinds  --quality-off", "run only some kinds · super-linear's kill switch, per language"],
    ["--quality-ack  --quality-baseline", "the ratchet: accept a finding at today's size · snapshot every kind as the floor"],
    ["--clones  --hotspots  --metrics", "exact duplicates on the same 18-token floor, with co-change · churn × complexity · dens= per symbol"],
    ["--dmm  --test-gate", "one trendable number for a change · which tests to run"],
  ]);
  foot(s, "src/qdassertladder.h · src/qdnamesake.h · src/tanglelang.h · src/looplang.h · ripwire --help=all · CHANGELOG [0.7.3]");
  notes(s, [
    "SOURCES (around the rows) — main b9ee05807 source and the 0.7.3 binary.",
    "- <verdict>, <asserts>, <namesakes>: all three printed by the 0.7.3 binary on a two-file Python repo with one new function and one new test: <verdict v=\"warn\" tests=\"1\" untested=\"0\" next=\"--test-gate\"/>, <namesakes new_fns=\"1\" n=\"0\" expected=\"0.0\" …>, <asserts judged=\"1\" strong=\"0\" weak=\"1\" … base_below=\"0.00\" base_n=\"1\">. src/qdassertladder.h: grades strong / weak / mock-only / trivial / none, \"never a row, never counted and never gating\"; JS/TS it()/test() blocks are anonymous and not graded. src/qdnamesake.h: \"It never makes a row\"; the chance control expected=. CHANGELOG [0.7.3]: \"Report-only, never gating: <asserts> … <namesakes> …\".",
    "- coupling: CHANGELOG [0.7.3] \"coupling prints one row, a new import cycle between two areas, and never gates\"; \"none of the 998 such rows in 342 merged pull requests led to a change\".",
    "- tangle per language: src/tanglelang.h kTangleLangs — TangleGate::Gates for C++, Python, TypeScript, Go, Rust, ObjC, JavaScript, Java, C#, C; TangleGate::Minor for Swift, Bash, Ruby, PHP, Lua, Elixir, Dart, Kotlin, GDScript, Clojure, Zig (and opt-in SystemVerilog); NotApplicable for Markdown, JSON, TOML, YAML, Proto, Smali. CHANGELOG [0.7.3]: \"A tangle row that would gate is sev=\\\"minor\\\" in eleven languages (Swift, Kotlin, Dart, PHP, Ruby, Bash, GDScript, Elixir, Clojure, Lua, Zig)\".",
    "- super-linear: src/looplang.h kLoopLangs (cpp, py, rs, ts); looplang_cpp.h ReportOnly, the others Off; --help --quality-off \"super-linear:<lang> (cpp, c, py, ts, js, rs)\".",
    "- <asserts> frameworks: src/qdassertladder.h kTable (ASSERT_EQ / CHECK_EQ, assertEqual, testify assert/require, t.Errorf, XCTAssert*, assertEquals, Assert.AreEqual / Should(), assert_eq …).",
    "- Verbs, --help=all on the 0.7.3 binary: --quality-kinds \"run only the named kinds\"; --quality-off \"the super-linear kind's kill switch\"; --quality-ack \"the ratchet: accept findings at today's size\"; --quality-baseline \"snapshot every kind's findings today as the floor\"; --clones \"token-normalized duplicate bodies\"; --hotspots \"complexity times recent git churn\"; --dmm \"score a change as ONE number in [0,1]\"; --test-gate. CHANGELOG [0.7.3]: --quality-delta=BASE.. (#1064), --clones on qd's 18-token floor with cochange=, --hotspots sibling rankings, --metrics dens= (seen in the 0.7.3 binary's --metrics output).",
  ]);
}

/* ── S11b · the quality panel ───────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// --quality-panel: the single command for \"is this code actually rotten?\"", CYAN);
  title(s, "--quality-panel: six evidence families, counted — never blended", { size: 28 });
  const fams = [
    ["structural",  "shape: complexity, size, nesting, params, readability rank", "--metrics"],
    ["lexical",     "identifier text: the naming rules", "--lint  --naming-consistency"],
    ["confusion",   "syntax: the atoms-of-confusion rules", "--lint"],
    ["historical",  "git change frequency, measured PER FILE", "--hotspots"],
    ["colocation",  "how much you must READ outside this file", "--context-ratio"],
    ["state",       "this function's OWN BODY touching non-local mutable state", "--nonlocal-state"],
  ];
  let y = 1.8;
  for (const [n, what, flag] of fams){
    row(s, y, 0.6, [
      { t: n,    w: 1.75, color: CYAN, bold: true, mono: true, size: 12 },
      { t: what, w: 6.4,  color: TEXT, size: 11.5 },
      { t: flag, w: 3.5,  color: MUTED, size: 10.5, mono: true },
    ]);
    y += 0.68;
  }
  card(s, MX, 5.9, 5.95, 0.85, CARD2);
  s.addText([
    { text: "Ranked by the COUNT of distinct families that fire", options: { color: TEXT, bold: true } },
    { text: " — never a weighted composite, because a composite lets one loud family impersonate six.", options: { color: MUTED } },
  ], { x: MX+0.22, y: 6.0, w: 5.5, h: 0.65, fontFace: SANS, fontSize: 11, valign: "middle", margin: 0 });
  card(s, 6.75, 5.9, 5.85, 0.85);
  s.addText([
    { text: "4 of 6", options: { color: AMBER, bold: true, fontSize: 16 } },
    { text: "  is what the strict preset counts — the verb says so itself, families=\"6\" enabled_n=\"4\". Two families did not clear the stability ladder.", options: { color: MUTED, fontSize: 11 } },
  ], { x: 6.97, y: 6.0, w: 5.4, h: 0.65, fontFace: SANS, valign: "middle", margin: 0 });
  foot(s, "--quality-panel[=strict|default|lenient] ranks code as it is; --quality-delta (16 kinds) asks what MY change made worse");
}

/* ── S11d · three complexity measures ───────────────────────────────────── */
{
  // Every number on this slide and the next two is ripwire's own --metrics output (cx= ccx= tangle= nest= loc= steer= locals=)
  // on the tree named in the notes; the illustrative row is labelled as one on the slide. A value over its bar is amber.
  const s = p.addSlide(); bg(s);
  kicker(s, "// three complexity measures, three different questions", CYAN);
  title(s, "Cyclomatic, cognitive, tangle: each sees what the others miss", { size: 28 });
  const defs = [
    ["cyclomatic  cx", "How many paths?", "+1 per branch. Nesting is ignored, so a flat 90-case switch scores like 90 nested ifs.", "bar: over 10 (McCabe)"],
    ["cognitive  ccx", "How hard is it to follow?", "+1 per break in the flow, plus 1 per level of nesting it sits at. A switch counts once.", "bar: over 15 (SonarSource)"],
    ["tangle", "How much must you carry, and how far?", "(nesting past 3 + deep-line %/5 + steering locals per 100 lines) × log2(lines / 50).", "bar: 6 or more"],
  ];
  const GAP = 0.14, dw = (W - 2*MX - 2*GAP) / 3;
  defs.forEach(([n, q, how, bar], i) => {
    const x = MX + i * (dw + GAP);
    card(s, x, 1.6, dw, 1.22, i === 2 ? CARD2 : CARD);
    s.addText(n,   { x: x+0.18, y: 1.66, w: dw-0.36, h: 0.28, fontFace: MONO, fontSize: 12.5, bold: true, color: i === 2 ? AMBER : CYAN, margin: 0 });
    s.addText(q,   { x: x+0.18, y: 1.94, w: dw-0.36, h: 0.26, fontFace: SANS, fontSize: 11.5, bold: true, color: TEXT, margin: 0 });
    s.addText(how, { x: x+0.18, y: 2.2,  w: dw-0.36, h: 0.4,  fontFace: SANS, fontSize: 9.5, color: MUTED, valign: "top", margin: 0 });
    s.addText(bar, { x: x+0.18, y: 2.56, w: dw-0.36, h: 0.22, fontFace: MONO, fontSize: 9, color: MUTED, margin: 0 });
  });
  const num = (v, bar) => ({ t: String(v), w: 0.72, mono: true, size: 13, bold: v > bar, align: "center", color: v > bar ? AMBER : MUTED });
  const fn  = (name, where) => [
    { text: name + "\n", options: { color: CYAN, bold: true, fontSize: 10.5, fontFace: MONO } },
    { text: where, options: { color: MUTED, fontSize: 8.5, fontFace: SANS } },
  ];
  const hy = 2.96;
  const heads = [["function", 3.45, "left"], ["shape", 3.1, "left"], ["cx", 0.72, "center"], ["ccx", 0.72, "center"], ["tangle", 0.72, "center"], ["which one fires", 2.5, "left"]];
  let hx = MX + 0.18;
  for (const [t, w, align] of heads){
    s.addText(t, { x: hx, y: hy, w, h: 0.24, fontFace: MONO, fontSize: 9.5, color: MUTED, align, margin: 0 });
    hx += w + 0.12;
  }
  const rows = [
    [fn("PhysicalOperatorToString", "duckdb · common/enums/physical_operator_type.cpp"), "a 185-line flat switch: one case per operator name", 91, 1, 0, "only cx: a lookup table, not a risk", MUTED],
    [fn("FileSetStore::forEach", "ripwire · src/infra/fileSetStore.h"), "a 44-line bit-set walk, loops nested 5 deep", 10, 28, 0, "only ccx: deep, but one screen long", MUTED],
    [fn("rw::ingest", "ripwire · src/ingest.cpp"), "a 348-line pipeline of named steps, nesting 3", 37, 50, 0, "cx and ccx rank this one worse…", MUTED],
    [fn("FilterCombiner::GenerateFilters", "duckdb · optimizer/filter_combiner.cpp"), "103 lines, loops 4 deep, bounds and flags carried out of the inner loop", 25, 44, 9.4, "…tangle ranks this one first", TEXT],
    [fn("renderReport  (illustrative)", "written for this slide, measured by the same binary"), "113 lines, nesting 2, 7 int/bool flags set early and read 19-91 lines later", 10, 10, 7.3, "only tangle: the flags no branch count sees", AMBER],
  ];
  let y = 3.24;
  for (const [f, shape, cx, ccx, tg, verdict, vc] of rows){
    row(s, y, 0.62, [
      { t: f, w: 3.45 },
      { t: shape, w: 3.1, size: 10, color: TEXT },
      num(cx, 10), num(ccx, 15), num(tg, 5.99),
      { t: verdict, w: 2.5, size: 10, color: vc, italic: vc === MUTED },
    ]);
    y += 0.68;
  }
  foot(s, "--metrics: cx= ccx= on every function row, tangle= when nonzero · --quality-delta gates a new function at tangle 6 or more");
  notes(s, [
    "SOURCES — every figure is ripwire --metrics output: cx= (cyclomatic), ccx= (cognitive), tangle=, nest=, loc=, steer=, locals= on the function's <s> row.",
    "- Binary: ripwire built from main 745bcf133 (2026-12-28; no change to the C/C++ metric walk between it and main cff13912c). Command: ripwire --no-cache --metrics --top-k=1000000 <root>.",
    "- ripwire rows: the ripwire tree at main cff13912c (2026-12-31), root = the repository.",
    "- duckdb rows: github.com/duckdb/duckdb at 84c19397 (2026-12-15), root = its src/ directory.",
    "ROW BY ROW (cx / ccx / tangle; nest; loc)",
    "- duckdb PhysicalOperatorToString: 91 / 1 / 0; nest 1; 185 lines. A switch over PhysicalOperatorType returning one string per case.",
    "- ripwire FileSetStore::forEach: 10 / 28 / 0; nest 5; 44 lines. Tangle is 0 at 50 lines or fewer by construction: no length to amplify.",
    "- ripwire rw::ingest: 37 / 50 / 0; nest 3; 348 lines; 67 callees. Crawl, cache load, parse pool, then dedup / assignFields / assignSymbols / emitReferences / emitBindings in order.",
    "- duckdb FilterCombiner::GenerateFilters: 25 / 44 / 9.4; nest 5; 103 lines; 31 deep lines; 1 steering local. lower_index / upper_index / lower_inclusive / upper_inclusive are set inside the innermost loop and read after it.",
    "- renderReport (illustrative, labelled on the slide): 10 / 10 / 7.3; nest 2; 113 lines; steer 7; locals 7. Source in the notes of the slide after next.",
    "BARS — cx: McCabe's 10 (ripwire gates no cx bar). ccx: 15, ripwire's kCcxBar in src/quality.h, the SonarSource default. tangle: 6, kTangleBar10 in src/model.h.",
    "TANGLE FORMULA — src/model.h, the QD-TANGLE SCORE comment: T = max(0, nest - 3) + 20 * deep / loc + 100 * steer / loc; S = T * max(0, log2(loc / 50)); capped at the worst top-level block's score + 2 per local that crosses blocks. A steering local is a local of a primitive written type (bool/int/size_t/char…; never auto, never const), written again after its declaration and read in a branch condition 10 or more statements after its last write.",
    "WHAT IS NOT CLAIMED: no real function in either tree is tangle 6+ while under both other bars — every tangle-6 function measured there has ccx 32 or more. The pure case is shown with a labelled illustrative function for that reason; on real code tangle's job is the ranking (rows 3 and 4).",
  ]);
}

/* ── S11e · long is not the problem ─────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// length amplifies tangle; it never stands alone", AMBER);
  title(s, "Long is not the problem. Long and tangled is.", { size: 32 });
  const CW = (W - 2*MX - 0.2) / 2;
  const sides = [
    { x: MX, color: GREEN, tag: "duckdb · storage/single_file_block_manager.cpp", name: "SingleFileBlockManager::CreateNewDatabase",
      line: "111 lines that read top to bottom: open the file, set the storage version, build the header, derive the key, write header 1, write header 2, sync.",
      stats: [["111", "lines"], ["10", "cx"], ["11", "ccx"], ["2", "nest"], ["0", "steering"], ["0", "tangle"]],
      code: [
        "handle = DatabaseHandle::Open(context, db, path, ...);",
        "options.version_number = GetVersionNumber();",
        "MainHeader main_header = ConstructMainHeader(...);",
        "if (encryption_enabled) { ... }",
        "StoreDBIdentifier(main_header, options.db_identifier);",
        "ChecksumAndWrite(context, header_buffer, 0, true);",
        "...  header 1, then header 2: ChecksumAndWrite(...) x2",
        "handle->Sync();",
      ],
      why: "Each step is local: you can read one without holding the others. encryption_enabled is tested five times, but it is set once and never rewritten, so it steers nothing." },
    { x: MX + CW + 0.2, color: RED, tag: "ripwire · src/resolveworker.h — our own worst", name: "ResolveWorker::resolveRange",
      line: "2,035 lines resolving each call to its definition. One loop body carries the decision in 27 steering locals.",
      stats: [["2,035", "lines"], ["756", "cx"], ["1,268", "ccx"], ["8", "nest"], ["27", "steering"], ["56.1", "tangle"]],
      code: [
        "bool scipPinned = false;",
        "bool bindingPinned = false;",
        "bool narrowed = false;       bool macroBound = false;",
        "bool ifaceImpl = false;",
        "bool nameOnly = rustPathHedge;",
        "...  each rewritten after its declaration, then tested",
        "     in a branch 10+ statements after its last write",
      ],
      why: "173 locals, 27 of them steering: rewritten after the declaration, then tested in a branch 10+ statements after the last write. The names are good; the count and the distance are what you have to hold in your head." },
  ];
  for (const sd of sides){
    card(s, sd.x, 1.62, CW, 5.22);
    s.addShape("rect", { x: sd.x, y: 1.62, w: 0.07, h: 5.22, fill: { color: sd.color }, line: { color: sd.color, width: 0 } });
    s.addText(sd.tag,  { x: sd.x+0.25, y: 1.72, w: CW-0.4, h: 0.24, fontFace: MONO, fontSize: 9, color: MUTED, margin: 0 });
    s.addText(sd.name, { x: sd.x+0.25, y: 1.96, w: CW-0.4, h: 0.32, fontFace: MONO, fontSize: 13.5, bold: true, color: sd.color, margin: 0 });
    s.addText(sd.line, { x: sd.x+0.25, y: 2.3,  w: CW-0.4, h: 0.5,  fontFace: SANS, fontSize: 10.5, color: TEXT, valign: "top", margin: 0 });
    const sw = (CW - 0.5) / sd.stats.length;
    sd.stats.forEach(([big, lab], i) => {
      const last = i === sd.stats.length - 1;
      s.addText(big, { x: sd.x+0.25+i*sw, y: 2.86, w: sw, h: 0.42, fontFace: SANS, fontSize: last ? 22 : 17, bold: true, color: last ? sd.color : TEXT, align: "center", valign: "bottom", margin: 0 });
      s.addText(lab, { x: sd.x+0.25+i*sw, y: 3.28, w: sw, h: 0.22, fontFace: MONO, fontSize: 9, color: MUTED, align: "center", margin: 0 });
    });
    card(s, sd.x+0.25, 3.62, CW-0.5, 2.02, BG);
    s.addText(sd.code.join("\n"), { x: sd.x+0.38, y: 3.74, w: CW-0.76, h: 1.82, fontFace: MONO, fontSize: 9.5, color: TEXT, valign: "top", margin: 0, lineSpacingMultiple: 1.3 });
    s.addText(sd.why, { x: sd.x+0.25, y: 5.74, w: CW-0.4, h: 1.0, fontFace: SANS, fontSize: 10.5, color: MUTED, valign: "top", margin: 0 });
  }
  foot(s, "both sides are long, and only one is a problem · tangle = T × log2(lines / 50): length multiplies the tangle, and zero tangle stays zero");
  notes(s, [
    "SOURCES — ripwire --metrics rows (same binary and command as the previous slide's notes).",
    "- duckdb 84c19397, root src/: SingleFileBlockManager::CreateNewDatabase cx=10 ccx=11 nest=2 loc=111 locals=6 out=33, no steer=, no tangle= (0). The code lines on the card are abridged from its body; '...' marks the cuts. encryption_enabled: one auto declaration, then five if conditions read it.",
    "- ripwire main cff13912c (2026-12-31): ResolveWorker::resolveRange cx=756 ccx=1268 nest=8 loc=2035 locals=173 steer=27 deep=558 tangle=56.1 tangle_raw=63.2 (the block cap lowered it). The highest tangle of any function in ripwire's src/. The declarations on the card are copied from its body, several per line, in source order (lines 1911 to 3015). Each is rewritten after its declaration and later read in a branch condition far from its last write: macroBound, for one, is set at line 2152 and tested in an if condition at line 2945.",
    "- encryption_enabled: declared with auto from options and never assigned again, so it is not a steering local (a steering local is written again after its declaration).",
    "WHY THIS PAIR: the motivating case for tangle is the right-hand shape, a 1000-line function with about 50 weakly named primitive locals. Length alone is not what hurts; length times tangle is. tangle encodes exactly that: S = T × log2(loc / 50), so a long body of named steps (T = 0) scores 0 at any length, and a short nested helper (loc ≤ 50) scores 0 at any depth.",
    "README.md, the nest= section, keeps the same distinction in its own table: humps= / deep= separate a long blocked-sequential body from a tangle that holds depth for hundreds of lines.",
  ]);
}

/* ── S11f · the case only tangle sees ───────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// the flags no branch count sees, and the fix it names", AMBER);
  title(s, "cx 10, ccx 10, and still a trap: --quality-delta gates it", { size: 30 });
  const LW = 5.55;
  card(s, MX, 1.62, LW, 5.22, BG);
  s.addText("ILLUSTRATIVE: written for this slide, not taken from any project", { x: MX+0.2, y: 1.7, w: LW-0.4, h: 0.24, fontFace: MONO, fontSize: 8.5, color: AMBER, margin: 0 });
  const code = [
    [" 9", "void renderReport( const std::vector<Row>& rows, int mode )", TEXT],
    ["11", "    bool f = false;  bool g = false;  bool e = true;", AMBER],
    ["14", "    bool h = false;  bool k = false;  int n = 0;  int d = 0;", AMBER],
    ["19", "    for( const Row& r : rows )", TEXT],
    ["21", "    {   n += r.size;  if( r.kind == 1 ) f = true;", TEXT],
    ["23", "        e = false;  }", TEXT],
    ["25", "    d = mode;  g = mode == 1;  h = mode > 2;", TEXT],
    ["28", "    k = rows.size() > 50;", AMBER],
    ["", "    ...  11 unrelated statements  ...", MUTED],
    ["41", "    if( f ) emit( \"f\" );", AMBER],
    ["", "    ...  11 more, if( n == 0 ), 11 more, if( g )  ...", MUTED],
    ["", "    ...  if( e ),  if( d == 3 ),  if( h ), 11 apart  ...", MUTED],
    ["", "    ...  11 more  ...", MUTED],
    ["119", "    if( k ) emit( \"k\" );", AMBER],
  ];
  // one text box per line: LibreOffice ignores line spacing on a run array, so the rows are placed explicitly
  code.forEach(([ln, t, c], i) => {
    s.addText(ln.padStart(3) + "  " + t, { x: MX+0.2, y: 2.04 + i * 0.255, w: LW-0.4, h: 0.25, fontFace: MONO, fontSize: 9.5, color: c, valign: "middle", margin: 0 });
  });
  s.addText("Seven flags are set at the top and tested one by one down a 113-line body. Every branch is shallow, so cx and ccx see a simple function. The reader has to carry all seven values to line 119.",
    { x: MX+0.2, y: 5.82, w: LW-0.4, h: 0.95, fontFace: SANS, fontSize: 10.5, color: MUTED, valign: "top", margin: 0 });

  const RX = MX + LW + 0.2, RW = W - MX - RX;
  card(s, RX, 1.62, RW, 1.08);
  [["cx", "10", MUTED], ["ccx", "10", MUTED], ["nest", "2", MUTED], ["steering", "7", AMBER], ["tangle", "7.3", AMBER]].forEach(([lab, big, c], i) => {
    const sw = (RW - 0.3) / 5;
    s.addText(big, { x: RX+0.15+i*sw, y: 1.68, w: sw, h: 0.56, fontFace: SANS, fontSize: 24, bold: true, color: c, align: "center", valign: "bottom", margin: 0 });
    s.addText(lab, { x: RX+0.15+i*sw, y: 2.26, w: sw, h: 0.3, fontFace: MONO, fontSize: 10, color: MUTED, align: "center", margin: 0 });
  });
  card(s, RX, 2.86, RW, 2.2, CARD2);
  s.addText("$ ripwire --quality-delta        exit 2", { x: RX+0.22, y: 2.96, w: RW-0.44, h: 0.28, fontFace: MONO, fontSize: 10.5, bold: true, color: CYAN, margin: 0 });
  s.addText([
    { text: "gating: 1 gating finding(s), 1 of them a tangled new function (tangle 6.0 or more)\n\n", options: { color: TEXT } },
    { text: "<r kind=\"tangle\" sym=\"renderReport\" was=\"0.0\" now=\"7.3\" bar=\"6\"\n", options: { color: TEXT } },
    { text: "   why=\"nest 2, steer 7, cross 7, 113 lines\"\n", options: { color: AMBER } },
    { text: "   fix=\"split the step that sets k (L28) from the branch\n        that reads it (L119), or pass k to a named step\"\n", options: { color: GREEN } },
    { text: "   locals=\"f,n,g,e,d,h,+1\"/>", options: { color: MUTED } },
  ], { x: RX+0.22, y: 3.3, w: RW-0.44, h: 1.7, fontFace: MONO, fontSize: 9.5, valign: "top", margin: 0 });
  card(s, RX, 5.22, RW, 1.62);
  s.addText([
    { text: "cx and ccx count the branches; neither sees the data flowing between them. ", options: { color: TEXT, bold: true } },
    { text: "tangle counts the primitive locals that carry a decision from one block to a branch far away, and its fix names the write line and the read line.", options: { color: MUTED } },
  ], { x: RX+0.22, y: 5.32, w: RW-0.44, h: 1.42, fontFace: SANS, fontSize: 12, valign: "middle", margin: 0 });
  foot(s, "--quality-delta: exit 2 on a new function at tangle 6 or more · --metrics: tangle= and steer= on each row where they are nonzero");
  notes(s, [
    "SOURCE — the function is ILLUSTRATIVE, written for this deck; the slide says so. It is the smallest shape where tangle fires and cx and ccx do not, because no real function measured for the previous slides is tangle 6+ while under both other bars.",
    "- Measured with ripwire built from main 745bcf133 (2026-12-28; no change to the C/C++ metric walk between it and main cff13912c): --metrics row cx=10 ccx=10 loc=113 nest=2 steer=7 tangle=7.3 locals=7.",
    "- --quality-delta, run in a scratch git repository whose HEAD lacks the file (so the function is new): exit 2; stderr 'ripwire: --quality-delta gating: 1 gating finding(s), 1 of them a tangled new function (tangle 6.0 or more); first: tangle renderReport at src/report.cpp:9 (was=0.0 now=7.3)' — the slide drops the 'ripwire: --quality-delta ' prefix and the '; first: …' tail. The <r kind=\"tangle\"> row is quoted as printed, with line breaks added for width.",
    "- The code panel abridges the body: lines 30-118 are 77 calls line(0) … line(76) with one if( flag ) emit( \"flag\" ) after every eleventh, testing f, n == 0, g, e, d == 3, h, k in that order. The full file is 121 lines:",
    "  struct Row { int kind; int size; std::string name; }; void emit( const std::string& s ); void line( int i );",
    "  void renderReport( const std::vector<Row>& rows, int mode ) { bool f = false; bool g = false; bool e = true; bool h = false; bool k = false; int n = 0; int d = 0;",
    "  for( const Row& r : rows ) { n += r.size; if( r.kind == 1 ) f = true; e = false; } d = mode; g = mode == 1; h = mode > 2; k = rows.size() > 50;",
    "  then, for each of the seven conditions: eleven line( i ); calls followed by if( cond ) emit( \"cond\" ); — closing brace on line 121.",
    "- steer = 7 is every flag: each is written after its declaration and read in a branch condition 19 to 91 lines after its last write (f 22→41, n 21→54, g 26→67, e 23→80, d 25→93, h 27→106, k 28→119). cross = 7: each is written in one top-level block and read in a later one, so the block cap (worst block + 2 per crossing local) does not lower the score.",
  ]);
}

/* ── S9 · the tripwire ──────────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// the half no other tool ships", AMBER);
  title(s, "The tripwire: honesty as an output contract");
  const rules = [
    ["counts_floor=\"1\"", "call edges come from source text — dynamic dispatch adds no edge, so every count that cannot claim completeness is labelled a floor, in the output itself"],
    ["a zero is a measurement", "zero means none found, never none exists — and absent ≠ 0"],
    ["truncation is disclosed", "every cap, page seam and budget cut is named in the header before you read a row"],
    ["refusals teach", "a refused query names the flag, the problem, and a working example — never a bare error"],
  ];
  let y = 1.95;
  for (const [h2, b] of rules){
    card(s, MX, y, 7.6, 1.06);
    s.addText(h2, { x: MX+0.2, y: y+0.09, w: 7.2, h: 0.36, fontFace: MONO, fontSize: 13.5, bold: true, color: AMBER, margin: 0 });
    s.addText(b,  { x: MX+0.2, y: y+0.45, w: 7.2, h: 0.55, fontFace: SANS, fontSize: 11, color: MUTED, margin: 0 });
    y += 1.18;
  }
  card(s, 8.5, 1.95, 4.1, 3.1, CARD2);
  s.addText("$ ripwire . --callers=rankGraphTeleport", { x: 8.68, y: 2.1, w: 3.8, h: 0.3, fontFace: MONO, fontSize: 10, color: MUTED, margin: 0 });
  s.addText([
    { text: "<callers of=\"rankGraphTeleport\"\n  defs=\"1\" count=\"7\" ", options: { color: TEXT } },
    { text: "counts_floor=\"1\"", options: { color: AMBER, bold: true } },
    { text: ">\n<s t=\"fn\" n=\"getIndex\" .../>\n<s t=\"fn\" n=\"rankGraph\" .../>\n…\n</callers>", options: { color: TEXT } },
  ], { x: 8.68, y: 2.42, w: 3.8, h: 2.5, fontFace: MONO, fontSize: 10.5, valign: "top", margin: 0 });
  card(s, 8.5, 5.25, 4.1, 1.45);
  s.addText([
    { text: "The map grades itself before it answers. ", options: { color: TEXT, bold: true } },
    { text: "This repository's own src/: files=456 symbols=22843 edges=40881 ambiguous=3704 unresolved=3827 declined=51635.", options: { color: MUTED, fontFace: MONO } },   // re-measured: `ripwire ./src --no-cache` on main b9ee05807 (0.7.3 binary)
  ], { x: 8.68, y: 5.36, w: 3.8, h: 1.24, fontFace: SANS, fontSize: 10, margin: 0 });
  foot(s, "docs/EVALS.md §8 lists the numbers this project refuses to publish, each with its reason");
  notes(s, [
    "SOURCES (the tripwire)",
    "- The src/ census is re-derived, not remembered: `ripwire ./src --no-cache` on main b9ee05807 (2026-12-22, the 0.7.3 binary built from 8dd5aee9a; the src/ changes between the two are the --pack-task default only) prints files=456 symbols=22843 edges=40881 ambiguous=3704 unresolved=3827 declined=51635. `--callers=rankGraphTeleport` on the same tree: defs=\"1\" count=\"7\" counts_floor=\"1\", getIndex and rankGraph first (it now also carries set=\"floor\" why=\"degraded\"). `ripwire ./src` on main cd04d477e (2026-11-13) prints files=275 symbols=14424 edges=24953 ambiguous=2290 unresolved=3211 declined=36734 (warm and --no-cache identical). On main a5229aca it printed files=189 symbols=8020 edges=23968 ambiguous=8947 unresolved=1956 declined=7418 (warm and --no-cache identical). On main 40a1895b (2026-09-11) it read files=166 symbols=5778 edges=17150 ambiguous=7441 unresolved=1658 declined=4803. It read files=153 symbols=5122 edges=14182 ambiguous=5982 unresolved=1598 when the slide was written on 2026-09-06.",
    "- declined= is new in 0.6.0 — #136, merge commit d752d953: a call the resolver refused to guess at is now counted instead of vanishing. It belongs on this slide because it is the same contract the other three rules state.",
    "- The --callers example: `ripwire . --callers=rankGraphTeleport` answered defs=\"1\" count=\"6\" counts_floor=\"1\", with runEval and rankGraph as its first two rows, on main 40a1895b. On main a5229aca: defs=\"1\" count=\"7\" counts_floor=\"1\", with getIndex and rankGraph as its first two rows (a seventh caller, getIndex in src/mcpindex.h, joined since 40a1895b). Re-checked on main cd04d477e: still defs=\"1\" count=\"7\" counts_floor=\"1\", getIndex and rankGraph first.",
  ]);
}

/* ── S6b · the oracle round ─────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// round 9, 2026-08-09 (0.2.2) — scored against a third-party oracle", AMBER);
  title(s, "Graded by a compiler: zero silent misses (August 2026)", { size: 32 });
  card(s, MX, 1.72, 6.05, 2.45);
  s.addText("Both tools were scored against a scip-clang compiler-grade index of this repository — 68 answers, 34 blind-authored queries × --uses and --callers.",
    { x: MX+0.22, y: 1.85, w: 5.6, h: 0.72, fontFace: SANS, fontSize: 12, color: MUTED, margin: 0 });
  stat(s, "0", "true silent misses — pre-fix and post-fix alike. Every imperfect answer either carried a discriminating self-flag (amb=, defs>1, external=\"1\") or was an oracle-scope artifact where ripwire was right and the compiler could not see the file.",
    MX+0.22, 2.55, 5.6, GREEN, { bsize: 54, bh: 0.85, lsize: 10.5 });

  card(s, 7.0, 1.72, 5.6, 2.45, CARD2);
  s.addText("What a compiler-grade index costs", { x: 7.2, y: 1.85, w: 5.2, h: 0.32, fontFace: SANS, fontSize: 13, bold: true, color: TEXT, margin: 0 });
  const cost = [
    ["warm query", "49.8 ms", "3,760 ms", "~70×"],
    ["cold start",  "208 ms",  "8.7 s",    "~40×"],
    ["index build", "none",    "~8 min",   "—"],
    ["errors",      "0 / 101", "7 / 61",   "—"],
  ];
  let cy = 2.19;
  s.addText([{ text: "ripwire", options: { color: CYAN, bold: true } }, { text: "        Serena 1.6.2.dev0 (clangd 19.1.2)", options: { color: MUTED } }],
    { x: 8.5, y: cy, w: 3.95, h: 0.28, fontFace: SANS, fontSize: 10, margin: 0 });
  cy = 2.5;
  for (const [k, a, b, mult] of cost){
    s.addText(k,    { x: 7.2,  y: cy, w: 1.3,  h: 0.32, fontFace: SANS, fontSize: 11, color: MUTED, valign: "middle", margin: 0 });
    s.addText(a,    { x: 8.5,  y: cy, w: 1.15, h: 0.32, fontFace: MONO, fontSize: 11.5, bold: true, color: CYAN, valign: "middle", margin: 0 });
    s.addText(b,    { x: 9.75, y: cy, w: 1.35, h: 0.32, fontFace: MONO, fontSize: 11.5, color: TEXT, valign: "middle", margin: 0 });
    s.addText(mult, { x: 11.2, y: cy, w: 1.1,  h: 0.32, fontFace: MONO, fontSize: 11.5, color: AMBER, valign: "middle", margin: 0 });
    cy += 0.38;
  }

  card(s, MX, 4.32, 12.0, 1.35);
  s.addText([
    { text: "Read honestly in both directions. ", options: { color: TEXT, bold: true } },
    { text: "The LSP is more precise — site-level 0.929/0.941 against ripwire's 0.914/0.941 after the fix round, a gap of roughly 1.5 points with recall now equal. ripwire also pays ~7× the bytes per call, because its output carries self-describing legends. What it cannot do is answer a macro query at all — clangd's documentSymbol has no macro entries, which is 3 of its 7 errors — or start in less than eight minutes.", options: { color: MUTED } },
  ], { x: MX+0.25, y: 4.44, w: 11.55, h: 1.15, fontFace: SANS, fontSize: 11.5, valign: "middle", margin: 0 });

  card(s, MX, 5.78, 12.0, 1.05, CARD2);
  s.addText([
    { text: "The number that moved the wrong way, published with the rest: ", options: { color: AMBER, bold: true } },
    { text: "over-hedging rose 18.6% → 22.6% across the fix round. Closing loss buckets added self-flags faster than it removed imperfect answers. That direction is deliberate — calibrated to warn too often rather than too rarely — but it is a cost, and it is on the slide.", options: { color: MUTED } },
  ], { x: MX+0.25, y: 5.89, w: 11.55, h: 0.88, fontFace: SANS, fontSize: 11.5, valign: "middle", margin: 0 });
  foot(s, "bench/headtohead/r9-2026-08-09/RESULTS.md — C++ only, 34 scorable queries, one corpus (this repository)");
}

/* ── S6 · head-to-head, round 4 ─────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// 2026-08-06, before 0.3.0 — one harness, one machine, N = 60 paired", AMBER);
  title(s, "Head-to-head, round 4 (August 2026): five competitors, one table", { size: 27 });
  s.addChart("bar", [{
    name: "strict file@10",
    labels: ["ripwire --for", "codebase-memory-mcp 0.9.0", "repowise 0.37.0", "graphify 0.9.34",
             "aider repo-map 0.86.2", "codeseek 0.1.31 (idents)", "aider (no-persona control)", "codeseek (raw fallback)"],
    values: [58.3, 40.0, 33.3, 31.7, 20.0, 15.0, 10.0, 0.0],
  }], {
    x: MX, y: 1.72, w: 7.5, h: 4.55, barDir: "bar",
    chartColors: [CYAN, "3A4353", "3A4353", "3A4353", "3A4353", "3A4353", "3A4353", "3A4353"],
    showValue: true, dataLabelPosition: "outEnd", dataLabelFormatCode: '0.0"%"', dataLabelColor: TEXT, dataLabelFontSize: 10.5, dataLabelFontFace: SANS,
    catAxisLabelColor: TEXT, catAxisLabelFontSize: 10, catAxisLabelFontFace: SANS,
    valAxisLabelColor: MUTED, valAxisLabelFontSize: 9, valAxisMaxVal: 70, valAxisMinVal: 0,
    valGridLine: { color: "232D3D", size: 0.5 }, catGridLine: { style: "none" },
    showLegend: false, showTitle: false, plotArea: { fill: { color: BG } }, chartArea: { fill: { color: BG }, border: { color: BG } },
    barGapWidthPct: 40,
  });
  card(s, 8.4, 1.72, 4.2, 1.55);
  stat(s, "1.46×", "the margin over the best competitor — 58.3% against 40.0% strict file@10", 8.5, 1.85, 4.0, CYAN, { bsize: 40, bh: 0.8, lsize: 10.5 });
  card(s, 8.4, 3.4, 4.2, 1.62);
  s.addText([
    { text: "And the index it was measured with\n", options: { color: TEXT, bold: true, fontSize: 12 } },
    { text: "ripwire 0.31 s · codebase-memory-mcp 1.24 s · codeseek 3.37 s · graphify 7.82 s · repowise 34.0 s, whose worst single index was ", options: { color: MUTED, fontSize: 10.5 } },
    { text: "352 s", options: { color: AMBER, bold: true, fontSize: 10.5 } },
    { text: ". Cold, nothing to an answer: 0.213 s.", options: { color: MUTED, fontSize: 10.5 } },
  ], { x: 8.55, y: 3.52, w: 3.9, h: 1.44, fontFace: SANS, valign: "top", margin: 0 });
  card(s, 8.4, 5.15, 4.2, 1.55);
  s.addText([
    { text: "What re-running cost us, published: ", options: { color: TEXT, bold: true, fontSize: 10.5 } },
    { text: "aider moved 18.3% → 20.0% on its own tie-break nondeterminism, and we printed the higher number. Paired, ripwire loses 2 instances to codebase-memory-mcp, 2 to repowise, and 1 each to graphify, aider and the aider control.", options: { color: MUTED, fontSize: 10.5 } },
  ], { x: 8.55, y: 5.27, w: 3.9, h: 1.38, fontFace: SANS, valign: "top", margin: 0 });
  foot(s, "bench/headtohead/r4-2026-08-06/ — harness, JSONL and recipe committed; replaces the two non-comparable tables r1 and r2 needed · measured 2026-08-08, BEFORE 0.6.0's speedups: timings not re-measured");
  notes(s, [
    "SOURCES (head-to-head, round 4)",
    "- The timing caveat in the footer is the README's own, added by #141 (merge commit d8e788b1, 2026-09-11) beside both round-4 tables. README.md on main 40a1895b: “Measured 2026-08-08, before the performance work that ships in 0.6.0. ripwire has become faster since — llvm-project's cold parse (182,555 files) fell from 194.1 s to 155.6 s of CPU, and --pack-task on a Go repository from 8.13 s to 5.88 s — but these timing columns have not been re-measured.”",
    "- It changes no number in the table: the strict file@10 bars and the 1.46x margin are accuracy, not timing, and were never re-measured either. The index-cost card (0.31 s / 1.24 s / 3.37 s / 7.82 s / 34.0 s) is a timing column, so the caveat covers it too.",
  ]);
}

/* ── S6d · r10, the graph-database context server ───────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// round 10, 2026-08-22, before 0.4.0 — 48 paired questions, zero exclusions", AMBER);
  title(s, "Against a graph-database context server: 27–7–14 (August 2026)", { size: 28 });

  // This slide's table stops at TW so it never runs underneath the cards on its right.
  const TW = 7.85;
  const nrow = (ry, h, cols, fill) => { row(s, ry, h, cols, { w: TW, fill }); };
  const CW = [2.45, 0.45, 0.85, 0.9, 0.55, 1.45];
  const splits = [
    ["symbol lookup",         12, 6, 2, 4, "1.35×", AMBER],
    ["conceptual search",     15, 8, 1, 6, "1.23×", AMBER],
    ["callers / blast radius",12, 7, 2, 3, "0.39×", GREEN],
    ["task orientation",       9, 6, 2, 1, "0.06×", GREEN],
  ];
  nrow(1.66, 0.34, [
    { t: "class",      w: CW[0], color: MUTED, size: 9.5, bold: true },
    { t: "n",          w: CW[1], color: MUTED, size: 9.5, bold: true, align: "right" },
    { t: "ripwire",    w: CW[2], color: MUTED, size: 9.5, bold: true, align: "right" },
    { t: "GitNexus",   w: CW[3], color: MUTED, size: 9.5, bold: true, align: "right" },
    { t: "tie",        w: CW[4], color: MUTED, size: 9.5, bold: true, align: "right" },
    { t: "bytes ÷ it", w: CW[5], color: MUTED, size: 9.5, bold: true, align: "right" },
  ], BG);
  let y = 2.04;
  for (const [name, n, w, l, tie, ratio, rc] of splits){
    nrow(y, 0.42, [
      { t: name,        w: CW[0], color: TEXT,  size: 10.5 },
      { t: String(n),   w: CW[1], color: MUTED, size: 10.5, mono: true, align: "right" },
      { t: String(w),   w: CW[2], color: CYAN,  size: 11, mono: true, bold: true, align: "right" },
      { t: String(l),   w: CW[3], color: TEXT,  size: 11, mono: true, align: "right" },
      { t: String(tie), w: CW[4], color: MUTED, size: 11, mono: true, align: "right" },
      { t: ratio,       w: CW[5], color: rc,    size: 11, mono: true, bold: true, align: "right" },
    ]);
    y += 0.47;
  }
  nrow(y, 0.44, [
    { t: "all 48",  w: CW[0], color: TEXT,  size: 11, bold: true },
    { t: "48",      w: CW[1], color: MUTED, size: 11, mono: true, align: "right" },
    { t: "27",      w: CW[2], color: CYAN,  size: 12.5, mono: true, bold: true, align: "right" },
    { t: "7",       w: CW[3], color: TEXT,  size: 12.5, mono: true, bold: true, align: "right" },
    { t: "14",      w: CW[4], color: MUTED, size: 12.5, mono: true, align: "right" },
    { t: "0.159×",  w: CW[5], color: GREEN, size: 12.5, mono: true, bold: true, align: "right" },
  ], CARD2);

  card(s, 8.65, 1.66, 3.96, 1.72);
  s.addText("The cost of the whole sweep", { x: 8.85, y: 1.76, w: 3.6, h: 0.3, fontFace: SANS, fontSize: 12.5, bold: true, color: TEXT, margin: 0 });
  s.addText([
    { text: "309,348 B", options: { color: CYAN, bold: true, fontSize: 13 } },
    { text: " against ", options: { color: MUTED, fontSize: 11 } },
    { text: "1,945,231 B", options: { color: TEXT, fontSize: 11 } },
    { text: ". Warm median 197 ms against 1,082 ms. Index 0.25–0.45 s / 6.6–16.5 MB against 23–52 s / 391–623 MB — written into the repository, not $TMPDIR.", options: { color: MUTED, fontSize: 10.5 } },
  ], { x: 8.85, y: 2.10, w: 3.6, h: 1.2, fontFace: SANS, valign: "top", margin: 0 });

  card(s, 8.65, 3.48, 3.96, 0.88, CARD2);
  s.addText([
    { text: "What it does better: ", options: { color: AMBER, bold: true } },
    { text: "compact one-hop context at 0.7–1.0 KB, a depth-LABELLED blast radius, per-stage timing on every query, and two-command onboarding into eight agents.", options: { color: MUTED } },
  ], { x: 8.85, y: 3.56, w: 3.6, h: 0.72, fontFace: SANS, fontSize: 9.5, valign: "middle", margin: 0 });

  card(s, 8.65, 4.4, 3.96, 2.3, CARD2);
  s.addText("Failure modes, both directions", { x: 8.85, y: 4.52, w: 3.6, h: 0.3, fontFace: SANS, fontSize: 12.5, bold: true, color: TEXT, margin: 0 });
  const fails = [
    ["needed a 2nd call", "0", "8/48"],
    ["empty radius, real callers", "0", "1"],
    ["malformed through a pipe", "0", "7/48"],
  ];
  let fy = 4.88;
  for (const [k, a, b] of fails){
    s.addText(k, { x: 8.85, y: fy, w: 2.2, h: 0.5, fontFace: SANS, fontSize: 9.5, color: MUTED, valign: "middle", margin: 0 });
    s.addText(a, { x: 11.1, y: fy, w: 0.45, h: 0.5, fontFace: MONO, fontSize: 11, bold: true, color: CYAN, valign: "middle", align: "right", margin: 0 });
    s.addText(b, { x: 11.62, y: fy, w: 0.8, h: 0.5, fontFace: MONO, fontSize: 11, color: TEXT, valign: "middle", align: "right", margin: 0 });
    fy += 0.5;
  }
  s.addText("The published numbers use the file-redirected form — the configuration favourable to it.",
    { x: 8.85, y: 6.32, w: 3.6, h: 0.32, fontFace: SANS, fontSize: 8.5, italic: true, color: MUTED, margin: 0 });

  card(s, MX, 4.4, 7.85, 2.3);
  s.addText([
    { text: "Its seven wins are named one by one, and its first-pass numbers do not exist. ", options: { color: AMBER, bold: true } },
    { text: "Four are cost losses on an answer ripwire gets right — a by-name lookup it serves in ~1 KB where ripwire spends 3× to also hand back the body. Three are ranking misses on webpack, and two of those share one unfixed mechanism: a symbol whose NAME matches the query beats the implementation that carries it in its body. Under the improve-first rule the round's FIRST pass was never published — its product was a loss list, and what is on this slide is the state after that list was worked. One of those fixes met its pre-registered band and was reverted anyway for failing a separate standing requirement; ", options: { color: MUTED } },
    { text: "the loss it would have fixed is still counted against us above.", options: { color: TEXT, bold: true } },
  ], { x: MX+0.22, y: 4.52, w: 7.4, h: 2.06, fontFace: SANS, fontSize: 10.5, valign: "middle", margin: 0 });
  foot(s, "docs/EVALS.md §2 — GitNexus 1.6.9 (npm latest at 2026-08-22) vs ripwire at 7eb638e; django, webpack and this repository, all tree-hash verified clean · ratios are on class TOTALS, the medians form is printed there too because the two disagree");
}

/* ── S6c · the rounds ledger ────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// the rule: numbers are held back until the loss list is worked", AMBER);
  title(s, "Every head-to-head round, and the ones that went against us", { size: 28 });   // 32 wrapped onto the first row
  const rounds = [
    ["r1", "2026-07-13/14", "Aider repo-map · codebase-memory-mcp · graphify", "superseded by r4", MUTED],
    ["r2", "2026-08-03",    "repowise · codeseek",                             "superseded by r4", MUTED],
    ["r3", "2026-08-03",    "headroom — a compression layer, so a different instrument", "passed code through byte-identical", TEXT],
    ["r4", "2026-08-06/08", "all five competitors, one harness, one day",       "its own slide, two back", CYAN],
    ["r6", "2026-08-04/05", "agent-in-the-loop: the Codex CLI pilot",           "localization parity; +80% tokens, classified", TEXT],
    ["r7", "2026-08-08",    "CodeGraph, loss-first — we looked for our losses", "fix REJECTED by its own preregistered band", RED],
    ["r8", "2026-08-08",    "aider again, at equal token budget",               "loss questions traced to one root cause", TEXT],
    ["r9", "2026-08-09",    "Serena / scip-clang oracle",                       "0 silent misses; the fix list it produced", CYAN],
    ["r10","2026-08-22",    "GitNexus 1.6.9 — a graph-database context server", "27-7-14 — the previous slide", CYAN],
    ["0.7.0","2026-11-22",  "codegraph · cbm · graphify · graft · crg, 213 held-out tasks", "126 complete against 68 — its own slide; harness not yet in-repo", CYAN],
  ];
  let y = 1.66;
  for (const [r, when, what, outcome, c] of rounds){
    row(s, y, 0.42, [
      { t: r,       w: 0.5,  mono: true, bold: true, color: c, size: r.length > 3 ? 10 : 12.5 },
      { t: when,    w: 1.35, mono: true, color: MUTED, size: 10.5 },
      { t: what,    w: 5.3,  color: TEXT, size: 11.5 },
      { t: outcome, w: 4.3,  color: c === MUTED ? MUTED : c, size: r.length > 3 ? 10 : 11, italic: c === MUTED },
    ]);
    y += 0.46;
  }
  card(s, MX, 6.32, 12.09, 0.62, CARD2);
  s.addText([
    { text: "r7 in full, because it is the point: ", options: { color: AMBER, bold: true } },
    { text: "the fix was built, gated green, measured — predicted 12/22 against a pre-registered band of 10–14, measured 5/22 — and reverted rather than tuned. Published as a negative in docs/EVALS.md §7.", options: { color: MUTED } },
  ], { x: MX+0.25, y: 6.41, w: 11.6, h: 0.46, fontFace: SANS, fontSize: 11, valign: "middle", margin: 0 });
  foot(s, "bench/headtohead/ (r1–r4, r9) · bench/r7/ · bench/r8/ · r10: docs/EVALS.md §2 · 0.7.0: §2b · r5 left no record, so it is not listed");
}

/* ── S5f · 0.6.0: the scale rung ────────────────────────────────────────── */
{
  // Three defects that were measured on llvm-project, then a bar per corpus for the one no standard corpus
  // showed, then — on the right, kept to ONE callout — why that corpus, with every item verified in the notes.
  const s = p.addSlide(); bg(s);
  // The one kicker drawn larger than kicker() draws it: the file count is this slide's claim, so it reads first.
  s.addText([
    { text: "// Rip'n Fast, at scale — llvm-project, " },
    { text: "182,555", options: { bold: true } },
    { text: " files, as the instrument" },
  ], { x: MX, y: 0.34, w: W-2*MX, h: 0.42, fontFace: MONO, fontSize: 18, color: CYAN, margin: 0 });
  title(s, "Three bugs found at llvm-project scale, fixed in 0.6.0", { size: 32 });
  const LW = 7.55;
  const found = [
    ["O(C²) child walks", CYAN,
     "An indexed ts_node_child( n, i ) loop re-walks the child list on every call, so wide, flat lists (comment runs, C/C++ include guards) go quadratic. #127 moved 24 walks to one cursor helper (18 arms red first at 11–125×); #130 moved 22 more (13–126×).",
     "194.1 → 155.6 s", "cold parse CPU, n = 1\n−19.9% · wall −25%"],
    ["the inheritance cone", CYAN,
     "Rebuilt on every still-ambiguous receiver-typed call: 86,667 cones for 2,984 distinct types, 143 s of a 154 s run. Each type's cone is now built once, and default maps are byte-identical on go and llvm-project.",
     "159.7 → 9.2 s", "warm --grep\ndefault map 248 s → 10 s"],
    ["the cache that evicted itself", AMBER,
     "One llvm root needs 1.76 GB of cache, and the 2 GB oldest-first sweep was evicting that root's own index. The sweep now pins the root you are working in, and two key builders that hashed one root with different seeds share one key.",
     "274 → 26 s", "a repeated --for, CPU"],
  ];
  let y = 1.72;
  for (const [name, c, what, big, lbl] of found){
    card(s, MX, y, LW, 1.18);
    s.addText(name, { x: MX+0.2, y: y+0.08, w: 5.0, h: 0.3, fontFace: MONO, fontSize: 12.5, bold: true, color: c, margin: 0 });
    s.addText(what, { x: MX+0.2, y: y+0.38, w: 5.05, h: 0.76, fontFace: SANS, fontSize: 9.5, color: MUTED, valign: "top", margin: 0 });
    s.addText(big,  { x: MX+5.3, y: y+0.14, w: 2.1, h: 0.5, fontFace: MONO, fontSize: 16, bold: true, color: GREEN, align: "right", valign: "middle", margin: 0 });
    s.addText(lbl,  { x: MX+5.3, y: y+0.64, w: 2.1, h: 0.46, fontFace: SANS, fontSize: 9, color: MUTED, align: "right", valign: "top", margin: 0 });
    y += 1.27;
  }
  s.addText("the same round's cold parse, CPU Δ by corpus (median of 5; llvm-project n = 1)", { x: MX, y: 5.56, w: LW, h: 0.26, fontFace: MONO, fontSize: 9.5, color: MUTED, margin: 0 });
  const bars = [["ripwire", 2.1], ["go", 1.7], ["rocksdb", 6.7], ["llvm-project", 19.9]];
  const BX = MX + 1.55, BMAX = 4.9;
  let by = 5.86;
  for (const [corp, d] of bars){
    const hit = corp === "llvm-project", bw = Math.max(0.04, BMAX * d / 19.9);
    s.addText(corp, { x: MX, y: by, w: 1.45, h: 0.24, fontFace: MONO, fontSize: 10, color: hit ? TEXT : MUTED, align: "right", valign: "middle", margin: 0 });
    s.addShape("rect", { x: BX, y: by+0.04, w: bw, h: 0.16, fill: { color: hit ? GREEN : "3A4353" }, line: { color: hit ? GREEN : "3A4353", width: 0 } });
    s.addText("−" + d.toFixed(1) + "%", { x: BX+bw+0.08, y: by, w: 0.9, h: 0.24, fontFace: MONO, fontSize: 10, bold: hit, color: hit ? GREEN : MUTED, valign: "middle", margin: 0 });
    by += 0.26;
  }

  const CX = 8.35, CWd = W - MX - CX;
  card(s, CX, 1.72, CWd, 5.18, CARD2);
  s.addText("Why llvm-project", { x: CX+0.22, y: 1.84, w: CWd-0.44, h: 0.32, fontFace: SANS, fontSize: 14, bold: true, color: TEXT, margin: 0 });
  s.addText("A scale test that is also the real thing. Built on or with LLVM:", { x: CX+0.22, y: 2.16, w: CWd-0.44, h: 0.3, fontFace: SANS, fontSize: 10, italic: true, color: MUTED, margin: 0 });
  const built = [
    ["Clang (C, C++, Objective-C)", "Chromium's only supported compiler; the Android NDK's; Apple Clang in Xcode; the PS4 toolchain"],
    ["Swift · Rust · Julia · Zig · Kotlin/Native", "each has an LLVM backend for its code generation"],
    ["CUDA", "NVIDIA's NVVM compiler is based on LLVM, and Clang compiles CUDA too"],
    ["Metal", "Apple's shading language: “Metal uses clang and LLVM”"],
    ["MLIR", "part of LLVM; used by TensorFlow, OpenAI Triton and Mojo"],
    ["WebAssembly", "Emscripten, a compiler toolchain to WebAssembly using LLVM"],
    ["ROCm · oneAPI", "AMD ROCm's compilers fork llvm-project; Intel's oneAPI DPC++/C++ uses LLVM"],
  ];
  let ly = 2.5;
  for (const [n, d] of built){
    s.addText([
      { text: n + "\n", options: { color: CYAN, bold: true, fontSize: 10.5, fontFace: MONO } },
      { text: d, options: { color: MUTED, fontSize: 9.5 } },
    ], { x: CX+0.22, y: ly, w: CWd-0.44, h: 0.56, fontFace: SANS, valign: "top", margin: 0 });
    ly += 0.575;
  }
  s.addText("LLVM received the 2012 ACM Software System Award · each item's source is in the notes", { x: CX+0.22, y: 6.56, w: CWd-0.44, h: 0.28, fontFace: SANS, fontSize: 8.5, color: MUTED, margin: 0 });
  foot(s, "all three measured on llvm-project; no standard corpus could see the first · sources: #127, #130, #83 — quotes in the notes");
  notes(s, [
    "SOURCES (the scale rung)",
    "- 182,555 files: PR #127 body, “with llvm-project (182,555 files) as the scale rung”; PR #83 body, “llvm-project (182,555 files)”.",
    "- Kicker “Rip'n Fast”: README.md's H1.",
    "ROW 1, O(C²) CHILD WALKS",
    "- Mechanism: the #127 presentation brief — “indexed ts_node_child(n,i) loops re-walk the child list on every call, which is O(children²)”; “Only wide FLAT child lists trigger it (comments as extras, C/C++ include guards), so no standard corpus could see it.”",
    "- 24 walks, 18 arms at 11–125×: the brief, “24 walks converted to one cursor helper (src/infra/tschildren.h); 18 isolation arms proven red-first at 11–125×”; PR #127 lanes W and W2/W3.",
    "- 22 more at 13–126×: PR #130 body, “22 walks converted, every one proven quadratic on the pre-change binary first … 13x..126x its control under a 16 000-comment flood”; “3 loops stay indexed with the reason written at the loop”; “156 generated fixture × verb pairs and the 21 committed ones are byte-identical”.",
    "- 194.1 → 155.6 s, −19.9%, n = 1: PR #127 body table, llvm-project cold map --no-cache, 194.14 → 155.60. Wall −25%: the brief, “wall −25%”.",
    "ROW 2, THE INHERITANCE CONE",
    "- PR #83 body: “86,667 cones for 2,984 distinct receiver types”; “143 s of 154 s”; table --grep 159.7 s → 9.2 s and default map 248 s → 10 s; “default maps byte-identical pre/post on go and llvm-project”.",
    "ROW 3, THE CACHE THAT EVICTED ITSELF",
    "- The brief: “One llvm root needs 1.76 GB of cache against a 2 GB oldest-first sweep. Once the sweep stopped evicting the working root's own families, a repeated --for went from 274 s to 26 s CPU.” “Two cache-key builders hashed the root with different FNV seeds (one of them truncated), so every root minted two key families. There is one key now.” PR #127 lanes C and C2.",
    "BARS",
    "- PR #127 body table, cold map --no-cache, Δ median: ripwire (own tree) −2.1% (n=5), go −1.7% (n=5), rocksdb −6.7% (n=5), llvm-project −19.9% (n=1). The body: “the cold parse (--no-cache) carries the child-walk and field-id lanes … the O(C²) walks only bite on wide flat child lists, which C/C++ include guards and comment floods produce”. The bars therefore carry both lanes, as that table does.",
    "- Title and footer: all three rows were measured on llvm-project (#127 body and brief; #83 body). Only the child walk is sourced as invisible elsewhere — the brief, “no standard corpus could see it” — so the footer claims that for the first row alone.",
    "WHY LLVM-PROJECT — each item verified on 2026-09-11 against the page named; anything not verified was dropped",
    "- 2012 ACM Software System Award: https://llvm.org/ — “LLVM has been awarded the 2012 ACM Software System Award!”",
    "- Clang (C/C++/Objective-C): https://llvm.org/ lists “Clang (C/C++/Objective-C compiler)” among the sub-projects.",
    "- Chromium: https://chromium.googlesource.com/chromium/src/+/main/docs/clang.md — “Chromium ships a prebuilt clang binary”; “This is the only supported compiler for building Chromium.”",
    "- Android NDK: https://developer.android.com/ndk/guides/other_build_systems — “The Clang compiler in the NDK is useable with only minimal configuration required to define your target environment.” https://developer.android.com/ndk/downloads/revision_history — r18b: “GCC has been removed.”",
    "- Apple: https://developer.apple.com/xcode/cpp/ — “Apple supports C++ with the Apple Clang compiler (included in Xcode)”.",
    "- PS4: https://llvm.org/devmtg/2013-11/slides/Robinson-PS4Toolchain.pdf (Paul T. Robinson, Sony Computer Entertainment, LLVM Dev Meeting 2013) — “Compiler – LLVM with the Clang front end”. Only the PS4 deck was read, so later consoles are not claimed.",
    "- Swift: https://www.swift.org/documentation/swift-compiler/ — “IR generation (implemented in lib/IRGen) lowers SIL to LLVM IR, at which point LLVM can continue to optimize it and generate machine code.”",
    "- Rust: https://rustc-dev-guide.rust-lang.org/overview.html — “Since rustc uses LLVM for code generation, the first step is to convert the MIR to LLVM-IR.”",
    "- Julia: https://docs.julialang.org/en/v1/devdocs/jit/ — “It is primarily built on LLVM's On-Request-Compilation (ORCv2) technology”.",
    "- Zig: https://ziglang.org/download/0.15.1/release-notes.html — “the LLVM backend is still the default” on several targets, and the self-hosted x86 backend “emit[s] slower machine code than the LLVM backend”. Zig also has self-hosted backends, hence “has an LLVM backend”, not “uses only LLVM”.",
    "- Kotlin/Native: https://kotlinlang.org/docs/native-overview.html — “Kotlin/Native includes an LLVM-based backend for the Kotlin compiler”.",
    "- CUDA: https://docs.nvidia.com/cuda/nvvm-ir-spec/ — “The NVVM compiler (which is based on LLVM) generates PTX code from NVVM IR.” https://llvm.org/docs/CompileCudaWithLLVM.html — “This document describes how to compile CUDA code with clang”.",
    "- Metal: the Metal Shading Language Specification, https://developer.apple.com/metal/Metal-Shading-Language-Specification.pdf — “Metal uses clang and LLVM so you get a compiler that delivers optimized performance on the GPU.” Read through a search-index extract of Apple's PDF: the file is larger than the fetch limit.",
    "- MLIR: https://mlir.llvm.org/ (source at github.com/llvm/llvm-project/tree/main/mlir). TensorFlow: https://www.tensorflow.org/mlir — MLIR “unifies the infrastructure required to execute high performance machine learning models in TensorFlow and similar ML frameworks”. OpenAI Triton: https://github.com/triton-lang/triton — “Backend rewritten to use MLIR”; “Triton uses LLVM to generate code for GPUs and CPUs.” Mojo: https://mojolang.org/docs/vision — “KGEN is built using MLIR Core”.",
    "- Emscripten: https://emscripten.org/ — “a complete compiler toolchain to WebAssembly, using LLVM”.",
    "- AMD ROCm: https://rocm.docs.amd.com/projects/llvm-project/en/latest/ — “The AMD llvm-project is a fork of llvm/llvm-project.”",
    "- Intel oneAPI DPC++/C++: https://www.intel.com/content/www/us/en/developer/tools/oneapi/dpc-compiler.html — “Uses well-proven LLVM compiler technology”.",
    "- DROPPED as unverified: XLA/OpenXLA as MLIR-based (the openxla.org pages fetched did not say so).",
  ]);
}

/* ── S5g · 0.6.0: honesty stories ───────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  storyCards(s, {
    kick: "// wire, in practice — three stories from 0.6.0, all merged",
    head: "Confidently wrong, caught, and fixed in the open",
    footText: "every figure is quoted from its PR body or commit in the speaker notes — the tripwire covers our own instruments too",
    stories: [
      { tag: "#134 · the resolver",
        headline: "std::move had 2,107 callers",
        what: "On memgraph, calls written std::move bound to the repository's lone in-repo move, SafeString::move, at full confidence and with no amb= or prov= marker. It became map row #1. In ripwire's own graph, std::min, std::max and std::sort bound fastmath and svector members.",
        stat: "2,107 → 3", statColor: GREEN,
        statLabel: "callers of SafeString::move after the fix: two of its unit tests and one std::ranges::move, a disclosed gap",
        now: "A std::-qualified call keeps only candidates inside namespace std; anything else counts toward external= and gets no edge. On ripwire's own tree, --callers=min went from 131 to 5.",
        gate: "test/stdqualcheck.sh · 35 checks, 19 red before" },
      { tag: "#127 · the string kernels' gate",
        headline: "The probe that lied",
        what: "strkerncheck asked Rosetta 2 whether it could run the x86-64-v3 kernels, using a one-add AVX2 probe. Clang folded that probe to a scalar addb, with zero ymm or VEX opcodes, so it answered ok on every runtime while the v3 slice SIGILLed on the macos-14 runner. The first fix's commit gave the wrong reason; the next one corrected it.",
        stat: "0 ymm opcodes", statColor: AMBER,
        statLabel: "in the probe binary that had answered “ok” (otool)",
        now: "The probe is now built with the floor's own -march and touches every v3 extension. The gate disassembles it and requires ymm, pdep, pext, lzcnt, tzcnt, vfmadd and vcvtph2ps; a folded probe routes to the scalar slice instead of passing.",
        gate: "test/strkerncheck.sh · b4ebf0bb, 150fb6d3" },
      { tag: "#127 · the audit's own tools",
        headline: "The audit's instrument was wrong twice",
        what: "A 14× super-linear reading turned out to be the cache evicting its own working root. And the recorded cap sweep had measured retrieval caps on a population of zero: it discarded exit codes, counted rows that emit nothing, and read back its own 10.4 MB cache blob, which “responded” to 103 of 108 caps.",
        stat: "59/195 → 64/151", statColor: CYAN,
        statLabel: "cap-sensitive rows: the published split, then the split re-derived over the rows that answer",
        now: "Every sweep row now carries a state (ok, rc=N, unparseable, unexpanded, timeout), a run where nothing answered refuses to report, and nothing it writes may land in the corpus. The cache sweep pins the root you are working in.",
        gate: "test/capsweepcheck.sh · 209f97a4 · 5723b2c0" },
    ],
  });
  notes(s, [
    "SOURCES (three stories, all merged to main)",
    "STD::MOVE — PR #134 body (merged 2026-09-11):",
    "- “A C++ call written std::X(...) bound to the repository's lone in-repo definition named X. It bound at full confidence, with no amb= or prov= marker.” “On memgraph, SafeString::move became map row #1 with 2,107 false callers from std::move.” “In ripwire's own graph, std::min/std::max/std::sort bound fastmath and svector members.”",
    "- Table: “memgraph --callers=SafeString::move | 2,107 | 3”; “ripwire --callers=min / max / sort | 131 / 67 / 7 | 5 / 14 / 2”. “The three remaining memgraph callers are two SafeString unit tests and one std::ranges::move; see the first gap below.”",
    "- Fix: “only candidates scoped inside std. Otherwise the call is counted through the existing external path (external=) and gets no edge.”",
    "- Gate: “test/stdqualcheck.sh (35 checks, fresh fixture): pre-fix binary: 19 FAIL / 16 PASS, where the 16 are controls”.",
    "THE PROBE THAT LIED — commits b4ebf0bb and 150fb6d3 (in #127, on main) and test/strkerncheck.sh:",
    "- b4ebf0bb: “Correction of a fact the run-8 commit stated: run 7's probe did NOT execute an AVX2 instruction that Rosetta then survived — clang had folded the one-add probe to a scalar addb despite its volatile (otool: zero ymm/VEX opcodes), so it printed 'ok' on every runtime and never chose the baseline slice.” “the gate disassembles it (otool -tv, or objdump -d) and requires one opcode of each class — ymm, pdep, pext, lzcnt, tzcnt, vfmadd, vcvtph2ps — so a future compiler that folds the probe makes it route to the baseline slice rather than lie”.",
    "- 150fb6d3: “Run 7: the macos-14 runner's Rosetta 2 executed the one-instruction AVX2 probe and then SIGILL'd the v3 slice” (the reason b4ebf0bb corrects); “The probe is now compiled with the floor itself and touches every extension it implies”.",
    "- test/strkerncheck.sh: “clang folded that to a scalar addb despite the volatile (otool: zero ymm/VEX opcodes), so it printed ok on every runtime”.",
    "THE AUDIT'S INSTRUMENT WAS WRONG TWICE — the #127 presentation brief, PR #127's body, commits 209f97a4 and 5723b2c0:",
    "- The brief: “A 14× super-linear reading was a cache-eviction artifact, and the recorded cap sweep had measured retrieval caps on a population of zero.”",
    "- 209f97a4: “run_corpus recorded len(stdout) and discarded returncode”; “The denominator counted 56 rows that emit nothing at all”; “a 10.4 MB cache blob that --batch= then read back, ‘responding’ to 103 of 108 caps”; “Every row now carries a state (ok / rc=N / unparseable / unexpanded / timeout)”; “A run in which NOTHING answered … now refuses to report a split”; “the destination must resolve outside the corpus”.",
    "- PR #127 lane H: “re-derived split 64 of 151 answering rows (was published as 59/195)”.",
    "- 5723b2c0: “fix(cache): the budget sweep pins the root you are working in, and says what it took”.",
  ]);
}

/* ── S5h · 0.6.0: three more honesty stories (#135, #136, #126 — all merged) ───────────── */
{
  // All three have landed: #136 d752d953, #135 1187b7f3, #126 1ad9184a, all 2026-09-11, all ancestors of
  // main 40a1895b. Every figure below is re-checked against the merged tree in the notes.
  const s = p.addSlide(); bg(s);
  storyCards(s, {
    kick: "// wire, in practice — three more from 0.6.0",
    head: "Three more: a semicolon, a silence, a new language",
    footText: "every figure is quoted from its PR body or commit in the speaker notes",
    stories: [
      { tag: "#135 · the parser",
        headline: "One missing semicolon",
        what: "A member macro with no ';' as a class's last line, like EXC_NAME(Foo) before '};', derails tree-sitter's C, C++ and ObjC error recovery. On memgraph one file had 472 of its 487 definitions misfiled, and a 14-line function ranked #4 in --hotspots, with nothing on the row saying so.",
        stat: "ccx 920 → 2", statColor: GREEN,
        statLabel: "PrintFuncSignature, 14 lines: cx=749 ccx=920 before, cx=3 ccx=2 after the re-parse",
        now: "Misfiled definitions carry extent_suspect=, and --hotspots leaves them out and says so. An error-gated re-parse blanks ALL-CAPS member macros and keeps the result only if it has fewer error bytes. Lowercase and namespace-scope runs still derail: flagged, not fixed.",
        gate: "extentcheck.sh (55) · macroreparsecheck.sh (103)" },
      { tag: "#136 · the resolver",
        headline: "22% of calls, declined in silence",
        what: "--callers answered count=0, as if nothing called. When a call names two or more same-named definitions, none in the caller's file or directory, the resolver declines to guess: the right rule, but the decline was silent. On memgraph, 22% of all call references were declined this way.",
        stat: "65,516 / 295,086", statColor: AMBER,
        statLabel: "memgraph call references declined (22.2%), now shown as declined= and declined_calls=",
        now: "Every call reference ends in exactly one named bucket, and --pin-census prints the balance. It proved itself in the merge: #134's std:: refusals had gone uncounted, 1,495 on ripwire and 4,966 on memgraph. Now they count, and unaccounted=0.",
        gate: "test/declinecheck.sh · 17 languages, 104 checks" },
      { tag: "#126 · Kotlin, by @xCatG",
        headline: "A new language must not change old answers",
        what: "Kotlin brings calls that cross into Java. In #126's review, once retrofit's same-named Kotlin body() methods were indexed, calls to the Java Response.body were declined, and its callers fell from 279 to 5: a Java-only answer, changed by files in another language.",
        stat: "279 → 5 → 279", statColor: GREEN,
        statLabel: "callers of retrofit's Response.java:body: before Kotlin, with the first Kotlin binary, after the fix",
        now: "A call reaches the other JVM language only when its own language has no candidate, so adding .kt files never changes a Java-only edge. The bridge keeps its real job: a call into a name only the other language defines.",
        gate: "test/kotlincheck.sh §14 · the Java-only invariant" },
    ],
  });
  notes(s, [
    "SOURCES (three more stories — all merged). #136 merge commit d752d953, #135 merge commit 1187b7f3, #126 merge commit 1ad9184a, all 2026-09-11 and all ancestors of main 40a1895b.",
    "ONE MISSING SEMICOLON — merged: #135, merge commit 1187b7f3 (PR body):",
    "- “A function-like macro invoked without ; as the last member of a class or struct (EXC_NAME(Foo) right before };) sends tree-sitter-cpp's error recovery off course.” “The same shape derails tree-sitter-c and tree-sitter-objc.”",
    "- “On memgraph, one file had 472 of 487 definitions misfiled”; “A 14-line function (PrintFuncSignature) reported cx=749, ccx=920, and it ranked #4 in --hotspots. Before this PR, nothing on the row said anything was wrong.”",
    "- Measurements table: “PrintFuncSignature | a method, cx=749 ccx=920 loc=5479 | a free function, cx=3 ccx=2 loc=15”.",
    "- “--hotspots excludes flagged functions instead of ranking a number the tool itself calls an artifact”; the re-parse “Blank[s] ALL-CAPS function-like macro invocations that sit alone on a line as class/struct/union members” and “Adopt[s] the new tree only if it holds strictly fewer error bytes”; “Only the ALL-CAPS, class-body shape is repaired. Lowercase and namespace-scope macro runs still derail, and the detector keeps flagging them.”",
    "- Gates: “test/extentcheck.sh (55 checks …)” and “test/macroreparsecheck.sh (103 checks)”, “both red on their pre-change binaries”. Those two counts are the PR body's, taken at merge; on main 40a1895b both gates print ALL PASS but neither prints a total, and extentcheck's unit arm now reads “20 rule cases” where the PR body said 19 — so read 55/103 as the merged PR's count, not a re-derive.",
    "22% DECLINED IN SILENCE — merged: #136, merge commit d752d953 (PR body):",
    "- The rule: “a bare-name call with two or more candidates, none in the caller's file or directory, and no narrowing rescue is declined”; “the decline was silent … --callers=X answered count=0 exactly as if nothing called X”.",
    "- “memgraph: 22% of all call references were being discarded this way.” Table: “memgraph (merged tree) | 295,086 | 65,516 | 22.2%”.",
    "- “Header: declined=N”; “declined_calls=K on the --callers, --callees and --impact roots”.",
    "- “every iteration of the resolve loop now ends in exactly one named disposition”; “--pin-census prints the balance”.",
    "- “#134's std:: guard exits the loop with continue, and on the merged tree its refused calls came out uncounted: 1,495 on ripwire and 4,966 on memgraph … They are now counted as external”; both census lines end “unaccounted=0”.",
    "- “test/declinecheck.sh has a fixture covering 17 languages”; “Now it passes 104 checks.” Also the PR body's count at merge; the gate prints “declinecheck: PASS” on main 40a1895b without a total.",
    "- Re-checked on the merged tree: CHANGELOG.md on main 40a1895b, “On main after the std::-qualified call guard … the same --no-cache map declines 65,516 of memgraph's 295,086 call references (22.2%)”, and “both end unaccounted=0”.",
    "A NEW LANGUAGE MUST NOT CHANGE OLD ANSWERS — merged: #126, merge commit 1ad9184a (Kotlin; PR author xCatG):",
    "- The 279 figures are re-verified on the merged tree. Commit 359adca7 (on main via 1ad9184a), “fix(kotlin): the JVM bridge reaches the other language only when the caller's own has no candidate”: “On square/retrofit (306 .java, 16 .kt), Response.java:body is 279 callers on main 766913d0 and 5 on the PR head merged with main (09d8a6a3): 253 Java (caller, callee) pairs deleted by the test-only Kotlin body() functions (five spelled in two test directories, three with bodies), every gauge unmoved.”",
    "- Same commit, the fix: “graph.h keepOwnJvmLanguageCandidates … a Java or Kotlin reference admits the other JVM language's candidates only when its own language offers none”; “Every name the caller's language defines resolves exactly as it did before the bridge existed”.",
    "- The gate line, from the same commit's §14: “(c) the invariant: a Java-only tree against the same tree plus Kotlin definitions spelling the same names. --callers of six Java definitions, the Java interface's implementors and all 23 Java map rows (edges, prov=, amb=) must be identical, plus a mutation deleting the Kotlin interface so Tagged must bridge.”",
    "- On main 40a1895b: test/kotlincheck.sh, “on square/retrofit the test-only Kotlin body() functions … took Response.java's body from 279 callers to 5”; docs/ARCHITECTURE.md, “square/retrofit: Response.body keeps its 279 callers”.",
    "- PR #126 body: “a JVM interop bridge that resolves Kotlin↔Java calls bidirectionally”.",
    "- The earlier draft's “28 of its 48 arms fail on main” was DROPPED, not restated: nothing on main or in #126's body carries it, and kotlincheck's own header says the pre-Kotlin red is trivial — “every .kt file in this fixture leaves the index as why=\"unsupported-ext\" … That trivial red is not what this gate is for.” The card now names §14's invariant instead.",
  ]);
}

/* ── S8 · token economy ─────────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// the cost lever", CYAN);
  title(s, "Smaller answers that are also better answers");
  card(s, MX, 1.95, 5.9, 2.5);
  stat(s, "74.7%", "fewer element bytes at top-50 — the --pack-signatures ladder,\nroot-neutralised, re-derived on this repo every run", MX+0.2, 2.25, 5.5, CYAN, { bsize: 52, lsize: 12 });
  card(s, MX, 4.65, 5.9, 1.9);
  s.addText("This figure survived its own audit: three corrections deep, re-derived root-neutrally after the original was shown to depend on how the corpus path was spelled — three spellings of one root read 18.6 points apart before that subtraction. top-50 is the quotable number because the payload is top-50 whatever --top-k says.",
    { x: MX+0.25, y: 4.85, w: 5.4, h: 1.55, fontFace: SANS, fontSize: 12.5, color: MUTED, margin: 0 });
  card(s, 7.25, 1.95, 5.35, 2.5);
  s.addText("Ask for a symbol by NAME and the router uses the name-exact ranker:", { x: 7.5, y: 2.15, w: 4.9, h: 0.6, fontFace: SANS, fontSize: 13, bold: true, color: TEXT, margin: 0 });
  s.addText([
    { text: "MRR  0.745 → 0.960\n", options: { color: GREEN, bold: true } },
    { text: "recall@1  61.1% → 91.3%\n", options: { color: GREEN, bold: true } },
    { text: "name-shaped queries on src/, all 3,011 doc-commented symbols scored, re-pinned 2026-09-05", options: { color: MUTED } },
  ], { x: 7.5, y: 2.8, w: 4.9, h: 1.5, fontFace: MONO, fontSize: 14, margin: 0 });
  card(s, 7.25, 4.65, 5.35, 1.9);
  s.addText([
    { text: "Since 0.7.1, page 1 is capped by question class: ", options: { color: TEXT, bold: true } },
    { text: "a lookup at 7,000 B (page-1 bytes −50.8 % on the 130-question dev set, every graded item kept), an exploratory question at 10,000 B (−33.1 % on 171 rows).", options: { color: MUTED } },
  ],
    { x: 7.5, y: 4.85, w: 4.9, h: 1.55, fontFace: SANS, fontSize: 12.5, color: MUTED, margin: 0 });
  foot(s, "EVALS §4–§5 (showcasecapturecheck re-derives 74.7 %; --eval-retrieval the ranking bars) · CHANGELOG [0.7.1] (page caps)");
  notes(s, [
    "SOURCES (token economy) — 74.7 %: re-derived by test/showcasecapturecheck.sh on every run. MRR / recall@1: docs/EVALS.md §4, re-pinned 2026-09-05 (on 0.6.x). Page caps: CHANGELOG.md [0.7.1] \"a lookup's page 1 is capped at 7,000 B (page-1 bytes -50.8 % on the dev-130 set, every graded item kept)\" and \"capped at 10,000 B … Page-1 bytes fall 33.1 % against the uncapped page on the 171 exploratory dev rows\".",
    "- Until 2026-12-22 the lower-right card was the ranking lane's 0.0 % pollution figure (undated in the deck); it is replaced by the current page caps.",
  ]);
}

/* ── S10 · proven, not promised ─────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// how it stays true", AMBER);
  title(s, "Proven, not promised");
  const cards = [
    ["1137 gate scripts", "the suite runs on every push — plus determinism, cache-transparency and golden contracts; the gate count itself is a dated snapshot of the runner's own loop (counts snapshot 2027-01-01)"], // gatecount
    ["byte-identical, always", "two runs over the same tree produce the same bytes; warm equals cold. Enforced in CI, twice — Release AND a plain flavour, because NDEBUG once blinded a whole class of checks"],
    ["differential refactoring", "a refactor must prove it changed nothing observable: two binaries, hundreds of argv vectors, stdout + stderr + exit codes byte-identical"],
    ["held-out labels, authored blind", "eval labels were written by reading source before the ranker ever ran on them — so the eval is allowed to say the ranker is wrong. It has."],
    ["sanitizer wall", "ASan + UBSan + integer + float-cast, no-recover; 16 libFuzzer targets over its own readers of bytes it did not create; ThreadSanitizer nightly on main; leak suppression is one pinned file"],   // CHANGELOG [0.6.2] "### Added — reader fuzzers for ripwire's own parsers of bytes it did not create" (16 = CMakeLists.txt RIPWIRE_FUZZ_READERS); CHANGELOG [0.6.2] "### Added — a nightly ThreadSanitizer run against main"
    ["its own output is audited", "the showcase capture is regenerated and adversarially re-read as a claims corpus — the methodology ships in docs/METHODOLOGY.md"],
  ];
  const cw = 3.95, ch = 2.2; let i = 0;
  for (const [h2, b] of cards){
    const x = MX + (i % 3) * (cw + 0.12), y = 1.95 + Math.floor(i / 3) * (ch + 0.18);
    card(s, x, y, cw, ch);
    s.addText(h2, { x: x+0.18, y: y+0.14, w: cw-0.36, h: 0.62, fontFace: SANS, fontSize: 14.5, bold: true, color: CYAN, margin: 0 });
    s.addText(b,  { x: x+0.18, y: y+0.6, w: cw-0.36, h: 1.5, fontFace: SANS, fontSize: 10.5, color: MUTED, valign: "top", margin: 0 });
    i++;
  }
}

/* ── S10b · why the claims are worth anything ───────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// the reason to believe any number on this deck", AMBER);
  title(s, "Claims you can trust, because we publish what failed", { size: 32 });

  card(s, MX, 1.72, 3.86, 1.72);
  stat(s, "1137", "gate scripts named by test/regression.sh — and the COUNT is the counts snapshot 2027-01-01 of that loop, checked exact at every refresh and release", // gatecount
    MX+0.15, 1.86, 3.56, CYAN, { bsize: 42, bh: 0.66, lsize: 9.5 });
  card(s, 4.68, 1.72, 3.86, 1.72, CARD2);
  stat(s, "8", "registered NEGATIVES — changes built, gated green, measured against a band written before the code, and reverted rather than tuned",
    4.83, 1.86, 3.56, RED, { bsize: 42, bh: 0.66, lsize: 9.5 });
  card(s, 8.76, 1.72, 3.86, 1.72);
  stat(s, "2", "result sets reported but not yet reproducible from a checkout (EVALS §2b answers, §2c timing), marked where shown; every other number has a committed instrument",
    8.91, 1.86, 3.56, GREEN, { bsize: 42, bh: 0.66, lsize: 9.5 });

  const arms = [
    ["the fresh-clone arm", "our own battery only ever ran inside a configured, long-lived worktree — one value of every AMBIENT input. It clones HEAD into a genuinely unconfigured checkout and re-runs the gates whose past failures were exactly that: a developer's git config, a fixture's inherited branch name, the checkout's own path length.", CYAN],
    ["the merge-conservation gate", "consistency is not conservation. A conflict resolution can drop a gate from the runner's loop while regenerating the pinned count from that SAME damaged list — both sides then agree at a wrong number. On a merge, the loop must equal the UNION of both parents', minus explicit tombstones.", AMBER],
    ["the eight, by name", "r7's prose-strip fix (predicted 12/22, band 10–14, measured 5/22) · RTA-lite, refuted twice · file-level evidence pooling, +0.00pp held-out · un-guarded query stemming · its IDF-guarded retry, VOIDED by its own verifier · query-term density weighting, both displacement guards tripped · --anchor and --cochange-boost, no confirmed lift · a name-coverage floor that MET its pre-registered band and was reverted anyway for a standing requirement.", RED],
  ];
  let y = 3.62;
  for (const [h2, b, c] of arms){
    card(s, MX, y, 12.09, 1.06);
    s.addText(h2, { x: MX+0.2, y: y+0.06, w: 3.0, h: 0.94, fontFace: MONO, fontSize: 12, bold: true, color: c, valign: "middle", margin: 0 });
    s.addText(b,  { x: MX+3.4, y: y+0.06, w: 8.5, h: 0.94, fontFace: SANS, fontSize: 10.5, color: MUTED, valign: "middle", margin: 0 });
    y += 1.14;
  }
  s.addText("A gate that cannot go red is a gate that proves nothing — which is why every arm on this deck ships with the mutation that makes it fail.",
    { x: MX, y: 7.0, w: 12.0, h: 0.4, fontFace: SANS, fontSize: 12.5, italic: true, color: AMBER, margin: 0 });
}

/* ── S11 · where it loses ───────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// own the losses — they are in the README too", AMBER);
  title(s, "Where it loses, published with the wins");
  const rows = [
    ["0.7.3's ranking did not lift everything",
     "Multi-SWE-bench (held out): file top-10 flat (0.00), JavaScript function top-1 −6.25 points; LocBench strict file top-10 −1.25 (tuned, not held out). Tasks under 200 bytes skip the learned passes."],
    ["Multi-file answers are still the hard part",
     "0.7.0 table: 57 of 135 multi-file questions complete, the best of six tools, and still under half; 4 of 213 missed outright"],
    ["0.7.1 paid for speed in places",
     "a cold index peaks higher on envoy and vscode (0.65 → 0.74 GB, 1.06 → 1.21 GB); a warm --quality-delta is 6–23 % slower"],
    ["PageRank is the wrong co-change ranker (August 2026)",
     "3.8% recall@5 against 40.3% for plain lexical, and fusing the two made it worse — relatedness is lexical, importance is structural"],
  ];
  let y = 1.86;
  for (const [h2, b] of rows){
    card(s, MX, y, 12.09, 1.1);
    s.addText(h2, { x: MX+0.22, y: y+0.06, w: 4.55, h: 0.98, fontFace: SANS, fontSize: 13, bold: true, color: TEXT, valign: "middle", margin: 0 });
    s.addText(b,  { x: MX+4.95, y: y+0.06, w: 6.9, h: 0.98, fontFace: SANS, fontSize: 11, color: MUTED, valign: "middle", margin: 0 });
    y += 1.2;
  }
  s.addText("A tool that publishes its counterexamples is a tool whose wins you can believe.",
    { x: MX, y: 6.72, w: 12.0, h: 0.4, fontFace: SANS, fontSize: 14, italic: true, color: AMBER, margin: 0 });
}

/* ── S12 · agent wiring ─────────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// built for the agent's seat", CYAN);
  title(s, "One command wires it into your agent", { size: 32 });
  chip(s, "$ ripwire wrap claude", MX, 1.95, 4.35, GREEN, { size: 14, h: 0.55 });
  // the nine agents: src/wrap.h's agent table on main a5229aca
  s.addText("claude · cursor · codex · windsurf · gemini · aider · opencode · openclaw · hermes — or --all to detect every one you have installed",
    { x: 5.2, y: 1.95, w: 7.4, h: 0.55, fontFace: SANS, fontSize: 12, color: MUTED, valign: "middle", margin: 0 });
  const cards = [
    ["33 MCP verbs", "17 read verbs mirroring the CLI, 13 flagship reflexes (impact, uses, affected, edit_check, from_trace, connect …), 3 span-addressed edit verbs with a safety contract"],
    ["lazy-body handles", "read verbs return signatures and a stable handle; the agent fetches a body only when it decides it needs one — names by default, bytes on request"],
    ["17 agent skills", "moment-matched workflows (orient, navigate, change-check, quality-bar …) — wrap prints the recipe, skills/install.sh installs them"],
    ["13 orchestrator loops", "copy-paste prompts in prompts/: run the same audit, eval and head-to-head machinery that built this tool, on your own repository"],
  ];
  const cw = 5.95, ch = 1.62; let i = 0;
  for (const [h2, b] of cards){
    const x = MX + (i % 2) * (cw + 0.19), y = 2.78 + Math.floor(i / 2) * (ch + 0.18);
    card(s, x, y, cw, ch);
    s.addText(h2, { x: x+0.2, y: y+0.12, w: cw-0.4, h: 0.4, fontFace: MONO, fontSize: 14, bold: true, color: CYAN, margin: 0 });
    s.addText(b,  { x: x+0.2, y: y+0.55, w: cw-0.4, h: 1.1, fontFace: SANS, fontSize: 11.5, color: MUTED, margin: 0 });
    i++;
  }
  card(s, MX, 6.30, 12.09, 0.62, CARD2);
  s.addText([
    { text: "wrap does not just print JSON: ", options: { color: TEXT, bold: true } },
    { text: "it emits the config in that agent's own shape with a use-when blurb per verb. wrap claude routes edits through Claude Code's native Edit: a body ripwire delivered is the verbatim text of its line range, and the agent Reads only listed ranges.", options: { color: MUTED } },
  ], { x: MX+0.25, y: 6.39, w: 11.6, h: 0.46, fontFace: SANS, fontSize: 11, valign: "middle", margin: 0 });
  foot(s, "the MCP server exposes the same deterministic engine — one index, shared with the CLI, staleness-checked");
  notes(s, [
    "SOURCES (agent wiring)",
    "- The nine agents after `wrap`: src/wrap.h's agent table on main a5229aca — claude, codex, cursor, windsurf, gemini, opencode, openclaw, hermes, aider. This line named six until 2026-09-30. On the merged binary, `ripwire wrap --help`: names the same nine (CLI-first: claude, codex, opencode, openclaw, hermes; MCP config: cursor, windsurf, gemini; repo-map: aider).",
    "- “33 MCP verbs … 17 read verbs … 13 flagship reflexes … 3 span-addressed edit verbs” — README.md, lane/t10-mcp-coverage: “One stdio server, 33 verbs — 17 read, 13 flagship-reflex, 3 span-addressed edit” (rank_by and affected joined the MCP surface, matching the CLI --rank-by / --affected twins).",
    "- “17 agent skills” (2026-12-22) — README.md: “skills/ ships **seventeen task-shaped skills**”; skills/ holds 17 ripwire-* directories. It read 18 until this refresh.",
    "- “13 orchestrator loops” — README.md on main cd04d477e: “prompts/ holds thirteen self-contained orchestrator prompts”, and prompts/ holds 13 .md files besides its own README.md. It read 12 until the 2026-11-13 refresh (11 until 2026-09-11); test/readmedriftcheck.sh arm (I1) gates the README against the directory.",
    "- The edit route (2026-11-13): CHANGELOG.md [0.6.10] “Changed — ripwire wrap claude routes edits through a ranged Read and Claude Code's native Edit”: Claude Code refuses a native Edit on a file it has not Read; “the line now says to take the symbol's line range from ripwire, Read only that range (offset/limit), then use the native Edit”, and the printed MCP command passes --mcp-tools=no-edit. The span-addressed edit verbs stay for every other agent.",
  ]);
}

/* ── S12ab · the edit loop ──────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// it does not only read", CYAN);
  title(s, "Span-addressed edits: the map writes back", { size: 32 });

  card(s, MX, 1.68, 6.1, 2.42);
  s.addText("Three verbs, one resolved span", { x: MX+0.2, y: 1.80, w: 5.7, h: 0.34, fontFace: SANS, fontSize: 14, bold: true, color: CYAN, margin: 0 });
  s.addText([
    { text: "--replace-symbol-body=TARGET\n--insert-before-symbol=TARGET\n--insert-after-symbol=TARGET\n", options: { color: TEXT } },
    { text: "  --edit-payload=FILE|-", options: { color: MUTED } },
  ], { x: MX+0.2, y: 2.18, w: 5.7, h: 1.1, fontFace: MONO, fontSize: 11.5, margin: 0 });
  s.addText("TARGET is a name, an @FILE:LINE seed — paste the location out of a diff hunk or a compiler error and it binds the innermost enclosing definition — or a freshness-pinned handle from --grep --handles. No line numbers to keep in your head, and no whole-file rewrite.",
    { x: MX+0.2, y: 3.24, w: 5.7, h: 0.78, fontFace: SANS, fontSize: 10.5, color: MUTED, margin: 0 });

  card(s, 7.0, 1.68, 5.62, 2.42, CARD2);
  s.addText("The refusals are the feature", { x: 7.2, y: 1.80, w: 5.22, h: 0.34, fontFace: SANS, fontSize: 14, bold: true, color: AMBER, margin: 0 });
  s.addText("Freshness hash, lock, a re-check immediately before the rename, fsync, mode preserved, atomic rename. A target that resolves to more than one definition refuses. An empty payload refuses rather than being read as a deletion. Every refusal leaves the file byte-identical, and every success prints a JSON receipt whose span is the POST-EDIT byte range — where the payload now sits, not where it was aimed.",
    { x: 7.2, y: 2.18, w: 5.22, h: 1.84, fontFace: SANS, fontSize: 10.5, color: MUTED, margin: 0 });

  card(s, MX, 4.26, 6.1, 1.92);
  s.addText("Preview the bytes before they exist", { x: MX+0.2, y: 4.38, w: 5.7, h: 0.34, fontFace: SANS, fontSize: 14, bold: true, color: GREEN, margin: 0 });
  s.addText("--edit-check=SYM --edit-payload=- --dry-run splices the payload over the span IN MEMORY, re-parses that one file, rebuilds the call graph over the re-derived tree, and answers the contract question about bytes nobody has written: did the signature change, and which callers does it break? Preview, then apply — no Read of the file in between.",
    { x: MX+0.2, y: 4.76, w: 5.7, h: 1.3, fontFace: SANS, fontSize: 10.5, color: MUTED, margin: 0 });

  card(s, 7.0, 4.26, 5.62, 1.92);
  s.addText("Several edits, one transaction", { x: 7.2, y: 4.38, w: 5.22, h: 0.34, fontFace: SANS, fontSize: 14, bold: true, color: CYAN, margin: 0 });
  s.addText("--edit-plan=FILE is a versioned JSON multi-edit plan and its mode is EXPLICIT: exactly one of --dry-run or --apply, and neither is not a default. Every target, payload and span is preflighted before any write; overlapping edits refuse; payload paths are confined to the plan's own directory, so an absolute path or a '..' escape refuses and names what it resolved to.",
    { x: 7.2, y: 4.76, w: 5.22, h: 1.3, fontFace: SANS, fontSize: 10.5, color: MUTED, margin: 0 });

  card(s, MX, 6.32, 12.09, 0.62, CARD2);
  s.addText([
    { text: "Same engine on both seats: ", options: { color: TEXT, bold: true } },
    { text: "the three MCP edit verbs are these three flags, and the navigation the deck has no room for is the same story — --graph-query, --whereis, --stray-content, --at, --arch, --owners, --export, --help-task all sit in docs/COMMANDS.md with a recorded invocation and its output.", options: { color: MUTED } },
  ], { x: MX+0.25, y: 6.41, w: 11.6, h: 0.46, fontFace: SANS, fontSize: 11, valign: "middle", margin: 0 });
  foot(s, "every claim on this slide is stated by `ripwire --help` and captured in docs/COMMANDS.md — test/deckcheck.sh proves each flag named here exists in the shipped binary");
}

/* ── S12f · in the field ────────────────────────────────────────────────── */
{
  // OUTCOMES ONLY. Source: README.md's field report (merged: #361, merge commit 99dc46eb): one engagement, the orchestrating
  // agent's own report, on an older version. It is testimony, not an instrument, so under this deck's rule of no number
  // without a committed instrument behind it ("Claims you can trust") no figure from the report appears on this slide:
  // not its token savings, its call-site counts, its agent count or its codebase size. What happened, and its boundary.
  const s = p.addSlide(); bg(s);
  kicker(s, "// in the field: one engagement, a version before 0.5 (published 2026-09-28)", AMBER);
  title(s, "What it did for an orchestrated fleet of coding agents", { size: 32 });
  const outcomes = [
    // README.md field report: "one `--callers` query returned **zero production callers**, redirecting the task to the real gap"
    ["--callers", "one call redirected a task",
     "A task was chartered to switch on a behaviour the team believed was live. One --callers call showed it had no production caller, and the task moved to the real gap: the data it needed had never been wired."],
    // README.md field report: "`--edit-check` flagged … call sites as incompatible — sites a text search had missed"
    ["--edit-check", "a silent divergence, caught early",
     "A widely shared computation was refactored. --edit-check flagged incompatible call sites that a text search had missed; left alone, they would have drifted from the canonical path the day the feature was enabled."],
    // README.md field report: "all caught by `--quality-delta` at each agent's \"I think I'm done\" moment"; "the same \"fix or justify with a
    // written reason\" discipline"
    ["--quality-delta", "quality became a protocol",
     "Run at each agent's \"done\", it made fix-or-justify the habit of agents that shared no context. Duplicated routines and near-identical twins were fixed, not waived."],
  ];
  const GAP = 0.14, cw = (W - 2*MX - 2*GAP) / 3, cy = 1.75, chh = 2.95;
  outcomes.forEach(([flag, head, body], i) => {
    const x = MX + i * (cw + GAP);
    card(s, x, cy, cw, chh);
    s.addText(flag, { x: x+0.2, y: cy+0.14, w: cw-0.4, h: 0.3,  fontFace: MONO, fontSize: 12.5, bold: true, color: CYAN, margin: 0 });
    s.addText(head, { x: x+0.2, y: cy+0.48, w: cw-0.4, h: 0.5,  fontFace: SANS, fontSize: 16, bold: true, color: TEXT, valign: "top", margin: 0 });
    s.addText(body, { x: x+0.2, y: cy+1.04, w: cw-0.4, h: 1.8,  fontFace: SANS, fontSize: 11.5, color: MUTED, valign: "top", margin: 0 });
  });
  // README.md field report, "The honest boundary": the deepest findings came from bespoke measurement the agents built; the contract
  // checker's arity heuristic over-counts on defaulted trailing parameters, and the tool's own notes say to verify by compiling
  const by = cy + chh + 0.2, bh = 1.62;
  s.addShape("roundRect", { x: MX, y: by, w: W-2*MX, h: bh, fill: { color: "1F1B13" }, rectRadius: 0.09, line: { color: AMBER, width: 1.5 } });
  s.addText("the honest boundary, from the same report", { x: MX+0.3, y: by+0.14, w: 11.5, h: 0.32, fontFace: MONO, fontSize: 12.5, bold: true, color: AMBER, margin: 0 });
  s.addText([
    { text: "The deepest findings did not come from the tool. ", options: { color: TEXT, bold: true } },
    { text: "They came from measurement the agents built themselves: worktree diffs, attribution sweeps, funnels. The tool was a floor for orientation and honesty, not a substitute for measurement design. And one known false-positive mode: --edit-check's arity heuristic over-counts where trailing parameters have defaults, and compiling settles it, as its own notes say.", options: { color: MUTED } },
  ], { x: MX+0.3, y: by+0.5, w: 11.5, h: 1.02, fontFace: SANS, fontSize: 12, valign: "top", margin: 0 });
  foot(s, "source: README.md field report (#361) · one engagement · the agent's own report · an older version · testimony, not measurement");
  notes(s, [
    "SOURCES (in the field). README.md on main a5229aca, the collapsed 'Field report' section and its text version — merged: #361 (merge commit 99dc46eb). The README labels it: 'The model's own report of one engagement, on a version before 0.5; not a controlled measurement. Controlled measurements are in docs/EVALS.md.' This slide carries the same three labels: one engagement, the agent's own report, an older version.",
    "WHY NO NUMBERS: the 'Claims you can trust' slide states that no number on this deck lacks a committed instrument behind it. The report's figures (its token-spend estimate, per-call factors, call-site counts, defect counts, agent counts, codebase size) are testimony with no committed instrument, so none is quoted here. The outcomes are.",
    "- --callers card: the report, 'Two tasks had their direction changed by a single call': a task 'chartered to activate a steering behavior the team believed was in production'; one --callers query 'redirecting the task to the real gap (the data provider that behavior needed had never been wired anywhere)'.",
    "- --edit-check card: the same paragraph: a task that 'refactored a widely-shared computation'; --edit-check flagged call sites 'a text search had missed' that 'would otherwise have silently diverged from the canonical path the day the feature was enabled'.",
    "- --quality-delta card: 'all caught by --quality-delta at each agent's \"I think I'm done\" moment' (a duplicated routine, a hand-duplicated cost function, near-identical functions with a flipped sign); and 'The quality gate as a protocol': agents 'none sharing context, all converged on the same \"fix or justify with a written reason\" discipline'.",
    "- The boundary card: 'The honest boundary' — 'The engagement's deepest findings did not come from the tool' but from 'bespoke measurement the agents built'; 'The tool is a floor for honesty and orientation, not a substitute for measurement design'; and the 'Known false-positive mode': the contract checker's arity heuristic 'over-counts on defaulted trailing parameters', and the tool's notes 'say to verify by compiling in exactly this case'.",
  ]);
}

/* ── S12f2 · a consumer: fullsend-ai's pre-flight check (#641, merged in 0.7.0) ── */
{
  // MERGED in 0.7.0 (CHANGELOG.md [0.7.0], #641). Was PENDING MERGE on 2026-11-13 (jflowers, "feat(flags): report Bash environment-variable reads, with --json").
  // This slide is its own commit so it can be kept or dropped when #641 lands; it is worded to be true while #641 is in review.
  // Every claim is from #641's description; the consumer is named the way that PR names it.
  const s = p.addSlide(); bg(s);
  kicker(s, "// a consumer: PR #641 by @jflowers, merged in 0.7.0 (2026-11-23)", AMBER);
  title(s, "From a regex to --flags --json: fullsend-ai's pre-flight check", { size: 28 });
  card(s, MX, 1.72, 5.9, 2.7, CARD2);
  s.addText([
    { text: "The check\n", options: { color: CYAN, bold: true, fontSize: 14 } },
    { text: "fullsend-ai's bash-env-contract pre-flight check lists the environment variables its agent scripts need, and how each is read: required (${X:?}), defaulted (${X:-d}), tested, or plain. It extracted them with its own regular expressions.\n\n", options: { color: MUTED, fontSize: 11.5 } },
    { text: "#641 (0.7.0) ", options: { color: TEXT, bold: true, fontSize: 11.5 } },
    { text: "gives --flags a Bash lane: every $X or ${X…} read in a shell file, unless the same file assigned X earlier, with its form and default, and --json output, so the check can call ripwire instead.", options: { color: MUTED, fontSize: 11.5 } },
  ], { x: MX+0.22, y: 1.86, w: 5.46, h: 2.46, fontFace: SANS, valign: "top", margin: 0 });
  card(s, 6.72, 1.72, 5.99, 2.7);
  s.addText([
    { text: "The result on the real trees\n", options: { color: GREEN, bold: true, fontSize: 14 } },
    { text: "The ported check's findings were byte-identical to the regex version on the real fullsend-ai agent and fullsend trees, with and without the baseline — ", options: { color: MUTED, fontSize: 11.5 } },
    { text: "except where the regex was wrong.", options: { color: TEXT, bold: true, fontSize: 11.5 } },
  ], { x: 6.94, y: 1.86, w: 5.55, h: 2.46, fontFace: SANS, valign: "top", margin: 0 });
  const bugs = [
    ["echo \"  PR_URL=${PR_URL}\"", "the regex counted this as an assignment, which hid two :? requirements; ripwire does not"],
    ["jq '… $X …'", "a $X inside a single-quoted jq program was reported as a shell requirement. In Bash, single quotes expand nothing, and ripwire's lexer follows Bash quoting"],
  ];
  let y = 4.62;
  for (const [code, what] of bugs){
    card(s, MX, y, 12.09, 0.8);
    s.addText(code, { x: MX+0.2, y: y+0.06, w: 3.6, h: 0.68, fontFace: MONO, fontSize: 11.5, bold: true, color: AMBER, valign: "middle", margin: 0 });
    s.addText(what, { x: MX+3.95, y: y+0.06, w: 7.95, h: 0.68, fontFace: SANS, fontSize: 11, color: MUTED, valign: "middle", margin: 0 });
    y += 0.88;
  }
  foot(s, "sources: CHANGELOG.md [0.7.0] (#641) and PR #641's description · the port is the consumer's branch");
  notes(s, [
    "MERGED (2026-12-22 refresh): CHANGELOG.md [0.7.0] \"### Added — --flags reports Bash environment-variable reads, and answers --json (#641)\": \"On fullsend-ai's agents tree, a bash-env-contract check fed by --flags --json reproduces its regex extractor's findings byte for byte, and drops two false assignments the regex made (echo \\\"  X=${X}\\\")\". The jq row is from the PR description only. Follow-ups: [0.7.0] \"#641 follow-up\" (eight review findings) and [0.7.3] #1026/#1015.",
    "SOURCES (a consumer). Originally PENDING MERGE: #641, \"feat(flags): report Bash environment-variable reads, with --json\", by @jflowers, OPEN as of 2026-11-13. This slide lives in its own commit; when #641 merges, change the kicker to \"merged: #641 (<merge commit>)\" and re-check the figures on the merged tree; if #641 is closed, drop the commit.",
    "- \"The aim is to let fullsend-ai's bash-env-contract pre-flight check use ripwire --flags --json in place of its own regex extraction.\"",
    "- \"Every $X or ${X…} in a .sh, .bash or .zsh file is reported as an env read, unless the same file assigned X earlier. --flags also joins the --json allow-list.\" Forms: required (${X:?}, ${X?}), default (${X:-d}), unset-default, settest, assign, plain.",
    "- \"bash-env-contract was ported on a branch that has not been pushed. On the real fullsend-ai agents and fullsend trees, its findings are byte-identical to the regex version, with and without the baseline.\"",
    "- \"Comparing the extracted facts found regex bugs that ripwire avoids: echo \\\"  PR_URL=${PR_URL}\\\" was counted as an assignment. That hid two :? requirements. A $X inside a single-quoted jq program was reported as a shell requirement.\"",
    "- Lexer: \"'…' spans lines and expands nothing\"; \"\\\"…\\\" expands $X\". Limit: \"Matching is lexical within one file … A name set by eval, printf -v \\\"$1\\\", or a function defined after the read still looks external. --help states this limit.\" (--help text as of #641's branch.)",
  ]);
}

/* ── S12g · the community ───────────────────────────────────────────────── */
{
  // Credit by PR, from CHANGELOG.md's [0.7.3] Thanks line (refreshed 2026-12-22), with the [0.7.0]-[0.7.2] and [0.6.9]-[0.6.10]
  // contributors named in the card below the rows. The owner's rule: credit contributors for everything possible.
  const s = p.addSlide(); bg(s);
  kicker(s, "// 0.7.3: nineteen community pull requests — the release notes' thanks, by PR", GREEN);
  title(s, "Built with the community", { size: 32 });
  const people = [
    ["@pt-act",          "#1050 #1051 #1036 #1025 #1081 #1076 #1077", "re-export callers, the --mcp-token warning, status-unread, workspace containment for MCP edits, the MCP watcher's denylist, two comment fixes"],
    ["@muayyad-alsadi",  "#1033 #1035 #1032 #1064 #1027", "doc comments above attributes, ccx() and doc() in --graph-query, and the field reports behind the BASE.. range and the --help-task symbol cards"],
    ["@thebrownhuman",   "#1059 #1024 #1060",            "Kotlin renamed imports, the Kotlin steering-locals walk, Python class bases through captures"],
    ["@csy20",           "#1058",                        "Zig, indexed in the default build"],
    ["@jflowers",        "#1026 #1015",                  "Bash env reads in --flags, and the report behind it"],
    ["@pfalor ★",        "#1049",                        "Rust impl Trait for Type on the shared base-relations path"],
    ["@shivam512262 ★",  "#1019",                        "JavaScript / TypeScript generator function expressions"],
    ["@samupitto ★",     "#1078",                        "Go grouped parameters count names, not declarations"],
    ["@four1er ★",       "#1021",                        "config-fence assignments in --scan-skill"],
    ["@k0d3r1s · @WingedGuardian", "#1010 #1040",        "the --scan-skill report; the GCC memory report (main.cpp peak 10.2 → 7.1 GiB)"],
  ];
  let y = 1.6;
  for (const [who, prs, what] of people){
    row(s, y, 0.4, [
      { t: who,  w: 2.55, color: GREEN, bold: true, size: who.length > 20 ? 8.5 : 11, mono: true },
      { t: prs,  w: 2.05, color: MUTED, size: who === "@pt-act" ? 8 : 9, mono: true },
      { t: what, w: 7.0,  color: TEXT,  size: 9.5 },
    ]);
    y += 0.44;
  }
  card(s, MX, y + 0.04, 12.09, 6.94 - y - 0.04, CARD2);
  s.addText([
    { text: "★ first-time contributors.  Also thanked in 0.7.0-0.7.2: ", options: { color: AMBER, bold: true } },
    { text: "@toasterbook88 · @sharmis-tp · @SeddonShen · @THEjacob1000 · @HelloItsJustin · @IG-ABHINAV · @Aadithya-kl · @asxxb · @inverteum · @rdxrahul12 · @shmuelremax870-dot · @LetMeSleep8h · @wgordon17 · @LaimaWu · @conka8 · @NopeCharon · @lennix1337 · @zom-2018 · @mpapis · @himanchalkaushale · @soarkit · @SStonkSS1.  ", options: { color: MUTED } },
    { text: "In 0.6.x: ", options: { color: AMBER, bold: true } },
    { text: "@llvm-x86 · @liziye627-design · @s0undt3ch · @rainhuang0220 · @pguerrerolinares · @gucliti · @hnipps · @andriytyurnikov — and the contributors named on the slides for 0.6.0 and 0.6.1.", options: { color: MUTED } },
  ], { x: MX+0.25, y: y + 0.1, w: 11.6, h: 6.94 - y - 0.16, fontFace: SANS, fontSize: 9.5, valign: "middle", margin: 0 });
  foot(s, "CHANGELOG.md [0.7.3] Thanks, and the [0.6.9]-[0.7.2] Thanks lines · merged pull requests on GitHub · thank you");
  notes(s, [
    "SOURCES (community). Refreshed 2026-12-22 on main b9ee05807.",
    "- CHANGELOG.md [0.7.3]: \"Nineteen community pull requests are in this release; the thanks below name them.\" Thanks: \"@thebrownhuman (Kotlin renamed imports, the Kotlin steering-locals walk, and Python class bases through captures: #1059, #1024, #1060), @pfalor (Rust impl Trait for Type on the shared base path: #1049), @shivam512262 (JS/TS generator function expressions: #1019), @samupitto (Go grouped parameters: #1078), @four1er (config-fence assignments in --scan-skill: #1021), @jflowers (Bash env reads in --flags, and the report behind it: #1026, #1015), @csy20 (Zig: #1058), @muayyad-alsadi (doc comments above attributes, ccx() and doc() in --graph-query, and the field reports behind the BASE.. range and the --help-task symbol cards: #1033, #1035, #1032, #1064, #1027), @pt-act (re-export callers, the --mcp-token warning, status-unread, workspace containment, the MCP watcher's denylist, and two comment fixes: #1050, #1051, #1036, #1025, #1081, #1076, #1077), @k0d3r1s (the --scan-skill report: #1010) and @WingedGuardian (the GCC memory report: #1040). Four of them are first-time contributors: @shivam512262, @pfalor, @four1er and @samupitto.\"",
    "- GCC figure: [0.7.3] \"With GCC, src/main.cpp peaks at 7.1 GiB instead of 10.2 GiB (#1040)\".",
    "- The card: [0.7.2] Thanks (@k0d3r1s, @LetMeSleep8h, @muayyad-alsadi, @pt-act, @csy20, @WingedGuardian, @wgordon17); [0.7.1] Thanks (@toasterbook88, @sharmis-tp, @SeddonShen, @THEjacob1000, @thebrownhuman, @HelloItsJustin, @pt-act, @IG-ABHINAV, @Aadithya-kl, @asxxb, @jflowers, @inverteum, @rdxrahul12, @shmuelremax870-dot); [0.7.0] Contributors (@jflowers, @SeddonShen, @pt-act, @LaimaWu, @conka8, @NopeCharon, @lennix1337, @zom-2018, @mpapis, @himanchalkaushale, reports @soarkit, @WingedGuardian, @SStonkSS1). Names already in the rows above are not repeated in the card.",
    "- 0.6.x names: the previous version of this slide (CHANGELOG.md [0.6.9] and [0.6.10] Thanks: @llvm-x86, @liziye627-design, @s0undt3ch, @rainhuang0220, @pguerrerolinares, @gucliti, @hnipps) and the dropped \"0.6.2 to 0.6.5\" slide (@andriytyurnikov, Ruby inheritance edges #325 and RSpec described_class #338; @lennix1337, Windows #44; @mpapis, --lsp).",
  ]);
}

/* ── S12b · the research inside ─────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// standing on giants", AMBER);
  title(s, "The research inside — classic and current");
  s.addText([
    { text: "50 repositories + 95 papers folded", options: { color: TEXT, bold: true } },
    { text: "  ·  and a labelled survey of 240 tools that contributed nothing, which says so — every row with the lesson taken and where it lives: docs/LINEAGE.md", options: { color: MUTED } },
  ], { x: MX, y: 1.58, w: 12.0, h: 0.34, fontFace: SANS, fontSize: 13, margin: 0 });
  const classics = [
    ["1976", "Cyclomatic complexity — McCabe", "the metric behind --hotspots"],
    ["1994", "Okapi BM25 — Robertson · Spärck Jones", "the lexical ranker (twice: subtoken+body, whole-name)"],
    ["1998", "Personalized PageRank — Page · Brin", "the headline importance signal"],
    ["2008", "Louvain modularity — Blondel et al.", "the module / community map"],
    ["2009", "Reciprocal Rank Fusion — Cormack et al.", "deterministic signal fusion (--rank-by=rrf)"],
    ["2011", "Readability model — Posnett · Hindle · Devanbu", "the lexical family of the quality panel"],
    ["2019", "Delta Maintainability Model — di Biase et al.", "--dmm: one comparable number per change"],
  ];
  let y = 2.05;
  for (const [yr, t, d] of classics){
    // 7 cards at 0.70 end at 6.87, clear of the footer; at 0.74 the last one ran under it.
    card(s, MX, y, 6.1, 0.62);
    s.addText(yr, { x: MX+0.16, y: y+0.04, w: 0.75, h: 0.54, fontFace: MONO, fontSize: 12, bold: true, color: AMBER, valign: "middle", margin: 0 });
    s.addText([
      { text: t + "\n", options: { color: TEXT, bold: true, fontSize: 11 } },
      { text: d, options: { color: MUTED, fontSize: 9.5 } },
    ], { x: MX+1.0, y: y+0.04, w: 5.0, h: 0.54, fontFace: SANS, valign: "middle", margin: 0 });
    y += 0.70;
  }
  const modern = [
    ["TDAD · arXiv 2603.17973", "a static test-map cut agent-caused regressions 6.08% → 1.82%; prose TDD instructions alone made agents WORSE → the shape of --test-gate"],
    ["What-to-Retrieve · arXiv 2503.20589", "retrieval selection beats retrieval volume for coding agents → the selection-over-dumping thesis"],
    ["LocAgent / Loc-Bench (2025)", "the localization metric (strict Acc@k) and the frozen 560-instance dataset behind the LocBench slides; every other slide names its own set"],
    ["scip-clang · Serena / clangd", "the compiler-grade oracle round 9 graded both tools against — an outside referee, not a rival"],
    ["tree-sitter", "the incremental GLR parsing substrate — 29 grammars vendored, one parser per thread"],   // Clojure CHANGELOG [0.6.8] (#349); Protocol Buffers changelog.d/proto-index.md
  ];
  notes(s, [
    "SOURCES (grammar count only)",
    "- 2026-12-22: \"29 grammars vendored\" — `ripwire --doctor` grammars loaded=29 expected=29 on the 0.7.3 binary; Smali (CHANGELOG.md [0.7.2], #596) and Zig ([0.7.3], #1058).",
    "- 2026-11-13: \"27 grammars vendored\" — Clojure, CHANGELOG.md [0.6.8] (#349, @tag-und-nacht), and Protocol Buffers, changelog.d/proto-index.md on main cd04d477e. The lines below are the count's history.",
    "- \"25 grammars vendored\" — CHANGELOG.md [0.6.2], \"### Added — GDScript (`.gd`), the 25th vendored grammar (parser version 108)\" (#233, @sclyde).",
    "- Before GDScript: 24 — merged: #126, merge commit 1ad9184a (PR body: \"vendored fwcd/tree-sitter-kotlin grammar\"). Before #126 the count was 23 (commit 680a0a3d); README.md on main 40a1895b says \"24 vendored grammars\".",
  ]);
  y = 2.05;
  for (const [t, d] of modern){
    card(s, 7.0, y, 5.6, 0.9, CARD2);   // 5 cards at 0.97 end at 6.83; at 1.03 the last one ran under the footer
    s.addText(t, { x: 7.2, y: y+0.06, w: 5.2, h: 0.3, fontFace: MONO, fontSize: 11, bold: true, color: CYAN, margin: 0 });
    s.addText(d, { x: 7.2, y: y+0.36, w: 5.2, h: 0.5, fontFace: SANS, fontSize: 9.5, color: MUTED, margin: 0 });
    y += 0.97;
  }
  foot(s, "counts gated in-repo: readmedriftcheck arm E derives them from LINEAGE.md's own tables — the lineage is the design rationale");
}

/* ── STL · how we got here ──────────────────────────────────────────────── */
{
  // One line per release, the headline each release's CHANGELOG.md summary leads with. In-sample figures are labelled.
  const s = p.addSlide(); bg(s);
  kicker(s, "// one line per release, from its CHANGELOG.md summary; in-sample figures say so", CYAN);
  title(s, "How we got here: 0.6.0 to 0.7.3", { size: 30 });
  const rel = [
    ["0.6.0", "09-11", "faster where it hurt: warm --grep on llvm-project 159.7 → 9.2 s; Kotlin and Dart"],
    ["0.6.1", "09-14", "resolves what it names: llvm-project's declined-call index 114 MB → 368 KB; Elixir, SCIP"],
    ["0.6.2–0.6.5", "09-21 – 09-27", "Windows (cl.exe), --lsp, GDScript and Astro; everyday questions 50 of 163 complete at 0.6.5 (in-sample)"],
    ["0.6.7 · 0.6.8", "10-11 · 10-19", "everyday 81, then 112 of 163 complete (in-sample); --for stops when the answer is complete"],
    ["0.6.9 · 0.6.10", "10-29 · 11-08", "hedged, not wrong: 129, then 132 of 163 complete (in-sample); multi-file 12 → 19 of 39"],
    ["0.7.0", "11-23", "held out, six tools: 126 of 213 questions complete in one call, the next best 68; llvm-project cold in 28 s"],
    ["0.7.1", "12-05", "answers that settle it: lookup page 1 −50.8 % bytes; llvm-project cold index 28.9 → 20.8 s"],
    ["0.7.2", "12-14", "large repos at speed: openclaw --callers after --for 34.4 → 5.8 s CPU; 0.84× cost per solved task (12-task slice)"],
    ["0.7.3", "12-22", "a learned --for ranking: function top-1 +7.81 points held out on Multi-SWE-bench (349); Zig"],
  ];
  let y = 1.7;
  for (const [v, d, what] of rel){
    const now = v === "0.7.3";
    row(s, y, 0.5, [
      { t: v,    w: 1.6,  color: now ? GREEN : CYAN, bold: true, mono: true, size: 12 },
      { t: d,    w: 1.45, color: MUTED, size: 10, mono: true },
      { t: what, w: 8.5,  color: now ? TEXT : MUTED, size: 11 },
    ], { fill: now ? CARD2 : CARD });
    y += 0.56;
  }
  foot(s, "CHANGELOG.md [0.6.0]–[0.7.3] · README \"Measured\" (in-sample, 163 questions) and \"How ripwire compares\" (held out, 213) · dates 2026");
  notes(s, [
    "SOURCES (how we got here) — CHANGELOG.md, each release's summary paragraph, main b9ee05807.",
    "- 0.6.0 (2026-09-11): \"Faster where it hurt. Warm --grep on llvm-project falls from 159.7 s to 9.2 s\"; Kotlin (#126) and Dart (#106).",
    "- 0.6.1 (2026-09-14): \"368 KB instead of 114 MB\" (llvm-project declined-call lists); Elixir; SCIP.",
    "- 0.6.2 (09-21): Windows cl.exe, --lsp, GDScript; 0.6.4 (09-25): Astro. README \"Measured\" table, everyday code questions (163) complete: 50 (0.6.5) / 81 (0.6.7) / 112 (0.6.8) / 129 (0.6.9) / 132 (0.6.10) — in-sample, as the README says.",
    "- 0.6.8: --for stops when complete. 0.6.10 (11-08 in CHANGELOG, tag 11-07): multi-file 12 → 19 of 39 (in-sample).",
    "- 0.7.0 (2026-11-23): README \"How ripwire compares\": complete 126 of 213 held-out questions vs 68 for the next tool; CHANGELOG [0.7.0] llvm cold 28 s.",
    "- 0.7.1 (2026-12-05): page-1 bytes -50.8 % on the dev-130 lookup set; llvm-project cold index 28.9 → 20.8 s (EVALS §2c).",
    "- 0.7.2 (2026-12-14): openclaw --callers after --for 34.4 → 5.8 s CPU; 0.84x cost per solved task on a 12-task L4 slice (90 % CI 0.72-0.95).",
    "- 0.7.3 (2026-12-22): Multi-SWE-bench, 349 held-out instances, fn@1 +7.81 [+1.61, +14.68]; Zig (#1058).",
  ]);
}

/* ── S12c · re-derive this deck ─────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// do not take any of it on trust", AMBER);
  title(s, "Every claim, and the command that re-derives it");
  const claims = [
    ["215 long flags · 48 slides",        "bash test/deckclaimcheck.sh"],
    ["every --flag named here exists",    "bash test/deckcheck.sh"],
    ["74.7% fewer element bytes",         "bash test/showcasecapturecheck.sh"],
    ["1137 gate scripts (counts snapshot 2027-01-01)", "bash test/manifestcheck.sh"], // gatecount
    ["50 repos · 95 papers · 240 surveyed","bash test/readmedriftcheck.sh"],
    ["the ten moments, any row",          "ripwire . --callers=SYM | wc -c"],
    ["the head-to-head table",            "bench/headtohead/r4-2026-08-06/"],
    ["the oracle round",                  "bench/headtohead/r9-2026-08-09/RESULTS.md"],
    ["the 0.7.0 table (reported)",        "docs/EVALS.md §2b; harness not yet in-repo"],
    ["speed and memory as of 0.7.1",      "docs/EVALS.md §2c (2026-12-05)"],
    ["16 kinds · 14 defect shapes",       "ripwire --help=all · src/quality.h, src/defectshape.h"],
    ["0.7.1-0.7.3, every figure and its set", "CHANGELOG.md; bench/learned/ for the ranking"],
  ];
  let y = 1.64;
  for (const [claim, cmd] of claims){
    row(s, y, 0.36, [
      { t: claim, w: 5.3,  color: TEXT, size: 11 },
      { t: cmd,   w: 6.2,  color: CYAN, size: 10.5, mono: true },
    ]);
    y += 0.39;
  }
  card(s, MX, 6.32, 12.09, 0.62, CARD2);
  s.addText([
    { text: "The deck is generated, and the generator is gated. ", options: { color: TEXT, bold: true } },
    { text: "present/deck5_ripwire_build.js is scanned for fabricated flags and its slide count is derived from its own addSlide() calls — a deck that drifts from the binary fails the suite.", options: { color: MUTED } },
  ], { x: MX+0.25, y: 6.41, w: 11.6, h: 0.46, fontFace: SANS, fontSize: 11, valign: "middle", margin: 0 });
  foot(s, "docs/EVALS.md is the source of truth; §7 is the counterexamples, §8 the claims this project refuses to make");
}

/* ── S13 · quickstart / close ───────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// sixty seconds to the first ranked map", CYAN);
  title(s, "Quickstart");
  card(s, MX, 1.95, 12.09, 1.55, CARD2);
  s.addText(
"git clone <repo> && cd ripwire\ncmake -S . -B build && cmake --build build -j     # hermetic: works with the network off\n./build/ripwire --help",
    { x: MX+0.25, y: 2.12, w: 11.6, h: 1.25, fontFace: MONO, fontSize: 13.5, color: TEXT, margin: 0 });
  const firsts = [
    ["ripwire .", "the ranked map — start here on any unfamiliar repo"],
    ["ripwire . --for=\"cache invalidation\"", "the task lens: what to touch, ranked"],
    ["ripwire . --callers=someFunction", "who calls it — with the honesty marker attached"],
    ["ripwire . --quality-panel", "is this code actually rotten? six evidence families, one shortlist"],
    ["ripwire . --quality-delta", "before you commit: what your change made worse (16 kinds), then --test-gate"],
    ["ripwire wrap claude", "wire it into your agent, in that agent's own config shape"],
  ];
  let y = 3.72;
  for (const [cmd, what] of firsts){
    chip(s, cmd, MX, y, 5.7, CYAN, { size: 12, h: 0.46 });
    s.addText(what, { x: 6.55, y: y, w: 6.1, h: 0.46, fontFace: SANS, fontSize: 11.5, color: MUTED, valign: "middle", margin: 0 });
    y += 0.54;
  }
  s.addText([
    { text: "ripgrep", options: { color: CYAN, bold: true } },
    { text: " for the speed. ", options: { color: TEXT } },
    { text: "tripwire", options: { color: AMBER, bold: true } },
    { text: " for the honesty. Apache-2.0.", options: { color: TEXT } },
  ], { x: MX, y: 7.0, w: 12.0, h: 0.45, fontFace: SANS, fontSize: 16, margin: 0 });
}

/* ── SAX · appendix divider ─────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix", AMBER);
  title(s, "Earlier results", { size: 40 });
  s.addText("Slides measured on earlier versions, kept with the version in the title. Each is superseded by a current slide in the main deck or records how a feature came to be; the numbers are true for the version named, not re-measured on 0.7.3.",
    { x: MX, y: 2.0, w: 10.5, h: 1.3, fontFace: SANS, fontSize: 16, color: MUTED, margin: 0 });
  foot(s, "proposed for review: the owner decides which of these stay");
}

/* ── S5n1 · answers, release by release ─────────────────────────────────── */
{
  // README.md's "Measured — Working toward the best code helper for agents" table, as shares of each set (the counts are
  // the table's; the percentages are arithmetic on them). In-sample questions: progress between releases, never held-out.
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix · 0.6.5 to 0.6.10, in-sample — same questions and grader", AMBER);
  title(s, "More answers complete in one call, 0.6.5 to 0.6.10", { size: 30 });
  const rel = ["0.6.5", "0.6.7", "0.6.8", "0.6.9", "0.6.10"];
  const pct = (xs, n) => xs.map((x) => Math.round(1000 * x / n) / 10);
  s.addChart("bar", [
    { name: "everyday (163)",        labels: rel, values: pct([50, 81, 112, 129, 132], 163) },
    { name: "spans several files (39)", labels: rel, values: pct([4, 4, 5, 12, 19], 39) },
    { name: "large repositories (56)",  labels: rel, values: pct([2, 5, 14, 23, 30], 56) },
  ], {
    x: MX, y: 1.62, w: 7.3, h: 4.75, barDir: "col", barGrouping: "clustered",
    chartColors: [CYAN, GREEN, AMBER],
    showValue: true, dataLabelPosition: "outEnd", dataLabelFormatCode: "0", dataLabelColor: TEXT, dataLabelFontSize: 9, dataLabelFontFace: SANS,
    catAxisLabelColor: TEXT, catAxisLabelFontSize: 11, catAxisLabelFontFace: MONO,
    valAxisLabelColor: MUTED, valAxisLabelFontSize: 9, valAxisMaxVal: 100, valAxisMinVal: 0, valAxisMajorUnit: 25, valAxisLabelFormatCode: '0"%"',
    valGridLine: { color: "232D3D", size: 0.5 }, catGridLine: { style: "none" },
    showLegend: true, legendPos: "t", legendColor: MUTED, legendFontSize: 10, legendFontFace: SANS,
    showTitle: false, plotArea: { fill: { color: BG } }, chartArea: { fill: { color: BG }, border: { color: BG } },
    barGapWidthPct: 50,
  });
  s.addText("% of each set answered completely: every required item in the first answer, nothing wrong", { x: MX, y: 6.42, w: 7.3, h: 0.28, fontFace: SANS, fontSize: 10, italic: true, color: MUTED, margin: 0 });
  const RX = 8.15, RW = W - MX - RX;
  const facts = [
    ["50 → 132", "of 163 everyday questions complete, 0.6.5 to 0.6.10", CYAN],
    ["3 → 0", "everyday answers that stated something wrong; 0 in every release since 0.6.7", GREEN],
    ["22.5 → 18.0 KB", "bytes per complete everyday answer; it fell to 15.1 KB in 0.6.9, then 0.6.10's larger answers bought more required items", MUTED],
  ];
  let y = 1.62;
  for (const [big, lbl, c] of facts){
    card(s, RX, y, RW, 1.0);
    s.addText(big, { x: RX+0.2, y: y+0.08, w: RW-0.4, h: 0.42, fontFace: MONO, fontSize: 18, bold: true, color: c, margin: 0 });
    s.addText(lbl, { x: RX+0.2, y: y+0.5, w: RW-0.4, h: 0.46, fontFace: SANS, fontSize: 9.5, color: MUTED, valign: "top", margin: 0 });
    y += 1.08;
  }
  card(s, RX, y, RW, 6.9 - y, CARD2);
  s.addText([
    { text: "Read it as progress, not as proof. ", options: { color: AMBER, bold: true } },
    { text: "ripwire was developed against these questions. Large repositories: envoy, nushell, terraform, cpython, vscode, cockroach and zed. The held-out comparison with other tools came with 0.7.0: its own slide, earlier in this deck.", options: { color: MUTED } },
  ], { x: RX+0.2, y: y+0.08, w: RW-0.4, h: 6.9 - y - 0.16, fontFace: SANS, fontSize: 10, valign: "middle", margin: 0 });
  foot(s, "README.md, \"Measured\": the answers-by-release table; its footnote defines complete / partial / none");
  notes(s, [
    "SOURCES (answers by release). README.md on main cd04d477e, section \"Measured\" → \"Working toward the best code helper for agents\": the table and the paragraph under it. CHANGELOG.md [0.6.10] summary carries the same 0.6.9 → 0.6.10 figures.",
    "- Everyday (163): complete 50 / 81 / 112 / 129 / 132 for 0.6.5 / 0.6.7 / 0.6.8 / 0.6.9 / 0.6.10. Several files (39): 4 / 4 / 5 / 12 / 19. Large repositories (56): 2 / 5 / 14 / 23 / 30. The chart plots each as a share of its set (arithmetic on the table's counts, rounded).",
    "- Wrong row: \"Everyday answers that stated something wrong | 3 | 0 | 0 | 0 | 0\".",
    "- Bytes: \"Bytes per complete answer (everyday / large repos) | 22.5 KB / 182 KB | … | 15.1 KB / 60 KB | 18.0 KB / 66 KB\"; footnote: the extra 0.6.10 bytes \"bought 10 more required items on everyday questions, 30 more on multi-file questions and 16 more on large repositories\".",
    "- Caveat, the README's own words: \"These are in-sample questions: ripwire was developed against them, so the table shows progress between releases, not held-out performance. A held-out comparison comes with 0.7.0.\"",
    "- The README footnote also states: the 0.6.5 to 0.6.8 columns are the numbers published with those releases (today's scripts read them 2, 1 and 1 partial answers lower); one everyday question complete in 0.6.9 reads none in 0.6.10 (textual-09, a true test edge counted as a wrong name by the mechanical check). The deck quotes the table as published.",
    "- 2026-12-22: the README still says \"A held-out comparison comes with 0.7.0\"; it came (README \"How ripwire compares\", docs/EVALS.md §2b), so the slide points to the 0.7.0 table slide instead of promising it.",
    "- NOT ON THIS SLIDE: answer counts measured on main after 0.6.10 (they live in orchestration notes, not in the repo), and any comparison with other tools (reserved for 0.7.0).",
  ]);
}

/* ── S5n2 · 0.6.9 and 0.6.10 at a glance ────────────────────────────────── */
{
  // Same four-quadrant listCard shape as 0.6.0 and 0.6.1. Window: v0.6.9 (2026-10-29) and v0.6.10 (2026-11-08). Every row is
  // from CHANGELOG.md's release summaries; the performance rows are per-PR percent changes on one machine, as those summaries say.
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix · 0.6.9 (2026-10-29) and 0.6.10 (2026-11-08); each row names its source", CYAN);
  title(s, "0.6.9 and 0.6.10: hedged, not wrong — and much lighter", { size: 30 });
  const CW = (W - 2*MX - 0.14) / 2, CH = 2.43, X2 = MX + CW + 0.14, Y2 = 1.72 + CH + 0.12;
  listCard(s, MX, 1.72, CW, CH, "hedged instead of confidently wrong", AMBER, [
    ["implementors", "a call through an interface-, trait- or abstract-typed receiver names the implementations that can run, with a floor when the list cannot be complete (0.6.9)", AMBER],
    ["no false coupling", "--arch, --deps, --cochange, --impact and --export=cc.json stop reporting coupling from edges the index never had (0.6.10)", AMBER],
    ["no namesake", "a Rust prelude call, a macro with no in-tree binding, a Python builtin no longer bind a same-named definition (0.6.10)", AMBER],
  ], { bigW: 1.75 });
  listCard(s, X2, 1.72, CW, CH, "answers that carry more", CYAN, [
    ["--defs", "which definitions a name binds, with the spelling that picks each one alone; member rows print their owner (0.6.9)", CYAN],
    ["--path bodies", "the middle hop of a short path, the route an unreached path names; hops print call site and signature (0.6.9, 0.6.10)", CYAN],
    ["--for reach", "registrations and what is registered under a key, a literal's sites, a --flag and its default, an add-a-new-X family, re-export hops (0.6.10)", CYAN],
  ], { bigW: 1.75 });
  listCard(s, MX, Y2, CW, CH, "lighter on large trees (percent, per PR)", GREEN, [
    ["−35 to −67 %", "warm CPU: vscode --deps −67 %, cockroach --for −57 %, envoy --deps −35 % (#542); TypeScript --deps a further −22 % (#554)", GREEN],
    ["about −48 %", "peak footprint of an index on macOS: envoy −49 %, cockroach −47 %, vscode −48 % (#497)", GREEN],
    ["−30 to −40 %", "a warm run's peak, now at or under the cold run's (#556); the include closure in an eighth of the memory (#505)", GREEN],
  ], { bigW: 1.75 });
  listCard(s, X2, Y2, CW, CH, "languages and reach", CYAN, [
    ["Rust · Go · C", "functions stored in struct fields join the calls through them; Rust crate::, super:: and mod paths resolve in their own crate", CYAN],
    ["C / C++", "quote includes resolve at the include roots a build passes; pointers to member functions; using and namespace aliases", CYAN],
    ["reST · Sphinx", "documents become real sections; --recall serves the best-matching part of an HTML page (#409)", CYAN],
  ], { bigW: 1.75 });
  foot(s, "performance rows: each PR's own measurement vs the build before it, one machine, not measured together · caches rebuild once");
  notes(s, [
    "SOURCES (0.6.9 and 0.6.10). CHANGELOG.md [0.6.9] and [0.6.10] release summaries on main cd04d477e.",
    "HEDGED — [0.6.9]: \"a call through an interface-, trait- or abstract-typed receiver names the implementors that can run, with a floor stated when the list cannot be complete; a by-name hedge needs an import; hedged hops are never counted as proven\". [0.6.10]: \"--arch, --deps, --cochange, --impact and --export=cc.json stop reporting coupling from edges the index never had\"; \"a Rust prelude call, a macro with no in-tree binding, and a Python call to a builtin or third-party name no longer bind a same-named definition\".",
    "ANSWERS — [0.6.9]: \"--defs=NAME[,NAME…] answers which definitions a name binds, with the spelling that picks each one alone; member rows print their owner (n=\\\"Owner.name\\\")\"; \"--path prints the bodies that hold its answer: the middle hop of a short path, the route an unreached path names\". [0.6.10]: \"--path and --connect hops print the call site, the call and the callee's signature\"; the --for reach list.",
    "LIGHTER — [0.6.10] \"Faster and lighter, as percent changes (each figure is that pull request's own measurement against the build just before it, on one machine; the changes were not measured together, and absolute seconds and megabytes come with the 0.7.0 table, measured on one other machine)\": vscode --deps -67 %, cockroach --for -57 %, envoy --deps -35 % (#542); TypeScript --deps a further 22 % (#554); index peak -49 / -47 / -48 % (#497); warm peak 30 to 40 % lower, at or under cold (#556); include closure an eighth (#505).",
    "LANGUAGES — [0.6.9] \"functions stored in struct fields joined to the calls through them in Go, Rust and C / C++\"; [0.6.10] \"Rust crate::, super::, self:: and mod x; resolve in the includer's own crate\", \"C / C++ quote includes resolve at the include roots a build passes\", \"C++ pointers to member functions, using and namespace aliases\", \"reST and Sphinx documents become real units and --recall serves the best-matching part of an HTML page\" (#409, @muayyad-alsadi).",
    "FOOTER — [0.6.10] \"Upgrade: caches rebuild once (kParserVer 301, kCacheVersion 49)\".",
  ]);
}

/* ── S5e · 0.6.0 at a glance ────────────────────────────────────────────── */
{
  // Four quadrants, one per theme of the release. The language quadrant is DATA: a change that lands later
  // adds a row to `langs`, and the card shares its height out among the rows.
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix · 0.6.0 (2026-09-11): since v0.5.0; each figure names its PR", CYAN);
  title(s, "0.6.0: faster where it hurt, clearer where it stops", { size: 32 });
  const CW = (W - 2*MX - 0.14) / 2, CH = 2.43, X2 = MX + CW + 0.14, Y2 = 1.72 + CH + 0.12;
  const langs = [
    ["Dart", "the 23rd grammar, by @calvinchengx: 71,726 symbols from flutter/packages' 3,706 .dart files, none among its 289 degraded parses (#75, #106)", CYAN],
    ["Kotlin", "by @xCatG: calls resolve between Kotlin and Java, both ways; no sanitizer finding across 501 real .kt files, deterministic on ~9,500 more (#126)", CYAN],
    ["any language", "Dart's landing caught six per-language arrays sized off the last enum by hand: an appended language dropped out of --skipped's census silently. Fixed for all.", AMBER],
  ];
  listCard(s, MX, 1.72, CW, CH, "two new languages", CYAN, langs, { bigW: 1.55 });
  listCard(s, X2, 1.72, CW, CH, "Rip'n Fast", CYAN, [
    ["159.7 → 9.2 s", "warm --grep on llvm-project: an inheritance cone rebuilt on every still-ambiguous receiver-typed call is now built once per type (#83)", GREEN],
    ["−19.9% CPU",    "cold parse on llvm-project, 194.1 → 155.6 s: child walks that went quadratic now use a cursor, output byte-identical (#127, #130)", GREEN],
    ["−27.6% CPU",    "warm --pack-task on go, 8.13 → 5.88 s: the tokenizer rebuilt on one header of NEON, AVX2 and scalar string kernels (#127)", GREEN],
  ]);
  listCard(s, MX, Y2, CW, CH, "honest where it counts", AMBER, [
    ["2,107 → 3",    "false callers of memgraph's SafeString::move: a std::move call no longer binds to your own code (#134)", AMBER],
    ["12/12 → 8/12", "commits --quality-delta gated, of 12 landed: true-positive share 2% → 12%, with 0 wrong rows (#127)", AMBER],
    ["13/25 → 0",    "harmful --help-task recommendations on the adversarial prose set; precision 0.797 → 1.000 (#127)", AMBER],
  ]);
  listCard(s, X2, Y2, CW, CH, "fewer tokens, nothing hidden", GREEN, [
    ["46,385 → 4,473",  "tokens for --help: one line per flag now, and every disclosure is still one call away (#92)", CYAN],
    ["6 → 50",          "--handoff symbols per code file (12 per prose file): containment 16% → 54%, purely additive (#127)", CYAN],
    ["pages, not cuts", "--doc-drift, --flags, --flip and --situ disclose their cuts and page; --situ lists every tests-to-run row (#127)", CYAN],
  ]);
  foot(s, "upgrade note: prebuilt x86-64 binaries now need an x86-64-v3 (AVX2-class) CPU, RHEL 10's own floor — the installer checks before it downloads and names what is missing; arm64 uses NEON (#127, #137, #138)");
  notes(s, [
    "SOURCES (0.6.0 at a glance). Window: after the v0.5.0 tag (commit bacfa3b7, 2026-09-07) through main 40a1895b. Merge dates read with gh: #83 2026-09-09, #92 2026-09-10, #106 (merge commit 6f91fed2) 2026-09-10, #127, #134, #136 (d752d953), #137 (f22081b0), #138 (688cc321), #135 (1187b7f3), #126 (1ad9184a), #141 (d8e788b1) and #140 (40a1895b) all 2026-09-11.",
    "- Title words “faster where it hurt”: the draft 0.6.0 release notes' heading. “Rip'n Fast”: README.md's H1, “Rip'n Fast. Fewer Tokens. Better Code.”",
    "A NEW LANGUAGE",
    "- Dart: merge commit 6f91fed2, “merge(dart): a 23rd grammar …” — “On flutter/packages (3,706 .dart files) this indexes 71,726 Dart symbols and none of that corpus's 289 degraded parses is a .dart file.” Lane by @calvinchengx (#75).",
    "- Six arrays: 6f91fed2 — “moves six per-language array extents off the spelled-out last enumerator (std::size_t( Lang::Elixir ) + 1) and onto model.h's kLangCount”; with two tallies reverted, --skipped over two .cpp and two .dart files “prints indexed=4 with a single <lang n=cpp …> row: two indexed files gone from the census, with nothing saying a row is missing.”",
    "- Kotlin — merged: #126, merge commit 1ad9184a (2026-09-11); PR body, PR author xCatG: “vendored fwcd/tree-sitter-kotlin grammar … a JVM interop bridge that resolves Kotlin↔Java calls bidirectionally”; “Zero ASan/UBSan/LSan findings across 501 real .kt files (8 local Android/JVM repos) … and ~9,500 additional .kt files across 5 larger real-world corpora (nowinandroid, compose-samples, architecture-samples, ktor, Signal-Android) — deterministic and well-formed on every one”. The quadrant heading “two new languages” is true as of that merge.",
    "RIP'N FAST",
    "- 159.7 → 9.2 s: PR #83 body, table “--grep | 159.7 s | 9.2 s” (warm, llvm-project); cause “recomputed on every still-ambiguous receiver-typed call”, “Each receiver type's cone is now computed once”.",
    "- −19.9%, 194.1 → 155.6 s: PR #127 body table, llvm-project cold map --no-cache, 194.14 → 155.60 CPU s, −19.9%, n=1, output identical. PR #130 body: “22 walks converted”. “byte-identical”: #127 “Every row cmp-identical between the two binaries.”",
    "- −27.6%, 8.13 → 5.88 s: PR #127 body table, go warm --pack-task, n=5, identical. Lane K: src/infra/strkern.h “(NEON/AVX2/scalar); the query-time tokenizer rewritten as mask algebra”.",
    "HONEST WHERE IT COUNTS",
    "- 2,107 → 3: PR #134 body, “memgraph --callers=SafeString::move | 2,107 | 3”.",
    "- 12/12 → 8/12, 2% → 12%, 0 wrong: PR #127 lane Q, “12 landed commits: 12/12 → 8/12 gating, TRUE 2% → 12%, WRONG → 0”.",
    "- 13/25 → 0, 0.797 → 1.000: PR #127 lane R, “harmful 13/25 → 0, precision 0.797 → 1.000”; the brief names the set “the adversarial prose set”.",
    "FEWER TOKENS, NOTHING HIDDEN",
    "- 46,385 → 4,473: PR #92 body, “46,385 → 4,473 tokens (10.4x)”, “Nothing is deleted”, “every disclosure one call away” (title).",
    "- 6 → 50 / 12, 16% → 54%: PR #127 lane H, “kHandoffSymbolsPerFile 6 → 50 code / 12 prose (containment 16 → 54%, additive)”.",
    "- Paging: PR #127 lane H2, “--doc-drift, --flags/--flip, --situ disclose their cuts and page; answer rows never page”; gate-pin note, “the 25-row cap on tests-to-run was RETIRED … the arm now asserts every row listed”.",
    "FOOTER",
    "- PR #127 body: “x86-64 floor is -march=x86-64-v3 (AVX2, BMI1/2, FMA — RHEL 10's own floor). Prebuilt Linux x86 binaries now require AVX2-class CPUs. NEON on arm64.”",
    "- The footer says “x86-64”, not “x86-64 Linux”, because of #137 (merge commit f22081b0, 2026-09-11): PR body, the macOS x86_64 cross-build “picked its flags from CMAKE_SYSTEM_PROCESSOR … Every x86_64 compile line got -mcpu=apple-m1 and no -march at all”, and now gets “-march=x86-64-v3”. So the floor is the x86-64 binaries', both OSes.",
    "- “the installer checks before it downloads and names what is missing” — #138 (merge commit 688cc321, 2026-09-11): PR body, “Before downloading, on x86_64 … Below v3, it stops before the download, lists the missing features, and points to a source build”; and INSTALL.md on main 40a1895b, “From 0.6.0 the prebuilt x86-64 binaries need an x86-64-v3 CPU (AVX2, BMI2, FMA and the rest of that level), roughly Intel Haswell (2013) or AMD Excavator (2015) and newer; the installer checks before it downloads.”",
  ]);
}

/* ── S5e2 · 0.6.1 at a glance ───────────────────────────────────────────── */
{
  // Same four-quadrant shape as 0.6.0. The theme of this release is not speed: it is that an answer
  // resolves what it NAMES, and states what it could not prove. Three of the four quadrants are honesty.
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix · 0.6.1 (2026-09-14): since v0.6.0; each figure names its PR", CYAN);
  title(s, "0.6.1: it resolves what it names, and says what it cannot prove", { size: 27 });
  const CW = (W - 2*MX - 0.14) / 2, CH = 2.43, X2 = MX + CW + 0.14, Y2 = 1.72 + CH + 0.12;

  listCard(s, MX, 1.72, CW, CH, "languages that resolve, not just parse", CYAN, [
    ["module · name · arity", "Elixir calls resolve to the module, name and arity they name, not by name alone: lexical aliases, filtered imports, default arguments, pipes, captures, delegates. Macro expansion and unquote stay documented limits (@henry-hz, #207)", CYAN],
    ["none → 79%",            "of occurrences matched on spring-petclinic: SCIP encodes a range two ways and ripwire read only the deprecated one, so every scip-java index was silently ignored and --scip changed nothing (@dpunosevac, #198)", GREEN],
  ], { bigW: 1.95 });

  listCard(s, X2, 1.72, CW, CH, "it says what it could not prove", AMBER, [
    ["89 of 4,322",   "answers shrank over every file:name selector on ripwire's own tree that selects only declarations — and NONE grew. A header selector kept a definition only when its file is the header or includes it, resolved path-precisely (#173)", AMBER],
    ["nine listing verbs", "now count what the proof dropped as unproven_defs=; all but two had answered from the declaration alone and printed a clean zero (#190, #195)", AMBER],
    ["not a safe edit", "an incompatible=\"0\" beside unproven_defs= is now STATED to be an incomplete read, on every verb that resolves a focus symbol, --edit-check included (#210)", AMBER],
  ], { bigW: 1.75 });

  listCard(s, MX, Y2, CW, CH, "every number carries its definition", CYAN, [
    ["graph_unindexed=", "shipped in 0.6.0 with no definition on three verbs, and under a compact legend on every XML verb but one (#169)", CYAN],
    ["and eight more",   "declined_calls=, unproven_defs=, pr_iters=, the map header's counts, --impact's blast-radius counts, --safe-delete's verdict fields and the community structure counts: each defined now (#185, #189, #203)", CYAN],
    ["pins follow prose", "the compact byte pins now follow the definitions, instead of a definition being trimmed to fit one pin; a budgeted --for that drops legend clauses NAMES the attributes it dropped (#174)", GREEN],
  ], { bigW: 1.95 });

  listCard(s, X2, Y2, CW, CH, "it fits in memory at llvm scale", GREEN, [
    ["114 MB → 368 KB", "the declined-call index on llvm-project. Candidate lists were stored once per call, so the structure grew with calls x candidates: 27.9 M entries. One copy per DISTINCT list makes it 9,879 lists and 62,359 entries (#208)", GREEN],
    ["every byte the same", "counts and output are unchanged by that change — the win is the structure, not the answer (#208)", MUTED],
  ], { bigW: 1.95 });

  foot(s, "the release ran against instruments registered before the work began: a frozen bank of 30 retrieval questions answered in ONE call on a 2,066-file corpus pinned at one commit, a six-step follow-up ladder with no model in the loop, and a separately registered held-out draw so a round cannot be tuned onto the bank it is graded on");
  notes(s, [
    "SOURCES (0.6.1 at a glance). Window: after the v0.6.0 tag through the 0.6.1 release commit. Every PR cited here is MERGED as of 2026-09-14; verified with gh pr view --json state.",
    "TITLE: the release's own theme. 0.6.0's slide was 'faster where it hurt, clearer where it stops'; this round's work was routing and shape rather than ranking, and three of its four quadrants are honesty, so the title says so.",
    "LANGUAGES",
    "- Elixir: #207, from issue #81, lane by @henry-hz. Parser version 95. 'Calls resolve to the module, name and arity they name, instead of by name alone: lexical aliases, filtered imports, default arguments, pipes, captures and delegates.' Nested modules and each target of a multi-target defimpl have separate identities. LIMITS, documented as such and NOT claimed fixed: macro expansion, __using__, and calls inside unquote(...) / bind_quoted:.",
    "- SCIP: #198, by @dpunosevac. 'SCIP writers encode an occurrence's range in one of two ways, and ripwire read only the deprecated one, so every index scip-java writes was silently ignored and --scip changed nothing. It now reads the typed form first, as scip.proto asks. On spring-petclinic the precise overlay went from no matches to 79% of occurrences.' The corpus is named on the slide because the figure is corpus-specific.",
    "IT SAYS WHAT IT COULD NOT PROVE",
    "- 89 of 4,322: #173. 'On ripwire's own tree, over every file:name selector whose selection is all declarations, the binary after #173 shrank 89 of 4,322 answers compared with the one before it, and grew none.' The population is the whole selector set, not a sample, which is why the claim can be one-directional.",
    "- The defect #173 fixed: the widening matched on the name and the enclosing scope, and that scope drops namespaces, so --callers=a/Store.h:putObject counted callB in b/Store.cpp, a caller of a DIFFERENT Store, and a free function matched on its name alone.",
    "- nine listing verbs: #190, #195 — unproven_defs= on --callers, --callees, --impact, --safe-delete, --path, --uses, --mentions, --verify and --affected. 'all but the first two had answered from the declaration alone and printed a clean zero'.",
    "- incompatible=\"0\": #210 — 'on every verb that resolves a focus symbol at all, --edit-check included, where an incompatible=\"0\" beside unproven_defs= is now stated to be an incomplete read rather than a safe edit'.",
    "EVERY NUMBER CARRIES ITS DEFINITION",
    "- graph_unindexed=: #169 — shipped in 0.6.0 with no definition on --lego, --verify and --nonlocal-state, and under --legend=compact on every XML verb except --connect.",
    "- the eight more, and the pins: #185, #189, #203. 'each is defined now, and the compact pins follow the definitions rather than the definitions being trimmed to fit one pin'.",
    "- the budgeted --for: #174 — 'A budgeted --for that drops legend clauses to fit its allowance now names the attributes whose definitions it dropped.'",
    "LLVM SCALE",
    "- 114 MB → 368 KB: #208. 'The call graph keeps, for every call the resolver declines to bind, the list of candidates it declined between. Those lists were stored once per call, so the structure grew with calls x candidates: 27.9 M entries, 114 MB, on llvm-project. One stored copy per distinct list makes that 9,879 distinct lists and 62,359 entries - 368 KB - with every count and every byte of output unchanged.'",
    "- The second row exists so the slide cannot be read as an output change. It is a structure change with byte-identical output, and saying so is the point.",
    "FOOTER (the instruments). From the release notes' Highlights: 'Three readouts, all registered before the work began, and none of them a model's opinion. A frozen bank of 30 retrieval questions, each answered in ONE call on a 2,066-file C++ corpus pinned at one commit, scored on the gold files the question's answer must name. A follow-up ladder over the same bank: six deterministic steps per tool, no model in the loop... And a held-out draw registered separately, so a round cannot be tuned onto the bank it is graded on.'",
    "NOT ON THIS SLIDE, DELIBERATELY: no competitor is named and no comparison is drawn (no head-to-head round has been re-run since this slide was written, and none is drawn here); no flag is named that the shipped --help does not carry (deckcheck); and the shape/routing figures are on the companion slide because they are re-measured on the instruments rather than argued from per-verb byte tables.",
  ]);
}

/* ── S5n4 · memory, release by release ──────────────────────────────────── */
{
  // docs/EVALS.md "Memory by release: warm --deps peak, v0.6.9 → v0.6.10 → main" (measured 2026-11-13 for this slide). PERCENT
  // ONLY: the machine is a shared 16 GB Apple M2 Pro laptop, and the project publishes absolute megabytes only from the 0.7.0 run on
  // another machine. The values below are the medians' percent change against v0.6.9, filled from that section's table.
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix · warm --deps peak, 0.6.9 → 0.6.10 → main 11-13, percent", GREEN);
  title(s, "Warm peak memory: about three quarters lower, 0.6.9 → 11-13", { size: 28 });
  const repos = [
    // [repo, language, files note, v0.6.10 %, main %]
    ["envoy", "C++", -57, -79],
    ["cockroach", "Go", -44, -74],
    ["vscode", "TypeScript", -51, -75],
  ];
  const BX = MX + 2.6, BMAX = 5.6;
  s.addText("peak footprint, % of v0.6.9's (shorter is lighter)", { x: MX, y: 1.66, w: 8.4, h: 0.3, fontFace: MONO, fontSize: 10.5, color: MUTED, margin: 0 });
  let y = 2.06;
  for (const [repo, lang, d10, dmain] of repos){
    card(s, MX, y, 8.4, 1.36);
    s.addText([{ text: repo + "\n", options: { color: TEXT, bold: true, fontSize: 14, fontFace: MONO } }, { text: lang, options: { color: MUTED, fontSize: 10 } }],
      { x: MX+0.2, y: y+0.12, w: 2.3, h: 1.1, fontFace: SANS, valign: "middle", margin: 0 });
    const bars = [["v0.6.9", 0, "3A4353"], ["v0.6.10", d10, CYAN], ["11-13", dmain, GREEN]];
    bars.forEach(([lbl, d, c], i) => {
      const by = y + 0.14 + i * 0.38, bw = BMAX * (100 + d) / 100;
      s.addText(lbl, { x: BX - 0.05, y: by, w: 0.85, h: 0.3, fontFace: MONO, fontSize: 9.5, color: MUTED, valign: "middle", margin: 0 });
      s.addShape("rect", { x: BX + 0.85, y: by + 0.06, w: bw * 0.68, h: 0.2, fill: { color: c }, line: { color: c, width: 0 } });
      s.addText(i === 0 ? "baseline" : (d > 0 ? "+" : "−") + Math.abs(d) + " %", { x: BX + 0.92 + bw * 0.68, y: by, w: 1.0, h: 0.3, fontFace: MONO, fontSize: 10.5, bold: i === 2, color: i === 0 ? MUTED : c, valign: "middle", margin: 0 });
    });
    y += 1.46;
  }
  const RX = 9.25, RW = W - MX - RX;
  card(s, RX, 1.66, RW, 2.6, CARD2);
  s.addText([
    { text: "Why it is a headline\n\n", options: { color: GREEN, bold: true, fontSize: 13 } },
    { text: "Every megabyte the tool holds is a megabyte not available to the agents running beside it. On a large repository, memory decides whether a code-graph tool can run on a laptop at all.", options: { color: MUTED, fontSize: 11 } },
  ], { x: RX+0.2, y: 1.78, w: RW-0.4, h: 2.4, fontFace: SANS, valign: "top", margin: 0 });
  card(s, RX, 4.38, RW, 2.48);
  s.addText([
    { text: "How it was measured\n\n", options: { color: AMBER, bold: true, fontSize: 13 } },
    { text: "Dev builds of the two release tags and main; one shared 16 GB Apple M2 Pro laptop; peak memory footprint (macOS /usr/bin/time -l), median of three warm runs per cell, binaries interleaved. Percent only. Absolute gigabytes, beside other tools, are in the 0.7.0 table (an earlier slide).", options: { color: MUTED, fontSize: 10.5 } },
  ], { x: RX+0.2, y: 4.5, w: RW-0.4, h: 2.3, fontFace: SANS, valign: "top", margin: 0 });
  foot(s, "docs/EVALS.md, \"Memory by release\": method, table and caveats · per-PR steps: CHANGELOG [0.6.10], changelog.d/");
  notes(s, [
    "SOURCES (memory by release). docs/EVALS.md section \"Memory by release: warm --deps peak, v0.6.9 → v0.6.10 → main\", added in this refresh (2026-11-13). Binaries: v0.6.9 (bedc0cdcf) and main (cd04d477e) built for it, v0.6.10 (ac869640e) the orchestrator's snapshot build; all plain dev builds, AppleClang.",
    "- Repos: the table harness's pinned checkouts of envoy (C++), cockroach (Go) and vscode (TypeScript). Argv: ( cd REPO; /usr/bin/time -l BIN REPO --cache=DIR --deps ); one cold run per binary writes its own cache, then three warm rounds with the binaries in rotating order; the figure is the median warm peak memory footprint.",
    "- PERCENT ONLY, by the owner's rule: absolute numbers for publication come only from the 0.7.0 run on another machine. The machine here is named by class: a shared 16 GB Apple M2 Pro laptop.",
    "- Per-PR measurements of the same steps: CHANGELOG [0.6.10] (#497 index peak about halved; #556 warm peak 30-40 % lower); changelog.d/mem-ref-shrink.md (reference rows 264 → 144 B).",
    "- 2026-12-22: the third bar is main at cd04d477e (2026-11-13), labelled \"11-13\" now that main has moved through 0.7.0-0.7.3; the absolute figures the old text promised for 0.7.0 are published (README \"How ripwire compares\", Memory; docs/EVALS.md §2b-§2c).",
    "- Framing (\"memory not available to the agents\"): the owner's 0.7.0 direction, memory as a headline column; no peer number is on this slide.",
  ]);
}

/* ── S7 · locbench ──────────────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix · August 2026, before 0.4.0 — held-out, repo-disjoint, frozen dataset", AMBER);
  title(s, "Routing the ranker: +33 points (August 2026)", { size: 32 });
  s.addChart("bar", [{
    name: "strict file@10",
    labels: ["pre-routing baseline", "routed --for (shipping)"],
    values: [27.6, 60.9],
  }], {
    x: MX, y: 2.1, w: 6.3, h: 3.9, barDir: "col",
    chartColors: ["3A4353", GREEN],
    showValue: true, dataLabelPosition: "outEnd", dataLabelFormatCode: "0.0", dataLabelColor: TEXT, dataLabelFontSize: 15, dataLabelFontFace: SANS,
    catAxisLabelColor: TEXT, catAxisLabelFontSize: 12.5, catAxisLabelFontFace: SANS,
    valAxisLabelColor: MUTED, valAxisLabelFontSize: 10, valAxisMaxVal: 70, valAxisMinVal: 0,
    valGridLine: { color: "232D3D", size: 0.5 }, catGridLine: { style: "none" },
    showLegend: false, showTitle: false, plotArea: { fill: { color: BG } }, chartArea: { fill: { color: BG }, border: { color: BG } },
    barGapWidthPct: 80,
  });
  const rows = [
    ["+33.33pp", "paired delta, 243 held-out instances in 78 repository clusters", GREEN],
    ["+25.00pp", "clustered-bootstrap 95% lower bound — the honest floor", GREEN],
    ["−39.4%", "token ceiling for that gain", CYAN],
    ["+3.4%", "warm latency for that gain", MUTED],
  ];
  let y = 2.1;
  for (const [n, l, c] of rows){
    card(s, 7.3, y, 5.3, 0.86);
    s.addText(n, { x: 7.5, y: y+0.06, w: 1.75, h: 0.74, fontFace: SANS, fontSize: 21, bold: true, color: c, valign: "middle", margin: 0 });
    s.addText(l, { x: 9.3, y: y+0.06, w: 3.2, h: 0.74, fontFace: SANS, fontSize: 11, color: MUTED, valign: "middle", margin: 0 });
    y += 0.98;
  }
  foot(s, "bench/locbench/ — czlll/Loc-Bench_V1, 560 rows, JSON SHA-256 pinned in dataset.lock; metric code = LocAgent's strict Acc@k");
}

/* ── S7b · speed, on numbers you can reproduce ──────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix · August 2026, before 0.4.0 — superseded by 0.7.1's figures", CYAN);
  title(s, "Fast enough to call on reflex (August 2026)");
  const cols = [
    ["0.213 s", "cold — nothing to an answer: parse, rank, reply, no cache (r4)", CYAN],
    ["0.108 s", "warm query, median — against aider's 2.920 s (r4)", CYAN],
    ["0.31 s",  "index build — against repowise's 34.0 s, worst case 352 s (r4)", GREEN],
    ["49.8 ms", "warm query on this repo — against a clangd LSP's 3,760 ms (r9)", GREEN],
  ];
  let sx = MX;
  for (const [n, l, c] of cols){
    card(s, sx, 1.9, 2.93, 1.68);
    stat(s, n, l, sx+0.08, 2.06, 2.77, c, { bsize: 30, bh: 0.62, lsize: 10 });
    sx += 3.05;
  }
  card(s, MX, 3.78, 5.95, 2.42);
  s.addText("Where the second goes", { x: MX+0.22, y: 3.92, w: 5.5, h: 0.34, fontFace: SANS, fontSize: 14, bold: true, color: TEXT, margin: 0 });
  s.addText([
    { text: "Cold profiles are tree-sitter parse plus tag-query capture — not graph math. Resolve and PageRank together are a small fraction of the run, and the ranking was never the bottleneck.\n\n", options: { color: MUTED } },
    { text: "Which is why the wins came from removing work, not micro-optimising it: demand-driven side captures, five whole-AST passes fused into one pre-order walk, a calibrated per-worker parse reserve.", options: { color: MUTED } },
  ], { x: MX+0.22, y: 4.3, w: 5.5, h: 1.8, fontFace: SANS, fontSize: 11.5, margin: 0 });

  card(s, 6.75, 3.78, 5.85, 2.42);
  s.addText("Two opt-in faster builds", { x: 6.97, y: 3.92, w: 5.4, h: 0.34, fontFace: SANS, fontSize: 14, bold: true, color: TEXT, margin: 0 });
  s.addText([
    { text: "LTO is on by default. PGO is a script away and buys 14–25% cold.\n\n", options: { color: MUTED } },
    { text: "Both are opt-in performance, not opt-in correctness: ", options: { color: MUTED } },
    { text: "the output stays byte-identical across build flavours", options: { color: CYAN, bold: true } },
    { text: " — the determinism gate runs on both, and CI builds a plain flavour too, because NDEBUG once compiled a whole class of degrade-path checks out of existence.", options: { color: MUTED } },
  ], { x: 6.97, y: 4.3, w: 5.4, h: 1.8, fontFace: SANS, fontSize: 11.5, margin: 0 });
  foot(s, "every card above comes from a committed harness — bench/headtohead/r4-2026-08-06/ and r9-2026-08-09/ (August 2026, before 0.6.0) — current: the 0.7.1 speed and memory slide");
}

/* ── S7c · the ten moments ──────────────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix · EVALS §5, pinned 2026-08-08 (--for row 08-22), before 0.4.0", CYAN);
  title(s, "Ten everyday moments and their cost (August 2026)", { size: 32 });
  const moments = [
    ["Orient me in this repo",                 "ripwire .",                    "~5.6K",   "~20K–25K",    "3.6×–4.5×"],
    ["Where is X handled?",                    "--for=\"…\"",                  "~2.1K",   "~4.9K–20K",   "2.3×–9.3×"],
    ["What do I already know?",                "--recall=\"…\"",               "~15K",    "~445K",       "29.2×"],
    ["Set me up for this task",                "--pack-task=\"…\"",            "~2.1K",   "~16K–80K",    "7.7×–37.7×"],
    ["Show me this one function",              "--expand=SYM --top-k=0",       "~260–16.5K", "~43K–174K", "2.6×–670×"],
    ["Who calls this function?",               "--callers=SYM",                "~580",    "~40K–52K",    "69.2×–89.1×"],
    ["Is it safe to change this?",             "--impact=SYM + --uses=SYM",    "~1.3K",   "~18K",        "14.4×"],
    ["I have a stack trace",                   "--from-trace=FILE",            "~1.4K",   "~124K–298K",  "86.9×–208.6×"],
    ["I changed these files — tests? radius?", "--situ",                       "~410",    "~3K–132K",    "7.3×–324.2×"],
    ["Review this PR/diff",                    "--pr-context=REF",             "~1.9K",   "~4.8K–51K",   "2.6×–27.5×"],
  ];
  row(s, 1.66, 0.34, [
    { t: "Ask it",       w: 3.25, color: MUTED, size: 10, bold: true },
    { t: "Command",      w: 2.45, color: MUTED, size: 10, bold: true, mono: true },
    { t: "ripwire",      w: 1.45, color: MUTED, size: 10, bold: true, align: "right" },
    { t: "naive read",   w: 1.8,  color: MUTED, size: 10, bold: true, align: "right" },
    { t: "savings",      w: 2.3,  color: MUTED, size: 10, bold: true, align: "right" },
  ], { fill: BG });
  let y = 2.04;
  for (const [ask, cmd, rw, naive, save] of moments){
    row(s, y, 0.42, [
      { t: ask,   w: 3.25, color: TEXT,  size: 10.5 },
      { t: cmd,   w: 2.45, color: CYAN,  size: 9.5, mono: true },
      { t: rw,    w: 1.45, color: CYAN,  size: 10.5, mono: true, bold: true, align: "right" },
      { t: naive, w: 1.8,  color: MUTED, size: 10.5, mono: true, align: "right" },
      { t: save,  w: 2.3,  color: GREEN, size: 10.5, mono: true, bold: true, align: "right" },
    ]);
    y += 0.47;
  }
  s.addText([
    { text: "Figures are ~tokens (≈ bytes/4). Every row is scored same-correct-answer-or-it-doesn't-count — both sides were checked, not assumed — and every ratio is a ", options: { color: MUTED } },
    { text: "range", options: { color: TEXT, bold: true } },
    { text: ": the cheap end and the honest end of what an agent would actually read, never the single most flattering number. Absolute counts belong to the corpus AT THE PIN — .gitignore became a crawl default on 2026-09-03, which moved what a re-run reads; the commands, not the constants, are what reproduces.", options: { color: MUTED } },
  ], { x: MX, y: 6.78, w: 12.09, h: 0.62, fontFace: SANS, fontSize: 10, margin: 0 });
}

/* ── S9b · how complete is the graph ────────────────────────────────────── */
{
  const s = p.addSlide(); bg(s);
  kicker(s, "// appendix · August 2026, parser versions 48–52", AMBER);
  title(s, "Four resolver levers accepted, one rejected (August 2026)", { size: 30 });
  const levers = [
    ["macro edges",       "kParserVer 48", "function-like #define invocations land role=\"macro\" edges on disclosed-degraded symbols", GREEN],
    ["fn-pointer bindings","kParserVer 49", "calls through unambiguous local function-pointer bindings now resolve", GREEN],
    ["using-declarations","kParserVer 51", "re-exports emit role=\"import\" references — r9 loss bucket 1", GREEN],
    ["shadow suppression","kParserVer 52", "a local variable shadowing a function name stops stealing its use-sites — r9 loss bucket 2", GREEN],
    ["RTA-lite",          "reverted",      "instantiation-filtered CHA cone: refuted TWICE — the instantiated set crossed namespaces, and narrowed calls LOST their amb= mark", RED],
  ];
  let y = 1.8;
  for (const [n, ver, what, c] of levers){
    row(s, y, 0.66, [
      { t: n,    w: 2.15, color: c, bold: true, size: 12 },
      { t: ver,  w: 1.45, color: MUTED, size: 10.5, mono: true },
      { t: what, w: 8.0,  color: c === RED ? TEXT : MUTED, size: 11 },
    ], { fill: c === RED ? CARD2 : CARD });
    y += 0.74;
  }
  card(s, MX, 5.55, 5.95, 1.15);
  s.addText([
    { text: "The two r9 levers, against the compiler oracle: ", options: { color: TEXT, bold: true } },
    { text: "site precision 0.9046 → 0.9136, recall 0.9285 → 0.9412.", options: { color: GREEN, bold: true } },
  ], { x: MX+0.22, y: 5.68, w: 5.5, h: 0.92, fontFace: SANS, fontSize: 11.5, valign: "middle", margin: 0 });
  card(s, 6.75, 5.55, 5.85, 1.15, CARD2);
  s.addText([
    { text: "The fn-pointer lever raised unresolved= by 1,039. Disclosure, not regression: ", options: { color: AMBER, bold: true } },
    { text: "call sites the resolver now RECOGNIZES but refuses to resolve are counted instead of silently ignored.", options: { color: MUTED } },
  ], { x: 6.97, y: 5.68, w: 5.4, h: 0.92, fontFace: SANS, fontSize: 11, valign: "middle", margin: 0 });
  foot(s, "bench/resolverround/RESULTS.md — per-lever attribution; RTA-lite's rejection is written up in docs/EVALS.md §7");
}

p.writeFile({ fileName: require("path").join(__dirname, "ripwire-showcase.pptx") })
  .then(() => console.log("WROTE ripwire-showcase.pptx"));
