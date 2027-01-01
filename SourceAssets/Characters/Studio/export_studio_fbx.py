"""Export an editable Ivory scene for UE, in a disposable Blender background session."""

import sys
from pathlib import Path

import bpy


def export(destination):
    if not bpy.app.background or not bpy.data.filepath:
        raise RuntimeError("Open Ivory.blend with Blender --background to export a copy.")
    head = bpy.data.objects["Face_Tint"]
    rig = head.find_armature()
    if rig is None:
        raise RuntimeError("Face_Tint is not bound to the preview armature.")
    meshes = [obj for obj in bpy.context.scene.objects if obj.type == "MESH" and obj.find_armature() == rig]
    if bpy.context.mode != "OBJECT":
        bpy.ops.object.mode_set(mode="OBJECT")
    # Export all variants regardless of which preset the artist was inspecting.
    rig.hide_set(False)
    rig.hide_viewport = False
    rig.data.pose_position = "REST"
    for obj in meshes:
        obj.animation_data_clear()
        obj.hide_viewport = False
        obj.hide_render = False
        obj.hide_set(False)
        keys = obj.data.shape_keys
        if keys:
            keys.animation_data_clear()
            for key in list(keys.key_blocks)[1:]:
                key.value = 0
            obj.active_shape_key_index = 0
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = head
    for obj in meshes:
        obj.select_set(True)
    if len(bpy.context.selected_objects) != len(meshes):
        raise RuntimeError("Make all character collections selectable before exporting.")
    bpy.ops.object.join()
    head.name = head.data.name = "SK_Ivory"
    names = set(head.data.shape_keys.key_blocks.keys())
    required = {"FaceWidth", "ChinLength", "EyeSize", "EyeDistance", "NoseTip", "MouthWidth", "RoundFace"}
    if required - names:
        raise RuntimeError(f"Missing shape keys {sorted(required - names)}")
    if len(head.data.uv_layers) != 1 or len(head.data.color_attributes) != 1:
        raise RuntimeError("Expected one UV layer and one vertex color layer.")
    if len(head.data.materials) != 12:
        raise RuntimeError("Expected twelve material slots, including both hair and skirt options.")
    rig.select_set(True)
    destination.parent.mkdir(parents=True, exist_ok=True)
    result = bpy.ops.export_scene.fbx(
        filepath=str(destination), use_selection=True, object_types={"ARMATURE", "MESH"},
        use_mesh_modifiers=False, add_leaf_bones=False, bake_anim=False,
        colors_type="SRGB", mesh_smooth_type="FACE", use_triangles=True,
        path_mode="STRIP", apply_unit_scale=True, axis_forward="-Y", axis_up="Z",
    )
    if "FINISHED" not in result:
        raise RuntimeError(f"FBX export failed. {result}")
    print(f"[Studio] {len(meshes)} parts, {len(head.data.polygons)} faces -> {destination}")


if __name__ == "__main__":
    if "--" not in sys.argv or sys.argv.index("--") != len(sys.argv) - 2:
        raise RuntimeError("Pass one output directory after --")
    export(Path(sys.argv[-1]).resolve() / "SK_Ivory.fbx")
