# Puts Signal 21 into LMB (larp-more-better), or takes it out again.
#   install.ps1              install or update
#   install.ps1 -Uninstall   take it out (Signal21.ini, with your career, is kept)
param([string]$Mods = "$env:LOCALAPPDATA\larp-more-better\bin\mods", [switch]$Uninstall)
$ErrorActionPreference = 'Stop'
if (-not (Test-Path -LiteralPath $Mods)) { throw "No mods folder at $Mods" }
if (Get-Process larp -ErrorAction SilentlyContinue) { throw 'Close the game first.' }
# It was called Leonida Patrol up to 0.4: that one goes, its career and settings move over. Both at once would clash.
$old = Join-Path $Mods 'LeonidaPatrol.ini'; $ini = Join-Path $Mods 'Signal21.ini'
if ((Test-Path -LiteralPath $old) -and -not (Test-Path -LiteralPath $ini)) { Move-Item -LiteralPath $old -Destination $ini }
foreach ($f in 'Signal21.asi', 'Signal21', 'LeonidaPatrol.asi', 'LeonidaPatrol') {
    $p = Join-Path $Mods $f
    if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Recurse -Force }
}
if ($Uninstall) { Write-Host 'Signal 21 is out of LMB.'; return }
Copy-Item -LiteralPath "$PSScriptRoot\dist\Signal21.asi" -Destination $Mods
Copy-Item -LiteralPath "$PSScriptRoot\dist\Signal21" -Destination $Mods -Recurse
Write-Host 'Signal 21 is in LMB. In the game press F6.'
