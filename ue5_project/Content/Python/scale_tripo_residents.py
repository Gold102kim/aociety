"""Raise the imported Tripo residents to Ecy-height without changing capsules."""

import unreal

MAP_PATH = "/Game/Aociety/Maps/Aociety_ForestSnowTown"
TARGET_IDS = {"npc_03", "npc_04", "npc_05", "npc_06"}

level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if not world or not world.get_path_name().startswith(MAP_PATH + "."):
    if not level.load_level(MAP_PATH):
        raise RuntimeError("Could not load %s" % MAP_PATH)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
updated = []
for actor in actors:
    tags = {str(tag) for tag in actor.tags}
    if tags.intersection(TARGET_IDS):
        actor.set_editor_property("visual_scale", 1.70)
        updated.append(actor.get_actor_label())

level.save_current_level()
print("[TripoResidents] visual_scale=1.70 saved for %s" % ", ".join(updated))
