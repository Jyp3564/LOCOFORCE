# Packages the game for Windows (Shipping) into Saved\Package\Windows, names the launcher LocoForce.exe, runs it for
# half a minute to see that it stays up, and zips it as Saved\Package\LOCOFORCE_GameOff2026_Win64.zip.
#   Tools\Package\package.ps1 [-NoRun]
# The game target builds with the editor open; the cook only reads the content.
param([switch]$NoRun)
$proj = Split-Path (Split-Path $PSScriptRoot)
$uat = "C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat"
$out = "$proj\Saved\Package"; $win = "$out\Windows"
New-Item -ItemType Directory -Force $out | Out-Null
if (Test-Path $win) { Remove-Item $win -Recurse -Force }
& $uat BuildCookRun "-project=$proj\FAproject.uproject" -noP4 -platform=Win64 -clientconfig=Shipping -build -cook -iterate -stage -pak -iostore -compressed -prereqs -nodebuginfo -archive "-archivedirectory=$out" -utf8output -unattended -nocompileeditor > "$out\uat.log"
"PACKAGE EXIT=$LASTEXITCODE"
if ($LASTEXITCODE -ne 0 -or -not (Test-Path "$win\FAproject.exe")) {
    Select-String -Path "$out\uat.log" -Pattern ' error |ERROR:|Live Coding' | Select-Object -First 12 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(240, $_.Line.Length)) }
    "no package: nothing zipped"
    return
}
# The launcher in the package's root only starts FAproject\Binaries\Win64\FAproject-Win64-Shipping.exe (the path is in
# its resources), so it can carry the game's name.
Rename-Item "$win\FAproject.exe" "LocoForce.exe"
if (-not $NoRun) {
    $t = Get-Date
    Start-Process "$win\LocoForce.exe" -ArgumentList '-windowed -ResX=1280 -ResY=720' | Out-Null
    Start-Sleep -Seconds 30
    $g = Get-Process | Where-Object { $_.Name -like 'FAproject-Win64*' }
    "after 30 s: " + $(if ($g) { "running, responding=$($g.Responding), window '$($g.MainWindowTitle)'" } else { "NOT RUNNING" })
    Get-Process | Where-Object { $_.Name -like 'FAproject*' -or $_.Name -eq 'LocoForce' } | Stop-Process -Force -ErrorAction SilentlyContinue
    "new crash folders: " + (Get-ChildItem "$env:LOCALAPPDATA\FAproject\Saved\Crashes" -Directory -ErrorAction SilentlyContinue | Where-Object LastWriteTime -gt $t | Measure-Object).Count
}
$zip = "$out\LOCOFORCE_GameOff2026_Win64.zip"
if (Test-Path $zip) { Remove-Item $zip -Force }
tar.exe -a -c -f $zip -C $win --exclude=*.pdb --exclude=Manifest_*.txt .
"zip: {0:N0} MB, {1}" -f ((Get-Item $zip).Length / 1MB), (Get-Item $zip).LastWriteTime
tar.exe -t -f $zip | Select-String -Pattern '^\./[^/]+$' | ForEach-Object { $_.Line }
