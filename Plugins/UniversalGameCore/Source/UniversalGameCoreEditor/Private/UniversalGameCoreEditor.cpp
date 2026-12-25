#include "Modules/ModuleManager.h"

#include "Config/UGCDeveloperSettings.h"
#include "UGCLocalization.h"
#include "Internationalization/PolyglotTextData.h"
#include "Internationalization/TextLocalizationManager.h"
#include "UObject/UnrealType.h"

/** 注册插件自带的编辑器文案。使用 UE 反射的本地化键，不改变项目配置和属性名。 */
class FUniversalGameCoreEditorModule final : public FDefaultModuleImpl
{
    bool Active = false;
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

        UClass* Type = UUGCDeveloperSettings::StaticClass();
        const FString Section = Type->GetFullGroupName(false);
        Type->SetMetaData(TEXT("ToolTip"), TEXT("Configure save types, gameplay maps, input and audio previews."));
        Add(TEXT("UObjectDisplayNames"), Section, TEXT("Universal Game Core"), TEXT("通用游戏核心"));
        Add(TEXT("UObjectToolTips"), Section, TEXT("Configure save types, gameplay maps, input and audio previews."),
            TEXT("配置存档类型、游戏地图、输入和音效试听。"));
        Add(TEXT("UObjectCategory"), TEXT("UGC Localization"), TEXT("UGC Localization"), TEXT("本地化"));
        Add(TEXT("UObjectCategory"), TEXT("UGC Saves"), TEXT("UGC Saves"), TEXT("存档与偏好"));
        Add(TEXT("UObjectCategory"), TEXT("UGC Maps"), TEXT("UGC Maps"), TEXT("地图"));
        Add(TEXT("UObjectCategory"), TEXT("UGC Input"), TEXT("UGC Input"), TEXT("输入"));
        Add(TEXT("UObjectCategory"), TEXT("UGC Audio"), TEXT("UGC Audio"), TEXT("音频"));
        Property(Type, TEXT("Languages"), TEXT("UGC Localization"), TEXT("Additional Languages"), TEXT("新增语言"),
                 TEXT("Map culture codes to native names. Add the same cultures to the localization target and "
                      "packaging settings."),
                 TEXT("填写文化代码与本地语言名称，并在本地化目标和打包设置中添加对应文化。"));
        Property(
            Type, TEXT("ProgressSaveClass"), TEXT("UGC Saves"), TEXT("Progress Save Class"), TEXT("游戏存档类"),
            TEXT("Class for each progress slot. Existing saves require a compatible class or an explicit migration."),
            TEXT("各进度槽使用的数据类。更换类型前请为已有存档安排迁移。"));
        Property(Type, TEXT("PreferencesSaveClass"), TEXT("UGC Saves"), TEXT("Preferences Save Class"),
                 TEXT("用户偏好类"), TEXT("Stores language, volume and custom preferences independently of progress."),
                 TEXT("独立保存语言、音量和自定义选项，读取游戏进度时不会覆盖。"));
        Property(Type, TEXT("SlotCount"), TEXT("UGC Saves"), TEXT("Save Slot Count"), TEXT("存档槽数量"),
                 TEXT("Number of manual save slots, from 1 to 12. Reducing the count hides extra slots."),
                 TEXT("手动存档槽数量，范围为 1 到 12。减少数量会隐藏超出的槽位。"));
        Property(Type, TEXT("bRequirePawnCapture"), TEXT("UGC Saves"), TEXT("Require Pawn Capture"),
                 TEXT("要求角色参与存档"),
                 TEXT("Block saving when the pawn is unavailable or does not implement the save interface."),
                 TEXT("角色未就绪或没有实现存档接口时拒绝保存，防止丢失角色数据。"));
        Property(Type, TEXT("MainMenu"), TEXT("UGC Maps"), TEXT("Main Menu Map"), TEXT("主菜单地图"),
                 TEXT("Level to open when returning to the main menu."), TEXT("返回主菜单时打开的关卡。"));
        Property(Type, TEXT("StartMap"), TEXT("UGC Maps"), TEXT("Starting Map"), TEXT("初始地图"),
                 TEXT("Level to open for a new game. It is also allowed when loading a save."),
                 TEXT("开始新游戏时进入的关卡，读档时也允许加载。"));
        Property(Type, TEXT("AdditionalMaps"), TEXT("UGC Maps"), TEXT("Additional Save Maps"), TEXT("其他可存档地图"),
                 TEXT("Other levels that support saving and loading. Include each level when cooking."),
                 TEXT("允许存读档的其他关卡。请将相应关卡加入打包范围。"));
        Property(Type, TEXT("GameplayContext"), TEXT("UGC Input"), TEXT("Gameplay Mapping Context"),
                 TEXT("游戏输入映射上下文"),
                 TEXT("Enhanced Input mapping context used during gameplay and key rebinding."),
                 TEXT("用于游戏操作和按键重绑定的增强输入映射上下文。"));
        Property(Type, TEXT("SFXPreview"), TEXT("UGC Audio"), TEXT("Sound Effect Preview"), TEXT("试听音效"),
                 TEXT("Short clip played when adjusting effects volume. Assign it to the effects sound class."),
                 TEXT("调整音效音量时播放的短音频。请将它归入所选音效分类。"));
        Property(Type, TEXT("UIStrings"), TEXT("UGC Localization"), TEXT("Menu String Table"), TEXT("菜单字符串表"),
                 TEXT("Missing table or key displays ?Key?."), TEXT("未配置字符串表或缺少键时显示 ?Key?。"));
        Property(Type, TEXT("UserMix"), TEXT("UGC Audio"), TEXT("User Sound Mix"), TEXT("用户混音"),
                 TEXT("Apply volume changes through this mix."), TEXT("通过此混音应用各分类音量。"));
        Property(Type, TEXT("MasterClass"), TEXT("UGC Audio"), TEXT("Master Sound Class"), TEXT("主声音分类"),
                 TEXT("Parent of music and effects."), TEXT("音乐和音效分类的父类。"));
        Property(Type, TEXT("MusicClass"), TEXT("UGC Audio"), TEXT("Music Sound Class"), TEXT("音乐分类"),
                 TEXT("Route background music here."), TEXT("请将背景音乐分配到此分类。"));
        Property(Type, TEXT("EffectsClass"), TEXT("UGC Audio"), TEXT("Effects Sound Class"), TEXT("音效分类"),
                 TEXT("Route effects and preview sounds here."), TEXT("请将音效及试听声音分配到此分类。"));
        FTextLocalizationManager::Get().RegisterPolyglotTextData(Entries);
        if (!IsRunningCommandlet())
        {
            UGCLoc::Assistant().Start();
            UGCLoc::RegisterUI();
            Active = true;
        }
    }

    /** 停止监听并关闭编辑器窗口。 */
    virtual void ShutdownModule() override
    {
        if (Active)
        {
            UGCLoc::UnregisterUI();
            UGCLoc::Assistant().Stop();
        }
    }
};

IMPLEMENT_MODULE(FUniversalGameCoreEditorModule, UniversalGameCoreEditor)
