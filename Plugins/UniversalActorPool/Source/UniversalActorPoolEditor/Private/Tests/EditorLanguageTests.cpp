#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Internationalization/Culture.h"
#include "Internationalization/Internationalization.h"
#include "ObjectEditorUtils.h"
#include "Pooling/UAPWorldSubsystem.h"

/** 在编辑器当前语言下核对插件名称、字段显示名、分组及提示。 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FUniversalActorPoolLanguage, "UAP.Editor.UniversalActorPool",
                                 EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

/** 从当前编辑器的反射字段读取本地化结果，同时验证分组和工具提示。 */
bool FUniversalActorPoolLanguage::RunTest(const FString&)
{
    const FString Lang = FInternationalization::Get().GetCurrentLanguage()->GetName();
    if (!Lang.StartsWith(TEXT("zh")) && !Lang.StartsWith(TEXT("en")))
        return true;
    const bool Zh = Lang.StartsWith(TEXT("zh"));
    const auto* Settings = GetDefault<UUAPSettings>();
    TestEqual(TEXT("section"), Settings->GetSectionText().ToString(),
              FString(Zh ? TEXT("通用对象池") : TEXT("Universal Actor Pool")));
    auto CheckSettings = [this, Zh](UStruct* Owner, const TCHAR* Name, const TCHAR* English, const TCHAR* Chinese) {
        const auto* Field = FindFProperty<FProperty>(Owner, Name);
        if (!TestNotNull(Name, Field))
            return;
        TestEqual(Name, Field->GetDisplayNameText().ToString(), FString(Zh ? Chinese : English));
        const auto Localized = [Zh](const FText& Value) {
            const FString String = Value.ToString();
            for (TCHAR C : String)
                if (C >= 0x4E00 && C <= 0x9FFF)
                    return Zh;
            return !String.IsEmpty() && !Zh;
        };
        TestTrue(FString(Name) + TEXT(" tooltip"), Localized(Field->GetToolTipText()));
        TestTrue(FString(Name) + TEXT(" category"), Localized(FObjectEditorUtils::GetCategoryText(Field)));
    };
    CheckSettings(Settings->GetClass(), TEXT("Rules"), TEXT("Pool Rules by Actor Class"),
                  TEXT("按 Actor 类配置池规则"));
    CheckSettings(FUAPRule::StaticStruct(), TEXT("Capacity"), TEXT("Capacity"), TEXT("容量上限"));
    CheckSettings(FUAPRule::StaticStruct(), TEXT("Warm"), TEXT("Prewarm Count"), TEXT("预热数量"));
    CheckSettings(Settings->GetClass(), TEXT("AsyncBudget"), TEXT("Async Actors Per Frame"), TEXT("每帧异步创建预算"));
    return true;
}
#endif
