import unreal


MAP_PATH = "/Game/Aociety/Maps/Aociety_ForestSnowTown"
BLUEPRINT_PATH = "/DynamicSkySystem/Blueprints/DynamicSky/BP_DynamicSky_New"
LABEL = "Aociety_NightSky_MilkyWay"
TAG = unreal.Name("AocietyNightSky")

level_subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
if not level_subsystem.load_level(MAP_PATH):
    raise RuntimeError("Could not load %s" % MAP_PATH)

for actor in actor_subsystem.get_all_level_actors():
    if actor.get_actor_label() == LABEL or TAG in actor.tags:
        actor_subsystem.destroy_actor(actor)

blueprint_class = unreal.EditorAssetLibrary.load_blueprint_class(BLUEPRINT_PATH)
if not blueprint_class:
    raise RuntimeError("Could not load %s" % BLUEPRINT_PATH)

sky = actor_subsystem.spawn_actor_from_class(
    blueprint_class, unreal.Vector(0.0, 0.0, 0.0), unreal.Rotator()
)
if not sky:
    raise RuntimeError("Could not spawn DynamicSkySystem actor")

sky.set_actor_label(LABEL)
sky.set_editor_property("tags", [TAG])
sky.set_editor_property("should_show_night_stars", True)
sky.set_editor_property("night_time_rayleigh_scattering", unreal.LinearColor(0.012, 0.008, 0.026, 1.0))
sky.set_editor_property("night_time_multi_scattering", 0.18)
sky.set_editor_property("moon_light_intensity", 0.18)
sky.set_editor_property("moon_billboard_brightness", 0.55)
sky.set_editor_property("sun_light_intensity", 0.0)

# The level already owns directional light, SkyLight, SkyAtmosphere and clouds.
# Keep only the plugin's animated sky sphere to avoid a second environment rig.
for property_name in ("sun_directional_light", "moon_directional_light", "sky_light", "sky_atmosphere", "volumetric_cloud"):
    component = sky.get_editor_property(property_name)
    if component:
        component.set_visibility(False, True)
        component.set_component_tick_enabled(False)

sky_sphere = sky.get_editor_property("sky_sphere")
sky_sphere.set_visibility(False, True)
level_subsystem.save_current_level()
unreal.log("[AocietyNightSky] installed %s using %s" % (LABEL, BLUEPRINT_PATH))
