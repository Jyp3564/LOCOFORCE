"""The villains' vanish (2026-11-19, the user: "사라지는 vfx는 vertex collapse를 이용해서 공통적으로 사라지게 할 것"):
puts Vefects' MF_Vefects_Vertex_Collapse (the "Vertex Collapse VFX" pack, /Game/Vefects/Vertex_Collapse_VFX) into
every master material the villains wear - City of Brass' Character_Substance_Layers_Material and the Sci-Fi Troopers'
own masters - feeding its World Position Offset and adding its edge glow to the emissive.

The pack's own masters read one global parameter collection (one collapse at a time); here each input is a material
parameter instead, so every villain's dynamic instance collapses on its own (AEFPTarget::UpdateVanish):
  CollapsePos (vector, world), CollapseRadius, CollapseHardness, CollapseIntensity, CollapseEmColor, CollapseEmIntensity
Defaults leave the material as it was: intensity 0 (no offset) and the sphere far below the world (no glow).

What the function does (read from the asset): mask = sphere mask round CollapsePos (radius, hardness); every vertex
inside is drawn to the point (offset = mask * (CollapsePos - position)), the ones on the sphere's edge swirl about
the axis from the point to the object's origin (its "Rotator" parameters); all of it times the intensity. The glow is
the mask times EmColor * EmIntensity.

Safe to run again: a master that already has the function call is left alone.
  UnrealEditor-Cmd.exe <repo>/FAproject.uproject -run=pythonscript -script="<repo>/Tools/Env/add_vertex_collapse.py" -unattended -nosplash -nullrhi
Writes Saved/add_vertex_collapse.log.
"""
import unreal

MEL = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
log = open(unreal.Paths.project_saved_dir() + "add_vertex_collapse.log", "w")

MF_PATH = "/Game/Vefects/Vertex_Collapse_VFX/VFX/Materials/Functions/MF_Vefects_Vertex_Collapse"
MASTERS = [
    "/Game/CityofBrass_Enemies/Materials/Character_Substance_Layers_Material",
    "/Game/Assets/Characters/Sci-FI_Troopers_Collection/SciFITrooper-01/Materials/M_SciFITrooper-01_Top",
    "/Game/Assets/Characters/Sci-FI_Troopers_Collection/SciFITrooper-01/Materials/M_SciFITrooper-01_Bottom",
    "/Game/Assets/Characters/Sci-FI_Troopers_Collection/SciFITrooper-02/Materials/M_SCi-FI_Trooper-02_Top_Origin",
    "/Game/Assets/Characters/Sci-FI_Troopers_Collection/SciFITrooper-02/Materials/M_SCi-FI_Trooper-02_Bottom_Origin",
    "/Game/Assets/Characters/Sci-FI_Troopers_Collection/SciFITrooper_Girl_01/Materials/Base/M_SCi-FI_Trooper-03_Bottom_Origin",
    "/Game/Assets/Characters/Sci-FI_Troopers_Collection/SciFITrooper_Girl_01/Materials/Base/M_SCi-FI_Trooper-03_Top_Origin",
    "/Game/Assets/Characters/Sci-FI_Troopers_Collection/SciFITrooper_Girl_02/Materials/M_SCi-FI_Trooper_Girl_02_Top_Origin",
    "/Game/Assets/Characters/Sci-FI_Troopers_Collection/SciFITrooper_Girl_02/Materials/M_SCi-FI_Trooper_Girl_02_Bottom_Origin",
]

mf = unreal.load_asset(MF_PATH)
if not mf:
    raise RuntimeError("missing " + MF_PATH)


def has_collapse(mat):
    wpo = MEL.get_material_property_input_node(mat, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
    if wpo and isinstance(wpo, unreal.MaterialExpressionMaterialFunctionCall):
        return wpo.get_editor_property("material_function") == mf
    return False


for path in MASTERS:
    mat = unreal.load_asset(path)
    if not mat:
        log.write("MISSING %s\n" % path)
        continue
    if has_collapse(mat):
        log.write("already %s\n" % path)
        continue
    if MEL.get_material_property_input_node(mat, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET):
        log.write("SKIP (its WPO is taken) %s\n" % path)
        continue
    x, y = -1400, 1400

    def node(cls, dx, dy):
        return MEL.create_material_expression(mat, cls, x + dx, y + dy)

    def scalar(name, value, dy):
        n = node(unreal.MaterialExpressionScalarParameter, 0, dy)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("default_value", value)
        n.set_editor_property("group", "Vanish (vertex collapse)")
        return n

    def vector(name, value, dy):
        n = node(unreal.MaterialExpressionVectorParameter, 0, dy)
        n.set_editor_property("parameter_name", name)
        n.set_editor_property("default_value", value)
        n.set_editor_property("group", "Vanish (vertex collapse)")
        # float3 for the function's Vector3 inputs
        m = node(unreal.MaterialExpressionComponentMask, 220, dy)
        m.set_editor_property("r", True)
        m.set_editor_property("g", True)
        m.set_editor_property("b", True)
        m.set_editor_property("a", False)
        MEL.connect_material_expressions(n, "", m, "")
        return m

    pos = vector("CollapsePos", unreal.LinearColor(0.0, 0.0, -1.0e6, 0.0), 0)
    radius = scalar("CollapseRadius", 1.0, 140)
    hard = scalar("CollapseHardness", 0.45, 240)
    inten = scalar("CollapseIntensity", 0.0, 340)
    emc = vector("CollapseEmColor", unreal.LinearColor(0.0, 0.0, 0.0, 1.0), 440)
    emi = scalar("CollapseEmIntensity", 0.0, 580)

    call = node(unreal.MaterialExpressionMaterialFunctionCall, 520, 200)
    call.set_editor_property("material_function", mf)
    ok = [
        MEL.connect_material_expressions(pos, "", call, "Collapse Position"),
        MEL.connect_material_expressions(radius, "", call, "Collapse Radius"),
        MEL.connect_material_expressions(hard, "", call, "Collapse Hardness"),
        MEL.connect_material_expressions(inten, "", call, "Collapse Intensity"),
        MEL.connect_material_expressions(emc, "", call, "Emission Color"),
        MEL.connect_material_expressions(emi, "", call, "Emission Intensity"),
    ]
    ok.append(MEL.connect_material_property(call, "Result", unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET))

    # The glow goes on top of whatever emissive it already has.
    old = MEL.get_material_property_input_node(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    if old:
        old_out = MEL.get_material_property_input_node_output_name(mat, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
        add = node(unreal.MaterialExpressionAdd, 800, 400)
        ok.append(MEL.connect_material_expressions(old, old_out, add, "A"))
        ok.append(MEL.connect_material_expressions(call, "Emission", add, "B"))
        ok.append(MEL.connect_material_property(add, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
    else:
        ok.append(MEL.connect_material_property(call, "Emission", unreal.MaterialProperty.MP_EMISSIVE_COLOR))
    MEL.recompile_material(mat)
    saved = eal.save_asset(path, only_if_is_dirty=False)
    log.write("%s connections=%s saved=%s\n" % (path, ok, saved))

log.close()
