# FAproject - BP_EFP_DemonBull (2026-11-26, the user: to change the weak points' VFX in a Blueprint while looking at it).
# A Blueprint child of AEFPBoss with nothing of its own: its viewport shows the demon with the overlay on its head and
# weapon and the sparks rising off them, and its Class Defaults carry the "EFP | Aura" properties (colours, glow, beat,
# the overlay material; the sparks are the HeadSparks / WeaponSparks components). The stage spawns it (AEFPStage).
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script="<repo>/Tools/Boss/make_demon_blueprint.py" -unattended -nosplash -nullrhi
# Run once: it leaves an existing Blueprint alone (the user's edits live there).
import unreal

OUT = unreal.Paths.project_saved_dir() + "make_demon_blueprint.log"
DIR, NAME = "/Game/EFP/Boss", "BP_EFP_DemonBull"
eas = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
with open(OUT, "w", encoding="utf-8") as f:
    try:
        if eas.does_asset_exist(DIR + "/" + NAME):
            f.write("exists: left alone\n")
        else:
            fac = unreal.BlueprintFactory()
            fac.set_editor_property("parent_class", unreal.load_class(None, "/Script/FAproject.EFPBoss"))
            bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DIR, unreal.Blueprint, fac)
            unreal.BlueprintEditorLibrary.compile_blueprint(bp)
            eas.save_loaded_asset(bp)
            f.write("made %s (parent %s)\n" % (bp.get_path_name(), unreal.BlueprintEditorLibrary.get_blueprint_asset(bp)))
    except Exception as e:
        import traceback
        f.write("FAILED: %s\n%s" % (e, traceback.format_exc()))
