// hooks/opencode/ripwire-legend-seen.js — the opencode plugin twin of hooks/ripwire-legend-seen.sh (lane LS1).
//
// opencode has no shell hooks; it loads plugin modules from {plugin,plugins}/*.{ts,js} under ~/.config/opencode (or a
// project's .opencode/). This plugin hands each event to the SAME shell hook Claude Code uses, in that hook's payload
// shape, so the per-session FILE, the rewrite rules and every safety rule live in one place:
//   before a shell call  -> PreToolUse: the hook may answer an updatedInput command (--legend-seen=FILE inserted after
//                           the binary word); the call's command takes it, nothing else changes
//   after a shell call   -> PostToolUse: the output the agent received; a truncated output is not recorded (as an
//                           interrupted one)
//   session compacted / deleted -> the session's FILE is forgotten (a compacted context no longer holds it)
// A subagent runs in its own opencode session, so it gets its own FILE. Any surprise (no bash, no jq, the hook missing,
// a parse error, an event shape this file does not know) leaves the call untouched. RIPWIRE_LEGEND_SEEN=0 turns it off
// (the hook reads it).
//
// TWO plugin APIs, one module (measured against opencode 2.0.29, 2026-12-28):
//   opencode 1.x calls every exported function as a plugin factory, ({ directory }) => hooks, with the hook names
//     "tool.execute.before" / "tool.execute.after" / "event" and the shell tool named "bash".
//   opencode 2.x refuses a module without a DEFAULT export carrying an id and an effect or setup function ("Plugin must
//     export a default definition with an id and an effect or setup function"), registers hooks through
//     setup(api) -> api.tool.hook("execute.before" | "execute.after", fn), rewrites a call when the hook assigns
//     ev.input, delivers events as { type, data: { sessionID } }, and names the shell tool "shell".
// 2.x validates the default as a plain OBJECT (a function with id/setup attached is refused: "Expected object"), and 1.x
// calls every exported function, so no single value serves both. The default is chosen once, at load, from the host's
// own `<execPath> --version` (~0.13 s, measured): "opencode vN.…" with N >= 2 gets the { id, setup } object, anything
// else (opencode 1.x, an unrecognized host) gets the 1.x factory, which on a 2.x host is only a load warning, never a
// crash. RIPWIRE_OPENCODE_API=1|2 pins the choice. Both tool names are accepted under both APIs.
// Installed by skills/install.sh --opencode (the loader re-exports this module's default). Gate: test/legendseenportcheck.sh.
import { spawnSync } from "node:child_process";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const HOOK = join(dirname(fileURLToPath(import.meta.url)), "..", "ripwire-legend-seen.sh");
const SHELL_TOOLS = new Set(["bash", "shell"]);
const stateRoot = () =>
  process.env.RIPWIRE_LEGEND_STATE ??
  join(process.env.RIPWIRE_HOME ?? join(process.env.HOME ?? "", ".ripwire"), "legend-seen-opencode");

function hook(event) {
  try {
    const r = spawnSync("bash", [HOOK], {
      input: JSON.stringify(event),
      encoding: "utf8",
      env: { ...process.env, RIPWIRE_LEGEND_STATE: stateRoot() },
      timeout: 10000,
    });
    if (r.status !== 0 || !r.stdout || !r.stdout.trim()) return {};
    return JSON.parse(r.stdout);
  } catch {
    return {};
  }
}

// The three translations both APIs share. Each returns nothing on a call it does not own.
function rewrite(sessionID, directory, command) {
  const res = hook({
    hook_event_name: "PreToolUse",
    session_id: sessionID,
    cwd: directory,
    tool_name: "Bash",
    tool_input: { command },
  });
  const cmd = res?.hookSpecificOutput?.updatedInput?.command;
  return typeof cmd === "string" && cmd.length > 0 ? cmd : undefined;
}

function record(sessionID, directory, command, stdout, truncated) {
  hook({
    hook_event_name: "PostToolUse",
    session_id: sessionID,
    cwd: directory,
    tool_name: "Bash",
    tool_input: { command: typeof command === "string" ? command : "" },
    tool_response: { stdout: typeof stdout === "string" ? stdout : "", interrupted: Boolean(truncated), isImage: false },
  });
}

function forget(type, sessionID) {
  if (type !== "session.compacted" && type !== "session.deleted") return;
  if (typeof sessionID === "string") hook({ hook_event_name: "PreCompact", session_id: sessionID });
}

// opencode 2.x hands the finished call as { status, result: { output?, content: [{ type: "text", text }], metadata? } };
// the shell tool's text is the first content part (a later part is opencode's own "Exited with code N" note).
function resultText(result) {
  if (typeof result?.output === "string") return result.output;
  const first = Array.isArray(result?.content) ? result.content.find((c) => c?.type === "text") : undefined;
  return typeof first?.text === "string" ? first.text : "";
}

function isTruncated(result) {
  const m = result?.metadata;
  return Boolean(m?.truncated ?? m?.metadata?.truncated);
}

// ── opencode 2.x ──────────────────────────────────────────────────────────────────────────────────────────────────
async function setup(api) {
  const directory = api?.location?.directory ?? process.cwd();
  await api.tool.hook("execute.before", (ev) => {
    if (!SHELL_TOOLS.has(ev?.tool) || typeof ev?.input?.command !== "string") return;
    const cmd = rewrite(ev.sessionID, directory, ev.input.command);
    if (cmd !== undefined) ev.input = { ...ev.input, command: cmd };
  });
  await api.tool.hook("execute.after", (ev) => {
    if (!SHELL_TOOLS.has(ev?.tool) || ev?.status !== "completed") return;
    record(ev.sessionID, directory, ev?.input?.command, resultText(ev.result), isTruncated(ev.result));
  });
  await api.event.subscribe((e) => forget(e?.type, e?.data?.sessionID ?? e?.data?.info?.id));
}

// ── opencode 1.x ──────────────────────────────────────────────────────────────────────────────────────────────────
export const RipwireLegendSeen = async ({ directory }) => ({
  "tool.execute.before": async (input, output) => {
    if (!SHELL_TOOLS.has(input?.tool) || typeof output?.args?.command !== "string") return;
    const cmd = rewrite(input.sessionID, directory, output.args.command);
    if (cmd !== undefined) output.args.command = cmd;
  },
  "tool.execute.after": async (input, output) => {
    if (!SHELL_TOOLS.has(input?.tool)) return;
    record(input.sessionID, directory, input?.args?.command, output?.output, output?.metadata?.truncated);
  },
  event: async ({ event }) => forget(event?.type, event?.properties?.sessionID ?? event?.properties?.info?.id),
});

function hostMajor() {
  try {
    const r = spawnSync(process.execPath, ["--version"], { encoding: "utf8", timeout: 5000 });
    const m = /^opencode v(\d+)\./.exec(typeof r.stdout === "string" ? r.stdout.trim() : "");
    return m ? Number(m[1]) : 0;
  } catch {
    return 0;
  }
}

const pinned = process.env.RIPWIRE_OPENCODE_API;
const useV2 = pinned === "2" || (pinned !== "1" && hostMajor() >= 2);
export default useV2 ? { id: "ripwire.legend-seen", setup } : (input) => RipwireLegendSeen(input);
