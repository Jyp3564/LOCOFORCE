"""Turns "Used with Morph Targets" on for the playable characters' own materials (the faces blink on morph targets
since 2026-11-29; without the flag the game draws the default grey material over a section the moment a morph moves
it). import_characters.py sets it on the materials it builds; this does the ones already in.

  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Characters/set_morph_usage.py" -unattended -nosplash -nullrhi
Writes Saved/set_morph_usage.log.
"""
import unreal

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
out = open(unreal.Paths.project_saved_dir() + "set_morph_usage.log", "w", encoding="utf-8")
for char in ("Grandma", "RyuPerf"):
    for path in EAL.list_assets("/Game/EFP/Characters/%s/Materials" % char, recursive=True):
        mat = unreal.load_asset(path)
        if not isinstance(mat, unreal.Material):
            continue
        was = mat.get_editor_property("used_with_morph_targets")
        mat.set_editor_property("used_with_morph_targets", True)
        MEL.recompile_material(mat)
        EAL.save_loaded_asset(mat, False)
        out.write("%s: %s -> True\n" % (path, was))
    # what the mesh's slots really use (a slot may keep a material from elsewhere)
    mesh = unreal.load_asset("/Game/EFP/Characters/%s/SK_%s" % (char, char))
    for m in mesh.materials:
        mi = m.material_interface
        base = mi.get_base_material() if mi else None
        out.write("  slot %s: %s (base %s, morph %s)\n" % (m.material_slot_name, mi.get_name() if mi else None,
                  base.get_name() if base else None, base.get_editor_property("used_with_morph_targets") if base else None))
out.write("DONE\n")
out.close()
