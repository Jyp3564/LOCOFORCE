# One sheet of the colour-split candidates (shoot_aura_colours.py): a row per even level - the pack as made, A
# (gradient), B (layers) - and +10: V5_01 as made, V3_10 as made, V5_01 in V3_10's overlay. Saved/AuraColours/Sheet.png.
Add-Type -AssemblyName System.Drawing
$root = Join-Path $PSScriptRoot "..\..\Saved"
$pack = Join-Path $root "AuraPack"; $col = Join-Path $root "AuraColours"
$rows = @(
    @("+2 초록·파랑", "$pack\V1_01.png", "$col\L02_V1_01_A.png", "$col\L02_V1_01_B.png"),
    @("+4 파랑·보라", "$pack\V2_01.png", "$col\L04_V2_01_A.png", "$col\L04_V2_01_B.png"),
    @("+6 보라·빨강", "$pack\V3_01.png", "$col\L06_V3_01_A.png", "$col\L06_V3_01_B.png"),
    @("+8 빨강·주황", "$pack\V4_01.png", "$col\L08_V4_01_A.png", "$col\L08_V4_01_B.png"),
    @("+10 하양·검정", "$pack\V5_01.png", "$pack\V3_10.png", "$col\L10_V5_01_V3_10.png"))
$heads = @(@("팩 기본", "A 그라데이션", "B 두 겹"), @("팩 기본", "A 그라데이션", "B 두 겹"), @("팩 기본", "A 그라데이션", "B 두 겹"), @("팩 기본", "A 그라데이션", "B 두 겹"), @("V5_01 기본", "V3_10 기본", "V5_01 + V3_10 색"))
$cell = 280; $lw = 150; $lh = 30
$bmp = New-Object System.Drawing.Bitmap ($lw + $cell * 3), (($cell + $lh) * $rows.Count)
$g = [System.Drawing.Graphics]::FromImage($bmp)
$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
$g.Clear([System.Drawing.Color]::FromArgb(24, 24, 28))
$big = New-Object System.Drawing.Font "Malgun Gothic", 14, ([System.Drawing.FontStyle]::Bold)
$small = New-Object System.Drawing.Font "Malgun Gothic", 12
$white = [System.Drawing.Brushes]::White
for ($r = 0; $r -lt $rows.Count; $r++) {
    $y = $r * ($cell + $lh)
    $g.DrawString($rows[$r][0], $big, $white, 8, $y + $lh + $cell / 2 - 12)
    for ($c = 0; $c -lt 3; $c++) {
        $x = $lw + $c * $cell
        $g.DrawString($heads[$r][$c], $small, $white, $x + 6, $y + 4)
        $p = $rows[$r][$c + 1]
        if (Test-Path $p) { $img = [System.Drawing.Image]::FromFile((Resolve-Path $p)); $g.DrawImage($img, $x, $y + $lh, $cell, $cell); $img.Dispose() }
    }
}
$bmp.Save((Join-Path $col "Sheet.png"), [System.Drawing.Imaging.ImageFormat]::Png)
$g.Dispose(); $bmp.Dispose()
