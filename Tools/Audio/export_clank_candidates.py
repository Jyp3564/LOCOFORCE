# Exports the metal / impact sounds that could be the forge's clank to WAV (Saved/ForgeStrike/wav) so they can be
# measured outside the editor (pitch, length, how low they sit).
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=Tools/Audio/export_clank_candidates.py
import os
import unreal

OUT = os.path.join(unreal.Paths.project_saved_dir(), "ForgeStrike", "wav")
os.makedirs(OUT, exist_ok=True)
SOUNDS = [
    "/Game/Free_Sounds_Pack/wav/Blacksmithing_1-1",
    "/Game/Free_Sounds_Pack/wav/Shield_Metal_Impact_1-3",
    "/Game/Free_Sounds_Pack/wav/Draw_Weapon_Metal_1-1",
    "/Game/Free_Sounds_Pack/wav/Hit_Generic_2-1",
    "/Game/Free_Sounds_Pack/wav/Hit_Generic_5-1",
    "/Game/Free_Sounds_Pack/wav/Rock_Impact_11",
    "/Game/Free_Sounds_Pack/wav/Rock_Impact_37",
    "/Game/Free_Sounds_Pack/wav/Punch_2-1",
    "/Game/SlashTrail_SoftTofu/Resource/Audio/Hit/SW_Hit_02",
]
for path in SOUNDS:
    wave = unreal.load_asset(path)
    if not wave:
        unreal.log_warning("EFP export: missing %s" % path)
        continue
    task = unreal.AssetExportTask()
    task.object = wave
    task.filename = os.path.join(OUT, wave.get_name() + ".wav")
    task.automated = True
    task.replace_identical = True
    task.prompt = False
    ok = unreal.Exporter.run_asset_export_task(task)
    unreal.log("EFP export: %s -> %s (%s)" % (path, task.filename, ok))
