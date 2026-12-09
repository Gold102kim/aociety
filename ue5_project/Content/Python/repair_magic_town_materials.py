"""Repair imported MagicTown texture-sampler metadata for the Grove Town map.

The imported 4K material graphs were authored with several masks and normal maps
typed as sRGB colour samples. UE consequently falls back to the default checker
material. This normalises sampler types from each texture's compression/sRGB
metadata and recompiles only the shared MagicTown base materials.
"""

import unreal


ROOT = "/Game/MagicTown"


def expected_sampler(texture):
    if texture.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_NORMALMAP:
        return unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL
    if texture.get_editor_property("srgb"):
        return unreal.MaterialSamplerType.SAMPLERTYPE_COLOR
    return unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR


assets = unreal.EditorAssetLibrary.list_assets(ROOT, recursive=True, include_folder=False)
materials = []
for asset_path in assets:
    asset = unreal.load_asset(asset_path)
    if isinstance(asset, unreal.Material):
        materials.append(asset)

changed_materials = 0
changed_samples = 0
for material in materials:
    changed = False
    for expression in unreal.MaterialEditingLibrary.get_material_expressions(material):
        if not isinstance(expression, unreal.MaterialExpressionTextureSample):
            continue
        texture = expression.get_editor_property("texture")
        if not texture:
            continue
        expected = expected_sampler(texture)
        if expression.get_editor_property("sampler_type") != expected:
            expression.set_editor_property("sampler_type", expected)
            changed = True
            changed_samples += 1
    if changed:
        unreal.MaterialEditingLibrary.recompile_material(material)
        unreal.EditorAssetLibrary.save_loaded_asset(material)
        changed_materials += 1

print(
    "[AocietyGroveTownMaterials] materials=%d repaired_materials=%d repaired_samples=%d"
    % (len(materials), changed_materials, changed_samples)
)
