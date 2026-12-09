import math
import random

import unreal


MAP_PATH = "/Game/Aociety/Maps/Aociety_ForestSnowTown"
PREFIX = "Aociety_ArtPass_"

TOWN_CENTERS = (
    (-1000.0, -500.0, 200.0),
    (850.0, 1000.0, 50.0),
    (-2900.0, -650.0, 65.0),
    (-2250.0, 1950.0, -10.0),
    (-550.0, -3000.0, 0.0),
    (-550.0, 3000.0, -10.0),
)

FURNITURE_LAYOUT = (
    ("/Game/Modular_Rural_Cabin/Meshes/Props/Old_Sofa", (-180.0, -245.0, 2.0), 0.0, 1.0),
    ("/Game/Modular_Rural_Cabin/Meshes/Props/Wooden_Table_Small", (95.0, 55.0, 2.0), 15.0, 1.0),
    ("/Game/Modular_Rural_Cabin/Meshes/Props/Rocking_Chair", (225.0, 90.0, 2.0), 195.0, 1.0),
    ("/Game/Modular_Rural_Cabin/Meshes/Props/Refrigerator_Old", (-285.0, 235.0, 2.0), 90.0, 1.0),
    ("/Game/Modular_Rural_Cabin/Meshes/Props/Wooden_Crate", (290.0, -205.0, 2.0), -12.0, 0.82),
)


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
        return None
    actor.set_actor_label(label)
    actor.set_actor_scale3d(unreal.Vector(scale, scale, scale))
    component = actor.get_component_by_class(unreal.StaticMeshComponent)
    component.set_static_mesh(mesh)
    component.set_editor_property("receives_decals", False)
    if not collision:
        component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    return actor


level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if not level_subsystem.load_level(MAP_PATH):
    raise RuntimeError("Could not load %s" % MAP_PATH)

old_actors = [
    actor
    for actor in actor_subsystem.get_all_level_actors()
    if actor.get_actor_label().startswith(PREFIX)
]
if old_actors:
    actor_subsystem.destroy_actors(old_actors)

furniture_assets = [(load(path), offset, yaw, scale) for path, offset, yaw, scale in FURNITURE_LAYOUT]
flower = load("/Game/Modular_Rural_Cabin/Meshes/Foliage/Flower_Patch_1")
grass_short = load("/Game/Modular_Rural_Cabin/Meshes/Foliage/Grass_Patch_1")
grass_long = load("/Game/Modular_Rural_Cabin/Meshes/Foliage/Grass_Patch_Long")
shrub = load("/Game/Modular_Rural_Cabin/Meshes/Foliage/Shrubs_1_Single")

furniture_count = 0
flower_count = 0
rng = random.Random(20260721)

for town_index, center in enumerate(TOWN_CENTERS):
    layout_yaw = 0.0 if town_index % 2 == 0 else 180.0
    radians = math.radians(layout_yaw)
    cos_yaw = math.cos(radians)
    sin_yaw = math.sin(radians)
    for item_index, (mesh, offset, yaw, scale) in enumerate(furniture_assets):
        ox = offset[0] * cos_yaw - offset[1] * sin_yaw
        oy = offset[0] * sin_yaw + offset[1] * cos_yaw
        actor = spawn_mesh(
            actor_subsystem,
            mesh,
            (center[0] + ox, center[1] + oy, center[2] + offset[2]),
            yaw + layout_yaw,
            scale,
            "%sFurniture_%02d_%02d" % (PREFIX, town_index, item_index),
        )
        furniture_count += 1 if actor else 0
    for patch_index in range(14):
        angle = (math.tau * patch_index / 14.0) + rng.uniform(-0.16, 0.16)
        radius = rng.uniform(590.0, 840.0)
        location = (
            center[0] + math.cos(angle) * radius,
            center[1] + math.sin(angle) * radius,
            center[2] + rng.uniform(3.0, 12.0),
        )
        mesh = flower if patch_index % 2 == 0 else (grass_long if patch_index % 3 == 0 else grass_short)
        scale = rng.uniform(0.75, 1.35) if mesh == flower else rng.uniform(0.85, 1.5)
        actor = spawn_mesh(
            actor_subsystem,
            mesh,
            location,
            rng.uniform(0.0, 360.0),
            scale,
            "%sFlowerBed_%02d_%02d" % (PREFIX, town_index, patch_index),
            collision=False,
        )
        flower_count += 1 if actor else 0

    for shrub_index in range(3):
        angle = math.tau * shrub_index / 3.0 + 0.45
        radius = 770.0
        spawn_mesh(
            actor_subsystem,
            shrub,
            (
                center[0] + math.cos(angle) * radius,
                center[1] + math.sin(angle) * radius,
                center[2] + 5.0,
            ),
            math.degrees(angle) + 90.0,
            rng.uniform(0.8, 1.15),
            "%sShrub_%02d_%02d" % (PREFIX, town_index, shrub_index),
            collision=False,
        )

level_subsystem.save_current_level()
print(
    "[AocietyArtPass] furniture=%d flower_grass_patches=%d"
    % (furniture_count, flower_count)
)
