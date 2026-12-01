# Game Off build (2026-12-01): the Presidential Coach pack's 2K virtual textures were 587 MB of the package and ignore
# the texture-group cap in Config/DefaultDeviceProfiles.ini. This sets Maximum Texture Size on each of them.
# Non-destructive (the source pixels stay in the asset): run with CAP = 0 to undo.
#   UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<this file>
import unreal

CAP = 1024
FOLDER = "/Game/PresidentialCoach/Textures"

registry = unreal.AssetRegistryHelpers.get_asset_registry()
changed = 0
for data in registry.get_assets_by_path(FOLDER, recursive=True):
    texture = data.get_asset()
    if not isinstance(texture, unreal.Texture2D):
        continue
    if texture.get_editor_property("max_texture_size") == CAP:
        continue
    texture.set_editor_property("max_texture_size", CAP)
    unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False)
    changed += 1
unreal.log("EFP cap_coach_textures: set max_texture_size=%d on %d textures" % (CAP, changed))
