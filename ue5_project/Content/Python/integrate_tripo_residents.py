"""Repair current Tripo imports and place them as forest-town AI residents."""

import unreal


MAP_PATH = "/Game/Aociety/Maps/Aociety_ForestSnowTown"
MODELS = [
    {
        "root": "/Game/TripoModels/anime_girl_3d_model",
        "legacy_skeleton": "tripo_convert_3fe251e0-34cb-44ac-bb0a-3830fe6eceba_Skeleton",
        "npc_id": "npc_04", "name": "绫音", "offset": (620.0, -100.0),
        "idle": "idle", "walk": "walk",
    },
    {
        "root": "/Game/TripoModels/anime_girl_character_3d_model",
        "legacy_skeleton": "tripo_convert_985ff55d-e14d-45d6-bf53-a1fa3da53807_Skeleton",
        "npc_id": "npc_05", "name": "露娜", "offset": (-520.0, 380.0),
        "idle": "agree", "walk": "walk",
    },
    {
        "root": "/Game/TripoModels/anime_girl_3d_model_2",
        "legacy_skeleton": "tripo_convert_fed6ed59-34bd-473a-867a-b8066fed7fa0_Skeleton",
        "npc_id": "npc_06", "name": "悠璃", "offset": (220.0, 620.0),
        "idle": "agree", "walk": "walk",
    },
]


def load(path):
    asset = unreal.load_asset(path)
    if not asset:
        raise RuntimeError("Missing asset: %s" % path)
    return asset


def folder_name(root):
    return root.rsplit("/", 1)[-1]


def first_basecolor(root):
    textures = [p for p in unreal.EditorAssetLibrary.list_assets(root + "/Textures", recursive=True)
                if "basecolor" in p.lower()]
    return load(sorted(textures)[0]) if textures else None


def material_for(root):
    path = root + "/M_AocietyResident"
    existing = unreal.load_asset(path)
    if existing:
        return existing
    texture = first_basecolor(root)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_AocietyResident", root, unreal.Material, unreal.MaterialFactoryNew()
    )
    material.set_editor_property("two_sided", True)
    if texture:
        sample = unreal.MaterialEditingLibrary.create_material_expression(
            material, unreal.MaterialExpressionTextureSample, -380, -20
        )
        sample.set_editor_property("texture", texture)
        unreal.MaterialEditingLibrary.connect_material_property(
            sample, "RGB", unreal.MaterialProperty.MP_BASE_COLOR
        )
    roughness = unreal.MaterialEditingLibrary.create_material_expression(
        material, unreal.MaterialExpressionConstant, -220, 150
    )
    roughness.set_editor_property("r", 0.58)
    unreal.MaterialEditingLibrary.connect_material_property(
        roughness, "", unreal.MaterialProperty.MP_ROUGHNESS
    )
    unreal.MaterialEditingLibrary.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False)
    return material


def repair_assets(item):
    root = item["root"]
    folder = folder_name(root)
    skeleton_path = root + "/" + folder + "_Skeleton"
    legacy_path = root + "/" + item["legacy_skeleton"]
    if not unreal.EditorAssetLibrary.does_asset_exist(legacy_path):
        if not unreal.EditorAssetLibrary.duplicate_asset(skeleton_path, legacy_path):
            raise RuntimeError("Could not restore animation skeleton: %s" % root)
        unreal.EditorAssetLibrary.save_asset(legacy_path, only_if_is_dirty=False)
    mesh = load(root + "/" + folder)
    material = material_for(root)
    slots = list(mesh.get_editor_property("materials"))
    for slot in slots:
        slot.set_editor_property("material_interface", material)
    mesh.set_editor_property("materials", slots)
    unreal.EditorAssetLibrary.save_loaded_asset(mesh, only_if_is_dirty=False)
    for animation_path in unreal.EditorAssetLibrary.list_assets(root + "/Animations", recursive=True):
        animation = unreal.load_asset(animation_path)
        if animation:
            unreal.EditorAssetLibrary.save_loaded_asset(animation, only_if_is_dirty=False)


level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if not world or not world.get_path_name().startswith(MAP_PATH + "."):
    if not level.load_level(MAP_PATH):
        raise RuntimeError("Could not load %s" % MAP_PATH)

for item in MODELS:
    repair_assets(item)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
all_actors = actors.get_all_level_actors()
npc_02 = next((actor for actor in all_actors if "npc_02" in [str(tag) for tag in actor.tags]), None)
anchor = npc_02.get_actor_location() if npc_02 else unreal.Vector(850.0, 800.0, 120.0)
for actor in all_actors:
    if any(item["npc_id"] in [str(tag) for tag in actor.tags] for item in MODELS):
        actors.destroy_actor(actor)

npc_class = unreal.load_class(None, "/Script/Aociety.AocietyNPCCharacter")
for index, item in enumerate(MODELS):
    root = item["root"]
    folder = folder_name(root)
    location = anchor + unreal.Vector(item["offset"][0], item["offset"][1], 0.0)
    actor = actors.spawn_actor_from_class(npc_class, location, unreal.Rotator(0.0, 110.0 + index * 70.0, 0.0))
    actor.set_actor_label("AocietyResident_%s_%s_Tripo" % (item["npc_id"], item["name"]))
    actor.set_actor_scale3d(unreal.Vector(1.0, 1.0, 1.0))
    actor.set_editor_property("tags", [
        unreal.Name("AocietyResident"), unreal.Name(item["npc_id"]), unreal.Name("DEEPSEEK_V4_FLASH")])
    actor.set_editor_property("npc_id", item["npc_id"])
    actor.set_editor_property("display_name", item["name"])
    actor.set_editor_property("wander_radius", 290.0)
    actor.set_editor_property("wander_speed", 92.0)
    actor.set_editor_property("enable_wander", True)
    actor.set_editor_property("visual_scale", 1.70)
    idle = load(root + "/Animations/" + folder + "_" + item["idle"])
    walk = load(root + "/Animations/" + folder + "_" + item["walk"])
    actor.set_editor_property("idle_animation", idle)
    actor.set_editor_property("walk_animation", walk)
    component = actor.get_component_by_class(unreal.SkeletalMeshComponent)
    component.set_skinned_asset_and_update(load(root + "/" + folder))
    component.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    component.set_animation(idle)
    component.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, -46.0))
    component.set_editor_property("relative_rotation", unreal.Rotator(0.0, -90.0, 0.0))
    component.set_editor_property("relative_scale3d", unreal.Vector(1.0, 1.0, 1.0))
    component.set_editor_property("receives_decals", False)

level.save_current_level()
print("[TripoResidents] repaired and placed %d new AI residents" % len(MODELS))
