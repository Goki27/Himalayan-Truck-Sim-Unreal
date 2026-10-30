# Starts an Unreal process at BelowNormal priority, waits, returns its exit code. Usage: launch.ps1 <exe> <stdout file> <timeout s> <args...>
param([string]$Exe, [string]$Out, [int]$Timeout, [Parameter(ValueFromRemainingArguments = $true)][string[]]$Rest)
$p = Start-Process -FilePath $Exe -ArgumentList ($Rest -join ' ') -RedirectStandardOutput $Out -RedirectStandardError ($Out + '.err') -PassThru -NoNewWindow
try { $p.PriorityClass = 'BelowNormal' } catch {}
if (-not $p.WaitForExit($Timeout * 1000)) { Stop-Process -Id $p.Id -Force; Write-Output "TIMEOUT after $Timeout s"; exit 124 }
exit $p.ExitCode
