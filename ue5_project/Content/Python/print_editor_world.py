import unreal

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
print("[AocietyEditorWorld] %s" % (world.get_path_name() if world else "None"))
