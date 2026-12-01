"""Imports the HUD's Korean font (spec: HUD - 배포 가능한 한글 글꼴을 게임에 포함): Noto Sans KR (SIL Open Font
License, ships with Windows 11 as C:/Windows/Fonts/NotoSansKR-VF.ttf) as the font face /Game/EFP/UI/Fonts/NotoSansKR.
The source is copied to SourceArt/Fonts first so the project keeps its own copy.

The font importer needs Slate (it can ask "font face or font?"), so run it in the full editor, which it then closes:
  UnrealEditor.exe <repo>/FAproject.uproject -ExecutePythonScript="<repo>/Tools/UI/import_font.py" -unattended -nosplash
"""
import os
import shutil
import unreal

SRC = "C:/Windows/Fonts/NotoSansKR-VF.ttf"
PROJECT = os.path.dirname(unreal.Paths.project_content_dir().rstrip("/"))
COPY = os.path.join(PROJECT, "SourceArt", "Fonts", "NotoSansKR-VF.ttf")
os.makedirs(os.path.dirname(COPY), exist_ok=True)
shutil.copyfile(SRC, COPY)

task = unreal.AssetImportTask()
task.filename = COPY
task.destination_path = "/Game/EFP/UI/Fonts"
task.destination_name = "NotoSansKR"
task.automated = True
task.replace_existing = True
task.save = True
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
for p in task.imported_object_paths:
    a = unreal.load_asset(p)
    unreal.log("imported %s (%s)" % (p, a.get_class().get_name() if a else None))
    if isinstance(a, unreal.FontFace):
        # Keep the whole font in the asset (cooks with the game, no file on disk needed).
        a.set_editor_property("loading_policy", unreal.FontLoadingPolicy.INLINE)
        unreal.EditorAssetLibrary.save_loaded_asset(a, False)
unreal.log("import_font done")
unreal.SystemLibrary.quit_editor()
