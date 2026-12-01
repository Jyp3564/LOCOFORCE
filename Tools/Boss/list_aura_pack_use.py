"""What of the Melee Weapon Aura pack (/Game/Assets/VFX/MeleeWeaponAura_VFX) the project still uses (2026-11-26: the
user had the pack taken out but for what the boss uses). Writes Saved/AuraPackUse.json:
  keep      - pack packages the boss needs (everything under /Game/EFP/Boss, followed through every dependency)
  outside   - each pack package referenced from outside the pack, and by what
  all       - every package in the pack

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Boss/list_aura_pack_use.py" -unattended -nosplash -nullrhi
"""
import json
import unreal

PACK = "/Game/Assets/VFX/MeleeWeaponAura_VFX"
BOSS = "/Game/EFP/Boss"
ar = unreal.AssetRegistryHelpers.get_asset_registry()
ar.search_all_assets(True)
opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True,
                                            include_searchable_names=False, include_soft_management_references=False,
                                            include_hard_management_references=False)


def pkgs(path):
    return sorted({str(a.package_name) for a in ar.get_assets_by_path(path, recursive=True)})


every = pkgs(PACK)
outside = {}
for p in every:
    refs = [str(r) for r in (ar.get_referencers(p, opt) or [])]
    ext = [r for r in refs if not r.startswith(PACK)]
    if ext:
        outside[p] = ext

# the boss's whole dependency tree
keep = set()
seen = set()
todo = list(pkgs(BOSS))
while todo:
    p = todo.pop()
    if p in seen:
        continue
    seen.add(p)
    if p.startswith(PACK):
        keep.add(p)
    for d in (ar.get_dependencies(p, opt) or []):
        d = str(d)
        if d.startswith("/Game") and d not in seen:
            todo.append(d)

json.dump({"keep": sorted(keep), "outside": outside, "all": every, "boss_roots": pkgs(BOSS)},
          open(unreal.Paths.project_saved_dir() + "AuraPackUse.json", "w"), indent=1)
