# Extract the ZIP outside VODKA. Run .\Install.ps1 -WhatIf to preview.
# For a portable installation use .\Install.ps1 -VodkaDir 'D:\VODKA'.
[CmdletBinding(SupportsShouldProcess)]
param(
    [ValidateNotNullOrEmpty()]
    [string]$VodkaDir = (Join-Path $env:LOCALAPPDATA 'VODKA')
)

$ErrorActionPreference = 'Stop'
# Upgrade only the legacy music player. Keep the working audio-focus build
# even when rebuilding the package produces a differently timestamped DLL.
$oldMusicHash = '2A100C7D4191AF81E3970C3E1E440D836CECD03601B0A5924D4BEC81D4E282D5'
$focusMusicHash = '957D96D657EB28A32F2FDA66F463B6CC64E7D595D5C17020554867F6782093B1'
$music = 'mods\Plexify\Player.dll'

function Get-PlexVideoDigest([string]$Path) {
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $stream = [IO.File]::OpenRead($Path)
        try { [BitConverter]::ToString($sha.ComputeHash($stream)).Replace('-', '') }
        finally { $stream.Dispose() }
    } finally { $sha.Dispose() }
}

function Test-PlexVideoPath([string]$Path, [bool]$Directory) {
    if (!(Test-Path -LiteralPath $Path)) { return $false }
    $item = Get-Item -LiteralPath $Path -Force
    if ($item.PSProvider.Name -ne 'FileSystem' -or $item.PSIsContainer -ne $Directory -or
        ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Unexpected file type or link at $Path."
    }
    return $true
}

if (!(Test-PlexVideoPath $VodkaDir $true) -or
    !(Test-PlexVideoPath (Join-Path $VodkaDir 'vodka.exe') $false)) {
    throw 'Use -VodkaDir with the folder containing vodka.exe.'
}
$root = (Get-Item -LiteralPath $VodkaDir).FullName
if ($root -eq $PSScriptRoot -or $PSScriptRoot.StartsWith(
        $root.TrimEnd('\') + '\', [StringComparison]::OrdinalIgnoreCase)) {
    throw 'Extract the ZIP outside VODKA and run Install.ps1 there.'
}
if (Get-Process -Name 'vodka','larp','game_scarlett_master','GTAVI','GTA6' -ErrorAction SilentlyContinue) {
    throw 'Close VODKA and the game before installing Plex.'
}

# Validate the complete plan before writing. Only the four named files are eligible.
$missing = @()
foreach ($folder in 'mods','mods\PlexVideo') {
    if (!(Test-PlexVideoPath (Join-Path $PSScriptRoot $folder) $true)) {
        throw "Missing $folder. Extract the entire release ZIP before installing."
    }
    $destination = Join-Path $root $folder
    if (!(Test-PlexVideoPath $destination $true)) { $missing += $destination }
}
$package = @('mods\Digamma.dll','mods\PlexVideo\Player.dll','mods\PlexVideo\plex.txt.example')
if ((Test-PlexVideoPath (Join-Path $root 'mods\Plexify') $true) -and
    (Test-PlexVideoPath (Join-Path $root $music) $false)) {
    if ((Test-PlexVideoPath (Join-Path $PSScriptRoot 'mods\Plexify') $true) -and
        (Test-PlexVideoPath (Join-Path $PSScriptRoot $music) $false)) {
        $package += $music
    } else {
        Write-Warning 'No optional music update in this package. Leaving the existing player unchanged.'
    }
}
$backup = Join-Path $root ('PlexVideo-backup-' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
$changes = @()
foreach ($name in $package) {
    $source = Join-Path $PSScriptRoot $name
    $target = Join-Path $root $name
    if (!(Test-PlexVideoPath $source $false)) { throw "Missing $name. Extract the entire release ZIP." }
    $incoming = Get-PlexVideoDigest $source
    $before = if (Test-PlexVideoPath $target $false) { Get-PlexVideoDigest $target }
    if ($before -eq $incoming) { continue }
    if ($name -eq $music -and $before -eq $focusMusicHash) { continue }
    if ($name -eq $music -and $before -ne $oldMusicHash) {
        Write-Warning "Unrecognized music player version. Leaving $music unchanged. Automatic audio focus may be unavailable."
        continue
    }
    $changes += [pscustomobject]@{
        Name = $name; Source = $source; Target = $target; Before = $before; Incoming = $incoming
        Original = Join-Path $backup $name
        Stage = Join-Path $backup ('new-' + $changes.Count)
        Saved = $false; Installed = $false
    }
}

if (!$changes.Count) {
    Write-Output 'Plex is already up to date.'
    return
}
$previous = @($changes | Where-Object Before)
if ($previous.Count) { Write-Output "Back up $($previous.Name -join ', ') to $backup." }
Write-Output "Install $($changes.Name -join ', ')."
if (!$PSCmdlet.ShouldProcess($root, 'Install Plex and update the shared phone renderer')) { return }

$created = @()
$staged = $false
$restorePath = Join-Path $backup 'Restore.txt'
try {
    # Stage beside mods for same-volume moves. Never overwrite an existing backup.
    [void](New-Item -ItemType Directory -Path $backup)
    $staged = $true
    foreach ($file in $changes) {
        [IO.File]::Copy($file.Source, $file.Stage, $false)
        if ((Get-PlexVideoDigest $file.Stage) -ne $file.Incoming) { throw "Staging failed for $($file.Name)." }
    }
    foreach ($folder in $missing) {
        [void][IO.Directory]::CreateDirectory($folder)
        $created = @($folder) + $created
    }
    foreach ($file in $changes) {
        if ($file.Before) {
            [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($file.Original))
            [IO.File]::Move($file.Target, $file.Original)
            $file.Saved = $true
            if ((Get-PlexVideoDigest $file.Original) -ne $file.Before) {
                throw "$($file.Name) changed during the install."
            }
        }
        [IO.File]::Move($file.Stage, $file.Target)
        $file.Installed = $true
    }
    if ($previous.Count) {
        $instructions = @(
            'Close VODKA, the game and the standalone music player.'
            foreach ($file in $changes) { "Move $($file.Target) out of the mods folder." }
            "Copy this backup's mods folder back into $root, keeping the subfolders."
            'Keep your other files, preferences, saves and Plex settings in place.'
        )
        [IO.File]::WriteAllLines($restorePath, [string[]]$instructions, [Text.Encoding]::UTF8)
    } else {
        [IO.Directory]::Delete($backup) # Empty staging folder only.
    }
} catch {
    $cause = $_.Exception.Message
    $incomplete = $false
    foreach ($file in $changes) {
        try {
            if ($file.Installed) { [IO.File]::Move($file.Target, $file.Stage) }
            if ($file.Saved) { [IO.File]::Move($file.Original, $file.Target) }
        } catch {
            $incomplete = $true
            Write-Warning "Could not restore $($file.Target). $($_.Exception.Message)"
        }
    }
    if ($incomplete) {
        throw "Install failed. $cause Close the game and restore the remaining originals from $backup\mods."
    }
    foreach ($folder in $created) {
        try { [IO.Directory]::Delete($folder) } catch { Write-Warning "Kept folder $folder." }
    }
    if ($staged) {
        try {
            foreach ($file in $changes) { [IO.File]::Delete($file.Stage) }
            [IO.File]::Delete($restorePath)
            foreach ($folder in @("$backup\mods\PlexVideo", "$backup\mods\Plexify", "$backup\mods", $backup)) {
                if ([IO.Directory]::Exists($folder)) { [IO.Directory]::Delete($folder) }
            }
        } catch { Write-Warning "Some staging files remain in $backup." }
    }
    throw "Install failed. $cause Previous files are intact."
}

if ($previous.Count) { Write-Output "For manual rollback, follow $restorePath." }
Write-Output "Plex is installed in $root\mods. Enable Digamma.dll in VODKA and select Plex on the phone."
