# The cover picture: stages -EFPPoster (AEFPPosterScene) and shoots it at 2520x2000 (itch.io's 630x500 cover x4).
#   Tools\Shots\poster.ps1 -Name v1 -Cam "0,60,-10,-90,10,0,45" -Fig "RyuPerf:AS_Trooper_AirStrikeLoop:0.1:4,0.5,-0.3:0,180,0:Katana;Grandma:AS_Trooper_KickHold:0:6,-2,-0.5:0,160,0:Kick"
# Cam = fwd,right,up (m from the train's second car, the train's own frame), yaw,pitch,roll (deg from the train's forward), fov.
# Fig = Character:Clip:Time:fwd,right,up (m, the camera's frame):pitch,yaw,roll (yaw 180 faces the camera):Weapon[:Scale]
param([string]$Name = "v1", [string]$Cam, [string]$Fig, [int]$Stage = 1, [string]$At = "3", [string]$Extra = "", [switch]$Build)
$proj = Split-Path (Split-Path $PSScriptRoot)
$ue = "C:\Program Files\Epic Games\UE_5.8\Engine"
if ($Build) {
    & "$ue\Build\BatchFiles\Build.bat" FAprojectEditor Win64 Development "-Project=$proj\FAproject.uproject" -WaitMutex "-Log=$proj\Saved\Package\ubt_editor.log" > "$proj\Saved\Package\build_editor.log"
    "EDITOR BUILD EXIT=$LASTEXITCODE"
    if ($LASTEXITCODE -ne 0) { Select-String -Path "$proj\Saved\Package\build_editor.log" -Pattern '\): error |fatal error|Live Coding|Exception' | ForEach-Object { $_.Line } | Select-Object -Unique -First 15; return }
}
$sd = "$proj\Saved\Screenshots\WindowsEditor"; $out = "$proj\Saved\ItchShots\poster"
New-Item -ItemType Directory -Force $out | Out-Null
$t = Get-Date
$p = Start-Process "$ue\Binaries\Win64\UnrealEditor.exe" -ArgumentList "`"$proj\FAproject.uproject`" /Game/EFP/Maps/EFP_Main?Stage=$Stage -game -RenderOffscreen -ResX=1260 -ResY=1000 -ForceRes -nosound -EFPCharacter=Grandma -EFPNoTitle -EFPNoSelect -EFPPoster `"-EFPPosterCam=$Cam`" `"-EFPPosterFig=$Fig`" -EFPShotRes=2520x2000 -EFPShots=$At -EFPShotsQuit $Extra -ExecCmds=`"t.IdleWhenNotForeground 0`" `"-abslog=$proj\Saved\Package\poster.log`"" -PassThru
if (-not $p.WaitForExit(120000)) { "timeout; killing"; Stop-Process -Id $p.Id -Force }
Select-String -Path "$proj\Saved\Package\poster.log" -Pattern 'EFP poster' | ForEach-Object { $_.Line -replace '^\[[^\]]*\]\[[ \d]*\]', '' }
$f = Get-ChildItem $sd -File -Filter *.png | Where-Object LastWriteTime -gt $t | Sort-Object LastWriteTime
$i = 0; foreach ($x in $f) { $dst = if ($i -eq 0) { "$out\$Name.png" } else { "$out\${Name}_$i.png" }; Copy-Item $x.FullName $dst -Force; $i++ }
"poster shots: $i -> $out\$Name.png"
$ff = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter ffmpeg.exe -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
if ($i -gt 0) { & $ff -y -loglevel error -i "$out\$Name.png" -vf "scale=1260:1000" "$out\${Name}_view.png" }
