"""Approximate documentation coverage. Count C++ declarations/definitions, not comment lines."""
from pathlib import Path
import re
root=Path(__file__).resolve().parents[1]
example=root/'Examples/UniversalGameStarter'
if not example.is_dir(): example=root
plugin_roots={root/'Plugins',example/'Plugins',root/'Optional'}
roots=[example/'Source']+[src for folder in plugin_roots for src in folder.glob('*/Source')]
# Preprocessor-generated members, local lambdas and delegates are not hand-written API functions.
declaration=re.compile(r'^(?:class|struct)\s+(?:\w+_API\s+)?\w+\s*(?:[:{]|final|$)|^(?:(?:virtual|inline|static|explicit|constexpr|\w+_API|FORCEINLINE)\s+)*(?:(?:[\w:<>&*]+)\s+)?(?:\w+::)*([A-Za-z_]\w*)\s*\(')
ignored={'return','if','else','for','while','switch','check','ensure','static_assert','MoveTemp','TEXT','Super','sizeof'}
def measure(path):
    found=covered=0
    docs=block=False
    text=path.read_text(encoding='utf-8-sig')
    for line in text.splitlines():
        s=line.strip()
        if s.startswith("CORE_TEST("):
            found+=1
            covered+=int(docs)
            docs=False
            continue
        if "bool ID::RunTest(" in line: continue
        if s.startswith('/**'):
            docs=True
            block='*/' not in s
            continue
        if block:
            if '*/' in s: block=False
            continue
        if not s or s.startswith(('#','//','UFUNCTION(','UCLASS(','UINTERFACE(','USTRUCT(','template ')):continue
        indent=len(line)-len(line.lstrip())
        match=declaration.match(s)
        if match and indent<=4:
            name=match[1]
            is_function=name and name not in ignored and not name.isupper() and not name.startswith(('DECLARE_','UE_','IMPLEMENT_'))
            if is_function and (' ' not in s.split('(')[0] and '::' not in s.split('(')[0] and not (path.suffix=='.h' and name[0] in 'AUF')):
                is_function=False
            if is_function and path.suffix=='.cpp' and indent and '::' in s.split('(')[0] and ' ' not in s.split('(')[0]:
                is_function=False
            if is_function or not name:
                found+=1
                covered+=int(docs)
        docs=False
    return found,covered
failed=[]
total=annotated=files=0
for path in sorted(p for tree in roots for p in tree.rglob('*') if p.suffix in {'.cpp','.h'}):
    n,k=measure(path)
    if not n:continue
    files+=1
    total+=n
    annotated+=k
    print(f'{k:2}/{n:2} {k/n:5.0%} {path.relative_to(root)}')
    if k*4<n:failed.append(str(path.relative_to(root)))
print(f'{files} files, {annotated}/{total} declarations or definitions with documentation')
if failed: raise SystemExit('Below 25%: '+', '.join(failed))
