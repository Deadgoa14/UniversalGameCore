"""Map development files to a standalone project without copying build products."""
from pathlib import Path
root=Path(__file__).resolve().parents[1]
sample=root/'Examples/UniversalGameStarter'
ignore={'Intermediate','Binaries','Saved','DerivedDataCache','__pycache__','.vs','.git','.idea'}
def files(tree):
    for f in sorted(tree.rglob('*')):
        if f.is_file() and not ignore.intersection(f.relative_to(tree).parts) and f.suffix.lower() not in {'.key','.pem','.pfx','.p12','.pyc'}:
            yield f

def plugin_files(parent):
    for desc in sorted(parent.glob('*/*.uplugin')):
        yield desc,desc.relative_to(parent)
        for src in files(desc.parent/'Source'):
            if src.suffix not in {'.cpp','.cs','.h','.inl'}:
                raise ValueError(f'Unexpected plugin file: {src}')
            yield src,src.relative_to(parent)

def example_files(assets=True):
    yield sample/'UniversalGameStarter.uproject',Path('UniversalGameStarter.uproject')
    for name in ['Source','Tools','Config']+(['Content'] if assets else []):
        for f in files(sample/name):
            yield f,f.relative_to(sample)
    for base in [root,sample]:
        for f,rel in plugin_files(base/'Plugins'):
            yield f,Path('Plugins')/rel
    for f in files(root/'docs'):
        if 'superpowers' in f.parts: continue
        yield f,f.relative_to(root)
    for name in ['README.md','Tools/Verify.ps1','Tools/check.py','Tools/check_comments.py','Tools/sign_update.py','Tools/Bootstrap.ps1']:
        yield root/name,Path(name)
