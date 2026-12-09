"""Place the repaired Tripo character in the mature forest-town map as npc_03."""

import unreal


MAP_PATH = "/Game/Aociety/Maps/Aociety_ForestSnowTown"
ROOT = "/Game/TripoModels/anime_girl_3d_model_1"


def load(path):
    asset = unreal.load_asset(path)
    if not asset:
        raise RuntimeError("Missing asset: %s" % path)
    return asset


level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if not world or not world.get_path_name().startswith(MAP_PATH + "."):
    if not level.load_level(MAP_PATH):
        raise RuntimeError("Could not load %s" % MAP_PATH)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
existing = actors.get_all_level_actors()
npc_02 = next((actor for actor in existing if "npc_02" in [str(tag) for tag in actor.tags]), None)
for actor in existing:
    if "npc_03" in [str(tag) for tag in actor.tags]:
        actors.destroy_actor(actor)

anchor = npc_02.get_actor_location() if npc_02 else unreal.Vector(850.0, 800.0, 110.0)
location = anchor + unreal.Vector(360.0, 230.0, 0.0)
npc_class = unreal.load_class(None, "/Script/Aociety.AocietyNPCCharacter")
resident = actors.spawn_actor_from_class(
    npc_class, location, unreal.Rotator(0.0, 140.0, 0.0)
)
if not resident:
    raise RuntimeError("Could not spawn npc_03")

resident.set_actor_label("AocietyResident_npc_03_Xiayin_Tripo")
resident.set_actor_scale3d(unreal.Vector(1.0, 1.0, 1.0))
resident.set_editor_property(
    "tags",
    [unreal.Name("AocietyResident"), unreal.Name("npc_03"), unreal.Name("DEEPSEEK_V4_FLASH")],
)
resident.set_editor_property("npc_id", "npc_03")
resident.set_editor_property("display_name", "夏音")
resident.set_editor_property("wander_radius", 360.0)
resident.set_editor_property("wander_speed", 92.0)
resident.set_editor_property("enable_wander", True)

idle = load(ROOT + "/Animations/anime_girl_3d_model_1_idle")
walk = load(ROOT + "/Animations/anime_girl_3d_model_1_walk")
resident.set_editor_property("idle_animation", idle)
resident.set_editor_property("walk_animation", walk)

mesh_component = resident.get_component_by_class(unreal.SkeletalMeshComponent)
mesh_component.set_skinned_asset_and_update(load(ROOT + "/anime_girl_3d_model_1"))
mesh_component.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
mesh_component.set_animation(idle)
mesh_component.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, -46.0))
mesh_component.set_editor_property("relative_rotation", unreal.Rotator(0.0, -90.0, 0.0))
mesh_component.set_editor_property("relative_scale3d", unreal.Vector(1.0, 1.0, 1.0))
mesh_component.set_editor_property("receives_decals", False)

level.save_current_level()
print("[TripoNpc03] placed npc_03=%s at %s with idle=%s walk=%s" % (
    resident.get_actor_label(), location, idle.get_name(), walk.get_name()
))
