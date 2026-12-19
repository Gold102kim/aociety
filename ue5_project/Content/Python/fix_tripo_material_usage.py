"""Persist SkeletalMesh material usage so imported Tripo residents render in PIE/game."""

import unreal


MATERIALS = [
    "/Game/TripoModels/anime_girl_3d_model_1/M_AnimeGirl_Tripo",
    "/Game/TripoModels/anime_girl_3d_model/M_AocietyResident",
    "/Game/TripoModels/anime_girl_character_3d_model/M_AocietyResident",
    "/Game/TripoModels/anime_girl_3d_model_2/M_AocietyResident",
]

for path in MATERIALS:
    material = unreal.load_asset(path)
    if not material:
        raise RuntimeError("Missing material: %s" % path)
    unreal.MaterialEditingLibrary.set_material_usage(
        material, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH
    )
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    print("[TripoMaterialFix] skeletal usage saved: %s" % path)

print("[TripoMaterialFix] completed")
