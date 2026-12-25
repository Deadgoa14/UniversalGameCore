#include "Modules/ModuleManager.h"

#include "UAchievements.h"
#include "Internationalization/PolyglotTextData.h"
#include "Internationalization/TextLocalizationManager.h"
#include "UObject/UnrealType.h"

/** 注册插件自带的编辑器文案。使用 UE 反射的本地化键，不改变项目配置和属性名。 */
class FUniversalAchievementsEditorModule final : public FDefaultModuleImpl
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

        UClass* Type = UUASettings::StaticClass();
        const FString Section = Type->GetFullGroupName(false);
        Type->SetMetaData(TEXT("ToolTip"), TEXT("Universal Achievements settings"));
        Add(TEXT("UObjectDisplayNames"), Section, TEXT("Universal Achievements"), TEXT("通用成就"));
        Add(TEXT("UObjectToolTips"), Section, TEXT("Universal Achievements settings"), TEXT("通用成就设置"));
        Add(TEXT("UObjectCategory"), TEXT("UA Catalog"), TEXT("UA Catalog"), TEXT("成就与平台"));
        Property(Type, TEXT("Catalog"), TEXT("UA Catalog"), TEXT("Achievement Catalog"), TEXT("成就定义表"),
                 TEXT("Select a table with UAchievementRow rows."),
                 TEXT("请选择 UAchievementRow 行结构的数据表，使用行名作为成就 ID。"));
        Property(Type, TEXT("PlatformService"), TEXT("UA Catalog"), TEXT("Online Service"), TEXT("平台服务"),
                 TEXT("None keeps data local. Steam requires an authenticated platform account."),
                 TEXT("None 使用本地模式。Steam 需宿主配置平台服务并完成登录。"));
        FTextLocalizationManager::Get().RegisterPolyglotTextData(Entries);
    }
};
IMPLEMENT_MODULE(FUniversalAchievementsEditorModule, UniversalAchievementsEditor)
