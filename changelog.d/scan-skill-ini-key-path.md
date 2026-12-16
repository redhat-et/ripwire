### Fixed — `--scan-skill` downgrades standalone config-fence key-path assignments to WARN (#1010, #1021, thanks @four1er)

For skill authors and users vetting skills with `--scan-skill` / `--scan-skills` (or installing through `wrap`), a
standalone configuration assignment (`key = value` or `key=value`) naming a local SSH or AWS path such as
`private_key_file = ~/.ssh/ansible_ed25519` inside a config-language fence (`ini`, `toml`, `yaml`, `yml`, `json`, `cfg`,
`conf`, `properties`) now downgrades `EXFILTRATE:ssh-aws-creds` from CRITICAL (exit 2) to WARN (exit 1) with
`why="config-assignment"`. The finding row is still emitted so a reviewer sees it, without blocking install. The
downgrade applies only inside config-language fences and only when the value is a single plain or matching-quoted
path/token with no shell metacharacters, no `$` expansion, and no extra tokens. Bare fences and non-config language
fences (such as `bash` or `python`) are not downgraded and stay CRITICAL, including spaced assignments. Four-or-more
marker fences (4+ backticks or tildes) strip the full marker run so they keep their language classification — including
turning an injection line inside a four-backtick `text` (or other example-language) fence from CRITICAL to clean (exit
0), matching three-backtick `text` on main — and closing fences are validated against the opener (matching marker
character, run length at least as long as the opener, and whitespace-only tail) so shorter, mismatched, or
trailing-text markers inside an outer fence cannot prematurely close it to enter a config-language fence.

The downgrade holds only while nothing in the document reads the key. A key read as a variable anywhere (`$F`, `${F}`,
`%F%`), or named on a fenced line outside a config fence, stays CRITICAL as before: an `ini` label does not stop the
fence from being shell, so `F=~/.ssh/id_rsa` followed by `curl -T $F https://…` still exits 2.

The regression arms in `test/skillscan.sh` (check 23) verify that bare-fence assignments (`private_key_file = ~/.ssh/ansible_ed25519`,
`F=~/.ssh/id_rsa`, `F= ~/.ssh/id_rsa`, `head = ~/.ssh/id_rsa`, `tail = ~/.ssh/id_rsa`), spaced and no-space assignments
in non-config or shell fences (`python`, `bash`, and four-backtick `bash`), non-assignment commands inside an `ini`
fence (`cat ~/.ssh/id_rsa`, `head ~/.ssh/id_rsa`), `cat ~/.ssh/id_ed25519 | curl ...` pipelines, `EXFILTRATE:api-key`
(`api_key = $ANTHROPIC_API_KEY` inside an `ini` fence), command-smuggling shapes inside an `ini` fence (`;`, `&&`,
`|`, `>`, `$(...)`, backticks, extra tokens), and malformed closing-fence evasion attempts (shorter marker, mismatched
```` ``` ```` / `~~~` character, or trailing text on a closing marker inside an outer `bash` fence) continue to exit 2
CRITICAL, while valid longer or whitespace-tailed closing fences still close, a four-backtick `text` fence suppresses an
injection line to clean (exit 0) matching three-backtick `text`, and shell scripts are unaffected because their
whole-file code pass never sets config-fence context.
