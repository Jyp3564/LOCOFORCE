# The itch.io page's pictures: the game as the player sees it (HUD on) and the same moments from other cameras
# (-EFPPhoto fixed cameras, HUD off). Each run lands in Saved\ItchShots\<name>\ with a sheet beside it.
#   Tools\Shots\shoot_itch.ps1 [-Only kick_cam,stage3_cam]
param([string[]]$Only = @())
$shoot = Join-Path $PSScriptRoot "shoot.ps1"
$auto = "-EFPAutoPlay -EFPAutoGauge=0.9 -EFPAutoAim -EFPAutoAttackAt=110"
# The kick on 1-1 by auto play (game time): off the rail 11.2 s, the attack from ~16 s, the hit 18.1 s, clear 23.4 s.
# A photo camera holds 2 s: camera k from 2k s.
$cams = "0:60:25:50;40:35:10:45;-60:30:6:45;150:40:12:45;0:45:18:50;-30:80:30:40;20:50:14:50;-25:40:8:50;70:26:5:50;70:26:5:50;-110:24:4:55;30:30:9:45"
$runs = @(
    @{ n = "title"; s = 1; sec = 70; f = "-EFPTitleShots=2,4.5,7,9.5,12 -EFPTitleShotsQuit" },
    @{ n = "select"; s = 1; sec = 70; f = "-EFPSelect -EFPSelectStep=3 -EFPShots=2.5,5.5,8.5 -EFPShotsQuit" },
    @{ n = "kick_impact"; s = 1; sec = 100; f = "-EFPCharacter=Grandma -EFPWeapon=Kick -EFPLevels=6,0 $auto -EFPKickFrames=24 -EFPKickShotsQuit=1" },
    @{ n = "katana_cut"; s = 2; sec = 100; f = "-EFPCharacter=RyuPerf -EFPWeapon=Katana -EFPLevels=0,8 $auto -EFPAutoCut=0.1 -EFPCutFrames=16 -EFPCutShotsQuit=1" },
    @{ n = "katana_glide"; s = 2; sec = 90; f = "-EFPCharacter=RyuPerf -EFPWeapon=Katana -EFPLevels=0,8 $auto -EFPAutoCut=0.1 -EFPShots=3,7,12,13,14,15,16,17,18,19,20,22 -EFPShotsQuit" },
    @{ n = "boss_scout"; s = 5; sec = 70; f = "-EFPCharacter=RyuPerf -EFPWeapon=Katana -EFPAutoPlay -EFPAutoGauge=0.9 -EFPShots=1,3,5,7,9,11 -EFPShotsQuit" },
    @{ n = "forge"; s = 1; sec = 90; f = "-EFPCharacter=RyuPerf -EFPCoins=500 -EFPLevels=0,6 -EFPAutoPlay -EFPAutoRun -EFPAutoShots -EFPAutoRunStages=1 -EFPForgeAt=1 -EFPStrikeFilm=0.1 -EFPStrikeKatana" },
    @{ n = "kick_cam"; s = 1; sec = 100; f = "-EFPCharacter=Grandma -EFPWeapon=Kick -EFPLevels=6,0 $auto -EFPPhoto=$cams -EFPShots=1,3,5,7,9,11,13,15,16.5,17,17.4,17.8,18.1,18.3,18.6,19,19.5,20.5,21.5,23 -EFPShotsQuit" },
    @{ n = "katana_cam"; s = 2; sec = 100; f = "-EFPCharacter=RyuPerf -EFPWeapon=Katana -EFPLevels=0,8 $auto -EFPAutoCut=0.1 -EFPPhoto=$cams -EFPShots=1,3,5,7,13,15,16.5,17,17.5,18,18.5,19,19.5,20,21,22,23 -EFPShotsQuit" },
    @{ n = "stage3_cam"; s = 3; sec = 60; f = "-EFPCharacter=Grandma -EFPPhoto=35:42:10:45;-50:34:5:50;140:46:16:45;0:60:28:40 -EFPShots=1,3,5,7 -EFPShotsQuit" },
    @{ n = "stage4_cam"; s = 4; sec = 60; f = "-EFPCharacter=Grandma -EFPPhoto=35:44:10:45;-50:36:5:50;140:48:16:45;0:62:28:40 -EFPShots=1,3,5,7 -EFPShotsQuit" },
    @{ n = "boss_cam"; s = 5; sec = 60; f = "-EFPCharacter=Grandma -EFPPhoto=20:34:8:45;-40:26:4:55;90:40:12:45;0:55:22:40 -EFPShots=1,3,5,7 -EFPShotsQuit" },
    @{ n = "train_cam"; s = 1; sec = 60; f = "-EFPCharacter=RyuPerf -EFPWeapon=Katana -EFPLevels=0,8 -EFPPhotoRail -EFPPhoto=40:14:3:50;150:16:4:50;-60:22:6:45;0:34:10:40;90:60:14:35 -EFPShots=1,3,5,7,9 -EFPShotsQuit" }
)
foreach ($r in $runs) {
    if ($Only.Count -gt 0 -and $Only -notcontains $r.n) { continue }
    & $shoot -Name $r.n -Stage $r.s -Seconds $r.sec -Flags $r.f
}
