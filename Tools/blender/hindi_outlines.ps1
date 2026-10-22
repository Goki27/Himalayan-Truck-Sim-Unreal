# Shapes Devanagari (or any complex-script) words with Windows' own text engine (WPF, font "Nirmala UI" Bold, installed with Windows) and writes the outlines as JSON.
# Offline: no network, no installs, no font files. The sign kit builder (make_sign_kit.py build_words) turns the outlines into word meshes.
#   powershell -NoProfile -ExecutionPolicy Bypass -File hindi_outlines.ps1 <in.json> <out.json>
# in.json  : [{"key": "Almora_a1b2", "text": "<unicode>"}, ...]   (UTF-8)
# out.json : {"key": {"script": "hi", "width": px, "height": px, "baseline": px, "loops": [[[x, y], ...], ...]}}   px at em size 100, y pointing DOWN, origin = top-left of the line box
param([string]$InPath, [string]$OutPath, [string]$Family = "Nirmala UI", [double]$Tolerance = 0.12)
Add-Type -AssemblyName PresentationCore, WindowsBase
$items = [System.IO.File]::ReadAllText($InPath, [System.Text.Encoding]::UTF8) | ConvertFrom-Json
$tf = New-Object System.Windows.Media.Typeface((New-Object System.Windows.Media.FontFamily($Family)), [System.Windows.FontStyles]::Normal, [System.Windows.FontWeights]::Bold, [System.Windows.FontStretches]::Normal)
$culture = [System.Globalization.CultureInfo]::GetCultureInfo("hi-IN")
$inv = [System.Globalization.CultureInfo]::InvariantCulture
$sb = New-Object System.Text.StringBuilder
[void]$sb.Append("{")
$first = $true
foreach ($it in $items) {
  $ft = New-Object System.Windows.Media.FormattedText([string]$it.text, $culture, [System.Windows.FlowDirection]::LeftToRight, $tf, 100.0, [System.Windows.Media.Brushes]::Black, 1.0)
  $geo = $ft.BuildGeometry((New-Object System.Windows.Point(0, 0)))
  $flat = $geo.GetFlattenedPathGeometry($Tolerance, [System.Windows.Media.ToleranceType]::Absolute)
  if (-not $first) { [void]$sb.Append(",") }
  $first = $false
  [void]$sb.Append(('"{0}":{{"script":"hi","width":{1},"height":{2},"baseline":{3},"loops":[' -f $it.key, $ft.Width.ToString("0.###", $inv), $ft.Height.ToString("0.###", $inv), $ft.Baseline.ToString("0.###", $inv)))
  $ffirst = $true
  foreach ($fig in $flat.Figures) {
    if (-not $ffirst) { [void]$sb.Append(",") }
    $ffirst = $false
    [void]$sb.Append("[")
    [void]$sb.Append(('[{0},{1}]' -f $fig.StartPoint.X.ToString("0.##", $inv), $fig.StartPoint.Y.ToString("0.##", $inv)))
    foreach ($seg in $fig.Segments) {
      if ($seg -is [System.Windows.Media.PolyLineSegment]) {
        foreach ($p in $seg.Points) { [void]$sb.Append((',[{0},{1}]' -f $p.X.ToString("0.##", $inv), $p.Y.ToString("0.##", $inv))) }
      }
    }
    [void]$sb.Append("]")
  }
  [void]$sb.Append("]}")
}
[void]$sb.Append("}")
[System.IO.File]::WriteAllText($OutPath, $sb.ToString(), (New-Object System.Text.UTF8Encoding($false)))
Write-Output ("shaped {0} words" -f @($items).Count)
