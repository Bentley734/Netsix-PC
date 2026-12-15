# Windows PowerShell 5.1. All paths are fixtures under this project's build folder.
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$build = [IO.Directory]::CreateDirectory((Join-Path $project 'build')).FullName
if ((Get-Item -LiteralPath $build).Attributes -band [IO.FileAttributes]::ReparsePoint) {
    throw 'Expected an ordinary build folder.'
}
$case = Join-Path $build ('install-test-' + [guid]::NewGuid().ToString('N'))
$zip = Join-Path $case 'release'
$target = Join-Path $case 'Test [VODKA]'
$installer = Join-Path $zip 'Install.ps1'
$renderer = 'mods\Digamma.dll'
$video = 'mods\PlexVideo\Player.dll'
$template = 'mods\PlexVideo\plex.txt.example'
$music = 'mods\Plexify\Player.dll'

# Keep the process check independent of any running game, only for this fixture.
function Get-Process {
    if ($VodkaDir -ne $target) { throw 'Expected the disposable VODKA target.' }
}

function Write-PlexVideoFixture([string]$Root, [string]$Name, [string]$Value) {
    $path = Join-Path $Root $Name
    [void][IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path))
    [IO.File]::WriteAllText($path, $Value)
}

function Assert-PlexVideoFile([string]$Root, [string]$Name, [string]$Value) {
    $path = Join-Path $Root $Name
    if ([IO.File]::ReadAllText($path) -cne $Value) { throw "Unexpected content at $path." }
}

function Assert-PlexVideoFailure([string]$Reason) {
    try { & $installer -VodkaDir $target | Out-Null }
    catch {
        if (!$_.Exception.Message.Contains($Reason)) { throw }
        return
    }
    throw "Expected failure mentioning $Reason."
}

function Get-PlexVideoBackups {
    Get-ChildItem -LiteralPath $target -Directory -Filter 'PlexVideo-backup-*'
}

[void](New-Item -ItemType Directory -Path $case)
try {
    Write-PlexVideoFixture $zip $renderer 'renderer 1'
    Write-PlexVideoFixture $zip $video 'video 1'
    Write-PlexVideoFixture $zip $music 'music 2'
    Write-PlexVideoFixture $zip 'mods\unrelated.dll' 'never install'
    $untouched = @('mods\PlexVideo\plex.txt','mods\PlexVideo\resume.txt','mods\PlexVideo\prefs.bin','mods\Plexify\plex.txt',
                   'mods\Plexify\Spotify.exe','mods\Plexify\Sixify.exe','mods\Plexify\settings.txt','mods\Digamma\Player.dll',
                   'mods\Digamma\preferences.bin','mods\Digamma\saves\cart.sav','mods\Digamma.asi')
    foreach ($name in $untouched) { Write-PlexVideoFixture $zip $name 'never install' }
    Copy-Item -LiteralPath (Join-Path $project 'Install.ps1') -Destination $installer
    Assert-PlexVideoFailure 'vodka.exe'
    Write-PlexVideoFixture $target 'vodka.exe' 'placeholder'
    Assert-PlexVideoFailure 'plex.txt.example'
    Write-PlexVideoFixture $zip $template 'example 1'
    & $installer -VodkaDir $target -WhatIf | Out-Null
    if (Test-Path -LiteralPath "$target\mods") { throw 'Preview wrote files.' }
    $result = & $installer -VodkaDir $target
    if (($result -join ' ') -notmatch 'select Netsix on the phone') { throw 'Incorrect phone label.' }
    $files = @(Get-ChildItem -LiteralPath "$target\mods" -File -Recurse)
    if ($files.Count -ne 3 -or (Test-Path -LiteralPath "$target\mods\Plexify")) {
        throw 'Fresh install added unexpected files or a music app.'
    }
    Assert-PlexVideoFile $target $renderer 'renderer 1'
    Assert-PlexVideoFile $target $video 'video 1'
    Assert-PlexVideoFile $target $template 'example 1'
    if (Get-PlexVideoBackups) { throw 'Fresh install left a backup.' }

    foreach ($name in $untouched) { Write-PlexVideoFixture $target $name "keep $name" }
    & $installer -VodkaDir $target | Out-Null
    if (Test-Path -LiteralPath (Join-Path $target $music)) { throw 'Installed an absent music player.' }
    Write-PlexVideoFixture $target $music 'music 1'
    Write-PlexVideoFixture $zip $renderer 'renderer 2'
    Assert-PlexVideoFailure 'Unrecognized shared renderer'
    Assert-PlexVideoFile $target $renderer 'renderer 1'
    if (Get-PlexVideoBackups) { throw 'Unknown renderer should stop before backup.' }
    # Stand in for the supported releases only inside the disposable ZIP.
    $source = [IO.File]::ReadAllText($installer)
    $hashes = @(
        'D462EB5F202576023D16554C87191F7ED6CC879C27BB29A8D6ED87E0C6DEC206'
        '4B90796CB3AFC701213F0E970C5452F4DDF9D0317978EF938489AC0746065D34'
        '949A826DE8617FB2A6CD49C5239FBC9BD882511A442BD8C06C1FE30550F293C3'
        '1DE10854B435C068F155E8331CC889FFA641CF524F29D2E153AF752A94F43EBB'
    )
    for ($i=1; $i -le $hashes.Count; ++$i) {
        Write-PlexVideoFixture $zip 'fixture' "renderer $i"
        $source = $source.Replace($hashes[$i-1], (Get-FileHash -LiteralPath "$zip\fixture").Hash)
    }
    [IO.File]::WriteAllText($installer, $source)
    & $installer -VodkaDir $target -WarningVariable warnings -WarningAction SilentlyContinue | Out-Null
    if (($warnings -join ' ') -notmatch 'Unrecognized music player') { throw 'Missing version warning.' }
    Assert-PlexVideoFile $target $music 'music 1'
    Assert-PlexVideoFile $target $renderer 'renderer 2'
    $first = @(Get-PlexVideoBackups)
    if ($first.Count -ne 1) { throw 'Expected one renderer backup.' }
    Assert-PlexVideoFile $first[0].FullName $renderer 'renderer 1'
    if (@(Get-ChildItem -LiteralPath "$($first[0].FullName)\mods" -Recurse -File).Count -ne 1) {
        throw 'Backed up unchanged files.'
    }

    # Simulate both known builds in the disposable installer only.
    # The real installer never accepts a hash override.
    $known = '2A100C7D4191AF81E3970C3E1E440D836CECD03601B0A5924D4BEC81D4E282D5'
    $focus = '957D96D657EB28A32F2FDA66F463B6CC64E7D595D5C17020554867F6782093B1'
    $source = [IO.File]::ReadAllText($installer)
    if (!$source.Contains($known) -or !$source.Contains($focus)) { throw 'Unexpected music version gate.' }
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $digest = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::ASCII.GetBytes('music 1'))).Replace('-', '')
        $supported = [BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::ASCII.GetBytes('music 2'))).Replace('-', '')
    }
    finally { $sha.Dispose() }
    [IO.File]::WriteAllText($installer, $source.Replace($known, $digest).Replace($focus, $supported))
    Write-PlexVideoFixture $zip $renderer 'renderer 3'
    Write-PlexVideoFixture $zip $video 'video 2'
    & $installer -VodkaDir $target -WhatIf | Out-Null
    Assert-PlexVideoFile $target $music 'music 1'
    Assert-PlexVideoFile $target $renderer 'renderer 2'

    # Allow hashing, but fail moving the final target after the first two changes.
    $lock = [IO.File]::Open((Join-Path $target $music), 'Open', 'Read', 'Read')
    try { Assert-PlexVideoFailure 'Previous files are intact' } finally { $lock.Dispose() }
    Assert-PlexVideoFile $target $renderer 'renderer 2'
    Assert-PlexVideoFile $target $video 'video 1'
    Assert-PlexVideoFile $target $music 'music 1'
    if (@(Get-PlexVideoBackups).Count -ne 1) { throw 'Rollback left staging files.' }

    & $installer -VodkaDir $target | Out-Null
    & $installer -VodkaDir $target -WarningAction Stop | Out-Null
    Assert-PlexVideoFile $target $music 'music 2'
    Assert-PlexVideoFile $target $video 'video 2'
    Assert-PlexVideoFile $target $renderer 'renderer 3'
    $backups = @(Get-PlexVideoBackups)
    if ($backups.Count -ne 2) { throw 'Wrong backup count after update and reinstall.' }
    $second = ($backups | Where-Object { $_.FullName -ne $first[0].FullName }).FullName
    Assert-PlexVideoFile $second $renderer 'renderer 2'
    Assert-PlexVideoFile $second $video 'video 1'
    Assert-PlexVideoFile $second $music 'music 1'
    if (Test-Path -LiteralPath (Join-Path $second $template)) { throw 'Backed up an unchanged template.' }
    if (!(Test-Path -LiteralPath "$second\Restore.txt")) { throw 'Missing rollback instructions.' }

    # A themed update must not replace or warn about a working music player.
    Write-PlexVideoFixture $zip $renderer 'renderer 4'
    Write-PlexVideoFixture $zip $video 'video 3'
    Write-PlexVideoFixture $zip $music 'music 2 recompiled'
    & $installer -VodkaDir $target -WarningAction Stop | Out-Null
    Assert-PlexVideoFile $target $renderer 'renderer 4'
    Assert-PlexVideoFile $target $video 'video 3'
    Assert-PlexVideoFile $target $music 'music 2'
    $third = @(Get-PlexVideoBackups | Where-Object { $_.FullName -notin $backups.FullName })
    if ($third.Count -ne 1 -or (Test-Path -LiteralPath (Join-Path $third[0].FullName $music))) {
        throw 'Unexpected backup for the audio-focus build.'
    }
    $result = & $installer -VodkaDir $target -WarningAction Stop
    if ($result -ne 'Netsix is already up to date.') { throw 'Unexpected reinstall result.' }
    # Keep the working music DLL from Plex 0.1.1 without a version warning.
    $music011 = '8440EE3F11437C64C24164A85612058D82F991F5EFD73715E45E7E3DF41900AE'
    Write-PlexVideoFixture $target $music 'music from Plex 0.1.1'
    $hash011 = (Get-FileHash -LiteralPath (Join-Path $target $music)).Hash
    [IO.File]::WriteAllText($installer, [IO.File]::ReadAllText($installer).Replace($music011, $hash011))
    & $installer -VodkaDir $target -WarningAction Stop | Out-Null
    Assert-PlexVideoFile $target $music 'music from Plex 0.1.1'
    # Upgrade the previous shared renderer while retaining the Spotify 0.1.1 player and existing data.
    $spotify011 = 'FB6619979EBDE9F6D866C3226302E68C422FBEDE171485FABF8D01C5B2C34E98'
    Write-PlexVideoFixture $target $music 'music from Spotify 0.1.1'
    $musicDigest = (Get-FileHash -LiteralPath (Join-Path $target $music)).Hash
    [IO.File]::WriteAllText($installer, [IO.File]::ReadAllText($installer).Replace($spotify011, $musicDigest))
    Write-PlexVideoFixture $zip $renderer 'Netsix renderer'
    Write-PlexVideoFixture $zip $video 'Netsix player'
    & $installer -VodkaDir $target -WarningAction Stop | Out-Null
    Assert-PlexVideoFile $target $renderer 'Netsix renderer'
    Assert-PlexVideoFile $target $video 'Netsix player'
    Assert-PlexVideoFile $target $music 'music from Spotify 0.1.1'
    foreach ($name in $untouched) { Assert-PlexVideoFile $target $name "keep $name" }
    Write-Output 'Netsix installer passed preview, fresh install, version checks, rollback, audio-focus preservation and no-op reinstall.'
} finally {
    $scratch = Get-Item -LiteralPath $case
    if ($scratch.Parent.FullName -eq $build -and $scratch.Name -match '^install-test-[0-9a-f]{32}$' -and
        !($scratch.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        Remove-Item -LiteralPath $scratch.FullName -Recurse -Force
    }
}
