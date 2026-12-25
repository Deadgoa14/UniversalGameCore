"""Run exclusively inside the isolated core-only test host from Tools/isolated.py."""
from pathlib import Path
import unreal as u
root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir())).resolve()
assert 'Validation' in root.parts and root.name=='UniversalGameCore'
tools=u.AssetToolsHelpers.get_asset_tools()
assets=u.get_editor_subsystem(u.EditorAssetSubsystem)
folder='/Game/UniversalGameStarter/Extensions'
for parent,name,field in [('StarterSaveGame','BP_Profile','Coins'),('StarterPreferences','BP_Options','SubtitleSize')]:
    f=u.BlueprintFactory()
    f.set_editor_property('parent_class',u.load_class(None,'/Script/UniversalGameStarter.'+parent))
    bp=tools.create_asset(name,folder,u.Blueprint,f)
    assert u.BlueprintEditorLibrary.add_member_variable(bp,field,u.BlueprintEditorLibrary.get_basic_type_by_name('int'))
    u.BlueprintEditorLibrary.compile_blueprint(bp)
    assert assets.save_loaded_asset(bp,False)
f=u.WidgetBlueprintFactory()
f.set_editor_property('parent_class',u.load_class(None,'/Script/UniversalGameUI.UGCPage'))
bp=tools.create_asset('WBP_ProjectMenu',folder,u.WidgetBlueprint,f)
u.BlueprintEditorLibrary.compile_blueprint(bp)
assert assets.save_loaded_asset(bp,False)
print('Extension assets created')
