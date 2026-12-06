#pragma once
// HELP TOPICS (lane WORKFLOW-TEXT-DIET, 2026-12-06). `ripwire --help=TOPIC` (or `ripwire --help TOPIC`) prints one task's page:
// when to use it, 2-4 commands that run as written from the repo root, what to do with the answer, when to stop. Add
// `--legend=full` for the detailed page: the same text, then each command's full flag entry (the --help=--FLAG text, one
// source), the command that prints the answer's legend, and worked examples. `--legend=compact|full` is the switch every
// answer already takes for terse vs full definitions, so the help pages use it rather than a new flag.
// WHY: the skill listing rode in every Claude Code session (4,436 B) and was invoked in 0 of 48 L4-BASE-071 sessions, so the
// lean skill descriptions point here instead of carrying the detail. Bare `ripwire --help` lists the topics first.
// test/helptopicscheck.sh runs every command printed on every page (both levels) on a fixture repo; a NAME in a command is the
// one placeholder, filled with a fixture symbol. It holds each concise page to 15 lines and 1,200 B.
#include <array>
#include <string_view>

namespace rw::helptopics
{

struct Topic
{
    std::string_view                name;      // what follows --help=
    std::string_view                summary;   // its line in the bare --help topic list
    std::string_view                concise;   // the default page
    std::array<std::string_view, 4> flags;     // the flags its commands use ("" ends the list): the detailed page's full entries
    std::string_view                legendKey; // `ripwire --legend-dict=KEY` prints its answer's legend (core: the definitions every answer shares)
    std::string_view                examples;  // the detailed page's worked examples
};

inline constexpr Topic kTopics[] = {
    { "orient", "landing cold in a repo or subsystem; \"how does X work / where is Y\"",
      "Use before opening files in code you do not know yet.\n"
      "Run one, from the repo root:\n"
      "  ripwire .                            the ranked map: subsystems, entry points, what matters\n"
      "  ripwire . --for='how does X work'    the code for one question, ranked, with path:L-E ranges\n"
      "Then: Read every listed range in ONE turn of parallel Reads (offset/limit), not whole files.\n"
      "Stop: when those ranges answer it; search on your own only for what the answer marks missing.\n",
      { "--for", "", "", "" }, "core",
      "  ripwire . --for='where is the retry policy set'   ask the question word for word, names from the issue verbatim\n"
      "  ripwire . --for='how does parsing work'            a page cut short says next=: run that to see the rest\n" },
    { "navigate", "a symbol you can name: where it is, who calls it, its body, what breaks",
      "Use when you know the name (NAME below) and need one fact about it.\n"
      "Run the one that fits:\n"
      "  ripwire . --defs=NAME       where NAME is defined (file:line, kind)\n"
      "  ripwire . --callers=NAME    who calls it, one hop\n"
      "  ripwire . --impact=NAME     everything a change to it can break (transitive)\n"
      "  ripwire . --expand=NAME     its body plus the signatures it calls\n"
      "Then: edit from the body it prints; if your Edit needs a prior Read, Read only lines l..e.\n"
      "Stop: one verb answers one question.\n",
      { "--defs", "--callers", "--impact", "--expand" }, "callers",
      "  ripwire . --impact=NAME     \"is it safe to change NAME?\": one call, not --callers then --impact\n"
      "  ripwire . --callers=NAME    the answer's sel= spelling names one definition when NAME has several\n" },
    { "find-bug", "a symptom (crash, wrong output, failing test, error text) and no idea where",
      "Use when you have the symptom but not the code.\n"
      "Run one:\n"
      "  ripwire . --grep='the error text'      every site of a literal string, ranked\n"
      "  ripwire . --situ                       \"my last edit broke it\": the change, its reach, its tests\n"
      "  ripwire . --for='why does X fail'      candidates for a described failure\n"
      "Then: Read the top-ranked range first; one clear hit plus one focused Read is usually enough.\n"
      "Stop: when you can name the line that is wrong.\n",
      { "--grep", "--situ", "--for", "" }, "grep",
      "  ripwire . --grep='KeyError: name'      paste the error text as printed, quotes and all\n"
      "  ripwire . --situ                       compares the working tree with HEAD; no flag needed\n" },
    { "fresh-eyes", "risk in code you did not write: hotspots, dead code, clones",
      "Use when inheriting a module or planning a refactor.\n"
      "Run the lens you need:\n"
      "  ripwire . --hotspots     where change and complexity pile up\n"
      "  ripwire . --dead-code    code nothing reaches\n"
      "  ripwire . --clones       near-duplicate functions\n"
      "Then: Read only the ranked ranges it lists.\n"
      "Stop: one lens, one call.\n",
      { "--hotspots", "--dead-code", "--clones", "" }, "hotspots",
      "  ripwire src --hotspots   point it at a directory to stay inside one subsystem\n" },
    { "before-you-build", "about to write a function, helper, test or feature",
      "Use before writing new code, so you reuse what exists.\n"
      "Run:\n"
      "  ripwire . --exemplar='what it does in plain words'    the existing code to reuse or imitate\n"
      "  ripwire . --for='the feature in plain words'          where the feature would go\n"
      "Then: reuse or imitate what it names; write new code only for what is missing.\n"
      "Stop: one --exemplar call per thing you write.\n",
      { "--exemplar", "--for", "", "" }, "exemplar",
      "  ripwire . --exemplar='parse a duration like 5m into seconds'   describe what it does, not its name\n" },
    { "change-check", "is a change safe: the callers it breaks, the tests to run",
      "Use after editing, when a signature or behaviour changed.\n"
      "Run:\n"
      "  ripwire . --edit-check=NAME    the callers your change to NAME now breaks\n"
      "  ripwire . --test-gate          the tests that reach the working-tree diff (exit 4: run them)\n"
      "Then: fix the callers it names; run the tests it lists.\n"
      "Stop: a body-only fix that keeps every signature needs neither.\n",
      { "--edit-check", "--test-gate", "", "" }, "edit-check",
      "  ripwire . --edit-check=NAME    run it after the edit: it compares NAME with git HEAD\n" },
    { "quality-bar", "what your change made worse, before you call it done",
      "Use once, before saying done.\n"
      "Run:\n"
      "  ripwire . --quality-delta      only what the working-tree change made WORSE than HEAD\n"
      "Then: fix the rows that gate (gating=1; exit 2). The others are information.\n"
      "Stop: after one pass; do not re-run it to chase rows that do not gate.\n",
      { "--quality-delta", "", "", "" }, "quality-delta",
      "  ripwire . --quality-delta      after a commit, BASE..HEAD forms compare two refs (see the flag entry)\n" },
    { "write-tests", "add tests to existing code that has none",
      "Use when adding a safety net to untested code.\n"
      "Run:\n"
      "  ripwire . --seams              untested cross-module edges, ranked\n"
      "  ripwire . --callers=NAME       the outside contract a test of NAME should pin\n"
      "Then: write one test per seam it ranks first.\n"
      "Stop: one pass per target.\n",
      { "--seams", "--callers", "", "" }, "seams",
      "  ripwire . --seams              the top rows are the edges a single test covers most\n" },
};

[[nodiscard]] inline constexpr const Topic* find( std::string_view name ) noexcept
{
    for( const Topic& t : kTopics )
    {
        if( t.name == name )
        {
            return &t;
        }
    }
    return nullptr;
}

} // namespace rw::helptopics
