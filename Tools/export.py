"""Export only authored source, never user saves, intermediate files or local settings."""
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
import hashlib
import re
import sys, json
from distribution import sample, plugin_files, example_files

root=Path(__file__).resolve().parents[1]
out=root/'Releases'
out.mkdir(exist_ok=True)
def pack(name, pairs):
    path=out/(name+'.zip')
    with ZipFile(path,'w',compression=ZIP_DEFLATED,compresslevel=5) as archive:
        for file,rel in pairs:
            if file.suffix=='.uproject':
                desc=json.loads(file.read_text(encoding='utf-8-sig'))
                desc.pop('AdditionalPluginDirectories',None)
                archive.writestr(rel.as_posix(),json.dumps(desc,indent=2))
            elif file.name=='DefaultEngine.ini':
                archive.writestr(rel.as_posix(),re.sub(rb'(?m)^SecurityToken=.*$',b'',file.read_bytes()))
            else:
                archive.write(file,rel)
    with ZipFile(path) as check:
        assert check.testzip() is None
    print(path.name,path.stat().st_size)
plugins=list(plugin_files(root/'Plugins'))
pack('UniversalFramework-Source',[(f,Path('Plugins')/rel) for f,rel in plugins])
for folder in sorted((root/'Plugins').glob('*/*.uplugin')):
    name=folder.stem
    pack(name,[(f,rel) for f,rel in plugins if rel.parts[0]==name])
pack('UniversalGameMVVM-Optional',list(plugin_files(root/'Optional')))
pack('UniversalGameStarter-Source',[(f,Path('UniversalGameStarter')/rel) for f,rel in example_files()])
if '--installer' in sys.argv:
    import subprocess
    subprocess.run([sys.executable,root/'Installer/build.py'],check=True)
    pack('UniversalGameInstaller-Win64',[(out/'UniversalGameInstaller.exe',Path('UniversalGameInstaller.exe')),
                                      (root/'docs/安装器.md',Path('安装说明.md'))])
if '--windows' in sys.argv:
    stage=sample/'Saved/StagedBuilds/Windows'
    assert (stage/'UniversalGameStarter.exe').exists()
    pack('UniversalGameStarter-Win64',[(f,Path('UniversalGameStarter')/f.relative_to(stage)) for f in stage.rglob('*') if f.is_file() and f.suffix not in ['.pdb','.map'] and not f.name.startswith('Manifest_') and 'Saved' not in f.relative_to(stage).parts])
with (out/'SHA256.txt').open('w',encoding='utf8') as fp:
    for path in sorted([*out.glob('*.zip'),*out.glob('UniversalGameInstaller.exe')]):
        with path.open('rb') as src:
            fp.write(hashlib.file_digest(src,'sha256').hexdigest()+'  '+path.name+'\n')
