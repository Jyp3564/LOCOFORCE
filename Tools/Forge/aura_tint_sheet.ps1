# Sheet of the odd levels' colour-only candidates (shoot_aura_tint.py): Saved/AuraTint/Sheet.png
Add-Type -AssemblyName System.Drawing
$col = "C:\Users\user\Documents\Unreal Projects\FAproject\Saved\AuraTint"
$rows = @(@("+1 초록", "L01"), @("+3 파랑", "L03"), @("+5 보라", "L05"), @("+7 빨강", "L07"), @("+9 주황", "L09"))
$heads = @("a 오버레이 머티리얼만", "b 이펙트의 무기·오버레이만", "a, 우리 카타나")
$cell = 280; $lw = 120; $lh = 30
$bmp = New-Object System.Drawing.Bitmap ($lw + $cell * 3), (($cell + $lh) * $rows.Count)
$g = [System.Drawing.Graphics]::FromImage($bmp); $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$g.Clear([System.Drawing.Color]::FromArgb(24, 24, 28))
$big = New-Object System.Drawing.Font "Malgun Gothic", 14, ([System.Drawing.FontStyle]::Bold); $small = New-Object System.Drawing.Font "Malgun Gothic", 12; $w = [System.Drawing.Brushes]::White
for ($r = 0; $r -lt $rows.Count; $r++) { $y = $r * ($cell + $lh); $g.DrawString($rows[$r][0], $big, $w, 8, $y + $lh + $cell / 2 - 12)
  foreach ($c in 0, 1, 2) { $x = $lw + $c * $cell; $g.DrawString($heads[$c], $small, $w, $x + 6, $y + 4); $p = Join-Path $col (@("", "", "katana_")[$c] + $rows[$r][1] + "_" + @("a", "b", "a")[$c] + ".png")
    if (Test-Path $p) { $img = [System.Drawing.Image]::FromFile($p); $g.DrawImage($img, $x, $y + $lh, $cell, $cell); $img.Dispose() } } }
$bmp.Save((Join-Path $col "Sheet.png"), [System.Drawing.Imaging.ImageFormat]::Png); $g.Dispose(); $bmp.Dispose()