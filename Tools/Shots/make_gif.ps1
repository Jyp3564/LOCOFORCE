# A looping GIF from numbered frames (two-pass palette), for the store page's description.
#   Tools\Shots\make_gif.ps1 -In "Saved\ItchShots\gif_play\%03d.png" -Start 0 -Count 50 -Fps 12 -Crop "960:400:0:70" -Out launch
# -Crop is ffmpeg's w:h:x:y on the frames as shot; the result is -Width wide. Lands in Saved\ItchShots\gif\<Out>.gif.
param([string]$In, [int]$Start = 0, [int]$Count = 50, [double]$Fps = 12, [string]$Crop = "", [int]$Width = 640, [string]$Out = "clip", [int]$Colors = 128, [int]$Hold = 0)
$proj = Split-Path (Split-Path $PSScriptRoot)
$dir = "$proj\Saved\ItchShots\gif"; New-Item -ItemType Directory -Force $dir | Out-Null
$ff = (Get-ChildItem "$env:LOCALAPPDATA\Microsoft\WinGet\Packages" -Recurse -Filter ffmpeg.exe -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
$src = if ([IO.Path]::IsPathRooted($In)) { $In } else { "$proj\$In" }
$c = if ($Crop) { "crop=$Crop," } else { "" }
# (-Hold: the last frame held that many frames more, so the loop does not snap straight back)
$h = if ($Hold -gt 0) { "tpad=stop_mode=clone:stop_duration=$([Math]::Round($Hold / $Fps, 3))," } else { "" }
$vf = "${c}${h}scale=${Width}:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=${Colors}:stats_mode=diff[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle"
& $ff -y -loglevel error -framerate $Fps -start_number $Start -i $src -frames:v ($Count + $Hold) -filter_complex $vf -loop 0 "$dir\$Out.gif"
$g = Get-Item "$dir\$Out.gif"
"{0}.gif  {1:N2} MB  ({2} frames at {3} fps)" -f $Out, ($g.Length / 1MB), $Count, $Fps
