# One -game run of the editor build that takes screenshots, collected into Saved\ItchShots\<Name>\ (numbered in the
# order they were written) with a contact sheet Saved\ItchShots\sheet_<Name>.png.
#   Tools\Shots\shoot.ps1 -Name kick_side -Stage 1 -Flags "-EFPCharacter=Grandma -EFPWeapon=Kick -EFPAutoPlay ..." [-Seconds 90]
# -Offscreen renders without a window (the user's screen stays free); shots are 1920x1080 (-EFPShotRes).
param([string]$Name, [int]$Stage = 1, [string]$Flags = "", [string]$Map = "/Game/EFP/Maps/EFP_Main", [int]$Seconds = 120, [switch]$Windowed, [int]$Cols = 4)
$proj = Split-Path (Split-Path $PSScriptRoot)
$ue = "C:\Program Files\Epic Games\UE_5.8\Engine"
$sd = "$proj\Saved\Screenshots\WindowsEditor"; $out = "$proj\Saved\ItchShots\$Name"
New-Item -ItemType Directory -Force $out | Out-Null
Remove-Item "$out\*.png" -ErrorAction SilentlyContinue
$t = Get-Date
$win = if ($Windowed) { "-windowed" } else { "-RenderOffscreen" }
$url = if ($Map -eq "/Game/EFP/Maps/EFP_Main") { "$Map`?Stage=$Stage" } else { $Map }
$p = Start-Process "$ue\Binaries\Win64\UnrealEditor.exe" -ArgumentList "`"$proj\FAproject.uproject`" $url -game $win -ResX=1920 -ResY=1080 -ForceRes -nosound -EFPShotRes=1920x1080 $Flags -ExecCmds=`"t.IdleWhenNotForeground 0`" `"-abslog=$proj\Saved\Package\shoot_$Name.log`"" -PassThru
if (-not $p.WaitForExit($Seconds * 1000)) { "[$Name] timeout; killing"; Stop-Process -Id $p.Id -Force }
$f = Get-ChildItem $sd -File -Filter *.png | Where-Object LastWriteTime -gt $t | Sort-Object LastWriteTime
$i = 0; foreach ($x in $f) { Copy-Item $x.FullName ("$out\{0:D2}.png" -f $i); $i++ }
"[$Name] shots: $i"
if ($i -gt 0) {
    $rows = [Math]::Ceiling($i / $Cols)
    $ff = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter ffmpeg.exe -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
    & $ff -y -loglevel error -start_number 0 -i "$out\%02d.png" -frames:v 1 -vf "scale=480:270,tile=${Cols}x${rows}" "$proj\Saved\ItchShots\sheet_$Name.png"
}
