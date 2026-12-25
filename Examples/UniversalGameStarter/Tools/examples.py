"""Build independent pool examples and tune the sample arena's lighting."""
import unreal as u
levels=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
tools=u.AssetToolsHelpers.get_asset_tools()
assets=u.get_editor_subsystem(u.EditorAssetSubsystem)
levels.load_level('/Game/UniversalGameStarter/Maps/L_Playground')
for a in actors.get_all_level_actors():
    if isinstance(a,u.PointLight):
        a.light_component.set_intensity(78)
levels.save_current_level()
root='/Game/UniversalGameStarter/Pool/'
for name,parent in [('Projectile','Projectile'),('Effect','Effect'),('DamageNumber','Number')]:
    bp_name='BP_Pooled'+name
    if not assets.does_asset_exist(root+bp_name):
        f=u.BlueprintFactory()
        f.set_editor_property('parent_class',u.load_class(None,'/Script/StarterPoolDemo.UAP'+parent))
        bp=tools.create_asset(bp_name,root[:-1],u.Blueprint,f)
        u.BlueprintEditorLibrary.compile_blueprint(bp)
        assets.save_loaded_asset(bp)
if not assets.does_asset_exist(root+'L_PoolDemo'):
    assert levels.new_level(root+'L_PoolDemo')
    settings=u.get_editor_subsystem(u.UnrealEditorSubsystem).get_editor_world().get_world_settings()
    settings.set_editor_property('default_game_mode',u.GameModeBase.static_class())
    actors.spawn_actor_from_class(u.PlayerStart,u.Vector(0,-500,50),u.Rotator())
    light=actors.spawn_actor_from_class(u.DirectionalLight,u.Vector(0,0,400),u.Rotator(0,-45,-90))
    light.light_component.set_mobility(u.ComponentMobility.MOVABLE)
    light.light_component.set_intensity(4)
    actors.spawn_actor_from_class(u.load_class(None,'/Script/StarterPoolDemo.UAPDemo'),u.Vector(0,0,305),u.Rotator(0,0,90))
    assert levels.save_current_level()
print('Demo level ready')
