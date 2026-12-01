"""After the Melee Weapon Aura pack went out (2026-11-26): every /Game package that depends on a /Game package that is
no longer there, and every redirector left. Writes Saved/MissingRefs.json.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Boss/check_missing_refs.py" -unattended -nosplash -nullrhi
"""
import json
import unreal

ar = unreal.AssetRegistryHelpers.get_asset_registry()
ar.search_all_assets(True)
opt = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True,
                                            include_searchable_names=False, include_soft_management_references=False,
                                            include_hard_management_references=False)
assets = ar.get_assets_by_path("/Game", recursive=True)
present = {str(a.package_name) for a in assets}
missing = {}
for p in sorted(present):
    for d in (ar.get_dependencies(p, opt) or []):
        d = str(d)
        if d.startswith("/Game") and d not in present and not unreal.EditorAssetLibrary.does_asset_exist(d):
            missing.setdefault(p, []).append(d)
redirectors = sorted(str(a.package_name) for a in assets if str(a.asset_class_path.asset_name) == "ObjectRedirector")
json.dump({"missing": missing, "redirectors": redirectors, "packages": len(present)},
          open(unreal.Paths.project_saved_dir() + "MissingRefs.json", "w"), indent=1)
