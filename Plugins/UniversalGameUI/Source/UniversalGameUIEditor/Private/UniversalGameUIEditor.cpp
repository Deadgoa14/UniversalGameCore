#include "Modules/ModuleManager.h"

#include "Routing/UGCUISettings.h"
#include "Internationalization/PolyglotTextData.h"
#include "Internationalization/TextLocalizationManager.h"
#include "UObject/UnrealType.h"

/** 注册插件自带的编辑器文案。使用 UE 反射的本地化键，不改变项目配置和属性名。 */
class FUniversalGameUIEditorModule final : public FDefaultModuleImpl
{
public:
    /** 在编辑器启动后注册该插件的项目设置翻译。 */
    virtual void StartupModule() override
    {
        if (!GIsEditor)
            return;
        TArray<FPolyglotTextData> Entries;
        auto Add = [&Entries](const TCHAR* Namespace, const FString& Key, const TCHAR* Native, const TCHAR* Chinese) {
            auto& Item =
                Entries.Emplace_GetRef(ELocalizedTextSourceCategory::Editor, Namespace, Key, Native, TEXT("en"));
            Item.AddLocalizedString(TEXT("zh-Hans"), Chinese);
            Item.AddLocalizedString(TEXT("zh"), Chinese);
        };
        auto Property = [&Add](UStruct* Owner, FName Name, const TCHAR* Category, const TCHAR* Label,
                               const TCHAR* LocalLabel, const TCHAR* Hint, const TCHAR* LocalHint) {
            FProperty* Field = FindFProperty<FProperty>(Owner, Name);
            check(Field);
            Field->SetMetaData(TEXT("Category"), Category);
            Field->SetMetaData(TEXT("DisplayName"), Label);
            Field->SetMetaData(TEXT("ToolTip"), Hint);
            const FString Key = Field->GetFullGroupName(false);
            Add(TEXT("UObjectDisplayNames"), Key, Label, LocalLabel);
            Add(TEXT("UObjectToolTips"), Key, Hint, LocalHint);
        };

        UClass* Type = UUGCUISettings::StaticClass();
        const FString Section = Type->GetFullGroupName(false);
        Type->SetMetaData(TEXT("ToolTip"), TEXT("Configure menu pages, optional settings tabs and appearance."));
        Add(TEXT("UObjectDisplayNames"), Section, TEXT("Universal Game UI"), TEXT("通用游戏界面"));
        Add(TEXT("UObjectToolTips"), Section, TEXT("Configure menu pages, optional settings tabs and appearance."),
            TEXT("配置菜单页面、扩展设置页签和界面外观。"));
        Add(TEXT("UObjectCategory"), TEXT("UGC Navigation"), TEXT("UGC Navigation"), TEXT("界面导航"));
        Add(TEXT("UObjectCategory"), TEXT("UGC Appearance"), TEXT("UGC Appearance"), TEXT("界面外观"));
        Property(Type, TEXT("Pages"), TEXT("UGC Navigation"), TEXT("Page Widgets"), TEXT("页面控件"),
                 TEXT("Map each UI state tag to its page widget class."),
                 TEXT("为每个界面状态标签指定对应的页面控件类。"));
        Property(Type, TEXT("ExtraTabs"), TEXT("UGC Navigation"), TEXT("Additional Settings Tabs"),
                 TEXT("扩展设置页签"), TEXT("Append custom settings tabs in the order listed here."),
                 TEXT("按列表顺序在内置设置页签之后添加自定义页签。"));
        Property(Type, TEXT("Accent"), TEXT("UGC Appearance"), TEXT("Accent Color"), TEXT("强调色"),
                 TEXT("Highlight color used by the default menu and controls."),
                 TEXT("默认菜单和控件使用的高亮颜色。"));
        Property(Type, TEXT("Brand"), TEXT("UGC Appearance"), TEXT("Brand Name"), TEXT("品牌名称"),
                 TEXT("Heading displayed in the main menu."), TEXT("主菜单显示的标题名称。"));
        Property(Type, TEXT("bAutoStartUI"), TEXT("UGC Navigation"), TEXT("Start UI automatically"), TEXT("自动挂载界面"),
                 TEXT("Open UI on the configured maps. P or gamepad Menu opens pause."),
                 TEXT("在指定地图自动挂载界面。按 P 或手柄菜单键暂停。"));
        Property(Type, TEXT("MenuContext"), TEXT("UGC Navigation"), TEXT("Menu Mapping Context"), TEXT("菜单映射上下文"),
                 TEXT("Active during menu navigation."), TEXT("菜单导航期间启用。"));
        Property(Type, TEXT("AcceptAction"), TEXT("UGC Navigation"), TEXT("Accept Action"), TEXT("确认动作"),
                 TEXT("CommonUI confirmation action."), TEXT("用于 CommonUI 确认操作。"));
        Property(Type, TEXT("CancelAction"), TEXT("UGC Navigation"), TEXT("Cancel Action"), TEXT("取消动作"),
                 TEXT("CommonUI back action."), TEXT("用于 CommonUI 返回操作。"));
        FTextLocalizationManager::Get().RegisterPolyglotTextData(Entries);
    }
};

IMPLEMENT_MODULE(FUniversalGameUIEditorModule, UniversalGameUIEditor)
