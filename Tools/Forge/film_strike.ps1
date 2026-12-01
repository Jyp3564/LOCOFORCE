# Films the forge NPC's two hammer strikes (a shot every 0.04 s) and tiles them into Saved\ForgeStrike\sheet_<name>.png.
# The editor target must be built and the editor closed is NOT needed (-game). Extra numbers go through -Tune, e.g.
#   Tools\Forge\film_strike.ps1 -Name try2 -Tune "ForgeStrikeCockUp=30;ForgeStrikeLean=16" [-Kick] [-Build]
param([string]$Name = "a", [string]$Tune = "", [switch]$Kick, [switch]$Build, [int]$From = 0, [int]$Cols = 6, [int]$Rows = 6, [string]$Crop = "760:640:260:40", [string]$Scale = "342:288")
$proj = Split-Path (Split-Path $PSScriptRoot)
$ue = "C:\Program Files\Epic Games\UE_5.8\Engine"
if ($Build) {
    & "$ue\Build\BatchFiles\Build.bat" FAprojectEditor Win64 Development "-Project=$proj\FAproject.uproject" -WaitMutex > "$proj\Saved\Package\build_editor.log"
    "EDITOR BUILD EXIT=$LASTEXITCODE"
    if ($LASTEXITCODE -ne 0) { Select-String -Path "$proj\Saved\Package\build_editor.log" -Pattern '\): error |fatal error|Live Coding' | ForEach-Object { $_.Line } | Select-Object -Unique -First 15; return }
}
$log = "$proj\Saved\Package\forge_film.log"; $sd = "$proj\Saved\Screenshots\WindowsEditor"; $out = "$proj\Saved\ForgeStrike"
New-Item -ItemType Directory -Force $out | Out-Null
$t = Get-Date
$tune = if ($Tune) { "-EFPTune=$Tune" } else { "" }
$weapon = if ($Kick) { "" } else { "-EFPStrikeKatana" }
$p = Start-Process "$ue\Binaries\Win64\UnrealEditor.exe" -ArgumentList "`"$proj\FAproject.uproject`" /Game/EFP/Maps/EFP_Main?Stage=1 -game -windowed -ResX=1280 -ResY=720 -nosound -EFPCharacter=Grandma -EFPCoins=500 -EFPAutoPlay -EFPAutoRun -EFPAutoShots -EFPAutoRunStages=1 -EFPForgeAt=1 -EFPStrikeFilm=0.04 $weapon $tune -ExecCmds=`"t.IdleWhenNotForeground 0`" `"-abslog=$log`"" -PassThru
if (-not $p.WaitForExit(150000)) { "timeout; killing"; Stop-Process -Id $p.Id -Force }
Select-String -Path $log -Pattern 'EFP forge clank' | Select-Object -First 2 | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[ \d]*\]', '' }
Remove-Item "$out\f_*.png" -ErrorAction SilentlyContinue
$f = Get-ChildItem $sd -File -Filter 'EFPRun_*strike_f*.png' | Where-Object LastWriteTime -gt $t | Sort-Object { [int]($_.Name -replace '.*strike_f(\d+)\.png', '$1') }
$i = 0; foreach ($x in $f) { Copy-Item $x.FullName ("$out\f_{0:D2}.png" -f $i); $i++ }
"frames: $i"
$ff = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter ffmpeg.exe -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
& $ff -y -loglevel error -start_number $From -i "$out\f_%02d.png" -frames:v 1 -vf "crop=$Crop,scale=$Scale,tile=${Cols}x${Rows}" "$out\sheet_$Name.png"
"sheet: $out\sheet_$Name.png (exit $LASTEXITCODE)"
