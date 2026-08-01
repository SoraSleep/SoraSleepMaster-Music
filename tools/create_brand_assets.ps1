param(
    [string]$Root = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
)

$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing

$brandDir = Join-Path $Root 'Assets\Brand'
New-Item -ItemType Directory -Force -Path $brandDir | Out-Null

function New-Brush([string]$hex) {
    return New-Object System.Drawing.SolidBrush ([System.Drawing.ColorTranslator]::FromHtml($hex))
}

function New-Pen([string]$hex, [float]$width) {
    $pen = New-Object System.Drawing.Pen ([System.Drawing.ColorTranslator]::FromHtml($hex)), $width
    $pen.StartCap = [System.Drawing.Drawing2D.LineCap]::Round
    $pen.EndCap = [System.Drawing.Drawing2D.LineCap]::Round
    $pen.LineJoin = [System.Drawing.Drawing2D.LineJoin]::Round
    return $pen
}

function Add-RoundedRect([System.Drawing.Drawing2D.GraphicsPath]$path, [float]$x, [float]$y, [float]$w, [float]$h, [float]$r) {
    $d = $r * 2
    $path.AddArc($x, $y, $d, $d, 180, 90)
    $path.AddArc($x + $w - $d, $y, $d, $d, 270, 90)
    $path.AddArc($x + $w - $d, $y + $h - $d, $d, $d, 0, 90)
    $path.AddArc($x, $y + $h - $d, $d, $d, 90, 90)
    $path.CloseFigure()
}

function New-IconPng([int]$size, [string]$path) {
    $bmp = New-Object System.Drawing.Bitmap $size, $size, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.PixelOffsetMode = [System.Drawing.Drawing2D.PixelOffsetMode]::HighQuality
    $g.Clear([System.Drawing.Color]::Transparent)

    $scale = $size / 1024.0
    $outer = 64 * $scale
    $diam = 896 * $scale
    $radius = 220 * $scale
    $pathRound = New-Object System.Drawing.Drawing2D.GraphicsPath
    Add-RoundedRect $pathRound $outer $outer $diam $diam $radius

    $bg = New-Object System.Drawing.Drawing2D.LinearGradientBrush `
        ([System.Drawing.RectangleF]::new($outer, $outer, $diam, $diam)), `
        ([System.Drawing.ColorTranslator]::FromHtml('#0d3155')), `
        ([System.Drawing.ColorTranslator]::FromHtml('#050811')), `
        ([System.Drawing.Drawing2D.LinearGradientMode]::ForwardDiagonal)
    $g.FillPath($bg, $pathRound)
    $g.DrawPath((New-Pen '#3ff4ff' ([Math]::Max(2, 34 * $scale))), $pathRound)

    $circlePen = New-Pen '#3ff4ff' ([Math]::Max(2, 30 * $scale))
    $g.DrawEllipse($circlePen, 230 * $scale, 224 * $scale, 564 * $scale, 564 * $scale)

    $wavePen = New-Pen '#73ffd4' ([Math]::Max(2, 44 * $scale))
    $wave = New-Object System.Drawing.Drawing2D.GraphicsPath
    $wave.StartFigure()
    $wave.AddBezier(226 * $scale, 594 * $scale, 286 * $scale, 470 * $scale, 334 * $scale, 470 * $scale, 394 * $scale, 594 * $scale)
    $wave.AddBezier(394 * $scale, 594 * $scale, 454 * $scale, 718 * $scale, 514 * $scale, 718 * $scale, 574 * $scale, 594 * $scale)
    $wave.AddBezier(574 * $scale, 594 * $scale, 634 * $scale, 470 * $scale, 692 * $scale, 470 * $scale, 798 * $scale, 594 * $scale)
    $g.DrawPath($wavePen, $wave)

    $fontFamily = 'Segoe UI'
    $ssFont = New-Object System.Drawing.Font $fontFamily, ([Math]::Max(9, 250 * $scale)), ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
    $format = New-Object System.Drawing.StringFormat
    $format.Alignment = [System.Drawing.StringAlignment]::Center
    $format.LineAlignment = [System.Drawing.StringAlignment]::Center
    $g.DrawString('SS', $ssFont, (New-Brush '#ffffff'), ([System.Drawing.RectangleF]::new(0, 256 * $scale, $size, 250 * $scale)), $format)

    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose()
    $bmp.Dispose()
}

function New-LogoPng([string]$path) {
    $w = 1400
    $h = 420
    $bmp = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.SmoothingMode = [System.Drawing.Drawing2D.SmoothingMode]::AntiAlias
    $g.Clear([System.Drawing.ColorTranslator]::FromHtml('#050811'))
    $bg = New-Object System.Drawing.Drawing2D.LinearGradientBrush `
        ([System.Drawing.Rectangle]::new(0, 0, $w, $h)), `
        ([System.Drawing.ColorTranslator]::FromHtml('#071b31')), `
        ([System.Drawing.ColorTranslator]::FromHtml('#050811')), `
        ([System.Drawing.Drawing2D.LinearGradientMode]::ForwardDiagonal)
    $g.FillRectangle($bg, 0, 0, $w, $h)

    New-IconPng 320 (Join-Path $brandDir '_tmp_icon_320.png')
    $icon = [System.Drawing.Image]::FromFile((Join-Path $brandDir '_tmp_icon_320.png'))
    $g.DrawImage($icon, 74, 50, 320, 320)
    $icon.Dispose()
    Remove-Item (Join-Path $brandDir '_tmp_icon_320.png') -Force

    $titleFont = New-Object System.Drawing.Font 'Segoe UI', 78, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
    $masterFont = New-Object System.Drawing.Font 'Segoe UI', 72, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
    $tagFont = New-Object System.Drawing.Font 'Segoe UI', 30, ([System.Drawing.FontStyle]::Bold), ([System.Drawing.GraphicsUnit]::Pixel)
    $g.DrawString('SoraSleep', $titleFont, (New-Brush '#ffffff'), 452, 100)
    $g.DrawString('Master', $masterFont, (New-Brush '#3ff4ff'), 452, 180)
    $g.DrawLine((New-Pen '#3ff4ff' 8), 456, 308, 1172, 308)
    $g.DrawString('Hi-Res Mastering  -  Reference QA  -  Batch Ready', $tagFont, (New-Brush '#b7d7ff'), 452, 332)
    $bmp.Save($path, [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose()
    $bmp.Dispose()
}

function New-IcoFromPngs([string[]]$pngPaths, [string]$icoPath) {
    $entries = @()
    foreach ($pngPath in $pngPaths) {
        $bytes = [System.IO.File]::ReadAllBytes($pngPath)
        $img = [System.Drawing.Image]::FromFile($pngPath)
        $entries += [pscustomobject]@{
            Width = if ($img.Width -ge 256) { 0 } else { [byte]$img.Width }
            Height = if ($img.Height -ge 256) { 0 } else { [byte]$img.Height }
            Bytes = $bytes
        }
        $img.Dispose()
    }

    $fs = [System.IO.File]::Create($icoPath)
    $bw = New-Object System.IO.BinaryWriter $fs
    $bw.Write([uint16]0)
    $bw.Write([uint16]1)
    $bw.Write([uint16]$entries.Count)
    $offset = 6 + (16 * $entries.Count)
    foreach ($entry in $entries) {
        $bw.Write([byte]$entry.Width)
        $bw.Write([byte]$entry.Height)
        $bw.Write([byte]0)
        $bw.Write([byte]0)
        $bw.Write([uint16]1)
        $bw.Write([uint16]32)
        $bw.Write([uint32]$entry.Bytes.Length)
        $bw.Write([uint32]$offset)
        $offset += $entry.Bytes.Length
    }
    foreach ($entry in $entries) {
        $bw.Write($entry.Bytes)
    }
    $bw.Dispose()
    $fs.Dispose()
}

$sizes = @(16, 32, 48, 64, 128, 256)
$pngs = @()
foreach ($size in $sizes) {
    $out = Join-Path $brandDir "sorasleep-master-icon-$size.png"
    New-IconPng $size $out
    $pngs += $out
}

New-LogoPng (Join-Path $brandDir 'sorasleep-master-logo-1400x420.png')
Copy-Item (Join-Path $brandDir 'sorasleep-master-icon-32.png') (Join-Path $brandDir 'favicon-32.png') -Force
Copy-Item (Join-Path $brandDir 'sorasleep-master-icon-256.png') (Join-Path $brandDir 'favicon-256.png') -Force
New-IcoFromPngs $pngs (Join-Path $brandDir 'sorasleep-master.ico')
New-IcoFromPngs @((Join-Path $brandDir 'sorasleep-master-icon-16.png'), (Join-Path $brandDir 'sorasleep-master-icon-32.png'), (Join-Path $brandDir 'sorasleep-master-icon-48.png')) (Join-Path $brandDir 'favicon.ico')

Write-Output "Generated brand assets in $brandDir"
