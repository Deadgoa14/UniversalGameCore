"""Build the single-file Windows installer using the SDK compiler and .NET Framework 4.8."""
import hashlib, json, os, pathlib, re, subprocess, zipfile, sys
from pathlib import Path
here = Path(__file__).resolve().parent
root = here.parent
sys.path.insert(0,str(root/'Tools'))
from distribution import plugin_files, sample, files
out = root/'Releases'
work = root/'Saved/InstallerBuild'
for folder in (out,work): folder.mkdir(exist_ok=True,parents=True)
assert json.loads((sample/'UniversalGameStarter.uproject').read_text())['EngineAssociation']=='5.9'
payload={'Defaults/UpgradeHashes':(here/'v1.0-files.json').read_bytes()}
for f,rel in plugin_files(root/'Plugins'):
    payload['Plugins/'+rel.as_posix()]=f.read_bytes()
for folder in ['Content/UniversalGameStarter/Framework','Content/Localization/UGCore','Config/Localization']:
    for f in files(sample/folder):
        key=f.relative_to(sample).as_posix()
        data=f.read_bytes()
        if f.suffix=='.ini': data=data.replace(b'Content/UniversalGameStarter/*',b'Content/UniversalGameStarter/Framework/*')
        payload[key]=data
for file in ['Maps/L_MainMenu.umap','Audio/Pickup.uasset']:
    key='Content/UniversalGameStarter/'+file
    payload[key]=(sample/key).read_bytes()
ini=(sample/'Config/DefaultGame.ini').read_text(encoding='utf-8-sig')
for name in ['UIStrings','UserMix','MasterClass','MusicClass','EffectsClass','SFXPreview','MenuContext','AcceptAction','CancelAction','Pages','MainMenu']:
    value=re.search(r'^'+name+'=(.+)$',ini,re.M)[1]
    for asset in re.findall(r'/Game/[\w/]+',value):
        assert 'Content/'+asset[6:]+('.umap' if name=='MainMenu' else '.uasset') in payload,asset
    payload['Defaults/'+name]=value.encode()
target=re.search(r'^\+GameTargetsSettings=(.+)$',(sample/'Config/DefaultEditor.ini').read_text(),re.M)[1]
payload['Defaults/Target']=target.replace('Content/UniversalGameStarter/*','Content/UniversalGameStarter/Framework/*').encode()
for name in ['UniversalGameCore','UniversalGameUI','UniversalActorPool','UniversalGameData','UniversalAchievements','UniversalHotUpdate','UniversalGameEvents','UniversalInteraction','UniversalDialogue','UniversalQuest']:
    desc=json.loads(payload[f'Plugins/{name}/{name}.uplugin'])
    for mod in desc['Modules']:
        m=mod['Name']
        assert f'Plugins/{name}/Source/{m}/{m}.Build.cs' in payload
with zipfile.ZipFile(work/'payload.zip','w',compression=zipfile.ZIP_DEFLATED) as z:
    for name,data in sorted(payload.items()):
        # Stable timestamps make repeated builds of the same sources comparable.
        z.writestr(zipfile.ZipInfo(name),data,compress_type=zipfile.ZIP_DEFLATED)
hashes={name:hashlib.sha256(data).hexdigest() for name,data in payload.items()}
(work/'manifest.json').write_text(json.dumps(hashes,sort_keys=True),encoding='utf8')
sdk=subprocess.check_output(['dotnet','--list-sdks'],text=True).strip().splitlines()[-1]
compiler=Path(sdk.split('[')[1][:-1])/sdk.split()[0]/'Roslyn/bincore/csc.dll'
ref=Path(os.environ['ProgramFiles(x86)'])/'Reference Assemblies/Microsoft/Framework/.NETFramework/v4.8'
libs='mscorlib System System.Core System.Web.Extensions System.IO.Compression System.Xaml System.Xml WindowsBase PresentationCore PresentationFramework System.Management System.Windows.Forms System.Drawing'.split()
exe=out/'UniversalGameInstaller.exe'
subprocess.run(['dotnet',compiler,'/nologo','/nostdlib','/target:winexe','/platform:x64','/optimize+','/utf8output','/deterministic','/out:'+str(exe),
    *['/reference:'+str(ref/(n+'.dll')) for n in libs],
    '/win32manifest:'+str(here/'app.manifest'),'/resource:'+str(work/'payload.zip')+',payload','/resource:'+str(work/'manifest.json')+',hashes',
    '/resource:'+str(here/'Main.xaml')+',view',*sorted(here.glob('*.cs'))],check=True)
print(exe,len(payload),'resources',exe.stat().st_size,'bytes')
