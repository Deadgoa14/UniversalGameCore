#include "Modules/ModuleManager.h"

#include "UGDRegistry.h"
#include "Internationalization/PolyglotTextData.h"
#include "Internationalization/TextLocalizationManager.h"
#include "UObject/UnrealType.h"

/** 注册插件自带的编辑器文案。使用 UE 反射的本地化键，不改变项目配置和属性名。 */
class FUniversalGameDataEditorModule final : public FDefaultModuleImpl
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

        UClass* Type = UUGDSettings::StaticClass();
        const FString Section = Type->GetFullGroupName(false);
        Type->SetMetaData(TEXT("ToolTip"), TEXT("Universal Game Data settings"));
        Add(TEXT("UObjectDisplayNames"), Section, TEXT("Universal Game Data"), TEXT("通用游戏数据"));
        Add(TEXT("UObjectToolTips"), Section, TEXT("Universal Game Data settings"), TEXT("通用游戏数据设置"));
        Add(TEXT("UObjectCategory"), TEXT("UGD Tables"), TEXT("UGD Tables"), TEXT("静态数据表"));
        Property(Type, TEXT("Tables"), TEXT("UGD Tables"), TEXT("Registered Tables"), TEXT("已注册的数据表"),
                 TEXT("Map stable IDs to tables. Balance is preloaded."),
                 TEXT("用稳定 ID 注册软引用，启动时自动预加载 Balance 表。"));
        FTextLocalizationManager::Get().RegisterPolyglotTextData(Entries);
    }
};
IMPLEMENT_MODULE(FUniversalGameDataEditorModule, UniversalGameDataEditor)
