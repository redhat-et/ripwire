# Install the user-facing skills from the Windows release. See install.sh for the marker and manifest formats.
[CmdletBinding()]
param([switch]$Codex)

$ErrorActionPreference = 'Stop'
$marker = '.ripwire-installed-copy'
$utf8 = [Text.UTF8Encoding]::new($false)

function Test-ManagedSkill($item) {
    if (!$item.PSIsContainer) { return $false }
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        return $item.LinkType -eq 'SymbolicLink' -and (
            $previous -ccontains "skill=$($item.Name)" -or
            $item.Target -contains (Join-Path $PSScriptRoot $item.Name)
        )
    }
    # A user can replace a managed link with a real directory. The old manifest alone proves nothing.
    $file = Join-Path $item.FullName $marker
    if (![IO.File]::Exists($file) -or ([IO.File]::GetAttributes($file) -band [IO.FileAttributes]::ReparsePoint)) {
        return $false
    }
    return [IO.File]::ReadAllText($file).TrimEnd("`r", "`n") -ceq $item.Name
}

function Remove-SkillEntry($item) {
    if ([IO.Path]::GetDirectoryName($item.FullName) -ne $destination) { throw "Outside skills directory: $item" }
    # Delete a directory link itself, never the contents of its target.
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        [IO.Directory]::Delete($item.FullName)
    } else {
        [IO.Directory]::Delete($item.FullName, $true)
    }
}

function Install-Skill($skill, $old) {
    $path = Join-Path $destination $skill.Name
    $stage = Join-Path $destination ('.ripwire-new-' + [guid]::NewGuid())
    $source = [IO.File]::ReadAllText((Join-Path $skill.FullName 'SKILL.md'))
    if (!$source) { throw "Empty SKILL.md in $skill" }
    $readback = Join-Path $stage 'SKILL.md'
    try {
        try {
            $link = New-Item -ItemType SymbolicLink -Path $stage -Target $skill.FullName
            if ($link.LinkType -ne 'SymbolicLink' -or [IO.File]::ReadAllText($readback) -cne $source) {
                throw 'Link verification failed'
            }
            $action = 'linked'
        } catch {
            # Windows without Developer Mode or symlink privilege needs a marked copy.
            if (Test-Path -LiteralPath $stage) { Remove-SkillEntry (Get-Item -LiteralPath $stage -Force) }
            Copy-Item -LiteralPath $skill.FullName -Destination $stage -Recurse
            if ([IO.File]::ReadAllText($readback) -cne $source) { throw "Unreadable copy of $skill" }
            [IO.File]::WriteAllText((Join-Path $stage $marker), "$($skill.Name)`n", $utf8)
            $action = 'copied'
        }
        if ($old) { Remove-SkillEntry $old }
        [IO.Directory]::Move($stage, $path)
        Write-Output "$action $($skill.Name)"
    } finally {
        if (Test-Path -LiteralPath $stage) { Remove-SkillEntry (Get-Item -LiteralPath $stage -Force) }
    }
}

try {
    $root = if ($Codex) { $env:AGENTS_HOME } else { $env:CLAUDE_CONFIG_DIR }
    if (!$root) {
        $folder = if ($Codex) { '.agents' } else { '.claude' }
        $root = Join-Path $env:USERPROFILE $folder
    }
    if ($root -notmatch '^(?:[a-z]:[\\/]|[\\/]{2}[^\\/]+[\\/][^\\/]+)') {
        throw "Expected an absolute configuration root, got '$root'"
    }
    $destination = [IO.Directory]::CreateDirectory((Join-Path $root 'skills')).FullName
    if ($destination -eq $PSScriptRoot) { throw 'Cannot install into the source directory' }
    $manifest = Join-Path $destination '.ripwire-manifest-v1'
    $previous = @()
    $existing = @{}
    foreach ($item in Get-ChildItem -LiteralPath $destination -Force) {
        if ($item.Name -eq '.ripwire-manifest-v1') {
            if ($item.PSIsContainer -or $item.LinkType) { throw "Invalid manifest: $manifest" }
            $previous = [IO.File]::ReadAllLines($manifest)
            if ($previous[0] -cne 'version=1') { throw "Unknown manifest format: $manifest" }
        } elseif ($item.Name -like 'ripwire-*') {
            $existing[$item.Name] = $item
        }
    }

    $skills = @(Get-ChildItem -LiteralPath $PSScriptRoot -Directory -Filter 'ripwire-*' | Where-Object {
        !(Select-String -LiteralPath (Join-Path $_.FullName 'SKILL.md') -Pattern '^audience: contributor' -Quiet)
    } | Sort-Object Name)
    if (!$skills.Count) { throw "No user skills found in $PSScriptRoot" }
    $lines = @('version=1')
    foreach ($skill in $skills) {
        $old = $existing[$skill.Name]
        $existing.Remove($skill.Name)
        if ($old -and !(Test-ManagedSkill $old)) {
            Write-Output "kept $($old.Name) (user-owned)"
            continue
        }
        Install-Skill $skill $old
        $lines += "skill=$($skill.Name)"
    }
    foreach ($old in $existing.Values) {
        if ($previous -ccontains "skill=$($old.Name)" -and (Test-ManagedSkill $old)) {
            Remove-SkillEntry $old
            Write-Output "removed $($old.Name)"
        } else {
            Write-Output "kept $($old.Name) (user-owned)"
        }
    }
    [IO.File]::WriteAllText($manifest, ($lines -join "`n") + "`n", $utf8)
    Write-Output "$($lines.Count - 1) ripwire skills active in $destination"
} catch {
    [Console]::Error.WriteLine('ripwire: ' + ($_.Exception.Message -replace '[\r\n]+', ' '))
    exit 1
}
