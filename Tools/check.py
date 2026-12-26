"""Run from project root. Verify distributable files without loading an editor."""
import json, pathlib, sys
root = pathlib.Path(__file__).resolve().parents[1]
example = root/'Examples/UniversalGameStarter'
if not example.is_dir(): example = root
missing = []
def expect(path, base=example):
    if not (base / path).is_file():
        missing.append(path)
        return False
    return True
for name in ['UniversalGameCore','UniversalGameUI','UniversalActorPool','UniversalGameData','UniversalAchievements','UniversalHotUpdate','UniversalGameEvents','UniversalInteraction','UniversalDialogue','UniversalQuest']:
    path = f'Plugins/{name}/{name}.uplugin'
    if expect(path,root):
        desc=json.loads((root/path).read_text(encoding='utf-8-sig'))
        assert not desc.get('CanContainContent')
        assert not (root/'Plugins'/name/'Content').exists()
        for src in (root/'Plugins'/name/'Source').rglob('*'):
            if src.is_file():
                assert src.suffix in {'.cpp','.h','.cs','.inl'},src
                for token in ('/UniversalGameCore/', '/UniversalActorPool/', '/Game/', 'UniversalGameStarter','StarterPoolDemo'):
                    assert token not in src.read_text(encoding='utf-8-sig'),(src,token)
        assert {(m['Name'],m['Type']) for m in desc['Modules']}=={(name,'Runtime'),(name+'Editor','Editor')},name
        for mod in desc['Modules']:
            file=root/'Plugins'/name/'Source'/mod['Name']/(mod['Name']+'.Build.cs')
            assert file.exists()
            rules=file.read_text(encoding='utf8')
            if mod['Type']=='Runtime':
                assert not any(dep in rules for dep in ('UnrealEd','PropertyEditor','ToolMenus','EditorFramework',name+'Editor')),file
                assert not list(file.parent.rglob('EditorLanguageTests.cpp'))
            else: assert '"'+name+'"' in rules,file
            if name=='UniversalGameCore': assert 'CommonUI' not in file.read_text(encoding='utf8')
if expect('UniversalGameStarter.uproject'):
    project=json.loads((example/'UniversalGameStarter.uproject').read_text(encoding='utf-8-sig'))
    if example!=root:
        assert (root/'Plugins').resolve() in [(example/d).resolve() for d in project.get('AdditionalPluginDirectories',[])]
        assert not any((example/'Plugins'/p.parent.name).exists() for p in (root/'Plugins').glob('*/*.uplugin'))
    else:
        assert not project.get('AdditionalPluginDirectories')
    for desc in [example/'UniversalGameStarter.uproject',root/'Plugins/UniversalGameCore/UniversalGameCore.uplugin']:
        assert 'ModelViewViewModel' not in desc.read_text(encoding='utf-8-sig'), f'Mandatory MVVM in {desc}'
    for tree in [example/'Source',root/'Plugins/UniversalGameCore/Source',root/'Plugins/UniversalGameUI/Source']:
        for f in tree.rglob('*'):
            if f.suffix in ['.cs','.cpp','.h']:
                contents=f.read_text(encoding='utf-8-sig')
                for token in ('ModelViewViewModel','UMVVMViewModelBase','UE_MVVM_', 'FieldNotification', 'Unreal5_8', 'BuildSettingsVersion.V7'):
                    assert token not in contents, f'{token} dependency in {f}'
if '--bootstrap' not in sys.argv:
    for path in ['Maps/L_MainMenu.umap','Maps/L_Playground.umap','Input/IMC_Gameplay.uasset','Data/DT_Balance.uasset','Data/DT_Achievements.uasset','Updates/demo.json','Story/Q_Beacon.uasset','Story/D_Keeper.uasset','Story/DA_Keeper.uasset','Story/ST_Keeper.uasset']:
        expect('Content/UniversalGameStarter/'+path)
    for path in ['Text/ST_UGC_UI','Audio/SM_UGC_User','UI/WBP_UGC_MainMenu','UI/WBP_UGC_Settings']:
        expect('Content/UniversalGameStarter/Framework/'+path+'.uasset')
    for culture in ['en','zh-Hans']:
        expect('Content/Localization/UGCore/'+culture+'/UGCore.locres')
    expect('Content/UniversalGameStarter/Pool/L_PoolDemo.umap')
if '--archives' in sys.argv:
    from zipfile import ZipFile
    from distribution import plugin_files
    out=root/'Releases'
    expected={rel.as_posix():src.read_bytes() for src,rel in plugin_files(root/'Plugins')}
    def verify_zip(name,prefix,items,only_sources=True):
        with ZipFile(out/(name+'.zip')) as z:
            names=z.namelist()
            assert len(names)==len(set(names)),name
            if only_sources: assert set(names)=={prefix+k for k in items},name
            for key,data in items.items(): assert z.read(prefix+key)==data,key
            if not only_sources:
                base='UniversalGameStarter/'
                project=json.loads(z.read(base+'UniversalGameStarter.uproject'))
                assert project['EngineAssociation']==json.loads((example/'UniversalGameStarter.uproject').read_text(encoding='utf-8-sig'))['EngineAssociation']
                assert 'AdditionalPluginDirectories' not in project
                assert all(base+'Plugins/'+p['Name']+'/'+p['Name']+'.uplugin' in names
                           for p in project['Plugins'] if p['Name'].startswith(('Universal','Starter')))
                assert b'SecurityToken=' not in z.read(base+'Config/DefaultEngine.ini')
                for asset in (example/'Content').rglob('*'):
                    if asset.is_file():
                        assert z.read(base+asset.relative_to(example).as_posix())==asset.read_bytes(),asset
    verify_zip('UniversalFramework-Source','Plugins/',expected)
    for name in {k.split('/')[0] for k in expected}:
        verify_zip(name,'',{k:v for k,v in expected.items() if k.startswith(name+'/')})
    verify_zip('UniversalGameStarter-Source','UniversalGameStarter/Plugins/',expected,False)
if missing: sys.exit('Missing: '+', '.join(missing))
print('Distribution checks passed')
