# LOCOFORCE

An entry for [GitHub Game Off 2026](https://itch.io/jam/game-off-2026) (theme: **SHIFT**), by MUREUM GAMES.

Launch off a flying train, glide to the island and bring the structures down on the enemies standing on them.
Five stages (1-1 to 1-5), ending with a boss.

- Engine: Unreal Engine 5.8 (C++), Windows (DirectX 12)
- Play the build: download it from the itch.io page (link on the jam entry)

## What is in this repository

| Folder | Contents |
|---|---|
| `Source/FAproject` | All game code (C++): flow, player, weapons, destruction, stages, HUD, tests |
| `Config` | Project settings, including the cook list in `DefaultGame.ini` |
| `Tools` | Editor Python / PowerShell scripts used to import and prepare assets |
| `docs` | Design notes (Korean) |

## What is not in this repository

The `Content` folder is not included. The game's art, animation, VFX and sound come from licensed marketplace
(Fab) packs, and assets derived from them, which cannot be redistributed in source form. The project will compile
from this repository but will not run without them. Content folders the code loads from:

`3DPlatformerGameBundle`, `Assets` (Sci-Fi Troopers Collection, Demon, SlashTrail, MixedVFX), `Audio`,
`Cabin_Lake`, `CityofBrass_Enemies`, `ContainersHouseCH`, `Footsteps_Volume_02`, `Free_Sounds_Pack`, `IdaFaber`,
`KoreanRailroadMika3-161`, `KPOP_RYU`, `MeleeWeaponAura_VFX`, `MenuBuilderCarousel`, `MENU_GRAPHICS`,
`PCKeyboardMouseIconPack`, `PresidentialCoach`, `RPGEnvironmentVFX`, `SD_Art`, `SlashTrail_SoftTofu`,
`SplineEffect2`, `Vefects`, `WoodenProps`, and the LGUI plugin.

## Building

1. Install Unreal Engine 5.8 and the LGUI plugin.
2. Generate project files from `FAproject.uproject` and build the `FAprojectEditor` target (Win64, Development).
3. Package: `RunUAT.bat BuildCookRun -project=<path>\FAproject.uproject -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -archive -archivedirectory=<out>`

Automated tests: `UnrealEditor-Cmd.exe FAproject.uproject -ExecCmds="Automation RunTests EFP; Quit" -unattended -nullrhi`
