# Integration test (bridge kit): the private-copy UE import (ImportAssets log) against bridge_kit_manifest.json.
# Usage: powershell -File check_ue_import.ps1 <import.log> <roadside_kit_manifest.json>
# Checks per mesh: imported, size x/y/z within 1 cm, collision shapes = UCX boxes, Nanite on (off only for glass), vertex colour present (not all white).
param([string]$Log, [string]$Manifest)
$man = Get-Content $Manifest -Raw | ConvertFrom-Json
$lines = Select-String -Path $Log -Pattern 'import ok .*-> /Game/.*/(SM_HTS_Br_\w+) \(1 objects\).*?: (\d+) triangles.*?, ([\d.]+) x ([\d.]+) x ([\d.]+) m.*?(\d+) collision shapes, Nanite (\d)(?:.*?\((\d+) of the vertex instances are not white\))?'
$seen = @{}
foreach ($m in $lines) { $g = $m.Matches[0].Groups; $seen[$g[1].Value] = $g }
$fail = 0; $pass = 0
function Check($name, $ok, $detail) { if ($ok) { $script:pass++ } else { $script:fail++; Write-Output "FAIL  $name   $detail" } }
foreach ($p in $man.pieces.PSObject.Properties) {
    $n = $p.Name; $v = $p.Value
    if (-not $seen.ContainsKey($n)) { Check "imported $n" $false 'not in the import log'; continue }
    $g = $seen[$n]
    for ($k = 0; $k -lt 3; $k++) {
        $ue = [double]$g[3 + $k].Value; $bl = [double]$v.size[$k]
        Check "size $k $n" ([math]::Abs($ue - $bl) -le 0.011) "UE $ue Blender $bl"
    }
    Check "collision $n" ([int]$g[6].Value -eq [int]$v.collision_boxes) "UE $($g[6].Value) Blender $($v.collision_boxes)"
    $glass = $n.EndsWith('_Glass')
    Check "nanite $n" (([int]$g[7].Value -eq 1) -ne $glass) "Nanite $($g[7].Value)"
    $col = if ($g[8].Success) { [int]$g[8].Value } else { 0 }
    Check "vertex colour $n" ($glass -or $col -gt 0) "non-white instances $col"
}
Write-Output "RESULT $pass passed, $fail failed"
if ($fail -gt 0) { exit 1 } else { exit 0 }
