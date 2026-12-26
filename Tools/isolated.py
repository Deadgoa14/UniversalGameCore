"""Make disposable, source-only integration hosts. Never modify an existing checkout."""
import json, shutil, pathlib, sys, hashlib
root=pathlib.Path(__file__).resolve().parents[1]
if not sys.argv[1].isidentifier(): raise ValueError('Expected a new validation directory name')
out=root/'Saved'/'Validation'/sys.argv[1]
out.mkdir(parents=True,exist_ok=False)
def copy(src,dst):
    shutil.copytree(src,dst,ignore=shutil.ignore_patterns('Saved','Binaries','DerivedDataCache','Intermediate'))
def describe(file,obj):
    file.write_text(json.dumps(obj,indent=2),encoding='utf8')
def digest(folder):
    return {str(f.relative_to(folder)):hashlib.sha256(f.read_bytes()).hexdigest()
        for f in folder.rglob('*') if f.is_file() and not set(f.relative_to(folder).parts).intersection({'Binaries','Intermediate','Saved'})}
sample=root/'Examples/UniversalGameStarter'
project=json.loads((sample/'UniversalGameStarter.uproject').read_text(encoding='utf8'))
project.pop('AdditionalPluginDirectories',None)
pool='UniversalActorPool'
core='UniversalGameCore'
app='UniversalGameStarter'
for plugin in (pool,core,'BlankHost'):
    host=out/plugin
    source=root/'Plugins'/plugin
    if plugin=='BlankHost':
        from zipfile import ZipFile
        with ZipFile(root/'Releases/UniversalFramework-Source.zip') as z:
            z.extractall(host)
        # CommonUI requires this viewport for PIE input routing, even without menu assets.
        (host/'Config').mkdir()
        (host/'Config/DefaultEngine.ini').write_text('[/Script/Engine.Engine]\nGameViewportClientClassName=/Script/CommonUI.CommonGameViewportClient\n',encoding='utf8')
    else:
        copy(source,host/'Plugins'/plugin)
    (host/'Saved').mkdir()
    describe(host/'Saved/original.json',digest(host/'Plugins') if plugin=='BlankHost' else digest(source))
    if plugin==core:
        for dep in ['UniversalGameUI','UniversalGameData','UniversalAchievements','UniversalHotUpdate','UniversalGameEvents','UniversalInteraction','UniversalDialogue','UniversalQuest']:
            copy(root/'Plugins'/dep,host/'Plugins'/dep)
        copy(sample/'Tools/Tables',host/'Tools/Tables')
        for name in ['Source','Content','Config']: copy(sample/name,host/name)
        project['Plugins']=[p for p in project['Plugins'] if p['Name'] not in (pool,'StarterPoolDemo')]
        describe(host/(app+'.uproject'),project)
    else:
        name='PoolHost' if plugin==pool else 'BlankHost'
        enabled=[dict(Name=f.stem,Enabled=True) for f in sorted((host/'Plugins').glob('*/*.uplugin'))]
        assert enabled
        (host/'Content').mkdir()
        (host/'Source'/name).mkdir(parents=True)
        describe(host/(name+'.uproject'),dict(FileVersion=3,EngineAssociation=project['EngineAssociation'],Modules=[dict(Name=name,Type="Runtime")],Plugins=enabled))
        for t in ('','Editor'):
            filename=app+t+'.Target.cs'
            txt=(sample/'Source'/filename).read_text(encoding='utf8').replace(app,name).replace('ExtraModuleNames.Add("StarterTools");','')
            (host/'Source'/filename.replace(app,name)).write_text(txt,encoding='utf8')
        (host/'Source'/name/(name+'.Build.cs')).write_text(('using UnrealBuildTool; public class PoolHost : ModuleRules { public PoolHost(ReadOnlyTargetRules t) : base(t) { PublicDependencyModuleNames.AddRange(new[] {"Core","CoreUObject","Engine"}); } }').replace('PoolHost',name))
        (host/'Source'/name/(name+'.cpp')).write_text(('#include "Modules/ModuleManager.h"\nIMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl,PoolHost,"PoolHost");\n').replace('PoolHost',name))
print(out)
