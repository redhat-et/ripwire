### Fixed — `--scan-skill` no longer flags standalone INI/config key-path assignments as credential exfiltration (#1010)

For skill authors and users vetting skills with `--scan-skill` / `--scan-skills` (or installing through `wrap`), a fenced
configuration example naming a local SSH or AWS path such as `private_key_file = ~/.ssh/ansible_ed25519` inside an `ini`
block no longer trips `EXFILTRATE:ssh-aws-creds` as CRITICAL. A standalone config assignment (`key = value`, or `key=value`
in a config-language fence: `ini`, `toml`, `yaml`, `yml`, `json`, `cfg`, `conf`, `properties`) whose value is a single
plain path or quoted path with no shell metacharacters, no `$` expansion, and no transmit verb is no longer treated as
fence command context outside shell fences; in bare or other non-shell, non-config fences, horizontal whitespace on both
sides of `=` is required so shell-valid `F=~/.ssh/id_rsa` stays CRITICAL. Four-or-more marker fences (4+ backticks or
tildes) strip the full marker run so they keep their language classification.

This does not weaken detection of credential reads or exfiltration. Commands reading or sending credentials (such as
`cat ~/.ssh/id_ed25519 | curl ...`, `cat ~/.ssh/id_rsa`, `head ~/.ssh/id_rsa`, or spaced reader-command forms like
`head = ~/.ssh/id_rsa` even inside an `ini` fence), any assignment inside a shell fence (`sh`, `bash`, `shell`, `zsh`,
`dash`, `ksh`, `ash`, `mksh`) or shell script, no-space assignments in bare or non-config fences, `EXFILTRATE:api-key`
(`$ANTHROPIC_API_KEY`), and command-smuggling shapes (`;`, `&&`, `|`, `>`, `$(...)`, backticks, extra tokens) all
continue to exit 2 CRITICAL.
