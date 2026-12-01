# The kick body-glow candidates on one sheet (shoot_body_glow.py + the in-flight shots): Saved/BodyGlow/Sheet.png
Add-Type -AssemblyName System.Drawing
$d = "C:\Users\user\Documents\Unreal Projects\FAproject\Saved\BodyGlow"
$items = @(@("+1 초록 (한 색)", "p1_green.png"), @("+2 초록·파랑: 안쪽 초록 / 바깥 파랑", "p2_split_inner_outer.png"), @("+2 초록·파랑: 발 초록 / 머리 파랑 (얼룩 생김)", "p2_split_feet_head.png"),
           @("+4 파랑·보라: 안쪽 / 바깥", "p4_split_inner_outer.png"), @("+10 하양·검정", "p10_white_dark.png"), @("+2 더 넓고 옅게 (34 cm)", "p2_wider_softer.png"),
           @("할머니 +2, 레일 위", "InFlight\Grandma_02.png"), @("무대 류 +4, 활공 중", "InFlight\RyuPerf_06.png"))
$w = 640; $h = 360; $lh = 32; $cols = 2; $rows = [math]::Ceiling($items.Count / $cols)
$bmp = New-Object System.Drawing.Bitmap ($w * $cols), (($h + $lh) * $rows)
$g = [System.Drawing.Graphics]::FromImage($bmp); $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic; $g.Clear([System.Drawing.Color]::FromArgb(24, 24, 28))
$f = New-Object System.Drawing.Font "Malgun Gothic", 13, ([System.Drawing.FontStyle]::Bold)
for ($i = 0; $i -lt $items.Count; $i++) { $x = ($i % $cols) * $w; $y = [math]::Floor($i / $cols) * ($h + $lh); $g.DrawString($items[$i][0], $f, [System.Drawing.Brushes]::White, $x + 6, $y + 5); $p = Join-Path $d $items[$i][1]; if (Test-Path $p) { $img = [System.Drawing.Image]::FromFile($p); $g.DrawImage($img, $x, $y + $lh, $w, $h); $img.Dispose() } }
$bmp.Save("$d\Sheet.png", [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()