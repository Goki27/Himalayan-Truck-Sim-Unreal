# Converts every PNG in a folder to a JPEG (default 1920 px wide, quality 88) and removes the PNG, so proof frames stay
# small in git / LFS (a 2868 px editor capture is 5-8 MB as PNG, about 0.4 MB as JPEG).
# Usage: powershell -NoProfile -File Tools/png2jpg.ps1 -Dir <folder> [-MaxWidth 1920] [-Quality 88] [-KeepPng]
param(
    [Parameter(Mandatory = $true)][string]$Dir,
    [int]$MaxWidth = 1920,
    [int]$Quality = 88,
    [switch]$KeepPng
)
Add-Type -AssemblyName System.Drawing
$codec = [System.Drawing.Imaging.ImageCodecInfo]::GetImageEncoders() | Where-Object { $_.MimeType -eq 'image/jpeg' }
$ep = New-Object System.Drawing.Imaging.EncoderParameters(1)
$ep.Param[0] = New-Object System.Drawing.Imaging.EncoderParameter([System.Drawing.Imaging.Encoder]::Quality, [long]$Quality)
foreach ($f in Get-ChildItem -LiteralPath $Dir -Filter *.png) {
    $img = [System.Drawing.Image]::FromFile($f.FullName)
    try {
        $w = [Math]::Min($MaxWidth, $img.Width)
        $h = [int][Math]::Round($img.Height * $w / $img.Width)
        $bmp = New-Object System.Drawing.Bitmap($w, $h)
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
        $g.DrawImage($img, 0, 0, $w, $h)
        $g.Dispose()
        $out = [System.IO.Path]::ChangeExtension($f.FullName, '.jpg')
        $bmp.Save($out, $codec, $ep)
        $bmp.Dispose()
    }
    finally { $img.Dispose() }
    if (-not $KeepPng) { Remove-Item -LiteralPath $f.FullName }
    Write-Output ('{0} -> {1:N0} KB' -f ([System.IO.Path]::GetFileName($out)), ((Get-Item -LiteralPath $out).Length / 1KB))
}
