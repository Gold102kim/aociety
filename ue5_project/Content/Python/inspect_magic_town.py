import unreal

level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if not level.load_level('/Game/MagicTown/Maps/MagicTown_Main'):
    raise RuntimeError('Could not load MagicTown source level')

for actor in actors.get_all_level_actors():
    components = actor.get_components_by_class(unreal.StaticMeshComponent)
    meshes = [c.static_mesh.get_path_name() for c in components if c.static_mesh]
    if meshes:
        unreal.log('[MagicTown] label=%s class=%s location=%s mesh=%s' % (
            actor.get_actor_label(), actor.get_class().get_name(), actor.get_actor_location(), meshes[0]))
unreal.log('[MagicTown] count=%d' % len(actors.get_all_level_actors()))
