# Convert the existing Plex Video tile to the host's 256x256 RGBA resource.
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$icon = [Drawing.Bitmap]::new((Join-Path $PSScriptRoot 'icon.png'))
$tile = [Drawing.Bitmap]::new(256,256)
$graphics = [Drawing.Graphics]::FromImage($tile)
try {
    $graphics.InterpolationMode = [Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $graphics.PixelOffsetMode = [Drawing.Drawing2D.PixelOffsetMode]::Half
    $graphics.DrawImage($icon,[Drawing.Rectangle]::new(0,0,256,256),36,36,1976,1976,[Drawing.GraphicsUnit]::Pixel)
    $pixels = [byte[]]::new(256*256*4)
    $i = 0
    for ($y=0; $y -lt 256; ++$y) {
        for ($x=0; $x -lt 256; ++$x) {
            $pixel = $tile.GetPixel($x,$y)
            $pixels[$i++]=$pixel.R
            $pixels[$i++]=$pixel.G
            $pixels[$i++]=$pixel.B
            $radius = [Math]::Sqrt(($x-127.5)*($x-127.5)+($y-127.5)*($y-127.5))
            $pixels[$i++]=[byte]($pixel.A*[Math]::Max(0.0,[Math]::Min(1.0,128.25-$radius)))
        }
    }
    if ($pixels[3] -ne 0 -or $tile.GetPixel(128,128).A -lt 245) { throw 'Unexpected phone icon alpha' }
    [IO.File]::WriteAllBytes((Join-Path $PSScriptRoot '..\Plexify-PC\paired\assets\plexvideo.rgba'),$pixels)
} finally { $graphics.Dispose(); $icon.Dispose(); $tile.Dispose() }

