"""在独立临时工程中执行检查与失败回滚。--build 额外编译最小 C++ 工程。"""
import os, subprocess, sys, json, uuid, hashlib, shutil
from pathlib import Path
root=Path(__file__).resolve().parents[1]
exe=root/'Releases/UniversalGameInstaller.exe'
run=root/'Saved/InstallerTests'/uuid.uuid4().hex[:7]
run.mkdir(parents=True)
if (root/'Saved/UE59SDK').is_dir():os.environ.setdefault('UE_SDKS_ROOT',str(root/'Saved/UE59SDK'))
def invoke(project,*args,expect='',install=False):
    proc=subprocess.Popen([exe,'--install' if install else '--check',project,*args])
    result=proc.wait(timeout=900)
    log=(Path(os.environ['TEMP'])/f'UniversalGameInstaller-{proc.pid}.log').read_text(encoding='utf-8-sig')
    (run/f'{proc.pid}.txt').write_text(log,encoding='utf8')
    assert result==(1 if expect.startswith('[') else 0) and expect in log,log[-1500:]
    print('PASS',project.name,expect,flush=True)
    return log
def create(name,version='5.9',cpp=False):
    folder=run/name
    (folder/'Content').mkdir(parents=True)
    (folder/'Config').mkdir()
    project=folder/(name+'.uproject')
    data=dict(FileVersion=3,EngineAssociation=version,Description='保留测试',Plugins=[dict(Name='AllToolsets',Enabled=False),dict(Name='Metasound',Enabled=False)])
    if cpp:
        data['Modules']=[dict(Name=name,Type='Runtime',LoadingPhase='Default')]
        source=folder/'Source'/name
        source.mkdir(parents=True)
        for suffix in ['','Editor']:
            file=f'UniversalGameStarter{suffix}.Target.cs'
            target=(root/'Examples/UniversalGameStarter/Source'/file).read_text(encoding='utf8')
            (folder/'Source'/file.replace('UniversalGameStarter',name)).write_text(target.replace('UniversalGameStarter',name).replace('ExtraModuleNames.Add("StarterTools");',''),encoding='utf8')
        (source/(name+'.Build.cs')).write_text('using UnrealBuildTool; public class '+name+' : ModuleRules { public '+name+'(ReadOnlyTargetRules Target) : base(Target) { PublicDependencyModuleNames.AddRange(new[] {"Core","CoreUObject","Engine"}); } }')
        (source/(name+'.cpp')).write_text('#include "Modules/ModuleManager.h"\nIMPLEMENT_PRIMARY_GAME_MODULE(FDefaultGameModuleImpl,'+name+',"'+name+'");\n')
    project.write_text(json.dumps(data,ensure_ascii=False),encoding='utf8')
    (folder/'Config/DefaultGame.ini').write_text('[Keep]\nMyOption=7\n',encoding='utf8')
    return project
def snapshot(project):
    return {p.relative_to(project.parent):hashlib.sha256(p.read_bytes()).digest() for p in project.parent.rglob('*') if p.is_file() and not set(p.relative_to(project.parent).parts)&{'Saved','Intermediate','Binaries'}}
invoke(run/'Missing.uproject',expect='[P01]')
invoke(create('Old','5.8'),expect='[V01]')
bp=create('Blueprint')
original=snapshot(bp)
invoke(bp,'--engine='+str(run),expect='[V03]')
invoke(bp,'--components=UniversalHotUpdate',expect='UniversalGameData')
for name in ['UniversalQuest','UniversalDialogue','UniversalInteraction']:
    log=invoke(bp,'--components='+name,expect='UniversalGameEvents')
    assert all(other not in log for other in ['UniversalQuest','UniversalDialogue','UniversalInteraction'] if other!=name)
invoke(bp,'--components=all','--menu',expect='检查通过')
assert original==snapshot(bp)
bad=bp.parent/'Config/DefaultEngine.ini'
bad.write_text('[/Script/Engine.Engine]\nGameViewportClientClassName=/Script/Other.MyViewport')
invoke(bp,'--components=UniversalGameUI',expect='[I01]')
broken=create('Incomplete',cpp=True)
(broken.parent/'Source/Incomplete/Incomplete.Build.cs').unlink()
invoke(broken,expect='[C05]')
conflict=create('Conflict')
path=conflict.parent/'Plugins/UniversalGameCore/UniversalGameCore.uplugin'
path.parent.mkdir(parents=True)
path.write_text('{}')
invoke(conflict,install=True,expect='[F05]')
assert path.read_text()=='{}'
fail=create('Rollback',cpp=True)
(fail.parent/'Source/RollbackEditor.Target.cs').write_text('invalid compilation fixture')
before=snapshot(fail)
invoke(fail,install=True,expect='[B01]')
assert before==snapshot(fail)
if '--build' in sys.argv:
    host=create('Willow',cpp=True)
    args=['--components=UniversalHotUpdate']
    invoke(host,*args,install=True,expect='安装完成')
    invoke(host,*args,expect='0 个文件变更')
    assert {p.name for p in (host.parent/'Plugins').iterdir()}=={'UniversalGameCore','UniversalHotUpdate','UniversalGameData'}
    assert 'MyOption=7' in (host.parent/'Config/DefaultGame.ini').read_text()
    assert 'UniversalGameData' in (host.parent/'Source/Willow/Willow.Build.cs').read_text()
print('All checks passed',run)
