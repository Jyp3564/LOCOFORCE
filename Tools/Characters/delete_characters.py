"""Deletes playable characters and everything that only they used (the user, 2026-11-24: the trooper, Lily, Hat and Bun
"완전 삭제"). Without "go" it only lists the packages and who outside the set still refers to them.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Characters/delete_characters.py [go]" -unattended -nosplash -nullrhi

Writes Saved/delete_characters.log.
"""
import sys

import unreal

LOG = unreal.Paths.project_saved_dir() + "delete_characters.log"
open(LOG, "w").close()


def log(s):
    with open(LOG, "a", encoding="utf-8") as f:
        f.write(str(s) + "\n")


GO = "go" in sys.argv[1:]
FOLDERS = [
    # the trooper: the Tester body (and its IK rig), the older SKM_Trooper import, its clips (the source every
    # other character's clips were retargeted from)
    "/Game/NobleThief/Characters/Tester",
    "/Game/EFP/Characters/Trooper",
    "/Game/EFP/Anims/Trooper",
    # Lily, Hat, Bun: bodies and their retargeted clips
    "/Game/EFP/Characters/Lily", "/Game/EFP/Anims/Lily",
    "/Game/EFP/Characters/Hat", "/Game/EFP/Anims/Hat",
    "/Game/EFP/Characters/Bun", "/Game/EFP/Anims/Bun",
]
ASSETS = [
    # retargeters to or from the Tester, and the four's own IK rigs
    "/Game/EFP/Anims/Rigs/RTG_GASP_UEFN_to_Tester", "/Game/EFP/Anims/Rigs/RTG_PlatformerManny_to_Tester",
    "/Game/EFP/Anims/Rigs/RTG_SwordAnims_UE4_to_Tester",
    "/Game/EFP/Anims/Rigs/RTG_Tester_to_Lily", "/Game/EFP/Anims/Rigs/RTG_Tester_to_Hat",
    "/Game/EFP/Anims/Rigs/RTG_Tester_to_Bun", "/Game/EFP/Anims/Rigs/RTG_Tester_to_Grandma",
    "/Game/EFP/Anims/Rigs/RTG_Tester_to_Ryu", "/Game/EFP/Anims/Rigs/RTG_Tester_to_RyuPerf",
    "/Game/EFP/Anims/Rigs/IK_Lily", "/Game/EFP/Anims/Rigs/IK_Hat", "/Game/EFP/Anims/Rigs/IK_Bun",
]

EAL = unreal.EditorAssetLibrary
reg = unreal.AssetRegistryHelpers.get_asset_registry()

packages = set()
for f in FOLDERS:
    for p in EAL.list_assets(f, recursive=True, include_folder=False):
        packages.add(p.split(".")[0])
for a in ASSETS:
    if EAL.does_asset_exist(a):
        packages.add(a)
log("%d packages to delete" % len(packages))
for p in sorted(packages):
    log("  " + p)

opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True,
                                             include_searchable_names=False, include_soft_management_references=False,
                                             include_hard_management_references=False)
outside = {}
for p in sorted(packages):
    for r in reg.get_referencers(p, opts) or []:
        r = str(r)
        if r not in packages:
            outside.setdefault(r, []).append(p)
log("referenced from outside the set:")
for r, ps in sorted(outside.items()):
    log("  %s -> %s" % (r, ", ".join(sorted(ps))[:400]))

if GO:
    # the referencers first lose their links (deleting with references left would leave them pointing at nothing,
    # which is what we want for the dev map / rig, set from C++ at load)
    done = 0
    for p in sorted(packages, key=lambda s: ("/Anims/" not in s, s)):  # clips before the skeletons they sit on
        if EAL.does_asset_exist(p):
            if EAL.delete_asset(p):
                done += 1
            else:
                log("  COULD NOT DELETE " + p)
    for f in FOLDERS:
        if EAL.does_directory_exist(f):
            EAL.delete_directory(f)
    log("deleted %d" % done)
log("DONE")
