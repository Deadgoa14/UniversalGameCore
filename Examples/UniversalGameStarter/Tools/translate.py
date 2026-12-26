"""Seed zh-Hans from UI.tsv after Export. Preserve other translators' entries."""
from pathlib import Path
import json, re
root=Path(__file__).resolve().parents[1]
rows=[line.split('\t') for line in (root/'Tools/UI.tsv').read_text(encoding='utf-8-sig').splitlines()]
rows += [line.split('\t') for line in (root/'Tools/Story.tsv').read_text(encoding='utf-8-sig').splitlines()]
po=root/'Content/Localization/UGCore/zh-Hans/UGCore.po'
text=po.read_text(encoding='utf-8-sig')
for key,source,translated in rows:
    assert sorted(re.findall(r'{\d+}',source))==sorted(re.findall(r'{\d+}',translated))
    item='msgid '+json.dumps(source,ensure_ascii=False)+'\nmsgstr '
    if item not in text: raise ValueError(f'Missing source {key}')
    text=text.replace(item+'""',item+json.dumps(translated,ensure_ascii=False))
po.write_text(text,encoding='utf-8-sig')
print('Checked',len(rows),'keys')
