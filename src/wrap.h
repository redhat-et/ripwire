#pragma once
#include "infra/emit.h" // rw::emitTo / emitRaw / formatTo — THE emitter and its siblings
#include <string_view>       // %.*s (precision, pointer) collapses to one view


// wrap.h — `ripwire wrap <agent>`: print the copy-paste recipe that wires ripwire into a coding
// agent's loop. The adoption pattern from the competitive scan: get the deterministic map/MCP IN
// FRONT of the agent instead of waiting to be invoked by hand. Pure — prints to stdout, no side
// effects, no config mutation (the user reviews + runs it), deterministic. MCP-speaking agents get
// the server stanza; aider (no MCP) gets the repo-map-as-read-only-context recipe.
//
// P1-C: before printing the recipe, scan ./skills and .agents/skills for CRITICAL findings.
// CRITICAL → stderr warning + return 1 (unless --force in argv). WARN → print + continue.

#include "mcp.h"       // kMcpVerbTable / kMcpVerbCount — the single source of truth for the MCP verb list (A4-S2)
#include "infra/os.h"  // rw::os::access — wrapCommandToken (2026-09-06); wrapScanSkillDir names a skills folder it cannot enter
#include <algorithm>
#include <cstdint>
#include <span>
#include <utility>
#include <cerrno>
#include <cstring>    // std::strerror — the unreadable-folder WARN
#include "skillscan.h"
#include "infra/tablelookup.h"   // findByField — shared with ingest's lookupLang
#include "infra/jsonesc.h"       // escapeMcp — the stanza command is a path, and a path is bytes JSON must escape

#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace rw
{

// Render kMcpVerbTable as three comma-joined, grouped lines (read / flagship-reflex / edit) for
// the wrap recipe's "verbs the agent can then call mid-task" comment block. Derives from the
// same table mcp.h's tools/list JSON is kept in sync with — see the A4-S2 comment on
// kMcpVerbTable — so a verb can't ship without appearing here. Returns text ready to be printed
// one line at a time by the caller (each line already has no trailing newline). The first line is the
// header with the count. `mask` (--mcp-tools) keeps only the listed verbs, and a group left empty drops its line.
inline std::vector<std::string> wrapVerbGroupLines( McpToolMask mask = kMcpAllToolsMask )
{
    std::string readLine, reflexLine, editLine;
    for( const McpVerbInfo& v : kMcpVerbTable )
    {
        if( ( ( mask >> mcpToolIndex( v.name ) ) & 1u ) == 0 )
        {
            continue;
        }
        std::string* line = ( v.group == McpVerbGroup::Read )           ? &readLine
                           : ( v.group == McpVerbGroup::FlagshipReflex ) ? &reflexLine
                                                                          : &editLine;
        if( !line->empty() )
        {
            *line += ", ";
        }
        *line += v.name;
    }
    std::vector<std::string> lines{ "# verbs the agent can then call mid-task (" + std::to_string( std::popcount( mask ) ) + " total):" };
    for( const auto& [ label, names ] : { std::pair{ "#   read:             ", &readLine },
                                          std::pair{ "#   flagship reflex:  ", &reflexLine },
                                          std::pair{ "#   edit:             ", &editLine } } )
    {
        if( !names->empty() )
        {
            lines.push_back( label + *names );
        }
    }
    return lines;
}

// What every recipe lists about the server: the grouped verb lines (header first) and the --mcp-tools argument to
// write into its command ("" = none, the default server).
struct WrapListing
{
    std::vector<std::string> verbLines;
    std::string              toolsArg;
    bool                     toolsGiven = false;   // the user typed --mcp-tools=…; their list (even `full`) beats a row's default
};

// ── THE AGENT REGISTRY ───────────────────────────────────────────────────────────────────────────
// One row per agent. Adding an agent is a ROW, not a branch.
//
// WHY. Agent identity was branched on in ~30 places across 7 files, and this file alone held three
// parallel lists — context file, detection root, and an if/else recipe chain — kept in agreement by
// hand. Two contributor PRs (#46, #51) adding one agent had to touch all of them.
//
// COMMON vs SPECIFIC. The eighteen SKILL.md files are COMMON: every agent here reads the same
// `name:`/`description:` frontmatter and the same body, so there is one copy of the content and no
// per-agent fork of it. What genuinely varies is a handful of facts, and those are columns. Recipe
// PROSE stays per-agent below, because a TOML stanza is not a JSON stanza and pretending otherwise
// ships a config that parses and does nothing — the exact failure opencodewrapcheck.sh exists for.
//
// PRIMARY is separate from MCP FORM. What we RECOMMEND is a different question from how the agent's
// MCP config is SPELLED. Conflating them is how the codex recipe came to carry a "CLI-first" header
// above a body that emitted only TOML. Where an agent can shell out, the CLI is the recommendation:
// it costs zero context until invoked, whereas a registered MCP server's verb schemas are resident
// every turn whether a verb is called or not (docs/EVALS.md §5). The MCP form is still emitted.
//
// A SHARED ROOT IS A REPEATED VALUE, NEVER A SPECIAL CASE. Codex and openclaw both discover
// ~/.agents/skills; openclaw's own docs call it a "compatibility skill root".
//
// CAVEATS ARE A COLUMN. A root can be conditional — openclaw excludes ~/.agents/skills entirely when
// OPENCLAW_STATE_DIR is not the default ~/.openclaw. Flattening that away would make this tool claim
// support it cannot deliver, so the condition is carried on the row and printed to the user.
enum class WrapPrimary : std::uint8_t { Cli, Mcp, RepoMap };
enum class McpForm     : std::uint8_t { None, CliAdd, Json, Toml, JsonMcpKey };

struct AgentTarget
{
    std::string_view name;
    std::string_view displayName;   // the PRODUCT name. Lost when a shared emitter replaced per-agent
                                    // branches: "ripwire -> openclaw" and "-> Claude Code" are not the
                                    // same sentence, and the branch that knew the difference is gone.
    std::string_view contextFile;
    std::string_view contextNote;   // the rest of the truth about contextFile — a second path it is also
                                    // read from, or WHOSE file it is. openclaw needs this one badly.
    std::string_view homeDir;
    std::string_view skillsRoot;    // "" when this repo owns no verified discovery path
    std::string_view skillsFlag;    // installer flag selecting that root ("" = installer default)
    bool             hookSlot;
    WrapPrimary      primary;
    McpForm          mcpForm;
    std::string_view mcpAddPre;    // McpForm::CliAdd only: the command up to where the path goes
    std::string_view mcpAddPost;   //                     ... and the remainder after it
    std::string_view caveat;
    std::string_view subagentBrief;    // "" = the agent has no subagents this repo routes. Otherwise the paste-ready block its use-when blurb adds to
                                       // the parallel-agents line (after kSubagentBriefLead), for an orchestrator to copy into each subagent's brief
                                       // (lane HK2, 2026-11-21, rulings 145/148: a subagent sees its brief; Claude Code's Explore and Plan
                                       // subagents do not load CLAUDE.md at all, and the ones that do were measured not to act on it unless
                                       // the brief says so). A string COLUMN, placed before the bool, because test/agenttablecheck.sh (L)
                                       // reads readBeforeEdit as the LAST true/false on a row. test/subagentroutecheck.sh (K) holds it.
    bool             readBeforeEdit;   // the agent can REFUSE a native Edit on a file it has not Read (codex, opencode, Gemini CLI: never,
                                       // checked in their sources 2026-09-28. Claude Code: ONLY for a path OUTSIDE its working directory —
                                       // corrected 2026-11-21, ruling 143: lane GR1 §4 found 4 "File has not been read yet" refusals in 283
                                       // Edits, all outside the session cwd, and 7 unread in-cwd Edits all accepted, on 2.1.209; the
                                       // programme's own probes agree, LANE_CONSTRAINTS §13.2-13.4). true = route an edit through "a body
                                       // ripwire delivered -> native Edit; a ranged Read only for what was not delivered, and always outside
                                       // the working directory" and register the MCP server WITHOUT the three edit twins
                                       // (kReadBeforeEditToolsProfile); false = the whole-symbol edit verbs skip a Read, so keep them. A COLUMN,
                                       // so a new agent row decides it and no code names the agent. test/agenttablecheck.sh (L) holds both ways.
    std::string_view jsonConfigPath = {};   // command/args clients (McpForm::Json)
    std::string_view jsonServersKey = "mcpServers";
};

// THE THREE-MOMENT BRIEF BLOCK (lane HK2, 2026-11-21): what an orchestrator pastes into a subagent's brief. Three moments,
// each with its call, because lane RO1 measured (observational, stored sessions) that an implementer subagent's first source
// action was ripwire in 5% of lanes whose brief said nothing (n=369) and 34-39% of lanes whose brief carried the routing
// (n=38, n=66), that the same protocol sitting in CLAUDE.md moved it to 6% (13 of 215), and that a NAMED verification verb
// was run in 90% of lanes against 47% unnamed. So the brief is the lever and each moment is named. No token saving is shown.
// Every verb but --for carries --legend=compact, the blurb's own posture (test/wrapverbscheck.sh arm 7 holds every command the
// blurb spells to it). One line, no newline: it rides on a blurb line, and hooks/ripwire-nudge.sh --agent-brief appends the same bytes to a
// spawn prompt (test/subagentroutecheck.sh (M) holds the two byte-equal).
inline constexpr std::string_view kSubagentBriefBlock =
    "ripwire is on PATH — before reading source, `ripwire <dir> --for=\"<task>\"`, Read its ranges in one turn; before the first edit, `--expand=SYM --legend=compact`, `--callers=SYM --legend=compact` or `--impact=SYM --legend=compact`; "
    "before reporting done, commit, then `--quality-delta=BASE..HEAD --legend=compact` and `--test-gate --legend=compact`.";
// What introduces the block on the blurb line. "that reads source": a lane that only edits prose or counts stored results has
// nothing to orient on, and a block it cannot follow teaches it to skip the next one.
inline constexpr std::string_view kSubagentBriefLead = " When you delegate to subagents, paste this into every brief that reads source: ";

inline constexpr AgentTarget kAgentTargets[] = {
    { "claude",   "Claude Code",  "CLAUDE.md",                   "",
      "~/.claude",           "${CLAUDE_CONFIG_DIR:-~/.claude}/skills", "",       true,  WrapPrimary::Cli,     McpForm::CliAdd,     "claude mcp add ripwire -- ",          " --mcp\n",            "", kSubagentBriefBlock, true },
    { "codex",    "OpenAI Codex", "AGENTS.md",                   "",
      "~/.codex",            "${AGENTS_HOME:-~/.agents}/skills", " --codex",    true,  WrapPrimary::Cli,     McpForm::Toml,       "",                                    "",                    "", "", false },
    { "cursor",   "Cursor",       ".cursor/rules (a .mdc file)", "",
      "~/.cursor",           "",                                 "",            false, WrapPrimary::Mcp,     McpForm::Json,       "",                                    "",                    "", "", false, ".cursor/mcp.json  (project)  or  ~/.cursor/mcp.json  (global)" },
    { "windsurf", "Windsurf",     ".windsurfrules",              "",
      "~/.codeium/windsurf", "",                                 "",            false, WrapPrimary::Mcp,     McpForm::Json,       "",                                    "",                    "", "", false, "~/.codeium/windsurf/mcp_config.json" },
    { "gemini",   "Gemini CLI",   "GEMINI.md",                   "",
      "~/.gemini",           "",                                 "",            false, WrapPrimary::Mcp,     McpForm::Json,       "",                                    "",                    "", "", false, "~/.gemini/settings.json" },
    { "zed",      "Zed",          "AGENTS.md",                   "If any of these exist, paste into the first one instead: .rules, .cursorrules, .windsurfrules, .clinerules, .github/copilot-instructions.md, AGENT.md",
      "~/.config/zed",       "",                                 "",            false, WrapPrimary::Cli,     McpForm::Json,       "",                                    "",                    "", "", false, "~/.config/zed/settings.json (macOS/Linux)", "context_servers" },
    { "opencode", "opencode",     "AGENTS.md",                   "also read globally from ~/.config/opencode/AGENTS.md",
      "~/.config/opencode",  "",                                 "",            false, WrapPrimary::Cli,     McpForm::JsonMcpKey, "",                                    "",                    "", "", false },
    // openclaw, corrected 2026-09-08 after review. THE CONTEXT FILE WAS WRONG and it mattered: the first
    // version of this row said "AGENTS.md", and the CLI-first prose then told a coding user to paste the
    // wiring into their REPO's AGENTS.md. openclaw never reads that. Its AGENTS.md is the operator's
    // WORKSPACE bootstrap file under the state dir. A recipe naming the wrong file is worse than no row.
    //
    // The skills root is a REPEATED VALUE (Codex's ~/.agents/skills — openclaw's docs call it a
    // "compatibility skill root"), but written LITERALLY, not as ${AGENTS_HOME:-...}: openclaw honours no
    // such env var, so a Codex user who has relocated AGENTS_HOME would otherwise be told to install
    // exactly where openclaw will not look.
    { "openclaw", "openclaw",     "~/.openclaw/workspace/AGENTS.md", "openclaw's own workspace bootstrap file — NOT your repository's AGENTS.md",
      "~/.openclaw",         "~/.agents/skills",                 " --openclaw", false, WrapPrimary::Cli,     McpForm::CliAdd,     "openclaw mcp add ripwire --command ", " --arg --mcp\n",      "skills are read from ~/.agents/skills ONLY when OPENCLAW_STATE_DIR is the default ~/.openclaw; openclaw honours no AGENTS_HOME, and its before_tool_call is a plugin API, not a shell hook slot", "", false },
    // Hermes. Authored in PR #51 (AnkitArya); the maintainer's kAgentTargets consolidation (2026-09-08)
    // folded the six hand-edited Hermes branches here into one row. HERMES_HOME honours the same
    // relocation the installer's --hermes target does. The pre_tool_call hook slot EXISTS (config.yaml)
    // but hooks/ripwire-nudge.sh is not ported yet, so hookSlot stays false until that port lands -
    // emitting a --hook line today would print a command the installer honestly refuses.
    { "hermes",   "Hermes",       "AGENTS.md",                   "",
      "~/.hermes",           "${HERMES_HOME:-~/.hermes}/skills", " --hermes",   false, WrapPrimary::Cli,     McpForm::CliAdd,     "hermes mcp add ripwire --command ",   " --args --mcp\n# verify: hermes mcp test ripwire\n",    "hermes exposes hooks:pre_tool_call in config.yaml (PreToolUse-shaped) but ripwire's nudge hook is not ported yet: the hook install line stays off until that port lands", "", false },
    { "aider",    "aider",        "CONVENTIONS.md",              "",
      "",                    "",                                 "",            false, WrapPrimary::RepoMap, McpForm::None,       "",                                    "",                    "", "", false },
};

inline constexpr const AgentTarget* agentTarget( const std::string_view name ) noexcept
{
    return findByField( kAgentTargets, &AgentTarget::name, name );
}

// Append the install command only where this repo owns a verified discovery path. Claude is the installer
// default; Codex uses the cross-agent ~/.agents/skills discovery root documented by current Codex.
//
// The line is a deterministic three-way probe, not an unconditional checkout command — a prebuilt-binary
// user has no checkout, and printing `bash skills/install.sh` at them is a dead instruction:
//   (a) ./skills/install.sh exists relative to cwd            → the relative checkout line;
//   (b) else <exeDir>/../share/ripwire/skills/install.sh      → `bash "<that absolute path>"` — the copy
//       the curl installer stages at <prefix>/share/ripwire/skills (fixed design contract vs
//       <prefix>/bin/<binary>; executablePath is already realpath'd by selfExecutablePath);
//   (c) else                                                  → a clone-pointer comment, never a dead command.
inline void wrapPrintSkillsLine( std::FILE* out, const std::string_view agent, const std::string_view executablePath )
{
    const AgentTarget* row = agentTarget( agent );
    if( row == nullptr || row->skillsRoot.empty() )
    {
        return;                      // no verified discovery path for this agent — say nothing
    }
    const std::string flagStr( row->skillsFlag );
    const std::string destStr( row->skillsRoot );
    const char* const codexFlag   = flagStr.c_str();
    const char* const destComment = destStr.c_str();
    const bool        hasHook     = row->hookSlot;   // a COLUMN, not inferred from the skills flag

    namespace fs = std::filesystem;
    std::error_code ec;

    // The `--hook` line rides along on the SAME resolved installer for Claude and Codex. It is RECOMMENDED
    // because it is the only lever here that intercepts a default at the moment it is chosen: a skill
    // fires only if the agent recognizes a moment AND spends a call to load it, whereas reaching for
    // Read costs nothing. Still a SEPARATE command, never folded into the line above — opt-in is the
    // hook's design contract, and hookcheck.sh asserts a bare install registers none of its entries (since 2026-12-02 a bare
    // Claude install writes one settings.json entry, the workflow hook: test/workflowhookcheck.sh (D)).
    // openclaw was the case that proved this has to be a column: it shares Codex's skills root, so any
    // rule inferring "codex-shaped" from a non-empty skills flag hands it a --codex --hook line for a
    // hook slot it does not have. A row now states it.
    const auto hookLine = [ out, hasHook, &flagStr ]( const char* installer, const bool quoted )
    {
        if( !hasHook )
        {
            return;
        }
        const std::string hookFlagStr = flagStr + " --hook";
        const char* hookFlags = hookFlagStr.c_str();
        // Split from a ternary over two format strings — see packtask.h for the same shape and reason.
        if( quoted )
        {
            rw::emitTo( out, "bash \"{}\"{}   # RECOMMENDED: advisory Read/Grep -> ripwire CLI nudge + session primer (opt-in, never blocks)\n",
                        installer, hookFlags );
        }
        else
        {
            rw::emitTo( out, "bash {}{}   # RECOMMENDED: advisory Read/Grep -> ripwire CLI nudge + session primer (opt-in, never blocks)\n",
                        installer, hookFlags );
        }
    };

    // (a) checkout cwd — the repo's own installer is right here
    if( fs::is_regular_file( "skills/install.sh", ec ) && !ec )
    {
        rw::emitTo( out, "bash skills/install.sh{}   # deploy to {} (drift-gated)\n", codexFlag, destComment );
        hookLine( "skills/install.sh", false );
        return;
    }

    // (b) prebuilt install — the staged copy next to the binary's prefix
    ec.clear();
    const fs::path stagedInstaller = fs::path( executablePath ).parent_path().parent_path() / "share" / "ripwire" / "skills" / "install.sh";
    if( !executablePath.empty() && fs::is_regular_file( stagedInstaller, ec ) && !ec )
    {
        rw::emitTo( out, "bash \"{}\"{}   # deploy to {} (drift-gated)\n", stagedInstaller.string().c_str(), codexFlag, destComment );
        hookLine( stagedInstaller.string().c_str(), true );
        return;
    }

    // (c) nothing local — point at the source instead of printing a command that cannot run
    rw::emitTo( out, "# skills not found locally — clone https://github.com/redhat-et/ripwire and run skills/install.sh{}\n", codexFlag );
}

// LS1: the legend-seen hook's line, for the clients it is ported to. ON BY DEFAULT since owner ruling 111 (2026-11-20):
// the --hook install above registers it, so this line DISCLOSES a default rather than offering an option — it rewrites
// the agent's ripwire commands (only to add --legend-seen=FILE), which is a bigger commitment than changing output, so
// the recipe says so in place and names both ways off. Still printed as a COMMENT, never as a command beside the
// recommended ones: the install line that brings it is the --hook one. A table, so a client gains the line by gaining a
// row. EVERY printed line that names install.sh or --hook also carries the literal `--hook-legend-seen`, which is how
// agenttablecheck's (G)/(H) arms tell this line apart from a skills/hook install line for a client that has neither.
struct LegendSeenHookRow
{
    std::string_view agent;
    std::string_view installerFlags;
};
inline constexpr LegendSeenHookRow kLegendSeenHookRows[] = {
    { "claude",   " --hook-legend-seen" },
    { "codex",    " --codex --hook-legend-seen" },
    { "opencode", " --opencode --hook-legend-seen" },
};

inline void wrapPrintLegendSeenLine( std::FILE* out, const std::string_view agent )
{
    const LegendSeenHookRow* row = findByField( kLegendSeenHookRows, &LegendSeenHookRow::agent, agent );
    if( row == nullptr )
    {
        return;
    }
    rw::emitTo( out, "# ON BY DEFAULT with the hook install above, and it REWRITES your ripwire commands: bash skills/install.sh{}\n"
                     "#   installs it alone. It adds --legend-seen=<session file> to each ripwire call so legend definitions you\n"
                     "#   already received are not re-sent (lossless: rows and bodies unchanged; forgotten on compaction). Off with\n"
                     "#   --no-hook-legend-seen at install time, or RIPWIRE_LEGEND_SEEN=0 at run time.\n",
                std::string_view( row->installerFlags ) );
}

// What the hook install registers beyond the nudge, DISCLOSED in the recipe for the row it applies to. Comments, never commands,
// and they name neither the installer nor its flag: agenttablecheck's (G)/(H) arms read any line naming those as an install line.
//   HK2: the SubagentStart note, for the row with a subagentBrief (SubagentStart is a Claude Code event).
//   HOOK-DEDUP (2026-11-24): the SessionStart primer sends the paste block below and stays silent when a CLAUDE.md Claude Code loads
//   already holds it word for word (hooks/ripwire-nudge.sh claudeMdHoldsBlurb): for the row whose context file is CLAUDE.md. The
//   note does not offer the hook as a substitute for the paste: the meter's control arm (arm=auto or arm=control in
//   meter.conf; the default is treatment) never gets the primer (CodeRabbit #744 round 3). test/hookcheck.sh (3i6) holds it.
inline void wrapPrintHookNotes( std::FILE* out, const std::string_view agent )
{
    const AgentTarget* row = agentTarget( agent );
    if( row == nullptr || !row->hookSlot )
    {
        return;
    }
    if( !row->subagentBrief.empty() )
    {
        rw::emitRaw( out, "# The hook install above also registers a SubagentStart note: under 400 B of routing context for each new Explore\n"
                          "#   or Plan subagent, the two built-in types that do not load CLAUDE.md. It is a floor, not the lever: what a subagent\n"
                          "#   acts on is its BRIEF, so paste the block the CLAUDE.md text below gives. RIPWIRE_SUBAGENT_ROUTE=0 turns the note off.\n" );
    }
    if( row->contextFile == "CLAUDE.md" )
    {
        rw::emitRaw( out, "# The hook install above also sends the block below at session start, and skips it when a CLAUDE.md Claude Code\n"
                          "#   loads already holds it word for word. Pasting it is the reliable path: the hook sends it only in sessions where\n"
                          "#   the primer is on, and a meter.conf arm=auto or arm=control puts sessions in its control arm, which gets no primer.\n" );
    }
}

// agent → the context/rules file its use-when blurb belongs in (declarative table, one row per client)
// (the per-agent context file is a column in kAgentTargets above)

// THE EDIT-ROUTING PAIR is the one place the blurb is per-agent, and the table decides which (AgentTarget::readBeforeEdit):
// Claude Code refuses a native Edit on a file it has not Read in this session ONLY when the file is outside its working directory
// (GR1 §4, 2026-11-21: 4 refusals in 283 Edits, every one outside the session cwd; 7 unread in-cwd Edits, all accepted), and in our
// own usage the whole-symbol edit verbs were never called there. For it the pair names the route that needs the fewest reads: a body
// ripwire delivered is the verbatim text of its lines, so inside the working directory it is edited directly; a ranged Read is for
// what was not delivered, and always for a file outside the working directory. Every other agent keeps the verbs.
// θ17 (2026-11-24): the line no longer says "use your native Edit on it directly". On the M5 calibration traces (141 Claude Code
// sessions, 2.1.209) the agent Read the file before editing in 37 of 37 cases where a delivered body sat in the edited file, and
// Claude Code's Edit tool states it needs a prior Read; the line now says where the edit text comes from and that a ranged Read
// of l..e is enough when a Read is needed.
// PREFIX-DIET (2026-11-29): the slim ranged-read pair. Same route as kEditLinesRangedRead below (delivered body -> Edit's
// old_string; a ranged Read of l..e when Edit needs one, which covers a file outside the working directory; never a whole-file
// Read; --edit-check), in 40 % of the bytes; "listed ranges in ONE turn" moved to the blurb's own after-an-answer line. The skip-read pair (other agents) is not in the Claude Code prefix L4 measured and is shared by both arms.
inline constexpr std::string_view kEditLinesRangedReadSlim[ 2 ] = {
    "- To edit a symbol: a body ripwire delivered (`--expand=SYM --legend=compact`, or a body in a `--for` answer) is the verbatim text of lines `l`..`e`: your native Edit's old_string can come from it; if Edit needs a prior Read, Read only `l`..`e`.",
    "  Read only listed ranges (offset/limit, `path:L-E`), never a whole file. `--edit-check=SYM --legend=compact` before a contract change, and after the edit.",
};
inline constexpr std::string_view kEditLinesSkipRead[ 2 ] = {
    "- Apply a whole-symbol edit without a whole-file Read: `--replace-symbol-body=SYM` plus `--edit-payload=FILE|-`",
    "  (or insert-before/after); the receipt carries region, blob_sha, edit_check, tests_to_run + ONE next= — no re-read after it; `--edit-check=SYM --legend=compact` is for a contract question WITHOUT an edit in hand. Read listed ranges in ONE turn (parallel, ranged; a page's `<act read=>` lists its top ones); search only for what ripwire marks missing.",
};
inline constexpr std::string_view kEditLinesRangedRead[ 2 ] = {
    "- To edit a symbol: a body ripwire delivered (`--expand=SYM --legend=compact`, or a fold/key body in a `--for` answer) is the verbatim text of its lines `l`..`e` — your native Edit's old_string can come from it; when that Edit needs a prior Read of the file, a ranged Read of `l`..`e` is enough.",
    "  Read (offset/limit) only a range that was not delivered (a `--for` row gives it: `path:L-E name`, or `l=`..`e=` on an XML row), and always for a file outside the working directory — never a whole-file Read. Read every listed range in ONE turn (parallel Read calls; a page's `<act read=>` lists its top ones); don't re-search what ripwire listed, search only for what it marks missing. `--edit-check=SYM --legend=compact` before a contract change, and after the edit.",
};

// The parallel-agents line of the blurb, named because wrapPrintBlurb appends AgentTarget::subagentBrief to exactly this line (a
// sentence on an existing line, not a 21st line: the body sits at the ceiling of its size band, see below).
inline constexpr std::string_view kPlanLanesLineFull =
    "- One task: `--pack-task=\"<task>\" --legend=compact`; before parallel agents: `--plan-lanes=N --task=\"<goal>\"`, then read `lanes[].execution`.";
inline constexpr std::string_view kPlanLanesLine = "- Before parallel agents: `--plan-lanes=N --task=\"<goal>\"`, then read `lanes[].execution`.";

// THE LOCATOR ROUTE (lane LC1, 2026-11-22, owner ruling 185). In Claude Code every tool result stays in the main conversation and
// is re-sent with each later request, so a ~7K-token --for answer read there rides every request after it; the ripwire-locator
// subagent (skills/agents/ripwire-locator.md, installed by skills/install.sh) runs ripwire in its own context and hands back only
// ranges. This sentence tells the MAIN thread to delegate. It rides on the orient line (named, as kPlanLanesLine is) because the
// body sits at its 20-line ceiling, and only on the row whose subagents this repo routes (the subagentBrief column: the locator
// is a Claude Code subagent). It is NOT in the brief block or the SubagentStart note: those address subagents, and a subagent
// told to delegate would nest a locator. No token saving is shown here; that is the R5 arm's measurement.
// RIPWIRE_NO_LOCATOR_ROUTE (any value) drops it, leaving the previous bytes exactly: the A/B handle (the RIPWIRE_NO_ACTLINE
// precedent). The SessionStart primer re-prints this block, so the switch reaches it too. test/locatoragentcheck.sh (E)-(G).
inline constexpr std::string_view kOrientAnchorLineFull = "  signatures. Paste symbol/file names from the issue verbatim; named mentions get anchored.";
inline constexpr std::string_view kOrientAnchorLine     = "  signatures; paste symbol/file names from the issue verbatim.";
inline constexpr std::string_view kLocatorRouteSentence =
    " Main thread: for a code lookup, delegate to the `ripwire-locator` subagent (when installed) and ask it for edit ranges; run a full `--for` here only when you need the whole map.";
[[nodiscard]] inline bool locatorRouteOn() noexcept { return std::getenv( "RIPWIRE_NO_LOCATOR_ROUTE" ) == nullptr; }

// The ONE shared use-when blurb — single source of truth for every agent recipe (the gate diffs the
// body across agents, so a per-agent fork of this text is a red gate, not a variant — the one exception is the
// edit-routing pair, a table column). A binary on
// PATH is invisible to an agent until its context file says when to reach for it; this is the
// distilled protocol, sized to paste whole.
//
// The closing "defaults to break" block is stated as PROHIBITIONS, and stated LAST, both on purpose.
// An affirmative verb catalog competes badly with an existing habit — an agent that already knows how
// to open a file does not weigh a list of alternatives; a prohibition interrupts the habit instead of
// bidding against it. Last, because actionable content at the END of a long context measures up to
// +30% stronger (the same finding behind `--order=important-last`). Keep it last if you extend this.
//
// Both texts are DATA (one line per entry), read by the one function wrapUseWhenBlurbLines below: kBlurbLinesFull is the
// PRE-DIET text (main 9c53d4283, 20 body lines, 3,934 B for Claude Code), kept byte-for-byte as the OFF arm of the prefix diet
// (RIPWIRE_PREFIX_FULL, any value); kBlurbLinesDiet is the default. kBlurbEditSlot marks where each text takes the agent's
// edit-routing pair (the table column readBeforeEdit picks it); the slot strings are never printed.
inline constexpr std::string_view kBlurbEditSlot[ 2 ] = { "<edit-routing slot 1>", "<edit-routing slot 2>" };
inline constexpr std::string_view kBlurbLinesFull[] = {
        "## ripwire — deterministic codebase maps (on PATH as `ripwire`)",
        "Reach for it BEFORE blind grep + whole-file reads. First call ~1s cold; after that warm, ~0.1s.",
        "- Orient on a task: `ripwire <dir> --for=\"<task in words>\"` — ranked, quality-annotated",
        kOrientAnchorLineFull,
        kPlanLanesLineFull,
        "- Have a stack trace / build error: `ripwire <dir> --from-trace=FILE --legend=compact` (`-` = stdin) —",
        "  paste the error, don't paraphrase it into a query.",
        "- Who calls X: `--callers=SYM --legend=compact`. \"Is it safe to change X?\" needs the full blast radius:",
        "  `--impact=SYM --legend=compact` (transitive) plus `--uses=SYM --legend=compact` (every read/write/import site).",
        kBlurbEditSlot[ 0 ],
        kBlurbEditSlot[ 1 ],
        "- Before writing a new fn/class/helper: `--exemplar=\"<what you're writing>\" --legend=compact` — duplicates are born on small tasks.",
        "- Before calling work done: `--quality-delta --legend=compact` (what you made worse), then `--test-gate --legend=compact`.",
        "- Trust notes: counts marked counts_floor are floors, not totals; a zero means \"none found\", never \"none exists\".",
        "- Legend posture: the commands above ask for the compact legend (terse definitions of only the attributes present); add `--legend=full` only after an answer leaves a definition's reasoning unclear — a term you do not recognise, a floor or cap you need explained, a map a human will read; it lengthens the legend, not the page (a capped `--for` page stays capped), so never up front. On a session of about 10 or more ripwire calls, `ripwire --legend-dict=core` read in FULL (13 definitions, about 1.5 KB; its line 1 carries `have=`) lets `--legend-have=<that have>` leave those definitions out of every answer, nothing lost: a definition you do not hold stays in the answer that needs it. `ripwire --legend-dict=KEY` (callers, impact, grep…) is the core plus one verb's pack and repays within 3 calls of that verb. The flag asserts you read the lines, and a value you merely looked up backs nothing — so on a shorter session pass none.",
        // HONEST COST (2026-11-17, lane dict-core-packs): this line first taught a first-line cut of the dictionary (78 B
        // read, 130 KB asserted), then the whole dictionary (about 131 calls to repay). It now teaches the core TIER:
        // 1,512 B, repaid in 11 calls over 453 measured answers (9 over the 388 that are not --for), and a verb's pack
        // within 3 calls of that verb. The two comment lines below describe the legend's share, which is unchanged.
        // THE ONE-OFF THAT PAYS ON EVERY LATER CALL -- on a session long enough to repay it. The legend is a near-fixed per-answer cost (531-4,305 B,
        // median 1,796), so its SHARE grows as answers shrink: 14 % of a --for bundle, 62 % of a --whereis
        // answer. Measured -30 % over 80 recorded answers, and -31 % over the nine non-for verbs together.
        // Two lines, because the primer is already the largest thing the SessionStart hook says and the
        // detail belongs in skills/ripwire-router. "Read it once" is not padding: --legend-have= ASSERTS that
        // you hold the definitions, and passing it unread points you at definitions you never received.
        "Defaults to break (less context is measurably MORE accurate, not just cheaper — code-repair",
        "accuracy fell 29% -> 3% as context grew 32K -> 256K tokens, LongCodeBench):",
        "- Do NOT open a file you have not located first: rank with `--for`/`--grep`, then read what it names.",
        "- Do NOT read a whole file to understand one symbol: `--expand=SYM --legend=compact` gives the body + callee sigs.",
        "- Do NOT fan reads across several files to learn one thing: `--pack-task=\"<task>\" --legend=compact` is one call.",
};

// THE PREFIX DIET (lane PREFIX-DIET, 2026-11-29). This block rides in EVERY session's context, whether or not the agent ever
// calls ripwire. L4 (tmp/orch-1129/l4, 60 Claude Code session pairs) measured the whole ripwire prefix (this block + the skill
// descriptions) at +3,648 tokens on the first request of every session, the same order as the whole per-session saving. It also
// measured where ripwire pays (net calls avoided: blast-radius 10.5, orient 6.7, change-risk 4.7) and where it does not
// (where-defined 0.6, find-literal 1.7: one grep is cheaper), and that agents act on THIS block's commands: the Skill tool
// was invoked in 1 of 54 ripwire sessions. So the slim block keeps every line that routes the paying classes (--for to orient,
// --callers/--impact/--uses for "is it safe to change X", --edit-check / --quality-delta / --test-gate for change risk), the
// subagent brief and the locator route, and drops what the skills already carry: the legend-dictionary paragraph (skills/
// ripwire-router), the --from-trace line (ripwire-find-bug), the cold/warm timing, the LongCodeBench citation, and the "rank with
// --for/--grep before you open a file" prohibition, which pushed a 3-5 KB --for onto the where-defined lookups grep wins.
// Three lines are new, each from the L4 trace audit (tmp/orch-1129/l4-trace-audit/RESULT.md): --impact ALONE for "is it safe to
// change X" (B sent --callers + --impact in 4 of 6 blast-radius sessions); --defs=NAME for a single-name definition (3,011 ->
// 670 B mean on its re-runs, same files and symbols); and ONE batched turn for an answer's follow-up Reads/greps (only 14 of 292
// post-answer turns held more than one tool call).
// RIPWIRE_PREFIX_FULL (any non-empty value) prints the pre-diet text instead (wrapUseWhenBlurbLinesFull): the kill switch and OFF arm.
// test/prefixbudgetcheck.sh pins this block's byte budget and the paying classes' trigger words.
//
// The closing "defaults to break" lines are stated as PROHIBITIONS, and stated LAST, both on purpose.
// An affirmative verb catalog competes badly with an existing habit — an agent that already knows how
// to open a file does not weigh a list of alternatives; a prohibition interrupts the habit instead of
// bidding against it. Last, because actionable content at the END of a long context measures up to
// +30% stronger (the same finding behind `--order=important-last`). Keep it last if you extend this.
// wrapverbscheck.sh holds the body to a 10-20 line band.
// RIPWIRE_PREFIX_FULL set to a NON-EMPTY value prints the pre-diet text; unset or empty is the diet (skills/install.sh's rule too).
[[nodiscard]] inline bool prefixFullOn() noexcept
{
    const char* v = std::getenv( "RIPWIRE_PREFIX_FULL" );
    return v != nullptr && *v != '\0';
}
inline constexpr std::string_view kBlurbLinesDiet[] = {
        "## ripwire — deterministic codebase maps (on PATH as `ripwire`)",
        "Reach for it BEFORE blind grep + whole-file reads; add `--legend=full` only after an answer leaves a definition unclear.",
        "- Orient on a task, \"how does X work / where is Y\": `ripwire <dir> --for=\"<task in words>\"` — ranked, quality-annotated",
        kOrientAnchorLine,
        kPlanLanesLine,
        "- \"Is it safe to change X / what breaks?\": `--impact=SYM --legend=compact` alone (the transitive blast radius); one hop: `--callers=SYM --legend=compact`; every read/write site: `--uses=SYM --legend=compact`.",
        "- Where one name is defined: `--defs=NAME --legend=compact`.",
        "- After an answer: run every Read it names in ONE turn of parallel calls, not one per turn; search only for what it marks missing.",
        kBlurbEditSlot[ 0 ],
        kBlurbEditSlot[ 1 ],
        "- Before writing a new fn/class/helper: `--exemplar=\"<what you're writing>\" --legend=compact`.",
        "- Before calling work done: `--quality-delta --legend=compact` once (what you made worse); fix the rows that gate, then stop. `--test-gate --legend=compact` (tests to run) when you do not know the change's tests.",
        "- A zero means \"none found\", never \"none exists\"; counts marked counts_floor are floors.",
        "Defaults to break (less context is more accurate, not just cheaper):",
        "- Do NOT read a whole file to understand one symbol: `--expand=SYM --legend=compact` gives the body + callee sigs.",
        "- Do NOT fan reads across several files to learn one thing: `--pack-task=\"<task>\" --legend=compact` is one call.",
};

inline std::vector<std::string_view> wrapUseWhenBlurbLines( const bool readBeforeEdit = false )
{
    const bool                              full  = prefixFullOn();
    const std::span<const std::string_view> lines = full ? std::span<const std::string_view>( kBlurbLinesFull ) : std::span<const std::string_view>( kBlurbLinesDiet );
    const std::string_view( &editLines )[ 2 ] = !readBeforeEdit ? kEditLinesSkipRead : ( full ? kEditLinesRangedRead : kEditLinesRangedReadSlim );
    std::vector<std::string_view> out;
    out.reserve( lines.size() );
    for( const std::string_view line : lines )
    {
        out.push_back( line == kBlurbEditSlot[ 0 ] ? editLines[ 0 ] : ( line == kBlurbEditSlot[ 1 ] ? editLines[ 1 ] : line ) );
    }
    return out;
}

// WRAP-KEEPS-AGENTS-MD: Claude Code reads AGENTS.md only while no CLAUDE.md exists (https://code.claude.com/docs/en/memory,
// "When Claude Code reads AGENTS.md"), so a CLAUDE.md created to hold the block hides the repo's AGENTS.md (LR6: envoy lost its
// 9.5 KB AGENTS.md, vscode its 270 B). In that case only — AGENTS.md here, no CLAUDE.md or .claude/CLAUDE.md here — the block
// opens with the `@AGENTS.md` import the same page recommends. AGENTS.md is never written; an existing CLAUDE.md gets the block
// as before. test/wrapverbscheck.sh holds both directions.
// Prints the note saying why, and returns the lines that open the block ("" when the import does not apply).
inline std::string_view wrapAgentsMdImport( std::FILE* out, const std::string_view targetFile )
{
    namespace fs = std::filesystem;
    std::error_code ec;
    const bool agentsMd = targetFile == "CLAUDE.md" && fs::is_regular_file( "AGENTS.md", ec ) && !ec;
    if( !agentsMd || fs::exists( "CLAUDE.md", ec ) || fs::exists( ".claude/CLAUDE.md", ec ) )
    {
        return {};
    }
    rw::emitRaw( out, "# AGENTS.md is here and CLAUDE.md is not. Claude Code reads AGENTS.md only while no CLAUDE.md exists, so the\n"
                      "#   block starts with an @AGENTS.md import that keeps it loaded once you create CLAUDE.md. AGENTS.md is unchanged.\n" );
    return "@AGENTS.md\n\n";
}

// Print the pasteable context-wiring block for one agent: a comment fence naming the client's own
// rules file, the shared body as plain lines (they land in a markdown-ish context file, so no `#`
// prefix — a leading `#` would turn prose into headings on paste), and a closing comment fence.
inline void wrapPrintBlurb( std::FILE* out, const std::string_view agent )
{
    const AgentTarget* blurbRow = agentTarget( agent );
    std::string_view   targetFile = ( blurbRow != nullptr ) ? blurbRow->contextFile : std::string_view{};
    if( targetFile.empty() )
    {
        return;
    }

    rw::emitTo( out, "#\n# context wiring — a binary on PATH is invisible to an agent until its rules file says when\n"
                       "# to reach for it. Paste the block below into {}:\n", std::string_view( targetFile.data(), targetFile.size() ) );
    const std::string_view agentsMdImport = wrapAgentsMdImport( out, targetFile );
    rw::emitTo( out, "# --- paste into {} ---\n{}", std::string_view( targetFile.data(), targetFile.size() ), agentsMdImport );
    const bool routesSubagents = !blurbRow->subagentBrief.empty();
    const bool locatorRoute    = routesSubagents && locatorRouteOn();
    for( const std::string_view line : wrapUseWhenBlurbLines( blurbRow->readBeforeEdit ) )
    {
        const bool             briefHere = ( line == kPlanLanesLine || line == kPlanLanesLineFull ) && routesSubagents;
        const std::string_view lead      = briefHere ? kSubagentBriefLead : std::string_view{};
        const std::string_view brief     = briefHere ? blurbRow->subagentBrief : std::string_view{};
        const std::string_view locator   = ( ( line == kOrientAnchorLine || line == kOrientAnchorLineFull ) && locatorRoute ) ? kLocatorRouteSentence : std::string_view{};
        rw::emitTo( out, "{}{}{}{}\n", line, locator, lead, brief );
    }
    rw::emitRaw( out, "# --- end paste ---\n" );
}

inline void wrapList( std::FILE* out )
{
    rw::emitRaw( out,
        "ripwire wrap <agent> — print the recipe to wire ripwire into an agent's loop.\n" );

    // Printed FROM the table: a row added above shows up here without anyone remembering to update prose.
    static constexpr struct { WrapPrimary p; std::string_view label; } kGroups[] = {
        { WrapPrimary::Cli,     "  CLI-first:   " },
        { WrapPrimary::Mcp,     "  MCP config:  " },
        { WrapPrimary::RepoMap, "  repo-map:    " },
    };
    for( const auto& g : kGroups )
    {
        rw::emitTo( out, "{}", std::string_view( g.label.data(), g.label.size() ) );
        const char* sep = "";
        for( const AgentTarget& a : kAgentTargets )
        {
            if( a.primary == g.p )
            {
                rw::emitTo( out, "{}{}", sep, std::string_view( a.name.data(), a.name.size() ) );
                sep = "  ";      // SEPARATOR, not a suffix — a suffix leaves trailing blanks on every line
            }
        }
        rw::emitRaw( out, "\n" );
    }
    rw::emitRaw( out,
        "  example:     ripwire wrap claude\n"
        "  --all        detect every installed agent + emit each one's config\n" );
}

// TOML basic-string escape for the executable path embedded in the Codex registration stanza.
// The path is machine-local adoption output, not part of the deterministic repository map.
inline std::string wrapTomlString( const std::string_view value )
{
    std::string out;
    out.reserve( value.size() + 8 );
    for( const char c : value )
    {
        if( c == '\\' || c == '"' )
        {
            out.push_back( '\\' );
        }
        out.push_back( c );
    }
    return out;
}

// emit a standard JSON MCP-server stanza for the editors that share that shape
// 2026-09-06 (stranger audit): every recipe spelled the server command as the bare word `ripwire`. The
// installer's own last line is "<dir> is not on PATH — add it", so a new user who then ran this binary by
// absolute path got a recipe that registers a server their agent cannot start, silently. When NOTHING on
// PATH is named ripwire, the recipe names this binary by its absolute path instead. When something is, the
// bare word stays — --doctor's binary-path row is the place a stale PATH copy is judged, not here — and the
// gates that pin the recipe's shape run with a PATH copy present.
inline std::string wrapCommandToken( const std::string_view executablePath )
{
    namespace fs = std::filesystem;
    const char* pathEnv = std::getenv( "PATH" );
    std::string_view path( pathEnv ? pathEnv : "" );
    while( !path.empty() )
    {
        const std::size_t    colon = path.find( ':' );
        const std::string_view dir = path.substr( 0, colon );
        path = ( colon == std::string_view::npos ) ? std::string_view() : path.substr( colon + 1 );
        if( dir.empty() )
        {
            continue;
        }
        std::error_code ec;
        const fs::path  candidate = fs::path( std::string( dir ) ) / "ripwire";
        if( fs::is_regular_file( candidate, ec ) && !ec && os::access( os::path_arg( candidate ).c_str(), X_OK ) == 0 )
        {
            return "ripwire";
        }
    }
    return executablePath.empty() ? std::string( "ripwire" ) : std::string( executablePath );
}

inline void wrapPrintPathNote( const std::string& token )
{
    if( token != "ripwire" )
    {
        rw::emitRaw( stdout, "# NOTE: nothing on PATH is named ripwire right now, so the command below is this binary's absolute path;\n"
                     "#       put its directory on PATH (the installer printed the export line) and the bare word works too.\n" );
    }
}

// `toolsArg` (--mcp-tools=LIST, already validated to tool/profile names and commas) rides after --mcp as a second
// JSON array element: ", \"--mcp-tools=LIST\"", or nothing at all.
inline std::string wrapJsonToolsArg( std::string_view toolsArg )
{
    return toolsArg.empty() ? std::string{} : ", \"" + std::string( toolsArg ) + "\"";
}

inline void wrapMcpJson( std::string_view configPath, const std::string& token, std::string_view toolsArg, std::string_view serversKey = "mcpServers" )
{
    const std::string escapedToken = rw::jsonesc::escapeMcp( token );
    rw::emitTo( stdout,
        "# ripwire -> add to {}\n"
        "{{\n"
        "  \"{}\": {{\n"
        "    \"ripwire\": {{ \"command\": \"{}\", \"args\": [\"--mcp\"{}] }}\n"
        "  }}\n"
        "}}\n", configPath, serversKey, escapedToken.c_str(), wrapJsonToolsArg( toolsArg ) );
}

// opencode's config is a DIFFERENT shape, not a different path: the top-level key is `mcp` (not
// `mcpServers`), the entry carries an explicit `type`, and `command` is a single string ARRAY
// rather than a command/args pair. The two cannot share wrapMcpJson's literal — and emitting the
// familiar shape here would be the worst possible failure, since opencode parses that config
// happily and then ignores it. Callers print their own "add to <path>" guidance, so this emits the
// object alone. Keys are held to McpLocalConfig's six (the published schema sets
// additionalProperties:false); test/opencodewrapcheck.sh checks this against the pinned copy.
inline void wrapMcpJsonOpencode( const std::string& token, std::string_view toolsArg = {} )
{
    const std::string escapedToken = rw::jsonesc::escapeMcp( token );
    rw::emitTo( stdout,
        "{{\n"
        "  \"$schema\": \"https://opencode.ai/config.json\",\n"
        "  \"mcp\": {{\n"
        "    \"ripwire\": {{ \"type\": \"local\", \"command\": [\"{}\", \"--mcp\"{}] }}\n"
        "  }}\n"
        "}}\n", escapedToken.c_str(), wrapJsonToolsArg( toolsArg ) );
}

// --mcp-tools pass-through. Written into the server command only where its argument shape is known to be one more
// plain argument: the JSON args arrays (cursor/windsurf/gemini/zed), opencode's command array, and `claude mcp add`'s
// trailing argv. codex (a TOML stanza whose enabled_tools list is its own client-side restriction), openclaw and
// hermes (their `mcp add` spell each argument with a flag of their own) get a NOTE instead of a guessed command.
inline bool wrapWritesToolsArg( const AgentTarget& row ) noexcept
{
    switch( row.mcpForm )
    {
        case McpForm::Json:
        case McpForm::JsonMcpKey:
            return true;
        case McpForm::CliAdd:
            return row.name == "claude";   // openclaw/hermes spell each argument with their own flag
        case McpForm::Toml:
        case McpForm::None:
            return false;
    }
    return false;
}

// claude's `mcp add … -- ripwire --mcp`: the flag goes on the end of that command line, ahead of its newline.
inline std::string wrapCliAddPost( const AgentTarget& row, std::string_view toolsArg )
{
    std::string post( row.mcpAddPost );
    if( !toolsArg.empty() && wrapWritesToolsArg( row ) && post.ends_with( '\n' ) )
    {
        post.insert( post.size() - 1, " " + std::string( toolsArg ) );
    }
    return post;
}

// The recipe says so when --mcp-tools was given and this agent's form did not get it ("" otherwise).
inline void wrapPrintToolsArgNote( const AgentTarget* row, std::string_view toolsArg )
{
    if( toolsArg.empty() || row == nullptr || wrapWritesToolsArg( *row ) )
    {
        return;
    }
    rw::emitTo( stdout, "# NOTE: {} is not written into this agent's {}; add it to the ripwire server's arguments by hand{}.\n", toolsArg,
                row->mcpForm == McpForm::None ? "recipe (it registers no MCP server)" : "MCP stanza",
                row->mcpForm == McpForm::Toml ? ", and list the same tools in enabled_tools" : "" );
}

// The listing a recipe prints for ONE agent. A row marked readBeforeEdit registers the server WITHOUT the three edit twins
// (the `no-edit` profile) unless the user asked for a list of their own: `--mcp-tools=full` is an explicit request for
// the whole catalog and gets it. Only where the flag can actually be written (wrapWritesToolsArg) — an agent whose form
// cannot carry it is left alone rather than handed a NOTE about a flag nobody typed.
inline constexpr std::string_view kReadBeforeEditToolsProfile = "no-edit";

inline WrapListing wrapListingFor( const AgentTarget* row, const WrapListing& asked )
{
    if( row == nullptr || !row->readBeforeEdit || asked.toolsGiven || !wrapWritesToolsArg( *row ) )
    {
        return asked;
    }
    return { wrapVerbGroupLines( mcpToolSpecTokenMask( kReadBeforeEditToolsProfile ) ),
             "--mcp-tools=" + std::string( kReadBeforeEditToolsProfile ), false };
}

// Agent configuration: name, config directory path (using ~ for home), and a lambda to
// check if it's installed (directory exists). The lambda captures the home expansion.
struct AgentConfig
{
    std::string_view name;           // agent identifier (CLI argument)
    std::string_view configDirTpl;   // config directory path (with ~ for home; aider uses empty)
    // return true if this agent's config directory exists
    std::function<bool()> isInstalled;
};

// A config root an ENV VAR relocates. TWO agents now have this shape, not one — opencode resolves
// every path through xdg-basedir, and Claude Code reads CLAUDE_CONFIG_DIR — and hand-writing the
// second lambda beside the first took agentDetector from 13 to 19 against a bar of 15, which is the
// same refusal recorded below for the version before it. So the shape is a function: read the
// variable, fall back to a home-relative default, append the fixed suffix, and accept one optional
// second candidate. EMPTY IS UNSET, the rule envOr() and every ${VAR:-...} in the installers follow;
// an alternate of "" means the agent has no second candidate, never a check against the empty path.
inline std::function<bool()> relocatableRootDetector( const char* envVar, std::string fallbackRoot,
                                                      std::string suffix, std::string alternate )
{
    return [ envVar, fallbackRoot = std::move( fallbackRoot ), suffix = std::move( suffix ),
             alternate = std::move( alternate ) ]() -> bool
    {
        namespace fs = std::filesystem;
        std::error_code   ec;
        const char* const value = std::getenv( envVar );
        const std::string root  = ( value && *value ) ? std::string( value ) : fallbackRoot;
        if( fs::is_directory( root + suffix, ec ) && !ec )
        {
            return true;
        }
        ec.clear();
        return !alternate.empty() && fs::is_directory( alternate, ec ) && !ec;
    };
}

// Detection for ONE row. Split out of getAgentConfigs so that an agent's exception does not raise the
// complexity of the loop that walks the table — --quality-delta refused the combined version (19 -> 24
// against a bar of 15), and it was right: "how do we detect opencode" and "walk every row" are two
// different jobs that happened to be in one function.
inline std::function<bool()> agentDetector( const AgentTarget& row, const std::string& home )
{
    namespace fs = std::filesystem;

    if( row.homeDir.empty() )
    {
        return []() { return true; };   // aider ships no config dir — it is always available
    }

    if( row.name == "claude" )
    {
        // CLAUDE_CONFIG_DIR relocates the entire config directory away from ~/.claude.
        return relocatableRootDetector( "CLAUDE_CONFIG_DIR", home + "/.claude", "", "" );
    }

    if( row.name == "opencode" )
    {
        // opencode resolves every path through xdg-basedir, so ~/.config/opencode is the DEFAULT, not
        // the location — XDG_CONFIG_HOME relocates it. Accept ~/.opencode as the second candidate.
        return relocatableRootDetector( "XDG_CONFIG_HOME", home + "/.config", "/opencode", home + "/.opencode" );
    }

    const std::string expanded = ( row.homeDir.front() == '~' )
                                     ? home + std::string( row.homeDir.begin() + 1, row.homeDir.end() )
                                     : std::string( row.homeDir );
    return [ expanded ]() -> bool
    {
        std::error_code ec;
        return fs::is_directory( expanded, ec ) && !ec;
    };
}

// BUILT FROM THE TABLE, not beside it. This was the FIFTH parallel list and the one that mattered most:
// `wrap openclaw` printed a correct recipe while `wrap --all` could not see openclaw at all, because a
// row had been added to the table and nowhere else. The homeDir column was dead until this loop read it.
inline std::vector<AgentConfig> getAgentConfigs() noexcept
{
    const char*       homeEnv = std::getenv( "HOME" );
    const std::string home    = ( homeEnv != nullptr ) ? homeEnv : "";

    std::vector<AgentConfig> configs;
    configs.reserve( std::size( kAgentTargets ) );
    for( const AgentTarget& a : kAgentTargets )
    {
        configs.push_back( { a.name, a.homeDir, agentDetector( a, home ) } );
    }
    return configs;
}

// The directories a skill walk has entered, by (st_dev, st_ino). The walk follows directory SYMLINKS (review R2-M1:
// `skills/evil/lib -> ../../outside/lib` hid a CRITICAL helper.sh from wrap while --scan-skills, which follows them, called the
// tree CRITICAL; the agent resolves the link when it runs the script). Following links means cycles, so a directory already
// entered is not re-entered: a `loop -> .` link is walked once and the walk always ends.
struct WrapDirVisits
{
    std::vector<std::pair<std::uint64_t, std::uint64_t>> seen;

    // true the first time this directory is met; a directory that cannot be stat'ed is descended, and the walk's own error
    // path reports what it cannot read
    [[nodiscard]] bool firstVisit( const std::filesystem::path& d )
    {
        os::stat_t st{};
        if( os::stat( os::path_arg( d ).c_str(), &st ) != 0 )
        {
            return true;
        }
        const std::pair<std::uint64_t, std::uint64_t> key{ std::uint64_t( st.st_dev ), std::uint64_t( st.st_ino ) };
        if( std::find( seen.begin(), seen.end(), key ) != seen.end() )
        {
            return false;
        }
        seen.push_back( key );
        return true;
    }
};

// Every regular file under `dir`, sorted for determinism. The walk advances with increment(ec): the throwing range-for
// operator++ made an undescendable tree std::terminate (exit 134) before that fix; a stopped walk is left in `ec` for the
// caller to disclose (CRITICAL: F-B3). A directory the scan cannot ENTER (mode-000) is a WARN here, raising `maxSev` to 1.
inline std::vector<std::string> wrapCollectSkillFiles( const std::string& dir, int& maxSev, std::error_code& ec )
{
    namespace fs = std::filesystem;
    std::vector<std::string> skillPaths;
    WrapDirVisits            visits;
    (void)visits.firstVisit( fs::path( dir ) );   // the root itself, so a link back to it is a cycle
    fs::recursive_directory_iterator it( dir, fs::directory_options::follow_directory_symlink, ec ), end;
    for( ; !ec && it != end; it.increment( ec ) )
    {
        std::error_code entryEc;
        const bool      isDir = it->is_directory( entryEc ) && !entryEc;
        if( isDir && os::access( os::path_arg( it->path() ).c_str(), R_OK | X_OK ) != 0 )
        {
            rw::emitTo( stderr, "ripwire wrap: WARN — cannot read skills folder {} ({}); the skills inside it were not scanned\n",
                        it->path().string(), std::strerror( errno ) );
            maxSev = std::max( maxSev, 1 );
            it.disable_recursion_pending();
        }
        else if( isDir && !visits.firstVisit( it->path() ) )
        {
            it.disable_recursion_pending();   // a directory reached a second time through a link: already scanned
        }
        else if( !isDir && it->is_regular_file( entryEc ) && !entryEc )
        {
            skillPaths.push_back( it->path().string() );
        }
    }
    std::sort( skillPaths.begin(), skillPaths.end() );
    return skillPaths;
}

// Scan each collected file (kind-aware: a shell script gets the code pass), print WARN/CRITICAL findings to stderr, and
// return the worst severity; one NOTE counts code files the scanner has no network-flow model for.
inline int wrapScanSkillFiles( const std::vector<std::string>& skillPaths, const std::string& dir )
{
    int maxSev             = 0;
    int codeNotFlowScanned = 0;
    for( const std::string& p : skillPaths )
    {
        const SkillFileReadResult res = scanSkillFileChecked( p );
        codeNotFlowScanned += ( res.readable && res.kind == SkillFileKind::OtherCode ) ? 1 : 0;
        if( !res.readable )   // the folder was enterable, so the file is copyable: CRITICAL by name, as --scan-skills scores it
        {
            rw::emitTo( stderr, "ripwire wrap: CRITICAL — cannot read skill file {}; it was not scanned and may still be installed\n", p );
        }
        maxSev = std::max( maxSev, res.readable ? skillScanExitCode( res.findings ) : 2 );
        for( const SkillFinding& f : res.findings )
        {
            if( f.sev != SkillSeverity::Info )   // silent on INFO
            {
                rw::emitTo( stderr, "ripwire wrap: {}  {}:{}  {}  — \"{}\"\n",
                              skillSeverityStr( f.sev ), p.c_str(), f.line, f.rule, f.excerpt.c_str() );
            }
        }
    }
    if( codeNotFlowScanned > 0 )
    {
        rw::emitTo( stderr, "ripwire wrap: NOTE — {} code file(s) under {} are in a language this scanner has no network-flow model for "
                            "(see --scan-skills code_not_flow_scanned=): an upload written there is not detected\n", codeNotFlowScanned, dir );
    }
    return maxSev;
}

// Scan a local skills directory (best-effort). Returns worst severity found (0/1/2).
// Prints WARN/CRITICAL findings to stderr. Silent on no findings / dir absent, except for one line counting code files the
// scanner has no network-flow model for. Review M3 (0.6.6): this walked only `.md` files, so a skill whose bundled
// scripts/helper.sh uploads a credential installed with rc 0 while --scan-skills called the same tree CRITICAL. It now
// scans EVERY regular file through scanSkillFileChecked, as --scan-skills does, so a shell script gets the code pass.
inline int wrapScanSkillDir( const std::string& dir, bool force ) noexcept
{
    namespace fs = std::filesystem;
    std::error_code ec;
    if( !fs::exists( dir, ec ) || ec )
    {
        return 0;
    }
    int                            maxSev     = 0;
    const std::vector<std::string> skillPaths = wrapCollectSkillFiles( dir, maxSev, ec );

    // F-B3: unlike the WARN above, files past a stopped walk are still COPYABLE — this fails CLOSED (ruling 3).
    if( !ec && rw::faultSwitchOn( "RIPWIRE_FAULT_SKILL_WALK_STOP" ) ) { ec = std::make_error_code( std::errc::too_many_files_open ); }
    if( ec )
    {
        rw::emitTo( stderr, "ripwire wrap: CRITICAL — the skill scan of {} stopped early ({}); skills past that point were not scanned and may still be installed\n", dir, ec.message() );
        maxSev = std::max( maxSev, 2 );
    }
    return std::max( maxSev, wrapScanSkillFiles( skillPaths, dir ) );
}

// ONE recipe path for every agent that can shell out, and the point is that the RECOMMENDATION does
// not vary by agent — only the MCP alternative does. Before this there were four near-identical
// CLI-first blocks waiting to happen (opencode had one; codex claimed to be CLI-first in its header
// and emitted only TOML; claude emitted `claude mcp add` while the README told readers to reach for
// the CLI first). A shared emitter makes the recommendation impossible to state inconsistently.
//
// WHY THE CLI IS THE RECOMMENDATION, once, here, instead of in four places: it costs zero context
// until it is invoked. A registered MCP server's verb schemas are resident in the model's context
// every turn whether a verb is called or not (docs/EVALS.md §5). The MCP form is still emitted below
// it, because a warm index across calls is a real reason to want one.
inline void wrapEmitCliFirst( const AgentTarget& row, const std::string& token,
                              const std::string_view executablePath,
                              const WrapListing& listing ) noexcept
{
    rw::emitTo( stdout, "# ripwire -> {} (CLI-first)\n", row.displayName );
    wrapPrintPathNote( token );
    rw::emitTo( stdout,
        "# RECOMMENDED — this agent can run shell commands, so call the CLI directly. It costs\n"
        "# nothing until you invoke it, and it reads {}, so the paste block below IS the wiring:\n"
        "{} . --for=\"<your task>\"\n"
        "#\n"
        "# ...every follow-up call answers with the compact legend by default (terse definitions of only the\n"
        "# attributes the answer carries; the payload is byte-identical either way). Add --legend=full only after an\n"
        "# answer leaves a definition's reasoning unclear (it lengthens the legend, not the page) -- `ripwire\n"
        "# --help` carries the measured saving (one place, gate-held) -- this line does not repeat it, because\n"
        "# two copies of a number is one that goes stale:\n"
        "#   ripwire . --callers=SYM --legend=full\n", row.contextFile, token.c_str() );
    if( !row.contextNote.empty() )
    {
        rw::emitTo( stdout, "#        ({})\n", row.contextNote );
    }
    if( !row.caveat.empty() )
    {
        rw::emitTo( stdout, "# NOTE: {}\n", row.caveat );
    }
    if( row.mcpForm == McpForm::None )
    {
        return;
    }
    rw::emitRaw( stdout, "#\n# ALTERNATIVE — register the MCP server instead, for a warm index across calls:\n" );
    switch( row.mcpForm )
    {
        case McpForm::CliAdd:
        {
            // Two plain literals printed as DATA. An earlier draft stored one printf template here and
            // passed it as a non-literal format string, which then wanted a consteval guard proving
            // every row held exactly one %s. Splitting the command at its substitution point removes
            // the hazard rather than containing it: there is no format string left to get wrong.
            rw::emitTo( stdout, "{}{}{}", row.mcpAddPre,
                         token.c_str(), wrapCliAddPost( row, listing.toolsArg ) );
            break;
        }
        case McpForm::Toml:
        {
            // ABSOLUTE, never the PATH token: Codex Desktop may not inherit the shell PATH, so a
            // bare "ripwire" here produces a config that looks right and never starts. Gated by
            // skillinstallcheck.sh, which caught exactly this when the shared emitter first landed.
            const std::string command = wrapTomlString( executablePath );
            rw::emitTo( stdout,
                "# The MCP surface here is deliberately RESTRICTED to audit/health verbs — the CLI above is\n"
                "# the general-purpose path, and a narrow always-on server is easier to trust than a wide one.\n"
                "# Add this ABSOLUTE command to ~/.codex/config.toml (Desktop may not inherit shell PATH):\n"
                "[mcp_servers.ripwire]\n"
                "command = \"{}\"\n"
                "args = [\"--mcp\"]\n"
                "enabled_tools = [\"analyze\", \"quality_delta\", \"flags\", \"doc_drift\"]\n"
                "default_tools_approval_mode = \"approve\"\n", command.c_str() );
            break;
        }
        case McpForm::JsonMcpKey:
            rw::emitRaw( stdout,
                "# opencode.json (project) or ~/.config/opencode/opencode.json (global; merged\n"
                "# per-key, project wins). The key is \"mcp\" — the \"mcpServers\" shape other clients\n"
                "# use parses fine here and is then silently ignored:\n" );
            wrapMcpJsonOpencode( token, listing.toolsArg );
            break;
        case McpForm::Json:
            wrapMcpJson( row.jsonConfigPath, token, listing.toolsArg, row.jsonServersKey );
            break;
        case McpForm::None:
            break;
    }
    for( const std::string& line : listing.verbLines )
    {
        rw::emitTo( stdout, "{}\n", line.c_str() );
    }
}

// Emit the configuration recipe for a single agent (shared by runWrap and --all logic)
inline void wrapEmitAgent( const std::string_view agent, const WrapListing& asked, const std::string_view executablePath ) noexcept
{
    const WrapListing listing = wrapListingFor( agentTarget( agent ), asked );   // a read-before-edit agent's default is the no-edit server

    const std::string token = wrapCommandToken( executablePath );   // 2026-09-06: "ripwire", or this binary's absolute path when PATH has none

    // Every agent that can shell out takes ONE shared path. Rows decide, not branches.
    const AgentTarget* const cliRow = agentTarget( agent );
    const bool cliFirst = ( cliRow != nullptr && cliRow->primary == WrapPrimary::Cli );

    // MCP clients get their product name from the row too — only the STANZA SHAPE differs between them,
    // and that is all the branches below decide. Emitted here rather than inside each branch so a new
    // MCP row cannot forget it.
    if( cliRow != nullptr && cliRow->primary == WrapPrimary::Mcp )
    {
        rw::emitTo( stdout, "# ripwire -> {} (MCP — deterministic, no LLM, no embeddings)\n", cliRow->displayName );
    }

    if( cliFirst )
    {
        wrapEmitCliFirst( *cliRow, token, executablePath, listing );
    }
    else if( cliRow != nullptr && cliRow->mcpForm == McpForm::Json )
    {
        wrapPrintPathNote( token );
        wrapMcpJson( cliRow->jsonConfigPath, token, listing.toolsArg, cliRow->jsonServersKey );
        for( const std::string& line : listing.verbLines )
        {
            rw::emitTo( stdout, "{}\n", line.c_str() );
        }
    }
    else if( agent == "aider" )
    {
        rw::emitRaw( stdout,
            "# ripwire -> aider (no MCP; feed a ranked repo map as read-only context)\n"
            "ripwire . --for=\"<your task>\" > .ripwire-map.txt\n"
            "aider --read .ripwire-map.txt\n"
            "# re-run the first line when the tree changes; the warm cache makes it ~instant.\n" );
    }

    wrapPrintToolsArgNote( cliRow, listing.toolsArg );   // --mcp-tools given but not written into this agent's form

    // A4-S2: adoption recipes name a skill install step only for verified agent discovery paths.
    wrapPrintSkillsLine( stdout, agent, executablePath );
    wrapPrintLegendSeenLine( stdout, agent );
    wrapPrintHookNotes( stdout, agent );

    // context wiring: every recipe ends with the pasteable use-when blurb for the client's rules file.
    wrapPrintBlurb( stdout, agent );
}

// `ripwire wrap AGENT --mcp-tools=LIST`: the argument to write into the server command ("" when absent or `full`),
// the listed mask, or the parser's refusal. argv is external input; mcpParseToolSpec VALIDATEs every name.
struct WrapToolsArg
{
    std::string toolsArg;
    McpToolMask mask = kMcpAllToolsMask;
    std::string refusal;
    bool        given = false;   // an --mcp-tools= was typed (`full` included): it beats an agent row's default list
};
inline WrapToolsArg wrapToolsArg( int argc, char** argv )
{
    static constexpr std::string_view kPrefix = "--mcp-tools=";
    WrapToolsArg out;
    bool         seen = false;
    for( int argIndex = 3; argIndex < argc; ++argIndex )
    {
        const std::string_view arg = argv[ argIndex ];
        if( !arg.starts_with( kPrefix ) )
        {
            continue;
        }
        const McpToolSpec spec = mcpParseToolSpec( arg.substr( kPrefix.size() ) );
        if( !VALIDATE( spec.refusal.empty() && !seen, "argv: one valid --mcp-tools" ) )
        {
            return { .refusal = spec.refusal.empty() ? std::string( "--mcp-tools given twice; give one list" ) : spec.refusal };
        }
        seen         = true;
        out.mask     = spec.mask;
        out.given    = true;
        out.toolsArg = spec.mask != kMcpAllToolsMask ? std::string( arg ) : std::string{};
    }
    return out;
}

// ── P1-C: scan local skill directories before emitting the recipe ─────────────────────────
// Best-effort: missing dirs are silently skipped. CRITICAL → true (the caller refuses) unless --force.
inline bool wrapSkillScanRefuses( int argc, char** argv )
{
    bool force = false;
    for( int i = 3; i < argc; ++i )
    {
        if( std::string_view( argv[i] ) == "--force" )
        {
            force = true;
        }
    }

    int warnSev  = wrapScanSkillDir( "./skills",       force );
    int warnSev2 = wrapScanSkillDir( ".agents/skills", force );
    const int maxWrapSev = std::max( warnSev, warnSev2 );

    if( maxWrapSev >= 2 && !force )
    {
        rw::emitRaw( stderr,
            "ripwire wrap: CRITICAL skill findings above — refusing to emit recipe.\n"
            "              Fix the skills or re-run with --force to proceed anyway.\n" );
        return true;
    }
    return false;
}

inline int runWrap( int argc, char** argv, const std::string_view executablePath )
{
    if( argc < 3 ) { wrapList( stdout ); return 0; }
    const std::string_view arg = argv[ 2 ];

    if( wrapSkillScanRefuses( argc, argv ) )
    {
        return 1;
    }

    // --mcp-tools=LIST: validated by the server's own parser, then written into the server command (and the verb
    // list narrowed to it). `full` is the default server, so it is the default recipe too.
    const auto [ toolsArg, toolMask, toolsRefusal, toolsGiven ] = wrapToolsArg( argc, argv );
    if( !toolsRefusal.empty() )
    {
        rw::emitTo( stderr, "ripwire wrap: {}\n", toolsRefusal );
        return 2;
    }

    // All MCP verbs, grouped — derived from mcp.h's kMcpVerbTable so this cannot re-drift (A4-S2).
    const WrapListing listing{ wrapVerbGroupLines( toolMask ), toolsArg, toolsGiven };

    // ── Handle --all: detect + emit every installed agent ─────────────────────────────────────
    if( arg == "--all" )
    {
        const std::vector<AgentConfig> agents = getAgentConfigs();
        int configuredCount = 0, skippedCount = 0;

        for( const AgentConfig& ac : agents )
        {
            if( !ac.isInstalled() )
            {
                ++skippedCount;
                continue;
            }
            if( configuredCount > 0 )
            {
                rw::emitRaw( stdout, "\n" ); // blank line separator between agents
            }
            rw::emitTo( stdout, "# ──── {} ────\n", std::string_view( ac.name.data(), ac.name.size() ) );
            wrapEmitAgent( ac.name, listing, executablePath );
            ++configuredCount;
        }

        rw::emitTo( stdout, "\n# summary: {} surfaces configured, {} skipped (not detected)\n",
                     configuredCount, skippedCount );
        return 0;
    }

    // ── Handle single agent request ───────────────────────────────────────────────────────────
    const std::string_view agent = arg;
    if( agentTarget( agent ) != nullptr )   // the table IS the accept-list; a new row needs no edit here
    {
        wrapEmitAgent( agent, listing, executablePath );
        return 0;
    }

    rw::emitTo( stderr, "ripwire wrap: unknown agent '{}'\n", std::string_view( agent.data(), agent.size() ) );
    wrapList( stderr );
    const std::string token = wrapCommandToken( executablePath );
    wrapPrintPathNote( token );
    wrapMcpJson( "your client's MCP config (generic stanza)", token, toolsArg );   // don't leave them stuck
    return 2;
}

}   // namespace rw
