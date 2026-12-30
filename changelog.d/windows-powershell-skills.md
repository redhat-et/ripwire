### Added — Install the skills on Windows with PowerShell (#1147, thanks @guirbmuller)

The Windows release zip now carries `skills/install.ps1`, so the skills install natively without Git Bash.
It follows the Bash installer's ownership rules: it links each skill, or copies it with a marker when it
cannot make a link, swaps each one in with a rollback, writes the manifest atomically, and never adopts
or deletes a directory of your own. INSTALL.md gives the Windows PowerShell 5.1 command (`Unblock-File`
first, `pwsh` as the alternative). This route skips the locator subagent and the workflow hook.
Pass `-Codex` to install into `~\.agents\skills`. `test/skillinstallcheck.ps1` runs in the Windows packaging job.
