# Renders the sign textures of the fuel station kit (Hindi + English) with the system's own text shaping (GDI+ / Nirmala UI shapes the Devanagari conjuncts: Blender's text cannot).
#   powershell -ExecutionPolicy Bypass -File Tools/fuel/fuel_signs.ps1 -OutDir D:/HimalayanTruckSim_UE/assets/fuel_station/textures
# Writes T_FuelKit_Signs_BC.png (2048 x 1024: 4 x 4 cells of 512 x 256, cell index = row * 4 + column, in the order of $Cells), T_FuelKit_Fascia_BC.png (2048 x 136, the canopy fascia strip)
# and T_FuelKit_Display_BC.png (256 x 64, the blank dark display of a dispenser / price board: the UI writes the numbers). The brand is FICTIONAL ("Kumaon Fuel Point"): deep teal, off-white,
# charcoal, a thin violet line; no real oil company name, logo or colour scheme. The file is plain ASCII: Hindi is written as Unicode code points.
param([string]$OutDir = 'D:/HimalayanTruckSim_UE/assets/fuel_station/textures')
Add-Type -AssemblyName System.Drawing
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

function U([int[]]$cp) { -join ($cp | ForEach-Object { [char]$_ }) }
$hi = @{
  petrolpump = U 0x092A,0x0947,0x091F,0x094D,0x0930,0x094B,0x0932,0x0020,0x092A,0x0902,0x092A
  petrol     = U 0x092A,0x0947,0x091F,0x094D,0x0930,0x094B,0x0932
  diesel     = U 0x0921,0x0940,0x095B,0x0932
  air        = U 0x0939,0x0935,0x093E
  water      = U 0x092A,0x093E,0x0928,0x0940
  toilet     = U 0x0936,0x094C,0x091A,0x093E,0x0932,0x092F
  men        = U 0x092A,0x0941,0x0930,0x0941,0x0937
  women      = U 0x092E,0x0939,0x093F,0x0932,0x093E
  open24     = U 0x0968,0x096A,0x0020,0x0918,0x0902,0x091F,0x0947,0x0020,0x0916,0x0941,0x0932,0x093E
  nosmoking  = U 0x0927,0x0942,0x092E,0x094D,0x0930,0x092A,0x093E,0x0928,0x0020,0x0928,0x093F,0x0937,0x0947,0x0927
  shop       = U 0x0926,0x0941,0x0915,0x093E,0x0928
  fire       = U 0x0906,0x0917
  truckpark  = U 0x091F,0x094D,0x0930,0x0915,0x0020,0x092A,0x093E,0x0930,0x094D,0x0915,0x093F,0x0902,0x0917
  entry      = U 0x092A,0x094D,0x0930,0x0935,0x0947,0x0936
  exit       = U 0x0928,0x093F,0x0915,0x093E,0x0938
  drinking   = U 0x092A,0x0940,0x0928,0x0947,0x0020,0x0915,0x093E,0x0020,0x092A,0x093E,0x0928,0x0940
  brand      = U 0x0915,0x0941,0x092E,0x093E,0x090A,0x0901,0x0020,0x092B,0x094D,0x092F,0x0942,0x0932,0x0020,0x092A,0x0949,0x0907,0x0902,0x091F
}
$rupee = [string][char]0x20B9

$teal = [System.Drawing.Color]::FromArgb(255, 0, 112, 122); $white = [System.Drawing.Color]::FromArgb(255, 244, 242, 234); $char = [System.Drawing.Color]::FromArgb(255, 40, 42, 46)
$violet = [System.Drawing.Color]::FromArgb(255, 112, 70, 170); $yellow = [System.Drawing.Color]::FromArgb(255, 240, 190, 20); $red = [System.Drawing.Color]::FromArgb(255, 190, 30, 30)
$green = [System.Drawing.Color]::FromArgb(255, 20, 120, 60); $blue = [System.Drawing.Color]::FromArgb(255, 20, 70, 160)

function New-Canvas([int]$w, [int]$h) {
  $bmp = New-Object System.Drawing.Bitmap $w, $h, ([System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
  $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.SmoothingMode = 'AntiAlias'; $g.TextRenderingHint = 'AntiAliasGridFit'; $g.InterpolationMode = 'HighQualityBicubic'
  return @($bmp, $g)
}
function Draw-Text($g, [string]$text, [float]$size, $color, [float]$x, [float]$y, [float]$w, [float]$h, [string]$align = 'Center', [string]$style = 'Bold') {
  $font = New-Object System.Drawing.Font('Nirmala UI', $size, [System.Drawing.FontStyle]::$style, [System.Drawing.GraphicsUnit]::Pixel)
  $fmt = New-Object System.Drawing.StringFormat; $fmt.Alignment = $align; $fmt.LineAlignment = 'Center'; $fmt.FormatFlags = 'NoWrap'
  $g.DrawString($text, $font, (New-Object System.Drawing.SolidBrush $color), (New-Object System.Drawing.RectangleF $x, $y, $w, $h), $fmt)
  $font.Dispose()
}
function Fill($g, $color, [float]$x, [float]$y, [float]$w, [float]$h) { $g.FillRectangle((New-Object System.Drawing.SolidBrush $color), $x, $y, $w, $h) }

# ------------------------------------------------------------------ signs atlas: 4 x 4 cells of 512 x 256
$bmp, $g = New-Canvas 2048 1024
# cell: name, background, text colour, English line, Hindi line, an extra bar colour
$Cells = @(
  @('Brand', $teal, $white, 'Kumaon Fuel Point', $hi.brand, $violet),
  @('PriceRowPetrol', $char, $white, 'PETROL', $hi.petrol, $teal),
  @('PriceRowDiesel', $char, $white, 'DIESEL', $hi.diesel, $teal),
  @('Open24', $white, $char, 'OPEN 24 HRS', $hi.open24, $teal),
  @('Air', $blue, $white, 'AIR', $hi.air, $white),
  @('Water', $blue, $white, 'WATER', $hi.water, $white),
  @('Toilet', $green, $white, 'TOILET', $hi.toilet, $white),
  @('Men', $green, $white, 'MEN', $hi.men, $white),
  @('Women', $green, $white, 'WOMEN', $hi.women, $white),
  @('NoSmoking', $white, $red, 'NO SMOKING', $hi.nosmoking, $red),
  @('Shop', $teal, $white, 'SHOP', $hi.shop, $violet),
  @('Fire', $red, $white, 'FIRE', $hi.fire, $white),
  @('TruckParking', $blue, $white, 'TRUCK PARKING', $hi.truckpark, $white),
  @('Entry', $green, $white, 'ENTRY', $hi.entry, $white),
  @('Exit', $red, $white, 'EXIT', $hi.exit, $white),
  @('Drinking', $blue, $white, 'DRINKING WATER', $hi.drinking, $white)
)
for ($i = 0; $i -lt 16; $i++) {
  $c = $Cells[$i]; $cx = ($i % 4) * 512; $cy = [math]::Floor($i / 4) * 256
  Fill $g $c[1] $cx $cy 512 256
  Fill $g $c[5] $cx ($cy + 236) 512 20                                         # bar along the bottom edge
  Fill $g $c[5] $cx $cy 512 8
  $isPrice = ($i -eq 1 -or $i -eq 2)
  if ($isPrice) {
    Draw-Text $g $c[3] 52 $c[2] ($cx + 14) ($cy + 20) 300 90 'Near'
    Draw-Text $g $c[4] 46 $c[2] ($cx + 14) ($cy + 110) 300 90 'Near'
    Draw-Text $g $rupee 80 $yellow ($cx + 262) ($cy + 70) 60 120 'Near'
    Fill $g ([System.Drawing.Color]::FromArgb(255, 8, 12, 10)) ($cx + 330) ($cy + 40) 170 170                                  # the blank number slot (the UI writes the price)
  } else {
    $big = [math]::Min(78, 480 / ([math]::Max($c[3].Length, 1) * 0.66))
    Draw-Text $g $c[3] $big $c[2] $cx ($cy + 14) 512 120
    Draw-Text $g $c[4] ([math]::Min(62, $big * 0.8)) $c[2] $cx ($cy + 118) 512 112
  }
}
$bmp.Save((Join-Path $OutDir 'T_FuelKit_Signs_BC.png'), [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()

# ------------------------------------------------------------------ fascia strip 2048 x 136 (the canopy edge: the strip repeats over 12 m)
$bmp, $g = New-Canvas 2048 136
Fill $g $teal 0 0 2048 136
Fill $g $white 0 0 2048 10; Fill $g $violet 0 10 2048 6; Fill $g $white 0 120 2048 16
Draw-Text $g 'PETROL PUMP' 78 $white 40 20 900 100 'Center'
Draw-Text $g $hi.petrolpump 72 $white 1000 20 700 100 'Center'

Fill $g $yellow 1760 38 220 60
Draw-Text $g '24 x 7' 54 $char 1760 38 220 60 'Center'
$bmp.Save((Join-Path $OutDir 'T_FuelKit_Fascia_BC.png'), [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()

# ------------------------------------------------------------------ blank display 256 x 64
$bmp, $g = New-Canvas 256 64
Fill $g ([System.Drawing.Color]::FromArgb(255, 6, 10, 8)) 0 0 256 64
$pen = New-Object System.Drawing.Pen ([System.Drawing.Color]::FromArgb(255, 30, 40, 34)), 2
$g.DrawRectangle($pen, 2, 2, 251, 59)
$bmp.Save((Join-Path $OutDir 'T_FuelKit_Display_BC.png'), [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()
Write-Output "signs written to $OutDir"
