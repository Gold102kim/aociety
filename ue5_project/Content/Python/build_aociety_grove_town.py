"""Build the independent, high-detail Aociety Grove Town map.

The stable demo map is intentionally not loaded or changed by this script.
It starts from MagicTown's authored high-poly village and adds a larger playable
grove, resident anchors and presentation cameras for the Aociety experience.
Run it through tools/run_unreal_python_remote.py while Unreal Editor is open.
"""

import math
import random

import unreal


TARGET_MAP = "/Game/Aociety_GroveTown"
PREFIX = "Aociety_GroveTown_"
RESIDENT_TAG = "AocietyResident"
DIALOGUE_TRIGGER_TAG = "AocietyDialogueTrigger"
MODEL_TAG = "DEEPSEEK_V4_FLASH"


def load(path):
    asset = unreal.load_asset(path)
    if not asset:
        raise RuntimeError("Missing asset: %s" % path)
    return asset


def spawn_mesh(actor_subsystem, mesh, location, yaw, scale, label, collision=True):
    actor = actor_subsystem.spawn_actor_from_class(
        unreal.StaticMeshActor,
        unreal.Vector(*location),
        unreal.Rotator(0.0, yaw, 0.0),
    )
    if not actor:
        raise RuntimeError("Could not spawn %s" % label)
    actor.set_actor_label(label)
    actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    component = actor.get_component_by_class(unreal.StaticMeshComponent)
    component.set_static_mesh(mesh)
    component.set_editor_property("receives_decals", False)
    if not collision:
        component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return actor


def spawn_light(actor_subsystem, location, intensity, radius, label):
    actor = actor_subsystem.spawn_actor_from_class(
        unreal.PointLight, unreal.Vector(*location), unreal.Rotator()
    )
    actor.set_actor_label(label)
    component = actor.get_component_by_class(unreal.PointLightComponent)
    component.set_editor_property("intensity", intensity)
    component.set_editor_property("attenuation_radius", radius)
    component.set_editor_property("source_radius", 34.0)
    component.set_editor_property("soft_source_radius", 90.0)
    component.set_light_color(unreal.LinearColor(1.0, 0.58, 0.22, 1.0), True)
    return actor


def actor_tags(actor):
    return {str(tag) for tag in actor.get_editor_property("tags")}


def character_mesh_component(actor):
    for component in actor.get_components_by_class(unreal.SkeletalMeshComponent):
        if component.get_name() == "CharacterMesh0":
            return component
    raise RuntimeError("CharacterMesh0 missing on %s" % actor.get_actor_label())


def spawn_resident(actor_subsystem, npc_class, npc_id, display_name, location, yaw):
    actor = actor_subsystem.spawn_actor_from_class(
        npc_class, unreal.Vector(*location), unreal.Rotator(0.0, yaw, 0.0)
    )
    actor.set_actor_label("%sResident_%s_%s" % (PREFIX, npc_id, display_name))
    actor.set_actor_scale3d(unreal.Vector(1.0, 1.0, 1.0))
    actor.set_editor_property(
        "tags",
        [
            unreal.Name(RESIDENT_TAG),
            unreal.Name(npc_id),
            unreal.Name(MODEL_TAG),
        ],
    )
    actor.set_editor_property("npc_id", npc_id)
    actor.set_editor_property("display_name", display_name)
    actor.set_editor_property("wander_radius", 225.0)
    actor.set_editor_property("wander_speed", 100.0)
    actor.set_editor_property("enable_wander", True)
    actor.set_editor_property("idle_animation", load("/Game/Aociety/Characters/Ecy/Animations/A_Ecy_Idle"))
    actor.set_editor_property("walk_animation", load("/Game/Aociety/Characters/Ecy/Animations/A_Ecy_Walk"))
    component = character_mesh_component(actor)
    component.set_skinned_asset_and_update(load("/Game/Aociety/Characters/Ecy/SK_Ecy"))
    component.set_animation_mode(unreal.AnimationMode.ANIMATION_SINGLE_NODE)
    component.set_animation(load("/Game/Aociety/Characters/Ecy/Animations/A_Ecy_Idle"))
    component.set_editor_property("relative_location", unreal.Vector(0.0, 0.0, -46.0))
    component.set_editor_property("relative_rotation", unreal.Rotator(0.0, -90.0, 0.0))
    component.set_editor_property("relative_scale3d", unreal.Vector(1.0, 1.0, 1.0))
    return actor


def spawn_dialogue_trigger(actor_subsystem, npc_id, location):
    trigger = actor_subsystem.spawn_actor_from_class(
        unreal.TriggerBox, unreal.Vector(*location), unreal.Rotator()
    )
    trigger.set_actor_label("%sDialogueTrigger_%s" % (PREFIX, npc_id))
    trigger.set_editor_property(
        "tags", [unreal.Name(DIALOGUE_TRIGGER_TAG), unreal.Name(npc_id)]
    )
    component = trigger.get_component_by_class(unreal.BoxComponent)
    component.set_box_extent(unreal.Vector(150.0, 150.0, 175.0), True)
    component.set_collision_enabled(unreal.CollisionEnabled.QUERY_ONLY)
    component.set_editor_property("generate_overlap_events", True)
    return trigger


def clear_prior_generation(actor_subsystem):
    generated = [
        actor
        for actor in actor_subsystem.get_all_level_actors()
        if actor.get_actor_label().startswith(PREFIX)
    ]
    if generated:
        actor_subsystem.destroy_actors(generated)
    return len(generated)


def build_house(actor_subsystem, house_index, anchor, yaw):
    """Compose a complete high-poly cabin from MagicTown authored components."""
    root = "/Game/MagicTown/HighPolyMeshes/SM_HP_House_%02d_" % house_index
    suffixes = (
        "Walls", "SlateTileRoof", "TimberSignFrames", "WarmWindowGlass",
        "WindowMullions", "BurgundyAwning", "PaintedShopFront",
        "PaintedHangingSign", "UnevenStoneFoundation",
        "CrookedPorchBracesAndOpenDoor", "OddCopperRoofPatches",
    )
    count = 0
    for suffix in suffixes:
        path = root + suffix
        asset = unreal.load_asset(path)
        if asset:
            spawn_mesh(
                actor_subsystem, asset, anchor, yaw, 1.0,
                "%sCabin_%02d_%s" % (PREFIX, house_index, suffix), True,
            )
            count += 1
    if not count:
        raise RuntimeError("No high-poly cabin meshes were found for %02d" % house_index)
    return count


level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
editor_world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
current_path = editor_world.get_path_name() if editor_world else ""
print("[AocietyGroveTown] current_editor_world=%s" % current_path)
if not current_path.startswith(TARGET_MAP + "."):
    if not level_subsystem.load_level(TARGET_MAP):
        raise RuntimeError("Could not load %s" % TARGET_MAP)

actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
removed = clear_prior_generation(actor_subsystem)
rng = random.Random(20260730)

# The authored MagicTown village forms the existing heart. These groves extend
# its north/east frontage into a connected playable town, rather than a flat
# asset showroom.
tree = load("/Game/MagicTown/PolyHaven/IslandTree01/island_tree_01_4k/StaticMeshes/island_tree_01_4k")
spruce = load("/Game/Modular_Rural_Cabin/Meshes/Foliage/SM_Pine_Tree_04")
flower = load("/Game/Modular_Rural_Cabin/Meshes/Foliage/Flower_Patch_1")
grass_short = load("/Game/Modular_Rural_Cabin/Meshes/Foliage/Grass_Patch_1")
grass_long = load("/Game/Modular_Rural_Cabin/Meshes/Foliage/Grass_Patch_Long")
shrub = load("/Game/Modular_Rural_Cabin/Meshes/Foliage/Shrubs_1")
bench = load("/Game/Modular_Rural_Cabin/Meshes/Props/Picnic_Table")
chair = load("/Game/Modular_Rural_Cabin/Meshes/Props/Rocking_Chair")
table = load("/Game/Modular_Rural_Cabin/Meshes/Props/Wooden_Table_Small")
road_sign = load("/Game/Modular_Rural_Cabin/Meshes/Props/Road_Sign")
lantern = load("/Game/MagicTown/HighPolyMeshes/SM_HP_WroughtIronLanternPost")

# New residential edge: two complete, high-poly cabins, a pocket garden, a
# lakeside/reading node and an outer trail. Original MagicTown interiors stay
# untouched and its eight authored houses remain available in the town heart.
house_count = 0
house_count += build_house(actor_subsystem, 3, (2050.0, 1880.0, 0.0), 18.0)
house_count += build_house(actor_subsystem, 6, (3050.0, 2950.0, 0.0), -35.0)

garden_centers = (
    (1680.0, 1540.0), (2350.0, 2200.0), (2860.0, 2500.0),
    (3400.0, 3340.0), (1100.0, 3100.0), (-900.0, 3100.0),
)
flora_count = 0
for center_index, (cx, cy) in enumerate(garden_centers):
    for patch_index in range(26):
        angle = math.tau * patch_index / 26.0 + rng.uniform(-0.10, 0.10)
        radius = rng.uniform(210.0, 600.0)
        mesh = flower if patch_index % 3 == 0 else (grass_long if patch_index % 3 == 1 else grass_short)
        spawn_mesh(
            actor_subsystem, mesh,
            (cx + math.cos(angle) * radius, cy + math.sin(angle) * radius, 4.0),
            rng.uniform(0.0, 360.0), rng.uniform(0.72, 1.28),
            "%sFlora_%02d_%02d" % (PREFIX, center_index, patch_index), False,
        )
        flora_count += 1
    for shrub_index in range(4):
        angle = math.tau * shrub_index / 4.0 + 0.42
        spawn_mesh(
            actor_subsystem, shrub,
            (cx + math.cos(angle) * 650.0, cy + math.sin(angle) * 650.0, 5.0),
            math.degrees(angle), rng.uniform(0.8, 1.2),
            "%sShrub_%02d_%02d" % (PREFIX, center_index, shrub_index), False,
        )
        flora_count += 1

# Dense forest rim visually closes the town while leaving the central walking
# corridor open. Mixed broadleaf/Pine assets avoid a repeated-tree silhouette.
forest_positions = []
for x in range(-3200, 4100, 650):
    forest_positions.extend([(x, -2550), (x, 3950)])
for y in range(-1900, 3650, 620):
    forest_positions.extend([(-3500, y), (3900, y)])
for index, (x, y) in enumerate(forest_positions):
    mesh = tree if index % 3 else spruce
    spawn_mesh(
        actor_subsystem, mesh,
        (x + rng.uniform(-90.0, 90.0), y + rng.uniform(-90.0, 90.0), 0.0),
        rng.uniform(0.0, 360.0), rng.uniform(0.82, 1.28),
        "%sForestRim_%03d" % (PREFIX, index), True,
    )

# Social nodes: flowers/benches make the route legible and later provide
# meaningful locations for resident schedules and dialogue events.
social_nodes = (
    (1480.0, 2050.0, 15.0, "GardenReading"),
    (2570.0, 2310.0, 15.0, "MeadowTable"),
    (3250.0, 2700.0, 15.0, "ForestLookout"),
)
for index, (x, y, z, name) in enumerate(social_nodes):
    spawn_mesh(actor_subsystem, bench, (x, y, z), 35.0 + index * 58.0, 1.0, "%s%s_Table" % (PREFIX, name))
    spawn_mesh(actor_subsystem, chair, (x + 135.0, y - 85.0, z), 110.0 + index * 34.0, 1.0, "%s%s_Chair" % (PREFIX, name))
    spawn_mesh(actor_subsystem, table, (x - 100.0, y + 85.0, z), 15.0 + index * 31.0, 1.0, "%s%s_SideTable" % (PREFIX, name))
    spawn_mesh(actor_subsystem, road_sign, (x - 175.0, y - 125.0, z), 0.0, 1.0, "%s%s_Sign" % (PREFIX, name))

lantern_points = (
    (1180.0, 1650.0), (1620.0, 1840.0), (2020.0, 2120.0),
    (2450.0, 2370.0), (2810.0, 2650.0), (3180.0, 2920.0),
    (3420.0, 3200.0), (720.0, 2760.0),
)
for index, (x, y) in enumerate(lantern_points):
    spawn_mesh(actor_subsystem, lantern, (x, y, 0.0), rng.uniform(-12.0, 12.0), 1.0, "%sLantern_%02d" % (PREFIX, index))
    spawn_light(actor_subsystem, (x, y, 300.0), 5200.0, 950.0, "%sWarmLight_%02d" % (PREFIX, index))

# New gameplay start and two residents are map-local; all game/hardware/AI
# code remains unchanged. Positions sit on MagicTown's authored terrain.
player_start = actor_subsystem.spawn_actor_from_class(
    unreal.PlayerStart, unreal.Vector(-420.0, -720.0, 110.0), unreal.Rotator(0.0, 34.0, 0.0)
)
player_start.set_actor_label("%sPlayerStart" % PREFIX)

npc_class = unreal.load_class(None, "/Script/Aociety.AocietyNPCCharacter")
if not npc_class:
    raise RuntimeError("AocietyNPCCharacter native class is unavailable")
npc_specs = (
    ("npc_01", "Linxi", (1320.0, 2000.0, 110.0), 165.0),
    ("npc_02", "Xiaocheng", (2580.0, 2290.0, 110.0), -12.0),
)
for npc_id, display_name, location, yaw in npc_specs:
    spawn_resident(actor_subsystem, npc_class, npc_id, display_name, location, yaw)
    spawn_dialogue_trigger(actor_subsystem, npc_id, location)

# Showcase cameras make the new map immediately inspectable without touching
# the old demo cameras.
camera_specs = (
    ("Entry", (-1650.0, -2050.0, 620.0), (0.0, 30.0, 0.0)),
    ("Grove", (920.0, 1100.0, 520.0), (0.0, 36.0, 0.0)),
    ("Lookout", (1950.0, 970.0, 820.0), (-8.0, 42.0, 0.0)),
)
for name, location, rotation in camera_specs:
    camera = actor_subsystem.spawn_actor_from_class(
        unreal.CineCameraActor, unreal.Vector(*location), unreal.Rotator(*rotation)
    )
    camera.set_actor_label("%sCamera_%s" % (PREFIX, name))

all_actors = actor_subsystem.get_all_level_actors()
npcs = [actor for actor in all_actors if RESIDENT_TAG in actor_tags(actor)]
triggers = [actor for actor in all_actors if DIALOGUE_TRIGGER_TAG in actor_tags(actor)]
starts = [actor for actor in all_actors if isinstance(actor, unreal.PlayerStart)]
if len(npcs) != 2 or len(triggers) != 2 or len(starts) != 1:
    raise RuntimeError(
        "Grove Town validation failed: npcs=%d triggers=%d player_starts=%d"
        % (len(npcs), len(triggers), len(starts))
    )
if {actor.get_editor_property("npc_id") for actor in npcs} != {"npc_01", "npc_02"}:
    raise RuntimeError("Grove Town resident identity validation failed")

level_subsystem.save_current_level()
print(
    "[AocietyGroveTown] map=%s prior_generated_removed=%d houses=%d "
    "flora=%d forest=%d lanterns=%d npcs=%d triggers=%d player_starts=%d"
    % (TARGET_MAP, removed, house_count, flora_count, len(forest_positions),
       len(lantern_points), len(npcs), len(triggers), len(starts))
)
