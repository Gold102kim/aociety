"""Read-only check after reimporting the character creator's skeletal mesh."""

import unreal


ROOT = "/Game/Aociety/Characters/Studio/"
MORPHS = {"FaceWidth", "ChinLength", "EyeSize", "EyeDistance", "NoseTip", "MouthWidth", "RoundFace"}
SLOTS = {
    "Studio_Tint": "M_Ivory",
    "Studio_Iris": "M_Ivory",
    "Studio_Silk": "MI_IvorySilk",
    "Studio_Pony_Silk": "MI_IvorySilk",
    "Studio_Pony_Tint": "M_Ivory",
    "Studio_Design": "MI_IvoryDesign",
    "Studio_Ribbon": "M_Ivory",
    "Studio_Pleated": "M_Ivory",
    "Studio_Knit": "MI_IvoryKnit",
    "Studio_Bun_Tint": "M_IvoryHidden",
    "Studio_Bun_Silk": "M_IvoryHidden",
    "Studio_Petal": "M_IvoryHidden",
}


def asset(name):
    obj = unreal.load_asset(ROOT + name)
    if not obj:
        raise RuntimeError(f"Missing {ROOT}{name}")
    return obj


def audit():
    mesh = asset("SK_Ivory")
    bounds = mesh.get_bounds()
    height = bounds.box_extent.z * 2
    issues = []
    if abs(height - 158) > 1 or abs(bounds.origin.z - height / 2) > 1:
        issues.append(f"Check framing and floor alignment. Height {height} cm, origin {bounds.origin}")
    if mesh.get_editor_property("skeleton") != asset("SK_Ivory_Skeleton"):
        issues.append("Unexpected preview skeleton")
    missing = MORPHS - set(map(str, mesh.get_all_morph_target_names()))
    if missing:
        issues.append(f"Missing morphs {sorted(missing)}")
    slots = mesh.get_editor_property("materials")
    found = set()
    for slot in slots:
        name = str(slot.get_editor_property("material_slot_name"))
        if name in found or name not in SLOTS:
            issues.append(f"Unexpected or duplicated material slot {name}")
        elif slot.get_editor_property("material_interface") != asset(SLOTS[name]):
            issues.append(f"Expected {SLOTS[name]} on {name}")
        found.add(name)
    if SLOTS.keys() - found:
        issues.append(f"Missing material slots {sorted(SLOTS.keys() - found)}")
    for material, texture in [("Design", "Design"), ("Silk", "Strands"), ("Knit", "Cable")]:
        instance = asset("MI_Ivory" + material)
        actual = unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(instance, "Pattern")
        if actual != asset("T_Ivory" + texture):
            issues.append(f"Wrong Pattern texture on {instance.get_name()}")
    if issues:
        raise RuntimeError("\n".join(issues))
    unreal.log(f"[Studio] SK_Ivory passed. {height:.2f} cm, {len(MORPHS)} required morphs, {len(slots)} slots.")


audit()
