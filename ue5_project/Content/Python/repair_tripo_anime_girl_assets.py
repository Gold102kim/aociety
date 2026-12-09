"""Repair asset references left behind by the Tripo Bridge post-import rename."""

import unreal


ROOT = "/Game/TripoModels/anime_girl_3d_model_1"
MESH_PATH = ROOT + "/anime_girl_3d_model_1"
SKELETON_PATH = ROOT + "/anime_girl_3d_model_1_Skeleton"
LEGACY_SKELETON_PATH = ROOT + "/tripo_convert_67609571-c89b-40b5-b861-2959d7df46e6_Skeleton"
MATERIAL_PATH = ROOT + "/M_AnimeGirl_Tripo"


def load(path):
    asset = unreal.load_asset(path)
    if not asset:
        raise RuntimeError("Missing asset: %s" % path)
    return asset


def make_material():
    material = unreal.load_asset(MATERIAL_PATH)
    if material:
        return material
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(
        "M_AnimeGirl_Tripo", ROOT, unreal.Material, unreal.MaterialFactoryNew()
    )
    material.set_editor_property("two_sided", True)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_OPAQUE)
    textures = {
        "base": ROOT + "/Textures/anime_girl_3d_model_1_anime_girl_3d_model_basecolor",
        "normal": ROOT + "/Textures/anime_girl_3d_model_1_anime_girl_3d_model_normal",
        "rough": ROOT + "/Textures/anime_girl_3d_model_1_anime_girl_3d_model_roughness",
        "metal": ROOT + "/Textures/anime_girl_3d_model_1_anime_girl_3d_model_metallic",
    }
    samples = {}
    for name, path in textures.items():
        sample = unreal.MaterialEditingLibrary.create_material_expression(
            material, unreal.MaterialExpressionTextureSample, -500, len(samples) * 180
        )
        sample.set_editor_property("texture", load(path))
        samples[name] = sample
    samples["normal"].set_editor_property(
        "sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    )
    unreal.MaterialEditingLibrary.connect_material_property(
        samples["base"], "RGB", unreal.MaterialProperty.MP_BASE_COLOR
    )
    unreal.MaterialEditingLibrary.connect_material_property(
        samples["normal"], "RGB", unreal.MaterialProperty.MP_NORMAL
    )
    unreal.MaterialEditingLibrary.connect_material_property(
        samples["rough"], "R", unreal.MaterialProperty.MP_ROUGHNESS
    )
    unreal.MaterialEditingLibrary.connect_material_property(
        samples["metal"], "R", unreal.MaterialProperty.MP_METALLIC
    )
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    return material


if not unreal.EditorAssetLibrary.does_asset_exist(LEGACY_SKELETON_PATH):
    if not unreal.EditorAssetLibrary.duplicate_asset(SKELETON_PATH, LEGACY_SKELETON_PATH):
        raise RuntimeError("Could not restore Tripo animation skeleton reference")
    unreal.EditorAssetLibrary.save_asset(LEGACY_SKELETON_PATH, only_if_is_dirty=False)
    print("[TripoRepair] restored legacy skeleton package")

material = make_material()
mesh = load(MESH_PATH)
legacy_skeleton = load(LEGACY_SKELETON_PATH)
try:
    mesh.set_editor_property("skeleton", legacy_skeleton)
except Exception as error:
    print("[TripoRepair] mesh skeleton property not reassigned: %s" % error)
slots = list(mesh.get_editor_property("materials"))
for slot in slots:
    slot.set_editor_property("material_interface", material)
mesh.set_editor_property("materials", slots)
unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)

for path in unreal.EditorAssetLibrary.list_assets(ROOT + "/Animations", recursive=True):
    animation = unreal.load_asset(path)
    if animation:
        try:
            animation.set_editor_property("skeleton", legacy_skeleton)
        except Exception as error:
            print("[TripoRepair] animation skeleton property not reassigned: %s" % error)
        unreal.EditorAssetLibrary.save_loaded_asset(animation, only_if_is_dirty=False)

print("[TripoRepair] completed mesh material + skeleton reference repair")
