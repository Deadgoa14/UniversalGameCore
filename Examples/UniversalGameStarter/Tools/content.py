"""Non-overwriting starter assets. Run only on the starter host with editor scripting enabled."""
import unreal as u
from pathlib import Path
tools=u.AssetToolsHelpers.get_asset_tools()
assets=u.get_editor_subsystem(u.EditorAssetSubsystem)
levels=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
game='/Game/UniversalGameStarter/'
core='/Game/UniversalGameStarter/Framework/'
root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
def has(p): return assets.does_asset_exist(p)
def sound(name,group):
    dst=game+'Audio'
    p=dst+'/'+name
    if not has(p):
        task=u.AssetImportTask()
        for k,v in dict(automated=True,filename=str(root/'Saved'/(name+'.wav')),destination_path=dst,save=True).items(): task.set_editor_property(k,v)
        tools.import_asset_tasks([task])
        asset=assets.load_asset(p)
        asset.set_editor_property('sound_class_object',u.load_object(None,core+'Audio/SC_UGC_'+group+'.SC_UGC_'+group))
        asset.set_editor_property('looping',group=='BGM')
        if group=='BGM':
            asset.set_editor_property('virtualization_mode',u.VirtualizationMode.PLAY_WHEN_SILENT)
        assets.save_loaded_asset(asset)
sound('Ambience','BGM')
sound('Pickup','SFX')
for page in ('MainMenu','Settings','Pause','Slots','Confirm','HUD'):
    name='WBP_UGC_'+page
    if has(core+'UI/'+name): continue
    factory=u.WidgetBlueprintFactory()
    factory.set_editor_property('parent_class',u.load_class(None,'/Script/UniversalGameUI.UGCPage'))
    bp=tools.create_asset(name,core+'UI',u.WidgetBlueprint,factory)
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    assets.save_loaded_asset(bp)
def spawn(cls,pos,rot=(0,0,0)):
    return actors.spawn_actor_from_class(cls,u.Vector(*pos),u.Rotator(*rot))
def mesh(name,shape,pos,scale,rot=(0,0,0)):
    a=spawn(u.StaticMeshActor,pos,rot)
    a.set_actor_label(name)
    c=a.static_mesh_component
    c.set_static_mesh(assets.load_asset('/Engine/BasicShapes/'+shape))
    a.set_actor_scale3d(u.Vector(*scale))
    return a
def light(pos,color,radius):
    a=spawn(u.PointLight,pos)
    c=a.light_component
    c.set_mobility(u.ComponentMobility.MOVABLE)
    c.set_light_color(u.LinearColor(*color,1))
    c.set_intensity(85)
    c.set_editor_property('attenuation_radius',radius)
for name in ('L_MainMenu','L_Playground'):
    path=game+'Maps/'+name
    if has(path): continue
    assert levels.new_level(path)
    spawn(u.PlayerStart,(-320,0,54))
    if name=='L_Playground':
        key=spawn(u.DirectionalLight,(0,0,500),(0,-57,-35))
        key.light_component.set_mobility(u.ComponentMobility.MOVABLE)
        key.light_component.set_intensity(2.0)
        for i in range(-4,5):
            for j in range(-4,5):
                mesh(f'Tile {i} {j}','Cube',(i*200,j*200,-30),(1.975,1.975,.6))
        crystal=mesh('Crystal 01','Cube',(130,0,115),(.72,.72,1.4),(45,35,15))
        crystal.set_editor_property('tags',['Crystal_01'])
        light((130,0,210),(.02,.93,1),480)
        light((-365,0,235),(.21,.39,1),730)
        for i in (-1,1):
            for j in range(-4,5,2):
                mesh('Pillar','Cylinder',(i*905,j*205,80),(.55,.55,1.6))
                mesh('Pillar','Cylinder',(j*205,i*905,80),(.55,.55,1.6))
    assert levels.save_current_level()
print('Starter content finished')
