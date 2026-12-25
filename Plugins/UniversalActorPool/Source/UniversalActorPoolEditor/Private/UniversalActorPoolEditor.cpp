#include "Modules/ModuleManager.h"

#include "Pooling/UAPWorldSubsystem.h"
#include "Internationalization/PolyglotTextData.h"
#include "Internationalization/TextLocalizationManager.h"
#include "UObject/UnrealType.h"

/** 注册插件自带的编辑器文案。使用 UE 反射的本地化键，不改变项目配置和属性名。 */
class FUniversalActorPoolEditorModule final : public FDefaultModuleImpl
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

        UClass* Type = UUAPSettings::StaticClass();
        const FString Section = Type->GetFullGroupName(false);
        Type->SetMetaData(TEXT("ToolTip"), TEXT("Configure actor pool limits and prewarming for each world."));
        Add(TEXT("UObjectDisplayNames"), Section, TEXT("Universal Actor Pool"), TEXT("通用对象池"));
        Add(TEXT("UObjectToolTips"), Section, TEXT("Configure actor pool limits and prewarming for each world."),
            TEXT("配置每个世界中的对象池上限和预热数量。"));
        Add(TEXT("UObjectCategory"), TEXT("UAP Pool Rules"), TEXT("UAP Pool Rules"), TEXT("对象池规则"));
        Property(Type, TEXT("AsyncBudget"), TEXT("UAP Pool Rules"), TEXT("Async Actors Per Frame"),
                 TEXT("每帧异步创建预算"),
                 TEXT("Maximum actors spawned per frame across all queued requests in this world."),
                 TEXT("同一世界中所有异步预热和借出请求共用的每帧对象创建上限。"));
        Property(Type, TEXT("Rules"), TEXT("UAP Pool Rules"), TEXT("Pool Rules by Actor Class"),
                 TEXT("按 Actor 类配置池规则"),
                 TEXT("Select an actor class implementing UAPPoolable and set its limits."),
                 TEXT("选择实现 UAPPoolable 接口的 Actor 类，再设置容量和预热数量。"));
        Property(FUAPRule::StaticStruct(), TEXT("Capacity"), TEXT("UAP Pool Rules"), TEXT("Capacity"), TEXT("容量上限"),
                 TEXT("Maximum number of active and idle instances combined."),
                 TEXT("活跃对象与空闲对象合计的最大数量。"));
        Property(FUAPRule::StaticStruct(), TEXT("Warm"), TEXT("UAP Pool Rules"), TEXT("Prewarm Count"),
                 TEXT("预热数量"), TEXT("Number of idle actors to prepare when the world starts, up to capacity."),
                 TEXT("世界开始时预先创建的空闲对象数量，最多为容量上限。"));
        FTextLocalizationManager::Get().RegisterPolyglotTextData(Entries);
    }
};

IMPLEMENT_MODULE(FUniversalActorPoolEditorModule, UniversalActorPoolEditor)
