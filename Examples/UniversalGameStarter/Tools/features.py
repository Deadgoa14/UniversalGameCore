"""Generate starter project tables only if missing, preserving all edits on reruns."""
from pathlib import Path
import unreal as u
tools=u.AssetToolsHelpers.get_asset_tools()
assets=u.get_editor_subsystem(u.EditorAssetSubsystem)
folder='/Game/UniversalGameStarter/Data'
root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
demo=root/'Content/UniversalGameStarter/Updates/demo.json'
if not demo.exists():
    demo.parent.mkdir(parents=True,exist_ok=True)
    demo.write_bytes((root/'Tools/Tables/demo.json').read_bytes())
for name,script in [('DT_Balance','UniversalGameData.UGDBalanceRow'),('DT_Achievements','UniversalAchievements.UAchievementRow')]:
    if assets.does_asset_exist(folder+'/'+name): continue
    row=u.load_object(None,'/Script/'+script)
    assert row,script
    factory=u.DataTableFactory()
    factory.set_editor_property('struct',row)
    table=tools.create_asset(name,folder,u.DataTable,factory)
    text=(root/'Tools'/'Tables'/(name+'.csv')).read_text(encoding='utf-8-sig')
    assert u.DataTableFunctionLibrary.fill_data_table_from_csv_string(table,text,row)
    assert assets.save_loaded_asset(table,False)
    print('Generated table',name,u.DataTableFunctionLibrary.get_data_table_row_names(table))
