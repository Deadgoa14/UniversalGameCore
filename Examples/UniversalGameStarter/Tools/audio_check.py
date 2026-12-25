import unreal as u
for name,group in [('Ambience','BGM'),('Pickup','SFX')]:
    asset=u.load_object(None,'/Game/UniversalGameStarter/Audio/'+name+'.'+name)
    c=u.load_object(None,'/Game/UniversalGameStarter/Framework/Audio/SC_UGC_'+group+'.SC_UGC_'+group)
    assert asset and c
    asset.set_editor_property('sound_class_object',c)
    asset.set_editor_property('looping',group=='BGM')
    if group=='BGM':
        asset.set_editor_property('virtualization_mode',u.VirtualizationMode.PLAY_WHEN_SILENT)
    assert u.EditorAssetLibrary.save_loaded_asset(asset,False)
    print('Route',asset.get_name(),asset.get_editor_property('sound_class_object'))
