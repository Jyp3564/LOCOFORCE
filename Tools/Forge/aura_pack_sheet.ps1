# Lays the Melee Weapon Aura pack shots (Saved/AuraPack/V<n>_<NN>.png, from shoot_aura_pack.py) out as one sheet per
# version: 12 cells, 6 x 2, each labelled with its system name. Writes Saved/AuraPack/Sheet_V<n>.png.
#   powershell -File Tools/Forge/aura_pack_sheet.ps1
Add-Type -AssemblyName System.Drawing
$dir = Join-Path $PSScriptRoot "..\..\Saved\AuraPack"
$cell = 300; $cols = 6; $rows = 2; $label = 34
foreach ($v in 1..5) {
    $bmp = New-Object System.Drawing.Bitmap ($cell * $cols), (($cell + $label) * $rows)
    $g = [System.Drawing.Graphics]::FromImage($bmp)
    $g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic
    $g.Clear([System.Drawing.Color]::FromArgb(24, 24, 28))
    $font = New-Object System.Drawing.Font "Segoe UI", 15, ([System.Drawing.FontStyle]::Bold)
    $white = [System.Drawing.Brushes]::White
    foreach ($i in 1..12) {
        $key = "V{0}_{1:D2}" -f $v, $i
        $x = (($i - 1) % $cols) * $cell; $y = [math]::Floor(($i - 1) / $cols) * ($cell + $label)
        $png = Join-Path $dir "$key.png"
        if (Test-Path $png) {
            $img = [System.Drawing.Image]::FromFile((Resolve-Path $png))
            $g.DrawImage($img, $x, $y + $label, $cell, $cell)
            $img.Dispose()
        }
        $g.DrawString($key, $font, $white, $x + 8, $y + 4)
    }
    $bmp.Save((Join-Path $dir ("Sheet_V{0}.png" -f $v)), [System.Drawing.Imaging.ImageFormat]::Png)
    $g.Dispose(); $bmp.Dispose()
}
