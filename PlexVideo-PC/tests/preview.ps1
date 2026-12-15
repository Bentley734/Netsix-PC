# Render only the synthetic frames produced by preview.c.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

function Export-PlexPreview([string[]]$Pages,[string]$Path,[int]$Columns,[int]$Width) {
    $height = [int]($Width * 16 / 9)
    $rows = [Math]::Ceiling($Pages.Count / $Columns)
    $sheet = [Drawing.Bitmap]::new(($Width+12)*$Columns+12,($height+12)*$rows+12)
    $graphics = [Drawing.Graphics]::FromImage($sheet)
    try {
        $graphics.Clear([Drawing.Color]::FromArgb(9,7,19))
        $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::Half
        $index=0
        foreach($page in $Pages) {
            $raw=[IO.File]::ReadAllBytes((Resolve-Path "build\$page.bgra").Path)
            if ($raw.Length -ne 864*1536*4) { throw "Unexpected frame size for $page" }
            $bmp=[Drawing.Bitmap]::new(864,1536,[Drawing.Imaging.PixelFormat]::Format32bppRgb)
            try {
                $data=$bmp.LockBits([Drawing.Rectangle]::new(0,0,864,1536),[Drawing.Imaging.ImageLockMode]::WriteOnly,$bmp.PixelFormat)
                [Runtime.InteropServices.Marshal]::Copy($raw,0,$data.Scan0,$raw.Length)
                $bmp.UnlockBits($data)
                $x=12+($index%$Columns)*($Width+12)
                $y=12+[Math]::Floor($index/$Columns)*($height+12)
                $graphics.DrawImage($bmp,[int]$x,[int]$y,$Width,$height)
                $index++
            } finally { $bmp.Dispose() }
        }
        $sheet.Save((Join-Path (Get-Location).Path $Path))
    } finally { $graphics.Dispose(); $sheet.Dispose() }
}

Export-PlexPreview @('home','list','player') 'docs\preview.png' 3 432
Export-PlexPreview @('settings-button','settings','fixed-icon') 'docs\settings.png' 3 432
Export-PlexPreview @('option-0','option-1','option-2','option-3') 'build\settings-rows.png' 4 432
foreach ($page in 'home','list','player','settings') {
    $pages = foreach ($index in 0,1,2,3,4,6,5,7) { "$page-$index" }
    $path = if ($page -eq 'home') { 'docs\themes.png' } else { "build\$page-themes.png" }
    Export-PlexPreview $pages $path 4 324
}
Export-PlexPreview @('square','error') 'build\keyboard.png' 2 432

# The names follow enum menu_style. The gallery pairs light and dark variants.
$names = 'iphone','iphone-dark','liquid-glass','liquid-glass-dark','golden-hour','vice-pink','golden-hour-dark','vice-pink-dark'
[void][IO.Directory]::CreateDirectory((Join-Path (Get-Location).Path 'docs\themes'))
for ($i=0; $i -lt $names.Count; $i++) {
    Export-PlexPreview @("home-$i","list-$i","player-$i") ("docs\themes\" + $names[$i] + ".png") 3 432
}
