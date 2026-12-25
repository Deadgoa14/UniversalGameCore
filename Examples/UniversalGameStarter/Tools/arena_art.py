"""Material assets for the starter map only. Does not touch plugin content."""
import unreal as u
assets=u.get_editor_subsystem(u.EditorAssetSubsystem)
levels=u.get_editor_subsystem(u.LevelEditorSubsystem)
actors=u.get_editor_subsystem(u.EditorActorSubsystem)
materials=u.MaterialEditingLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
art='/Game/UniversalGameStarter/Art'
def material(name,tint,glow=None):
    path=art+'/'+name
    if assets.does_asset_exist(path): return assets.load_asset(path)
    mat=tools.create_asset(name,art,u.Material,u.MaterialFactoryNew())
    def color(rgb,prop,y):
        node=materials.create_material_expression(mat,u.MaterialExpressionConstant3Vector,-450,y)
        node.set_editor_property('constant',u.LinearColor(*rgb,1))
        materials.connect_material_property(node,'',prop)
    color(tint,u.MaterialProperty.MP_BASE_COLOR,0)
    if glow: color(glow,u.MaterialProperty.MP_EMISSIVE_COLOR,280)
    u.StarterAssets.finalize_new_material(mat)
    assert assets.save_loaded_asset(mat), path
    return mat
tile=material('M_Slate',(.045,.09,.115),(.003,.009,.013))
pillar=material('M_Edge',(.036,.07,.085),(.01,.028,.031))
jewel=material('M_Crystal',(.13,.92,.72),(.01,.25,.22))
material('M_Player',(.87,.64,.25),(.18,.09,.026))
levels.load_level('/Game/UniversalGameStarter/Maps/L_Playground')
for a in actors.get_all_level_actors():
    if not isinstance(a,u.StaticMeshActor): continue
    label=a.get_actor_label()
    if label.startswith('Tile'): a.static_mesh_component.set_material(0,tile)
    if label.startswith('Pillar'): a.static_mesh_component.set_material(0,pillar)
    if label.startswith('Crystal'):
        a.static_mesh_component.set_material(0,jewel)
        a.set_actor_rotation(u.Rotator(roll=45,pitch=35.264,yaw=25),False)
        a.set_actor_scale3d(u.Vector(.86,.86,.86))
assert levels.save_current_level()
print('Arena materials ready')
