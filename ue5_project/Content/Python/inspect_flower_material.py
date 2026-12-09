import unreal


mesh = unreal.load_asset("/Game/Modular_Rural_Cabin/Meshes/Foliage/Flower_Patch_1")
if not mesh:
    raise RuntimeError("Flower patch mesh is missing")

for index, slot in enumerate(mesh.get_editor_property("static_materials")):
    material = slot.material_interface
    if not material:
        continue
    print("[AocietyFlowerInspect] slot=%d material=%s class=%s" % (
        index, material.get_path_name(), material.get_class().get_name()
    ))
    for property_name in ("parent", "vector_parameter_values", "scalar_parameter_values"):
        try:
            print("[AocietyFlowerInspect] %s=%s" % (
                property_name, material.get_editor_property(property_name)
            ))
        except Exception:
            pass
