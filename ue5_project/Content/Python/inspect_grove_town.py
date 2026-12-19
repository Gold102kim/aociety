import unreal

TARGET_MAP = "/Game/Aociety_GroveTown"
PREFIX = "Aociety_GroveTown_"

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
if not world or not world.get_path_name().startswith(TARGET_MAP + "."):
    raise RuntimeError("Grove Town is not the active editor map: %s" % world)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
generated = [a for a in actors if a.get_actor_label().startswith(PREFIX)]
npcs = [a for a in generated if "AocietyResident" in {str(t) for t in a.tags}]
triggers = [a for a in generated if "AocietyDialogueTrigger" in {str(t) for t in a.tags}]
starts = [a for a in generated if isinstance(a, unreal.PlayerStart)]

mesh_actors = [a for a in generated if isinstance(a, unreal.StaticMeshActor)]
missing_meshes = []
for actor in mesh_actors:
    component = actor.get_component_by_class(unreal.StaticMeshComponent)
    if not component or not component.static_mesh:
        missing_meshes.append(actor.get_actor_label())

if len(npcs) != 2 or len(triggers) != 2 or len(starts) != 1 or missing_meshes:
    raise RuntimeError(
        "Grove Town audit failed npcs=%d triggers=%d starts=%d missing_meshes=%s"
        % (len(npcs), len(triggers), len(starts), missing_meshes)
    )

# A wide camera looking through the original village toward the expanded grove.
unreal.EditorLevelLibrary.set_level_viewport_camera_info(
    unreal.Vector(-1850.0, -2500.0, 780.0),
    unreal.Rotator(-12.0, 38.0, 0.0),
)
print(
    "[AocietyGroveTownAudit] PASS actors=%d generated=%d mesh_actors=%d "
    "npcs=%d triggers=%d player_starts=%d"
    % (len(actors), len(generated), len(mesh_actors), len(npcs), len(triggers), len(starts))
)
