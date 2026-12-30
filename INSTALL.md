# Installing ripwire

ripwire is one self-contained binary for macOS and Linux (arm64 and x86-64). Prebuilt binaries cover Linux on
both architectures and macOS on Apple silicon; 0.6.1 is the last release with an Intel macOS binary. Install
it, point it at a repository, and optionally teach your coding agent when to reach for it.

## Quick install (prebuilt)

```bash
RIPWIRE_REPO=redhat-et/ripwire bash -c "$(curl -fsSL https://raw.githubusercontent.com/redhat-et/ripwire/main/scripts/install.sh)"
export PATH="$HOME/.local/bin:$PATH"   # add this to your shell's rc file if it is not already there
ripwire --version
```

The installer:

- downloads the latest [GitHub Release](https://github.com/redhat-et/ripwire/releases) for your OS and CPU
  and verifies its SHA-256;
- installs the binary to `~/.local/bin/ripwire`, with no sudo;
- stages the agent skills and hooks under `~/.local/share/ripwire/`;
- activates the skills for each agent it finds on the machine (Claude Code, Codex, and Hermes with
  [initial support](#skills)) and prints one line per agent;
- registers one hook for Claude Code, the session-start workflow text (see below), and no other hook;
- never edits your shell profile.

Linux builds run on RHEL 8 and later; every release is smoke-tested on RHEL 9 before it publishes.

From 0.6.0 the prebuilt x86-64 binaries need an x86-64-v3 CPU (AVX2, BMI2, FMA and the rest of that level), roughly
Intel Haswell (2013) or AMD Excavator (2015) and newer; the installer checks before it downloads. On an older CPU,
[build from source](#build-from-source) with `./install.sh`, which builds for that machine's CPU (`-DRIPWIRE_NATIVE=ON`).

Intel Macs: 0.6.1 is the last release with an Intel macOS binary, and the installer still installs it when you pin
it. For any later release it stops before downloading and prints both routes: the pin (`RIPWIRE_VERSION=v0.6.1`
in front of the command above) and the [source build](#build-from-source). A Rosetta shell on an Apple silicon Mac also
reports x86-64; the installer sends it to a native arm64 shell, where the arm64 binary installs.

| Variable | Effect |
| --- | --- |
| `RIPWIRE_REPO` | Required: `redhat-et/ripwire`. |
| `RIPWIRE_VERSION` | Install a specific tag, e.g. `v0.5.0`. Default: the latest release. |
| `RIPWIRE_INSTALL_PREFIX` | Install under this prefix instead of `~/.local`; the binary goes in `<prefix>/bin`. |
| `RIPWIRE_INSTALL_YES=1` | Skip the confirmation prompt. |
| `RIPWIRE_SKIP_CPU_CHECK=1` | Skip the x86-64-v3 CPU check. The binary is still test-run before it is installed. |
| `RIPWIRE_NO_ACTIVATE=1` | Stage the skills without activating them. |
| `RIPWIRE_NO_LOCATOR_AGENT=1` | Activate the Claude Code skills without the `ripwire-locator` subagent. |
| `RIPWIRE_NO_WORKFLOW_HOOK=1` | Activate the Claude Code skills without the session-start workflow hook. |

Then try it in a repository:

```bash
cd your-repo
ripwire . --for="<the change you are about to make, in words>"
```

## Build from source

You need CMake 3.24+ and a C++23 compiler (clang 16+, AppleClang 15+ or gcc 13+). Every dependency is
vendored, so the build works offline.

```bash
git clone https://github.com/redhat-et/ripwire.git
cd ripwire
cmake -S . -B build && cmake --build build -j
./build/ripwire --version
```

On x86-64 the default build targets x86-64-v3 as well, so on an older CPU add `-DRIPWIRE_NATIVE=ON` to the
first command to build for that machine's own CPU, or use `./install.sh` below, which does so.

### Optional grammars

SystemVerilog/Verilog (`.sv`, `.svh`, `.v`, `.vh`) is not in the default build or the prebuilt binaries. Its generated
parser is 62 MB of C (measured: about 1.2 GB peak memory and under 5 s to compile with clang, and +23 MB on the binary).
To include it, add the option to the configure step:

```bash
cmake -S . -B build -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON && cmake --build build -j
./build/ripwire --version    # ... grammars+=systemverilog ...
```

A build with the option keeps its caches apart from a default build's, so the two can share a cache directory.

`./install.sh` configures its own `build-install/` tree without the option. To install a binary with it, configure
that tree once with the option first; CMake keeps it cached, so `./install.sh` then builds and installs with it:

```bash
cmake -S . -B build-install -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON && ./install.sh
```

To put a source build on your `PATH`, run `./install.sh` from the checkout. It builds a Release binary tuned
for this machine's CPU in `build-install/` and installs it under `RIPWIRE_INSTALL_PREFIX`, or under
`brew --prefix` when Homebrew is present, or else under `~/.local`. Like the prebuilt installer, it stages
skills and hooks under `<prefix>/share/ripwire/` and activates the skills for Claude Code and Codex when it
finds them. `RIPWIRE_NO_ACTIVATE=1` stages only; `RIPWIRE_ACTIVATE_CODEX=1` also registers the Codex hooks.

## Connect your coding agent

### Skills

Skills tell an agent *when* to reach for which ripwire verb. The installers activate them for the agents they
detect. To activate them yourself, run the staged skills installer (replace `~/.local` with your prefix if
you changed it):

| Agent | Command | Links into |
| --- | --- | --- |
| Claude Code | `bash ~/.local/share/ripwire/skills/install.sh` | `${CLAUDE_CONFIG_DIR:-~/.claude}/skills` |
| Codex | `bash ~/.local/share/ripwire/skills/install.sh --codex` | `${AGENTS_HOME:-~/.agents}/skills` |
| Hermes (initial support) | `bash ~/.local/share/ripwire/skills/install.sh --hermes` | `${HERMES_HOME:-~/.hermes}/skills` |
| openclaw (initial support) | `bash ~/.local/share/ripwire/skills/install.sh --openclaw` | `~/.agents/skills` |
| Anything else | `bash ~/.local/share/ripwire/skills/install.sh <dir>` | `<dir>` |

For Claude Code the installer also puts the `ripwire-locator` subagent in `${CLAUDE_CONFIG_DIR:-~/.claude}/agents/`.
The main conversation can hand it a code lookup: it runs ripwire in its own context and returns only the file ranges
to edit, so the full answer does not stay in the main conversation. Pass `--no-locator-agent` (or set
`RIPWIRE_NO_LOCATOR_AGENT=1`) to leave it out; a file already at that path that the installer did not write is kept.

For Claude Code the installer also registers a SessionStart hook in `settings.json` that adds the README's workflow text
to each new session. It is advisory only and records nothing. Pass `--no-hook-workflow` (or set
`RIPWIRE_NO_WORKFLOW_HOOK=1`) to skip it; `RIPWIRE_WORKFLOW_HOOK=0` turns it off later. It needs `jq`; without it the
installer skips the hook and says so.

Hermes and openclaw support is initial. CI checks what the installers write on disk. For Hermes, a contributor
also ran the installer and the MCP registration against a real Hermes install when support landed
([#51](https://github.com/redhat-et/ripwire/pull/51)), but the maintainers have not re-verified it since. openclaw
has not been verified against a real install yet. If you use one, the help-wanted issues
[#69 (Hermes)](https://github.com/redhat-et/ripwire/issues/69) and
[#68 (openclaw)](https://github.com/redhat-et/ripwire/issues/68) ask for exactly that check.

The skills are symlinks named `ripwire-*` — a copy instead, marked as the installer's own, when a symlink
can't be made (e.g. Windows without Developer Mode). Re-running the installer is safe: it refreshes the
links and copies it manages and removes any that a newer release no longer ships, but it only ever
replaces a real directory it can prove is its own; a real `ripwire-*` directory it did not create (yours)
is left untouched, with a one-line note, and is never counted as installed. A copied skill is ours; edit
your own copy under a different name. openclaw reads `~/.agents/skills` only while its state directory is
the default `~/.openclaw`. Add `--contributor` to also activate the skill for building ripwire itself.

On Windows, verify the zip as shown in the [Windows instructions](README.md#windows). Open PowerShell
in the extracted folder and review `skills\install.ps1`. If your browser marked the script as downloaded,
[unblock that file](https://learn.microsoft.com/powershell/module/microsoft.powershell.utility/unblock-file)
with `Unblock-File -LiteralPath .\skills\install.ps1`. Then run this in Windows PowerShell 5.1:

```powershell
powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File .\skills\install.ps1
```

The policy applies to this process only. For PowerShell 7, use `pwsh` in place of `powershell.exe`.
Append `-Codex` for `~\.agents\skills` instead of `~\.claude\skills`. The PowerShell installer skips
the Claude locator subagent and the workflow hook.

For Git Bash or a release without `install.ps1`, run `& "C:\Program Files\Git\bin\bash.exe" skills/install.sh`
from PowerShell. The full path avoids a WSL `bash` that would install into the Linux home.

### Advisory hooks (optional)

`bash ~/.local/share/ripwire/skills/install.sh --hook` registers ripwire's advisory hooks for Claude Code in
its `settings.json`: a SessionStart primer that adds ripwire's when-to-use guidance, a UserPromptSubmit router
that suggests one ready-to-run command when it is confident, and a PreToolUse hook that suggests nothing and
only records, on your machine, which tool calls ripwire could have answered. Adding `--codex --hook` does the
same for Codex in `~/.codex/hooks.json`; open `/hooks` in Codex to review and trust them. The hooks never
block a tool call, they need `jq`, and they are registered only when you pass `--hook`. The primer sends the same
block `ripwire wrap claude` asks you to paste into CLAUDE.md, and stays silent when a CLAUDE.md that Claude Code loads
already holds it word for word. The Codex primer does the same with `ripwire wrap codex`'s block and the AGENTS.md
files Codex loads. Pasting the block is the reliable path: the hook's measurement keeps about half of
sessions as a control arm by default, and those get no primer.

### MCP server (optional)

The CLI is the cheaper interface; the MCP server is a second way in. `ripwire wrap <agent>` prints the exact
configuration for `claude`, `codex`, `cursor`, `gemini`, `windsurf`, `zed`, `opencode`, `hermes` or `openclaw`, plus
a short block to paste into that agent's rules file. For Claude Code, `ripwire wrap claude` prints:

```bash
claude mcp add ripwire -- ripwire --mcp --mcp-tools=no-edit
```

`--mcp-tools=no-edit` leaves out the three edit twins (Claude Code edits through a ranged Read and its native
Edit); `ripwire wrap claude --mcp-tools=full` keeps them, and a bare `claude mcp add ripwire -- ripwire --mcp`
serves all 33 tools.

#### Zed

Run `ripwire wrap zed`. Zed's agent can use its terminal to run `ripwire . --for="<your task>"`
without registering a server.
Paste the rules block into the project's `AGENTS.md` unless a [higher-priority instruction file](https://zed.dev/docs/ai/instructions)
exists. Zed reads only the first match, so use the first existing file in this order instead:
`.rules`, `.cursorrules`, `.windsurfrules`, `.clinerules`, `.github/copilot-instructions.md`, `AGENT.md`.

For an optional MCP server with a warm index across calls, open **zed: open settings file**
(normally `~/.config/zed/settings.json` on macOS/Linux) and merge the printed `ripwire` entry
into [`context_servers`](https://zed.dev/docs/ai/mcp).
Keep any other servers. If Zed cannot find `ripwire`, use the executable's absolute path as `command`.

```json
{
  "context_servers": {
    "ripwire": { "command": "ripwire", "args": ["--mcp"] }
  }
}
```

In a new Zed Agent thread, ask it to use Ripwire's `for` tool on a task and check the tool result.

On 2026-12-28, Zed 1.33.0 on macOS arm64 passed all 33 tools from ripwire 0.7.3-dev.7
to a scripted local model endpoint. Zed exposed Ripwire's `grep` as `ripwire_grep` alongside its own
`grep`. Zed ran `for` and returned a map with both the bare command on PATH and an absolute path
after terminal and desktop launches. The endpoint received the project instructions and requested
the call explicitly. This test did not measure whether a model would choose Ripwire on its own.

## Check and upgrade

`ripwire . --doctor` checks the install: the binary, the skills and the hooks. To upgrade, run the same
install command again (pin a release with `RIPWIRE_VERSION`). It replaces the binary and the staged skills
and refreshes their links.

## Uninstall

Remove whichever parts you set up. Each step touches only what ripwire's installers, or your own setup
following this page, created.

**1. The binary and its staged files.** Use your prefix if you changed it; for a Homebrew source build that is
`$(brew --prefix)`.

```bash
rm -f ~/.local/bin/ripwire
rm -rf ~/.local/share/ripwire
```

**2. Skills.** This deletes symlinks named `ripwire-*`, the `ripwire-*` copies the installer made where a symlink
could not be (their `.ripwire-installed-copy` marker names the directory itself, the installer's own ownership rule),
`ripwire-*` directories that hold no files at any depth (what a symlink that did not take leaves behind, which the
installer also counts as its own), and its manifest. It never deletes another skill, or a `ripwire-*` directory that
holds a file but not that marker, such as your own. A directory `find` cannot fully read is kept, and so is any
root given as a relative path, which the installer refuses.

```bash
for d in "${CLAUDE_CONFIG_DIR:-$HOME/.claude}/skills" "${AGENTS_HOME:-$HOME/.agents}/skills" \
         "$HOME/.agents/skills" "${CODEX_HOME:-$HOME/.codex}/skills" "${HERMES_HOME:-$HOME/.hermes}/skills" \
         "${XDG_CONFIG_HOME:-$HOME/.config}/opencode/skills"; do
  case "$d" in /*) ;; *) continue ;; esac   # a relative root: the installer refuses it, so nothing of its own is there
  [ -d "$d" ] || continue
  find "$d" -maxdepth 1 -name 'ripwire-*' -type l -delete
  find "$d" -mindepth 1 -maxdepth 1 -name 'ripwire-*' -type d -exec sh -c \
    'm="$1/.ripwire-installed-copy"; [ -f "$m" ] && [ "$(cat "$m")" = "${1##*/}" ] && rm -rf "$1"' sh {} \;
  find "$d" -mindepth 1 -maxdepth 1 -name 'ripwire-*' -type d -exec sh -c \
    'f="$(find "$1" ! -type d)" && [ -z "$f" ] && rm -rf "$1"' sh {} \;
  rm -f "$d/.ripwire-manifest-v1"
done
```

A skill you copied by hand carries no marker, so this keeps it; delete that copy yourself.

**3. Hooks**. This removes ripwire's entries (the session-start workflow hook and, if you ran `--hook`, the advisory hooks)
from Claude Code's `settings.json` and Codex's `hooks.json`, keeps every other hook, and saves a `.bak` copy of each file first.

```bash
strip='def ripwire: (.command // "") | (if startswith("\u0027") then (.[1:] | split("\u0027")[0]) else split(" ")[0] end) | test("/hooks/ripwire-[a-z-]+\\.sh$");
  if .hooks then .hooks |= with_entries(.value |= (map(.hooks |= map(select(ripwire | not))) | map(select((.hooks | length) > 0)))) else . end'
for f in "${CLAUDE_CONFIG_DIR:-$HOME/.claude}/settings.json" "${CODEX_HOME:-$HOME/.codex}/hooks.json"; do
  [ -f "$f" ] && cp "$f" "$f.bak" && jq "$strip" "$f.bak" > "$f.tmp" && mv "$f.tmp" "$f"
done
```

The hooks also keep local records in `~/.ripwire`, or in `$RIPWIRE_HOME` if you set it. The ripwire binary
itself never writes there. This removes only ripwire's own entries, then the directory if nothing else is in it:

```bash
h="${RIPWIRE_HOME:-$HOME/.ripwire}"
rm -rf "$h/substitution.jsonl" "$h/routing.jsonl" "$h/routing-pending" "$h/meter.conf" "$h/legend-seen" "$h/legend-seen-codex" "$h/legend-seen-opencode"
rm -f "${XDG_CONFIG_HOME:-$HOME/.config}/opencode/plugin/ripwire-legend-seen.js"   # the opencode legend-seen loader, if you installed it
rmdir "$h" 2>/dev/null || true
```

`meter.conf` is optional and the installer never writes it. With no `meter.conf` (and no `RIPWIRE_METER_ARM`
in the environment) every session is on the `treatment` arm: the hooks inject their routing advice and the
SessionStart primer. To run the router and meter A/B, write `arm=auto` into `$h/meter.conf` (or set
`RIPWIRE_METER_ARM=auto`): the hooks then assign each session to `treatment` or `control` by a stable hash of the
session id (about half each), and control sessions get the same logging and no injected advice. `arm=control` puts
every session in control; `arm=treatment` spells out the default.

**4. The MCP server** (only if you added it).

- Claude Code: `claude mcp remove ripwire`.
- Codex: delete the `[mcp_servers.ripwire]` table from `~/.codex/config.toml`.
- Zed: remove only `ripwire` from `context_servers` in `~/.config/zed/settings.json`.
- Cursor, Gemini CLI, Windsurf: delete the `"ripwire"` entry under `mcpServers` in `.cursor/mcp.json` or
  `~/.cursor/mcp.json`, `~/.gemini/settings.json`, or `~/.codeium/windsurf/mcp_config.json`.
- opencode: delete `"ripwire"` under `"mcp"` in `opencode.json` or `~/.config/opencode/opencode.json`.
- Hermes, openclaw: remove the `ripwire` server you registered with their `mcp` command.

**5. Rules blocks.** If you pasted ripwire's block into `CLAUDE.md`, `AGENTS.md`, `GEMINI.md`, `.cursor/rules`,
`.windsurfrules` or `~/.openclaw/workspace/AGENTS.md`, delete that block.

**6. The cache.** ripwire keeps its index cache, and any repositories it cloned, in one private directory:
`$TMPDIR/ripwire`, else `$XDG_CACHE_HOME/ripwire`, else `/tmp/ripwire-<uid>`. Each tree's blobs are named for the
tree and for the cache format of the ripwire that wrote them (`ripwire-<key>-lean-c<format>p<parser>.bin`), so two
installed versions with different cache formats keep separate blobs. The directory is capped at 2 GiB, and blobs untouched for 30 days are deleted on
the next cache write. Remove all three candidates:

```bash
[ -n "${TMPDIR:-}" ] && rm -rf "${TMPDIR%/}/ripwire"
[ -n "${XDG_CACHE_HOME:-}" ] && rm -rf "$XDG_CACHE_HOME/ripwire"
rm -rf "/tmp/ripwire-$(id -u)"
```

**7. Files in your repositories.** ripwire writes into a repository only when you ask it to. If you no longer
want them, delete `.ripwire_config`, `.ripwire_notes`, `.ripwire_quality_baseline`, `.ripwire_quality_acks`
and `.ripwire_arch_baseline`; check first whether they are committed.
