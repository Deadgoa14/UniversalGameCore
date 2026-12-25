"""Produce a version-specific kit without serialized packages from another UE release."""
from pathlib import Path
import json, sys, zipfile, re
from distribution import sample, example_files
root = Path(__file__).resolve().parents[1]
project = json.loads((sample/'UniversalGameStarter.uproject').read_text(encoding='utf-8-sig'))
version = sys.argv[1] if len(sys.argv)>1 else project['EngineAssociation']
if version not in {'5.7','5.8','5.9'}:
    raise ValueError('Expected UE 5.7, 5.8 or 5.9')
out = root/'Releases'
out.mkdir(exist_ok=True)
project['EngineAssociation']=version
project.pop('AdditionalPluginDirectories',None)
filename=out/f'UniversalGameStarter-UE{version}-SourceKit.zip'
prefix='UniversalGameStarter/'
with zipfile.ZipFile(filename,'w',compression=zipfile.ZIP_DEFLATED) as z:
    z.writestr(prefix+'UniversalGameStarter.uproject', json.dumps(project,indent=2))
    z.writestr(prefix+'PortableEngine.txt',version)
    z.writestr(prefix+'Setup.cmd',(root/'Tools/Setup.cmd').read_text().replace('\n','\r\n'))
    for f,rel in example_files(assets=False):
        if f.suffix=='.uproject' or rel.as_posix()=='README.md': continue
        data=f.read_bytes()
        if f.name=='DefaultEngine.ini':
            data=re.sub(rb'(?m)^SecurityToken=.*$',b'',data)
        z.writestr(prefix+rel.as_posix(),data)
    z.write(root/'docs/跨版本使用.md',prefix+'README.md')
with zipfile.ZipFile(filename) as z:
    assert z.testzip() is None
    assert not any(n.endswith(('.uasset','.umap','.locres','.dll','.pdb')) for n in z.namelist())
print(filename)
