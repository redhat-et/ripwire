# Run in a fresh pwsh process. Exercise the unzipped Windows package when supplied.
$ErrorActionPreference = 'Stop'
$source = if ($env:RW_DIR) { Join-Path $env:RW_DIR 'skills' } else { Join-Path $PSScriptRoot '../skills' }
$installer = Join-Path $source 'install.ps1'
if (!(Test-Path -LiteralPath $installer -PathType Leaf)) { throw "Missing $installer" }

$work = Join-Path $env:RUNNER_TEMP ("skills test " + [guid]::NewGuid())
$env:HOME = $env:USERPROFILE = (New-Item -ItemType Directory -Path $work).FullName
$env:CLAUDE_CONFIG_DIR = $env:AGENTS_HOME = $null
$default = Join-Path $work '.claude/skills'
$expected = @(Get-ChildItem -LiteralPath $source -Directory -Filter 'ripwire-*' | Where-Object {
    !(Select-String -LiteralPath (Join-Path $_.FullName 'SKILL.md') -Pattern '^audience: contributor' -Quiet)
} | Sort-Object Name | ForEach-Object Name)
if (!$expected.Count) { throw 'No user skills in the package' }

function Assert-Installed($dir, $names, [switch]$Copies) {
    $manifest = Join-Path $dir '.ripwire-manifest-v1'
    $lines = @('version=1') + @($names | ForEach-Object { "skill=$_" })
    $bytes = [IO.File]::ReadAllBytes($manifest)
    if ([Text.Encoding]::UTF8.GetString($bytes) -cne (($lines -join "`n") + "`n")) {
        throw "Wrong manifest entries or encoding in $manifest"
    }
    foreach ($name in $names) {
        $item = Get-Item -LiteralPath (Join-Path $dir $name) -Force
        $file = Join-Path $item.FullName 'SKILL.md'
        if ((Get-FileHash -LiteralPath $file).Hash -ne (Get-FileHash -LiteralPath (Join-Path $source "$name/SKILL.md")).Hash) {
            throw "Wrong contents in $file"
        }
        if ($Copies -or !$item.LinkType) {
            $marker = Join-Path $item.FullName '.ripwire-installed-copy'
            if ([IO.File]::ReadAllText($marker) -cne "$name`n") { throw "Wrong marker in $marker" }
        }
    }
}

& pwsh -NoProfile -NonInteractive -File $installer
if ($LASTEXITCODE) { throw 'Fresh install failed' }
Assert-Installed $default $expected
$mine = New-Item -ItemType Directory -Path (Join-Path $default 'ripwire-mine')
$sentinel = Join-Path $mine.FullName 'notes'
[IO.File]::WriteAllText($sentinel, 'mine')
# Even a stale manifest entry must not confer ownership of a real directory.
[IO.File]::AppendAllText((Join-Path $default '.ripwire-manifest-v1'), "skill=ripwire-mine`n")
$again = & pwsh -NoProfile -NonInteractive -File $installer
if ($LASTEXITCODE -or !($again -match 'kept ripwire-mine')) { throw 'Re-run did not report the user directory' }
Assert-Installed $default $expected

# Simulate a release without one skill. Keep the original package intact.
$next = New-Item -ItemType Directory -Path (Join-Path $work 'next release')
Copy-Item -LiteralPath $installer -Destination $next.FullName
$remaining = @($expected | Select-Object -Skip 1)
foreach ($name in $remaining) { Copy-Item -LiteralPath (Join-Path $source $name) -Destination $next.FullName -Recurse }
& (Join-Path $next.FullName 'install.ps1')
Assert-Installed $default $remaining
if (Get-ChildItem -LiteralPath $default -Force | Where-Object Name -eq $expected[0]) { throw 'Retired skill remains' }
if ([IO.File]::ReadAllText($sentinel) -cne 'mine') { throw 'User file changed' }

# Force the no-privilege path even on runners that can create symbolic links.
$target = New-Item -ItemType Directory -Path (Join-Path $work 'real root')
# An interrupted legacy install may leave a zero-byte manifest and empty directory trees.
$copies = Join-Path $target.FullName 'skills'
[void][IO.Directory]::CreateDirectory((Join-Path $copies "$($expected[0])/empty"))
[IO.File]::WriteAllText((Join-Path $copies '.ripwire-manifest-v1'), '')
$env:AGENTS_HOME = (New-Item -ItemType Junction -Path (Join-Path $work 'alias') -Target $target.FullName).FullName
& {
    function New-Item { throw [UnauthorizedAccessException]::new('No symbolic link privilege') }
    & $installer -Codex
}
Assert-Installed $copies $expected -Copies
# A copy can outlive the manifest if publishing a release was interrupted.
[IO.File]::Delete((Join-Path $copies '.ripwire-manifest-v1'))
$env:CLAUDE_CONFIG_DIR = $target.FullName
& (Join-Path $next.FullName 'install.ps1')
Assert-Installed $copies $remaining
if (Test-Path -LiteralPath (Join-Path $copies $expected[0])) { throw 'Retired copy remains' }
$env:CLAUDE_CONFIG_DIR = 'relative'
& pwsh -NoProfile -NonInteractive -File $installer 2>&1 | Out-Null
if (!$LASTEXITCODE) { throw 'Accepted a relative root' }
Write-Host "Verified $($expected.Count) user skills, re-run, pruning, user files, junction and copy fallback."
